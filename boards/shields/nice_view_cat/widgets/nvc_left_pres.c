/*
 * SPDX-License-Identifier: MIT
 *
 * nvc_left_pres.c - what the left screen shows of a timer at one moment: the hanging sign, the white
 * dial, the layer box, and at time up the flash and the cat's own keys. The left-hand part of tView()
 * of the preview.
 *
 * Plain C, no ZMK, no Zephyr, no LVGL. One pure function: it reads its two inputs, writes its output
 * and keeps nothing. That is why it has a file of its own: the menu core (nvc_menu_core.c) runs on
 * the system work queue, while this function is called on the display thread (nvc_left_screen.c)
 * with the view that the core handed over and the present time.
 *
 * Every time and every limit comes from nvc_menu_def.h; the numbers in the comments are today's.
 */

#include <string.h>

#include "nvc_core.h"

/* Time up: the cat rests this long after the time was up (its last own key, then the rest: 11500). */
#define NVC_PRES_REST_AT_MS \
    (NVC_TYPE_FIRST_MS + (NVC_TYPE_COUNT - 1) * NVC_TYPE_EVERY_MS + NVC_TYPE_REST_MS)

/*
 * Two things the code below relies on. If a number of nvc_menu_def.h is ever changed so that one of
 * them no longer holds, the build stops here (an array of size -1), and the code must be worked out
 * anew.
 *
 * 1. next_ms at time up (nvc_pres_done): until the cat rests, every change falls on one grid of
 *    NVC_FLASH_MS (the flashes, the cat's keys, the blinking of the box, the rest itself); from then
 *    on only the box blinks.
 * 2. The numbers fit their fields: the minutes and the cat's keys 8 bits, the dial 8 bits with a
 *    sign, twelve times the longest whole length 32 bits.
 */
#define NVC_PRES_GRID_HOLDS                                                                  \
    (NVC_FLASH_MS > 0 && NVC_BLINK_MS > 0 && NVC_TYPE_EVERY_MS > 0 && NVC_TYPE_COUNT >= 1 && \
     NVC_TYPE_FIRST_MS % NVC_FLASH_MS == 0 && NVC_TYPE_EVERY_MS % NVC_FLASH_MS == 0 &&       \
     NVC_TYPE_REST_MS % NVC_FLASH_MS == 0 && NVC_BLINK_MS % NVC_FLASH_MS == 0 &&             \
     NVC_FLASH_END_MS % NVC_FLASH_MS == 0 && NVC_PRES_REST_AT_MS >= NVC_FLASH_END_MS)
#define NVC_PRES_NUMBERS_FIT                                                     \
    (NVC_LEFT_HIGH_MS <= 255 * 60000 && NVC_TYPE_COUNT <= 255 &&                 \
     NVC_DIAL_STEPS >= 1 && NVC_DIAL_STEPS <= 127 && NVC_TOTAL_HIGH_S >= 1 &&    \
     NVC_TOTAL_HIGH_S <= UINT32_MAX / NVC_DIAL_STEPS)
typedef char nvc_pres_grid_holds[NVC_PRES_GRID_HOLDS ? 1 : -1];
typedef char nvc_pres_numbers_fit[NVC_PRES_NUMBERS_FIT ? 1 : -1];

/* Milliseconds from one moment to a later one; 0 if it is not later. Right for any two moments. */
static uint64_t nvc_pres_ms_between(int64_t from_ms, int64_t to_ms) {
    return to_ms > from_ms ? (uint64_t)to_ms - (uint64_t)from_ms : 0u;
}

/* The hanging sign of a timer that is on: minutes, rounded up, while more than one minute is left
 * ("60m" .. "2m"), then seconds ("60s" .. "1s"). */
static void nvc_pres_sign(uint32_t sec, struct nvc_left_pres *p) {
    if (sec > 60u) {
        p->sign = NVC_SIGN_MIN;
        p->sign_n = (uint8_t)nvc_cdiv(sec, 60u);
    } else {
        p->sign = NVC_SIGN_SEC;
        p->sign_n = (uint8_t)sec;
    }
}

/* The step of the white dial: how many twelfths of the whole length are gone, 0..11. */
static int8_t nvc_pres_dial(uint32_t total_s, uint32_t sec) {
    uint32_t step;

    if (total_s > NVC_TOTAL_HIGH_S) {
        total_s = NVC_TOTAL_HIGH_S; /* the core never tells more */
    }
    if (sec >= total_s) {
        return 0; /* nothing is gone yet (and a length of 0 is never divided by) */
    }
    step = nvc_idiv(NVC_DIAL_STEPS * (total_s - sec), total_s);
    return (int8_t)(step < NVC_DIAL_STEPS ? step : NVC_DIAL_STEPS - 1u);
}

/* A timer that is on, running or paused. left_ms: what is left of it at this moment; 0 if a running
 * timer's end has passed (the view is a moment old: the core's "time up" follows at once). */
static void nvc_pres_timer(const struct nvc_left_view *v, uint64_t left_ms, struct nvc_left_pres *p) {
    /* never more than the longest time a timer can have left: the sign never needs more than "60m" */
    uint32_t left = left_ms > NVC_LEFT_HIGH_MS ? (uint32_t)NVC_LEFT_HIGH_MS : (uint32_t)left_ms;
    uint32_t sec = nvc_sec_of_ms(left); /* whole seconds, rounded up, at least 1 */
    uint32_t next;

    nvc_pres_sign(sec, p);
    p->dial = nvc_pres_dial(v->total_s, sec);
    if (v->tstate == NVC_T_PAUSED) {
        if (!v->menu_open) {
            p->box = NVC_BOX_PAUSED;
        }
        return; /* a paused timer changes nothing by itself */
    }
    /* Running: the next change is the next whole second; in the last second it is the end itself,
     * and after the end the next millisecond. */
    next = left - (sec - 1u) * 1000u;
    p->next_ms = next > 0u ? (int32_t)next : 1;
}

/* Time up. since_ms: how long ago. */
static void nvc_pres_done(uint64_t since_ms, struct nvc_left_pres *p) {
    p->sign = NVC_SIGN_SEC; /* "0s" */
    p->sign_n = 0;
    p->box = NVC_BOX_TIME_UP;
    if (since_ms < NVC_FLASH_END_MS) {
        /* the flashes: light-for-dark in every second quarter of a second */
        p->flash = (since_ms / NVC_FLASH_MS) % 2u == 1u;
    } else if (((since_ms - NVC_FLASH_END_MS) / NVC_BLINK_MS) % 2u == 1u) {
        /* after the flashes the box blinks: light-for-dark in every second second */
        p->box = NVC_BOX_TIME_UP_INV;
    }
    if (since_ms >= NVC_TYPE_FIRST_MS) {
        uint64_t keys = (since_ms - NVC_TYPE_FIRST_MS) / NVC_TYPE_EVERY_MS + 1u;

        p->self_keys = (uint8_t)(keys < NVC_TYPE_COUNT ? keys : NVC_TYPE_COUNT);
    }
    if (since_ms < NVC_PRES_REST_AT_MS) {
        p->next_ms = (int32_t)(NVC_FLASH_MS - since_ms % NVC_FLASH_MS);
    } else {
        p->self_rest = true;
        p->next_ms = (int32_t)(NVC_BLINK_MS - (since_ms - NVC_FLASH_END_MS) % NVC_BLINK_MS);
    }
}

void nvc_left_present(const struct nvc_left_view *v, int64_t now_ms, struct nvc_left_pres *p) {
    /* No timer: today's screen, and nothing changes by itself. Every byte of *p is written (also
     * the unused ones between its fields), so two presentations may be compared as a whole. */
    memset(p, 0, sizeof(*p));
    p->sign = NVC_SIGN_SPEED;
    p->dial = -1;
    p->box = NVC_BOX_LAYER; /* the name of the layer; "Menu" while the menu is open */
    p->next_ms = -1;

    switch (v->tstate) {
    case NVC_T_RUNNING:
        nvc_pres_timer(v, nvc_pres_ms_between(now_ms, v->end_ms), p);
        break;
    case NVC_T_PAUSED:
        nvc_pres_timer(v, v->left_ms, p);
        break;
    case NVC_T_DONE:
        nvc_pres_done(nvc_pres_ms_between(v->done_at_ms, now_ms), p);
        break;
    default: /* NVC_T_OFF, and anything the core never tells */
        break;
    }
}
