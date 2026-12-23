/*
 * SPDX-License-Identifier: MIT
 *
 * Key action "&nvc_menu <number>": a key of the menu on the right screen. The number says which
 * key it is (NVC_K_UP ... NVC_K_TAB in nvc_menu_def.h; the keymap holds the same seven numbers).
 * What the key does is decided in nvc_left.c, by the layers that are on and by the menu itself.
 *
 * It runs on the left half for every key, also for the arrows and Enter, which are keys of the
 * right half: the menu lives on the left half. That is what the locality "central" below is for.
 * (The picture key &nvc_art is different on purpose: it runs on the half that has the key.)
 */

#define DT_DRV_COMPAT zmk_behavior_nice_view_cat_menu

#include <zephyr/device.h>
#include <zephyr/logging/log.h>

#include <drivers/behavior.h>

#include <zmk/behavior.h>

#include "nvc_left.h"

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#if DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT)

static int on_keymap_binding_pressed(struct zmk_behavior_binding *binding,
                                     struct zmk_behavior_binding_event event) {
    nvc_menu_key(binding->param1, event.position, event.timestamp);
    return ZMK_BEHAVIOR_OPAQUE;
}

static int on_keymap_binding_released(struct zmk_behavior_binding *binding,
                                      struct zmk_behavior_binding_event event) {
    return ZMK_BEHAVIOR_OPAQUE;
}

static const struct behavior_driver_api behavior_menu_driver_api = {
    .binding_pressed = on_keymap_binding_pressed,
    .binding_released = on_keymap_binding_released,
    .locality = BEHAVIOR_LOCALITY_CENTRAL,
#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
    .get_parameter_metadata = zmk_behavior_get_empty_param_metadata,
#endif // IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
};

#define MENU_INST(n)                                                                               \
    BEHAVIOR_DT_INST_DEFINE(n, NULL, NULL, NULL, NULL, POST_KERNEL,                                \
                            CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &behavior_menu_driver_api);

DT_INST_FOREACH_STATUS_OKAY(MENU_INST)

#endif /* DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT) */
