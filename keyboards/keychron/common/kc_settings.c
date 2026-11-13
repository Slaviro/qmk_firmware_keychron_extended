// Copyright 2026 Vyacheslav Krenev
// SPDX-License-Identifier: GPL-2.0-or-later

#include "quantum.h"
#include "eeprom.h"
#include "eeconfig_kb.h"
#include "kc_settings.h"

#ifdef RIPPLE_ENABLE
#    include "ripple.h"
#endif
#ifdef BACKLIGHT_TIMEOUT_ENABLE
#    if !defined(LK_WIRELESS_ENABLE) && !defined(KC_BLUETOOTH_ENABLE)
#        error "BACKLIGHT_TIMEOUT_ENABLE needs the Keychron wireless module (wireless.mk or bluetooth.mk)"
#    endif
#    include "transport.h"
#    include "wireless.h"
#    include "indicator.h"
#endif
#ifdef VIA_ENABLE
#    include "via.h"
#endif

#define KC_SETTINGS_VERSION 0xC4
// Earlier versions: Ripple had fewer settings, and the timeout followed right after them.
#define KC_SETTINGS_VERSION_C1 0xC1 // before the wave outline
#define KC_C1_RIPPLE_SIZE 7
#define KC_SETTINGS_VERSION_C2 0xC2 // before the outline width
#define KC_C2_RIPPLE_SIZE 8
#define KC_SETTINGS_VERSION_C3 0xC3 // one outline width for both sides; same layout as now

enum {
    KC_OFFSET_MARK    = 0,
    KC_OFFSET_VERSION = 1,
    KC_OFFSET_RIPPLE  = 2, // 9 bytes
    KC_OFFSET_TIMEOUT = 11,
};

#ifdef RIPPLE_ENABLE
_Static_assert(sizeof(ripple_config_t) == KC_OFFSET_TIMEOUT - KC_OFFSET_RIPPLE, "ripple_config_t must fit its place in the stored layout");
#endif

#define KC_SETTINGS_ADDR(offset) ((uint8_t *)(uintptr_t)(EECONFIG_BASE_KC_SETTINGS + (offset)))

#ifdef BACKLIGHT_TIMEOUT_ENABLE
static uint8_t backlight_timeout_min = BACKLIGHT_TIMEOUT_DEFAULT_MIN;
#endif

// ---------------------------------------------------------------------------
// Storage
// ---------------------------------------------------------------------------

static void kc_settings_defaults(void) {
#ifdef RIPPLE_ENABLE
    ripple_config_defaults();
#endif
#ifdef BACKLIGHT_TIMEOUT_ENABLE
    backlight_timeout_min = BACKLIGHT_TIMEOUT_DEFAULT_MIN;
#endif
}

void kc_settings_save(void) {
    eeprom_update_byte(KC_SETTINGS_ADDR(KC_OFFSET_VERSION), KC_SETTINGS_VERSION);
#ifdef RIPPLE_ENABLE
    eeprom_update_block(&ripple_config, KC_SETTINGS_ADDR(KC_OFFSET_RIPPLE), sizeof(ripple_config));
#endif
#ifdef BACKLIGHT_TIMEOUT_ENABLE
    eeprom_update_byte(KC_SETTINGS_ADDR(KC_OFFSET_TIMEOUT), backlight_timeout_min);
#endif
}

void kc_settings_reset(void) {
    kc_settings_defaults();
    kc_settings_save();
}

// Settings that the stored version does not have keep their defaults.
static void kc_settings_load(uint8_t ripple_size, uint8_t timeout_offset) {
    (void)ripple_size;
    (void)timeout_offset;
    kc_settings_defaults();
#ifdef RIPPLE_ENABLE
    eeprom_read_block(&ripple_config, KC_SETTINGS_ADDR(KC_OFFSET_RIPPLE), ripple_size);
    ripple_config_sanitize();
#endif
#ifdef BACKLIGHT_TIMEOUT_ENABLE
    backlight_timeout_min = eeprom_read_byte(KC_SETTINGS_ADDR(timeout_offset));
    if (backlight_timeout_min > BACKLIGHT_TIMEOUT_MAX_MIN) backlight_timeout_min = BACKLIGHT_TIMEOUT_MAX_MIN;
#endif
}

void kc_settings_init(void) {
    switch (eeprom_read_byte(KC_SETTINGS_ADDR(KC_OFFSET_VERSION))) {
        case KC_SETTINGS_VERSION:
            kc_settings_load(KC_OFFSET_TIMEOUT - KC_OFFSET_RIPPLE, KC_OFFSET_TIMEOUT);
            break;
        // Carry the settings of an earlier version over to the current layout.
        case KC_SETTINGS_VERSION_C1:
            kc_settings_load(KC_C1_RIPPLE_SIZE, KC_OFFSET_RIPPLE + KC_C1_RIPPLE_SIZE);
            kc_settings_save();
            break;
        case KC_SETTINGS_VERSION_C2:
            kc_settings_load(KC_C2_RIPPLE_SIZE, KC_OFFSET_RIPPLE + KC_C2_RIPPLE_SIZE);
            kc_settings_save();
            break;
        case KC_SETTINGS_VERSION_C3:
            kc_settings_load(KC_OFFSET_TIMEOUT - KC_OFFSET_RIPPLE, KC_OFFSET_TIMEOUT);
#ifdef RIPPLE_ENABLE
            // The single width sat where the width ahead of the wave is now.
            ripple_config.outline_trail = ripple_config.outline_lead;
#endif
            kc_settings_save();
            break;
        default:
            kc_settings_reset();
    }
}

// ---------------------------------------------------------------------------
// Backlight idle timeout: one value for cable, Bluetooth and 2.4 GHz.
// ---------------------------------------------------------------------------

#ifdef BACKLIGHT_TIMEOUT_ENABLE
static uint32_t backlight_timeout_ms(void) {
    return backlight_timeout_min ? backlight_timeout_min * 60000UL : UINT32_MAX;
}

// The wireless code asks these two hooks for the idle timeout: in cable mode and while a
// wireless host is connected. Both return the same setting.
uint32_t usb_backlight_timeout_ms(void) {
    return backlight_timeout_ms();
}

uint32_t connected_backlight_timeout_ms(void) {
    return backlight_timeout_ms();
}

#    ifdef VIA_ENABLE
// Make a changed setting take effect at once, in the states where the idle timeout is the one in force.
static void backlight_timeout_apply(void) {
    if (get_transport() == TRANSPORT_USB || ((get_transport() & TRANSPORT_WIRELESS) && wireless_get_state() == WT_CONNECTED)) {
        indicator_set_backlit_timeout(backlight_timeout_ms());
    }
}
#    endif
#endif

// ---------------------------------------------------------------------------
// VIA
// ---------------------------------------------------------------------------

#ifdef VIA_ENABLE

// Guard against a changed storage layout.
//
// VIA keeps its keymap after everything QMK and the keyboard store, and trusts it whenever the
// firmware build *date* matches. If the size of the stored settings changes between two builds
// made on the same day, the keymap would be read at shifted addresses and every key would be
// wrong. A marker that depends on the layout detects that and makes VIA rebuild its storage.
#    define KC_STORAGE_MARK ((uint8_t)(0xA5 ^ ((EECONFIG_KB_DATA_SIZE) & 0xFF) ^ (((EECONFIG_KB_DATA_SIZE) >> 8) & 0xFF) ^ (VIA_EEPROM_CUSTOM_CONFIG_SIZE)))

// Called by via_init() before it checks whether the stored data is valid.
void via_init_kb(void) {
    if (eeprom_read_byte(KC_SETTINGS_ADDR(KC_OFFSET_MARK)) != KC_STORAGE_MARK) {
        via_eeprom_set_valid(false); // via_init() then resets the keymap, macros and layout options
        eeprom_update_byte(KC_SETTINGS_ADDR(KC_OFFSET_MARK), KC_STORAGE_MARK);
    }
}

static bool kc_settings_set(uint8_t value_id, uint8_t *value) {
    switch (value_id) {
#    ifdef RIPPLE_ENABLE
        case id_ripple_background_brightness:
            ripple_config.background_val = value[0];
            break;
        case id_ripple_effect_brightness:
            ripple_config.effect_val = value[0];
            break;
        case id_ripple_width:
            ripple_config.width = value[0];
            break;
        case id_ripple_colour_mode:
            ripple_config.colour_mode = value[0] < RIPPLE_COLOUR_MODE_COUNT ? value[0] : RIPPLE_COLOUR_RANDOM;
            break;
        case id_ripple_shape:
            ripple_config.shape = value[0] < RIPPLE_SHAPE_COUNT ? value[0] : RIPPLE_SHAPE_CIRCLE;
            break;
        case id_ripple_colour:
            ripple_config.hue = value[0];
            ripple_config.sat = value[1];
            break;
        case id_ripple_delay:
            ripple_config.delay = value[0] >= RIPPLE_DELAY_MAX / RIPPLE_DELAY_VIA_STEP ? RIPPLE_DELAY_MAX : value[0] * RIPPLE_DELAY_VIA_STEP;
            break;
        case id_ripple_outline:
            ripple_config.outline = value[0];
            break;
        case id_ripple_outline_lead:
            ripple_config.outline_lead = value[0] > RIPPLE_OUTLINE_WIDTH_MAX ? RIPPLE_OUTLINE_WIDTH_MAX : value[0];
            break;
        case id_ripple_outline_trail:
            ripple_config.outline_trail = value[0] > RIPPLE_OUTLINE_WIDTH_MAX ? RIPPLE_OUTLINE_WIDTH_MAX : value[0];
            break;
#    endif
#    ifdef BACKLIGHT_TIMEOUT_ENABLE
        case id_backlight_timeout:
            backlight_timeout_min = value[0] >BACKLIGHT_TIMEOUT_MAX_MIN ? BACKLIGHT_TIMEOUT_MAX_MIN : value[0];
            backlight_timeout_apply();
            break;
#    endif
        default:
            return false;
    }
#    ifdef RIPPLE_ENABLE
    ripple_config_sanitize();
#    endif
    return true;
}

static bool kc_settings_get(uint8_t value_id, uint8_t *value) {
    switch (value_id) {
#    ifdef RIPPLE_ENABLE
        case id_ripple_background_brightness:
            value[0] = ripple_config.background_val;
            break;
        case id_ripple_effect_brightness:
            value[0] = ripple_config.effect_val;
            break;
        case id_ripple_width:
            value[0] = ripple_config.width;
            break;
        case id_ripple_colour_mode:
            value[0] = ripple_config.colour_mode;
            break;
        case id_ripple_shape:
            value[0] = ripple_config.shape;
            break;
        case id_ripple_colour:
            value[0] = ripple_config.hue;
            value[1] = ripple_config.sat;
            break;
        case id_ripple_delay:
            value[0] = (ripple_config.delay + RIPPLE_DELAY_VIA_STEP / 2) / RIPPLE_DELAY_VIA_STEP;
            break;
        case id_ripple_outline:
            value[0] = ripple_config.outline;
            break;
        case id_ripple_outline_lead:
            value[0] = ripple_config.outline_lead;
            break;
        case id_ripple_outline_trail:
            value[0] = ripple_config.outline_trail;
            break;
#    endif
#    ifdef BACKLIGHT_TIMEOUT_ENABLE
        case id_backlight_timeout:
            value[0] = backlight_timeout_min;
            break;
#    endif
        default:
            return false;
    }
    return true;
}

// VIA sends: data = [ command_id, channel_id, value_id, value_data... ]
void via_custom_value_command_kb(uint8_t *data, uint8_t length) {
    uint8_t *command_id = &data[0];
    bool     handled    = false;

    if (data[1] == id_custom_channel) {
        switch (*command_id) {
            case id_custom_set_value:
                handled = kc_settings_set(data[2], &data[3]);
                break;
            case id_custom_get_value:
                handled = kc_settings_get(data[2], &data[3]);
                break;
            case id_custom_save:
                kc_settings_save();
                handled = true;
                break;
        }
    }
    if (!handled) *command_id = id_unhandled;
}

#endif // VIA_ENABLE
