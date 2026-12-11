// PolyGun on Godot: engravings and ammo counters on the parts (app/engrave.cpp's drawMarks and counterOn): lines as
// thin strips lying a hair above the surface, in each part's own frame (mm), so they ride along with it. Engravings are
// built once with the gun; a counter's picture is rebuilt when what it shows changes.
#include "bench.hpp"
#include "common.hpp"

#include <godot_cpp/variant/packed_color_array.hpp>
#include <godot_cpp/variant/packed_vector3_array.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include "heat.hpp"

#include <algorithm>
#include <cmath>

using namespace godot;

namespace polygun {

namespace {
Vector3 localOf(const BodyDef& d, V2 c, P3d p) { return Vector3((real_t)(p.x - c.x), (real_t)(-(p.y - c.y)), (real_t)(p.z - d.z)); }
P3d pAdd(P3d a, P3d b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
P3d pMul(P3d a, double k) { return {a.x * k, a.y * k, a.z * k}; }
P3d pCross(P3d a, P3d b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
P3d flipY(P3d v) { return {v.x, -v.y, v.z}; }
Color cc(unsigned v) { return Color((v >> 24 & 255) / 255.f, (v >> 16 & 255) / 255.f, (v >> 8 & 255) / 255.f, 1); }
}  // namespace

void PolyGunBench::Strips::quad(Vector3 a, Vector3 b, Vector3 c, Vector3 d, Color col) {
    for (const Vector3& p : {a, b, c, a, c, d}) { v.push_back(p); this->c.push_back(col); }
}
// a mark's line as a strip on the surface (both sides drawn: the material doesn't cull)
void PolyGunBench::Strips::line(const BodyDef& d, V2 c, const std::vector<MarkPt>& l, double width, Color col) {
    for (size_t q = 0; q + 1 < l.size(); q++) {
        Vector3 a = localOf(d, c, l[q].p), b = localOf(d, c, l[q + 1].p);
        Vector3 n = Vector3((real_t)l[q].n.x, (real_t)-l[q].n.y, (real_t)l[q].n.z).normalized();
        Vector3 dir = b - a;
        if (dir.length() < 1e-6f) continue;
        Vector3 side = n.cross(dir).normalized() * (real_t)(width / 2), lift = n * 0.08f;
        quad(a + side + lift, b + side + lift, b - side + lift, a - side + lift, col);
    }
}
Ref<ArrayMesh> PolyGunBench::Strips::mesh(Ref<StandardMaterial3D> mat) const {
    if (v.size() < 3) return Ref<ArrayMesh>();
    Array arr;
    arr.resize(Mesh::ARRAY_MAX);
    arr[Mesh::ARRAY_VERTEX] = v;
    arr[Mesh::ARRAY_COLOR] = c;
    Ref<ArrayMesh> m;
    m.instantiate();
    m->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arr);
    m->surface_set_material(0, mat);
    return m;
}
Ref<StandardMaterial3D> PolyGunBench::markMaterial() {
    if (markMat.is_null()) {
        markMat.instantiate();
        markMat->set_shading_mode(BaseMaterial3D::SHADING_MODE_UNSHADED);
        markMat->set_flag(BaseMaterial3D::FLAG_ALBEDO_FROM_VERTEX_COLOR, true);
        markMat->set_flag(BaseMaterial3D::FLAG_SRGB_VERTEX_COLOR, true);
        markMat->set_cull_mode(BaseMaterial3D::CULL_DISABLED);
    }
    return markMat;
}
void PolyGunBench::addMarks(Strips& s, const BodyDef& d) {
    if (d.marks.empty()) return;
    V2 c = centroidOf(d);
    for (auto& m : d.marks)
        for (auto& l : markLines(m)) s.line(d, c, l, m.width, hexColor(m.color, Color(0.1f, 0.1f, 0.1f)));
}

// what a counter shows: an energy weapon's charge, else the seated magazine and what's chambered; full: the battery, the
// cylinder, or the magazine and the chamber
int PolyGunBench::counterValue() const {
    if (design.energy.on) return (int)std::ceil(std::max(0.0, E.charge) - 1e-6);
    if (!S) return 0;
    auto& s = const_cast<sim::Sim&>(*S);
    const sim::Body* m = sim::seatedMag(s);
    return (m ? m->rounds : 0) + sim::chamberedCount(s);
}
int PolyGunBench::counterFull() const {
    if (design.energy.on) return design.energy.kind == "rail" ? heat::rail(design).shots : design.energy.shots;
    auto& s = const_cast<sim::Sim&>(*S);
    if (S && sim::hasCylinder(s)) return (int)S->cyl.size();
    int cap = 0;
    if (S) if (const sim::Body* m = sim::seatedMag(s); m && m->d) cap = m->d->magCap;
    if (cap <= 0) for (auto& b : design.bodies) if (b.magazine) cap = std::max(cap, b.magCap);
    return std::max(1, cap + (design.breech.on ? 1 : 0));
}
// one counter part showing value of full (empty strips: nothing, as when a low counter flashes off)
void PolyGunBench::counterStrips(Strips& s, const BodyDef& d, int value, int full, double heatV, bool flashOff) {
    const auto& L = d.cnt;
    double frac = std::clamp((double)value / full, 0.0, 1.0);
    bool heatShow = L.show == "heat";
    if (heatShow) frac = design.energy.on ? std::clamp(heatV / 100.0, 0.0, 1.0) : std::clamp((heatV - heat::AMBIENT) / (heat::RUINED - heat::AMBIENT), 0.0, 1.0);
    std::string txt;
    auto pad = [&](int v) { std::string t = std::to_string(v); while ((int)t.size() < L.digits) t = "0" + t; return t; };
    if (heatShow) txt = pad((int)std::lround(heatV)) + (design.energy.on ? "%" : "C");
    else if (L.show == "both") txt = pad(value) + "/" + std::to_string(full);
    else if (L.show == "percent") txt = pad((int)std::lround(frac * 100)) + "%";
    else txt = pad(value);
    bool gauge = L.show == "bar" || L.show == "battery";
    unsigned colv = d.counterColor;
    bool low = L.lowAt > 0 && (heatShow ? frac * 100 >= 100 - L.lowAt : frac * 100 <= L.lowAt);
    if (low) colv = L.lowColor;
    if (low && L.flash && flashOff) return;
    Color col = cc(colv);
    double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
    for (auto& q : d.pts) { x0 = std::min(x0, q.x); x1 = std::max(x1, q.x); y0 = std::min(y0, q.y); y1 = std::max(y1, q.y); }
    double xm = (x0 + x1) / 2, ym = (y0 + y1) / 2, zn = d.z + d.thick / 2, zf = d.z - d.thick / 2;
    struct Face { P3d o, n, r; double w, h; };
    std::vector<Face> faces;
    auto add = [&](const std::string& f) {
        if (f == "near") faces.push_back({{xm, ym, zn}, {0, 0, 1}, {1, 0, 0}, x1 - x0, y1 - y0});
        else if (f == "far") faces.push_back({{xm, ym, zf}, {0, 0, -1}, {-1, 0, 0}, x1 - x0, y1 - y0});
        else if (f == "top") faces.push_back({{xm, y0, d.z}, {0, -1, 0}, {1, 0, 0}, x1 - x0, d.thick});
        else if (f == "bottom") faces.push_back({{xm, y1, d.z}, {0, 1, 0}, {1, 0, 0}, x1 - x0, d.thick});
        else if (f == "back") faces.push_back({{x0, ym, d.z}, {-1, 0, 0}, {0, 0, 1}, d.thick, y1 - y0});
        else if (f == "front") faces.push_back({{x1, ym, d.z}, {1, 0, 0}, {0, 0, -1}, d.thick, y1 - y0});
    };
    if (L.face == "sides" || L.face.empty()) { add("near"); add("far"); } else add(L.face);
    V2 c = centroidOf(d);
    auto lines = [&](const MarkDef& m, Color k) { for (auto& l : markLines(m)) s.line(d, c, l, m.width, k); };
    for (auto& f : faces) {
        P3d up0 = flipY(pCross(flipY(f.n), flipY(f.r)));
        double t = L.turn * PI_ / 180;
        P3d r = pAdd(pMul(f.r, std::cos(t)), pMul(up0, std::sin(t)));
        P3d up = flipY(pCross(flipY(f.n), flipY(r)));
        double W = f.w, H = f.h;
        if (L.turn == 90 || L.turn == 270) std::swap(W, H);
        P3d o = pAdd(f.o, pAdd(pMul(r, L.dx), pMul(up, L.dy)));
        if (L.panel) {   // a backing screen, a hair above the face and under the digits
            Vector3 nl = Vector3((real_t)f.n.x, (real_t)-f.n.y, (real_t)f.n.z).normalized() * 0.04f;
            auto at = [&](double a, double b) { return localOf(d, c, pAdd(o, pAdd(pMul(r, a), pMul(up, b)))) + nl; };
            double w = W * 0.94, h = H * 0.9;
            s.quad(at(-w / 2, -h / 2), at(w / 2, -h / 2), at(w / 2, h / 2), at(-w / 2, h / 2), cc(L.panelColor));
        }
        bool labelled = !L.label.empty();
        double mainH = labelled ? H * 0.58 : H;
        P3d mainO = labelled ? pAdd(o, pMul(up, -H * 0.17)) : o;
        if (labelled) {
            double lh = std::min(H * 0.22, L.size > 0 ? L.size * 0.6 : 1e9), lw = 0;
            strokeText(L.label, lh, &lw);
            if (lw > W * 0.85) lh *= W * 0.85 / std::max(1e-6, lw);
            MarkDef m; m.text = L.label; m.size = lh; m.width = std::max(0.2, lh * 0.14) * L.weight;
            m.pts = {pAdd(o, pMul(up, H * 0.31))}; m.n = {f.n}; m.right = r;
            lines(m, col);
        }
        if (gauge) {   // a bar, or a battery: an outline, a nub at its end, cells that empty as it runs down
            bool batt = L.show == "battery";
            double bw = W * (batt ? 0.76 : 0.84), bh = std::min(mainH * 0.62, bw * (batt ? 0.42 : 0.3));
            if (L.size > 0) bh = std::min(bh, L.size);
            double lw = std::max(0.25, bh * 0.09) * L.weight;
            P3d bo = pAdd(mainO, pMul(r, batt ? -W * 0.03 : 0));
            auto pt = [&](double a, double b) { return pAdd(bo, pAdd(pMul(r, a), pMul(up, b))); };
            auto line = [&](std::vector<P3d> ps, double width) {
                MarkDef m; m.pts = ps; m.n.assign(ps.size(), f.n); m.width = width;
                lines(m, col);
            };
            line({pt(-bw / 2, -bh / 2), pt(bw / 2, -bh / 2), pt(bw / 2, bh / 2), pt(-bw / 2, bh / 2), pt(-bw / 2, -bh / 2)}, lw);
            if (batt) {
                double nw = bh * 0.14, nh = bh * 0.42;
                line({pt(bw / 2 + lw / 2 + nw / 2, -nh / 2), pt(bw / 2 + lw / 2 + nw / 2, nh / 2)}, nw);
            }
            double iw = bw - lw * 3, ih = bh - lw * 3;
            if (iw > 0 && ih > 0) {
                if (batt) {
                    int n = std::max(2, L.barCells), lit = (int)std::ceil(frac * n - 1e-9);
                    double gap = lw * 0.8, cw = (iw - gap * (n - 1)) / n;
                    if (cw > 0)
                        for (int k = 0; k < lit; k++) { double a = -iw / 2 + k * (cw + gap); line({pt(a, 0), pt(a + cw, 0)}, ih); }
                } else if (frac > 0) line({pt(-iw / 2, 0), pt(-iw / 2 + iw * frac, 0)}, ih);
            }
            continue;
        }
        double h = L.size > 0 ? L.size : mainH * 0.62, w = 0;
        strokeText(txt, h, &w);
        if (L.size <= 0 && w > W * 0.85) h *= W * 0.85 / std::max(1e-6, w);
        MarkDef m;
        m.text = txt; m.size = h; m.width = std::max(0.25, h * 0.14) * L.weight;
        m.pts = {mainO}; m.n = {f.n}; m.right = r;
        lines(m, col);
    }
}
// each counter part's picture, rebuilt when what it shows changes (value, full, heat to the degree, the flash)
Ref<ArrayMesh> PolyGunBench::counterMesh(int t) {
    const BodyDef& d = design.bodies[t];
    int value = std::max(0, counterValue()), full = std::max(1, counterFull());
    double heatV = design.energy.on ? eHeat.heat : (S ? S->barrelC : heat::AMBIENT);
    bool flashOff = std::fmod(clock, 0.6) >= 0.3;
    long long key = ((long long)value * 100003 + full) * 4099 + (long long)std::lround(heatV) * 2 + (flashOff ? 1 : 0);
    auto& ce = counterCache[t];
    if (ce.first == key && ce.second.is_valid()) return ce.second;
    Strips s;
    counterStrips(s, d, value, full, heatV, flashOff);
    ce.first = key;
    ce.second = s.mesh(markMaterial());
    return ce.second;
}

}  // namespace polygun
