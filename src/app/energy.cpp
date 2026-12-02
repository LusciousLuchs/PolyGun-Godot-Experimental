// Gunsmith3D - energy weapons in use (see energy.hpp).
#include "app/energy.hpp"
#include "app/app.hpp"
#include "app/gfx.hpp"
#include "raymath.h"
#include "rlgl.h"
#include "energysound.hpp"
#include "heat.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <vector>

namespace energy {
namespace {
struct State { double charge = 0; double cool = 0, rest = 9, swapT = -1; bool beam = false, latched = false; int shots = 0; };
State E;
heat::State gHeat;
int gFizz = 0;
int capacityOf(const Design& d) { return d.energy.kind == "rail" ? heat::rail(d).shots : d.energy.shots; }
struct Shot { V2 p, v; double life = 0; };
std::vector<Shot> gBench;
float gBenchBeam = 0;   // > 0: the beam is on (drawn this long)

// sounds made once from esound (core: layered synthesis, see energysound.cpp)
struct Sfx { bool made = false; Sound bolt{}, scatter{}, plasma{}, rail{}, hum{}, humOff{}, empty{}, swapOut{}, swapIn{}; } S;
Sound makeSound(const char* which) {
    std::vector<float> f = esound::make(which);
    short* d = (short*)MemAlloc((unsigned)f.size() * sizeof(short));
    for (size_t i = 0; i < f.size(); i++) d[i] = (short)std::clamp(f[i] * 32000.0f, -32000.0f, 32000.0f);
    Wave w{(unsigned)f.size(), (unsigned)esound::RATE, 16, 1, d};
    if (const char* dir = std::getenv("GUNSMITH_ENERGYWAV")) ExportWave(w, TextFormat("%s/%s.wav", dir, which));   // (to listen to)
    Sound s = LoadSoundFromWave(w);
    UnloadWave(w);
    return s;
}
bool soundsReady() {
    if (!A.sound || !IsAudioDeviceReady()) return false;
    if (!S.made) {
        S.bolt = makeSound("bolt"); S.scatter = makeSound("scatter"); S.plasma = makeSound("plasma"); S.rail = makeSound("rail"); S.hum = makeSound("beam");
        S.humOff = makeSound("beamoff"); S.empty = makeSound("empty"); S.swapOut = makeSound("swapout"); S.swapIn = makeSound("swapin");
        S.made = true;
    }
    return true;
}
V2 boreDir(const Design& d) {
    V2 f = d.breech.face, m = d.breech.muzzle;
    double dx = m.x - f.x, dy = m.y - f.y, l = std::hypot(dx, dy);
    if (l < 1) return {1, 0};
    return {dx / l, dy / l};
}
}  // namespace

Color colorOf(const Design& d) { unsigned c = d.energy.color; return Color{(unsigned char)(c >> 24), (unsigned char)(c >> 16), (unsigned char)(c >> 8), 255}; }
void reset(const Design& d) { E = State{}; E.charge = capacityOf(d); gHeat = heat::State{}; gFizz = 0; }
double heatPct() { return gHeat.heat; }
bool venting() { return gHeat.venting; }
bool melted() { return gHeat.melted; }
int fizzles() { return gFizz; }
void setHeat(double h) { gHeat.heat = h; }
double charge() { return E.charge; }
bool beaming() { return E.beam; }
bool swapping() { return E.swapT >= 0; }
int shown(const Design& d) { return d.energy.on ? (int)std::ceil(std::max(0.0, E.charge) - 1e-6) : 0; }

bool swap(const Design& d) {
    if (!d.energy.on || d.energy.power != "battery") return false;
    if (E.swapT < 0) { E.swapT = 0; E.beam = false; if (soundsReady()) PlaySound(S.swapOut); }
    return true;
}
float batteryOut(const Design& d, float* along) {
    if (along) *along = (float)d.energy.socketDeg;
    if (E.swapT < 0) return 0;
    double u = E.swapT / std::max(0.1, d.energy.swapTime);   // out over the first third, held, back in over the last third
    double o = u < 0.33 ? u / 0.33 : u > 0.67 ? (1 - u) / 0.33 : 1;
    return (float)(o * o * (3 - 2 * o));
}

int tick(const Design& d, double dt, bool trigger, bool pressed) {
    const EnergyDef& en = d.energy;
    struct BeamEnd { bool& was; ~BeamEnd() { if (was && !E.beam && soundsReady()) { StopSound(S.hum); PlaySound(S.humOff); } was = E.beam; } };
    static bool wasBeam = false;
    BeamEnd beamEnd{wasBeam};
    E.beam = false;
    if (pressed) E.latched = true;
    if (!trigger && !pressed && !en.autoFire) {}
    E.cool -= dt;
    E.rest += dt;
    if (E.swapT >= 0) {
        E.swapT += dt;
        if (E.swapT >= en.swapTime) { E.swapT = -1; E.charge = capacityOf(d); }
        else if (E.swapT >= en.swapTime * 0.6 && E.swapT - dt < en.swapTime * 0.6 && soundsReady()) PlaySound(S.swapIn);   // (the fresh one going in)
        E.latched = false;
        return 0;
    }
    heat::Energy he = heat::energy(d);
    heat::cool(gHeat, he, dt);
    if (en.power == "internal" && E.rest > 0.6) E.charge = std::min<double>(capacityOf(d), E.charge + en.recharge * dt);
    if (en.kind == "beam") {
        if (trigger && E.charge > 0) {
            heat::Shot r = heat::shoot(gHeat, he, en, dt);
            if (r == heat::Shot::Fires) { E.beam = true; E.charge = std::max(0.0, E.charge - en.rate * dt); E.rest = 0; }
            else if (r == heat::Shot::Fizzles) { E.charge = std::max(0.0, E.charge - en.rate * dt); E.rest = 0; }   // (it flickers: drains, no beam)
            else if (pressed && soundsReady()) PlaySound(S.empty);
        }
        else if (pressed && E.charge <= 0 && soundsReady()) PlaySound(S.empty);
        E.latched = false;
        return 0;
    }
    bool want = en.autoFire ? trigger || E.latched : E.latched;
    int n = 0;
    if (E.cool < -0.5) E.cool = 0;   // (not firing: no shots saved up)
    while (want && E.cool <= 0 && n < 8) {
        if (E.charge < 1) { if (E.latched && soundsReady()) PlaySound(S.empty); break; }
        heat::Shot r = heat::shoot(gHeat, he, en);
        if (r == heat::Shot::Blocked) { if (E.latched && soundsReady()) PlaySound(S.empty); E.latched = false; break; }   // (cut out, or melted)
        E.charge -= 1; E.rest = 0;
        E.cool += 1.0 / std::max(0.2, en.rate);
        if (r == heat::Shot::Fizzles) {   // too hot: the shot fizzles in the emitter
            gFizz++;
            if (soundsReady()) { SetSoundPitch(S.empty, 0.6f); PlaySound(S.empty); SetSoundPitch(S.empty, 1.0f); }
        } else n++;
        E.latched = false;
        if (!en.autoFire) break;
        want = trigger;
    }
    if (!trigger) E.latched = E.latched && n == 0 && E.cool > 0;   // (a pull before it's ready fires when it is)
    return n;
}

void shotSound(const Design& d) {
    if (!soundsReady()) return;
    Sound& s = d.energy.kind == "plasma" ? S.plasma : d.energy.kind == "scatter" ? S.scatter : d.energy.kind == "rail" ? S.rail : S.bolt;
    SetSoundPitch(s, 0.95f + 0.1f * (std::rand() % 100) / 100.0f);   // (a little different each shot)
    PlaySound(s);
}
void beamSound(const Design& d, float dt) {
    (void)d; (void)dt;
    if (!soundsReady()) return;
    if (!IsSoundPlaying(S.hum)) PlaySound(S.hum);
}

// ---------------------------------------------------------------- the bench
void benchClear() { gBench.clear(); gBenchBeam = 0; }
void benchFire(const Design& d) {
    V2 dir = boreDir(d);
    const EnergyDef& en = d.energy;
    int k = en.kind == "scatter" ? en.pellets : 1;
    double v = std::min(en.speed, 4.0) * 1000;   // mm/s (slowed right down so you see it go)
    for (int i = 0; i < k; i++) {
        double a = (en.spread + (k > 1 ? 0 : 0)) * DEG2RAD * ((std::rand() % 2001) / 1000.0 - 1) * (k > 1 ? 1 : 0.5);
        V2 dd{dir.x * std::cos(a) - dir.y * std::sin(a), dir.x * std::sin(a) + dir.y * std::cos(a)};
        gBench.push_back({d.breech.muzzle, {dd.x * v, dd.y * v}, 0});
    }
}
void benchStep(const Design& d, float dt) {
    for (auto& s : gBench) { s.p.x += s.v.x * dt; s.p.y += s.v.y * dt; s.life += dt; }
    gBench.erase(std::remove_if(gBench.begin(), gBench.end(), [&](const Shot& s) { return s.life > 3000.0 / std::max(1.0, std::hypot(s.v.x, s.v.y)); }), gBench.end());
    gBenchBeam = E.beam ? 0.05f : std::max(0.0f, gBenchBeam - dt);
    (void)d;
}
void benchDraw(const Design& d) {
    if (std::getenv("GUNSMITH_ENERGYDBG")) std::printf("benchDraw %zu shots beam %.2f\n", gBench.size(), gBenchBeam);
    if (gBench.empty() && gBenchBeam <= 0) return;
    Color c = colorOf(d), core{(unsigned char)(160 + c.r * 3 / 8), (unsigned char)(160 + c.g * 3 / 8), (unsigned char)(160 + c.b * 3 / 8), 255};
    int ci = d.bodyIndex(d.breech.chamber);
    float z = ci >= 0 ? (float)(d.bodies[ci].z * U) : 0;
    auto W = [&](V2 p) { return Vector3{(float)(p.x * U), (float)(-p.y * U), z}; };
    BeginBlendMode(BLEND_ADDITIVE);
    rlDisableDepthMask();
    for (auto& s : gBench) {
        double sp = std::hypot(s.v.x, s.v.y);
        V2 back{s.p.x - s.v.x / sp * std::min(160.0, s.life * sp), s.p.y - s.v.y / sp * std::min(160.0, s.life * sp)};
        if (d.energy.kind == "plasma") {
            DrawSphere(W(s.p), 12 * U, core);
            DrawSphere(W(s.p), 26 * U, Color{c.r, c.g, c.b, 110});
        } else {
            DrawCylinderEx(W(back), W(s.p), 3.0f * U, 3.0f * U, 6, core);
            DrawCylinderEx(W(back), W(s.p), 8.0f * U, 8.0f * U, 8, Color{c.r, c.g, c.b, 90});
        }
    }
    if (gBenchBeam > 0) {
        V2 dir = boreDir(d), m = d.breech.muzzle, far{m.x + dir.x * 2500, m.y + dir.y * 2500};
        DrawCylinderEx(W(m), W(far), 2.5f * U, 2.5f * U, 6, core);
        DrawCylinderEx(W(m), W(far), 7.0f * U, 7.0f * U, 10, Color{c.r, c.g, c.b, 80});
        DrawSphere(W(m), 6 * U, Color{c.r, c.g, c.b, 160});
    }
    rlEnableDepthMask();
    EndBlendMode();
}
}  // namespace energy
