/*
 * SPDX-License-Identifier: MIT
 *
 * nvc_left.c - the left half's glue around the menu core, the part that runs on the SYSTEM WORK
 * QUEUE: the keys of the menu, the menu core and its alarm, the Menu layer of the keymap, sending
 * to the right half, the link and the hour.
 *
 * The rules of the menu are in nvc_menu_core.c (plain C, no clock of its own). What the left screen
 * draws is in nvc_left_screen.c (display thread). nvc_left.h lists what the files offer each other.
 *
 * Threads. Everything that touches the core runs on the system work queue, one call after the
 * other, so the core needs no lock:
 *   - a key of the menu: ZMK handles key events on that queue and runs the key action &nvc_menu
 *     (behavior_menu.c), which calls nvc_menu_key();
 *   - the alarm: one delayed work item of that queue, set to the core's next deadline;
 *   - the link (nvc_link.c) and the hour (status.c) come from other threads: they leave their value
 *     in an atomic variable, and a work item of the system work queue hands it to the core.
 * The core's hooks run inside those calls. The ones that draw only hand their value to the display
 * thread (nvc_left_screen_view(), nvc_left_screen_look(), nvc_left_screen_theme(),
 * nice_view_cat_clock_step()).
 *
 * Never stuck in menu mode: the Menu layer of the keymap is on exactly while the core says that the
 * menu is open. The core switches it through its hook; every run of the alarm and every key of the
 * menu sets it right again if anything else has changed it.
 */

#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/init.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/util.h>

#include <zmk/battery.h>
#include <zmk/behavior.h>
#include <zmk/keymap.h>
#if IS_ENABLED(CONFIG_ZMK_SPLIT) && IS_ENABLED(CONFIG_ZMK_SPLIT_ROLE_CENTRAL)
#include <zmk/split/central.h>
#endif

#include "art_store.h"
#include "cat_art.h"
#include "moon_art.h" /* for MOON_PICTURE_COUNT only: the header declares, nothing of it is linked */
#include "nvc_core.h"
#include "nvc_left.h"
#include "nvc_letters.h"

/* The message has four bits for a step in the pictures, and so has room for 16 of each kind. */
BUILD_ASSERT(CAT_ART_COUNT >= 1 && CAT_ART_COUNT <= 16, "at most 16 looks of the left screen");
BUILD_ASSERT(MOON_PICTURE_COUNT >= 1 && MOON_PICTURE_COUNT <= 16,
             "at most 16 pictures of the right screen");
/* The same for the themes of the left screen's letters (nvc_core.h: 1 to 16). */
BUILD_ASSERT(NVC_THEME_COUNT >= 1 && NVC_THEME_COUNT <= 16, "at most 16 themes of the letters");

static struct nvc_core nvc_left_core;
static bool nvc_left_ready; /* the core was started (nvc_left_init() ran) */

/* ---------------------------------------------------------------- the two layers, found by name */

#define NVC_LAYER_NONE 0xff /* no layer of the keymap has that name */

static bool nvc_left_layers_known;
static uint8_t nvc_left_layer_system = CONFIG_NICE_VIEW_CAT_CLOCK_LAYER;
static uint8_t nvc_left_layer_menu = NVC_LAYER_NONE;

/*
 * Looks the two layers up once. The first layer with the name counts. A layer without a name and
 * the default layer are never taken: the default layer is always on, so as the Menu layer it would
 * block every key for ever, and as the System layer it would mean "held" all the time.
 * No layer called by the System name: the layer number of CONFIG_NICE_VIEW_CAT_CLOCK_LAYER, as
 * before the menu existed. No layer called by the Menu name: the menu is off.
 */
static void nvc_left_find_layers(void) {
    bool system_found = false;

    if (nvc_left_layers_known) {
        return;
    }
    nvc_left_layers_known = true;

    for (int id = 0; id < ZMK_KEYMAP_LAYERS_LEN; id++) {
        const char *name = zmk_keymap_layer_name((zmk_keymap_layer_id_t)id);

        if (name == NULL || name[0] == '\0' || id == zmk_keymap_layer_default()) {
            continue;
        }
        if (!system_found && strcmp(name, CONFIG_NICE_VIEW_CAT_SYSTEM_LAYER_NAME) == 0) {
            system_found = true;
            nvc_left_layer_system = (uint8_t)id;
        } else if (nvc_left_layer_menu == NVC_LAYER_NONE &&
                   strcmp(name, CONFIG_NICE_VIEW_CAT_MENU_LAYER_NAME) == 0) {
            nvc_left_layer_menu = (uint8_t)id;
        }
    }
}

uint8_t nvc_left_system_layer(void) {
    nvc_left_find_layers();
    return nvc_left_layer_system;
}

static void nvc_left_menu_layer_set(bool on) {
    if (nvc_left_layer_menu == NVC_LAYER_NONE) {
        return;
    }
    if (on) {
        zmk_keymap_layer_activate(nvc_left_layer_menu);
    } else {
        zmk_keymap_layer_deactivate(nvc_left_layer_menu);
    }
}

/* ---------------------------------------------------------------- the hooks of the core */

static void nvc_left_hook_menu_layer(void *user, bool on) {
    ARG_UNUSED(user);
    nvc_left_menu_layer_set(on);
}

/*
 * One message to the right half: ZMK runs the key action "nvc_scr" there with these three numbers
 * (behavior_scr.c). ZMK drops it without notice when the right half is not connected; the core sends
 * the whole state again by itself.
 */
static void nvc_left_hook_send(void *user, const struct nvc_wire *w) {
    ARG_UNUSED(user);
#if IS_ENABLED(CONFIG_ZMK_SPLIT) && IS_ENABLED(CONFIG_ZMK_SPLIT_ROLE_CENTRAL)
    struct zmk_behavior_binding binding = {
        .behavior_dev = NVC_SCR_BEHAVIOR_NAME,
        .param1 = w->p1,
        .param2 = w->p2,
    };
    struct zmk_behavior_binding_event event = {
        .position = w->pos,
        .timestamp = k_uptime_get(),
    };

    zmk_split_central_invoke_behavior(0, &binding, event, true);
#else
    ARG_UNUSED(w);
#endif
}

static void nvc_left_hook_left_view(void *user, const struct nvc_left_view *v) {
    ARG_UNUSED(user);
    nvc_left_screen_view(v);
}

static uint8_t nvc_left_hook_look_stored(void *user) {
    ARG_UNUSED(user);
    return (uint8_t)(nice_view_cat_art_index() % CAT_ART_COUNT);
}

static void nvc_left_hook_look_show(void *user, uint8_t look) {
    ARG_UNUSED(user);
    nvc_left_screen_look(look, false);
}

static void nvc_left_hook_look_keep(void *user, uint8_t look) {
    ARG_UNUSED(user);
    nvc_left_screen_look(look, true);
}

/* The theme of the letters: the stored one (with nothing stored, the theme of corne.conf). */
static uint8_t nvc_left_hook_theme_stored(void *user) {
    ARG_UNUSED(user);
    return nvc_letters_stored();
}

static void nvc_left_hook_theme_show(void *user, uint8_t theme) {
    ARG_UNUSED(user);
    nvc_left_screen_theme(theme, false);
}

static void nvc_left_hook_theme_keep(void *user, uint8_t theme) {
    ARG_UNUSED(user);
    nvc_left_screen_theme(theme, true);
}

static void nvc_left_hook_clock_step(void *user, int hours) {
    ARG_UNUSED(user);
    nice_view_cat_clock_step(hours);
}

static const struct nvc_hooks nvc_left_hooks = {
    .menu_layer = nvc_left_hook_menu_layer,
    .send = nvc_left_hook_send,
    .left_view = nvc_left_hook_left_view,
    .look_stored = nvc_left_hook_look_stored,
    .look_show = nvc_left_hook_look_show,
    .look_keep = nvc_left_hook_look_keep,
    .clock_step = nvc_left_hook_clock_step,
    .theme_stored = nvc_left_hook_theme_stored,
    .theme_show = nvc_left_hook_theme_show,
    .theme_keep = nvc_left_hook_theme_keep,
};

/* ---------------------------------------------------------------- the alarm */

static void nvc_left_alarm_cb(struct k_work *work);

static K_WORK_DELAYABLE_DEFINE(nvc_left_alarm, nvc_left_alarm_cb);

/* Sets the alarm to the core's next deadline. Called after every call of the core. */
static void nvc_left_alarm_arm(void) {
    int64_t deadline = nvc_core_deadline(&nvc_left_core);
    int64_t wait_ms;

    if (deadline == NVC_NEVER) {
        k_work_cancel_delayable(&nvc_left_alarm);
        return;
    }
    wait_ms = deadline - k_uptime_get();
    k_work_reschedule(&nvc_left_alarm, K_MSEC(MAX(1, wait_ms)));
}

/*
 * The core's deadline has come: a time limit of the menu or of the timer, or a message is due again.
 * The core sends at least once a minute, so this also runs at least that often, and each time the
 * Menu layer is set to what the core says.
 */
static void nvc_left_alarm_cb(struct k_work *work) {
    int64_t now = k_uptime_get();
    bool open;

    ARG_UNUSED(work);
    nvc_core_battery(&nvc_left_core, zmk_battery_state_of_charge(), now);
    nvc_core_time(&nvc_left_core, now);

    open = nvc_core_is_open(&nvc_left_core);
    if (nvc_left_layer_menu != NVC_LAYER_NONE &&
        zmk_keymap_layer_active(nvc_left_layer_menu) != open) {
        nvc_left_menu_layer_set(open);
    }
    nvc_left_alarm_arm();
}

/* ---------------------------------------------------------------- keys */

/* The press that was handed to nvc_menu_key() last. No real press has the timestamp -1. */
static uint32_t nvc_left_key_position;
static int64_t nvc_left_key_timestamp = -1;

/* What the core is told for a key of the menu; NVC_IN_COUNT: nothing, the key does nothing. */
static enum nvc_input nvc_left_key_input(uint32_t code, bool sys, bool menu) {
    switch (code) {
    case NVC_K_TAB:
        /* Without the System layer the key is no key of the menu: it does not even count as one. */
        return sys ? NVC_IN_SYS_TAB : NVC_IN_COUNT;
    case NVC_K_ESC:
        if (sys) {
            return NVC_IN_SYS_ESC;
        }
        return menu ? NVC_IN_ESC : NVC_IN_COUNT;
    case NVC_K_UP:
        return menu ? NVC_IN_UP : NVC_IN_COUNT;
    case NVC_K_DOWN:
        return menu ? NVC_IN_DOWN : NVC_IN_COUNT;
    case NVC_K_LEFT:
        return menu ? NVC_IN_LEFT : NVC_IN_COUNT;
    case NVC_K_RIGHT:
        return menu ? NVC_IN_RIGHT : NVC_IN_COUNT;
    case NVC_K_ENTER:
        return menu ? NVC_IN_ENTER : NVC_IN_COUNT;
    default:
        return NVC_IN_COUNT;
    }
}

void nvc_menu_key(uint32_t code, uint32_t position, int64_t timestamp) {
    enum nvc_input in;
    bool sys, menu;
    int64_t now;

    /* Always: keys_listener() of status.c asks about this very press right after the key action. */
    nvc_left_key_position = position;
    nvc_left_key_timestamp = timestamp;

    nvc_left_find_layers();
    if (!nvc_left_ready || nvc_left_layer_menu == NVC_LAYER_NONE) {
        return;
    }

    sys = zmk_keymap_layer_active(nvc_left_layer_system);
    menu = zmk_keymap_layer_active(nvc_left_layer_menu);
    if (menu && !nvc_core_is_open(&nvc_left_core)) {
        /* The Menu layer is on although the menu is closed: switch it off, and nothing else. */
        nvc_left_menu_layer_set(false);
        return;
    }

    in = nvc_left_key_input(code, sys, menu);
    if (in == NVC_IN_COUNT) {
        return;
    }

    now = k_uptime_get();
    nvc_core_battery(&nvc_left_core, zmk_battery_state_of_charge(), now);
    nvc_core_input(&nvc_left_core, in, now);
    nvc_left_alarm_arm();
}

bool nvc_left_key_blocked(uint32_t position, int64_t timestamp) {
    nvc_left_find_layers();
    if (nvc_left_layer_menu != NVC_LAYER_NONE && zmk_keymap_layer_active(nvc_left_layer_menu)) {
        return true;
    }
    return position == nvc_left_key_position && timestamp == nvc_left_key_timestamp;
}

/* ---------------------------------------------------------------- the link and the hour */

void nvc_menu_link(uint32_t up) {
    if (!nvc_left_ready) {
        return;
    }
    nvc_core_link(&nvc_left_core, up != 0, k_uptime_get());
    nvc_left_alarm_arm();
}

static atomic_t nvc_left_hour_pending = ATOMIC_INIT(0);

static void nvc_left_hour_work_cb(struct k_work *work) {
    ARG_UNUSED(work);
    if (!nvc_left_ready) {
        return;
    }
    nvc_core_hour(&nvc_left_core, (uint8_t)atomic_get(&nvc_left_hour_pending), k_uptime_get());
    nvc_left_alarm_arm();
}

static K_WORK_DEFINE(nvc_left_hour_work, nvc_left_hour_work_cb);

void nvc_left_hour_changed(uint8_t hour) {
    atomic_set(&nvc_left_hour_pending, hour % 24);
    k_work_submit(&nvc_left_hour_work);
}

/* ---------------------------------------------------------------- start */

static int nvc_left_init(void) {
    static const struct nvc_core_cfg cfg = {
        .looks = CAT_ART_COUNT,
        .pictures = MOON_PICTURE_COUNT,
        .themes = NVC_THEME_COUNT,
    };

    nvc_left_find_layers();
    nvc_core_init(&nvc_left_core, &cfg, &nvc_left_hooks, NULL, k_uptime_get());
    /* Layers are not stored, so the Menu layer is off after every start; say so all the same. */
    nvc_left_menu_layer_set(false);
    nvc_left_ready = true;
    /* The core's first deadline is "now": the alarm sends the first message. */
    nvc_left_alarm_arm();
    return 0;
}

SYS_INIT(nvc_left_init, APPLICATION, CONFIG_APPLICATION_INIT_PRIORITY);
