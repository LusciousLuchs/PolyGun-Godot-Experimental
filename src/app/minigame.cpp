// Gunsmith3D - manufacturing minigames at the shop's machines (see minigame.hpp).
#include "app/minigame.hpp"
#include "app/app.hpp"
#include "app/careermode.hpp"
#include "app/mapedit.hpp"
#include "app/gfx.hpp"
#include "app/fonts.hpp"
#include "app/settings.hpp"
#include "app/perf.hpp"
#include "raymath.h"
#include "map.hpp"
#include "career.hpp"
#include "design.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {

struct Mini {
    bool on = false;
    std::string kind, gun, part, station;
    int ent = -1, build = -1, copyNo = 1, copies = 1;
    Vector3 base{};
    Matrix R = MatrixIdentity(), Ri = MatrixIdentity();
    Camera3D cam{};
    float t = 0, limit = 60;
    double score = 0;          // live estimate
    // the bot (screenshots and measuring): plays it, perfectly or with an error
    float botFor = 0, botErr = 0; bool botToEnd = false;
    std::vector<V2> shape;
    int parts = 1;
    unsigned seed = 1;
    // mill / print
    std::vector<Vector2> path;      // the outline, local (x, z), closed, evenly spaced
    std::vector<char> hit;
    Vector2 tool{0.25f, 0};
    float plateY = 1.035f, cutTime = 0, offTime = 0;
    Vector2 plateLo{}, plateHi{};
    struct Mark { Vector2 p; bool off; };
    std::vector<Mark> trail;
    // turn
    std::vector<float> cur, tgt;
    float tz = 0.4f, tr = 0.05f, spin = 0;
    // weld
    std::vector<float> heat, lastHot;
    Vector2 torch{0.2f, 0}, torchWas{0.2f, 0};
    float vS = 0, spatter = 0; bool arc = false;
    // fold
    int bend = 0, bends = 1;
    float targets[3] = {90, 90, 90}, spring[3] = {6, 6, 6};
    float angle = 0, ramU = 0, results[3] = {0, 0, 0};
    bool pressed = false, released = false; int presses = 0;
    float showFor = 0;
    // heat
    float T = 20, E = 0, soak = 0, over = 0, quenchT = -1, quenchAnim = 0;
};
Mini M;

constexpr float MILL_TOL = 0.007f;
constexpr int TURN_N = 60;
constexpr float TURN_Z0 = -0.27f, TURN_Z1 = 0.33f, TURN_Y = 1.12f, STOCK_R = 0.038f;
constexpr int WELD_N = 64;
constexpr float WELD_X = 0.03f, WELD_Z0 = -0.32f, WELD_Z1 = 0.32f, WELD_Y = 0.886f, WELD_V = 0.045f;
constexpr float BAND_LO = 815, BAND_HI = 865, SOAK = 5, OVERHEAT = 905;

unsigned hashOf(const std::string& s) { unsigned h = 2166136261u; for (char c : s) h = (h ^ (unsigned char)c) * 16777619u; return h; }
float frand(unsigned& s) { s = s * 1664525u + 1013904223u; return (s >> 8) / 16777216.0f; }

Vector3 L(float x, float y, float z) { return Vector3Add(M.base, Vector3Transform({x, y, z}, M.R)); }
Matrix rotL(Matrix local) { return MatrixMultiply(local, M.R); }

// the mouse on a level plane at local height y, in local (x, z)
bool mouseOn(float y, Vector2& out) {
    Ray r = GetMouseRay(GetMousePosition(), M.cam);
    Vector3 o = Vector3Transform(Vector3Subtract(r.position, M.base), M.Ri), d = Vector3Transform(r.direction, M.Ri);
    if (std::fabs(d.y) < 1e-5f) return false;
    float t = (y - o.y) / d.y;
    if (t <= 0) return false;
    out = {o.x + d.x * t, o.z + d.z * t};
    return true;
}
Vector2 toward(Vector2 from, Vector2 to, float most) {
    Vector2 d = Vector2Subtract(to, from);
    float l = Vector2Length(d);
    return l <= most || l < 1e-9f ? to : Vector2Add(from, Vector2Scale(d, most / l));
}
float segDist(Vector2 p, Vector2 a, Vector2 b) {
    Vector2 ab = Vector2Subtract(b, a);
    float l2 = Vector2DotProduct(ab, ab);
    float t = l2 < 1e-12f ? 0 : std::clamp(Vector2DotProduct(Vector2Subtract(p, a), ab) / l2, 0.0f, 1.0f);
    return Vector2Distance(p, Vector2Add(a, Vector2Scale(ab, t)));
}
float pathDist(Vector2 p) {
    float best = 1e9f;
    for (size_t i = 0; i < M.path.size(); i++) best = std::min(best, segDist(p, M.path[i], M.path[(i + 1) % M.path.size()]));
    return best;
}
// a thin bar along a local segment, on the level y
void segBox(Vector2 a, Vector2 b, float y, float w, float h, Color c, float alpha = 1) {
    Vector2 d = Vector2Subtract(b, a);
    float len = Vector2Length(d);
    if (len < 1e-5f) return;
    Vector2 m = Vector2Scale(Vector2Add(a, b), 0.5f);
    drawBox(L(m.x, y, m.y), {len + w * 0.5f, h, w}, c, rotL(MatrixRotateY(std::atan2(-d.y, d.x))), alpha);
}
Color glowOf(float T) {   // steel's colour as it heats
    if (T < 450) return Color{110, 112, 118, 255};
    float u = std::clamp((T - 450) / 650, 0.0f, 1.0f);
    return Color{(unsigned char)(110 + 145 * std::min(1.0f, u * 1.6f)), (unsigned char)(50 + 190 * u * u), (unsigned char)(30 + 120 * std::max(0.0f, u - 0.7f) * 3), 255};
}

// ---------------------------------------------------------------- setting each one up
void setupMill() {
    std::vector<V2> s = M.shape;
    if (s.size() < 3) s = {{-60, -15}, {60, -15}, {60, 15}, {-60, 15}};
    double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
    for (auto& p : s) { x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); y0 = std::min(y0, p.y); y1 = std::max(y1, p.y); }
    double w = std::max(1.0, x1 - x0), h = std::max(1.0, y1 - y0), cx = (x0 + x1) / 2, cy = (y0 + y1) / 2;
    float k = (float)std::min(0.74 / w, 0.26 / h);   // metres per mm: the part fills the table (it's a job, not to scale)
    std::vector<Vector2> raw;
    for (auto& p : s) raw.push_back({0.25f - (float)(p.y - cy) * k, -(float)(p.x - cx) * k});
    double per = 0;
    for (size_t i = 0; i < raw.size(); i++) per += Vector2Distance(raw[i], raw[(i + 1) % raw.size()]);
    int n = std::clamp((int)(per / 0.012), 40, 200);
    M.path.clear();
    double step = per / n, along = 0;
    size_t seg = 0; double segAt = 0;
    for (int i = 0; i < n; i++) {
        along = i * step;
        while (seg < raw.size()) {
            double l = Vector2Distance(raw[seg], raw[(seg + 1) % raw.size()]);
            if (along <= segAt + l || seg + 1 == raw.size()) {
                float u = l < 1e-9 ? 0 : (float)std::clamp((along - segAt) / l, 0.0, 1.0);
                M.path.push_back(Vector2Lerp(raw[seg], raw[(seg + 1) % raw.size()], u));
                break;
            }
            segAt += l; seg++;
        }
    }
    M.hit.assign(M.path.size(), 0);
    M.plateLo = {1e9f, 1e9f}; M.plateHi = {-1e9f, -1e9f};
    for (auto& p : M.path) { M.plateLo = Vector2Min(M.plateLo, p); M.plateHi = Vector2Max(M.plateHi, p); }
    M.plateLo = Vector2Subtract(M.plateLo, {0.025f, 0.025f}); M.plateHi = Vector2Add(M.plateHi, {0.025f, 0.025f});
    M.tool = {M.plateHi.x + 0.03f, 0};
    M.limit = 60;
}
void setupTurn() {
    M.cur.assign(TURN_N, STOCK_R);
    M.tgt.assign(TURN_N, 0.02f);
    std::vector<V2> s = M.shape;
    std::vector<float> r(TURN_N, 0);
    bool ok = s.size() >= 3;
    if (ok) {
        double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
        for (auto& p : s) { x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); y0 = std::min(y0, p.y); y1 = std::max(y1, p.y); }
        bool alongX = x1 - x0 >= y1 - y0;
        double a0 = alongX ? x0 : y0, a1 = alongX ? x1 : y1;
        for (int i = 0; i < TURN_N; i++) {
            double at = a0 + (a1 - a0) * (i + 0.5) / TURN_N, lo = 1e9, hi = -1e9;
            for (size_t k = 0; k < s.size(); k++) {
                V2 p = s[k], q = s[(k + 1) % s.size()];
                double pa = alongX ? p.x : p.y, qa = alongX ? q.x : q.y, pb = alongX ? p.y : p.x, qb = alongX ? q.y : q.x;
                if ((pa <= at) != (qa <= at)) { double b = pb + (qb - pb) * (at - pa) / (qa - pa); lo = std::min(lo, b); hi = std::max(hi, b); }
            }
            r[i] = hi > lo ? (float)(hi - lo) / 2 : 0;
        }
        float mx = *std::max_element(r.begin(), r.end()), mn = 1e9f;
        for (float v : r) if (v > 0) mn = std::min(mn, v);
        ok = mx > 0 && (mx - mn) / mx > 0.15f;
        if (ok) for (int i = 0; i < TURN_N; i++) M.tgt[i] = 0.009f + 0.024f * std::max(0.0f, r[i]) / mx;
    }
    if (!ok)   // a plain bar: the usual barrel blank's job, a thick end, a step, a taper to the muzzle
        for (int i = 0; i < TURN_N; i++) {
            float u = (i + 0.5f) / TURN_N;
            M.tgt[i] = u < 0.3f ? 0.031f : u < 0.36f ? 0.031f - (u - 0.3f) / 0.06f * 0.009f : 0.022f - (u - 0.36f) / 0.64f * 0.006f;
        }
    M.tz = TURN_Z1 + 0.04f; M.tr = 0.055f;
    M.limit = 60;
}
void setupWeld() {
    M.heat.assign(WELD_N, 0); M.lastHot.assign(WELD_N, -99);
    M.torch = M.torchWas = {WELD_X + 0.12f, WELD_Z1 + 0.04f};
    M.limit = 45;
}
void setupFold() {
    M.bends = std::clamp(M.parts, 1, 3);
    const float choice[5] = {90, 60, 120, 45, 105};
    unsigned s = M.seed;
    for (int i = 0; i < 3; i++) { M.targets[i] = choice[(int)(frand(s) * 5) % 5]; M.spring[i] = 4.5f + 3.0f * frand(s); }
    M.bend = 0; M.angle = 0; M.presses = 0;
    M.limit = 30.0f + 10.0f * M.bends;
}
void setupHeat() { M.T = 20; M.E = 0; M.soak = 0; M.over = 0; M.quenchT = -1; M.quenchAnim = 0; M.limit = 50; }

// ---------------------------------------------------------------- scoring
double scoreMill() {
    int n = 0; for (char h : M.hit) n += h;
    double cov = M.hit.empty() ? 0 : (double)n / M.hit.size();
    double off = M.cutTime > 0 ? M.offTime / M.cutTime : 0;
    return std::clamp(cov * (1 - 0.9 * off), 0.0, 1.0);
}
double stationTurn(int i) {
    float d = M.cur[i] - M.tgt[i];
    if (d < -0.0012f) return std::max(0.0f, 1 - (-d - 0.0012f) / 0.0028f);
    if (d <= 0.0025f) return 1;
    return std::max(0.0f, 1 - (d - 0.0025f) / 0.010f) * 0.7;
}
double scoreTurn() { double s = 0; for (int i = 0; i < TURN_N; i++) s += stationTurn(i); return s / TURN_N; }
double segWeld(int i) {
    float h = M.heat[i];
    if (h < 1) return std::clamp((h - 0.2f) / 0.8f, 0.0f, 1.0f);
    if (h <= 1.4f) return 1;
    return std::clamp(1 - (h - 1.4f) / 0.8f, 0.0f, 1.0f);
}
double scoreWeld() { double s = 0; for (int i = 0; i < WELD_N; i++) s += segWeld(i); return s / WELD_N * (1 - std::min(0.5, (double)M.spatter / 5.0)); }
double bendScore(float got, float want) { return std::clamp(1 - std::fabs(got - want) / 12.0f, 0.0f, 1.0f); }
double scoreFold() {
    double s = 0;
    for (int i = 0; i < M.bends; i++) s += i < M.bend ? bendScore(M.results[i], M.targets[i]) : i == M.bend && M.presses ? bendScore(M.angle, M.targets[i]) : 0;
    return s / M.bends;
}
double scoreHeat() {
    double soak = std::min(1.0, (double)M.soak / SOAK);
    double q = M.quenchT < 0 ? 0.2 : M.quenchT >= BAND_LO && M.quenchT <= BAND_HI ? 1.0 : M.quenchT >= 780 && M.quenchT <= OVERHEAT ? 0.6 : 0.25;
    return std::clamp(soak * q * (1 - std::min(0.7, (double)M.over / 4.0)), 0.0, 1.0);
}
double scoreNow() {
    if (M.kind == "mill" || M.kind == "print") return scoreMill();
    if (M.kind == "turn") return scoreTurn();
    if (M.kind == "weld") return scoreWeld();
    if (M.kind == "fold") return scoreFold();
    return scoreHeat();
}

void finish(bool keep) {
    M.on = false;
    if (!keep) { toast("Stopped. Nothing used up: come back to it any time."); return; }
    double s = scoreNow();
    career::StepResult r = career::doStep(CAREER, M.build, M.kind, s);
    careerSave();
    std::string msg = r.msg;
    if (r.copyFinished) msg += r.flawed ? " It has a flaw." : " It came out clean.";
    toast(msg);
    if (std::getenv("GUNSMITH_MINIGAME")) std::printf("minigame %s score %.3f: %s\n", M.kind.c_str(), s, msg.c_str());
    if (std::getenv("GUNSMITH_MINIDBG") && M.kind == "turn") for (int i = 0; i < TURN_N; i++) std::printf("  %2d cur %.4f tgt %.4f  %.2f\n", i, M.cur[i], M.tgt[i], stationTurn(i));
}

// ---------------------------------------------------------------- each frame
void stepMill(float dt, bool held, Vector2 want) {
    M.tool = toward(M.tool, want, 0.3f * dt);
    if (!held) return;
    M.cutTime += dt;
    bool overPlate = M.tool.x > M.plateLo.x - 0.01f && M.tool.x < M.plateHi.x + 0.01f && M.tool.y > M.plateLo.y - 0.01f && M.tool.y < M.plateHi.y + 0.01f;
    if (!overPlate) { M.cutTime -= dt; return; }   // cutting air
    float d = pathDist(M.tool);
    bool off = d > MILL_TOL;
    if (off) M.offTime += dt;
    for (size_t i = 0; i < M.path.size(); i++) if (Vector2Distance(M.tool, M.path[i]) < MILL_TOL * 1.3f) M.hit[i] = 1;
    if (M.trail.empty() || Vector2Distance(M.trail.back().p, M.tool) > 0.003f) {
        if (M.trail.size() > 4000) M.trail.erase(M.trail.begin());
        M.trail.push_back({M.tool, off});
    }
}
float turnZ(int i) { return TURN_Z0 + (TURN_Z1 - TURN_Z0) * (i + 0.5f) / TURN_N; }
void stepTurn(float dt, bool held, Vector2 want) {
    M.spin += dt * 40;
    if (!held) return;
    M.tz += std::clamp(std::clamp(want.y, TURN_Z0 - 0.04f, TURN_Z1 + 0.06f) - M.tz, -0.25f * dt, 0.25f * dt);
    M.tr += std::clamp(std::clamp(want.x, 0.004f, 0.06f) - M.tr, -0.05f * dt, 0.05f * dt);
    for (int i = 0; i < TURN_N; i++) if (std::fabs(turnZ(i) - M.tz) < 0.0045f) M.cur[i] = std::min(M.cur[i], M.tr);   // (the tip is narrower than a step: it only cuts where it is)
}
float weldZ(int i) { return WELD_Z0 + (WELD_Z1 - WELD_Z0) * (i + 0.5f) / WELD_N; }
void stepWeld(float dt, bool held, Vector2 want) {
    M.torchWas = M.torch;
    M.torch = toward(M.torch, want, 0.6f * dt);
    float v = Vector2Distance(M.torch, M.torchWas) / std::max(dt, 1e-4f);
    M.vS += (v - M.vS) * std::min(1.0f, dt * 6);
    M.arc = held;
    if (!held) return;
    float dx = std::fabs(M.torch.x - WELD_X);
    bool onSeam = dx < 0.008f && M.torch.y > WELD_Z0 - 0.005f && M.torch.y < WELD_Z1 + 0.005f;
    if (!onSeam) { M.spatter += dt; return; }
    float seg = (WELD_Z1 - WELD_Z0) / WELD_N, dwell = seg / WELD_V;
    const float w[5] = {0.1f, 0.2f, 0.4f, 0.2f, 0.1f};
    int c = (int)std::floor((M.torch.y - WELD_Z0) / seg);
    for (int k = -2; k <= 2; k++) {
        int i = c + k;
        if (i < 0 || i >= WELD_N) continue;
        M.heat[i] += dt * w[k + 2] / dwell;
        M.lastHot[i] = M.t;
    }
}
void stepFold(float dt, bool held) {
    if (M.showFor > 0) {   // a bend just taken: a look at it, then the next one
        M.showFor -= dt;
        M.ramU = std::max(0.0f, M.ramU - dt * 3);
        if (M.showFor <= 0) {
            if (M.bend >= M.bends) { finish(true); return; }
            M.angle = 0; M.presses = 0;
        }
        return;
    }
    if (held) {
        M.ramU = std::min(1.0f, M.ramU + dt * 5);
        if (M.ramU > 0.95f) { M.angle = std::min(170.0f, M.angle + 38 * dt); M.pressed = true; }
    } else {
        if (M.pressed) {   // let go: it springs back (less if it was already bent)
            M.angle = std::max(0.0f, M.angle - M.spring[M.bend] * (M.presses == 0 ? 1.0f : 0.5f));
            M.presses++;
            M.pressed = false;
        }
        M.ramU = std::max(0.0f, M.ramU - dt * 3);
    }
}
void takeBend() {
    if (M.presses == 0 || M.pressed || M.showFor > 0 || M.bend >= M.bends) return;
    M.results[M.bend++] = M.angle;
    M.showFor = 1.2f;
}
void stepHeat(float dt, bool held) {
    if (M.quenchT >= 0) {
        M.quenchAnim += dt;
        M.T = std::max(20.0f, M.T - dt * 600);
        if (M.quenchAnim > 1.8f) finish(true);
        return;
    }
    M.E += ((held ? 1.0f : 0.0f) - M.E) * std::min(1.0f, dt / 1.2f);
    M.T += (170 * M.E - 0.13f * (M.T - 20)) * dt;
    if (M.T >= BAND_LO && M.T <= BAND_HI) M.soak += dt;
    if (M.T > OVERHEAT) M.over += dt;
}
void quench() { if (M.quenchT < 0 && M.kind == "heat") { M.quenchT = M.T; M.quenchAnim = 0; } }

// the bot's hands: where it points and whether it holds the button
void botPlay(Vector2& want, bool& held, bool& accept, bool& q) {
    float e = M.botErr;
    unsigned s = (unsigned)(M.t * 1000) + 7;
    float n1 = (frand(s) - 0.5f) * 2 * e, n2 = (frand(s) - 0.5f) * 2 * e;
    if (M.kind == "mill" || M.kind == "print") {
        float per = 0; for (size_t i = 0; i < M.path.size(); i++) per += Vector2Distance(M.path[i], M.path[(i + 1) % M.path.size()]);
        float along = std::fmod(std::max(0.0f, M.t - 0.6f) * 0.2f, per * 1.02f);
        size_t i = 0; float acc = 0;
        while (i < M.path.size()) { float l = Vector2Distance(M.path[i], M.path[(i + 1) % M.path.size()]); if (acc + l >= along) { want = Vector2Lerp(M.path[i], M.path[(i + 1) % M.path.size()], (along - acc) / std::max(l, 1e-6f)); break; } acc += l; i++; }
        if (M.t < 0.6f) want = M.path[0];
        want = Vector2Add(want, {n1 * 0.02f, n2 * 0.02f});
        held = Vector2Distance(M.tool, M.path[0]) < 0.01f || M.t > 0.6f;
        int n = 0; for (char h : M.hit) n += h;
        accept = n == (int)M.hit.size();
    } else if (M.kind == "turn") {
        float pass = std::min(M.t * 0.12f, 0.7f);   // (one pass, then lift: going back across at depth would cut it all)
        want.y = TURN_Z1 + 0.03f - pass;
        int i = std::clamp((int)((want.y - TURN_Z0) / (TURN_Z1 - TURN_Z0) * TURN_N), 0, TURN_N - 1);
        want.x = M.tgt[i] + 0.0008f + n1 * 0.004f;
        held = true;
        accept = M.t > 0.7f / 0.12f + 0.2f;
    } else if (M.kind == "weld") {
        float z = WELD_Z1 + 0.01f - std::max(0.0f, M.t - 1.0f) * WELD_V * (1 + n1);
        want = {WELD_X + n2 * 0.01f, M.t < 1 ? WELD_Z1 + 0.003f : z};
        held = M.t >= 1 && z > WELD_Z0 - 0.004f;
        accept = z < WELD_Z0 - 0.01f;
    } else if (M.kind == "fold") {
        held = M.showFor <= 0 && M.presses == 0 && M.angle < M.targets[M.bend] + M.spring[M.bend] * (1 + e) - 0.4f;
        accept = M.presses > 0 && !held;
    } else {
        held = M.T < 838 + e * 30;
        q = M.soak >= SOAK + 0.2f;
    }
}

} // namespace

bool miniActive() { return M.on; }

static const char* kindsAt(const std::string& type) {
    if (type == "station_mill") return "mill print";
    if (type == "station_lathe") return "turn";
    if (type == "station_weld") return "weld";
    if (type == "station_press") return "fold";
    if (type == "station_furnace") return "heat";
    return nullptr;
}
static std::string pendingAt(const std::string& type, int* build) {
    const char* ks = kindsAt(type);
    if (!ks) return "";
    std::string all = ks, k;
    for (size_t i = 0; i <= all.size(); i++) {
        if (i < all.size() && all[i] != ' ') { k += all[i]; continue; }
        int b = career::buildNeeding(CAREER, k);
        if (b >= 0) { if (build) *build = b; return k; }
        k.clear();
    }
    return "";
}
static const career::StepNeed* needOf(int b, const std::string& k) {
    if (b < 0 || b >= (int)CAREER.builds.size()) return nullptr;
    auto it = CAREER.sheets.find(CAREER.builds[b].gun);
    if (it == CAREER.sheets.end()) return nullptr;
    for (auto& n : it->second.steps) if (n.kind == k) return &n;
    return nullptr;
}
static const char* verb(const std::string& k) {
    return k == "mill" ? "Mill" : k == "print" ? "Cut" : k == "turn" ? "Turn" : k == "weld" ? "Weld" : k == "fold" ? "Bend" : "Heat treat";
}

bool miniWants(const gmap::Entity& e, std::string* prompt) {
    int b = -1;
    std::string k = pendingAt(e.type, &b);
    if (k.empty()) return false;
    if (prompt) {
        const career::StepNeed* n = needOf(b, k);
        std::string part = n && !n->part.empty() ? n->part : "parts";
        *prompt = std::string("F  ") + verb(k) + " the " + part + " for a " + CAREER.builds[b].gun + " yourself";
    }
    return true;
}

bool miniStart(int ei) {
    if (ei < 0 || ei >= (int)ME.map.ents.size()) return false;
    const gmap::Entity& e = ME.map.ents[ei];
    int b = -1;
    std::string k = pendingAt(e.type, &b);
    if (k.empty()) { if (kindsAt(e.type)) toast("Nothing on your workbench needs this machine right now."); return false; }
    const career::StepNeed* n = needOf(b, k);
    std::string keepBot = M.botFor > 0 || M.botToEnd ? "y" : "";
    float botFor = M.botFor, botErr = M.botErr; bool botToEnd = M.botToEnd;
    M = Mini{};
    if (!keepBot.empty()) { M.botFor = botFor; M.botErr = botErr; M.botToEnd = botToEnd; }
    M.on = true; M.kind = k; M.ent = ei; M.build = b; M.station = e.type;
    M.gun = CAREER.builds[b].gun;
    M.part = n && !n->part.empty() ? n->part : "parts";
    M.shape = n ? n->shape : std::vector<V2>{};
    M.parts = n ? n->parts : 1;
    M.seed = hashOf(M.gun + k) | 1;
    M.base = {(float)e.pos.x, (float)e.pos.y, (float)e.pos.z};
    M.R = MatrixRotateY(-(float)e.yaw * DEG2RAD);
    M.Ri = MatrixTranspose(M.R);
    if (k == "mill" || k == "print") setupMill();
    else if (k == "turn") setupTurn();
    else if (k == "weld") setupWeld();
    else if (k == "fold") setupFold();
    else setupHeat();
    EnableCursor();
    return true;
}

bool miniCamera(Camera3D& cam) {
    if (!M.on) return false;
    Vector3 from{}, to{};
    if (M.kind == "mill" || M.kind == "print") { from = L(0.78f, 1.62f, 0); to = L(0.24f, 1.03f, 0); }
    else if (M.kind == "turn") { from = L(0.36f, 1.6f, 0.03f); to = L(0.0f, 1.12f, 0.03f); }
    else if (M.kind == "weld") { from = L(0.62f, 1.42f, 0); to = L(0.04f, 0.88f, 0); }
    else if (M.kind == "fold") { from = L(0.36f, 1.17f, 0.5f); to = L(0.1f, 1.07f, 0); }
    else { from = L(1.55f, 1.55f, 0.25f); to = L(0.15f, 0.92f, 0.2f); }
    cam = Camera3D{};
    cam.position = from; cam.target = to; cam.up = {0, 1, 0}; cam.fovy = 55; cam.projection = CAMERA_PERSPECTIVE;
    M.cam = cam;
    return true;
}

bool miniUpdate(float dtIn) {
    if (!M.on) return false;
    if (IsKeyPressed(KEY_ESCAPE)) { finish(false); return true; }
    bool accept = IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER);
    bool held = IsMouseButtonDown(MOUSE_BUTTON_LEFT) || IsKeyDown(KEY_SPACE);
    bool q = IsMouseButtonPressed(MOUSE_BUTTON_RIGHT) || IsKeyPressed(KEY_Q);
    float dt = M.botToEnd ? 0.25f : std::min(dtIn, 0.1f);   // (measuring: the bot plays it through quickly)
    int steps = std::max(1, (int)std::ceil(dt / (1 / 120.0f)));
    float h = dt / steps;
    for (int s = 0; s < steps && M.on; s++) {
        Vector2 want{};
        float y = M.kind == "turn" ? TURN_Y : M.kind == "weld" ? WELD_Y : M.plateY;
        bool hasMouse = mouseOn(y, want);
        if (!hasMouse) want = M.kind == "weld" ? M.torch : M.kind == "turn" ? Vector2{M.tr, M.tz} : M.tool;
        if (M.kind == "turn") want = {want.x, want.y};   // (local x is the depth, z along the bar)
        bool bAccept = false;
        if (M.botFor > 0 || M.botToEnd) {
            bool bq = false;
            botPlay(want, held, bAccept, bq);
            if (bq) quench();
            M.botFor -= h;
            if (!M.botToEnd && M.botFor <= 0) { M.botFor = 0; held = false; }
        }
        M.t += h;
        if (M.kind == "mill" || M.kind == "print") stepMill(h, held, want);
        else if (M.kind == "turn") stepTurn(h, held, want);
        else if (M.kind == "weld") stepWeld(h, held, want);
        else if (M.kind == "fold") stepFold(h, held);
        else stepHeat(h, held);
        if (!M.on) return true;
        if (bAccept) { if (M.kind == "fold") takeBend(); else if (M.kind != "heat") { finish(true); return true; } }
    }
    if (q) { if (M.kind == "fold") takeBend(); else quench(); }
    if (accept) { if (M.kind == "fold") { if (M.presses) takeBend(); else finish(true); } else if (M.kind == "heat") quench(); else finish(true); return true; }
    M.score = scoreNow();
    // done on its own
    if (M.kind == "mill" || M.kind == "print") { int n = 0; for (char c : M.hit) n += c; if (n == (int)M.hit.size() && !held) finish(true); }
    else if (M.kind == "turn") { bool all = true; for (int i = 0; i < TURN_N; i++) all = all && stationTurn(i) >= 1; if (all && !held) finish(true); }
    if (M.on && M.t >= M.limit) { if (M.kind == "heat") { if (M.quenchT < 0) finish(true); } else finish(true); }
    return true;
}

// ---------------------------------------------------------------- drawing
void miniDraw3D() {
    if (!M.on) return;
    const Color steel{168, 172, 178, 255}, dark{40, 42, 46, 255}, marker{40, 90, 200, 255};
    if (M.kind == "mill" || M.kind == "print") {
        bool plastic = M.kind == "print";
        Vector2 c = Vector2Scale(Vector2Add(M.plateLo, M.plateHi), 0.5f), sz = Vector2Subtract(M.plateHi, M.plateLo);
        drawBox(L(c.x, 1.02f + 0.0075f, c.y), {sz.x, 0.015f, sz.y}, plastic ? Color{70, 72, 76, 255} : steel, M.R);
        for (float zz : {M.plateLo.y + 0.008f, M.plateHi.y - 0.008f}) drawBox(L(c.x, 1.045f, zz), {sz.x + 0.04f, 0.02f, 0.02f}, dark, M.R);   // clamps, on its ends
        for (size_t i = 0; i < M.path.size(); i++) {   // the layout line, and where it's been cut
            Vector2 a = M.path[i], b = M.path[(i + 1) % M.path.size()];
            bool cut = M.hit[i] && M.hit[(i + 1) % M.path.size()];
            segBox(a, b, M.plateY + 0.0006f, cut ? 0.006f : 0.0022f, 0.0012f, cut ? Color{230, 232, 236, 255} : marker);
        }
        for (size_t i = 1; i < M.trail.size(); i++)
            if (M.trail[i].off && Vector2Distance(M.trail[i].p, M.trail[i - 1].p) < 0.02f) segBox(M.trail[i - 1].p, M.trail[i].p, M.plateY + 0.0009f, 0.006f, 0.0012f, Color{150, 60, 50, 255});
        bool held = IsMouseButtonDown(MOUSE_BUTTON_LEFT) || M.botFor > 0 || M.botToEnd;
        float lift = held ? 0 : 0.012f;
        Vector3 tip = L(M.tool.x, M.plateY - 0.002f + lift, M.tool.y);
        drawCyl(tip, L(M.tool.x, M.plateY + 0.07f + lift, M.tool.y), 0.005f, plastic ? Color{230, 200, 60, 255} : Color{200, 190, 120, 255});
        drawCyl(L(M.tool.x, M.plateY + 0.07f + lift, M.tool.y), L(M.tool.x, M.plateY + 0.2f + lift, M.tool.y), 0.022f, Color{64, 92, 78, 255});
        if (held) for (int k = 0; k < 4; k++) {   // chips
            float a = M.t * 23 + k * 1.7f;
            drawSphereLit(L(M.tool.x + 0.012f * std::cos(a), M.plateY + 0.004f + 0.006f * k, M.tool.y + 0.012f * std::sin(a)), 0.0018f, plastic ? Color{80, 80, 84, 255} : Color{210, 200, 170, 255});
        }
    } else if (M.kind == "turn") {
        float dz = (TURN_Z1 - TURN_Z0) / TURN_N;
        drawCyl(L(0, TURN_Y, TURN_Z0 - 0.04f), L(0, TURN_Y, TURN_Z0), STOCK_R, steel);   // in the chuck
        drawCyl(L(0, TURN_Y, TURN_Z1), L(0, TURN_Y, TURN_Z1 + 0.25f), 0.012f, dark);      // the tailstock centre
        for (int i = 0; i < TURN_N; i++) {
            double s = stationTurn(i);
            float d = M.cur[i] - M.tgt[i];
            Color col = d < -0.0012f ? Color{200, 80, 70, 255} : s >= 1 ? Color{200, 214, 200, 255} : steel;
            float z = turnZ(i);
            drawCyl(L(0, TURN_Y, z - dz / 2), L(0, TURN_Y, z + dz / 2), M.cur[i], col);
            if (i % 3 == 0) {   // the drawing's line, showing as you cut down to it
                float a = M.spin + i;
                (void)a;
                drawBox(L(M.tgt[i] + 0.0004f, TURN_Y, z), {0.0012f, 0.0012f, dz * 0.8f}, Color{238, 122, 32, 255}, M.R);
            }
        }
        // the tool post and its cutter
        drawBox(L(M.tr + 0.045f, TURN_Y - 0.01f, M.tz), {0.07f, 0.04f, 0.04f}, Color{96, 102, 110, 255}, M.R);
        drawBox(L(M.tr + 0.006f, TURN_Y, M.tz), {0.014f, 0.006f, 0.008f}, Color{220, 200, 90, 255}, M.R);
        if (IsMouseButtonDown(MOUSE_BUTTON_LEFT) || M.botFor > 0 || M.botToEnd)
            for (int k = 0; k < 3; k++) drawSphereLit(L(M.tr + 0.01f + 0.01f * k, TURN_Y + 0.008f * k, M.tz + 0.004f * std::sin(M.t * 30 + k)), 0.0016f, Color{220, 205, 160, 255});
    } else if (M.kind == "weld") {
        drawBox(L(WELD_X - 0.1f, 0.88f, 0), {0.196f, 0.012f, 0.66f}, Color{150, 154, 160, 255}, M.R);
        drawBox(L(WELD_X + 0.1f, 0.88f, 0), {0.196f, 0.012f, 0.66f}, Color{140, 144, 150, 255}, M.R);
        float seg = (WELD_Z1 - WELD_Z0) / WELD_N;
        for (int i = 0; i < WELD_N; i++) {
            float h = M.heat[i];
            if (h < 0.05f) continue;
            float age = M.t - M.lastHot[i];
            Color c = h < 0.6f ? Color{120, 124, 128, 255} : h <= 1.4f ? Color{196, 186, 150, 255} : Color{60, 50, 70, 255};
            if (age < 2) { float u = 1 - age / 2; c = ColorLerp(c, Color{255, 150, 50, 255}, u * u); }
            drawSphereLit(L(WELD_X, WELD_Y, weldZ(i)), 0.0028f + 0.0022f * std::min(h, 1.6f), c);
            (void)seg;
        }
        Vector3 tip = L(M.torch.x, WELD_Y + 0.008f, M.torch.y);
        drawCyl(tip, L(M.torch.x + 0.06f, WELD_Y + 0.11f, M.torch.y + 0.03f), 0.007f, Color{40, 40, 44, 255});
        drawCyl(L(M.torch.x + 0.06f, WELD_Y + 0.11f, M.torch.y + 0.03f), L(M.torch.x + 0.2f, WELD_Y + 0.16f, M.torch.y + 0.08f), 0.012f, Color{30, 30, 34, 255});
        if (M.arc) {
            unsigned s = (unsigned)(M.t * 240);
            drawSphereLit(L(M.torch.x, WELD_Y + 0.003f, M.torch.y), 0.006f + 0.003f * frand(s), Color{255, 255, 240, 255});
            for (int k = 0; k < 5; k++) drawSphereLit(L(M.torch.x + (frand(s) - 0.5f) * 0.05f, WELD_Y + frand(s) * 0.03f, M.torch.y + (frand(s) - 0.5f) * 0.05f), 0.0012f, Color{255, 200, 80, 255});
        }
    } else if (M.kind == "fold") {
        float a = (M.showFor > 0 ? M.results[M.bend - 1] : M.angle) * 0.5f * DEG2RAD;
        float by = 1.022f + 0.002f;
        Color sheet{176, 180, 186, 255};
        for (int side : {1, -1}) {
            Vector3 dir{side * std::cos(a), std::sin(a), 0};
            drawBox(L(0.1f + dir.x * 0.07f, by + dir.y * 0.07f, 0), {0.14f, 0.004f, 0.22f}, sheet, rotL(MatrixRotateZ(side * a)));
        }
        float bottom = 1.23f + (1.026f - 1.23f) * M.ramU;
        drawBox(L(0.1f, bottom + 0.06f, 0), {0.012f, 0.12f, 0.3f}, Color{110, 116, 124, 255}, M.R);
    } else {
        Color g = glowOf(M.T);
        drawBox(L(0.395f, 1.05f, -0.25f), {0.025f, 0.2f, 0.3f}, M.T > 450 ? g : Color{60, 40, 30, 255}, M.R);
        if (M.quenchT < 0) drawBox(L(0.42f, 1.0f, -0.25f), {0.06f, 0.025f, 0.03f}, g, M.R);   // the parts on their rack, poking out
        else {
            float u = std::min(1.0f, M.quenchAnim / 0.6f), d = std::max(0.0f, M.quenchAnim - 0.6f);
            Vector3 p = Vector3Lerp(L(0.42f, 1.0f, -0.25f), L(0.05f, 0.95f, 0.65f), u);
            p.y -= std::min(0.2f, d * 0.4f);
            drawBox(p, {0.12f, 0.025f, 0.03f}, glowOf(M.T + 400 * (1 - u)), M.R);
            if (d > 0) for (int k = 0; k < 8; k++) {
                unsigned s = 99 + k;
                float t = std::fmod(M.quenchAnim * 0.8f + frand(s), 1.0f);
                drawSphereLit(L(0.05f + (frand(s) - 0.5f) * 0.3f, 0.82f + t * 0.4f, 0.65f + (frand(s) - 0.5f) * 0.3f), 0.02f + 0.03f * t, Color{235, 238, 240, 255}, 0.35f * (1 - t));
            }
        }
    }
}

void miniHud() {
    if (!M.on) return;
    float s = CFG.uiScale, W = (float)GetScreenWidth(), H = (float)GetScreenHeight();
    auto box = [&](float x, float y, float w, float h) { DrawRectangleRounded({x, y, w, h}, 0.25f, 6, Color{20, 23, 28, 200}); };
    const Color txt{235, 238, 242, 245}, dim{190, 196, 206, 220}, acc{238, 122, 32, 255}, good{110, 200, 120, 255}, bad{220, 90, 80, 255};
    std::string title = std::string(career::stepName(M.kind)) + ": " + M.part + " for a " + M.gun;
    const char* how = "";
    if (M.kind == "mill") how = "Hold the left button and run the cutter along the blue line. Stay on it: cuts off the line spoil the part.";
    else if (M.kind == "print") how = "Hold the left button and run the cutter along the blue line, all the way round.";
    else if (M.kind == "turn") how = "Hold the left button to move the cutter. Take the bar down to the orange line, no deeper.";
    else if (M.kind == "weld") how = "Hold the left button to strike the arc and run it along the seam, steadily. Too slow burns through, too fast leaves it thin.";
    else if (M.kind == "fold") how = "Hold the left button (or Space) to press. Let go and it springs back a little. Enter takes the bend.";
    else how = "Hold the left button to fire the furnace. Keep it in the green band to soak, then quench (right button or Q).";
    float bw = std::min(W - 40 * s, 760 * s);
    box(W / 2 - bw / 2, 14 * s, bw, 62 * s);
    float tw = viewTextWidth(title.c_str(), 17);
    viewText(title.c_str(), W / 2 - tw / 2, 22 * s, 17, txt);
    float hw = viewTextWidth(how, 12.5f);
    if (hw > bw - 20 * s) { viewText(how, W / 2 - bw / 2 + 10 * s, 50 * s, 11, dim); }
    else viewText(how, W / 2 - hw / 2, 50 * s, 12.5f, dim);
    // score and time, top right
    const char* q = M.score >= 0.85 ? "Perfect" : M.score >= 0.7 ? "Good" : M.score >= 0.4 ? "Rough" : M.score >= 0.15 ? "Poor" : "Scrap";
    Color qc = M.score >= 0.7 ? good : M.score >= 0.4 ? acc : bad;
    box(W - 230 * s, 90 * s, 210 * s, 66 * s);
    viewText(TextFormat("Quality so far  %s  %d%%", q, (int)std::lround(M.score * 100)), W - 218 * s, 100 * s, 14, qc);
    viewText(TextFormat("Time  %d s", std::max(0, (int)std::ceil(M.limit - M.t))), W - 218 * s, 126 * s, 14, txt);
    // each job's own gauge, bottom middle
    float gw = std::min(W - 60 * s, 620 * s), gx = W / 2 - gw / 2, gy = H - 150 * s;
    if (M.kind == "mill" || M.kind == "print") {
        int n = 0; for (char c : M.hit) n += c;
        float cov = M.hit.empty() ? 0 : (float)n / M.hit.size();
        box(gx, gy, gw, 64 * s);
        viewText(TextFormat("Cut %d%% of the outline    off the line %d%% of the time", (int)(cov * 100), M.cutTime > 0 ? (int)(100 * M.offTime / M.cutTime) : 0), gx + 14 * s, gy + 10 * s, 13, txt);
        DrawRectangle((int)(gx + 14 * s), (int)(gy + 38 * s), (int)((gw - 28 * s) * cov), (int)(12 * s), acc);
        DrawRectangleLines((int)(gx + 14 * s), (int)(gy + 38 * s), (int)(gw - 28 * s), (int)(12 * s), dim);
    } else if (M.kind == "turn") {   // the drawing: the bar's profile against the line it should have
        box(gx, gy - 40 * s, gw, 104 * s);
        float px = gx + 14 * s, pw = gw - 28 * s, base = gy + 52 * s, k = 70 * s / STOCK_R;
        for (int i = 0; i < TURN_N; i++) {
            float x = px + pw * (TURN_N - 1 - i) / TURN_N, w = pw / TURN_N + 1;   // (as you see it: the chuck on the right)
            float d = M.cur[i] - M.tgt[i];
            DrawRectangle((int)x, (int)(base - M.cur[i] * k), (int)w, (int)(M.cur[i] * k), d < -0.0012f ? bad : stationTurn(i) >= 1 ? good : Color{150, 156, 166, 255});
            DrawRectangle((int)x, (int)(base - M.tgt[i] * k - 1), (int)w, 2, acc);
        }
        float tx = px + pw * (1 - (M.tz - TURN_Z0) / (TURN_Z1 - TURN_Z0));
        DrawTriangle({tx, base - M.tr * k}, {tx + 6 * s, base - M.tr * k - 12 * s}, {tx - 6 * s, base - M.tr * k - 12 * s}, Color{240, 220, 90, 255});
        viewText("The drawing", gx + 14 * s, gy - 32 * s, 12, dim);
    } else if (M.kind == "weld") {
        box(gx, gy, gw, 64 * s);
        float u = std::clamp(M.vS / (WELD_V * 2.5f), 0.0f, 1.0f);
        float lo = 0.7f / 2.5f, hi = 1.4f / 2.5f;
        float bx = gx + 14 * s, bwid = gw - 28 * s;
        DrawRectangle((int)bx, (int)(gy + 38 * s), (int)bwid, (int)(12 * s), Color{60, 64, 72, 255});
        DrawRectangle((int)(bx + bwid * lo), (int)(gy + 38 * s), (int)(bwid * (hi - lo)), (int)(12 * s), Color{60, 130, 70, 255});
        if (M.arc) DrawRectangle((int)(bx + bwid * u - 2), (int)(gy + 34 * s), 4, (int)(20 * s), Color{250, 250, 250, 255});
        const char* sp = !M.arc ? "Speed" : u < lo ? "Speed: too slow, it's burning in" : u > hi ? "Speed: too fast, the bead's thin" : "Speed: good";
        viewText(sp, gx + 14 * s, gy + 10 * s, 13, txt);
    } else if (M.kind == "fold") {
        box(gx, gy - 30 * s, gw, 94 * s);
        int b = std::min(M.bend, M.bends - 1);
        viewText(TextFormat("Bend %d of %d: to %d degrees.  This steel springs back about %d degrees.", b + 1, M.bends, (int)M.targets[b], (int)std::lround((M.spring[0] + M.spring[1] + M.spring[2]) / 3)), gx + 14 * s, gy - 22 * s, 13, txt);
        float cx = gx + gw / 2, cy = gy + 56 * s, r = 60 * s;
        float shown = M.showFor > 0 ? M.results[M.bend - 1] : M.angle, want = M.targets[b];
        DrawCircleSectorLines({cx, cy}, r, 180, 360, 24, dim);
        auto ray = [&](float deg, Color c, float len) { float a = (180 + deg) * DEG2RAD; DrawLineEx({cx, cy}, {cx + std::cos(a) * len, cy + std::sin(a) * len}, 3 * s, c); };
        ray(want, acc, r);
        ray(shown, M.showFor > 0 ? (bendScore(shown, want) > 0.7 ? good : bad) : txt, r * 0.9f);
        viewText(TextFormat("%d", (int)std::lround(shown)), cx + r + 12 * s, cy - 20 * s, 16, txt);
        if (M.presses && M.showFor <= 0) viewText("Enter: take it    hold again: bend a little more", gx + 14 * s, gy + 40 * s, 12, dim);
    } else {
        box(gx, gy - 30 * s, gw, 94 * s);
        float bx = gx + 14 * s, bwid = gw - 28 * s, y = gy + 10 * s;
        auto at = [&](float T) { return bx + bwid * std::clamp((T - 20) / 1080, 0.0f, 1.0f); };
        DrawRectangle((int)bx, (int)y, (int)bwid, (int)(16 * s), Color{60, 64, 72, 255});
        DrawRectangle((int)at(BAND_LO), (int)y, (int)(at(BAND_HI) - at(BAND_LO)), (int)(16 * s), Color{60, 140, 70, 255});
        DrawRectangle((int)at(OVERHEAT), (int)y, (int)(bx + bwid - at(OVERHEAT)), (int)(16 * s), Color{140, 50, 44, 255});
        DrawRectangle((int)at(M.T) - 2, (int)(y - 4 * s), 4, (int)(24 * s), Color{250, 250, 250, 255});
        viewText(TextFormat("%d C", (int)M.T), gx + 14 * s, gy - 22 * s, 14, M.T > OVERHEAT ? bad : M.T >= BAND_LO && M.T <= BAND_HI ? good : txt);
        float su = std::min(1.0f, M.soak / SOAK);
        DrawRectangle((int)bx, (int)(y + 30 * s), (int)(bwid * su), (int)(8 * s), su >= 1 ? good : acc);
        DrawRectangleLines((int)bx, (int)(y + 30 * s), (int)bwid, (int)(8 * s), dim);
        viewText(su >= 1 ? "Soaked: quench it now (right button or Q)" : "Soaking", bx, y + 44 * s, 12, su >= 1 ? good : dim);
    }
    const char* keys = "Enter  finish now      Esc  stop (nothing used up)";
    float kw = viewTextWidth(keys, 12);
    viewText(keys, W / 2 - kw / 2, H - 30 * s, 12, Color{200, 204, 212, 190});
}

// screenshots and measuring: GUNSMITH_MINIGAME=kind[,bot seconds (negative: play it to the end)[,error 0..1]]
void miniDebugStart() {
    static bool done = false;
    const char* env = std::getenv("GUNSMITH_MINIGAME");
    if (done || !env || perf::frameNo() < 4) return;
    done = true;
    std::string k = env, rest;
    float secs = 0, err = 0;
    if (auto c = k.find(','); c != std::string::npos) { rest = k.substr(c + 1); k = k.substr(0, c); secs = (float)std::atof(rest.c_str()); if (auto c2 = rest.find(','); c2 != std::string::npos) err = (float)std::atof(rest.c_str() + c2 + 1); }
    std::string type = career::stepStation(k);
    // a gun on the bench that needs it
    if (career::buildNeeding(CAREER, k) < 0) {
        Design d = loadPreset("blowback");
        career::GunSheet sh = career::sheetOf(d);
        bool has = false;
        for (auto& n : sh.steps) has = has || n.kind == k;
        if (!has) {
            career::StepNeed n; n.kind = k; n.parts = 2; n.hours = 0.6; n.part = k == "turn" ? "Barrel" : "Grip";
            for (auto& b : d.bodies) if ((k == "turn" && b.id == d.breech.chamber) || (k == "print" && b.id == "frame")) { n.shape.clear(); for (auto& p : b.pts) n.shape.push_back(p); }
            sh.steps.push_back(n);
        }
        CAREER.sheets["Demo pistol"] = sh;
        career::Build b; b.gun = "Demo pistol"; b.qty = 2;
        CAREER.builds.push_back(b);
    }
    // its machine, in front of you if there isn't one
    int ei = -1;
    for (int i = 0; i < (int)ME.map.ents.size(); i++) if (ME.map.ents[i].type == type) { ei = i; break; }
    if (ei < 0) {
        gmap::Entity e; e.type = type;
        gmap::V3 f = gmap::playerForward(ME.pl);
        double fl = std::hypot(f.x, f.z);
        e.pos = ME.pl.feet + gmap::V3{f.x / fl * 1.6, 0, f.z / fl * 1.6};
        e.yaw = std::atan2(-f.z, -f.x) * 180 / 3.14159265358979;
        if (const char* at = std::getenv("GUNSMITH_MINIAT")) { double x = 0, z = 0, yaw = 0; std::sscanf(at, "%lf,%lf,%lf", &x, &z, &yaw); e.pos = {x, 0, z}; e.yaw = yaw; }
        ME.map.ents.push_back(e);
        ei = (int)ME.map.ents.size() - 1;
    }
    M.botFor = secs > 0 ? secs : 0; M.botToEnd = secs < 0; M.botErr = err;
    if (!miniStart(ei)) std::printf("minigame %s: couldn't start\n", k.c_str());
}
