// Gunsmith3D - The test-firing bunker (0.9.7, the owner's: "those concrete bunkers where the gun is put into a vise on
// a table and it shoots down a hole"): the room the bench's Test mode stands in. Built from the Level editor's blocks
// (the same textured materials as the firing range) round the gun, so it's sized to whatever is clamped in the vise.
#include "app/bunker.hpp"
#include "app/app.hpp"
#include "app/gfx.hpp"
#include "app/mapgfx.hpp"
#include "app/render.hpp"
#include "testbunker.hpp"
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
    std::vector<gmap::Brush> room;   // local metres (core bunker.cpp)
    Vector3 origin{0, 0, 0};         // world position of the local origin
    std::vector<Lamp> lamps;         // in world units
    long long key = -1;
    Vector3 lo{0, 0, 0}, hi{0, 0, 0};   // the room's inside, world units
    double drawnAt = -1;             // when it was last drawn (the camera is kept inside it while it's showing)
};
Built gB;

}  // namespace

static void build(const Design& D, float py) {
    double ground = -py / U;
    bunker::Room R = bunker::build(D, ground, gB.key);
    gB.origin = {(float)R.cx * U, py, 0};
    if (R.key == gB.key) return;
    gB.key = R.key;
    gB.room = std::move(R.room);
    gB.lo = {gB.origin.x + (float)R.lo.x * 100, gB.origin.y + (float)R.lo.y * 100, (float)R.lo.z * 100};
    gB.hi = {gB.origin.x + (float)R.hi.x * 100, gB.origin.y + (float)R.hi.y * 100, (float)R.hi.z * 100};
    // the lamps, in world units (the shader's falloff is per unit: a metre is 100 here, so the power goes up 100^2)
    gB.lamps.clear();
    for (auto& l : R.lamps) {
        Lamp L;
        L.pos[0] = gB.origin.x + (float)l.pos.x * 100; L.pos[1] = gB.origin.y + (float)l.pos.y * 100; L.pos[2] = (float)l.pos.z * 100;
        L.col[0] = l.col[0]; L.col[1] = l.col[1]; L.col[2] = l.col[2]; L.power = l.power * 10000; L.range = l.range * 100;
        L.cosCone = l.cosCone; L.dir[0] = (float)l.dir.x; L.dir[1] = (float)l.dir.y; L.dir[2] = (float)l.dir.z;
        gB.lamps.push_back(L);
    }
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
