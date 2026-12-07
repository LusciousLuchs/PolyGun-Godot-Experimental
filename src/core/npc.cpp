// Gunsmith3D - NPC designs (see npc.hpp).
#include <array>
#include <tuple>
#include <map>
#include "npc.hpp"
#include "design.hpp"
#include "json.hpp"

#include <algorithm>
#include <cmath>

using json = nlohmann::json;
namespace {
constexpr double PI_N = 3.14159265358979323846, D2R_N = PI_N / 180;
struct M3 { double m[3][3]; };   // columns: the frame's x, y, z axes
M3 ident() { return {{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}}; }
M3 mul(const M3& A, const M3& B) {
    M3 C{};
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) { C.m[i][j] = 0; for (int k = 0; k < 3; k++) C.m[i][j] += A.m[i][k] * B.m[k][j]; }
    return C;
}
M3 rotX(double a) { double c = std::cos(a), s = std::sin(a); return {{{1, 0, 0}, {0, c, -s}, {0, s, c}}}; }
M3 rotY(double a) { double c = std::cos(a), s = std::sin(a); return {{{c, 0, s}, {0, 1, 0}, {-s, 0, c}}}; }
M3 rotZ(double a) { double c = std::cos(a), s = std::sin(a); return {{{c, -s, 0}, {s, c, 0}, {0, 0, 1}}}; }
// a bone's turn relative to its parent: bend forward about x (y toward +z), turn to its right about z (y toward -x
// seen from the front... its right), then twist about its own length
M3 local(double bend, double turn, double twist) { return mul(mul(rotZ(-turn * D2R_N), rotX(bend * D2R_N)), rotY(twist * D2R_N)); }
void col(const M3& R, int c, double out[3]) { for (int i = 0; i < 3; i++) out[i] = R.m[i][c]; }

NpcBone bone(const std::string& name, int parent, double at, double side, double len, double r0, double r1, double bend, double turn,
             const std::string& color, const std::string& shape = "capsule", bool vital = false) {
    NpcBone b; b.name = name; b.parent = parent; b.at = at; b.side = side; b.len = len; b.r0 = r0; b.r1 = r1;
    b.bend = bend; b.turn = turn; b.color = color; b.shape = shape; b.vital = vital;
    return b;
}
}  // namespace

std::vector<NpcBoneAt> npcPose(const NpcDef& n) {
    std::vector<NpcBoneAt> out(n.bones.size());
    std::vector<M3> R(n.bones.size());
    for (size_t i = 0; i < n.bones.size(); i++) {
        const NpcBone& b = n.bones[i];
        double a[3];
        M3 frame;
        if (i == 0) {   // the root: from the ground up, turned as the root is set
            frame = mul(local(n.rootBend, n.rootTurn, 0), local(b.bend, b.turn, b.twist));
            a[0] = 0; a[1] = n.rootHeight; a[2] = 0;
        } else {
            int pi = b.parent >= 0 && b.parent < (int)i ? b.parent : 0;   // (a bone listed before its parent hangs off the root)
            const NpcBoneAt& p = out[pi];
            frame = mul(R[pi], local(b.bend, b.turn, b.twist));
            double t = std::clamp(b.at, 0.0, 1.0);
            for (int k = 0; k < 3; k++) a[k] = p.a[k] + (p.b[k] - p.a[k]) * t + p.x[k] * b.side + p.z[k] * b.fwd;
        }
        R[i] = frame;
        NpcBoneAt& o = out[i];
        col(frame, 0, o.x); col(frame, 1, o.y); col(frame, 2, o.z);
        for (int k = 0; k < 3; k++) { o.a[k] = a[k]; o.b[k] = a[k] + o.y[k] * b.len; }
    }
    return out;
}

void npcAimBone(NpcDef& n, int i, const double dir[3]) {
    if (i < 0 || i >= (int)n.bones.size()) return;
    double l = std::sqrt(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
    if (l < 1e-9) return;
    double d[3] = {dir[0] / l, dir[1] / l, dir[2] / l};
    // the parent's frame (for the root: the world)
    M3 P = ident();
    NpcBone& b = n.bones[i];
    if (i != 0 && b.parent >= 0 && b.parent < i) {
        auto pose = npcPose(n);
        const NpcBoneAt& p = pose[b.parent];
        for (int r = 0; r < 3; r++) { P.m[r][0] = p.x[r]; P.m[r][1] = p.y[r]; P.m[r][2] = p.z[r]; }
    } else if (i == 0) {
        P = local(n.rootBend, n.rootTurn, 0);
    }
    // into the parent's frame: then y = (sin turn cos bend, cos turn cos bend, sin bend) from local()
    double q[3];
    for (int c = 0; c < 3; c++) q[c] = P.m[0][c] * d[0] + P.m[1][c] * d[1] + P.m[2][c] * d[2];
    b.bend = std::asin(std::clamp(q[2], -1.0, 1.0)) / D2R_N;
    b.turn = std::atan2(q[0], q[1]) / D2R_N;
}

void npcRotateBone(NpcDef& n, int i, const double axis[3], double deg) {
    if (i < 0 || i >= (int)n.bones.size()) return;
    double l = std::sqrt(axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2]);
    if (l < 1e-9 || std::fabs(deg) < 1e-12) return;
    double k[3] = {axis[0] / l, axis[1] / l, axis[2] / l}, a = deg * D2R_N, c = std::cos(a), s = std::sin(a), t = 1 - c;
    M3 Q = {{{t * k[0] * k[0] + c, t * k[0] * k[1] - s * k[2], t * k[0] * k[2] + s * k[1]},
             {t * k[0] * k[1] + s * k[2], t * k[1] * k[1] + c, t * k[1] * k[2] - s * k[0]},
             {t * k[0] * k[2] - s * k[1], t * k[1] * k[2] + s * k[0], t * k[2] * k[2] + c}}};   // (Rodrigues)
    auto pose = npcPose(n);
    NpcBone& b = n.bones[i];
    M3 F, P = ident();
    for (int r = 0; r < 3; r++) { F.m[r][0] = pose[i].x[r]; F.m[r][1] = pose[i].y[r]; F.m[r][2] = pose[i].z[r]; }
    if (i != 0 && b.parent >= 0 && b.parent < i) {
        const NpcBoneAt& p = pose[b.parent];
        for (int r = 0; r < 3; r++) { P.m[r][0] = p.x[r]; P.m[r][1] = p.y[r]; P.m[r][2] = p.z[r]; }
    } else if (i == 0) P = local(n.rootBend, n.rootTurn, 0);
    M3 Fn = mul(Q, F), L{};
    for (int r = 0; r < 3; r++) for (int cc = 0; cc < 3; cc++) { L.m[r][cc] = 0; for (int q = 0; q < 3; q++) L.m[r][cc] += P.m[q][r] * Fn.m[q][cc]; }   // P^T Fn
    // L = rotZ(-turn) rotX(bend) rotY(twist): its y column is (sin turn cos bend, cos turn cos bend, sin bend)
    double bend = std::asin(std::clamp(L.m[2][1], -1.0, 1.0)), cb = std::cos(bend);
    double turn = cb > 1e-6 ? std::atan2(L.m[0][1], L.m[1][1]) : b.turn * D2R_N;
    M3 A = mul(rotZ(-turn), rotX(bend)), T{};
    for (int r = 0; r < 3; r++) for (int cc = 0; cc < 3; cc++) { T.m[r][cc] = 0; for (int q = 0; q < 3; q++) T.m[r][cc] += A.m[q][r] * L.m[q][cc]; }   // A^T L = rotY(twist)
    b.bend = bend / D2R_N; b.turn = turn / D2R_N; b.twist = std::atan2(T.m[0][2], T.m[0][0]) / D2R_N;
}

void npcMirrorBone(NpcDef& n, int i) {
    if (i <= 0 || i >= (int)n.bones.size()) return;
    // the bone and its children (they come after it), copied with sides and turns swapped
    std::vector<int> sub{i};
    for (int k = i + 1; k < (int)n.bones.size(); k++)
        if (std::find(sub.begin(), sub.end(), n.bones[k].parent) != sub.end()) sub.push_back(k);
    std::vector<int> newIdx(n.bones.size(), -1);
    for (int k : sub) {
        NpcBone c = n.bones[k];
        if (k == i) { c.side = -c.side; c.turn = -c.turn; c.twist = -c.twist; }
        else { c.parent = newIdx[c.parent]; c.side = -c.side; c.turn = -c.turn; c.twist = -c.twist; }
        auto swapLR = [](std::string s) {
            for (auto [a, b] : {std::pair<const char*, const char*>{"left", "right"}, {"Left", "Right"}, {"(L)", "(R)"}}) {
                size_t p;
                if ((p = s.find(a)) != std::string::npos) return s.replace(p, std::string(a).size(), b);
                if ((p = s.find(b)) != std::string::npos) return s.replace(p, std::string(b).size(), a);
            }
            return s + " (other side)";
        };
        c.name = swapLR(c.name);
        newIdx[k] = (int)n.bones.size();
        n.bones.push_back(c);
    }
}

void npcRemoveBone(NpcDef& n, int i) {
    if (i <= 0 || i >= (int)n.bones.size()) return;
    std::vector<bool> gone(n.bones.size(), false);
    gone[i] = true;
    for (int k = i + 1; k < (int)n.bones.size(); k++) if (n.bones[k].parent >= 0 && gone[n.bones[k].parent]) gone[k] = true;
    std::vector<int> idx(n.bones.size(), -1);
    std::vector<NpcBone> keep;
    for (int k = 0; k < (int)n.bones.size(); k++) if (!gone[k]) { idx[k] = (int)keep.size(); keep.push_back(n.bones[k]); }
    for (auto& b : keep) if (b.parent >= 0) b.parent = idx[b.parent];
    n.bones = keep;
}

double npcHeight(const NpcDef& n) {
    double top = 0;
    auto pose = npcPose(n);
    for (size_t i = 0; i < pose.size(); i++) top = std::max({top, pose[i].a[1] + n.bones[i].r0, pose[i].b[1] + n.bones[i].r1});
    return top;
}

double npcBoneRadius(const NpcBone& b, double t) {
    double r = b.r0 + (b.r1 - b.r0) * t;
    return std::max(0.0, r * (1 + b.bulge * std::sin(3.14159265358979 * std::clamp(t, 0.0, 1.0))));
}
namespace {
double sstep(double a, double b, double x) { double t = std::clamp((x - a) / (b - a), 0.0, 1.0); return t * t * (3 - 2 * t); }
double gauss(double v) { return std::exp(-v * v); }
}  // namespace

void npcHeadPoint(const NpcBone& h, double t, double ang, double& x, double& z) {
    const double PI_ = 3.14159265358979;
    t = std::clamp(t, 0.0, 1.0);
    const double R = (h.r0 + h.r1) / 2, cx = std::sin(ang), cz = std::cos(ang);
    // a fuller egg than a ball: a round crown, the jaw narrowing to the chin
    // round at the crown, squarer at the jaw
    double u = 2 * t - 1, r = R * std::pow(std::max(0.0, 1 - u * u), t > 0.5 ? 0.5 : 0.36) * (1 + h.bulge * std::sin(PI_ * t));
    double wx = h.width * (0.87 + 0.13 * sstep(0.05, 0.5, t));   // (the jaw a little narrower than the cheekbones; 0.9.3: wider, it came to a point)
    double dz = h.depth;
    double fz = cz;
    if (cz < 0) dz *= (0.55 + 0.45 * sstep(0.1, 0.5, t)) * (1 + 0.08 * sstep(0.4, 0.7, t) * (1 - sstep(0.85, 1.0, t)));   // the skull's base tucks in above the neck, the back of the crown swells
    else fz = std::pow(cz, 0.8);   // (the face flatter than the back)
    x = cx * r * wx;
    z = fz * r * dz;
    if (cz <= 0) return;
    const double ax = x / std::max(1e-6, R * h.width);   // across the face, -1..1
    const double fade = sstep(0.0, 0.35, cz);             // (features only on the front)
    double d = 0;
    d += R * 0.085 * gauss((t - 0.12) / 0.075) * gauss(ax / 0.42);                       // the chin (0.9.3: it receded)
    d += R * 0.05 * gauss((t - 0.645) / 0.035) * gauss(ax / 0.6);                        // the brow
    d += R * 0.035 * gauss((t - 0.48) / 0.06) * gauss((std::fabs(ax) - 0.55) / 0.15);    // cheekbones
    d -= R * 0.06 * gauss((t - 0.565) / 0.05) * gauss((std::fabs(ax) - 0.33) / 0.15);    // eye sockets (0.9.3: shallower, the eyes sat deep in shadow)
    d += R * 0.045 * gauss((t - 0.594) / 0.014) * gauss((std::fabs(ax) - 0.33) / 0.11);  // the upper lids (over the top of the eye)
    d += R * 0.028 * gauss((t - 0.535) / 0.012) * gauss((std::fabs(ax) - 0.33) / 0.10);  // and the lower
    const double tip = 0.445;   // the nose: a ridge from the brow to its tip, wider at the bottom, tucked in under
    double nh = t >= tip ? R * (0.05 + 0.17 * std::pow(sstep(0.64, tip, t), 1.5)) * sstep(0.68, 0.62, t)
                         : R * 0.22 * sstep(0.365, tip, t);   // (0.9.5: a gentler underside: it caught no light, a dark smudge)
    double nw = 0.11 + 0.09 * sstep(0.6, 0.42, t);   // (0.9.3: a broader, softer bridge: it read as a sharp ridge)
    d += nh * gauss(ax / nw);
    d += R * 0.015 * gauss((t - 0.445) / 0.025) * gauss((std::fabs(ax) - 0.12) / 0.055);   // the nostrils' wings (0.9.5: smaller: they shaded like a moustache)
    d += R * 0.075 * gauss((t - 0.3) / 0.11) * gauss(ax / 0.5);     // the mouth's fullness (the face isn't flat below the nose)
    d += R * 0.03 * gauss((t - 0.37) / 0.03) * gauss(ax / 0.12);   // the groove under the nose, filled
    d += R * 0.05 * gauss((t - 0.318) / 0.022) * gauss(ax / 0.32);   // the upper lip
    d += R * 0.05 * gauss((t - 0.262) / 0.022) * gauss(ax / 0.28);   // the lower lip
    d -= R * 0.025 * gauss((t - 0.29) / 0.01) * gauss(ax / 0.34);    // where they meet
    z += d * fade;
}
double npcHeadFront(const NpcBone& h, double t, double x) {
    double lo = -1.5707963, hi = 1.5707963, px = 0, pz = 0;   // (x grows with the angle on the front half)
    for (int i = 0; i < 40; i++) {
        double m = (lo + hi) / 2;
        npcHeadPoint(h, t, m, px, pz);
        if (px < x) lo = m; else hi = m;
    }
    npcHeadPoint(h, t, (lo + hi) / 2, px, pz);
    return pz;
}

namespace {
struct EarFrame { double B[3], n[3], bd[3], up[3] = {0, 1, 0}, k = 1; };
EarFrame earFrame(const NpcBone& h, int side) {
    EarFrame f;
    const double tc = 0.49, a = side * (1.5707963 + 0.16), dA = 0.01;
    double x, z, x1, z1, x2, z2;
    npcHeadPoint(h, tc, a, x, z);
    npcHeadPoint(h, tc, a + dA, x1, z1);
    npcHeadPoint(h, tc, a - dA, x2, z2);
    double tx = x1 - x2, tz = z1 - z2, tl = std::hypot(tx, tz);
    tx /= tl; tz /= tl;
    double nx = tz, nz = -tx;                                  // (horizontal, square to the surface)
    if (nx * x + nz * z < 0) { nx = -nx; nz = -nz; }            // (out of the head)
    double bx = tx, bz = tz;
    if (bz > 0) { bx = -bx; bz = -bz; }                         // (toward the back)
    f.B[0] = x; f.B[1] = tc * h.len; f.B[2] = z;
    f.n[0] = nx; f.n[1] = 0; f.n[2] = nz;
    f.bd[0] = bx; f.bd[1] = 0; f.bd[2] = bz;
    f.k = h.len / 225.0 * 1.08;
    return f;
}
// a point of the ear: rho 0 its middle .. 1 its edge, th round it (0 back, pi/2 up), on the front sheet or the back
void earPoint(const EarFrame& f, double rho, double th, bool front, double p[3]) {
    const double k = f.k, ct = std::cos(th), st = std::sin(th);
    auto ss = [](double a, double b, double x) { double t = std::clamp((x - a) / (b - a), 0.0, 1.0); return t * t * (3 - 2 * t); };
    // the outline: a rounded C (a superellipse, fuller at the top, the lobe rounded and a little narrower), not a teardrop
    const double ex = 2.6;
    double sc = std::pow(std::pow(std::fabs(ct), ex) + std::pow(std::fabs(st), ex), -1.0 / ex);
    double ax = 15.5 * k * ct * sc * (st < 0 ? 1 - 0.18 * -st : 1 + 0.06 * st), ay = 29 * k * st * sc;
    double u = 6 * k + rho * ax, v = rho * ay;
    double flare = std::max(0.0, u + 4 * k) * 0.3 * ss(-6 * k, 2 * k, u + 4 * k);   // (the back edge stands off the head; no crease)
    double off = 1.0 * k + flare;
    if (front) {
        const double back = ss(-0.6, 0.4, ct);                 // (0 at the front edge, 1 toward the back)
        const double up = ss(-0.3, 0.6, st);
        double th_ = 1.8
                   + 4.0 * std::exp(-std::pow((rho - 0.86) / 0.1, 2)) * (0.55 + 0.45 * ss(-0.95, -0.4, st))   // the rim (helix), rolled, fading into the lobe
                   + 2.2 * std::exp(-std::pow((rho - 0.56) / 0.08, 2)) * up * (0.4 + 0.6 * back)             // the inner ridge (antihelix), round the top and back
                   - 1.6 * std::exp(-std::pow(rho / 0.42, 2))                                                // the bowl (concha), deepest in the middle
                   + 3.2 * std::exp(-std::pow((st + 0.85) / 0.28, 2)) * std::exp(-std::pow((rho - 0.62) / 0.3, 2))   // the lobe, fleshy
                   + 2.4 * std::exp(-std::pow((th - 3.1416) / 0.28, 2) - std::pow((rho - 0.7) / 0.14, 2));   // the tragus, the flap at the front
        off += std::max(0.8, th_) * k;
    }
    for (int i = 0; i < 3; i++) p[i] = f.B[i] + f.bd[i] * u + f.up[i] * v + f.n[i] * off;
}
}  // namespace
void npcEar(const NpcBone& h, int side, std::vector<float>& pos, std::vector<float>& nrm) {
    EarFrame f = earFrame(h, side);
    const int NR = 18, NT = 56;
    auto P = [&](int i, int j, bool front, double out[3]) { earPoint(f, (double)i / NR, 2 * 3.14159265358979 * j / NT, front, out); };
    auto tri = [&](const double* a, const double* b, const double* c, const double* away) {
        double e1[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, e2[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]};
        double n[3] = {e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]};
        double l = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        if (l < 1e-12) return;
        bool flip = n[0] * away[0] + n[1] * away[1] + n[2] * away[2] < 0;
        const double* q[3] = {a, flip ? c : b, flip ? b : c};
        for (auto* v : q) { pos.insert(pos.end(), {(float)v[0], (float)v[1], (float)v[2]}); }
        for (int k = 0; k < 3; k++) nrm.insert(nrm.end(), {(float)(n[0] / l * (flip ? -1 : 1)), (float)(n[1] / l * (flip ? -1 : 1)), (float)(n[2] / l * (flip ? -1 : 1))});
    };
    double out[3] = {f.n[0], f.n[1], f.n[2]}, in[3] = {-f.n[0], -f.n[1], -f.n[2]};
    for (int fr = 0; fr < 2; fr++)
        for (int i = 0; i < NR; i++)
            for (int j = 0; j < NT; j++) {
                double a[3], b[3], c[3], d[3];
                P(i, j, fr == 0, a); P(i + 1, j, fr == 0, b); P(i + 1, j + 1, fr == 0, c); P(i, j + 1, fr == 0, d);
                tri(a, b, c, fr == 0 ? out : in); tri(a, c, d, fr == 0 ? out : in);
            }
    for (int j = 0; j < NT; j++) {   // the edge: front to back all round
        double a[3], b[3], c[3], d[3];
        P(NR, j, true, a); P(NR, j + 1, true, b); P(NR, j + 1, false, c); P(NR, j, false, d);
        double th = 2 * 3.14159265358979 * (j + 0.5) / NT;
        double rad[3] = {f.bd[0] * std::cos(th) + f.up[0] * std::sin(th), f.bd[1] * std::cos(th) + f.up[1] * std::sin(th), f.bd[2] * std::cos(th) + f.up[2] * std::sin(th)};
        tri(a, b, c, rad); tri(a, c, d, rad);
    }
    // (smooth the normals: average each position's from all its triangles)
    std::map<std::tuple<long, long, long>, std::array<double, 3>> acc;
    auto key = [&](size_t i) { return std::make_tuple(std::lround(pos[i] * 1000), std::lround(pos[i + 1] * 1000), std::lround(pos[i + 2] * 1000)); };
    for (size_t i = 0; i < pos.size(); i += 3) { auto& s = acc[key(i)]; s[0] += nrm[i]; s[1] += nrm[i + 1]; s[2] += nrm[i + 2]; }
    for (size_t i = 0; i < pos.size(); i += 3) {
        auto& s = acc[key(i)];
        double l = std::sqrt(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]);
        double dot = (s[0] * nrm[i] + s[1] * nrm[i + 1] + s[2] * nrm[i + 2]) / std::max(1e-9, l);
        if (l > 1e-9 && dot > 0.5) { nrm[i] = (float)(s[0] / l); nrm[i + 1] = (float)(s[1] / l); nrm[i + 2] = (float)(s[2] / l); }   // (not across the sharp edge)
    }
}
void npcEarTop(const NpcBone& h, int side, double out, double& x, double& y, double& z) {
    EarFrame f = earFrame(h, side);
    double p[3];
    earPoint(f, 0.92, 1.5707963 + 0.35, false, p);   // (the top, a little toward the front, where it joins the head)
    x = p[0] + f.n[0] * out; y = p[1] + 2.5 * f.k; z = p[2] + f.n[2] * out;
}

double npcBoneReach(const NpcBone& b) {
    double r = 0;
    for (int k = 0; k <= 8; k++) r = std::max(r, npcBoneRadius(b, k / 8.0));
    return r * std::max(b.width, b.depth);
}

#include "builtin_npcs.inc"   // the owner's own NPCs (assets/npcs, embedded by tools/embed_npcs.py)

const std::vector<std::pair<std::string, std::string>>& npcPresets() {
    static std::vector<std::pair<std::string, std::string>> v;
    if (v.empty()) {
        for (auto& [file, text] : BUILTIN_NPCS) {   // the built-in designs first, by their own names
            NpcDef n;
            if (npcFromJson(text, n)) v.push_back({"builtin:" + file, n.name.empty() ? file : n.name});
        }
        v.insert(v.end(), {{"human", "Human"}, {"hound", "Hound (four legs)"}, {"crawler", "Crawler (six legs)"}, {"blank", "Blank (one bone)"}});
    }
    return v;
}

NpcDef npcPreset(const std::string& key) {
    NpcDef n;
    if (key.rfind("builtin:", 0) == 0)
        for (auto& [file, text] : BUILTIN_NPCS)
            if ("builtin:" + file == key && npcFromJson(text, n)) return n;
    const std::string skin = "#c8a088", cloth = "#4f5d52", dark = "#30353b";
    if (key == "hound") {   // the body lies forward; legs hang from its ends
        n.name = "Hound"; n.rootHeight = 560; n.rootBend = 90; n.health = 60; n.speed = 6; n.damage = 15; n.reach = 1.2;
        n.bones = {
            bone("Body", -1, 0, 0, 620, 120, 105, 0, 0, "#6b5a48"),
            bone("Neck", 0, 1, 0, 200, 70, 60, -45, 0, "#6b5a48"),
            bone("Head", 1, 1, 0, 230, 75, 45, 55, 0, "#5e4f40", "capsule", true),
            bone("Tail", 0, 0, 0, 300, 25, 10, 160, 0, "#5e4f40"),
            bone("Front leg (left)", 0, 0.9, -70, 300, 45, 35, 90, 0, "#6b5a48"),
            bone("Front shin (left)", 4, 1, 0, 260, 32, 25, -10, 0, "#5e4f40"),
            bone("Hind leg (left)", 0, 0.08, -70, 320, 55, 40, 90, 0, "#6b5a48"),
            bone("Hind shin (left)", 6, 1, 0, 250, 35, 25, 20, 0, "#5e4f40"),
        };
        npcMirrorBone(n, 4); npcMirrorBone(n, 6);
        return n;
    }
    if (key == "crawler") {   // something that isn't from here: a low body, six jointed legs, a long head
        n.name = "Crawler"; n.rootHeight = 420; n.rootBend = 90; n.health = 150; n.speed = 2.5; n.damage = 30; n.reach = 1.8; n.sight = 20;
        n.bones = {
            bone("Body", -1, 0, 0, 700, 150, 120, 0, 0, "#3c4a3a"),
            bone("Head", 0, 1, 0, 380, 90, 30, 15, 0, "#4f6a3f", "capsule", true),
            bone("Core", 0, 0.5, 0, 60, 70, 70, -90, 0, "#c0e060", "ball", true),
        };
        for (double at : {0.85, 0.5, 0.15}) {
            int l = (int)n.bones.size();
            n.bones.push_back(bone("Leg (left)", 0, at, -110, 420, 45, 35, 35, 0, "#3c4a3a"));
            n.bones.push_back(bone("Claw (left)", l, 1, 0, 200, 30, 8, 35, 0, "#2a3328"));
            npcMirrorBone(n, l);
        }
        n.bones[0].armor = 0.5;
        return n;
    }
    if (key == "blank") { n.name = "New NPC"; n.bones = {bone("Body", -1, 0, 0, 400, 80, 80, 0, 0, "#8a8f98")}; return n; }
    // a person standing: hips up through the chest to the head, arms down, legs down. Shaped: a flattened chest
    // wider at the shoulders, an egg of a head, muscles that swell, flat hands, boots that thin to the toe.
    auto look = [](NpcBone b, double width, double depth, double bulge) { b.width = width; b.depth = depth; b.bulge = bulge; return b; };
    const std::string trousers = "#3a3f36", boots = "#26231f", shirt = cloth;
    n.name = "Human";
    n.bones = {
        look(bone("Pelvis", -1, 0, 0, 150, 115, 125, 0, 0, trousers, "box"), 1.3, 0.78, 0),
        look(bone("Chest", 0, 1, 0, 330, 118, 150, 0, 0, shirt, "box"), 1.18, 0.66, 0.1),
        look(bone("Neck", 1, 1, 0, 95, 46, 42, 0, 0, skin, "cylinder"), 1, 1, 0),
        look(bone("Head", 2, 1, 0, 225, 92, 92, 4, 0, skin, "ball", true), 0.84, 1, 0.05),
        look(bone("Upper arm (left)", 1, 0.9, -205, 300, 50, 41, 0, 172, shirt), 1, 1, 0.16),
        look(bone("Forearm (left)", 4, 1, 0, 265, 41, 30, 12, 0, skin), 1, 0.9, 0.14),
        look(bone("Hand (left)", 5, 1, 0, 95, 31, 26, 0, 0, skin, "box"), 1.05, 0.45, 0.1),
        look(bone("Thigh (left)", 0, 0, -100, 450, 80, 54, 0, 178, trousers), 1, 1, 0.1),
        look(bone("Shin (left)", 7, 1, 0, 430, 53, 38, -4, 0, trousers), 1, 1, 0.2),
        look(bone("Foot (left)", 8, 1, 0, 235, 46, 40, 90, 0, boots, "wedge"), 0.85, 1.0, 0),
    };
    npcMirrorBone(n, 4); npcMirrorBone(n, 7);
    n.rootHeight = 920;
    return n;
}

std::string npcToJson(const NpcDef& n) {
    json o;
    o["gunsmithNpc"] = 1;
    o["name"] = n.name;
    o["root"] = {{"height", n.rootHeight}, {"bend", n.rootBend}, {"turn", n.rootTurn}};
    json B = json::array();
    for (auto& b : n.bones)
        B.push_back({{"name", b.name}, {"parent", b.parent}, {"at", b.at}, {"side", b.side}, {"len", b.len}, {"r0", b.r0}, {"r1", b.r1},
                     {"bend", b.bend}, {"turn", b.turn}, {"twist", b.twist}, {"shape", b.shape}, {"color", b.color}, {"vital", b.vital}, {"armor", b.armor}});
    for (size_t i = 0; i < n.bones.size(); i++) {   // (the newer looks only when used, so older games read the file the same)
        const NpcBone& b = n.bones[i];
        if (b.width != 1) B[i]["width"] = b.width;
        if (b.depth != 1) B[i]["depth"] = b.depth;
        if (b.bulge != 0) B[i]["bulge"] = b.bulge;
        if (!b.texture.empty()) { B[i]["texture"] = b.texture; B[i]["texScale"] = b.texScale; }
        if (b.fwd != 0) B[i]["fwd"] = b.fwd;
        if (b.gen) B[i]["gen"] = true;
        if (b.body) B[i]["body"] = true;
    }
    o["bones"] = B;
    o["fight"] = {{"health", n.health}, {"speed", n.speed}, {"attack", n.attack}, {"damage", n.damage}, {"reach", n.reach},
                  {"gun", n.gun}, {"sight", n.sight}, {"behaviour", n.behaviour}, {"team", n.team}};
    if (n.armorBar > 0) o["fight"]["armor"] = n.armorBar;
    if (!n.model.empty()) o["model"] = n.model;
    if (n.look.on) {
        const CharLook& L = n.look;
        o["look"] = {{"body", L.body}, {"height", L.height}, {"build", L.build}, {"skin", L.skin}, {"eyes", L.eyes}, {"hair", L.hair},
                     {"hairColor", L.hairColor}, {"top", L.top}, {"topColor", L.topColor}, {"pants", L.pants}, {"pantsColor", L.pantsColor},
                     {"shoes", L.shoes}, {"belt", L.belt}, {"hat", L.hat}, {"headphones", L.headphones}, {"glasses", L.glasses},
                     {"beltColor", L.beltColor}, {"hatColor", L.hatColor}, {"headphonesColor", L.headphonesColor}, {"glassesColor", L.glassesColor}};
        const CharLook d;
        if (L.feet != d.feet) o["look"]["feet"] = L.feet;
        if (L.hatStyle != d.hatStyle) o["look"]["hatStyle"] = L.hatStyle;
        if (L.glassesStyle != d.glassesStyle) o["look"]["glassesStyle"] = L.glassesStyle;
        if (!L.lensColor.empty()) o["look"]["lensColor"] = L.lensColor;
    }
    return o.dump(1);
}

bool npcFromJson(const std::string& text, NpcDef& out, std::string* err) {
    json o = json::parse(text, nullptr, false);
    if (o.is_discarded() || !o.is_object() || !o.contains("bones") || !o["bones"].is_array()) { if (err) *err = "not an NPC file"; return false; }
    auto num = [](const json& j, const char* k, double d) { return j.contains(k) && j[k].is_number() ? j[k].get<double>() : d; };
    auto str = [](const json& j, const char* k, const std::string& d) { return j.contains(k) && j[k].is_string() ? j[k].get<std::string>() : d; };
    NpcDef n;
    n.name = str(o, "name", "NPC");
    if (o.contains("root") && o["root"].is_object()) { auto& r = o["root"]; n.rootHeight = num(r, "height", 950); n.rootBend = num(r, "bend", 0); n.rootTurn = num(r, "turn", 0); }
    for (auto& jb : o["bones"]) {
        if (!jb.is_object()) continue;
        NpcBone b;
        b.name = str(jb, "name", "Bone"); b.parent = (int)num(jb, "parent", -1); b.at = num(jb, "at", 1); b.side = num(jb, "side", 0);
        b.len = std::max(1.0, num(jb, "len", 200)); b.r0 = std::max(0.5, num(jb, "r0", 40)); b.r1 = std::max(0.5, num(jb, "r1", 35));
        b.bend = num(jb, "bend", 0); b.turn = num(jb, "turn", 0); b.twist = num(jb, "twist", 0);
        b.shape = str(jb, "shape", "capsule"); b.color = str(jb, "color", "#8a8f98");
        b.vital = jb.contains("vital") && jb["vital"].is_boolean() && jb["vital"].get<bool>(); b.armor = std::clamp(num(jb, "armor", 0), 0.0, 1.0);
        b.width = std::clamp(num(jb, "width", 1), 0.05, 10.0); b.depth = std::clamp(num(jb, "depth", 1), 0.05, 10.0);
        b.bulge = std::clamp(num(jb, "bulge", 0), -0.9, 3.0);
        b.texture = str(jb, "texture", ""); b.texScale = std::clamp(num(jb, "texScale", 150), 1.0, 5000.0);
        if (!ownFinishColour(b.texture).empty() && (b.color == "#ffffff" || b.color == "#FFFFFF")) b.color = ownFinishColour(b.texture);
        b.fwd = num(jb, "fwd", 0);
        b.gen = jb.contains("gen") && jb["gen"].is_boolean() && jb["gen"].get<bool>();
        b.body = jb.contains("body") && jb["body"].is_boolean() && jb["body"].get<bool>();
        n.bones.push_back(b);
    }
    if (n.bones.empty()) { if (err) *err = "it has no bones"; return false; }
    n.bones[0].parent = -1;
    for (size_t i = 1; i < n.bones.size(); i++) if (n.bones[i].parent < 0 || n.bones[i].parent >= (int)i) n.bones[i].parent = 0;
    if (o.contains("fight") && o["fight"].is_object()) {
        auto& f = o["fight"];
        n.health = num(f, "health", 100); n.speed = num(f, "speed", 1.4); n.attack = str(f, "attack", "melee"); n.damage = num(f, "damage", 20);
        n.reach = num(f, "reach", 1.5); n.gun = str(f, "gun", ""); n.sight = num(f, "sight", 30); n.behaviour = str(f, "behaviour", "chase"); n.team = (int)num(f, "team", 1);
        n.armorBar = std::max(0.0, num(f, "armor", 0));
    }
    if (o.contains("look") && o["look"].is_object()) {
        auto& j = o["look"];
        CharLook& L = n.look;
        const CharLook d;
        auto flag = [&](const char* k, bool def) { return j.contains(k) && j[k].is_boolean() ? j[k].get<bool>() : def; };
        L.on = true;
        L.body = str(j, "body", d.body); L.height = std::clamp(num(j, "height", 1), 0.85, 1.15); L.build = std::clamp(num(j, "build", 1), 0.8, 1.3);
        L.skin = str(j, "skin", d.skin); L.eyes = str(j, "eyes", d.eyes); L.hair = str(j, "hair", d.hair); L.hairColor = str(j, "hairColor", d.hairColor);
        L.top = str(j, "top", d.top); L.topColor = str(j, "topColor", d.topColor); L.pants = str(j, "pants", d.pants); L.pantsColor = str(j, "pantsColor", d.pantsColor);
        L.shoes = str(j, "shoes", d.shoes);
        L.belt = flag("belt", d.belt); L.hat = flag("hat", d.hat); L.headphones = flag("headphones", d.headphones); L.glasses = flag("glasses", d.glasses);
        L.beltColor = str(j, "beltColor", d.beltColor); L.hatColor = str(j, "hatColor", d.hatColor);
        L.headphonesColor = str(j, "headphonesColor", d.headphonesColor); L.glassesColor = str(j, "glassesColor", d.glassesColor);
        L.feet = str(j, "feet", d.feet); L.hatStyle = str(j, "hatStyle", d.hatStyle);
        L.glassesStyle = str(j, "glassesStyle", d.glassesStyle); L.lensColor = str(j, "lensColor", "");
    }
    n.model = str(o, "model", "");
    out = n;
    return true;
}

std::string npcLensColor(const CharLook& L) {
    const std::string& c = L.lensColor;
    if (c == "clear") return "#dce8f040";
    if (!c.empty()) return c;
    const std::string& st = L.glassesStyle;
    if (st == "aviator") return "#4b5646";
    if (st == "shooting") return "#e8b41cb8";   // (yellow, see-through: they brighten the target)
    if (st == "square" || st == "safety") return "#dce8f040";
    return L.glassesColor;
}

bool npcCoreBone(const std::string& name) {
    static std::vector<std::string> core;
    if (core.empty()) for (auto& b : npcPreset("human").bones) core.push_back(b.name);
    return std::find(core.begin(), core.end(), name) != core.end();
}

// ---------------------------------------------------------------- the character maker
static const double HAND_TWIST = -90, CURL = 3.2, THUMB_CURL = 1.6, THUMB_TURN = 12;   // (a loose, relaxed hand)   // the palm toward the thigh, the fingers a little curled
NpcDef characterFromLook(const CharLook& L, const NpcDef* keep) {
    NpcDef n = npcPreset("human");
    n.look = L; n.look.on = true;
    const bool fem = L.body == "female";
    const double H = std::clamp(L.height, 0.85, 1.15), B = std::clamp(L.build, 0.8, 1.3);
    auto find = [&](const char* nm) { for (int i = 0; i < (int)n.bones.size(); i++) if (n.bones[i].name == nm) return i; return -1; };
    // the body: the human's bones, sized and coloured
    for (auto& b : n.bones) {
        b.len *= H; b.side *= H;
        double rk = B * (fem ? 0.9 : 1.0);
        b.r0 *= rk; b.r1 *= rk;
        b.vital = false; b.armor = 0;
    }
    n.rootHeight *= H;
    auto I = [&](const char* nm) -> NpcBone& { return n.bones[find(nm)]; };
    I("Head").vital = true;   // (where a hit hurts most, as for any NPC)
    I("Neck").color = I("Head").color = L.skin;
    I("Neck").r0 *= 1.22; I("Neck").r1 *= 1.18; I("Neck").len *= 0.8;   // (a neck as thick and short as a real one: a thin one reads as a stalk)
    I("Chest").color = L.topColor;
    I("Pelvis").color = L.pantsColor;
    if (fem) {
        I("Chest").r0 *= 0.95; I("Chest").r1 *= 0.86; I("Chest").width = 1.12;
        I("Pelvis").r0 *= 1.06; I("Pelvis").r1 *= 1.1; I("Pelvis").width = 1.38;
        I("Head").r0 *= 0.95; I("Head").r1 *= 0.95; I("Head").len *= 0.96;
        I("Neck").r0 *= 0.85; I("Neck").r1 *= 0.85;
    }
    for (const char* sd : {"left", "right"}) {
        std::string s = std::string("(") + sd + ")";
        auto& ua = I(("Upper arm " + s).c_str()); auto& fa = I(("Forearm " + s).c_str()); auto& hd = I(("Hand " + s).c_str());
        auto& th = I(("Thigh " + s).c_str()); auto& sh = I(("Shin " + s).c_str()); auto& ft = I(("Foot " + s).c_str());
        if (fem) { ua.side *= 0.9; th.side *= 1.05; }
        // (0.9.7) the arms hang beside the body, a little out, so the hands are by the thighs (they angled in 8
        // degrees and the forearms went through the hips); the elbows soft, the palms toward the legs
        ua.turn = (std::string(sd) == "left" ? 1 : -1) * 184.5;
        fa.bend = 9;
        const bool sleeves = L.top != "tshirt" && L.top != "tank";   // (long sleeves, and every jacket)
        ua.color = L.top == "tank" ? L.skin : L.topColor;
        fa.color = sleeves ? L.topColor : L.skin;
        hd.color = L.skin;
        const std::string& legs = L.top == "coveralls" ? L.topColor : L.pantsColor;   // (coveralls: one piece, top to ankles)
        th.color = legs;
        sh.color = L.pants == "shorts" && L.top != "coveralls" ? L.skin : legs;
        if (L.feet != "shoes") sh.color = L.shoes;   // (boots over the shin)
        ft.color = L.shoes;
        if (L.feet == "wellies") { ft.r0 *= 1.14; ft.r1 *= 1.12; ft.width *= 1.08; }   // (rubber boots: rounder and bigger than shoes)
        if (L.feet == "boots") { ft.r0 *= 1.08; ft.r1 *= 1.06; }
        fa.r0 *= 1.12; fa.r1 *= 1.05;   // (fuller forearms: they read as sticks)
        hd.len = 88 * H;   // the palm: the fingers carry on from its end
        hd.twist = (std::string(sd) == "left" ? 1 : -1) * HAND_TWIST;   // the palm toward the thigh
    }
    for (auto& b : n.bones) {
        b.gen = true;
        // the torso, neck, arms and legs are one continuous skin over these bones (drawn by the app), not pieces
        for (const char* nm : {"Pelvis", "Chest", "Neck", "Head", "Upper arm", "Forearm", "Thigh", "Shin"})
            if (b.name.rfind(nm, 0) == 0) b.body = true;
    }
    // more pieces: hang one off a bone by name
    auto add = [&](const char* parent, NpcBone b) { b.parent = find(parent); b.gen = true; n.bones.push_back(b); return (int)n.bones.size() - 1; };
    auto piece = [&](const char* name, double at, double side, double fwd, double len, double r0, double r1, double bend, double turn,
                     const std::string& color, const char* shape, double width = 1, double depth = 1) {
        NpcBone b; b.name = name; b.at = at; b.side = side * H; b.fwd = fwd * H; b.len = len * H; b.r0 = r0 * H; b.r1 = r1 * H;
        b.bend = bend; b.turn = turn; b.color = color; b.shape = shape; b.width = width; b.depth = depth;
        return b;
    };
    const NpcBone& head = I("Head");
    const double hr = (head.r0 + head.r1) / 2 / H;   // the head's radius (before height), front to back
    const double hw = hr * head.width;               // ...and side to side
    // the face: eyes (white, then the coloured middle), a nose (narrow at the bridge, wide at the bottom), a mouth;
    // each on the head's surface: how far its front is from its middle line at t along it (before height)
    // (the head itself is sculpted: jaw, chin, cheekbones, brow, eye sockets, nose and lips; drawn by the app with
    // the one-piece body, npcHeadPoint)
    auto front = [&](double t, double across) { return npcHeadFront(head, t, across * H) / H; };
    for (int s : {-1, 1}) {   // eyes set into their sockets
        double x = s * 0.33 * hw;
        // (0.9.3: the white brighter and showing more, the iris a flat disc on its front, a dark pupil in it; they were
        // small blue balls deep in shadow)
        int e = add("Head", piece(s < 0 ? "Eye (left)" : "Eye (right)", 0.565, x, front(0.565, x) - 9.2, 12, 9.6, 9.6, 90, 0, "#efebe4", "ball"));   // (0.9.5: deeper: they bulged)
        NpcBone iris = piece(s < 0 ? "Iris (left)" : "Iris (right)", 1 - 2.6 / 12, 0, 0, 3.2, 4.8, 4.8, 0, 0, L.eyes, "ball");
        iris.parent = e; iris.gen = true; n.bones.push_back(iris);
        int ii = (int)n.bones.size() - 1;
        NpcBone pupil = piece(s < 0 ? "Pupil (left)" : "Pupil (right)", 0.55, 0, 0, 2.2, 2.5, 2.5, 0, 0, "#141414", "ball");
        pupil.parent = ii; pupil.gen = true; n.bones.push_back(pupil);
    }
    // (ears: part of the sculpted head, drawn by the app with it: npcEar. 0.9.3: they were flat pills)
    // (a woman's chest is shaped in the one-piece body: drawCharacterBody in the app)
    // (sleeves, shorts and a tank top are colours on the one-piece body: see drawCharacterBody in the app)
    // fingers: three pieces each, from the end of the palm, a little curled; the thumb from the side of the palm
    for (const char* sd : {"left", "right"}) {
        std::string hn = std::string("Hand (") + sd + ")";
        const double sg = std::string(sd) == "left" ? 1 : -1;   // (which way across the palm is the thumb's side)
        const char* names[4] = {"Index", "Middle", "Ring", "Little"};
        const double lens[4][3] = {{40, 24, 20}, {44, 28, 21}, {41, 27, 20}, {32, 20, 18}};
        const double across[4] = {21, 7, -7, -20};
        for (int f = 0; f < 4; f++) {
            int prev = find(hn.c_str());
            double r = f == 3 ? 7.5 : 8.5;
            for (int k = 0; k < 3; k++) {
                NpcBone b = piece((std::string(names[f]) + " " + std::to_string(k + 1) + " (" + sd + ")").c_str(), k == 0 ? 1 : 1, k == 0 ? sg * across[f] : 0, 0,
                                  lens[f][k], r - k * 0.9, r - (k + 1) * 0.9, CURL * (k == 0 ? 12 : 18), 0, L.skin, "cylinder");
                b.parent = prev; b.gen = true; n.bones.push_back(b);
                prev = (int)n.bones.size() - 1;
            }
        }
        int prev = find(hn.c_str());
        const double tl[3] = {36, 30, 24};
        for (int k = 0; k < 3; k++) {
            NpcBone b = piece((std::string("Thumb ") + std::to_string(k + 1) + " (" + sd + ")").c_str(), k == 0 ? 0.25 : 1, k == 0 ? sg * 27 : 0, k == 0 ? 6 : 0,
                              tl[k], 10 - k * 1.1, 9 - k * 1.1, THUMB_CURL * (k == 0 ? 20 : 10), k == 0 ? sg * THUMB_TURN : 0, L.skin, "cylinder");
            b.parent = prev; b.gen = true; n.bones.push_back(b);
            prev = (int)n.bones.size() - 1;
        }
    }
    // hair
    const std::string& hc = L.hairColor;
    if (L.hair != "none") {
        double grow = L.hair == "buzz" ? 3 : 8;
        (void)grow;   // (the hair on the head is a shell over the sculpted head, drawn by the app; these are what hangs from it)
        // (long hair hangs from the head's shell down the back: drawn by the app with it)
        if (L.hair == "ponytail") add("Head", piece("Ponytail", 0.68, 0, -hr * 0.95, 190, 22, 12, 150, 0, hc, "capsule"));
        if (L.hair == "bun") add("Head", piece("Bun", 0.86, 0, -hr * 0.8, 70, 34, 34, -50, 0, hc, "ball"));
    }
    // extras
    if (L.belt && (L.top == "tshirt" || L.top == "tank" || L.top == "longsleeve")) {   // (0.9.6: under a jacket or coveralls it doesn't show)
        const NpcBone& pv = I("Pelvis");
        // hugging the body at the waist: its thickness there, a little out (the body is a rounded square across)
        double rw = npcBoneRadius(pv, 0.72) / H;
        add("Pelvis", piece("Belt", 0.66, 0, 0, 30, rw * 1.04 + 2, rw * 1.04 + 2, 0, 0, L.beltColor, "cylinder", pv.width, pv.depth));
        add("Pelvis", piece("Buckle", 0.76, 0, rw * pv.depth * 1.04 + 1, 6, 14, 14, 90, 0, "#b8a46a", "box", 1.3, 1));
    }
    if (L.hat && L.hatStyle == "beanie") {   // a knitted beanie: snug over the crown, a folded cuff round the brow
        add("Head", piece("Beanie", 0.5, 0, -hr * 0.06, head.len / H * 0.62, hr + 9, hr + 6, -6, 0, L.hatColor, "ball", head.width * 1.03, 1.0));
        add("Head", piece("Beanie cuff", 0.6, 0, -hr * 0.05, 26, hr + 10, hr + 10, -6, 0, L.hatColor, "cylinder", head.width * 1.03, 1.0));
    } else if (L.hat) {
        add("Head", piece("Cap", 0.3, 0, -hr * 0.12, head.len / H * 0.78, hr + 14, hr + 14, 0, 0, L.hatColor, "ball", head.width * 1.04, 1.0));
        add("Head", piece("Cap brim", 0.62, 0, hr * 0.78, 70, 62, 52, 98, 0, L.hatColor, "box", 1.45, 0.1));
    }
    if (L.headphones) {   // ear defenders: tall oval cups with a soft cushion against the head, a wide padded band over the top
        const double Lh = head.len / H, yc = 0.47 * Lh;   // (before height: piece() scales)
        const double hairW = L.hair == "none" ? hw : (hr + 10) * head.width * 1.04;
        for (int s : {-1, 1}) {
            add("Head", piece(s < 0 ? "Ear cushion (left)" : "Ear cushion (right)", yc / Lh, s * (hw - 8), -6, 16, 33, 33, 0, s * 90, "#1d1f22", "cylinder", 1.3, 1));
            add("Head", piece(s < 0 ? "Ear cup (left)" : "Ear cup (right)", yc / Lh, s * (hw + 6), -6, 26, 37, 34, 0, s * 90, L.headphonesColor, "capsule", 1.3, 1));
        }
        // the band: a half-ellipse from the top of one cup, over the hair, down into the other, as a chain of pieces
        // each turned a little more than the last
        const double a = std::max(hw + 20, hairW + 10), y0 = yc + 28, top = L.hair == "none" ? Lh + 12 : 0.14 * Lh + Lh * 0.9 + 8 + 16;
        const double bb = std::max(40.0, top - y0);
        const int N = 22;   // (short pieces, square-ended: the band bends smoothly, no lumps)
        std::vector<std::pair<double, double>> P;
        for (int k = 0; k <= N; k++) { double th = 3.14159265358979 * (1 - (double)k / N); P.push_back({a * std::cos(th), y0 + bb * std::sin(th)}); }
        double prevAng = 0; int prev = -1;
        for (int k = 0; k < N; k++) {
            double dx = P[k + 1].first - P[k].first, dy = P[k + 1].second - P[k].second;
            double ang = std::atan2(dx, dy) * 57.2957795;   // from straight up toward the right
            NpcBone seg = piece("Headband", k == 0 ? y0 / Lh : 1, k == 0 ? P[0].first : 0, k == 0 ? -2 : 0, std::hypot(dx, dy), 7, 7, 0, k == 0 ? ang : ang - prevAng,
                                L.headphonesColor, "box", 1, 3.0);
            seg.parent = k == 0 ? find("Head") : prev; seg.gen = true;
            n.bones.push_back(seg);
            prev = (int)n.bones.size() - 1; prevAng = ang;
        }
    }
    if (L.glasses) {   // glasses (0.9.6: styles): lenses in front of the eyes, a bridge, and arms back along the head to the ears
        const std::string& st = L.glassesStyle;
        const std::string lens = npcLensColor(L);
        const bool wrap = st == "shooting" || st == "safety";
        // a piece from p to q, given in the head's frame (x right, y up from the head's start, z forward; before height)
        // (for a box: `w` is its size across the way it runs (up, for one running sideways), `dpt` its thickness)
        auto between = [&](const char* name, double x0, double y0, double z0, double x1, double y1, double z1, double r, const char* shape, double w, double dpt,
                           const std::string& col) {
            double dx = x1 - x0, dy = y1 - y0, dz = z1 - z0, l = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (l < 1e-6) return;
            double bend = std::asin(std::clamp(dz / l, -1.0, 1.0)) * 57.2957795, turn = std::atan2(dx, dy) * 57.2957795;
            add("Head", piece(name, y0 / (head.len / H), x0, z0, l, r, r, bend, turn, col, shape, w, dpt));
        };
        const std::string& fc = L.glassesColor;
        // (0.9.3: the lenses round the eyes where they are now, clear of the face; the arms along the side of the head,
        // just off it, to rest on the tops of the ears; they went into them)
        const double Lh = head.len / H, ex = 0.33 * hw;
        double lw = std::clamp(ex - 6, 12.0, 22.0), lh = lw / 1.15, y = 0.567 * Lh;   // lens half-width, half-height, its middle's height
        if (st == "aviator") { lw *= 1.12; lh = lw * 0.9; y -= 3; }
        if (st == "square") { lw *= 1.06; lh = lw * 0.66; }
        if (wrap) { lw *= 1.05; lh = lw * (st == "safety" ? 1.0 : 0.92); y -= 1; }
        double zl = 0;
        for (double tt : {0.54, 0.567, 0.6}) for (int q = 0; q <= 8; q++) zl = std::max(zl, front(tt, ex - lw + 2 * lw * q / 8.0));
        zl += 3;   // (in front of the brow and cheeks behind the lenses; 0.9.5: not the nose's tip, the bridge rests on the nose)
        double armX = ex + lw, armZ = zl;   // where each arm leaves the front
        if (!wrap) {
            for (int s : {-1, 1}) {
                const char* ln = s < 0 ? "Lens (left)" : "Lens (right)";
                const double cx = s * ex;
                if (st == "sun") {   // round and dark: a short wide cylinder facing forward (as before 0.9.6)
                    add("Head", piece(ln, y / Lh, cx, zl - 2, 4, lw / 1.15, lw / 1.15, 90, 0, lens, "cylinder", 1.15, 1));
                    continue;
                }
                // the lens: a thin plate (an oval for aviators, a rounded oblong for square frames), then a rim round it
                if (st == "square") add("Head", piece(ln, y / Lh, cx, zl - 1, 2, lh * 0.92, lh * 0.92, 90, 0, lens, "box", lw / lh, 1));
                else add("Head", piece(ln, (y - 1.5) / Lh, cx, zl - 1, 2, lh, lh, 90, 0, lens, "cylinder", lw / lh, 1));
                const int NR = 18;
                std::vector<std::array<double, 2>> P;
                for (int q = 0; q <= NR; q++) {
                    double th = 2 * 3.14159265358979 * q / NR, c = std::cos(th), sn = std::sin(th);
                    double px, py;
                    if (st == "square") {   // a superellipse: nearly square corners, softened
                        px = (c < 0 ? -1 : 1) * std::pow(std::fabs(c), 0.35) * lw; py = (sn < 0 ? -1 : 1) * std::pow(std::fabs(sn), 0.35) * lh;
                    } else {   // the aviator's teardrop: fuller low and to the outside
                        px = c * lw; py = sn * lh;
                        if (sn < 0) { py *= 1.12; px += s * 0.12 * lw * -sn * (c * s > 0 ? 1 : 0.3); }
                        py -= 1.5;
                    }
                    P.push_back({cx + px, y + py});
                }
                const double rr = st == "square" ? 2.1 : 1.2;
                for (int q = 0; q < NR; q++)
                    between(s < 0 ? "Glasses rim (left)" : "Glasses rim (right)", P[q][0], P[q][1], zl, P[q + 1][0], P[q + 1][1], zl, rr, "cylinder", 1, 1, fc);
            }
            {   // the bridge: over the nose at its height, from lens to lens
                double zb = std::max(zl, front((y + 6) / Lh, 0) + 2.5);
                const double br = st == "square" ? 2.1 : st == "aviator" ? 1.3 : 2.4;
                between("Glasses bridge (left)", -(ex - lw) - 3, y + 6, zl, 0, y + 6, zb, br, "cylinder", 1, 1, fc);
                between("Glasses bridge (right)", 0, y + 6, zb, (ex - lw) + 3, y + 6, zl, br, "cylinder", 1, 1, fc);
                if (st == "aviator")   // and the brow bar straight across the tops
                    between("Glasses brow bar", -(ex - lw * 0.55), y + lh - 1, zl + 0.5, ex - lw * 0.55, y + lh - 1, zl + 0.5, 1.1, "cylinder", 1, 1, fc);
            }
        } else {   // one wrap-round lens across both eyes, clear of the face, curving back toward the temples
            const double X = ex + lw + 5;
            auto faceZ = [&](double x) { double z = -1e9; for (double tt : {0.53, 0.567, 0.6, 0.63}) z = std::max(z, front(tt, x)); return z; };
            const double zEdge = faceZ(X) + 4, zMid = zl + 1.5;
            const double kc = (zMid - zEdge) / (X * X);
            const int NW = 12;
            std::vector<std::array<double, 2>> W;   // x, z along the lens
            for (int q = 0; q <= NW; q++) {
                double x = -X + 2 * X * q / NW, z = zMid - kc * x * x;
                if (std::fabs(x) > 12) z = std::max(z, faceZ(x) + 3.5);   // (clear of the brow and cheeks; the nose sits in a notch)
                W.push_back({x, z});
            }
            for (int q = 0; q < NW; q++) {   // strips of the lens, each running sideways (a little past its neighbours, no gaps): its height across, 1.6 mm thick
                double dx = W[q + 1][0] - W[q][0], dz = W[q + 1][1] - W[q][1], l = std::hypot(dx, dz), e = 0.8 / l;
                between("Lens", W[q][0] - dx * e, y - lh * 0.1, W[q][1] - dz * e, W[q + 1][0] + dx * e, y - lh * 0.1, W[q + 1][1] + dz * e, 1.0, "box", lh * 0.9, 0.8, lens);
            }
            const double tr = st == "safety" ? 2.6 : 1.6;   // the frame along the top
            for (int q = 0; q < NW; q++)
                between("Glasses frame", W[q][0], y + lh * 0.82, W[q][1] + 0.4, W[q + 1][0], y + lh * 0.82, W[q + 1][1] + 0.4, tr, "cylinder", 1, 1, fc);
            armX = X; armZ = W[0][1];
        }
        for (int s : {-1, 1}) {
            // the arm: from the front's outer edge round the side of the head, off the skin and the hair, to the ear's top
            double ex2, ey2, ez2;
            npcEarTop(head, s, (L.hair == "none" || L.hair == "buzz" ? 2.0 : 5.5) * H, ex2, ey2, ez2);
            ex2 /= H; ey2 /= H; ez2 /= H;
            const double ay = wrap ? y + lh * 0.6 : y + 4;
            std::vector<std::array<double, 3>> path = {{s * armX, ay, armZ}};
            const double clear = (L.hair == "none" || L.hair == "buzz" ? 2.5 : 6.0) * H;
            for (int q = 0; q <= 4; q++) {   // round the temple, its height easing down to the ear's top
                double ang = s * (0.95 + (1.5707963 + 0.05 - 0.95) * q / 4.0);
                double tt = (ay + (ey2 - ay) * q / 5.0) / Lh;
                double px, pz;
                npcHeadPoint(head, tt, ang, px, pz);
                double r = std::hypot(px, pz);
                path.push_back({px * (1 + clear / r) / H, tt * Lh, pz * (1 + clear / r) / H});
            }
            path.push_back({ex2, ey2, ez2});
            path.push_back({ex2 - s * 0.5, ey2 - 9, ez2 - 8});   // (and down behind the ear a little)
            const double ar = st == "safety" ? 3.0 : st == "aviator" ? 1.4 : 2.4;
            for (size_t q = 0; q + 1 < path.size(); q++)
                between(q == 0 ? (s < 0 ? "Glasses hinge (left)" : "Glasses hinge (right)") : (s < 0 ? "Glasses arm (left)" : "Glasses arm (right)"),
                        path[q][0], path[q][1], path[q][2], path[q + 1][0], path[q + 1][1], path[q + 1][2], ar, "cylinder", 1, 1, fc);
            if (st == "safety")   // side shields: clear plates along the first stretch of the arm, as tall as the lens
                for (size_t q = 0; q < 2 && q + 1 < path.size(); q++)
                    between(s < 0 ? "Side shield (left)" : "Side shield (right)", path[q][0], path[q][1] - lh * 0.75, path[q][2], path[q + 1][0], path[q + 1][1] - lh * 0.75,
                            path[q + 1][2], 1.0, "box", lh * 0.8, 0.8, lens);
        }
    }
    // the joints as you turned them (the rotation rings): each body bone keeps its bend, turn and twist
    if (keep)
        for (auto& g : keep->bones) {
            if (g.gen || !npcCoreBone(g.name)) continue;
            int k = find(g.name.c_str());
            if (k >= 0) {
                n.bones[k].bend = g.bend; n.bones[k].twist = g.twist;
                // (an upper arm still at the old rest angle, 172: the new rest, so older characters' arms clear the hips too)
                if (!(g.name.rfind("Upper arm", 0) == 0 && std::fabs(std::fabs(g.turn) - 172) < 1e-6)) n.bones[k].turn = g.turn;
                if (g.name.rfind("Forearm", 0) == 0 && std::fabs(g.bend - 12) < 1e-6) n.bones[k].bend = 9;
            }
        }
    // your own gear, kept: on the bone of the same name (else the chest)
    if (keep)
        for (size_t i = 0; i < keep->bones.size(); i++) {
            const NpcBone& g = keep->bones[i];
            if (g.gen || npcCoreBone(g.name) || i == 0) continue;
            NpcBone b = g;
            const std::string pn = g.parent >= 0 && g.parent < (int)keep->bones.size() ? keep->bones[g.parent].name : "Chest";
            int p = find(pn.c_str());
            b.parent = p >= 0 ? p : find("Chest");
            n.bones.push_back(b);
        }
    n.name = keep ? keep->name : "My character";
    if (keep) n.model = keep->model;
    return n;
}

// ---------------------------------------------------------------- a relaxed stance
// A person from the character maker standing at ease: arms a little away from the body, elbows soft, the head turned a
// touch, each a bit different (from `seed`). Only the core bones' angles change; nothing is added.
void npcRelaxedStance(NpcDef& n, unsigned seed) {
    if (!n.look.on) return;
    unsigned long long st = seed * 0x9E3779B97F4A7C15ull + 0x2545F4914F6CDD1Dull;
    auto rnd = [&]() {   // 0..1
        unsigned long long z = (st += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull; z = (z ^ (z >> 27)) * 0x94D049BB133111EBull; z ^= z >> 31;
        return (z >> 11) * (1.0 / 9007199254740992.0);
    };
    auto find = [&](const std::string& nm) -> NpcBone* { for (auto& b : n.bones) if (b.name == nm) return &b; return nullptr; };
    double out = 5 + 5 * rnd(), elbow = 14 + 16 * rnd(), lean = 4 * (rnd() - 0.5);
    for (const char* sd : {"left", "right"}) {
        std::string s = std::string(" (") + sd + ")";
        double sg = std::string(sd) == "left" ? 1 : -1;
        if (NpcBone* ua = find("Upper arm" + s)) { ua->turn += sg * out; ua->bend += 4 + 6 * rnd(); }   // (0.9.7: both away from the body; the right one went in, through the hip)
        if (NpcBone* fa = find("Forearm" + s)) fa->bend += elbow + 6 * (rnd() - 0.5);
        if (NpcBone* th = find("Thigh" + s)) th->turn -= 2 + 2 * rnd();   // (feet a little apart)
    }
    if (NpcBone* hd = find("Head")) { hd->turn += 10 * (rnd() - 0.5); hd->bend += lean + 3; }
    if (NpcBone* ch = find("Chest")) ch->bend += lean;
}
