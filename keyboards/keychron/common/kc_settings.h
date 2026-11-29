// Copyright 2026 Vyacheslav Krenev
// SPDX-License-Identifier: GPL-2.0-or-later

// Storage and VIA access for optional features that are switched on per board:
//
//   RIPPLE_ENABLE = yes             the Ripple lighting effects (see rgb/ripple.h)
//   BACKLIGHT_TIMEOUT_ENABLE = yes  one backlight idle timeout for cable, Bluetooth and 2.4 GHz
//   HEATMAP_PLUS_ENABLE = yes       Typing Heatmap Plus mode, background brightness and color
//
// The settings live in Keychron's own EEPROM block (see eeconfig_kb.h) and in a second block at
// the end of the EEPROM (see eeconfig_kc_settings.h), so they do not depend on VIA being built
// in. With VIA they are editable as custom values on id_custom_channel.

#pragma once

#include <stdint.h>
#include "eeconfig_kc_settings.h" // the stored layout is described there

// VIA value IDs on id_custom_channel.
enum kc_settings_via_value {
    id_backlight_timeout             = 7,
    id_heatmap_background_brightness = 0x10,
    id_heatmap_background_color      = 0x11,
    id_heatmap_mode                  = 0x12,
};

// A Ripple setting's value ID is one of these added to the base of its effect.
enum kc_settings_ripple_value {
    id_ripple_background_brightness = 1,
    id_ripple_effect_brightness     = 2,
    id_ripple_width                 = 3,
    id_ripple_colour_mode           = 4,
    id_ripple_colour                = 5,
    id_ripple_delay                 = 6,
    id_ripple_outline               = 8,
    id_ripple_outline_lead          = 9,
    id_ripple_outline_trail         = 10,
    id_ripple_shape                 = 11,
    id_ripple_spiral_turns          = 12, // Ripple Round only
};
#define KC_VIA_RIPPLE_LINEAR 0x20
#define KC_VIA_RIPPLE_ROUND 0x40
#define KC_VIA_RIPPLE_VALUE_MASK 0x1F

// VIA edits the delay between waves in steps of 50 ms; it is stored in units of 10 ms.
#define RIPPLE_DELAY_VIA_STEP 5

#define BACKLIGHT_TIMEOUT_DEFAULT_MIN 20
#define BACKLIGHT_TIMEOUT_MAX_MIN 60

void kc_settings_init(void);  // load from EEPROM, falling back to defaults; call once at start-up
void kc_settings_reset(void); // restore defaults and store them
void kc_settings_save(void);
