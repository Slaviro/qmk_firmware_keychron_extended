// Copyright 2026 Vyacheslav Krenev
// SPDX-License-Identifier: GPL-2.0-or-later

// Ripple: all keys glow in the background colour, and every key press sends a
// band outwards from that key. The shape of the band is a setting; most shapes
// only change how the distance from the pressed key is measured. The band
// keeps its full colour all the way to the edge of the keyboard and has soft
// leading and trailing edges, so a key brightens and fades instead of
// switching.
//
// There are two effects, Ripple Linear and Ripple Round: the same code with
// two sets of shapes and two sets of settings (see ripple.h).
//
// Background colour is the usual hue/saturation setting; speed sets how fast
// the band travels. Everything else comes from the effect's settings: background and
// wave brightness, wave width, wave colour (fixed, random or rainbow), the
// minimum time between two waves and the outline. With an outline that shows,
// a wave also waits for the previous one to move out of its way (see
// min_interval). The usual brightness setting does not apply to these effects:
// the background and the wave each have a brightness of their own, and those
// two are used as they are.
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

// Ellipse: distances up and down count this many times, so the wave is this much wider than tall.
// The LED area is 3.5 times wider than tall.
#ifndef RIPPLE_ELLIPSE_STRETCH
#    define RIPPLE_ELLIPSE_STRETCH 3
#endif
// Radar: the beam's turn about the key counts as this distance, which sets how long the turn
// takes. atan2_8() divides the turn into 256 steps, so that is the natural value: 256 units are
// about 24 keys, a little more than a wave needs to cross a full-size board.
#define RIPPLE_RADAR_TURN 256

// Marks a band that does not cover an LED; real offsets across a band are a few dozen units.
#define RIPPLE_OUT_OF_REACH INT16_MIN

ripple_config_t ripple_configs[RIPPLE_EFFECT_COUNT];

bool ripple_shape_belongs(uint8_t effect, uint8_t shape) {
    switch (shape) {
        case RIPPLE_SHAPE_CIRCLE:
        case RIPPLE_SHAPE_SQUARE:
        case RIPPLE_SHAPE_DIAMOND:
        case RIPPLE_SHAPE_ELLIPSE:
        case RIPPLE_SHAPE_SPIRAL:
        case RIPPLE_SHAPE_RADAR:
            return effect == RIPPLE_ROUND;
        case RIPPLE_SHAPE_CROSS:
        case RIPPLE_SHAPE_COLUMNS:
        case RIPPLE_SHAPE_ROW:
        case RIPPLE_SHAPE_STAR:
        case RIPPLE_SHAPE_SLASH:
        case RIPPLE_SHAPE_BACKSLASH:
            return effect == RIPPLE_LINEAR;
        default:
            return false;
    }
}

uint8_t ripple_default_shape(uint8_t effect) {
    return effect == RIPPLE_ROUND ? RIPPLE_SHAPE_CIRCLE : RIPPLE_SHAPE_COLUMNS;
}

void ripple_config_defaults(uint8_t effect) {
    ripple_config_t* config = &ripple_configs[effect];
    config->background_val  = 255;
    config->effect_val      = 255;
    config->width           = 3;
    config->colour_mode     = RIPPLE_COLOUR_RANDOM;
    config->shape           = ripple_default_shape(effect);
    config->hue             = 0;
    config->sat             = 255;
    config->delay           = 0;
    config->outline         = 255;
    config->outline_lead    = 3;
    config->outline_trail   = 3;
}

void ripple_config_sanitize(uint8_t effect) {
    ripple_config_t* config = &ripple_configs[effect];
    if (config->width < RIPPLE_WIDTH_MIN) config->width = RIPPLE_WIDTH_MIN;
    if (config->width > RIPPLE_WIDTH_MAX) config->width = RIPPLE_WIDTH_MAX;
    if (config->colour_mode >= RIPPLE_COLOUR_MODE_COUNT) config->colour_mode = RIPPLE_COLOUR_RANDOM;
    if (!ripple_shape_belongs(effect, config->shape)) config->shape = ripple_default_shape(effect);
    if (config->delay > RIPPLE_DELAY_MAX) config->delay = RIPPLE_DELAY_MAX;
    if (config->outline_lead > RIPPLE_OUTLINE_WIDTH_MAX) config->outline_lead = RIPPLE_OUTLINE_WIDTH_MAX;
    if (config->outline_trail > RIPPLE_OUTLINE_WIDTH_MAX) config->outline_trail = RIPPLE_OUTLINE_WIDTH_MAX;
}

ripple_shape_config_t ripple_shape_config;

void ripple_shape_config_defaults(void) {
    ripple_shape_config.spiral_turns = 3;
}

void ripple_shape_config_sanitize(void) {
    if (ripple_shape_config.spiral_turns < RIPPLE_SPIRAL_TURNS_MIN) ripple_shape_config.spiral_turns = RIPPLE_SPIRAL_TURNS_MIN;
    if (ripple_shape_config.spiral_turns > RIPPLE_SPIRAL_TURNS_MAX) ripple_shape_config.spiral_turns = RIPPLE_SPIRAL_TURNS_MAX;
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
static uint8_t ripple_pick_hue(const ripple_config_t* config) {
    // A white or dark background does not limit the choice.
    const bool coloured_background = rgb_matrix_config.hsv.s > 64 && config->background_val > 0;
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
static void ripple_collect(const ripple_config_t* config, uint32_t now, uint32_t min_interval) {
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
        ring->hue           = ripple_pick_hue(config);
        ripple_hue          = ring->hue;
        ring->active        = true;
        ripple_last_start = pressed_at;
        ripple_have_ring  = true;
    }
}

// Distance of a point from the pressed key for the shapes that are defined by a distance alone
// and are not a circle or an ellipse; -1 where the shape does not reach. The cross, the row and
// the star cover only lanes through the pressed key.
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
        case RIPPLE_SHAPE_ROW:
            return ay <= lane ? ax : -1;
        case RIPPLE_SHAPE_STAR:
            if (ay <= lane) return ax;
            if (ax <= lane) return ay;
            // Along a diagonal, where ax and ay are about equal: (ax + ay) / 2 * sqrt(2).
            if ((ax > ay ? ax - ay : ay - ax) <= lane) return ((ax + ay) * 181) >> 8;
            return -1;
        case RIPPLE_SHAPE_SLASH: // y grows downwards, so these lines lean to the right
            return dx + dy < 0 ? -(dx + dy) : dx + dy;
        case RIPPLE_SHAPE_BACKSLASH:
            return dx - dy < 0 ? -(dx - dy) : dx - dy;
        default: // RIPPLE_SHAPE_COLUMNS
            return ax;
    }
}

// Integer square root, rounded down. sqrt16() stops at 65535, which the ellipse exceeds.
static uint16_t ripple_sqrt32(uint32_t x) {
    uint32_t root = 0;
    uint32_t bit  = 1UL << 30;
    while (bit > x) bit >>= 2;
    while (bit) {
        if (x >= root + bit) {
            x -= root + bit;
            root = (root >> 1) + bit;
        } else {
            root >>= 1;
        }
        bit >>= 2;
    }
    return root;
}

// How far a band has to travel to have passed every LED. LED coordinates span 0..224 by 0..64.
static uint16_t ripple_reach(uint8_t shape, uint8_t x, uint8_t y, int16_t spiral_length) {
    const int16_t far_x = x > 112 ? x : 224 - x;
    const int16_t far_y = y > 32 ? y : 64 - y;
    switch (shape) {
        case RIPPLE_SHAPE_CIRCLE:
            return sqrt16(far_x * far_x + far_y * far_y);
        case RIPPLE_SHAPE_ELLIPSE:
            return ripple_sqrt32((int32_t)far_x * far_x + (int32_t)far_y * far_y * RIPPLE_ELLIPSE_STRETCH * RIPPLE_ELLIPSE_STRETCH);
        case RIPPLE_SHAPE_SPIRAL: // the end of the arm is its whole length behind the tip
            return sqrt16(far_x * far_x + far_y * far_y) + spiral_length;
        case RIPPLE_SHAPE_RADAR:
            return RIPPLE_RADAR_TURN;
        case RIPPLE_SHAPE_DIAMOND:
        case RIPPLE_SHAPE_SLASH:
        case RIPPLE_SHAPE_BACKSLASH:
            return far_x + far_y;
        case RIPPLE_SHAPE_COLUMNS:
        case RIPPLE_SHAPE_ROW:
            return far_x;
        default: // square, cross and star
            return far_x > far_y ? far_x : far_y;
    }
}

static inline uint8_t ripple_mix(uint8_t from, uint8_t to, uint8_t amount) {
    return from + (((int16_t)to - (int16_t)from) * amount) / 255;
}

static inline uint8_t ripple_dim(uint8_t value, uint8_t dark) {
    return (uint16_t)value * (255 - dark) / 255;
}

static bool ripple_run(effect_params_t* params, const ripple_config_t* config) {
    RGB_MATRIX_USE_LIMITS(led_min, led_max);

    const uint32_t now = g_rgb_timer;
    if (params->init || now < ripple_last_frame) {
        // Effect just selected, or the timer restarted (wake from sleep): forget everything.
        ripple_reset(now);
    }

    // Band geometry from the settings. The outer half of each side is a soft edge.
    const uint8_t pitch_x2   = ripple_key_pitch_x2();
    const int16_t half_width = (int16_t)config->width * pitch_x2 / 4 > 2 ? (int16_t)config->width * pitch_x2 / 4 : 2;
    const int16_t edge       = half_width / 2 > 2 ? half_width / 2 : 2;
    // Outline: a rim on each side of the band. Its inner part is dimmed in full; across the outer
    // part (half the rim, one key at most) the dimming eases off, so a key the band has left
    // comes back gradually.
    const uint8_t outline  = config->outline;
    // Index 0 is the rim behind the band, index 1 the rim ahead of it.
    const int16_t key = pitch_x2 / 2;
    int16_t       rim[2], rim_ramp[2], rim_core[2];
    rim[0] = outline ? config->outline_trail * key : 0;
    rim[1] = outline ? config->outline_lead * key : 0;
    for (uint8_t side = 0; side < 2; side++) {
        rim_ramp[side] = rim[side] / 2 < key ? rim[side] / 2 : key;
        rim_core[side] = rim[side] - rim_ramp[side];
    }

    // Brightness: the effect's own two settings, not the usual brightness setting.
    const uint8_t wave_val   = config->effect_val;
    const rgb_t   background = rgb_matrix_hsv_to_rgb((hsv_t){rgb_matrix_config.hsv.h, rgb_matrix_config.hsv.s, config->background_val});
    const uint8_t mode       = config->colour_mode;
    const uint8_t shape      = config->shape;
    const int16_t lane       = pitch_x2 / 4 + 1; // half a key and a little: half the width of the lanes of the cross, the row and the star
    // Spiral: how much farther out the arm is after each turn. The arm and the gap between two
    // turns are equally wide.
    const int16_t spiral_pitch = 4 * half_width;
    const int16_t spiral_turns = ripple_shape_config.spiral_turns;

    // Speed in thousandths of a key per second, converted to 1/1024 coordinate unit per millisecond.
    const uint32_t keys_speed = RIPPLE_SPEED_MIN + (uint32_t)rgb_matrix_config.speed * (RIPPLE_SPEED_MAX - RIPPLE_SPEED_MIN) / 255;
    const uint32_t velocity   = keys_speed * pitch_x2 / 2 * 1024 / 1000000;

    // Shortest time between two waves: the delay setting and, with an outline, the time a band
    // takes to move away by its own width plus the wider of the two rims. Two waves from one key
    // then never touch, and the gap between them is as dark and as wide as that rim.
    // This goes with an outline that shows: one with no width, or on a background that is dark
    // already, draws nothing and must not hold waves back either.
    uint32_t min_interval = (uint32_t)config->delay * 10;
    if ((rim[0] || rim[1]) && config->background_val > 0) {
        const uint32_t clearance = (uint32_t)(2 * half_width + (rim[0] > rim[1] ? rim[0] : rim[1])) * 1024 / velocity + 1;
        if (clearance > min_interval) min_interval = clearance;
    }
    if (params->iter == 0) {
        ripple_collect(config, now, min_interval);
        ripple_last_frame = now;
    }

    // Radius of every band for this frame, and its colour where that is the same for the whole band.
    int16_t radius[RIPPLE_MAX_RINGS] = {0};
    // Squared inner and outer radius of each band with its outline, so for a circle or an ellipse
    // most LEDs are rejected without a square root.
    int32_t inner2[RIPPLE_MAX_RINGS] = {0};
    int32_t outer2[RIPPLE_MAX_RINGS] = {0};
    rgb_t   colour[RIPPLE_MAX_RINGS];
    for (uint8_t r = 0; r < RIPPLE_MAX_RINGS; r++) {
        if (!ripple_rings[r].active) continue;
        uint32_t travel = (now - ripple_rings[r].start) * velocity / 1024;
        if (travel > (uint32_t)ripple_reach(shape, ripple_rings[r].x, ripple_rings[r].y, spiral_turns * spiral_pitch) + half_width + rim[0]) {
            ripple_rings[r].active = false;
            continue;
        }
        radius[r] = travel;
        if (mode == RIPPLE_COLOUR_FIXED) {
            colour[r] = rgb_matrix_hsv_to_rgb((hsv_t){config->hue, config->sat, wave_val});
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
            int16_t offset; // where the LED lies across the band: negative behind the band's centre line
            switch (shape) {
                case RIPPLE_SHAPE_ELLIPSE:
                    dy *= RIPPLE_ELLIPSE_STRETCH;
                    // fall through
                case RIPPLE_SHAPE_CIRCLE: {
                    int32_t dist2 = dx * dx + dy * dy;
                    if (dist2 <= inner2[r] || dist2 >= outer2[r]) continue;
                    offset = (shape == RIPPLE_SHAPE_CIRCLE ? sqrt16(dist2) : ripple_sqrt32(dist2)) - radius[r];
                    break;
                }
                case RIPPLE_SHAPE_SPIRAL: {
                    // Along the arm the distance from the key grows by one pitch per turn, so the
                    // distance plus the part of a turn the LED is at is the same all along one
                    // turn of the arm. The arm's tip is where that equals the radius, and there
                    // is another turn every pitch behind it.
                    int16_t along  = sqrt16(dx * dx + dy * dy) + (((int16_t)atan2_8(dy, dx) * spiral_pitch) >> 8);
                    int16_t behind = radius[r] - along;
                    int16_t turn   = behind <= 0 ? 0 : (behind + spiral_pitch / 2) / spiral_pitch;
                    if (turn > spiral_turns - 1) turn = spiral_turns - 1;
                    offset = turn * spiral_pitch - behind;
                    break;
                }
                case RIPPLE_SHAPE_RADAR:
                    // The beam comes out of the line to the right of the key, goes round once and
                    // ends in that line. The pressed key has no direction: it is lit at the start.
                    offset = (dx * dx + dy * dy <= lane * lane ? 0 : atan2_8(dy, dx)) - radius[r];
                    break;
                default: {
                    int16_t distance = ripple_distance(shape, dx, dy, lane);
                    if (distance < 0) continue;
                    offset = distance - radius[r];
                }
            }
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

bool ripple_linear_effect(effect_params_t* params) {
    return ripple_run(params, &ripple_configs[RIPPLE_LINEAR]);
}

bool ripple_round_effect(effect_params_t* params) {
    return ripple_run(params, &ripple_configs[RIPPLE_ROUND]);
}
