/*
 * SPDX-License-Identifier: MIT
 *
 * nvc_right.h - the right half: what it remembers of the messages, the VIEW that its renderer takes,
 * and the renderer.
 *
 * Plain C11. No ZMK, no Zephyr, no LVGL, no clock of its own. Three steps, each a small piece that
 * the Mac tests run unchanged:
 *
 *   message, link, own clock --(nvc_right_state.c)--> struct nvc_right_state
 *   state, own clock, own facts --(nvc_right_view() in nvc_right_state.c)--> struct nvc_right_view
 *   view, today's strip, the pictures --(nvc_right_render.c)--> 160 x 68 bits for the panel
 *
 * The view holds everything the picture depends on; the renderer is a pure function of it. All calls
 * come from ONE thread (on the keyboard: the display thread).
 */

#ifndef NVC_RIGHT_H
#define NVC_RIGHT_H

#include <stdbool.h>
#include <stdint.h>

#include "nvc_menu_def.h"
#include "nvc_msg.h"

/* ---------------------------------------------------------------- the frame */

/*
 * The renderer writes the picture the way the panel and LVGL hold it: turned. NVC_FB_ROWS rows of
 * NVC_FB_STRIDE bytes, the first column in the highest bit; a set bit is a WHITE pixel.
 * The upright screen pixel (x, y), x 0..67, y 0..159, is row x, column 159 - y.
 * A row of this buffer is one line that the display driver sends: it is one upright COLUMN.
 * (The same layout as the bitmap of an LVGL picture LV_IMG_CF_INDEXED_1BIT of 160 x 68 after its 8
 * colour bytes, so the glue shows the buffer without copying it.)
 */
#define NVC_FB_ROWS 68
#define NVC_FB_COLS 160
#define NVC_FB_STRIDE 20
#define NVC_FB_BYTES (NVC_FB_ROWS * NVC_FB_STRIDE) /* 1360 */

static inline bool nvc_fb_get(const uint8_t *fb, int x, int y) {
    int col = NVC_FB_COLS - 1 - y;
    return (fb[x * NVC_FB_STRIDE + (col >> 3)] & (0x80u >> (col & 7))) != 0;
}

static inline void nvc_fb_set(uint8_t *fb, int x, int y, bool white) {
    int col = NVC_FB_COLS - 1 - y;
    uint8_t mask = (uint8_t)(0x80u >> (col & 7));
    if (white) {
        fb[x * NVC_FB_STRIDE + (col >> 3)] |= mask;
    } else {
        fb[x * NVC_FB_STRIDE + (col >> 3)] &= (uint8_t)~mask;
    }
}

/*
 * Pixels that only the keyboard (or the test) has. Both in the turned layout of the frame.
 *   strip      today's top strip (battery, link sign) exactly as today's code drew it: NVC_FB_ROWS
 *              rows of NVC_STRIP_STRIDE bytes that hold frame columns 136..159; only columns 140..159
 *              (upright rows 19..0) are used. Byte k of a row lines up with frame byte 17 + k.
 *   pictures   the pictures of the right screen: each NVC_FB_ROWS rows of NVC_PIC_STRIDE bytes that
 *              hold frame columns 0..139 (upright rows 159..20): the bitmap of moon_art.c after its
 *              8 colour bytes, unchanged.
 */
#define NVC_STRIP_STRIDE 3
#define NVC_STRIP_BYTES (NVC_FB_ROWS * NVC_STRIP_STRIDE) /* 204 */
#define NVC_PIC_STRIDE 18
#define NVC_PIC_BYTES (NVC_FB_ROWS * NVC_PIC_STRIDE) /* 1224 */

struct nvc_right_gfx {
    const uint8_t *strip;
    const uint8_t *const *pictures;
    uint8_t picture_count;
};

/* ---------------------------------------------------------------- the right half's own facts */

struct nvc_right_facts {
    bool link_up;       /* the radio link to the left half */
    uint8_t battery;    /* own battery in percent (for the About card) */
    uint8_t stored_pic; /* number of the stored picture, 0..pictures-1 */
    uint8_t pictures;   /* number of pictures (MOON_PICTURE_COUNT), 1..16 */
    bool slide_on;      /* the right-screen carousel slides (CONFIG_NICE_VIEW_CAT_MENU_SLIDE) */
};

/* ---------------------------------------------------------------- state */

struct nvc_right_state {
    /* the menu part of the last usable message; cleared (screen NONE) when the link is lost and when
     * this half reaches "time up" by its own counting */
    uint8_t screen; /* enum nvc_screen */
    uint8_t arg;
    bool kept;
    uint8_t set_min; /* the minutes of the SET screen (from a message with tstate OFF) */

    /* the timer as this half counts it */
    uint8_t tstate;       /* enum nvc_tstate, NVC_T_OUT included */
    int64_t end_ms;       /* RUNNING: own clock at which the time is up */
    uint32_t left_ms;     /* PAUSED */
    uint32_t total_s;     /* RUNNING, PAUSED, OUT */
    int64_t done_at_ms;   /* DONE: own clock at which the time was up */
    int64_t out_until_ms; /* OUT: own clock at which the second of the candle going out is over */
    uint32_t out_sec;     /* OUT: the whole seconds that were left */

    /* kept right-hand pictures: see nvc_msg.h */
    bool epoch_known;
    uint8_t epoch_seen;

    /* a step of the right-screen carousel on its way */
    bool slide;
    uint8_t slide_from; /* picture numbers */
    uint8_t slide_to;
    int8_t slide_dir;   /* +1: the new picture comes in from the right; -1: from the left */
    int64_t slide_at_ms;
};

/* What the glue must do after a message. */
struct nvc_right_todo {
    bool store;        /* store picture number "store_pic" as this half's picture (and show it when idle) */
    uint8_t store_pic;
};

/* No message yet: today's screen. */
void nvc_right_init(struct nvc_right_state *s);

/* A message arrived. One with another version or with unknown values changes nothing. */
void nvc_right_msg(struct nvc_right_state *s, const struct nvc_wire *w, int64_t now_ms,
                   const struct nvc_right_facts *f, struct nvc_right_todo *todo);

/* The link came up or went down (call it on every change of f->link_up). */
void nvc_right_link(struct nvc_right_state *s, bool up, int64_t now_ms);

/* Own counting: running -> time up, time up -> off, going out -> off, the end of a slide. */
void nvc_right_time(struct nvc_right_state *s, int64_t now_ms, const struct nvc_right_facts *f);

/* Milliseconds until the picture can change by itself (the glue sleeps this long, then calls
 * nvc_right_time() and renders); -1: it cannot. Never 0. */
int32_t nvc_right_next_ms(const struct nvc_right_state *s, int64_t now_ms,
                          const struct nvc_right_facts *f);

/* ---------------------------------------------------------------- the view */

enum nvc_scene {
    NVC_SCENE_PICTURE = 0,   /* the stored picture (today's body) */
    NVC_SCENE_CAR_RIGHT = 1, /* a candidate picture, or two pictures on the way */
    NVC_SCENE_LIST = 2,
    NVC_SCENE_CAR_LEFT = 3,  /* the card */
    NVC_SCENE_CLOCK = 4,
    NVC_SCENE_ABOUT = 5,
    NVC_SCENE_TIMER = 6,     /* the candle scene; which one: "candle" */
    NVC_SCENE_CAR_LETTERS = 7 /* the card of the lettering chooser */
};

enum nvc_strip {
    NVC_STRIP_TODAY = 0,     /* today's strip, untouched */
    NVC_STRIP_HOURGLASS = 1, /* today's strip and the hourglass */
    NVC_STRIP_PAUSE = 2,     /* today's strip and the two bars */
    NVC_STRIP_PLACE = 3      /* a dark strip with the place in the carousel */
};

enum nvc_candle {
    NVC_CANDLE_SET = 0,     /* unlit, whole, SET, ears and arrow heads on the box, kitten lit dimly */
    NVC_CANDLE_RUNNING = 1, /* flame, kitten asleep in white light, three Z */
    NVC_CANDLE_PAUSED = 2,  /* small flame, kitten awake in dim light */
    NVC_CANDLE_DONE = 3,    /* lights on */
    NVC_CANDLE_OUT = 4      /* just broken off: smoke, kitten awake in dim light */
};

/* tView() of the preview, the right-hand part, with every time already turned into what is shown. */
struct nvc_right_view {
    bool today;     /* true: the picture is exactly today's screen (today's strip, the stored picture);
                       the glue then shows today's own screen objects and need not render */
    uint8_t scene;  /* enum nvc_scene */
    uint8_t strip;  /* enum nvc_strip */
    bool flash;     /* rows 20..159 light-for-dark */

    /* PICTURE, CAR_RIGHT */
    uint8_t pic;        /* the picture that shows (or comes in) */
    uint8_t slide_k;    /* 0: no slide; 1 or 2: the first or second picture on the way */
    uint8_t slide_from; /* the picture that leaves */
    int8_t slide_dir;

    /* CAR_RIGHT, CAR_LEFT, CAR_LETTERS */
    uint8_t place;   /* "3" of 3/10 */
    uint8_t place_n; /* "10" */
    bool kept;       /* the half-second mark: no arrow heads, the mark before the place */
    uint8_t look;    /* CAR_LEFT: number of the look, for its name */
    uint8_t theme;   /* CAR_LETTERS: number of the lettering theme, for its name */

    /* LIST */
    uint8_t list; /* enum nvc_list */
    uint8_t sel;

    /* TIMER, and the header line and grey boards of the two timer lists */
    uint8_t candle;   /* enum nvc_candle */
    uint32_t sec;     /* whole seconds left; SET: minutes x 60; DONE: 0; OUT: what was left */
    uint32_t total_s; /* whole length; SET: minutes x 60 */
    bool flame_b;     /* RUNNING: the second flame picture (total_s - sec is odd) */
    bool colon_off;   /* DONE: the colon of 0:00 is hidden */
    bool mouth_shut;  /* DONE: the kitten's mouth is shut */

    /* CLOCK */
    uint8_t hour;

    /* ABOUT */
    uint8_t battery_left;
    uint8_t battery_right;
};

/* Pure function of its arguments. */
void nvc_right_view(const struct nvc_right_state *s, int64_t now_ms, const struct nvc_right_facts *f,
                    struct nvc_right_view *v);

/* ---------------------------------------------------------------- the renderer */

/*
 * Draws the whole screen for this view into fb (NVC_FB_BYTES bytes). Pure: no state, no clock, the
 * same view gives the same bytes. It draws every scene, today's included (v->today), so that the
 * tests can compare all of them with the page.
 */
void nvc_right_render(const struct nvc_right_view *v, const struct nvc_right_gfx *g, uint8_t *fb);

#endif /* NVC_RIGHT_H */
