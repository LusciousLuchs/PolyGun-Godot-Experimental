#include <map>
// Gunsmith3D - Build mode: editing operations and the drawing tools.
#include "app/refpics.hpp"
#include "app/units.hpp"
#include "imgui.h"
#include "app/settings.hpp"
#include "app/app.hpp"
#include "app/settings.hpp"
#include "carve.hpp"
#include "app/carvetool.hpp"
#include "app/engrave.hpp"
#include "app/scaletool.hpp"
#include "app/gfx.hpp"
#include "app/view.hpp"
#include "app/editor.hpp"
#include "mounts.hpp"
#include "app/faces.hpp"
#include "app/meshtool.hpp"
#include "app/gizmo.hpp"
#include "app/fonts.hpp"

#include <algorithm>
#include <set>
#include <cstdio>
#include <cmath>
#include <string>
#include <vector>

// ---------------------------------------------------------------- editing operations
bool splitReady() {
    static double last = -1;
    double now = GetTime();
    if (now - last < 0.2) return false;
    last = now;
    return true;
}
// (0.9.34, the owner's: springs are "quite difficult to configure when they're inside a gun") the spring or pin whose
// line on screen is under the mouse (within 6 px, or the coil's own radius), nearest first; -1 none. Springs and pins
// win over the parts around them, so one inside a slide can be clicked through it (Alt-click still picks the part).
int jointUnderMouse(Vector2 m) {
    const Design& D = A.design;
    int best = -1; float bd = 1e9f;
    for (int ji = 0; ji < (int)D.joints.size(); ji++) {
        const JointDef& j = D.joints[ji];
        auto shownPart = [&](const std::string& id) { int i = D.bodyIndex(id); return i < 0 || partPickable(D, D.bodies[i]); };
        if (!shownPart(j.a) || !shownPart(j.b)) continue;
        Vector2 a, b; float reach = 6;
        if (j.type == "spring" && j.kind != "leaf") {
            int ia = D.bodyIndex(j.a), ib = D.bodyIndex(j.b);
            float z = ia >= 0 ? bodyZ(ia) : ib >= 0 ? bodyZ(ib) : 0.f;
            a = toScreen(W3(curMM(j.a, j.pa), z)); b = toScreen(W3(curMM(j.b, j.pb), z));
            Vector2 e = toScreen(W3({curMM(j.a, j.pa).x, curMM(j.a, j.pa).y + j.coilDia / 2}, z));
            reach = std::max(reach, Vector2Distance(e, a));
        } else if (j.type == "pin") {
            if (j.pinHead == 4) continue;   // (hidden: picked from its dot or the list)
            V2 p = curMM(j.a, j.p);
            float z0 = 1e9f, z1 = -1e9f;
            for (const std::string& pid : jointParts(j)) for (const std::string* id : {&pid}) { int bi = D.bodyIndex(*id); if (bi < 0) continue; float c = bodyZ(bi), h = bodyDepth(D.bodies[bi]) / 2; z0 = std::min(z0, c - h); z1 = std::max(z1, c + h); }
            if (z0 > z1) continue;
            a = toScreen(W3(p, z0)); b = toScreen(W3(p, z1));
            Vector2 e = toScreen(W3({p.x, p.y + j.pinDia / 2}, z1));
            reach = std::max(reach, Vector2Distance(e, b));
        } else continue;
        double d2; sim::closestOnSeg({m.x, m.y}, {a.x, a.y}, {b.x, b.y}, &d2);
        float d = (float)std::sqrt(d2);
        if (d < reach && d < bd) { bd = d; best = ji; }
    }
    return best;
}
void cornerLimitToast() { toast(TextFormat("A part can have at most %d corners. Remove one (right-click a corner) to add another.", MAX_CORNERS)); }

void moveBody(int i, double dx, double dy) {
    BodyDef& d = A.design.bodies[i];
    for (auto& p : d.pts) { p.x += dx; p.y += dy; }
    for (auto& p : d.roundPath) { p.x += dx; p.y += dy; }
    if (d.gen.on) { d.gen.top.x += dx; d.gen.top.y += dy; for (auto& p : d.gen.pts0) { p.x += dx; p.y += dy; } }   // a fitted magazine moved, still fitted
    carve::moveCarves(d, dx, dy);
    mounts::moveMounts(d, dx, dy);
    if (d.swing.on) { d.swing.at.x += dx; d.swing.at.y += dy; }   // (its hinge goes with it)
    auto mv = [&](V2& p) { p.x += dx; p.y += dy; };
    for (auto& j : A.design.joints) {
        if ((j.type == "pin" || j.type == "weld") && j.a == d.id) mv(j.p);
        if (j.type == "track") { if (j.a == d.id) mv(j.p); if (j.b == d.id) for (auto& q : j.path) mv(q); }
        if (j.type == "magwell" && j.a == d.id) { mv(j.p); for (auto& q : j.path) mv(q); }
        if (j.type == "spring") { if (j.a == d.id) mv(j.pa); if (j.b == d.id) mv(j.pb); }
    }
    auto& br = A.design.breech;
    if (br.on) { if (br.breech == d.id && br.hasFace) mv(br.face); if (br.chamber == d.id && br.hasMuzzle) mv(br.muzzle); }
    for (HandHold* h : {&A.design.pose.firing, &A.design.pose.support, &A.design.pose.butt}) if (h->on && h->part == d.id) mv(h->at);
    if (br.on) for (auto& c : br.more) { if ((c.breech.empty() ? br.breech : c.breech) == d.id) mv(c.face); if (c.chamber == d.id && c.hasMuzzle) mv(c.muzzle); }
}
// Turn a part in the side view (about Z) by deg about c: its outline and cuts, and what's attached at points on it.
// ---------------------------------------------------------------- the selected part's rotation rings
// Z (toward you): turn it in the side view, with what's attached (as Turn does). X and Y: lean it out of the side
// view (its Tilt X and Tilt Y).
namespace {
Rings gPartR;
Design gPartSnap;
double gPartSign = 1;
bool partRingsShown() {
    return A.mode == Mode::Build && A.tool == Tool::Select && A.rotateMode && A.sel.kind == 1 && A.sel.idx >= 0 && A.sel.idx < (int)A.design.bodies.size()
        && A.dragKind == 0 && !A.faceDragging && !A.posing;
}
void partRingsSetup() {
    int i = A.sel.idx;
    V2 c = centroidOf(A.design.bodies[i]);
    gPartR.c = W3(c, bodyZ(i));
    gPartR.ax[0] = {1, 0, 0}; gPartR.ax[1] = {0, 1, 0}; gPartR.ax[2] = {0, 0, 1};
    gPartR.label[0] = "X "; gPartR.label[1] = "Y "; gPartR.label[2] = "Z ";
    ringsFit(gPartR, [](Vector3 w) { return toScreen(w); }, 65);
}
void partRingsApply(int axis, double deg) {
    int i = A.sel.idx;
    BodyDef& d = A.design.bodies[i];
    if (axis == 0) d.tiltX = std::remainder(d.tiltX + deg, 360.0);
    else if (axis == 1) d.tiltY = std::remainder(d.tiltY - deg, 360.0);   // (+ Tilt Y: its front toward you, the other way round the upright)
    else rotateBody(i, centroidOf(gPartSnap.bodies[i]), deg * gPartSign);
}
}  // namespace
bool gPartEnterHold = false;   // (Enter ended a turn: the held button does nothing more until let go)
std::string gRotTyped;   // degrees typed while turning a part on its rings (0.9.2)
bool partRingsInput(bool overUI) {
    ToScreen ts = [](Vector3 w) { return toScreen(w); };
    if (gPartR.axis >= 0) {
        bool enter = false;
        if (!ImGui::GetIO().WantCaptureKeyboard) {
            for (int c = GetCharPressed(); c; c = GetCharPressed())
                if (((c >= '0' && c <= '9') || c == '.' || (c == '-' && gRotTyped.empty())) && gRotTyped.size() < 12) gRotTyped += (char)c;
            if (IsKeyPressed(KEY_BACKSPACE) && !gRotTyped.empty()) gRotTyped.pop_back();
            enter = (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER)) && !gRotTyped.empty();
        }
        double deg = ringsDrag(gPartR, GetMousePosition(), IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL));
        if (!gRotTyped.empty()) {   // exactly the typed angle, the way the mouse turned it
            double v = std::atof(gRotTyped.c_str());
            deg = deg < 0 && v > 0 ? -v : v;
        }
        bool done = enter || !IsMouseButtonDown(MOUSE_BUTTON_LEFT) || A.sel.kind != 1 || A.sel.idx >= (int)gPartSnap.bodies.size();
        if (A.sel.kind == 1 && A.sel.idx < (int)gPartSnap.bodies.size()) { A.design = gPartSnap; partRingsApply(gPartR.axis, deg); }
        if (done) {
            static const char* axn[3] = {"Leaned", "Swung", "Turned"};
            if (A.sel.kind == 1 && A.sel.idx < (int)A.design.bodies.size()) A.nextLabel = std::string(axn[std::clamp(gPartR.axis, 0, 2)]) + " " + A.design.bodies[A.sel.idx].name + TextFormat(" %.1f\xc2\xb0", deg);
            gPartR.axis = -1; gRotTyped.clear(); commit();
            if (enter) gPartEnterHold = true;
        }
        return true;
    }
    if (gPartEnterHold) { if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) return true; gPartEnterHold = false; }
    gPartR.hot = -1;
    if (!partRingsShown()) return false;
    partRingsSetup();
    gPartR.hot = overUI ? -1 : ringsPick(gPartR, ts, GetMousePosition());
    if (gPartR.hot < 0 || !IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) return false;
    gPartSnap = A.design;
    if (gPartR.hot == 2) {   // which way turning goes on the screen: try a degree on its first corner
        int i = A.sel.idx;
        Vector3 c = gPartR.c;
        gPartSign = ringsSign([&](double v) {
            A.design = gPartSnap;
            if (v != 0) rotateBody(i, centroidOf(gPartSnap.bodies[i]), v);
            return W3(A.design.bodies[i].pts[0], bodyZ(i));
        }, c, gPartR.ax[2]);
        A.design = gPartSnap;
    }
    ringsBegin(gPartR, gPartR.hot, ts, GetMousePosition());
    return true;
}
// ---------------------------------------------------------------- move arrows on the picked corners (Select tool)
// Red along the gun, green up, blue across it (only for a part shaped in depth: those corners' depth). Every picked
// corner moves together; Ctrl or the snap steps by the grid.
namespace {
Arrows gCornerA;
std::vector<V2> gCornerOrig;
std::vector<double> gCornerZn, gCornerZf;
bool cornerArrowsShown() {
    if (!(A.mode == Mode::Build && A.tool == Tool::Select && (A.selMode == 1 || A.selMode == 2) && !A.rotateMode && A.sel.kind == 1 && A.sel.idx >= 0 && A.sel.idx < (int)A.design.bodies.size()
          && !A.selVs.empty() && !A.faceDragging && !A.posing && CFG.editArrows)) return false;
    const BodyDef& d = A.design.bodies[A.sel.idx];
    return !meshShaped(d) && d.pts.size() >= 3;
}
void cornerArrowsSetup() {
    int i = A.sel.idx;
    const BodyDef& d = A.design.bodies[i];
    V2 c{0, 0}; int n = 0;
    for (int v : A.selVs) if (v >= 0 && v < (int)d.pts.size()) { c.x += d.pts[v].x; c.y += d.pts[v].y; n++; }
    if (n) { c.x /= n; c.y /= n; }
    gCornerA.c = W3(c, bodyFront(i));
    gCornerA.ax[0] = {1, 0, 0}; gCornerA.ax[1] = {0, 1, 0};
    gCornerA.ax[2] = d.depthZn.size() == d.pts.size() && d.depthZf.size() == d.pts.size() ? Vector3{0, 0, 1} : Vector3{0, 0, 0};
    gCornerA.label[0] = "Along"; gCornerA.label[1] = "Up"; gCornerA.label[2] = "Depth";
    arrowsFit(gCornerA, [](Vector3 w) { return toScreen(w); }, 64);
}
}  // namespace
bool cornerArrowsInput(bool overUI) {
    ToScreen ts = [](Vector3 w) { return toScreen(w); };
    if (gCornerA.axis >= 0) {
        int i = A.sel.idx;
        if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT) || A.sel.kind != 1 || i < 0 || i >= (int)A.design.bodies.size()) { gCornerA.axis = -1; commit(); return true; }
        BodyDef& d = A.design.bodies[i];
        bool snap = (A.snapOn && !IsKeyDown(KEY_LEFT_ALT)) || IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
        double mm = arrowsDrag(gCornerA, GetMousePosition()) / U;
        if (snap) mm = snapv(mm, true);
        gCornerA.moved = mm * U;
        if (gCornerOrig.size() != d.pts.size()) return true;
        for (int v : A.selVs) {
            if (v < 0 || v >= (int)d.pts.size()) continue;
            d.pts[v] = gCornerOrig[v];
            if (gCornerA.axis == 0) d.pts[v].x += mm;
            if (gCornerA.axis == 1) d.pts[v].y -= mm;   // (the designer's y runs down the screen)
            if (gCornerA.axis == 2 && gCornerZn.size() == d.pts.size() && d.depthZn.size() == d.pts.size() && d.depthZf.size() == d.pts.size()) {
                d.depthZn[v] = gCornerZn[v] + mm; d.depthZf[v] = gCornerZf[v] + mm;
            }
        }
        return true;
    }
    gCornerA.hot = -1;
    if (!cornerArrowsShown() || A.dragKind != 0) return false;
    cornerArrowsSetup();
    gCornerA.hot = overUI ? -1 : arrowsPick(gCornerA, ts, GetMousePosition());
    if (gCornerA.hot < 0 || !IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) return false;
    const BodyDef& d = A.design.bodies[A.sel.idx];
    gCornerOrig = d.pts; gCornerZn = d.depthZn; gCornerZf = d.depthZf;
    arrowsBegin(gCornerA, gCornerA.hot, ts, GetMousePosition());
    return true;
}
void cornerArrowsDraw() {
    if (gCornerA.axis < 0 && (!cornerArrowsShown() || A.dragKind != 0)) return;
    if (A.sel.kind != 1 || A.sel.idx < 0 || A.sel.idx >= (int)A.design.bodies.size()) return;
    cornerArrowsSetup();   // (while dragging too: they follow the corners)
    arrowsDraw(gCornerA, [](Vector3 w) { return toScreen(w); }, "mm", 1 / U);
}
// ---------------------------------------------------------------- move arrows on a whole part (0.10.11)
// The owner's: "not being able to move parts on offset by just dragging them; not everyone wants to type in a number".
// Red along the gun, green up, blue across it (its Z offset): the whole welded piece moves; Ctrl or the snap steps.
namespace {
Arrows gPartA;
double gPartAMoved = 0;   // mm already applied along the arrow being dragged
bool partArrowsShown() {
    return A.mode == Mode::Build && A.tool == Tool::Select && A.selMode == 0 && !A.rotateMode && A.sel.kind == 1 && A.sel.idx >= 0
        && A.sel.idx < (int)A.design.bodies.size() && !A.faceDragging && !A.posing && CFG.editArrows && A.dragKind == 0 && !A.boxing
        && partShown(A.design, A.design.bodies[A.sel.idx]);
}
void partArrowsSetup() {
    int i = A.sel.idx;
    gPartA.c = W3(centroidOf(A.design.bodies[i]), bodyFront(i));
    gPartA.ax[0] = {1, 0, 0}; gPartA.ax[1] = {0, 1, 0}; gPartA.ax[2] = {0, 0, 1};
    gPartA.label[0] = "Along"; gPartA.label[1] = "Up"; gPartA.label[2] = "Across (Z)";
    arrowsFit(gPartA, [](Vector3 w) { return toScreen(w); }, 70);
}
}  // namespace
bool partArrowsInput(bool overUI) {
    ToScreen ts = [](Vector3 w) { return toScreen(w); };
    if (gPartA.axis >= 0) {
        int i = A.sel.idx;
        if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT) || A.sel.kind != 1 || i < 0 || i >= (int)A.design.bodies.size()) {
            static const char* W[3] = {"along", "up", "across"};
            if (std::fabs(gPartAMoved) > 1e-9 && i >= 0 && i < (int)A.design.bodies.size())
                A.nextLabel = "Moved " + A.design.bodies[i].name + " " + W[gPartA.axis] + " " + fmtQ(Q::Length, gPartAMoved);
            gPartA.axis = -1;
            if (std::fabs(gPartAMoved) > 1e-9) commit();
            return true;
        }
        bool snap = (A.snapOn && !IsKeyDown(KEY_LEFT_ALT)) || IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
        double mm = arrowsDrag(gPartA, GetMousePosition()) / U;
        if (snap) mm = snapv(mm, true);
        double d = mm - gPartAMoved;
        if (d != 0) {
            for (int k : pickedPieces()) {   // (0.10.17: and every part picked with it)
                if (gPartA.axis == 0) moveBody(k, d, 0);
                else if (gPartA.axis == 1) moveBody(k, 0, -d);   // (the designer's y runs down the screen)
                else A.design.bodies[k].z += d;
            }
            gPartAMoved = mm;
        }
        gPartA.moved = mm * U;
        return true;
    }
    gPartA.hot = -1;
    if (!partArrowsShown()) return false;
    partArrowsSetup();
    gPartA.hot = overUI ? -1 : arrowsPick(gPartA, ts, GetMousePosition());
    if (gPartA.hot < 0 || !IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) return false;
    gPartAMoved = 0;
    arrowsBegin(gPartA, gPartA.hot, ts, GetMousePosition());
    return true;
}
void partArrowsDraw() {
    if (gPartA.axis < 0 && !partArrowsShown()) return;
    if (A.sel.kind != 1 || A.sel.idx < 0 || A.sel.idx >= (int)A.design.bodies.size()) return;
    if (gPartA.axis < 0) partArrowsSetup();
    else gPartA.c = W3(centroidOf(A.design.bodies[A.sel.idx]), bodyFront(A.sel.idx));   // (follows the part; the drag's own start stays)
    arrowsDraw(gPartA, [](Vector3 w) { return toScreen(w); }, "mm", 1 / U);
}
// ---------------------------------------------------------------- points: joint dots, the breech face and muzzle, round paths
// (0.9.9, the owner's: "no ability to lock the orientation or movement of tracks when moving them"; "the X Y Z movement
// locks need to apply to all points for all things, including tracks, springs and pins")
bool pointGet(int kind, int i, int v, V2& p) {
    auto& D = A.design;
    auto& br = D.breech;
    if (kind >= 1 && kind <= 4) {
        if (i < 0 || i >= (int)D.joints.size()) return false;
        auto& j = D.joints[i];
        if (kind == 1) p = j.p;
        else if (kind == 2) { if (v < 0 || v >= (int)j.path.size()) return false; p = j.path[v]; }
        else if (kind == 3) p = j.pa;
        else p = j.pb;
        return true;
    }
    if (kind == 20 && i >= 0 && i < (int)D.joints.size() && D.joints[i].path.size() >= 2) {   // (0.10.6) a track's middle
        const auto& path = D.joints[i].path;
        p = {0, 0};
        for (auto& q : path) { p.x += q.x; p.y += q.y; }
        p.x /= path.size(); p.y /= path.size();
        return true;
    }
    if (kind == 5) { p = i >= 0 && i < (int)br.more.size() ? br.more[i].face : br.face; return true; }
    if (kind == 6) { p = i >= 0 && i < (int)br.more.size() ? br.more[i].muzzle : br.muzzle; return true; }
    if (kind == 8 && i >= 0 && i < (int)D.bodies.size() && v >= 0 && v < (int)D.bodies[i].roundPath.size()) { p = D.bodies[i].roundPath[v]; return true; }
    if (kind == 19) {   // (0.10.2) the nipple, placed by hand
        if (!br.nippleSet) return false;
        p = br.nippleAt;
        return true;
    }
    if (kind == 17 || kind == 18) {   // (0.9.41) the rear and front sights
        if (!D.sights.on) return false;
        p = kind == 17 ? D.sights.rear : D.sights.front;
        return true;
    }
    if ((kind == 14 || kind == 15) && br.on && br.hasFace) {   // (0.9.12) where the bolt is caught open / held by an open bolt's sear
        V2 d = boreBack(br);
        double gap = kind == 14 ? sim::holdPoint(br) : sim::searPoint(br);
        p = {br.face.x + d.x * gap, br.face.y + d.y * gap};
        return true;
    }
    return false;
}
V2 boreBack(const BreechDef& br) {   // the way the bolt opens: back along the bore, from the muzzle toward the face
    double dx = br.face.x - br.muzzle.x, dy = br.face.y - br.muzzle.y, l = std::hypot(dx, dy);
    if (!br.hasMuzzle || l < 1e-6) return {-1, 0};
    return {dx / l, dy / l};
}
void pointSet(int kind, int i, int v, V2 p) {
    auto& D = A.design;
    auto& br = D.breech;
    if (kind >= 1 && kind <= 4 && i >= 0 && i < (int)D.joints.size()) {
        auto& j = D.joints[i];
        if (kind == 1) j.p = p;
        else if (kind == 2 && v >= 0 && v < (int)j.path.size()) j.path[v] = p;
        else if (kind == 3) j.pa = p;
        else if (kind == 4) j.pb = p;
    } else if (kind == 20 && i >= 0 && i < (int)D.joints.size() && D.joints[i].path.size() >= 2) {   // the whole track moves
        V2 m;
        pointGet(20, i, v, m);
        for (auto& q : D.joints[i].path) { q.x += p.x - m.x; q.y += p.y - m.y; }
    } else if (kind == 5) { if (i >= 0 && i < (int)br.more.size()) br.more[i].face = p; else br.face = p; }
    else if (kind == 6) { if (i >= 0 && i < (int)br.more.size()) br.more[i].muzzle = p; else br.muzzle = p; }
    else if (kind == 8 && i >= 0 && i < (int)D.bodies.size() && v >= 0 && v < (int)D.bodies[i].roundPath.size()) D.bodies[i].roundPath[v] = p;
    else if (kind == 17 && D.sights.on) D.sights.rear = p;
    else if (kind == 18 && D.sights.on) D.sights.front = p;
    else if (kind == 19 && br.nippleSet) br.nippleAt = p;
    else if ((kind == 14 || kind == 15) && br.on && br.hasFace) {   // dragged along the bore: how far open, in mm
        V2 d = boreBack(br);
        double gap = std::max(0.5, (p.x - br.face.x) * d.x + (p.y - br.face.y) * d.y);
        gap = std::round(gap * 10) / 10;
        if (kind == 14) { br.holdOpen = true; br.holdAt = gap; } else br.cockAt = gap;
    }
}
namespace {
Arrows gPointA;
V2 gPointOrig;
int gPK = -1, gPI = -1, gPV = -1;   // the point the arrows are on (while dragging them)
bool pointArrowsShown() {
    if (!(A.mode == Mode::Build && (A.tool == Tool::Select || A.tool == Tool::Faces) && !A.rotateMode && A.dragKind == 0 && !A.faceDragging && !A.posing && CFG.editArrows)) return false;
    int k = A.armedKind;
    if (!((k >= 1 && k <= 6) || k == 8 || k == 14 || k == 15 || k == 17 || k == 18 || k == 19 || k == 20)) return false;
    if (k == 2 && A.armedI >= 0 && A.armedI < (int)A.design.joints.size() && A.armedV == 0 && A.design.joints[A.armedI].type == "magwell") return false;   // (the seat moves the magazine: drag it)
    V2 p;
    return pointGet(k, A.armedI, A.armedV, p);
}
float pointZ(int kind, int i) {
    if (((kind >= 1 && kind <= 4) || kind == 20 || kind == 21) && i >= 0 && i < (int)A.design.joints.size()) {
        const auto& j = A.design.joints[i];
        return std::max(frontZ(j.a), frontZ(j.b)) + 0.2f;
    }
    if (kind == 8 && i >= 0 && i < (int)A.design.bodies.size()) return bodyFront(i);
    if (kind == 17 || kind == 18) return (float)(A.design.sights.z * U);
    return 0.2f;
}
void pointArrowsSetup(int kind, int i, int v) {
    V2 p;
    if (!pointGet(kind, i, v, p)) return;
    gPointA.c = W3(p, pointZ(kind, i));
    gPointA.ax[0] = {1, 0, 0}; gPointA.ax[1] = {0, 1, 0}; gPointA.ax[2] = {0, 0, 0};
    if (kind == 14 || kind == 15) gPointA.ax[1] = {0, 0, 0};   // (it only moves along the bore)
    gPointA.label[0] = "Along"; gPointA.label[1] = "Up"; gPointA.label[2] = "";
    arrowsFit(gPointA, [](Vector3 w) { return toScreen(w); }, 56);
}
}  // namespace
bool pointArrowsInput(bool overUI) {
    ToScreen ts = [](Vector3 w) { return toScreen(w); };
    if (gPointA.axis >= 0) {
        if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT)) { gPointA.axis = -1; commit(); return true; }
        bool snap = (A.snapOn && !IsKeyDown(KEY_LEFT_ALT)) || IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
        double mm = arrowsDrag(gPointA, GetMousePosition()) / U;
        if (snap) mm = snapv(mm, true);
        gPointA.moved = mm * U;
        V2 p = gPointOrig;
        if (gPointA.axis == 0) p.x += mm; else p.y -= mm;   // (the designer's y runs down the screen)
        pointSet(gPK, gPI, gPV, p);
        return true;
    }
    gPointA.hot = -1;
    if (!pointArrowsShown()) return false;
    pointArrowsSetup(A.armedKind, A.armedI, A.armedV);
    gPointA.hot = overUI ? -1 : arrowsPick(gPointA, ts, GetMousePosition());
    if (gPointA.hot < 0 || !IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) return false;
    gPK = A.armedKind; gPI = A.armedI; gPV = A.armedV;
    pointGet(gPK, gPI, gPV, gPointOrig);
    arrowsBegin(gPointA, gPointA.hot, ts, GetMousePosition());
    return true;
}
void pointArrowsDraw() {
    if (gPointA.axis >= 0) pointArrowsSetup(gPK, gPI, gPV);
    else if (pointArrowsShown()) pointArrowsSetup(A.armedKind, A.armedI, A.armedV);
    else return;
    arrowsDraw(gPointA, [](Vector3 w) { return toScreen(w); }, "mm", 1 / U);
}
void partRingTest(int axis, double deg) {   // (tests) as a drag of ring `axis` by `deg` would
    if (!partRingsShown()) { std::printf("PARTRING: nothing selected\n"); return; }
    partRingsSetup();
    gPartSnap = A.design;
    int i = A.sel.idx;
    Vector3 c = gPartR.c;
    Vector3 p0 = W3(A.design.bodies[i].pts[0], bodyZ(i));
    gPartSign = ringsSign([&](double v) { A.design = gPartSnap; if (v != 0) rotateBody(i, centroidOf(gPartSnap.bodies[i]), v); return W3(A.design.bodies[i].pts[0], bodyZ(i)); }, c, gPartR.ax[2]);
    A.design = gPartSnap;
    partRingsApply(axis, deg);
    Vector3 p1 = W3(A.design.bodies[i].pts[0], bodyZ(i));
    double turned = std::atan2(Vector3DotProduct(Vector3CrossProduct(Vector3Subtract(p0, c), Vector3Subtract(p1, c)), {0, 0, 1}), Vector3DotProduct(Vector3Subtract(p0, c), Vector3Subtract(p1, c))) * RAD2DEG;
    std::printf("PARTRING axis %d by %+.0f: tilt X %.1f, tilt Y %.1f, its first corner went %+.1f degrees round the Z axis\n", axis, deg, A.design.bodies[i].tiltX, A.design.bodies[i].tiltY, turned);
    commit();
}
void partRingsDraw() {
    if (gPartR.axis < 0) { if (!partRingsShown()) return; partRingsSetup(); }
    ringsDraw(gPartR, [](Vector3 w) { return toScreen(w); }, A.cam.position);
}

void rotateBody(int i, V2 c, double deg) {
    BodyDef& d = A.design.bodies[i];
    d.rotZ = std::remainder(d.rotZ - deg, 360.0);   // (0.9.39) shown as its absolute Z: + anticlockwise as you look at it
    turnRoundAxis(d, deg);   // (a round part's axis turns with it: else it's spun about the old line, an hourglass)
    double a = deg * 3.14159265358979 / 180, cs = std::cos(a), sn = std::sin(a);
    auto rot = [&](V2& p) { double x = p.x - c.x, y = p.y - c.y; p = {c.x + x * cs - y * sn, c.y + x * sn + y * cs}; };
    for (auto& p : d.pts) rot(p);
    for (auto& o : d.depthOff) { double x = o.x, y = o.y; o = {x * cs - y * sn, x * sn + y * cs}; }   // (the far face turns with it)
    if (!d.depthRef.empty()) d.depthRef = d.pts;
    for (auto& p : d.roundPath) rot(p);
    if (d.swing.on) { rot(d.swing.at); d.swing.dir = std::remainder(d.swing.dir + deg, 360.0); }   // (its hinge turns with it)
    if (d.gen.on) { rot(d.gen.top); d.gen.angle -= deg; for (auto& p : d.gen.pts0) rot(p); }   // a fitted magazine turned: still fitted, at its new angle
    mounts::rotateMounts(d, c, deg);
    for (auto& cv : d.carves) {
        rot(cv.at);
        double dx = cv.dx * cs - cv.dy * sn, dy = cv.dx * sn + cv.dy * cs;
        cv.dx = dx; cv.dy = dy;
        if (std::fabs(cv.dz) > 0.7) cv.spin += deg * (cv.dz > 0 ? 1 : -1);  // a cut from the side turns with it
    }
    for (auto& j : A.design.joints) {
        if ((j.type == "pin" || j.type == "weld") && j.a == d.id) rot(j.p);
        if (j.type == "track") { if (j.a == d.id) rot(j.p); if (j.b == d.id) for (auto& q : j.path) rot(q); }
        if (j.type == "magwell" && j.a == d.id) { rot(j.p); for (auto& q : j.path) rot(q); }
        if (j.type == "spring") { if (j.a == d.id) rot(j.pa); if (j.b == d.id) rot(j.pb); }
    }
    auto& br = A.design.breech;
    if (br.on) { if (br.breech == d.id && br.hasFace) rot(br.face); if (br.chamber == d.id && br.hasMuzzle) rot(br.muzzle); }
    for (HandHold* h : {&A.design.pose.firing, &A.design.pose.support, &A.design.pose.butt})
        if (h->on && h->part == d.id) { rot(h->at); h->angle += deg; }
    if (br.on) for (auto& cm : br.more) { if ((cm.breech.empty() ? br.breech : cm.breech) == d.id) rot(cm.face); if (cm.chamber == d.id && cm.hasMuzzle) rot(cm.muzzle); }
    fixShape(d);
}
// Measuring snaps to a corner or joint point within a few pixels of the cursor.
V2 measureSnap(V2 w) {
    Vector2 m = GetMousePosition();
    V2 best = w; float bd = 9;
    auto consider = [&](V2 p, float z) { float d = Vector2Distance(toScreen(W3(p, z)), m); if (d < bd) { bd = d; best = p; } };
    for (size_t i = 0; i < A.design.bodies.size(); i++)
        if (partShown(A.design, A.design.bodies[i])) for (auto& p : A.design.bodies[i].pts) consider(p, bodyFront((int)i));   // (not a hidden layer's corners)
    for (auto& j : A.design.joints) { consider(j.p, 0); for (auto& q : j.path) consider(q, 0); }
    return best;
}
// A barrel from the breech end (rear) to the muzzle (core makeBarrelPart: kind = BarrelKind)
BodyDef makeBarrel(V2 rear, V2 muzzle, const Cartridge& cart, int kind) { return makeBarrelPart(rear, muzzle, cart, kind); }
std::vector<int> pickedParts() {
    std::vector<int> out;
    auto& D = A.design;
    if (A.sel.kind != 1 || A.sel.idx < 0 || A.sel.idx >= (int)D.bodies.size()) return out;
    out.push_back(A.sel.idx);
    for (auto& id : A.selMore) { int k = D.bodyIndex(id); if (k >= 0 && std::find(out.begin(), out.end(), k) == out.end()) out.push_back(k); }
    return out;
}
std::vector<int> pickedPieces() {
    std::vector<int> out;
    for (int p : pickedParts())
        for (int k : weldedWith(A.design, p)) if (std::find(out.begin(), out.end(), k) == out.end()) out.push_back(k);
    return out;
}
bool partPicked(int i) {
    if (A.sel.kind != 1) return false;
    if (A.sel.idx == i) return true;
    if (A.selMore.empty() || i < 0 || i >= (int)A.design.bodies.size()) return false;
    return std::find(A.selMore.begin(), A.selMore.end(), A.design.bodies[i].id) != A.selMore.end();
}
void tidyPicked() {
    if (A.selMore.empty()) return;
    if (A.sel.kind != 1 || A.sel.idx < 0 || A.sel.idx >= (int)A.design.bodies.size() || A.mode != Mode::Build) { A.selMore.clear(); return; }
    const std::string& me = A.design.bodies[A.sel.idx].id;
    std::vector<std::string> keep;
    for (auto& id : A.selMore)
        if (id != me && A.design.bodyIndex(id) >= 0 && std::find(keep.begin(), keep.end(), id) == keep.end()) keep.push_back(id);
    A.selMore = keep;
}
// (0.10.17) a Shift-click on a part in Part mode: into the picked set, or out of it
static void togglePicked(int i) {
    auto& D = A.design;
    if (i < 0 || i >= (int)D.bodies.size()) return;
    if (A.sel.kind != 1 || A.sel.idx < 0 || A.sel.idx >= (int)D.bodies.size()) { A.sel = {1, i, -1}; A.selMore.clear(); return; }
    if (i == A.sel.idx) {   // the selected one out: the next picked one takes its place
        if (A.selMore.empty()) { A.sel = {}; return; }
        int k = D.bodyIndex(A.selMore.front());
        A.selMore.erase(A.selMore.begin());
        A.sel = {1, k, -1};
        return;
    }
    auto it = std::find(A.selMore.begin(), A.selMore.end(), D.bodies[i].id);
    if (it != A.selMore.end()) A.selMore.erase(it); else A.selMore.push_back(D.bodies[i].id);
    toast(TextFormat("%d parts picked. Drag any of them to move them together; Delete removes them.", (int)pickedParts().size()));
}
void deleteSel() {
    auto& D = A.design;
    if (A.sel.kind == 1 && !A.selMore.empty() && A.selVs.empty() && A.selCarve < 0) {   // (0.10.17) every picked part goes
        std::vector<std::string> ids;
        for (int k : pickedParts()) ids.push_back(D.bodies[k].id);
        for (auto& id : ids) {
            int k = D.bodyIndex(id);
            if (k < 0) continue;
            D.bodies.erase(D.bodies.begin() + k);
            dropPartJoints(D, id);
            for (HandHold* h : {&D.pose.firing, &D.pose.support, &D.pose.butt}) if (h->part == id) h->on = false;
        }
        A.sel = {}; A.selMore.clear();
        A.nextLabel = "Deleted " + std::to_string(ids.size()) + " parts";
        commit();
        return;
    }
    if (A.sel.kind == 1 && A.sel.idx < (int)D.bodies.size() && A.selCarve >= 0 && A.selCarve < (int)D.bodies[A.sel.idx].carves.size()) {
        auto& cs = D.bodies[A.sel.idx].carves;  // a selected carve goes, not the part
        cs.erase(cs.begin() + A.selCarve);
        A.selCarve = -1;
        commit();
        return;
    }
    if (A.sel.kind == 1 && A.sel.idx < (int)D.bodies.size()) {
        BodyDef& d = D.bodies[A.sel.idx];
        if (!A.selVs.empty() && d.pts.size() >= A.selVs.size() + 3) {
            fixShape(d);
            std::vector<int> vs = A.selVs;
            std::sort(vs.rbegin(), vs.rend());
            for (int v : vs) if (v < (int)d.pts.size()) { d.pts.erase(d.pts.begin() + v); d.rad.erase(d.rad.begin() + v); d.bulge.erase(d.bulge.begin() + v); }
            A.selVs.clear(); A.sel.v = -1;
        } else if (!A.selVs.empty()) { toast("A part needs at least 3 vertices."); return; }
        else {
            std::string id = d.id;
            D.bodies.erase(D.bodies.begin() + A.sel.idx);
            dropPartJoints(D, id);
            for (HandHold* h : {&D.pose.firing, &D.pose.support, &D.pose.butt}) if (h->part == id) h->on = false;  // nothing left to hold
            A.sel = {};
        }
    } else if (A.sel.kind == 2 && A.sel.idx < (int)D.joints.size()) {
        D.joints.erase(D.joints.begin() + A.sel.idx);
        A.sel = {};
    } else return;
    commit();
}
void duplicateSel() {
    if (A.sel.kind != 1 || A.sel.idx >= (int)A.design.bodies.size()) return;
    if (!A.selMore.empty()) {   // (0.10.17) every picked part, welded together the way they were
        auto& D = A.design;
        std::map<std::string, std::string> tags;
        std::vector<std::string> ids;
        for (int k : pickedParts()) {
            BodyDef c = D.bodies[k];
            c.id = uid(); c.name += " copy"; c.magazine = false; c.mirror.clear(); c.ghost = false;
            if (!c.weld.empty()) { auto& t = tags[c.weld]; if (t.empty()) t = "w-" + uid(); c.weld = t; }
            for (auto& p : c.pts) { p.x += 10; p.y += 10; }
            carve::moveCarves(c, 10, 10);
            if (c.ctrl != "none") { c.ctrlPt.x += 10; c.ctrlPt.y += 10; }
            ids.push_back(c.id);
            D.bodies.push_back(c);
        }
        A.sel = {1, D.bodyIndex(ids[0]), -1}; A.selVs.clear();
        A.selMore.assign(ids.begin() + 1, ids.end());
        A.nextLabel = "Copied " + std::to_string(ids.size()) + " parts";
        commit();
        return;
    }
    BodyDef c = A.design.bodies[A.sel.idx];
    c.id = uid(); c.name += " copy"; c.magazine = false; c.weld.clear(); c.mirror.clear();  // a copy is a part on its own
    c.ghost = false;   // (solid: see-through is only for parts you mark, and magazines)
    for (auto& p : c.pts) { p.x += 10; p.y += 10; }
    carve::moveCarves(c, 10, 10);
    if (c.ctrl != "none") { c.ctrlPt.x += 10; c.ctrlPt.y += 10; }
    A.design.bodies.push_back(c);
    A.sel = {1, (int)A.design.bodies.size() - 1, -1}; A.selVs.clear();
    commit();
}

void finishBody() {
    if (A.draft.size() >= 3) {
        static const char* pal[] = {"#3f7fe0", "#c9ccd2", "#f0a43a", "#5cb85c", "#d9534f", "#9b7fd4", "#e8d44d"};
        BodyDef b;
        b.id = uid(); b.name = "Part " + std::to_string(A.design.bodies.size() + 1);
        b.layer = "ABC"; b.thick = 12; b.color = pal[A.design.bodies.size() % 7]; b.pts = A.draft;
        fixShape(b);
        A.design.bodies.push_back(b);
        A.sel = {1, (int)A.design.bodies.size() - 1, -1};
        commit();
    }
    A.drafting = false; A.draft.clear(); A.tool = Tool::Select;   // (0.9.32: back to Move; Push/pull reshapes it)
}
void finishRoundPath() {
    auto& D = A.design;
    if (A.sel.kind == 1 && A.sel.idx < (int)D.bodies.size() && D.bodies[A.sel.idx].magazine && A.draft.size() >= 2) {
        D.bodies[A.sel.idx].roundPath = A.draft;
        commit();
        toast("Round path set. Drag its points to adjust it.");
    } else if (A.draft.size() < 2) toast("A round path needs at least two points.");
    A.draft.clear(); A.drafting = false; A.tool = Tool::Select;
}
int trackHolderAt(V2 w) {  // the part a new track's slot is cut in: the topmost one under the path's first point
    std::vector<std::string> group;  // never a part welded to the one that slides: it moves with it
    for (int k : weldedWith(A.design, A.design.bodyIndex(A.draftA))) group.push_back(A.design.bodies[k].id);
    if (group.empty()) group.push_back(A.draftA);
    for (int i = (int)A.design.bodies.size() - 1; i >= 0; i--) {
        auto& d = A.design.bodies[i];
        if (std::find(group.begin(), group.end(), d.id) == group.end() && sim::inPoly(w.x, w.y, d.pts)) return i;
    }
    return -1;  // nothing there: the slot is fixed to the ground
}
static std::string partName(int i) {
    if (i < 0) return "the ground";
    auto& d = A.design.bodies[i];
    return "the " + (d.name.empty() ? d.id : d.name);
}
std::string trackHint() {  // prompt while a track is being drawn
    if (!A.draftHasF) return "Track: click the part that should slide, on the spot that rides in the slot (for a bolt, its middle). "
                             "If it's hidden under another part, select it first.";
    int ri = -1;
    for (int i = 0; i < (int)A.design.bodies.size(); i++) if (A.design.bodies[i].id == A.draftA) ri = i;
    std::string who = partName(ri), where = partName(trackHolderAt(A.draft[0]));
    who[0] = 'T';
    if (A.draft.size() < 2) return who + " will slide in a slot in " + where + ". Now click where it slides to. Hold Shift to add a bend. Esc cancels.";
    return "Click the next point of the slot. Click without Shift (or press Enter) on the last one to finish.";
}
void finishTrack() {
    if (A.draftHasF && A.draft.size() >= 2) {
        JointDef j; j.type = "track"; j.a = A.draftA; j.p = A.draftF; j.path = A.draft; j.b = "world";
        int h = trackHolderAt(A.draft[0]);
        if (h >= 0) j.b = A.design.bodies[h].id;
        // the frame picked as the slider and a moving part as the track: the moving part is the one that slides along
        // the drawn path (the other way round it only moves backwards along it)
        int ia = A.design.bodyIndex(j.a);
        if (ia >= 0 && h >= 0 && A.design.bodies[ia].fixed && !A.design.bodies[h].fixed) std::swap(j.a, j.b);
        A.design.joints.push_back(j);
        A.sel = {2, (int)A.design.joints.size() - 1, -1};
        commit();
    }
    A.drafting = false; A.draft.clear(); A.draftHasF = false; A.tool = Tool::Select;
}
void makeMagwell(const BodyDef& b) {  // give a magazine a straight well, sliding out downward
    double y0 = 1e9, y1 = -1e9;
    for (auto& p : b.pts) { y0 = std::min(y0, p.y); y1 = std::max(y1, p.y); }
    V2 c = sim::polyCentroid(b.pts);
    JointDef j; j.type = "magwell"; j.a = b.id; j.b = "world"; j.p = {std::round(c.x * 2) / 2, std::round(c.y * 2) / 2};
    auto frame = [&](int i) {   // (0.9.40) fixed itself, or welded to a fixed part (a drawn magazine well on the frame)
        for (int k : weldedWith(A.design, i)) if (A.design.bodies[k].fixed) return true;
        return false;
    };
    for (int i = (int)A.design.bodies.size() - 1; i >= 0; i--) {
        auto& d = A.design.bodies[i];
        if (d.id != b.id && !d.magazine && frame(i) && sim::inPoly(c.x, c.y, d.pts)) { j.b = d.id; break; }
    }
    if (j.b == "world") {   // (the magazine's top, where it meets the gun)
        V2 top{c.x, y0 + 2};
        for (int i = (int)A.design.bodies.size() - 1; i >= 0; i--) {
            auto& d = A.design.bodies[i];
            if (d.id != b.id && !d.magazine && frame(i) && sim::inPoly(top.x, top.y, d.pts)) { j.b = d.id; break; }
        }
    }
    if (j.b == "world") for (auto& d : A.design.bodies) if (d.fixed) { j.b = d.id; break; }
    j.path = {j.p, {j.p.x, j.p.y + std::round(y1 - y0 + 4)}};
    A.design.joints.push_back(j);
}

// ---- moving parts (0.9.2): snapping a dragged piece's edges and middle onto other parts' (within 7 px; Alt: free), and
// a typed distance (while dragging, or just after: a number and Enter moves it exactly that far along the drag)
namespace {
struct MoveGuide { bool x = false, y = false; double gx = 0, gy = 0; double y0 = 0, y1 = 0, x0 = 0, x1 = 0; } gMoveGuide;
std::string gMoveTyped;
bool gMoveEnter = false;   // Enter while dragging with a typed number: the move ends there
struct LastMove { bool on = false; std::string before, after; std::vector<std::string> ids; V2 dir{1, 0}; double dist = 0; } gLastMove;
struct Box2 { double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9; };
Box2 boxOf(const std::vector<int>& parts) {
    Box2 b;
    for (int k : parts) for (auto& p : outlineOf(A.design.bodies[k])) { b.x0 = std::min(b.x0, p.x); b.x1 = std::max(b.x1, p.x); b.y0 = std::min(b.y0, p.y); b.y1 = std::max(b.y1, p.y); }
    return b;
}
double pxPerMm() {   // at the selected part, in the view
    Vector3 a = W3({0, 0}, 0), b = W3({10, 0}, 0);
    if (A.sel.kind == 1 && A.sel.idx >= 0 && A.sel.idx < (int)A.design.bodies.size()) { V2 c = centroidOf(A.design.bodies[A.sel.idx]); a = W3(c, bodyZ(A.sel.idx)); b = W3({c.x + 10, c.y}, bodyZ(A.sel.idx)); }
    return Vector2Distance(toScreen(a), toScreen(b)) / 10;
}
// d: the move so far (mm); snapped so the group's left, middle or right lines up with another part's, and the same up and down
V2 snapMove(V2 d, const std::vector<int>& group, V2 already) {
    gMoveGuide = {};
    if (IsKeyDown(KEY_LEFT_ALT) || IsKeyDown(KEY_RIGHT_ALT)) return d;
    double ppm = pxPerMm();
    if (ppm < 1e-6) return d;
    Box2 g = boxOf(group);   // where it is now, less the move already made: where it started
    g.x0 -= already.x; g.x1 -= already.x; g.y0 -= already.y; g.y1 -= already.y;
    double xs[3] = {g.x0, (g.x0 + g.x1) / 2, g.x1}, ys[3] = {g.y0, (g.y0 + g.y1) / 2, g.y1};
    double bx = 3 / ppm, by = 3 / ppm, gotx = d.x, goty = d.y;
    for (int k = 0; k < (int)A.design.bodies.size(); k++) {
        if (std::find(group.begin(), group.end(), k) != group.end() || !partShown(A.design, A.design.bodies[k])) continue;
        Box2 o = boxOf({k});
        // only parts near where it's going (within 15 mm of its box): on a busy gun every far part's edge matched something
        if (o.x0 > g.x1 + d.x + 15 || o.x1 < g.x0 + d.x - 15 || o.y0 > g.y1 + d.y + 15 || o.y1 < g.y0 + d.y - 15) continue;
        double ox[3] = {o.x0, (o.x0 + o.x1) / 2, o.x1}, oy[3] = {o.y0, (o.y0 + o.y1) / 2, o.y1};
        // edges to edges, middle to middle (not an edge to a middle: too many lines on a busy gun)
        for (int ia = 0; ia < 3; ia++) for (int it = 0; it < 3; it++) { if ((ia == 1) != (it == 1)) continue; double a = xs[ia], t = ox[it]; if (std::fabs(a + d.x - t) < bx) { bx = std::fabs(a + d.x - t); gotx = t - a; gMoveGuide.x = true; gMoveGuide.gx = t; gMoveGuide.y0 = std::min(o.y0, g.y0 + d.y); gMoveGuide.y1 = std::max(o.y1, g.y1 + d.y); } }
        for (int ia = 0; ia < 3; ia++) for (int it = 0; it < 3; it++) { if ((ia == 1) != (it == 1)) continue; double a = ys[ia], t = oy[it]; if (std::fabs(a + d.y - t) < by) { by = std::fabs(a + d.y - t); goty = t - a; gMoveGuide.y = true; gMoveGuide.gy = t; gMoveGuide.x0 = std::min(o.x0, g.x0 + d.x); gMoveGuide.x1 = std::max(o.x1, g.x1 + d.x); } }
    }
    return {gotx, goty};
}
// digits, a point, a minus (and unit letters after a digit); true on Enter
bool moveTypeKeys() {
    if (ImGui::GetIO().WantCaptureKeyboard) return false;
    for (int c = GetCharPressed(); c; c = GetCharPressed()) {
        bool digit = c >= '0' && c <= '9';
        if (digit || c == '.' || (c == '-' && gMoveTyped.empty()) || (!gMoveTyped.empty() && (c == ' ' || c == '/' || c == '"' || (c >= 'a' && c <= 'z' && c != 'x' && c != 'y' && c != 'z'))))
            if (gMoveTyped.size() < 24) gMoveTyped += (char)c;
    }
    if (IsKeyPressed(KEY_BACKSPACE) && !gMoveTyped.empty()) gMoveTyped.pop_back();
    if (IsKeyPressed(KEY_ESCAPE)) gMoveTyped.clear();
    return (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER)) && !gMoveTyped.empty();
}
// (0.10.6, "shaping should be easier") dragged corners line up with other corners: the corner's x or y lands on another
// corner's (this part's, or a part within 20 mm) within 4 px, with a guide line; Alt: free. Shown with the lengths and
// angles of the edges either side of a single dragged corner.
struct CornerGuide { bool x = false, y = false; V2 gx, gy, at; float z = 0; } gCornerGuide;
void snapCorners(int bi, double& dx, double& dy) {
    gCornerGuide = {};
    if (IsKeyDown(KEY_LEFT_ALT) || IsKeyDown(KEY_RIGHT_ALT) || A.selVs.empty()) return;
    const auto& D = A.design;
    const auto& b = D.bodies[bi];
    float z = bodyFront(bi);
    Vector3 a3 = W3({0, 0}, z), b3 = W3({10, 0}, z);
    double ppm = Vector2Distance(toScreen(a3), toScreen(b3)) / 10;
    if (ppm < 1e-6) return;
    double reach = 4 / ppm, bx = reach, by = reach, gotx = dx, goty = dy;
    auto picked = [&](int v) { return std::find(A.selVs.begin(), A.selVs.end(), v) != A.selVs.end(); };
    std::vector<V2> targets;
    for (int v = 0; v < (int)A.dragOrig.size(); v++) if (!picked(v)) targets.push_back(A.dragOrig[v]);
    V2 lo{1e9, 1e9}, hi{-1e9, -1e9};
    for (auto& q : A.dragOrig) { lo.x = std::min(lo.x, q.x); lo.y = std::min(lo.y, q.y); hi.x = std::max(hi.x, q.x); hi.y = std::max(hi.y, q.y); }
    for (int k = 0; k < (int)D.bodies.size(); k++) {
        if (k == bi || !partShown(D, D.bodies[k])) continue;
        for (auto& q : D.bodies[k].pts)
            if (q.x > lo.x - 20 && q.x < hi.x + 20 && q.y > lo.y - 20 && q.y < hi.y + 20) targets.push_back(q);
    }
    for (int v : A.selVs) {
        if (v < 0 || v >= (int)A.dragOrig.size()) continue;
        V2 o = A.dragOrig[v];
        for (auto& t : targets) {
            if (A.axisLock != 2 && std::fabs(o.x + dx - t.x) < bx) { bx = std::fabs(o.x + dx - t.x); gotx = t.x - o.x; gCornerGuide.x = true; gCornerGuide.gx = t; }
            if (A.axisLock != 1 && std::fabs(o.y + dy - t.y) < by) { by = std::fabs(o.y + dy - t.y); goty = t.y - o.y; gCornerGuide.y = true; gCornerGuide.gy = t; }
        }
    }
    dx = gotx; dy = goty;
    if (!A.selVs.empty() && A.selVs[0] >= 0 && A.selVs[0] < (int)A.dragOrig.size()) {
        V2 o = A.dragOrig[A.selVs[0]];
        gCornerGuide.at = {o.x + dx, o.y + dy};
    }
    gCornerGuide.z = z;
    (void)b;
}
// (0.10.6, the owner's: "joints as real handles in the view") a joint's point snaps onto a corner, the middle or a round
// hole of a part it holds, or onto another pin (within 8 px; Alt: free); `gJointSnap` names it for the overlay
struct JointSnap { bool on = false; V2 at; float z = 0; std::string what; } gJointSnap;
double gTrackTurn = 0;   // (while turning a track) its angle now, degrees
V2 snapJointPoint(int ji, V2 p, float z) {
    gJointSnap = {};
    const auto& D = A.design;
    if (IsKeyDown(KEY_LEFT_ALT) || IsKeyDown(KEY_RIGHT_ALT) || ji < 0 || ji >= (int)D.joints.size()) return p;
    const auto& j = D.joints[ji];
    Vector2 ms = toScreen(W3(p, z));
    double best = 8 * CFG.uiScale;
    auto tryPt = [&](V2 q, const std::string& what) {
        Vector2 s = toScreen(W3(q, z));
        double d = std::hypot(s.x - ms.x, s.y - ms.y);
        if (d < best) { best = d; gJointSnap = {true, q, z, what}; }
    };
    for (auto& id : jointParts(j)) {
        int bi = D.bodyIndex(id);
        if (bi < 0) continue;
        const auto& b = D.bodies[bi];
        for (auto& q : b.pts) tryPt(q, b.name + ": a corner");
        tryPt(centroidOf(b), b.name + ": the middle");
        for (auto& c : b.carves) if ((c.shape == "circle" || c.shape == "half") && std::fabs(c.dz) > 0.9) tryPt(c.at, b.name + ": a hole");
    }
    for (size_t k = 0; k < D.joints.size(); k++)
        if ((int)k != ji && D.joints[k].type == "pin") tryPt(D.joints[k].p, "another pin");
    return gJointSnap.on ? gJointSnap.at : p;
}
// a track's whole path: moved by its middle (kind 20), turned about its middle (kind 21)
V2 trackMiddle(const JointDef& j) {
    V2 m{0, 0};
    for (auto& q : j.path) { m.x += q.x; m.y += q.y; }
    if (!j.path.empty()) { m.x /= j.path.size(); m.y /= j.path.size(); }
    return m;
}
}  // namespace
void drawMoveGuides() {   // (overlay) the lines a dragged part snapped to, and a number being typed
    Color gc{90, 220, 255, 220};
    if (A.dragKind == 1 && A.dragLive && gJointSnap.on) {   // (0.10.6) a joint's point snapped onto something
        Vector2 s = toScreen(W3(gJointSnap.at, gJointSnap.z));
        DrawCircleLinesV(s, 9, gc); DrawCircleLinesV(s, 10, gc);
        viewText(("On " + gJointSnap.what).c_str(), s.x + 13, s.y + 6, 12, gc);
    }
    if (A.dragKind == 1 && A.dragLive && (A.dragH.kind == 0 || A.dragH.kind == 7) && A.dragH.i >= 0 && A.dragH.i < (int)A.design.bodies.size()) {
        // (0.10.6) a corner being shaped: guide lines to the corners it lined up with, and its edges' lengths and angles
        const auto& g = gCornerGuide;
        float z = g.z;
        if (g.x) DrawLineEx(toScreen(W3({g.gx.x, std::min(g.gx.y, g.at.y) - 6}, z)), toScreen(W3({g.gx.x, std::max(g.gx.y, g.at.y) + 6}, z)), 1.5f, gc);
        if (g.y) DrawLineEx(toScreen(W3({std::min(g.gy.x, g.at.x) - 6, g.gy.y}, z)), toScreen(W3({std::max(g.gy.x, g.at.x) + 6, g.gy.y}, z)), 1.5f, gc);
        const auto& b = A.design.bodies[A.dragH.i];
        int n = (int)b.pts.size();
        if (A.selVs.size() == 1 && n >= 3 && A.selVs[0] >= 0 && A.selVs[0] < n) {
            int v = A.selVs[0];
            for (int nb : {(v + n - 1) % n, (v + 1) % n}) {
                V2 p = b.pts[v], q = b.pts[nb];
                double len = std::hypot(q.x - p.x, q.y - p.y), ang = std::atan2(-(q.y - p.y), q.x - p.x) * RAD2DEG;
                if (ang < 0) ang += 180;
                if (ang >= 180) ang -= 180;
                Vector2 m = toScreen(W3({(p.x + q.x) / 2, (p.y + q.y) / 2}, z));
                std::string t = fmtQ(Q::Length, len) + TextFormat("  %.0f\xc2\xb0", ang);
                float w = viewTextWidth(t.c_str(), 11);
                DrawRectangleRounded({m.x - w / 2 - 4, m.y - 9, w + 8, 18 * CFG.uiScale}, 0.4f, 4, Color{20, 24, 32, 200});
                viewText(t.c_str(), m.x - w / 2, m.y - 6, 11, Color{236, 238, 242, 255});
            }
        }
    }
    if (A.dragKind == 1 && A.dragLive && A.dragH.kind == 21) {   // turning a track: its angle
        Vector2 m = GetMousePosition();
        double a = -gTrackTurn;   // (+ = up toward the muzzle, as the player sees it: design y points down)
        while (a > 180) a -= 360;
        while (a <= -180) a += 360;
        viewText(TextFormat("%.1f\xc2\xb0 from level", a), m.x + 14, m.y + 10, 12, gc);
    }
    if (A.dragKind == 2 && A.dragLive) {
        float z = A.sel.idx >= 0 && A.sel.idx < (int)A.design.bodies.size() ? bodyZ(A.sel.idx) : 0;
        if (gMoveGuide.x) DrawLineEx(toScreen(W3({gMoveGuide.gx, gMoveGuide.y0 - 8}, z)), toScreen(W3({gMoveGuide.gx, gMoveGuide.y1 + 8}, z)), 1.5f, gc);
        if (gMoveGuide.y) DrawLineEx(toScreen(W3({gMoveGuide.x0 - 8, gMoveGuide.gy}, z)), toScreen(W3({gMoveGuide.x1 + 8, gMoveGuide.gy}, z)), 1.5f, gc);
    }
    if (gPartR.axis >= 0) {   // turning on a ring: the angle, or what's being typed
        std::string t = gRotTyped.empty() ? std::string("(or type the angle)") : "Turn " + gRotTyped + "\xc2\xb0   (Enter)";
        Vector2 m = GetMousePosition();
        int tw = MeasureText(t.c_str(), 14) + 10, x = (int)m.x - tw - 12, y = (int)m.y - 30;
        DrawRectangle(x, y, tw, 20, Color{20, 24, 32, 200});
        DrawText(t.c_str(), x + 5, y + 3, 14, Color{255, 205, 60, 255});
    }
    bool after = gLastMove.on && A.lastSnap == gLastMove.after && A.tool == Tool::Select;
    if (!gMoveTyped.empty() && ((A.dragKind == 2 && A.dragLive) || after)) {
        std::string t = (A.dragKind == 2 ? "Move " : "Make the move ") + gMoveTyped + "   (Enter)";
        Vector2 m = GetMousePosition();
        int tw = MeasureText(t.c_str(), 16) + 10, x = (int)m.x - tw - 12, y = (int)m.y - 34;
        DrawRectangle(x, y, tw, 22, Color{20, 24, 32, 220});
        DrawText(t.c_str(), x + 5, y + 3, 16, Color{255, 205, 60, 255});
    } else if (A.dragKind == 2 && A.dragLive) {
        V2 dl = A.dragLast;
        std::string t = fmtQ(Q::Length, std::hypot(dl.x, dl.y)) + "   (or type a number)";
        Vector2 m = GetMousePosition();
        int tw = MeasureText(t.c_str(), 14) + 10, x = (int)m.x - tw - 12, y = (int)m.y - 30;
        DrawRectangle(x, y, tw, 20, Color{20, 24, 32, 200});
        DrawText(t.c_str(), x + 5, y + 3, 14, Color{255, 205, 60, 255});
    }
}
// hover help (0.9.2): when the mouse rests a moment over the view, what a click or drag will do there
void drawHoverHelp() {
    static Vector2 last{}; static double since = 0;
    Vector2 m = GetMousePosition();
    if (Vector2Distance(m, last) > 2 || IsMouseButtonDown(MOUSE_BUTTON_LEFT) || IsMouseButtonDown(MOUSE_BUTTON_RIGHT) || IsMouseButtonDown(MOUSE_BUTTON_MIDDLE)) { last = m; since = GetTime(); return; }
    if (!CFG.hoverHelp || A.mode != Mode::Build || A.benchOnly || GetTime() - since < 0.7 || ImGui::GetIO().WantCaptureMouse || !mouseInViewport()) return;
    if (A.faceDragging || A.dragKind != 0 || A.drafting) return;
    std::string t;
    auto nm = [](int i) { const auto& b = A.design.bodies[i]; return b.name.empty() ? std::string("this part") : b.name; };
    if (A.tool == Tool::Faces) {
        const auto& h = A.faceHover;
        if (A.cornerHover.body >= 0) t = "Drag this corner on its own (squares are the front, circles the back): it shapes the part in depth";
        else if (h.body >= 0 && h.body < (int)A.design.bodies.size()) {
            std::string n = nm(h.body);
            if (h.kind == 0) t = "Drag: push or pull this side of " + n + ". Ctrl-drag pulls out a new piece. Type a number for an exact size";
            else if (h.kind == 1 || h.kind == 2) t = "Drag: make " + n + " thicker or thinner (this face moves). Ctrl-drag pulls out a new piece";
            else if (h.kind == 3) t = "Drag: make " + n + " longer or shorter from this end";
            else t = "Drag: make " + n + " thicker or thinner all round (it stays on its middle line)";
        } else {
            auto hits = bodiesUnderMouse();
            if (!hits.empty()) t = "Click to select " + nm(hits[0].body) + " (its faces can't be pushed: type its sizes in the panel)";
        }
    } else if (A.tool == Tool::Select && !A.rotateMode) {
        auto hits = bodiesUnderMouse();
        if (!hits.empty()) {
            int i = hits[0].body;
            bool sel = A.sel.kind == 1 && weldedWith(A.design, A.sel.idx).size() && std::find(weldedWith(A.design, A.sel.idx).begin(), weldedWith(A.design, A.sel.idx).end(), i) != weldedWith(A.design, A.sel.idx).end();
            t = sel ? "Drag: move " + nm(i) + " (and what's welded to it). It snaps to other parts' edges and middles (Alt: free). Type a number while dragging for an exact distance"
                    : "Click to select " + nm(i) + ", then drag to move it";
        }
    }
    if (t.empty()) return;
    int fs = 14, tw = MeasureText(t.c_str(), fs) + 12;
    int x = (int)m.x + 18, y = (int)m.y + 20;
    if (x + tw > A.vw - 6) x = std::max(6, A.vw - 6 - tw);
    DrawRectangle(x, y, tw, fs + 10, Color{20, 24, 32, 215});
    DrawText(t.c_str(), x + 6, y + 5, fs, Color{225, 228, 235, 255});
}
static V2* gDemoW = nullptr;   // (GUNSMITH_SHAPEDEMO: where the next shape is dragged to)
bool moveTypingOpen() { return (A.dragKind == 2 && A.dragLive) || (A.tool == Tool::Select && gLastMove.on && A.lastSnap == gLastMove.after); }
// after a move, with Move: a typed number and Enter does it again, exactly that far the same way
static void moveTestHook() {   // GUNSMITH_MOVETEST: sweep the selected piece along the gun, print where it snaps; then a typed move
    static int frames = 0;
    if (!getenv("GUNSMITH_MOVETEST") || ++frames != 20 || A.sel.kind != 1) return;
    auto group = weldedWith(A.design, A.sel.idx);
    double prev = 1e9; int n = 0;
    for (double x = -40; x <= 40; x += 0.25) {
        V2 d = snapMove({x, 0}, group, {0, 0});
        if (gMoveGuide.x && std::fabs(d.x - prev) > 1e-6) { n++; if (n <= 12) printf("MOVETEST drag %.2f -> %.2f\n", x, d.x); prev = d.x; }
    }
    printf("MOVETEST %d snap spots in 80 mm\n", n);
    // a move, then 12.5 typed and Enter
    std::string before = A.lastSnap;
    std::vector<std::string> ids; for (int k : group) ids.push_back(A.design.bodies[k].id);
    V2 c0 = centroidOf(A.design.bodies[A.sel.idx]);
    for (int k : group) moveBody(k, 7, 0);
    A.nextLabel = "Moved test"; commit();
    gLastMove = {true, before, A.lastSnap, ids, {1, 0}, 7};
    gMoveTyped = "12.5";
    double v; parseQ(Q::Length, gMoveTyped.c_str(), v);
    Design back; designFromJson(gLastMove.before, back); A.design = back;
    if (!A.hist.empty() && A.hist.back() == gLastMove.before) { A.hist.pop_back(); A.histLabel.resize(A.hist.size()); }
    A.lastSnap = gLastMove.before;
    for (auto& id : ids) { int k = A.design.bodyIndex(id); if (k >= 0) moveBody(k, v, 0); }
    A.nextLabel = "Moved exactly"; commit(); gMoveTyped.clear();
    V2 c1 = centroidOf(A.design.bodies[A.sel.idx]);
    printf("MOVETEST typed 12.5: moved %.3f mm; history: %s (%zu steps)\n", c1.x - c0.x, A.histLabel.back().c_str(), A.hist.size());
}
bool moveTypedAfter() {
    moveTestHook();
    if (A.tool != Tool::Select || A.dragKind != 0) return false;
    if (!gLastMove.on || A.lastSnap != gLastMove.after) { gLastMove.on = false; gMoveTyped.clear(); return false; }
    if (!moveTypeKeys()) return false;
    double v;
    if (parseQ(Q::Length, gMoveTyped.c_str(), v)) {
        Design back;
        if (designFromJson(gLastMove.before, back)) {
            A.design = back;
            if (!A.hist.empty() && A.hist.back() == gLastMove.before) { A.hist.pop_back(); A.histLabel.resize(A.hist.size()); }
            A.lastSnap = gLastMove.before;
            for (auto& id : gLastMove.ids) { int k = A.design.bodyIndex(id); if (k >= 0) moveBody(k, gLastMove.dir.x * v, gLastMove.dir.y * v); }
            std::string nm = gLastMove.ids.empty() ? "" : A.design.bodies[std::max(0, A.design.bodyIndex(gLastMove.ids[0]))].name;
            A.nextLabel = "Moved " + nm + " " + fmtQ(Q::Length, v);
            std::string before = gLastMove.before;
            commit();
            gLastMove.after = A.lastSnap; gLastMove.dist = v; gLastMove.before = before;
            toast("Moved exactly " + fmtQ(Q::Length, v) + ".");
        }
    }
    gMoveTyped.clear();
    return true;
}

void buildInput(bool overUI) {
    tidyPicked();
    {   // vertex selection belongs to one part: drop it when the selection moves elsewhere
        static std::string selVsPart;
        std::string cur = (A.sel.kind == 1 && A.sel.idx >= 0 && A.sel.idx < (int)A.design.bodies.size()) ? A.design.bodies[A.sel.idx].id : "";
        static bool started = false;   // (the first frame's selection isn't a change: corners picked at start stay picked)
        if (cur != selVsPart) { if (started) { A.selVs.clear(); A.selEdges.clear(); A.selFaces.clear(); } if (!selVsPart.empty()) { A.selCarve = -1; A.selMount = -1; } selVsPart = cur; }
        started = true;
        if (!cur.empty()) {
            int n = (int)A.design.bodies[A.sel.idx].pts.size();
            A.selVs.erase(std::remove_if(A.selVs.begin(), A.selVs.end(), [n](int v) { return v < 0 || v >= n; }), A.selVs.end());
            A.selEdges.erase(std::remove_if(A.selEdges.begin(), A.selEdges.end(), [n](int v) { return v < 0 || v >= n; }), A.selEdges.end());
        }
        if (A.tool != Tool::Select || A.selMode != 2) A.selEdges.clear();
        if (A.tool != Tool::Select || A.selMode != 3) A.selFaces.clear();
    }
    {   // GUNSMITH_SHAPEDEMO: a rounded block, a wedge, a slotted block and a tube above the gun, one a frame from frame 15
        static int frames = 0, step = 0;
        if (getenv("GUNSMITH_SHAPEDEMO") && ++frames >= 15 && step < 4) {
            struct S { Tool t; int kind; bool tube; V2 a, b; } demo[4] = {
                {Tool::Rect, 1, false, {-10, -70}, {30, -50}}, {Tool::Rect, 2, false, {40, -70}, {80, -50}},
                {Tool::Rect, 3, false, {90, -70}, {140, -50}}, {Tool::Circle, 0, true, {-10, -40}, {80, -30}}};
            auto& d = demo[step++];
            A.tool = d.t; A.blockKind = d.kind; A.circleLong = true; A.circleTube = d.tube;
            A.shaping = true; A.shapeStart = d.a; static V2 dw; dw = d.b; gDemoW = &dw;
            if (step == 4) A.circleTube = false;
        }
    }
    if (refInput(overUI)) return;   // (marking or moving a reference picture)
    if (moveTypedAfter()) return;   // (a number typed just after a move: made exact)
    if (!A.carveDrag && !A.carveMove && attachHandlesInput(overUI)) return;   // (an attachment's sight line and mount spot)
    if (A.tool == Tool::Mesh) { meshInput(overUI); return; }   // the 3D vertices tool
    if (A.tool == Tool::Carve || A.carveDrag || A.carveMove) { carveInput(overUI); return; }
    if (A.tool == Tool::Mount) { mountInput(overUI); return; }
    if (cutPickInput(overUI)) return;   // "Pick cuts in the view": a click on one of the part's cuts picks it
    if (A.tool == Tool::Engrave || A.engraving) { engraveInput(overUI); return; }
    if (A.tool == Tool::Scale) { scaleInput(overUI); return; }
    if (A.tool == Tool::Faces || (A.faceDragging && A.tool != Tool::Select)) { facesInput(overUI); return; }
    if (partRingsInput(overUI)) return;   // the selected part's rotation rings
    if (partArrowsInput(overUI)) return;     // (0.10.11) a whole part's move arrows, across the gun too
    if (cornerArrowsInput(overUI)) return;   // the picked corners' move arrows
    if (pointArrowsInput(overUI)) return;    // ...and a picked point's (a track's end, a pin, a spring's end)
    if (selectFacesInput(overUI)) return;
    if (A.tool == Tool::Select && A.sel.kind == 1 && A.dragKind == 0 && IsKeyPressed(KEY_E)) { facesInput(overUI); if (A.faceDragging) return; }
    Vector2 m = GetMousePosition();
    V2 w = snapMM(mouseMM(0));
    if (gDemoW) { w = *gDemoW; gDemoW = nullptr; }
    if (!overUI && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        float now = (float)GetTime();
        bool dbl = now - A.lastClickT < 0.32f && Vector2Distance(m, A.lastClickPos) < 6;
        A.lastClickT = now; A.lastClickPos = m;
        switch (A.tool) {
        case Tool::Body: {
            if (A.draft.size() >= 3 && Vector2Distance(toScreen(W3(A.draft[0], 0)), m) < 10) { finishBody(); return; }
            if ((int)A.draft.size() >= MAX_CORNERS) { toast(TextFormat("%d corners is the most a part can have. Click the first corner or press Enter to close it.", MAX_CORNERS)); return; }
            A.drafting = true; A.draft.push_back(w);
            return;
        }
        case Tool::Weld: {  // click one part, then another: they become one piece. Nothing is added to the gun.
            auto hits = bodiesUnderMouse();
            if (hits.empty()) { toast("Click on a part."); return; }
            std::string id = A.design.bodies[hits[0].body].id;
            if (!A.draftHasF) {
                A.draftHasF = true; A.draftA = id; A.draftF = w; A.sel = {1, hits[0].body, -1};
                return;
            }
            if (id == A.draftA) { if (hits.size() > 1) id = A.design.bodies[hits[1].body].id; else return; }
            weldParts(A.design, A.draftA, id);
            int i = A.design.bodyIndex(id);
            toast(A.design.bodies[A.design.bodyIndex(A.draftA)].name + " and " + A.design.bodies[i].name + " are one piece now.");
            A.draftHasF = false; A.sel = {1, i, -1};
            commit(); A.tool = Tool::Select;
            return;
        }
        case Tool::Pin: {
            auto hits = bodiesUnderMouse();
            if (hits.empty()) { toast("Click on a part."); return; }
            // (0.9.37) every part under the mouse goes on the pin, one per welded piece: a pin through three plates holds all three
            JointDef j; j.type = "pin";
            std::vector<std::string> ids;
            std::set<int> pieceTaken;
            for (auto& h : hits) {
                if (pieceTaken.count(h.body)) continue;
                for (int k : weldedWith(A.design, h.body)) pieceTaken.insert(k);
                ids.push_back(A.design.bodies[h.body].id);
            }
            j.a = ids[0];
            j.b = ids.size() > 1 ? ids[1] : "world";
            for (size_t k = 2; k < ids.size(); k++) j.more.push_back(ids[k]);
            j.p = w;
            if (ids.size() > 2) toast(TextFormat("One pin through %d parts.", (int)ids.size()));
            A.design.joints.push_back(j); A.sel = {2, (int)A.design.joints.size() - 1, -1}; commit();
            return;
        }
        case Tool::Spring: {
            auto hits = bodiesUnderMouse();
            if (!A.draftHasF) { A.draftHasF = true; A.draftF = w; A.draftA = hits.empty() ? "world" : A.design.bodies[hits[0].body].id; return; }
            JointDef j; j.type = "spring"; j.a = A.draftA; j.pa = A.draftF; j.pb = w; j.b = "world";
            for (auto& h : hits) if (A.design.bodies[h.body].id != j.a) { j.b = A.design.bodies[h.body].id; break; }
            j.rest = std::round(std::hypot(j.pb.x - j.pa.x, j.pb.y - j.pa.y) * 1.15); j.k = 1;
            j.kind = "coil"; j.coilDia = 6; j.wire = 0.8; j.turns = std::max(4.0, std::round(j.rest / 5));
            A.design.joints.push_back(j); A.sel = {2, (int)A.design.joints.size() - 1, -1};
            A.draftHasF = false; commit(); A.tool = Tool::Select;
            return;
        }
        case Tool::RoundPath: {
            if (dbl && A.draft.size() >= 2) { finishRoundPath(); return; }
            A.draft.push_back(w); A.drafting = true;
            return;
        }
        case Tool::Track: {  // two clicks: the spot on the part that slides, then where it slides to (Shift adds bends)
            if (!A.draftHasF) {
                auto hits = bodiesUnderMouse();
                if (hits.empty()) { toast("Click on the part that should slide."); return; }
                // a selected part wins, so a part hidden under another can still be picked; else the first part that can
                // move (0.9.37: a frame drawn over a bolt was taken as the slider, the bolt then only went 5 mm back)
                int ri = hits[0].body;
                for (auto& h : hits) if (!A.design.bodies[h.body].fixed) { ri = h.body; break; }
                for (auto& h : hits) if (A.sel.kind == 1 && h.body == A.sel.idx) ri = h.body;
                A.draftHasF = true; A.draftF = w; A.draftA = A.design.bodies[ri].id; A.drafting = true;
                A.draft = {w};
                return;
            }
            if (dbl && A.draft.size() >= 2) { finishTrack(); return; }
            if (std::hypot(w.x - A.draft.back().x, w.y - A.draft.back().y) < 0.5) { toast("Click where it slides to."); return; }
            A.draft.push_back(w);
            if (!(IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT))) finishTrack();
            return;
        }
        case Tool::Face: case Tool::Muzzle: {
            auto& br = A.design.breech;
            if (!br.on) { br = BreechDef(); br.on = true; }
            if (A.chamberEdit >= 0 && A.chamberEdit < (int)br.more.size()) {  // a further chamber's point
                auto& c = br.more[A.chamberEdit];
                if (A.tool == Tool::Face) c.face = w; else { c.muzzle = w; c.hasMuzzle = true; }
            } else if (A.tool == Tool::Face) { br.face = w; br.hasFace = true; } else { br.muzzle = w; br.hasMuzzle = true; }
            A.chamberEdit = -1;
            commit(); A.tool = Tool::Select;
            return;
        }
        case Tool::Rect: case Tool::Circle: case Tool::Knife: case Tool::Barrel: case Tool::Rail: A.shapeStart = w; A.shaping = true; return;
        case Tool::Measure: A.measureA = A.measureB = measureSnap(w); A.measured = true; A.shaping = true; return;
        case Tool::Mirror:
            if (A.sel.kind != 1) { toast("Select the part to mirror first."); A.tool = Tool::Select; return; }
            A.shapeStart = w; A.shaping = true; return;
        case Tool::CtrlPt: {
            if (A.sel.kind == 1 && A.sel.idx < (int)A.design.bodies.size()) { A.design.bodies[A.sel.idx].ctrlPt = w; commit(); }
            A.tool = Tool::Select; return;
        }
        case Tool::StrikerTip: {
            auto& br = A.design.breech;
            br.strikerTip = w; commit(); A.tool = Tool::Select; return;
        }
        case Tool::Select: break;
        }
        if (dbl && A.sel.kind == 1 && (A.selMode == 1 || A.selMode == 2)) {  // insert vertex on an edge of the selected part (picking points or edges)
            auto& d = A.design.bodies[A.sel.idx];
            if (auto* h = handleAt(m); h && h->kind == 7 && h->i == A.sel.idx) {  // on an edge's diamond: exactly halfway
                if (!splitReady()) return;
                int nv = splitEdge(d, h->v);
                if (nv < 0) { cornerLimitToast(); return; }
                A.sel.v = nv; A.selVs = {nv}; commit(); return;
            }
            float z = bodyFront(A.sel.idx);
            int best = -1; float bd = 10;
            for (size_t k = 0; k < d.pts.size(); k++) {
                Vector2 a = toScreen(leanW(A.sel.idx, W3(d.pts[k], z))), b = toScreen(leanW(A.sel.idx, W3(d.pts[(k + 1) % d.pts.size()], z)));
                double d2; sim::closestOnSeg({m.x, m.y}, {a.x, a.y}, {b.x, b.y}, &d2);
                if (std::sqrt(d2) < bd) { bd = (float)std::sqrt(d2); best = (int)k; }
            }
            if (best >= 0) {
                if (!splitReady()) return;
                if ((int)d.pts.size() >= MAX_CORNERS) { cornerLimitToast(); return; }
                fixShape(d);
                d.pts.insert(d.pts.begin() + best + 1, snapMM(mouseOnPart(A.sel.idx)));
                d.rad.insert(d.rad.begin() + best + 1, 0.0);
                d.bulge.insert(d.bulge.begin() + best + 1, 0.0);
                d.bulge[best] = 0;
                A.sel.v = best + 1; A.selVs = {best + 1}; commit(); return;
            }
        }
        bool shift = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
        if (auto* h = handleAt(m); h && h->kind == 16 && h->i >= 0 && h->i < (int)A.design.bodies.size()) {   // a side edge: split it
            if (!splitReady()) return;
            int i = h->i, v = h->v;
            BodyDef& d = A.design.bodies[i];
            fixShape(d);
            int nv = splitSideEdge(d, v);
            if (nv < 0) { toast("This part's side edge can't be split (turned and leaned parts can't yet)."); return; }
            A.sel = {1, i, -1}; A.selVs.clear();
            A.tool = Tool::Mesh;
            meshPickCorners({nv});
            A.nextLabel = "Split a side edge";
            commit();
            toast("Split the side edge: the part is a 3D mesh now. Drag the new corner (or its arrows) to shape it; Move goes back.");
            return;
        }
        const Handle* hp = handleAt(m);
        Handle edgeH{};
        if (!hp && A.tool == Tool::Select && A.selMode == 2 && A.sel.kind == 1 && A.sel.idx >= 0 && A.sel.idx < (int)A.design.bodies.size()) {
            // (0.10.11) Edges: anywhere along an edge of the selected part picks it, not just its middle diamond
            const auto& d = A.design.bodies[A.sel.idx];
            float z = bodyFront(A.sel.idx), bd = 8;
            for (size_t k = 0; k < d.pts.size(); k++) {
                Vector2 a = toScreen(leanW(A.sel.idx, W3(d.pts[k], z))), b = toScreen(leanW(A.sel.idx, W3(d.pts[(k + 1) % d.pts.size()], z)));
                double d2; sim::closestOnSeg({m.x, m.y}, {a.x, a.y}, {b.x, b.y}, &d2);
                if (std::sqrt(d2) < bd) { bd = (float)std::sqrt(d2); edgeH = {m, 7, A.sel.idx, (int)k}; hp = &edgeH; }
            }
        }
        if (hp) {
            Handle hh = *hp;
            // (0.10.1, the owner's: "the editor is clunky") one press picks a corner, an edge or any other handle (a joint's
            // point, the breech face or muzzle, a magazine's round path point) and a drag from it moves it straight away;
            // a click that doesn't move just picks it (nothing moves until the mouse has gone a few pixels)
            bool own = hh.kind == 0 || hh.kind == 7;
            if (own) {
                auto& d = A.design.bodies[hh.i];
                int n = (int)d.pts.size();
                bool picked = hh.kind == 0 ? std::find(A.selVs.begin(), A.selVs.end(), hh.v) != A.selVs.end()
                                           : std::find(A.selEdges.begin(), A.selEdges.end(), hh.v) != A.selEdges.end();
                auto edgeCorners = [&]() {   // every picked edge's two corners: what a drag moves
                    A.selVs.clear();
                    for (int e : A.selEdges)
                        for (int v : {e, (e + 1) % n})
                            if (std::find(A.selVs.begin(), A.selVs.end(), v) == A.selVs.end()) A.selVs.push_back(v);
                };
                if (hh.kind == 7 && shift) {   // Shift-click adds an edge to the picked ones, or takes it out
                    auto it = std::find(A.selEdges.begin(), A.selEdges.end(), hh.v);
                    if (it != A.selEdges.end()) A.selEdges.erase(it); else A.selEdges.push_back(hh.v);
                    edgeCorners();
                    A.sel.v = -1; A.dragKind = 0;
                    return;
                }
                if (hh.kind == 0 && shift) {   // Shift-click adds a corner to the selection, or takes it out
                    auto it = std::find(A.selVs.begin(), A.selVs.end(), hh.v);
                    if (it != A.selVs.end()) A.selVs.erase(it); else A.selVs.push_back(hh.v);
                    A.sel.v = hh.v; A.dragKind = 0;
                    return;
                }
                if (!picked) {
                    if (hh.kind == 0) { A.selVs = {hh.v}; A.sel.v = hh.v; }
                    else { A.selEdges = {hh.v}; A.selVs = {hh.v, (hh.v + 1) % n}; A.sel.v = -1; }
                    A.armedKind = -1;
                } else if (hh.kind == 7) edgeCorners();
            } else if (!(A.armedKind == hh.kind && A.armedI == hh.i && A.armedV == hh.v)) {
                A.armedKind = hh.kind; A.armedI = hh.i; A.armedV = hh.v;
                if (hh.kind >= 1 && hh.kind <= 4 && hh.i >= 0) { A.sel = {2, hh.i, -1}; A.selVs.clear(); }
            }
            A.dragStart = w;   // (a point keeps its offset from the mouse: it doesn't jump onto the cursor)
            A.dragKind = 1; A.dragH = hh; A.dragMoved = false; A.dragPress = m; A.dragLive = false; A.dragExtrude = false;
            if (hh.kind == 8 && hh.i >= 0 && hh.i < (int)A.design.bodies.size() && A.design.bodies[hh.i].roundPath.size() < 2)
                A.design.bodies[hh.i].roundPath = autoRoundPath(A.design.bodies[hh.i], A.design.breech.cart);   // moving an automatic layout: from here on it's yours
            if (hh.kind == 0 || hh.kind == 7) {
                auto& d = A.design.bodies[hh.i];
                fixShape(d);
                float z = bodyFront(hh.i);
                if (hh.kind == 0) {
                    A.sel.v = hh.v;
                } else {
                    int n = (int)d.pts.size();
                    // (0.10.11: Shift picks several now; Ctrl-drag on one edge pulls out a new step)
                    bool ctrl = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
                    if (ctrl && n + 2 > MAX_CORNERS) { cornerLimitToast(); ctrl = false; }  // too many corners: just move the edge
                    (void)n;
                    A.dragExtrude = ctrl && A.selEdges.size() <= 1;   // extrude: the edge's two corners are copied once the drag really starts
                    A.sel.v = -1;
                }
                A.dragOrig = d.pts;
                A.dragMM = mouseOnPart(hh.i);   // (0.10.17: on a leaned part, in its own drawing)
                (void)z;
            } else if (hh.i >= 0 && hh.kind != 8) { A.sel = {2, hh.i, -1}; A.selVs.clear(); }   // (a round path point: its magazine stays selected)
            return;
        }
        if (!IsKeyDown(KEY_LEFT_ALT) && !IsKeyDown(KEY_RIGHT_ALT)) {   // a spring or pin, even inside the parts round it
            int jm = jointUnderMouse(m);
            if (jm >= 0) { A.sel = {2, jm, -1}; A.selVs.clear(); A.armedKind = -1; A.dragKind = 0; return; }
        }
        auto hits = bodiesUnderMouse();  // nearest first
        if (A.sel.kind == 1 && A.faceHover.body == A.sel.idx && A.sel.idx >= 0) {   // a face of the selected part (any side: top, end, back) counts
            bool there = false;
            for (auto& h : hits) if (h.body == A.sel.idx) there = true;
            if (!there) hits.insert(hits.begin(), Hit{A.sel.idx, 0.f, w});
        }
        if (!hits.empty() && A.tool == Tool::Select && A.selMode != 0) {
            // (0.10.11) picking points, edges or faces: a press on the selected part never moves it. It starts a box (what's
            // inside is picked); a press on another part selects that one
            bool onSel = false;
            for (auto& h : hits) onSel |= A.sel.kind == 1 && h.body == A.sel.idx;
            A.armedKind = -1;
            if (onSel) { A.boxing = true; A.boxStart = m; return; }
            A.sel = {1, hits[0].body, -1}; A.selVs.clear(); A.selEdges.clear(); A.selFaces.clear(); A.selCarve = -1; A.dragKind = 0;
            return;
        }
        if (!hits.empty() && A.tool == Tool::Select && A.selMode == 0 && !A.rotateMode && (shift || IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL))) {
            togglePicked(hits[0].body);   // (0.10.17) Shift or Ctrl: several parts
            A.selVs.clear(); A.selEdges.clear(); A.selFaces.clear(); A.selCarve = -1; A.armedKind = -1; A.dragKind = 0;
            return;
        }
        if (!hits.empty()) {
            // the selected part (or its welded piece) under the cursor: a drag moves it, and a plain click picks the
            // next part behind it. Anything else: the first click only selects it, and doesn't move it.
            int pos = -1;
            if (A.sel.kind == 1 && A.sel.idx < (int)A.design.bodies.size()) {
                auto grp = pickedPieces();
                for (size_t k = 0; k < hits.size() && pos < 0; k++)
                    if (hits[k].body == A.sel.idx || std::find(grp.begin(), grp.end(), hits[k].body) != grp.end()) pos = (int)k;
                for (size_t k = 0; k < hits.size(); k++) if (hits[k].body == A.sel.idx) pos = (int)k;  // (itself, if it's there)
            }
            A.armedKind = -1;
            if (pos >= 0) {
                // on a face of the selected part that's picked: push it (Shift: extrude). Anywhere else on it: a drag
                // moves the part, a click picks the face there (Alt-click: the part behind it)
                const App::FacePick& fh = A.faceHover;
                const App::FacePick& fp = A.facePicked;
                if (fh.body == A.sel.idx && fh.body >= 0 && fp.body == fh.body && fp.kind == fh.kind && fp.edge == fh.edge) {
                    facePushStart(fh, shift);
                    A.dragKind = 0;
                    return;
                }
                A.pressFace = fh.body == A.sel.idx ? fh : App::FacePick{};
                A.dragKind = 2; A.dragStart = w; A.dragLast = {0, 0}; A.dragMoved = false; A.dragPress = m; A.dragLive = false;
                A.pressNext = hits.size() > 1 ? hits[(pos + 1) % hits.size()].body : -1;
            } else {
                // (0.10.1) picked, and a drag from it moves it at once (it used to take a second press); a click that doesn't
                // move just picks it, and clicking it again picks the part behind
                A.sel = {1, hits[0].body, -1}; A.selVs.clear(); A.selCarve = -1; A.selMore.clear();
                A.pressFace = {};
                A.dragKind = 2; A.dragStart = w; A.dragLast = {0, 0}; A.dragMoved = false; A.dragPress = m; A.dragLive = false;
                A.pressNext = -1;
                static bool told = false;
                if (hits.size() > 1 && !told) { told = true; toast("Selected " + A.design.bodies[hits[0].body].name + ". Click it again for the part behind it (" + std::to_string(hits.size()) + " here)."); }
            }
            return;
        }
        if (gBlocked >= 0 && gBlocked < (int)A.design.bodies.size()) {   // a part was there, but its layer won't let it be picked: say so
            const BodyDef& bd = A.design.bodies[gBlocked];
            toast(bd.name + " is in the layer " + layerOf(A.design, std::max(0, bd.edLayer)).name + ", which is " + (partLocked(A.design, bd) ? "locked" : "faint") + ". Unlock it or show it fully in Layers to pick it.");
        }
        // empty space: box-select vertices of the selected part (a plain click deselects)
        A.boxing = true; A.boxStart = m; A.armedKind = -1;
        return;
    }
    if (A.boxing && !IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
        A.boxing = false;
        Rectangle r{std::min(A.boxStart.x, m.x), std::min(A.boxStart.y, m.y), std::fabs(m.x - A.boxStart.x), std::fabs(m.y - A.boxStart.y)};
        bool shift = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
        bool onPart = false;   // (a click on the selected part itself in Points/Edges/Faces: it stays selected)
        if (A.sel.kind == 1 && A.sel.idx >= 0 && A.sel.idx < (int)A.design.bodies.size())
            for (auto& h : bodiesUnderMouse()) onPart |= h.body == A.sel.idx;
        if (r.width < 4 && r.height < 4) {
            if (!shift) {
                if (onPart && A.selMode != 0) { A.selVs.clear(); A.selEdges.clear(); A.selFaces.clear(); }
                else { A.sel = {}; A.selVs.clear(); A.selEdges.clear(); A.selFaces.clear(); A.selMore.clear(); }
            }
            return;
        }
        if (A.selMode == 0 && A.tool == Tool::Select) {   // (0.10.17) whole parts whose middle is inside the box
            auto& D = A.design;
            if (!shift) { A.sel = {}; A.selMore.clear(); }
            int n = 0;
            for (int i = 0; i < (int)D.bodies.size(); i++) {
                if (!partPickable(D, D.bodies[i]) || partPicked(i)) continue;
                V2 c = centroidOf(D.bodies[i]);
                Vector2 sp = toScreen(W3(c, (float)D.bodies[i].z));
                if (!CheckCollisionPointRec(sp, r)) continue;
                if (A.sel.kind != 1) A.sel = {1, i, -1}; else A.selMore.push_back(D.bodies[i].id);
                n++;
            }
            A.selVs.clear(); A.selEdges.clear(); A.selFaces.clear(); A.selCarve = -1;
            if (n) toast(TextFormat("%d parts picked. Drag any of them to move them together.", (int)pickedParts().size()));
            return;
        }
        if (A.sel.kind == 1 && A.sel.idx < (int)A.design.bodies.size() && A.selMode == 2) {   // (0.10.11) edges with both ends inside
            auto& d = A.design.bodies[A.sel.idx];
            float z = bodyFront(A.sel.idx);
            int n = (int)d.pts.size();
            if (!shift) A.selEdges.clear();
            for (int e = 0; e < n; e++)
                if (CheckCollisionPointRec(toScreen(leanW(A.sel.idx, W3(d.pts[e], z))), r) && CheckCollisionPointRec(toScreen(leanW(A.sel.idx, W3(d.pts[(e + 1) % n], z))), r) &&
                    std::find(A.selEdges.begin(), A.selEdges.end(), e) == A.selEdges.end()) A.selEdges.push_back(e);
            A.selVs.clear();
            for (int e : A.selEdges) for (int v : {e, (e + 1) % n}) if (std::find(A.selVs.begin(), A.selVs.end(), v) == A.selVs.end()) A.selVs.push_back(v);
            if (!A.selEdges.empty()) toast(TextFormat("%d edge%s picked. Drag one to move them together.", (int)A.selEdges.size(), A.selEdges.size() == 1 ? "" : "s"));
            return;
        }
        if (A.sel.kind == 1 && A.sel.idx < (int)A.design.bodies.size() && A.selMode == 3) {   // (0.10.11) side faces with both corners inside
            boxPickFaces(r, shift);
            return;
        }
        if (A.sel.kind == 1 && A.sel.idx < (int)A.design.bodies.size() && A.selMode == 1) {
            auto& d = A.design.bodies[A.sel.idx];
            float z = bodyFront(A.sel.idx);
            if (!shift) A.selVs.clear();
            for (size_t v = 0; v < d.pts.size(); v++)
                if (CheckCollisionPointRec(toScreen(leanW(A.sel.idx, W3(d.pts[v], z))), r) && std::find(A.selVs.begin(), A.selVs.end(), (int)v) == A.selVs.end()) A.selVs.push_back((int)v);
            if (!A.selVs.empty()) toast(TextFormat("%d vert%s selected. Drag one to move them together; arrow keys nudge.", (int)A.selVs.size(), A.selVs.size() == 1 ? "ex" : "ices"));
        }
        return;
    }
    if (A.shaping && A.tool == Tool::Measure) {  // the line follows the mouse until you let go; it stays shown after
        A.measureB = measureSnap(w);
        if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT)) A.shaping = false;
        return;
    }
    if (A.shaping && !IsMouseButtonDown(MOUSE_BUTTON_LEFT) && (A.tool == Tool::Knife || A.tool == Tool::Mirror)) {
        A.shaping = false;
        V2 a = A.shapeStart;
        if (std::hypot(w.x - a.x, w.y - a.y) < 1) { A.tool = Tool::Select; return; }
        auto& D = A.design;
        if (A.tool == Tool::Mirror && A.sel.kind == 1) {
            BodyDef& src = D.bodies[A.sel.idx];
            std::string tag = "m-" + uid();
            src.mirror = tag; src.mirrorKind = "line"; src.mirrorA = a; src.mirrorB = w;
            BodyDef c = mirrorImage(src);
            c.id = uid(); c.name += " (mirror)"; c.magazine = false; c.weld.clear(); c.ghost = false;
            D.bodies.push_back(c);
            A.sel = {1, (int)D.bodies.size() - 1, -1}; A.selVs.clear();
            commit(); toast("Mirrored copy added. It's live: change either and the other follows (Unlink in its panel to stop that).");
        } else if (A.tool == Tool::Knife) {
            std::vector<int> targets;
            if (A.sel.kind == 1) targets.push_back(A.sel.idx);
            else for (int i = 0; i < (int)D.bodies.size(); i++) targets.push_back(i);
            int made = 0, last = -1;
            for (int ti = (int)targets.size() - 1; ti >= 0; ti--) {
                int i = targets[ti];
                auto pcs = splitBody(D.bodies[i], a, w);
                if (pcs.size() < 2) continue;
                if (meshShaped(D.bodies[i])) {   // (the knife cuts outlines: a 3D mesh part's pieces are flat parts)
                    for (auto& pc : pcs) { pc.mesh = {}; pc.meshRef.clear(); }
                    toast("The 3D mesh part was cut as a flat outline: its pieces are ordinary parts now.");
                }
                std::string base = D.bodies[i].name;
                {   // "Frame 2" cut again gives "Frame 3", not "Frame 2 2"
                    size_t sp = base.find_last_of(' ');
                    if (sp != std::string::npos && sp + 1 < base.size() && base.find_first_not_of("0123456789", sp + 1) == std::string::npos) base = base.substr(0, sp);
                }
                auto taken = [&](const std::string& nm) { for (auto& o : D.bodies) if (o.name == nm) return true; return false; };
                D.bodies[i] = pcs[0];
                for (size_t k = 1; k < pcs.size(); k++) {
                    BodyDef nb = pcs[k];
                    int num = 2;
                    while (taken(base + " " + std::to_string(num))) num++;
                    nb.id = uid(); nb.name = base + " " + std::to_string(num); nb.magazine = false; nb.ctrl = "none"; nb.weld.clear();
                    nb.ghost = false;   // (a new piece starts solid: see-through is only for parts you mark)
                    D.bodies.push_back(nb);
                    last = (int)D.bodies.size() - 1;
                }
                made += (int)pcs.size() - 1;
            }
            if (made) { if (last >= 0) A.sel = {1, last, -1}; A.selVs.clear(); commit(); toast(TextFormat("Cut: %d new part%s. Delete one to carve, or keep it.", made, made > 1 ? "s" : "")); }
            else toast("The cut must cross a part completely.");
        }
        A.tool = Tool::Select;
        return;
    }
    if (A.shaping && !IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {  // finish a rectangle or circle
        A.shaping = false;
        V2 a = A.shapeStart;
        BodyDef b;
        static const char* pal[] = {"#3f7fe0", "#c9ccd2", "#f0a43a", "#5cb85c", "#d9534f", "#9b7fd4", "#e8d44d"};
        b.id = uid(); b.name = "Part " + std::to_string(A.design.bodies.size() + 1);
        b.layer = "ABC"; b.thick = 12; b.color = pal[A.design.bodies.size() % 7];
        if (A.tool == Tool::Rail) {
            if (std::hypot(w.x - a.x, w.y - a.y) >= 10) {
                // the part it stands on: the one just under the middle of the line drawn (else the one the line runs through)
                BodyDef probe = mounts::makeRail(a, w, 0, 0);
                V2 mid{(a.x + w.x) / 2, (a.y + w.y) / 2}, inward{probe.pts[0].x - probe.pts[3].x, probe.pts[0].y - probe.pts[3].y};   // (away from the rail: into what it stands on)
                double il = std::hypot(inward.x, inward.y); if (il > 0) { inward.x /= il; inward.y /= il; }
                int base = -1;
                for (double off : {1.5, 0.0, 4.0})
                    for (size_t k = 0; k < A.design.bodies.size() && base < 0; k++) {
                        const BodyDef& d = A.design.bodies[k];
                        if (d.rail.on || d.magazine || d.ghost) continue;
                        if (sim::inPoly(mid.x + inward.x * off, mid.y + inward.y * off, d.pts)) base = (int)k;
                    }
                BodyDef r = mounts::makeRail(a, w, 0, base >= 0 ? A.design.bodies[base].z : 0);
                r.id = uid();
                int n = 0; for (auto& d : A.design.bodies) if (d.rail.on) n++;
                if (n) r.name = "Picatinny rail " + std::to_string(n + 1);
                std::string baseId;
                if (base >= 0) { r.fixed = A.design.bodies[base].fixed; baseId = A.design.bodies[base].id; r.rail.base = baseId; }
                else r.fixed = true;
                A.design.bodies.push_back(r);
                if (!baseId.empty()) weldParts(A.design, r.id, baseId);
                A.sel = {1, (int)A.design.bodies.size() - 1, -1};
                commit();
                toast(base >= 0 ? TextFormat("Picatinny rail: %d slots, welded to %s. Put it on a side or underneath in its panel.", (int)mounts::railSlots(r).size(), A.design.bodies[base].name.c_str())
                                : "Picatinny rail drawn, on nothing: draw it along the top edge of a part to weld it there.");
            } else toast("Drag along the top of a part, as long as the rail should be.");
            A.tool = Tool::Select;
            return;
        }
        if (A.tool == Tool::Barrel) {
            if (std::hypot(w.x - a.x, w.y - a.y) >= 10) {
                const Cartridge& cart = A.design.breech.on ? A.design.breech.cart : cartridgePresets()[0];
                BodyDef br = makeBarrel(a, w, cart, A.barrelKind);
                br.id = uid(); br.name = barrelCount(A.design) ? "Barrel " + std::to_string(barrelCount(A.design) + 1) : "Barrel";
                br.nameAuto = true;   // (named from what it is: "Barrel (9x19mm)")
                A.design.bodies.push_back(br);
                A.sel = {1, (int)A.design.bodies.size() - 1, -1};
                syncBarrels(A.design);
                commit();
                if (A.barrelKind == BK_MUSKET || A.barrelKind == BK_RIFLED_MUSKET)
                    toast(std::string(A.barrelKind == BK_RIFLED_MUSKET ? "Rifled musket" : "Smoothbore musket") + " barrel drawn: loaded from the muzzle (R on the test bench: powder, ball, ram, cap). Bore, ball and powder are in its panel.");
                else toast(A.design.breech.breech.empty() ? "Barrel drawn. In Firing, pick the part that closes its breech (a bolt, a slide, a standing breech)."
                                                    : "Barrel drawn, chambered for " + cart.name + ". Change it in its panel.");
            } else toast("Drag from the breech end to the muzzle.");
            A.tool = Tool::Select;
            return;
        }
        if (A.tool == Tool::Rect) {
            double x0 = std::min(a.x, w.x), x1 = std::max(a.x, w.x), y0 = std::min(a.y, w.y), y1 = std::max(a.y, w.y);
            if (x1 - x0 >= 1 && y1 - y0 >= 1) {
                double L = x1 - x0, H = y1 - y0;
                b.pts = {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}};
                if (A.blockKind == 1) { b.rad.assign(4, std::round(std::min(L, H) * 0.25 * 2) / 2); b.name = "Rounded block " + std::to_string(A.design.bodies.size() + 1); }
                if (A.blockKind == 2) { b.pts = {{x0, y0 + H * 0.6}, {x1, y0}, {x1, y1}, {x0, y1}}; b.name = "Wedge " + std::to_string(A.design.bodies.size() + 1); }
                if (A.blockKind == 3) {   // a slot right through it, side to side, in the middle
                    CarveDef cv; cv.shape = "rect"; cv.at = {(x0 + x1) / 2, (y0 + y1) / 2}; cv.atZ = b.thick / 2; cv.dx = 0; cv.dy = 0; cv.dz = -1;
                    cv.w = std::round(L * 0.6 * 2) / 2; cv.h = std::max(1.0, std::round(H * 0.3 * 2) / 2); cv.depth = 0; cv.name = "Slot";
                    b.carves.push_back(cv); b.name = "Slotted block " + std::to_string(A.design.bodies.size() + 1);
                }
            }
        } else if (A.circleLong) {   // lengthwise: drag out its side view; it's round along the longer side
            double x0 = std::min(a.x, w.x), x1 = std::max(a.x, w.x), y0 = std::min(a.y, w.y), y1 = std::max(a.y, w.y);
            if (x1 - x0 >= 1 && y1 - y0 >= 1) {
                b.pts = {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}};
                b.round = true;
                b.roundAxis = x1 - x0 >= y1 - y0 ? 0 : 1;
                b.thick = std::min(x1 - x0, y1 - y0);
                b.name = "Rod " + std::to_string(A.design.bodies.size() + 1);
                if (A.circleTube) {   // a hole down its middle, end to end, 60% across
                    bool lev = b.roundAxis == 0;
                    CarveDef cv; cv.shape = "circle"; cv.at = lev ? V2{x0, (y0 + y1) / 2} : V2{(x0 + x1) / 2, y0};
                    cv.atZ = 0; cv.dx = lev ? 1 : 0; cv.dy = lev ? 0 : 1; cv.dz = 0;
                    cv.w = cv.h = std::max(0.5, std::round(b.thick * 0.6 * 2) / 2); cv.depth = 0; cv.name = "Bore";
                    b.carves.push_back(cv); b.name = "Tube " + std::to_string(A.design.bodies.size() + 1);
                }
            }
        } else {
            double r = std::hypot(w.x - a.x, w.y - a.y);
            if (r >= 1) b.pts = circlePts(a, r, &b.bulge);
        }
        if (b.pts.size() >= 3) {
            fixShape(b);
            A.design.bodies.push_back(b);
            A.sel = {1, (int)A.design.bodies.size() - 1, -1};
            commit();
        }
        A.tool = Tool::Select;   // (0.9.32: back to Move; Push/pull reshapes it)
        return;
    }
    if (A.dragKind == 1 || A.dragKind == 2) {
        // a click that wobbles a little isn't a drag: nothing moves until the mouse has gone a few pixels
        if (!A.dragLive && Vector2Distance(m, A.dragPress) >= 5 * CFG.uiScale) {
            A.dragLive = true;
            if (A.dragKind == 1 && A.dragExtrude && A.dragH.kind == 7 && A.dragH.i < (int)A.design.bodies.size()) {
                // Shift-drag on an edge: duplicate its two corners and drag the copies, pulling out a new step
                auto& d = A.design.bodies[A.dragH.i];
                int n = (int)d.pts.size(), v = A.dragH.v;
                if (v < n) {
                    V2 a = d.pts[v], b = d.pts[(v + 1) % n];
                    int at = v + 1;
                    d.pts.insert(d.pts.begin() + at, {a, b});
                    d.rad.insert(d.rad.begin() + at, {0.0, 0.0});
                    d.bulge.insert(d.bulge.begin() + at, {0.0, 0.0});
                    d.bulge[v] = 0;
                    A.selVs = {at, at + 1}; A.selEdges = {at};
                    A.dragOrig = d.pts;
                    A.dragMoved = true;
                }
            }
            A.dragExtrude = false;
        }
        if (IsMouseButtonDown(MOUSE_BUTTON_LEFT) && !A.dragLive) {}
        else if (IsMouseButtonDown(MOUSE_BUTTON_LEFT) && !gMoveEnter) {
            // X, Y or Z while dragging: keep to one axis (press it again to free it). Z moves a part in depth.
            for (auto [key, ax] : {std::pair{KEY_X, 1}, std::pair{KEY_Y, 2}, std::pair{KEY_Z, 3}})
                if (IsKeyPressed(key)) {
                    if (ax == 3 && A.dragKind != 2) { toast("Only a whole part moves in depth: corners and points stay in the side view."); continue; }
                    A.axisLock = A.axisLock == ax ? 0 : ax;
                    A.zDrag = A.zDragLast = 0;
                }
            if (A.dragKind == 2 && A.axisLock == 3) {  // depth: the mouse's up and down pushes it toward you or away
                float perPx = (A.ortho ? A.orthoH : A.dist * 2 * std::tan(20 * DEG2RAD)) / std::max(1, A.vh) / U;
                A.zDrag -= GetMouseDelta().y * perPx;
                double dz = snapv(A.zDrag, A.snapOn) - A.zDragLast;
                if (dz != 0) {
                    for (int k : pickedPieces()) A.design.bodies[k].z += dz;
                    A.zDragLast += dz; A.dragMoved = true;
                }
            }
            if (A.dragKind == 2 && A.axisLock != 3) {
                V2 d{snapv(w.x - A.dragStart.x, A.snapOn), snapv(w.y - A.dragStart.y, A.snapOn)};
                auto group = pickedPieces();
                bool enter = moveTypeKeys();
                double tv;
                if (!gMoveTyped.empty() && parseQ(Q::Length, gMoveTyped.c_str(), tv)) {   // a typed distance, the way the mouse went
                    double dl = std::hypot(w.x - A.dragStart.x, w.y - A.dragStart.y);
                    V2 u = dl > 1e-9 ? V2{(w.x - A.dragStart.x) / dl, (w.y - A.dragStart.y) / dl} : V2{1, 0};
                    if (A.axisLock == 1) u = {u.x >= 0 ? 1.0 : -1.0, 0};
                    if (A.axisLock == 2) u = {0, u.y >= 0 ? 1.0 : -1.0};
                    d = {u.x * tv, u.y * tv};
                    gMoveGuide = {};
                } else d = snapMove(d, group, A.dragLast);
                if (A.axisLock == 1) d.y = 0;
                if (A.axisLock == 2) d.x = 0;
                if (enter) gMoveEnter = true;
                double ddx = d.x - A.dragLast.x, ddy = d.y - A.dragLast.y;
                if (ddx != 0 || ddy != 0) { for (int k : group) moveBody(k, ddx, ddy); A.dragLast = d; A.dragMoved = true; }
            } else if (A.dragKind == 1) {
                auto& h = A.dragH;
                auto& br = A.design.breech;
                V2 p = w;
                // (0.9.9) a point keeps to the X or Y lock like a part does, and Shift keeps it in a straight line from where
                // it started (level, upright or 45 degrees): a track stays straight
                static V2 p0, pressW; static int p0k = -100, p0i = -1, p0v = -1; static Vector2 p0press{};
                static std::vector<V2> path0;   // (0.10.6) a track's path at the press: moved or turned as a whole
                if (h.kind != 0 && h.kind != 7) {
                    if (p0k != h.kind || p0i != h.i || p0v != h.v || p0press.x != A.dragPress.x || p0press.y != A.dragPress.y) {
                        if (!pointGet(h.kind, h.i, h.v, p0)) p0 = w;
                        p0k = h.kind; p0i = h.i; p0v = h.v; p0press = A.dragPress; pressW = A.dragStart;
                        path0.clear();
                        if ((h.kind == 20 || h.kind == 21) && h.i >= 0 && h.i < (int)A.design.joints.size()) path0 = A.design.joints[h.i].path;
                    }
                    p = {w.x + p0.x - pressW.x, w.y + p0.y - pressW.y};   // (0.10.1) moved by the mouse's way, from where it was
                    if (A.axisLock == 1) p.y = p0.y;
                    if (A.axisLock == 2) p.x = p0.x;
                    if (!A.axisLock && (IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT))) {
                        double dx = p.x - p0.x, dy = p.y - p0.y, a = std::atan2(dy, dx), q = std::round(a / (PI / 4)) * (PI / 4);
                        double l = dx * std::cos(q) + dy * std::sin(q);
                        p = {p0.x + l * std::cos(q), p0.y + l * std::sin(q)};
                        if (std::fabs(std::cos(q)) < 1e-9) p.x = p0.x;
                        if (std::fabs(std::sin(q)) < 1e-9) p.y = p0.y;
                    }
                }
                if (h.kind == 0 || h.kind == 7) {  // move every selected vertex by the same snapped amount
                    auto& d = A.design.bodies[h.i];
                    V2 mm = mouseOnPart(h.i);   // (0.10.17) a leaned part's corners move in its own drawing
                    double dx = snapv(mm.x - A.dragMM.x, A.snapOn), dy = snapv(mm.y - A.dragMM.y, A.snapOn);
                    if (A.axisLock == 1) dy = 0;
                    if (A.axisLock == 2) dx = 0;
                    if (A.dragOrig.size() == d.pts.size()) snapCorners(h.i, dx, dy);   // (0.10.6) lined up with other corners
                    if (A.dragOrig.size() == d.pts.size())
                        for (int v : A.selVs) if (v >= 0 && v < (int)d.pts.size()) d.pts[v] = {A.dragOrig[v].x + dx, A.dragOrig[v].y + dy};
                    if (dx != 0 || dy != 0) A.dragMoved = true;
                }
                else if (h.kind == 1) A.design.joints[h.i].p = snapJointPoint(h.i, p, pointZ(1, h.i));
                else if (h.kind == 20 && h.i >= 0 && h.i < (int)A.design.joints.size() && path0.size() == A.design.joints[h.i].path.size()) {
                    // (0.10.6) the track as a whole, by its middle: snapped by its middle
                    JointDef tmp = A.design.joints[h.i];
                    V2 m0 = p0, m = snapJointPoint(h.i, p, pointZ(1, h.i));
                    for (size_t k = 0; k < path0.size(); k++) tmp.path[k] = {path0[k].x + m.x - m0.x, path0[k].y + m.y - m0.y};
                    A.design.joints[h.i].path = tmp.path;
                }
                else if (h.kind == 21 && h.i >= 0 && h.i < (int)A.design.joints.size() && path0.size() == A.design.joints[h.i].path.size() && path0.size() >= 2) {
                    // (0.10.6) turned about its middle by the mouse's angle round it (Shift or the snap: 15-degree steps)
                    JointDef tmp; tmp.path = path0;
                    V2 c = trackMiddle(tmp);
                    double a0 = std::atan2(pressW.y - c.y, pressW.x - c.x), a1 = std::atan2(w.y - c.y, w.x - c.x), da = a1 - a0;
                    V2 dir{path0.back().x - path0.front().x, path0.back().y - path0.front().y};
                    double base = std::atan2(dir.y, dir.x);
                    if (IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT) || (A.snapOn && !IsKeyDown(KEY_LEFT_ALT))) {
                        double st = (IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT)) ? PI / 12 : PI / 36;
                        da = std::round((base + da) / st) * st - base;   // the track's own angle lands on the step
                    }
                    double cs = std::cos(da), sn = std::sin(da);
                    for (size_t k = 0; k < path0.size(); k++) {
                        double x = path0[k].x - c.x, y = path0[k].y - c.y;
                        A.design.joints[h.i].path[k] = {c.x + x * cs - y * sn, c.y + x * sn + y * cs};
                    }
                    gTrackTurn = (base + da) * RAD2DEG;
                }
                else if (h.kind == 2 && h.v == 0 && A.design.joints[h.i].type == "magwell") {   // the seat: the magazine moves, its well with it
                    auto& j = A.design.joints[h.i];
                    double dx = p.x - j.path[0].x, dy = p.y - j.path[0].y;
                    int mi = A.design.bodyIndex(j.a);
                    if (mi >= 0 && (dx != 0 || dy != 0)) for (int k : weldedWith(A.design, mi)) moveBody(k, dx, dy);
                }
                else if (h.kind == 2) A.design.joints[h.i].path[h.v] = A.design.joints[h.i].type == "magwell" ? p : snapJointPoint(h.i, p, pointZ(2, h.i));
                else if (h.kind == 8 && h.i < (int)A.design.bodies.size() && h.v < (int)A.design.bodies[h.i].roundPath.size()) A.design.bodies[h.i].roundPath[h.v] = p;
                else if (h.kind == 3) A.design.joints[h.i].pa = snapJointPoint(h.i, p, 0);
                else if (h.kind == 4) A.design.joints[h.i].pb = snapJointPoint(h.i, p, 0);
                else if (h.kind == 5) { if (h.i >= 0 && h.i < (int)br.more.size()) br.more[h.i].face = p; else br.face = p; }
                else if (h.kind == 6) { if (h.i >= 0 && h.i < (int)br.more.size()) br.more[h.i].muzzle = p; else br.muzzle = p; }
                else if (h.kind == 14 || h.kind == 15 || h.kind == 17 || h.kind == 18 || h.kind == 19) pointSet(h.kind, h.i, h.v, p);
                if (h.kind != 0 && h.kind != 7) A.dragMoved = true;   // (kind 8: a magazine's round path point)
            }
        } else {
            if (A.dragMoved && A.dragKind == 2) {   // remember the move, so a typed number can make it exact
                std::string before = A.lastSnap;
                std::vector<std::string> ids;
                for (int k : pickedPieces()) ids.push_back(A.design.bodies[k].id);
                double dl = std::hypot(A.dragLast.x, A.dragLast.y);
                A.nextLabel = "Moved " + (A.sel.idx >= 0 && A.sel.idx < (int)A.design.bodies.size() ? A.design.bodies[A.sel.idx].name : std::string("a part")) + " " + fmtQ(Q::Length, dl);
                commit();
                gLastMove = {dl > 1e-9, before, A.lastSnap, ids, dl > 1e-9 ? V2{A.dragLast.x / dl, A.dragLast.y / dl} : V2{1, 0}, dl};
                gMoveTyped.clear(); gMoveGuide = {};
            }
            else if (A.dragMoved) commit();
            else if (A.dragKind == 2 && (IsKeyDown(KEY_LEFT_ALT) || IsKeyDown(KEY_RIGHT_ALT) || A.pressFace.body < 0) &&
                     A.pressNext >= 0 && A.pressNext < (int)A.design.bodies.size()) {  // an Alt-click (or not on a face): the next one behind
                A.sel = {1, A.pressNext, -1}; A.selVs.clear(); A.selCarve = -1; A.selMore.clear();
            } else if (A.dragKind == 2 && A.pressFace.body >= 0) {   // a click on a face of the selected part: it's picked
                A.facePicked = A.pressFace;
                static bool told = false;
                if (!told) { told = true; toast("Face picked. Press it again and drag to push or pull it (Shift: extrude a new step)."); }
            }
            A.pressNext = -1;
            A.dragKind = 0; A.axisLock = 0; gMoveEnter = false;
        }
    }
}
