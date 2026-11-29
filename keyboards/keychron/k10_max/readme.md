# Keychron K10 Max

![Keychron K10 Max](https://cdn.shopify.com/s/files/1/0059/0630/1017/files/K10-Max-1.jpg)

A customizable 108-key full-size keyboard.

* Keyboard Maintainer: [Keychron](https://github.com/keychron)
* Hardware Supported: Keychron K10 Max
* Hardware Availability: [Keychron K10 Max QMK/VIA Wireless Custom Mechanical Keyboard](https://www.keychron.com/products/keychron-k10-max-qmk-wireless-mechanical-keyboard)

## Option A: Build And Flash Firmware

Make example for this keyboard (after setting up your build environment):

    make keychron/k10_max/ansi/rgb:keychron
    make keychron/k10_max/ansi/white:keychron
    make keychron/k10_max/iso/rgb:keychron
    make keychron/k10_max/iso/white:keychron
    make keychron/k10_max/jis/rgb:keychron
    make keychron/k10_max/jis/white:keychron

Flashing example for this keyboard:

    make keychron/k10_max/ansi/rgb:keychron:flash
    make keychron/k10_max/ansi/white:keychron:flash
    make keychron/k10_max/iso/rgb:keychron:flash
    make keychron/k10_max/iso/white:keychron:flash
    make keychron/k10_max/jis/rgb:keychron:flash
    make keychron/k10_max/jis/white:keychron:flash

**Reset Key**: Toggle mode switch to "Cable", hold down the *Esc* key or reset button underneath space bar while connecting the USB cable,

See the [build environment setup](https://docs.qmk.fm/#/getting_started_build_tools) and the [make instructions](https://docs.qmk.fm/#/getting_started_make_guide) for more information. Brand new to QMK? Start with our [Complete Newbs Guide](https://docs.qmk.fm/#/newbs).

## Option B: Use Keychron Launcher (no code required)

If you just want to remap keys, configure layers, or change lighting, you don't need to build firmware:

1. Open [Keychron Launcher](https://launcher.keychron.com/) in a Chromium-based browser such as Google Chrome, Microsoft Edge, Brave, Opera, or Vivaldi
2. Connect your Keychron keyboard via USB
3. Remap keys, configure layers, and adjust lighting - changes apply instantly

Keychron Launcher works out of the box with no JSON import required, providing a simpler browser-based setup flow for supported boards. Safari and other non-Chromium browsers will not work with Keychron Launcher.

### Extended lighting for ANSI RGB

Launcher uses the factory lighting IDs, including Per-Key RGB and Mixed RGB.
Building the firmware automatically generates `via_keychron_k10_max_ansi_rgb_keychron.json`
(for VIA) and `via_keychron_k10_max_ansi_rgb_keychron_launcher.json` (for Keychron Launcher)
via `util/keychron_gen_via_json.py`. For the extended effect list in Launcher, import the
`_launcher.json` definition on its [JSON configuration page](https://launcher.keychron.com/#/json).
For Ripple, Effect Speed controls wave speed and Color controls the background
hue and saturation. Use the VIA definition from the same build to edit the wave
shape, color, brightness, outline, and the backlight timeout.

Typing Heatmap uses the standard QMK palette and a dark background. Select
Typing Heatmap Plus in VIA to set Background Brightness and Background Color.
In Thermal mode, Color sets the endpoint of the heat palette and Effect Speed
controls cooling. In Random Fade mode, each press chooses a saturated hue
that differs from a colored background and from the lit keys nearby. With a lit
background, the key sweeps through saturated hues, then blends into it. Random
Fade Classic uses the same starting hue selection and the original shorter
fade, taking the short path to the background hue and blending from the start.
A repeat before the end of the fade restarts it in the same starting hue while
that hue still contrasts with the background.
Effect Speed controls the duration. Set Background Brightness to zero for a
dark background and a fade that keeps the key's hue.


## OpenRGB Effects over USB

The `keychron/k10_max/ansi/rgb:keychron` build supports Direct mode through
OpenRGB's VialRGB controller. Use Cable mode with matching releases of OpenRGB
and the Effects Plugin (1.1).

1. In OpenRGB, open **Settings → Manual Devices → Add** and select
   **QMK VialRGB Device**. Enter USB VID `3434` and PID `0AA0` in hex.
2. In **Settings → Supported Devices**, disable the **Keychron RGB QMK/ZMK
   Keyboard** detector. Save the manual entry, then fully quit and reopen
   OpenRGB, including any tray instance. OpenRGB 1.1 registers manually added
   VialRGB detectors at the first scan of each process, so a rescan alone
   cannot register a new entry. The device description should read
   **QMK VialRGB Device**. Keep VIA and Keychron Launcher closed while
   streaming over the shared HID interface.
3. In the Effects Plugin, select the keyboard zone and try **RainbowWave**.
   Direct mode can also set different colors and brightness on individual LEDs.
   OpenRGB builds its 2D zone from the electrical matrix, so a few positions,
   such as large numpad keys, can differ from the printed layout.

The keyboard resumes its onboard effect with the current VIA settings five
seconds after the last complete frame of an OpenRGB animation. Two complete
frames less than two seconds apart are treated as an animation. A single
static update and explicit Off stay active until a keyboard lighting key or
a VIA lighting change takes control, or until USB disconnects. Direct frames
live only in RAM.

Host protocol check: `sh util/keychron_vialrgb_test/run.sh`.
