/*
 * SPDX-License-Identifier: MIT
 *
 * nvc_letters_store.c - the kept theme of the left screen's letters in the keyboard's settings
 * storage, so that it survives switching off. After the pattern of art_store.c.
 *
 * What is stored is the NAME of the theme (key "nvc_letters/theme", 1 to NVC_THEME_NAME_MAX
 * letters, no closing zero), not its number: a number means another theme as soon as one is taken
 * out of the list, a name does not. A stored name that this firmware does not have is left alone
 * and not used: the theme of corne.conf shows until a theme is kept again.
 *
 * The storage is read before the screen is built, so the first picture is already in the kept
 * theme. The "settings reset" firmware clears the key with everything else.
 */

#include <errno.h>
#include <string.h>

#include <zephyr/kernel.h>

#include "nvc_letters.h"

#if IS_ENABLED(CONFIG_SETTINGS)

#include <zephyr/settings/settings.h>

#define NVC_LETTERS_SAVE_DELAY K_SECONDS(5)

static void nvc_letters_save_work_cb(struct k_work *work) {
    const char *name = nvc_themes[nvc_letters_stored()].name;

    ARG_UNUSED(work);
    settings_save_one("nvc_letters/theme", name, strlen(name));
}

static K_WORK_DELAYABLE_DEFINE(nvc_letters_save_work, nvc_letters_save_work_cb);

static int nvc_letters_settings_set(const char *name, size_t len, settings_read_cb read_cb,
                                    void *cb_arg) {
    const char *next;

    if (settings_name_steq(name, "theme", &next) && !next) {
        char buf[NVC_THEME_NAME_MAX];
        int rc;

        if (len < 1 || len > sizeof(buf)) {
            return -EINVAL;
        }

        rc = (int)read_cb(cb_arg, buf, len);
        if (rc < 0) {
            return rc;
        }

        /* A name that no theme of this firmware has is no error: it changes nothing. */
        nvc_letters_store_loaded(buf, MIN((size_t)rc, len));
        return 0;
    }

    return -ENOENT;
}

SETTINGS_STATIC_HANDLER_DEFINE(nvc_letters, "nvc_letters", NULL, nvc_letters_settings_set, NULL,
                               NULL);

void nvc_letters_store_changed(void) {
    /* Wait until the owner has stopped keeping themes, then write once: the last name. */
    k_work_reschedule(&nvc_letters_save_work, NVC_LETTERS_SAVE_DELAY);
}

#else /* IS_ENABLED(CONFIG_SETTINGS) */

void nvc_letters_store_changed(void) {}

#endif /* IS_ENABLED(CONFIG_SETTINGS) */
