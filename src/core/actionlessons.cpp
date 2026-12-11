// Working actions built step by step on the blank frame: see actionlessons.hpp.
#include "actionlessons.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace actlessons {
namespace {
const double lessons_BORE = 30, lessons_FACE = 120;   // the bore's height and the breech face (the blank frame's bar is y 40..60, x 0..220)

bool rifle(const std::string& a) { return a == "boltaction" || a == "gasrotating"; }
double muzzleX(const std::string& a) { return rifle(a) ? 420 : 330; }
double travel(const std::string& a) { return a == "longrecoil" ? 62 : rifle(a) ? 65 : 50; }

std::vector<V2> rect(double x0, double y0, double x1, double y1) { return {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}}; }
std::string freshId(const Design& d, const std::string& base) {
    if (d.bodyIndex(base) < 0) return base;
    for (int n = 2;; n++) { std::string id = base + "_" + std::to_string(n); if (d.bodyIndex(id) < 0) return id; }
}
BodyDef& addPart(Design& d, const std::string& id, const std::string& name, std::vector<V2> pts, bool fixed, double thick,
                 const char* color, double mass = 0) {
    BodyDef b;
    b.id = freshId(d, id); b.name = name; b.fixed = fixed; b.layer = "ABC"; b.thick = thick; b.color = color; b.pts = pts;
    b.rad.assign(pts.size(), 0.0); b.bulge.assign(pts.size(), 0.0);
    b.mass = mass; b.edLayer = -1;
    d.bodies.push_back(b);
    return d.bodies.back();
}
int named(const Design& d, std::initializer_list<const char*> names) {
    for (const char* n : names) for (int i = 0; i < (int)d.bodies.size(); i++) if (d.bodies[i].name == n) return i;
    return -1;
}
int frameOf(const Design& d) {
    int i = d.bodyIndex("frame");
    if (i >= 0) return i;
    for (int k = 0; k < (int)d.bodies.size(); k++) if (d.bodies[k].fixed && !d.bodies[k].magazine) return k;
    return -1;
}
std::string frameId(const Design& d) { int f = frameOf(d); return f >= 0 ? d.bodies[f].id : "world"; }
int carrierOf(const Design& d) {   // a straight pull's bolt body (the gas-operated rotating bolt's carrier)
    int b = boltOf(d);
    if (b < 0) return -1;
    for (int i = 0; i < (int)d.bodies.size(); i++)
        if (i != b && !d.bodies[i].fixed && d.bodies[i].name == "Bolt body") return i;
    return -1;
}
bool hasJoint(const Design& d, const std::string& type, const std::string& a, const std::string& b = "") {
    for (auto& j : d.joints) if (j.type == type && j.a == a && (b.empty() || j.b == b)) return true;
    return false;
}
struct Box { double x0 = 1e9, y0 = 1e9, x1 = -1e9, y1 = -1e9; };
Box boxOf(const BodyDef& b) { Box r; for (auto& p : b.pts) { r.x0 = std::min(r.x0, p.x); r.y0 = std::min(r.y0, p.y); r.x1 = std::max(r.x1, p.x); r.y1 = std::max(r.y1, p.y); } return r; }
JointDef track(const std::string& a, const std::string& b, V2 at, double back) {
    JointDef j; j.type = "track"; j.a = a; j.b = b; j.p = at; j.path = {{at.x - back, at.y}, at}; j.lockRot = true;
    return j;
}
JointDef coil(const std::string& a, const std::string& b, V2 pa, V2 pb, double rest, double k, double dia = 8) {
    JointDef j; j.type = "spring"; j.kind = "coil"; j.a = a; j.b = b; j.pa = pa; j.pb = pb; j.rest = rest; j.k = k;
    j.coilDia = dia; j.wire = dia / 8; j.turns = 14;
    return j;
}
}  // namespace

const std::vector<ActionLesson>& actionLessons() {
    static const std::vector<ActionLesson> L = {
        {"blowback", "Blowback", {"barrel", "bolt", "track", "spring", "breech"}},
        {"shortrecoil", "Short recoil", {"barrel", "bolt", "track", "spring", "breech", "barrelmove", "cam", "lug"}},
        {"longrecoil", "Long recoil", {"barrel", "bolt", "track", "spring", "breech", "barrelmove", "boltturn", "cam", "catch"}},
        {"boltaction", "Bolt action", {"barrel", "bolt", "track", "breech", "turnbolt"}},
        {"gas", "Gas operated", {"barrel", "bolt", "track", "spring", "breech", "oprod", "lock", "port"}},
        {"gasrotating", "Gas, rotating bolt", {"barrel", "bolt", "track", "breech", "straightpull", "spring", "port"}},
    };
    return L;
}

int barrelOf(const Design& d) {
    int i = named(d, {"Barrel"});
    if (i >= 0) return i;
    for (int k = 0; k < (int)d.bodies.size(); k++) if (d.bodies[k].barrel.on) return k;
    int f = frameOf(d), best = -1;
    double bw = 0;
    for (int k = 0; k < (int)d.bodies.size(); k++) {
        if (k == f || d.bodies[k].magazine) continue;
        Box b = boxOf(d.bodies[k]);
        if (b.x1 - b.x0 > bw && b.x1 - b.x0 > 3 * (b.y1 - b.y0)) { bw = b.x1 - b.x0; best = k; }
    }
    return best;
}
int boltOf(const Design& d) {
    int i = named(d, {"Bolt", "Slide", "Bolt head"});
    if (i >= 0) return i;
    int br = barrelOf(d);
    for (int k = (int)d.bodies.size() - 1; k >= 0; k--)
        if (k != br && !d.bodies[k].fixed && !d.bodies[k].magazine && d.bodies[k].name != "Bolt body" && d.bodies[k].name != "Operating rod") return k;
    return -1;
}


// ================================================================ whole guns for beginners (0.10.19)
// Each one starts from the blank frame and the Barrel tool's barrel lying on it; every other part is placed from that
// barrel's breech end and bore, and from its cartridge, so a player who drew the barrel somewhere else still gets parts
// that fit it. Feeding is real (physicalFeed): the bolt strips the top round off the fitted magazine's lips.
namespace {
bool rifleGun(const std::string& a) { return a == "rifle"; }
int gunBarrel(const Design& d) { for (int k = 0; k < (int)d.bodies.size(); k++) if (d.bodies[k].barrel.on) return k; return -1; }
int gunMag(const Design& d) { for (int k = 0; k < (int)d.bodies.size(); k++) if (d.bodies[k].magazine) return k; return -1; }
int gunBolt(const Design& d) {
    for (int k = 0; k < (int)d.bodies.size(); k++) if (d.bodies[k].bolt) return k;
    int i = named(d, {"Bolt", "Slide"});
    if (i >= 0) return i;
    for (int k = 0; k < (int)d.bodies.size(); k++)
        if (!d.bodies[k].fixed && !d.bodies[k].magazine && !d.bodies[k].barrel.on && d.bodies[k].name != "Bolt handle") return k;
    return -1;
}
struct GunGeo {
    bool ok = false;
    Cartridge cart;
    double face = 0, bore = 0, muzzle = 0, oal = 0, dia = 0;
    double lipsHead = 0, lipsY = 0;   // the top round in the magazine: its head's x, its middle's y
    double under = 0;                 // the bolt's underside: it rides over the top round and strips it by the rim
    double travel = 0;                // how far the bolt goes back: past the top round's rim, and the case onto the ejector
    V2 magTop;                        // the fitted magazine's top middle (its lips)
};
GunGeo geoOf(const Design& d, const std::string& a) {
    GunGeo g;
    int bi = gunBarrel(d);
    if (bi < 0) return g;
    V2 r, m;
    if (!barrelEnds(d.bodies[bi], r, m)) return g;
    g.cart = d.bodies[bi].barrel.cart;
    g.face = r.x; g.bore = r.y; g.muzzle = m.x; g.oal = g.cart.oal; g.dia = g.cart.headDia() * 1.02;
    if (rifleGun(a)) {
        // a round bolt 11 mm across; the top round's rim reaches 2 mm up its face; the round's nose stays behind the
        // feed ramp (14 mm), 18 mm behind the chamber, so it's let go of before it gets there and climbs the ramp
        // a bolt whose underside is 2.5 mm below the bore (above the case rim's bottom, so the ejector under it can
        // reach the rim); the top round's rim reaches 2 mm up its face; the round's nose stays behind the feed ramp
        // (14 mm), 18 mm behind the chamber, so it's let go of before it gets there and climbs the ramp
        g.under = g.bore + 2.5;
        g.lipsY = g.under + g.dia / 2 - 2;
        g.lipsHead = g.face - g.oal - 18;
        g.travel = g.face - g.lipsHead + 6;
    } else {
        // a block whose underside is 1 mm below the bore; the top round lies 3 mm under the bore, 2 mm behind the chamber
        g.under = g.bore + 1;
        g.lipsY = g.bore + 3;
        g.lipsHead = g.face - g.oal - 2;
        g.travel = g.face - g.lipsHead + 6;
    }
    g.magTop = {g.lipsHead + g.oal / 2, g.lipsY - (3 + g.dia / 2)};
    g.ok = true;
    return g;
}
bool hasCut(const BodyDef& b, const std::string& name) { for (auto& c : b.carves) if (c.name == name) return true; return false; }
}  // namespace

const std::vector<ActionLesson>& gunLessons() {
    static const std::vector<ActionLesson> L = {
        {"pistol", "Your first pistol", {"barrel", "bolt", "track", "spring", "mark", "feeding", "fcg", "magazine", "well", "ejector", "grip"}},
        {"rifle", "Your first rifle", {"barrel", "cartridge", "bolt", "track", "mark", "turnbolt", "feeding", "fcg", "magazine", "lips", "well", "ramp", "ejector", "stock"}},
    };
    return L;
}
bool isGunLesson(const std::string& key) { for (auto& L : gunLessons()) if (key == L.key) return true; return false; }

static std::string buildGun(Design& d, const std::string& a, const std::string& stage) {
    const std::string F = frameId(d);
    const bool rifle = rifleGun(a);
    if (stage == "barrel") {
        if (gunBarrel(d) >= 0) return "";
        // the round the Barrel tool starts with (a rifle's is changed in the next step, as the player does it)
        Cartridge c = d.breech.on ? d.breech.cart : cartridgePresets()[0];
        int f = frameOf(d);
        Box fb = f >= 0 ? boxOf(d.bodies[f]) : Box{0, 40, 220, 60};
        double rear = rifle ? fb.x1 - 330 + 40 : fb.x0 + 110, muz = rifle ? fb.x1 + 230 : fb.x1;
        if (rifle) rear = fb.x0 + 150;
        BodyDef b = makeBarrelPart({rear, 0}, {muz, 0}, c, BK_RIFLED);
        Box bb = boxOf(b);
        for (auto& p : b.pts) p.y += fb.y0 - bb.y1;   // resting on the frame's top
        b.id = freshId(d, "barrel"); b.name = "Barrel"; b.nameAuto = true; b.edLayer = -1;
        d.bodies.push_back(b);
        syncBarrels(d);
        return "";
    }
    if (stage == "cartridge") {   // (rifle) a rifle round in the barrel's chamber
        int bi = gunBarrel(d);
        if (bi < 0) return "Draw the barrel first (the Barrel tool).";
        BodyDef& b = d.bodies[bi];
        if (b.barrel.cart.oal >= 45) return "";
        BarrelDef before = b.barrel;
        for (auto& k : cartridgePresets()) if (k.name == "5.56x45mm") b.barrel.cart = k;
        refitBarrel(b, before);
        syncBarrels(d);
        return "";
    }
    GunGeo g = geoOf(d, a);
    if (!g.ok) return "Draw the barrel first (the Barrel tool).";
    int bo = gunBolt(d), ba = gunBarrel(d);
    if (stage == "bolt") {
        if (bo >= 0) return "";
        if (rifle) {
            BodyDef& b = addPart(d, "bolt", "Bolt", rect(g.face - 110, g.bore - 5.5, g.face, g.under), false, 11, "#3f7fe0", 180);
            b.rad = {2, 0.5, 0.5, 2};
        } else {
            addPart(d, "bolt", "Slide", rect(g.face - 62, g.bore - 11, g.face, g.under), false, 18, "#3f7fe0", 560);
        }
        return "";
    }
    if (stage == "track") {
        if (bo < 0) return "Make the bolt first.";
        if (hasJoint(d, "track", d.bodies[bo].id)) return "";
        Box b = boxOf(d.bodies[bo]);
        d.joints.push_back(track(d.bodies[bo].id, F, {(b.x0 + b.x1) / 2, g.bore}, g.travel));
        return "";
    }
    if (stage == "spring") {
        if (bo < 0) return "Make the slide first.";
        if (hasJoint(d, "spring", d.bodies[bo].id, F)) return "";
        Box b = boxOf(d.bodies[bo]);
        d.joints.push_back(coil(d.bodies[bo].id, F, {b.x0, g.bore - 4}, {b.x0 - g.travel - 30, g.bore - 4}, g.travel + 60, 0.8));
        return "";
    }
    if (stage == "mark") {   // the Bolt tick: this part closes the breech
        if (bo < 0 || ba < 0) return "Make the barrel and the bolt first.";
        for (auto& b : d.bodies) b.bolt = false;
        d.bodies[bo].bolt = true;
        BreechDef& br = d.breech;
        if (!br.on) { br = BreechDef(); br.on = true; }
        br.breech = d.bodies[bo].id;
        syncBarrels(d);
        return "";
    }
    if (stage == "feeding") {   // Feeds from: Magazine, Feeding: Realistic
        BreechDef& br = d.breech;
        if (!br.on) return "Draw the barrel first (the Barrel tool).";
        br.feedMode = "magazine"; br.physicalFeed = true; br.loaded = true;
        return "";
    }
    if (stage == "turnbolt") {
        if (bo < 0) return "Make the bolt first.";
        if (d.bodies[bo].rollOn) return "";
        return makeTurnBolt(d, bo);
    }
    if (stage == "fcg") {
        for (auto& b : d.bodies) if (b.fcg) return "";
        int f = frameOf(d);
        if (f < 0) return "There's no frame to carry it.";
        d.bodies[f].fcg = true;
        d.breech.ignition = "button";
        return "";
    }
    if (stage == "magazine") {
        if (gunMag(d) >= 0) return "";
        double w = g.oal + 6;
        BodyDef& m = addPart(d, "mag", "Magazine", rect(g.magTop.x - w / 2, g.magTop.y, g.magTop.x + w / 2, g.magTop.y + 80), false, 12, "#3d434f");
        m.magazine = true; m.magFixed = rifle; m.fixed = rifle; m.ghost = true; m.magCap = rifle ? 5 : 10;
        m.layer = "none";   // (as the Magazine tab makes it)
        if (rifle) m.clip = "stripper";   // (0.10.20) as a built-in box is made: loaded with stripper clips
        if (!rifle) {
            JointDef j; j.type = "magwell"; j.a = m.id; j.b = F; j.p = {g.magTop.x, g.magTop.y + 10}; j.path = {j.p, {j.p.x, j.p.y + 110}};
            d.joints.push_back(j);
        }
        generateMagazine(d, (int)d.bodies.size() - 1);
        int mi = gunMag(d);
        d.breech.rounds = d.bodies[mi].magCap;
        return "";
    }
    int mi = gunMag(d);
    if (stage == "lips") {   // (rifle) a long round let go early, so it can climb the feed ramp
        if (mi < 0) return "Make the magazine first.";
        if (d.bodies[mi].lipRelease > 0.2) d.bodies[mi].lipRelease = 0.15;
        return "";
    }
    if (stage == "well") {   // a way through the frame for the magazine: a hole cut right through it
        int f = frameOf(d);
        if (f < 0 || mi < 0) return "Make the magazine first.";
        if (hasCut(d.bodies[f], "Magazine well")) return "";
        Box mb = boxOf(d.bodies[mi]), fb = boxOf(d.bodies[f]);
        CarveDef c; c.shape = "rect"; c.name = "Magazine well";
        c.at = {(mb.x0 + mb.x1) / 2, (fb.y0 + fb.y1) / 2}; c.dx = 0; c.dy = 0; c.dz = -1;
        c.w = mb.x1 - mb.x0 + 3; c.h = fb.y1 - fb.y0 + 4; c.depth = 0;
        d.bodies[f].carves.push_back(c);
        return "";
    }
    if (stage == "ramp") {   // (rifle) a slope under the chamber's mouth: the bullet's nose climbs it into the chamber
        if (named(d, {"Feed ramp"}) >= 0) return "";
        double R = 14;
        addPart(d, "ramp", "Feed ramp", {{g.face - R, g.bore + 9}, {g.face, g.bore + g.dia / 2 + 0.3}, {g.face, g.bore + 14}, {g.face - R, g.bore + 14}},
                true, 6, "#c9ccd2");
        return "";
    }
    if (stage == "ejector") {   // a fin the case's rim hits as the bolt runs back: it flips the case out
        if (named(d, {"Ejector"}) >= 0) return "";
        double x1 = g.lipsHead - 1.5;   // just behind the top round's rim
        BodyDef& e = addPart(d, "ejector", "Ejector", rect(x1 - 4, g.under + 0.3, x1, g.under + 6), true, 3, "#3f4654");
        e.z = -3;
        return "";
    }
    if (stage == "grip" || stage == "stock") {
        if (named(d, {"Grip", "Stock"}) >= 0) return "";
        int f = frameOf(d);
        Box fb = f >= 0 ? boxOf(d.bodies[f]) : Box{0, 40, 220, 60};
        if (stage == "grip") {
            double back = mi >= 0 ? boxOf(d.bodies[mi]).x0 - 4 : g.face - 60;
            BodyDef& gp = addPart(d, "grip", "Grip", {{back - 34, fb.y1}, {back, fb.y1}, {back - 12, fb.y1 + 80}, {back - 42, fb.y1 + 80}}, true, 28, "#2b2f36");
            gp.rad = {0, 0, 6, 6};
            gp.material = "polymer";
        } else {
            BodyDef& st = addPart(d, "stock", "Stock", {{fb.x0, fb.y0 + 2}, {fb.x0 - 260, fb.y0 + 14}, {fb.x0 - 260, fb.y1 + 70}, {fb.x0 - 230, fb.y1 + 70},
                                                       {fb.x0 - 90, fb.y1 + 10}, {fb.x0, fb.y1}}, true, 34, "#7a5232");
            st.rad = {0, 4, 6, 6, 20, 0};
            st.material = "wood";
            st.layer = "none";
        }
        return "";
    }
    return "Unknown step.";
}
static bool doneGun(const Design& d, const std::string& a, const std::string& stage) {
    int bo = gunBolt(d), ba = gunBarrel(d), mi = gunMag(d);
    auto joined = [&](const std::string& type, int i) {
        if (i < 0) return false;
        for (auto& j : d.joints) if (j.type == type) for (auto& p : jointParts(j)) if (p == d.bodies[i].id) return true;
        return false;
    };
    if (stage == "barrel") return ba >= 0;
    if (stage == "bolt") return bo >= 0;
    if (stage == "track") return joined("track", bo);
    if (stage == "spring") return joined("spring", bo);
    if (stage == "mark") return bo >= 0 && d.bodies[bo].bolt && d.breech.on && d.breech.breech == d.bodies[bo].id;
    if (stage == "feeding") return d.breech.on && d.breech.physicalFeed && d.breech.feedMode == "magazine";
    if (stage == "turnbolt") return bo >= 0 && d.bodies[bo].rollOn;
    if (stage == "cartridge") return ba >= 0 && d.bodies[ba].barrel.cart.oal >= 45;
    if (stage == "lips") return mi >= 0 && d.bodies[mi].lipRelease <= 0.2;
    if (stage == "fcg") { for (auto& b : d.bodies) if (b.fcg) return true; return false; }
    if (stage == "magazine") return mi >= 0 && (rifleGun(a) ? d.bodies[mi].magFixed : joined("magwell", mi));
    if (stage == "well") { int f = frameOf(d); return f >= 0 && !d.bodies[f].carves.empty(); }
    // (the parts the player draws are found by where they are and how big, whatever they're called)
    auto smallFixed = [&](auto&& where) {
        int f = frameOf(d);
        for (int k = 0; k < (int)d.bodies.size(); k++) {
            const BodyDef& b = d.bodies[k];
            if (k == f || !b.fixed || b.magazine || b.barrel.on) continue;
            Box bb = boxOf(b);
            if (bb.x1 - bb.x0 < 30 && bb.y1 - bb.y0 < 20 && where(bb)) return true;
        }
        return false;
    };
    GunGeo g = geoOf(d, a);
    if (stage == "ramp")   // under the chamber's mouth, its front at the barrel's back end
        return g.ok && smallFixed([&](const Box& b) { return b.x1 > g.face - 3 && b.x1 < g.face + 3 && b.y0 > g.bore + 2 && b.y0 < g.bore + 12; });
    if (stage == "ejector")   // under the bolt's way, well behind the chamber
        return g.ok && smallFixed([&](const Box& b) { return b.x1 < g.face - 10 && b.y0 > g.bore - 2 && b.y0 < g.bore + 12; });
    if (stage == "grip" || stage == "stock") {
        int f = frameOf(d);
        Box fb = f >= 0 ? boxOf(d.bodies[f]) : Box{0, 40, 220, 60};
        for (int k = 0; k < (int)d.bodies.size(); k++) {   // a fixed part reaching well below or behind the frame
            const BodyDef& b = d.bodies[k];
            if (k == f || !b.fixed || b.magazine) continue;
            Box bb = boxOf(b);
            if (stage == "grip" ? bb.y1 > fb.y1 + 30 : bb.x0 < fb.x0 - 60) return true;
        }
        return false;
    }
    return false;
}

std::string build(Design& d, const std::string& a, const std::string& stage) {
    if (isGunLesson(a)) return buildGun(d, a, stage);
    const std::string F = frameId(d);
    // the bore: along the barrel's middle from its back end (the player's own barrel, wherever it was drawn)
    double FACE = lessons_FACE, BORE = lessons_BORE;
    if (int bi = barrelOf(d); bi >= 0 && stage != "barrel") { Box bb = boxOf(d.bodies[bi]); FACE = bb.x0; BORE = (bb.y0 + bb.y1) / 2; }
    const bool recoil = a == "shortrecoil" || a == "longrecoil";
    if (stage == "barrel") {
        if (barrelOf(d) >= 0) return "";
        addPart(d, "barrel", "Barrel", rect(FACE, BORE - 8, muzzleX(a), BORE + 8), true, 16, "#c9ccd2");
        return "";
    }
    if (stage == "bolt") {
        if (boltOf(d) >= 0) return "";
        double mass = a == "blowback" ? 450 : a == "shortrecoil" ? 250 : a == "longrecoil" ? 300 : a == "gas" ? 300 : 220;
        // (gas: a nose standing up over the barrel, for the operating rod to push on)
        double top = a == "gas" ? BORE - 20 : BORE - 9;
        addPart(d, "bolt", a == "shortrecoil" ? "Slide" : "Bolt", rect(FACE - 60, top, FACE, BORE + 9), false, 14, "#3f7fe0", mass);
        return "";
    }
    int bo = boltOf(d), ba = barrelOf(d);
    if (stage == "track") {
        if (bo < 0) return "Make the bolt first.";
        if (hasJoint(d, "track", d.bodies[bo].id)) return "";
        Box b = boxOf(d.bodies[bo]);
        d.joints.push_back(track(d.bodies[bo].id, F, {(b.x0 + b.x1) / 2, BORE}, travel(a)));
        return "";
    }
    if (stage == "spring") {
        int c = carrierOf(d);
        int on = c >= 0 ? c : bo;
        if (on < 0) return "Make the bolt first.";
        if (hasJoint(d, "spring", d.bodies[on].id, F)) return "";
        Box b = boxOf(d.bodies[on]);
        double k = a == "blowback" ? 0.5 : a == "shortrecoil" ? 0.3 : a == "longrecoil" ? 0.4 : a == "gas" ? 0.3 : 0.25;
        // from the bolt's back to the frame 90 mm behind it, 20 mm squeezed: it pushes the bolt home and keeps it there
        d.joints.push_back(coil(d.bodies[on].id, F, {b.x0, BORE}, {b.x0 - 90, BORE}, 110, k));
        return "";
    }
    if (stage == "breech") {
        if (bo < 0 || ba < 0) return "Make the barrel and the bolt first.";
        BreechDef& br = d.breech;
        if (!br.on) { br = BreechDef(); br.on = true; }
        br.breech = d.bodies[bo].id; br.chamber = d.bodies[ba].id;
        br.face = {FACE, BORE}; br.hasFace = true;
        br.muzzle = {boxOf(d.bodies[ba]).x1, BORE}; br.hasMuzzle = true;
        if (rifle(a)) for (auto& c : cartridgePresets()) if (c.name == "5.56x45mm") br.cart = c;
        br.ignition = "button"; br.fireMode = "semi";
        br.feedMode = a == "boltaction" ? "single" : "internal"; br.rounds = 10; br.physicalFeed = false; br.loaded = true;
        int f = frameOf(d);
        bool any = false;
        for (auto& b : d.bodies) any = any || b.fcg;
        if (!any && f >= 0) d.bodies[f].fcg = true;
        return "";
    }
    // ---- short recoil: the barrel slides back 5 mm with the slide, a cam in the frame turns it, and its lugs let go
    if (stage == "barrelmove") {
        if (ba < 0) return "Make the barrel first.";
        BodyDef& b = d.bodies[ba];
        if (!b.fixed) return "";
        b.fixed = false;
        Box bx = boxOf(b);
        V2 mid{(bx.x0 + bx.x1) / 2, BORE};
        if (a == "shortrecoil") {
            b.rollOn = true; b.rollMin = 0; b.rollMax = 20; b.mass = 120;
            d.joints.push_back(track(b.id, F, mid, 5));
        } else {   // long recoil: back the whole way with the bolt, and a spring of its own to bring it home
            b.mass = 250;
            d.joints.push_back(track(b.id, F, mid, travel(a) - 4));
            d.joints.push_back(coil(b.id, F, {FACE + 80, BORE + 8}, {FACE - 50, BORE + 8}, 160, 0.6));
        }
        return "";
    }
    if (stage == "cam") {
        if (a == "shortrecoil") {
            if (ba < 0) return "Make the barrel first.";
            if (hasJoint(d, "cam", d.bodies[ba].id)) return "";
            JointDef c; c.type = "cam"; c.a = d.bodies[ba].id; c.b = F; c.p = {FACE + 100, BORE};
            c.table = {{0, 0}, {-1.5, 0}, {-4.5, 20}};   // still for 1.5 mm, then turned 20 degrees by 4.5 mm back
            d.joints.push_back(c);
        } else {
            if (bo < 0) return "Make the bolt first.";
            if (hasJoint(d, "cam", d.bodies[bo].id)) return "";
            double T = travel(a);
            JointDef c; c.type = "cam"; c.a = d.bodies[bo].id; c.b = F; c.p = {FACE - 30, BORE};
            c.table = {{0, 0}, {-(T - 12), 0}, {-(T - 2), 60}};   // turned 60 degrees right at the end of its run
            d.joints.push_back(c);
        }
        return "";
    }
    if (stage == "lug") {   // the barrel's lugs hold it to the slide until it has turned 15 degrees
        if (ba < 0 || bo < 0) return "Make the barrel and the slide first.";
        if (hasJoint(d, "lug", d.bodies[ba].id)) return "";
        JointDef l; l.type = "lug"; l.a = d.bodies[ba].id; l.b = d.bodies[bo].id; l.unlock = 15; l.blockOpen = true;
        d.joints.push_back(l);
        return "";
    }
    // ---- long recoil: the bolt turns to lock into the barrel; caught at the back while the barrel goes home
    if (stage == "boltturn") {
        if (ba < 0 || bo < 0) return "Make the barrel and the bolt first.";
        BodyDef& b = d.bodies[bo];
        b.rollOn = true; b.rollMin = 0; b.rollMax = 60;
        if (!hasJoint(d, "lug", b.id)) { JointDef l; l.type = "lug"; l.a = b.id; l.b = d.bodies[ba].id; l.unlock = 40; d.joints.push_back(l); }
        return "";
    }
    if (stage == "catch") {
        if (bo < 0 || ba < 0) return "Make the barrel and the bolt first.";
        if (hasJoint(d, "latch", d.bodies[bo].id)) return "";
        JointDef l; l.type = "latch"; l.a = d.bodies[bo].id; l.b = F; l.catchAt = -(travel(a) - 4); l.rel = d.bodies[ba].id; l.releaseAt = -2;
        d.joints.push_back(l);
        return "";
    }
    // ---- bolt action
    if (stage == "turnbolt") {
        if (bo < 0) return "Make the bolt first.";
        if (d.bodies[bo].rollOn) return "";
        return makeTurnBolt(d, bo);
    }
    // ---- gas: an operating rod over the barrel; gas pushes it back, it frees the bolt's lock, then drives the bolt
    if (stage == "oprod") {
        if (named(d, {"Operating rod"}) >= 0) return "";
        BodyDef& r = addPart(d, "oprod", "Operating rod", rect(FACE + 2, BORE - 18, FACE + 32, BORE - 10), false, 6, "#c9ccd2", 25);
        r.ctrl = "handle"; r.ctrlPt = {FACE + 27, BORE - 14}; r.ctrlDir = 180; r.ctrlForce = 25;   // (the charging handle: racking it frees the lock)
        std::string id = r.id;
        d.joints.push_back(track(id, F, {FACE + 17, BORE - 14}, 45));
        d.joints.push_back(coil(id, F, {FACE + 30, BORE - 14}, {FACE - 20, BORE - 14}, 65, 0.15, 4));
        return "";
    }
    if (stage == "lock") {
        int r = named(d, {"Operating rod"});
        if (bo < 0 || r < 0) return "Make the bolt and the operating rod first.";
        if (hasJoint(d, "latch", d.bodies[bo].id)) return "";
        JointDef l; l.type = "latch"; l.a = d.bodies[bo].id; l.b = F; l.catchAt = -0.05; l.rel = d.bodies[r].id; l.releaseAt = 1.5; l.holdShut = true;
        d.joints.push_back(l);
        return "";
    }
    if (stage == "port") {
        if (!d.breech.on) return "Set up the breech first.";
        if (!d.breech.gas.empty()) return "";
        GasPortDef g;
        if (a == "gas") {
            int r = named(d, {"Operating rod"});
            if (r < 0) return "Make the operating rod first.";
            g.at = 45; g.portDia = 3.75; g.piston = d.bodies[r].id; g.pistonDia = 12; g.stroke = 8;
        } else {
            int c = carrierOf(d);
            if (c < 0) return "Make the straight pull first.";
            g.at = 180; g.portDia = 2.0; g.piston = d.bodies[c].id; g.pistonDia = 10; g.stroke = 10;
        }
        d.breech.gas.push_back(g);
        return "";
    }
    // ---- gas, rotating bolt: the Bolt tab's straight pull, its body driven by gas instead of a hand
    if (stage == "straightpull") {
        if (bo < 0) return "Make the bolt first.";
        if (carrierOf(d) >= 0) return "";
        std::string why = makeStraightPull(d, bo, 12);
        if (!why.empty()) return why;
        int c = carrierOf(d);
        if (c >= 0) { d.bodies[c].damp = 0; d.bodies[c].mass = 280; d.bodies[c].name = "Bolt body"; }
        return "";
    }
    (void)recoil;
    return "Unknown step.";
}

bool done(const Design& d, const std::string& a, const std::string& stage) {
    if (isGunLesson(a)) return doneGun(d, a, stage);
    int bo = boltOf(d), ba = barrelOf(d), c = carrierOf(d);
    auto id = [&](int i) { return i >= 0 ? d.bodies[i].id : std::string("-"); };
    auto joint = [&](const std::string& type, int i, int want = -1) {   // want: 1 held shut, 0 not
        if (i < 0) return false;
        for (auto& j : d.joints) {
            if (j.type != type) continue;
            bool on = false;
            for (auto& p : jointParts(j)) on = on || p == d.bodies[i].id;
            if (on && (want < 0 || (int)j.holdShut == want)) return true;
        }
        return false;
    };
    if (stage == "barrel") return ba >= 0;
    if (stage == "bolt") return bo >= 0;
    if (stage == "track") return joint("track", bo);
    if (stage == "spring") return joint("spring", c >= 0 ? c : bo);
    if (stage == "breech") {
        const BreechDef& br = d.breech;
        std::string why;
        return br.on && br.hasFace && br.hasMuzzle && br.chamber == id(ba) && br.breech == id(bo) && hasFireControl(d, &why);
    }
    if (stage == "barrelmove") return ba >= 0 && !d.bodies[ba].fixed && joint("track", ba);
    if (stage == "cam") return joint("cam", a == "shortrecoil" ? ba : bo);
    if (stage == "lug") return joint("lug", ba);
    if (stage == "boltturn") return bo >= 0 && d.bodies[bo].rollOn && joint("lug", bo);
    if (stage == "catch") return joint("latch", bo, 0);
    if (stage == "turnbolt") return bo >= 0 && d.bodies[bo].rollOn;
    if (stage == "oprod") return joint("track", named(d, {"Operating rod"}));
    if (stage == "lock") return joint("latch", bo, 1);
    if (stage == "port") { for (auto& g : d.breech.gas) if (!g.piston.empty()) return true; return false; }
    if (stage == "straightpull") return c >= 0;
    return false;
}

Design buildAll(const std::string& action) {
    Design d = loadPreset("blank");
    for (auto& L : actionLessons()) if (action == L.key) for (const char* s : L.stages) build(d, action, s);
    for (auto& L : gunLessons()) if (action == L.key) for (const char* s : L.stages) build(d, action, s);
    return d;
}
}  // namespace actlessons
