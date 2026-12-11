// Gunsmith3D - Tutorials: short guided lessons, one mechanic at a time.
// Each lesson opens an example (or a blank sheet) and walks through it one small step at a time. A step can point at
// the button or setting it's about (a glowing outline: widgets mark themselves with tutAnchor), select the part it
// talks about, and watch for what it asks you to do: when you've done it, it ticks off and moves on by itself.
// You can always go back or skip. Finished lessons are remembered.
#include "app/app.hpp"
#include "app/audio.hpp"
#include "app/keys.hpp"
#include "app/mapedit.hpp"
#include "app/view.hpp"
#include "app/settings.hpp"
#include "actionlessons.hpp"
#include "ui/ui.hpp"
#include "imgui.h"
#include "extras/IconsFontAwesome6.h"

#include <algorithm>
#include <cstdlib>
#include <cstdio>
#include <cmath>
#include <map>
#include <string>
#include <vector>

// ---------------------------------------------------------------- what a step can check
// A snapshot of the things steps watch, taken when the step starts, so "do X" means "do X from here".
struct TutState {
    size_t bodies = 0, joints = 0, verts = 0, curved = 0;
    int pins = 0, welds = 0, tracks = 0, springs = 0, fixedParts = 0, controls = 0, solidOff = 0;
    float yaw = 0, pitch = 0, dist = 0;
    Vector3 target{};
    bool ortho = false, xray = false, cutaway = false;
    Mode mode = Mode::Build;
    int shots = 0, malfs = 0, looseMags = 0, magRounds = 0, looseRounds = 0, selKind = 0;
    bool seatedMag = false, chambered = false;
    std::string ignition, snap, fireMode;
    double cockAt = 0;
    // for building a gun: the parts and settings it needs, recognised by what they are rather than by name
    int movingParts = 0, heavyMoving = 0;
    int tubeRounds = 0;                  // rounds in built-in magazines (a tube)
    int carves = 0, carvesAcross = 0, carvesThrough = 0;  // cuts; cuts not made from the near or far side; right-through cuts
    bool carveTool = false;
    bool breechOn = false, hasFace = false, hasMuzzle = false, chamberOk = false, handFeed = false, fireControl = false;
    // the building tools
    int tool = 0, barrels = 0, mirrors = 0, marks = 0, shapedDepth = 0, textured = 0;
    bool measured = false;
    double measureLen = 0;
    // posing and animations
    bool posing = false, animEdit = false, animPlaying = false;
    std::string animSlot;
    int animKeys = 0, gripKeys = 0, animEvents = 0;
    // (0.10.18) the reworked editor and the newer lessons
    int selMode = 0, picked = 0, pickedVs = 0, pickedEdges = 0, pickedFaces = 0;
    bool rotate = false, wiggle = false, refs = false, sights = false, energy = false, round3d = false;
    size_t hist = 0;
    int layers = 0, worn = 0, glows = 0, counters = 0, mags = 0, mounts = 0, muzzleBarrels = 0, liveChecks = 0;
    std::string colours, materials, cart;
    double venturi = 0;
    size_t mapBlocks = 0, mapThings = 0;
};
static TutState snapshot() {
    TutState t;
    auto& D = A.design;
    t.bodies = D.bodies.size(); t.joints = D.joints.size();
    for (auto& b : D.bodies) {
        t.verts += b.pts.size();
        for (double r : b.rad) if (r > 0.01) t.curved++;
        for (double q : b.bulge) if (std::fabs(q) > 0.01) t.curved++;
        if (b.smooth > 0) t.curved++;
        if (b.fixed) t.fixedParts++;
        if (b.ctrl != "none") t.controls++;
        if (b.layer == "none") t.solidOff++;
        if (!b.weld.empty()) t.welds++;
        for (auto& c : b.carves) {
            t.carves++;
            double l = std::sqrt(c.dx * c.dx + c.dy * c.dy + c.dz * c.dz);
            if (l > 0 && std::fabs(c.dz) / l < 0.7) t.carvesAcross++;
            if (c.depth <= 0) t.carvesThrough++;
        }
    }
    for (auto& b : D.bodies) if (!b.fixed && !b.magazine) { t.movingParts++; if (b.mass >= 250) t.heavyMoving++; }
    {
        auto& br = D.breech;
        t.breechOn = br.on; t.hasFace = br.on && br.hasFace; t.hasMuzzle = br.on && br.hasMuzzle;
        int ci = D.bodyIndex(br.chamber);
        t.chamberOk = br.on && ci >= 0 && D.bodies[ci].fixed && br.chamber != "frame";
        t.handFeed = br.on && br.feedMode == "single" && br.physicalFeed;
        t.fireControl = br.on && hasFireControl(D);
    }
    for (auto& j : D.joints) {
        if (j.type == "pin") t.pins++;
        if (j.type == "track") t.tracks++;
        if (j.type == "spring") t.springs++;
    }
    for (auto& b : D.bodies) {
        if (b.barrel.on) t.barrels++;
        if (!b.mirror.empty()) t.mirrors++;
        t.marks += (int)b.marks.size();
        if (depthShaped(b)) t.shapedDepth++;
        if (!b.texture.empty()) t.textured++;
    }
    t.tool = (int)A.tool; t.measured = A.measured; t.measureLen = std::hypot(A.measureB.x - A.measureA.x, A.measureB.y - A.measureA.y);
    t.posing = A.posing; t.animEdit = A.animEdit; t.animSlot = A.animSlot;
    for (auto& [slot, an] : D.anims) {
        t.animKeys += (int)an.keys.size();
        for (auto& k : an.keys) { if (k.gripF || k.gripS) t.gripKeys++; if (!k.event.empty()) t.animEvents++; }
    }
    t.selMode = A.selMode; t.rotate = A.rotateMode; t.wiggle = A.wiggle && A.mode == Mode::Test;
    t.picked = A.sel.kind == 1 ? 1 + (int)A.selMore.size() : 0;
    t.pickedVs = (int)A.selVs.size(); t.pickedEdges = (int)A.selEdges.size(); t.pickedFaces = (int)A.selFaces.size();
    t.hist = A.hist.size(); t.layers = (int)D.layers.size(); t.refs = gShowRefs; t.sights = D.sights.on; t.energy = D.energy.on;
    t.round3d = A.showRound3D; t.liveChecks = gLiveChecks;
    for (auto& b : D.bodies) {
        t.colours += b.color + ";"; t.materials += b.material + ";";
        if (b.wear > 0) t.worn++;
        if (b.glows) t.glows++;
        if (b.counter) t.counters++;
        if (b.magazine) t.mags++;
        t.mounts += (int)b.mounts.size() + (b.rail.on ? 1 : 0);
        if (b.barrel.muzzle()) t.muzzleBarrels++;
    }
    t.cart = D.breech.cart.name; t.venturi = D.breech.on ? D.breech.venturi : 0;
    t.mapBlocks = ME.map.brushes.size(); t.mapThings = ME.map.ents.size();
    t.yaw = A.yaw; t.pitch = A.pitch; t.dist = A.dist; t.target = A.target;
    t.carveTool = A.tool == Tool::Carve;
    t.ortho = A.ortho; t.xray = A.xray; t.cutaway = A.cutaway; t.mode = A.mode; t.selKind = A.sel.kind;
    t.ignition = D.breech.ignition; t.fireMode = D.breech.fireMode; t.cockAt = D.breech.cockAt;
    t.snap = A.lastSnap;
    if (A.S) {
        auto& S = *A.S;
        t.shots = S.shots; t.chambered = S.chambered;
        for (int m = 1; m < (int)sim::Malf::Count; m++) t.malfs += S.malfCount[m];
        sim::Body* mg = sim::seatedMag(S);
        t.seatedMag = mg != nullptr;
        for (auto& b : S.bodies) {
            if (b.gone) continue;
            if (b.isMag) { t.magRounds += b.rounds; if (b.loose) t.looseMags++; }
            if (b.builtInMag) t.tubeRounds += b.rounds;
        }
        t.looseRounds = sim::looseRounds(S);
        t.animPlaying = sim::animPlaying(S);
    }
    return t;
}

using Check = bool (*)(const TutState& was, const TutState& now);
struct Step {
    const char* title;
    const char* text;
    Check done = nullptr;          // ticks the step off (and moves on) when it returns true
    const char* tryIt = nullptr;   // the short "do this" line
    const char* target = nullptr;  // widget(s) to point at, "a|b" for either
    const char* part = nullptr;    // part id to select and show
    const char* spring = nullptr;  // select the spring attached to this part instead
    int tab = -1;                  // designer panel tab to open: 0 Part, 1 Parts, 2 Operation, 3 Layers, 5 Bolt, 6 Look
    int mode = -1;                 // switch to 0 the designer or 1 the bench when the step starts
    void (*helper)() = nullptr;    // "Do it for me": makes the step's part or setting, for anyone stuck
    bool sideView = false;         // switch to the side view when the step starts
    const char* act = nullptr;     // (0.10.6) a working-action lesson's step: which action, and which of its stages
    const char* stage = nullptr;
    Step(const char* t, const char* x) : title(t), text(x) {}
    Step& builds(const char* a, const char* s, const char* t);
    Step& doIt(void (*h)()) { helper = h; return *this; }
    Step& side() { sideView = true; return *this; }
    Step& check(Check c, const char* t) { done = c; tryIt = t; return *this; }
    Step& at(const char* w) { target = w; return *this; }
    Step& show(const char* id) { part = id; return *this; }
    Step& showSpring(const char* id) { spring = id; return *this; }
    Step& onTab(int t) { tab = t; return *this; }
    Step& bench() { mode = 1; return *this; }
    Step& designer() { mode = 0; return *this; }
};
struct Lesson {
    const char* id;
    const char* title;
    const char* blurb;
    const char* example;         // preset to open, "" for none, "map" for the map editor
    std::vector<Step> steps;
};

// what steps watch for
static bool orbited(const TutState& w, const TutState& n) { return std::fabs(n.yaw - w.yaw) + std::fabs(n.pitch - w.pitch) > 0.3f; }
static bool zoomed(const TutState& w, const TutState& n) { return std::fabs(n.dist - w.dist) > w.dist * 0.15f; }
static bool panned(const TutState& w, const TutState& n) { return Vector3Distance(n.target, w.target) > 1.0f; }
static bool sideToggled(const TutState& w, const TutState& n) { return n.ortho != w.ortho; }
static bool lookInside(const TutState& w, const TutState& n) { return n.xray != w.xray || n.cutaway != w.cutaway; }
static bool onBench(const TutState&, const TutState& n) { return n.mode == Mode::Test; }
static bool newPart(const TutState& w, const TutState& n) { return n.bodies > w.bodies; }
static bool twoParts(const TutState& w, const TutState& n) { return n.bodies >= w.bodies + 2; }
static bool reshaped(const TutState& w, const TutState& n) { return n.snap != w.snap && n.bodies == w.bodies; }
static bool moreCorners(const TutState& w, const TutState& n) { return n.verts > w.verts; }
static bool rounded(const TutState& w, const TutState& n) { return n.curved > w.curved; }
static bool newPin(const TutState& w, const TutState& n) { return n.pins > w.pins; }
static bool newWeld(const TutState& w, const TutState& n) { return n.welds > w.welds; }
static bool newTrack(const TutState& w, const TutState& n) { return n.tracks > w.tracks; }
static bool newSpring(const TutState& w, const TutState& n) { return n.springs > w.springs; }
static bool fired(const TutState& w, const TutState& n) { return n.shots > w.shots; }
static bool firedTwice(const TutState& w, const TutState& n) { return n.shots >= w.shots + 2; }
static bool firedThree(const TutState& w, const TutState& n) { return n.shots >= w.shots + 3; }
[[maybe_unused]] static bool fedOne(const TutState& w, const TutState& n) { return n.mode == Mode::Test && n.magRounds < w.magRounds; }
static bool builtIn(const TutState&, const TutState& n) { return n.ignition == "button"; }
static bool magOut(const TutState& w, const TutState& n) { return n.seatedMag != w.seatedMag || n.looseMags > w.looseMags; }
static bool carvePicked(const TutState&, const TutState& n) { return n.carveTool; }
static bool newCarve(const TutState& w, const TutState& n) { return n.carves > w.carves; }
static bool carvedAcross(const TutState& w, const TutState& n) { return n.carvesAcross > w.carvesAcross; }
static bool carvedThrough(const TutState& w, const TutState& n) { return n.carvesThrough > w.carvesThrough; }
[[maybe_unused]] static bool tubeFed(const TutState& w, const TutState& n) { return n.mode == Mode::Test && n.tubeRounds < w.tubeRounds; }
static bool roundsHandled(const TutState& w, const TutState& n) { return n.looseRounds > w.looseRounds || n.magRounds > w.magRounds; }

// the building tools
static bool selectedPart(const TutState&, const TutState& n) { return n.selKind == 1; }
static bool newBarrel(const TutState& w, const TutState& n) { return n.barrels > w.barrels; }
static bool newMirror(const TutState& w, const TutState& n) { return n.mirrors > w.mirrors; }
static bool newMark(const TutState& w, const TutState& n) { return n.marks > w.marks; }
static bool shapedInDepth(const TutState& w, const TutState& n) { return n.shapedDepth > w.shapedDepth; }
static bool finished(const TutState& w, const TutState& n) { return n.textured > w.textured; }
static bool measuredIt(const TutState& w, const TutState& n) { return n.measured && n.measureLen > 1 && std::fabs(n.measureLen - w.measureLen) > 0.01; }
static bool facesPushed(const TutState& w, const TutState& n) { return n.tool == (int)Tool::Faces && n.snap != w.snap; }
// posing and animations
static bool posingNow(const TutState&, const TutState& n) { return n.posing; }
static bool poseChanged(const TutState& w, const TutState& n) { return n.posing && n.snap != w.snap; }
static bool editingAnim(const TutState&, const TutState& n) { return n.animEdit; }
static bool reloadPicked(const TutState&, const TutState& n) { return n.animEdit && n.animSlot == "reload"; }
static bool newKey(const TutState& w, const TutState& n) { return n.animKeys > w.animKeys; }
static bool newGrip(const TutState& w, const TutState& n) { return n.gripKeys > w.gripKeys; }
static bool newEvent(const TutState& w, const TutState& n) { return n.animEvents > w.animEvents; }
static bool animPlayed(const TutState&, const TutState& n) { return n.animPlaying; }

// (0.10.18) shaping, joining and the newer lessons
static bool movedPart(const TutState& w, const TutState& n) { return n.tool == (int)Tool::Select && !n.rotate && n.snap != w.snap && n.bodies == w.bodies; }
static bool pickedPoints(const TutState&, const TutState& n) { return n.selMode == 1 && n.pickedVs > 0; }
static bool pickedEdges(const TutState&, const TutState& n) { return n.selMode == 2 && n.pickedEdges > 0; }
static bool pickedFaces(const TutState&, const TutState& n) { return n.selMode == 3 && n.pickedFaces > 0; }
static bool turnedOrScaled(const TutState& w, const TutState& n) { return (n.rotate || n.tool == (int)Tool::Scale) && n.snap != w.snap; }
static bool severalPicked(const TutState&, const TutState& n) { return n.picked >= 2; }
static bool undid(const TutState& w, const TutState& n) { return n.hist < w.hist; }
static bool newJoint(const TutState& w, const TutState& n) { return n.joints > w.joints; }
static bool wiggling(const TutState&, const TutState& n) { return n.wiggle; }
static bool liveChecked(const TutState& w, const TutState& n) { return n.liveChecks > w.liveChecks; }
static bool meshing(const TutState&, const TutState& n) { return n.tool == (int)Tool::Mesh; }
static bool newLayer(const TutState& w, const TutState& n) { return n.layers > w.layers; }
static bool refsOpen(const TutState&, const TutState& n) { return n.refs; }
static bool recoloured(const TutState& w, const TutState& n) { return n.colours != w.colours && n.bodies == w.bodies; }
static bool newMaterial(const TutState& w, const TutState& n) { return n.materials != w.materials && n.bodies == w.bodies; }
static bool worn(const TutState& w, const TutState& n) { return n.worn > w.worn; }
static bool glowing(const TutState& w, const TutState& n) { return n.glows > w.glows; }
static bool counterMade(const TutState& w, const TutState& n) { return n.counters > w.counters; }
static bool newCartridge(const TutState& w, const TutState& n) { return n.cart != w.cart; }
static bool round3dOpen(const TutState&, const TutState& n) { return n.round3d; }
static bool newMagazine(const TutState& w, const TutState& n) { return n.mags > w.mags; }
static bool sightsOn(const TutState&, const TutState& n) { return n.sights; }
static bool newMount(const TutState& w, const TutState& n) { return n.mounts > w.mounts; }
static bool venting(const TutState&, const TutState& n) { return n.venturi > 0; }
static bool newMuzzleBarrel(const TutState& w, const TutState& n) { return n.muzzleBarrels > w.muzzleBarrels; }
static bool energyOn(const TutState&, const TutState& n) { return n.energy; }
static bool newBlock(const TutState& w, const TutState& n) { return n.mapBlocks > w.mapBlocks; }
static bool newThing(const TutState& w, const TutState& n) { return n.mapThings > w.mapThings; }

// building a gun
static bool newFixed(const TutState& w, const TutState& n) { return n.fixedParts > w.fixedParts; }
static bool newMoving(const TutState& w, const TutState& n) { return n.movingParts > w.movingParts; }
static bool heavyBolt(const TutState&, const TutState& n) { return n.heavyMoving > 0; }
static bool faceSet(const TutState&, const TutState& n) { return n.hasFace; }
static bool muzzleSet(const TutState&, const TutState& n) { return n.hasMuzzle; }
static bool chamberSet(const TutState&, const TutState& n) { return n.chamberOk; }
static bool handFed(const TutState&, const TutState& n) { return n.handFeed; }
static bool reloaded(const TutState&, const TutState& n) { return n.mode == Mode::Test && n.chambered; }
static bool fcgSet(const TutState&, const TutState& n) { return n.fireControl; }

// (0.10.6) the working-action lessons: a step is done once its stage is in the gun (made by hand or for you), and
// "Do it for me" makes it with the same builders the tests check fire and cycle
static bool currentStageDone();
static void helpStage();
static bool stageDone(const TutState&, const TutState&) { return currentStageDone(); }
Step& Step::builds(const char* a, const char* s, const char* t) { act = a; stage = s; done = stageDone; tryIt = t; helper = helpStage; return *this; }

// "Do it for me": each makes its piece where it fits whatever is already there (the player's own parts, if drawn)
struct Box { double x0 = 1e9, y0 = 1e9, x1 = -1e9, y1 = -1e9; double cx() const { return (x0 + x1) / 2; } double cy() const { return (y0 + y1) / 2; } };
static Box boxOf(const BodyDef& b) { Box r; for (auto& p : b.pts) { r.x0 = std::min(r.x0, p.x); r.y0 = std::min(r.y0, p.y); r.x1 = std::max(r.x1, p.x); r.y1 = std::max(r.y1, p.y); } return r; }
static std::vector<V2> rectPts(double x0, double y0, double x1, double y1) { return {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}}; }
static int framePart() { auto& D = A.design; int i = D.bodyIndex("frame"); if (i >= 0) return i; for (size_t k = 0; k < D.bodies.size(); k++) if (D.bodies[k].fixed) return (int)k; return -1; }
static int barrelPart() {   // the longest fixed part that isn't the frame
    auto& D = A.design; int best = -1, f = framePart(); double bw = 0;
    for (size_t k = 0; k < D.bodies.size(); k++) { if (!D.bodies[k].fixed || (int)k == f) continue; Box b = boxOf(D.bodies[k]); if (b.x1 - b.x0 > bw && b.x1 - b.x0 > 2 * (b.y1 - b.y0)) { bw = b.x1 - b.x0; best = (int)k; } }
    return best;
}
static int boltPart() { auto& D = A.design; for (int k = (int)D.bodies.size() - 1; k >= 0; k--) if (!D.bodies[k].fixed && !D.bodies[k].magazine) return k; return -1; }
static Box barrelBox() { int i = barrelPart(); if (i >= 0) return boxOf(A.design.bodies[i]); Box b; b.x0 = 120; b.y0 = 22; b.x1 = 300; b.y1 = 38; return b; }
static BodyDef& addPart(const char* name, std::vector<V2> pts, bool fixed, double thick, const char* color) {
    BodyDef b; b.id = uid(); b.name = name; b.fixed = fixed; b.layer = "ABC"; b.thick = thick; b.color = color; b.pts = pts;
    fixShape(b);
    A.design.bodies.push_back(b);
    return A.design.bodies.back();
}
static void helpBarrel() { if (barrelPart() < 0) addPart("Barrel", rectPts(120, 22, 300, 38), true, 16, "#c9ccd2"); commit(); }
static void helpBolt() {
    int i = boltPart();
    if (i < 0) { Box bb = barrelBox(); double bore = bb.cy(); addPart("Bolt", rectPts(bb.x0 - 60, bore - 10, bb.x0, bore + 3), false, 14, "#3f7fe0").mass = 400; }
    else A.design.bodies[i].mass = 400;
    commit();
}
static void helpTrack() {
    int i = boltPart(), f = framePart();
    if (i < 0) helpBolt(), i = boltPart();
    Box bo = boxOf(A.design.bodies[i]), bb = barrelBox();
    double y = std::clamp(bb.cy() - 3, bo.y0 + 1, bo.y1 - 1), cx = bo.cx();
    JointDef j; j.type = "track"; j.a = A.design.bodies[i].id; j.b = f >= 0 ? A.design.bodies[f].id : "world";
    j.p = {cx, y}; j.path = {{cx - 50, y}, {cx, y}}; j.lockRot = true;
    A.design.joints.push_back(j);
    commit();
}
static void helpFace() {
    auto& br = A.design.breech; int i = boltPart();
    if (!br.on) { br = BreechDef(); br.on = true; }
    Box bb = barrelBox();
    if (i >= 0) { br.breech = A.design.bodies[i].id; br.face = {boxOf(A.design.bodies[i]).x1, bb.cy()}; }
    else br.face = {bb.x0, bb.cy()};
    br.hasFace = true;
    if (A.tool == Tool::Face) A.tool = Tool::Select;
    commit();
}
static void helpMuzzle() { auto& br = A.design.breech; if (!br.on) helpFace(); Box bb = barrelBox(); br.muzzle = {bb.x1, bb.cy()}; br.hasMuzzle = true; if (A.tool == Tool::Muzzle) A.tool = Tool::Select; commit(); }
static void helpChamber() { auto& br = A.design.breech; if (!br.on) helpFace(); int b = barrelPart(); if (b >= 0) br.chamber = A.design.bodies[b].id; commit(); }
static void helpFeed() { auto& br = A.design.breech; if (!br.on) helpFace(); br.feedMode = "single"; br.physicalFeed = true; br.loaded = true; commit(); }
static void helpFcg() {   // the frame carries the fire control group (the trigger, sear and hammer, nothing drawn)
    for (auto& b : A.design.bodies) b.fcg = b.id == "frame";
    bool any = false; for (auto& b : A.design.bodies) any |= b.fcg;
    if (!any) for (auto& b : A.design.bodies) if (b.fixed) { b.fcg = true; break; }
    A.design.breech.ignition = "button";
}
static void helpEjector() {
    int i = boltPart();
    if (i < 0) return;
    Box bo = boxOf(A.design.bodies[i]);
    double travel = 50;
    for (auto& j : A.design.joints) if (j.type == "track" && j.a == A.design.bodies[i].id && j.path.size() >= 2) travel = std::fabs(j.path.back().x - j.path.front().x);
    double front = bo.x1 - travel + 12;   // the bolt's face when it's all the way open, plus a little: the case meets it just before
    addPart("Ejector", rectPts(front - 4, bo.y1 + 0.6, front, bo.y1 + 5), true, 4, "#3f4654");
    commit();
}

// (0.10.18) the lessons about firing open with a barrel drawn on the blank frame (as the Barrel tool draws it), so the
// Operation tab has a firing system to show: not an example gun, just the one part they're about
static void addLessonBarrel() {
    auto& D = A.design;
    for (auto& b : D.bodies) if (b.barrel.on) return;
    int f = framePart();
    Box fb = f >= 0 ? boxOf(D.bodies[f]) : Box{};
    if (f < 0) { fb.x0 = 0; fb.y0 = 60; fb.x1 = 200; fb.y1 = 80; }
    const Cartridge& cart = D.breech.on ? D.breech.cart : cartridgePresets()[0];
    double y = fb.y0 - 8.5;   // (resting on the frame's top)
    BodyDef br = makeBarrelPart({fb.cx(), y}, {fb.x1 + 30, y}, cart, BK_RIFLED);
    br.id = uid(); br.name = "Barrel"; br.nameAuto = true;
    D.bodies.push_back(br);
    syncBarrels(D);
    A.sel = {1, (int)D.bodies.size() - 1, -1};
    A.nextLabel = "Lesson: a barrel";
    commit();
}
static void helpMovingBlock() { helpTrack(); }   // a heavy block on a track: something that moves

// carving: a block to cut into, and cuts made the way the tool would
static void helpBlock() {
    if (boltPart() >= 0) return;
    int f = framePart();
    Box fb = f >= 0 ? boxOf(A.design.bodies[f]) : Box{};
    if (f < 0) { fb.x0 = 0; fb.y0 = 60; fb.x1 = 200; fb.y1 = 80; }
    addPart("Block", rectPts(fb.x0 + 40, fb.y0 - 40, fb.x0 + 130, fb.y0 - 8), false, 20, "#3f7fe0");
    A.sel = {1, (int)A.design.bodies.size() - 1, -1};
    commit();
}
static int carvePart() { if (boltPart() < 0) helpBlock(); return boltPart(); }
static void selectCut(int i) { A.sel = {1, i, -1}; A.selCarve = (int)A.design.bodies[i].carves.size() - 1; commit(); }
static void helpCarve() {
    int i = carvePart();
    if (i < 0) return;
    auto& b = A.design.bodies[i];
    Box bx = boxOf(b);
    CarveDef c; c.shape = A.carveShape; c.w = A.carveW; c.h = c.shape == "circle" ? A.carveW : A.carveH;
    c.at = {bx.x0 + (bx.x1 - bx.x0) * std::min(0.85, 0.2 + 0.15 * b.carves.size()), bx.cy()}; c.atZ = b.thick / 2; c.dz = -1;
    c.depth = A.carveThrough ? 0 : A.carveDepth;
    b.carves.push_back(c);
    selectCut(i);
}
static void helpCarveTop() {
    int i = carvePart();
    if (i < 0) return;
    auto& b = A.design.bodies[i];
    Box bx = boxOf(b);
    CarveDef c; c.shape = "rect"; c.w = 8; c.h = std::min(8.0, b.thick * 0.5);
    c.at = {bx.x0 + (bx.x1 - bx.x0) * 0.75, bx.y0}; c.atZ = 0; c.dx = 0; c.dy = 1; c.dz = 0; c.depth = 6;
    b.carves.push_back(c);
    selectCut(i);
}
static void helpPickCarve() { setTool(Tool::Carve); }
static void helpChangeCut() {
    int i = carvePart();
    if (i < 0) return;
    if (A.design.bodies[i].carves.empty()) helpCarve();
    auto& b = A.design.bodies[i];
    b.carves.front().depth += 2;   // the first cut, 2 mm deeper
    selectCut(i);
    A.selCarve = 0;
}
static void helpThrough() {
    int i = carvePart();
    if (i < 0) return;
    if (A.design.bodies[i].carves.empty()) helpCarve();
    A.design.bodies[i].carves.front().depth = 0;
    selectCut(i);
    A.selCarve = 0;
}

// ---------------------------------------------------------------- the lessons
// One idea per step, in plain words. The outline shows where; the text says why.
static const std::vector<Lesson>& lessons() {
    static const std::vector<Lesson> L = {
    // ================================================================ start here
    {"camera", "Getting around", "Move the camera, find your tools, and switch between building and testing.", "blank", {
        Step("Welcome", "This is your workshop. The gun is in the middle. Building tools are down the left, the settings for whatever you pick are on the right, and the everyday buttons are along the bottom.\n\nLessons open a blank frame. Your own design is safe: Ctrl+Z when you're done brings it back."),
        Step("Turn the camera", "Hold the right mouse button and drag.").check(orbited, "Right-drag in the view"),
        Step("Zoom", "Scroll the mouse wheel.").check(zoomed, "Scroll in the view"),
        Step("Slide the view", "Hold the mouse wheel down and drag. If you get lost, press F to fit the gun back in view.").check(panned, "Middle-drag in the view").at("view:fit"),
        Step("Side view", "You'll draw most parts from the side. Press V, or pick Side in the view button at the bottom. V again goes back to 3D.").check(sideToggled, "Press V").at("view:side"),
        Step("See inside", "Guns hide their insides. X-ray shows see-through parts as outlines. Cutaway hides the near side so you can watch the parts inside.").check(lookInside, "Press X or C").at("view:xray|view:cutaway"),
        Step("The bottom bar", "Along the bottom: undo and redo, the history (every step you've made, in words: click one to go back to it), Move, Rotate and Scale, the sizes of the picked part, move arrows, snapping and units (mm or inches), then the view buttons.").at("undo|dock:history|tool:Rotate|snap"),
        Step("Build, then test", "The designer is for building: nothing moves. The test bench runs your gun for real, in a firing bunker. Testing never changes your design.").check(onBench, "Press Tab, or click Test bench").at("mode:test"),
    }},
    {"shaping", "Shaping parts", "Draw a block, move it, push and pull its faces, and pick its points, edges and faces.", "blank", {
        Step("Parts are blocks", "Every part starts as a shape seen from the side, given a thickness. You draw it, then push, pull and reshape it until it's the part you want.").designer().side(),
        Step("Draw a block", "Pick Block on the left and drag in the view.").check(newPart, "Drag out a block").at("tool:Rectangle"),
        Step("Move it", "Pick Move (on the left, or at the bottom). Click a part to pick it, then drag it. Its welded pieces come along. The red, green and blue arrows on it slide it along, up, or across the gun.").check(movedPart, "Drag a part").at("tool:Select"),
        Step("Exact sizes", "Under Size and place on the right: X, Y and Z are where it is, L, H and T its length, height and thickness, and the three angles how it's turned. Click a number to type it, in mm or inches (\"1 1/4in\" works).").at("part:size").onTab(0),
        Step("Push and pull", "Pick Push/pull and turn the view so you see the part at an angle (V goes back to 3D). Press on any face and drag. Type a number while dragging, or just after, and press Enter to make it exact. Ctrl-drag pulls out a new piece.").check(facesPushed, "Push or pull a face").at("tool:Faces"),
        Step("Points", "With a part picked, choose Points at the top of the panel. Click a corner to pick it, Shift-click for more, or drag a box over them. Drag a picked one to move them all; the arrow keys nudge them.").check(pickedPoints, "Pick a corner").at("sel:Points"),
        Step("Edges", "Choose Edges. Click an edge, Shift-click for more, then drag to move them. Ctrl-drag one edge to pull out a step. Double-click an edge to put a new corner in it.").check(pickedEdges, "Pick an edge").at("sel:Edges"),
        Step("Faces", "Choose Faces. Click a face, Shift-click to add more, and drag a picked one: they all push out or in together.").check(pickedFaces, "Pick a face").at("sel:Faces"),
        Step("Round it off", "Back in Part, Corners and edges rounds the corners (all of them, or just the picked ones), softens the edges for a hand-worn look, or bevels them flat.").check(rounded, "Round the corners or soften the edges").at("part:corners|sel:Part").onTab(0),
        Step("Turn and scale", "Rotate (bottom bar) puts rings round the part: blue turns it in the side view, red and green lean it toward or away from you. Scale puts a box round it: drag a corner to grow it evenly (Shift: freely), or an edge to stretch one way.").check(turnedOrScaled, "Rotate or scale a part").at("tool:Rotate|tool:Scale"),
        Step("Circles", "The Circle tool makes round parts. Lengthwise: drag its side view and it's round along its length (rods, pins). Tube: the same with a hole down the middle. Across: a round plate (buttons, wheels).").check(newPart, "Draw a round part").at("tool:Circle|circle:ways"),
        Step("Any outline", "Outline draws any shape corner by corner: click to place corners, then click the first one again (or press Enter) to close it. Good for tracing a reference picture.").check(newPart, "Draw an outline").at("tool:Polygon"),
        Step("Several at once", "In Part mode, Shift-click more parts, or drag a box over empty space. Move them, colour them, weld or delete them together.").check(severalPicked, "Pick two or more parts").at("sel:Part"),
        Step("Undo anything", "Ctrl+Z undoes and Ctrl+Y redoes. The clock button lists every step in words: click one to go back to just after it.").check(undid, "Undo something").at("undo|dock:history"),
    }},
    {"joining", "Joining parts and making them move", "Weld, pin, slide and spring parts together, then wiggle them and check they're steady.", "blank", {
        Step("Fixed and moving", "Fixed parts are the frame: they never move. Everything else needs something holding it: a pin to turn on, a track to slide on, a spring to push it. Without one it simply falls.").designer().side(),
        Step("Weld", "Welding makes parts one solid piece, moving as one. Pick Weld, click one part, then another. Build complicated parts from simple pieces this way.").check(newWeld, "Weld two parts").at("tool:Weld"),
        Step("How it moves", "Pick a part that isn't Fixed. Its How it moves section does the common jobs in one click: Slides (a track back along the gun), Turns on a pin, Springs back, Slides sideways, or Swings out on a hinge.").check(newJoint, "Click one of the How it moves buttons").at("motion:section|motion:slides|motion:pin").onTab(0).doIt(helpMovingBlock),
        Step("Pin", "Pick Pin and click where parts overlap: they turn about that point, like a trigger or a hammer. Every part under the mouse goes on the same pin. Over a single part, it pins it to the world.").check(newPin, "Add a pin").at("tool:Pin"),
        Step("Track", "A track lets a part slide along a path: bolts, slides, cams. Pick Track, click the part that slides, then click where it goes. Shift-click adds bends. Drag the track's square to move it, and its ring to turn it.").check(newTrack, "Add a track").at("tool:Track"),
        Step("Spring", "Pick Spring, click one end on a part, then the other end on another part. Coil springs push and pull; leaf springs only push. A long thin coil bows and goes weak: give it a guide rod in its settings.").check(newSpring, "Add a spring").at("tool:Spring"),
        Step("Wiggle it", "Wiggle (top bar) runs the physics without firing anything: drag your parts and see how they move on their pins, tracks and springs.").check(wiggling, "Click Wiggle").at("mode:wiggle"),
        Step("Is it steady?", "Back in the designer, pick a moving part. How it moves > Is it stable? runs the gun for a moment untouched and tells you what shakes, what drifts away, what's pulled apart and what's drawn inside something else, with a button to pick each one.").check(liveChecked, "Run Is it stable?").at("motion:stable|motion:section").designer(),
    }},
    {"firstgun", "Build your first gun", "From a blank frame to a gun that fires, ejects and reloads.", "blank", {
        Step("What you'll build", "A simple single-shot: a barrel, a heavy bolt that slides, and an ejector. Firing blows the bolt open and throws out the empty case. You put in the next round by hand and push the bolt shut.\n\nEvery step has a \"Do it for me\" button if you get stuck.").designer().side(),
        Step("The barrel", "Pick Block and draw a long, thin barrel along the top of the frame's front half. Then tick Fixed: a barrel doesn't move.").check(newFixed, "Draw a barrel and tick Fixed").at("tool:Rectangle|part:fixed").doIt(helpBarrel),
        Step("The bolt", "Draw a block behind the barrel, touching its back end. Its bottom edge should sit just below the barrel's middle line, so the bottom of the round's rim peeks out underneath (the ejector will catch it there). The bolt holds the round in, and the shot pushes it back.").check(newMoving, "Draw the bolt").at("tool:Rectangle").doIt(helpBolt),
        Step("Make it heavy", "With the bolt selected, set Mass to 400 g. The gun doesn't lock, so only the bolt's weight holds the round in for the instant the bullet needs. A light bolt slams open and bounces.").check(heavyBolt, "Set the bolt's Mass to 400 g").at("part:mass").onTab(0).doIt(helpBolt),
        Step("Let it slide", "Pick Track, click the middle of the bolt, then click about 50 mm behind it. The bolt can now slide back that far.").check(newTrack, "Add a track for the bolt").at("tool:Track").doIt(helpTrack),
        Step("Where the round sits", "In the Operation tab, add a firing system, then click the front face of the bolt, level with the middle of the barrel. That's where the back of the round sits.").check(faceSet, "Add a firing system and click the breech face").at("tab:Firing|firing:add").onTab(2).doIt(helpFace),
        Step("The muzzle", "Click Place muzzle, then click the front end of the barrel.").check(muzzleSet, "Place the muzzle").at("firing:muzzle").onTab(2).doIt(helpMuzzle),
        Step("The chamber", "Set Chamber to your barrel, so the round goes into the barrel and not the frame.").check(chamberSet, "Choose the barrel as the chamber").at("firing:chamber").onTab(2).doIt(helpChamber),
        Step("Loaded by hand", "Set Feeds from to Loaded by hand, and set Feeding to Realistic so the round and its empty case are real objects.").check(handFed, "Loaded by hand, realistic rounds").at("firing:feeding|firing:physical").onTab(2).doIt(helpFeed),
        Step("The ejector", "Draw a small block just under the bolt's bottom edge, near the back end of its travel, and tick Fixed. As the bolt flies back, the bottom of the case's rim hits it and the case flips out.").check(newFixed, "Draw the ejector and tick Fixed").at("tool:Rectangle|part:fixed").onTab(0).doIt(helpEjector),
        Step("The trigger", "A gun needs fire control: a trigger, a sear and a hammer or striker. You can draw them all, or let a part carry them. Click the frame and tick Fire control (in the Part tab, under What it is).").check(fcgSet, "Tick Fire control on the frame").at("part:fcg|part:fixed").onTab(0).doIt(helpFcg),
        Step("Fire!", "Go to the test bench and press Space. Watch the bolt blow open and the empty case fly out (the shot is slowed down for you).").check(fired, "Press Space on the test bench").at("mode:test|fire"),
        Step("Load the next round", "Grab one of the rounds lying on the bench (L adds more). Drag it into the open action, just in front of the bolt and in line with the barrel: it snaps into place. Then drag the bolt forward to close it.").check(reloaded, "Load a round and close the bolt").bench(),
        Step("Fire again", "You built a working gun. Fire it again!\n\nIdeas for next time: a spring to close the bolt by itself (then a catch to hold it open while you load), a magazine, or a trigger you draw. The Working actions lessons build real self-loaders step by step.").check(fired, "Fire").at("fire"),
    }},
    // ---------------------------------------------------------------- (0.10.19) whole guns, one small step at a time
    {"gun_pistol", "Build a pistol", "A self-loading pistol that feeds itself from a magazine. About 12 small steps, each with Do it for me.", "blank", {
        Step("What you'll build", "A simple blowback pistol in 9 mm: a barrel, a heavy slide that the shot pushes back, a spring that brings it home, a magazine it feeds from, an ejector to throw the empty cases out, and a grip.\n\nGo one step at a time. Each step says exactly what to do, and if it doesn't come out right, Do it for me puts that piece in for you.").designer().side(),
        Step("1. The barrel", "Pick Barrel in the tool rail on the left. Press on the frame's top, about halfway along, and drag to its front end. You get a round barrel with a chamber cut for a 9 mm round. Its back end is where the round sits.").builds("pistol", "barrel", "Draw a barrel").at("tool:Barrel"),
        Step("2. The slide", "Pick Block. Draw the slide behind the barrel, about 60 mm long: its front edge touching the barrel's back end, its top a little above the barrel, and its bottom edge just below the barrel's middle line (about 1 mm). That low edge is what pushes the next round out of the magazine.\n\nThen, in the Part tab, untick Fixed (it has to move) and set Mass to about 560 g. A heavy slide stays shut long enough for the bullet to leave.").builds("pistol", "bolt", "Draw the slide").at("tool:Rectangle|part:fixed|part:mass").onTab(0),
        Step("3. Let it slide", "Pick Track. Click the middle of the slide, then click about 40 mm behind it. The slide can now run back that far and no further.").builds("pistol", "track", "Add a track").at("tool:Track"),
        Step("4. The recoil spring", "Pick Spring. Click the slide's back end, then click the frame about 70 mm further back. The spring pulls the slide home after every shot.").builds("pistol", "spring", "Add a spring").at("tool:Spring"),
        Step("5. It's the bolt", "Click the slide and tick Bolt in the Part tab. That tells the gun this is the part that closes behind the round.").builds("pistol", "mark", "Tick Bolt on the slide").at("part:bolt").onTab(0),
        Step("6. Feeding", "Open the Operation tab. Set Feeds from to Magazine, and Feeding to Realistic: every round and every case is a real object that the parts push around.").builds("pistol", "feeding", "Feed from a magazine, realistically").at("firing:feeding|firing:physical").onTab(2),
        Step("7. The trigger", "Click the frame and tick Fire control in the Part tab. The frame now carries a trigger, sear and striker without you drawing them (you can draw your own later).").builds("pistol", "fcg", "Tick Fire control on the frame").at("part:fcg").onTab(0),
        Step("8. The magazine", "Pick Block and draw the magazine under the slide: its top edge about 3 mm above the barrel's middle line, its front edge just behind the barrel, about 35 mm wide and 80 mm tall.\n\nWith it selected, open the Operation tab and press Make ... a magazine, then tick Fit to cartridge. It's reshaped round ten 9 mm rounds, with feed lips at the top and a well it slides into from below.").builds("pistol", "magazine", "Make the magazine").at("tool:Rectangle|mag:make|mag:fit").onTab(2),
        Step("9. A hole for it", "The magazine passes through the frame (magazines are held by their well, so this is only for looks). Pick Holes, choose the rectangle on the right, set it to go right through, and cut a slot through the frame around the magazine.").builds("pistol", "well", "Cut the slot").at("tool:Carve|carve:shape|carve:through"),
        Step("10. The ejector", "Pick Block and draw a small block, about 4 mm long and 6 mm tall, just under the slide's bottom edge and just behind the magazine's top round. Tick Fixed.\n\nThe slide flies back holding the empty case by its rim. When the rim hits this block, the case spins out.").builds("pistol", "ejector", "Draw the ejector").at("tool:Rectangle|part:fixed").onTab(0),
        Step("11. The grip", "Pick Outline and click four corners for a grip under the frame, just behind the magazine, slanting back a little. Tick Fixed. (You can shape it properly later: round its corners, change its material in the Look tab.)").builds("pistol", "grip", "Draw a grip").at("tool:Polygon|part:fixed").onTab(0),
        Step("12. Fire it!", "Open the test bench and press Space a few times. Watch the slide fly back, the case spin out, and the next round go in by itself. It's slowed down so you can see it.").check(firedThree, "Fire three shots on the test bench").at("mode:test|fire"),
        Step("13. Reload", "Shoot it dry, then press R for a fresh magazine and keep going. You built a working pistol!\n\nNext: make it yours. Shape the slide, add a trigger guard, pick colours and finishes in the Look tab, and take it to the range. The Working actions lessons show locked actions for stronger rounds.").check(fired, "Fire again").at("fire").bench(),
    }},
    {"gun_rifle", "Build a bolt-action rifle", "A rifle you work by hand, fed from a built-in magazine. About 15 small steps, each with Do it for me.", "blank", {
        Step("What you'll build", "A bolt-action rifle in 5.56 mm. You fire it, lift the bolt, pull it back to throw out the case, and push it forward to load the next round from its magazine. Nothing moves on its own: your hand does it all.\n\nGo one step at a time. If a step doesn't come out right, Do it for me puts that piece in for you.").designer().side(),
        Step("1. The barrel", "Pick Barrel in the tool rail. Press on the frame's top about two thirds of the way back and drag well past its front end: a rifle wants a long barrel.").builds("rifle", "barrel", "Draw a barrel").at("tool:Barrel"),
        Step("2. A rifle round", "Click the barrel. In the Part tab, its Barrel section has Chambered for: pick 5.56x45mm. The barrel is reshaped for the longer round.").builds("rifle", "cartridge", "Chamber it for 5.56x45mm").at("barrel:cart").onTab(0),
        Step("3. The bolt", "Pick Block. Draw the bolt behind the barrel, about 110 mm long: its front edge touching the barrel's back end, its top a little above the barrel's middle line, its bottom edge about 2.5 mm below it. Untick Fixed.").builds("rifle", "bolt", "Draw the bolt").at("tool:Rectangle|part:fixed").onTab(0),
        Step("4. Let it slide", "Pick Track. Click the middle of the bolt, then click about 80 mm behind it: far enough back to clear the round's whole length.").builds("rifle", "track", "Add a track").at("tool:Track"),
        Step("5. It's the bolt", "With the bolt selected, tick Bolt in the Part tab.").builds("rifle", "mark", "Tick Bolt").at("part:bolt").onTab(0),
        Step("6. Make it turn and lock", "Open the Operation tab and, in its Bolt section, press Turning bolt. The bolt gets a handle, turns 90 degrees, and its lugs lock it shut while the handle is down.").builds("rifle", "turnbolt", "Make it a turning bolt").at("bolt:turn").onTab(2),
        Step("7. Feeding", "In the Operation tab set Feeds from to Magazine and Feeding to Realistic.").builds("rifle", "feeding", "Feed from a magazine, realistically").at("firing:feeding|firing:physical").onTab(2),
        Step("8. The trigger", "Click the frame and tick Fire control in the Part tab.").builds("rifle", "fcg", "Tick Fire control on the frame").at("part:fcg").onTab(0),
        Step("9. The magazine", "Pick Block and draw the magazine under the bolt: its top edge about 2 mm above the barrel's middle line, its front edge about 18 mm behind the barrel, about 65 mm wide and 70 mm tall.\n\nIn the Operation tab press Make ... a magazine, then set Magazine to Built in (it stays in the rifle; you load it from the top), Capacity to 5, and tick Fit to cartridge.\n\nA built-in box is loaded with stripper clips: on the test bench, open the bolt and press R, and a clip of five sits over the magazine while your thumb pushes the rounds down. Loaded with sets it, and Rounds per clip how many a clip holds.").builds("rifle", "magazine", "Make the magazine").at("tool:Rectangle|mag:make|mag:kind|mag:fit").onTab(2),
        Step("10. Let go early", "Still in the Magazine section, set Lips let go at to 15%. A long rifle round held by the lips too long is still low when its nose reaches the barrel, and it jams. Let go early, it can climb into the chamber.").builds("rifle", "lips", "Lips let go at 15%").at("mag:release").onTab(2),
        Step("11. A hole for it", "Only for looks (magazines pass through parts): pick Holes, the rectangle, right through, and cut a slot in the frame around the magazine.").builds("rifle", "well", "Cut the slot").at("tool:Carve|carve:shape|carve:through"),
        Step("12. The feed ramp", "Pick Outline and click a small wedge just under the barrel's back end: its front edge against the barrel, its top sloping down toward the magazine over about 14 mm. Tick Fixed. The bullet's nose rides up it into the chamber.").builds("rifle", "ramp", "Draw the feed ramp").at("tool:Polygon|part:fixed").onTab(0),
        Step("13. The ejector", "Pick Block and draw a small block, about 4 mm long and 6 mm tall, just under the bolt's bottom edge, just behind the magazine's top round. Tick Fixed. As you pull the bolt back, the case's rim hits it and the case flips out.").builds("rifle", "ejector", "Draw the ejector").at("tool:Rectangle|part:fixed").onTab(0),
        Step("14. The stock", "Pick Outline and click the corners of a stock behind the frame, from the back of the frame down and back to a butt about 260 mm behind. Tick Fixed.").builds("rifle", "stock", "Draw a stock").at("tool:Polygon|part:fixed").onTab(0),
        Step("15. Fire and work it", "Open the test bench and press Space. Then press B to work the bolt (or drag its handle up, back, forward and down yourself), and fire again.").check(firedTwice, "Fire, work the bolt, fire again").at("mode:test|fire"),
        Step("16. Done", "You built a bolt-action rifle! Press T to top up its magazine.\n\nNext: give it sights (Operation tab), shape the stock, pick wood and blued steel in the Look tab, and take it to the range.").check(fired, "Fire it again").at("fire").bench(),
    }},
    // ================================================================ building
    {"moretools", "More building tools", "Barrels, holes, measuring, the knife, mirrors, free 3D shaping, and keeping parts for later.", "blank", {
        Step("Barrel", "Pick Barrel, choose a kind in the strip beside the tools (rifled or smoothbore, bored through for cartridges; or a musket), and drag from the breech end to the muzzle. You get a round barrel with a bore and a chamber cut for its cartridge. It also sets where the round sits and where the muzzle is.").check(newBarrel, "Draw a barrel").at("tool:Barrel|barrel:kinds").designer().side(),
        Step("Holes", "Pick Holes and choose the cutter on the right: circle, half circle, rectangle, triangle or a round-over, and how deep. On the part, press and drag to size it (or just click for the size on the right), then move the mouse to turn it and click again to cut. Esc cancels. Holes are real: parts pass through them.").check(newCarve, "Cut a hole").at("tool:Carve|carve:shape"),
        Step("Change a hole", "Every hole is listed in its part's panel: change its size, depth or place there, or drag its dot in the view. Turn the view to cut from the top, the end or the far side.").at("carves:list").onTab(0),
        Step("Measure", "Pick Measure and drag between two points: the length, how far across and up, and the angle. It snaps to corners and joints.").check(measuredIt, "Measure something").at("tool:Measure"),
        Step("Knife", "More > Knife cuts parts into separate pieces along a line you drag. Delete the offcut to cut a notch.").check(newPart, "Cut a part with the knife").at("tool:Knife"),
        Step("Mirror", "The Part tab's Mirror section makes a mirrored copy over the middle of the gun, a face, an end, or a plane you save (front to back, top to bottom, or side to side). The copy is live: change either one and the other follows. Flip it here turns the part itself over.").check(newMirror, "Make a mirrored copy").at("part:otherside|tool:Mirror").onTab(0),
        Step("Shape it freely", "For shapes no block can make: pick a part and press G (or More > 3D vertices). Drag any corner anywhere, Shift-click faces and push them out together (E), join corners (M), or add a ring of corners round it. G again goes back.").check(meshing, "Press G on a part").at("tool:3D vertices"),
        Step("Copy, paste and keep", "Ctrl+C and Ctrl+V copy a part with its welded pieces and joints. Save to my parts keeps it for any gun (Parts in the top bar). Parts also has ready-made mechanisms: a toggle, a lever and a cam, already pinned and sprung.").at("file:parts"),
    }},
    {"layers", "Layers and reference pictures", "Keep the insides apart from the outside, and trace over a photo of the real thing.", "blank", {
        Step("Layers", "The Layers tab sorts parts into layers, so you can build a receiver round the insides without grabbing them by mistake. New layer makes one; the layer you click is where new parts go.").check(newLayer, "Make a new layer").at("tab:Layers").onTab(3).designer(),
        Step("Hide, fade, lock", "Each row's eye shows a layer, fades it (see-through, can't be picked) or hides it. The lock stops its parts being picked. Work on this only fades the rest. The physics uses every part whatever you hide.").onTab(3),
        Step("Move parts between layers", "Pick a part, then press the arrow on a layer's row to move it (and its welded pieces) there. The Part tab's Layer box does the same.").onTab(3),
        Step("Reference pictures", "The picture button at the bottom puts a photo or drawing behind your work. Load a picture of the real gun from the side.").check(refsOpen, "Open Reference pictures").at("dock:refs"),
        Step("Real size, level, in place", "Then three steps in that window: click both ends of something you know the length of and type it; click two points along the bore to level it; drag it so the barrel lines up. A picture from above goes in the Top view.").at("dock:refs"),
        Step("Trace it", "Trace a part over it starts the Outline tool: click round the shape in the photo, and it's a part at the real size.").at("dock:refs|tool:Polygon"),
    }},
    {"looks", "Colours, materials and finishes", "Make it look like the real thing: colour, material, wood grain and steel, wear, glow, engravings.", "blank", {
        Step("The Look tab", "Pick a part and open the Look tab. With nothing picked, it offers whole-gun changes.").onTab(6).show("frame").designer(),
        Step("Colour", "Pick a colour for the part, or one of the swatches.").check(recoloured, "Change a part's colour").at("look:colour").onTab(6),
        Step("Material", "Steel, aluminium, wood, polymer, brass, titanium... A part's material sets its weight and how it slides on other parts (and, in Career, what it costs to make). Change a bolt from steel to aluminium and it flies back much faster.").check(newMaterial, "Change a part's material").at("look:material").onTab(6),
        Step("Finish", "A finish lays a surface over the colour: wood grains, brushed or bead-blasted steel, parkerizing, stippled polymer, rubber, or a picture of your own. Relief makes it bumpy in the light. Picture size and angle line it up.").check(finished, "Give a part a finish").at("part:surface").onTab(6),
        Step("Rust and grime", "From factory new to a rusty barn find: pits and orange rust on steel, green on brass, cracks in wood and plastic. Worn parts grip a little harder in the physics. Whole gun does every part, Clean the gun takes it off.").check(worn, "Wear a part").at("look:wear").onTab(6),
        Step("Glow", "Glow makes a part shine by itself, like tritium sight dots or glow paint, and casts a little light on the range.").check(glowing, "Make a part glow").at("look:glow").onTab(6),
        Step("Engrave", "More > Engrave draws on any face like a pen. Switch to Text for roll marks and serial numbers. Engravings are for looks only.").check(newMark, "Engrave a part").at("tool:Engrave"),
        Step("Ammo counter", "Any flat part can show the rounds left in glowing digits (Part tab, What it is > Ammo counter), with its own face, size, colour, and a bar or percentage.").check(counterMade, "Make a part an ammo counter").at("part:counter").onTab(0),
    }},
    // ================================================================ making it fire
    {"breech", "Barrel, breech and cartridge", "Where the round sits, what it fires, and guns with more than one barrel.", "barrel", {
        Step("The Operation tab", "Everything about the shot lives in the Operation tab: barrels and chambers, the cartridge, sights, feeding and the magazine, the bolt, fire control and gas.").at("tab:Firing").onTab(2).designer(),
        Step("Barrels set it up", "This lesson starts with a barrel drawn by the Barrel tool. It sets everything for you: where the back of the round sits (the breech face), the chamber and the muzzle. Draw another and the gun has two chambers; each can take its own cartridge.").at("tool:Barrel"),
        Step("By hand", "Without the Barrel tool, add a firing system and place the breech face and the muzzle yourself (red marks in the view), then pick which part is the chamber.").at("firing:breechface|firing:add").onTab(2),
        Step("The cartridge", "Pick a round here: pistol, rifle, shotgun and rimfire rounds, even rockets and cannon shells. Or click ... to design your own: the case, the bullet's shape, weight and speed.").check(newCartridge, "Choose another cartridge").at("firing:cartridge").onTab(2),
        Step("In 3D", "Design it in 3D turns the round in your hands, cut in half to show the powder and the bullet's core, with handles on its outline to drag.").check(round3dOpen, "Open the round in 3D").at("firing:round3d").onTab(2),
        Step("Closed to fire", "The gun only fires when the breech is closed up on a round, back where you drew it. If it won't fire, the panel on the bench says why."),
    }},
    {"feeding", "Feeding and magazines", "How rounds get from a magazine into the chamber.", "barrel", {
        Step("Ways to feed", "Feeds from: a Magazine (removable or built in), a Built-in counter (the simple way: no feeding parts at all), or Loaded by hand, one round at a time.").at("firing:feeding").onTab(2).designer(),
        Step("Any part can be a magazine", "Draw a part to hold the rounds, pick it, and press Make it a magazine (Operation tab). It gets a magazine well: the green line it slides in along.").check(newMagazine, "Make a part a magazine").at("mag:make").onTab(2),
        Step("Removable or built in", "Removable: you swap it. Built in: part of the gun, like an internal box or a tube, loaded in place. Fit to cartridge shapes the body, lips and follower round the round for you.").at("mag:kind").onTab(2),
        Step("The round path", "The rounds sit along a path you can drag (the dots on a picked magazine): side by side, staggered, curved, or nose to tail in a tube. Tubes push each round out of the mouth onto whatever you drew, like a pump's lifter.").at("mag:roundpath").onTab(2),
        Step("Lips and spring", "The magazine's spring lifts each round up to the lips. Too weak, and the bolt comes back before the round is up: a failure to feed. The lips set the angle the round leaves at.").at("mag:lips|mag:spring").onTab(2),
        Step("Realistic or simple", "Realistic: every round and case is a real object, and your lips, feed ramp, chamber, extractor, ejector and port decide whether it works. Simple: once the action is open far enough the next round goes straight in. Start simple, go realistic when the parts are right.").at("firing:physical").onTab(2),
        Step("Bolt catch", "Holds open when empty catches the bolt or slide back after the last round. On the bench K lets it go.").at("firing:boltcatch").onTab(2),
    }},
    {"extraction", "Extraction and ejection", "Getting the empty case out.", "barrel", {
        Step("The extractor", "When the breech closes, a hook grabs the rim of the round. It comes with the breech face, so there's nothing to draw. Rounds and cases > Extractor says which edge of the rim it grips: the top, the bottom, or away from the magazine.").at("firing:physical").onTab(2).designer(),
        Step("The ejector", "As the breech runs back, the empty case hits a fixed part you draw on the other edge of the rim and flips out. Move it, and the case goes somewhere else."),
        Step("The port", "The case has to escape through a hole in the gun (the Holes tool). Too small or in the wrong place, and it gets stuck: a failure to eject. Watch where cases go on the bench, and cut the port there."),
    }},
    {"firecontrol", "Triggers and fire control", "Let a part carry the trigger, hammer and sear, or draw every piece.", "barrel", {
        Step("A gun needs fire control", "A trigger, a sear that holds the hammer or striker, and something to let it go. Without fire control the gun won't fire at all.").designer(),
        Step("The easy way", "Pick a part (the frame is fine) and tick Fire control in the Part tab, under What it is. That part now carries a trigger, sear and hammer you don't have to draw, and the action still has to cock it.").check(fcgSet, "Tick Fire control on a part").at("part:fcg").onTab(0).doIt(helpFcg),
        Step("Safe, semi, burst, auto", "Under it, Selector sets which positions the gun has. On the bench and the range J turns it (or a lever you drew, if you set one up).").onTab(0),
        Step("Drawn parts", "In the Operation tab's Fire control, Drawn parts means you build the striker or hammer, the sear and the trigger yourself, out of real parts on pins and springs. It fires when your part hits the primer hard enough.").at("firing:control").onTab(2),
        Step("Open bolt", "Open bolt: the sear holds the bolt back, and the trigger lets it fly forward to strip, chamber and fire a round as it closes. Most submachine guns work this way.").at("firing:control").onTab(2),
    }},
    {"operating", "Locking the breech", "Why strong rounds need the breech locked, and the ways to do it.", "barrel", {
        Step("Blowback", "Small rounds can use blowback: a heavy bolt and a spring hold the breech shut just long enough. Strong rounds would blow it open too early, so they need it locked for a moment.").designer(),
        Step("Recoil", "Barrel and slide can recoil together, locked, then part: short recoil (a few millimetres) or long recoil (the whole way). No special joints, just shapes, tracks and cams."),
        Step("Turning and straight pull", "Rifles often turn the bolt to lock it. Tick Bolt on the part, then the Operation tab's Bolt section sets how far it turns, its lugs and its handle, or makes it a straight pull.").at("tab:Firing").onTab(2),
        Step("Gas", "Gas drills a port in the bore: the gas behind the bullet pushes a part you drew (a piston, or a carrier) until it has moved its stroke. Give that part a spring to bring it back, and let it unlock the breech.").at("firing:gas").onTab(2),
        Step("Build them", "The Working actions lessons build each of these step by step, with a Do it for me at every step: blowback, short recoil, long recoil, bolt action, gas, and gas with a rotating bolt."),
    }},
    {"sights", "Sights", "Where your eye goes when you aim, and where the bullets meet the line.", "barrel", {
        Step("A sight line", "Without sights you look just over the top of the gun. With them, your eye sits on the line through the rear and front sight, and the gun is sighted in so the bullets meet it.").designer().side(),
        Step("Turn them on", "In the Operation tab, open Sights and tick Aim along a sight line. Lay it along the top of the gun puts both sights on the top, the rear over the breech and the front just behind the muzzle.").check(sightsOn, "Tick Aim along a sight line").at("firing:sights").onTab(2),
        Step("Drag them", "The two green dots in the view are the sights: drag them onto the notch and post you drew. Off to the side moves the line across the gun, like sights set to the left of a top magazine.").at("firing:sights").onTab(2),
        Step("Sighted in", "Sighted in at is the distance where the bullet meets the line exactly. Nearer or further, it lands a little high or low."),
    }},
    // ================================================================ testing and playing
    {"bench", "The test bench", "Work the gun by hand, load it, fire it, clear jams.", "blank", {
        Step("Hands on", "On the bench everything moves for real. Drag any moving part: rack the slide, pull the trigger, pick up rounds. Shift-drag moves what you hold across the gun; the mouse wheel nudges it.").bench(),
        Step("Fire", "Space or the FIRE button pulls the trigger. Hold it for full-auto guns. J turns the selector.").at("fire"),
        Step("Magazines", "M drops the magazine. N puts a fresh one on the bench: drag it up into the gun. T tops up every magazine. R reloads the quick way (or plays your reload animation).").at("bench:section|bench:newmag"),
        Step("Loading rounds", "L puts a loose round on the bench. Drag it onto the top of a magazine, or into an open chamber. A gun with no magazine loads by hand: R puts a round straight into the open chamber.").check(roundsHandled, "Press L"),
        Step("Work the action", "B works the action for you (your Work the action animation, or one made from your parts). K locks the slide back, and lets it go."),
        Step("Jams", "If it jams, the panel says why. Clear it like a real gun: rack the slide, or drag the stuck case out. Backspace restarts the test."),
        Step("Wiggle", "Wiggle is the bench without the shooting: the gun's parts move but nothing is loaded or fired. Use it while you build the mechanism.").at("mode:wiggle"),
    }},
    {"reliability", "Reliability testing", "Fire hundreds of rounds and see how often it jams.", "blank", {
        Step("Run it", "This fires your gun over and over in the background, clearing jams like a shooter would.").at("bench:reliability").bench(),
        Step("Like real shooting", "Every shot is a little different: hotter or weaker rounds, a dirtier action, a firmer or looser grip."),
        Step("Read the result", "You get the jam rate and what kind of jams. Hover a jam type for what usually causes it. Change one thing and run it again to compare."),
    }},
    {"animations", "Posing and animations", "How the gun is held, and hands that reload, inspect and work the gun.", "blank", {
        Step("Pose mode", "On the test bench, Pose shows a body holding the gun. Everything about how it's held lives here, and the animations too.").check(posingNow, "Click Pose").at("mode:pose").bench(),
        Step("Three holds", "Aim, High ready (muzzle up, gun by the chest) and Low ready (muzzle down) are each posed on their own. Drag the dots to put the hands on the gun, the rings to turn them, and the arrows to slide them. The dot over the head moves the body.").at("pose:holds"),
        Step("Fingers", "Pick a fingertip or knuckle and drag it: the finger bends to put it there, within what a real hand can do. The mouse wheel over a finger's dot bends that joint. Fingers at the top of the view gives a slider for each joint.").check(poseChanged, "Move a finger").at("pose:fingers"),
        Step("Made for you", "Open Animations. Made for you builds a reload, an inspect and working the action from your gun's parts, with the hands kept out of the gun. Make the missing ones does them all; then change what you like.").at("anim:auto|anim:section"),
        Step("Edit an animation", "Tick Edit an animation. From now on the hands you drag belong to the animation, at the moment on its timeline.").check(editingAnim, "Tick Edit an animation").at("anim:edit|anim:section"),
        Step("Pick one", "Choose Reload. There's also Reload (empty), Inspect, Clear a jam, Work the action, and one for each control on the gun. Anything you don't animate just happens.").check(reloadPicked, "Choose Reload").at("anim:slot"),
        Step("Make a key", "Move the time slider to about 0.4 s, then drag a hand somewhere: a key is made there. The hands start and end in the aiming hold and move smoothly through your keys.").check(newKey, "Move the slider, then drag a hand").at("anim:time"),
        Step("Grip a part", "Put a hand on a moving part (a slide, a bolt) at a key and tick its grips its part. From that key the hand holds the part and moves it, through the physics, until a later key lets go. A slide pulled back too short really won't chamber a round.").at("anim:grip"),
        Step("Magazine moments", "A key can drop the magazine, put a fresh one in, lock the slide back, or strip a clip of rounds in, so a reload works without animating every piece.").check(newEvent, "Set a key's event").at("anim:mag"),
        Step("Play it", "Preview plays the hands alone. Play on the gun runs it for real, and the animation waits for the gun.").check(animPlayed, "Play on the gun").at("anim:play"),
        Step("A few versions", "+ New under Version makes another take of the same animation. The game picks one at random each time, so reloads don't look the same every time.").at("anim:versions"),
    }},
    {"range", "The firing range", "Take your gun out and shoot it: aiming, carrying, reloading, targets.", "blank", {
        Step("Save it first", "The range picks from your saved guns, so save yours (Save in the top bar) and give it a name.").at("file:save").designer(),
        Step("Go shooting", "On the main menu, Firing range: pick a map and your gun. Every part still moves for real, so it jams for real too, and you clear it the same way."),
        Step("Shooting", "Left mouse fires, right mouse aims down the sights (or over the top). Middle mouse points the gun without aiming, quick and close. R reloads (with your animation), B works the action, J turns the selector, I looks the gun over."),
        Step("Moving", "WASD walks, Shift sprints, Space jumps, C crouches, Z goes prone, Q and E lean. Crouching and prone steady your aim."),
        Step("Carrying it", "X carries the gun at high ready or low ready. H holsters it. Close to a wall the gun is pulled back and tipped up, like a real one."),
        Step("Around the range", "F uses things: gun spawners and weapon crates give you guns, ammo boxes fill you up, attachment crates fit attachments, doors open. G drops the gun in your hands. Esc opens the menu (night or day, restart)."),
    }},
    {"attachments", "Attachments", "Rails and mounts on your gun, and sights, lights, grips and more designed on their own.", "blank", {
        Step("Somewhere to fit them", "Attachments clamp onto rails or fit mount points on the gun. More > Rail draws a Picatinny rail along a part: drag along its top, as long as you want it.").check(newMount, "Add a rail or a mount").at("tool:Rail|tool:Mount").designer().side(),
        Step("Mount points", "More > Mount puts a point on a part's surface, of a kind you name: a bayonet lug, a muzzle thread, a sling loop. Attachments fit points of the same kind."),
        Step("Design an attachment", "New > A new attachment opens the attachment designer: draw it with the same tools as a gun. Its Attachment tab says what it is (a sight or scope, a grip, a stock, a bipod, a bayonet, a light, a laser, a muzzle brake or suppressor, a bigger magazine, a tripod) and how it mounts. Saved, it goes in your Attachments folder.").at("file:new"),
        Step("Scopes", "A scope's tab sets its lenses (drag the sight line's ends in the view), magnification and the reticle, drawn mark by mark. On the range you see through it, and the wheel zooms."),
        Step("Fit them", "On the test bench, Attachments shows your gun's rails and mount points: pick an attachment and click where it goes. It warns when things clash. Keep sets of them as loadouts.").at("bench:fitting"),
        Step("On the range", "Attachment crates on the range fit them too. T switches lights and lasers. A bipod's legs fold down from the Alt menu and steady the gun when they rest on something. Very heavy or long guns need a tripod: U sets it down, F gets you on it."),
    }},
    // ---- (0.10.6, the owner's backlog: "tutorials for working weapon systems") one lesson per way of working an action.
    // Every step can be done with the tools or by "Do it for me"; built the second way they fire 20 of 20 (tests).
    {"act_blowback", "Working actions: blowback", "The simplest self-loader: a heavy bolt and a spring, nothing locked.", "blank", {
        Step("Blowback", "Nothing locks the breech. The shot pushes the case back against the bolt, and the bolt's own weight holds it shut just long enough for the bullet to leave. Then it flies open, throws the case out, and its spring brings it home on the next round.\n\nIt suits pistol rounds. A strong rifle round would blow it open while the pressure's still high.").designer().side(),
        Step("The barrel", "Draw a long block in front of the frame for the barrel, and keep it Fixed: it's part of the frame and doesn't move.").builds("blowback", "barrel", "Draw a barrel").at("tool:Rectangle"),
        Step("A heavy bolt", "Draw the bolt behind the barrel, touching its back end, and untick Fixed. Make it heavy (Mass, about 450 g): the heavier it is, the longer it stays shut.").builds("blowback", "bolt", "Draw the bolt").at("part:mass"),
        Step("Let it slide", "Give the bolt a track to run back on (Track tool: click the bolt, then drag its way back, about 50 mm).").builds("blowback", "track", "Add a track").at("tool:Track"),
        Step("The recoil spring", "A spring from the bolt's back to the frame behind it, a little squeezed, pushes the bolt home and holds it there (Spring tool).").builds("blowback", "spring", "Add a spring").at("tool:Spring"),
        Step("Breech, muzzle and fire control", "In the Operation tab put the breech face on the bolt's front and the muzzle at the barrel's end, pick the barrel as the chamber, and let the frame carry the built-in trigger (Fire control group).").builds("blowback", "breech", "Set up the Operation tab").onTab(2).at("tab:Firing"),
        Step("Fire it", "On the test bench, press Space. The bolt blows back, the case flies, and it closes on the next round by itself.\n\nTry it lighter: it slams back harder. Too light and the case comes out while the pressure is still high.").check(fired, "Fire on the test bench").at("mode:test|fire"),
    }},
    {"act_shortrecoil", "Working actions: short recoil", "Barrel and slide recoil locked together for a few millimetres, then part.", "blank", {
        Step("Short recoil", "For stronger pistol rounds the breech is locked. Barrel and slide recoil together for a few millimetres, while the pressure drops; then the barrel is stopped and turned (or tipped) out of the slide, and the slide goes on alone.\n\nThis lesson turns the barrel, like the old Steyr pistols.").designer().side(),
        Step("Barrel", "Draw the barrel ahead of the frame.").builds("shortrecoil", "barrel", "Draw a barrel").at("tool:Rectangle"),
        Step("Slide", "Draw the slide behind it, touching its back, and untick Fixed. Lighter than a blowback bolt: the lock does the holding now.").builds("shortrecoil", "bolt", "Draw the slide").at("part:mass"),
        Step("Slide track", "A track for the slide, about 50 mm back.").builds("shortrecoil", "track", "Add a track").at("tool:Track"),
        Step("Recoil spring", "A spring from the slide to the frame behind it.").builds("shortrecoil", "spring", "Add a spring").at("tool:Spring"),
        Step("Operation tab", "Breech face on the slide's front, muzzle at the barrel's end, the barrel as the chamber, built-in fire control on the frame.").builds("shortrecoil", "breech", "Set up the Operation tab").onTab(2).at("tab:Firing"),
        Step("Free the barrel", "Pick the barrel, untick Fixed, and give it a short track: 5 mm back. In its How it moves section, tick Turns on the bore.").builds("shortrecoil", "barrelmove", "Free the barrel"),
        Step("The cam", "Turned by a cam: the frame turns the barrel as it goes back. Still for the first 1.5 mm, then 20 degrees by 4.5 mm.").builds("shortrecoil", "cam", "Add the cam"),
        Step("The lugs", "Locks to the slide: the barrel's lugs hold the slide until the barrel has turned 15 degrees. Then the slide is free to run back on its own.").builds("shortrecoil", "lug", "Lock it to the slide"),
        Step("Fire it", "Fire on the bench and watch: barrel and slide go back together, the barrel turns and stops, the slide goes on. Coming home, the slide pushes the barrel forward and the cam turns it back into its lugs.").check(fired, "Fire on the test bench").at("mode:test|fire"),
    }},
    {"act_longrecoil", "Working actions: long recoil", "Barrel and bolt go the whole way back together; the barrel returns first.", "blank", {
        Step("Long recoil", "Barrel and bolt stay locked for the whole run back. At the back the bolt turns and lets go, a catch holds it there while the barrel springs home (throwing the case off the bolt face), and then the bolt follows.\n\nIt's slow and kicks oddly, but it tames strong rounds.").designer().side(),
        Step("Barrel", "Draw the barrel ahead of the frame.").builds("longrecoil", "barrel", "Draw a barrel").at("tool:Rectangle"),
        Step("Bolt", "Draw the bolt behind it and untick Fixed.").builds("longrecoil", "bolt", "Draw the bolt"),
        Step("Bolt track", "A track for the bolt, about 60 mm back: the whole run.").builds("longrecoil", "track", "Add a track").at("tool:Track"),
        Step("Bolt spring", "A spring from the bolt to the frame behind it.").builds("longrecoil", "spring", "Add a spring").at("tool:Spring"),
        Step("Operation tab", "Breech face on the bolt, muzzle at the barrel's end, the barrel as the chamber, built-in fire control.").builds("longrecoil", "breech", "Set up the Operation tab").onTab(2).at("tab:Firing"),
        Step("Free the barrel", "Untick Fixed on the barrel and give it its own track, nearly as long as the bolt's, and its own spring to bring it home.").builds("longrecoil", "barrelmove", "Free the barrel"),
        Step("A turning bolt", "The bolt turns on the bore, and its lugs hold it to the barrel until it has turned 40 degrees.").builds("longrecoil", "boltturn", "Make the bolt turn and lock"),
        Step("The cam", "A cam in the frame turns the bolt 60 degrees, but only in the last 10 mm of its run: right at the back it unlocks.").builds("longrecoil", "cam", "Add the cam"),
        Step("The catch", "A Catch holds the bolt at the back until the barrel is home again (released by the barrel).").builds("longrecoil", "catch", "Add the catch"),
        Step("Fire it", "Fire on the bench: both go back, the barrel comes home alone, then the bolt follows and turns shut.").check(fired, "Fire on the test bench").at("mode:test|fire"),
    }},
    {"act_boltaction", "Working actions: bolt action", "A bolt you turn up, pull back, push forward and turn down.", "blank", {
        Step("Bolt action", "Nothing moves by itself: your hand does the work. The bolt's lugs lock it while it's turned down; turn it up and it slides back to throw the case out, then forward to push in the next round.").designer().side(),
        Step("Barrel", "Draw a rifle-length barrel ahead of the frame.").builds("boltaction", "barrel", "Draw a barrel").at("tool:Rectangle"),
        Step("Bolt", "Draw the bolt behind it and untick Fixed.").builds("boltaction", "bolt", "Draw the bolt"),
        Step("Bolt track", "A track for the bolt, a little longer than the round.").builds("boltaction", "track", "Add a track").at("tool:Track"),
        Step("Operation tab", "Breech face on the bolt, muzzle at the barrel's end, the barrel as the chamber, built-in fire control. Feeding: one round at a time by hand.").builds("boltaction", "breech", "Set up the Operation tab").onTab(2).at("tab:Firing"),
        Step("Make it a turn bolt", "Tick Bolt on the bolt, then in the Operation tab's Bolt section make it a turn bolt: it gets a handle, turns 90 degrees, and locks while it's down. That section also sets its lugs and how far it turns.").builds("boltaction", "turnbolt", "Make it a turn bolt").at("tab:Firing"),
        Step("Fire, work it, load it", "Fire on the bench. Then work it: drag the handle up and back (or press B), drop a round in (R), and push it home.").check(fired, "Fire on the test bench").at("mode:test|fire"),
    }},
    {"act_gas", "Working actions: gas operated", "Gas from the bore pushes a rod that unlocks and drives the bolt.", "blank", {
        Step("Gas", "A hole drilled in the barrel lets some of the gas behind the bullet push a part back: an operating rod. Its first move frees the bolt's lock; then it drives the bolt back. By then the bullet has gone, so a strong round can be locked as long as it needs.").designer().side(),
        Step("Barrel", "Draw the barrel ahead of the frame.").builds("gas", "barrel", "Draw a barrel").at("tool:Rectangle"),
        Step("Bolt", "Draw the bolt behind it, with a nose standing up over the barrel for the rod to push on, and untick Fixed.").builds("gas", "bolt", "Draw the bolt"),
        Step("Bolt track", "A track for the bolt, about 50 mm back.").builds("gas", "track", "Add a track").at("tool:Track"),
        Step("Recoil spring", "A spring from the bolt to the frame behind it.").builds("gas", "spring", "Add a spring").at("tool:Spring"),
        Step("Operation tab", "Breech face on the bolt, muzzle at the barrel's end, the barrel as the chamber, built-in fire control.").builds("gas", "breech", "Set up the Operation tab").onTab(2).at("tab:Firing"),
        Step("The operating rod", "Draw a short rod on top of the barrel, 2 mm ahead of the bolt's nose (that gap is free travel), on a track of its own with a light spring to bring it home. Make it the charging handle (Control: handle) so racking it works the gun.").builds("gas", "oprod", "Add the operating rod"),
        Step("The lock", "A Catch on the bolt that holds it shut, released by the rod moving 1.5 mm: the rod has to move before the bolt can.").builds("gas", "lock", "Add the lock"),
        Step("The gas port", "Firing > Gas: drill the port 45 mm up the bore, and pick the rod as the piston. Too small a port and it won't cycle; too big and it slams.").builds("gas", "port", "Drill the port").onTab(2).at("firing:gas"),
        Step("Fire it", "Fire on the bench: the rod jumps back, the lock lets go, the rod drives the bolt, and the springs bring both home.").check(fired, "Fire on the test bench").at("mode:test|fire"),
    }},
    {"act_gasrotating", "Working actions: gas with a rotating bolt", "Gas drives a carrier; a cam in it turns the bolt head to unlock.", "blank", {
        Step("Rotating bolt", "The way most modern rifles work. The bolt head locks into the barrel with lugs and turns to unlock. Gas pushes a carrier; a slot in the carrier turns the head as it starts back, then carries it along.").designer().side(),
        Step("Barrel", "Draw a rifle-length barrel ahead of the frame.").builds("gasrotating", "barrel", "Draw a barrel").at("tool:Rectangle"),
        Step("Bolt head", "Draw the bolt behind it and untick Fixed.").builds("gasrotating", "bolt", "Draw the bolt"),
        Step("Bolt track", "A track for the bolt, a little longer than the round.").builds("gasrotating", "track", "Add a track").at("tool:Track"),
        Step("Operation tab", "Breech face on the bolt, muzzle at the barrel's end, the barrel as the chamber, built-in fire control.").builds("gasrotating", "breech", "Set up the Operation tab").onTab(2).at("tab:Firing"),
        Step("The carrier", "Tick Bolt on it, then in the Operation tab's Bolt section make it a straight pull with a turning head. That draws a bolt body (the carrier) round the back of the bolt, with a cam slot that turns the head. Make the carrier heavier (about 280 g) and take its damping off: gas drives it now, not a hand.").builds("gasrotating", "straightpull", "Make the carrier").at("tab:Firing"),
        Step("Recoil spring", "A spring from the carrier (not the head) to the frame behind it.").builds("gasrotating", "spring", "Add a spring").at("tool:Spring"),
        Step("The gas port", "Firing > Gas: a port far up the bore (180 mm), and the carrier as the piston.").builds("gasrotating", "port", "Drill the port").onTab(2).at("firing:gas"),
        Step("Fire it", "Fire on the bench: the carrier moves, the head turns out of its lugs, both run back, and coming home the head turns shut again.").check(fired, "Fire on the test bench").at("mode:test|fire"),
    }},
    // ================================================================ bigger and stranger
    {"launchers", "Launchers, rockets and cannons", "Recoilless guns, rocket tubes, cannon shells and grenades, and the rounds inside them.", "barrel", {
        Step("Big rounds", "This lesson starts with a barrel. Pick a big round for it in the Operation tab: a 30 mm cannon shell, 37 mm solid shot, a 40 mm grenade, a 75 mm field gun shell, 57 or 84 mm recoilless rounds, 66 or 70 mm rockets, or a small hobby rocket.").check(newCartridge, "Pick a big round").at("firing:cartridge|tool:Barrel").onTab(2).designer().side(),
        Step("Recoilless", "A recoilless gun vents its gas out of the back, so the shot and the blast cancel out. Tick Vent behind the chamber: as wide as the bore, there's no kick. Narrower, it kicks; wider, the shot is slower and the gun is pushed forward.").check(venting, "Tick the vent").at("firing:vent").onTab(2),
        Step("Rockets", "A rocket tube is just a tube open at the back. The rocket's own motor pushes it on after it leaves, and its fins keep it pointing the right way.").at("firing:vent").onTab(2),
        Step("Inside the round", "Design it in 3D shows the round cut in half: the case, the powder, the explosive fill and its fuze, a rocket's motor and fins. Drag the handles to reshape it, and set how much explosive, what kind, and when it goes off.").check(round3dOpen, "Open the round in 3D").at("firing:round3d").onTab(2),
        Step("Heavy guns", "Barrels drawn with the Barrel tool don't count their bore as solid metal, so a launcher can still be carried. Over 15 kg or 1.5 m long, the gun needs a tripod on the range: U sets one down, F gets on it."),
        Step("Careful on the range", "Shells and rockets explode, and they hurt anyone close, you included. Never stand behind a recoilless gun or a rocket tube: the back-blast is dangerous, and a wall close behind you throws it back."),
    }},
    {"muzzle", "Muzzle loaders", "Powder, ball and cap: muskets and rifled muskets, loaded from the front.", "blank", {
        Step("A musket barrel", "Pick Barrel, choose Smoothbore musket or Rifled musket in the strip beside the tools, and drag it out. It's closed at the back by a plug and loaded from the muzzle.").check(newMuzzleBarrel, "Draw a musket barrel").at("barrel:kinds|tool:Barrel").designer().side(),
        Step("Bore and load", "In the barrel's panel: the bore (any size you like), the usual powder charge, the ball (a patched round ball, a Minie ball, or a conical bullet), and paper cartridges if you want them. A ball a little too big still goes down: soft lead.").onTab(0),
        Step("The cap", "A percussion cap on the nipple fires it. Drag the nipple's dot in the view to put it where your hammer falls. Give the gun fire control as usual.").at("part:fcg").onTab(0),
        Step("Load it on the bench", "On the bench, the Muzzle loading card loads it in order (R): powder, ball, ram, cap, then B cocks it. Or one step at a time, mistakes included: a double charge or a ball left halfway down bursts the barrel."),
    }},
    {"energy", "Energy weapons", "Sci-fi guns with no cartridge: plasma, laser bolts, beams, scatter shots and railguns.", "blank", {
        Step("A new energy weapon", "New > A new energy weapon starts one. It needs no cartridge, breech or feeding: shape it however you like.").check(energyOn, "Start an energy weapon").at("file:new").designer(),
        Step("What it shoots", "The Energy tab sets the kind (plasma, laser bolts, a beam, scatter, or a railgun), how many shots, how fast, how hard, and how far it spreads.").at("tab:Energy").onTab(2),
        Step("Power", "A battery part that slides out and is swapped (R), or its own power that recharges when you rest it.").at("tab:Energy").onTab(2),
        Step("Heat", "Every shot heats it. Too hot and it cuts out, or misfires; far too hot and it melts. Heat sinks, more surface and better materials (the space-age ones too) keep it cool: that's the real design problem.").at("tab:Energy").onTab(2),
        Step("Railguns", "New > A new railgun: magnets throw a metal slug down the rails. More magnet coils and longer rails make it faster; keeping it cool is the hard part. Any gun can become one too: New > An energy weapon made from this gun."),
    }},
    // ================================================================ maps
    {"maps", "Building a range", "Draw a shooting range from blocks and walk around it.", "map", {
        Step("Blocks", "Maps are built from solid blocks you draw, cut and paint, like the editors behind early-2000s shooters."),
        Step("Fly around", "Hold the right mouse button to look, and fly with WASD (Q and E down and up, Shift faster; the wheel while holding sets the speed). Middle-drag orbits, Shift+middle-drag slides the view, and the wheel zooms toward the mouse. V gives a top view."),
        Step("Draw a block", "Pick Box in the top bar and drag on the ground. Ramps, cylinders, stairs and other shapes are beside it.").check(newBlock, "Draw a block").at("maptool:1"),
        Step("Move and shape it", "With Select, drag a block to move it, or its arrows to move it one way only; drag the squares on its faces to resize it. Rotate turns it, Corners lets you drag its corners to any shape. H hollows a block into a room.").at("maptool:0"),
        Step("Paint", "Select a block (Ctrl+click for a single face), then click a material in the Textures tab, or give it a colour.").at("map:Textures"),
        Step("Things to use", "The rest of the top bar places things: where you start, lights, targets (some move), doors, gun spawners, ammo boxes, attachment crates, furniture, props and radios.").check(newThing, "Place something").at("maptool:6|maptool:11|maptool:16"),
        Step("Walk it", "Walk your range: WASD to move, Space to jump, C to crouch. Esc comes back.").at("map:walk"),
    }},
    };
    return L;
}

// the headings the lesson list is sorted under: the first lesson of each group
static const char* groupStarting(const char* id) {
    static const std::map<std::string, const char*> G = {
        {"camera", "Start here"}, {"moretools", "Building"}, {"breech", "Making it fire"}, {"act_blowback", "Working actions"},
        {"bench", "Testing and playing"}, {"launchers", "Bigger and stranger"}, {"maps", "Maps"}};
    auto it = G.find(id);
    return it == G.end() ? nullptr : it->second;
}

static bool currentStageDone() {
    if (A.tutLesson < 0 || A.tutLesson >= (int)lessons().size()) return false;
    const Lesson& L = lessons()[A.tutLesson];
    if (A.tutStep < 0 || A.tutStep >= (int)L.steps.size()) return false;
    const Step& st = L.steps[A.tutStep];
    return st.act && st.stage && actlessons::done(A.design, st.act, st.stage);
}
static void helpStage() {
    if (A.tutLesson < 0 || A.tutLesson >= (int)lessons().size()) return;
    const Lesson& L = lessons()[A.tutLesson];
    if (A.tutStep < 0 || A.tutStep >= (int)L.steps.size()) return;
    const Step& st = L.steps[A.tutStep];
    if (!st.act || !st.stage) return;
    if (A.mode != Mode::Build) setMode(Mode::Build);
    std::string why = actlessons::build(A.design, st.act, st.stage);
    if (!why.empty()) { toast(why.c_str()); return; }
    A.nextLabel = std::string("Lesson: ") + st.title;
    commit();
}

// ---------------------------------------------------------------- progress
static bool isDone(const char* id) {
    std::string s = "," + CFG.tutorialsDone + ",";
    return s.find(std::string(",") + id + ",") != std::string::npos;
}
static void markDone(const char* id) {
    if (isDone(id)) return;
    if (!CFG.tutorialsDone.empty()) CFG.tutorialsDone += ",";
    CFG.tutorialsDone += id;
    saveSettings();
}
int tutorialsDoneCount() { int n = 0; for (auto& l : lessons()) if (isDone(l.id)) n++; return n; }

// ---------------------------------------------------------------- anchors: where the widgets steps point at are
struct Anchor { ImVec2 a, b; int frame = -10; };
static std::map<std::string, Anchor> gAnchors;
bool tutAnchorAfter(bool r, const char* id) { tutAnchor(id); return r; }
void tutAnchor(const char* id) {
    if (A.tutLesson < 0) return;
    gAnchors[id] = {ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), ImGui::GetFrameCount()};
}

static TutState gWas;
static bool gStepDone = false;
static double gDoneAt = 0, gEnteredAt = 0;
static void enterStep(int s) {
    const Lesson& L = lessons()[A.tutLesson];
    A.tutStep = std::clamp(s, 0, (int)L.steps.size() - 1);
    const Step& st = L.steps[A.tutStep];
    if (A.screen == Screen::Workshop) {
        if (st.mode == 0 && A.mode != Mode::Build) setMode(Mode::Build);
        if (st.mode == 1 && A.mode != Mode::Test) setMode(Mode::Test);
        if ((st.part || st.spring) && A.mode == Mode::Test) setMode(Mode::Build);   // parts are shown in the designer
        if (st.part) {
            int i = A.design.bodyIndex(st.part);
            if (i >= 0) { A.sel = {1, i, -1}; A.selVs.clear(); gPanelTab = 0; }
        }
        if (st.spring)
            for (size_t j = 0; j < A.design.joints.size(); j++) {
                auto& jd = A.design.joints[j];
                if (jd.type == "spring" && (jd.a == st.spring || jd.b == st.spring)) { A.sel = {2, (int)j, -1}; A.selVs.clear(); gPanelTab = 0; break; }
            }
        if (st.tab >= 0) gPanelTab = st.tab;
        if (st.sideView && !A.ortho) { sideView(); fitView(); }
    }
    gWas = snapshot();
    gStepDone = false;
    gEnteredAt = GetTime();
}
static void startLesson(int i);
void startTutorial(int i) {
    if (i < 0 || i >= (int)lessons().size()) return;
    startLesson(i);
    if (const char* e = std::getenv("GUNSMITH_TUTSTEP")) {   // (automated screenshots)
        int k = std::atoi(e);
        if (std::getenv("GUNSMITH_TUTBUILT")) {   // the earlier steps' pieces made, as Do it for me makes them
            const Lesson& L = lessons()[i];
            for (int s = 0; s < k && s < (int)L.steps.size(); s++)
                if (L.steps[s].act && L.steps[s].stage) actlessons::build(A.design, L.steps[s].act, L.steps[s].stage);
            commit();
        }
        enterStep(k);
    }
}
static void startLesson(int i) {
    const Lesson& L = lessons()[i];
    A.showTutorials = false;
    std::string ex = L.example;
    if (ex == "map") enterMapEditor();
    else {
        if (A.screen != Screen::Workshop) enterWorkshop(false);
        if (A.mode != Mode::Build) setMode(Mode::Build);
        if (!ex.empty()) openExample(ex == "barrel" ? "blank" : ex.c_str(), (std::string("Opened a blank frame for the lesson \"") + L.title + "\". Ctrl+Z brings back your design.").c_str());
        if (ex == "barrel") addLessonBarrel();
    }
    A.tutLesson = i;
    enterStep(0);
}

// ---------------------------------------------------------------- the lesson list
void tutorialsWindow() {
    float s = CFG.uiScale;
    ImGui::GetBackgroundDrawList()->AddRectFilled({0, 0}, {(float)GetScreenWidth(), (float)GetScreenHeight()}, IM_COL32(8, 9, 11, 150));
    ImGui::SetNextWindowPos({GetScreenWidth() / 2.f, GetScreenHeight() / 2.f}, ImGuiCond_Always, {0.5f, 0.5f});
    ImGui::SetNextWindowSize({600 * s, std::min(720 * s, GetScreenHeight() - 60.f)});
    ImGui::Begin("##tutorials", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PushFont(gFontBold, 20.0f);
    ImGui::TextUnformatted("Tutorials");
    ImGui::PopFont();
    ImGui::SameLine();
    ImGui::TextDisabled("  %d of %d done", tutorialsDoneCount(), (int)lessons().size());
    ImGui::TextDisabled("Short lessons, a few minutes each. Start at the top, or pick what you need.");
    ImGui::Dummy({0, 4 * s});
    ImGui::BeginChild("##list", {0, -40 * s});
    int i = 0;
    for (auto& L : lessons()) {
        if (const char* g = groupStarting(L.id)) {   // (0.10.18) sorted under headings
            if (i) ImGui::Dummy({0, 6 * s});
            ImGui::PushFont(gFontBold, 0);
            ImGui::TextColored(colAccent(), "%s", g);
            ImGui::PopFont();
            ImGui::Separator();
        }
        ImGui::PushID(i);
        ImVec2 p = ImGui::GetCursorScreenPos();
        float w = ImGui::GetContentRegionAvail().x, wrapW = w - 48 * s;
        float bh = ImGui::CalcTextSize(L.blurb, nullptr, false, wrapW).y;   // (the blurb wraps: long ones were cut off)
        float h = 34 * s + bh;
        if (ImGui::Selectable("##l", false, 0, {w, h})) { uiTick(); startLesson(i); ImGui::PopID(); break; }
        auto* dl = ImGui::GetWindowDrawList();
        bool done = isDone(L.id);
        dl->AddText({p.x + 10 * s, p.y + 8 * s}, done ? ImGui::GetColorU32(colGood()) : ImGui::GetColorU32(ImGuiCol_TextDisabled),
                    done ? ICON_FA_CHECK : std::to_string(i + 1).c_str());
        dl->AddText(gFontBold, ImGui::GetFontSize(), {p.x + 38 * s, p.y + 7 * s}, ImGui::GetColorU32(ImGuiCol_Text), L.title);
        char steps[32];
        std::snprintf(steps, sizeof steps, "%d steps", (int)L.steps.size());
        dl->AddText({p.x + w - 10 * s - ImGui::CalcTextSize(steps).x, p.y + 7 * s}, ImGui::GetColorU32(ImGuiCol_TextDisabled), steps);
        dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), {p.x + 38 * s, p.y + 27 * s}, ImGui::GetColorU32(ImGuiCol_TextDisabled), L.blurb, nullptr, wrapW);
        ImGui::PopID();
        i++;
    }
    ImGui::EndChild();
    if (ImGui::Button("Close", {120 * s, 30 * s}) || IsKeyPressed(KEY_ESCAPE)) { uiTick(); A.showTutorials = false; }
    ImGui::End();
}

// ---------------------------------------------------------------- pointing at things
static void highlight(const char* targets) {
    if (!targets) return;
    std::string t = targets;
    int now = ImGui::GetFrameCount();
    float pulse = 0.5f + 0.5f * std::sin((float)GetTime() * 5.0f), s = CFG.uiScale;
    auto* fg = ImGui::GetForegroundDrawList();
    size_t at = 0;
    while (at <= t.size()) {
        size_t bar = t.find('|', at);
        std::string id = t.substr(at, bar == std::string::npos ? std::string::npos : bar - at);
        auto it = gAnchors.find(id);
        if (it != gAnchors.end() && it->second.frame >= now - 1) {
            ImVec2 a = it->second.a, b = it->second.b;
            float g = (3 + 3 * pulse) * s;
            fg->AddRect({a.x - g, a.y - g}, {b.x + g, b.y + g}, IM_COL32(233, 161, 59, (int)(120 + 135 * pulse)), 6 * s, 0, 2.5f * s);
            fg->AddRect({a.x - g - 3 * s, a.y - g - 3 * s}, {b.x + g + 3 * s, b.y + g + 3 * s}, IM_COL32(233, 161, 59, (int)(40 * pulse)), 8 * s, 0, 4 * s);
        }
        if (bar == std::string::npos) break;
        at = bar + 1;
    }
}

// ---------------------------------------------------------------- the lesson in progress
void tutorialPanel() {
    if (A.tutLesson < 0 || A.tutLesson >= (int)lessons().size()) return;
    const Lesson& L = lessons()[A.tutLesson];
    bool mapLesson = std::string(L.example) == "map";
    if (mapLesson != (A.screen == Screen::MapEditor) || A.screen == Screen::Menu) { A.tutLesson = -1; return; }  // left the lesson's screen
    if (mapLesson && ME.walking) return;
    const Step& st = L.steps[A.tutStep];
    bool last = A.tutStep + 1 >= (int)L.steps.size();
    if (std::getenv("GUNSMITH_TUTAUTO") && !gStepDone) {   // (automated checks: press "Do it for me", Next, and fire)
        if (st.helper) st.helper();
        else if (!st.done && !last && GetTime() - gEnteredAt > 0.3) { enterStep(A.tutStep + 1); return; }
        else if (st.done == fired && A.screen == Screen::Workshop) { if (A.mode != Mode::Test) setMode(Mode::Test); if (A.S && A.S->shots == gWas.shots) fireDown(); }
    }
    if (st.done && !gStepDone && st.done(gWas, snapshot())) { gStepDone = true; gDoneAt = GetTime(); uiTick(); }
    if (gStepDone && !last && GetTime() - gDoneAt > 1.2) { enterStep(A.tutStep + 1); return; }   // done: on to the next by itself
    if (!gStepDone) highlight(st.target);

    float s = CFG.uiScale, w = 400 * s;
    float x = mapLesson ? 10 * s : 92 * s;
    ImGui::SetNextWindowPos({x, GetScreenHeight() - 84 * s - (mapLesson ? 0 : dockHeight())}, ImGuiCond_Always, {0, 1});   // above the hint strip and messages
    ImGui::SetNextWindowSize({w, 0});
    ImGui::SetNextWindowBgAlpha(0.97f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8 * s);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {16 * s, 14 * s});
    ImGui::Begin("##tutstep", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                 ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing);
    // the lesson, and a dot per step
    ImGui::TextDisabled("%s", L.title);
    {
        float r = 3.5f * s, gap = 11 * s, dx = ImGui::GetWindowPos().x + w - 16 * s - gap * (L.steps.size() - 1) - r;
        float dy = ImGui::GetCursorScreenPos().y - ImGui::GetTextLineHeight() / 2 - 2 * s;
        auto* dl = ImGui::GetWindowDrawList();
        for (size_t k = 0; k < L.steps.size(); k++) {
            ImU32 c = (int)k < A.tutStep ? ImGui::GetColorU32(colAccent()) : (int)k == A.tutStep ? IM_COL32(255, 255, 255, 230) : IM_COL32(255, 255, 255, 50);
            dl->AddCircleFilled({dx + gap * k, dy}, r, c);
        }
    }
    ImGui::Dummy({0, 2 * s});
    ImGui::PushFont(gFontBold, 19.0f);
    ImGui::TextUnformatted(st.title);
    ImGui::PopFont();
    ImGui::Dummy({0, 2 * s});
    ImGui::PushTextWrapPos(w - 16 * s);
    ImGui::TextUnformatted(st.text);
    ImGui::PopTextWrapPos();
    if (st.tryIt) {
        ImGui::Dummy({0, 4 * s});
        if (gStepDone) ImGui::TextColored(colGood(), ICON_FA_CHECK "  Nice!");
        else ImGui::TextColored(colAccent(), ICON_FA_HAND_POINTER "  %s", st.tryIt);
    }
    if (st.helper && !gStepDone) {
        ImGui::Dummy({0, 2 * s});
        if (ImGui::SmallButton(ICON_FA_WAND_MAGIC_SPARKLES "  Do it for me")) { uiTick(); st.helper(); }
        if (tipHover()) ImGui::SetTooltip("Makes this step's part or setting for you, so you can carry on.");
    }
    ImGui::Dummy({0, 6 * s});
    if (A.tutStep > 0) { if (ImGui::Button(ICON_FA_ARROW_LEFT)) { uiTick(); enterStep(A.tutStep - 1); } ImGui::SameLine(); }
    bool next = false;
    bool primary = !st.tryIt || gStepDone;   // a step that only explains: Next is the thing to press
    if (primary) { ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.93f, 0.48f, 0.13f, 0.85f)); ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.1f, 0.07f, 0.02f, 1)); }
    if (ImGui::Button(last ? "Finish  " ICON_FA_CHECK : (primary ? "Next  " ICON_FA_ARROW_RIGHT : "Skip  " ICON_FA_ARROW_RIGHT))) next = true;
    if (primary) ImGui::PopStyleColor(2);
    ImGui::SameLine(w - 16 * s - ImGui::CalcTextSize("Lessons").x - ImGui::CalcTextSize(ICON_FA_XMARK).x - 4 * ImGui::GetStyle().FramePadding.x - ImGui::GetStyle().ItemSpacing.x);
    if (ImGui::Button("Lessons")) { uiTick(); A.showTutorials = true; }
    ImGui::SameLine();
    if (ImGui::Button(ICON_FA_XMARK)) { uiTick(); A.tutLesson = -1; }
    if (tipHover()) ImGui::SetTooltip("Close the lesson");
    if (next) {
        uiTick();
        if (last) { markDone(L.id); A.tutLesson = -1; toast(std::string("Finished \"") + L.title + "\"."); A.showTutorials = true; }
        else enterStep(A.tutStep + 1);
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
}
