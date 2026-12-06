#!/usr/bin/env python3
"""Embeds the built-in part textures (assets/textures/*.jpg) into src/app/builtin_textures.inc.

The pictures are the owner's: samples of real gun finishes, made seamless (their edges cross-faded so they tile)."""
import os
HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, '..', 'assets', 'textures')
# file, id (saved in blueprints as "builtin:<id>"), name in the game, a natural size for one repeat (mm)
# file, id (saved in blueprints as "builtin:<id>"), name in the game, a natural size for one repeat (mm), group
# (0.10.3: grouped Metal / Wood / Polymer / Rubber in the finish picker; the ids never change, blueprints keep them)
TEXTURES = [
    ('stained_wood.jpg', 'stained_wood', 'Stained wood', 160, 'Wood'),
    ('black_polymer.jpg', 'black_polymer', 'Black polymer (stippled)', 40, 'Polymer'),
    ('blued_steel.jpg', 'blued_steel', 'Blued steel', 120, 'Metal'),
    # (0.9.30) grains and finishes made by tools/make_finish_textures.py: light grey, so the part's colour shows through
    ('grain_straight.jpg', 'grain_straight', 'Wood: straight grain', 120, 'Wood'),
    ('grain_wavy.jpg', 'grain_wavy', 'Wood: wavy grain', 120, 'Wood'),
    ('grain_cathedral.jpg', 'grain_cathedral', 'Wood: cathedral grain', 140, 'Wood'),
    ('grain_burl.jpg', 'grain_burl', 'Wood: burl', 100, 'Wood'),
    ('grain_quartersawn.jpg', 'grain_quartersawn', 'Wood: quartersawn', 120, 'Wood'),
    ('grain_curly.jpg', 'grain_curly', 'Wood: curly (tiger stripe)', 110, 'Wood'),
    ('grain_flame.jpg', 'grain_flame', 'Wood: flame', 110, 'Wood'),
    ('grain_knotty.jpg', 'grain_knotty', 'Wood: knotty', 160, 'Wood'),
    ('grain_fine.jpg', 'grain_fine', 'Wood: fine grain', 100, 'Wood'),
    ('brushed_metal.jpg', 'brushed_metal', 'Brushed metal', 80, 'Metal'),
    ('stippled_polymer.jpg', 'stippled_polymer', 'Stippled (any colour)', 30, 'Polymer'),
    ('pebbled_grain.jpg', 'pebbled_grain', 'Pebbled / leather grain', 40, 'Rubber'),
    # (0.10.3, the owner's: "more metallic, rubber and polymer ones")
    ('metal_polished.jpg', 'metal_polished', 'Polished', 120, 'Metal'),
    ('metal_bead_blasted.jpg', 'metal_bead_blasted', 'Bead blasted', 40, 'Metal'),
    ('metal_parkerized.jpg', 'metal_parkerized', 'Parkerized (phosphate)', 40, 'Metal'),
    ('metal_cerakote.jpg', 'metal_cerakote', 'Cerakote (sprayed)', 60, 'Metal'),
    ('metal_turned.jpg', 'metal_turned', 'Lathe turned', 60, 'Metal'),
    ('metal_flycut.jpg', 'metal_flycut', 'Machined (fly-cut)', 80, 'Metal'),
    ('metal_jeweled.jpg', 'metal_jeweled', 'Jeweled (engine turned)', 50, 'Metal'),
    ('metal_knurled.jpg', 'metal_knurled', 'Knurled', 25, 'Metal'),
    ('metal_damascus.jpg', 'metal_damascus', 'Damascus', 90, 'Metal'),
    ('metal_case_hardened.jpg', 'metal_case_hardened', 'Case hardened', 90, 'Metal'),
    ('metal_hammered.jpg', 'metal_hammered', 'Hammered', 70, 'Metal'),
    ('metal_cast.jpg', 'metal_cast', 'Sand cast', 60, 'Metal'),
    ('metal_diamond_plate.jpg', 'metal_diamond_plate', 'Diamond plate', 80, 'Metal'),
    ('poly_matte.jpg', 'poly_matte', 'Matte', 50, 'Polymer'),
    ('poly_sand.jpg', 'poly_sand', 'Sand texture', 40, 'Polymer'),
    ('poly_grip_tape.jpg', 'poly_grip_tape', 'Grip tape', 40, 'Polymer'),
    ('poly_checkered.jpg', 'poly_checkered', 'Checkered', 40, 'Polymer'),
    ('poly_hex.jpg', 'poly_hex', 'Hex pattern', 50, 'Polymer'),
    ('poly_carbon.jpg', 'poly_carbon', 'Carbon fibre', 50, 'Polymer'),
    ('poly_serrated.jpg', 'poly_serrated', 'Serrated', 40, 'Polymer'),
    ('poly_dimpled.jpg', 'poly_dimpled', 'Dimpled', 40, 'Polymer'),
    ('rubber_matte.jpg', 'rubber_matte', 'Soft rubber', 50, 'Rubber'),
    ('rubber_ribbed.jpg', 'rubber_ribbed', 'Ribbed (recoil pad)', 60, 'Rubber'),
    ('rubber_waffle.jpg', 'rubber_waffle', 'Waffle', 50, 'Rubber'),
    ('rubber_cobble.jpg', 'rubber_cobble', 'Cobblestone', 50, 'Rubber'),
    ('rubber_diamond.jpg', 'rubber_diamond', 'Diamond grip', 50, 'Rubber'),
    ('rubber_honeycomb.jpg', 'rubber_honeycomb', 'Honeycomb', 50, 'Rubber'),
    ('rubber_dots.jpg', 'rubber_dots', 'Raised dots', 50, 'Rubber'),
]
# (0.10.13) how deep each finish's relief is, as a share of one picture's width, at the Relief slider's middle (0.5): a
# knurl 0.4 mm deep on a 25 mm picture is 0.016. Heights come from <id>_h.png (tools/make_finish_textures.py); a picture
# without one (the owner's three) has its height worked out from its brightness in the game.
RELIEF = {
    'stained_wood': 0.0008, 'black_polymer': 0.004, 'blued_steel': 0.0004,
    'grain_straight': 0.001, 'grain_wavy': 0.001, 'grain_cathedral': 0.001, 'grain_burl': 0.0012,
    'grain_quartersawn': 0.001, 'grain_curly': 0.001, 'grain_flame': 0.001, 'grain_knotty': 0.0012, 'grain_fine': 0.0008,
    'brushed_metal': 0.0004, 'stippled_polymer': 0.005, 'pebbled_grain': 0.005,
    'metal_polished': 0.0001, 'metal_bead_blasted': 0.0008, 'metal_parkerized': 0.001, 'metal_cerakote': 0.0004,
    'metal_turned': 0.0004, 'metal_flycut': 0.0002, 'metal_jeweled': 0.0003, 'metal_knurled': 0.016,
    'metal_damascus': 0.0004, 'metal_case_hardened': 0.0001, 'metal_hammered': 0.007, 'metal_cast': 0.0035,
    'metal_diamond_plate': 0.015,
    'poly_matte': 0.0003, 'poly_sand': 0.002, 'poly_grip_tape': 0.006, 'poly_checkered': 0.0125, 'poly_hex': 0.01,
    'poly_carbon': 0.001, 'poly_serrated': 0.0125, 'poly_dimpled': 0.01,
    'rubber_matte': 0.001, 'rubber_ribbed': 0.025, 'rubber_waffle': 0.024, 'rubber_cobble': 0.016,
    'rubber_diamond': 0.016, 'rubber_honeycomb': 0.016, 'rubber_dots': 0.012,
}
out = ['// GENERATED by tools/embed_textures.py from assets/textures. Do not edit.']
for i, (f, _, _, _, _) in enumerate(TEXTURES):
    data = open(os.path.join(SRC, f), 'rb').read()
    out.append(f'static const unsigned char BUILTIN_TEX_{i}[{len(data)}] = {{')
    for k in range(0, len(data), 40):
        out.append(','.join(str(b) for b in data[k:k + 40]) + ',')
    out.append('};')
hsz = {}
for i, (f, tid, _, _, _) in enumerate(TEXTURES):
    hp = os.path.join(SRC, tid + '_h.png')
    if not os.path.exists(hp):
        continue
    data = open(hp, 'rb').read()
    hsz[i] = len(data)
    out.append(f'static const unsigned char BUILTIN_H_{i}[{len(data)}] = {{')
    for k in range(0, len(data), 40):
        out.append(','.join(str(b) for b in data[k:k + 40]) + ',')
    out.append('};')
out.append('struct BuiltinTex { const char* id; const char* name; double scale; const unsigned char* data; int size; const char* group;')
out.append('                    const unsigned char* hdata; int hsize; double relief; };   // hdata: its height picture (PNG), or none')
out.append('static const BuiltinTex BUILTIN_TEX[] = {')
for i, (f, tid, name, scale, group) in enumerate(TEXTURES):
    h = f'BUILTIN_H_{i}, (int)sizeof(BUILTIN_H_{i})' if i in hsz else 'nullptr, 0'
    out.append(f'    {{"{tid}", "{name}", {scale}, BUILTIN_TEX_{i}, (int)sizeof(BUILTIN_TEX_{i}), "{group}", {h}, {RELIEF.get(tid, 0.001)}}},')
out.append('};')
open(os.path.join(HERE, '..', 'src', 'app', 'builtin_textures.inc'), 'w').write('\n'.join(out) + '\n')
print('wrote src/app/builtin_textures.inc')
