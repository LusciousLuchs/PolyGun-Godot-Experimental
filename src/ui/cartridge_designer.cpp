// Gunsmith3D - Cartridge designer window.
#include "app/app.hpp"
#include "app/usertex.hpp"
#include "app/paths.hpp"
#include "app/render.hpp"
#include "ui/ui.hpp"
#include "app/settings.hpp"
#include "imgui.h"

#include <algorithm>
#include <fstream>
#include <cmath>
#include <cstdio>
#include <vector>

// (0.10.17) burn-out: a rocket's speed and how far it's gone when its motor stops (straight along, drag, no gravity)
static void burnOut(const Cartridge& c, double& v, double& dist) {
    double m = c.bulletMass / 1000, dia = std::max(c.bulletDia, c.baseDia) / 1000, kA = 0.5 * 1.2 * 0.36 * 3.14159 * dia * dia / 4;
    v = c.velocity; dist = 0;
    double T = c.motorImpulse() / std::max(0.01, c.motorBurn), mdot = c.motorGrams / 1000 / std::max(0.01, c.motorBurn);
    double t = 0, h = 0.002;
    while (t < c.motorDelay) { v -= kA / std::max(1e-4, m) * v * v * h; dist += v * h; t += h; }
    for (double b = 0; b < c.motorBurn; b += h) { v += (T / std::max(1e-4, m) - kA / std::max(1e-4, m) * v * v) * h; dist += v * h; m = std::max(m * 0.2, m - mdot * h); }
}
void heavyRoundFields(Cartridge& c) {
    if (c.shot()) return;   // (shot: pellets, nothing in them)
    ImGui::PushFont(gFontBold, 15.0f); ImGui::TextUnformatted(c.rocket() ? "Warhead" : "What it carries"); ImGui::PopFont();
    int fi = fillIndex(c.fill);
    prop("Filled with", "Solid: a plain bullet, ball or slug.\nHigh explosive: it bursts where it lands, hurting everything nearby.\n"
                        "Fragmentation: a smaller blast, but splinters reach further.\nShaped charge: a small blast, focused through armour.");
    if (ImGui::Combo("##fill", &fi, fillNames())) {
        c.fill = fillId(fi);
        if (!c.fill.empty() && c.fillGrams <= 0) c.fillGrams = std::max(1.0, std::round(c.bulletMass * 0.12));
    }
    if (c.explosive() || !c.fill.empty()) {
        double g = c.fillGrams;
        if (pNum("Explosive", g, 1, "%.0f g", "Grams of explosive. The blast grows with the cube root: eight times the charge reaches twice as far.")) c.fillGrams = std::clamp(g, 0.0, 200000.0);
        if (c.fillGrams > c.bulletMass * 0.6) ImGui::TextColored(colBad(), "More explosive than the projectile could hold for its weight.");
        Blast b = blastOf(c);
        ImGui::TextDisabled("Blast: deadly within %.1f m, %.0f damage at the middle", b.radius, b.damage);
        int fz = c.fuze == "time" ? 1 : 0;
        prop("Fuze", "Impact: it goes off when it hits something.\nTime: it goes off after a set time, in the air if it hasn't landed (air bursts).");
        if (ImGui::Combo("##fuze", &fz, "Impact\0Time\0")) c.fuze = fz ? "time" : "impact";
        double ft = c.fuzeTime;
        if (pNum(c.fuze == "time" ? "Goes off after" : "Self-destructs after", ft, 0.05, ft > 0 ? "%.2f s" : "never", c.fuze == "time" ? "Seconds after it leaves the gun." : "If it hasn't hit anything by then, it blows itself up (0: never).")) c.fuzeTime = std::clamp(ft, 0.0, 120.0);
        double arm = c.armAt;
        if (pNum("Arms after", arm, 0.5, "%.1f m", "It won't go off closer than this: a safety for whoever fires it. Hit something sooner and it's a dud.")) c.armAt = std::clamp(arm, 0.0, 500.0);
    }
    if (c.rocket()) {
        ImGui::PushFont(gFontBold, 15.0f); ImGui::TextUnformatted("Rocket motor"); ImGui::PopFont();
        double g = c.motorGrams;
        if (pNum("Propellant", g, 1, "%.0f g", "How much it burns in flight. Part of the rocket's weight: it gets lighter as it goes.")) c.motorGrams = std::clamp(g, 0.0, 500000.0);
        double bt = c.motorBurn;
        if (pNum("Burns for", bt, 0.01, "%.2f s")) c.motorBurn = std::clamp(bt, 0.01, 30.0);
        double dl = c.motorDelay;
        if (pNum("Lights after", dl, 0.01, "%.2f s", "Seconds after it leaves the tube (a kick charge throws it clear first). 0: at once.")) c.motorDelay = std::clamp(dl, 0.0, 10.0);
        double isp = c.motorIsp;
        if (pNum("Push (specific impulse)", isp, 1, "%.0f s", "How hard its propellant pushes for its weight: black powder about 80, a good solid motor 200-250.")) c.motorIsp = std::clamp(isp, 20.0, 400.0);
        if (c.motorGrams > c.bulletMass * 0.85) ImGui::TextColored(colBad(), "The propellant weighs nearly as much as the whole rocket.");
        double v, d; burnOut(c, v, d);
        ImGui::TextDisabled("Thrust %.0f N for %.2f s: about %s when it burns out, %s from the tube", c.motorImpulse() / std::max(0.01, c.motorBurn), c.motorBurn, fmtQ(Q::Velocity, v).c_str(), fmtQ(Q::Length, d * 1000, 0).c_str());
        ImGui::TextDisabled("Out of the tube at %s (Velocity, above)", fmtQ(Q::Velocity, c.velocity).c_str());
    }
    ImGui::PushFont(gFontBold, 15.0f); ImGui::TextUnformatted("Fins and finish"); ImGui::PopFont();
    double nf = c.fins;
    if (pNum("Fins", nf, 1, "%.0f", "Fins round the tail keep it flying point first without spin (rockets, mortar bombs, darts).\nThree or more, reaching past the body, keep it straight; more fins and wider ones drag more.")) c.fins = std::clamp((int)std::lround(nf), 0, 12);
    if (c.fins > 0) {
        double sp = c.finSpanMM();
        if (pNumU("Fin span", sp, 0.5, Q::Length, 1, "Tip to tip across.")) c.finSpan = std::max(0.0, sp);
        double body = c.rocket() ? c.baseDia : c.bulletDia;
        double ch = c.finChord > 0 ? c.finChord : std::max(body * 1.2, 4.0);
        if (pNumU("Fin length", ch, 0.5, Q::Length, 1, "Along the body.")) c.finChord = std::max(0.5, ch);
        bool stable = c.fins >= 3 && c.finSpanMM() >= 1.15 * body;
        if (stable) ImGui::TextDisabled("Flies point first without spin."); else ImGui::TextColored(colBad(), c.fins < 3 ? "Fewer than three fins don't keep it straight." : "The fins barely reach past the body: it'll wobble.");
    }
    pCheck("Tracer", c.tracer, "Its base burns bright: you can watch where it goes.");
    bool painted = c.bodyColor != 0;
    if (pCheck("Painted", painted, "A shell's or a rocket's paint (olive for explosive, by custom).")) c.bodyColor = painted ? 0x5D6340FF : 0;
    if (painted) {
        float col[3] = {(c.bodyColor >> 24) / 255.f, ((c.bodyColor >> 16) & 255) / 255.f, ((c.bodyColor >> 8) & 255) / 255.f};
        prop("Paint");
        if (ImGui::ColorEdit3("##paint", col, ImGuiColorEditFlags_NoInputs))
            c.bodyColor = ((unsigned)(col[0] * 255) << 24) | ((unsigned)(col[1] * 255) << 16) | ((unsigned)(col[2] * 255) << 8) | 255u;
    }
}
// the cartridge's own numbers (shared by the flat designer and the 3D one)
void cartridgeFields(Cartridge& c) {
    char nm[64];
    std::snprintf(nm, sizeof nm, "%s", c.name.c_str());
    prop("Name");
    if (ImGui::InputText("##cname", nm, sizeof nm)) c.name = nm;
    int dec = CFG.units == Units::Metric ? 2 : 3;
    {
        int ki = cartKindIndex(c.kind);
        prop("Kind", "Centrefire: the primer is in the middle of the head.\n"
                     "Rimfire: the priming is in the rim. A drawn firing pin has to strike the rim's edge, not the middle.\n"
                     "Shotshell: a plastic hull on a brass head, crimped shut, holding shot or a slug.\n"
                     "Caseless: the round is a block of propellant that burns away. Nothing is left to extract.\n"
                     "Paper: powder and bullet wrapped in paper; it burns away too, and a percussion cap fires it.\n"
                     "Recoilless: a case with a blow-out back. With a vent behind the chamber (Firing tab) the gas goes out the back and\n  cancels the recoil; in a closed breech it just kicks very hard.\n"
                     "Rocket: the projectile carries its own motor. The tube throws it clear, then the motor pushes it on. Nothing is left behind.");
        if (ImGui::Combo("##kind", &ki, cartKinds())) {
            std::string was = c.kind;
            c.kind = cartKindId(ki);
            if (c.kind == "shotshell" && was != "shotshell") {  // start from a 12 gauge buckshot shell
                for (auto& p : cartridgePresets()) if (p.kind == "shotshell") { std::string n = c.name; c = p; c.name = n; break; }
            }
            if (c.kind == "rimfire") c.rimmed = true;
            if (c.kind == "caseless" || c.kind == "paper" || c.kind == "rocket") { c.rimDia = c.baseDia; c.rimThick = 0; c.rimmed = false; }
            if (c.kind == "rocket" && was != "rocket") {   // a motor the size of the case, fins, the tube's kick
                c.shoulderDia = c.neckDia = c.baseDia; c.shoulderAt = c.caseLen;
                if (c.motorGrams <= 0) c.motorGrams = std::max(1.0, std::round(c.bulletMass * 0.15));
                if (c.fins == 0) c.fins = 4;
                c.velocity = std::min(c.velocity, 150.0);
            }
            if (was == "shotshell" && c.kind != "shotshell") { c.shotDia = 0; c.oal = std::max(c.oal, c.caseLen + c.bulletDia); c.projectiles = 1; }
        }
    }
    bool shell = c.kind == "shotshell", caseless = c.burnsAway();
    ImGui::PushFont(gFontBold, 15.0f); ImGui::TextUnformatted(shell ? "Shell" : c.kind == "paper" ? "Paper tube" : c.rocket() ? "Motor" : caseless ? "Propellant block" : "Case"); ImGui::PopFont();
    pNumU(shell ? "Length (crimped)" : c.rocket() ? "Motor length" : caseless ? "Length" : "Case length", c.caseLen, 0.1, Q::Length, dec);
    if (!caseless) {
        pNumU("Rim", c.rimDia, 0.05, Q::Length, dec);
        pNumU("Rim thickness", c.rimThick, 0.05, Q::Length, dec);
    }
    pNumU(caseless ? (c.rocket() ? "Motor diameter##block" : "Diameter##block") : "Base", c.baseDia, 0.05, Q::Length, dec);
    if (caseless) c.rimDia = c.baseDia;
    if (c.rocket()) { c.shoulderDia = c.neckDia = c.baseDia; c.shoulderAt = c.caseLen; }
    else if (!shell) {
        pNumU("Shoulder", c.shoulderDia, 0.05, Q::Length, dec);
        pNumU("Shoulder at", c.shoulderAt, 0.1, Q::Length, dec);
        pNumU("Neck", c.neckDia, 0.05, Q::Length, dec);
        if (!caseless && c.kind != "rimfire") pCheck("Rimmed", c.rimmed);
    } else {
        c.shoulderDia = c.neckDia = c.baseDia; c.shoulderAt = c.caseLen; c.rimmed = true;
        pNumU("Brass head", c.headLen, 0.5, Q::Length, dec, "How far the brass reaches up the hull. Low brass for light loads, high brass for heavy ones.");
        c.headLen = std::clamp(c.headLen, c.rimThick + 0.5, c.caseLen - 2);
        float col[3] = {(c.hullColor >> 24) / 255.f, ((c.hullColor >> 16) & 255) / 255.f, ((c.hullColor >> 8) & 255) / 255.f};
        prop("Hull colour");
        if (ImGui::ColorEdit3("##hull", col, ImGuiColorEditFlags_NoInputs))
            c.hullColor = ((unsigned)(col[0] * 255) << 24) | ((unsigned)(col[1] * 255) << 16) | ((unsigned)(col[2] * 255) << 8) | 255u;
        ImGui::PushFont(gFontBold, 15.0f); ImGui::TextUnformatted("Load"); ImGui::PopFont();
        bool slug = c.shotDia <= 0;
        int li = slug ? 1 : 0;
        prop("Load", "Shot: a number of lead pellets. Their weight comes from their size.\nSlug: one heavy projectile.");
        if (ImGui::Combo("##load", &li, "Shot\0Slug\0")) {
            if (li == 1) { c.shotDia = 0; c.projectiles = 1; if (c.bulletMass < 5) c.bulletMass = 28.35; }
            else { c.shotDia = 8.38; c.projectiles = 9; }
        }
        pNumU("Bore", c.bulletDia, 0.05, Q::Length, dec, "The barrel's bore: 18.5 mm for 12 gauge.");
        if (li == 0) {
            pNumU("Pellet size", c.shotDia, 0.05, Q::Length, dec, "00 buck is 8.4 mm, #4 buck 6.1 mm, #7 1/2 birdshot 2.4 mm.");
            c.shotDia = std::clamp(c.shotDia, 0.5, c.bulletDia);
            double n = c.projectiles;
            if (pNum("Pellets", n, 1, "%.0f")) c.projectiles = std::clamp((int)std::lround(n), 1, 2000);
            ImGui::TextDisabled("%s each, %s in all", fmtQ(Q::BulletMass, c.pelletMass()).c_str(), fmtQ(Q::BulletMass, c.payloadMass()).c_str());
        } else pNumU("Slug weight", c.bulletMass, 0.5, Q::BulletMass);
    }
    if (!shell) {
    ImGui::PushFont(gFontBold, 15.0f); ImGui::TextUnformatted(c.rocket() ? "Rocket (warhead in front)" : c.bulletDia >= 15 ? "Projectile" : "Bullet"); ImGui::PopFont();
    {
        int ni = noseIndex(c.nose);
        prop("Shape", "The bullet's shape is its real outline: it's what meets the feed ramp and the chamber mouth.\n"
                      "Round noses feed most easily. Wide flat fronts can catch on a feed ramp in a self-loader.\n"
                      "Pointed (spitzer) and boat-tailed bullets keep their speed best downrange.");
        if (ImGui::Combo("##nose", &ni, noseStyles())) {
            std::string was = c.nose;
            if (ni == 8) {  // drawn: start from whatever it looks like now
                std::vector<V2> sh = bulletShape(c);
                if (sh.empty()) { Cartridge t = c; t.nose = "round"; sh = bulletShape(t); }
                double xb = bulletBase(c);
                c.custom.clear();
                for (auto& q : sh) c.custom.push_back({q.x - xb, q.y});
            }
            c.nose = noseId(ni);
            if (c.nose == "ball") { c.oal = std::max(c.oal, bulletBase(c) + c.bulletDia); }
        }
    }
    pNumU("Diameter", c.bulletDia, 0.05, Q::Length, dec);
    pNumU("Overall length", c.oal, 0.1, Q::Length, dec);
    if (c.nose != "ball" && c.nose != "wadcutter" && c.nose != "custom") pNumU("Nose length", c.noseLen, 0.1, Q::Length, dec);
    if (c.nose == "spitzer" || c.nose == "round" || c.nose == "flat" || c.nose == "hollow" || c.nose == "semiwad") {
        double mp = c.meplat * 100;
        if (pNum("Flat tip", mp, 1, "%.0f%% of the diameter", "A flat on the tip (a meplat). Wider flats feed less smoothly and slow down sooner.")) c.meplat = std::clamp(mp / 100, 0.0, 0.95);
    }
    if (c.nose != "auto" && c.nose != "ball" && c.nose != "custom" && c.nose != "wadcutter") {
        pNumU("Boat tail", c.tailLen, 0.1, Q::Length, dec, "A tapered base: keeps its speed better downrange. 0 for a flat base.");
        c.tailLen = std::max(0.0, c.tailLen);
        if (c.tailLen > 0.05) {
            double bd = c.tailDia * 100;
            if (pNum("Tail base", bd, 1, "%.0f%% of the diameter")) c.tailDia = std::clamp(bd / 100, 0.3, 1.0);
        }
    }
    if (c.nose != "auto") {
        double sd = c.seat > 0 ? c.seat : c.caseLen - bulletBase(c);
        if (pNumU("Seated depth", sd, 0.1, Q::Length, dec, "How far the bullet sits inside the case.")) c.seat = std::clamp(sd, 0.1, c.caseLen - 0.5);
    }
    if (c.nose != "auto") {
        pCheck("Weight from shape", c.massFromShape, "Works the weight out from the bullet's shape, as jacketed lead.");
        if (c.massFromShape) c.bulletMass = std::round(bulletShapeMass(c) * 100) / 100;
    }
    ImGui::BeginDisabled(c.massFromShape && c.nose != "auto");
    pNumU(c.rocket() ? "Weight (all of it, motor too)" : "Weight", c.bulletMass, 0.1, Q::BulletMass);
    ImGui::EndDisabled();
    {
        double n = c.projectiles;
        if (pNum("Bullets", n, 1, "%.0f", "Bullets fired at once, one behind the other (a duplex load) or side by side. Recoil and energy count them all.")) c.projectiles = std::clamp((int)std::lround(n), 1, 50);
    }
    }  // (not a shell)
    pNumU("Velocity", c.velocity, 5, Q::Velocity);
    c.tailDia = std::clamp(c.tailDia, 0.3, 1.0);
    c.caseLen = std::max(3.0, c.caseLen); c.oal = shell ? c.caseLen : std::max(c.caseLen + 1, c.oal);
    c.shoulderAt = std::clamp(c.shoulderAt, 1.0, c.caseLen); c.noseLen = std::clamp(c.noseLen, 0.5, c.oal - c.caseLen + 2);
    ImGui::TextDisabled("%s, recoil impulse %s", fmtQ(Q::Energy, c.energy()).c_str(), fmtQ(Q::Impulse, c.impulse()).c_str());
    if (!shell) ImGui::TextDisabled("Ballistic coefficient %.3f (G1)", ballisticCoefficient(c));
    if (!shell && tipHover()) ImGui::SetTooltip("How well it keeps its speed through the air: higher is better.\nEstimated from the shape and weight. The firing range will use it for drop and drift.");
    if (!shell && c.neckDia < c.bulletDia) ImGui::TextColored(colBad(), "The neck is narrower than the bullet.");
    if (!caseless && c.rimDia < c.baseDia && c.rimmed) ImGui::TextColored(colBad(), "A rimmed case needs a rim wider than its base.");
}
void cartridgeButtons(Cartridge& c) {
    ImGui::Separator();
    if (ImGui::Button("Use in this design")) {
        auto& br = A.design.breech;
        br.cart = c; br.cartImpulse = true; applyCartridge(br);
        for (size_t i = 0; i < A.design.bodies.size(); i++) if (A.design.bodies[i].magazine && A.design.bodies[i].gen.on) generateMagazine(A.design, (int)i);
        commit(); toast("Using " + c.name + ".");
    }
    ImGui::SameLine();
    if (ImGui::Button("Save to my cartridges")) {
        bool found = false;
        for (auto& u : A.userCarts) if (u.name == c.name) { u = c; found = true; }
        if (!found) A.userCarts.push_back(c);
        toast(saveUserCartridges(A.userCarts) ? "Saved " + c.name + " to your Rounds folder." : "Could not save it in your Rounds folder.");
    }
    // sharing: a share code (one line to paste anywhere) or a file; either comes back in by pasting or dropping it on the window
    ImGui::Separator();
    ImGui::TextDisabled("Share it");
    if (ImGui::Button("Copy share code")) { SetClipboardText(cartridgeShareCode(c).c_str()); toast("Copied " + c.name + "'s share code. Paste it anywhere (Discord, a message); in the game, Paste a share code brings it in."); }
    if (tipHover()) ImGui::SetTooltip("One line of text with the whole cartridge in it.");
    ImGui::SameLine();
    if (ImGui::Button("Paste a share code")) {
        const char* clip = GetClipboardText();
        Cartridge in;
        if (clip && cartridgeFromText(clip, in)) { c = in; toast("Loaded " + c.name + ". Save to my cartridges to keep it."); }
        else toast("The clipboard doesn't hold a cartridge share code.");
    }
    ImGui::SameLine();
    if (ImGui::Button("Export file")) {
        std::string path = std::string(CARTS_DIR) + "/" + safeFileName(c.name.empty() ? "Cartridge" : c.name) + ".json";
        std::ofstream f(path);
        if (f && (f << cartridgeFileText(c))) toast("Exported to " + path + ". Drop a cartridge file on the game window to bring it in.");
        else toast("Couldn't write " + path + ".");
    }
    ImGui::SameLine();
    if (ImGui::Button("Open folder")) openFolder(CARTS_DIR);
    bool mine = false;
    for (auto& u : A.userCarts) if (u.name == c.name) mine = true;
    if (mine) {
        ImGui::SameLine();
        if (ImGui::Button("Delete")) {
            A.userCarts.erase(std::remove_if(A.userCarts.begin(), A.userCarts.end(), [&](const Cartridge& u) { return u.name == c.name; }), A.userCarts.end());
            saveUserCartridges(A.userCarts); toast("Deleted.");
        }
    }
}

void cartridgeDesigner() {
    if (!A.showCartDesigner) return;
    ImGui::SetNextWindowSizeConstraints({460 * CFG.uiScale, 0}, {460 * CFG.uiScale, GetScreenHeight() - TOOLBAR_H - 70 * CFG.uiScale});  // scrolls on short screens
    ImGui::SetNextWindowPos({(float)A.vw / 2 - 230 * CFG.uiScale, TOOLBAR_H + 40 * CFG.uiScale}, ImGuiCond_Appearing);
    if (!ImGui::Begin("Cartridge designer", &A.showCartDesigner, ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse)) { ImGui::End(); return; }
    Cartridge& c = A.editCart;
    ImGui::PushItemWidth(-1);
    prop("Start from");
    if (ImGui::BeginCombo("##from", "Choose a cartridge...")) {
        for (auto& p : cartridgePresets()) if (ImGui::Selectable(p.name.c_str())) c = p;
        for (auto& p : A.userCarts) if (ImGui::Selectable((p.name + "  (mine)").c_str())) c = p;
        ImGui::EndCombo();
    }
    // profile preview, to scale. A drawn ("custom") bullet's corners can be dragged here.
    ImVec2 p0 = ImGui::GetCursorScreenPos();
    float W = ImGui::GetContentRegionAvail().x, Hh = 150 * CFG.uiScale;
    ImGui::InvisibleButton("##preview", {W, Hh});
    bool prevHover = ImGui::IsItemHovered(), prevClick = ImGui::IsItemClicked(0);
    auto* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p0, {p0.x + W, p0.y + Hh}, IM_COL32(18, 21, 28, 255), 4);
    double len = std::max(c.oal, c.caseLen) + 4, dia = std::max({c.rimDia, c.baseDia, c.bulletDia * 1.3});
    float sc = (float)std::min((W - 20) / len, (Hh - 34) / dia);
    float x0 = p0.x + 10, yc = p0.y + Hh / 2 - 8;
    auto drawProf = [&](const std::vector<V2>& pr, ImU32 fill) {
        std::vector<ImVec2> top, bot;
        for (auto& q : pr) { top.push_back({x0 + (float)q.x * sc, yc - (float)q.y * sc}); bot.push_back({x0 + (float)q.x * sc, yc + (float)q.y * sc}); }
        for (size_t k = 0; k + 1 < pr.size(); k++) {
            ImVec2 quad[4] = {top[k], top[k + 1], bot[k + 1], bot[k]};
            if (pr[k + 1].x < pr[k].x) std::swap(quad[0], quad[1]), std::swap(quad[2], quad[3]);  // a cavity runs backwards
            dl->AddConvexPolyFilled(quad, 4, fill);
        }
    };
    drawProf(bulletProfile(c), IM_COL32(192, 106, 58, 255));
    if (c.kind == "shotshell") {
        unsigned h = c.hullColor;
        drawProf(hullProfile(c, false), IM_COL32(h >> 24, (h >> 16) & 255, (h >> 8) & 255, 255));
        if (c.shot()) {  // the pellets, packed in the hull's front part, to scale
            double R = c.baseDia / 2 - 0.6, r = c.shotDia / 2, x = c.caseLen - 4 - r;
            int shown = 0;
            for (; x - r > c.rimThick + 10 && shown < c.projectiles; x -= c.shotDia * 0.95)   // (behind them: the powder and wad)
                for (double y = -R + r; y <= R - r + 1e-6 && shown < c.projectiles; y += c.shotDia * 0.95, shown++) {
                    ImVec2 q{x0 + (float)x * sc, yc + (float)y * sc};
                    dl->AddCircleFilled(q, std::max(1.f, (float)r * sc), IM_COL32(112, 116, 126, 235));
                    if (r * sc > 3) dl->AddCircle(q, (float)r * sc, IM_COL32(60, 62, 70, 255));
                }
        }
    }
    drawProf(caseProfile(c), c.kind == "paper" ? IM_COL32(226, 214, 186, 255) : c.kind == "caseless" ? IM_COL32(122, 98, 70, 255) : IM_COL32(217, 164, 65, 255));
    if (c.nose == "hollow") {  // show the cavity
        auto sh = bulletShape(c);
        if (sh.size() >= 3) {
            V2 a = sh[sh.size() - 3], b = sh[sh.size() - 2], e = sh.back();
            ImVec2 q[4] = {{x0 + (float)a.x * sc, yc - (float)a.y * sc}, {x0 + (float)b.x * sc, yc - (float)b.y * sc}, {x0 + (float)b.x * sc, yc + (float)b.y * sc}, {x0 + (float)a.x * sc, yc + (float)a.y * sc}};
            dl->AddConvexPolyFilled(q, 4, IM_COL32(18, 21, 28, 255));
            (void)e;
        }
    }
    dl->AddLine({x0, yc}, {x0 + (float)len * sc, yc}, IM_COL32(255, 255, 255, 40));
    static int dragPt = -1;
    if (c.nose == "custom") {
        double xb = bulletBase(c), R = c.bulletDia / 2;
        auto scr = [&](V2 q) { return ImVec2{x0 + (float)(xb + q.x) * sc, yc - (float)q.y * sc}; };
        ImVec2 m = ImGui::GetIO().MousePos;
        int near = -1; float nd = 8 * CFG.uiScale;
        for (size_t i = 0; i < c.custom.size(); i++) { ImVec2 s2 = scr(c.custom[i]); float d = std::hypot(s2.x - m.x, s2.y - m.y); if (d < nd) { nd = d; near = (int)i; } }
        if (prevClick && near >= 0) dragPt = near;
        if (dragPt >= 0 && dragPt < (int)c.custom.size() && ImGui::IsMouseDown(0)) {
            V2& q = c.custom[dragPt];
            double nx = (m.x - x0) / sc - xb, ny = (yc - m.y) / sc;
            q.y = std::clamp(ny, 0.0, R * 1.5);
            if (dragPt > 0) q.x = std::clamp(nx, 0.0, c.oal - xb + 2);   // the base corner stays at the base
        } else dragPt = -1;
        if (prevHover && near >= 0 && ImGui::IsMouseClicked(1) && near > 0 && c.custom.size() > 3) c.custom.erase(c.custom.begin() + near);
        if (prevHover && near < 0 && ImGui::IsMouseDoubleClicked(0)) {  // add a corner on the nearest edge
            int best = -1; float bd = 12 * CFG.uiScale;
            for (size_t i = 0; i + 1 < c.custom.size(); i++) {
                ImVec2 a = scr(c.custom[i]), b = scr(c.custom[i + 1]);
                float vx = b.x - a.x, vy = b.y - a.y, l2 = vx * vx + vy * vy, t = l2 > 0 ? std::clamp(((m.x - a.x) * vx + (m.y - a.y) * vy) / l2, 0.f, 1.f) : 0;
                float d = std::hypot(a.x + vx * t - m.x, a.y + vy * t - m.y);
                if (d < bd) { bd = d; best = (int)i; }
            }
            if (best >= 0) c.custom.insert(c.custom.begin() + best + 1, {(m.x - x0) / sc - xb, std::max(0.0, (double)(yc - m.y) / sc)});
        }
        for (size_t i = 0; i < c.custom.size(); i++) {
            ImVec2 s2 = scr(c.custom[i]);
            bool hot = (int)i == near || (int)i == dragPt;
            dl->AddRectFilled({s2.x - 3.5f, s2.y - 3.5f}, {s2.x + 3.5f, s2.y + 3.5f}, hot ? IM_COL32(255, 205, 60, 255) : IM_COL32(20, 24, 32, 255));
            dl->AddRect({s2.x - 3.5f, s2.y - 3.5f}, {s2.x + 3.5f, s2.y + 3.5f}, IM_COL32(255, 205, 60, 255));
        }
    }
    char buf[96];
    std::snprintf(buf, sizeof buf, "OAL %s   case %s   bullet %s", fmtQ(Q::Length, c.oal, 2).c_str(), fmtQ(Q::Length, c.caseLen, 2).c_str(), fmtQ(Q::Length, c.bulletDia, 2).c_str());
    dl->AddText({x0, p0.y + Hh - 18}, IM_COL32(200, 205, 215, 255), buf);
    if (c.nose == "custom") { ImGui::PushTextWrapPos(0); ImGui::TextDisabled("Drag the corners. Double-click an edge to add one, right-click a corner to remove it."); ImGui::PopTextWrapPos(); }
    cartridgeFields(c);
    heavyRoundFields(c);
    cartridgeButtons(c);
    if (ImGui::Button("Open it in 3D", {-1, 0})) A.showRound3D = true;
    if (tipHover()) ImGui::SetTooltip("The round designer: the round turned in 3D, cut away to show inside, with handles to drag.");
    ImGui::PopItemWidth();
    ImGui::End();
}
