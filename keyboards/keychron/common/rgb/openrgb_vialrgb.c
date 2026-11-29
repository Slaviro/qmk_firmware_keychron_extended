// SPDX-License-Identifier: GPL-2.0-or-later

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "rgb_matrix.h"
#include "usb_device_state.h"

#ifdef VIA_ENABLE

#    include "hardware_id.h"
#    include "raw_hid.h"
#    include "timer.h"
#    if defined(LK_WIRELESS_ENABLE) || defined(KC_BLUETOOTH_ENABLE)
#        include "transport.h"
#    endif
#    include "via.h"

enum {
    VIAL_PREFIX                    = 0xFE,
    VIAL_GET_KEYBOARD_ID           = 0,
    VIAL_PROTOCOL_VERSION_WITH_RGB = 4,
    VIALRGB_PROTOCOL_VERSION       = 1,
    VIALRGB_GET_INFO               = 0x40,
    VIALRGB_GET_MODE               = 0x41,
    VIALRGB_GET_SUPPORTED          = 0x42,
    VIALRGB_GET_LED_COUNT          = 0x43,
    VIALRGB_GET_LED_INFO           = 0x44,
    VIALRGB_SET_MODE               = 0x41,
    VIALRGB_DIRECT_FASTSET         = 0x42,
    VIALRGB_EFFECT_OFF             = 0,
    VIALRGB_EFFECT_DIRECT          = 1,
    VIALRGB_REPORT_SIZE            = 32,
    VIALRGB_LEDS_PER_PACKET        = (VIALRGB_REPORT_SIZE - 5) / 3,
    VIALRGB_STREAM_FRAME_GAP_MS    = 2000,
    VIALRGB_STREAM_TIMEOUT_MS      = 5000,
};

typedef enum {
    OUTPUT_ONBOARD,
    OUTPUT_DIRECT,
    OUTPUT_OFF,
} output_mode_t;

static output_mode_t output_mode;
static rgb_t         frames[2][RGB_MATRIX_LED_COUNT];
static uint8_t       visible_frame;
static uint16_t      next_led;
static bool          frame_ready;
static bool          stream_active;
static uint32_t      last_frame_at;

static bool usb_configured(void) {
#    if defined(LK_WIRELESS_ENABLE) || defined(KC_BLUETOOTH_ENABLE)
    if (get_transport() != TRANSPORT_USB) {
        return false;
    }
#    endif
    return usb_device_state_get_configure_state() == USB_DEVICE_STATE_CONFIGURED;
}

static void select_output(output_mode_t mode) {
    if (output_mode != mode) {
        output_mode   = mode;
        next_led      = 0;
        frame_ready   = false;
        stream_active = false;
    }
}

void keychron_vialrgb_release(void) {
    select_output(OUTPUT_ONBOARD);
}

void keychron_vialrgb_usb_state_change(struct usb_device_state state) {
    if (state.configure_state != USB_DEVICE_STATE_CONFIGURED) {
        keychron_vialrgb_release();
    }
}

static uint16_t read_u16(const uint8_t *data) {
    return data[0] | ((uint16_t)data[1] << 8);
}

static void write_u16(uint8_t *data, uint16_t value) {
    data[0] = value & 0xFF;
    data[1] = value >> 8;
}

static void get_led_info(uint8_t *data, uint16_t led) {
    data[0] = g_led_config.point[led].x;
    data[1] = g_led_config.point[led].y;
    data[2] = g_led_config.flags[led];
    data[3] = 0xFF;
    data[4] = 0xFF;
    for (uint8_t row = 0; row < MATRIX_ROWS; ++row) {
        for (uint8_t col = 0; col < MATRIX_COLS; ++col) {
            if (g_led_config.matrix_co[row][col] == led) {
                data[3] = row;
                data[4] = col;
                return;
            }
        }
    }
}

static bool get_value(uint8_t *data) {
    uint8_t *args  = &data[2];
    uint16_t index = read_u16(args);
    memset(args, 0, VIALRGB_REPORT_SIZE - 2);

    switch (data[1]) {
        case VIALRGB_GET_INFO:
            write_u16(args, VIALRGB_PROTOCOL_VERSION);
            args[2] = RGB_MATRIX_MAXIMUM_BRIGHTNESS;
            return true;
        case VIALRGB_GET_MODE: {
            hsv_t hsv = rgb_matrix_get_hsv();
            write_u16(args, output_mode == OUTPUT_DIRECT ? VIALRGB_EFFECT_DIRECT : VIALRGB_EFFECT_OFF);
            args[2] = rgb_matrix_get_speed();
            args[3] = hsv.h;
            args[4] = hsv.s;
            args[5] = hsv.v;
            return true;
        }
        case VIALRGB_GET_SUPPORTED:
            memset(args, 0xFF, VIALRGB_REPORT_SIZE - 2);
            if (index < VIALRGB_EFFECT_DIRECT) {
                write_u16(args, VIALRGB_EFFECT_DIRECT);
            }
            return true;
        case VIALRGB_GET_LED_COUNT:
            write_u16(args, RGB_MATRIX_LED_COUNT);
            return true;
        case VIALRGB_GET_LED_INFO:
            if (index >= RGB_MATRIX_LED_COUNT) {
                return false;
            }
            get_led_info(args, index);
            return true;
    }
    return false;
}

static bool receive_pixels(const uint8_t *args) {
    const uint16_t first = read_u16(args);
    const uint8_t  count = args[2];
    if (!count || count > VIALRGB_LEDS_PER_PACKET || first >= RGB_MATRIX_LED_COUNT || count > RGB_MATRIX_LED_COUNT - first) {
        next_led = 0;
        return false;
    }

    // OpenRGB sends all LEDs in order, including when a single key changes.
    // Keep the previous frame visible until its replacement is complete.
    if (output_mode != OUTPUT_DIRECT) {
        return true;
    }
    if (first == 0) {
        next_led = 0;
    }
    if (first != next_led) {
        next_led = 0;
        return true;
    }

    const uint8_t *pixels = &args[3];
    rgb_t         *back   = frames[visible_frame ^ 1];
    for (uint8_t i = 0; i < count; ++i) {
        hsv_t hsv       = {pixels[0], pixels[1], MIN(pixels[2], RGB_MATRIX_MAXIMUM_BRIGHTNESS)};
        back[first + i] = hsv_to_rgb_nocie(hsv);
        pixels += 3;
    }
    next_led = first + count;
    if (next_led == RGB_MATRIX_LED_COUNT) {
        const uint32_t now = timer_read32();
        const uint32_t gap = now - last_frame_at;
        // Two close frames indicate an animation, even if their colors match.
        stream_active = frame_ready && gap < (stream_active ? VIALRGB_STREAM_TIMEOUT_MS : VIALRGB_STREAM_FRAME_GAP_MS);
        last_frame_at = now;
        visible_frame ^= 1;
        frame_ready = true;
        next_led    = 0;
    }
    return true;
}

bool keychron_vialrgb_receive(uint8_t src, uint8_t *data, uint8_t length) {
    if (src != RAW_HID_SRC_USB || length != VIALRGB_REPORT_SIZE || !usb_configured()) {
        return false;
    }

    if (data[0] == VIAL_PREFIX && data[1] == VIAL_GET_KEYBOARD_ID) {
        const hardware_id_t id = get_hardware_id();
        memset(data, 0, VIALRGB_REPORT_SIZE);
        data[0] = VIAL_PROTOCOL_VERSION_WITH_RGB;
        memcpy(&data[4], id.data, 8);
        data[12] = 1; // VialRGB supported.
        return true;
    }

    if (data[0] == id_custom_get_value && data[1] >= VIALRGB_GET_INFO && data[1] <= VIALRGB_GET_LED_INFO) {
        if (!get_value(data)) {
            data[0] = id_unhandled;
        }
        return true;
    }

    if (data[0] != id_custom_set_value) {
        return false;
    }
    switch (data[1]) {
        case VIALRGB_SET_MODE:
            switch (read_u16(&data[2])) {
                case VIALRGB_EFFECT_DIRECT:
                    select_output(OUTPUT_DIRECT);
                    break;
                case VIALRGB_EFFECT_OFF:
                    select_output(OUTPUT_OFF);
                    break;
                default:
                    data[0] = id_unhandled;
                    break;
            }
            return true;
        case VIALRGB_DIRECT_FASTSET:
            if (!receive_pixels(&data[2])) {
                data[0] = id_unhandled;
            }
            // OpenRGB waits for a 32-byte reply to every batch.
            return true;
        case id_qmk_rgb_matrix_channel:
            keychron_vialrgb_release();
            break;
    }
    return false;
}

bool rgb_matrix_direct_active_kb(void) {
    if (output_mode == OUTPUT_ONBOARD) {
        return false;
    }
    if (!usb_configured()) {
        keychron_vialrgb_release();
        return false;
    }

    if (stream_active && timer_elapsed32(last_frame_at) >= VIALRGB_STREAM_TIMEOUT_MS) {
        // OpenRGB can restart the stream without selecting Direct again.
        frame_ready   = false;
        stream_active = false;
        next_led      = 0;
    }

    return output_mode == OUTPUT_OFF || frame_ready;
}

void rgb_matrix_direct_render_kb(void) {
    const rgb_t *frame = frames[visible_frame];
    for (uint8_t led = 0; led < RGB_MATRIX_LED_COUNT; ++led) {
        const rgb_t rgb = output_mode == OUTPUT_OFF ? (rgb_t){0, 0, 0} : frame[led];
        rgb_matrix_set_color(led, rgb.r, rgb.g, rgb.b);
    }
}

#else

void keychron_vialrgb_release(void) {}

void keychron_vialrgb_usb_state_change(struct usb_device_state state) {
    (void)state;
}

bool rgb_matrix_direct_active_kb(void) {
    return false;
}

void rgb_matrix_direct_render_kb(void) {}

#endif // VIA_ENABLE
