/*
 * SPDX-License-Identifier: MIT
 *
 * nvc_left.h - the left half's glue around the menu core: every function that one of its files
 * offers to another. Three files, split by thread:
 *
 *   nvc_left.c          the SYSTEM WORK QUEUE: the keys of the menu, the menu core, its alarm, the
 *                       Menu layer of the keymap, sending to the right half, the link
 *   nvc_left_screen.c   the DISPLAY THREAD: what the left screen shows of a timer (sign, dial, box),
 *                       the flash and the cat's own keys at time up, the look and the lettering theme
 *                       shown by a chooser
 *   status.c            today's screen code; it asks nvc_left_screen.c what to draw
 *
 * The two threads share nothing but what passes through the functions marked "any thread".
 * Plain C types only, so that every file of the left half can include it.
 */

#ifndef NVC_LEFT_H
#define NVC_LEFT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "nvc_core.h"

/* ---------------------------------------------------------------- nvc_left.c (system work queue) */

/* A press of a key bound to &nvc_menu <code> (NVC_K_*), with the position and the timestamp of its
 * key event. Called by behavior_menu.c. */
void nvc_menu_key(uint32_t code, uint32_t position, int64_t timestamp);

/* The radio link to the right half came up (1) or went down (0). Called by nvc_link.c. */
void nvc_menu_link(uint32_t up);

/* True when this key press must not move the cat and not move the clock: the Menu layer is on, or
 * this very press (same position, same timestamp) was handed to nvc_menu_key(). For keys_listener()
 * in status.c. */
bool nvc_left_key_blocked(uint32_t position, int64_t timestamp);

/* The id of the keymap layer on which the two clock keys work (the System layer). For keys_listener(). */
uint8_t nvc_left_system_layer(void);

/* Any thread (status.c calls it on the display thread): the hour on the left screen is now this one.
 * It reaches the menu core on the system work queue. */
void nvc_left_hour_changed(uint8_t hour);

/* ---------------------------------------------------------------- nvc_left_screen.c (display thread) */

/* Called once at the end of zmk_widget_status_init(). Before it, the three questions below answer
 * "no timer" (false, -1, NVC_BOX_LAYER) and the two functions after them only remember. */
void nvc_left_screen_init(void);

/* The hanging sign: false = today's typing speed; else the text ("10m", "45s", "0s") is written to buf. */
bool nvc_left_sign(char *buf, size_t len);

/* The wall clock: -1 = today's hour dial; 0..11 = the white timer dial nvc_dial[] at this step. */
int nvc_left_dial(void);

/* The layer box: enum nvc_box. */
uint8_t nvc_left_box(void);

/* Any thread (the menu core's hook left_view, on the system work queue): the left view changed. */
void nvc_left_screen_view(const struct nvc_left_view *v);

/* Any thread (the hooks look_show and look_keep): show this look on the left screen; store == true
 * also stores it as the owner's choice. Calls are carried out in their order; a "store" is never lost. */
void nvc_left_screen_look(uint8_t look, bool store);

/* Any thread (the hooks theme_show and theme_keep): show this lettering theme on the left screen;
 * store == true also stores it as the owner's choice. The newest call wins; a "store" is never lost. */
void nvc_left_screen_theme(uint8_t theme, bool store);

/* ---------------------------------------------------------------- status.c */

/* Any thread: move the keyboard's clock by this many hours (+1, -1), as the two clock keys do. */
void nice_view_cat_clock_step(int hours);

/* Display thread: show look "index" (taken modulo the number of looks); store == true also stores it. */
void nice_view_cat_show_art(uint8_t index, bool store);

/* Display thread: one key press for the cat, exactly as a key of the owner. Returns the LVGL tick it
 * was given (to recognise later whether the owner typed since). */
uint32_t nice_view_cat_key_now(void);

/* Display thread: let the cat rest now, but only if its last key press is the one with this tick. */
void nice_view_cat_rest_if(uint32_t tick);

/* Display thread: draw these blocks of the left screen again. */
#define NVC_REDRAW_TOP 1u    /* strip, window, wall clock */
#define NVC_REDRAW_MIDDLE 2u /* hanging sign, computer number */
#define NVC_REDRAW_BOTTOM 4u /* layer box */
void nice_view_cat_redraw(uint8_t parts);

#endif /* NVC_LEFT_H */
