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
// The single-wave effects start a new front on each press. The previous front stops in place
// and the light it has already drawn fades out. Only the newest front continues to spread.

#    ifndef RGB_MATRIX_SPLASH_WAVES
#        define RGB_MATRIX_SPLASH_WAVES 24
#    endif

#    define SPLASH_FADE_MS 80

typedef struct {
    uint32_t start;       // g_rgb_timer value at which the wave set off
    uint16_t stopped_age; // UINT16_MAX while the front is still moving
    uint16_t stopped_distance;
    uint8_t  x;
    uint8_t  y;
    uint8_t  reach;  // distance from the key to the farthest corner of the keyboard
    uint8_t  hue;    // added to the hue of everything this wave draws
    bool     active;
} splash_wave_t;

typedef struct {
    splash_wave_t waves[RGB_MATRIX_SPLASH_WAVES];
    uint8_t       next; // next slot to use, replacing the oldest wave
    uint8_t       last;
    uint32_t      last_seen; // press time of the newest press already handled
    uint8_t       seen_count; // number of handled presses sharing that time
    uint32_t      last_frame;
} splash_state_t;

typedef struct {
    int32_t travel; // negative when the wave draws nothing
    uint8_t opacity;
} splash_sample_t;

#    ifdef RGB_MATRIX_REGIONS_ENABLE
static splash_state_t splash_states[2];
#    else
static splash_state_t splash_states[1];
#    endif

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

static void splash_reset(splash_state_t* state, uint32_t now) {
    for (uint8_t w = 0; w < RGB_MATRIX_SPLASH_WAVES; w++) state->waves[w].active = false;
    state->last_seen  = now;
    state->seen_count = 0;
    state->last_frame = now;
}

static void splash_sample(const splash_state_t* state, uint32_t time, splash_sample_t* samples) {
    for (uint8_t w = 0; w < RGB_MATRIX_SPLASH_WAVES; w++) {
        const splash_wave_t* wave = &state->waves[w];
        splash_sample_t*     sample = &samples[w];
        sample->travel              = -1;
        if (!wave->active || time < wave->start) continue;

        const uint32_t age = time - wave->start;
        if (wave->stopped_age != UINT16_MAX && age >= wave->stopped_age) {
            const uint32_t fade_age = age - wave->stopped_age;
            if (fade_age >= SPLASH_FADE_MS) continue;
            sample->travel  = (int32_t)wave->stopped_distance << 8;
            sample->opacity = UINT8_MAX - (fade_age * UINT8_MAX / SPLASH_FADE_MS);
        } else if (age < UINT16_MAX) {
            const uint32_t travel = splash_travel_fine(age);
            // The light dies out within 255 units behind the front.
            if ((travel >> 8) <= (uint32_t)wave->reach + UINT8_MAX) {
                sample->travel  = travel;
                sample->opacity = UINT8_MAX;
            }
        }
    }
}

// Use the brightest wave at each LED. For moving waves the precise distance behind the front
// decides their order, so overlap does not change the colour at an LED as waves advance together.
static hsv_t splash_colour_at(const splash_state_t* state, uint8_t x, uint8_t y, const splash_sample_t* samples, reactive_splash_f effect_func) {
    hsv_t hsv = rgb_matrix_config.hsv;
    hsv.v     = 0;

    uint32_t brightest = 0;
    uint8_t  best = 0, best_dist = 0;
    int16_t  best_dx = 0, best_dy = 0;
    for (uint8_t w = 0; w < RGB_MATRIX_SPLASH_WAVES; w++) {
        if (samples[w].travel < 0) continue;
        int16_t dx     = (int16_t)x - state->waves[w].x;
        int16_t dy     = (int16_t)y - state->waves[w].y;
        uint8_t dist   = sqrt16(dx * dx + dy * dy);
        int32_t behind = samples[w].travel - ((int32_t)dist << 8);
        const int32_t fade_distance = (int32_t)UINT8_MAX << 8;
        if (behind < 0 || behind >= fade_distance) continue;
        const uint32_t brightness = (fade_distance - behind) * samples[w].opacity;
        if (brightness <= brightest) continue;
        brightest = brightness;
        best      = w;
        best_dist = dist;
        best_dx   = dx;
        best_dy   = dy;
    }
    if (!brightest) return hsv;

    hsv = effect_func(hsv, best_dx, best_dy, best_dist, samples[best].travel >> 8);
    hsv.h += state->waves[best].hue;
    if (samples[best].opacity != UINT8_MAX) hsv.v = scale8(hsv.v, samples[best].opacity);
    return hsv;
}

static void splash_start(splash_state_t* state, uint8_t x, uint8_t y, uint32_t time, bool single, reactive_splash_f effect_func) {
    splash_wave_t* previous     = &state->waves[state->last];
    const uint32_t previous_age = time - previous->start;
    if (single && previous->active && previous_age < UINT16_MAX) {
        previous->stopped_age      = previous_age;
        previous->stopped_distance = splash_travel(previous_age);
    }

    splash_wave_t* wave = &state->waves[state->next];
    wave->active        = false; // the slot may still hold the oldest wave: that one ends here
    wave->x             = x;
    wave->y             = y;

    // The wave carries on from the colour the other waves show on the key at this moment.
    splash_sample_t samples[RGB_MATRIX_SPLASH_WAVES];
    splash_sample(state, time, samples);
    const hsv_t shown = splash_colour_at(state, x, y, samples, effect_func);
    wave->hue         = shown.v ? shown.h - rgb_matrix_config.hsv.h : 0;

    wave->start       = time;
    wave->stopped_age = UINT16_MAX;
    // LED coordinates span 0..224 by 0..64.
    int16_t far_x = x > 112 ? x : 224 - x;
    int16_t far_y = y > 32 ? y : 64 - y;
    wave->reach   = sqrt16(far_x * far_x + far_y * far_y);
    wave->active  = true;
    state->last   = state->next;
    state->next   = (state->next + 1) % RGB_MATRIX_SPLASH_WAVES;
}

// Start waves for key presses that arrived since the previous frame. The tracker counts a
// press from the frame before it, so presses made between the same two frames share a press
// time; they are told apart by their number.
static void splash_collect(splash_state_t* state, uint32_t now, bool single, reactive_splash_f effect_func) {
    uint8_t at_last_seen = 0;
    for (uint8_t j = 0; j < g_last_hit_tracker.count; j++) {
        uint16_t tick = g_last_hit_tracker.tick[j];
        // Old entries can linger in the tracker with a stale tick; only fresh presses start waves.
        if (tick > 250 || tick > now) continue;
        uint32_t pressed_at = now - tick;
        if (pressed_at < state->last_seen) continue;
        if (pressed_at == state->last_seen) {
            if (++at_last_seen <= state->seen_count) continue;
            state->seen_count = at_last_seen;
        } else {
            state->last_seen  = pressed_at;
            state->seen_count = at_last_seen = 1;
        }

        splash_start(state, g_last_hit_tracker.x[j], g_last_hit_tracker.y[j], pressed_at, single, effect_func);
    }
}

// single: one wave front at a time; see the top of the file.
bool effect_runner_splash(bool single, effect_params_t* params, reactive_splash_f effect_func) {
    RGB_MATRIX_USE_LIMITS(led_min, led_max);

#    ifdef RGB_MATRIX_REGIONS_ENABLE
    splash_state_t* state = &splash_states[rgb_matrix_get_render_region() == 1];
#    else
    splash_state_t* state = &splash_states[0];
#    endif
    const uint32_t now = g_rgb_timer;
    if (params->init || now < state->last_frame) {
        // Effect just selected, or the timer restarted (wake from sleep): forget everything.
        splash_reset(state, now);
    }
    if (params->iter == 0) {
        splash_collect(state, now, single, effect_func);
        state->last_frame = now;
    }

    splash_sample_t samples[RGB_MATRIX_SPLASH_WAVES];
    splash_sample(state, now, samples);
    for (uint8_t w = 0; w < RGB_MATRIX_SPLASH_WAVES; w++) {
        if (samples[w].travel < 0) state->waves[w].active = false;
    }

    for (uint8_t i = led_min; i < led_max; i++) {
        RGB_MATRIX_TEST_LED_FLAGS();
        hsv_t hsv = splash_colour_at(state, g_led_config.point[i].x, g_led_config.point[i].y, samples, effect_func);
        hsv.v     = scale8(hsv.v, rgb_matrix_config.hsv.v);
        rgb_t rgb = rgb_matrix_hsv_to_rgb(hsv);
        rgb_matrix_set_color(i, rgb.r, rgb.g, rgb.b);
    }
    return rgb_matrix_check_finished_leds(led_max);
}

#endif // RGB_MATRIX_KEYREACTIVE_ENABLED
