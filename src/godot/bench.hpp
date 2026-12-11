// PolyGun on Godot: the test bench node. Runs the game's own physics (src/core, untouched) and shows the gun with
// Godot's renderer, as the raylib build's test bench does (app/bench.cpp, app/input.cpp, app/render.cpp,
// ui/panel_test.cpp). The panel itself is GDScript (godot/bench_panel.gd): it reads panel_state() and calls these.
#pragma once
#include <godot_cpp/classes/array_mesh.hpp>
#include <godot_cpp/classes/image_texture.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/omni_light3d.hpp>
#include <godot_cpp/classes/standard_material3d.hpp>
#include <godot_cpp/variant/aabb.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/packed_color_array.hpp>
#include <godot_cpp/variant/packed_vector3_array.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>

#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "design.hpp"
#include "heat.hpp"
#include "reliability.hpp"
#include "solver.hpp"

namespace polygun {

class PolyGunBench : public godot::Node3D {
    GDCLASS(PolyGunBench, godot::Node3D)

public:
    PolyGunBench();
    ~PolyGunBench() override;

    static godot::String version_text();   // e.g. "0.10.19-alphaGDT" (the owner's: GDT = Godot testing)

    // loading a gun: a blueprint file (JSON), its text, or one of the examples kept for testing. "" on success, else why not
    godot::String load_blueprint(const godot::String& path);
    godot::String load_blueprint_text(const godot::String& text);
    godot::String load_example(const godot::String& key);
    godot::PackedStringArray example_keys() const;
    godot::String design_name() const;
    godot::AABB gun_bounds() const;   // the gun as drawn (metres), for the camera
    double ground_y() const;          // the bench top under the gun (metres, Godot's y)

    // the bench
    void restart();                   // a fresh copy of the gun, loaded as the game's bench loads it
    void set_running(bool on) { running = on; }
    bool is_running() const { return running; }
    void set_speed(double s) { benchSpeed = s; }
    double get_speed() const { return benchSpeed; }
    void set_slow_motion(bool on, double speed, double windowMs) { slowOnShot = on; slowSpeed = speed; slowWindowMs = windowMs; }
    void set_tidy(double magLife, int maxLooseMags) { this->magLife = magLife; this->maxLooseMags = maxLooseMags; }
    void set_hand_strength(double n) { handN = n; if (S) S->handStrength = n; }
    double get_hand_strength() const { return handN; }
    void set_bunker(bool on);         // the test-firing bunker round the gun (the game's Test mode), with its lamps
    bool get_bunker() const { return bunkerOn; }
    godot::AABB bunker_bounds() const;   // its inside (metres; empty while it's off): the camera stays in it
    void set_xray(bool on);           // parts marked see-through (BodyDef::ghost) drawn so, as the game's X-ray (on by default)
    bool get_xray() const { return xray; }
    void clip_demo();                 // (screenshots, as GUNSMITH_CLIPBENCH) magazines emptied and set to stripper clips, then R
    void set_cutaway(bool on);        // the near skin drawn see-through to show the inside, as the game's Cutaway (C)
    bool get_cutaway() const { return cutaway; }

    // controls (what the keys and buttons do on the game's bench)
    void set_trigger(bool down);
    void set_mag_release(bool down);
    void set_control(int k, bool down);   // 1..4: the player's own controls (k1..k4)
    void set_slide_release(bool down, bool pressed);
    void selector_key(bool down, bool pressed);
    void reload();
    void work_action();
    void inspect();
    void new_magazine();
    void loose_round();
    void top_up();
    void cool_barrel();
    void cool_energy();
    void muzzle_step(int kind, int chamber, double grains);   // muzzle::Powder...; one step at a time
    void muzzle_stop();
    void simple_feeding();            // after a feeding jam: the simplified way (auto feed) for this gun
    godot::String status_text() const;   // one line (tests and screenshots)
    godot::Dictionary panel_state() const;
    godot::Dictionary overlay_state() const;   // magazines' round counts (where), the tip by the mouse, the hint line
    int shots() const;
    int jams() const;

    // the reliability test (on a thread, as the game's)
    void reliability_start(int rounds);
    void reliability_stop();
    void hand_record_start(int rounds);
    void hand_record_stop(bool keep);

    // the mouse: grab a part, a bolt handle or a round and work it by hand (ray in the bench's frame, metres)
    bool hover(const godot::Vector3& from, const godot::Vector3& dir);   // true: something to grab under the mouse
    bool grab(const godot::Vector3& from, const godot::Vector3& dir);
    void drag(const godot::Vector3& from, const godot::Vector3& dir, bool across, double acrossMetres, double wheelMetres);
    void release();
    bool grabbing() const { return dragKind != 0; }
    godot::Vector3 grab_point() const;   // where the hand holds (for the across drag's screen direction)

    // sounds (the game's own recordings, OGG) and the synthesised ones (16-bit mono PCM)
    godot::Dictionary sound_bank() const;   // set -> Array of {"ogg": bytes} or {"pcm": bytes, "rate": n}

    void _process(double delta) override;

protected:
    static void _bind_methods();

private:
    godot::String take(Design d);
    void say(const std::string& s);
    void snd(const char* set, double gain, double pitch, const char* cat = "mech");
    void stepSim(double dt);
    void handleEvents();
    void rollSounds();
    void energyTick(double dt);
    void spawnBenchRound(bool quiet);
    bool handLoadBench(bool press);
    bool clipLoadBench(bool press);
    double groundMM() const;

    void buildVisuals();
    void buildBunker();
    void clearVisuals();
    void syncVisuals();
    void syncExtras();
    godot::Ref<godot::StandardMaterial3D> partMaterial(const BodyDef& b, bool hover = false);
    bool cutAwayPart(int i) const;    // (render.cpp) wholly on the near side and part of its outer skin
    bool xrayed(int i) const;         // drawn as a ghost by X-ray or Cutaway
    void remakeMaterials();
    godot::Ref<godot::StandardMaterial3D> flatMaterial(godot::Color c, float metal, float rough, bool unshaded = false, bool additive = false);
    godot::Ref<godot::ArrayMesh> roundMesh(const Cartridge& c, bool caseOnly);
    godot::MeshInstance3D* pooled(std::vector<godot::MeshInstance3D*>& pool, size_t i);
    godot::Transform3D partXform(const sim::Body& b, const BodyDef& d) const;

    Design design;
    std::unique_ptr<sim::Sim> S;
    bool running = true, haveDesign = false, xray = true, cutaway = false, showEdges = true;
    double benchSpeed = 1.0, slowSpeed = 0.05, slowWindowMs = 60, handN = 250, magLife = 30;
    bool slowOnShot = false;
    int maxLooseMags = 6;
    double flashT = 0, clickT = 0;
    bool fireHeld = false, energyHeld = false;
    bool handWaiting = false, clipWaiting = false, releasing = false;

    // the mouse's hand
    int dragKind = 0;                  // 0 none, 3 a part or round, 6 a bolt handle
    sim::Body* grabB = nullptr;
    double grabZ = 0;                  // the plane the hand works in (metres)
    bool acrossOn = false;
    double acrossTz0 = 0, acrossLastZ = 0;
    sim::Body* hoverB = nullptr;
    bool hoverHandle = false;

    // effects on the bench
    struct Shell { godot::Vector3 p, v, dir, spinAxis; double life = 0; const Cartridge* c = nullptr; };
    struct Puff { godot::Vector3 p, v; double r = 0, life = 0, life0 = 1; };
    struct EShot { V2 p, v; double life = 0; };
    std::vector<Shell> shells;
    std::vector<Puff> puffs;
    // (0.10.20) stripper clips: one seated over the magazine while it's stripped, and empty ones flicked out onto the table
    struct FlungClip { godot::Vector3 p, v, fw, dn, spin; double life = 0; int n = 1; bool rest = false; };   // p: its middle
    std::vector<FlungClip> flungClips;
    bool clipSeatNow(godot::Vector3& top, godot::Vector3& dn, godot::Vector3& fw, int& n);   // world (m): its thumb end, the way down, the rounds' way
    std::vector<EShot> eshots;
    double beamT = 0;

    // energy weapons (as app/energy.cpp)
    struct EState { double charge = 0, cool = 0, rest = 9, swapT = -1; bool beam = false, latched = false; };
    EState E;
    heat::State eHeat;
    int eFizz = 0;
    bool wasBeam = false;
    std::string energyKey;

    // the action's sounds when worked by hand (as app/audio.cpp actionRollSound)
    struct ActionWatch { const void* sim = nullptr; double homeX = 0, homeY = 0, peak = 0, lastT = 0, lastD = 0, lastV = 0, lastRoll = -1; bool out = false; } W;

    // the reliability test
    struct Rel {
        std::thread worker;
        std::atomic<int> done{0};
        std::atomic<bool> cancel{false}, finished{false};
        bool running = false, have = false;
        int target = 0, seed = 1;
        std::mutex m;
        sim::ReliabilityReport report;
        std::string designName;
    } rel;
    struct HandRec { bool on = false; int target = 0, fired = 0, jams = 0, clicks = 0, byType[(int)sim::Malf::Count] = {0}; std::vector<sim::ReliabilityEvent> events; } handRec;

    // drawing
    std::vector<godot::Ref<godot::ArrayMesh>> partMeshes;         // by design part
    std::vector<godot::Ref<godot::StandardMaterial3D>> partMats;  // by design part
    std::vector<godot::Ref<godot::StandardMaterial3D>> partHoverMats;  // a see-through part under the mouse: brighter and less clear
    std::vector<godot::Ref<godot::ArrayMesh>> handleMeshes;       // by design part: its bolt handle and lugs (or null)
    std::vector<godot::Ref<godot::ArrayMesh>> edgeMeshes;         // by design part: its outline lines (or null)
    godot::Ref<godot::StandardMaterial3D> edgeDark, edgeInk, edgeHot;
    // engravings and ammo counters (bench_marks.cpp): strips in a part's own frame (mm), vertex coloured
    struct Strips {
        godot::PackedVector3Array v;
        godot::PackedColorArray c;
        void quad(godot::Vector3 a, godot::Vector3 b, godot::Vector3 c, godot::Vector3 d, godot::Color col);
        void line(const BodyDef& d, V2 c, const std::vector<MarkPt>& l, double width, godot::Color col);
        godot::Ref<godot::ArrayMesh> mesh(godot::Ref<godot::StandardMaterial3D> mat) const;
    };
    struct Finish { godot::Ref<godot::ImageTexture> albedo, height, normal; double relief = 0; bool baked = false; };
    std::map<std::string, Finish> finishes;   // (bench_tex.cpp) by picture, or by worn look
    const Finish& finishOf(const BodyDef& b);
    void applyFinish(godot::Ref<godot::StandardMaterial3D>& m, const BodyDef& b);
    void screenshotTweaks(Design& d);   // (screenshots) the raylib game's GUNSMITH_MATS, _WEAR, _SHADE... switches
    bool bumpy = true, parallax = true;       // (the game's Settings > Display: Bumpy finishes, Deep finishes)
    godot::Ref<godot::StandardMaterial3D> markMat;
    godot::Ref<godot::StandardMaterial3D> markMaterial();
    void addMarks(Strips& s, const BodyDef& d);
    int counterValue() const;
    int counterFull() const;
    void counterStrips(Strips& s, const BodyDef& d, int value, int full, double heatV, bool flashOff);
    godot::Ref<godot::ArrayMesh> counterMesh(int t);
    std::map<int, std::pair<long long, godot::Ref<godot::ArrayMesh>>> counterCache;
    double clock = 0;   // seconds the bench has run (real time: a counter's flash)   // solid parts' lines, see-through parts', under the mouse
    std::map<std::string, godot::Ref<godot::ArrayMesh>> roundMeshes;
    godot::Ref<godot::StandardMaterial3D> brass, copper, lead, hull, springMat, smokeMat, flameMat, pinMat;
    godot::Ref<godot::ArrayMesh> sphereMesh, cylMesh, flashMesh, coneMesh, cubeMesh;
    std::map<uint32_t, godot::Ref<godot::StandardMaterial3D>> primMats;   // the effects' flat materials, by colour and kind
    godot::Node3D* root = nullptr;                                 // everything drawn hangs here
    std::vector<godot::MeshInstance3D*> partNodes, handleNodes, edgeNodes, counterNodes, roundNodes, magRoundNodes, springNodes, pinNodes, shellNodes, puffNodes, eNodes, linkNodes;
    godot::Ref<godot::StandardMaterial3D> linkMat;   // a belt's links
    std::vector<godot::Ref<godot::ArrayMesh>> springMeshes;
    std::vector<std::vector<float>> springKeys;
    godot::OmniLight3D* flash = nullptr;
    godot::MeshInstance3D* flashNode = nullptr;
    godot::Node3D* bunkerNode = nullptr;
    bool bunkerOn = false;
    long long bunkerKey = -1;
    godot::AABB bunkerBox;
    std::vector<std::string> pending;   // messages said before the node is in the tree
};

}  // namespace polygun
