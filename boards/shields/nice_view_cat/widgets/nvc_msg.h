/*
 * SPDX-License-Identifier: MIT
 *
 * nvc_msg.h - the one message from the left half to the right half: the WHOLE state, every time.
 *
 * It travels as an invocation of the key action "nvc_scr" on the right half through ZMK's
 * zmk_split_central_invoke_behavior(): two 32-bit parameters, the 8-bit "position" of the event, and
 * "pressed" (always true). Proof that all 72 bits arrive: zmk/app/src/split/central.c:87-110,
 * src/split/bluetooth/central.c:1047-1066, include/zmk/split/bluetooth/service.h:21-32,
 * src/split/bluetooth/service.c:408-429, src/split/peripheral.c:33-48.
 *
 * Plain C11, no ZMK. Used by nvc_menu_core.c (pack), nvc_right_state.c (unpack) and the tests.
 *
 * Bit layout (bit 0 = least significant):
 *
 *   p1 (param1)   0-3    version      NVC_MENU_VERSION of the sender
 *                 4-7    screen       enum nvc_screen
 *                 8-10   tstate       enum nvc_tstate (0 off, 1 running, 2 paused, 3 time up, 4 broken off)
 *                 11-17  arg          depends on screen, see below
 *                 18     kept         a carousel or chooser shows the half-second mark of a kept choice
 *                 19-20  keep_epoch   0 = no right-hand picture was kept since the left half started;
 *                                     else 1, 2, 3, 1, ... : one step for every kept right-hand picture
 *                 21-24  keep_off     the steps (0 to 15) that the kept picture was ahead of the stored one
 *                 25-31  0            free (later: the marked line of a choice list, MAC or WIN)
 *   p2 (param2)   0-21   time_ms      depends on tstate, see below
 *                 22-31  total_s, bits 0-9
 *   pos           0-7    total_s, bits 10-17
 *
 *   arg by screen:   NONE, TIMER   0
 *                    LIST          bits 0-3 the chosen line, bits 4-6 enum nvc_list
 *                    CAR_RIGHT     steps forward from the right half's stored picture, 0 to (pictures - 1)
 *                    CAR_LEFT      number of the look that the left screen shows, 0 to (looks - 1)
 *                    CAR_LETTERS   number of the lettering theme that the left screen shows,
 *                                  0 to (NVC_THEME_COUNT - 1), in the order of NVC_THEMES (version 2)
 *                    CLOCK         the hour of the keyboard's clock, 0 to 23
 *                    ABOUT         battery of the left half in percent, 0 to 100
 *
 *   time_ms / total_s by tstate:
 *                    OFF       minutes set x 60000        / minutes set x 60
 *                    RUNNING   milliseconds left          / whole length in seconds
 *                    PAUSED    milliseconds left          / whole length in seconds
 *                    DONE      milliseconds since time up / 0
 *                    OUT       bits 0-11 whole seconds that were left, bits 12-21 milliseconds since the
 *                              break (0 to 1000)          / whole length in seconds at the break
 */

#ifndef NVC_MSG_H
#define NVC_MSG_H

#include <stdbool.h>
#include <stdint.h>

#include "nvc_menu_def.h"

/* Name of the devicetree node (and so of the device) of the receiving key action. At most 8 letters:
 * the packet has 9 bytes for the name (ZMK_SPLIT_RUN_BEHAVIOR_DEV_LEN). */
#define NVC_SCR_BEHAVIOR_NAME "nvc_scr"

struct nvc_msg {
    uint8_t version;    /* 0..15 */
    uint8_t screen;     /* enum nvc_screen */
    uint8_t tstate;     /* enum nvc_tstate */
    uint8_t arg;        /* 0..127 */
    bool kept;
    uint8_t keep_epoch; /* 0..3 */
    uint8_t keep_off;   /* 0..15 */
    uint32_t time_ms;   /* 0..NVC_MSG_TIME_MAX */
    uint32_t total_s;   /* 0..NVC_TOTAL_HIGH_S */
};

struct nvc_wire {
    uint32_t p1;  /* binding.param1 */
    uint32_t p2;  /* binding.param2 */
    uint8_t pos;  /* event.position */
};

#define NVC_MSG_TIME_MAX 0x3FFFFFu /* 22 bits: 4,194,303 ms */
#define NVC_MSG_ARG_MAX 127u
#define NVC_MSG_KEEP_OFF_MAX 15u   /* so at most 16 right-hand pictures, 16 looks and 16 themes */

/* arg of a LIST screen */
static inline uint8_t nvc_arg_list(enum nvc_list list, uint8_t sel) {
    return (uint8_t)(((unsigned)list & 7u) << 4 | (sel & 15u));
}
static inline enum nvc_list nvc_arg_list_id(uint8_t arg) { return (enum nvc_list)((arg >> 4) & 7u); }
static inline uint8_t nvc_arg_list_sel(uint8_t arg) { return (uint8_t)(arg & 15u); }

/* time_ms of tstate OUT */
static inline uint32_t nvc_out_time(uint32_t sec_left, uint32_t age_ms) {
    if (sec_left > 4095u) {
        sec_left = 4095u;
    }
    if (age_ms > 1023u) {
        age_ms = 1023u;
    }
    return sec_left | (age_ms << 12);
}
static inline uint32_t nvc_out_sec(uint32_t time_ms) { return time_ms & 4095u; }
static inline uint32_t nvc_out_age(uint32_t time_ms) { return (time_ms >> 12) & 1023u; }

/* Values out of range are cut to their field (time_ms and total_s are cut to their largest value). */
static inline struct nvc_wire nvc_msg_pack(const struct nvc_msg *m) {
    struct nvc_wire w;
    uint32_t t = m->time_ms > NVC_MSG_TIME_MAX ? NVC_MSG_TIME_MAX : m->time_ms;
    uint32_t total = m->total_s > NVC_TOTAL_HIGH_S ? (uint32_t)NVC_TOTAL_HIGH_S : m->total_s;

    w.p1 = ((uint32_t)m->version & 15u) | ((uint32_t)m->screen & 15u) << 4 |
           ((uint32_t)m->tstate & 7u) << 8 | ((uint32_t)m->arg & 127u) << 11 |
           (m->kept ? 1u : 0u) << 18 | ((uint32_t)m->keep_epoch & 3u) << 19 |
           ((uint32_t)m->keep_off & 15u) << 21;
    w.p2 = t | (total & 1023u) << 22;
    w.pos = (uint8_t)(total >> 10);
    return w;
}

static inline struct nvc_msg nvc_msg_unpack(const struct nvc_wire *w) {
    struct nvc_msg m;

    m.version = (uint8_t)(w->p1 & 15u);
    m.screen = (uint8_t)((w->p1 >> 4) & 15u);
    m.tstate = (uint8_t)((w->p1 >> 8) & 7u);
    m.arg = (uint8_t)((w->p1 >> 11) & 127u);
    m.kept = ((w->p1 >> 18) & 1u) != 0;
    m.keep_epoch = (uint8_t)((w->p1 >> 19) & 3u);
    m.keep_off = (uint8_t)((w->p1 >> 21) & 15u);
    m.time_ms = w->p2 & NVC_MSG_TIME_MAX;
    m.total_s = (w->p2 >> 22) | (uint32_t)w->pos << 10;
    return m;
}

static inline bool nvc_wire_equal(const struct nvc_wire *a, const struct nvc_wire *b) {
    return a->p1 == b->p1 && a->p2 == b->p2 && a->pos == b->pos;
}

/* True when the right half may use the message: the version is this firmware's, and the screen, the
 * timer state and the reserved bits are known values. Anything else is ignored as a whole. */
static inline bool nvc_msg_usable(const struct nvc_wire *w) {
    struct nvc_msg m = nvc_msg_unpack(w);

    return m.version == NVC_MENU_VERSION && m.screen < NVC_SCR_COUNT && m.tstate <= NVC_T_OUT &&
           (w->p1 >> 25) == 0u;
}

#endif /* NVC_MSG_H */
