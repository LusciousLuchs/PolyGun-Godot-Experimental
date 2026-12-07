// Gunsmith3D - 2D overlay drawn over the 3D view: handles, joints, labels.
#include "muzzle.hpp"
#include "app/refpics.hpp"
#include "app/app.hpp"
#include "mounts.hpp"
#include "solver.hpp"
#include "app/scaletool.hpp"
#include "app/faces.hpp"
#include "app/meshtool.hpp"
#include "app/gfx.hpp"
#include "app/view.hpp"
#include "app/editor.hpp"
#include "app/render.hpp"
#include "app/overlay.hpp"
#include "app/fonts.hpp"
#include "app/units.hpp"
#include "app/settings.hpp"
#include "app/carvetool.hpp"
#include "imgui.h"

#include <algorithm>
#include <cmath>
#include <vector>
#include <string>

// Mirror planes (0.10.9): each shown plane as a see-through sheet round the gun, in its axis's colour (X red, Y green,
// Z blue) with its coordinate, and the one the panel points at drawn bright even when hidden
int gPlaneHotAxis = -1;
double gPlaneHotAt = 0;
static void drawMirrorPlanes() {
    auto& D = A.design;
    bool hot = gPlaneHotAxis >= 0;
    if (D.mirrorPlanes.empty() && !hot) return;
    double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9, z0 = 1e9, z1 = -1e9;
    for (auto& b : D.bodies) {
        if (!partShown(D, b)) continue;
        for (auto& p : outlineOf(b)) { x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); y0 = std::min(y0, p.y); y1 = std::max(y1, p.y); }
        z0 = std::min(z0, b.z - b.thick / 2); z1 = std::max(z1, b.z + b.thick / 2);
    }
    if (x0 > x1) { x0 = -50; x1 = 50; y0 = -30; y1 = 30; z0 = -10; z1 = 10; }
    const double m = 15;
    x0 -= m; x1 += m; y0 -= m; y1 += m; z0 -= m; z1 += m;
    auto one = [&](int axis, double at, bool bright) {
        Vector3 c[4];
        auto P = [&](double x, double y, double z) { return W3({x, y}, (float)z * U); };
        if (axis == 0) { c[0] = P(at, y0, z0); c[1] = P(at, y1, z0); c[2] = P(at, y1, z1); c[3] = P(at, y0, z1); }
        else if (axis == 1) { c[0] = P(x0, at, z0); c[1] = P(x1, at, z0); c[2] = P(x1, at, z1); c[3] = P(x0, at, z1); }
        else { c[0] = P(x0, y0, at); c[1] = P(x1, y0, at); c[2] = P(x1, y1, at); c[3] = P(x0, y1, at); }
        Color col = axis == 0 ? Color{235, 80, 70, 255} : axis == 1 ? Color{90, 200, 90, 255} : Color{80, 140, 255, 255};
        Vector2 s[4];
        for (int k = 0; k < 4; k++) s[k] = toScreen(c[k]);
        Color fill = col; fill.a = bright ? 60 : 22;
        DrawTriangle(s[0], s[1], s[2], fill); DrawTriangle(s[0], s[2], s[1], fill);
        DrawTriangle(s[0], s[2], s[3], fill); DrawTriangle(s[0], s[3], s[2], fill);
        Color edge = col; edge.a = bright ? 255 : 150;
        for (int k = 0; k < 4; k++) DrawLineEx(s[k], s[(k + 1) % 4], bright ? 2.f : 1.2f, edge);
        double shown = axis == 1 ? -at : at;   // (up is + in the panel)
        const char* t = TextFormat("%s %s", axis == 0 ? "X" : axis == 1 ? "Y" : "Z", fmtQ(Q::Length, shown).c_str());
        viewText(t, s[0].x + 6, s[0].y - 18, 13, edge);
    };
    for (auto& p : D.mirrorPlanes) {
        bool isHot = hot && p.axis == gPlaneHotAxis && std::fabs(p.at - gPlaneHotAt) < 1e-6;
        if (p.shown || isHot) one(p.axis, p.at, isHot);
    }
    bool listed = false;
    for (auto& p : D.mirrorPlanes) listed |= hot && p.axis == gPlaneHotAxis && std::fabs(p.at - gPlaneHotAt) < 1e-6;
    if (hot && !listed) one(gPlaneHotAxis, gPlaneHotAt, true);   // (a plane picked in the panel that isn't saved: the gun's middle, a part's end)
}

void drawOverlay() {
    if (A.mode == Mode::Build) drawMirrorPlanes();
    gPlaneHotAxis = -1;   // (the panel sets it again each frame)
    drawFaces();
    drawPushBox();
    drawMoveGuides();
    drawHoverHelp();
    drawMeshTool();
    if (A.mode == Mode::Build) { partRingsDraw(); partArrowsDraw(); cornerArrowsDraw(); pointArrowsDraw(); refOverlay(); }
    auto& D = A.design;
    A.handles.clear();
    Vector2 m = GetMousePosition();
    if (A.mode == Mode::Test) {  // magazine round counters
        if (!A.S) return;
        for (auto& r : renderList()) {
            if (!r.sb || !r.sb->isMag) continue;
            const BodyDef& d = D.bodies[r.tmpl];
            V2 c = centroidOf(d);
            double y1 = -1e9;
            for (auto& p : outlineOf(d)) y1 = std::max(y1, p.y);
            Vector2 s = toScreen(Vector3Transform({0, -(float)(y1 - c.y) * U - 0.6f, bodyDepth(d) / 2}, r.M));
            const char* t = TextFormat("%d/%d", r.sb->rounds, d.magCap);
            float w = viewTextWidth(t, 13), h = 20 * CFG.uiScale;
            Color bg = r.sb->rounds > 0 ? Color{20, 23, 28, 200} : Color{120, 30, 20, 220};
            DrawRectangleRounded({s.x - w / 2 - 7, s.y + 2, w + 14, h}, 0.4f, 6, bg);
            viewText(t, s.x - w / 2, s.y + 2 + (h - 13 * CFG.uiScale) / 2, 13, RAYWHITE);
        }
        if (A.hover && !(A.S->hand.on)) {
            std::string nm = A.hover->d && !A.hover->isRound ? A.hover->d->name : "";
            std::string tt = A.hoverHandle ? "Drag the handle: lift to unlock, pull back to open"
                          : A.hover->isRound ? (A.hover->staged ? "Push it home, or close the action on it" : "Drag into the open action, in front of the breech face")
                          : nm.empty() ? "Drag to move" : nm + ": drag to move";
            const char* t = tt.c_str();
            float w = viewTextWidth(t, 12);
            DrawRectangleRounded({m.x + 12, m.y + 12, w + 12, 20 * CFG.uiScale}, 0.4f, 6, Color{20, 23, 28, 190});
            viewText(t, m.x + 18, m.y + 12 + 4 * CFG.uiScale, 12, Color{236, 238, 242, 255});
        }
        return;
    }
    auto& br = D.breech;
    auto label = [](Vector2 s, const char* t, Color c) { viewText(t, s.x + 9, s.y - 17 * CFG.uiScale, 11, c); };
    for (size_t ji = 0; ji < D.joints.size(); ji++) {
        auto& j = D.joints[ji];
        {   // (hidden or locked editor layers: no handles on their joints)
            int ia = D.bodyIndex(j.a), ib = D.bodyIndex(j.b);
            auto off = [&](int i) { return i >= 0 && !partPickable(D, D.bodies[i]); };
            if (off(ia) || off(ib)) continue;
        }
        float z = std::max(frontZ(j.a), frontZ(j.b)) + 0.25f;
        if (j.type == "pin" || j.type == "weld" || j.type == "track") A.handles.push_back({toScreen(W3(j.p, z)), 1, (int)ji, -1});
        if (j.type == "track") for (size_t k = 0; k < j.path.size(); k++) A.handles.push_back({toScreen(W3(j.path[k], frontZ(j.b))), 2, (int)ji, (int)k});
        if (j.type == "track" && j.path.size() >= 2 && A.sel.kind == 2 && A.sel.idx == (int)ji) {
            // (0.10.6, the owner's: "joints as real handles") the picked track: a square in its middle moves it whole, a
            // ring on a stick off its side turns it about its middle
            V2 m{0, 0};
            for (auto& q : j.path) { m.x += q.x; m.y += q.y; }
            m.x /= j.path.size(); m.y /= j.path.size();
            float tz = frontZ(j.b);
            Vector2 sm = toScreen(W3(m, tz)), a = toScreen(W3(j.path.front(), tz)), b = toScreen(W3(j.path.back(), tz));
            float dx = b.x - a.x, dy = b.y - a.y, l = std::sqrt(dx * dx + dy * dy);
            Vector2 nrm = l > 1 ? Vector2{-dy / l, dx / l} : Vector2{0, -1};
            if (nrm.y > 0) nrm = {-nrm.x, -nrm.y};   // (the stick points up the screen)
            Vector2 st{sm.x + nrm.x * 38 * CFG.uiScale, sm.y + nrm.y * 38 * CFG.uiScale};
            Color tc{255, 205, 60, 255};
            DrawLineEx(sm, st, 1.5f, Color{tc.r, tc.g, tc.b, 170});
            DrawRectangleV({sm.x - 5, sm.y - 5}, {10, 10}, tc);
            DrawRectangleLinesEx({sm.x - 6, sm.y - 6, 12, 12}, 1, Color{20, 20, 20, 220});
            DrawCircleV(st, 5.5f, Color{20, 20, 20, 200});
            DrawCircleLinesV(st, 6, tc); DrawCircleLinesV(st, 5, tc);
            A.handles.push_back({sm, 20, (int)ji, -1});
            A.handles.push_back({st, 21, (int)ji, -1});
            viewText("Turn", st.x + 9, st.y - 7 * CFG.uiScale, 11, tc);
        }
        if (j.type == "magwell" && j.path.size() >= 2) {   // the seat (drag: the magazine moves, well and all), bends, and the mouth
            if (A.sel.kind == 1 && A.sel.idx >= 0 && A.sel.idx < (int)D.bodies.size() && D.bodies[A.sel.idx].id == j.a) {
                Vector2 s = toScreen(W3(j.path[0], frontZ(j.a) + 0.15f));
                A.handles.push_back({s, 2, (int)ji, 0});
                viewText("Seated here", s.x - 9 - MeasureText("Seated here", (int)(11 * CFG.uiScale)), s.y + 4, 11, Color{110, 220, 150, 255});   // (left: the feed spot's name is on the right)
            }
            for (size_t k = 1; k < j.path.size(); k++) {
                Vector2 s = toScreen(W3(j.path[k], frontZ(j.a) + 0.15f));
                A.handles.push_back({s, 2, (int)ji, (int)k});
                if (k + 1 == j.path.size()) label(s, "Magazine well exit", Color{110, 220, 150, 255});
            }
        }
        if (j.type == "spring") { A.handles.push_back({toScreen(W3(j.pa, 0)), 3, (int)ji, -1}); A.handles.push_back({toScreen(W3(j.pb, 0)), 4, (int)ji, -1}); }
    }
    const bool fromBarrels = barrelCount(D) > 0;  // (then the barrels place these: nothing to drag)
    if (br.on && br.hasFace) { Vector2 s = toScreen(W3(br.face, frontZ(br.breech))); if (!fromBarrels) A.handles.push_back({s, 5, -1, -1}); label(s, "Breech face", Color{255, 122, 89, 255}); }
    if (br.on && br.hasMuzzle) { Vector2 s = toScreen(W3(br.muzzle, frontZ(br.chamber))); if (!fromBarrels) A.handles.push_back({s, 6, -1, -1}); label(s, "Muzzle", Color{255, 122, 89, 255}); }
    // (0.9.12, the owner's: "mark in the bolt's travel where the lock is") where the bolt is caught open, and an open
    // bolt's sear point: dots on the bore line behind the face, dragged along it
    for (int k : {14, 15}) {
        if (!br.on || !br.hasFace || (k == 14 && !br.holdOpen) || (k == 15 && !br.openBolt)) continue;
        V2 p;
        if (!pointGet(k, -1, -1, p)) continue;
        Vector2 s = toScreen(W3(p, frontZ(br.breech))), f = toScreen(W3(br.face, frontZ(br.breech)));
        Color c = k == 14 ? Color{120, 200, 255, 255} : Color{255, 170, 60, 255};
        for (int q = 0; q < 12; q += 2) {   // a dashed line from the face back to it: the bolt's way to the catch
            Vector2 a{f.x + (s.x - f.x) * q / 12.f, f.y + (s.y - f.y) * q / 12.f}, b{f.x + (s.x - f.x) * (q + 1) / 12.f, f.y + (s.y - f.y) * (q + 1) / 12.f};
            DrawLineEx(a, b, 1.5f, Color{c.r, c.g, c.b, 150});
        }
        DrawCircleV(s, 4.5f, c);
        A.handles.push_back({s, k, -1, -1});
        label(s, k == 14 ? TextFormat("Holds open here (%.1f mm)", sim::holdPoint(br)) : TextFormat("Sear holds here (%.1f mm)", sim::searPoint(br)), c);
    }
    if (D.sights.on) {   // (0.9.41) the sight line: rear sight to front sight, at its place across the gun, and on back toward the eye
        const auto& sg = D.sights;
        float z = (float)(sg.z * U);
        Vector2 r = toScreen(W3(sg.rear, z)), f = toScreen(W3(sg.front, z));
        Color c{110, 230, 140, 255};
        DrawLineEx(r, f, 2, Color{c.r, c.g, c.b, 200});
        V2 back = sightPointAtX(sg, sg.rear.x - std::max(40.0, std::fabs(sg.front.x - sg.rear.x) * 0.35));
        Vector2 b = toScreen(W3(back, z));
        for (int q = 0; q < 10; q += 2) {   // dashed on back toward the eye
            Vector2 a{r.x + (b.x - r.x) * q / 10.f, r.y + (b.y - r.y) * q / 10.f}, e{r.x + (b.x - r.x) * (q + 1) / 10.f, r.y + (b.y - r.y) * (q + 1) / 10.f};
            DrawLineEx(a, e, 1.5f, Color{c.r, c.g, c.b, 140});
        }
        DrawCircleV(r, 5, c); DrawCircleV(f, 5, c);
        A.handles.push_back({r, 17, -1, -1}); A.handles.push_back({f, 18, -1, -1});
        label(r, sg.z != 0 ? TextFormat("Rear sight (%s %s)", fmtQ(Q::Length, std::fabs(sg.z)).c_str(), sg.z < 0 ? "left" : "right") : "Rear sight", c);
        label(f, "Front sight", c);
    }
    if (br.on && br.hasFace && (br.cart.capFired() || br.cart.kind == "muzzle")) {   // (0.10.2) the nipple a percussion cap sits on
        int ci = D.bodyIndex(br.chamber);
        Vector2 s = toScreen(W3(muzzle::nippleAt(D, 0), ci >= 0 ? bodyFront(ci) + 0.2f : 0.2f));
        Color c{205, 120, 70, 255};
        DrawCircleV(s, 4.5f, c);
        if (br.nippleSet) A.handles.push_back({s, 19, -1, -1});
        label(s, br.nippleSet ? TextFormat("Nipple (%s caps)", muzzle::capFor(D).id) : TextFormat("Nipple (%s caps; place it by hand in the barrel's panel)", muzzle::capFor(D).id), c);
    }
    if (br.on) for (size_t k = 0; k < br.more.size(); k++) {  // further chambers: numbered from 2
        auto& c = br.more[k];
        std::string n = std::to_string(k + 2);
        { Vector2 s = toScreen(W3(c.face, frontZ(c.breech.empty() ? br.breech : c.breech))); if (!fromBarrels) A.handles.push_back({s, 5, (int)k, -1}); label(s, ("Breech face " + n).c_str(), Color{255, 122, 89, 255}); }
        if (c.hasMuzzle) { Vector2 s = toScreen(W3(c.muzzle, frontZ(c.chamber))); if (!fromBarrels) A.handles.push_back({s, 6, (int)k, -1}); label(s, ("Muzzle " + n).c_str(), Color{255, 122, 89, 255}); }
    }
    if (br.on) for (size_t gi = 0; gi < br.gas.size(); gi++) {   // gas ports: on the bore, a line to the piston they push
        const GasPortDef& g = br.gas[gi];
        int k = std::clamp(g.chamber, 0, (int)br.more.size());
        V2 f = k == 0 ? br.face : br.more[k - 1].face, mz = k == 0 ? br.muzzle : br.more[k - 1].muzzle;
        bool hm = k == 0 ? br.hasMuzzle : br.more[k - 1].hasMuzzle;
        if (!hm) continue;
        double L = std::hypot(mz.x - f.x, mz.y - f.y);
        if (L < 1) continue;
        V2 p{f.x + (mz.x - f.x) / L * g.at, f.y + (mz.y - f.y) / L * g.at};
        const std::string& chId = k == 0 ? br.chamber : br.more[k - 1].chamber;
        Vector2 s = toScreen(W3(p, frontZ(chId) + 0.1f));
        Color gc{120, 200, 255, 255};
        DrawCircleV(s, 4.5f, gc);
        int pi = D.bodyIndex(g.piston);
        if (pi >= 0) {
            Vector2 t = toScreen(W3(centroidOf(D.bodies[pi]), frontZ(g.piston)));
            DrawLineEx(s, t, 1.5f, Color{gc.r, gc.g, gc.b, 140});
            DrawCircleLinesV(t, 6, gc);
        }
        label(s, br.gas.size() > 1 ? ("Gas port " + std::to_string(gi + 1)).c_str() : "Gas port", gc);
    }
    for (auto& h : A.handles)   // the handle picked: a second press drags it
        if (h.kind != 0 && h.kind != 7 && h.kind == A.armedKind && h.i == A.armedI && h.v == A.armedV) DrawCircleLinesV(h.s, 9, Color{255, 205, 60, 255});
    if (A.axisLock && (A.dragKind == 1 || A.dragKind == 2)) {  // which way a drag is held to
        static const char* what[] = {"", "X: side to side only", "Y: up and down only", "Z: depth only (move the mouse up and down)"};
        Color lc = A.axisLock == 1 ? Color{235, 90, 80, 255} : A.axisLock == 2 ? Color{110, 220, 120, 255} : Color{90, 150, 240, 255};
        V2 at = A.dragKind == 2 ? A.dragStart : A.dragMM, pp;
        if (A.dragKind == 1 && A.dragH.kind != 0 && A.dragH.kind != 7 && pointGet(A.dragH.kind, A.dragH.i, A.dragH.v, pp)) at = pp;   // (a point: through it)
        Vector2 s0 = toScreen(W3(at, 0));
        if (A.axisLock == 1) DrawLineEx({0, s0.y}, {(float)A.vw, s0.y}, 1.5f, Color{lc.r, lc.g, lc.b, 150});
        if (A.axisLock == 2) DrawLineEx({s0.x, (float)TOOLBAR_H}, {s0.x, (float)(TOOLBAR_H + A.vh)}, 1.5f, Color{lc.r, lc.g, lc.b, 150});
        viewText(what[A.axisLock], m.x + 16, m.y + 12, 13, lc);
    } else if (A.dragKind == 1 && A.dragLive && A.dragH.kind != 0 && A.dragH.kind != 7)   // (dragging a point: how to keep it straight)
        viewText(IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT) ? "Shift: in a straight line (level, upright or 45Â°)" : "X or Y: keep to one axis   Shift: in a straight line",
                 m.x + 16, m.y + 12, 13, Color{230, 230, 235, 220});
    if (A.mode == Mode::Build && CFG.workbench && !A.showcase) {  // the ruler's numbers, as many as fit
        BenchLayout L = benchLayout();
        bool imp = CFG.units == Units::Imperial;
        double unit = imp ? 25.4 : 10, len = L.rulerLen;
        Vector2 a = toScreen(W3({L.rulerX0, L.top - 11}, (float)(L.rulerZ + 1) * U)), b = toScreen(W3({L.rulerX0 + unit, L.top - 11}, (float)(L.rulerZ + 1) * U));
        float px = Vector2Distance(a, b);
        int every = px > 26 ? 1 : px > 12 ? (imp ? 2 : 5) : (imp ? 4 : 10);
        if (px > 3)
            for (int k = 0; k * unit <= len + 1e-6; k += every) {
                Vector2 s = toScreen(W3({L.rulerX0 + k * unit, L.top - 11}, (float)(L.rulerZ + 1) * U));
                std::string t = std::to_string(k) + (k == 0 ? (imp ? " in" : " cm") : "");
                viewText(t.c_str(), s.x + 2, s.y - 4, 10, Color{30, 32, 36, 255});
            }
    }
    drawScaleOverlay();
    if (A.mode == Mode::Build && A.measured && (A.tool == Tool::Measure || A.shaping || A.measureKeep)) {  // the measuring line
        Vector2 a = toScreen(W3(A.measureA, 0)), b = toScreen(W3(A.measureB, 0));
        Color mc{255, 226, 90, 255};
        DrawLineEx(a, b, 2, mc); DrawCircleV(a, 4, mc); DrawCircleV(b, 4, mc);
        double dx = A.measureB.x - A.measureA.x, dy = A.measureA.y - A.measureB.y, L = std::hypot(dx, dy);
        double ang = std::atan2(dy, dx) * 180 / 3.14159265358979;
        auto len = [](double v) { return CFG.units == Units::Imperial ? fmtQ(Q::Length, v, 3) + " (" + fracInch(v) + ")" : fmtQ(Q::Length, v, 2); };
        std::string t = len(L) + "   across " + len(dx) + "   up " + len(dy) + "   " + TextFormat("%.1f\xc2\xb0", ang);
        viewText(t.c_str(), (a.x + b.x) / 2 + 10, (a.y + b.y) / 2 - 22, 13, mc);
    }
    // joints that belong to what you're working on are drawn strongly; the rest stay faint until hovered
    bool jointTool = A.tool == Tool::Pin || A.tool == Tool::Weld || A.tool == Tool::Track || A.tool == Tool::Spring;
    std::string selId = A.sel.kind == 1 && A.sel.idx < (int)D.bodies.size() ? D.bodies[A.sel.idx].id : "";
    for (auto& h : A.handles) {
        bool hot = Vector2Distance(h.s, m) < 9;
        bool strong = hot || jointTool || h.kind >= 5;
        if (!strong && h.i >= 0 && h.i < (int)D.joints.size()) {
            auto& j = D.joints[h.i];
            strong = (A.sel.kind == 2 && A.sel.idx == h.i) || (!selId.empty() && (j.a == selId || j.b == selId));
        }
        Color c = h.kind >= 9 ? Color{110, 230, 140, 255} : h.kind >= 5 ? Color{255, 122, 89, 255} : Color{255, 205, 60, 255};
        if (!strong) { c.a = 90; DrawCircleV(h.s, 2.5f, Color{20, 24, 32, 110}); DrawCircleLinesV(h.s, 2.5f, c); continue; }
        // (0.10.1) the picked joint's dots bigger: they're what you'll drag next
        bool mine = A.sel.kind == 2 && A.sel.idx == h.i && h.kind < 5;
        float r = (hot ? 6.f : 4.f) + (mine ? 2.f : 0.f);
        DrawCircleV(h.s, r, Color{20, 24, 32, 220});
        DrawCircleLinesV(h.s, r, c);
        if (mine) DrawCircleLinesV(h.s, r + 3, Color{c.r, c.g, c.b, 120});
    }
    // (0.10.11) in the Move tool what shows depends on what it picks (the panel's Part / Points / Edges / Faces): corners
    // only for Points, edges only for Edges; a whole part shows neither, so a press on it never reshapes it
    const bool selTool = A.tool == Tool::Select;
    if (A.sel.kind == 1 && A.sel.idx < (int)D.bodies.size() && A.tool != Tool::Faces && A.tool != Tool::Mesh && !meshShaped(D.bodies[A.sel.idx])) {   // (the Faces tool shows corners on both faces itself)
        auto& d = D.bodies[A.sel.idx];
        float z = bodyFront(A.sel.idx);
        if (selTool && A.selMode == 2) {   // edges: picked ones thick, the one under the mouse lit
            int hot = -1; float hd = 8;
            for (size_t v = 0; v < d.pts.size(); v++) {
                Vector2 a = toScreen(leanW(A.sel.idx, W3(d.pts[v], z))), b = toScreen(leanW(A.sel.idx, W3(d.pts[(v + 1) % d.pts.size()], z)));
                double d2; sim::closestOnSeg({m.x, m.y}, {a.x, a.y}, {b.x, b.y}, &d2);
                if (std::sqrt(d2) < hd) { hd = (float)std::sqrt(d2); hot = (int)v; }
            }
            if (A.dragKind != 0 || ImGui::GetIO().WantCaptureMouse) hot = -1;
            for (size_t v = 0; v < d.pts.size(); v++) {
                bool picked = std::find(A.selEdges.begin(), A.selEdges.end(), (int)v) != A.selEdges.end();
                if (!picked && (int)v != hot) continue;
                Vector2 a = toScreen(leanW(A.sel.idx, W3(d.pts[v], z))), b = toScreen(leanW(A.sel.idx, W3(d.pts[(v + 1) % d.pts.size()], z)));
                DrawLineEx(a, b, picked ? 4.f : 3.f, picked ? Color{255, 160, 40, 255} : Color{120, 230, 200, 230});
            }
            if (hot >= 0 && A.selEdges.size() < 2) viewText("Click: pick this edge   Shift: add it   Drag: move it", m.x + 14, m.y + 14, 12, Color{120, 230, 200, 230});
        }
        for (size_t v = 0; v < d.pts.size() && (!selTool || A.selMode == 1); v++) {
            Vector2 s = toScreen(leanW(A.sel.idx, W3(d.pts[v], z)));
            bool hot = Vector2Distance(s, m) < 9;
            float r = hot ? 6.f : 4.5f;
            bool picked = std::find(A.selVs.begin(), A.selVs.end(), (int)v) != A.selVs.end();
            DrawRectangleRec({s.x - r, s.y - r, 2 * r, 2 * r}, picked ? Color{255, 205, 60, 255} : Color{20, 24, 32, 230});
            DrawRectangleLinesEx({s.x - r, s.y - r, 2 * r, 2 * r}, 1.5f, Color{255, 205, 60, 255});
            A.handles.insert(A.handles.begin(), {s, 0, A.sel.idx, (int)v});
        }
        if (selTool && A.selMode == 2) for (size_t v = 0; v < d.pts.size(); v++) {  // edge handles: drag to move an edge, Shift-drag to extrude it
            V2 a = d.pts[v], b = d.pts[(v + 1) % d.pts.size()];
            Vector2 s = toScreen(leanW(A.sel.idx, W3({(a.x + b.x) / 2, (a.y + b.y) / 2}, z)));
            bool hot = Vector2Distance(s, m) < 8;
            float r = hot ? 5.5f : 3.5f;
            Vector2 q[4] = {{s.x, s.y - r}, {s.x + r, s.y}, {s.x, s.y + r}, {s.x - r, s.y}};
            DrawTriangle(q[0], q[3], q[2], Color{120, 230, 200, (unsigned char)(hot ? 255 : 170)});
            DrawTriangle(q[0], q[2], q[1], Color{120, 230, 200, (unsigned char)(hot ? 255 : 170)});
            A.handles.push_back({s, 7, A.sel.idx, (int)v});
        }
        // side edges (each corner's line across the thickness): a press splits it in the middle, making the part a 3D
        // mesh with a new corner there to pull. Not looking straight at the side: there they sit on the corners.
        Vector3 fwd = Vector3Normalize(Vector3Subtract(A.cam.target, A.cam.position));
        if (selTool && A.selMode == 2 && !A.ortho && std::fabs(fwd.z) < 0.97f && !d.round && d.tiltX == 0 && d.tiltY == 0) {
            std::vector<P3d> N, F;
            depthRings(d, N, F);
            for (size_t v = 0; v < N.size(); v++) {
                P3d c{(N[v].x + F[v].x) / 2, (N[v].y + F[v].y) / 2, (N[v].z + F[v].z) / 2};
                Vector2 s = toScreen(W3({c.x, c.y}, (float)(c.z * U) + bodyBias(A.sel.idx)));
                if (Vector2Distance(s, toScreen(W3({N[v].x, N[v].y}, (float)(N[v].z * U)))) < 16) continue;   // (too short on screen)
                bool hot = Vector2Distance(s, m) < 8;
                float r = hot ? 5.5f : 3.5f;
                Vector2 q[4] = {{s.x, s.y - r}, {s.x + r, s.y}, {s.x, s.y + r}, {s.x - r, s.y}};
                Color col{120, 200, 255, (unsigned char)(hot ? 255 : 170)};
                DrawTriangle(q[0], q[3], q[2], col);
                DrawTriangle(q[0], q[2], q[1], col);
                if (hot) viewText("Side edge: click to split it here", s.x + 12, s.y + 8, 12, col);
                A.handles.push_back({s, 16, A.sel.idx, (int)v});
            }
        }
    }
    if (A.tool == Tool::Select && A.dragKind == 0 && !A.boxing && !handleAt(m) && !ImGui::GetIO().WantCaptureMouse) {   // a spring or pin under the mouse
        int jh = jointUnderMouse(m);
        if (jh >= 0 && !(A.sel.kind == 2 && A.sel.idx == jh)) {
            const JointDef& j = D.joints[jh];
            viewText(TextFormat("%s: click to pick it", j.type == "pin" ? "Pin" : "Spring"), m.x + 14, m.y + 12, 12, Color{255, 205, 60, 230});
        }
    }
    // (0.9.38, the owner's: "hovering a joint should say what it holds") a joint's dot names the parts it joins
    if (A.dragKind == 0 && !A.boxing && !ImGui::GetIO().WantCaptureMouse) {
        const Handle* hh = handleAt(m);
        if (hh && (hh->kind == 1 || hh->kind == 2) && hh->i >= 0 && hh->i < (int)D.joints.size()) {
            const JointDef& j = D.joints[hh->i];
            auto nm = [&](const std::string& id) { if (id == "world") return std::string("the ground"); int k = D.bodyIndex(id); return k >= 0 ? (D.bodies[k].name.empty() ? id : D.bodies[k].name) : id; };
            std::string t;
            if (j.type == "pin") { t = "Pin: " + nm(j.a) + " turns on " + nm(j.b); for (auto& o : j.more) t += " + " + nm(o); }
            else if (j.type == "track") t = hh->kind == 2 ? "Slot in " + nm(j.b) + ": " + nm(j.a) + " slides along it. Drag to reshape" : "Track: " + nm(j.a) + " slides in " + nm(j.b) + " (click to pick it: move or turn the whole slot)";
            else if (j.type == "spring") t = "Spring: " + nm(j.a) + " to " + nm(j.b);
            else if (j.type == "cam") t = "Cam: " + nm(j.b) + " turns " + nm(j.a);
            else if (j.type == "latch") t = "Latch: " + nm(j.a) + " to " + nm(j.b);
            else t = j.type + ": " + nm(j.a) + " and " + nm(j.b);
            viewText(t.c_str(), m.x + 14, m.y + 12, 12, Color{255, 205, 60, 230});
        } else if (hh && (hh->kind == 20 || hh->kind == 21)) {
            viewText(hh->kind == 20 ? "Drag: move the whole slot (snaps to corners, middles and holes; Alt: free)"
                                    : "Drag: turn the slot about its middle (Shift: 15\xc2\xb0 steps)", m.x + 14, m.y + 12, 12, Color{255, 205, 60, 230});
        }
    }
    if (A.boxing && A.tool == Tool::Select && A.selMode > 0) {   // (0.10.11) what a box picks
        static const char* W[4] = {"", "Points inside the box", "Edges inside the box", "Side faces inside the box"};
        viewText(W[A.selMode], m.x + 14, m.y + 14, 12, Color{255, 205, 60, 230});
    }
    if (A.boxing) {
        Rectangle r{std::min(A.boxStart.x, m.x), std::min(A.boxStart.y, m.y), std::fabs(m.x - A.boxStart.x), std::fabs(m.y - A.boxStart.y)};
        DrawRectangleRec(r, Color{255, 205, 60, 30});
        DrawRectangleLinesEx(r, 1, Color{255, 205, 60, 200});
    }
    if (A.shaping && (A.tool == Tool::Knife || A.tool == Tool::Mirror)) {
        V2 w = snapMM(mouseMM(0));
        Vector2 p0 = toScreen(W3(A.shapeStart, 0)), p1 = toScreen(W3(w, 0));
        Color c = A.tool == Tool::Knife ? Color{255, 90, 70, 255} : Color{120, 230, 200, 255};
        Vector2 d = Vector2Subtract(p1, p0);
        float L = Vector2Length(d);
        if (A.tool == Tool::Mirror && L > 1) { p0 = Vector2Subtract(p0, Vector2Scale(d, 2000 / L)); p1 = Vector2Add(p1, Vector2Scale(d, 2000 / L)); }
        DrawLineEx(p0, p1, 2, c);
        viewText(A.tool == Tool::Knife ? "Cut" : "Mirror axis", m.x + 14, m.y + 12, 12, c);
    } else if (A.shaping) {
        V2 a = A.shapeStart, w = snapMM(mouseMM(0));
        if (A.tool == Tool::Rail) {
            if (std::hypot(w.x - a.x, w.y - a.y) >= 10) {
                BodyDef pv = mounts::makeRail(a, w, 0, 0);
                for (size_t k = 0; k < pv.pts.size(); k++) DrawLineEx(toScreen(W3(pv.pts[k], 0)), toScreen(W3(pv.pts[(k + 1) % pv.pts.size()], 0)), 2, Color{120, 220, 255, 255});
                for (double sl : mounts::railSlots(pv)) {   // where its slots fall
                    double L = std::hypot(w.x - a.x, w.y - a.y);
                    V2 q{a.x + (w.x - a.x) * sl / L, a.y + (w.y - a.y) * sl / L};
                    DrawCircleV(toScreen(W3(q, 0)), 2, Color{120, 220, 255, 255});
                }
            }
            viewText(TextFormat("%s  Picatinny, %d slots", fmtQ(Q::Length, std::hypot(w.x - a.x, w.y - a.y)).c_str(), mounts::railSlotCount(std::hypot(w.x - a.x, w.y - a.y))), m.x + 14, m.y + 12, 12, RAYWHITE);
        } else if (A.tool == Tool::Barrel) {
            const Cartridge& cart = A.design.breech.on ? A.design.breech.cart : cartridgePresets()[0];
            if (std::hypot(w.x - a.x, w.y - a.y) >= 10) {
                BodyDef pv = makeBarrel(a, w, cart, A.barrelKind);
                for (size_t k = 0; k < pv.pts.size(); k++) DrawLineEx(toScreen(W3(pv.pts[k], 0)), toScreen(W3(pv.pts[(k + 1) % pv.pts.size()], 0)), 2, Color{255, 205, 60, 255});
            }
            viewText((fmtQ(Q::Length, std::hypot(w.x - a.x, w.y - a.y)) + "  breech  \xe2\x86\x92  muzzle").c_str(), m.x + 14, m.y + 12, 12, RAYWHITE);
        } else if (A.tool == Tool::Rect || (A.tool == Tool::Circle && A.circleLong)) {
            if (A.tool == Tool::Circle) {   // a rod: its middle line along the longer side
                double cx = (a.x + w.x) / 2, cy = (a.y + w.y) / 2;
                bool lev = std::fabs(w.x - a.x) >= std::fabs(w.y - a.y);
                V2 p0 = lev ? V2{a.x, cy} : V2{cx, a.y}, p1 = lev ? V2{w.x, cy} : V2{cx, w.y};
                DrawLineEx(toScreen(W3(p0, 0)), toScreen(W3(p1, 0)), 1, Color{255, 205, 60, 160});
            }
            Vector2 p[4] = {toScreen(W3({a.x, a.y}, 0)), toScreen(W3({w.x, a.y}, 0)), toScreen(W3({w.x, w.y}, 0)), toScreen(W3({a.x, w.y}, 0))};
            for (int k = 0; k < 4; k++) DrawLineEx(p[k], p[(k + 1) % 4], 2, Color{255, 205, 60, 255});
            if (A.tool == Tool::Circle) {
                double L = std::max(std::fabs(w.x - a.x), std::fabs(w.y - a.y)), D = std::min(std::fabs(w.x - a.x), std::fabs(w.y - a.y));
                viewText(("Round, " + fmtQ(Q::Length, D) + " across, " + fmtQ(Q::Length, L) + " long").c_str(), m.x + 14, m.y + 12, 12, RAYWHITE);
            } else viewText((fmtQ(Q::Length, std::fabs(w.x - a.x)) + "  x  " + fmtQ(Q::Length, std::fabs(w.y - a.y))).c_str(), m.x + 14, m.y + 12, 12, RAYWHITE);
        } else {
            double r = std::hypot(w.x - a.x, w.y - a.y);
            Vector2 prev{};
            for (int k = 0; k <= 48; k++) {
                double t = 2 * PI * k / 48;
                Vector2 q = toScreen(W3({a.x + r * std::cos(t), a.y + r * std::sin(t)}, 0));
                if (k) DrawLineEx(prev, q, 2, Color{255, 205, 60, 255});
                prev = q;
            }
            viewText(("R " + fmtQ(Q::Length, r)).c_str(), m.x + 14, m.y + 12, 12, RAYWHITE);
        }
    }
    // the selected magazine's round path: where its rounds sit, fed from the first point
    if (A.sel.kind == 1 && A.sel.idx < (int)D.bodies.size() && D.bodies[A.sel.idx].magazine && A.tool == Tool::Select) {
        auto& d = D.bodies[A.sel.idx];
        float z = bodyFront(A.sel.idx) + 0.1f;
        Color pc{120, 200, 255, 255};
        // drawn, or (until you move one) where they're laid out automatically: either way their dots can be dragged
        bool autoPath = d.roundPath.size() < 2;
        std::vector<V2> rp = autoPath ? autoRoundPath(d, D.breech.cart) : d.roundPath;
        Color lc = autoPath ? Color{pc.r, pc.g, pc.b, 110} : pc;
        for (size_t k = 0; k + 1 < rp.size(); k++) DrawLineEx(toScreen(W3(rp[k], z)), toScreen(W3(rp[k + 1], z)), 2, lc);
        for (size_t k = 0; k < rp.size(); k++) {
            if (autoPath && k != 0 && k + 1 != rp.size()) continue;   // (automatic: just the two ends)
            Vector2 s = toScreen(W3(rp[k], z));
            bool hot = Vector2Distance(s, m) < 8;
            DrawCircleV(s, hot ? 6.f : (k == 0 ? 5.f : 4.f), Color{20, 24, 32, 230});
            DrawCircleLinesV(s, hot ? 6.f : (k == 0 ? 5.f : 4.f), pc);
            A.handles.push_back({s, 8, A.sel.idx, (int)k});
            if (k == 0) viewText("Feeds from here (top round)", s.x + 9, s.y - 17 * CFG.uiScale, 11, pc);
            else if (k + 1 == rp.size()) viewText("Rounds lie this way", s.x + 9, s.y - 17 * CFG.uiScale, 11, pc);
        }
    }
    if (A.drafting || A.draftHasF) {
        std::vector<Vector2> pts;
        for (auto& p : A.draft) pts.push_back(toScreen(W3(p, 0)));
        for (size_t k = 0; k + 1 < pts.size(); k++) DrawLineEx(pts[k], pts[k + 1], 2, Color{255, 205, 60, 255});
        if (!pts.empty() && mouseInViewport()) DrawLineEx(pts.back(), m, 1.5f, Color{255, 205, 60, 160});
        for (size_t k = 0; k < pts.size(); k++) DrawCircleV(pts[k], k == 0 ? 5.f : 3.5f, k == 0 ? Color{255, 205, 60, 255} : RAYWHITE);
        if (A.draftHasF) {
            Vector2 f = toScreen(W3(A.draftF, 0));
            DrawCircleV(f, 6, Color{240, 170, 60, 255});
            if (A.tool == Tool::Spring && mouseInViewport()) DrawLineEx(f, m, 2, Color{120, 180, 235, 255});
            if (A.tool == Tool::Track) {  // name both ends of the job: what slides, and what holds the slot
                std::string rider = A.draftA;
                for (auto& b : A.design.bodies) if (b.id == A.draftA && !b.name.empty()) rider = b.name;
                viewText((rider + " slides").c_str(), f.x + 9, f.y - 17 * CFG.uiScale, 11, Color{240, 170, 60, 255});
                Vector2 at = pts.empty() ? m : pts[0];
                if (!pts.empty() || mouseInViewport()) {
                    int h = trackHolderAt(pts.empty() ? snapMM(mouseMM(0)) : A.draft[0]);
                    std::string holder = h < 0 ? "slot fixed to the ground" : "slot in " + (A.design.bodies[h].name.empty() ? A.design.bodies[h].id : A.design.bodies[h].name);
                    viewText(holder.c_str(), at.x + 9, at.y + 6 * CFG.uiScale, 11, Color{255, 205, 60, 230});
                }
            }
        }
    }
    drawCarveOverlay();
    drawMountOverlay();
    // the name of the part under the cursor, so parts can be told apart without selecting them
    if (!A.drafting && !A.draftHasF && !A.carveDrag && A.dragKind == 0 && mouseInViewport() && !ImGui::GetIO().WantCaptureMouse) {
        int i; Vector3 p, n;
        if (carvePick(i, p, n) && i < (int)D.bodies.size() && !D.bodies[i].name.empty()) {
            const char* t = D.bodies[i].name.c_str();
            float w = viewTextWidth(t, 12);
            DrawRectangleRounded({m.x + 14, m.y + 14, w + 12, 20 * CFG.uiScale}, 0.4f, 6, Color{20, 23, 28, 190});
            viewText(t, m.x + 20, m.y + 14 + 4 * CFG.uiScale, 12, Color{236, 238, 242, 255});
        }
    }
}
