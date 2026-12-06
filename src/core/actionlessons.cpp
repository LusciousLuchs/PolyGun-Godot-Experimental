// Working actions built step by step on the blank frame: see actionlessons.hpp.
#include "actionlessons.hpp"
#include <algorithm>
#include <cmath>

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

std::string build(Design& d, const std::string& a, const std::string& stage) {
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
    return d;
}
}  // namespace actlessons
