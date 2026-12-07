// Gunsmith3D - heat (see heat.hpp).
#include "heat.hpp"
#include "solver.hpp"

#include <algorithm>
#include <cmath>

namespace heat {
namespace {
// how hot a part gets (J/(kg K)), how well it carries heat to its surface (W/(m K)), and how much hotter than steel
// it can run before it melts
struct Row { const char* id; MatHeat h; };
const Row ROWS[] = {
    {"steel", {460, 50, 1.0}},          {"iron", {450, 55, 0.95}},         {"brass", {380, 110, 0.7}},
    {"aluminum", {900, 205, 0.5}},      {"alloy", {880, 150, 0.55}},       {"wood", {1700, 0.15, 0.2}},
    {"polymer", {1500, 0.3, 0.25}},     {"rubber", {2000, 0.15, 0.15}},    {"glass", {840, 1, 0.6}},
    {"clear", {1200, 0.2, 0.2}},        {"titanium", {560, 7, 1.4}},       {"ceramic", {750, 120, 3.0}},
    {"graphene", {710, 1500, 1.2}},     {"tungsten", {134, 170, 3.5}},     {"phasechange", {6000, 40, 0.5}},
    {"superconductor", {380, 400, 0.6}}, {"carbon", {800, 10, 0.4}},   {"copper", {385, 400, 0.75}},
    {"bronze", {380, 60, 0.68}},        {"gunmetal", {380, 75, 0.68}},
};
double surfaceM2(const BodyDef& b) {   // both faces and the sides
    double a = std::fabs(sim::polyArea(b.pts)), per = 0;
    for (size_t i = 0; i < b.pts.size(); i++) { const V2& p = b.pts[i]; const V2& q = b.pts[(i + 1) % b.pts.size()]; per += std::hypot(q.x - p.x, q.y - p.y); }
    return (2 * a + per * b.thick) * 1e-6;
}
double shed(const BodyDef& b) {   // how much of its surface counts (m^2): heat has to get there through the material
    double k = matHeat(b.material).cond;
    return surfaceM2(b) * (k / (k + 20)) * (b.heatSink ? 3.0 : 1.0);
}
// the kind's share of energy that becomes the shot (the rest is heat)
double kindEff(const std::string& k) { return k == "plasma" ? 0.25 : k == "beam" ? 0.25 : k == "scatter" ? 0.4 : 0.4; }
// tuning (measured on the starting energy weapon: a bolt gun warms about 3% a shot and sheds about 12% of its heat a
// second; plasma reaches the cut-out within its 12 shots)
constexpr double SHOT_HEAT = 80;    // J of heat per point of damage, per unit of (1/eff - 1)
constexpr double RAIL_HEAT = 8.0;   // a railgun's waste joules count this much
constexpr double SHED_E = 480000;   // W per m^2 per % of heat (energy weapons: coolant loops in the sci-fi)
constexpr double SHED_G = 150;      // W per m^2 per kelvin (a barrel in air)
constexpr double LIMIT_K = 100;     // an energy weapon's 100%: kelvin over the room
}  // namespace

MatHeat matHeat(const std::string& m) {
    for (auto& r : ROWS) if (m == r.id) return r.h;
    return ROWS[0].h;
}
double partMassKg(const BodyDef& b) {
    if (b.mass > 0) return b.mass / 1000;
    double v = std::fabs(sim::polyArea(b.pts)) * b.thick;
    return std::max(v * 0.1, v - boreVolume(b)) * densityOf(b);   // (a weighed barrel: less its bore)
}

Rail rail(const Design& d, double heatPct) {
    Rail r;
    const EnergyDef& e = d.energy;
    r.lengthMm = std::hypot(d.breech.muzzle.x - d.breech.face.x, d.breech.muzzle.y - d.breech.face.y);
    int sc = 0;
    for (auto& b : d.bodies) if (b.magnet) { r.coils++; if (b.material == "superconductor") sc++; }
    r.superFrac = r.coils ? (double)sc / r.coils : 0;
    double base = std::min(0.5, 0.05 + 0.045 * r.coils) * std::sqrt(std::clamp(r.lengthMm / 700.0, 0.05, 1.0));
    double cold = heatPct < 50 ? 1 : std::max(0.0, 1 - (heatPct - 50) / 30);   // superconductors stop past half heat
    r.eff = std::min(0.85, base * (1 + 0.6 * r.superFrac * cold));
    r.joules = r.eff * e.shotKJ * 1000;
    r.velocity = std::sqrt(2 * r.joules / std::max(1e-4, e.slugGrams / 1000));
    r.shots = std::max(0, std::min(e.shots, (int)std::floor(e.batteryKJ / std::max(0.01, e.shotKJ) + 1e-9)));
    return r;
}

Energy energy(const Design& d) {
    Energy o;
    const EnergyDef& e = d.energy;
    double cap = 0, area = 0;
    for (auto& b : d.bodies) {
        if (!e.battery.empty() && b.id == e.battery && e.power == "battery") continue;   // (it leaves with its heat)
        if (b.magazine) continue;
        cap += partMassKg(b) * matHeat(b.material).cp;
        area += shed(b);
    }
    o.capacity = std::max(5.0, cap * LIMIT_K / 100);   // J per %
    double waste;
    if (e.kind == "rail") {
        Rail r = rail(d);
        o.eff = r.eff;
        waste = e.shotKJ * 1000 * (1 - r.eff) * RAIL_HEAT;
    } else {
        o.eff = kindEff(e.kind);
        waste = e.damage * (e.kind == "scatter" ? e.pellets : 1) * SHOT_HEAT * (1 / o.eff - 1);
    }
    o.perShot = waste / o.capacity;
    o.cool = SHED_E * area / std::max(1.0, cap * LIMIT_K) ;   // share of heat a second (Newton: in proportion to it)
    double emitter = 1;
    int ci = d.bodyIndex(d.breech.chamber);
    if (ci >= 0) emitter = matHeat(d.bodies[ci].material).melt;
    if (e.kind == "rail") for (auto& b : d.bodies) if (b.magnet) emitter = std::min(emitter, matHeat(b.material).melt);
    double base = e.kind == "plasma" ? 130 : 160;
    o.meltAt = 100 + (base - 100) * emitter;
    // from cold, flat out: how many shots (a beam: tenths of a second) before the cut-out
    double h = 0, dt = e.kind == "beam" ? 0.1 : 1 / std::max(0.2, e.rate);
    int n = 0;
    while (n < 2000 && o.perShot > 0) { h += o.perShot * (e.kind == "beam" ? dt : 1); n++; if (h >= 100) break; h -= h * o.cool * dt; }
    o.shotsToCutout = h >= 100 ? n : 0;
    o.coolSeconds = o.cool > 0 ? std::log(100.0 / 40.0) / o.cool : 1e9;
    return o;
}

Shot shoot(State& s, const Energy& e, const EnergyDef& def, double frac) {
    if (s.melted || s.venting) return Shot::Blocked;
    if (s.heat >= 100 && def.cutout) { s.venting = true; return Shot::Blocked; }
    double over = s.heat - 100;
    s.rng ^= s.rng << 13; s.rng ^= s.rng >> 17; s.rng ^= s.rng << 5;
    double roll = (s.rng & 0xFFFFFF) / double(0x1000000);
    bool fizz = over > 0 && roll < std::min(0.9, over / 40) * (frac < 1 ? frac * 4 : 1);
    s.heat += e.perShot * frac * (fizz ? 1 / std::max(0.05, 1 - e.eff) : 1);   // (a fizzle: the shot's own energy stays in the gun too)
    if (s.heat >= e.meltAt) s.melted = true;
    return fizz ? Shot::Fizzles : Shot::Fires;
}
void cool(State& s, const Energy& e, double dt) {
    s.heat = std::max(0.0, s.heat - s.heat * e.cool * dt - (s.heat > 0 ? 0.05 * dt : 0));
    if (s.venting && s.heat <= 40) s.venting = false;
}

Barrel barrel(const Design& d) {
    Barrel o;
    int ci = d.bodyIndex(d.breech.chamber);
    if (ci < 0) return o;
    // the barrel: the chamber part and any Barrel-tool barrels, and everything welded to them (0.9.26, the owner's:
    // "welded parts to the barrel should heat up and add heat sink capacity")
    std::vector<char> in(d.bodies.size(), 0);
    auto take = [&](int i) { for (int k : weldedWith(d, i)) if (k >= 0 && k < (int)in.size()) in[k] = 1; };
    take(ci);
    for (int i = 0; i < (int)d.bodies.size(); i++) if (d.bodies[i].barrel.on) take(i);
    double cap = 0, area = 0;
    for (int i = 0; i < (int)d.bodies.size(); i++) {
        if (!in[i]) continue;
        const BodyDef& b = d.bodies[i];
        double m = partMassKg(b);
        o.massKg += m; cap += m * matHeat(b.material).cp; area += shed(b);
    }
    // (heat also leaks into the rest of the gun: a little steel's worth on top. It used to be a floor of a quarter
    // kilo, which hid anything welded on until the piece passed it)
    cap += 0.12 * 460.0;
    o.perShot = 0.8 * d.breech.cart.energy() / cap;   // (a share of the powder's heat, about the bullet's energy)
    o.cool = SHED_G * area / cap;
    o.cool = std::clamp(o.cool, 0.002, 0.2);
    return o;
}
}  // namespace heat
