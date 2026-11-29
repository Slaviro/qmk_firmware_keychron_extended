// SPDX-License-Identifier: GPL-2.0-or-later

#include "quantum.h"
#include "typing_heatmap_plus.h"
#include <lib/lib8tion/lib8tion.h>
#include <string.h>

// RGB Matrix uses this converter for its own effects and lets keyboards override it.
rgb_t rgb_matrix_hsv_to_rgb(hsv_t hsv);

#ifndef RGB_MATRIX_TYPING_HEATMAP_INCREASE_STEP
#    define RGB_MATRIX_TYPING_HEATMAP_INCREASE_STEP 32
#endif
#ifndef RGB_MATRIX_TYPING_HEATMAP_DECREASE_DELAY_MS
#    define RGB_MATRIX_TYPING_HEATMAP_DECREASE_DELAY_MS 25
#endif
#ifndef RGB_MATRIX_TYPING_HEATMAP_SPREAD
#    define RGB_MATRIX_TYPING_HEATMAP_SPREAD 40
#endif
#ifndef RGB_MATRIX_TYPING_HEATMAP_AREA_LIMIT
#    define RGB_MATRIX_TYPING_HEATMAP_AREA_LIMIT 16
#endif

typedef struct {
    uint16_t pressed_at;
    uint8_t  level; // Temperature, or an active press in Random Fade mode.
    uint8_t  hue;
} heatmap_key_t;

static heatmap_key_t keys[MATRIX_ROWS][MATRIX_COLS];
static uint16_t      last_decay;
static uint16_t      last_random_hue = UINT16_MAX;
static uint8_t       active_mode     = UINT8_MAX;

enum { HEATMAP_SPECTRUM_END = 192 };

static void heatmap_prepare(uint16_t now, bool reset) {
    if (reset || active_mode != typing_heatmap_plus_mode) {
        memset(keys, 0, sizeof(keys));
        last_decay      = now;
        last_random_hue = UINT16_MAX;
        active_mode     = typing_heatmap_plus_mode;
    }
}

static uint16_t heatmap_cooling_delay(void) {
    // Thermal uses twice the stock delay at the middle of the speed range.
    const uint16_t percent = 160u - ((uint16_t)rgb_matrix_config.speed * 120u + 127u) / UINT8_MAX;
    const uint16_t scaled  = ((uint32_t)RGB_MATRIX_TYPING_HEATMAP_DECREASE_DELAY_MS * percent + 50u) / 100u;
    return 2u * (scaled ? scaled : 1);
}

static uint16_t classic_fade_duration(void) {
    return 1200u - 3u * rgb_matrix_config.speed;
}

static uint16_t random_fade_duration(uint16_t delay) {
    if (active_mode == HEATMAP_PLUS_RANDOM_FADE_CLASSIC) return classic_fade_duration();
    return MIN((uint32_t)delay * 64u, INT16_MAX);
}

static uint8_t random_fade_progress(uint16_t age, uint16_t duration) {
    return (uint32_t)age * UINT8_MAX / duration;
}

static uint8_t random_fade_hue(uint8_t hue, uint8_t progress, hsv_t background) {
    if (!background.v) return hue;

    const uint8_t clockwise = background.h - hue;
    if (active_mode == HEATMAP_PLUS_RANDOM_FADE_CLASSIC) {
        const int16_t distance = clockwise < 128 ? clockwise : (int16_t)clockwise - 256;
        return hue + (distance * (int32_t)progress) / UINT8_MAX;
    }

    // A neutral background has no visible hue. Use the same 170-step span as Thermal.
    int16_t distance = 170;
    if (background.s) {
        distance = clockwise < 128 ? (int16_t)clockwise - 256 : clockwise;
    }
    return hue + (distance * (int32_t)MIN(progress, HEATMAP_SPECTRUM_END)) / HEATMAP_SPECTRUM_END;
}

static uint32_t key_distance_squared(uint8_t a, uint8_t b) {
    const int32_t dx = (int16_t)g_led_config.point[a].x - g_led_config.point[b].x;
    const int32_t dy = (int16_t)g_led_config.point[a].y - g_led_config.point[b].y;
    return dx * dx + dy * dy;
}

static uint8_t hue_distance(uint8_t a, uint8_t b) {
    const uint8_t distance = a - b;
    return distance <= 128 ? distance : 256u - distance;
}

static bool hue_contrasts_background(uint8_t hue, hsv_t background) {
    return !background.v || !background.s || hue_distance(hue, background.h) >= 48;
}

static uint8_t random_press_hue(uint8_t led, uint16_t now) {
    enum { CANDIDATES = 16, NEIGHBOR_RADIUS = 18, NEIGHBOR_HUE_GAP = 48, SUCCESSIVE_HUE_GAP = 64 };
    const bool     have_previous = last_random_hue <= UINT8_MAX;
    const uint16_t duration      = random_fade_duration(heatmap_cooling_delay());
    const hsv_t    background    = typing_heatmap_plus_background;
    uint8_t        seed          = random8();
    if (have_previous && hue_distance(seed, last_random_hue) < SUCCESSIVE_HUE_GAP) seed += 128;
    if (!hue_contrasts_background(seed, background)) seed += 128;

    // Test evenly spaced candidates from a random starting hue. Track the nearest lit
    // neighbor's hue for each candidate so there is a fallback when the area is crowded.
    uint8_t nearest_gap[CANDIDATES];
    memset(nearest_gap, 128, sizeof(nearest_gap));
    for (uint8_t row = 0; row < MATRIX_ROWS; row++) {
        for (uint8_t col = 0; col < MATRIX_COLS; col++) {
            const heatmap_key_t *const key = &keys[row][col];
            if (!key->level) continue;
            const uint8_t  neighbor = g_led_config.matrix_co[row][col];
            const uint16_t age      = now - key->pressed_at;
            if (neighbor == NO_LED || neighbor == led || age >= duration || key_distance_squared(led, neighbor) > NEIGHBOR_RADIUS * NEIGHBOR_RADIUS) continue;

            const uint8_t hue = random_fade_hue(key->hue, random_fade_progress(age, duration), background);
            for (uint8_t i = 0; i < CANDIDATES; i++) {
                const uint8_t gap = hue_distance(seed + i * (256u / CANDIDATES), hue);
                nearest_gap[i] = MIN(nearest_gap[i], gap);
            }
        }
    }

    uint8_t best = 0;
    for (uint8_t i = 0; i < CANDIDATES; i++) {
        const uint8_t hue = seed + i * (256u / CANDIDATES);
        if (!hue_contrasts_background(hue, background)) continue;
        if (nearest_gap[i] >= NEIGHBOR_HUE_GAP && (!have_previous || hue_distance(hue, last_random_hue) >= SUCCESSIVE_HUE_GAP)) return hue;
        if (nearest_gap[i] > nearest_gap[best]) best = i;
    }
    return seed + best * (256u / CANDIDATES);
}

void typing_heatmap_plus_keypress(uint8_t row, uint8_t col) {
    const uint8_t led = g_led_config.matrix_co[row][col];
    if (led == NO_LED) return;

    const uint16_t now = timer_read();
    heatmap_prepare(now, false);
    heatmap_key_t *const key = &keys[row][col];
    if (active_mode != HEATMAP_PLUS_THERMAL) {
        const uint16_t age = now - key->pressed_at;
        const bool keep_hue = active_mode == HEATMAP_PLUS_RANDOM_FADE_CLASSIC && key->level && age < classic_fade_duration() &&
                              hue_contrasts_background(key->hue, typing_heatmap_plus_background);
        if (!keep_hue) {
            key->hue        = random_press_hue(led, now);
            last_random_hue = key->hue;
        }
        key->pressed_at = now;
        key->level      = 1;
        return;
    }

    key->level = qadd8(key->level, RGB_MATRIX_TYPING_HEATMAP_INCREASE_STEP);
#ifndef RGB_MATRIX_TYPING_HEATMAP_SLIM
    for (uint8_t r = 0; r < MATRIX_ROWS; r++) {
        for (uint8_t c = 0; c < MATRIX_COLS; c++) {
            const uint8_t neighbor = g_led_config.matrix_co[r][c];
            if (neighbor == NO_LED || (r == row && c == col)) continue;
            const uint8_t distance = sqrt16(key_distance_squared(led, neighbor));
            const uint8_t warmth   = qsub8(RGB_MATRIX_TYPING_HEATMAP_SPREAD, distance);
            keys[r][c].level       = qadd8(keys[r][c].level, MIN(warmth, RGB_MATRIX_TYPING_HEATMAP_AREA_LIMIT));
        }
    }
#endif
}

static void heatmap_cool(uint16_t now, uint16_t delay) {
    const uint16_t steps = (uint16_t)(now - last_decay) / delay;
    if (!steps) return;

    last_decay += steps * delay;
    const uint8_t decrease = MIN(steps, UINT8_MAX);
    for (uint8_t row = 0; row < MATRIX_ROWS; row++) {
        for (uint8_t col = 0; col < MATRIX_COLS; col++) {
            keys[row][col].level = qsub8(keys[row][col].level, decrease);
        }
    }
}

static rgb_t heatmap_thermal_colour(uint8_t level, rgb_t background) {
    const uint8_t heat = 3 * MIN(level, 85);
    const hsv_t   hot  = {rgb_matrix_config.hsv.h + 170 - qsub8(level, 85), rgb_matrix_config.hsv.s, scale8(heat, rgb_matrix_config.hsv.v)};
    rgb_t         rgb  = rgb_matrix_hsv_to_rgb(hot);
    const uint8_t cool = UINT8_MAX - heat;
    rgb.r = qadd8(rgb.r, scale8(background.r, cool));
    rgb.g = qadd8(rgb.g, scale8(background.g, cool));
    rgb.b = qadd8(rgb.b, scale8(background.b, cool));
    return rgb;
}

static uint8_t interpolate(uint8_t from, uint8_t to, uint8_t progress) {
    return ((uint16_t)from * (UINT8_MAX - progress) + (uint16_t)to * progress) / UINT8_MAX;
}

static rgb_t heatmap_random_colour(uint8_t hue, uint16_t age, uint16_t duration) {
    const hsv_t   background = typing_heatmap_plus_background;
    const uint8_t progress   = random_fade_progress(age, duration);
    hsv_t         colour     = {random_fade_hue(hue, progress, background), UINT8_MAX, interpolate(rgb_matrix_config.hsv.v, background.v, progress)};
    if (background.v) {
        if (active_mode == HEATMAP_PLUS_RANDOM_FADE_CLASSIC) {
            colour.s = interpolate(UINT8_MAX, background.s, progress);
        } else if (progress > HEATMAP_SPECTRUM_END) {
            // Complete the spectral sweep at full saturation before blending.
            const uint8_t blend = (uint16_t)(progress - HEATMAP_SPECTRUM_END) * UINT8_MAX / (UINT8_MAX - HEATMAP_SPECTRUM_END);
            colour.s = interpolate(UINT8_MAX, background.s, blend);
        }
    }
    return rgb_matrix_hsv_to_rgb(colour);
}

bool typing_heatmap_plus_effect(effect_params_t *params) {
    RGB_MATRIX_USE_LIMITS(led_min, led_max);

    const uint16_t now = timer_read();
    heatmap_prepare(now, params->init && params->iter == 0);
    const bool     random_mode = active_mode != HEATMAP_PLUS_THERMAL;
    const uint16_t delay       = heatmap_cooling_delay();
    const uint16_t duration    = random_fade_duration(delay);
    const rgb_t    background  = rgb_matrix_hsv_to_rgb(typing_heatmap_plus_background);
    if (!random_mode && params->iter == 0) heatmap_cool(now, delay);

    for (uint8_t i = led_min; i < led_max; i++) {
        RGB_MATRIX_TEST_LED_FLAGS();
        rgb_matrix_set_color(i, background.r, background.g, background.b);
    }

    for (uint8_t row = 0; row < MATRIX_ROWS; row++) {
        for (uint8_t col = 0; col < MATRIX_COLS; col++) {
            heatmap_key_t *const key = &keys[row][col];
            if (!key->level) continue;
            const uint16_t age = now - key->pressed_at;
            if (random_mode && age >= duration) {
                key->level = 0;
                continue;
            }

            uint8_t       leds[LED_HITS_TO_REMEMBER];
            const uint8_t count = rgb_matrix_map_row_column_to_led(row, col, leds);
            for (uint8_t index = 0; index < count; index++) {
                const uint8_t i = leds[index];
                if (i < led_min || i >= led_max) continue;
                RGB_MATRIX_TEST_LED_FLAGS();
                const rgb_t rgb = random_mode ? heatmap_random_colour(key->hue, age, duration) : heatmap_thermal_colour(key->level, background);
                rgb_matrix_set_color(i, rgb.r, rgb.g, rgb.b);
            }
        }
    }

    return rgb_matrix_check_finished_leds(led_max);
}
