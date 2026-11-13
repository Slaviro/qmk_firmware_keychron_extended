// Copyright 2026 Vyacheslav Krenev
// SPDX-License-Identifier: GPL-2.0-or-later

// Ripple: all keys glow in the background colour, and every key press sends a
// band outwards from that key. The band is a circle by default; other shapes
// (square, diamond, cross, columns, rows) only change how the distance from
// the pressed key is measured. The band keeps its full colour all the way to
// the edge of the keyboard and has soft leading and trailing edges, so a key
// brightens and fades instead of switching.
//
// Background colour is the usual hue/saturation setting; speed sets how fast
// the band travels. Everything else comes from ripple_config: background and
// wave brightness, wave width, wave colour (fixed, random or rainbow), the
// minimum time between two waves and the outline. With an outline, a wave
// also waits for the previous one to move out of its way (see min_interval).
// The usual brightness setting scales both brightnesses.
//
// The outline is a dark rim ahead of the band and behind it, each with its
// own width. A band has the same
// brightness as a coloured background and differs from it only in hue, which
// is hard to see in a lit room; the rim makes the band stand out by
// brightness whatever the two colours are. It dims the background only,
// never another band. The rim has to be wide: the lighting is redrawn every
// 16 ms at best and a band crosses a key in about 30 ms, so a rim one key
// wide keeps a key dark for one or two frames, which the eye does not
// register as dark at all.

#include "quantum.h"
#include "rgb_matrix.h"
#include <lib/lib8tion/lib8tion.h>
#include "ripple.h"

// Defined in rgb_matrix.c, where the built-in effects use it; it has no prototype in a header.
rgb_t rgb_matrix_hsv_to_rgb(hsv_t hsv);

#ifndef RGB_MATRIX_KEYREACTIVE_ENABLED
#    error "RIPPLE_ENABLE needs key press tracking: enable at least one built-in reactive RGB Matrix effect for this board"
#endif

// Band speed in thousandths of a key per second at speed 0 and at speed 255.
// The Logitech "ripple key press" effect, measured from video, travels at about 31 keys per
// second with a band about three keys wide; that is speed 213 here. Faster than about 36 keys
// per second the waves are seen only as flicker, so the scale ends there.
#ifndef RIPPLE_SPEED_MIN
#    define RIPPLE_SPEED_MIN 5600
#endif
#ifndef RIPPLE_SPEED_MAX
#    define RIPPLE_SPEED_MAX 36000
#endif
// A new band's random hue is kept at least this far from the previous band's hue, so
// neighbouring bands stay distinguishable. The hue circle has 256 steps.
#ifndef RIPPLE_HUE_MIN_DISTANCE
#    define RIPPLE_HUE_MIN_DISTANCE 28
#endif
// ...and at least this far from the hue of a coloured background: a quarter of the circle,
// so a random band comes from the half of the circle opposite the background.
#ifndef RIPPLE_HUE_BACKGROUND_DISTANCE
#    define RIPPLE_HUE_BACKGROUND_DISTANCE 64
#endif
_Static_assert(RIPPLE_HUE_BACKGROUND_DISTANCE >= 1 && RIPPLE_HUE_BACKGROUND_DISTANCE <= 127, "RIPPLE_HUE_BACKGROUND_DISTANCE must leave some of the hue circle");
// Number of bands that can be on the keyboard at once; the oldest is dropped beyond that.
#ifndef RIPPLE_MAX_RINGS
#    define RIPPLE_MAX_RINGS 32
#endif
// Twice the distance between two neighbouring keys, in LED coordinate units. Every board maps its
// LEDs onto the same 224 x 64 area, so this depends on how many keys wide the board is. Left
// undefined, it is measured from the board's own LED positions.
// #define RIPPLE_KEY_PITCH_X2 21

// Marks a band that does not cover an LED; real offsets across a band are a few dozen units.
#define RIPPLE_OUT_OF_REACH INT16_MIN

ripple_config_t ripple_config;

void ripple_config_defaults(void) {
    ripple_config.background_val = 255;
    ripple_config.effect_val     = 255;
    ripple_config.width          = 3;
    ripple_config.colour_mode    = RIPPLE_COLOUR_RANDOM;
    ripple_config.shape          = RIPPLE_SHAPE_CIRCLE;
    ripple_config.hue            = 0;
    ripple_config.sat            = 255;
    ripple_config.delay          = 0;
    ripple_config.outline        = 255;
    ripple_config.outline_lead   = 3;
    ripple_config.outline_trail  = 3;
}

void ripple_config_sanitize(void) {
    if (ripple_config.width < RIPPLE_WIDTH_MIN) ripple_config.width = RIPPLE_WIDTH_MIN;
    if (ripple_config.width > RIPPLE_WIDTH_MAX) ripple_config.width = RIPPLE_WIDTH_MAX;
    if (ripple_config.colour_mode >= RIPPLE_COLOUR_MODE_COUNT) ripple_config.colour_mode = RIPPLE_COLOUR_RANDOM;
    if (ripple_config.shape >= RIPPLE_SHAPE_COUNT) ripple_config.shape = RIPPLE_SHAPE_CIRCLE;
    if (ripple_config.delay > RIPPLE_DELAY_MAX) ripple_config.delay = RIPPLE_DELAY_MAX;
    if (ripple_config.outline_lead > RIPPLE_OUTLINE_WIDTH_MAX) ripple_config.outline_lead = RIPPLE_OUTLINE_WIDTH_MAX;
    if (ripple_config.outline_trail > RIPPLE_OUTLINE_WIDTH_MAX) ripple_config.outline_trail = RIPPLE_OUTLINE_WIDTH_MAX;
}

typedef struct {
    uint32_t start; // g_rgb_timer value when the band was started
    uint8_t  x;
    uint8_t  y;
    uint8_t  hue; // random hue for RIPPLE_COLOUR_RANDOM, rainbow offset for RIPPLE_COLOUR_RAINBOW
    bool     active;
} ripple_ring_t;

static ripple_ring_t ripple_rings[RIPPLE_MAX_RINGS];
static uint8_t       ripple_next       = 0; // slot the next band goes into; also the oldest slot
static uint8_t       ripple_hue        = 0;
static uint32_t      ripple_last_start = 0;
static uint32_t      ripple_last_seen  = 0; // press time of the newest key press already handled
static uint8_t       ripple_seen_count = 0; // number of presses handled that share that press time
static uint32_t      ripple_last_frame = 0;
static bool          ripple_have_ring  = false;

// Twice the key pitch in LED coordinate units.
static uint8_t ripple_key_pitch_x2(void) {
#ifdef RIPPLE_KEY_PITCH_X2
    return RIPPLE_KEY_PITCH_X2;
#else
    static uint8_t pitch_x2 = 0;
    if (pitch_x2) return pitch_x2;

    // Horizontal distances between LEDs that are neighbours in a matrix row. Most of them are
    // exactly one key apart, so the most common distance (and its immediate neighbours, since
    // positions are rounded) is the key pitch.
    uint8_t hist[40] = {0};
    for (uint8_t row = 0; row < MATRIX_ROWS; row++) {
        int16_t previous = -1;
        for (uint8_t col = 0; col < MATRIX_COLS; col++) {
            uint8_t led = g_led_config.matrix_co[row][col];
            if (led == NO_LED) continue;
            int16_t x = g_led_config.point[led].x;
            if (previous >= 0) {
                int16_t d = x > previous ? x - previous : previous - x;
                if (d > 0 && d < (int16_t)sizeof(hist)) hist[d]++;
            }
            previous = x;
        }
    }
    uint8_t mode = 0;
    for (uint8_t d = 1; d < sizeof(hist); d++) {
        if (hist[d] > hist[mode]) mode = d;
    }
    uint16_t sum = 0, count = 0;
    for (uint8_t d = mode > 1 ? mode - 1 : 1; d <= mode + 1 && d < sizeof(hist); d++) {
        sum += (uint16_t)d * hist[d];
        count += hist[d];
    }
    pitch_x2 = count ? (2 * sum + count / 2) / count : 21; // 21 is a full-size board
    if (pitch_x2 < 8) pitch_x2 = 8;
    return pitch_x2;
#endif
}

static void ripple_reset(uint32_t now) {
    for (uint8_t r = 0; r < RIPPLE_MAX_RINGS; r++) ripple_rings[r].active = false;
    ripple_last_seen  = now;
    ripple_seen_count = 0;
    ripple_have_ring  = false;
    ripple_last_frame = now;
}

static inline uint8_t ripple_hue_distance(uint8_t a, uint8_t b) {
    uint8_t d = a - b;
    return d > 127 ? 256 - d : d;
}

// One random colour per band.
static uint8_t ripple_pick_hue(void) {
    // A white or dark background does not limit the choice.
    const bool coloured_background = rgb_matrix_config.hsv.s > 64 && ripple_config.background_val > 0;
    uint8_t    hue                 = 0;
    for (uint8_t attempt = 0; attempt < 8; attempt++) {
        if (coloured_background) {
            hue = rgb_matrix_config.hsv.h + RIPPLE_HUE_BACKGROUND_DISTANCE + random8_max(256 - 2 * RIPPLE_HUE_BACKGROUND_DISTANCE + 1);
        } else {
            hue = random8();
        }
        if (!ripple_have_ring || ripple_hue_distance(hue, ripple_hue) >= RIPPLE_HUE_MIN_DISTANCE) break;
    }
    return hue;
}

// Start bands for key presses that arrived since the previous frame, at least min_interval
// milliseconds apart. The tracker counts a press from the frame before it, so presses made
// between the same two frames share a press time; they are told apart by their number.
static void ripple_collect(uint32_t now, uint32_t min_interval) {
    uint8_t at_last_seen = 0;
    for (uint8_t j = 0; j < g_last_hit_tracker.count; j++) {
        uint16_t tick = g_last_hit_tracker.tick[j];
        // Old entries can linger in the tracker with a stale tick; only fresh presses start bands.
        if (tick > 250 || tick > now) continue;
        uint32_t pressed_at = now - tick;
        if (pressed_at < ripple_last_seen) continue;
        if (pressed_at == ripple_last_seen) {
            if (++at_last_seen <= ripple_seen_count) continue;
            ripple_seen_count = at_last_seen;
        } else {
            ripple_last_seen  = pressed_at;
            ripple_seen_count = at_last_seen = 1;
        }

        if (min_interval && ripple_have_ring && pressed_at - ripple_last_start < min_interval) continue;

        ripple_ring_t* ring = &ripple_rings[ripple_next];
        ripple_next         = (ripple_next + 1) % RIPPLE_MAX_RINGS;
        ring->start         = pressed_at;
        ring->x             = g_last_hit_tracker.x[j];
        ring->y             = g_last_hit_tracker.y[j];
        ring->hue           = ripple_pick_hue();
        ripple_hue          = ring->hue;
        ring->active        = true;
        ripple_last_start = pressed_at;
        ripple_have_ring  = true;
    }
}

// Distance of a point from the pressed key for the shapes other than the circle, or -1 where
// the shape does not reach: the cross covers only a lane along the key's row and its column.
static inline int16_t ripple_distance(uint8_t shape, int16_t dx, int16_t dy, int16_t lane) {
    const int16_t ax = dx < 0 ? -dx : dx;
    const int16_t ay = dy < 0 ? -dy : dy;
    switch (shape) {
        case RIPPLE_SHAPE_SQUARE:
            return ax > ay ? ax : ay;
        case RIPPLE_SHAPE_DIAMOND:
            return ax + ay;
        case RIPPLE_SHAPE_CROSS:
            if (ay <= lane) return ax;
            if (ax <= lane) return ay;
            return -1;
        case RIPPLE_SHAPE_COLUMNS:
            return ax;
        default: // RIPPLE_SHAPE_ROWS
            return ay;
    }
}

// Distance from the pressed key at which a band has passed every LED. LED coordinates span
// 0..224 by 0..64.
static uint16_t ripple_reach(uint8_t shape, uint8_t x, uint8_t y) {
    const int16_t far_x = x > 112 ? x : 224 - x;
    const int16_t far_y = y > 32 ? y : 64 - y;
    switch (shape) {
        case RIPPLE_SHAPE_CIRCLE:
            return sqrt16(far_x * far_x + far_y * far_y);
        case RIPPLE_SHAPE_DIAMOND:
            return far_x + far_y;
        case RIPPLE_SHAPE_COLUMNS:
            return far_x;
        case RIPPLE_SHAPE_ROWS:
            return far_y;
        default: // square and cross
            return far_x > far_y ? far_x : far_y;
    }
}

static inline uint8_t ripple_mix(uint8_t from, uint8_t to, uint8_t amount) {
    return from + (((int16_t)to - (int16_t)from) * amount) / 255;
}

static inline uint8_t ripple_dim(uint8_t value, uint8_t dark) {
    return (uint16_t)value * (255 - dark) / 255;
}

bool ripple_effect(effect_params_t* params) {
    RGB_MATRIX_USE_LIMITS(led_min, led_max);

    const uint32_t now = g_rgb_timer;
    if (params->init || now < ripple_last_frame) {
        // Effect just selected, or the timer restarted (wake from sleep): forget everything.
        ripple_reset(now);
    }

    // Band geometry from the settings. The outer half of each side is a soft edge.
    const uint8_t pitch_x2   = ripple_key_pitch_x2();
    const int16_t half_width = (int16_t)ripple_config.width * pitch_x2 / 4 > 2 ? (int16_t)ripple_config.width * pitch_x2 / 4 : 2;
    const int16_t edge       = half_width / 2 > 2 ? half_width / 2 : 2;
    // Outline: a rim on each side of the band. Its inner part is dimmed in full; across the outer
    // part (half the rim, one key at most) the dimming eases off, so a key the band has left
    // comes back gradually.
    const uint8_t outline  = ripple_config.outline;
    // Index 0 is the rim behind the band, index 1 the rim ahead of it.
    const int16_t key = pitch_x2 / 2;
    int16_t       rim[2], rim_ramp[2], rim_core[2];
    rim[0] = outline ? ripple_config.outline_trail * key : 0;
    rim[1] = outline ? ripple_config.outline_lead * key : 0;
    for (uint8_t side = 0; side < 2; side++) {
        rim_ramp[side] = rim[side] / 2 < key ? rim[side] / 2 : key;
        rim_core[side] = rim[side] - rim_ramp[side];
    }

    // Brightness: the usual brightness setting scales both the background and the wave.
    const uint8_t master     = rgb_matrix_config.hsv.v;
    const uint8_t wave_val   = scale8(ripple_config.effect_val, master);
    const rgb_t   background = rgb_matrix_hsv_to_rgb((hsv_t){rgb_matrix_config.hsv.h, rgb_matrix_config.hsv.s, scale8(ripple_config.background_val, master)});
    const uint8_t mode       = ripple_config.colour_mode;
    const uint8_t shape      = ripple_config.shape;
    const int16_t lane       = pitch_x2 / 4 + 1; // half a key and a little, for the cross

    // Speed in thousandths of a key per second, converted to 1/1024 coordinate unit per millisecond.
    const uint32_t keys_speed = RIPPLE_SPEED_MIN + (uint32_t)rgb_matrix_config.speed * (RIPPLE_SPEED_MAX - RIPPLE_SPEED_MIN) / 255;
    const uint32_t velocity   = keys_speed * pitch_x2 / 2 * 1024 / 1000000;

    // Shortest time between two waves: the delay setting and, with an outline, the time a band
    // takes to move away by its own width plus the wider of the two rims. Two waves from one key
    // then never touch, and the gap between them is as dark and as wide as that rim.
    uint32_t min_interval = (uint32_t)ripple_config.delay * 10;
    if (outline) {
        const uint32_t clearance = (uint32_t)(2 * half_width + (rim[0] > rim[1] ? rim[0] : rim[1])) * 1024 / velocity + 1;
        if (clearance > min_interval) min_interval = clearance;
    }
    if (params->iter == 0) {
        ripple_collect(now, min_interval);
        ripple_last_frame = now;
    }

    // Radius of every band for this frame, and its colour where that is the same for the whole band.
    int16_t radius[RIPPLE_MAX_RINGS] = {0};
    // Squared inner and outer radius of each band with its outline, so for a circle most LEDs
    // are rejected without a square root.
    int32_t inner2[RIPPLE_MAX_RINGS] = {0};
    int32_t outer2[RIPPLE_MAX_RINGS] = {0};
    rgb_t   colour[RIPPLE_MAX_RINGS];
    for (uint8_t r = 0; r < RIPPLE_MAX_RINGS; r++) {
        if (!ripple_rings[r].active) continue;
        uint32_t travel = (now - ripple_rings[r].start) * velocity / 1024;
        if (travel > (uint32_t)ripple_reach(shape, ripple_rings[r].x, ripple_rings[r].y) + half_width + rim[0]) {
            ripple_rings[r].active = false;
            continue;
        }
        radius[r] = travel;
        if (mode == RIPPLE_COLOUR_FIXED) {
            colour[r] = rgb_matrix_hsv_to_rgb((hsv_t){ripple_config.hue, ripple_config.sat, wave_val});
        } else {
            colour[r] = rgb_matrix_hsv_to_rgb((hsv_t){ripple_rings[r].hue, 255, wave_val});
        }
        int32_t inner = (int32_t)travel - half_width - rim[0];
        int32_t outer = (int32_t)travel + half_width + rim[1];
        inner2[r]     = inner > 0 ? inner * inner : -1;
        outer2[r]     = outer * outer;
    }

    for (uint8_t i = led_min; i < led_max; i++) {
        RGB_MATRIX_TEST_LED_FLAGS();

        // Where this LED lies across each band, in painting order (oldest band first), and the
        // strongest dimming among the outlines that cover it.
        int16_t offsets[RIPPLE_MAX_RINGS];
        uint8_t dark    = 0;
        bool    in_band = false;
        for (uint8_t n = 0; n < RIPPLE_MAX_RINGS; n++) {
            offsets[n]      = RIPPLE_OUT_OF_REACH;
            const uint8_t r = (ripple_next + n) % RIPPLE_MAX_RINGS;
            if (!ripple_rings[r].active) continue;
            int32_t dx = g_led_config.point[i].x - ripple_rings[r].x;
            int32_t dy = g_led_config.point[i].y - ripple_rings[r].y;
            int16_t distance;
            if (shape == RIPPLE_SHAPE_CIRCLE) {
                int32_t dist2 = dx * dx + dy * dy;
                if (dist2 <= inner2[r] || dist2 >= outer2[r]) continue;
                distance = sqrt16(dist2);
            } else {
                distance = ripple_distance(shape, dx, dy, lane);
                if (distance < 0) continue;
            }
            int16_t offset = distance - radius[r]; // negative behind the band's centre line
            int16_t beyond = (offset < 0 ? -offset : offset) - half_width; // negative in the band, positive in its outline
            const uint8_t side = offset >= 0; // 0 behind the band's centre line, 1 ahead of it
            if (beyond >= rim[side]) continue;
            if (beyond < 0) {
                offsets[n] = offset;
                in_band    = true;
            }
            // A side without a rim is not dimmed under the band either: there the band's soft edge
            // blends into the background, as it does without an outline.
            if (rim[side]) {
                uint8_t ring_dark = beyond <= rim_core[side] ? outline : (uint16_t)outline * (rim[side] - beyond) / rim_ramp[side];
                if (ring_dark > dark) dark = ring_dark;
            }
        }

        // The outlines dim the background only. The bands are painted over it afterwards, so no
        // band is darkened by the outline of another one: with waves close together (slow speed,
        // quick presses) the outlines would otherwise black out every band but the newest.
        rgb_t rgb = background;
        if (dark) {
            rgb.r = ripple_dim(rgb.r, dark);
            rgb.g = ripple_dim(rgb.g, dark);
            rgb.b = ripple_dim(rgb.b, dark);
        }

        // Paint the bands oldest first, so a newer band lies on top of an older one.
        for (uint8_t n = 0; in_band && n < RIPPLE_MAX_RINGS; n++) {
            if (offsets[n] == RIPPLE_OUT_OF_REACH) continue;
            const uint8_t r      = (ripple_next + n) % RIPPLE_MAX_RINGS;
            const int16_t offset = offsets[n];
            const int16_t inside = half_width - (offset < 0 ? -offset : offset);

            rgb_t band = colour[r];
            if (mode == RIPPLE_COLOUR_RAINBOW) {
                // A full rainbow across the width of the band.
                uint8_t hue = ripple_rings[r].hue + (uint8_t)((offset + half_width) * 255 / (2 * half_width));
                band        = rgb_matrix_hsv_to_rgb((hsv_t){hue, 255, wave_val});
            }
            if (inside >= edge) {
                rgb = band;
            } else {
                uint8_t alpha = inside * 255 / edge;
                rgb.r         = ripple_mix(rgb.r, band.r, alpha);
                rgb.g         = ripple_mix(rgb.g, band.g, alpha);
                rgb.b         = ripple_mix(rgb.b, band.b, alpha);
            }
        }

        rgb_matrix_set_color(i, rgb.r, rgb.g, rgb.b);
    }

    return rgb_matrix_check_finished_leds(led_max);
}
