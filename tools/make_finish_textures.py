#!/usr/bin/env python3
"""Makes the built-in grain and finish textures (assets/textures/*.jpg): light greyscale pictures that repeat
seamlessly, tinted by a part's colour in the game. Everything is built from noise made in frequency space (so it
wraps round at the edges by construction) and from patterns with a whole number of repeats across the tile.

Run it, then tools/embed_textures.py."""
import os
import numpy as np
from PIL import Image

N = 512
HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, '..', 'assets', 'textures')
y, x = np.mgrid[0:N, 0:N] / N    # 0..1, rows are y
TAU = 2 * np.pi


def noise(seed, sx, sy=None, power=0.0):
    """Smooth noise that repeats every tile: white noise filtered to wavelengths around 1/sx across, 1/sy down."""
    sy = sx if sy is None else sy
    r = np.random.default_rng(seed)
    f = np.fft.fft2(r.standard_normal((N, N)))
    fy = np.fft.fftfreq(N)[:, None] * N
    fx = np.fft.fftfreq(N)[None, :] * N
    g = np.exp(-((fx / sx) ** 2 + (fy / sy) ** 2))
    if power:
        g *= (1 + np.hypot(fx, fy)) ** -power
    n = np.real(np.fft.ifft2(f * g))
    return (n - n.mean()) / (n.std() + 1e-9)


def save(name, v, mean=218, spread=22):
    v = (v - v.mean()) / (v.std() + 1e-9)
    img = np.clip(mean + spread * v, 0, 255).astype(np.uint8)
    Image.fromarray(img, 'L').convert('RGB').save(os.path.join(OUT, name), quality=90)
    print('wrote', name)


def fibres(seed, along_y=True, k=3.0):
    """Fine fibres running along the grain."""
    return noise(seed, 90, 4) if along_y else noise(seed, 4, 90)


def rings(s, sharp=3.0):
    """Growth rings from a ring coordinate: light early wood darkening through the year to a sharp late-wood line."""
    p = np.mod(s, 1.0)
    return -(0.55 * p ** 3 + np.exp(-((p - 0.97) / 0.05) ** 2 * sharp / 3) + np.exp(-((p + 0.03) / 0.05) ** 2 * sharp / 3))


def warp(field, dx, dy):
    """Samples a tile at positions moved by dx, dy (in tile units), wrapping round."""
    iy = (np.round((y + dy) * N).astype(int)) % N
    ix = (np.round((x + dx) * N).astype(int)) % N
    return field[iy, ix]


def straight():
    w = 0.03 * noise(1, 3, 1)
    s = 26 * x + 0.6 * noise(2, 2, 1) + w * 20
    return rings(s) + 0.55 * fibres(3) + 0.25 * noise(4, 2, 1)


def wavy():
    s = 14 * y + 0.9 * np.sin(TAU * (x + 0.2 * noise(5, 2) * 0.3)) + 0.9 * noise(6, 2.5, 2)
    v = rings(s, 2)
    return v + 0.45 * noise(8, 5, 70)


def cathedral():
    # nested arches: rings of a cone cut lengthwise, pointing along y; a whole number of repeats down the tile
    a = 3.4 * (1 - np.cos(TAU * x)) / 2
    s = a * 3.2 - 4 * y + 0.35 * noise(9, 3, 2)
    s2 = 22 * x + 0.5 * noise(10, 2, 1)
    return 0.9 * rings(s, 2.5) + 0.35 * rings(s2, 4) + 0.5 * fibres(11)


def burl():
    # swirls: a field warped round itself twice, its contours as the fibres
    b = noise(15, 6)
    for k in range(3):
        b = warp(b, 0.05 * noise(12 + 2 * k, 4), 0.05 * noise(13 + 2 * k, 4))
    v = rings(b * 2.4, 2) + 0.2 * noise(44, 30)
    eyes = np.zeros((N, N))
    r = np.random.default_rng(17)
    for _ in range(36):
        cx, cy, rad = r.random(), r.random(), 0.006 + 0.008 * r.random()
        dx = (x - cx + 0.5) % 1 - 0.5
        dy = (y - cy + 0.5) % 1 - 0.5
        d = np.hypot(dx, dy)
        eyes += np.exp(-(d / rad) ** 2) * 1.0 - np.exp(-((d - rad * 1.8) / (rad * 0.5)) ** 2) * 0.4
    return v + 0.25 * noise(18, 40) - eyes * 0.9


def quartersawn():
    s = 30 * x + 0.4 * noise(19, 2, 1)
    v = 0.7 * rings(s, 4) + 0.5 * fibres(20)
    fleck = noise(21, 5, 26)           # medullary rays: short light dashes across the grain
    v += 1.3 * np.clip(fleck - 1.2, 0, None) ** 0.7 - 0.5 * np.clip(-fleck - 1.4, 0, None)
    return v


def curly():
    s = 28 * x + 0.4 * noise(22, 2, 1)
    v = 0.35 * rings(s, 4) + 0.35 * fibres(23)
    band = np.sin(TAU * (16 * y + 0.25 * noise(24, 2, 1) + 0.12 * np.sin(TAU * 2 * x)))
    return v + 0.8 * np.tanh(1.5 * band) * (0.7 + 0.3 * noise(43, 3, 1))


def flame():
    s = 22 * x + 0.5 * noise(25, 2, 1)
    v = 0.6 * rings(s, 3) + 0.45 * fibres(26)
    band = np.sin(TAU * (12 * y + 1.6 * np.sin(TAU * (3 * x)) * 0.5 + 0.6 * noise(27, 3, 2) * 0.5 + 2 * x))
    return v + 1.0 * np.sign(band) * np.abs(band) ** 0.6 * (0.6 + 0.4 * noise(28, 4))


def knotty():
    s = 16 * y + 0.6 * noise(29, 2, 3)
    knots = [(0.18, 0.37, 0.05), (0.8, 0.17, 0.06), (0.58, 0.62, 0.055)]
    dk = np.zeros((N, N))
    for cx, cy, rad in knots:
        dx = (x - cx + 0.5) % 1 - 0.5
        dy = (y - cy + 0.5) % 1 - 0.5
        d = np.hypot(dx / 1.8, dy)
        s += 2.2 * np.exp(-(d / (rad * 1.8)) ** 2) * np.sign(dy + 1e-6) * 0.5
        dk += np.exp(-(d / (rad * 0.35)) ** 2)
        s += 5.0 * np.exp(-(d / (rad * 1.3)) ** 2) * (d / rad)   # rings round the knot
    v = rings(s, 2.5) + 0.45 * noise(30, 5, 70)
    return v - 1.4 * dk


def fine_straight():
    s = 40 * y + 0.4 * noise(31, 1, 3)
    return 0.6 * rings(s, 4) + 0.7 * noise(32, 5, 120) + 0.3 * noise(33, 6, 2)


def brushed():
    v = 1.0 * noise(34, 1.5, 200) + 0.5 * noise(35, 3, 80)    # fine lines along x
    sheen = np.cos(TAU * (x * 2 + 0.05 * noise(36, 2)))       # broad bands where the light catches
    return v + 0.9 * sheen


def stipple():
    v = noise(37, 110) + 0.5 * noise(38, 60) + 0.8 * noise(39, 5)
    return v


def pebble():
    # leather-like pebbled grain: cells with soft edges
    n = noise(40, 70)
    cells = -np.abs(noise(41, 45))
    return 1.2 * cells + 0.4 * n + 0.3 * noise(42, 4)


if __name__ == '__main__':
    os.makedirs(OUT, exist_ok=True)
    save('grain_straight.jpg', straight(), 216, 20)
    save('grain_wavy.jpg', wavy(), 216, 20)
    save('grain_cathedral.jpg', cathedral(), 216, 20)
    save('grain_burl.jpg', burl(), 214, 22)
    save('grain_quartersawn.jpg', quartersawn(), 216, 20)
    save('grain_curly.jpg', curly(), 214, 22)
    save('grain_flame.jpg', flame(), 212, 24)
    save('grain_knotty.jpg', knotty(), 216, 20)
    save('grain_fine.jpg', fine_straight(), 220, 16)
    save('brushed_metal.jpg', brushed(), 214, 16)
    save('stippled_polymer.jpg', stipple(), 210, 16)
    save('pebbled_grain.jpg', pebble(), 212, 16)
