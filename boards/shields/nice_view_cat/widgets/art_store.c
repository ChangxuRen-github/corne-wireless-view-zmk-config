/*
 * SPDX-License-Identifier: MIT
 */

#include <errno.h>
#include <zephyr/kernel.h>

#if IS_ENABLED(CONFIG_SETTINGS)
#include <zephyr/settings/settings.h>
#endif

#include "art_store.h"

static uint8_t art_index;

uint8_t nice_view_cat_art_index(void) { return art_index; }

#if IS_ENABLED(CONFIG_SETTINGS)

#define ART_SAVE_DELAY K_SECONDS(5)

static void art_save_work_cb(struct k_work *work) {
    settings_save_one("nice_view_cat/art", &art_index, sizeof(art_index));
}

static K_WORK_DELAYABLE_DEFINE(art_save_work, art_save_work_cb);

static int art_settings_set(const char *name, size_t len, settings_read_cb read_cb, void *cb_arg) {
    const char *next;

    if (settings_name_steq(name, "art", &next) && !next) {
        if (len != sizeof(art_index)) {
            return -EINVAL;
        }

        int rc = read_cb(cb_arg, &art_index, sizeof(art_index));
        return rc >= 0 ? 0 : rc;
    }

    return -ENOENT;
}

SETTINGS_STATIC_HANDLER_DEFINE(nice_view_cat, "nice_view_cat", NULL, art_settings_set, NULL, NULL);

#endif /* IS_ENABLED(CONFIG_SETTINGS) */

void nice_view_cat_art_set(uint8_t index) {
    art_index = index;

#if IS_ENABLED(CONFIG_SETTINGS)
    /* Wait until the owner has stopped stepping through the pictures, then write once. */
    k_work_reschedule(&art_save_work, ART_SAVE_DELAY);
#endif
}
