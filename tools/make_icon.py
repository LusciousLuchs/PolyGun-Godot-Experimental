#!/usr/bin/env python3
"""Makes the PolyGun icon (the owner picked the "reticle gem" direction):
   assets/logo/gunsmith3d_icon.png  512x512, transparent corners (the window's icon, embedded by tools/embed_logo.py)
   assets/logo/gunsmith3d.png       256x256 (the Linux menu entry)
   assets/logo/gunsmith3d.ico       16..256 (the .exe, the installer, shortcuts)
A dark plate, a faceted orange hexagon gem (shaded as a low cone, so every facet catches the light differently)
with a white reticle on it, and POLY GUN under it. Sizes 48 px and under leave the words out and show the gem
bigger: the words can't be read that small.
The file names stay gunsmith3d_* so the builds, installer and updater keep finding them."""
import os, math, struct, io
import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
N = 1024                                  # drawn at 2x, shrunk at the end
ORANGE = (238, 122, 32)
FONT = '/usr/share/fonts/opentype/inter/Inter-ExtraBold.otf'
INSET, RADIUS = 20, 210

def plate():
    y = np.linspace(0, 1, N)[:, None]
    x = np.linspace(0, 1, N)[None, :]
    v = 40 - 30 * y + 6 * np.exp(-((x - 0.5) / 0.5) ** 2 - ((y - 0.3) / 0.35) ** 2) + np.zeros((N, N))
    v += np.random.default_rng(5).normal(0, 0.8, (N, N))
    rgb = np.stack([v * 0.95, v * 0.97, v * 1.1], -1).clip(0, 255).astype(np.uint8)
    img = Image.fromarray(rgb, 'RGB').convert('RGBA')
    d = ImageDraw.Draw(img, 'RGBA')
    d.rounded_rectangle([INSET + 10, INSET + 10, N - 11 - INSET, N - 11 - INSET], RADIUS - 10, outline=(255, 255, 255, 22), width=5)
    return img

def mix(a, b, t): return tuple(a[k] + (b[k] - a[k]) * t for k in range(3))

def gem(img, cx, cy, R, glow=True):
    """a hexagon (points up and down) cut into facets: outer ring, a turned middle ring, an inner ring and the middle;
    each facet shaded by its slope as part of a low cone, lit from the top left"""
    if glow:
        g = Image.new('L', (N, N), 0)
        ImageDraw.Draw(g).regular_polygon((cx, cy, R * 1.02), 6, rotation=0, fill=150)
        g = g.filter(ImageFilter.GaussianBlur(R * 0.22))
        img.alpha_composite(Image.merge('RGBA', [Image.new('L', (N, N), c) for c in ORANGE] + [g]))
    def ring(r, turn, h):
        return [(cx + r * math.cos(math.radians(90 + 60 * k + turn)), cy + r * math.sin(math.radians(90 + 60 * k + turn)), h) for k in range(6)]
    H = R * 0.55
    o, m, i = ring(R, 0, 0), ring(R * 0.66, 30, H * 0.45), ring(R * 0.32, 0, H * 0.8)
    c = (cx, cy, H)
    tris = []
    for k in range(6):
        k1 = (k + 1) % 6
        tris += [(o[k], o[k1], m[k]), (o[k1], m[k1], m[k])]
        tris += [(m[k], i[k1], i[k]), (m[k], m[k1], i[k1])]
        tris += [(i[k], i[k1], c)]
    L = np.array([-0.5, -0.62, 0.6]); L /= np.linalg.norm(L)
    d = ImageDraw.Draw(img, 'RGBA')
    dark, mid, lite = (150, 52, 6), ORANGE, (255, 206, 120)
    for t in tris:
        a, b, e = (np.array(p, float) for p in t)
        n = np.cross(b - a, e - a)
        if n[2] < 0: n = -n
        n /= np.linalg.norm(n)
        s = float(np.dot(n, L))                      # -1..1, flat facing = ~0.6
        u = max(0.0, min(1.0, (s - 0.15) / 0.75))
        col = mix(dark, mid, u * 2) if u < 0.5 else mix(mid, lite, (u - 0.5) * 2)
        d.polygon([(p[0], p[1]) for p in t], fill=tuple(int(v) for v in col) + (255,))
    e = ImageDraw.Draw(img)
    for t in tris:
        e.line([(p[0], p[1]) for p in t] + [(t[0][0], t[0][1])], fill=(255, 190, 120), width=max(1, int(R * 0.007)))
    d.line([(p[0], p[1]) for p in o] + [(o[0][0], o[0][1])], fill=(255, 236, 205, 230), width=max(2, int(R * 0.022)), joint='curve')

def reticle(img, cx, cy, s):
    """a white reticle with a soft shadow: a ring, four posts with a gap in the middle, a dot"""
    def draw(dr, col, off=(0, 0)):
        x, y = cx + off[0], cy + off[1]
        w = int(s * 0.075)
        r = s * 0.42
        dr.ellipse([x - r, y - r, x + r, y + r], outline=col, width=w)
        for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            dr.line([(x + dx * s * 0.2, y + dy * s * 0.2), (x + dx * s * 0.66, y + dy * s * 0.66)], fill=col, width=w)
        q = s * 0.055
        dr.ellipse([x - q, y - q, x + q, y + q], fill=col)
    sh = Image.new('RGBA', (N, N), (0, 0, 0, 0))
    draw(ImageDraw.Draw(sh), (40, 14, 0, 170), (s * 0.03, s * 0.045))
    img.alpha_composite(sh.filter(ImageFilter.GaussianBlur(s * 0.035)))
    draw(ImageDraw.Draw(img), (252, 250, 246, 255))

def words(img, y, size):
    f = ImageFont.truetype(FONT, size)
    d = ImageDraw.Draw(img, 'RGBA')
    track = -0.01 * size
    parts = [('POLY', (244, 244, 248)), ('GUN', ORANGE)]
    w = sum(d.textlength(ch, font=f) + track for t, _ in parts for ch in t) - track
    x = (N - w) / 2
    sh = Image.new('RGBA', (N, N), (0, 0, 0, 0)); sd = ImageDraw.Draw(sh)
    xs = x
    for t, col in parts:
        for ch in t:
            sd.text((xs + 4, y + 8), ch, font=f, fill=(0, 0, 0, 200))
            xs += d.textlength(ch, font=f) + track
    img.alpha_composite(sh.filter(ImageFilter.GaussianBlur(6)))
    for t, col in parts:
        for ch in t:
            d.text((x, y), ch, font=f, fill=col)
            x += d.textlength(ch, font=f) + track

def corners(img):
    m = Image.new('L', (N, N), 0)
    ImageDraw.Draw(m).rounded_rectangle([INSET, INSET, N - 1 - INSET, N - 1 - INSET], RADIUS, fill=255)
    img.putalpha(Image.fromarray(np.minimum(np.array(img.getchannel('A')), np.array(m))))
    return img

def full():
    img = plate()
    gem(img, 512, 418, 292)
    reticle(img, 512, 418, 300)
    words(img, 762, 168)
    return corners(img)

def small():
    img = plate()
    gem(img, 512, 512, 405)
    reticle(img, 512, 512, 430)
    return corners(img)

def write_ico(path, images):
    """an .ico holding one PNG per size (Windows Vista and later read PNG entries)"""
    blobs = []
    for im in images:
        b = io.BytesIO(); im.save(b, 'PNG'); blobs.append((im.size[0], b.getvalue()))
    out = struct.pack('<HHH', 0, 1, len(blobs))
    off = 6 + 16 * len(blobs)
    for s, data in blobs:
        out += struct.pack('<BBBBHHII', s % 256, s % 256, 0, 0, 1, 32, len(data), off)
        off += len(data)
    with open(path, 'wb') as f:
        f.write(out + b''.join(d for _, d in blobs))

def main():
    big, sm = full(), small()
    shrink = lambda im, s: im.resize((s, s), Image.LANCZOS)
    shrink(big, 512).save(os.path.join(ROOT, 'assets/logo/gunsmith3d_icon.png'))
    shrink(big, 256).save(os.path.join(ROOT, 'assets/logo/gunsmith3d.png'))
    write_ico(os.path.join(ROOT, 'assets/logo/gunsmith3d.ico'),
              [shrink(sm if s <= 48 else big, s) for s in (16, 24, 32, 48, 64, 128, 256)])
    shrink(sm, 512).save(os.path.join(ROOT, 'assets/logo/gunsmith3d_icon_small.png'))
    print('wrote assets/logo/gunsmith3d_icon.png, gunsmith3d_icon_small.png, gunsmith3d.png, gunsmith3d.ico')

if __name__ == '__main__':
    main()
