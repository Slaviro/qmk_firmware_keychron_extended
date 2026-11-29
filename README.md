# Keychron QMK Firmware — Extended

An extended fork of [Keychron/qmk_firmware](https://github.com/Keychron/qmk_firmware) (`2025q3`) synchronized with upstream [qmk/qmk_firmware](https://github.com/qmk/qmk_firmware) (`0.34.8`), adding custom RGB Matrix lighting effects, configurable backlight idle timeout, OpenRGB / VialRGB Direct support over USB, improved built-in Splash behavior, and Keychron Launcher host-ID compatibility.

> Looking for the original Keychron / QMK documentation? See **[README_QMK.md](README_QMK.md)**.

---

## Branch Overview

| Branch | Purpose |
|---|---|
| `extended` *(default)* | Complete build combining upstream QMK sync, custom RGB/timeout features, and USB VialRGB Direct support |
| `qmk_upstream_sync` | Clean Keychron `2025q3` + upstream QMK `0.34.8` base with API compatibility fixes, Mixed RGB region refactor, and ChibiOS submodule forks |
| `feature/rgb-effects` | Custom RGB effects (`Ripple Linear`, `Ripple Round`, `Typing Heatmap Plus`), improved `Splash`, hit-tracker fix, backlight idle timeout, and Launcher host effect ID remapping |
| `feature/openrgb` | USB VialRGB Direct mode (`KEYCHRON_VIALRGB_ENABLE`) for OpenRGB |

---

## Summary of Changes vs. Upstream Repositories

### 1. Upstream QMK Synchronization (`qmk_upstream_sync`)

- **Updated QMK core from `0.30.2` to `0.34.8` (`261e936c14`)**: merged upstream `qmk/qmk_firmware` `master` directly into Keychron's `2025q3` wireless tree while preserving `keyboards/keychron/` and `keyboards/lemokey/`.
- **Keychron API compatibility fixes**:
  - Migrated Keychron Hall Effect / wireless code from removed legacy pin macros to `gpio_*` APIs and static core debounce (`lpm.c`, `analog_matrix_scan.c`, `eeprom_he.c`, `k10_he.c`).
  - Updated Keychron's custom dynamic debounce (`keyboards/keychron/common/debounce/`) to match QMK's current `debounce(raw, cooked, changed)` and `debounce_init(void)` signatures.
  - Fixed `Pixel Flow` and `Pixel Fractal` compilation and low-power `*_init()` hooks.
- **Mixed RGB region filtering refactored into `rgb_matrix.c`**:
  - Introduced scoped region filtering (`RGB_MATRIX_REGIONS_ENABLE`, `rgb_matrix_set_render_region()`) inside `rgb_matrix_set_color()` and `rgb_matrix_set_color_all()`.
  - Removed Keychron's `rgb_matrix_region_set_color()` patches from ~25 upstream `quantum/rgb_matrix/animations/*` files, keeping core animations close to upstream QMK for cleaner future syncs.
- **Self-contained ChibiOS submodules**:
  - Updated `.gitmodules` for `lib/chibios` and `lib/chibios-contrib` to track [Slaviro/ChibiOS](https://github.com/Slaviro/ChibiOS) and [Slaviro/ChibiOS-Contrib](https://github.com/Slaviro/ChibiOS-Contrib) (`keychron-qmk-master` branch), preserving Keychron's HAL patches so `git submodule update --init` works out of the box.
- **K10 Max version bump**: updated `keychron/k10_max/ansi/rgb` reported firmware version to `1.1.2`.

### 2. Lighting & Backlight Enhancements (`feature/rgb-effects`)

- **Ripple Linear & Ripple Round (`RIPPLE_ENABLE = yes`)**:
  - Two key-reactive wave effects (`keyboards/keychron/common/rgb/ripple.c`) with independent per-effect settings stored in EEPROM and editable from VIA.
  - **Linear shapes**: `Columns`, `Cross`, `Row`, `Star`, `Slanted /`, `Slanted \`.
  - **Round shapes**: `Circle`, `Square`, `Diamond`, `Ellipse`, `Spiral` (configurable 1–4 turns), `Radar Beam`.
  - Independent background and wave brightness, wave width (1–4 keys), color modes (`Single Color`, `Random` with background contrast separation, `Rainbow`), inter-wave delay (50 ms steps), and configurable dark outline widths ahead of and behind each wave.
  - Automatically measures horizontal key pitch from `g_led_config.point` (overridable via `RIPPLE_KEY_PITCH_X2`) so wave speed and width scale naturally across form factors.
- **Typing Heatmap Plus (`HEATMAP_PLUS_ENABLE = yes`)**:
  - Implemented in `keyboards/keychron/common/rgb/typing_heatmap_plus.c` with three VIA-selectable modes:
    - **Thermal**: customizable hot endpoint hue, background color/brightness, and speed-controlled cooling.
    - **Random Fade**: each press selects a saturated hue contrasting with both the background and nearby lit keys, sweeps through saturated hues, and smoothly blends back into the background.
    - **Random Fade Classic**: shorter classic fade along the direct path to the background hue.
- **Improved Built-in `Splash` / `Multisplash` & Hit Tracker Fix**:
  - New dedicated runner (`quantum/rgb_matrix/animations/runners/effect_runner_splash.h`) maintaining up to `RGB_MATRIX_SPLASH_WAVES` (default `24`) independent waves so overlapping waves preserve their own colors and never disappear mid-flight.
  - Single-wave `SPLASH` / `SOLID_SPLASH` launches a new front on every keypress while fading the previous front smoothly over `80 ms` instead of abruptly clearing it.
  - Per-region state isolation when running inside Keychron Mixed RGB zones.
  - Fixed hit-tracker aging in `quantum/rgb_matrix/rgb_matrix.c` and `quantum/led_matrix/led_matrix.c` so an expired key hit no longer drops newer hits behind it.
- **Configurable Backlight Idle Timeout (`BACKLIGHT_TIMEOUT_ENABLE = yes`)**:
  - Single VIA-configurable timeout (`0` = never, `1–60` minutes, default `20` min) persisted in EEPROM via `keyboards/keychron/common/kc_settings.c`.
  - Works on both **wireless** Keychron boards (unified across USB, Bluetooth, and 2.4 GHz) and **wired-only** RGB / LED Matrix boards.
- **Keychron Launcher Host Effect ID Compatibility (`KEYCHRON_RGB_HOST_MODES`)**:
  - Optional HID-boundary translation (`keyboards/keychron/common/rgb/rgb_host_modes.c`) that preserves factory effect IDs (including `Per-Key RGB` and `Mixed RGB`) for Keychron Launcher even when additional core and custom RGB effects are enabled.
- **Automatic VIA & Keychron Launcher JSON Generation (`util/keychron_gen_via_json.py`)**:
  - Building any VIA-enabled Keychron RGB Matrix firmware automatically generates matching `via_<target>.json` (full VIA controls) and `via_<target>_launcher.json` (for Keychron Launcher) next to the compiled `.bin` (both in `.build/` and in the repository root, matched by `.gitignore`).
  - Automatically discovers the stock board definition under `keyboards/<brand>/<series>/via_json/` by USB VID/PID. Pass `KEYCHRON_VIA_JSON_AUTO=no` to skip.

### 3. OpenRGB / VialRGB Direct Mode over USB (`feature/openrgb`)

- **USB VialRGB Direct (`KEYCHRON_VIALRGB_ENABLE = yes`)**:
  - Implemented in `keyboards/keychron/common/rgb/openrgb_vialrgb.c` and integrated into QMK's render pipeline via `RGB_MATRIX_DIRECT_ENABLE` (`quantum/rgb_matrix/rgb_matrix.c`).
  - Works with OpenRGB's **QMK VialRGB Device** controller (including the Effects Plugin) on both **wireless** (in Cable/USB mode) and **wired-only** Keychron RGB boards, with no per-keymap boilerplate required.
  - Uses double-buffered RAM-only frames and automatically returns to onboard VIA/Launcher lighting 5 seconds after an OpenRGB animation stops, on any keyboard lighting key press, on a VIA lighting change, or on USB disconnect.
  - Non-VIA keymaps (such as `:default`) compile cleanly with zero RAM overhead even when `KEYCHRON_VIALRGB_ENABLE = yes` is enabled at the board level.
  - Includes host-side protocol tests in [`util/keychron_vialrgb_test/run.sh`](util/keychron_vialrgb_test/run.sh) covering both wireless and wired-only configurations.

### 4. Keychron K10 Max ANSI RGB Reference Configuration

`keyboards/keychron/k10_max/ansi/rgb` is pre-configured as the reference board on `extended`:
- All 49 built-in QMK RGB Matrix animations enabled alongside `Per-Key RGB`, `Mixed RGB`, `Ripple Linear`, `Ripple Round`, and `Typing Heatmap Plus` (56 modes total with `None`).
- Factory host effect IDs preserved for Keychron Launcher via `k10_max_rgb_host_modes.inc`.
- `RIPPLE_ENABLE`, `HEATMAP_PLUS_ENABLE`, `BACKLIGHT_TIMEOUT_ENABLE`, and `KEYCHRON_VIALRGB_ENABLE` enabled in `rules.mk`.
- See [`keyboards/keychron/k10_max/readme.md`](keyboards/keychron/k10_max/readme.md) for OpenRGB setup steps and K10 Max notes.

---

## Enabling Features on Other Keychron Keyboards

All optional features live in `keyboards/keychron/common/` and work on any Keychron / Lemokey board that includes `keyboards/keychron/common/keychron_common.mk` (including boards **without** `KEYCHRON_RGB_ENABLE` and wired-only boards).

Add any combination of these flags to the board's `rules.mk` (or pass them directly to `make`):

```makefile
RIPPLE_ENABLE = yes
HEATMAP_PLUS_ENABLE = yes
BACKLIGHT_TIMEOUT_ENABLE = yes
KEYCHRON_VIALRGB_ENABLE = yes
```

| Flag | Requirements | Notes |
|---|---|---|
| `RIPPLE_ENABLE = yes` | `RGB_MATRIX_ENABLE = yes` and at least one built-in reactive effect (`RGB_MATRIX_KEYREACTIVE_ENABLED`) | Works with or without `KEYCHRON_RGB_ENABLE` |
| `HEATMAP_PLUS_ENABLE = yes` | `RGB_MATRIX_ENABLE = yes` | Works with or without `KEYCHRON_RGB_ENABLE` |
| `BACKLIGHT_TIMEOUT_ENABLE = yes` | `RGB_MATRIX_ENABLE = yes` or `LED_MATRIX_ENABLE = yes` | Works on both wireless (`wireless.mk`/`bluetooth.mk`) and wired-only boards |
| `KEYCHRON_VIALRGB_ENABLE = yes` | `RGB_MATRIX_ENABLE = yes` (active when `VIA_ENABLE = yes`) | Works on both wireless (USB mode) and wired-only boards |

**EEPROM note:** enabling `KC_SETTINGS_ENABLE` (pulled in by `RIPPLE_ENABLE`, `HEATMAP_PLUS_ENABLE`, or `BACKLIGHT_TIMEOUT_ENABLE`) uses 12 bytes at the end of `EECONFIG_KB_DATA_SIZE`. `RIPPLE_ENABLE` and `HEATMAP_PLUS_ENABLE` also reserve the last 32 bytes of EEPROM via `DYNAMIC_KEYMAP_EEPROM_MAX_ADDR`.

---

## Building and Testing

Clone with submodules (so the patched `ChibiOS` and `ChibiOS-Contrib` forks are fetched automatically):

```bash
git clone --recurse-submodules https://github.com/Slaviro/qmk_firmware_keychron_extended.git
cd qmk_firmware_keychron_extended
```

Build the K10 Max ANSI RGB firmware (also automatically generates `via_keychron_k10_max_ansi_rgb_keychron.json` and `via_keychron_k10_max_ansi_rgb_keychron_launcher.json`):

```bash
make keychron/k10_max/ansi/rgb:keychron
```

Or enable features on another Keychron board directly from the command line:

```bash
make keychron/q1_max/ansi_encoder:keychron \
  RIPPLE_ENABLE=yes HEATMAP_PLUS_ENABLE=yes BACKLIGHT_TIMEOUT_ENABLE=yes KEYCHRON_VIALRGB_ENABLE=yes
```

To generate a VIA or Launcher JSON manually for any built board:

```bash
python3 util/keychron_gen_via_json.py . keychron/k10_max/ansi/rgb keychron auto via_custom.json
python3 util/keychron_gen_via_json.py --launcher . keychron/k10_max/ansi/rgb keychron auto via_launcher.json
```

Run the host-side VialRGB protocol tests (wireless + wired-only):

```bash
sh util/keychron_vialrgb_test/run.sh
```

For full QMK environment setup and flashing instructions, see **[README_QMK.md](README_QMK.md)** and the [QMK Documentation](https://docs.qmk.fm/).

---

## License

Licensed under the [GNU General Public License v2.0](LICENSE) or later, matching [qmk/qmk_firmware](https://github.com/qmk/qmk_firmware) and [Keychron/qmk_firmware](https://github.com/Keychron/qmk_firmware).
