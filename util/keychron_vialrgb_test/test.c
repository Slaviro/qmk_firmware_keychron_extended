// SPDX-License-Identifier: GPL-2.0-or-later
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "hardware_id.h"
#include "raw_hid.h"
#include "rgb_matrix.h"
#include "timer.h"
#if defined(LK_WIRELESS_ENABLE) || defined(KC_BLUETOOTH_ENABLE)
#    include "transport.h"
#endif
#include "usb_device_state.h"

#define __ NO_LED
#include "led_config.inc"
#undef __

#if defined(LK_WIRELESS_ENABLE) || defined(KC_BLUETOOTH_ENABLE)
static transport_t transport = TRANSPORT_USB;

transport_t get_transport(void) {
    return transport;
}
#endif
static usb_configure_state_t usb_state = USB_DEVICE_STATE_CONFIGURED;
static uint32_t              now;
static rgb_t                 output[RGB_MATRIX_LED_COUNT];
static uint8_t               report[RAW_EPSIZE];

hardware_id_t get_hardware_id(void) {
    return (hardware_id_t){{1, 2, 3, 4}};
}

usb_configure_state_t usb_device_state_get_configure_state(void) {
    return usb_state;
}

uint32_t timer_read32(void) {
    return now;
}

uint32_t timer_elapsed32(uint32_t start) {
    return now - start;
}

hsv_t rgb_matrix_get_hsv(void) {
    return (hsv_t){23, 47, 191};
}

uint8_t rgb_matrix_get_speed(void) {
    return 113;
}

void rgb_matrix_set_color(int index, uint8_t r, uint8_t g, uint8_t b) {
    assert(index >= 0 && index < RGB_MATRIX_LED_COUNT);
    output[index] = (rgb_t){r, g, b};
}

bool keychron_vialrgb_receive(uint8_t src, uint8_t *data, uint8_t length);
bool rgb_matrix_direct_active_kb(void);
void rgb_matrix_direct_render_kb(void);

static void request(uint8_t cmd, uint8_t subcmd) {
    memset(report, 0, sizeof(report));
    report[0] = cmd;
    report[1] = subcmd;
}

static bool send(void) {
    return keychron_vialrgb_receive(RAW_HID_SRC_USB, report, sizeof(report));
}

static void select_mode(uint16_t mode) {
    request(0x07, 0x41);
    report[2] = mode & 0xFF;
    report[3] = mode >> 8;
    assert(send());
    assert(report[0] == 0x07 && report[1] == 0x41);
}

static void pixels(uint16_t first, uint8_t count, uint8_t value) {
    request(0x07, 0x42);
    report[2] = first & 0xFF;
    report[3] = first >> 8;
    report[4] = count;
    for (uint8_t i = 0; i < 9; ++i) {
        report[7 + 3 * i] = value;
    }
}

static void send_frame(uint8_t value) {
    for (uint16_t first = 0; first < RGB_MATRIX_LED_COUNT; first += 9) {
        pixels(first, 9, value);
        assert(send());
        assert(report[0] == 0x07 && report[1] == 0x42);
    }
}

static void test_discovery_and_passthrough(void) {
    request(0xFE, 0);
    assert(!keychron_vialrgb_receive(1, report, sizeof(report)));
    assert(!keychron_vialrgb_receive(RAW_HID_SRC_USB, report, 1));
    assert(send());
    assert(report[0] >= 4 && report[1] == 0 && report[2] == 0 && report[3] == 0 && (report[12] & 1));

    request(0x08, 0x40);
    assert(send());
    assert(report[0] == 0x08 && report[1] == 0x40 && report[2] == 1 && report[3] == 0 && report[4] == 255);

    request(0x08, 0x42);
    assert(send());
    assert(report[2] == 1 && report[3] == 0 && report[4] == 255 && report[5] == 255);
    request(0x08, 0x42);
    report[2] = 1;
    assert(send());
    assert(report[2] == 255 && report[3] == 255);

    request(0x08, 0x43);
    assert(send());
    assert(report[2] == RGB_MATRIX_LED_COUNT && report[3] == 0);

    for (uint8_t led = 0; led < RGB_MATRIX_LED_COUNT; ++led) {
        request(0x08, 0x44);
        report[2] = led;
        assert(send());
        assert(report[2] == g_led_config.point[led].x && report[3] == g_led_config.point[led].y);
        assert(report[4] == g_led_config.flags[led]);
        assert(report[5] < MATRIX_ROWS && report[6] < MATRIX_COLS);
        assert(g_led_config.matrix_co[report[5]][report[6]] == led);
    }
    request(0x08, 0x44);
    report[3] = 1;
    assert(send());
    assert(report[0] == 0xFF);

    request(0x08, 3);
    assert(!send());
    request(0x08, 0);
    report[2] = 0x42; // Ripple uses this value ID on VIA channel 0.
    assert(!send());
    request(0x04, 0);
    assert(!send());
    request(0xA8, 1);
    assert(!send());
}

static void test_frames(void) {
    assert(!rgb_matrix_direct_active_kb());
    select_mode(1);
    assert(!rgb_matrix_direct_active_kb());
    request(0x08, 0x41);
    assert(send());
    assert(report[2] == 1 && report[3] == 0);

    pixels(0, 9, 120);
    assert(send());
    assert(!rgb_matrix_direct_active_kb());
    pixels(18, 9, 120); // A missing batch invalidates this frame.
    assert(send());
    assert(!rgb_matrix_direct_active_kb());

    send_frame(120);
    assert(rgb_matrix_direct_active_kb());
    rgb_matrix_direct_render_kb();
    assert(output[0].r == 120 && output[107].b == 120);

    pixels(0, 9, 0);
    report[6]  = 255; // Saturated black must still turn off the LED.
    report[10] = 33;  // One dim LED next to a black LED.
    assert(send());
    rgb_matrix_direct_render_kb();
    assert(output[0].r == 120);
    for (uint16_t first = 9; first < RGB_MATRIX_LED_COUNT; first += 9) {
        pixels(first, 9, 200);
        assert(send());
    }
    rgb_matrix_direct_render_kb();
    assert(output[0].r == 0 && output[0].g == 0 && output[0].b == 0);
    assert(output[1].r == 33 && output[1].g == 33 && output[1].b == 33);
    assert(output[107].r == 200);

    pixels(104, 9, 60);
    assert(send());
    assert(report[0] == 0xFF);
    pixels(0, 10, 60);
    assert(send());
    assert(report[0] == 0xFF);
    rgb_matrix_direct_render_kb();
    assert(output[107].r == 200);

    select_mode(1);
    send_frame(90);
    now += 2500;
    assert(rgb_matrix_direct_active_kb());
    rgb_matrix_direct_render_kb();
    assert(output[107].r == 90);
}

static void test_stream_returns_to_via(void) {
    select_mode(0);
    select_mode(1);
    now = UINT32_MAX - 2000;
    send_frame(80);
    now += 1050; // Allow for effect playback at 1 FPS.
    send_frame(80); // Effects can send identical frames.
    assert(rgb_matrix_direct_active_kb());

    now += 4000;
    assert(rgb_matrix_direct_active_kb());
    send_frame(100); // A complete frame extends the timeout.
    now += 4999;
    assert(rgb_matrix_direct_active_kb());
    pixels(0, 9, 60);
    assert(send());
    ++now;
    assert(!rgb_matrix_direct_active_kb()); // A partial frame cannot extend the timeout.

    // OpenRGB can restart with frames alone, using the previously selected mode.
    send_frame(120);
    assert(rgb_matrix_direct_active_kb());
    rgb_matrix_direct_render_kb();
    assert(output[107].r == 120);
    now += 5000;
    assert(rgb_matrix_direct_active_kb()); // A single complete update stays visible.
    send_frame(140);
    now += 5000;
    assert(rgb_matrix_direct_active_kb()); // Widely spaced manual updates stay static.
}

static void test_mode_and_usb_lifecycle(void) {
    select_mode(0);
    now += 5000;
    assert(rgb_matrix_direct_active_kb());
    rgb_matrix_direct_render_kb();
    assert(output[0].r == 0 && output[107].b == 0);

    request(0x07, 3);
    assert(!send()); // VIA lighting changes can take back control.
    assert(!rgb_matrix_direct_active_kb());

    select_mode(1);
    send_frame(30);
    extern void keychron_vialrgb_usb_state_change(struct usb_device_state state);
    keychron_vialrgb_usb_state_change((struct usb_device_state){.configure_state = USB_DEVICE_STATE_INIT});
    assert(!rgb_matrix_direct_active_kb());
    send_frame(90);
    assert(!rgb_matrix_direct_active_kb());

#if defined(LK_WIRELESS_ENABLE) || defined(KC_BLUETOOTH_ENABLE)
    select_mode(1);
    send_frame(100);
    assert(rgb_matrix_direct_active_kb());
    transport = TRANSPORT_BLUETOOTH;
    assert(!rgb_matrix_direct_active_kb());
    transport = TRANSPORT_USB;
    assert(!rgb_matrix_direct_active_kb());
#endif
}

int main(void) {
    test_discovery_and_passthrough();
    test_frames();
    test_stream_returns_to_via();
    test_mode_and_usb_lifecycle();
    puts("VialRGB discovery, 108 LED entries, frames, VIA routing, stream timeout and USB lifecycle passed");
    return 0;
}
