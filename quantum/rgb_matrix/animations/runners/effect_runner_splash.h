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
// effect function, and an LED shows the wave that is brightest on it, which is the one whose
// front passed it last. Every wave therefore keeps its own colours from start to finish.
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
    bool     active;
    bool     solo;   // started while no other solo wave's front was still on the keyboard
} splash_wave_t;

static splash_wave_t splash_waves[RGB_MATRIX_SPLASH_WAVES];
static uint8_t       splash_next       = 0; // slot the next wave goes into; also the oldest slot
static uint8_t       splash_last_solo  = 0; // slot of the newest solo wave, if that slot still holds one
static uint32_t      splash_last_seen  = 0; // press time of the newest key press already handled
static uint8_t       splash_seen_count = 0; // number of presses handled that share that press time
static uint32_t      splash_last_frame = 0;

// How far a wave's front has travelled, in LED coordinate units; the same scale the hit tracker's
// tick has in effect_runner_reactive_splash().
static uint16_t splash_travel(uint32_t age_ms) {
    return scale16by8(age_ms > UINT16_MAX ? UINT16_MAX : age_ms, qadd8(rgb_matrix_config.speed, 1));
}

static void splash_reset(uint32_t now) {
    for (uint8_t w = 0; w < RGB_MATRIX_SPLASH_WAVES; w++) splash_waves[w].active = false;
    splash_last_seen  = now;
    splash_seen_count = 0;
    splash_last_frame = now;
}

// Start waves for key presses that arrived since the previous frame. The tracker counts a
// press from the frame before it, so presses made between the same two frames share a press
// time; they are told apart by their number.
static void splash_collect(uint32_t now) {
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
        wave->start         = pressed_at;
        wave->x             = g_last_hit_tracker.x[j];
        wave->y             = g_last_hit_tracker.y[j];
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
        splash_collect(now);
        splash_last_frame = now;
    }

    uint16_t travel[RGB_MATRIX_SPLASH_WAVES] = {0};
    for (uint8_t w = 0; w < RGB_MATRIX_SPLASH_WAVES; w++) {
        if (!splash_waves[w].active) continue;
        const uint32_t age = now - splash_waves[w].start;
        travel[w]          = splash_travel(age);
        // A splash fades over 255 units behind its front; after that it draws nothing anywhere.
        if (travel[w] > (uint16_t)splash_waves[w].reach + 255 || age >= UINT16_MAX) splash_waves[w].active = false;
    }

    for (uint8_t i = led_min; i < led_max; i++) {
        RGB_MATRIX_TEST_LED_FLAGS();
        hsv_t best = rgb_matrix_config.hsv;
        best.v     = 0;
        for (uint8_t w = 0; w < RGB_MATRIX_SPLASH_WAVES; w++) {
            if (!splash_waves[w].active || (single && !splash_waves[w].solo)) continue;
            int16_t dx   = g_led_config.point[i].x - splash_waves[w].x;
            int16_t dy   = g_led_config.point[i].y - splash_waves[w].y;
            uint8_t dist = sqrt16(dx * dx + dy * dy);
            hsv_t   hsv  = rgb_matrix_config.hsv;
            hsv.v        = 0;
            hsv          = effect_func(hsv, dx, dy, dist, travel[w]);
            if (hsv.v > best.v) best = hsv;
        }
        best.v    = scale8(best.v, rgb_matrix_config.hsv.v);
        rgb_t rgb = rgb_matrix_hsv_to_rgb(best);
        rgb_matrix_set_color(i, rgb.r, rgb.g, rgb.b);
    }
    return rgb_matrix_check_finished_leds(led_max);
}

#endif // RGB_MATRIX_KEYREACTIVE_ENABLED
