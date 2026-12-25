/*
 * SPDX-License-Identifier: MIT
 *
 * nvc_right_render.c - the renderer of the right screen: one view in, one whole frame out.
 *
 * This file holds nvc_right_render() itself (the top strip, the picture, the carousel of the right
 * screen with its slide, the flash at time up) and the small drawing routines that the three files
 * of the renderer share; nvc_render.h says what each of them does, pixel by pixel. The other scenes
 * are in nvc_right_render_list.c (lists, the two cards, About) and nvc_right_render_timer.c (candle,
 * Clock).
 *
 * Plain C, no state, no clock: the same view gives the same bytes. The routines take SCREEN
 * coordinates (x 0..67 from the left, y 0..159 from the top, the screen upright) and clip: a pixel
 * outside the screen is skipped, never written. The frame itself is turned, as the panel holds it
 * (nvc_right.h): frame row x is the upright column x, frame column 159 - y is the upright row y.
 * So a rectangle is the same run of bits in each of its frame rows, and a picture of the right
 * screen goes into the frame row by row.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "nvc_render.h"

/* ---------------------------------------------------------------- the layout of a frame row */

/* Frame columns 0..139 are the body (upright rows 159..20), columns 140..159 the strip (upright
 * rows 19..0). Column 140 lies in the middle of frame byte 17: the high half of that byte belongs
 * to the body, the low half to the strip. */
#define NVC_RB_BODY_COLS (NVC_FB_COLS - NVC_G_STRIP_H)                   /* 140 */
#define NVC_RB_SPLIT (NVC_RB_BODY_COLS >> 3)                             /* 17: the shared byte */
#define NVC_RB_SPLIT_BODY ((uint8_t)(0xFF00u >> (NVC_RB_BODY_COLS & 7))) /* 0xF0: its body bits */

/* The copies below rely on these facts of nvc_right.h and nvc_geo.h. A change there stops the build. */
#define NVC_RB_MUST(name, fact) typedef char nvc_rb_must_##name[(fact) ? 1 : -1]
NVC_RB_MUST(rows, NVC_FB_ROWS == NVC_G_W);
NVC_RB_MUST(cols, NVC_FB_COLS == NVC_G_H && NVC_FB_STRIDE * 8 == NVC_FB_COLS);
NVC_RB_MUST(body, NVC_G_BODY_Y == NVC_G_STRIP_H && NVC_G_BODY_Y + NVC_G_BODY_H == NVC_G_H);
NVC_RB_MUST(picture, NVC_PIC_STRIDE == NVC_RB_SPLIT + 1);
NVC_RB_MUST(strip, NVC_STRIP_STRIDE == NVC_FB_STRIDE - NVC_RB_SPLIT && NVC_STRIP_STRIDE >= 2);

/* ---------------------------------------------------------------- clipping, rectangles */

/* The part of a rectangle that is on the screen: its first and last column and row. */
struct nvc_rb_box {
    int x0;
    int x1;
    int y0;
    int y1;
};

/* False: nothing of the rectangle is on the screen. */
static bool nvc_rb_clip(struct nvc_rb_box *b, int x, int y, int w, int h) {
    int64_t xe = (int64_t)x + w; /* the first column right of the rectangle */
    int64_t ye = (int64_t)y + h; /* the first row below it */

    if (w <= 0 || h <= 0 || x >= NVC_G_W || y >= NVC_G_H || xe <= 0 || ye <= 0) {
        return false;
    }
    b->x0 = x < 0 ? 0 : x;
    b->y0 = y < 0 ? 0 : y;
    b->x1 = xe > NVC_G_W ? NVC_G_W - 1 : (int)xe - 1;
    b->y1 = ye > NVC_G_H ? NVC_G_H - 1 : (int)ye - 1;
    return true;
}

enum nvc_rb_op { NVC_RB_BLACK = 0, NVC_RB_WHITE = 1, NVC_RB_TURN = 2 };

/* A rectangle made black, white or turned over. Its rows y0..y1 are the frame columns
 * 159 - y1 .. 159 - y0: the same bits in every frame row x0..x1, done a byte at a time. */
static void nvc_rb_rect(uint8_t *fb, int x, int y, int w, int h, enum nvc_rb_op op) {
    struct nvc_rb_box b;

    if (!nvc_rb_clip(&b, x, y, w, h)) {
        return;
    }

    int c0 = NVC_FB_COLS - 1 - b.y1;
    int c1 = NVC_FB_COLS - 1 - b.y0;
    int k0 = c0 >> 3;
    int k1 = c1 >> 3;
    uint8_t first = (uint8_t)(0xFFu >> (c0 & 7));       /* the bits of byte k0 from column c0 on */
    uint8_t last = (uint8_t)(0xFFu << (7 - (c1 & 7))); /* the bits of byte k1 up to column c1 */

    for (int r = b.x0; r <= b.x1; r++) {
        uint8_t *row = &fb[r * NVC_FB_STRIDE];

        for (int k = k0; k <= k1; k++) {
            uint8_t mask = 0xFFu;

            if (k == k0) {
                mask &= first;
            }
            if (k == k1) {
                mask &= last;
            }
            if (op == NVC_RB_WHITE) {
                row[k] |= mask;
            } else if (op == NVC_RB_BLACK) {
                row[k] &= (uint8_t)~mask;
            } else {
                row[k] ^= mask;
            }
        }
    }
}

void nvc_r_fill(uint8_t *fb, int x, int y, int w, int h, bool white) {
    nvc_rb_rect(fb, x, y, w, h, white ? NVC_RB_WHITE : NVC_RB_BLACK);
}

void nvc_r_invert(uint8_t *fb, int x, int y, int w, int h) {
    nvc_rb_rect(fb, x, y, w, h, NVC_RB_TURN);
}

void nvc_r_checker(uint8_t *fb, int x, int y, int w, int h, bool white) {
    struct nvc_rb_box b;

    if (!nvc_rb_clip(&b, x, y, w, h)) {
        return;
    }
    for (int yy = b.y0; yy <= b.y1; yy++) {
        /* the first column of this row whose x + y is odd, then every second one */
        for (int xx = b.x0 + ((b.x0 + yy + 1) & 1); xx <= b.x1; xx += 2) {
            nvc_fb_set(fb, xx, yy, white);
        }
    }
}

/* ---------------------------------------------------------------- pictures of nvc_art.h */

void nvc_r_blit(uint8_t *fb, const struct nvc_sprite *s, int x, int y, unsigned flags, int rows) {
    struct nvc_rb_box b;

    if (s == NULL || s->ink == NULL) {
        return;
    }

    int h = (rows >= 0 && rows < s->h) ? rows : s->h;
    int stride = (s->w + 7) >> 3;
    bool two = s->kind == NVC_SPR_TWO && s->white != NULL;

    if (!nvc_rb_clip(&b, x, y, s->w, h)) {
        return;
    }
    for (int yy = b.y0; yy <= b.y1; yy++) {
        const uint8_t *ink = &s->ink[(yy - y) * stride];
        const uint8_t *layer = two ? &s->white[(yy - y) * stride] : NULL;

        for (int xx = b.x0; xx <= b.x1; xx++) {
            int sx = xx - x;
            uint8_t bit = (uint8_t)(0x80u >> (sx & 7));
            bool white = s->kind != NVC_SPR_BLACK;

            if ((ink[sx >> 3] & bit) == 0) {
                continue; /* see-through */
            }
            if ((flags & NVC_R_EVEN) != 0 && ((xx + yy) & 1) != 0) {
                continue;
            }
            if (two) {
                white = (layer[sx >> 3] & bit) != 0;
            }
            if ((flags & NVC_R_SWAP) != 0) {
                white = !white;
            }
            nvc_fb_set(fb, xx, yy, white);
        }
    }
}

/* ---------------------------------------------------------------- words */

int nvc_r_sign(char ch) {
    for (int i = 0; i < nvc_font.count; i++) {
        if (nvc_font.chars[i] == ch) {
            return i;
        }
    }
    return -1;
}

void nvc_r_sign_at(uint8_t *fb, int sign, int x, int y, bool black) {
    struct nvc_rb_box b;

    if (sign < 0 || sign >= nvc_font.count) {
        return;
    }

    const uint8_t *rows = &nvc_font.rows[sign * NVC_G_LETTER_H];

    if (!nvc_rb_clip(&b, x, y, nvc_font.width[sign], NVC_G_LETTER_H)) {
        return;
    }
    for (int yy = b.y0; yy <= b.y1; yy++) {
        uint8_t bits = rows[yy - y];

        for (int xx = b.x0; xx <= b.x1; xx++) {
            /* one byte a row: a sign is at most 8 wide */
            if (xx - x < 8 && (bits & (0x80u >> (xx - x))) != 0) {
                nvc_fb_set(fb, xx, yy, !black);
            }
        }
    }
}

int nvc_r_text_w(const char *s) {
    int w = 0;

    if (s == NULL) {
        return 0;
    }
    for (; *s != '\0'; s++) {
        int sign = nvc_r_sign(*s);

        w += sign < 0 ? NVC_G_UNKNOWN_ADVANCE : nvc_font.width[sign] + NVC_G_LETTER_GAP;
    }
    return w > 0 ? w - NVC_G_LETTER_GAP : 0;
}

void nvc_r_text(uint8_t *fb, const char *s, int x, int y, bool black) {
    if (s == NULL) {
        return;
    }
    for (; *s != '\0' && x < NVC_G_W; s++) { /* right of the screen nothing more can show */
        int sign = nvc_r_sign(*s);

        if (sign < 0) {
            x += NVC_G_UNKNOWN_ADVANCE;
            continue;
        }
        nvc_r_sign_at(fb, sign, x, y, black);
        x += nvc_font.width[sign] + NVC_G_LETTER_GAP;
    }
}

void nvc_r_text_c(uint8_t *fb, const char *s, int cx, int y, bool black) {
    nvc_r_text(fb, s, cx - (nvc_r_text_w(s) >> 1), y, black);
}

void nvc_r_text_r(uint8_t *fb, const char *s, int xr, int y, bool black) {
    nvc_r_text(fb, s, xr + 1 - nvc_r_text_w(s), y, black);
}

int nvc_r_num(char *buf, uint32_t n) {
    char back[10]; /* the digits, the last one first: 4294967295 has ten */
    int count = 0;

    do {
        back[count++] = (char)('0' + (int)(n % 10u));
        n /= 10u;
    } while (n != 0u);
    for (int i = 0; i < count; i++) {
        buf[i] = back[count - 1 - i];
    }
    buf[count] = '\0';
    return count;
}

void nvc_r_place(uint8_t *fb, uint8_t place, uint8_t place_n, bool kept, int y, int xl, int xr) {
    char s[24]; /* "255/255" at most; each number gets the 11 bytes that nvc_r_num() asks for */
    int len = nvc_r_num(s, place);

    s[len++] = '/';
    nvc_r_num(&s[len], place_n);

    if (!kept) {
        nvc_r_blit(fb, &nvc_spr_arrow_l, xl, y + NVC_G_PLACE_ARROW_DY, 0, -1);
        nvc_r_blit(fb, &nvc_spr_arrow_r, xr, y + NVC_G_PLACE_ARROW_DY, 0, -1);
        nvc_r_text_c(fb, s, NVC_G_CX, y, false);
        return;
    }

    int x = NVC_G_CX - ((NVC_G_KEPT_W + NVC_G_KEPT_GAP + nvc_r_text_w(s)) >> 1);

    nvc_r_blit(fb, &nvc_spr_check, x, y + NVC_G_KEPT_DY, 0, -1);
    nvc_r_text(fb, s, x + NVC_G_KEPT_W + NVC_G_KEPT_GAP, y, false);
}

/* ---------------------------------------------------------------- strip and pictures: whole frame rows */

/* Rows 0..19: today's strip, as the keyboard drew it. Only its 20 columns are taken. */
static void nvc_rb_strip(uint8_t *fb, const uint8_t *strip) {
    if (strip == NULL) {
        return;
    }
    for (int r = 0; r < NVC_FB_ROWS; r++) {
        uint8_t *dst = &fb[r * NVC_FB_STRIDE + NVC_RB_SPLIT];
        const uint8_t *src = &strip[r * NVC_STRIP_STRIDE];

        dst[0] = (uint8_t)((dst[0] & NVC_RB_SPLIT_BODY) | (src[0] & (uint8_t)~NVC_RB_SPLIT_BODY));
        memcpy(&dst[1], &src[1], NVC_STRIP_STRIDE - 1);
    }
}

/* Picture number "pic" of the right screen; NULL if there is no such picture. */
static const uint8_t *nvc_rb_picture(const struct nvc_right_gfx *g, unsigned pic) {
    if (g->pictures == NULL || pic >= g->picture_count) {
        return NULL;
    }
    return g->pictures[pic];
}

/* The body part of frame row "row" (upright column "row", rows 20..159) taken from one row of a
 * picture. Only its 140 columns are taken; the strip part of the frame row stays. */
static void nvc_rb_body_row(uint8_t *fb, int row, const uint8_t *src) {
    uint8_t *dst = &fb[row * NVC_FB_STRIDE];

    memcpy(dst, src, NVC_RB_SPLIT);
    dst[NVC_RB_SPLIT] = (uint8_t)((dst[NVC_RB_SPLIT] & (uint8_t)~NVC_RB_SPLIT_BODY) |
                                  (src[NVC_RB_SPLIT] & NVC_RB_SPLIT_BODY));
}

/* The body is one picture. */
static void nvc_rb_scene_picture(uint8_t *fb, const struct nvc_right_gfx *g, unsigned pic) {
    const uint8_t *p = nvc_rb_picture(g, pic);

    if (p == NULL) {
        return;
    }
    for (int x = 0; x < NVC_G_W; x++) {
        nvc_rb_body_row(fb, x, &p[x * NVC_PIC_STRIDE]);
    }
}

/* A step of the carousel on its way, slideRows() of the preview: the leaving picture has moved
 * "off" columns out, against the side the new picture comes from, and the new picture fills the
 * columns that it left free. The body is dark before; an upright column is a whole frame row. */
static void nvc_rb_scene_slide(uint8_t *fb, const struct nvc_right_gfx *g,
                               const struct nvc_right_view *v, int off) {
    const uint8_t *from = nvc_rb_picture(g, v->slide_from);
    const uint8_t *to = nvc_rb_picture(g, v->pic);
    int d = v->slide_dir;

    for (int x = 0; x < NVC_G_W; x++) {
        int xf = x + d * off;             /* the column of the leaving picture that shows at x */
        int xt = x - d * (NVC_G_W - off); /* the column of the coming picture that shows at x */

        if (from != NULL && xf >= 0 && xf < NVC_G_W) {
            nvc_rb_body_row(fb, x, &from[xf * NVC_PIC_STRIDE]);
        }
        if (to != NULL && xt >= 0 && xt < NVC_G_W) {
            nvc_rb_body_row(fb, x, &to[xt * NVC_PIC_STRIDE]);
        }
    }
}

/* ---------------------------------------------------------------- the frame */

void nvc_right_render(const struct nvc_right_view *v, const struct nvc_right_gfx *g, uint8_t *fb) {
    /* First all dark: nothing that the buffer held before can show, whatever the view says. */
    memset(fb, 0, NVC_FB_BYTES);

    /* 1. The strip, rows 0..19: drawRight(), drawStripPlace() of the preview. */
    if (v->strip == NVC_STRIP_PLACE) {
        nvc_r_place(fb, v->place, v->place_n, v->kept, NVC_G_STRIP_PLACE_Y, NVC_G_STRIP_ARROW_L_X,
                    NVC_G_STRIP_ARROW_R_X);
    } else {
        nvc_rb_strip(fb, g->strip);
        if (v->strip == NVC_STRIP_HOURGLASS) {
            nvc_r_blit(fb, &nvc_spr_sign_hourglass, NVC_G_SIGN_X, NVC_G_SIGN_Y, 0, -1);
        } else if (v->strip == NVC_STRIP_PAUSE) {
            nvc_r_blit(fb, &nvc_spr_sign_pause, NVC_G_SIGN_X, NVC_G_SIGN_Y, 0, -1);
        }
    }

    /* 2. The body, rows 20..159, by scene. A scene that this file does not know leaves it dark. */
    switch (v->scene) {
    case NVC_SCENE_PICTURE:
        nvc_rb_scene_picture(fb, g, v->pic);
        break;
    case NVC_SCENE_CAR_RIGHT:
        if (v->slide_k == 1) {
            nvc_rb_scene_slide(fb, g, v, NVC_SLIDE_OFF_1);
        } else if (v->slide_k == 2) {
            nvc_rb_scene_slide(fb, g, v, NVC_SLIDE_OFF_2);
        } else {
            nvc_rb_scene_picture(fb, g, v->pic);
        }
        break;
    case NVC_SCENE_LIST:
        nvc_r_scene_list(fb, v);
        break;
    case NVC_SCENE_CAR_LEFT:
        nvc_r_scene_car_left(fb, v);
        break;
    case NVC_SCENE_CAR_LETTERS:
        nvc_r_scene_car_letters(fb, v);
        break;
    case NVC_SCENE_CLOCK:
        nvc_r_scene_clock(fb, v);
        break;
    case NVC_SCENE_ABOUT:
        nvc_r_scene_about(fb, v);
        break;
    case NVC_SCENE_TIMER:
        nvc_r_scene_timer(fb, v);
        break;
    default:
        break;
    }

    /* 3. The flash at time up: rows 20..159 light-for-dark; the strip stays. */
    if (v->flash) {
        nvc_r_invert(fb, 0, NVC_G_BODY_Y, NVC_G_W, NVC_G_BODY_H);
    }
}
