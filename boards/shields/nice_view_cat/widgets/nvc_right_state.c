/*
 * SPDX-License-Identifier: MIT
 *
 * nvc_right_state.c - the right half: what it remembers of the left half's messages, how it counts
 * a timer by itself, and the view that its renderer draws.
 *
 * Plain C: no ZMK, no Zephyr, no LVGL, no clock of its own (every call is given the time). All calls
 * come from one thread. Compiled for the right half and, unchanged, for the tests on the Mac.
 *
 * Every message of the left half is its whole state (nvc_msg.h), so a lost message and a repeated
 * message do no harm. Between two messages this half counts by itself: a running timer reaches "time
 * up" here without waiting for the radio, and it ends by itself if the left half is gone.
 * nvc_right_view() is the right-hand part of tView() of the preview.
 */

#include "nvc_right.h"

#include "nvc_art.h"            /* nvc_look_count */
#include "nvc_letters_themes.h" /* NVC_THEME_COUNT: the list of the themes of the left screen's font */

/* The number of a theme travels in the message as it is and divides here: 1 to 16 themes, as the
 * message's comment says (nvc_msg.h). Another count stops the build. */
typedef char nvc_rs_must_themes[(NVC_THEME_COUNT >= 1 && NVC_THEME_COUNT <= 16) ? 1 : -1];

/* A step of the carousel is there this long after it began (two pictures on the way). */
#define NVC_RS_SLIDE_END_MS (NVC_SLIDE_STEPS * NVC_SLIDE_MS)

/* ---------------------------------------------------------------- small helpers */

/* "No menu": what is left of the menu part when the link is lost or the time is up by own count. */
static void nvc_rs_menu_clear(struct nvc_right_state *s) {
    s->screen = NVC_SCR_NONE;
    s->arg = 0;
    s->kept = false;
    s->slide = false;
}

/* The number of pictures. Never 0: it is a divisor. */
static int nvc_rs_pictures(const struct nvc_right_facts *f) { return f->pictures > 0 ? f->pictures : 1; }

/* Milliseconds from a moment until now; 0 while the clock is still before it. */
static int64_t nvc_rs_since(int64_t now_ms, int64_t at_ms) { return now_ms > at_ms ? now_ms - at_ms : 0; }

/* The moments at which "time up" and the candle going out end by own count. While the link is up
 * the left half's "off" normally arrives first; the guard keeps the two from fighting. */
static int64_t nvc_rs_done_end(const struct nvc_right_state *s, const struct nvc_right_facts *f) {
    return s->done_at_ms + NVC_DONE_LIMIT_MS + (f->link_up ? NVC_R_DONE_GUARD_MS : 0);
}

static int64_t nvc_rs_out_end(const struct nvc_right_state *s, const struct nvc_right_facts *f) {
    return s->out_until_ms + (f->link_up ? NVC_R_OUT_GUARD_MS : 0);
}

/* The timer state, with a number that is none of the five taken as "no timer". */
static uint8_t nvc_rs_tstate(const struct nvc_right_state *s) {
    return s->tstate <= NVC_T_OUT ? s->tstate : (uint8_t)NVC_T_OFF;
}

/* ---------------------------------------------------------------- init, link */

void nvc_right_init(struct nvc_right_state *s) {
    const struct nvc_right_state zero = {0};

    *s = zero; /* screen NONE, timer OFF, no slide, no kept picture seen yet */
    s->set_min = NVC_SET_DEFAULT_MIN;
}

void nvc_right_link(struct nvc_right_state *s, bool up, int64_t now_ms) {
    (void)now_ms;
    if (up) {
        return; /* the left half sends its state a moment after every connect */
    }
    /* Lost: the menu is gone (the left half closes it too); a timer goes on by own count. The left
     * half may restart meanwhile and count its kept pictures from 0 again: forget the count. */
    nvc_rs_menu_clear(s);
    s->epoch_known = false;
}

/* ---------------------------------------------------------------- a message */

/* A right-hand picture was kept: every later message repeats the count and the steps, so one lost
 * message cannot lose the choice, and a repeated one cannot keep twice. */
static void nvc_rs_msg_kept(struct nvc_right_state *s, const struct nvc_msg *m,
                            const struct nvc_right_facts *f, struct nvc_right_todo *todo) {
    if (!s->epoch_known) {
        s->epoch_seen = m->keep_epoch; /* the first message after a start or a link loss: only learn */
        s->epoch_known = true;
    } else if (m->keep_epoch != s->epoch_seen) {
        s->epoch_seen = m->keep_epoch;
        if (m->keep_epoch != 0) { /* 0: the left half started again, nothing was kept */
            todo->store = true;
            todo->store_pic = (uint8_t)((f->stored_pic + m->keep_off) % nvc_rs_pictures(f));
        }
    }
}

/* One step in the carousel of the right screen slides. Called before the menu part is taken over:
 * s still holds the screen from before. */
static void nvc_rs_msg_slide(struct nvc_right_state *s, const struct nvc_msg *m, int64_t now_ms,
                             const struct nvc_right_facts *f) {
    int n = nvc_rs_pictures(f);
    int d;

    if (s->screen != NVC_SCR_CAR_RIGHT || m->screen != NVC_SCR_CAR_RIGHT || s->kept || m->kept) {
        s->slide = false;
        return;
    }
    d = (((int)m->arg - (int)s->arg) % n + n) % n;
    if (d == 0) {
        return; /* the same message again: a slide that is on its way goes on */
    }
    if ((d == 1 || d == n - 1) && f->slide_on) {
        s->slide = true;
        s->slide_from = (uint8_t)((f->stored_pic + s->arg) % n);
        s->slide_to = (uint8_t)((f->stored_pic + m->arg) % n);
        s->slide_dir = d == 1 ? 1 : -1;
        s->slide_at_ms = now_ms;
    } else {
        s->slide = false; /* a jump, or the slide is switched off */
    }
}

/* The timer: the message against what this half counts itself. */
static void nvc_rs_msg_timer(struct nvc_right_state *s, const struct nvc_msg *m, int64_t now_ms) {
    switch (m->tstate) {
    case NVC_T_RUNNING: {
        int64_t end = now_ms + (int64_t)m->time_ms;

        if (s->tstate == NVC_T_DONE && m->time_ms < NVC_R_LATE_RUN_MS) {
            break; /* an old message: this half reached "time up" by itself a moment ago */
        }
        if (s->tstate != NVC_T_RUNNING) {
            s->tstate = NVC_T_RUNNING;
            s->end_ms = end;
        } else if (end < s->end_ms || end > s->end_ms + NVC_R_RETIME_MS) {
            s->end_ms = end; /* else: only the radio's delay; the earliest estimate is the best */
        }
        s->total_s = m->total_s;
        break;
    }
    case NVC_T_PAUSED:
        s->tstate = NVC_T_PAUSED;
        s->left_ms = m->time_ms;
        s->total_s = m->total_s;
        break;
    case NVC_T_DONE: {
        int64_t at = now_ms - (int64_t)m->time_ms;
        int64_t apart = at - s->done_at_ms;

        if (s->tstate == NVC_T_DONE && apart >= -NVC_R_SAME_DONE_MS && apart <= NVC_R_SAME_DONE_MS) {
            break; /* the same "time up": keep the own moment, so that the flashes do not jump */
        }
        s->tstate = NVC_T_DONE;
        s->done_at_ms = at;
        break;
    }
    case NVC_T_OUT: {
        int64_t until = now_ms + NVC_BROKE_MS - (int64_t)nvc_out_age(m->time_ms);

        if (s->tstate != NVC_T_OUT) {
            s->tstate = NVC_T_OUT;
            s->out_until_ms = until;
        } else if (until < s->out_until_ms) {
            s->out_until_ms = until;
        }
        s->out_sec = nvc_out_sec(m->time_ms);
        s->total_s = m->total_s;
        break;
    }
    default: /* NVC_T_OFF */
        s->tstate = NVC_T_OFF;
        break;
    }
}

void nvc_right_msg(struct nvc_right_state *s, const struct nvc_wire *w, int64_t now_ms,
                   const struct nvc_right_facts *f, struct nvc_right_todo *todo) {
    struct nvc_msg m;

    todo->store = false;
    todo->store_pic = 0;
    if (!nvc_msg_usable(w)) {
        return; /* another version, or a value this firmware does not know: today's screen stays */
    }
    m = nvc_msg_unpack(w);

    nvc_rs_msg_kept(s, &m, f, todo);
    nvc_rs_msg_slide(s, &m, now_ms, f);

    s->screen = m.screen;
    s->arg = m.arg;
    s->kept = m.kept;
    if (m.tstate == NVC_T_OFF) {
        s->set_min = (uint8_t)(m.time_ms / 60000u);
    }

    nvc_rs_msg_timer(s, &m, now_ms);
}

/* ---------------------------------------------------------------- own counting */

void nvc_right_time(struct nvc_right_state *s, int64_t now_ms, const struct nvc_right_facts *f) {
    if (s->tstate == NVC_T_RUNNING && now_ms >= s->end_ms) {
        s->tstate = NVC_T_DONE; /* the left half closes its menu at this moment too */
        s->done_at_ms = s->end_ms;
        nvc_rs_menu_clear(s);
    }
    if (s->tstate == NVC_T_DONE) {
        if (now_ms >= nvc_rs_done_end(s, f)) {
            s->tstate = NVC_T_OFF;
        }
    } else if (s->tstate == NVC_T_OUT) {
        if (now_ms >= nvc_rs_out_end(s, f)) {
            s->tstate = NVC_T_OFF;
        }
    }
    if (s->slide && now_ms >= s->slide_at_ms + NVC_RS_SLIDE_END_MS) {
        s->slide = false;
    }
}

/* Keeps the nearest moment: in_ms milliseconds from now (a moment that is due or past: 1). */
static void nvc_rs_sooner(int64_t *next_ms, int64_t in_ms) {
    if (in_ms < 1) {
        in_ms = 1;
    }
    if (*next_ms < 0 || in_ms < *next_ms) {
        *next_ms = in_ms;
    }
}

int32_t nvc_right_next_ms(const struct nvc_right_state *s, int64_t now_ms,
                          const struct nvc_right_facts *f) {
    int64_t next = -1;

    if (s->tstate == NVC_T_RUNNING) { /* the next whole second; the last one ends in "time up" */
        int64_t left = s->end_ms - now_ms;

        nvc_rs_sooner(&next, left - ((int64_t)nvc_sec_of_ms(left) - 1) * 1000);
    } else if (s->tstate == NVC_T_DONE) { /* the flashes, then what blinks; and its end */
        int64_t since = nvc_rs_since(now_ms, s->done_at_ms);

        if (since < NVC_FLASH_END_MS) {
            nvc_rs_sooner(&next, NVC_FLASH_MS - since % NVC_FLASH_MS);
        } else {
            nvc_rs_sooner(&next, NVC_BLINK_MS - (since - NVC_FLASH_END_MS) % NVC_BLINK_MS);
        }
        nvc_rs_sooner(&next, nvc_rs_done_end(s, f) - now_ms);
    } else if (s->tstate == NVC_T_OUT) {
        nvc_rs_sooner(&next, nvc_rs_out_end(s, f) - now_ms);
    }
    if (s->slide) { /* the second picture on the way, then the end of the step */
        int64_t on = nvc_rs_since(now_ms, s->slide_at_ms);

        nvc_rs_sooner(&next, on < NVC_RS_SLIDE_END_MS ? NVC_SLIDE_MS - on % NVC_SLIDE_MS : 1);
    }
    return next > INT32_MAX ? INT32_MAX : (int32_t)next;
}

/* ---------------------------------------------------------------- the view */

/* The screen of the menu part, or NONE where this half has nothing to show for it: a number that is
 * no screen, a list or a line that this firmware does not have, and a timer's list of choices while
 * no timer is on. */
static uint8_t nvc_rs_screen(const struct nvc_right_state *s, uint8_t t) {
    if (s->screen >= NVC_SCR_COUNT) {
        return NVC_SCR_NONE;
    }
    if (s->screen == NVC_SCR_LIST) {
        unsigned list = (unsigned)nvc_arg_list_id(s->arg);

        if (list >= NVC_LIST_COUNT || nvc_arg_list_sel(s->arg) >= nvc_list_len((enum nvc_list)list)) {
            return NVC_SCR_NONE;
        }
        if ((list == NVC_LIST_TIMER_RUN || list == NVC_LIST_TIMER_PAUSED) && t != NVC_T_RUNNING &&
            t != NVC_T_PAUSED) {
            return NVC_SCR_NONE;
        }
    }
    if (s->screen == NVC_SCR_CAR_LEFT && nvc_look_count == 0) {
        return NVC_SCR_NONE;
    }
    return s->screen;
}

/* Seconds left and whole length of a timer that runs, is paused or was just broken off. Whatever a
 * message said, the renderer gets at least one second and never more left than the whole length
 * (it divides by the whole length). */
static void nvc_rs_view_times(const struct nvc_right_state *s, uint8_t t, int64_t now_ms,
                              struct nvc_right_view *v) {
    uint32_t sec;

    if (t == NVC_T_RUNNING) {
        sec = nvc_sec_of_ms(s->end_ms - now_ms);
    } else if (t == NVC_T_PAUSED) {
        sec = nvc_sec_of_ms((int64_t)s->left_ms);
    } else {
        sec = s->out_sec;
    }
    if (sec == 0) {
        sec = 1;
    }
    v->sec = sec;
    v->total_s = s->total_s > sec ? s->total_s : sec;
}

/* The candle scene of a timer that is not over: unlit while the time is set, else as the timer is. */
static void nvc_rs_view_candle(const struct nvc_right_state *s, uint8_t t, int64_t now_ms,
                               struct nvc_right_view *v) {
    v->scene = NVC_SCENE_TIMER;
    if (t == NVC_T_RUNNING || t == NVC_T_PAUSED || t == NVC_T_OUT) {
        v->candle = t == NVC_T_RUNNING  ? NVC_CANDLE_RUNNING
                    : t == NVC_T_PAUSED ? NVC_CANDLE_PAUSED
                                        : NVC_CANDLE_OUT;
        nvc_rs_view_times(s, t, now_ms, v);
        /* the flame follows the seconds: its second picture while an odd number of them is gone */
        v->flame_b = t == NVC_T_RUNNING && ((v->total_s - v->sec) & 1u) != 0;
    } else {
        v->candle = NVC_CANDLE_SET;
        v->sec = (uint32_t)s->set_min * 60u;
        v->total_s = v->sec;
    }
}

/* Time up: lights on. Three flashes of a quarter second each way, then the colon (for ten seconds)
 * and the kitten's mouth change once a second. */
static void nvc_rs_view_done(const struct nvc_right_state *s, int64_t now_ms, struct nvc_right_view *v) {
    int64_t since = nvc_rs_since(now_ms, s->done_at_ms);

    v->scene = NVC_SCENE_TIMER;
    v->candle = NVC_CANDLE_DONE;
    if (since < NVC_FLASH_END_MS) {
        v->flash = (since / NVC_FLASH_MS) % 2 == 1;
    } else {
        int64_t beat = (since - NVC_FLASH_END_MS) / NVC_BLINK_MS;
        bool blink = beat % 2 == 1;

        v->colon_off = blink && beat * NVC_BLINK_MS < NVC_COLON_MS;
        v->mouth_shut = blink;
    }
}

/* The carousel of the right screen: the candidate picture, or two pictures on the way to it. */
static void nvc_rs_view_car_right(const struct nvc_right_state *s, int64_t now_ms,
                                  const struct nvc_right_facts *f, struct nvc_right_view *v) {
    int n = nvc_rs_pictures(f);
    int64_t on = nvc_rs_since(now_ms, s->slide_at_ms);

    v->scene = NVC_SCENE_CAR_RIGHT;
    v->pic = (uint8_t)((f->stored_pic + s->arg) % n);
    v->place = (uint8_t)(v->pic + 1);
    v->place_n = (uint8_t)n;
    v->kept = s->kept;
    if (s->slide && on < NVC_RS_SLIDE_END_MS) {
        v->slide_k = (uint8_t)(on / NVC_SLIDE_MS + 1);
        v->slide_from = (uint8_t)(s->slide_from % n);
        v->slide_dir = s->slide_dir < 0 ? -1 : 1;
        v->pic = (uint8_t)(s->slide_to % n);
    }
}

/* A scene of the open menu other than the carousel of the right screen. */
static void nvc_rs_view_menu(const struct nvc_right_state *s, uint8_t screen, uint8_t t, int64_t now_ms,
                             const struct nvc_right_facts *f, struct nvc_right_view *v) {
    switch (screen) {
    case NVC_SCR_LIST:
        v->scene = NVC_SCENE_LIST;
        v->list = (uint8_t)nvc_arg_list_id(s->arg);
        v->sel = nvc_arg_list_sel(s->arg);
        if (v->list == NVC_LIST_TIMER_RUN || v->list == NVC_LIST_TIMER_PAUSED) {
            /* its header line and its grey boards follow the time left */
            v->candle = t == NVC_T_RUNNING ? NVC_CANDLE_RUNNING : NVC_CANDLE_PAUSED;
            nvc_rs_view_times(s, t, now_ms, v);
        }
        break;
    case NVC_SCR_CAR_LEFT:
        v->scene = NVC_SCENE_CAR_LEFT;
        v->look = (uint8_t)(s->arg % nvc_look_count);
        v->place = (uint8_t)(v->look + 1);
        v->place_n = nvc_look_count;
        v->kept = s->kept;
        break;
    case NVC_SCR_CAR_LETTERS: /* the chooser of the theme (FONT): a card, as for the looks */
        v->scene = NVC_SCENE_CAR_LETTERS;
        v->theme = (uint8_t)(s->arg % NVC_THEME_COUNT);
        v->place = (uint8_t)(v->theme + 1);
        v->place_n = NVC_THEME_COUNT;
        v->kept = s->kept; /* the mark of a kept theme: the left half stores it, this half nothing */
        break;
    case NVC_SCR_CLOCK:
        v->scene = NVC_SCENE_CLOCK;
        v->hour = (uint8_t)(s->arg % 24);
        break;
    case NVC_SCR_ABOUT:
        v->scene = NVC_SCENE_ABOUT;
        v->battery_left = s->arg > 100 ? 100 : s->arg;
        v->battery_right = f->battery > 100 ? 100 : f->battery;
        break;
    default: /* NVC_SCR_TIMER: the number to set, or the candle of the timer that is on */
        nvc_rs_view_candle(s, t == NVC_T_OUT ? (uint8_t)NVC_T_OFF : t, now_ms, v);
        break;
    }
}

void nvc_right_view(const struct nvc_right_state *s, int64_t now_ms, const struct nvc_right_facts *f,
                    struct nvc_right_view *v) {
    const struct nvc_right_view zero = {0};
    uint8_t t = nvc_rs_tstate(s);
    uint8_t screen = nvc_rs_screen(s, t);

    *v = zero; /* a field that the scene does not use stays 0 */
    if (t == NVC_T_DONE) {
        nvc_rs_view_done(s, now_ms, v); /* whatever the menu part says */
    } else if (screen == NVC_SCR_CAR_RIGHT) {
        nvc_rs_view_car_right(s, now_ms, f, v);
    } else if (screen != NVC_SCR_NONE) {
        nvc_rs_view_menu(s, screen, t, now_ms, f, v);
    } else if (t == NVC_T_OFF) {
        v->scene = NVC_SCENE_PICTURE;
        v->pic = (uint8_t)(f->stored_pic % nvc_rs_pictures(f));
    } else {
        nvc_rs_view_candle(s, t, now_ms, v); /* menu closed: the candle while a timer is on */
    }

    if (v->scene == NVC_SCENE_CAR_RIGHT) {
        v->strip = NVC_STRIP_PLACE;
    } else if (t == NVC_T_RUNNING) {
        v->strip = NVC_STRIP_HOURGLASS;
    } else if (t == NVC_T_PAUSED) {
        v->strip = NVC_STRIP_PAUSE;
    } else {
        v->strip = NVC_STRIP_TODAY;
    }
    v->today = v->scene == NVC_SCENE_PICTURE; /* then the strip is today's and nothing flashes */
}
