// Gunsmith3D - Camera controls, routing viewport input, keyboard shortcuts.
#include "autoanim.hpp"
#include "app/faces.hpp"
#include "app/pieces.hpp"
#include "app/pose.hpp"
#include "app/app.hpp"
#include "app/carvetool.hpp"
#include "muzzle.hpp"
#include "app/meshtool.hpp"
#include "app/fitbench.hpp"
#include "app/view.hpp"
#include "app/editor.hpp"
#include "app/paths.hpp"
#include "app/bench.hpp"
#include "app/input.hpp"
#include "app/energy.hpp"
#include "app/audio.hpp"
#include "app/keys.hpp"
#include "app/settings.hpp"
#include "imgui.h"

#include <algorithm>
#include <cmath>

static void cameraInput(bool overUI) {
    const int ORBIT = CFG.orbitMiddle ? MOUSE_BUTTON_MIDDLE : MOUSE_BUTTON_RIGHT;
    const int PAN = CFG.orbitMiddle ? MOUSE_BUTTON_RIGHT : MOUSE_BUTTON_MIDDLE;
    Vector2 m = GetMousePosition();
    if (!overUI) {
        float wheel = GetMouseWheelMove() * (CFG.invertZoom ? -1.f : 1.f);
        if (wheel != 0 && !(A.mode == Mode::Test && (poseWantsWheel() || (A.dragKind == 3 && A.S && A.S->hand.on)))) {   // (dragging on the bench: the wheel moves it across)
            float step = std::pow(1.12f, CFG.zoomSpeed), f = wheel > 0 ? 1 / step : step;
            if (A.ortho) A.orthoH = std::clamp(A.orthoH * f, 2.f, 400.f);
            else A.dist = std::clamp(A.dist * f, 3.f, 600.f);
        }
        if (IsMouseButtonPressed(ORBIT)) { A.dragKind = 4; A.pressPos = m; A.dragMoved = false; }
        if (IsMouseButtonPressed(PAN)) { A.dragKind = 5; A.pressPos = m; }
    }
    Vector2 md = GetMouseDelta();
    if (A.dragKind == 4 && IsMouseButtonDown(ORBIT)) {
        if (Vector2Distance(m, A.pressPos) > 3) A.dragMoved = true;
        if (A.dragMoved) {  // (orthographic stays orthographic: turn it to any angle)
            A.yaw -= md.x * 0.006f;
            A.pitch = std::clamp(A.pitch + md.y * 0.006f, -PI / 2, PI / 2);
        }
    }
    if (A.dragKind == 4 && IsMouseButtonReleased(ORBIT)) {
        if (!A.dragMoved && A.mode == Mode::Build && ORBIT == MOUSE_BUTTON_RIGHT) {  // right click: delete vertex or track point, split an edge
            if (auto* h = handleAt(m)) {
                if (h->kind == 0) { auto& d = A.design.bodies[h->i]; if (d.pts.size() > 3) { fixShape(d); d.pts.erase(d.pts.begin() + h->v); d.rad.erase(d.rad.begin() + h->v); d.bulge.erase(d.bulge.begin() + h->v); A.sel.v = -1; commit(); } }
                else if (h->kind == 7 && splitReady()) {  // edge diamond: split it in half
                    auto& d = A.design.bodies[h->i];
                    int nv = splitEdge(d, h->v);
                    if (nv < 0) cornerLimitToast();
                    else { A.sel.v = nv; A.selVs = {nv}; commit(); }
                }
                else if (h->kind == 8) { auto& d = A.design.bodies[h->i]; if (d.roundPath.size() > 2) { d.roundPath.erase(d.roundPath.begin() + h->v); commit(); } }
                else if (h->kind == 2) {
                    auto& j = A.design.joints[h->i];
                    if (j.type == "track" && j.path.size() > 2) { j.path.erase(j.path.begin() + h->v); commit(); }
                    else if (j.type == "magwell" && h->v > 0 && h->v + 1 < (int)j.path.size()) {   // a bend in a magazine's insertion path
                        j.path.erase(j.path.begin() + h->v);
                        if (h->v < (int)j.pathAng.size()) j.pathAng.erase(j.pathAng.begin() + h->v);
                        commit();
                    }
                }
            }
        }
        A.dragKind = 0;
    }
    if (A.dragKind == 5) {
        if (IsMouseButtonDown(PAN)) {
            float scale = A.ortho ? A.orthoH / A.vh : A.dist * 2 * std::tan(20 * DEG2RAD) / A.vh;
            Vector3 fwd = Vector3Normalize(Vector3Subtract(A.cam.target, A.cam.position));
            Vector3 right = Vector3Normalize(Vector3CrossProduct(fwd, {0, 1, 0}));
            Vector3 up = Vector3CrossProduct(right, fwd);
            A.target = Vector3Add(A.target, Vector3Add(Vector3Scale(right, -md.x * scale), Vector3Scale(up, md.y * scale)));
        } else A.dragKind = 0;
    }
}


// Loaded by hand (no magazine): R puts a round into every open, empty chamber; a shut gun with nothing in it is
// loaded straight away (0.8.56, the owner's: "always brute force hand loading"); one shut on a case is worked open
// first and loaded as soon as it's open. Called every frame with press = false to finish that.
static bool handLoadBench(bool press) {
    static bool waiting = false;
    if (!A.S) { waiting = false; return false; }
    auto& S = *A.S;
    if (!press && !waiting) return false;
    if (sim::magwell(S) || sim::seatedMag(S)) { waiting = false; return false; }
    for (auto& b : S.bodies) if (b.builtInMag && !b.gone) { waiting = false; return false; }
    int n = 0;
    for (int k = 0; k < sim::chamberCount(S); k++) { sim::useChamber(S, k); if (sim::handLoad(S)) n++; }
    sim::useChamber(S, 0);
    if (n > 0) { waiting = false; toast(n == 1 ? "One round in." : TextFormat("%d rounds in.", n)); return true; }
    if (!press) { if (!sim::animPlaying(S) && !S.hand.on) waiting = false; return false; }
    if (sim::chamberedCount(S) >= sim::chamberCount(S)) return false;
    if (!S.spent && !S.inTransit && sim::inBattery(S) && !sim::hasCylinder(S)) {   // shut and empty: pushed straight in
        S.chambered = true; S.gripped = false;
        toast("One round in (loaded by hand).");
        return true;
    }
    waiting = true;   // a case in it: work the action, the round goes in once it's open
    workAction();
    toast("Loading by hand: working the action.");
    return true;
}

// R on a gun loaded with stripper clips: a clip's worth pushed in through the open action (opened first if it's shut)
static bool clipLoadBench(bool press) {
    static bool waiting = false;
    if (!A.S) { waiting = false; return false; }
    auto& S = *A.S;
    if (!press && !waiting) return false;
    if (S.clipSeated) { waiting = false; return press; }   // (one going in now)
    if (!sim::clipMagazine(S)) { waiting = false; return false; }
    if (int n = sim::benchStrip(S)) { waiting = false; A.running = true; toast(n == 1 ? "A clip: one round in." : TextFormat("A clip in its guides: %d rounds pushed down into the magazine.", n)); return true; }
    if (!press) { if (!sim::animPlaying(S) && !S.hand.on) waiting = false; return false; }
    waiting = true;   // shut: worked open, the clip goes in while it's open, and it closes on the top round
    workAction();
    toast("Loading a clip: working the action.");
    return true;
}

bool benchClipLoad() { return clipLoadBench(true); }   // (screenshots) R on a clip-loaded gun

void handleViewportInput() {
    ImGuiIO& io = ImGui::GetIO();
    bool overUI = io.WantCaptureMouse || !mouseInViewport();
    cameraInput(overUI);
    if (A.dragKind == 4 || A.dragKind == 5) return;
    if (A.mode == Mode::Test && A.fitting) fitInput(overUI);
    else if (A.mode == Mode::Test && A.posing) poseInput(overUI);
    else if (A.mode == Mode::Test) testInput(overUI);
    else {
        buildInput(overUI);
        // a live mirror follows the selected part as it's edited, not only when you let go
        if (A.sel.kind == 1 && A.sel.idx < (int)A.design.bodies.size() && mirrorPartner(A.design, A.sel.idx) >= 0)
            syncMirrors(A.design, nullptr, A.sel.idx);
    }
}

void handleKeys() {
    ImGuiIO& io = ImGui::GetIO();
    bool kb = !io.WantCaptureKeyboard && !A.showPause && !A.showSettings && !A.modalAtFrameStart;
    if (kb && actPressed(Act::Fire)) fireDown();
    if (A.S) {
        bool fire = !A.wiggle && ((kb && actDown(Act::Fire)) || A.fireBtnHeld), mrel = (kb && actDown(Act::MagRelease)) || A.releaseBtnHeld;
        A.S->trigger = fire;
        sim::setKey(*A.S, "fire", fire);
        if (static bool once = false; !once) { once = true; if (const char* c = std::getenv("GUNSMITH_BARRELC")) A.S->barrelC = std::atof(c); }   // (screenshots) a hot barrel
        if (A.design.energy.on) {   // an energy weapon: no cartridge in the physics, the trigger fires its shots
            A.S->trigger = false; sim::setKey(*A.S, "fire", false);
            static std::string was; static bool held = false;
            std::string key = A.design.name + TextFormat("|%d|%s|%s", A.design.energy.shots, A.design.energy.power.c_str(), A.design.energy.kind.c_str());
            if (key != was) { energy::reset(A.design); energy::benchClear(); was = key; if (const char* h = std::getenv("GUNSMITH_HEAT")) energy::setHeat(std::atof(h)); }
            bool on = fire && A.mode == Mode::Test;
            bool pressed = on && !held;
            held = on;
            float dt = std::min(GetFrameTime(), 0.05f);
            int n = energy::tick(A.design, dt, on, pressed);
            for (int i = 0; i < n; i++) { energy::benchFire(A.design); energy::shotSound(A.design); }
            if (energy::beaming()) energy::beamSound(A.design, dt);
            energy::benchStep(A.design, dt);
        }
        // a control with a recorded animation: its key plays the animation (the hand works it) instead of pushing it
        bool held[5] = {mrel, kb && actDown(Act::Control1), kb && actDown(Act::Control2), kb && actDown(Act::Control3), kb && actDown(Act::Control4)};
        bool pressed[5] = {kb && actPressed(Act::MagRelease), kb && actPressed(Act::Control1), kb && actPressed(Act::Control2), kb && actPressed(Act::Control3), kb && actPressed(Act::Control4)};
        const char* keyName[5] = {"magrelease", "k1", "k2", "k3", "k4"};
        for (int k = 0; k < 5; k++)
            for (auto& b : A.design.bodies) {
                if (b.ctrl == "none" || b.key != keyName[k]) continue;
                auto it = A.design.anims.find("control:" + b.id);
                if (it == A.design.anims.end() || it->second.keys.empty()) continue;
                if (pressed[k] && !sim::animPlaying(*A.S)) { A.S->design.anims = A.design.anims; sim::playAnim(*A.S, "control:" + b.id); A.running = true; }
                held[k] = false;   // the hand does it
            }
        // with a real catch button in the design, the key presses the button rather than releasing by magic
        if (sim::hasControl(*A.S, "magrelease")) { sim::setKey(*A.S, "magrelease", held[0]); A.S->magRelease = false; }
        else A.S->magRelease = held[0];
        {   // the slide release: a drawn lever bound to it is pressed, else the built-in hold-open lets go
            bool sr = kb && actDown(Act::SlideRelease);
            if (sim::hasControl(*A.S, "sliderelease")) { sim::setKey(*A.S, "sliderelease", sr); A.S->slideRelease = false; }
            else A.S->slideRelease = slideCatchKey(*A.S, sr, kb && actPressed(Act::SlideRelease));
        }
        turnSelector(*A.S, kb && actDown(Act::Selector), kb && actPressed(Act::Selector));
        sim::setKey(*A.S, "k1", held[1]);
        sim::setKey(*A.S, "k2", held[2]);
        sim::setKey(*A.S, "k3", held[3]);
        sim::setKey(*A.S, "k4", held[4]);
        A.S->handStrength = A.handN;
    }
    if (!kb) return;
    if ((IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL)) && IsKeyPressed(KEY_S)) { saveBlueprint(); return; }  // in the designer or on the bench
    if (actPressed(Act::Screenshot)) {  // (raylib itself already saves one on F12)
        if (keyOf(Act::Screenshot) != KEY_F12) TakeScreenshot(TextFormat("gunsmith3d_%d.png", (int)GetTime()));
        toast("Screenshot saved.");
    }
    if (actPressed(Act::ToggleMode) && !A.benchOnly) setMode(A.mode == Mode::Build ? Mode::Test : Mode::Build);
    if (actPressed(Act::FitView)) fitView();
    if (actPressed(Act::SideView)) { if (A.ortho && std::fabs(A.yaw) < 1e-3f && std::fabs(A.pitch) < 1e-3f) setOrtho(false); else sideView(); }
    if (!(A.mode == Mode::Build && (pushTypingOpen() || moveTypingOpen()))) {   // number pad, as in most 3D programs: 5 orthographic on/off; 1 front, 3 side, 7 top (with Ctrl: the opposite side). Not while a number can be typed for a push or a move
        bool c = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
        if (IsKeyPressed(KEY_KP_5)) setOrtho(!A.ortho);
        if (IsKeyPressed(KEY_KP_1)) snapView(c ? View::Back : View::Front);
        if (IsKeyPressed(KEY_KP_3)) snapView(c ? View::Left : View::Right);
        if (IsKeyPressed(KEY_KP_7)) snapView(c ? View::Bottom : View::Top);
    }
    bool dragging = (A.dragKind == 1 || A.dragKind == 2) && IsMouseButtonDown(MOUSE_BUTTON_LEFT);  // (X, Y, Z lock the drag then)
    if (actPressed(Act::XRay) && !dragging) A.xray = !A.xray;
    if (actPressed(Act::Cutaway)) A.cutaway = !A.cutaway;
    if (A.mode == Mode::Test && A.wiggle) {   // wiggling: only start over or pause
        if (actPressed(Act::Restart)) restartTest();
        if (actPressed(Act::Pause)) A.running = !A.running;
        if (actPressed(Act::Reload) || actPressed(Act::WorkAction) || actPressed(Act::LooseRound) || actPressed(Act::NewMag))
            toast("Wiggle is only for moving parts: the Test bench loads and fires it.");
    } else if (A.mode == Mode::Test) {
        if (actPressed(Act::Reload) && A.design.energy.on) {   // an energy weapon: a fresh battery (or nothing to do)
            if (energy::swap(A.design)) toast("Changing the battery.");
            else toast("Its power is inside: it recharges itself when you stop firing.");
        } else if (actPressed(Act::Reload) && A.S && muzzle::anyMuzzle(*A.S)) {   // (0.10.2) loaded from the muzzle: step by step
            if (muzzle::busy(*A.S)) toast("Still loading: " + muzzle::doing(*A.S));
            else if (muzzle::reload(*A.S) >= 0) { A.running = true; toast("Loading: powder, ball, ram, cap. Watch the steps in the Muzzle loading card."); }
            else toast("It's loaded, capped and cocked.");
        } else
        if (actPressed(Act::Reload) && A.S && !sim::animPlaying(*A.S)) {   // your reload animation, or the plain swap
            sim::Body* m = sim::seatedMag(*A.S);
            bool empty = !A.S->chambered && (!m || m->rounds == 0);
            A.S->design.anims = A.design.anims;
            if ((empty && sim::playAnim(*A.S, "reload_empty")) || sim::playAnim(*A.S, "reload")) { A.running = true; toast("Reloading (your animation)."); }
            else if (A.S && sim::clipMagazine(*A.S) && [&] {   // (0.10.0) a stripper-clip reload made on the spot
                         Animation q = quickClipReload(A.design, *A.S);
                         if (q.keys.empty()) return false;
                         A.S->design.anims["auto:clip"] = q;
                         if (!sim::playAnim(*A.S, "auto:clip")) return false;
                         A.running = true; toast("Loading a stripper clip.");
                         return true;
                     }()) {}
            else if (clipLoadBench(true)) {}
            else if (sim::magwell(*A.S)) { sim::quickReload(*A.S); toast("Reloaded."); }
            else if (int n = sim::fillMagazines(*A.S)) toast(n == 1 ? "One round in." : TextFormat("%d rounds in.", n));
            else if (handLoadBench(true)) {}
            else toast("It's full.");
        }
        handLoadBench(false);
        clipLoadBench(false);
        if (actPressed(Act::NewMag)) spawnSpareMag();
        if (actPressed(Act::WorkAction)) workAction();
        if (actPressed(Act::Inspect) && A.S) {
            A.S->design.anims = A.design.anims;
            if (sim::playAnim(*A.S, "inspect")) { A.running = true; toast("Inspecting (your animation)."); }
            else toast("No inspect animation yet: make one in Pose > Animations. On the range, I looks the gun over anyway.");
        }
        if (actPressed(Act::LooseRound)) spawnBenchRound();
        if (actPressed(Act::FillMags)) topUpMagazines();
        if (actPressed(Act::Pause)) A.running = !A.running;
        if (actPressed(Act::Restart)) restartTest();
        if (IsKeyPressed(KEY_ESCAPE)) A.showPause = true;
        return;
    }
    bool ctrl = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
    bool shiftK = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
    if (actPressed(Act::Redo) || (actPressed(Act::Undo) && shiftK)) redo();
    else if (actPressed(Act::Undo)) undo();
    if (actPressed(Act::Delete) || (!ctrl && IsKeyPressed(KEY_BACKSPACE))) deleteSel();
    if (actPressed(Act::Duplicate) && A.sel.kind == 1) duplicateSel();
    if (ctrl && IsKeyPressed(KEY_C)) copySelection();
    if (ctrl && IsKeyPressed(KEY_V)) pasteClipboard();
    if (actPressed(Act::Knife)) setTool(Tool::Knife);
    if (actPressed(Act::Shape3D)) {   // straight into 3D shaping on the selected part (G again: back to Select)
        if (A.tool == Tool::Mesh) setTool(Tool::Select);
        else {
            setTool(Tool::Mesh);
            if (A.sel.kind == 1 && A.sel.idx >= 0 && A.sel.idx < (int)A.design.bodies.size() && !meshShaped(A.design.bodies[A.sel.idx])) meshMakeFromSelected();
        }
    }
    if (A.sel.kind == 1 && A.sel.idx < (int)A.design.bodies.size()) {  // arrow keys nudge vertices or the whole part
        double st = std::max(0.1, gSnap > 0 ? gSnap : 0.5) * ((IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT)) ? 10 : 1);
        double dx = 0, dy = 0;
        if (IsKeyPressed(KEY_LEFT) || IsKeyPressedRepeat(KEY_LEFT)) dx = -st;
        if (IsKeyPressed(KEY_RIGHT) || IsKeyPressedRepeat(KEY_RIGHT)) dx = st;
        if (IsKeyPressed(KEY_UP) || IsKeyPressedRepeat(KEY_UP)) dy = -st;
        if (IsKeyPressed(KEY_DOWN) || IsKeyPressedRepeat(KEY_DOWN)) dy = st;
        if (dx != 0 || dy != 0) {
            auto& d = A.design.bodies[A.sel.idx];
            if (!A.selVs.empty()) { for (int v : A.selVs) if (v < (int)d.pts.size()) { d.pts[v].x += dx; d.pts[v].y += dy; } }
            else for (int k : pickedPieces()) moveBody(k, dx, dy);  // a welded piece moves as one (and every part picked with it)
            commit();
        }
    }
    if (IsKeyPressed(KEY_ESCAPE)) {  // first cancel what you're doing, then the menu
        if (carveBusy()) carveCancel();   // (a hole being sized or turned)
        else if (A.tool != Tool::Select || A.drafting) { A.tool = Tool::Select; A.drafting = false; A.draft.clear(); A.draftHasF = false; }
        else A.showPause = true;
    }
    if (actPressed(Act::Finish)) {
        if (A.tool == Tool::Body) finishBody();
        else if (A.tool == Tool::Track) finishTrack();
        else if (A.tool == Tool::RoundPath) finishRoundPath();
    }
}

bool slideCatchKey(sim::Sim& S, bool down, bool pressed) {
    static bool releasing = false;   // (this press began with the slide held open: it lets it go)
    if (pressed) {
        releasing = S.held;
        if (!S.held) {
            if (!S.design.breech.holdOpen) toast("This gun has no bolt catch to lock it back (Operation tab > Bolt catch).");
            else { S.lockAsk = 4.0; S.releaseAsk = 0; if (sim::breechGap(S) < sim::holdPoint(S.design.breech)) toast("Catch up: pull the slide back and it stays there."); }
        }
    }
    if (!down) releasing = false;
    return down && releasing;
}

void turnSelector(sim::Sim& S, bool held, bool pressed) {
    if (sim::hasControl(S, "selector")) { sim::setKey(S, "selector", held); return; }   // (the masochist's drawn lever)
    if (!pressed) return;
    std::string m = nextSelector(S.design.breech);
    if (m.empty()) { toast(hasFireControl(S.design) ? "This gun has no selector (tick its positions on the fire control group part)." : "This gun has no fire control group."); return; }
    S.design.breech.fireMode = m; S.design.breech.autoFire = m == "auto";
    A.design.breech.fireMode = m; A.design.breech.autoFire = m == "auto";   // (it stays where you put it)
    uiTick();
    std::string name = m == "safe" ? "Safe" : m == "semi" ? "Semi" : m == "burst" ? "Burst" : "Auto";
    toast("Selector: " + name);
}
