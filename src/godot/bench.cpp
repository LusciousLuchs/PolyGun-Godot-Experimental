// PolyGun on Godot: the test bench node (see bench.hpp). Loading, the frame (the physics, what happened, the sounds),
// as app/bench.cpp stepSim and app/app.cpp buildSim.
#include "bench.hpp"
#include "common.hpp"
#include "version.hpp"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include "muzzle.hpp"
#include "shotsound.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace godot;

namespace polygun {

PolyGunBench::PolyGunBench() {
    brass = flatMaterial(Color(214 / 255.f, 168 / 255.f, 78 / 255.f), 1, 0.3f);
    copper = flatMaterial(Color(184 / 255.f, 102 / 255.f, 62 / 255.f), 1, 0.3f);
    lead = flatMaterial(Color(128 / 255.f, 130 / 255.f, 136 / 255.f), 0.6f, 0.55f);
    hull = flatMaterial(Color(0.7f, 0.12f, 0.1f), 0, 0.5f);
    springMat = flatMaterial(Color(176 / 255.f, 190 / 255.f, 208 / 255.f), 0.8f, 0.35f);
    springMat->set_cull_mode(BaseMaterial3D::CULL_DISABLED);
    pinMat = flatMaterial(Color(0.62f, 0.64f, 0.68f), 0.85f, 0.35f);
    smokeMat = flatMaterial(Color(0.82f, 0.82f, 0.8f, 0.3f), 0, 1, false);
    smokeMat->set_transparency(BaseMaterial3D::TRANSPARENCY_ALPHA);
    smokeMat->set_depth_draw_mode(BaseMaterial3D::DEPTH_DRAW_DISABLED);
    smokeMat->set_shading_mode(BaseMaterial3D::SHADING_MODE_UNSHADED);
    flameMat = flatMaterial(Color(1, 0.75f, 0.35f, 0.9f), 0, 1, true, true);
}
PolyGunBench::~PolyGunBench() {
    rel.cancel = true;
    if (rel.worker.joinable()) rel.worker.join();
}

// the Godot build's version: the game's own with "GDT" (Godot testing), so a report says which build it came from
String PolyGunBench::version_text() { return String(GUNSMITH_VERSION "GDT"); }

void PolyGunBench::_bind_methods() {
    ClassDB::bind_static_method("PolyGunBench", D_METHOD("version_text"), &PolyGunBench::version_text);
    ClassDB::bind_method(D_METHOD("load_blueprint", "path"), &PolyGunBench::load_blueprint);
    ClassDB::bind_method(D_METHOD("load_blueprint_text", "text"), &PolyGunBench::load_blueprint_text);
    ClassDB::bind_method(D_METHOD("load_example", "key"), &PolyGunBench::load_example);
    ClassDB::bind_method(D_METHOD("example_keys"), &PolyGunBench::example_keys);
    ClassDB::bind_method(D_METHOD("design_name"), &PolyGunBench::design_name);
    ClassDB::bind_method(D_METHOD("gun_bounds"), &PolyGunBench::gun_bounds);
    ClassDB::bind_method(D_METHOD("ground_y"), &PolyGunBench::ground_y);
    ClassDB::bind_method(D_METHOD("restart"), &PolyGunBench::restart);
    ClassDB::bind_method(D_METHOD("set_running", "on"), &PolyGunBench::set_running);
    ClassDB::bind_method(D_METHOD("is_running"), &PolyGunBench::is_running);
    ClassDB::bind_method(D_METHOD("set_speed", "speed"), &PolyGunBench::set_speed);
    ClassDB::bind_method(D_METHOD("get_speed"), &PolyGunBench::get_speed);
    ClassDB::bind_method(D_METHOD("set_slow_motion", "on", "speed", "window_ms"), &PolyGunBench::set_slow_motion);
    ClassDB::bind_method(D_METHOD("set_tidy", "mag_life", "max_loose_mags"), &PolyGunBench::set_tidy);
    ClassDB::bind_method(D_METHOD("set_hand_strength", "newtons"), &PolyGunBench::set_hand_strength);
    ClassDB::bind_method(D_METHOD("get_hand_strength"), &PolyGunBench::get_hand_strength);
    ClassDB::bind_method(D_METHOD("set_bunker", "on"), &PolyGunBench::set_bunker);
    ClassDB::bind_method(D_METHOD("get_bunker"), &PolyGunBench::get_bunker);
    ClassDB::bind_method(D_METHOD("bunker_bounds"), &PolyGunBench::bunker_bounds);
    ClassDB::bind_method(D_METHOD("set_xray", "on"), &PolyGunBench::set_xray);
    ClassDB::bind_method(D_METHOD("get_xray"), &PolyGunBench::get_xray);
    ClassDB::bind_method(D_METHOD("set_cutaway", "on"), &PolyGunBench::set_cutaway);
    ClassDB::bind_method(D_METHOD("clip_demo"), &PolyGunBench::clip_demo);
    ClassDB::bind_method(D_METHOD("get_cutaway"), &PolyGunBench::get_cutaway);
    ClassDB::bind_method(D_METHOD("set_trigger", "down"), &PolyGunBench::set_trigger);
    ClassDB::bind_method(D_METHOD("set_mag_release", "down"), &PolyGunBench::set_mag_release);
    ClassDB::bind_method(D_METHOD("set_control", "k", "down"), &PolyGunBench::set_control);
    ClassDB::bind_method(D_METHOD("set_slide_release", "down", "pressed"), &PolyGunBench::set_slide_release);
    ClassDB::bind_method(D_METHOD("selector_key", "down", "pressed"), &PolyGunBench::selector_key);
    ClassDB::bind_method(D_METHOD("reload"), &PolyGunBench::reload);
    ClassDB::bind_method(D_METHOD("work_action"), &PolyGunBench::work_action);
    ClassDB::bind_method(D_METHOD("inspect"), &PolyGunBench::inspect);
    ClassDB::bind_method(D_METHOD("new_magazine"), &PolyGunBench::new_magazine);
    ClassDB::bind_method(D_METHOD("loose_round"), &PolyGunBench::loose_round);
    ClassDB::bind_method(D_METHOD("top_up"), &PolyGunBench::top_up);
    ClassDB::bind_method(D_METHOD("cool_barrel"), &PolyGunBench::cool_barrel);
    ClassDB::bind_method(D_METHOD("cool_energy"), &PolyGunBench::cool_energy);
    ClassDB::bind_method(D_METHOD("muzzle_step", "kind", "chamber", "grains"), &PolyGunBench::muzzle_step);
    ClassDB::bind_method(D_METHOD("muzzle_stop"), &PolyGunBench::muzzle_stop);
    ClassDB::bind_method(D_METHOD("simple_feeding"), &PolyGunBench::simple_feeding);
    ClassDB::bind_method(D_METHOD("status_text"), &PolyGunBench::status_text);
    ClassDB::bind_method(D_METHOD("panel_state"), &PolyGunBench::panel_state);
    ClassDB::bind_method(D_METHOD("overlay_state"), &PolyGunBench::overlay_state);
    ClassDB::bind_method(D_METHOD("shots"), &PolyGunBench::shots);
    ClassDB::bind_method(D_METHOD("jams"), &PolyGunBench::jams);
    ClassDB::bind_method(D_METHOD("reliability_start", "rounds"), &PolyGunBench::reliability_start);
    ClassDB::bind_method(D_METHOD("reliability_stop"), &PolyGunBench::reliability_stop);
    ClassDB::bind_method(D_METHOD("hand_record_start", "rounds"), &PolyGunBench::hand_record_start);
    ClassDB::bind_method(D_METHOD("hand_record_stop", "keep"), &PolyGunBench::hand_record_stop);
    ClassDB::bind_method(D_METHOD("hover", "from", "dir"), &PolyGunBench::hover);
    ClassDB::bind_method(D_METHOD("grab", "from", "dir"), &PolyGunBench::grab);
    ClassDB::bind_method(D_METHOD("drag", "from", "dir", "across", "across_m", "wheel_m"), &PolyGunBench::drag);
    ClassDB::bind_method(D_METHOD("release"), &PolyGunBench::release);
    ClassDB::bind_method(D_METHOD("grabbing"), &PolyGunBench::grabbing);
    ClassDB::bind_method(D_METHOD("grab_point"), &PolyGunBench::grab_point);
    ClassDB::bind_method(D_METHOD("sound_bank"), &PolyGunBench::sound_bank);
    ADD_SIGNAL(MethodInfo("fired"));
    ADD_SIGNAL(MethodInfo("sound", PropertyInfo(Variant::STRING, "set"), PropertyInfo(Variant::FLOAT, "gain"), PropertyInfo(Variant::FLOAT, "pitch"),
                          PropertyInfo(Variant::STRING, "category")));
    ADD_SIGNAL(MethodInfo("sound_loop", PropertyInfo(Variant::STRING, "set"), PropertyInfo(Variant::BOOL, "on")));
    ADD_SIGNAL(MethodInfo("message", PropertyInfo(Variant::STRING, "text")));
}

void PolyGunBench::say(const std::string& s) {
    if (s.empty()) return;
    if (!is_inside_tree()) { pending.push_back(s); return; }
    emit_signal("message", gstr(s));
}
void PolyGunBench::snd(const char* set, double gain, double pitch, const char* cat) {
    if (gain <= 0 || !is_inside_tree()) return;
    emit_signal("sound", String(set), gain, pitch, String(cat));
}

// ---------------------------------------------------------------- loading
String PolyGunBench::take(Design d) {
    syncBarrels(d);
    screenshotTweaks(d);
    if (d.bodies.empty()) return "That blueprint has no parts.";
    if (d.attach.on) return "That's an attachment: it's fitted on a gun's rails and mounts, not tried on the test bench.";
    design = std::move(d);
    haveDesign = true;
    energyKey.clear();
    buildVisuals();
    bunkerKey = -1;
    buildBunker();
    restart();
    return "";
}
String PolyGunBench::load_blueprint_text(const String& text) {
    Design d;
    std::string err;
    if (!designFromJson(str(text), d, &err)) return gstr("Couldn't read that blueprint: " + err);
    return take(std::move(d));
}
String PolyGunBench::load_blueprint(const String& path) {
    Ref<FileAccess> f = FileAccess::open(path, FileAccess::READ);
    if (f.is_null()) return "Couldn't open " + path;
    return load_blueprint_text(f->get_as_text());
}
String PolyGunBench::load_example(const String& key) { return take(loadPreset(str(key))); }
PackedStringArray PolyGunBench::example_keys() const {
    PackedStringArray a;
    for (const char* k : {"blowback", "tilting", "boltaction", "straightpull", "tiltpull", "single", "pump", "pumpshotgun", "derringer", "belted", "revolver",
                          "gaspistol", "longrecoil", "rotbarrel", "energy", "energy:plasma", "energy:beam", "energy:scatter", "energy:rail", "launcher:66mm rocket HEAT"})
        a.push_back(k);
    return a;
}
String PolyGunBench::design_name() const { return gstr(design.name); }
AABB PolyGunBench::gun_bounds() const {
    double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9, z0 = 1e9, z1 = -1e9;
    for (auto& b : design.bodies) {
        for (auto& p : outlineOf(b)) { x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); y0 = std::min(y0, p.y); y1 = std::max(y1, p.y); }
        z0 = std::min(z0, b.z - b.thick / 2); z1 = std::max(z1, b.z + b.thick / 2);
    }
    if (x0 > x1) return AABB(Vector3(-0.1, -0.05, -0.02), Vector3(0.2, 0.1, 0.04));
    return AABB(Vector3(x0 * MM, -y1 * MM, z0 * MM), Vector3((x1 - x0) * MM, (y1 - y0) * MM, (z1 - z0) * MM));
}
double PolyGunBench::groundMM() const { return groundLevelMM(design); }
double PolyGunBench::ground_y() const { return -groundMM() * MM; }

// ---------------------------------------------------------------- the bench (app/app.cpp buildSim)
void PolyGunBench::restart() {
    if (!haveDesign) return;
    S = sim::build(design);
    S->handStrength = handN;
    dragKind = 0; grabB = nullptr; hoverB = nullptr; hoverHandle = false;
    shells.clear(); flungClips.clear(); puffs.clear(); eshots.clear(); flashT = 0; clickT = 0; beamT = 0;
    handWaiting = clipWaiting = false;
    W = ActionWatch();
    if (S->hasFace && !S->magTmpl && S->feedMode != "internal")   // hand-loaded designs start with ammunition on the bench
        for (int k = 0; k < 5; k++) spawnBenchRound(true);
    if (design.energy.on) { E = EState{}; E.charge = design.energy.kind == "rail" ? heat::rail(design).shots : design.energy.shots; eHeat = heat::State{}; eFizz = 0; }
    running = true;
    syncVisuals();
}

void PolyGunBench::spawnBenchRound(bool quiet) {
    if (!S || !S->hasFace) { say("Set a breech face first: rounds load in front of it."); return; }
    const Cartridge& c = design.breech.cart;
    V2 f = sim::designToWorld(*S, design.breech.breech, design.breech.face);
    double y = groundMM() - c.headDia() / 2 - 0.5;
    // the first empty spot in a row on the bench, starting under the breech face and working outwards
    for (int k = 0; k < 40; k++) {
        int slot = (k % 2 ? -1 : 1) * ((k + 1) / 2);
        V2 head{f.x - c.oal * 0.3 + slot * (c.oal + 6), y};
        bool taken = false;
        for (auto& b : S->bodies) {
            if (!b.isRound || b.gone) continue;
            V2 h = sim::wpt(b, {b.headLx, 0});
            if (std::fabs(h.x * 1000 - head.x) < c.oal * 0.8 && std::fabs(h.y * 1000 - head.y) < c.headDia() * 2) { taken = true; break; }
        }
        if (taken) continue;
        char b[80];
        if (sim::spawnRound(*S, head)) { if (!quiet) { std::snprintf(b, sizeof b, "Round on the bench (%d there now).", sim::looseRounds(*S)); say(b); } }
        else say("The bench is full. Restart to clear it.");
        return;
    }
    say("No room left on the bench. Pick some rounds up or restart.");
}

// ---------------------------------------------------------------- each frame
void PolyGunBench::_process(double delta) {
    if (Engine::get_singleton()->is_editor_hint()) return;
    for (auto& p : pending) emit_signal("message", gstr(p));
    clock += delta;
    pending.clear();
    // the reliability test on its thread
    if (rel.running && rel.finished) {
        if (rel.worker.joinable()) rel.worker.join();
        rel.running = false; rel.have = true;
        say(rel.report.jams ? "Reliability test done: " + std::to_string(rel.report.jams) + " jam(s)." : "Reliability test done: no jams.");
    }
    if (!S) return;
    double dt = std::min(delta, 0.05);
    if (design.energy.on) energyTick(dt);
    stepSim(dt);
    handLoadBench(false);
    clipLoadBench(false);
    // effects: the flash, thrown cases and smoke
    flashT = std::max(0.0, flashT - dt);
    clickT = std::max(0.0, clickT - dt);
    double py = ground_y();
    for (auto& s : shells) {
        s.v.y -= 9.8f * (float)dt * 0.6f;
        s.p += s.v * (float)dt;
        float sp = std::min(1.f, s.v.length() / 0.5f);
        if (s.spinAxis.length_squared() > 0) s.dir = s.dir.rotated(s.spinAxis.normalized(), 14 * (float)dt * sp).normalized();
        double r = s.c ? s.c->headDia() / 2 * MM : 0.005;
        if (s.p.y < py + r) { s.p.y = (float)(py + r); s.v.y = -s.v.y * 0.35f; s.v.x *= 0.6f; s.v.z *= 0.6f; s.dir.y = 0; if (s.dir.length_squared() > 0) s.dir = s.dir.normalized(); else s.dir = Vector3(1, 0, 0); }
        s.life -= dt;
    }
    shells.erase(std::remove_if(shells.begin(), shells.end(), [](const Shell& s) { return s.life <= 0; }), shells.end());
    for (auto& k : flungClips) {   // (0.10.20) empty stripper clips: tumbling, then lying flat
        k.life -= dt;
        if (k.rest) continue;
        k.v.y -= (real_t)(0.6 * dt);
        k.p += k.v * (real_t)dt;
        real_t sp = (real_t)(11 * dt) * std::min((real_t)1, k.v.length() / (real_t)0.05);
        k.fw = k.fw.rotated(k.spin, sp); k.dn = k.dn.rotated(k.spin, sp);
        if (k.p.y < py + 0.0015) {   // on the table: a hop, then it lies on its back
            k.p.y = (real_t)(py + 0.0015);
            if (std::fabs(k.v.y) < 0.06) {
                k.rest = true;
                k.dn = Vector3(k.dn.x, 0, k.dn.z);
                k.dn = k.dn.length() < 0.5f ? Vector3(1, 0, 0) : k.dn.normalized();
                k.fw = Vector3(0, 1, 0);   // (its open side up)
                k.p.y = (real_t)(py + 0.0006);
            } else { k.v.y = -k.v.y * 0.3f; k.v.x *= 0.5f; k.v.z *= 0.5f; }
        }
    }
    flungClips.erase(std::remove_if(flungClips.begin(), flungClips.end(), [](const FlungClip& k) { return k.life <= 0; }), flungClips.end());
    for (auto& p : puffs) { p.p += p.v * (float)dt; p.r += dt * 0.008; p.life -= dt; }
    puffs.erase(std::remove_if(puffs.begin(), puffs.end(), [](const Puff& p) { return p.life <= 0; }), puffs.end());
    syncVisuals();
}

void PolyGunBench::stepSim(double dt) {
    if (!running) return;
    auto& s = *S;
    bool slow = slowOnShot && s.shots > 0 && (s.t - s.fireT) * 1000 < slowWindowMs;
    double speed = slow ? slowSpeed : benchSpeed;
    sim::run(s, dt * speed, 1200, sim::PHYSICS_BUDGET_MS);
    for (auto& n : s.notices) say(n);   // (the physics failsafe: what it took away or stopped)
    s.notices.clear();
    for (auto& p : s.pushers)   // a control held down that doesn't move: say why it might be
        if (p.on && !p.stuckTold && p.heldT > 0.35 && p.moved < 0.0003 && p.key != "fire" && p.b && p.b->d) {
            p.stuckTold = true;
            const BodyDef& d = *p.b->d;
            double dir = std::fmod(std::fmod(d.ctrlDir, 360) + 360, 360);
            char b[360];
            std::snprintf(b, sizeof b, " is pressed but doesn't move. Its push direction is %.0f degrees; check that it can move that way (the arrow on it in the designer), and that a stop, catch or strong spring isn't holding it.", dir);
            say((d.name.empty() ? d.id : d.name) + b);
        }
    sim::tidy(s, dt, 10, magLife, maxLooseMags);   // real seconds: spent cases go after 10 s, magazines left alone after magLife
    handleEvents();
    rollSounds();
}

// ---------------------------------------------------------------- what happened: sounds, the flash, smoke, thrown cases
namespace {
double barrelLength(const Design& d, int k) {
    const auto& br = d.breech;
    if (k == 0) return br.hasMuzzle && br.hasFace ? std::hypot(br.muzzle.x - br.face.x, br.muzzle.y - br.face.y) : -1;
    if (k - 1 >= (int)br.more.size()) return -1;
    const auto& c = br.more[k - 1];
    return c.hasMuzzle ? std::hypot(c.muzzle.x - c.face.x, c.muzzle.y - c.face.y) : -1;
}
double actionMass(const sim::Sim& S) { return S.BR ? (S.BR->root ? S.BR->root : S.BR)->m : -1; }
}  // namespace

void PolyGunBench::handleEvents() {
    auto& s = *S;
    const BreechDef& br = design.breech;
    auto shot = [&](int k, double vol) {
        const Cartridge& c = k > 0 && k - 1 < (int)br.more.size() && br.more[k - 1].ownCart ? br.more[k - 1].cart : br.cart;
        ShotMix m = shotMix(c, barrelLength(design, k));
        snd("pistol", vol * m.pistolGain, m.pistolPitch, "gunfire");
        snd("rifle", vol * m.rifleGain, m.riflePitch, "gunfire");
        snd("crack", vol * m.crackGain, 1, "gunfire");
        snd("boom", vol * m.boomGain, m.boomPitch, "gunfire");
        snd("tail", vol * m.tailGain, m.tailPitch, "gunfire");
    };
    auto action = [&](double mass, double speed = -1, double vol = 1) {
        ActionMix a = actionMix(mass, speed);
        snd("action", vol * a.gain, a.pitch);
    };
    auto byHand = [&] { return W.sim == S.get() && W.peak < 2.5; };
    auto actionEvent = [&] { if (!byHand()) action(actionMass(s)); };   // (worked by hand: its motion makes the sounds)
    for (auto& e : s.events) {
        if (e.kind == sim::Ev::Bang) {
            flashT = 0.12;
            emit_signal("fired");
            int heard = 0;
            for (size_t k = 0; k <= br.more.size(); k++) {   // the shot from each chamber that fired just now
                bool fired = k < s.chambers.size() ? std::fabs(s.chambers[k].shotT - e.t) < 1e-9 : k == 0;
                if (fired) { shot((int)k, heard ? 0.7 : 1); heard++; }
            }
            if (!heard) shot(0, 1);
            for (size_t k = 0; k <= br.more.size(); k++) {   // smoke from each muzzle that fired just now
                bool fired = k < s.chambers.size() ? std::fabs(s.chambers[k].shotT - e.t) < 1e-9 : k == 0;
                const std::string& chb = k == 0 ? br.chamber : br.more[k - 1].chamber;
                V2 mz = k == 0 ? br.muzzle : br.more[k - 1].muzzle;
                if (!fired || !(k == 0 ? br.hasMuzzle : br.more[k - 1].hasMuzzle)) continue;
                V2 m = sim::designToWorld(s, chb, mz);
                for (int i = 0; i < 6; i++) {
                    Puff p;
                    p.p = Vector3((float)((m.x + 15 + i * 9) * MM), (float)(-m.y * MM), 0);
                    p.v = Vector3((float)((25 + UtilityFunctions::randi_range(0, 30)) * MM), (float)((8 + UtilityFunctions::randi_range(0, 10)) * MM),
                                  (float)(UtilityFunctions::randi_range(-10, 10) * MM));
                    p.r = (3.5 + i * 0.8) * MM; p.life = p.life0 = 1.3;
                    puffs.push_back(p);
                }
            }
        }
        if (e.kind == sim::Ev::Eject && s.physicalFeed) actionEvent();   // the case is a real part
        if (e.kind == sim::Ev::ClipOut) {   // the empty clip flicked out of its guides: it flies off and lands on the table
            action(0.03);
            Vector3 top, dn, fw;
            int n;
            if (clipSeatNow(top, dn, fw, n)) {   // (render.cpp's numbers, its world units of 10 mm taken to metres)
                double head = std::max(4.0, br.cart.headDia()), rimD = std::max(head, br.cart.rimDia);
                double L = std::max(head * 0.92, rimD * 0.96) * n + 3;
                FlungClip k;
                k.p = top + dn * (real_t)(L / 2 * MM);
                k.dn = dn; k.fw = fw;
                k.v = dn * (real_t)(-(16 + UtilityFunctions::randi_range(0, 40) / 10.0) * 0.01) +
                      Vector3((real_t)(UtilityFunctions::randi_range(-20, 5) / 10.0 * 0.01), 0, (real_t)((7 + UtilityFunctions::randi_range(0, 30) / 10.0) * 0.01));
                k.spin = Vector3((real_t)UtilityFunctions::randi_range(-10, 10), (real_t)UtilityFunctions::randi_range(-4, 4), 10).normalized();
                k.life = 6; k.n = n;
                flungClips.push_back(k);
            }
        }
        if (e.kind == sim::Ev::Eject && br.hasFace && !s.physicalFeed) {   // simplified feeding: a case thrown from the face
            V2 f = sim::designToWorld(s, br.breech, br.face);
            Shell sh;
            sh.p = Vector3((float)((f.x + br.roundLen * 0.4) * MM), (float)(-(f.y - br.roundDia) * MM), 0.005f);
            sh.v = Vector3((float)(UtilityFunctions::randi_range(-30, 10) / 10.0 * 0.1), (float)(1.4 + UtilityFunctions::randi_range(0, 40) / 100.0),
                           (float)(0.9 + UtilityFunctions::randi_range(0, 40) / 100.0));
            sh.dir = Vector3(1, 0, 0);
            sh.spinAxis = Vector3((float)UtilityFunctions::randi_range(-10, 10), (float)UtilityFunctions::randi_range(-10, 10), 10).normalized();
            sh.life = 6; sh.c = &br.cart;
            shells.push_back(sh);
            actionEvent();
        }
        if (handRec.on) {   // (the reliability test, recorded by hand)
            if (e.kind == sim::Ev::Bang) { handRec.fired++; if (handRec.fired >= handRec.target) hand_record_stop(true); }
            else if (e.kind == sim::Ev::Click) handRec.clicks++;
            else if (e.kind == sim::Ev::Malfunction && s.malf != sim::Malf::None) {
                handRec.jams++; handRec.byType[(int)s.malf]++;
                handRec.events.push_back({handRec.fired, s.malf, 1.0, 0.0});
            }
        }
        if (e.kind == sim::Ev::Malfunction && s.malf != sim::Malf::None) {
            say(std::string("Jam: ") + sim::malfName(s.malf) + ". Rack the action or pull the stuck round out by hand.");
            snd("click", 1, 1);
        }
        if (e.kind == sim::Ev::Click) { clickT = 1.0; snd("click", 1, 1); }
        if (e.kind == sim::Ev::Cap) snd("cap", 1, 1);
        if (e.kind == sim::Ev::Index) snd("click", 1, 1.7);   // (a cylinder turning)
        if (e.kind == sim::Ev::EjectLive || e.kind == sim::Ev::Chambered) actionEvent();
        if (e.kind == sim::Ev::MagLoaded) snd("click", 1, 1);
    }
    s.events.clear();
}

// A bolt worked by hand (as app/audio.cpp actionRollSound): a clack when it stops at the back, another as it arrives
// home, and clicks as a turning bolt lifts and locks. A straight slide uses the slide recordings.
void PolyGunBench::rollSounds() {
    const auto& s = *S;
    const sim::Body* B = s.BR ? (s.BR->root ? s.BR->root : s.BR) : nullptr;
    if (!B) { W.sim = nullptr; return; }
    if (W.sim != (const void*)S.get()) { W = ActionWatch(); W.sim = S.get(); W.homeX = B->x; W.homeY = B->y; W.lastT = s.t; return; }
    double dt = std::max(1e-6, s.t - W.lastT);
    double speed = std::hypot(B->vx, B->vy);
    W.peak = std::max(speed, W.peak * std::exp(-dt / 0.15));
    double d = std::hypot(B->x - W.homeX, B->y - W.homeY);
    double v = (d - W.lastD) / dt;   // + opening, - closing
    bool on = s.t > W.lastT;
    double mass = actionMass(s);
    double pitch = std::clamp(std::pow(std::max(0.05, mass) / 0.35, -0.12), 0.8, 1.25);
    if (on && W.peak < 2.5) {
        bool turns = B->d && B->d->rollOn;
        const char* back = turns ? "bolt_back" : "slide_back";
        const char* home = turns ? "bolt_fwd" : "slide_fwd";
        if (d > 0.012 && W.lastV > 0.05 && v <= 0.02 && !W.out) { snd(back, 0.9, pitch); W.out = true; }   // stopped at the back
        if (W.out && d < 0.002 && W.lastD >= 0.002) { snd(home, 0.9, pitch); W.out = false; }               // home
        if (turns) {
            double span = (B->d->rollMax - B->d->rollMin) * PI_ / 180;
            if (std::fabs(span) > 1e-6) {
                double f = (B->roll - B->d->rollMin * PI_ / 180) / span;
                if (W.lastRoll >= 0 && W.lastRoll < 0.6 && f >= 0.6) snd("bolt_lift", 0.9 * 0.85, 1);
                if (W.lastRoll > 0.3 && f <= 0.3) snd("bolt_lock", 0.9 * 0.85, 1);
                W.lastRoll = f;
            }
        }
    } else if (d < 0.002) W.out = false;
    if (s.t > W.lastT) { W.lastD = d; W.lastV = v; W.lastT = s.t; }
}

}  // namespace polygun
