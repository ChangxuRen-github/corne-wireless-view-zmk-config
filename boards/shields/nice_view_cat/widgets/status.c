/*
 *
 * Copyright (c) 2025 The ZMK Contributors
 * SPDX-License-Identifier: MIT
 *
 * Left-half screen "night shift": a cat at a keyboard. Based on ZMK's nice!view status widget
 * (app/boards/shields/nice_view/widgets/status.c).
 *
 * The screen is seen upright, 68 wide and 160 tall. As in the stock widget it is drawn as three
 * blocks of 68 rows, each drawn upright into a canvas that is then turned:
 *   top     battery and connection sign, then the window (sky by hour: dawn at 6, day from 7,
 *           dusk at 18, night from 19) and the wall clock
 *   middle  typing speed, number of the selected computer, the cat
 *   bottom  name of the layer
 * The cat is a picture on top of the middle block; every key press swaps it. There are several
 * cats (cat_arts[]), each in its room (the pictures of the top and bottom block); the key action
 * &nvc_art on a key of this half steps through them.
 *
 * The menu and its timer (nvc_left.h) borrow three places of this screen: the sign of the typing
 * speed, the wall clock and the box of the layer name. This file asks nvc_left_screen.c what they
 * show. With the menu closed and no timer the answers are "as always" and every line here draws
 * what it drew before the menu existed.
 */

#include <zephyr/kernel.h>
#include <zephyr/sys/atomic.h>

#include <zephyr/logging/log.h>
LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#include <zmk/battery.h>
#include <zmk/display.h>
#include "status.h"
#include "cat_art.h"
#include "art_store.h"
#include "nvc_left.h"
#include "nvc_left_art.h"
#include <zmk/events/usb_conn_state_changed.h>
#include <zmk/event_manager.h>
#include <zmk/events/battery_state_changed.h>
#include <zmk/events/ble_active_profile_changed.h>
#include <zmk/events/endpoint_changed.h>
#include <zmk/events/wpm_state_changed.h>
#include <zmk/events/layer_state_changed.h>
#include <zmk/events/position_state_changed.h>
#include <zmk/usb.h>
#include <zmk/ble.h>
#include <zmk/endpoints.h>
#include <zmk/keymap.h>
#include <zmk/wpm.h>

static sys_slist_t widgets = SYS_SLIST_STATIC_INIT(&widgets);

struct output_status_state {
    struct zmk_endpoint_instance selected_endpoint;
    int active_profile_index;
    bool active_profile_connected;
    bool active_profile_bonded;
};

struct layer_status_state {
    zmk_keymap_layer_index_t index;
    const char *label;
};

struct wpm_status_state {
    uint8_t wpm;
};

/*
 * The keyboard's own clock. There is no real-time clock and the computer does not send the time,
 * so the time of day is the time since start plus an offset that the owner moves with two keys.
 * It starts at CONFIG_NICE_VIEW_CAT_CLOCK_START_HOUR whenever this half restarts.
 */
#define MINUTES_PER_DAY (24 * 60)

static int32_t clock_offset_minutes = CONFIG_NICE_VIEW_CAT_CLOCK_START_HOUR * 60;
static atomic_t clock_pending_hours = ATOMIC_INIT(0);

static uint8_t clock_hour(void) {
    int64_t minutes = k_uptime_get() / 60000 + clock_offset_minutes;
    return (uint8_t)((minutes % MINUTES_PER_DAY) / 60);
}

static const lv_img_dsc_t *sky_for_hour(const struct cat_room *room, uint8_t hour) {
    if (hour == 6) {
        return room->sky_dawn;
    }
    if (hour == 18) {
        return room->sky_dusk;
    }
    if (hour >= 7 && hour <= 17) {
        return room->sky_day;
    }
    return room->sky_night;
}

/* The layer name: a smaller font when the name is wider than its box. */
static const lv_font_t *layer_font(const char *name) {
    lv_point_t size;

    lv_txt_get_size(&size, name, &lv_font_montserrat_14, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);

    return size.x <= CAT_LAYER_W ? &lv_font_montserrat_14 : &lv_font_montserrat_12;
}

/*
 * Black text centred in a rectangle that the picture leaves white. Only what fits on one line is
 * drawn; LVGL would put the rest on a second line under the rectangle.
 */
static void draw_text_in(lv_obj_t *canvas, int x, int y, int w, int h, const lv_font_t *font,
                         const char *text) {
    char line[24] = {};
    uint32_t len = _lv_txt_get_next_line(text, font, 0, w, NULL, LV_TEXT_FLAG_NONE);

    memcpy(line, text, MIN(len, sizeof(line) - 1));

    /* Without the letter that followed it the kept text can be a pixel wider: cut again. */
    for (;;) {
        len = _lv_txt_get_next_line(line, font, 0, w, NULL, LV_TEXT_FLAG_NONE);
        if (len >= strlen(line)) {
            break;
        }
        line[len] = '\0';
    }

    /* A name cut at a space: without the space, so that what is left stays centred. */
    for (len = strlen(line); len > 0 && line[len - 1] == ' '; len--) {
        line[len - 1] = '\0';
    }

    lv_draw_label_dsc_t label_dsc;
    init_label_dsc(&label_dsc, SEEN_BLACK, font, LV_TEXT_ALIGN_CENTER);
    lv_canvas_draw_text(canvas, x, y + (h - lv_font_get_line_height(font)) / 2, w, &label_dsc,
                        line);
}

static void draw_top(lv_obj_t *widget, lv_color_t cbuf[], const struct status_state *state,
                     const struct cat_room *room) {
    lv_obj_t *canvas = lv_obj_get_child(widget, 0);

    lv_draw_label_dsc_t label_dsc;
    init_label_dsc(&label_dsc, STRIP_FOREGROUND, &lv_font_montserrat_16, LV_TEXT_ALIGN_RIGHT);
    lv_draw_rect_dsc_t rect_bg_dsc;
    init_rect_dsc(&rect_bg_dsc, STRIP_BACKGROUND);
    lv_draw_img_dsc_t img_dsc;
    lv_draw_img_dsc_init(&img_dsc);

    // Fill background
    lv_canvas_draw_rect(canvas, 0, 0, CANVAS_SIZE, CANVAS_SIZE, &rect_bg_dsc);

    // Draw battery
    draw_battery(canvas, state);

    // Draw output status
    char output_text[10] = {};

    switch (state->selected_endpoint.transport) {
    case ZMK_TRANSPORT_USB:
        strcat(output_text, LV_SYMBOL_USB);
        break;
    case ZMK_TRANSPORT_BLE:
        if (state->active_profile_bonded) {
            if (state->active_profile_connected) {
                strcat(output_text, LV_SYMBOL_WIFI);
            } else {
                strcat(output_text, LV_SYMBOL_CLOSE);
            }
        } else {
            strcat(output_text, LV_SYMBOL_SETTINGS);
        }
        break;
    }

    lv_canvas_draw_text(canvas, 0, 0, CANVAS_SIZE, &label_dsc, output_text);

    // Draw the upper part of the scene: the window with the sky of this hour, and the clock
    lv_canvas_draw_img(canvas, 0, CAT_SCENE_Y, room->top, &img_dsc);
    lv_canvas_draw_img(canvas, CAT_SKY_X, CAT_SCENE_Y + CAT_SKY_Y, sky_for_hour(room, state->hour),
                       &img_dsc);
    lv_canvas_draw_img(canvas, CAT_CLOCK_X, CAT_SCENE_Y + CAT_CLOCK_Y,
                       room->clock_faces[state->hour % 12], &img_dsc);

    // While a timer is on, its white dial covers the hour dial
    int dial = nvc_left_dial();
    if (dial >= 0 && dial < (int)ARRAY_SIZE(nvc_dial)) {
        lv_canvas_draw_img(canvas, CAT_CLOCK_X, CAT_SCENE_Y + CAT_CLOCK_Y, nvc_dial[dial],
                           &img_dsc);
    }

    // Rotate canvas
    rotate_canvas(canvas, cbuf);
}

static void draw_middle(lv_obj_t *widget, lv_color_t cbuf[], const struct status_state *state,
                        const struct cat_art *art) {
    lv_obj_t *canvas = lv_obj_get_child(widget, 1);

    lv_draw_img_dsc_t img_dsc;
    lv_draw_img_dsc_init(&img_dsc);

    // Draw the middle part of the scene
    lv_canvas_draw_img(canvas, 0, 0, art->mid, &img_dsc);

    // Draw WPM, or what is left of a timer
    char wpm_text[6] = {};
    if (!nvc_left_sign(wpm_text, sizeof(wpm_text))) {
        snprintf(wpm_text, sizeof(wpm_text), "%d", state->wpm);
    }
    draw_text_in(canvas, CAT_WPM_X, CAT_WPM_Y - CAT_MID_ROW, CAT_WPM_W, CAT_WPM_H,
                 &lv_font_unscii_8, wpm_text);

    // Draw the number of the selected computer
    char profile_text[12] = {};
    snprintf(profile_text, sizeof(profile_text), "%d", state->active_profile_index + 1);
    draw_text_in(canvas, art->computer_x, art->computer_y - CAT_MID_ROW, art->computer_w,
                 art->computer_h, art->computer_small ? &lv_font_unscii_8 : &lv_font_montserrat_16,
                 profile_text);

    // Rotate canvas
    rotate_canvas(canvas, cbuf);
}

static void draw_bottom(lv_obj_t *widget, lv_color_t cbuf[], const struct status_state *state,
                        const struct cat_room *room) {
    lv_obj_t *canvas = lv_obj_get_child(widget, 2);

    lv_draw_rect_dsc_t rect_black_dsc;
    init_rect_dsc(&rect_black_dsc, SEEN_BLACK);
    lv_draw_img_dsc_t img_dsc;
    lv_draw_img_dsc_init(&img_dsc);

    // Fill background
    lv_canvas_draw_rect(canvas, 0, 0, CANVAS_SIZE, CANVAS_SIZE, &rect_black_dsc);

    // Draw the lower part of the scene
    lv_canvas_draw_img(canvas, 0, 0, room->bottom, &img_dsc);

    // Draw layer
    char fallback[10] = {};
    const char *name = state->layer_label;

    if (name == NULL || strlen(name) == 0) {
        sprintf(fallback, "LAYER %i", state->layer_index);
        name = fallback;
    }

    // A paused timer and the end of a timer take the place of the layer name
    const lv_font_t *font;
    uint8_t box = nvc_left_box();

    if (box == NVC_BOX_PAUSED) {
        name = NVC_W_PAUSED;
        font = layer_font(name);
    } else if (box == NVC_BOX_TIME_UP || box == NVC_BOX_TIME_UP_INV) {
        /* Not layer_font(): in the larger letters these words are as wide as the field and touch
         * its frame. */
        name = NVC_W_TIME_UP;
        font = &lv_font_montserrat_12;
    } else {
        font = layer_font(name);
    }

    // One row above the centre: the tail of a y or g otherwise touches the frame under the field
    draw_text_in(canvas, CAT_LAYER_X, CAT_LAYER_Y - CAT_BOT_ROW - 1, CAT_LAYER_W, CAT_LAYER_H,
                 font, name);

    // The blink at the end of a timer: every other second the field is light-for-dark
    if (box == NVC_BOX_TIME_UP_INV) {
        for (int row = 0; row < CAT_LAYER_H; row++) {
            lv_color_t *px = &cbuf[(CAT_LAYER_Y - CAT_BOT_ROW + row) * CANVAS_SIZE + CAT_LAYER_X];

            for (int col = 0; col < CAT_LAYER_W; col++) {
                px[col].full ^= 1;
            }
        }
    }

    // Rotate canvas
    rotate_canvas(canvas, cbuf);
}

static void set_battery_status(struct zmk_widget_status *widget,
                               struct battery_status_state state) {
#if IS_ENABLED(CONFIG_USB_DEVICE_STACK)
    widget->state.charging = state.usb_present;
#endif /* IS_ENABLED(CONFIG_USB_DEVICE_STACK) */

    widget->state.battery = state.level;

    draw_top(widget->obj, widget->cbuf, &widget->state, cat_arts[widget->art].room);
}

static void battery_status_update_cb(struct battery_status_state state) {
    struct zmk_widget_status *widget;
    SYS_SLIST_FOR_EACH_CONTAINER(&widgets, widget, node) { set_battery_status(widget, state); }
}

static struct battery_status_state battery_status_get_state(const zmk_event_t *eh) {
    const struct zmk_battery_state_changed *ev = as_zmk_battery_state_changed(eh);

    return (struct battery_status_state){
        .level = (ev != NULL) ? ev->state_of_charge : zmk_battery_state_of_charge(),
#if IS_ENABLED(CONFIG_USB_DEVICE_STACK)
        .usb_present = zmk_usb_is_powered(),
#endif /* IS_ENABLED(CONFIG_USB_DEVICE_STACK) */
    };
}

ZMK_DISPLAY_WIDGET_LISTENER(widget_battery_status, struct battery_status_state,
                            battery_status_update_cb, battery_status_get_state)

ZMK_SUBSCRIPTION(widget_battery_status, zmk_battery_state_changed);
#if IS_ENABLED(CONFIG_USB_DEVICE_STACK)
ZMK_SUBSCRIPTION(widget_battery_status, zmk_usb_conn_state_changed);
#endif /* IS_ENABLED(CONFIG_USB_DEVICE_STACK) */

static void set_output_status(struct zmk_widget_status *widget,
                              const struct output_status_state *state) {
    widget->state.selected_endpoint = state->selected_endpoint;
    widget->state.active_profile_index = state->active_profile_index;
    widget->state.active_profile_connected = state->active_profile_connected;
    widget->state.active_profile_bonded = state->active_profile_bonded;

    draw_top(widget->obj, widget->cbuf, &widget->state, cat_arts[widget->art].room);
    draw_middle(widget->obj, widget->cbuf2, &widget->state, &cat_arts[widget->art]);
}

static void output_status_update_cb(struct output_status_state state) {
    struct zmk_widget_status *widget;
    SYS_SLIST_FOR_EACH_CONTAINER(&widgets, widget, node) { set_output_status(widget, &state); }
}

static struct output_status_state output_status_get_state(const zmk_event_t *_eh) {
    return (struct output_status_state){
        .selected_endpoint = zmk_endpoints_selected(),
        .active_profile_index = zmk_ble_active_profile_index(),
        .active_profile_connected = zmk_ble_active_profile_is_connected(),
        .active_profile_bonded = !zmk_ble_active_profile_is_open(),
    };
}

ZMK_DISPLAY_WIDGET_LISTENER(widget_output_status, struct output_status_state,
                            output_status_update_cb, output_status_get_state)
ZMK_SUBSCRIPTION(widget_output_status, zmk_endpoint_changed);

#if IS_ENABLED(CONFIG_USB_DEVICE_STACK)
ZMK_SUBSCRIPTION(widget_output_status, zmk_usb_conn_state_changed);
#endif
#if defined(CONFIG_ZMK_BLE)
ZMK_SUBSCRIPTION(widget_output_status, zmk_ble_active_profile_changed);
#endif

static void set_layer_status(struct zmk_widget_status *widget, struct layer_status_state state) {
    widget->state.layer_index = state.index;
    widget->state.layer_label = state.label;

    draw_bottom(widget->obj, widget->cbuf3, &widget->state, cat_arts[widget->art].room);
}

static void layer_status_update_cb(struct layer_status_state state) {
    struct zmk_widget_status *widget;
    SYS_SLIST_FOR_EACH_CONTAINER(&widgets, widget, node) { set_layer_status(widget, state); }
}

static struct layer_status_state layer_status_get_state(const zmk_event_t *eh) {
    zmk_keymap_layer_index_t index = zmk_keymap_highest_layer_active();
    return (struct layer_status_state){
        .index = index, .label = zmk_keymap_layer_name(zmk_keymap_layer_index_to_id(index))};
}

ZMK_DISPLAY_WIDGET_LISTENER(widget_layer_status, struct layer_status_state, layer_status_update_cb,
                            layer_status_get_state)

ZMK_SUBSCRIPTION(widget_layer_status, zmk_layer_state_changed);

/*
 * The cat types with the owner: every key press swaps the cat picture, at most once every
 * CONFIG_NICE_VIEW_CAT_MIN_SWAP_MS (a key that comes sooner is shown when that time is over), so
 * the paws move as fast as the owner types. When no key has come for CAT_REST_MS the cat rests.
 * From CONFIG_NICE_VIEW_CAT_HYPER_WPM words per minute on, the two hyper pictures are used instead
 * (if the cat has them), see set_wpm_status().
 *
 * Key presses arrive on another thread. They are only counted there; the picture is changed on
 * the display work queue, so that all drawing stays on one thread.
 */
#define CAT_REST_MS 1500
#define CAT_REST_CHECK_MS 250

static atomic_t cat_pending_keys = ATOMIC_INIT(0);

static const lv_img_dsc_t *cat_pose(const struct zmk_widget_status *widget) {
    const struct cat_art *art = &cat_arts[widget->art];

    if (widget->cat_resting) {
        return art->idle;
    }

    if (widget->cat_hyper && art->hyper_a != NULL && art->hyper_b != NULL) {
        return widget->cat_step ? art->hyper_a : art->hyper_b;
    }

    return widget->cat_step ? art->left : art->right;
}

static void cat_swap(struct zmk_widget_status *widget, uint32_t now) {
    widget->cat_resting = false;
    widget->cat_swap_due = false;
    widget->cat_step = !widget->cat_step;
    widget->cat_last_swap = now;
    lv_img_set_src(widget->cat, cat_pose(widget));
    lv_timer_set_period(widget->cat_rest_timer, CAT_REST_CHECK_MS);
    lv_timer_resume(widget->cat_rest_timer);
}

/*
 * One key press for the cat. The owner's keys come here through cat_keys_work_cb(); at the end of
 * a timer the cat types by itself and nvc_left_screen.c calls this directly. Returns the LVGL tick
 * of this press. Runs on the display work queue.
 */
uint32_t nice_view_cat_key_now(void) {
    struct zmk_widget_status *widget;
    uint32_t now = lv_tick_get();

    SYS_SLIST_FOR_EACH_CONTAINER(&widgets, widget, node) {
        uint32_t since = now - widget->cat_last_swap;

        widget->cat_last_key = now;

        if (widget->cat_resting || since >= CONFIG_NICE_VIEW_CAT_MIN_SWAP_MS) {
            cat_swap(widget, now);
        } else if (!widget->cat_swap_due) {
            /* Too early for the next picture: the timer shows it when the shortest time is over. */
            widget->cat_swap_due = true;
            lv_timer_set_period(widget->cat_rest_timer, CONFIG_NICE_VIEW_CAT_MIN_SWAP_MS - since);
            lv_timer_reset(widget->cat_rest_timer);
        }
    }

    return now;
}

static void cat_keys_work_cb(struct k_work *work) {
    if (atomic_set(&cat_pending_keys, 0) == 0) {
        return;
    }

    nice_view_cat_key_now();
}

K_WORK_DEFINE(cat_keys_work, cat_keys_work_cb);

static void cat_rest_timer_cb(lv_timer_t *timer) {
    struct zmk_widget_status *widget = timer->user_data;

    if (widget->cat_swap_due) {
        cat_swap(widget, lv_tick_get());
    } else if (lv_tick_elaps(widget->cat_last_key) >= CAT_REST_MS) {
        widget->cat_resting = true;
        lv_img_set_src(widget->cat, cat_pose(widget));
        lv_timer_pause(timer);
    }
}

/*
 * Let the cat rest now, without waiting for its timer; but only if the key press with this tick
 * (see nice_view_cat_key_now()) is still its last one. If the owner typed since, the cat goes on
 * and rests by its timer as always. Runs on the display work queue.
 */
void nice_view_cat_rest_if(uint32_t tick) {
    struct zmk_widget_status *widget;

    SYS_SLIST_FOR_EACH_CONTAINER(&widgets, widget, node) {
        if (!widget->cat_resting && widget->cat_last_key == tick) {
            widget->cat_resting = true;
            lv_img_set_src(widget->cat, cat_pose(widget));
            lv_timer_pause(widget->cat_rest_timer);
        }
    }
}

static void set_wpm_status(struct zmk_widget_status *widget, struct wpm_status_state state) {
    widget->state.wpm = state.wpm;

    /*
     * The excited pictures come on at CONFIG_NICE_VIEW_CAT_HYPER_WPM and go off again only below
     * three quarters of it. ZMK's speed number moves up and down from second to second; without
     * the gap the cat would change its look every other second at about that speed.
     */
    if (state.wpm >= CONFIG_NICE_VIEW_CAT_HYPER_WPM) {
        widget->cat_hyper = true;
    } else if (state.wpm * 4 < CONFIG_NICE_VIEW_CAT_HYPER_WPM * 3) {
        widget->cat_hyper = false;
    }

    draw_middle(widget->obj, widget->cbuf2, &widget->state, &cat_arts[widget->art]);
}

static void wpm_status_update_cb(struct wpm_status_state state) {
    struct zmk_widget_status *widget;
    SYS_SLIST_FOR_EACH_CONTAINER(&widgets, widget, node) { set_wpm_status(widget, state); }
}

struct wpm_status_state wpm_status_get_state(const zmk_event_t *eh) {
    return (struct wpm_status_state){.wpm = zmk_wpm_get_state()};
};

ZMK_DISPLAY_WIDGET_LISTENER(widget_wpm_status, struct wpm_status_state, wpm_status_update_cb,
                            wpm_status_get_state)
ZMK_SUBSCRIPTION(widget_wpm_status, zmk_wpm_state_changed);

/*
 * Several cats. The key action &nvc_art calls nice_view_cat_next_art() on the thread of the key
 * event; the presses are counted there and the cat is changed on the display work queue.
 */
static atomic_t art_pending_steps = ATOMIC_INIT(0);

/* Put the cat picture where this cat's rectangle is. The picture is stored turned, like the frame:
 * an upright (x, y) is at (159 - y, x). */
static void cat_place(struct zmk_widget_status *widget) {
    const struct cat_art *art = &cat_arts[widget->art];

    lv_img_set_src(widget->cat, cat_pose(widget));
    lv_obj_align(widget->cat, LV_ALIGN_TOP_LEFT, 160 - (CAT_SCENE_Y + art->cat_y + art->cat_h),
                 art->cat_x);
}

static void art_next_work_cb(struct k_work *work) {
    struct zmk_widget_status *widget;
    uint32_t steps = (uint32_t)atomic_set(&art_pending_steps, 0);

    if (steps == 0) {
        return;
    }

    SYS_SLIST_FOR_EACH_CONTAINER(&widgets, widget, node) {
        const struct cat_art *art;

        widget->art = (widget->art + steps) % CAT_ART_COUNT;
        art = &cat_arts[widget->art];
        cat_place(widget);
        draw_top(widget->obj, widget->cbuf, &widget->state, art->room);
        draw_middle(widget->obj, widget->cbuf2, &widget->state, art);
        draw_bottom(widget->obj, widget->cbuf3, &widget->state, art->room);
        nice_view_cat_art_set(widget->art);
    }
}

K_WORK_DEFINE(art_next_work, art_next_work_cb);

void nice_view_cat_next_art(void) {
    if (!zmk_display_is_initialized()) {
        return;
    }

    atomic_inc(&art_pending_steps);
    k_work_submit_to_queue(zmk_display_work_q(), &art_next_work);
}

/*
 * The chooser of the menu: show this cat in its room. Only store == true makes it the cat of the
 * next start; a cat that is only tried leaves the stored number alone, so that the one from before
 * can come back. Runs on the display work queue.
 */
void nice_view_cat_show_art(uint8_t index, bool store) {
    struct zmk_widget_status *widget;

    SYS_SLIST_FOR_EACH_CONTAINER(&widgets, widget, node) {
        const struct cat_art *art;

        widget->art = index % CAT_ART_COUNT;
        art = &cat_arts[widget->art];
        cat_place(widget);
        draw_top(widget->obj, widget->cbuf, &widget->state, art->room);
        draw_middle(widget->obj, widget->cbuf2, &widget->state, art);
        draw_bottom(widget->obj, widget->cbuf3, &widget->state, art->room);
        if (store) {
            nice_view_cat_art_set(widget->art);
        }
    }
}

/*
 * Draw blocks again (NVC_REDRAW_*) when what nvc_left_screen.c answers for them has changed.
 * Runs on the display work queue.
 */
void nice_view_cat_redraw(uint8_t parts) {
    struct zmk_widget_status *widget;

    SYS_SLIST_FOR_EACH_CONTAINER(&widgets, widget, node) {
        const struct cat_art *art = &cat_arts[widget->art];

        if (parts & NVC_REDRAW_TOP) {
            draw_top(widget->obj, widget->cbuf, &widget->state, art->room);
        }
        if (parts & NVC_REDRAW_MIDDLE) {
            draw_middle(widget->obj, widget->cbuf2, &widget->state, art);
        }
        if (parts & NVC_REDRAW_BOTTOM) {
            draw_bottom(widget->obj, widget->cbuf3, &widget->state, art->room);
        }
    }
}

/* Redraw the window and the clock when the hour has changed. Runs on the display work queue. */
static void refresh_clock(void) {
    uint8_t hour = clock_hour();
    struct zmk_widget_status *widget;

    SYS_SLIST_FOR_EACH_CONTAINER(&widgets, widget, node) {
        if (widget->state.hour != hour) {
            widget->state.hour = hour;
            draw_top(widget->obj, widget->cbuf, &widget->state, cat_arts[widget->art].room);
            nvc_left_hour_changed(hour);
        }
    }
}

static void clock_timer_cb(lv_timer_t *timer) { refresh_clock(); }

/*
 * Setting the clock: while the System layer is on (nvc_left_system_layer()), one key moves the
 * clock an hour forward and another an hour back; the Clock screen of the menu does the same.
 * The steps are counted here and applied on the display work queue, so that no press is lost and
 * the drawing stays on one thread.
 *
 * The owner sets the hour only. Each time, the clock is put at half past that hour, so that the
 * hour shown is never more than half an hour off.
 */
static void clock_keys_work_cb(struct k_work *work) {
    int hours = (int)atomic_set(&clock_pending_hours, 0);
    struct zmk_widget_status *widget = SYS_SLIST_PEEK_HEAD_CONTAINER(&widgets, widget, node);

    if (hours == 0 || widget == NULL) {
        return;
    }

    /*
     * Count from the hour on the screen, not from the clock: the screen looks at the clock only
     * every 20 s, so right after a full hour the clock is an hour ahead of what the owner sees.
     */
    int32_t hour = (((widget->state.hour + hours) % 24) + 24) % 24;
    int32_t uptime_minutes = (int32_t)((k_uptime_get() / 60000) % MINUTES_PER_DAY);

    clock_offset_minutes =
        (((hour * 60 + 30 - uptime_minutes) % MINUTES_PER_DAY) + MINUTES_PER_DAY) % MINUTES_PER_DAY;
    refresh_clock();
}

K_WORK_DEFINE(clock_keys_work, clock_keys_work_cb);

/* Move the clock by this many hours (+1 or -1). May be called from any thread. */
void nice_view_cat_clock_step(int hours) {
    atomic_add(&clock_pending_hours, hours);
    k_work_submit_to_queue(zmk_display_work_q(), &clock_keys_work);
}

static int keys_listener(const zmk_event_t *eh) {
    const struct zmk_position_state_changed *ev = as_zmk_position_state_changed(eh);

    if (ev == NULL || !ev->state || !zmk_display_is_initialized()) {
        return ZMK_EV_EVENT_BUBBLE;
    }

    /* A key that the menu takes moves neither the clock nor the cat. */
    if (nvc_left_key_blocked(ev->position, ev->timestamp)) {
        return ZMK_EV_EVENT_BUBBLE;
    }

    if (zmk_keymap_layer_active(nvc_left_system_layer())) {
        if (ev->position == CONFIG_NICE_VIEW_CAT_CLOCK_HOUR_UP_POSITION) {
            nice_view_cat_clock_step(1);
        } else if (ev->position == CONFIG_NICE_VIEW_CAT_CLOCK_HOUR_DOWN_POSITION) {
            nice_view_cat_clock_step(-1);
        }
    }

    atomic_inc(&cat_pending_keys);
    k_work_submit_to_queue(zmk_display_work_q(), &cat_keys_work);

    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(widget_keys, keys_listener);
ZMK_SUBSCRIPTION(widget_keys, zmk_position_state_changed);

int zmk_widget_status_init(struct zmk_widget_status *widget, lv_obj_t *parent) {
    widget->obj = lv_obj_create(parent);
    lv_obj_set_size(widget->obj, 160, 68);
    lv_obj_t *top = lv_canvas_create(widget->obj);
    lv_obj_align(top, LV_ALIGN_TOP_RIGHT, 0, 0);
    lv_canvas_set_buffer(top, widget->cbuf, CANVAS_SIZE, CANVAS_SIZE, LV_IMG_CF_TRUE_COLOR);
    lv_obj_t *middle = lv_canvas_create(widget->obj);
    lv_obj_align(middle, LV_ALIGN_TOP_LEFT, 24, 0);
    lv_canvas_set_buffer(middle, widget->cbuf2, CANVAS_SIZE, CANVAS_SIZE, LV_IMG_CF_TRUE_COLOR);
    lv_obj_t *bottom = lv_canvas_create(widget->obj);
    lv_obj_align(bottom, LV_ALIGN_TOP_LEFT, -44, 0);
    lv_canvas_set_buffer(bottom, widget->cbuf3, CANVAS_SIZE, CANVAS_SIZE, LV_IMG_CF_TRUE_COLOR);

    // The cat that was chosen last time, resting
    widget->art = nice_view_cat_art_index() % CAT_ART_COUNT;
    widget->cat_resting = true;
    widget->cat = lv_img_create(widget->obj);
    cat_place(widget);
    widget->cat_rest_timer = lv_timer_create(cat_rest_timer_cb, CAT_REST_CHECK_MS, widget);
    lv_timer_pause(widget->cat_rest_timer);

    widget->state.hour = clock_hour();
    lv_timer_create(clock_timer_cb, 20 * 1000, widget);

    sys_slist_append(&widgets, &widget->node);
    widget_battery_status_init();
    widget_output_status_init();
    widget_layer_status_init();
    widget_wpm_status_init();

    nvc_left_screen_init();
    nvc_left_hour_changed(widget->state.hour);

    return 0;
}

lv_obj_t *zmk_widget_status_obj(struct zmk_widget_status *widget) { return widget->obj; }
