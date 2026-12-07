// Gunsmith3D - Shared widgets, panel header, hint overlay, theme.
#include <cctype>
#include "app/app.hpp"
#include "app/view.hpp"
#include "ui/ui.hpp"
#include "imgui.h"
#include "rlImGui.h"
#include "app/settings.hpp"
#include "app/units.hpp"
#include "app/usertex.hpp"

#include <algorithm>
#include <cfloat>
#include <cstdlib>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

// ---------------------------------------------------------------- UI helpers
bool editedAny = false;
void markEdit() { if (ImGui::IsItemEdited()) editedAny = true; }
bool inputText(const char* label, std::string& s) {
    char buf[256];
    std::snprintf(buf, sizeof buf, "%s", s.c_str());
    bool ch = ImGui::InputText(label, buf, sizeof buf);
    if (ch) s = buf;
    markEdit();
    return ch;
}
bool bodyCombo(const char* label, std::string& id, bool withWorld) {
    bool ch = false;
    if (ImGui::BeginCombo(label, bname(id).c_str())) {
        if (withWorld && ImGui::Selectable("Ground (fixed)", id == "world")) { id = "world"; ch = true; }
        for (auto& b : A.design.bodies)
            if (ImGui::Selectable((b.name + "##" + b.id).c_str(), id == b.id)) { id = b.id; ch = true; }
        ImGui::EndCombo();
    }
    if (ch) editedAny = true;
    return ch;
}
void numField(const char* label, double& v, double step, const char* fmt) {
    ImGui::InputDouble(label, &v, step, step * 10, fmt);
    markEdit();
}
// Typing into a unit field: the field being typed in, and what's typed so far
static ImGuiID gTypingId = 0;
static char gTyped[96];
static bool gTypingFocus = false;
bool numFieldU(const char* label, double& v, double step, Q q, int decimals, double lo) {
    ImGuiID id = ImGui::GetID(label);
    if (gTypingId == id) {
        // typed in either system ("3/8 in", "9.5 mm", "1 in - 2 mm"); a number alone is in the shown unit
        if (gTypingFocus) { ImGui::SetKeyboardFocusHere(); gTypingFocus = false; }
        ImGui::InputText(label, gTyped, sizeof gTyped, ImGuiInputTextFlags_AutoSelectAll);
        bool done = ImGui::IsItemDeactivated(), ch = false;
        if (done) {
            double nv;
            if (!ImGui::IsKeyPressed(ImGuiKey_Escape) && parseQ(q, gTyped, nv)) { v = std::max(lo, nv); editedAny = true; ch = true; }
            gTypingId = 0;
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Type a value in mm or inches (or both: 1/4 in + 2 mm).\nEnter to set, Esc to cancel.");
        return ch;
    }
    double d = toDisp(q, v), st = niceStep(q, step), dlo = toDisp(q, lo), dhi = 1e9;
    if (std::fabs(d) < 1e-9) d = 0;   // (never "-0.0 mm")
    char fmt[32];
    std::snprintf(fmt, sizeof fmt, "%%.%df %s", decimals >= 0 ? decimals : decimalsOf(q), unitOf(q));
    // drag sideways to scrub the value, or click it (without dragging) to type it
    // (sizes stop at their smallest sensible value, typed or dragged; offsets pass a large negative lo)
    bool ch = ImGui::DragScalar(label, ImGuiDataType_Double, &d, (float)(st * 0.2), &dlo, &dhi, fmt,
                                ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_NoInput);
    if (ch) { v = std::max(lo, fromDisp(q, d)); editedAny = true; }
    float th = ImGui::GetIO().MouseDragThreshold;
    bool click = ImGui::IsItemDeactivated() && ImGui::GetIO().MouseDragMaxDistanceSqr[0] < th * th;
    if (click || (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))) {
        gTypingId = id; gTypingFocus = true;
        std::snprintf(gTyped, sizeof gTyped, "%s", typedQ(q, v, decimals >= 0 ? decimals + 1 : -1).c_str());
    }
    return ch;
}
// Sliders only switch to typing on Ctrl+click; let a double-click do it too. Call right after the slider.
void typeable() {
    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) ImGui::SetKeyboardFocusHere(-1);
}
bool texturePicker(std::string& file) {
    bool ch = false;
    const auto& files = userTextureFiles();
    std::string shown = textureName(file);
    if (ImGui::BeginCombo("##tex", file.empty() ? "Plain (just the colour)" : shown.c_str())) {
        if (ImGui::Selectable("Plain (just the colour)", file.empty())) { file.clear(); ch = true; }
        for (const char* g : {"Metal", "Wood", "Polymer", "Rubber"}) {   // (0.10.3) grouped as the finish tabs are
            ImGui::SeparatorText(g);
            for (auto& b : builtinTextures()) {
                if (b.group != g) continue;
                Texture2D t = userTexture(b.file);
                ImGui::PushID(b.file.c_str());
                rlImGuiImageSize(&t, (int)(18 * CFG.uiScale), (int)(18 * CFG.uiScale));
                ImGui::SameLine();
                if (ImGui::Selectable(b.name.c_str(), b.file == file)) { file = b.file; ch = true; }
                ImGui::PopID();
            }
        }
        if (!files.empty()) ImGui::SeparatorText("Your pictures");
        for (auto& f : files) {
            Texture2D t = userTexture(f);
            ImGui::PushID(f.c_str());
            rlImGuiImageSize(&t, (int)(18 * CFG.uiScale), (int)(18 * CFG.uiScale));
            ImGui::SameLine();
            if (ImGui::Selectable(f.c_str(), f == file)) { file = f; ch = true; }
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    float w2 = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2;
    if (ImGui::Button("Add a picture...", {w2, 0})) {
        std::string p;
        if (pickImageFile(p)) { std::string n = importTexture(p); if (!n.empty()) { file = n; ch = true; } else toast("That file isn't a picture the game can read."); }
    }
    ImGui::SameLine();
    if (ImGui::Button("Open textures folder", {w2, 0})) { scanUserTextures(); openTexturesFolder(); }
    if (tipHover()) ImGui::SetTooltip("Pictures in your Textures folder show up here (.png, .jpg, .bmp, .tga).\nYou can also drag pictures onto the game window.");
    return ch;
}
// (0.9.32, the owner's: "the finish stuff is very hard to read"): the finishes as big swatches in the part's own
// colour, each with its name under it, the picked one ringed; the player's own pictures after them, then the buttons.
bool finishTiles(std::string& file, unsigned int tint, const char* prefer) {
    // (0.10.3, the owner's: "group the built-in textures under rubber, polymer, wood, metal") a tab per group, opening
    // on the group of the finish it has, else the one its material suggests; the player's own pictures in the last tab
    bool ch = false;
    struct T { std::string file, name, label; };
    auto shortName = [](std::string n) {
        size_t c = n.find(": "); if (c != std::string::npos) n = n.substr(c + 2);
        size_t b = n.find(" ("); if (b != std::string::npos) n = n.substr(0, b);
        size_t sl = n.find(" / "); if (sl != std::string::npos) n = n.substr(0, sl);
        size_t g = n.find(" grain"); if (g != std::string::npos && g > 0) n = n.substr(0, g);
        if (n == "Brushed metal") n = "Brushed";
        if (n == "Stained wood") n = "Stained";
        if (n == "Black polymer") n = "Black";
        if (n == "quartersawn") n = "Quarter";
        if (!n.empty()) n[0] = (char)std::toupper((unsigned char)n[0]);
        return n;
    };
    static const char* GROUPS[4] = {"Metal", "Wood", "Polymer", "Rubber"};
    std::string open = prefer ? prefer : "Metal";
    for (auto& b : builtinTextures()) if (b.file == file) open = b.group;
    if (!file.empty() && file.rfind("builtin:", 0) != 0) open = "Yours";
    ImGui::TextColored(colAccent(), "%s", file.empty() ? "Plain: just the colour" : textureName(file).c_str());
    const bool appearing = ImGui::IsWindowAppearing();
    auto grid = [&](const std::vector<T>& tiles) {
        const float sc = CFG.uiScale, gap = 6 * sc;
        const float avail = ImGui::GetContentRegionAvail().x;
        int cols = std::max(2, (int)((avail + gap) / (74 * sc + gap)));
        float side = (avail - gap * (cols - 1)) / cols;
        float lineH = ImGui::GetTextLineHeight();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImU32 accent = ImGui::GetColorU32(colAccent());
        for (size_t i = 0; i < tiles.size(); i++) {
            const T& t = tiles[i];
            if (i % cols) ImGui::SameLine(0, gap);
            ImGui::PushID(t.file.empty() ? "plain" : t.file.c_str());
            ImVec2 p0 = ImGui::GetCursorScreenPos();
            bool pressed = ImGui::InvisibleButton("##fin", {side, side + lineH + 2 * sc});
            bool hov = ImGui::IsItemHovered(), on = t.file == file;
            ImVec2 p1{p0.x + side, p0.y + side};
            if (t.file.empty()) dl->AddRectFilled(p0, p1, tint, 4 * sc);
            else {
                Texture2D tex = userTexture(t.file);
                bool own = t.file == "builtin:black_polymer";   // (a coloured picture: shown as it is; 0.10.15: the wood and blued steel are tinted now)
                std::string oc = ownFinishColour(t.file);   // (and shown in their own colour, which picking them gives the part)
                if (!oc.empty() && tint == IM_COL32(255, 255, 255, 255)) { Color c = hexColor(oc); tint = IM_COL32(c.r, c.g, c.b, 255); }
                dl->AddImageRounded(ImTextureID(tex.id), p0, p1, {0, 0}, {1, 1}, own ? IM_COL32_WHITE : tint, 4 * sc);
            }
            dl->AddRect(p0, p1, on ? accent : hov ? IM_COL32(255, 255, 255, 200) : IM_COL32(0, 0, 0, 120), 4 * sc, 0, on ? 3 * sc : 1.5f * sc);
            std::string lab = t.label;   // the name under it, cut to fit
            while (lab.size() > 2 && ImGui::CalcTextSize(lab.c_str()).x > side) lab = lab.substr(0, lab.size() - 2) + ".";
            float tw = ImGui::CalcTextSize(lab.c_str()).x;
            dl->AddText({p0.x + (side - tw) / 2, p1.y + 1 * sc}, on ? accent : ImGui::GetColorU32(hov ? ImGuiCol_Text : ImGuiCol_TextDisabled), lab.c_str());
            if (hov) ImGui::SetTooltip("%s", t.name.c_str());
            if (pressed && !on) { file = t.file; ch = true; }
            ImGui::PopID();
        }
    };
    if (ImGui::BeginTabBar("##fingroups")) {
        for (const char* g : GROUPS) {
            ImGuiTabItemFlags fl = appearing && open == g ? ImGuiTabItemFlags_SetSelected : 0;
            if (ImGui::BeginTabItem(g, nullptr, fl)) {
                std::vector<T> tiles{{"", "Plain: just the colour", "Plain"}};
                for (auto& b : builtinTextures()) if (b.group == g) tiles.push_back({b.file, b.name, shortName(b.name)});
                grid(tiles);
                ImGui::EndTabItem();
            }
        }
        ImGuiTabItemFlags fl = appearing && open == "Yours" ? ImGuiTabItemFlags_SetSelected : 0;
        if (ImGui::BeginTabItem("Yours", nullptr, fl)) {
            std::vector<T> tiles{{"", "Plain: just the colour", "Plain"}};
            for (auto& f : userTextureFiles()) tiles.push_back({f, f, shortName(f.substr(0, f.find_last_of('.')))});
            grid(tiles);
            if (userTextureFiles().empty()) ImGui::TextDisabled("Your own pictures go here: add one below,\nor drag pictures onto the game window.");
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    float w2 = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2;
    if (ImGui::Button("Add a picture...", {w2, 0})) {
        std::string p;
        if (pickImageFile(p)) { std::string n = importTexture(p); if (!n.empty()) { file = n; ch = true; } else toast("That file isn't a picture the game can read."); }
    }
    ImGui::SameLine();
    if (ImGui::Button("Open textures folder", {w2, 0})) { scanUserTextures(); openTexturesFolder(); }
    if (tipHover()) ImGui::SetTooltip("Pictures in your Textures folder show up here (.png, .jpg, .bmp, .tga).\nYou can also drag pictures onto the game window.");
    return ch;
}
bool tipHover() { return CFG.tooltips && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort); }
ImVec4 colGood() { return CFG.colorblind ? ImVec4(0.45f, 0.68f, 1.0f, 1) : ImVec4(0.47f, 0.84f, 0.65f, 1); }
ImVec4 colBad() { return CFG.colorblind ? ImVec4(1.0f, 0.62f, 0.2f, 1) : ImVec4(1.0f, 0.5f, 0.4f, 1); }
ImVec4 colWarn() { return CFG.colorblind ? ImVec4(0.95f, 0.85f, 0.4f, 1) : ImVec4(1.0f, 0.82f, 0.45f, 1); }
static bool gNeonTheme = false;   // (the Neon career: magenta and cyan on near-black violet)
ImVec4 colAccent() { return gNeonTheme ? ImVec4(1.0f, 0.18f, 0.66f, 1) : ImVec4(0.93f, 0.48f, 0.13f, 1); }
void check(const char* label, bool& v) { ImGui::Checkbox(label, &v); markEdit(); }
bool accentButton(const char* label, bool on, ImVec2 size) {
    if (on) ImGui::PushStyleColor(ImGuiCol_Button, colAccent()), ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
    bool r = ImGui::Button(label, size);
    if (on) ImGui::PopStyleColor(2);
    return r;
}

// mm | in, side by side, for the toolbars: changes what's shown at once (typing takes either, whichever is shown)
bool unitsSwitch(float h) {
    bool ch = false, imp = CFG.units == Units::Imperial;
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {1, 0});
    float w = 34 * CFG.uiScale, y = ImGui::GetCursorPosY();
    const char* ml = CFG.metricLen == 4 ? "m.." : metricLenName(CFG.metricLen);
    if (accentButton(TextFormat("%s##metric", ml), !imp, {w, h})) {
        if (imp) { CFG.units = Units::Metric; ch = true; }
        else ImGui::OpenPopup("##metricLen");
    }
    if (tipHover()) ImGui::SetTooltip("Show measurements in metric (%s, g, m/s). Click again to pick mm, cm, dm, m or by size.\nYou can type any unit into a box: 3/8 in, 4.5 cm, 0.2 m.", ml);
    if (ImGui::BeginPopup("##metricLen")) {
        for (int i = 0; i < 5; i++) {
            const char* names[] = {"Millimetres (mm)", "Centimetres (cm)", "Decimetres (dm)", "Metres (m)", "By size (mm, cm, m)"};
            if (ImGui::Selectable(names[i], CFG.metricLen == i)) { CFG.metricLen = i; ch = true; }
        }
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    ImGui::SetCursorPosY(y);
    if (accentButton("in", imp, {w, h}) && !imp) { CFG.units = Units::Imperial; ch = true; }
    if (tipHover()) ImGui::SetTooltip("Show measurements in imperial (inches, grains, ft/s).\nYou can still type millimetres into any box: 9.5 mm.");
    ImGui::PopStyleVar();
    if (ch) saveSettings();
    return ch;
}

const char* JT_LABEL(const std::string& t) {
    if (t == "pin") return "Pin"; if (t == "weld") return "Weld"; if (t == "track") return "Track / cam slot"; if (t == "spring") return "Spring";
    if (t == "cam") return "Helical cam"; if (t == "lug") return "Locking lugs"; if (t == "latch") return "Catch"; if (t == "magwell") return "Magazine well"; return "?";
}
std::string jointDesc(const JointDef& j) {
    if (j.type == "track") return bname(j.a) + " rides on " + bname(j.b);
    if (j.type == "cam") return bname(j.a) + " turned by " + bname(j.b);
    if (j.type == "lug") return bname(j.a) + " locks into " + bname(j.b);
    if (j.type == "latch") return bname(j.a) + " held, released by " + bname(j.rel);
    if (j.type == "magwell") return bname(j.a) + " seats in " + bname(j.b);
    std::string r = bname(j.a) + " + " + bname(j.b);
    if (j.type == "pin") for (auto& m : j.more) r += " + " + bname(m);
    return r;
}

void panelHeader() {
    auto& D = A.design;
    ImGui::SetNextWindowPos({(float)GetScreenWidth() - PANEL_W, TOOLBAR_H});
    ImGui::SetNextWindowSize({PANEL_W, (float)GetScreenHeight() - TOOLBAR_H});
    ImGui::Begin("##panel", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PushItemWidth(-1);
    ImGui::PushFont(gFontBold, 17.0f);
    if (A.mode == Mode::Build) {
        ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0, 0, 0, 0));
        ImGui::SetNextItemWidth(-1);
        inputText("##name", D.name);
        ImGui::PopStyleColor();
        if (tipHover()) ImGui::SetTooltip("The design's name. Click to rename.");
    } else {
        ImGui::TextUnformatted(D.name.c_str());
    }
    ImGui::PopFont();
    if (A.mode == Mode::Test) ImGui::TextDisabled(A.benchOnly ? "On the test bench." : "Testing never changes your design.");
}

// ---------------------------------------------------------------- property rows: label on the left, control on the right
static float labelW() { return 126 * CFG.uiScale; }
void prop(const char* label, const char* tip) {
    const char* end = std::strstr(label, "##");   // "Depth##cut": shows "Depth", kept apart by the rest
    // (0.10.1) a name too long for the column ran into its box: it gets its own line, the box goes under it
    const bool own = ImGui::GetCursorPosX() + ImGui::CalcTextSize(label, end).x > labelW() - ImGui::GetStyle().ItemSpacing.x * 0.5f;
    ImGui::AlignTextToFramePadding();
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.66f, 0.69f, 0.74f, 1));
    ImGui::TextUnformatted(label, end);
    ImGui::PopStyleColor();
    if (tip && tipHover()) ImGui::SetTooltip("%s", tip);
    if (!own) ImGui::SameLine(labelW());
    ImGui::SetNextItemWidth(-1);
}
static std::string pid(const char* label) { return std::string("##") + label; }
bool pNumU(const char* label, double& v, double step, Q q, int dec, const char* tip, double lo) {
    prop(label, tip);
    bool r = numFieldU(pid(label).c_str(), v, step, q, dec, lo);
    if (tip && tipHover()) ImGui::SetTooltip("%s", tip);
    return r;
}
bool pNum(const char* label, double& v, double step, const char* fmt, const char* tip) {
    prop(label, tip);
    bool r = ImGui::DragScalar(pid(label).c_str(), ImGuiDataType_Double, &v, (float)(step * 0.2), nullptr, nullptr, fmt);
    if (r) editedAny = true;
    return r;
}
bool pCheck(const char* label, bool& v, const char* tip) {
    prop(label, tip);
    bool r = ImGui::Checkbox(pid(label).c_str(), &v);
    if (r) editedAny = true;
    if (tip && tipHover()) ImGui::SetTooltip("%s", tip);
    return r;
}
bool pText(const char* label, std::string& s) { prop(label); return inputText(pid(label).c_str(), s); }
bool pBody(const char* label, std::string& id, bool withWorld) { prop(label); return bodyCombo(pid(label).c_str(), id, withWorld); }
// (0.10.9, the owner's friend: "buttons and settings that all look the same") a section's heading is a bar of its
// own: a tinted strip with an accent edge on the left and a bigger bold name, with room above it, so the panel reads
// as blocks instead of one long list
bool section(const char* name, bool open) {
    float s = CFG.uiScale;
    ImGui::Dummy({0, 6 * s});
    ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(1, 1, 1, 0.055f));
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(1, 1, 1, 0.09f));
    ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(1, 1, 1, 0.12f));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {10 * s, 6 * s});
    ImGui::PushFont(gFontBold, 16.0f);
    bool r = ImGui::CollapsingHeader(name, open ? ImGuiTreeNodeFlags_DefaultOpen : 0);
    ImGui::PopFont();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(3);
    ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    ImVec4 ac = colAccent(); ac.w = r ? 0.95f : 0.45f;
    ImGui::GetWindowDrawList()->AddRectFilled(a, {a.x + 3 * s, b.y}, ImGui::GetColorU32(ac));
    if (r) ImGui::Dummy({0, 2 * s});
    return r;
}
// A header that looks like an open section's but doesn't fold (0.10.9: the attachment tab's headings)
void headingBar(const char* t) {
    float s = CFG.uiScale;
    ImGui::Dummy({0, 6 * s});
    ImVec2 a = ImGui::GetCursorScreenPos();
    float w = ImGui::GetContentRegionAvail().x, h = 16.0f * s + 12 * s;
    auto* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(a, {a.x + w, a.y + h}, ImGui::GetColorU32(ImVec4(1, 1, 1, 0.055f)));
    ImVec4 ac = colAccent(); ac.w = 0.95f;
    dl->AddRectFilled(a, {a.x + 3 * s, a.y + h}, ImGui::GetColorU32(ac));
    ImGui::SetCursorScreenPos({a.x + 10 * s, a.y + 6 * s});
    ImGui::PushFont(gFontBold, 16.0f);
    ImGui::TextUnformatted(t);
    ImGui::PopFont();
    ImGui::SetCursorScreenPos({a.x, a.y + h});
    ImGui::Dummy({0, 4 * s});
}
// A big option tile (0.10.9): an icon and a name, two to a row, lit when it's what the part does now
bool tileButton(const char* icon, const char* label, float w, bool on) {
    float s = CFG.uiScale, h = 46 * s;
    ImGui::PushID(label);
    bool click = ImGui::InvisibleButton("##tile", {w, h});
    bool hov = ImGui::IsItemHovered();
    ImGui::PopID();
    ImVec2 a = ImGui::GetItemRectMin(), c = ImGui::GetItemRectMax();
    auto* dl = ImGui::GetWindowDrawList();
    ImVec4 ac = colAccent();
    ImU32 bg = on ? ImGui::GetColorU32(ImVec4(ac.x, ac.y, ac.z, 0.28f)) : hov ? IM_COL32(255, 255, 255, 30) : IM_COL32(255, 255, 255, 14);
    dl->AddRectFilled(a, c, bg, 6 * s);
    dl->AddRect(a, c, on ? ImGui::GetColorU32(ac) : IM_COL32(255, 255, 255, hov ? 70 : 34), 6 * s, 0, on ? 1.6f : 1.0f);
    ImFont* f = ImGui::GetFont();
    float fsI = ImGui::GetFontSize() * 1.35f, fsL = ImGui::GetFontSize();
    ImVec2 is = f->CalcTextSizeA(fsI, FLT_MAX, 0, icon);
    dl->AddText(f, fsI, {a.x + 10 * s, (a.y + c.y - is.y) / 2}, on ? ImGui::GetColorU32(ac) : ImGui::GetColorU32(ImGuiCol_Text), icon);
    float tx = a.x + 18 * s + std::max(is.x, 20 * s);
    ImGui::PushClipRect(a, c, true);
    dl->AddText(gFontBold ? gFontBold : f, fsL, {tx, (a.y + c.y - fsL) / 2}, ImGui::GetColorU32(ImGuiCol_Text), label);
    ImGui::PopClipRect();
    return click;
}
void heading(const char* t) {
    ImGui::Dummy({0, 6 * CFG.uiScale});
    ImGui::PushFont(gFontBold, 15.0f);
    ImGui::TextUnformatted(t);
    ImGui::PopFont();
}
bool dangerButton(const char* label, ImVec2 size) {
    ImGui::PushStyleColor(ImGuiCol_Text, colBad());
    bool r = ImGui::Button(label, size);
    ImGui::PopStyleColor();
    return r;
}

void toastOverlay() {  // just the messages, for screens without a 3D workshop
    if (A.toastT <= 0) return;
    ImGui::SetNextWindowPos({GetScreenWidth() / 2.f, GetScreenHeight() - 60.f * CFG.uiScale}, ImGuiCond_Always, {0.5f, 0.5f});
    ImGui::SetNextWindowBgAlpha(0.8f);
    ImGui::Begin("##toast", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::TextColored(colWarn(), "%s", A.toast.c_str());
    ImGui::End();
}
// One quiet line at the bottom of the 3D view: what the current tool does, plus any message.
void hintOverlay() {
    std::string h;
    if (CFG.hints) {
        if (A.mode == Mode::Test) h = A.running ? "Drag any moving part, bolt handle or round to work it by hand." : "Paused.";
        else if (A.tool == Tool::Track) h = trackHint();
        else if (A.tool == Tool::Select && !A.rotateMode && A.selMode > 0) {   // (0.10.11) picking points, edges or faces
            static const char* H[4] = {"", "Points: click a corner to pick it, Shift-click or drag a box for more, then drag a picked one to move them all. Part (top of the panel) moves whole parts again.",
                                       "Edges: click an edge to pick it, Shift-click or drag a box for more, then drag a picked one to move them all (Ctrl-drag one edge: a new step).",
                                       "Faces: click a face to pick it, Shift-click or drag a box over its sides for more, then drag a picked face to push or pull them all (Ctrl-drag: extrude one)."};
            h = A.sel.kind == 1 ? H[A.selMode] : "Click a part first, then pick its points, edges or faces.";
        }
        else h = TOOL_HINT[(int)A.tool];
    }
    bool click = A.clickT > 0, msg = A.toastT > 0;
    if (h.empty() && !click && !msg) return;
    float s = CFG.uiScale;
    ImGui::SetNextWindowPos({12 * s, TOOLBAR_H + A.vh - 12 * s - (A.screen == Screen::Workshop ? dockHeight() + 6 * s : 0)}, ImGuiCond_Always, {0, 1});   // (above the buttons at the bottom left)
    ImGui::SetNextWindowBgAlpha(0.72f);
    ImGui::SetNextWindowSizeConstraints({0, 0}, {std::max(200.f, A.vw - 24 * s), 400});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 6 * s);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {10 * s, 6 * s});
    ImGui::Begin("##hint", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_AlwaysAutoResize);
    if (msg) ImGui::TextColored(colWarn(), "%s", A.toast.c_str());
    if (click) ImGui::TextColored(colBad(), "Click. The chamber is empty.");
    if (!h.empty()) ImGui::TextDisabled("%s", h.c_str());
    ImGui::End();
    ImGui::PopStyleVar(2);
}

// ---------------------------------------------------------------- fonts and theme
#include "app/fonts.hpp"
ImFont* gFontBold = nullptr;
static void loadFonts() {  // Inter for text, with Font Awesome icons merged in by rlImGui
    ImGuiIO& io = ImGui::GetIO();
    ImFontConfig cfg;
    cfg.FontDataOwnedByAtlas = false;
    cfg.OversampleH = 2;
    FontData f = interRegular();
    io.Fonts->AddFontFromMemoryTTF((void*)f.data, f.size, 15.0f, &cfg);
}
void setupImGui() {
    rlImGuiSetLoadFontsCallback(loadFonts);
    rlImGuiSetup(true);
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigDragClickToInputText = true;  // click a number without dragging to type it
    // Two widgets sharing a name show a "programmer error" box: for the developer only (GUNSMITH_DEV), never players
    io.ConfigDebugHighlightIdConflicts = std::getenv("GUNSMITH_DEV") != nullptr;
    ImFontConfig cfg;
    cfg.FontDataOwnedByAtlas = false;
    FontData fb = interSemiBold();
    gFontBold = io.Fonts->AddFontFromMemoryTTF((void*)fb.data, fb.size, 15.0f, &cfg);
    if (CFG.uiScaleAuto) CFG.uiScale = autoUiScale();
    applyUiScale();
}
float autoUiScale() {
    // from the game window itself (not the monitor): the interface is laid out for 1600 x 1080 at 100%, so it grows and
    // shrinks with the window and always fits. 1080p 100%, 1440p about 133%, 4K 200%, a 1440 x 900 window about 85%.
    float w = (float)GetScreenWidth(), h = (float)GetScreenHeight();
    if (w <= 0 || h <= 0) return 1.0f;
    float s = std::min(h / 1080.f, w / 1600.f);
    return std::clamp(std::round(s * 20) / 20, 0.75f, 2.0f);
}
void setUiScale(float s, bool chosen) {
    CFG.uiScale = std::clamp(std::round(s * 20) / 20, 0.75f, 2.0f);
    if (chosen) CFG.uiScaleAuto = false;
    applyUiScale();
    saveSettings();
}
void applyUiScale() {
    float s = CFG.uiScale;
    ImGui::GetStyle() = ImGuiStyle();
    styleUI();
    ImGui::GetStyle().ScaleAllSizes(s);
    ImGui::GetStyle().FontScaleMain = s;
    PANEL_W = PANEL_W_BASE * s;
    TOOLBAR_H = TOOLBAR_H_BASE * s;
}

// A quiet dark theme: charcoal surfaces, one amber accent used sparingly.
void styleUI() {
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = 0; s.ChildRounding = 4; s.FrameRounding = 4; s.PopupRounding = 4; s.GrabRounding = 4; s.ScrollbarRounding = 6; s.TabRounding = 4;
    s.WindowBorderSize = 0; s.FrameBorderSize = 0; s.PopupBorderSize = 0; s.ChildBorderSize = 0;
    s.FramePadding = {9, 5}; s.ItemSpacing = {8, 7}; s.ItemInnerSpacing = {6, 5}; s.WindowPadding = {14, 12};
    s.IndentSpacing = 14; s.ScrollbarSize = 10; s.GrabMinSize = 10; s.SeparatorTextBorderSize = 1; s.SeparatorTextPadding = {0, 4};
    ImVec4* c = s.Colors;
    auto rgb = [](int r, int g, int b, float a = 1) { return ImVec4(r / 255.f, g / 255.f, b / 255.f, a); };
    ImVec4 acc = gNeonTheme ? rgb(255, 46, 168) : rgb(238, 122, 32);
    c[ImGuiCol_Text] = rgb(228, 230, 234);
    c[ImGuiCol_TextDisabled] = rgb(128, 134, 145);
    c[ImGuiCol_WindowBg] = rgb(20, 23, 28, 0.97f);
    c[ImGuiCol_ChildBg] = rgb(0, 0, 0, 0);
    c[ImGuiCol_PopupBg] = rgb(28, 31, 36, 0.99f);
    c[ImGuiCol_Border] = rgb(255, 255, 255, 0.06f);
    c[ImGuiCol_FrameBg] = rgb(36, 40, 47);
    c[ImGuiCol_FrameBgHovered] = rgb(44, 49, 57);
    c[ImGuiCol_FrameBgActive] = rgb(52, 58, 68);
    c[ImGuiCol_Button] = rgb(38, 42, 49);
    c[ImGuiCol_ButtonHovered] = rgb(50, 55, 64);
    c[ImGuiCol_ButtonActive] = rgb(62, 68, 79);
    c[ImGuiCol_Header] = rgb(40, 44, 51);
    c[ImGuiCol_HeaderHovered] = rgb(50, 55, 64);
    c[ImGuiCol_HeaderActive] = rgb(58, 64, 74);
    c[ImGuiCol_CheckMark] = acc;
    c[ImGuiCol_CheckboxSelectedBg] = rgb(48, 53, 61);
    c[ImGuiCol_TextSelectedBg] = rgb(238, 122, 32, 0.30f);
    c[ImGuiCol_TextLink] = acc;
    c[ImGuiCol_InputTextCursor] = rgb(228, 230, 234);
    c[ImGuiCol_TabSelectedOverline] = acc;
    c[ImGuiCol_ResizeGrip] = rgb(0, 0, 0, 0);
    c[ImGuiCol_ResizeGripHovered] = rgb(238, 122, 32, 0.4f);
    c[ImGuiCol_ResizeGripActive] = acc;
    c[ImGuiCol_DragDropTarget] = acc;
    c[ImGuiCol_SeparatorActive] = acc;
    c[ImGuiCol_PlotLines] = rgb(150, 156, 166);
    c[ImGuiCol_TreeLines] = rgb(255, 255, 255, 0.08f);
    c[ImGuiCol_SliderGrab] = rgb(150, 156, 166);
    c[ImGuiCol_SliderGrabActive] = acc;
    c[ImGuiCol_TitleBg] = rgb(18, 20, 23);
    c[ImGuiCol_TitleBgActive] = rgb(24, 27, 31);
    c[ImGuiCol_Separator] = rgb(255, 255, 255, 0.08f);
    c[ImGuiCol_SeparatorHovered] = rgb(238, 122, 32, 0.5f);
    c[ImGuiCol_ScrollbarBg] = rgb(0, 0, 0, 0);
    c[ImGuiCol_ScrollbarGrab] = rgb(60, 65, 74);
    c[ImGuiCol_ScrollbarGrabHovered] = rgb(75, 81, 92);
    c[ImGuiCol_ScrollbarGrabActive] = rgb(90, 97, 110);
    c[ImGuiCol_Tab] = rgb(30, 33, 38);
    c[ImGuiCol_TabHovered] = rgb(50, 55, 64);
    c[ImGuiCol_TabSelected] = rgb(44, 49, 57);
    c[ImGuiCol_PlotHistogram] = acc;
    c[ImGuiCol_ModalWindowDimBg] = rgb(0, 0, 0, 0.55f);
    c[ImGuiCol_NavCursor] = acc;
    if (gNeonTheme) {   // the Neon career: near-black violet panels, cyan accents, hard edges
        ImVec4 cy = rgb(41, 230, 255);
        c[ImGuiCol_Text] = rgb(222, 236, 244);
        c[ImGuiCol_TextDisabled] = rgb(120, 128, 160);
        c[ImGuiCol_WindowBg] = rgb(12, 9, 20, 0.95f);
        c[ImGuiCol_PopupBg] = rgb(18, 12, 28, 0.99f);
        c[ImGuiCol_Border] = rgb(255, 46, 168, 0.35f);
        c[ImGuiCol_FrameBg] = rgb(28, 20, 40);
        c[ImGuiCol_FrameBgHovered] = rgb(40, 26, 58);
        c[ImGuiCol_FrameBgActive] = rgb(52, 30, 74);
        c[ImGuiCol_Button] = rgb(30, 22, 44);
        c[ImGuiCol_ButtonHovered] = rgb(62, 24, 70);
        c[ImGuiCol_ButtonActive] = rgb(90, 26, 92);
        c[ImGuiCol_Header] = rgb(34, 22, 50);
        c[ImGuiCol_HeaderHovered] = rgb(58, 24, 70);
        c[ImGuiCol_HeaderActive] = rgb(80, 28, 90);
        c[ImGuiCol_Tab] = rgb(20, 14, 30);
        c[ImGuiCol_TabHovered] = rgb(58, 24, 70);
        c[ImGuiCol_TabSelected] = rgb(40, 22, 60);
        c[ImGuiCol_TabSelectedOverline] = cy;
        c[ImGuiCol_CheckMark] = cy;
        c[ImGuiCol_SliderGrabActive] = cy;
        c[ImGuiCol_Separator] = rgb(41, 230, 255, 0.18f);
        c[ImGuiCol_TitleBg] = rgb(14, 10, 22);
        c[ImGuiCol_TitleBgActive] = rgb(22, 14, 34);
        s.WindowBorderSize = 1; s.FrameRounding = 0; s.ChildRounding = 0; s.TabRounding = 0; s.GrabRounding = 0; s.PopupRounding = 0;
    }
}
void setNeonTheme(bool on) { if (on == gNeonTheme) return; gNeonTheme = on; applyUiScale(); }
bool neonTheme() { return gNeonTheme; }
