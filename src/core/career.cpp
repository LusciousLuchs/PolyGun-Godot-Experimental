// Gunsmith3D - Career mode, stage 1 (see career.hpp).
#include "career.hpp"
#include "heat.hpp"
#include "places.hpp"
#include <cctype>
#include "solver.hpp"
#include "json.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

using json = nlohmann::json;

namespace career {

namespace {
double clamp01(double v) { return std::max(0.0, std::min(1.0, v)); }
unsigned nextRand(unsigned& s) { s = s * 1664525u + 1013904223u; return s >> 8; }
double rnd(Career& c) { return (nextRand(c.rng) & 0xFFFFFF) / double(0x1000000); }   // 0 .. 1
int rndInt(Career& c, int lo, int hi) { return lo + (int)(rnd(c) * (hi - lo + 1) * 0.99999); }
template <class T> const T& pick(Career& c, const std::vector<T>& v) { return v[std::min(v.size() - 1, (size_t)(rnd(c) * v.size()))]; }
std::string money(double v) { char b[32]; std::snprintf(b, sizeof b, "$%.0f", v); return b; }
// what a gun of a round this strong sells for, before its quality (pistols a few hundred, rifles about a thousand)
std::string TextLine(const char* fmt, double v) { char b[64]; std::snprintf(b, sizeof b, fmt, v); return b; }
double baseValue(double energy, bool twoHands, int capacity) {
    return 250 + 120 * std::log2(1 + std::max(0.0, energy) / 100) + (twoHands ? 250 : 0) + 4 * std::min(capacity, 30);
}
}  // namespace

double GunSheet::quality() const {
    double rel = rated ? clamp01(1 - jamRate / 8) : 0.5;                    // 8% jams and up: worthless as a working gun
    double acc = moa > 0 ? clamp01((8 - moa) / 7) : 0.7;                   // (a shotgun's pattern: fair)
    double kick = twoHands ? clamp01(1 - (recoil - 2.5) / 6) : clamp01(1 - (recoil - 3) / 8);
    // (weights as drawn: each part's material, steel unless chosen, so older long guns come out heavy)
    double heft = twoHands ? clamp01(1 - (massKg - 7) / 5) : clamp01(1 - (massKg - 1.1) / 1.2);
    return 0.55 * rel + 0.2 * acc + 0.15 * kick + 0.1 * heft;
}
double GunSheet::value() const { return baseValue(energyGun ? energy * 25 : energy, twoHands, capacity) * (0.35 + 0.9 * quality()); }   // (an energy weapon: its watts as if joules x 25)
double energyWatts(const Design& d) {
    const EnergyDef& e = d.energy;
    if (e.kind == "rail") return std::round(heat::rail(d).joules / 20 * e.rate / 3.75 * 10) / 10;
    double dps = e.kind == "beam" ? e.damage : e.damage * e.rate * (e.kind == "scatter" ? std::max(1, e.pellets) : 1);
    return std::round(dps / 3.75 * 10) / 10;
}

GunSheet sheetOf(const Design& d) {
    GunSheet s;
    s.name = d.name;
    const auto& br = d.breech;
    const Cartridge& cart = br.cart;
    s.caliber = cart.name;
    s.energy = cart.energy();
    s.velocity = cart.velocity;
    double grams = 0, carves = 0, turned = 0, rifled = 0, cost = 0, shaping = 0;
    for (auto& b : d.bodies) {
        if (b.magazine && !b.magFixed) { s.capacity = std::max(s.capacity, b.magCap); continue; }   // (magazines come with it, cheaply)
        if (b.magazine) s.capacity = std::max(s.capacity, b.magCap);
        const MaterialInfo& mt = materialOf(b.material);
        double g = b.mass > 0 ? b.mass : std::fabs(sim::polyArea(b.pts)) * b.thick * mt.density * 1e-3;   // (its material, unless its weight is set)
        grams += g;
        cost += g / 1000 * mt.costPerKg;
        shaping += 0.2 * mt.hoursK;
        s.parts++;
        carves += b.carves.size();
        if (b.round) turned++;
        if (b.barrel.on && b.barrel.rifled) rifled++;
    }
    int springs = 0;
    for (auto& j : d.joints) if (j.type == "spring") springs++;
    s.massKg = grams / 1000;
    s.recoil = cart.impulse() / std::max(0.2, s.massKg);
    std::string held = heldWith(d);
    s.posed = !held.empty();
    s.twoHands = held == "two hands";
    if (br.on && br.hasMuzzle) s.barrelMm = std::hypot(br.muzzle.x - br.face.x, br.muzzle.y - br.face.y);
    // groups: a longer barrel holds tighter (a sight radius, a steadier bullet); a bullet spun too slowly opens them up
    if (cart.shot()) s.moa = 0;
    else {
        s.moa = 1.0 + 300 / std::max(50.0, s.barrelMm);
        for (auto& b : d.bodies)
            if (b.barrel.on) {
                double sg = spinStability(cart, b.barrel.twist, b.barrel.rifled);
                if (sg < 1.0) s.moa *= 5; else if (sg < 1.4) s.moa *= 1.6;
                break;
            }
    }
    if (d.energy.on) {   // an energy weapon: rated in watts, never jams (nothing to jam), its spread as its accuracy
        const EnergyDef& e = d.energy;
        s.energyGun = true; s.ekind = e.kind;
        s.energy = energyWatts(d);
        s.caliber = std::string(energyKindName(e.kind)) + TextLine(" %.0f W", s.energy);
        s.velocity = e.kind == "beam" ? 0 : e.kind == "rail" ? heat::rail(d).velocity : e.speed;
        s.capacity = e.kind == "rail" ? heat::rail(d).shots : e.shots;
        s.recoil = e.kind == "rail" ? e.slugGrams / 1000 * s.velocity / std::max(0.3, 2.0) : 0.5;
        s.moa = 1 + e.spread * 60 / 2;
        s.rated = true; s.jamRate = 0; s.fired = 100; s.manual = false;
        {   // heat (0.9.24): one that overheats before its battery is spent lets its owner down that often
            heat::Energy he = heat::energy(d);
            int full = e.kind == "beam" ? (int)(e.shots / std::max(0.2, e.rate) * 10) : s.capacity;   // (a beam: tenths of a second of charge)
            if (he.shotsToCutout > 0 && he.shotsToCutout < full) s.jamRate = std::min(15.0, 10.0 * (full - he.shotsToCutout) / std::max(1, full));
        }
        cost += 40 + 25 * (e.power == "internal");   // (cells and a coil; a power source inside costs more)
    }
    // to make one: every part shaped and fitted, cuts and turned parts take longer, springs wound, a barrel rifled
    s.buildHours = 0.5 + shaping + 0.3 * carves + 0.3 * turned + 0.15 * springs + 0.5 * rifled;   // (shaping: 0.2 h a steel part)
    s.materialCost = 3 * cost + 2 * s.parts + 10;   // (stock bought in, with waste)
    s.steps = stepsOf(d);
    {   // the steps are most of the work; the rest (fitting it together) is the bench's
        double sum = 0;
        for (auto& n : s.steps) sum += n.hours;
        if (sum > 0.85 * s.buildHours) for (auto& n : s.steps) n.hours *= 0.85 * s.buildHours / sum;
    }
    return s;
}

// ---------------------------------------------------------------- manufacturing
const char* stepName(const std::string& k) {
    return k == "mill" ? "Milling" : k == "turn" ? "Turning" : k == "print" ? "Plastic parts" : k == "weld" ? "Welding"
         : k == "fold" ? "Folding" : k == "heat" ? "Heat treating" : "Work";
}
const char* stepStation(const std::string& k) {
    return k == "mill" || k == "print" ? "station_mill" : k == "turn" ? "station_lathe" : k == "weld" ? "station_weld"
         : k == "fold" ? "station_press" : k == "heat" ? "station_furnace" : "station_bench";
}
static std::vector<V2> shapeOf(const BodyDef& b) {   // a part's outline about its middle, at most ~48 corners
    std::vector<V2> o = outlineOf(b), out;
    if (o.empty()) return out;
    V2 c = centroidOf(b);
    size_t step = std::max<size_t>(1, o.size() / 48);
    for (size_t i = 0; i < o.size(); i += step) out.push_back({std::round((o[i].x - c.x) * 10) / 10, std::round((o[i].y - c.y) * 10) / 10});
    return out;
}
std::vector<StepNeed> stepsOf(const Design& d) {
    std::map<std::string, StepNeed> by;
    std::map<std::string, double> biggest;
    auto add = [&](const std::string& k, const BodyDef& b, double hours, double area) {
        StepNeed& n = by[k];
        n.kind = k; n.parts++; n.hours += hours;
        if (area > biggest[k]) { biggest[k] = area; n.part = b.name.empty() ? b.id : b.name; n.shape = shapeOf(b); }
    };
    std::map<std::string, std::vector<const BodyDef*>> welds;
    bool bolt = false;
    for (auto& b : d.bodies) {
        if (b.magazine && !b.magFixed) continue;   // (magazines come with it)
        const MaterialInfo& mt = materialOf(b.material);
        std::string m = b.material;
        bool plastic = m == "polymer" || m == "rubber" || m == "clear";
        bool metal = !plastic && m != "wood" && m != "glass";
        double area = std::fabs(sim::polyArea(b.pts));
        double h = 0.2 * mt.hoursK + 0.3 * b.carves.size();
        std::string k = plastic ? "print" : (b.round || b.barrel.on) ? "turn" : (metal && b.thick <= 2.5) ? "fold" : "mill";
        if (k == "turn") h += 0.3 + (b.barrel.on && b.barrel.rifled ? 0.5 : 0);
        add(k, b, h, area);
        if (!b.weld.empty()) welds[b.weld].push_back(&b);
        if (b.bolt || b.rollOn || b.id == d.breech.breech) bolt = true;
    }
    for (auto& [tag, parts] : welds) {
        if (parts.size() < 2) continue;
        const BodyDef* big = parts[0];
        for (auto* q : parts) if (std::fabs(sim::polyArea(q->pts)) > std::fabs(sim::polyArea(big->pts))) big = q;
        add("weld", *big, 0.15 * (parts.size() - 1), std::fabs(sim::polyArea(big->pts)));
        by["weld"].parts += 0;   // (one per welded piece)
    }
    int springs = 0;
    for (auto& j : d.joints) if (j.type == "spring") springs++;
    if (springs > 0 || bolt) {
        StepNeed& n = by["heat"];
        n.kind = "heat"; n.parts = springs + (bolt ? 1 : 0); n.hours = 0.15 * springs + 0.2;
        n.part = bolt ? "the bolt and springs" : "the springs";
    }
    std::vector<StepNeed> out;
    for (const char* k : {"mill", "turn", "print", "weld", "fold", "heat"}) if (by.count(k)) out.push_back(by[k]);
    return out;
}
const std::vector<MachineKind>& machineKinds() {
    static const std::vector<MachineKind> v = {
        {"cnc", "CNC mill", "Mills every metal and wooden part by itself, overnight, at a steady quality.", "mill", 18000, 45, 6},
        {"autolathe", "Automatic lathe", "Turns every round part and barrel by itself, overnight.", "turn", 14000, 35, 6},
        {"printer", "3D printer", "Prints the plastic parts overnight. Cheap to run.", "print", 3500, 8, 4},
        {"robotweld", "Welding robot", "Welds every welded piece by itself, overnight.", "weld", 22000, 50, 6},
    };
    return v;
}
const MachineKind* machineKind(const std::string& id) {
    for (auto& m : machineKinds()) if (id == m.id) return &m;
    return nullptr;
}
int machinesWorking(const Career& c, const std::string& id) {
    auto o = c.machines.find(id);
    auto p = c.stations.find(id);
    return std::min(o == c.machines.end() ? 0 : o->second, p == c.stations.end() ? 0 : p->second);
}
bool buyMachine(Career& c, const std::string& id, std::string* why) {
    const MachineKind* m = machineKind(id);
    if (!m) { if (why) *why = "no such machine"; return false; }
    if (c.money < m->price) { if (why) *why = "you need " + money(m->price); return false; }
    c.money -= m->price; c.taxable -= m->price;
    c.machines[id]++;
    return true;
}
static const StepNeed* findStep(const GunSheet& s, const std::string& k) {
    for (auto& n : s.steps) if (n.kind == k) return &n;
    return nullptr;
}
// the current copy: is this step already done (by hand, or by a machine ahead of it)?
static bool coveredNow(const Build& bd, const std::string& k) {
    if (std::find(bd.doneSteps.begin(), bd.doneSteps.end(), k) != bd.doneSteps.end()) return true;
    auto a = bd.ahead.find(k);
    return a != bd.ahead.end() && a->second > 0;
}
bool stepPending(const Career& c, int bi, const std::string& k) {
    if (bi < 0 || bi >= (int)c.builds.size() || c.builds[bi].qty <= 0) return false;
    auto it = c.sheets.find(c.builds[bi].gun);
    if (it == c.sheets.end() || !findStep(it->second, k)) return false;
    return !coveredNow(c.builds[bi], k);
}
int buildNeeding(const Career& c, const std::string& k) {
    for (int i = 0; i < (int)c.builds.size(); i++) if (stepPending(c, i, k)) return i;
    return -1;
}
// the copy on the bench is finished: into stock (flawed by the chance its hand work left), the next one starts with
// what the machines have already done for it
static bool finishCopy(Career& c, Build& bd, const GunSheet& s) {
    bool flawed = bd.risk > 0 && rnd(c) < std::min(0.9, bd.risk);   // (no roll without hand work: older careers run as before)
    bd.qty--; c.stock[bd.gun]++;
    if (flawed) c.flawed[bd.gun]++;
    for (auto& [k, n] : bd.ahead)
        if (n > 0 && std::find(bd.doneSteps.begin(), bd.doneSteps.end(), k) == bd.doneSteps.end()) n--;
    bd.doneSteps.clear(); bd.risk = 0;
    bd.hoursDone = 0;
    for (auto& n : s.steps) if (coveredNow(bd, n.kind)) bd.hoursDone += n.hours;   // (the machines' share, already done)
    return flawed;
}
static bool allCovered(const Build& bd, const GunSheet& s) {
    if (s.steps.empty()) return false;
    for (auto& n : s.steps) if (!coveredNow(bd, n.kind)) return false;
    return true;
}
StepResult doStep(Career& c, int bi, const std::string& k, double score) {
    StepResult r;
    if (!stepPending(c, bi, k)) { r.msg = "Nothing needs that right now."; return r; }
    Build& bd = c.builds[bi];
    const GunSheet& s = c.sheets.at(bd.gun);
    const StepNeed& n = *findStep(s, k);
    char b[256];
    score = std::clamp(score, 0.0, 1.0);
    if (score < 0.15) {   // botched: the stock for it is wasted, and it's still to do
        r.scrapped = true;
        r.lost = std::max(5.0, s.materialCost * n.hours / std::max(0.5, s.buildHours));
        c.money -= r.lost; c.taxable -= r.lost;
        std::snprintf(b, sizeof b, "Scrapped: the %s for the %s is ruined (%s of material). Try again.", stepName(k), bd.gun.c_str(), money(r.lost).c_str());
        r.msg = b;
        return r;
    }
    r.done = true;
    bd.doneSteps.push_back(k);
    double per = std::max(0.5, s.buildHours);
    bd.hoursDone = std::min(per, bd.hoursDone + n.hours);
    bd.risk += score < 0.4 ? 0.35 : score < 0.7 ? 0.12 : 0.0;
    const char* how = score >= 0.85 ? "Perfect work" : score >= 0.7 ? "Good work" : score >= 0.4 ? "Rough work" : "Poor work";
    std::snprintf(b, sizeof b, "%s: %s done on the %s.", how, stepName(k), bd.gun.c_str());
    r.msg = b;
    if (allCovered(bd, s)) {   // every step done: assembled and off the bench now
        std::string gun = bd.gun;
        r.copyFinished = true;
        r.flawed = finishCopy(c, bd, s);
        std::snprintf(b, sizeof b, "%s Finished a %s.", r.msg.c_str(), gun.c_str());
        r.msg = b;
        c.builds.erase(std::remove_if(c.builds.begin(), c.builds.end(), [](const Build& x) { return x.qty <= 0; }), c.builds.end());
    }
    return r;
}

std::vector<std::string> shortfalls(const Contract& c, const GunSheet& s) {
    std::vector<std::string> out;
    char b[160];
    if (c.minEnergy > 0 && s.energy < c.minEnergy) { std::snprintf(b, sizeof b, "its round is too weak (%.0f J, they want %.0f J or more)", s.energy, c.minEnergy); out.push_back(b); }
    if (c.maxEnergy > 0 && s.energy > c.maxEnergy) { std::snprintf(b, sizeof b, "its round is too strong (%.0f J, they want %.0f J at most)", s.energy, c.maxEnergy); out.push_back(b); }
    if (c.hands && !s.posed) out.push_back("how it's held isn't set (Test bench > Pose: place the firing hand)");
    else if (c.hands == 1 && s.twoHands) out.push_back("it's held in two hands; they want a one-handed gun");
    if (c.hands == 2 && s.posed && !s.twoHands) out.push_back("it's one-handed; they want a long gun");
    if (c.maxKg > 0 && s.massKg > c.maxKg) { std::snprintf(b, sizeof b, "too heavy (%.2f kg, at most %.2f)", s.massKg, c.maxKg); out.push_back(b); }
    if (c.minCapacity > 0 && s.capacity < c.minCapacity) { std::snprintf(b, sizeof b, "holds too few (%d, they want %d)", s.capacity, c.minCapacity); out.push_back(b); }
    if (c.maxMoa > 0 && (s.moa <= 0 || s.moa > c.maxMoa)) { std::snprintf(b, sizeof b, "not accurate enough (%.1f MOA, they want %.1f)", s.moa, c.maxMoa); out.push_back(b); }
    if (c.maxJam > 0 && (!s.rated || s.jamRate > c.maxJam)) { std::snprintf(b, sizeof b, "not reliable enough (%.1f%% jams, at most %.1f%%)", s.jamRate, c.maxJam); out.push_back(b); }
    return out;
}

bool startBuild(Career& c, const std::string& gun, int qty, std::string* why) {
    auto it = c.sheets.find(gun);
    if (it == c.sheets.end()) { if (why) *why = "rate it first"; return false; }
    if (qty < 1) { if (why) *why = "nothing to make"; return false; }
    double cost = it->second.materialCost * qty;
    if (cost > c.money) { if (why) *why = "not enough money for the material (" + money(cost) + ")"; return false; }
    c.money -= cost; c.taxable -= cost;
    if (!c.builds.empty() && c.builds.back().gun == gun) c.builds.back().qty += qty;
    else c.builds.push_back({gun, qty, 0});
    return true;
}

namespace {
const std::vector<std::string> MEN = {"Dale", "Hank", "Wendell", "Earl", "Luis", "Rusty", "Gus", "Floyd", "Otis", "Delbert", "Kenji", "Darnell", "Tomas", "Ravi", "Arturo", "Bo"};
const std::vector<std::string> WOMEN = {"Marisol", "Priya", "Tamsin", "Bea", "Corinne", "Aiyana", "Nadia", "Yvette", "Mei", "Ingrid", "Lucia", "Shonda"};
const std::vector<std::string> EITHER = {"Jo", "Kim", "Sam", "Alex"};
const std::vector<std::string> FIRST = [] { std::vector<std::string> v = MEN; v.insert(v.end(), WOMEN.begin(), WOMEN.end()); v.insert(v.end(), EITHER.begin(), EITHER.end()); return v; }();
const std::vector<std::string> PLACE = {"Amarillo, TX", "Boise, ID", "Dothan, AL", "Bangor, ME", "Casper, WY", "Flagstaff, AZ", "Duluth, MN",
                                        "Tulsa, OK", "Macon, GA", "Billings, MT", "Erie, PA", "Spokane, WA", "Paducah, KY", "Ely, NV"};
}  // namespace
std::string bodyForName(const std::string& name) {
    std::string first = name.substr(0, name.find(' '));
    for (auto& n : MEN) if (n == first) return "male";
    for (auto& n : WOMEN) if (n == first) return "female";
    return "";
}
namespace {
std::string buyer(Career& c) { return pick(c, FIRST) + " " + std::string(1, (char)('A' + rndInt(c, 0, 25))) + ". (" + pick(c, PLACE) + ")"; }

std::string reviewText(Career& c, const GunSheet& s, int stars, double price) {
    std::vector<std::string> bits;
    // what it did in their hands: the bench's jam rate, as a few hundred rounds would show it
    int rounds = 150 + rndInt(c, 0, 350), jams = 0;
    for (int i = 0; i < rounds; i++) if (rnd(c) * 100 < s.jamRate) jams++;
    char b[200];
    if (s.manual) std::snprintf(b, sizeof b, "Worked the action through %d rounds%s.", rounds, jams == 0 ? " and it never missed a beat" : jams < 3 ? ", a couple of hiccups" : " and it kept choking");
    else if (jams == 0) {
        static const char* clean[] = {"Ran %d rounds without a single stoppage.", "%d rounds of cheap range ammo, zero malfunctions.", "Put %d through it this weekend. Not one hiccup.",
                                      "Fed everything I tried, %d rounds and counting.", "%d rounds in and it hasn't missed once."};
        std::snprintf(b, sizeof b, clean[rndInt(c, 0, 4)], rounds);
    }
    else if (jams < 3) std::snprintf(b, sizeof b, "%d stoppage%s in %d rounds. Not bad.", jams, jams == 1 ? "" : "s", rounds);
    else if (jams < 10) std::snprintf(b, sizeof b, "Jammed %d times in %d rounds. Needs work.", jams, rounds);
    else std::snprintf(b, sizeof b, "Couldn't get through a magazine without a jam (%d in %d rounds).", jams, rounds);
    bits.push_back(b);
    if (rnd(c) < 0.4) bits.push_back(pick(c, std::vector<std::string>{"Fit and finish are clean.", "Trigger breaks nice and crisp.", "Took it to the range with my dad, he wants one now.",
                                                                       "Shipped fast, well packed.", "Sights were right on out of the box.", "Feels good in the hand.", "Took a while to break in."}));
    if (s.moa > 0 && s.moa < 2) bits.push_back(pick(c, std::vector<std::string>{"Groups like a laser.", "Tight little groups at 100.", "More accurate than I am."}));
    else if (s.moa > 5) bits.push_back(pick(c, std::vector<std::string>{"Accuracy is minute-of-barn.", "Couldn't keep it on paper past 15 yards.", "Spreads them all over."}));
    double kickLimit = s.twoHands ? 5 : 6;
    if (s.recoil > kickLimit) bits.push_back(pick(c, std::vector<std::string>{"Kicks like a mule.", "My wrist is still sore.", "Recoil is brutal."}));
    else if (s.recoil < kickLimit * 0.5) bits.push_back(pick(c, std::vector<std::string>{"Soft shooter.", "Barely moves when it fires.", "Gentle on the hands."}));
    if (!s.twoHands && s.massKg > 1.4) bits.push_back("Heavy to carry all day.");
    if (s.twoHands && s.massKg > 10) bits.push_back("A boat anchor.");
    double vfm = s.value() / std::max(1.0, price);
    if (vfm > 1.25) bits.push_back("A steal at this price.");
    else if (vfm < 0.8) bits.push_back("Overpriced for what it is.");
    std::string open = stars >= 5 ? pick(c, std::vector<std::string>{"Love it.", "Outstanding work.", "Buying another."})
                     : stars == 4 ? pick(c, std::vector<std::string>{"Solid gun.", "Happy with it.", "Good piece."})
                     : stars == 3 ? pick(c, std::vector<std::string>{"It's okay.", "Mixed feelings.", "Does the job, mostly."})
                     : stars == 2 ? pick(c, std::vector<std::string>{"Disappointed.", "Not great.", "Expected better."})
                     : pick(c, std::vector<std::string>{"Avoid.", "Sent it back.", "What a mess."});
    std::string t = open;
    for (auto& x : bits) t += " " + x;
    return t;
}

// a customer's brief, by what kind of order it is; bigger orders once you're better known
Contract offer(Career& c) {
    Contract k;
    k.id = c.nextId++;
    struct Tpl { const char* title; const char* brief; double minE, maxE, maxJam, maxKg; int minCap, hands; double maxMoa; int qMin, qMax; double rep; bool demo = false; double premium = 1; };
    // premium: what the client pays per gun over the shelf price. Agencies, armies and security firms pay big: they want
    // guns that run, on time, with paperwork, spares and support.
    static const std::vector<Tpl> T = {
        {"A pocket pistol", "Something small and light I can carry every day. It has to work every time.", 150, 700, 3, 1.0, 6, 1, 0, 1, 1, 0},
        {"A deer rifle", "A rifle for whitetail out to 200 yards. Accuracy matters more than anything.", 1800, 0, 6, 0, 0, 2, 2.5, 1, 1, 0},
        {"A ranch carbine", "Something handy for coyotes and the truck. Light, holds a few.", 500, 2500, 5, 6.5, 5, 2, 0, 1, 1, 0},
        {"A competition pistol", "For steel matches: accurate, soft-shooting, and it must not jam.", 300, 800, 1.5, 0, 10, 1, 4, 1, 1, 0},
        {"Something cursed", "I run a YouTube channel. Build me the weirdest thing you can that still goes bang now and then.", 0, 0, 30, 0, 0, 0, 0, 1, 1, 0},
        {"A big-bore revolver substitute", "I want a handgun that hits like a truck. Weight and kick don't scare me.", 1000, 0, 8, 0, 0, 1, 0, 1, 1, 0},
        {"Guns for a security firm", "Sidearms for our guards: reliable above all, enough rounds.", 300, 800, 2, 1.3, 10, 1, 0, 3, 6, 15, false, 1.8},
        {"Rifles for a hunting lodge", "Loaner rifles for our guests. Accurate and dependable.", 1800, 0, 4, 9, 3, 2, 3, 3, 6, 25, false, 1.3},
        {"Armed guards for a bank chain", "Sidearms for an armored-car and branch security contract. Dependable and compact.", 300, 800, 1.5, 1.2, 12, 1, 0, 8, 16, 30, false, 2.0},
        // big orders: once you're known. They test it on the bench, then want to see it shot on the range.
        {"Sidearms for the county sheriff", "Duty pistols for our deputies. Dependable, enough rounds, not too heavy. We'll want to see it shot.", 300, 800, 1.5, 1.3, 12, 1, 0, 10, 20, 35, true, 2.4},
        {"Patrol rifles for the state police", "Rifles for our troopers' cars: accurate and reliable. A range demonstration first.", 1200, 3500, 2, 0, 20, 2, 3, 8, 15, 45, true, 2.6},
        {"Entry guns for a SWAT team", "Compact, hard-hitting and utterly reliable, for a city tactical unit. They'll test it themselves on the range.", 400, 2500, 1, 4.5, 15, 0, 3, 6, 12, 50, true, 3.0},
        {"Rifles for a private military contractor", "A contract overseas needs rifles that run in dust and heat. Bench test and a demonstration.", 1200, 3500, 1.5, 0, 20, 2, 3, 20, 40, 60, true, 3.2},
        {"Service pistols for the Army", "A sidearm for the troops. It has to run, every time. Bench test and a demonstration.", 300, 800, 1, 1.2, 15, 1, 0, 40, 80, 65, true, 3.4},
        {"Service rifles for the Marines", "A rifle for the infantry: accurate, tough, holds plenty. Bench test and a demonstration.", 1200, 3500, 1, 0, 20, 2, 2.5, 50, 120, 75, true, 3.6},
    };
    std::vector<const Tpl*> open;
    for (auto& t : T) if (c.reputation >= t.rep) open.push_back(&t);
    const Tpl& t = *open[std::min(open.size() - 1, (size_t)(rnd(c) * open.size()))];
    k.title = t.title; k.brief = t.brief;
    k.minEnergy = t.minE; k.maxEnergy = t.maxE; k.maxJam = t.maxJam; k.maxKg = t.maxKg; k.minCapacity = t.minCap; k.hands = t.hands; k.maxMoa = t.maxMoa;
    k.qty = rndInt(c, t.qMin, t.qMax);
    k.demo = t.demo;
    if (t.qMax > 1) {
        std::string tt = t.title;
        if (tt.find("sheriff") != std::string::npos) k.client = pick(c, std::vector<std::string>{"Travis County Sheriff's Office", "Maricopa Valley Sheriff", "Cascade County Sheriff", "Pine Hollow County Sheriff"});
        else if (tt.find("state police") != std::string::npos) k.client = pick(c, std::vector<std::string>{"State Highway Patrol", "State Police, Troop C", "Department of Public Safety"});
        else if (tt.find("SWAT") != std::string::npos) k.client = pick(c, std::vector<std::string>{"Metro PD Tactical Unit", "City SWAT, East Division", "Regional Special Response Team"});
        else if (tt.find("Army") != std::string::npos || tt.find("Marines") != std::string::npos) k.client = pick(c, std::vector<std::string>{"Army Contracting Command", "Marine Corps Systems Command", "Defense Logistics Office"});
        else if (tt.find("contractor") != std::string::npos) k.client = pick(c, std::vector<std::string>{"Sandline Global", "Blackridge Solutions", "Vantage Risk Group"});
        else if (tt.find("bank") != std::string::npos) k.client = pick(c, std::vector<std::string>{"Armored Transit Co.", "Keystone Bank Security", "Union Courier Services"});
        else k.client = pick(c, std::vector<std::string>{"Ironwood Security", "Coldwater Lodge", "Redline Protection", "Big Sky Outfitters"});
    } else k.client = buyer(c);
    double e = t.maxE > 0 ? (t.minE + t.maxE) / 2 : std::max(t.minE, 600.0);
    double each = k.qty >= 3 ? baseValue(e, t.hands == 2, t.minCap) * t.premium * (0.95 + 0.25 * rnd(c))   // (agencies and firms: their premium over the shelf price)
                             : baseValue(e, t.hands == 2, t.minCap) * (1.25 + 0.4 * rnd(c)) + 150;   // bespoke work pays better than the shelf
    k.pay = std::round(each * k.qty / 10) * 10;
    k.dueDay = c.day + rndInt(c, 6, 12) + (k.qty >= 10 ? k.qty / 2 + 10 : 2 * k.qty);
    return k;
}
}  // namespace

// ---------------------------------------------------------------- stage 2: your shop and your people
int shopStations(int tier) { static const int n[] = {3, 6, 10, 16}; return n[std::max(0, std::min(3, tier))]; }
double shopUpgradeCost(int tier) { static const double m[] = {12000, 35000, 90000, 0}; return m[std::max(0, std::min(3, tier))]; }
const char* shopName(int tier) { static const char* n[] = {"A garage", "A small shop", "A workshop", "A factory floor"}; return n[std::max(0, std::min(3, tier))]; }
const std::vector<PropertyKind>& propertyKinds() {
    static const std::vector<PropertyKind> k = {
        {"garage", "Home garage", "Your own garage at home: a bench or two and a table by the door to sell from. No room for staff.", 0, 0, 3, 0},
        {"shack", "Workshop shack", "A shed of your own on a cheap lot: room for a few machines, a couple of hands and a small counter.", 18000, 30, 5, 3},
        {"retail", "Strip-mall unit", "A shopfront in a strip mall: a proper store at the front, a workshop out back.", 65000, 120, 9, 7},
        {"warehouse", "Warehouse", "A warehouse with an office store by the entrance and a big floor for a production line.", 240000, 350, 20, 18}};
    return k;
}
const PropertyKind& propertyKind(const std::string& id) {
    for (auto& k : propertyKinds()) if (id == k.id) return k;
    return propertyKinds()[0];
}
Property* propertyById(Career& c, int id) { for (auto& p : c.props) if (p.id == id) return &p; return nullptr; }
const Property* propertyById(const Career& c, int id) { for (auto& p : c.props) if (p.id == id) return &p; return nullptr; }
void ensureProperties(Career& c) {
    if (!c.props.empty()) { leaveGarage(c); if (!propertyById(c, c.here)) c.here = c.props.front().id; return; }
    Property p;   // (the one shop an older career had: its size as it was)
    static const char* byTier[] = {"garage", "shack", "retail", "warehouse"};
    p.id = 1; p.kind = byTier[std::max(0, std::min(3, c.shopTier))]; p.role = "both";
    p.stations = c.stations;
    c.props.push_back(p);
    c.here = 1;
}
void sumStations(Career& c) {
    std::map<std::string, int> sum;
    for (auto& p : c.props) {
        for (auto& [k, n] : p.stations) {
            if (k == "counter") { if (p.sells()) sum[k] += n; continue; }
            if (p.makes()) sum[k] += n;
        }
    }
    c.stations = sum;
}
int stationRoom(const Career& c) {
    int room = 0;
    for (auto& p : c.props) {
        if (!p.makes()) continue;
        int placed = 0;
        for (auto& [k, n] : p.stations) if (k != "counter") placed += n;
        room += std::min(placed, propertyKind(p.kind).stations);
    }
    return room;
}
int staffRoom(const Career& c) {
    int room = 0;
    for (auto& p : c.props) if (p.makes()) room += propertyKind(p.kind).staff;
    return room;
}
double dailyUpkeep(const Career& c) {
    double u = 0;
    for (auto& p : c.props) u += propertyKind(p.kind).upkeep;
    return u;
}
bool buyProperty(Career& c, const std::string& kind, const std::string& role, std::string* why) {
    const PropertyKind& k = propertyKind(kind);
    if (kind != k.id) { if (why) *why = "no such place"; return false; }
    if (c.money < k.price) { if (why) *why = "you need " + money(k.price); return false; }
    Property p;
    p.id = 1;
    for (auto& q : c.props) p.id = std::max(p.id, q.id + 1);
    p.kind = kind; p.role = role == "store" || role == "workshop" ? role : "both";
    c.money -= k.price;
    c.props.push_back(p);
    char b[200];
    std::snprintf(b, sizeof b, "You bought a %s for %s.", k.name, money(k.price).c_str());
    c.news.push_back(b);
    if (leaveGarage(c)) c.news.push_back("You've moved the business out of your home garage.");
    return true;
}
static bool provesOut(const std::string& kind) { return kind == "retail" || kind == "warehouse"; }
// The home garage is only where you start (the owner's rule): once you have a proper store or warehouse, it goes
bool leaveGarage(Career& c) {
    bool proper = false;
    for (auto& q : c.props) proper |= provesOut(q.kind);
    if (!proper) return false;
    size_t before = c.props.size();
    c.props.erase(std::remove_if(c.props.begin(), c.props.end(), [](const Property& q) { return q.kind == "garage"; }), c.props.end());
    if (c.props.size() == before) return false;
    if (!propertyById(c, c.here)) {   // (you were in it: to the newest proper place)
        for (auto it = c.props.rbegin(); it != c.props.rend(); ++it) if (provesOut(it->kind)) { c.here = it->id; break; }
    }
    sumStations(c);
    while ((int)c.staff.size() > staffRoom(c)) c.staff.pop_back();
    return true;
}
bool sellProperty(Career& c, int id, std::string* why) {
    if (c.props.size() <= 1) { if (why) *why = "it's the only place you have"; return false; }
    for (size_t i = 0; i < c.props.size(); i++) {
        if (c.props[i].id != id) continue;
        const PropertyKind& k = propertyKind(c.props[i].kind);
        c.money += k.price * 0.6;
        c.props.erase(c.props.begin() + i);
        if (c.here == id) c.here = c.props.front().id;
        sumStations(c);
        while ((int)c.staff.size() > staffRoom(c)) c.staff.pop_back();   // (no room for them now)
        return true;
    }
    return false;
}
void setLocation(Career& c, Property& p, int city) {
    (void)c;
    if (city < 0 || city >= (int)places::cities().size()) return;
    p.city = city;
    p.address = places::address((unsigned)(p.id * 7919 + city * 104729 + c.rng % 9973), city, p.kind == "retail" || p.kind == "warehouse");
}
std::string propertyAddress(const Property& p) { return p.city >= 0 ? p.address : std::string(); }
bool buyAccessories(Career& c, int boxes, std::string* why) {
    double cost = boxes * ACC_COST;
    if (boxes <= 0) return false;
    if (cost > c.money) { if (why) *why = "you need " + money(cost); return false; }
    c.money -= cost; c.taxable -= cost; c.accessories += boxes;
    return true;
}
bool buyAmmo(Career& c, int boxes, std::string* why) {
    double cost = boxes * AMMO_COST;
    if (boxes <= 0) return false;
    if (cost > c.money) { if (why) *why = "you need " + money(cost); return false; }
    c.money -= cost; c.taxable -= cost; c.ammo += boxes;
    return true;
}
double taxRate(const Career& c) {
    std::string st;
    for (auto& p : c.props) if (p.city >= 0) { st = places::cities()[p.city].state; break; }
    return places::FEDERAL_TAX + places::stateTax(st).business;
}
double accessoryChance(const Property& p) { return std::min(0.6, 0.18 + 0.06 * std::clamp(p.rating, 0.0, 5.0)); }
const char* tierName(double r, bool neon) {
    if (!neon) return tierName(r);
    return r >= 80 ? "Corp armourer" : r >= 60 ? "City legend" : r >= 35 ? "Known name" : r >= 15 ? "Street tinker" : "Back-alley nobody";
}
const char* placeName(const Career& c, const std::string& kind) {
    if (c.neon()) return kind == "shack" ? "Market stall" : kind == "retail" ? "Arcade shopfront" : kind == "warehouse" ? "Dockside warehouse" : "Back-alley unit";
    return propertyKind(kind).name;
}
const char* tierName(double r) {
    return r >= 80 ? "Defense supplier" : r >= 60 ? "National brand" : r >= 35 ? "Regional maker" : r >= 15 ? "Local gunsmith" : "Garage gunsmith";
}
namespace {
// who works where today: each employee at a station that suits them (or a bench, slower), as far as your building allows
struct Crew { double hours = 0, flaw = 0, qc = 0; std::vector<int> idle; };
Crew crewToday(const Career& c) {
    Crew w;
    auto get = [&](const char* k) { auto it = c.stations.find(k); return it == c.stations.end() ? 0 : it->second; };
    int bench = get("bench"), lathe = get("lathe"), mill = get("mill"), qc = get("qc");
    int room = c.props.empty() ? shopStations(c.shopTier) : stationRoom(c);   // (stations past what your buildings hold don't count)
    auto cut = [&](int& n) { int k = std::min(n, room); room -= k; n = k; };
    cut(bench); cut(lathe); cut(mill); cut(qc);
    double flawHours = 0;
    // you: your own day, at a bench if there is one
    if (bench > 0) bench--;
    w.hours = c.hoursPerDay; flawHours += c.hoursPerDay * 0.03;
    int machines = lathe + mill;
    for (size_t i = 0; i < c.staff.size(); i++) {
        const Employee& e = c.staff[i];
        double eff = 0;
        if (e.specialty == "machinist") { if (machines > 0) { machines--; eff = 1.15; } else if (bench > 0) { bench--; eff = 0.8; } }
        else if (e.specialty == "finisher") {
            if (qc > 0) { qc--; eff = 0.6; w.qc = std::max(w.qc, 0.5 + 0.45 * e.skill); }   // (checking copies takes most of their day)
            else if (bench > 0) { bench--; eff = 0.7; }
        } else { if (bench > 0) { bench--; eff = 1.1; } else if (machines > 0) { machines--; eff = 0.8; } }
        if (eff <= 0) { w.idle.push_back((int)i); continue; }
        double h = 8 * (0.55 + 0.6 * e.skill) * eff;
        w.hours += h; flawHours += h * (1 - e.skill) * 0.2;
    }
    w.flaw = w.hours > 0 ? flawHours / w.hours : 0;
    return w;
}
}  // namespace
double workHours(const Career& c) { return crewToday(c).hours; }
void refreshCandidates(Career& c) {
    static const std::vector<std::string> LAST = {"Hensley", "Okafor", "Brandt", "Castillo", "Mbeki", "Larsen", "Duval", "Petrov", "Nakamura", "Quinlan", "Ruiz", "Abernathy"};
    static const std::vector<std::string> SPEC = {"machinist", "assembler", "finisher"};
    c.candidates.clear();
    int first = rndInt(c, 0, 2);
    for (int k = 0; k < 3; k++) {   // (one of each kind, so there's always a choice)
        Employee e;
        e.name = pick(c, FIRST) + " " + pick(c, LAST);
        e.specialty = SPEC[(first + k) % 3];
        e.skill = std::min(0.95, 0.2 + 0.5 * rnd(c) + c.reputation / 400);
        e.wage = std::round((90 + 260 * e.skill) / 5) * 5;
        c.candidates.push_back(e);
    }
    c.candidatesDay = c.day;
}
bool hire(Career& c, int i, std::string* why) {
    if (i < 0 || i >= (int)c.candidates.size()) return false;
    int stations = 0;
    for (auto& [k, n] : c.stations) if (k != "counter") stations += n;
    stations = std::min(stations, c.props.empty() ? shopStations(c.shopTier) : stationRoom(c));
    if (!c.props.empty() && (int)c.staff.size() >= staffRoom(c)) {
        if (why) *why = staffRoom(c) == 0 ? "a home garage has no room for employees: buy a shack or bigger (and set it to make guns)"
                                          : "no room for more staff in your workshops: buy a bigger place";
        return false;
    }
    if ((int)c.staff.size() + 1 >= stations + 0) {   // (you take a bench too)
        if (why) *why = "no free workstation: place another in your workshop (a bench, a lathe, a mill or a test bench)";
        return false;
    }
    c.staff.push_back(c.candidates[i]);
    c.candidates.erase(c.candidates.begin() + i);
    return true;
}
void letGo(Career& c, int i) { if (i >= 0 && i < (int)c.staff.size()) c.staff.erase(c.staff.begin() + i); }

namespace { Walkin walkin(Career& c); Walkin errand(Career& c); }
void addWalkins(Career& c, int n, int prop) { for (int i = 0; i < n; i++) { Walkin w = walkin(c); w.prop = prop; c.walkins.push_back(w); } }
Career newCareer(unsigned seed, const std::string& kind) {
    Career c;
    c.on = true;
    c.kind = kind;
    c.rng = seed ? seed : 12345;
    if (!c.neon()) for (int k = 0; k < 2; k++) c.contracts.push_back(offer(c));   // (a couple of customers waiting on day 1)
    c.stations = {{"bench", 1}, {"counter", 1}};   // (your workshop: a bench and a counter, until you build it up)
    { Property p; p.id = 1; p.kind = "garage"; p.role = "both"; p.stations = c.stations; c.props.push_back(p); c.here = 1; }
    refreshCandidates(c);
    for (int i = 0; i < 2; i++) c.walkins.push_back(walkin(c));
    {   // and two who don't need a gun you've made: money on day one
        bool clean = false, ammo = false;
        for (int tries = 0; tries < 40 && !(clean && ammo); tries++) {
            Walkin x = errand(c);
            bool& got = x.want == "cleaning" ? clean : ammo;
            if (x.want == "accessory" || got) continue;
            got = true; c.walkins.push_back(x);
        }
    }
    c.ammo = 12; c.accessories = 4;   // (a little stock to start with)
    c.news = {"Day 1. You've opened your shop. Design a gun, rate it on the bench, build some copies and list them in your online store.",
              "Until then: sell ammunition and accessories at the counter, and take in guns to clean.",
              "Customers' orders are under Contracts."};
    if (c.neon()) c.news = {"Night 1. Your energy-weapon shop is open. Design one in the energy weapon designer, build copies at your bench and list them online.",
                            "Until then: sell power cells and accessories at the counter, and take in blasters to recalibrate.",
                            "No paperwork here. Customers ask for what they want in watts."};
    return c;
}

namespace {
// someone at your counter: what they want, their form and their ID. One in a hundred can't buy: the check denies them,
// or their ID doesn't match the form, or it's run out
Walkin walkin(Career& c) {
    static const std::vector<std::string> LAST = {"Hensley", "Okafor", "Brandt", "Castillo", "Larsen", "Duval", "Petrov", "Quinlan", "Ruiz", "Abernathy", "Whitlock", "Sato"};
    struct Want { const char* text; int hands; double minE, maxE; };
    static const std::vector<Want> W = {
        {"My first handgun. Something easy to shoot.", 1, 150, 700}, {"Something for home defense.", 0, 400, 0}, {"A deer rifle for the season.", 2, 1800, 0},
        {"Just something fun to plink with.", 0, 0, 500}, {"A carry gun. Small, if you've got it.", 1, 150, 700}, {"Anything with some real punch.", 0, 1500, 0},
        {"A truck gun. Nothing fancy.", 2, 400, 2500}, {"Show me what you've got.", 0, 0, 0}};
    Walkin w;
    w.id = c.nextId++;
    std::string first = pick(c, FIRST), last = pick(c, LAST);
    w.name = first + " " + std::string(1, (char)('A' + rndInt(c, 0, 25))) + ". " + last;
    w.idName = w.name;
    const Want& want = pick(c, W);
    w.request = want.text; w.hands = want.hands; w.minEnergy = want.minE; w.maxEnergy = want.maxE;
    double e = want.maxE > 0 ? (want.minE + want.maxE) / 2 : std::max(want.minE, 500.0);
    w.budget = std::round(baseValue(e, want.hands == 2, 10) * (1.0 + 0.6 * rnd(c)) / 10) * 10;
    if (c.neon()) {   // the neon city: street names, what they want in watts and kinds, and no paperwork at all
        static const std::vector<std::string> NF = {"Kaito", "Vex", "Juno", "Rook", "Nyx", "Sable", "Dmitri", "Ines", "Zero", "Mags", "Taro", "Lux", "Cass", "Wren", "Ozzy", "Mei", "Static", "Hex", "Rhea", "Dex"};
        static const std::vector<std::string> NL = {"Okonkwo", "Vasquez", "Ryker", "Tanaka", "Black", "Morrow", "Silva", "Kade", "Ng", "Volkov", "Chrome", "Ito", "Reyes", "Quill"};
        w.name = w.idName = pick(c, NF) + " " + pick(c, NL);
        struct NW { const char* text; int hands; double minW, maxW; const char* kind; };
        static const std::vector<NW> N = {
            {"A bolt pistol for the night shift. Nothing too loud.", 1, 15, 45, "bolt"}, {"Something that'll stop a combat drone. Plasma.", 0, 45, 0, "plasma"},
            {"A cutting beam. I do salvage.", 0, 15, 0, "beam"}, {"A scatter gun for the apartment. Close range.", 0, 20, 0, "scatter"},
            {"My first blaster. Easy on the battery.", 1, 0, 35, ""}, {"The heaviest thing you've got.", 2, 60, 0, ""},
            {"A rifle for the rooftops. Bolts, long range.", 2, 25, 0, "bolt"}, {"Show me what's glowing.", 0, 0, 0, ""}};
        const NW& n = pick(c, N);
        w.request = n.text; w.hands = n.hands; w.minEnergy = n.minW; w.maxEnergy = n.maxW; w.ekind = n.kind;
        double we = n.maxW > 0 ? (n.minW + n.maxW) / 2 : std::max(n.minW, 40.0);
        w.budget = std::round(baseValue(we * 25, n.hands == 2, 30) * (1.0 + 0.6 * rnd(c)) / 10) * 10;
    }
    int y = 1950 + rndInt(c, 0, 55), m = rndInt(c, 1, 12), d = rndInt(c, 1, 28);
    char b[64]; std::snprintf(b, sizeof b, "%02d/%02d/%d", m, d, y);
    w.dob = w.idDob = b;
    std::snprintf(b, sizeof b, "%02d/%d", rndInt(c, 1, 12), 2032 + rndInt(c, 0, 6));
    w.idExpires = b;
    // who they are, on their ID: an address near your shop (its state, if it's on the map), a made-up licence number
    int city = -1;
    for (auto& p : c.props) if (p.city >= 0) { city = p.city; break; }
    {
        const auto& cs = places::cities();
        std::vector<int> near;
        if (city >= 0) for (int i = 0; i < (int)cs.size(); i++) if (std::string(cs[i].state) == cs[city].state) near.push_back(i);
        int home = !near.empty() && rnd(c) < 0.85 ? near[rndInt(c, 0, (int)near.size() - 1)] : rndInt(c, 0, (int)cs.size() - 1);
        w.address = w.idAddress = places::address((unsigned)(w.id * 2654435761u + c.rng), home);
        w.idState = cs[home].state;
        int born = rndInt(c, 0, (int)cs.size() - 1);
        w.birthPlace = std::string(cs[born].name) + ", " + cs[born].state;
    }
    w.idNumber = places::licenceNumber((unsigned)(w.id * 40503u + c.rng));
    std::string body = bodyForName(w.name);
    w.sex = body == "female" ? "F" : body == "male" ? "M" : (rnd(c) < 0.5 ? "F" : "M");
    int inches = w.sex == "F" ? rndInt(c, 60, 70) : rndInt(c, 64, 76);
    std::snprintf(b, sizeof b, "%d' %d\"", inches / 12, inches % 12); w.height = b;
    std::snprintf(b, sizeof b, "%d lb", w.sex == "F" ? rndInt(c, 110, 210) : rndInt(c, 140, 260)); w.weight = b;
    w.answers = std::string(formQuestions().size(), 'N');
    w.answers[0] = 'Y';
    if (c.neon()) {   // (no forms, no checks: whoever walks in can buy)
        w.checked = true; w.result = "PROCEED"; w.scanned = true; w.scan = "VALID";
        return w;
    }
    if (rnd(c) < 0.02) {   // the one or two in a hundred who can't buy
        int kind = rndInt(c, 0, 6);
        if (kind <= 1) w.trouble = "denied";
        else if (kind == 2) { w.trouble = "mismatch"; w.idName = pick(c, FIRST) + " " + w.name.substr(w.name.find(' ') + 1); if (w.idName == w.name) w.idName = "J. " + last + "son"; }
        else if (kind == 3) { w.trouble = "expired"; std::snprintf(b, sizeof b, "%02d/%d", rndInt(c, 1, 12), 2024 + rndInt(c, 0, 5)); w.idExpires = b; }
        else if (kind == 4) { w.trouble = "prohibited"; w.answers[rndInt(c, 1, (int)w.answers.size() - 1)] = 'Y'; }   // (honest about it)
        else if (kind == 5) { w.trouble = "straw"; w.answers[0] = 'N'; }   // buying it for someone else
        else w.trouble = "fakeid";
    }
    if (rnd(c) < 0.16) {   // mistakes on the form: they'll fix them if you hand it back
        int kind = rndInt(c, 0, 3);
        if (kind == 0) { w.flaws.push_back("blank"); w.answers[rndInt(c, 1, (int)w.answers.size() - 1)] = ' '; }
        else if (kind == 1) { w.flaws.push_back("unsigned"); w.signedForm = false; }
        else if (kind == 2) { w.flaws.push_back("address"); w.address = places::address((unsigned)(w.id * 977u + 3), rndInt(c, 0, (int)places::cities().size() - 1)); }   // (an old address)
        else { w.flaws.push_back("dob"); std::string t = w.dob; std::swap(t[3], t[4]); if (t == w.dob) t[9] = t[9] == '0' ? '1' : '0'; w.dob = t; }   // (a slip of the pen)
    }
    return w;
}
// someone who isn't after one of your guns: ammunition, an accessory, or their own gun cleaned (no paperwork)
Walkin errand(Career& c) {
    Walkin w = walkin(c);
    w.trouble.clear(); w.flaws.clear(); w.interest.clear();
    double r = rnd(c);
    if (r < 0.45) {
        static const std::vector<std::string> T = {"A couple of boxes of ammo, please.", "Just here for ammunition.", "Range day tomorrow: I need ammo.",
                                                   "Whatever ammo you've got on the shelf.", "Stocking up. Ammo, please."};
        w.want = "ammo"; w.qty = rndInt(c, 1, 4); w.request = pick(c, T);
    } else if (r < 0.65) {
        static const std::vector<std::string> T = {"Need a holster and a spare magazine.", "Got any slings?", "Looking for a cleaning kit.", "A case for my rifle, if you have one."};
        w.want = "accessory"; w.qty = rndInt(c, 1, 2); w.request = pick(c, T);
    } else {
        static const std::vector<std::string> G = {"lever-action rifle", "service revolver", "bird gun", "bolt rifle", "old pistol", "grandad's shotgun", "deer rifle"};
        static const std::vector<std::string> T = {"Could you give my %s a proper clean? It's filthy.", "My %s's been sitting in the closet for years. Can you clean it up?",
                                                   "The %s keeps jamming. I think it just needs a good clean.", "Clean and oil my %s before the season?"};
        w.want = "cleaning"; w.theirGun = pick(c, G);
        char b[200]; std::snprintf(b, sizeof b, pick(c, T).c_str(), w.theirGun.c_str()); w.request = b;
        w.jobHours = std::round((0.75 + 1.75 * rnd(c)) * 4) / 4;
        w.jobPay = std::round((w.jobHours * 35 + 15) / 5) * 5;
    }
    if (c.neon()) {   // the same errands, in the neon city: power cells, accessories, an old blaster recalibrated
        if (w.want == "ammo") { static const std::vector<std::string> T = {"Power cells. A couple of packs.", "Just cells, please.", "My blaster's flat. Got cells?"}; w.request = pick(c, T); }
        else if (w.want == "accessory") { static const std::vector<std::string> T = {"A holster that fits a bolt pistol?", "Need a sling and a spare battery clip.", "Got a heat-sink cover?"}; w.request = pick(c, T); }
        else {
            static const std::vector<std::string> G = {"old bolt pistol", "salvage cutter", "plasma carbine", "scatter gun", "police blaster"};
            w.theirGun = pick(c, G);
            char b[200]; std::snprintf(b, sizeof b, "My %s pulls to the left. Can you recalibrate it?", w.theirGun.c_str()); w.request = b;
        }
    }
    w.budget = 0;
    return w;
}
// (neon) the tall stranger: a big man in a black leather jacket and dark glasses who comes in late and asks, word for
// word, for "a plasma rifle in the 40-watt range". He keeps coming back until he gets one.
Walkin stranger(Career& c) {
    Walkin w = walkin(c);
    w.who = "stranger";
    w.name = w.idName = "The tall stranger";
    w.request = "A plasma rifle in the 40-watt range.";
    w.hands = 2; w.minEnergy = 30; w.maxEnergy = 50; w.ekind = "plasma";
    w.budget = 9000;
    w.interest.clear();
    return w;
}
}  // namespace

void endDay(Career& c) {
    c.news.clear();
    char b[256];
    // the day's work: copies in order, by you and your staff; some come out flawed, and a finisher catches most
    Crew crew = crewToday(c);
    double hours = crew.hours;
    // guns taken in to clean go first (their owners are waiting); paid when done
    for (auto& jb : c.jobs) {
        double use = std::min(jb.hours - jb.done, hours);
        if (use <= 0) continue;
        jb.done += use; hours -= use;
        if (jb.done >= jb.hours - 1e-9) {
            c.money += jb.pay; c.taxable += jb.pay; c.reputation = std::min(100.0, c.reputation + 0.2);
            std::snprintf(b, sizeof b, "Cleaned %s's %s: paid %s.", jb.who.c_str(), jb.what.c_str(), money(jb.pay).c_str()); c.news.push_back(b);
        }
    }
    c.jobs.erase(std::remove_if(c.jobs.begin(), c.jobs.end(), [](const Job& x) { return x.done >= x.hours - 1e-9; }), c.jobs.end());
    // the machines' night: each does its step for as many copies as it can, in order, at a steady quality
    for (auto& mk : machineKinds()) {
        int cap = machinesWorking(c, mk.id) * mk.perNight, did = 0;
        if (cap <= 0) continue;
        for (auto& bd : c.builds) {
            auto it = c.sheets.find(bd.gun);
            if (it == c.sheets.end()) continue;
            const StepNeed* n = findStep(it->second, mk.step);
            if (!n) continue;
            bool hand = std::find(bd.doneSteps.begin(), bd.doneSteps.end(), std::string(mk.step)) != bd.doneSteps.end();
            int have = bd.ahead[mk.step], room = bd.qty - (hand ? 1 : 0) - have;
            int give = std::min(room, cap);
            if (give <= 0) continue;
            if (!hand && have == 0) bd.hoursDone = std::min(std::max(0.5, it->second.buildHours), bd.hoursDone + n->hours);   // (the copy on the bench)
            bd.ahead[mk.step] = have + give;
            cap -= give; did += give;
        }
        if (did) { std::snprintf(b, sizeof b, "Your %s did the %s for %d cop%s.", mk.name, stepName(mk.step), did, did == 1 ? "y" : "ies"); c.news.push_back(b); }
    }
    // copies the machines (and anything you did by hand) have done every step of come off the bench now
    for (auto& bd : c.builds) {
        auto it = c.sheets.find(bd.gun);
        if (it == c.sheets.end()) continue;
        while (bd.qty > 0 && allCovered(bd, it->second)) {
            finishCopy(c, bd, it->second);
            std::snprintf(b, sizeof b, "Finished a %s (machine made).", bd.gun.c_str()); c.news.push_back(b);
        }
    }
    {
        double up = 0;
        for (auto& [id, n] : c.machines) if (const MachineKind* m = machineKind(id)) up += m->upkeep * n;
        if (up > 0) { c.money -= up; c.taxable -= up; std::snprintf(b, sizeof b, "Power and upkeep for your machines: %s.", money(up).c_str()); c.news.push_back(b); }
    }
    int caught = 0, slipped = 0;
    for (auto& bd : c.builds) {
        auto it = c.sheets.find(bd.gun);
        double per = it != c.sheets.end() ? std::max(0.5, it->second.buildHours) : 4;
        while (bd.qty > 0 && hours > 0) {
            double need = per - bd.hoursDone, use = std::min(need, hours);
            bd.hoursDone += use; hours -= use;
            if (bd.hoursDone >= per - 1e-9) {
                if (it != c.sheets.end()) finishCopy(c, bd, it->second);   // (off the bench: its hand work's own chance of a flaw, then the crew's)
                else { bd.qty--; bd.hoursDone = 0; c.stock[bd.gun]++; }
                std::snprintf(b, sizeof b, "Finished a %s.", bd.gun.c_str()); c.news.push_back(b);
                if (rnd(c) < crew.flaw) {
                    if (rnd(c) < crew.qc) caught++;            // (put right before it left the bench)
                    else { c.flawed[bd.gun]++; slipped++; }
                }
            }
        }
    }
    c.builds.erase(std::remove_if(c.builds.begin(), c.builds.end(), [](const Build& x) { return x.qty <= 0; }), c.builds.end());
    if (caught) { std::snprintf(b, sizeof b, "Your finisher caught %d flawed cop%s and put %s right.", caught, caught == 1 ? "y" : "ies", caught == 1 ? "it" : "them"); c.news.push_back(b); }
    (void)slipped;   // (nobody knows yet: the buyers find out)
    for (int i : crew.idle) { std::snprintf(b, sizeof b, "%s had no workstation to work at today.", c.staff[i].name.c_str()); c.news.push_back(b); }
    // wages, and your people get better at it
    double wages = 0;
    for (auto& e : c.staff) { wages += e.wage; e.days++; e.skill = std::min(0.95, e.skill + 0.003); }
    if (wages > 0) { c.money -= wages; c.taxable -= wages; std::snprintf(b, sizeof b, "Paid %s in wages.", money(wages).c_str()); c.news.push_back(b); }
    if (c.candidates.empty() || c.day - c.candidatesDay >= 7) refreshCandidates(c);
    // the online store: buyers look at each listing; the better it is for its price, the likelier they buy
    double income = 0;
    for (auto& L : c.listings) {
        if (!L.active || L.price <= 0) continue;
        auto it = c.sheets.find(L.gun);
        if (it == c.sheets.end()) continue;
        const GunSheet& s = it->second;
        int lookers = 1 + (int)(c.reputation / 20) + (rnd(c) < 0.5 ? 1 : 0);
        double p = std::min(0.85, 0.3 * std::pow(s.value() / L.price, 3.0));
        for (int k = 0; k < lookers; k++) {
            if (c.stock[L.gun] <= 0) break;
            if (rnd(c) >= p) continue;
            bool bad = c.flawed[L.gun] > 0 && rnd(c) * c.stock[L.gun] < c.flawed[L.gun];   // (one of the flawed ones?)
            if (bad) c.flawed[L.gun]--;
            c.stock[L.gun]--; L.sold++; c.money += L.price; c.taxable += L.price; income += L.price;
            std::string who = buyer(c);
            std::snprintf(b, sizeof b, "Sold a %s online for %s to %s.", L.gun.c_str(), money(L.price).c_str(), who.c_str()); c.news.push_back(b);
            if (rnd(c) < 0.5) {   // and maybe tells everyone what they think
                double vfm = clamp01(s.value() / L.price * 0.8);
                GunSheet got = s;
                if (bad) got.jamRate += 10;   // a flawed copy: it jams a lot more than the design should
                double score = 1 + 4 * (0.6 * (got.rated ? clamp01(1 - got.jamRate / 8) : 0.5) + 0.2 * (s.moa > 0 ? clamp01((8 - s.moa) / 7) : 0.7) + 0.2 * vfm) + (rnd(c) - 0.5) * 1.2;
                int stars = std::max(1, std::min(5, (int)std::lround(score)));
                Review r{c.day, L.gun, who, reviewText(c, got, stars, L.price) + (bad ? " Mine must be a lemon." : ""), stars};
                c.reviews.push_back(r);
                c.reputation = std::max(0.0, std::min(100.0, c.reputation + (stars - 3) * 0.8));
                std::snprintf(b, sizeof b, "New %d-star review of the %s.", stars, L.gun.c_str()); c.news.push_back(b);
            }
        }
    }
    if (c.reviews.size() > 200) c.reviews.erase(c.reviews.begin(), c.reviews.begin() + (c.reviews.size() - 200));
    // contracts: accepted ones past their day lapse; old offers go elsewhere; new ones come in
    for (auto& k : c.contracts) {
        if ((k.state == 1 || k.state == 4) && c.day >= k.dueDay) {
            k.state = 3; k.verdict = "Not delivered in time.";
            c.reputation = std::max(0.0, c.reputation - 3);
            std::snprintf(b, sizeof b, "Missed the deadline: %s for %s. Your reputation took a knock.", k.title.c_str(), k.client.c_str()); c.news.push_back(b);
        }
    }
    c.contracts.erase(std::remove_if(c.contracts.begin(), c.contracts.end(), [&](const Contract& k) { return k.state == 0 && c.day >= k.dueDay - 4; }), c.contracts.end());
    int offered = 0;
    for (auto& k : c.contracts) if (k.state == 0) offered++;
    if (!c.neon() && offered < 4 && (offered < 2 || rnd(c) < 0.5)) {
        Contract k = offer(c);
        std::snprintf(b, sizeof b, "New contract offered: %s (%s, %s).", k.title.c_str(), k.client.c_str(), money(k.pay).c_str()); c.news.push_back(b);
        c.contracts.push_back(k);
    }
    if (c.contracts.size() > 60) c.contracts.erase(c.contracts.begin(), c.contracts.begin() + (c.contracts.size() - 60));
    // tomorrow's customers at your counter (if you have one): yesterday's who didn't buy have gone
    c.walkins.clear();
    if (c.props.empty()) {
        if (c.stations.count("counter") && c.stations["counter"] > 0) {
            int n = std::min(5, 1 + (int)(c.reputation / 25) + (rnd(c) < 0.5 ? 1 : 0));
            for (int i = 0; i < n; i++) c.walkins.push_back(walkin(c));
        }
    } else for (auto& p : c.props) {   // each store: more come in the better it looks, and some ask after what's on display
        if (!p.sells() || !p.stations.count("counter") || p.stations.at("counter") <= 0) continue;
        double base = 1 + c.reputation / 25 + (rnd(c) < 0.5 ? 1 : 0);
        int n = std::min(8, (int)std::lround(base * (0.75 + 0.25 * std::clamp(p.rating, 0.0, 5.0))));   // (bare: three quarters of before; five stars: twice)
        for (int i = 0; i < n; i++) {
            Walkin w = walkin(c);
            w.prop = p.id;
            w.budget = std::round(w.budget * (1 + 0.04 * std::clamp(p.rating, 0.0, 5.0)) / 10) * 10;
            if (!p.shown.empty() && rnd(c) < 0.35 + 0.08 * p.rating) w.interest = p.shown[rndInt(c, 0, (int)p.shown.size() - 1)];
            c.walkins.push_back(w);
        }
        for (int i = 0, m = 1 + (rnd(c) < 0.6 ? 1 : 0) + (int)(c.reputation / 40); i < m; i++) { Walkin w = errand(c); w.prop = p.id; c.walkins.push_back(w); }   // (ammo, accessories, cleaning)
    }
    if (c.neon() && !c.strangerServed && c.day >= 2 && rnd(c) < (c.strangerVisits ? 0.4 : 0.6)) {   // he comes in late, some nights
        int prop = 1;
        for (auto& p : c.props) if (p.sells()) { prop = p.id; break; }
        Walkin w = stranger(c); w.prop = prop;
        c.walkins.push_back(w);
        c.strangerVisits++;
        c.news.push_back(c.strangerVisits == 1 ? "A tall man in a leather jacket and dark glasses is waiting at your counter. He doesn't blink."
                                               : "The tall stranger is back.");
    }
    if (!c.props.empty() && c.accessories > 0) {   // accessories: the day's customers (and people who only came in for ammo)
        int sold = 0;
        for (auto& p : c.props) {
            if (!p.sells() || !p.stations.count("counter")) continue;
            int people = 0;
            for (auto& w : c.walkins) if (w.prop == p.id) people++;
            people += 1 + (int)(p.rating) + (rnd(c) < 0.5 ? 1 : 0);   // (browsers who don't want a gun)
            double priceK = std::clamp(std::pow(45.0 / std::max(1.0, c.accPrice), 1.5), 0.1, 1.6);   // (dearer: fewer buy)
            for (int i = 0; i < people && c.accessories > 0; i++) if (rnd(c) < accessoryChance(p) * priceK) { c.accessories--; sold++; }
        }
        if (sold > 0) {
            double got = sold * c.accPrice;
            c.money += got; c.taxable += got;
            std::snprintf(b, sizeof b, "Sold %d box%s of accessories (magazines, ammunition, holsters...): %s.", sold, sold == 1 ? "" : "es", money(got).c_str());
            c.news.push_back(b);
        }
    }
    if (!c.props.empty()) {   // what your places cost to keep
        double u = dailyUpkeep(c);
        if (u > 0) { c.money -= u; c.taxable -= u; char bb[160]; std::snprintf(bb, sizeof bb, "Rent and upkeep on your properties: %s.", money(u).c_str()); c.news.push_back(bb); }
    }
    if (c.badForms > 0 && rnd(c) < 0.08) {   // a records inspection: every transfer form with mistakes costs you
        double fine = 750.0 * c.badForms;
        c.money -= fine; c.reputation = std::max(0.0, c.reputation - c.badForms);
        std::snprintf(b, sizeof b, "A compliance inspector went through your transfer records: %d form%s with mistakes. Fined %s.", c.badForms, c.badForms == 1 ? "" : "s", money(fine).c_str());
        c.news.push_back(b);
        c.badForms = 0;
    }
    if (c.day - c.taxDay >= 7) {   // the week's taxes on what you made
        double rate = taxRate(c), tax = std::max(0.0, c.taxable) * rate / 100;
        if (tax > 0) {
            c.money -= tax; c.taxesPaid += tax;
            std::snprintf(b, sizeof b, "Taxes for the week: %s (%.1f%% of %s profit).", money(tax).c_str(), rate, money(c.taxable).c_str());
        } else std::snprintf(b, sizeof b, "No tax this week: no profit (%s).", money(c.taxable).c_str());
        c.news.push_back(b);
        c.taxable = 0; c.taxDay = c.day;
    }
    c.day++;
    std::snprintf(b, sizeof b, "Day %d.%s", c.day, income > 0 ? (" Online sales yesterday: " + money(income) + ".").c_str() : "");
    c.news.insert(c.news.begin(), b);
}

namespace {
// the copies go, the money comes; flawed copies among them come back as complaints
void handOver(Career& c, Contract& k, const std::string& gun) {
    int bad = 0;
    for (int i = 0; i < k.qty; i++) if (c.flawed[gun] > 0 && rnd(c) * c.stock[gun] < c.flawed[gun]) { c.flawed[gun]--; bad++; }
    c.stock[gun] -= k.qty;
    c.money += k.pay; c.taxable += k.pay;
    k.state = 2; k.delivered = gun; k.verdict = "Delivered and paid " + money(k.pay) + ".";
    c.reputation = std::min(100.0, c.reputation + 3 + std::min(10.0, k.qty * 0.5));
    if (bad) {
        c.reputation = std::max(0.0, c.reputation - bad);
        char b[200];
        std::snprintf(b, sizeof b, "%s found %d flawed gun%s in the order: they're not pleased.", k.client.c_str(), bad, bad == 1 ? "" : "s");
        c.news.push_back(b);
        k.verdict += " " + std::string(b);
    }
}
}  // namespace
bool deliver(Career& c, int id, const std::string& gun, const GunSheet& tested) {
    for (auto& k : c.contracts) {
        if (k.id != id || k.state != 1) continue;
        if (c.stock[gun] < k.qty) { k.verdict = "You need " + std::to_string(k.qty) + " built and in stock."; return false; }
        auto miss = shortfalls(k, tested);
        if (!miss.empty()) {
            k.verdict = "Turned down: ";
            for (size_t i = 0; i < miss.size(); i++) k.verdict += (i ? "; " : "") + miss[i];
            k.verdict += ".";
            return false;
        }
        c.sheets[gun] = tested;
        if (k.demo) {   // a big order: now they want to see it shot
            k.state = 4; k.delivered = gun;
            char b[200];
            std::snprintf(b, sizeof b, "Passed their bench test. Now the range demonstration: hit the paper %d times in %d rounds.", DEMO_HITS, DEMO_SHOTS);
            k.verdict = b;
            return false;
        }
        handOver(c, k, gun);
        return true;
    }
    return false;
}

void soldToProhibited(Career& c) {
    c.money -= 2500;
    c.reputation = std::max(0.0, c.reputation - 8);
    c.news.push_back("You sold to someone who failed the check: a $2,500 fine, and word gets around.");
}

// ---------------------------------------------------------------- saving
std::string careerToJson(const Career& c) {
    json o;
    o["gunsmithCareer"] = 1;
    if (c.neon()) { o["kind"] = c.kind; o["strangerServed"] = c.strangerServed; o["strangerVisits"] = c.strangerVisits; }
    o["money"] = c.money; o["day"] = c.day; o["reputation"] = c.reputation; o["hoursPerDay"] = c.hoursPerDay;
    o["rng"] = c.rng; o["nextId"] = c.nextId;
    json S = json::object();
    for (auto& [k, s] : c.sheets)
        S[k] = {{"rated", s.rated}, {"jamRate", s.jamRate}, {"fired", s.fired}, {"manual", s.manual}, {"cheats", s.cheats}, {"caliber", s.caliber}, {"energy", s.energy},
                {"velocity", s.velocity}, {"massKg", s.massKg}, {"recoil", s.recoil}, {"barrelMm", s.barrelMm}, {"moa", s.moa}, {"capacity", s.capacity},
                {"twoHands", s.twoHands}, {"posed", s.posed}, {"parts", s.parts}, {"buildHours", s.buildHours}, {"materialCost", s.materialCost}};
    for (auto& [k, s] : c.sheets) if (s.energyGun) { S[k]["energyGun"] = true; S[k]["ekind"] = s.ekind; }
    for (auto& [k, s] : c.sheets) {
        if (s.steps.empty()) continue;
        json A = json::array();
        for (auto& n : s.steps) {
            json sh = json::array();
            for (auto& q : n.shape) sh.push_back({q.x, q.y});
            A.push_back({{"kind", n.kind}, {"parts", n.parts}, {"hours", n.hours}, {"part", n.part}, {"shape", sh}});
        }
        S[k]["steps"] = A;
    }
    o["sheets"] = S;
    json st = json::object();
    for (auto& [k, n] : c.stock) if (n > 0) st[k] = n;
    o["stock"] = st;
    json L = json::array();
    for (auto& l : c.listings) L.push_back({{"gun", l.gun}, {"price", l.price}, {"active", l.active}, {"sold", l.sold}});
    o["listings"] = L;
    json B = json::array();
    for (auto& b : c.builds) {
        json jb = {{"gun", b.gun}, {"qty", b.qty}, {"hoursDone", b.hoursDone}};
        if (!b.doneSteps.empty()) jb["doneSteps"] = b.doneSteps;
        if (b.risk > 0) jb["risk"] = b.risk;
        if (!b.ahead.empty()) jb["ahead"] = b.ahead;
        B.push_back(jb);
    }
    o["builds"] = B;
    json R = json::array();
    for (auto& r : c.reviews) R.push_back({{"day", r.day}, {"gun", r.gun}, {"who", r.who}, {"text", r.text}, {"stars", r.stars}});
    o["reviews"] = R;
    json K = json::array();
    for (auto& k : c.contracts)
        K.push_back({{"id", k.id}, {"client", k.client}, {"title", k.title}, {"brief", k.brief}, {"minEnergy", k.minEnergy}, {"maxEnergy", k.maxEnergy},
                     {"maxJam", k.maxJam}, {"maxKg", k.maxKg}, {"minCapacity", k.minCapacity}, {"hands", k.hands}, {"maxMoa", k.maxMoa}, {"qty", k.qty},
                     {"pay", k.pay}, {"dueDay", k.dueDay}, {"state", k.state}, {"delivered", k.delivered}, {"verdict", k.verdict}, {"demo", k.demo}});
    o["contracts"] = K;
    auto staffJ = [](const std::vector<Employee>& v) { json a = json::array(); for (auto& e : v) a.push_back({{"name", e.name}, {"specialty", e.specialty}, {"skill", e.skill}, {"wage", e.wage}, {"days", e.days}}); return a; };
    o["staff"] = staffJ(c.staff); o["candidates"] = staffJ(c.candidates); o["candidatesDay"] = c.candidatesDay; o["shopTier"] = c.shopTier;
    json st2 = json::object(); for (auto& [k, n] : c.stations) st2[k] = n; o["stations"] = st2;
    json fl = json::object(); for (auto& [k, n] : c.flawed) if (n > 0) fl[k] = n; o["flawed"] = fl;
    json W = json::array();
    for (auto& w : c.walkins)
        W.push_back({{"id", w.id}, {"name", w.name}, {"idName", w.idName}, {"request", w.request}, {"hands", w.hands}, {"minEnergy", w.minEnergy}, {"maxEnergy", w.maxEnergy},
                     {"budget", w.budget}, {"dob", w.dob}, {"idDob", w.idDob}, {"idExpires", w.idExpires}, {"trouble", w.trouble}, {"checked", w.checked}, {"result", w.result}, {"state", w.state},
                     {"prop", w.prop}, {"interest", w.interest}, {"address", w.address}, {"idAddress", w.idAddress}, {"idNumber", w.idNumber}, {"idState", w.idState},
                     {"sex", w.sex}, {"height", w.height}, {"weight", w.weight}, {"birthPlace", w.birthPlace}, {"answers", w.answers}, {"signed", w.signedForm},
                     {"flaws", w.flaws}, {"scanned", w.scanned}, {"scan", w.scan}, {"txn", w.txn}, {"badPaper", w.badPaper}});
    for (size_t i = 0; i < c.walkins.size(); i++) {
        const Walkin& w = c.walkins[i];
        json& j = W[i];
        if (w.want != "gun") { j["want"] = w.want; j["qty"] = w.qty; }
        if (w.want == "cleaning") { j["theirGun"] = w.theirGun; j["jobHours"] = w.jobHours; j["jobPay"] = w.jobPay; }
        if (!w.typed[0].empty() || !w.typed[1].empty() || !w.typed[2].empty() || !w.typed[3].empty()) j["typed"] = {w.typed[0], w.typed[1], w.typed[2], w.typed[3]};
        if (w.step) j["step"] = w.step;
        if (!w.ekind.empty()) j["ekind"] = w.ekind;
        if (!w.who.empty()) j["who"] = w.who;
    }
    o["walkins"] = W;
    json Jb = json::array();
    for (auto& jb : c.jobs) Jb.push_back({{"id", jb.id}, {"who", jb.who}, {"what", jb.what}, {"hours", jb.hours}, {"done", jb.done}, {"pay", jb.pay}});
    o["jobs"] = Jb; o["ammo"] = c.ammo; o["ammoPrice"] = c.ammoPrice;
    json P = json::array();
    for (auto& p : c.props) {
        json st = json::object(); for (auto& [k, n] : p.stations) st[k] = n;
        P.push_back({{"id", p.id}, {"kind", p.kind}, {"role", p.role}, {"name", p.name}, {"stations", st}, {"rating", p.rating}, {"shown", p.shown}, {"city", p.city}, {"address", p.address}});
    }
    o["properties"] = P; o["here"] = c.here;
    o["badForms"] = c.badForms;
    if (!c.machines.empty()) o["machines"] = c.machines;
    o["taxable"] = c.taxable; o["taxesPaid"] = c.taxesPaid; o["taxDay"] = c.taxDay; o["accessories"] = c.accessories; o["accPrice"] = c.accPrice;
    o["news"] = c.news;
    return o.dump(1);
}

bool careerFromJson(const std::string& text, Career& out) {
    json o = json::parse(text, nullptr, false);
    if (o.is_discarded() || !o.is_object() || !o.contains("gunsmithCareer")) return false;
    Career c;
    c.on = true;
    c.money = o.value("money", 6000.0); c.day = o.value("day", 1); c.reputation = o.value("reputation", 0.0); c.hoursPerDay = o.value("hoursPerDay", 8.0);
    c.rng = o.value("rng", 12345u); c.nextId = o.value("nextId", 1);
    c.kind = o.value("kind", ""); c.strangerServed = o.value("strangerServed", false); c.strangerVisits = o.value("strangerVisits", 0);
    if (o.contains("sheets") && o["sheets"].is_object())
        for (auto& [k, j] : o["sheets"].items()) {
            GunSheet s; s.name = k;
            s.rated = j.value("rated", false); s.jamRate = j.value("jamRate", 0.0); s.fired = j.value("fired", 0); s.manual = j.value("manual", false); s.cheats = j.value("cheats", std::string());
            s.caliber = j.value("caliber", ""); s.energy = j.value("energy", 0.0); s.velocity = j.value("velocity", 0.0); s.massKg = j.value("massKg", 0.0);
            s.recoil = j.value("recoil", 0.0); s.barrelMm = j.value("barrelMm", 0.0); s.moa = j.value("moa", 0.0); s.capacity = j.value("capacity", 0);
            s.twoHands = j.value("twoHands", false); s.posed = j.value("posed", true); s.parts = j.value("parts", 0); s.buildHours = j.value("buildHours", 1.0); s.materialCost = j.value("materialCost", 0.0);
            s.energyGun = j.value("energyGun", false); s.ekind = j.value("ekind", "");
            if (j.contains("steps") && j["steps"].is_array())
                for (auto& x : j["steps"]) {
                    StepNeed n; n.kind = x.value("kind", ""); n.parts = x.value("parts", 0); n.hours = x.value("hours", 0.0); n.part = x.value("part", "");
                    if (x.contains("shape") && x["shape"].is_array()) for (auto& q : x["shape"]) if (q.is_array() && q.size() == 2) n.shape.push_back({q[0].get<double>(), q[1].get<double>()});
                    if (!n.kind.empty()) s.steps.push_back(n);
                }
            c.sheets[k] = s;
        }
    if (o.contains("stock") && o["stock"].is_object()) for (auto& [k, n] : o["stock"].items()) c.stock[k] = n.get<int>();
    for (auto& j : o.value("listings", json::array())) c.listings.push_back({j.value("gun", ""), j.value("price", 0.0), j.value("active", true), j.value("sold", 0)});
    for (auto& j : o.value("builds", json::array())) {
        Build b; b.gun = j.value("gun", ""); b.qty = j.value("qty", 0); b.hoursDone = j.value("hoursDone", 0.0);
        if (j.contains("doneSteps") && j["doneSteps"].is_array()) for (auto& x : j["doneSteps"]) if (x.is_string()) b.doneSteps.push_back(x.get<std::string>());
        b.risk = j.value("risk", 0.0);
        if (j.contains("ahead") && j["ahead"].is_object()) for (auto& [k, n] : j["ahead"].items()) if (n.is_number()) b.ahead[k] = n.get<int>();
        c.builds.push_back(b);
    }
    for (auto& j : o.value("reviews", json::array())) c.reviews.push_back({j.value("day", 0), j.value("gun", ""), j.value("who", ""), j.value("text", ""), j.value("stars", 3)});
    for (auto& j : o.value("contracts", json::array())) {
        Contract k;
        k.id = j.value("id", 0); k.client = j.value("client", ""); k.title = j.value("title", ""); k.brief = j.value("brief", "");
        k.minEnergy = j.value("minEnergy", 0.0); k.maxEnergy = j.value("maxEnergy", 0.0); k.maxJam = j.value("maxJam", 0.0); k.maxKg = j.value("maxKg", 0.0);
        k.minCapacity = j.value("minCapacity", 0); k.hands = j.value("hands", 0); k.maxMoa = j.value("maxMoa", 0.0); k.qty = j.value("qty", 1);
        k.pay = j.value("pay", 0.0); k.dueDay = j.value("dueDay", 0); k.state = j.value("state", 0); k.delivered = j.value("delivered", ""); k.verdict = j.value("verdict", "");
        k.demo = j.value("demo", false);
        c.contracts.push_back(k);
    }
    auto staffR = [](const json& a, std::vector<Employee>& v) {
        if (!a.is_array()) return;
        for (auto& j : a) { Employee e; e.name = j.value("name", ""); e.specialty = j.value("specialty", "assembler"); e.skill = j.value("skill", 0.5); e.wage = j.value("wage", 150.0); e.days = j.value("days", 0); v.push_back(e); }
    };
    if (o.contains("staff")) staffR(o["staff"], c.staff);
    if (o.contains("candidates")) staffR(o["candidates"], c.candidates);
    c.candidatesDay = o.value("candidatesDay", 0); c.shopTier = o.value("shopTier", 0);
    if (o.contains("stations") && o["stations"].is_object()) for (auto& [k, n] : o["stations"].items()) c.stations[k] = n.get<int>();
    if (o.contains("flawed") && o["flawed"].is_object()) for (auto& [k, n] : o["flawed"].items()) c.flawed[k] = n.get<int>();
    for (auto& j : o.value("walkins", json::array())) {
        Walkin w;
        w.id = j.value("id", 0); w.name = j.value("name", ""); w.idName = j.value("idName", ""); w.request = j.value("request", ""); w.hands = j.value("hands", 0);
        w.minEnergy = j.value("minEnergy", 0.0); w.maxEnergy = j.value("maxEnergy", 0.0); w.budget = j.value("budget", 0.0); w.dob = j.value("dob", ""); w.idDob = j.value("idDob", "");
        w.idExpires = j.value("idExpires", ""); w.trouble = j.value("trouble", ""); w.checked = j.value("checked", false); w.result = j.value("result", ""); w.state = j.value("state", 0);
        w.prop = j.value("prop", 1); w.interest = j.value("interest", ""); w.ekind = j.value("ekind", ""); w.who = j.value("who", "");
        w.address = j.value("address", ""); w.idAddress = j.value("idAddress", w.address); w.idNumber = j.value("idNumber", ""); w.idState = j.value("idState", "");
        w.sex = j.value("sex", ""); w.height = j.value("height", ""); w.weight = j.value("weight", ""); w.birthPlace = j.value("birthPlace", "");
        w.answers = j.value("answers", std::string(formQuestions().size(), 'N')); if (!w.answers.empty() && !j.contains("answers")) w.answers[0] = 'Y';
        w.signedForm = j.value("signed", true);
        if (j.contains("flaws") && j["flaws"].is_array()) for (auto& f : j["flaws"]) if (f.is_string()) w.flaws.push_back(f.get<std::string>());
        w.scanned = j.value("scanned", false); w.scan = j.value("scan", ""); w.txn = j.value("txn", ""); w.badPaper = j.value("badPaper", false);
        w.want = j.value("want", std::string("gun")); w.qty = j.value("qty", 1);
        w.theirGun = j.value("theirGun", ""); w.jobHours = j.value("jobHours", 0.0); w.jobPay = j.value("jobPay", 0.0);
        if (j.contains("typed") && j["typed"].is_array()) for (size_t i = 0; i < 4 && i < j["typed"].size(); i++) if (j["typed"][i].is_string()) w.typed[i] = j["typed"][i].get<std::string>();
        w.step = j.value("step", 0);
        c.walkins.push_back(w);
    }
    if (o.contains("news") && o["news"].is_array()) for (auto& n : o["news"]) if (n.is_string()) c.news.push_back(n.get<std::string>());
    for (auto& j : o.value("properties", json::array())) {
        Property p;
        p.id = j.value("id", 1); p.kind = j.value("kind", "garage"); p.role = j.value("role", "both"); p.name = j.value("name", "");
        if (j.contains("stations") && j["stations"].is_object()) for (auto& [k, n] : j["stations"].items()) p.stations[k] = n.get<int>();
        p.rating = j.value("rating", 0.0);
        if (j.contains("shown") && j["shown"].is_array()) for (auto& g : j["shown"]) if (g.is_string()) p.shown.push_back(g.get<std::string>());
        p.city = j.value("city", -1); p.address = j.value("address", "");
        c.props.push_back(p);
    }
    c.here = o.value("here", 1);
    c.badForms = o.value("badForms", 0);
    c.taxable = o.value("taxable", 0.0); c.taxesPaid = o.value("taxesPaid", 0.0); c.taxDay = o.value("taxDay", c.day);
    c.accessories = o.value("accessories", 0); c.accPrice = o.value("accPrice", 45.0);
    if (o.contains("machines") && o["machines"].is_object()) for (auto& [k, n] : o["machines"].items()) if (n.is_number()) c.machines[k] = n.get<int>();
    c.ammo = o.value("ammo", 0); c.ammoPrice = o.value("ammoPrice", 24.0);
    for (auto& j : o.value("jobs", json::array())) {
        Job jb; jb.id = j.value("id", 0); jb.who = j.value("who", ""); jb.what = j.value("what", "");
        jb.hours = j.value("hours", 1.0); jb.done = j.value("done", 0.0); jb.pay = j.value("pay", 0.0);
        c.jobs.push_back(jb);
    }
    if (c.stations.empty()) {   // a career from before the workshop (0.5): it starts with what a new one has (once the
                                // workshop is built, its map is counted instead)
        c.stations = {{"bench", 1}, {"counter", 1}};
        if (c.candidates.empty()) refreshCandidates(c);
        if (c.walkins.empty()) for (int i = 0; i < 2; i++) c.walkins.push_back(walkin(c));
    }
    ensureProperties(c);   // (an older career: its shop becomes its first property)
    out = c;
    return true;
}


// ---------------------------------------------------------------- stage 3: the counter
namespace {
Walkin* findWalkin(Career& c, int id) { for (auto& w : c.walkins) if (w.id == id) return &w; return nullptr; }
}
const std::vector<std::string>& formQuestions() {
    static const std::vector<std::string> q = {
        "Are you buying this firearm for yourself (not on behalf of someone else)?",
        "Are you facing charges for a crime that could send you to prison for more than a year?",
        "Have you ever been convicted of a crime that could have sent you to prison for more than a year?",
        "Are you a fugitive from justice?",
        "Do you unlawfully use, or are you addicted to, any controlled substance?",
        "Has a court ever found you mentally incompetent, or committed you to a mental institution?",
        "Were you discharged from the armed forces under dishonorable conditions?",
        "Are you subject to a court order restraining you from harassing or threatening a partner or child?",
        "Are you in the country unlawfully?"};
    return q;
}
static std::string trimLower(std::string s) {
    std::string o;
    for (char ch : s) if (ch != ' ' && ch != '.' && ch != ',') o += (char)std::tolower((unsigned char)ch);
    return o;
}
void runCheck(Career& c, int id) {
    Walkin* w = findWalkin(c, id);
    if (!w || w->checked) return;
    std::string nm = w->idName;
    std::string first = nm.substr(0, nm.find(' ')), last = nm.substr(nm.rfind(' ') + 1);
    submitCheck(c, id, last, first, w->idDob, w->idNumber);
}
bool fixForm(Career& c, int id) {
    Walkin* w = findWalkin(c, id);
    if (!w || w->flaws.empty()) return false;
    for (auto& f : w->flaws) {
        if (f == "blank") for (size_t i = 0; i < w->answers.size(); i++) if (w->answers[i] == ' ') w->answers[i] = i == 0 ? 'Y' : 'N';
        if (f == "unsigned") w->signedForm = true;
        if (f == "address") w->address = w->idAddress;
        if (f == "dob") w->dob = w->idDob;
    }
    w->flaws.clear();
    return true;
}
std::string scanId(Career& c, int id) {
    (void)c;
    Walkin* w = findWalkin(c, id);
    if (!w) return "";
    w->scanned = true;
    w->scan = w->trouble == "fakeid" ? "NOT VALID" : w->trouble == "expired" ? "EXPIRED" : "VALID";
    return w->scan;
}
std::string submitCheck(Career& c, int id, const std::string& last, const std::string& first, const std::string& dob, const std::string& idNo) {
    Walkin* w = findWalkin(c, id);
    if (!w || w->state != 0) return "";
    if (w->checked) return w->result;
    std::string nm = w->idName;
    std::string f0 = nm.substr(0, nm.find(' ')), l0 = nm.substr(nm.rfind(' ') + 1);
    if (trimLower(last) != trimLower(l0) || trimLower(first) != trimLower(f0) || trimLower(dob) != trimLower(w->idDob) || trimLower(idNo) != trimLower(w->idNumber))
        return "NO MATCH";   // (a typo, or details that aren't the ID's: the system can't find them)
    w->checked = true;
    w->txn = places::transferNumber((unsigned)(w->id * 7u + c.day));
    w->result = w->trouble == "denied" ? "DENIED" : rnd(c) < 0.03 ? "DELAYED" : "PROCEED";   // (an ID that doesn't match the
                                                                  // form, a fake or one that's run out: the check doesn't see that. You do, if you look.)
    return w->result;
}
bool sellToWalkin(Career& c, int id, const std::string& gun, double price, std::string* why) {
    Walkin* w = findWalkin(c, id);
    auto no = [&](const std::string& t) { if (why) *why = t; return false; };
    if (!w || w->state != 0) return no("they've gone");
    if (w->want != "gun") return no("they're not after a gun");
    if (!w->checked) return no("run the background check first");
    if (w->result == "DELAYED") return no("the check came back DELAYED: not today");
    if (w->result == "DENIED") return no("the check DENIED them");
    if (c.stock[gun] <= 0) return no("none in stock");
    auto it = c.sheets.find(gun);
    if (it == c.sheets.end()) return no("rate it first");
    const GunSheet& s = it->second;
    if (w->hands == 1 && (!s.posed || s.twoHands)) return no("\"I'm after a handgun.\"");
    if (w->hands == 2 && (!s.posed || !s.twoHands)) return no("\"I wanted a long gun.\"");
    if (w->minEnergy > 0 && s.energy < w->minEnergy) return no("\"Bit light for what I need.\"");
    if (w->maxEnergy > 0 && s.energy > w->maxEnergy) return no("\"That's more gun than I want.\"");
    if (!w->ekind.empty() && s.ekind != w->ekind) return no(w->who == "stranger" ? "He looks at it, then at you. \"Plasma.\"" : "\"Not the kind I asked for.\"");
    bool wanted = !w->interest.empty() && w->interest == gun;   // the one they saw on display
    if (price > w->budget * (wanted ? 1.15 : 1.0)) return no("\"That's more than I can spend.\"");
    bool bad = c.flawed[gun] > 0 && rnd(c) * c.stock[gun] < c.flawed[gun];
    if (bad) c.flawed[gun]--;
    c.stock[gun]--;
    c.money += price; c.taxable += price;
    w->state = 1;
    if (!w->flaws.empty()) { w->badPaper = true; c.badForms++; }   // (the form still has mistakes on it: on record)
    c.reputation = std::min(100.0, c.reputation + (wanted ? 0.5 : 0.3));
    char b[200];
    std::snprintf(b, sizeof b, "Sold a %s over the counter to %s for %s.", gun.c_str(), w->name.c_str(), money(price).c_str());
    c.news.push_back(b);
    if (!w->trouble.empty()) soldToProhibited(c);   // (they shouldn't have had it)
    if (w->who == "stranger") {
        c.strangerServed = true;
        c.reputation = std::min(100.0, c.reputation + 5);
        c.news.push_back("The tall stranger paid in cash and left without a word. Word gets round: people have heard about your shop.");
    }
    return true;
}
void refuseWalkin(Career& c, int id, bool police) {
    Walkin* w = findWalkin(c, id);
    if (!w || w->state != 0) return;
    if (w->who == "stranger") { w->state = 2; c.news.push_back("The tall stranger looks round the shop once and says he'll be back."); return; }
    w->state = police ? 3 : 2;
    if (!w->trouble.empty() && police) { c.reputation = std::min(100.0, c.reputation + 2); c.news.push_back("The deputies came for " + w->name + ". The sheriff thanks you for the call."); }
    else if (w->trouble.empty() && police) { c.reputation = std::max(0.0, c.reputation - 2); c.news.push_back("You called the police on " + w->name + ", who'd done nothing wrong. Awkward."); }
    else if (w->trouble.empty()) c.reputation = std::max(0.0, c.reputation - 0.3);   // (a customer turned away for nothing)
}

bool sellSupplies(Career& c, int id, int boxes, std::string* why) {
    Walkin* w = findWalkin(c, id);
    auto no = [&](const std::string& t) { if (why) *why = t; return false; };
    if (!w || w->state != 0) return no("they've gone");
    bool ammo = w->want == "ammo";
    if (!ammo && w->want != "accessory") return no("they're not after that");
    int& stock = ammo ? c.ammo : c.accessories;
    double price = ammo ? c.ammoPrice : c.accPrice;
    if (stock <= 0) return no(ammo ? "no ammunition in stock: order some on the computer (Online store)" : "no accessories in stock: order some on the computer (Online store)");
    boxes = std::clamp(boxes, 1, std::min(stock, w->qty));
    double typical = ammo ? 24 : 45;
    if (price > typical * 2.2) return no("\"How much? I'll get it online.\"");
    stock -= boxes;
    double got = boxes * price;
    c.money += got; c.taxable += got;
    w->state = 1;
    c.reputation = std::min(100.0, c.reputation + 0.05);
    char b[200];
    std::snprintf(b, sizeof b, "Sold %s %d box%s of %s for %s.", w->name.c_str(), boxes, boxes == 1 ? "" : "es", ammo ? "ammunition" : "accessories", money(got).c_str());
    c.news.push_back(b);
    return true;
}
bool takeJob(Career& c, int id, std::string* why) {
    Walkin* w = findWalkin(c, id);
    if (!w || w->state != 0 || w->want != "cleaning") { if (why) *why = "they've gone"; return false; }
    Job jb; jb.id = c.nextId++; jb.who = w->name; jb.what = w->theirGun; jb.hours = std::max(0.25, w->jobHours); jb.pay = w->jobPay;
    c.jobs.push_back(jb);
    w->state = 1;
    char b[200];
    std::snprintf(b, sizeof b, "Took in %s's %s to clean (%.2g h, %s when it's done).", w->name.c_str(), w->theirGun.c_str(), jb.hours, money(jb.pay).c_str());
    c.news.push_back(b);
    return true;
}
std::vector<std::string> paperworkProblems(const Walkin& w) {
    std::vector<std::string> p;
    if (w.want != "gun") return p;
    for (size_t i = 0; i < w.answers.size(); i++) {
        std::string q = std::to_string(i + 9);   // (the form numbers them 9 to 17, after its own details)
        if (w.answers[i] == ' ') p.push_back("Question " + q + " is left blank. Hand the form back.");
        else if (i == 0 && w.answers[i] != 'Y') p.push_back("They say they're NOT buying it for themselves (question 9). They can't buy.");
        else if (i > 0 && w.answers[i] == 'Y') p.push_back("They answered Yes to question " + q + ". They can't buy.");
    }
    if (!w.signedForm) p.push_back("The form isn't signed. Hand it back.");
    if (w.name != w.idName) p.push_back("The name on the ID (" + w.idName + ") is not the name on the form (" + w.name + "). Don't sell.");
    if (w.dob != w.idDob) p.push_back("The date of birth on the form is not the one on the ID. Hand the form back.");
    if (w.address != w.idAddress) p.push_back("The address on the form is not the one on the ID. Hand the form back.");
    if (w.scanned && w.scan == "EXPIRED") p.push_back("The ID has run out. Don't sell.");
    if (w.scanned && w.scan == "NOT VALID") p.push_back("The scanner says the ID is NOT VALID: a fake. Don't sell.");
    if (w.checked && w.result == "DENIED") p.push_back("The check DENIED them. Don't sell.");
    if (w.checked && w.result == "DELAYED") p.push_back("The check came back DELAYED: not today.");
    return p;
}
std::string doPaperwork(Career& c, int id) {
    Walkin* w = findWalkin(c, id);
    if (!w || w->state != 0 || w->want != "gun") return "";
    // a form with mistakes they can put right goes back to them (a name that isn't theirs stays: that's for you to see)
    fixForm(c, id);
    if (!w->scanned) scanId(c, id);
    std::string nm = w->idName;
    w->typed[0] = nm.substr(nm.rfind(' ') + 1); w->typed[1] = nm.substr(0, nm.find(' ')); w->typed[2] = w->idDob; w->typed[3] = w->idNumber;
    w->step = 3;
    return submitCheck(c, id, w->typed[0], w->typed[1], w->typed[2], w->typed[3]);
}

// ---------------------------------------------------------------- stage 4: the range demonstration
bool demoResult(Career& c, int id, const std::string& gun, int hits, int shots) {
    for (auto& k : c.contracts) {
        if (k.id != id || k.state != 4) continue;
        char b[240];
        if (c.stock[gun] < k.qty) { k.verdict = "You need " + std::to_string(k.qty) + " built and in stock."; return false; }
        if (hits >= DEMO_HITS) {
            handOver(c, k, gun);
            std::snprintf(b, sizeof b, " The demonstration went well: %d hits in %d rounds.", hits, shots);
            k.verdict += b;
            c.reputation = std::min(100.0, c.reputation + 2);
            return true;
        }
        k.state = 4;
        std::snprintf(b, sizeof b, "The demonstration fell short: %d hits in %d rounds (they want %d). You can try again before the deadline.", hits, shots, DEMO_HITS);
        k.verdict = b;
        c.reputation = std::max(0.0, c.reputation - 1);
        return false;
    }
    return false;
}
void addStranger(Career& c) {
    Walkin w = stranger(c);
    w.prop = c.here;
    c.walkins.insert(c.walkins.begin(), w);
    c.strangerVisits++;
}
}  // namespace career
