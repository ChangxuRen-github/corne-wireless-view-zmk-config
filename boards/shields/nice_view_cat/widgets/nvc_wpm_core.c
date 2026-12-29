/*
 * SPDX-License-Identifier: MIT
 *
 * nvc_wpm_core.c - the typing speed over a window that slides, counted in slices (nvc_wpm_core.h
 * says what the speed is and what a call needs).
 *
 * Plain C: no ZMK, no Zephyr, no clock of its own, whole numbers only. Nothing here waits, and
 * nothing is remembered outside struct nvc_wpm_core.
 */

#include <string.h>

#include "nvc_wpm_core.h"

#define NVC_WC_RING (NVC_WPM_SLICES + 1)

uint8_t nvc_wpm_core_time(struct nvc_wpm_core *c, int64_t now_ms) {
    uint32_t wpm;

    if (c->keys == 0) {
        return 0;
    }

    /* The slices alone would hold the last key for up to a step longer than the window. */
    if (now_ms - c->last_key_ms >= NVC_WPM_WINDOW_MS) {
        memset(c->slice, 0, sizeof(c->slice));
        c->keys = 0;
        return 0;
    }

    /* At most NVC_WPM_SLICES rounds: the last key is younger than the window. */
    while (now_ms >= c->slice_end_ms) {
        c->open = (uint8_t)((c->open + 1) % NVC_WC_RING);
        c->keys -= c->slice[c->open];
        c->slice[c->open] = 0;
        c->slice_end_ms += NVC_WPM_STEP_MS;
    }

    wpm = (c->keys - c->slice[c->open]) * 60000u / (NVC_WPM_WORD_KEYS * NVC_WPM_WINDOW_MS);
    return wpm > NVC_WPM_MAX ? NVC_WPM_MAX : (uint8_t)wpm;
}

void nvc_wpm_core_key(struct nvc_wpm_core *c, int64_t now_ms) {
    (void)nvc_wpm_core_time(c, now_ms);

    if (c->keys == 0) {
        /* The first key after a rest: the slices start with it. */
        c->slice_end_ms = now_ms + NVC_WPM_STEP_MS;
    }
    if (c->slice[c->open] < UINT8_MAX) {
        c->slice[c->open]++;
        c->keys++;
    }
    c->last_key_ms = now_ms;
}

int64_t nvc_wpm_core_deadline(const struct nvc_wpm_core *c) {
    int64_t empty_ms = c->last_key_ms + NVC_WPM_WINDOW_MS;

    if (c->keys == 0) {
        return NVC_WPM_NEVER;
    }
    return empty_ms < c->slice_end_ms ? empty_ms : c->slice_end_ms;
}
