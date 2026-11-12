// Copyright 2026 Vyacheslav Krenev
// SPDX-License-Identifier: GPL-2.0-or-later

// Ripple: all keys glow in the configured colour at the configured brightness.
// A key press sends a rainbow ring outwards from that key, and the pressed key
// itself flashes white so it stays visible while typing. To keep fast typing
// from turning into flicker, a new ring is started at most once per
// RIPPLE_MIN_INTERVAL_MS; presses in between still flash their own key.
// Speed sets how fast the ring travels.

#ifdef RGB_MATRIX_KEYREACTIVE_ENABLED
RGB_MATRIX_EFFECT(RIPPLE)

#    ifdef RGB_MATRIX_CUSTOM_EFFECT_IMPLS

#        include "matrix.h"

// Minimum time between two rings, in milliseconds.
#        ifndef RIPPLE_MIN_INTERVAL_MS
#            define RIPPLE_MIN_INTERVAL_MS 300
#        endif
// Half-width of the ring in LED coordinate units (one key is about 10 units wide).
#        ifndef RIPPLE_RING_HALF_WIDTH
#            define RIPPLE_RING_HALF_WIDTH 12
#        endif
// Distance at which the ring has faded out completely (the keyboard is 224 units wide).
#        ifndef RIPPLE_MAX_RADIUS
#            define RIPPLE_MAX_RADIUS 120
#        endif
// How long the pressed key keeps its white flash after the press, in milliseconds.
#        ifndef RIPPLE_KEY_FADE_MS
#            define RIPPLE_KEY_FADE_MS 450
#        endif
// Ring travel time divider: larger is slower at the same speed setting.
#        ifndef RIPPLE_TIME_DIV
#            define RIPPLE_TIME_DIV 2
#        endif
// How fast the ring colour runs through the rainbow as it travels (hue steps per unit of distance).
#        ifndef RIPPLE_HUE_PER_UNIT
#            define RIPPLE_HUE_PER_UNIT 2
#        endif
// Hue offset between consecutive rings.
#        ifndef RIPPLE_HUE_STEP
#            define RIPPLE_HUE_STEP 48
#        endif
// Number of rings that can be on screen at once.
#        ifndef RIPPLE_MAX_RINGS
#            define RIPPLE_MAX_RINGS 4
#        endif

typedef struct {
    uint32_t start;  // g_rgb_timer value when the ring was started
    uint8_t  x;
    uint8_t  y;
    uint8_t  hue;
    bool     active;
} ripple_ring_t;

static ripple_ring_t ripple_rings[RIPPLE_MAX_RINGS];
static uint8_t       ripple_next        = 0;
static uint8_t       ripple_hue         = 0;
static uint32_t      ripple_last_start  = 0;
static uint32_t      ripple_last_seen   = 0; // press time of the newest key press already handled
static uint32_t      ripple_last_frame  = 0;
static bool          ripple_have_ring   = false;

static void ripple_reset(uint32_t now) {
    for (uint8_t r = 0; r < RIPPLE_MAX_RINGS; r++) ripple_rings[r].active = false;
    ripple_last_seen  = now;
    ripple_have_ring  = false;
    ripple_last_frame = now;
}

// Start rings for key presses that arrived since the previous frame.
static void ripple_collect(uint32_t now) {
    for (uint8_t j = 0; j < g_last_hit_tracker.count; j++) {
        uint16_t tick = g_last_hit_tracker.tick[j];
        // Old entries can linger in the tracker with a stale tick; only fresh presses start rings.
        if (tick > 250 || tick > now) continue;
        uint32_t pressed_at = now - tick;
        if (pressed_at <= ripple_last_seen) continue;
        ripple_last_seen = pressed_at;

        if (ripple_have_ring && pressed_at - ripple_last_start < RIPPLE_MIN_INTERVAL_MS) continue;

        ripple_ring_t* ring = &ripple_rings[ripple_next];
        ripple_next         = (ripple_next + 1) % RIPPLE_MAX_RINGS;
        ring->start         = pressed_at;
        ring->x             = g_last_hit_tracker.x[j];
        ring->y             = g_last_hit_tracker.y[j];
        ring->hue           = ripple_hue;
        ring->active        = true;
        ripple_hue += RIPPLE_HUE_STEP;
        ripple_last_start = pressed_at;
        ripple_have_ring  = true;
    }
}

static inline uint8_t ripple_mix(uint8_t from, uint8_t to, uint8_t amount) {
    return from + (((int16_t)to - (int16_t)from) * amount) / 255;
}

static bool RIPPLE(effect_params_t* params) {
    RGB_MATRIX_USE_LIMITS(led_min, led_max);

    const uint32_t now = g_rgb_timer;
    if (params->init || now < ripple_last_frame) {
        // Effect just selected, or the timer restarted (wake from sleep): forget everything.
        ripple_reset(now);
    }
    if (params->iter == 0) {
        ripple_collect(now);
        ripple_last_frame = now;
    }

    // Radius and strength of every ring for this frame.
    uint16_t radius[RIPPLE_MAX_RINGS] = {0};
    uint8_t  strength[RIPPLE_MAX_RINGS];
    for (uint8_t r = 0; r < RIPPLE_MAX_RINGS; r++) {
        strength[r] = 0;
        if (!ripple_rings[r].active) continue;
        uint32_t age    = now - ripple_rings[r].start;
        uint32_t travel = age * (rgb_matrix_config.speed + 1UL) / 256 / RIPPLE_TIME_DIV;
        if (travel >= RIPPLE_MAX_RADIUS) {
            ripple_rings[r].active = false;
            continue;
        }
        radius[r]   = travel;
        strength[r] = 255 - (uint8_t)(travel * 255 / RIPPLE_MAX_RADIUS);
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

    const rgb_t   background = rgb_matrix_hsv_to_rgb(rgb_matrix_config.hsv);
    const uint8_t value      = rgb_matrix_config.hsv.v;

    for (uint8_t i = led_min; i < led_max; i++) {
        RGB_MATRIX_TEST_LED_FLAGS();

        // Strongest ring passing over this LED.
        uint8_t ring_level = 0;
        uint8_t ring_hue   = 0;
        for (uint8_t r = 0; r < RIPPLE_MAX_RINGS; r++) {
            if (strength[r] == 0) continue;
            int16_t dx    = g_led_config.point[i].x - ripple_rings[r].x;
            int16_t dy    = g_led_config.point[i].y - ripple_rings[r].y;
            int16_t dist  = sqrt16(dx * dx + dy * dy);
            int16_t delta = dist - (int16_t)radius[r];
            if (delta < 0) delta = -delta;
            if (delta >= RIPPLE_RING_HALF_WIDTH) continue;
            // Soft edges: full strength in the middle of the ring, quadratic falloff towards its rim.
            uint8_t profile = (uint16_t)(RIPPLE_RING_HALF_WIDTH - delta) * 255 / RIPPLE_RING_HALF_WIDTH;
            uint8_t level   = scale8(scale8(profile, profile), strength[r]);
            if (level > ring_level) {
                ring_level = level;
                ring_hue   = ripple_rings[r].hue + (uint8_t)(dist * RIPPLE_HUE_PER_UNIT);
            }
        }

        // White flash on the pressed key: full while held, then fading out.
        uint8_t key = (held[i / 8] & (1 << (i % 8))) ? 255 : 0;
        for (uint8_t j = 0; j < g_last_hit_tracker.count && key < 255; j++) {
            uint16_t tick = g_last_hit_tracker.tick[j];
            if (g_last_hit_tracker.index[j] == i && tick < RIPPLE_KEY_FADE_MS) {
                uint8_t glow = 255 - (uint8_t)((uint32_t)tick * 255 / RIPPLE_KEY_FADE_MS);
                if (glow > key) key = glow;
            }
        }

        rgb_t rgb = background;
        if (ring_level) {
            rgb_t ring = rgb_matrix_hsv_to_rgb((hsv_t){ring_hue, 255, value});
            rgb.r      = ripple_mix(rgb.r, ring.r, ring_level);
            rgb.g      = ripple_mix(rgb.g, ring.g, ring_level);
            rgb.b      = ripple_mix(rgb.b, ring.b, ring_level);
        }
        if (key) {
            rgb.r = ripple_mix(rgb.r, value, key);
            rgb.g = ripple_mix(rgb.g, value, key);
            rgb.b = ripple_mix(rgb.b, value, key);
        }
        rgb_matrix_set_color(i, rgb.r, rgb.g, rgb.b);
    }

    return rgb_matrix_check_finished_leds(led_max);
}

#    endif // RGB_MATRIX_CUSTOM_EFFECT_IMPLS
#endif     // RGB_MATRIX_KEYREACTIVE_ENABLED
