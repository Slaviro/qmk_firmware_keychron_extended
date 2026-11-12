// Copyright 2026 Vyacheslav Krenev
// SPDX-License-Identifier: GPL-2.0-or-later

// Ripple: all keys glow in the configured colour at the configured brightness.
// Every key press sends a wide rainbow band outwards from that key. The band
// keeps its full colour all the way to the edge of the keyboard and moves
// slowly enough that each key changes colour smoothly instead of blinking.
// The pressed key itself flashes white so it stays visible while typing.
// Speed sets how fast the band travels.

#ifdef RGB_MATRIX_KEYREACTIVE_ENABLED
RGB_MATRIX_EFFECT(RIPPLE)

#    ifdef RGB_MATRIX_CUSTOM_EFFECT_IMPLS

#        include "matrix.h"

// Half-width of the band in LED coordinate units (one key is about 10 units wide).
#        ifndef RIPPLE_BAND_HALF_WIDTH
#            define RIPPLE_BAND_HALF_WIDTH 20
#        endif
// Width of the soft edge on each side of the band; the rest of the band is fully opaque.
#        ifndef RIPPLE_BAND_EDGE
#            define RIPPLE_BAND_EDGE 5
#        endif
// Band speed in 1/1024 of a coordinate unit per millisecond at speed 0 and at speed 255.
// 15 is one key every 0.7 s, 153 is one key every 70 ms.
#        ifndef RIPPLE_SPEED_MIN
#            define RIPPLE_SPEED_MIN 15
#        endif
#        ifndef RIPPLE_SPEED_MAX
#            define RIPPLE_SPEED_MAX 153
#        endif
// Minimum time between two bands in milliseconds; 0 starts a band on every press.
#        ifndef RIPPLE_MIN_INTERVAL_MS
#            define RIPPLE_MIN_INTERVAL_MS 0
#        endif
// How long the pressed key keeps its white flash after the press, in milliseconds.
#        ifndef RIPPLE_KEY_FADE_MS
#            define RIPPLE_KEY_FADE_MS 450
#        endif
// Hue offset between consecutive bands.
#        ifndef RIPPLE_HUE_STEP
#            define RIPPLE_HUE_STEP 48
#        endif
// Number of bands that can be on the keyboard at once; the oldest is dropped beyond that.
#        ifndef RIPPLE_MAX_RINGS
#            define RIPPLE_MAX_RINGS 32
#        endif

typedef struct {
    uint32_t start; // g_rgb_timer value when the band was started
    uint8_t  x;
    uint8_t  y;
    uint8_t  hue;
    uint8_t  reach; // distance from the origin to the farthest corner of the keyboard
    bool     active;
} ripple_ring_t;

static ripple_ring_t ripple_rings[RIPPLE_MAX_RINGS];
static uint8_t       ripple_next       = 0; // slot the next band goes into; also the oldest slot
static uint8_t       ripple_hue        = 0;
static uint32_t      ripple_last_start = 0;
static uint32_t      ripple_last_seen  = 0; // press time of the newest key press already handled
static uint32_t      ripple_last_frame = 0;
static bool          ripple_have_ring  = false;

static void ripple_reset(uint32_t now) {
    for (uint8_t r = 0; r < RIPPLE_MAX_RINGS; r++) ripple_rings[r].active = false;
    ripple_last_seen  = now;
    ripple_have_ring  = false;
    ripple_last_frame = now;
}

// Start bands for key presses that arrived since the previous frame.
static void ripple_collect(uint32_t now) {
    for (uint8_t j = 0; j < g_last_hit_tracker.count; j++) {
        uint16_t tick = g_last_hit_tracker.tick[j];
        // Old entries can linger in the tracker with a stale tick; only fresh presses start bands.
        if (tick > 250 || tick > now) continue;
        uint32_t pressed_at = now - tick;
        if (pressed_at <= ripple_last_seen) continue;
        ripple_last_seen = pressed_at;

#        if RIPPLE_MIN_INTERVAL_MS > 0
        if (ripple_have_ring && pressed_at - ripple_last_start < RIPPLE_MIN_INTERVAL_MS) continue;
#        endif

        ripple_ring_t* ring = &ripple_rings[ripple_next];
        ripple_next         = (ripple_next + 1) % RIPPLE_MAX_RINGS;
        ring->start         = pressed_at;
        ring->x             = g_last_hit_tracker.x[j];
        ring->y             = g_last_hit_tracker.y[j];
        ring->hue           = ripple_hue;
        // LED coordinates span 0..224 by 0..64; the band is done once it has passed the farthest corner.
        int16_t far_x = ring->x > 112 ? ring->x : 224 - ring->x;
        int16_t far_y = ring->y > 32 ? ring->y : 64 - ring->y;
        ring->reach   = sqrt16(far_x * far_x + far_y * far_y);
        ring->active  = true;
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

    // Radius of every band for this frame.
    const uint32_t velocity = RIPPLE_SPEED_MIN + (uint32_t)rgb_matrix_config.speed * (RIPPLE_SPEED_MAX - RIPPLE_SPEED_MIN) / 255;
    int16_t        radius[RIPPLE_MAX_RINGS] = {0};
    // Squared inner and outer radius of each band, so most LEDs are rejected without a square root.
    int32_t inner2[RIPPLE_MAX_RINGS] = {0};
    int32_t outer2[RIPPLE_MAX_RINGS] = {0};
    for (uint8_t r = 0; r < RIPPLE_MAX_RINGS; r++) {
        if (!ripple_rings[r].active) continue;
        uint32_t travel = (now - ripple_rings[r].start) * velocity / 1024;
        if (travel > (uint32_t)ripple_rings[r].reach + RIPPLE_BAND_HALF_WIDTH) {
            ripple_rings[r].active = false;
            continue;
        }
        radius[r]      = travel;
        int32_t inner  = (int32_t)travel - RIPPLE_BAND_HALF_WIDTH;
        int32_t outer  = (int32_t)travel + RIPPLE_BAND_HALF_WIDTH;
        inner2[r]      = inner > 0 ? inner * inner : -1;
        outer2[r]      = outer * outer;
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

        rgb_t rgb = background;

        // Paint the bands oldest first, so a newer band lies on top of an older one.
        for (uint8_t n = 0; n < RIPPLE_MAX_RINGS; n++) {
            const uint8_t r = (ripple_next + n) % RIPPLE_MAX_RINGS;
            if (!ripple_rings[r].active) continue;
            int32_t dx     = g_led_config.point[i].x - ripple_rings[r].x;
            int32_t dy     = g_led_config.point[i].y - ripple_rings[r].y;
            int32_t dist2  = dx * dx + dy * dy;
            if (dist2 <= inner2[r] || dist2 >= outer2[r]) continue;
            int16_t offset = (int16_t)sqrt16(dist2) - radius[r]; // negative inside the band's centre line
            int16_t inside = RIPPLE_BAND_HALF_WIDTH - (offset < 0 ? -offset : offset);
            if (inside <= 0) continue;

            // A full rainbow across the width of the band, at full saturation.
            uint8_t hue  = ripple_rings[r].hue + (uint8_t)((offset + RIPPLE_BAND_HALF_WIDTH) * 255 / (2 * RIPPLE_BAND_HALF_WIDTH));
            rgb_t   band = rgb_matrix_hsv_to_rgb((hsv_t){hue, 255, value});
            if (inside >= RIPPLE_BAND_EDGE) {
                rgb = band;
            } else {
                uint8_t alpha = inside * 255 / RIPPLE_BAND_EDGE;
                rgb.r         = ripple_mix(rgb.r, band.r, alpha);
                rgb.g         = ripple_mix(rgb.g, band.g, alpha);
                rgb.b         = ripple_mix(rgb.b, band.b, alpha);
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
