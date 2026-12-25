/*
 * SPDX-License-Identifier: MIT
 *
 * nvc_left_screen.c - the left half's glue around the menu core, the part that runs on the
 * DISPLAY THREAD (nvc_left.h says which file does what):
 *
 *   - what the left screen shows of a timer: minutes or seconds on the hanging sign, the white
 *     dial on the wall clock, "Paused" and "Time up" in the layer box. status.c asks for the three
 *     with nvc_left_sign(), nvc_left_dial() and nvc_left_box() whenever it draws a block;
 *   - when the time is up: the flash (everything below the top strip light-for-dark, three times)
 *     and the cat's own key presses;
 *   - the look that a chooser of the menu shows or keeps, and the theme of the letters that the
 *     chooser FONT shows or keeps.
 *
 * The menu core (nvc_menu_core.c) runs on the system work queue. It hands over a view (a few
 * numbers), looks to show and a theme to show; they wait here under a mutex until the display
 * thread takes them.
 * nvc_left_present() (nvc_left_pres.c) turns a view and the time into what the screen shows at
 * that moment, and into the time until that changes by itself; one LVGL timer waits for that
 * moment. Nothing is drawn here: status.c draws, this file says what and when.
 *
 * With no menu and no timer the presentation never changes: nothing is drawn again, the timer is
 * paused, the display driver has its own functions, and the left screen is the screen without a
 * menu.
 */

#include <stdio.h>

#include <zephyr/kernel.h>

#include <lvgl.h>

#include <zmk/display.h>

#include "nvc_core.h"
#include "nvc_left.h"
#include "nvc_letters.h"

/*
 * The frame that LVGL draws is the screen turned: 160 wide and 68 tall, an upright row r is the
 * frame column 159 - r. The flash turns the upright rows 20..159 over (the top strip stays), and
 * those are the frame columns 0..139.
 */
#define NVC_LS_FLASH_COLS 140

/* ---------------------------------------------------------------- shared with the other thread */

struct nvc_ls_look {
    uint8_t look;
    bool store;
};

#define NVC_LS_RING 4

/* The mutex guards the newest view, the looks that wait, oldest first, and the theme that waits. */
static K_MUTEX_DEFINE(nvc_ls_mutex);
static struct nvc_left_view nvc_ls_view; /* all zero: no menu, no timer */
static struct nvc_ls_look nvc_ls_ring[NVC_LS_RING];
static uint8_t nvc_ls_ring_n;

/*
 * The theme of a chooser. Simpler than the looks: a theme has no picture to slide and nothing to
 * see in between, so only the newest one counts. One theme to show and one to keep wait here.
 */
static uint8_t nvc_ls_theme;       /* the theme to show ... */
static bool nvc_ls_theme_due;      /* ... if this is set */
static uint8_t nvc_ls_theme_keep;  /* the theme to keep ... */
static bool nvc_ls_theme_keep_due; /* ... if this is set */

/* ---------------------------------------------------------------- display thread only */

/*
 * What the left screen shows now. It must start as "no timer" and never zero-filled: status.c
 * asks the three questions while it builds the screen, before nvc_left_screen_init() and before
 * any view, and a dial of 0 would paint a timer dial at every start.
 */
static struct nvc_left_pres nvc_ls_pres = {
    .sign = NVC_SIGN_SPEED,
    .sign_n = 0,
    .dial = -1,
    .box = NVC_BOX_LAYER,
    .flash = false,
    .self_keys = 0,
    .self_rest = false,
    .next_ms = -1,
};

static lv_timer_t *nvc_ls_timer; /* NULL until nvc_left_screen_init() */

/* Time up: the cat's own keys. */
static int64_t nvc_ls_done_at_ms; /* the time-up that the three values below belong to */
static uint8_t nvc_ls_self_keys;  /* own keys pressed so far */
static uint32_t nvc_ls_self_tick; /* LVGL tick of the last one */
static bool nvc_ls_self_rested;   /* the rest after the last own key was asked for */

/* The flash: the display driver's own "set pixel" function while ours stands in front of it. */
static void (*nvc_ls_set_px_orig)(struct _lv_disp_drv_t *disp_drv, uint8_t *buf, lv_coord_t buf_w,
                                  lv_coord_t x, lv_coord_t y, lv_color_t color, lv_opa_t opa);
static bool nvc_ls_flash_on;

/*
 * LVGL sends every pixel that it draws on the screen through the driver's "set pixel" function.
 * x counts from the left edge of the area that is drawn again, and on this panel such an area
 * always starts at frame column 0 (the driver wants whole lines). So turning the colour over here
 * gives exactly the pixels of the screen as it is, light-for-dark, whatever is drawn meanwhile.
 */
static void nvc_ls_set_px(struct _lv_disp_drv_t *disp_drv, uint8_t *buf, lv_coord_t buf_w,
                          lv_coord_t x, lv_coord_t y, lv_color_t color, lv_opa_t opa) {
    if (nvc_ls_flash_on && x < NVC_LS_FLASH_COLS) {
        color.full ^= 1;
    }

    nvc_ls_set_px_orig(disp_drv, buf, buf_w, x, y, color, opa);
}

/* installed: our function stands in front of the driver's. on: it turns the colours over. */
static void nvc_ls_flash_set(bool installed, bool on) {
    lv_disp_t *disp = lv_disp_get_default();

    if (disp == NULL || disp->driver == NULL) {
        return;
    }

    if (installed && nvc_ls_set_px_orig == NULL) {
        if (disp->driver->set_px_cb != NULL) {
            nvc_ls_set_px_orig = disp->driver->set_px_cb;
            disp->driver->set_px_cb = nvc_ls_set_px;
        }
    } else if (!installed && nvc_ls_set_px_orig != NULL) {
        disp->driver->set_px_cb = nvc_ls_set_px_orig;
        nvc_ls_set_px_orig = NULL;
    }

    on = on && nvc_ls_set_px_orig != NULL;
    if (on != nvc_ls_flash_on) {
        nvc_ls_flash_on = on;
        lv_obj_invalidate(lv_scr_act());
    }
}

/* Time up: the cat presses keys by itself, and rests after the last one unless the owner typed. */
static void nvc_ls_self_keys_step(bool done, int64_t done_at_ms, const struct nvc_left_pres *pres) {
    if (!done || done_at_ms != nvc_ls_done_at_ms) {
        nvc_ls_self_keys = 0;
        nvc_ls_self_rested = false;
    }

    if (!done) {
        return;
    }

    nvc_ls_done_at_ms = done_at_ms;

    /* One key however many are due: a late screen does not catch up. */
    if (pres->self_keys > nvc_ls_self_keys) {
        nvc_ls_self_tick = nice_view_cat_key_now();
        nvc_ls_self_keys = pres->self_keys;
    }

    if (pres->self_rest && !nvc_ls_self_rested) {
        nvc_ls_self_rested = true;
        if (nvc_ls_self_keys > 0) {
            nice_view_cat_rest_if(nvc_ls_self_tick);
        }
    }
}

/*
 * Take the newest view, work out what the screen shows at this moment, have status.c draw again
 * what differs from what is shown, and wait for the moment at which it changes by itself.
 */
static void nvc_ls_refresh(void) {
    struct nvc_left_view view;
    struct nvc_left_pres pres;
    uint8_t parts = 0;
    int64_t now;
    bool done;

    if (nvc_ls_timer == NULL) {
        /* The screen is not built yet. nvc_left_screen_init() comes back to this. */
        return;
    }

    k_mutex_lock(&nvc_ls_mutex, K_FOREVER);
    view = nvc_ls_view;
    k_mutex_unlock(&nvc_ls_mutex);

    now = k_uptime_get();
    nvc_left_present(&view, now, &pres);
    done = view.tstate == NVC_T_DONE;

    if (pres.sign != nvc_ls_pres.sign ||
        (pres.sign != NVC_SIGN_SPEED && pres.sign_n != nvc_ls_pres.sign_n)) {
        parts |= NVC_REDRAW_MIDDLE;
    }
    if (pres.dial != nvc_ls_pres.dial) {
        parts |= NVC_REDRAW_TOP;
    }
    if (pres.box != nvc_ls_pres.box) {
        parts |= NVC_REDRAW_BOTTOM;
    }

    /* status.c asks the three questions while it draws: the new answers first. */
    nvc_ls_pres = pres;
    if (parts != 0) {
        nice_view_cat_redraw(parts);
    }

    /* Our "set pixel" function is in place only during the flashes of one time-up. */
    nvc_ls_flash_set(done && now - view.done_at_ms < NVC_FLASH_END_MS, pres.flash);

    nvc_ls_self_keys_step(done, view.done_at_ms, &pres);

    if (pres.next_ms < 0) {
        lv_timer_pause(nvc_ls_timer);
    } else {
        lv_timer_set_period(nvc_ls_timer, pres.next_ms > 0 ? (uint32_t)pres.next_ms : 1);
        lv_timer_reset(nvc_ls_timer);
        lv_timer_resume(nvc_ls_timer);
    }
}

static void nvc_ls_timer_cb(lv_timer_t *timer) { nvc_ls_refresh(); }

static void nvc_ls_view_work_cb(struct k_work *work) { nvc_ls_refresh(); }

static K_WORK_DEFINE(nvc_ls_view_work, nvc_ls_view_work_cb);

/* Carry the waiting looks out, in the order they came. */
static void nvc_ls_look_work_cb(struct k_work *work) {
    if (nvc_ls_timer == NULL) {
        /* The screen is not built yet: the looks wait for nvc_left_screen_init(). */
        return;
    }

    for (;;) {
        struct nvc_ls_look entry;

        k_mutex_lock(&nvc_ls_mutex, K_FOREVER);
        if (nvc_ls_ring_n == 0) {
            k_mutex_unlock(&nvc_ls_mutex);
            return;
        }
        entry = nvc_ls_ring[0];
        nvc_ls_ring_n--;
        for (uint8_t i = 0; i < nvc_ls_ring_n; i++) {
            nvc_ls_ring[i] = nvc_ls_ring[i + 1];
        }
        k_mutex_unlock(&nvc_ls_mutex);

        nice_view_cat_show_art(entry.look, entry.store);
    }
}

static K_WORK_DEFINE(nvc_ls_look_work, nvc_ls_look_work_cb);

/*
 * Carry the waiting theme out. Keep first, show second: so after any run of calls of
 * nvc_left_screen_theme() the theme on the screen is that of the last call, and the stored theme is
 * that of the last call with "store". The two blocks with letters are drawn again only if the theme
 * on the screen is another one than before.
 */
static void nvc_ls_theme_work_cb(struct k_work *work) {
    uint8_t theme, keep, before;
    bool due, keep_due;

    if (nvc_ls_timer == NULL) {
        /* The screen is not built yet: the theme waits for nvc_left_screen_init(). */
        return;
    }

    k_mutex_lock(&nvc_ls_mutex, K_FOREVER);
    theme = nvc_ls_theme;
    due = nvc_ls_theme_due;
    keep = nvc_ls_theme_keep;
    keep_due = nvc_ls_theme_keep_due;
    nvc_ls_theme_due = false;
    nvc_ls_theme_keep_due = false;
    k_mutex_unlock(&nvc_ls_mutex);

    before = nvc_letters_theme_number();
    if (keep_due) {
        nvc_letters_keep(keep);
    }
    if (due) {
        nvc_letters_show(theme);
    }
    if (nvc_letters_theme_number() != before) {
        nice_view_cat_redraw(NVC_REDRAW_MIDDLE | NVC_REDRAW_BOTTOM);
    }
}

static K_WORK_DEFINE(nvc_ls_theme_work, nvc_ls_theme_work_cb);

/* ---------------------------------------------------------------- any thread */

void nvc_left_screen_view(const struct nvc_left_view *v) {
    k_mutex_lock(&nvc_ls_mutex, K_FOREVER);
    nvc_ls_view = *v;
    k_mutex_unlock(&nvc_ls_mutex);

    if (zmk_display_is_initialized()) {
        k_work_submit_to_queue(zmk_display_work_q(), &nvc_ls_view_work);
    }
}

void nvc_left_screen_look(uint8_t look, bool store) {
    k_mutex_lock(&nvc_ls_mutex, K_FOREVER);
    if (nvc_ls_ring_n == NVC_LS_RING) {
        /*
         * Full (the display thread is far behind). The oldest look that is only shown goes: a
         * later one is shown over it anyway. If all four are to be stored, the oldest of them
         * goes: the newer ones are stored over it. So the look that is shown in the end and the
         * look that is stored in the end are those of the last calls, always.
         */
        uint8_t drop = 0;

        for (uint8_t i = 0; i < NVC_LS_RING; i++) {
            if (!nvc_ls_ring[i].store) {
                drop = i;
                break;
            }
        }
        nvc_ls_ring_n--;
        for (uint8_t i = drop; i < nvc_ls_ring_n; i++) {
            nvc_ls_ring[i] = nvc_ls_ring[i + 1];
        }
    }
    nvc_ls_ring[nvc_ls_ring_n].look = look;
    nvc_ls_ring[nvc_ls_ring_n].store = store;
    nvc_ls_ring_n++;
    k_mutex_unlock(&nvc_ls_mutex);

    if (zmk_display_is_initialized()) {
        k_work_submit_to_queue(zmk_display_work_q(), &nvc_ls_look_work);
    }
}

void nvc_left_screen_theme(uint8_t theme, bool store) {
    k_mutex_lock(&nvc_ls_mutex, K_FOREVER);
    nvc_ls_theme = theme;
    nvc_ls_theme_due = true;
    if (store) {
        nvc_ls_theme_keep = theme;
        nvc_ls_theme_keep_due = true;
    }
    k_mutex_unlock(&nvc_ls_mutex);

    if (zmk_display_is_initialized()) {
        k_work_submit_to_queue(zmk_display_work_q(), &nvc_ls_theme_work);
    }
}

/* ---------------------------------------------------------------- display thread: for status.c */

void nvc_left_screen_init(void) {
    if (nvc_ls_timer != NULL) {
        return;
    }

    nvc_ls_timer = lv_timer_create(nvc_ls_timer_cb, 1000, NULL);
    if (nvc_ls_timer == NULL) {
        return;
    }
    lv_timer_pause(nvc_ls_timer);

    /*
     * A view, a look or a theme that came before the screen was built is taken now. (With none,
     * the three work items find nothing to do.)
     */
    k_work_submit_to_queue(zmk_display_work_q(), &nvc_ls_view_work);
    k_work_submit_to_queue(zmk_display_work_q(), &nvc_ls_look_work);
    k_work_submit_to_queue(zmk_display_work_q(), &nvc_ls_theme_work);
}

bool nvc_left_sign(char *buf, size_t len) {
    if (nvc_ls_pres.sign == NVC_SIGN_SPEED) {
        return false;
    }

    snprintf(buf, len, "%u%c", (unsigned int)nvc_ls_pres.sign_n,
             nvc_ls_pres.sign == NVC_SIGN_MIN ? 'm' : 's');
    return true;
}

int nvc_left_dial(void) {
    if (nvc_ls_pres.dial < 0) {
        return -1;
    }

    return nvc_ls_pres.dial < NVC_DIAL_STEPS ? nvc_ls_pres.dial : NVC_DIAL_STEPS - 1;
}

uint8_t nvc_left_box(void) { return nvc_ls_pres.box; }
