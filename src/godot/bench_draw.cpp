// PolyGun on Godot: drawing the bench (app/render.cpp's gun drawing): every part where the physics has it, bolt handles
// and lugs, rifling, rounds (loose, chambered, in magazines), springs (coils with their guide rods, leaves), pins, the
// muzzle flash, thrown cases, smoke and energy shots.
#include "bench.hpp"
#include "common.hpp"

#include <godot_cpp/variant/utility_functions.hpp>

#include "carve.hpp"
#include "muzzle.hpp"

#include <algorithm>
#include <array>
#include <map>
#include <cmath>
#include <cstdio>

using namespace godot;

namespace polygun {

namespace {
// ---- small solids as partmesh triangles (mm, counter-clockwise from outside)
// ---- a part's outline lines (app/render.cpp drawOutline): a part that's shaped in 3D, rounded, leaned, cut or
// hollow draws the edges where the solid's faces meet at a real corner (featureEdges, gfx.cpp); a plain part its
// side-view outline on both faces and the depth edges at its corners. In metres, in the part's own frame.
PackedVector3Array featureLines(const partmesh::Tris& t, double deg) {
    PackedVector3Array out;
    size_t nt = t.v.size() / 9;
    struct E { size_t a, b; std::vector<Vector3> n; };
    auto key = [&](size_t i) {
        return std::array<long long, 3>{std::llround(t.v[i * 3] * 1000), std::llround(t.v[i * 3 + 1] * 1000), std::llround(t.v[i * 3 + 2] * 1000)};
    };
    std::map<std::pair<std::array<long long, 3>, std::array<long long, 3>>, E> edges;
    for (size_t f = 0; f < nt; f++) {
        const float* v = t.v.data() + f * 9;
        Vector3 p0(v[0], v[1], v[2]), p1(v[3], v[4], v[5]), p2(v[6], v[7], v[8]);
        Vector3 n = (p1 - p0).cross(p2 - p0);
        real_t l = n.length();
        if (l < 1e-12f) continue;
        real_t e2 = std::max({(p1 - p0).length_squared(), (p2 - p1).length_squared(), (p0 - p2).length_squared()});
        if (l < 0.01f * e2) continue;   // (a sliver the cutting left: its normal is only noise)
        n /= l;
        for (int k = 0; k < 3; k++) {
            size_t ia = f * 3 + k, ib = f * 3 + (k + 1) % 3;
            auto a = key(ia), b = key(ib);
            if (a == b) continue;
            auto kk = a < b ? std::make_pair(a, b) : std::make_pair(b, a);
            E& e = edges[kk];
            if (e.n.empty()) { e.a = ia; e.b = ib; }
            e.n.push_back(n);
        }
    }
    real_t c = (real_t)std::cos(deg * PI_ / 180);
    for (auto& [k, e] : edges) {
        bool draw = false;   // (only two faces meeting at an angle: an edge with one face is where a cut split the surface)
        for (size_t i = 0; i < e.n.size() && !draw; i++)
            for (size_t j = i + 1; j < e.n.size(); j++)
                if (std::fabs(e.n[i].dot(e.n[j])) < c) { draw = true; break; }
        if (!draw) continue;
        out.push_back(Vector3(t.v[e.a * 3], t.v[e.a * 3 + 1], t.v[e.a * 3 + 2]) * (real_t)MM);
        out.push_back(Vector3(t.v[e.b * 3], t.v[e.b * 3 + 1], t.v[e.b * 3 + 2]) * (real_t)MM);
    }
    return out;
}
PackedVector3Array partLines(const BodyDef& d, const partmesh::Tris& solid) {
    bool realEdges = meshShaped(d) || d.shade > 0 || d.round || d.smooth > 0 || carve::tilted(d) || !d.carves.empty() || carve::hollowOn(d) || depthShaped(d);
    if (realEdges) return featureLines(solid, std::max(35.0, d.shade));
    PackedVector3Array out;
    auto o = outlineOf(d);
    V2 cen = centroidOf(d);
    double h = std::max(1.0, d.thick) / 2 + 0.03;
    size_t n = o.size();
    if (n < 2) return out;
    auto at = [&](size_t k, double z) { return Vector3((real_t)(o[k].x - cen.x), (real_t)(-(o[k].y - cen.y)), (real_t)z) * (real_t)MM; };
    for (size_t k = 0; k < n; k++) {
        size_t q = (k + 1) % n;
        out.push_back(at(k, h)); out.push_back(at(q, h));
        out.push_back(at(k, -h)); out.push_back(at(q, -h));
        V2 a = o[(k + n - 1) % n], p = o[k], b = o[q];
        double t1 = std::atan2(p.y - a.y, p.x - a.x), t2 = std::atan2(b.y - p.y, b.x - p.x);
        bool corner = std::fabs(std::remainder(t2 - t1, 2 * PI_)) > 25 * PI_ / 180;
        if (!corner) for (auto& dp : d.pts) if (std::fabs(dp.x - p.x) < 1e-3 && std::fabs(dp.y - p.y) < 1e-3) { corner = true; break; }
        if (corner) { out.push_back(at(k, h)); out.push_back(at(k, -h)); }
    }
    return out;
}
void tri(partmesh::Tris& t, Vector3 a, Vector3 b, Vector3 c, Vector3 na, Vector3 nb, Vector3 nc) {
    for (auto* p : {&a, &b, &c}) t.v.insert(t.v.end(), {p->x, p->y, p->z});
    for (auto* n : {&na, &nb, &nc}) t.n.insert(t.n.end(), {n->x, n->y, n->z});
    t.uv.insert(t.uv.end(), {0, 0, 0, 0, 0, 0});
}
void flatTri(partmesh::Tris& t, Vector3 a, Vector3 b, Vector3 c) {
    Vector3 n = (b - a).cross(c - a).normalized();
    tri(t, a, b, c, n, n, n);
}
// a tube from a to b, radius ra at a and rb at b, closed at both ends
void cylTris(partmesh::Tris& t, Vector3 a, Vector3 b, double ra, double rb, int sides = 14) {
    Vector3 ax = b - a;
    if (ax.length() < 1e-6) return;
    Basis F = frameX(ax);
    Vector3 u = F.get_column(1), w = F.get_column(2);
    for (int i = 0; i < sides; i++) {
        double a0 = 2 * PI_ * i / sides, a1 = 2 * PI_ * (i + 1) / sides;
        Vector3 n0 = u * (real_t)std::cos(a0) + w * (real_t)std::sin(a0), n1 = u * (real_t)std::cos(a1) + w * (real_t)std::sin(a1);
        Vector3 p0 = a + n0 * (real_t)ra, p1 = a + n1 * (real_t)ra, q0 = b + n0 * (real_t)rb, q1 = b + n1 * (real_t)rb;
        tri(t, p0, q1, q0, n0, n1, n0);   // (counter-clockwise seen from outside)
        tri(t, p0, p1, q1, n0, n1, n1);
        if (ra > 0) flatTri(t, a, p1, p0);
        if (rb > 0) flatTri(t, b, q0, q1);
    }
}
void sphereTris(partmesh::Tris& t, Vector3 c, double r, int rings = 8, int sides = 14) {
    auto P = [&](int i, int j) {
        double th = PI_ * i / rings, ph = 2 * PI_ * j / sides;
        return Vector3((real_t)(std::sin(th) * std::cos(ph)), (real_t)std::cos(th), (real_t)(std::sin(th) * std::sin(ph)));
    };
    for (int i = 0; i < rings; i++)
        for (int j = 0; j < sides; j++) {
            Vector3 a = P(i, j), b = P(i + 1, j), c2 = P(i + 1, j + 1), d = P(i, j + 1);
            tri(t, c + a * (real_t)r, c + d * (real_t)r, c + c2 * (real_t)r, a, d, c2);
            tri(t, c + a * (real_t)r, c + c2 * (real_t)r, c + b * (real_t)r, a, c2, b);
        }
}
void boxTris(partmesh::Tris& t, const Transform3D& M) {   // the unit cube (-0.5..0.5) through M
    static const int F[6][4] = {{0, 1, 3, 2}, {4, 6, 7, 5}, {0, 4, 5, 1}, {2, 3, 7, 6}, {0, 2, 6, 4}, {1, 5, 7, 3}};
    Vector3 v[8];
    for (int i = 0; i < 8; i++) v[i] = M.xform(Vector3(i & 4 ? 0.5f : -0.5f, i & 2 ? 0.5f : -0.5f, i & 1 ? 0.5f : -0.5f));
    for (auto& f : F) { flatTri(t, v[f[0]], v[f[1]], v[f[2]]); flatTri(t, v[f[0]], v[f[2]], v[f[3]]); }
}
}  // namespace

// ---------------------------------------------------------------- bolt handles (app/render.cpp handleGeo)
HandleGeo handleGeo(const BodyDef& d) {
    HandleGeo g;
    if (d.handle <= 0) return g;
    V2 c = centroidOf(d);
    double x0 = 1e9, x1 = -1e9;
    for (auto& p : d.pts) { x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); }
    const double R = std::max(1.0, d.thick) / 2, L = d.handle;
    const double hx = x0 + (x1 - x0) * d.handleAt - c.x;
    const double rest = d.handleRest * PI_ / 180;
    Vector3 out(0, (real_t)-std::sin(rest), (real_t)std::cos(rest));   // straight out to your side, tipped down by its rest angle
    Vector3 o((real_t)hx, 0, 0);
    g.localX = hx;
    g.pts.push_back(o);
    const std::string& sh = d.handleShape;
    if (sh == "bent") {   // out, then turned down (a sporter's bent handle)
        Vector3 p1 = o + out * (real_t)(R + L * 0.55);
        Vector3 d2 = (out * 0.45f + Vector3(0, -1, 0)).normalized();
        g.pts.push_back(p1); g.pts.push_back(p1 + d2 * (real_t)(L * 0.45)); g.knobDir = d2;
    } else if (sh == "swept") {   // out and back toward the stock
        Vector3 p1 = o + out * (real_t)(R + L * 0.4);
        Vector3 d2 = (out + Vector3(-0.9f, -0.25f, 0)).normalized();
        g.pts.push_back(p1); g.pts.push_back(p1 + d2 * (real_t)(L * 0.6)); g.knobDir = d2;
    } else {
        g.pts.push_back(o + out * (real_t)(R + L)); g.knobDir = out;
    }
    g.knobR = d.knobSize > 0 ? d.knobSize / 2 : std::clamp(d.handle * 0.2, 5.0, 9.0);
    g.ok = true;
    return g;
}

// ---------------------------------------------------------------- materials
Ref<StandardMaterial3D> PolyGunBench::flatMaterial(Color c, float metal, float rough, bool unshaded, bool additive) {
    Ref<StandardMaterial3D> m;
    m.instantiate();
    m->set_albedo(c);
    m->set_metallic(metal);
    m->set_roughness(rough);
    if (c.a < 0.999f || additive) {
        m->set_transparency(BaseMaterial3D::TRANSPARENCY_ALPHA);
        m->set_depth_draw_mode(BaseMaterial3D::DEPTH_DRAW_DISABLED);
    }
    if (unshaded) m->set_shading_mode(BaseMaterial3D::SHADING_MODE_UNSHADED);
    if (additive) { m->set_blend_mode(BaseMaterial3D::BLEND_MODE_ADD); m->set_cull_mode(BaseMaterial3D::CULL_DISABLED); }
    return m;
}
Ref<StandardMaterial3D> PolyGunBench::partMaterial(const BodyDef& b, bool hover) {
    static const struct { const char* id; float metal, rough; } T[] = {
        {"", 0.7f, 0.4f}, {"steel", 0.7f, 0.4f}, {"iron", 0.85f, 0.55f}, {"brass", 1.f, 0.28f}, {"aluminum", 0.95f, 0.42f},
        {"alloy", 0.95f, 0.4f}, {"wood", 0.f, 0.62f}, {"polymer", 0.f, 0.5f}, {"rubber", 0.f, 0.9f}, {"glass", 0.f, 0.06f}, {"clear", 0.f, 0.1f},
        {"copper", 1.f, 0.3f}, {"bronze", 1.f, 0.36f}, {"gunmetal", 0.9f, 0.42f}};
    float metal = 0.f, rough = 0.55f;
    for (auto& t : T) if (b.material == t.id) { metal = t.metal; rough = t.rough; break; }
    if (b.wear > 0) { metal *= 1 - 0.6f * (float)b.wear; rough += (0.9f - rough) * 0.7f * (float)b.wear; }
    Color c = hexColor(b.color, Color(0.56f, 0.6f, 0.7f));
    // as render.cpp's ghost pass: X-rayed or cut away 0.26 (0.42 under the mouse); a clear part its own opacity, x-rayed whichever is clearer
    int i = design.bodyIndex(b.id);
    bool xr = xrayed(i);
    double op = std::min<double>(c.a, b.opacity);
    if (xr || op < 0.99) {
        double ga = hover ? 0.42 : 0.26;
        op = op < 0.99 ? (xr ? std::min(ga, op) : op) : ga;
        if (hover) c = Color(std::min(1.f, c.r * 1.4f), std::min(1.f, c.g * 1.4f), std::min(1.f, c.b * 1.4f));
    }
    c.a = (float)op;
    Ref<StandardMaterial3D> m = flatMaterial(c, metal, rough);
    applyFinish(m, b);
    if (b.glows) {
        m->set_feature(BaseMaterial3D::FEATURE_EMISSION, true);
        m->set_emission(rgba(b.glowColor));
        m->set_emission_energy_multiplier(2.0f);
    }
    return m;
}
bool PolyGunBench::cutAwayPart(int i) const {
    if (i < 0 || i >= (int)design.bodies.size()) return false;
    const BodyDef& d = design.bodies[i];
    if (d.z - d.thick / 2 <= 0.5) return false;   // (not wholly on the near side)
    double outer = -1e9;
    for (auto& b : design.bodies) if (!b.magazine) outer = std::max(outer, b.z + b.thick / 2);
    return d.z + d.thick / 2 >= outer - 3;        // (the near skin, not a small part inside it)
}
bool PolyGunBench::xrayed(int i) const {
    if (i < 0 || i >= (int)design.bodies.size()) return false;
    return (xray && design.bodies[i].ghost) || (cutaway && cutAwayPart(i));
}
void PolyGunBench::remakeMaterials() {
    partHoverMats.assign(design.bodies.size(), Ref<StandardMaterial3D>());
    for (size_t i = 0; i < partMats.size() && i < design.bodies.size(); i++) {
        partMats[i] = partMaterial(design.bodies[i]);
        if (xrayed((int)i) || design.bodies[i].opacity < 0.99) partHoverMats[i] = partMaterial(design.bodies[i], true);
    }
    syncVisuals();
}
void PolyGunBench::set_xray(bool on) { xray = on; remakeMaterials(); }
void PolyGunBench::set_cutaway(bool on) { cutaway = on; remakeMaterials(); }

Ref<ArrayMesh> PolyGunBench::roundMesh(const Cartridge& c, bool caseOnly) {
    char key[200];
    std::snprintf(key, sizeof key, "%g/%g/%g/%g/%g/%g/%g/%g/%s/%d/%d/%g/%g/%u/%u", c.caseLen, c.rimDia, c.baseDia, c.shoulderDia, c.neckDia, c.bulletDia, c.oal, c.noseLen, c.kind.c_str(), (int)caseOnly,
                  c.fins, c.finSpan, c.finChord, (unsigned)c.bodyColor, (unsigned)c.hullColor);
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
    if (c.burnsAway())
        caseMat = flatMaterial(c.kind == "paper" ? Color(226 / 255.f, 214 / 255.f, 186 / 255.f) : c.kind == "muzzle" ? Color(0.18f, 0.18f, 0.2f) : Color(122 / 255.f, 98 / 255.f, 70 / 255.f), 0, 0.8f);
    if (!(caseOnly && c.burnsAway())) surf(r.caseT, caseMat);
    if (!caseOnly) surf(r.bulletT, c.bodyColor ? flatMaterial(rgba(c.bodyColor | 255u), 0.25f, 0.5f) : c.explosive() ? flatMaterial(Color(88 / 255.f, 94 / 255.f, 62 / 255.f), 0.25f, 0.5f) : leadBall ? lead : copper);
    if (!caseOnly && !r.finT.v.empty())
        surf(r.finT, flatMaterial(c.bodyColor ? rgba(c.bodyColor | 255u) : Color(70 / 255.f, 74 / 255.f, 66 / 255.f), 0.25f, 0.5f));
    const partmesh::Tris& hull = caseOnly ? r.hullFiredT : r.hullT;   // (a fired shell's crimp opened up)
    if (!hull.v.empty()) surf(hull, flatMaterial(rgba(c.hullColor | 255u), 0, 0.45f));
    roundMeshes[key] = m;
    return m;
}

// ---------------------------------------------------------------- building the meshes once per gun
void PolyGunBench::clearVisuals() {
    if (root) { root->queue_free(); root = nullptr; }
    partNodes.clear(); handleNodes.clear(); edgeNodes.clear(); counterNodes.clear(); counterCache.clear(); roundNodes.clear(); magRoundNodes.clear(); springNodes.clear(); pinNodes.clear();
    shellNodes.clear(); puffNodes.clear(); eNodes.clear();
    springMeshes.clear(); springKeys.clear();
    flash = nullptr; flashNode = nullptr;
    partMeshes.clear(); partMats.clear(); partHoverMats.clear(); handleMeshes.clear(); edgeMeshes.clear();
    roundMeshes.clear();
}
void PolyGunBench::buildVisuals() {
    clearVisuals();
    root = memnew(Node3D);
    root->set_name("Gun");
    add_child(root);
    edgeDark = flatMaterial(Color(18 / 255.f, 22 / 255.f, 30 / 255.f, 170 / 255.f), 0, 1, true);
    edgeInk = flatMaterial(Color(0xE6 / 255.f, 0xEC / 255.f, 0xF5 / 255.f, 0.8f), 0, 1, true);
    edgeHot = flatMaterial(Color(1, 205 / 255.f, 60 / 255.f), 0, 1, true);
    flash = memnew(OmniLight3D);
    flash->set_color(Color(1, 0.72f, 0.38f));
    flash->set_param(Light3D::PARAM_RANGE, 1.2f);
    flash->set_param(Light3D::PARAM_ENERGY, 0);
    root->add_child(flash);
    flashNode = memnew(MeshInstance3D);
    root->add_child(flashNode);
    if (sphereMesh.is_null()) {
        partmesh::Tris s, c;
        sphereTris(s, Vector3(), 1, 10, 18);
        cylTris(c, Vector3(0, 0, 0), Vector3(1, 0, 0), 1, 1, 16);
        sphereMesh.instantiate(); addSurface(sphereMesh, s, 1.0);
        cylMesh.instantiate(); addSurface(cylMesh, c, 1.0);
        partmesh::Tris b;
        boxTris(b, Transform3D());
        cubeMesh.instantiate(); addSurface(cubeMesh, b, 1.0);
    }
    std::vector<partmesh::Tris> solids(design.bodies.size());
    onBigStack([&] {
        for (size_t i = 0; i < design.bodies.size(); i++) solids[i] = partmesh::solid(design, design.bodies[i], true);
    });
    for (size_t i = 0; i < design.bodies.size(); i++) {
        const BodyDef& d = design.bodies[i];
        Ref<ArrayMesh> m;
        m.instantiate();
        addSurface(m, solids[i]);
        partMeshes.push_back(m);
        partMats.push_back(partMaterial(d));
        partHoverMats.push_back(xrayed((int)i) || d.opacity < 0.99 ? partMaterial(d, true) : Ref<StandardMaterial3D>());
        {
            PackedVector3Array L = partLines(d, solids[i]);
            Ref<ArrayMesh> em;
            if (L.size() >= 2) {
                em.instantiate();
                Array arr;
                arr.resize(Mesh::ARRAY_MAX);
                arr[Mesh::ARRAY_VERTEX] = L;
                em->add_surface_from_arrays(Mesh::PRIMITIVE_LINES, arr);
            }
            edgeMeshes.push_back(em);
        }
        // the part's own fittings, riding with it: a bolt handle, lugs, rifling
        Ref<ArrayMesh> x;
        x.instantiate();
        auto surf = [&](const partmesh::Tris& t, Ref<StandardMaterial3D> mat) {
            if (t.v.size() < 9) return;
            addSurface(x, t, 1.0);   // (in mm: the node is scaled to metres)
            x->surface_set_material(x->get_surface_count() - 1, mat);
        };
        Color pc = hexColor(d.color, Color(0.56f, 0.6f, 0.7f));
        if (d.rollOn && d.lugs.on) {   // a turning bolt's designed lugs: blocks standing out round it, turning with it
            const auto& L = d.lugs;
            V2 c = centroidOf(d);
            double x0 = 1e9, x1 = -1e9;
            for (auto& p : d.pts) { x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); }
            const double R = std::max(1.0, d.thick) / 2, h = L.height, len = L.length;
            const double wide = (d.thick / 2 + L.height / 2) * L.width * PI_ / 180;
            const double lx = (L.rear ? x0 + L.at + L.length / 2 : x1 - L.at - L.length / 2) - c.x;
            partmesh::Tris t;
            for (int k = 0; k < L.count; k++) {
                double ang = (L.angle + k * 360.0 / L.count) * PI_ / 180;
                Transform3D B = Transform3D(Basis(), Vector3((real_t)lx, 0, 0)) * Transform3D(rotX(-ang), Vector3()) *
                                Transform3D(Basis().scaled(Vector3((real_t)len, (real_t)wide, (real_t)(h + 0.5))), Vector3(0, 0, (real_t)(R + h / 2 - 0.25)));
                boxTris(t, B);
            }
            Color lc = L.color.empty() ? pc * 0.92f : hexColor(L.color, pc);
            lc.a = 1;
            surf(t, flatMaterial(lc, 0.7f, 0.4f));
        } else if (d.rollOn && d.handle > 0) {   // (older designs: the two small lugs it was always drawn with)
            V2 c = centroidOf(d);
            double x1 = -1e9;
            for (auto& p : d.pts) x1 = std::max(x1, p.x);
            double hd = std::max(1.0, d.thick) / 2, lx = x1 - 7 - c.x;
            partmesh::Tris t;
            for (double sg : {1.0, -1.0})
                boxTris(t, Transform3D(Basis().scaled(Vector3(7, 9, 5.5f)), Vector3((real_t)lx, 0, (real_t)(sg * (hd + 2.5)))));
            Color lc = pc * 0.8f; lc.a = 1;
            surf(t, flatMaterial(lc, 0.7f, 0.4f));
        }
        if (d.handle > 0 && (d.rollOn || d.ctrl == "handle")) {   // the handle: its shaft, then its knob
            HandleGeo g = handleGeo(d);
            if (g.ok) {
                Color hc = d.handleColor.empty() ? Color(226 / 255.f, 196 / 255.f, 124 / 255.f) : hexColor(d.handleColor, Color(0.88f, 0.77f, 0.49f));
                const double shaft = std::clamp(d.handle * 0.07, 1.8, 3.4);
                partmesh::Tris t;
                for (size_t k = 0; k + 1 < g.pts.size(); k++) {
                    cylTris(t, g.pts[k], g.pts[k + 1], shaft, shaft);
                    if (k + 2 < g.pts.size()) sphereTris(t, g.pts[k + 1], shaft);   // (the bend)
                }
                Vector3 tip = g.pts.back(), dir = g.knobDir;
                const double k = g.knobR;
                const std::string& kn = d.handleShape == "flat" ? std::string("flat") : d.handleKnob;
                if (kn == "ball") sphereTris(t, tip, k);
                else if (kn == "pear") {   // swelling out toward the end
                    cylTris(t, tip - dir * (real_t)(k * 1.6), tip, k * 0.62, k * 0.62);
                    sphereTris(t, tip - dir * (real_t)(k * 1.4), k * 0.62);
                    sphereTris(t, tip, k);
                } else if (kn == "flat") {   // a flat paddle, broad face up and down
                    Basis F = frameX(dir);
                    Vector3 mid = tip - dir * (real_t)(k * 0.6);
                    boxTris(t, Transform3D(Basis(F.get_column(0) * (real_t)(k * 2.6), F.get_column(1) * (real_t)(k * 0.55), F.get_column(2) * (real_t)(k * 1.7)), mid));
                }
                surf(t, flatMaterial(hc, 0.75f, 0.35f));
            }
        }
        V2 rear, muz;
        if (d.barrel.on && d.barrel.rifled && barrelEnds(d, rear, muz)) {   // rifling: narrow strips spiralling just inside the bore
            Cartridge ct = d.barrel.cart;
            if (d.barrel.muzzle()) { ct.bulletDia = d.barrel.bore; ct.caseLen = muzzle::plugLength(d.barrel); }
            double L = std::hypot(muz.x - rear.x, muz.y - rear.y);
            if (L > ct.caseLen + 1 && d.barrel.grooves >= 1) {
                V2 u{(muz.x - rear.x) / L, (muz.y - rear.y) / L}, c = centroidOf(d), nI{-u.y, u.x};
                double r = ct.bulletDia / 2 * 0.975, twist = std::max(20.0, d.barrel.twist);
                int G = d.barrel.grooves;
                double half = PI_ * ct.bulletDia / G * 0.22 / r / 2;
                auto local = [&](double s, double ang) {
                    V2 p{rear.x + u.x * s, rear.y + u.y * s};
                    double cy = std::cos(ang) * r, cz = std::sin(ang) * r;
                    return Vector3((real_t)(p.x + nI.x * cy - c.x), (real_t)(-(p.y + nI.y * cy - c.y)), (real_t)cz);
                };
                auto inward = [&](double ang) { return Vector3((real_t)(-nI.x * std::cos(ang)), (real_t)(nI.y * std::cos(ang)), (real_t)(-std::sin(ang))); };
                int steps = (int)std::clamp((L - ct.caseLen) / 2.0, 8.0, 400.0);
                partmesh::Tris t;
                for (int gg = 0; gg < G; gg++)
                    for (int k = 0; k < steps; k++) {
                        double s0 = ct.caseLen + (L - ct.caseLen) * k / steps, s1 = ct.caseLen + (L - ct.caseLen) * (k + 1) / steps;
                        double a0 = 2 * PI_ * gg / G + 2 * PI_ * (s0 - ct.caseLen) / twist, a1 = 2 * PI_ * gg / G + 2 * PI_ * (s1 - ct.caseLen) / twist;
                        Vector3 p00 = local(s0, a0 - half), p01 = local(s0, a0 + half), p10 = local(s1, a1 - half), p11 = local(s1, a1 + half);
                        Vector3 n0 = inward(a0), n1 = inward(a1);
                        tri(t, p00, p10, p11, n0, n1, n1);
                        tri(t, p00, p11, p01, n0, n1, n0);
                    }
                Color rc = pc * 0.72f; rc.a = 1;
                Ref<StandardMaterial3D> rm = flatMaterial(rc, 0.7f, 0.45f);
                rm->set_cull_mode(BaseMaterial3D::CULL_DISABLED);   // (seen from either side of the strip)
                surf(t, rm);
            }
        }
        {   // engravings
            Strips ms;
            addMarks(ms, d);
            if (ms.v.size() >= 3) {
                Array arr;
                arr.resize(Mesh::ARRAY_MAX);
                arr[Mesh::ARRAY_VERTEX] = ms.v;
                arr[Mesh::ARRAY_COLOR] = ms.c;
                x->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arr);
                x->surface_set_material(x->get_surface_count() - 1, markMaterial());
            }
        }
        handleMeshes.push_back(x->get_surface_count() > 0 ? x : Ref<ArrayMesh>());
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

// where a body is drawn: the physics' pose, a turning bolt's pieces turned about the bolt, sliding across
Transform3D PolyGunBench::partXform(const sim::Body& b, const BodyDef& d) const {
    int t = design.bodyIndex(d.id);
    double bias = d.round ? 0 : (t % 4) * 0.00004;
    Basis B = rotZ(-b.a) * rotX(-b.roll);
    Vector3 o(b.x, -b.y, d.z * MM + bias);
    if (b.isMag) o.z += b.z - d.z * MM;
    else if (b.root ? b.root->zFree : b.zFree) o.z += b.z - b.zBuilt;
    Transform3D M(B, o);
    if (b.rollParent) {   // a piece of a turning bolt turns about the bolt's axis, not its own middle
        double ay = b.axisDy, az = -b.axisDz;
        M = M * Transform3D(Basis(), Vector3(0, ay, az)) * Transform3D(rotX(-b.rollParent->roll), Vector3()) * Transform3D(Basis(), Vector3(0, -ay, -az));
    }
    const BreechDef& br = design.breech;
    if (S && d.id == br.chamber && br.cylinder.on && sim::hasCylinder(*S)) {   // a revolver's cylinder, turned about its axis
        double turn = sim::cylinderAngle(*S) * PI_ / 180;
        carve::RoundAxis ax = carve::roundAxis(d);
        V2 c = centroidOf(d);
        Vector3 pl((ax.o.x - c.x) * MM, -(ax.o.y - c.y) * MM, 0), axis(ax.dir.x, -ax.dir.y, 0);
        M = M * Transform3D(Basis(), pl) * Transform3D(Basis(axis.normalized(), (real_t)-turn), Vector3()) * Transform3D(Basis(), -pl);
    }
    return M;
}

// ---------------------------------------------------------------- each frame
void PolyGunBench::syncVisuals() {
    if (!S || !root) return;
    const BreechDef& br = design.breech;
    // ---- parts (a part being held or under the mouse a little brighter, as the game's)
    size_t used = 0, usedH = 0, usedE = 0, usedC = 0;
    std::vector<std::pair<int, Transform3D>> mags;   // magazines drawn this frame: their contents follow
    std::vector<const sim::Body*> magBodies;
    for (auto& b : S->bodies) {
        if (b.gone || b.isRound) continue;
        int t = design.bodyIndex(b.tmpl.empty() ? b.id : b.tmpl);
        if (t < 0) continue;
        const BodyDef& d = design.bodies[t];
        Transform3D M = partXform(b, d);
        if (design.energy.on && design.energy.power == "battery" && E.swapT >= 0 && d.id == design.energy.battery) {   // the battery sliding out
            double u = E.swapT / std::max(0.1, design.energy.swapTime);
            double o = u < 0.33 ? u / 0.33 : u > 0.67 ? (1 - u) / 0.33 : 1;
            o = o * o * (3 - 2 * o);
            double a = design.energy.socketDeg * PI_ / 180, dist = 60 * MM * o;
            M.origin += Vector3((real_t)(std::cos(a) * dist), (real_t)(-std::sin(a) * dist), 0);
        }
        MeshInstance3D* n = pooled(partNodes, used++);
        if (n->get_mesh() != partMeshes[t]) n->set_mesh(partMeshes[t]);
        {
            Ref<StandardMaterial3D> pm = &b == hoverB && partHoverMats[t].is_valid() ? partHoverMats[t] : partMats[t];
            if (n->get_material_override() != pm) n->set_material_override(pm);
        }
        n->set_transform(M);
        n->set_visible(true);
        if (showEdges && edgeMeshes[t].is_valid()) {
            MeshInstance3D* e = pooled(edgeNodes, usedE++);
            if (e->get_mesh() != edgeMeshes[t]) e->set_mesh(edgeMeshes[t]);
            bool ghost = d.opacity < 0.99 || xrayed(t);
            Ref<StandardMaterial3D> em = &b == hoverB || &b == grabB ? edgeHot : ghost ? edgeInk : edgeDark;
            if (e->get_material_override() != em) e->set_material_override(em);
            e->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
            e->set_transform(M);
            e->set_visible(true);
        }
        if (d.counter && d.pts.size() >= 3) {
            Ref<ArrayMesh> cm = counterMesh(t);
            if (cm.is_valid()) {
                MeshInstance3D* h = pooled(counterNodes, usedC++);
                if (h->get_mesh() != cm) h->set_mesh(cm);
                h->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
                h->set_transform(M * Transform3D(Basis().scaled(Vector3((real_t)MM, (real_t)MM, (real_t)MM)), Vector3()));
                h->set_visible(true);
            }
        }
        if (handleMeshes[t].is_valid()) {
            MeshInstance3D* h = pooled(handleNodes, usedH++);
            if (h->get_mesh() != handleMeshes[t]) h->set_mesh(handleMeshes[t]);
            h->set_transform(M * Transform3D(Basis().scaled(Vector3((real_t)MM, (real_t)MM, (real_t)MM)), Vector3()));
            h->set_visible(true);
        }
        if (d.magazine) { mags.push_back({t, M}); magBodies.push_back(&b); }
    }
    for (size_t i = used; i < partNodes.size(); i++) partNodes[i]->set_visible(false);
    for (size_t i = usedH; i < handleNodes.size(); i++) handleNodes[i]->set_visible(false);
    for (size_t i = usedE; i < edgeNodes.size(); i++) edgeNodes[i]->set_visible(false);
    for (size_t i = usedC; i < counterNodes.size(); i++) counterNodes[i]->set_visible(false);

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
    // rounds in the chambers (the physics keeps a chambered round as the chamber's state, not a body): as drawCartridge
    auto roundAt = [&](Vector3 o, Vector3 dir, bool caseOnly, const Cartridge* cart) {
        MeshInstance3D* n = pooled(roundNodes, used++);
        Ref<ArrayMesh> rm = roundMesh(cart ? *cart : br.cart, caseOnly);
        if (n->get_mesh() != rm) n->set_mesh(rm);
        n->set_transform(Transform3D(alongX(dir), o));
        n->set_visible(true);
    };
    auto inChamber = [&](const std::string& id, V2 face, bool caseOnly, const Cartridge* cart, const V2* mz) {
        V2 to{face.x + 1, face.y};   // along the bore: toward the muzzle when there is one
        if (mz) { double dx = mz->x - face.x, dy = mz->y - face.y, l = std::hypot(dx, dy); if (l > 1) to = {face.x + dx / l, face.y + dy / l}; }
        V2 f = sim::designToWorld(*S, id, face), a = sim::designToWorld(*S, id, to);
        Vector3 o((real_t)(f.x * MM), (real_t)(-f.y * MM), 0), o2((real_t)(a.x * MM), (real_t)(-a.y * MM), 0);
        roundAt(o, o2 - o, caseOnly, cart);
    };
    if (!design.energy.on && br.on && br.hasFace) {
        int cp = br.cylinder.on ? design.bodyIndex(br.chamber) : -1;
        if (cp >= 0 && sim::hasCylinder(*S)) {   // a revolving cylinder: a round (or a fired case) in each chamber that holds one, turning with it
            const BodyDef& cd = design.bodies[cp];
            const sim::Body* cb = nullptr;
            for (auto& b : S->bodies) if (!b.gone && (b.tmpl.empty() ? b.id : b.tmpl) == cd.id) { cb = &b; break; }
            if (cb) {
                Transform3D M = partXform(*cb, cd);
                carve::RoundAxis ax = carve::roundAxis(cd);
                V2 c = centroidOf(cd);
                double t = (br.face.x - ax.o.x) * ax.dir.x + (br.face.y - ax.o.y) * ax.dir.y;
                V2 foot{ax.o.x + ax.dir.x * t, ax.o.y + ax.dir.y * t};
                Vector3 fo((real_t)((foot.x - c.x) * MM), (real_t)(-(foot.y - c.y) * MM), 0), axis((real_t)ax.dir.x, (real_t)-ax.dir.y, 0);
                axis = axis.normalized();
                Vector3 fp((real_t)((br.face.x - c.x) * MM), (real_t)(-(br.face.y - c.y) * MM), 0);
                int n = (int)S->cyl.size(), cur = S->cylAt;
                for (int j = 0; j < n; j++) {
                    int st = j == cur ? (S->chambered ? 1 : S->spent ? 2 : 0) : S->cyl[j];
                    if (st == 0) continue;
                    Basis R(axis, (real_t)(j * 2 * PI_ / n));   // (the part is turned back by the chambers it has moved)
                    Vector3 o = M.xform(fo + R.xform(fp - fo)), o2 = M.xform(fo + R.xform(fp + axis * (real_t)MM - fo));
                    roundAt(o, o2 - o, st == 2, nullptr);
                }
            }
        } else {
            const V2* mz = br.hasMuzzle ? &br.muzzle : nullptr;
            if (S->chambered) inChamber(br.chamber, br.face, false, nullptr, mz);
            if (S->inTransit) inChamber(br.breech, br.face, false, nullptr, mz);
            if (S->spent && S->physicalFeed) inChamber(br.chamber, br.face, true, nullptr, mz);   // the empty case still in the chamber
            for (size_t k = 0; k < br.more.size() && k + 1 < S->chambers.size(); k++) {   // the further chambers
                auto& c = br.more[k];
                auto& st = S->chambers[k + 1];
                const Cartridge* cc = c.ownCart ? &c.cart : nullptr;
                const V2* m2 = c.hasMuzzle ? &c.muzzle : nullptr;
                if (st.chambered) inChamber(c.chamber, c.face, false, cc, m2);
                if (st.spent && S->physicalFeed) inChamber(c.chamber, c.face, true, cc, m2);
            }
        }
    }
    for (auto& s : shells) {   // cases thrown by simplified feeding
        if (!s.c) continue;
        MeshInstance3D* n = pooled(roundNodes, used++);
        Ref<ArrayMesh> rm = roundMesh(*s.c, true);
        if (n->get_mesh() != rm) n->set_mesh(rm);
        n->set_transform(Transform3D(alongX(s.dir), s.p));
        n->set_visible(true);
    }
    for (size_t i = used; i < roundNodes.size(); i++) roundNodes[i]->set_visible(false);

    // ---- rounds inside magazines (as drawMagRounds in app/render.cpp)
    used = 0;
    size_t usedL = 0;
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
            if (rounds <= 0) continue;
            V2 c = centroidOf(d);
            double dia = ct.headDia() * 1.02, oal = ct.oal;
            if (!d.feedPawl.empty() && d.roundPath.size() >= 2 && d.roundStyle != "line") {
                // a belt: the next round waits in the tray at the first path point, the rest hang out of the left side, linked
                double pitch = dia * 1.25;
                V2 p0 = d.roundPath[0], p1 = d.roundPath[1];
                double l = std::max(1e-9, std::hypot(p1.x - p0.x, p1.y - p0.y));
                V2 u{(p1.x - p0.x) / l, (p1.y - p0.y) / l}, fwd{-u.y, u.x};
                if (fwd.x * mx + fwd.y * my < 0) fwd = {-fwd.x, -fwd.y};
                V2 head{p0.x - fwd.x * oal / 2, p0.y - fwd.y * oal / 2};
                bool waiting = !sb->top && !sb->indexReady;   // just stripped: the tray is empty until the pawl moves the belt
                int n = std::min(rounds, 40);
                if (linkMat.is_null()) linkMat = flatMaterial(Color(70 / 255.f, 72 / 255.f, 78 / 255.f), 0.7f, 0.45f);
                for (int q = skip; q < n; q++) {
                    double z = -(q + (waiting ? 1 : 0)) * pitch;
                    put(M, c, head, fwd, z);
                    if (q + 1 < n) {   // its link: a band round the case, joined to the next
                        V2 lp{head.x + fwd.x * oal * 0.35, head.y + fwd.y * oal * 0.35};
                        Vector3 a = M.xform(Vector3((lp.x - c.x) * MM, -(lp.y - c.y) * MM, z * MM));
                        Vector3 b = M.xform(Vector3((lp.x - c.x) * MM, -(lp.y - c.y) * MM, (z - pitch) * MM));
                        Basis F = frameX(b - a);
                        real_t r = (real_t)(dia * 0.16 * MM);
                        MeshInstance3D* ln = pooled(linkNodes, usedL++);
                        if (ln->get_mesh() != cylMesh) ln->set_mesh(cylMesh);
                        if (ln->get_material_override() != linkMat) ln->set_material_override(linkMat);
                        ln->set_transform(Transform3D(Basis(F.get_column(0) * (b - a).length(), F.get_column(1) * r, F.get_column(2) * r), a));
                        ln->set_visible(true);
                    }
                }
            } else if (d.roundPath.size() >= 2) {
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
    for (size_t i = usedL; i < linkNodes.size(); i++) linkNodes[i]->set_visible(false);
    syncExtras();
}

// (0.10.20, render.cpp clipSeatOf) where a clip sits in its guides over a magazine (design mm, the part as drawn): its
// thumb end, the way down into the magazine, and the rounds' direction
static double stripperClipLen(const Cartridge& c, int n) {
    double head = std::max(4.0, c.headDia()), rimD = std::max(head, c.rimDia);
    return std::max(head * 0.92, rimD * 0.96) * std::max(1, n) + 3;
}
static bool clipSeatOf(const Design& D, const BodyDef& m, V2& top, V2& dn, V2& fw) {
    if (m.gen.on && m.gen.side) return false;   // (a magazine across the gun: the clip would go in from the side)
    V2 mid, f;
    if (!magMouth(D, m, mid, f)) return false;
    V2 c = centroidOf(m), up{f.y, -f.x};
    if ((mid.x - c.x) * up.x + (mid.y - c.y) * up.y < 0) up = {-up.x, -up.y};   // away from the magazine's body
    const Cartridge& cc = D.breech.cart;
    double head = std::max(4.0, cc.headDia());
    V2 hd{mid.x - f.x * cc.oal / 2, mid.y - f.y * cc.oal / 2};
    double off = head / 2 + 1.0 + stripperClipLen(cc, m.clipSize);   // its bottom end just clear of the top round in the magazine
    top = {hd.x + up.x * off, hd.y + up.y * off};
    dn = {-up.x, -up.y}; fw = f;
    return true;
}
bool PolyGunBench::clipSeatNow(Vector3& top, Vector3& dn, Vector3& fw, int& n) {
    if (!S) return false;
    sim::Body* m = sim::clipTarget(*S);
    if (!m || !m->d) return false;
    V2 t0, d0, f0;
    if (!clipSeatOf(S->design, *m->d, t0, d0, f0)) return false;
    auto toW = [&](V2 p) -> V2 {   // a point of the magazine as drawn, where it is now (mm)
        if (m->fixed) return p;
        V2 w = sim::wpt(*m, {p.x / 1000 - m->x0, p.y / 1000 - m->y0});
        return {w.x * 1000, w.y * 1000};
    };
    V2 t = toW(t0), a = toW({t0.x + d0.x * 10, t0.y + d0.y * 10}), b = toW({t0.x + f0.x * 10, t0.y + f0.y * 10});
    int mi = design.bodyIndex(m->id);
    double z = mi >= 0 ? design.bodies[mi].z : 0;
    top = Vector3((real_t)(t.x * MM), (real_t)(-t.y * MM), (real_t)(z * MM));
    dn = Vector3((real_t)(a.x - t.x), (real_t)-(a.y - t.y), 0).normalized();
    fw = Vector3((real_t)(b.x - t.x), (real_t)-(b.y - t.y), 0).normalized();
    n = std::max(1, m->d->clipSize);
    return true;
}

// springs, pins, the flash, smoke and energy shots (things drawn fresh each frame)
void PolyGunBench::syncExtras() {
    const BreechDef& br = design.breech;
    size_t usedP = 0;
    std::map<uint32_t, Ref<StandardMaterial3D>> mats;
    auto matOf = [&](Color c, float metal, float rough, int kind = 0) {   // kind 1 smoke-ish see-through, 2 glow (added light)
        uint32_t key = (uint32_t)(c.to_rgba32() ^ (kind * 0x9E3779B9u) ^ (uint32_t)(metal * 97));
        auto it = mats.find(key);
        if (it != mats.end()) return it->second;
        auto& keep = primMats;   // (kept across frames: materials are cheap to keep)
        auto k2 = keep.find(key);
        if (k2 != keep.end()) { mats[key] = k2->second; return k2->second; }
        Ref<StandardMaterial3D> m = flatMaterial(c, metal, rough, kind != 0, kind == 2);
        mats[key] = m; keep[key] = m;
        return m;
    };
    auto prim = [&](const Ref<ArrayMesh>& mesh, const Transform3D& T, const Ref<StandardMaterial3D>& mat) {
        MeshInstance3D* n = pooled(pinNodes, usedP++);
        if (n->get_mesh() != mesh) n->set_mesh(mesh);
        if (n->get_material_override() != mat) n->set_material_override(mat);
        n->set_transform(T);
        n->set_visible(true);
    };
    auto cyl = [&](Vector3 a, Vector3 b, double r, Ref<StandardMaterial3D> mat) {   // (metres)
        Vector3 ax = b - a;
        if (ax.length() < 1e-7) return;
        Basis F = frameX(ax);
        prim(cylMesh, Transform3D(Basis(F.get_column(0) * ax.length(), F.get_column(1) * (real_t)r, F.get_column(2) * (real_t)r), a), mat);
    };
    auto ball = [&](Vector3 c, double r, Ref<StandardMaterial3D> mat) { prim(sphereMesh, Transform3D(Basis().scaled(Vector3((real_t)r, (real_t)r, (real_t)r)), c), mat); };
    // (0.10.20, render.cpp drawStripperClip) a stripper clip: a spring-steel channel behind the case heads, its sides curled
    // forward round the rims. top: the thumb's end (m); dn toward the magazine; fw along the rounds. Room for n rounds,
    // `left` of them at its bottom end; slide (0..1, or < 0): how far the next round has gone off it, exitMM past its end.
    auto stripperClip = [&](Vector3 top, Vector3 fw, Vector3 dn, int n, int left, const Cartridge& c, double slide, double exitMM) {
        fw = fw.normalized();
        dn = (dn - fw * dn.dot(fw)).normalized();
        Vector3 X = fw.cross(dn);
        n = std::max(1, n);
        double head = std::max(4.0, c.headDia()), rimD = std::max(head, c.rimDia), rimT = std::max(0.8, c.rimThick);
        double step = std::max(head * 0.92, rimD * 0.96), len = step * n + 3;
        double w = rimD + 0.4, t = 0.45;   // inside width, sheet thickness (mm)
        auto pt = [&](double l, double f, double x) { return top + (dn * (real_t)l + fw * (real_t)f + X * (real_t)x) * (real_t)MM; };
        Ref<StandardMaterial3D> steel = matOf(Color(54 / 255.f, 58 / 255.f, 66 / 255.f), 0.85f, 0.38f), edge = matOf(Color(86 / 255.f, 90 / 255.f, 98 / 255.f), 0.85f, 0.38f);
        auto box = [&](double l0, double l1, double f0, double f1, double x0, double x1) {
            Basis B(dn * (real_t)((l1 - l0) * MM), fw * (real_t)((f1 - f0) * MM), X * (real_t)((x1 - x0) * MM));
            prim(cubeMesh, Transform3D(B, pt((l0 + l1) / 2, (f0 + f1) / 2, (x0 + x1) / 2)), steel);
        };
        double front = rimT + 0.35;   // the curls sit just in front of the rims (in the extractor groove of a rimless case)
        box(0, len, -t - 0.15, -0.15, -w / 2 - t, w / 2 + t);   // the back of the channel, behind the case heads
        for (int sd : {-1, 1}) {
            box(0, len, -t - 0.15, front + t, sd > 0 ? w / 2 : -w / 2 - t, sd > 0 ? w / 2 + t : -w / 2);   // a side wall
            double in = std::min(1.4, rimD * 0.12);
            box(0, len, front, front + t, sd > 0 ? w / 2 - in : -w / 2, sd > 0 ? w / 2 : -w / 2 + in);   // curled in over the rim
            cyl(pt(0, front + t / 2, sd * (w / 2 - in)), pt(len, front + t / 2, sd * (w / 2 - in)), t * 0.75 * MM, edge);   // its rolled edge
            ball(pt(0.9, front - 0.2, sd * (w / 2 - in * 0.4)), 0.45 * MM, edge);   // the dimples that keep the rounds in endways
            ball(pt(len - 0.9, front - 0.2, sd * (w / 2 - in * 0.4)), 0.45 * MM, edge);
        }
        box(-t, 0, -t - 0.15, front * 0.6, -w / 2 - t, w / 2 + t);   // a tab bent across the thumb's end
        if (design.energy.on) return;
        Ref<ArrayMesh> rm = roundMesh(c, false);
        for (int j = 0; j < std::min(left, n); j++) {   // the rounds left, at the bottom end (the thumb pushed them down)
            double at = len - 1.5 - step * (j + 0.5);
            if (slide >= 0) { at += step * slide; if (j == 0) at += slide * exitMM; }
            prim(rm, Transform3D(alongX(fw), top + dn * (real_t)(at * MM)), Ref<StandardMaterial3D>());
        }
    };
    if (S && !design.energy.on) {
        int left = sim::clipSeatedLeft(*S);
        Vector3 top, dn, fw;
        int n;
        if (left >= 0 && clipSeatNow(top, dn, fw, n))
            stripperClip(top, fw, dn, n, left, br.cart, sim::clipSlide(*S), std::max(4.0, br.cart.headDia()) / 2 + 2);
        for (auto& k : flungClips) {   // empty clips flicked out, tumbling away
            double L = stripperClipLen(br.cart, k.n);
            stripperClip(k.p - k.dn * (real_t)(L / 2 * MM), k.fw, k.dn, k.n, 0, br.cart, -1, 0);
        }
    }
    auto W = [&](const std::string& id, V2 p, double zmm) { V2 w = sim::designToWorld(*S, id, p); return Vector3((real_t)(w.x * MM), (real_t)(-w.y * MM), (real_t)(zmm * MM)); };
    auto partZ = [&](const std::string& id) { int i = design.bodyIndex(id); return i >= 0 ? design.bodies[i].z : 0.0; };

    // ---- joints: pins at their own size and look, coil springs (with their guide rods), leaf springs
    size_t usedS = 0;
    for (size_t ji = 0; ji < design.joints.size(); ji++) {
        const auto& j = design.joints[ji];
        if (j.type == "pin") {
            if (j.pinHead == 4) continue;   // hidden
            Vector3 p = W(j.a, j.p, 0);
            double z0 = 1e9, z1 = -1e9;
            for (const std::string& pid : jointParts(j)) {
                int bi = design.bodyIndex(pid);
                if (bi < 0) continue;
                double c = design.bodies[bi].z, h = std::max(1.0, design.bodies[bi].thick) / 2;
                z0 = std::min(z0, c - h); z1 = std::max(z1, c + h);
            }
            if (z0 > z1) { z0 = -10; z1 = 10; }
            if (j.pinLen > 0) { double m = (z0 + z1) / 2; z0 = m - j.pinLen / 2; z1 = m + j.pinLen / 2; }
            double r = j.pinDia / 2 * MM;
            Color pc = j.pinColor.empty() ? Color(196 / 255.f, 202 / 255.f, 212 / 255.f) : hexColor(j.pinColor, Color(0.77f, 0.79f, 0.83f));
            auto pm = matOf(pc, 0.85f, 0.35f);
            Vector3 a(p.x, p.y, (real_t)(z0 * MM)), b(p.x, p.y, (real_t)(z1 * MM));
            if (j.pinHead == 3) {   // a roll pin: a split tube, the slit a dark line along it
                cyl(a + Vector3(0, 0, 0.0002f), b - Vector3(0, 0, 0.0002f), r, pm);
                Vector3 m = (a + b) * 0.5f;
                prim(cylMesh, Transform3D(Basis(Vector3(0, 0, (real_t)((z1 - z0) * MM - 0.0002)), Vector3((real_t)(r * 0.12), 0, 0), Vector3(0, (real_t)(r * 0.28), 0)),
                                          Vector3(m.x, m.y + (real_t)(r * 0.97), (real_t)(z0 * MM + 0.0001))), matOf(pc * 0.25f, 0.3f, 0.6f));
            } else cyl(a, b, r, pm);
            if (j.pinHead == 1) {   // flat heads: a wider, thin disc at each end
                double t = std::max(0.0008, r * 0.6);
                cyl(a - Vector3(0, 0, (real_t)t), a, r * 1.7, pm);
                cyl(b, b + Vector3(0, 0, (real_t)t), r * 1.7, pm);
            } else if (j.pinHead == 2) { ball(a, r * 1.45, pm); ball(b, r * 1.45, pm); }   // round heads: domes
        } else if (j.type == "spring" && j.kind == "leaf") {   // the leaf bends from its clamped root to where it touches the other part
            V2 rootP = sim::designToWorld(*S, j.a, j.pa), tipD = sim::designToWorld(*S, j.a, j.pb), contact = sim::designToWorld(*S, j.b, j.pb);
            bool ba = design.bodyIndex(j.a) >= 0, bb = design.bodyIndex(j.b) >= 0;
            double z = (ba && bb ? (partZ(j.a) + partZ(j.b)) / 2 : ba ? partZ(j.a) : partZ(j.b)) + 3;
            Vector3 a((real_t)(rootP.x * MM), (real_t)(-rootP.y * MM), (real_t)(z * MM)), b((real_t)(contact.x * MM), (real_t)(-contact.y * MM), (real_t)(z * MM));
            Vector3 mid0((real_t)((rootP.x + tipD.x) / 2 * MM), (real_t)(-(rootP.y + tipD.y) / 2 * MM), (real_t)(z * MM));
            Vector3 mid = mid0.lerp((a + b) * 0.5f, 0.6f);
            auto lm = matOf(Color(176 / 255.f, 190 / 255.f, 208 / 255.f), 0.8f, 0.35f);
            Vector3 prev = a;
            for (int k = 1; k <= 8; k++) {   // a quadratic curve through the middle, as flat bars
                float u = k / 8.f;
                Vector3 q = a * (1 - u) * (1 - u) + mid * 2 * u * (1 - u) + b * u * u;
                Vector3 ax = q - prev;
                if (ax.length() > 1e-7) {
                    Basis F = frameX(ax);
                    prim(cylMesh, Transform3D(Basis(F.get_column(0) * ax.length(), F.get_column(1) * 0.0006f, F.get_column(2) * 0.005f), prev), lm);
                }
                prev = q;
            }
        } else if (j.type == "spring") {   // at the depth of the part it pushes (the first one, or the second if the first is the ground)
            double zmm = design.bodyIndex(j.a) >= 0 ? partZ(j.a) : partZ(j.b);
            V2 a = sim::designToWorld(*S, j.a, j.pa), b = sim::designToWorld(*S, j.b, j.pb);
            double A3[3] = {a.x * MM, -a.y * MM, zmm * MM}, B3[3] = {b.x * MM, -b.y * MM, zmm * MM};
            bool buckled = false;
            for (auto& J : S->joints) if (J.defIndex == (int)ji) buckled = J.buckled;
            if (j.rod && std::hypot(a.x - b.x, a.y - b.y) > 0.01) {   // its own guide rod: fixed to one end, pointing along the spring
                Vector3 pa((real_t)A3[0], (real_t)A3[1], (real_t)A3[2]), pb((real_t)B3[0], (real_t)B3[1], (real_t)B3[2]);
                Vector3 from = j.rodAt == 0 ? pa : pb, to = j.rodAt == 0 ? pb : pa, dir = (to - from).normalized();
                Color rc = j.rodColor.empty() ? Color(150 / 255.f, 156 / 255.f, 166 / 255.f) : hexColor(j.rodColor, Color(0.6f, 0.6f, 0.65f));
                auto rm = matOf(rc, 0.85f, 0.35f);
                cyl(from, from + dir * (real_t)(springRodLen(j) * MM), springRodDia(j) / 2 * MM, rm);
                cyl(from - dir * (real_t)std::max(0.0006, j.wire * MM), from, j.coilDia / 2 * 1.05 * MM, rm);   // the collar the spring sits on
            }
            size_t k = usedS++;
            MeshInstance3D* n = pooled(springNodes, k);
            if (springMeshes.size() <= k) { springMeshes.resize(k + 1); springKeys.resize(k + 1); }
            std::vector<float> key{(float)A3[0], (float)A3[1], (float)A3[2], (float)B3[0], (float)B3[1], (float)B3[2], buckled ? 1.f : 0.f};
            if (springKeys[k] != key || springMeshes[k].is_null()) {
                springKeys[k] = key;
                if (springMeshes[k].is_null()) springMeshes[k].instantiate();
                springMeshes[k]->clear_surfaces();
                addSurface(springMeshes[k], partmesh::coil(A3, B3, j.coilDia / 2 * MM, std::max(0.0002, j.wire / 2 * MM), std::max(2.0, j.turns)), 1.0);
                if (springMeshes[k]->get_surface_count() > 0) {
                    Color sc = buckled ? Color(235 / 255.f, 120 / 255.f, 90 / 255.f) : j.springColor.empty() ? Color(176 / 255.f, 190 / 255.f, 208 / 255.f) : hexColor(j.springColor, Color(0.7f, 0.75f, 0.8f));
                    Ref<StandardMaterial3D> sm = flatMaterial(sc, 0.8f, 0.35f);
                    sm->set_cull_mode(BaseMaterial3D::CULL_DISABLED);
                    springMeshes[k]->surface_set_material(0, sm);
                }
                n->set_mesh(springMeshes[k]);
            }
            n->set_visible(true);
        }
    }
    for (size_t i = usedS; i < springNodes.size(); i++) springNodes[i]->set_visible(false);

    // ---- smoke
    for (auto& p : puffs) ball(p.p, p.r, matOf(Color(215 / 255.f, 215 / 255.f, 220 / 255.f, (float)(std::clamp(p.life / p.life0, 0.0, 1.0) * 0.28)), 0, 1, 1));

    // ---- energy shots and the beam
    if (design.energy.on) {
        Color c = rgba(design.energy.color | 255u);
        auto core = matOf(Color(0.6f + c.r * 0.4f, 0.6f + c.g * 0.4f, 0.6f + c.b * 0.4f), 0, 1, 2), glow = matOf(Color(c.r, c.g, c.b, 0.45f), 0, 1, 2);
        for (auto& s : eshots) {
            Vector3 p((real_t)(s.p.x * MM), (real_t)(-s.p.y * MM), 0);
            if (design.energy.kind == "plasma") { ball(p, 0.012, core); ball(p, 0.026, glow); }
            else {
                double l = std::hypot(s.v.x, s.v.y);
                Vector3 back = p - Vector3((real_t)(s.v.x / l), (real_t)(-s.v.y / l), 0) * 0.05f;
                cyl(back, p, 0.003, core); cyl(back, p, 0.008, glow);
            }
        }
        if (beamT > 0) {
            V2 f = design.breech.face, m = design.breech.muzzle;
            double dx = m.x - f.x, dy = m.y - f.y, l = std::max(1e-9, std::hypot(dx, dy));
            Vector3 a((real_t)(m.x * MM), (real_t)(-m.y * MM), 0), b = a + Vector3((real_t)(dx / l), (real_t)(-dy / l), 0) * 3.0f;
            cyl(a, b, 0.0025, core); cyl(a, b, 0.007, glow); ball(a, 0.006, glow);
        }
    }

    // ---- percussion caps (0.10.2): each nipple, the cap on it, and the ramrod while it's in use
    if (br.on && br.hasFace && !design.energy.on) {
        int n = 1 + (int)br.more.size();
        for (int k = 0; k < n; k++) {
            const std::string& cid = k == 0 ? br.chamber : br.more[k - 1].chamber;
            const Cartridge& cc = k == 0 || !br.more[k - 1].ownCart ? br.cart : br.more[k - 1].cart;
            if (!(muzzle::isMuzzle(*S, k) || cc.capFired())) continue;
            if (design.bodyIndex(cid) < 0) continue;
            double zc = partZ(cid);
            V2 np = muzzle::nippleAt(design, k);
            V2 face = k == 0 ? br.face : br.more[k - 1].face, mz = k == 0 ? br.muzzle : br.more[k - 1].muzzle;
            double L = std::hypot(mz.x - face.x, mz.y - face.y);
            V2 u = L > 1e-6 ? V2{(mz.x - face.x) / L, (mz.y - face.y) / L} : V2{1, 0}, up{u.y, -u.x};
            if (up.y > 0) up = {-up.x, -up.y};
            Vector3 tip = W(cid, np, zc), base = W(cid, {np.x - up.x * 4, np.y - up.y * 4}, zc);
            Vector3 ax = (tip - base).normalized();
            const muzzle::CapSize& cap = muzzle::capFor(design);
            cyl(base, tip, (cap.dia / 2 - 0.35) * MM, matOf(Color(92 / 255.f, 96 / 255.f, 104 / 255.f), 0.7f, 0.45f));   // the nipple
            int ci = muzzle::capIndex(*S, k);
            if (ci < (int)S->capped.size() && S->capped[ci]) {   // a copper cap pressed on it (a musket cap with its skirt)
                Ref<StandardMaterial3D> cu = matOf(Color(184 / 255.f, 98 / 255.f, 52 / 255.f), 1.f, 0.35f);
                Vector3 c0 = tip - ax * (real_t)(2.6 * MM), c1 = tip + ax * (real_t)(0.5 * MM);
                cyl(c0, c1, (cap.dia / 2 + 0.25) * MM, cu);
                if (std::string(cap.id) == "musket") cyl(c0, c0 + ax * (real_t)(0.4 * MM), (cap.dia / 2 + 1.4) * MM, cu);
            }
        }
        int k = 0;
        double depth = muzzle::ramrod(*S, k);
        if (depth >= 0 && k < n) {   // the ramrod: down the bore from the muzzle and back out
            const std::string& cid = k == 0 ? br.chamber : br.more[k - 1].chamber;
            int ci = design.bodyIndex(cid);
            V2 face = k == 0 ? br.face : br.more[k - 1].face, mz = k == 0 ? br.muzzle : br.more[k - 1].muzzle;
            double L = std::hypot(mz.x - face.x, mz.y - face.y);
            if (ci >= 0 && L > 1) {
                V2 u{(mz.x - face.x) / L, (mz.y - face.y) / L};
                const auto& bb = design.bodies[ci].barrel;
                double bore = bb.muzzle() ? bb.bore : br.cart.bulletDia;
                double powder = S->design.breech.cart.caseLen;   // (the ball sits on the powder)
                double in = depth * std::max(0.0, L - powder - bore), rod = L + 90;
                V2 t{mz.x - u.x * in, mz.y - u.y * in}, e{t.x + u.x * rod, t.y + u.y * rod};
                double zc = partZ(cid);
                cyl(W(cid, t, zc), W(cid, e, zc), bore * 0.42 / 2 * MM, matOf(Color(150 / 255.f, 152 / 255.f, 158 / 255.f), 0.75f, 0.4f));
                cyl(W(cid, t, zc), W(cid, {t.x + u.x * 8, t.y + u.y * 8}, zc), bore * 0.86 / 2 * MM, matOf(Color(170 / 255.f, 160 / 255.f, 140 / 255.f), 0.75f, 0.4f));   // its tip
            }
        }
    }
    // ---- the muzzle flash: added light, not paint (at the muzzle of the chamber that fired last)
    std::string fc = br.chamber; V2 fm = br.muzzle; bool fh = br.hasMuzzle;
    if (br.on) {
        double last = S->chambers.empty() ? -1e9 : S->chambers[0].shotT;
        for (size_t k = 0; k < br.more.size() && k + 1 < S->chambers.size(); k++)
            if (S->chambers[k + 1].shotT > last) { last = S->chambers[k + 1].shotT; fc = br.more[k].chamber; fm = br.more[k].muzzle; fh = br.more[k].hasMuzzle; }
    }
    if (flashT > 0 && br.on && fh) {
        const double WU = 0.01;   // (the raylib build's world unit, in metres: its flash sizes are kept)
        Vector3 m = W(fc, fm, 0), ax = (W(fc, {fm.x + 1, fm.y}, 0) - m).normalized();
        if (design.energy.on) {
            Color c = rgba(design.energy.color | 255u);
            double k = flashT / 0.12;
            ball(m + ax * (real_t)(1.0 * WU), (1.6 * k + 0.5) * WU, matOf(Color(0.67f + c.r / 3, 0.67f + c.g / 3, 0.67f + c.b / 3, 0.9f), 0, 1, 2));
            ball(m + ax * (real_t)(2.2 * WU), (2.8 * k + 0.6) * WU, matOf(Color(c.r, c.g, c.b, 0.43f), 0, 1, 2));
            ball(m + ax * (real_t)(2.2 * WU), (5.5 * k + 1.2) * WU, matOf(Color(c.r, c.g, c.b, 0.14f), 0, 1, 2));
        } else {
            double k = std::min(1.0, flashT / 0.08);
            double e = std::clamp(std::sqrt(std::max(1.0, br.cart.energy()) / 500.0), 0.7, 2.2);
            unsigned seed = (unsigned)S->shots * 2654435761u;
            double spin = (double)((seed >> 8) % 1000) / 1000.0 * 6.2832;
            Vector3 p1 = ax.cross(Vector3(0, 0, 1)).normalized(), p2 = ax.cross(p1);
            ball(m + ax * (real_t)(1.2 * e * WU), (1.3 * k + 0.4) * e * WU, matOf(Color(1, 0.94f, 0.78f), 0, 1, 2));
            {   // the flame cone
                Vector3 tip = m + ax * (real_t)((7 * k + 1.5) * e * WU);
                Vector3 axl = tip - m;
                Basis F = frameX(axl);
                MeshInstance3D* n = pooled(pinNodes, usedP++);
                Ref<ArrayMesh>& cone = coneMesh;
                if (cone.is_null()) { partmesh::Tris t; cylTris(t, Vector3(), Vector3(1, 0, 0), 1, 0.12, 12); cone.instantiate(); addSurface(cone, t, 1.0); }
                n->set_mesh(cone);
                n->set_material_override(matOf(Color(1, 0.67f, 0.27f, 0.75f), 0, 1, 2));
                double r = (1.3 * k + 0.3) * e * WU;
                n->set_transform(Transform3D(Basis(F.get_column(0) * axl.length(), F.get_column(1) * (real_t)r, F.get_column(2) * (real_t)r), m));
                n->set_visible(true);
            }
            for (int q = 0; q < 4; q++) {   // petals of fire round it, at a new angle each shot
                double a = spin + q * 1.5708;
                Vector3 side = p1 * (real_t)std::cos(a) + p2 * (real_t)std::sin(a);
                Vector3 tip = m + (ax * 0.8f + side * 0.6f) * (real_t)((3.6 * k + 0.6) * e * WU);
                cyl(m + ax * (real_t)(0.5 * e * WU), tip, (0.45 * k * e + 0.1) * WU * 0.6, matOf(Color(1, 0.55f, 0.2f, 0.6f), 0, 1, 2));
            }
            const double rs[5] = {2.0, 3.0, 4.2, 5.4, 6.8};   // (layers of halo, each fainter, so it fades softly)
            const float as[5] = {48 / 255.f, 30 / 255.f, 20 / 255.f, 13 / 255.f, 8 / 255.f};
            for (int q = 0; q < 5; q++) ball(m + ax * (real_t)(2.5 * e * WU), (rs[q] * k + 0.3 * (q + 1)) * e * WU, matOf(Color(1, (130 - q * 8) / 255.f, 40 / 255.f, as[q]), 0, 1, 2));
        }
        if (flash) { flash->set_position(m + ax * 0.02f); flash->set_param(Light3D::PARAM_ENERGY, (float)(6 * std::min(1.0, flashT / 0.06))); }
    } else if (flash) flash->set_param(Light3D::PARAM_ENERGY, 0);
    for (size_t i = usedP; i < pinNodes.size(); i++) pinNodes[i]->set_visible(false);
}

}  // namespace polygun
