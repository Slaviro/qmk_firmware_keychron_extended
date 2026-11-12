/* Copyright 2024 ~ 2026 @ Keychron (https://www.keychron.com)
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <http://www.gnu.org/licenses/>.
 */

#include QMK_KEYBOARD_H
#include "keychron_common.h"
#include "ripple.h"
#include "transport.h"
#include "wireless.h"
#include "indicator.h"

// ---------------------------------------------------------------------------
// Ripple effect settings: defaults, storage and the VIA custom channel.
// ---------------------------------------------------------------------------

ripple_config_t ripple_config;

static void ripple_config_sanitize(void) {
    if (ripple_config.width < RIPPLE_WIDTH_MIN) ripple_config.width = RIPPLE_WIDTH_MIN;
    if (ripple_config.width > RIPPLE_WIDTH_MAX) ripple_config.width = RIPPLE_WIDTH_MAX;
    if (ripple_config.colour_mode >= RIPPLE_COLOUR_MODE_COUNT) ripple_config.colour_mode = RIPPLE_COLOUR_RANDOM;
    if (ripple_config.delay > RIPPLE_DELAY_MAX) ripple_config.delay = RIPPLE_DELAY_MAX;
}

static void ripple_config_defaults(void) {
    ripple_config.version        = RIPPLE_CONFIG_VERSION;
    ripple_config.background_val = 255;
    ripple_config.effect_val     = 255;
    ripple_config.width          = 3;
    ripple_config.colour_mode    = RIPPLE_COLOUR_RANDOM;
    ripple_config.hue            = 0;
    ripple_config.sat            = 255;
    ripple_config.delay          = 0;
}

void ripple_config_save(void) {
    via_update_custom_config(&ripple_config, 0, sizeof(ripple_config));
}

void ripple_config_load(void) {
    via_read_custom_config(&ripple_config, 0, sizeof(ripple_config));
    if (ripple_config.version != RIPPLE_CONFIG_VERSION) {
        ripple_config_defaults();
        ripple_config_save();
    }
    ripple_config_sanitize();
}

// ---------------------------------------------------------------------------
// Backlight idle timeout: one value for cable, Bluetooth and 2.4 GHz.
// ---------------------------------------------------------------------------

#define IDLE_CONFIG_VERSION 0xB1
#define IDLE_CONFIG_OFFSET sizeof(ripple_config_t)
#define BACKLIGHT_TIMEOUT_DEFAULT_MIN 20
#define BACKLIGHT_TIMEOUT_MAX_MIN 60

// VIA value ID on id_custom_channel (1..6 are the Ripple settings, see ripple.h).
#define id_backlight_timeout 7

typedef struct {
    uint8_t version;
    uint8_t backlight_timeout_min; // minutes without a key press before the backlight turns off; 0 = never
} idle_config_t;

_Static_assert(sizeof(ripple_config_t) + sizeof(idle_config_t) <= VIA_EEPROM_CUSTOM_CONFIG_SIZE, "settings do not fit VIA_EEPROM_CUSTOM_CONFIG_SIZE");

static idle_config_t idle_config;

static uint32_t backlight_timeout_ms(void) {
    return idle_config.backlight_timeout_min ? idle_config.backlight_timeout_min * 60000UL : UINT32_MAX;
}

// The Keychron code asks these two hooks for the idle timeout: in cable mode and while a
// wireless host is connected. Both now return the same setting.
uint32_t usb_backlight_timeout_ms(void) {
    return backlight_timeout_ms();
}

uint32_t connected_backlight_timeout_ms(void) {
    return backlight_timeout_ms();
}

// Make a changed setting take effect at once, in the states where the idle timeout is the one in force.
static void backlight_timeout_apply(void) {
    if (get_transport() == TRANSPORT_USB || ((get_transport() & TRANSPORT_WIRELESS) && wireless_get_state() == WT_CONNECTED)) {
        indicator_set_backlit_timeout(backlight_timeout_ms());
    }
}

static void idle_config_save(void) {
    via_update_custom_config(&idle_config, IDLE_CONFIG_OFFSET, sizeof(idle_config));
}

static void idle_config_load(void) {
    via_read_custom_config(&idle_config, IDLE_CONFIG_OFFSET, sizeof(idle_config));
    if (idle_config.version != IDLE_CONFIG_VERSION) {
        idle_config.version               = IDLE_CONFIG_VERSION;
        idle_config.backlight_timeout_min = BACKLIGHT_TIMEOUT_DEFAULT_MIN;
        idle_config_save();
    }
    if (idle_config.backlight_timeout_min > BACKLIGHT_TIMEOUT_MAX_MIN) idle_config.backlight_timeout_min = BACKLIGHT_TIMEOUT_MAX_MIN;
}

// ---------------------------------------------------------------------------
// Guard against a changed storage layout.
//
// VIA keeps its keymap right after the custom config area and trusts it whenever the firmware
// build *date* matches. If VIA_EEPROM_CUSTOM_CONFIG_SIZE changes between two builds made on the
// same day, the stored keymap would be read at shifted addresses and every key would be wrong.
// A marker in the last byte of the area detects that and makes VIA rebuild its storage.
// ---------------------------------------------------------------------------

#define STORAGE_MARK_OFFSET (VIA_EEPROM_CUSTOM_CONFIG_SIZE - 1)
#define STORAGE_MARK ((uint8_t)(0xA5 ^ VIA_EEPROM_CUSTOM_CONFIG_SIZE))

_Static_assert(sizeof(ripple_config_t) + sizeof(idle_config_t) <= STORAGE_MARK_OFFSET, "settings overlap the storage marker");

// Called by via_init() before it checks whether the stored data is valid.
void via_init_kb(void) {
    uint8_t mark = 0;
    via_read_custom_config(&mark, STORAGE_MARK_OFFSET, sizeof(mark));
    if (mark != STORAGE_MARK) {
        via_eeprom_set_valid(false); // via_init() then resets the keymap, macros and layout options
        mark = STORAGE_MARK;
        via_update_custom_config(&mark, STORAGE_MARK_OFFSET, sizeof(mark));
    }
}

void keyboard_post_init_user(void) {
    ripple_config_load();
    idle_config_load();
}

// VIA sends: data = [ command_id, channel_id, value_id, value_data... ]
void via_custom_value_command_kb(uint8_t *data, uint8_t length) {
    uint8_t *command_id = &data[0];
    uint8_t  channel_id = data[1];
    uint8_t  value_id   = data[2];
    uint8_t *value      = &data[3];

    if (channel_id != id_custom_channel) {
        *command_id = id_unhandled;
        return;
    }

    switch (*command_id) {
        case id_custom_set_value:
            switch (value_id) {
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
                    ripple_config.colour_mode = value[0];
                    break;
                case id_ripple_colour:
                    ripple_config.hue = value[0];
                    ripple_config.sat = value[1];
                    break;
                case id_ripple_delay:
                    ripple_config.delay = value[0];
                    break;
                case id_backlight_timeout:
                    idle_config.backlight_timeout_min = value[0] > BACKLIGHT_TIMEOUT_MAX_MIN ? BACKLIGHT_TIMEOUT_MAX_MIN : value[0];
                    backlight_timeout_apply();
                    break;
                default:
                    *command_id = id_unhandled;
                    return;
            }
            ripple_config_sanitize();
            break;

        case id_custom_get_value:
            switch (value_id) {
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
                case id_ripple_colour:
                    value[0] = ripple_config.hue;
                    value[1] = ripple_config.sat;
                    break;
                case id_ripple_delay:
                    value[0] = ripple_config.delay;
                    break;
                case id_backlight_timeout:
                    value[0] = idle_config.backlight_timeout_min;
                    break;
                default:
                    *command_id = id_unhandled;
                    return;
            }
            break;

        case id_custom_save:
            ripple_config_save();
            idle_config_save();
            break;

        default:
            *command_id = id_unhandled;
            break;
    }
}

enum layers {
    MAC_BASE,
    MAC_FN,
    WIN_BASE,
    WIN_FN,
};

#define FN_MAC MO(MAC_FN)
#define FN_WIN MO(WIN_FN)

// clang-format off
const uint16_t PROGMEM keymaps[][MATRIX_ROWS][MATRIX_COLS] = {
    [MAC_BASE] = LAYOUT_ansi_108(
        KC_ESC,             KC_BRID,  KC_BRIU,  KC_MCTRL, KC_LNPAD, UG_VALD,  UG_VALU,  KC_MPRV,  KC_MPLY,  KC_MNXT,  KC_MUTE,  KC_VOLD,  KC_VOLU,  KC_SNAP,  KC_SIRI,  UG_NEXT,  KC_F13,   KC_F14,   KC_F15,   KC_F16,
        KC_GRV,   KC_1,     KC_2,     KC_3,     KC_4,     KC_5,     KC_6,     KC_7,     KC_8,     KC_9,     KC_0,     KC_MINS,  KC_EQL,   KC_BSPC,  KC_INS,   KC_HOME,  KC_PGUP,  KC_NUM,   KC_PSLS,  KC_PAST,  KC_PMNS,
        KC_TAB,   KC_Q,     KC_W,     KC_E,     KC_R,     KC_T,     KC_Y,     KC_U,     KC_I,     KC_O,     KC_P,     KC_LBRC,  KC_RBRC,  KC_BSLS,  KC_DEL,   KC_END,   KC_PGDN,  KC_P7,    KC_P8,    KC_P9,
        KC_CAPS,  KC_A,     KC_S,     KC_D,     KC_F,     KC_G,     KC_H,     KC_J,     KC_K,     KC_L,     KC_SCLN,  KC_QUOT,            KC_ENT,                                 KC_P4,    KC_P5,    KC_P6,    KC_PPLS,
        KC_LSFT,            KC_Z,     KC_X,     KC_C,     KC_V,     KC_B,     KC_N,     KC_M,     KC_COMM,  KC_DOT,   KC_SLSH,            KC_RSFT,            KC_UP,              KC_P1,    KC_P2,    KC_P3,
        KC_LCTL,  KC_LOPTN, KC_LCMMD,                               KC_SPC,                                 KC_RCMMD, KC_ROPTN, FN_MAC,   KC_RCTL,  KC_LEFT,  KC_DOWN,  KC_RGHT,  KC_P0,              KC_PDOT,  KC_PENT),

    [MAC_FN] = LAYOUT_ansi_108(
        _______,            KC_F1,    KC_F2,    KC_F3,    KC_F4,    KC_F5,    KC_F6,    KC_F7,    KC_F8,    KC_F9,    KC_F10,   KC_F11,   KC_F12,   _______,  _______,  UG_TOGG,  _______,  _______,  _______,  _______,
        _______,  BT_HST1,  BT_HST2,  BT_HST3,  P2P4G,    _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,
        UG_TOGG,  UG_NEXT,  UG_VALU,  UG_HUEU,  UG_SATU,  UG_SPDU,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,
        _______,  UG_PREV,  UG_VALD,  UG_HUED,  UG_SATD,  UG_SPDD,  _______,  _______,  _______,  _______,  _______,  _______,            _______,                                _______,  _______,  _______,  _______,
        _______,            _______,  _______,  _______,  _______,  BAT_LVL,  _______,  _______,  _______,  _______,  _______,            _______,            _______,            _______,  _______,  _______,
        _______,  _______,  _______,                                _______,                                _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,            _______,  _______),

    [WIN_BASE] = LAYOUT_ansi_108(
        KC_ESC,             KC_F1,    KC_F2,    KC_F3,    KC_F4,    KC_F5,    KC_F6,    KC_F7,    KC_F8,    KC_F9,    KC_F10,   KC_F11,   KC_F12,   KC_PSCR,  KC_CTANA, UG_NEXT,  _______,  _______,  _______,  _______,
        KC_GRV,   KC_1,     KC_2,     KC_3,     KC_4,     KC_5,     KC_6,     KC_7,     KC_8,     KC_9,     KC_0,     KC_MINS,  KC_EQL,   KC_BSPC,  KC_INS,   KC_HOME,  KC_PGUP,  KC_NUM,   KC_PSLS,  KC_PAST,  KC_PMNS,
        KC_TAB,   KC_Q,     KC_W,     KC_E,     KC_R,     KC_T,     KC_Y,     KC_U,     KC_I,     KC_O,     KC_P,     KC_LBRC,  KC_RBRC,  KC_BSLS,  KC_DEL,   KC_END,   KC_PGDN,  KC_P7,    KC_P8,    KC_P9,
        KC_CAPS,  KC_A,     KC_S,     KC_D,     KC_F,     KC_G,     KC_H,     KC_J,     KC_K,     KC_L,     KC_SCLN,  KC_QUOT,            KC_ENT,                                 KC_P4,    KC_P5,    KC_P6,    KC_PPLS,
        KC_LSFT,            KC_Z,     KC_X,     KC_C,     KC_V,     KC_B,     KC_N,     KC_M,     KC_COMM,  KC_DOT,   KC_SLSH,            KC_RSFT,            KC_UP,              KC_P1,    KC_P2,    KC_P3,
        KC_LCTL,  KC_LWIN,  KC_LALT,                                KC_SPC,                                 KC_RALT,  KC_RWIN,  FN_WIN,   KC_RCTL,  KC_LEFT,  KC_DOWN,  KC_RGHT,  KC_P0,              KC_PDOT,  KC_PENT),

    [WIN_FN] = LAYOUT_ansi_108(
        _______,            KC_BRID,  KC_BRIU,  KC_TASK,  KC_FILE,  UG_VALD,  UG_VALU,  KC_MPRV,  KC_MPLY,  KC_MNXT,  KC_MUTE,  KC_VOLD,  KC_VOLU,  _______,  _______,  UG_TOGG,  _______,  _______,  _______,  _______,
        _______,  BT_HST1,  BT_HST2,  BT_HST3,  P2P4G,    _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,
        UG_TOGG,  UG_NEXT,  UG_VALU,  UG_HUEU,  UG_SATU,  UG_SPDU,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,
        _______,  UG_PREV,  UG_VALD,  UG_HUED,  UG_SATD,  UG_SPDD,  _______,  _______,  _______,  _______,  _______,  _______,            _______,                                _______,  _______,  _______,  _______,
        _______,            _______,  _______,  _______,  _______,  BAT_LVL,  _______,  _______,  _______,  _______,  _______,            _______,            _______,            _______,  _______,  _______,
        _______,  _______,  _______,                                _______,                                _______,  _______,  _______,  _______,  _______,  _______,  _______,  _______,            _______,  _______)
};
