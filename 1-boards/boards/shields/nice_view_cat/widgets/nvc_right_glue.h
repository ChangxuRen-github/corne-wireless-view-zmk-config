/*
 * SPDX-License-Identifier: MIT
 *
 * nvc_right_glue.h - the right half's glue between ZMK / LVGL and the plain-C pieces of nvc_right.h:
 * every function that nvc_right_glue.c, behavior_scr.c and peripheral_status.c offer to each other.
 *
 * All drawing happens on the DISPLAY THREAD. Only nvc_scr_message() may be called from any thread.
 */

#ifndef NVC_RIGHT_GLUE_H
#define NVC_RIGHT_GLUE_H

#include <stdbool.h>
#include <stdint.h>

struct zmk_widget_status;

/* ---------------------------------------------------------------- nvc_right_glue.c */

/* Display thread, the last call of zmk_widget_status_init() in peripheral_status.c: makes the hidden
 * scene object on top of today's two objects. */
void nvc_right_screen_init(struct zmk_widget_status *widget);

/* Any thread: a message from the left half (the three numbers of struct nvc_wire). Called by
 * behavior_scr.c on the thread that receives it. The newest message wins. */
void nvc_scr_message(uint32_t p1, uint32_t p2, uint32_t pos);

/* Display thread, from set_connection_status(): the link to the left half is up or down.
 * Called once before nvc_right_screen_init(); it does nothing then. */
void nvc_right_link_changed(bool up);

/* Display thread, the last line of draw_top(): today's strip was drawn again.
 * Called twice before nvc_right_screen_init(); it only notes "the strip is stale" then. */
void nvc_right_strip_changed(void);

/* ---------------------------------------------------------------- peripheral_status.c */

/* Display thread: this picture (taken modulo the number of pictures) is now the owner's choice: it is
 * shown by today's picture object and stored, exactly as today's picture key does. */
void nice_view_cat_keep_picture(uint8_t index);

#endif /* NVC_RIGHT_GLUE_H */
