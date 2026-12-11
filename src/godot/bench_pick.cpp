// PolyGun on Godot: working the gun with the mouse (app/bench.cpp testInput, app/view.cpp testPick): a bolt handle is
// lifted and pulled in one motion, anything else that moves is held by a hand that follows the mouse on the plane it
// was picked in; Shift-drag or the wheel moves it across the gun.
#include "bench.hpp"
#include "common.hpp"

#include <algorithm>
#include <cmath>

using namespace godot;

namespace polygun {

namespace {
struct Pick { sim::Body* b = nullptr; bool handle = false; V2 mm; double z = 0; double t = 1e30; };
// the ray meets the plane z (metres): the point in design mm, and how far along
bool rayZ(const Vector3& o, const Vector3& d, double z, V2& mm, double& t) {
    if (std::fabs(d.z) < 1e-9) return false;
    t = (z - o.z) / d.z;
    if (t <= 0) return false;
    Vector3 w = o + d * (real_t)t;
    mm = {w.x * 1000.0, -w.y * 1000.0};
    return true;
}
double raySegDist(const Vector3& o, const Vector3& d, const Vector3& a, const Vector3& b) {   // the ray's nearest approach to a segment
    Vector3 u = d.normalized(), v = b - a, w0 = o - a;
    double A = u.dot(u), B = u.dot(v), C = v.dot(v), D = u.dot(w0), E = v.dot(w0), den = A * C - B * B;
    double s = 0, t = 0;
    if (den < 1e-12) t = C > 0 ? std::clamp(E / C, 0.0, 1.0) : 0;
    else { s = std::max(0.0, (B * E - C * D) / den); t = std::clamp((A * E - B * D) / den, 0.0, 1.0); }
    if (C > 0) s = std::max(0.0, (double)u.dot(a + v * (real_t)t - o));
    return ((o + u * (real_t)s) - (a + v * (real_t)t)).length();
}
}  // namespace

// a bolt handle on a body: its root on the bore axis, its knob, the bore's direction (all metres, the bench's frame)
struct BoltHandleW { Vector3 base, tip, axis; double radius = 0, localMM = 0, restDeg = 0, knobR = 0; bool ok = false; };
static BoltHandleW boltHandleOf(const Design& D, const sim::Body& b, const Transform3D& M) {
    BoltHandleW h;
    int t = D.bodyIndex(b.tmpl.empty() ? b.id : b.tmpl);
    if (t < 0) return h;
    const BodyDef& d = D.bodies[t];
    if (!d.rollOn || d.handle <= 0) return h;
    HandleGeo g = handleGeo(d);
    if (!g.ok) return h;
    auto W = [&](Vector3 p) { return M.xform(p * (real_t)MM); };
    h.localMM = g.localX;
    h.restDeg = d.handleRest;
    h.base = W(g.pts.front());
    h.tip = W(g.pts.back());
    h.radius = Vector3(0, g.pts.back().y, g.pts.back().z).length() * MM;
    h.axis = (W(g.pts.front() + Vector3(1, 0, 0)) - h.base).normalized();
    h.knobR = g.knobR * MM;
    h.ok = true;
    return h;
}

static Pick pickAt(PolyGunBench* self, const Design& D, sim::Sim& S, const Vector3& o, const Vector3& dir,
                   const std::function<Transform3D(const sim::Body&, const BodyDef&)>& xf) {
    (void)self;
    Pick best;
    Vector3 d = dir.normalized();
    for (auto& b : S.bodies) {   // handles first: they stick out in front of everything
        if (b.gone || b.isRound || b.fixed) continue;
        int t = D.bodyIndex(b.tmpl.empty() ? b.id : b.tmpl);
        if (t < 0) continue;
        BoltHandleW h = boltHandleOf(D, b, xf(b, D.bodies[t]));
        if (!h.ok) continue;
        double toTip = raySegDist(o, d, h.tip, h.tip), toShaft = raySegDist(o, d, h.base + (h.tip - h.base) * 0.3f, h.tip);
        if (toTip < h.knobR + 0.004 || toShaft < 0.003) { best.b = &b; best.handle = true; return best; }
    }
    for (auto& b : S.bodies) {   // loose rounds, drawn at their depth
        if (!b.isRound || b.gone) continue;
        V2 mm; double t;
        if (!rayZ(o, d, b.z + b.zVis, mm, t) || t >= best.t) continue;
        V2 l = sim::lpt(b, {mm.x / 1000, mm.y / 1000});
        double best2 = 1e9;   // rounds are small: accept a click within 2.5 mm of the outline
        for (size_t i = 0; i < b.lp.size(); i++) { double d2; sim::closestOnSeg(l, b.lp[i], b.lp[(i + 1) % b.lp.size()], &d2); best2 = std::min(best2, d2); }
        if (sim::inPoly(l.x, l.y, b.lp) || best2 < 0.0025 * 0.0025) { best = {&b, false, mm, b.z + b.zVis, t - 0.0005}; }
    }
    for (auto& b : S.bodies) {   // anything else that moves: picked on its face toward the eye
        if (b.gone || b.isRound || b.fixed) continue;
        int ti = D.bodyIndex(b.tmpl.empty() ? b.id : b.tmpl);
        if (ti < 0) continue;
        const BodyDef& bd = D.bodies[ti];
        double zc = xf(b, bd).origin.z, h = std::max(1.0, bd.thick) / 2 * MM;
        double z = o.z > zc ? zc + h : zc - h;
        V2 mm; double t;
        if (!rayZ(o, d, z, mm, t) || t >= best.t) continue;
        V2 l = sim::lpt(b, {mm.x / 1000, mm.y / 1000});
        V2 c = centroidOf(bd);
        if (sim::inPoly(l.x * 1000 + c.x, l.y * 1000 + c.y, outlineOf(bd))) best = {&b, false, mm, z, t};
    }
    return best;
}

bool PolyGunBench::hover(const Vector3& from, const Vector3& dir) {
    if (!S || dragKind) return dragKind != 0;
    Pick p = pickAt(this, design, *S, from, dir, [&](const sim::Body& b, const BodyDef& d) { return partXform(b, d); });
    hoverB = p.b; hoverHandle = p.handle;
    return p.b != nullptr;
}
bool PolyGunBench::grab(const Vector3& from, const Vector3& dir) {
    if (!S) return false;
    Pick p = pickAt(this, design, *S, from, dir, [&](const sim::Body& b, const BodyDef& d) { return partXform(b, d); });
    if (!p.b) return false;
    running = true;
    grabB = p.b;
    if (p.handle) { dragKind = 6; drag(from, dir, false, 0, 0); return true; }
    V2 w{p.mm.x / 1000, p.mm.y / 1000};
    S->hand.on = true; S->hand.b = p.b; S->hand.l = sim::lpt(*p.b, w); S->hand.t = w; S->hand.zSet = false;
    dragKind = 3; grabZ = p.z; acrossOn = false; acrossLastZ = p.b->z;
    return true;
}
Vector3 PolyGunBench::grab_point() const {
    if (!S || !S->hand.on || !S->hand.b) return Vector3();
    V2 g = sim::wpt(*S->hand.b, S->hand.l);
    return Vector3((real_t)g.x, (real_t)-g.y, (real_t)grabZ);
}
void PolyGunBench::drag(const Vector3& from, const Vector3& dir, bool across, double acrossMetres, double wheelMetres) {
    if (!S || !dragKind) return;
    Vector3 d = dir.normalized();
    if (dragKind == 6) {   // working a bolt by its handle: the ray meets the cylinder the knob sweeps round the bore
        sim::Body* b = grabB;
        bool ok = false;
        if (b && !b->gone) {
            int t = design.bodyIndex(b->tmpl.empty() ? b->id : b->tmpl);
            BoltHandleW h = t >= 0 ? boltHandleOf(design, *b, partXform(*b, design.bodies[t])) : BoltHandleW();
            if (h.ok) {
                Vector3 X = h.axis, o = from - h.base;
                Vector3 op = o - X * X.dot(o), dp = d - X * X.dot(d);
                double A2 = dp.dot(dp), B2 = 2 * op.dot(dp), C2 = op.dot(op) - h.radius * h.radius, disc = B2 * B2 - 4 * A2 * C2, tt;
                if (A2 < 1e-12) tt = 0;
                else if (disc >= 0) tt = (-B2 - std::sqrt(disc)) / (2 * A2);   // the near side of the cylinder
                else tt = -B2 / (2 * A2);                                       // outside it: the closest approach
                Vector3 P = o + d * (real_t)tt;
                double along = P.dot(X);
                Vector3 rad = P - X * (real_t)along, Z(0, 0, 1), Y = Z.cross(X);
                double roll = std::atan2(rad.dot(Y), rad.dot(Z)) + h.restDeg * PI_ / 180;
                Vector3 foot = h.base + X * (real_t)along;
                while (roll - b->roll > PI_) roll -= 2 * PI_;   // the nearest way round
                while (roll - b->roll < -PI_) roll += 2 * PI_;
                S->rollHand.on = true; S->rollHand.b = b; S->rollHand.t = roll; S->rollHand.arm = h.radius;
                S->hand.on = true; S->hand.b = b; S->hand.l = {h.localMM / 1000, 0}; S->hand.t = {foot.x, -foot.y};
                ok = true;
            }
        }
        if (!ok) release();
        return;
    }
    auto& hd = S->hand;
    if (!hd.on || !hd.b) { release(); return; }
    // across the gun: Shift + drag moves it sideways, the wheel nudges it
    if ((across || wheelMetres != 0) && !hd.zSet) { hd.zSet = true; hd.tz = hd.b->z; }
    if (across && !acrossOn) { acrossOn = true; acrossTz0 = hd.tz; }
    if (!across) acrossOn = false;
    if (acrossOn) hd.tz = acrossTz0 + acrossMetres;
    else {
        V2 mm; double t;
        if (rayZ(from, d, grabZ, mm, t)) hd.t = {mm.x / 1000, mm.y / 1000};
    }
    if (wheelMetres != 0) { hd.tz += wheelMetres; acrossTz0 += wheelMetres; }
    grabZ += hd.b->z - acrossLastZ;   // the grab plane goes with it
    acrossLastZ = hd.b->z;
}
void PolyGunBench::release() {
    if (S) { S->hand.on = false; S->hand.zSet = false; S->rollHand.on = false; }
    dragKind = 0; grabB = nullptr; acrossOn = false;
}

}  // namespace polygun
