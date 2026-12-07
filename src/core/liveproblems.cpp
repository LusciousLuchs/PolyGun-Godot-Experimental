// "Why is it unstable?" from the running physics (0.10.17, Alpha 10): the gun is run untouched for a moment, as the
// test bench would run it (nothing fired, nobody holding it), and what the parts actually do is read back in plain
// words: parts that shake (pushed back and forth between two things), parts that drift or fall away on their own,
// pins and tracks pulled apart (joints fighting each other), parts stuck inside other parts, and anything the
// physics had to put back. mechanismProblems (design.cpp) reads the drawing; this reads the motion.
#include "design.hpp"
#include "solver.hpp"
#include <algorithm>
#include <cmath>
#include <map>

namespace {
struct Track {
    double x0 = 0, y0 = 0, a0 = 0;      // where it started
    double path = 0, vmax = 0, vEnd = 0;
    int flips = 0;                       // its way of moving turned round (shaking)
    double pvx = 0, pvy = 0;
    bool seen = false;
};
int defIndexOf(const Design& d, const sim::Body& b) {
    if (!b.d) return -1;
    return d.bodyIndex(b.tmpl.empty() ? b.d->id : b.tmpl);
}
std::string nameOf(const sim::Body& b) { return sim::partName(b); }
std::string mm(double m) { char t[32]; std::snprintf(t, sizeof t, "%.1f mm", m * 1000); return t; }
// how deep one body's outline samples sit inside another's solid (m), and only where they share depth and a layer
double sunkIn(sim::Body& q, sim::Body& p) {
    if (std::fabs(q.z - p.z) >= q.zh + p.zh - 1e-5) return 0;
    double deepest = 0;
    V2 bq; double d;
    for (auto& s : q.samples) if (sim::solidPoint(p, sim::lpt(p, sim::wpt(q, s)), bq, d)) deepest = std::max(deepest, d);
    return deepest;
}
}  // namespace

std::vector<MechProblem> liveProblems(const Design& d, double seconds) {
    std::vector<MechProblem> out;
    if (d.energy.on) return out;   // (energy weapons hold every part fixed)
    auto S = sim::build(d);
    if (!S) return out;
    sim::Sim& s = *S;
    const double frame = 1.0 / 240;
    const int frames = std::max(8, (int)std::lround(seconds / frame));
    std::map<const sim::Body*, Track> tr;
    std::vector<double> jointErr(s.joints.size(), 0);
    auto roots = [&]() {
        std::vector<sim::Body*> r;
        for (auto& b : s.bodies) if (!b.fixed && !b.root && !b.gone && !b.isRound && !b.staged && !(b.isMag && b.loose) && b.d) r.push_back(&b);
        return r;
    };
    // overlaps as drawn, before anything moves (a part drawn deep inside another is thrown out on the first step)
    std::vector<double> drawnDeep(s.pairs.size(), 0);
    for (size_t k = 0; k < s.pairs.size(); k++) {
        sim::Body& a = *s.pairs[k].first; sim::Body& b = *s.pairs[k].second;
        if (a.isRound || b.isRound || a.isMag || b.isMag) continue;
        drawnDeep[k] = std::max(sunkIn(a, b), sunkIn(b, a));
    }
    for (auto* b : roots()) { auto& t = tr[b]; t.x0 = b->x; t.y0 = b->y; t.a0 = b->a; t.pvx = b->vx; t.pvy = b->vy; t.seen = true; }
    std::vector<std::string> notices;
    std::vector<double> pairDeep; std::vector<int> pairHits; int looks = 0;
    for (int f = 0; f < frames; f++) {
        double px[512]; int n = 0;
        auto rs = roots();
        for (auto* b : rs) { if (n < 510) { px[n++] = b->x; px[n++] = b->y; } }
        sim::run(s, frame);
        n = 0;
        for (auto* b : rs) {
            auto& t = tr[b];
            if (!t.seen) { t.x0 = b->x; t.y0 = b->y; t.a0 = b->a; t.seen = true; }
            double ox = n < 510 ? px[n] : b->x, oy = n < 510 ? px[n + 1] : b->y; n += 2;
            t.path += std::hypot(b->x - ox, b->y - oy);
            double v = std::hypot(b->vx, b->vy);
            t.vmax = std::max(t.vmax, v);
            t.vEnd = v;
            if (v > 0.02 && std::hypot(t.pvx, t.pvy) > 0.02 && b->vx * t.pvx + b->vy * t.pvy < 0) t.flips++;
            t.pvx = b->vx; t.pvy = b->vy;
        }
        if (f >= frames / 2)   // (the first half lets a part drawn a little off settle)
            for (size_t k = 0; k < s.joints.size(); k++) {
                auto& J = s.joints[k];
                if (!J.A || !J.B || J.merged) continue;
                double e = 0;
                if (J.type == sim::JT::Pin) e = std::hypot(sim::wpt(*J.A, J.la).x - sim::wpt(*J.B, J.lb).x, sim::wpt(*J.A, J.la).y - sim::wpt(*J.B, J.lb).y);
                else if (J.type == sim::JT::Track && J.path.size() >= 2) {
                    V2 pa = sim::wpt(*J.A, J.la); double best = 1e18;
                    for (size_t i = 0; i + 1 < J.path.size(); i++) { double d2; sim::closestOnSeg(pa, sim::wpt(*J.B, J.path[i]), sim::wpt(*J.B, J.path[i + 1]), &d2); best = std::min(best, d2); }
                    e = std::sqrt(best);
                } else continue;
                jointErr[k] = std::max(jointErr[k], e);
            }
        if (f % 4 == 0) {   // overlaps, watched through the run (a part shoved in and out isn't caught by a last look)
            if (pairDeep.size() != s.pairs.size()) { pairDeep.assign(s.pairs.size(), 0); pairHits.assign(s.pairs.size(), 0); }
            looks++;
            for (size_t k = 0; k < s.pairs.size(); k++) {
                sim::Body& a = *s.pairs[k].first; sim::Body& b = *s.pairs[k].second;
                if (a.gone || b.gone || a.isRound || b.isRound) continue;
                if (a.bb[0] > b.bb[2] || b.bb[0] > a.bb[2] || a.bb[1] > b.bb[3] || b.bb[1] > a.bb[3]) continue;
                double deep = std::max(sunkIn(a, b), sunkIn(b, a));
                pairDeep[k] = std::max(pairDeep[k], deep);
                if (deep > 0.5e-3) pairHits[k]++;
            }
        }
        for (auto& m : s.notices) if (std::find(notices.begin(), notices.end(), m) == notices.end()) notices.push_back(m);
        s.notices.clear();
    }
    // what each moving piece did
    for (auto& [bp, t] : tr) {
        const sim::Body& b = *bp;
        if (b.gone) continue;
        int pi = defIndexOf(d, b);
        double moved = std::hypot(b.x - t.x0, b.y - t.y0), turned = std::fabs(std::remainder(b.a - t.a0, 2 * 3.14159265358979)) * 180 / 3.14159265358979;
        if (t.flips >= 6 && t.vmax > 0.05) {
            // what it's pressed between: the parts it ends up overlapping
            std::vector<std::string> by;
            for (size_t k = 0; k < s.pairs.size() && k < pairDeep.size(); k++) {
                auto& P = s.pairs[k];
                sim::Body* o = P.first == bp || P.first->root == bp ? P.second : P.second == bp || P.second->root == bp ? P.first : nullptr;
                if (!o || (pairDeep[k] < 0.05e-3 && drawnDeep[k] < 0.05e-3)) continue;
                std::string nm = nameOf(*o);
                if (std::find(by.begin(), by.end(), nm) == by.end()) by.push_back(nm);
            }
            std::string with = by.empty() ? std::string(" (nothing it touches stands out: check its springs and joints)") :
                               by.size() == 1 ? " against " + by[0] : " between " + by[0] + " and " + by[1];
            char v[48]; std::snprintf(v, sizeof v, "%.2f m/s", t.vmax);
            out.push_back({nameOf(b) + " shakes on its own" + with + ": it turned round " + std::to_string(t.flips) + " times, up to " + v +
                           ". Parts pushed together by springs or joints from both sides fight; give it room or a stop.", pi, -1, true});
        } else if (moved > 0.015 || turned > 20 || t.vEnd > 0.05) {
            std::string what = t.vEnd > 0.05 ? " and is still moving" : "";
            out.push_back({nameOf(b) + " moves on its own: " + mm(moved) + (turned > 5 ? " and " + std::to_string((int)std::lround(turned)) + " degrees" : std::string()) + what +
                           ". Nothing holds it where it's drawn: a stop, a spring against a stop or a joint would.", pi, -1, t.vEnd > 0.05 || moved > 0.04});
        } else if (moved > 0.003) {
            out.push_back({nameOf(b) + " settles " + mm(moved) + " from where it's drawn (a spring or its weight takes it to its stop). Fine if that's its rest.", pi, -1, false});
        }
    }
    // joints pulled apart: two joints (or a joint and a part) fighting over where a part should be
    for (size_t k = 0; k < s.joints.size(); k++) {
        if (jointErr[k] < 0.5e-3) continue;
        auto& J = s.joints[k];
        std::string kind = J.type == sim::JT::Pin ? "pin" : "track";
        out.push_back({"The " + kind + " between " + nameOf(*J.A) + " and " + nameOf(*J.B) + " is pulled " + mm(jointErr[k]) +
                       " apart: something pulls against it (another joint, a part in the way, or a spring too strong for it).", -1, J.defIndex, jointErr[k] > 1e-3});
    }
    // parts drawn inside each other
    int stuck = 0;
    for (size_t k = 0; k < drawnDeep.size(); k++) {
        if (stuck >= 6 || drawnDeep[k] < 0.5e-3) continue;
        sim::Body& a = *s.pairs[k].first; sim::Body& b = *s.pairs[k].second;
        int pi = defIndexOf(d, a.fixed ? b : a);
        out.push_back({nameOf(a.fixed ? b : a) + " is drawn " + mm(drawnDeep[k]) + " inside " + nameOf(a.fixed ? a : b) +
                       ". The physics shoves them apart at once, hard: move one, or put them on different layers if they shouldn't touch.", pi, -1, true});
        stuck++;
    }
    // parts stuck inside each other while it ran
    for (size_t k = 0; k < s.pairs.size() && k < pairDeep.size(); k++) {
        if (stuck >= 6) break;
        sim::Body& a = *s.pairs[k].first; sim::Body& b = *s.pairs[k].second;
        if (a.isRound || b.isRound) continue;
        double deep = pairDeep[k];
        if (deep < 0.5e-3 || pairHits[k] * 3 < looks || (k < drawnDeep.size() && drawnDeep[k] >= 0.5e-3)) continue;   // (deep in, a third of the time or more; not told twice)
        int pi = defIndexOf(d, a.fixed ? b : a);
        out.push_back({nameOf(a) + " is stuck " + mm(deep) + " inside " + nameOf(b) + ". The physics pushes them apart every step: move one, or put them on different layers.", pi, -1, true});
        stuck++;
    }
    for (auto& m : notices) out.push_back({m, -1, -1, true});
    std::stable_sort(out.begin(), out.end(), [](const MechProblem& x, const MechProblem& y) { return x.serious > y.serious; });
    return out;
}
