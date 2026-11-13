// Copyright 2026 Vyacheslav Krenev
// SPDX-License-Identifier: GPL-2.0-or-later

// Ripple lighting effect. Enable it for a board with RIPPLE_ENABLE = yes in
// its rules.mk; the board needs KEYCHRON_RGB_ENABLE and at least one built-in
// reactive effect (that is what turns on key press tracking).

#pragma once

#include <stdint.h>
#include <stdbool.h>

enum ripple_colour_mode {
    RIPPLE_COLOUR_FIXED = 0, // every wave has the colour stored in hue/sat
    RIPPLE_COLOUR_RANDOM,    // every wave gets one random colour
    RIPPLE_COLOUR_RAINBOW,   // every wave carries a rainbow across its width
    RIPPLE_COLOUR_MODE_COUNT
};

// The shape of a wave: which keys are equally far from the pressed key.
enum ripple_shape {
    RIPPLE_SHAPE_CIRCLE = 0,
    RIPPLE_SHAPE_SQUARE,
    RIPPLE_SHAPE_DIAMOND,
    RIPPLE_SHAPE_CROSS,   // only along the row and the column of the pressed key
    RIPPLE_SHAPE_COLUMNS, // whole columns, moving left and right
    RIPPLE_SHAPE_ROWS,    // whole rows, moving up and down
    RIPPLE_SHAPE_COUNT
};

#define RIPPLE_WIDTH_MIN 1
#define RIPPLE_WIDTH_MAX 4
#define RIPPLE_DELAY_MAX 100 // x10 ms, so one second
#define RIPPLE_OUTLINE_WIDTH_MAX 6

// Stored as is (see kc_settings.c): one-byte fields only, new ones are added at the end.
typedef struct {
    uint8_t background_val; // brightness of the background, 0..255
    uint8_t effect_val;     // brightness of the wave, 0..255
    uint8_t width;          // width of the wave in keys, RIPPLE_WIDTH_MIN..RIPPLE_WIDTH_MAX
    // These two share a byte, like the outline widths below: a larger stored size would reset
    // every setting the keyboard keeps.
    uint8_t colour_mode : 4; // enum ripple_colour_mode
    uint8_t shape : 4;       // enum ripple_shape
    uint8_t hue;            // wave colour for RIPPLE_COLOUR_FIXED
    uint8_t sat;
    uint8_t delay;          // minimum time between two waves, in units of 10 ms
    uint8_t outline;        // how dark the rim around a wave is: 0 = no rim, 255 = keys in the rim are off
    // Width of the rim in keys, 0..RIPPLE_OUTLINE_WIDTH_MAX, ahead of the wave and behind it.
    uint8_t outline_lead : 4;
    uint8_t outline_trail : 4;
} ripple_config_t;

_Static_assert(sizeof(ripple_config_t) == 9, "ripple_config_t is stored as 9 bytes");

extern ripple_config_t ripple_config;

void ripple_config_defaults(void); // fill ripple_config with the defaults
void ripple_config_sanitize(void); // clamp ripple_config to the valid ranges
