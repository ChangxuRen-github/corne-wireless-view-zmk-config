/*
 * SPDX-License-Identifier: MIT
 *
 * nvc_render.h - the inside of the right half's renderer: the small drawing routines that its three
 * files share, and one function per scene. Only the files nvc_right_render*.c include it; everybody
 * else calls nvc_right_render() of nvc_right.h.
 *
 *   nvc_right_render.c        nvc_right_render() itself (strip, the picture, the carousel of the right
 *                             screen with its slide, the flash) and the routines of the first block below
 *   nvc_right_render_list.c   the scenes LIST, CAR_LEFT (the card) and ABOUT
 *   nvc_right_render_timer.c  the scenes TIMER (all five candle scenes) and CLOCK
 *
 * Plain C11, no state, no clock. All coordinates are SCREEN coordinates: x 0..67 from the left,
 * y 0..159 from the top, the screen upright (nvc_fb_set() of nvc_right.h turns them into the frame).
 * Every routine clips: a pixel outside the screen is skipped, never written.
 */

#ifndef NVC_RENDER_H
#define NVC_RENDER_H

#include <stdbool.h>
#include <stdint.h>

#include "nvc_art.h"
#include "nvc_geo.h"
#include "nvc_menu_def.h"
#include "nvc_right.h"

/* ---------------------------------------------------------------- nvc_right_render.c: shared routines */

/* The rectangle of w x h pixels with its top-left corner at (x, y): all white, or all black. */
void nvc_r_fill(uint8_t *fb, int x, int y, int w, int h, bool white);

/* Every pixel of the rectangle turned over (white <-> black): invert() of the preview. */
void nvc_r_invert(uint8_t *fb, int x, int y, int w, int h);

/* Grey: every pixel of the rectangle whose x + y is ODD becomes white (or black); the others stay.
 * checker() of the preview. */
void nvc_r_checker(uint8_t *fb, int x, int y, int w, int h, bool white);

/* A picture of nvc_art.h with its top-left corner at (x, y). See-through pixels are left alone.
 *   NVC_R_SWAP   white and black change places ("swapped")
 *   NVC_R_EVEN   only pixels whose screen x + y is EVEN are drawn (the dim dome)
 *   rows         draw only the first "rows" rows of the picture; a negative number or a number larger
 *                than its height: all of it */
#define NVC_R_SWAP 1u
#define NVC_R_EVEN 2u
void nvc_r_blit(uint8_t *fb, const struct nvc_sprite *s, int x, int y, unsigned flags, int rows);

/* The number of a sign in nvc_font (0 .. count - 1), or -1 if the letter set does not have it. */
int nvc_r_sign(char ch);

/* One sign of nvc_font (by its number) with its top-left corner at (x, y): its pixels white, or black. */
void nvc_r_sign_at(uint8_t *fb, int sign, int x, int y, bool black);

/* Width of a word in columns: the sum of (width of the sign + 1) minus 1; a sign that the letter set
 * does not have counts NVC_G_UNKNOWN_ADVANCE - 1 columns; the empty word is 0. textW() of the preview. */
int nvc_r_text_w(const char *s);

/* A word from column x on, its top row y: white, or black. One free column between two signs; a
 * sign that the letter set does not have draws nothing and takes NVC_G_UNKNOWN_ADVANCE columns.
 * text() of the preview. */
void nvc_r_text(uint8_t *fb, const char *s, int x, int y, bool black);

/* The same, centred on column cx: it starts at cx - (width >> 1). textC() of the preview. */
void nvc_r_text_c(uint8_t *fb, const char *s, int cx, int y, bool black);

/* The same, ending at column xr: it starts at xr + 1 - width. textR() of the preview. */
void nvc_r_text_r(uint8_t *fb, const char *s, int xr, int y, bool black);

/* The decimal digits of n and a closing 0 into buf (at least 11 bytes). Returns the number of digits.
 * (The renderer may not use printf.) */
int nvc_r_num(char *buf, uint32_t n);

/* The place in a carousel, "3/10", its digits on row y. Not kept: the arrow heads arrow_l at column
 * xl and arrow_r at column xr, NVC_G_PLACE_ARROW_DY rows above y, the text centred on NVC_G_CX.
 * Kept: no arrow heads; x = NVC_G_CX - ((NVC_G_KEPT_W + NVC_G_KEPT_GAP + width) >> 1); the picture
 * "check" at (x, y + NVC_G_KEPT_DY); the text from x + NVC_G_KEPT_W + NVC_G_KEPT_GAP. All white.
 * carPlace() of the preview. */
void nvc_r_place(uint8_t *fb, uint8_t place, uint8_t place_n, bool kept, int y, int xl, int xr);

/* ---------------------------------------------------------------- the scenes: rows 20..159 */

/* Each draws its whole body (it first fills what its scene fills) and nothing in rows 0..19. */
void nvc_r_scene_list(uint8_t *fb, const struct nvc_right_view *v);     /* nvc_right_render_list.c */
void nvc_r_scene_car_left(uint8_t *fb, const struct nvc_right_view *v); /* nvc_right_render_list.c */
void nvc_r_scene_car_letters(uint8_t *fb, const struct nvc_right_view *v); /* nvc_right_render_list.c */
void nvc_r_scene_about(uint8_t *fb, const struct nvc_right_view *v);    /* nvc_right_render_list.c */
void nvc_r_scene_timer(uint8_t *fb, const struct nvc_right_view *v);    /* nvc_right_render_timer.c */
void nvc_r_scene_clock(uint8_t *fb, const struct nvc_right_view *v);    /* nvc_right_render_timer.c */

#endif /* NVC_RENDER_H */
