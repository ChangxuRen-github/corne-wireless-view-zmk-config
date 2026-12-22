/*
 * SPDX-License-Identifier: MIT
 *
 * Which picture this half shows. The number is kept in the keyboard's settings storage, so it
 * survives switching off.
 */

#pragma once

#include <stdint.h>

/* The number that was stored (0 when nothing was stored yet). Take it modulo the picture count. */
uint8_t nice_view_cat_art_index(void);

/* Remember a new number. It is written to the storage a few seconds later. */
void nice_view_cat_art_set(uint8_t index);

/* Show the next picture on this half. May be called from any thread. */
void nice_view_cat_next_art(void);
