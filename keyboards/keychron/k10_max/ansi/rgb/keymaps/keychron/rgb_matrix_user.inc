// Copyright 2026 Vyacheslav Krenev
// SPDX-License-Identifier: GPL-2.0-or-later

// Ripple: a narrow ring travels outwards from every pressed key over a dim
// background, and the pressed key itself stays lit so it remains visible
// while typing fast. Uses the configured hue/saturation/brightness; speed
// sets how fast the ring travels.

#ifdef RGB_MATRIX_KEYREACTIVE_ENABLED
RGB_MATRIX_EFFECT(RIPPLE)

#    ifdef RGB_MATRIX_CUSTOM_EFFECT_IMPLS

#        include "matrix.h"

// Half-width of the ring in LED coordinate units (one key is about 10 units wide).
#        ifndef RIPPLE_RING_HALF_WIDTH
#            define RIPPLE_RING_HALF_WIDTH 8
#        endif
// Distance at which the ring has faded out completely (the keyboard is 224 units wide).
#        ifndef RIPPLE_MAX_RADIUS
#            define RIPPLE_MAX_RADIUS 110
#        endif
// How long the pressed key keeps glowing after the press, in milliseconds.
#        ifndef RIPPLE_KEY_FADE_MS
#            define RIPPLE_KEY_FADE_MS 450
#        endif
// Background brightness as a fraction of the configured brightness (x / 255, 0 = dark).
#        ifndef RIPPLE_BACKGROUND_SCALE
#            define RIPPLE_BACKGROUND_SCALE 28
#        endif
// Ring travel time divider: larger is slower at the same speed setting.
#        ifndef RIPPLE_TIME_DIV
#            define RIPPLE_TIME_DIV 2
#        endif

static bool RIPPLE(effect_params_t* params) {
    RGB_MATRIX_USE_LIMITS(led_min, led_max);

    const uint8_t count = g_last_hit_tracker.count;

    // Per-hit ring radius and ring strength, computed once per call.
    uint16_t radius[LED_HITS_TO_REMEMBER];
    uint8_t  strength[LED_HITS_TO_REMEMBER];
    uint8_t  glow[LED_HITS_TO_REMEMBER];
    for (uint8_t j = 0; j < count; j++) {
        uint16_t tick = g_last_hit_tracker.tick[j];
        radius[j]     = scale16by8(tick, qadd8(rgb_matrix_config.speed, 1)) / RIPPLE_TIME_DIV;
        strength[j]   = radius[j] < RIPPLE_MAX_RADIUS ? 255 - (uint8_t)((uint32_t)radius[j] * 255 / RIPPLE_MAX_RADIUS) : 0;
        glow[j]       = tick < RIPPLE_KEY_FADE_MS ? 255 - (uint8_t)((uint32_t)tick * 255 / RIPPLE_KEY_FADE_MS) : 0;
    }

    // Keys that are physically held right now.
    uint8_t held[(RGB_MATRIX_LED_COUNT + 7) / 8] = {0};
    for (uint8_t row = 0; row < MATRIX_ROWS; row++) {
        const matrix_row_t pressed = matrix_get_row(row);
        for (uint8_t col = 0; col < MATRIX_COLS; col++) {
            uint8_t led = g_led_config.matrix_co[row][col];
            if (led != NO_LED && (pressed & ((matrix_row_t)1 << col))) {
                held[led / 8] |= 1 << (led % 8);
            }
        }
    }

    const uint8_t background = scale8(rgb_matrix_config.hsv.v, RIPPLE_BACKGROUND_SCALE);

    for (uint8_t i = led_min; i < led_max; i++) {
        RGB_MATRIX_TEST_LED_FLAGS();

        uint8_t ring = 0;
        uint8_t key  = (held[i / 8] & (1 << (i % 8))) ? 255 : 0;

        for (uint8_t j = 0; j < count; j++) {
            if (g_last_hit_tracker.index[j] == i && glow[j] > key) {
                key = glow[j];
            }
            if (strength[j] == 0) continue;

            int16_t dx    = g_led_config.point[i].x - g_last_hit_tracker.x[j];
            int16_t dy    = g_led_config.point[i].y - g_last_hit_tracker.y[j];
            int16_t dist  = sqrt16(dx * dx + dy * dy);
            int16_t delta = dist - (int16_t)radius[j];
            if (delta < 0) delta = -delta;
            if (delta < RIPPLE_RING_HALF_WIDTH) {
                uint8_t level = (uint16_t)strength[j] * (RIPPLE_RING_HALF_WIDTH - delta) / RIPPLE_RING_HALF_WIDTH;
                if (level > ring) ring = level;
            }
        }

        hsv_t hsv = rgb_matrix_config.hsv;
        uint8_t v = scale8(ring, rgb_matrix_config.hsv.v);
        if (v < background) v = background;
        if (key) {
            // The pressed key turns white at full brightness and fades back into the ring colour.
            uint8_t key_v = scale8(key, rgb_matrix_config.hsv.v);
            if (key_v > v) v = key_v;
            hsv.s = scale8(hsv.s, 255 - key);
        }
        hsv.v = v;

        rgb_t rgb = rgb_matrix_hsv_to_rgb(hsv);
        rgb_matrix_set_color(i, rgb.r, rgb.g, rgb.b);
    }

    return rgb_matrix_check_finished_leds(led_max);
}

#    endif // RGB_MATRIX_CUSTOM_EFFECT_IMPLS
#endif     // RGB_MATRIX_KEYREACTIVE_ENABLED
