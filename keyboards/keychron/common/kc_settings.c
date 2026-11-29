// Copyright 2026 Vyacheslav Krenev
// SPDX-License-Identifier: GPL-2.0-or-later

#include "quantum.h"
#include "eeprom.h"
#if defined(EECONFIG_KB_DATA_SIZE) && !defined(EECONFIG_BASE_KC_SETTINGS)
#    error "KC_SETTINGS_ENABLE requires the board's config.h to #include \"eeconfig_kb.h\""
#endif
#include "eeconfig_kb.h"
#include "kc_settings.h"

#ifdef RIPPLE_ENABLE
#    include "rgb_matrix.h"
#    include "ripple.h"
#endif
#ifdef HEATMAP_PLUS_ENABLE
#    include "typing_heatmap_plus.h"
#endif
#ifdef BACKLIGHT_TIMEOUT_ENABLE
#    if defined(LK_WIRELESS_ENABLE) || defined(KC_BLUETOOTH_ENABLE)
#        include "transport.h"
#        include "wireless.h"
#        include "indicator.h"
#    else
#        if !defined(RGB_MATRIX_ENABLE) && !defined(LED_MATRIX_ENABLE)
#            error "BACKLIGHT_TIMEOUT_ENABLE needs RGB_MATRIX_ENABLE or LED_MATRIX_ENABLE"
#        endif
#        ifdef RGB_MATRIX_ENABLE
#            include "rgb_matrix.h"
#        endif
#        ifdef LED_MATRIX_ENABLE
#            include "led_matrix.h"
#        endif
#    endif
#endif
#ifdef VIA_ENABLE
#    include "via.h"
#endif

#define KC_SETTINGS_VERSION 0xC5
// Earlier versions: Ripple had fewer settings, and the timeout followed right after them.
#define KC_SETTINGS_VERSION_C1 0xC1 // before the wave outline
#define KC_C1_RIPPLE_SIZE 7
#define KC_SETTINGS_VERSION_C2 0xC2 // before the outline width
#define KC_C2_RIPPLE_SIZE 8
#define KC_SETTINGS_VERSION_C3 0xC3 // one outline width for both sides; same layout as C4
#define KC_SETTINGS_VERSION_C4 0xC4 // one Ripple effect; same layout as now, where its place is Ripple Round's
#define KC_C4_SHAPE_ROWS 5          // a shape that is gone; the number now means another shape

#define KC_TAIL_VERSION 0xE2
#define KC_TAIL_VERSION_E1 0xE1 // before the settings of single shapes

enum {
    KC_OFFSET_MARK    = 0,
    KC_OFFSET_VERSION = 1,
    KC_OFFSET_RIPPLE  = 2, // 9 bytes: Ripple Round
    KC_OFFSET_TIMEOUT = 11,
};

// Offsets in the tail block, see eeconfig_kc_settings.h.
enum {
    KC_TAIL_OFFSET_VERSION    = 0,
    KC_TAIL_OFFSET_RIPPLE     = 1,  // 9 bytes: Ripple Linear
    KC_TAIL_OFFSET_SHAPES     = 10, // ripple_shape_config_t
    KC_TAIL_OFFSET_RIPPLE_END = 11,
#ifdef HEATMAP_PLUS_ENABLE
    KC_TAIL_OFFSET_HEATMAP_TAG = KC_TAIL_OFFSET_RIPPLE_END,
    KC_TAIL_OFFSET_HEATMAP_HSV = 13,
    KC_TAIL_OFFSET_HEATMAP_MODE = 16,
    KC_TAIL_OFFSET_FREE         = 17,
#else
    KC_TAIL_OFFSET_FREE = KC_TAIL_OFFSET_RIPPLE_END,
#endif
};

#define KC_SETTINGS_ADDR(offset) ((uint8_t *)(uintptr_t)(EECONFIG_BASE_KC_SETTINGS + (offset)))

#ifdef RIPPLE_ENABLE
_Static_assert(sizeof(ripple_config_t) == KC_OFFSET_TIMEOUT - KC_OFFSET_RIPPLE, "ripple_config_t must fit its place in the stored layout");
_Static_assert(sizeof(ripple_config_t) == KC_TAIL_OFFSET_SHAPES - KC_TAIL_OFFSET_RIPPLE, "ripple_config_t must fit its place in the tail block");
_Static_assert(sizeof(ripple_shape_config_t) == KC_TAIL_OFFSET_RIPPLE_END - KC_TAIL_OFFSET_SHAPES, "ripple_shape_config_t must fit its place in the tail block");
#endif
#if defined(RIPPLE_ENABLE) || defined(HEATMAP_PLUS_ENABLE)
#    define KC_TAIL_ADDR(offset) ((uint8_t *)(uintptr_t)(TOTAL_EEPROM_BYTE_COUNT - KC_SETTINGS_TAIL_SIZE + (offset)))
_Static_assert(KC_TAIL_OFFSET_FREE <= KC_SETTINGS_TAIL_SIZE, "Lighting settings must fit in the tail block");
_Static_assert(DYNAMIC_KEYMAP_EEPROM_MAX_ADDR < TOTAL_EEPROM_BYTE_COUNT - KC_SETTINGS_TAIL_SIZE, "VIA's macros must end before the tail block");
#endif

#ifdef HEATMAP_PLUS_ENABLE
// Version 1 stored only the background. Ripple has a separate version at offset zero.
enum { KC_HEATMAP_TAG = 0x48, KC_HEATMAP_VERSION_BACKGROUND = 1, KC_HEATMAP_VERSION = 2 };
_Static_assert(KC_TAIL_OFFSET_HEATMAP_HSV - KC_TAIL_OFFSET_HEATMAP_TAG == 2, "Heatmap tag must fit its place in the tail block");
_Static_assert(sizeof(hsv_t) == KC_TAIL_OFFSET_HEATMAP_MODE - KC_TAIL_OFFSET_HEATMAP_HSV, "Heatmap HSV must fit its place in the tail block");
hsv_t   typing_heatmap_plus_background;
uint8_t typing_heatmap_plus_mode;
#endif

#ifdef BACKLIGHT_TIMEOUT_ENABLE
static uint8_t backlight_timeout_min = BACKLIGHT_TIMEOUT_DEFAULT_MIN;
static void    backlight_timeout_apply_wired(void);
#endif

// ---------------------------------------------------------------------------
// Storage
// ---------------------------------------------------------------------------

static void kc_settings_defaults(void) {
#ifdef HEATMAP_PLUS_ENABLE
    typing_heatmap_plus_background = (hsv_t){0};
    typing_heatmap_plus_mode       = HEATMAP_PLUS_THERMAL;
#endif
#ifdef RIPPLE_ENABLE
    ripple_config_defaults(RIPPLE_LINEAR);
    ripple_config_defaults(RIPPLE_ROUND);
    ripple_shape_config_defaults();
#endif
#ifdef BACKLIGHT_TIMEOUT_ENABLE
    backlight_timeout_min = BACKLIGHT_TIMEOUT_DEFAULT_MIN;
#endif
}

void kc_settings_save(void) {
    eeprom_update_byte(KC_SETTINGS_ADDR(KC_OFFSET_VERSION), KC_SETTINGS_VERSION);
#ifdef RIPPLE_ENABLE
    eeprom_update_block(&ripple_configs[RIPPLE_ROUND], KC_SETTINGS_ADDR(KC_OFFSET_RIPPLE), sizeof(ripple_config_t));
    eeprom_update_byte(KC_TAIL_ADDR(KC_TAIL_OFFSET_VERSION), KC_TAIL_VERSION);
    eeprom_update_block(&ripple_configs[RIPPLE_LINEAR], KC_TAIL_ADDR(KC_TAIL_OFFSET_RIPPLE), sizeof(ripple_config_t));
    eeprom_update_block(&ripple_shape_config, KC_TAIL_ADDR(KC_TAIL_OFFSET_SHAPES), sizeof(ripple_shape_config_t));
#endif
#ifdef BACKLIGHT_TIMEOUT_ENABLE
    eeprom_update_byte(KC_SETTINGS_ADDR(KC_OFFSET_TIMEOUT), backlight_timeout_min);
#endif
#ifdef HEATMAP_PLUS_ENABLE
    eeprom_update_block(&typing_heatmap_plus_background, KC_TAIL_ADDR(KC_TAIL_OFFSET_HEATMAP_HSV), sizeof(typing_heatmap_plus_background));
    eeprom_update_byte(KC_TAIL_ADDR(KC_TAIL_OFFSET_HEATMAP_MODE), typing_heatmap_plus_mode);
    eeprom_update_byte(KC_TAIL_ADDR(KC_TAIL_OFFSET_HEATMAP_TAG), KC_HEATMAP_TAG);
    eeprom_update_byte(KC_TAIL_ADDR(KC_TAIL_OFFSET_HEATMAP_TAG + 1), KC_HEATMAP_VERSION);
#endif
}

void kc_settings_reset(void) {
    kc_settings_defaults();
    kc_settings_save();
#ifdef BACKLIGHT_TIMEOUT_ENABLE
    backlight_timeout_apply_wired();
#endif
}

// Read the main block. Settings that the stored version does not have keep their defaults.
// Ripple's place there is read into Ripple Round's settings as it is stored, unchecked.
static void kc_settings_load(uint8_t ripple_size, uint8_t timeout_offset) {
    (void)ripple_size;
    (void)timeout_offset;
    kc_settings_defaults();
#ifdef RIPPLE_ENABLE
    eeprom_read_block(&ripple_configs[RIPPLE_ROUND], KC_SETTINGS_ADDR(KC_OFFSET_RIPPLE), ripple_size);
#endif
#ifdef BACKLIGHT_TIMEOUT_ENABLE
    backlight_timeout_min = eeprom_read_byte(KC_SETTINGS_ADDR(timeout_offset));
    if (backlight_timeout_min > BACKLIGHT_TIMEOUT_MAX_MIN) backlight_timeout_min = BACKLIGHT_TIMEOUT_MAX_MIN;
#endif
}

#ifdef RIPPLE_ENABLE
// The settings just loaded are those of the one Ripple effect there was before. Both effects
// start out with them; the shape stays with the effect it belongs to and the other effect gets
// its own first shape. If the keyboard was showing that effect, it goes on showing the one that
// has kept the shape.
static void kc_settings_split_ripple(void) {
    const bool shape_is_linear    = ripple_shape_belongs(RIPPLE_LINEAR, ripple_configs[RIPPLE_ROUND].shape);
    ripple_configs[RIPPLE_LINEAR] = ripple_configs[RIPPLE_ROUND];
    ripple_config_sanitize(RIPPLE_LINEAR);
    ripple_config_sanitize(RIPPLE_ROUND);
    // The old effect had the number that Ripple Linear has now.
    if (!shape_is_linear && rgb_matrix_get_mode() == RGB_MATRIX_CUSTOM_RIPPLE_LINEAR) {
        rgb_matrix_mode(RGB_MATRIX_CUSTOM_RIPPLE_ROUND);
    }
}
#endif

void kc_settings_init(void) {
    const uint8_t version = eeprom_read_byte(KC_SETTINGS_ADDR(KC_OFFSET_VERSION));
    switch (version) {
        case KC_SETTINGS_VERSION:
            kc_settings_load(KC_OFFSET_TIMEOUT - KC_OFFSET_RIPPLE, KC_OFFSET_TIMEOUT);
#ifdef HEATMAP_PLUS_ENABLE
            if (eeprom_read_byte(KC_TAIL_ADDR(KC_TAIL_OFFSET_HEATMAP_TAG)) == KC_HEATMAP_TAG) {
                const uint8_t heatmap_version = eeprom_read_byte(KC_TAIL_ADDR(KC_TAIL_OFFSET_HEATMAP_TAG + 1));
                if (heatmap_version == KC_HEATMAP_VERSION_BACKGROUND || heatmap_version == KC_HEATMAP_VERSION) {
                    eeprom_read_block(&typing_heatmap_plus_background, KC_TAIL_ADDR(KC_TAIL_OFFSET_HEATMAP_HSV), sizeof(typing_heatmap_plus_background));
                }
                if (heatmap_version == KC_HEATMAP_VERSION) {
                    const uint8_t mode = eeprom_read_byte(KC_TAIL_ADDR(KC_TAIL_OFFSET_HEATMAP_MODE));
                    if (mode < HEATMAP_PLUS_MODE_COUNT) typing_heatmap_plus_mode = mode;
                }
            }
#endif
#ifdef RIPPLE_ENABLE
            ripple_config_sanitize(RIPPLE_ROUND);
            // What the stored tail block does not have keeps its defaults from kc_settings_load().
            switch (eeprom_read_byte(KC_TAIL_ADDR(KC_TAIL_OFFSET_VERSION))) {
                case KC_TAIL_VERSION:
                    eeprom_read_block(&ripple_shape_config, KC_TAIL_ADDR(KC_TAIL_OFFSET_SHAPES), sizeof(ripple_shape_config_t));
                    ripple_shape_config_sanitize();
                    // fall through
                case KC_TAIL_VERSION_E1:
                    eeprom_read_block(&ripple_configs[RIPPLE_LINEAR], KC_TAIL_ADDR(KC_TAIL_OFFSET_RIPPLE), sizeof(ripple_config_t));
                    ripple_config_sanitize(RIPPLE_LINEAR);
                    break;
                default:
                    // The tail was overwritten, for one by a firmware that keeps macros there.
                    break;
            }
            if (eeprom_read_byte(KC_TAIL_ADDR(KC_TAIL_OFFSET_VERSION)) != KC_TAIL_VERSION) kc_settings_save();
#endif
#ifdef BACKLIGHT_TIMEOUT_ENABLE
            backlight_timeout_apply_wired();
#endif
            return;
        // Carry the settings of an earlier version over to the current layout.
        case KC_SETTINGS_VERSION_C1:
            kc_settings_load(KC_C1_RIPPLE_SIZE, KC_OFFSET_RIPPLE + KC_C1_RIPPLE_SIZE);
            break;
        case KC_SETTINGS_VERSION_C2:
            kc_settings_load(KC_C2_RIPPLE_SIZE, KC_OFFSET_RIPPLE + KC_C2_RIPPLE_SIZE);
            break;
        case KC_SETTINGS_VERSION_C3:
        case KC_SETTINGS_VERSION_C4:
            kc_settings_load(KC_OFFSET_TIMEOUT - KC_OFFSET_RIPPLE, KC_OFFSET_TIMEOUT);
#ifdef RIPPLE_ENABLE
            // C3: the single width sat where the width ahead of the wave is now.
            if (version == KC_SETTINGS_VERSION_C3) ripple_configs[RIPPLE_ROUND].outline_trail = ripple_configs[RIPPLE_ROUND].outline_lead;
            if (ripple_configs[RIPPLE_ROUND].shape == KC_C4_SHAPE_ROWS) ripple_configs[RIPPLE_ROUND].shape = RIPPLE_SHAPE_CIRCLE;
#endif
            break;
        default:
            kc_settings_reset();
            return;
    }
#ifdef RIPPLE_ENABLE
    kc_settings_split_ripple();
#endif
    kc_settings_save();
#ifdef BACKLIGHT_TIMEOUT_ENABLE
    backlight_timeout_apply_wired();
#endif
}

// ---------------------------------------------------------------------------
// Backlight idle timeout: one value for cable, Bluetooth and 2.4 GHz.
// ---------------------------------------------------------------------------

#ifdef BACKLIGHT_TIMEOUT_ENABLE
static uint32_t backlight_timeout_ms(void) {
    return backlight_timeout_min ? backlight_timeout_min * 60000UL : UINT32_MAX;
}

#    if defined(LK_WIRELESS_ENABLE) || defined(KC_BLUETOOTH_ENABLE)
static void backlight_timeout_apply_wired(void) {}

// The wireless code asks these two hooks for the idle timeout: in cable mode and while a
// wireless host is connected. Both return the same setting.
uint32_t usb_backlight_timeout_ms(void) {
    return backlight_timeout_ms();
}

uint32_t connected_backlight_timeout_ms(void) {
    return backlight_timeout_ms();
}

#        ifdef VIA_ENABLE
// Make a changed setting take effect at once, in the states where the idle timeout is the one in force.
static void backlight_timeout_apply(void) {
    if (get_transport() == TRANSPORT_USB || ((get_transport() & TRANSPORT_WIRELESS) && wireless_get_state() == WT_CONNECTED)) {
        indicator_set_backlit_timeout(backlight_timeout_ms());
    }
}
#        endif
#    else
static void backlight_timeout_apply_wired(void) {
    const uint32_t timeout = backlight_timeout_ms();
#        if defined(RGB_MATRIX_ENABLE) && defined(RGB_MATRIX_TIMEOUT) && (RGB_MATRIX_TIMEOUT > 0)
    rgb_matrix_disable_timeout_set(timeout);
    rgb_matrix_disable_time_reset();
#        endif
#        if defined(LED_MATRIX_ENABLE) && defined(LED_MATRIX_TIMEOUT) && (LED_MATRIX_TIMEOUT > 0)
    led_matrix_disable_timeout_set(timeout);
    led_matrix_disable_time_reset();
#        endif
    (void)timeout;
}

#        ifdef VIA_ENABLE
static void backlight_timeout_apply(void) {
    backlight_timeout_apply_wired();
}
#        endif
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

#    ifdef RIPPLE_ENABLE
// The effect a value ID addresses, or RIPPLE_EFFECT_COUNT if it is not a Ripple setting.
static uint8_t kc_settings_ripple_effect(uint8_t value_id) {
    switch (value_id & ~KC_VIA_RIPPLE_VALUE_MASK) {
        case KC_VIA_RIPPLE_LINEAR:
            return RIPPLE_LINEAR;
        case KC_VIA_RIPPLE_ROUND:
            return RIPPLE_ROUND;
        default:
            return RIPPLE_EFFECT_COUNT;
    }
}

static bool kc_settings_set_ripple(uint8_t effect, uint8_t value_id, uint8_t *value) {
    ripple_config_t *config = &ripple_configs[effect];
    switch (value_id) {
        case id_ripple_background_brightness:
            config->background_val = value[0];
            break;
        case id_ripple_effect_brightness:
            config->effect_val = value[0];
            break;
        case id_ripple_width:
            config->width = value[0];
            break;
        case id_ripple_colour_mode:
            config->colour_mode = value[0] < RIPPLE_COLOUR_MODE_COUNT ? value[0] : RIPPLE_COLOUR_RANDOM;
            break;
        case id_ripple_shape:
            config->shape = ripple_shape_belongs(effect, value[0]) ? value[0] : ripple_default_shape(effect);
            break;
        case id_ripple_colour:
            config->hue = value[0];
            config->sat = value[1];
            break;
        case id_ripple_delay:
            config->delay = value[0] >= RIPPLE_DELAY_MAX / RIPPLE_DELAY_VIA_STEP ? RIPPLE_DELAY_MAX : value[0] * RIPPLE_DELAY_VIA_STEP;
            break;
        case id_ripple_outline:
            config->outline = value[0];
            break;
        case id_ripple_outline_lead:
            config->outline_lead = value[0] > RIPPLE_OUTLINE_WIDTH_MAX ? RIPPLE_OUTLINE_WIDTH_MAX : value[0];
            break;
        case id_ripple_outline_trail:
            config->outline_trail = value[0] > RIPPLE_OUTLINE_WIDTH_MAX ? RIPPLE_OUTLINE_WIDTH_MAX : value[0];
            break;
        case id_ripple_spiral_turns:
            if (effect != RIPPLE_ROUND) return false;
            ripple_shape_config.spiral_turns = value[0];
            ripple_shape_config_sanitize();
            break;
        default:
            return false;
    }
    ripple_config_sanitize(effect);
    return true;
}

static bool kc_settings_get_ripple(uint8_t effect, uint8_t value_id, uint8_t *value) {
    const ripple_config_t *config = &ripple_configs[effect];
    switch (value_id) {
        case id_ripple_background_brightness:
            value[0] = config->background_val;
            break;
        case id_ripple_effect_brightness:
            value[0] = config->effect_val;
            break;
        case id_ripple_width:
            value[0] = config->width;
            break;
        case id_ripple_colour_mode:
            value[0] = config->colour_mode;
            break;
        case id_ripple_shape:
            value[0] = config->shape;
            break;
        case id_ripple_colour:
            value[0] = config->hue;
            value[1] = config->sat;
            break;
        case id_ripple_delay:
            value[0] = (config->delay + RIPPLE_DELAY_VIA_STEP / 2) / RIPPLE_DELAY_VIA_STEP;
            break;
        case id_ripple_outline:
            value[0] = config->outline;
            break;
        case id_ripple_outline_lead:
            value[0] = config->outline_lead;
            break;
        case id_ripple_outline_trail:
            value[0] = config->outline_trail;
            break;
        case id_ripple_spiral_turns:
            if (effect != RIPPLE_ROUND) return false;
            value[0] = ripple_shape_config.spiral_turns;
            break;
        default:
            return false;
    }
    return true;
}
#    endif

static bool kc_settings_set(uint8_t value_id, uint8_t *value) {
#    ifdef RIPPLE_ENABLE
    const uint8_t effect = kc_settings_ripple_effect(value_id);
    if (effect < RIPPLE_EFFECT_COUNT) return kc_settings_set_ripple(effect, value_id & KC_VIA_RIPPLE_VALUE_MASK, value);
#    endif
    switch (value_id) {
#    ifdef HEATMAP_PLUS_ENABLE
        case id_heatmap_mode:
            if (value[0] >= HEATMAP_PLUS_MODE_COUNT) return false;
            typing_heatmap_plus_mode = value[0];
            return true;
        case id_heatmap_background_brightness:
            typing_heatmap_plus_background.v = value[0];
            return true;
        case id_heatmap_background_color:
            typing_heatmap_plus_background.h = value[0];
            typing_heatmap_plus_background.s = value[1];
            return true;
#    endif
#    ifdef BACKLIGHT_TIMEOUT_ENABLE
        case id_backlight_timeout:
            backlight_timeout_min = value[0] > BACKLIGHT_TIMEOUT_MAX_MIN ? BACKLIGHT_TIMEOUT_MAX_MIN : value[0];
            backlight_timeout_apply();
            return true;
#    endif
        default:
            return false;
    }
}

static bool kc_settings_get(uint8_t value_id, uint8_t *value) {
#    ifdef RIPPLE_ENABLE
    const uint8_t effect = kc_settings_ripple_effect(value_id);
    if (effect < RIPPLE_EFFECT_COUNT) return kc_settings_get_ripple(effect, value_id & KC_VIA_RIPPLE_VALUE_MASK, value);
#    endif
    switch (value_id) {
#    ifdef HEATMAP_PLUS_ENABLE
        case id_heatmap_mode:
            value[0] = typing_heatmap_plus_mode;
            return true;
        case id_heatmap_background_brightness:
            value[0] = typing_heatmap_plus_background.v;
            return true;
        case id_heatmap_background_color:
            value[0] = typing_heatmap_plus_background.h;
            value[1] = typing_heatmap_plus_background.s;
            return true;
#    endif
#    ifdef BACKLIGHT_TIMEOUT_ENABLE
        case id_backlight_timeout:
            value[0] = backlight_timeout_min;
            return true;
#    endif
        default:
            return false;
    }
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
