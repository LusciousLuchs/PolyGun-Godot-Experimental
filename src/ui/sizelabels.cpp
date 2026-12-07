// Gunsmith3D - size labels: the selected part's sizes drawn beside it in the designer.
// 0.9.0 made them buttons you clicked to type a size. 0.10.9 (the owner's friend, a 3D modeller: "size labels get in
// the way of extruding"; "when you highlight a part, show the lengths of each part, but not editable there") makes
// them read-only: each edge's length at its middle, just outside the part, and its thickness by the top corner, drawn
// behind the windows with nothing to click or hover (no tooltips). Typed sizes live in the panel's Size and place.
// Hidden while a face is pushed or the part is dragged (the push shows its own number).
#include "ui/ui.hpp"
#include "app/app.hpp"
#include "app/view.hpp"
#include "app/settings.hpp"
#include "app/units.hpp"
#include "app/faces.hpp"
#include "imgui.h"
#include <algorithm>
#include <cmath>
#include <string>

namespace {
void tag(ImDrawList* dl, ImVec2 at, const std::string& t, ImU32 ink, float S) {
    ImVec2 ts = ImGui::CalcTextSize(t.c_str());
    float fs = ImGui::GetFontSize() * 0.86f;
    ts = {ts.x * 0.86f, ts.y * 0.86f};
    ImVec2 a{at.x - ts.x / 2 - 4 * S, at.y - ts.y / 2 - 2 * S}, b{at.x + ts.x / 2 + 4 * S, at.y + ts.y / 2 + 2 * S};
    dl->AddRectFilled(a, b, IM_COL32(16, 18, 22, 190), 4 * S);
    dl->AddText(ImGui::GetFont(), fs, {a.x + 4 * S, a.y + 2 * S}, ink, t.c_str());
}
}  // namespace

void sizeLabels() {
    if (A.mode != Mode::Build || A.benchOnly || A.screen != Screen::Workshop || !CFG.sizeLabels) return;
    if (A.sel.kind != 1 || A.sel.idx < 0 || A.sel.idx >= (int)A.design.bodies.size() || facesActive() || A.dragKind != 0) return;
    int i = A.sel.idx;
    const BodyDef& d = A.design.bodies[i];
    if (!partShown(A.design, d) || d.pts.size() < 2) return;
    float S = CFG.uiScale;
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    float zN = bodyZ(i) + bodyDepth(d) / 2;
    // the part's middle on screen: labels go out from it
    std::vector<Vector2> sp;
    for (auto& p : d.pts) sp.push_back(toScreen(leanW(i, W3(p, zN))));   // (0.10.17: leaned with the part)
    Vector2 mid{0, 0};
    for (auto& q : sp) { mid.x += q.x; mid.y += q.y; }
    mid.x /= sp.size(); mid.y /= sp.size();
    const ImU32 ink = IM_COL32(235, 236, 240, 235);
    const size_t n = d.pts.size();
    const bool closed = n > 2;
    std::vector<ImVec2> placed;   // (labels too close to one already drawn are left out)
    for (size_t e = 0; e < (closed ? n : 1); e++) {
        size_t f = (e + 1) % n;
        double len = std::hypot(d.pts[f].x - d.pts[e].x, d.pts[f].y - d.pts[e].y);
        if (len < 0.05) continue;
        Vector2 a = sp[e], b = sp[f];
        float sx = b.x - a.x, sy = b.y - a.y, sl = std::sqrt(sx * sx + sy * sy);
        if (sl < 46 * S) continue;   // (too short on screen to carry a number)
        ImVec2 m{(a.x + b.x) / 2, (a.y + b.y) / 2};
        float nx = -sy / sl, ny = sx / sl;
        if ((m.x - mid.x) * nx + (m.y - mid.y) * ny < 0) { nx = -nx; ny = -ny; }   // (outward)
        ImVec2 at{m.x + nx * 15 * S, m.y + ny * 13 * S};
        bool clash = false;
        for (auto& q : placed) clash |= std::fabs(q.x - at.x) < 54 * S && std::fabs(q.y - at.y) < 16 * S;
        if (clash) continue;
        placed.push_back(at);
        tag(dl, at, fmtQ(Q::Length, len), ink, S);
    }
    if (!d.round) {   // its thickness, by the top-front corner
        double x1 = -1e9, y0 = 1e9;
        for (auto& p : d.pts) { x1 = std::max(x1, p.x); y0 = std::min(y0, p.y); }
        Vector2 c = toScreen(leanW(i, W3({x1, y0}, zN)));
        tag(dl, {c.x + 34 * S, c.y - 20 * S}, "Thick " + fmtQ(Q::Length, d.thick), IM_COL32(170, 200, 255, 235), S);
    }
}
