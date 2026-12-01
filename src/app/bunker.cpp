// Gunsmith3D - The test-firing bunker (0.9.7, the owner's: "those concrete bunkers where the gun is put into a vise on
// a table and it shoots down a hole"): the room the bench's Test mode stands in. Built from the Level editor's blocks
// (the same textured materials as the firing range) round the gun, so it's sized to whatever is clamped in the vise.
#include "app/bunker.hpp"
#include "app/app.hpp"
#include "app/gfx.hpp"
#include "app/mapgfx.hpp"
#include "app/render.hpp"
#include "map.hpp"
#include "solver.hpp"
#include "raymath.h"
#include "rlgl.h"
#include <algorithm>
#include <cmath>
#include <vector>

using gmap::V3;

namespace {
struct Built {
    std::vector<gmap::Brush> room;   // local metres: x along the bore (+ toward the muzzle), y up from the table top, z toward you
    Vector3 origin{0, 0, 0};         // world position of the local origin
    std::vector<Lamp> lamps;         // in world units
    long long key = -1;
    Vector3 lo{0, 0, 0}, hi{0, 0, 0};   // the room's inside, world units
    double drawnAt = -1;             // when it was last drawn (the camera is kept inside it while it's showing)
};
Built gB;

// where the vise grips: the biggest fixed part (the frame or receiver), its middle along the gun and its lowest edge there
struct Grip { double x = 0, bottom = 0, zFar = -10, zNear = 10, len = 200; bool ok = false; };
Grip gripOf(const Design& D) {
    // the jaws take the lowest fixed part (a fore-end, a pistol's dust cover, the frame) somewhere nothing else hangs
    // below it: no magazine (it has to drop out), no trigger or lever; nearest the middle of the fixed parts
    Grip g;
    double fx0 = 1e9, fx1 = -1e9, mx = 0, mw = 0;
    std::vector<std::vector<V2>> outl(D.bodies.size());
    for (size_t i = 0; i < D.bodies.size(); i++) {
        outl[i] = outlineOf(D.bodies[i]);
        if (!D.bodies[i].fixed || D.bodies[i].magazine) continue;
        for (auto& p : outl[i]) { fx0 = std::min(fx0, p.x); fx1 = std::max(fx1, p.x); }
        V2 c = centroidOf(D.bodies[i]);
        double w = std::fabs(sim::polyArea(outl[i]));
        mx += c.x * w; mw += w;
    }
    if (fx0 > fx1) return g;
    // (nearest the chamber: a rifle by its fore-end, a pistol by its dust cover; else the middle of the fixed parts)
    const double mid = D.breech.on ? D.breech.face.x : mw > 0 ? mx / mw : (fx0 + fx1) / 2;
    auto bottomAt = [&](const std::vector<V2>& o, double x) {   // a part's lowest edge at x (-1e9: none there)
        double y = -1e9;
        for (size_t k = 0; k < o.size(); k++) {
            const V2 &p = o[k], &q = o[(k + 1) % o.size()];
            if ((p.x - x) * (q.x - x) > 0 || std::fabs(q.x - p.x) < 1e-9) continue;
            double t = (x - p.x) / (q.x - p.x);
            y = std::max(y, p.y + (q.y - p.y) * t);
        }
        return y;
    };
    double bestD = 1e18, anyD = 1e18;
    Grip any;   // (0.9.10) nowhere clear: the vise still takes the frame, nearest the chamber (it was left out, the gun floating)
    for (double x = fx0 + 10; x <= fx1 - 10; x += 3) {
        double by = -1e9; int part = -1;
        for (size_t i = 0; i < D.bodies.size(); i++) {
            if (!D.bodies[i].fixed || D.bodies[i].magazine) continue;
            double y = bottomAt(outl[i], x);
            if (y > by) { by = y; part = (int)i; }
        }
        if (part < 0) continue;
        if (std::fabs(x - mid) < anyD) {
            anyD = std::fabs(x - mid); any.x = x; any.bottom = by; any.ok = true;
            any.zFar = D.bodies[part].z - D.bodies[part].thick / 2; any.zNear = D.bodies[part].z + D.bodies[part].thick / 2;
        }
        bool clear = true;
        for (size_t i = 0; i < D.bodies.size() && clear; i++) {
            const BodyDef& q = D.bodies[i];
            if (q.fixed && !q.magazine) continue;
            double qx0 = 1e9, qx1 = -1e9, qy1 = -1e9;
            for (auto& p : outl[i]) { qx0 = std::min(qx0, p.x); qx1 = std::max(qx1, p.x); qy1 = std::max(qy1, p.y); }
            if (x > qx0 - 12 && x < qx1 + 12 && (q.magazine || qy1 > by - 2)) clear = false;   // (hangs below the jaws)
        }
        for (auto& j : D.joints)   // (where a magazine drops out)
            if (j.type == "magwell" && j.path.size() >= 2 && std::fabs(x - j.path.back().x) < 40) clear = false;
        if (!clear) continue;
        double d = std::fabs(x - mid);
        if (d < bestD) {
            bestD = d; g.x = x; g.bottom = by;
            g.zFar = D.bodies[part].z - D.bodies[part].thick / 2; g.zNear = D.bodies[part].z + D.bodies[part].thick / 2;
            g.ok = true;
        }
    }
    if (!g.ok) g = any;
    g.len = fx1 - fx0;
    return g;
}
}  // namespace

static void build(const Design& D, float py) {
    double x0 = 1e9, x1 = -1e9, ytop = 1e9;
    for (auto& b : D.bodies) for (auto& p : outlineOf(b)) { x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); ytop = std::min(ytop, p.y); }
    if (x0 > x1) { x0 = 0; x1 = 200; ytop = 0; }
    const BreechDef& br = D.breech;
    double muzzle = br.on ? std::max(br.muzzle.x, br.face.x) : x1, boreY = br.on ? br.face.y : (ytop + 20);
    const double ground = -py / U;   // the table top, in design mm (y down)
    const double cx = (x0 + x1) / 2;
    auto LX = [&](double x) { return (x - cx) / 1000; };   // design mm -> local metres
    auto LY = [&](double y) { return (ground - y) / 1000; };
    Grip g = gripOf(D);
    long long key = (long long)std::llround(x0) * 1000003LL + std::llround(x1) * 7919 + std::llround(muzzle) * 131 + std::llround(ground * 3) +
                    std::llround(g.x * 17) + std::llround(g.bottom * 29) + std::llround(boreY * 37) + std::llround(g.zNear * 41) + std::llround(g.zFar * 43);
    gB.origin = {(float)cx * U, py, 0};
    if (key == gB.key) return;
    gB.key = key;
    gB.room.clear();
    auto M = [](const char* n) { return gmap::materialIndex(n); };
    auto put = [&](gmap::Brush b, unsigned col, double sc) { for (auto& f : b.faces) { f.color = col; f.scale = sc; } gB.room.push_back(b); };
    auto box = [&](V3 a, V3 b, const char* mat, unsigned col = 0xFFFFFFFFu, double sc = 1) {
        put(gmap::makeBox({std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)}, {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)}, M(mat)), col, sc);
    };
    auto cylY = [&](V3 a, V3 b, int sides, const char* mat, unsigned col) { put(gmap::makeCylinder(a, b, sides, M(mat)), col, 1); };
    // a round bar along x or z: an upright prism turned on its side
    auto bar = [&](V3 c, double len, double r, int axis, int sides, const char* mat, unsigned col) {
        gmap::Brush b = gmap::makeCylinder({c.x - r, c.y - len / 2, c.z - r}, {c.x + r, c.y + len / 2, c.z + r}, sides, M(mat));
        if (axis == 0) gmap::rotateAxis(b, {0, 0, 1}, -1.5707963, c);
        else gmap::rotateAxis(b, {1, 0, 0}, 1.5707963, c);
        put(b, col, 1);
    };
    const unsigned C_CONC = 0xC9C4BAFFu, C_BAND = 0x5E6670FFu, C_STEEL = 0x8C9299FFu, C_DARK = 0x2A2C30FFu, C_BLUE = 0x3F5B78FFu,
                   C_OLIVE = 0x4E5638FFu, C_YELLOW = 0xE2B12AFFu, C_BLACK = 0x1B1C1EFFu, C_RED = 0xB8342CFFu, C_WHITE = 0xF0EEE8FFu, C_PLY = 0xC9A878FFu;

    // ---- the room: a closed concrete box (0.9.10: the front wall too; the camera is kept inside it, bunkerClampCamera).
    // The low painted band is the wall's own lower course, not a skin laid on it (that flickered against the wall).
    const double floorY = -0.92, ceilY = floorY + 2.75, bandY = floorY + 1.05;
    const double xW = std::max(LX(muzzle) + 0.45, LX(x1) + 0.25);        // the firing wall, a little past the muzzle
    const double xL = std::min(LX(x0) - 2.3, -1.8);                      // the wall with the door
    const double zB = -1.7, zF = 2.6;                                    // back wall and front wall
    const double T = 0.4;                                                // walls' thickness
    box({xL - T, floorY - 0.15, zB - T}, {xW + 1.8, floorY, zF + T}, "concrete_dark", 0xB8B4AEFFu, 0.8);          // floor slab
    box({xL - T, ceilY, zB - T}, {xW + 1.8, ceilY + 0.3, zF + T}, "concrete", 0xB2AEA6FFu, 0.8);                   // ceiling
    auto wall = [&](V3 lo, V3 hi) {   // a wall: its lower course painted, the rest bare concrete
        if (lo.y < bandY) box(lo, {hi.x, std::min(hi.y, bandY), hi.z}, "formwork", C_BAND, 0.7);   // (a piece wholly above the band has none)
        if (hi.y > bandY) box({lo.x, std::max(lo.y, bandY), lo.z}, hi, "formwork", C_CONC, 0.7);
    };
    wall({xL - T, floorY, zB - T}, {xW, ceilY, zB});        // back
    wall({xL - T, floorY, zF}, {xW, ceilY, zF + T});        // front (behind you)
    wall({xL - T, floorY, zB}, {xL, ceilY, zF});            // the door's wall
    // the firing wall: thick, with a square hole just round the tube (the port's plate covers the rest)
    const double by = LY(boreY), rIn = 0.1, pipeW = 0.014, rOut = rIn + pipeW, hole = rOut + 0.004, WT = 0.6;
    wall({xW, floorY, zB - T}, {xW + WT, by - hole, zF + T});
    wall({xW, by + hole, zB - T}, {xW + WT, ceilY, zF + T});
    wall({xW, by - hole, zB - T}, {xW + WT, by + hole, -hole});
    wall({xW, by - hole, hole}, {xW + WT, by + hole, zF + T});
    box({xW + 1.45, floorY, zB - T}, {xW + 1.8, ceilY, zF + T}, "concrete", 0x6E6A64FFu, 1);   // earth behind it, past the bullet trap (the tube runs through the dark to it)
    gB.lo = {gB.origin.x + (float)xL * 100, gB.origin.y + (float)floorY * 100, (float)zB * 100};
    gB.hi = {gB.origin.x + (float)xW * 100, gB.origin.y + (float)ceilY * 100, (float)zF * 100};
    // ---- the port: a heavy square steel plate on the wall with a round mouth, bolted; the tube's lining through the wall
    // into a bullet trap; inside, baffle rings step down the tube, darker the further in
    {
        const int N = 24; const double PI2 = 2 * 3.14159265358979;
        const double P = 0.21, pt = 0.03;   // the plate's half size and thickness
        auto sq = [&](double a) {   // where a ray from the middle at angle a meets the square's edge
            double c = std::cos(a), s2 = std::sin(a), k = P / std::max(std::fabs(c), std::fabs(s2));
            return std::pair<double, double>{k * s2, k * c};   // (y, z)
        };
        for (int k = 0; k < N; k++) {
            double a0 = PI2 * k / N, a1 = PI2 * (k + 1) / N;
            // the plate, a wedge at a time: the mouth's arc to the square's edge (and its corner when it's between)
            std::vector<V3> pts;
            for (double x : {xW - pt, xW}) {
                pts.push_back({x, by + rIn * std::sin(a0), rIn * std::cos(a0)});
                pts.push_back({x, by + rIn * std::sin(a1), rIn * std::cos(a1)});
                auto e0 = sq(a0), e1 = sq(a1);
                pts.push_back({x, by + e0.first, e0.second});
                pts.push_back({x, by + e1.first, e1.second});
                for (int c = 0; c < 4; c++) {   // a corner inside this wedge
                    double ac = PI2 / 8 + c * PI2 / 4;
                    if (ac > a0 && ac < a1) pts.push_back({x, by + P * (c == 0 || c == 1 ? 1 : -1), P * (c == 0 || c == 3 ? 1 : -1)});
                }
            }
            gmap::Brush wedge;
            if (gmap::brushFromPoints(pts, M("metal_plate"), wedge)) put(wedge, 0x4C5157FFu, 0.4);
            // the lining: a ring of staves from the plate's face to the trap, four lengths, each darker than the last
            double am = (a0 + a1) / 2, rr = rIn + pipeW / 2, w = PI2 * rr / N * 1.12;
            const unsigned shades[4] = {0x5E646BFFu, 0x41464CFFu, 0x2B2F33FFu, 0x1A1C1FFFu};
            for (int seg = 0; seg < 4; seg++) {
                double sx0 = xW - pt + seg * 0.35, sx1 = sx0 + 0.35;
                V3 c{(sx0 + sx1) / 2, by + rr * std::sin(am), rr * std::cos(am)};
                gmap::Brush stave = gmap::makeBox({sx0, c.y - pipeW / 2, c.z - w / 2}, {sx1, c.y + pipeW / 2, c.z + w / 2}, M("steel"));
                gmap::rotateAxis(stave, {1, 0, 0}, -am + 1.5707963, c);
                put(stave, shades[seg], 1);
            }
        }
        for (int seg = 1; seg < 4; seg++) {   // baffle rings where the lengths meet: lips standing in from the lining
            const int NB = 16;
            for (int k = 0; k < NB; k++) {
                double am = PI2 * (k + 0.5) / NB, r0 = rIn - 0.018, rr = (r0 + rIn) / 2, w = PI2 * rIn / NB * 1.1;
                V3 c{xW - pt + seg * 0.35, by + rr * std::sin(am), rr * std::cos(am)};
                gmap::Brush lip = gmap::makeBox({c.x - 0.012, c.y - (rIn - r0) / 2, c.z - w / 2}, {c.x + 0.012, c.y + (rIn - r0) / 2, c.z + w / 2}, M("steel"));
                gmap::rotateAxis(lip, {1, 0, 0}, -am + 1.5707963, c);
                put(lip, seg == 1 ? 0x50555BFFu : seg == 2 ? 0x34383DFFu : 0x202326FFu, 1);
            }
        }
        box({xW - pt + 1.38, by - rOut, -rOut}, {xW - pt + 1.42, by + rOut, rOut}, "steel", 0x0E0F10FFu);   // the trap's angled plate, in the dark
        for (int k = 0; k < 8; k++) {   // plate bolts, in from its corners and edges
            double a = PI2 * k / 8 + PI2 / 16, rb = 0.17;
            bar({xW - pt - 0.008, by + rb * std::sin(a), rb * std::cos(a)}, 0.016, 0.011, 0, 6, "steel", 0x9AA0A6FFu);
        }
        // hazard stripes framing the plate: four strips that don't overlap, painted in alternating blocks, standing 1.5 cm
        // off the wall (a skin laid on it flickered)
        const double R0 = P + 0.04, R1 = P + 0.1, d = 0.015;
        auto stripe = [&](double y0, double y1, double z0, double z1, bool alongZ) {
            double L = alongZ ? z1 - z0 : y1 - y0;
            int n = std::max(1, (int)std::round(L / 0.06));
            for (int k = 0; k < n; k++) {
                double t0 = (alongZ ? z0 : y0) + L * k / n, t1 = (alongZ ? z0 : y0) + L * (k + 1) / n;
                unsigned col = k % 2 ? C_BLACK : C_YELLOW;
                if (alongZ) box({xW - d, y0, t0}, {xW, y1, t1}, "paint_white", col);
                else box({xW - d, t0, z0}, {xW, t1, z1}, "paint_white", col);
            }
        };
        stripe(by + R0, by + R1, -R1, R1, true);     // top, full width
        stripe(by - R1, by - R0, -R1, R1, true);     // bottom
        stripe(by - R0, by + R0, -R1, -R0, false);   // the sides, between them
        stripe(by - R0, by + R0, R0, R1, false);
        // sandbags along the foot of the firing wall
        for (int row = 0; row < 2; row++)
            for (int k = 0; k < 7; k++) {
                double z0 = zB + 0.15 + k * 0.5 + (row ? 0.25 : 0);
                if (z0 > 2.4) break;
                put(gmap::makeSphere({xW - 0.32, floorY + row * 0.13, z0}, {xW - 0.02, floorY + 0.16 + row * 0.13, z0 + 0.48}, 8, M("sand")), 0xA88E64FFu, 1);
            }
    }
    // ---- the table: a heavy steel bench bolted to the floor, its top just under the gun
    const double t0 = std::min(LX(x0) - 0.45, -0.6), t1 = xW - 0.02, tz0 = -0.55, tz1 = 0.42;
    box({t0, -0.03, tz0}, {t1, 0, tz1}, "metal_plate", 0x8A9096FFu, 0.5);                       // the top plate
    box({t0, -0.09, tz1 - 0.05}, {t1, -0.03, tz1}, "steel", 0x5B6168FFu);                       // angle-iron frame round it
    box({t0, -0.09, tz0}, {t1, -0.03, tz0 + 0.05}, "steel", 0x5B6168FFu);
    for (double lx : {t0 + 0.03, t1 - 0.06})
        for (double lz : {tz0 + 0.02, tz1 - 0.07}) {
            box({lx, floorY, lz}, {lx + 0.05, -0.09, lz + 0.05}, "steel", 0x5B6168FFu);
            box({lx - 0.03, floorY, lz - 0.03}, {lx + 0.08, floorY + 0.012, lz + 0.08}, "steel", 0x6E747BFFu);   // foot plates
        }
    box({t0 + 0.03, -0.66, tz0 + 0.05}, {t1 - 0.04, -0.64, tz1 - 0.05}, "plywood", C_PLY);       // a shelf underneath
    for (double ax : {t0 + 0.2, t0 + 0.55}) {                                                    // ammunition cans on it
        box({ax, -0.64, tz0 + 0.1}, {ax + 0.28, -0.46, tz0 + 0.24}, "metal_plate", C_OLIVE, 0.4);
        box({ax + 0.04, -0.46, tz0 + 0.15}, {ax + 0.24, -0.44, tz0 + 0.19}, "steel", 0x3A3F2AFFu);
    }
    box({t0 - 0.1, floorY, -0.8}, {t1, floorY + 0.012, 0.9}, "carpet", 0x2A2B2DFFu);           // a rubber mat underfoot
    // ---- the vise: a machine rest bolted to the table, its jaws on the lowest edge of the frame
    if (g.ok) {
        // an open-throated vise: a base, a post either side of the gun, jaws reaching in to its sides at the frame's
        // lowest edge; nothing between the posts, so a magazine can drop and cases fall through to the table
        const double vx = LX(g.x), jawTop = LY(g.bottom) + 0.012, zNear = g.zNear / 1000, zFar = g.zFar / 1000;
        const double w = std::clamp(g.len / 1000 * 0.045, 0.014, 0.034), post = 0.026, gap = 0.012;   // (w: half the jaws' width)
        const double jawLo = std::max(0.03, jawTop - 0.03);
        box({vx - w - 0.03, 0, zFar - gap - post - 0.05}, {vx + w + 0.03, 0.016, zNear + gap + post + 0.05}, "paint_white", C_BLUE);   // base
        for (double bx : {vx - w, vx + w}) for (double bz : {zFar - gap - post - 0.03, zNear + gap + post + 0.03})                    // hold-down bolts
            cylY({bx - 0.008, 0.016, bz - 0.008}, {bx + 0.008, 0.027, bz + 0.008}, 6, "steel", 0x9AA0A6FFu);
        box({vx - w, 0.016, zFar - gap - post}, {vx + w, jawTop, zFar - gap}, "paint_white", C_BLUE);          // far post and its jaw
        box({vx - w, jawLo, zFar - gap}, {vx + w, jawTop, zFar - 0.003}, "paint_white", C_BLUE);
        box({vx - w, 0.016, zNear + gap}, {vx + w, jawTop, zNear + gap + post}, "paint_white", C_BLUE);        // near post (it slides on the screw)
        box({vx - w, jawLo, zNear + 0.003}, {vx + w, jawTop, zNear + gap}, "paint_white", C_BLUE);
        box({vx - w + 0.002, jawTop - 0.022, zFar - 0.003}, {vx + w - 0.002, jawTop, zFar - 0.0005}, "carpet", C_BLACK);   // rubber pads
        box({vx - w + 0.002, jawTop - 0.022, zNear + 0.0005}, {vx + w - 0.002, jawTop, zNear + 0.003}, "carpet", C_BLACK);
        // the screw and its tommy bar, toward you, low on the near post
        const double sy = std::min(0.05, jawLo * 0.6);
        bar({vx, sy, zNear + gap + post + 0.05}, 0.1, 0.009, 2, 10, "steel", 0xB4B9BFFu);
        bar({vx, sy, zNear + gap + post + 0.1}, 0.14, 0.005, 0, 8, "steel", 0xB4B9BFFu);
    }
    // ---- dressing: a blast door, a red warning light over it, conduit, a shelf, an extinguisher, the ceiling lights
    {
        const double dz = 0.9;
        box({xL, floorY, dz - 0.05}, {xL + 0.05, floorY + 2.15, dz + 1.05}, "steel", 0x4A4F55FFu);           // frame
        box({xL + 0.01, floorY + 0.03, dz}, {xL + 0.06, floorY + 2.1, dz + 1.0}, "door_metal", 0x8F959CFFu); // the door
        bar({xL + 0.09, floorY + 1.0, dz + 0.85}, 0.06, 0.02, 0, 10, "steel", 0xC0C4C8FFu);                  // its wheel hub
        bar({xL + 0.12, floorY + 1.0, dz + 0.85}, 0.36, 0.01, 2, 8, "steel", 0xC0C4C8FFu);
        box({xL + 0.01, floorY + 2.3, dz + 0.42}, {xL + 0.09, floorY + 2.42, dz + 0.58}, "steel", C_DARK);   // the warning light
        put(gmap::makeSphere({xL + 0.04, floorY + 2.32, dz + 0.44}, {xL + 0.14, floorY + 2.44, dz + 0.56}, 10, M("glass")), 0xFF3A2AFFu, 1);
        for (double y : {ceilY - 0.12, ceilY - 0.2})                                                        // conduit along the back wall
            box({xL, y, zB + 0.02}, {xW, y + 0.04, zB + 0.06}, "steel", 0x77808AFFu);
        for (double x = xL + 0.6; x < xW; x += 1.2)
            box({x, ceilY - 0.24, zB}, {x + 0.03, ceilY - 0.08, zB + 0.07}, "steel", 0x55595EFFu);
        const double gx = LX(x0);   // (left of the gun, so it isn't behind it in the side view)
        box({gx - 1.95, floorY + 1.45, zB}, {gx - 0.85, floorY + 1.48, zB + 0.32}, "plywood", C_PLY);           // a shelf on the back wall
        for (double sx : {gx - 1.9, gx - 1.55, gx - 1.2})
            box({sx, floorY + 1.48, zB + 0.04}, {sx + 0.3, floorY + 1.66, zB + 0.18}, "metal_plate", C_OLIVE, 0.4);
        box({gx - 1.85, floorY + 1.3, zB}, {gx - 1.836, floorY + 1.45, zB + 0.22}, "steel", 0x8A9096FFu);     // its brackets
        box({gx - 0.964, floorY + 1.3, zB}, {gx - 0.95, floorY + 1.45, zB + 0.22}, "steel", 0x8A9096FFu);
        box({gx - 0.72, floorY + 1.1, zB}, {gx - 0.4, floorY + 1.55, zB + 0.015}, "paint_white", C_WHITE);    // a notice (1.5 cm off the wall), and its red heading
        box({gx - 0.72, floorY + 1.47, zB + 0.015}, {gx - 0.4, floorY + 1.55, zB + 0.025}, "paint_white", C_RED);
        for (int k = 0; k < 5; k++) box({gx - 0.69, floorY + 1.4 - k * 0.055, zB + 0.015}, {gx - 0.48 - (k % 2) * 0.05, floorY + 1.41 - k * 0.055, zB + 0.025}, "paint_white", 0x55585CFFu);
        cylY({xL + 0.15, floorY, 2.2}, {xL + 0.33, floorY + 0.55, 2.38}, 12, "paint_orange", C_RED);         // an extinguisher
        cylY({xL + 0.21, floorY + 0.55, 2.26}, {xL + 0.27, floorY + 0.62, 2.32}, 8, "steel", C_DARK);
        for (double lx : {-0.55, 0.55}) {                                                                    // the ceiling lights
            box({lx - 0.62, ceilY - 0.09, -0.4}, {lx + 0.62, ceilY - 0.02, -0.1}, "paint_white", 0xD4D6D8FFu);
            box({lx - 0.58, ceilY - 0.1, -0.37}, {lx + 0.58, ceilY - 0.09, -0.13}, "paint_white", 0xFFFFF4FFu);
        }
    }
    // the lamps, in world units (the shader's falloff is per unit: a metre is 100 here, so the power goes up 100^2)
    gB.lamps.clear();
    auto lamp = [&](V3 p, float r, float g2, float b, float power, float range, float cone, V3 dir) {
        Lamp L;
        L.pos[0] = gB.origin.x + (float)p.x * 100; L.pos[1] = gB.origin.y + (float)p.y * 100; L.pos[2] = (float)p.z * 100;
        L.col[0] = r; L.col[1] = g2; L.col[2] = b; L.power = power * 10000; L.range = range * 100;
        L.cosCone = cone; L.dir[0] = (float)dir.x; L.dir[1] = (float)dir.y; L.dir[2] = (float)dir.z;
        gB.lamps.push_back(L);
    };
    for (double lx : {-0.55, 0.55}) {
        lamp({lx, ceilY - 0.12, -0.25}, 1.0f, 0.97f, 0.9f, 2.6f, 7, std::cos(70 * DEG2RAD), {0.08, -1, 0.25});
        lamp({lx, ceilY - 0.16, -0.25}, 1.0f, 0.98f, 0.92f, 0.02f, 0.22f, -2, {0, -1, 0});   // (the panel itself, glowing)
    }
    lamp({xL + 0.25, floorY + 2.38, 1.4}, 1.0f, 0.18f, 0.1f, 0.5f, 2.5f, -2, {0, -1, 0});
    lamp({0, 0.8, 2.6}, 0.85f, 0.9f, 1.0f, 0.9f, 6, -2, {0, -1, 0});   // (soft light from where you stand, so the gun's side isn't dark)
}

void drawTestBunker(const Design& D, float py) {
    mapGfxInit();
    build(D, py);
    Lighting L;   // indoors: a soft light from above, a darker room
    L.dir[0] = -0.2f; L.dir[1] = 0.9f; L.dir[2] = 0.38f;
    L.col[0] = 0.62f; L.col[1] = 0.6f; L.col[2] = 0.57f;
    L.ambSky[0] = 0.62f; L.ambSky[1] = 0.63f; L.ambSky[2] = 0.66f;
    L.ambGround[0] = 0.4f; L.ambGround[1] = 0.39f; L.ambGround[2] = 0.38f;
    L.fog[0] = 500; L.fog[1] = 1500; L.fog[2] = 0.5f;
    setLighting(L);
    setLamps(gB.lamps);
    setFog(Color{40, 42, 46, 255});
    Matrix M = MatrixMultiply(MatrixScale(100, 100, 100), MatrixTranslate(gB.origin.x, gB.origin.y, gB.origin.z));
    mapDrawBrushes(gB.room, M);
    gB.drawnAt = GetTime();
}
// the low things in the room (the table, the vise, the floor) for the bench's shadow picture: not the walls or the
// ceiling, which would put the whole room in shade
void drawTestBunkerCasters() {
    if (gB.room.empty()) return;
    static std::vector<gmap::Brush> low; static int lowKey = -999;
    if (lowKey != gB.key || low.empty()) {
        low.clear();
        for (auto& b : gB.room) { gmap::V3 mn, mx; gmap::brushBounds(b, mn, mx); if (mx.y < 0.35) low.push_back(b); }
        lowKey = gB.key;
    }
    Matrix M = MatrixMultiply(MatrixScale(100, 100, 100), MatrixTranslate(gB.origin.x, gB.origin.y, gB.origin.z));
    mapDrawBrushes(low, M);
}
void testBunkerLightsOff() { setLighting(Lighting{}); setLamps({}); gB.drawnAt = -1; }
// (0.9.10, the owner's: "the camera zoom lets you see outside of it") the camera stays inside the room: pulled in along
// its line to the gun until it's a hand's width inside the walls
void bunkerClampCamera(Camera3D& cam) {
    if (gB.drawnAt < 0 || GetTime() - gB.drawnAt > 0.5 || gB.key < 0) return;
    const float m = 12;   // 12 cm inside the walls
    Vector3 lo{gB.lo.x + m, gB.lo.y + m, gB.lo.z + m}, hi{gB.hi.x - m, gB.hi.y - m, gB.hi.z - m};
    Vector3 t = cam.target, d = Vector3Subtract(cam.position, t);
    float len = Vector3Length(d);
    if (len < 1e-4f) return;
    if (t.x < lo.x || t.x > hi.x || t.y < lo.y || t.y > hi.y || t.z < lo.z || t.z > hi.z) return;   // (looking from outside at something outside)
    Vector3 u = Vector3Scale(d, 1 / len);
    float tmax = len;
    const float* uu = &u.x; const float* tt = &t.x; const float* l = &lo.x; const float* h = &hi.x;
    for (int k = 0; k < 3; k++) {
        if (uu[k] > 1e-6f) tmax = std::min(tmax, (h[k] - tt[k]) / uu[k]);
        else if (uu[k] < -1e-6f) tmax = std::min(tmax, (l[k] - tt[k]) / uu[k]);
    }
    tmax = std::max(tmax, 1.f);
    cam.position = Vector3Add(t, Vector3Scale(u, tmax));
}
