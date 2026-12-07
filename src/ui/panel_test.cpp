// Gunsmith3D - Test mode panels: bench controls and motion trace.
#include "hand.hpp"
#include "autoanim.hpp"
#include "app/pose.hpp"
#include "app/app.hpp"
#include "app/energy.hpp"
#include "heat.hpp"
#include "muzzle.hpp"
#include "app/range.hpp"
#include "mounts.hpp"
#include "app/fitbench.hpp"
#include "app/npcedit.hpp"
#include "app/render.hpp"
#include "app/reltest.hpp"
#include "app/settings.hpp"
#include "app/keys.hpp"
#include "ui/ui.hpp"
#include "imgui.h"
#include "extras/IconsFontAwesome6.h"

#include <cstring>
#include <algorithm>
#include <map>
#include <cmath>
#include <cstdio>
#include <mutex>
#include <future>
#include <chrono>
#include <string>
#include <vector>

void traceWindow() {
    if (!A.S || A.trace.size() < 2 || CFG.stats != StatsDetail::Engineering) return;
    float sc = CFG.uiScale;
    ImGui::SetNextWindowPos({A.vw - 400.f * sc, TOOLBAR_H + A.vh - 176.f * sc}, ImGuiCond_Always);
    ImGui::SetNextWindowSize({390 * sc, 166 * sc});
    double t0 = A.trace.front().first, t1 = A.trace.back().first;
    char title[64];
    std::snprintf(title, sizeof title, "Travel (%s), last %.0f ms###trace", unitOf(Q::Length), (t1 - t0) * 1000);
    ImGui::Begin(title, nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings);
    ImVec2 p0 = ImGui::GetCursorScreenPos(), sz{362 * sc, 92 * sc};
    ImGui::Dummy(sz);
    auto* dl = ImGui::GetWindowDrawList();
    float mn = -1, mx = 1;
    for (auto& r : A.trace) for (float v : r.second) { mn = std::min(mn, v); mx = std::max(mx, v); }
    auto X = [&](double t) { return p0.x + (float)((t - t0) / std::max(1e-9, t1 - t0)) * sz.x; };
    auto Y = [&](float v) { return p0.y + sz.y - (v - mn) / (mx - mn) * sz.y; };
    dl->AddRectFilled(p0, {p0.x + sz.x, p0.y + sz.y}, IM_COL32(15, 18, 26, 255));
    dl->AddLine({p0.x, Y(0)}, {p0.x + sz.x, Y(0)}, IM_COL32(255, 255, 255, 50));
    std::vector<const sim::Body*> movable;
    for (auto& b : A.S->bodies) if (mainPart(b)) movable.push_back(&b);
    for (size_t k = 0; k < movable.size(); k++) {
        Color c = hexColor(movable[k]->d->color);
        std::vector<ImVec2> pts;
        for (auto& r : A.trace) if (k < r.second.size()) pts.push_back({X(r.first), Y(r.second[k])});
        dl->AddPolyline(pts.data(), (int)pts.size(), IM_COL32(c.r, c.g, c.b, 255), 0, 1.8f);
    }
    char buf[32];
    std::snprintf(buf, sizeof buf, CFG.units == Units::Imperial ? "%.2f" : "%.0f", toDisp(Q::Length, mn));
    dl->AddText({p0.x + sz.x - 44 * sc, p0.y + sz.y - 18 * sc}, IM_COL32(180, 190, 210, 255), buf);
    for (size_t k = 0; k < movable.size(); k++) {
        Color c = hexColor(movable[k]->d->color);
        ImGui::TextColored(ImVec4(c.r / 255.f, c.g / 255.f, c.b / 255.f, 1), "%s", movable[k]->d->name.c_str());
        if (k + 1 < movable.size()) ImGui::SameLine();
    }
    ImGui::End();
}


// The reliability test: shoots the design many times with real-world variation and counts the jams.

// (0.10.15) A feeding jam on a gun with realistic feeding: offer the simple way (rounds go straight in), the owner's
// "just feed" mode for guns whose magazine isn't modelled in detail. True when it was switched.
static bool simpleFeedOffer(sim::Malf m) {
    using sim::Malf;
    if (!A.design.breech.physicalFeed) return false;
    if (m != Malf::FailureToFeed && m != Malf::DoubleFeed && m != Malf::FailureToEject && m != Malf::Stovepipe) return false;
    bool r = ImGui::Button("Use simple feeding for this gun");
    if (tipHover()) ImGui::SetTooltip("Rounds go straight from the magazine into the chamber once the action opens far enough,\n"
                                      "and empty cases are thrown out: no lips, ramp, extractor or ejector to get right.\n"
                                      "Operation tab > Rounds and cases > Feeding switches it back to Realistic.");
    if (r) { A.design.breech.physicalFeed = false; commit(); toast("Simple feeding: rounds go straight in. (Operation tab > Feeding)"); }
    return r;
}

static void reliabilitySection() {
    heading("Reliability test");
    static const int counts[] = {25, 50, 100, 200};
    if (REL.running) {
        float f = REL.target > 0 ? (float)REL.done.load() / REL.target : 0;
        char buf[48];
        std::snprintf(buf, sizeof buf, "%d of %d rounds", REL.done.load(), REL.target);
        ImGui::ProgressBar(f, ImVec2(-1, 0), buf);
        if (ImGui::Button("Stop")) relStop();
        ImGui::SameLine(); ImGui::TextDisabled("Shooting in the background...");
        return;
    }
    static bool init = false;
    if (!init) { REL.rounds = CFG.relRounds; init = true; }
    int ci = 1;
    for (int i = 0; i < 4; i++) if (REL.rounds == counts[i]) ci = i;
    ImGui::SetNextItemWidth(120 * CFG.uiScale);
    if (ImGui::Combo("##relcount", &ci, "25 rounds\0" "50 rounds\0" "100 rounds\0" "200 rounds\0")) REL.rounds = counts[ci];
    ImGui::SameLine();
    if (ImGui::Button("Run reliability test")) relStart();
    tutAnchor("bench:reliability");
    if (tipHover())
        ImGui::SetTooltip("Fires the design over and over with the differences real shooting has: ammunition a little hot\n"
                          "or weak, a clean or dirty action, a firm or loose grip. Every jam is cleared the way you would\n"
                          "(rack it, pick out the stuck case) and counted. Runs in the background; your test bench stays live.");
    // or by hand: for actions the automatic test can't work (a lever, a falling block, anything unusual)
    if (HANDREC.on) {
        ImGui::ProgressBar((float)HANDREC.fired / std::max(1, HANDREC.target), ImVec2(-1, 0), TextFormat("Recording by hand: %d of %d shots, %d jam%s", HANDREC.fired, HANDREC.target, HANDREC.jams, HANDREC.jams == 1 ? "" : "s"));
        if (ImGui::Button("Done: use these shots")) handRecordStop(true);
        ImGui::SameLine();
        if (ImGui::Button("Cancel##handrec")) handRecordStop(false);
    } else {
        if (ImGui::Button("Test it by hand")) handRecordStart();
        if (tipHover()) ImGui::SetTooltip("For a gun the automatic test can't work, or to test it your own way: shoot it on the bench yourself.\n"
                                          "Load, fire, work the action and clear jams by hand; every shot, dry click and jam is counted.\n"
                                          "After the number of rounds chosen above (or when you press Done), your shots stand as the test's result.");
    }
    if (!REL.have) {
        ImGui::TextWrapped("Shoots this design many times and tells you how often it jams, and why.");
        return;
    }
    std::lock_guard<std::mutex> lk(REL.m);
    const auto& R = REL.report;
    ImGui::Text("%s: %d rounds fired%s", REL.designName.c_str(), R.fired, R.manual ? " (action worked by hand)" : "");
    if (!R.cheats.empty()) ImGui::TextColored({1.0f, 0.55f, 0.3f, 1}, "CHEATS ON (%s): not the gun's own result.", R.cheats.c_str());
    ImVec4 col = R.jams == 0 ? colGood() : R.jamRate() < 2 ? colWarn() : colBad();
    if (R.jams == 0) ImGui::TextColored(col, "No jams.");
    else ImGui::TextColored(col, "%d jam%s: %.1f%% of rounds, about one every %.0f", R.jams, R.jams == 1 ? "" : "s", R.jamRate(), R.mrbf());
    for (int m = 1; m < (int)sim::Malf::Count; m++) {
        if (!R.byType[m]) continue;
        ImGui::BulletText("%s: %d", sim::malfName((sim::Malf)m), R.byType[m]);
        if (tipHover()) ImGui::SetTooltip("%s", sim::malfAdvice((sim::Malf)m));
    }
    if (!R.note.empty()) ImGui::TextColored(colBad(), "%s", R.note.c_str());
    for (int m : {(int)sim::Malf::FailureToFeed, (int)sim::Malf::DoubleFeed, (int)sim::Malf::FailureToEject, (int)sim::Malf::Stovepipe})
        if (R.byType[m] && R.cheats.empty()) { if (simpleFeedOffer((sim::Malf)m)) REL.have = false; break; }
    if (!R.events.empty() && ImGui::TreeNode("When they happened")) {
        for (size_t i = 0; i < R.events.size() && i < 40; i++) {
            const auto& e = R.events[i];
            int pc = (int)std::lround((e.power - 1) * 100);
            ImGui::Text("after %3d: %s  (round %+d%%, %s grip)", e.shot, sim::malfName(e.malf), pc,
                        e.limp < 0.08 ? "firm" : e.limp < 0.17 ? "average" : "loose");
        }
        ImGui::TreePop();
    }
    if (R.jams) ImGui::TextDisabled("Hover a jam type for what usually causes it.");
}

static bool detail(StatsDetail d) { return (int)CFG.stats >= (int)d; }

static void muted(const char* t) { ImGui::PushTextWrapPos(0); ImGui::TextDisabled("%s", t); ImGui::PopTextWrapPos(); }
// The arm's freedom: the elbow's swing, the wrist's roll, the hand lifted off the gun, or placed anywhere off it.
// Returns true when something was let go of (so it goes on the undo list).
static bool armFreedom(HandHold& h, const char* which) {
    if (std::string(which) == "butt") return false;
    bool done = false;
    auto fin = [&]() { if (ImGui::IsItemDeactivatedAfterEdit()) done = true; };
    if (!h.on) {
        if (pCheck("Placed (not hanging)", h.free, "Off the gun, the hand hangs at the side. Placed: it's wherever you put it\n(a pouch, a vest, holding a magazine up). Or drag the blue dot at the hand.")) done = true;
        if (h.free) {
            pNumU("Forward##hand", h.pos[0], 5, Q::Length, -1, "The wrist, from the aiming eye: + forward.", SIGNED); fin();
            pNumU("Up##hand", h.pos[1], 5, Q::Length, -1, "+ up (it's usually below the eye: negative).", SIGNED); fin();
            pNumU("Right##hand", h.pos[2], 5, Q::Length, -1, "+ to the right.", SIGNED); fin();
        }
    }
    pNum("Elbow", h.elbow, 1, "%.0f\xc2\xb0", "Swings the elbow round (+ up and out, - down and in). Or drag the blue dot at the elbow."); fin();
    h.elbow = std::clamp(h.elbow, -180.0, 180.0);
    pNum("Wrist roll", h.twist, 1, "%.0f\xc2\xb0", h.on ? "Rolls the hand about the grip (to come over the top, or under)." : "Rolls the hand about the forearm."); fin();
    h.twist = std::clamp(h.twist, -180.0, 180.0);
    if (h.on) { pNumU("Off the gun's side", h.dz, 1, Q::Length, -1, "Lifts the hand away from the side of the gun (a loose hold, fingers off a part).", SIGNED); fin(); }
    return done;
}
static void handControls(const char* title, HandHold& h, const char* which, const char* tip) {
    ImGui::PushID(which);
    bool on = h.on;
    if (ImGui::Checkbox(title, &on)) {
        h.on = on;
        if (on && h.part.empty()) {  // start it in the middle of the gun's side; drag it where it goes
            const auto& br = A.design.breech;
            V2 c = br.on && br.hasFace ? V2{br.face.x + (std::string(which) == "support" ? 120 : std::string(which) == "butt" ? -250 : -40), br.face.y + 25} : V2{0, 0};
            h.at = c; h.angle = defaultHandAngle(which);
            h.under = std::string(which) == "support";   // (a fore-end: knuckles at its top edge)
            for (int i = (int)A.design.bodies.size() - 1; i >= 0; i--) if (sim::inPoly(c.x, c.y, A.design.bodies[i].pts)) { h.part = A.design.bodies[i].id; break; }
            if (h.part.empty() && !A.design.bodies.empty()) h.part = A.design.bodies[0].id;
        }
        commit();
    }
    if (tip && tipHover()) ImGui::SetTooltip("%s", tip);
    if (std::string(which) == "support" && h.on) {
        if (pCheck("Knuckles at the top edge", h.under, "The hand slid down the fore-end's side until its knuckles are level with the top,\nso the fingers wrap over it instead of standing up past it into your sight picture.")) commit();
    }
    if (std::string(which) != "butt" && ImGui::TreeNode(h.on ? "Arm and wrist" : "Where the hand is")) {
        if (armFreedom(h, which)) commit();
        ImGui::TreePop();
    }
    if (h.on) {
        if (std::string(which) != "butt") {
            bool firing = std::string(which) == "firing";
            double a0 = defaultHandAngle(which, ""), a1 = defaultHandAngle(which, firing ? "wrist" : "vertical");
            int st = std::fabs(h.angle - a0) < 0.5 ? 0 : std::fabs(h.angle - a1) < 0.5 ? 1 : 2;
            prop("Style");
            if (ImGui::Combo("##style", &st, firing ? "Pistol grip\0Rifle wrist\0Custom\0" : "Fore-end\0Vertical grip\0Custom\0") && st < 2) { h.angle = st == 0 ? a0 : a1; commit(); }
        }
        pNum("Angle", h.angle, 1, "%.0f\xc2\xb0", "The line the fingers wrap round (the butt pad's line, for the butt). 0 points at the muzzle, 90 straight down.\nOr drag the dot at the end of its green line.");
        int bi = A.design.bodyIndex(h.part);
        ImGui::TextDisabled("On: %s", bi >= 0 ? (A.design.bodies[bi].name.empty() ? h.part.c_str() : A.design.bodies[bi].name.c_str()) : "nothing");
        bool fingersOpen = std::string(which) != "butt" && ImGui::TreeNode("Fingers");
        if (std::string(which) == "firing") tutAnchor("pose:fingers");
        if (fingersOpen) {
            int hand = std::string(which) == "firing" ? 0 : 1;
            A.poseHand = hand;  // (its fingertips show in the view)
            if (ImGui::Button("Zoom to this hand", {-1, 0})) poseFocusHand(hand);
            if (!h.digitsSet) { digitsOf(h, which, h.digits); h.digitsSet = true; }
            prop("Preset", "A starting point for the whole hand. Then drag any fingertip in the view where you want it (the joints follow, within what a real hand can do; Shift-drag just curls it), or pick a digit here and set its joints.");
            if (ImGui::BeginCombo("##preset", "Choose...")) {
                const char* n = handPresets();
                for (int i = 0; *n; i++, n += std::strlen(n) + 1) if (ImGui::Selectable(n)) { applyHandPreset(h, which, handPresetId(i)); commit(); }
                ImGui::EndCombo();
            }
            for (int d = 0; d < DIGIT_COUNT; d++) {
                if (d) ImGui::SameLine(0, 3);
                if (accentButton(digitName(d), A.poseDigit == d, {0, 0})) A.poseDigit = d;
            }
            DigitPose& dp = h.digits[std::clamp(A.poseDigit, 0, DIGIT_COUNT - 1)];
            const char* jn[3] = {"Base joint", "Middle joint", "Tip joint"};
            if (A.poseDigit == DIGIT_THUMB) { jn[0] = "Root (by the wrist)"; jn[1] = "Knuckle"; }
            for (int k = 0; k < 3; k++) pNum(jn[k], dp.bend[k], 1, "%.0f\xc2\xb0", "+ curls it toward the palm.");
            pNum("Spread", dp.spread, 1, "%.0f\xc2\xb0", A.poseDigit == DIGIT_THUMB ? "+ opens the thumb out from the index finger, into an L." : "+ swings it toward the little finger.");
            if (A.poseDigit == DIGIT_THUMB)
                pNum("Across the palm", dp.oppose, 1, "%.0f\xc2\xb0", "Swings the thumb round in front of the palm, turning it so its pad meets the fingers' pads (to touch the little finger, about 80).");
            clampDigit(std::clamp(A.poseDigit, 0, DIGIT_COUNT - 1), dp);
            if (ImGui::IsItemDeactivatedAfterEdit()) commit();
            ImGui::TreePop();
        }
    }
    ImGui::PopID();
}
// "Make it for me": the animation worked out from the gun (core autoanim.cpp) on a thread, as it plays it through the
// physics to check it, which takes a few seconds on a busy gun
namespace {
struct AutoJob { std::vector<std::string> slots; std::vector<Animation> a; std::vector<AutoAnimReport> r; };
std::future<AutoJob> gAutoJob;
std::string gAutoSlot, gAutoNote;
bool gAutoOk = false;
std::map<std::string, std::string> gAutoNotes;   // (0.10.0) what each slot's maker said, for the list of them
std::string clashNote(const AutoAnimReport& r) {
    std::string n;
    if (r.clipsBefore > 0 || r.clipsAfter > 0)
        n += r.clipsAfter == 0 ? " The hands stay clear of the gun." : TextFormat(" The hands touch the gun in %d small spot%s: check them.", r.clipsAfter, r.clipsAfter == 1 ? "" : "s");
    if (r.bodyHits > 0) n += TextFormat(" Moving parts still meet your arms or body in %d spot%s.", r.bodyHits, r.bodyHits == 1 ? "" : "s");
    else if (r.bodyChecked) n += " Nothing moving hits your arms, head or body.";
    return n;
}
void autoAnimTick() {
    if (!gAutoJob.valid() || gAutoJob.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
    AutoJob j = gAutoJob.get();
    int made = 0, good = 0;
    for (size_t i = 0; i < j.slots.size(); i++) {
        std::string note = j.r[i].note;
        if (!j.a[i].keys.empty()) { A.design.anims[j.slots[i]] = j.a[i]; made++; if (j.r[i].ok) good++; note += clashNote(j.r[i]); }
        gAutoNotes[j.slots[i]] = note;
    }
    if (made) { A.nextLabel = made > 1 ? "Animations made for you" : "Animation made for you"; commit(); }
    if (j.slots.size() == 1) {
        gAutoNote = gAutoNotes[j.slots[0]]; gAutoOk = j.r[0].ok;
        if (!j.a[0].keys.empty()) { A.animSlot = gAutoSlot; A.animT = 0; A.animPreview = false; }
        toast(gAutoNote);
    } else {
        gAutoNote.clear();
        toast(TextFormat("Made %d of %d animations (%d checked working in the physics). Each one's note is in the list.", made, (int)j.slots.size(), good));
    }
}
void startAuto(const std::vector<std::string>& slots) {
    poseAnimBody();   // (your character's shoulders and arms, or the mannequin's)
    Design copy = A.design;
    gAutoJob = std::async(std::launch::async, [copy, slots] {
        AutoJob j;
        for (auto& s : slots) { AutoAnimReport r; Animation a = autoAnimate(copy, s, &r); j.slots.push_back(s); j.a.push_back(a); j.r.push_back(r); }
        return j;
    });
}
}  // namespace
// Recorded animations: keys on a timeline where both hands are; the hands go smoothly through them
static void animSection() {
    bool open = section("Animations", A.animEdit);
    tutAnchor("anim:section");
    if (!open) return;
    auto& D = A.design;
    bool playing = A.S && sim::animPlaying(*A.S);
    if (pCheck("Edit an animation", A.animEdit, "On: the hands you drag are the animation's, at the moment on its timeline.\n"
                                               "Off: they're the hold's again.")) { A.animPreview = false; if (!A.animEdit) A.animT = 0; }
    tutAnchor("anim:edit");
    autoAnimTick();
    {   // (0.10.0, the owner's: "the animation maker needs to make reloads, inspecting and bolt racking too") every one the
        // game can work out, in one place, without opening the editor
        bool busy = gAutoJob.valid();
        static const char* SL[] = {"work_action", "reload", "reload_empty", "inspect", "clear_jam"};
        ImGui::SeparatorText("Made for you");
        tutAnchor("anim:auto");
        float w = ImGui::GetContentRegionAvail().x;
        for (const char* s : SL) {
            ImGui::PushID(s);
            bool has = D.anims.count(s) && !D.anims[s].keys.empty();
            ImGui::BeginDisabled(busy || (A.S && sim::animPlaying(*A.S)));
            if (ImGui::Button(has ? ICON_FA_ROTATE "##re" : ICON_FA_WAND_MAGIC_SPARKLES "##mk", {ImGui::GetFrameHeight() * 1.4f, 0})) { gAutoSlot = s; gAutoNote.clear(); startAuto({s}); }
            ImGui::EndDisabled();
            if (tipHover()) ImGui::SetTooltip(has ? "Make it again (replaces its keys; Undo brings them back)" : "Make it for me");
            ImGui::SameLine();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(animSlotName(D, s).c_str());
            ImGui::SameLine(w * 0.62f);
            ImGui::TextDisabled("%s", has ? "made" : "plain");
            auto it = gAutoNotes.find(s);
            if (it != gAutoNotes.end() && tipHover()) ImGui::SetTooltip("%s", it->second.c_str());
            ImGui::PopID();
        }
        ImGui::BeginDisabled(busy || (A.S && sim::animPlaying(*A.S)));
        if (accentButton(busy ? "Working them out..." : ICON_FA_WAND_MAGIC_SPARKLES "  Make the missing ones", false, {-1, 0})) {
            std::vector<std::string> miss;
            for (const char* s : SL) if (!D.anims.count(s) || D.anims[s].keys.empty()) miss.push_back(s);
            if (miss.empty()) toast("Every one is made already: the arrows next to them make one again.");
            else startAuto(miss);
        }
        ImGui::EndDisabled();
        if (tipHover()) ImGui::SetTooltip("Works out working the action, reloading (a fresh magazine, a stripper clip, or rounds one by\n"
                                          "one), inspecting and clearing a jam from the gun: hands kept out of the gun, your arms, head and\n"
                                          "body clear of what moves, each played through the physics to check it does the job.");
    }
    if (!A.animEdit) { muted("Or record your own: reload, inspect, clear a jam, or work a control, with hands you place."); return; }
    auto slots = animSlots(D);
    if (std::find(slots.begin(), slots.end(), animBase(A.animSlot)) == slots.end()) A.animSlot = slots.front();
    prop("Animation");
    if (ImGui::BeginCombo("##aslot", animSlotName(D, animBase(A.animSlot)).c_str())) {
        for (auto& s : slots) {
            int n = 0, made = 0;
            for (auto& v : animVersions(D, s)) { auto it = D.anims.find(v); if (it != D.anims.end() && !it->second.keys.empty()) { n += (int)it->second.keys.size(); made++; } }
            std::string lab = animSlotName(D, s) + (made > 1 ? "  (" + std::to_string(made) + " versions)" : n ? "  (" + std::to_string(n) + (n == 1 ? " key)" : " keys)") : "  (not animated)");
            if (ImGui::Selectable(lab.c_str(), s == animBase(A.animSlot))) { A.animSlot = s; A.animT = 0; A.animPreview = false; }
        }
        ImGui::EndCombo();
    }
    tutAnchor("anim:slot");
    {   // versions of this animation: the game picks one at random each time it plays (a few reloads, for variety)
        auto vers = animVersions(D, A.animSlot);
        if (std::find(vers.begin(), vers.end(), A.animSlot) == vers.end()) A.animSlot = vers.front();
        prop("Version", "Make a few versions of this animation and the game picks one at random each time\n(versions with no keys are left out). Each is edited on its own timeline.");
        tutAnchor("anim:versions");
        for (size_t i = 0; i < vers.size(); i++) {
            ImGui::PushID((int)i);
            if (accentButton(std::to_string(i + 1).c_str(), vers[i] == A.animSlot, {26 * CFG.uiScale, 0})) { A.animSlot = vers[i]; A.animT = 0; A.animPreview = false; }
            ImGui::PopID();
            ImGui::SameLine(0, 3);
        }
        bool hasKeys = D.anims.count(A.animSlot) && !D.anims[A.animSlot].keys.empty();
        if (ImGui::SmallButton("+ New")) { std::string v = newAnimVersion(D, A.animSlot); D.anims[v] = Animation{}; A.animSlot = v; A.animT = 0; commit(); }
        if (tipHover()) ImGui::SetTooltip("Another version, empty: record it on its own timeline");
        if (hasKeys) {
            ImGui::SameLine(0, 3);
            if (ImGui::SmallButton("+ Copy")) { std::string v = newAnimVersion(D, A.animSlot); Animation c = D.anims[A.animSlot]; D.anims[v] = c; A.animSlot = v; A.animT = 0; commit(); }
            if (tipHover()) ImGui::SetTooltip("Another version starting as a copy of this one, to change a little");
        }
        if (A.animSlot.find('~') != std::string::npos) {
            ImGui::SameLine(0, 3);
            if (ImGui::SmallButton("Delete")) { D.anims.erase(A.animSlot); A.animSlot = animBase(A.animSlot); A.animT = 0; commit(); }
            if (tipHover()) ImGui::SetTooltip("Delete this version (the others stay)");
        }
        int made = 0; for (auto& v : vers) if (D.anims.count(v) && !D.anims[v].keys.empty()) made++;
        if (made > 1) muted(TextFormat("%d versions: the game picks one at random each time.", made));
    }
    if (canAutoAnimate(A.animSlot)) {   // the animation worked out for you, the hands kept out of the gun, checked in the physics
        bool busy = gAutoJob.valid();
        bool has = D.anims.count(A.animSlot) && !D.anims[A.animSlot].keys.empty();
        ImGui::BeginDisabled(busy || (A.S && sim::animPlaying(*A.S)));
        if (accentButton(busy ? "Working it out..." : has ? ICON_FA_WAND_MAGIC_SPARKLES "  Make it for me (replaces these keys)" : ICON_FA_WAND_MAGIC_SPARKLES "  Make it for me", false, {-1, 0})) {
            gAutoSlot = A.animSlot; gAutoNote.clear();
            startAuto({A.animSlot});
        }
        ImGui::EndDisabled();
        if (tipHover()) ImGui::SetTooltip("Works this animation out from the gun: where the hand takes hold, the fingers curled round\n"
                                          "the part until they touch it, the hand lifted clear of the gun as it comes and goes.\n"
                                          "Then it's played through the physics to check it does the job (the action opens and\n"
                                          "comes home, a fresh magazine goes in). Change any key afterwards. Undo brings yours back.");
        if (!busy && !gAutoNote.empty() && gAutoSlot == A.animSlot) ImGui::TextColored(gAutoOk ? ImVec4(0.55f, 0.85f, 0.55f, 1) : ImVec4(0.95f, 0.75f, 0.35f, 1), "%s", gAutoNote.c_str());
    }
    Animation& an = D.anims[A.animSlot];
    static std::map<std::string, double> spans;   // how long each timeline is shown (it grows with its keys)
    double len = animLength(an), span = std::max({2.0, len + 0.5, spans[A.animSlot]});
    if (an.keys.empty()) muted("Not animated yet: on the bench the plain action happens. Move the time slider, then drag a hand: a key is made there. The hands start and end in the aiming hold.");
    else muted(TextFormat("%d %s, %.2f s long. Move the slider and drag a hand to add a key; drag one at a key to change it.", (int)an.keys.size(), an.keys.size() == 1 ? "key" : "keys", len));
    // the timeline, with the keys marked on it
    float t = (float)A.animT;
    ImGui::SetNextItemWidth(-1);
    if (ImGui::SliderFloat("##atime", &t, 0, (float)span, "%.2f s")) { A.animT = t; A.animPreview = false; }
    tutAnchor("anim:time");
    {
        ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
        auto* dl = ImGui::GetWindowDrawList();
        float pad = ImGui::GetStyle().GrabMinSize / 2 + 2;
        for (auto& k : an.keys) {
            float x = a.x + pad + (b.x - a.x - 2 * pad) * (float)(k.t / span);
            bool here = std::fabs(k.t - A.animT) < 0.03;
            dl->AddTriangleFilled({x, b.y - 2}, {x - 4, b.y + 5}, {x + 4, b.y + 5}, here ? IM_COL32(255, 205, 60, 255) : IM_COL32(110, 230, 140, 255));
        }
        ImGui::Dummy({0, 6 * CFG.uiScale});
    }
    {
        double s = span;
        if (pNum("Timeline", s, 0.1, "%.1f s", "How long the timeline is. Make it longer for a longer animation (up to 60 s).\nIt never gets shorter than its last key.")) {
            spans[A.animSlot] = std::clamp(s, 0.5, 60.0);
        }
    }
    float w3 = (ImGui::GetContentRegionAvail().x - 2 * ImGui::GetStyle().ItemSpacing.x) / 3;
    if (ImGui::Button("< Key", {w3, 0})) { for (int i = (int)an.keys.size() - 1; i >= 0; i--) if (an.keys[i].t < A.animT - 0.031) { A.animT = an.keys[i].t; break; } A.animPreview = false; }
    ImGui::SameLine();
    if (ImGui::Button(A.animPreview ? "Stop" : "Preview", {w3, 0})) { A.animPreview = !A.animPreview; if (A.animPreview && A.animT >= len - 1e-3) A.animT = 0; }
    if (tipHover()) ImGui::SetTooltip("Plays the hands only, the gun standing still.");
    ImGui::SameLine();
    if (ImGui::Button("Key >", {w3, 0})) { for (auto& k : an.keys) if (k.t > A.animT + 0.031) { A.animT = k.t; break; } A.animPreview = false; }
    ImGui::BeginDisabled(an.keys.empty() || playing);
    bool playIt = ImGui::Button("Play on the gun", {-1, 0});
    tutAnchor("anim:play");
    if (playIt) {
        A.animPreview = false;
        A.S->design.anims = D.anims;
        sim::playAnim(*A.S, A.animSlot, true);   // (this version, not a random one)
        A.running = true;
    }
    if (tipHover()) ImGui::SetTooltip("Runs it for real: gripping hands pull their parts through the physics.\nIf the gun doesn't work that way, it shows (a slide not pulled back far enough won't chamber).");
    ImGui::EndDisabled();
    if (A.animPreview) {   // the hands move along; the slider follows
        A.animT += GetFrameTime();
        if (A.animT > len) { A.animT = len; A.animPreview = false; }
    }
    // the key here, if any
    int ki = animKeyAt(an, A.animT);
    if (ki >= 0) {
        AnimKey& k = an.keys[ki];
        heading("This key");
        double kt = k.t;
        if (pNum("Time", kt, 0.01, "%.2f s", "When the hands get here, from the start.")) {
            k.t = std::max(0.0, kt); A.animT = k.t;
            std::stable_sort(an.keys.begin(), an.keys.end(), [](const AnimKey& x, const AnimKey& y) { return x.t < y.t; });
            ki = animKeyAt(an, A.animT); if (ki < 0) return;
        }
        AnimKey& kk = an.keys[ki];
        bool edit = false;
        edit |= pCheck("Firing hand", kk.firing.on, "On the gun at this key. Off: away from the gun (it hangs at the side).");
        if (kk.firing.on) edit |= pCheck("  grips its part", kk.gripF, "From here the hand holds the part it's on and moves it, until a key lets go.");
        edit |= pCheck("Support hand", kk.support.on, "On the gun at this key. Off: away from the gun.");
        if (kk.support.on) edit |= pCheck("  grips its part##s", kk.gripS, "From here the hand holds the part it's on (a slide, a bolt handle, a catch)\nand moves it, until a key lets go.");
        tutAnchor("anim:grip");
        {   // which part each gripping hand holds: any moving part (the slide, a bolt, a handle, the magazine, a lever)
            auto holds = [&](const char* label, const char* id, HandHold& h) {
                prop(label, "The part this hand takes hold of and moves from this key on.\nFixed parts are greyed: a hand can't move them.");
                ImGui::PushID(id);
                if (ImGui::BeginCombo("##holds", bname(h.part).c_str())) {
                    for (int pass = 0; pass < 2; pass++)   // moving parts first, then the fixed ones (greyed)
                        for (auto& b : D.bodies) {
                            if ((pass == 0) == b.fixed) continue;
                            ImGui::BeginDisabled(b.fixed);
                            if (ImGui::Selectable((bname(b.id) + "##" + b.id).c_str(), h.part == b.id)) {
                                h.part = b.id;
                                for (auto& k2 : an.keys) {   // the rest of this hold (until a key lets go) takes the same part
                                    if (k2.t <= kk.t + 1e-9) continue;
                                    bool g = (&h == &kk.firing) ? k2.gripF : k2.gripS;
                                    if (!g) break;
                                    ((&h == &kk.firing) ? k2.firing : k2.support).part = b.id;
                                }
                                edit = true;
                            }
                            ImGui::EndDisabled();
                        }
                    ImGui::EndCombo();
                }
                ImGui::PopID();
            };
            if (kk.firing.on && kk.gripF) holds("Firing hand holds", "hf", kk.firing);
            if (kk.support.on && kk.gripS) holds("Support hand holds", "hs", kk.support);
        }
        static const char* EVS[] = {"", "dropmag", "freshmag", "clipin", "strip", "clipout", "loadround", "loadfill", "lockback", "release"};
        int ev = 0;
        for (int e = 1; e < 10; e++) if (kk.event == EVS[e]) ev = e;
        prop("Magazine", "What happens as the hands reach this key.\nDrop it: the magazine is let go and falls out (or slides out sideways).\n"
             "Fresh one in: a full magazine goes into the well.\nClip in hand: a stripper clip of rounds appears in the support hand.\n"
             "Strip the rounds in: they go into the magazine one by one, until the next key\n(push the support hand's thumb down over that time).\n"
             "Throw the clip away: the empty clip goes.\nLoad a round: one round pushed in by hand (a built-in magazine with room, else the open chamber).\n"
             "Fill it up: the built-in magazine topped up.\nLock the slide back: the bolt catch pushed up; the slide or bolt stays back once it's past the catch\n(the gun needs a bolt catch: Operation tab > Bolt catch).\nLet the slide go: the catch pressed down, the slide runs home.");
        if (ImGui::Combo("##aev", &ev, "Nothing\0Drop it\0Fresh one in\0Clip in hand\0Strip the rounds in\0Throw the clip away\0Load a round\0Fill it up\0Lock the slide back\0Let the slide go\0")) { kk.event = EVS[ev]; edit = true; }
        if (ev >= 3 && ev <= 5) {
            int left = clipAt(D, an, kk.t + 1e-6);
            ImGui::TextDisabled(left >= 0 ? "Clip of %d (Rounds per clip, on the magazine): %d left here" : "Clip of %d: none in the hand here", clipSizeOf(D), left);
        }
        tutAnchor("anim:mag");
        if (ImGui::TreeNode("Arms at this key")) {   // elbows, wrists, hands placed off the gun
            ImGui::TextDisabled("Firing hand"); ImGui::PushID("fk"); edit |= armFreedom(kk.firing, "firing"); ImGui::PopID();
            ImGui::TextDisabled("Support hand"); ImGui::PushID("sk"); edit |= armFreedom(kk.support, "support"); ImGui::PopID();
            ImGui::TreePop();
        }
        // the gun itself at this key: lifted to look at, tipped to see into the port
        if (ImGui::TreeNodeEx("The gun at this key", ImGuiTreeNodeFlags_DefaultOpen)) {
            muted("Moves the whole gun from where the hold has it, about the firing hand. Hands on it go with it. Or drag the pink Gun dot to move it, and the Aim dot to point it (Shift: roll).");
            bool g = false;
            g |= pNumU("Forward", kk.gun[0], 1, Q::Length, -1, "+ away from you.", SIGNED);
            g |= pNumU("Up", kk.gun[1], 1, Q::Length, -1, "+ up.", SIGNED);
            g |= pNumU("Right", kk.gun[2], 1, Q::Length, -1, "+ toward the gun's right side.", SIGNED);
            g |= pNum("Muzzle up", kk.gun[3], 1, "%.0f\xc2\xb0", "+ raises the muzzle.");
            g |= pNum("Turn", kk.gun[4], 1, "%.0f\xc2\xb0", "+ swings the muzzle to the right.");
            g |= pNum("Roll", kk.gun[5], 1, "%.0f\xc2\xb0", "+ rolls the top of the gun to the right (to look into a port on the left, roll it right).");
            static bool gunDirty = false;   // saved (for undo) once the field is let go
            if (g) gunDirty = true;
            if (gunDirty && !ImGui::IsAnyItemActive()) { gunDirty = false; edit = true; }
            if (gunMoved(kk.gun) && ImGui::Button("Back to the hold##gun", {-1, 0})) { for (double& v : kk.gun) v = 0; edit = true; }
            ImGui::TreePop();
        }
        if (edit) commit();
        if (ImGui::Button("Delete this key", {-1, 0})) { an.keys.erase(an.keys.begin() + ki); commit(); }
    }
    if (ki < 0 && ImGui::Button("Add a key here", {-1, 0})) { editHand(0); commit(); }
    if (ki < 0 && tipHover()) ImGui::SetTooltip("A key at this moment, with the hands and the gun where they are now.\nThen move the gun or drag a hand.");
    if (!an.keys.empty()) {
        ImGui::Dummy({0, 2 * CFG.uiScale});
        if (ImGui::Button("Clear this animation", {-1, 0})) ImGui::OpenPopup("##aclear");
        if (ImGui::BeginPopup("##aclear")) {
            ImGui::TextUnformatted("Remove every key? (Undo brings them back.)");
            if (ImGui::Button("Clear it")) { an.keys.clear(); A.animT = 0; commit(); ImGui::CloseCurrentPopup(); }
            ImGui::EndPopup();
        }
    }
}
static void posePanel() {
    auto& P = A.design.pose;
    ImGui::PushFont(gFontBold, 18.0f); ImGui::TextUnformatted("Pose"); ImGui::PopFont();
    std::string held = heldWith(A.design);
    ImGui::TextDisabled("%s", held.empty() ? "Place the firing hand to hold it." : ("Held with " + held + (P.butt.on ? ", against the shoulder." : ".")).c_str());
    if (playerCharacter()) {
        if (pCheck("My character", CFG.poseCharacter, "On: your character (main menu > Your character) holds the gun, with its own arm lengths.\nOff: the plain mannequin.")) saveSettings();
    } else muted("Make your own character on the main menu (Your character) and it holds the gun here instead of the mannequin.");
    ImGui::Dummy({0, 4 * CFG.uiScale});
    // which hold
    for (int h = 0; h < HOLD_COUNT; h++) {
        if (h) ImGui::SameLine();
        if (accentButton(holdName(h), A.poseHold == h, {0, 0})) { A.poseHold = h; poseView(); }
        tutAnchor(h == 0 ? "pose:holds" : "pose:holds2");
    }
    ImGui::Dummy({0, 4 * CFG.uiScale});
    if (section("Body", !A.animEdit)) {
        BodyHold& b = P.hold[A.poseHold];
        if (!b.set) b = holdOf(A.design, A.poseHold);
        BodyHold was = b;
        muted("Drag the orange dot over the head to move the body. Seen from the side it moves along and up the gun; turn the view to look from the front or above and it moves across, putting the gun off to the side. These numbers are where the aiming eye sits against the gun.");
        pNumU("Eye X", b.eye.x, 2, Q::Length, -1, "Along the gun: + toward the muzzle.", SIGNED);
        double up = -b.eye.y;
        if (pNumU("Eye Y", up, 2, Q::Length, -1, "Up and down: + is up.", SIGNED)) b.eye.y = -up;
        pNumU("Eye Z", b.eyeZ, 2, Q::Length, -1, "Across the gun: + is the gun's right side.", SIGNED);
        pNum("Body turned", b.yaw, 1, "%.0f\xc2\xb0", "The body turned against the gun (+ to the right). Rifle shooters stand bladed.");
        pNum("Muzzle down", b.tilt, 1, "%.0f\xc2\xb0", "The gun tipped against the body: about 35 for a lowered gun, 0 when aiming.");
        if (P.butt.on) {
            pNumU("Shoulder forward", b.pocket[0], 2, Q::Length, -1, "Where the butt beds into the shoulder, from the eye: + forward. Or drag the orange Shoulder dot.", SIGNED);
            double down = -b.pocket[1];
            if (pNumU("Shoulder down", down, 2, Q::Length, -1, "How far below the eye the shoulder pocket is.", SIGNED)) b.pocket[1] = -down;
            pNumU("Shoulder across", b.pocket[2], 2, Q::Length, -1, "Across the body from the eye: + toward the right.", SIGNED);
        }
        if (std::memcmp(&was, &b, sizeof b) != 0 || !was.set) { b.set = true; }
        if (ImGui::IsItemDeactivatedAfterEdit()) commit();
        if (P.butt.on && ImGui::Button("Put the shoulder on the butt", {-1, 0})) { poseBedShoulder(); commit(); }
        if (P.butt.on && tipHover()) ImGui::SetTooltip("Moves the shoulder pocket to wherever the butt is now. The eye stays where it is,\nso line the eye up with the sights first.");
        if (ImGui::Button("Reset this hold", {-1, 0})) { b = BodyHold(); b = holdOf(A.design, A.poseHold); b.set = false; commit(); poseView(); }
    }
    if (section("Hands and shoulder", !A.animEdit)) {
        muted("Drag a green dot to move it onto any part, and the dot at the end of its line to turn it. All three holds share them.");
        handControls("Firing hand", P.firing, "firing", "The hand on the trigger.");
        handControls("Support hand", P.support, "support", "The other hand. Off: held with one hand.");
        handControls("Stock in the shoulder", P.butt, "butt", "Where the gun beds into the shoulder (a stock's butt). Off: nothing touches the shoulder.");
    }
    animSection();
    PoseReport R = poseReport();
    if (R.rightShort > 0.5) ImGui::TextColored(colBad(), "The firing arm can't reach: %s short.", fmtQ(Q::Length, R.rightShort, 0).c_str());
    if (R.leftShort > 0.5) ImGui::TextColored(colBad(), "The support arm can't reach: %s short.", fmtQ(Q::Length, R.leftShort, 0).c_str());
    if (P.butt.on) {
        if (R.buttIn) ImGui::TextColored(colGood(), "The butt sits in the shoulder.");
        else ImGui::TextColored(colWarn(), "The butt is %s from the shoulder pocket (the orange ball).", fmtQ(Q::Length, R.buttOff, 0).c_str());
    }
    ImGui::Dummy({0, 6 * CFG.uiScale});
    if (ImGui::Button("Done posing", {-1, 0})) { leavePose(); A.running = true; }
}
// The fitting bench: your attachments, the ones on the gun, loadouts
static float fS() { return CFG.uiScale; }
static void fitPanel() {
    heading("Attachments");
    muted("Pick one, then click a rail's slot or a matching point on the gun (Shift-click to fit another the same). Right-click stops.");
    auto files = attachmentFiles();
    if (files.empty()) muted("Your Attachments folder is empty: make one in the designer with New > A new attachment.");
    ImGui::BeginChild("##attlist", {0, std::min(200 * fS(), (float)(files.size() + 1) * ImGui::GetTextLineHeightWithSpacing() + 8 * fS())}, ImGuiChildFlags_Borders);
    for (auto& f : files) {
        if (ImGui::Selectable(f.c_str(), A.fitPick == f)) {
            if (A.fitPick == f) A.fitPick.clear();
            else {
                Design d;
                if (!loadAttachment(f, d)) toast("Couldn't read " + f + ".");
                else if (d.attach.job == "tripod") {   // (0.10.5) a tripod stands on the ground: you carry it out and set it down
                    if (A.rangeFit) { rangeTakeTripod(f); toast("You'll carry the " + f + " back out: U sets it down, then F puts the gun on it."); }
                    else toast("Tripods aren't fitted to the gun: on the range, set one down (U) and put the gun on it (F).");
                } else { A.fitPick = f; A.fitPickD = d; }
            }
        }
        if (ImGui::IsItemHovered() && A.fitPick != f) {
            Design d;
            if (loadAttachment(f, d)) ImGui::SetTooltip("%s\nMounts on: %s%s\n%.0f g", attachJobName(d.attach.job), d.attach.mount.c_str(),
                                                       d.attach.mount == "Picatinny" ? TextFormat(" (%.0f mm of rail)", d.attach.clamp) : "", attachmentMass(d));
        }
    }
    ImGui::EndChild();
    heading("On this gun");
    if (A.fitItems.empty()) muted("Nothing yet.");
    double total = 0;
    for (int k = 0; k < (int)A.fitItems.size(); k++) {
        auto& it = A.fitItems[k];
        total += attachmentMass(it.att);
        const auto& job = it.att.attach.job;
        bool sw = job == "light" || job == "laser" || job == "bipod" || (job == "optic" && it.att.attach.optic.lit);
        if (sw) {   // what can be switched: on or off as it goes to the range (Alt there switches it too)
            ImGui::PushID(k);
            ImGui::Checkbox("##on", &it.on);
            if (tipHover()) ImGui::SetTooltip("%s", job == "bipod" ? "Legs down (ticked) or folded." : job == "optic" ? "Its reticle lit, or not." : "Switched on, or off.");
            ImGui::PopID();
            ImGui::SameLine();
        }
        if (ImGui::Selectable(TextFormat("%s##fit%d", it.att.name.c_str(), k), A.fitSel == k)) A.fitSel = A.fitSel == k ? -1 : k;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", siteLabel(it.site).c_str());
    }
    if (!A.fitItems.empty()) ImGui::TextDisabled("Together they weigh %s.", fmtQ(Q::PartMass, total).c_str());
    if (A.fitSel >= 0 && A.fitSel < (int)A.fitItems.size()) {
        auto& it = A.fitItems[A.fitSel];
        ImGui::TextDisabled("%s", siteLabel(it.site).c_str());
        auto ss = fit::sites(A.design, A.fitItems);
        const fit::Site* s = nullptr; for (auto& x : ss) if (x.key() == it.site) s = &x;
        if (s && s->rail) {   // slide it along its rail, a slot at a time
            float w2 = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2;
            for (int dir : {-1, 1}) {
                if (dir > 0) ImGui::SameLine();
                if (ImGui::Button(dir < 0 ? "< A slot back##fs" : "A slot forward >##fs", {w2, 0})) {
                    double to = fit::snapAlong(*s, it.along + dir * mounts::SLOT_PITCH);
                    std::string why = fit::check(A.design, A.fitItems, it.att, *s, to, A.fitSel);
                    if (std::fabs(to - it.along) < 1e-6) toast("That's the end of the rail.");
                    else if (!why.empty()) toast("It can't go there: " + why + ".");
                    else { it.along = to; it.xf = fit::place(it.att, *s, to); }
                }
            }
        }
        if (dangerButton("Take it off", {-1, 0})) {
            int k = A.fitSel;
            bool carries = false; for (auto& o : A.fitItems) if (o.site.rfind("a" + std::to_string(k) + ":", 0) == 0) carries = true;
            if (carries) toast("Take off what's mounted on it first.");
            else {
                bool wasMag = A.fitItems[k].att.attach.job == "magazine";
                A.fitItems.erase(A.fitItems.begin() + k);
                for (auto& o : A.fitItems) if (o.site[0] == 'a') {   // (items on adapters after it shift down one)
                    int j = std::atoi(o.site.c_str() + 1);
                    if (j > k) o.site = "a" + std::to_string(j - 1) + o.site.substr(o.site.find(':'));
                }
                A.fitSel = -1;
                if (wasMag) restartTest();   // (the gun's own magazine back)
            }
        }
    }
    heading("Loadouts");
    static char nm[64] = "";
    if (ImGui::IsWindowAppearing() || !nm[0]) std::snprintf(nm, sizeof nm, "%s", A.design.name.c_str());
    ImGui::SetNextItemWidth(-80 * fS());
    ImGui::InputText("##loadname", nm, sizeof nm);
    ImGui::SameLine();
    if (ImGui::Button("Save##load", {-1, 0})) { if (saveLoadout(nm)) toast(std::string("Saved loadout ") + nm + " to your Loadouts folder."); }
    if (tipHover()) ImGui::SetTooltip("Which attachments go where on this gun. The gun's blueprint isn't changed.");
    auto lf = loadoutFiles();
    if (!lf.empty() && ImGui::BeginCombo("##loads", "Load a loadout...")) {
        for (auto& f : lf) if (ImGui::Selectable(f.c_str())) { loadLoadout(f); A.fitSel = -1; }
        ImGui::EndCombo();
    }
    ImGui::Dummy({0, 6 * fS()});
    if (A.rangeFit) { if (accentButton("Back to the range", true, {-1, 0})) backToRange(); }
    else if (ImGui::Button("Done", {-1, 0})) { leaveFitting(); A.running = true; }
}
void testPanel() {
    panelHeader();
    if (!A.S) { ImGui::PopItemWidth(); ImGui::End(); return; }
    if (A.posing) { posePanel(); ImGui::PopItemWidth(); ImGui::End(); return; }
    if (A.fitting) { fitPanel(); ImGui::PopItemWidth(); ImGui::End(); return; }
    auto& S = *A.S;
    if (A.design.attach.on || A.wiggle) {   // (0.10.4) an attachment in Wiggle: only its moving parts; (0.10.16) a gun too
        ImGui::PushFont(gFontBold, 18.0f); ImGui::TextUnformatted("Wiggle"); ImGui::PopFont();
        ImGui::PushTextWrapPos(0);
        if (A.design.attach.on) {
            ImGui::TextDisabled("Drag any part: it moves as its pins, slots and springs allow, the way a folding bipod or a flip-up sight would.");
            ImGui::TextDisabled("Fitted on a gun it rides as one piece.");
        } else {
            ImGui::TextDisabled("Drag any part: it moves as its pins, slots and springs allow. Rack the slide, swing a lever, push the trigger.");
            ImGui::TextDisabled("It's empty here and nothing fires: the Test bench is for loading and firing.");
        }
        ImGui::PopTextWrapPos();
        ImGui::Dummy({0, 4 * CFG.uiScale});
        if (ImGui::Button("Put it back as drawn", {-1, 0})) restartTest();
        if (accentButton("Back to designing it", true, {-1, 0})) setMode(Mode::Build);
        if (!A.design.attach.on) {   // (0.10.17) why it moves the way it does
            ImGui::Dummy({0, 6 * CFG.uiScale});
            liveCheckCard();
        }
        ImGui::PopItemWidth(); ImGui::End(); return;
    }
    if (A.design.energy.on) {   // an energy weapon: its charge and battery, nothing of a real gun's
        const EnergyDef& e = A.design.energy;
        ImGui::PushFont(gFontBold, 18.0f);
        if (energy::melted()) ImGui::TextColored(colBad(), "Melted: it's broken");
        else if (energy::venting()) ImGui::TextColored(colWarn(), "Overheated: cooling down...");
        else if (energy::swapping()) ImGui::TextColored(colWarn(), "Changing the battery...");
        else if (energy::charge() < 1) ImGui::TextColored(colWarn(), e.power == "battery" ? "Battery flat: change it (R)" : "Recharging...");
        else ImGui::TextColored(colGood(), "Ready");
        ImGui::PopFont();
        ImGui::TextDisabled("%s   \xC2\xB7   %d / %d %s   \xC2\xB7   %s", energyKindName(e.kind), energy::shown(A.design), e.shots, e.kind == "beam" ? "charge" : "shots",
                            e.power == "battery" ? "battery" : "its own power");
        {   // heat (0.9.24)
            heat::Energy he = heat::energy(A.design);
            double hp = energy::heatPct();
            float f = (float)std::clamp(hp / std::max(100.0, he.meltAt), 0.0, 1.0);
            ImGui::PushStyleColor(ImGuiCol_PlotHistogram, hp < 60 ? ImVec4{0.35f, 0.67f, 1.f, 1.f} : hp < 100 ? ImVec4{1.f, 0.78f, 0.3f, 1.f} : ImVec4{1.f, 0.32f, 0.24f, 1.f});
            ImGui::ProgressBar(f, {-1, 0}, TextFormat("Heat %.0f%%  (cuts out at 100, melts at %.0f)", hp, he.meltAt));
            ImGui::PopStyleColor();
            if (energy::fizzles() > 0) ImGui::TextDisabled("%d shot%s fizzled from the heat", energy::fizzles(), energy::fizzles() == 1 ? "" : "s");
            if ((hp > 1 || energy::melted()) && ImGui::Button("Cool it down (a new one if it melted)", {-1, 0})) energy::reset(A.design);
        }
        ImGui::Dummy({0, 4 * CFG.uiScale});
        ImGui::PushTextWrapPos(0);
        ImGui::TextDisabled("%s fires it down the range. %s%s", keyName(keyOf(Act::Fire)), e.power == "battery" ? keyName(keyOf(Act::Reload)) : "",
                            e.power == "battery" ? " changes the battery." : "It recharges itself when you stop firing.");
        ImGui::TextDisabled("Take it to the firing range to shoot at targets and NPCs.");
        ImGui::PopTextWrapPos();
        ImGui::PopItemWidth(); ImGui::End(); return;
    }
    bool batt = sim::inBattery(S);
    sim::Body* mag = sim::seatedMag(S);   // removable (latched) or built in

    if (std::string ch = sim::cheatsOn(S); !ch.empty()) {
        ImGui::TextColored({1.0f, 0.55f, 0.3f, 1}, "Cheats on: %s", ch.c_str());
        if (tipHover()) ImGui::SetTooltip("Not realistic: switch them off in Settings > Cheats.");
    }
    // ---- the state of the gun, in one line, then what to do about it
    ImGui::PushFont(gFontBold, 18.0f);
    if (S.malf != sim::Malf::None) ImGui::TextColored(colBad(), "Jammed: %s", sim::malfName(S.malf));
    else if (!A.running) ImGui::TextDisabled("Paused");
    else if (sim::hasCylinder(S)) {   // a revolver: what's left in the cylinder
        int live = sim::cylinderLive(S);
        if (live > 0) ImGui::TextColored(colGood(), "Ready");
        else ImGui::TextColored(colWarn(), "Cylinder empty: reload (R)");
    }
    else if (batt && S.chambered) ImGui::TextColored(colGood(), "Ready");
    else if (batt && S.spent) ImGui::TextColored(colWarn(), "Empty case in the chamber");
    else if (batt) ImGui::TextColored(colWarn(), "Chamber empty");
    else ImGui::TextUnformatted("Action open");
    ImGui::PopFont();
    if (S.malf != sim::Malf::None) { ImGui::PushTextWrapPos(0); ImGui::TextDisabled("%s", sim::malfAdvice(S.malf)); ImGui::PopTextWrapPos(); }
    if (S.malf != sim::Malf::None && simpleFeedOffer(S.malf)) restartTest();
    std::string line = std::to_string(S.shots) + (S.shots == 1 ? " shot" : " shots");
    if (S.magTmpl) line += mag ? "   \xC2\xB7   magazine " + std::to_string(mag->rounds) + "/" + std::to_string(S.magTmpl->magCap) : "   \xC2\xB7   no magazine";
    else if (mag && mag->d) line += "   \xC2\xB7   magazine " + std::to_string(mag->rounds) + "/" + std::to_string(mag->d->magCap) + " (built in)";
    else if (sim::hasCylinder(S)) line += "   \xC2\xB7   cylinder " + std::to_string(sim::cylinderLive(S)) + "/" + std::to_string((int)S.cyl.size());
    else if (S.feedMode == "internal") line += "   \xC2\xB7   " + std::to_string(S.rounds) + " left";
    if (S.hasFace && !S.magTmpl && !sim::hasCylinder(S)) line += "   \xC2\xB7   " + std::to_string(sim::looseRounds(S)) + " on the bench";
    const auto& br = S.design.breech;
    if (!S.strikerIgnition && br.openBolt)    // an open bolt: held back on the sear, or running
        line += std::string("   \xC2\xB7   ") + (S.searHeld ? "bolt held open on the sear" : S.boltFree ? "bolt running" : "bolt closed (rack it to cock)");
    else if (!S.strikerIgnition && br.cockAt > 0)  // the built-in hammer or striker
        line += std::string("   \xC2\xB7   ") + (br.hammer == "hammer" ? "hammer " : "striker ") + (S.cocked ? "cocked" : "down");
    if (S.held) line += std::string("   \xC2\xB7   held open (") + keyName(keyOf(Act::SlideRelease)) + " releases)";
    ImGui::TextDisabled("%s", line.c_str());
    if (S.barrelC > 60 || S.barrelRuined) {   // heat (0.9.24): the barrel's temperature once it's warm
        ImVec4 hc = S.barrelRuined || S.barrelC > heat::FAILS ? colBad() : S.barrelC > heat::HOT ? colWarn() : ImGui::GetStyle().Colors[ImGuiCol_TextDisabled];
        ImGui::TextColored(hc, "Barrel %.0f\xC2\xB0" "C%s", S.barrelC, S.barrelRuined ? ": ruined (shots go wide and slow)" : S.barrelC > heat::FAILS ? ": too hot, rounds misfire"
                                                             : S.barrelC > heat::HOT ? ": hot, shots wander" : "");
        if (S.barrelC > 60 && ImGui::SmallButton("Cool the barrel")) S.barrelC = heat::AMBIENT;
    }
    if (muzzle::anyMuzzle(S)) {   // (0.10.2) a muzzle loader: what's down each bore, and loading it step by step
        ImGui::Spacing();
        ImGui::SeparatorText("Muzzle loading");
        int nch = sim::chamberCount(S);
        static int mlK = 0;
        mlK = std::clamp(mlK, 0, nch - 1);
        for (int k = 0; k < nch; k++) if (muzzle::isMuzzle(S, k)) {
            std::string st = muzzle::state(S, k);
            if (nch > 1) { if (ImGui::RadioButton(TextFormat("Barrel %d##mlk%d", k + 1, k), mlK == k)) mlK = k; ImGui::SameLine(); }
            ImGui::TextDisabled("%s", st.c_str());
        }
        if (S.handCocked) ImGui::TextDisabled("Hammer %s", S.cocked ? "cocked" : "down (B cocks it)");
        if (muzzle::busy(S)) {
            const auto& st = S.loading.front();
            ImGui::ProgressBar((float)std::clamp(S.loadT / std::max(0.01, st.dur), 0.0, 1.0), {-1, 0}, muzzle::doing(S).c_str());
            if (S.loading.size() > 1) ImGui::TextDisabled("Then %d more step%s.", (int)S.loading.size() - 1, S.loading.size() > 2 ? "s" : "");
            if (ImGui::SmallButton("Stop loading")) { S.loading.clear(); S.loadT = 0; }
        }
        if (!muzzle::isMuzzle(S, mlK)) for (int k = 0; k < nch; k++) if (muzzle::isMuzzle(S, k)) { mlK = k; break; }
        if (accentButton(TextFormat("Load it  (%s)", keyName(keyOf(Act::Reload))), false, {-1, 0})) { if (muzzle::reload(S) >= 0) A.running = true; else toast("It's loaded, capped and cocked."); }
        if (tipHover()) ImGui::SetTooltip("Every step in order: powder, ball, ram, cap%s.", S.handCocked ? ", cock" : "");
        ImGui::TextDisabled("Or one step at a time (mistakes included):");
        static double mlGr = 0;
        const BodyDef* bb = nullptr;
        {
            const std::string& id = mlK == 0 ? S.design.breech.chamber : S.design.breech.more[mlK - 1].chamber;
            for (auto& b : S.design.bodies) if (b.id == id) bb = &b;
        }
        if (bb && mlGr <= 0) mlGr = muzzle::grains(bb->barrel, muzzle::boreLength(*bb));
        auto step = [&](const char* label, int kind, const char* tip, double gr = 0) {
            if (ImGui::Button(label)) { muzzle::queue(S, kind, mlK, gr); A.running = true; }
            if (tipHover()) ImGui::SetTooltip("%s", tip);
        };
        ImGui::SetNextItemWidth(110 * CFG.uiScale);
        ImGui::DragScalar("##mlgr", ImGuiDataType_Double, &mlGr, 0.5f, nullptr, nullptr, "%.0f gr");
        ImGui::SameLine(); step("Pour powder", muzzle::Powder, "Down the bore. Poured on top of a ball it sits above it: the ball won't go anywhere.", mlGr);
        step("Ball", muzzle::Ball, "Start a ball down the bore (with its patch if it takes one). It has to be rammed home onto the powder.");
        ImGui::SameLine(); step("Paper cartridge", muzzle::Paper, "Bite it open, pour the powder, ball and paper in after it. Still to be rammed.");
        ImGui::SameLine(); step("Ram", muzzle::Ram, "The ramrod pushes the ball down onto the powder. Fired with a gap, the barrel can bulge.");
        step("Cap", muzzle::Cap, "A percussion cap on the nipple. Without one the hammer just clicks.");
        if (S.handCocked) { ImGui::SameLine(); step("Cock", muzzle::Cock, "Draw the hammer back (B)."); }
        ImGui::SameLine(); step("Pull the ball", muzzle::PullBall, "Screw a ball puller into a ball stuck down a dry bore and draw everything out (slow).");
        if (S.barrelRuined) ImGui::TextColored(colBad(), "The barrel is ruined. %s restarts the test with a new one.", keyName(keyOf(Act::Restart)));
    }

    // ---- more numbers for those who want them (Settings > Interface > Statistics)
    for (size_t gi = 0; gi < S.gas.size(); gi++)   // what the gas gave its piston on the last shot
        if (S.gas[gi].impulse > 0) {
            const sim::Body* P = S.gas[gi].P;
            double m = P ? (P->root ? P->root->m : P->m) : 0;
            ImGui::TextDisabled("%s: %.2f N s last shot%s", S.gas.size() > 1 ? ("Gas port " + std::to_string(gi + 1)).c_str() : "Gas",
                                S.gas[gi].impulse, m > 0 ? TextFormat(" (about %.1f m/s to the piston)", S.gas[gi].impulse / m) : "");
        }
    if (detail(StatsDetail::Standard)) {
        heading("Details");
        if (S.shots > 0) {
            ImGui::Text("Felt recoil  %s", fmtQ(Q::Impulse, S.recoilImpulse).c_str());
            if (tipHover()) ImGui::SetTooltip("What the frame (your hands) took from the last shot: the push from the moving parts, springs and stops.\nSofter springs, heavier slides and buffers spread it out.");
            if (detail(StatsDetail::Engineering)) { ImGui::SameLine(); ImGui::TextDisabled("peak %s", fmtQ(Q::Force, S.recoilPeak).c_str()); }
        }
        if (int jams = sim::jamCount(S)) {
            ImGui::Text("Jams so far  %d", jams);
            if (ImGui::IsItemHovered() && CFG.tooltips) {
                std::string tip;
                for (int m = 1; m < (int)sim::Malf::Count; m++)
                    if (S.malfCount[m]) tip += std::string(sim::malfName((sim::Malf)m)) + ": " + std::to_string(S.malfCount[m]) + "\n";
                ImGui::SetTooltip("%s", tip.c_str());
            }
        }
        for (auto& J : S.joints) {
            if (J.type == sim::JT::Lug || J.type == sim::JT::AutoLug) { ImGui::Text("Lugs (%s)", J.A->d->name.c_str()); ImGui::SameLine(); ImGui::TextColored(J.engaged ? colGood() : colBad(), J.engaged ? "locked" : "unlocked"); }
            if (J.type == sim::JT::Latch) ImGui::Text("Catch (%s)  %s", J.A->d->name.c_str(), J.state == sim::LatchState::Hold ? "holding" : J.state == sim::LatchState::Armed ? "armed" : "released");
        }
        for (auto& b : S.bodies) {
            if (!mainPart(b)) continue;
            ImGui::Text("%s", b.d->name.c_str());
            ImGui::SameLine(170 * CFG.uiScale);
            ImGui::TextDisabled("%s", fmtQ(Q::Length, (b.x - b.x0) * 1000).c_str());
            if (detail(StatsDetail::Engineering)) {
                ImGui::SameLine(250 * CFG.uiScale); ImGui::TextDisabled("%s", fmtQ(Q::Velocity, std::hypot(b.vx, b.vy), 1).c_str());
                if (b.invIr > 0) { ImGui::SameLine(); ImGui::TextDisabled("%.0f\xC2\xB0", b.roll / DEG2RAD); }
            }
        }
        if (detail(StatsDetail::Engineering)) ImGui::TextDisabled("Simulated time %.1f ms", S.t * 1000);
    }

    // ---- how fast it runs, and the slow motion after each shot (saved with the settings)
    if (section("Speed", true)) {
        bool ch = false, wasEdited = editedAny;
        static const float sp[] = {1, 0.5f, 0.25f, 0.1f};
        int bi = 0;
        for (int i = 0; i < 4; i++) if (std::fabs(CFG.benchSpeed - sp[i]) < 1e-4f) bi = i;
        prop("Speed", "How fast the bench runs between shots. The simulation is the same at any speed.");
        ImGui::SetNextItemWidth(-1);
        if (ImGui::Combo("##bs", &bi, "Real time\0Half speed\0Quarter speed\0One tenth\0")) { CFG.benchSpeed = sp[bi]; ch = true; }
        ch |= pCheck("Slow motion on shots", CFG.slowOnShot, "Slows right down for a moment after every shot, so you can watch the action cycle.");
        if (CFG.slowOnShot) {
            static const float ss[] = {0.25f, 0.1f, 0.05f, 0.02f, 0.01f};
            int si = 3;
            for (int i = 0; i < 5; i++) if (std::fabs(CFG.slowSpeed - ss[i]) < 1e-4f) si = i;
            prop("How slow");
            ImGui::SetNextItemWidth(-1);
            if (ImGui::Combo("##ss", &si, "1/4\0" "1/10\0" "1/20\0" "1/50\0" "1/100\0")) { CFG.slowSpeed = ss[si]; ch = true; }
            prop("For how long", "Of simulated time after the shot.");
            ImGui::SetNextItemWidth(-1);
            ch |= ImGui::SliderFloat("##sw", &CFG.slowWindowMs, 20, 400, "%.0f ms"); typeable();
        }
        if (ch) saveSettings();
        editedAny = wasEdited;  // bench settings never touch the design
    }

    reliabilitySection();

    // ---- bench conditions and the controls, folded away
    bool benchOpen = section("Bench", false);
    tutAnchor("bench:section");
    if (benchOpen) {
        {
            float hd = (float)toDisp(Q::Force, A.handN), lo = (float)toDisp(Q::Force, 20), hi = (float)toDisp(Q::Force, 600);
            char fmt[24]; std::snprintf(fmt, sizeof fmt, "%%.0f %s", unitOf(Q::Force));
            prop("Hand strength", "How hard your hand can push and pull when you work the action. A test condition, like a weak or strong shooter.");
            if (ImGui::SliderFloat("##hand", &hd, lo, hi, fmt)) A.handN = (float)fromDisp(Q::Force, hd); typeable();
        }
        if (!S.magTmpl && mag) { if (ImGui::Button("Top up the magazine")) topUpMagazines(); }
        if (S.magTmpl) {
            ImGui::Button("Hold to release magazine");
            A.releaseBtnHeld = A.releaseBtnHeld || ImGui::IsItemActive();
            ImGui::SameLine(); if (ImGui::Button("New magazine")) spawnSpareMag();
            tutAnchor("bench:newmag");
            if (ImGui::Button("Top up magazines")) topUpMagazines();
            if (tipHover()) ImGui::SetTooltip("Fills every magazine, in the gun and on the bench.\nTo load one round at a time, drag a loose round onto the top of a magazine that's out of the gun.");
        }
        if (S.hasFace) { if (ImGui::Button("Put a round on the bench")) spawnBenchRound(); }
    }
    if (section("Controls", false)) {
        auto k = [](Act a) { return keyName(keyOf(a)); };
        ImGui::TextDisabled("Left-drag any moving part to work it by hand: rack slides, work bolts, pull magazines, pick up rounds.");
        ImGui::TextDisabled("Drag a bolt handle to lift and pull it in one motion.");
        ImGui::Text("%s  fire", k(Act::Fire)); ImGui::SameLine(160 * CFG.uiScale); ImGui::Text("%s  magazine release", k(Act::MagRelease));
        ImGui::Text("%s  quick reload", k(Act::Reload)); ImGui::SameLine(160 * CFG.uiScale); ImGui::Text("%s  new magazine", k(Act::NewMag));
        ImGui::Text("%s  loose round", k(Act::LooseRound)); ImGui::SameLine(160 * CFG.uiScale); ImGui::Text("%s  pause", k(Act::Pause));
        ImGui::Text("%s  restart", k(Act::Restart)); ImGui::SameLine(160 * CFG.uiScale); ImGui::Text("1-4  your controls");
        ImGui::Text("%s  top up magazines", k(Act::FillMags));
        ImGui::TextDisabled("Drag a loose round onto the top of a magazine that's out of the gun to load it.\nSpent cases are cleared after 10 seconds, and empty magazines left alone after 30.");
        ImGui::TextDisabled("Rebind keys in Settings > Controls.");
    }
    ImGui::PopItemWidth();
    ImGui::End();
}

// ---------------------------------------------------------------- Pose and animations: switches over the view
// Rings and arrows on or off (they can crowd a hand), and Fingers mode: only the fingertips to grab (pressed and dragged
// at once, bigger), with each finger's curl and spread as sliders right here.
void poseStrip() {
    auto S = [] { return CFG.uiScale; };
    if (!A.posing || A.screen != Screen::Workshop || (A.S && sim::animPlaying(*A.S))) return;
    ImGui::SetNextWindowPos({12 * S(), TOOLBAR_H + 12 * S()}, ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.85f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 6 * S());
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {8 * S(), 6 * S()});
    ImGui::Begin("##posestrip", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_AlwaysAutoResize);
    bool save = false;
    if (accentButton(ICON_FA_ROTATE " Rings", CFG.poseRings)) { CFG.poseRings = !CFG.poseRings; save = true; }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("The rotation circles round a picked joint (on or off)");
    ImGui::SameLine(0, 4 * S());
    if (accentButton(ICON_FA_ARROWS_UP_DOWN_LEFT_RIGHT " Arrows", CFG.poseArrows)) { CFG.poseArrows = !CFG.poseArrows; save = true; }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("The move arrows on a picked point: drag one to slide it that way only (on or off)");
    ImGui::SameLine(0, 4 * S());
    if (accentButton(ICON_FA_HAND " Fingers", A.poseFingers)) { A.poseFingers = !A.poseFingers; if (A.poseFingers && A.poseHand < 0) A.poseHand = 0; A.posePicked = -1; }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Fingers mode: only the fingertips to grab (drag one straight away),\nand each finger's curl and spread as sliders");
    if (save) saveSettings();
    if (A.poseFingers) {
        const Pose P = viewPose();
        bool sup = P.support.on || P.support.free;
        if (accentButton("Firing hand", A.poseHand == 0)) { A.poseHand = 0; A.posePicked = -1; }
        if (sup) { ImGui::SameLine(0, 4 * S()); if (accentButton("Support hand", A.poseHand == 1)) { A.poseHand = 1; A.posePicked = -1; } }
        ImGui::SameLine(0, 8 * S());
        if (ImGui::SmallButton("Zoom in")) poseFocusHand(A.poseHand == 1 ? 1 : 0);
        int k = A.poseHand == 1 ? 1 : 0;
        const char* which = k == 0 ? "firing" : "support";
        const HandHold& view = k == 0 ? P.firing : P.support;
        DigitPose dv[DIGIT_COUNT];
        if (view.digitsSet) for (int d = 0; d < DIGIT_COUNT; d++) dv[d] = view.digits[d]; else digitsOf(view, which, dv);
        ImGui::SetNextItemWidth(150 * S());
        if (ImGui::BeginCombo("##fpreset", "Whole hand...")) {
            const char* n = handPresets();
            for (int i = 0; *n; i++, n += std::strlen(n) + 1) if (ImGui::Selectable(n)) { HandHold& h = *editHand(k); applyHandPreset(h, which, handPresetId(i)); commit(); }
            ImGui::EndCombo();
        }
        ImGui::SameLine(0, 6 * S());
        {   // the whole hand's grip: every finger (not the thumb) curled together
            double sum = 0; for (int d = 0; d < DIGIT_COUNT; d++) if (d != DIGIT_THUMB) sum += dv[d].bend[0] + dv[d].bend[1] + dv[d].bend[2];
            float grip = (float)(sum / (DIGIT_COUNT - 1));
            ImGui::SetNextItemWidth(140 * S());
            if (ImGui::SliderFloat("##gripall", &grip, 0, 240, "Grip %.0f")) {
                HandHold& h = *editHand(k);
                if (!h.digitsSet) { digitsOf(h, which, h.digits); h.digitsSet = true; }
                for (int d = 0; d < DIGIT_COUNT; d++) if (d != DIGIT_THUMB) {
                    DigitPose& p = h.digits[d];
                    double t = p.bend[0] + p.bend[1] + p.bend[2], add = grip - t;
                    const double share[3] = {0.35, 0.4, 0.25};
                    for (int s = 0; s < 3; s++) p.bend[s] += add * share[s];
                    clampDigit(d, p);
                }
            }
            if (ImGui::IsItemDeactivatedAfterEdit()) commit();
        }
        if (ImGui::BeginTable("##fingers", 3, ImGuiTableFlags_SizingFixedFit)) {
            for (int d = 0; d < DIGIT_COUNT; d++) {
                ImGui::PushID(d);
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                bool picked = A.posePicked == 20 + d;
                if (ImGui::Selectable(digitName(d), picked, 0, {60 * S(), 0})) { A.posePicked = 20 + d; A.poseDigit = d; }
                ImGui::TableNextColumn();
                float curl = (float)(dv[d].bend[0] + dv[d].bend[1] + dv[d].bend[2]);
                ImGui::SetNextItemWidth(150 * S());
                bool ch = ImGui::SliderFloat("##curl", &curl, d == DIGIT_THUMB ? -40.f : -30.f, 260, "Curl %.0f");
                bool done = ImGui::IsItemDeactivatedAfterEdit();
                ImGui::TableNextColumn();
                float spread = (float)dv[d].spread;
                ImGui::SetNextItemWidth(110 * S());
                bool ch2 = ImGui::SliderFloat("##spread", &spread, -30, 60, "Spread %.0f");
                done |= ImGui::IsItemDeactivatedAfterEdit();
                if (ch || ch2) {
                    HandHold& h = *editHand(k);
                    if (!h.digitsSet) { digitsOf(h, which, h.digits); h.digitsSet = true; }
                    DigitPose& p = h.digits[d];
                    if (ch) {
                        double t = p.bend[0] + p.bend[1] + p.bend[2], add = curl - t;
                        const double share[3] = {0.35, 0.4, 0.25};
                        for (int s = 0; s < 3; s++) p.bend[s] += add * share[s];
                    }
                    if (ch2) p.spread = spread;
                    clampDigit(d, p);
                }
                if (done) commit();
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        {   // the picked finger joint by joint: each bend on its own (and the thumb's swing across the palm)
            int d = std::clamp(A.poseDigit, 0, DIGIT_COUNT - 1);
            ImGui::TextDisabled("%s, joint by joint:", digitName(d));
            double lo[5], hi[5];
            digitLimits(d, lo, hi);
            const char* names[4] = {"Base %.0f", "Middle %.0f", "End %.0f", "Across the palm %.0f"};
            bool done = false;
            for (int j = 0; j < (d == DIGIT_THUMB ? 4 : 3); j++) {
                ImGui::PushID(100 + j);
                float v = (float)(j < 3 ? dv[d].bend[j] : dv[d].oppose);
                if (j) ImGui::SameLine();
                ImGui::SetNextItemWidth((d == DIGIT_THUMB ? 92 : 124) * S());
                bool ch = ImGui::SliderFloat("##j", &v, (float)lo[j < 3 ? j + 1 : 4], (float)hi[j < 3 ? j + 1 : 4], names[j]);
                done |= ImGui::IsItemDeactivatedAfterEdit();
                if (ch) {
                    HandHold& h = *editHand(k);
                    if (!h.digitsSet) { digitsOf(h, which, h.digits); h.digitsSet = true; }
                    DigitPose& p = h.digits[d];
                    if (j < 3) p.bend[j] = v; else p.oppose = v;
                    clampDigit(d, p);
                }
                ImGui::PopID();
            }
            if (done) commit();
        }
        ImGui::TextDisabled("In the view: drag a fingertip (orange) or a knuckle (blue), or roll the wheel over one to bend\nthat joint (Shift+wheel spreads it). Shift+drag just curls.");
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
}
