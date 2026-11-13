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
// The single-wave effects start a new wave only when the front of the previous one has reached
// the far end of the keyboard; a key pressed before that starts nothing. The waves they did
// start are never cut short.

#    ifndef RGB_MATRIX_SPLASH_WAVES
#        define RGB_MATRIX_SPLASH_WAVES 24
#    endif

typedef struct {
    uint32_t start;  // g_rgb_timer value when the key was pressed
    uint8_t  x;
    uint8_t  y;
    uint8_t  reach;  // distance from the key to the farthest corner of the keyboard
    uint8_t  hue;    // added to the hue of everything this wave draws
    bool     active;
    bool     solo;   // started while no other solo wave's front was still on the keyboard
} splash_wave_t;

static splash_wave_t splash_waves[RGB_MATRIX_SPLASH_WAVES];
static uint8_t       splash_next       = 0; // slot the next wave goes into; also the oldest slot
static uint8_t       splash_last_solo  = 0; // slot of the newest solo wave, if that slot still holds one
static uint32_t      splash_last_seen  = 0; // press time of the newest key press already handled
static uint8_t       splash_seen_count = 0; // number of presses handled that share that press time
static uint32_t      splash_last_frame = 0;

// How far a wave's front has travelled, in 1/256 of an LED coordinate unit. In whole units this
// is scale16by8(age, speed + 1), what effect_runner_reactive_splash() makes of the hit tracker's
// tick; the factor follows the variant of scale16by8() that lib8tion is built with.
static uint32_t splash_travel_fine(uint32_t age_ms) {
#    if FASTLED_SCALE8_FIXED == 1
    const uint32_t factor = 1 + (uint32_t)qadd8(rgb_matrix_config.speed, 1);
#    else
    const uint32_t factor = qadd8(rgb_matrix_config.speed, 1);
#    endif
    return (age_ms > UINT16_MAX ? UINT16_MAX : age_ms) * factor;
}

static uint16_t splash_travel(uint32_t age_ms) {
    return splash_travel_fine(age_ms) >> 8;
}

static void splash_reset(uint32_t now) {
    for (uint8_t w = 0; w < RGB_MATRIX_SPLASH_WAVES; w++) splash_waves[w].active = false;
    splash_last_seen  = now;
    splash_seen_count = 0;
    splash_last_frame = now;
}

// Fill travel[] with splash_travel_fine() of every wave at the given time; negative for a wave
// that is not drawn.
static void splash_travels(uint32_t time, bool single, int32_t* travel) {
    for (uint8_t w = 0; w < RGB_MATRIX_SPLASH_WAVES; w++) {
        const splash_wave_t* wave  = &splash_waves[w];
        const bool           drawn = wave->active && (wave->solo || !single) && time >= wave->start;
        travel[w]                  = drawn ? (int32_t)splash_travel_fine(time - wave->start) : -1;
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

        const splash_wave_t* previous = &splash_waves[splash_last_solo];
        const bool           solo     = !(previous->active && previous->solo && splash_travel(pressed_at - previous->start) < previous->reach);

        splash_wave_t* wave = &splash_waves[splash_next];
        wave->active        = false; // the slot may still hold the oldest wave: that one ends here
        wave->x             = g_last_hit_tracker.x[j];
        wave->y             = g_last_hit_tracker.y[j];

        // The wave carries on from the colour the other waves show on the key right now.
        int32_t travel[RGB_MATRIX_SPLASH_WAVES];
        splash_travels(pressed_at, single, travel);
        const hsv_t shown = splash_colour_at(wave->x, wave->y, travel, effect_func);
        wave->hue         = shown.v ? shown.h - rgb_matrix_config.hsv.h : 0;

        wave->start = pressed_at;
        // LED coordinates span 0..224 by 0..64.
        int16_t far_x = wave->x > 112 ? wave->x : 224 - wave->x;
        int16_t far_y = wave->y > 32 ? wave->y : 64 - wave->y;
        wave->reach   = sqrt16(far_x * far_x + far_y * far_y);
        wave->active  = true;
        wave->solo    = solo;
        if (solo) splash_last_solo = splash_next;
        splash_next = (splash_next + 1) % RGB_MATRIX_SPLASH_WAVES;
    }
}

// single: draw only the waves that started with the keyboard clear of another front.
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
    splash_travels(now, single, travel);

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
