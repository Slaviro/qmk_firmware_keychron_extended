// Copyright 2026 Vyacheslav Krenev
// SPDX-License-Identifier: GPL-2.0-or-later

// Ripple lighting effects. Enable them for a board with RIPPLE_ENABLE = yes in
// its rules.mk; the board needs KEYCHRON_RGB_ENABLE and at least one built-in
// reactive effect (that is what turns on key press tracking).
//
// There are two effects, Ripple Linear and Ripple Round. They are the same
// effect with two sets of wave shapes, and each has a complete set of settings
// of its own.

#pragma once

#include <stdint.h>
#include <stdbool.h>

enum ripple_effect_id {
    RIPPLE_LINEAR = 0,
    RIPPLE_ROUND,
    RIPPLE_EFFECT_COUNT
};

enum ripple_colour_mode {
    RIPPLE_COLOUR_FIXED = 0, // every wave has the colour stored in hue/sat
    RIPPLE_COLOUR_RANDOM,    // every wave gets one random colour
    RIPPLE_COLOUR_RAINBOW,   // every wave carries a rainbow across its width
    RIPPLE_COLOUR_MODE_COUNT
};

// The shape of a wave. The numbers are stored: add new shapes at the end.
enum ripple_shape {
    RIPPLE_SHAPE_CIRCLE = 0, // Round
    RIPPLE_SHAPE_SQUARE,     // Round
    RIPPLE_SHAPE_DIAMOND,    // Round
    RIPPLE_SHAPE_CROSS,      // Linear: along the row and the column of the pressed key
    RIPPLE_SHAPE_COLUMNS,    // Linear: whole columns, moving left and right
    RIPPLE_SHAPE_ROW,        // Linear: along the row of the pressed key only
    RIPPLE_SHAPE_STAR,       // Linear: the cross and both diagonals
    RIPPLE_SHAPE_SLASH,      // Linear: slanted lines "/" moving left and right
    RIPPLE_SHAPE_BACKSLASH,  // Linear: slanted lines "\" moving left and right
    RIPPLE_SHAPE_ELLIPSE,    // Round: a circle stretched sideways, so that it gets to the top and bottom rows about when it gets to the sides
    RIPPLE_SHAPE_SPIRAL,     // Round: a spiral arm unwinding from the pressed key
    RIPPLE_SHAPE_RADAR,      // Round: a beam making one turn around the pressed key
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
    // These two share a byte, like the outline widths below: one set of settings sits in a
    // block that cannot grow without resetting everything the keyboard stores.
    uint8_t colour_mode : 4; // enum ripple_colour_mode
    uint8_t shape : 4;       // enum ripple_shape; one of the shapes of the effect these settings belong to
    uint8_t hue;            // wave colour for RIPPLE_COLOUR_FIXED
    uint8_t sat;
    uint8_t delay;          // minimum time between two waves, in units of 10 ms
    uint8_t outline;        // how dark the rim around a wave is: 0 = no rim, 255 = keys in the rim are off
    // Width of the rim in keys, 0..RIPPLE_OUTLINE_WIDTH_MAX, ahead of the wave and behind it.
    uint8_t outline_lead : 4;
    uint8_t outline_trail : 4;
} ripple_config_t;

_Static_assert(sizeof(ripple_config_t) == 9, "ripple_config_t is stored as 9 bytes");
_Static_assert(RIPPLE_SHAPE_COUNT <= 16, "the shape is stored in four bits");

extern ripple_config_t ripple_configs[RIPPLE_EFFECT_COUNT];

// Settings that belong to one shape. They are stored apart from the settings above.
#define RIPPLE_SPIRAL_TURNS_MIN 1
#define RIPPLE_SPIRAL_TURNS_MAX 4
typedef struct {
    uint8_t spiral_turns; // how many turns of the spiral's arm are lit behind its tip; each one lights a key once
} ripple_shape_config_t;

extern ripple_shape_config_t ripple_shape_config;

bool    ripple_shape_belongs(uint8_t effect, uint8_t shape); // is this one of the effect's shapes?
uint8_t ripple_default_shape(uint8_t effect);
void    ripple_config_defaults(uint8_t effect); // fill the effect's settings with the defaults
void    ripple_config_sanitize(uint8_t effect); // clamp the effect's settings to the valid ranges
void    ripple_shape_config_defaults(void);
void    ripple_shape_config_sanitize(void);
