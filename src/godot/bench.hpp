// PolyGun on Godot: the test bench node. Runs the game's own physics (src/core, untouched) and shows the gun with
// Godot's renderer: every part, every round (loose, chambered, in magazines), springs and the muzzle flash.
#pragma once
#include <godot_cpp/classes/array_mesh.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/omni_light3d.hpp>
#include <godot_cpp/classes/standard_material3d.hpp>
#include <godot_cpp/variant/aabb.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "design.hpp"
#include "solver.hpp"

namespace polygun {

class PolyGunBench : public godot::Node3D {
    GDCLASS(PolyGunBench, godot::Node3D)

public:
    PolyGunBench();
    ~PolyGunBench() override;

    // loading a gun: a blueprint file (JSON), its text, or one of the examples kept for testing. "" on success, else why not
    godot::String load_blueprint(const godot::String& path);
    godot::String load_blueprint_text(const godot::String& text);
    godot::String load_example(const godot::String& key);
    godot::PackedStringArray example_keys() const;
    godot::String design_name() const;
    godot::AABB gun_bounds() const;   // the gun as drawn (metres), for the camera

    // the bench
    void restart();                   // a fresh copy of the gun, loaded
    void set_running(bool on) { running = on; }
    bool is_running() const { return running; }
    void set_speed(double s) { speed = s; }
    void set_xray(bool on);           // parts marked see-through (BodyDef::ghost) drawn so, as the game's X-ray (on by default)
    bool get_xray() const { return xray; }
    double get_speed() const { return speed; }
    void set_trigger(bool down);
    void set_mag_release(bool down);
    void set_slide_release(bool down);
    godot::String reload();           // a fresh magazine, the cylinder filled, or rounds into an open chamber (what happened)
    godot::String work_action();      // your animation, or the plain way from the parts
    godot::String status_text() const;
    int shots() const;
    int jams() const;

    // sounds (the game's own recordings, OGG): "pistol", "rifle", "action", "click"; a random one of the set
    godot::PackedByteArray sound(const godot::String& set) const;
    godot::Dictionary shot_mix() const;   // how loud and how pitched each set of recordings plays for this gun's shot

    void _process(double delta) override;

protected:
    static void _bind_methods();

private:
    godot::String take(Design d);
    void buildVisuals();
    void clearVisuals();
    void syncVisuals();
    godot::Ref<godot::StandardMaterial3D> partMaterial(const BodyDef& b);
    godot::Ref<godot::ArrayMesh> roundMesh(const Cartridge& c, bool caseOnly);
    godot::MeshInstance3D* pooled(std::vector<godot::MeshInstance3D*>& pool, size_t i);

    Design design;
    std::unique_ptr<sim::Sim> S;
    bool running = true, haveDesign = false, xray = true;
    double speed = 1.0, flashT = 0;
    std::string lastMalf;

    std::vector<godot::Ref<godot::ArrayMesh>> partMeshes;         // by design part
    std::vector<godot::Ref<godot::StandardMaterial3D>> partMats;  // by design part
    std::map<std::string, godot::Ref<godot::ArrayMesh>> roundMeshes;
    godot::Ref<godot::StandardMaterial3D> brass, copper, lead, hull, springMat;
    godot::Node3D* root = nullptr;                                 // everything drawn hangs here
    std::vector<godot::MeshInstance3D*> partNodes, roundNodes, magRoundNodes, springNodes;
    std::vector<godot::Ref<godot::ArrayMesh>> springMeshes;
    std::vector<std::vector<float>> springKeys;
    godot::OmniLight3D* flash = nullptr;
};

}  // namespace polygun
