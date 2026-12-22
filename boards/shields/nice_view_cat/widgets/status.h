/*
 *
 * Copyright (c) 2023 The ZMK Contributors
 * SPDX-License-Identifier: MIT
 *
 */

#pragma once

#include <lvgl.h>
#include <zephyr/kernel.h>
#include "util.h"

struct zmk_widget_status {
    sys_snode_t node;
    lv_obj_t *obj;
    lv_color_t cbuf[CANVAS_SIZE * CANVAS_SIZE];
    lv_color_t cbuf2[CANVAS_SIZE * CANVAS_SIZE];
    lv_color_t cbuf3[CANVAS_SIZE * CANVAS_SIZE];
    struct status_state state;
    uint8_t art;                /* which cat of cat_arts[] is shown */
    lv_obj_t *cat;              /* the cat: a picture on top of the middle block */
    lv_timer_t *cat_rest_timer; /* lets the cat rest when no key has come for a while */
    uint32_t cat_last_key;      /* LVGL tick of the last key press */
    uint32_t cat_last_swap;     /* LVGL tick of the last change of the cat picture */
    bool cat_resting;
    bool cat_swap_due; /* a key came too early for the next picture: the timer shows it */
    bool cat_step;     /* which of the two typing pictures is shown */
    bool cat_hyper;    /* typing very fast: use the two hyper pictures */
};

int zmk_widget_status_init(struct zmk_widget_status *widget, lv_obj_t *parent);
lv_obj_t *zmk_widget_status_obj(struct zmk_widget_status *widget);
