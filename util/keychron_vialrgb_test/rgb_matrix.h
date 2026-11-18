// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "color.h"

#define MATRIX_ROWS 6
#define MATRIX_COLS 20
#define RGB_MATRIX_LED_COUNT 108
#define RGB_MATRIX_MAXIMUM_BRIGHTNESS 255
#define NO_LED 255

typedef struct {
    uint8_t x, y;
} led_point_t;

typedef struct {
    uint8_t     matrix_co[MATRIX_ROWS][MATRIX_COLS];
    led_point_t point[RGB_MATRIX_LED_COUNT];
    uint8_t     flags[RGB_MATRIX_LED_COUNT];
} led_config_t;

extern led_config_t g_led_config;
hsv_t               rgb_matrix_get_hsv(void);
uint8_t             rgb_matrix_get_speed(void);
void                rgb_matrix_set_color(int index, uint8_t r, uint8_t g, uint8_t b);
