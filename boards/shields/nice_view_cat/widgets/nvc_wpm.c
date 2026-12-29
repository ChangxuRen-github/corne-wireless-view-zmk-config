/*
 * SPDX-License-Identifier: MIT
 *
 * nvc_wpm.c - the left half's glue around the typing speed (nvc_wpm_core.c): it hands the core the
 * keys and the time, and tells the left screen when the speed is another number (nvc_wpm.h).
 *
 * ZMK has a counter of its own (app/src/wpm.c). It starts its count anew every five seconds, so its
 * number jumps at each start and falls in steps for up to six seconds after the last key. This file
 * counts what ZMK counts, every key code that is released, but over a window that slides. ZMK's
 * counter is not built: nothing in Kconfig.defconfig selects ZMK_WPM.
 *
 * Threads. ZMK raises the key events on the system work queue and the delayed work below belongs to
 * that queue, so the core is used by one thread and needs no lock. The display thread reads the
 * number once, when the screen starts: one byte.
 *
 * The delayed work runs once a step while the window holds a key, once more when the last key's
 * window ends, and not at all while it is empty: nothing here wakes the keyboard when nobody types.
 */

#include <zephyr/kernel.h>

#include <zmk/event_manager.h>
#include <zmk/events/keycode_state_changed.h>

#include "nvc_wpm.h"
#include "nvc_wpm_core.h"

ZMK_EVENT_IMPL(nvc_wpm_changed);

static struct nvc_wpm_core nvc_wpm_counter; /* all zero: at rest */
static uint8_t nvc_wpm_told;

uint8_t nvc_wpm_get(void) { return nvc_wpm_told; }

static void nvc_wpm_work_cb(struct k_work *work);

static K_WORK_DELAYABLE_DEFINE(nvc_wpm_work, nvc_wpm_work_cb);

/* Lets the work run at the core's next deadline, unless it waits for one already. */
static void nvc_wpm_arm(int64_t now) {
    int64_t deadline = nvc_wpm_core_deadline(&nvc_wpm_counter);

    if (deadline != NVC_WPM_NEVER) {
        k_work_schedule(&nvc_wpm_work, K_MSEC(deadline - now));
    }
}

static void nvc_wpm_work_cb(struct k_work *work) {
    int64_t now = k_uptime_get();
    uint8_t wpm = nvc_wpm_core_time(&nvc_wpm_counter, now);

    ARG_UNUSED(work);
    if (wpm != nvc_wpm_told) {
        nvc_wpm_told = wpm;
        raise_nvc_wpm_changed((struct nvc_wpm_changed){.wpm = wpm});
    }
    nvc_wpm_arm(now);
}

static int nvc_wpm_listener(const zmk_event_t *eh) {
    const struct zmk_keycode_state_changed *ev = as_zmk_keycode_state_changed(eh);

    if (ev != NULL && !ev->state) {
        int64_t now = k_uptime_get();

        nvc_wpm_core_key(&nvc_wpm_counter, now);
        nvc_wpm_arm(now);
    }
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(nvc_wpm, nvc_wpm_listener);
ZMK_SUBSCRIPTION(nvc_wpm, zmk_keycode_state_changed);
