/*
 * SPDX-License-Identifier: MIT
 *
 * nvc_menu_def.h - THE DEFINITION OF THE MENU: its lists, its words, its times and its limits.
 *
 * One file for both halves, for the tests and for the simulator page of the menu, which gets these
 * values as a small JSON file that the C compiler makes from this header. Nothing else may hold a
 * copy of a word, a list or a time of the menu. Plain C11, no ZMK, no Zephyr, no LVGL.
 *
 * "The preview" in the comments of the menu's files is the simulator page on which the menu was
 * designed; names like kMenu() or tView() are functions of its JavaScript. This file was read from its
 * TREE, TCHOICES, TLABEL, TIMING, TYPING, timerHeader(), setArrow(), leftArrow(), timerItems().
 * The home list has five entries (the fourth is FONT, since version 2; inside the code it is called
 * LETTERS); COMPUTER (MAC / WIN) is not built yet.
 */

#ifndef NVC_MENU_DEF_H
#define NVC_MENU_DEF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Version of this table and of the message between the halves, 1 to 15. Both halves must carry the
 * same number; the right half ignores a message with another number. Raise it whenever a list, a
 * word, a screen number or the message layout changes. It is also the number on the About card. */
#define NVC_MENU_VERSION 2

/* ---------------------------------------------------------------- keys */

/* Parameter of the key action &nvc_menu in corne.keymap (the same seven #define lines stand there). */
#define NVC_K_UP 0
#define NVC_K_DOWN 1
#define NVC_K_LEFT 2
#define NVC_K_RIGHT 3
#define NVC_K_ENTER 4
#define NVC_K_ESC 5 /* position 12: Esc of the menu; with the System layer on: break the timer off */
#define NVC_K_TAB 6 /* position 0: with the System layer on: open or close the menu; else nothing */
#define NVC_K_COUNT 7

/* What the menu core is told. The glue (nvc_left.c) makes these from NVC_K_* and the System layer. */
enum nvc_input {
    NVC_IN_UP = 0,
    NVC_IN_DOWN = 1,
    NVC_IN_LEFT = 2,
    NVC_IN_RIGHT = 3,
    NVC_IN_ENTER = 4,
    NVC_IN_ESC = 5,
    NVC_IN_SYS_TAB = 6, /* System + Tab: kMenu() of the preview */
    NVC_IN_SYS_ESC = 7, /* System + Esc: kBreak() of the preview */
    NVC_IN_OTHER = 8,   /* any other key while the menu is open: kOther() */
    NVC_IN_COUNT = 9
};

/* ---------------------------------------------------------------- times, in milliseconds (TIMING) */

#define NVC_IDLE_MS 30000        /* the menu closes this long after the last menu key */
#define NVC_AFTER_START_MS 2000  /* ... and this long after a start or a "go on" (or the last menu key since) */
#define NVC_MARK_MS 500          /* a kept picture: its mark shows this long, then one list back */
#define NVC_BROKE_MS 1000        /* a timer broken off: the candle goes out for this long */
#define NVC_SLIDE_MS 110         /* right-screen carousel: each of the two pictures on the way */
#define NVC_SLIDE_STEPS 2
#define NVC_SLIDE_OFF_1 23       /* columns the old picture has moved out in the first picture on the way */
#define NVC_SLIDE_OFF_2 45       /* ... in the second */
#define NVC_FLASH_MS 250         /* time up: light-for-dark, this long each way */
#define NVC_FLASHES 3
#define NVC_FLASH_END_MS (2 * NVC_FLASH_MS * NVC_FLASHES) /* 1500 */
#define NVC_BLINK_MS 1000        /* time up: what blinks changes this often */
#define NVC_COLON_MS 10000       /* time up: the colon of 0:00 blinks this long */
#define NVC_DONE_LIMIT_MS 600000 /* time up ends by itself after this long */
#define NVC_CANDLE_ROWS 60       /* rows of wax of a whole candle */
#define NVC_RING_S 300           /* one dark ring on the candle for every 300 s of the whole length */
#define NVC_DIAL_STEPS 12        /* steps of the white dial on the left screen */

/* time up: the left cat types by itself (TYPING.fast) */
#define NVC_TYPE_FIRST_MS 250 /* its first key this long after the time is up */
#define NVC_TYPE_EVERY_MS 250
#define NVC_TYPE_COUNT 40     /* NVC_SELF_TYPE_MS / NVC_TYPE_EVERY_MS */
#define NVC_TYPE_REST_MS 1500 /* it rests this long after its last own key, unless the owner typed */
#define NVC_SELF_TYPE_MS 10000

/* ---------------------------------------------------------------- the timer */

#define NVC_SET_DEFAULT_MIN 10   /* after a start of the left half */
#define NVC_SET_STEP_MIN 5
#define NVC_SET_LOW_MIN 5
#define NVC_SET_HIGH_MIN 60
#define NVC_ADD_MS 300000        /* +5 MIN and -5 MIN on a timer that is on */
#define NVC_LEFT_HIGH_MS 3600000 /* never more than this left */
#define NVC_LEFT_LOW_MS 60000    /* -5 MIN never goes below this (and does nothing at or below it) */
#define NVC_GREY_PLUS_S 3540     /* +5 MIN is grey while more than this many whole seconds are left */
#define NVC_GREY_MINUS_S 60      /* -5 MIN is grey while this many whole seconds or fewer are left */
#define NVC_TOTAL_HIGH_S 262143  /* the largest whole length the message can carry (18 bits) */

enum nvc_tstate {
    NVC_T_OFF = 0,     /* no timer ('set' in the preview): the minutes chosen last are kept */
    NVC_T_RUNNING = 1,
    NVC_T_PAUSED = 2,
    NVC_T_DONE = 3,    /* time up */
    NVC_T_OUT = 4      /* only in the message and on the right half: broken off a moment ago */
};

/* ---------------------------------------------------------------- sending to the right half */

#define NVC_RESEND_ACTIVE_MS 10000 /* whole state again this often while a menu is open or a timer is on */
#define NVC_RESEND_IDLE_MS 60000   /* ... and this often otherwise */
#define NVC_RESEND_LINK_1_MS 2000  /* ... and twice after the right half has connected */
#define NVC_RESEND_LINK_2_MS 6000

/* ---------------------------------------------------------------- the right half's own counting */

/* The right half counts a timer by itself and hears of every change by radio, a moment late. These
 * margins keep its own count and the left half's messages from fighting. */
#define NVC_R_RETIME_MS 500     /* running: a new end later than the known one by up to this is radio delay, not a change */
#define NVC_R_LATE_RUN_MS 2000  /* time up reached by own count: a "running" message with less than this left is an old one */
#define NVC_R_SAME_DONE_MS 2000 /* time up: a message whose moment differs by no more than this keeps the own moment */
#define NVC_R_DONE_GUARD_MS 2000 /* time up ends by own count this long after the limit while the link is up (the left half's "off" comes first) */
#define NVC_R_OUT_GUARD_MS 500  /* the same for the second of the candle going out */

/* ---------------------------------------------------------------- screens, lists, lines */

/* What the right half draws below (or in) its top strip. Travels in the message. */
enum nvc_screen {
    NVC_SCR_NONE = 0,      /* menu closed: the picture, or the candle scene while a timer is on */
    NVC_SCR_LIST = 1,      /* boards; which list and which board: see nvc_msg.h */
    NVC_SCR_CAR_RIGHT = 2, /* carousel of the right screen: the picture itself, its place in the strip */
    NVC_SCR_CAR_LEFT = 3,  /* carousel of the left screen: a card */
    NVC_SCR_TIMER = 4,     /* the Timer screen: SET while no timer is on, else the candle scene */
    NVC_SCR_CLOCK = 5,
    NVC_SCR_ABOUT = 6,
    NVC_SCR_CAR_LETTERS = 7, /* chooser of the lettering theme of the left screen: a card (version 2) */
    NVC_SCR_COUNT = 8      /* 8 is kept free for a later "choice" screen (COMPUTER) */
};

enum nvc_list {
    NVC_LIST_HOME = 0,
    NVC_LIST_PICTURES = 1,
    NVC_LIST_TIMER_RUN = 2,    /* under the header line "12 MIN LEFT" */
    NVC_LIST_TIMER_PAUSED = 3, /* under the header line "PAUSED 12M" */
    NVC_LIST_COUNT = 4
};

/*
 * Every line of every list: ROW(name, list, first line of words, second line or NULL).
 * The order inside a list is the order on the screen. To add an entry to a list, add one line here
 * (and say in nvc_menu_core.c where Enter on it leads); at most 15 lines per list.
 * Later, for COMPUTER: one line ROW(COMPUTER, HOME, "COMPUTER", NULL) after TIMER, a list with MAC and
 * WIN, and screen number 8.
 *
 * Careful: HOME, LEFT, RIGHT, PAUSE, PLUS, MINUS and others are also key codes of ZMK (macros of
 * dt-bindings/zmk/keys.h, which status.c and nvc_left.c get through ZMK's headers). That is harmless
 * as long as a user of NVC_ITEMS only pastes the first two fields with ## or turns them into a string
 * with #, as the two users below do: such fields are never expanded. Never write them out plainly.
 */
#define NVC_ITEMS(ROW)                                \
    ROW(PICTURES, HOME, "PICTURES", NULL)             \
    ROW(TIMER, HOME, "TIMER", NULL)                   \
    ROW(CLOCK, HOME, "CLOCK", NULL)                   \
    ROW(LETTERS, HOME, "FONT", NULL)                  \
    ROW(ABOUT, HOME, "ABOUT", NULL)                   \
    ROW(LEFT, PICTURES, "LEFT", "SCREEN")             \
    ROW(RIGHT, PICTURES, "RIGHT", "SCREEN")           \
    ROW(PAUSE, TIMER_RUN, "PAUSE", NULL)              \
    ROW(PLUS, TIMER_RUN, "+5 MIN", NULL)              \
    ROW(MINUS, TIMER_RUN, "-5 MIN", NULL)             \
    ROW(CANCEL, TIMER_RUN, "CANCEL", NULL)            \
    ROW(GOON, TIMER_PAUSED, "GO ON", NULL)            \
    ROW(CANCEL_PAUSED, TIMER_PAUSED, "CANCEL", NULL)

#define NVC_ITEM_ENUM_(name, list, l1, l2) NVC_ITEM_##name,
enum nvc_item { NVC_ITEMS(NVC_ITEM_ENUM_) NVC_ITEM_COUNT };
#undef NVC_ITEM_ENUM_

struct nvc_item_def {
    uint8_t list;      /* enum nvc_list */
    const char *line1; /* at most 8 letters of the menu's letter set */
    const char *line2; /* NULL: a board of one line (20 rows); else a board of two lines (30 rows) */
};

#define NVC_ITEM_DEF_(name, list, l1, l2) {NVC_LIST_##list, l1, l2},
static inline const struct nvc_item_def *nvc_item_def(enum nvc_item item) {
    static const struct nvc_item_def defs[NVC_ITEM_COUNT] = {NVC_ITEMS(NVC_ITEM_DEF_)};
    return &defs[item];
}
#undef NVC_ITEM_DEF_

/* Number of lines of a list. */
static inline uint8_t nvc_list_len(enum nvc_list list) {
    uint8_t n = 0;
    for (int i = 0; i < NVC_ITEM_COUNT; i++) {
        if (nvc_item_def((enum nvc_item)i)->list == (uint8_t)list) {
            n++;
        }
    }
    return n;
}

/* The item on line "line" (0 = the first) of a list; NVC_ITEM_COUNT when there is no such line. */
static inline enum nvc_item nvc_list_item(enum nvc_list list, uint8_t line) {
    for (int i = 0; i < NVC_ITEM_COUNT; i++) {
        if (nvc_item_def((enum nvc_item)i)->list == (uint8_t)list) {
            if (line == 0) {
                return (enum nvc_item)i;
            }
            line--;
        }
    }
    return NVC_ITEM_COUNT;
}

/* The line of an item inside its list. */
static inline uint8_t nvc_item_line(enum nvc_item item) {
    uint8_t line = 0;
    for (int i = 0; i < (int)item; i++) {
        if (nvc_item_def((enum nvc_item)i)->list == nvc_item_def(item)->list) {
            line++;
        }
    }
    return line;
}

#define NVC_LIST_ROWS 5        /* boards of one line that fit under the strip */
#define NVC_LIST_ROWS_HEADER 4 /* ... under a header line */
#define NVC_LIST_MAX_LINES 15

/* What the layer box of the left screen says while the theme chooser (FONT) is open (version 2).
 * 0: the name of the Menu layer, as on every other screen of the menu (the open menu wins).
 * 1: the name of layer 0, the word at rest, so that a theme is judged by it.
 * The simulator page reads this line through def.json. The firmware is built for the value that
 * stands here when it is built; with 0 no C code reads it. */
#define NVC_LETTERS_BOX_REST 0

/* ---------------------------------------------------------------- the other words */

/* Right screen, drawn in the menu's own letters (capitals, digits and  ! % + - . / : ?). */
#define NVC_W_SET "SET"                /* above the kitten while the time is set */
#define NVC_W_MIN "MIN"                /* unit in the box of the timer */
#define NVC_W_H "H"                    /* unit in the box of the clock */
#define NVC_W_CLOCK "CLOCK"            /* title of the Clock screen */
#define NVC_W_TIME "TIME"              /* speech bubble at time up, first line */
#define NVC_W_UP "UP!"                 /* ... second line */
#define NVC_W_HEAD_MIN_LEFT " MIN LEFT" /* header of a running timer: "12 MIN LEFT" */
#define NVC_W_HEAD_S_LEFT " S LEFT"     /* ... in the last minute: "45 S LEFT" */
#define NVC_W_HEAD_PAUSED "PAUSED "     /* header of a paused timer: "PAUSED 12M", "PAUSED 45S" */
#define NVC_W_HEAD_M "M"
#define NVC_W_HEAD_S "S"
#define NVC_W_CARD_LEFT_1 "LEFT"       /* title of the card of the left-screen carousel */
#define NVC_W_CARD_LEFT_2 "SCREEN"
#define NVC_W_CARD_LETTERS "FONT"  /* title of the card of the theme chooser (one line) */
#define NVC_W_ABOUT_TITLE "CORNE"
#define NVC_W_ABOUT_LEFT "LEFT"
#define NVC_W_ABOUT_RIGHT "RIGHT"
#define NVC_W_ABOUT_VERSION "MENU V2"  /* "MENU V" and NVC_MENU_VERSION; in the preview: PREVIEW */

/* Left screen, written in the letters of the lettering theme (nvc_letters.h), which turns them into
 * capitals as it does with every layer name. "Menu" is not here: it is the label of the Menu layer in
 * corne.keymap. */
#define NVC_W_PAUSED "Paused"
#define NVC_W_TIME_UP "Time up"

/* The names of the System layer and of the Menu layer are not here: the screen code looks the two
 * layers up by the Kconfig strings CONFIG_NICE_VIEW_CAT_SYSTEM_LAYER_NAME and ..._MENU_LAYER_NAME. */

/* ---------------------------------------------------------------- whole-number arithmetic */

/* The three divisions of the preview (idiv, cdiv, rdiv): a / b rounded down, up, to the nearest;
 * a >= 0, b > 0. Both halves and the page must use exactly these. */
static inline uint32_t nvc_idiv(uint32_t a, uint32_t b) { return a / b; }
static inline uint32_t nvc_cdiv(uint32_t a, uint32_t b) { return (a + b - 1u) / b; }
static inline uint32_t nvc_rdiv(uint32_t a, uint32_t b) { return (2u * a + b) / (2u * b); }

/* Whole seconds of a time left in milliseconds, rounded up, at least 1. */
static inline uint32_t nvc_sec_of_ms(int64_t left_ms) {
    if (left_ms <= 1000) {
        return 1u;
    }
    return (uint32_t)((left_ms + 999) / 1000);
}

#endif /* NVC_MENU_DEF_H */
