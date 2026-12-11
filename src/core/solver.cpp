#include "solver_internal.hpp"
#include "carve.hpp"
#include "heat.hpp"
#include "muzzle.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <set>
#include <map>
#include <functional>

namespace sim {


// ---------- geometry ----------
double polyArea(const std::vector<V2>& p) {
    double a = 0;
    for (size_t i = 0, j = p.size() - 1; i < p.size(); j = i++) a += p[j].x * p[i].y - p[i].x * p[j].y;
    return a / 2;
}
V2 polyCentroid(const std::vector<V2>& p) {
    double a = 0, cx = 0, cy = 0;
    for (size_t i = 0, j = p.size() - 1; i < p.size(); j = i++) {
        double f = p[j].x * p[i].y - p[i].x * p[j].y;
        a += f; cx += (p[j].x + p[i].x) * f; cy += (p[j].y + p[i].y) * f;
    }
    if (std::fabs(a) < 1e-12) {
        V2 s; for (auto& q : p) { s.x += q.x; s.y += q.y; }
        return {s.x / p.size(), s.y / p.size()};
    }
    a /= 2;
    return {cx / (6 * a), cy / (6 * a)};
}
bool inPoly(double x, double y, const std::vector<V2>& p) {
    bool c = false;
    for (size_t i = 0, j = p.size() - 1; i < p.size(); j = i++) {
        double xi = p[i].x, yi = p[i].y, xj = p[j].x, yj = p[j].y;
        if (((yi > y) != (yj > y)) && x < (xj - xi) * (y - yi) / (yj - yi) + xi) c = !c;
    }
    return c;
}
V2 closestOnSeg(V2 p, V2 a, V2 b, double* d2) {
    double dx = b.x - a.x, dy = b.y - a.y, l = dx * dx + dy * dy;
    if (l < 1e-18) l = 1e-18;
    double t = ((p.x - a.x) * dx + (p.y - a.y) * dy) / l;
    t = std::clamp(t, 0.0, 1.0);
    V2 q{a.x + t * dx, a.y + t * dy};
    if (d2) *d2 = (p.x - q.x) * (p.x - q.x) + (p.y - q.y) * (p.y - q.y);
    return q;
}
void interpTable(const std::vector<V2>& tab0, double u, double& val, double& slope) {
    val = 0; slope = 0;
    if (tab0.empty()) return;
    std::vector<V2> t = tab0;
    std::sort(t.begin(), t.end(), [](const V2& a, const V2& b) { return a.x < b.x; });
    if (u <= t.front().x) { val = t.front().y; return; }
    if (u >= t.back().x) { val = t.back().y; return; }
    for (size_t i = 0; i + 1 < t.size(); i++) {
        if (u >= t[i].x && u <= t[i + 1].x) {
            double dx = t[i + 1].x - t[i].x;
            slope = dx > 1e-9 ? (t[i + 1].y - t[i].y) / dx : 0;
            val = t[i].y + slope * (u - t[i].x);
            return;
        }
    }
}

static inline void trigOf(const Body& b) {   // (cos and sin of the body's angle, worked out again only when it turns)
    if (b.trigA != b.a) { b.trigA = b.a; b.trigC = std::cos(b.a); b.trigS = std::sin(b.a); }
}
V2 wpt(const Body& b, V2 l) {
    trigOf(b);
    double c = b.trigC, s = b.trigS;
    return {b.x + c * l.x - s * l.y, b.y + s * l.x + c * l.y};
}
V2 lpt(const Body& b, V2 w) {
    trigOf(b);
    double c = b.trigC, s = b.trigS, dx = w.x - b.x, dy = w.y - b.y;
    return {c * dx + s * dy, -s * dx + c * dy};
}
// A carved slice's cuts: only those that reach its outline (a cut beside it changes nothing), each with its box
void setCavs(Body& x, std::vector<std::vector<V2>> cav) {
    double ox0 = 1e9, oy0 = 1e9, ox1 = -1e9, oy1 = -1e9;
    for (auto& p : x.lp) { ox0 = std::min(ox0, p.x); ox1 = std::max(ox1, p.x); oy0 = std::min(oy0, p.y); oy1 = std::max(oy1, p.y); }
    x.cav.clear(); x.cavBox.clear();
    for (auto& q : cav) {
        std::array<double, 4> bx{1e9, 1e9, -1e9, -1e9};
        for (auto& p : q) { bx[0] = std::min(bx[0], p.x); bx[1] = std::min(bx[1], p.y); bx[2] = std::max(bx[2], p.x); bx[3] = std::max(bx[3], p.y); }
        if (q.size() < 3 || bx[2] < ox0 || bx[0] > ox1 || bx[3] < oy0 || bx[1] > oy1) continue;
        x.cav.push_back(std::move(q)); x.cavBox.push_back(bx);
    }
}
static inline bool inCavity(const Body& A, V2 p) {
    for (size_t i = 0; i < A.cav.size(); i++) {
        const auto& b = A.cavBox[i];
        if (p.x < b[0] || p.x > b[2] || p.y < b[1] || p.y > b[3]) continue;
        if (carve::inConvex(A.cav[i], p)) return true;
    }
    return false;
}
static inline double boxDist2(const std::array<double, 4>& b, V2 p) {   // (squared distance from a point to a box; 0 inside)
    double dx = std::max({b[0] - p.x, 0.0, p.x - b[2]}), dy = std::max({b[1] - p.y, 0.0, p.y - b[3]});
    return dx * dx + dy * dy;
}
double axial(const Body& A, const Body& B, V2 rel0) { return lpt(B, {A.x, A.y}).x - rel0.x; }

Body* Sim::find(const std::string& id) {
    if (id.empty() || id == "world") return &world;
    for (auto& b : bodies) if (b.id == id) return &b;
    return nullptr;
}

V2 designToWorld(const Sim& S, const std::string& id, V2 p) {
    if (id.empty() || id == "world") return p;
    for (auto& b : S.bodies) {
        if (b.id != id) continue;
        if (b.fixed) return p;
        V2 w = wpt(b, {p.x / 1000 - b.x0, p.y / 1000 - b.y0});
        return {w.x * 1000, w.y * 1000};
    }
    return p;
}

// ---------- XPBD primitives ----------
void placePieces(Body& r) {  // welded pieces ride on their root
    double c = std::cos(r.a), s = std::sin(r.a);
    for (Body* p : r.pieces) {
        p->x = r.x + c * p->off.x - s * p->off.y; p->y = r.y + s * p->off.x + c * p->off.y; p->a = r.a + p->aOff;
    }
}
void solve(Body& A0, Body& B0, V2 pA, V2 pB, double nx, double ny, double c) {
    Body& A = A0.root ? *A0.root : A0;  // a welded piece is pushed through its whole assembly
    Body& B = B0.root ? *B0.root : B0;
    if (&A == &B) return;
    double rax = pA.x - A.x, ray = pA.y - A.y, rbx = pB.x - B.x, rby = pB.y - B.y;
    double ca = rax * ny - ray * nx, cb = rbx * ny - rby * nx;
    double w = A.invM + A.invI * ca * ca + B.invM + B.invI * cb * cb;
    if (w <= 0) return;
    double l = c / w;
    A.x += nx * l * A.invM; A.y += ny * l * A.invM; A.a += A.invI * ca * l;
    B.x -= nx * l * B.invM; B.y -= ny * l * B.invM; B.a -= B.invI * cb * l;
    if (A.fixed) { A.rfx += nx * l / H; A.rfy += ny * l / H; }  // what a fixed part soaks up, for the felt recoil
    if (B.fixed) { B.rfx -= nx * l / H; B.rfy -= ny * l / H; }
    if (!A.pieces.empty()) placePieces(A);
    if (!B.pieces.empty()) placePieces(B);
}
// Contacts use a capped version: a tiny part struck by a heavy fast one (a sear hit by a recoiling slide) would
// otherwise be spun further in one step than its stops can catch. Nothing real turns more than ~0.04 rad per
// contact correction in 1/8000 s; anything left over is resolved over the next steps.
static void solveContact(Body& A0, Body& B0, V2 pA, V2 pB, double nx, double ny, double c) {
    Body& A = A0.root ? *A0.root : A0;
    Body& B = B0.root ? *B0.root : B0;
    if (&A == &B) return;
    double rax = pA.x - A.x, ray = pA.y - A.y, rbx = pB.x - B.x, rby = pB.y - B.y;
    double ca = rax * ny - ray * nx, cb = rbx * ny - rby * nx;
    double w = A.invM + A.invI * ca * ca + B.invM + B.invI * cb * cb;
    if (w <= 0) return;
    double l = c / w, rot = std::max(std::fabs(A.invI * ca * l), std::fabs(B.invI * cb * l));
    (void)rot;  // (a cap on the rotation here made stops too soft for fast light parts)
    solve(A0, B0, pA, pB, nx, ny, c);
}
void solveAng(Body& A0, Body& B0, double target) {
    Body& A = A0.root ? *A0.root : A0;
    Body& B = B0.root ? *B0.root : B0;
    if (&A == &B) return;
    double w = A.invI + B.invI;
    if (w <= 0) return;
    double C = A0.a - B0.a - target, l = -C / w;
    A.a += A.invI * l; B.a -= B.invI * l;
    if (!A.pieces.empty()) placePieces(A);
    if (!B.pieces.empty()) placePieces(B);
}
static void solveAxial(Body& A, Body& B, double c) {
    double ax = std::cos(B.a), ay = std::sin(B.a);
    solve(A, B, {A.x, A.y}, {A.x, A.y}, ax, ay, c);
}

// ---------- build ----------
void useChamber(Sim& S, int k) {
    if (k == S.cur || k < 0 || k >= (int)S.chambers.size()) return;
    auto swapIn = [&](Sim::Chamber& c, bool save) {
        if (save) {
            c.BR = S.BR; c.CH = S.CH; c.faceB = S.faceB; c.faceC = S.faceC; c.muzC = S.muzC; c.hasFace = S.hasFace; c.hasMuzzle = S.hasMuzzle;
            c.chambered = S.chambered; c.inTransit = S.inTransit; c.spent = S.spent; c.gripped = S.gripped; c.cycledOpen = S.cycledOpen;
        } else {
            S.BR = c.BR; S.CH = c.CH; S.faceB = c.faceB; S.faceC = c.faceC; S.muzC = c.muzC; S.hasFace = c.hasFace; S.hasMuzzle = c.hasMuzzle;
            S.chambered = c.chambered; S.inTransit = c.inTransit; S.spent = c.spent; S.gripped = c.gripped; S.cycledOpen = c.cycledOpen;
        }
    };
    swapIn(S.chambers[S.cur], true);
    swapIn(S.chambers[k], false);
    // each chamber's own cartridge (a barrel's): moved, not copied
    {
        auto& o = S.chambers[S.cur]; auto& n = S.chambers[k];
        Cartridge live = std::move(S.design.breech.cart);
        S.design.breech.cart = std::move(n.cart); o.cart = std::move(live);
        std::vector<double> r = std::move(S.chamberR);
        S.chamberR = std::move(n.chamberR); o.chamberR = std::move(r);
        o.impulse = S.design.breech.impulse; S.design.breech.impulse = n.impulse;
    }
    S.cur = k;
}
int chamberCount(const Sim& S) { return std::max(1, (int)S.chambers.size()); }
int chamberedCount(Sim& S) {
    int was = S.cur, n = 0;
    for (int k = 0; k < chamberCount(S); k++) { useChamber(S, k); if (S.chambered) n++; }
    useChamber(S, was);
    if (hasCylinder(S)) for (int j = 0; j < (int)S.cyl.size(); j++) if (j != S.cylAt && S.cyl[j] == 1) n++;   // (waiting their turn)
    return n;
}
// ---------- a revolving cylinder: chamber 0's state is the chamber in line; the rest wait in S.cyl
bool hasCylinder(const Sim& S) { return S.design.breech.cylinder.on && S.cyl.size() >= 2; }
void cylinderIndex(Sim& S) {
    if (!hasCylinder(S)) return;
    int was = S.cur;
    useChamber(S, 0);
    if (!S.inTransit) {
        S.cyl[S.cylAt] = S.chambered ? 1 : S.spent ? 2 : 0;
        S.cylAt = (S.cylAt + 1) % (int)S.cyl.size();
        int st = S.cyl[S.cylAt];
        S.chambered = st == 1; S.spent = st == 2; S.gripped = false;
        S.events.push_back({Ev::Index, S.t});
    }
    useChamber(S, was);
}
int cylinderLive(const Sim& S) {
    if (!hasCylinder(S)) return 0;
    int n = 0;
    for (int j = 0; j < (int)S.cyl.size(); j++) if (j != S.cylAt && S.cyl[j] == 1) n++;
    bool liveInLine = S.cur == 0 ? S.chambered : (!S.chambers.empty() && S.chambers[0].chambered);
    return n + (liveInLine ? 1 : 0);
}
int cylinderReload(Sim& S) {
    if (!hasCylinder(S)) return 0;
    int added = (int)S.cyl.size() - cylinderLive(S);
    int was = S.cur;
    useChamber(S, 0);
    for (auto& c : S.cyl) c = 1;
    S.chambered = true; S.spent = false; S.gripped = false; S.inTransit = false;
    useChamber(S, was);
    return added;
}
double cylinderAngle(const Sim& S) {
    if (!hasCylinder(S)) return 0;
    return (S.cylAt + S.cylFrac) * 360.0 / (double)S.cyl.size();
}
// the part that turns it: one chamber each time it has moved its stroke (it turns as the hammer comes back), ready
// again once it has come most of the way home
static void cylinderStep(Sim& S) {
    if (!hasCylinder(S)) return;
    const CylinderDef& cd = S.design.breech.cylinder;
    if (cd.indexBy.empty() || !S.cylBy) { S.cylFrac = 0; return; }
    const Body& P = *S.cylBy;
    double d = S.cylPivot ? std::fabs(P.a) * 180 / 3.14159265358979 : std::hypot(P.x - P.x0, P.y - P.y0) * 1000;
    double stroke = cd.stroke > 0 ? cd.stroke : (S.cylPivot ? 20 : 5);
    if (S.cylArmed) {
        S.cylFrac = std::clamp(d / stroke, 0.0, 1.0);
        if (d >= stroke) { cylinderIndex(S); S.cylArmed = false; S.cylFrac = 0; }
    } else if (d < stroke * 0.3) S.cylArmed = true;
}
bool anyChambered(Sim& S) { return chamberedCount(S) > 0; }
static bool leavesCase(const Sim& S) { return !S.design.breech.cart.burnsAway(); }  // caseless, paper and muzzle loads burn away
static void fireChamber(Sim& S) {  // the chamber that's swapped in goes off
    if (S.barrelC > heat::FAILS) {   // too hot: the primer cooks soft, the powder burns wrong: this one may not go
        S.heatRng ^= S.heatRng << 13; S.heatRng ^= S.heatRng >> 17; S.heatRng ^= S.heatRng << 5;
        if ((S.heatRng & 0xFFFF) / 65536.0 < std::min(0.6, (S.barrelC - heat::FAILS) / 250)) {
            S.malfCount[(int)Malf::Overheated]++; S.events.push_back({Ev::Malfunction, S.t}); S.events.push_back({Ev::Click, S.t});
            S.heatMisfires++;
            return;
        }
    }
    S.barrelC += S.barrelPer;
    S.shotPower = 1;
    S.fireT = S.t;
    if (!S.chambers.empty()) S.chambers[S.cur].shotT = S.t;
    S.chambered = false; S.spent = leavesCase(S); S.shots++; S.recoilPeak = 0; S.recoilImpulse = 0;
    if (muzzle::isMuzzle(S, S.cur)) muzzle::shot(S);   // what was down the bore: its own push and what it throws
    S.events.push_back({Ev::Bang, S.t});
    // designed lugs too small for the push: they shear, and nothing holds the bolt any more
    for (auto& J : S.joints)
        if (J.type == JT::AutoLug && J.engaged && !J.broken && J.strength > 0 && J.strength < 1) {
            J.broken = true;
            if (S.malf == Malf::None) { S.malf = Malf::LugsSheared; S.malfCount[(int)Malf::LugsSheared]++; S.events.push_back({Ev::Malfunction, S.t}); }
        }
}
// The hammer or striker comes down on the chamber that's swapped in: a cartridge's primer, or a percussion cap on its
// nipple (no cap: a click; a cap and nothing to light, or a cap that fails: just the cap's pop). True if it fired.
static bool strike(Sim& S) {
    if (muzzle::needsCap(S, S.cur)) {
        int ci = muzzle::capIndex(S, S.cur);
        if (ci < 0 || ci >= (int)S.capped.size() || !S.capped[ci]) { S.events.push_back({Ev::Click, S.t}); return false; }
        S.capped[ci] = 0;
        if (!S.chambered || muzzle::capFails(S)) {
            if (S.chambered) { S.malfCount[(int)Malf::LightStrike]++; S.events.push_back({Ev::Malfunction, S.t}); }
            S.events.push_back({Ev::Cap, S.t});
            return false;
        }
    }
    if (S.chambered) { fireChamber(S); return true; }
    S.events.push_back({Ev::Click, S.t});
    return false;
}
static constexpr int MAX_SPAWNED = 200;  // magazines and loose rounds added during a test
static void reshapeRolled(Body& b);
void resample(Body& b);
std::unique_ptr<Sim> finishBuild(std::unique_ptr<Sim>& S);
double searPoint(const BreechDef& br) {   // mm open where an open bolt's sear holds it: by default, far enough back to pick up a round
    if (br.cockAt > 0) return br.cockAt;
    return br.physicalFeed ? br.cart.oal + 6 : br.feed + 2;   // (simplified feeding takes a round once open `feed` mm)
}

double holdPoint(const BreechDef& br) {
    if (br.holdAt > 0) return br.holdAt;
    return br.physicalFeed ? br.cart.oal + 6 : br.feed + 2;
}

std::unique_ptr<Sim> build(const Design& design) {
    auto S = std::make_unique<Sim>();
    S->cheatFeed = cheats().autoFeed; S->cheatForce = cheats().bruteForce;
    if (S->cheatForce) S->handStrength = 3000;   // (the unseen hand doesn't give up)
    S->design = design;
    syncBarrels(S->design);  // barrels drawn with the Barrel tool set the chambers and muzzles
    sideMagsForSim(S->design);   // magazines swung out to the side: fed across the gun
    if (S->design.energy.on) {   // an energy weapon: no cartridge in the physics; its parts are its looks, held as drawn
        S->design.breech.on = false; S->design.breech.hasFace = false; S->design.breech.hasMuzzle = false;
        for (auto& b : S->design.bodies) { b.fixed = true; b.magazine = false; }   // (no rounds anywhere in it)
        S->design.joints.clear();
    }
    S->fcgOk = hasFireControl(S->design);
    if (S->design.breech.on) { heat::Barrel hb = heat::barrel(S->design); S->barrelPer = hb.perShot; S->barrelCool = hb.cool; }
    Sim& s = *S;
    s.world.id = "world";
    s.bodies.reserve(s.design.bodies.size() + MAX_SPAWNED);  // body pointers must stay valid as magazines and rounds spawn
    s.groundY = groundLevelMM(s.design) / 1000;
    for (auto& d : s.design.bodies) carve::syncRound(d);  // a round part's thickness is its diameter
    for (auto& d : s.design.bodies) {
        Body b;
        if (!makeBody(d, b)) continue;
        if ((d.carves.empty() && !d.round && !carve::tilted(d) && !depthShaped(d) && !meshShaped(d) && !carve::hollowOn(d)) || d.rollOn || d.magazine) { s.bodies.push_back(b); continue; }
        // carved: one body per depth slice, welded into one part. The thickest-in-material slice keeps the part's id.
        std::vector<Body> sl;
        double vol = 0;
        std::vector<V2> plain = outlineOf(d);
        for (auto& c : carve::slices(d))
        for (auto& shape : c.outlines.empty() ? std::vector<std::vector<V2>>{plain} : c.outlines) {  // (a round part's slab can be in pieces)
            double area, J; V2 cen;
            if (!carve::material(shape, c.cav, area, cen, J) || area < 0.5) continue;
            // every slice keeps the part's own reference point (the outline's centre), so the part draws and joins
            // as before; like welded pieces, the small shift of the centre of mass is left out
            Body x = b;
            double t = c.z1 - c.z0, cx = b.x0 * 1000, cy = b.y0 * 1000;
            x.lp.clear();
            for (auto& p : shape) x.lp.push_back({(p.x - cx) / 1000, (p.y - cy) / 1000});
            {
                std::vector<std::vector<V2>> lc;
                for (auto& q : c.cav) {
                    std::vector<V2> lq;
                    for (auto& p : q) lq.push_back({(p.x - cx) / 1000, (p.y - cy) / 1000});
                    lc.push_back(lq);
                }
                setCavs(x, std::move(lc));
            }
            double off2 = (cen.x - cx) * (cen.x - cx) + (cen.y - cy) * (cen.y - cy);
            const double dens = densityOf(d);   // (its material)
            x.m = area * t * dens;
            x.I = std::max((J + area * off2) * t * dens * 1e-6, x.m * 0.004 * 0.004);
            x.invM = x.fixed ? 0 : 1 / x.m;
            x.invI = x.fixed ? 0 : 1 / x.I;
            x.z = (c.z0 + c.z1) / 2000; x.zh = t / 2000;
            resample(x);
            vol += area * t;
            sl.push_back(x);
        }
        if (sl.empty()) continue;  // carved away completely
        if (d.mass <= 0 && vol > 0) if (double bv = boreVolume(d); bv > 0) {   // (0.10.17) a weighed barrel: its bore isn't steel
            double f = std::max(0.1, 1 - bv / vol);
            for (auto& x : sl) { x.m *= f; x.I = std::max(x.I * f, x.m * 0.004 * 0.004); if (!x.fixed) { x.invM = 1 / x.m; x.invI = 1 / x.I; } }
        }
        if (d.mass > 0) for (auto& x : sl) {  // the player set the weight: share it out by volume
            const double dens = densityOf(d);
            double f = (x.m / dens) / vol;
            x.m = d.mass / 1000 * f; x.I = std::max(x.I * (d.mass / 1000) / (vol * dens), x.m * 0.004 * 0.004);
            x.invM = x.fixed ? 0 : 1 / x.m; x.invI = x.fixed ? 0 : 1 / x.I;
        }
        size_t main = 0;
        for (size_t k = 1; k < sl.size(); k++) if (sl[k].m > sl[main].m) main = k;
        for (size_t k = 0, n = 0; k < sl.size(); k++) {
            if (k == main) continue;
            sl[k].id = d.id + "~" + std::to_string(++n);
            sl[k].slice = true;
        }
        std::swap(sl[0], sl[main]);  // the part itself first
        for (auto& x : sl) s.bodies.push_back(x);
    }
    return finishBuild(S);
}

bool makeBody(const BodyDef& d, Body& b) {
    {
        std::vector<V2> shape = outlineOf(d);
        double A = std::fabs(polyArea(shape));
        if (A < 1 || shape.size() < 3) return false;
        V2 c = polyCentroid(shape);
        b.d = &d; b.id = d.id; b.fixed = d.fixed; b.damp = d.damp;
        for (auto& p : shape) b.lp.push_back({(p.x - c.x) / 1000, (p.y - c.y) / 1000});
        b.m = d.mass > 0 ? d.mass / 1000 : A * (d.thick > 0 ? d.thick : 10) * densityOf(d);
        double sig = b.m / (A * 1e-6), num = 0;
        for (size_t i = 0; i < b.lp.size(); i++) {
            V2 p1 = b.lp[i], p2 = b.lp[(i + 1) % b.lp.size()];
            num += (p1.x * p2.y - p2.x * p1.y) * (p1.x * p1.x + p1.x * p2.x + p2.x * p2.x + p1.y * p1.y + p1.y * p2.y + p2.y * p2.y);
        }
        b.I = std::fabs(sig * num / 12);
        b.I = std::max(b.I, b.m * 0.004 * 0.004);  // tiny parts (sears, plungers) get at least a 4 mm radius of gyration
        double ymin = 1e9, ymax = -1e9;
        for (auto& p : b.lp) { ymin = std::min(ymin, p.y); ymax = std::max(ymax, p.y); }
        double r = std::max(0.002, (ymax - ymin) / 2);
        b.Ir = 0.5 * b.m * r * r;
        b.invM = b.fixed ? 0 : 1 / b.m;
        b.invI = b.fixed ? 0 : 1 / b.I;
        b.invIr = (d.rollOn && !b.fixed) ? 1 / b.Ir : 0;
        b.rmin = d.rollOn ? d.rollMin * D2R : 0;
        b.rmax = d.rollOn ? d.rollMax * D2R : 0;
        resample(b);
        b.x = b.x0 = c.x / 1000; b.y = b.y0 = c.y / 1000;
        b.z = d.z / 1000; b.zh = std::max(0.5, d.thick) / 2000; b.zBuilt = b.z;
        b.isMag = d.magazine && !d.fixed && !d.magFixed;
        b.builtInMag = d.magazine && d.magFixed;
        b.rounds = (b.isMag || b.builtInMag) ? d.magCap : 0;
    }
    return true;
}

std::unique_ptr<Sim> finishBuild(std::unique_ptr<Sim>& S) {
    Sim& s = *S;
    auto anc = [](const Body& b, V2 p) { return V2{p.x / 1000 - b.x0, p.y / 1000 - b.y0}; };
    auto rel = [](const Body& B, const Body& A) { return V2{A.x0 - B.x0, A.y0 - B.y0}; };
    std::set<std::string> welded;
    for (size_t i = 0; i < s.design.joints.size(); i++) {
        const JointDef& j = s.design.joints[i];
        Body* A = s.find(j.a);
        Body* B = s.find(j.b);
        if (!A || !B || A == B) continue;
        Joint J; J.j = &j; J.defIndex = (int)i; J.A = A; J.B = B;
        if (j.type == "pin" || j.type == "weld") {
            J.type = j.type == "pin" ? JT::Pin : JT::Weld;
            J.la = anc(*A, j.p); J.lb = anc(*B, j.p);
            welded.insert(A->id + "|" + B->id); welded.insert(B->id + "|" + A->id);
        } else if (j.type == "track") {
            if (j.path.size() < 2) continue;
            J.type = JT::Track; J.la = anc(*A, j.p);
            for (auto& p : j.path) J.path.push_back(anc(*B, p));
        } else if (j.type == "spring") {
            J.type = JT::Spring; J.la = anc(*A, j.pa); J.lb = anc(*B, j.pb);
            if (j.kind == "leaf") {  // push direction: perpendicular to the leaf, in the root part's frame
                double dx = j.pb.x - j.pa.x, dy = j.pb.y - j.pa.y, l = std::hypot(dx, dy);
                if (l < 1e-9) l = 1;
                J.nrm = {-dy / l, dx / l};
                if (j.flip) J.nrm = {-J.nrm.x, -J.nrm.y};
                J.rel0 = anc(*A, j.pb);  // where the leaf tip sits, carried by the root part
            }
        } else if (j.type == "magwell") {
            if (j.path.size() < 2 || !A->isMag || s.mwIdx >= 0) continue;
            J.type = JT::Magwell; J.la = anc(*A, j.p);
            for (auto& p : j.path) J.path.push_back(anc(*B, p));
            for (size_t k = 0; k < j.path.size(); k++) J.pathAng.push_back((k < j.pathAng.size() ? j.pathAng[k] : 0) * D2R);
            J.attached = true; J.latched = true;
            s.mwIdx = (int)s.joints.size();
            s.magTmpl = A->d;
            J.R = j.rel.empty() ? nullptr : s.find(j.rel);
            if (J.R == &s.world) J.R = nullptr;
            welded.insert(A->id + "|" + B->id); welded.insert(B->id + "|" + A->id);
        } else if (j.type == "cam" || j.type == "lug" || j.type == "latch") {
            J.type = j.type == "cam" ? JT::Cam : j.type == "lug" ? JT::Lug : JT::Latch;
            J.rel0 = rel(*B, *A);
            if (J.type == JT::Latch) { J.R = s.find(j.rel); if (J.R == &s.world) J.R = nullptr; if (J.R) { J.relR0 = rel(*B, *J.R); J.relRA0 = rel(*A, *J.R); } }
        } else continue;
        s.joints.push_back(J);
        if (j.type == "pin")   // further parts on this pin: each held to the first part at the same point
            for (auto& m : j.more) {
                Body* C = s.find(m);
                if (!C || C == A) continue;
                Joint K = J; K.B = C; K.lb = anc(*C, j.p);
                s.joints.push_back(K);
                for (Body* X : {A, B, C}) for (Body* Y : {A, B, C}) if (X != Y) welded.insert(X->id + "|" + Y->id);
                for (auto& m2 : j.more) if (Body* E = s.find(m2)) if (E != C) welded.insert(C->id + "|" + E->id);
            }
    }
    // (0.9.7) A bolt that turns locks when it's turned shut, whatever else is drawn: it holds at home and can't be pulled
    // back (or blown back by a shot) until it has turned far enough to free its lugs, and it can't be turned shut
    // anywhere but home. Drawn lugs still lock it as before; a lug joint of the player's own replaces this.
    for (auto& b : s.bodies) {
        const BodyDef* d = b.d;
        if (!d || !d->rollOn || b.fixed || b.invIr <= 0 || b.root || b.slice) continue;
        // (a bolt: marked as one, the breech, or with a bolt handle. A barrel that turns, say, locks the way its joints say)
        if (!(d->bolt || d->handle > 0 || (s.design.breech.on && s.design.breech.breech == d->id))) continue;
        bool own = false;
        for (auto& j : s.design.joints) if (j.type == "lug" && j.a == d->id) own = true;
        // lugs drawn as parts welded to it (solid ones that turn with it) lock it by their shape instead
        auto solidPiece = [&](const std::string& id) {
            int k = s.design.bodyIndex(id);
            return k >= 0 && !s.design.bodies[k].fixed && s.design.bodies[k].layer != "none";
        };
        for (auto& j : s.design.joints)
            if (j.type == "weld" && ((j.a == d->id && solidPiece(j.b)) || (j.b == d->id && solidPiece(j.a)))) own = true;
        if (!d->weld.empty())
            for (auto& o : s.design.bodies) if (&o != d && o.weld == d->weld && solidPiece(o.id)) own = true;
        bool camHead = false;   // (a straight pull's head: it locks to the receiver whatever's welded on; its body turns it)
        for (auto& j : s.design.joints) if (j.type == "cam" && j.a == d->id) camHead = true;
        if (own && !d->lugs.on && !camHead) continue;   // (lugs designed in the Bolt tab lock it whatever else is welded on)
        bool ownJoint = false;
        for (auto& j : s.design.joints) if (j.type == "lug" && j.a == d->id) ownJoint = true;
        if (ownJoint) continue;
        // what it rides on: its track's part, else the chamber's part
        const JointDef* tr = nullptr;
        for (auto& j : s.design.joints) if (j.type == "track" && j.a == d->id) { tr = &j; break; }
        Body* B = tr ? s.find(tr->b) : s.find(s.design.breech.chamber);
        // (riding in a part that moves itself: a straight pull's head in its bolt body. It locks into what's fixed:
        // the chamber's part, home where it's drawn)
        if (B && B != &s.world && !B->fixed) { B = s.find(s.design.breech.chamber); tr = nullptr; }
        if (!B || B == &b) B = &s.world;
        auto jd = std::make_unique<JointDef>();
        jd->type = "autolug"; jd->a = d->id; jd->b = B == &s.world ? "world" : B->id;
        Joint J; J.j = jd.get(); J.A = &b; J.B = B; J.type = JT::AutoLug;
        J.rel0 = rel(*B, b);
        if (tr && tr->path.size() >= 2) {   // home: the end of its track toward the muzzle (it may be drawn open)
            const BreechDef& br = s.design.breech;
            double fwd = br.muzzle.x >= br.face.x ? 1 : -1, best = 0;
            bool first = true;
            for (auto& p : tr->path) { double dx = (p.x - tr->p.x) / 1000; if (first || dx * fwd > best * fwd) best = dx; first = false; }
            J.rel0.x += best;
        }
        J.un = boltUnlockDeg(*d) * D2R;
        J.strength = lugStrength(s.design, *d);
        J.raceway = camHead;
        s.autoJoints.push_back(std::move(jd));
        s.joints.push_back(J);
    }
    for (auto& am : s.design.addMass) {   // attachments fitted to the gun: their weight on the part they ride on
        Body* b = s.find(am.first);
        if (!b || b == &s.world || am.second <= 0) continue;
        double m = am.second / 1000;
        b->m += m; b->I += m * 0.03 * 0.03;   // (about 30 mm off its middle)
        if (!b->fixed) { b->invM = 1 / b->m; b->invI = 1 / b->I; }
    }
    {   // welded parts become rigid assemblies: union the weld groups, pick a root, fold the pieces' mass into it
        std::vector<int> grp(s.bodies.size());
        for (size_t i = 0; i < grp.size(); i++) grp[i] = (int)i;
        std::function<int(int)> top = [&](int i) { return grp[i] == i ? i : grp[i] = top(grp[i]); };
        auto idx = [&](Body* b) { return b == &s.world ? -1 : (int)(b - s.bodies.data()); };
        {   // welded parts (the same weld tag) are one solid piece
            std::map<std::string, int> first;
            for (size_t i = 0; i < s.bodies.size(); i++) {
                const BodyDef* d = s.bodies[i].d;
                if (!d || d->weld.empty() || s.bodies[i].slice || !s.bodies[i].tmpl.empty()) continue;
                auto it = first.find(d->weld);
                if (it == first.end()) first[d->weld] = (int)i;
                else grp[top((int)i)] = top(it->second);
            }
        }
        for (size_t i = 0; i < s.bodies.size(); i++) {  // a carved part's slices are one solid
            if (!s.bodies[i].slice) continue;
            Body* m = s.find(s.bodies[i].d->id);
            if (m) grp[top((int)i)] = top(idx(m));
        }
        for (auto& J : s.joints) {
            if (J.type != JT::Weld) continue;
            int a = idx(J.A), b = idx(J.B);
            if (a < 0 || b < 0) continue;
            grp[top(a)] = top(b);
            J.merged = true;
        }
        std::map<int, int> rootOf;
        for (size_t i = 0; i < s.bodies.size(); i++) {
            int g = top((int)i);
            auto it = rootOf.find(g);
            if (it == rootOf.end()) { rootOf[g] = (int)i; continue; }
            Body& cur = s.bodies[it->second]; Body& b = s.bodies[i];
            auto rank = [](const Body& x) { return (x.fixed ? 1e6 : 0) + (x.invIr > 0 ? 1e3 : 0) + x.m; };
            if (rank(b) > rank(cur)) it->second = (int)i;
        }
        for (size_t i = 0; i < s.bodies.size(); i++) {
            Body& r = s.bodies[rootOf[top((int)i)]];
            Body& p = s.bodies[i];
            if (&r == &p) continue;
            p.root = &r;
            p.off = {p.x0 - r.x0, p.y0 - r.y0};
            r.pieces.push_back(&p);
            if (r.fixed) { p.fixed = true; p.invM = p.invI = p.invIr = 0; continue; }
            double d2 = p.off.x * p.off.x + p.off.y * p.off.y;
            r.I += p.I + p.m * d2;
            if (r.invIr > 0) r.Ir += p.m * ((p.y0 - r.y0) * (p.y0 - r.y0) + (p.z - r.z) * (p.z - r.z));
            r.m += p.m;
            r.invM = 1 / r.m; r.invI = 1 / r.I;
            if (r.invIr > 0) r.invIr = 1 / r.Ir;
            p.fixed = false; p.invM = p.invI = p.invIr = 0;
        }
    }
    for (auto& b : s.bodies) b.zBuilt = b.z;
    for (auto& b : s.bodies) {   // parts that slide across the gun: their whole welded piece goes
        if (b.fixed || !b.d || (b.d->acrossMin == 0 && b.d->acrossMax == 0)) continue;
        Body& r = b.root ? *b.root : b;
        if (!r.fixed && r.invIr <= 0) r.zFree = true;   // (not a turning bolt: its pieces' depth comes from its roll)
    }
    for (auto& b : s.bodies) {   // (0.10.17) parts that swing out across the gun about a hinge: their whole welded piece goes
        if (b.fixed || !b.d || !b.d->swing.on || b.isMag) continue;
        Body& r = b.root ? *b.root : b;
        if (r.fixed || r.invIr > 0 || r.swDef) continue;
        r.swDef = b.d;
        const auto& sg = b.d->swing;
        double ux = std::cos(sg.dir * D2R), uy = std::sin(sg.dir * D2R), nx = -uy, ny = ux, za = sg.z / 1000;
        V2 a{sg.at.x / 1000, sg.at.y / 1000};
        double own = r.m;
        for (Body* p : r.pieces) own -= p->m;
        auto add = [&](const Body& q, double m) {
            double rr = (q.x - a.x) * nx + (q.y - a.y) * ny, dz = q.z - za;
            // about the hinge: its middle's distance, its own spread in the side view (from I) and through its thickness
            double spread = q.m > 0 ? q.I / q.m : 0;
            r.swI += m * (rr * rr + dz * dz + spread * 0.5 + q.zh * q.zh / 3);
        };
        add(r, std::max(own, 1e-5));
        for (Body* p : r.pieces) add(*p, p->m);
        r.swI = std::max(r.swI, 1e-9);
    }
    auto zCan = [](const Body& x) { const Body& r = x.root ? *x.root : x; return r.zFree || x.isMag; };
    for (size_t i = 0; i < s.bodies.size(); i++)
        for (size_t k = i + 1; k < s.bodies.size(); k++) {
            Body& a = s.bodies[i]; Body& b = s.bodies[k];
            if (a.fixed && b.fixed) continue;
            if ((a.root ? a.root : &a) == (b.root ? b.root : &b)) continue;  // one rigid assembly
            const std::string& la = a.d->layer; const std::string& lb = b.d->layer;
            if (la == "none" || lb == "none") continue;
            bool share = false;  // a part can sit on several layers ("AB")
            for (char c : la) if (c >= 'A' && c <= 'C' && lb.find(c) != std::string::npos) share = true;
            if (!share) continue;
            if (!a.rollParent && !b.rollParent && !zCan(a) && !zCan(b) && std::fabs(a.z - b.z) >= a.zh + b.zh - 1e-5) continue;  // side by side in depth: they never meet
            if (welded.count(a.id + "|" + b.id)) continue;
            s.pairs.push_back({&a, &b});
        }
    for (auto& bb : s.bodies) {  // pieces of a rotating bolt turn with it
        Body* ch = &bb;
        Body* par = ch->root;
        if (!par || par->invIr <= 0 || ch->fixed) continue;
        ch->rollParent = par;
        ch->lp0 = ch->lp; ch->z0 = ch->z; ch->zh0 = ch->zh;
        ch->axisDy = ch->y0 - par->y0;  // drawn level: the bolt's axis runs through its centre
        ch->axisDz = ch->z - par->z;
        ch->rollShaped = 1e9;
        reshapeRolled(*ch);
    }
    const BreechDef& br = s.design.breech;
    if (br.on) {
        s.BR = s.find(br.breech);
        if (s.BR == &s.world) s.BR = nullptr;
        s.CH = s.find(br.chamber);
        if (!s.CH) s.CH = &s.world;
        if (s.BR && br.hasFace) { s.hasFace = true; s.faceB = anc(*s.BR, br.face); s.faceC = anc(*s.CH, br.face); }
        if (br.hasMuzzle) { s.hasMuzzle = true; s.muzC = anc(*s.CH, br.muzzle); }
        s.chambered = br.loaded;
        s.chambers.assign(1 + br.more.size(), Sim::Chamber());
        for (size_t k = 0; k < br.more.size(); k++) {  // the further chambers
            const ChamberDef& cd = br.more[k];
            Sim::Chamber& c = s.chambers[k + 1];
            c.BR = s.find(cd.breech.empty() ? br.breech : cd.breech);
            if (c.BR == &s.world) c.BR = nullptr;
            c.CH = s.find(cd.chamber);
            if (!c.CH) c.CH = &s.world;
            if (c.BR) { c.hasFace = true; c.faceB = anc(*c.BR, cd.face); c.faceC = anc(*c.CH, cd.face); }
            if (cd.hasMuzzle) { c.hasMuzzle = true; c.muzC = anc(*c.CH, cd.muzzle); }
            c.chambered = cd.loaded;
            c.cart = cd.ownCart ? cd.cart : br.cart;
            c.impulse = cd.ownCart && br.cartImpulse ? std::round(std::max(0.0, ventShot(c.cart, br.venturi).push) * 100) / 100 : br.impulse;
        }
        s.rounds = br.rounds;
        s.feedMode = br.feedMode;
        if (br.cylinder.on) {   // a revolving cylinder: every chamber loaded (or none), the first in line
            s.cyl.assign(std::clamp(br.cylinder.chambers, 2, 12), br.loaded ? 1 : 0);
            s.cylAt = 0;
            if (!br.cylinder.indexBy.empty()) {
                Body* p = s.find(br.cylinder.indexBy);
                s.cylBy = p == &s.world ? nullptr : p;
                for (auto& j : s.design.joints) if (j.type == "pin" && (j.a == br.cylinder.indexBy || j.b == br.cylinder.indexBy)) s.cylPivot = true;
            }
        }
        if (br.ignition == "striker" && !br.striker.empty()) {
            s.STR = s.find(br.striker);
            if (s.STR == &s.world) s.STR = nullptr;
            if (s.STR) { s.strikerIgnition = true; s.strTip = anc(*s.STR, br.strikerTip); }
        }
        s.gas.assign(br.gas.size(), Sim::GasRun());
        for (size_t i = 0; i < br.gas.size(); i++) {
            Body* p = s.find(br.gas[i].piston);
            s.gas[i].P = p == &s.world ? nullptr : p;
        }
    }
    for (auto& b : s.bodies) {  // controls bound to keys
        const BodyDef& d = *b.d;
        if (d.ctrl == "none" || d.key == "none" || b.fixed || b.slice) continue;
        Pusher p; p.b = &b; p.l = anc(b, d.ctrlPt);
        p.dx = std::cos(d.ctrlDir * D2R); p.dy = std::sin(d.ctrlDir * D2R);
        p.force = d.ctrlForce; p.key = d.key;
        if (p.key == "empty") s.hasEmptyKey = true;
        s.pushers.push_back(p);
    }
    cartridgeSetup(s);
    for (int k = 1; k < chamberCount(s); k++) { useChamber(s, k); cartridgeSetup(s); }  // each chamber cut for its own round
    useChamber(s, 0);
    if (s.BR) {  // does a spring close the breech? then an action stuck open is a jam, not a bolt left open
        Body* br = s.BR->root ? s.BR->root : s.BR;
        for (auto& J : s.joints)
            if (J.type == JT::Spring && ((J.A->root ? J.A->root : J.A) == br || (J.B->root ? J.B->root : J.B) == br)) s.breechSprung = true;
        for (auto& g : s.gas) {   // a gas piston with a spring to bring it back: the gun loads itself (the piston works the breech)
            if (!g.P || g.P->fixed) continue;
            Body* pr = g.P->root ? g.P->root : g.P;
            for (auto& J : s.joints)
                if (J.type == JT::Spring && ((J.A->root ? J.A->root : J.A) == pr || (J.B->root ? J.B->root : J.B) == pr)) s.breechSprung = true;
        }
    }
    if (br.on && br.openBolt && !s.strikerIgnition && s.BR && s.hasFace && s.CH) {
        // an open bolt starts as it would be carried: back on the sear, the chamber empty
        Body& R = s.BR->root ? *s.BR->root : *s.BR;
        V2 u = br.hasMuzzle ? V2{br.muzzle.x - br.face.x, br.muzzle.y - br.face.y} : V2{1, 0};
        double l = std::hypot(u.x, u.y); if (l < 1e-9) { u = {1, 0}; l = 1; }
        double back = (searPoint(br) + 0.5) / 1000;
        R.x -= u.x / l * back; R.y -= u.y / l * back; R.px = R.x; R.py = R.y;
        if (!R.pieces.empty()) placePieces(R);
        s.chambered = false; s.searHeld = true; s.searUp = true;
    }
    muzzle::setup(s);   // muzzle-loaded chambers and percussion caps (nothing for other guns)
    return std::move(S);
}

// ---------- parts that turn with a bolt ----------
static std::vector<V2> hull(std::vector<V2> p) {
    std::sort(p.begin(), p.end(), [](V2 a, V2 b) { return a.x < b.x || (a.x == b.x && a.y < b.y); });
    if (p.size() < 3) return p;
    std::vector<V2> h(2 * p.size());
    size_t k = 0;
    auto cr = [](V2 o, V2 a, V2 b) { return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x); };
    for (size_t i = 0; i < p.size(); i++) { while (k >= 2 && cr(h[k - 2], h[k - 1], p[i]) <= 0) k--; h[k++] = p[i]; }
    for (size_t i = p.size() - 1, t = k + 1; i > 0; i--) { while (k >= t && cr(h[k - 2], h[k - 1], p[i - 1]) <= 0) k--; h[k++] = p[i - 1]; }
    h.resize(k - 1);
    return h;
}
// Contact points along the outline: about 40 round a small part (a sear nose has millimetre faces),
// never further apart than 2.5 mm on big ones.
static constexpr double CONTACT_REACH = 0.005;   // deeper than this (m) a point isn't pushed out (see contacts)
static void buildAccel(Body& b) {
    b.acc = Body::Accel{};
    const size_t n = b.lp.size();
    if (n < 48) return;   // few edges: checking them all is quicker
    double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
    for (auto& p : b.lp) { x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); y0 = std::min(y0, p.y); y1 = std::max(y1, p.y); }
    auto& A = b.acc;
    const double R = CONTACT_REACH;
    A.x0 = x0 - R; A.y0 = y0 - R;
    double w = x1 - x0 + 2 * R, h = y1 - y0 + 2 * R;
    A.cell = std::max({0.001, w / 96, h / 96});
    A.gw = std::max(1, (int)std::ceil(w / A.cell)); A.gh = std::max(1, (int)std::ceil(h / A.cell));
    A.near.assign((size_t)A.gw * A.gh, {});
    A.close.assign((size_t)A.gw * A.gh, {});
    A.tight = 0.0005;
    A.nb = std::clamp((int)n / 4, 8, 1024);
    A.band = std::max(1e-6, (y1 - y0) / A.nb);
    A.bands.assign(A.nb, {});
    for (size_t i = 0; i < n; i++) {
        V2 p = b.lp[i], q = b.lp[(i + 1) % n];
        int c0 = std::clamp((int)std::floor((std::min(p.x, q.x) - R - A.x0) / A.cell), 0, A.gw - 1);
        int c1 = std::clamp((int)std::floor((std::max(p.x, q.x) + R - A.x0) / A.cell), 0, A.gw - 1);
        int r0 = std::clamp((int)std::floor((std::min(p.y, q.y) - R - A.y0) / A.cell), 0, A.gh - 1);
        int r1 = std::clamp((int)std::floor((std::max(p.y, q.y) + R - A.y0) / A.cell), 0, A.gh - 1);
        for (int r = r0; r <= r1; r++)
            for (int c = c0; c <= c1; c++) A.near[(size_t)r * A.gw + c].push_back((int)i);
        const double T = A.tight;
        c0 = std::clamp((int)std::floor((std::min(p.x, q.x) - T - A.x0) / A.cell), 0, A.gw - 1);
        c1 = std::clamp((int)std::floor((std::max(p.x, q.x) + T - A.x0) / A.cell), 0, A.gw - 1);
        r0 = std::clamp((int)std::floor((std::min(p.y, q.y) - T - A.y0) / A.cell), 0, A.gh - 1);
        r1 = std::clamp((int)std::floor((std::max(p.y, q.y) + T - A.y0) / A.cell), 0, A.gh - 1);
        for (int r = r0; r <= r1; r++)
            for (int c = c0; c <= c1; c++) A.close[(size_t)r * A.gw + c].push_back((int)i);
        int b0 = std::clamp((int)std::floor((std::min(p.y, q.y) - y0) / A.band), 0, A.nb - 1);
        int b1 = std::clamp((int)std::floor((std::max(p.y, q.y) - y0) / A.band), 0, A.nb - 1);
        for (int k = b0; k <= b1; k++) A.bands[k].push_back((int)i);
    }
    A.y0band = y0;
    A.lb[0] = x0; A.lb[1] = y0; A.lb[2] = x1; A.lb[3] = y1;
    A.n = n;
}
void resample(Body& b) {
    buildAccel(b);
    double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
    for (auto& p : b.lp) { x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); y0 = std::min(y0, p.y); y1 = std::max(y1, p.y); }
    double step = std::clamp(std::max(x1 - x0, y1 - y0) / 20, 0.0004, 0.0025);
    b.samples.clear();
    // parts drawn with more corners than the old limit (32): a corner that barely bends gets no point of its own
    // unless the last one is a step away, so a finely drawn curve costs no more than a coarse one. (Not rounds and
    // cases, made on the bench as "round#..." and "case#...": their outlines come from the cartridge and stay as they were.)
    const bool thin = b.d && b.d->pts.size() > 32 && b.d->id.find('#') == std::string::npos;
    const size_t N = b.lp.size();
    V2 last{1e9, 1e9};
    for (size_t i = 0; i < N; i++) {
        V2 p = b.lp[i], q = b.lp[(i + 1) % N];
        int n = std::max(1, (int)std::ceil(std::hypot(q.x - p.x, q.y - p.y) / step));
        for (int k = 0; k < n; k++) {
            V2 s{p.x + (q.x - p.x) * k / n, p.y + (q.y - p.y) * k / n};
            if (thin && k == 0) {
                V2 o = b.lp[(i + N - 1) % N];
                double ax = p.x - o.x, ay = p.y - o.y, bx = q.x - p.x, by = q.y - p.y, la = std::hypot(ax, ay), lb = std::hypot(bx, by);
                double turn = la > 0 && lb > 0 ? std::fabs(std::atan2(ax * by - ay * bx, ax * bx + ay * by)) : 1;
                if (turn < 0.1 && std::hypot(s.x - last.x, s.y - last.y) < step) continue;   // under about 6 degrees
            }
            b.samples.push_back(s); last = s;
        }
    }
    if (b.cav.empty()) return;
    // carved: the outline only where it wasn't cut away, plus the walls of the cuts where they are in the part
    std::vector<V2> keep;
    for (auto& p : b.samples) {
        bool cut = false;
        for (auto& c : b.cav) if (carve::inConvex(c, p)) { cut = true; break; }
        if (!cut) keep.push_back(p);
    }
    for (auto& c : b.cav)
        for (size_t i = 0; i < c.size(); i++) {
            V2 p = c[i], q = c[(i + 1) % c.size()];
            int n = std::max(1, (int)std::ceil(std::hypot(q.x - p.x, q.y - p.y) / step));
            for (int k = 0; k < n; k++) {
                V2 s{p.x + (q.x - p.x) * k / n, p.y + (q.y - p.y) * k / n};
                if (!inPoly(s.x, s.y, b.lp)) continue;
                bool other = false;
                for (auto& c2 : b.cav) if (&c2 != &c && carve::inConvex(c2, s)) { other = true; break; }
                if (!other) keep.push_back(s);
            }
        }
    b.samples.swap(keep);
}
// Seen from the side, a lug turning about the bore swings up and over and moves across in depth. Each point of the
// part, at its near and far faces, is turned about the bolt's axis; the side outline is their hull and the depth
// range their spread. (Parts that turn with a bolt are treated as convex.)
static void reshapeRolled(Body& b) {
    double th = b.rollParent->roll;
    if (std::fabs(th - b.rollShaped) < 0.003 && !b.lp.empty()) return;
    b.rollShaped = th;
    double c = std::cos(th), s = std::sin(th), zlo = b.axisDz - b.zh0, zhi = b.axisDz + b.zh0;
    std::vector<V2> pts;
    double zmin = 1e9, zmax = -1e9;
    for (auto& p : b.lp0)
        for (double dz : {zlo, zhi}) {
            double dy = b.axisDy + p.y;
            double y2 = dy * c - dz * s, z2 = dz * c + dy * s;
            pts.push_back({p.x, y2 - b.axisDy});
            zmin = std::min(zmin, z2); zmax = std::max(zmax, z2);
        }
    b.lp = hull(pts);
    b.z = b.rollParent->z + (zmin + zmax) / 2;
    b.zh = (zmax - zmin) / 2;
    resample(b);
}

// ---------- contacts ----------
void bbox(Body& b) {
    double x0 = 1e9, y0 = 1e9, x1 = -1e9, y1 = -1e9, c = std::cos(b.a), s = std::sin(b.a);
    if (b.acc.n && b.acc.n == b.lp.size()) {   // many corners: the turned box round the outline (a little larger, which is fine)
        const double* L = b.acc.lb;
        for (V2 l : {V2{L[0], L[1]}, V2{L[2], L[1]}, V2{L[2], L[3]}, V2{L[0], L[3]}}) {
            double x = b.x + c * l.x - s * l.y, y = b.y + s * l.x + c * l.y;
            x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y);
        }
        b.bb[0] = x0; b.bb[1] = y0; b.bb[2] = x1; b.bb[3] = y1;
        return;
    }
    for (auto& l : b.lp) {
        double x = b.x + c * l.x - s * l.y, y = b.y + s * l.x + c * l.y;
        x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y);
    }
    b.bb[0] = x0; b.bb[1] = y0; b.bb[2] = x1; b.bb[3] = y1;
}
bool solidPoint(const Body& A, V2 l, V2& bq, double& d) {
    if (!inPoly(l.x, l.y, A.lp)) return false;
    if (inCavity(A, l)) return false;   // in a cut: empty space
    double best = 1e18;
    const size_t n = A.lp.size();
    for (size_t i = 0; i < n; i++) {
        double d2; V2 q = closestOnSeg(l, A.lp[i], A.lp[(i + 1) % n], &d2);
        if (d2 < best && (A.cav.empty() || !inCavity(A, q))) { best = d2; bq = q; }
    }
    for (size_t ci = 0; ci < A.cav.size(); ci++) {
        const auto& c = A.cav[ci];
        if (boxDist2(A.cavBox[ci], l) >= best) continue;   // (no edge of this cut can be nearer)
        for (size_t i = 0; i < c.size(); i++) {
            double d2; V2 q = closestOnSeg(l, c[i], c[(i + 1) % c.size()], &d2);
            if (d2 < best && inPoly(q.x, q.y, A.lp)) { best = d2; bq = q; }
        }
    }
    if (best > 1e17) return false;
    d = std::sqrt(best);
    return true;
}
void contacts(Body& A, Body& B, double mu) {  // push B's boundary samples out of A, with friction
    // (the hot loop of the whole simulation: transforms are worked out once, and a sample is tested against A's
    // outline only if it falls inside A's own bounding box)
    double lx0 = 1e9, ly0 = 1e9, lx1 = -1e9, ly1 = -1e9;
    for (auto& q : A.lp) { lx0 = std::min(lx0, q.x); lx1 = std::max(lx1, q.x); ly0 = std::min(ly0, q.y); ly1 = std::max(ly1, q.y); }
    const size_t n = A.lp.size();
    const bool fast = A.acc.n == n && n > 0 && A.cav.empty();   // (a cut's wall can be within reach where the outline's edges aren't)
    double cB = std::cos(B.a), sB = std::sin(B.a), cA = std::cos(A.a), sA = std::sin(A.a);
    for (auto& s : B.samples) {
        V2 w{B.x + cB * s.x - sB * s.y, B.y + sB * s.x + cB * s.y};
        if (w.x < A.bb[0] || w.x > A.bb[2] || w.y < A.bb[1] || w.y > A.bb[3]) continue;
        double dx = w.x - A.x, dy = w.y - A.y;
        V2 l{cA * dx + sA * dy, -sA * dx + cA * dy};
        if (l.x < lx0 || l.x > lx1 || l.y < ly0 || l.y > ly1) continue;
        const std::vector<int>* cand = nullptr; int cell = 0;   // many corners: only the edges that can be within reach
        if (fast) {
            int c = std::clamp((int)std::floor((l.x - A.acc.x0) / A.acc.cell), 0, A.acc.gw - 1);
            int r = std::clamp((int)std::floor((l.y - A.acc.y0) / A.acc.cell), 0, A.acc.gh - 1);
            cell = r * A.acc.gw + c;
            cand = &A.acc.near[(size_t)cell];
            if (cand->empty()) continue;   // nothing within reach: too deep inside to push, or outside
            // inside? the same crossing test as inPoly, over the edges that cross this point's band
            int k = std::clamp((int)std::floor((l.y - A.acc.y0band) / A.acc.band), 0, A.acc.nb - 1);
            bool in = false;
            for (int i : A.acc.bands[k]) {
                const V2 &pi = A.lp[i], &pj = A.lp[i + 1 < (int)n ? i + 1 : 0];
                if (((pi.y > l.y) != (pj.y > l.y)) && l.x < (pj.x - pi.x) * (l.y - pi.y) / (pj.y - pi.y) + pi.x) in = !in;
            }
            if (!in) continue;
        } else if (!inPoly(l.x, l.y, A.lp)) continue;
        double best = 1e18; V2 bq;
        auto eachEdge = [&](auto&& f) {
            if (cand) for (int i : *cand) f((size_t)i);
            else for (size_t i = 0; i < n; i++) f(i);
        };
        if (A.cav.empty()) {
            if (cand) {   // shallow first: an edge found within `tight` means the nearest one is among those within it
                for (int i : A.acc.close[(size_t)cell]) {
                    double d2; V2 q = closestOnSeg(l, A.lp[i], A.lp[i + 1 < (int)n ? i + 1 : 0], &d2);
                    if (d2 < best) { best = d2; bq = q; }
                }
                if (best > A.acc.tight * A.acc.tight) {
                    best = 1e18;
                    for (int i : *cand) {
                        double d2; V2 q = closestOnSeg(l, A.lp[i], A.lp[i + 1 < (int)n ? i + 1 : 0], &d2);
                        if (d2 < best) { best = d2; bq = q; }
                    }
                }
            } else
                for (size_t i = 0; i < n; i++) {
                    double d2; V2 q = closestOnSeg(l, A.lp[i], A.lp[i + 1 < n ? i + 1 : 0], &d2);
                    if (d2 < best) { best = d2; bq = q; }
                }
        } else {  // carved: inside the outline but in a cut is empty space; the cut walls are surfaces too
            if (inCavity(A, l)) continue;
            eachEdge([&](size_t i) {
                double d2; V2 q = closestOnSeg(l, A.lp[i], A.lp[i + 1 < n ? i + 1 : 0], &d2);
                if (d2 < best && !inCavity(A, q)) { best = d2; bq = q; }
            });
            for (size_t ci = 0; ci < A.cav.size(); ci++) {
                const auto& c = A.cav[ci];
                if (boxDist2(A.cavBox[ci], l) >= best) continue;   // (no edge of this cut can be nearer)
                for (size_t i = 0; i < c.size(); i++) {
                    double d2; V2 q = closestOnSeg(l, c[i], c[(i + 1) % c.size()], &d2);
                    if (d2 < best && inPoly(q.x, q.y, A.lp)) { best = d2; bq = q; }
                }
            }
        }
        double d = std::sqrt(best);
        if (d < 1e-7 || d > CONTACT_REACH) continue;
        V2 qw{A.x + cA * bq.x - sA * bq.y, A.y + sA * bq.x + cA * bq.y};
        double nx = (qw.x - w.x) / d, ny = (qw.y - w.y) / d;
        solveContact(B, A, w, qw, nx, ny, d);
        if (mu > 0) {  // friction: oppose the slip of the two touching points over this substep
            auto at = [](double x, double y, double a, V2 p) { double c = std::cos(a), sn = std::sin(a); return V2{x + c * p.x - sn * p.y, y + sn * p.x + c * p.y}; };
            V2 wb = wpt(B, s), wb0 = at(B.px, B.py, B.pa, s), wa = wpt(A, bq);
            V2 wa0 = A.fixed ? wa : at(A.px, A.py, A.pa, bq);
            double sx = (wb.x - wb0.x) - (wa.x - wa0.x), sy = (wb.y - wb0.y) - (wa.y - wa0.y);
            double sn = sx * nx + sy * ny;
            sx -= sn * nx; sy -= sn * ny;
            double sl = std::hypot(sx, sy);
            if (sl > 1e-9) solveContact(B, A, wb, wb, -sx / sl, -sy / sl, std::min(sl, mu * d));
            cB = std::cos(B.a); sB = std::sin(B.a); cA = std::cos(A.a); sA = std::sin(A.a);
        } else {
            cB = std::cos(B.a); sB = std::sin(B.a); cA = std::cos(A.a); sA = std::sin(A.a);  // the push turned them a little
        }
    }
}

bool inBattery(const Sim& S) {
    if (!S.BR || !S.hasFace) return false;
    const double tol = 0.001;  // parts riding in drawn rails have a little play
    if (breechGap(S) > 1.0) return false;
    for (const Body* b : {S.BR, S.CH}) {
        if (b->fixed) continue;
        if (std::hypot(b->x - b->x0, b->y - b->y0) > tol || std::fabs(b->a) > 1.0 * D2R) return false;  // gravity can tip a part a little
        if (b->invIr > 0 && std::fabs(b->roll) > 5 * D2R) return false;
    }
    return true;
}
double breechGap(const Sim& S) {
    if (!S.BR || !S.hasFace) return 0;
    V2 a = wpt(*S.BR, S.faceB), b = wpt(*S.CH, S.faceC);
    return std::hypot(a.x - b.x, a.y - b.y) * 1000;
}

// ---------- magazines ----------
Joint* magwell(Sim& S) { return S.mwIdx >= 0 ? &S.joints[S.mwIdx] : nullptr; }
Body* seatedMag(Sim& S) {   // the magazine feeding the gun: a removable one latched in its well, or a built-in one
    Joint* J = magwell(S);
    if (J && J->A && J->attached && J->latched) return J->A;
    for (auto& b : S.bodies) if (b.builtInMag && !b.gone) return &b;
    return nullptr;
}
static int sideOf(const Body& M) { return M.d && M.d->gen.on && M.d->gen.side ? (M.d->gen.side > 0 ? 1 : -1) : 0; }
// A side magazine: held in the side view where its mouth meets the action, and slid in and out across the gun.
// Released, it slides out (as if pulled) and is let go once clear; a loose one held up to the well slides in.
static void solveSideWell(Sim& S, Joint& J) {
    Body& B = *J.B;
    V2 seat = wpt(B, J.path.front());
    if (!J.A) {
        for (auto& b : S.bodies) {
            if (!b.isMag || !b.loose || !sideOf(b)) continue;
            V2 pa = wpt(b, J.la);
            double da = std::remainder(b.a - B.a, 2 * 3.14159265358979323846);
            if (std::hypot(pa.x - seat.x, pa.y - seat.y) < 0.010 && std::fabs(da) < 15 * D2R) {
                J.A = &b; b.loose = false; J.attached = true; J.latched = false; J.engaged = false;
                J.zOut = std::fabs(b.z - b.d->z / 1000);
                break;
            }
        }
        if (!J.A) return;
    }
    Body& M = *J.A;
    const int side = sideOf(M);
    const double travel = M.d->thick / 1000 + 0.004;   // out until its whole length is clear of the gun
    bool release = S.magRelease;
    if (J.R && std::hypot(J.R->x - J.R->x0, J.R->y - J.R->y0) * 1000 > J.j->releaseAt) release = true;
    if (release && J.latched) { J.latched = false; J.engaged = true; }
    if (J.latched) J.zOut = 0;
    else if (J.engaged) J.zOut += 0.9 * H;                    // on its way out
    else J.zOut = std::max(0.0, J.zOut - 0.9 * H);            // on its way in
    if (J.zOut > travel) {                                     // clear of the gun: it's in your hand, then on the bench
        M.z = M.d->z / 1000 + side * J.zOut;
        J.attached = false; J.A = nullptr; M.loose = true; J.engaged = false;
        return;
    }
    M.z = M.d->z / 1000 + side * J.zOut;
    V2 pa = wpt(M, J.la);
    double L = std::hypot(seat.x - pa.x, seat.y - pa.y);
    if (L > 1e-9) solve(M, B, pa, seat, (seat.x - pa.x) / L, (seat.y - pa.y) / L, L);
    solveAng(M, B, J.pathAng.empty() ? 0 : J.pathAng.front());
    if (!J.latched && !J.engaged && J.zOut <= 0) J.latched = true;
}
static void solveMagwell(Sim& S, Joint& J) {
    if ((J.A && sideOf(*J.A)) || (!J.A && S.magTmpl && S.magTmpl->gen.on && S.magTmpl->gen.side)) { solveSideWell(S, J); return; }
    Body& B = *J.B;
    V2 seat = wpt(B, J.path.front()), exitp = wpt(B, J.path.back());
    if (!J.A) {  // try to catch a loose magazine pushed into the mouth of the well
        for (auto& b : S.bodies) {
            if (!b.isMag || !b.loose) continue;
            if (std::fabs(b.z - b.zBuilt) > 0.003) continue;   // held off to the side: it isn't lined up with the well
            V2 pa = wpt(b, J.la);
            double da = std::remainder(b.a - B.a - J.pathAng.back(), 2 * 3.14159265358979323846);   // it goes in at the mouth's tilt
            V2 a2 = wpt(B, J.path[J.path.size() - 2]);
            double ex = exitp.x - a2.x, ey = exitp.y - a2.y, el = std::hypot(ex, ey);
            double over = el > 0 ? ((pa.x - exitp.x) * ex + (pa.y - exitp.y) * ey) / el : 0;  // how far past the mouth
            if (std::hypot(pa.x - exitp.x, pa.y - exitp.y) < 0.008 && over < -0.0005 && std::fabs(da) < 15 * D2R) {
                J.A = &b; b.loose = false; J.attached = true; J.latched = false; J.engaged = false;
                break;
            }
        }
        if (!J.A) return;
    }
    Body& M = *J.A;
    bool release = S.magRelease;
    if (J.R && std::hypot(J.R->x - J.R->x0, J.R->y - J.R->y0) * 1000 > J.j->releaseAt) release = true;  // catch button pressed in
    if (release && J.latched) { J.latched = false; J.engaged = true; }
    V2 pa = wpt(M, J.la), q = seat;
    if (!J.latched) {  // moving out past the mouth of the well frees the magazine
        V2 a = wpt(B, J.path[J.path.size() - 2]);
        double dx = exitp.x - a.x, dy = exitp.y - a.y, l2 = dx * dx + dy * dy;
        double t = l2 > 0 ? ((pa.x - a.x) * dx + (pa.y - a.y) * dy) / l2 : 0;
        if (t > 1.0) { J.attached = false; J.A = nullptr; M.loose = true; return; }
    }
    double tilt = J.pathAng.empty() ? 0 : J.pathAng.front();   // seated: as drawn (or the first point's tilt)
    if (!J.latched) {
        double best = 1e18;
        for (size_t i = 0; i + 1 < J.path.size(); i++) {
            V2 a = wpt(B, J.path[i]), b = wpt(B, J.path[i + 1]);
            double d2; V2 c = closestOnSeg(pa, a, b, &d2);
            if (d2 < best) {
                best = d2; q = c;
                double l = std::hypot(b.x - a.x, b.y - a.y), t = l > 0 ? std::hypot(c.x - a.x, c.y - a.y) / l : 0;
                if (i + 1 < J.pathAng.size()) tilt = J.pathAng[i] + (J.pathAng[i + 1] - J.pathAng[i]) * t;   // rocks in and out
            }
        }
    }
    double L = std::hypot(q.x - pa.x, q.y - pa.y);
    if (L > 1e-9) solve(M, B, pa, q, (q.x - pa.x) / L, (q.y - pa.y) / L, L);
    solveAng(M, B, tilt);
    pa = wpt(M, J.la);
    double dseat = std::hypot(pa.x - seat.x, pa.y - seat.y);
    if (dseat > 0.002) J.engaged = false;  // release cooldown over once it has moved off the seat
    if (!J.latched && !release && !J.engaged && dseat < 0.0008) J.latched = true;
}
// ---------- spawned bodies: removed ones are reused, so a long session never runs out of room
bool spawnSlot(Sim& S, Body** slot, BodyDef** def) {
    for (auto& o : S.bodies)
        if (o.gone && !o.tmpl.empty() && o.d) { *slot = &o; *def = const_cast<BodyDef*>(o.d); return true; }  // spawned defs live in extraDefs
    if (S.bodies.size() >= S.bodies.capacity()) {
        // the bench is full: clear away the oldest thing lying on it, first an empty case, then a dropped magazine,
        // then a loose round (never anything in the gun or in your hand)
        Joint* J = magwell(S);
        auto lying = [&](const Body& o) { return !o.gone && !o.tmpl.empty() && o.d && !(S.hand.on && S.hand.b == &o); };
        Body* pick = nullptr;
        for (int pass = 0; pass < 3 && !pick; pass++)
            for (auto& o : S.bodies) {
                if (!lying(o)) continue;
                bool ok = pass == 0 ? (o.isCase && o.rs == RS::Loose)
                        : pass == 1 ? (o.isMag && o.loose && !(J && J->A == &o) && !o.top)
                                    : (o.isRound && !o.isCase && o.rs == RS::Loose);
                if (ok) { pick = &o; break; }
            }
        if (!pick) return false;
        retireBody(S, *pick);
        *slot = pick; *def = const_cast<BodyDef*>(pick->d);
        return true;
    }
    S.extraDefs.emplace_back();
    *slot = nullptr; *def = &S.extraDefs.back();
    return true;
}
Body* placeSpawned(Sim& S, Body* slot, const Body& b) {
    if (slot) { *slot = b; return slot; }
    S.bodies.push_back(b);
    return &S.bodies.back();
}
void retireBody(Sim& S, Body& b) {
    if (S.hand.on && S.hand.b == &b) S.hand.on = false;
    for (auto& h : S.animHand) if (h.on && h.b == &b) h.on = false;
    if (b.mag && b.mag->top == &b) b.mag->top = nullptr;
    if (Joint* J = magwell(S); J && J->A == &b) { J->A = nullptr; J->attached = false; J->latched = false; }
    b.gone = true; b.fixed = true; b.loose = false; b.staged = false; b.rs = RS::None; b.mag = nullptr; b.top = nullptr;
    b.vx = b.vy = b.w = 0; b.idle = 0;
}
int fillMagazines(Sim& S) {
    int added = cylinderReload(S);   // (a revolving cylinder is topped up too)
    for (auto& b : S.bodies) {
        if (!(b.isMag || b.builtInMag) || b.gone || !b.d) continue;
        int cap = b.d->magCap, add = cap - b.rounds;
        if (b.d->clip == "enbloc" && b.rounds > 0) continue;  // an en-bloc clip can't be topped up: only a full one goes in
        if (b.d->clip == "stripper") add = std::min(add, b.d->clipSize);  // one clip's worth at a time
        if (add > 0) { added += add; b.rounds += add; b.idle = 0; if (!b.d->feedPawl.empty() && !b.top) b.indexReady = true; }  // (a new belt: its first round goes in the tray)
    }
    return added;
}
Body* clipMagazine(Sim& S) {
    Body* m = seatedMag(S);
    if (!m) for (auto& b : S.bodies) if (!b.gone && b.builtInMag && b.d) { m = &b; break; }
    if (!m || !m->d || m->d->clip != "stripper" || m->rounds >= m->d->magCap) return nullptr;
    return m;
}
bool clipOpen(Sim& S) {
    if (!S.BR || !S.hasFace) return true;   // (nothing in the way)
    return breechGap(S) >= std::min(S.design.breech.feed, S.design.breech.roundLen * 0.6);
}
int stripClip(Sim& S, int most) {
    Body* m = clipMagazine(S);
    if (!m || !clipOpen(S)) return 0;
    int n = std::min({std::max(1, m->d->clipSize), m->d->magCap - m->rounds, most});
    if (n <= 0) return 0;
    m->rounds += n; m->idle = 0;
    for (int k = 0; k < n; k++) S.events.push_back({Ev::MagLoaded, S.t});
    return n;
}
static void stripTo(Sim& S, double t);   // (below)
// (0.10.20) a clip seated over the magazine and stripped by the thumb, round by round, with no animation playing
int benchStrip(Sim& S, int most) {
    if (S.clipSeated || S.clipLeft >= 0) return 0;   // (one going in already, or an animation holds one)
    Body* m = clipMagazine(S);
    if (!m || !clipOpen(S)) return 0;
    int size = std::min(std::max(1, m->d->clipSize), std::max(0, most)), n = std::min(size, m->d->magCap - m->rounds);
    if (n <= 0) return 0;
    S.clipLeft = size; S.clipSeated = true; S.stripClock = 0;
    S.stripFrom = 0.2; S.stripTo = S.stripFrom + 0.11 * size; S.stripTotal = size; S.stripDone = 0;
    return n;
}
static void stripClockTick(Sim& S) {
    if (S.stripClock < 0) return;
    S.stripClock += H;
    if (!clipOpen(S)) stripTo(S, 1e18);   // the action closed on it: whatever was left goes in (or stays on the clip)
    else stripTo(S, S.stripClock);
    if (S.stripDone >= S.stripTotal && (S.stripClock > S.stripTo + 0.3 || !clipOpen(S))) {   // done: the empty clip flicked out
        S.events.push_back({Ev::ClipOut, S.t});
        S.clipLeft = -1; S.stripTotal = S.stripDone = 0; S.clipSeated = false; S.stripClock = -1;
    }
}
namespace {
bool lyingMag(Sim& S, const Body& b, const Joint* J) {   // a magazine out of the gun, not in the hand
    return !b.gone && b.isMag && b.loose && !(J && J->A == &b) && !b.top && !(S.hand.on && S.hand.b == &b);
}
}  // namespace
int looseMagazines(Sim& S) {
    Joint* J = magwell(S);
    int n = 0;
    for (auto& b : S.bodies) if (lyingMag(S, b, J)) n++;
    return n;
}
int tidy(Sim& S, double dt, double caseLife, double magLife, int maxLoose) {
    int n = 0;
    Joint* J = magwell(S);
    for (auto& b : S.bodies) {
        if (b.gone) continue;
        bool held = S.hand.on && S.hand.b == &b;
        if (b.isCase && b.rs == RS::Loose) {  // a fired case lying clear of the gun
            b.idle = held ? 0 : b.idle + dt;
            if (b.idle > caseLife) { retireBody(S, b); n++; }
        } else if (b.isMag && b.loose && !(J && J->A == &b)) {  // a magazine out of the gun, full or empty, left alone
            b.idle = (held || b.top) ? 0 : b.idle + dt;
            if (b.idle > magLife) { retireBody(S, b); n++; }
        } else b.idle = 0;
    }
    for (int left = looseMagazines(S); left > std::max(0, maxLoose); left--) {   // too many lying out: the oldest goes
        Body* old = nullptr;
        for (auto& b : S.bodies) if (lyingMag(S, b, J) && (!old || b.born < old->born)) old = &b;
        if (!old) break;
        retireBody(S, *old); n++;
    }
    return n;
}
Body* spawnMagazine(Sim& S, V2 c, bool seat) {
    if (!S.magTmpl) return nullptr;
    Body* slot; BodyDef* dp;
    if (!spawnSlot(S, &slot, &dp)) return nullptr;
    *dp = *S.magTmpl;
    BodyDef& d = *dp;
    d.id = S.magTmpl->id + "#" + std::to_string(++S.spawned);
    Body b;
    if (!makeBody(d, b)) { if (!slot) S.extraDefs.pop_back(); return nullptr; }
    b.tmpl = S.magTmpl->id;
    b.loose = true;
    b.x = c.x / 1000; b.y = c.y / 1000; b.px = b.x; b.py = b.y; b.pa = b.a;
    Body* nb = placeSpawned(S, slot, b);
    nb->born = S.spawned;
    nb->idle = 0;
    Joint* J = magwell(S);
    if (seat && J && !J->A) {
        Body& B = *J->B;
        V2 sw = wpt(B, J->path.front());
        double ca = std::cos(B.a), sa = std::sin(B.a);
        nb->a = B.a;
        nb->x = sw.x - (ca * J->la.x - sa * J->la.y);
        nb->y = sw.y - (sa * J->la.x + ca * J->la.y);
        nb->loose = false;
        J->A = nb; J->attached = true; J->latched = true; J->engaged = false; J->zOut = 0;
    }
    nb->px = nb->x; nb->py = nb->y; nb->pa = nb->a;  // placed, not moved: no velocity
    return nb;
}
void dropMagazine(Sim& S) {
    Joint* J = magwell(S);
    if (!J || !J->A) return;
    Body& M = *J->A;
    J->latched = false; J->engaged = true;
    if (sideOf(M)) return;   // a side magazine slides out across the gun (solveSideWell)
    V2 seat = wpt(*J->B, J->path.front()), exitp = wpt(*J->B, J->path.back());
    double dx = exitp.x - seat.x, dy = exitp.y - seat.y, dl = std::hypot(dx, dy);
    if (dl > 0) { M.vx = dx / dl * 0.9; M.vy = dy / dl * 0.9; }
}
void quickReload(Sim& S) {
    if (hasCylinder(S)) { cylinderReload(S); return; }   // swing it out, dump the cases, fill every chamber
    Joint* J = magwell(S);
    if (!J) return;
    if (J->A) {
        Body& M = *J->A;
        V2 seat = wpt(*J->B, J->path.front()), exitp = wpt(*J->B, J->path.back());
        if (int side = sideOf(M)) M.z = M.d->z / 1000 + side * (M.d->thick / 1000 + 0.01);   // out to the side
        M.x += exitp.x - seat.x + 0.004; M.y += exitp.y - seat.y + 0.004;
        M.px = M.x; M.py = M.y; M.pa = M.a;
        M.vx = 0.3; M.vy = 0.5; M.loose = true;
        J->A = nullptr; J->attached = false; J->latched = false;
    }
    spawnMagazine(S, {0, 0}, true);
}

bool handLoad(Sim& S) {
    if (hasCylinder(S)) {   // a round into the next chamber that has none (the one in line first)
        int was = S.cur;
        useChamber(S, 0);
        bool done = false;
        if (!S.chambered) { S.chambered = true; S.spent = false; S.gripped = false; done = true; }
        else for (int k = 1; k < (int)S.cyl.size() && !done; k++) {
            int j = (S.cylAt + k) % (int)S.cyl.size();
            if (S.cyl[j] != 1) { S.cyl[j] = 1; done = true; }
        }
        useChamber(S, was);
        return done;
    }
    if (S.BR && S.hasFace && !S.inTransit && openBack(S.design.breech)) {   // (0.10.17) in from behind; a spent case pulled out first
        if (S.chambered && !S.spent) return false;
        S.chambered = true; S.spent = false; S.gripped = false;
        if (S.BR->fixed) S.cocked = true;   // (a tube with nothing that moves: loading it cocks it, as a thumb would)
        return true;
    }
    if (!S.BR || !S.hasFace || S.chambered || S.inTransit) return false;
    double need = std::min(S.design.breech.feed, S.design.breech.roundLen * 0.6);
    if (breechGap(S) < need) return false;
    S.chambered = true;
    S.gripped = false;   // dropped in by hand: the extractor takes hold of it when the breech closes
    return true;
}
void setKey(Sim& S, const std::string& key, bool down) {
    for (auto& p : S.pushers) if (p.key == key) p.on = down;
}
bool hasControl(const Sim& S, const std::string& key) {
    for (auto& p : S.pushers) if (p.key == key) return true;
    return false;
}

// ---------- gas ports ----------
// The bullet starts near the case mouth and speeds up evenly to its muzzle velocity, so it passes the port at a known time.
// Behind it the pressure falls the further it has gone (from about 2.3x the bore's average to a third of it at the muzzle),
// and after it leaves the muzzle the bore empties in a fraction of a millisecond. From the moment it passes, gas flows
// through the port into the piston's cylinder (a small port into a big cylinder fills it slowly), and the cylinder's
// pressure on the piston's face pushes it, until it has moved its stroke and the gas escapes past it.
static void gasForces(Sim& S) {
    const BreechDef& br = S.design.breech;
    for (size_t i = 0; i < br.gas.size() && i < S.gas.size(); i++) {
        const GasPortDef& g = br.gas[i];
        Sim::GasRun& R = S.gas[i];
        if (!R.P || R.P->fixed) continue;
        int k = std::clamp(g.chamber, 0, chamberCount(S) - 1);
        double t0 = S.chambers.empty() ? S.fireT : S.chambers[k].shotT;
        if (t0 < -1e8 || S.t < t0) continue;
        if (R.shot != t0) { R.shot = t0; R.pc = 0; R.vol = 0; R.vented = false; R.impulse = 0; R.start = {R.P->x, R.P->y}; }
        double tt = S.t - t0;
        if (R.vented || tt > 0.02) continue;
        useChamber(S, k);
        const Cartridge& c = br.cart;   // (this bore's own, swapped in)
        V2 face = k == 0 ? br.face : br.more[k - 1].face, muz = k == 0 ? br.muzzle : br.more[k - 1].muzzle;
        bool hasMuz = k == 0 ? br.hasMuzzle : br.more[k - 1].hasMuzzle;
        Body* CH = S.CH;
        useChamber(S, 0);
        if (!hasMuz || !CH) continue;
        double Lb = std::hypot(muz.x - face.x, muz.y - face.y) / 1000, x0 = c.caseLen / 1000, Lt = std::max(0.01, Lb - x0);
        double v = std::max(30.0, c.velocity * std::sqrt(std::max(0.1, S.powerScale * S.shotPower)));
        double m = c.bulletMass / 1000 * std::max(1, c.projectiles), dia = c.bulletDia / 1000, Ab = 3.14159265358979 * dia * dia / 4;
        if (c.shot()) { m = c.pelletMass() / 1000 * std::max(1, c.projectiles); dia = c.baseDia * 0.92 / 1000; Ab = 3.14159265358979 * dia * dia / 4; }
        if (Ab <= 0 || m <= 0) continue;
        double Pavg = m * v * v / (2 * Lt * Ab), tex = 2 * Lt / v;
        double xp = g.at / 1000 - x0;
        const double b = 2.0, cN = b / (1 - std::exp(-b));
        double Pport = 0;
        if (g.at / 1000 <= Lb) {
            double tp = xp <= 0 ? 0 : 2 * std::sqrt(xp * Lt) / v;   // when the bullet's base passes the port
            if (tt >= tp && tt < tex) { double xb = (v * tt / (2 * Lt)) * (v * tt / (2 * Lt)); Pport = Pavg * cN * std::exp(-b * xb); }
            else if (tt >= tex) Pport = Pavg * cN * std::exp(-b) * std::exp(-(tt - tex) / 0.0003);
        }
        // which way: back along the bore (as the part the bore is in now lies), turned by the port's angle
        double ux = muz.x - face.x, uy = muz.y - face.y, ul = std::hypot(ux, uy);
        ux /= ul; uy /= ul;
        double ca = std::cos(CH->a), sa = std::sin(CH->a), wx = -(ux * ca - uy * sa), wy = -(ux * sa + uy * ca);
        double dr = g.dir * D2R, dx = wx * std::cos(dr) - wy * std::sin(dr), dy = wx * std::sin(dr) + wy * std::cos(dr);
        double trav = ((R.P->x - R.start.x) * dx + (R.P->y - R.start.y) * dy) * 1000;
        if (trav >= g.stroke) { R.vented = true; R.pc = 0; continue; }
        // the cylinder: a millimetre of room behind the piston to start with, growing as it moves. Gas flows in (or back
        // out) through the port at a rate set by the port's size and the difference in pressure; the same gas in a
        // bigger space pushes less.
        double Ap = 3.14159265358979 * (g.pistonDia / 1000) * (g.pistonDia / 1000) / 4, Ao = 3.14159265358979 * (g.portDia / 1000) * (g.portDia / 1000) / 4;
        double V = Ap * (0.001 + std::max(0.0, trav) / 1000), Vprev = R.vol > 0 ? R.vol : V;
        {   // the bore's gas shared with the cylinder: a big cylinder draws the bore down (the bullet's base, or the muzzle)
            double xb = tt < tex ? x0 + Lt * (v * tt / (2 * Lt)) * (v * tt / (2 * Lt)) : Lb;
            double Vb = Ab * xb;
            Pport *= Vb / (Vb + V);
        }
        double PV = R.pc * Vprev + 60.0 * Ao * (Pport - R.pc) * H;   // (60: set so an AR-15 or AK carrier leaves at about 6 m/s, as real ones do)
        R.vol = V;
        R.pc = std::max(0.0, PV / V);
        double F = R.pc * Ap;
        R.P->fx += dx * F; R.P->fy += dy * F;
        if (!CH->fixed) { CH->fx -= dx * F; CH->fy -= dy * F; }
        R.impulse += F * H;
    }
}

// ---------- step ----------
// ---------- moving across the gun (0.9.35): a part set to slide sideways, or a loose magazine, moved by the hand
// and its spring back; it stops against whatever it would slide into (anything it overlaps in the side view)
static bool layersMeet(const Body& a, const Body& b) {
    if (!a.d || !b.d) return false;
    const std::string& la = a.d->layer; const std::string& lb = b.d->layer;
    if (la == "none" || lb == "none") return false;
    for (char c : la) if (c >= 'A' && c <= 'C' && lb.find(c) != std::string::npos) return true;
    return false;
}
static bool overlapSide(Body& q, Body& p) {   // do they overlap, seen from the side (solid material in both)?
    if (q.bb[0] > p.bb[2] || p.bb[0] > q.bb[2] || q.bb[1] > p.bb[3] || p.bb[1] > q.bb[3]) return false;
    V2 bq; double d;
    for (auto& s : q.samples) if (solidPoint(p, lpt(p, wpt(q, s)), bq, d) && d > 1e-8) return true;
    for (auto& s : p.samples) if (solidPoint(q, lpt(q, wpt(p, s)), bq, d) && d > 1e-8) return true;
    // a small part wholly inside a big one has no samples inside it: its middle counts
    if (solidPoint(p, lpt(p, {q.x, q.y}), bq, d)) return true;
    return solidPoint(q, lpt(q, {p.x, p.y}), bq, d);
}
// ---------- swinging out across the gun (0.10.17): a part with a hinge in the side view turns out of it (a crane, a
// side-folding stock, a cover). Its turn is moved by the hand (Shift-drag on the bench, as for sliding across), its
// spring back and gravity; it stops against any part its turned shape would run into. Swung out it is held where it
// was in the side view and doesn't collide there (the physics works in the side view: a simplified treatment)
struct SwingFrame { V2 a; double nx, ny, za; };
static SwingFrame swingFrame(const BodyDef& d) {
    double ux = std::cos(d.swing.dir * D2R), uy = std::sin(d.swing.dir * D2R);
    return {{d.swing.at.x / 1000, d.swing.at.y / 1000}, -uy, ux, d.swing.z / 1000};
}
// a point of the piece (as it sits in the side view, depth z) turned th about the hinge: where it goes
static void swungPoint(const SwingFrame& f, V2 p, double z, double th, V2& out, double& zo) {
    double r = (p.x - f.a.x) * f.nx + (p.y - f.a.y) * f.ny, dz = z - f.za;
    double c = std::cos(th), sn = std::sin(th);
    double r2 = r * c - dz * sn;
    out = {p.x + f.nx * (r2 - r), p.y + f.ny * (r2 - r)};
    zo = f.za + r * sn + dz * c;
}
static bool swingHits(Sim& S, Body& R, const SwingFrame& f, double th) {   // would the piece turned th be inside another part?
    std::vector<Body*> mine{&R};
    for (Body* p : R.pieces) mine.push_back(p);
    for (Body* q : mine) {
        if (q->d && q->d->layer == "none") continue;
        for (const V2& s : q->samples) {
            V2 w0 = wpt(*q, s);
            for (double dz : {-0.9, 0.0, 0.9}) {
                V2 w; double z;
                swungPoint(f, w0, q->z + dz * q->zh, th, w, z);
                for (auto& P : S.bodies) {
                    if (P.gone || P.isRound || P.loose || (P.root ? P.root : &P) == &R) continue;
                    if (!layersMeet(*q, P)) continue;
                    if (std::fabs(z - P.z) >= P.zh) continue;
                    if (w.x < P.bb[0] || w.x > P.bb[2] || w.y < P.bb[1] || w.y > P.bb[3]) continue;
                    V2 bq; double d;
                    if (solidPoint(P, lpt(P, w), bq, d) && d > 2e-5) return true;
                }
            }
        }
    }
    return false;
}
static void swingStep(Sim& S) {
    for (auto& R : S.bodies) {
        if (!R.swDef || R.fixed || R.root || R.gone) continue;
        const auto& sg = R.swDef->swing;
        SwingFrame f = swingFrame(*R.swDef);
        double th = R.sw, c = std::cos(th), sn = std::sin(th);
        // the piece's middle (mass-weighted) about the hinge
        double rr = (R.x - f.a.x) * f.nx + (R.y - f.a.y) * f.ny, dz = R.z - f.za;
        double T = -sg.k * (180 / 3.14159265358979) * th / 1000;   // N mm per degree -> N m
        // gravity (and the shooter's motion) on its middle: the part of it across the hinge's normal in the side view
        double an = S.frameAccel.x * f.nx + S.frameAccel.y * f.ny;
        T += R.m * an * (-rr * sn - dz * c);
        double I = R.swI, cdamp = 0;
        for (Sim::Hand* hp : {&S.hand, &S.animHand[0], &S.animHand[1]}) {
            if (!hp->on || !hp->zSet || !hp->b) continue;
            Body& hb = hp->b->root ? *hp->b->root : *hp->b;
            if (&hb != &R) continue;
            V2 g = wpt(*hp->b, hp->l);
            double gr = (g.x - f.a.x) * f.nx + (g.y - f.a.y) * f.ny, gdz = hp->b->z - f.za;
            double zg = f.za + gr * sn + gdz * c, arm = gr * c - gdz * sn;   // the grip's depth now, and how it moves per radian
            double kh = 30000;
            double F = std::clamp(kh * (hp->tz - zg), -S.handStrength, S.handStrength);
            T += F * arm;
            cdamp += 2 * std::sqrt(kh * std::max(R.m, 1e-4)) * arm * arm;
        }
        cdamp += 0.02 * I / H;   // a little friction in the hinge
        R.swv = (R.swv + T / I * H) / (1 + cdamp / I * H);
        double lo = sg.min * D2R, hi = sg.max * D2R, nth = th + R.swv * H;
        if (nth < lo) { nth = lo; R.swv = 0; }
        if (nth > hi) { nth = hi; R.swv = 0; }
        if (std::fabs(nth - th) < 1e-9) continue;
        for (Body* q : std::initializer_list<Body*>{&R}) bbox(*q);
        if (swingHits(S, R, f, nth) && !swingHits(S, R, f, th)) { R.swv = 0; continue; }   // it would run into a part: it stops
        bool wasOut = R.swOut;
        R.sw = nth;
        R.swOut = std::fabs(R.sw) > 1 * D2R;
        if (R.swOut && !wasOut) { R.swX = R.x; R.swY = R.y; R.swA = R.a; }
    }
}
static void swingHold(Sim& S) {   // swung out: held where it was in the side view
    for (auto& R : S.bodies) {
        if (!R.swOut || R.root) continue;
        R.x = R.px = R.swX; R.y = R.py = R.swY; R.a = R.pa = R.swA; R.vx = R.vy = R.w = 0;
        placePieces(R);
    }
}
static void acrossStep(Sim& S) {
    for (auto& R : S.bodies) {
        if (R.fixed || R.root || R.gone || R.isRound || R.staged) continue;
        bool looseMag = R.isMag && R.loose;
        if (!R.zFree && !looseMag) { if (R.isMag && !sideOf(R)) R.vz = 0; continue; }
        const BodyDef* def = R.d;
        if (R.zFree && !(def && (def->acrossMin != 0 || def->acrossMax != 0)))
            for (Body* p : R.pieces) if (p->d && (p->d->acrossMin != 0 || p->d->acrossMax != 0)) { def = p->d; break; }
        double lo = R.zBuilt - 0.3, hi = R.zBuilt + 0.3, k = 0;
        if (R.zFree && def) { lo = R.zBuilt + def->acrossMin / 1000; hi = R.zBuilt + def->acrossMax / 1000; k = def->acrossK * 1000; }
        double m = std::max(R.m, 1e-4), F = k * (R.zBuilt - R.z), c = 2 * std::sqrt(k * m);
        for (Sim::Hand* hp : {&S.hand, &S.animHand[0], &S.animHand[1]}) {
            if (!hp->on || !hp->zSet || !hp->b) continue;
            Body& hb = hp->b->root ? *hp->b->root : *hp->b;
            if (&hb != &R) continue;
            double kh = 30000;   // the grip, as in the side view
            F += std::clamp(kh * (hp->tz - (hp->b->z)), -S.handStrength, S.handStrength);
            c += 2 * std::sqrt(kh * m);
        }
        R.vz = (R.vz + F / m * H) / (1 + c / m * H);
        if (looseMag && R.grounded) R.vz *= std::max(0.0, 1 - 30 * H);   // lying on the bench: it doesn't skate across it
        double dz = R.vz * H;
        if (R.z + dz < lo) { dz = lo - R.z; R.vz = 0; }
        if (R.z + dz > hi) { dz = hi - R.z; R.vz = 0; }
        if (std::fabs(dz) < 1e-9) continue;
        // a wall it would slide into stops it there (touching)
        std::vector<Body*> mine{&R};
        for (Body* p : R.pieces) mine.push_back(p);
        for (Body* q : mine) bbox(*q);
        for (auto& P : S.bodies) {
            if (P.gone || P.isRound || (P.root ? P.root : &P) == &R || P.loose) continue;
            if (P.isMag && !P.fixed && &P != &R && !R.zFree) continue;   // (loose magazines don't stack on each other)
            bool pb = false;
            for (Body* q : mine) {
                // (a magazine is on no layer, held by its well: going across it still stops against any solid part)
                if (R.isMag ? !(P.d && P.d->layer != "none" && !P.isMag) : !layersMeet(*q, P)) continue;
                double gap = std::fabs(P.z - q->z) - (P.zh + q->zh);
                double ngap = std::fabs(P.z - (q->z + dz)) - (P.zh + q->zh);
                if (gap < -1e-6 || ngap >= -1e-6) continue;   // already side by side in depth (in contact in the side view), or still clear
                if (!pb) { bbox(P); pb = true; }
                if (!overlapSide(*q, P)) continue;
                double room = std::max(0.0, gap);   // slide only until they touch
                dz = std::copysign(std::min(std::fabs(dz), room), dz);
                R.vz = 0;
            }
        }
        for (Body* q : mine) q->z += dz;
    }
}

void substep(Sim& S) {
    const BreechDef& br = S.design.breech;
    cylinderStep(S);
    if (S.hasEmptyKey) { Body* M = seatedMag(S); setKey(S, "empty", M && M->rounds == 0); }   // a drawn hold-open catch, lifted by the follower
    for (auto& b : S.bodies) { b.fx = b.fy = b.tq = b.tr = 0; b.rfx = b.rfy = 0; }
    Joint* MW = magwell(S);
    V2 acc = S.frameAccel;
    if (S.limp > 0 && S.t > S.fireT && S.CH) {  // a loose hold: the frame is driven back by the shot, so in its frame
        // everything that moves is thrown forward for a few milliseconds, robbing the slide of travel
        double tau = 0.004, mGun = 0;
        for (auto& b : S.bodies) if (!b.isRound && !b.isMag && b.m > 0 && !b.root) mGun += b.m;
        mGun = std::max(mGun, 0.3) + 0.5;  // plus the hand and wrist that go with it
        double a = S.limp * S.design.breech.impulse * S.powerScale * S.shotPower / mGun / tau * std::exp(-(S.t - S.fireT) / tau);
        acc.x += std::cos(S.CH->a) * a; acc.y += std::sin(S.CH->a) * a;
    }
    for (auto& b : S.bodies) {  // gravity (and the shooter's motion) acts on every moving part
        if (b.fixed || b.staged) continue;
        // a seated magazine and the round under its lips are held by the frame: they get gravity only
        bool held = (b.isMag && !b.loose) || (b.isRound && (b.rs == RS::Presented || b.rs == RS::Tube));
        V2 a = held ? S.frameAccel : acc;
        b.fx += b.m * a.x; b.fy += b.m * a.y;
    }
    // springs (explicit force)
    for (auto& J : S.joints) {
        if (J.type != JT::Spring) continue;
        Body &A = *J.A, &B = *J.B;
        if (J.j->kind == "leaf") {  // pushes B's contact point along the leaf normal, never pulls
            V2 tip = wpt(A, J.rel0), pb = wpt(B, J.lb);
            double c = std::cos(A.a), sn = std::sin(A.a);
            double nx = c * J.nrm.x - sn * J.nrm.y, ny = sn * J.nrm.x + c * J.nrm.y;
            double sep = (pb.x - tip.x) * nx + (pb.y - tip.y) * ny;  // how far B has moved off along the push direction
            double defl = J.j->preload / 1000 - sep;
            double F = defl > 0 ? J.j->k * 1000 * defl : 0;
            J.force = F;
            double rbx = pb.x - B.x, rby = pb.y - B.y, rax = pb.x - A.x, ray = pb.y - A.y;
            B.fx += nx * F; B.fy += ny * F; B.tq += rbx * ny * F - rby * nx * F;
            A.fx -= nx * F; A.fy -= ny * F; A.tq -= rax * ny * F - ray * nx * F;
            continue;
        }
        V2 pa = wpt(A, J.la), pb = wpt(B, J.lb);
        double dx = pb.x - pa.x, dy = pb.y - pa.y, L = std::hypot(dx, dy);
        if (L < 1e-9) L = 1e-9;
        dx /= L; dy /= L;
        double rax = pa.x - A.x, ray = pa.y - A.y, rbx = pb.x - B.x, rby = pb.y - B.y;
        double vax = A.vx - A.w * ray, vay = A.vy + A.w * rax, vbx = B.vx - B.w * rby, vby = B.vy + B.w * rbx;
        double vrel = (vbx - vax) * dx + (vby - vay) * dy;
        double x = J.j->rest / 1000 - L;   // how far it's squeezed (m)
        double F = J.j->k * 1000 * x - J.j->damp * vrel;
        // a long coil spring with nothing inside it bows out sideways once it's squeezed past what its proportions
        // allow, and from there it gets much softer: it still pushes, but squeezing it further mostly bends it
        J.buckled = false; J.bow = 0;
        double skMM = x > 0 && J.j->kind != "leaf" ? springBuckleAt(*J.j, L * 1000) : 1e9;
        if (skMM < 1e8) {
            double sk = skMM / 1000;
            if (x > sk) {
                J.buckled = true;
                F = J.j->k * 1000 * (sk + 0.3 * (x - sk)) - J.j->damp * vrel;
                // how far it bows (a bent column's arc), but not more than a couple of coil widths: in a gun it soon
                // lies against whatever is around it
                J.bow = std::min({0.4 * L, 2 * J.j->coilDia / 1000, 2 * L / 3.14159265358979 * std::sqrt((x - sk) / std::max(L, 1e-6))});
            }
        }
        J.force = F;
        B.fx += dx * F; B.fy += dy * F; B.tq += rbx * dy * F - rby * dx * F;
        A.fx -= dx * F; A.fy -= dy * F; A.tq -= rax * dy * F - ray * dx * F;
    }
    // chamber pressure on the breech face
    double dur = std::max(0.05, br.dur) / 1000;
    for (int k = 0; k < chamberCount(S); k++) {  // each chamber that has fired pushes on its own breech face
        double t0 = S.chambers.empty() ? S.fireT : S.chambers[k].shotT;
        if (!(S.t >= t0 && S.t < t0 + dur)) continue;
        useChamber(S, k);
        if (!S.BR || !S.hasFace) continue;
        double F = br.impulse * S.powerScale * S.shotPower / dur, cx = std::cos(S.CH->a), cy = std::sin(S.CH->a);
        V2 p = wpt(*S.BR, S.faceB);
        Body& b = *S.BR;
        double rx = p.x - b.x, ry = p.y - b.y;
        b.fx -= cx * F; b.fy -= cy * F; b.tq -= rx * cy * F - ry * cx * F;
    }
    useChamber(S, 0);
    gasForces(S);
    if (S.rollHand.on && S.rollHand.b && S.rollHand.b->invIr > 0) {
        Body& b = *S.rollHand.b;
        double om = 2 * 3.14159265358979323846 * 5;
        double t = b.Ir * om * om * (S.rollHand.t - b.roll) - 2 * b.Ir * om * b.wr;
        if (S.rollHand.arm > 0) t = std::clamp(t, -S.handStrength * S.rollHand.arm, S.handStrength * S.rollHand.arm);
        b.tr += t;
    }
    cartridgeForces(S);
    // integrate
    for (auto& b : S.bodies) {  // forces on welded pieces act on their assembly
        if (!b.root || b.fixed) continue;
        Body& r = *b.root;
        r.fx += b.fx; r.fy += b.fy; r.tq += b.tq + (b.x - r.x) * b.fy - (b.y - r.y) * b.fx; r.tr += b.tr;
    }
    for (auto& b : S.bodies) {
        if (b.fixed || b.staged || b.root) continue;
        double dmp = std::exp(-b.damp * H);
        b.vx = (b.vx + b.fx * b.invM * H) * dmp;
        b.vy = (b.vy + b.fy * b.invM * H) * dmp;
        b.w = (b.w + b.tq * b.invI * H) * dmp;
        b.wr = (b.wr + b.tr * b.invIr * H) * dmp;
        b.px = b.x; b.py = b.y; b.pa = b.a; b.pr = b.roll;
        b.x += b.vx * H; b.y += b.vy * H; b.a += b.w * H; b.roll += b.wr * H;
    }
    for (auto& b : S.bodies) {  // pieces ride along (and remember where they were, for friction)
        if (b.pieces.empty() || b.fixed) continue;
        double c = std::cos(b.pa), s = std::sin(b.pa);
        for (Body* p : b.pieces) { p->px = b.px + c * p->off.x - s * p->off.y; p->py = b.py + s * p->off.x + c * p->off.y; p->pa = b.pa + p->aOff; }
        placePieces(b);
    }
    acrossStep(S);
    swingStep(S);
    // an open bolt held back by its sear, or a breech held open on an empty magazine: it can't come forward past the
    // catch (it can be pulled further back)
    auto holdBack = [&](double at) {
        double gap = breechGap(S);
        if (gap >= at) return;
        V2 a = wpt(*S.BR, S.faceB), c = wpt(*S.CH, S.faceC);
        double ux = br.hasMuzzle ? br.muzzle.x - br.face.x : 1, uy = br.hasMuzzle ? br.muzzle.y - br.face.y : 0, ul = std::hypot(ux, uy);
        if (ul < 1e-9) { ux = 1; uy = 0; ul = 1; }
        double ca = std::cos(S.CH->a), sa = std::sin(S.CH->a), nx = -(ux * ca - uy * sa) / ul, ny = -(ux * sa + uy * ca) / ul;
        solve(*S.BR, *S.CH, a, c, nx, ny, (at - gap) / 1000);
    };
    if (S.searHeld && br.openBolt && S.BR && S.hasFace && S.CH) holdBack(searPoint(br));
    if (br.holdOpen && S.BR && S.hasFace && S.CH) {
        Body* M = seatedMag(S);
        double gap = breechGap(S), at = holdPoint(br);
        bool empty = M && M->rounds == 0;   // (the follower is up)
        const Body* root = S.BR->root ? S.BR->root : S.BR;
        auto onAction = [&](const Sim::Hand& h) { return h.on && h.b && (h.b == S.BR || h.b->root == root || h.b == root); };
        // (0.10.0, the owner's: "racking the bolt on a hold open should let it go forward without needing K") the mouse's hand
        // or an animation's (working the action, a reload) pulling the breech back past the catch lifts it off
        bool handBack = onAction(S.hand) || onAction(S.animHand[0]) || onAction(S.animHand[1]);
        // ...or pulling it back while it sits on the catch (a catch at the very end of its travel can't be passed by 0.5 mm)
        bool pulling = false;
        {
            double ux = br.hasMuzzle ? br.muzzle.x - br.face.x : 1, uy = br.hasMuzzle ? br.muzzle.y - br.face.y : 0, ul = std::hypot(ux, uy);
            if (ul < 1e-9) { ux = 1; uy = 0; ul = 1; }
            double ca = std::cos(S.CH->a), sa = std::sin(S.CH->a), nx = -(ux * ca - uy * sa) / ul, ny = -(ux * sa + uy * ca) / ul;
            for (const Sim::Hand* h : {&S.hand, &S.animHand[0], &S.animHand[1]}) {
                if (!onAction(*h)) continue;
                V2 g = wpt(*h->b, h->l);
                if ((h->t.x - g.x) * nx + (h->t.y - g.y) * ny > 0.002) pulling = true;
            }
        }
        if (S.lockedByHand && !handBack) S.lockedByHand = false;   // (the hand that held it back has let go: racking it again lets it go)
        if (S.held) {
            bool byHand = !S.lockedByHand && S.lockAsk <= 0 && ((handBack && gap > at + 0.5) || (pulling && gap >= at - 0.3));   // (a hand pulling it back lifts it off the catch)
            bool let = S.slideRelease || S.releaseAsk > 0 || (br.holdReleaseMag && M && M->rounds > 0 && S.lockAsk <= 0) || byHand;
            if (let) { S.held = false; S.holdArmed = false; S.lockedByHand = false; S.lockAsk = 0; }
        } else if (S.lockAsk > 0 && gap >= at && S.releaseAsk <= 0) { S.held = true; S.lockAsk = 0; S.lockedByHand = handBack; }   // locked back by hand
        else if (S.holdArmed && empty && gap >= at) S.held = true;
        S.lockAsk = std::max(0.0, S.lockAsk - H); S.releaseAsk = std::max(0.0, S.releaseAsk - H);
        if (!S.holdArmed && gap < at - 2) S.holdArmed = true;   // (past the catch on its way home: it can catch next time)
        if (S.held) holdBack(at);
    }
    // geometric joints. An action lock holds before anything else is solved, so a shot can't shove what it holds (and
    // through it, whatever is linked to it) before the lock has caught it.
    for (auto& J : S.joints) {
        if (J.type != JT::Latch || J.merged || !J.j->holdShut) continue;
        Body &A = *J.A, &B = *J.B;
        {
            const JointDef& j = *J.j;
            double u = axial(A, B, J.rel0) * 1000, c = j.catchAt;
            // released by the release part drawn back against the held part (a pump's bar in its lost motion): a shot
            // that throws both back together never releases it
            double r = J.R ? axial(*J.R, A, J.relRA0) * 1000 : 0;
            bool release = J.R && r <= -std::fabs(j.releaseAt);
            if (J.state == LatchState::Armed && u >= c && !release) J.state = LatchState::Hold;
            if (J.state == LatchState::Hold) {
                if (release) J.state = LatchState::Released;
                else if (u < c) solveAxial(A, B, (c - u) / 1000);
            }
            if (J.state == LatchState::Released && !release) J.state = LatchState::Armed;  // catches again when it comes home
        }
    }
    for (auto& J : S.joints) {
        if (J.type == JT::Magwell) { solveMagwell(S, J); continue; }
        if (J.merged) continue;
        Body &A = *J.A, &B = *J.B;
        if (J.type == JT::Latch) continue;  // (held shut: above; catches that hold a part open: with the rotation joints, below)
        if (J.type == JT::Spring) {  // a coil spring compressed to solid height becomes a hard stop
            if (J.j->kind != "coil") continue;
            double solid = (J.j->turns + 2) * J.j->wire / 1000;
            V2 pa = wpt(A, J.la), pb = wpt(B, J.lb);
            double dx = pa.x - pb.x, dy = pa.y - pb.y, L = std::hypot(dx, dy);
            if (L > 1e-9 && L < solid) solve(A, B, pa, pb, dx / L, dy / L, solid - L);
            continue;
        }
        if (J.type == JT::Pin || J.type == JT::Weld) {
            V2 pa = wpt(A, J.la), pb = wpt(B, J.lb);
            double dx = pb.x - pa.x, dy = pb.y - pa.y, L = std::hypot(dx, dy);
            if (L > 1e-9) solve(A, B, pa, pb, dx / L, dy / L, L);
            if (J.type == JT::Weld) solveAng(A, B, 0);
        } else if (J.type == JT::Track) {
            V2 pa = wpt(A, J.la), bq; double best = 1e18;
            for (size_t i = 0; i + 1 < J.path.size(); i++) {
                double d2; V2 q = closestOnSeg(pa, wpt(B, J.path[i]), wpt(B, J.path[i + 1]), &d2);
                if (d2 < best) { best = d2; bq = q; }
            }
            double L = std::sqrt(best);
            if (L > 1e-9) solve(A, B, pa, bq, (bq.x - pa.x) / L, (bq.y - pa.y) / L, L);
            if (J.j->lockRot) solveAng(A, B, 0);
        }
    }
    // fingers on the controls: each presses toward a point moving at finger speed, with at most its rated force,
    // so a trigger that suddenly breaks free follows through at finger speed instead of flying
    for (auto& p : S.pushers) {
        Body& b = *p.b;
        V2 w = wpt(b, p.l);
        if (!p.on) { p.wasOn = false; p.heldT = 0; p.moved = 0; p.stuckTold = false; continue; }
        if (!p.wasOn) { p.wasOn = true; p.anchor = w; p.ext = 0; p.heldT = 0; p.moved = 0; }
        double done = (w.x - p.anchor.x) * p.dx + (w.y - p.anchor.y) * p.dy;
        p.heldT += H; p.moved = std::max(p.moved, done);
        p.ext = std::min(p.ext + 0.25 * H, std::max(done, 0.0) + 0.0015);  // a blocked finger stops just past where it is
        double d = p.ext - done;
        if (d <= 0) continue;  // a finger only pushes
        Body& rb = b.root ? *b.root : b;
        double rx = w.x - rb.x, ry = w.y - rb.y, cr = rx * p.dy - ry * p.dx;
        double wgt = rb.invM + rb.invI * cr * cr, alpha = 1.0 / 20000.0;  // fingertip stiffness 20 kN/m
        if (wgt <= 0) continue;
        double lam = std::min(d / (wgt + alpha / (H * H)), p.force * H * H);
        solve(b, S.world, w, {w.x + p.dx * d, w.y + p.dy * d}, p.dx, p.dy, lam * wgt);
    }
    // hands: a stiff grip that can push or pull with at most handStrength newtons (the mouse's, and an animation's two)
    for (Sim::Hand* hp : {&S.hand, &S.animHand[0], &S.animHand[1]}) {
        const Sim::Hand& hd = *hp;
        if (!hd.on || !hd.b || hd.b->fixed || hd.b->gone) continue;
        Body& b = *hd.b;
        V2 p = wpt(b, hd.l);
        double dx = hd.t.x - p.x, dy = hd.t.y - p.y, L = std::hypot(dx, dy);
        if (L > 1e-9) {
            Body& rb = b.root ? *b.root : b;
            double nx = dx / L, ny = dy / L, rx = p.x - rb.x, ry = p.y - rb.y, cr = rx * ny - ry * nx;
            double w = rb.invM + rb.invI * cr * cr, alpha = 1.0 / 30000.0;  // grip stiffness 30 kN/m
            double lam = std::min(L / (w + alpha / (H * H)), S.handStrength * H * H);
            solve(b, S.world, p, hd.t, nx, ny, lam * w);
        }
    }
    for (auto& b : S.bodies) if (b.rollParent) reshapeRolled(b);
    for (auto& b : S.bodies) bbox(b);
    for (int it = 0; it < 3; it++) {  // several passes so stacked contacts (rails, lugs) stay stiff under big impulses
        if (it) for (auto& b : S.bodies) if (!b.fixed) bbox(b);  // (once per pass; fixed parts never move)
        const bool sample = S.costTick % 32 == 0;   // (the failsafe's cost sampling: a timer round each pair now and then)
        if (S.pairCost.size() != S.pairs.size()) { S.pairCost.assign(S.pairs.size(), 0.f); S.pairOff.assign(S.pairs.size(), 0); }
        for (size_t pi = 0; pi < S.pairs.size(); pi++) {
            if (S.pairOff[pi]) continue;   // (stopped by the failsafe)
            Body &a = *S.pairs[pi].first, &b = *S.pairs[pi].second;
            if (a.bb[0] > b.bb[2] || b.bb[0] > a.bb[2] || a.bb[1] > b.bb[3] || b.bb[1] > a.bb[3]) continue;
            if (std::fabs(a.z - b.z) >= a.zh + b.zh - 1e-5) continue;  // passing each other in depth
            if ((a.root ? a.root : &a)->swOut || (b.root ? b.root : &b)->swOut) continue;   // (0.10.17) swung out of the side view
            // friction between their materials: steel on steel is the design's own; rubber grips, polymer and brass slip
            double mu = it == 0 ? S.design.friction * std::sqrt((a.d ? materialOf(a.d->material).friction * wearFriction(*a.d) : 1.0) * (b.d ? materialOf(b.d->material).friction * wearFriction(*b.d) : 1.0)) : 0;
            if (sample) {
                auto t0 = std::chrono::steady_clock::now();
                contacts(a, b, mu); contacts(b, a, mu);
                S.pairCost[pi] += (float)std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            } else { contacts(a, b, mu); contacts(b, a, mu); }
        }
    }
    // loose parts rest on the baseplate
    for (auto& b : S.bodies) {
        b.grounded = false;
        if (b.fixed || !(b.loose || (b.isMag && !(MW && MW->A == &b)))) continue;
        for (auto& l : b.lp) {
            V2 w = wpt(b, l);
            if (w.y > S.groundY) { solve(b, S.world, w, {w.x, S.groundY}, 0, -1, w.y - S.groundY); b.grounded = true; }
        }
    }
    // rotation-coupled joints
    for (auto& J : S.joints) {
        if (J.type == JT::Magwell) continue;
        Body &A = *J.A, &B = *J.B;
        const JointDef& j = *J.j;
        if (J.type == JT::Cam) {
            if (A.invIr <= 0) continue;
            double u = axial(A, B, J.rel0) * 1000, f, s;
            interpTable(j.table, u, f, s);
            double sl = s * D2R * 1000;  // rad per metre
            double C = A.roll - f * D2R, w = A.invIr + sl * sl * (A.invM + B.invM);
            if (w <= 0) continue;
            double l = -C / w;
            A.roll += A.invIr * l;
            double ax = std::cos(B.a), ay = std::sin(B.a), du = -sl * l;
            A.x += ax * du * A.invM; A.y += ay * du * A.invM;
            B.x -= ax * du * B.invM; B.y -= ay * du * B.invM;
        } else if (J.type == JT::Lug) {
            double u = axial(A, B, J.rel0), un = j.unlock * D2R;
            // (a bolt can't go forward of home in a fixed receiver; a barrel locked to a moving slide parts from it
            // freely once unlocked: the slide runs on back without it)
            if (u > 0 && (B.fixed || &B == &S.world)) solveAxial(A, B, -u);
            J.engaged = std::fabs(A.roll) < un && u > -0.0006 && u < 0.0015;   // (turned shut and at home in it, not just turned)
            if (J.engaged) solveAxial(A, B, -axial(A, B, J.rel0));
            if (j.blockOpen && u < -0.002 && A.invIr > 0 && A.roll < un) A.roll = un;
        } else if (J.type == JT::AutoLug) {
            if (J.broken) { J.engaged = false; continue; }
            double u = axial(A, B, J.rel0), dir = A.rmax >= A.rmin ? 1 : -1, turned = (A.roll - A.rmin) * dir;
            J.engaged = turned < J.un && u > -0.0015;
            if (J.engaged) solveAxial(A, B, -u);                          // turned shut at home: held there
            else if (J.raceway && u < -0.0015) A.roll = A.rmax;          // a straight pull's head: fully turned until it's home
            else if (turned < J.un) A.roll = A.rmin + dir * J.un;        // away from home it can't turn shut (the lugs ride in their raceways)
        } else if (J.type == JT::Latch && !j.holdShut) {
            double u = axial(A, B, J.rel0) * 1000, c = j.catchAt;
            if (J.state == LatchState::Armed && u <= c) J.state = LatchState::Hold;
            if (J.state == LatchState::Hold) {
                double r = J.R ? axial(*J.R, B, J.relR0) * 1000 : 0;
                if (J.R && r >= j.releaseAt) J.state = LatchState::Released;
                else if (u > c) solveAxial(A, B, (c - u) / 1000);
            }
            if (J.state == LatchState::Released && u > c + 5) J.state = LatchState::Armed;
        }
    }
    for (auto& b : S.bodies)
        if (b.invIr > 0) b.roll = std::clamp(b.roll, b.rmin, b.rmax);
    if (S.costTick % 32 == 0) {
        auto t0 = std::chrono::steady_clock::now();
        cartridgeStep(S);
        S.roundCost += (float)std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    } else cartridgeStep(S);
    S.costTick++;
    for (auto& b : S.bodies) if (!b.pieces.empty() && !b.fixed) placePieces(b);
    for (auto& b : S.bodies) {
        if (b.fixed) continue;
        if (b.root) {  // a piece moves with its assembly
            Body& r = *b.root;
            b.vx = r.vx - r.w * (b.y - r.y); b.vy = r.vy + r.w * (b.x - r.x); b.w = r.w;
            continue;
        }
        b.vx = (b.x - b.px) / H; b.vy = (b.y - b.py) / H; b.w = (b.a - b.pa) / H; b.wr = (b.roll - b.pr) / H;
        // nothing in a gun moves this fast; a bad step must not snowball into an explosion
        b.w = std::clamp(b.w, -2000.0, 2000.0); b.wr = std::clamp(b.wr, -2000.0, 2000.0);
        double sp = std::hypot(b.vx, b.vy), vmax = 60;
        if (b.isRound && b.rs != RS::Loose) {  // a cartridge knocked about inside the action: a few metres a second, not a ricochet
            b.w = std::clamp(b.w, -800.0, 800.0); vmax = 12;
        }
        if (sp > vmax) { b.vx *= vmax / sp; b.vy *= vmax / sp; }
        if (b.grounded) {  // resting on the baseplate: no bounce, and friction against sliding and rolling
            if (b.vy < -0.02) b.vy = -0.02;
            b.vx *= 0.995; b.w *= 0.98;
        }
        if (S.hand.on && S.hand.b == &b) { b.vx *= 0.9985; b.vy *= 0.9985; b.w *= 0.995; }
    }
    // the frame's side of every spring, contact and joint: the recoil you would feel
    S.frameForce = {0, 0};
    for (auto& b : S.bodies) {
        if (!b.fixed || b.gone) continue;
        S.frameForce.x += b.fx + b.rfx / H; S.frameForce.y += b.fy + b.rfy / H;
    }
    if (S.t >= S.fireT && S.t < S.fireT + 0.25) {
        double back = -S.frameForce.x * std::cos(S.CH ? S.CH->a : 0) - S.frameForce.y * std::sin(S.CH ? S.CH->a : 0);
        S.recoilWin[S.recoilIdx++ % 8] = back;  // rigid impacts spike for one substep; a hand feels the average
        double avg = 0;
        for (double v : S.recoilWin) avg += v / 8;
        S.recoilPeak = std::max(S.recoilPeak, avg);
        S.recoilImpulse += back * H;
    }
    S.t += H;
    // feeding and firing
    for (int k = 1; k < chamberCount(S); k++) {  // the further chambers: their extractors take hold when the breech closes
        useChamber(S, k);
        if (!S.BR || !S.hasFace) continue;
        double gap = breechGap(S);
        if (gap < 1 && (S.chambered || S.spent)) S.gripped = true;
        if (gap < 1 && S.inTransit) { S.inTransit = false; S.chambered = true; }
    }
    useChamber(S, 0);
    if (S.BR && S.hasFace) {
        double gap = breechGap(S), feed = S.cheatFeed ? std::max(2.0, std::min(br.feed, br.cart.oal * 0.6)) : br.feed;
        if (gap < 1 && (S.chambered || S.spent)) S.gripped = true;  // the extractor takes hold when the breech closes on it
        if (gap > feed && !S.physicalFeed) {  // simplified feeding: rounds jump from magazine to chamber
            if (S.spent) { S.spent = false; S.gripped = false; S.events.push_back({Ev::Eject, S.t}); }   // the case is out: the extractor holds nothing now
            if (S.chambered && S.gripped) {  // opening a loaded action pulls the live round out and throws it clear
                S.chambered = false; S.gripped = false;
                V2 f = wpt(*S.BR, S.faceB);
                BoreLine L = boreLine(S);
                double ux = L.ok ? L.dir.x : 1, uy = L.ok ? L.dir.y : 0;
                spawnRound(S, {(f.x + ux * 0.002) * 1000, (f.y + uy * 0.002 - 0.004) * 1000}, S.BR->vx * 0.3 + 0.25, -1.3);
                S.events.push_back({Ev::EjectLive, S.t});
            }
            if (!S.chambered && !S.inTransit) {
                if (S.feedMode == "magazine") { Body* m = seatedMag(S); if (m && m->rounds > 0) { m->rounds--; S.inTransit = true; } }
                else if (S.feedMode == "internal" && S.rounds > 0) { S.rounds--; S.inTransit = true; }
            }
        } else if (gap > feed && S.feedMode == "magazine" && !S.chambered && !S.inTransit) {
            // a tube (rounds nose to tail) feeds the simple way for now, even with physical rounds: the round reaches the
            // chamber once the action has opened this far. (Feeding it physically needs a carrier you draw: to come.)
            Body* m = seatedMag(S);
            if (m && m->rounds > 0 && m->d && m->d->roundStyle == "line" && m->d->roundPath.size() >= 2 && m->d->tubeFeed != "physical") { m->rounds--; S.inTransit = true; }
        }
        if (gap < 1 && S.inTransit) { S.inTransit = false; S.chambered = true; }
        if (S.strikerIgnition) {  // fires when the striker's tip hits the primer hard enough
            // (with several chambers: whichever primer it comes down on)
            Body& st = *S.STR;
            V2 tip = wpt(st, S.strTip);
            double rx = tip.x - st.x, ry = tip.y - st.y;
            double d = 1e9; int hit = 0;
            for (int k = 0; k < chamberCount(S); k++) {
                useChamber(S, k);
                if (!S.BR || !S.hasFace) continue;
                V2 primer = wpt(*S.BR, S.faceB);
                if (muzzle::needsCap(S, k)) {   // a percussion cap: the hammer has to come down on its nipple
                    const std::string& cid = k == 0 ? S.design.breech.chamber : S.design.breech.more[k - 1].chamber;
                    V2 n = designToWorld(S, cid, muzzle::nippleAt(S.design, k));
                    primer = {n.x / 1000, n.y / 1000};
                }
                double dk = std::hypot(tip.x - primer.x, tip.y - primer.y);
                if (br.cart.kind == "rimfire") {  // the priming is in the rim: only a blow on its edge (above or below the bore) fires it
                    double rr = std::max(0.5, br.cart.rimDia / 2 - 0.6) / 1000, ux = -std::sin(S.CH->a), uy = std::cos(S.CH->a);
                    dk = std::min(std::hypot(tip.x - primer.x - ux * rr, tip.y - primer.y - uy * rr), std::hypot(tip.x - primer.x + ux * rr, tip.y - primer.y + uy * rr));
                }
                if (dk < d) { d = dk; hit = k; }
            }
            useChamber(S, hit);
            // against the bolt it rides in; a firing pin fixed in the bolt face (an open bolt's) strikes as the bolt does
            const Body* stR = st.root ? st.root : &st;
            const Body* brR = S.BR->root ? S.BR->root : S.BR;
            const Body& ref = stR == brR ? *S.CH : *S.BR;
            double sx = tip.x - stR->x, sy = tip.y - stR->y;   // (a welded-on piece moves as its assembly does)
            double vx = stR->vx - stR->w * sy - ref.vx, vy = stR->vy + stR->w * sx - ref.vy;
            (void)rx; (void)ry;
            if (d > 0.004) S.primed = true;
            if (S.primed && d < 0.0012 && std::hypot(vx, vy) > br.igniteSpeed && S.t > S.fireT + dur * 2) {
                S.primed = false;
                if (inBattery(S)) strike(S);
            }
            useChamber(S, 0);
        } else if (br.openBolt) {
            // An open bolt: the trigger lets the bolt off the sear; it fires the round it closes on.
            bool burst = br.fireMode == "burst", full = br.fullAuto();
            double at = searPoint(br);
            if (!S.trigger || !S.fcgOk || br.fireMode == "safe") S.pressed = false;   // (a pull is kept until it's acted on, or let go; on safe or with no fire control it does nothing)
            bool fresh = S.pressed;
            bool pulled = true;
            for (auto& p : S.pushers) {  // a trigger part bound to FIRE has to be pulled 2 mm first
                if (p.key != "fire") continue;
                V2 w = wpt(*p.b, p.l), w0{p.b->x0 + p.l.x, p.b->y0 + p.l.y};
                pulled = (w.x - w0.x) * p.dx + (w.y - w0.y) * p.dy >= 0.002;
                break;
            }
            if (S.searHeld && pulled && S.fcgOk && br.fireMode != "safe" && (fresh || (S.trigger && full)) && S.t > S.fireT + dur * 2) {
                S.searHeld = false; S.boltFree = true; S.searUp = false; S.homeT = -1; S.pressed = false;
                if (burst) S.burstLeft = std::max(1, br.burst);
            }
            // home: right up against the breech face (or come to rest on the round it pushed in), not just within the
            // millimetre of play a closed action is allowed, or it fires while still running in, short of the face
            bool home = false;
            if (S.boltFree && inBattery(S)) {
                const Body& Rb = S.BR->root ? *S.BR->root : *S.BR;
                const Body& Rc = S.CH->root ? *S.CH->root : *S.CH;
                double rel = std::hypot(Rb.vx - Rc.vx, Rb.vy - Rc.vy);
                home = gap <= 0.15 || rel < 0.05;
            }
            if (home) {
                if (S.chambered && S.t > S.fireT + dur * 2) {
                    fireChamber(S);
                    if (burst) S.burstLeft--;
                    bool more = S.trigger && (full || (burst && S.burstLeft > 0));
                    if (!more) { S.boltFree = false; S.searUp = true; }
                    S.homeT = -1;
                } else if (!S.chambered) {   // home on nothing (or nothing fed in time): it stays closed
                    if (S.homeT < 0) S.homeT = S.t;
                    else if (S.t - S.homeT > 0.003) { S.boltFree = false; S.searUp = true; S.homeT = -1; S.events.push_back({Ev::Click, S.t}); }
                }
            }
            if (S.boltFree && !S.trigger && (full || burst)) S.searUp = true;   // let go: the sear comes up for the next return
            if (S.searUp && !S.searHeld && gap >= at) { S.searHeld = true; S.boltFree = false; }
        } else {
            // The built-in hammer or striker: no parts, but the action must open far enough to cock it again.
            if (!S.handCocked && (br.cockAt <= 0 || gap >= br.cockAt)) S.cocked = true;   // (a muzzle loader's is cocked by the thumb)
            auto ignite = [&]() {  // the hammer reaches the primer
                S.igniteAt = -1;
                int n = chamberCount(S);
                if (n == 1) {
                    if (!inBattery(S)) return;
                    strike(S);
                    return;
                }
                // several chambers: the next loaded one in turn, or every loaded one at once (a volley)
                bool closed = false, fired = false;
                for (int i = 0; i < n && !(fired && br.fireOrder != "together"); i++) {
                    int k = br.fireOrder == "together" ? i : (S.nextChamber + i) % n;
                    useChamber(S, k);
                    if (!S.BR || !S.hasFace || !inBattery(S)) continue;
                    closed = true;
                    bool capped = muzzle::needsCap(S, k) && muzzle::capIndex(S, k) < (int)S.capped.size() && S.capped[muzzle::capIndex(S, k)];
                    if (S.chambered || capped) {   // (a cap on an empty bore still goes off)
                        if (strike(S)) { fired = true; S.nextChamber = (k + 1) % n; }
                        else if (capped) fired = br.fireOrder != "together";   // (the pull went to that one)
                    }
                }
                useChamber(S, 0);
                if (closed && !fired) S.events.push_back({Ev::Click, S.t});
            };
            if (S.igniteAt >= 0 && S.t >= S.igniteAt) ignite();
            bool burst = br.fireMode == "burst", full = br.fullAuto();
            if (!S.fcgOk || br.fireMode == "safe") { S.pressed = false; S.burstLeft = 0; full = burst = false; }   // (no fire control group, or on safe: the trigger does nothing)
            // a held trigger keeps firing in full-auto, and until the burst is spent; a fresh pull is needed otherwise
            bool want = S.pressed || (S.trigger && (chamberCount(S) == 1 ? S.chambered : anyChambered(S)) && (full || (burst && S.burstLeft > 0)));
            if (want && S.igniteAt < 0 && S.t > S.fireT + dur * 2) {
                bool ok = inBattery(S);
                for (int k = 1; k < chamberCount(S) && !ok; k++) { useChamber(S, k); ok = S.BR && S.hasFace && inBattery(S); }  // any one closed
                useChamber(S, 0);
                for (auto& p : S.pushers) {  // with a trigger part bound to FIRE, the shot waits until it has been pulled 2 mm
                    if (p.key != "fire") continue;
                    V2 w = wpt(*p.b, p.l), w0{p.b->x0 + p.l.x, p.b->y0 + p.l.y};
                    if ((w.x - w0.x) * p.dx + (w.y - w0.y) * p.dy < 0.002) ok = false;
                    break;
                }
                if (ok) {
                    bool fresh = S.pressed;
                    S.pressed = false;
                    if (fresh && burst) S.burstLeft = std::max(1, br.burst);
                    if (S.cocked || br.doubleAction) {
                        if (fresh && hasCylinder(S) && br.cylinder.indexBy.empty()) cylinderIndex(S);   // double action: the pull turns the cylinder first
                        S.cocked = !S.handCocked && br.cockAt <= 0;  // it falls; older designs are cocked again at once
                        S.deadPull = false;
                        if (burst) S.burstLeft--;
                        S.igniteAt = S.t + br.lockTime / 1000;
                        if (br.lockTime <= 0) ignite();
                    } else if (fresh) {
                        S.deadPull = true;  // single action with the hammer down: the trigger moves and nothing happens
                        S.burstLeft = 0;
                    }
                }
            }
        }
    }
    swingHold(S);   // (0.10.17) a part swung out of the side view stays put there
}

// ---------- recorded animations: the hands move through the keys; a gripping hand holds its part and pulls it
bool playAnim(Sim& S, const std::string& slotIn, bool exact) {
    std::string slot = slotIn;
    if (!exact && slot.find('~') == std::string::npos) {   // one of its versions that has keys, at random (for variety)
        std::vector<std::string> have;
        for (auto& v : animVersions(S.design, slot)) { auto f = S.design.anims.find(v); if (f != S.design.anims.end() && !f->second.keys.empty()) have.push_back(v); }
        if (have.size() > 1) {
            static thread_local unsigned long long rs = 0x9E3779B97F4A7C15ull ^ (unsigned long long)std::chrono::steady_clock::now().time_since_epoch().count();
            rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17;
            slot = have[rs % have.size()];
        } else if (have.size() == 1) slot = have[0];
    }
    auto it = S.design.anims.find(slot);
    if (it == S.design.anims.end() || it->second.keys.empty()) return false;
    S.animSlot = slot; S.animT = 0; S.animKeysDone = 0; S.animWait = 0;
    S.clipLeft = -1; S.stripTotal = S.stripDone = 0; S.clipSeated = false; S.stripClock = -1;
    for (auto& h : S.animHand) h.on = false;
    return true;
}
bool animPlaying(const Sim& S) { return S.animT >= 0; }
int clipInHand(const Sim& S) { return S.animT >= 0 && !S.clipSeated ? S.clipLeft : -1; }
int clipSeatedLeft(const Sim& S) { return S.clipSeated ? std::max(0, S.clipLeft) : -1; }
static double stripNow(const Sim& S) { return S.stripClock >= 0 ? S.stripClock : S.animT; }
double clipSlide(const Sim& S) {   // (0.10.0) the next round's way off the clip into the magazine while stripping (0..1), else -1
    double now = stripNow(S);
    if (now < 0 || S.clipLeft <= 0 || S.stripTotal <= 0 || S.stripDone >= S.stripTotal) return -1;
    double span = std::max(1e-6, S.stripTo - S.stripFrom);
    double u = (now - S.stripFrom) / span * S.stripTotal - S.stripDone;
    return u < 0 ? -1 : std::clamp(u, 0.0, 1.0);
}
// the magazine a clip strips into: the seated one, else any built-in one
Body* clipTarget(Sim& S) {
    if (Body* m = seatedMag(S)) return m;
    for (auto& b : S.bodies) if (!b.gone && b.builtInMag && b.d) return &b;
    return nullptr;
}
static int clipSizeOf(Sim& S) {
    Body* m = clipTarget(S);
    return m && m->d ? std::max(1, m->d->clipSize) : 5;
}
// rounds off the clip into the magazine, as far as the stripping has got by time t (all of them when t is past its end)
static void stripTo(Sim& S, double t) {
    if (S.stripDone >= S.stripTotal || S.clipLeft <= 0) return;
    double span = std::max(1e-6, S.stripTo - S.stripFrom);
    int want = (int)std::floor(S.stripTotal * std::clamp((t - S.stripFrom) / span, 0.0, 1.0) + 1e-9);
    Body* m = clipTarget(S);
    while (S.stripDone < want && S.clipLeft > 0) {
        S.stripDone++;
        if (!m || !m->d || m->rounds >= m->d->magCap) continue;   // full: the rest stay on the clip (as fillMagazines counts it)
        m->rounds++; m->idle = 0; S.clipLeft--;
        S.events.push_back({Ev::MagLoaded, S.t});
    }
}
Cheats& cheats() { static Cheats c; return c; }
std::string cheatsOn(const Sim& S) {
    std::string s;
    if (S.cheatFeed) s = "auto feed";
    if (S.cheatForce) s += s.empty() ? "brute force" : ", brute force";
    return s;
}
AnimHands animHandsNow(const Sim& S) {
    auto it = S.design.anims.find(S.animSlot);
    if (S.animT < 0 || it == S.design.anims.end()) { AnimHands o; o.firing = S.design.pose.firing; o.support = S.design.pose.support; return o; }
    AnimHands o = animAt(S.design, it->second, S.animT);
    for (int k = 0; k < 2; k++) {   // a gripping hand is where it holds the part (it moves with it)
        const Sim::Hand& hd = S.animHand[k];
        if (!hd.on || !hd.b) continue;
        V2 g = wpt(*hd.b, hd.l);
        (k == 0 ? o.firing : o.support).at = {g.x * 1000, g.y * 1000};
    }
    return o;
}
static Body* turner(Body* b) {   // the part that turns about the bore, for a part of it
    if (!b) return nullptr;
    Body* r = b->rollParent ? b->rollParent : b->root ? b->root : b;
    return r->invIr > 0 ? r : nullptr;
}
static void animTick(Sim& S) {
    if (S.animT < 0) return;
    auto it = S.design.anims.find(S.animSlot);
    if (it == S.design.anims.end()) { S.animT = -1; return; }
    const Animation& a = it->second;
    // follow the gun: while a gripped part hasn't caught up with the hand (or the bolt with its turn), the hands wait
    // for it, up to a second; a part that won't come gives up its hold on the clock and the animation carries on
    // (only while it's still coming: one held at a stop, or stuck, doesn't hold the hands up)
    bool lag = false;
    for (int k = 0; k < 2; k++) {
        const Sim::Hand& hd = S.animHand[k];
        if (!hd.on || !hd.b || hd.b->gone) continue;
        const Body& rb = hd.b->root ? *hd.b->root : *hd.b;
        V2 g = wpt(*hd.b, hd.l);
        double dx = hd.t.x - g.x, dy = hd.t.y - g.y, d = std::hypot(dx, dy);
        double coming = d > 0 ? ((rb.x - rb.px) * dx + (rb.y - rb.py) * dy) / (d * H) : 0;   // m/s toward the hand
        if (d > 0.004 && coming > 0.02) lag = true;   // (a hand against a spring always trails by a millimetre or two)
    }
    if (S.animTurning && S.rollHand.on && S.rollHand.b) {
        const Body& tb = *S.rollHand.b;
        double off = S.rollHand.t - tb.roll;
        if (std::fabs(off) > 15 * D2R && tb.wr * off > 0.2 * std::fabs(off)) lag = true;   // still turning toward it
    }
    if (S.stripClock >= 0) {}   // (0.10.20) a clip being stripped on its own: the hands hold the action open till it's done
    else if (lag && S.animWait < 1.0) S.animWait += H;
    else { S.animT += H; if (!lag) S.animWait = 0; }
    while (S.animKeysDone < a.keys.size() && a.keys[S.animKeysDone].t <= S.animT) {   // a key passed: its event
        const std::string& ev = a.keys[S.animKeysDone].event;
        Joint* J = magwell(S);
        if (ev != "strip" && S.stripClock < 0) stripTo(S, 1e18);   // (a stripping still going finishes at the next key)
        if (ev == "dropmag") dropMagazine(S);
        else if (ev == "lockback") { S.lockAsk = 1.0; S.releaseAsk = 0; }   // (0.10.15) the catch pushed up: the slide stays back once it's there
        else if (ev == "release") { S.releaseAsk = 0.1; S.lockAsk = 0; }    // the catch pressed down: the slide runs home
        else if (ev == "freshmag" && J) {
            if (J->A) quickReload(S); else spawnMagazine(S, {0, 0}, true);
        } else if (ev == "clipin") { S.clipLeft = clipSizeOf(S); S.stripTotal = S.stripDone = 0; S.clipSeated = false; }
        else if (ev == "strip") {
            stripTo(S, 1e18);
            if (S.clipLeft < 0) S.clipLeft = clipSizeOf(S);   // (no clip taken first: it takes one now)
            double t0 = a.keys[S.animKeysDone].t, t1 = t0 + 0.35;
            if (S.animKeysDone + 1 < a.keys.size()) t1 = std::max(t0 + 0.02, a.keys[S.animKeysDone + 1].t);
            S.stripFrom = t0; S.stripTo = t1; S.stripTotal = S.clipLeft; S.stripDone = 0;
            S.clipSeated = true;   // (0.10.20) in its guides over the magazine: the thumb pushes the rounds down out of it
        } else if (ev == "clipout" && S.clipLeft >= 0) { S.clipLeft = -1; S.stripTotal = S.stripDone = 0; S.clipSeated = false; S.events.push_back({Ev::ClipOut, S.t}); }
        else if (ev == "loadround" || ev == "loadfill") {   // (0.10.0) a round pushed in by hand: into a built-in magazine
            // with room (loadfill: topped up), else straight into the open chamber
            Body* m = nullptr;
            for (auto& b : S.bodies) if (!b.gone && b.builtInMag && b.d && b.rounds < b.d->magCap) { m = &b; break; }
            if (m) {
                int n = ev == "loadfill" ? m->d->magCap - m->rounds : 1;
                m->rounds += n; m->idle = 0;
                for (int q = 0; q < n; q++) S.events.push_back({Ev::MagLoaded, S.t});
            } else handLoad(S);
        }
        S.animKeysDone++;
    }
    if (S.stripClock < 0) stripTo(S, S.animT);
    if (S.animT > animLength(a)) {
        if (S.stripClock < 0) {   // (a strip on its own clock carries on)
            stripTo(S, 1e18);
            if (S.clipSeated) S.events.push_back({Ev::ClipOut, S.t});   // (a clip still in its guides is flicked out)
            S.clipLeft = -1; S.stripTotal = S.stripDone = 0; S.clipSeated = false;
        }
        S.animT = -1; for (auto& h : S.animHand) h.on = false;
        if (S.animTurning) { S.rollHand.on = false; S.animTurning = false; }
        return;
    }
    AnimHands hs = animAt(S.design, a, S.animT);
    for (int k = 0; k < 2; k++) {
        const HandHold& h = k == 0 ? hs.firing : hs.support;
        bool grip = (k == 0 ? hs.gripF : hs.gripS) && h.on;
        Sim::Hand& hd = S.animHand[k];
        V2 target{h.at.x / 1000, h.at.y / 1000};
        if (!grip) { hd.on = false; continue; }
        if (!hd.on) {   // taking hold: of the part it's on, where the hand is
            Body* b = nullptr;
            for (auto& x : S.bodies) if (!x.gone && x.id == h.part) { b = &x; break; }
            // a hand on a part that can't move (dropped on the frame) takes hold of the action under it instead (the
            // breech's assembly: a slide, a bolt; or a charging handle); a moving part is held as chosen ("holds" in the key)
            Body* BRr = S.BR ? (S.BR->root ? S.BR->root : S.BR) : nullptr;
            auto actionPart = [&](const Body& x) { const Body* r = x.root ? x.root : &x; return (BRr && r == BRr) || (x.d && x.d->ctrl == "handle"); };
            if (!b || b->fixed) {   // (a moving part the player chose is held as chosen)
                for (auto& x : S.bodies) {
                    if (x.gone || x.fixed || x.slice || !x.tmpl.empty() || !actionPart(x) || x.lp.size() < 3) continue;
                    V2 l = lpt(x, target);
                    if (inPoly(l.x, l.y, x.lp)) { b = &x; break; }
                }
            }
            if (!b || b->fixed) continue;   // (a fixed part: nothing to move, the hand just rests on it)
            hd.on = true; hd.b = b; hd.l = lpt(*b, target);
        }
        hd.t = target;
    }
    // turning a gripped part about the bore (a bolt handle lifted or pushed down)
    Body* tb = nullptr;
    for (auto& hd : S.animHand) if (hd.on && !tb) tb = turner(hd.b);
    if (tb && hs.turn >= 0) {
        S.rollHand = {true, tb, tb->rmin + hs.turn * D2R * (tb->rmax >= tb->rmin ? 1 : -1), 0};
        S.animTurning = true;
    } else if (S.animTurning) { S.rollHand.on = false; S.animTurning = false; }
}
std::string partName(const Body& b) { return b.d ? (b.d->name.empty() ? b.d->id : b.d->name) : std::string("a part"); }
namespace {
bool spare(const Body& b) {   // a thing the failsafe may take away: a round or case that isn't feeding, or a magazine out of the gun
    if (b.gone) return false;
    if (b.isRound) return b.rs == RS::Loose || (b.rs == RS::Free && (b.isCase || b.thrown));
    return b.isMag && b.loose;
}
// Anything flung off at an impossible speed (or broken numbers): a loose thing is taken away, a part of the gun is put
// back where it was drawn, at rest
void calmRunaways(Sim& S) {
    for (auto& b : S.bodies) {
        if (b.gone || b.fixed || b.root) continue;
        auto off = [](const Body& x) {
            double v = std::hypot(x.x - x.px, x.y - x.py) / H;
            return !std::isfinite(x.x) || !std::isfinite(x.y) || !std::isfinite(x.a) || v > 400 || std::fabs(x.x - x.x0) > 5 || std::fabs(x.y - x.y0) > 5;
        };
        bool bad = off(b);
        for (Body* p : b.pieces) bad = bad || off(*p);
        if (!bad) continue;
        if (spare(b) || b.isRound) { retireBody(S, b); S.notices.push_back("Took away a round or case that was flung off by the physics."); continue; }
        for (Body* x : b.pieces) { x->x = x->px = x->x0; x->y = x->py = x->y0; x->a = x->pa = 0; x->vx = x->vy = x->w = 0; }   // (its welded pieces too)
        b.x = b.px = b.x0; b.y = b.py = b.y0; b.a = b.pa = 0; b.vx = b.vy = b.w = 0;
        S.notices.push_back(partName(b) + " was flung off by the physics and has been put back: check what it overlaps or what pushes it.");
    }
}
// Less than 60% of the physics done each frame for a second: the costliest thing goes. Spare rounds, cases and dropped magazines are taken away; two
// parts of the gun that cost the most stop colliding with each other (the player is told, to fix the design)
void overloadCheck(Sim& S, double done, double dt) {   // done: the share of this frame's physics that got done
    if (done < 0.6) S.overT += dt; else S.overT = std::max(0.0, S.overT - dt * 0.5);
    for (auto& c : S.pairCost) c *= 0.97f;
    S.roundCost *= 0.97f;
    if (S.overT < 1.0) return;
    S.overT = 0;
    // cost by pair of parts (a cut part is several depth slices, each its own pair)
    std::map<std::pair<const void*, const void*>, float> byParts;
    float all = 0;
    for (size_t i = 0; i < S.pairCost.size(); i++) if (!S.pairOff[i]) {
        const void* x = S.pairs[i].first->d; const void* y = S.pairs[i].second->d;
        if (x > y) std::swap(x, y);
        byParts[{x, y}] += S.pairCost[i]; all += S.pairCost[i];
    }
    float most = 0; size_t mi = SIZE_MAX;
    for (size_t i = 0; i < S.pairCost.size(); i++) if (!S.pairOff[i]) {
        const void* x = S.pairs[i].first->d; const void* y = S.pairs[i].second->d;
        if (x > y) std::swap(x, y);
        if (byParts[{x, y}] > most) { most = byParts[{x, y}]; mi = i; }
    }
    if (most < 0.5f * all) mi = SIZE_MAX;   // (no one pair of parts hogging it: a big gun on a slow computer just runs slower, untouched)
    // rounds and cases cost the most: the spare ones go, oldest first (half of them)
    if (S.roundCost > most) {
        std::vector<Body*> sp;
        for (auto& b : S.bodies) if (b.isRound && spare(b)) sp.push_back(&b);
        size_t k = std::max<size_t>(1, sp.size() / 2);
        for (size_t i = 0; i < sp.size() && i < k; i++) retireBody(S, *sp[i]);
        if (!sp.empty()) S.notices.push_back("The physics was overloaded: cleared away " + std::to_string(std::min(k, sp.size())) + " loose rounds and cases.");
        S.roundCost = 0;
        if (!sp.empty()) return;
    }
    if (mi == SIZE_MAX) return;
    Body &a = *S.pairs[mi].first, &b = *S.pairs[mi].second;
    Body* ra = a.root ? a.root : &a; Body* rb = b.root ? b.root : &b;
    if (spare(*ra)) { retireBody(S, *ra); S.notices.push_back("The physics was overloaded: took away a dropped magazine."); }
    else if (spare(*rb)) { retireBody(S, *rb); S.notices.push_back("The physics was overloaded: took away a dropped magazine."); }
    else {
        // every pair between those two parts (their depth slices too) stops colliding
        for (size_t i = 0; i < S.pairs.size(); i++) {
            Body* x = S.pairs[i].first; Body* y = S.pairs[i].second;
            if ((x->d == a.d && y->d == b.d) || (x->d == b.d && y->d == a.d)) S.pairOff[i] = 1;
        }
        S.notices.push_back("The physics was overloaded by " + partName(a) + " and " + partName(b) +
                            " pressing into each other, so they no longer collide on the bench. Check how they overlap in the designer.");
    }
    std::fill(S.pairCost.begin(), S.pairCost.end(), 0.f);
}
}  // namespace
int run(Sim& S, double dt, int maxSteps, double budgetMs) {
    int n = (int)std::lround(dt / H);
    if (maxSteps > 0) n = std::min(n, maxSteps);
    auto t0 = std::chrono::steady_clock::now();
    int done = 0;
    for (int i = 0; i < n; i++) {
        animTick(S); stripClockTick(S); substep(S); done++;
        if (S.cheatForce && i % 20 == 0) bruteForceTick(S);
        if (budgetMs > 0 && (i & 7) == 7 && std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() > budgetMs) break;
    }
    muzzle::tick(S, done * H);   // loading by hand, step by step
    if (S.barrelC > heat::AMBIENT) {   // the barrel cools toward the room
        if (S.barrelC > heat::RUINED) S.barrelRuined = true;   // (the steel loses its temper: it stays ruined)
        S.barrelC -= (S.barrelC - heat::AMBIENT) * std::min(1.0, S.barrelCool * done * H);
    }
    if (budgetMs > 0) {
        calmRunaways(S);
        overloadCheck(S, n > 0 ? (double)done / n : 1.0, dt);
    }
    return done;
}

}  // namespace sim
