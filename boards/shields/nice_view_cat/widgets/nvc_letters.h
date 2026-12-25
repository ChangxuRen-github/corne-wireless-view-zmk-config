/*
 * SPDX-License-Identifier: MIT
 *
 * nvc_letters.h - THE LETTERING OF THE LEFT SCREEN: every word and number of its three fields (the box
 * of the layer name, the hanging sign, the number of the computer) is written here, in the letters of
 * the lettering theme that is shown. Left half only.
 *
 * Plain C11: no ZMK, no Zephyr, no LVGL. The same files are compiled for the keyboard and for the
 * tests on the Mac. Three files:
 *
 *   nvc_letters.c         the rules: which theme is shown, how a field is painted and written (plain C)
 *   nvc_letters_data.c    generated from art-src/letters: the sets of signs and the table of the themes
 *   nvc_letters_store.c   the keyboard's storage (Zephyr settings); the plain tests link a stand-in
 *
 * The data and its words (field, room, paint, ink, set, top, long) are those of
 * art-src/letters/letters.json, the one source of every drawing rule of the themes.
 *
 * A BLOCK. status.c draws the left screen as three upright blocks of NVC_LT_BLOCK x NVC_LT_BLOCK
 * pixels and turns each at the end (rotate_canvas()). A block here is the buffer of such a canvas
 * before it is turned: one byte a pixel, row by row; the pixel (x, y) is block[y * NVC_LT_BLOCK + x],
 * x from the left, y from the top of the block. The byte is 1 for a pixel that is DARK on the panel
 * and 0 for a LIGHT one (util.h: SEEN_BLACK is lv_color_white(), whose value is 1 at one bit a pixel;
 * status.c turns the box over with "full ^= 1" in the same buffer).
 *
 * Threads: everything here runs on the display thread, except nvc_letters_stored(), which only reads
 * one byte and may be called from any thread.
 */

#ifndef NVC_LETTERS_H
#define NVC_LETTERS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "nvc_letters_themes.h"

#define NVC_LT_BLOCK 68 /* CANVAS_SIZE of util.h */

/* ---------------------------------------------------------------- the data (nvc_letters_data.c) */

/*
 * One set of signs of one height ("sets" of letters.json). Row r (0 = the top) of sign i is
 * bits[i * rows + r]; bit 15 is the leftmost column, bit (16 - width) the rightmost; a set bit is INK,
 * a clear bit leaves the pixel as it is. (The dots of the metal letters are clear bits inside a
 * letter: the paint under it shows through.) A set is stored once, however many themes use it.
 */
struct nvc_glyph_set {
    uint8_t rows;          /* 8 or 12 */
    uint8_t count;         /* number of signs */
    uint8_t gap;           /* free columns between two signs */
    const char *chars;     /* the signs, count of them, in the order of the other two tables */
    const uint8_t *widths; /* width of each sign, 1..10 */
    const uint16_t *bits;  /* count * rows words */
};

/* One filled rectangle that a field gets before its text ("paint"): the dark inside of a box, the
 * dark plate of the hanging sign, a rivet. dx and dy count from the top-left corner of the field and
 * may be negative: the plate of the sign is one pixel larger than its field on every side. */
struct nvc_paint {
    int8_t dx, dy;
    uint8_t w, h;
    uint8_t dark; /* 1: filled dark; 0: filled light */
};

#define NVC_LE_INK_LIGHT 0x01u      /* the signs are light (else dark) */
#define NVC_LE_UPPER 0x02u          /* a..z are written as A..Z ("case": "upper") */
#define NVC_LE_LONG_INK_LIGHT 0x04u /* the signs of the long set are light */

/* How one field is written in one room in one theme (one entry of "fields" of a theme). */
struct nvc_field_entry {
    const struct nvc_glyph_set *set;      /* the signs */
    const struct nvc_glyph_set *long_set; /* NULL, or the signs for a text that is long_from columns wide or wider in "set" */
    const struct nvc_paint *paint;        /* paint_count rectangles, filled in this order; NULL with 0 */
    uint8_t paint_count;
    uint8_t long_from;                    /* 59 for the box of 60 columns; 0 with long_set == NULL */
    int8_t top;                           /* rows from the top of the field to the top of the signs */
    int8_t long_top;                      /* the same for the long set */
    uint8_t flags;                        /* NVC_LE_* */
};

enum nvc_lfield {
    NVC_LFIELD_LAYER = 0,    /* the box at the foot of the screen: the layer name, Paused, Time up */
    NVC_LFIELD_SIGN = 1,     /* the hanging sign: the typing speed, or a timer's minutes or seconds */
    NVC_LFIELD_COMPUTER = 2, /* the number of the computer in use */
    NVC_LFIELD_COUNT = 3
};

enum nvc_lroom { NVC_LROOM_PLAIN = 0, NVC_LROOM_METAL = 1 };

/* One theme: one entry of nvc_themes[], in the order of NVC_THEMES. */
struct nvc_theme {
    const char *name;                                       /* "bold-night" */
    struct nvc_field_entry field[NVC_LFIELD_COUNT][2];     /* [enum nvc_lfield][enum nvc_lroom] */
};

extern const struct nvc_theme nvc_themes[NVC_THEME_COUNT];

/* The room of a look: bit "look" of NVC_LT_METAL_LOOKS. A look number outside 0 .. NVC_LT_LOOKS - 1
 * counts as plain. */
static inline enum nvc_lroom nvc_letters_room(uint8_t look) {
    return look < NVC_LT_LOOKS && ((NVC_LT_METAL_LOOKS >> look) & 1u) != 0 ? NVC_LROOM_METAL : NVC_LROOM_PLAIN;
}

/* ---------------------------------------------------------------- which theme (nvc_letters.c) */

/*
 * THE ONE FUNCTION through which the theme is read: the theme that the left screen shows now. Until
 * a chooser shows another one this is the stored theme; with nothing stored (or with a stored name
 * that this firmware does not have) it is the theme of CONFIG_NICE_VIEW_CAT_FONT. A build that has
 * no such setting (a test on the Mac, one file compiled alone) or names no theme with it shows
 * NVC_THEME_FALLBACK: nvc_letters.c carries that rule itself.
 */
const struct nvc_theme *nvc_letters_theme(void);

/* Its number, 0 .. NVC_THEME_COUNT - 1 (for the tests; the screen code does not need it). */
uint8_t nvc_letters_theme_number(void);

/* Show this theme without storing it: a candidate of the chooser, or the one from before. The number
 * is taken modulo NVC_THEME_COUNT. Nothing is drawn here: the caller has the blocks drawn again. */
void nvc_letters_show(uint8_t number);

/* Keep this theme: it is shown, and it is the stored one from now on (written to the storage a few
 * seconds later). May also be called before the screen is built ("this theme was kept"). */
void nvc_letters_keep(uint8_t number);

/* The number of the stored theme; with nothing stored the theme of the setting. Any thread. */
uint8_t nvc_letters_stored(void);

/* The number of the theme with this name (len letters, no closing 0 needed); NVC_THEME_COUNT when no
 * theme has it. Upper and lower case count. */
uint8_t nvc_letters_by_name(const char *name, size_t len);

/* ---------------------------------------------------------------- drawing (nvc_letters.c) */

/*
 * Paint and write one field into a block, in the theme that is shown.
 *   field         which of the three
 *   look          number of the look (0 .. NVC_LT_LOOKS - 1): it decides the room, plain or metal
 *   x, y, w, h    the field in the block: its left column, top row, width, height
 *   text          as the screen code has it: "Mac", "Time up", "120", "10m", "3"
 * First every paint rectangle of the entry, in its order (a rectangle may reach outside the field;
 * pixels outside the block are left out). Then the text: capitals if the entry says so (a..z are
 * written as A..Z; the text itself is not changed); the long set if the text, measured in "set" AS IT
 * IS WRITTEN (so after the capitals), is long_from columns or wider; first column =
 * x + floor((w - width of the text) / 2), rounded towards minus infinity also when the text is wider
 * than the field; top row = y + top; a sign that the set does not have counts as its blank; only
 * pixels inside the field are written by the text.
 */
void nvc_letters_draw(uint8_t *block, enum nvc_lfield field, uint8_t look, int x, int y, int w, int h,
                      const char *text);

/* The width of a text in a set, in columns: the widths of its signs and one gap between two; a sign
 * that the set does not have counts as its blank (in a set without a blank: as nothing). upper: a..z
 * are measured as A..Z, as an entry with NVC_LE_UPPER writes them. nvc_letters_draw() measures with
 * the entry's own flag: "Function" is 43 columns as it comes and 67 as it is written in the box. */
int nvc_letters_width(const struct nvc_glyph_set *set, const char *text, size_t len, bool upper);

/* ---------------------------------------------------------------- storage (nvc_letters_store.c) */

/* Called by nvc_letters_keep(): write the name of the stored theme to the storage, a few seconds
 * from now (the pattern of art_store.c). The plain tests link a stand-in that does nothing. */
void nvc_letters_store_changed(void);

/* Called by the storage when it has read a stored name, before the screen is built. A name that no
 * theme has changes nothing. */
void nvc_letters_store_loaded(const char *name, size_t len);

#endif /* NVC_LETTERS_H */
