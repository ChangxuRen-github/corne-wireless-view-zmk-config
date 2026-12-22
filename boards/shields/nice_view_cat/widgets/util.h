/*
 *
 * Copyright (c) 2025 The ZMK Contributors
 * SPDX-License-Identifier: MIT
 *
 */

#include <lvgl.h>
#include <zmk/endpoints.h>

#define CANVAS_SIZE 68

/*
 * What is seen on the panel. Zephyr's glue for this display (lvgl_display_mono.c) shows the
 * colour that LVGL calls black as a white pixel and LVGL's white as a black one, so the names
 * are crossed on purpose.
 */
#define SEEN_WHITE lv_color_black()
#define SEEN_BLACK lv_color_white()

/* The strip at the top of both screens, with the battery and the connection sign. */
#define STRIP_BACKGROUND (IS_ENABLED(CONFIG_NICE_VIEW_CAT_LIGHT_STRIP) ? SEEN_WHITE : SEEN_BLACK)
#define STRIP_FOREGROUND (IS_ENABLED(CONFIG_NICE_VIEW_CAT_LIGHT_STRIP) ? SEEN_BLACK : SEEN_WHITE)

struct status_state {
    uint8_t battery;
    bool charging;
#if !IS_ENABLED(CONFIG_ZMK_SPLIT) || IS_ENABLED(CONFIG_ZMK_SPLIT_ROLE_CENTRAL)
    struct zmk_endpoint_instance selected_endpoint;
    int active_profile_index;
    bool active_profile_connected;
    bool active_profile_bonded;
    uint8_t layer_index;
    const char *layer_label;
    uint8_t wpm;
    uint8_t hour; /* 0 to 23, from the keyboard's own clock */
#else
    bool connected;
#endif
};

struct battery_status_state {
    uint8_t level;
#if IS_ENABLED(CONFIG_USB_DEVICE_STACK)
    bool usb_present;
#endif
};

void rotate_canvas(lv_obj_t *canvas, lv_color_t cbuf[]);
void draw_battery(lv_obj_t *canvas, const struct status_state *state);
void init_label_dsc(lv_draw_label_dsc_t *label_dsc, lv_color_t color, const lv_font_t *font,
                    lv_text_align_t align);
void init_rect_dsc(lv_draw_rect_dsc_t *rect_dsc, lv_color_t bg_color);
