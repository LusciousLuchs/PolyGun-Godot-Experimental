// PolyGun on Godot: the test-firing bunker (core testbunker.cpp builds the room; the raylib build draws the same one in
// app/bunker.cpp). Map blocks become one mesh, each face its block's colour times its material's flat colour (the
// game's look: app/mapgfx.cpp mapGfxInit makes every built-in material one plain colour, the average of its pattern).
#include "bench.hpp"
#include "common.hpp"
#include "testbunker.hpp"

#include <godot_cpp/classes/box_mesh.hpp>
#include <godot_cpp/classes/omni_light3d.hpp>
#include <godot_cpp/classes/spot_light3d.hpp>
#include <godot_cpp/variant/packed_color_array.hpp>
#include <godot_cpp/variant/packed_vector3_array.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>

using namespace godot;

namespace polygun {

namespace {
// app/mapgfx.cpp's patterns averaged (worked out once from its texel(); the order of gmap::materialNames())
const unsigned FLAT[] = {
    0xD47F3Cu, 0x979693u, 0x5F5E5Bu, 0xB69363u, 0x985543u, 0xD5CFC3u, 0x8C9096u, 0x93959Au, 0x7C6041u, 0x4B712Du,
    0xCAB68Au, 0x6D6B66u, 0x8C6541u, 0x3D3D40u, 0xDBDAD4u, 0x61666Du, 0xE3E3DFu, 0xE66F25u, 0x979B84u, 0x93938Fu,
    0xC0BEB4u, 0x5E3327u, 0x6F7577u, 0x7D6351u, 0xC4B493u, 0x8E653Fu, 0x47415Du, 0x858583u, 0x52504Cu, 0x3D3737u,
    0xE2E0DCu, 0x6A472Bu, 0x3D5349u, 0xC5DFE3u, 0x962887u, 0xFFFFFFu,
};
Color flatOf(int mat, unsigned faceCol) {
    unsigned m = mat >= 0 && mat < (int)(sizeof FLAT / sizeof FLAT[0]) ? FLAT[mat] : 0xFFFFFFu;
    auto ch = [](unsigned v, int sh) { return ((v >> sh) & 255) / 255.f; };
    return Color(ch(m, 16) * ch(faceCol, 24), ch(m, 8) * ch(faceCol, 16), ch(m, 0) * ch(faceCol, 8), 1);
}
}  // namespace

void PolyGunBench::set_bunker(bool on) {
    bunkerOn = on;
    if (bunkerNode) bunkerNode->set_visible(on);
    if (on) buildBunker();
}
AABB PolyGunBench::bunker_bounds() const {
    if (!bunkerNode || !bunkerOn) return AABB();
    return bunkerBox;
}

void PolyGunBench::buildBunker() {
    if (!haveDesign || !bunkerOn) return;
    bunker::Room R = bunker::build(design, groundMM(), bunkerKey);
    if (R.key == bunkerKey && bunkerNode) return;
    bunkerKey = R.key;
    if (bunkerNode) { bunkerNode->queue_free(); bunkerNode = nullptr; }
    bunkerNode = memnew(Node3D);
    bunkerNode->set_name("Bunker");
    add_child(bunkerNode);
    // local metres -> the bench's frame: x from the gun's middle, y up from the table top, z toward you (as Godot's)
    const Vector3 O((real_t)(R.cx * MM), (real_t)(-R.groundMM * MM), 0);
    bunkerNode->set_position(O);
    bunkerBox = AABB(O + Vector3((real_t)R.lo.x, (real_t)R.lo.y, (real_t)R.lo.z), Vector3((real_t)(R.hi.x - R.lo.x), (real_t)(R.hi.y - R.lo.y), (real_t)(R.hi.z - R.lo.z)));
    // two meshes: what casts shadows (the low things: table, vise, floor, as the game's shadow picture) and the rest
    PackedVector3Array pv[3], nv[3];
    PackedColorArray cv[3];
    for (auto& b : R.room) {
        gmap::V3 mn, mx;
        gmap::brushBounds(b, mn, mx);
        bool glass = !b.faces.empty() && b.faces[0].mat == gmap::materialIndex("glass");
        int k = glass ? 2 : mx.y < 0.35 ? 0 : 1;
        for (size_t fi = 0; fi < b.faces.size(); fi++) {
            auto poly = gmap::facePolygon(b, (int)fi);
            if (poly.size() < 3) continue;
            const gmap::Face& f = b.faces[fi];
            Color c = flatOf(f.mat, f.color);
            Vector3 n((real_t)f.n.x, (real_t)f.n.y, (real_t)f.n.z);
            for (size_t t = 1; t + 1 < poly.size(); t++)
                for (const gmap::V3& p : {poly[0], poly[t + 1], poly[t]}) {   // (Godot's front faces are clockwise)
                    pv[k].push_back(Vector3((real_t)p.x, (real_t)p.y, (real_t)p.z));
                    nv[k].push_back(n);
                    cv[k].push_back(c);
                }
        }
    }
    for (int k = 0; k < 3; k++) {
        if (pv[k].is_empty()) continue;
        Array arr;
        arr.resize(Mesh::ARRAY_MAX);
        arr[Mesh::ARRAY_VERTEX] = pv[k];
        arr[Mesh::ARRAY_NORMAL] = nv[k];
        arr[Mesh::ARRAY_COLOR] = cv[k];
        Ref<ArrayMesh> m;
        m.instantiate();
        m->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arr);
        Ref<StandardMaterial3D> mat;
        mat.instantiate();
        mat->set_flag(BaseMaterial3D::FLAG_ALBEDO_FROM_VERTEX_COLOR, true);
        mat->set_flag(BaseMaterial3D::FLAG_SRGB_VERTEX_COLOR, true);
        mat->set_roughness(0.85f);
        mat->set_metallic(0.0f);
        if (k == 2) {   // the warning light's glass: lit red
            mat->set_feature(BaseMaterial3D::FEATURE_EMISSION, true);
            mat->set_emission(Color(1, 0.23f, 0.16f));
            mat->set_emission_energy_multiplier(1.5f);
        }
        MeshInstance3D* n = memnew(MeshInstance3D);
        n->set_mesh(m);
        n->set_material_override(mat);
        n->set_cast_shadows_setting(k == 0 ? GeometryInstance3D::SHADOW_CASTING_SETTING_ON : GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
        bunkerNode->add_child(n);
    }
    // the lamps: the ceiling panels as spots, the warning light and the soft light from where you stand as omni lights
    // (energies matched by eye to the game's lit shader, whose falloff is w^2/(1+d^2))
    for (auto& l : R.lamps) {
        if (l.range < 0.5f) continue;   // (the panels' own glow: emission does that here)
        Vector3 p((real_t)l.pos.x, (real_t)l.pos.y, (real_t)l.pos.z);
        Color c(l.col[0], l.col[1], l.col[2]);
        Light3D* L;
        if (l.cosCone > -1.5f) {
            SpotLight3D* s = memnew(SpotLight3D);
            s->set_param(Light3D::PARAM_SPOT_ANGLE, (real_t)(std::acos(std::clamp(l.cosCone, -1.f, 1.f)) * 180 / PI_));
            s->set_param(Light3D::PARAM_SPOT_ATTENUATION, 0.6f);
            s->set_param(Light3D::PARAM_RANGE, l.range);
            s->set_param(Light3D::PARAM_ATTENUATION, 0.6f);
            Vector3 d((real_t)l.dir.x, (real_t)l.dir.y, (real_t)l.dir.z);
            bunkerNode->add_child(s);
            s->set_position(p);
            s->look_at(O + p + d.normalized(), std::fabs(d.normalized().y) > 0.95f ? Vector3(0, 0, 1) : Vector3(0, 1, 0));
            L = s;
        } else {
            OmniLight3D* o = memnew(OmniLight3D);
            o->set_param(Light3D::PARAM_RANGE, l.range);
            o->set_param(Light3D::PARAM_ATTENUATION, 0.8f);
            bunkerNode->add_child(o);
            o->set_position(p);
            L = o;
        }
        L->set_color(c);
        static const float lampK = std::getenv("GUNSMITH_LAMPK") ? (float)std::atof(std::getenv("GUNSMITH_LAMPK")) : 0.08f;
        L->set_param(Light3D::PARAM_ENERGY, l.power * lampK);
        L->set_shadow(false);
    }
    // the ceiling panels glowing
    for (double lx : {-0.55, 0.55}) {
        MeshInstance3D* g = memnew(MeshInstance3D);
        Ref<BoxMesh> bm;
        bm.instantiate();
        bm->set_size(Vector3(1.16f, 0.004f, 0.24f));
        g->set_mesh(bm);
        g->set_material_override(flatMaterial(Color(1, 1, 0.96f), 0, 1, true));
        g->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
        g->set_position(Vector3((real_t)lx, (real_t)(R.hi.y - 0.102), -0.25f));
        bunkerNode->add_child(g);
    }
    bunkerNode->set_visible(bunkerOn);
}

}  // namespace polygun
