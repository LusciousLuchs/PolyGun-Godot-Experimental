// PolyGun on Godot: the test bench node (see bench.hpp). What it draws follows app/render.cpp's bench drawing.
#include "bench.hpp"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include "carve.hpp"
#include "muzzle.hpp"
#include "partmesh.hpp"
#include "reliability.hpp"
#include "shotsound.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>
#include <thread>
#if defined(_WIN32) || defined(__unix__)
#include <pthread.h>
#endif

#include "../app/builtin_sounds.inc"

using namespace godot;

namespace polygun {
namespace {
const double PI_ = 3.14159265358979323846;
const double MM = 0.001;   // Godot works in metres; designs in millimetres

std::string str(const String& s) { CharString c = s.utf8(); return std::string(c.get_data(), c.length()); }
String gstr(const std::string& s) { return String::utf8(s.c_str(), (int)s.size()); }

Color hexColor(const std::string& h, Color def) {
    if ((h.size() != 7 && h.size() != 9) || h[0] != '#') return def;
    unsigned v = 0;
    if (std::sscanf(h.c_str() + 1, "%x", &v) != 1) return def;
    if (h.size() == 9) return Color((v >> 24 & 255) / 255.f, (v >> 16 & 255) / 255.f, (v >> 8 & 255) / 255.f, (v & 255) / 255.f);
    return Color((v >> 16 & 255) / 255.f, (v >> 8 & 255) / 255.f, (v & 255) / 255.f, 1);
}

// One surface from partmesh triangles (mm) in metres. partmesh winds faces counter-clockwise from outside (OpenGL's
// way); Godot's front faces are clockwise, so each triangle's order is turned round.
void addSurface(Ref<ArrayMesh>& m, const partmesh::Tris& t, double scale = MM) {
    size_t n = t.v.size() / 3;
    if (n < 3) return;
    PackedVector3Array v, nn;
    PackedVector2Array uv;
    v.resize((int64_t)n); nn.resize((int64_t)n); uv.resize((int64_t)n);
    for (size_t i = 0; i < n; i++) {
        size_t s = i % 3 == 1 ? i + 1 : i % 3 == 2 ? i - 1 : i;   // (0, 2, 1) in each triangle
        v.set((int64_t)i, Vector3(t.v[s * 3] * scale, t.v[s * 3 + 1] * scale, t.v[s * 3 + 2] * scale));
        nn.set((int64_t)i, Vector3(t.n[s * 3], t.n[s * 3 + 1], t.n[s * 3 + 2]));
        uv.set((int64_t)i, Vector2(t.uv.empty() ? 0 : t.uv[s * 2], t.uv.empty() ? 0 : t.uv[s * 2 + 1]));
    }
    Array arr;
    arr.resize(Mesh::ARRAY_MAX);
    arr[Mesh::ARRAY_VERTEX] = v;
    arr[Mesh::ARRAY_NORMAL] = nn;
    arr[Mesh::ARRAY_TEX_UV] = uv;
    m->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arr);
}

// Carving cuts solids recursively: the raylib build gives its main thread 16 MB of stack for it. Godot's main thread
// may have less (1 MB on Windows), so the solids are cut on a thread of our own with room to spare.
void onBigStack(const std::function<void()>& f) {
#if defined(_WIN32) || defined(__unix__)
    struct Ctx { const std::function<void()>* f; };
    Ctx c{&f};
    pthread_attr_t at;
    pthread_attr_init(&at);
    pthread_attr_setstacksize(&at, 64u << 20);
    pthread_t th;
    if (pthread_create(&th, &at, [](void* p) -> void* { (*((Ctx*)p)->f)(); return nullptr; }, &c) == 0) {
        pthread_attr_destroy(&at);
        pthread_join(th, nullptr);
        return;
    }
    pthread_attr_destroy(&at);
#endif
    f();
}

Transform3D xform(const Basis& b, const Vector3& o) { return Transform3D(b, o); }
Basis rotZ(double a) { return Basis(Vector3(0, 0, 1), (real_t)a); }
Basis rotX(double a) { return Basis(Vector3(1, 0, 0), (real_t)a); }
Basis alongX(Vector3 dir) {   // a basis turning +x onto dir
    dir = dir.normalized();
    Vector3 x(1, 0, 0);
    real_t d = x.dot(dir);
    if (d > 0.99999f) return Basis();
    if (d < -0.99999f) return Basis(Vector3(0, 1, 0), (real_t)PI_);
    return Basis(x.cross(dir).normalized(), std::acos(d));
}
}  // namespace

PolyGunBench::PolyGunBench() {
    auto mat = [](Color c, float metal, float rough) {
        Ref<StandardMaterial3D> m;
        m.instantiate();
        m->set_albedo(c);
        m->set_metallic(metal);
        m->set_roughness(rough);
        return m;
    };
    brass = mat(Color(214 / 255.f, 168 / 255.f, 78 / 255.f), 1, 0.3f);
    copper = mat(Color(184 / 255.f, 102 / 255.f, 62 / 255.f), 1, 0.3f);
    lead = mat(Color(128 / 255.f, 130 / 255.f, 136 / 255.f), 0.6f, 0.55f);
    hull = mat(Color(0.7f, 0.12f, 0.1f), 0, 0.5f);
    springMat = mat(Color(176 / 255.f, 190 / 255.f, 208 / 255.f), 0.8f, 0.35f);
    springMat->set_cull_mode(BaseMaterial3D::CULL_DISABLED);
}
PolyGunBench::~PolyGunBench() {}

void PolyGunBench::_bind_methods() {
    ClassDB::bind_method(D_METHOD("load_blueprint", "path"), &PolyGunBench::load_blueprint);
    ClassDB::bind_method(D_METHOD("load_blueprint_text", "text"), &PolyGunBench::load_blueprint_text);
    ClassDB::bind_method(D_METHOD("load_example", "key"), &PolyGunBench::load_example);
    ClassDB::bind_method(D_METHOD("example_keys"), &PolyGunBench::example_keys);
    ClassDB::bind_method(D_METHOD("design_name"), &PolyGunBench::design_name);
    ClassDB::bind_method(D_METHOD("gun_bounds"), &PolyGunBench::gun_bounds);
    ClassDB::bind_method(D_METHOD("restart"), &PolyGunBench::restart);
    ClassDB::bind_method(D_METHOD("set_running", "on"), &PolyGunBench::set_running);
    ClassDB::bind_method(D_METHOD("is_running"), &PolyGunBench::is_running);
    ClassDB::bind_method(D_METHOD("set_speed", "speed"), &PolyGunBench::set_speed);
    ClassDB::bind_method(D_METHOD("get_speed"), &PolyGunBench::get_speed);
    ClassDB::bind_method(D_METHOD("set_xray", "on"), &PolyGunBench::set_xray);
    ClassDB::bind_method(D_METHOD("get_xray"), &PolyGunBench::get_xray);
    ClassDB::bind_method(D_METHOD("set_trigger", "down"), &PolyGunBench::set_trigger);
    ClassDB::bind_method(D_METHOD("set_mag_release", "down"), &PolyGunBench::set_mag_release);
    ClassDB::bind_method(D_METHOD("set_slide_release", "down"), &PolyGunBench::set_slide_release);
    ClassDB::bind_method(D_METHOD("reload"), &PolyGunBench::reload);
    ClassDB::bind_method(D_METHOD("work_action"), &PolyGunBench::work_action);
    ClassDB::bind_method(D_METHOD("status_text"), &PolyGunBench::status_text);
    ClassDB::bind_method(D_METHOD("shots"), &PolyGunBench::shots);
    ClassDB::bind_method(D_METHOD("jams"), &PolyGunBench::jams);
    ClassDB::bind_method(D_METHOD("sound", "set"), &PolyGunBench::sound);
    ClassDB::bind_method(D_METHOD("shot_mix"), &PolyGunBench::shot_mix);
    ADD_SIGNAL(MethodInfo("fired"));
    ADD_SIGNAL(MethodInfo("action", PropertyInfo(Variant::STRING, "what"), PropertyInfo(Variant::FLOAT, "mass_kg")));
    ADD_SIGNAL(MethodInfo("message", PropertyInfo(Variant::STRING, "text")));
}

// ---------------------------------------------------------------- loading
String PolyGunBench::take(Design d) {
    syncBarrels(d);
    if (d.bodies.empty()) return "That blueprint has no parts.";
    if (d.attach.on) return "That's an attachment: it's fitted on a gun, not tried on the bench.";
    design = std::move(d);
    haveDesign = true;
    buildVisuals();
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
    for (const char* k : {"blowback", "tilting", "boltaction", "single", "pump", "pumpshotgun", "derringer", "belted", "revolver", "gaspistol", "longrecoil"}) a.push_back(k);
    return a;
}
String PolyGunBench::design_name() const { return gstr(design.name); }
AABB PolyGunBench::gun_bounds() const {
    double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9, z0 = 1e9, z1 = -1e9;
    for (auto& b : design.bodies) {
        if (b.magazine && !b.magFixed) {}   // (a magazine counts: it's part of the look)
        for (auto& p : outlineOf(b)) { x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); y0 = std::min(y0, p.y); y1 = std::max(y1, p.y); }
        z0 = std::min(z0, b.z - b.thick / 2); z1 = std::max(z1, b.z + b.thick / 2);
    }
    if (x0 > x1) return AABB(Vector3(-0.1, -0.05, -0.02), Vector3(0.2, 0.1, 0.04));
    return AABB(Vector3(x0 * MM, -y1 * MM, z0 * MM), Vector3((x1 - x0) * MM, (y1 - y0) * MM, (z1 - z0) * MM));
}

// ---------------------------------------------------------------- the bench
void PolyGunBench::restart() {
    if (!haveDesign) return;
    S = sim::build(design);
    S->handStrength = 250;   // (the game's bench default, App::handN)
    if (sim::hasCylinder(*S) && sim::cylinderLive(*S) == 0) sim::cylinderReload(*S);   // a revolver starts with its cylinder full
    else if (S->hasFace && !S->magTmpl && S->feedMode != "internal" && !S->chambered) sim::dropIntoChamber(*S, 0);   // hand-loaded: one up
    flashT = 0;
    lastMalf.clear();
    syncVisuals();
}
void PolyGunBench::set_trigger(bool down) {
    if (!S) return;
    if (design.energy.on) { S->trigger = false; return; }   // (energy weapons: not on this bench yet)
    if (down && !S->trigger) { S->pressed = true; running = true; }   // a fresh pull (as the game's fireDown)
    S->trigger = down;
    sim::setKey(*S, "fire", down);
}
void PolyGunBench::set_mag_release(bool down) {
    if (!S) return;
    if (sim::hasControl(*S, "magrelease")) { sim::setKey(*S, "magrelease", down); S->magRelease = false; }
    else S->magRelease = down;
}
void PolyGunBench::set_slide_release(bool down) {
    if (!S) return;
    if (sim::hasControl(*S, "sliderelease")) { sim::setKey(*S, "sliderelease", down); S->slideRelease = false; }
    else S->slideRelease = down;
}
String PolyGunBench::reload() {
    if (!S) return "";
    if (muzzle::anyMuzzle(*S)) {
        if (muzzle::busy(*S)) return gstr("Still loading: " + muzzle::doing(*S));
        return muzzle::reload(*S) >= 0 ? "Loading: powder, ball, ram, cap." : "It's loaded, capped and cocked.";
    }
    if (sim::animPlaying(*S)) return "";
    sim::Body* m = sim::seatedMag(*S);
    bool empty = !S->chambered && (!m || m->rounds == 0);
    S->design.anims = design.anims;
    if ((empty && sim::playAnim(*S, "reload_empty")) || sim::playAnim(*S, "reload")) return "Reloading (your animation).";
    if (sim::clipMagazine(*S) && sim::clipOpen(*S)) { int n = sim::stripClip(*S); if (n > 0) return String::num_int64(n) + " rounds stripped in from a clip."; }
    if (sim::magwell(*S)) { sim::quickReload(*S); return "Reloaded."; }
    if (int n = sim::fillMagazines(*S)) return n == 1 ? String("One round in.") : String::num_int64(n) + " rounds in.";
    if (sim::handLoad(*S)) return "A round into the chamber.";
    if (!sim::anyChambered(*S) && sim::inBattery(*S) && sim::dropIntoChamber(*S, 0)) return "A round into the chamber.";
    return "It's full.";
}
String PolyGunBench::work_action() {
    if (!S || sim::animPlaying(*S)) return "";
    if (S->handCocked) {
        if (S->cocked) return "The hammer's already back.";
        muzzle::cock(*S);
        return "Hammer cocked.";
    }
    S->design.anims = design.anims;
    if (sim::playAnim(*S, "work_action")) return "Working the action (your animation).";
    Animation a = sim::autoWorkAction(*S);
    if (a.keys.empty()) return "Nothing to work: this gun has no moving breech.";
    S->design.anims["auto:work_action"] = a;
    sim::playAnim(*S, "auto:work_action");
    running = true;
    return "Working the action.";
}
int PolyGunBench::shots() const { return S ? S->shots : 0; }
int PolyGunBench::jams() const { return S ? sim::jamCount(*S) : 0; }
String PolyGunBench::status_text() const {
    if (!S) return "No gun loaded.";
    std::string s;
    char b[160];
    sim::Body* m = sim::seatedMag(const_cast<sim::Sim&>(*S));
    std::snprintf(b, sizeof b, "Shots %d   Jams %d   Chambered: %s", S->shots, sim::jamCount(*S), sim::chamberedCount(const_cast<sim::Sim&>(*S)) > 0 ? "yes" : "no");
    s = b;
    if (m) { std::snprintf(b, sizeof b, "   Magazine: %d", m->rounds); s += b; }
    else for (auto& bd : S->bodies) if (bd.builtInMag && !bd.gone) { std::snprintf(b, sizeof b, "   In the magazine: %d", bd.rounds); s += b; break; }
    if (S->malf != sim::Malf::None) s += std::string("\nJammed: ") + sim::malfName(S->malf) + ". Work the action (B).";
    if (!S->fcgOk) s += "\nNo fire control: it can't fire (or it's on safe).";
    if (muzzle::anyMuzzle(*S) && muzzle::busy(*S)) s += "\n" + muzzle::doing(*S);
    return gstr(s);
}

// ---------------------------------------------------------------- sounds
PackedByteArray PolyGunBench::sound(const String& set) const {
    std::string pre = str(set) + "_";
    std::vector<const BuiltinSnd*> pick;
    for (auto& s : BUILTIN_SND) if (std::string(s.name).rfind(pre, 0) == 0) pick.push_back(&s);
    PackedByteArray out;
    if (pick.empty()) return out;
    static std::mt19937 rng(12345);
    const BuiltinSnd* s = pick[rng() % pick.size()];
    out.resize(s->size);
    std::copy(s->data, s->data + s->size, out.ptrw());
    return out;
}
Dictionary PolyGunBench::shot_mix() const {
    Dictionary d;
    const BreechDef& br = design.breech;
    double barrel = br.hasMuzzle && br.hasFace ? std::hypot(br.muzzle.x - br.face.x, br.muzzle.y - br.face.y) : -1;
    ShotMix m = shotMix(br.cart, barrel);
    d["pistol_gain"] = m.pistolGain; d["pistol_pitch"] = m.pistolPitch;
    d["rifle_gain"] = m.rifleGain; d["rifle_pitch"] = m.riflePitch;
    d["crack_gain"] = m.crackGain; d["energy"] = m.energy;
    return d;
}

// ---------------------------------------------------------------- drawing
void PolyGunBench::set_xray(bool on) {
    xray = on;
    for (size_t i = 0; i < partMats.size() && i < design.bodies.size(); i++) partMats[i] = partMaterial(design.bodies[i]);
    for (auto* n : partNodes) n->set_mesh(Ref<ArrayMesh>());   // (materials put back on at the next sync)
    syncVisuals();
}
Ref<StandardMaterial3D> PolyGunBench::partMaterial(const BodyDef& b) {
    static const struct { const char* id; float metal, rough; } T[] = {
        {"", 0.7f, 0.4f}, {"steel", 0.7f, 0.4f}, {"iron", 0.85f, 0.55f}, {"brass", 1.f, 0.28f}, {"aluminum", 0.95f, 0.42f},
        {"alloy", 0.95f, 0.4f}, {"wood", 0.f, 0.62f}, {"polymer", 0.f, 0.5f}, {"rubber", 0.f, 0.9f}, {"glass", 0.f, 0.06f}, {"clear", 0.f, 0.1f},
        {"copper", 1.f, 0.3f}, {"bronze", 1.f, 0.36f}, {"gunmetal", 0.9f, 0.42f}};
    float metal = 0.f, rough = 0.55f;
    for (auto& t : T) if (b.material == t.id) { metal = t.metal; rough = t.rough; break; }
    if (b.wear > 0) { metal *= 1 - 0.6f * (float)b.wear; rough += (0.9f - rough) * 0.7f * (float)b.wear; }
    Ref<StandardMaterial3D> m;
    m.instantiate();
    Color c = hexColor(b.color, Color(0.56f, 0.6f, 0.7f));
    double op = std::min<double>(c.a, b.opacity);
    if (xray && b.ghost) op = std::min(op, 0.26);   // (the game's X-ray: see-through parts at 0.26)
    c.a = (float)op;
    m->set_albedo(c);
    m->set_metallic(metal);
    m->set_roughness(rough);
    if (op < 0.999) {
        m->set_transparency(BaseMaterial3D::TRANSPARENCY_ALPHA);
        m->set_cull_mode(BaseMaterial3D::CULL_DISABLED);
        m->set_depth_draw_mode(BaseMaterial3D::DEPTH_DRAW_DISABLED);
    }
    if (b.glows) {
        m->set_feature(BaseMaterial3D::FEATURE_EMISSION, true);
        unsigned g = b.glowColor;
        m->set_emission(Color((g >> 24 & 255) / 255.f, (g >> 16 & 255) / 255.f, (g >> 8 & 255) / 255.f));
        m->set_emission_energy_multiplier(2.0f);
    }
    return m;
}
Ref<ArrayMesh> PolyGunBench::roundMesh(const Cartridge& c, bool caseOnly) {
    char key[200];
    std::snprintf(key, sizeof key, "%g/%g/%g/%g/%g/%g/%g/%g/%s/%d", c.caseLen, c.rimDia, c.baseDia, c.shoulderDia, c.neckDia, c.bulletDia, c.oal, c.noseLen, c.kind.c_str(), (int)caseOnly);
    auto it = roundMeshes.find(key);
    if (it != roundMeshes.end()) return it->second;
    partmesh::RoundTris r = partmesh::round(c);
    Ref<ArrayMesh> m;
    m.instantiate();
    bool leadBall = c.kind == "paper" || c.kind == "muzzle";
    auto surf = [&](const partmesh::Tris& t, Ref<StandardMaterial3D> mat) {
        if (t.v.size() < 9) return;
        addSurface(m, t);
        m->surface_set_material(m->get_surface_count() - 1, mat);
    };
    Ref<StandardMaterial3D> caseMat = brass;
    if (c.burnsAway()) {
        caseMat.instantiate();
        caseMat->set_albedo(c.kind == "paper" ? Color(226 / 255.f, 214 / 255.f, 186 / 255.f) : c.kind == "muzzle" ? Color(0.18f, 0.18f, 0.2f) : Color(122 / 255.f, 98 / 255.f, 70 / 255.f));
        caseMat->set_roughness(0.8f);
    }
    if (!(caseOnly && c.burnsAway())) surf(r.caseT, caseMat);
    if (!caseOnly) {
        Ref<StandardMaterial3D> bm = leadBall ? lead : copper;
        if (c.bodyColor) {
            bm.instantiate();
            unsigned h = c.bodyColor;
            bm->set_albedo(Color((h >> 24 & 255) / 255.f, (h >> 16 & 255) / 255.f, (h >> 8 & 255) / 255.f));
            bm->set_metallic(0.25f); bm->set_roughness(0.5f);
        }
        surf(r.bulletT, bm);
    }
    if (!r.hullT.v.empty()) {
        Ref<StandardMaterial3D> hm;
        hm.instantiate();
        unsigned h = c.hullColor;
        hm->set_albedo(Color((h >> 24 & 255) / 255.f, (h >> 16 & 255) / 255.f, (h >> 8 & 255) / 255.f));
        hm->set_roughness(0.45f);
        surf(r.hullT, hm);
    }
    roundMeshes[key] = m;
    return m;
}
void PolyGunBench::clearVisuals() {
    if (root) { root->queue_free(); root = nullptr; }
    partNodes.clear(); roundNodes.clear(); magRoundNodes.clear(); springNodes.clear();
    springMeshes.clear(); springKeys.clear();
    flash = nullptr;
    partMeshes.clear(); partMats.clear();
    roundMeshes.clear();
}
void PolyGunBench::buildVisuals() {
    clearVisuals();
    root = memnew(Node3D);
    root->set_name("Gun");
    add_child(root);
    flash = memnew(OmniLight3D);
    flash->set_color(Color(1, 0.72f, 0.38f));
    flash->set_param(Light3D::PARAM_RANGE, 1.2f);
    flash->set_param(Light3D::PARAM_ENERGY, 0);
    root->add_child(flash);
    std::vector<partmesh::Tris> solids(design.bodies.size());
    onBigStack([&] {
        for (size_t i = 0; i < design.bodies.size(); i++) solids[i] = partmesh::solid(design, design.bodies[i], true);
    });
    for (size_t i = 0; i < design.bodies.size(); i++) {
        Ref<ArrayMesh> m;
        m.instantiate();
        addSurface(m, solids[i]);
        partMeshes.push_back(m);
        partMats.push_back(partMaterial(design.bodies[i]));
    }
}
MeshInstance3D* PolyGunBench::pooled(std::vector<MeshInstance3D*>& pool, size_t i) {
    while (pool.size() <= i) {
        MeshInstance3D* n = memnew(MeshInstance3D);
        root->add_child(n);
        pool.push_back(n);
    }
    return pool[i];
}

void PolyGunBench::syncVisuals() {
    if (!S || !root) return;
    const BreechDef& br = design.breech;
    // ---- parts
    double cylTurn = sim::hasCylinder(*S) ? sim::cylinderAngle(*S) * PI_ / 180 : 0;
    size_t used = 0;
    std::vector<std::pair<int, Transform3D>> mags;   // magazines drawn this frame: their contents follow
    std::vector<const sim::Body*> magBodies;
    for (auto& b : S->bodies) {
        if (b.gone || b.isRound) continue;
        int t = design.bodyIndex(b.tmpl.empty() ? b.id : b.tmpl);
        if (t < 0) continue;
        const BodyDef& d = design.bodies[t];
        double bias = d.round ? 0 : (t % 4) * 0.00004;
        Basis B = rotZ(-b.a) * rotX(-b.roll);
        Vector3 o(b.x, -b.y, d.z * MM + bias);
        if (b.isMag) o.z += b.z - d.z * MM;
        else if (b.root ? b.root->zFree : b.zFree) o.z += b.z - b.zBuilt;
        Transform3D M = xform(B, o);
        if (b.rollParent) {   // a piece of a turning bolt turns about the bolt's axis, not its own middle
            double ay = b.axisDy, az = -b.axisDz;
            Transform3D R = Transform3D(Basis(), Vector3(0, ay, az)) * Transform3D(rotX(-b.rollParent->roll), Vector3()) * Transform3D(Basis(), Vector3(0, -ay, -az));
            M = M * R;
        }
        if (cylTurn != 0 && d.id == br.chamber && br.cylinder.on) {   // a revolver's cylinder, turned about its axis
            carve::RoundAxis ax = carve::roundAxis(d);
            V2 c = centroidOf(d);
            Vector3 pl((ax.o.x - c.x) * MM, -(ax.o.y - c.y) * MM, 0), axis(ax.dir.x, -ax.dir.y, 0);
            Transform3D R = Transform3D(Basis(), pl) * Transform3D(Basis(axis.normalized(), (real_t)-cylTurn), Vector3()) * Transform3D(Basis(), -pl);
            M = M * R;
        }
        MeshInstance3D* n = pooled(partNodes, used++);
        if (n->get_mesh() != partMeshes[t]) { n->set_mesh(partMeshes[t]); n->set_material_override(partMats[t]); }
        n->set_transform(M);
        n->set_visible(true);
        if (d.magazine) { mags.push_back({t, M}); magBodies.push_back(&b); }
    }
    for (size_t i = used; i < partNodes.size(); i++) partNodes[i]->set_visible(false);

    // ---- loose and chambered rounds
    used = 0;
    if (!design.energy.on)
        for (auto& b : S->bodies) {
            if (!b.isRound || b.gone) continue;
            V2 h = sim::wpt(b, {b.headLx, 0}), tp = sim::wpt(b, {b.headLx + 0.001, 0});
            double z = b.z + b.zVis;
            Vector3 o(h.x, -h.y, z), o2(tp.x, -tp.y, z);
            const Cartridge* rc = &br.cart;
            if (b.slot > 0 && b.slot < (int)S->chambers.size()) rc = &S->chambers[b.slot].cart;
            MeshInstance3D* n = pooled(roundNodes, used++);
            Ref<ArrayMesh> rm = roundMesh(*rc, b.isCase);
            if (n->get_mesh() != rm) n->set_mesh(rm);
            n->set_transform(Transform3D(alongX(o2 - o), o));
            n->set_visible(true);
        }
    for (size_t i = used; i < roundNodes.size(); i++) roundNodes[i]->set_visible(false);

    // ---- rounds inside magazines (as drawMagRounds in app/render.cpp; not belts yet)
    used = 0;
    if (br.on && !design.energy.on) {
        const Cartridge& ct = br.cart;
        Ref<ArrayMesh> rm = roundMesh(ct, false);
        double mx = br.hasMuzzle && br.hasFace ? br.muzzle.x - br.face.x : 1, my = br.hasMuzzle && br.hasFace ? br.muzzle.y - br.face.y : 0;
        auto put = [&](const Transform3D& M, V2 c, V2 head, V2 fwd, double zmm) {
            Vector3 o = M.xform(Vector3((head.x - c.x) * MM, -(head.y - c.y) * MM, zmm * MM));
            Vector3 o2 = M.xform(Vector3((head.x + fwd.x - c.x) * MM, -(head.y + fwd.y - c.y) * MM, zmm * MM));
            MeshInstance3D* n = pooled(magRoundNodes, used++);
            if (n->get_mesh() != rm) n->set_mesh(rm);
            n->set_transform(Transform3D(alongX(o2 - o), o));
            n->set_visible(true);
        };
        auto setRoundDir = [&](const BodyDef& d) {
            double gx = mx, gy = my, l = std::hypot(gx, gy);
            V2 g = l > 1e-9 ? V2{gx / l, gy / l} : V2{1, 0}, up{g.y, -g.x};
            double a = d.roundAngle * PI_ / 180;
            return V2{g.x * std::cos(a) + up.x * std::sin(a), g.y * std::cos(a) + up.y * std::sin(a)};
        };
        for (size_t k = 0; k < mags.size(); k++) {
            const BodyDef& d = design.bodies[mags[k].first];
            const Transform3D& M = mags[k].second;
            const sim::Body* sb = magBodies[k];
            int rounds = sb->rounds, skip = sb->top ? 1 : 0;
            if (rounds <= 0 || !d.feedPawl.empty()) continue;
            V2 c = centroidOf(d);
            double dia = ct.headDia() * 1.02, oal = ct.oal;
            if (d.roundPath.size() >= 2) {
                bool line = d.roundStyle == "line", dbl = magStackOf(d) == 2;
                double pitch = line ? oal * 1.01 : (dbl ? dia * 0.56 : dia * 0.98);
                std::vector<double> cum{0};
                for (size_t i = 0; i + 1 < d.roundPath.size(); i++) cum.push_back(cum.back() + std::hypot(d.roundPath[i + 1].x - d.roundPath[i].x, d.roundPath[i + 1].y - d.roundPath[i].y));
                int n = std::min(rounds, d.magCap);
                for (int q = skip; q < n; q++) {
                    double s = (line ? 0 : dia / 2) + q * pitch;
                    if (s > cum.back() + 1e-6) break;
                    size_t i = 0;
                    while (i + 2 < d.roundPath.size() && s > cum[i + 1]) i++;
                    V2 a = d.roundPath[i], b = d.roundPath[i + 1];
                    double l = std::max(1e-9, cum[i + 1] - cum[i]);
                    V2 u{(b.x - a.x) / l, (b.y - a.y) / l}, m{a.x + u.x * (s - cum[i]), a.y + u.y * (s - cum[i])};
                    V2 fwd, head;
                    if (line) { fwd = u; head = m; }
                    else { fwd = {-u.y, u.x}; if (fwd.x * mx + fwd.y * my < 0) fwd = {-fwd.x, -fwd.y}; if (d.roundSet) fwd = setRoundDir(d); head = {m.x - fwd.x * oal / 2, m.y - fwd.y * oal / 2}; }
                    put(M, c, head, fwd, (!line && dbl) ? (q % 2 ? 1 : -1) * dia * 0.25 : 0);
                }
            } else if (d.gen.on && !d.gen.side) {
                double pitch = magStackOf(d) == 2 ? dia * 0.56 : dia * 0.98;
                int n = std::min(rounds, d.magCap);
                for (int q = skip; q < n; q++) {
                    double s = 3 + dia / 2 + q * pitch, phi;
                    V2 m = magCentre(d.gen, s, &phi);
                    V2 fwd{std::cos(phi * PI_ / 180), -std::sin(phi * PI_ / 180)};
                    if (fwd.x * mx + fwd.y * my < 0) fwd = {-fwd.x, -fwd.y};
                    if (d.roundSet) fwd = setRoundDir(d);
                    V2 head{m.x - fwd.x * oal / 2, m.y - fwd.y * oal / 2};
                    put(M, c, head, fwd, magStackOf(d) == 2 ? (q % 2 ? 1 : -1) * dia * 0.25 : 0);
                }
            } else if (!d.gen.on) {   // a plain box: stacked up its height
                double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
                for (auto& p : d.pts) { x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); y0 = std::min(y0, p.y); y1 = std::max(y1, p.y); }
                double sp = br.roundDia * 0.92, room = y1 - y0 - 3;
                int n = std::min(rounds, std::max(0, (int)(room / sp)));
                double xc = (x0 + x1) / 2 - br.roundLen / 2;
                for (int q = skip; q < n; q++) {
                    double ly = y0 + 1.5 + br.roundDia / 2 + q * sp, lx = xc + ((q % 2) ? 0.6 : -0.6);
                    put(M, c, {lx, ly}, {1, 0}, 0);
                }
            }
        }
    }
    for (size_t i = used; i < magRoundNodes.size(); i++) magRoundNodes[i]->set_visible(false);

    // ---- coil springs
    used = 0;
    for (auto& j : design.joints) {
        if (j.type != "spring" || j.kind == "leaf") continue;
        int ia = design.bodyIndex(j.a), ib = design.bodyIndex(j.b);
        double zmm = ia >= 0 ? design.bodies[ia].z : ib >= 0 ? design.bodies[ib].z : 0;
        V2 a = sim::designToWorld(*S, j.a, j.pa), b = sim::designToWorld(*S, j.b, j.pb);
        double A3[3] = {a.x * MM, -a.y * MM, zmm * MM}, B3[3] = {b.x * MM, -b.y * MM, zmm * MM};
        size_t k = used++;
        MeshInstance3D* n = pooled(springNodes, k);
        if (springMeshes.size() <= k) { springMeshes.resize(k + 1); springKeys.resize(k + 1); }
        std::vector<float> key{(float)A3[0], (float)A3[1], (float)A3[2], (float)B3[0], (float)B3[1], (float)B3[2]};
        if (springKeys[k] != key || springMeshes[k].is_null()) {
            springKeys[k] = key;
            if (springMeshes[k].is_null()) springMeshes[k].instantiate();
            springMeshes[k]->clear_surfaces();
            addSurface(springMeshes[k], partmesh::coil(A3, B3, j.coilDia / 2 * MM, std::max(0.0002, j.wire / 2 * MM), std::max(2.0, j.turns)), 1.0);
            if (springMeshes[k]->get_surface_count() > 0) {
                Ref<StandardMaterial3D> sm = springMat;
                if (!j.springColor.empty()) { sm = springMat->duplicate(); sm->set_albedo(hexColor(j.springColor, Color(0.7f, 0.75f, 0.8f))); }
                springMeshes[k]->surface_set_material(0, sm);
            }
            n->set_mesh(springMeshes[k]);
        }
        n->set_visible(true);
    }
    for (size_t i = used; i < springNodes.size(); i++) springNodes[i]->set_visible(false);

    // ---- the flash at the muzzle
    if (flash) {
        if (br.hasMuzzle && flashT > 0) {
            V2 mz = sim::designToWorld(*S, br.chamber, br.muzzle);
            flash->set_position(Vector3(mz.x * MM + 0.02, -mz.y * MM, 0));
            flash->set_param(Light3D::PARAM_ENERGY, (float)(6 * flashT / 0.06));
        } else flash->set_param(Light3D::PARAM_ENERGY, 0);
    }
}

void PolyGunBench::_process(double delta) {
    if (Engine::get_singleton()->is_editor_hint() || !S) return;
    double dt = std::min(delta, 0.05);
    if (running) sim::run(*S, dt * speed, 1200, sim::PHYSICS_BUDGET_MS);
    for (auto& n : S->notices) emit_signal("message", gstr(n));
    S->notices.clear();
    sim::tidy(*S, dt, 10, 20, 6);
    flashT = std::max(0.0, flashT - dt);
    for (auto& e : S->events) {
        if (e.kind == sim::Ev::Bang) { flashT = 0.06; emit_signal("fired"); }
        else if (e.kind == sim::Ev::Eject) emit_signal("action", "eject", 0.25);
        else if (e.kind == sim::Ev::Chambered) emit_signal("action", "chambered", 0.25);
        else if (e.kind == sim::Ev::Click) emit_signal("action", "click", 0.0);
        else if (e.kind == sim::Ev::Malfunction && S->malf != sim::Malf::None) {
            std::string m = sim::malfName(S->malf);
            emit_signal("message", gstr("Jam: " + m + ". Work the action (B) to clear it."));
        }
    }
    S->events.clear();
    syncVisuals();
}

}  // namespace polygun
