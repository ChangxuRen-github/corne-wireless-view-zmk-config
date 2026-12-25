/*
 * SPDX-License-Identifier: MIT
 *
 * nvc_letters.c - the letters of the left screen: which theme is shown, and how one of its three
 * fields (the box of the layer name, the hanging sign, the number of the computer) is painted and
 * written in that theme. nvc_letters.h says what a block, a field, a room, a set and a theme are.
 *
 * Plain C: no ZMK, no Zephyr, no LVGL. The same file is compiled for the keyboard and for the tests
 * on the Mac. The signs and the table of the themes are in nvc_letters_data.c (generated); the
 * storage of the kept theme is in nvc_letters_store.c.
 *
 * Nothing here allocates and nothing here keeps a copy of a text: a text is read sign by sign.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "nvc_letters.h"

/*
 * The setting of corne.conf: the name of the theme that the keyboard shows until one is kept in the
 * menu. The keyboard's build always has it (Kconfig.defconfig gives its default, and CMakeLists.txt
 * stops the build for a name that is not on the list). A build without it - a test on the Mac, this
 * file compiled alone - gets the empty name here. No theme has that name, so NVC_THEME_FALLBACK
 * shows.
 */
#ifndef CONFIG_NICE_VIEW_CAT_FONT
#define CONFIG_NICE_VIEW_CAT_FONT ""
#endif

#if NVC_THEME_COUNT < 1 || NVC_THEME_COUNT > 16 || NVC_THEME_FALLBACK >= NVC_THEME_COUNT
#error "nvc_letters_themes.h: 1 to 16 themes, and NVC_THEME_FALLBACK must be one of them"
#endif

/* ---------------------------------------------------------------- which theme */

#define NVC_LT_NONE 0xffu /* no number yet */

/* A number of nvc_themes[], or NVC_LT_NONE. The stored theme is the one that was kept in the menu
 * (or read from the storage at the start); the shown one is what nvc_letters_draw() writes in. */
static uint8_t nvc_lt_stored = NVC_LT_NONE;
static uint8_t nvc_lt_shown = NVC_LT_NONE;

uint8_t nvc_letters_by_name(const char *name, size_t len) {
    if (name == NULL) {
        return NVC_THEME_COUNT;
    }

    for (uint8_t i = 0; i < NVC_THEME_COUNT; i++) {
        const char *have = nvc_themes[i].name;

        if (strlen(have) == len && memcmp(have, name, len) == 0) {
            return i;
        }
    }

    return NVC_THEME_COUNT;
}

uint8_t nvc_letters_stored(void) {
    /* Read once: another thread may ask while the display thread keeps a theme. */
    uint8_t number = nvc_lt_stored;

    if (number < NVC_THEME_COUNT) {
        return number;
    }

    /* Nothing is stored: the theme of the setting, if the list has that name. */
    number = nvc_letters_by_name(CONFIG_NICE_VIEW_CAT_FONT, sizeof(CONFIG_NICE_VIEW_CAT_FONT) - 1);

    return number < NVC_THEME_COUNT ? number : NVC_THEME_FALLBACK;
}

uint8_t nvc_letters_theme_number(void) {
    /* Until a theme is shown or kept, the stored one is shown, and it stays the shown one. */
    if (nvc_lt_shown >= NVC_THEME_COUNT) {
        nvc_lt_shown = nvc_letters_stored();
    }

    return nvc_lt_shown;
}

const struct nvc_theme *nvc_letters_theme(void) { return &nvc_themes[nvc_letters_theme_number()]; }

void nvc_letters_show(uint8_t number) { nvc_lt_shown = (uint8_t)(number % NVC_THEME_COUNT); }

void nvc_letters_keep(uint8_t number) {
    nvc_lt_stored = nvc_lt_shown = (uint8_t)(number % NVC_THEME_COUNT);
    nvc_letters_store_changed();
}

void nvc_letters_store_loaded(const char *name, size_t len) {
    uint8_t number = nvc_letters_by_name(name, len);

    /* A name that this firmware does not have (a theme that was taken out) changes nothing: the
     * theme of the setting shows. */
    if (number < NVC_THEME_COUNT) {
        nvc_lt_stored = number;
    }
}

/* ---------------------------------------------------------------- measuring */

/*
 * The place of a sign in the tables of a set. A sign that the set does not have counts as the set's
 * blank; in a set without a blank it is left out: -1. upper: a..z are looked up as A..Z.
 */
static int nvc_lt_place(const struct nvc_glyph_set *set, char sign, bool upper) {
    int blank = -1;

    if (upper && sign >= 'a' && sign <= 'z') {
        sign = (char)(sign - 'a' + 'A');
    }

    for (int i = 0; i < set->count; i++) {
        if (set->chars[i] == sign) {
            return i;
        }
        if (set->chars[i] == ' ') {
            blank = i;
        }
    }

    return blank;
}

/* The first len signs of the text are measured, whatever they are. */
int nvc_letters_width(const struct nvc_glyph_set *set, const char *text, size_t len, bool upper) {
    int pen = 0;

    if (set == NULL || text == NULL) {
        return 0;
    }

    for (size_t k = 0; k < len; k++) {
        int i = nvc_lt_place(set, text[k], upper);

        if (i >= 0) {
            pen += set->widths[i] + set->gap;
        }
    }

    /* The pen stands one gap behind the last sign. No sign at all: 0. */
    return pen > 0 ? pen - set->gap : 0;
}

/* ---------------------------------------------------------------- drawing */

/* One rectangle of the paint, as far as it lies inside the block. */
static void nvc_lt_fill(uint8_t *block, int x, int y, int w, int h, uint8_t value) {
    int x0 = x > 0 ? x : 0;
    int y0 = y > 0 ? y : 0;
    int x1 = x + w < NVC_LT_BLOCK ? x + w : NVC_LT_BLOCK;
    int y1 = y + h < NVC_LT_BLOCK ? y + h : NVC_LT_BLOCK;

    if (x1 <= x0) {
        return;
    }

    for (int row = y0; row < y1; row++) {
        memset(&block[row * NVC_LT_BLOCK + x0], value, (size_t)(x1 - x0));
    }
}

void nvc_letters_draw(uint8_t *block, enum nvc_lfield field, uint8_t look, int x, int y, int w,
                      int h, const char *text) {
    const struct nvc_field_entry *entry;
    const struct nvc_glyph_set *set;
    bool upper;
    uint8_t ink;
    size_t len;
    int top, width, spare, pen;
    int clip_x0, clip_x1, clip_y0, clip_y1;

    if (block == NULL || (unsigned int)field >= NVC_LFIELD_COUNT) {
        return;
    }
    if (text == NULL) {
        text = "";
    }

    entry = &nvc_letters_theme()->field[field][nvc_letters_room(look)];

    /* 1. The paint, in its order: the dark inside of a box, the plate of the sign, the rivets. A
     * rectangle may reach outside the field (the plate does), never outside the block. */
    for (uint8_t p = 0; p < entry->paint_count; p++) {
        const struct nvc_paint *paint = &entry->paint[p];

        nvc_lt_fill(block, x + paint->dx, y + paint->dy, paint->w, paint->h, paint->dark ? 1 : 0);
    }

    /* 2. Capitals, if the entry says so: only while the signs are looked up, in nvc_lt_place(). */
    upper = (entry->flags & NVC_LE_UPPER) != 0;
    len = strlen(text);

    /* 3. The set. A text that is long_from columns or wider in the entry's own set, as it is
     * written (so after the capitals), gets the long set, with its own top and its own ink. */
    set = entry->set;
    top = entry->top;
    ink = (entry->flags & NVC_LE_INK_LIGHT) != 0 ? 0 : 1;
    if (entry->long_set != NULL &&
        nvc_letters_width(entry->set, text, len, upper) >= entry->long_from) {
        set = entry->long_set;
        top = entry->long_top;
        ink = (entry->flags & NVC_LE_LONG_INK_LIGHT) != 0 ? 0 : 1;
    }
    if (set == NULL) {
        return;
    }

    /* 4. The width, in the set that is used. 5. The place: the text stands in the middle, and a
     * spare column stays on the right. That is floor((w - width) / 2), rounded towards minus
     * infinity also for a text that is wider than its field; C's "/" rounds towards zero. */
    width = nvc_letters_width(set, text, len, upper);
    spare = w - width;
    pen = x + (spare >= 0 ? spare / 2 : -((1 - spare) / 2));

    /* 6. The signs. Only pixels inside the field are written (and never one outside the block). */
    clip_x0 = x > 0 ? x : 0;
    clip_y0 = y > 0 ? y : 0;
    clip_x1 = x + w < NVC_LT_BLOCK ? x + w : NVC_LT_BLOCK;
    clip_y1 = y + h < NVC_LT_BLOCK ? y + h : NVC_LT_BLOCK;

    for (size_t k = 0; k < len; k++) {
        int i = nvc_lt_place(set, text[k], upper);
        const uint16_t *rows;
        int sign_w;

        if (i < 0) {
            continue;
        }

        rows = &set->bits[i * set->rows];
        sign_w = set->widths[i];

        for (int r = 0; r < set->rows; r++) {
            int py = y + top + r;
            uint16_t bits = rows[r];

            if (py < clip_y0 || py >= clip_y1) {
                continue;
            }

            for (int c = 0; c < sign_w; c++) {
                int px = pen + c;

                /* Bit 15 is the leftmost column. A clear bit leaves the pixel as it is. */
                if ((bits & (0x8000u >> c)) != 0 && px >= clip_x0 && px < clip_x1) {
                    block[py * NVC_LT_BLOCK + px] = ink;
                }
            }
        }

        pen += sign_w + set->gap;
    }
}
