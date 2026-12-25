/*
 * SPDX-License-Identifier: MIT
 *
 * nvc_right_render_list.c - the right half's renderer, second file: the scenes made of boards and words.
 *
 *   LIST         the boards of a list; above the two lists of a timer a header line with the time left
 *   CAR_LEFT     the card of the left-screen carousel: its title, the place, the name of the look
 *   CAR_LETTERS  the card of the theme chooser (FONT): its title, the place, the name of the theme
 *   ABOUT        the About card: both batteries and the version of the menu
 *
 * Plain C, no state, no clock. Each scene draws rows 20..159 for the view it is given and nothing in
 * rows 0..19. Every pixel goes through the shared routines of nvc_render.h, which clip to the screen.
 * Where things are: nvc_geo.h. The lists and the words: nvc_menu_def.h. Pictures and letters: nvc_art.h.
 *
 * Read from the preview's drawList(), listView(), listFirst(), listLast(), timerHeader(), timerItems(),
 * headerPlan(), board(), kittenBelow(), drawCarLeft() and drawAbout() (nvc_menu_def.h says what "the
 * preview" is). The card of the theme chooser came with version 2 of the menu: drawCarLetters() of the
 * simulator page.
 */

#include "nvc_render.h"

#include "nvc_letters_themes.h" /* the list of the themes: NVC_THEME_COUNT, NVC_THEMES */

/* A timer shows minutes while more than this many whole seconds are left, else seconds. */
#define NVC_RL_MINUTE_S 60

/* The longest header: "PAUSED " + 10 digits + "M", or 10 digits + " MIN LEFT"; and the closing 0. */
#define NVC_RL_HEAD_BYTES 24

/* ---------------------------------------------------------------- the parts that the scenes share */

/* Every scene of this file starts with a dark body. */
static void nvc_rl_body_dark(uint8_t *fb) {
    nvc_r_fill(fb, 0, NVC_G_BODY_Y, NVC_G_W, NVC_G_BODY_H, false);
}

/*
 * One board, h rows tall from row "top" on: board() of the preview. The outline has cut corners: the
 * top and bottom lines, the two side lines two rows shorter at each end, one pixel in each corner.
 * A chosen board is white inside and wears two cat ears above its top line.
 */
static void nvc_rl_board(uint8_t *fb, int top, int h, bool chosen) {
    nvc_r_fill(fb, NVC_G_BOARD_X, top, NVC_G_BOARD_W, 1, true);
    nvc_r_fill(fb, NVC_G_BOARD_X, top + h - 1, NVC_G_BOARD_W, 1, true);
    nvc_r_fill(fb, NVC_G_BOARD_SIDE_L_X, top + 2, 1, h - 4, true);
    nvc_r_fill(fb, NVC_G_BOARD_SIDE_R_X, top + 2, 1, h - 4, true);
    nvc_r_fill(fb, NVC_G_BOARD_CORNER_L_X, top + 1, 1, 1, true);
    nvc_r_fill(fb, NVC_G_BOARD_CORNER_R_X, top + 1, 1, 1, true);
    nvc_r_fill(fb, NVC_G_BOARD_CORNER_L_X, top + h - 2, 1, 1, true);
    nvc_r_fill(fb, NVC_G_BOARD_CORNER_R_X, top + h - 2, 1, 1, true);
    if (chosen) {
        nvc_r_fill(fb, NVC_G_BOARD_X, top + 2, NVC_G_BOARD_W, h - 4, true);
        nvc_r_blit(fb, &nvc_spr_ear, NVC_G_EAR_L_X, top + NVC_G_EAR_DY, 0, -1);
        nvc_r_blit(fb, &nvc_spr_ear, NVC_G_EAR_R_X, top + NVC_G_EAR_DY, 0, -1);
    }
}

/*
 * The room under a short list or a card: the kitten on the floor, in white light. kittenBelow() of
 * the preview. "eye" is the picture of one eye; it is drawn twice.
 */
static void nvc_rl_kitten_below(uint8_t *fb, const struct nvc_sprite *eye) {
    nvc_r_fill(fb, 0, NVC_G_FLOOR_Y, NVC_G_W, NVC_G_FLOOR_H, true);
    nvc_r_blit(fb, &nvc_spr_dome, NVC_G_KB_DOME_X, NVC_G_KB_DOME_Y, 0, -1);
    nvc_r_blit(fb, &nvc_spr_kitten, NVC_G_KB_KITTEN_X, NVC_G_KB_KITTEN_Y, 0, -1);
    nvc_r_blit(fb, &nvc_spr_marks, NVC_G_KB_KITTEN_X, NVC_G_KB_KITTEN_Y, 0, -1);
    nvc_r_blit(fb, eye, NVC_G_KB_EYE_L_X, NVC_G_KB_EYE_Y, 0, -1);
    nvc_r_blit(fb, eye, NVC_G_KB_EYE_R_X, NVC_G_KB_EYE_Y, 0, -1);
}

/* Copies "word" to "at", closes it with a 0 and returns where the 0 stands. */
static char *nvc_rl_append(char *at, const char *word) {
    while (*word != '\0') {
        *at++ = *word++;
    }
    *at = '\0';
    return at;
}

/* ---------------------------------------------------------------- LIST */

/*
 * The header line of a timer's list into buf (NVC_RL_HEAD_BYTES): timerHeader() of the preview.
 * Running: "12 MIN LEFT", in the last minute "45 S LEFT". Paused: "PAUSED 12M", "PAUSED 45S".
 * Minutes are rounded up, like the number in the box of the candle scene.
 */
static void nvc_rl_header_text(char *buf, bool paused, uint32_t sec) {
    bool in_min = sec > NVC_RL_MINUTE_S;
    uint32_t n = in_min ? nvc_cdiv(sec, NVC_RL_MINUTE_S) : sec;
    char *at = buf;

    if (paused) {
        at = nvc_rl_append(at, NVC_W_HEAD_PAUSED);
        at += nvc_r_num(at, n);
        nvc_rl_append(at, in_min ? NVC_W_HEAD_M : NVC_W_HEAD_S);
    } else {
        at += nvc_r_num(at, n);
        nvc_rl_append(at, in_min ? NVC_W_HEAD_MIN_LEFT : NVC_W_HEAD_S_LEFT);
    }
}

/*
 * The header line, white, its letters on row y: headerPlan() and headerLine() of the preview.
 * It is not laid out like other words: a blank between two words adds only NVC_G_HEAD_WORD_GAP - 1
 * columns (so that "12 MIN LEFT" fits the screen), and the number has a place two digits wide: a
 * number of one digit stands in the right-hand half of it, so that nothing else in the line moves
 * when the number changes. The whole line is centred like a word.
 * Two rounds over the text: the first only measures, the second draws.
 */
static void nvc_rl_header_line(uint8_t *fb, const char *s, int y) {
    int first = -1; /* where the number starts */
    int digits = 0;
    int x0 = 0;

    for (int i = 0; s[i] != '\0'; i++) {
        if (s[i] >= '0' && s[i] <= '9') {
            if (first < 0) {
                first = i;
            }
            digits++;
        } else if (first >= 0) {
            break;
        }
    }

    for (int round = 0; round < 2; round++) {
        int x = x0;

        for (int i = 0; s[i] != '\0'; i++) {
            int sign;

            if (i == first && digits == 1) {
                x += NVC_G_HEAD_DIGIT + 1;
            }
            if (s[i] == ' ') {
                x += NVC_G_HEAD_WORD_GAP - 1; /* the letter before left one free column already */
                continue;
            }
            sign = nvc_r_sign(s[i]);
            if (sign < 0) {
                x += NVC_G_UNKNOWN_ADVANCE;
                continue;
            }
            if (round == 1) {
                nvc_r_sign_at(fb, sign, x, y, false);
            }
            x += nvc_font.width[sign] + NVC_G_LETTER_GAP;
        }
        if (round == 0) {
            int w = x > 0 ? x - NVC_G_LETTER_GAP : 0; /* the width of the line */

            x0 = NVC_G_CX - (w >> 1);
        }
    }
}

/*
 * One line of words on a board, centred: black on a chosen board, else white. A grey word (a board
 * that cannot be used now): every other pixel of its rectangle gets the colour of the board's ground.
 */
static void nvc_rl_label(uint8_t *fb, const char *s, int y, bool chosen, bool grey) {
    nvc_r_text_c(fb, s, NVC_G_CX, y, chosen);
    if (grey) {
        int w = nvc_r_text_w(s);

        nvc_r_checker(fb, NVC_G_CX - (w >> 1), y, w, NVC_G_LETTER_H, chosen);
    }
}

/*
 * drawList() with listView(), listFirst() and listLast() of the preview.
 * The lists of this menu all fit the screen, so "first" is always 0 and no arrow head "more boards"
 * shows; the rule for a longer list is kept for a later entry. A choice list (a mark before the
 * words) is not drawn yet.
 */
void nvc_r_scene_list(uint8_t *fb, const struct nvc_right_view *v) {
    enum nvc_list list = (enum nvc_list)v->list;
    bool paused = v->list == NVC_LIST_TIMER_PAUSED;
    bool head = paused || v->list == NVC_LIST_TIMER_RUN;
    int n = nvc_list_len(list);
    int rows = head ? NVC_LIST_ROWS_HEADER : NVC_LIST_ROWS;
    int top = head ? NVC_G_LIST_TOP_HEAD : NVC_G_LIST_TOP;
    int first = (int)v->sel - 2; /* which boards show follows from the chosen one alone */
    int last;

    if (first > n - rows) {
        first = n - rows;
    }
    if (first < 0) {
        first = 0;
    }
    last = first - 1;

    nvc_rl_body_dark(fb);

    if (head) {
        char text[NVC_RL_HEAD_BYTES];

        nvc_rl_header_text(text, paused, v->sec);
        nvc_rl_header_line(fb, text, NVC_G_LIST_HEAD_Y);
    }

    for (int i = first; i < n; i++) {
        enum nvc_item item = nvc_list_item(list, (uint8_t)i);
        const struct nvc_item_def *def = nvc_item_def(item);
        int h = def->line2 != NULL ? NVC_G_LIST_H2 : NVC_G_LIST_H1;
        bool chosen = i == (int)v->sel;
        /* +5 MIN cannot be used while the header says 60 minutes, -5 MIN in the last minute */
        bool grey = (item == NVC_ITEM_PLUS && v->sec > NVC_GREY_PLUS_S) ||
                    (item == NVC_ITEM_MINUS && v->sec <= NVC_GREY_MINUS_S);

        if (top + h - 1 > NVC_G_LIST_BOTTOM) {
            break; /* this board and the ones after it do not fit */
        }
        nvc_rl_board(fb, top, h, chosen);
        nvc_rl_label(fb, def->line1, top + NVC_G_LABEL_DY, chosen, grey);
        if (def->line2 != NULL) {
            nvc_rl_label(fb, def->line2, top + NVC_G_LABEL_DY + NVC_G_LABEL_LINE, chosen, grey);
        }
        last = i;
        top += h + NVC_G_LIST_GAP;
    }

    if (first > 0) {
        nvc_r_blit(fb, &nvc_spr_chev_up, NVC_G_MORE_X, NVC_G_MORE_UP_Y, 0, -1);
    }
    if (last < n - 1) {
        nvc_r_blit(fb, &nvc_spr_chev_down, NVC_G_MORE_X, NVC_G_MORE_DOWN_Y, 0, -1);
    }
    /* the whole list shows and leaves room below it: the kitten
     * (top - NVC_G_LIST_GAP - 1 is the last row of the last board) */
    if (first == 0 && last == n - 1 && top - NVC_G_LIST_GAP - 1 <= NVC_G_LIST_KITTEN_MAX) {
        nvc_rl_kitten_below(fb, &nvc_spr_eye_up);
    }
}

/* ---------------------------------------------------------------- CAR_LEFT */

/*
 * The carousel of the left screen, seen on the right screen: drawCarLeft() of the preview. A chosen
 * board with the title, the place between two arrow heads (or behind the mark of a kept look), the
 * name of the look on one or two lines, and the kitten, which looks over to the left screen.
 */
void nvc_r_scene_car_left(uint8_t *fb, const struct nvc_right_view *v) {
    nvc_rl_body_dark(fb);

    nvc_rl_board(fb, NVC_G_CARD_BOARD_TOP, NVC_G_CARD_BOARD_H, true);
    nvc_r_text_c(fb, NVC_W_CARD_LEFT_1, NVC_G_CX, NVC_G_CARD_BOARD_TOP + NVC_G_LABEL_DY, true);
    nvc_r_text_c(fb, NVC_W_CARD_LEFT_2, NVC_G_CX, NVC_G_CARD_BOARD_TOP + NVC_G_LABEL_DY + NVC_G_LABEL_LINE,
                 true);

    nvc_r_place(fb, v->place, v->place_n, v->kept, NVC_G_CARD_PLACE_Y, NVC_G_CARD_ARROW_L_X,
                NVC_G_CARD_ARROW_R_X);

    if (v->look < nvc_look_count) {
        const char *const *name = nvc_look_names[v->look];

        if (name[1] == NULL) {
            nvc_r_text_c(fb, name[0], NVC_G_CX, NVC_G_CARD_NAME_Y, false);
        } else {
            nvc_r_text_c(fb, name[0], NVC_G_CX, NVC_G_CARD_NAME_Y1, false);
            nvc_r_text_c(fb, name[1], NVC_G_CX, NVC_G_CARD_NAME_Y2, false);
        }
    }

    nvc_rl_kitten_below(fb, &nvc_spr_eye_left);
}

/* ---------------------------------------------------------------- CAR_LETTERS */

/* The name of every theme as its card writes it, by the number of the theme: one or two lines of the
 * menu's letters (the second is NULL for a name of one line). */
#define NVC_RL_THEME_CARD_(number, name, card1, card2) [number] = {card1, card2},
static const char *const nvc_rl_theme_card[NVC_THEME_COUNT][2] = {NVC_THEMES(NVC_RL_THEME_CARD_)};
#undef NVC_RL_THEME_CARD_

/*
 * The chooser of the theme (FONT), seen on the right screen: drawCarLetters() of the simulator page.
 * A chosen board of one line with the title, the place between two arrow heads (or behind the mark of
 * a kept theme), the name of the theme on one or two lines, and the kitten, which looks over to the
 * left screen: the theme itself shows there. Place, name and kitten stand where the card above has
 * them; the board lies in the middle of the rows that the board of two lines takes there.
 */
void nvc_r_scene_car_letters(uint8_t *fb, const struct nvc_right_view *v) {
    nvc_rl_body_dark(fb);

    nvc_rl_board(fb, NVC_G_LCARD_BOARD_TOP, NVC_G_LCARD_BOARD_H, true);
    nvc_r_text_c(fb, NVC_W_CARD_LETTERS, NVC_G_CX, NVC_G_LCARD_BOARD_TOP + NVC_G_LABEL_DY, true);

    nvc_r_place(fb, v->place, v->place_n, v->kept, NVC_G_CARD_PLACE_Y, NVC_G_CARD_ARROW_L_X,
                NVC_G_CARD_ARROW_R_X);

    if (v->theme < NVC_THEME_COUNT) {
        const char *const *name = nvc_rl_theme_card[v->theme];

        if (name[1] == NULL) {
            nvc_r_text_c(fb, name[0], NVC_G_CX, NVC_G_CARD_NAME_Y, false);
        } else {
            nvc_r_text_c(fb, name[0], NVC_G_CX, NVC_G_CARD_NAME_Y1, false);
            nvc_r_text_c(fb, name[1], NVC_G_CX, NVC_G_CARD_NAME_Y2, false);
        }
    }

    nvc_rl_kitten_below(fb, &nvc_spr_eye_left);
}

/* ---------------------------------------------------------------- ABOUT */

/*
 * A battery level on the About card, ending at column NVC_G_ABOUT_NUM_XR: "64%". A full battery is
 * written "100": with the sign it would run into the word RIGHT.
 */
static void nvc_rl_battery(uint8_t *fb, uint8_t percent, int y) {
    char text[12]; /* nvc_r_num() wants 11 bytes; here it writes at most "100" and the sign follows */
    char *at;

    if (percent > 100) {
        percent = 100;
    }
    at = text + nvc_r_num(text, percent);
    if (percent < 100) {
        nvc_rl_append(at, "%");
    }
    nvc_r_text_r(fb, text, NVC_G_ABOUT_NUM_XR, y, false);
}

/*
 * The About card, a still card: drawAbout() of the preview. Its last line is the version of the menu
 * (the preview says PREVIEW there).
 */
void nvc_r_scene_about(uint8_t *fb, const struct nvc_right_view *v) {
    nvc_rl_body_dark(fb);

    nvc_rl_board(fb, NVC_G_ABOUT_BOARD_TOP, NVC_G_ABOUT_BOARD_H, false);
    nvc_r_text_c(fb, NVC_W_ABOUT_TITLE, NVC_G_CX, NVC_G_ABOUT_TITLE_Y, false);
    nvc_r_fill(fb, NVC_G_ABOUT_LINE_X, NVC_G_ABOUT_LINE1_Y, NVC_G_ABOUT_LINE_W, 1, true);

    nvc_r_text(fb, NVC_W_ABOUT_LEFT, NVC_G_ABOUT_TEXT_X, NVC_G_ABOUT_LEFT_Y, false);
    nvc_rl_battery(fb, v->battery_left, NVC_G_ABOUT_LEFT_Y);
    nvc_r_text(fb, NVC_W_ABOUT_RIGHT, NVC_G_ABOUT_TEXT_X, NVC_G_ABOUT_RIGHT_Y, false);
    nvc_rl_battery(fb, v->battery_right, NVC_G_ABOUT_RIGHT_Y);

    nvc_r_fill(fb, NVC_G_ABOUT_LINE_X, NVC_G_ABOUT_LINE2_Y, NVC_G_ABOUT_LINE_W, 1, true);
    nvc_r_text_c(fb, NVC_W_ABOUT_VERSION, NVC_G_CX, NVC_G_ABOUT_VERSION_Y, false);

    nvc_rl_kitten_below(fb, &nvc_spr_eye_up);
}
