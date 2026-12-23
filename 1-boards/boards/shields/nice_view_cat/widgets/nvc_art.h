/*
 * SPDX-License-Identifier: MIT
 *
 * nvc_art.h - the pictures and letters of the menu on the right screen, as plain bits.
 *
 * The DATA (nvc_art.c) is generated: art-src/nv_gen_menu.py writes it from the PNG files and
 * art-src/menu/menu_art.json. Those hold the exact pixels of the preview (the simulator page on which
 * the menu was designed: its picture data EXTRA.img, EXTRA.font, EXTRA.look_names). Nobody types a pixel.
 * This header fixes the names and the format; the generator writes this very file as well.
 * Plain C11, no LVGL: the right half needs no LVGL font and no LVGL picture for the menu.
 */

#ifndef NVC_ART_H
#define NVC_ART_H

#include <stdint.h>

/*
 * A picture. A pixel is see-through, white or black.
 *   ink    h rows of (w + 7) / 8 bytes, the leftmost pixel in the highest bit; 1 = this pixel is drawn
 *   white  NVC_SPR_TWO only: the same layout; 1 = white, 0 = black (looked at only where ink is 1)
 * NVC_SPR_WHITE: every drawn pixel is white. NVC_SPR_BLACK: every drawn pixel is black.
 * Drawn "swapped" (a flag of the renderer's blit routine), white and black change places: that gives
 * the dark holder and smoke of the lights-on scene and the dark letters, arrow heads and marks on a
 * white board from the same data.
 */
enum nvc_sprite_kind { NVC_SPR_WHITE = 0, NVC_SPR_BLACK = 1, NVC_SPR_TWO = 2 };

struct nvc_sprite {
    uint8_t w;
    uint8_t h;
    uint8_t kind; /* enum nvc_sprite_kind */
    const uint8_t *ink;
    const uint8_t *white; /* NULL unless NVC_SPR_TWO */
};

/*
 * Every picture: ROW(C name, name in the preview's EXTRA.img, width, height, kind).
 * "box" is the only picture without see-through pixels in the preview (dark with white lines); here it
 * is NVC_SPR_WHITE and the renderer first fills its 68 x 40 rectangle dark.
 * "dome" is the white dome; the dim dome (domeG) is the same picture drawn only where
 * (screen x + screen y) is even.
 */
#define NVC_SPRITES(ROW)                            \
    ROW(holder, "holder", 17, 8, NVC_SPR_WHITE)       \
    ROW(flame_a, "flameA", 17, 16, NVC_SPR_TWO)       \
    ROW(flame_b, "flameB", 17, 16, NVC_SPR_TWO)       \
    ROW(flame_small, "flameSmall", 17, 16, NVC_SPR_WHITE) \
    ROW(wick, "wick", 17, 16, NVC_SPR_WHITE)          \
    ROW(drip, "drip", 13, 7, NVC_SPR_WHITE)           \
    ROW(smoke, "smoke", 9, 24, NVC_SPR_WHITE)         \
    ROW(dome, "domeW", 44, 52, NVC_SPR_WHITE)         \
    ROW(kitten, "kitten", 38, 44, NVC_SPR_BLACK)      \
    ROW(marks, "marks", 38, 44, NVC_SPR_TWO)          \
    ROW(eye_left, "eyeLeft", 9, 9, NVC_SPR_TWO)       \
    ROW(eye_shut, "eyeShut", 9, 9, NVC_SPR_WHITE)     \
    ROW(eye_up, "eyeUp", 9, 9, NVC_SPR_TWO)           \
    ROW(zzz, "zzz", 21, 36, NVC_SPR_WHITE)            \
    ROW(box, "box", 68, 40, NVC_SPR_WHITE)            \
    ROW(ear, "ear", 7, 4, NVC_SPR_WHITE)              \
    ROW(chev_up, "chevUpW", 9, 5, NVC_SPR_WHITE)      \
    ROW(chev_down, "chevDownW", 9, 5, NVC_SPR_WHITE)  \
    ROW(check, "checkW", 6, 6, NVC_SPR_WHITE)         \
    ROW(arrow_l, "arrowL", 6, 11, NVC_SPR_WHITE)      \
    ROW(arrow_r, "arrowR", 6, 11, NVC_SPR_WHITE)      \
    ROW(sign_hourglass, "signHourglass", 9, 12, NVC_SPR_WHITE) \
    ROW(sign_pause, "signPause", 9, 12, NVC_SPR_WHITE) \
    ROW(awake, "awake", 48, 64, NVC_SPR_TWO)          \
    ROW(awake_shut, "awakeShut", 6, 5, NVC_SPR_TWO)   \
    ROW(bubble, "bubbleK", 42, 30, NVC_SPR_BLACK)     \
    ROW(sun, "sun", 17, 17, NVC_SPR_WHITE)            \
    ROW(half_sun, "halfSun", 17, 17, NVC_SPR_WHITE)   \
    ROW(moon, "moon", 17, 17, NVC_SPR_WHITE)

#define NVC_SPRITE_DECL_(name, page_name, w, h, kind) extern const struct nvc_sprite nvc_spr_##name;
NVC_SPRITES(NVC_SPRITE_DECL_)
#undef NVC_SPRITE_DECL_

/* The large digits 0 to 9 of the number box, each 13 x 21, NVC_SPR_BLACK (EXTRA.img.digits, EXTRA.digit). */
#define NVC_DIGIT_W 13
#define NVC_DIGIT_H 21
extern const struct nvc_sprite nvc_digits[10];

/*
 * The menu's letters (EXTRA.font): 45 signs, 8 rows tall, at most 8 wide.
 *   chars   the signs in the order of the data: " !%+-./0123456789:?ABCDEFGHIJKLMNOPQRSTUVWXYZ"
 *   width   the width of each sign in columns
 *   rows    8 bytes per sign, one per row from the top; the leftmost column in the highest bit
 * A word is drawn sign by sign, one free column between two signs. A sign that is not in "chars"
 * draws nothing and takes NVC_G_UNKNOWN_ADVANCE columns (3 for the width of the word plus 1).
 */
struct nvc_font {
    uint8_t count;
    const char *chars;
    const uint8_t *width;
    const uint8_t *rows;
};
extern const struct nvc_font nvc_font;

/*
 * The short names of the looks of the left screen for the card of its carousel (EXTRA.look_names), in
 * the order of cat_arts[]: one or two lines of at most 8 letters; the second is NULL for one line.
 * nvc_look_count must equal CAT_ART_COUNT of the same build (the generator makes both).
 */
extern const uint8_t nvc_look_count;
extern const char *const nvc_look_names[][2];

#endif /* NVC_ART_H */
