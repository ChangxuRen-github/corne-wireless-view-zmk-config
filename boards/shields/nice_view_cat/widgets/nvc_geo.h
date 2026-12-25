/*
 * SPDX-License-Identifier: MIT
 *
 * nvc_geo.h - WHERE THINGS ARE on the two screens of the menu: every coordinate, once.
 *
 * Screen coordinates: x 0..67 from the left, y 0..159 from the top, the screen upright as on the
 * keyboard. Rows 0..19 are the top strip; rows 20..159 are "the body".
 * The C renderer of the right half (nvc_right_render*.c) and the simulator page of the menu (which
 * gets these numbers as a small JSON file that the C compiler makes from this header) both read their
 * numbers from this file and from no other place. Plain C11.
 *
 * Each block names the function of the preview (the simulator page, see nvc_menu_def.h) it was read from.
 */

#ifndef NVC_GEO_H
#define NVC_GEO_H

/* ---- the screen */
#define NVC_G_W 68
#define NVC_G_H 160
#define NVC_G_STRIP_H 20                   /* rows 0..19 */
#define NVC_G_BODY_Y 20
#define NVC_G_BODY_H 140
#define NVC_G_CX 34 /* textC(): a centred word of width w starts at NVC_G_CX - (w >> 1) */

/* ---- the letters: text(), textW() */
#define NVC_G_LETTER_H 8
#define NVC_G_LETTER_GAP 1       /* free columns between two letters */
#define NVC_G_UNKNOWN_ADVANCE 4  /* a sign that the letter set does not have: this many columns, nothing drawn */

/* ---- the timer's sign in the top strip: drawRight(), TS.sign (measured by the build: 36, 3, 9, 12) */
#define NVC_G_SIGN_X 36
#define NVC_G_SIGN_Y 3
#define NVC_G_SIGN_W 9
#define NVC_G_SIGN_H 12

/* ---- the place in a carousel: carPlace(), KEPT, drawStripPlace(), drawCarLeft() */
#define NVC_G_PLACE_ARROW_DY (-2)  /* the arrow heads start 2 rows above the digits */
#define NVC_G_KEPT_W 6             /* the mark of a kept picture is 6 wide */
#define NVC_G_KEPT_GAP 3           /* free columns between the mark and the place */
#define NVC_G_KEPT_DY 1            /* the mark starts 1 row below the top of the digits */
#define NVC_G_STRIP_PLACE_Y 6      /* right-screen carousel: the place in the strip (the strip is all dark) */
#define NVC_G_STRIP_ARROW_L_X 3
#define NVC_G_STRIP_ARROW_R_X 59
#define NVC_G_CARD_PLACE_Y 67      /* left-screen carousel: the place on the card */
#define NVC_G_CARD_ARROW_L_X 6
#define NVC_G_CARD_ARROW_R_X 56

/* ---- lists: LIST, listView(), listLast(), listFirst(), drawList() */
#define NVC_G_LIST_TOP 30        /* first row of the first board */
#define NVC_G_LIST_GAP 4         /* free rows between two boards */
#define NVC_G_LIST_H1 20         /* a board of one line */
#define NVC_G_LIST_H2 30         /* a board of two lines */
#define NVC_G_LIST_BOTTOM 147    /* no board reaches below this row */
#define NVC_G_LIST_KITTEN_MAX 99 /* a whole list that ends at or above this row gets the kitten below */
#define NVC_G_LIST_HEAD_Y 24     /* a header line: the row of its letters */
#define NVC_G_LIST_TOP_HEAD 40   /* ... and the first row of the boards under it */
#define NVC_G_MORE_X 30          /* arrow heads "more boards": 9 x 5 */
#define NVC_G_MORE_UP_Y 21
#define NVC_G_MORE_DOWN_Y 150

/* ---- one board: board(), BOARD */
#define NVC_G_BOARD_X 3           /* the white field of a chosen board: x 3..64 */
#define NVC_G_BOARD_W 62
#define NVC_G_BOARD_SIDE_L_X 1    /* side lines, rows top + 2 .. top + h - 3 */
#define NVC_G_BOARD_SIDE_R_X 66
#define NVC_G_BOARD_CORNER_L_X 2  /* one pixel each at rows top + 1 and top + h - 2 */
#define NVC_G_BOARD_CORNER_R_X 65
#define NVC_G_EAR_L_X 8           /* cat ears 7 x 4, in the 4 rows above the chosen board */
#define NVC_G_EAR_R_X 53
#define NVC_G_EAR_DY (-4)
#define NVC_G_LABEL_DY 6          /* first line of words: this many rows below the top of the board */
#define NVC_G_LABEL_LINE 10       /* the second line this many rows further down */
#define NVC_G_CHOICE_TEXT_X 14    /* a choice list (later): all words start here */
#define NVC_G_CHOICE_MARK_X 5     /* ... and the mark, 6 x 6, in the middle of the board's height */
#define NVC_G_CHOICE_MARK_H 6

/* ---- the header line of a list: HEAD, headerPlan(), headerLine() */
#define NVC_G_HEAD_WORD_GAP 3 /* a blank between two words adds (this - 1) columns */
#define NVC_G_HEAD_DIGIT 6    /* the number has a place two digits wide: 2 x this + 1 columns */

/* ---- the kitten on the floor below a short list or a card: kittenBelow() */
#define NVC_G_FLOOR_Y 156 /* a white line over the whole width, 2 rows */
#define NVC_G_FLOOR_H 2
#define NVC_G_KB_DOME_X 12
#define NVC_G_KB_DOME_Y 104
#define NVC_G_KB_KITTEN_X 15
#define NVC_G_KB_KITTEN_Y 112
#define NVC_G_KB_EYE_L_X 21
#define NVC_G_KB_EYE_R_X 38
#define NVC_G_KB_EYE_Y 122

/* ---- the card of the left-screen carousel: drawCarLeft() */
#define NVC_G_CARD_BOARD_TOP 30   /* a chosen board of two lines with ears; its words at +6 and +16 */
#define NVC_G_CARD_BOARD_H 30
#define NVC_G_CARD_NAME_Y 85      /* the name of the look on one line */
#define NVC_G_CARD_NAME_Y1 80     /* ... or on two */
#define NVC_G_CARD_NAME_Y2 90

/* ---- the card of the theme chooser (FONT): drawCarLetters(). The place, its arrow heads, the name on
 *      one or two lines (NVC_G_CARD_NAME_Y, or _Y1 and _Y2) and the kitten are those of the card above. */
#define NVC_G_LCARD_BOARD_TOP 35  /* a chosen board of one line with ears; its word at +6. It lies in the
                                     middle of the rows 30..59 that the board of the card above takes */
#define NVC_G_LCARD_BOARD_H 20

/* ---- the box with a large number: numberBox() */
#define NVC_G_BOX_Y 120           /* the picture "box" (desk line and box), 68 x 40 */
#define NVC_G_BOX_EAR_Y 122       /* with ears: rows 122..125 are cleared first, then the two ears */
#define NVC_G_BOX_EAR_H 4
#define NVC_G_DIGIT_Y 131         /* large digits, 13 x 21 */
#define NVC_G_DIGIT_TENS_X 8      /* a number of two digits */
#define NVC_G_DIGIT_UNITS_X 23
#define NVC_G_DIGIT_ONE_X 15      /* a number of one digit */
#define NVC_G_MSS_M_X 9           /* m:ss */
#define NVC_G_MSS_S1_X 31
#define NVC_G_MSS_S2_X 46
#define NVC_G_COLON_X 25          /* two dots, 3 x 3, dark on the white field */
#define NVC_G_COLON_W 3
#define NVC_G_COLON_H 3
#define NVC_G_COLON_Y1 137
#define NVC_G_COLON_Y2 144
#define NVC_G_UNIT_X 42           /* the unit (MIN, H) is centred in a place 19 wide: x + ((19 - w) >> 1) */
#define NVC_G_UNIT_W 19
#define NVC_G_UNIT_Y 144
#define NVC_G_BOX_LESS_X 42       /* arrow heads on the box, 9 x 5: down = less, up = more */
#define NVC_G_BOX_MORE_X 52
#define NVC_G_BOX_CHEV_Y 133

/* ---- the candle scene: drawTimer(), TS */
#define NVC_G_WALL_H 100          /* rows 20..119 are filled first (dark; white at time up) */
#define NVC_G_CANDLE_CX 10        /* middle column of the candle */
#define NVC_G_WAX_BOTTOM 111      /* lowest row of wax; top of the wax = 112 - rows of wax */
#define NVC_G_WAX_X 5             /* wax 11 wide */
#define NVC_G_WAX_W 11
#define NVC_G_HOLDER_X 2
#define NVC_G_HOLDER_Y 112
#define NVC_G_RING_X 6            /* a dark ring: 9 x 1, only if its row is more than 1 below the top of the wax */
#define NVC_G_RING_W 9
#define NVC_G_DRIP_X 4            /* wax that ran down, 13 wide, at the top of the wax; at most as many rows as wax */
#define NVC_G_FLAME_X 2           /* flame and wick pictures, 17 x 16: 16 rows above the top of the wax */
#define NVC_G_FLAME_DY (-16)
#define NVC_G_OUT_SMOKE_X 6       /* going out: the first 22 rows of the smoke picture, 27 rows above the top of the wax */
#define NVC_G_OUT_SMOKE_DY (-27)
#define NVC_G_OUT_SMOKE_ROWS 22
#define NVC_G_DOME_X 23           /* the light behind the kitten, 44 x 52 */
#define NVC_G_DOME_Y 68
#define NVC_G_KITTEN_X 26         /* kitten and its white marks, 38 x 44 */
#define NVC_G_KITTEN_Y 76
#define NVC_G_EYE_L_X 32          /* eyes 9 x 9 */
#define NVC_G_EYE_R_X 49
#define NVC_G_EYE_Y 86
#define NVC_G_SET_X 37            /* the word SET */
#define NVC_G_SET_Y 34
#define NVC_G_ZZZ_X 47            /* the three Z, 21 x 36 */
#define NVC_G_ZZZ_Y 30
/* time up: lights on */
#define NVC_G_DONE_SMOKE_X 6      /* the whole smoke picture, dark */
#define NVC_G_DONE_SMOKE_Y 88
#define NVC_G_BUBBLE_X 12         /* dark speech bubble, 42 x 30 */
#define NVC_G_BUBBLE_Y 24
#define NVC_G_BUBBLE_CX 33        /* its two words are centred on this column */
#define NVC_G_BUBBLE_TIME_Y 28
#define NVC_G_BUBBLE_UP_Y 38
#define NVC_G_AWAKE_X 19          /* the kitten awake, 48 x 64 */
#define NVC_G_AWAKE_Y 56
#define NVC_G_MOUTH_X 38          /* its shut mouth, 6 x 5, over the open one */
#define NVC_G_MOUTH_Y 84

/* ---- the Clock screen: drawClock() */
#define NVC_G_CLOCK_TITLE_Y 26
#define NVC_G_SKY_X 25            /* sun, half sun or moon, 17 x 17 */
#define NVC_G_SKY_Y 40
#define NVC_G_CLOCK_DOME_X 12
#define NVC_G_CLOCK_DOME_Y 68
#define NVC_G_CLOCK_KITTEN_X 15
#define NVC_G_CLOCK_KITTEN_Y 76
#define NVC_G_CLOCK_EYE_L_X 21
#define NVC_G_CLOCK_EYE_R_X 38
#define NVC_G_CLOCK_EYE_Y 86

/* ---- the About card: drawAbout() */
#define NVC_G_ABOUT_BOARD_TOP 30  /* a board that is not chosen, 64 rows tall */
#define NVC_G_ABOUT_BOARD_H 64
#define NVC_G_ABOUT_TITLE_Y 37
#define NVC_G_ABOUT_LINE_X 6      /* two white lines, 56 x 1 */
#define NVC_G_ABOUT_LINE_W 56
#define NVC_G_ABOUT_LINE1_Y 49
#define NVC_G_ABOUT_LINE2_Y 77
#define NVC_G_ABOUT_TEXT_X 6      /* LEFT and RIGHT start here */
#define NVC_G_ABOUT_NUM_XR 61     /* the two numbers end at this column */
#define NVC_G_ABOUT_LEFT_Y 54
#define NVC_G_ABOUT_RIGHT_Y 65
#define NVC_G_ABOUT_VERSION_Y 81

/* ---- the left screen (the firmware's own rectangles; cat_art.h has them as CAT_CLOCK_*, CAT_WPM_*, CAT_LAYER_*) */
#define NVC_G_L_DIAL_X 8          /* the white timer dial, 14 x 14, over the hour dial: drawLeftScene() */
#define NVC_G_L_DIAL_Y 54
#define NVC_G_L_DIAL_W 14
#define NVC_G_L_SIGN_X 36         /* the white field of the hanging sign, 26 x 10 */
#define NVC_G_L_SIGN_Y 70
#define NVC_G_L_SIGN_W 26
#define NVC_G_L_SIGN_H 10
#define NVC_G_L_BOX_X 4           /* the white field of the layer box, 60 x 16 */
#define NVC_G_L_BOX_Y 136
#define NVC_G_L_BOX_W 60
#define NVC_G_L_BOX_H 16

#endif /* NVC_GEO_H */
