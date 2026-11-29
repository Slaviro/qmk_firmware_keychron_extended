// Copyright 2026 Vyacheslav Krenev
// SPDX-License-Identifier: GPL-2.0-or-later

// The EEPROM space used by kc_settings.c. Only preprocessor definitions here: this file is
// pulled into config.h, which assembler sources include too.

#pragma once

// Stored layout, at EECONFIG_BASE_KC_SETTINGS:
//   0      storage layout marker (see via_init_kb() in kc_settings.c)
//   1      version of this block
//   2..10  ripple_config_t of Ripple Round
//   11     backlight idle timeout in minutes, 0 = never
//
// This block cannot grow: VIA's keymap follows the keyboard's data, so a larger block would
// move the keymap and every stored key would be wrong.
#define EECONFIG_SIZE_KC_SETTINGS 12

// Further settings go into a second block, the last KC_SETTINGS_TAIL_SIZE bytes of the EEPROM.
// VIA's macros are the last thing stored and take all the space up to the end, so they are
// told to stop that much earlier; nothing else moves.
//   0      version of the tail block
//   1..9   ripple_config_t of Ripple Linear
//   10     ripple_shape_config_t
//   11..12 Typing Heatmap Plus storage tag and version
//   13..15 Typing Heatmap Plus background HSV
//   16     Typing Heatmap Plus mode (since version 2)
//   17..   free
#if defined(RIPPLE_ENABLE) || defined(HEATMAP_PLUS_ENABLE)
#    define KC_SETTINGS_TAIL_SIZE 32
#    ifdef DYNAMIC_KEYMAP_EEPROM_MAX_ADDR
#        error "Keychron lighting settings reserve the end of EEPROM and set DYNAMIC_KEYMAP_EEPROM_MAX_ADDR"
#    endif
#    define DYNAMIC_KEYMAP_EEPROM_MAX_ADDR (TOTAL_EEPROM_BYTE_COUNT - 1 - KC_SETTINGS_TAIL_SIZE)
#endif
