#!/usr/bin/env python3
"""Makes the built-in grain and finish textures (assets/textures/*.jpg): light greyscale pictures that repeat
seamlessly, tinted by a part's colour in the game. Everything is built from noise made in frequency space (so it
wraps round at the edges by construction) and from patterns with a whole number of repeats across the tile.

Each finish also gets a height picture (<name>_h.png, 0.10.13): how high the surface stands at each point (white =
the top, black = the deepest), used by the game for its relief and parallax depth. `--heights` writes only those.

Run it, then tools/embed_textures.py."""
import sys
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


# ---- (0.10.3, the owner's: "more metallic, rubber and polymer ones") -----------------------------------------------
def emboss(h, k=1.0):
    """A height map shaded as if lit from the top left (the light baked into the picture, as the grains are)."""
    gx = np.roll(h, -1, axis=1) - np.roll(h, 1, axis=1)
    gy = np.roll(h, -1, axis=0) - np.roll(h, 1, axis=0)
    g = -(gx + gy)
    return 0.35 * (h - h.mean()) / (h.std() + 1e-9) + k * g / (g.std() + 1e-9)


def wrapd(cx, cy):
    """Distances (dx, dy) from every pixel to a point, the shortest way round the tile."""
    return (x - cx + 0.5) % 1 - 0.5, (y - cy + 0.5) % 1 - 0.5


def worley(seed, n, jitter=1.0, grid=True):
    """Distance to the nearest of n scattered points, and to the second nearest (cells: hammer marks, cobbles)."""
    r = np.random.default_rng(seed)
    pts = []
    if grid:
        m = int(round(np.sqrt(n)))
        for i in range(m):
            for j in range(m):
                pts.append(((i + 0.5 + jitter * (r.random() - 0.5)) / m, (j + 0.5 + jitter * (r.random() - 0.5)) / m))
    else:
        pts = [(r.random(), r.random()) for _ in range(n)]
    d1 = np.full((N, N), 9.0)
    d2 = np.full((N, N), 9.0)
    for cx, cy in pts:
        dx, dy = wrapd(cx, cy)
        d = np.hypot(dx, dy)
        d2 = np.where(d < d1, d1, np.minimum(d2, d))
        d1 = np.minimum(d1, d)
    return d1, d2


def tri(v):
    """A triangle wave 0..1..0 with period 1."""
    return 1 - 2 * np.abs(np.mod(v, 1.0) - 0.5)


# metals
def bead_blasted():
    return noise(50, 220) + 0.6 * noise(51, 120) + 0.25 * noise(52, 4)


def parkerized():
    c = np.abs(noise(53, 140))
    return 1.0 * c + 0.5 * noise(54, 70) + 0.5 * noise(55, 6)


def cerakote():
    return 0.7 * noise(56, 28) + 0.35 * noise(57, 90) + 0.3 * noise(58, 3)


def flycut():
    # a fly cutter's overlapping arcs: the tool swept round while the work moved along
    s = 36 * x + 5 * np.cos(TAU * y)
    return 0.9 * np.sin(TAU * s) + 0.35 * noise(59, 2, 200) + 0.3 * noise(60, 3)


def turned():
    # lathe-turned: fine, very regular lines round the part, a little chatter
    return np.sin(TAU * (140 * y + 0.3 * noise(61, 2, 1))) + 0.4 * noise(62, 1.5, 250) + 0.5 * np.cos(TAU * 2 * y)


def jeweled(height=False):
    # engine turning: overlapping spots, each polished in a circle so it catches the light on one side
    v = np.zeros((N, N))
    hh = np.zeros((N, N))
    m = 8
    for j in range(m):
        for i in range(m):
            cx, cy = (i + 0.5 * (j % 2)) / m, j / m
            dx, dy = wrapd(cx, cy)
            d = np.hypot(dx, dy)
            inside = d < 0.62 / m
            th = np.arctan2(dy, dx)
            spot = np.cos(th - 0.8) * (0.5 + 0.5 * d * m / 0.62) + 0.25 * np.sin(TAU * d * 90)
            v = np.where(inside, spot, v)
            hh = np.where(inside, np.sin(TAU * d * 90) - 0.6 * (d * m / 0.62) ** 2, hh)   # fine rings, each spot a shallow dish
    return hh if height else v + 0.15 * noise(63, 60)


def knurled():
    h = -np.abs(np.sin(np.pi * 16 * (x + y))) - np.abs(np.sin(np.pi * 16 * (x - y)))
    return emboss(h, 1.2) + 0.15 * noise(64, 90)


def damascus():
    s = 14 * y + 0.9 * np.sin(TAU * (2 * x + 0.4 * noise(65, 2))) + 0.7 * noise(66, 3, 2)
    s = warp(s, 0.03 * noise(67, 4), 0.02 * noise(68, 5))
    return np.tanh(2.2 * np.sin(TAU * s)) + 0.15 * noise(69, 80)


def case_hardened():
    b = noise(70, 7)
    for k in range(2):
        b = warp(b, 0.06 * noise(71 + k, 3), 0.06 * noise(73 + k, 3))
    return 1.2 * np.tanh(1.5 * np.sin(2.4 * b)) + 0.6 * noise(75, 14) + 0.2 * noise(76, 90)


def hammered():
    d1, d2 = worley(77, 100, 0.9)
    h = -(d1 * 10) ** 2
    return emboss(h, 1.1) + 0.2 * noise(78, 100)


def cast():
    pits = np.clip(noise(79, 160) - 2.0, 0, None)
    return 0.8 * noise(80, 130) + 0.6 * noise(81, 40) + 0.3 * noise(82, 6) - 2.0 * pits


def polished():
    return 0.9 * np.cos(TAU * (x + y + 0.06 * noise(83, 2))) + 0.15 * noise(84, 2, 300)


def diamond_plate():
    # raised lozenges in a herringbone, as on a step
    m = 5
    gx, gy = np.mod(x * m, 1.0), np.mod(y * m, 1.0)
    ci = np.floor(x * m) + np.floor(y * m)
    a = np.where(np.mod(ci, 2) == 0, 1.0, -1.0)
    u = (gx - 0.5) * 0.7071 + a * (gy - 0.5) * 0.7071
    w = -a * (gx - 0.5) * 0.7071 + (gy - 0.5) * 0.7071
    h = np.clip(1 - (u / 0.4) ** 2 - (w / 0.13) ** 2, 0, None) ** 0.5
    return emboss(h, 1.3) + 0.3 * noise(85, 60)


# polymers
def poly_matte():
    return noise(86, 160) + 0.3 * noise(87, 8)


def poly_sand():
    return np.abs(noise(88, 100)) + 0.5 * noise(89, 180)


def grip_tape():
    g = noise(90, 140)
    return 1.6 * np.clip(g - 0.6, 0, None) - 0.8 * np.clip(-g - 0.6, 0, None) + 0.3 * noise(91, 200)


def poly_checkered():
    k = 12
    h = -np.exp(-(np.sin(np.pi * k * (x + y)) / 0.18) ** 2) - np.exp(-(np.sin(np.pi * k * (x - y)) / 0.18) ** 2)
    return emboss(h, 1.0) + 0.4 * noise(92, 140)


def hexagons(m=8, rows=10):
    """Distance to the nearest hexagon's edge (0 at the edge, ~0.5 at the middle, in cells)."""
    best = np.full((N, N), 9.0)
    edge = np.zeros((N, N))
    for j in range(rows):
        for i in range(m):
            cx, cy = (i + 0.5 * (j % 2)) / m, (j + 0.5) / rows
            dx, dy = wrapd(cx, cy)
            dx, dy = dx * m, dy * rows * 0.866
            hd = np.maximum(np.abs(dx), np.abs(dx) * 0.5 + np.abs(dy) * 0.866)
            closer = hd < best
            best = np.where(closer, hd, best)
    return 0.5 - best


def poly_hex():
    e = hexagons()
    h = np.clip(e / 0.06, 0, 1)
    return emboss(h, 1.2) + 0.35 * noise(93, 150)


def carbon_fibre():
    # a 2x2 twill: tows across and down, each passing over two and under two, stepping one along each row
    m = 16
    i, j = np.floor(x * m), np.floor(y * m)
    u, w = np.mod(x * m, 1.0), np.mod(y * m, 1.0)
    across = np.mod(i + j, 4) < 2
    cs = np.where(across, np.sin(np.pi * w), np.sin(np.pi * u))
    fib = np.where(across, noise(94, 3, 250), noise(95, 250, 3))
    sheen = np.where(across, 0.6, -0.6)
    return 1.0 * cs + 0.35 * fib + sheen


def serrated():
    h = tri(28 * y) ** 1.5
    return emboss(h, 1.4) + 0.3 * noise(96, 120)


def dimpled():
    m, rows = 12, 12
    h = np.zeros((N, N))
    for j in range(rows):
        for i in range(m):
            dx, dy = wrapd((i + 0.5 * (j % 2)) / m, (j + 0.5) / rows)
            h -= np.exp(-((np.hypot(dx, dy) * m) / 0.3) ** 2)
    return emboss(h, 1.1) + 0.3 * noise(97, 150)


# rubbers
def rubber_matte():
    return 0.6 * noise(98, 60) + 0.4 * noise(99, 200) + 0.4 * noise(100, 5)


def rubber_ribbed():
    h = np.sin(np.pi * np.mod(10 * y, 1.0)) ** 0.6
    return emboss(h, 1.5) + 0.25 * noise(101, 90)


def rubber_waffle():
    m = 10
    u, w = np.mod(x * m, 1.0), np.mod(y * m, 1.0)
    h = np.clip(np.minimum(np.minimum(u, 1 - u), np.minimum(w, 1 - w)) / 0.12, 0, 1)
    return emboss(h, 1.3) + 0.25 * noise(102, 120)


def rubber_cobble():
    d1, d2 = worley(103, 64, 0.8)
    h = np.clip((d2 - d1) * 14, 0, 1) ** 0.5
    return emboss(h, 1.2) + 0.3 * noise(104, 120)


def rubber_diamond():
    k = 7
    h = np.clip(np.minimum(tri(k * (x + y)), tri(k * (x - y))) / 0.25, 0, 1)
    return emboss(h, 1.3) + 0.25 * noise(105, 120)


def rubber_honeycomb():
    e = hexagons(10, 12)
    h = -np.clip((e - 0.07) / 0.05, 0, 1)    # cells sunk in, thin walls left standing
    return emboss(h, 1.2) + 0.25 * noise(106, 120)


def rubber_dots():
    m, rows = 10, 10
    h = np.zeros((N, N))
    for j in range(rows):
        for i in range(m):
            dx, dy = wrapd((i + 0.5 * (j % 2)) / m, (j + 0.5) / rows)
            h += np.clip(1 - ((np.hypot(dx, dy) * m) / 0.28) ** 2, 0, None) ** 0.5
    return emboss(h, 1.3) + 0.25 * noise(107, 120)



# ---- heights (0.10.13): what stands up and what's sunk in; for most noise finishes the picture itself, for the patterns
# their own height map, and for finishes whose look is colour, not shape (figure in wood, case colours), only the fine part
def _knurled_h(): return -np.abs(np.sin(np.pi * 16 * (x + y))) - np.abs(np.sin(np.pi * 16 * (x - y)))
def _hammered_h(): return -(worley(77, 100, 0.9)[0] * 10) ** 2
def _diamond_h():
    m = 5
    gx, gy = np.mod(x * m, 1.0), np.mod(y * m, 1.0)
    ci = np.floor(x * m) + np.floor(y * m)
    a = np.where(np.mod(ci, 2) == 0, 1.0, -1.0)
    u = (gx - 0.5) * 0.7071 + a * (gy - 0.5) * 0.7071
    w = -a * (gx - 0.5) * 0.7071 + (gy - 0.5) * 0.7071
    return np.clip(1 - (u / 0.4) ** 2 - (w / 0.13) ** 2, 0, None) ** 0.5
def _checkered_h():
    k = 12
    return -np.exp(-(np.sin(np.pi * k * (x + y)) / 0.18) ** 2) - np.exp(-(np.sin(np.pi * k * (x - y)) / 0.18) ** 2)
def _dimpled_h():
    h = np.zeros((N, N))
    for j in range(12):
        for i in range(12):
            dx, dy = wrapd((i + 0.5 * (j % 2)) / 12, (j + 0.5) / 12)
            h -= np.exp(-((np.hypot(dx, dy) * 12) / 0.3) ** 2)
    return h
def _dots_h():
    h = np.zeros((N, N))
    for j in range(10):
        for i in range(10):
            dx, dy = wrapd((i + 0.5 * (j % 2)) / 10, (j + 0.5) / 10)
            h += np.clip(1 - ((np.hypot(dx, dy) * 10) / 0.28) ** 2, 0, None) ** 0.5
    return h
def _carbon_h():
    m = 16
    i, j = np.floor(x * m), np.floor(y * m)
    u, w = np.mod(x * m, 1.0), np.mod(y * m, 1.0)
    across = np.mod(i + j, 4) < 2
    return np.where(across, np.sin(np.pi * w), np.sin(np.pi * u)) + 0.2 * np.where(across, noise(94, 3, 250), noise(95, 250, 3))
def _curly_h():
    return 0.35 * rings(28 * x + 0.4 * noise(22, 2, 1), 4) + 0.35 * fibres(23)
def _flame_h():
    return 0.6 * rings(22 * x + 0.5 * noise(25, 2, 1), 3) + 0.45 * fibres(26)

HEIGHTS = {
    'grain_straight': straight, 'grain_wavy': wavy, 'grain_cathedral': cathedral, 'grain_burl': burl,
    'grain_quartersawn': quartersawn, 'grain_curly': _curly_h, 'grain_flame': _flame_h, 'grain_knotty': knotty,
    'grain_fine': fine_straight,
    'brushed_metal': lambda: noise(34, 1.5, 200) + 0.5 * noise(35, 3, 80),
    'stippled_polymer': stipple, 'pebbled_grain': pebble,
    'metal_bead_blasted': lambda: noise(50, 220) + 0.6 * noise(51, 120),
    'metal_parkerized': lambda: np.abs(noise(53, 140)) + 0.5 * noise(54, 70),
    'metal_cerakote': lambda: 0.6 * noise(56, 28) + 0.5 * noise(57, 90),
    'metal_flycut': lambda: np.sin(TAU * (36 * x + 5 * np.cos(TAU * y))) + 0.2 * noise(59, 2, 200),
    'metal_turned': lambda: np.sin(TAU * (140 * y + 0.3 * noise(61, 2, 1))) + 0.4 * noise(62, 1.5, 250),
    'metal_jeweled': lambda: jeweled(True),
    'metal_knurled': _knurled_h,
    'metal_damascus': lambda: np.tanh(2.2 * np.sin(TAU * warp(14 * y + 0.9 * np.sin(TAU * (2 * x + 0.4 * noise(65, 2))) + 0.7 * noise(66, 3, 2), 0.03 * noise(67, 4), 0.02 * noise(68, 5)))),
    'metal_case_hardened': lambda: noise(76, 90),
    'metal_hammered': _hammered_h, 'metal_cast': cast, 'metal_polished': lambda: noise(84, 2, 300),
    'metal_diamond_plate': _diamond_h,
    'poly_matte': poly_matte, 'poly_sand': poly_sand, 'poly_grip_tape': grip_tape, 'poly_checkered': _checkered_h,
    'poly_hex': lambda: np.clip(hexagons() / 0.06, 0, 1), 'poly_carbon': _carbon_h,
    'poly_serrated': lambda: tri(28 * y) ** 1.5, 'poly_dimpled': _dimpled_h,
    'rubber_matte': rubber_matte,
    'rubber_ribbed': lambda: np.sin(np.pi * np.mod(10 * y, 1.0)) ** 0.6,
    'rubber_waffle': lambda: np.clip(np.minimum(np.minimum(np.mod(x * 10, 1.0), 1 - np.mod(x * 10, 1.0)), np.minimum(np.mod(y * 10, 1.0), 1 - np.mod(y * 10, 1.0))) / 0.12, 0, 1),
    'rubber_cobble': lambda: np.clip((lambda d: (d[1] - d[0]) * 14)(worley(103, 64, 0.8)), 0, 1) ** 0.5,
    'rubber_diamond': lambda: np.clip(np.minimum(tri(7 * (x + y)), tri(7 * (x - y))) / 0.25, 0, 1),
    'rubber_honeycomb': lambda: -np.clip((hexagons(10, 12) - 0.07) / 0.05, 0, 1),
    'rubber_dots': _dots_h,
}


def save_height(name, h):
    lo, hi = np.percentile(h, 0.3), np.percentile(h, 99.7)
    v = np.clip((h - lo) / max(hi - lo, 1e-9), 0, 1)
    Image.fromarray((v * 255 + 0.5).astype(np.uint8), 'L').save(os.path.join(OUT, name + '_h.png'), optimize=True)
    print('wrote', name + '_h.png')


if __name__ == '__main__':
    os.makedirs(OUT, exist_ok=True)
    for name, f in HEIGHTS.items():
        save_height(name, f())
    if '--heights' in sys.argv:
        sys.exit(0)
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
    for name, f, mean, spread in [
            ('metal_bead_blasted.jpg', bead_blasted, 212, 12), ('metal_parkerized.jpg', parkerized, 200, 16),
            ('metal_cerakote.jpg', cerakote, 214, 9), ('metal_flycut.jpg', flycut, 214, 16),
            ('metal_turned.jpg', turned, 214, 14), ('metal_jeweled.jpg', jeweled, 210, 24),
            ('metal_knurled.jpg', knurled, 200, 30), ('metal_damascus.jpg', damascus, 196, 36),
            ('metal_case_hardened.jpg', case_hardened, 200, 30), ('metal_hammered.jpg', hammered, 208, 22),
            ('metal_cast.jpg', cast, 204, 18), ('metal_polished.jpg', polished, 222, 14),
            ('metal_diamond_plate.jpg', diamond_plate, 204, 26),
            ('poly_matte.jpg', poly_matte, 214, 8), ('poly_sand.jpg', poly_sand, 210, 14),
            ('poly_grip_tape.jpg', grip_tape, 200, 26), ('poly_checkered.jpg', poly_checkered, 206, 24),
            ('poly_hex.jpg', poly_hex, 206, 22), ('poly_carbon.jpg', carbon_fibre, 200, 30),
            ('poly_serrated.jpg', serrated, 206, 24), ('poly_dimpled.jpg', dimpled, 210, 18),
            ('rubber_matte.jpg', rubber_matte, 212, 10), ('rubber_ribbed.jpg', rubber_ribbed, 204, 28),
            ('rubber_waffle.jpg', rubber_waffle, 204, 26), ('rubber_cobble.jpg', rubber_cobble, 204, 26),
            ('rubber_diamond.jpg', rubber_diamond, 204, 26), ('rubber_honeycomb.jpg', rubber_honeycomb, 204, 26),
            ('rubber_dots.jpg', rubber_dots, 206, 24)]:
        save(name, f(), mean, spread)
