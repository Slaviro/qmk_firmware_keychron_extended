// Copyright 2026 Vyacheslav Krenev
// SPDX-License-Identifier: GPL-2.0-or-later

// Size of the EEPROM block used by kc_settings.c. Only preprocessor definitions here: this file
// is pulled into config.h, which assembler sources include too.

#pragma once

// Stored layout, at EECONFIG_BASE_KC_SETTINGS:
//   0      storage layout marker (see via_init_kb() in kc_settings.c)
//   1      version of this block
//   2..8   ripple_config_t
//   9      backlight idle timeout in minutes, 0 = never
//   10..11 spare
#define EECONFIG_SIZE_KC_SETTINGS 12
