// Copyright 2026 Vyacheslav Krenev
// SPDX-License-Identifier: GPL-2.0-or-later

// Settings of the Ripple lighting effect. They are edited from VIA (custom
// channel 0) and stored in VIA's custom config area in EEPROM.

#pragma once

#include <stdint.h>

#define RIPPLE_CONFIG_VERSION 0xA1

enum ripple_colour_mode {
    RIPPLE_COLOUR_FIXED = 0, // every wave has the colour stored in hue/sat
    RIPPLE_COLOUR_RANDOM,    // every wave gets one random colour
    RIPPLE_COLOUR_RAINBOW,   // every wave carries a rainbow across its width
    RIPPLE_COLOUR_MODE_COUNT
};

// VIA value IDs on id_custom_channel.
enum ripple_via_value {
    id_ripple_background_brightness = 1,
    id_ripple_effect_brightness     = 2,
    id_ripple_width                 = 3,
    id_ripple_colour_mode           = 4,
    id_ripple_colour                = 5,
    id_ripple_delay                 = 6,
};

#define RIPPLE_WIDTH_MIN 1
#define RIPPLE_WIDTH_MAX 4
#define RIPPLE_DELAY_MAX 100 // x10 ms, so one second

typedef struct {
    uint8_t version;
    uint8_t background_val; // brightness of the background, 0..255
    uint8_t effect_val;     // brightness of the wave, 0..255
    uint8_t width;          // width of the wave in keys, RIPPLE_WIDTH_MIN..RIPPLE_WIDTH_MAX
    uint8_t colour_mode;    // enum ripple_colour_mode
    uint8_t hue;            // wave colour for RIPPLE_COLOUR_FIXED
    uint8_t sat;
    uint8_t delay;          // minimum time between two waves, in units of 10 ms
} ripple_config_t;

_Static_assert(sizeof(ripple_config_t) == 8, "ripple_config_t is stored as 8 bytes at the start of VIA's custom config area");

extern ripple_config_t ripple_config;

void ripple_config_load(void);
void ripple_config_save(void);
