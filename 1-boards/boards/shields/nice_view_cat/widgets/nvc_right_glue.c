/*
 * SPDX-License-Identifier: MIT
 *
 * The right half's glue for the menu and the timer.
 *
 * The left half says what this screen shows: every message is the whole state (nvc_msg.h) and
 * arrives as a press of the key action "nvc_scr" (behavior_scr.c). This file keeps the newest
 * message, hands it to the plain-C pieces of nvc_right.h (what is remembered, what is seen, the
 * renderer) and shows the frame they draw in ONE full-screen picture object, the "scene", which
 * lies on top of today's two objects (the strip canvas and the still picture).
 *
 * With no menu and no timer the scene is hidden and nothing here draws: the screen is drawn by
 * peripheral_status.c alone, as it was before the menu existed.
 *
 * Threads: nvc_scr_message() may be called from any thread. Everything else runs on the display
 * work queue.
 */

#include <string.h>

#include <zephyr/kernel.h>

#include <lvgl.h>

#include <zmk/battery.h>
#include <zmk/display.h>
#include <zmk/split/bluetooth/peripheral.h>

#include "peripheral_status.h"
#include "moon_art.h"
#include "nvc_right.h"
#include "nvc_right_glue.h"

BUILD_ASSERT(MOON_PICTURE_COUNT <= 16, "the message has four bits for the number of a picture");

/* Where today's strip lies in the frame: the canvas of peripheral_status.c is CANVAS_SIZE wide and
 * ends at the last frame column; its last 20 columns are the 20 upright rows of the strip. */
#define NVC_CANVAS_COL0 (NVC_FB_COLS - CANVAS_SIZE) /* 92: frame column of canvas column 0 */
#define NVC_STRIP_COL0 (NVC_FB_COLS - 20)           /* 140: first frame column of the strip */
#define NVC_STRIP_BYTE_COL0 (NVC_FB_COLS - 8 * NVC_STRIP_STRIDE) /* 136: first column of its bytes */

/* The two colours of a 1-bit palette picture, as in moon_art.c: on this panel LVGL's white is seen
 * black and LVGL's black is seen white. So a set bit of the frame is a white pixel. */
static const uint8_t nvc_palette[8] = {
    0xff, 0xff, 0xff, 0xff, /* colour of index 0: seen black */
    0x00, 0x00, 0x00, 0xff, /* colour of index 1: seen white */
};

/* The two colours, then the frame that is on the panel while the scene shows. */
static uint8_t nvc_shown[sizeof(nvc_palette) + NVC_FB_BYTES];
static uint8_t nvc_next[NVC_FB_BYTES];     /* the frame the renderer drew last */
static uint8_t nvc_strip[NVC_STRIP_BYTES]; /* today's strip, as bits */
static bool nvc_strip_stale = true;

static struct nvc_right_state nvc_state;
static struct zmk_widget_status *nvc_widget;
static const uint8_t *nvc_pictures[MOON_PICTURE_COUNT];

static const lv_img_dsc_t nvc_scene_dsc = {
    .header.cf = LV_IMG_CF_INDEXED_1BIT,
    .header.always_zero = 0,
    .header.reserved = 0,
    .header.w = NVC_FB_COLS,
    .header.h = NVC_FB_ROWS,
    .data_size = sizeof(nvc_shown),
    .data = nvc_shown,
};

static lv_obj_t *nvc_scene; /* NULL until nvc_right_screen_init() has run: the glue is off */
static lv_timer_t *nvc_timer;

/* The newest message. It is written on the thread that receives it. */
static K_MUTEX_DEFINE(nvc_msg_mutex);
static struct nvc_wire nvc_msg_newest;
static bool nvc_msg_waiting;

static void nvc_facts(struct nvc_right_facts *f) {
    f->link_up = zmk_split_bt_peripheral_is_connected();
    f->battery = zmk_battery_state_of_charge();
    f->stored_pic = nvc_widget->art;
    f->pictures = MOON_PICTURE_COUNT;
    f->slide_on = IS_ENABLED(CONFIG_NICE_VIEW_CAT_MENU_SLIDE);
}

/*
 * Today's strip is not drawn a second time: its pixels are read out of the canvas buffer into
 * which draw_top() of peripheral_status.c drew it (one byte a pixel, already turned like the
 * panel). So battery, bolt and link sign are the same pixels with and without a scene.
 */
static void nvc_read_strip(void) {
    const lv_color_t *cbuf = nvc_widget->cbuf;

    memset(nvc_strip, 0, sizeof(nvc_strip));
    for (int row = 0; row < NVC_FB_ROWS; row++) {
        for (int col = NVC_STRIP_COL0; col < NVC_FB_COLS; col++) {
            if (cbuf[row * CANVAS_SIZE + (col - NVC_CANVAS_COL0)].full == 0) { /* seen white */
                nvc_strip[row * NVC_STRIP_STRIDE + ((col - NVC_STRIP_BYTE_COL0) >> 3)] |=
                    (uint8_t)(0x80 >> ((col - NVC_STRIP_BYTE_COL0) & 7));
            }
        }
    }
    nvc_strip_stale = false;
}

static bool nvc_scene_visible(void) { return !lv_obj_has_flag(nvc_scene, LV_OBJ_FLAG_HIDDEN); }

/* Today's strip canvas: the first object of the widget, as draw_top() finds it. */
static lv_obj_t *nvc_today_strip(void) { return lv_obj_get_child(nvc_widget->obj, 0); }

static void nvc_show_today(void) {
    if (!nvc_scene_visible()) {
        return;
    }
    lv_obj_add_flag(nvc_scene, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(nvc_today_strip(), LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(nvc_widget->picture, LV_OBJ_FLAG_HIDDEN);
}

static bool nvc_row_differs(int row) {
    return memcmp(&nvc_shown[sizeof(nvc_palette) + row * NVC_FB_STRIDE],
                  &nvc_next[row * NVC_FB_STRIDE], NVC_FB_STRIDE) != 0;
}

static void nvc_show_scene(const struct nvc_right_view *view) {
    struct nvc_right_gfx gfx = {
        .strip = nvc_strip,
        .pictures = nvc_pictures,
        .picture_count = MOON_PICTURE_COUNT,
    };
    int row = 0;

    if (nvc_strip_stale) {
        nvc_read_strip();
    }
    nvc_right_render(view, &gfx, nvc_next);

    if (!nvc_scene_visible()) {
        /* The scene comes up: the whole frame. The picture object does not cover what lies under
         * it as far as LVGL knows, so today's two objects are hidden while it shows. */
        memcpy(&nvc_shown[sizeof(nvc_palette)], nvc_next, NVC_FB_BYTES);
        lv_obj_add_flag(nvc_today_strip(), LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(nvc_widget->picture, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(nvc_scene, LV_OBJ_FLAG_HIDDEN);
        return;
    }

    /*
     * The scene is up already: only the rows that changed. A row of the frame is one line that the
     * display driver sends, so every run of changed rows is told to LVGL as one area of the screen.
     * _lv_inv_area() takes exactly these rows; lv_obj_invalidate_area() would add 5 on every side.
     * (LVGL places the scene at its first redraw after the screen is built. Until then its
     * coordinates are empty, and the whole screen is waiting to be redrawn anyway.)
     */
    while (row < NVC_FB_ROWS) {
        lv_area_t area;
        int first;

        if (!nvc_row_differs(row)) {
            row++;
            continue;
        }
        first = row;
        while (row < NVC_FB_ROWS && nvc_row_differs(row)) {
            memcpy(&nvc_shown[sizeof(nvc_palette) + row * NVC_FB_STRIDE],
                   &nvc_next[row * NVC_FB_STRIDE], NVC_FB_STRIDE);
            row++;
        }
        area.x1 = nvc_scene->coords.x1;
        area.y1 = nvc_scene->coords.y1 + first;
        area.x2 = nvc_scene->coords.x2;
        area.y2 = nvc_scene->coords.y1 + row - 1;
        _lv_inv_area(lv_obj_get_disp(nvc_scene), &area);
    }
}

/* Own counting, what is seen now, the picture for it, and when to look again. */
static void nvc_refresh(void) {
    struct nvc_right_facts facts;
    struct nvc_right_view view;
    int64_t now = k_uptime_get();
    int32_t next;

    nvc_facts(&facts);
    nvc_right_time(&nvc_state, now, &facts);
    nvc_right_view(&nvc_state, now, &facts, &view);

    if (view.today) {
        nvc_show_today();
    } else {
        nvc_show_scene(&view);
    }

    next = nvc_right_next_ms(&nvc_state, now, &facts);
    if (next < 0) {
        lv_timer_pause(nvc_timer); /* nothing changes by itself */
    } else {
        lv_timer_set_period(nvc_timer, (uint32_t)next);
        lv_timer_reset(nvc_timer);
        lv_timer_resume(nvc_timer);
    }
}

static void nvc_timer_cb(lv_timer_t *timer) {
    ARG_UNUSED(timer);
    nvc_refresh();
}

static void nvc_msg_work_cb(struct k_work *work) {
    struct nvc_right_facts facts;
    struct nvc_right_todo todo = {.store = false, .store_pic = 0};
    struct nvc_wire wire;
    bool waiting;

    ARG_UNUSED(work);
    if (nvc_scene == NULL) {
        return;
    }

    k_mutex_lock(&nvc_msg_mutex, K_FOREVER);
    wire = nvc_msg_newest;
    waiting = nvc_msg_waiting;
    nvc_msg_waiting = false;
    k_mutex_unlock(&nvc_msg_mutex);
    if (!waiting) {
        return;
    }

    nvc_facts(&facts);
    nvc_right_msg(&nvc_state, &wire, k_uptime_get(), &facts, &todo);
    if (todo.store) {
        /* The one place where the stored picture changes: the owner kept a picture in the menu. */
        nice_view_cat_keep_picture(todo.store_pic);
    }
    nvc_refresh();
}

static K_WORK_DEFINE(nvc_msg_work, nvc_msg_work_cb);

void nvc_scr_message(uint32_t p1, uint32_t p2, uint32_t pos) {
    k_mutex_lock(&nvc_msg_mutex, K_FOREVER);
    nvc_msg_newest.p1 = p1;
    nvc_msg_newest.p2 = p2;
    nvc_msg_newest.pos = (uint8_t)pos;
    nvc_msg_waiting = true; /* the newest wins: one that was not looked at yet is dropped */
    k_mutex_unlock(&nvc_msg_mutex);

    if (zmk_display_is_initialized()) {
        k_work_submit_to_queue(zmk_display_work_q(), &nvc_msg_work);
    }
}

void nvc_right_link_changed(bool up) {
    if (nvc_scene == NULL) {
        return; /* the screen is still being built: no message was looked at yet */
    }
    nvc_right_link(&nvc_state, up, k_uptime_get());
    nvc_refresh();
}

void nvc_right_strip_changed(void) {
    nvc_strip_stale = true;
    if (nvc_scene != NULL && nvc_scene_visible()) {
        nvc_refresh();
    }
}

void nvc_right_screen_init(struct zmk_widget_status *widget) {
    lv_obj_t *scene;

    if (nvc_scene != NULL) {
        return; /* one screen, one scene */
    }

    nvc_widget = widget;
    for (int i = 0; i < MOON_PICTURE_COUNT; i++) {
        nvc_pictures[i] = moon_pictures[i]->data + sizeof(nvc_palette);
    }
    memcpy(nvc_shown, nvc_palette, sizeof(nvc_palette));

    /* Made after the picture, so it lies on top of it. Hidden until the left half asks for it. */
    scene = lv_img_create(widget->obj);
    if (scene == NULL) {
        return;
    }
    lv_img_set_src(scene, &nvc_scene_dsc);
    lv_obj_align(scene, LV_ALIGN_TOP_LEFT, 0, 0);
    lv_obj_add_flag(scene, LV_OBJ_FLAG_HIDDEN);

    nvc_right_init(&nvc_state);

    nvc_timer = lv_timer_create(nvc_timer_cb, 1000, NULL);
    if (nvc_timer == NULL) {
        return; /* no memory for the timer: the menu stays off on this half */
    }
    lv_timer_pause(nvc_timer);

    nvc_scene = scene;
}
