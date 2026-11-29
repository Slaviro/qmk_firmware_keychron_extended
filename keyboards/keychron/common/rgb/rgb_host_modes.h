// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef KEYCHRON_RGB_HOST_MODES
uint8_t kc_rgb_host_to_matrix(uint8_t mode);
uint8_t kc_rgb_matrix_to_host(uint8_t mode);

#    ifdef VIA_ENABLE
bool kc_rgb_matrix_via_command(uint8_t *data, uint8_t length);
#    endif
#else
static inline uint8_t kc_rgb_host_to_matrix(uint8_t mode) {
    return mode;
}

static inline uint8_t kc_rgb_matrix_to_host(uint8_t mode) {
    return mode;
}
#endif
