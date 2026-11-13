#pragma once

#ifdef RGB_MATRIX_KEYREACTIVE_ENABLED

// Runner for the splash effects (SPLASH, MULTISPLASH and their SOLID variants).
//
// effect_runner_reactive_splash() draws straight from the hit tracker and lets the effect
// function accumulate over all hits. For splashes that has two visible faults:
//
//   - the single-wave effects draw only the newest hit, so every key press wipes the wave
//     that was still travelling;
//   - with several waves, SPLASH_math adds every wave's hue offset together, so where waves
//     overlap the colour cycles several times faster than a single wave does, and the tracker
//     keeps only LED_HITS_TO_REMEMBER hits, so an older wave can vanish in mid-flight.
//
// Here the waves live in a list of their own. Each wave is computed separately with the same
// effect function, and an LED shows the wave whose front passed it last, which is the one that
// is brightest on it. Every wave therefore keeps its own colours from start to finish.
//
// A new wave starts with the colour the pressed key is showing at that moment and carries on
// from there. So a wave on a dark keyboard starts with the configured colour as it always did,
// while under steady typing the colours keep moving round the wheel instead of every fresh
// wave starting them over.
//
// The single-wave effects have one front under way at a time. A key pressed while a front is
// still crossing the keyboard waits: its wave starts at the moment that front gets to the far
// end. Only the newest such press is kept, so the waves cannot fall further and further behind
// the typing, and the last key pressed always gets its wave. No wave is ever cut short.

#    ifndef RGB_MATRIX_SPLASH_WAVES
#        define RGB_MATRIX_SPLASH_WAVES 24
#    endif

typedef struct {
    uint32_t start;  // g_rgb_timer value at which the wave set off
    uint8_t  x;
    uint8_t  y;
    uint8_t  reach;  // distance from the key to the farthest corner of the keyboard
    uint8_t  hue;    // added to the hue of everything this wave draws
    bool     active;
} splash_wave_t;

static splash_wave_t splash_waves[RGB_MATRIX_SPLASH_WAVES];
static uint8_t       splash_next       = 0; // slot the next wave goes into; also the oldest slot
static uint8_t       splash_last       = 0; // slot of the newest wave, if that slot still holds one
static uint32_t      splash_last_seen  = 0; // press time of the newest key press already handled
static uint8_t       splash_seen_count = 0; // number of presses handled that share that press time
static uint32_t      splash_last_frame = 0;
// Single-wave effects: the key press waiting for the front under way to finish.
static bool    splash_waiting = false;
static uint8_t splash_waiting_x, splash_waiting_y;

// The front moves this many 1/256 of an LED coordinate unit per millisecond. In whole units the
// distance is scale16by8(age, speed + 1), what effect_runner_reactive_splash() makes of the hit
// tracker's tick; the factor follows the variant of scale16by8() that lib8tion is built with.
static uint32_t splash_pace(void) {
#    if FASTLED_SCALE8_FIXED == 1
    return 1 + (uint32_t)qadd8(rgb_matrix_config.speed, 1);
#    else
    return qadd8(rgb_matrix_config.speed, 1);
#    endif
}

// How far a wave's front has travelled, in 1/256 of an LED coordinate unit.
static uint32_t splash_travel_fine(uint32_t age_ms) {
    return (age_ms > UINT16_MAX ? UINT16_MAX : age_ms) * splash_pace();
}

static uint16_t splash_travel(uint32_t age_ms) {
    return splash_travel_fine(age_ms) >> 8;
}

static void splash_reset(uint32_t now) {
    for (uint8_t w = 0; w < RGB_MATRIX_SPLASH_WAVES; w++) splash_waves[w].active = false;
    splash_last_seen  = now;
    splash_seen_count = 0;
    splash_last_frame = now;
    splash_waiting    = false;
}

// Fill travel[] with splash_travel_fine() of every wave at the given time; negative for a slot
// that holds no wave.
static void splash_travels(uint32_t time, int32_t* travel) {
    for (uint8_t w = 0; w < RGB_MATRIX_SPLASH_WAVES; w++) {
        const splash_wave_t* wave = &splash_waves[w];
        travel[w]                 = wave->active && time >= wave->start ? (int32_t)splash_travel_fine(time - wave->start) : -1;
    }
}

// The colour at x, y: that of the wave whose front went past there last; v is 0 where no wave
// lights that spot. The wave is chosen by the unrounded distances. The gap between two waves
// in those stays the same from frame to frame, so an LED that two waves light equally does
// not flip between their colours.
static hsv_t splash_colour_at(uint8_t x, uint8_t y, const int32_t* travel, reactive_splash_f effect_func) {
    hsv_t hsv = rgb_matrix_config.hsv;
    hsv.v     = 0;

    int32_t least = INT32_MAX; // how far behind its front the chosen wave has this spot
    uint8_t best  = 0, best_dist = 0;
    int16_t best_dx = 0, best_dy = 0;
    for (uint8_t w = 0; w < RGB_MATRIX_SPLASH_WAVES; w++) {
        if (travel[w] < 0) continue;
        int16_t dx     = (int16_t)x - splash_waves[w].x;
        int16_t dy     = (int16_t)y - splash_waves[w].y;
        uint8_t dist   = sqrt16(dx * dx + dy * dy);
        int32_t behind = travel[w] - ((int32_t)dist << 8);
        if (behind < 0 || behind >= least) continue;
        least     = behind;
        best      = w;
        best_dist = dist;
        best_dx   = dx;
        best_dy   = dy;
    }
    if (least == INT32_MAX) return hsv;

    hsv = effect_func(hsv, best_dx, best_dy, best_dist, travel[best] >> 8);
    hsv.h += splash_waves[best].hue;
    return hsv;
}

static void splash_start(uint8_t x, uint8_t y, uint32_t time, reactive_splash_f effect_func) {
    splash_wave_t* wave = &splash_waves[splash_next];
    wave->active        = false; // the slot may still hold the oldest wave: that one ends here
    wave->x             = x;
    wave->y             = y;

    // The wave carries on from the colour the other waves show on the key at this moment.
    int32_t travel[RGB_MATRIX_SPLASH_WAVES];
    splash_travels(time, travel);
    const hsv_t shown = splash_colour_at(x, y, travel, effect_func);
    wave->hue         = shown.v ? shown.h - rgb_matrix_config.hsv.h : 0;

    wave->start = time;
    // LED coordinates span 0..224 by 0..64.
    int16_t far_x = x > 112 ? x : 224 - x;
    int16_t far_y = y > 32 ? y : 64 - y;
    wave->reach   = sqrt16(far_x * far_x + far_y * far_y);
    wave->active  = true;
    splash_last   = splash_next;
    splash_next   = (splash_next + 1) % RGB_MATRIX_SPLASH_WAVES;
}

// Is the front of the newest wave still on its way across the keyboard at the given time?
static bool splash_front_under_way(uint32_t time) {
    const splash_wave_t* last = &splash_waves[splash_last];
    return last->active && time >= last->start && splash_travel(time - last->start) < last->reach;
}

// Single-wave effects: start the wave of the waiting key press if the front it waits for has
// got to the far end by the given time. The wave sets off at the moment the front arrived, not
// at the frame that notices it, so that waves follow each other at an even pace.
static void splash_start_waiting(uint32_t time, reactive_splash_f effect_func) {
    if (!splash_waiting || splash_front_under_way(time)) return;
    const splash_wave_t* last    = &splash_waves[splash_last];
    uint32_t             arrived = time;
    if (last->active) {
        // the first millisecond at which splash_travel() is no less than the reach
        arrived = last->start + (((uint32_t)last->reach << 8) + splash_pace() - 1) / splash_pace();
        if (arrived > time) arrived = time;
    }
    splash_waiting = false;
    splash_start(splash_waiting_x, splash_waiting_y, arrived, effect_func);
}

// Start waves for key presses that arrived since the previous frame. The tracker counts a
// press from the frame before it, so presses made between the same two frames share a press
// time; they are told apart by their number.
static void splash_collect(uint32_t now, bool single, reactive_splash_f effect_func) {
    uint8_t at_last_seen = 0;
    for (uint8_t j = 0; j < g_last_hit_tracker.count; j++) {
        uint16_t tick = g_last_hit_tracker.tick[j];
        // Old entries can linger in the tracker with a stale tick; only fresh presses start waves.
        if (tick > 250 || tick > now) continue;
        uint32_t pressed_at = now - tick;
        if (pressed_at < splash_last_seen) continue;
        if (pressed_at == splash_last_seen) {
            if (++at_last_seen <= splash_seen_count) continue;
            splash_seen_count = at_last_seen;
        } else {
            splash_last_seen  = pressed_at;
            splash_seen_count = at_last_seen = 1;
        }

        if (single) {
            splash_start_waiting(pressed_at, effect_func);
            if (splash_front_under_way(pressed_at)) {
                splash_waiting   = true;
                splash_waiting_x = g_last_hit_tracker.x[j];
                splash_waiting_y = g_last_hit_tracker.y[j];
                continue;
            }
        }
        splash_start(g_last_hit_tracker.x[j], g_last_hit_tracker.y[j], pressed_at, effect_func);
    }
    if (single) splash_start_waiting(now, effect_func);
}

// single: one wave front at a time; see the top of the file.
bool effect_runner_splash(bool single, effect_params_t* params, reactive_splash_f effect_func) {
    RGB_MATRIX_USE_LIMITS(led_min, led_max);

    const uint32_t now = g_rgb_timer;
    if (params->init || now < splash_last_frame) {
        // Effect just selected, or the timer restarted (wake from sleep): forget everything.
        splash_reset(now);
    }
    if (params->iter == 0) {
        splash_collect(now, single, effect_func);
        splash_last_frame = now;
    }

    for (uint8_t w = 0; w < RGB_MATRIX_SPLASH_WAVES; w++) {
        if (!splash_waves[w].active) continue;
        const uint32_t age = now - splash_waves[w].start;
        // A splash fades over 255 units behind its front; after that it draws nothing anywhere.
        if (splash_travel(age) > (uint16_t)splash_waves[w].reach + 255 || age >= UINT16_MAX) splash_waves[w].active = false;
    }
    int32_t travel[RGB_MATRIX_SPLASH_WAVES];
    splash_travels(now, travel);

    for (uint8_t i = led_min; i < led_max; i++) {
        RGB_MATRIX_TEST_LED_FLAGS();
        hsv_t hsv = splash_colour_at(g_led_config.point[i].x, g_led_config.point[i].y, travel, effect_func);
        hsv.v     = scale8(hsv.v, rgb_matrix_config.hsv.v);
        rgb_t rgb = rgb_matrix_hsv_to_rgb(hsv);
        rgb_matrix_set_color(i, rgb.r, rgb.g, rgb.b);
    }
    return rgb_matrix_check_finished_leds(led_max);
}

#endif // RGB_MATRIX_KEYREACTIVE_ENABLED
