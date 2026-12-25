/*
 * SPDX-License-Identifier: MIT
 *
 * nvc_core.h - the menu core of the left half: the menu, the timer, and what both screens are told.
 *
 * Plain C11. No ZMK, no Zephyr, no LVGL, no clock of its own: every call is given the time in
 * milliseconds (on the keyboard k_uptime_get(), in the tests a number moved by hand), and everything
 * the core does to the outside goes through the hooks below. It is compiled for the left half
 * (nvc_menu_core.c) and, unchanged, for the tests on the Mac.
 *
 * This header fixes the names; the rules "state x input -> new state, outputs" are in
 * nvc_menu_core.c. All functions must be called from ONE thread (on the keyboard: the system work
 * queue). nvc_left_present() is the exception: it is a pure function (nvc_left_pres.c) and is called
 * on the display thread.
 *
 * How a call works, always in this order:
 *   1. every time limit that has passed (now >= its moment) is carried out, the earliest first
 *      (nvc_core_time() does only this step);
 *   2. the input of the call is carried out;
 *   3. outputs, each at most once per call: menu_layer() if the menu opened or closed; left_view() if
 *      the left view changed; send() if the message changed or a resend is due.
 */

#ifndef NVC_CORE_H
#define NVC_CORE_H

#include <stdbool.h>
#include <stdint.h>

#include "nvc_menu_def.h"
#include "nvc_msg.h"

#define NVC_NEVER INT64_MAX /* "no such moment" */
#define NVC_STACK_MAX 3     /* first list -> Pictures -> a carousel (first list -> Letters is 2) */

/* ---------------------------------------------------------------- the left screen */

/* What the left screen needs to know. A copy of core fields; handed over by the hook left_view(). */
struct nvc_left_view {
    bool menu_open;     /* (the word "Menu" in the layer box comes from the Menu layer itself) */
    uint8_t tstate;     /* NVC_T_OFF, NVC_T_RUNNING, NVC_T_PAUSED or NVC_T_DONE; never NVC_T_OUT */
    int64_t end_ms;     /* RUNNING: the moment the time is up */
    uint32_t left_ms;   /* PAUSED: what is left */
    uint32_t total_s;   /* RUNNING, PAUSED: the whole length in seconds */
    int64_t done_at_ms; /* DONE: the moment the time was up */
};

enum nvc_sign {
    NVC_SIGN_SPEED = 0, /* today's hanging sign: the typing speed */
    NVC_SIGN_MIN = 1,   /* "<n>m", n = 2..60 (minutes rounded up; from 60 seconds on the sign counts seconds) */
    NVC_SIGN_SEC = 2    /* "<n>s", n = 0..60 */
};

enum nvc_box {
    NVC_BOX_LAYER = 0,     /* today's layer box: the name of the highest layer ("Menu" while the menu is open) */
    NVC_BOX_PAUSED = 1,    /* NVC_W_PAUSED */
    NVC_BOX_TIME_UP = 2,   /* NVC_W_TIME_UP, dark on light */
    NVC_BOX_TIME_UP_INV = 3 /* NVC_W_TIME_UP, the white field of the box light-for-dark */
};

/* What the left screen shows at one moment. tView() of the preview, the left-hand part. */
struct nvc_left_pres {
    uint8_t sign;      /* enum nvc_sign */
    uint8_t sign_n;
    int8_t dial;       /* -1: today's hour dial; 0..11: the white timer dial at this step */
    uint8_t box;       /* enum nvc_box */
    bool flash;        /* rows 20..159 light-for-dark */
    uint8_t self_keys; /* DONE: how many own key presses of the cat are due by now, 0..NVC_TYPE_COUNT */
    bool self_rest;    /* DONE: the cat's rest after its last own key is due */
    int32_t next_ms;   /* milliseconds until this can change by itself; -1: it cannot */
};

/* Pure function. now_ms must not be earlier than the moment the view was made. */
void nvc_left_present(const struct nvc_left_view *v, int64_t now_ms, struct nvc_left_pres *p);

/* ---------------------------------------------------------------- hooks */

struct nvc_hooks {
    /* Switch the Menu layer of the keymap on or off. */
    void (*menu_layer)(void *user, bool on);
    /* Send this message to the right half (it may be lost; the core sends again by itself). */
    void (*send)(void *user, const struct nvc_wire *w);
    /* The left view changed. */
    void (*left_view)(void *user, const struct nvc_left_view *v);
    /* Number of the look that is stored for the left screen, 0..looks-1. */
    uint8_t (*look_stored)(void *user);
    /* Show this look on the left screen without storing it (a candidate, or the one from before). */
    void (*look_show)(void *user, uint8_t look);
    /* Store this look (it is the one that is shown). */
    void (*look_keep)(void *user, uint8_t look);
    /* Move the keyboard's clock by +1 or -1 hour, the way the System keys do. */
    void (*clock_step)(void *user, int hours);
    /* Number of the lettering theme that is stored for the left screen (or, with nothing stored, the
     * theme of the setting), 0..themes-1. */
    uint8_t (*theme_stored)(void *user);
    /* Show this theme on the left screen without storing it (a candidate, or the one from before). */
    void (*theme_show)(void *user, uint8_t theme);
    /* Store this theme (it is the one that is shown). */
    void (*theme_keep)(void *user, uint8_t theme);
};

struct nvc_core_cfg {
    uint8_t looks;    /* number of looks of the left screen (CAT_ART_COUNT), 1..16 */
    uint8_t pictures; /* number of pictures of the right screen (MOON_PICTURE_COUNT), 1..16 */
    uint8_t themes;   /* number of lettering themes (NVC_THEME_COUNT), 1..16 */
};

/* ---------------------------------------------------------------- state (read it, never write it) */

/* One screen of the menu. The preview's screenFor(). */
struct nvc_frame {
    uint8_t screen; /* NVC_SCR_LIST (list HOME or PICTURES), NVC_SCR_CAR_LEFT, NVC_SCR_CAR_RIGHT,
                       NVC_SCR_CAR_LETTERS, NVC_SCR_TIMER, NVC_SCR_CLOCK or NVC_SCR_ABOUT */
    uint8_t list;   /* LIST: NVC_LIST_HOME or NVC_LIST_PICTURES */
    uint8_t sel;    /* LIST: the chosen line. TIMER: the chosen board of its list of choices */
    uint8_t before; /* CAR_LEFT: the look that was on before (Esc brings it back).
                       CAR_LETTERS: the theme that was on before */
    bool candle;    /* TIMER: just started or continued: the candle scene shows, not the choices */
};

struct nvc_core {
    const struct nvc_hooks *hooks;
    void *user;
    struct nvc_core_cfg cfg;

    /* the menu (M of the preview) */
    uint8_t depth;                         /* 0: closed; else the number of screens on the stack */
    struct nvc_frame stack[NVC_STACK_MAX]; /* stack[depth - 1] is the screen that is shown */
    int64_t last_key_ms;                   /* the last menu key; the menu closes NVC_IDLE_MS later */
    int64_t auto_close_ms;                 /* NVC_NEVER, or the end of the two seconds after a start */
    int64_t ack_until_ms;                  /* NVC_NEVER, or the end of the half-second mark */

    /* the timer (T of the preview) */
    uint8_t tstate;      /* NVC_T_OFF, NVC_T_RUNNING, NVC_T_PAUSED, NVC_T_DONE */
    uint8_t set_min;     /* the minutes chosen in SET: 5, 10, ... 60 */
    int64_t end_ms;      /* RUNNING */
    uint32_t left_ms;    /* PAUSED */
    uint32_t total_s;    /* RUNNING, PAUSED */
    int64_t done_at_ms;  /* DONE */
    int64_t broke_at_ms; /* NVC_NEVER, or the moment a timer was broken off (for NVC_BROKE_MS) */
    uint32_t broke_sec;  /* ... the whole seconds that were left then */
    uint32_t broke_total_s;

    /* the pictures */
    uint8_t look_shown; /* CAR_LEFT open: the look on the left screen right now */
    uint8_t theme_shown; /* CAR_LETTERS open: the lettering theme on the left screen right now */
    uint8_t right_off;  /* CAR_RIGHT open: steps forward from the right half's stored picture */
    uint8_t keep_epoch; /* see nvc_msg.h */
    uint8_t keep_off;

    /* facts from outside */
    bool link_up;
    uint8_t hour;       /* the hour the left screen shows, 0..23 */
    uint8_t battery;    /* left half, percent */

    /* what was told last */
    bool layer_on;
    bool view_told;
    struct nvc_left_view view;
    bool sent_any;
    struct nvc_wire sent;      /* the last message handed to send() */
    int64_t sent_anchor_ms;    /* its fixed moment: end_ms, done_at_ms, broke_at_ms, or 0 */
    int64_t resend_ms;         /* the next resend "by the clock" */
    int64_t link_resend_ms[2]; /* NVC_NEVER, or the two resends after the right half connected */
};

/* ---------------------------------------------------------------- calls */

/* Menu closed, no timer, 10 minutes set, link down, hour 12, battery 0. Calls no hook. */
void nvc_core_init(struct nvc_core *c, const struct nvc_core_cfg *cfg, const struct nvc_hooks *hooks,
                   void *user, int64_t now_ms);

/* A key. NVC_IN_OTHER changes nothing. */
void nvc_core_input(struct nvc_core *c, enum nvc_input in, int64_t now_ms);

/* Time has passed: carry out what is due. Call it at (or soon after) nvc_core_deadline(). */
void nvc_core_time(struct nvc_core *c, int64_t now_ms);

/* The radio link to the right half came up or went down. */
void nvc_core_link(struct nvc_core *c, bool up, int64_t now_ms);

/* The hour on the left screen changed (also once at the start). */
void nvc_core_hour(struct nvc_core *c, uint8_t hour, int64_t now_ms);

/* The battery level of the left half changed (also once at the start). */
void nvc_core_battery(struct nvc_core *c, uint8_t percent, int64_t now_ms);

/* The earliest moment at which nvc_core_time() has something to do; NVC_NEVER if none. */
int64_t nvc_core_deadline(const struct nvc_core *c);

/* The message that describes the state at this moment (what send() would be given). */
void nvc_core_msg(const struct nvc_core *c, int64_t now_ms, struct nvc_msg *m);

/* Whole seconds left of a running or paused timer, rounded up, at least 1 (secLeft() of the preview);
 * 0 in every other state. */
uint32_t nvc_core_sec_left(const struct nvc_core *c, int64_t now_ms);

static inline bool nvc_core_is_open(const struct nvc_core *c) { return c->depth > 0; }

/* A menu is open, a timer is on (running, paused, time up) or one was broken off a moment ago. */
static inline bool nvc_core_is_active(const struct nvc_core *c) {
    return c->depth > 0 || c->tstate != NVC_T_OFF || c->broke_at_ms != NVC_NEVER;
}

/* The whole-number arithmetic (nvc_idiv, nvc_cdiv, nvc_rdiv, nvc_sec_of_ms) is in nvc_menu_def.h. */

#endif /* NVC_CORE_H */
