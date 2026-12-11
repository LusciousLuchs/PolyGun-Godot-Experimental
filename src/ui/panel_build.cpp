// Gunsmith3D - Designer panel. Four tabs: Inspect (what's selected), Outline (every part and joint),
// Firing (breech, cartridge, feeding, ignition) and File (save, load, examples). Each shows only what matters
// for the job at hand; less-used settings fold away.
#include "fitting.hpp"
#include "muzzle.hpp"
#include "carve.hpp"
#include "mounts.hpp"
#include "app/usertex.hpp"
#include "app/pieces.hpp"
#include "kits.hpp"
#include "scale.hpp"
#include "heat.hpp"
#include "app/careermode.hpp"
#include "app/app.hpp"
#include "app/overlay.hpp"
#include "app/scaletool.hpp"
#include "app/meshtool.hpp"
#include "app/gfx.hpp"
#include "app/view.hpp"
#include "app/editor.hpp"
#include "app/paths.hpp"
#include "app/keys.hpp"
#include "app/settings.hpp"
#include "ui/ui.hpp"
#include "imgui.h"
#include "extras/IconsFontAwesome6.h"

#include <algorithm>
#include <set>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <ctime>
#include <chrono>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

static float S() { return CFG.uiScale; }
static int lenDec() { return CFG.units == Units::Metric ? 2 : 3; }
static void muted(const char* fmt, ...) IM_FMTARGS(1);
static void muted(const char* fmt, ...) {
    va_list ap; va_start(ap, fmt);
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::PushTextWrapPos(0);
    ImGui::TextV(fmt, ap);
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
    va_end(ap);
}
static void warn(const char* t) { ImGui::PushTextWrapPos(0); ImGui::TextColored(colBad(), "%s", t); ImGui::PopTextWrapPos(); }
int gPanelTab = -1;
static bool gOpenBolt = false;   // (0.10.15) a "More about the bolt" button: open the Operation tab's Bolt section
static bool careerNoEnergy() { return inCareer() && !CAREER.neon(); }   // a gunsmith career: no energy weapons
static bool careerNoGuns() { return inCareer() && CAREER.neon(); }        // a Neon career: no real guns
static void loadDesign(const Design& nd, const std::string& msg);
void openExample(const char* key, const char* msg) { loadDesign(loadPreset(key), msg); }
void openDesignInEditor(const Design& d, const std::string& msg) { loadDesign(d, msg); }   // (career mode's office)
static void loadDesign(const Design& nd, const std::string& msg) {
    A.fitItems.clear(); A.fitSel = -1;   // (attachments belong with the gun they were fitted to)
    A.hist.push_back(designToJson(A.design));
    A.histLabel.resize(A.hist.size() - 1); A.histLabel.push_back("Opened " + (nd.name.empty() ? std::string("another design") : nd.name));
    A.future.clear(); A.futureLabel.clear();
    A.design = nd; syncBarrels(A.design); A.lastSnap = designToJson(A.design); A.sel = {}; A.selVs.clear();
    A.saveName[0] = 0;  // saves under its own name until told otherwise
    save(); fitView();
    toast(msg);
}


// ---------------------------------------------------------------- carves
static bool shapeButtons(std::string& shape) {
    static const char* keys[] = {"circle", "half", "rect", "tri", "cove"};
    static const char* names[] = {ICON_FA_CIRCLE " Circle", ICON_FA_CIRCLE_HALF_STROKE " Half", ICON_FA_SQUARE " Rect", ICON_FA_PLAY " Tri", ICON_FA_BEZIER_CURVE " Round-over"};
    float w = (ImGui::GetContentRegionAvail().x - 3 * ImGui::GetStyle().ItemSpacing.x) / 4;
    bool ch = false;
    for (int i = 0; i < 5; i++) {
        if (i && i != 4) ImGui::SameLine();
        if (accentButton(names[i], shape == keys[i], {i == 4 ? -1.f : w, 0})) { if (shape != keys[i]) ch = true; shape = keys[i]; }
        if (i == 4 && tipHover()) ImGui::SetTooltip("The space between a square's corner and the circle through it (a fillet's opposite).\n"
                                                    "Put it on an edge to round the edge over; Turn picks which corner it takes.");
    }
    return ch;
}
static const char* shapeName(const std::string& s) {
    return s == "half" ? "Half circle" : s == "rect" ? "Rectangle" : s == "tri" ? "Triangle" : s == "cove" ? "Round-over" : "Circle";
}
// The Carve tool's own settings: what the next cut will be.
static void carveToolPanel() {
    bool wasEdited = editedAny;
    ImGui::SeparatorText("Carve tool");
    muted("Click a part's surface to cut into it, or drag to size the cut. It goes straight in from the face you click: "
          "turn the view to cut from the top, the ends or the far side.");
    ImGui::PushID("tool"); shapeButtons(A.carveShape); ImGui::PopID();  // (the selected cut has its own set below)
    tutAnchor("carve:shape");
    if (A.carveShape == "circle") pNumU("Diameter##tool", A.carveW, 0.5, Q::Length, -1, "Used for a plain click. Dragging sets the size instead.");
    else {
        pNumU("Width##tool", A.carveW, 0.5, Q::Length, -1, "Used for a plain click. Dragging sets the size instead.");
        pNumU("Height##tool", A.carveH, 0.5, Q::Length);
    }
    pCheck("Right through##tool", A.carveThrough, "Cut all the way through whatever is in the way of this part.");
    tutAnchor("carve:through");
    if (!A.carveThrough) { pNumU("Depth##tool", A.carveDepth, 0.5, Q::Length, -1, "How deep the cut goes, measured straight in from where you click."); tutAnchor("carve:depth"); }
    A.carveW = std::max(0.2, A.carveW); A.carveH = std::max(0.2, A.carveH); A.carveDepth = std::max(0.1, A.carveDepth);
    editedAny = wasEdited;  // tool settings aren't part of the design
    ImGui::Spacing();
}
// The Measure tool: the line's numbers, and keeping it shown while you move parts with the other tools
static void measureToolPanel() {
    ImGui::SeparatorText("Measure");
    if (!A.measured) { muted("Drag between two points to measure them. It snaps to corners and joints."); return; }
    double dx = A.measureB.x - A.measureA.x, dy = A.measureA.y - A.measureB.y, L = std::hypot(dx, dy);
    auto row = [](const char* k, double v) {
        ImGui::TextDisabled("%s", k); ImGui::SameLine(80 * S());
        ImGui::Text("%.2f mm   %.3f in   %s", v, v / 25.4, fracInch(v).c_str());
    };
    row("Length", L); row("Across", dx); row("Up", dy);
    ImGui::TextDisabled("Angle"); ImGui::SameLine(80 * S()); ImGui::Text("%.1f\xc2\xb0", std::atan2(dy, dx) * 180 / 3.14159265358979);
    ImGui::Checkbox("Keep it shown##measure", &A.measureKeep);
    if (tipHover()) ImGui::SetTooltip("Keep the measuring line on screen when you switch tools,\nso you can move a part and see it line up. (It stays where you drew it.)");
    ImGui::SameLine();
    if (ImGui::SmallButton("Clear##measure")) { A.measured = false; A.measureKeep = false; }
    ImGui::Spacing();
}
// The 3D vertices tool: make the selected part a free 3D mesh, add rings of corners round it, and change the picked
// corners (scale, move, push a face out, remove)
static void meshToolPanel() {
    auto& D = A.design;
    ImGui::SeparatorText("3D vertices");
    if (!(A.sel.kind == 1 && A.sel.idx >= 0 && A.sel.idx < (int)D.bodies.size())) { muted("Click a part to shape it as a free 3D mesh."); return; }
    BodyDef& b = D.bodies[A.sel.idx];
    if (!meshShaped(b)) {
        muted("This part is an outline pushed through its thickness. Make it a 3D mesh and every corner can go anywhere in 3D: cave its sides in, bulge them out, taper it, or pull faces out in any direction. Its shape stays as it is now.");
        if (b.round || carve::tilted(b)) { muted("Turned and leaned parts can't be made meshes yet."); return; }
        if (ImGui::Button(ICON_FA_DICE_D6 "  Make a 3D mesh (G)")) meshMakeFromSelected();
        return;
    }
    auto& sel = meshSel();
    const MeshDef& m = b.mesh;
    ImGui::Text("%d corners, %d faces", (int)m.v.size(), (int)m.f.size());
    auto& faces = meshFaces();
    if (sel.empty()) muted("Click a corner to pick it (Shift: more), or a face (Shift: more faces). Drag to move them. Ctrl+A picks every corner.");
    else if (!faces.empty()) ImGui::Text("%d face%s picked (%d corners)", (int)faces.size(), faces.size() == 1 ? "" : "s", (int)sel.size());
    else ImGui::Text("%d corner%s picked", (int)sel.size(), sel.size() == 1 ? "" : "s");

    ImGui::SeparatorText("Add a ring of corners");
    muted("Cuts round the whole part, adding a corner wherever the cut crosses an edge, and picks the new ring. Then make it smaller to cave the sides in, or bigger to bulge them out.");
    static int axis = 2;
    static float where = 0.5f;
    ImGui::RadioButton("Through its thickness", &axis, 2); ImGui::SameLine();
    ImGui::RadioButton("Front to back", &axis, 0);
    ImGui::RadioButton("Top to bottom", &axis, 1);
    double lo = 1e18, hi = -1e18;
    for (auto& p : m.v) { double c = axis == 0 ? p.x : axis == 1 ? p.y : p.z; lo = std::min(lo, c); hi = std::max(hi, c); }
    ImGui::SetNextItemWidth(160 * S());
    ImGui::SliderFloat("Where##ring", &where, 0.02f, 0.98f, "%.2f");
    if (tipHover()) ImGui::SetTooltip("How far along: 0.5 is the middle.");
    ImGui::SameLine();
    if (ImGui::Button("Add the ring")) meshAddRing(axis, lo + (hi - lo) * where);

    ImGui::SeparatorText("Picked corners");
    ImGui::BeginDisabled(sel.empty());
    {   // smaller or bigger across the picked corners' own flat (a ring round the part shrinks toward its middle)
        double e[3] = {0, 0, 0}, mn[3] = {1e18, 1e18, 1e18}, mx[3] = {-1e18, -1e18, -1e18};
        for (int v : sel) { const P3d& p = m.v[v]; double c[3] = {p.x, p.y, p.z}; for (int k = 0; k < 3; k++) { mn[k] = std::min(mn[k], c[k]); mx[k] = std::max(mx[k], c[k]); } }
        for (int k = 0; k < 3; k++) e[k] = sel.empty() ? 0 : mx[k] - mn[k];
        int flat = e[0] <= e[1] && e[0] <= e[2] ? 0 : e[1] <= e[2] ? 1 : 2;
        auto across = [&](double f) { meshScalePicked(flat == 0 ? 1 : f, flat == 1 ? 1 : f, flat == 2 ? 1 : f); };
        if (ImGui::Button("Smaller")) across(0.9);
        ImGui::SameLine();
        if (ImGui::Button("Bigger")) across(1 / 0.9);
        if (tipHover()) ImGui::SetTooltip("10%% at a time, toward or away from their middle, keeping to their own flat\n(a ring through the thickness shrinks round the part: the sides cave in).");
        static float sc[3] = {100, 100, 100};
        ImGui::SetNextItemWidth(200 * S());
        ImGui::DragFloat3("Scale %##mesh", sc, 0.5f, 1, 1000, "%.0f");
        ImGui::SameLine();
        if (ImGui::Button("Apply##meshscale")) { meshScalePicked(sc[0] / 100, sc[1] / 100, sc[2] / 100); sc[0] = sc[1] = sc[2] = 100; }
        if (tipHover()) ImGui::SetTooltip("Front to back, top to bottom, and in depth, about their middle.");
        static float mv[3] = {0, 0, 0};
        ImGui::SetNextItemWidth(200 * S());
        ImGui::DragFloat3("Move mm##mesh", mv, 0.1f, -500, 500, "%.1f");
        ImGui::SameLine();
        if (ImGui::Button("Apply##meshmove")) { meshMovePicked(mv[0], -mv[1], mv[2]); mv[0] = mv[1] = mv[2] = 0; }
        if (tipHover()) ImGui::SetTooltip("Forward, up, and toward you.");
        ImGui::BeginDisabled(sel.size() < 2);
        if (ImGui::Button("Join into one (M)")) meshJoinPicked();
        ImGui::EndDisabled();
        if (tipHover()) ImGui::SetTooltip("The picked corners become a single corner, half way between them.\nThe faces round them close up (a face left with fewer than three corners goes).");
        ImGui::SameLine();
        ImGui::BeginDisabled(sel.size() != 2);
        if (ImGui::Button("Connect (J)")) meshConnectPicked();
        ImGui::EndDisabled();
        if (tipHover()) ImGui::SetTooltip("Two picked corners on the same face: a new edge between them splits the face in two,\nso you can fold or shape each half on its own.");
        if (ImGui::Button("Remove them (Delete)")) meshRemovePicked();
        if (tipHover()) ImGui::SetTooltip("The faces round them close up.");
    }
    ImGui::EndDisabled();
    ImGui::SeparatorText("Picked faces");
    ImGui::BeginDisabled(faces.empty());
    float ex = (float)meshExtrudeBy();
    ImGui::SetNextItemWidth(90 * S());
    if (ImGui::DragFloat("##extrudeby", &ex, 0.1f, -200, 200, "%.1f mm")) meshExtrudeBy() = ex;
    ImGui::SameLine();
    if (ImGui::Button(faces.size() > 1 ? "Push them out (E)" : "Push the face out (E)")) meshExtrudePicked();
    if (tipHover()) ImGui::SetTooltip("Pushes the picked faces out this far, all together: faces next to each other stay joined,\nwith new side faces only round the outside. Shift-click faces to pick more. Drag them on from there.");
    ImGui::EndDisabled();
    ImGui::Spacing();
    if (ImGui::SmallButton("Back to a flat part")) meshFlatten();
    if (tipHover()) ImGui::SetTooltip("Drop the mesh: the part becomes an outline again, its biggest cross-section,\npushed straight through its thickness.");
    ImGui::Spacing();
}
// The Scale tool: the box's size, typed; a percentage; and what a corner drag does
static void scaleToolPanel() {
    auto& D = A.design;
    ImGui::SeparatorText("Scale");
    if (!(A.sel.kind == 1 && A.sel.idx >= 0 && A.sel.idx < (int)D.bodies.size())) {
        muted("Click a part to scale it. Then drag a corner of its box to make it bigger or smaller (Shift: stretch freely), or an edge to stretch it one way. Ctrl: about its middle. Or type sizes here.");
        return;
    }
    std::vector<int> parts = weldedWith(D, A.sel.idx);
    std::vector<int> corners = A.selVs.size() >= 2 ? A.selVs : std::vector<int>{};
    V2 lo, hi;
    if (!scaleBox(D, parts, corners, lo, hi)) return;
    if (!corners.empty()) muted("Scaling the %d picked corners. (Click the part's outline away from its corners to scale all of it.)", (int)corners.size());
    else if (parts.size() > 1) muted("Scaling the welded piece: %d parts together.", (int)parts.size());
    V2 c{(lo.x + hi.x) / 2, (lo.y + hi.y) / 2};
    double W = hi.x - lo.x, Hh = hi.y - lo.y, T = 0;
    for (int i : parts) T = std::max(T, D.bodies[i].thick);
    double w = W, h = Hh, t = T;
    bool changed = false;
    double sx = 1, sy = 1, sz = 1;
    if (pNumU("Width##scale", w, 0.5, Q::Length, 1, "Front to back, in the side view.") && W > 1e-6 && w > 0.1) { sx = w / W; if (A.scaleKeep) sy = sz = sx; changed = true; }
    if (pNumU("Height##scale", h, 0.5, Q::Length, 1, "Top to bottom, in the side view.") && Hh > 1e-6 && h > 0.1) { sy = h / Hh; if (A.scaleKeep) sx = sz = sy; changed = true; }
    if (corners.empty() && pNumU("Thickness##scale", t, 0.5, Q::Length, 1, "Across the gun (the thickest part of the piece). Round parts take theirs from their outline.") && T > 1e-6 && t > 0.1) {
        sz = t / T; if (A.scaleKeep) sx = sy = sz; changed = true;
    }
    if (!corners.empty()) sz = 1;
    if (changed) { scaleParts(D, parts, c, sx, sy, sz, corners); editedAny = true; }
    static double pct = 100;
    float wb = ImGui::GetContentRegionAvail().x;
    pNum("By", pct, 1, "%.0f%%", "Scale everything by this much, about its middle (100% = no change).");
    pct = std::clamp(pct, 2.0, 5000.0);
    if (ImGui::Button("Scale by that", {wb, 0}) && std::fabs(pct - 100) > 1e-6) {
        double s = pct / 100;
        scaleParts(D, parts, c, s, s, corners.empty() && A.scaleDepth ? s : 1, corners);
        editedAny = true;
    }
    pCheck("Keep proportions", A.scaleKeep, "Typing one size scales the others to match.");
    pCheck("Thickness too", A.scaleDepth, "Dragging a corner (without Shift) and Scale by that also scale the thickness.");
    muted("Pins, slots, spring ends, the breech face, muzzle and hands on the part go with it. Springs keep their length and strength.");
}
static void engraveToolPanel() {
    bool wasEdited = editedAny;
    ImGui::SeparatorText("Engraving pen");
    muted("Click a part to pick it, then draw on it, or write on it. Any face, from any side: turn the view to engrave the top or the far side. Engravings are looks only.");
    float w3 = (ImGui::GetContentRegionAvail().x - 2 * ImGui::GetStyle().ItemSpacing.x) / 3;
    const char* modes[3] = {"Draw", "Text", "Erase"};
    for (int k = 0; k < 3; k++) { if (k) ImGui::SameLine(); if (accentButton(modes[k], A.engraveMode == k, {w3, 0})) A.engraveMode = k; }
    if (A.engraveMode == 1) {
        prop("Text", "Capitals, figures and the usual signs (. , - / : # and more). Small letters are written as capitals.");
        inputText("##etext", A.engraveText);
        pNumU("Letter height", A.engraveSize, 0.5, Q::Length, -1, "How tall the capitals are.");
        pNum("Turn", A.engraveTurn, 5, "%.0f\xc2\xb0", "Turns the text on the surface. 0 reads along the gun.");
        A.engraveSize = std::clamp(A.engraveSize, 0.5, 100.0);
    }
    if (A.engraveMode != 2) {
        pNumU("Line width", A.engraveWidth, 0.1, Q::Length, -1, "How wide the pen cuts.");
        A.engraveWidth = std::clamp(A.engraveWidth, 0.1, 5.0);
        prop("Colour", "What shows in the cut: bare metal, a dark fill, gold inlay or a white fill.");
        static const char* names[] = {"Bright (bare metal)", "Dark", "Gold inlay", "White fill", "Red fill"};
        static const char* hexes[] = {"#dcd8d0", "#161616", "#d4a640", "#f2f2ee", "#b83228"};
        int ci = -1; for (int k = 0; k < 5; k++) if (A.engraveColor == hexes[k]) ci = k;
        if (ImGui::BeginCombo("##ecol", ci >= 0 ? names[ci] : "Your own")) {
            for (int k = 0; k < 5; k++) if (ImGui::Selectable(names[k], ci == k)) A.engraveColor = hexes[k];
            ImGui::EndCombo();
        }
        Color cc = hexColor(A.engraveColor);
        float col[3] = {cc.r / 255.f, cc.g / 255.f, cc.b / 255.f};
        ImGui::SameLine();
        if (ImGui::ColorEdit3("##ecolpick", col, ImGuiColorEditFlags_NoInputs)) A.engraveColor = TextFormat("#%02x%02x%02x", (int)(col[0] * 255), (int)(col[1] * 255), (int)(col[2] * 255));
    }
    editedAny = wasEdited;  // tool settings aren't part of the design
    if (A.sel.kind == 1 && A.sel.idx >= 0 && A.sel.idx < (int)A.design.bodies.size()) {
        auto& b = A.design.bodies[A.sel.idx];
        ImGui::TextDisabled("%d engraving%s on this part.", (int)b.marks.size(), b.marks.size() == 1 ? "" : "s");
        if (!b.marks.empty() && dangerButton("Clear this part's engravings", {-1, 0})) { b.marks.clear(); commit(); }
    }
    ImGui::Spacing();
}
// A Picatinny rail: which way it faces, how long, its slots
static void railSection(BodyDef& b) {
    if (!b.rail.on || !section("Picatinny rail", true)) return;
    double L = std::hypot(b.rail.b.x - b.rail.a.x, b.rail.b.y - b.rail.a.y);
    ImGui::TextDisabled("%s long, %d slots (MIL-STD-1913: 10.01 mm apart, 21.2 mm wide).", fmtQ(Q::Length, L).c_str(), (int)mounts::railSlots(b).size());
    static const char* faces[] = {"On top", "Underneath", "On the right side", "On the left side"};
    int f = b.rail.face;
    prop("Faces", "Which way attachments on it point. On a side, the rail lies flat against the part it's welded to.");
    ImGui::SetNextItemWidth(-1);
    if (ImGui::Combo("##railface", &f, faces, 4) && f != b.rail.face) {
        int bi = A.design.bodyIndex(b.rail.base);
        double z = bi >= 0 ? mounts::sideRailZ(A.design.bodies[bi], f) : b.z;
        if ((f <= 1) != (b.rail.face <= 1) && bi < 0) z = b.z;
        b.rail.face = f; b.z = z;
        mounts::regenRail(b);
        editedAny = true;
    }
    double len = L;
    if (pNumU("Length##rail", len, 1, Q::Length, -1, "Longer or shorter, from where it starts: the slots are cut again to match.") && len >= 10) {
        b.rail.b = {b.rail.a.x + (b.rail.b.x - b.rail.a.x) * len / L, b.rail.a.y + (b.rail.b.y - b.rail.a.y) * len / L};
        mounts::regenRail(b);
    }
    muted("Attachments clamp on anywhere along it, slot to slot. It's a real part: it has weight, and it's welded to what it sits on.");
}

// Attachment points on this part: their kinds, which way attachments face on them
static void mountsSection(BodyDef& b) {
    if (b.mounts.empty() && A.tool != Tool::Mount) return;
    if (!section(b.mounts.empty() ? "Attachment points" : TextFormat("Attachment points (%d)###mounts", (int)b.mounts.size()), true)) return;
    if (b.mounts.empty()) { muted("None yet: click this part's surface with the Mount tool."); return; }
    if (A.selMount >= (int)b.mounts.size()) A.selMount = -1;
    for (int k = 0; k < (int)b.mounts.size(); k++)
        if (ImGui::Selectable(TextFormat("%s##mt%d", b.mounts[k].type.c_str(), k), A.selMount == k)) A.selMount = A.selMount == k ? -1 : k;
    if (A.selMount < 0) { muted("Click one to change it."); return; }
    MountDef& m = b.mounts[A.selMount];
    prop("Kind", "Attachments fit points of the same kind. Pick a common one or type your own\n(a maker's own mount, say): the attachment designer will offer the same names.");
    char tb[64]; std::snprintf(tb, sizeof tb, "%s", m.type.c_str());
    ImGui::SetNextItemWidth(-28 * S());
    if (ImGui::InputText("##mtype", tb, sizeof tb)) { m.type = tb; A.mountType = m.type; }
    if (ImGui::IsItemDeactivatedAfterEdit()) editedAny = true;
    ImGui::SameLine(0, 2 * S());
    if (ImGui::BeginCombo("##mtypes", nullptr, ImGuiComboFlags_NoPreview)) {
        for (auto& t : mounts::commonMountTypes()) if (ImGui::Selectable(t.c_str(), m.type == t)) { m.type = t; A.mountType = t; editedAny = true; }
        ImGui::EndCombo();
    }
    pNum("Turn##mount", m.spin, 5, "%.0f\xc2\xb0", "Which way an attachment on it faces, turned about the point.");
    pNumU("X##mount", m.at.x, 0.5, Q::Length, -1, "Along the gun: + toward the muzzle.", SIGNED);
    double y = -m.at.y;
    if (pNumU("Y##mount", y, 0.5, Q::Length, -1, "+ up.", SIGNED)) m.at.y = -y;
    pNumU("Z##mount", m.atZ, 0.5, Q::Length, -1, "Across, from the part's middle: + toward the gun's right side.", SIGNED);
    if (dangerButton("Remove##mount", {-1, 0})) { b.mounts.erase(b.mounts.begin() + A.selMount); A.selMount = -1; editedAny = true; }
}

// The part's carves: pick one to change it.
static void carvesSection(BodyDef& b) {
    if (!section(b.carves.empty() ? "Carves" : TextFormat("Carves (%d)###carves", (int)b.carves.size()), !b.carves.empty() || A.tool == Tool::Carve)) return;
    if (b.carves.empty()) { muted("None yet. Pick the Carve tool, then click this part's surface to cut a hole, slot or pocket."); return; }
    if (A.selCarve >= (int)b.carves.size()) A.selCarve = -1;
    if (b.rollOn || b.magazine) {
        ImGui::PushTextWrapPos(0);
        ImGui::TextColored(ImVec4{1.f, 0.62f, 0.3f, 1.f}, "%s", b.rollOn ? "This part turns on the bore: for now its cuts only change how it looks. The physics uses the plain outline."
                                                     : "On magazines, cuts only change the look for now. The physics uses the plain outline.");
        ImGui::PopTextWrapPos();
    }
    if (accentButton(A.cutPick ? ICON_FA_CROSSHAIRS "  Picking cuts in the view" : ICON_FA_CROSSHAIRS "  Pick cuts in the view", A.cutPick, {-1, 0})) A.cutPick = !A.cutPick;
    if (tipHover()) ImGui::SetTooltip("On: this part's cuts are all shown, and a click on one in the view picks it\n(on its dot or anywhere inside its outline); drag it to move it. Clicks elsewhere work as usual.");
    for (int k = 0; k < (int)b.carves.size(); k++) {
        auto& c = b.carves[k];
        std::string t = std::string(shapeName(c.shape)) + " " + fmtQ(Q::Length, c.w);
        if (c.shape != "circle" || c.h != c.w) t += " x " + fmtQ(Q::Length, c.h);
        t += c.depth > 0 ? ", " + fmtQ(Q::Length, c.depth) + " deep" : ", right through";
        if (!c.name.empty()) t = c.name + "   (" + t + ")";
        if (ImGui::Selectable((t + "##cv" + std::to_string(k)).c_str(), A.selCarve == k)) A.selCarve = A.selCarve == k ? -1 : k;
        if (A.selCarve == k && ImGui::IsWindowAppearing()) ImGui::SetScrollHereY();
        if (k == 0) tutAnchor("carves:list");
    }
    if (A.selCarve < 0) { muted("Click one to change it, or pick it in the view. Del removes the selected one."); return; }
    CarveDef& c = b.carves[A.selCarve];
    ImGui::Spacing();
    {   // its name
        prop("Name", "Your name for this cut: \"Front serrations\", \"Ejection port\". Shown in the list and in the view.");
        char nb[64]; std::snprintf(nb, sizeof nb, "%s", c.name.c_str());
        ImGui::SetNextItemWidth(-1);
        if (ImGui::InputTextWithHint("##cutname", ("Cut " + std::to_string(A.selCarve + 1)).c_str(), nb, sizeof nb)) c.name = nb;
        if (ImGui::IsItemDeactivatedAfterEdit()) editedAny = true;
    }
    ImGui::PushID("cut");
    bool shapeHit = shapeButtons(c.shape);
    ImGui::PopID();
    if (shapeHit) { if (c.shape == "circle") c.h = c.w; editedAny = true; }
    if (c.shape == "circle" && c.h == c.w) { if (pNumU("Diameter##cut", c.w, 0.5, Q::Length)) c.h = c.w; }
    else { pNumU("Width##cut", c.w, 0.5, Q::Length); pNumU("Height##cut", c.h, 0.5, Q::Length); }
    bool through = c.depth <= 0;
    if (pCheck("Right through##cut", through, "Cut all the way through the part.")) c.depth = through ? 0 : 4;
    tutAnchor("carve:through");
    if (!through) pNumU("Depth##cut", c.depth, 0.5, Q::Length, -1, "How deep it goes, straight in from where it starts.");
    // aim: which way it goes in. 0, 0 is straight into the near side.
    double L = std::sqrt(c.dx * c.dx + c.dy * c.dy + c.dz * c.dz);
    if (L < 1e-9) { c.dz = -1; L = 1; }
    double tilt = std::asin(std::clamp(c.dy / L, -1.0, 1.0)) * 180 / PI, turn = std::atan2(c.dx / L, -c.dz / L) * 180 / PI;
    if (std::fabs(std::fabs(tilt) - 90) < 1e-6) turn = 0;
    bool aim = pNum("Turn##cut", turn, 5, "%.1f\xc2\xb0", "Which way it points, seen from above: 0 cuts into the near side, 180 into the far side,\n"
                                                   "90 from the back toward the muzzle, -90 from the muzzle end backward.");
    tutAnchor("carve:aim");
    aim |= pNum("Tilt##cut", tilt, 5, "%.1f\xc2\xb0", "Up or down: 90 cuts straight down from the top, -90 straight up from below.");
    if (aim) {
        tilt = std::clamp(tilt, -90.0, 90.0);
        double tr = turn * PI / 180, pr = tilt * PI / 180;
        c.dx = std::cos(pr) * std::sin(tr); c.dy = std::sin(pr); c.dz = -std::cos(pr) * std::cos(tr);
    }
    pNum("Spin##cut", c.spin, 5, "%.1f\xc2\xb0", "Turns the shape about the way it goes in.");
    if (section("Position (X, Y, Z)", true)) {  // where the cut starts, on the face it goes in from
        pNumU("X##cut", c.at.x, 0.5, Q::Length, -1, "Along the gun: + toward the muzzle.", SIGNED);
        double y = -c.at.y;   // shown with + up
        if (pNumU("Y##cut", y, 0.5, Q::Length, -1, "Up and down: + is up.", SIGNED)) c.at.y = -y;
        pNumU("Z##cut", c.atZ, 0.5, Q::Length, -1, "Across the gun, from the part's middle: + is the gun's right side (toward you in the side view).", SIGNED);
    }
    c.w = std::max(0.2, c.w); c.h = std::max(0.2, c.h); c.depth = std::max(0.0, c.depth);
    // copies: as many as you like, each a set step on from the last (0 = right on top of it, to move by hand)
    if (section("Duplicate and mirror", true)) {
        prop("Copies", "How many copies Duplicate makes.");
        ImGui::SetNextItemWidth(-1);
        ImGui::InputInt("##dupn", &A.dupCount); A.dupCount = std::clamp(A.dupCount, 1, 100);
        double sy = -A.dupStep[1];
        pNumU("Step X##dup", A.dupStep[0], 0.5, Q::Length, -1, "Each copy this far on from the last: + toward the muzzle.", SIGNED);
        if (pNumU("Step Y##dup", sy, 0.5, Q::Length, -1, "+ up.", SIGNED)) A.dupStep[1] = -sy;
        pNumU("Step Z##dup", A.dupStep[2], 0.5, Q::Length, -1, "+ toward the gun's right side.", SIGNED);
        float w2 = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2;
        if (ImGui::Button(A.dupCount > 1 ? TextFormat("Duplicate x%d##cut", A.dupCount) : "Duplicate##cut", {w2, 0})) {
            CarveDef base = c;
            for (int n = 1; n <= A.dupCount; n++) {
                CarveDef d = base; d.at.x += A.dupStep[0] * n; d.at.y += A.dupStep[1] * n; d.atZ += A.dupStep[2] * n;
                if (!d.name.empty()) d.name += " " + std::to_string(n + 1);
                b.carves.push_back(d);
            }
            A.selCarve = (int)b.carves.size() - 1; editedAny = true;
            return;
        }
        if (tipHover()) ImGui::SetTooltip("Copies of this cut, each Step on from the last.\nWith the step at 0 the copy sits exactly on the original: drag it where you want it.");
        ImGui::SameLine();
        if (dangerButton("Remove##cut", {w2, 0})) { b.carves.erase(b.carves.begin() + A.selCarve); A.selCarve = -1; editedAny = true; return; }
        // mirror: a copy the other way round, across the part's middle
        float w3 = (ImGui::GetContentRegionAvail().x - 2 * ImGui::GetStyle().ItemSpacing.x) / 3;
        double lo[2] = {1e9, 1e9}, hi[2] = {-1e9, -1e9};
        for (auto& p : b.pts) { lo[0] = std::min(lo[0], p.x); hi[0] = std::max(hi[0], p.x); lo[1] = std::min(lo[1], p.y); hi[1] = std::max(hi[1], p.y); }
        static const char* lab[] = {"Mirror X##cut", "Mirror Y##cut", "Mirror Z##cut"};
        static const char* tip[] = {"A copy mirrored front to back, across the middle of the part.",
                                    "A copy mirrored top to bottom, across the middle of the part.",
                                    "A copy mirrored across the gun, onto the other side of the part (left to right)."};
        for (int a = 0; a < 3; a++) {
            if (a) ImGui::SameLine();
            if (ImGui::Button(lab[a], {w3, 0}) && !b.pts.empty()) {
                CarveDef m = carve::mirrored(c, a, a == 2 ? 0 : (lo[a] + hi[a]) / 2);
                if (!m.name.empty()) m.name += " (mirrored)";
                b.carves.push_back(m); A.selCarve = (int)b.carves.size() - 1; editedAny = true;
                return;
            }
            if (tipHover()) ImGui::SetTooltip("%s", tip[a]);
        }
    }
}

// ---------------------------------------------------------------- inspect: a part

// ---------------------------------------------------------------- where it's held (posed on the bench)
static void heldSummary() {
    std::string h = heldWith(A.design);
    if (h.empty()) muted("Not posed yet: on the Test bench, press Pose to place the hands and shoulder.");
    else muted("Held with %s%s. Change it with Pose on the Test bench.", h.c_str(), A.design.pose.butt.on ? ", against the shoulder" : "");
}
// Merge, keep the overlap, or cut away: this part's outline combined with another's. The other part goes unless kept.
static bool combineSection(BodyDef& b) {
    Design& D = A.design;
    static std::string other;
    static bool keepOther = false;
    if (!ImGui::TreeNodeEx("Combine with another part", ImGuiTreeNodeFlags_SpanAvailWidth)) return false;
    if (tipHover()) ImGui::SetTooltip("Merge two parts into one outline, keep only where they overlap, or cut one out of the other.");
    int oi = D.bodyIndex(other);
    if (oi < 0 || D.bodies[oi].id == b.id) { other.clear(); oi = -1; }
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##combwith", oi >= 0 ? D.bodies[oi].name.c_str() : "Pick the other part...")) {
        for (auto& o : D.bodies) {
            if (o.id == b.id) continue;
            ImGui::PushID(o.id.c_str());
            if (ImGui::Selectable(o.name.c_str(), o.id == other)) other = o.id;
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    ImGui::Checkbox("Keep the other part", &keepOther);
    if (tipHover()) ImGui::SetTooltip("Off: the other part is used up (removed, with its joints). On: it stays as it is.");
    bool done = false;
    if (oi >= 0) {
        const BodyDef& o = D.bodies[oi];
        float w3 = (ImGui::GetContentRegionAvail().x - 2 * ImGui::GetStyle().ItemSpacing.x) / 3;
        int op = -1;
        if (ImGui::Button("Merge", {w3, 0})) op = 0;
        if (tipHover()) ImGui::SetTooltip("One outline covering both. It takes the depth of both together.");
        ImGui::SameLine(); if (ImGui::Button("Keep overlap", {w3, 0})) op = 1;
        if (tipHover()) ImGui::SetTooltip("Only where the two overlap is left, in the depth they share.");
        ImGui::SameLine(); if (ImGui::Button("Cut away", {w3, 0})) op = 2;
        if (tipHover()) ImGui::SetTooltip("The other part's outline is cut out of this one, through its whole depth.\n(For a cut only partway in, use the Carve tool.)");
        if (op >= 0) {
            std::vector<V2> out; std::vector<double> rad; std::string why;
            double n0 = b.z - b.thick / 2, n1 = b.z + b.thick / 2, m0 = o.z - o.thick / 2, m1 = o.z + o.thick / 2;
            if (b.magazine && b.gen.on) toast("This magazine's shape comes from its settings: turn off its generated shape first.");
            else if (op == 1 && std::min(n1, m1) - std::max(n0, m0) < 0.05) toast("They don't overlap in depth: nothing would be left.");
            else if (!combineOutlines(b, o, op, out, &why, &rad)) toast("Can't: " + why + ".");
            else {
                if (meshShaped(b)) { b.mesh = {}; b.meshRef.clear(); toast("Combined as flat outlines: the 3D mesh is now an ordinary part."); }
                b.pts = out; b.rad = rad; b.bulge.assign(out.size(), 0.0);
                if (op == 0) { b.z = (std::min(n0, m0) + std::max(n1, m1)) / 2; b.thick = std::max(n1, m1) - std::min(n0, m0); }
                if (op == 1) { double z0 = std::max(n0, m0), z1 = std::min(n1, m1); b.z = (z0 + z1) / 2; b.thick = z1 - z0; }
                std::string me = b.id, oid = o.id, oname = o.name;
                if (!keepOther) {
                    D.bodies.erase(D.bodies.begin() + oi);
                    dropPartJoints(D, oid);
                    for (HandHold* h : {&D.pose.firing, &D.pose.support, &D.pose.butt}) if (h->part == oid) h->part = me;
                }
                A.sel = {1, D.bodyIndex(me), -1}; A.selVs.clear(); A.selCarve = -1;
                other.clear();
                commit();
                const char* verb = op == 0 ? "Merged with " : op == 1 ? "Kept the overlap with " : "Cut away ";
                bool depths = std::fabs(n0 - m0) > 0.05 || std::fabs(n1 - m1) > 0.05;
                std::string note = op == 0 && depths ? " They were at different depths: a part has one depth, so it now fills both all over (use Weld to keep them as they were)." : "";
                toast(std::string(verb) + oname + (why.empty() ? "." : ": " + why + ".") + note + " Ctrl+Z undoes it.");
                done = true;
            }
        }
        if (!done) muted("The result is one outline. Corners keep their rounding where they survive; curved edges come back as short straight pieces.");
    }
    ImGui::TreePop();
    return done;
}

// (0.9.40, the owner's: "it's not detecting that there's a magazine in Firing") a removable magazine needs a well to sit in:
// the Magazine tab's Make-a-magazine button used to set the flag and nothing else, leaving one the gun couldn't use
static void makeRemovableMag(BodyDef& b) {
    // (0.10.19) a magazine is held by its well, not by bumping into things: off the collision layers, like every fitted
    // one (a drawn block left solid pushed against the frame it sits in, and the gun didn't fire at all)
    b.magazine = true; b.magFixed = false; b.fixed = false; b.ghost = true; b.layer = "none";
    if (magwellIndex(b.id) < 0) makeMagwell(b);
}
static bool wellless(const BodyDef& b) { return b.magazine && !b.magFixed && magwellIndex(b.id) < 0; }
// the magazine has no well: say so plainly and offer both ways out
// (0.10.20) a built-in box magazine takes stripper clips unless told otherwise (a tube or a belt doesn't); older
// blueprints keep what they had: only a magazine made built in now gets them
static void builtInBox(BodyDef& b) {
    if (b.roundStyle != "line" && b.feedPawl.empty() && b.clip == "none") b.clip = "stripper";
}
static void welllessFix(BodyDef& b, int id) {
    if (!wellless(b)) return;
    warn((std::string(b.name.empty() ? "This magazine" : b.name) + " has no magazine well, so the gun can't use it. "
          "Give it a well (it slides in from below, along the green line), or make it built in.").c_str());
    float w2 = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2;
    ImGui::PushID(id);
    if (accentButton("Give it a magazine well", true, {w2, 0})) { makeRemovableMag(b); A.nextLabel = "Magazine well for " + b.name; editedAny = true; }
    ImGui::SameLine();
    if (ImGui::Button("Make it built in", {w2, 0})) { b.magFixed = true; b.fixed = true; b.layer = "none"; builtInBox(b); A.nextLabel = b.name + " built in"; editedAny = true; }
    ImGui::PopID();
}
// The magazine settings (its own tab since 0.8.56; they used to be a section of the part panel)
static void magazineEditor(BodyDef& b) {
    auto& D = A.design; (void)D;
    int kind = !b.magazine ? 0 : b.magFixed ? 2 : 1, wasKind = kind;
    prop("Magazine", "Removable: you swap it. It slides in and out along its insertion path (the green line).\n"
                     "Built in: part of the gun, like an internal box or a tube. You load it in place,\n"
                     "a round at a time (drag rounds to its feed end) or topped up (T on the bench).");
    if (ImGui::Combo("##magkind", &kind, "Not a magazine\0Removable\0Built in\0")) editedAny = true;
    tutAnchor("mag:kind");
    if (kind != wasKind) {
        std::string id = b.id;
        auto dropWell = [&] { D.joints.erase(std::remove_if(D.joints.begin(), D.joints.end(), [&](const JointDef& j) { return j.type == "magwell" && j.a == id; }), D.joints.end()); };
        if (kind == 0) { b.magazine = false; b.magFixed = false; b.ghost = false; if (b.layer == "none") b.layer = "ABC"; dropWell(); }
        else if (kind == 1) makeRemovableMag(b);
        else { b.magazine = true; b.magFixed = true; b.fixed = true; b.layer = "none"; dropWell(); builtInBox(b); }
    }
    if (b.magazine) {
        welllessFix(b, 7300);
        prop("Capacity");
        ImGui::DragInt("##cap", &b.magCap, 0.2f, 1, 200, "%d rounds"); markEdit();
        b.magCap = std::clamp(b.magCap, 1, 200);
        if (!(b.gen.on && !b.gen.byHand) && b.roundStyle != "line") {   // any box magazine can stick out to the side (a fitted one: Position below)
            int sw = b.sideways > 0 ? 2 : b.sideways < 0 ? 1 : 0;
            prop("Sticks out", "Draw it below the gun like any magazine, with its top round under the bolt.\n"
                               "Left or right side: on the bench it swings out across the gun about that top round,\n"
                               "like a Sten's or a Sterling's. The bolt strips the round lying at its mouth and pushes it back in\n"
                               "as it rides over it; released, it slides out sideways. In the designer it stays where you drew it\n"
                               "(so you can shape it), with a see-through copy where it goes.\n"
                               "Cut an opening in the receiver's wall for it (Holes), or it goes through the wall.");
            if (ImGui::Combo("##sideways", &sw, "Where it's drawn\0Left side\0Right side\0")) { b.sideways = sw == 2 ? 1 : sw == 1 ? -1 : 0; editedAny = true; }
            tutAnchor("mag:sideways");
        }
        {   // how the rounds sit inside: along a path you draw, side by side or nose to tail
            int st = b.roundStyle == "line" ? 1 : 0;
            prop("Rounds sit", "Side by side: stacked across the path, like a box magazine.\n"
                               "Nose to tail: one behind another along the path, like a tube under a barrel.");
            if (ImGui::Combo("##rstyle", &st, "Side by side\0Nose to tail\0")) {
                b.roundStyle = st ? "line" : "side"; editedAny = true;
                if (st) b.tubeFeed = "physical";  // a tube made now feeds the real way
            }
            if (st && A.design.breech.physicalFeed) {
                int tf = b.tubeFeed == "physical" ? 0 : 1;
                prop("Rounds leave", "Pushed out: the tube's spring pushes each round out of its mouth, head first, as a real round.\n"
                                     "Something you draw has to take it from there, like a lifter that raises it to the bore,\n"
                                     "and anything in the way (a lifter that's up) holds the next one back. See the pump-action example.\n"
                                     "When the action opens: the round simply reaches the chamber once the action has opened far enough\n"
                                     "(how tubes worked in older versions).");
                if (ImGui::Combo("##tubefeed", &tf, "Pushed out of the mouth\0When the action opens (simple)\0")) { b.tubeFeed = tf == 0 ? "physical" : "simple"; editedAny = true; }
                tutAnchor("mag:tubefeed");
            }
            if (b.roundPath.size() >= 2)
                muted("Round path: %d points. Drag them in the view. The first is where rounds are fed from.", (int)b.roundPath.size());
            else
                muted(st ? "Draw the path the rounds follow, starting at the mouth." : "Laid out automatically. Draw a path to arrange them yourself, starting where the top round sits.");
            float w2 = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2;
            if (ImGui::Button("Draw the round path", {b.roundPath.empty() ? -1.f : w2, 0})) {
                A.tool = Tool::RoundPath; A.draft.clear(); A.drafting = true; A.draftHasF = false;
                toast("Click along the inside of the magazine, starting at the feed end. Enter to finish.");
            }
            tutAnchor("mag:roundpath");
            if (!b.roundPath.empty()) { ImGui::SameLine(); if (ImGui::Button("Automatic", {w2, 0})) { b.roundPath.clear(); editedAny = true; } }
            if (st == 0) {  // a belt instead of a spring
                int by = b.feedPawl.empty() ? 0 : 1;
                prop("Moved by", "Its spring: a follower pushes each round up to the lips (a box).\n"
                                 "A pawl: a belt. A part you choose moves it on one round each time it travels the stroke\n"
                                 "away from where it rests and comes back. The next round lies in the tray at the first point\n"
                                 "of the round path; the rest of the belt hangs out of the side. A round still in the tray\n"
                                 "stops the belt. See the belt-fed example.");
                if (ImGui::Combo("##movedby", &by, "Its spring\0A pawl (a belt)\0")) {
                    if (by == 0) b.feedPawl.clear();
                    else { b.feedPawl = D.breech.on ? D.breech.breech : ""; if (b.feedPawl.empty()) for (auto& o : D.bodies) if (!o.fixed && !o.magazine) { b.feedPawl = o.id; break; } }
                    editedAny = true;
                }
                if (by == 1) {
                    pBody("Pawl", b.feedPawl, false);
                    if (tipHover()) ImGui::SetTooltip("The part whose stroke moves the belt: the bolt itself, or an arm you draw and link to it.");
                    pNumU("Pawl stroke", b.pawlStroke, 0.5, Q::Length, 1, "How far the pawl must travel from where it rests to catch the next link.\nLonger than the part can actually travel, and the belt never moves.");
                    b.pawlStroke = std::clamp(b.pawlStroke, 0.5, 500.0);
                    if (b.roundPath.size() < 2) warn("Draw the round path: its first point is where the round lies in the tray.");
                }
            }
            {
                int ck = b.clip == "stripper" ? 1 : b.clip == "enbloc" ? 2 : 0;
                prop("Loaded with", "Loose rounds: reloading fills it.\n"
                                    "Stripper clips: R opens the action (if it's shut), strips one clip's worth in over the magazine and closes it\n"
                                    "on the top round; on the range, the same. Pose > Animations > Make it for me builds a clip reload.\n"
                                    "En-bloc clip: the clip goes in with the rounds. Only a full clip fits, so it can't be topped up,\n"
                                    "and the empty clip is thrown out after the last round.");
                if (ImGui::Combo("##clip", &ck, "Loose rounds\0Stripper clips\0En-bloc clip\0")) { b.clip = ck == 1 ? "stripper" : ck == 2 ? "enbloc" : "none"; editedAny = true; }
                if (ck == 1) {
                    prop("Rounds per clip", "How many rounds one clip holds. R tops up one clip's worth;\n"
                                            "a reload animation can show it: Pose > Animations, keys Clip in hand,\nStrip the rounds in, Throw the clip away.");
                    int top = std::max(2, b.magCap);
                    b.clipSize = std::clamp(b.clipSize, 1, top);
                    ImGui::SliderInt("##clipsize", &b.clipSize, 1, top, "%d rounds"); markEdit();
                    b.clipSize = std::clamp(b.clipSize, 1, top);
                }
            }
        }
        int mi = magwellIndex(b.id);
        if (mi >= 0 && magSideOf(b)) muted("It sticks out of the %s side: it slides in and out sideways, across the gun.", magSideOf(b) > 0 ? "right" : "left");
        else if (mi >= 0 && D.joints[mi].path.size() >= 2) {
            auto& j = D.joints[mi];
            double dx = j.path.back().x - j.path.front().x, dy = j.path.back().y - j.path.front().y;
            double travel = std::hypot(dx, dy), ang = std::atan2(dx, dy) / DEG2RAD, t0 = travel, a0 = ang;
            if (j.pathAng.size() != j.path.size()) j.pathAng.resize(j.path.size(), 0.0);
            if (j.path.size() == 2) {   // a straight path: its length and angle
                pNumU("Drop-out travel", travel, 1, Q::Length);
                pNum("Well angle", ang, 1, "%.1f\xc2\xb0", "0 is straight down.");
                if (travel != t0 || ang != a0) {
                    travel = std::max(5.0, travel);
                    j.path = {j.path.front(), {j.path.front().x + travel * std::sin(ang * DEG2RAD), j.path.front().y + travel * std::cos(ang * DEG2RAD)}};
                    if (b.gen.on && ang != a0) { b.gen.angle = ang; generateMagazine(D, A.sel.idx); }  // (this is what turns it, even right over)
                    editedAny = true;
                }
            }
            // the insertion path: bends, and how far the magazine has rocked at each point (rock-in magazines)
            for (size_t k = 1; k < j.path.size(); k++) {
                char lb[40];
                if (k + 1 == j.path.size()) std::snprintf(lb, sizeof lb, "Tilt at the mouth"); else std::snprintf(lb, sizeof lb, "Tilt at bend %d", (int)k);
                pNum(lb, j.pathAng[k], 0.5, "%.1f\xc2\xb0", "How far the magazine has rocked by the time it reaches this point.\n"
                                                      "Rock-in magazines go in at an angle and rock back as they seat.");
            }
            {
                float w2 = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2;
                if (ImGui::Button("Add a bend", {w2, 0})) {   // halfway along the last stretch
                    size_t n = j.path.size();
                    V2 a = j.path[n - 2], c = j.path[n - 1];
                    j.path.insert(j.path.end() - 1, {(a.x + c.x) / 2, (a.y + c.y) / 2});
                    j.pathAng.insert(j.pathAng.end() - 1, (j.pathAng[n - 2] + j.pathAng[n - 1]) / 2);
                    editedAny = true;
                }
                if (tipHover()) ImGui::SetTooltip("Adds a point to the insertion path. Drag the green points in the view to shape it.");
                ImGui::SameLine();
                ImGui::BeginDisabled(j.path.size() <= 2);
                if (ImGui::Button("Straighten", {w2, 0})) { j.path = {j.path.front(), j.path.back()}; j.pathAng = {j.pathAng.front(), j.pathAng.back()}; editedAny = true; }
                ImGui::EndDisabled();
            }
            pBody("Well is in", j.b, true);
            prop("Released by");
            if (ImGui::BeginCombo("##rel", j.rel.empty() ? "The key only" : bname(j.rel).c_str())) {
                if (ImGui::Selectable("The key only", j.rel.empty())) { j.rel = ""; editedAny = true; }
                for (auto& o : D.bodies) if (o.id != b.id && ImGui::Selectable((o.name + "##rel" + o.id).c_str(), j.rel == o.id)) { j.rel = o.id; editedAny = true; }
                ImGui::EndCombo();
            }
            if (!j.rel.empty()) pNumU("when it moves", j.releaseAt, 0.5, Q::Length, -1, nullptr, SIGNED);
        }
        bool gen = b.gen.on;
        if (pCheck("Fit to cartridge", gen, "Shapes the magazine around the cartridge: the body, lips and follower.")) {
            b.gen.on = false;
            if (gen) generateMagazine(D, A.sel.idx);
        }
        tutAnchor("mag:fit");
        if (b.gen.on && b.gen.byHand) {
            muted("Reshaped by hand: it keeps the shape you gave it. Its rounds lie along the blue dots: drag them to line them up.");
            if (ImGui::Button("Fit it to the cartridge again", {-1, 0})) {
                b.gen.byHand = false; b.gen.extraH = b.gen.extraW = 0; b.roundPath.clear();
                generateMagazine(D, A.sel.idx); editedAny = true;
            }
            if (tipHover()) ImGui::SetTooltip("Back to the fitted shape, sized by the cartridge and capacity, its rounds laid out automatically.");
        }
        if (b.gen.on && !b.gen.byHand) {
            bool regen = false;
            {   // where it sits: under the gun, on top, or sticking out of either side
                int pos = magSideOf(b) > 0 ? 3 : magSideOf(b) < 0 ? 2 : std::fabs(std::remainder(b.gen.angle, 360.0)) > 90 ? 1 : 0;
                prop("Position", "Below or on top: it sits in the side view, and drops out of its well (set its angle below).\n"
                                 "Left or right side: it's shaped below the gun (curve, length, stack all work), and on the bench it\n"
                                 "swings out across the gun about its top round, like a Sten's or a Sterling's. The bolt strips the\n"
                                 "round lying at its mouth and pushes it back in as it rides over it. Released, it slides out sideways.\n"
                                 "In the designer a see-through copy shows where it goes.\n"
                                 "Cut an opening in the receiver wall for it (Holes), or it goes through the wall.");
                if (ImGui::Combo("##magpos", &pos, "Below\0On top\0Left side\0Right side\0")) {
                    bool wasSide = b.gen.side != 0;
                    // a side: fitted below the gun as usual, then swung out across it on the bench (BodyDef::sideways)
                    b.gen.side = 0;
                    b.sideways = pos == 3 ? 1 : pos == 2 ? -1 : 0;
                    {
                        b.gen.angle = pos == 1 ? 180 : 0;
                        if (wasSide) b.z = 0;
                        int wi = magwellIndex(b.id);   // a fresh straight well, the new way out
                        if (wi >= 0) D.joints[wi].path.resize(std::min<size_t>(D.joints[wi].path.size(), 2));
                        if (wi >= 0 && D.joints[wi].path.size() == 2) { auto& j = D.joints[wi]; j.path[1] = {j.path[0].x + std::sin(b.gen.angle * DEG2RAD), j.path[0].y + std::cos(b.gen.angle * DEG2RAD)}; }
                    }
                    regen = true;
                }
            }
            float curve = (float)b.gen.curve;
            prop("Curve");
            if (ImGui::SliderFloat("##curve", &curve, -15, 80, "%.0f\xc2\xb0")) { b.gen.curve = curve; regen = true; } typeable();
            if (pNumU("Wall", b.gen.wall, 0.1, Q::Length, CFG.units == Units::Metric ? 1 : 3)) { b.gen.wall = std::clamp(b.gen.wall, 0.6, 4.0); regen = true; }
            if (b.gen.side == 0) {   // its size: as fitted, or longer / wider than it needs to be
                double L = b.gen.H, Wd = b.gen.W;
                if (pNumU("Length", L, 0.5, Q::Length, 1, "From the lips to the floorplate. Fitted: just long enough for its capacity.\nLonger leaves room below the follower; shorter than its rounds need, and they won't all fit.")) {
                    b.gen.extraH += L - b.gen.H; regen = true;
                }
                if (pNumU("Width", Wd, 0.5, Q::Length, 1, "Front to back. Fitted: the round's length plus the walls.")) { b.gen.extraW += Wd - b.gen.W; regen = true; }
                if ((b.gen.extraH != 0 || b.gen.extraW != 0) && ImGui::Button("Back to the fitted size", {-1, 0})) { b.gen.extraH = b.gen.extraW = 0; regen = true; }
            }
            static int lastCap = -1;
            if (lastCap != b.magCap) { lastCap = b.magCap; regen = true; }
            if (regen) { generateMagazine(D, A.sel.idx); editedAny = true; }
            muted("%s, %d rounds: %s long.", D.breech.cart.name.c_str(), b.magCap, fmtQ(Q::Length, b.gen.H, 0).c_str());
        }
        {   // how the rounds sit and come out: any box magazine, fitted or drawn by hand
            double rd = 0, fd = 90;
            if (magFeedAngles(D, b, rd, fd)) {
                ImGui::Dummy({0, 4 * S()});
                ImGui::TextDisabled("Rounds inside");
                int st = magStackOf(b) - 1;
                prop("Stack", "Single: one column of rounds. Double: two staggered columns, about half as long for the same rounds.\n"
                              "Works on any magazine: fitted, reshaped or drawn by hand. A fitted one is refitted; your shape is kept.");
                if (ImGui::Combo("##stack", &st, "Single\0Double\0")) {
                    b.magStack = st + 1;
                    if (b.gen.on) { b.gen.stack = st + 1; if (!b.gen.byHand) generateMagazine(D, A.sel.idx); }
                    editedAny = true;
                }
                if (magStackOf(b) == 2) {
                    int fp = b.doubleFeed ? 1 : 0;
                    prop("Feeds from", "Single position: the two columns taper into one, and every round feeds from the centre.\n"
                                       "Straight in, so short pistol rounds like it; the taper's friction costs some spring (about a fifth).\n"
                                       "Double position: rounds feed alternately from the left and right lips.\n"
                                       "Easy on the spring, but each round comes in at an angle sideways: fine for long rifle rounds,\n"
                                       "marginal for 9 mm, and fat short rounds like .45 ACP may not make it into the chamber.");
                    if (ImGui::Combo("##feedpos", &fp, "Single position (centre)\0Double position (alternating)\0")) { b.doubleFeed = fp == 1; editedAny = true; }
                }
                auto angleRow = [&](const char* label, const char* id, bool& set, double& val, double autoVal, double lo, double hi, const char* tip) {
                    prop(label, tip);
                    bool on = set;
                    if (ImGui::Checkbox(id, &on)) { set = on; if (on) val = std::round(autoVal); editedAny = true; }
                    if (tipHover()) ImGui::SetTooltip("Ticked: set by hand. Unticked: worked out from the magazine's shape.");
                    ImGui::SameLine();
                    ImGui::SetNextItemWidth(-1);
                    float v = (float)(set ? val : autoVal);
                    ImGui::BeginDisabled(!set);
                    if (ImGui::DragFloat((std::string(id) + "v").c_str(), &v, 0.5f, (float)lo, (float)hi, set ? "%.1f\xc2\xb0" : "%.1f\xc2\xb0 (automatic)")) { val = std::clamp((double)v, lo, hi); editedAny = true; }
                    typeable();
                    ImGui::EndDisabled();
                };
                angleRow("Round angle", "##rndset", b.roundSet, b.roundAngle, rd, -60, 60,
                         "The angle the top round lies at, from the bore: 0 is parallel to it, + nose up.\n"
                         "It slides off the lips along this line when the bolt pushes it. Nose up meets the feed ramp\n"
                         "and chamber sooner; nose down can stub on the ramp or the barrel's face (failure to feed).");
                angleRow("Feed direction", "##fdset", b.feedSet, b.feedAngle, fd, -180, 180,
                         "The way the follower pushes the rounds out, from the bore: 90 is straight up toward it,\n"
                         "less leans forward, more leans back. A raked or curved magazine feeds at its own angle;\n"
                         "set this to match where the lips actually present the round. Kept at least 25\xc2\xb0 off the round's line.");
            }
        }
        // feed lips and spring: fitted to the cartridge to start with; these nudge them (physical feeding only)
        ImGui::Dummy({0, 4 * S()});
        ImGui::TextDisabled("Feed lips and spring");
        if (!D.breech.physicalFeed) muted("These only matter with Feeding set to Realistic (Operation tab).");
        pNumU("Lip height", b.lipHeight, 0.1, Q::Length, CFG.units == Units::Metric ? 1 : 3,
              "Raises (+) or lowers (-) the top round from where the lips normally hold it.\n"
              "Too low and the breech face rides over its rim instead of pushing it (failure to feed).", SIGNED);
        tutAnchor("mag:lips");
        b.lipHeight = std::clamp(b.lipHeight, -5.0, 5.0);
        {   // (0.10.19) how far the bolt pushes the round before the lips let it go: early and the round is free to climb
            // the feed ramp; late and a long round is still held low when its nose reaches the chamber
            double lr = b.lipRelease * 100;
            if (pNum("Lips let go at", lr, 1, "%.0f%%", "How far the bolt pushes the top round forward before the lips let go of it,\n"
                     "as a share of the round's length. Late (45%, the usual) suits pistol rounds. A long rifle round\n"
                     "held that long is still down at the magazine when its nose reaches the chamber, and jams:\n"
                     "let it go early (about 15%) so it can climb the feed ramp."))
                b.lipRelease = std::clamp(lr / 100, 0.1, 0.95);
            tutAnchor("mag:release");
        }
        {
            double sp = b.magSpring * 100;
            if (pNum("Spring strength", sp, 1, "%.0f%%", "The follower spring, against a standard one (100%).\n"
                     "A weak spring brings the next round up slowly: a fast action or a long magazine outruns it\n"
                     "and the breech closes on nothing (failure to feed). Pistols that cycle fast feel it first; a bolt action you work by hand barely does."))
                b.magSpring = std::clamp(sp / 100, 0.1, 3.0);
            tutAnchor("mag:spring");
        }
        if (b.lipHeight != 0 || b.magSpring != 1 || b.lipRelease != 0.45) {
            if (ImGui::Button("Reset lips and spring", {-1, 0})) { b.lipHeight = 0; b.lipRelease = 0.45; b.magSpring = 1; editedAny = true; }
        }
    }
}
static void motionSection(BodyDef& b);   // (below: how it moves, set up in a click)
// ---------------------------------------------------------------- how it moves (0.9.2, the owner's "making it work")
// One click to make a part slide, turn on a pin, or spring back, instead of drawing a track, a pin and a spring by hand.
// It joins the part to what holds it (the fixed part under its middle, else the nearest fixed part, else the ground), and
// the new joint is left selected, its dots ready to drag.
static int holderOf(const Design& D, int me) {
    auto piece = weldedWith(D, me);
    auto mine = [&](int k) { return std::find(piece.begin(), piece.end(), k) != piece.end(); };
    V2 c = centroidOf(D.bodies[me]);
    int best = -1; double bd = 1e18;
    for (int pass = 0; pass < 2 && best < 0; pass++)
        for (int k = 0; k < (int)D.bodies.size(); k++) {
            if (mine(k) || D.bodies[k].magazine) continue;
            if (pass == 0 && !D.bodies[k].fixed) continue;   // (a fixed part first: the frame)
            if (sim::inPoly(c.x, c.y, outlineOf(D.bodies[k]))) return k;
            V2 o = centroidOf(D.bodies[k]);
            double d = std::hypot(o.x - c.x, o.y - c.y);
            if (pass == 0 && d < bd) { bd = d; best = k; }
        }
    return best;
}
// (0.10.17, Alpha 10) "why is it unstable" from the running physics: the gun run untouched for a moment and what
// its parts did, in plain words (core liveProblems), with a button to each part or joint
int gLiveChecks = 0;   // (the tutorial watches for a run)
void liveCheckCard() {
    static std::vector<MechProblem> found;
    static size_t ranAt = (size_t)-1;   // the history length it was run at (the design changed since: run it again)
    static bool ran = false;
    bool stale = ran && ranAt != A.hist.size();
    static bool autoRun = std::getenv("GUNSMITH_LIVECHECK") != nullptr;   // (screenshots) run it at once
    if (autoRun) { autoRun = false; found = liveProblems(A.design); ranAt = A.hist.size(); ran = true; stale = false; }
    if (ImGui::Button(ran && !stale ? ICON_FA_ROTATE "  Run it again" : ICON_FA_PLAY "  Run it and see what's unstable", {-1, 0})) {
        found = liveProblems(A.design);
        ranAt = A.hist.size(); ran = true; stale = false; gLiveChecks++;
    }
    if (tipHover()) ImGui::SetTooltip("Runs the gun for a moment, untouched (nothing fired, nobody holding it), and tells you what its\n"
                                      "parts actually did: what shakes and against what, what falls or drifts away, which pins and\n"
                                      "tracks are pulled apart, and what's drawn inside something else.");
    if (!ran) return;
    if (stale) { ImGui::TextDisabled("The design has changed since: run it again."); return; }
    if (found.empty()) { ImGui::TextColored(colGood(), ICON_FA_CHECK "  Everything stays put: nothing unstable."); return; }
    int i = 0;
    for (auto& pr : found) {
        ImGui::PushID(9500 + i++);
        ImGui::PushStyleColor(ImGuiCol_Text, pr.serious ? ImVec4(1.f, 0.45f, 0.35f, 1) : ImVec4(1.f, 0.72f, 0.3f, 1));
        ImGui::TextWrapped("%s  %s", pr.serious ? ICON_FA_TRIANGLE_EXCLAMATION : ICON_FA_CIRCLE_INFO, pr.text.c_str());
        ImGui::PopStyleColor();
        bool go = false; Sel to{};
        if (pr.joint >= 0 && pr.joint < (int)A.design.joints.size()) { if (ImGui::SmallButton("Pick that joint")) { go = true; to = {2, pr.joint, -1}; } }
        else if (pr.part >= 0 && pr.part < (int)A.design.bodies.size()) { if (ImGui::SmallButton("Pick that part")) { go = true; to = {1, pr.part, -1}; } }
        if (go) { if (A.mode != Mode::Build) setMode(Mode::Build); A.sel = to; A.selVs.clear(); }
        ImGui::PopID();
    }
}
static void motionSection(BodyDef& b) {
    auto& D = A.design;
    if (b.magazine) return;   // (a magazine moves in its well: the Magazine tab)
    if (!tutAnchorAfter(section("How it moves", true), "motion:section")) return;
    int me = D.bodyIndex(b.id);
    auto piece = weldedWith(D, me);
    std::vector<std::string> ids;
    for (int k : piece) ids.push_back(D.bodies[k].id);
    auto ours = [&](const std::string& id) { return std::find(ids.begin(), ids.end(), id) != ids.end(); };
    auto nameOf = [&](const std::string& id) { if (id == "world") return std::string("the ground"); int k = D.bodyIndex(id); return k >= 0 ? D.bodies[k].name : id; };
    // what it does now
    bool any = false;
    for (int ji = 0; ji < (int)D.joints.size(); ji++) {
        auto& j = D.joints[ji];
        if (j.type == "weld") continue;
        bool a = ours(j.a), bb = ours(j.b);
        if (!a && !bb) continue;
        std::string other = nameOf(a ? j.b : j.a), line;
        if (j.type == "track") line = a ? "Slides in a slot in " + other : other + " slides in a slot in it";
        else if (j.type == "pin") line = a ? "Turns on a pin in " + other : other + " turns on a pin in it";
        else if (j.type == "spring") line = "A spring to " + other;
        else if (j.type == "magwell") line = a ? "Sits in a magazine well in " + other : "Holds " + other + " (magazine well)";
        else if (j.type == "cam") line = a ? "Turned by a cam in " + other : "Turns " + other + " with a cam";
        else if (j.type == "lug") line = a ? TextFormat("Locked to %s until turned %.0f\xc2\xb0", other.c_str(), j.unlock) : other + " locks into it";
        else line = "A " + j.type + " with " + other;
        any = true;
        ImGui::PushID(ji);
        ImGui::AlignTextToFramePadding();
        if (ImGui::SmallButton(ICON_FA_ARROW_POINTER)) { A.sel = {2, ji, -1}; ImGui::PopID(); return; }
        if (tipHover()) ImGui::SetTooltip("Select it (drag its dots in the view)");
        ImGui::SameLine();
        ImGui::TextWrapped("%s", line.c_str());
        if (j.type != "magwell") {
            ImGui::SameLine(ImGui::GetContentRegionAvail().x + ImGui::GetCursorPosX() - 24 * S());
            if (ImGui::SmallButton(ICON_FA_XMARK)) { A.nextLabel = "Removed a " + j.type; D.joints.erase(D.joints.begin() + ji); commit(); ImGui::PopID(); return; }
            if (tipHover()) ImGui::SetTooltip("Take it off");
        }
        ImGui::PopID();
    }
    if (b.fixed) { ImGui::TextDisabled(ICON_FA_LOCK "  Fixed: part of the frame, it doesn't move."); any = true; }
    // (0.9.38, the owner's: "tell me why it's unstable") problems with how this piece is joined, from the drawing
    {
        auto probs = mechanismProblems(D);
        int shown = 0;
        for (auto& pr : probs) {
            bool mineP = pr.part >= 0 && std::find(piece.begin(), piece.end(), pr.part) != piece.end();
            if (!mineP && pr.joint >= 0 && pr.joint < (int)D.joints.size()) for (auto& id : jointParts(D.joints[pr.joint])) if (ours(id)) mineP = true;
            if (!mineP) continue;
            ImGui::PushID(9000 + shown++);
            ImGui::PushStyleColor(ImGuiCol_Text, pr.serious ? ImVec4(1.f, 0.45f, 0.35f, 1) : ImVec4(1.f, 0.72f, 0.3f, 1));
            ImGui::TextWrapped(ICON_FA_TRIANGLE_EXCLAMATION "  %s", pr.text.c_str());
            ImGui::PopStyleColor();
            if (pr.joint >= 0 && ImGui::SmallButton("Pick that joint")) A.sel = {2, pr.joint, -1};
            else if (pr.joint < 0 && pr.part >= 0 && D.bodies[pr.part].id != b.id && ImGui::SmallButton("Pick that part")) A.sel = {1, pr.part, -1};
            ImGui::PopID();
        }
    }
    if (!any) ImGui::TextDisabled("Loose: nothing holds it yet (it will fall on the bench).");
    if (tutAnchorAfter(ImGui::TreeNodeEx("Is it stable? (runs the physics)", ImGuiTreeNodeFlags_SpanAvailWidth), "motion:stable")) { liveCheckCard(); ImGui::TreePop(); }
    // set it up in a click
    float w2 = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2;
    int h = holderOf(D, me);
    std::string hid = h >= 0 ? D.bodies[h].id : "world", hname = h >= 0 ? D.bodies[h].name : "the ground";
    V2 c = centroidOf(b);
    double x0 = 1e9, x1 = -1e9;
    for (auto& p : outlineOf(b)) { x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); }
    auto unfix = [&]() { for (int k : piece) D.bodies[k].fixed = false; };
    // (0.10.9, the owner's friend: "the how it moves options should be a bit bigger") big tiles, lit for what it does now
    bool hasTrack = false, hasPin = false, hasSpring = false;
    for (auto& j : D.joints) {
        bool mineJ = ours(j.a) || ours(j.b);
        if (!mineJ) continue;
        hasTrack |= j.type == "track"; hasPin |= j.type == "pin"; hasSpring |= j.type == "spring";
    }
    ImGui::Dummy({0, 2 * S()});
    if (tileButton(ICON_FA_LOCK, "Part of the frame", w2, b.fixed)) {
        bool f = !b.fixed;
        for (int k : piece) D.bodies[k].fixed = f;
        A.nextLabel = f ? "Fixed " + b.name + " to the frame" : "Let " + b.name + " move";
        commit();
    }
    if (tipHover()) ImGui::SetTooltip(b.fixed ? "It stops being part of the frame, so it can move (give it a way to move below)." : "It becomes part of the frame: it doesn't move (receivers, frames, grips).");
    ImGui::SameLine();
    if (tutAnchorAfter(tileButton(ICON_FA_ARROWS_LEFT_RIGHT, "Slides", w2, hasTrack), "motion:slides")) {
        double travel = std::clamp((x1 - x0) * 0.5, 5.0, 80.0);
        JointDef j; j.type = "track"; j.a = b.id; j.b = hid; j.p = {std::round(c.x * 2) / 2, std::round(c.y * 2) / 2};
        j.path = {j.p, {j.p.x - travel, j.p.y}};
        unfix();
        D.joints.push_back(j); A.sel = {2, (int)D.joints.size() - 1, -1};
        A.nextLabel = b.name + " slides in " + hname;
        commit();
        toast(b.name + " slides back up to " + fmtQ(Q::Length, travel) + " in " + hname + ". Drag the slot's end dot to change how far, or which way.");
        return;
    }
    if (tipHover()) ImGui::SetTooltip("It slides back and forth in a slot in %s (slides, bolts, carriers, triggers that slide).\nThe slot starts where it is and runs back; drag its dots to change it.", hname.c_str());
    if (tutAnchorAfter(tileButton(ICON_FA_ROTATE, "Turns on a pin", w2, hasPin), "motion:pin")) {
        JointDef j; j.type = "pin"; j.a = b.id; j.b = hid; j.p = {std::round(c.x * 2) / 2, std::round(c.y * 2) / 2};
        unfix();
        D.joints.push_back(j); A.sel = {2, (int)D.joints.size() - 1, -1};
        A.nextLabel = b.name + " turns on a pin";
        commit();
        toast(b.name + " turns on a pin in " + hname + ". Drag the pin's dot to where it should turn.");
        return;
    }
    if (tipHover()) ImGui::SetTooltip("It turns about a pin in %s (triggers, hammers, sears, levers). The pin starts at its middle: drag it.", hname.c_str());
    ImGui::SameLine();
    if (tileButton(ICON_FA_LINK, "Pin it to...", w2)) ImGui::OpenPopup("pinto");
    if (tipHover()) ImGui::SetTooltip("Pin it to another moving part, for linkages: a toggle's links, a lever on a bolt, a hammer strut.\nThe pin goes where the two overlap.");
    if (ImGui::BeginPopup("pinto")) {
        std::vector<std::pair<double, int>> cands;
        for (int k = 0; k < (int)D.bodies.size(); k++) {
            const BodyDef& o = D.bodies[k];
            if (o.magazine || std::find(piece.begin(), piece.end(), k) != piece.end()) continue;
            V2 oc = centroidOf(o);
            cands.push_back({std::hypot(oc.x - c.x, oc.y - c.y), k});
        }
        std::sort(cands.begin(), cands.end());
        if (cands.empty()) ImGui::TextDisabled("No other parts.");
        for (auto& [dist, k] : cands) {
            const BodyDef& o = D.bodies[k];
            std::string lab = o.name + (o.fixed ? "  (frame)" : "");
            if (ImGui::Selectable(lab.c_str())) {
                // where they overlap: corners of each inside the other, else this part's middle
                auto oa = outlineOf(b), ob = outlineOf(o);
                double sx = 0, sy = 0; int nIn = 0;
                for (auto& q : oa) if (sim::inPoly(q.x, q.y, ob)) { sx += q.x; sy += q.y; nIn++; }
                for (auto& q : ob) if (sim::inPoly(q.x, q.y, oa)) { sx += q.x; sy += q.y; nIn++; }
                V2 at = nIn ? V2{sx / nIn, sy / nIn} : c;
                JointDef j; j.type = "pin"; j.a = b.id; j.b = o.id; j.p = {std::round(at.x * 2) / 2, std::round(at.y * 2) / 2};
                unfix();
                D.joints.push_back(j); A.sel = {2, (int)D.joints.size() - 1, -1};
                A.nextLabel = b.name + " pinned to " + o.name;
                commit();
                toast(b.name + " turns on a pin in " + o.name + (nIn ? std::string(", where they overlap.") : std::string(". They don't overlap: drag the pin's dot onto both.")));
                ImGui::EndPopup();
                return;
            }
        }
        ImGui::EndPopup();
    }
    if (tutAnchorAfter(tileButton(ICON_FA_WAVE_SQUARE, "Springs back", w2, hasSpring), "motion:spring")) {
        JointDef j; j.type = "spring"; j.a = b.id; j.b = hid;
        j.pa = {x0, c.y}; j.pb = {x0 - 15, c.y};
        j.rest = 22; j.k = 1; j.kind = "coil"; j.coilDia = 6; j.wire = 0.8; j.turns = 5;
        D.joints.push_back(j); A.sel = {2, (int)D.joints.size() - 1, -1};
        A.nextLabel = "A spring on " + b.name;
        commit();
        toast("A spring pushes " + b.name + " forward, home. Drag its ends to place it; its strength is in its panel.");
        return;
    }
    if (tipHover()) ImGui::SetTooltip("A spring from %s pushes it forward, back home after it moves (recoil, striker, trigger springs).", hname.c_str());
    // (0.9.35, the owner's: "side to side motion of bolt pieces or actions is not possible") sliding across the gun:
    // a cross-bolt safety, a sideways latch, a bolt that steps aside
    {
        bool on = b.acrossMin != 0 || b.acrossMax != 0;
        ImGui::SameLine();
        if (tileButton(ICON_FA_UP_DOWN, "Slides sideways", w2, on)) {
            if (on) { b.acrossMin = b.acrossMax = b.acrossK = 0; }
            else { b.acrossMin = -std::max(2.0, b.thick); b.acrossMax = std::max(2.0, b.thick); unfix(); }
            A.nextLabel = on ? b.name + " stops sliding across" : b.name + " slides across the gun";
            commit();
            return;
        }
        if (tipHover()) ImGui::SetTooltip("It can move sideways, across the gun (a cross-bolt safety, a sideways catch). It stops against any\n"
                                          "part in its way, and where it has moved to it blocks, or clears, what's beside it.\n"
                                          "On the bench: drag it with Shift held, or turn the mouse wheel while dragging.");
        if (on) {
            double far = -b.acrossMin, nearv = b.acrossMax;
            if (pNumU("Toward you", nearv, 0.5, Q::Length, -1, "How far it can move toward the near side (the side you see when you look at the gun from the side).")) { b.acrossMax = std::max(0.0, nearv); }
            if (pNumU("Away from you", far, 0.5, Q::Length, -1, "How far it can move toward the far side.")) { b.acrossMin = -std::max(0.0, far); }
            if (pNumU("Spring back", b.acrossK, 0.05, Q::SpringRate, 2, "A spring pushing it back to where it's drawn (0: it stays where it's put).")) b.acrossK = std::max(0.0, b.acrossK);
            if (piece.size() > 1) ImGui::TextDisabled("Everything welded to it slides with it.");
            if (b.rollOn) warn("A part that turns on the bore can't also slide across.");
        }
    }
    // (0.10.17, Alpha 10) swinging out across the gun about a hinge: a swing-out crane, a side-folding stock, a cover
    {
        double x0b = 1e9, x1b = -1e9, y0b = 1e9, y1b = -1e9;
        for (auto& q : b.pts) { x0b = std::min(x0b, q.x); x1b = std::max(x1b, q.x); y0b = std::min(y0b, q.y); y1b = std::max(y1b, q.y); }
        auto hinge = [&](int edge, int side) {   // edge 0 bottom, 1 top, 2 front, 3 back; side 0 near, 1 middle, 2 far
            auto& g = b.swing;
            if (edge == 0) { g.at = {(x0b + x1b) / 2, y1b}; g.dir = 0; }
            else if (edge == 1) { g.at = {(x0b + x1b) / 2, y0b}; g.dir = 0; }
            else if (edge == 2) { g.at = {x1b, (y0b + y1b) / 2}; g.dir = 90; }
            else { g.at = {x0b, (y0b + y1b) / 2}; g.dir = 90; }
            g.z = b.z + (side == 0 ? b.thick / 2 : side == 2 ? -b.thick / 2 : 0);
        };
        if (tutAnchorAfter(tileButton(ICON_FA_DOOR_OPEN, "Swings out", w2, b.swing.on), "motion:swing")) {
            b.swing.on = !b.swing.on;
            if (b.swing.on) { hinge(0, 0); b.swing.min = 0; b.swing.max = 90; b.swing.k = 0; unfix(); if (b.rollOn) b.rollOn = false; }
            A.nextLabel = b.swing.on ? b.name + " swings out" : b.name + " stops swinging out";
            commit();
            return;
        }
        if (tipHover()) ImGui::SetTooltip("It turns out of the side view about a hinge (a swing-out crane, a side-folding stock, a flip-up cover).\n"
                                          "It stops against any part its turned shape would run into. Swung out, it's held where it is and\n"
                                          "parts pass it by (the physics works in the side view: a simplified treatment).\n"
                                          "On the bench: drag it with Shift held, or turn the mouse wheel while dragging.");
        if (b.swing.on) {
            auto& g = b.swing;
            int edge = std::fabs(g.dir) < 45 || std::fabs(std::fabs(g.dir) - 180) < 45 ? (g.at.y > (y0b + y1b) / 2 ? 0 : 1) : (g.at.x > (x0b + x1b) / 2 ? 2 : 3);
            int side = g.z > b.z + 0.25 ? 0 : g.z < b.z - 0.25 ? 2 : 1;
            const char* edges[] = {"Its bottom edge", "Its top edge", "Its front edge", "Its back edge"};
            const char* sides[] = {"Near side", "Middle", "Far side"};
            int e2 = edge, s2 = side;
            prop("Hinge along", "The edge the hinge runs along. Moving or turning the part takes the hinge with it.");
            ImGui::SetNextItemWidth(-1);
            if (ImGui::Combo("##swedge", &e2, edges, 4)) { hinge(e2, side); editedAny = true; }
            prop("Hinge on the", "Which face of the part the hinge sits on (near: the side you see).");
            ImGui::SetNextItemWidth(-1);
            if (ImGui::Combo("##swside", &s2, sides, 3)) { hinge(edge, s2); editedAny = true; }
            double tw = g.max, aw = -g.min;
            if (pNum("Toward you (degrees)", tw, 1, "%.0f", "How far it turns out toward the near side.")) { g.max = std::clamp(tw, 0.0, 180.0); editedAny = true; }
            if (pNum("Away from you (degrees)", aw, 1, "%.0f", "How far it turns out toward the far side.")) { g.min = -std::clamp(aw, 0.0, 180.0); editedAny = true; }
            if (pNum("Spring back (N mm per degree)", g.k, 0.1, "%.2f", "A spring turning it back to where it's drawn (0: it stays where it's put).")) { g.k = std::max(0.0, g.k); editedAny = true; }
            if (piece.size() > 1) ImGui::TextDisabled("Everything welded to it swings with it.");
            if (b.acrossMin != 0 || b.acrossMax != 0) warn("A part that swings out can't also slide across: the swing wins.");
        }
    }
    // (0.9.8, the owner's: rotating barrels, "parts on cam tracks that allow rotation") turning about the bore, by a
    // cam as it slides, and locked to another part until it has turned
    if (tileButton(ICON_FA_ARROWS_ROTATE, "Turns on the bore", w2, b.rollOn)) {
        b.rollOn = !b.rollOn;
        if (b.rollOn && std::fabs(b.rollMax - b.rollMin) < 1) { b.rollMin = 0; b.rollMax = 20; }
        A.nextLabel = b.rollOn ? b.name + " turns on the bore" : b.name + " stops turning";
        commit();
        return;
    }
    if (tipHover()) ImGui::SetTooltip("It can turn about the bore line (a rotating barrel, a bolt or bolt head). Then a cam can turn it as it\n"
                                      "slides, and it can be locked to another part until it has turned.");
    if (b.rollOn) {
        ImGui::SameLine();
        if (tileButton(ICON_FA_BEZIER_CURVE, "Turned by a cam", w2)) {
            JointDef j; j.type = "cam"; j.a = b.id; j.b = hid; j.p = c;
            double th = b.rollMax - b.rollMin;
            j.table = {{0, b.rollMin}, {-1.5, b.rollMin}, {-5, b.rollMin + th}};
            D.joints.push_back(j); A.sel = {2, (int)D.joints.size() - 1, -1};
            A.nextLabel = b.name + " turned by a cam";
            commit();
            toast(b.name + " is turned by a cam in " + hname + ": after 1.5 mm back it starts turning, fully turned at 5 mm. Change it in the cam's panel.");
            return;
        }
        if (tipHover()) ImGui::SetTooltip("A cam in %s (a lug on it in a twisted slot) turns it as it slides back: a Steyr-Hahn's or a\nBeretta Px4's barrel, a straight pull's bolt head.", hname.c_str());
        // locked to: the part it locks into until it has turned (a rotating barrel into its slide)
        std::vector<int> cands;
        for (int k = 0; k < (int)D.bodies.size(); k++) {
            const BodyDef& o = D.bodies[k];
            if (o.fixed || o.magazine || std::find(piece.begin(), piece.end(), k) != piece.end() || o.layer == "none") continue;
            cands.push_back(k);
        }
        static int lockPick = -1;
        if (!cands.empty()) {
            if (std::find(cands.begin(), cands.end(), lockPick) == cands.end()) {
                lockPick = cands.front();
                for (int k : cands) if (D.breech.on && D.bodies[k].id == D.breech.breech) lockPick = k;
            }
            ImGui::SetNextItemWidth(w2);
            if (ImGui::BeginCombo("##lockto", D.bodies[lockPick].name.c_str())) {
                for (int k : cands) if (ImGui::Selectable(D.bodies[k].name.c_str(), k == lockPick)) lockPick = k;
                ImGui::EndCombo();
            }
            ImGui::SameLine();
            if (ImGui::Button(ICON_FA_LOCK "  Locks to it", {w2, 0})) {
                JointDef j; j.type = "lug"; j.a = b.id; j.b = D.bodies[lockPick].id;
                j.unlock = std::max(3.0, std::fabs(b.rollMax - b.rollMin) * 0.75); j.blockOpen = true;
                D.joints.push_back(j); A.sel = {2, (int)D.joints.size() - 1, -1};
                A.nextLabel = b.name + " locks to " + D.bodies[lockPick].name;
                commit();
                toast(b.name + " is locked to " + D.bodies[lockPick].name + " (they move as one) until it has turned " + TextFormat("%.0f degrees.", j.unlock));
                return;
            }
            if (tipHover()) ImGui::SetTooltip("Its lugs lock into the chosen part (a rotating barrel into its slide): the two move as one until\nit has turned far enough, and it only turns back once it's home.");
        }
    }
}

// An ammo counter's settings (0.9.28): where, what, how big, which way, colours, a label, a backing screen
static bool colorRow(const char* label, const char* id, unsigned& c) {
    prop(label);
    float col[3] = {((c >> 24) & 255) / 255.f, ((c >> 16) & 255) / 255.f, ((c >> 8) & 255) / 255.f};
    if (ImGui::ColorEdit3(id, col, ImGuiColorEditFlags_NoInputs)) { c = ((unsigned)(col[0] * 255) << 24) | ((unsigned)(col[1] * 255) << 16) | ((unsigned)(col[2] * 255) << 8) | 255u; return true; }
    return false;
}
static void counterSettings(BodyDef& b) {
    auto& L = b.cnt;
    ImGui::Indent(8 * S());
    {
        static const char* keys[] = {"rounds", "both", "percent", "bar", "battery", "heat"};
        static const char* names[] = {"Rounds left", "Left / full (12/30)", "Percent left", "A bar", "A battery gauge", "Heat"};
        int k = 0; for (int i = 0; i < 6; i++) if (L.show == keys[i]) k = i;
        prop("Shows", "What the display shows. Heat: an energy weapon's heat in %, a gun's barrel in degrees C.");
        ImGui::SetNextItemWidth(-1);
        if (ImGui::Combo("##ctrshow", &k, names, 6)) { L.show = keys[k]; editedAny = true; }
    }
    {
        static const char* keys[] = {"sides", "near", "far", "top", "bottom", "back", "front"};
        static const char* names[] = {"Both sides", "This side (toward you)", "The other side", "The top", "The bottom", "The back end", "The front end"};
        int k = 0; for (int i = 0; i < 7; i++) if (L.face == keys[i]) k = i;
        prop("On", "Which face of the part it's shown on.");
        ImGui::SetNextItemWidth(-1);
        if (ImGui::Combo("##ctrface", &k, names, 7)) { L.face = keys[k]; editedAny = true; }
    }
    {
        prop("Turned", "Turns it on the face in quarter turns (to read it the right way up, or along a tall display).");
        const int turns[] = {0, 90, 180, 270};
        for (int i = 0; i < 4; i++) {
            if (i) ImGui::SameLine(0, 2 * S());
            if (accentButton(TextFormat("%d\xc2\xb0##ctt%d", turns[i], i), L.turn == turns[i])) { L.turn = turns[i]; editedAny = true; }
        }
    }
    bool fit = L.size <= 0;
    if (pCheck("Fit to the face", fit, "As big as fits. Off: you set the size.")) { L.size = fit ? 0 : 6; editedAny = true; }
    if (!fit && pNumU("Size", L.size, 0.25, Q::Length, -1, "The digits' height (a gauge's height).")) { L.size = std::clamp(L.size, 0.5, 500.0); editedAny = true; }
    if (pNum("Line thickness", L.weight, 0.05, "x%.2f", "How bold the digits and gauge lines are.")) { L.weight = std::clamp(L.weight, 0.2, 5.0); editedAny = true; }
    if (pNumU("Nudge across", L.dx, 0.25, Q::Length, -1, "Moves it along the face.", SIGNED)) editedAny = true;
    if (pNumU("Nudge up", L.dy, 0.25, Q::Length, -1, "Moves it up or down the face.", SIGNED)) editedAny = true;
    if (L.show != "bar" && L.show != "battery") {
        double dg = L.digits;
        if (pNum("Digits at least", dg, 1, "%.0f", "Leading zeros: 3 shows 007.")) { L.digits = std::clamp((int)std::lround(dg), 0, 6); editedAny = true; }
    }
    if (L.show == "battery") {
        double cells = L.barCells;
        if (pNum("Cells", cells, 1, "%.0f", "How many segments the battery gauge has.")) { L.barCells = std::clamp((int)std::lround(cells), 2, 40); editedAny = true; }
    }
    {
        prop("Label above", "A line of text over it, like AMMO or CELL. Empty for none.");
        char buf[32]; std::snprintf(buf, sizeof buf, "%s", L.label.c_str());
        ImGui::SetNextItemWidth(-1);
        if (ImGui::InputText("##ctrlabel", buf, sizeof buf)) { L.label = buf; for (auto& ch : L.label) ch = (char)std::toupper((unsigned char)ch); editedAny = true; }
    }
    if (colorRow("Colour", "##ctrcol", b.counterColor)) editedAny = true;
    {
        double lo = L.lowAt;
        if (pNum(L.show == "heat" ? "Warns in the top" : "Low at", lo, 1, "%.0f%%", L.show == "heat" ? "It turns its warning colour this close to the top (0: never)." : "It turns its low colour at or under this much left (0: never).")) { L.lowAt = std::clamp((int)std::lround(lo), 0, 100); editedAny = true; }
    }
    if (L.lowAt > 0) {
        if (colorRow("Low colour", "##ctrlow", L.lowColor)) editedAny = true;
        if (pCheck("Flashes when low", L.flash)) editedAny = true;
    }
    if (pCheck("Backing screen", L.panel, "A screen behind the digits, in its own colour.")) editedAny = true;
    if (L.panel && colorRow("Screen colour", "##ctrpanel", L.panelColor)) editedAny = true;
    if (ImGui::SmallButton("Back to the usual look##ctr")) { L = BodyDef::CounterLook{}; b.counterColor = 0x40E0FFFF; editedAny = true; }
    ImGui::Unindent(8 * S());
}

// (0.10.1, the owner's: "the side panel is clunky") where the part is, how big, and how it's turned, in three short rows
// that are always there: each a field per axis, dragged sideways or clicked to type (in mm or inches)
// (0.10.1, the owner's: shaping was clunky) the everyday shaping: round the corners with one live slider (the picked
// corners only, when some are picked), soften the edges in depth, or bevel the corners. The full Shape section has the rest.
static void quickShapeRows(BodyDef& b) {
    if (b.round || b.magazine || meshShaped(b) || b.pts.size() < 3) return;
    fixShape(b);
    const int n = (int)b.pts.size();
    std::vector<int> which;
    for (int v : A.selVs) if (v >= 0 && v < n) which.push_back(v);
    const bool some = !which.empty();
    if (!some) for (int i = 0; i < n; i++) which.push_back(i);
    double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
    for (auto& p : b.pts) { x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); y0 = std::min(y0, p.y); y1 = std::max(y1, p.y); }
    const double maxR = std::max(0.5, std::min(25.0, std::min(x1 - x0, y1 - y0) / 2));
    static double bevel = 1.5;
    if (!depthShaped(b)) {
        double cur = 0;
        for (int v : which) cur = std::max(cur, b.rad[v]);
        float r = (float)toDisp(Q::Length, std::min(cur, maxR));
        prop(some ? "Round picked" : "Round corners", some ? "Rounds the picked corners (in the side view). Pick none to round them all." :
                                                             "Rounds every corner (in the side view). Pick corners first (click them, Shift for more) to round only those.");
        char fmt[24]; std::snprintf(fmt, sizeof fmt, "%%.%df %s", std::max(1, decimalsOf(Q::Length)), unitOf(Q::Length));
        if (ImGui::SliderFloat("##qround", &r, 0, (float)toDisp(Q::Length, maxR), r <= 0 ? "Sharp" : fmt)) {
            double v = std::max(0.0, fromDisp(Q::Length, r));
            for (int k : which) b.rad[k] = v;
            if (v <= 0) for (int k : which) if (k < (int)b.bulge.size()) b.bulge[k] = 0;
            bevel = std::max(0.3, v);
            A.nextLabel = "Rounded corners of " + b.name;
            editedAny = true;
        }
        tutAnchor("shape:round");
    }
    prop("Soften edges", "Rounds the edges where the sides meet the front and back faces, like a grip, a stock\n"
                         "or a dehorned slide. 100% makes the part round across its thickness. Looks only.");
    float sm = (float)(b.smooth * 100);
    if (ImGui::SliderFloat("##qsmooth", &sm, 0, 100, sm < 0.5f ? "Sharp" : "%.0f%%", ImGuiSliderFlags_AlwaysClamp)) { b.smooth = sm / 100.0; A.nextLabel = "Softened " + b.name; editedAny = true; }
    tutAnchor("shape:smooth");
    if (!depthShaped(b)) {
        if (ImGui::Button(TextFormat(some ? "Bevel the picked corners (%s)" : "Bevel the corners (%s)", fmtQ(Q::Length, bevel).c_str()), {-1, 0})) {
            int k = chamferCorners(b, bevel, some ? which : std::vector<int>{});
            A.selVs.clear(); A.sel.v = -1;
            if (k) { A.nextLabel = "Bevelled " + b.name; editedAny = true; }
            else toast(n >= MAX_CORNERS ? TextFormat("No room: a part has at most %d corners.", MAX_CORNERS) : "Nothing to cut.");
        }
        if (tipHover()) ImGui::SetTooltip("Cuts the corners off flat instead of rounding them: a bevel as seen from the side.");
    }
    if (some && which.size() >= 2 && !depthShaped(b)) {   // (0.10.6, "shaping should be easier") tidy the picked corners
        float sp = ImGui::GetStyle().ItemSpacing.x, w = (ImGui::GetContentRegionAvail().x - 2 * sp) / 3;
        double mx = 0, my = 0;
        for (int v : which) { mx += b.pts[v].x; my += b.pts[v].y; }
        mx /= which.size(); my /= which.size();
        if (ImGui::Button("Level", {w, 0})) { for (int v : which) b.pts[v].y = my; A.nextLabel = "Lined up corners of " + b.name; editedAny = true; }
        if (tipHover()) ImGui::SetTooltip("Puts the picked corners at the same height (their average): a level edge.");
        ImGui::SameLine(0, sp);
        if (ImGui::Button("Upright", {w, 0})) { for (int v : which) b.pts[v].x = mx; A.nextLabel = "Lined up corners of " + b.name; editedAny = true; }
        if (tipHover()) ImGui::SetTooltip("Puts the picked corners one above the other (their average): an upright edge.");
        ImGui::SameLine(0, sp);
        ImGui::BeginDisabled(which.size() < 3);
        if (ImGui::Button("Even", {w, 0})) {
            // spaced evenly on the straight line from the first picked corner to the last (in outline order)
            std::vector<int> o = which;
            std::sort(o.begin(), o.end());
            int gapAt = 0, big = -1;   // (the run may wrap round the outline's start: begin after the biggest gap)
            for (size_t k = 0; k < o.size(); k++) { int g = (o[(k + 1) % o.size()] - o[k] + n) % n; if (g > big) { big = g; gapAt = (int)((k + 1) % o.size()); } }
            std::rotate(o.begin(), o.begin() + gapAt, o.end());
            V2 a = b.pts[o.front()], e = b.pts[o.back()];
            for (size_t k = 1; k + 1 < o.size(); k++) { double t = (double)k / (o.size() - 1); b.pts[o[k]] = {a.x + (e.x - a.x) * t, a.y + (e.y - a.y) * t}; }
            A.nextLabel = "Spaced corners of " + b.name; editedAny = true;
        }
        if (tipHover()) ImGui::SetTooltip("Puts the picked corners evenly on the straight line from the first to the last (three or more).");
        ImGui::EndDisabled();
    }
}

static void sizePlaceRows(BodyDef& b) {
    auto& D = A.design;
    const int bi = D.bodyIndex(b.id);
    if (bi < 0) return;
    float sp = ImGui::GetStyle().ItemSpacing.x, lab = ImGui::CalcTextSize("Thick").x + 4 * S();
    float cell = (ImGui::GetContentRegionAvail().x - 2 * sp) / 3;
    auto field = [&](int col, const char* name, const char* id, double& v, Q q, double lo, const char* tip) {
        if (col) ImGui::SameLine(0, sp);
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("%s", name);
        ImGui::SameLine(0, 3 * S());
        ImGui::SetNextItemWidth(std::max(30.f, cell - ImGui::CalcTextSize(name).x - 3 * S()));
        bool ch = numFieldU(id, v, q == Q::Length ? 0.5 : 1, q, -1, lo);
        if (tip && tipHover()) ImGui::SetTooltip("%s", tip);
        return ch;
    };
    (void)lab;
    double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
    for (auto& p : outlineOf(b)) { x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); y0 = std::min(y0, p.y); y1 = std::max(y1, p.y); }
    if (x0 > x1) return;
    // where: its middle (X along the gun, Y up), and Z across (+ the gun's right side)
    V2 c = centroidOf(b);
    double px = c.x, py = -c.y, pz = b.z;
    bool mx = field(0, "X", "##szx", px, Q::Length, SIGNED, "Where its middle is along the gun (+ toward the muzzle). Moves its welded piece with it.");
    bool my = field(1, "Y", "##szy", py, Q::Length, SIGNED, "Where its middle is, up and down (+ up).");
    bool mz = field(2, "Z", "##szz", pz, Q::Length, SIGNED, "Its offset across the gun: 0 on the bore, + the gun's right side (toward you in the side view).\nOr drag the blue arrow on the part in the view. Parts only touch where they overlap across the gun too.");
    tutAnchor("part:depth");
    if (mx || my) {
        px = std::clamp(px, -5000.0, 5000.0); py = std::clamp(py, -5000.0, 5000.0);
        double dx = px - c.x, dy = -py - c.y;
        for (int k : weldedWith(D, bi)) moveBody(k, dx, dy);
        A.nextLabel = "Moved " + b.name;
    }
    if (mz) { b.z = pz; A.nextLabel = "Moved " + b.name + " across"; }
    // size: how long and high it is (scaled from its back and its top), and how thick
    double L = x1 - x0, Hh = y1 - y0, T = b.thick;
    bool sl = field(0, "L", "##szl", L, Q::Length, 0.1, "How long it is, front to back (it grows from its back end). Its cuts and what's attached grow with it.");
    bool sh = field(1, "H", "##szh", Hh, Q::Length, 0.1, "How tall it is (it grows downward from its top).");
    bool st = field(2, "T", "##szt", T, Q::Length, 0.5, b.round ? "How thick it is across (a round part is as thick as it is wide)." : "How thick it is, across the gun (about its middle).");
    tutAnchor("part:thickness");
    if (sl && L > 0.1 && x1 - x0 > 1e-6) { scaleParts(D, {bi}, {x0, (y0 + y1) / 2}, L / (x1 - x0), 1, 1); A.nextLabel = "Resized " + b.name; return; }
    if (sh && Hh > 0.1 && y1 - y0 > 1e-6) { scaleParts(D, {bi}, {(x0 + x1) / 2, y0}, 1, Hh / (y1 - y0), 1); A.nextLabel = "Resized " + b.name; return; }
    if (st && T > 0.2 && std::fabs(T - b.thick) > 1e-6) {
        if (b.round) {   // across: the outline scaled about its middle line (its bore and cuts with it)
            int ax = b.roundAxis == 3 ? (std::fabs(std::remainder(b.roundAxisDeg, 180.0)) > 45 ? 1 : 0) : b.roundAxis;
            double k = T / b.thick;
            if (ax <= 1) {
                scaleParts(D, {bi}, {(x0 + x1) / 2, (y0 + y1) / 2}, ax == 1 ? k : 1, ax == 0 ? k : 1, 1);
                BodyDef& nb = D.bodies[bi];
                double ot = nb.thick;
                carve::syncRound(nb);
                if (ot != nb.thick) carve::rethick(nb, ot);
            }
        } else { double old = b.thick; b.thick = T; carve::rethick(b, old); }
        A.nextLabel = "Thickness of " + b.name;
        editedAny = true;
        return;
    }
    // turned: absolute angles. Z in the side view (with its welded piece), X and Y leaning it out of the side view
    auto ang = [&](int col, const char* name, const char* id, double v, const char* tip, double& out) {
        if (col) ImGui::SameLine(0, sp);
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("%s", name);
        ImGui::SameLine(0, 3 * S());
        ImGui::SetNextItemWidth(std::max(30.f, cell - ImGui::CalcTextSize(name).x - 3 * S()));
        double w = v;
        bool ch = ImGui::DragScalar(id, ImGuiDataType_Double, &w, 0.5f, nullptr, nullptr, "%.1f\xc2\xb0");
        if (tip && tipHover()) ImGui::SetTooltip("%s", tip);
        if (ImGui::IsItemDeactivatedAfterEdit()) editedAny = true;
        out = std::remainder(w, 360.0);
        return ch;
    };
    double rx, ry, rz;
    bool tz = ang(0, "Rz", "##szrz", b.rotZ, "Turned in the side view, about its middle (its welded piece and what's attached turn with it). Any angle.", rz);
    bool tx = ang(1, "Rx", "##szrx", b.tiltX, "Leaned about the gun's length: + tips its top toward you. Any angle.", rx);
    bool ty = ang(2, "Ry", "##szry", b.tiltY, "Swung about the upright: + brings its front toward you. Any angle.", ry);
    if (tz) {
        double turn = std::remainder(rz - b.rotZ, 360.0);
        if (std::fabs(turn) > 1e-9) for (int k : weldedWith(D, bi)) rotateBody(k, c, -turn);
    }
    if (tx) b.tiltX = rx;
    if (ty) b.tiltY = ry;
    if (b.rotZ != 0 || carve::tilted(b)) {
        if (ImGui::SmallButton("Turn it back to 0, 0, 0")) {
            b.tiltX = b.tiltY = 0;
            double turn = std::remainder(-b.rotZ, 360.0);
            if (std::fabs(turn) > 1e-9) for (int k : weldedWith(D, bi)) rotateBody(k, c, -turn);
            A.nextLabel = "Turned " + b.name + " back";
            editedAny = true;
        }
        if (carve::tilted(b)) muted("Leaned parts collide by their turned shape. Their cuts show but don't collide yet.");
    }
}
// ---------------------------------------------------------------- mirror planes (0.10.9)
// (the owner's friend: "a set of axes you can assign by coordinate and then mirror over"; "copy to the other side
// should allow mirroring over any of the three axes") planes are saved with the gun (Parts tab); a part is mirrored
// over one of them, the gun's middle, or one of its own ends, as a live mirror (or just flipped where it is)
static const char* AXIS_NAME[3] = {"X", "Y", "Z"};
static double planeShown(int axis, double at) { return axis == 1 ? -at : at; }   // (Y: + is up in the panel)
static std::string planeLabel(int axis, double at) { return std::string(AXIS_NAME[axis]) + " " + fmtQ(Q::Length, planeShown(axis, at)); }
static std::string mirrorPlaneText(const BodyDef& b) {
    if (b.mirrorKind != "line") return b.mirrorZ == 0 ? " (the other side)" : " over " + planeLabel(2, b.mirrorZ);
    if (std::fabs(b.mirrorA.x - b.mirrorB.x) < 1e-6) return " over " + planeLabel(0, b.mirrorA.x);
    if (std::fabs(b.mirrorA.y - b.mirrorB.y) < 1e-6) return " over " + planeLabel(1, b.mirrorA.y);
    return " (over a line)";
}
static void hotPlane(int axis, double at) { gPlaneHotAxis = axis; gPlaneHotAt = at; }
// the planes saved with the gun: each with its coordinate, shown or hidden, removed; new ones on any axis
static void planesEditor() {
    auto& D = A.design;
    if (D.mirrorPlanes.empty()) muted("No planes yet. Add one, then set where it is: parts are mirrored over it from their Part tab.");
    for (int k = 0; k < (int)D.mirrorPlanes.size(); k++) {
        auto& p = D.mirrorPlanes[k];
        ImGui::PushID(k + 8100);
        ImVec4 col = p.axis == 0 ? ImVec4(0.92f, 0.36f, 0.3f, 1) : p.axis == 1 ? ImVec4(0.4f, 0.8f, 0.4f, 1) : ImVec4(0.35f, 0.6f, 1, 1);
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(col, "%s", AXIS_NAME[p.axis]);
        ImGui::SameLine();
        if (ImGui::SmallButton(p.shown ? ICON_FA_EYE : ICON_FA_EYE_SLASH)) { p.shown = !p.shown; editedAny = true; }
        if (tipHover()) ImGui::SetTooltip(p.shown ? "Shown in the view: click to hide it" : "Hidden: click to show it in the view");
        ImGui::SameLine();
        double v = planeShown(p.axis, p.at), was = p.at;
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 30 * S());
        if (numFieldU("##pat", v, 0.5, Q::Length, -1, SIGNED)) {
            p.at = p.axis == 1 ? -v : v;
            int n = movePlaneMirrors(D, p.axis, was, p.at);
            if (n) A.nextLabel = "Moved a mirror plane (its mirrored parts with it)";
            editedAny = true;
        }
        if (ImGui::IsItemHovered() || ImGui::IsItemActive()) hotPlane(p.axis, p.at);
        ImGui::SameLine();
        if (ImGui::SmallButton(ICON_FA_XMARK)) { D.mirrorPlanes.erase(D.mirrorPlanes.begin() + k); editedAny = true; ImGui::PopID(); break; }
        if (tipHover()) ImGui::SetTooltip("Remove the plane (parts mirrored over it stay mirrored where they are)");
        ImGui::PopID();
    }
    float w3 = (ImGui::GetContentRegionAvail().x - 2 * ImGui::GetStyle().ItemSpacing.x) / 3;
    static const char* add[3] = {"+ X plane", "+ Y plane", "+ Z plane"};
    static const char* tips[3] = {"A plane across the gun's length at an X: mirror parts front to back (a stock's two ends, a symmetric lever).",
                                  "A level plane at a Y: mirror parts top to bottom (rails above and below, a symmetric receiver).",
                                  "A plane along the gun at a Z: mirror parts side to side (grip panels, side plates), off the middle if you like."};
    for (int a = 0; a < 3; a++) {
        if (a) ImGui::SameLine();
        if (ImGui::Button(add[a], {w3, 0})) {
            MirrorPlane p; p.axis = a; p.at = 0;
            if (A.sel.kind == 1 && A.sel.idx >= 0 && A.sel.idx < (int)D.bodies.size()) {   // (through the selected part's middle)
                V2 c = centroidOf(D.bodies[A.sel.idx]);
                p.at = a == 0 ? std::round(c.x) : a == 1 ? std::round(c.y) : std::round(D.bodies[A.sel.idx].z);
            }
            D.mirrorPlanes.push_back(p); editedAny = true;
        }
        if (tipHover()) ImGui::SetTooltip("%s\nIt starts through the selected part's middle (or 0); type where it goes.", tips[a]);
    }
}
// The Part tab's Mirror block: pick an axis and a plane, then a live mirrored copy, or flip the part where it is.
// Returns true when parts were added (the caller's references are stale).
static bool mirrorSection(BodyDef& b) {
    auto& D = A.design;
    static int axis = 2;
    static int pick[3] = {0, 0, 0};
    ImGui::Dummy({0, 4 * S()});
    ImGui::SeparatorText("Mirror");
    ImGui::BeginGroup();
    float w3 = (ImGui::GetContentRegionAvail().x - 2 * ImGui::GetStyle().ItemSpacing.x) / 3;
    static const char* names[3] = {"Front-back X", "Up-down Y", "Sides Z"};
    static const char* tips[3] = {"Mirror front to back, over a plane across the gun at an X", "Mirror top to bottom, over a level plane at a Y", "Mirror side to side, over a plane along the gun at a Z (the gun's middle, or one you set)"};
    for (int k : {2, 0, 1}) {
        if (k != 2) ImGui::SameLine();
        if (accentButton(names[k], axis == k, {w3, 0})) axis = k;
        if (tipHover()) ImGui::SetTooltip("%s", tips[k]);
    }
    // the planes to choose from: the saved ones on this axis, then the gun's middle (Z) or the part's own ends
    double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
    for (auto& q : outlineOf(b)) { x0 = std::min(x0, q.x); x1 = std::max(x1, q.x); y0 = std::min(y0, q.y); y1 = std::max(y1, q.y); }
    struct Opt { std::string label; double at; bool saved; };
    std::vector<Opt> opts;
    for (auto& p : D.mirrorPlanes) if (p.axis == axis) opts.push_back({"Plane " + planeLabel(axis, p.at), p.at, true});
    if (axis == 2) {
        bool has0 = false;
        for (auto& o : opts) has0 |= std::fabs(o.at) < 1e-9;
        if (!has0) opts.insert(opts.begin(), {"The gun's middle (Z 0)", 0, false});
        opts.push_back({"Its near face (" + planeLabel(2, b.z + b.thick / 2) + ")", b.z + b.thick / 2, false});
        opts.push_back({"Its far face (" + planeLabel(2, b.z - b.thick / 2) + ")", b.z - b.thick / 2, false});
    } else if (axis == 0) {
        opts.push_back({"Its front end (" + planeLabel(0, x1) + ")", x1, false});
        opts.push_back({"Its back end (" + planeLabel(0, x0) + ")", x0, false});
    } else {
        opts.push_back({"Its top (" + planeLabel(1, y0) + ")", y0, false});
        opts.push_back({"Its bottom (" + planeLabel(1, y1) + ")", y1, false});
    }
    int& pk = pick[axis];
    pk = std::clamp(pk, 0, (int)opts.size() - 1);
    prop("Over", "The plane it's mirrored over. Save planes of your own in the Parts tab (Mirror planes), or add one here.");
    if (ImGui::BeginCombo("##mirover", opts[pk].label.c_str())) {
        for (int i = 0; i < (int)opts.size(); i++) {
            if (ImGui::Selectable((opts[i].label + "##mo" + std::to_string(i)).c_str(), i == pk)) pk = i;
            if (ImGui::IsItemHovered()) hotPlane(axis, opts[i].at);
        }
        ImGui::EndCombo();
    }
    double at = opts[pk].at;
    float w2 = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2;
    bool copy = ImGui::Button(ICON_FA_CLONE "  Mirrored copy", {w2, 0});
    tutAnchor("part:otherside");
    if (tipHover()) ImGui::SetTooltip("Makes its mirror image over this plane, kept as a live mirror: change either one and the other follows\n(shape, cuts, depth, thickness, tilt and look). How each moves and what it's joined to stay its own.");
    ImGui::SameLine();
    bool flip = ImGui::Button(ICON_FA_LEFT_RIGHT "  Flip it here", {w2, 0});
    if (tipHover()) ImGui::SetTooltip("Turns this part into its own mirror image over this plane (no copy). Pins and slots on it stay where they are.");
    if (!opts[pk].saved && ImGui::SmallButton("Save this plane")) {
        MirrorPlane p; p.axis = axis; p.at = at; D.mirrorPlanes.push_back(p); editedAny = true;
        toast("Saved the plane " + planeLabel(axis, at) + " (Parts tab, Mirror planes).");
    }
    ImGui::EndGroup();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByPopup | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) && gPlaneHotAxis < 0) hotPlane(axis, at);
    if (flip) {
        BodyDef r = reflectedOver(b, axis, at);
        r.id = b.id; r.name = b.name;
        b = r;
        A.nextLabel = "Flipped " + b.name + " over " + planeLabel(axis, at);
        commit();
        return true;
    }
    if (copy) {
        // on the plane already (a part sitting astride it): the copy would land on itself
        bool astride = axis == 2 ? std::fabs(b.z - at) < 1e-3 : axis == 0 ? (x0 < at - 1e-3 && x1 > at + 1e-3 && std::fabs((x0 + x1) / 2 - at) < 1e-3)
                                                                          : (y0 < at - 1e-3 && y1 > at + 1e-3 && std::fabs((y0 + y1) / 2 - at) < 1e-3);
        if (astride) { toast("It's centred on that plane: its mirror image is itself. Pick another plane, or move it off."); return false; }
        std::string tag = "m-" + uid();
        b.mirror = tag;
        setMirrorPlane(b, axis, at);
        BodyDef cpy = mirrorImage(b);
        cpy.id = uid(); cpy.name += axis == 2 && at == 0 ? " (other side)" : " (mirrored)"; cpy.magazine = false; cpy.weld.clear(); cpy.ghost = false;
        cpy.mirror = tag; setMirrorPlane(cpy, axis, at);
        D.bodies.push_back(cpy);
        A.sel = {1, (int)D.bodies.size() - 1, -1};
        A.nextLabel = "Mirrored a copy over " + planeLabel(axis, at);
        commit();
        toast("Made its mirror image over " + planeLabel(axis, at) + ". It's a live mirror: change either one and the other follows.");
        return true;
    }
    return false;
}

// (0.10.17, Alpha 10) several whole parts picked: what can be done to them all at once
static void pickedCard() {
    auto& D = A.design;
    std::vector<int> ps = pickedParts();
    if (ps.size() < 2) return;
    ImGui::PushFont(gFontBold, 16.0f); ImGui::Text("%d parts picked", (int)ps.size()); ImGui::PopFont();
    muted("Drag any of them in the view to move them all. Shift-click a part to add it or take it out; a box on empty space picks every part inside.");
    {
        std::string names;
        for (size_t k = 0; k < ps.size() && k < 8; k++) names += (k ? ", " : "") + D.bodies[ps[k]].name;
        if (ps.size() > 8) names += ", ...";
        ImGui::TextWrapped("%s", names.c_str());
    }
    BodyDef& first = D.bodies[ps[0]];
    Color c = hexColor(first.color);
    float col[3] = {c.r / 255.f, c.g / 255.f, c.b / 255.f};
    prop("Colour", "Paints every picked part.");
    if (ImGui::ColorEdit3("##mcol", col, ImGuiColorEditFlags_NoInputs)) { for (int k : ps) D.bodies[k].color = colorHex(col); editedAny = true; }
    prop("Made of", "Every picked part made of this.");
    const MaterialInfo& mt = materialOf(first.material);
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##mmat", mt.name)) {
        for (auto& m : materials()) {
            if (m.space && !D.energy.on) continue;
            if (ImGui::Selectable(m.name, &m == &mt)) { for (int k : ps) D.bodies[k].material = std::string(m.id) == "steel" ? "" : m.id; editedAny = true; }
        }
        ImGui::EndCombo();
    }
    int nf = 0; for (int k : ps) nf += D.bodies[k].fixed;
    bool fx = nf == (int)ps.size();
    if (ImGui::Checkbox(nf > 0 && !fx ? "Fixed (some are)" : "Fixed (part of the frame)", &fx)) { for (int k : ps) D.bodies[k].fixed = fx; editedAny = true; }
    if (!D.layers.empty()) {
        prop("Layer", "Moves every picked part (and what's welded to it) into this layer.");
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##mlayer", "Move them to...")) {
            std::vector<EdLayer> ls = D.layers;
            if (std::none_of(ls.begin(), ls.end(), [](const EdLayer& l) { return l.id == 0; })) ls.insert(ls.begin(), EdLayer{});
            for (auto& l : ls) if (ImGui::Selectable(l.name.c_str())) { for (int k : pickedPieces()) D.bodies[k].edLayer = l.id; editedAny = true; }
            ImGui::EndCombo();
        }
    }
    float bw = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2;
    if (ImGui::Button("Weld them together", {bw, 0})) {
        for (size_t k = 1; k < ps.size(); k++) weldParts(D, D.bodies[ps[0]].id, D.bodies[ps[k]].id);
        A.nextLabel = "Welded " + std::to_string(ps.size()) + " parts";
        editedAny = true;
    }
    if (tipHover()) ImGui::SetTooltip("One solid piece: they move as one.");
    ImGui::SameLine();
    if (ImGui::Button("Unweld them", {bw, 0})) {
        std::vector<std::string> ids; for (int k : ps) ids.push_back(D.bodies[k].id);
        for (auto& id : ids) unweld(D, id);
        editedAny = true;
    }
    if (ImGui::Button("Copy them", {bw, 0})) duplicateSel();
    ImGui::SameLine();
    if (accentButton("Delete them", false, {bw, 0})) deleteSel();
    if (ImGui::Button("Just this one", {-1, 0})) A.selMore.clear();
    if (tipHover()) ImGui::SetTooltip("Keep only %s picked.", first.name.c_str());
    ImGui::Separator();
    ImGui::Dummy({0, 4 * S()});
    muted(("The settings below are " + first.name + "'s.").c_str());
}
static void inspectPart(BodyDef& b) {
    auto& D = A.design;
    const bool all = CFG.panelAll || A.tutLesson >= 0;   // every setting (tutorials point at them), else the everyday ones
    // colour swatch and name on one line
    Color c = hexColor(b.color);
    float col[3] = {c.r / 255.f, c.g / 255.f, c.b / 255.f};
    if (ImGui::ColorEdit3("##col", col, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel)) { b.color = colorHex(col); editedAny = true; }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1);
    {
        char buf[128];
        std::snprintf(buf, sizeof buf, "%s", b.name.c_str());
        if (ImGui::InputTextWithHint("##pname", "Name this part", buf, sizeof buf)) { b.name = buf; b.nameAuto = false; editedAny = true; }
        if (tipHover()) ImGui::SetTooltip(b.nameAuto ? "Named from what it does (it follows along: a new cartridge or magazine size renames it).\nType a name of your own to keep it."
                                                     : "The part's name: shown when you point at it, in the Outline, and in joint and firing settings.");
    }

    motionSection(b);   // (0.9.32, the owner's: how it moves at the top)
    {   // welded: one solid piece with other parts
        auto piece = weldedWith(D, A.sel.idx);
        if (piece.size() > 1) {
            std::string names;
            for (int k : piece) if (k != A.sel.idx) names += (names.empty() ? "" : ", ") + D.bodies[k].name;
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(colAccent(), ICON_FA_LINK "  Welded to %d other part%s", (int)piece.size() - 1, piece.size() > 2 ? "s" : "");
            if (tipHover()) ImGui::SetTooltip("One solid piece with: %s.\nThey move as one.", names.c_str());
            ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::CalcTextSize("Unweld").x - ImGui::GetStyle().FramePadding.x * 2);
            if (ImGui::Button("Unweld")) { unweld(D, b.id); editedAny = true; }
            if (tipHover()) ImGui::SetTooltip("Makes this part separate again. The rest stay welded together.");
        }
    }
    if (tutAnchorAfter(section("Size and place", true), "part:size")) sizePlaceRows(b);
    if (!all && !b.round && !b.magazine && !meshShaped(b) && tutAnchorAfter(section("Corners and edges", true), "part:corners")) quickShapeRows(b);
    if (section("Part", true)) {
        if (!D.layers.empty()) {   // which editor layer it's in
            prop("Layer", "The editor layer it's in (the Layers tab hides or locks whole layers).");
            if (ImGui::BeginCombo("##edlayer", layerOf(D, std::max(0, b.edLayer)).name.c_str())) {
                for (auto& l : D.layers) if (ImGui::Selectable(l.name.c_str(), std::max(0, b.edLayer) == l.id)) {
                    b.edLayer = l.id; editedAny = true;
                    if (!l.visible || l.locked) A.sel = {};   // (into a hidden or locked layer: it can't stay picked)
                }
                ImGui::EndCombo();
            }
        }
        // (0.10.1) what it is, ticked in two columns; the settings of what's ticked follow below
        ImGui::SeparatorText("What it is");
        {
            const float gx0 = ImGui::GetCursorPosX(), ghalf = ImGui::GetContentRegionAvail().x / 2;
            int gn = 0;
            auto flag = [&](const char* label, bool& v, const char* tip) {
                if (gn++ % 2) ImGui::SameLine(gx0 + ghalf);
                bool r = ImGui::Checkbox(label, &v);
                if (tip && tipHover()) ImGui::SetTooltip("%s", tip);
                if (r) editedAny = true;
                return r;
            };
            flag("Fixed", b.fixed, "Fixed parts are the frame: they don't move.");
            tutAnchor("part:fixed");
            if (!b.magazine) {
                bool was = b.bolt;
                if (flag("Bolt", b.bolt, "Mark this part as a bolt: the part whose face holds the cartridge and closes the breech.") && b.bolt && !was && D.breech.on) D.breech.breech = b.id;   // (it closes the breech now)
                tutAnchor("part:bolt");
                if (!D.energy.on) {   // (an energy weapon needs no fire control)
                    bool wasFcg = b.fcg;
                    if (flag("Fire control", b.fcg, "Mark this part as the fire control group: the trigger, sear and hammer or striker, without drawing them.\n"
                                                    "A gun needs one to fire (or its trigger, sear and hammer drawn as real parts).\n"
                                                    "Its selector sets safe, semi, burst or full auto.")) {
                        if (b.fcg && !wasFcg) for (auto& o : D.bodies) if (&o != &b) o.fcg = false;   // (one per gun)
                        if (b.fcg && D.breech.ignition == "striker") D.breech.ignition = "button";       // (the built-in hammer fires it now)
                    }
                    tutAnchor("part:fcg");
                }
                flag("Ammo counter", b.counter, "This part is a display showing the rounds left (an energy weapon's shots left), in glowing digits on its sides.\n"
                                                         "Make it a flat, dark part where you want the numbers.");
                tutAnchor("part:counter");
            }
            flag("Heat sink", b.heatSink, "Its surface sheds three times as much heat: for a barrel that's fired hard, or an energy weapon\n(where heat is the whole fight). Best in a material that carries heat well (aluminum, graphene).");
            if (D.energy.on && D.energy.kind == "rail") flag("Magnet coil", b.magnet, "A railgun's coil along the rails: each one makes it more efficient (a faster slug).");
            if (all) {
                flag("See-through", b.ghost, "Drawn as a ghost while X-ray is on (the eye button, or X), so you can see what's inside it.\nOnly parts you tick (and magazines, so their rounds show) are see-through.");
                bool solid = b.layer != "none";
                if (flag("Solid", solid, "Solid parts push on each other wherever they overlap, in the side view and in depth.\nParts that aren't solid (grip panels, covers) pass through everything.")) b.layer = solid ? "ABC" : "none";
                tutAnchor("part:solid");
                bool wasRound = b.round;
                if (flag("Round", b.round, "Turns the part on a lathe: its outline is spun around its long middle line, so a rectangle\n"
                                         "becomes a round bar or barrel, and steps in the outline become shoulders. For barrels, bolts,\n"
                                         "firing pins, rods and tubes. Its thickness becomes its diameter.") && b.round != wasRound) {
                    double ot = b.thick;
                    if (b.round) carve::syncRound(b);
                    carve::rethick(b, ot);
                }
                tutAnchor("part:round");
            }
        }
        if (!b.magazine) {   // what's ticked: its settings
            if (b.bolt) {
                auto& br = D.breech;
                int kind = b.fixed ? 0 : br.openBolt && br.breech == b.id ? 2 : 1;
                prop("Kind", "Fixed: a standing breech face that never moves (a revolver's frame, a break-open's standing breech).\n"
                             "Closed bolt: it sits closed on a round and fires when the trigger lets the hammer or striker go.\n"
                             "Open bolt: it's held back, open; the trigger lets it fly forward and it fires as it closes.");
                if (ImGui::Combo("##boltkind", &kind, "Fixed (standing breech face)\0Closed bolt\0Open bolt\0")) {
                    b.fixed = kind == 0;
                    if (kind == 0) b.rollOn = false;
                    if (br.breech == b.id || br.breech.empty()) { br.breech = b.id; br.openBolt = kind == 2; }
                    editedAny = true;
                }
                if (kind == 2 && br.breech != b.id) muted("Open bolt applies to the part that closes the breech: pick this part as the Breech in the Operation tab.");
                if (kind != 0) {
                    if (pCheck("Rotates", b.rollOn, "Turns about the bore to lock and unlock (a turn bolt, a rotating bolt).")) {
                        if (b.rollOn && b.rollMax - b.rollMin < 1) { b.rollMin = 0; b.rollMax = 90; }
                        editedAny = true;
                    }
                    if (b.rollOn) {
                        double deg = b.rollMax - b.rollMin;
                        if (pNum("Degrees of rotation", deg, 5, "%.0f\xc2\xb0", "How far it turns from locked to open.")) { b.rollMax = b.rollMin + std::clamp(deg, 1.0, 360.0); editedAny = true; }
                        pNumU("Handle length", b.handle, 1, Q::Length, -1, "Draws a bolt handle you can grab and drag on the bench. 0 for none.");
                    }
                }
                if (ImGui::Button(ICON_FA_KEY "  More about the bolt: lugs, handle, straight pulls", {-1, 0})) { gPanelTab = 2; gOpenBolt = true; }
            }
            if (b.counter) counterSettings(b);
            if (!D.energy.on) {   // (an energy weapon needs no fire control)
            // the fire control group: the built-in trigger, sear and hammer or striker live in this part (new guns need
            // one, or drawn fire control), and its selector's positions
            if (b.fcg) {
                auto& br = D.breech;
                if (!br.on) muted("Set up the Operation tab (the breech and chamber) for it to fire.");
                prop("Selector", "The positions the selector goes through (the selector key turns it). None ticked: it always fires as below.");
                static const char* modes[][2] = {{"safe", "Safe"}, {"semi", "Semi"}, {"burst", "Burst"}, {"auto", "Auto"}};
                float x0 = ImGui::GetCursorPosX(), colW = 90 * CFG.uiScale;
                for (int i = 0; i < 4; i++) {   // (two to a row)
                    bool has = std::find(br.selector.begin(), br.selector.end(), modes[i][0]) != br.selector.end();
                    if (i % 2) ImGui::SameLine(x0 + colW);
                    else if (i) ImGui::SetCursorPosX(x0);
                    if (ImGui::Checkbox(modes[i][1], &has)) {
                        std::vector<std::string> keep;
                        for (int k = 0; k < 4; k++) {   // (always in this order)
                            bool on = k == i ? has : std::find(br.selector.begin(), br.selector.end(), modes[k][0]) != br.selector.end();
                            if (on) keep.push_back(modes[k][0]);
                        }
                        br.selector = keep;
                        if (!keep.empty() && std::find(keep.begin(), keep.end(), br.fireMode) == keep.end()) br.fireMode = keep.size() > 1 && keep[0] == "safe" ? keep[1] : keep[0];
                        br.autoFire = br.fireMode == "auto";
                        editedAny = true;
                    }
                }
                int cur = 1;
                for (int i = 0; i < 4; i++) if (br.fireMode == modes[i][0]) cur = i;
                prop("Set to", "Where the selector is now (and how it fires).");
                if (ImGui::Combo("##fcgmode", &cur, "Safe\0Semi\0Burst\0Auto\0")) { br.fireMode = modes[cur][0]; br.autoFire = br.fireMode == "auto"; editedAny = true; }
                if (br.fireMode == "burst" || std::find(br.selector.begin(), br.selector.end(), "burst") != br.selector.end()) {
                    int n = br.burst;
                    prop("Shots per burst");
                    if (ImGui::SliderInt("##fcgburst", &n, 2, 10)) { br.burst = n; editedAny = true; }
                }
                muted((std::string("On the bench and range, ") + keyName(keyOf(Act::Selector)) + " turns the selector. To draw a real selector lever instead, make it a control pressed by Selector.").c_str());
            }
            }
        }
        if (!D.energy.on) {
            std::string why;
            if (!hasFireControl(D, &why)) ImGui::TextColored(ImVec4{1.f, 0.62f, 0.3f, 1.f}, "%s", why.c_str());
        }
        if (all) {
        double oldThick = b.thick;
        if (b.round) {
            carve::syncRound(b);
            if (oldThick != b.thick) carve::rethick(b, oldThick);
            // (0.9.8, the owner's: "being unable to change the thickness on tubes or cylinders is a pain") its width
            // across, typed: the part is scaled across about its middle line (its bore, holes and cuts with it)
            int ax = b.roundAxis == 3 ? (std::fabs(std::remainder(b.roundAxisDeg, 180.0)) > 45 ? 1 : 0) : b.roundAxis;
            if (ax <= 1) {
                double across = b.thick;
                if (pNumU("Thickness", across, 0.5, Q::Length, -1, "How thick it is across (a round part is as thick as it is wide). Its bore and cuts scale with it.", 0.5) &&
                    across > 0.2 && std::fabs(across - b.thick) > 1e-6) {
                    const int bi = (int)(&b - &A.design.bodies[0]);
                    double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
                    for (auto& p : outlineOf(b)) { x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); y0 = std::min(y0, p.y); y1 = std::max(y1, p.y); }
                    double k = across / b.thick;
                    scaleParts(A.design, {bi}, {(x0 + x1) / 2, (y0 + y1) / 2}, ax == 1 ? k : 1, ax == 0 ? k : 1, 1);
                    BodyDef& nb = A.design.bodies[bi];
                    double ot = nb.thick;
                    carve::syncRound(nb);
                    if (ot != nb.thick) carve::rethick(nb, ot);
                    editedAny = true;
                }
            } else {
                prop("Thickness", "A round part is as thick as it is wide: change its outline instead.");
                ImGui::AlignTextToFramePadding();
                ImGui::TextDisabled("%s across (round)", fmtQ(Q::Length, b.thick).c_str());
            }
        }   // (a flat part's thickness: Size and place, T)
        if (b.round) {  // turned down from bar stock: how many flats, turned which way, and how far round
            prop("Axis", "The line it turns about, through the middle of the outline.\n"
                         "For a lug: draw it right across the bolt, centred on the bore, then set Sweep.");
            ImGui::SetNextItemWidth(-1);
            if (ImGui::Combo("##raxis", &b.roundAxis, "Level (front to back)\0Upright\0Along its length\0Turned with the part\0")) {
                if (b.roundAxis == 3) b.roundAxisDeg = 0;
                editedAny = true;
            }
            if (b.roundAxis == 3) pNum("Axis angle", b.roundAxisDeg, 1, "%.1f\xc2\xb0", "The axis's angle in the side view: 0 level, 90 upright. Rotating the part changes it for you.");
            int sl = b.roundSides >= 3 ? b.roundSides : 33;
            prop("Sides", "4 is the square bar as drawn, 6 a hex, 8 an octagon, and all the way up is a full circle.\n"
                          "The flats touch the outline you drew.");
            ImGui::SetNextItemWidth(-1);
            if (ImGui::SliderInt("##sides", &sl, 3, 33, sl >= 33 ? "Circle" : "%d sides")) { b.roundSides = sl >= 33 ? 0 : sl; editedAny = true; }
            typeable();
            pNum("Sweep", b.roundSweep, 5, "%.0f\xc2\xb0", "How far round it goes. 360 is all the way round. Less makes a wedge, like a locking lug,\n"
                                                         "pointing where Turned to says.");
            if (b.roundSides >= 3 || b.roundSweep < 360)
                pNum("Turned to", b.roundTurn, 5, "%.1f\xc2\xb0", "Turns the shape about its axis: 0 points up, 90 toward you, 180 down, -90 away.\n"
                                                              "A square turned 45 is a diamond.");
            b.roundSweep = std::clamp(b.roundSweep, 1.0, 360.0);
            if (b.rollOn) muted("This part turns on the bore: on the bench it still collides as a plain flat part for now.");
        }
        }   // (all)  (Z across: Size and place)
        {   // (0.10.9) its colour, material, finish and wear are in the Look tab
            const MaterialInfo& mt = materialOf(b.material);
            prop("Material", "What it's made of (it sets the part's weight and how it slides). Colour, finish and wear: the Look tab.");
            if (ImGui::Button((std::string(mt.name) + "   " ICON_FA_PAINTBRUSH "  Look tab").c_str(), {-1, 0})) gPanelTab = 6;
            if (tipHover()) ImGui::SetTooltip("Open the Look tab: colour, material, finish, rust and grime, see-through, smooth shading and glow.");
        }
        if (all && !b.fixed) {
            double autoMass;
            {   // (carved volume takes a moment to work out: only when the shape changes)
                static std::string key; static double vol = 0;
                std::string k = std::to_string(b.thick) + b.id;
                for (auto& p : b.pts) k += std::to_string(p.x) + "," + std::to_string(p.y) + ";";
                for (double r : b.rad) k += std::to_string(r) + "r";
                for (double q : b.bulge) k += std::to_string(q) + "b";
                for (auto& c : b.carves) k += c.shape + std::to_string(c.at.x) + std::to_string(c.at.y) + std::to_string(c.atZ) + std::to_string(c.dx) + std::to_string(c.dy) + std::to_string(c.dz) + std::to_string(c.spin) + std::to_string(c.w) + std::to_string(c.h) + std::to_string(c.depth);
                if (k != key) { key = k; vol = carve::volume(b); }
                autoMass = vol * materialOf(b.material).density * 1e-3;
            }
            pNumU("Mass", b.mass, 10, Q::PartMass, -1, "0 works it out from the shape and its material.");
            tutAnchor("part:mass");
            if (b.mass <= 0) muted("Worked out from the shape: %s.", fmtQ(Q::PartMass, autoMass).c_str());
        }
        // (where it is: Size and place, at the top)
        ImGui::Dummy({0, 4 * S()});
        ImGui::SeparatorText("Copy and keep");
        {   // copy, and keep for other guns
            float w2c = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2;
            if (ImGui::Button("Copy (Ctrl+C)", {w2c, 0})) copySelection();
            if (tipHover()) ImGui::SetTooltip("Copies it, with its welded piece and the joints between them. Ctrl+V pastes it, here or in another gun.");
            ImGui::SameLine();
            if (ImGui::Button("Save to my parts", {w2c, 0})) ImGui::OpenPopup("##savepart");
            if (tipHover()) ImGui::SetTooltip("Keeps it (with its welded piece) in your parts library, to drop into any gun from Parts in the top bar.");
            if (ImGui::BeginPopup("##savepart")) {
                static char nm[64];
                if (ImGui::IsWindowAppearing()) { std::snprintf(nm, sizeof nm, "%s", b.name.c_str()); ImGui::SetKeyboardFocusHere(); }
                ImGui::SetNextItemWidth(220 * S());
                bool go = ImGui::InputText("##pname", nm, sizeof nm, ImGuiInputTextFlags_EnterReturnsTrue);
                ImGui::SameLine();
                if (ImGui::Button("Save") || go) {
                    toast(savePieceToLibrary(D.bodyIndex(b.id), nm) ? std::string("Saved ") + nm + " to your parts (your Parts folder)." : "Couldn't save it.");
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndPopup();
            }
        }
        int partner = mirrorPartner(D, D.bodyIndex(b.id));
        if (partner >= 0) {   // a live mirror
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(colAccent(), "%s", ICON_FA_LEFT_RIGHT);
            ImGui::SameLine();
            ImGui::TextWrapped("Mirrored with %s%s", D.bodies[partner].name.c_str(), mirrorPlaneText(b).c_str());
            if (tipHover()) ImGui::SetTooltip("Change either one and the other follows: shape, cuts, depth, thickness, tilt and look.\nHow each moves and what it's joined to stay its own.");
            float w2m = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2;
            if (ImGui::Button("Select the other", {w2m, 0})) { A.sel = {1, partner, -1}; A.selVs.clear(); A.selCarve = -1; return; }
            ImGui::SameLine();
            if (ImGui::Button("Unlink", {w2m, 0})) {
                D.bodies[partner].mirror.clear(); b.mirror.clear();
                commit(); toast("Unlinked: the two are separate parts now.");
                return;
            }
            if (tipHover()) ImGui::SetTooltip("Stops the mirroring, so each side can be shaped on its own.");
        } else if (mirrorSection(b)) return;   // (0.10.9) over any of the three axes, at a plane you set
        if (all && combineSection(b)) return;   // parts went away: this frame's references are stale
        ImGui::Dummy({0, 2 * S()});
        if (A.tutLesson < 0 && ImGui::Button(CFG.panelAll ? ICON_FA_MINUS "  Fewer settings" : ICON_FA_SLIDERS "  Every setting (round, mass, hollow, shape...)", {-1, 0})) { CFG.panelAll = !CFG.panelAll; saveSettings(); }
        if (tipHover()) ImGui::SetTooltip(CFG.panelAll ? "Show only the everyday settings. The rest stay as they are." : "Show every setting for this part: see-through, solid, thickness, round,\nposition, turning, mass, hollow, shape, surface, motion, control...");
    }

    fixShape(b);
    if (all && !b.round && !b.magazine && section("Hollow", b.hollow.on)) {   // a shell with walls (0.8.27)
        if (pCheck("Hollow", b.hollow.on, "Makes the part a shell: walls round an empty inside that other parts can sit and move in.\nLighter, and much quicker for the physics than carving the inside out with many cuts.")) commit();
        if (b.hollow.on) {
            if (carve::tilted(b)) muted("Leaned parts can't be hollow yet: set Tilt X and Y back to 0.");
            if (pNumU("Wall", b.hollow.wall, 0.5, Q::Length, -1, "How thick the walls are, all round (unless an edge has its own).")) b.hollow.wall = std::max(0.2, b.hollow.wall);
            if (ImGui::IsItemDeactivatedAfterEdit()) commit();
            double sides = b.hollow.sides < 0 ? b.hollow.wall : b.hollow.sides;
            if (pNumU("Side walls", sides, 0.5, Q::Length, -1, "The walls on the gun's left and right (the part's front and back faces).\n0: open right through, like a frame you look into.")) b.hollow.sides = std::max(0.0, sides);
            if (ImGui::IsItemDeactivatedAfterEdit()) commit();
            // the picked corners' edges: their own wall, or open
            b.hollow.edges.resize(b.pts.size(), -1.0);
            std::vector<int> picked;
            size_t n = b.pts.size();
            for (size_t i = 0; i < n; i++) {
                bool a = std::find(A.selVs.begin(), A.selVs.end(), (int)i) != A.selVs.end(), c = std::find(A.selVs.begin(), A.selVs.end(), (int)((i + 1) % n)) != A.selVs.end();
                if (a && c) picked.push_back((int)i);
            }
            if (picked.empty()) muted("Pick two neighbouring corners (Shift-click) to give the edge between them its own wall, or leave that side open (a slide's underside).");
            else {
                double w = b.hollow.edges[picked[0]] < 0 ? b.hollow.wall : b.hollow.edges[picked[0]];
                std::string lab = picked.size() == 1 ? "Wall on this edge" : "Wall on these " + std::to_string(picked.size()) + " edges";
                if (pNumU(lab.c_str(), w, 0.5, Q::Length, -1, "Their own wall thickness. 0 leaves that side open.")) for (int e : picked) b.hollow.edges[e] = std::max(0.0, w);
                if (ImGui::IsItemDeactivatedAfterEdit()) commit();
                if (ImGui::Button("Open (no wall)", {ImGui::GetContentRegionAvail().x * 0.5f - 2, 0})) { for (int e : picked) b.hollow.edges[e] = 0; commit(); }
                ImGui::SameLine(0, 4);
                if (ImGui::Button("Usual wall", {-1, 0})) { for (int e : picked) b.hollow.edges[e] = -1; commit(); }
            }
            if (!carve::tilted(b) && carve::hollowInside(b).empty()) ImGui::TextColored({1, 0.7f, 0.35f, 1}, "The walls are thicker than the part: nothing's hollow.");
        }
    }
    if (all && section("Shape", !b.gen.on)) {
        if (A.sel.v >= 0 && A.sel.v < (int)b.pts.size()) {
            int v = A.sel.v;
            pNumU("X", b.pts[v].x, 0.5, Q::Length, lenDec(), "Along the gun: + toward the muzzle.", SIGNED);
            {   double y = -b.pts[v].y;   // shown with + up
                if (pNumU("Y", y, 0.5, Q::Length, lenDec(), "Up and down: + is up.", SIGNED)) b.pts[v].y = -y; }
            pNumU("Corner radius", b.rad[v], 0.5, Q::Length);
            pNumU("Edge curve", b.bulge[v], 0.5, Q::Length, -1, "Bows the edge to the next corner. Positive bows outward.");
            b.rad[v] = std::max(0.0, b.rad[v]);
        } else muted("Click a corner (a square) to edit it. Shift-click or drag a box for several.");
        // edges whose two corners are both selected (clicking an edge's diamond selects it)
        std::vector<int> edges;
        {
            int n = (int)b.pts.size();
            auto picked = [&](int v) { return std::find(A.selVs.begin(), A.selVs.end(), v) != A.selVs.end(); };
            for (int e = 0; e < n; e++) if (picked(e) && picked((e + 1) % n) && (n > 2 || e == 0)) edges.push_back(e);
        }
        float w2 = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2;
        ImGui::BeginDisabled(edges.empty());
        bool splitHit = ImGui::Button(edges.size() > 1 ? "Split edges" : "Split edge", {w2, 0});
        tutAnchor("shape:split");
        if (splitHit && splitReady()) {
            std::vector<int> made;
            for (int k = (int)edges.size() - 1; k >= 0; k--) {
                int nv = splitEdge(b, edges[k]);
                if (nv < 0) { cornerLimitToast(); break; }
                for (int& m : made) if (m >= nv) m++;
                made.push_back(nv);
            }
            A.selVs = made; A.sel.v = made.size() == 1 ? made[0] : -1; editedAny = true;
        }
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled) && CFG.tooltips)
            ImGui::SetTooltip("%s", edges.empty() ? "Click an edge's diamond to select it, then split it in half.\nOr right-click or double-click the diamond."
                                            : "Adds a corner halfway along the selected edge (right-click or double-click a diamond does the same).");
        ImGui::SameLine(); if (ImGui::Button("Split all edges", {w2, 0}) && splitReady()) {
            if (subdivideBody(b) == 0) cornerLimitToast();
            else { A.selVs.clear(); A.sel.v = -1; editedAny = true; }
        }
        if (tipHover()) ImGui::SetTooltip("Adds a corner halfway along every edge, for finer shaping.");
        {   // the side edges: the lines across the thickness at each corner
            bool canSide = !b.round && b.tiltX == 0 && b.tiltY == 0;
            ImGui::BeginDisabled(!canSide || A.selVs.empty());
            bool sideHit = ImGui::Button(A.selVs.size() > 1 ? "Split side edges" : "Split side edge", {w2, 0});
            ImGui::EndDisabled();
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled) && CFG.tooltips)
                ImGui::SetTooltip("%s", !canSide ? "Turned and leaned parts can't have their side edges split yet."
                                       : A.selVs.empty() ? "Pick corners (squares), then split the edge across the thickness at each of them.\nOr turn the view and click a side edge's blue diamond."
                                       : "Adds a corner half way through the thickness at each picked corner. The part becomes a 3D mesh,\nand the new corners are picked: drag them, or use the arrows, to bevel or point that side.");
            ImGui::SameLine();
            ImGui::BeginDisabled(!canSide);
            bool ringHit = ImGui::Button("Split all side edges", {w2, 0});
            ImGui::EndDisabled();
            if (tipHover()) ImGui::SetTooltip("A ring of corners half way through the thickness, all round the part (it becomes a 3D mesh).\nPull the ring out for a rounded or pointed side, in for a waist.");
            if ((sideHit || ringHit) && canSide && splitReady()) {
                std::vector<int> made;
                if (ringHit) made = splitAllSideEdges(b);
                else {
                    fixShape(b);
                    std::vector<V2> corners;
                    for (int v : A.selVs) if (v >= 0 && v < (int)b.pts.size()) corners.push_back(b.pts[v]);
                    for (V2 c : corners) {   // (the corner numbers change once it's a mesh: found again by place)
                        int best = -1; double bd = 1e30;
                        for (int k = 0; k < (int)b.pts.size(); k++) { double dd = std::hypot(b.pts[k].x - c.x, b.pts[k].y - c.y); if (dd < bd) { bd = dd; best = k; } }
                        int nv = best >= 0 ? splitSideEdge(b, best) : -1;
                        if (nv >= 0) made.push_back(nv);
                    }
                }
                if (made.empty()) toast("Nothing to split there.");
                else {
                    A.selVs.clear(); A.sel.v = -1;
                    A.tool = Tool::Mesh;
                    meshPickCorners(made);
                    A.nextLabel = ringHit ? "Split all side edges" : "Split side edges";
                    editedAny = true;
                    toast(TextFormat("%d new corner%s across the thickness, picked: drag them or use the arrows. The part is a 3D mesh now.", (int)made.size(), made.size() == 1 ? "" : "s"));
                }
            }
        }
        {
            int nc = (int)b.pts.size();
            if (nc > MAX_CORNERS) {
                ImGui::PushTextWrapPos(0);
                ImGui::TextColored(ImVec4{1.f, 0.62f, 0.3f, 1.f}, "%d corners: more than the %d a part can have. So many slow the game down badly.", nc, MAX_CORNERS);
                ImGui::PopTextWrapPos();
                if (ImGui::Button(TextFormat("Simplify to %d corners", MAX_CORNERS), {-1, 0})) { simplifyBody(b); A.selVs.clear(); A.sel.v = -1; editedAny = true; }
                if (tipHover()) ImGui::SetTooltip("Removes the corners that change the shape least.");
            } else if (nc == MAX_CORNERS) ImGui::TextColored(ImVec4{1.f, 0.62f, 0.3f, 1.f}, "%d of %d corners: the most a part can have.", nc, MAX_CORNERS);
            else muted("%d of %d corners.", nc, MAX_CORNERS);
        }
        // thickness corner by corner: the picked corners' own thickness, and where their middle sits across the gun
        if (!A.selVs.empty() && !b.round && !carve::tilted(b)) {
            int n = (int)b.pts.size();
            int c0 = -1;
            for (int v : A.selVs) if (v >= 0 && v < n) { c0 = v; break; }
            if (c0 >= 0) {
                bool shaped = depthShaped(b);
                double half = std::max(0.5, b.thick) / 2;
                double zn = shaped ? b.depthZn[c0] : 0, zf = shaped ? b.depthZf[c0] : 0;
                double th = (b.z + half + zn) - (b.z - half + zf), mid = b.z + (zn + zf) / 2;
                double th0 = th, mid0 = mid;
                heading(A.selVs.size() > 1 ? TextFormat("The %d picked corners", (int)A.selVs.size()) : "This corner");
                pNumU("Thickness here", th, 0.5, Q::Length, lenDec(), "How thick the part is at this corner. Between corners it tapers evenly, so different thicknesses\n"
                      "at different corners make wedges, tapers and odd shapes. The physics uses the real shape.");
                pNumU("Across##cmid", mid, 0.5, Q::Length, lenDec(), "Where the middle of the part sits across the gun at this corner (+ is the gun's right side).\n"
                      "Move it to bend or lean the part in depth.", SIGNED);
                th = std::max(0.1, th);
                if (th != th0 || mid != mid0) {
                    if (!shaped) { b.depthOff.assign(n, V2{0, 0}); b.depthZn.assign(n, 0.0); b.depthZf.assign(n, 0.0); b.depthRef = b.pts; }
                    for (int v : A.selVs) {
                        if (v < 0 || v >= n) continue;
                        double vzn = b.depthZn[v], vzf = b.depthZf[v];
                        double vth = (half * 2 + vzn - vzf), vmid = b.z + (vzn + vzf) / 2;
                        if (th != th0) vth = th;            // every picked corner gets the thickness typed
                        if (mid != mid0) vmid += mid - mid0;   // and moves across by the same amount
                        b.depthZn[v] = vmid + vth / 2 - (b.z + half);
                        b.depthZf[v] = vmid - vth / 2 - (b.z - half);
                    }
                    editedAny = true;
                }
            }
        } else if (A.selVs.empty() && !b.round && !carve::tilted(b) && b.pts.size() >= 3)
            muted("Pick a corner (or several) to give it its own thickness.");
        if (!b.round && !carve::tilted(b)) {   // the free 3D tool, one click away
            if (ImGui::Button(meshShaped(b) ? ICON_FA_DICE_D6 "  Shape in 3D (G)" : ICON_FA_DICE_D6 "  Shape it freely in 3D (G)", {-1, 0})) {
                setTool(Tool::Mesh);
                if (!meshShaped(b)) meshMakeFromSelected();
            }
            if (tipHover()) ImGui::SetTooltip("The 3D vertices tool on this part: drag any corner anywhere, pick faces (Shift: more) and push them out (E),\njoin corners (M), connect them (J). Back to a flat part undoes it.");
        }
        if (depthShaped(b)) {   // corners placed on each face (the Faces tool)
            muted("Shaped in depth: its front and back faces have their own corners. Edges are straight and corners sharp (Chamfer softens them).");
            auto& cp = A.cornerDrag;
            if (cp.body == D.bodyIndex(b.id) && cp.idx >= 0 && cp.idx < (int)b.pts.size()) {   // the corner last dragged
                std::vector<P3d> N, F; depthRings(b, N, F);
                const P3d& p = cp.far ? F[cp.idx] : N[cp.idx];
                heading(cp.far ? "Back corner" : "Front corner");
                double x = p.x, y = -p.y, z = p.z, x0 = x, y0 = y, z0 = z;
                pNumU("X##dc", x, 0.5, Q::Length, lenDec(), "Along the gun: + toward the muzzle.", SIGNED);
                pNumU("Y##dc", y, 0.5, Q::Length, lenDec(), "Up and down: + is up.", SIGNED);
                pNumU("Z##dc", z, 0.5, Q::Length, lenDec(), "Across the gun: + is the gun's right side.", SIGNED);
                if (x != x0 || y != y0 || z != z0) {
                    int i = cp.idx;
                    double base = cp.far ? b.z - std::max(0.5, b.thick) / 2 : b.z + std::max(0.5, b.thick) / 2;
                    if (cp.far) { b.depthOff[i] = {x - b.pts[i].x, -y - b.pts[i].y}; b.depthZf[i] = z - base; }
                    else {
                        V2 farP{b.pts[i].x + b.depthOff[i].x, b.pts[i].y + b.depthOff[i].y};
                        b.pts[i] = {x, -y}; b.depthOff[i] = {farP.x - x, farP.y + y}; b.depthZn[i] = z - base; b.depthRef = b.pts;
                    }
                    editedAny = true;
                }
            }
            if (ImGui::Button("Straight through again", {-1, 0})) { b.depthOff.clear(); b.depthZn.clear(); b.depthZf.clear(); b.depthRef.clear(); editedAny = true; }
            if (tipHover()) ImGui::SetTooltip("Puts the back face's corners right behind the front face's again: one outline, straight through.");
        } else if (!b.round && !carve::tilted(b)) muted("Shape it in depth with the Faces tool: drag a corner on the front or back face on its own.");
        if (ImGui::Button("Flip H", {w2, 0})) { flipBody(b, true); editedAny = true; }
        ImGui::SameLine(); if (ImGui::Button("Flip V", {w2, 0})) { flipBody(b, false); editedAny = true; }
        static double allR = 2;
        prop("Round corners");
        float bw = 64 * S();
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 2 * bw - 2 * ImGui::GetStyle().ItemSpacing.x);
        {   // the amount alone changes nothing, so it isn't an edit
            double d = toDisp(Q::Length, allR), st = niceStep(Q::Length, 0.5);
            char fmt[24]; std::snprintf(fmt, sizeof fmt, "%%.%df %s", decimalsOf(Q::Length), unitOf(Q::Length));
            (void)st;
            if (ImGui::InputDouble("##allr", &d, 0, 0, fmt)) allR = std::max(0.0, fromDisp(Q::Length, d));
        }
        ImGui::SameLine(); if (ImGui::Button("All", {bw, 0})) { for (auto& r : b.rad) r = allR; editedAny = true; }
        tutAnchor("shape:round");
        ImGui::SameLine(); if (ImGui::Button("Sharp", {bw, 0})) { for (auto& r : b.rad) r = 0; for (auto& q : b.bulge) q = 0; editedAny = true; }
        {   // flat-cut corners, by the same amount
            bool some = !A.selVs.empty();
            if (ImGui::Button(some ? "Chamfer the selected corners" : "Chamfer all corners", {-1, 0})) {
                int n = chamferCorners(b, allR, A.selVs);
                A.selVs.clear(); A.sel.v = -1;
                if (n) editedAny = true;
                else toast((int)b.pts.size() >= MAX_CORNERS ? TextFormat("No room: a part has at most %d corners.", MAX_CORNERS) : "Nothing to cut.");
            }
            if (tipHover()) ImGui::SetTooltip("Cuts the corners off flat, the amount above back along each edge: a bevel as seen from the side.\n"
                                              "Select corners first (click them, Shift for more) to cut only those.");
        }
        prop("Smoothness", "Rounds the edges where the sides meet the front and back faces, like a grip, a stock\n"
                           "or a dehorned slide. 100% makes the part round across its thickness.\n"
                           "It only changes how the part looks: the physics uses the outline.");
        float sm = (float)(b.smooth * 100);
        ImGui::SetNextItemWidth(-1);
        if (ImGui::SliderFloat("##smooth", &sm, 0, 100, "%.0f%%", ImGuiSliderFlags_AlwaysClamp)) { b.smooth = sm / 100.0; editedAny = true; }
        typeable();
        tutAnchor("shape:smooth");
        if (tipHover()) ImGui::SetTooltip("Drag, or double-click to type a value.");
    }

    railSection(b);
    if (all || !b.mounts.empty()) mountsSection(b);
    if (all || !b.carves.empty() || A.tool == Tool::Carve) carvesSection(b);

    if (all && section("Motion", b.rollOn || b.damp > 0)) {
        pCheck("Turns on the bore", b.rollOn, "For rotating bolts: the part can also turn about the bore axis.");
        if (b.rollOn) {
            pNum("From", b.rollMin, 5, "%.0f\xc2\xb0");
            pNum("To", b.rollMax, 5, "%.0f\xc2\xb0");
            pNumU("Handle length", b.handle, 1, Q::Length, -1, "Draws a bolt handle you can grab and drag on the bench. 0 for none.");
        }
        pNum("Damping", b.damp, 0.5, "%.1f /s", "Friction-like slowing of this part on its own: buffers, heavy grease.");
        b.damp = std::max(0.0, b.damp);
    }

    if (b.barrel.on && section("Barrel", true)) {
        auto& R = b.barrel;
        const BarrelDef before = R;   // (0.10.14: a changed cartridge or bore refits the outline round it)
        {   // (0.10.14) one of four: bored through (a cartridge, from the breech) or a musket (from the muzzle), rifled or not
            int kind = barrelKindOf(R);
            prop("Kind", "Bored through: open at the back and chambered for a cartridge, loaded from the breech.\n"
                         "Musket: closed by a breech plug, loaded from the muzzle: powder, then a ball (or a paper cartridge),\n"
                         "rammed down the bore, fired by a percussion cap on a nipple. Any bore you like.\n"
                         "Rifled: spiral grooves spin the bullet so it flies point first. Smoothbore: for shot, slugs and round balls.");
            ImGui::SetNextItemWidth(-1);
            if (ImGui::BeginCombo("##bkind", barrelKindName(kind))) {
                for (int k = 0; k < 4; k++) if (ImGui::Selectable(barrelKindName(k), kind == k)) { setBarrelKind(b, k); A.nextLabel = std::string("Made it a ") + barrelKindName(k); editedAny = true; }
                ImGui::EndCombo();
            }
        }
        if (R.muzzle()) {
            double L = muzzle::boreLength(b);
            // the bore: a common size or any number
            prop("Bore", "Across the lands, in hundredths of an inch (.54) or mm. Any size: the load is worked out from it.");
            std::string cur = muzzle::caliberName(R.bore) + "  (" + fmtQ(Q::Length, R.bore, 2) + ")";
            float bw = ImGui::GetContentRegionAvail().x * 0.5f;
            ImGui::SetNextItemWidth(bw);
            if (ImGui::BeginCombo("##mlbore", cur.c_str())) {
                for (auto& c : muzzle::calibers())
                    if (ImGui::Selectable(TextFormat("%s  (%.2f mm)", c.name, c.mm), std::fabs(R.bore - c.mm) < 0.01)) { R.bore = c.mm; refitBarrel(b, before); editedAny = true; }
                ImGui::EndCombo();
            }
            ImGui::SameLine();
            ImGui::SetNextItemWidth(-1);
            if (numFieldU("##mlboremm", R.bore, 0.05, Q::Length, 2)) { R.bore = std::clamp(R.bore, 2.0, 250.0); refitBarrel(b, before); editedAny = true; }
            int sh = R.shot == "minie" ? 1 : R.shot == "conical" ? 2 : R.shot == "iron" ? 3 : R.shot == "shell" ? 4 : 0;
            prop("Projectile", "Round ball: light, cheap, quick to load with a patch.\nMinie ball: a hollow-based conical bullet that goes down loose and flares into the rifling when it fires.\nConical: a solid bullet, heavier, pressed into the rifling.\n"
                               "Iron round shot: a cannon's cast-iron ball. It rolls down loose and never grips rifling; the charge is about a third of its weight.\n"
                               "Explosive shell: a hollow iron ball full of powder, lit by its fuse as it fires: it bursts where it lands.");
            if (ImGui::Combo("##mlshot", &sh, "Round ball\0Minie ball\0Conical bullet\0Iron round shot (cannon)\0Explosive shell (cannon)\0")) { R.shot = sh == 1 ? "minie" : sh == 2 ? "conical" : sh == 3 ? "iron" : sh == 4 ? "shell" : "ball"; editedAny = true; }
            if (R.shot == "ball") pCheck("Patched", R.patch, "A greased cloth patch round the ball: it takes the rifling and seals the bore. Without one a\nround ball rattles down a smooth bore (a musket) or has to be bigger than the bore to grip.");
            if (pCheck("Paper cartridges", R.paper, "Powder and ball wrapped together in paper: bite it open, pour, ram the ball and paper down. Quicker than a flask and a loose ball.")) editedAny = true;
            bool autoBall = R.ball <= 0;
            double bd = muzzle::ballDia(R);
            prop("Ball across", "The projectile's diameter. Soft lead: a little bigger than the bore still goes down (it rams harder),\nmost of a millimetre over won't start. Smaller rattles: gas blows past it and it goes wide.");
            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.62f);
            if (numFieldU("##mlball", bd, 0.02, Q::Length, 2)) { R.ball = std::clamp(bd, 1.0, 250.0); editedAny = true; }
            ImGui::SameLine();
            if (ImGui::Checkbox("Usual", &autoBall)) { R.ball = autoBall ? 0 : bd; editedAny = true; }
            muzzle::Fit f = muzzle::fitOf(R);
            ImGui::PushTextWrapPos(0);
            if (!f.goes) ImGui::TextColored(colBad(), "%s", f.words.c_str());
            else if (f.loss < 0.9) ImGui::TextColored(ImVec4{1.f, 0.62f, 0.3f, 1.f}, "%s", f.words.c_str());
            else muted("%s", f.words.c_str());
            ImGui::PopTextWrapPos();
            double usual = muzzle::usualGrains(R, L);
            double gr = muzzle::grains(R, L);
            prop("Powder", "Grains of black powder a load. More is faster, but each grain gives less; three times the usual bursts the barrel.");
            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.62f);
            if (ImGui::DragScalar("##mlpowder", ImGuiDataType_Double, &gr, 0.5f, nullptr, nullptr, "%.0f gr")) { R.powder = std::clamp(gr, 1.0, 200000.0); editedAny = true; }
            ImGui::SameLine();
            if (ImGui::SmallButton(TextFormat("Usual (%.0f)", usual))) { R.powder = 0; editedAny = true; }
            double m = muzzle::ballMass(R), v = muzzle::velocity(R, gr, m, L) * f.loss;
            muted("%.1f g (%.0f gr) %s at about %s, %.0f J, from %s of bore.", m, m / 0.0648, muzzle::shotName(R.shot), fmtQ(Q::Velocity, v).c_str(), 0.5 * m / 1000 * v * v,
                  fmtQ(Q::Length, L, 0).c_str());
            if (gr > 3 * usual) ImGui::TextColored(colBad(), "Far too much powder: the barrel will burst.");
            {   // caps: the standard sizes, the nipple takes one
                auto& br = A.design.breech;
                const muzzle::CapSize& cap = muzzle::capOf(br.nipple, R.bore);
                prop("Caps", "Percussion caps come in standard sizes; the nipple is made for one. The big winged musket cap is\nquickest to put on with cold fingers, a #10 the fiddliest. Now and then one pops without lighting the charge.");
                std::string cn = br.nipple.empty() ? std::string("Usual: ") + cap.name : cap.name;
                if (ImGui::BeginCombo("##mlcap", cn.c_str())) {
                    if (ImGui::Selectable("The usual for this bore", br.nipple.empty())) { br.nipple.clear(); editedAny = true; }
                    for (auto& c : muzzle::capSizes()) if (ImGui::Selectable(c.name, br.nipple == c.id)) { br.nipple = c.id; editedAny = true; }
                    ImGui::EndCombo();
                }
                if (pCheck("Nipple placed by hand", br.nippleSet, "Off: it sits on a bolster over the back of the bore. On: drag its dot in the view\n(a drawn hammer has to come down on it).")) {
                    if (br.nippleSet) br.nippleAt = muzzle::nippleAt(A.design, 0);
                    editedAny = true;
                }
            }
            double tLoad = (R.paper ? 4.5 : 3.0 + (R.shot == "ball" && (R.patch) ? 2.5 : 1.4)) + (1.0 + L / 700) * f.rams + muzzle::capOf(A.design.breech.nipple, R.bore).seconds;
            muted("About %.0f s to load: %s, ram, cap%s.", tLoad, R.paper ? "bite and pour the cartridge" : "powder, ball", A.design.breech.ignition == "striker" ? "" : ", cock");
        } else {
        prop("Chambered for", "The cartridge its chamber is cut for. Each barrel can take its own.");
        if (ImGui::BeginCombo("##bcart", R.cart.name.c_str())) {
            for (auto& c : cartridgePresets()) if (ImGui::Selectable(c.name.c_str(), R.cart.name == c.name)) { R.cart = c; refitBarrel(b, before); editedAny = true; }
            if (!A.userCarts.empty()) ImGui::Separator();
            for (auto& c : A.userCarts) if (ImGui::Selectable((c.name + "##ub").c_str(), R.cart.name == c.name)) { R.cart = c; refitBarrel(b, before); editedAny = true; }
            ImGui::EndCombo();
        }
        tutAnchor("barrel:cart");
        muted("Bore %s, chamber %s deep.", fmtQ(Q::Length, R.cart.bulletDia, 2).c_str(), fmtQ(Q::Length, R.cart.caseLen, 1).c_str());
        }   // (a breech-loading barrel's cartridge)
        if (R.rifled) {
            double inches = R.twist / 25.4;
            if (pNum("Twist", inches, 0.5, "1 turn in %.1f\"", "How far the bullet travels down the bore for one turn of the rifling. Faster twists (fewer inches) suit longer, heavier bullets.")) R.twist = std::clamp(inches, 2.0, 80.0) * 25.4;
            V2 r0, m0;
            double rifled = barrelEnds(b, r0, m0) ? std::max(0.0, std::hypot(m0.x - r0.x, m0.y - r0.y) - (R.muzzle() ? muzzle::plugLength(R) : R.cart.caseLen)) : 0;
            double turns = rifled / std::max(1.0, R.twist);
            if (pNum("Turns", turns, 0.05, "%.2f along the bore", "How many times the rifling goes round from the chamber to the muzzle. Setting it sets the twist to match this barrel's length.") && turns > 0.01 && rifled > 1)
                R.twist = std::clamp(rifled / turns, 2.0 * 25.4, 80.0 * 25.4);
            double g = R.grooves;
            if (pNum("Grooves", g, 1, "%.0f")) R.grooves = std::clamp((int)std::lround(g), 2, 16);
        }
        if (!R.muzzle()) {   // what it does to the bullet: spun fast enough, it flies point first
            double sg = spinStability(R.cart, R.twist, R.rifled);
            bool shot = R.cart.shot();
            if (shot) muted(R.rifled ? "Shot comes out of a rifled bore spinning, and spreads wider." : "Shot from a smooth bore: the usual pattern.");
            else if (R.cart.kind == "shotshell" && !R.rifled) muted("A slug from a smooth bore: made for it, it flies straight enough.");
            else if (!R.rifled) ImGui::TextColored(colBad(), "A bullet from a smooth bore isn't spun: it tumbles and goes wide.");
            else if (sg >= 1.4) ImGui::TextColored(colGood(), "Spins the bullet well (stability %.1f): it flies point first.", sg);
            else if (sg >= 1.0) ImGui::TextColored(ImVec4{1.f, 0.62f, 0.3f, 1.f}, "Spins the bullet only just enough (stability %.2f): groups open up. A faster twist steadies it.", sg);
            else ImGui::TextColored(colBad(), "Too slow for this bullet (stability %.2f): it tumbles and goes wide. Use a faster twist.", sg);
            if (tipHover()) ImGui::SetTooltip("From the bullet's weight, width and length and its speed (the Miller rule).\nAbout 1.4 and up flies point first; under 1 it tumbles. On the firing range it changes how far shots spread.");
        }
        float w2 = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2;
        if (ImGui::Button("Swap breech and muzzle", {w2, 0})) { R.muzzleEnd = -R.muzzleEnd; editedAny = true; }
        ImGui::SameLine();
        if (ImGui::Button("Not a barrel", {w2, 0})) { R.on = false; editedAny = true; }
        if (tipHover()) ImGui::SetTooltip("Keeps the shape as a plain round part.");
    }
    if ((all || b.ctrl != "none") && section("Control", b.ctrl != "none")) {
        const char* kinds[] = {"none", "button", "lever", "trigger", "handle"};
        int ki = 0;
        for (int i = 0; i < 5; i++) if (b.ctrl == kinds[i]) ki = i;
        prop("Type", "Worked by hand: the part a shooter grabs to work the action (a pump's fore-end, a charging handle,\n"
                     "a bolt). The reliability test works the gun by this part. Without one, it works the breech itself.");
        bool ctrlHit = ImGui::Combo("##ctrl", &ki, "Not a control\0Button\0Lever\0Trigger\0Worked by hand\0");
        tutAnchor("ctrl:type");
        if (ctrlHit) {
            b.ctrl = kinds[ki]; editedAny = true;
            if (ki > 0 && b.ctrlPt.x == 0 && b.ctrlPt.y == 0) b.ctrlPt = centroidOf(b);
            if (ki == 3 && b.key == "none") b.key = "fire";
            double td;
            if (ki == 1 && trackDirection(A.design, b.id, td)) b.ctrlDir = td;   // a button: pushed the way its track goes
        }
        if (b.ctrl != "none" && b.fixed)
            ImGui::TextColored(ImVec4{1.f, 0.62f, 0.3f, 1.f}, "This part is Fixed, so it can't move when pressed. Untick Fixed and join it with a track or pin.");
        if (b.ctrl == "handle") muted("Drag it on the bench to work the action. The reliability test pulls it all the way back along its track and pushes it home.");
        if (b.ctrl != "none" && b.ctrl != "handle") {
            const char* keys[] = {"none", "fire", "magrelease", "sliderelease", "empty", "k1", "k2", "k3", "k4", "selector"};
            Act acts[] = {Act::Count, Act::Fire, Act::MagRelease, Act::SlideRelease, Act::Count, Act::Control1, Act::Control2, Act::Control3, Act::Control4, Act::Selector};
            const char* names[] = {"Hand only", "Fire", "Magazine release", "Slide release", "The empty magazine's follower", "Your control 1", "Your control 2", "Your control 3", "Your control 4", "Selector"};
            const int NK = 10;
            int kk = 0;
            for (int i = 0; i < NK; i++) if (b.key == keys[i]) kk = i;
            prop("Pressed by", "What pushes it. The empty magazine's follower: it's pushed whenever the seated magazine is empty,\n"
                               "as a follower lifts a bolt catch (hold-open) into the bolt's path. Draw the catch with a spring to push it back down.");
            std::string cur = std::string(names[kk]) + (acts[kk] != Act::Count ? std::string("  (") + keyName(keyOf(acts[kk])) + ")" : "");
            if (ImGui::BeginCombo("##key", cur.c_str())) {
                for (int i = 0; i < NK; i++) if (ImGui::Selectable(names[i], kk == i)) { b.key = keys[i]; editedAny = true; }
                ImGui::EndCombo();
            }
            {
                double dir = std::fmod(std::fmod(b.ctrlDir, 360) + 360, 360);
                const char* way = dir < 22.5 || dir >= 337.5 ? "forward" : dir < 67.5 ? "forward and down" : dir < 112.5 ? "down" : dir < 157.5 ? "back and down"
                                : dir < 202.5 ? "back" : dir < 247.5 ? "back and up" : dir < 292.5 ? "up" : "forward and up";
                pNum("Push direction", b.ctrlDir, 15, TextFormat("%%.0f\xc2\xb0 (%s)", way),
                     "Which way the finger pushes: 0 forward (toward the muzzle), 90 down, 180 back, 270 up.\nThe arrow on the part in the view shows it. It has to be a way the part can move.");
                double td;
                if (trackDirection(A.design, b.id, td) && std::fabs(std::remainder(td - b.ctrlDir, 360.0)) > 1) {
                    if (ImGui::Button(TextFormat("Push along its track (%.0f\xc2\xb0)", td), {-1, 0})) { b.ctrlDir = td; editedAny = true; }
                    if (tipHover()) ImGui::SetTooltip("Points the push the way this part's track lets it slide.");
                }
            }
            pNumU("Finger force", b.ctrlForce, 1, Q::Force);
            if (ImGui::Button("Place the push point", {-1, 0})) A.tool = Tool::CtrlPt;
            muted("Join it with a pin (levers, triggers) or a track (buttons), and give it a spring to return.");
        }
    }

    if (b.magazine) {   // (its settings are in the Magazine tab)
        muted(b.magFixed ? "A built-in magazine." : "A removable magazine.");
        if (ImGui::Button(ICON_FA_BOX_ARCHIVE "  Edit it in the Operation tab", {-1, 0})) gPanelTab = 4;
    }

    if (all && section("Advanced", false)) {
        if (b.layer != "none") {
            prop("Collision groups", "Solid parts only touch if they share a group. Depth usually does this job better.");
            bool la = b.layer.find('A') != std::string::npos, lb = b.layer.find('B') != std::string::npos, lc = b.layer.find('C') != std::string::npos;
            bool ch = ImGui::Checkbox("A##la", &la); ImGui::SameLine();
            ch |= ImGui::Checkbox("B##lb", &lb); ImGui::SameLine();
            ch |= ImGui::Checkbox("C##lc", &lc);
            if (ch) { b.layer = std::string(la ? "A" : "") + (lb ? "B" : "") + (lc ? "C" : ""); if (b.layer.empty()) b.layer = "none"; editedAny = true; }
        }
    }

    ImGui::Dummy({0, 6 * S()});
    float w2 = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2;
    if (ImGui::Button("Duplicate", {w2, 0})) duplicateSel();
    if (tipHover()) ImGui::SetTooltip("Ctrl+D");
    ImGui::SameLine();
    if (dangerButton("Delete", {w2, 0})) deleteSel();
}

// ---------------------------------------------------------------- inspect: a joint
static void colourRow(const char* label, std::string& hex, const char* usual, const char* id);
static void inspectJoint(JointDef& j) {
    auto& D = A.design;
    ImGui::PushFont(gFontBold, 15.0f);
    ImGui::TextUnformatted(JT_LABEL(j.type));
    ImGui::PopFont();
    muted("%s", jointDesc(j).c_str());
    {   // (0.9.38) what the mechanism check says about this joint
        int ji = (int)(&j - D.joints.data());
        for (auto& pr : mechanismProblems(D)) if (pr.joint == ji) {
            ImGui::PushStyleColor(ImGuiCol_Text, pr.serious ? ImVec4(1.f, 0.45f, 0.35f, 1) : ImVec4(1.f, 0.72f, 0.3f, 1));
            ImGui::TextWrapped(ICON_FA_TRIANGLE_EXCLAMATION "  %s", pr.text.c_str());
            ImGui::PopStyleColor();
        }
    }
    ImGui::Dummy({0, 2 * S()});
    if (j.type == "pin") {
        pBody("Part", j.a, false); pBody("Joined to", j.b, true);
        // (0.9.37, the owner's: "a pin can pin two or more pieces as needed") further parts on the same pin
        for (size_t k = 0; k < j.more.size(); k++) {
            ImGui::PushID((int)k + 7100);
            std::string lab = "Also " + std::to_string(k + 1);
            prop(lab.c_str());
            float w = ImGui::GetContentRegionAvail().x - ImGui::GetFrameHeight() - ImGui::GetStyle().ItemSpacing.x;
            ImGui::SetNextItemWidth(w);
            if (bodyCombo("##more", j.more[k], false)) editedAny = true;
            ImGui::SameLine();
            if (ImGui::Button(ICON_FA_XMARK, {ImGui::GetFrameHeight(), 0})) { j.more.erase(j.more.begin() + k); editedAny = true; ImGui::PopID(); break; }
            if (tipHover()) ImGui::SetTooltip("Take this part off the pin.");
            ImGui::PopID();
        }
        if (ImGui::Button(ICON_FA_PLUS "  Add a part to this pin", {-1, 0})) {
            // the nearest part over the pin's spot not already on it, else any part not on it
            std::string pick;
            auto on = jointParts(j);
            for (auto& o : D.bodies) {
                if (std::find(on.begin(), on.end(), o.id) != on.end() || o.magazine) continue;
                if (pick.empty()) pick = o.id;
                bool in = false;
                for (size_t a = 0, b = o.pts.size() - 1; a < o.pts.size(); b = a++)
                    if ((o.pts[a].y > j.p.y) != (o.pts[b].y > j.p.y) &&
                        j.p.x < (o.pts[b].x - o.pts[a].x) * (j.p.y - o.pts[a].y) / (o.pts[b].y - o.pts[a].y) + o.pts[a].x) in = !in;
                if (in) { pick = o.id; break; }
            }
            if (!pick.empty()) { j.more.push_back(pick); editedAny = true; }
        }
        if (tipHover()) ImGui::SetTooltip("Pins as many parts as you like: each turns on this same spot. Pick which in the row it adds.");
    }
    if (j.type == "pin") {
        pNumU("Diameter", j.pinDia, 0.5, Q::Length, -1, "How thick the pin is drawn. The parts pivot about its centre either way.");
        j.pinDia = std::clamp(j.pinDia, 0.3, 40.0);
        prop("Look");
        if (ImGui::Combo("##pinhead", &j.pinHead, "Plain rod\0Flat heads\0Round heads\0Roll pin\0Hidden\0")) editedAny = true;
        if (tipHover()) ImGui::SetTooltip("How the pin looks. Hidden pins still join the parts; they're only drawn while picked.");
        bool autoLen = j.pinLen <= 0;
        if (pCheck("Through both parts", autoLen, "Exactly as long as the two parts it joins are thick, flush with their outer faces.")) {
            if (autoLen) j.pinLen = 0;
            else {   // start from the length it has now
                double z0 = 1e9, z1 = -1e9;
                for (const std::string& pid : jointParts(j)) for (const std::string* id : {&pid}) { int bi = D.bodyIndex(*id); if (bi < 0) continue; const auto& o = D.bodies[bi]; z0 = std::min(z0, o.z - o.thick / 2); z1 = std::max(z1, o.z + o.thick / 2); }
                j.pinLen = z1 > z0 ? z1 - z0 : 10;
            }
            editedAny = true;
        }
        if (!autoLen) { pNumU("Length", j.pinLen, 0.5, Q::Length, -1, "Centred on the two parts."); j.pinLen = std::clamp(j.pinLen, 0.5, 400.0); }
        colourRow("Colour", j.pinColor, "#c4cad4", "pincol");
    }
    if (j.type == "track") {
        pBody("Rider", j.a, true); pBody("Track is in", j.b, true);
        {   // (0.9.37) a frame part riding in a moving part's track: the moving part goes the opposite way along the path
            int ia = D.bodyIndex(j.a), ib = D.bodyIndex(j.b);
            if (ia >= 0 && ib >= 0 && D.bodies[ia].fixed && !D.bodies[ib].fixed) {
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 0.75f, 0.3f, 1));
                ImGui::TextWrapped("The rider is part of the frame, so %s moves the opposite way along this path from how it's drawn.",
                                   bname(j.b).c_str());
                ImGui::PopStyleColor();
                if (ImGui::Button(ICON_FA_ARROWS_ROTATE "  Make the moving part the rider", {-1, 0})) { std::swap(j.a, j.b); editedAny = true; }
                if (tipHover()) ImGui::SetTooltip("%s then slides along the path as drawn.", bname(j.b).c_str());
            }
        }
        pCheck("No turning", j.lockRot, "The rider keeps its angle, like a slide on a straight rail.");
        muted("%d points. The ends are hard stops.", (int)j.path.size());
        // (0.9.9, the owner's: tracks went off true while being dragged) exact: straighten it, its length, each point
        if (j.path.size() >= 2) {
            float w2 = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2;
            if (ImGui::Button(ICON_FA_RULER_HORIZONTAL "  Level", {w2, 0})) { for (auto& q : j.path) q.y = j.p.y; editedAny = true; }
            if (tipHover()) ImGui::SetTooltip("Every point level with the rider's dot: a straight slot along the side view.");
            ImGui::SameLine();
            if (ImGui::Button(ICON_FA_CROSSHAIRS "  Along the bore", {w2, 0}) && D.breech.on) {
                double bx = D.breech.muzzle.x - D.breech.face.x, by = D.breech.muzzle.y - D.breech.face.y, bl = std::hypot(bx, by);
                if (bl > 1e-6) {
                    bx /= bl; by /= bl;
                    for (auto& q : j.path) { double t = (q.x - j.p.x) * bx + (q.y - j.p.y) * by; q = {j.p.x + bx * t, j.p.y + by * t}; }
                    editedAny = true;
                }
            }
            if (tipHover()) ImGui::SetTooltip("Every point on a line through the rider's dot, parallel to the bore.");
            if (j.path.size() == 2) {
                // its length: the end nearer the rider's dot stays, the other moves along the slot
                V2 &a = j.path[0], &b = j.path[1];
                bool aNear = std::hypot(a.x - j.p.x, a.y - j.p.y) <= std::hypot(b.x - j.p.x, b.y - j.p.y);
                V2 &keep = aNear ? a : b, &far = aNear ? b : a;
                double L = std::hypot(far.x - keep.x, far.y - keep.y), L0 = L;
                if (pNumU("Length", L, 0.5, Q::Length, -1, "How far the rider can travel. The end by its dot stays put.", 0.1) && L0 > 1e-6 && L > 0.05) {
                    far = {keep.x + (far.x - keep.x) * L / L0, keep.y + (far.y - keep.y) * L / L0};
                    editedAny = true;
                }
            }
            if (section("Its points", false)) {
                for (size_t k = 0; k < j.path.size(); k++) {
                    ImGui::PushID((int)k);
                    pNumU(TextFormat("Point %d along", (int)k + 1), j.path[k].x, 0.5, Q::Length, -1, nullptr, SIGNED);
                    double up = -j.path[k].y;
                    if (pNumU(TextFormat("Point %d up", (int)k + 1), up, 0.5, Q::Length, -1, nullptr, SIGNED)) { j.path[k].y = -up; editedAny = true; }
                    ImGui::PopID();
                }
            }
        }
    }
    if (j.type == "magwell") { pBody("Magazine", j.a, false); pBody("Well is in", j.b, true); muted("Select the magazine part to set its capacity, travel and angle."); }
    if (j.type == "spring") {
        int kind = j.kind == "leaf" ? 1 : 0;
        prop("Kind");
        if (ImGui::Combo("##kind", &kind, "Coil\0Leaf\0")) { j.kind = kind ? "leaf" : "coil"; editedAny = true; }
        if (j.kind == "coil") {
            pBody("End 1", j.a, true); pBody("End 2", j.b, true);
            pNumU("Stiffness", j.k, 0.1, Q::SpringRate);
            pNumU("Free length", j.rest, 1, Q::Length);
            if (section("Coil", false)) {
                pNumU("Coil diameter", j.coilDia, 0.5, Q::Length);
                pNumU("Wire", j.wire, 0.1, Q::Length, lenDec());
                pNum("Turns", j.turns, 1, "%.0f");
                j.turns = std::max(1.0, j.turns);
                pNumU("Damping", j.damp, 1, Q::Damping);
                colourRow("Colour", j.springColor, "#b0bed0", "sprcol");
                prop("Guide rod part");
                if (ImGui::BeginCombo("##guide", j.guide.empty() ? "None" : bname(j.guide).c_str())) {
                    if (ImGui::Selectable("None", j.guide.empty())) { j.guide = ""; editedAny = true; }
                    for (auto& o : D.bodies) if (ImGui::Selectable((o.name + "##g" + o.id).c_str(), j.guide == o.id)) { j.guide = o.id; editedAny = true; }
                    ImGui::EndCombo();
                }
            }
            if (j.guide.empty() && section("Guide rod", j.rod)) {   // its own rod (0.9.34): no part to draw
                pCheck("Has a guide rod", j.rod, "A rod inside the coil, fixed to one end. It keeps the spring from bowing out sideways\n"
                                                 "when it covers nearly all of it; a short rod only steadies the part it reaches.");
                if (j.rod) {
                    prop("Fixed to");
                    if (ImGui::Combo("##rodat", &j.rodAt, "End 1\0End 2\0")) editedAny = true;
                    if (tipHover()) ImGui::SetTooltip("End 1: %s.  End 2: %s.", bname(j.a).c_str(), bname(j.b).c_str());
                    double inner = std::max(0.3, j.coilDia - 2 * j.wire);
                    double dia = springRodDia(j), len = springRodLen(j);
                    if (pNumU("Diameter", dia, 0.1, Q::Length, lenDec(), "The rod's thickness. It has to fit inside the coil.")) j.rodDia = std::max(0.3, dia);
                    if (pNumU("Length", len, 0.5, Q::Length, -1, "From the end it's fixed to, along the spring.")) j.rodLen = std::max(0.5, len);
                    if (ImGui::SmallButton("Fit it to the spring")) { j.rodDia = 0; j.rodLen = 0; editedAny = true; }
                    if (tipHover()) ImGui::SetTooltip("Just inside the coil, a little shorter than the spring as drawn.");
                    colourRow("Rod colour", j.rodColor, "#969ca6", "rodcol");
                    if (dia > inner) warn(TextFormat("Thicker than the inside of the coil (%s): it can't fit.", fmtQ(Q::Length, inner).c_str()));
                    double Ld = std::hypot(j.pb.x - j.pa.x, j.pb.y - j.pa.y);
                    if (len > Ld + 0.01) muted("Longer than the spring as drawn: it goes through the far end's part (fine for a rod that passes through a hole).");
                }
            }
            double L = std::hypot(j.pb.x - j.pa.x, j.pb.y - j.pa.y), F = j.k * (j.rest - L), solid = (j.turns + 2) * j.wire;
            muted("%s %s as drawn. Solid at %s.", fmtQ(Q::Force, std::fabs(F)).c_str(), F >= 0 ? "pushing" : "pulling", fmtQ(Q::Length, solid).c_str());
            if (j.guide.empty()) {
                double sk = springBuckleAt(j);
                if (j.rod) {   // a rod covers more of the spring the more it's squeezed: find the first squeeze where it bows
                    sk = 1e9;
                    for (int i = 1; i <= 200; i++) {
                        double sq = (j.rest - solid) * i / 200;
                        if (sq > 0 && springBuckleAt(j, j.rest - sq) < sq) { sk = sq; break; }
                    }
                }
                if (sk < j.rest) {
                    std::string m = std::string(j.rod ? "With its rod this short, it" : "With nothing inside it, it") + " bows out sideways once squeezed more than " + fmtQ(Q::Length, sk) +
                                    " (" + std::to_string((int)std::lround(100 * sk / j.rest)) + "% of its length) and goes soft. " +
                                    (j.rod ? "A longer rod stops that." : "A guide rod stops that.");
                    if (j.rest - L > sk) warn(m.c_str()); else muted("%s", m.c_str());
                }
            }
            if (L < solid) warn("Drawn shorter than its solid height, so it can't fit. Use thinner wire or fewer turns.");
        } else {
            pBody("Clamped to", j.a, true); pBody("Presses on", j.b, true);
            pNumU("Stiffness", j.k, 0.1, Q::SpringRate);
            pNumU("Preload", j.preload, 0.25, Q::Length, lenDec());
            pCheck("Push the other way", j.flip);
            muted("A flat spring: its tip pushes on the other part and never pulls. For triggers, sears and tight spaces.");
        }
    }
    if (j.type == "cam") {
        pBody("Turning part", j.a, false); pBody("Cam is in", j.b, true);
        if (j.table.size() == 3) {   // the usual shape: still, then turning, then fully turned
            double start = -j.table[1].x, end = -j.table[2].x, turn = j.table[2].y - j.table[0].y;
            bool ch = false;
            ch |= pNumU("Starts turning", start, 0.5, Q::Length, -1, "How far it slides back (relative to the cam's part) before the cam starts turning it.", -500);
            ch |= pNumU("Fully turned at", end, 0.5, Q::Length, -1, "How far back it is when it's turned all the way.", -500);
            ch |= pNum("Turns", turn, 1, "%.0f\xc2\xb0", "How far the cam turns it.");
            if (ch) {
                if (std::fabs(end - start) < 0.2) end = start + (end >= start ? 0.2 : -0.2);
                j.table = {{0, j.table[0].y}, {-start, j.table[0].y}, {-end, j.table[0].y + turn}};
                int a = A.design.bodyIndex(j.a);
                if (a >= 0) { BodyDef& t = A.design.bodies[a]; t.rollMax = std::max(t.rollMax, t.rollMin + turn); }
                editedAny = true;
            }
        }
        std::string t;
        for (size_t i = 0; i < j.table.size(); i++) { char bb[48]; std::snprintf(bb, sizeof bb, "%s%g:%g", i ? ", " : "", j.table[i].x, j.table[i].y); t += bb; }
        static char buf[256];
        if (!ImGui::IsAnyItemActive()) std::snprintf(buf, sizeof buf, "%s", t.c_str());
        prop("Profile", "Travel in mm : rotation in degrees, comma separated. Negative travel is rearward.");
        ImGui::InputText("##prof", buf, sizeof buf);
        if (ImGui::IsItemDeactivatedAfterEdit()) {
            std::vector<V2> tab;
            std::stringstream ss(buf);
            std::string item;
            while (std::getline(ss, item, ',')) { double a, b2; if (std::sscanf(item.c_str(), " %lf : %lf", &a, &b2) == 2) tab.push_back({a, b2}); }
            if (!tab.empty()) { j.table = tab; editedAny = true; }
        }
    }
    if (j.type == "lug") {
        pBody("Turning part", j.a, false); pBody("Locks into", j.b, true);
        pNum("Unlocks past", j.unlock, 5, "%.0f\xc2\xb0");
        pCheck("Only locks home", j.blockOpen);
        muted("The turning part and the part it locks into move as one until it has turned past this; it only turns back once it's home.\n"
              "(Lugs welded to a bolt also lock by their shape.)");
    }
    if (j.type == "latch") {
        pBody("Held part", j.a, false); pBody("Measured from", j.b, true);
        pNumU("Catches at", j.catchAt, 0.5, Q::Length, -1, nullptr, SIGNED);
        pBody("Released by", j.rel, false);
        pNumU("at travel", j.releaseAt, 0.5, Q::Length, -1, nullptr, SIGNED);
        pCheck("Holds it closed", j.holdShut, "An action lock: the held part can't go back past where it catches (a shot can't blow it open)\n"
                                              "until the release part has been drawn back this far against it (a pump's fore-end moving\n"
                                              "in its free play before it takes the bolt along). It catches again when it comes home.");
    }
    ImGui::Dummy({0, 6 * S()});
    if (dangerButton("Delete joint", {-1, 0})) deleteSel();
}

// ---------------------------------------------------------------- outline
static bool gPickedInOutline = false;  // a pick in the Outline keeps the Outline open (so a double-click can rename)
static void outlineTab() {
    auto& D = A.design;
    static char filter[64] = "";
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##filter", "Filter", filter, sizeof filter);
    auto match = [&](const std::string& s) {
        if (!filter[0]) return true;
        std::string a = s, f = filter;
        std::transform(a.begin(), a.end(), a.begin(), ::tolower); std::transform(f.begin(), f.end(), f.begin(), ::tolower);
        return a.find(f) != std::string::npos;
    };
    ImGui::BeginChild("##outline", {0, 0});
    if (tutAnchorAfter(section("Mirror planes", !D.mirrorPlanes.empty()), "parts:planes")) planesEditor();   // (0.10.9)
    if (section("Parts", true)) {
        for (size_t i = 0; i < D.bodies.size(); i++) {
            auto& b = D.bodies[i];
            if (!match(b.name)) continue;
            Color c = hexColor(b.color);
            ImVec2 p = ImGui::GetCursorScreenPos();
            float h = ImGui::GetTextLineHeight();
            ImGui::PushID((int)i);
            bool sel = A.sel.kind == 1 && A.sel.idx == (int)i;
            static int renaming = -1;
            static char rbuf[128];
            if (renaming == (int)i) {  // renaming in place
                ImGui::SetCursorScreenPos({p.x + 14 * S(), p.y});
                ImGui::SetNextItemWidth(-1);
                if (ImGui::IsWindowAppearing() || !ImGui::IsAnyItemActive()) ImGui::SetKeyboardFocusHere();
                bool done = ImGui::InputText("##rename", rbuf, sizeof rbuf, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
                if (done || ImGui::IsItemDeactivated()) {
                    if (rbuf[0] && b.name != rbuf) { b.name = rbuf; editedAny = true; }
                    renaming = -1;
                }
                ImGui::PopID();
                continue;
            }
            bool off = !partPickable(D, b);   // (in a hidden, locked or faint editor layer: listed, not pickable)
            if (ImGui::Selectable("##row", sel, ImGuiSelectableFlags_AllowDoubleClick, {0, h + 4 * S()})) {
              if (off) toast("That part's layer is hidden or locked: show or unlock it in the Layers tab.");
              else {
                A.sel = {1, (int)i, -1};
                gPickedInOutline = true;
                if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) { renaming = (int)i; std::snprintf(rbuf, sizeof rbuf, "%s", b.name.c_str()); }
              }
            }
            if (tipHover()) ImGui::SetTooltip("Click to pick it out in the view. Double-click to rename it.");
            ImGui::PopID();
            auto* dl = ImGui::GetWindowDrawList();
            dl->AddCircleFilled({p.x + 6 * S(), p.y + (h + 4 * S()) / 2}, 4 * S(), IM_COL32(c.r, c.g, c.b, 255));
            dl->AddText({p.x + 18 * S(), p.y + 2 * S()}, ImGui::GetColorU32(off ? ImGuiCol_TextDisabled : ImGuiCol_Text), b.name.c_str());
            const char* tag = b.fixed ? "frame" : b.magazine ? "magazine" : b.rollOn ? "turns" : !b.weld.empty() ? "welded" : b.layer == "none" ? "not solid" : "";
            if (*tag) {
                float tw = ImGui::CalcTextSize(tag).x;
                dl->AddText({p.x + ImGui::GetContentRegionAvail().x - tw - 4 * S(), p.y + 2 * S()}, ImGui::GetColorU32(ImGuiCol_TextDisabled), tag);
            }
        }
    }
    if (section("Joints and springs", true)) {
        for (size_t i = 0; i < D.joints.size(); i++) {
            auto& j = D.joints[i];
            std::string d = jointDesc(j);
            if (!match(d) && !match(JT_LABEL(j.type))) continue;
            ImGui::PushID(1000 + (int)i);
            if (ImGui::Selectable(d.c_str(), A.sel.kind == 2 && A.sel.idx == (int)i)) { A.sel = {2, (int)i, -1}; gPickedInOutline = true; }
            ImGui::PopID();
            if (tipHover()) ImGui::SetTooltip("%s", JT_LABEL(j.type));
        }
    }
    if (section("Rule-based joints", false)) {
        muted("From the older examples. New designs lock and cam with real shapes instead.");
        auto addLogic = [&](const char* type) {
            int rb = -1, fr = -1;
            for (size_t i = 0; i < D.bodies.size(); i++) { if (D.bodies[i].rollOn && rb < 0) rb = (int)i; if (D.bodies[i].fixed && fr < 0) fr = (int)i; }
            if (rb < 0) for (size_t i = 0; i < D.bodies.size(); i++) if (!D.bodies[i].fixed) { rb = (int)i; break; }
            if (rb < 0) { toast("Draw a moving part first."); return; }
            JointDef jn; jn.type = type; jn.a = D.bodies[rb].id; jn.b = fr >= 0 ? D.bodies[fr].id : "world";
            if (jn.type == "cam") jn.table = {{0, 0}, {-10, 0}, {-20, 45}};
            if (jn.type == "latch") jn.rel = jn.a;
            if (jn.type != "latch" && !D.bodies[rb].rollOn) { D.bodies[rb].rollOn = true; D.bodies[rb].rollMax = 90; }
            D.joints.push_back(jn); A.sel = {2, (int)D.joints.size() - 1, -1}; commit();
        };
        float w3 = (ImGui::GetContentRegionAvail().x - 2 * ImGui::GetStyle().ItemSpacing.x) / 3;
        if (ImGui::Button("Cam", {w3, 0})) addLogic("cam");
        ImGui::SameLine(); if (ImGui::Button("Lugs", {w3, 0})) addLogic("lug");
        ImGui::SameLine(); if (ImGui::Button("Catch", {w3, 0})) addLogic("latch");
    }
    ImGui::EndChild();
}

// ---------------------------------------------------------------- firing system
// ---------------------------------------------------------------- the attachment designer's tab
// A reticle, drawn in milliradians: lines, dots and rings, edited on a round canvas like the view through the sight.
static void reticleEditor(OpticDef& op) {
    static int tool = 0;              // 0 line, 1 dot, 2 ring, 3 erase
    static double width = 0.3;
    static bool dragging = false;
    static ImVec2 from;
    float side = std::min(ImGui::GetContentRegionAvail().x, 280 * S());
    double R = op.kind == "reflex" ? 15 : 20;            // mrad from the middle to the canvas's edge
    double k = side / 2 / R;                               // pixels a milliradian
    ImVec2 p0 = ImGui::GetCursorScreenPos(), c{p0.x + side / 2, p0.y + side / 2};
    ImGui::InvisibleButton("##reticle", {side, side});
    bool hov = ImGui::IsItemHovered();
    auto* dl = ImGui::GetWindowDrawList();
    dl->AddCircleFilled(c, side / 2, op.kind == "reflex" ? IM_COL32(150, 170, 180, 255) : IM_COL32(205, 214, 222, 255), 64);   // the view through it
    for (int g = -(int)R; g <= (int)R; g += 5) {   // a faint grid every 5 mrad
        dl->AddLine({c.x + (float)(g * k), c.y - side / 2}, {c.x + (float)(g * k), c.y + side / 2}, IM_COL32(0, 0, 0, 22));
        dl->AddLine({c.x - side / 2, c.y + (float)(g * k)}, {c.x + side / 2, c.y + (float)(g * k)}, IM_COL32(0, 0, 0, 22));
    }
    unsigned rc = op.color;
    ImU32 col = IM_COL32((rc >> 24) & 255, (rc >> 16) & 255, (rc >> 8) & 255, 255);
    auto P = [&](double x, double y) { return ImVec2{c.x + (float)(x * k), c.y - (float)(y * k)}; };
    for (auto& m : op.reticle) {
        float w = std::max(1.f, (float)(m.size * k));
        if (m.kind == 0) dl->AddLine(P(m.x0, m.y0), P(m.x1, m.y1), col, w);
        else if (m.kind == 1) dl->AddCircleFilled(P(m.x0, m.y0), std::max(1.5f, w / 2), col, 20);
        else dl->AddCircle(P(m.x0, m.y0), (float)(m.x1 * k), col, 64, w);
    }
    dl->AddCircle(c, side / 2, IM_COL32(20, 22, 26, 255), 64, 3);
    auto toMrad = [&](ImVec2 q) { double x = (q.x - c.x) / k, y = -(q.y - c.y) / k; return std::pair<double, double>{std::round(x * 10) / 10, std::round(y * 10) / 10}; };
    ImVec2 m = ImGui::GetIO().MousePos;
    if (hov && ImGui::IsMouseClicked(0)) { dragging = true; from = m; }
    if (dragging && tool != 3) {
        if (tool == 0) dl->AddLine(from, m, IM_COL32(60, 160, 255, 200), std::max(1.f, (float)(width * k)));
        if (tool == 2) dl->AddCircle(from, std::hypot(m.x - from.x, m.y - from.y), IM_COL32(60, 160, 255, 200), 48, std::max(1.f, (float)(width * k)));
    }
    if (dragging && ImGui::IsMouseReleased(0)) {
        dragging = false;
        auto a = toMrad(from), b = toMrad(m);
        bool shift = ImGui::GetIO().KeyShift;
        if (tool == 0 && std::hypot(b.first - a.first, b.second - a.second) > 0.2) {
            if (shift) { if (std::fabs(b.first - a.first) > std::fabs(b.second - a.second)) b.second = a.second; else b.first = a.first; }   // level or upright
            op.reticle.push_back({0, a.first, a.second, b.first, b.second, width}); editedAny = true;
        } else if (tool == 1) { op.reticle.push_back({1, a.first, a.second, 0, 0, width}); editedAny = true; }
        else if (tool == 2) { double r = std::hypot(b.first - a.first, b.second - a.second); if (r > 0.2) { op.reticle.push_back({2, a.first, a.second, std::round(r * 10) / 10, 0, width}); editedAny = true; } }
        else if (tool == 3) {   // the mark nearest the click
            int best = -1; double bd = 1.0;
            for (int i = 0; i < (int)op.reticle.size(); i++) {
                auto& q = op.reticle[i];
                double d;
                if (q.kind == 0) {
                    double vx = q.x1 - q.x0, vy = q.y1 - q.y0, L2 = vx * vx + vy * vy;
                    double t = L2 > 0 ? std::clamp(((a.first - q.x0) * vx + (a.second - q.y0) * vy) / L2, 0.0, 1.0) : 0;
                    d = std::hypot(a.first - (q.x0 + vx * t), a.second - (q.y0 + vy * t));
                } else if (q.kind == 1) d = std::hypot(a.first - q.x0, a.second - q.y0);
                else d = std::fabs(std::hypot(a.first - q.x0, a.second - q.y0) - q.x1);
                if (d < bd) { bd = d; best = i; }
            }
            if (best >= 0) { op.reticle.erase(op.reticle.begin() + best); editedAny = true; }
        }
    }
    if (hov) { auto q = toMrad(m); ImGui::SetTooltip("%.1f, %.1f mrad\n(1 mrad = 10 cm at 100 m; Shift keeps a line level or upright)", q.first, q.second); }
    static const char* tools[] = {"Line", "Dot", "Ring", "Erase"};
    for (int t = 0; t < 4; t++) { if (t) ImGui::SameLine(0, 2 * S()); if (accentButton(tools[t], tool == t)) tool = t; }
    pNum("Thickness##ret", width, 0.05, "%.2f mrad", "How thick the next line or ring is, or how big the next dot.");
    width = std::clamp(width, 0.05, 5.0);
    static const char* presets[] = {"Dot", "Dot and ring", "Crosshair", "Duplex", "Chevron", "Mil-dot"};
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##retpreset", "Start from...")) {
        for (int i = 0; i < 6; i++) if (ImGui::Selectable(presets[i])) {
            std::vector<ReticleMark> r;
            if (i == 0) r = {{1, 0, 0, 0, 0, 0.58}};
            if (i == 1) r = defaultReticle("reflex");
            if (i == 2) r = {{0, -15, 0, 15, 0, 0.1}, {0, 0, -15, 0, 15, 0.1}};
            if (i == 3) r = defaultReticle("scope");
            if (i == 4) r = {{0, -1.5, -1.5, 0, 0, 0.25}, {0, 0, 0, 1.5, -1.5, 0.25}, {0, 0, -1.6, 0, -8, 0.25}};
            if (i == 5) { r = {{0, -15, 0, 15, 0, 0.08}, {0, 0, -15, 0, 15, 0.08}}; for (int d = -5; d <= 5; d++) if (d) { r.push_back({1, (double)d, 0, 0, 0, 0.25}); r.push_back({1, 0, (double)d, 0, 0, 0.25}); } }
            op.reticle = r; editedAny = true;
        }
        ImGui::EndCombo();
    }
    float colf[3] = {((rc >> 24) & 255) / 255.f, ((rc >> 16) & 255) / 255.f, ((rc >> 8) & 255) / 255.f};
    prop("Colour");
    if (ImGui::ColorEdit3("##retcol", colf, ImGuiColorEditFlags_NoInputs)) {
        op.color = ((unsigned)(colf[0] * 255) << 24) | ((unsigned)(colf[1] * 255) << 16) | ((unsigned)(colf[2] * 255) << 8) | 255u; editedAny = true;
    }
    if (op.kind == "scope") pCheck("Lit##ret", op.lit, "It glows (illuminated), instead of black etched lines.");
    if (ImGui::SmallButton("Clear the reticle")) { op.reticle.clear(); editedAny = true; }
}

static void attachmentTab() {
    auto& D = A.design;
    auto& a = D.attach;
    autoAttach(D);
    headingBar("What it is");
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##job", attachJobName(a.job))) {
        for (auto& j : attachJobs()) if (ImGui::Selectable(attachJobName(j.c_str()), a.job == j)) { a.job = j; editedAny = true; }
        ImGui::EndCombo();
    }
    if (a.job == "adapter") muted("Draw rails (Rail tool) and attachment points (Mount tool) on it: fitted to a gun, they become more places to mount things (a side-rail conversion to Picatinny, say).");
    else if (a.job == "muzzle") {
        muted("It goes on the muzzle: make its mount a Muzzle thread (or your own kind), meeting it with its back end, and put that point on your guns' muzzles.");
        static const char* kinds[] = {"brake", "compensator", "suppressor", "flashhider"};
        static const char* names[] = {"Brake", "Compensator", "Suppressor", "Flash hider"};
        static const char* tips[] = {"Throws the gas sideways and back: less kick.", "Throws the gas up: the muzzle climbs less.",
                                     "Much quieter, no flash, and NPCs only hear it from close by.", "A much smaller flash."};
        for (int k = 0; k < 4; k++) {
            if (k) ImGui::SameLine(0, 2 * S());
            if (accentButton(names[k], a.muzzleKind == kinds[k])) { a.muzzleKind = kinds[k]; editedAny = true; }
            if (tipHover()) ImGui::SetTooltip("%s", tips[k]);
        }
    }
    else if (a.job == "grip") muted("A grip steadies your aim: the gun sways less when you aim.");
    else if (a.job == "stock") muted("A stock or brace puts a one-handed gun in the shoulder: steadier, and it kicks less.");
    else if (a.job == "other") muted("Its weight still counts once it's on a gun.");
    else if (a.job == "magazine") muted("Goes in a gun's magazine well in place of its own magazine (fitted on the test bench or from a crate): its top round where the gun's was. Make one from a gun's Magazine tab (Make an extended magazine), then reshape it here; it has to take the gun's round and lie at the same angle.");
    else if (a.job == "tripod") muted("A tripod isn't fitted to a gun: it stands in the world where it's put. Take it from a weapon crate, "
                                      "an attachment crate or the gun spawner (or place it in the Level editor); on the range %s sets it down where you face "
                                      "and %s at it puts the gun in your hands on it. It swivels 60 degrees either way with almost no sway or kick.\n"
                                      "Its mount spot is the head the gun sits on; its feet are its lowest point as drawn. "
                                      "A gun sits on it by a Tripod mount point if it has one, else under its balance point.",
                                      keyName(keyOf(Act::Deploy)), keyName(keyOf(Act::Use)));
    else if (a.job == "bipod") muted("Legs down (on the range: Alt, then its button), aim with its feet near something to rest on (a bench, a wall, the floor when you're prone): the gun hardly sways and kicks less.\nIts feet are its lowest point as drawn: draw the legs down.");
    else if (a.job == "bayonet") {
        muted("V stabs on the range. The blade's point is its front end; it reaches as far as it sticks out past the muzzle.");
        pNum("Stab damage", a.stab, 1, a.stab > 0 ? "%.0f" : "from its length", "What a stab does to an NPC (they have 100 health; weak spots and armour count as for bullets).\n0: worked out from how far the blade sticks out.");
        a.stab = std::clamp(a.stab, 0.0, 1000.0);
    }
    else if (a.job == "light" || a.job == "laser") {
        bool light = a.job == "light";
        muted(light ? "Shines along its beam line, out of its front end. T switches it on and off on the range (or Alt, then its button)."
                    : "A dot where its line meets something. T switches it on and off on the range (or Alt, then its button).");
        if (light) {
            pNum("Beam width", a.beamDeg, 0.5, "%.1f deg", "How wide the beam opens, edge to edge: a narrow throw or a wide flood.");
            a.beamDeg = std::clamp(a.beamDeg, 1.0, 120.0);
            pNum("Brightness", a.lumens, 25, "%.0f lm", "Brighter lights reach farther.");
            a.lumens = std::clamp(a.lumens, 10.0, 10000.0);
        }
        unsigned c = beamColorOf(a);
        float col[3] = {((c >> 24) & 255) / 255.f, ((c >> 16) & 255) / 255.f, ((c >> 8) & 255) / 255.f};
        prop("Colour", light ? "The light's colour." : "Red, green, or anything (infrared would need night vision, not in the game yet).");
        if (ImGui::ColorEdit3("##beamc", col, ImGuiColorEditFlags_NoInputs)) {
            a.beamColor = ((unsigned)(col[0] * 255) << 24) | ((unsigned)(col[1] * 255) << 16) | ((unsigned)(col[2] * 255) << 8) | 255u;
        }
        if (ImGui::IsItemDeactivatedAfterEdit()) editedAny = true;
        if (!light) {
            ImGui::SameLine(0, 4 * S());
            if (ImGui::SmallButton("Red")) { a.beamColor = 0xFF2A1EFFu; editedAny = true; }
            ImGui::SameLine(0, 2 * S());
            if (ImGui::SmallButton("Green")) { a.beamColor = 0x30FF50FFu; editedAny = true; }
        }
    }
    headingBar("How it mounts");
    bool pic = a.mount == "Picatinny";
    if (accentButton("Picatinny clamp", pic)) { a.mount = "Picatinny"; editedAny = true; }
    ImGui::SameLine(0, 2 * S());
    if (accentButton("An attachment point", !pic)) { if (pic) a.mount = "Warsaw Pact side rail"; editedAny = true; }
    if (pic) {
        pNumU("Clamp length", a.clamp, 1, Q::Length, -1, "How much rail it takes: nothing else can clamp on that stretch.");
        a.clamp = std::clamp(a.clamp, 3.0, 600.0);
        ImGui::TextDisabled("Takes about %d slots of a rail.", std::max(1, (int)std::lround(a.clamp / mounts::SLOT_PITCH)));
    } else {
        prop("Kind", "It fits attachment points of this kind on a gun (named in the gun designer's Mount tool).");
        char tb[64]; std::snprintf(tb, sizeof tb, "%s", a.mount.c_str());
        ImGui::SetNextItemWidth(-28 * S());
        if (ImGui::InputText("##amount", tb, sizeof tb)) a.mount = tb;
        if (ImGui::IsItemDeactivatedAfterEdit()) editedAny = true;
        ImGui::SameLine(0, 2 * S());
        if (ImGui::BeginCombo("##amounts", nullptr, ImGuiComboFlags_NoPreview)) {
            for (auto& t : mounts::commonMountTypes()) if (ImGui::Selectable(t.c_str(), a.mount == t)) { a.mount = t; editedAny = true; }
            ImGui::EndCombo();
        }
    }
    {   // which side meets the mount
        static const char* faces[] = {"under", "top", "rear", "front"};
        static const char* names[] = {"Its underside (sits on top of a rail)", "Its top (hangs under a rail, like a grip)",
                                      "Its back end (onto a muzzle)", "Its front end"};
        int fi = 0; for (int k = 0; k < 4; k++) if (a.face == faces[k]) fi = k;
        prop("Meets it with", "Which side of it goes against the rail or the point. It's turned on the gun so that side faces the mount.");
        ImGui::SetNextItemWidth(-1);
        if (ImGui::Combo("##aface", &fi, names, 4)) { a.face = faces[fi]; a.atSet = false; editedAny = true; }
    }
    static const char* spotName[] = {"the middle of its underside", "the middle of its top", "the middle of its back end", "the middle of its front end"};
    int sfi = a.face == "top" ? 1 : a.face == "rear" ? 2 : a.face == "front" ? 3 : 0;
    ImGui::TextDisabled(a.atSet ? "Where it meets the mount (set by hand):" : "Where it meets the mount: %s.", spotName[sfi]);
    double ay = -a.at.y;
    bool mv = pNumU("X##att", a.at.x, 0.5, Q::Length, -1, "+ toward the front.", SIGNED);
    if (pNumU("Y##att", ay, 0.5, Q::Length, -1, "+ up.", SIGNED)) { a.at.y = -ay; mv = true; }
    mv |= pNumU("Z##att", a.atZ, 0.5, Q::Length, -1, "Across: + toward the right side.", SIGNED);
    if (mv) a.atSet = true;
    if (a.atSet && ImGui::SmallButton(TextFormat("Back to %s", spotName[sfi]))) { a.atSet = false; editedAny = true; }
    if (a.job == "optic") {
        auto& op = a.optic;
        headingBar("The sight");
        bool refl = op.kind == "reflex";
        if (accentButton("Reflex sight", refl)) { if (!refl) { op.kind = "reflex"; op.mag = 1; op.magMax = 0; op.reticle = defaultReticle("reflex"); } editedAny = true; }
        if (tipHover()) ImGui::SetTooltip("A lit dot on a window: no magnification, your eye can be anywhere behind it.");
        ImGui::SameLine(0, 2 * S());
        if (accentButton("Scope", !refl)) { if (refl) { op.kind = "scope"; op.mag = 4; op.reticle = defaultReticle("scope"); } editedAny = true; }
        if (tipHover()) ImGui::SetTooltip("Magnified, in a tube: your eye has to sit at the right distance behind it (eye relief).");
        if (!refl) {
            pNum("Magnification", op.mag, 0.25, "%.2fx", "How much bigger things look through it.");
            op.mag = std::clamp(op.mag, 1.0, 60.0);
            bool var = op.magMax > op.mag;
            if (pCheck("Variable##mag", var, "It zooms, from its magnification up to a highest one.")) op.magMax = var ? op.mag * 3 : 0;
            if (op.magMax > op.mag || var) { pNum("Up to", op.magMax, 0.25, "%.2fx"); op.magMax = std::clamp(op.magMax, op.mag + 0.25, 60.0); }
            pNumU("Eye relief", op.eyeRelief, 2, Q::Length, -1, "How far behind the rear lens your eye has to be to see the whole picture.\nWhere the scope sits on the rail decides if that works for the gun's hold.");
            pNumU("Front lens", op.objective, 1, Q::Length, -1, "The objective's diameter: bigger is brighter and heavier.");
            pCheck("Grows with zoom", op.ffp, "First focal plane: the reticle's marks stay true at every magnification.\nOff (second focal plane): it stays the same size; its marks are true only at the highest.");
        }
        ImGui::TextDisabled(op.lensSet ? "Its sight line (set by hand):" : "Its sight line: through its longest part, end to end.");
        double ry = -op.rear.y, fy = -op.front.y;
        bool lm = pNumU("Rear X##lens", op.rear.x, 0.5, Q::Length, -1, nullptr, SIGNED);
        if (pNumU("Rear Y##lens", ry, 0.5, Q::Length, -1, "+ up.", SIGNED)) { op.rear.y = -ry; lm = true; }
        lm |= pNumU("Front X##lens", op.front.x, 0.5, Q::Length, -1, nullptr, SIGNED);
        if (pNumU("Front Y##lens", fy, 0.5, Q::Length, -1, "+ up.", SIGNED)) { op.front.y = -fy; lm = true; }
        if (lm) op.lensSet = true;
        if (op.lensSet && ImGui::SmallButton("Back to its ends")) { op.lensSet = false; editedAny = true; }
        muted("On a gun, aiming puts your eye on this line (behind it by the eye relief), whatever the gun's pose says.");
        headingBar("Reticle");
        reticleEditor(op);
    }
    if (a.job == "light" || a.job == "laser") {
        auto& op = a.optic;
        headingBar("Its beam line");
        ImGui::TextDisabled(op.lensSet ? "Set by hand:" : "Through its longest part, end to end (it comes out of the front).");
        double ry = -op.rear.y, fy = -op.front.y;
        bool lm = pNumU("Back X##beam", op.rear.x, 0.5, Q::Length, -1, nullptr, SIGNED);
        if (pNumU("Back Y##beam", ry, 0.5, Q::Length, -1, "+ up.", SIGNED)) { op.rear.y = -ry; lm = true; }
        lm |= pNumU("Front X##beam", op.front.x, 0.5, Q::Length, -1, "Where it comes out.", SIGNED);
        if (pNumU("Front Y##beam", fy, 0.5, Q::Length, -1, "+ up.", SIGNED)) { op.front.y = -fy; lm = true; }
        if (lm) op.lensSet = true;
        if (op.lensSet && ImGui::SmallButton("Back to its ends##beam")) { op.lensSet = false; editedAny = true; }
    }
}

static void magazineTab();
static void boltTab();
static void feedHelpRow();
// (0.10.14, the owner's: "drop downs for the bolt/breech pieces and have the cartridge listed next to them") a
// chamber's row: what closes its breech (bolts and breech parts first, each with the cartridges it closes already), and
// its cartridge beside it
static bool breechPick(const char* id, std::string& part, float w) {
    auto& D = A.design;
    bool ch = false;
    ImGui::SetNextItemWidth(w);
    std::string cur = part.empty() ? std::string("Pick what closes it") : bname(part);
    if (ImGui::BeginCombo(id, cur.c_str())) {
        for (int pass = 0; pass < 2; pass++) {
            bool any = false;
            for (auto& b : D.bodies) {
                if (b.magazine || b.barrel.on) continue;
                std::vector<std::string> cs = cartsClosedBy(D, b.id);
                bool first = b.bolt || !cs.empty();
                if (first != (pass == 0)) continue;
                if (pass == 1 && !any) { ImGui::Separator(); any = true; }
                if (ImGui::Selectable((b.name + "##bp" + b.id).c_str(), part == b.id)) { part = b.id; ch = true; }
                std::string more;
                for (auto& c : cs) if (b.name.find(c) == std::string::npos) more += (more.empty() ? "" : ", ") + c;
                if (!more.empty()) { ImGui::SameLine(); ImGui::TextDisabled("%s", more.c_str()); }
            }
        }
        ImGui::EndCombo();
    }
    if (ch) editedAny = true;
    return ch;
}
static bool cartPick(const char* id, Cartridge& c, float w, bool* own = nullptr, const Cartridge* first = nullptr) {
    bool ch = false;
    ImGui::SetNextItemWidth(w);
    std::string cur = own && !*own && first ? "= " + first->name : c.name;
    if (ImGui::BeginCombo(id, cur.c_str())) {
        if (own && first) {
            if (ImGui::Selectable(("The same as the first (" + first->name + ")").c_str(), !*own)) { *own = false; ch = true; }
            ImGui::Separator();
        }
        auto pick = [&](const Cartridge& p, const char* tag) {
            if (ImGui::Selectable((p.name + tag).c_str(), (!own || *own) && c.name == p.name)) { c = p; if (own) *own = true; ch = true; }
        };
        for (auto& p : cartridgePresets()) pick(p, "##cp");
        if (!A.userCarts.empty()) ImGui::Separator();
        for (auto& p : A.userCarts) pick(p, "##cu");
        ImGui::EndCombo();
    }
    if (tipHover()) ImGui::SetTooltip("The cartridge this chamber is cut for. Each chamber can take its own (a rifle over a shotgun,\na pistol with a shotgun barrel under it); a magazine feeds the first chamber.");
    if (ch) editedAny = true;
    return ch;
}
// captions over a full-width row of two dropdowns (the breech part, then its cartridge)
static float twoCaptions(const char* a, const char* b, const char* tip) {
    float w = ImGui::GetContentRegionAvail().x, sp = ImGui::GetStyle().ItemSpacing.x, x0 = ImGui::GetCursorPosX();
    ImGui::TextDisabled("%s", a);
    if (tip && tipHover()) ImGui::SetTooltip("%s", tip);
    ImGui::SameLine(x0 + w * 0.55f + sp / 2);
    ImGui::TextDisabled("%s", b);
    return w * 0.55f - sp / 2;
}
// the first chamber's cartridge changed: barrels and fitted magazines follow
static void firstCartridge(const Cartridge& c) {
    auto& D = A.design;
    auto& br = D.breech;
    br.cart = c; br.cartImpulse = true; applyCartridge(br);
    for (auto& b : D.bodies) if (b.barrel.on) { BarrelDef before = b.barrel; if (!b.barrel.muzzle()) { b.barrel.cart = c; refitBarrel(b, before); } break; }   // (with barrels: the first one's)
    for (size_t i = 0; i < D.bodies.size(); i++) if (D.bodies[i].magazine && D.bodies[i].gen.on) generateMagazine(D, (int)i);
    editedAny = true;
}
static void firingTab() {
    auto& D = A.design;
    auto& br = D.breech;
    {   // (0.9.28) a gun too heavy or long for the shoulder: it has to be fired from a tripod
        double kg = 0, mm = 0;
        if (!D.energy.on && needsTripod(D, &kg, &mm))
            ImGui::TextColored(ImVec4{1.f, 0.7f, 0.35f, 1.f}, "Needs a tripod: %.1f kg, %.0f mm (over %.0f kg or %.0f mm can't be fired from the shoulder).", kg, mm, TRIPOD_KG, TRIPOD_MM);
    }
    if (br.on && !D.attach.on && !careerNoEnergy()) {   // (0.9.24) a blaster on a real gun: a copy as an energy weapon, the gun left as it is
        if (ImGui::Button(ICON_FA_BOLT "  Make an energy weapon from this gun", {-1, 0})) {
            loadDesign(energyFromGun(D), "Made into an energy weapon: the same parts, shots along its bore, its magazine the battery. Your gun is unchanged; this is a new blueprint (Energy weapons folder).");
            A.saveName[0] = 0;
            return;
        }
        if (tipHover()) ImGui::SetTooltip("A copy of this gun as an energy weapon (a blaster built on a real gun): it keeps every part as its looks,\nshoots laser bolts along its bore, and its magazine becomes the battery. Your gun stays as it is.");
    }
    if (!br.on) {
        muted("No firing system yet. Add one, then click where the cartridge head sits against the breech.");
        bool addHit = ImGui::Button("Add a firing system", {-1, 0});
        tutAnchor("firing:add");
        if (addHit) {
            br = BreechDef(); br.on = true;
            for (auto& b : D.bodies) { if (!b.fixed && br.breech.empty()) br.breech = b.id; if (b.fixed && br.chamber == "world") br.chamber = b.id; }
            commit(); A.tool = Tool::Face;
        }
        return;
    }
    bool hasWell = std::any_of(D.joints.begin(), D.joints.end(), [](const JointDef& j) { return j.type == "magwell"; });
    const bool barrels = barrelCount(D) > 0;
    if (barrels && section("Barrels", true)) {  // drawn with the Barrel tool: chambers and muzzles come from them
        muted("Each barrel has its chamber and muzzle built in, and can take its own cartridge. Pick what closes each one's breech.");
        int k = 0;
        for (size_t bi = 0; bi < D.bodies.size(); bi++) {
            BodyDef& b = D.bodies[bi];
            if (!b.barrel.on) continue;
            ImGui::PushID(k);
            ImGui::PushFont(gFontBold, 15.0f); ImGui::Text("%s", b.name.c_str()); ImGui::PopFont();
            ImGui::SameLine(); ImGui::TextDisabled("%s", barrelKindName(barrelKindOf(b.barrel)));
            if (ImGui::IsItemClicked()) { A.sel = {1, (int)bi, -1}; A.selVs.clear(); }
            bool ml = b.barrel.muzzle();
            if (k == 0 || k - 1 < (int)br.more.size()) {
                std::string& part = k == 0 ? br.breech : br.more[k - 1].breech;
                if (ml) { prop("Closed by"); muted("Its own breech plug (loaded from the muzzle)."); }
                else {
                    float w1 = twoCaptions("Closed by", "Cartridge", "What closes this barrel's breech, and the cartridge its chamber is cut for.");
                    if (breechPick("##brk", part, w1)) commit();
                    ImGui::SameLine();
                    BarrelDef before = b.barrel;
                    if (cartPick("##bcart", b.barrel.cart, -1)) {
                        refitBarrel(b, before);
                        if (k == 0) firstCartridge(b.barrel.cart);
                    }
                    if (part.empty()) warn("Pick the part that closes this breech.");
                }
                if (k > 0) pCheck("Loaded at the start", br.more[k - 1].loaded);
            }
            ImGui::PopID();
            k++;
        }
        if (br.more.size() > 0) {
            int fo = br.fireOrder == "together" ? 1 : 0;
            prop("Fires", "In turn: each pull fires the next loaded barrel.\nAll at once: every loaded barrel goes off together (a volley). The recoil adds up.");
            if (ImGui::Combo("##fireorder", &fo, "One per pull, in turn\0All at once\0")) { br.fireOrder = fo ? "together" : "turn"; editedAny = true; }
        }
    }
    if (!barrels && !br.hasFace) warn("Click where the cartridge head sits against the breech to finish setting it up.");
    if (!barrels && section("Breech and barrel", true)) {
        muted("Tip: the Barrel tool (on the left) draws a barrel with its chamber, bore and muzzle built in.");
        {
            float w1 = twoCaptions("Closed by (the breech)", "Cartridge", "The bolt or slide: the part whose face holds the cartridge, and the cartridge beside it.");
            breechPick("##brk0", br.breech, w1);
            ImGui::SameLine();
            Cartridge c = br.cart;
            if (cartPick("##cart0", c, -1)) firstCartridge(c);
        }
        pBody("Chamber", br.chamber, true);
        tutAnchor("firing:chamber");
        if (tipHover()) ImGui::SetTooltip("The barrel, or whatever holds the chamber.");
        float w2 = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2;
        if (ImGui::Button("Place breech face", {w2, 0})) { setTool(Tool::Face); A.chamberEdit = -1; }
        tutAnchor("firing:breechface");
        ImGui::SameLine(); if (ImGui::Button("Place muzzle", {w2, 0})) { setTool(Tool::Muzzle); A.chamberEdit = -1; }
        tutAnchor("firing:muzzle");
    }
    if (!barrels && section("Chambers", !br.more.empty())) {
        muted(br.more.empty() ? "One chamber. Add more for a double, a volley gun, a pepperbox: each gets its own breech face and muzzle."
                              : "Each chamber can take its own cartridge. The magazine, if any, feeds the first.");
        int drop = -1;
        float w2 = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2;
        for (size_t k = 0; k < br.more.size(); k++) {
            auto& c = br.more[k];
            ImGui::PushID((int)k);
            ImGui::PushFont(gFontBold, 15.0f); ImGui::Text("Chamber %d", (int)k + 2); ImGui::PopFont();
            if (c.breech.empty()) c.breech = br.breech;
            {
                float w1 = twoCaptions("Closed by", "Cartridge", "The part whose face closes this chamber (it can be the same as the first chamber's), and its cartridge.");
                breechPick("##brkm", c.breech, w1);
                ImGui::SameLine();
                if (!c.ownCart) c.cart = br.cart;
                cartPick("##cartm", c.cart, -1, &c.ownCart, &br.cart);
            }
            pBody("Chamber##more", c.chamber, true);
            if (ImGui::Button("Place breech face##more", {w2, 0})) { setTool(Tool::Face); A.chamberEdit = (int)k; }
            ImGui::SameLine(); if (ImGui::Button("Place muzzle##more", {w2, 0})) { setTool(Tool::Muzzle); A.chamberEdit = (int)k; }
            pCheck("Loaded at the start##more", c.loaded);
            if (ImGui::Button("Remove this chamber", {-1, 0})) drop = (int)k;
            ImGui::PopID();
        }
        if (drop >= 0) { br.more.erase(br.more.begin() + drop); editedAny = true; }
        if (ImGui::Button("Add a chamber", {-1, 0})) {
            ChamberDef c;
            c.breech = br.breech; c.chamber = br.chamber; c.loaded = br.loaded;
            V2 off{0, br.cart.headDia() + 2};  // just below the last one, to start with: place it where you want it
            const V2 f0 = br.more.empty() ? br.face : br.more.back().face, m0 = br.more.empty() ? br.muzzle : br.more.back().muzzle;
            c.face = {f0.x + off.x, f0.y + off.y};
            c.hasMuzzle = br.hasMuzzle; c.muzzle = {m0.x + off.x, m0.y + off.y};
            br.more.push_back(c);
            A.chamberEdit = (int)br.more.size() - 1;
            setTool(Tool::Face);
            editedAny = true;
            toast("Click where the new chamber's cartridge head sits against its breech.");
        }
        if (!br.more.empty()) {
            int fo = br.fireOrder == "together" ? 1 : 0;
            prop("Fires", "In turn: each pull fires the next loaded chamber.\nAll at once: every loaded chamber goes off together (a volley). The recoil adds up.");
            if (ImGui::Combo("##fireorder", &fo, "One per pull, in turn\0All at once\0")) { br.fireOrder = fo ? "together" : "turn"; editedAny = true; }
        }
    }
    if (section("Cartridge", true)) {
        if (barrels) muted("The first barrel's. Each barrel's own is in its panel; a magazine feeds this one.");
        prop("Cartridge");
        float bw = 30 * S();
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - bw - ImGui::GetStyle().ItemSpacing.x);
        if (ImGui::BeginCombo("##cart", br.cart.name.c_str())) {
            auto pick = [&](const Cartridge& c) { firstCartridge(c); };
            for (auto& c : cartridgePresets()) if (ImGui::Selectable(c.name.c_str(), br.cart.name == c.name)) pick(c);
            if (!A.userCarts.empty()) ImGui::Separator();
            for (auto& c : A.userCarts) if (ImGui::Selectable((c.name + "##u").c_str(), br.cart.name == c.name)) pick(c);
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        if (ImGui::Button("...", {bw, 0})) { A.editCart = br.cart; A.showCartDesigner = true; }
        tutAnchor("firing:cartridge");
        if (tipHover()) ImGui::SetTooltip("Open the cartridge designer");
        muted("%s at %s, %s", fmtQ(Q::BulletMass, br.cart.payloadMass()).c_str(), fmtQ(Q::Velocity, br.cart.velocity).c_str(), fmtQ(Q::Energy, br.cart.energy()).c_str());
        if (ImGui::Button("Design it in 3D", {-1, 0})) { A.editCart = br.cart; A.showRound3D = true; }
        tutAnchor("firing:round3d");
        if (tipHover()) ImGui::SetTooltip("The round designer: the round turned in 3D, cut away to show inside, with handles to drag.\nRockets, recoilless rounds, shells with explosive in them, fins and fuzes.");
        {   // (0.10.17) a vent behind the chamber: a recoilless gun, a rocket tube open at the back
            const Cartridge& c = br.cart;
            bool vents = c.kind == "recoilless" || c.rocket() || c.kind == "caseless" || c.kind == "paper";
            if (vents || br.venturi > 0) {
                double bore = c.rocket() ? c.baseDia : c.bulletDia;
                bool open = br.venturi > 0;
                if (pCheck(c.rocket() ? "Open at the back" : "Vent behind the chamber", open,
                           "A hole behind the round for the gas to escape: a recoilless gun's venturi, or a rocket tube left open.\n"
                           "As wide as the bore cancels the recoil. Narrower, it kicks; wider, the shot is slower and the gun is pushed forward.\n"
                           "Whatever's behind it gets the blast, and a wall close behind you throws it back at you.\n"
                           "A brass case seals the breech: the vent does nothing for ordinary rounds.")) {
                    br.venturi = open ? std::max(1.0, bore) : 0; editedAny = true;
                }
                tutAnchor("firing:vent");
                if (br.venturi > 0) {
                    if (pNumU("Vent across", br.venturi, 0.5, Q::Length, 1, "Its narrowest point.")) { br.venturi = std::max(0.5, br.venturi); editedAny = true; }
                    VentShot v = ventShot(c, br.venturi);
                    double full = ventShot(c, 0).push;
                    muted("Recoil %s of %s shut; speed %.0f%%; back-blast %s", fmtQ(Q::Impulse, v.push).c_str(), fmtQ(Q::Impulse, full).c_str(), v.velK * 100, fmtQ(Q::Energy, v.blastJ).c_str());
                }
                if (br.cartImpulse) applyCartridge(br);
            }
        }
        pCheck("Recoil from it", br.cartImpulse, "Works the recoil impulse out from the bullet and powder gas.");
        if (br.cartImpulse) applyCartridge(br);
        else pNumU("Recoil impulse", br.impulse, 0.1, Q::Impulse);
        if (CFG.stats != StatsDetail::Minimal) { pNum("Pressure time", br.dur, 0.1, "%.2f ms", "How long the chamber pressure pushes on the breech."); br.dur = std::max(0.05, br.dur); }
    }
    if (tutAnchorAfter(section("Sights", false), "firing:sights")) {
        // (0.9.41, the owner's: "a sight line setting with an offset, so guns can have offset sights (the Bren, the Chauchat)")
        auto& sg = D.sights;
        bool on = sg.on;
        if (ImGui::Checkbox("Aim along a sight line", &on)) {
            if (on) autoSights(D); else sg.on = false;
            A.nextLabel = on ? "Sights" : "No sights";
            editedAny = true;
        }
        if (tipHover()) ImGui::SetTooltip("The line you aim along, from the rear sight to the front sight's tip. Aiming puts your eye on it,\n"
                                          "and the gun is sighted in so the bullets meet it. Drag its two green dots in the view.\n"
                                          "Off: you look just over the top of the gun, as before.");
        if (sg.on) {
            muted("Drag the green dots in the side view onto your sights, or type them here.");
            double v[4] = {sg.rear.x, sg.rear.y, sg.front.x, sg.front.y};
            if (pNumU("Rear sight along", v[0], 0.5, Q::Length, -1, "How far along the gun the rear sight is.", -1e9)) sg.rear.x = v[0];
            if (pNumU("Rear sight height", v[1], 0.25, Q::Length, -1, "The rear sight's notch or aperture (y is down: smaller is higher).", -1e9)) sg.rear.y = v[1];
            if (pNumU("Front sight along", v[2], 0.5, Q::Length, -1, "How far along the gun the front sight is.", -1e9)) sg.front.x = v[2];
            if (pNumU("Front sight height", v[3], 0.25, Q::Length, -1, "The front post's tip (y is down: smaller is higher).", -1e9)) sg.front.y = v[3];
            double z = sg.z;
            if (pNumU("Off to the side", z, 0.5, Q::Length, -1, "Sights set off the gun's middle, across it: minus is the left side, plus the right.\n"
                                                              "A Bren's or a Chauchat's sights sit off to the left of the magazine on top.", -1e9)) sg.z = z;
            float w3 = (ImGui::GetContentRegionAvail().x - 2 * ImGui::GetStyle().ItemSpacing.x) / 3;
            double half = 0;   // (half the gun's width at the rear sight, to put them just off its side)
            for (auto& b : D.bodies) {
                if (b.magazine) continue;
                double x0 = 1e9, x1 = -1e9;
                for (auto& p : b.pts) { x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); }
                if (sg.rear.x >= x0 && sg.rear.x <= x1) half = std::max(half, std::fabs(b.z) + b.thick / 2);
            }
            if (ImGui::Button("Left side", {w3, 0})) { sg.z = -std::round(half + 12); editedAny = true; }
            if (tipHover()) ImGui::SetTooltip("Off to the left, clear of the gun's side (as a Bren's).");
            ImGui::SameLine(); if (ImGui::Button("Middle", {w3, 0})) { sg.z = 0; editedAny = true; }
            ImGui::SameLine(); if (ImGui::Button("Right side", {w3, 0})) { sg.z = std::round(half + 12); editedAny = true; }
            double zm = sg.zeroM;
            prop("Sighted in at", "The distance the bullets cross the sight line (and for offset sights, come in to it).\n0: 25 m for a gun held in one hand, 100 m in two.");
            ImGui::SetNextItemWidth(-1);
            if (ImGui::DragScalar("##zero", ImGuiDataType_Double, &zm, 1.0f, nullptr, nullptr, zm > 0 ? "%.0f m" : "Usual")) sg.zeroM = std::clamp(zm, 0.0, 1500.0);
            if (ImGui::IsItemDeactivatedAfterEdit()) editedAny = true;
            pCheck("Your eye on the line when aiming", sg.eyeOn, "Aiming (in Pose and on the range) puts your eye on this line; only how far back it is stays\n"
                                                                 "as you posed it. Off: the eye stays where you posed it.");
            if (ImGui::Button("Lay it along the top of the gun", {-1, 0})) { double keepZ = sg.z; autoSights(D); sg.z = keepZ; editedAny = true; }
            if (std::fabs(sg.front.x - sg.rear.x) < 5) warn("The front sight should be in front of the rear sight.");
        }
    }
    if (section("Feeding", true)) {
        const char* modes[] = {"magazine", "internal", "single"};
        int fm = 0;
        for (int i = 0; i < 3; i++) if (br.feedMode == modes[i]) fm = i;
        prop("Feeds from");
        if (ImGui::Combo("##feed", &fm, "Magazine\0Built-in counter (simple)\0Loaded by hand\0")) { br.feedMode = modes[fm]; editedAny = true; }
        tutAnchor("firing:feeding");
        if (fm == 0) {   // (0.10.9, the owner's friend: "Magazine and Feeding should be merged") the magazine itself, here
            (void)hasWell;
            ImGui::Dummy({0, 2 * S()});
            ImGui::SeparatorText("Magazine");
            magazineTab();
        }
        if (fm == 1) { prop("Rounds"); ImGui::DragInt("##rounds", &br.rounds, 0.2f, 0, 1000); markEdit(); }
        if (fm == 2) muted("Loaded by hand: R puts a round straight into the open chamber, and the test works the action for each shot.");
    }
    if (section("Rounds and cases", true)) {
        {   // (0.10.15, the owner's: "a just-feed mode for guns that don't have the most realistic magazines")
            int fe = br.physicalFeed ? 0 : 1;
            prop("Feeding", "Realistic: every round and case is a real part: the magazine lips, feed ramp, chamber,\n"
                            "extractor, ejector and port you draw decide whether it feeds and ejects.\n"
                            "Simple: once the action opens far enough, the next round goes straight into the chamber\n"
                            "and the empty case is thrown out. For guns whose magazine or feed path isn't modelled in detail.");
            if (ImGui::Combo("##feedkind", &fe, "Realistic (real rounds)\0Simple (rounds go straight in)\0")) { br.physicalFeed = fe == 0; editedAny = true; }
        }
        tutAnchor("firing:physical");
        if (!br.physicalFeed) pNumU("Feeds when open", br.feed, 1, Q::Length);
        if (br.physicalFeed) {
            int ex = br.extractor == "top" ? 1 : br.extractor == "bottom" ? 2 : 0;
            prop("Extractor", "Which edge of the case rim the extractor claw grips as the breech draws it out.\n"
                              "The ejector has to hit the case on the other edge to flick it off the claw.\n"
                              "Automatic: the edge away from the magazine (the top, unless the magazine is on top).");
            if (ImGui::Combo("##extr", &ex, "Automatic\0Top\0Bottom\0")) { br.extractor = ex == 1 ? "top" : ex == 2 ? "bottom" : "auto"; editedAny = true; }
        }
        feedHelpRow();
        pCheck("Starts loaded", br.loaded, "Begin each test with a round in the chamber.");
    }
    {   // (0.10.15, the owner's: "why is the Bolt tab still separate from the Operation tab?")
        bool anyBolt = false;
        for (auto& b : D.bodies) if (!b.fixed && !b.magazine && (b.rollOn || b.bolt || (br.on && br.breech == b.id))) anyBolt = true;
        if (gOpenBolt) { ImGui::SetNextItemOpen(true); }
        if (section("Bolt", anyBolt)) {
            if (gOpenBolt) { ImGui::SetScrollHereY(0.0f); gOpenBolt = false; }
            boltTab();
        }
        gOpenBolt = false;
    }
    if (tutAnchorAfter(section("Bolt catch", br.holdOpen), "firing:boltcatch")) {
        pCheck("Holds open when empty", br.holdOpen, "A built-in bolt catch: once the magazine is empty, the bolt or slide is caught open on its way back.\n"
                                                    "Let it go with the slide release, by pulling it back a little and letting go, or (if ticked below) by a loaded magazine going in.\n"
                                                    "Or draw your own catch: a part pressed by \"The empty magazine's follower\" (Controls).");
        if (br.holdOpen) {
            pNumU("Catches at", br.holdAt, 0.5, Q::Length, 1, "How far open it's held. 0: just far enough back to load the next round.\n"
                                                             "Or drag the blue \"Holds open here\" dot along the bolt's way in the view.");
            br.holdAt = std::max(0.0, br.holdAt);
            {   // can the bolt get that far? its track's length (or a slide's travel isn't known: say nothing)
                double travel = -1;
                for (auto& j : D.joints)
                    if (j.type == "track" && j.a == br.breech && j.path.size() >= 2) {
                        double lo = 1e9, hi = -1e9;
                        for (auto& q : j.path) { lo = std::min(lo, q.x); hi = std::max(hi, q.x); }
                        travel = hi - lo;
                    }
                if (travel > 0 && sim::holdPoint(br) > travel + 0.1)
                    ImGui::TextColored(ImVec4{1.f, 0.62f, 0.3f, 1.f}, "That's past the end of its track (%s): it never comes back that far, so it's never caught.", fmtQ(Q::Length, travel).c_str());
            }
            pCheck("A loaded magazine lets it go", br.holdReleaseMag, "Seating a magazine with rounds in it sends the bolt home (an auto-forward catch).");
            muted(TextFormat("Slide release: %s on the bench and the range.", keyName(keyOf(Act::SlideRelease))));
        }
    }
    if (section("Revolving cylinder", br.cylinder.on)) {
        pCheck("Revolving cylinder", br.cylinder.on, "The chamber part is a cylinder holding several rounds round its long middle line (draw it as a Round part).\n"
                                                     "It turns one chamber at a time, bringing the next round in line with the barrel.\n"
                                                     "Only the chamber in line fires; the others wait out of the side view (they don't collide).\n"
                                                     "Reloading (R) swings it out: the fired cases are dumped and every chamber filled.");
        if (br.cylinder.on) {
            prop("Chambers");
            if (ImGui::DragInt("##cylN", &br.cylinder.chambers, 0.05f, 2, 12)) { br.cylinder.chambers = std::clamp(br.cylinder.chambers, 2, 12); editedAny = true; }
            prop("Turned by", "What turns it one chamber.\nEvery trigger pull: double action, the pull turns it and then fires.\n"
                              "A part: a hammer or trigger you drew turns it each time it has moved far enough, and is ready again once it comes back.");
            if (ImGui::BeginCombo("##cylBy", br.cylinder.indexBy.empty() ? "Every trigger pull" : bname(br.cylinder.indexBy).c_str())) {
                if (ImGui::Selectable("Every trigger pull", br.cylinder.indexBy.empty())) { br.cylinder.indexBy.clear(); editedAny = true; }
                for (auto& o : D.bodies) if (!o.fixed && !o.magazine && ImGui::Selectable((o.name + "##cy" + o.id).c_str(), br.cylinder.indexBy == o.id)) { br.cylinder.indexBy = o.id; editedAny = true; }
                ImGui::EndCombo();
            }
            if (!br.cylinder.indexBy.empty()) {
                pNum("Its stroke", br.cylinder.stroke, 0.5, "%.1f", "How far it moves to turn the cylinder one chamber: degrees if it swings on a pin, mm if it slides.\n0: 20 degrees, or 5 mm.");
                br.cylinder.stroke = std::max(0.0, br.cylinder.stroke);
            } else if (br.ignition == "button" && !br.doubleAction) warn("Turned by the trigger pull: tick Double action (Fire control) so the pull fires it too.");
            int ci = D.bodyIndex(br.chamber);
            if (ci < 0 || ci >= (int)D.bodies.size()) warn("The chamber part is the cylinder: choose it as the chamber's part.");
            else {
                carve::RoundAxis ax = carve::roundAxis(D.bodies[ci]);
                double t = (br.face.x - ax.o.x) * ax.dir.x + (br.face.y - ax.o.y) * ax.dir.y;
                double r = std::hypot(br.face.x - ax.o.x - ax.dir.x * t, br.face.y - ax.o.y - ax.dir.y * t);
                if (r < 1) warn("The breech face sits on the cylinder's middle line: the chambers go round it, so put the face where the top chamber is.");
                else muted(TextFormat("Chambers %.1f mm from its middle line.", r));
            }
        }
    }
    if (section("Fire control", true)) {
        // Feeding, the bolt and extraction are always real parts. The hammer or striker can be built in or drawn.
        int ig = br.ignition == "striker" ? 1 : 0;
        prop("Hammer / striker", "Built in: no parts to draw. It still has to be cocked by the action, so the bolt or slide\n"
                                 "must open far enough between shots.\nDrawn parts: you design the hammer or striker, sear and disconnector\n"
                                 "yourself, and it fires when your part hits the primer hard enough.");
        bool igHit = ImGui::Combo("##ign", &ig, "Built in\0Drawn parts (advanced)\0");
        tutAnchor("firing:control");
        if (igHit) {
            br.ignition = ig ? "striker" : "button";
            if (!ig && br.cockAt <= 0) br.cockAt = std::min(10.0, std::max(2.0, br.feed * 0.5));
            editedAny = true;
        }
        if (!ig) {
            int hk = br.hammer == "hammer" ? 1 : 0;
            prop("Type", "Only changes the wording on the bench.");
            if (ImGui::Combo("##hk", &hk, "Striker\0Hammer\0")) { br.hammer = hk ? "hammer" : "striker"; editedAny = true; }
            pCheck("Open bolt", br.openBolt, "Fires from an open bolt: the sear holds the bolt (or slide) back, open. The trigger lets it go;\n"
                                             "it runs forward, strips a round, chambers it and fires it as it closes (a firing pin fixed in its face).\n"
                                             "In semi it's caught again on the way back; in full-auto it keeps running while you hold the trigger.\n"
                                             "It has to come back past the sear after each shot, or it stays closed (rack it).");
            if (br.openBolt) {
                pNumU("Sear catches at", br.cockAt, 0.5, Q::Length, 1,
                      "How far open the sear holds the bolt. 0: just far enough back to pick up the next round.\n"
                      "The bolt must come back at least this far after a shot to be caught.");
            } else
            pNumU("Cocks after", br.cockAt, 0.5, Q::Length, 1,
                  "How far the bolt or slide must open to cock it again. The shot is only ready once the action\n"
                  "has cycled at least this far. 0 means it is always cocked.");
            br.cockAt = std::max(0.0, br.cockAt);
            const char* modes[] = {"semi", "auto", "burst"};
            int fm = br.fireMode == "auto" ? 1 : br.fireMode == "burst" ? 2 : 0;
            prop("Fire mode");
            if (ImGui::Combo("##fm", &fm, "Semi-automatic\0Full-auto\0Burst\0")) { br.fireMode = modes[fm]; br.autoFire = fm == 1; editedAny = true; }
            if (fm == 2) {
                double b = br.burst;
                if (pNum("Shots per burst", b, 1, "%.0f")) br.burst = std::clamp((int)std::lround(b), 2, 10);
            }
            if (!br.openBolt)
            pCheck("Double action", br.doubleAction, "Pulling the trigger cocks and drops it, so it also fires when it wasn't cocked\n"
                                                     "(revolvers, double-action pistols).");
            if (!br.openBolt) pNum("Lock time", br.lockTime, 0.1, "%.1f ms", "Time from the trigger breaking to the shot, while the hammer or striker falls.");
            br.lockTime = std::max(0.0, br.lockTime);
        } else {
            prop("Hits the primer");
            if (ImGui::BeginCombo("##str", br.striker.empty() ? "Choose..." : bname(br.striker).c_str())) {
                for (auto& o : D.bodies) if (ImGui::Selectable((o.name + "##s" + o.id).c_str(), br.striker == o.id)) { br.striker = o.id; editedAny = true; }
                ImGui::EndCombo();
            }
            if (br.striker.empty()) warn("Choose the striker or firing pin part.");
            pNumU("Needs speed", br.igniteSpeed, 0.1, Q::Velocity, 1, "The tip must reach the primer at least this fast.");
            if (ImGui::Button("Place the tip", {-1, 0})) A.tool = Tool::StrikerTip;
            muted("Semi or full-auto is up to your parts: the sear, disconnector and trigger you draw. For an open bolt, draw a sear that holds the bolt back and a firing pin welded into the bolt face: it fires as the bolt slams home.");
        }
    }
    if (section("Gas", !br.gas.empty())) {
        muted("A port drilled into the bore lets gas out behind the bullet to push a part you drew: a short-stroke tappet, "
              "a long-stroke piston welded to the carrier, or the carrier itself (direct impingement). It pushes until the "
              "piston has moved its stroke and the gas escapes. Give the piston a spring to bring it back.");
        int remove = -1;
        for (size_t gi = 0; gi < br.gas.size(); gi++) {
            GasPortDef& g = br.gas[gi];
            ImGui::PushID((int)gi);
            heading(br.gas.size() > 1 ? ("Gas port " + std::to_string(gi + 1)).c_str() : "Gas port");
            if (!br.more.empty()) {
                int ch = g.chamber;
                prop("Bore");
                std::string cur = ch == 0 ? "1 (the first)" : std::to_string(ch + 1);
                if (ImGui::BeginCombo("##gb", cur.c_str())) {
                    for (int k = 0; k <= (int)br.more.size(); k++)
                        if (ImGui::Selectable(k == 0 ? "1 (the first)" : std::to_string(k + 1).c_str(), ch == k)) { g.chamber = k; editedAny = true; }
                    ImGui::EndCombo();
                }
            }
            int k = std::clamp(g.chamber, 0, (int)br.more.size());
            V2 f = k == 0 ? br.face : br.more[k - 1].face, mz = k == 0 ? br.muzzle : br.more[k - 1].muzzle;
            double L = std::hypot(mz.x - f.x, mz.y - f.y);
            pNumU("Port at", g.at, 1, Q::Length, 0, "How far along the bore from the breech face. Nearer the chamber the gas is hotter and\n"
                                                    "stronger (and comes sooner); nearer the muzzle, weaker. Past the muzzle: nothing.");
            g.at = std::max(0.0, g.at);
            if (L > 1) muted("The bore is %s long.", fmtQ(Q::Length, L, 0).c_str());
            if (L > 1 && g.at > L) warn("The port is past the muzzle: no gas reaches it.");
            pNumU("Port size", g.portDia, 0.1, Q::Length, 1, "The hole's diameter. Bigger lets the gas fill the cylinder faster: a harder push.");
            g.portDia = std::clamp(g.portDia, 0.3, 10.0);
            prop("Pushes", "The part the gas drives: the piston, or the carrier itself.");
            if (ImGui::BeginCombo("##gp", g.piston.empty() ? "Choose..." : bname(g.piston).c_str())) {
                for (auto& o : D.bodies) if (!o.fixed && !o.magazine && ImGui::Selectable((o.name + "##g" + o.id).c_str(), g.piston == o.id)) { g.piston = o.id; editedAny = true; }
                ImGui::EndCombo();
            }
            if (g.piston.empty()) warn("Choose the part the gas pushes.");
            pNumU("Piston size", g.pistonDia, 0.1, Q::Length, 1, "The piston's diameter: the gas pressure on its face is the push. Bigger pushes harder.");
            g.pistonDia = std::clamp(g.pistonDia, 2.0, 60.0);
            pNumU("Gas stroke", g.stroke, 0.5, Q::Length, 1, "How far the piston moves before the gas gets past it and escapes. Longer: a longer push.");
            g.stroke = std::clamp(g.stroke, 0.5, 300.0);
            pNum("Push angle", g.dir, 1, "%.0f\xc2\xb0", "Which way the gas pushes, turned from straight back along the bore. 0: straight back.");
            if (ImGui::IsItemDeactivatedAfterEdit()) editedAny = true;
            if (ImGui::Button("Remove this port", {-1, 0})) remove = (int)gi;
            ImGui::PopID();
        }
        if (remove >= 0) { br.gas.erase(br.gas.begin() + remove); editedAny = true; }
        if (ImGui::Button("Add a gas port", {-1, 0})) {
            GasPortDef g;
            double L = br.hasMuzzle ? std::hypot(br.muzzle.x - br.face.x, br.muzzle.y - br.face.y) : 200;
            g.at = std::round(L * 0.6);
            br.gas.push_back(g);
            editedAny = true;
        }
        tutAnchor("firing:gas");
    }
    if (section("Made for NPCs", D.npcGun.on)) {
        auto& g = D.npcGun;
        if (pCheck("NPC gun", g.on, "For NPCs to carry, like the simple guns enemies carry in some games.\n"
                                    "It never needs reloading and never runs out, isn't worked part by part, and isn't animated:\n"
                                    "it just fires its cartridge's bullet this fast and this wide. Players can't take one.")) editedAny = true;
        if (g.on) {
            pNum("Rate of fire", g.rpm, 10, "%.0f a minute", "How fast it fires while the NPC holds the trigger."); g.rpm = std::clamp(g.rpm, 1.0, 3000.0);
            if (ImGui::IsItemDeactivatedAfterEdit()) editedAny = true;
            double b = g.burst;
            if (pNum("Shots per pull", b, 1, "%.0f", "1: single shots. More: bursts.")) g.burst = std::clamp((int)std::lround(b), 1, 50);
            if (ImGui::IsItemDeactivatedAfterEdit()) editedAny = true;
            pNum("Spread", g.spread, 0.1, "%.1f\xc2\xb0", "How wide its shots go. NPC guns are meant to be a bit bad: about 2 for a rifle, 5 for a cheap SMG.");
            g.spread = std::clamp(g.spread, 0.0, 45.0);
            if (ImGui::IsItemDeactivatedAfterEdit()) editedAny = true;
            pNum("Damage to you", g.damage, 1, g.damage > 0 ? "%.0f a hit" : "from its bullet", "How much of your 100 health a hit takes.\n"
                 "0: worked out from its cartridge's bullet (about 8 for a 9 mm, 30 for an intermediate rifle round, 55 for a full-power one).");
            g.damage = std::clamp(g.damage, 0.0, 1000.0);
            if (ImGui::IsItemDeactivatedAfterEdit()) editedAny = true;
            muted("Give it to an NPC in the NPC editor (In a fight > With a gun). The parts you drew are just its look.");
        } else muted("Off: a normal gun, for players.");
    }
    ImGui::Dummy({0, 6 * S()});
    if (dangerButton("Remove firing system", {-1, 0})) { br.on = false; commit(); }
}

// ---------------------------------------------------------------- file
// ---------------------------------------------------------------- files (in the top bar)
// The blueprint browser: your saved guns and the examples, with Open, Rename and Delete.
namespace {
struct BpInfo { std::string file, name, cart, held; int parts = 0; bool ok = false; std::string err, when; };
BpInfo readBlueprint(const fs::path& f) {
    BpInfo i; i.file = f.string();
    std::ifstream in(f); std::stringstream ss; ss << in.rdbuf();
    Design d;
    i.ok = designFromJson(ss.str(), d, &i.err);
    if (i.ok) {
        i.name = d.name; i.parts = (int)d.bodies.size();
        i.cart = d.breech.on ? d.breech.cart.name : "";
        i.held = heldWith(d);
    }
    std::error_code ec;
    auto t = fs::last_write_time(f, ec);
    if (!ec) {
        auto sys = std::chrono::time_point_cast<std::chrono::system_clock::duration>(t - fs::file_time_type::clock::now() + std::chrono::system_clock::now());
        std::time_t tt = std::chrono::system_clock::to_time_t(sys);
        char b[64]; std::strftime(b, sizeof b, "%d %b %Y, %H:%M", std::localtime(&tt));
        i.when = b;
    }
    return i;
}
void openFile(const fs::path& f) {
    std::ifstream in(f); std::stringstream ss; ss << in.rdbuf();
    Design nd; std::string err;
    std::string n = f.stem().string();
    if (designFromJson(ss.str(), nd, &err)) {
        // (0.9.28, the owner's) a Neon career works on energy weapons only, the gunsmith's on real guns only
        if (careerNoEnergy() && nd.energy.on) { toast(n + " is an energy weapon: your gunsmith shop doesn't work on those (they're for the Neon career)."); return; }
        if (careerNoGuns() && !nd.energy.on && !nd.attach.on) { toast(n + " is a real gun: your Neon shop only works on energy weapons."); return; }
        std::string vn = blueprintVersionNote(nd);
        loadDesign(nd, vn.empty() ? "Opened " + n + ". Undo brings back what you had." : vn);
        std::snprintf(A.saveName, sizeof A.saveName, "%s", n.c_str());  // Ctrl+S saves back to this file
        A.showOpenWindow = false;
    } else toast("Couldn't read " + n + ": " + err);
}
}  // namespace
static void blueprintWindow() {
    static std::string picked;          // the file picked in the list
    static BpInfo info;
    static char filter[64] = "", renameTo[128] = "";
    static bool renaming = false, focusRename = false;
    float w = std::min(760 * S(), GetScreenWidth() - 40.f), h = std::min(540 * S(), GetScreenHeight() - 60.f);
    ImGui::SetNextWindowPos({GetScreenWidth() / 2.f, GetScreenHeight() / 2.f}, ImGuiCond_Always, {0.5f, 0.5f});
    ImGui::SetNextWindowSize({w, h});
    if (!ImGui::IsPopupOpen("##bpwin")) ImGui::OpenPopup("##bpwin");   // a modal window: on top of everything, the rest dimmed
    if (!ImGui::BeginPopupModal("##bpwin", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings)) return;
    ImGui::PushFont(gFontBold, 20.0f); ImGui::TextUnformatted("Open a blueprint"); ImGui::PopFont();
    ImGui::TextDisabled("Your saved guns are in your Blueprints folder (Settings > Files shows where).");
    ImGui::Dummy({0, 4 * S()});
    std::vector<fs::path> files;
    if (fs::exists(GUNS_DIR))
        for (auto& e : fs::directory_iterator(GUNS_DIR)) if (e.path().extension() == ".json") files.push_back(e.path());
    std::sort(files.begin(), files.end(), [](const fs::path& x, const fs::path& y) {
        std::error_code e1, e2; return fs::last_write_time(x, e1) > fs::last_write_time(y, e2); });   // newest first
    float listW = w * 0.46f, foot = ImGui::GetFrameHeightWithSpacing() + 12 * S();
    // the list
    ImGui::BeginChild("##bplist", {listW, -foot}, ImGuiChildFlags_Borders);
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##bpfilter", "Search", filter, sizeof filter);
    std::string f = filter; std::transform(f.begin(), f.end(), f.begin(), ::tolower);
    ImGui::SeparatorText("Your blueprints");
    if (careerNoGuns()) { muted("Your Neon shop works on energy weapons only."); files.clear(); }
    else if (files.empty()) muted("None saved yet. Save in the top bar keeps your design here.");
    for (auto& p : files) {
        std::string n = p.stem().string(), low = n;
        std::transform(low.begin(), low.end(), low.begin(), ::tolower);
        if (!f.empty() && low.find(f) == std::string::npos) continue;
        bool sel = picked == p.string();
        if (ImGui::Selectable(n.c_str(), sel, ImGuiSelectableFlags_AllowDoubleClick)) {
            if (!sel) { picked = p.string(); info = readBlueprint(p); renaming = false; }
            if (ImGui::IsMouseDoubleClicked(0)) openFile(p);
        }
    }
    std::vector<fs::path> ens;
    if (fs::exists(ENERGY_DIR))
        for (auto& e : fs::directory_iterator(ENERGY_DIR)) if (e.path().extension() == ".json") ens.push_back(e.path());
    std::sort(ens.begin(), ens.end());
    ImGui::SeparatorText("Your energy weapons");
    if (careerNoEnergy()) { muted("Your gunsmith shop works on real guns only (energy weapons are for the Neon career)."); ens.clear(); }
    else if (ens.empty()) muted("None yet: New > A new energy weapon.");
    for (auto& p : ens) {
        std::string n = p.stem().string(), low = n;
        std::transform(low.begin(), low.end(), low.begin(), ::tolower);
        if (!f.empty() && low.find(f) == std::string::npos) continue;
        bool sel = picked == p.string();
        if (ImGui::Selectable((n + "##energy").c_str(), sel, ImGuiSelectableFlags_AllowDoubleClick)) {
            if (!sel) { picked = p.string(); info = readBlueprint(p); renaming = false; }
            if (ImGui::IsMouseDoubleClicked(0)) openFile(p);
        }
    }
    std::vector<fs::path> atts;
    if (fs::exists(ATTACH_DIR))
        for (auto& e : fs::directory_iterator(ATTACH_DIR)) if (e.path().extension() == ".json") atts.push_back(e.path());
    std::sort(atts.begin(), atts.end());
    ImGui::SeparatorText("Your attachments");
    if (atts.empty()) muted("None yet: New > A new attachment.");
    for (auto& p : atts) {
        std::string n = p.stem().string(), low = n;
        std::transform(low.begin(), low.end(), low.begin(), ::tolower);
        if (!f.empty() && low.find(f) == std::string::npos) continue;
        bool sel = picked == p.string();
        if (ImGui::Selectable((n + "##att").c_str(), sel, ImGuiSelectableFlags_AllowDoubleClick)) {
            if (!sel) { picked = p.string(); info = readBlueprint(p); renaming = false; }
            if (ImGui::IsMouseDoubleClicked(0)) openFile(p);
        }
    }
    ImGui::EndChild();
    ImGui::SameLine();
    // the one picked: what it is, and what to do with it
    ImGui::BeginChild("##bpinfo", {0, -foot}, ImGuiChildFlags_Borders);
    bool exists = !picked.empty() && fs::exists(picked);
    if (!exists) { picked.clear(); muted("Pick a blueprint on the left to see it here. Double-click opens it."); }
    else {
        fs::path p(picked);
        ImGui::PushFont(gFontBold, 17.0f); ImGui::TextUnformatted(p.stem().string().c_str()); ImGui::PopFont();
        if (!info.ok) ImGui::TextColored(colBad(), "This file can't be read: %s", info.err.c_str());
        else {
            if (!info.name.empty() && info.name != p.stem().string()) ImGui::TextDisabled("Design name: %s", info.name.c_str());
            ImGui::TextDisabled("%d part%s", info.parts, info.parts == 1 ? "" : "s");
            if (!info.cart.empty()) ImGui::TextDisabled("Fires %s", info.cart.c_str());
            if (!info.held.empty()) ImGui::TextDisabled("Held with %s", info.held.c_str());
        }
        if (!info.when.empty()) ImGui::TextDisabled("Saved %s", info.when.c_str());
        ImGui::Dummy({0, 10 * S()});
        ImGui::BeginDisabled(!info.ok);
        if (accentButton("Open", true, {-1, 32 * S()})) openFile(p);
        ImGui::EndDisabled();
        ImGui::Dummy({0, 4 * S()});
        if (!renaming) {
            if (ImGui::Button("Rename", {-1, 0})) { renaming = true; focusRename = true; std::snprintf(renameTo, sizeof renameTo, "%s", p.stem().string().c_str()); }
        } else {
            ImGui::SetNextItemWidth(-1);
            if (focusRename) { ImGui::SetKeyboardFocusHere(); focusRename = false; }   // ready to type straight away
            bool go = ImGui::InputText("##bpren", renameTo, sizeof renameTo, ImGuiInputTextFlags_EnterReturnsTrue);
            float w2 = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2;
            if (ImGui::Button("Rename it", {w2, 0}) || go) {
                std::string nn = safeFileName(renameTo);
                fs::path to = fs::path(GUNS_DIR) / (nn + ".json");
                std::error_code ec;
                if (nn.empty()) toast("Give it a name.");
                else if (fs::exists(to) && to != p) toast("There's already a blueprint called " + nn + ".");
                else {
                    fs::rename(p, to, ec);
                    if (ec) toast("Couldn't rename it.");
                    else {
                        if (std::string(A.saveName) == p.stem().string()) std::snprintf(A.saveName, sizeof A.saveName, "%s", nn.c_str());
                        picked = to.string(); info = readBlueprint(to); renaming = false;
                    }
                }
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel", {w2, 0})) renaming = false;
        }
        ImGui::Dummy({0, 4 * S()});
        if (dangerButton("Delete", {-1, 0})) ImGui::OpenPopup("##bpdel");
        if (ImGui::BeginPopupModal("##bpdel", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar)) {
            ImGui::Text("Delete %s?", p.stem().string().c_str());
            ImGui::TextDisabled("The file is removed from your Blueprints folder. This can't be undone.");
            ImGui::Dummy({0, 4 * S()});
            if (dangerButton("Delete it", {140 * S(), 0})) {
                std::error_code ec;
                fs::remove(p, ec);
                if (ec) toast("Couldn't delete it.");
                else { toast("Deleted " + p.stem().string() + "."); if (std::string(A.saveName) == p.stem().string()) A.saveName[0] = 0; picked.clear(); }
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Keep it", {140 * S(), 0}) || IsKeyPressed(KEY_ESCAPE)) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
    }
    ImGui::EndChild();
    if (ImGui::Button("Close", {120 * S(), 0}) || (IsKeyPressed(KEY_ESCAPE) && !ImGui::IsPopupOpen("##bpdel"))) A.showOpenWindow = false;
    ImGui::SameLine();
    if (ImGui::Button("Open the guns folder", {200 * S(), 0})) { std::error_code ec; fs::create_directories(GUNS_DIR, ec); openFolder(fs::absolute(GUNS_DIR).string()); }
    if (!A.showOpenWindow) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}
void fileButtons() {
    float sz = TOOLBAR_H - 14 * S();
    if (ImGui::Button(ICON_FA_FLOPPY_DISK "  Save", {0, sz})) saveBlueprint();
    if (tipHover()) ImGui::SetTooltip("Save to your Blueprints folder (Ctrl+S, from anywhere).\nSaving as: %s", A.saveName[0] ? A.saveName : safeFileName(A.design.name).c_str());
    tutAnchor("file:save");
    ImGui::SameLine(0, 2);
    if (ImGui::Button("Save as...", {0, sz})) ImGui::OpenPopup("##saveas");
    if (ImGui::BeginPopup("##saveas")) {
        ImGui::TextDisabled("Save as");
        static char nm[sizeof A.saveName];
        if (ImGui::IsWindowAppearing()) { std::snprintf(nm, sizeof nm, "%s", A.saveName[0] ? A.saveName : safeFileName(A.design.name).c_str()); ImGui::SetKeyboardFocusHere(); }
        ImGui::SetNextItemWidth(240 * S());
        bool go = ImGui::InputText("##fname", nm, sizeof nm, ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::SameLine();
        if (ImGui::Button("Save") || go) { std::snprintf(A.saveName, sizeof A.saveName, "%s", nm); saveBlueprint(); ImGui::CloseCurrentPopup(); }
        muted("Saved in your Blueprints folder (Settings > Files shows where).");
        ImGui::EndPopup();
    }
    ImGui::SameLine(0, 2);
    if (ImGui::Button(ICON_FA_FOLDER_OPEN "  Open", {0, sz})) A.showOpenWindow = true;
    if (tipHover()) ImGui::SetTooltip("Your saved blueprints and the examples: open, rename or delete them.");
    tutAnchor("file:open");
    ImGui::SameLine(0, 2);
    if (ImGui::Button(ICON_FA_PUZZLE_PIECE "  Parts", {0, sz})) ImGui::OpenPopup("##parts");
    if (tipHover()) ImGui::SetTooltip("Your parts library: parts and assemblies you saved with Save to my parts.");
    tutAnchor("file:parts");
    if (ImGui::BeginPopup("##parts")) {
        auto names = libraryParts();
        ImGui::TextDisabled("Your parts");
        if (names.empty()) muted("None yet. Select a part and press Save to my parts in its panel.");
        for (auto& n : names) if (ImGui::Selectable(n.c_str())) { if (insertLibraryPart(n)) toast("Added " + n + ". It's selected: drag it into place."); else toast("Couldn't read " + n + "."); }
        ImGui::Separator();
        // (0.10.0, the owner's backlog: ready-made mechanisms to drop in and reshape)
        ImGui::TextDisabled("Ready-made mechanisms");
        static const char* MK[][3] = {{"toggle", "A toggle lock", "Two links on three pins and a bolt sliding back on a track, a spring pushing it home.\nPush the bolt back and the knee folds up (a Luger's or a Borchardt's)."},
                                      {"lever", "A lever", "A bar turning on a pin in the frame, a spring bringing it back (a trigger, a sear, a catch)."},
                                      {"cam", "A cam slot", "A slide on a track with a slanted slot: as it goes back, the follower riding in the slot\nclimbs its own upright slot in the frame (a lifter, a bolt unlocking)."}};
        for (auto& m : MK) {
            if (ImGui::Selectable(m[1])) {
                auto& D = A.design;
                V2 at{0, 0};
                if (A.sel.kind == 1 && A.sel.idx >= 0 && A.sel.idx < (int)D.bodies.size()) at = centroidOf(D.bodies[A.sel.idx]);
                else if (!D.bodies.empty()) {
                    double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
                    for (auto& b : D.bodies) for (auto& p : b.pts) { x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); y0 = std::min(y0, p.y); y1 = std::max(y1, p.y); }
                    at = {(x0 + x1) / 2, (y0 + y1) / 2};
                }
                at = {std::round(at.x), std::round(at.y)};
                auto ids = addMechanism(D, m[0], at);
                if (!ids.empty()) { A.sel = {1, D.bodyIndex(ids.front()), -1}; A.selVs.clear(); }
                A.nextLabel = std::string("Added ") + m[1];
                commit();
                toast(std::string(m[1]) + " added. Move or reshape its parts; Wiggle on the top bar shows how it moves. Its parts pass through others until you give them Solid layers.");
            }
            if (tipHover()) ImGui::SetTooltip("%s", m[2]);
        }
        ImGui::Separator();
        if (ImGui::Selectable("Paste (Ctrl+V)")) pasteClipboard();
        if (ImGui::Selectable("Open the parts folder")) { std::string p = std::filesystem::absolute(PARTS_DIR).string(); openFolder(p); }
        ImGui::EndPopup();
    }
    ImGui::SameLine(0, 2);
    if (ImGui::Button(ICON_FA_FILE "  New", {0, sz})) ImGui::OpenPopup("##new");
    if (tipHover()) ImGui::SetTooltip("Start a new gun on a blank frame, or a new attachment. Undo brings back what you had.");
    if (ImGui::BeginPopup("##new")) {
        if (!careerNoGuns() && ImGui::Selectable("A new gun")) {
            loadDesign(loadPreset("blank"), "A new design. Undo brings back what you had (and your last one is still in Open if you saved it).");
            A.saveName[0] = 0;
        }
        if (!careerNoEnergy()) {
        if (ImGui::Selectable("A new energy weapon")) {
            loadDesign(newEnergyWeapon(), "A new energy weapon: sci-fi, so it needs no cartridge, breech or feeding. Shape it however you like; how it shoots is in the Energy tab.");
            A.saveName[0] = 0;
        }
        if (tipHover()) ImGui::SetTooltip("Plasma, laser bolts, laser beams, scatter guns. Powered by a battery that plugs into its socket,\nor by a power source inside it. Kept in its own Energy weapons folder.");
        if (ImGui::Selectable("A new railgun")) {
            loadDesign(newRailgun(), "A new railgun: magnets throw a slug down the rails. More coils and longer rails make it faster; keeping it cool is the hard part (Energy tab).");
            A.saveName[0] = 0;
        }
        if (tipHover()) ImGui::SetTooltip("An energy weapon that throws a real slug very fast: tungsten rails, superconducting magnet coils.");
        if (!A.design.energy.on && !A.design.attach.on && !A.design.bodies.empty()) {
            if (ImGui::Selectable("An energy weapon made from this gun")) {
                loadDesign(energyFromGun(A.design), "Made into an energy weapon: the same parts, shots along its bore, its magazine the battery. Your gun is unchanged; this is a new blueprint (Energy weapons folder).");
                A.saveName[0] = 0;
            }
            if (tipHover()) ImGui::SetTooltip("A copy of this gun as an energy weapon (a blaster built on a real gun): it keeps every part as its looks,\nshoots laser bolts along its bore, and its magazine becomes the battery. Change what it shoots in the Energy tab.");
        }
        }   // (not in a gunsmith career)
        if (ImGui::Selectable("A new attachment")) {
            Design d; d.name = "New attachment"; d.attach.on = true; d.attach.job = "optic";
            loadDesign(d, "A new attachment: draw it with the same tools as a gun. What it is and how it mounts are in the Attachment tab.");
            A.saveName[0] = 0;
        }
        if (tipHover()) ImGui::SetTooltip("Optics, grips, bipods, bayonets, lights, muzzle devices, rail adapters...\nSaved in your Attachments folder, apart from your guns, and fitted to guns' rails and mounts.");
        ImGui::EndPopup();
    }
    tutAnchor("file:new");
    if (A.showOpenWindow) blueprintWindow();
}

// Editor layers: groups of parts to show, hide or lock while you work (the internals hidden or locked while you shape
// the receiver round them). Only for editing: the bench and the physics always use every part.
// The layers at a glance in the view (top right), once a gun has more than one: click a name to draw into it, the
// eye to cycle shown / faint / hidden. The Layers tab has the rest.
void layerStrip() {
    auto& D = A.design;
    if (A.mode != Mode::Build || A.screen != Screen::Workshop || A.showcase || D.layers.size() < 2) return;
    ImGui::SetNextWindowPos({(float)A.vw - 12 * S(), TOOLBAR_H + 12 * S()}, ImGuiCond_Always, {1, 0});
    ImGui::SetNextWindowBgAlpha(0.8f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 6 * S());
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {8 * S(), 6 * S()});
    ImGui::Begin("##layerstrip", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_AlwaysAutoResize);
    bool changed = false;
    ImGui::TextDisabled(ICON_FA_LAYER_GROUP);
    for (auto& l : D.layers) {
        ImGui::PushID(l.id);
        ImGui::SameLine(0, 10 * S());
        const char* eye = !l.visible ? ICON_FA_EYE_SLASH : l.faint ? ICON_FA_EYE_LOW_VISION : ICON_FA_EYE;
        if (ImGui::SmallButton(eye)) {
            if (l.visible && !l.faint) l.faint = true; else if (l.visible) { l.faint = false; l.visible = false; } else l.visible = true;
            changed = true;
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip(!l.visible ? "%s: hidden" : l.faint ? "%s: faint" : "%s: shown", l.name.c_str());
        ImGui::SameLine(0, 3 * S());
        bool active = A.activeLayer == l.id;
        if (active) ImGui::PushStyleColor(ImGuiCol_Text, colAccent());
        std::string label = l.name + (l.locked ? " " ICON_FA_LOCK : "");
        if (ImGui::Selectable(label.c_str(), active, 0, ImGui::CalcTextSize(label.c_str()))) A.activeLayer = l.id;
        if (active) ImGui::PopStyleColor();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip(active ? "New parts go into %s" : "Click: new parts go into %s", l.name.c_str());
        ImGui::PopID();
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
    if (changed) {
        if (A.sel.kind == 1 && A.sel.idx < (int)D.bodies.size() && !partPickable(D, D.bodies[A.sel.idx])) A.sel = {};
        commit();
    }
}

// The Magazine tab: the gun's magazines (removable or built in) and their settings; with none, it's loaded by hand
// how much the game helps a round from the magazine into the chamber (BreechDef::feedHelp)
static void feedHelpRow() {
    auto& br = A.design.breech;
    if (!br.on) return;
    int mode = br.feedHelp >= 0.99 ? 0 : br.feedHelp <= 0.01 ? 2 : 1;
    prop("Help into the chamber", "Full: each round is steered into the chamber as if the feed ramp and the chamber's mouth were\n"
                                  "always just right: its nose aimed at the mouth, its bouncing about damped. It still has to be\n"
                                  "stripped off the magazine and pushed home by the breech, and a part in its way still stops it.\n"
                                  "Some: half as much. None: only the parts you drew guide it (feed ramps, lips, the chamber's edge).");
    if (ImGui::Combo("##feedhelp", &mode, "Full\0Some\0None (only what's drawn)\0")) { br.feedHelp = mode == 0 ? 1.0 : mode == 1 ? 0.5 : 0.0; editedAny = true; }
}
static void magazineTab() {
    auto& D = A.design;
    std::vector<int> mags;
    for (int i = 0; i < (int)D.bodies.size(); i++) if (D.bodies[i].magazine) mags.push_back(i);
    static std::string pickId;
    int pick = -1;
    if (A.sel.kind == 1 && A.sel.idx >= 0 && A.sel.idx < (int)D.bodies.size() && D.bodies[A.sel.idx].magazine) pick = A.sel.idx;
    if (pick < 0) for (int i : mags) if (D.bodies[i].id == pickId) pick = i;
    if (pick < 0 && !mags.empty()) pick = mags.front();
    ImGui::Dummy({0, 4 * S()});
    if (mags.empty()) {
        ImGui::PushFont(gFontBold, 15.0f); ImGui::TextUnformatted("No magazine"); ImGui::PopFont();
        muted("This gun is loaded by hand: R puts rounds straight into an open chamber, and the test works the action for each shot.");
        ImGui::Dummy({0, 6 * S()});
        if (A.sel.kind == 1 && A.sel.idx >= 0 && A.sel.idx < (int)D.bodies.size()) {
            BodyDef& b = D.bodies[A.sel.idx];
            if (ImGui::Button(TextFormat(ICON_FA_BOX_ARCHIVE "  Make %s a magazine", b.name.empty() ? "the selected part" : b.name.c_str()), {-1, 0})) {
                makeRemovableMag(b); A.nextLabel = "Made " + b.name + " a magazine"; editedAny = true;
            }
            tutAnchor("mag:make");
        } else muted("To add one: draw its outline (or a part to hold the rounds), select it, and make it a magazine here.");
        return;
    }
    if (mags.size() > 1) {
        for (int i : mags) {
            const BodyDef& m = D.bodies[i];
            if (accentButton((m.name.empty() ? m.id : m.name).c_str(), i == pick)) { pickId = m.id; A.sel = {1, i, -1}; gPickedInOutline = true; }
            ImGui::SameLine(0, 4 * S());
        }
        ImGui::NewLine();
    }
    BodyDef& b = D.bodies[pick];
    pickId = b.id;
    ImGui::PushFont(gFontBold, 15.0f); ImGui::TextUnformatted((b.name.empty() ? b.id : b.name).c_str()); ImGui::PopFont();
    if (!(A.sel.kind == 1 && A.sel.idx == pick)) {
        ImGui::SameLine();
        if (ImGui::SmallButton("Select it")) { A.sel = {1, pick, -1}; gPickedInOutline = true; }
    }
    magazineEditor(b);
    if (D.attach.on) feedHelpRow();   // (an attachment magazine has no Operation tab)
    if (!D.attach.on && fit::gunMagazine(D) >= 0) {   // (0.10.6) a longer one, fitted as an attachment from the bench or a crate
        heading("Extended magazine");
        static int extra = 10;
        prop("More rounds");
        ImGui::SliderInt("##xmag", &extra, 1, 100);
        if (ImGui::Button(ICON_FA_BOX_ARCHIVE "  Make an extended magazine", {-1, 0})) {
            std::string err;
            Design x = fit::makeExtendedMagazine(D, extra, &err);
            if (!err.empty()) toast(err + ".");
            else {
                std::error_code ec;
                fs::create_directories(ATTACH_DIR, ec);
                std::string name = safeFileName(x.name);
                std::ofstream f(fs::path(ATTACH_DIR) / (name + ".json"));
                if (f) { f << designToJson(x, true); toast("Saved " + name + " to your Attachments: fit it on the test bench (Attachments) or take it from a crate on the range."); }
                else toast("Couldn't save " + name + ".");
            }
        }
        muted("A copy of this magazine that holds more: longer, fitted in its place like any attachment. Open it from your Attachments to reshape it.");
    }
}
// (0.9.7, the owner's: "the rotating bolt is really hard to find", "configurable lugs", "model the bolt handle",
// "straight pulls") everything about the bolt in one place: how it opens, how far it turns, its lugs, its handle
static void colourRow(const char* label, std::string& hex, const char* usual, const char* id) {
    prop(label);
    Color c = hex.empty() ? hexColor(usual) : hexColor(hex);
    float col[3] = {c.r / 255.f, c.g / 255.f, c.b / 255.f};
    ImGui::PushID(id);
    if (ImGui::ColorEdit3("##c", col, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel)) { hex = colorHex(col); editedAny = true; }
    if (!hex.empty()) { ImGui::SameLine(); if (ImGui::SmallButton("Usual")) { hex.clear(); editedAny = true; } }
    ImGui::PopID();
}
// An energy weapon: what it shoots, how much a battery holds, where its power comes from. None of a real gun's needs.
static void energyTab() {
    auto& D = A.design;
    auto& e = D.energy;
    ImGui::Dummy({0, 4 * S()});
    muted("Sci-fi: no cartridge, breech, feeding or fire control. Shape it however you like; this is how it shoots. "
          "Shots leave from the muzzle point, along the line from the breech face point behind it (drag both in the view).");
    ImGui::SeparatorText("What it shoots");
    for (auto& k : energyKinds()) {
        if (ImGui::RadioButton(energyKindName(k), e.kind == k)) {   // (the kind's usual numbers, keeping your battery's size)
            int keep = e.shots;
            energyKindDefaults(e, k);
            e.shots = keep;
            editedAny = true;
        }
        if (tipHover()) ImGui::SetTooltip("%s", energyKindBlurb(k));
        if (k == "plasma" || k == "beam") ImGui::SameLine(ImGui::GetContentRegionAvail().x * 0.5f + ImGui::GetCursorPosX() * 0);   // (two to a row)
    }
    muted(energyKindBlurb(e.kind));
    bool beam = e.kind == "beam", rail = e.kind == "rail";
    if (rail) {   // a railgun: a slug, the energy a shot draws, a battery's store; its speed from the rails and magnets
        heat::Rail rl = heat::rail(D);
        ImGui::SeparatorText("The railgun");
        if (pNum("Slug", e.slugGrams, 1, "%.1f g", "The metal slug it throws. Heavier: slower, with the same energy.")) { e.slugGrams = std::clamp(e.slugGrams, 0.5, 5000.0); editedAny = true; }
        if (pNum("Energy a shot", e.shotKJ, 1, "%.0f kJ", "What a shot draws from the battery. More: faster slugs, and a lot more heat.")) { e.shotKJ = std::clamp(e.shotKJ, 0.1, 100000.0); editedAny = true; }
        if (pNum("Battery holds", e.batteryKJ, 10, "%.0f kJ", "The battery's store: shots per battery = this / the energy a shot.")) { e.batteryKJ = std::clamp(e.batteryKJ, 0.1, 1e7); editedAny = true; }
        double sl = e.shots;
        if (pNum("Slugs a magazine", sl, 1, "%.0f")) { e.shots = std::clamp((int)std::lround(sl), 1, 9999); editedAny = true; }
        if (pNum("Shots a second", e.rate, 0.1, "%.1f")) { e.rate = std::clamp(e.rate, 0.2, 60.0); editedAny = true; }
        if (pNum("Spread", e.spread, 0.01, "%.2f\xc2\xb0")) { e.spread = std::clamp(e.spread, 0.0, 45.0); editedAny = true; }
        muted("Rails %.0f mm (breech face to muzzle), %d magnet coil%s%s: %.0f%% efficient.", rl.lengthMm, rl.coils, rl.coils == 1 ? "" : "s",
              rl.superFrac > 0 ? TextFormat(" (%.0f%% superconducting)", rl.superFrac * 100) : "", rl.eff * 100);
        ImGui::Text("Slug speed %s, %.1f kJ: %d shot%s a battery.", fmtQ(Q::Velocity, rl.velocity, 0).c_str(), rl.joules / 1000, rl.shots, rl.shots == 1 ? "" : "s");
        if (rl.coils == 0) muted("No magnet coils: mark parts along the rails as Magnet coil (below, or in the part's settings). Each one adds speed.");
        if (A.sel.kind == 1 && A.sel.idx >= 0 && A.sel.idx < (int)D.bodies.size()) {
            BodyDef& b = D.bodies[A.sel.idx];
            if (pCheck(TextFormat("%s is a magnet coil##emag", b.name.empty() ? "The selected part" : b.name.c_str()), b.magnet, "A coil along the rails: each one makes the railgun more efficient (faster).\nSuperconducting coils waste almost nothing while the gun is under half heat.")) editedAny = true;
        }
    }
    if (!rail) {
    double v = e.shots;
    if (!rail && pNum(beam ? "Charge" : "Shots per battery", v, 1, "%.0f", beam ? "How much charge a battery holds: the beam drains its rate of it every second."
                                                                     : "How many shots a battery (or its own power) holds when full. Whatever you like.")) { e.shots = std::clamp((int)std::lround(v), 1, 9999); editedAny = true; }
    if (!rail && pNum(beam ? "Drain a second" : "Shots a second", e.rate, 0.2, "%.1f", beam ? "How much charge the beam uses each second it's on." : "How fast it fires.")) { e.rate = std::clamp(e.rate, 0.2, 60.0); editedAny = true; }
    if (!beam && pCheck("Full auto", e.autoFire, "Hold the trigger to keep firing. Off: one shot each pull.")) editedAny = true;
    if (pNum(beam ? "Damage a second" : "Damage a shot", e.damage, 1, "%.0f", "Against NPCs (a weak spot takes more).")) { e.damage = std::clamp(e.damage, 0.0, 10000.0); editedAny = true; }
    if (!beam && pNumU("Speed", e.speed, 5, Q::Velocity, -1, "How fast its shots fly. Plasma is slow enough to watch; bolts are fast.")) { e.speed = std::clamp(e.speed, 5.0, 3000.0); editedAny = true; }
    if (!beam && pNum("Spread", e.spread, 0.1, "%.1f\xc2\xb0", "How wide its shots wander (degrees).")) { e.spread = std::clamp(e.spread, 0.0, 45.0); editedAny = true; }
    if (e.kind == "scatter") { double p = e.pellets; if (pNum("Bolts a shot", p, 1, "%.0f")) { e.pellets = std::clamp((int)std::lround(p), 1, 40); editedAny = true; } }
    }   // (not a railgun)
    {
        prop("Colour", "The colour of its shots and the light they give off.");
        float col[3] = {((e.color >> 24) & 255) / 255.f, ((e.color >> 16) & 255) / 255.f, ((e.color >> 8) & 255) / 255.f};
        if (ImGui::ColorEdit3("##ecol", col, ImGuiColorEditFlags_NoInputs)) {
            e.color = ((unsigned)(col[0] * 255) << 24) | ((unsigned)(col[1] * 255) << 16) | ((unsigned)(col[2] * 255) << 8) | 255u;
            editedAny = true;
        }
        if (ImGui::IsItemDeactivatedAfterEdit()) editedAny = true;
    }
    if (ImGui::Button("Use this kind's usual numbers", {-1, 0})) { energyKindDefaults(e, e.kind); editedAny = true; }
    {   // heat (0.9.24): the fight with energy weapons
        heat::Energy he = heat::energy(D);
        ImGui::SeparatorText("Heat");
        muted("Every shot heats it. Past 100%% it stops (or with the cut-out off, misfires) until it cools; past its melting point it's broken. "
              "Heavier parts soak up more heat; parts that carry heat well (aluminum, graphene) shed it; Heat sink parts shed three times as much. "
              "The emitter (the breech's chamber part) sets the melting point: ceramic or tungsten runs hottest.");
        if (beam) ImGui::Text("A second of beam: +%.1f%% heat", he.perShot);
        else ImGui::Text("A shot: +%.1f%% heat", he.perShot);
        ImGui::Text("Sheds %.0f%% of its heat a second: 100%% to 40%% in %.1f s", he.cool * 100, he.coolSeconds);
        if (he.shotsToCutout > 0) {
            if (beam) ImGui::TextColored(ImVec4{1.f, 0.62f, 0.3f, 1.f}, "Overheats after %.1f s of beam", he.shotsToCutout / 10.0);
            else ImGui::TextColored(he.shotsToCutout < std::max(2, e.shots) ? ImVec4{1.f, 0.62f, 0.3f, 1.f} : ImGui::GetStyle().Colors[ImGuiCol_Text], "Overheats after %d shots flat out", he.shotsToCutout);
        } else ImGui::TextUnformatted(beam ? "Never overheats" : "Never overheats firing flat out");
        int ci = D.bodyIndex(D.breech.chamber);
        ImGui::Text("Melts at %.0f%% (%s emitter)", he.meltAt, ci >= 0 ? materialOf(D.bodies[ci].material).name : "no");
        prop("The emitter", "The part the shots come out of: its material sets how hot the gun can run before it melts.");
        const char* cur = ci >= 0 ? (D.bodies[ci].name.empty() ? D.bodies[ci].id.c_str() : D.bodies[ci].name.c_str()) : "None";
        if (ImGui::BeginCombo("##eemit", cur)) {
            for (auto& b : D.bodies) if (ImGui::Selectable((b.name.empty() ? b.id : b.name).c_str(), b.id == D.breech.chamber)) { D.breech.chamber = b.id; editedAny = true; }
            ImGui::EndCombo();
        }
        if (pCheck("Safety cut-out", e.cutout, "On: at 100% it stops firing until it's down to 40%.\nOff: it keeps going, misfires more and more as it gets hotter, and melts if you push it past its limit.")) editedAny = true;
        if (A.sel.kind == 1 && A.sel.idx >= 0 && A.sel.idx < (int)D.bodies.size()) {
            BodyDef& b = D.bodies[A.sel.idx];
            if (pCheck(TextFormat("%s is a heat sink##ehs", b.name.empty() ? "The selected part" : b.name.c_str()), b.heatSink, "Cooling fins: its surface sheds three times as much heat. Best in a material that carries heat well.")) editedAny = true;
        } else muted("(select a part to make it a heat sink)");
    }
    ImGui::SeparatorText("Power");
    if (ImGui::RadioButton("A battery", e.power == "battery")) { e.power = "battery"; editedAny = true; }
    if (tipHover()) ImGui::SetTooltip("A battery plugs into its socket. R changes it for a full one (you carry as many as you like).");
    ImGui::SameLine();
    if (ImGui::RadioButton("Its own power", e.power == "internal")) { e.power = "internal"; editedAny = true; }
    if (tipHover()) ImGui::SetTooltip("A power source inside it: no battery to change. It recharges by itself when you stop firing.");
    if (e.power == "battery") {
        prop("The battery", "The part that's the battery: it slides out of its socket and a fresh one goes in when you change it.");
        int bi = D.bodyIndex(e.battery);
        const char* cur = bi >= 0 ? (D.bodies[bi].name.empty() ? D.bodies[bi].id.c_str() : D.bodies[bi].name.c_str()) : "None (no battery drawn)";
        if (ImGui::BeginCombo("##ebat", cur)) {
            if (ImGui::Selectable("None (no battery drawn)", bi < 0)) { e.battery.clear(); editedAny = true; }
            for (auto& b : D.bodies) if (ImGui::Selectable((b.name.empty() ? b.id : b.name).c_str(), b.id == e.battery)) { e.battery = b.id; editedAny = true; }
            ImGui::EndCombo();
        }
        if (A.sel.kind == 1 && A.sel.idx >= 0 && A.sel.idx < (int)D.bodies.size() && D.bodies[A.sel.idx].id != e.battery)
            if (ImGui::Button(TextFormat("Make %s the battery", D.bodies[A.sel.idx].name.empty() ? "the selected part" : D.bodies[A.sel.idx].name.c_str()), {-1, 0})) { e.battery = D.bodies[A.sel.idx].id; editedAny = true; }
        prop("It comes out", "Which way the battery slides out of its socket.");
        const char* ways[] = {"Down", "Back", "Up", "Forward"};
        const double degs[] = {270, 180, 90, 0};
        int w = 0; for (int i = 0; i < 4; i++) if (std::fabs(e.socketDeg - degs[i]) < 1) w = i;
        if (ImGui::Combo("##eway", &w, ways, 4)) { e.socketDeg = degs[w]; editedAny = true; }
        if (pNum("Time to change it", e.swapTime, 0.1, "%.1f s")) { e.swapTime = std::clamp(e.swapTime, 0.1, 10.0); editedAny = true; }
    } else if (pNum(beam ? "Recharges a second" : "Shots back a second", e.recharge, 0.5, "%.1f", "How fast it refills once you stop firing (after a moment's rest).")) { e.recharge = std::clamp(e.recharge, 0.0, 500.0); editedAny = true; }
    ImGui::SeparatorText("Ammo counter");
    muted("Any part can be a display showing the shots left: tick Ammo counter on a part (Part tab), or:");
    if (A.sel.kind == 1 && A.sel.idx >= 0 && A.sel.idx < (int)D.bodies.size()) {
        BodyDef& b = D.bodies[A.sel.idx];
        if (pCheck(TextFormat("%s shows the shots left##ectr", b.name.empty() ? "The selected part" : b.name.c_str()), b.counter)) editedAny = true;
    } else muted("(select a part first)");
}

static void boltTab() {
    auto& D = A.design;
    std::vector<int> bolts;
    for (int i = 0; i < (int)D.bodies.size(); i++) {
        const BodyDef& b = D.bodies[i];
        if (b.fixed || b.magazine) continue;
        if (b.rollOn || b.bolt || (D.breech.on && D.breech.breech == b.id)) bolts.push_back(i);
    }
    static std::string pickId;
    int pick = -1;
    if (A.sel.kind == 1 && A.sel.idx >= 0 && A.sel.idx < (int)D.bodies.size())
        for (int i : bolts) if (i == A.sel.idx) pick = i;
    if (pick < 0) for (int i : bolts) if (D.bodies[i].id == pickId) pick = i;
    if (pick < 0) for (int i : bolts) if (D.breech.on && D.bodies[i].id == D.breech.breech) pick = i;
    if (pick < 0 && !bolts.empty()) pick = bolts.front();
    ImGui::Dummy({0, 4 * S()});
    if (pick < 0) {
        ImGui::PushFont(gFontBold, 15.0f); ImGui::TextUnformatted("No bolt"); ImGui::PopFont();
        muted("The bolt is the part that closes the breech behind the round. Draw it, select it, and make it the bolt here.");
        if (A.sel.kind == 1 && A.sel.idx >= 0 && A.sel.idx < (int)D.bodies.size() && !D.bodies[A.sel.idx].fixed) {
            BodyDef& b = D.bodies[A.sel.idx];
            if (ImGui::Button(TextFormat(ICON_FA_KEY "  Make %s the bolt", b.name.empty() ? "the selected part" : b.name.c_str()), {-1, 0})) {
                b.bolt = true; D.breech.breech = b.id; editedAny = true;
            }
        }
        return;
    }
    if (bolts.size() > 1) {
        for (int i : bolts) {
            const BodyDef& m = D.bodies[i];
            if (accentButton((m.name.empty() ? m.id : m.name).c_str(), i == pick)) { pickId = m.id; A.sel = {1, i, -1}; gPickedInOutline = true; }
            ImGui::SameLine(0, 4 * S());
        }
        ImGui::NewLine();
    }
    BodyDef& b = D.bodies[pick];
    pickId = b.id;
    ImGui::PushFont(gFontBold, 15.0f); ImGui::TextUnformatted((b.name.empty() ? b.id : b.name).c_str()); ImGui::PopFont();
    if (!(A.sel.kind == 1 && A.sel.idx == pick)) { ImGui::SameLine(); if (ImGui::SmallButton("Select it")) { A.sel = {1, pick, -1}; gPickedInOutline = true; } }
    const std::string kind = boltActionKind(D, pick);
    // ---- how it opens
    if (section("How it opens", true)) {
        struct Way { const char* key; const char* label; const char* tip; };
        const Way ways[] = {
            {"turn", "Turning bolt", "Lift the handle to turn the bolt and free its lugs, then draw it back (a Mauser, a Lee-Enfield)."},
            {"straight", "Straight pull, turning head", "Pull the handle straight back: it's on a bolt body whose cam turns the bolt's head to unlock it\n(a Steyr-Mannlicher 1895, a Schmidt-Rubin). Adds the bolt body."},
            {"tilt", "Straight pull, tilting bolt", "Pull the handle straight back: an operating handle lifts the bolt's back out of a notch in the receiver,\nthen draws it back (a Lee Navy). Adds the operating handle. Anything you drew right above the bolt's back can stop it lifting."},
            {"slide", "Slides, no lock", "It just slides (a blowback bolt, a pump's bolt): nothing locks it but what you draw."},
        };
        for (auto& w : ways) {
            bool on = kind == w.key || (kind == "fixed" && std::string(w.key) == "slide");
            bool hit = accentButton(w.label, on, {-1, 0});
            if (std::string(w.key) == "turn") tutAnchor("bolt:turn");
            if (hit && !on) {
                std::string err;
                std::string id = b.id;
                if (std::string(w.key) == "turn") err = makeTurnBolt(D, pick);
                else if (std::string(w.key) == "straight") err = makeStraightPull(D, pick);
                else if (std::string(w.key) == "tilt") err = makeTiltingBolt(D, pick);
                else { makeTurnBolt(D, pick); int k = D.bodyIndex(id); if (k >= 0) D.bodies[k].rollOn = false; }
                if (!err.empty()) toast(err);
                A.sel = {1, D.bodyIndex(id), -1};
                commit();
                return;
            }
            if (tipHover()) ImGui::SetTooltip("%s", w.tip);
        }
    }
    if (!b.rollOn && kind != "tilt") {
        muted("It doesn't turn: give it a way to lock above, or draw what holds it.");
    }
    // ---- the turn
    if (b.rollOn && section("How far it turns", true)) {
        double deg = b.rollMax - b.rollMin;
        if (pNum("Turn", deg, 5, "%.0f\xc2\xb0", "How far it turns from locked to open (a Mauser 90, a Lee-Enfield 60).")) { b.rollMax = b.rollMin + std::clamp(deg, 5.0, 180.0); editedAny = true; }
        for (int q : {45, 60, 70, 90}) {
            if (accentButton(TextFormat("%d\xc2\xb0", q), std::fabs(deg - q) < 0.5)) { b.rollMax = b.rollMin + q; editedAny = true; }
            ImGui::SameLine(0, 4 * S());
        }
        ImGui::NewLine();
        double un = boltUnlockDeg(b);
        if (un > std::fabs(b.rollMax - b.rollMin) + 1e-6)
            ImGui::TextColored(colBad(), "Its lugs need %.0f\xc2\xb0 to clear their seats, more than it turns: it will never open.", un);
        else muted(TextFormat("It's free to draw back once it has turned %.0f\xc2\xb0.", un));
    }
    // ---- lugs
    if (b.rollOn && section("Locking lugs", true)) {
        if (pCheck("Design its lugs", b.lugs.on, "Lugs on the bolt that lock behind shoulders in the receiver. Their size decides how far it must turn to\n"
                                                 "free them and whether they hold the shot. Off: it locks as if it had them (lugs drawn as parts still lock it by their shape).")) editedAny = true;
        if (b.lugs.on) {
            auto& L = b.lugs;
            double n = L.count;
            if (pNum("How many", n, 1, "%.0f", "Spaced evenly round the bolt (two on a Mauser; seven on an AR-15's bolt).")) { L.count = std::clamp((int)std::lround(n), 1, 12); editedAny = true; }
            pNumU("Length", L.length, 0.5, Q::Length, -1, "Along the bolt.", 0.5);
            pNumU("Height", L.height, 0.25, Q::Length, -1, "How far each stands out from the bolt.", 0.2);
            if (pNum("Width", L.width, 1, "%.0f\xc2\xb0", "How much of the way round the bolt each covers. A lug turns through its own width to leave its seat.")) { L.width = std::clamp(L.width, 2.0, 300.0); editedAny = true; }
            int where = L.rear ? 1 : 0;
            prop("Where", "At the bolt's head (a Mauser), or at its back (a Lee-Enfield).");
            if (ImGui::Combo("##lugwhere", &where, "At the head\0At the back\0")) { L.rear = where == 1; editedAny = true; }
            pNumU(L.rear ? "From the back" : "From the front", L.at, 0.5, Q::Length, -1, "How far in from that end.", -50);
            if (pNum("Turned round", L.angle, 5, "%.0f\xc2\xb0", "Where the first sits round the bolt when locked (0: toward you).")) editedAny = true;
            colourRow("Colour", L.color, b.color.c_str(), "##lugcol");
            std::string why;
            double k = lugStrength(D, b, &why);
            if (k >= 2) ImGui::TextColored(colGood(), "Holds %.1fx the shot's push.", k);
            else if (k >= 1) ImGui::TextColored(ImVec4{1.f, 0.62f, 0.3f, 1.f}, "Holds %.1fx the shot's push: little to spare.", k);
            else ImGui::TextColored(colBad(), "Holds only %.2fx the shot's push: they'll shear on the first shot.", k);
            muted(why.c_str());
            muted(TextFormat("Made of %s (the bolt's material).", materialOf(b.material).name));
        }
    }
    // ---- the handle
    int hi = pick;   // (a straight pull's handle is on its bolt body or operating handle)
    if (kind == "straight" || kind == "tilt")
        for (int i = 0; i < (int)D.bodies.size(); i++) if (D.bodies[i].ctrl == "handle" && (D.bodies[i].name == "Bolt body" || D.bodies[i].name == "Operating handle")) hi = i;
    BodyDef& h = D.bodies[hi];
    if ((h.rollOn || h.ctrl == "handle") && section("Handle", true)) {
        if (hi != pick) muted(TextFormat("On the %s.", h.name.c_str()));
        pNumU("Length", h.handle, 1, Q::Length, -1, "How far it reaches out from the bolt. 0: no handle.", 0);
        if (h.handle > 0) {
            ImGui::TextUnformatted("Shape");
            {
                float w2 = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2;
                int n = 0;
                for (auto [key, label] : {std::pair{"straight", "Straight"}, {"bent", "Bent down"}, {"swept", "Swept back"}, {"flat", "Butter knife"}}) {
                    if (n++ % 2) ImGui::SameLine();
                    if (accentButton(label, h.handleShape == key, {w2, 0})) { h.handleShape = key; editedAny = true; }
                }
            }
            if (h.handleShape != "flat") {
                prop("Knob");
                for (auto [key, label] : {std::pair{"ball", "Ball"}, {"pear", "Pear"}, {"flat", "Flat"}, {"none", "None"}}) {
                    if (accentButton(label, h.handleKnob == key)) { h.handleKnob = key; editedAny = true; }
                    ImGui::SameLine(0, 3 * S());
                }
                ImGui::NewLine();
            }
            pNumU("Knob size", h.knobSize, 0.5, Q::Length, -1, "Across. 0: sized to the handle.", 0);
            double along = h.handleAt * 100;
            if (pNum("Along the bolt", along, 1, "%.0f%%", "Where it sits: 0 at the back, 100 at the front.")) { h.handleAt = std::clamp(along / 100, 0.0, 1.0); editedAny = true; }
            if (pNum("Hangs down", h.handleRest, 1, "%.0f\xc2\xb0", "Below level with the bolt locked.")) { h.handleRest = std::clamp(h.handleRest, -90.0, 90.0); editedAny = true; }
            colourRow("Colour", h.handleColor, "#e2c47c", "##hcol");
        }
    }
}
static void layersTab() {
    auto& D = A.design;
    if (std::getenv("GUNSMITH_LAYERDEMO") && D.layers.empty()) {   // (screenshots) the moving parts in Internals, hidden
        D.layers = {EdLayer(), EdLayer{1, "Internals", false, false}};
        for (auto& b : D.bodies) b.edLayer = b.fixed ? 0 : 1;
        A.activeLayer = 0;
    }
    if (D.layers.empty()) D.layers.push_back(EdLayer());   // (Main, holding everything so far)
    bool hasMain = false; for (auto& l : D.layers) hasMain |= l.id == 0;
    if (!hasMain) D.layers.insert(D.layers.begin(), EdLayer());
    if (std::none_of(D.layers.begin(), D.layers.end(), [](const EdLayer& l) { return l.id == A.activeLayer; })) A.activeLayer = 0;
    muted("Layers split a gun into groups you can work on apart: put the internals in one and the receiver in another, then make one "
          "faint or hide it while you shape the other. New parts go into the orange layer. Layers are only for editing: the test bench always uses every part.");
    ImGui::Dummy({0, 4 * S()});
    bool changed = false;
    static int renaming = -1;
    static char nameBuf[64] = "";
    static std::set<int> open;
    const bool haveSel = A.sel.kind == 1 && A.sel.idx >= 0 && A.sel.idx < (int)D.bodies.size();
    const int selLayer = haveSel ? layerOf(D, std::max(0, D.bodies[A.sel.idx].edLayer)).id : -1;
    for (size_t i = 0; i < D.layers.size(); i++) {
        EdLayer& l = D.layers[i];
        ImGui::PushID((int)l.id);
        std::vector<int> parts; for (int k = 0; k < (int)D.bodies.size(); k++) if (layerOf(D, std::max(0, D.bodies[k].edLayer)).id == l.id) parts.push_back(k);
        bool isOpen = open.count(l.id) > 0;
        if (ImGui::SmallButton(isOpen ? ICON_FA_CARET_DOWN : ICON_FA_CARET_RIGHT)) { if (isOpen) open.erase(l.id); else open.insert(l.id); }
        if (tipHover()) ImGui::SetTooltip("Its parts");
        ImGui::SameLine();
        // the eye: shown, faint (see-through, can't be picked), hidden
        const char* eye = !l.visible ? ICON_FA_EYE_SLASH : l.faint ? ICON_FA_EYE_LOW_VISION : ICON_FA_EYE;
        if (ImGui::SmallButton(eye)) {
            if (l.visible && !l.faint) l.faint = true;
            else if (l.visible) { l.faint = false; l.visible = false; }
            else l.visible = true;
            changed = true;
        }
        if (tipHover()) ImGui::SetTooltip(!l.visible ? "Hidden. Click: shown" : l.faint ? "Faint: see-through, can't be picked. Click: hidden" : "Shown. Click: faint (see-through, can't be picked)");
        ImGui::SameLine();
        if (ImGui::SmallButton(l.locked ? ICON_FA_LOCK : ICON_FA_LOCK_OPEN)) { l.locked = !l.locked; changed = true; }
        if (tipHover()) ImGui::SetTooltip(l.locked ? "Locked: shows but can't be picked or changed. Click: unlock" : "Click: lock (shows, but can't be picked or changed)");
        ImGui::SameLine();
        bool active = A.activeLayer == l.id;
        float nameW = ImGui::GetContentRegionAvail().x - 86 * S();
        if (renaming == (int)l.id) {
            ImGui::SetNextItemWidth(nameW);
            if (ImGui::InputText("##rn", nameBuf, sizeof nameBuf, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll) || ImGui::IsItemDeactivated()) {
                if (nameBuf[0]) { l.name = nameBuf; changed = true; }
                renaming = -1;
            }
            if (renaming == (int)l.id && !ImGui::IsItemActive()) ImGui::SetKeyboardFocusHere(-1);
        } else {
            if (active) ImGui::PushStyleColor(ImGuiCol_Text, colAccent());
            std::string label = l.name + "  (" + std::to_string(parts.size()) + ")" + (active ? "  " ICON_FA_PEN : "");
            if (ImGui::Selectable(label.c_str(), active, ImGuiSelectableFlags_AllowDoubleClick, {nameW, 0})) {
                A.activeLayer = l.id;
                if (ImGui::IsMouseDoubleClicked(0)) { renaming = l.id; std::snprintf(nameBuf, sizeof nameBuf, "%s", l.name.c_str()); }
            }
            if (active) ImGui::PopStyleColor();
            if (tipHover()) ImGui::SetTooltip(active ? "New parts go into this layer.  Double-click: rename it." : "Click: new parts go here.  Double-click: rename it.");
        }
        ImGui::SameLine();
        if (ImGui::SmallButton(ICON_FA_CROSSHAIRS)) {   // work on this one: it's shown and unlocked, the rest faint
            for (auto& o : D.layers) { bool me = o.id == l.id; o.visible = true; o.faint = !me; if (me) o.locked = false; }
            A.activeLayer = l.id; changed = true;
        }
        if (tipHover()) ImGui::SetTooltip("Work on this layer only: the others go faint (see-through, can't be picked). Show everything brings them back.");
        ImGui::SameLine();
        ImGui::BeginDisabled(!haveSel || selLayer == l.id);
        if (ImGui::SmallButton(ICON_FA_ARROW_RIGHT_TO_BRACKET)) {   // the selected part (and its welded piece) into this layer
            std::string w = D.bodies[A.sel.idx].weld;
            for (auto& b : D.bodies) if (&b == &D.bodies[A.sel.idx] || (!w.empty() && b.weld == w)) b.edLayer = l.id;
            changed = true;
        }
        ImGui::EndDisabled();
        if (tipHover()) ImGui::SetTooltip(haveSel ? ("Move " + D.bodies[A.sel.idx].name + " (and anything welded to it) into " + l.name).c_str() : "Select a part, then click here to move it into this layer");
        if (isOpen) {
            ImGui::Indent(22 * S());
            if (parts.empty()) ImGui::TextDisabled("(no parts)");
            for (int k : parts) {
                ImGui::PushID(k);
                bool pick = partPickable(D, D.bodies[k]);
                if (!pick) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
                if (ImGui::Selectable(D.bodies[k].name.c_str(), haveSel && A.sel.idx == k)) {
                    if (pick) { A.sel = {1, k, -1}; A.selVs.clear(); }
                    else toast("That part's layer is hidden, faint or locked: show it or unlock it to pick it.");
                }
                if (!pick) ImGui::PopStyleColor();
                ImGui::PopID();
            }
            ImGui::Unindent(22 * S());
        }
        ImGui::PopID();
    }
    ImGui::Dummy({0, 6 * S()});
    float half = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2;
    if (ImGui::Button(ICON_FA_PLUS "  New layer", {half, 0})) {
        int id = 1; for (auto& l : D.layers) id = std::max(id, l.id + 1);
        EdLayer l; l.id = id; l.name = D.layers.size() == 1 ? "Internals" : D.layers.size() == 2 ? "Receiver" : "Layer " + std::to_string(id);
        D.layers.push_back(l);
        A.activeLayer = id; changed = true;
        if (haveSel) toast("New layer " + l.name + ". Use " ICON_FA_ARROW_RIGHT_TO_BRACKET " on its row to move the selected part into it.");
    }
    ImGui::SameLine();
    if (ImGui::Button("Show everything", {half, 0})) { for (auto& l : D.layers) { l.visible = true; l.locked = false; l.faint = false; } changed = true; }
    if (tipHover()) ImGui::SetTooltip("Every layer shown fully and unlocked");
    ImGui::BeginDisabled(A.activeLayer == 0);
    if (ImGui::Button("Delete the orange layer", {-1, 0})) {   // its parts go to Main
        int id = A.activeLayer;
        for (auto& b : D.bodies) if (b.edLayer == id) b.edLayer = 0;
        D.layers.erase(std::remove_if(D.layers.begin(), D.layers.end(), [&](const EdLayer& l) { return l.id == id; }), D.layers.end());
        A.activeLayer = 0; changed = true;
    }
    ImGui::EndDisabled();
    if (tipHover()) ImGui::SetTooltip("Removes the orange layer; its parts go back to Main (nothing is deleted).");
    muted(ICON_FA_EYE " shown, " ICON_FA_EYE_LOW_VISION " faint, " ICON_FA_EYE_SLASH " hidden.  " ICON_FA_CROSSHAIRS " work on that layer only.  " ICON_FA_ARROW_RIGHT_TO_BRACKET " move the selected part there.");
    if (changed) {
        if (A.sel.kind == 1 && A.sel.idx < (int)D.bodies.size() && !partPickable(D, D.bodies[A.sel.idx])) A.sel = {};
        commit();
    }
}

// ---------------------------------------------------------------- the Look tab (0.10.9)
// (the owner's friend, a 3D modeller: "texturing and material should be subdivided, it's too dense; they should be
// their own tab") the selected part's colour, material, finish, wear, surface and glow, each in its own section
// (0.10.11, the owner's: "the selection system how Sprocket does it: points, edges and faces in the right side menu")
// What a click in the view picks with the Move tool. Picking one switches to Move.
static void selectModeStrip() {
    struct M { const char* icon; const char* name; const char* tip; } ms[4] = {
        {ICON_FA_CUBE, "Part", "Click a part to pick it, drag it to move it (its welded piece comes along).\nThe arrows on it move it along, up, or across the gun (its Z offset)."},
        {ICON_FA_CIRCLE_DOT, "Points", "Pick the selected part's corners: click one, Shift-click to add more,\nor drag a box over them. Drag a picked one to move them all."},
        {ICON_FA_DRAW_POLYGON, "Edges", "Pick the selected part's edges: click one, Shift-click to add more,\nor drag a box over them. Drag a picked one to move them all. Ctrl-drag one edge pulls out a new step."},
        {ICON_FA_SQUARE, "Faces", "Pick the selected part's faces: click one, Shift-click to add more,\nor drag a box over its sides. Drag a picked face to push or pull them all together. Ctrl-drag extrudes one."}};
    float sp = 3 * S(), w = (ImGui::GetContentRegionAvail().x - 3 * sp) / 4;
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {sp, sp});
    for (int k = 0; k < 4; k++) {
        if (k) ImGui::SameLine(0, sp);
        bool on = A.tool == Tool::Select && !A.rotateMode && A.selMode == k;
        if (tutAnchorAfter(tileButton(ms[k].icon, ms[k].name, w, on), (std::string("sel:") + ms[k].name).c_str())) {
            A.tool = Tool::Select; A.rotateMode = false; A.selMode = k;
            A.selEdges.clear(); A.selFaces.clear(); A.selVs.clear();
            if (k > 0 && A.sel.kind != 1) toast(std::string("Click a part first, then pick its ") + (k == 1 ? "points." : k == 2 ? "edges." : "faces."));
        }
        if (tipHover()) ImGui::SetTooltip("%s", ms[k].tip);
    }
    ImGui::PopStyleVar();
    ImGui::Dummy({0, 2 * S()});
}
static void lookTab() {
    auto& D = A.design;
    if (!(A.sel.kind == 1 && A.sel.idx >= 0 && A.sel.idx < (int)D.bodies.size())) {
        ImGui::Dummy({0, 8 * S()});
        ImGui::PushFont(gFontBold, 16.0f); ImGui::TextUnformatted("Nothing selected"); ImGui::PopFont();
        muted("Click a part to choose its colour, material, finish, wear and glow.");
        bool anyWorn = false;
        for (auto& q : D.bodies) anyWorn |= q.wear > 0;
        const char* what = D.attach.on ? "attachment" : "gun";   // (0.10.9: the attachment designer has this tab too)
        if (section(D.attach.on ? "The whole attachment" : "The whole gun", true)) {
            if (ImGui::Button(ICON_FA_WAND_MAGIC_SPARKLES "  Smooth shading on every part", {-1, 0})) { for (auto& q : D.bodies) if (q.shade <= 0) q.shade = 40; editedAny = true; }
            ImGui::BeginDisabled(!anyWorn);
            if (ImGui::Button(TextFormat(ICON_FA_SOAP "  Clean the %s (no rust or grime)", what), {-1, 0})) { for (auto& q : D.bodies) q.wear = 0; editedAny = true; toast("Cleaned: every part like new."); }
            ImGui::EndDisabled();
        }
        return;
    }
    BodyDef& b = D.bodies[A.sel.idx];
    auto piece = weldedWith(D, A.sel.idx);
    const MaterialInfo& mt = materialOf(b.material);
    ImGui::Dummy({0, 2 * S()});
    ImGui::PushFont(gFontBold, 16.0f); ImGui::TextUnformatted((b.name.empty() ? std::string("This part") : b.name).c_str()); ImGui::PopFont();
    if (piece.size() > 1) muted("One of a welded piece of %d parts: the buttons marked Whole piece do them all.", (int)piece.size());

    if (tutAnchorAfter(section("Colour", true), "look:colour")) {
        Color c = hexColor(b.color);
        float col[3] = {c.r / 255.f, c.g / 255.f, c.b / 255.f};
        prop("Colour", "The part's paint. A finish picture is tinted by it.");
        if (ImGui::ColorEdit3("##lookcol", col, ImGuiColorEditFlags_NoInputs)) { b.color = colorHex(col); editedAny = true; }
        ImGui::SameLine();
        if (ImGui::Button(TextFormat("As %s looks##usual", mt.name), {-1, 0})) { b.color = mt.color; editedAny = true; }
        if (tipHover()) ImGui::SetTooltip("Its material's usual colour.");
        if (piece.size() > 1 && ImGui::Button("Paint the whole piece this colour", {-1, 0})) { for (int k : piece) D.bodies[k].color = b.color; editedAny = true; }
    }

    if (tutAnchorAfter(section("Material", true), "look:material")) {
        prop("Made of", "What the part is made of. It sets how heavy the part is (and so how the gun kicks and how fast its parts move),\nhow it slides against other parts, and what it costs to make in career mode.");
        if (ImGui::BeginCombo("##material", mt.name)) {
            for (auto& m : materials()) {
                if (m.space && !D.energy.on && &m != &mt) continue;   // (space-age materials: for energy weapons)
                if (ImGui::Selectable(m.name, &m == &mt)) {
                    b.material = std::string(m.id) == "steel" ? "" : m.id; editedAny = true;
                    std::string id = m.id;
                    if ((id == "glass" || id == "clear") && b.opacity > 0.99) { b.opacity = id == "glass" ? 0.25 : 0.4; b.color = m.color; b.texture.clear(); }   // (clear things look clear)
                }
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s\n%.2f g/cm3, %s against steel.", m.tip, m.density,
                                                            m.friction > 1.5 ? "grips" : m.friction > 1.05 ? "rubs a little harder" : m.friction < 0.95 ? "slides easily" : "slides as steel does");
            }
            ImGui::EndCombo();
        }
        muted("%.2f g/cm3, %s against steel.", mt.density, mt.friction > 1.5 ? "grips" : mt.friction > 1.05 ? "rubs a little harder" : mt.friction < 0.95 ? "slides easily" : "slides as steel does");
        if (piece.size() > 1 && ImGui::Button(TextFormat("Make the whole piece %s (%d parts)", mt.name, (int)piece.size()), {-1, 0})) {
            for (int k : piece) D.bodies[k].material = b.material;
            editedAny = true;
            toast(std::string("The whole piece is ") + mt.name + " now.");
        }
    }

    if (section("Finish", true)) {   // a picture laid over it (wood grains, brushed metal, stippling...), tinted by its colour
        tutAnchor("part:surface");
        std::string wasTex = b.texture;
        Color pc = hexColor(b.color);
        int wk = wearKind(b.material);   // (the group to open on: what it's made of)
        const char* grp = wk <= 2 ? "Metal" : wk == 3 ? "Wood" : b.material == "rubber" ? "Rubber" : "Polymer";
        bool picked = finishTiles(b.texture, IM_COL32(pc.r, pc.g, pc.b, 255), grp);
        if (picked) {
            editedAny = true;
            for (auto& bt : builtinTextures()) if (bt.file == b.texture && bt.file != wasTex) {
                b.texScale = bt.scale;
                bool own = bt.file == "builtin:black_polymer";
                std::string oc = ownFinishColour(bt.file);   // (0.10.15: tinted like the others; picked, the part takes its usual colour)
                if (!oc.empty()) b.color = oc;
                else if (own) { b.color = "#ffffff"; toast("The part's colour is set to white so the finish shows true. Pick a colour to tint it."); }
                else if (b.color == "#ffffff") b.color = mt.color;   // (a grey grain on a white part: the material's own colour)
            }
        }
        if (!b.texture.empty()) {
            pNumU("Picture size", b.texScale, 5, Q::Length, -1, "How big one copy of the picture is before it repeats.");
            b.texScale = std::clamp(b.texScale, 1.0, 5000.0);
            {   // (0.10.15, the owner's: "can you make it so I can rotate textures?")
                prop("Picture angle", "Turns the picture on the part: the grain or pattern along the part, across it, or at any angle.");
                float ang = (float)b.texAngle;
                float bw = ImGui::GetFrameHeight() * 1.6f;
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 2 * (bw + ImGui::GetStyle().ItemSpacing.x));
                if (ImGui::SliderFloat("##texang", &ang, -180, 180, "%.0f\xC2\xB0")) { b.texAngle = std::round(ang); editedAny = true; }
                if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) { b.texAngle = 0; editedAny = true; }
                ImGui::SameLine();
                if (ImGui::Button("0##ta0", {bw, 0})) { b.texAngle = 0; editedAny = true; }
                if (tipHover()) ImGui::SetTooltip("Back as it was");
                ImGui::SameLine();
                if (ImGui::Button("90##ta90", {bw, 0})) { b.texAngle = std::remainder(b.texAngle + 90, 360.0); editedAny = true; }
                if (tipHover()) ImGui::SetTooltip("A quarter turn");
            }
            float r = (float)(b.bump * 100);
            prop("Relief", "How deep the finish's grain, stippling or machining looks: the light catches its ridges and hollows.\n0: flat, like a printed picture. Looks only.");
            ImGui::SetNextItemWidth(-1);
            if (ImGui::SliderFloat("##bump", &r, 0, 100, r < 0.5f ? "Flat" : "%.0f%%")) { b.bump = std::clamp(r / 100.0, 0.0, 1.0); editedAny = true; }
            if (piece.size() > 1 && ImGui::Button("The whole piece this finish", {-1, 0})) {
                for (int k : piece) { auto& q = D.bodies[k]; q.texture = b.texture; q.texScale = b.texScale; q.texAngle = b.texAngle; q.bump = b.bump; }
                editedAny = true;
            }
        }
    }

    if (tutAnchorAfter(section("Rust and grime", b.wear > 0), "look:wear")) {   // (0.9.30) a neglected gun, a customer's gun in for cleaning, or just a style
        static const char* HOW[6] = {"Steel rusts: brown blotches, pits, scratches through to bare metal. Rust also makes it grip harder.",
                                     "Copper and its alloys darken and go green. A little grippier.",
                                     "Aluminum and titanium go dull with a white bloom, and scratch.",
                                     "Wood gets scratched, dented, pitted and split along the grain.",
                                     "Plastics fade, scratch white, pit and craze with cracks.",
                                     "Glass gets grimy and scratched."};
        float pct = (float)(b.wear * 100);
        prop("How worn");
        if (ImGui::SliderFloat("##wear", &pct, 0, 100, pct < 0.5f ? "Clean" : "%.0f%%")) { b.wear = std::clamp(std::round(pct / 5) * 0.05, 0.0, 1.0); editedAny = true; }
        muted("%s", HOW[wearKind(b.material)]);
        float w3 = (ImGui::GetContentRegionAvail().x - 2 * ImGui::GetStyle().ItemSpacing.x) / 3;
        ImGui::BeginDisabled(piece.size() < 2);
        if (ImGui::Button("Whole piece##wrp", {w3, 0})) { for (int k : piece) D.bodies[k].wear = b.wear; editedAny = true; }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button(D.attach.on ? "All of it##wrg" : "Whole gun##wrg", {w3, 0})) { for (auto& q : D.bodies) q.wear = b.wear; editedAny = true; }
        if (tipHover()) ImGui::SetTooltip(D.attach.on ? "Every part of the attachment as worn as this one" : "Every part of the gun as worn as this one");
        ImGui::SameLine();
        if (ImGui::Button(D.attach.on ? "Clean it all##wrc" : "Clean gun##wrc", {w3, 0})) {
            int n = 0;
            for (auto& q : D.bodies) if (q.wear > 0) { q.wear = 0; n++; }
            if (n) { editedAny = true; toast("Cleaned: " + std::to_string(n) + " parts like new."); }
        }
        if (tipHover()) ImGui::SetTooltip("Take the rust and grime off every part");
    }

    if (section("Surface", b.opacity < 1 || b.shade > 0)) {
        float pct = (float)(b.opacity * 100);
        prop("Opacity", "How solid it looks. Lower it for glass, a see-through magazine, a window: what's behind and inside shows through.\nLooks only: it doesn't change how it moves or collides.");
        ImGui::SetNextItemWidth(-1);
        if (ImGui::SliderFloat("##opacity", &pct, 5, 100, "%.0f%%")) { b.opacity = std::clamp(pct / 100.0, 0.05, 1.0); editedAny = true; }
        bool on = b.shade > 0;
        if (pCheck("Smooth shading", on, "Lights the part as a smooth surface where its faces meet at a gentle angle,\nso curves and 3D-shaped parts look round instead of faceted. Corners sharper than\nthe angle below stay crisp. Looks only.")) { b.shade = on ? 40 : 0; editedAny = true; }
        if (b.shade > 0) {
            float ang = (float)b.shade;
            prop("Corners sharper than", "Faces meeting at more than this angle keep a crisp edge between them.");
            ImGui::SetNextItemWidth(-1);
            if (ImGui::SliderFloat("##shadeang", &ang, 5, 90, "%.0f\xc2\xb0")) { b.shade = ang; editedAny = true; }
        }
        float w2 = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2;
        if (ImGui::Button("Smooth the whole piece##shp", {w2, 0})) { for (int k : piece) D.bodies[k].shade = b.shade > 0 ? b.shade : 40; editedAny = true; }
        ImGui::SameLine();
        if (ImGui::Button("Smooth every part##sha", {w2, 0})) { double v = b.shade > 0 ? b.shade : 40; for (auto& q : D.bodies) q.shade = v; editedAny = true; }
    }

    if (!b.magazine && tutAnchorAfter(section("Glow", b.glows), "look:glow")) {
        pCheck("It glows", b.glows, "Tritium, glow paint: it shines by itself in its own colour, day or night: tritium sight dots, glow paint, lit strips.\n"
                                    "It also casts a little light round it in the dark (on the range).");
        if (b.glows) {
                    if (colorRow("Glow colour", "##glowcol", b.glowColor)) editedAny = true;
                    const struct { const char* name; unsigned c; } kinds[] = {{"Tritium green", 0x46FF6EFF}, {"Yellow-green", 0xC8FF3CFF}, {"Orange", 0xFF8C28FF}, {"Ice blue", 0x5AC8FFFF}, {"Red", 0xFF3C3CFF}};
                    for (int i = 0; i < 5; i++) {
                        if (i) ImGui::SameLine(0, 2 * S());
                        ImVec4 cv{((kinds[i].c >> 24) & 255) / 255.f, ((kinds[i].c >> 16) & 255) / 255.f, ((kinds[i].c >> 8) & 255) / 255.f, 1};
                        if (ImGui::ColorButton(TextFormat("%s##gk%d", kinds[i].name, i), cv, 0, {18 * S(), 18 * S()})) { b.glowColor = kinds[i].c; editedAny = true; }
                    }
                    float lt = (float)(b.glowLight * 100);
                    prop("Light it gives", "How much it lights what's round it in the dark. 0: it only glows itself.");
                    ImGui::SetNextItemWidth(-1);
                    if (ImGui::SliderFloat("##glowlight", &lt, 0, 100, "%.0f%%")) { b.glowLight = lt / 100.0; editedAny = true; }
                    ImGui::Unindent(8 * S());
        }
    }
}

void buildPanel() {
    panelHeader();
    auto& D = A.design;
    // jump to Inspect whenever something new is picked in the view
    static int lastKind = 0, lastIdx = -1;
    bool newSel = A.sel.kind != 0 && (A.sel.kind != lastKind || A.sel.idx != lastIdx) && !gPickedInOutline;
    gPickedInOutline = false;
    lastKind = A.sel.kind; lastIdx = A.sel.idx;
    ImGui::Dummy({0, 2 * S()});
    static bool envTab = false;
    if (!envTab) { envTab = true; if (std::getenv("GUNSMITH_TAB")) gPanelTab = std::atoi(std::getenv("GUNSMITH_TAB")); }  // (automated screenshots)
    auto tabFlag = [&](int i) { if (gPanelTab == i) { gPanelTab = -1; return (int)ImGuiTabItemFlags_SetSelected; } return 0; };
    // (0.10.9, the owner's friend) tabs: Part (what it is, how it moves, size, mirror), Look (colour, material, finish,
    // wear, glow), Operation (barrel, cartridge, feeding and the magazine, fire control, gas, sights), Bolt, Parts, Layers
    const bool magAttach = D.attach.on && D.attach.job == "magazine";
    if (gPanelTab == 4 && !D.energy.on) gPanelTab = 2;
    if (gPanelTab == 5 && !D.attach.on && !D.energy.on) { gPanelTab = 2; gOpenBolt = true; }   // (the Bolt tab is a section of Operation now, 0.10.15)
    if (A.mode == Mode::Build) selectModeStrip();
    static int curTab = 0;
    if (ImGui::BeginTabBar("##designtabs", ImGuiTabBarFlags_FittingPolicyResizeDown)) {
        bool inspOpen = ImGui::BeginTabItem("Part###Inspect", nullptr, (newSel && curTab != 6 ? ImGuiTabItemFlags_SetSelected : 0) | tabFlag(0));
        tutAnchor("tab:Inspect");
        if (inspOpen) {
            curTab = 0;
            ImGui::BeginChild("##inspect", {0, 0});
            if (A.tool == Tool::Carve) carveToolPanel();
            if (A.tool == Tool::Engrave) engraveToolPanel();
            if (A.tool == Tool::Scale) scaleToolPanel();
            if (A.tool == Tool::Mesh) meshToolPanel();
            if (A.tool == Tool::Measure || (A.measureKeep && A.measured)) measureToolPanel();
            if (A.sel.kind == 1 && A.sel.idx < (int)D.bodies.size()) { pickedCard(); if (A.sel.kind == 1 && A.sel.idx < (int)D.bodies.size()) inspectPart(D.bodies[A.sel.idx]); }
            else if (A.sel.kind == 2 && A.sel.idx < (int)D.joints.size()) inspectJoint(D.joints[A.sel.idx]);
            else {
                ImGui::Dummy({0, 8 * S()});
                ImGui::TextUnformatted("Nothing selected");
                muted("Click a part or a joint in the view, or pick one from the Parts tab.");
                ImGui::Dummy({0, 8 * S()});
                ImGui::PushFont(gFontBold, 15.0f); ImGui::TextUnformatted("Where it's held"); ImGui::PopFont();
                heldSummary();
            }
            ImGui::EndChild();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Look###Look", nullptr, tabFlag(6))) {
            curTab = 6;
            tutAnchor("tab:Look");
            ImGui::BeginChild("##look", {0, 0}); lookTab(); ImGui::EndChild(); ImGui::EndTabItem();
        } else tutAnchor("tab:Look");
        if (D.energy.on) {   // an energy weapon: how it shoots, instead of a firing system
            bool enOpen = ImGui::BeginTabItem("Energy", nullptr, tabFlag(2)); tutAnchor("tab:Energy");
            if (enOpen) { curTab = 2; ImGui::BeginChild("##energy", {0, 0}); energyTab(); ImGui::EndChild(); ImGui::EndTabItem(); }
        } else if (D.attach.on) {   // an attachment: what it is and how it mounts, instead of a firing system
            bool attOpen = ImGui::BeginTabItem("Attachment", nullptr, tabFlag(2)); tutAnchor("tab:Attachment");
            if (attOpen) {
                curTab = 2; ImGui::BeginChild("##attach", {0, 0}); attachmentTab();
                if (magAttach && section("Magazine", true)) magazineTab();   // (0.10.9: its own Mag tab before; one place, as a gun's Operation tab)
                ImGui::EndChild(); ImGui::EndTabItem();
            }
        } else {
            bool fireOpen = ImGui::BeginTabItem("Operation###Firing", nullptr, tabFlag(2)); tutAnchor("tab:Firing");
            if (fireOpen) { curTab = 2; ImGui::BeginChild("##firing", {0, 0}); firingTab(); ImGui::EndChild(); ImGui::EndTabItem(); }
        }
        bool outOpen = ImGui::BeginTabItem("Parts###Outline", nullptr, tabFlag(1)); tutAnchor("tab:Outline");
        if (outOpen) { curTab = 1; outlineTab(); ImGui::EndTabItem(); }
        if (tutAnchorAfter(ImGui::BeginTabItem("Layers", nullptr, tabFlag(3)), "tab:Layers")) { curTab = 3; ImGui::BeginChild("##layers", {0, 0}); layersTab(); ImGui::EndChild(); ImGui::EndTabItem(); }
        ImGui::EndTabBar();
    }
    ImGui::PopItemWidth();
    ImGui::End();
}
