/*
 * SPDX-License-Identifier: MIT
 *
 * nvc_wpm.h - what nvc_wpm.c offers the left screen (status.c): the typing speed for the hanging
 * sign, and the event that says it is another number now.
 */

#ifndef NVC_WPM_H
#define NVC_WPM_H

#include <stdint.h>

#include <zmk/event_manager.h>

/* Raised on the system work queue. */
struct nvc_wpm_changed {
    uint8_t wpm;
};

ZMK_EVENT_DECLARE(nvc_wpm_changed);

/* Any thread: the speed of the last event, 0 before the first one. */
uint8_t nvc_wpm_get(void);

#endif /* NVC_WPM_H */
