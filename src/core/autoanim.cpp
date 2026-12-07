// Gunsmith3D - animations made for you (see autoanim.hpp).
#include "autoanim.hpp"
#include "hand.hpp"
#include "solver.hpp"
#include "reliability.hpp"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <memory>

static std::string fmtText(const char* fmt, ...) {
    char buf[512];
    va_list ap; va_start(ap, fmt); std::vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
    return buf;
}

static AnimBody gAnimBody;
const AnimBody& animBody() { return gAnimBody; }
void setAnimBody(const AnimBody& b) { gAnimBody = b; }

namespace {
// ---------------------------------------------------------------- the gun as solid slabs (outline x thickness)
struct Slab { const BodyDef* b; double x0, y0, x1, y1, z0, z1; };
struct Shape { std::vector<Slab> s; };
Shape shapeOf(const Design& d) {
    Shape S;
    for (auto& b : d.bodies) {
        if (b.pts.size() < 3) continue;
        Slab k{&b, 1e9, 1e9, -1e9, -1e9, b.z - b.thick / 2, b.z + b.thick / 2};
        for (auto& p : b.pts) { k.x0 = std::min(k.x0, p.x); k.x1 = std::max(k.x1, p.x); k.y0 = std::min(k.y0, p.y); k.y1 = std::max(k.y1, p.y); }
        S.s.push_back(k);
    }
    return S;
}
double segDist(double px, double py, V2 a, V2 b) {
    double dx = b.x - a.x, dy = b.y - a.y, l2 = dx * dx + dy * dy;
    double t = l2 > 0 ? std::clamp(((px - a.x) * dx + (py - a.y) * dy) / l2, 0.0, 1.0) : 0;
    double ex = a.x + dx * t - px, ey = a.y + dy * t - py;
    return std::sqrt(ex * ex + ey * ey);
}
// is a ball of radius r at p (gun mm) into a part?
bool inGun(const Shape& S, HV p, double r) {
    for (auto& k : S.s) {
        if (p.x < k.x0 - r || p.x > k.x1 + r || p.y < k.y0 - r || p.y > k.y1 + r || p.z < k.z0 - r || p.z > k.z1 + r) continue;
        if (sim::inPoly(p.x, p.y, k.b->pts)) return true;
        const auto& P = k.b->pts;
        for (size_t i = 0; i < P.size(); i++) if (segDist(p.x, p.y, P[i], P[(i + 1) % P.size()]) < r) return true;
    }
    return false;
}
const char* whichOf(int side) { return side > 0 ? "firing" : "support"; }
// bits of the hand (or one digit of it, digit >= 0) into the gun
int clipsOf(const Shape& S, const Design& d, const HandHold& h, int side, int digit = -2) {
    if (!h.on) return 0;
    HandFrame f = handFrame(d, h, side);
    if (!f.on) return 0;
    DigitPose dg[DIGIT_COUNT];
    digitsOf(h, whichOf(side), dg);
    int n = 0;
    for (auto& b : handBones(dg)) {
        if (digit >= -1 && b.digit != digit) continue;
        double r = std::min(b.radius, 10.0) * 0.7;
        for (double t : {0.3, 0.65, 1.0}) {
            HV p{b.a.x + (b.b.x - b.a.x) * t, b.a.y + (b.b.y - b.a.y) * t, b.a.z + (b.b.z - b.a.z) * t};
            if (inGun(S, handToGun(f, p), r)) n++;
        }
    }
    return n;
}
// curl each finger (and the thumb) from straight until it touches the gun, no further
void wrapFingers(const Shape& S, const Design& d, HandHold& h, int side) {
    if (!h.on) return;
    if (!h.digitsSet) { digitsOf(h, whichOf(side), h.digits); h.digitsSet = true; }
    static const double FULL[3] = {80, 95, 65}, THUMB[3] = {30, 40, 35};
    for (int dg = 0; dg < DIGIT_COUNT; dg++) {
        DigitPose base = h.digits[dg];
        const double* F = dg == DIGIT_THUMB ? THUMB : FULL;
        double best = 0;
        for (double t = 0; t <= 1.0001; t += 0.05) {
            DigitPose p = base;
            for (int s = 0; s < 3; s++) p.bend[s] = F[s] * t;
            clampDigit(dg, p);
            h.digits[dg] = p;
            if (clipsOf(S, d, h, side, dg) > 0) break;
            best = t;
        }
        DigitPose p = base;
        for (int s = 0; s < 3; s++) p.bend[s] = F[s] * best;
        clampDigit(dg, p);
        h.digits[dg] = p;
    }
}
void openFingers(const Design& d, HandHold& h, int side, double k = 0.25) {
    if (!h.digitsSet) { digitsOf(h, whichOf(side), h.digits); h.digitsSet = true; }
    for (int dg = 0; dg < DIGIT_COUNT; dg++) { for (int s = 0; s < 3; s++) h.digits[dg].bend[s] *= k; clampDigit(dg, h.digits[dg]); }
    (void)d;
}
// ---------------------------------------------------------------- your arms, head and body (0.10.0, the owner's: "check
// that the weapon's things don't collide with the hands or player character"). A plain stand-in, in millimetres: the body
// stands where the aiming hold puts it (its frame from the aiming eye), the arms reach for the hands with two bones from
// the shoulders (as Pose does), the head a ball behind the eye, the chest a thick upright capsule. Worked in the "world"
// of the hold: x forward, y up, z the gun's right, mm; the gun's own points are (x, -y, z) there, moved by an
// animation's gun keys about the firing hand.
HV vadd(HV a, HV b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
HV vsub(HV a, HV b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
HV vmul(HV a, double k) { return {a.x * k, a.y * k, a.z * k}; }
double vdot(HV a, HV b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
HV vcross(HV a, HV b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
double vlen(HV a) { return std::sqrt(vdot(a, a)); }
HV vnorm(HV a) { double l = vlen(a); return l > 1e-12 ? vmul(a, 1 / l) : HV{1, 0, 0}; }
HV rotAbout(HV v, HV k, double ang) {   // Rodrigues, k a unit axis
    double c = std::cos(ang), s = std::sin(ang);
    return vadd(vadd(vmul(v, c), vmul(vcross(k, v), s)), vmul(k, vdot(k, v) * (1 - c)));
}
HV rx(HV p, double a) { double c = std::cos(a), s = std::sin(a); return {p.x, p.y * c - p.z * s, p.y * s + p.z * c}; }
HV ry(HV p, double a) { double c = std::cos(a), s = std::sin(a); return {p.x * c + p.z * s, p.y, -p.x * s + p.z * c}; }
HV rz(HV p, double a) { double c = std::cos(a), s = std::sin(a); return {p.x * c - p.y * s, p.x * s + p.y * c, p.z}; }
const double DEG = 3.14159265358979 / 180;
struct GunMove { bool on = false; double g[6] = {0, 0, 0, 0, 0, 0}; HV pv; };
GunMove gunMoveOf(const Design& d, const double g[6]) {
    GunMove m;
    for (int q = 0; q < 6; q++) { m.g[q] = g[q]; if (std::fabs(g[q]) > 1e-9) m.on = true; }
    const HandHold& f = d.pose.firing;
    int fi = f.on ? d.bodyIndex(f.part) : -1;
    m.pv = f.on ? HV{f.at.x, -f.at.y, fi >= 0 ? d.bodies[fi].z : 0} : HV{0, 0, 0};
    return m;
}
// gun design mm -> the hold's world (the gun moved by the key), and back
HV toWorld(const GunMove& m, HV p) {
    HV w{p.x, -p.y, p.z};
    if (!m.on) return w;
    w = vsub(w, m.pv);
    w = ry(rz(rx(w, m.g[5] * DEG), m.g[3] * DEG), -m.g[4] * DEG);
    return vadd(vadd(w, m.pv), HV{m.g[0], m.g[1], m.g[2]});
}
HV toGun(const GunMove& m, HV w) {
    if (m.on) {
        w = vsub(vsub(w, HV{m.g[0], m.g[1], m.g[2]}), m.pv);
        w = rx(rz(ry(w, m.g[4] * DEG), -m.g[3] * DEG), -m.g[5] * DEG);
        w = vadd(w, m.pv);
    }
    return {w.x, -w.y, w.z};
}
struct BodyFr { HV o, f, u, r; HV at(double a, double b, double c) const { return vadd(o, vadd(vmul(f, a), vadd(vmul(u, b), vmul(r, c)))); } };
BodyFr bodyFr(const Design& d) {
    BodyHold h = holdOf(d, HOLD_AIM);
    double y = h.yaw * DEG;
    return {{h.eye.x, -h.eye.y, h.eyeZ}, {std::cos(y), 0, std::sin(y)}, {0, 1, 0}, {-std::sin(y), 0, std::cos(y)}};
}
// a limb or part of the body as a capsule (in the gun's design mm), and what it is
struct Cap { HV a, b; double r; int what; };   // what: 0/1 firing/support upper arm, 2/3 forearms, 4 head, 5 chest
// the arm from the shoulder to the wrist: two bones, the elbow out and down (Pose's reach)
void armOf(const BodyFr& F, int k, HV wrist, double elbowDeg, HV& S, HV& E) {
    const AnimBody& B = animBody();
    const double* s = B.shoulder[k];
    S = F.at(s[0], s[1], s[2]);
    double L1 = B.upper[k], L2 = B.fore[k];
    HV dd = vsub(wrist, S);
    double dist = vlen(dd);
    if (dist < 1e-6) { E = S; return; }
    if (dist > L1 + L2 - 1e-3) { double push = std::min(dist - (L1 + L2) + 1e-3, 70.0); S = vadd(S, vmul(dd, push / dist)); dd = vsub(wrist, S); dist = vlen(dd); }
    HV dir = vmul(dd, 1 / dist);
    dist = std::min(dist, L1 + L2 - 1e-3);
    double a = (L1 * L1 - L2 * L2 + dist * dist) / (2 * dist), hh = std::sqrt(std::max(0.0, L1 * L1 - a * a));
    HV pole = vadd(vmul(F.u, -1), vadd(vmul(F.r, k == 0 ? 0.7 : -0.7), vmul(F.f, -0.3)));
    HV p = vsub(pole, vmul(dir, vdot(pole, dir)));
    if (vlen(p) < 1e-6) p = {0, -1, 0};
    p = vnorm(p);
    if (elbowDeg != 0) { double sg = vdot(vcross(dir, p), F.u) >= 0 ? 1 : -1; p = rotAbout(p, dir, sg * elbowDeg * DEG); }
    E = vadd(vadd(S, vmul(dir, a)), vmul(p, hh));
}
// the wrist of a hand (in the hold's world): on the gun where its hold puts it, or off it (placed, or hanging at the side)
HV wristOf(const Design& d, const BodyFr& F, const GunMove& m, const HandHold& h, int k) {
    if (h.on) {
        HandFrame f = handFrame(d, h, k == 0 ? 1 : -1);
        if (f.on) return toWorld(m, handToGun(f, handWrist()));
    }
    if (h.free) return F.at(h.pos[0], h.pos[1], h.pos[2]);
    const double* s = animBody().shoulder[k];
    return F.at(s[0] + 30, s[1] - 555, s[2] + (k == 0 ? 22 : -22));
}
std::vector<Cap> bodyCaps(const Design& d, const AnimHands& H) {
    std::vector<Cap> out;
    BodyFr F = bodyFr(d);
    GunMove m = gunMoveOf(d, H.gun);
    for (int k = 0; k < 2; k++) {
        const HandHold& h = k == 0 ? H.firing : H.support;
        HV w = wristOf(d, F, m, h, k), S, E;
        armOf(F, k, w, h.elbow, S, E);
        out.push_back({toGun(m, S), toGun(m, E), 44, k});
        out.push_back({toGun(m, E), toGun(m, w), 36, 2 + k});
    }
    out.push_back({toGun(m, F.at(-85, 20, -32)), toGun(m, F.at(-85, 20, -32)), 82, 4});   // the head, behind the eye
    out.push_back({toGun(m, F.at(-200, -250, -32)), toGun(m, F.at(-200, -560, -32)), 115, 5});   // the chest
    return out;
}
// points along a capsule to test, each with its radius
template <class Fn> void capPoints(const Cap& c, Fn fn) {
    double L = vlen(vsub(c.b, c.a));
    int n = std::max(1, (int)std::ceil(L / 25));
    for (int i = 0; i <= n; i++) {
        double t = (double)i / n;
        if (c.what <= 3 && t > 0.92) continue;   // (an arm's last bit is the wrist, inside the hand: the hand's own bones count it)
        fn(vadd(c.a, vmul(vsub(c.b, c.a), t)), c.r * 0.75);
    }
}
// bits of the arms inside the gun as it stands (not counting what the hold already has)
int armClips(const Shape& S, const Design& d, const AnimHands& H) {
    int n = 0;
    for (auto& c : bodyCaps(d, H)) {
        if (c.what > 3) continue;   // (the head and chest against a stock or a grip are the pose's business)
        capPoints(c, [&](HV p, double r) { if (inGun(S, p, r)) n++; });
    }
    return n;
}
HandHold& handOf(AnimKey& k, int hand) { return hand == 0 ? k.firing : k.support; }
bool& gripOf(AnimKey& k, int hand) { return hand == 0 ? k.gripF : k.gripS; }
void sortKeys(Animation& a) { std::stable_sort(a.keys.begin(), a.keys.end(), [](const AnimKey& x, const AnimKey& y) { return x.t < y.t; }); }
AnimKey keyAt(const Design& d, const Animation& a, double t) {   // a key that changes nothing: where everything is at t
    AnimHands H = animAt(d, a, t);
    AnimKey k; k.t = t; k.firing = H.firing; k.support = H.support; k.gripF = H.gripF; k.gripS = H.gripS; k.turn = H.turn;
    for (int q = 0; q < 6; q++) k.gun[q] = H.gun[q];
    return k;
}
// bits of hand into the gun over the animation, beyond what each hand's own hold already has; a gripping hand rides
// with its part, so it's counted once where it takes hold rather than against the part as drawn at rest
int scanClips(const Shape& S, const Design& d, const Animation& a, double dt, double* worstT = nullptr, int* worstHand = nullptr, bool worstFree = false) {
    if (a.keys.empty()) return 0;
    int base[2] = {clipsOf(S, d, d.pose.firing, 1), clipsOf(S, d, d.pose.support, -1)};
    // (0.10.0) the arms too, beyond what they have in the hold (a forearm under a fore-end is the hold's own)
    AnimHands rest; rest.firing = d.pose.firing; rest.support = d.pose.support;
    int armBase = armClips(S, d, rest);
    int total = 0, worst = 0;
    double end = animLength(a);
    bool counted[2] = {false, false};
    for (double t = 0; t <= end + 1e-9; t += dt) {
        AnimHands H = animAt(d, a, t);
        for (int k = 0; k < 2; k++) {
            const HandHold& h = k == 0 ? H.firing : H.support;
            bool grip = k == 0 ? H.gripF : H.gripS;
            if (grip && counted[k]) continue;
            int c = std::max(0, clipsOf(S, d, h, k == 0 ? 1 : -1) - base[k]);
            if (grip) counted[k] = true;
            total += c;
            if (c > worst && !(worstFree && grip)) { worst = c; if (worstT) *worstT = t; if (worstHand) *worstHand = k; }
        }
        int ac = std::max(0, armClips(S, d, H) - armBase);
        if (ac > 0) {
            total += ac;
            // (the arm of the hand that's off the gun or not holding, as the one to lift)
            int k = (!H.gripS && H.support.on) ? 1 : (!H.gripF && H.firing.on) ? 0 : -1;
            if (k >= 0 && ac > worst) { worst = ac; if (worstT) *worstT = t; if (worstHand) *worstHand = k; }
        }
    }
    return total;
}
// a hand passing through the gun between keys is lifted off its side there (a key in the middle of that stretch)
void route(const Shape& S, const Design& d, Animation& a) {
    for (int pass = 0; pass < 8; pass++) {
        double wt = -1; int wh = -1;
        int c = scanClips(S, d, a, 0.02, &wt, &wh, true);   // (where a hand holds its part, it is where the part is: not moved)
        if (c == 0 || wt < 0 || wh < 0) return;
        // already a key right there? lift that one further
        int at = -1;
        for (size_t i = 0; i < a.keys.size(); i++) if (std::fabs(a.keys[i].t - wt) < 0.03) at = (int)i;
        if (at < 0) { a.keys.push_back(keyAt(d, a, wt)); sortKeys(a); for (size_t i = 0; i < a.keys.size(); i++) if (std::fabs(a.keys[i].t - wt) < 1e-9) at = (int)i; }
        if (at < 0) return;
        HandHold& h = handOf(a.keys[at], wh);
        if (!h.on) return;
        h.dz += 30;
        openFingers(d, h, wh == 0 ? 1 : -1, 0.5);
    }
}
// ---------------------------------------------------------------- the gun as it moves (0.10.0)
// The animation played through the physics, and at moments of it where each moving part has got to (not rounds, cases or
// magazines), and which part each hand has hold of. A point of the hands, arms, head or body that a moving part has
// come into (inside it where it is then, not where it's drawn) is a clash: a slide coming back into the web of the
// hand, a bolt handle into the face, a charging handle through the support arm.
struct PartAt { const BodyDef* b; double x, y, a, x0, y0; int root; };
struct Moment { double t = 0; std::vector<PartAt> parts; int grip[2] = {-1, -1}; };
std::vector<Moment> record(const Design& d0, const Animation& a, const std::string& slot, bool emptyMag) {
    std::vector<Moment> out;
    Design d = d0;
    d.anims[slot] = a;
    auto S = sim::build(d);
    if (!S) return out;
    sim::run(*S, 0.3);
    if (emptyMag) {
        if (sim::Body* m = sim::seatedMag(*S)) m->rounds = 0;
        S->chambered = false;
    }
    sim::playAnim(*S, slot, true);
    auto rootOf = [&](const sim::Body* b) { const sim::Body* r = b->root ? b->root : b; return (int)(r - &S->bodies[0]); };
    double next = 0;
    for (int i = 0; i < 1500 && sim::animPlaying(*S); i++) {
        sim::run(*S, 0.01);
        if (S->animT < next) continue;
        next = S->animT + 0.04;
        Moment m; m.t = S->animT;
        std::vector<const BodyDef*> seen;
        for (auto& b : S->bodies) {
            if (b.gone || b.fixed || b.isRound || b.isCase || b.isMag || !b.d || b.d->magazine) continue;
            if (std::hypot(b.x - b.x0, b.y - b.y0) < 0.0005 && std::fabs(b.a) < 0.01) continue;   // (hasn't moved: as drawn)
            if (std::find(seen.begin(), seen.end(), b.d) != seen.end()) continue;   // (a carved part's slabs move together)
            seen.push_back(b.d);
            m.parts.push_back({b.d, b.x, b.y, b.a, b.x0, b.y0, rootOf(&b)});
        }
        for (int k = 0; k < 2; k++) { const auto& h = S->animHand[k]; if (h.on && h.b) m.grip[k] = rootOf(h.b); }
        out.push_back(m);
    }
    return out;
}
bool inPart(const BodyDef& b, HV p, double r) {
    if (b.pts.size() < 3 || p.z < b.z - b.thick / 2 - r || p.z > b.z + b.thick / 2 + r) return false;
    if (sim::inPoly(p.x, p.y, b.pts)) return true;
    const auto& P = b.pts;
    for (size_t i = 0; i < P.size(); i++) if (segDist(p.x, p.y, P[i], P[(i + 1) % P.size()]) < r) return true;
    return false;
}
// a point (gun mm) inside a part where it has moved to, but not where it's drawn
bool movedInto(const PartAt& q, HV p, double r) {
    double lx = p.x / 1000 - q.x, ly = p.y / 1000 - q.y, c = std::cos(-q.a), s = std::sin(-q.a);
    HV back{(c * lx - s * ly + q.x0) * 1000, (s * lx + c * ly + q.y0) * 1000, p.z};
    return inPart(*q.b, back, r) && !inPart(*q.b, p, r);
}
struct Clash { int n = 0; double t = -1; int who = -1; V2 from{0, 0}; HV at; };   // who: 0/1 that hand or arm, 2 head or body
Clash bodyClashes(const Design& d, const Animation& a, const std::vector<Moment>& rec, const Shape& S) {
    Clash C;
    int worst = 0;
    // the head and body against the gun as it stands, beyond the hold's own (a stock against the cheek)
    AnimHands rest; rest.firing = d.pose.firing; rest.support = d.pose.support;
    int restHead = 0;
    for (auto& c : bodyCaps(d, rest)) if (c.what >= 4) capPoints(c, [&](HV p, double r) { if (inGun(S, p, r * 0.8)) restHead++; });
    for (auto& m : rec) {
        AnimHands H = animAt(d, a, m.t);
        int cnt[3] = {0, 0, 0};
        V2 from[3]; HV at[3];
        auto test = [&](int who, int skipRoot, HV p, double r) {
            for (auto& q : m.parts) {
                if (q.root == skipRoot) continue;
                if (movedInto(q, p, r)) { cnt[who]++; from[who] = {q.x * 1000, q.y * 1000}; at[who] = p; return; }
            }
        };
        for (int k = 0; k < 2; k++) {   // the hands' bones
            const HandHold& h = k == 0 ? H.firing : H.support;
            if (!h.on) continue;
            HandFrame f = handFrame(d, h, k == 0 ? 1 : -1);
            if (!f.on) continue;
            DigitPose dg[DIGIT_COUNT];
            digitsOf(h, whichOf(k == 0 ? 1 : -1), dg);
            for (auto& b : handBones(dg)) {
                double r = std::min(b.radius, 10.0) * 0.7;
                for (double t : {0.3, 0.65, 1.0}) test(k, m.grip[k], handToGun(f, {b.a.x + (b.b.x - b.a.x) * t, b.a.y + (b.b.y - b.a.y) * t, b.a.z + (b.b.z - b.a.z) * t}), r);
            }
        }
        int head = 0;
        for (auto& c : bodyCaps(d, H)) {
            if (c.what <= 3) { int k = c.what % 2; capPoints(c, [&](HV p, double r) { test(k, m.grip[k], p, r); }); }
            else capPoints(c, [&](HV p, double r) { test(2, -1, p, r); if (inGun(S, p, r * 0.8)) head++; });
        }
        if (head > restHead) { cnt[2] += head - restHead; }
        for (int w = 0; w < 3; w++) {
            C.n += cnt[w];
            if (cnt[w] > worst) { worst = cnt[w]; C.t = m.t; C.who = w; C.from = from[w]; C.at = at[w]; }
        }
    }
    return C;
}
// Clashes found are moved out of the way, a step at a time, the whole animation checked again after each:
// a hand that isn't holding the action (the firing hand on the grip) shifts away from what came into it; a hand that
// is holding it is lifted off the gun's side where the clash is; the head or body: the gun is held further forward.
void clearBody(const Design& d, Animation& a, const std::string& slot, bool emptyMag, AutoAnimReport& R) {
    if (a.keys.empty()) return;
    Shape S = shapeOf(d);
    double pushed = 0;
    std::vector<Moment> rec = record(d, a, slot, emptyMag);
    Clash C = bodyClashes(d, a, rec, S);
    for (int pass = 0; pass < 6 && C.n > 0; pass++) {
        if (C.who == 2) {
            if (pushed >= 90) break;
            for (auto& k : a.keys) k.gun[0] += 15;
            pushed += 15;
        } else {
            int k = C.who;
            AnimHands H = animAt(d, a, C.t);
            bool grip = k == 0 ? H.gripF : H.gripS;
            if (grip) {   // lifted off the side at that moment
                int at = -1;
                for (size_t i = 0; i < a.keys.size(); i++) if (std::fabs(a.keys[i].t - C.t) < 0.05) at = (int)i;
                if (at < 0) { a.keys.push_back(keyAt(d, a, C.t)); sortKeys(a); for (size_t i = 0; i < a.keys.size(); i++) if (std::fabs(a.keys[i].t - C.t) < 1e-9) at = (int)i; }
                if (at < 0) break;
                handOf(a.keys[at], k).dz += 10;
            } else {      // the resting hand shifts away from it, all through
                double dx = C.at.x - C.from.x, dy = C.at.y - C.from.y, l = std::hypot(dx, dy);
                if (l < 1e-6) { dx = 0; dy = 1; l = 1; }
                bool moved = false;
                for (auto& key : a.keys) {
                    HandHold& h = handOf(key, k);
                    if (!h.on || h.free) continue;
                    h.at.x += dx / l * 4; h.at.y += dy / l * 4; moved = true;
                }
                if (!moved) break;
            }
        }
        rec = record(d, a, slot, emptyMag);
        C = bodyClashes(d, a, rec, S);
    }
    R.bodyChecked = true;
    R.bodyHits = C.n;
}
// play an animation on the gun and see how far the action opens, and whether it ends home
struct Played { double opened = 0, end = 0; bool home = false, magIn = false, chambered = false; };
Played play(const Design& d0, const Animation& a, const std::string& slot, bool emptyMag) {
    Design d = d0;
    d.anims[slot] = a;
    Played r;
    auto S = sim::build(d);
    if (!S) return r;
    sim::run(*S, 0.3);
    if (emptyMag) {
        if (sim::Body* m = sim::seatedMag(*S)) m->rounds = 0;
        S->chambered = false;
    }
    sim::playAnim(*S, slot, true);   // (exactly this one, not another version)
    for (int i = 0; i < 800 && sim::animPlaying(*S); i++) { sim::run(*S, 0.01); r.opened = std::max(r.opened, sim::breechGap(*S)); }
    sim::run(*S, 0.6);
    r.end = sim::breechGap(*S);
    r.home = r.end < 1.5;
    sim::Body* m = sim::seatedMag(*S);
    r.magIn = m && m->rounds > 0;
    r.chambered = S->chambered;
    return r;
}
// which hand takes hold in an animation (the first that grips), or -1
int grippingHand(const Animation& a) {
    for (auto& k : a.keys) { if (k.gripS) return 1; if (k.gripF) return 0; }
    return -1;
}
// the plain way's keys made gentler on the gun: a hand comes in lifted off the side with its fingers open, takes hold
// with its fingers curled round the part to touch, and leaves the same way
Animation dressed(const Shape& S, const Design& d, const Animation& plain, double slow, double longer, bool overhand) {
    Animation a = plain;
    int hand = grippingHand(a);
    if (hand < 0 || a.keys.empty()) return a;
    int side = hand == 0 ? 1 : -1;
    // slower, and a longer pull (the farthest key pulled on past where the plain way stops)
    double t0 = a.keys.front().t;
    for (auto& k : a.keys) k.t = t0 + (k.t - t0) * slow;
    if (longer > 0) {
        V2 g0 = handOf(a.keys.front(), hand).at;
        for (auto& k : a.keys) {
            HandHold& h = handOf(k, hand);
            double dx = h.at.x - g0.x, dy = h.at.y - g0.y, L = std::hypot(dx, dy);
            if (L > 3) { h.at.x += dx / L * longer; h.at.y += dy / L * longer; }
        }
    }
    // the grip: a slide (not a handle, not a turning bolt) is taken overhand, palm on its side, fingers over its top
    if (overhand) {
        for (auto& k : a.keys) {
            HandHold& h = handOf(k, hand);
            h.angle = 0; h.under = true;
        }
    }
    // the way the hand lies on the part where it takes hold: of eight turns of the grip line (and lifted off the side a
    // little if it must be), the one whose fingers, curled to touch, end up clearest of the gun; the nearest to the plain
    // way's on a tie
    for (auto& k0 : a.keys) {
        if (!gripOf(k0, hand)) continue;
        HandHold h0 = handOf(k0, hand);
        double bestA = h0.angle, bestDz = h0.dz; bool bestUnder = h0.under; int bestC = 1 << 30; double bestTurn = 1e9;
        for (int lift = 0; lift < 3 && bestC > 0; lift++)
            for (int q = 0; q < 8; q++) {
                for (int u = 0; u < 2; u++) {
                    HandHold h = h0;
                    h.angle = std::fmod(h0.angle + q * 45, 360.0); h.dz = h0.dz + lift * 6; h.under = u ? !h0.under : h0.under;
                    h.digitsSet = false;
                    wrapFingers(S, d, h, side);
                    int c = clipsOf(S, d, h, side);
                    double turn = std::fabs(std::remainder(h.angle - h0.angle, 360.0)) + lift * 20 + u * 10;
                    if (c < bestC || (c == bestC && turn < bestTurn)) { bestC = c; bestA = h.angle; bestDz = h.dz; bestUnder = h.under; bestTurn = turn; }
                }
            }
        for (auto& k : a.keys) { HandHold& h = handOf(k, hand); h.angle = bestA; h.under = bestUnder; h.dz += bestDz - h0.dz; }
        break;
    }
    // fingers round the part where it takes hold (the same all the way through the pull: they ride with it)
    HandHold held;
    bool have = false;
    for (auto& k : a.keys) {
        HandHold& h = handOf(k, hand);
        if (gripOf(k, hand)) {
            if (!have) { wrapFingers(S, d, h, side); held = h; have = true; }
            else { h.digitsSet = true; for (int q = 0; q < DIGIT_COUNT; q++) h.digits[q] = held.digits[q]; }
        } else if (have) { h.digitsSet = true; for (int q = 0; q < DIGIT_COUNT; q++) h.digits[q] = held.digits[q]; openFingers(d, h, side, 0.4); }
    }
    // in and out: lifted off the side, fingers open
    AnimKey in = a.keys.front(), out = a.keys.back();
    for (auto& k : a.keys) k.t += 0.2;
    in.t = std::max(0.05, a.keys.front().t - 0.2);
    gripOf(in, hand) = false; in.turn = -1;
    { HandHold& h = handOf(in, hand); h.dz += 30; if (have) { h.digitsSet = true; for (int q = 0; q < DIGIT_COUNT; q++) h.digits[q] = held.digits[q]; } openFingers(d, h, side, 0.2); }
    out.t = a.keys.back().t + 0.18;
    gripOf(out, hand) = false; out.turn = -1;
    { HandHold& h = handOf(out, hand); h.dz += 30; openFingers(d, h, side, 0.3); }
    a.keys.insert(a.keys.begin(), in);
    a.keys.push_back(out);
    // off its own hold and back onto it straight out from the gun's side, the fingers as the hold has them (a hold that
    // already has its fingers in a part only closes the gap, not sweeping them through on the way)
    const HandHold& hold = hand == 0 ? d.pose.firing : d.pose.support;
    if (hold.on) {
        for (auto& k : a.keys) k.t += 0.12;
        AnimKey up = keyAt(d, a, 0), down = keyAt(d, a, 0);
        up.t = 0.1; down.t = a.keys.back().t + 0.2;
        for (AnimKey* k : {&up, &down}) {
            HandHold& h = handOf(*k, hand);
            h = hold; h.dz += 22;
            if (!h.digitsSet) { digitsOf(hold, whichOf(side), h.digits); h.digitsSet = true; }
            gripOf(*k, hand) = false; k->turn = -1;
        }
        a.keys.insert(a.keys.begin(), up);
        a.keys.push_back(down);
    }
    sortKeys(a);
    route(S, d, a);
    return a;
}
bool slideLike(sim::Sim& S) {   // the action is pulled straight back by its own body (not a handle, not a bolt that turns, not hinged)
    if (!S.BR) return false;
    for (auto& b : S.bodies) if (b.d && b.d->ctrl == "handle" && !b.fixed) return false;
    const sim::Body* B = S.BR->root ? S.BR->root : S.BR;
    return B->invIr <= 0 && B->d && !B->d->rollOn;
}
// (0.10.6) the key after which the action is widest open, played through the physics (the hand's farthest key can come
// after the bolt is home again: the single-shot bolt action was loaded into a shut chamber); `fallback` if none opens
int widestOpenKey(const Design& d, const Animation& a, int worker, int fallback) {
    const std::string slot = "auto:widest";
    Design dw = d; dw.anims[slot] = a;
    auto Sw = sim::build(dw);
    if (!Sw) return fallback;
    sim::run(*Sw, 0.3);
    sim::playAnim(*Sw, slot, true);
    std::vector<double> widest(a.keys.size(), -1);
    size_t done = 0;   // how open it is as each key is reached (the hand has got there and holds it)
    for (int i = 0; i < 2000 && sim::animPlaying(*Sw); i++) {
        sim::run(*Sw, 0.01);
        for (; done < Sw->animKeysDone && done < widest.size(); done++) widest[done] = sim::breechGap(*Sw);
    }
    int best = -1;
    for (int k = 0; k < (int)widest.size(); k++) {
        bool held = worker == 0 ? a.keys[k].gripF : a.keys[k].gripS;
        if (held && widest[k] > 2 && (best < 0 || widest[k] > widest[best] + 0.5)) best = k;
    }
    return best >= 0 ? best : fallback;
}
Animation workAction(const Design& d, AutoAnimReport& R, const std::string& slot) {
    auto Sp = sim::build(d);
    if (!Sp) { R.note = "The gun couldn't be built."; return {}; }
    sim::run(*Sp, 0.2);
    Animation plain = sim::autoWorkAction(*Sp);
    if (plain.keys.empty()) { R.note = "Nothing to work: this gun has no moving breech."; return {}; }
    Shape S = shapeOf(d);
    Played ref = play(d, plain, slot, false);
    R.needed = ref.opened;
    R.clipsBefore = scanClips(S, d, plain, 0.02);
    bool slide = slideLike(*Sp);
    struct Try { double slow, longer; bool over; };
    std::vector<Try> tries;
    if (slide) tries.push_back({1.0, 0, true});
    tries.push_back({1.0, 0, false});
    tries.push_back({1.4, 8, slide});
    tries.push_back({1.4, 8, false});
    Animation best; double bestScore = -1e18; Played bestP;
    for (auto& t : tries) {
        Animation a = dressed(S, d, plain, t.slow, t.longer, t.over);
        Played p = play(d, a, slot, false);
        int c = scanClips(S, d, a, 0.02);
        bool works = p.opened >= ref.opened * 0.9 - 0.5 && p.home;
        double score = (works ? 1e6 : 0) - c * 10 - t.slow * 5 - t.longer;
        if (score > bestScore) { bestScore = score; best = a; bestP = p; R.clipsAfter = c; }
        if (works && c == 0) break;
    }
    clearBody(d, best, slot, false, R);
    R.opened = bestP.opened;
    R.ok = bestP.opened >= ref.opened * 0.9 - 0.5 && bestP.home;
    if (R.ok && ref.opened < 1) R.note = "Made. (This action hardly opens by hand: the plain way doesn't open it either.)";
    else if (R.ok) R.note = fmtText("Made: the action opens %.0f mm and comes home.", bestP.opened);
    else if (!bestP.home) R.note = fmtText("Made, but the action didn't come home afterwards (%.1f mm open): check its spring or what it rubs on.", bestP.end);
    else R.note = fmtText("Made, but the hand only opens it %.0f mm of the %.0f mm the plain way does.", bestP.opened, ref.opened);
    return best;
}
// stripper clips: the action worked open and held there, the support hand fetches a clip from the belt, sets it over the
// magazine, the thumb strips the rounds in, the empty clip is thrown away, and the action is closed on the top round
const BodyDef* clipMagOf(const Design& d) {
    for (auto& b : d.bodies) if (b.magazine && b.clip == "stripper") return &b;
    return nullptr;
}
// the clip's trip, put into a work-the-action animation at the moment it's furthest open (false: why not, in `why`)
bool insertClipTrip(const Design& d, const BodyDef& mag, Animation& a, std::string& why) {
    int worker = grippingHand(a), hand = d.pose.support.on ? 1 : 0, side = hand == 0 ? 1 : -1;
    if (worker < 0) { why = "Nothing takes hold of the action to open it."; return false; }
    // the moment it's furthest open: the working hand furthest from where it took hold
    V2 g0 = handOf(a.keys.front(), worker).at;
    int kb = 0; double far = -1;
    for (int i = 0; i < (int)a.keys.size(); i++) {
        V2 p = handOf(a.keys[i], worker).at;
        double dd = std::hypot(p.x - g0.x, p.y - g0.y);
        if (dd > far + 1e-6) { far = dd; kb = i; }
    }
    kb = widestOpenKey(d, a, worker, kb);
    bool grips = worker == 0 ? a.keys[kb].gripF : a.keys[kb].gripS;
    bool sameHand = worker == hand;
    bool letGoAfter = kb + 1 < (int)a.keys.size() && !(worker == 0 ? a.keys[kb + 1].gripF : a.keys[kb + 1].gripS) && kb + 2 >= (int)a.keys.size();
    if (sameHand && letGoAfter) { why = "The same hand opens the action and would load the clip, and its spring closes it when let go: R still loads a clip without the animation."; return false; }
    // where the clip goes: over the top of the magazine
    double x0 = 1e9, x1 = -1e9, y0 = 1e9;
    for (auto& p : mag.pts) { x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); y0 = std::min(y0, p.y); }
    V2 top{(x0 + x1) / 2, y0};
    if (mag.gen.on) top = mag.gen.top;
    double gunTop = top.y;
    for (auto& b : d.bodies) for (auto& p : b.pts) if (std::fabs(p.x - top.x) < 25) gunTop = std::min(gunTop, p.y);
    HandHold base = hand == 0 ? d.pose.firing : d.pose.support;
    HandHold over = base;
    over.on = true; over.free = false; over.part = mag.id; over.angle = 0; over.under = false; over.dz = 0; over.twist = 0; over.elbow = 0;
    over.at = {top.x, gunTop - 30};
    openFingers(d, over, side, 0.3);
    double tb = a.keys[kb].t, t = tb;
    AnimKey hold = a.keys[kb];
    hold.event.clear();
    // (0.10.15, the owner's: "there needs to be a way to lock it back because it can't feed") the hand that holds it open
    // goes for the clip: with a bolt catch, it's locked back first and let go when the hand comes back to close it
    // (before, the slide slammed shut while the hand was away and the clip was stripped into a closed action)
    bool lockIt = sameHand && d.breech.holdOpen;
    if (lockIt && a.keys[kb].event.empty()) a.keys[kb].event = "lockback";
    std::vector<AnimKey> add;
    auto mk = [&](double dt, const HandHold& h, const char* ev) {
        AnimKey k = hold; t += dt; k.t = t; handOf(k, hand) = h; if (ev) k.event = ev;
        if (sameHand) (worker == 0 ? k.gripF : k.gripS) = false;   // (let go of the action meanwhile)
        else (worker == 0 ? k.gripF : k.gripS) = grips;
        add.push_back(k);
    };
    HandHold belt = base; belt.on = false; belt.free = true; belt.pos[0] = 80; belt.pos[1] = -560; belt.pos[2] = side * 170;
    HandHold lifted = over; lifted.at.y -= 30;
    HandHold pressed = over; pressed.at.y += 10;
    mk(0.4, belt, "clipin");     // a clip from the belt
    mk(0.45, lifted, nullptr);   // brought over the action
    mk(0.2, over, "strip");      // set in the guides: the thumb pushes the rounds down
    mk(0.45, pressed, nullptr);
    mk(0.12, pressed, "clipout");  // the empty clip flicked away
    mk(0.2, lifted, nullptr);
    if (sameHand) {   // back onto the action to close it
        AnimKey k = hold; t += 0.25; k.t = t; if (lockIt) k.event = "release"; add.push_back(k);
    } else {
        AnimKey k = hold; t += 0.3; k.t = t; handOf(k, hand) = base; add.push_back(k);
    }
    double shift = t - tb + 0.05;
    for (int i = kb + 1; i < (int)a.keys.size(); i++) a.keys[i].t += shift;
    for (auto& k : add) a.keys.push_back(k);
    sortKeys(a);
    return true;
}
Animation clipReload(const Design& d, const BodyDef& mag, AutoAnimReport& R, bool empty) {
    AutoAnimReport w;
    Animation a = workAction(d, w, empty ? "reload_empty" : "reload");
    if (a.keys.empty()) { R.note = w.note; return {}; }
    std::string why;
    if (!insertClipTrip(d, mag, a, why)) { R.note = why; return {}; }
    Shape S = shapeOf(d);
    // tried with the magazine empty and nothing chambered: rounds should go in and one should end up in the chamber
    Design dd = d; dd.anims[empty ? "reload_empty" : "reload"] = a;
    int in = 0; bool ch = false;
    if (auto Sp = sim::build(dd)) {
        sim::run(*Sp, 0.3);
        if (sim::Body* m = sim::seatedMag(*Sp)) m->rounds = 0;
        for (auto& b : Sp->bodies) if (b.builtInMag) b.rounds = 0;
        Sp->chambered = false;
        sim::playAnim(*Sp, empty ? "reload_empty" : "reload", true);
        for (int i = 0; i < 1200 && sim::animPlaying(*Sp); i++) sim::run(*Sp, 0.01);
        sim::run(*Sp, 0.6);
        for (auto& b : Sp->bodies) if ((b.builtInMag || b.isMag) && !b.gone && b.d && b.d->id == mag.id) in += b.rounds;
        ch = Sp->chambered;
        in += ch ? 1 : 0;
    }
    clearBody(d, a, empty ? "reload_empty" : "reload", true, R);
    R.clipsAfter = scanClips(S, d, a, 0.02);
    R.ok = in > 0 && ch;
    if (R.ok) R.note = fmtText("Made: the action's opened, a clip of %d stripped in, and it closes on the top round.", std::max(1, mag.clipSize));
    else if (in > 0) R.note = "Made: a clip goes in, but no round was chambered after: check it feeds when worked by hand.";
    else R.note = "Made, but no rounds went in: the action may not open far enough for the clip.";
    return a;
}
// (0.10.0, the owner's: "the animation maker needs to be able to make reload animations") a gun with no magazine to
// change: a built-in magazine (a tube, an internal box) or none at all. The action is worked open and held there, the
// other hand fetches rounds from the belt and pushes them in where they go (the built-in magazine's end nearest the
// breech, else the open chamber), a trip a round (five at most: the last tops it up), and the action is closed.
const BodyDef* builtInMagOf(const Design& d) {
    for (auto& b : d.bodies) if (b.magazine && b.magFixed) return &b;
    return nullptr;
}
Animation handReload(const Design& d, AutoAnimReport& R, bool empty) {
    const std::string slot = empty ? "reload_empty" : "reload";
    AutoAnimReport w;
    Animation a = workAction(d, w, slot);
    if (a.keys.empty()) { R.note = w.note; return {}; }
    int worker = grippingHand(a), hand = d.pose.support.on ? 1 : 0, side = hand == 0 ? 1 : -1;
    if (worker < 0) { R.note = "Nothing takes hold of the action to open it."; return {}; }
    V2 g0 = handOf(a.keys.front(), worker).at;
    int kb = 0; double far = -1;
    for (int i = 0; i < (int)a.keys.size(); i++) {
        V2 p = handOf(a.keys[i], worker).at;
        double dd = std::hypot(p.x - g0.x, p.y - g0.y);
        if (dd > far + 1e-6) { far = dd; kb = i; }
    }
    kb = widestOpenKey(d, a, worker, kb);
    bool grips = worker == 0 ? a.keys[kb].gripF : a.keys[kb].gripS;
    bool sameHand = worker == hand;
    bool letGoAfter = kb + 1 < (int)a.keys.size() && !(worker == 0 ? a.keys[kb + 1].gripF : a.keys[kb + 1].gripS) && kb + 2 >= (int)a.keys.size();
    if (sameHand && letGoAfter) { R.note = "The same hand opens the action and would load it, and its spring closes it when let go: R still loads it without the animation."; return {}; }
    // where the rounds go in
    const BodyDef* mag = builtInMagOf(d);
    const auto& br = d.breech;
    V2 spot{0, 0};
    std::string onPart;
    if (mag) {   // the built-in magazine's point nearest the breech face
        double best = 1e18;
        for (auto& p : outlineOf(*mag)) { double dd = std::hypot(p.x - br.face.x, p.y - br.face.y); if (dd < best) { best = dd; spot = p; } }
        onPart = mag->id;
    } else {     // the open chamber: just ahead of the face, on the bore
        double ux = br.hasMuzzle ? br.muzzle.x - br.face.x : 1, uy = br.hasMuzzle ? br.muzzle.y - br.face.y : 0, ul = std::hypot(ux, uy);
        if (ul < 1e-9) { ux = 1; uy = 0; ul = 1; }
        double back = std::max(8.0, br.roundLen * 0.5);
        spot = {br.face.x + ux / ul * back * 0.2, br.face.y + uy / ul * back * 0.2};
        int ci = d.bodyIndex(br.chamber);
        onPart = ci >= 0 ? br.chamber : (d.bodies.empty() ? "" : d.bodies.front().id);
    }
    double gunTop = spot.y;
    for (auto& b : d.bodies) if (!b.magazine) for (auto& p : b.pts) if (std::fabs(p.x - spot.x) < 25) gunTop = std::min(gunTop, p.y);
    HandHold base = hand == 0 ? d.pose.firing : d.pose.support;
    HandHold over = base;
    over.on = true; over.free = false; over.part = onPart; over.angle = 0; over.under = false; over.dz = 0; over.twist = 0; over.elbow = 0;
    over.at = {spot.x, std::min(spot.y, gunTop) - 18};
    openFingers(d, over, side, 0.35);
    HandHold above = over; above.at.y -= 30; above.dz = 15;
    HandHold pushed = over; pushed.at = spot;
    HandHold belt = base; belt.on = false; belt.free = true; belt.pos[0] = 80; belt.pos[1] = -560; belt.pos[2] = side * 170;
    int cap = mag ? std::max(1, mag->magCap) : 1, trips = std::min(cap, 5);
    double tb = a.keys[kb].t, t = tb;
    AnimKey hold = a.keys[kb];
    hold.event.clear();
    // (0.10.15, the owner's: "there needs to be a way to lock it back because it can't feed") the hand that holds it open
    // goes for the clip: with a bolt catch, it's locked back first and let go when the hand comes back to close it
    // (before, the slide slammed shut while the hand was away and the clip was stripped into a closed action)
    bool lockIt = sameHand && d.breech.holdOpen;
    if (lockIt && a.keys[kb].event.empty()) a.keys[kb].event = "lockback";
    std::vector<AnimKey> add;
    auto mk = [&](double dt, const HandHold& h, const char* ev) {
        AnimKey k = hold; t += dt; k.t = t; handOf(k, hand) = h; if (ev) k.event = ev;
        if (sameHand) (worker == 0 ? k.gripF : k.gripS) = false;
        else (worker == 0 ? k.gripF : k.gripS) = grips;
        add.push_back(k);
    };
    for (int q = 0; q < trips; q++) {
        bool last = q == trips - 1;
        mk(q == 0 ? 0.35 : 0.3, belt, nullptr);      // a round from the belt
        mk(0.35, above, nullptr);                     // brought over where it goes
        mk(0.15, over, nullptr);
        mk(0.12, pushed, last && cap > trips ? "loadfill" : "loadround");   // pushed in
        mk(0.12, above, nullptr);
    }
    if (sameHand) { AnimKey k = hold; t += 0.25; k.t = t; if (lockIt) k.event = "release"; add.push_back(k); }
    else { AnimKey k = hold; t += 0.3; k.t = t; handOf(k, hand) = base; add.push_back(k); }
    double shift = t - tb + 0.05;
    for (int i = kb + 1; i < (int)a.keys.size(); i++) a.keys[i].t += shift;
    for (auto& k : add) a.keys.push_back(k);
    sortKeys(a);
    Shape S = shapeOf(d);
    route(S, d, a);
    // tried emptied: rounds should go in and one should end up in the chamber
    Design dd = d; dd.anims[slot] = a;
    int in = 0; bool ch = false;
    if (auto Sp = sim::build(dd)) {
        sim::run(*Sp, 0.3);
        for (auto& b : Sp->bodies) if (b.builtInMag) b.rounds = 0;
        Sp->chambered = false;
        sim::playAnim(*Sp, slot, true);
        for (int i = 0; i < 2000 && sim::animPlaying(*Sp); i++) sim::run(*Sp, 0.01);
        sim::run(*Sp, 0.6);
        for (auto& b : Sp->bodies) if (b.builtInMag && !b.gone) in += b.rounds;
        ch = Sp->chambered;
        in += ch ? 1 : 0;
    }
    clearBody(d, a, slot, true, R);
    R.clipsAfter = scanClips(S, d, a, 0.02);
    R.ok = in > 0 && ch;
    if (R.ok) R.note = mag ? fmtText("Made: the action's opened, rounds pushed into the magazine (%d trips), and it closes on one.", trips)
                           : "Made: the action's opened, a round put in the chamber, and it's closed.";
    else if (in > 0) R.note = "Made: rounds go in, but none was chambered after: check it feeds when worked by hand.";
    else R.note = "Made, but no round went in: the action may not open far enough.";
    return a;
}
// reloading: the hand goes to the magazine's base, it's dropped, the hand fetches one from the belt and pushes it home
Animation reload(const Design& d, AutoAnimReport& R, bool empty) {
    const JointDef* well = nullptr;
    for (auto& j : d.joints) if (j.type == "magwell") { well = &j; break; }
    int mi = well ? d.bodyIndex(well->a) : -1;
    if (mi < 0) { R.note = "This gun has no magazine to change: R loads it by hand."; return {}; }
    const BodyDef& mag = d.bodies[mi];
    double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
    for (auto& p : mag.pts) { x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); y0 = std::min(y0, p.y); y1 = std::max(y1, p.y); }
    int hand = d.pose.support.on ? 1 : 0, side = hand == 0 ? 1 : -1;
    Shape S = shapeOf(d);
    auto key = [&](double t) { AnimKey k; k.t = t; k.firing = d.pose.firing; k.support = d.pose.support; return k; };
    HandHold base = hand == 0 ? d.pose.firing : d.pose.support;
    HandHold at = base;
    at.on = true; at.free = false; at.part = mag.id; at.angle = 0; at.under = false; at.dz = 0; at.twist = 0; at.elbow = 0;
    at.at = {(x0 + x1) / 2, y1 - 14};
    // the hand round the magazine's base
    HandHold onMag = at; wrapFingers(S, d, onMag, side);
    Animation a;
    AnimKey k1 = key(0.2); handOf(k1, hand) = onMag; handOf(k1, hand).dz = 30; openFingers(d, handOf(k1, hand), side, 0.2);
    AnimKey k2 = key(0.38); handOf(k2, hand) = onMag; k2.event = "dropmag";
    AnimKey k3 = key(0.8); { HandHold& h = handOf(k3, hand); h = base; h.on = false; h.free = true; h.pos[0] = 80; h.pos[1] = -560; h.pos[2] = side * 170; }
    AnimKey k4 = key(1.2); handOf(k4, hand) = onMag; handOf(k4, hand).at.y = y1 + 40;   // a fresh one, below the well
    AnimKey k5 = key(1.42); handOf(k5, hand) = onMag; k5.event = "freshmag";            // pushed home
    AnimKey k6 = key(1.6); handOf(k6, hand) = onMag; handOf(k6, hand).dz = 25; openFingers(d, handOf(k6, hand), side, 0.3);
    a.keys = {k1, k2, k3, k4, k5, k6};
    route(S, d, a);
    if (empty) {   // and then the action worked to chamber a round
        AutoAnimReport w;
        Animation wa = workAction(d, w, "reload_empty");
        if (!wa.keys.empty()) {
            double off = a.keys.back().t + 0.1 - wa.keys.front().t;
            for (auto k : wa.keys) { k.t += off; a.keys.push_back(k); }
            sortKeys(a);
        }
    }
    clearBody(d, a, empty ? "reload_empty" : "reload", true, R);
    Played p = play(d, a, empty ? "reload_empty" : "reload", true);
    R.clipsAfter = scanClips(S, d, a, 0.02);
    R.ok = p.magIn && (!empty || p.chambered);
    if (R.ok) R.note = empty ? "Made: a fresh magazine goes in and a round is chambered." : "Made: a fresh magazine goes in.";
    else if (!p.magIn) R.note = "Made, but the fresh magazine didn't stay in: check the magazine catch.";
    else R.note = "Made, but no round was chambered after: work the action by hand to check it feeds.";
    return a;
}
}  // namespace

Animation quickClipReload(const Design& d, sim::Sim& S) {
    const BodyDef* mag = clipMagOf(d);
    if (!mag) return {};
    Animation a = sim::autoWorkAction(S);
    if (a.keys.empty()) return {};
    std::string why;
    if (!insertClipTrip(d, *mag, a, why)) return {};
    return a;
}
bool hasWell(const Design& d) {
    for (auto& j : d.joints) if (j.type == "magwell" && d.bodyIndex(j.a) >= 0) return true;
    return false;
}
bool canAutoAnimate(const std::string& slotIn) {
    std::string slot = animBase(slotIn);
    return slot == "work_action" || slot == "reload" || slot == "reload_empty" || slot == "inspect" || slot == "clear_jam";
}
Animation autoAnimate(const Design& d, const std::string& slotIn, AutoAnimReport* rep) {
    AutoAnimReport R;
    const std::string slot = animBase(slotIn);   // (a second version of a reload is made the same way)
    Animation a;
    if (slot == "work_action") a = workAction(d, R, slot);
    else if (slot == "clear_jam") {   // worked twice, briskly
        a = workAction(d, R, slot);
        if (!a.keys.empty()) {
            Animation b = a;
            double off = a.keys.back().t + 0.05 - b.keys.front().t;
            for (auto k : b.keys) { k.t += off; a.keys.push_back(k); }
            sortKeys(a);
            if (R.ok) R.note = "Made: the action is worked twice, to clear what's stuck.";
        }
    } else if ((slot == "reload" || slot == "reload_empty") && clipMagOf(d)) a = clipReload(d, *clipMagOf(d), R, slot == "reload_empty");
    else if ((slot == "reload" || slot == "reload_empty") && !hasWell(d)) a = handReload(d, R, slot == "reload_empty");
    else if (slot == "reload") a = reload(d, R, false);
    else if (slot == "reload_empty") a = reload(d, R, true);
    else if (slot == "inspect") {
        a = defaultInspect(d);
        clearBody(d, a, "inspect", false, R);
        Shape S = shapeOf(d);
        R.clipsAfter = scanClips(S, d, a, 0.02);
        R.ok = true;
        R.note = "Made: the gun is brought up and turned to look it over.";
    } else R.note = "That one can't be made for you yet.";
    if (rep) *rep = R;
    return a;
}
int handClips(const Design& d, const HandHold& h, int side) { return clipsOf(shapeOf(d), d, h, side); }
int animClips(const Design& d, const Animation& a, double dt) { return scanClips(shapeOf(d), d, a, dt); }

