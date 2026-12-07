// Gunsmith3D - action kits (see kits.hpp).
#include <algorithm>
#include "kits.hpp"
#include "solver.hpp"
#include <cstdlib>
#include "carve.hpp"
#include "scale.hpp"
#include "mounts.hpp"
#include <cmath>
#include <map>
#include <set>

const std::vector<KitInfo>& actionKits() {
    static const std::vector<KitInfo> k = {
        {"blowback", "blowback", "Straight blowback (pistol)", "The slide's weight and its spring hold the breech shut. Simplest of all; for small pistol rounds."},
        {"tilting", "tilting", "Tilting barrel, Browning cam lock (pistol)", "Barrel and slide locked together, then a cam drops the barrel's back to unlock. Most service pistols."},
        {"gaspistol", "gaspistol", "Gas-operated, locked slide (pistol)", "A latch holds the slide shut; gas from the barrel pushes a rod that frees and drives it."},
        {"longrecoil", "longrecoil", "Long recoil", "Barrel and bolt recoil the whole way together; the barrel returns first, the bolt follows."},
        {"boltaction", "boltaction", "Turn bolt, magazine fed (rifle)", "A bolt you lift, pull, push and turn down; locking lugs at the front, cocks on closing."},
        {"single", "single", "Turn bolt, single shot (rifle)", "The same bolt with no magazine: load each round by hand."},
        {"pump", "pump", "Pump action with tube magazine", "Slide the fore-end back and forward: an action bar works the bolt, a lifter raises each round from the tube."},
        {"pumpshotgun", "pumpshotgun", "Pump action, shotgun", "The pump action sized for 12-gauge shells."},
        {"revolver", "revolver", "Double-action revolver", "A turning cylinder of chambers lines each one up with the barrel; the trigger turns it and drops the hammer."},
        {"derringer", "derringer", "Break-open, two barrels", "Barrels hinged at the front that tip up to load; fires one barrel per pull."},
        {"belted", "belted", "Belt-fed blowback", "The blowback slide also works a pawl that pulls a belt of rounds through."},
    };
    return k;
}

Design kitDesign(const std::string& key) {
    for (auto& k : actionKits()) if (key == k.key) return loadPreset(k.preset);
    return Design();
}

void translateDesign(Design& d, double dx, double dy) {
    auto mv = [&](V2& p) { p.x += dx; p.y += dy; };
    mv(d.sights.rear); mv(d.sights.front);
    for (auto& pl : d.mirrorPlanes) { if (pl.axis == 0) pl.at += dx; else if (pl.axis == 1) pl.at += dy; }
    for (auto& b : d.bodies) {
        for (auto& p : b.pts) mv(p);
        for (auto& p : b.roundPath) mv(p);
        if (b.swing.on) mv(b.swing.at);
        for (auto& p : b.depthRef) mv(p);
        for (auto& p : b.meshRef) mv(p);
        for (auto& p : b.markRef) mv(p);
        if (b.gen.on) { mv(b.gen.top); for (auto& p : b.gen.pts0) mv(p); }
        if (b.ctrl != "none") mv(b.ctrlPt);
        mv(b.mirrorA); mv(b.mirrorB);
        carve::moveCarves(b, dx, dy);
        mounts::moveMounts(b, dx, dy);
        for (auto& m : b.marks) for (auto& p : m.pts) { p.x += dx; p.y += dy; }
        for (auto& v : b.mesh.v) { v.x += dx; v.y += dy; }
    }
    for (auto& j : d.joints) { mv(j.p); mv(j.pa); mv(j.pb); for (auto& q : j.path) mv(q); }
    auto& br = d.breech;
    mv(br.face); mv(br.muzzle); mv(br.strikerTip);
    for (auto& c : br.more) { mv(c.face); mv(c.muzzle); }
    for (HandHold* h : {&d.pose.firing, &d.pose.support, &d.pose.butt}) mv(h->at);
    for (auto& [slot, a] : d.anims) for (auto& k : a.keys) { mv(k.firing.at); mv(k.support.at); }
}

int insertKit(Design& D, const Design& kitIn, V2 at) {
    if (kitIn.bodies.empty()) return -1;
    Design kit = kitIn;
    V2 from = kit.breech.on && kit.breech.hasFace ? kit.breech.face : V2{0, 0};
    translateDesign(kit, at.x - from.x, at.y - from.y);
    // new names: the kit's ids, made unique against the gun's (a second kit gets _2, _3...)
    std::set<std::string> ids, names;
    for (auto& b : D.bodies) { ids.insert(b.id); names.insert(b.name); }
    std::map<std::string, std::string> nid;
    for (auto& b : kit.bodies) {
        std::string id = b.id;
        for (int n = 2; ids.count(id); n++) id = b.id + "_" + std::to_string(n);
        ids.insert(id); nid[b.id] = id;
    }
    auto ren = [&](std::string& s) { auto it = nid.find(s); if (it != nid.end()) s = it->second; };
    std::map<std::string, std::string> tag;   // weld and mirror tags: the kit's own, kept apart from the gun's
    std::string pre = "kit" + std::to_string(D.bodies.size()) + "-";
    auto retag = [&](std::string& t) { if (t.empty()) return; if (!tag.count(t)) tag[t] = pre + t; t = tag[t]; };
    int first = (int)D.bodies.size();
    bool hasFcg = std::any_of(D.bodies.begin(), D.bodies.end(), [](const BodyDef& x) { return x.fcg; });
    for (auto b : kit.bodies) {
        b.edLayer = -1;              // (into the layer you're working in)
        if (hasFcg) b.fcg = false;   // (one fire control group per gun: the gun's own stays)
        ren(b.id); ren(b.feedPawl); ren(b.rail.base);
        retag(b.weld); retag(b.mirror);
        std::string base = b.name;
        for (int n = 2; names.count(b.name); n++) b.name = base + " (" + std::to_string(n) + ")";
        names.insert(b.name);
        D.bodies.push_back(b);
    }
    for (auto j : kit.joints) { ren(j.a); ren(j.b); ren(j.guide); ren(j.rel); for (auto& m : j.more) ren(m); D.joints.push_back(j); }
    BreechDef br = kit.breech;
    ren(br.breech); ren(br.chamber); ren(br.striker);
    for (auto& c : br.more) { ren(c.breech); ren(c.chamber); }
    for (auto& g : br.gas) ren(g.piston);
    ren(br.cylinder.indexBy);
    D.breech = br;
    if (!kit.fcgRequired) D.fcgRequired = false;   // (a kit from an older example fires as it comes, with its built-in fire control)
    if (!D.pose.firing.on) {   // a gun with no hands yet: hold it the way the kit's example is held
        Pose P = kit.pose;
        for (HandHold* h : {&P.firing, &P.support, &P.butt}) ren(h->part);
        D.pose = P;
    }
    return first;
}

bool untouchedBlank(const Design& D) {
    Design blank = loadPreset("blank");
    if (D.bodies.size() != 1 || !D.joints.empty() || D.breech.on || blank.bodies.size() != 1) return false;
    const auto &a = D.bodies[0], &b = blank.bodies[0];
    if (a.id != b.id || a.pts.size() != b.pts.size()) return false;
    for (size_t i = 0; i < a.pts.size(); i++) if (std::fabs(a.pts[i].x - b.pts[i].x) > 1e-6 || std::fabs(a.pts[i].y - b.pts[i].y) > 1e-6) return false;
    return true;
}

double kitScale(const Design& kit, const Cartridge& c) {
    double a = kit.breech.cart.oal, b = c.oal;
    return a > 1 && b > 1 ? b / a : 1;
}
double kitSpringScale(const Design& kit, const Cartridge& c) {
    // The recoiling parts scale in weight by s^3; the push (impulse) changes by I'/I, so they set off with energy
    // (I'/I)^2 / s^3 times the old, over a travel s times longer: a spring that soaks it up in the same share of its
    // travel is (I'/I)^2 / s^5 as stiff.
    double s = kitScale(kit, c), i0 = kit.breech.cart.impulse(), i1 = c.impulse();
    if (i0 <= 0 || i1 <= 0) return 1;
    double r = i1 / i0;
    // ...but never weaker than the small parts' springs (k x s): on the way back it has to strip the next round from
    // the magazine and push the scaled parts home, and those forces grow as s^2 (measured: a blowback slide scaled 1.3x
    // with the energy rule alone stopped 2 mm short of closing)
    return std::max(s, r * r / std::pow(s, 5));
}
double kitAcrossScale(const Design& kit, const Cartridge& c) {   // 0: the same as along
    int mode = 2; if (const char* e = std::getenv("GUNSMITH_KITACROSS")) mode = std::atoi(e);   // (measured best: 2, the bigger of the two)
    double s = kitScale(kit, c), h0 = kit.breech.cart.headDia(), h1 = c.headDia();
    if (mode == 0 || h0 <= 0 || h1 <= 0) return 0;
    double hr = h1 / h0;
    return mode == 1 ? hr : std::max(s, hr);
}
double kitAcrossOr(const Design& kit, const Cartridge& c, double s) { double a = kitAcrossScale(kit, c); return a > 0 ? a : s; }
double kitSmallSpringPow() { if (const char* e = std::getenv("GUNSMITH_KITSMALL")) return std::atof(e); return 0.5; }   // (measured: 1 jams strikers and trigger bars scaled up)
double kitMagBack() { if (const char* e = std::getenv("GUNSMITH_KITBACK")) return std::atof(e); return 0.75; }   // mm, at the kit's own size
Design fitKitTo(const Design& kitIn, const Cartridge& c, double springK) {
    Design d = kitIn;
    double s = kitScale(d, c), ks = kitSpringScale(d, c) * springK;
    V2 at = d.breech.on && d.breech.hasFace ? d.breech.face : V2{0, 0};
    std::vector<bool> fitted(d.bodies.size(), false);
    std::vector<int> all;
    for (size_t i = 0; i < d.bodies.size(); i++) { all.push_back((int)i); fitted[i] = d.bodies[i].magazine && d.bodies[i].gen.on && !d.bodies[i].gen.byHand; }
    // A fitted magazine is refitted round the new round. Its top goes where the old one's went (scaled), but moved along
    // the bore so the new round's FRONT sits where the old round's front did, and a little back from it: measured on the
    // turn-bolt kit with 7.62x39, a round whose nose sits 0.75 mm further forward than the original's stops feeding,
    // while anywhere from there to 1.5 mm back feeds every time.
    V2 u{1, 0};
    if (d.breech.on && d.breech.hasMuzzle) { double dx = d.breech.muzzle.x - at.x, dy = d.breech.muzzle.y - at.y, l = std::hypot(dx, dy); if (l > 1) u = {dx / l, dy / l}; }
    const double oal0 = d.breech.cart.oal, back = kitMagBack() * s;
    std::vector<V2> tops(d.bodies.size());
    for (size_t i = 0; i < d.bodies.size(); i++) {
        double along = (oal0 * s - c.oal) / 2 - back;
        tops[i] = {at.x + (d.bodies[i].gen.top.x - at.x) * s + u.x * along, at.y + (d.bodies[i].gen.top.y - at.y) * kitAcrossOr(d, c, s) + u.y * along};
    }
    // along the bore by the round's length; up and across by its thickness when the new round is relatively fatter
    // (measured: the turn-bolt kit fitted to 7.62x39 by length alone was 2% smaller while the case is 18% fatter, and
    // the extracted case jammed in the receiver after 12 mm)
    double hr = kitAcrossScale(d, c), sy = s, sz = s;
    if (hr > 0) { sy = hr; sz = hr; }
    scaleParts(d, all, at, s, sy, sz);
    // which springs take the recoil: between the breech's assembly (it and the parts welded to it) and the frame or the
    // barrel. The rest (strikers, sears, triggers, catches) only move their own small parts: they're kept moving them as
    // fast as before (k x s: the part weighs s^3 more, the spring is compressed s times further)
    std::map<std::string, std::string> weldOf;
    for (auto& b : d.bodies) weldOf[b.id] = b.weld.empty() ? b.id : b.weld;
    for (auto& j : d.joints) if (j.type == "weld") { std::string ta = weldOf[j.a], tb = weldOf[j.b]; for (auto& [id, t] : weldOf) if (t == tb) t = ta; }
    auto group = [&](const std::string& id) { auto it = weldOf.find(id); return it == weldOf.end() ? id : it->second; };
    auto fixedPart = [&](const std::string& id) { if (id == "world") return true; int i = d.bodyIndex(id); return i >= 0 && d.bodies[i].fixed; };
    std::string bg = group(d.breech.breech), cg = group(d.breech.chamber);
    // only a gun whose breech a spring closes has recoil springs; a bolt or pump worked by hand doesn't (measured: the
    // turn-bolt kit's springs made 2.7x stiffer for 7.62x39's kick left its bolt opening 12 mm instead of 77)
    bool sprung = false;
    if (auto S0 = sim::build(kitIn)) sprung = S0->breechSprung;
    for (auto& j : d.joints) {
        if (j.type == "spring") {
            std::string ga = group(j.a), gb = group(j.b);
            bool recoil = sprung && ((ga == bg && (fixedPart(j.b) || gb == cg) && gb != bg) || (gb == bg && (fixedPart(j.a) || ga == cg) && ga != bg)
                       || (cg != bg && ((ga == cg && fixedPart(j.b)) || (gb == cg && fixedPart(j.a)))));   // (a recoiling barrel's own spring)
            j.coilDia *= s; j.wire *= s;
            if (recoil) { j.rest *= s; j.preload *= s; j.k *= ks; }
            else {   // a small part's spring: squeezed the same millimetres as before (so it pushes s times harder, not s^2):
                     // measured, a trigger bar's spring scaled the full s^2 pressed the bar so hard it caught on the sear
                double len0 = std::hypot(j.pb.x - j.pa.x, j.pb.y - j.pa.y) / s;   // (the anchors are already scaled)
                double m = std::pow(s, kitSmallSpringPow());   // how much harder it pushes at rest
                if (j.kind != "leaf" && j.rest > 0) j.rest = len0 * s + (j.rest - len0) * m / s;
                else if (j.kind == "leaf") j.preload *= m / s;
                j.k *= s;
            }
        }
        if (j.type == "latch") { j.catchAt *= s; j.releaseAt *= s; }
        if (j.type == "magwell") j.releaseAt *= s;
        if (j.type == "cam") for (auto& t : j.table) t.x *= s;
        j.pinDia *= s; j.pinLen *= s; j.rodDia *= s; j.rodLen *= s;
    }
    for (auto& b : d.bodies) if (b.ctrl != "none") b.ctrlForce *= s * s;   // (a finger on parts whose springs are s^2 as strong)
    auto& br = d.breech;
    br.feed *= s; br.cockAt *= s; br.holdAt *= s;
    for (auto& g : br.gas) { g.at *= s; g.stroke *= s; g.pistonDia *= s; g.portDia *= s; }
    if (br.cylinder.on && br.cylinder.stroke > 0) {
        int bi = d.bodyIndex(br.cylinder.indexBy);
        bool pinned = false;
        for (auto& j : d.joints) if (j.type == "pin" && j.a == br.cylinder.indexBy) pinned = true;
        if (bi >= 0 && !pinned) br.cylinder.stroke *= s;   // (a stroke in mm; degrees stay degrees)
    }
    br.cart = c;
    applyCartridge(br);
    for (size_t i = 0; i < d.bodies.size(); i++)
        if (fitted[i]) {   // a fitted magazine: refitted to the new round, its top where the old one's went
            auto& b = d.bodies[i];
            b.gen.byHand = false; b.gen.top = tops[i]; b.gen.pts0.clear(); b.roundPath.clear();
            generateMagazine(d, (int)i);
        }
    for (auto& b : d.bodies) if (b.barrel.on) b.barrel.cart = c;
    return d;
}
