// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "rgb_matrix.h"

enum typing_heatmap_plus_mode {
    HEATMAP_PLUS_THERMAL,
    HEATMAP_PLUS_RANDOM_FADE,
    HEATMAP_PLUS_RANDOM_FADE_CLASSIC,
    HEATMAP_PLUS_MODE_COUNT,
};

extern hsv_t   typing_heatmap_plus_background;
extern uint8_t typing_heatmap_plus_mode;

void typing_heatmap_plus_keypress(uint8_t row, uint8_t col);
bool typing_heatmap_plus_effect(effect_params_t *params);
