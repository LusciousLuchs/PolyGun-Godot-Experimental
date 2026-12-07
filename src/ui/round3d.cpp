// PolyGun - the round designer in 3D (0.10.17, the owner's: "a more advanced 3D cartridge designer, not replacing the 2D
// one, for making new round types", so people can start making bigger weapons).
//
// The same cartridge as the flat designer (A.editCart), turned in 3D: orbit it, cut it in half to see what's inside
// (case wall, powder, the projectile's core, explosive and fuze, a rocket's motor grain), and drag handles on its outline
// (rim, base, shoulder, neck, case mouth, bullet, nose, tip, fins, a drawn nose's corners). The view is drawn into a
// picture before the panels each frame (round3dRender) and shown in the window (round3dWindow).
#include "app/app.hpp"
#include "app/gfx.hpp"
#include "app/render.hpp"
#include "app/settings.hpp"
#include "app/units.hpp"
#include "ui/ui.hpp"
#include "imgui.h"
#include "raymath.h"
#include "rlgl.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace {
struct RHandle { int id; double x, r; const char* name; };
struct State {
    RenderTexture2D rt{};
    int w = 0, h = 0, wantW = 640, wantH = 480;
    float yaw = 0.55f, pitch = 0.32f, zoom = 1;
    bool cut = true, compare = true;
    Camera3D cam{};
    Matrix M = MatrixIdentity();      // the round's frame: turned about its axis so its cut faces the eye
    std::vector<RHandle> handles;
    std::vector<Vector2> screen;      // the handles in the picture, pixels
    int hot = -1, drag = -1;
    bool orbiting = false;
} gR;

float S() { return CFG.uiScale; }

std::vector<RHandle> handlesOf(const Cartridge& c) {
    std::vector<RHandle> v;
    bool shell = c.kind == "shotshell", block = c.burnsAway();
    double R = c.bulletDia / 2;
    if (!block) v.push_back({0, c.rimThick * 0.5, c.rimDia / 2, "Rim"});
    v.push_back({1, std::max(c.rimThick + 1, c.shoulderAt * 0.35), c.baseDia / 2, c.rocket() ? "Motor diameter" : "Base"});
    if (!shell && !c.rocket()) {
        v.push_back({2, c.shoulderAt, c.shoulderDia / 2, "Shoulder"});
        if (c.shoulderAt < c.caseLen - 1) v.push_back({3, c.shoulderAt + (c.caseLen - c.shoulderAt) * 0.7, c.neckDia / 2, "Neck"});
    }
    v.push_back({4, c.caseLen, (shell || c.rocket() ? c.baseDia : c.neckDia) / 2 + 0.01, shell ? "Length" : c.rocket() ? "Motor length" : "Case mouth"});
    if (shell) return v;
    double nose = c.nose == "custom" || c.nose == "ball" || c.nose == "wadcutter" ? 0 : c.noseLen;
    v.push_back({5, c.oal, 0, "Tip (overall length)"});
    v.push_back({6, std::max(c.caseLen, c.oal - std::max(nose, R * 0.2)), R, c.rocket() ? "Warhead diameter" : "Diameter"});
    if (nose > 0) v.push_back({7, c.oal - nose * 0.5, R * 0.8, "Nose length"});
    if (c.fins > 0) {
        std::vector<FinBox> f; roundFinBoxes(c, f);
        if (!f.empty()) v.push_back({8, f[0].x + f[0].len / 2, c.finSpanMM() / 2, "Fins (length, span)"});
    }
    if (c.nose == "custom") {
        double xb = bulletBase(c);
        for (size_t i = 0; i < c.custom.size(); i++) v.push_back({100 + (int)i, xb + c.custom[i].x, c.custom[i].y, "Nose corner"});
    }
    return v;
}
void applyDrag(Cartridge& c, int id, double x, double r) {
    r = std::max(0.0, r);
    switch (id) {
    case 0: c.rimDia = std::max(1.0, 2 * r); break;
    case 1: c.baseDia = std::max(1.0, 2 * r); if (c.burnsAway()) c.rimDia = c.baseDia; if (c.rocket()) c.shoulderDia = c.neckDia = c.baseDia; break;
    case 2: c.shoulderAt = std::clamp(x, 1.0, c.caseLen); c.shoulderDia = std::max(1.0, 2 * r); break;
    case 3: c.neckDia = std::max(c.bulletDia * 0.5, 2 * r); break;
    case 4: c.caseLen = std::max(3.0, x); c.shoulderAt = std::min(c.shoulderAt, c.caseLen); if (c.rocket() || c.kind == "shotshell") { c.shoulderAt = c.caseLen; c.oal = std::max(c.oal, c.caseLen + 1); } break;
    case 5: c.oal = std::max(c.caseLen + 1, x); break;
    case 6: c.bulletDia = std::max(0.5, 2 * r); break;
    case 7: c.noseLen = std::clamp(2 * (c.oal - x), 0.5, c.oal - c.caseLen + 2); break;
    case 8: {
        std::vector<FinBox> f; roundFinBoxes(c, f);
        double x0 = f.empty() ? 0 : f[0].x - f[0].len / 2;
        c.finSpan = std::max(1.0, 2 * r); c.finChord = std::max(0.5, x - x0); break;
    }
    default:
        if (id >= 100 && id - 100 < (int)c.custom.size()) {
            V2& q = c.custom[id - 100];
            double xb = bulletBase(c);
            q.y = std::clamp(r, 0.0, c.bulletDia * 0.75);
            if (id > 100) q.x = std::clamp(x - xb, 0.0, c.oal - xb + 2);
        }
    }
    if (c.massFromShape && c.nose != "auto") c.bulletMass = std::round(bulletShapeMass(c) * 100) / 100;
}
double roundLen(const Cartridge& c) { return std::max(c.oal, c.caseLen); }
double roundRad(const Cartridge& c) {
    double r = std::max({c.rimDia, c.baseDia, c.bulletDia}) / 2;
    if (c.fins > 0) r = std::max(r, c.finSpanMM() / 2);
    return r;
}
}  // namespace

void round3dRender() {
    if (!A.showRound3D || A.mode != Mode::Build) { if (gR.rt.id) { UnloadRenderTexture(gR.rt); gR.rt = {}; gR.w = gR.h = 0; } return; }
    int w = std::max(64, gR.wantW), h = std::max(64, gR.wantH);
    if (w != gR.w || h != gR.h) { if (gR.rt.id) UnloadRenderTexture(gR.rt); gR.rt = LoadRenderTexture(w, h); gR.w = w; gR.h = h; }
    const Cartridge& c = A.editCart;
    double L = roundLen(c), Rr = roundRad(c);
    Vector3 tgt{(float)(L / 2 * U), 0, 0};
    float aspect = (float)w / h;
    double span = std::max(L * 1.15 / std::min(1.f, aspect), Rr * 2 * 3.0);   // (the whole round across the picture, with room)
    float dist = (float)(span * U / (2 * std::tan(15 * DEG2RAD)) / gR.zoom) + 0.5f;
    Camera3D& cam = gR.cam;
    cam.target = tgt;
    cam.position = {tgt.x + dist * std::cos(gR.pitch) * std::sin(gR.yaw), dist * std::sin(gR.pitch), dist * std::cos(gR.pitch) * std::cos(gR.yaw)};
    cam.up = {0, 1, 0}; cam.fovy = 30; cam.projection = CAMERA_PERSPECTIVE;
    // turn the round about its own axis so the cut (its +z side) faces the eye
    float cy = cam.position.y - tgt.y, cz = cam.position.z - tgt.z;
    gR.M = MatrixRotateX(std::atan2(-cy, cz));
    BeginTextureMode(gR.rt);
    ClearBackground(Color{24, 27, 33, 255});
    BeginMode3D(cam);
    {   // (the workshop's own light; only the eye moves)
        float vp[3] = {cam.position.x, cam.position.y, cam.position.z};
        SetShaderValue(G.lit, G.locView, vp, SHADER_UNIFORM_VEC3);
    }
    drawRoundModel(c, gR.M, gR.cut);
    if (gR.compare && c.name != cartridgePresets()[0].name) {   // a 9 mm round beside it, for size
        const Cartridge& p = cartridgePresets()[0];
        Matrix M2 = MatrixMultiply(gR.M, MatrixTranslate(0, -(float)((Rr + p.rimDia / 2 + std::max(4.0, Rr * 0.4)) * U), 0));
        drawRoundModel(p, M2, false);
    }
    {   // a ruler under it: a tick every round number of mm
        double step = L > 600 ? 100 : L > 160 ? 50 : L > 60 ? 10 : 5;
        float y = -(float)((Rr + (gR.compare ? 26 + Rr * 0.4 : 4)) * U);
        Color col{150, 158, 172, 200};
        auto P = [&](double x, float yy) { return Vector3Transform({(float)(x * U), yy, 0}, gR.M); };
        DrawLine3D(P(0, y), P(L, y), col);
        for (double x = 0; x <= L + 1e-6; x += step) DrawLine3D(P(x, y), P(x, y - (float)(Rr * 0.12 * U) - 0.05f), col);
    }
    EndMode3D();
    EndTextureMode();
    gR.handles = handlesOf(c);
    gR.screen.clear();
    for (auto& hd : gR.handles) gR.screen.push_back(GetWorldToScreenEx(Vector3Transform({(float)(hd.x * U), (float)(hd.r * U), 0}, gR.M), cam, w, h));
}

void round3dWindow() {
    if (!A.showRound3D) return;
    ImGui::SetNextWindowSize({1040 * S(), 660 * S()}, ImGuiCond_Appearing);
    ImGui::SetNextWindowPos({(float)A.vw / 2 - 520 * S(), TOOLBAR_H + 30 * S()}, ImGuiCond_Appearing);
    if (!ImGui::Begin("Round designer (3D)", &A.showRound3D, ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse)) { ImGui::End(); return; }
    Cartridge& c = A.editCart;
    float panelW = 360 * S();
    ImVec2 avail = ImGui::GetContentRegionAvail();
    float vw = std::max(200.f, avail.x - panelW - ImGui::GetStyle().ItemSpacing.x), vh = std::max(200.f, avail.y);
    // the view
    ImGui::BeginGroup();
    {
        if (ImGui::Checkbox("Cut away", &gR.cut)) {}
        if (tipHover()) ImGui::SetTooltip("Half of it taken away to show what's inside: case wall, powder, the projectile's core, explosive and fuze, a rocket's motor.");
        ImGui::SameLine();
        ImGui::Checkbox("A 9 mm round beside it", &gR.compare);
        ImGui::SameLine();
        if (ImGui::SmallButton("Side on")) { gR.yaw = 0; gR.pitch = 0; }
        ImGui::SameLine();
        if (ImGui::SmallButton("Reset view")) { gR.yaw = 0.55f; gR.pitch = 0.32f; gR.zoom = 1; }
        float th = ImGui::GetFrameHeightWithSpacing();
        ImVec2 p0 = ImGui::GetCursorScreenPos();
        float iw = vw, ih = std::max(160.f, vh - th - 22 * S());
        gR.wantW = (int)iw; gR.wantH = (int)ih;
        if (gR.rt.id && gR.w > 0) ImGui::Image((ImTextureID)(intptr_t)gR.rt.texture.id, {iw, ih}, {0, 1}, {1, 0});
        else ImGui::Dummy({iw, ih});
        bool hovered = ImGui::IsItemHovered();
        ImVec2 m = ImGui::GetIO().MousePos;
        float sx = gR.w > 0 ? iw / gR.w : 1, sy = gR.h > 0 ? ih / gR.h : 1;
        auto* dl = ImGui::GetWindowDrawList();
        // which handle is under the mouse
        if (gR.drag < 0) {
            gR.hot = -1;
            float best = 10 * S();
            if (hovered)
                for (size_t i = 0; i < gR.screen.size(); i++) {
                    float d = std::hypot(p0.x + gR.screen[i].x * sx - m.x, p0.y + gR.screen[i].y * sy - m.y);
                    if (d < best) { best = d; gR.hot = (int)i; }
                }
        }
        if (hovered && ImGui::IsMouseClicked(0)) { if (gR.hot >= 0) gR.drag = gR.hot; else gR.orbiting = true; }
        if (!ImGui::IsMouseDown(0)) { gR.drag = -1; gR.orbiting = false; }
        if (gR.orbiting) {
            ImVec2 d = ImGui::GetIO().MouseDelta;
            gR.yaw -= d.x * 0.008f; gR.pitch = std::clamp(gR.pitch + d.y * 0.008f, -1.45f, 1.45f);
        }
        if (hovered && ImGui::GetIO().MouseWheel != 0) gR.zoom = std::clamp(gR.zoom * std::pow(1.15f, ImGui::GetIO().MouseWheel), 0.3f, 12.f);
        if (gR.drag >= 0 && gR.drag < (int)gR.handles.size() && gR.w > 0) {
            // the mouse onto the plane through the round's axis that faces the eye (the cut's plane)
            Ray ray = GetScreenToWorldRayEx({(m.x - p0.x) / sx, (m.y - p0.y) / sy}, gR.cam, gR.w, gR.h);
            Vector3 n = Vector3Transform({0, 0, 1}, gR.M);
            float dn = Vector3DotProduct(ray.direction, n);
            if (std::fabs(dn) > 1e-5f) {
                float t = -Vector3DotProduct(ray.position, n) / dn;
                Vector3 hit = Vector3Add(ray.position, Vector3Scale(ray.direction, t));
                Vector3 loc = Vector3Transform(hit, MatrixTranspose(gR.M));   // (a pure turn: its inverse is its transpose)
                applyDrag(c, gR.handles[gR.drag].id, loc.x / U, std::fabs(loc.y) / U);
            }
        }
        // the handles over the picture
        for (size_t i = 0; i < gR.screen.size() && i < gR.handles.size(); i++) {
            ImVec2 q{p0.x + gR.screen[i].x * sx, p0.y + gR.screen[i].y * sy};
            bool on = (int)i == gR.hot || (int)i == gR.drag;
            float r = (on ? 6.5f : 5.f) * S();
            dl->AddCircleFilled(q, r, on ? IM_COL32(255, 205, 60, 255) : IM_COL32(238, 122, 32, 230));
            dl->AddCircle(q, r, IM_COL32(20, 22, 28, 255), 0, 1.5f);
        }
        int show = gR.drag >= 0 ? gR.drag : gR.hot;
        if (show >= 0 && show < (int)gR.handles.size()) {
            const RHandle& hd = gR.handles[show];
            ImVec2 q{p0.x + gR.screen[show].x * sx + 10 * S(), p0.y + gR.screen[show].y * sy - 22 * S()};
            char buf[160];
            std::snprintf(buf, sizeof buf, "%s  %s along, %s across", hd.name, fmtQ(Q::Length, hd.x, 1).c_str(), fmtQ(Q::Length, hd.r * 2, 2).c_str());
            ImVec2 ts = ImGui::CalcTextSize(buf);
            dl->AddRectFilled({q.x - 4, q.y - 2}, {q.x + ts.x + 4, q.y + ts.y + 2}, IM_COL32(16, 18, 24, 220), 3);
            dl->AddText(q, IM_COL32(240, 240, 240, 255), buf);
        }
        char info[200];
        Blast b = blastOf(c);
        std::snprintf(info, sizeof info, "%s   %s long   %s, %s%s", c.name.c_str(), fmtQ(Q::Length, roundLen(c), 1).c_str(), fmtQ(Q::Energy, c.energy()).c_str(), fmtQ(Q::BulletMass, cartridgeMass(c)).c_str(),
                      b.radius > 0 ? TextFormat("   deadly within %.1f m", b.radius) : "");
        ImGui::TextDisabled("%s", info);
        if (tipHover()) ImGui::SetTooltip("Drag the round to turn it, the wheel to zoom. Drag the orange dots to reshape it.");
    }
    ImGui::EndGroup();
    ImGui::SameLine();
    ImGui::BeginChild("##r3dfields", {panelW, 0});
    ImGui::PushItemWidth(-1);
    prop("Start from");
    if (ImGui::BeginCombo("##r3from", "Choose a round...")) {
        for (auto& p : cartridgePresets()) if (ImGui::Selectable(p.name.c_str())) c = p;
        for (auto& p : A.userCarts) if (ImGui::Selectable((p.name + "  (mine)").c_str())) c = p;
        ImGui::EndCombo();
    }
    cartridgeFields(c);
    heavyRoundFields(c);
    cartridgeButtons(c);
    if (ImGui::Button("The flat designer", {-1, 0})) A.showCartDesigner = true;
    ImGui::PopItemWidth();
    ImGui::EndChild();
    ImGui::End();
}
