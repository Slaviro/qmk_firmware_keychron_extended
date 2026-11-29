#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Generate a VIA or Keychron Launcher definition that matches a built Keychron firmware.

The lighting effect list, its numbers and the extra controls are taken from the firmware build
itself, so the definition cannot drift from the firmware.

    keychron_gen_via_json.py [--launcher] [--obj-dir DIR] <qmk_firmware> <keyboard> <keymap> <stock via json | auto> <output json>

    keychron_gen_via_json.py . keychron/k10_max/ansi/rgb keychron auto via_k10_max.json

Build the firmware first (make <keyboard>:<keymap>): the script reads the build directory.
The stock JSON supplies what does not depend on the build: key layout, matrix size, custom
keycodes, vendor and product IDs. Passing 'auto' locates the matching stock JSON under
keyboards/<brand>/<series>/via_json/ by USB VID/PID.
"""
import argparse
import glob
import json
import os
import re
import subprocess
import sys
import tempfile

E = '{id_qmk_rgb_matrix_effect}'

# Effects that take neither hue nor saturation from the colour setting; the colour picker is
# hidden for these. Nearly every other effect uses at least the saturation, the rainbow ones too.
NO_COLOUR = {'NONE', 'JELLYBEAN_RAINDROPS', 'PIXEL_RAIN', 'PIXEL_FLOW', 'DIGITAL_RAIN', 'CUSTOM_PER_KEY_RGB', 'CUSTOM_MIXED_RGB'}
# Effects that do not read the speed setting; the speed slider is hidden for these.
# (Alphas Mods has nothing that moves, but its speed setting is the colour shift of the modifier keys.)
NO_SPEED = {'NONE', 'SOLID_COLOR', 'TYPING_HEATMAP', 'DIGITAL_RAIN', 'CUSTOM_PER_KEY_RGB', 'CUSTOM_MIXED_RGB'}
# Effects with a brightness of their own; the general brightness setting does not apply to them.
NO_BRIGHTNESS = {'CUSTOM_RIPPLE_LINEAR', 'CUSTOM_RIPPLE_ROUND'}

LABELS = {
    'NONE': 'None', 'ALPHAS_MODS': 'Alphas Mods',
    'SOLID_REACTIVE_SIMPLE': 'Reactive Simple', 'SOLID_REACTIVE': 'Reactive', 'SOLID_REACTIVE_WIDE': 'Reactive Wide',
    'SOLID_REACTIVE_MULTIWIDE': 'Reactive Multiwide', 'SOLID_REACTIVE_CROSS': 'Reactive Cross',
    'SOLID_REACTIVE_MULTICROSS': 'Reactive Multicross', 'SOLID_REACTIVE_NEXUS': 'Reactive Nexus',
    'SOLID_REACTIVE_MULTINEXUS': 'Reactive Multinexus',
    'CUSTOM_PER_KEY_RGB': 'Per-Key RGB (set up in Launcher)', 'CUSTOM_MIXED_RGB': 'Mixed RGB (set up in Launcher)',
    'CUSTOM_RIPPLE_LINEAR': 'Ripple Linear', 'CUSTOM_RIPPLE_ROUND': 'Ripple Round',
    'CUSTOM_TYPING_HEATMAP_PLUS': 'Typing Heatmap Plus',
}

# The two Ripple effects: firmware effect name, prefix of the control names, base of the custom
# value IDs (KC_VIA_RIPPLE_* in kc_settings.h) and the wave shapes (enum ripple_shape in ripple.h).
RIPPLE_EFFECTS = [
    ('CUSTOM_RIPPLE_LINEAR', 'id_ripple_linear', 0x20,
     [['Columns', 4], ['Cross', 3], ['Row', 5], ['Star', 6], ['Slanted /', 7], ['Slanted \\', 8]]),
    ('CUSTOM_RIPPLE_ROUND', 'id_ripple_round', 0x40,
     [['Circle', 0], ['Square', 1], ['Diamond', 2], ['Ellipse', 9], ['Spiral', 10], ['Radar Beam', 11]]),
]


def build_dir(qmk, keyboard, keymap, obj_dir=None):
    d = os.path.abspath(obj_dir) if obj_dir else os.path.join(qmk, '.build', 'obj_' + keyboard.replace('/', '_') + '_' + keymap)
    if not os.path.exists(os.path.join(d, 'cflags.txt')):
        sys.exit(f'{d} has no cflags.txt: build the firmware first (make {keyboard}:{keymap})')
    return d


def firmware_facts(qmk, obj):
    """Returns (effect names in host ID order, set of -D flags, (vid, pid) or None)."""
    cflags = open(os.path.join(obj, 'cflags.txt')).read().replace('\n', ' ')
    cflags = re.sub(r'-MMD|-MP|-MF \S+|-Wa,\S+', '', cflags)
    compiler = 'arm-none-eabi-gcc'
    cpath = os.path.join(obj, 'compiler.txt')
    if os.path.exists(cpath):
        compiler = open(cpath).read().split()[0]
    with tempfile.TemporaryDirectory() as tmp:
        probe = os.path.join(tmp, 'probe.c')
        open(probe, 'w').write('''#include "quantum.h"
#include "rgb_matrix.h"
#if defined(VENDOR_ID) && defined(PRODUCT_ID)
static const unsigned long keychron_usb_ids[] = { VENDOR_ID, PRODUCT_ID };
#endif
#ifdef KEYCHRON_RGB_HOST_MODES
#define RGB_HOST_MODE(mode) #mode,
static const char *const keychron_rgb_host_effects[] = {
#include KEYCHRON_RGB_HOST_MODES
};
#endif
''')
        # The flags are replayed through the shell exactly as the build system wrote them.
        out = subprocess.run(f'{compiler} {cflags} -E -P {probe}', shell=True, cwd=qmk, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True).stdout
    m = re.search(r'enum rgb_matrix_effects\s*\{([^}]*)\}', out)
    if not m:
        sys.exit('could not find enum rgb_matrix_effects: is this an RGB Matrix board, and is the build directory current?')
    names = [n.split('=')[0].strip() for n in m.group(1).split(',') if n.strip()]
    assert names[0] == 'RGB_MATRIX_NONE' and names[-1] == 'RGB_MATRIX_EFFECT_MAX', names
    names = names[:-1]
    host = re.search(r'\bkeychron_rgb_host_effects\[\]\s*=\s*\{([^}]*)\}', out)
    if host:
        host_names = re.findall(r'"(RGB_MATRIX_\w+)"', host.group(1))
        if len(host_names) != len(names) or set(host_names) != set(names) or host_names[0] != 'RGB_MATRIX_NONE':
            sys.exit('Keychron host mode IDs must list each compiled RGB Matrix effect once, with NONE first')
        names = host_names
    effects = [n.removeprefix('RGB_MATRIX_') for n in names]

    usb_ids = None
    m_usb = re.search(r'\bkeychron_usb_ids\[\]\s*=\s*\{\s*([^,]+),\s*([^}]+)\}', out)
    if m_usb:
        try:
            usb_ids = (int(m_usb.group(1).strip().rstrip('uUlL'), 0), int(m_usb.group(2).strip().rstrip('uUlL'), 0))
        except ValueError:
            usb_ids = None
    return effects, set(re.findall(r'-D(\w+)', cflags)), usb_ids


def find_stock_json(qmk, keyboard, usb_ids):
    """Locate the stock VIA JSON for a Keychron/Lemokey board by USB VID/PID."""
    parts = [p for p in keyboard.split('/') if p]
    if len(parts) < 2:
        return None
    search_dirs = []
    cur = os.path.join(qmk, 'keyboards', *parts)
    brand_root = os.path.join(qmk, 'keyboards', parts[0])
    while cur.startswith(brand_root) and cur != brand_root:
        vdir = os.path.join(cur, 'via_json')
        if os.path.isdir(vdir):
            search_dirs.append(vdir)
        cur = os.path.dirname(cur)

    kb_tokens = set(re.split(r'[_/]+', keyboard.lower()))
    if 'encoder' in kb_tokens:
        kb_tokens.add('knob')

    candidates = []
    for vdir in search_dirs:
        for path in sorted(glob.glob(os.path.join(vdir, '*.json'))):
            try:
                data = json.load(open(path))
            except Exception:
                continue
            vid, pid = data.get('vendorId'), data.get('productId')
            if usb_ids and vid and pid:
                try:
                    if (int(vid, 16), int(pid, 16)) != usb_ids:
                        continue
                except ValueError:
                    continue
            elif usb_ids:
                continue
            name_tokens = set(re.split(r'[_.-]+', os.path.splitext(os.path.basename(path))[0].lower()))
            score = len(kb_tokens & name_tokens)
            candidates.append((score, path))

    if not candidates:
        return None
    candidates.sort(key=lambda item: (-item[0], item[1]))
    return candidates[0][1]


def ranges_expr(numbers):
    """Compact showIf expression that is true for exactly these effect numbers."""
    if not numbers:
        return '0'
    numbers = sorted(numbers)
    parts, start, prev = [], numbers[0], numbers[0]
    for n in numbers[1:] + [None]:
        if n is None or n != prev + 1:
            parts.append(f'{E} == {start}' if start == prev else f'({E} >= {start} && {E} <= {prev})')
            start = n
        prev = n
    return ' || '.join(parts)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--launcher', action='store_true', help='include only lighting controls understood by Keychron Launcher')
    parser.add_argument('--obj-dir', help='override the QMK intermediate build directory (default: <qmk>/.build/obj_<keyboard>_<keymap>)')
    parser.add_argument('--allow-missing-stock', action='store_true', help='exit 0 without writing output when stock is auto and no matching via_json exists')
    parser.add_argument('qmk')
    parser.add_argument('keyboard')
    parser.add_argument('keymap')
    parser.add_argument('stock')
    parser.add_argument('output')
    args = parser.parse_args()
    qmk, keyboard, keymap, stock, output = os.path.abspath(args.qmk), args.keyboard, args.keymap, args.stock, args.output
    effects, flags, usb_ids = firmware_facts(qmk, build_dir(qmk, keyboard, keymap, args.obj_dir))
    if 'VIA_ENABLE' not in flags:
        sys.exit(f'{keyboard}:{keymap} is built without VIA')

    if stock == 'auto':
        stock = find_stock_json(qmk, keyboard, usb_ids)
        if not stock:
            if args.allow_missing_stock:
                return
            sys.exit(f'could not locate stock via_json for {keyboard} (VID/PID={usb_ids})')

    number = {name: i for i, name in enumerate(effects)}

    base = json.load(open(stock))
    definition = {k: base[k] for k in ('name', 'vendorId', 'productId') if k in base}
    # The firmware accepts both the shared UG_* keycodes (used by the stock keymap) and RM_*.
    definition['keycodes'] = ['qmk_rgblight_keycodes', 'qmk_rgb_matrix_keycodes']

    backlight = [
        {'showIf': ranges_expr([i for n, i in number.items() if n not in NO_BRIGHTNESS]), 'label': 'Brightness', 'type': 'range', 'options': [0, 255],
         'content': ['id_qmk_rgb_matrix_brightness', 3, 1]},
        {'label': 'Effect', 'type': 'dropdown', 'content': ['id_qmk_rgb_matrix_effect', 3, 2],
         'options': [[LABELS.get(n, n.replace('_', ' ').title()), i] for i, n in enumerate(effects)]},
        {'showIf': ranges_expr([i for n, i in number.items() if n not in NO_SPEED]), 'label': 'Effect Speed', 'type': 'range', 'options': [0, 255],
         'content': ['id_qmk_rgb_matrix_effect_speed', 3, 3]},
        {'showIf': ranges_expr([i for n, i in number.items() if n not in NO_COLOUR]), 'label': 'Color', 'type': 'color', 'content': ['id_qmk_rgb_matrix_color', 3, 4]},
    ]
    # Launcher binds lighting commands by the four standard labels above.
    # VIA can also route the custom controls by their channel and value IDs.
    if not args.launcher and 'HEATMAP_PLUS_ENABLE' in flags and 'CUSTOM_TYPING_HEATMAP_PLUS' in number:
        heatmap = number['CUSTOM_TYPING_HEATMAP_PLUS']
        shown = f'{E} == {heatmap}'
        for control in backlight:
            if control['label'] == 'Color':
                control['showIf'] = f"({control['showIf']}) && ({E} != {heatmap} || {{id_heatmap_mode}} == 0)"
        backlight += [
            {'showIf': shown, 'label': 'Heatmap Mode', 'type': 'dropdown',
             'options': [['Thermal', 0], ['Random Fade', 1], ['Random Fade Classic', 2]], 'content': ['id_heatmap_mode', 0, 0x12]},
            {'showIf': shown, 'label': 'Background Brightness', 'type': 'range', 'options': [0, 255],
             'content': ['id_heatmap_background_brightness', 0, 0x10]},
            {'showIf': shown, 'label': 'Background Color', 'type': 'color',
             'content': ['id_heatmap_background_color', 0, 0x11]},
        ]
    if not args.launcher and 'RIPPLE_ENABLE' in flags:
        for effect, name, first_id, shapes in RIPPLE_EFFECTS:
            shown = f'{E} == {number[effect]}'
            # An outline dims the background, so on a dark background it has nothing to show.
            outlined = f'{shown} && {{{name}_background_brightness}} >= 1'
            backlight += [
                {'showIf': shown, 'label': 'Background Brightness', 'type': 'range', 'options': [0, 255], 'content': [f'{name}_background_brightness', 0, first_id + 1]},
                {'showIf': shown, 'label': 'Wave Brightness', 'type': 'range', 'options': [0, 255], 'content': [f'{name}_effect_brightness', 0, first_id + 2]},
                {'showIf': shown, 'label': 'Wave Shape', 'type': 'dropdown', 'content': [f'{name}_shape', 0, first_id + 11], 'options': shapes},
                {'showIf': shown, 'label': 'Wave Width (keys)', 'type': 'range', 'options': [1, 4], 'content': [f'{name}_width', 0, first_id + 3]},
            ]
            if ['Spiral', 10] in shapes:
                backlight.append({'showIf': f'{shown} && {{{name}_shape}} == 10', 'label': 'Spiral Turns', 'type': 'range', 'options': [1, 4],
                                  'content': [f'{name}_spiral_turns', 0, first_id + 12]})
            backlight += [
                {'showIf': outlined, 'label': 'Outline Darkness (0 = off)', 'type': 'range', 'options': [0, 255], 'content': [f'{name}_outline', 0, first_id + 8]},
                {'showIf': outlined, 'label': 'Outline Before Wave (keys)', 'type': 'range', 'options': [0, 6], 'content': [f'{name}_outline_lead', 0, first_id + 9]},
                {'showIf': outlined, 'label': 'Outline After Wave (keys)', 'type': 'range', 'options': [0, 6], 'content': [f'{name}_outline_trail', 0, first_id + 10]},
                {'showIf': shown, 'label': 'Wave Color', 'type': 'dropdown', 'content': [f'{name}_colour_mode', 0, first_id + 4],
                 'options': [['Single Color', 0], ['Random', 1], ['Rainbow', 2]]},
                {'showIf': f'{shown} && {{{name}_colour_mode}} == 0', 'label': 'Wave Color Value', 'type': 'color', 'content': [f'{name}_colour', 0, first_id + 5]},
                {'showIf': shown, 'label': 'Delay Between Waves (x50 ms)', 'type': 'range', 'options': [0, 20], 'content': [f'{name}_delay', 0, first_id + 6]},
            ]
    sections = [{'label': 'Backlight', 'content': backlight}]
    if not args.launcher and 'BACKLIGHT_TIMEOUT_ENABLE' in flags:
        sections.append({'label': 'Auto Off', 'content': [
            {'label': 'Backlight Timeout (min, 0 = never)', 'type': 'range', 'options': [0, 60], 'content': ['id_backlight_timeout', 0, 7]}]})
    definition['menus'] = [{'label': 'Lighting', 'content': sections}]

    for k in ('customKeycodes', 'matrix', 'layouts'):
        if k in base:
            definition[k] = base[k]

    os.makedirs(os.path.dirname(os.path.abspath(output)), exist_ok=True)
    with open(output, 'w') as f:
        json.dump(definition, f, indent=2, ensure_ascii=False)
        f.write('\n')
    app = 'Launcher' if args.launcher else 'VIA'
    print(f'{output}: {len(effects)} lighting modes for {app}')


if __name__ == '__main__':
    main()
