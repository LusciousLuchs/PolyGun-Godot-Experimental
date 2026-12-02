#!/usr/bin/env python3
"""The Neon career's starter shop: a cramped unit on a wet back alley in a neon city, writes
assets/defaults/maps/neon_garage.gsmap (embedded by tools/embed_defaults.py). Same inside as the gunsmith's garage
(x -6..6, z -11.95..-5.1, the front at x 6.4 facing +x, so the career's zones and things fit the same), but the
opposite in mood: stained concrete and steel inside, pipes, cable trays and caged lights overhead, graffiti, a
roller shutter; outside a narrow alley between tall grimy blocks, puddles, dumpsters, vents, fire escapes, cables
across the gap and neon everywhere ("neon" faces glow in their own colour).

Coordinates: metres, y up. The shop floor is at 0, the alley at -0.12. Every block is locked except the shop's
contents (the player's to move)."""
import itertools, json, math, os


brushes, ents = [], []

def hexc(c):
    return None if c is None else (c.upper() + 'FF' if len(c) == 6 else c.upper())

def hull_planes(pts):
    """the faces of the convex hull of pts: (normal, d) with dot(n, p) <= d inside"""
    out = []
    n = len(pts)
    for a, b, c in itertools.combinations(range(n), 3):
        pa, pb, pc = pts[a], pts[b], pts[c]
        u = [pb[i] - pa[i] for i in range(3)]; v = [pc[i] - pa[i] for i in range(3)]
        nn = [u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]]
        L = math.sqrt(sum(x * x for x in nn))
        if L < 1e-9:
            continue
        nn = [x / L for x in nn]
        d = sum(nn[i] * pa[i] for i in range(3))
        above = below = 0
        for p in pts:
            e = sum(nn[i] * p[i] for i in range(3)) - d
            if e > 1e-7: above += 1
            elif e < -1e-7: below += 1
        if above and below:
            continue
        if not above and not below:
            continue
        if above:
            nn = [-x for x in nn]; d = -d
        if any(abs(o[1] - d) < 1e-6 and sum(o[0][i] * nn[i] for i in range(3)) > 1 - 1e-7 for o in out):
            continue
        out.append((nn, d))
    return out

def solid(pts, mat, color=None, scale=1.0, locked=True, look=None):
    """a block round these points; look(normal) -> (mat, color, scale) per face, else mat/color/scale"""
    faces = []
    for nn, d in hull_planes(pts):
        m, c, s = (look(nn) if look else None) or (mat, color, scale)
        f = {"n": [round(x, 7) for x in nn], "d": round(d, 6), "mat": m}
        if s != 1: f["scale"] = s
        if c: f["color"] = hexc(c)
        faces.append(f)
    b = {"faces": faces}
    if locked: b["locked"] = True
    brushes.append(b)
    return b

def box(a, b, mat, color=None, scale=1.0, locked=True, look=None):
    x0, x1 = sorted((a[0], b[0])); y0, y1 = sorted((a[1], b[1])); z0, z1 = sorted((a[2], b[2]))
    if x1 - x0 < 1e-4 or y1 - y0 < 1e-4 or z1 - z0 < 1e-4:
        return None
    pts = [(x, y, z) for x in (x0, x1) for y in (y0, y1) for z in (z0, z1)]
    return solid(pts, mat, color, scale, locked, look)

def cyl(cx, cz, r, y0, y1, mat, color=None, sides=10, locked=True, scale=1.0):
    pts = []
    for k in range(sides):
        t = 2 * math.pi * k / sides + math.pi / sides
        for y in (y0, y1):
            pts.append((cx + r * math.cos(t), y, cz + r * math.sin(t)))
    return solid(pts, mat, color, scale, locked)

def hcyl(c, r, half, axis, mat, color=None, sides=12, locked=True):
    """a cylinder lying along x or z (wheels)"""
    pts = []
    for k in range(sides):
        t = 2 * math.pi * k / sides
        for s in (-half, half):
            if axis == 'x': pts.append((c[0] + s, c[1] + r * math.cos(t), c[2] + r * math.sin(t)))
            else: pts.append((c[0] + r * math.cos(t), c[1] + r * math.sin(t), c[2] + s))
    return solid(pts, mat, color, 1.0, locked)

def ball(c, r, mat, color=None, sides=8, squash=1.0, locked=True, scale=1.0):
    pts = [(c[0], c[1] + r * squash, c[2]), (c[0], c[1] - r * squash, c[2])]
    rings = 4
    for i in range(1, rings):
        ph = math.pi * i / rings
        for k in range(sides):
            t = 2 * math.pi * k / sides + (i % 2) * math.pi / sides
            pts.append((c[0] + r * math.sin(ph) * math.cos(t), c[1] + r * squash * math.cos(ph), c[2] + r * math.sin(ph) * math.sin(t)))
    return solid(pts, mat, color, scale, locked)

def ent(t, pos, yaw=0.0, **kw):
    e = {"type": t, "pos": [round(pos[0], 4), round(pos[1], 4), round(pos[2], 4)], "yaw": yaw}
    e.update(kw)
    ents.append(e)

def lamp(pos, power, rng, color=(1.0, 0.86, 0.66), cone=0.0, pitch=-90.0):
    ent("light", pos, 0.0, light={"color": list(color), "power": power, "range": rng, "cone": cone, "pitch": pitch})


A = -0.12                 # the alley's surface

def neon(a, b, color, locked=True):
    """a glowing block (a neon tube, a lit screen or window)"""
    return box(a, b, "neon", color, 1.0, locked)

def tube(p0, p1, r, color):
    """a neon tube from p0 to p1 lying in a wall that faces along x (p = (x, y, z)); r its half-thickness"""
    dy, dz = p1[1] - p0[1], p1[2] - p0[2]
    L = math.hypot(dy, dz)
    if L < 1e-6: return
    ny, nz = -dz / L * r, dy / L * r
    ey, ez = dy / L * r, dz / L * r   # (each end a little past the point, so corners join)
    pts = []
    for (y, z) in ((p0[1] - ey, p0[2] - ez), (p1[1] + ey, p1[2] + ez)):
        for s in (-1, 1):
            for x in (p0[0] - r, p0[0] + r):
                pts.append((x, y + s * ny, z + s * nz))
    solid(pts, "neon", color)

GLYPH = {   # single-stroke letters on a 2 x 3 grid (x right, y up)
    "A": [(0, 0, 0, 2), (0, 2, 1, 3), (1, 3, 2, 2), (2, 2, 2, 0), (0, 1.4, 2, 1.4)],
    "R": [(0, 0, 0, 3), (0, 3, 1.6, 3), (1.6, 3, 2, 2.6), (2, 2.6, 2, 1.9), (2, 1.9, 1.6, 1.5), (1.6, 1.5, 0, 1.5), (0.9, 1.5, 2, 0)],
    "M": [(0, 0, 0, 3), (0, 3, 1, 1.6), (1, 1.6, 2, 3), (2, 3, 2, 0)],
    "S": [(2, 3, 0.4, 3), (0.4, 3, 0, 2.6), (0, 2.6, 0, 1.9), (0, 1.9, 0.4, 1.5), (0.4, 1.5, 1.6, 1.5), (1.6, 1.5, 2, 1.1), (2, 1.1, 2, 0.4), (2, 0.4, 1.6, 0), (1.6, 0, 0, 0)],
    "G": [(2, 3, 0, 3), (0, 3, 0, 0), (0, 0, 2, 0), (2, 0, 2, 1.4), (2, 1.4, 1.1, 1.4)],
    "U": [(0, 3, 0, 0), (0, 0, 2, 0), (2, 0, 2, 3)],
    "N": [(0, 0, 0, 3), (0, 3, 2, 0), (2, 0, 2, 3)],
    "O": [(0, 0, 0, 3), (0, 3, 2, 3), (2, 3, 2, 0), (2, 0, 0, 0)],
    "P": [(0, 0, 0, 3), (0, 3, 2, 3), (2, 3, 2, 1.5), (2, 1.5, 0, 1.5)],
    "E": [(2, 3, 0, 3), (0, 3, 0, 0), (0, 0, 2, 0), (0, 1.5, 1.5, 1.5)],
    "L": [(0, 3, 0, 0), (0, 0, 2, 0)],
    "C": [(2, 3, 0, 3), (0, 3, 0, 0), (0, 0, 2, 0)],
    "T": [(0, 3, 2, 3), (1, 3, 1, 0)],
    "Y": [(0, 3, 1, 1.6), (2, 3, 1, 1.6), (1, 1.6, 1, 0)],
    "B": [(0, 0, 0, 3), (0, 3, 1.6, 3), (1.6, 3, 2, 2.6), (2, 2.6, 1.6, 1.5), (0, 1.5, 1.6, 1.5), (1.6, 1.5, 2, 1.1), (2, 1.1, 2, 0.4), (2, 0.4, 1.6, 0), (1.6, 0, 0, 0)],
    "R0": [],
    "2": [(0, 3, 2, 3), (2, 3, 2, 1.5), (2, 1.5, 0, 1.5), (0, 1.5, 0, 0), (0, 0, 2, 0)],
    "4": [(0, 3, 0, 1.5), (0, 1.5, 2, 1.5), (2, 3, 2, 0)],
    "7": [(0, 3, 2, 3), (2, 3, 0.8, 0)],
    "/": [(0, 0, 2, 3)],
}

def neon_text(text, x, y0, z0, h, color, facing=1, r=0.035):
    """neon letters on a wall at x facing +x (facing 1: they read toward -z) or -x (facing -1: toward +z)"""
    s = h / 3.0
    z = z0
    for ch in text:
        if ch == " ":
            z -= facing * 1.6 * s; continue
        for (ax, ay, bx, by) in GLYPH.get(ch, []):
            tube((x, y0 + ay * s, z - facing * ax * s), (x, y0 + by * s, z - facing * bx * s), r, color)
        z -= facing * 2.9 * s

PINK, CYAN, VIOLET, GREEN, AMBER, RED = "FF2FA8", "29E6FF", "9B4DFF", "3BFF8A", "FFB02E", "FF3B3B"

# ---------------------------------------------------------------- the alley
box((-30, -1.2, -60), (60, A, 52), "asphalt", "34363E", 1.0)          # wet black asphalt everywhere
for (x0, x1, z0, z1) in ((8.0, 10.4, -14.0, -11.0), (11.5, 14.0, -3.0, 1.5), (7.2, 9.0, 4.0, 6.0), (12.5, 15.0, -24.0, -20.0), (9.0, 11.0, 12.0, 15.5)):
    box((x0, A, z0), (x1, A + 0.004, z1), "tile", "0B0D12", 1.0)        # puddles (dark, glossy)
box((6.4, A, -60), (8.0, A + 0.12, 52), "concrete_dark", "2A2B30", 0.6)  # the kerb along our side
box((15.6, A, -60), (17.2, A + 0.12, 52), "concrete_dark", "2A2B30", 0.6)
box((10.9, A, -60), (11.1, A + 0.003, 52), "paint_white", "6A6B40")    # a faded line down the middle
# ---------------------------------------------------------------- our block: grimy concrete, the shop's unit in it
GR = ("concrete_dark", "3A3A40", 0.6)
box((6.4, A, -40), (6.9, 14.0, -12.3), *GR)      # the facade either side of the shop, all the way up
box((6.4, A, -4.8), (6.9, 14.0, 30), *GR)
box((6.4, 2.8, -12.3), (6.9, 14.0, -4.8), *GR)   # above the shop
box((-6.4, 2.8, -12.3), (6.4, 14.0, -4.8), *GR)  # the building over the shop (solid: its floors aren't yours)
for y in (3.8, 7.0, 10.2):                       # upstairs windows: some lit, some dark
    for i, zc in enumerate((-36, -30, -24, -16, -1, 6, 13, 20, 26)):
        lit = (i * 7 + int(y)) % 3 != 0
        box((6.9, y, zc - 0.9), (6.95, y + 1.5, zc + 0.9), "steel", "202228")
        if lit: neon((6.92, y + 0.08, zc - 0.82), (6.97, y + 1.42, zc + 0.82), ["3A2A55", "203B4A", "4A2A2A", "2C4038"][(i + int(y)) % 4])
        else: box((6.92, y + 0.08, zc - 0.82), (6.97, y + 1.42, zc + 0.82), "glass")
# the shop's front: a raised roller shutter, steel frame, a mesh security grille over the window
gw = lambda a, b: box(a, b, "metal_panels", "4A4E55", 0.5)
gw((6.0, 0.0, -12.3), (6.4, 2.8, -11.6)); gw((6.0, 0.0, -5.4), (6.4, 2.8, -4.8)); gw((6.0, 2.4, -11.6), (6.4, 2.8, -5.4))
box((6.4, 2.4, -11.7), (6.75, 2.75, -5.3), "steel", "2E3035")    # the shutter's housing
for zz in (-11.62, -5.38):
    box((6.38, 0.0, zz - 0.04), (6.5, 2.4, zz + 0.04), "steel", "6A6E74")   # its rails
box((6.0, 0.0, -11.6), (6.4, 0.012, -5.4), "steel", "26282C")      # the threshold
for k in range(7):                                                    # rust streaks down from the housing
    zc = -11.2 + k * 0.9
    box((6.75, 1.6 - (k % 3) * 0.3, zc), (6.76, 2.4, zc + 0.08), "rust", "6B3A22", 0.5)
# graffiti on the facade: blocks of spray colour, tags
for (z0, z1, y0, y1, c) in ((-18, -15.4, 0.3, 1.6, "C23A8E"), (-15.6, -13.6, 0.6, 1.9, "2B8FA8"), (-3.6, -1.2, 0.2, 1.3, "D4C23A"),
                            (0.5, 3.2, 0.4, 1.8, "7A3ED0"), (3.6, 5.0, 0.9, 1.5, "E2E2E2")):
    box((6.9, y0, z0), (6.92, y1, z1), "paint_white", c)
# the big sign over the shop: ARMS in pink, a cyan bar under it, its brackets and the cables feeding it
box((6.95, 3.0, -11.6), (7.1, 4.8, -5.4), "steel", "141418")
neon_text("ARMS", 7.13, 3.3, -6.0, 1.15, PINK, 1, 0.045)
neon((7.12, 3.12, -11.3), (7.16, 3.18, -5.7), CYAN)
lamp((8.6, 3.2, -8.5), 7.0, 13, (1.0, 0.18, 0.66))
for zz in (-11.0, -6.0):
    box((6.9, 4.8, zz - 0.04), (7.25, 4.86, zz + 0.04), "steel", "2A2A2E")
# a vertical sign further down: OPEN 24/7
box((6.95, 2.9, -2.4), (7.6, 7.2, -1.6), "steel", "141418")
for i, ch in enumerate("OPEN"):
    neon_text(ch, 7.62, 6.3 - i * 0.95, -1.7, 0.7, CYAN, 1, 0.03)
lamp((8.6, 4.0, -2.0), 4.5, 10, (0.16, 0.9, 1.0))
# ---------------------------------------------------------------- across the alley: tall blocks, signs, fire escapes
box((17.2, A, -60), (24, 22.0, 52), "concrete_dark", "34343A", 0.6)
for y in (1.2, 4.4, 7.6, 10.8, 14.0, 17.2):
    for i, zc in enumerate((-40, -33, -26, -19, -12, -5, 2, 9, 16, 23, 30)):
        box((17.15, y, zc - 1.0), (17.2, y + 1.7, zc + 1.0), "steel", "1E2026")
        if (i * 3 + int(y)) % 4 != 1: neon((17.13, y + 0.1, zc - 0.9), (17.16, y + 1.6, zc + 0.9), ["2F2440", "1C3442", "40301E", "22302A", "3E1E30"][(i + int(y * 2)) % 5])
        else: box((17.13, y + 0.1, zc - 0.9), (17.16, y + 1.6, zc + 0.9), "glass")
# its shops at street level: a noodle bar (amber), a pawn shop (green), a clinic (red cross), each with its sign
neon_text("NOODLE", 17.1, 2.95, -21.0, 0.6, AMBER, -1, 0.03)
lamp((15.2, 2.8, -19.0), 5.0, 11, (1.0, 0.65, 0.2))
neon_text("PAWN", 17.1, 2.95, 1.0, 0.65, GREEN, -1, 0.03)
lamp((15.2, 2.8, 3.0), 4.5, 11, (0.25, 1.0, 0.55))
neon((17.08, 3.1, 14.3), (17.12, 3.3, 15.7), RED); neon((17.08, 2.5, 14.9), (17.12, 3.9, 15.1), RED)
lamp((15.8, 3.2, 15.0), 2.2, 7, (1.0, 0.2, 0.2))
for (z0, z1, c) in ((-24, -16, "2A1E10"), (-2, 6, "102A18"), (11, 19, "2A1010")):   # their glowing shopfronts
    neon((17.12, 0.4, z0), (17.16, 2.4, z1), c)
# a huge vertical ad screen up the front of the block (violet and pink stripes)
box((17.0, 6.0, -10.0), (17.2, 16.0, -6.0), "steel", "101014")
for k in range(10):
    neon((16.96, 6.3 + k * 0.96, -9.7), (17.0, 6.9 + k * 0.96, -6.3), VIOLET if k % 3 else PINK)
lamp((14.0, 7.0, -8.0), 6.0, 16, (0.6, 0.3, 1.0))
# fire escapes: landings and ladders
for zc in (-28.0, 7.5):
    for y in (4.0, 7.2, 10.4, 13.6):
        box((16.0, y, zc - 1.6), (17.15, y + 0.06, zc + 1.6), "steel", "2A2C30")
        box((16.0, y + 0.06, zc - 1.6), (16.05, y + 1.0, zc + 1.6), "steel", "2A2C30")
        for k in range(5): box((16.0, y + 0.06, zc - 1.6 + k * 0.8), (16.05, y + 1.0, zc - 1.56 + k * 0.8), "steel", "2A2C30")
    for k in range(4):
        y = 4.0 + k * 3.2
        solid([(16.3, y, zc + 1.0), (16.6, y, zc + 1.0), (16.3, y + 3.2, zc + 0.2), (16.6, y + 3.2, zc + 0.2),
               (16.3, y, zc + 1.06), (16.6, y, zc + 1.06), (16.3, y + 3.2, zc + 0.26), (16.6, y + 3.2, zc + 0.26)], "steel", "2A2C30")
# AC units and vents stuck on both walls, drip stains under them
for (x, side, zc, y) in ((6.9, 1, -20.0, 5.0), (6.9, 1, 9.0, 8.5), (6.9, 1, 22.0, 4.5), (17.2, -1, -14.0, 6.0), (17.2, -1, 19.0, 9.5), (17.2, -1, -36.0, 3.6)):
    x0, x1 = (x, x + 0.6) if side > 0 else (x - 0.6, x)
    box((x0, y, zc - 0.45), (x1, y + 0.6, zc + 0.45), "metal_panels", "6C6F72", 0.5)
    box((x0, y - 1.6, zc - 0.06), (x0 + 0.01 if side > 0 else x1, y, zc + 0.06), "rust", "4A2E20", 0.5)
# pipes up the walls, and cables strung across the alley
for (x, zc) in ((6.95, -13.2), (6.95, -3.9), (17.12, -30.0), (17.12, 12.0)):
    cyl(x + (0.08 if x < 10 else -0.08), zc, 0.07, A, 14.0, "steel", "4E5156", 8)
for k, zc in enumerate((-30, -22, -16, -9, -3, 4, 10, 18, 25)):
    y = 6.5 + (k % 3) * 1.4
    solid([(6.9, y, zc), (6.9, y + 0.03, zc), (6.9, y, zc + 0.03), (6.9, y + 0.03, zc + 0.03),
           (17.2, y - 0.4 + (k % 2) * 0.8, zc + 1.0), (17.2, y - 0.37 + (k % 2) * 0.8, zc + 1.0),
           (17.2, y - 0.4 + (k % 2) * 0.8, zc + 1.03), (17.2, y - 0.37 + (k % 2) * 0.8, zc + 1.03)], "steel", "111113")
for k, zc in enumerate((-26, -12, 1, 15)):   # strings of little lights on some of them
    for i in range(10):
        t = i / 9.0
        x = 6.9 + t * 10.3; y = 7.5 - 0.6 * math.sin(t * math.pi)
        neon((x - 0.04, y - 0.04, zc - 0.04 + t * 1.0), (x + 0.04, y + 0.04, zc + 0.04 + t * 1.0), [PINK, CYAN, AMBER, GREEN][(i + k) % 4])
# dumpsters, bins, bags of rubbish, crates, a burnt-out car
def dumpster(x, zc, color):
    box((x - 0.8, A + 0.15, zc - 1.0), (x + 0.8, A + 1.25, zc + 1.0), "metal_panels", color, 0.5)
    box((x - 0.85, A + 1.25, zc - 1.05), (x + 0.85, A + 1.32, zc + 1.05), "steel", "222428")
    for dz in (-0.8, 0.8):
        for dx in (-0.6, 0.6): cyl(x + dx, zc + dz, 0.07, A, A + 0.15, "steel", "151518", 6)
dumpster(8.6, -17.0, "2F4A35"); dumpster(15.0, -30.0, "4A3A2A"); dumpster(8.5, 9.5, "35384A")
for (x, zc, r) in ((7.6, -15.3, 0.35), (7.9, -14.6, 0.3), (7.4, -14.9, 0.28), (9.9, 8.0, 0.34), (10.2, 11.2, 0.3), (15.8, -27.8, 0.32), (16.1, -28.5, 0.27)):
    ball((x, A + r * 0.7, zc), r, "plywood", "1A1A1C", 7, 0.7)
for (x, zc) in ((7.3, 4.0), (7.3, 4.9), (7.5, 4.45)):
    box((x - 0.35, A + (0.6 if (x, zc) == (7.5, 4.45) else 0), zc - 0.35), (x + 0.35, A + (1.2 if (x, zc) == (7.5, 4.45) else 0.6), zc + 0.35), "plywood", "5A4630", 0.6)
cyl(15.9, 20.0, 0.32, A, A + 0.9, "metal_panels", "3A3E44", 10)
box((12.0, A, -40.5), (14.6, A + 0.7, -36.0), "rust", "3A2A20", 0.6)           # the burnt-out car: its shell
box((12.2, A + 0.7, -39.8), (14.4, A + 1.3, -37.6), "rust", "2E2218", 0.6)
for (x, zc) in ((12.3, -40.0), (14.3, -40.0), (12.3, -36.5), (14.3, -36.5)): cyl(x, zc, 0.33, A, A + 0.36, "steel", "121214", 8)
# a vending machine by our door, glowing
box((6.9, A, 0.4), (7.75, A + 1.95, 1.4), "metal_panels", "1A2A3A", 0.5)
neon((7.76, A + 0.6, 0.5), (7.78, A + 1.85, 1.3), "1FB8E0")
lamp((8.4, 1.2, 0.9), 1.6, 4, (0.12, 0.72, 0.88))
# steam rising from a grate (pale see-through puffs)
box((12.0, A, -6.6), (13.0, A + 0.01, -5.8), "steel", "1C1C20")
for k in range(4):
    ball((12.5 + 0.05 * k, A + 0.4 + k * 0.55, -6.2 + 0.08 * k), 0.3 + 0.12 * k, "glass", None, 7, 0.8)
# streetlights: sodium orange, one dead
for (zc, on) in ((-26.0, True), (-6.0, False), (14.0, True)):
    cyl(16.8, zc, 0.08, A, 6.2, "steel", "26282C", 8)
    box((15.3, 6.05, zc - 0.05), (16.8, 6.15, zc + 0.05), "steel", "26282C")
    box((15.1, 5.95, zc - 0.16), (15.6, 6.08, zc + 0.16), "steel", "26282C")
    if on:
        neon((15.15, 5.93, zc - 0.12), (15.55, 5.95, zc + 0.12), "FFB25A")
        lamp((15.35, 5.7, zc), 7.0, 16, (1.0, 0.62, 0.28), 130, -90)
# the alley ends: walls of more building at each end, so it feels closed in
box((6.4, A, -60), (17.2, 22.0, -58), "concrete_dark", "2A2A30", 0.6)
box((6.4, A, 50), (17.2, 22.0, 52), "concrete_dark", "2A2A30", 0.6)

# ---------------------------------------------------------------- inside: stained concrete, steel, pipes, neon
IN = ("concrete", "6A6C74", 0.6)
def gwall(a, b, inward):
    box(a, b, "cinderblock", "3E3F44", 0.5, True, look=lambda n: IN if sum(n[i] * inward[i] for i in range(3)) > 0.9 else ("concrete_dark", "3A3A40", 0.6))
gwall((-6.4, 0.0, -12.3), (-6.0, 2.8, -4.8), (1, 0, 0))     # back
gwall((-6.0, 0.0, -5.1), (6.0, 2.8, -4.8), (0, 0, -1))       # the party wall
gwall((-6.0, 0.0, -12.3), (6.0, 2.8, -11.95), (0, 0, 1))     # the other party wall
box((-6.0, -0.2, -11.95), (6.0, 0.0, -5.1), "concrete_dark", "45464C", 0.5)   # the floor: stained concrete
for (x0, x1, z0, z1, c) in ((-4.0, -2.2, -9.2, -7.6, "1E1E20"), (1.0, 2.6, -11.2, -10.1, "24221E"), (-1.5, 0.2, -6.2, -5.4, "201E1C")):
    box((x0, 0.0, z0), (x1, 0.003, z1), "concrete_dark", c, 0.5)              # oil stains
box((-6.0, 2.75, -11.95), (6.0, 2.8, -5.1), "metal_plate", "3A3B40", 0.6)    # the ceiling: bare steel deck
for zz in (-11.5, -9.7, -7.3, -5.5):                                          # its beams
    box((-6.0, 2.55, zz - 0.08), (6.0, 2.75, zz + 0.08), "steel", "34363B")
for (zc, r, c) in ((-10.6, 0.08, "6A4A2A"), (-10.35, 0.05, "3E6A7A"), (-6.0, 0.1, "5A5D62")):   # pipes along the ceiling
    solid([(-6.0, 2.48 + dy, zc + dz) for dy in (-r, r) for dz in (-r, r)] + [(6.0, 2.48 + dy, zc + dz) for dy in (-r, r) for dz in (-r, r)], "steel", c)
box((-6.0, 2.36, -8.75), (6.0, 2.4, -8.25), "steel", "2C2E32")                # a cable tray down the middle
for k in range(6):                                                            # cables sagging out of it
    x = -5.0 + k * 1.9
    box((x, 2.08 + (k % 2) * 0.12, -8.55), (x + 0.03, 2.36, -8.52), "steel", "111113")
# caged work lights, cold blue-white; one pink neon tube on the back wall; a cyan screen on the side
for x in (-3.4, 0.0, 3.4):
    box((x - 0.6, 2.3, -8.62), (x + 0.6, 2.36, -8.38), "steel", "1A1B1E")
    neon((x - 0.56, 2.28, -8.56), (x + 0.56, 2.3, -8.44), "BFE6FF")
    ent("light", (x, 2.2, -8.5), 0.0, label="neon", light={"color": [0.72, 0.86, 1.0], "power": 8.5, "range": 10, "cone": 0, "pitch": -90})
tube((-5.97, 1.9, -10.6), (-5.97, 1.9, -7.4), 0.03, PINK)
tube((-5.97, 1.9, -7.4), (-5.97, 1.2, -7.4), 0.03, PINK)
ent("light", (-5.4, 1.8, -9.0), 0.0, label="neon", light={"color": [1.0, 0.18, 0.66], "power": 4.0, "range": 7, "cone": 0, "pitch": -90})
box((-1.5, 1.2, -11.94), (0.9, 2.2, -11.9), "steel", "0E0E10")                 # the screen on the side wall
neon((-1.42, 1.28, -11.9), (0.82, 2.12, -11.88), "0E6A7A")
neon((-1.2, 1.9, -11.88), (0.4, 1.96, -11.87), CYAN); neon((-1.2, 1.6, -11.88), (-0.1, 1.66, -11.87), CYAN)
ent("light", (-0.3, 1.7, -11.0), 0.0, label="neon", light={"color": [0.16, 0.85, 1.0], "power": 3.0, "range": 6, "cone": 0, "pitch": -90})
for (z0, z1, y0, y1, c) in ((-11.9, -10.8, 0.3, 1.0, "B0287A"), (-7.0, -5.6, 0.2, 0.9, "2A7A8A")):   # tags on the inside too
    box((-5.99, y0, z0), (-5.97, y1, z1), "paint_white", c)
for k in range(5):                                                             # damp: dark streaks down the walls
    zc = -11.4 + k * 1.4
    box((-5.99, 0.0, zc), (-5.985, 1.2 + (k % 2) * 0.6, zc + 0.25), "concrete_dark", "2A2B2E", 0.5)

def free_box(a, b, mat, color=None, scale=1.0): return box(a, b, mat, color, scale, locked=False)
# yours to move: a server rack with blinking lights, steel shelving with crates of parts, old monitors, a drum
free_box((-0.95, 0.0, -5.7), (-0.25, 2.0, -5.12), "metal_panels", "17181B", 0.5)
for k in range(8):
    free_box((-0.93, 0.3 + k * 0.2, -5.72), (-0.88, 0.33 + k * 0.2, -5.7), "neon", [GREEN, CYAN, AMBER, GREEN][k % 4])
for k in range(4):
    y = 0.15 + k * 0.6
    free_box((-4.6, y, -5.6), (-1.4, y + 0.04, -5.12), "steel", "3A3D42")
for x in (-4.6, -1.44):
    for zz in (-5.6, -5.16): free_box((x, 0.0, zz), (x + 0.04, 2.0, zz + 0.04), "steel", "2A2C30")
for (x0, x1, k, c) in ((-4.4, -3.6, 0, "3A3F2A"), (-3.4, -2.4, 0, "2A2A2E"), (-4.3, -3.2, 1, "4A2A2A"), (-2.9, -1.7, 1, "2A3A4A"), (-4.4, -3.7, 2, "1E1E22"), (-3.4, -2.0, 2, "3A3F2A")):
    free_box((x0, 0.19 + k * 0.6, -5.55), (x1, 0.55 + k * 0.6, -5.18), "metal_panels", c, 0.5)
free_box((-2.2, 1.99, -5.5), (-1.7, 2.35, -5.2), "plywood", "2B2B2E")           # an old monitor on top, its screen
free_box((-2.15, 2.04, -5.52), (-1.75, 2.3, -5.5), "neon", "2A6A40")
b = cyl(-5.45, -5.65, 0.3, 0.0, 0.9, "rust", "4A3020", 12, locked=False)       # a drum
# the shop's things, as a new career has them (the player rearranges them in build mode)
ent("player_start", (4.4, 0.0, -8.5), 180.0)
ent("station_bench", (-5.2, 0.0, -11.2), 90.0)
ent("shop_computer", (-5.2, 0.0, -6.6), 0.0)
ent("shop_counter", (5.2, 0.0, -6.3), 180.0)
ent("shop_door", (5.7, 0.0, -9.0), 180.0)

m = {
    "format": "gunsmith3d-map", "version": 1, "name": "Back-alley shop",
    "look": {"ambient": [0.32, 0.28, 0.44], "fogEnd": 120.0, "fogStart": 14.0, "skyHorizon": [0.32, 0.14, 0.3], "skyTop": [0.05, 0.05, 0.12],
             "sun": [0.55, 0.6, 0.9], "sunPitch": 40.0, "sunYaw": 210.0, "daylight": 0.25},
    "brushes": brushes, "entities": ents,
    "career": {"build": [-6.0, -11.95, 6.0, -5.1], "store": [2.0, -11.95, 6.0, -5.1], "roof": 2.79},
}
out = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'assets', 'defaults', 'maps', 'neon_garage.gsmap')
os.makedirs(os.path.dirname(out), exist_ok=True)
json.dump(m, open(out, 'w'), separators=(',', ':'))
print(f"wrote {out}: {len(brushes)} blocks, {len(ents)} things")
