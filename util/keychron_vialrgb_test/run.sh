#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
set -eu

root=$(cd "$(dirname "$0")/../.." && pwd)
here="$root/util/keychron_vialrgb_test"
board="$root/keyboards/keychron/k10_max/ansi/rgb"
build=$(mktemp -d)
trap 'rm -rf "$build"' EXIT

# Use the LED map compiled into the ANSI RGB firmware.
sed -n '/^led_config_t g_led_config = {/,/^};/p' "$board/rgb.c" >"$build/led_config.inc"
cc -std=gnu11 -Wall -Wextra -Werror -Wno-unused-parameter -Wno-old-style-declaration \
    -DRAW_EPSIZE=32 -DVIA_ENABLE -DLK_WIRELESS_ENABLE \
    -I"$here" -I"$build" -I"$root/quantum" -I"$root/platforms" \
    -I"$root/tmk_core/protocol" -I"$root/keyboards/keychron/common/wireless" \
    "$here/test.c" "$root/quantum/color.c" \
    "$root/keyboards/keychron/common/rgb/openrgb_vialrgb.c" -o "$build/test_wireless"
"$build/test_wireless"

# Also verify wired-only builds (without wireless headers or transport.h).
cc -std=gnu11 -Wall -Wextra -Werror -Wno-unused-parameter -Wno-old-style-declaration \
    -DRAW_EPSIZE=32 -DVIA_ENABLE \
    -I"$here" -I"$build" -I"$root/quantum" -I"$root/platforms" \
    -I"$root/tmk_core/protocol" \
    "$here/test.c" "$root/quantum/color.c" \
    "$root/keyboards/keychron/common/rgb/openrgb_vialrgb.c" -o "$build/test_wired"
"$build/test_wired"
