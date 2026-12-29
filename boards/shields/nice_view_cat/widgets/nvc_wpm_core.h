/*
 * SPDX-License-Identifier: MIT
 *
 * nvc_wpm_core.h - the typing speed for the hanging sign of the left screen, in words per minute.
 *
 * Plain C11. No ZMK, no Zephyr, no clock of its own: every call is given the time in milliseconds
 * (on the keyboard k_uptime_get(), in the tests a number moved by hand). It is compiled for the
 * left half (nvc_wpm_core.c) and, unchanged, for the tests on the Mac. All functions must be called
 * from ONE thread (on the keyboard: the system work queue), with a time that never goes back.
 *
 * The speed is that of the last NVC_WPM_WINDOW_MS: a window that slides. It is cut into slices of
 * NVC_WPM_STEP_MS and the keys are counted slice by slice, so a new number is due once a step, when
 * a slice is over:
 *
 *     speed = keys in the window x 60000 / (NVC_WPM_WORD_KEYS x NVC_WPM_WINDOW_MS)
 *
 * The slices start at the first key after a rest, not at fixed times of the clock: the same typing
 * gives the same numbers whenever it begins. Once no key has come for a whole window the speed is 0
 * and nothing is due until the next key.
 */

#ifndef NVC_WPM_CORE_H
#define NVC_WPM_CORE_H

#include <stdint.h>

/*
 * The two settings of corne.conf. The keyboard's build always has them: Kconfig.defconfig gives
 * their defaults and ranges, and CMakeLists.txt stops the build when the window is not two or more
 * whole steps. A test on the Mac names them on its compiler line.
 */
#define NVC_WPM_WINDOW_MS CONFIG_NICE_VIEW_CAT_WPM_WINDOW_MS
#define NVC_WPM_STEP_MS CONFIG_NICE_VIEW_CAT_WPM_STEP_MS
#define NVC_WPM_SLICES (NVC_WPM_WINDOW_MS / NVC_WPM_STEP_MS)

#define NVC_WPM_WORD_KEYS 5 /* five keys are a word, as ZMK counts */
#define NVC_WPM_MAX 255     /* the sign has room for three digits, the screen's state one byte */
#define NVC_WPM_NEVER INT64_MAX /* "no such moment" */

/*
 * What the code relies on: whole slices; two at least, so that a key is shown before its window is
 * over; few enough for the fields "open" and "keys"; and a window so short that a slice which has
 * counted to 255, where it stops, means NVC_WPM_MAX by itself.
 */
#if NVC_WPM_STEP_MS < 1 || NVC_WPM_SLICES < 2 || NVC_WPM_SLICES > 254 ||                           \
    NVC_WPM_WINDOW_MS % NVC_WPM_STEP_MS != 0 || NVC_WPM_WINDOW_MS > 60000 / NVC_WPM_WORD_KEYS
#error "nvc_wpm_core.h: the window must be 2 to 254 whole steps and at most 12 seconds"
#endif

/* Read it, never write it. All zero is the core at rest: a static one needs no start. */
struct nvc_wpm_core {
    int64_t slice_end_ms; /* the open slice is over at this moment */
    int64_t last_key_ms;
    uint16_t keys; /* in all slices together */
    uint8_t open;  /* the slice that takes the keys now; the window is the NVC_WPM_SLICES before it,
                      going round */
    uint8_t slice[NVC_WPM_SLICES + 1];
};

void nvc_wpm_core_key(struct nvc_wpm_core *c, int64_t now_ms);

/* Time has passed: the slices that are over are closed. Returns the speed, 0 to NVC_WPM_MAX; it is
 * another number at nvc_wpm_core_deadline() at the earliest. */
uint8_t nvc_wpm_core_time(struct nvc_wpm_core *c, int64_t now_ms);

/* The moment at which nvc_wpm_core_time() has something to do; NVC_WPM_NEVER while the window is
 * empty. */
int64_t nvc_wpm_core_deadline(const struct nvc_wpm_core *c);

#endif /* NVC_WPM_CORE_H */
