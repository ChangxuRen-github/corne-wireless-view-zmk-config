/*
 * SPDX-License-Identifier: MIT
 *
 * nvc_right_render_timer.c - the right screen of the menu: the candle scenes of the timer and the
 * Clock screen (the scenes TIMER and CLOCK of nvc_right.h), and the box with the large number that
 * both end with.
 *
 * Plain C: no ZMK, no Zephyr, no LVGL, no state, no clock. Each scene is a pure function of the
 * view. It draws rows 20..159 only, and only through the shared routines of nvc_render.h, which
 * clip to the screen. Every position is a name of nvc_geo.h, every word and limit a name of
 * nvc_menu_def.h, every picture comes from nvc_art.h.
 *
 * The names in the comments (drawTimer(), drawClock(), numberBox()) are the functions of the
 * preview that this file was read from; nvc_menu_def.h says what the preview is.
 */

#include <stdbool.h>
#include <stdint.h>

#include "nvc_render.h"

#define NVC_BLIT_ALL (-1) /* nvc_r_blit(): every row of the picture */

/* ---------------------------------------------------------------- the box with a large number */

/* One large digit, its left column x, on the row of the digits. */
static void nvc_box_digit(uint8_t *fb, uint32_t digit, int x) {
    nvc_r_blit(fb, &nvc_digits[digit % 10u], x, NVC_G_DIGIT_Y, 0, NVC_BLIT_ALL);
}

/* numberBox(), the ground: the desk line and the box, rows 120..159. With ears the keys act on
 * this box: the four rows of the ears are cleared first. */
static void nvc_box_frame(uint8_t *fb, bool ears) {
    nvc_r_fill(fb, 0, NVC_G_BOX_Y, NVC_G_W, NVC_G_H - NVC_G_BOX_Y, false);
    nvc_r_blit(fb, &nvc_spr_box, 0, NVC_G_BOX_Y, 0, NVC_BLIT_ALL);
    if (ears) {
        nvc_r_fill(fb, 0, NVC_G_BOX_EAR_Y, NVC_G_W, NVC_G_BOX_EAR_H, false);
        nvc_r_blit(fb, &nvc_spr_ear, NVC_G_EAR_L_X, NVC_G_BOX_EAR_Y, 0, NVC_BLIT_ALL);
        nvc_r_blit(fb, &nvc_spr_ear, NVC_G_EAR_R_X, NVC_G_BOX_EAR_Y, 0, NVC_BLIT_ALL);
    }
}

/* numberBox(), a plain number and its unit: two digits, or one digit in the middle of the place
 * for two. With arrow heads: down means less, up means more; they are dark on the white field.
 * (This firmware never shows more than 60 here. As in the preview, a number of three digits or
 * more would show its first digit only.) */
static void nvc_box_number(uint8_t *fb, uint32_t n, const char *unit, bool chev) {
    if (n >= 10u && n < 100u) {
        nvc_box_digit(fb, n / 10u, NVC_G_DIGIT_TENS_X);
        nvc_box_digit(fb, n % 10u, NVC_G_DIGIT_UNITS_X);
    } else {
        while (n >= 10u) {
            n /= 10u;
        }
        nvc_box_digit(fb, n, NVC_G_DIGIT_ONE_X);
    }
    nvc_r_text(fb, unit, NVC_G_UNIT_X + ((NVC_G_UNIT_W - nvc_r_text_w(unit)) >> 1), NVC_G_UNIT_Y,
               true);
    if (chev) {
        nvc_r_blit(fb, &nvc_spr_chev_down, NVC_G_BOX_LESS_X, NVC_G_BOX_CHEV_Y, NVC_R_SWAP,
                   NVC_BLIT_ALL);
        nvc_r_blit(fb, &nvc_spr_chev_up, NVC_G_BOX_MORE_X, NVC_G_BOX_CHEV_Y, NVC_R_SWAP,
                   NVC_BLIT_ALL);
    }
}

/* numberBox(), m:ss: the last minute of a timer, and 0:00 at time up. The colon is two dark dots;
 * it is all that blinks at time up. */
static void nvc_box_mss(uint8_t *fb, uint32_t sec, bool colon_off) {
    nvc_box_digit(fb, sec / 60u, NVC_G_MSS_M_X);
    if (!colon_off) {
        nvc_r_fill(fb, NVC_G_COLON_X, NVC_G_COLON_Y1, NVC_G_COLON_W, NVC_G_COLON_H, false);
        nvc_r_fill(fb, NVC_G_COLON_X, NVC_G_COLON_Y2, NVC_G_COLON_W, NVC_G_COLON_H, false);
    }
    nvc_box_digit(fb, (sec % 60u) / 10u, NVC_G_MSS_S1_X);
    nvc_box_digit(fb, (sec % 60u) % 10u, NVC_G_MSS_S2_X);
}

/* ---------------------------------------------------------------- the candle scenes: drawTimer() */

/* Time up, "lights on": a white wall, the candle burnt down, the kitten awake and whole. */
static void nvc_lights_on(uint8_t *fb, const struct nvc_right_view *v) {
    nvc_r_fill(fb, 0, NVC_G_BODY_Y, NVC_G_W, NVC_G_WALL_H, true);
    nvc_r_blit(fb, &nvc_spr_holder, NVC_G_HOLDER_X, NVC_G_HOLDER_Y, NVC_R_SWAP, NVC_BLIT_ALL);
    nvc_r_blit(fb, &nvc_spr_smoke, NVC_G_DONE_SMOKE_X, NVC_G_DONE_SMOKE_Y, NVC_R_SWAP, NVC_BLIT_ALL);
    nvc_r_blit(fb, &nvc_spr_bubble, NVC_G_BUBBLE_X, NVC_G_BUBBLE_Y, 0, NVC_BLIT_ALL);
    nvc_r_text_c(fb, NVC_W_TIME, NVC_G_BUBBLE_CX, NVC_G_BUBBLE_TIME_Y, false);
    nvc_r_text_c(fb, NVC_W_UP, NVC_G_BUBBLE_CX, NVC_G_BUBBLE_UP_Y, false);
    nvc_r_blit(fb, &nvc_spr_awake, NVC_G_AWAKE_X, NVC_G_AWAKE_Y, 0, NVC_BLIT_ALL);
    if (v->mouth_shut) {
        nvc_r_blit(fb, &nvc_spr_awake_shut, NVC_G_MOUTH_X, NVC_G_MOUTH_Y, 0, NVC_BLIT_ALL);
    }
}

/* Rows of wax of a timer that is on (or was just broken off): the share of the whole length that
 * is left, rounded up. Never more than a whole candle: seconds above the whole length, or a whole
 * length of 0, cannot come from this firmware's left half, and must not move the candle out of
 * its place (nor divide by 0). */
static int nvc_wax_rows(uint32_t sec, uint32_t total) {
    if (total == 0u || sec >= total) {
        return NVC_CANDLE_ROWS;
    }
    return (int)nvc_cdiv((uint32_t)NVC_CANDLE_ROWS * sec, total);
}

/* The candle on its holder: the wax, one dark ring for every NVC_RING_S seconds of the whole
 * length, the wax that ran down, the flame or the wick, and the smoke of a candle that goes out.
 * "top" is the first row of wax. */
static void nvc_candle(uint8_t *fb, uint8_t candle, bool flame_b, int wax, uint32_t total) {
    const int top = NVC_G_WAX_BOTTOM + 1 - wax;
    const int drip_rows = wax < (int)nvc_spr_drip.h ? wax : (int)nvc_spr_drip.h;
    const struct nvc_sprite *flame = &nvc_spr_wick; /* SET and OUT: not lit */

    nvc_r_blit(fb, &nvc_spr_holder, NVC_G_HOLDER_X, NVC_G_HOLDER_Y, 0, NVC_BLIT_ALL);
    nvc_r_fill(fb, NVC_G_WAX_X, top, NVC_G_WAX_W, wax, true);
    for (uint32_t k = 1u; (uint32_t)NVC_RING_S * k < total; k++) {
        int y = NVC_G_WAX_BOTTOM -
                (int)nvc_rdiv((uint32_t)NVC_CANDLE_ROWS * (uint32_t)NVC_RING_S * k, total);

        if (y > top + 1) {
            nvc_r_fill(fb, NVC_G_RING_X, y, NVC_G_RING_W, 1, false);
        }
    }
    if (drip_rows > 0) {
        nvc_r_blit(fb, &nvc_spr_drip, NVC_G_DRIP_X, top, 0, drip_rows);
    }
    if (candle == NVC_CANDLE_RUNNING) {
        flame = flame_b ? &nvc_spr_flame_b : &nvc_spr_flame_a;
    } else if (candle == NVC_CANDLE_PAUSED) {
        flame = &nvc_spr_flame_small;
    }
    nvc_r_blit(fb, flame, NVC_G_FLAME_X, top + NVC_G_FLAME_DY, 0, NVC_BLIT_ALL);
    if (candle == NVC_CANDLE_OUT) {
        nvc_r_blit(fb, &nvc_spr_smoke, NVC_G_OUT_SMOKE_X, top + NVC_G_OUT_SMOKE_DY, 0,
                   NVC_G_OUT_SMOKE_ROWS);
    }
}

/* The kitten in the light of the candle: white light and shut eyes while the candle burns, else dim
 * light (every other pixel of the dome) and open eyes that look left, to the candle. */
static void nvc_candle_kitten(uint8_t *fb, bool burning) {
    const struct nvc_sprite *eye = burning ? &nvc_spr_eye_shut : &nvc_spr_eye_left;

    nvc_r_blit(fb, &nvc_spr_dome, NVC_G_DOME_X, NVC_G_DOME_Y, burning ? 0u : NVC_R_EVEN,
               NVC_BLIT_ALL);
    nvc_r_blit(fb, &nvc_spr_kitten, NVC_G_KITTEN_X, NVC_G_KITTEN_Y, 0, NVC_BLIT_ALL);
    nvc_r_blit(fb, &nvc_spr_marks, NVC_G_KITTEN_X, NVC_G_KITTEN_Y, 0, NVC_BLIT_ALL);
    nvc_r_blit(fb, eye, NVC_G_EYE_L_X, NVC_G_EYE_Y, 0, NVC_BLIT_ALL);
    nvc_r_blit(fb, eye, NVC_G_EYE_R_X, NVC_G_EYE_Y, 0, NVC_BLIT_ALL);
}

void nvc_r_scene_timer(uint8_t *fb, const struct nvc_right_view *v) {
    /* the whole length is never more than the message can carry: that bounds the rings below */
    const uint32_t total = v->total_s > (uint32_t)NVC_TOTAL_HIGH_S ? (uint32_t)NVC_TOTAL_HIGH_S
                                                                    : v->total_s;
    uint8_t candle = v->candle;

    if (candle == NVC_CANDLE_DONE) {
        nvc_lights_on(fb, v);
        nvc_box_frame(fb, false);
        nvc_box_mss(fb, 0u, v->colon_off);
        return;
    }
    if (candle != NVC_CANDLE_RUNNING && candle != NVC_CANDLE_PAUSED && candle != NVC_CANDLE_OUT) {
        candle = NVC_CANDLE_SET; /* also for a number that is no candle scene */
    }

    nvc_r_fill(fb, 0, NVC_G_BODY_Y, NVC_G_W, NVC_G_WALL_H, false);
    nvc_candle(fb, candle, v->flame_b,
               candle == NVC_CANDLE_SET ? NVC_CANDLE_ROWS : nvc_wax_rows(v->sec, total), total);
    nvc_candle_kitten(fb, candle == NVC_CANDLE_RUNNING);
    if (candle == NVC_CANDLE_SET) {
        nvc_r_text(fb, NVC_W_SET, NVC_G_SET_X, NVC_G_SET_Y, false);
    } else if (candle == NVC_CANDLE_RUNNING) {
        nvc_r_blit(fb, &nvc_spr_zzz, NVC_G_ZZZ_X, NVC_G_ZZZ_Y, 0, NVC_BLIT_ALL);
    }

    /* the number: the minutes set; else the minutes left, rounded up; in the last minute m:ss */
    nvc_box_frame(fb, candle == NVC_CANDLE_SET);
    if (candle == NVC_CANDLE_SET) {
        nvc_box_number(fb, v->total_s / 60u, NVC_W_MIN, true);
    } else if (v->sec > 60u) {
        nvc_box_number(fb, nvc_cdiv(v->sec, 60u), NVC_W_MIN, false);
    } else {
        nvc_box_mss(fb, v->sec, false);
    }
}

/* ---------------------------------------------------------------- the Clock screen: drawClock() */

/* The hour as a large number; the kitten looks up at the sun, the half sun or the moon. */
void nvc_r_scene_clock(uint8_t *fb, const struct nvc_right_view *v) {
    const uint8_t hour = v->hour;
    const struct nvc_sprite *sky = &nvc_spr_moon;

    if (hour == 6u || hour == 18u) {
        sky = &nvc_spr_half_sun;
    } else if (hour >= 7u && hour <= 17u) {
        sky = &nvc_spr_sun;
    }

    nvc_r_fill(fb, 0, NVC_G_BODY_Y, NVC_G_W, NVC_G_WALL_H, false);
    nvc_r_text_c(fb, NVC_W_CLOCK, NVC_G_CX, NVC_G_CLOCK_TITLE_Y, false);
    nvc_r_blit(fb, sky, NVC_G_SKY_X, NVC_G_SKY_Y, 0, NVC_BLIT_ALL);
    nvc_r_blit(fb, &nvc_spr_dome, NVC_G_CLOCK_DOME_X, NVC_G_CLOCK_DOME_Y, 0, NVC_BLIT_ALL);
    nvc_r_blit(fb, &nvc_spr_kitten, NVC_G_CLOCK_KITTEN_X, NVC_G_CLOCK_KITTEN_Y, 0, NVC_BLIT_ALL);
    nvc_r_blit(fb, &nvc_spr_marks, NVC_G_CLOCK_KITTEN_X, NVC_G_CLOCK_KITTEN_Y, 0, NVC_BLIT_ALL);
    nvc_r_blit(fb, &nvc_spr_eye_up, NVC_G_CLOCK_EYE_L_X, NVC_G_CLOCK_EYE_Y, 0, NVC_BLIT_ALL);
    nvc_r_blit(fb, &nvc_spr_eye_up, NVC_G_CLOCK_EYE_R_X, NVC_G_CLOCK_EYE_Y, 0, NVC_BLIT_ALL);

    nvc_box_frame(fb, true);
    nvc_box_number(fb, hour, NVC_W_H, true);
}
