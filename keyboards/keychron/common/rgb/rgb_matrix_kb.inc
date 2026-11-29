/* Copyright 2024 ~ 2025 @ Keychron (https://www.keychron.com)
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <http://www.gnu.org/licenses/>.
 */

#ifdef KEYCHRON_RGB_ENABLE
#    include "rgb_matrix_kb_config.h"
#endif

#if defined(KEYCHRON_RGB_ENABLE) && defined(EECONFIG_SIZE_CUSTOM_RGB)
RGB_MATRIX_EFFECT(PER_KEY_RGB)
RGB_MATRIX_EFFECT(MIXED_RGB)
#endif
#ifdef RIPPLE_ENABLE
// Keep these after MIXED_RGB: effects from MIXED_RGB onwards cannot be used inside a mixed layout.
RGB_MATRIX_EFFECT(RIPPLE_LINEAR)
RGB_MATRIX_EFFECT(RIPPLE_ROUND)
#endif
#ifdef HEATMAP_PLUS_ENABLE
RGB_MATRIX_EFFECT(TYPING_HEATMAP_PLUS)
#endif

#ifdef RGB_MATRIX_CUSTOM_EFFECT_IMPLS

#    if defined(KEYCHRON_RGB_ENABLE) && defined(EECONFIG_SIZE_CUSTOM_RGB)
bool PER_KEY_RGB(effect_params_t *params) {
    extern bool per_key_rgb(effect_params_t * params);
    return per_key_rgb(params);
}

bool MIXED_RGB(effect_params_t *params) {
    extern bool mixed_rgb(effect_params_t * params);
    return mixed_rgb(params);
}
#    endif

#    ifdef RIPPLE_ENABLE
bool RIPPLE_LINEAR(effect_params_t *params) {
    extern bool ripple_linear_effect(effect_params_t * params);
    return ripple_linear_effect(params);
}

bool RIPPLE_ROUND(effect_params_t *params) {
    extern bool ripple_round_effect(effect_params_t * params);
    return ripple_round_effect(params);
}
#    endif

#    ifdef HEATMAP_PLUS_ENABLE
#        include "typing_heatmap_plus.h"

bool TYPING_HEATMAP_PLUS(effect_params_t *params) {
    return typing_heatmap_plus_effect(params);
}
#    endif

#endif
