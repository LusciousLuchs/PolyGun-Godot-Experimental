#!/usr/bin/env python3
"""Makes the PolyGun placeholder icon (until the owner's own icon art is in):
   assets/logo/gunsmith3d_icon.png  512x512, transparent corners (the window's icon, embedded by tools/embed_logo.py)
   assets/logo/gunsmith3d.png       256x256 (the Linux menu entry)
   assets/logo/gunsmith3d.ico       16..256 (the .exe, the installer, shortcuts)
A dark steel plate with an orange rim, a low-poly pistol made of shaded facets, and POLY GUN under it.
The file names stay gunsmith3d_* so the builds, installer and updater keep finding them."""
import os, math, random
import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
N = 1024                                  # drawn at 2x, shrunk at the end
ORANGE = (238, 122, 32)
FONT = '/usr/share/fonts/opentype/inter/Inter-ExtraBold.otf'

def rounded_mask(size, inset, radius):
    m = Image.new('L', (size, size), 0)
    ImageDraw.Draw(m).rounded_rectangle([inset, inset, size - 1 - inset, size - 1 - inset], radius, fill=255)
    return m

def plate():
    # brushed dark steel: a vertical gradient, fine horizontal streaks, a soft top light
    y = np.linspace(0, 1, N)[:, None]
    base = 46 - 22 * y + np.zeros((N, N))
    rng = np.random.default_rng(7)
    streak = rng.normal(0, 1, (N, 1)) * 2.2 + rng.normal(0, 1, (N, N)) * 1.2
    glow = 18 * np.exp(-(((np.arange(N)[None, :] - N * 0.5) / (N * 0.45)) ** 2 + ((y * N - N * 0.18) / (N * 0.3)) ** 2))
    v = np.clip(base + streak + glow, 0, 255)
    rgb = np.stack([v * 0.92, v * 0.97, v * 1.06], -1).clip(0, 255).astype(np.uint8)
    return Image.fromarray(rgb, 'RGB').convert('RGBA')

# the pistol's outline in a 0..100 box (x right = muzzle, y down), split into facets
GUN = {
    'slide':  [(14, 30), (90, 30), (93, 34), (93, 44), (14, 44), (11, 37)],
    'frame':  [(18, 44), (88, 44), (88, 50), (46, 50), (40, 52)],
    'grip':   [(18, 44), (40, 52), (37, 58), (33, 82), (29, 85), (16, 85), (13, 82), (15, 60), (17, 50)],
}
GUARD = [(40, 52), (58, 50), (57, 57), (52, 62), (43, 62), (38, 58)]

def facets(poly, rng):
    """fan the outline from a point inside into triangles, each its own shade"""
    cx = sum(p[0] for p in poly) / len(poly); cy = sum(p[1] for p in poly) / len(poly)
    out = []
    for i in range(len(poly)):
        a, b = poly[i], poly[(i + 1) % len(poly)]
        out.append([a, b, (cx + rng.uniform(-2, 2), cy + rng.uniform(-2, 2))])
    return out

def shade(tri):
    # light from the top left: a facet's brightness from its normal, as if the middle point were raised
    (x0, y0), (x1, y1), (x2, y2) = tri
    ux, uy, uz = x1 - x0, y1 - y0, 0.0
    vx, vy, vz = x2 - x0, y2 - y0, 9.0
    nx, ny, nz = uy * vz - uz * vy, uz * vx - ux * vz, ux * vy - uy * vx
    if nz < 0: nx, ny, nz = -nx, -ny, -nz
    L = math.sqrt(nx * nx + ny * ny + nz * nz) or 1
    lx, ly, lz = -0.55, -0.6, 0.58
    return max(0.0, (nx * lx + ny * ly + nz * lz) / L)

def draw_gun(img, box):
    x0, y0, s = box
    rng = random.Random(3)
    d = ImageDraw.Draw(img)
    P = lambda p: (x0 + p[0] * s, y0 + p[1] * s)
    # shadow first
    sh = Image.new('L', img.size, 0); sd = ImageDraw.Draw(sh)
    sd.line([(P(p)[0] + 14, P(p)[1] + 18) for p in GUARD + GUARD[:1]], fill=170, width=int(2.4 * s))
    for poly in GUN.values(): sd.polygon([(P(p)[0] + 14, P(p)[1] + 18) for p in poly], fill=170)
    sh = sh.filter(ImageFilter.GaussianBlur(14))
    img.alpha_composite(Image.merge('RGBA', [Image.new('L', img.size, 0)] * 3 + [sh]))
    for name, poly in GUN.items():
        tint = ORANGE if name == 'grip' else (196, 202, 212)
        for tri in facets(poly, rng):
            k = 0.62 + 0.5 * shade(tri)
            col = tuple(int(min(255, c * k)) for c in tint)
            d.polygon([P(p) for p in tri], fill=col)
        d.line([P(p) for p in poly] + [P(poly[0])], fill=(20, 22, 26), width=6, joint='curve')
    d.line([P(p) for p in GUARD + GUARD[:2]], fill=(20, 22, 26), width=int(2.6 * s), joint='curve')
    d.line([P(p) for p in GUARD + GUARD[:2]], fill=(170, 176, 186), width=int(1.6 * s), joint='curve')
    # a few details: ejection port, slide serrations, trigger, muzzle
    d.polygon([P(p) for p in [(52, 32), (66, 32), (66, 36), (52, 36)]], fill=(28, 30, 34))
    for k in range(5): d.line([P((20 + k * 3.2, 32)), P((20 + k * 3.2, 42))], fill=(60, 64, 70), width=5)
    d.polygon([P(p) for p in [(47, 50.5), (50, 50.5), (49, 58), (46.5, 57)]], fill=(40, 42, 46))
    d.ellipse([P((90.2, 35.5)), P((92.2, 38.5))], fill=(12, 12, 14))

def text_centered(d, y, parts, size):
    f = ImageFont.truetype(FONT, size)
    w = sum(d.textlength(t, font=f) for t, _ in parts) + 0.03 * size * (sum(len(t) for t, _ in parts) - 1)
    x = (N - w) / 2
    for t, col in parts:
        for ch in t:
            d.text((x + 5, y + 7), ch, font=f, fill=(0, 0, 0, 160))
            d.text((x, y), ch, font=f, fill=col)
            x += d.textlength(ch, font=f) + 0.03 * size

def main():
    img = plate()
    d = ImageDraw.Draw(img)
    # orange rim and an inner bevel
    d.rounded_rectangle([34, 34, N - 35, N - 35], 190, outline=ORANGE, width=22)
    d.rounded_rectangle([60, 60, N - 61, N - 61], 166, outline=(255, 255, 255, 38), width=4)
    # a faint triangle mesh behind the gun (the "poly")
    rng = random.Random(11)
    pts = [(rng.uniform(90, N - 90), rng.uniform(100, 690)) for _ in range(26)]
    ov = Image.new('RGBA', img.size, (0, 0, 0, 0)); od = ImageDraw.Draw(ov)
    for i, a in enumerate(pts):
        near = sorted(pts, key=lambda b: (a[0] - b[0]) ** 2 + (a[1] - b[1]) ** 2)[1:4]
        for b in near: od.line([a, b], fill=ORANGE + (46,), width=3)
        od.ellipse([a[0] - 6, a[1] - 6, a[0] + 6, a[1] + 6], fill=ORANGE + (90,))
    img.alpha_composite(ov)
    draw_gun(img, (68, -96, 8.6))
    text_centered(d, 738, [('POLY', (236, 238, 242)), ('GUN', ORANGE)], 150)
    # cut the corners away
    a = rounded_mask(N, 20, 200)
    img.putalpha(Image.fromarray(np.minimum(np.array(img.getchannel('A')), np.array(a))))
    big = img.resize((512, 512), Image.LANCZOS)
    big.save(os.path.join(ROOT, 'assets/logo/gunsmith3d_icon.png'))
    img.resize((256, 256), Image.LANCZOS).save(os.path.join(ROOT, 'assets/logo/gunsmith3d.png'))
    big.save(os.path.join(ROOT, 'assets/logo/gunsmith3d.ico'), sizes=[(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)])
    print('wrote assets/logo/gunsmith3d_icon.png, gunsmith3d.png, gunsmith3d.ico')

if __name__ == '__main__':
    main()
