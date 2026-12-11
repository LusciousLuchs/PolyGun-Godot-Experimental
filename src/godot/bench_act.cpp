// PolyGun on Godot: what the bench's keys and buttons do (app/input.cpp handleKeys and its helpers, app/app.cpp's
// spawning, app/energy.cpp's energy weapons, app/reltest.cpp's reliability test, ui/panel_test.cpp's panel state).
#include "bench.hpp"
#include "common.hpp"

#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include "autoanim.hpp"
#include "energysound.hpp"
#include "muzzle.hpp"
#include "shotsound.hpp"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <random>

#include "../app/builtin_sounds.inc"

using namespace godot;

namespace polygun {

namespace {
std::string fmt(const char* f, ...) {
    char b[512];
    va_list a;
    va_start(a, f);
    std::vsnprintf(b, sizeof b, f, a);
    va_end(a);
    return b;
}
}  // namespace

// ---------------------------------------------------------------- the trigger and the controls
void PolyGunBench::set_trigger(bool down) {
    if (!S) return;
    fireHeld = down;
    if (design.energy.on) { S->trigger = false; sim::setKey(*S, "fire", false); return; }   // (energy weapons: their own shots, energyTick)
    if (down && !S->trigger) { S->pressed = true; running = true; }   // a fresh pull (as the game's fireDown)
    S->trigger = down;
    sim::setKey(*S, "fire", down);
}
void PolyGunBench::set_mag_release(bool down) { set_control(0, down); }
// 0 the magazine release, 1..4 the player's own controls. A control with a recorded animation plays it (the hand works
// it) instead of pushing it; with a real catch button in the design, the magazine key presses the button.
void PolyGunBench::set_control(int k, bool down) {
    if (!S || k < 0 || k > 4) return;
    static const char* keyName[5] = {"magrelease", "k1", "k2", "k3", "k4"};
    static bool was[5] = {false, false, false, false, false};
    bool pressed = down && !was[k];
    was[k] = down;
    bool held = down;
    for (auto& b : design.bodies) {
        if (b.ctrl == "none" || b.key != keyName[k]) continue;
        auto it = design.anims.find("control:" + b.id);
        if (it == design.anims.end() || it->second.keys.empty()) continue;
        if (pressed && !sim::animPlaying(*S)) { S->design.anims = design.anims; sim::playAnim(*S, "control:" + b.id); running = true; }
        held = false;   // the hand does it
    }
    if (k == 0) {
        if (sim::hasControl(*S, "magrelease")) { sim::setKey(*S, "magrelease", held); S->magRelease = false; }
        else S->magRelease = held;
    } else sim::setKey(*S, keyName[k], held);
}
// K: a drawn lever bound to it is pressed, else the built-in hold-open: with the slide held it lets go; with the slide
// forward it pushes the catch up for 4 s (pull it back and it stays there) (input.cpp slideCatchKey)
void PolyGunBench::set_slide_release(bool down, bool pressed) {
    if (!S) return;
    if (sim::hasControl(*S, "sliderelease")) { sim::setKey(*S, "sliderelease", down); S->slideRelease = false; return; }
    if (pressed) {
        releasing = S->held;
        if (!S->held) {
            if (!S->design.breech.holdOpen) say("This gun has no bolt catch to lock it back (Operation tab > Bolt catch).");
            else { S->lockAsk = 4.0; S->releaseAsk = 0; if (sim::breechGap(*S) < sim::holdPoint(S->design.breech)) say("Catch up: pull the slide back and it stays there."); }
        }
    }
    if (!down) releasing = false;
    S->slideRelease = down && releasing;
}
void PolyGunBench::selector_key(bool down, bool pressed) {
    if (!S) return;
    if (sim::hasControl(*S, "selector")) { sim::setKey(*S, "selector", down); return; }   // (the masochist's drawn lever)
    if (!pressed) return;
    std::string m = nextSelector(S->design.breech);
    if (m.empty()) { say(hasFireControl(S->design) ? "This gun has no selector (tick its positions on the fire control group part)." : "This gun has no fire control group."); return; }
    S->design.breech.fireMode = m; S->design.breech.autoFire = m == "auto";
    design.breech.fireMode = m; design.breech.autoFire = m == "auto";   // (it stays where you put it)
    snd("tick", 1, 1, "ui");
    say("Selector: " + std::string(m == "safe" ? "Safe" : m == "semi" ? "Semi" : m == "burst" ? "Burst" : "Auto"));
}

// ---------------------------------------------------------------- loading and working it
void PolyGunBench::work_action() {
    if (!S || sim::animPlaying(*S)) return;
    if (S->handCocked) {   // a muzzle loader: the action is the thumb drawing the hammer back
        if (S->cocked) say("The hammer's already back.");
        else { muzzle::cock(*S); say("Hammer cocked."); snd("click", 1, 1); }
        return;
    }
    S->design.anims = design.anims;
    if (sim::playAnim(*S, "work_action")) { running = true; say("Working the action (your animation)."); return; }
    Animation a = sim::autoWorkAction(*S);
    if (a.keys.empty()) { say("Nothing to work: this gun has no moving breech."); return; }
    S->design.anims["auto:work_action"] = a;
    sim::playAnim(*S, "auto:work_action");
    running = true;
}
void PolyGunBench::inspect() {
    if (!S) return;
    S->design.anims = design.anims;
    if (sim::playAnim(*S, "inspect")) { running = true; say("Inspecting (your animation)."); }
    else say("No inspect animation yet: make one in Pose > Animations. On the range, I looks the gun over anyway.");
}
// Loaded by hand (no magazine): R puts a round into every open, empty chamber; a shut gun with nothing in it is loaded
// straight away; one shut on a case is worked open first and loaded as soon as it's open. Called every frame with
// press = false to finish that.
bool PolyGunBench::handLoadBench(bool press) {
    if (!S) { handWaiting = false; return false; }
    auto& s = *S;
    if (!press && !handWaiting) return false;
    if (sim::magwell(s) || sim::seatedMag(s)) { handWaiting = false; return false; }
    for (auto& b : s.bodies) if (b.builtInMag && !b.gone) { handWaiting = false; return false; }
    int n = 0;
    for (int k = 0; k < sim::chamberCount(s); k++) { sim::useChamber(s, k); if (sim::handLoad(s)) n++; }
    sim::useChamber(s, 0);
    if (n > 0) { handWaiting = false; say(n == 1 ? "One round in." : fmt("%d rounds in.", n)); return true; }
    if (!press) { if (!sim::animPlaying(s) && !s.hand.on) handWaiting = false; return false; }
    if (sim::chamberedCount(s) >= sim::chamberCount(s)) return false;
    if (!s.spent && !s.inTransit && sim::inBattery(s) && !sim::hasCylinder(s)) {   // shut and empty: pushed straight in
        s.chambered = true; s.gripped = false;
        say("One round in (loaded by hand).");
        return true;
    }
    handWaiting = true;   // a case in it: work the action, the round goes in once it's open
    work_action();
    say("Loading by hand: working the action.");
    return true;
}
void PolyGunBench::clip_demo() {
    if (!S) return;
    for (auto& b : design.bodies) if (b.magazine) b.clip = "stripper";
    for (auto& b : S->bodies) if (b.d && b.d->magazine) { const_cast<BodyDef*>(b.d)->clip = "stripper"; b.rounds = 0; }
    S->chambered = false; running = true;
    clipLoadBench(true);
}
// R on a gun loaded with stripper clips: a clip's worth pushed in through the open action (opened first if it's shut)
bool PolyGunBench::clipLoadBench(bool press) {
    if (!S) { clipWaiting = false; return false; }
    auto& s = *S;
    if (!press && !clipWaiting) return false;
    if (s.clipSeated) { clipWaiting = false; return press; }   // (one going in now)
    if (!sim::clipMagazine(s)) { clipWaiting = false; return false; }
    if (int n = sim::benchStrip(s)) {
        clipWaiting = false; running = true;
        say(n == 1 ? "A clip: one round in." : fmt("A clip in its guides: %d rounds pushed down into the magazine.", n));
        return true;
    }
    if (!press) { if (!sim::animPlaying(s) && !s.hand.on) clipWaiting = false; return false; }
    clipWaiting = true;   // shut: worked open, the clip goes in while it's open, and it closes on the top round
    work_action();
    say("Loading a clip: working the action.");
    return true;
}
void PolyGunBench::reload() {
    if (!S) return;
    if (design.energy.on) {   // an energy weapon: a fresh battery (or nothing to do)
        if (design.energy.power == "battery") {
            if (E.swapT < 0) { E.swapT = 0; E.beam = false; snd("e_swapout", 1, 1, "gunfire"); }
            say("Changing the battery.");
        } else say("Its power is inside: it recharges itself when you stop firing.");
        return;
    }
    if (muzzle::anyMuzzle(*S)) {   // loaded from the muzzle: step by step
        if (muzzle::busy(*S)) say("Still loading: " + muzzle::doing(*S));
        else if (muzzle::reload(*S) >= 0) { running = true; say("Loading: powder, ball, ram, cap. Watch the steps in the Muzzle loading card."); }
        else say("It's loaded, capped and cocked.");
        return;
    }
    if (sim::animPlaying(*S)) return;
    sim::Body* m = sim::seatedMag(*S);
    bool empty = !S->chambered && (!m || m->rounds == 0);
    S->design.anims = design.anims;
    if ((empty && sim::playAnim(*S, "reload_empty")) || sim::playAnim(*S, "reload")) { running = true; say("Reloading (your animation)."); return; }
    if (sim::clipMagazine(*S)) {   // a stripper-clip reload made on the spot
        Animation q = quickClipReload(design, *S);
        if (!q.keys.empty()) {
            S->design.anims["auto:clip"] = q;
            if (sim::playAnim(*S, "auto:clip")) { running = true; say("Loading a stripper clip."); return; }
        }
    }
    if (clipLoadBench(true)) return;
    if (sim::magwell(*S)) { sim::quickReload(*S); say("Reloaded."); return; }
    if (int n = sim::fillMagazines(*S)) { say(n == 1 ? "One round in." : fmt("%d rounds in.", n)); return; }
    if (handLoadBench(true)) return;
    say("It's full.");
}
void PolyGunBench::new_magazine() {
    if (!S || !S->magTmpl) { say("This design has no removable magazine to swap."); return; }
    auto* J = sim::magwell(*S);
    V2 ex = J ? V2{sim::wpt(*J->B, J->path.back()).x * 1000, sim::wpt(*J->B, J->path.back()).y * 1000} : V2{0, 0};
    V2 c = centroidOf(*S->magTmpl);
    double ymax = -1e9;
    for (auto& p : outlineOf(*S->magTmpl)) ymax = std::max(ymax, p.y);
    double drop = groundMM() - ymax - 1.5;
    int n = sim::looseMagazines(*S);
    if (!sim::spawnMagazine(*S, {ex.x + 70 + 45 * (n % 5), c.y + drop}, false)) { say("No room for another magazine on the bench."); return; }
    running = true;
    if (n >= maxLooseMags) {   // over the limit: the oldest one lying out goes now
        sim::tidy(*S, 0, 1e9, 1e9, maxLooseMags);
        say(fmt("At most %d magazines lie out at once: the oldest was cleared away (Settings > Test bench).", maxLooseMags));
    }
}
void PolyGunBench::loose_round() { spawnBenchRound(false); running = true; }
void PolyGunBench::top_up() {
    if (!S || !sim::seatedMag(*S)) { say("This design has no magazine."); return; }
    int n = sim::fillMagazines(*S);
    say(n ? fmt("Topped up the magazines (%d round%s).", n, n == 1 ? "" : "s") : "The magazines are already full.");
}
void PolyGunBench::cool_barrel() { if (S) S->barrelC = heat::AMBIENT; }
void PolyGunBench::cool_energy() {
    E = EState{}; E.charge = design.energy.kind == "rail" ? heat::rail(design).shots : design.energy.shots;
    eHeat = heat::State{}; eFizz = 0;
}
void PolyGunBench::muzzle_step(int kind, int chamber, double grains) { if (S) { muzzle::queue(*S, kind, chamber, grains); running = true; } }
void PolyGunBench::muzzle_stop() { if (S) { S->loading.clear(); S->loadT = 0; } }
void PolyGunBench::simple_feeding() {
    design.breech.physicalFeed = false;
    say("Simple feeding: rounds go straight in. (Operation tab > Feeding)");
    restart();
}

// ---------------------------------------------------------------- energy weapons (app/energy.cpp's tick and bench shots)
void PolyGunBench::energyTick(double dt) {
    const EnergyDef& en = design.energy;
    int cap = en.kind == "rail" ? heat::rail(design).shots : en.shots;
    std::string key = design.name + fmt("|%d|%s|%s", en.shots, en.power.c_str(), en.kind.c_str());
    if (key != energyKey) { energyKey = key; E = EState{}; E.charge = cap; eHeat = heat::State{}; eFizz = 0; eshots.clear(); }
    bool trigger = fireHeld, pressed = trigger && !energyHeld;
    energyHeld = trigger;
    E.beam = false;
    if (pressed) E.latched = true;
    E.cool -= dt;
    E.rest += dt;
    int n = 0;
    auto empty = [&](double pitch = 1) { snd("e_empty", 1, pitch, "gunfire"); };
    [&] {
        if (E.swapT >= 0) {
            E.swapT += dt;
            if (E.swapT >= en.swapTime) { E.swapT = -1; E.charge = cap; }
            else if (E.swapT >= en.swapTime * 0.6 && E.swapT - dt < en.swapTime * 0.6) snd("e_swapin", 1, 1, "gunfire");
            E.latched = false;
            return;
        }
        heat::Energy he = heat::energy(design);
        heat::cool(eHeat, he, dt);
        if (en.power == "internal" && E.rest > 0.6) E.charge = std::min<double>(cap, E.charge + en.recharge * dt);
        if (en.kind == "beam") {
            if (trigger && E.charge > 0) {
                heat::Shot r = heat::shoot(eHeat, he, en, dt);
                if (r == heat::Shot::Fires) { E.beam = true; E.charge = std::max(0.0, E.charge - en.rate * dt); E.rest = 0; }
                else if (r == heat::Shot::Fizzles) { E.charge = std::max(0.0, E.charge - en.rate * dt); E.rest = 0; }
                else if (pressed) empty();
            } else if (pressed && E.charge <= 0) empty();
            E.latched = false;
            return;
        }
        bool want = en.autoFire ? trigger || E.latched : E.latched;
        if (E.cool < -0.5) E.cool = 0;   // (not firing: no shots saved up)
        while (want && E.cool <= 0 && n < 8) {
            if (E.charge < 1) { if (E.latched) empty(); break; }
            heat::Shot r = heat::shoot(eHeat, he, en);
            if (r == heat::Shot::Blocked) { if (E.latched) empty(); E.latched = false; break; }   // (cut out, or melted)
            E.charge -= 1; E.rest = 0;
            E.cool += 1.0 / std::max(0.2, en.rate);
            if (r == heat::Shot::Fizzles) { eFizz++; empty(0.6); }   // too hot: the shot fizzles in the emitter
            else n++;
            E.latched = false;
            if (!en.autoFire) break;
            want = trigger;
        }
        if (!trigger) E.latched = E.latched && n == 0 && E.cool > 0;
    }();
    if (wasBeam != E.beam) { emit_signal("sound_loop", "e_beam", E.beam); if (!E.beam) snd("e_beamoff", 1, 1, "gunfire"); wasBeam = E.beam; }
    // the shots, slowed right down so you see them go
    V2 f = design.breech.face, m = design.breech.muzzle;
    double dx = m.x - f.x, dy = m.y - f.y, l = std::hypot(dx, dy);
    V2 dir = l < 1 ? V2{1, 0} : V2{dx / l, dy / l};
    for (int i = 0; i < n; i++) {
        const char* s = en.kind == "plasma" ? "e_plasma" : en.kind == "scatter" ? "e_scatter" : en.kind == "rail" ? "e_rail" : "e_bolt";
        snd(s, 1, 0.95 + 0.1 * UtilityFunctions::randf(), "gunfire");
        int k = en.kind == "scatter" ? en.pellets : 1;
        double v = std::min(en.speed, 4.0) * 1000;   // mm/s
        for (int j = 0; j < k; j++) {
            double a = en.spread * PI_ / 180 * (UtilityFunctions::randf() * 2 - 1) * (k > 1 ? 1 : 0.5);
            V2 dd{dir.x * std::cos(a) - dir.y * std::sin(a), dir.x * std::sin(a) + dir.y * std::cos(a)};
            eshots.push_back({m, {dd.x * v, dd.y * v}, 0});
        }
        flashT = 0.06;
    }
    for (auto& s : eshots) { s.p.x += s.v.x * dt; s.p.y += s.v.y * dt; s.life += dt; }
    eshots.erase(std::remove_if(eshots.begin(), eshots.end(), [](const EShot& s) { return s.life > 3000.0 / std::max(1.0, std::hypot(s.v.x, s.v.y)); }), eshots.end());
    beamT = E.beam ? 0.05 : std::max(0.0, beamT - dt);
}

// ---------------------------------------------------------------- the reliability test
void PolyGunBench::reliability_start(int rounds) {
    if (rel.running || !haveDesign) return;
    if (rel.worker.joinable()) rel.worker.join();
    rel.cancel = false; rel.finished = false; rel.done = 0;
    rel.target = rounds;
    rel.running = true;
    rel.designName = design.name;
    Design d = design;   // the worker gets its own copy
    sim::ReliabilityOptions o;
    o.rounds = rounds;
    o.seed = (unsigned)rel.seed++;
    o.stallSeconds = 10;   // (a gun that can't fire and reload in 10 s is given up on, not tested forever)
    rel.worker = std::thread([this, d, o]() {
        sim::ReliabilityReport r = sim::runReliability(d, o, &rel.done, &rel.cancel);
        std::lock_guard<std::mutex> lk(rel.m);
        rel.report = r;
        rel.finished = true;
    });
}
void PolyGunBench::reliability_stop() { rel.cancel = true; }
void PolyGunBench::hand_record_start(int rounds) {
    handRec = HandRec();
    handRec.on = true; handRec.target = std::max(5, std::min(rounds, 100));
    say("Recording: shoot, reload and clear jams yourself. Every shot and jam counts.");
}
void PolyGunBench::hand_record_stop(bool keep) {
    if (!handRec.on) return;
    handRec.on = false;
    if (!keep || handRec.fired == 0) return;
    std::lock_guard<std::mutex> lk(rel.m);
    sim::ReliabilityReport r;
    r.manual = true;
    r.fired = handRec.fired; r.jams = handRec.jams; r.attempts = handRec.fired + handRec.clicks;
    for (int i = 0; i < (int)sim::Malf::Count; i++) r.byType[i] = handRec.byType[i];
    r.events = handRec.events;
    r.note = handRec.fired < handRec.target ? "Recorded by hand: " + std::to_string(handRec.fired) + " of " + std::to_string(handRec.target) + " shots." : "Recorded by hand.";
    rel.report = r; rel.have = true; rel.designName = design.name;
    say("Your shots are the test's result now.");
}

// ---------------------------------------------------------------- what the panel shows (ui/panel_test.cpp testPanel)
int PolyGunBench::shots() const { return S ? S->shots : 0; }
int PolyGunBench::jams() const { return S ? sim::jamCount(*S) : 0; }
String PolyGunBench::status_text() const {
    if (!S) return "No gun loaded.";
    auto& s = const_cast<sim::Sim&>(*S);
    sim::Body* m = sim::seatedMag(s);
    std::string t = fmt("Shots %d   Jams %d   Chambered: %s", s.shots, sim::jamCount(s), sim::chamberedCount(s) > 0 ? "yes" : "no");
    if (m) t += fmt("   Magazine: %d", m->rounds);
    if (S->hasFace && !S->magTmpl && !sim::hasCylinder(s)) t += fmt("   Bench: %d", sim::looseRounds(s));
    return gstr(t);
}
// what the view writes over the gun (app/overlay.cpp's Test mode): each magazine's rounds under it, a tip by the mouse,
// the hint line
Dictionary PolyGunBench::overlay_state() const {
    Dictionary D;
    Array mags;
    D["hint"] = String(running ? "Drag any moving part, bolt handle or round to work it by hand." : "Paused.");
    if (!S || !root) { D["mags"] = mags; D["tip"] = String(); return D; }
    Transform3D G = root->get_global_transform();
    for (auto& b : S->bodies) {
        if (b.gone || !b.isMag) continue;
        int t = design.bodyIndex(b.tmpl.empty() ? b.id : b.tmpl);
        if (t < 0) continue;
        const BodyDef& d = design.bodies[t];
        V2 c = centroidOf(d);
        double y1 = -1e9;
        for (auto& p : outlineOf(d)) y1 = std::max(y1, p.y);
        Vector3 at = G.xform(partXform(b, d).xform(Vector3(0, (real_t)(-(y1 - c.y) - 6) * (real_t)MM, (real_t)(std::max(1.0, d.thick) / 2 * MM))));
        Dictionary m;
        m["at"] = at;
        m["text"] = gstr(fmt("%d/%d", b.rounds, d.magCap));
        m["empty"] = b.rounds <= 0;
        mags.push_back(m);
    }
    D["mags"] = mags;
    std::string tt;
    if (hoverB && !S->hand.on) {
        std::string nm = hoverB->d && !hoverB->isRound ? hoverB->d->name : "";
        tt = hoverHandle ? "Drag the handle: lift to unlock, pull back to open"
           : hoverB->isRound ? (hoverB->staged ? "Push it home, or close the action on it" : "Drag into the open action, in front of the breech face")
           : nm.empty() ? "Drag to move" : nm + ": drag to move";
    }
    D["tip"] = gstr(tt);
    return D;
}
Dictionary PolyGunBench::panel_state() const {
    Dictionary D;
    if (!S) { D["loaded"] = false; return D; }
    auto& s = const_cast<sim::Sim&>(*S);
    D["loaded"] = true;
    D["name"] = gstr(design.name);
    D["running"] = running;
    D["energy"] = design.energy.on;
    D["anim"] = sim::animPlaying(*S);
    if (design.energy.on) {
        const EnergyDef& e = design.energy;
        heat::Energy he = heat::energy(design);
        std::string head, col = "warn";
        if (eHeat.melted) { head = "Melted: it's broken"; col = "bad"; }
        else if (eHeat.venting) head = "Overheated: cooling down...";
        else if (E.swapT >= 0) head = "Changing the battery...";
        else if (E.charge < 1) head = e.power == "battery" ? "Battery flat: change it (R)" : "Recharging...";
        else { head = "Ready"; col = "good"; }
        D["head"] = gstr(head); D["head_col"] = gstr(col);
        int shown = (int)std::ceil(std::max(0.0, E.charge) - 1e-6);
        D["line"] = gstr(fmt("%s   \xC2\xB7   %d / %d %s   \xC2\xB7   %s", energyKindName(e.kind), shown, e.shots, e.kind == "beam" ? "charge" : "shots", e.power == "battery" ? "battery" : "its own power"));
        D["heat"] = eHeat.heat; D["melt_at"] = he.meltAt; D["fizzles"] = eFizz;
        D["melted"] = eHeat.melted;
        D["battery"] = e.power == "battery";
        return D;
    }
    bool batt = sim::inBattery(s);
    sim::Body* mag = sim::seatedMag(s);
    D["cheats"] = gstr(sim::cheatsOn(s));
    std::string head, col = "";
    if (s.malf != sim::Malf::None) { head = std::string("Jammed: ") + sim::malfName(s.malf); col = "bad"; }
    else if (!running) { head = "Paused"; col = "dim"; }
    else if (sim::hasCylinder(s)) { if (sim::cylinderLive(s) > 0) { head = "Ready"; col = "good"; } else { head = "Cylinder empty: reload (R)"; col = "warn"; } }
    else if (batt && s.chambered) { head = "Ready"; col = "good"; }
    else if (batt && s.spent) { head = "Empty case in the chamber"; col = "warn"; }
    else if (batt) { head = "Chamber empty"; col = "warn"; }
    else head = "Action open";
    D["head"] = gstr(head); D["head_col"] = gstr(col);
    D["advice"] = s.malf != sim::Malf::None ? gstr(sim::malfAdvice(s.malf)) : String();
    using M = sim::Malf;
    D["offer_simple"] = s.malf != M::None && design.breech.physicalFeed &&
                        (s.malf == M::FailureToFeed || s.malf == M::DoubleFeed || s.malf == M::FailureToEject || s.malf == M::Stovepipe);
    std::string line = std::to_string(s.shots) + (s.shots == 1 ? " shot" : " shots");
    const char* dot = "   \xC2\xB7   ";
    if (s.magTmpl) line += mag ? std::string(dot) + "magazine " + std::to_string(mag->rounds) + "/" + std::to_string(s.magTmpl->magCap) : std::string(dot) + "no magazine";
    else if (mag && mag->d) line += std::string(dot) + "magazine " + std::to_string(mag->rounds) + "/" + std::to_string(mag->d->magCap) + " (built in)";
    else if (sim::hasCylinder(s)) line += std::string(dot) + "cylinder " + std::to_string(sim::cylinderLive(s)) + "/" + std::to_string((int)s.cyl.size());
    else if (s.feedMode == "internal") line += std::string(dot) + std::to_string(s.rounds) + " left";
    if (s.hasFace && !s.magTmpl && !sim::hasCylinder(s)) line += std::string(dot) + std::to_string(sim::looseRounds(s)) + " on the bench";
    const auto& br = s.design.breech;
    if (!s.strikerIgnition && br.openBolt) line += std::string(dot) + (s.searHeld ? "bolt held open on the sear" : s.boltFree ? "bolt running" : "bolt closed (rack it to cock)");
    else if (!s.strikerIgnition && br.cockAt > 0) line += std::string(dot) + (br.hammer == "hammer" ? "hammer " : "striker ") + (s.cocked ? "cocked" : "down");
    if (s.held) line += std::string(dot) + "held open (K releases)";
    if (!s.fcgOk) line += std::string(dot) + "no fire control (or on safe)";
    D["line"] = gstr(line);
    D["selector"] = gstr(br.selector.empty() ? std::string() : br.fireMode);
    // the barrel's heat once it's warm
    D["barrel_c"] = s.barrelC; D["barrel_ruined"] = s.barrelRuined;
    D["barrel_fails"] = heat::FAILS; D["barrel_hot"] = heat::HOT;
    // a muzzle loader
    D["muzzle"] = muzzle::anyMuzzle(s);
    if (muzzle::anyMuzzle(s)) {
        Array bores;
        int nch = sim::chamberCount(s);
        for (int k = 0; k < nch; k++) {
            if (!muzzle::isMuzzle(s, k)) continue;
            Dictionary b;
            b["k"] = k; b["state"] = gstr(muzzle::state(s, k));
            const std::string& id = k == 0 ? s.design.breech.chamber : s.design.breech.more[k - 1].chamber;
            for (auto& bd : s.design.bodies) if (bd.id == id) b["grains"] = muzzle::grains(bd.barrel, muzzle::boreLength(bd));
            bores.push_back(b);
        }
        D["bores"] = bores;
        D["hand_cocked"] = s.handCocked; D["cocked"] = s.cocked;
        D["busy"] = muzzle::busy(s);
        if (muzzle::busy(s)) {
            const auto& st = s.loading.front();
            D["load_frac"] = std::clamp(s.loadT / std::max(0.01, st.dur), 0.0, 1.0);
            D["doing"] = gstr(muzzle::doing(s));
            D["more_steps"] = (int)s.loading.size() - 1;
        }
    }
    // the details
    Array gas;
    for (size_t gi = 0; gi < s.gas.size(); gi++)
        if (s.gas[gi].impulse > 0) {
            const sim::Body* P = s.gas[gi].P;
            double m = P ? (P->root ? P->root->m : P->m) : 0;
            gas.push_back(gstr(fmt("%s: %.2f N s last shot%s", s.gas.size() > 1 ? ("Gas port " + std::to_string(gi + 1)).c_str() : "Gas", s.gas[gi].impulse,
                                    m > 0 ? fmt(" (about %.1f m/s to the piston)", s.gas[gi].impulse / m).c_str() : "")));
        }
    D["gas"] = gas;
    D["shots"] = s.shots;
    D["recoil"] = s.recoilImpulse; D["recoil_peak"] = s.recoilPeak;
    D["jams"] = sim::jamCount(s);
    std::string jt;
    for (int m = 1; m < (int)M::Count; m++) if (s.malfCount[m]) jt += std::string(sim::malfName((M)m)) + ": " + std::to_string(s.malfCount[m]) + "\n";
    D["jam_kinds"] = gstr(jt);
    Array locks;
    for (auto& J : s.joints) {
        if (J.type == sim::JT::Lug || J.type == sim::JT::AutoLug) locks.push_back(gstr(fmt("Lugs (%s): %s", J.A->d->name.c_str(), J.engaged ? "locked" : "unlocked")));
        if (J.type == sim::JT::Latch) locks.push_back(gstr(fmt("Catch (%s): %s", J.A->d->name.c_str(), J.state == sim::LatchState::Hold ? "holding" : J.state == sim::LatchState::Armed ? "armed" : "released")));
    }
    D["locks"] = locks;
    Array parts;
    for (auto& b : s.bodies) {
        if (b.gone || b.isRound || !b.d || b.fixed || b.isMag || b.slice || !b.tmpl.empty() || b.d->ctrl != "none" || b.m < 0.05 || b.root) continue;   // (render.cpp mainPart)
        Dictionary p;
        p["name"] = gstr(b.d->name.empty() ? b.d->id : b.d->name);
        p["moved_mm"] = (b.x - b.x0) * 1000;
        p["speed"] = std::hypot(b.vx, b.vy);
        p["roll_deg"] = b.invIr > 0 ? b.roll * 180 / PI_ : 0.0;
        parts.push_back(p);
    }
    D["parts"] = parts;
    D["sim_ms"] = s.t * 1000;
    D["mag_removable"] = s.magTmpl != nullptr;
    D["mag_any"] = mag != nullptr;
    D["has_face"] = s.hasFace;
    // the reliability test
    Dictionary R;
    R["running"] = rel.running;
    R["done"] = rel.done.load(); R["target"] = rel.target;
    R["hand_on"] = handRec.on; R["hand_fired"] = handRec.fired; R["hand_target"] = handRec.target; R["hand_jams"] = handRec.jams;
    R["have"] = rel.have;
    if (rel.have) {
        std::lock_guard<std::mutex> lk(const_cast<std::mutex&>(rel.m));
        const auto& r = rel.report;
        R["design"] = gstr(rel.designName);
        R["fired"] = r.fired; R["manual"] = r.manual; R["jams"] = r.jams; R["rate"] = r.jamRate(); R["mrbf"] = r.mrbf();
        R["cheats"] = gstr(r.cheats); R["note"] = gstr(r.note);
        Array kinds;
        for (int m = 1; m < (int)M::Count; m++) if (r.byType[m]) {
            Dictionary k; k["name"] = gstr(sim::malfName((M)m)); k["n"] = r.byType[m]; k["advice"] = gstr(sim::malfAdvice((M)m)); kinds.push_back(k);
        }
        R["kinds"] = kinds;
        Array ev;
        for (size_t i = 0; i < r.events.size() && i < 40; i++) {
            const auto& e = r.events[i];
            int pc = (int)std::lround((e.power - 1) * 100);
            ev.push_back(gstr(fmt("after %3d: %s  (round %+d%%, %s grip)", e.shot, sim::malfName(e.malf), pc, e.limp < 0.08 ? "firm" : e.limp < 0.17 ? "average" : "loose")));
        }
        R["events"] = ev;
        bool feedJam = false;
        for (int m : {(int)M::FailureToFeed, (int)M::DoubleFeed, (int)M::FailureToEject, (int)M::Stovepipe}) if (r.byType[m]) feedJam = true;
        R["offer_simple"] = feedJam && r.cheats.empty() && design.breech.physicalFeed;
    }
    D["rel"] = R;
    return D;
}

// ---------------------------------------------------------------- sounds: the recordings and the synthesised ones
namespace {
PackedByteArray pcm(const std::vector<float>& y) {
    PackedByteArray b;
    b.resize((int64_t)y.size() * 2);
    uint8_t* w = b.ptrw();
    for (size_t i = 0; i < y.size(); i++) {
        int16_t s = (int16_t)(std::clamp(y[i], -1.f, 1.f) * 32000);
        w[i * 2] = (uint8_t)(s & 255); w[i * 2 + 1] = (uint8_t)((s >> 8) & 255);
    }
    return b;
}
// a burst of filtered noise with a tone (app/audio.cpp synth)
std::vector<float> synth(float seconds, float decay, float lowpass, float gain, float tone, unsigned seed) {
    int sr = 22050, n = (int)(seconds * sr);
    std::vector<float> y(n);
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> U(-1, 1);
    float lp = 0;
    for (int i = 0; i < n; i++) {
        float t = (float)i / sr, env = std::exp(-t * decay);
        lp += (U(rng) - lp) * lowpass;
        y[i] = (lp + (tone > 0 ? 0.6f * std::sin(t * tone * 2 * (float)PI_) : 0)) * env * gain;
    }
    return y;
}
}  // namespace
Dictionary PolyGunBench::sound_bank() const {
    Dictionary bank;
    auto add = [&](const std::string& set, const Dictionary& v) {
        String k = gstr(set);
        Array a = bank.has(k) ? Array(bank[k]) : Array();
        a.push_back(v);
        bank[k] = a;
    };
    for (auto& s : BUILTIN_SND) {
        std::string n = s.name;
        size_t u = n.rfind('_');
        if (u == std::string::npos) continue;
        PackedByteArray b;
        b.resize(s.size);
        std::copy(s.data, s.data + s.size, b.ptrw());
        Dictionary v; v["ogg"] = b;
        add(n.substr(0, u), v);
    }
    auto addPcm = [&](const std::string& set, const std::vector<float>& y, int rate) { Dictionary v; v["pcm"] = pcm(y); v["rate"] = rate; add(set, v); };
    addPcm("bang", synth(0.45f, 9.f, 0.35f, 1.6f, 0, 1), 22050);
    addPcm("clack", synth(0.09f, 55.f, 0.8f, 0.7f, 1800, 2), 22050);
    addPcm("click", synth(0.05f, 90.f, 0.9f, 0.5f, 2600, 3), 22050);
    addPcm("tick", synth(0.03f, 160.f, 0.5f, 0.25f, 1200, 4), 22050);
    addPcm("cap", synth(0.12f, 45.f, 0.75f, 1.1f, 0, 5), 22050);
    for (int k = 0; k < 3; k++) { addPcm("boom", synthBoom(k, 48000), 48000); addPcm("tail", synthTail(k, 48000), 48000); }
    for (const char* e : {"bolt", "scatter", "plasma", "rail", "beam", "beamoff", "empty", "swapout", "swapin"})
        addPcm(std::string("e_") + e, esound::make(e), esound::RATE);
    return bank;
}

}  // namespace polygun
