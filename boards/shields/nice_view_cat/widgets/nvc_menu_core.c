/*
 * SPDX-License-Identifier: MIT
 *
 * nvc_menu_core.c - the menu core of the left half: the rules "state x input -> new state,
 * outputs".
 *
 * Plain C: no ZMK, no Zephyr, no LVGL, no clock of its own (nvc_core.h has the names and says how a
 * call works). The rules were read from the preview's menu and timer functions: menuOpen,
 * menuClose, goIn, goBack, carStep, carKeep, carRestore, ackEnd, timerMode, timerKey, timerDo,
 * setArrow, leftArrow, tStart, tBreak, tToSet, tDone, menuKey, kMenu, kBreak, kArrow, kEnter, kEsc,
 * tStep.
 *
 * The menu is a stack of at most three screens (struct nvc_frame); the top one is shown. The words
 * used in the comments below:
 *
 *   HOME, PICTURES   the two lists
 *   CAR_L, CAR_R     the carousel of the left screen (looks), of the right screen (pictures)
 *   CAR_T            the chooser of the lettering theme of the left screen (the entry FONT of HOME)
 *   SET              the Timer screen while no timer is on: the minutes are chosen
 *   CANDLE           the Timer screen in the two seconds after a start or a "go on": the candle
 *   CHOICES          the Timer screen while a timer is on: its boards (PAUSE ... or GO ON ...)
 *   MARK             a picture or a theme was kept (CAR_L, CAR_R, CAR_T): its mark shows for half a
 *                    second, keys wait
 *   BROKE            a timer was broken off less than a second ago (the candle goes out)
 *
 * Every call does three things, in this order:
 *   1. the time limits that have passed are carried out, the earliest first (nvc_mc_time_limits);
 *   2. the input of the call;
 *   3. the outputs, each at most once: Menu layer, left view, message (nvc_mc_outputs).
 *
 * Nothing here waits, and nothing is remembered outside struct nvc_core. All names of this file
 * that are not in nvc_core.h start with nvc_mc_.
 */

#include <string.h>

#include "nvc_core.h"

#define NVC_MC_HOURS 24

/* The Timer screen shows one of three things (timerMode() of the preview). */
enum nvc_mc_mode { NVC_MC_SET = 0, NVC_MC_CANDLE = 1, NVC_MC_CHOICES = 2 };

/* One time limit: its row in the list of nvc_mc_next_limit() and its moment. Row 0: none. */
struct nvc_mc_limit {
    int row;
    int64_t at;
};

/* ---------------------------------------------------------------- small helpers */

static struct nvc_frame *nvc_mc_top(struct nvc_core *c) {
    return c->depth > 0 ? &c->stack[c->depth - 1] : NULL;
}

static bool nvc_mc_timer_on(const struct nvc_core *c) {
    return c->tstate == NVC_T_RUNNING || c->tstate == NVC_T_PAUSED;
}

/* Milliseconds left of a timer that is on, 1 to NVC_LEFT_HIGH_MS. */
static int64_t nvc_mc_left(const struct nvc_core *c, int64_t now) {
    int64_t left = c->tstate == NVC_T_RUNNING ? c->end_ms - now : (int64_t)c->left_ms;

    if (left < 1) {
        left = 1;
    }
    if (left > NVC_LEFT_HIGH_MS) {
        left = NVC_LEFT_HIGH_MS;
    }
    return left;
}

static enum nvc_mc_mode nvc_mc_timer_mode(const struct nvc_core *c, const struct nvc_frame *f) {
    if (!nvc_mc_timer_on(c)) {
        return NVC_MC_SET;
    }
    return f->candle ? NVC_MC_CANDLE : NVC_MC_CHOICES;
}

/* The list of boards that CHOICES shows. */
static enum nvc_list nvc_mc_choices(const struct nvc_core *c) {
    return c->tstate == NVC_T_RUNNING ? NVC_LIST_TIMER_RUN : NVC_LIST_TIMER_PAUSED;
}

/* A number of looks, pictures or themes as the message can carry it: 1 to 16. */
static uint8_t nvc_mc_count(uint8_t n) {
    if (n < 1u) {
        return 1u;
    }
    return n > NVC_MSG_KEEP_OFF_MAX + 1u ? (uint8_t)(NVC_MSG_KEEP_OFF_MAX + 1u) : n;
}

/* One step round a ring of n places: forward (+1) or back (-1). */
static uint8_t nvc_mc_round(uint8_t at, uint8_t n, int dir) {
    if (n < 1u) {
        return 0u;
    }
    return (uint8_t)(((unsigned)at + (dir > 0 ? 1u : (unsigned)n - 1u)) % n);
}

/* A moment plus a time; "no such moment" stays "no such moment". */
static int64_t nvc_mc_after(int64_t moment, int64_t ms) {
    return moment == NVC_NEVER ? NVC_NEVER : moment + ms;
}

/* ---------------------------------------------------------------- hooks (each may be missing) */

static void nvc_mc_look_show(struct nvc_core *c, uint8_t look) {
    if (c->hooks != NULL && c->hooks->look_show != NULL) {
        c->hooks->look_show(c->user, look);
    }
}

static void nvc_mc_look_keep(struct nvc_core *c, uint8_t look) {
    if (c->hooks != NULL && c->hooks->look_keep != NULL) {
        c->hooks->look_keep(c->user, look);
    }
}

static uint8_t nvc_mc_look_stored(struct nvc_core *c) {
    if (c->hooks != NULL && c->hooks->look_stored != NULL) {
        return (uint8_t)(c->hooks->look_stored(c->user) % c->cfg.looks);
    }
    return 0u;
}

static void nvc_mc_theme_show(struct nvc_core *c, uint8_t theme) {
    if (c->hooks != NULL && c->hooks->theme_show != NULL) {
        c->hooks->theme_show(c->user, theme);
    }
}

static void nvc_mc_theme_keep(struct nvc_core *c, uint8_t theme) {
    if (c->hooks != NULL && c->hooks->theme_keep != NULL) {
        c->hooks->theme_keep(c->user, theme);
    }
}

static uint8_t nvc_mc_theme_stored(struct nvc_core *c) {
    if (c->hooks != NULL && c->hooks->theme_stored != NULL) {
        return (uint8_t)(c->hooks->theme_stored(c->user) % c->cfg.themes);
    }
    return 0u;
}

static void nvc_mc_clock_step(struct nvc_core *c, int hours) {
    if (c->hooks != NULL && c->hooks->clock_step != NULL) {
        c->hooks->clock_step(c->user, hours);
    }
}

/* ---------------------------------------------------------------- the stack of screens */

static void nvc_mc_frame_clear(struct nvc_frame *f) {
    f->screen = NVC_SCR_NONE;
    f->list = 0;
    f->sel = 0;
    f->before = 0;
    f->candle = false;
}

/* A new screen on top; every field but the screen starts as 0. */
static struct nvc_frame *nvc_mc_push(struct nvc_core *c, uint8_t screen) {
    struct nvc_frame *f;

    if (c->depth >= NVC_STACK_MAX) {
        return NULL; /* never: the deepest way is HOME, PICTURES, a carousel (HOME, CAR_T is two) */
    }
    f = &c->stack[c->depth++];
    nvc_mc_frame_clear(f);
    f->screen = screen;
    return f;
}

/* The top screen goes; a frame that is not on the stack is all 0. */
static void nvc_mc_pop(struct nvc_core *c) {
    if (c->depth > 0) {
        c->depth--;
        nvc_mc_frame_clear(&c->stack[c->depth]);
    }
}

/* Leaving a carousel without Enter: the look or the theme from before is shown again, the right
 * screen goes back to its stored picture (carRestore() of the preview). After Enter "before" is the
 * kept look or theme. */
static void nvc_mc_restore(struct nvc_core *c) {
    struct nvc_frame *f = nvc_mc_top(c);

    if (f == NULL) {
        return;
    }
    if (f->screen == NVC_SCR_CAR_LEFT) {
        c->look_shown = f->before;
        nvc_mc_look_show(c, f->before);
    } else if (f->screen == NVC_SCR_CAR_RIGHT) {
        c->right_off = 0;
    } else if (f->screen == NVC_SCR_CAR_LETTERS) {
        c->theme_shown = f->before;
        nvc_mc_theme_show(c, f->before);
    }
}

/* The menu closes, from any screen (menuClose()). */
static void nvc_mc_close(struct nvc_core *c) {
    nvc_mc_restore(c);
    while (c->depth > 0) {
        nvc_mc_pop(c);
    }
    c->auto_close_ms = NVC_NEVER;
    c->ack_until_ms = NVC_NEVER;
}

/* The menu opens on the first board of HOME. With a timer on it goes straight to the timer's
 * CHOICES, first board, and HOME below has its ears on TIMER (menuOpen()). No two seconds here. */
static void nvc_mc_open(struct nvc_core *c, int64_t now) {
    struct nvc_frame *home;

    while (c->depth > 0) {
        nvc_mc_pop(c);
    }
    home = nvc_mc_push(c, NVC_SCR_LIST);
    if (home == NULL) {
        return;
    }
    home->list = NVC_LIST_HOME;
    c->last_key_ms = now;
    c->auto_close_ms = NVC_NEVER;
    c->ack_until_ms = NVC_NEVER;
    if (nvc_mc_timer_on(c)) {
        home->sel = nvc_item_line(NVC_ITEM_TIMER);
        (void)nvc_mc_push(c, NVC_SCR_TIMER);
    }
}

/* One screen back; on the first list the menu closes (goBack()). */
static void nvc_mc_back(struct nvc_core *c) {
    if (c->depth <= 1) {
        nvc_mc_close(c);
        return;
    }
    nvc_mc_restore(c);
    nvc_mc_pop(c);
}

/* Enter or Right on a board of HOME or PICTURES: the screen of that entry (goIn(), screenFor()).
 * A new entry of nvc_menu_def.h gets its line here. */
static void nvc_mc_go_in(struct nvc_core *c, const struct nvc_frame *list) {
    struct nvc_frame *f;

    switch (nvc_list_item((enum nvc_list)list->list, list->sel)) {
    case NVC_ITEM_PICTURES:
        f = nvc_mc_push(c, NVC_SCR_LIST);
        if (f != NULL) {
            f->list = NVC_LIST_PICTURES;
        }
        break;
    case NVC_ITEM_TIMER:
        (void)nvc_mc_push(c, NVC_SCR_TIMER);
        break;
    case NVC_ITEM_CLOCK:
        (void)nvc_mc_push(c, NVC_SCR_CLOCK);
        break;
    case NVC_ITEM_LETTERS: /* FONT: the chooser starts on the stored theme, the one on the screen */
        f = nvc_mc_push(c, NVC_SCR_CAR_LETTERS);
        if (f != NULL) {
            f->before = nvc_mc_theme_stored(c);
            c->theme_shown = f->before;
        }
        break;
    case NVC_ITEM_ABOUT:
        (void)nvc_mc_push(c, NVC_SCR_ABOUT);
        break;
    case NVC_ITEM_LEFT: /* the carousel starts on the stored look, which is the one on the screen */
        f = nvc_mc_push(c, NVC_SCR_CAR_LEFT);
        if (f != NULL) {
            f->before = nvc_mc_look_stored(c);
            c->look_shown = f->before;
        }
        break;
    case NVC_ITEM_RIGHT: /* ... and this one on the right half's stored picture */
        if (nvc_mc_push(c, NVC_SCR_CAR_RIGHT) != NULL) {
            c->right_off = 0;
        }
        break;
    default: /* the boards of a timer are not entered: nvc_mc_board() */
        break;
    }
}

/* ---------------------------------------------------------------- the timer */

/* No timer. The minutes chosen last stay (tToSet()). */
static void nvc_mc_to_off(struct nvc_core *c) {
    c->tstate = NVC_T_OFF;
    c->end_ms = 0;
    c->left_ms = 0;
    c->total_s = 0;
    c->done_at_ms = 0;
}

/* A timer that is on is broken off: BROKE for a second, with the two numbers the candle needs to
 * go out as it stood (tBreak()). */
static void nvc_mc_break(struct nvc_core *c, int64_t now) {
    c->broke_at_ms = now;
    c->broke_sec = nvc_core_sec_left(c, now);
    c->broke_total_s = c->total_s;
    nvc_mc_to_off(c);
}

/* A timer of the minutes chosen starts now; a BROKE from a moment ago is over (tStart()). */
static void nvc_mc_start(struct nvc_core *c, int64_t now) {
    c->tstate = NVC_T_RUNNING;
    c->total_s = (uint32_t)c->set_min * 60u;
    c->end_ms = now + (int64_t)c->set_min * 60000;
    c->left_ms = 0;
    c->done_at_ms = 0;
    c->broke_at_ms = NVC_NEVER;
}

/* +5 MIN (dir > 0) or -5 MIN on a running timer: never more than 60 minutes left, never below one
 * minute. The whole length changes by as many whole seconds as the time left (leftArrow()). */
static void nvc_mc_add(struct nvc_core *c, int dir, int64_t now) {
    int64_t before = nvc_mc_left(c, now);
    int64_t sec_before = (int64_t)nvc_sec_of_ms(before);
    int64_t after;
    int64_t total;

    if (dir > 0) {
        after = before + NVC_ADD_MS;
        if (after > NVC_LEFT_HIGH_MS) {
            after = NVC_LEFT_HIGH_MS;
        }
    } else {
        int64_t low = before < NVC_LEFT_LOW_MS ? before : NVC_LEFT_LOW_MS;

        after = before - NVC_ADD_MS;
        if (after < low) {
            after = low;
        }
    }
    total = (int64_t)c->total_s + (int64_t)nvc_sec_of_ms(after) - sec_before;
    if (total < (int64_t)nvc_sec_of_ms(after)) { /* never: it is at least what is left */
        total = (int64_t)nvc_sec_of_ms(after);
    }
    if (total > NVC_TOTAL_HIGH_S) {
        total = NVC_TOTAL_HIGH_S;
    }
    c->total_s = (uint32_t)total;
    c->end_ms = now + after;
}

/* Enter or Right on a board of CHOICES (timerDo()). A grey board does nothing. PAUSE and CANCEL
 * act at once and go back to HOME: no mark, no waiting. */
static void nvc_mc_board(struct nvc_core *c, struct nvc_frame *f, int64_t now) {
    uint32_t sec = nvc_core_sec_left(c, now);

    switch (nvc_list_item(nvc_mc_choices(c), f->sel)) {
    case NVC_ITEM_PAUSE:
        c->left_ms = (uint32_t)nvc_mc_left(c, now);
        c->tstate = NVC_T_PAUSED;
        c->end_ms = 0;
        nvc_mc_back(c);
        break;
    case NVC_ITEM_PLUS: /* grey while more than 59 minutes are left */
        if (sec <= NVC_GREY_PLUS_S) {
            nvc_mc_add(c, +1, now);
        }
        break;
    case NVC_ITEM_MINUS: /* grey in the last minute */
        if (sec > NVC_GREY_MINUS_S) {
            nvc_mc_add(c, -1, now);
        }
        break;
    case NVC_ITEM_CANCEL:
    case NVC_ITEM_CANCEL_PAUSED:
        nvc_mc_break(c, now);
        nvc_mc_back(c);
        break;
    case NVC_ITEM_GOON: /* the candle scene again, and its two seconds */
        c->tstate = NVC_T_RUNNING;
        c->end_ms = now + (int64_t)c->left_ms;
        c->left_ms = 0;
        f->candle = true;
        c->auto_close_ms = now + NVC_AFTER_START_MS;
        break;
    default:
        break;
    }
}

/* ---------------------------------------------------------------- the six menu keys, per screen */

/* HOME and PICTURES. Left on the first list does nothing: only Esc closes the menu. */
static void nvc_mc_key_list(struct nvc_core *c, struct nvc_frame *f, enum nvc_input in) {
    uint8_t n = nvc_list_len((enum nvc_list)f->list);

    switch (in) {
    case NVC_IN_UP:
        f->sel = nvc_mc_round(f->sel, n, -1);
        break;
    case NVC_IN_DOWN:
        f->sel = nvc_mc_round(f->sel, n, +1);
        break;
    case NVC_IN_LEFT:
        if (c->depth > 1) {
            nvc_mc_back(c);
        }
        break;
    case NVC_IN_RIGHT:
    case NVC_IN_ENTER:
        nvc_mc_go_in(c, f);
        break;
    case NVC_IN_ESC:
        nvc_mc_back(c);
        break;
    default:
        break;
    }
}

/* CAR_L. Left and Right show the next look without storing it. Enter stores the look that is shown
 * and starts MARK; from then on nothing can give it up ("before" is the kept look). */
static void nvc_mc_key_car_left(struct nvc_core *c, struct nvc_frame *f, enum nvc_input in,
                                int64_t now) {
    switch (in) {
    case NVC_IN_LEFT:
    case NVC_IN_RIGHT:
        c->look_shown = nvc_mc_round(c->look_shown, c->cfg.looks, in == NVC_IN_RIGHT ? +1 : -1);
        nvc_mc_look_show(c, c->look_shown);
        break;
    case NVC_IN_ENTER:
        nvc_mc_look_keep(c, c->look_shown);
        f->before = c->look_shown;
        c->ack_until_ms = now + NVC_MARK_MS;
        break;
    case NVC_IN_ESC:
        nvc_mc_back(c);
        break;
    default: /* Up, Down: nothing */
        break;
    }
}

/* CAR_T, the chooser of the lettering theme: as CAR_L. Left and Right show the next theme on the
 * left screen without storing it. Enter stores the theme that is shown and starts MARK; from then
 * on nothing can give it up ("before" is the kept theme). */
static void nvc_mc_key_car_letters(struct nvc_core *c, struct nvc_frame *f, enum nvc_input in,
                                   int64_t now) {
    switch (in) {
    case NVC_IN_LEFT:
    case NVC_IN_RIGHT:
        c->theme_shown = nvc_mc_round(c->theme_shown, c->cfg.themes, in == NVC_IN_RIGHT ? +1 : -1);
        nvc_mc_theme_show(c, c->theme_shown);
        break;
    case NVC_IN_ENTER:
        nvc_mc_theme_keep(c, c->theme_shown);
        f->before = c->theme_shown;
        c->ack_until_ms = now + NVC_MARK_MS;
        break;
    case NVC_IN_ESC:
        nvc_mc_back(c);
        break;
    default: /* Up, Down: nothing */
        break;
    }
}

/* CAR_R. The right half is told how many steps ahead of its stored picture the carousel is. Enter:
 * the right half stores that picture when it sees a new keep_epoch (it rides on every message from
 * now on), and the steps start from the new stored picture, so right_off is 0 again. Then MARK. */
static void nvc_mc_key_car_right(struct nvc_core *c, enum nvc_input in, int64_t now) {
    switch (in) {
    case NVC_IN_LEFT:
    case NVC_IN_RIGHT:
        c->right_off = nvc_mc_round(c->right_off, c->cfg.pictures, in == NVC_IN_RIGHT ? +1 : -1);
        break;
    case NVC_IN_ENTER:
        c->keep_epoch = (uint8_t)(c->keep_epoch % 3u + 1u);
        c->keep_off = c->right_off;
        c->right_off = 0;
        c->ack_until_ms = now + NVC_MARK_MS;
        break;
    case NVC_IN_ESC:
        nvc_mc_back(c);
        break;
    default: /* Up, Down: nothing */
        break;
    }
}

/* SET. Up and Right: five minutes more; Down and Left: five less (Left does not leave); 5 to 60.
 * Enter starts the timer: CANDLE, and the menu closes two seconds later. */
static void nvc_mc_key_set(struct nvc_core *c, struct nvc_frame *f, enum nvc_input in,
                           int64_t now) {
    int minutes = c->set_min;

    switch (in) {
    case NVC_IN_UP:
    case NVC_IN_RIGHT:
        minutes += NVC_SET_STEP_MIN;
        c->set_min = (uint8_t)(minutes > NVC_SET_HIGH_MIN ? NVC_SET_HIGH_MIN : minutes);
        break;
    case NVC_IN_DOWN:
    case NVC_IN_LEFT:
        minutes -= NVC_SET_STEP_MIN;
        c->set_min = (uint8_t)(minutes < NVC_SET_LOW_MIN ? NVC_SET_LOW_MIN : minutes);
        break;
    case NVC_IN_ENTER:
        nvc_mc_start(c, now);
        f->candle = true;
        c->auto_close_ms = now + NVC_AFTER_START_MS;
        break;
    case NVC_IN_ESC:
        nvc_mc_back(c);
        break;
    default:
        break;
    }
}

/* CHOICES. Up and Down move the ears round the boards; Left and Esc go back, the timer stays as it
 * is; Enter and Right do what the board says. */
static void nvc_mc_key_choices(struct nvc_core *c, struct nvc_frame *f, enum nvc_input in,
                               int64_t now) {
    uint8_t n = nvc_list_len(nvc_mc_choices(c));

    switch (in) {
    case NVC_IN_UP:
        f->sel = nvc_mc_round(f->sel, n, -1);
        break;
    case NVC_IN_DOWN:
        f->sel = nvc_mc_round(f->sel, n, +1);
        break;
    case NVC_IN_LEFT:
    case NVC_IN_ESC:
        nvc_mc_back(c);
        break;
    case NVC_IN_RIGHT:
    case NVC_IN_ENTER:
        nvc_mc_board(c, f, now);
        break;
    default:
        break;
    }
}

/* The Timer screen (timerKey()). In CANDLE every menu key only brings up CHOICES, ears on the
 * first board; the two seconds start again with that key (nvc_mc_menu_key). */
static void nvc_mc_key_timer(struct nvc_core *c, struct nvc_frame *f, enum nvc_input in,
                             int64_t now) {
    switch (nvc_mc_timer_mode(c, f)) {
    case NVC_MC_SET:
        nvc_mc_key_set(c, f, in, now);
        break;
    case NVC_MC_CANDLE:
        f->candle = false;
        f->sel = 0;
        break;
    default:
        nvc_mc_key_choices(c, f, in, now);
        break;
    }
}

/* CLOCK. Up and Down move the keyboard's clock by an hour, as the two clock keys do; the core
 * counts along, so that the right half is told the new hour at once. */
static void nvc_mc_key_clock(struct nvc_core *c, enum nvc_input in) {
    switch (in) {
    case NVC_IN_UP:
        c->hour = (uint8_t)((c->hour + 1) % NVC_MC_HOURS);
        nvc_mc_clock_step(c, +1);
        break;
    case NVC_IN_DOWN:
        c->hour = (uint8_t)((c->hour + NVC_MC_HOURS - 1) % NVC_MC_HOURS);
        nvc_mc_clock_step(c, -1);
        break;
    case NVC_IN_LEFT:
    case NVC_IN_ENTER:
    case NVC_IN_ESC:
        nvc_mc_back(c);
        break;
    default: /* Right: nothing */
        break;
    }
}

/* ABOUT, a still card: Left, Enter and Esc go back. */
static void nvc_mc_key_card(struct nvc_core *c, enum nvc_input in) {
    if (in == NVC_IN_LEFT || in == NVC_IN_ENTER || in == NVC_IN_ESC) {
        nvc_mc_back(c);
    }
}

/* One of the six menu keys while the menu is open. First, always: the 30 seconds start again, and
 * so do the two seconds after a start if they are running (menuKey()). Then, unless MARK makes the
 * keys wait, the key goes to the screen that is shown. */
static void nvc_mc_menu_key(struct nvc_core *c, enum nvc_input in, int64_t now) {
    struct nvc_frame *f = nvc_mc_top(c);

    c->last_key_ms = now;
    if (c->auto_close_ms != NVC_NEVER) {
        c->auto_close_ms = now + NVC_AFTER_START_MS;
    }
    if (f == NULL || c->ack_until_ms != NVC_NEVER) {
        return;
    }
    switch (f->screen) {
    case NVC_SCR_LIST:
        nvc_mc_key_list(c, f, in);
        break;
    case NVC_SCR_CAR_LEFT:
        nvc_mc_key_car_left(c, f, in, now);
        break;
    case NVC_SCR_CAR_RIGHT:
        nvc_mc_key_car_right(c, in, now);
        break;
    case NVC_SCR_CAR_LETTERS:
        nvc_mc_key_car_letters(c, f, in, now);
        break;
    case NVC_SCR_TIMER:
        nvc_mc_key_timer(c, f, in, now);
        break;
    case NVC_SCR_CLOCK:
        nvc_mc_key_clock(c, in);
        break;
    default:
        nvc_mc_key_card(c, in);
        break;
    }
}

/* ---------------------------------------------------------------- the two System keys */

/* System + Tab (kMenu()). At time up it ends time up and opens nothing. Else it opens the menu, or
 * closes it from any screen; a timer goes on. It is no menu key: it never starts the 30 seconds
 * again (opening sets them). */
static void nvc_mc_sys_tab(struct nvc_core *c, int64_t now) {
    if (c->tstate == NVC_T_DONE) {
        nvc_mc_to_off(c);
    } else if (c->depth > 0) {
        nvc_mc_close(c);
    } else {
        nvc_mc_open(c, now);
    }
}

/* System + Esc (kBreak()). At time up it ends time up, no candle going out. A timer that is on is
 * broken off, and an open menu closes first. With no timer it does nothing at all. */
static void nvc_mc_sys_esc(struct nvc_core *c, int64_t now) {
    if (c->tstate == NVC_T_DONE) {
        nvc_mc_to_off(c);
    } else if (nvc_mc_timer_on(c)) {
        if (c->depth > 0) {
            nvc_mc_close(c);
        }
        nvc_mc_break(c, now);
    }
}

/* ---------------------------------------------------------------- step 1: time */

static void nvc_mc_earlier(struct nvc_mc_limit *best, int row, bool applies, int64_t at) {
    if (applies && at < best->at) {
        best->row = row;
        best->at = at;
    }
}

/*
 * The time limit that comes first in the present state; at equal moments the first of this list:
 *   1  a second after a break                BROKE is over
 *   2  a running timer's end                 the menu closes if it is open, then time up
 *   3  ten minutes after time up             no timer
 *   4  two seconds after a start (open)      the menu closes
 *   5  30 seconds after the last menu key    the menu closes
 *   6  the half second of a mark             one list back, ears where they were: PICTURES, or
 *                                            HOME with its ears on FONT after CAR_T
 */
static struct nvc_mc_limit nvc_mc_next_limit(const struct nvc_core *c) {
    struct nvc_mc_limit best = {0, NVC_NEVER};
    bool open = c->depth > 0;

    nvc_mc_earlier(&best, 1, true, nvc_mc_after(c->broke_at_ms, NVC_BROKE_MS));
    nvc_mc_earlier(&best, 2, c->tstate == NVC_T_RUNNING, c->end_ms);
    nvc_mc_earlier(&best, 3, c->tstate == NVC_T_DONE, c->done_at_ms + NVC_DONE_LIMIT_MS);
    nvc_mc_earlier(&best, 4, open, c->auto_close_ms);
    nvc_mc_earlier(&best, 5, open, c->last_key_ms + NVC_IDLE_MS);
    nvc_mc_earlier(&best, 6, open, c->ack_until_ms);
    return best;
}

static void nvc_mc_limit_do(struct nvc_core *c, int row) {
    switch (row) {
    case 1:
        c->broke_at_ms = NVC_NEVER;
        break;
    case 2: /* a carousel is given up; a picture or theme that was kept (MARK) stays kept */
        if (c->depth > 0) {
            nvc_mc_close(c);
        }
        c->tstate = NVC_T_DONE;
        c->done_at_ms = c->end_ms;
        c->end_ms = 0;
        c->left_ms = 0;
        c->total_s = 0;
        break;
    case 3:
        nvc_mc_to_off(c);
        break;
    case 4:
    case 5:
        nvc_mc_close(c);
        break;
    default: /* 6: no restore, the picture or the theme was kept */
        c->ack_until_ms = NVC_NEVER;
        if (c->depth > 1) {
            nvc_mc_pop(c);
        }
        break;
    }
}

/* Step 1 of every call. A limit is due when now >= its moment. Returns true when the message must
 * be sent again although nothing changed: the resend by the clock, or one of the two resends after
 * the right half connected (that entry is used up). */
static bool nvc_mc_time_limits(struct nvc_core *c, int64_t now) {
    bool resend = now >= c->resend_ms;
    int i;

    for (i = 0; i < 8; i++) { /* at most five can be due; each makes itself impossible */
        struct nvc_mc_limit l = nvc_mc_next_limit(c);

        if (l.row == 0 || now < l.at) {
            break;
        }
        nvc_mc_limit_do(c, l.row);
    }
    for (i = 0; i < 2; i++) {
        if (now >= c->link_resend_ms[i]) {
            c->link_resend_ms[i] = NVC_NEVER;
            resend = true;
        }
    }
    return resend;
}

/* ---------------------------------------------------------------- step 3: outputs */

/* The Menu layer of the keymap is on exactly while the menu is open. */
static void nvc_mc_out_layer(struct nvc_core *c) {
    bool open = c->depth > 0;

    if (open == c->layer_on) {
        return;
    }
    c->layer_on = open;
    if (c->hooks != NULL && c->hooks->menu_layer != NULL) {
        c->hooks->menu_layer(c->user, open);
    }
}

/* The left screen is told when one of its fields changed (and once at the start). A field that the
 * timer's state does not use is 0. */
static void nvc_mc_out_view(struct nvc_core *c) {
    struct nvc_left_view *v = &c->view;
    bool open = c->depth > 0;
    int64_t end = c->tstate == NVC_T_RUNNING ? c->end_ms : 0;
    uint32_t left = c->tstate == NVC_T_PAUSED ? c->left_ms : 0u;
    uint32_t total = nvc_mc_timer_on(c) ? c->total_s : 0u;
    int64_t done = c->tstate == NVC_T_DONE ? c->done_at_ms : 0;

    if (c->view_told && v->menu_open == open && v->tstate == c->tstate && v->end_ms == end &&
        v->left_ms == left && v->total_s == total && v->done_at_ms == done) {
        return;
    }
    c->view_told = true;
    v->menu_open = open;
    v->tstate = c->tstate;
    v->end_ms = end;
    v->left_ms = left;
    v->total_s = total;
    v->done_at_ms = done;
    if (c->hooks != NULL && c->hooks->left_view != NULL) {
        c->hooks->left_view(c->user, v);
    }
}

/* Is this message another one than the one sent last? The mere passing of time must not count: of
 * the time field only the fixed moment behind it is compared (the anchor), except with no timer and
 * with a paused one, where the field itself stands still. */
static bool nvc_mc_differs(const struct nvc_core *c, const struct nvc_wire *w, uint8_t tstate,
                           int64_t anchor) {
    if (w->p1 != c->sent.p1 || w->pos != c->sent.pos || (w->p2 >> 22) != (c->sent.p2 >> 22) ||
        anchor != c->sent_anchor_ms) {
        return true;
    }
    if (tstate == NVC_T_OFF || tstate == NVC_T_PAUSED) {
        return (w->p2 & NVC_MSG_TIME_MAX) != (c->sent.p2 & NVC_MSG_TIME_MAX);
    }
    return false;
}

/* The message goes out when none was sent yet, when it differs from the last one, or when a resend
 * is due. After every send the next resend by the clock is 10 s away while anything is on, else
 * 60 s. */
static void nvc_mc_out_msg(struct nvc_core *c, int64_t now, bool resend) {
    struct nvc_msg m;
    struct nvc_wire w;
    int64_t anchor = 0;

    nvc_core_msg(c, now, &m);
    w = nvc_msg_pack(&m);
    if (m.tstate == NVC_T_RUNNING) {
        anchor = c->end_ms;
    } else if (m.tstate == NVC_T_DONE) {
        anchor = c->done_at_ms;
    } else if (m.tstate == NVC_T_OUT) {
        anchor = c->broke_at_ms;
    }
    if (c->sent_any && !resend && !nvc_mc_differs(c, &w, m.tstate, anchor)) {
        return;
    }
    c->sent_any = true;
    c->sent.p1 = w.p1;
    c->sent.p2 = w.p2;
    c->sent.pos = w.pos;
    c->sent_anchor_ms = anchor;
    c->resend_ms = now + (nvc_core_is_active(c) ? NVC_RESEND_ACTIVE_MS : NVC_RESEND_IDLE_MS);
    if (c->hooks != NULL && c->hooks->send != NULL) {
        c->hooks->send(c->user, &c->sent);
    }
}

static void nvc_mc_outputs(struct nvc_core *c, int64_t now, bool resend) {
    nvc_mc_out_layer(c);
    nvc_mc_out_view(c);
    nvc_mc_out_msg(c, now, resend);
}

/* ---------------------------------------------------------------- the message */

/* What the right half draws: nothing of the menu, or the screen on top of the stack. The Timer
 * screen travels as a list while it shows CHOICES, else as the Timer screen (SET, CANDLE). */
static void nvc_mc_msg_screen(const struct nvc_core *c, struct nvc_msg *m) {
    const struct nvc_frame *f = c->depth > 0 ? &c->stack[c->depth - 1] : NULL;

    m->screen = NVC_SCR_NONE;
    m->arg = 0;
    if (f == NULL) {
        return;
    }
    m->screen = f->screen;
    switch (f->screen) {
    case NVC_SCR_LIST:
        m->arg = nvc_arg_list((enum nvc_list)f->list, f->sel);
        break;
    case NVC_SCR_CAR_LEFT:
        m->arg = c->look_shown;
        break;
    case NVC_SCR_CAR_RIGHT:
        m->arg = c->right_off;
        break;
    case NVC_SCR_CAR_LETTERS:
        m->arg = c->theme_shown;
        break;
    case NVC_SCR_TIMER:
        if (nvc_mc_timer_mode(c, f) == NVC_MC_CHOICES) {
            m->screen = NVC_SCR_LIST;
            m->arg = nvc_arg_list(nvc_mc_choices(c), f->sel);
        }
        break;
    case NVC_SCR_CLOCK:
        m->arg = c->hour;
        break;
    case NVC_SCR_ABOUT:
        m->arg = c->battery;
        break;
    default:
        m->screen = NVC_SCR_NONE;
        break;
    }
}

/* A time for the message: never below 0, never above "high". */
static uint32_t nvc_mc_span(int64_t ms, uint32_t high) {
    if (ms < 0) {
        return 0u;
    }
    return ms > (int64_t)high ? high : (uint32_t)ms;
}

/* The timer's part. BROKE is told as "out" only while the menu is closed: an open menu covers the
 * candle, and the right half then hears "no timer". */
static void nvc_mc_msg_timer(const struct nvc_core *c, int64_t now, struct nvc_msg *m) {
    if (nvc_mc_timer_on(c)) {
        m->tstate = c->tstate;
        m->time_ms = (uint32_t)nvc_mc_left(c, now);
        m->total_s = c->total_s;
    } else if (c->tstate == NVC_T_DONE) {
        m->tstate = NVC_T_DONE;
        m->time_ms = nvc_mc_span(now - c->done_at_ms, NVC_MSG_TIME_MAX);
        m->total_s = 0;
    } else if (c->broke_at_ms != NVC_NEVER && c->depth == 0) {
        uint32_t age = nvc_mc_span(now - c->broke_at_ms, NVC_MSG_TIME_MAX);

        m->tstate = NVC_T_OUT;
        m->time_ms = nvc_out_time(c->broke_sec, age);
        m->total_s = c->broke_total_s;
    } else {
        m->tstate = NVC_T_OFF;
        m->time_ms = (uint32_t)c->set_min * 60000u;
        m->total_s = (uint32_t)c->set_min * 60u;
    }
}

void nvc_core_msg(const struct nvc_core *c, int64_t now_ms, struct nvc_msg *m) {
    m->version = NVC_MENU_VERSION;
    nvc_mc_msg_screen(c, m);
    m->kept = c->ack_until_ms != NVC_NEVER;
    m->keep_epoch = c->keep_epoch;
    m->keep_off = c->keep_off;
    nvc_mc_msg_timer(c, now_ms, m);
}

/* ---------------------------------------------------------------- the calls */

void nvc_core_init(struct nvc_core *c, const struct nvc_core_cfg *cfg,
                   const struct nvc_hooks *hooks, void *user, int64_t now_ms) {
    memset(c, 0, sizeof(*c));
    c->hooks = hooks;
    c->user = user;
    c->cfg.looks = nvc_mc_count(cfg != NULL ? cfg->looks : 1u);
    c->cfg.pictures = nvc_mc_count(cfg != NULL ? cfg->pictures : 1u);
    c->cfg.themes = nvc_mc_count(cfg != NULL ? cfg->themes : 1u);
    c->last_key_ms = now_ms;
    c->auto_close_ms = NVC_NEVER;
    c->ack_until_ms = NVC_NEVER;
    c->tstate = NVC_T_OFF;
    c->set_min = NVC_SET_DEFAULT_MIN;
    c->broke_at_ms = NVC_NEVER;
    c->hour = 12;
    c->resend_ms = now_ms; /* the first call sends the first message */
    c->link_resend_ms[0] = NVC_NEVER;
    c->link_resend_ms[1] = NVC_NEVER;
}

void nvc_core_input(struct nvc_core *c, enum nvc_input in, int64_t now_ms) {
    bool resend = nvc_mc_time_limits(c, now_ms);

    switch (in) {
    case NVC_IN_SYS_TAB:
        nvc_mc_sys_tab(c, now_ms);
        break;
    case NVC_IN_SYS_ESC:
        nvc_mc_sys_esc(c, now_ms);
        break;
    case NVC_IN_UP:
    case NVC_IN_DOWN:
    case NVC_IN_LEFT:
    case NVC_IN_RIGHT:
    case NVC_IN_ENTER:
    case NVC_IN_ESC:
        if (c->depth > 0) { /* with the menu closed these keys type; they are not ours */
            nvc_mc_menu_key(c, in, now_ms);
        }
        break;
    default: /* any other key: nothing, and the 30 seconds do not start again */
        break;
    }
    nvc_mc_outputs(c, now_ms, resend);
}

void nvc_core_time(struct nvc_core *c, int64_t now_ms) {
    bool resend = nvc_mc_time_limits(c, now_ms);

    nvc_mc_outputs(c, now_ms, resend);
}

/* Link down: an open menu closes, as System + Tab closes it (nothing can be seen or steered without
 * the right half); a timer goes on. Link up: the whole state is sent again 2 s and 6 s later. */
void nvc_core_link(struct nvc_core *c, bool up, int64_t now_ms) {
    bool resend = nvc_mc_time_limits(c, now_ms);

    c->link_up = up;
    if (up) {
        c->link_resend_ms[0] = now_ms + NVC_RESEND_LINK_1_MS;
        c->link_resend_ms[1] = now_ms + NVC_RESEND_LINK_2_MS;
    } else if (c->depth > 0) {
        nvc_mc_close(c);
    }
    nvc_mc_outputs(c, now_ms, resend);
}

void nvc_core_hour(struct nvc_core *c, uint8_t hour, int64_t now_ms) {
    bool resend = nvc_mc_time_limits(c, now_ms);

    c->hour = (uint8_t)(hour % NVC_MC_HOURS);
    nvc_mc_outputs(c, now_ms, resend);
}

void nvc_core_battery(struct nvc_core *c, uint8_t percent, int64_t now_ms) {
    bool resend = nvc_mc_time_limits(c, now_ms);

    c->battery = (uint8_t)(percent > 100u ? 100u : percent);
    nvc_mc_outputs(c, now_ms, resend);
}

/* The alarm of the glue is set to this moment: every limit of nvc_mc_next_limit() and the three
 * resends. A limit that is missing here never happens on the keyboard. */
int64_t nvc_core_deadline(const struct nvc_core *c) {
    int64_t at = nvc_mc_next_limit(c).at;
    int i;

    if (c->resend_ms < at) {
        at = c->resend_ms;
    }
    for (i = 0; i < 2; i++) {
        if (c->link_resend_ms[i] < at) {
            at = c->link_resend_ms[i];
        }
    }
    return at;
}

uint32_t nvc_core_sec_left(const struct nvc_core *c, int64_t now_ms) {
    return nvc_mc_timer_on(c) ? nvc_sec_of_ms(nvc_mc_left(c, now_ms)) : 0u;
}
