// PolyGun - a part's display solid without any graphics library. A line-for-line port of the raylib build's
// extrude/latheMesh/depthMesh/freeMesh (app/gfx.cpp) and partBase/partCutters/partFinish (app/render.cpp), working in
// millimetres instead of world units (0.1 m/mm) and into plain arrays instead of raylib meshes.
#include "partmesh.hpp"
#include "carve.hpp"
#include "csg.hpp"
#include "muzzle.hpp"
#include "solver.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace partmesh {
namespace {
const double PI_ = 3.14159265358979323846;

struct P3 { double x, y, z; };
P3 operator+(P3 a, P3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
P3 operator-(P3 a, P3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
P3 operator*(P3 a, double s) { return {a.x * s, a.y * s, a.z * s}; }
double dot(P3 a, P3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
P3 cross(P3 a, P3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
P3 unit(P3 a) { double l = std::sqrt(dot(a, a)); return l > 1e-12 ? a * (1 / l) : P3{0, 0, 0}; }

void put(Tris& t, P3 p, P3 n) {
    t.v.insert(t.v.end(), {(float)p.x, (float)p.y, (float)p.z});
    t.n.insert(t.n.end(), {(float)n.x, (float)n.y, (float)n.z});
    t.uv.insert(t.uv.end(), {0.f, 0.f});
}

bool pointInTri(V2 p, V2 a, V2 b, V2 c) {
    auto s = [](V2 p1, V2 p2, V2 p3) { return (p1.x - p3.x) * (p2.y - p3.y) - (p2.x - p3.x) * (p1.y - p3.y); };
    double d1 = s(p, a, b), d2 = s(p, b, c), d3 = s(p, c, a);
    bool neg = d1 < 0 || d2 < 0 || d3 < 0, pos = d1 > 0 || d2 > 0 || d3 > 0;
    return !(neg && pos);
}
std::vector<int> triangulate(const std::vector<V2>& p) {   // ear clipping; p counter-clockwise
    std::vector<int> idx(p.size()), out;
    for (size_t i = 0; i < p.size(); i++) idx[i] = (int)i;
    int guard = 0;
    while (idx.size() > 3 && guard++ < 5000) {
        bool cut = false;
        for (size_t i = 0; i < idx.size(); i++) {
            int i0 = idx[(i + idx.size() - 1) % idx.size()], i1 = idx[i], i2 = idx[(i + 1) % idx.size()];
            V2 a = p[i0], b = p[i1], c = p[i2];
            double cr = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
            if (cr <= 1e-12) continue;
            bool inside = false;
            for (int k : idx) {
                if (k == i0 || k == i1 || k == i2) continue;
                if (pointInTri(p[k], a, b, c)) { inside = true; break; }
            }
            if (inside) continue;
            out.insert(out.end(), {i0, i1, i2});
            idx.erase(idx.begin() + i);
            cut = true;
            break;
        }
        if (!cut) break;
    }
    if (idx.size() == 3) out.insert(out.end(), {idx[0], idx[1], idx[2]});
    else for (size_t i = 1; i + 1 < idx.size(); i++) out.insert(out.end(), {idx[0], idx[i], idx[i + 1]});
    return out;
}

// The outline (local mm, y down) extruded into a prism centred on z = 0, its edges rounded by roundMM
Tris extrude(const std::vector<V2>& localMM, double depth, double roundMM) {
    Tris m;
    std::vector<V2> q;
    for (auto& p : localMM) q.push_back({p.x, -p.y});
    if (q.size() < 3) return m;
    if (sim::polyArea(q) < 0) std::reverse(q.begin(), q.end());
    auto tri = triangulate(q);
    int n = (int)q.size();
    double h = depth / 2;
    std::vector<V2> en(n);
    double perim = 0;
    for (int i = 0; i < n; i++) {
        V2 a = q[i], b = q[(i + 1) % n];
        double dx = b.x - a.x, dy = b.y - a.y, l = std::sqrt(dx * dx + dy * dy);
        en[i] = l > 0 ? V2{dy / l, -dx / l} : V2{0, 0};
        perim += l;
    }
    double r = std::max(0.0, roundMM);
    if (r > 0) r = std::min({r, h * 0.95, 0.4 * 2 * std::fabs(sim::polyArea(q)) / std::max(perim, 1e-9)});
    int steps = r > 1e-3 ? 5 : 0;
    std::vector<V2> mit(n);
    for (int i = 0; i < n; i++) {
        V2 a = en[(i + n - 1) % n], b = en[i];
        double d = 1 + a.x * b.x + a.y * b.y;
        V2 mm = d > 1e-6 ? V2{(a.x + b.x) / d, (a.y + b.y) / d} : b;
        double l = std::sqrt(mm.x * mm.x + mm.y * mm.y);
        if (l > 2.5) mm = {mm.x / l * 2.5, mm.y / l * 2.5};
        mit[i] = mm;
    }
    auto insetRing = [&](double d) {
        std::vector<V2> o(n);
        for (int i = 0; i < n; i++) o[i] = {q[i].x - mit[i].x * d, q[i].y - mit[i].y * d};
        if (d <= 0) return o;
        for (int pass = 0; pass < 8; pass++) {
            bool any = false;
            for (int i = 0; i < n; i++) {
                int j = (i + 1) % n;
                double ox = q[j].x - q[i].x, oy = q[j].y - q[i].y, nx = o[j].x - o[i].x, ny = o[j].y - o[i].y;
                if (ox * nx + oy * ny < 0) { V2 c{(o[i].x + o[j].x) / 2, (o[i].y + o[j].y) / 2}; o[i] = o[j] = c; any = true; }
            }
            if (!any) break;
        }
        return o;
    };
    std::vector<std::vector<V2>> rings;
    if (steps == 0) rings.push_back(q);
    else for (int st = 0; st <= steps; st++) rings.push_back(insetRing(r * (1 - std::cos((PI_ / 2) * st / steps))));
    for (size_t t = 0; t < tri.size(); t += 3) {
        for (int s = 0; s < 3; s++) { V2 p = rings.back()[tri[t + s]]; put(m, {p.x, p.y, h}, {0, 0, 1}); }
        for (int s = 2; s >= 0; s--) { V2 p = rings.back()[tri[t + s]]; put(m, {p.x, p.y, -h}, {0, 0, -1}); }
    }
    auto vn = [&](int edge, int vert) {
        int other = vert == edge ? (edge + n - 1) % n : (edge + 1) % n;
        V2 e = en[edge], o = en[other];
        if (e.x * o.x + e.y * o.y < std::cos(25 * PI_ / 180)) return e;
        double sx = e.x + o.x, sy = e.y + o.y, l = std::sqrt(sx * sx + sy * sy);
        return l > 0 ? V2{sx / l, sy / l} : e;
    };
    double hw = h - r;
    for (int i = 0; i < n; i++) {
        int j = (i + 1) % n;
        V2 a = q[i], b = q[j], na = vn(i, i), nb = vn(i, j);
        P3 NA{na.x, na.y, 0}, NB{nb.x, nb.y, 0};
        put(m, {a.x, a.y, -hw}, NA); put(m, {b.x, b.y, -hw}, NB); put(m, {b.x, b.y, hw}, NB);
        put(m, {a.x, a.y, -hw}, NA); put(m, {b.x, b.y, hw}, NB); put(m, {a.x, a.y, hw}, NA);
    }
    for (int side = -1; side <= 1; side += 2)
        for (int st = 0; st < steps; st++) {
            double t0 = (PI_ / 2) * st / steps, t1 = (PI_ / 2) * (st + 1) / steps;
            for (int i = 0; i < n; i++) {
                int j = (i + 1) % n;
                V2 na = vn(i, i), nb = vn(i, j);
                V2 a0 = rings[st][i], b0 = rings[st][j], a1 = rings[st + 1][i], b1 = rings[st + 1][j];
                double z0 = side * (hw + r * std::sin(t0)), z1 = side * (hw + r * std::sin(t1));
                double c0 = std::cos(t0), s0 = side * std::sin(t0), c1 = std::cos(t1), s1 = side * std::sin(t1);
                struct V { P3 p, n; };
                V A0{{a0.x, a0.y, z0}, {na.x * c0, na.y * c0, s0}}, B0{{b0.x, b0.y, z0}, {nb.x * c0, nb.y * c0, s0}};
                V A1{{a1.x, a1.y, z1}, {na.x * c1, na.y * c1, s1}}, B1{{b1.x, b1.y, z1}, {nb.x * c1, nb.y * c1, s1}};
                auto e = [&](const V& v) { put(m, v.p, v.n); };
                if (side > 0) { e(A0); e(B0); e(B1); e(A0); e(B1); e(A1); }
                else { e(A0); e(B1); e(B0); e(A0); e(A1); e(B1); }
            }
        }
    return m;
}

// A part turned on a lathe (see app/gfx.cpp latheMesh): st = (along, radius) mm; axis through o (mesh frame, y down)
Tris lathePart(const std::vector<V2>& st, V2 o, V2 dir, const std::vector<V2>& S, const std::vector<char>& smooth) {
    Tris m;
    P3 D{dir.x, -dir.y, 0}, UP{dir.y, dir.x, 0}, Z{0, 0, 1};
    auto at = [&](double u, double r, V2 s) {
        double ax = o.x + dir.x * u, ay = o.y + dir.y * u;
        return P3{ax, -ay, 0} + UP * (r * s.x) + Z * (r * s.y);
    };
    auto tri = [&](P3 a, P3 b, P3 c, P3 na, P3 nb, P3 nc) {
        P3 g = cross(b - a, c - a);
        if (dot(g, g) < 1e-12) return;
        if (dot(g, na + nb + nc) < 0) { std::swap(b, c); std::swap(nb, nc); }
        put(m, a, na); put(m, b, nb); put(m, c, nc);
    };
    size_t n = S.size();
    if (n < 3 || st.size() < 2) return m;
    std::vector<V2> en(n), vn(n);
    for (size_t j = 0; j < n; j++) {
        V2 a = S[j], c = S[(j + 1) % n];
        double ex = c.x - a.x, ey = c.y - a.y, l = std::hypot(ex, ey);
        en[j] = l > 0 ? V2{ey / l, -ex / l} : V2{0, 0};
    }
    for (size_t j = 0; j < n; j++) {
        V2 a = en[(j + n - 1) % n], c = en[j];
        double x = a.x + c.x, y = a.y + c.y, l = std::hypot(x, y);
        vn[j] = l > 0 ? V2{x / l, y / l} : c;
    }
    auto normal = [&](V2 n2, V2 s, double slope) { return unit(UP * n2.x + Z * n2.y - D * (slope * (n2.x * s.x + n2.y * s.y))); };
    for (size_t i = 0; i + 1 < st.size(); i++) {
        double u0 = st[i].x, r0 = st[i].y, u1 = st[i + 1].x, r1 = st[i + 1].y, du = u1 - u0, dr = r1 - r0;
        if (r0 < 1e-6 && r1 < 1e-6) continue;
        if (std::fabs(du) < 1e-9) {
            P3 f = dr > 0 ? D * -1 : D;
            for (size_t j = 0; j < n; j++) {
                V2 a = S[j], c = S[(j + 1) % n];
                tri(at(u0, r0, a), at(u1, r1, a), at(u1, r1, c), f, f, f);
                tri(at(u0, r0, a), at(u1, r1, c), at(u0, r0, c), f, f, f);
            }
            continue;
        }
        double slope = dr / du;
        for (size_t j = 0; j < n; j++) {
            size_t k = (j + 1) % n;
            V2 a = S[j], c = S[k];
            bool sm = smooth[j] && smooth[k];
            P3 na = normal(sm ? vn[j] : en[j], a, slope), nc = normal(sm ? vn[k] : en[j], c, slope);
            tri(at(u0, r0, a), at(u1, r1, a), at(u1, r1, c), na, na, nc);
            tri(at(u0, r0, a), at(u1, r1, c), at(u0, r0, c), na, nc, nc);
        }
    }
    for (int end = 0; end < 2; end++) {
        const V2& e = end == 0 ? st.front() : st.back();
        if (e.y < 1e-6) continue;
        P3 cn = end == 0 ? D * -1 : D, ctr = at(e.x, 0, {0, 0});
        for (size_t j = 0; j < n; j++) tri(ctr, at(e.x, e.y, S[j]), at(e.x, e.y, S[(j + 1) % n]), cn, cn, cn);
    }
    return m;
}

// corners and triangles (design mm, y down) as a flat-shaded solid in the mesh frame
Tris fromTris(const std::vector<P3d>& v, const std::vector<int>& tri, V2 c, double z) {
    Tris m;
    auto at = [&](int i) { return P3{v[i].x - c.x, -(v[i].y - c.y), v[i].z - z}; };
    for (size_t t = 0; t + 2 < tri.size(); t += 3) {
        P3 a = at(tri[t]), b = at(tri[t + 2]), cc = at(tri[t + 1]);   // (y up mirrors it: the order turns round)
        P3 n = unit(cross(b - a, cc - a));
        put(m, a, n); put(m, b, n); put(m, cc, n);
    }
    return m;
}

struct CylGeo { bool ok = false; int part = -1, n = 6; V2 foot, u, face; double r = 0, len = 0; };
CylGeo cylGeo(const Design& D) {
    CylGeo g;
    const BreechDef& br = D.breech;
    if (!br.on || !br.cylinder.on || !br.hasFace) return g;
    g.part = D.bodyIndex(br.chamber);
    if (g.part < 0) return g;
    BodyDef d = D.bodies[g.part];
    carve::RoundAxis ax = carve::roundAxis(d);
    g.u = ax.dir;
    double t = (br.face.x - ax.o.x) * g.u.x + (br.face.y - ax.o.y) * g.u.y;
    g.foot = {ax.o.x + g.u.x * t, ax.o.y + g.u.y * t};
    g.r = std::hypot(br.face.x - g.foot.x, br.face.y - g.foot.y);
    double lo = 1e9, hi = -1e9;
    for (auto& p : d.pts) { double s = (p.x - g.foot.x) * g.u.x + (p.y - g.foot.y) * g.u.y; lo = std::min(lo, s); hi = std::max(hi, s); }
    g.len = std::max(1.0, hi - std::max(0.0, lo));
    g.face = br.face;
    g.n = std::clamp(br.cylinder.chambers, 2, 12);
    g.ok = g.r > 1;
    return g;
}

Tris partBase(BodyDef& d, V2 c) {
    std::vector<V2> local;
    for (auto& p : outlineOf(d)) local.push_back({p.x - c.x, p.y - c.y});
    if (d.round && !meshShaped(d)) {
        carve::syncRound(d);
        carve::RoundAxis ax = carve::roundAxis(d);
        std::vector<char> sm;
        std::vector<V2> S = carve::roundShape(d, 48, &sm);
        return lathePart(carve::roundProfile(d, ax), {ax.o.x - c.x, ax.o.y - c.y}, ax.dir, S, sm);
    }
    if (meshShaped(d)) {
        std::vector<int> tri;
        meshTriangles(d.mesh, tri);
        std::vector<P3d> v(d.mesh.v.begin(), d.mesh.v.end());
        return fromTris(v, tri, c, d.z);
    }
    if (depthShaped(d)) {
        std::vector<P3d> v; std::vector<int> tri;
        depthTriangles(d, v, tri);
        return fromTris(v, tri, c, d.z);
    }
    return extrude(local, std::max(1.0, d.thick), d.smooth * std::max(1.0, d.thick) / 2);
}

std::vector<std::vector<csg::Poly>> partCutters(const Design& D, const BodyDef& d, V2 c) {
    std::vector<CarveDef> cuts = d.carves;
    V2 rear, muz;
    if (barrelEnds(d, rear, muz)) {
        const Cartridge& ct = d.barrel.cart;
        double L = std::hypot(muz.x - rear.x, muz.y - rear.y);
        double most = 1e9, mostBore = 1e9;
        if (d.round) {
            carve::RoundAxis rx = carve::roundAxis(d);
            double rmin = rx.R;
            for (auto& p : outlineOf(d)) { double v = std::fabs(rx.dir.x * (p.y - rx.o.y) - rx.dir.y * (p.x - rx.o.x)); if (v > 0.5) rmin = std::min(rmin, v); }
            most = std::max(0.5, 2 * rx.R - 1.0); mostBore = std::max(0.5, 2 * rmin - 1.0);
        }
        V2 u{(muz.x - rear.x) / L, (muz.y - rear.y) / L};
        if (d.barrel.muzzle()) {
            V2 face, m2;
            muzzle::boreEnds(d, face, m2);
            CarveDef bo; bo.shape = "circle"; bo.at = muz; bo.atZ = 0; bo.dx = -u.x; bo.dy = -u.y; bo.dz = 0;
            bo.w = bo.h = std::min(mostBore, d.barrel.bore); bo.depth = std::max(1.0, std::hypot(muz.x - face.x, muz.y - face.y));
            cuts.push_back(bo);
        } else {
            CarveDef ch; ch.shape = "circle"; ch.at = rear; ch.atZ = 0; ch.dx = u.x; ch.dy = u.y; ch.dz = 0;
            ch.w = ch.h = std::min(most, std::max(ct.baseDia, ct.shoulderDia) + 0.4); ch.depth = ct.caseLen;
            cuts.push_back(ch);
            CarveDef bo = ch; bo.at = muz; bo.dx = -u.x; bo.dy = -u.y; bo.w = bo.h = std::min(mostBore, ct.bulletDia); bo.depth = std::max(1.0, L - ct.caseLen + 0.5);
            cuts.push_back(bo);
        }
    }
    {
        const BreechDef& br = D.breech;
        CylGeo g = cylGeo(D);
        if (g.ok && d.id == br.chamber) {
            const Cartridge& ct = br.cart;
            V2 n0{g.face.x - g.foot.x, g.face.y - g.foot.y};
            for (int k = 0; k < g.n; k++) {
                double th = k * 2 * PI_ / g.n;
                CarveDef ch; ch.shape = "circle";
                ch.at = {g.foot.x + n0.x * std::cos(th) - g.u.x * 0.5, g.foot.y + n0.y * std::cos(th) - g.u.y * 0.5};
                ch.atZ = g.r * std::sin(th);
                ch.dx = g.u.x; ch.dy = g.u.y; ch.dz = 0;
                ch.w = ch.h = std::max(ct.baseDia, ct.shoulderDia) + 0.4; ch.depth = g.len + 1;
                cuts.push_back(ch);
            }
        }
    }
    std::vector<std::vector<csg::Poly>> cut;
    if (carve::hollowOn(d)) {
        double z0, z1;
        carve::hollowDepth(d, z0, z1);
        for (auto& pc : carve::hollowPieces(d)) {
            size_t n = pc.size();
            std::vector<csg::P3> lo, hi;
            for (auto& p : pc) { lo.push_back({p.x - c.x, -(p.y - c.y), z0 - d.z}); hi.push_back({p.x - c.x, -(p.y - c.y), z1 - d.z}); }
            csg::P3 mid{0, 0, 0};
            for (auto& v : lo) { mid.x += v.x / n; mid.y += v.y / n; }
            mid.z = (z0 + z1) / 2 - d.z;
            std::vector<csg::Poly> ps;
            auto face = [&](std::vector<csg::P3> vs) {
                csg::P3 nn{0, 0, 0}, cen{0, 0, 0};
                for (size_t i = 0; i < vs.size(); i++) {
                    const csg::P3 &a = vs[i], &b = vs[(i + 1) % vs.size()];
                    nn.x += (a.y - b.y) * (a.z + b.z); nn.y += (a.z - b.z) * (a.x + b.x); nn.z += (a.x - b.x) * (a.y + b.y);
                    cen.x += a.x / vs.size(); cen.y += a.y / vs.size(); cen.z += a.z / vs.size();
                }
                if (nn.x * (cen.x - mid.x) + nn.y * (cen.y - mid.y) + nn.z * (cen.z - mid.z) < 0) { std::reverse(vs.begin(), vs.end()); nn = {-nn.x, -nn.y, -nn.z}; }
                double l = std::sqrt(nn.x * nn.x + nn.y * nn.y + nn.z * nn.z);
                if (l < 1e-12) return;
                std::vector<csg::Vert> vv;
                for (auto& v : vs) vv.push_back({v, {nn.x / l, nn.y / l, nn.z / l}});
                ps.push_back(csg::makePoly(vv));
            };
            face(lo); face(hi);
            for (size_t i = 0; i < n; i++) face({lo[i], lo[(i + 1) % n], hi[(i + 1) % n], hi[i]});
            cut.push_back(ps);
        }
    }
    for (auto& cv : cuts) {
        std::vector<csg::Poly> ps;
        for (auto& q : carve::cutPolys(cv, d)) {
            std::vector<csg::Vert> vs;
            for (auto it = q.v.rbegin(); it != q.v.rend(); ++it)
                vs.push_back({{it->p.x - c.x, -(it->p.y - c.y), it->p.z - d.z}, {it->n.x, -it->n.y, it->n.z}});
            ps.push_back(csg::makePoly(vs));
        }
        cut.push_back(ps);
    }
    return cut;
}

Tris carveTris(const Tris& base, const std::vector<std::vector<csg::Poly>>& cutters) {
    std::vector<csg::Poly> solid;
    size_t count = base.v.size() / 3;
    for (size_t t = 0; t + 2 < count; t += 3) {
        std::vector<csg::Vert> v;
        csg::P3 ns{0, 0, 0};
        for (int k = 0; k < 3; k++) {
            size_t i = t + k;
            csg::P3 p{base.v[i * 3], base.v[i * 3 + 1], base.v[i * 3 + 2]}, n{base.n[i * 3], base.n[i * 3 + 1], base.n[i * 3 + 2]};
            v.push_back({p, n}); ns = ns + n;
        }
        csg::P3 e = csg::cross(v[1].p - v[0].p, v[2].p - v[0].p);
        if (csg::dot(e, e) < 1e-14) continue;
        csg::Poly q = csg::makePoly(v);
        if (csg::dot(q.pn, ns) < 0) { std::swap(v[1], v[2]); q = csg::makePoly(v); }
        solid.push_back(q);
    }
    for (auto& c : cutters) solid = csg::subtract(solid, c);
    Tris out;
    auto pv = [&](const csg::Vert& v) { csg::P3 n = csg::unit(v.n); put(out, {v.p.x, v.p.y, v.p.z}, {n.x, n.y, n.z}); };
    for (auto& q : solid)
        for (size_t i = 1; i + 1 < q.v.size(); i++) { pv(q.v[0]); pv(q.v[i]); pv(q.v[i + 1]); }
    return out;
}

struct PKey { long long x, y, z; bool operator==(const PKey& o) const { return x == o.x && y == o.y && z == o.z; } };
struct PKeyHash { size_t operator()(const PKey& k) const { return (size_t)(k.x * 73856093LL ^ k.y * 19349663LL ^ k.z * 83492791LL); } };
PKey pkey(const float* v) { const double q = 1e3; return {std::llround(v[0] * q), std::llround(v[1] * q), std::llround(v[2] * q)}; }   // (0.001 mm)

void smoothNormals(Tris& m, double deg) {   // as app/gfx.cpp smoothNormals
    size_t nv = m.v.size() / 3, nt = nv / 3;
    if (nt < 1) return;
    std::vector<P3> fu(nt);
    std::vector<double> ang(nv, 0);
    for (size_t t = 0; t < nt; t++) {
        const float* P[3] = {&m.v[t * 9], &m.v[t * 9 + 3], &m.v[t * 9 + 6]};
        P3 a{P[0][0], P[0][1], P[0][2]}, b{P[1][0], P[1][1], P[1][2]}, c{P[2][0], P[2][1], P[2][2]};
        P3 n = cross(b - a, c - a);
        double l = std::sqrt(dot(n, n));
        fu[t] = l > 1e-10 ? n * (1 / l) : P3{0, 0, 0};
        if (l > 1e-10) { P3 n0{m.n[t * 9], m.n[t * 9 + 1], m.n[t * 9 + 2]}; if (dot(fu[t], n0) < 0) fu[t] = fu[t] * -1; }
        P3 pts[3] = {a, b, c};
        for (int k = 0; k < 3; k++) {
            P3 u = pts[(k + 1) % 3] - pts[k], v = pts[(k + 2) % 3] - pts[k];
            double lu = std::sqrt(dot(u, u)), lv = std::sqrt(dot(v, v));
            if (lu < 1e-9 || lv < 1e-9) continue;
            ang[t * 3 + k] = std::acos(std::clamp(dot(u, v) / (lu * lv), -1.0, 1.0));
        }
    }
    std::unordered_map<PKey, std::vector<size_t>, PKeyHash> at;
    at.reserve(nv);
    for (size_t i = 0; i < nv; i++) at[pkey(&m.v[i * 3])].push_back(i);
    double c = std::cos(deg * PI_ / 180);
    std::vector<float> out = m.n;
    for (size_t i = 0; i < nv; i++) {
        size_t t = i / 3;
        if (dot(fu[t], fu[t]) == 0) continue;
        P3 n0{m.n[i * 3], m.n[i * 3 + 1], m.n[i * 3 + 2]};
        if (dot(fu[t], n0) < 0.9998) continue;
        P3 s{0, 0, 0};
        int faces = 0;
        for (size_t j : at[pkey(&m.v[i * 3])]) {
            size_t u = j / 3;
            if (dot(fu[u], fu[t]) < c) continue;
            s = s + fu[u] * ang[j];
            if (u != t) faces++;
        }
        if (faces < 1) continue;
        P3 r = unit(s);
        if (dot(r, r) > 0) { out[i * 3] = (float)r.x; out[i * 3 + 1] = (float)r.y; out[i * 3 + 2] = (float)r.z; }
    }
    m.n = out;
}

void finish(Tris& m, const BodyDef& d) {
    if (d.shade > 0) smoothNormals(m, d.shade);
    if (!d.texture.empty() || d.wear > 0) {   // box mapping, in picture tiles
        double sc = d.texture.empty() ? 60.0 : std::max(1.0, d.texScale);
        double ta = d.texAngle * PI_ / 180, tc = std::cos(ta), ts = std::sin(ta);
        size_t nv = m.v.size() / 3;
        for (size_t v = 0; v < nv; v++) {
            double x = m.v[v * 3], y = m.v[v * 3 + 1], z = m.v[v * 3 + 2];
            double nx = std::fabs(m.n[v * 3]), ny = std::fabs(m.n[v * 3 + 1]), nz = std::fabs(m.n[v * 3 + 2]);
            double a, c;
            if (nz >= nx && nz >= ny) { a = x; c = -y; } else if (ny >= nx) { a = x; c = z; } else { a = z; c = -y; }
            m.uv[v * 2] = (float)((a * tc - c * ts) / sc); m.uv[v * 2 + 1] = (float)((a * ts + c * tc) / sc);
        }
    }
    if (carve::tilted(d)) {
        double R[3][3]; carve::tiltMatrix(d, R);
        const double f[3] = {1, -1, 1};
        size_t nv = m.v.size() / 3;
        for (size_t v = 0; v < nv; v++)
            for (std::vector<float>* arr : {&m.v, &m.n}) {
                double p[3] = {(*arr)[v * 3], (*arr)[v * 3 + 1], (*arr)[v * 3 + 2]}, q[3];
                for (int r = 0; r < 3; r++) { q[r] = 0; for (int cc = 0; cc < 3; cc++) q[r] += f[r] * R[r][cc] * f[cc] * p[cc]; }
                for (int r = 0; r < 3; r++) (*arr)[v * 3 + r] = (float)q[r];
            }
    }
}

// ---- cartridges (as app/render.cpp caseProfile/bulletProfile/hullProfile and lathe)
std::vector<V2> hullProfile(const Cartridge& c, bool fired = false) {
    if (c.kind != "shotshell") return {};
    double base = c.baseDia / 2, cr = std::min(3.0, c.caseLen * 0.08), x0 = std::min(c.rimThick, c.caseLen - cr - 0.5);
    if (fired) return {{x0, 0}, {x0, base}, {c.caseLen, base}, {c.caseLen, base * 0.88}};
    return {{x0, 0}, {x0, base}, {c.caseLen - cr, base}, {c.caseLen, base * 0.62}, {c.caseLen - 0.8, base * 0.2}, {c.caseLen - 0.8, 0}};
}
std::vector<V2> caseProfile(const Cartridge& c) {
    double rim = c.rimDia / 2, base = c.baseDia / 2, sh = c.shoulderDia / 2, neck = c.neckDia / 2;
    if (c.kind == "shotshell") {
        double hl = std::clamp(c.headLen, c.rimThick + 0.5, c.caseLen - 1);
        return {{0, 0}, {0, rim}, {c.rimThick, rim}, {c.rimThick, base + 0.08}, {hl, base + 0.08}, {hl, base * 0.9}};
    }
    if (c.rocket()) {
        double L = std::max(2.0, c.caseLen), nz = std::min(L * 0.25, base * 1.1);
        return {{nz * 0.15, 0}, {0, base * 0.62}, {nz * 0.55, base * 0.42}, {nz, base * 0.92}, {nz + 0.4, base}, {L, base}, {L, std::min(base, c.bulletDia / 2)}};
    }
    if (c.burnsAway()) return {{0, 0}, {0, base}, {c.caseLen, base}, {c.caseLen, std::min(base, c.bulletDia / 2)}};
    std::vector<V2> p = {{0, 0}, {0, rim}, {c.rimThick, rim}};
    if (!c.rimmed) { double g = base * 0.84; p.push_back({c.rimThick, g}); p.push_back({c.rimThick + 0.9, g}); p.push_back({c.rimThick + 1.6, base}); }
    else p.push_back({c.rimThick, base});
    double shAt = std::min(c.shoulderAt, c.caseLen);
    p.push_back({shAt, sh});
    if (shAt < c.caseLen - 0.3) {
        double shLen = std::min(std::max(0.5, (sh - neck) * 1.6), (c.caseLen - shAt) * 0.6);
        p.push_back({shAt + shLen, neck});
    }
    p.push_back({c.caseLen, neck});
    p.push_back({c.caseLen, std::min(neck, c.bulletDia / 2)});
    return p;
}
std::vector<V2> bulletProfile(const Cartridge& c) {
    if (c.kind == "shotshell") return {};
    auto shape = bulletShape(c);
    if (!shape.empty()) {
        std::vector<V2> p = {{shape.front().x, 0}};
        for (auto& q : shape) p.push_back(q);
        if (p.back().y > 0.001) p.push_back({p.back().x, 0});
        return p;
    }
    double r = c.bulletDia / 2, start = std::max(0.0, c.caseLen - 2), ogStart = std::max(start + 0.5, c.oal - c.noseLen);
    std::vector<V2> p = {{start, 0}, {start, r}, {ogStart, r}};
    for (int k = 1; k <= 8; k++) { double t = k / 8.0; p.push_back({ogStart + (c.oal - ogStart) * t, std::max(r * 0.12, r * std::sqrt(std::max(0.0, 1 - std::pow(t, 1.7))))}); }
    p.push_back({c.oal, 0});
    return p;
}
Tris lathe(const std::vector<V2>& prof, int N = 18) {
    Tris m;
    for (size_t s = 0; s + 1 < prof.size(); s++) {
        V2 a = prof[s], b = prof[s + 1];
        double dx = b.x - a.x, dr = b.y - a.y, l = std::hypot(dx, dr);
        double nx = l > 0 ? -dr / l : 0, nr = l > 0 ? dx / l : 1;
        for (int i = 0; i < N; i++) {
            double t0 = 2 * PI_ * i / N, t1 = 2 * PI_ * (i + 1) / N;
            struct Q { V2 p; double th; } q[6] = {{a, t0}, {b, t1}, {b, t0}, {a, t0}, {a, t1}, {b, t1}};
            for (auto& v : q) put(m, {v.p.x, v.p.y * std::cos(v.th), v.p.y * std::sin(v.th)}, {nx, nr * std::cos(v.th), nr * std::sin(v.th)});
        }
    }
    return m;
}
}  // namespace

Tris solid(const Design& D, const BodyDef& part, bool cuts) {
    BodyDef d = part;
    V2 c = centroidOf(d);
    Tris m = partBase(d, c);
    if (cuts) {
        auto cut = partCutters(D, d, c);
        if (!cut.empty()) m = carveTris(m, cut);
    }
    finish(m, d);
    return m;
}

RoundTris round(const Cartridge& c) {
    RoundTris r;
    r.caseT = lathe(caseProfile(c));
    auto bp = bulletProfile(c);
    if (bp.size() >= 2) r.bulletT = lathe(bp);
    if (c.kind == "shotshell") { r.hullT = lathe(hullProfile(c)); r.hullFiredT = lathe(hullProfile(c, true)); }
    if (c.fins > 0) {   // flat boxes round the body (render.cpp roundFinBoxes / drawRoundFins)
        double span = c.finSpanMM() / 2, rBody = (c.rocket() ? c.baseDia : c.bulletDia) / 2;
        double chord = c.finChord > 0 ? c.finChord : std::max(rBody * 2.4, 4.0);
        double x0 = c.rocket() ? std::min(c.caseLen * 0.25, rBody * 1.1) : bulletBase(c);
        double hgt = std::max(0.5, span - rBody * 0.9), th = std::max(0.6, span * 0.05);
        for (int i = 0; i < c.fins; i++) {
            double ang = 2 * PI_ * i / c.fins, ca = std::cos(ang), sa = std::sin(ang);
            P3 X{1, 0, 0}, Y{0, ca, sa}, Z{0, -sa, ca};   // the box's axes turned about the round's
            P3 o = X * (x0 + chord / 2) + Y * (rBody * 0.9 + hgt / 2);
            P3 ax[3] = {X * (chord / 2), Y * (hgt / 2), Z * (th / 2)};
            for (int f = 0; f < 3; f++)
                for (int sg = -1; sg <= 1; sg += 2) {
                    P3 n = ax[f] * (double)sg, u = ax[(f + 1) % 3], v = ax[(f + 2) % 3];
                    P3 nn = unit(n);
                    P3 a = o + n - u - v, b = o + n + u - v, cc = o + n + u + v, d = o + n - u + v;
                    if (dot(cross(b - a, cc - a), nn) < 0) std::swap(b, d);   // counter-clockwise seen from outside
                    put(r.finT, a, nn); put(r.finT, b, nn); put(r.finT, cc, nn);
                    put(r.finT, a, nn); put(r.finT, cc, nn); put(r.finT, d, nn);
                }
        }
    }
    return r;
}

Tris coil(const double a[3], const double b[3], double coilR, double wireR, double turns) {
    Tris m;
    P3 A{a[0], a[1], a[2]}, B{b[0], b[1], b[2]}, ax = B - A;
    double L = std::sqrt(dot(ax, ax));
    if (L < 1e-6) return m;
    P3 u = ax * (1 / L), side = std::fabs(u.z) < 0.9 ? unit(cross(u, P3{0, 0, 1})) : unit(cross(u, P3{1, 0, 0})), up = cross(side, u);
    int segs = std::max(12, (int)(turns * 16)), ring = 8;
    auto centre = [&](double t) { double th = t * turns * 2 * PI_; return A + u * (t * L) + side * (coilR * std::cos(th)) + up * (coilR * std::sin(th)); };
    for (int i = 0; i < segs; i++) {
        double t0 = (double)i / segs, t1 = (double)(i + 1) / segs;
        P3 c0 = centre(t0), c1 = centre(t1), tg = unit(c1 - c0);
        P3 n1 = unit(cross(tg, u)); if (dot(n1, n1) == 0) n1 = side;
        P3 n2 = cross(tg, n1);
        for (int k = 0; k < ring; k++) {
            double p0 = 2 * PI_ * k / ring, p1 = 2 * PI_ * (k + 1) / ring;
            P3 d0 = n1 * std::cos(p0) + n2 * std::sin(p0), d1 = n1 * std::cos(p1) + n2 * std::sin(p1);
            P3 a0 = c0 + d0 * wireR, a1 = c0 + d1 * wireR, b0 = c1 + d0 * wireR, b1 = c1 + d1 * wireR;
            put(m, a0, d0); put(m, b0, d0); put(m, b1, d1);
            put(m, a0, d0); put(m, b1, d1); put(m, a1, d1);
        }
    }
    return m;
}

}  // namespace partmesh
