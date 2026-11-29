// SPDX-License-Identifier: GPL-2.0-or-later

#include "rgb_matrix.h"
#include "rgb_host_modes.h"

// Translate only at the HID boundary. Rendering and EEPROM use the QMK enum.
static const uint8_t host_modes[] = {
#define RGB_HOST_MODE(mode) mode,
#include KEYCHRON_RGB_HOST_MODES
#undef RGB_HOST_MODE
};

_Static_assert(sizeof(host_modes) == RGB_MATRIX_EFFECT_MAX, "Each RGB matrix effect must have a host ID");

uint8_t kc_rgb_host_to_matrix(uint8_t mode) {
    return mode < sizeof(host_modes) ? host_modes[mode] : UINT8_MAX;
}

uint8_t kc_rgb_matrix_to_host(uint8_t mode) {
    for (uint8_t i = 0; i < sizeof(host_modes); ++i) {
        if (host_modes[i] == mode) {
            return i;
        }
    }
    return RGB_MATRIX_NONE;
}

#ifdef VIA_ENABLE
#    include "via.h"

bool kc_rgb_matrix_via_command(uint8_t *data, uint8_t length) {
    if (length < 3 || data[1] != id_qmk_rgb_matrix_channel || data[2] != id_qmk_rgb_matrix_effect) {
        return false;
    }

    if (length < 4) {
        data[0] = id_unhandled;
    } else if (data[0] == id_custom_get_value) {
        via_qmk_rgb_matrix_command(data, length);
        data[3] = kc_rgb_matrix_to_host(data[3]);
    } else {
        const uint8_t host_mode = data[3];
        const uint8_t mode      = kc_rgb_host_to_matrix(host_mode);
        if (mode == UINT8_MAX) {
            data[0] = id_unhandled;
        } else {
            data[3] = mode;
            via_qmk_rgb_matrix_command(data, length);
            data[3] = host_mode;
        }
    }
    return true;
}
#endif
