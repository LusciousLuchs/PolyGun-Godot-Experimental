// Gunsmith3D - 3D scene: parts, rounds, springs, magazines, effects.
#include "app/app.hpp"
#include "app/gfx.hpp"
#include "app/render.hpp"
#include "app/editor.hpp"
#include "app/energy.hpp"
#include "app/engrave.hpp"
#include "app/fitbench.hpp"
#include "app/settings.hpp"
#include "carve.hpp"
#include "muzzle.hpp"
#include "app/usertex.hpp"
#include "app/scene.hpp"
#include "app/engrave.hpp"
#include "app/refpics.hpp"
#include "app/bunker.hpp"
#include "app/paths.hpp"
#include "rlgl.h"

#include <algorithm>
#include <map>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <future>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <atomic>
#include <filesystem>
#include <chrono>
#include <memory>
#include <string>
#include <vector>

// ---------------------------------------------------------------- what to draw: design parts (Build) or live bodies (Test)
// (0.10.17) a part swung out across the gun: turned about its hinge (a line in the side view at a depth), so its
// side away from the hinge comes toward you for a + swing
Matrix swingMatrix(const BodyDef& d, double th) {
    const auto& sg = d.swing;
    double ux = std::cos(sg.dir * PI / 180), uy = std::sin(sg.dir * PI / 180);
    Vector3 p = W3(sg.at, (float)(sg.z * U));
    Vector3 u{(float)ux, (float)-uy, 0}, n{(float)-uy, (float)-ux, 0};   // the hinge's way and its normal, in drawing units (y up)
    Matrix R = MatrixRotate(u, (float)th);
    Vector3 t = Vector3Transform(n, R);
    if (t.z < 0) R = MatrixRotate(u, (float)-th);   // (the way that brings the normal's side toward you)
    return MatrixMultiply(MatrixMultiply(MatrixTranslate(-p.x, -p.y, -p.z), R), MatrixTranslate(p.x, p.y, p.z));
}
static Matrix poseMatrix(int tmpl, double xmm, double ymm, double a, double roll) {
    return MatrixMultiply(MatrixMultiply(MatrixRotateX(-(float)roll), MatrixRotateZ(-(float)a)),
                          MatrixTranslate((float)xmm * U, -(float)ymm * U, bodyZ(tmpl)));
}
// A revolving cylinder (BreechDef::cylinder): the breech's chamber part turns about its long middle line; the chamber
// in line with the bore is at `face`, the others round the axis at the same distance (design mm)
struct CylGeo { bool ok = false; int part = -1, n = 6; V2 foot, u, face; double r = 0, len = 0; };
static CylGeo cylGeo() {
    CylGeo g;
    const BreechDef& br = A.design.breech;
    if (!br.on || !br.cylinder.on || !br.hasFace) return g;
    g.part = A.design.bodyIndex(br.chamber);
    if (g.part < 0) return g;
    BodyDef d = A.design.bodies[g.part];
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
// how far round it's turned, in chambers, eased so it turns rather than jumps (the bench's own clock)
static double gCylShown = 0;
static double cylShown(int n) {
    if (!A.S || !sim::hasCylinder(*A.S)) { gCylShown = 0; return 0; }
    double tgt = A.S->cylAt + A.S->cylFrac;
    double d = std::remainder(tgt - gCylShown, (double)n);
    gCylShown += d * std::min(1.0, (double)GetFrameTime() * 20);
    if (std::fabs(d) < 1e-3) gCylShown = tgt;
    return gCylShown;
}
// a point at chamber j's place: the chamber in line turned round the axis by (j - shown) chambers (world)
static Vector3 cylPoint(const CylGeo& g, V2 designPt, float zc, double turns) {
    Vector3 p = W3(designPt, zc), o = W3(g.foot, zc);
    Vector3 ax = Vector3Normalize(Vector3{(float)g.u.x, -(float)g.u.y, 0});
    return Vector3Add(o, Vector3RotateByAxisAngle(Vector3Subtract(p, o), ax, (float)(turns * 2 * PI / g.n)));
}

// A magazine swung out to the side (BodyDef::sideways): its drawn shape turned a quarter round the top round's line
// (along the bore), so it sticks out across the gun; identity for any other part
static Matrix sideSwing(int t) {
    const BodyDef& d = A.design.bodies[t];
    if (!d.magazine || !d.sideways) return MatrixIdentity();
    V2 mid, f;
    if (!magMouth(A.design, d, mid, f)) return MatrixIdentity();
    const BreechDef& br = A.design.breech;
    double gx = br.hasMuzzle && br.hasFace ? br.muzzle.x - br.face.x : 1, gy = br.hasMuzzle && br.hasFace ? br.muzzle.y - br.face.y : 0, gl = std::hypot(gx, gy);
    if (gl > 1e-9) f = {gx / gl, gy / gl};
    Vector3 ax = Vector3Normalize({(float)f.x, -(float)f.y, 0}), P = W3(mid, bodyZ(t));
    V2 c = centroidOf(d);
    Vector3 v{(float)(c.x - mid.x) * U, -(float)(c.y - mid.y) * U, 0};
    float zc = ax.x * v.y - ax.y * v.x;   // (a x v).z: which way a quarter turn sends it
    float ang = (zc * d.sideways > 0 ? 1.f : -1.f) * (float)(PI / 2);
    return MatrixMultiply(MatrixMultiply(MatrixTranslate(-P.x, -P.y, -P.z), MatrixRotate(ax, ang)), MatrixTranslate(P.x, P.y, P.z));
}
bool swungMagazine(int t) { return t >= 0 && t < (int)A.design.bodies.size() && A.design.bodies[t].magazine && A.design.bodies[t].sideways; }
Matrix swungMatrix(int t) {   // where a swung-out magazine sits on the gun as drawn in the designer
    V2 c = centroidOf(A.design.bodies[t]);
    return MatrixMultiply(poseMatrix(t, c.x, c.y, 0, 0), sideSwing(t));
}
// an energy weapon's battery: out of its socket while it's changed (looks only)
// the battery during a swap: it and every part welded to it (unless it's welded into the gun's own frame) slide out
static bool batteryPiece(const Design& D, int t, int bi) {
    if (t == bi) return true;
    const BodyDef& b = D.bodies[bi];
    if (b.weld.empty() || D.bodies[t].weld != b.weld) return false;
    int ci = D.bodyIndex(D.breech.chamber);
    return !(ci >= 0 && D.bodies[ci].weld == b.weld);   // (welded to the frame: only the battery itself moves)
}
static void batteryOffset(int t, Matrix& M) {
    const Design& D = A.design;
    if (!D.energy.on || D.energy.battery.empty()) return;
    int bi = D.bodyIndex(D.energy.battery);
    if (bi < 0 || !batteryPiece(D, t, bi)) return;
    float deg = 0, u = energy::batteryOut(D, &deg);
    if (u <= 0) return;
    double dx = std::cos(deg * DEG2RAD), dy = -std::sin(deg * DEG2RAD), lo = 1e9, hi = -1e9;
    for (int i = 0; i < (int)D.bodies.size(); i++)
        if (batteryPiece(D, i, bi)) for (auto& q : D.bodies[i].pts) { double s = q.x * dx + q.y * dy; lo = std::min(lo, s); hi = std::max(hi, s); }
    double dist = (hi - lo + 25) * u;
    M = MatrixMultiply(M, MatrixTranslate((float)(dx * dist) * U, -(float)(dy * dist) * U, 0));
}
// (0.10.6) a fitted extended magazine: the gun's magazine part it stands in for (its index), else -1 for that item
static int swappedMagPart(const fit::Item& it) {
    if (it.att.attach.job != "magazine" || it.site.rfind("g:mag:", 0) != 0) return -1;
    return A.design.bodyIndex(it.site.substr(6));
}
static bool magSwapped(int t) {   // the physics has an extended magazine in this part's place (drawn as the attachment)
    if (!A.S) return false;
    for (auto& it : A.fitItems) if (swappedMagPart(it) == t) return true;
    return false;
}
std::vector<RB> renderList() {
    std::vector<RB> out;
    if (!A.S) {
        for (size_t i = 0; i < A.design.bodies.size(); i++) {
            if (A.screen == Screen::Workshop && !partShown(A.design, A.design.bodies[i])) continue;   // (a hidden editor layer)
            V2 c = centroidOf(A.design.bodies[i]);
            Matrix M = poseMatrix((int)i, c.x, c.y, 0, 0);
            batteryOffset((int)i, M);
            out.push_back({(int)i, M, 0, nullptr});
        }
        return out;
    }
    CylGeo cg = cylGeo();
    double shown = cg.ok ? cylShown(cg.n) : 0;
    for (auto& b : A.S->bodies) {
        if (b.gone) continue;   // tidied away, or a round that went into the chamber
        int t = A.design.bodyIndex(b.tmpl.empty() ? b.id : b.tmpl);
        if (t < 0) continue;
        if (magSwapped(t)) continue;   // (an extended magazine in its place: drawAttachments draws it)
        Matrix M = poseMatrix(t, b.x * 1000, b.y * 1000, b.a, b.roll);
        if (swungMagazine(t)) {   // swung out to the side: its drawn shape, turned out, moved as the physics' mouth moves
            float dx = (float)((b.x - b.x0) * 1000) * U, dy = -(float)((b.y - b.y0) * 1000) * U, dz = (float)(b.z * 1000 - (b.d ? b.d->z : 0)) * U;
            M = MatrixMultiply(swungMatrix(t), MatrixTranslate(dx, dy, dz));
        } else if (b.isMag) {   // a side magazine sliding in or out across the gun
            float dz = (float)(b.z * 1000 - A.design.bodies[t].z) * U;
            if (std::fabs(dz) > 1e-5f) M = MatrixMultiply(M, MatrixTranslate(0, 0, dz));
        } else if (b.root ? b.root->zFree : b.zFree) {   // a part slid across the gun
            float dz = (float)((b.z - b.zBuilt) * 1000) * U;
            if (std::fabs(dz) > 1e-5f) M = MatrixMultiply(M, MatrixTranslate(0, 0, dz));
        }
        if (const sim::Body* sr = b.root ? b.root : &b; sr->swDef && std::fabs(sr->sw) > 1e-6) M = MatrixMultiply(M, swingMatrix(*sr->swDef, sr->sw));   // (0.10.17) swung out
        if (cg.ok && t == cg.part) {   // a revolving cylinder, turned about its axis
            V2 c = centroidOf(A.design.bodies[t]);
            Vector3 pl{(float)((cg.foot.x - c.x) * U), -(float)((cg.foot.y - c.y) * U), 0}, ax{(float)cg.u.x, -(float)cg.u.y, 0};
            Matrix R = MatrixMultiply(MatrixMultiply(MatrixTranslate(-pl.x, -pl.y, -pl.z), MatrixRotate(Vector3Normalize(ax), -(float)(shown * 2 * PI / cg.n))), MatrixTranslate(pl.x, pl.y, pl.z));
            M = MatrixMultiply(R, M);
        }
        if (b.rollParent) {  // a piece of a rotating bolt turns about the bolt's axis, not its own centre
            float ay = (float)(b.axisDy * 1000) * U, az = -(float)(b.axisDz * 1000) * U;
            Matrix R = MatrixMultiply(MatrixMultiply(MatrixTranslate(0, -ay, -az), MatrixRotateX(-(float)b.rollParent->roll)), MatrixTranslate(0, ay, az));
            M = MatrixMultiply(R, M);
        }
        batteryOffset(t, M);
        out.push_back({t, M, (float)(b.rollParent ? b.rollParent->roll : b.roll), &b});
    }
    return out;
}

bool mainPart(const sim::Body& b) {  // moving parts worth graphing: not magazines, not welded-on pieces, not light controls
    if (b.fixed || b.isMag || b.slice || !b.tmpl.empty()) return false;
    if (b.d->ctrl != "none" || b.m < 0.05) return false;
    if (b.root) return false;  // a welded-on piece: its piece is graphed once
    return true;
}

// ---------------------------------------------------------------- 3D scene
// A part's solid, centred on its outline's middle with y up (world units): its outline extruded (or turned, or shaped in
// depth), its cuts made (not while `rough`), its picture laid on, and leaned if tilted. Shared by the gun and attachments.
// (in three steps, so the slow middle one, cutting the solid, can run on a worker thread while a part is edited)
static Mesh partBase(BodyDef& d, V2 c) {   // the uncut solid (may bring a round part's thickness up to date)
    std::vector<V2> local;
    for (auto& p : outlineOf(d)) local.push_back({p.x - c.x, p.y - c.y});
    if (d.round && !meshShaped(d)) {  // turned on a lathe about its long middle line
        carve::syncRound(d);
        carve::RoundAxis ax = carve::roundAxis(d);
        std::vector<char> sm;
        std::vector<V2> S = carve::roundShape(d, 48, &sm);
        return latheMesh(carve::roundProfile(d, ax), {ax.o.x - c.x, ax.o.y - c.y}, ax.dir, S, sm);
    }
    if (meshShaped(d)) return freeMesh(d, c);     // a free 3D mesh
    if (depthShaped(d)) return depthMesh(d, c);   // shaped in depth: corners on both faces
    return extrude(local, bodyDepth(d), (float)(d.smooth * std::max(1.0, d.thick) / 2));
}
static std::vector<std::vector<csg::Poly>> partCutters(const BodyDef& d, V2 c) {   // its cuts as solids, in the mesh's frame
    std::vector<CarveDef> cuts = d.carves;
    V2 rear, muz;
    if (barrelEnds(d, rear, muz)) {  // a barrel: its chamber, its bore, and the rifling's grooves (for the eye: the
        // chamber's walls are the cartridge physics' business, not the solid's)
        const Cartridge& ct = d.barrel.cart;
        double L = std::hypot(muz.x - rear.x, muz.y - rear.y);
        // (0.10.14) never wider than the barrel itself: a 12 gauge chamber cut in a 9 mm barrel took the whole part away.
        // (The panel refits the outline when the cartridge changes; this keeps older blueprints showing.)
        double most = 1e9, mostBore = 1e9;
        if (d.round) {
            carve::RoundAxis rx = carve::roundAxis(d);
            double rmin = rx.R;
            for (auto& p : outlineOf(d)) { double v = std::fabs(rx.dir.x * (p.y - rx.o.y) - rx.dir.y * (p.x - rx.o.x)); if (v > 0.5) rmin = std::min(rmin, v); }
            most = std::max(0.5, 2 * rx.R - 1.0); mostBore = std::max(0.5, 2 * rmin - 1.0);
        }
        V2 u{(muz.x - rear.x) / L, (muz.y - rear.y) / L};
        if (d.barrel.muzzle()) {   // (0.10.2) loaded from the muzzle: one bore, closed by the breech plug, no chamber
            V2 face, m2;
            muzzle::boreEnds(d, face, m2);
            CarveDef bo; bo.shape = "circle"; bo.at = muz; bo.atZ = 0; bo.dx = -u.x; bo.dy = -u.y; bo.dz = 0;
            bo.w = bo.h = std::min(mostBore, d.barrel.bore); bo.depth = std::max(1.0, std::hypot(muz.x - face.x, muz.y - face.y));
            cuts.push_back(bo);
            goto cylinder;
        }
        CarveDef ch; ch.shape = "circle"; ch.at = rear; ch.atZ = 0; ch.dx = u.x; ch.dy = u.y; ch.dz = 0;
        ch.w = ch.h = std::min(most, std::max(ct.baseDia, ct.shoulderDia) + 0.4); ch.depth = ct.caseLen;
        cuts.push_back(ch);
        CarveDef bo = ch; bo.at = muz; bo.dx = -u.x; bo.dy = -u.y; bo.w = bo.h = std::min(mostBore, ct.bulletDia); bo.depth = std::max(1.0, L - ct.caseLen + 0.5);
        cuts.push_back(bo);
        // (the rifling is drawn as a spiral along the bore: see drawRifling)
    }
    cylinder:
    {   // a revolving cylinder: its chambers bored right through it, round the axis
        const BreechDef& br = A.design.breech;
        CylGeo g = cylGeo();
        if (g.ok && d.id == br.chamber) {
            const Cartridge& ct = br.cart;
            V2 n0{g.face.x - g.foot.x, g.face.y - g.foot.y};
            for (int k = 0; k < g.n; k++) {
                double th = k * 2 * 3.14159265358979 / g.n;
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
    if (carve::hollowOn(d)) {   // a hollow part: its inside, a prism per convex piece through the depth between its walls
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
            auto face = [&](std::vector<csg::P3> vs) {   // wound so its normal points away from the prism's middle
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
            for (auto it = q.v.rbegin(); it != q.v.rend(); ++it)  // mirroring y turns the winding round
                vs.push_back({{it->p.x - c.x, -(it->p.y - c.y), it->p.z - d.z}, {it->n.x, -it->n.y, it->n.z}});
            ps.push_back(csg::makePoly(vs));
        }
        cut.push_back(ps);
    }
    return cut;
}
static void partFinish(Mesh& mesh, const BodyDef& d) {   // smooth shading, its picture laid on, and leaned if tilted
    if (d.shade > 0) smoothNormals(mesh, d.shade);
    if (!d.texture.empty() || d.wear > 0) {  // lay the picture on every face from the side it faces (box mapping), in mm
        Mesh& m = mesh;
        double sc = (d.texture.empty() ? 60.0 : std::max(1.0, d.texScale)) * U;   // (rust and grime alone: a 60 mm tile)
        double ta = d.texAngle * 3.14159265358979 / 180, tc = std::cos(ta), ts = std::sin(ta);   // (0.10.15: the picture turned)
        for (int v = 0; v < m.vertexCount; v++) {
            float x = m.vertices[v * 3], y = m.vertices[v * 3 + 1], z = m.vertices[v * 3 + 2];
            float nx = std::fabs(m.normals[v * 3]), ny = std::fabs(m.normals[v * 3 + 1]), nz = std::fabs(m.normals[v * 3 + 2]);
            float a, c;
            if (nz >= nx && nz >= ny) { a = x; c = -y; } else if (ny >= nx) { a = x; c = z; } else { a = z; c = -y; }
            double ra = a * tc - c * ts, rc = a * ts + c * tc;
            m.texcoords[v * 2] = (float)(ra / sc); m.texcoords[v * 2 + 1] = (float)(rc / sc);
        }
        UpdateMeshBuffer(m, 1, m.texcoords, m.vertexCount * 2 * sizeof(float), 0);
    }
    if (carve::tilted(d)) {  // leaned out of the side view: turn the solid about its middle (mesh axes have y up)
        double R[3][3]; carve::tiltMatrix(d, R);
        const double f[3] = {1, -1, 1};
        Mesh& m = mesh;
        for (int v = 0; v < m.vertexCount; v++)
            for (float* arr : {m.vertices, m.normals}) {
                if (!arr) continue;
                double p[3] = {arr[v * 3], arr[v * 3 + 1], arr[v * 3 + 2]}, q[3];
                for (int r = 0; r < 3; r++) { q[r] = 0; for (int c = 0; c < 3; c++) q[r] += f[r] * R[r][c] * f[c] * p[c]; }
                for (int r = 0; r < 3; r++) arr[v * 3 + r] = (float)q[r];
            }
        UpdateMeshBuffer(m, 0, m.vertices, m.vertexCount * 3 * sizeof(float), 0);
        if (m.normals) UpdateMeshBuffer(m, 2, m.normals, m.vertexCount * 3 * sizeof(float), 0);
    }
}
namespace meshdisk { bool get(const std::string& key, CarvedTris& t); void put(const std::string& key, const CarvedTris& t); }
static void partKeys(const BodyDef& d, std::string& base, std::vector<std::string>& cutKeys);
static std::string diskKey(const std::string& key);
Mesh buildPartMesh(const BodyDef& dIn, bool rough) {
    BodyDef d = dIn;   // (a round part's shape is brought up to date on the copy)
    V2 c = centroidOf(d);
    Mesh mesh = partBase(d, c);
    if (!rough) {
        auto cut = partCutters(d, c);
        if (!cut.empty()) {   // (read back from the mesh cache when it was cut before)
            std::string base, key;
            std::vector<std::string> cutKeys;
            partKeys(d, base, cutKeys);
            key = base;
            for (auto& ck : cutKeys) key += ck;
            CarvedTris t;
            if (!meshdisk::get(diskKey(key), t)) {
                std::vector<float> v(mesh.vertices, mesh.vertices + mesh.vertexCount * 3), n(mesh.normals, mesh.normals + mesh.vertexCount * 3);
                t = carveTris(v, n, cut);
                meshdisk::put(diskKey(key), t);
            }
            UnloadMesh(mesh);
            mesh = uploadTris(t);
        }
    }
    partFinish(mesh, d);
    return mesh;
}
// Cutting a part on a worker thread: its uncut solid and its cutters go in, the cut solid's triangles come out; the
// part shows uncut until then (cutting a part with many cuts can take a good part of a second)
namespace {
struct CutJob { std::string key, id, base; std::vector<std::string> cuts; std::future<CarvedTris> fut; };
std::map<int, std::unique_ptr<CutJob>> gCutJobs;
// (0.9.25, the owner's "cutting holes causes immense lag"): a job whose part changed again is left to finish on its own
// and dropped then; waiting for it here froze the editor for as long as the whole old cut took
std::vector<std::unique_ptr<CutJob>> gStaleJobs;
void dropFinishedStale() {
    gStaleJobs.erase(std::remove_if(gStaleJobs.begin(), gStaleJobs.end(), [](const std::unique_ptr<CutJob>& j) {
        return j->fut.wait_for(std::chrono::seconds(0)) == std::future_status::ready; }), gStaleJobs.end());
}
// Each part's solid as last cut (before its finish: smoothing, picture, lean), with what it was cut from: the uncut
// shape's key and each cut's. A hole added to it is then cut from this alone, instead of every hole again from the start.
struct CutCache { std::string base; std::vector<std::string> cuts; CarvedTris tris; };
std::map<std::string, CutCache> gCutCache;   // by part id
}
static double trisVolume(const CarvedTris& t) {   // (GUNSMITH_CARVEPERF) the solid's volume, mm^3
    double v = 0;
    for (size_t k = 0; k + 8 < t.v.size(); k += 9) {
        const float* a = &t.v[k]; const float* b = a + 3; const float* c = a + 6;
        v += (a[0] * (b[1] * c[2] - b[2] * c[1]) - a[1] * (b[0] * c[2] - b[2] * c[0]) + a[2] * (b[0] * c[1] - b[1] * c[0])) / 6.0;
    }
    return v / (U * U * U);
}
static void rememberCut(const std::string& id, const std::string& base, const std::vector<std::string>& cuts, const CarvedTris& t) {
    CutCache& c = gCutCache[id];
    c.base = base; c.cuts = cuts; c.tris = t;
}
// Cut solids saved to disk (0.9.31, the owner's: "loading guns with a lot of holes takes way longer than it should; it
// should just save the mesh"): each part's cut solid (before its finish) in the app folder's MeshCache, named by a hash of
// everything it was made from; the file holds that whole description too, so a hash collision is never taken for it.
// Opening a gun reads its parts back instead of cutting every hole again. Kept under 300 MB, oldest used first out.
namespace meshdisk {
static const char* VERSION = "cut2";   // (bump when cutting itself changes: older files are then never matched)
std::string folder() { return appFolder() + "/MeshCache"; }
std::string fileFor(const std::string& key) {
    unsigned long long h = 1469598103934665603ULL;
    for (unsigned char ch : key) { h ^= ch; h *= 1099511628211ULL; }
    char name[32]; std::snprintf(name, sizeof name, "%016llx.bin", h);
    return folder() + "/" + name;
}
bool off() { static bool o = std::getenv("GUNSMITH_NOMESHCACHE") != nullptr; return o; }
bool get(const std::string& key, CarvedTris& t) {
    if (off()) return false;
    std::string path = fileFor(key);
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    bool ok = false;
    char magic[4];
    uint32_t kl = 0, nv = 0;
    if (std::fread(magic, 1, 4, f) == 4 && std::memcmp(magic, "GSMC", 4) == 0 && std::fread(&kl, 4, 1, f) == 1 && kl == key.size()) {
        std::string k(kl, '\0');
        if (std::fread(&k[0], 1, kl, f) == kl && k == key && std::fread(&nv, 4, 1, f) == 1 && nv < 200000000u && nv % 9 == 0) {
            t.v.resize(nv); t.n.resize(nv);
            ok = std::fread(t.v.data(), sizeof(float), nv, f) == nv && std::fread(t.n.data(), sizeof(float), nv, f) == nv;
        }
    }
    std::fclose(f);
    if (ok) { std::error_code ec; std::filesystem::last_write_time(path, std::filesystem::file_time_type::clock::now(), ec); }   // (recently used)
    else t = CarvedTris{};
    return ok;
}
void trim() {   // the oldest used files out until the folder is under 300 MB (once a run, at the first save)
    namespace fs = std::filesystem;
    std::error_code ec;
    std::vector<std::pair<fs::file_time_type, std::pair<fs::path, uintmax_t>>> files;
    uintmax_t total = 0;
    for (auto it = fs::directory_iterator(folder(), ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
        if (!it->is_regular_file(ec)) continue;
        uintmax_t sz = it->file_size(ec);
        files.push_back({it->last_write_time(ec), {it->path(), sz}});
        total += sz;
    }
    const uintmax_t LIMIT = 300ull << 20;
    if (total <= LIMIT) return;
    std::sort(files.begin(), files.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (auto& f : files) { if (total <= LIMIT * 8 / 10) break; fs::remove(f.second.first, ec); total -= f.second.second; }
}
void put(const std::string& key, const CarvedTris& t) {   // (safe from a worker thread: written to a temporary name, then renamed)
    if (off() || t.v.empty()) return;
    static std::once_flag trimmed;
    std::error_code ec;
    std::filesystem::create_directories(folder(), ec);
    std::call_once(trimmed, trim);
    std::string path = fileFor(key);
    static std::atomic<unsigned> seq{0};
    std::string tmp = path + "." + std::to_string(seq++) + ".tmp";
    FILE* f = std::fopen(tmp.c_str(), "wb");
    if (!f) return;
    uint32_t kl = (uint32_t)key.size(), nv = (uint32_t)t.v.size();
    bool ok = std::fwrite("GSMC", 1, 4, f) == 4 && std::fwrite(&kl, 4, 1, f) == 1 && std::fwrite(key.data(), 1, kl, f) == kl
        && std::fwrite(&nv, 4, 1, f) == 1 && std::fwrite(t.v.data(), sizeof(float), nv, f) == nv && std::fwrite(t.n.data(), sizeof(float), nv, f) == nv;
    ok = (std::fclose(f) == 0) && ok;
    if (!ok) { std::filesystem::remove(tmp, ec); return; }
    std::filesystem::rename(tmp, path, ec);
    if (ec) std::filesystem::remove(tmp, ec);
}
}
// What a part's mesh is made from, as text: `base` the uncut solid, `cuts` one per carve (the bore, chamber, cylinder and
// hollow come from base). Precise to 10 figures, so parts a hair apart never share a saved solid.
static void partKeys(const BodyDef& d, std::string& base, std::vector<std::string>& cutKeys) {
    auto& D = A.design;
    std::ostringstream k;
    k.precision(10);
    k << (d.round ? 'R' : 'F') << (d.round ? 0.0 : d.thick) << 's' << d.smooth << 'n' << d.roundSides << 't' << d.roundTurn << 'w' << d.roundSweep << 'a' << d.roundAxis << 'A' << d.roundAxisDeg << 'T' << d.texture << ' ' << d.texScale << 'r' << d.texAngle << 'X' << d.tiltX << 'Y' << d.tiltY << 'S' << d.shade << 'W' << (d.wear > 0);
    for (auto& p : d.pts) k << ',' << p.x << ' ' << p.y;
    for (double r : d.rad) k << 'r' << r;
    for (double b : d.bulge) k << 'b' << b;
    if (meshShaped(d)) { for (auto& v : d.mesh.v) k << 'M' << v.x << ' ' << v.y << ' ' << v.z; for (auto& f : d.mesh.f) { k << 'f'; for (int q : f) k << q << ' '; } }
    if (depthShaped(d)) for (size_t q = 0; q < d.pts.size(); q++) k << 'D' << d.depthOff[q].x << ' ' << d.depthOff[q].y << ' ' << d.depthZn[q] << ' ' << d.depthZf[q];
    if (d.barrel.on) k << 'B' << d.barrel.cart.caseLen << ' ' << d.barrel.cart.headDia() << ' ' << d.barrel.cart.baseDia << ' ' << d.barrel.cart.shoulderDia << ' ' << d.barrel.cart.bulletDia << ' ' << d.barrel.rifled << d.barrel.grooves << d.barrel.muzzleEnd << (d.barrel.muzzle() ? " ML" + std::to_string(d.barrel.bore) : std::string());
    if (d.hollow.on) { k << 'H' << d.hollow.wall << ' ' << d.hollow.sides; for (double e : d.hollow.edges) k << 'e' << e; }
    if (D.breech.cylinder.on && d.id == D.breech.chamber) { CylGeo g = cylGeo(); k << 'C' << g.n << ' ' << g.r << ' ' << g.len << ' ' << D.breech.cart.headDia() << ' ' << D.breech.cart.baseDia << ' ' << D.breech.cart.shoulderDia; }
    base = k.str();
    cutKeys.clear();
    for (auto& c : d.carves) { std::ostringstream ck; ck.precision(10); ck << 'c' << c.shape << c.at.x << ' ' << c.at.y << ' ' << c.atZ << ' ' << c.dx << ' ' << c.dy << ' ' << c.dz << ' ' << c.spin << ' ' << c.w << ' ' << c.h << ' ' << c.depth; cutKeys.push_back(ck.str()); }
}
static std::string diskKey(const std::string& key) { return std::string(meshdisk::VERSION) + "|" + key; }
static bool cutJob(int i, const BodyDef& dIn, const std::string& key, const std::string& base, const std::vector<std::string>& cuts) {   // true once the cut solid is in place
    auto it = gCutJobs.find(i);
    if (it != gCutJobs.end() && (it->second->key != key || it->second->id != dIn.id)) {   // (changed again: that one's stale)
        gStaleJobs.push_back(std::move(it->second));
        gCutJobs.erase(it);
        it = gCutJobs.end();
    }
    if (it == gCutJobs.end()) {
        BodyDef d = dIn;
        V2 c = centroidOf(d);
        Mesh solid = partBase(d, c);
        std::vector<float> v(solid.vertices, solid.vertices + solid.vertexCount * 3), n(solid.normals, solid.normals + solid.vertexCount * 3);
        UnloadMesh(solid);
        auto cut = partCutters(d, c);
        auto job = std::make_unique<CutJob>();
        job->key = key; job->id = dIn.id; job->base = base; job->cuts = cuts;
        if (std::getenv("GUNSMITH_CARVEPERF")) std::printf("CARVEPERF part %d sent to the worker thread\n", i);
        job->fut = std::async(std::launch::async, [v = std::move(v), n = std::move(n), cut = std::move(cut), dk = diskKey(key)]() {
            CarvedTris t = carveTris(v, n, cut);
            meshdisk::put(dk, t);
            return t;
        });
        gCutJobs[i] = std::move(job);
        return false;
    }
    if (it->second->fut.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return false;
    CarvedTris t = it->second->fut.get();
    rememberCut(it->second->id, it->second->base, it->second->cuts, t);
    gCutJobs.erase(it);
    if (std::getenv("GUNSMITH_CARVEPERF")) std::printf("CARVEPERF part %d cut on the worker thread: %d triangles, %.2f mm3\n", i, (int)(t.v.size() / 9), trisVolume(t));
    Mesh m = uploadTris(t);
    BodyDef d = dIn;
    partFinish(m, d);
    if (A.meshes[i].ok) UnloadMesh(A.meshes[i].mesh);
    A.meshes[i].mesh = m;
    A.meshes[i].rough = false;
    return true;
}
static bool gSyncCuts = std::getenv("GUNSMITH_SYNCCUTS") != nullptr;   // (screenshots and tests: cut at once)
static void ensureMeshes() {
    auto& D = A.design;
    dropFinishedStale();
    A.meshes.resize(D.bodies.size());
    for (size_t i = 0; i < D.bodies.size(); i++) {
        auto& d = D.bodies[i];
        if (!A.S) { followMarks(d); meshSync(d); }   // (a free 3D mesh goes with its part)   // engravings go with a part being moved, turned or flipped as a whole
        std::string base;
        std::vector<std::string> cutKeys;
        partKeys(d, base, cutKeys);
        std::string key = base;
        for (auto& ck : cutKeys) key += ck;
        // while a part is being changed (dragged, typed) its cuts (carves, a barrel's bore and chamber) are left out, and
        // made once it has been still for a moment: cutting the solid every frame is what makes dragging slow
        const double SETTLE = 0.6;
        double now = GetTime();
        bool hasCuts = !d.carves.empty() || carve::hollowOn(d) || d.barrel.on || (D.breech.cylinder.on && d.id == D.breech.chamber);
        if (A.meshes[i].ok && A.meshes[i].key == key) {
            if (!(A.meshes[i].rough && now - A.meshes[i].changedAt >= SETTLE)) continue;   // (rough and settled: cut it now)
            if (!gSyncCuts) {   // (on a worker thread: the editor doesn't stall), unless it was saved
                CarvedTris t;
                if (!gCutJobs.count((int)i) && meshdisk::get(diskKey(key), t)) {
                    rememberCut(d.id, base, cutKeys, t);
                    Mesh m = uploadTris(t);
                    BodyDef dd = d;
                    partFinish(m, dd);
                    UnloadMesh(A.meshes[i].mesh);
                    A.meshes[i].mesh = m; A.meshes[i].rough = false;
                    continue;
                }
                cutJob((int)i, d, key, base, cutKeys);
                continue;
            }
        } else if (A.meshes[i].ok) {
            A.meshes[i].changedAt = now;
            // only holes added (the part and its earlier holes as they were): cut just the new ones from the solid as it
            // was last cut, at once; the part's other holes stay where they are instead of vanishing and coming back
            auto cc = gCutCache.find(d.id);
            if (cc != gCutCache.end() && cc->second.base == base && cc->second.cuts.size() < cutKeys.size()
                && cutKeys.size() - cc->second.cuts.size() <= 4 && cc->second.tris.v.size() < 9 * 60000
                && std::equal(cc->second.cuts.begin(), cc->second.cuts.end(), cutKeys.begin())) {
                double tb = GetTime();
                BodyDef only = d;   // (just the new holes: no bore, chamber, cylinder or hollow, they're cut already)
                only.carves.assign(d.carves.begin() + cc->second.cuts.size(), d.carves.end());
                only.barrel.on = false; only.hollow.on = false; only.id = "\x01";
                if (only.round) carve::syncRound(only);
                CarvedTris t = carveTris(cc->second.tris.v, cc->second.tris.n, partCutters(only, centroidOf(only)));
                rememberCut(d.id, base, cutKeys, t);
                Mesh m = uploadTris(t);
                partFinish(m, d);
                UnloadMesh(A.meshes[i].mesh);
                // shown at once; a clean cut of the whole part follows on the worker thread (cutting a solid that was cut
                // before splits it into ever more pieces: measured 1775 triangles against 906 after six holes)
                A.meshes[i].mesh = m; A.meshes[i].key = key; A.meshes[i].rough = true; A.meshes[i].changedAt = now - SETTLE;
                if (std::getenv("GUNSMITH_CARVEPERF")) std::printf("CARVEPERF part %zu: %zu new cut(s) only, %.1f ms, %d triangles, %.2f mm3\n", i, only.carves.size(), (GetTime() - tb) * 1000, m.triangleCount, trisVolume(t));
                continue;
            }
        }
        bool rough = hasCuts && A.meshes[i].ok && now - A.meshes[i].changedAt < SETTLE && A.mode == Mode::Build;
        if (A.meshes[i].ok) UnloadMesh(A.meshes[i].mesh);
        if (d.round) carve::syncRound(d);   // (a round part's thickness is its width across)
        double tb = GetTime();
        if (!rough && !hasCuts) {   // uncut: kept too, so the first hole on it is cut at once
            V2 c = centroidOf(d);
            Mesh mb = partBase(d, c);
            CarvedTris t;
            t.v.assign(mb.vertices, mb.vertices + mb.vertexCount * 3);
            if (mb.normals) t.n.assign(mb.normals, mb.normals + mb.vertexCount * 3); else t.n.assign(t.v.size(), 0.f);
            UnloadMesh(mb);
            rememberCut(d.id, base, cutKeys, t);
            A.meshes[i].mesh = uploadTris(t);
            partFinish(A.meshes[i].mesh, d);
        } else if (!rough && hasCuts) {   // cut in line: kept for adding holes later
            CarvedTris t;
            if (meshdisk::get(diskKey(key), t)) {
                if (std::getenv("GUNSMITH_CARVEPERF")) std::printf("CARVEPERF part %zu read from the mesh cache\n", i);
            } else if (!gSyncCuts) {   // (not saved: shown uncut, every such part cut at once on its own worker thread)
                rough = true;
                A.meshes[i].mesh = buildPartMesh(d, true);
                A.meshes[i].changedAt = now - SETTLE;
                A.meshes[i].key = key; A.meshes[i].ok = true; A.meshes[i].rough = true;
                cutJob((int)i, d, key, base, cutKeys);
                continue;
            } else {
                V2 c = centroidOf(d);
                Mesh mb = partBase(d, c);
                std::vector<float> v(mb.vertices, mb.vertices + mb.vertexCount * 3), n(mb.normals, mb.normals + mb.vertexCount * 3);
                UnloadMesh(mb);
                t = carveTris(v, n, partCutters(d, c));
                meshdisk::put(diskKey(key), t);
            }
            rememberCut(d.id, base, cutKeys, t);
            A.meshes[i].mesh = uploadTris(t);
            partFinish(A.meshes[i].mesh, d);
        } else A.meshes[i].mesh = buildPartMesh(d, rough);
        if (std::getenv("GUNSMITH_CARVEPERF")) std::printf("CARVEPERF part %zu (%d cuts, %s): %.1f ms, %d triangles\n", i, (int)d.carves.size(), rough ? "rough" : "cut", (GetTime() - tb) * 1000, A.meshes[i].mesh.triangleCount);
        A.meshes[i].key = key;
        A.meshes[i].ok = true;
        A.meshes[i].rough = rough;
    }
}
// A barrel's rifling: its grooves as lines spiralling down the bore, one turn per twist length, from the chamber's
// mouth to the muzzle. (Drawn rather than cut: a spiral cut would be slow, and only the eye sees it.)
static void drawRifling(int tmpl, Matrix M) {
    // the grooves as narrow lit strips just inside the bore, spiralling one turn per twist length (they used to be
    // single dark lines, which looked like scratches drawn through the bore)
    const BodyDef& d = A.design.bodies[tmpl];
    V2 rear, muz;
    if (!d.barrel.on || !d.barrel.rifled || !barrelEnds(d, rear, muz)) return;
    Cartridge ct = d.barrel.cart;
    if (d.barrel.muzzle()) { ct.bulletDia = d.barrel.bore; ct.caseLen = muzzle::plugLength(d.barrel); }   // (rifled from the plug)
    double L = std::hypot(muz.x - rear.x, muz.y - rear.y);
    if (L <= ct.caseLen + 1 || d.barrel.grooves < 1) return;
    V2 u{(muz.x - rear.x) / L, (muz.y - rear.y) / L}, c = centroidOf(d);
    double r = ct.bulletDia / 2 * 0.975, twist = std::max(20.0, d.barrel.twist);
    int G = d.barrel.grooves;
    double half = PI * ct.bulletDia / G * 0.22 / r / 2;   // half a groove's width, as an angle
    char keyb[256];
    std::snprintf(keyb, sizeof keyb, "%.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %d", rear.x, rear.y, muz.x, muz.y, c.x, c.y, r, twist, G);
    struct Strips { Mesh m{}; bool ok = false; };
    static std::map<std::string, Strips> cache;
    Strips& S = cache[keyb];
    if (!S.ok) {
        auto local = [&](double s, double ang, double rr) {
            V2 p{rear.x + u.x * s, rear.y + u.y * s};
            V2 nI{-u.y, u.x};
            double cy = std::cos(ang) * rr, cz = std::sin(ang) * rr;
            return Vector3{(float)((p.x + nI.x * cy - c.x) * U), (float)(-(p.y + nI.y * cy - c.y) * U), (float)(cz * U)};
        };
        auto inward = [&](double ang) {   // toward the bore's middle (the strip faces the eye looking down the bore)
            V2 nI{-u.y, u.x};
            double cy = -std::cos(ang), cz = -std::sin(ang);
            return Vector3{(float)(nI.x * cy), (float)(-(nI.y * cy)), (float)cz};
        };
        int steps = (int)std::clamp((L - ct.caseLen) / 2.0, 8.0, 400.0);
        std::vector<float> v, n;
        auto put = [&](Vector3 p, Vector3 q) { v.insert(v.end(), {p.x, p.y, p.z}); n.insert(n.end(), {q.x, q.y, q.z}); };
        for (int g = 0; g < G; g++)
            for (int k = 0; k < steps; k++) {
                double s0 = ct.caseLen + (L - ct.caseLen) * k / steps, s1 = ct.caseLen + (L - ct.caseLen) * (k + 1) / steps;
                double a0 = 2 * PI * g / G + 2 * PI * (s0 - ct.caseLen) / twist, a1 = 2 * PI * g / G + 2 * PI * (s1 - ct.caseLen) / twist;
                Vector3 p00 = local(s0, a0 - half, r), p01 = local(s0, a0 + half, r), p10 = local(s1, a1 - half, r), p11 = local(s1, a1 + half, r);
                Vector3 n0 = inward(a0), n1 = inward(a1);
                put(p00, n0); put(p10, n1); put(p11, n1);
                put(p00, n0); put(p11, n1); put(p01, n0);
            }
        S.m = Mesh{};
        S.m.vertexCount = (int)(v.size() / 3); S.m.triangleCount = S.m.vertexCount / 3;
        S.m.vertices = (float*)MemAlloc((unsigned)(v.size() * sizeof(float)));
        S.m.normals = (float*)MemAlloc((unsigned)(n.size() * sizeof(float)));
        std::copy(v.begin(), v.end(), S.m.vertices); std::copy(n.begin(), n.end(), S.m.normals);
        UploadMesh(&S.m, false);
        S.ok = true;
    }
    Color pc = hexColor(d.color);
    Color col{(unsigned char)(pc.r * 0.72), (unsigned char)(pc.g * 0.72), (unsigned char)(pc.b * 0.72), 255};
    rlDisableBackfaceCulling();   // (seen from either side of the strip)
    drawMesh(S.m, M, col);
    rlEnableBackfaceCulling();
}
float plateY() { return -(float)groundLevelMM(A.design) * U; }
static void drawOutline(int i, Matrix M, Color c) {
    if (gDepthPrepass) return;   // (lines would write wrong distances into the occlusion's prepass)
    const BodyDef& d = A.design.bodies[i];
    V2 cen = centroidOf(d);
    // (a round part always: its flat side-view outline drawn on its middle plane showed, from the front or a slant, as
    // a line straight across its end and its bore. A flat part that is only cut keeps its plain outline.)
    // (0.9.8, the owner's: "parts with multiple cuts still have these black outlines": the plain box outline floated
    // where cuts took its edges away. A cut or hollow part draws the edges of the solid as cut, too.)
    bool realEdges = meshShaped(d) || d.shade > 0 || d.round || d.smooth > 0 || carve::tilted(d) || !d.carves.empty() || carve::hollowOn(d);
    if (realEdges && !(depthShaped(d) && !meshShaped(d)) && i < (int)A.meshes.size() && A.meshes[i].ok) {
        // shaped freely in 3D, rounded, leaned, cut, hollow or smooth: the edges of the solid as built (where it has real
        // corners), not the flat outline it started from (that showed as a ghost line round a sculpted or rounded part)
        // (0.9.25, the owner's floating rings off a scope's ends: kept by the mesh's shape key, not its buffer number:
        // a rebuilt mesh can get the old one's number back with the same count of corners, and the old part's edges
        // were drawn where it used to be)
        struct Cached { std::string key; bool rough = false; unsigned vao = 0; int vc = -1; double deg = 0; std::vector<Vector3> segs; };
        static std::map<int, Cached> cache;
        const BodyMesh& bm = A.meshes[i];
        const Mesh& m = bm.mesh;
        // (lines only where faces really meet at a corner: a round surface is drawn as narrow facets a few degrees
        // apart, and with a low smooth-shading angle every facet got a line: stripes down barrels and through bores)
        double deg = std::max(35.0, d.shade);
        Cached& ce = cache[i];
        static const bool oldKey = std::getenv("GUNSMITH_OLDEDGECACHE") != nullptr;   // (to show the bug this fixed)
        if ((!oldKey && (ce.key != bm.key || ce.rough != bm.rough)) || ce.vao != m.vaoId || ce.vc != m.vertexCount || ce.deg != deg) {
            ce.key = bm.key; ce.rough = bm.rough; ce.vao = m.vaoId; ce.vc = m.vertexCount; ce.deg = deg; ce.segs = featureEdges(m, deg);
        }
        if (std::getenv("GUNSMITH_EDGECHECK") && m.vertices) {   // (tests) outline lines outside the part they belong to
            Vector3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
            for (int v = 0; v < m.vertexCount; v++) { Vector3 p{m.vertices[3 * v], m.vertices[3 * v + 1], m.vertices[3 * v + 2]}; lo = Vector3Min(lo, p); hi = Vector3Max(hi, p); }
            int out = 0;
            for (auto& p : ce.segs) if (p.x < lo.x - 0.01f || p.y < lo.y - 0.01f || p.z < lo.z - 0.01f || p.x > hi.x + 0.01f || p.y > hi.y + 0.01f || p.z > hi.z + 0.01f) out++;
            static std::map<int, int> said;
            if (said[i] != out * 100000 + (int)ce.segs.size() + 1) { said[i] = out * 100000 + (int)ce.segs.size() + 1; std::printf("EDGECHECK part %d (%s): %zu edge points, %d outside the part\n", i, d.name.c_str(), ce.segs.size(), out); }
        }
        for (size_t k = 0; k + 1 < ce.segs.size(); k += 2) DrawLine3D(Vector3Transform(ce.segs[k], M), Vector3Transform(ce.segs[k + 1], M), c);
        return;
    }
    if (depthShaped(d) && !d.round) {   // shaped in depth: its own corners on each face, and the edges between them
        std::vector<P3d> N, F;
        depthRings(d, N, F);
        size_t n = N.size();
        auto at = [&](const P3d& p) { return Vector3Transform({(float)(p.x - cen.x) * U, -(float)(p.y - cen.y) * U, (float)(p.z - d.z) * U}, M); };
        for (size_t k = 0; k < n; k++) {
            DrawLine3D(at(N[k]), at(N[(k + 1) % n]), c);
            DrawLine3D(at(F[k]), at(F[(k + 1) % n]), c);
            DrawLine3D(at(N[k]), at(F[k]), c);
        }
        return;
    }
    auto o = outlineOf(d);
    float h = d.round ? 0.f : bodyDepth(d) / 2 + 0.003f;  // a round part: its silhouette, on its middle line
    size_t n = o.size();
    std::vector<Vector3> f(n), b(n);
    for (size_t k = 0; k < n; k++) {
        Vector3 l{(float)(o[k].x - cen.x) * U, -(float)(o[k].y - cen.y) * U, 0};
        f[k] = Vector3Transform({l.x, l.y, h}, M);
        b[k] = Vector3Transform({l.x, l.y, -h}, M);
    }
    for (size_t k = 0; k < n; k++) {
        DrawLine3D(f[k], f[(k + 1) % n], c);
        DrawLine3D(b[k], b[(k + 1) % n], c);
        // depth edges at real corners, not along curves: where the outline turns, and at every corner drawn (even in a
        // straight line, like the seam an extrusion leaves)
        V2 a = o[(k + n - 1) % n], p = o[k], q = o[(k + 1) % n];
        double t1 = std::atan2(p.y - a.y, p.x - a.x), t2 = std::atan2(q.y - p.y, q.x - p.x);
        bool corner = std::fabs(std::remainder(t2 - t1, 2 * PI)) > 25 * DEG2RAD;
        if (!corner) for (auto& dp : d.pts) if (std::fabs(dp.x - p.x) < 1e-3 && std::fabs(dp.y - p.y) < 1e-3) { corner = true; break; }
        if (corner) DrawLine3D(f[k], b[k], c);
    }
}
// Lathe-turned cartridge meshes, built from the cartridge's profile. Axis along +X, head at x = 0.
struct RoundMesh { std::string key; Mesh caseM{}, bulletM{}, hullM{}, hullFiredM{}; bool ok = false, bullet = false, hull = false; };
std::vector<V2> hullProfile(const Cartridge& c, bool fired) {  // a shotshell's hull, from inside its brass head to the crimp
    if (c.kind != "shotshell") return {};
    double base = c.baseDia / 2, cr = std::min(3.0, c.caseLen * 0.08), x0 = std::min(c.rimThick, c.caseLen - cr - 0.5);
    if (fired) return {{x0, 0}, {x0, base}, {c.caseLen, base}, {c.caseLen, base * 0.88}};
    return {{x0, 0}, {x0, base}, {c.caseLen - cr, base}, {c.caseLen, base * 0.62}, {c.caseLen - 0.8, base * 0.2}, {c.caseLen - 0.8, 0}};
}
std::vector<V2> caseProfile(const Cartridge& c) {  // (x along the axis, radius), mm
    double rim = c.rimDia / 2, base = c.baseDia / 2, sh = c.shoulderDia / 2, neck = c.neckDia / 2;
    if (c.kind == "shotshell") {  // the brass head, a touch proud of the hull it holds
        double hl = std::clamp(c.headLen, c.rimThick + 0.5, c.caseLen - 1);
        return {{0, 0}, {0, rim}, {c.rimThick, rim}, {c.rimThick, base + 0.08}, {hl, base + 0.08}, {hl, base * 0.9}};
    }
    if (c.rocket()) {   // (0.10.17) the motor: a tube with its nozzle flaring out at the back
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
    if (c.kind == "shotshell") return {};  // the shot or slug is inside the hull
    auto shape = bulletShape(c);
    if (!shape.empty()) {  // the designed shape, closed on the axis at its base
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
static Mesh lathe(const std::vector<V2>& prof, double a0 = 0, double a1 = 2 * PI, int N = 18) {   // (a0..a1: part of a turn)
    int segs = (int)prof.size() - 1;
    Mesh m{};
    m.vertexCount = segs * N * 6; m.triangleCount = segs * N * 2;
    m.vertices = (float*)MemAlloc(m.vertexCount * 3 * sizeof(float));
    m.normals = (float*)MemAlloc(m.vertexCount * 3 * sizeof(float));
    m.texcoords = (float*)MemAlloc(m.vertexCount * 2 * sizeof(float));
    int k = 0;
    for (int s = 0; s < segs; s++) {
        V2 a = prof[s], b = prof[s + 1];
        double dx = b.x - a.x, dr = b.y - a.y, l = std::hypot(dx, dr);
        double nx = l > 0 ? -dr / l : 0, nr = l > 0 ? dx / l : 1;
        for (int i = 0; i < N; i++) {
            double t0 = a0 + (a1 - a0) * i / N, t1 = a0 + (a1 - a0) * (i + 1) / N;
            // wound so the outside faces out (the other way round, only the inside was drawn: rounds looked hollow)
            V2 q[6][2] = {{a, {t0, 0}}, {b, {t1, 0}}, {b, {t0, 0}}, {a, {t0, 0}}, {a, {t1, 0}}, {b, {t1, 0}}};
            for (auto& v : q) {
                double th = v[1].x;
                m.vertices[k * 3] = (float)(v[0].x * U); m.vertices[k * 3 + 1] = (float)(v[0].y * std::cos(th) * U); m.vertices[k * 3 + 2] = (float)(v[0].y * std::sin(th) * U);
                m.normals[k * 3] = (float)nx; m.normals[k * 3 + 1] = (float)(nr * std::cos(th)); m.normals[k * 3 + 2] = (float)(nr * std::sin(th));
                m.texcoords[k * 2] = 0; m.texcoords[k * 2 + 1] = 0; k++;
            }
        }
    }
    UploadMesh(&m, false);
    return m;
}
static RoundMesh& ensureRoundMesh(const Cartridge& c) {  // one set of meshes per cartridge (barrels can each take their own)
    char buf[320];
    std::snprintf(buf, sizeof buf, "%g/%g/%g/%g/%g/%g/%g/%g/%g/%g/%g/%d/%s/%g/%g/%g/%g", c.caseLen, c.rimDia, c.rimThick, c.baseDia, c.shoulderDia, c.shoulderAt, c.neckDia, c.bulletDia, c.oal, c.noseLen, c.bulletMass, (int)c.rimmed,
                  c.nose.c_str(), c.meplat, c.tailLen, c.tailDia, c.seat);
    std::string key = buf;
    for (auto& q : c.custom) key += "/" + std::to_string(q.x) + "," + std::to_string(q.y);
    key += "/" + c.kind + "/" + std::to_string(c.headLen);
    static std::map<std::string, RoundMesh> cache;
    RoundMesh& RM = cache[key];
    if (RM.ok) return RM;
    RM.caseM = lathe(caseProfile(c));
    auto bp = bulletProfile(c);
    RM.bullet = bp.size() >= 2;
    if (RM.bullet) RM.bulletM = lathe(bp);
    RM.hull = c.kind == "shotshell";
    if (RM.hull) { RM.hullM = lathe(hullProfile(c, false)); RM.hullFiredM = lathe(hullProfile(c, true)); }
    RM.key = key; RM.ok = true;
    return RM;
}
static Matrix alignX(Vector3 dir) {  // rotation taking +X onto dir
    Vector3 x{1, 0, 0}, d = Vector3Normalize(dir);
    float dot = Vector3DotProduct(x, d);
    if (dot > 0.9999f) return MatrixIdentity();
    if (dot < -0.9999f) return MatrixRotateY(PI);
    return MatrixRotate(Vector3Normalize(Vector3CrossProduct(x, d)), std::acos(dot));
}
// A bolt handle as designed (BodyDef handleShape/handleKnob/handleAt/handleRest/knobSize), in the part's own frame
// (world units, round its middle): the shaft's points from the axis out to the knob, and the knob's size
struct HandleGeo { std::vector<Vector3> pts; float knobR = 0; Vector3 knobDir{0, 0, 1}; bool ok = false; };
static HandleGeo handleGeo(const BodyDef& d) {
    HandleGeo g;
    if (d.handle <= 0) return g;
    V2 c = centroidOf(d);
    double x0 = 1e9, x1 = -1e9;
    for (auto& p : d.pts) { x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); }
    const float R = bodyDepth(d) / 2, L = (float)d.handle * U;
    const float hx = (float)(x0 + (x1 - x0) * d.handleAt - c.x) * U;
    const float rest = (float)d.handleRest * DEG2RAD;
    Vector3 out{0, -std::sin(rest), std::cos(rest)};   // straight out to your side, tipped down by its rest angle
    Vector3 o{hx, 0, 0};
    auto at = [&](Vector3 p, Vector3 dir, float t) { return Vector3Add(p, Vector3Scale(dir, t)); };
    g.pts.push_back(o);
    const std::string& sh = d.handleShape;
    if (sh == "bent") {   // out, then turned down (a sporter's bent handle)
        Vector3 p1 = at(o, out, R + L * 0.55f);
        Vector3 d2 = Vector3Normalize(Vector3Add(Vector3Scale(out, 0.45f), Vector3{0, -1, 0}));
        g.pts.push_back(p1); g.pts.push_back(at(p1, d2, L * 0.45f)); g.knobDir = d2;
    } else if (sh == "swept") {   // out and back toward the stock
        Vector3 p1 = at(o, out, R + L * 0.4f);
        Vector3 d2 = Vector3Normalize(Vector3Add(out, Vector3{-0.9f, -0.25f, 0}));
        g.pts.push_back(p1); g.pts.push_back(at(p1, d2, L * 0.6f)); g.knobDir = d2;
    } else {
        g.pts.push_back(at(o, out, R + L)); g.knobDir = out;
    }
    g.knobR = d.knobSize > 0 ? (float)d.knobSize / 2 * U : std::clamp((float)d.handle * 0.2f, 5.f, 9.f) * U;
    g.ok = true;
    return g;
}
bool boltHandle(const RB& r, BoltHandle& h) {
    const BodyDef& d = A.design.bodies[r.tmpl];
    if (!d.rollOn || d.handle <= 0) return false;
    HandleGeo g = handleGeo(d);
    if (!g.ok) return false;
    V2 c = centroidOf(d);
    double x0 = 1e9, x1 = -1e9;
    for (auto& p : d.pts) { x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); }
    h.localMM = x0 + (x1 - x0) * d.handleAt - c.x;
    h.restDeg = (float)d.handleRest;
    h.base = Vector3Transform(g.pts.front(), r.M);
    h.tip = Vector3Transform(g.pts.back(), r.M);
    h.radius = Vector3Length(Vector3{0, g.pts.back().y, g.pts.back().z});
    h.axis = Vector3Normalize(Vector3Subtract(Vector3Transform(Vector3Add(g.pts.front(), {1, 0, 0}), r.M), h.base));
    return true;
}
// the handle drawn: its shaft, then its knob (a ball, a pear, a flat "butter knife")
static void drawHandle(const BodyDef& d, Matrix M, bool hot) {
    HandleGeo g = handleGeo(d);
    if (!g.ok) return;
    Color hc = d.handleColor.empty() ? Color{226, 196, 124, 255} : hexColor(d.handleColor);
    if (hot) hc = shade(hc, 1.18f);
    const float shaft = std::clamp((float)d.handle * 0.07f, 1.8f, 3.4f) * U;
    std::vector<Vector3> w;
    for (auto& p : g.pts) w.push_back(Vector3Transform(p, M));
    setSpecular(0.6f);
    for (size_t i = 0; i + 1 < w.size(); i++) {
        drawCyl(w[i], w[i + 1], shaft, hc);
        if (i + 2 < w.size()) drawSphereLit(w[i + 1], shaft, hc);   // (the bend)
    }
    Vector3 tip = w.back(), dir = Vector3Normalize(Vector3Subtract(Vector3Transform(Vector3Add(g.pts.back(), g.knobDir), M), tip));
    const float k = g.knobR;
    const std::string& kn = d.handleShape == "flat" ? std::string("flat") : d.handleKnob;
    if (kn == "ball") drawSphereLit(tip, k, hc);
    else if (kn == "pear") {   // swelling out toward the end
        drawCyl(Vector3Subtract(tip, Vector3Scale(dir, k * 1.6f)), tip, k * 0.62f, hc);
        drawSphereLit(Vector3Subtract(tip, Vector3Scale(dir, k * 1.4f)), k * 0.62f, hc);
        drawSphereLit(tip, k, hc);
    } else if (kn == "flat") {   // a flat paddle, broad face up and down
        Matrix R = MatrixMultiply(MatrixScale(k * 2.6f, k * 0.55f, k * 1.7f), MatrixIdentity());
        Vector3 x = dir, up{0, 1, 0};
        Vector3 z = Vector3Normalize(Vector3CrossProduct(x, up)), y = Vector3CrossProduct(z, x);
        Matrix B = {x.x, y.x, z.x, 0, x.y, y.y, z.y, 0, x.z, y.z, z.z, 0, 0, 0, 0, 1};
        Vector3 mid = Vector3Subtract(tip, Vector3Scale(dir, k * 0.6f));
        drawMesh(G.cube, MatrixMultiply(MatrixMultiply(R, B), MatrixTranslate(mid.x, mid.y, mid.z)), hc);
    }
    setSpecular(0.3f);
}
// a turning bolt's designed lugs: blocks standing out round it, turning with it
static void drawLugs(const BodyDef& d, Matrix M) {
    const auto& L = d.lugs;
    V2 c = centroidOf(d);
    double x0 = 1e9, x1 = -1e9;
    for (auto& p : d.pts) { x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); }
    const float R = bodyDepth(d) / 2, h = (float)L.height * U, len = (float)L.length * U;
    const float wide = (float)((d.thick / 2 + L.height / 2) * L.width * PI / 180) * U;
    const float lx = (float)((L.rear ? x0 + L.at + L.length / 2 : x1 - L.at - L.length / 2) - c.x) * U;
    Color col = L.color.empty() ? shade(hexColor(d.color), 0.92f) : hexColor(L.color);
    for (int k = 0; k < L.count; k++) {
        float ang = (float)(L.angle + k * 360.0 / L.count) * DEG2RAD;
        Matrix B = MatrixMultiply(MatrixMultiply(MatrixScale(len, wide, h + 0.05f), MatrixTranslate(0, 0, R + h / 2 - 0.025f)), MatrixRotateX(-ang));
        drawMesh(G.cube, MatrixMultiply(MatrixMultiply(B, MatrixTranslate(lx, 0, 0)), M), col);
    }
}
// (0.10.17) The round on its own (the round designer). Cut: the half toward +z taken away, the cut face showing inside.
static double sampleR(const std::vector<V2>& p, double x) {   // the profile's widest radius at x (0 outside it)
    double r = 0; bool any = false;
    for (size_t i = 0; i + 1 < p.size(); i++) {
        double xa = p[i].x, xb = p[i + 1].x;
        if (x < std::min(xa, xb) - 1e-9 || x > std::max(xa, xb) + 1e-9) continue;
        double t = std::fabs(xb - xa) < 1e-9 ? 1 : (x - xa) / (xb - xa);
        double rr = std::fabs(xb - xa) < 1e-9 ? std::max(p[i].y, p[i + 1].y) : p[i].y + (p[i + 1].y - p[i].y) * t;
        r = any ? std::max(r, rr) : rr; any = true;
    }
    return any ? r : 0;
}
static void sectionStrip(const std::vector<V2>& prof, double x0, double x1, double inset, double rMax, float z, Matrix M, Color col) {
    if (x1 <= x0 + 1e-6) return;
    const int N = 32;
    auto P = [&](double x, double y) { return Vector3Transform({(float)(x * U), (float)(y * U), z}, M); };
    for (int i = 0; i < N; i++) {
        double xa = x0 + (x1 - x0) * i / N, xb = x0 + (x1 - x0) * (i + 1) / N;
        double ra = std::clamp(sampleR(prof, xa + 1e-6) - inset, 0.0, rMax), rb = std::clamp(sampleR(prof, xb - 1e-6) - inset, 0.0, rMax);
        if (ra <= 0 && rb <= 0) continue;
        Vector3 a = P(xa, ra), b = P(xb, rb), c = P(xb, -rb), d = P(xa, -ra);
        DrawTriangle3D(a, d, c, col); DrawTriangle3D(a, c, b, col);
        DrawTriangle3D(a, c, d, col); DrawTriangle3D(a, b, c, col);
    }
}
void drawRoundModel(const Cartridge& c, Matrix M, bool cut) {
    RoundMesh& RM = ensureRoundMesh(c);
    struct Half { Mesh caseM{}, bulletM{}, hullM{}; bool bullet = false, hull = false; };
    static std::map<std::string, Half> halves;
    const Mesh *cm = &RM.caseM, *bm = RM.bullet ? &RM.bulletM : nullptr, *hm = RM.hull ? &RM.hullM : nullptr;
    if (cut) {
        Half& H = halves[RM.key];
        if (!H.caseM.vertexCount) {
            H.caseM = lathe(caseProfile(c), PI, 2 * PI, 12);
            auto bp = bulletProfile(c); H.bullet = bp.size() >= 2; if (H.bullet) H.bulletM = lathe(bp, PI, 2 * PI, 12);
            H.hull = c.kind == "shotshell"; if (H.hull) H.hullM = lathe(hullProfile(c, false), PI, 2 * PI, 12);
        }
        cm = &H.caseM; bm = H.bullet ? &H.bulletM : nullptr; hm = H.hull ? &H.hullM : nullptr;
    }
    bool lead = c.kind == "paper" || c.kind == "muzzle";
    Color caseCol = c.kind == "paper" ? Color{226, 214, 186, 255} : c.kind == "caseless" ? Color{122, 98, 70, 255} : c.rocket() ? Color{110, 116, 104, 255} : Color{214, 168, 78, 255};
    if (c.rocket() && c.bodyColor) caseCol = shade(GetColor(c.bodyColor), 0.85f);
    Color pc = lead ? Color{128, 130, 136, 255} : Color{184, 102, 62, 255};
    if (c.bodyColor) pc = GetColor(c.bodyColor); else if (c.explosive()) pc = Color{88, 94, 62, 255};
    if (c.burnsAway() && !c.rocket()) setSpecular(0.15f); else setSurface(c.rocket() ? 0.5f : 1.f, c.rocket() ? 0.45f : 0.3f);
    drawMesh(*cm, M, caseCol);
    setSurface(c.bodyColor || c.explosive() ? 0.25f : 1.f, c.bodyColor || c.explosive() ? 0.5f : 0.3f);
    if (bm) drawMesh(*bm, M, pc);
    if (hm) { unsigned h = c.hullColor; setSpecular(0.35f); drawMesh(*hm, M, Color{(unsigned char)(h >> 24), (unsigned char)(h >> 16), (unsigned char)(h >> 8), 255}); }
    if (c.fins > 0) { setSurface(0.4f, 0.5f); drawRoundFins(c, M, c.bodyColor ? GetColor(c.bodyColor) : Color{70, 74, 66, 255}); }
    setSpecular(0.3f);
    if (!cut) return;
    // the cut face, in layers toward the eye: case, what's in it, the projectile, what's in that
    double L = std::max(c.oal, c.caseLen);
    float e = (float)(L * U * 0.0015);
    rlDrawRenderBatchActive();
    rlDisableDepthMask();   // (the layers painted in order over each other, not fighting over depth)
    auto cp = caseProfile(c), bp = bulletProfile(c);
    double xb = c.kind == "shotshell" ? c.caseLen : (bp.empty() ? c.caseLen : bp.front().x);
    double wall = std::max(0.25, c.baseDia * (c.rocket() ? 0.03 : 0.045)), head = c.burnsAway() ? 0 : c.rimThick + std::max(1.2, c.baseDia * 0.12);
    Color cutCase = c.rocket() ? Color{150, 154, 146, 255} : c.kind == "paper" ? Color{236, 226, 200, 255} : Color{236, 196, 110, 255};
    if (c.kind == "caseless") sectionStrip(cp, 0, c.caseLen, 0, 1e9, e, M, Color{140, 112, 80, 255});   // all propellant
    else if (c.kind == "shotshell") {
        unsigned h = c.hullColor;
        sectionStrip(hullProfile(c, false), 0, c.caseLen, 0, 1e9, e, M, Color{(unsigned char)(h >> 24), (unsigned char)(h >> 16), (unsigned char)(h >> 8), 255});
        sectionStrip(cp, 0, c.caseLen, 0, 1e9, 2 * e, M, cutCase);
        sectionStrip(hullProfile(c, false), c.headLen, c.caseLen - 3, 0.7, 1e9, 3 * e, M, Color{58, 60, 56, 255});   // powder, wad, shot
    } else {
        sectionStrip(cp, 0, c.caseLen, 0, 1e9, e, M, cutCase);
        if (c.rocket()) {   // the motor: its propellant grain round a hollow core, the nozzle behind
            double nz = std::min(c.caseLen * 0.25, c.baseDia / 2 * 1.1);
            sectionStrip(cp, nz + 0.5, c.caseLen - wall * 2, wall, 1e9, 2 * e, M, Color{96, 92, 84, 255});
            sectionStrip(cp, nz + 0.5, c.caseLen - wall * 2, wall, c.baseDia * 0.16, 3 * e, M, Color{26, 26, 30, 255});
        } else sectionStrip(cp, head, xb, wall, 1e9, 2 * e, M, c.burnsAway() ? Color{58, 60, 56, 255} : Color{70, 74, 64, 255});   // powder
    }
    if (bp.size() >= 2) {
        double x0 = bp.front().x, x1 = x0;
        for (auto& q : bp) x1 = std::max(x1, q.x);
        double R = c.bulletDia / 2, len = x1 - x0;
        if (c.explosive()) {   // a steel body, the fill, the fuze in the nose
            sectionStrip(bp, x0, x1, 0, 1e9, 4 * e, M, shade(pc, 1.15f));
            double fx0 = x0 + std::max(1.0, R * 0.25), fx1 = x1 - len * 0.16;
            sectionStrip(bp, fx0, fx1, std::max(0.6, R * 0.18), 1e9, 5 * e, M, c.fill == "heat" ? Color{214, 196, 120, 255} : Color{222, 200, 96, 255});
            sectionStrip(bp, x1 - len * 0.15, x1, std::max(0.4, R * 0.12), 1e9, 5 * e, M, Color{52, 52, 58, 255});
            if (c.fill == "heat") {   // the copper cone that becomes the jet
                double ca = fx0 + (fx1 - fx0) * 0.25, cb = fx1;
                auto P = [&](double x, double y) { return Vector3Transform({(float)(x * U), (float)(y * U), 6 * e}, M); };
                double rr = std::max(0.5, sampleR(bp, cb) - std::max(0.6, R * 0.18));
                Color cu{196, 112, 64, 255};
                for (int sd : {-1, 1}) {
                    Vector3 a = P(ca, 0), b = P(cb, sd * rr), b2 = P(cb, sd * rr * 0.86), a2 = P(ca + len * 0.04, 0);
                    DrawTriangle3D(a, b, b2, cu); DrawTriangle3D(a, b2, b, cu); DrawTriangle3D(a, b2, a2, cu); DrawTriangle3D(a, a2, b2, cu);
                }
            }
        } else if (!lead) {   // a jacket round a lead core
            sectionStrip(bp, x0, x1, 0, 1e9, 4 * e, M, Color{204, 122, 74, 255});
            sectionStrip(bp, x0 + 0.4, x1 - std::min(len * 0.25, R), std::max(0.3, R * 0.14), 1e9, 5 * e, M, Color{150, 152, 158, 255});
        } else sectionStrip(bp, x0, x1, 0, 1e9, 4 * e, M, Color{150, 152, 158, 255});
        if (c.tracer) sectionStrip(bp, x0, x0 + len * 0.18, 0, R * 0.35, 7 * e, M, Color{214, 70, 44, 255});
    }
    rlDrawRenderBatchActive();
    rlEnableDepthMask();
}
// (0.10.17) a round's fins: thin plates round its tail (a rocket's motor, or the base of a fin-stabilised projectile)
void roundFinBoxes(const Cartridge& c, std::vector<FinBox>& out) {
    out.clear();
    if (c.fins <= 0) return;
    double span = c.finSpanMM() / 2;
    double rBody = (c.rocket() ? c.baseDia : c.bulletDia) / 2;
    double chord = c.finChord > 0 ? c.finChord : std::max(rBody * 2.4, 4.0);
    double x0 = c.rocket() ? std::min(c.caseLen * 0.25, rBody * 1.1) : bulletBase(c);
    double hgt = std::max(0.5, span - rBody * 0.9), th = std::max(0.6, span * 0.05);
    for (int i = 0; i < c.fins; i++) out.push_back({x0 + chord / 2, rBody * 0.9 + hgt / 2, chord, hgt, th, 2 * PI * i / c.fins});
}
void drawRoundFins(const Cartridge& c, Matrix M, Color col) {
    std::vector<FinBox> fins;
    roundFinBoxes(c, fins);
    for (auto& f : fins) {
        Matrix L = MatrixMultiply(MatrixMultiply(MatrixScale((float)(f.len * U), (float)(f.h * U), (float)(f.th * U)), MatrixTranslate((float)(f.x * U), (float)(f.r * U), 0)), MatrixRotateX((float)f.ang));
        drawMesh(G.cube, MatrixMultiply(L, M), col);
    }
}
static void drawCartridgeAt(Vector3 o, Vector3 dir, bool caseOnly = false, float bright = 1.f, const Cartridge* cart = nullptr) {
    if (A.design.energy.on) return;   // an energy weapon holds no cartridges (its sim copy may still have made some)
    const Cartridge& c = cart ? *cart : A.design.breech.cart;
    RoundMesh& RM = ensureRoundMesh(c);
    Matrix M = MatrixMultiply(alignX(dir), MatrixTranslate(o.x, o.y, o.z));
    setSurface(1.f, 0.3f);  // polished brass and copper
    bool lead = c.kind == "paper" || c.kind == "muzzle";   // (0.10.2) a bare lead ball or bullet
    if (c.burnsAway()) {  // a block of propellant (caseless), a paper tube, or loose powder down a bore: matt
        setSpecular(0.15f);
        Color col = c.kind == "paper" ? Color{226, 214, 186, 255} : c.kind == "muzzle" ? Color{46, 46, 50, 255} : Color{122, 98, 70, 255};
        if (!caseOnly) drawMesh(RM.caseM, M, shade(col, bright));
        setSurface(1.f, 0.3f);
    } else drawMesh(RM.caseM, M, shade(Color{214, 168, 78, 255}, bright));
    if (lead) setSurface(0.6f, 0.55f);
    Color pc = lead ? Color{128, 130, 136, 255} : Color{184, 102, 62, 255};
    if (c.bodyColor) { pc = GetColor(c.bodyColor); setSurface(0.25f, 0.5f); }   // (0.10.17) painted: a shell, a warhead
    else if (c.explosive()) { pc = Color{88, 94, 62, 255}; setSurface(0.25f, 0.5f); }
    if (!caseOnly && RM.bullet) drawMesh(RM.bulletM, M, shade(pc, bright));
    if (!caseOnly && c.fins > 0) drawRoundFins(c, M, shade(c.bodyColor ? GetColor(c.bodyColor) : Color{70, 74, 66, 255}, bright));
    if (lead || c.bodyColor || c.explosive()) setSurface(1.f, 0.3f);
    if (RM.hull) {
        unsigned h = c.hullColor;
        setSpecular(0.35f);  // plastic
        drawMesh(caseOnly ? RM.hullFiredM : RM.hullM, M, shade(Color{(unsigned char)(h >> 24), (unsigned char)(h >> 16), (unsigned char)(h >> 8), 255}, bright));
    }
    setSpecular(0.3f);
}
// (0.10.20) a stripper clip: a spring-steel channel behind the case heads, its sides curled forward round the rims'
// edges so the rims slide in it and can't fall out. top: the end the thumb presses (world); dn: along the clip toward
// the magazine; fw: along the rounds, toward their noses (the rims' plane at top). Room for n rounds, `left` of them
// still on it at its bottom end; slide (0..1, or < 0): how far the next round has gone off it, exitMM beyond its end.
void drawStripperClip(Vector3 top, Vector3 fw, Vector3 dn, int n, int left, const Cartridge& c, double slide, double exitMM) {
    fw = Vector3Normalize(fw);
    dn = Vector3Normalize(Vector3Subtract(dn, Vector3Scale(fw, Vector3DotProduct(dn, fw))));
    Vector3 X = Vector3CrossProduct(fw, dn);
    n = std::max(1, n);
    double head = std::max(4.0, c.headDia()), rimD = std::max(head, c.rimDia), rimT = std::max(0.8, c.rimThick);
    double step = std::max(head * 0.92, rimD * 0.96), len = step * n + 3;
    double w = rimD + 0.4, t = 0.45;   // inside width, sheet thickness (mm)
    // local (l along dn, f along fw, x across) in mm -> world
    Matrix B{dn.x, fw.x, X.x, top.x, dn.y, fw.y, X.y, top.y, dn.z, fw.z, X.z, top.z, 0, 0, 0, 1};
    auto box = [&](double l0, double l1, double f0, double f1, double x0, double x1, Color col) {
        Matrix L = MatrixMultiply(MatrixScale((float)((l1 - l0) * U), (float)((f1 - f0) * U), (float)((x1 - x0) * U)),
                                  MatrixTranslate((float)((l0 + l1) / 2 * U), (float)((f0 + f1) / 2 * U), (float)((x0 + x1) / 2 * U)));
        drawMesh(G.cube, MatrixMultiply(L, B), col);
    };
    auto pt = [&](double l, double f, double x) { return Vector3Transform({(float)(l * U), (float)(f * U), (float)(x * U)}, B); };
    Color steel{54, 58, 66, 255}, edge{86, 90, 98, 255};
    setSurface(0.85f, 0.38f);
    double front = rimT + 0.35;   // the curls sit just in front of the rims (in the extractor groove of a rimless case)
    box(0, len, -t - 0.15, -0.15, -w / 2 - t, w / 2 + t, steel);   // the back of the channel, behind the case heads
    for (int sd : {-1, 1}) {
        box(0, len, -t - 0.15, front + t, sd > 0 ? w / 2 : -w / 2 - t, sd > 0 ? w / 2 + t : -w / 2, steel);   // a side wall
        double in = std::min(1.4, rimD * 0.12);
        box(0, len, front, front + t, sd > 0 ? w / 2 - in : -w / 2, sd > 0 ? w / 2 : -w / 2 + in, steel);   // curled in over the rim
        drawCyl(pt(0, front + t / 2, sd * (w / 2 - in)), pt(len, front + t / 2, sd * (w / 2 - in)), (float)(t * 0.75 * U), edge);   // its rolled edge
        // the dimples near each end that keep the rounds from sliding out of the channel endways
        drawSphereLit(pt(0.9, front - 0.2, sd * (w / 2 - in * 0.4)), (float)(0.45 * U), edge);
        drawSphereLit(pt(len - 0.9, front - 0.2, sd * (w / 2 - in * 0.4)), (float)(0.45 * U), edge);
    }
    box(-t, 0, -t - 0.15, front * 0.6, -w / 2 - t, w / 2 + t, steel);   // a tab bent across the thumb's end
    setSurface(1.f, 0.3f);
    for (int j = 0; j < std::min(left, n); j++) {   // the rounds left, at the bottom end (the thumb pushed them down)
        double at = len - 1.5 - step * (j + 0.5);
        if (slide >= 0) { at += step * slide; if (j == 0) at += slide * exitMM; }
        Vector3 h = Vector3Add(top, Vector3Scale(dn, (float)(at * U)));
        drawCartridgeAt(h, fw);
    }
    setSpecular(0.3f);
}
// (0.10.20) where a clip sits in its guides over a magazine (design mm, the part as drawn): its thumb end, and the way
// down into the magazine; the rounds' direction is fw
bool clipSeatOf(const Design& D, const BodyDef& m, V2& top, V2& dn, V2& fw) {
    if (m.gen.on && m.gen.side) return false;   // (a magazine across the gun: the clip would go in from the side)
    V2 mid, f;
    if (!magMouth(D, m, mid, f)) return false;
    V2 c = centroidOf(m), up{f.y, -f.x};
    if ((mid.x - c.x) * up.x + (mid.y - c.y) * up.y < 0) up = {-up.x, -up.y};   // away from the magazine's body
    const Cartridge& cc = D.breech.cart;
    double head = std::max(4.0, cc.headDia()), rimD = std::max(head, cc.rimDia);
    double step = std::max(head * 0.92, rimD * 0.96), len = step * std::max(1, m.clipSize) + 3;
    V2 hd{mid.x - f.x * cc.oal / 2, mid.y - f.y * cc.oal / 2};
    double off = head / 2 + 1.0 + len;   // its bottom end just clear of the top round in the magazine
    top = {hd.x + up.x * off, hd.y + up.y * off};
    dn = {-up.x, -up.y}; fw = f;
    return true;
}
double stripperClipLen(const Cartridge& c, int n) {
    double head = std::max(4.0, c.headDia()), rimD = std::max(head, c.rimDia);
    return std::max(head * 0.92, rimD * 0.96) * std::max(1, n) + 3;
}
bool clipSeatNow(V2& top, V2& dn, V2& fw, float& z, int& n) {
    if (!A.S) return false;
    sim::Body* m = sim::clipTarget(*A.S);
    if (!m || !m->d) return false;
    V2 t0, d0, f0;
    if (!clipSeatOf(A.S->design, *m->d, t0, d0, f0)) return false;
    auto toW = [&](V2 p) -> V2 {   // a point of the magazine as drawn, where it is now (mm)
        if (m->fixed) return p;
        V2 w = sim::wpt(*m, {p.x / 1000 - m->x0, p.y / 1000 - m->y0});
        return {w.x * 1000, w.y * 1000};
    };
    top = toW(t0);
    V2 a = toW({t0.x + d0.x * 10, t0.y + d0.y * 10}), b = toW({t0.x + f0.x * 10, t0.y + f0.y * 10});
    dn = {(a.x - top.x) / 10, (a.y - top.y) / 10}; fw = {(b.x - top.x) / 10, (b.y - top.y) / 10};
    int mi = A.design.bodyIndex(m->id);
    z = mi >= 0 ? bodyZ(mi) : 0;
    n = std::max(1, m->d->clipSize);
    return true;
}
static void drawSeatedClip() {
    if (!A.S) return;
    int left = sim::clipSeatedLeft(*A.S);
    V2 top, dn, fw; float z; int n;
    if (left < 0 || !clipSeatNow(top, dn, fw, z, n)) return;
    if (std::getenv("GUNSMITH_CLIPDBG")) std::printf("seated clip: %d left, top %.1f %.1f down %.2f %.2f fw %.2f %.2f z %.2f\n", left, top.x, top.y, dn.x, dn.y, fw.x, fw.y, z);
    Vector3 T = W3(top, z);
    Vector3 Dn = Vector3Subtract(W3({top.x + dn.x * 10, top.y + dn.y * 10}, z), T), Fw = Vector3Subtract(W3({top.x + fw.x * 10, top.y + fw.y * 10}, z), T);
    const Cartridge& c = A.design.breech.cart;
    drawStripperClip(T, Fw, Dn, n, left, c, sim::clipSlide(*A.S), std::max(4.0, c.headDia()) / 2 + 2);
}
static void drawCartridge(const std::string& bodyId, V2 face, float zc, bool caseOnly = false, const Cartridge* cart = nullptr, const V2* muzzle = nullptr) {
    V2 to{face.x + 1, face.y};   // along the bore: toward the muzzle when there is one (a barrel can point any way)
    if (muzzle) { double dx = muzzle->x - face.x, dy = muzzle->y - face.y, l = std::hypot(dx, dy); if (l > 1) to = {face.x + dx / l, face.y + dy / l}; }
    V2 f = curMM(bodyId, face), ax = curMM(bodyId, to);
    Vector3 o = W3(f, zc), dir = Vector3Normalize(Vector3Subtract(W3(ax, zc), o));
    drawCartridgeAt(o, dir, caseOnly, 1.f, cart);
}
// a round's direction in a magazine whose round angle is set by hand: from the bore, + nose up
static V2 setRoundDir(const BreechDef& br, const BodyDef& d) {
    double gx = br.hasMuzzle && br.hasFace ? br.muzzle.x - br.face.x : 1, gy = br.hasMuzzle && br.hasFace ? br.muzzle.y - br.face.y : 0, l = std::hypot(gx, gy);
    V2 g = l > 1e-9 ? V2{gx / l, gy / l} : V2{1, 0}, up{g.y, -g.x};
    double a = d.roundAngle * DEG2RAD;
    return {g.x * std::cos(a) + up.x * std::sin(a), g.y * std::cos(a) + up.y * std::sin(a)};
}
static void drawMagRounds(const RB& r, int rounds, int skip = 0) {  // skip: top slots shown elsewhere  // rounds stacked inside a magazine, top round at the lips
    auto& br = A.design.breech;
    if (!br.on || rounds <= 0) return;
    const BodyDef& d = A.design.bodies[r.tmpl];
    V2 c = centroidOf(d);
    if (!d.feedPawl.empty() && d.roundPath.size() >= 2 && d.roundStyle != "line") {
        // a belt: the next round waits in the tray at the first path point, the rest hang out of the left side, linked
        double dia = br.cart.headDia() * 1.02, oal = br.cart.oal, pitch = dia * 1.25;
        double mx = br.hasMuzzle && br.hasFace ? br.muzzle.x - br.face.x : 1, my = br.hasMuzzle && br.hasFace ? br.muzzle.y - br.face.y : 0;
        V2 p0 = d.roundPath[0], p1 = d.roundPath[1];
        double l = std::max(1e-9, std::hypot(p1.x - p0.x, p1.y - p0.y));
        V2 u{(p1.x - p0.x) / l, (p1.y - p0.y) / l}, fwd{-u.y, u.x};
        if (fwd.x * mx + fwd.y * my < 0) fwd = {-fwd.x, -fwd.y};
        V2 head{p0.x - fwd.x * oal / 2, p0.y - fwd.y * oal / 2};
        bool waiting = r.sb && !r.sb->top && !r.sb->indexReady;  // just stripped: the tray is empty until the pawl moves the belt
        int n = std::min(rounds, 40);
        for (int k = skip; k < n; k++) {
            float z = -(float)((k + (waiting ? 1 : 0)) * pitch) * U;
            Vector3 o = Vector3Transform({(float)(head.x - c.x) * U, -(float)(head.y - c.y) * U, z}, r.M);
            Vector3 o2 = Vector3Transform({(float)(head.x + fwd.x - c.x) * U, -(float)(head.y + fwd.y - c.y) * U, z}, r.M);
            drawCartridgeAt(o, Vector3Normalize(Vector3Subtract(o2, o)));
            // its link: a band round the case, joined to the next
            Vector3 lk = Vector3Transform({(float)(head.x + fwd.x * oal * 0.35 - c.x) * U, -(float)(head.y + fwd.y * oal * 0.35 - c.y) * U, z}, r.M);
            Vector3 lk2 = Vector3Transform({(float)(head.x + fwd.x * oal * 0.35 - c.x) * U, -(float)(head.y + fwd.y * oal * 0.35 - c.y) * U, z - (float)pitch * U}, r.M);
            if (k + 1 < n) drawCyl(lk, lk2, (float)(dia * 0.16) * U, Color{70, 72, 78, 255});
        }
        return;
    }
    if (d.roundPath.size() >= 2) {  // along the path you drew: side by side across it, or nose to tail along it
        bool line = d.roundStyle == "line";
        double dia = br.cart.headDia() * 1.02, oal = br.cart.oal;
        bool dbl = magStackOf(d) == 2;
        double pitch = line ? oal * 1.01 : (dbl ? dia * 0.56 : dia * 0.98);
        double mx = br.hasMuzzle && br.hasFace ? br.muzzle.x - br.face.x : 1, my = br.hasMuzzle && br.hasFace ? br.muzzle.y - br.face.y : 0;
        std::vector<double> cum{0};
        for (size_t i = 0; i + 1 < d.roundPath.size(); i++) cum.push_back(cum.back() + std::hypot(d.roundPath[i + 1].x - d.roundPath[i].x, d.roundPath[i + 1].y - d.roundPath[i].y));
        int n = std::min(rounds, d.magCap);
        for (int k = skip; k < n; k++) {
            double s = (line ? 0 : dia / 2) + k * pitch;
            if (s > cum.back() + 1e-6) break;   // no room left on the path
            size_t i = 0;
            while (i + 2 < d.roundPath.size() && s > cum[i + 1]) i++;
            V2 a = d.roundPath[i], b = d.roundPath[i + 1];
            double l = std::max(1e-9, cum[i + 1] - cum[i]);
            V2 u{(b.x - a.x) / l, (b.y - a.y) / l}, m{a.x + u.x * (s - cum[i]), a.y + u.y * (s - cum[i])};
            V2 fwd, head;
            if (line) { fwd = u; head = m; }   // its head towards the mouth, nose pointing in
            else { fwd = {-u.y, u.x}; if (fwd.x * mx + fwd.y * my < 0) fwd = {-fwd.x, -fwd.y}; if (d.roundSet) fwd = setRoundDir(br, d); head = {m.x - fwd.x * oal / 2, m.y - fwd.y * oal / 2}; }
            float z = (!line && dbl) ? (k % 2 ? 1.f : -1.f) * (float)(dia * 0.25) * U : 0;
            Vector3 o = Vector3Transform({(float)(head.x - c.x) * U, -(float)(head.y - c.y) * U, z}, r.M);
            Vector3 o2 = Vector3Transform({(float)(head.x + fwd.x - c.x) * U, -(float)(head.y + fwd.y - c.y) * U, z}, r.M);
            drawCartridgeAt(o, Vector3Normalize(Vector3Subtract(o2, o)));
        }
        return;
    }
    if (d.gen.on && d.gen.side) {   // across the gun: stacked from the mouth outward, staggered for double stack
        double dia = br.cart.headDia() * 1.02, pitch = d.gen.stack == 2 ? dia * 0.56 : dia * 0.98;
        double mx = br.hasMuzzle && br.hasFace ? br.muzzle.x - br.face.x : 1, my = br.hasMuzzle && br.hasFace ? br.muzzle.y - br.face.y : 0, ml = std::hypot(mx, my);
        V2 fwd = ml > 0 ? V2{mx / ml, my / ml} : V2{1, 0};
        V2 mid{d.gen.top.x, d.gen.top.y + 3 + dia / 2};
        float sd = d.gen.side > 0 ? 1.f : -1.f;
        int n = std::min(rounds, d.magCap);
        for (int k = skip; k < n; k++) {
            double across = 3 + dia / 2 + k * pitch - d.thick / 2;   // from the magazine's middle, toward its far end
            V2 m{mid.x, mid.y + (d.gen.stack == 2 ? (k % 2 ? 1 : -1) * dia * 0.25 : 0)};
            V2 head{m.x - fwd.x * br.cart.oal / 2, m.y - fwd.y * br.cart.oal / 2};
            float z = sd * (float)across * U;
            Vector3 o = Vector3Transform({(float)(head.x - c.x) * U, -(float)(head.y - c.y) * U, z}, r.M);
            Vector3 o2 = Vector3Transform({(float)(head.x + fwd.x - c.x) * U, -(float)(head.y + fwd.y - c.y) * U, z}, r.M);
            drawCartridgeAt(o, Vector3Normalize(Vector3Subtract(o2, o)));
        }
        return;
    }
    if (d.gen.on) {  // generated magazine: rounds follow its centreline, staggered for double stack
        double dia = br.cart.headDia() * 1.02, pitch = magStackOf(d) == 2 ? dia * 0.56 : dia * 0.98;
        double mx = br.hasMuzzle && br.hasFace ? br.muzzle.x - br.face.x : 1, my = br.hasMuzzle && br.hasFace ? br.muzzle.y - br.face.y : 0;
        int n = std::min(rounds, d.magCap);
        for (int k = skip; k < n; k++) {
            double s = 3 + dia / 2 + k * pitch, phi;
            V2 m = magCentre(d.gen, s, &phi);
            V2 fwd{std::cos(phi * DEG2RAD), -std::sin(phi * DEG2RAD)};
            if (fwd.x * mx + fwd.y * my < 0) fwd = {-fwd.x, -fwd.y};   // a magazine on top: they still point at the muzzle
            if (d.roundSet) fwd = setRoundDir(br, d);
            V2 head{m.x - fwd.x * br.cart.oal / 2, m.y - fwd.y * br.cart.oal / 2};
            float z = magStackOf(d) == 2 ? (k % 2 ? 1.f : -1.f) * (float)(dia * 0.25) * U : 0;
            Vector3 o = Vector3Transform({(float)(head.x - c.x) * U, -(float)(head.y - c.y) * U, z}, r.M);
            Vector3 o2 = Vector3Transform({(float)(head.x + fwd.x - c.x) * U, -(float)(head.y + fwd.y - c.y) * U, z}, r.M);
            drawCartridgeAt(o, Vector3Normalize(Vector3Subtract(o2, o)));
        }
        return;
    }
    double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
    for (auto& p : d.pts) { x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); y0 = std::min(y0, p.y); y1 = std::max(y1, p.y); }
    double sp = br.roundDia * 0.92, room = y1 - y0 - 3;
    int n = std::min(rounds, std::max(0, (int)(room / sp)));
    double xc = (x0 + x1) / 2 - br.roundLen / 2;
    Vector3 o0 = Vector3Transform({0, 0, 0}, r.M), ox = Vector3Transform({1, 0, 0}, r.M);
    Vector3 dir = Vector3Normalize(Vector3Subtract(ox, o0));
    for (int k = skip; k < n; k++) {
        double ly = y0 + 1.5 + br.roundDia / 2 + k * sp, lx = xc + ((k % 2) ? 0.6 : -0.6);
        // follow the slant of the magazine body: shift each round by the part's local slope
        Vector3 o = Vector3Transform({(float)(lx - c.x) * U, -(float)(ly - c.y) * U, 0}, r.M);
        drawCartridgeAt(o, dir);
    }
}
// ---------------------------------------------------------------- springs
// Each spring is one mesh: a coil is a single smooth tube along its helix, a leaf a single strip. The shape is
// recomputed only when the spring moves and written into the mesh's existing GPU buffers, so a spring costs one
// draw call instead of a hundred little cylinders.
struct DynMesh { Mesh m{}; int verts = 0, tris = 0; bool ok = false; std::vector<float> key; };
static std::vector<DynMesh> gSpringMeshes;   // by slot: three per joint (whole, and the two halves of a buckled coil)
static DynMesh& springSlot(size_t i) { if (gSpringMeshes.size() <= i) gSpringMeshes.resize(i + 1); return gSpringMeshes[i]; }
static bool prepare(DynMesh& d, int verts, int tris) {  // make room for this many vertices and triangles; true if new
    if (d.ok && d.verts == verts && d.tris == tris) return false;
    if (d.ok) UnloadMesh(d.m);
    d.m = Mesh{};
    d.m.vertexCount = verts; d.m.triangleCount = tris;
    d.m.vertices = (float*)MemAlloc(verts * 3 * sizeof(float));
    d.m.normals = (float*)MemAlloc(verts * 3 * sizeof(float));
    d.m.texcoords = (float*)MemAlloc(verts * 2 * sizeof(float));
    d.m.indices = (unsigned short*)MemAlloc(tris * 3 * sizeof(unsigned short));
    d.verts = verts; d.tris = tris; d.ok = true; d.key.clear();
    return true;
}
static void finish(DynMesh& d, bool fresh) {
    if (fresh) { UploadMesh(&d.m, true); return; }
    UpdateMeshBuffer(d.m, RL_DEFAULT_SHADER_ATTRIB_LOCATION_POSITION, d.m.vertices, d.verts * 3 * sizeof(float), 0);
    UpdateMeshBuffer(d.m, RL_DEFAULT_SHADER_ATTRIB_LOCATION_NORMAL, d.m.normals, d.verts * 3 * sizeof(float), 0);
}
static void drawDyn(const DynMesh& d, Color c) {
    rlDisableBackfaceCulling();   // thin wire and strips: never let a wrong winding hide a face
    drawMesh(d.m, MatrixIdentity(), c);
    rlEnableBackfaceCulling();
}
// A coil spring from a to b: `turns` active coils plus a closed coil at each end, the way real springs are wound,
// so it looks solid at its solid height. The wire stays round however far it's compressed. `bow`: a buckled spring
// bends into a smooth arc, out by this much (world units, and that way) at its middle.
static void drawCoil(size_t slot, Vector3 a, Vector3 b, float coilR, float wireR, double activeTurns, Color c, Vector3 bow = {0, 0, 0}) {
    Vector3 d = Vector3Subtract(b, a);
    float L = Vector3Length(d);
    if (L < 1e-4f) return;
    int turns = std::clamp((int)std::lround(activeTurns), 1, 60), total = turns + 2;
    const int SEG = 14, SIDES = 8;
    int rings = total * SEG + 1;
    if (rings * SIDES > 65000) return;
    DynMesh& D = springSlot(slot);
    bool fresh = prepare(D, rings * SIDES, (rings - 1) * SIDES * 2);
    std::vector<float> key = {a.x, a.y, a.z, b.x, b.y, b.z, coilR, wireR, bow.x, bow.y, bow.z};
    if (fresh || key != D.key) {
        D.key = key;
        Vector3 ax0 = Vector3Scale(d, 1 / L);
        float bowL = Vector3Length(bow);
        Vector3 up = bowL > 1e-6f ? Vector3Scale(bow, 1 / bowL) : std::fabs(ax0.y) < 0.9f ? Vector3{0, 1, 0} : Vector3{1, 0, 0};
        Vector3 w = Vector3Normalize(Vector3CrossProduct(ax0, up));   // across the bend: the same all along
        float wd = 2 * wireR, span = std::max(L - wd, 1e-4f);
        float e = std::min(wd, span / total), act = (span - 2 * e) / turns;   // pitch of the closed end coils and the active ones
        float* P = D.m.vertices; float* N = D.m.normals;
        for (int r = 0; r < rings; r++) {
            float s = (float)r / SEG;   // coils from the a end
            float z = wireR + e * std::min(s, 1.f) + act * std::clamp(s - 1, 0.f, (float)turns) + e * std::max(0.f, s - 1 - turns);
            float pitch = (s < 1 || s > 1 + turns) ? e : act;
            float ang = s * 2 * PI, ca = std::cos(ang), sa = std::sin(ang);
            // the middle line: straight, or a half wave out to `bow` at the middle, with the coil square to it
            float tt = std::clamp(z / L, 0.f, 1.f);
            Vector3 mid = Vector3Add(Vector3Add(a, Vector3Scale(ax0, z)), Vector3Scale(bow, std::sin(PI * tt)));
            Vector3 ax = Vector3Normalize(Vector3Add(ax0, Vector3Scale(bow, PI / L * std::cos(PI * tt))));
            Vector3 v = Vector3Normalize(Vector3CrossProduct(ax, w)), u = Vector3CrossProduct(v, ax);
            Vector3 rad = Vector3Add(Vector3Scale(u, ca), Vector3Scale(v, sa));
            Vector3 ctr = Vector3Add(mid, Vector3Scale(rad, coilR));
            Vector3 T = Vector3Normalize(Vector3Add(Vector3Scale(ax, pitch), Vector3Scale(Vector3Add(Vector3Scale(u, -sa), Vector3Scale(v, ca)), coilR * 2 * PI)));
            Vector3 B = Vector3Normalize(Vector3CrossProduct(T, rad)), Nn = Vector3CrossProduct(B, T);
            for (int k = 0; k < SIDES; k++) {
                float ph = 2 * PI * k / SIDES;
                Vector3 n = Vector3Add(Vector3Scale(Nn, std::cos(ph)), Vector3Scale(B, std::sin(ph)));
                int i = (r * SIDES + k) * 3;
                P[i] = ctr.x + n.x * wireR; P[i + 1] = ctr.y + n.y * wireR; P[i + 2] = ctr.z + n.z * wireR;
                N[i] = n.x; N[i + 1] = n.y; N[i + 2] = n.z;
            }
        }
        if (fresh) {
            unsigned short* I = D.m.indices;
            int t = 0;
            for (int r = 0; r + 1 < rings; r++)
                for (int k = 0; k < SIDES; k++) {
                    unsigned short i0 = r * SIDES + k, i1 = r * SIDES + (k + 1) % SIDES, i2 = (r + 1) * SIDES + k, i3 = (r + 1) * SIDES + (k + 1) % SIDES;
                    I[t++] = i0; I[t++] = i1; I[t++] = i2;
                    I[t++] = i1; I[t++] = i3; I[t++] = i2;
                }
        }
        finish(D, fresh);
    }
    drawDyn(D, c);
}
// A leaf spring: a flat strip bent along a quadratic curve from its root, through mid, to its tip.
static void drawLeaf(size_t slot, Vector3 a, Vector3 mid, Vector3 b, float thick, float width, Color c) {
    const int K = 12;   // points along the leaf
    DynMesh& D = springSlot(slot);
    bool fresh = prepare(D, (K + 1) * 8, K * 8);
    std::vector<float> key = {a.x, a.y, a.z, mid.x, mid.y, mid.z, b.x, b.y, b.z, thick, width};
    if (fresh || key != D.key) {
        D.key = key;
        float* P = D.m.vertices; float* N = D.m.normals;
        auto at = [&](float t) {
            return Vector3Add(Vector3Add(Vector3Scale(a, (1 - t) * (1 - t)), Vector3Scale(mid, 2 * (1 - t) * t)), Vector3Scale(b, t * t));
        };
        Vector3 Z{0, 0, 1};
        for (int k = 0; k <= K; k++) {
            float t = (float)k / K;
            Vector3 q = at(t), tg = Vector3Subtract(at(std::min(1.f, t + 0.01f)), at(std::max(0.f, t - 0.01f)));
            Vector3 m = Vector3Normalize(Vector3CrossProduct(Z, tg));   // across the strip, in the side-view plane
            Vector3 c0 = Vector3Add(q, Vector3Add(Vector3Scale(m, thick / 2), Vector3Scale(Z, width / 2)));
            Vector3 c1 = Vector3Add(q, Vector3Add(Vector3Scale(m, thick / 2), Vector3Scale(Z, -width / 2)));
            Vector3 c2 = Vector3Add(q, Vector3Add(Vector3Scale(m, -thick / 2), Vector3Scale(Z, -width / 2)));
            Vector3 c3 = Vector3Add(q, Vector3Add(Vector3Scale(m, -thick / 2), Vector3Scale(Z, width / 2)));
            Vector3 face[4][3] = {{c0, c1, m}, {c2, c3, Vector3Negate(m)}, {c3, c0, Z}, {c1, c2, Vector3Negate(Z)}};
            for (int f = 0; f < 4; f++)
                for (int e = 0; e < 2; e++) {
                    int i = (k * 8 + f * 2 + e) * 3;
                    Vector3 p = face[f][e], n = face[f][2];
                    P[i] = p.x; P[i + 1] = p.y; P[i + 2] = p.z;
                    N[i] = n.x; N[i + 1] = n.y; N[i + 2] = n.z;
                }
        }
        if (fresh) {
            unsigned short* I = D.m.indices;
            int t = 0;
            for (int k = 0; k < K; k++)
                for (int f = 0; f < 4; f++) {
                    unsigned short p0 = k * 8 + f * 2, q0 = p0 + 1, p1 = p0 + 8, q1 = q0 + 8;
                    I[t++] = p0; I[t++] = q0; I[t++] = p1;
                    I[t++] = q0; I[t++] = q1; I[t++] = p1;
                }
        }
        finish(D, fresh);
    }
    drawDyn(D, c);
}
static float partZ(const std::string& id) { int i = A.design.bodyIndex(id); return i >= 0 ? bodyZ(i) : 0.f; }
BenchLayout benchLayout() {
    BenchLayout L;
    const Design& D = A.design;
    double x0 = 1e9, x1 = -1e9, y1 = -1e9, z0 = 1e9, z1 = -1e9;
    for (auto& b : D.bodies) {
        for (auto& p : b.pts) { x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); y1 = std::max(y1, p.y); }
        z0 = std::min(z0, b.z - b.thick / 2); z1 = std::max(z1, b.z + b.thick / 2);
    }
    if (x0 > x1) { x0 = 0; x1 = 200; y1 = 60; z0 = -10; z1 = 10; }
    L.x0 = x0 - 320; L.x1 = x1 + 320;
    L.top = y1 + 25;                         // just under the gun's lowest point
    L.zFront = z1 + 160; L.zBack = z0 - 420;
    L.rulerLen = (x1 - x0) > 380 ? 600 : 300;
    L.rulerX0 = std::floor(x0 / 10) * 10;
    L.rulerZ = z1 + 70;                      // standing on its edge in front of the gun, its scale facing you
    L.ok = true;
    return L;
}
static void drawWorkbench() {
    BenchLayout L = benchLayout();
    auto P = [&](double x, double y, double z) { return Vector3{(float)x * U, -(float)y * U, (float)z * U}; };
    const Color wood{132, 94, 62, 255}, woodDark{104, 72, 48, 255}, steel{184, 188, 196, 255}, ink{30, 32, 36, 255};
    // the top, and its legs
    drawBox(P((L.x0 + L.x1) / 2, L.top + 22, (L.zFront + L.zBack) / 2), {(float)(L.x1 - L.x0) * U, 44 * U, (float)(L.zFront - L.zBack) * U}, wood);
    for (double lx : {L.x0 + 70, L.x1 - 70})
        for (double lz : {L.zFront - 70, L.zBack + 70}) drawBox(P(lx, L.top + 44 + 360, lz), {70 * U, 720 * U, 70 * U}, woodDark);
    // the ruler: a steel rule on its edge, 20 mm tall, marked every millimetre (every 1/16" in imperial)
    bool imp = CFG.units == Units::Imperial;
    double len = L.rulerLen, rz = L.rulerZ, rtop = L.top - 20;
    drawBox(P(L.rulerX0 + len / 2, L.top - 10, rz), {(float)len * U, 20 * U, 1.2f * U}, steel);
    double step = imp ? 25.4 / 16 : 1;
    int n = (int)(len / step);
    for (int k = 0; k <= n; k++) {
        double x = L.rulerX0 + k * step;
        int big = imp ? 16 : 10, mid = imp ? 8 : 5;
        double h = k % big == 0 ? 9 : k % mid == 0 ? 6 : (imp && k % 4 == 0) ? 4.5 : 3;
        drawBox(P(x, rtop + h / 2, rz + 0.7), {0.35f * U, (float)h * U, 0.2f * U}, ink);
    }
    // dressing (Smiffy's layout; 0.9.7: no gun mount, the gun lies on the bench): ammo boxes, loose cases and a magazine rack on the left,
    // oil cans on the right; past the gun's ends so the side view stays clear
    double ty = L.top, gx0 = L.x0 + 320, gx1 = L.x1 - 320, gl = gx1 - gx0, zm = (L.zFront + L.zBack) / 2;
    const Color maroon{122, 34, 34, 255}, brass{214, 168, 78, 255}, grey{150, 154, 160, 255};
    // ammo boxes
    drawBox(P(gx0 - 210, ty - 30, L.zBack + 230), {130 * U, 60 * U, 90 * U}, maroon);
    drawBox(P(gx0 - 210, ty - 61, L.zBack + 230), {134 * U, 3 * U, 94 * U}, shade(maroon, 0.8f));
    drawBox(P(gx0 - 230, ty - 25, L.zBack + 360), {70 * U, 50 * U, 120 * U}, maroon);
    // a few empty cases, lying about and standing
    const double cs[][4] = {{-120, 300, 0.4, 0}, {-95, 330, 1.9, 0}, {-150, 270, 2.8, 0}, {-110, 380, 0, 1}};
    for (auto& c : cs) {
        double x = gx0 + c[0], z = L.zBack + c[1];
        if (c[3] > 0) drawCyl(P(x, ty, z), P(x, ty - 19, z), 4.8f * U, brass);
        else drawCyl(P(x, ty - 4.8, z), P(x + 19 * std::cos(c[2]), ty - 4.8, z + 19 * std::sin(c[2])), 4.8f * U, brass);
    }
    // a magazine rack: a board with slots, a few magazines standing in it
    drawBox(P(gx0 - 210, ty - 8, L.rulerZ - 30), {150 * U, 16 * U, 50 * U}, Color{120, 84, 54, 255});
    for (int k = 0; k < 4; k++) drawBox(P(gx0 - 270 + k * 38, ty - 16 - 60, L.rulerZ - 30), {28 * U, 120 * U, 12 * U}, Color{48, 52, 60, 255});
    // gun oil cans
    drawCyl(P(gx1 + 160, ty, zm - 60), P(gx1 + 160, ty - 120, zm - 60), 32 * U, grey);
    drawCyl(P(gx1 + 160, ty - 120, zm - 60), P(gx1 + 160, ty - 150, zm - 60), 4 * U, Color{60, 60, 64, 255});
    drawCyl(P(gx1 + 230, ty, zm + 20), P(gx1 + 230, ty - 90, zm + 20), 26 * U, Color{176, 60, 48, 255});
    drawCyl(P(gx1 + 230, ty - 90, zm + 20), P(gx1 + 230, ty - 100, zm + 20), 9 * U, grey);
}
// ---------------------------------------------------------------- attachments on the gun
struct AttMeshes { std::string key; std::vector<Mesh> m; };
static std::map<std::string, AttMeshes> gAttMeshes;
static const std::vector<Mesh>& attMeshes(const std::string& file, const Design& att) {
    std::string key = att.name + "#" + std::to_string(att.bodies.size()) + "#" + std::to_string(std::hash<std::string>()(designToJson(att)));
    auto& e = gAttMeshes[file];
    if (e.key != key) {
        for (auto& m : e.m) UnloadMesh(m);
        e.m.clear();
        for (auto& b : att.bodies) e.m.push_back(buildPartMesh(b, false));
        e.key = key;
    }
    return e.m;
}
// A part with its picture, and with rust and grime (0.9.30) baked into one picture with its colour; c is the colour to draw
// it in (its own, or brightened for a highlight)
static void drawPartMesh(const Mesh& m, Matrix M, Color c, const BodyDef& b, float alpha = 1) {
    // (0.10.9) bumpy finishes: the picture's light and dark drawn as a relief (Relief in the Look tab; worn parts' pits too)
    // (0.10.13) each finish's own height picture: its relief (the Relief slider's middle = as the finish is made) and parallax depth
    bool pic = b.wear > 0.001 || !b.texture.empty();
    bool bumpOn = pic && b.bump > 0.001 && CFG.bumpy;
    if (bumpOn) {
        HeightTex H = b.wear > 0.001 ? wornHeight(b.texture, hexColor(b.color), wearKind(b.material), b.wear, b.id) : heightTexture(b.texture);
        float k = (float)b.bump / 0.5f;
        setBump(H.relief * k, 0.3f * (float)std::min(1.0, b.bump * 2), H.tex.id, H.texel, CFG.parallax);
    }
    struct Flat { bool on; ~Flat() { if (on) setBump(0, 0); } } flat{bumpOn};
    if (b.wear > 0.001) {
        Color base = hexColor(b.color);
        float l0 = 0.3f * base.r + 0.59f * base.g + 0.11f * base.b + 1, l1 = 0.3f * c.r + 0.59f * c.g + 0.11f * c.b + 1;
        unsigned char t = (unsigned char)std::clamp(WEAR_TINT.r * l1 / l0, 0.f, 255.f);
        drawMeshTex(m, M, Color{t, t, t, c.a}, wornTexture(b.texture, base, wearKind(b.material), b.wear, b.id), alpha);
    } else if (!b.texture.empty()) drawMeshTex(m, M, c, userTexture(b.texture), alpha);
    else drawMesh(m, M, c, alpha);
}
static void drawAttachment(const std::string& file, const Design& att, Matrix Mfit, float alpha, Color tint) {
    const auto& ms = attMeshes(file, att);
    for (int pass = 0; pass < 2; pass++) {
    if (pass == 1) rlDisableDepthMask();
    for (size_t i = 0; i < att.bodies.size() && i < ms.size(); i++) {
        const BodyDef& b = att.bodies[i];
        V2 c = centroidOf(b);
        Matrix M = MatrixMultiply(MatrixTranslate((float)c.x * U, -(float)c.y * U, (float)(b.z * U)), Mfit);
        Color col = tint.a ? tint : hexColor(b.color);
        if (b.opacity < 0.99 && pass == 0) continue;   // (clear parts after the solid ones, so what's behind them shows)
        if (b.opacity >= 0.99 && pass == 1) continue;
        float a = alpha * (float)b.opacity;
        setSurfaceFor(b.material, (float)b.wear);
        if (!tint.a && b.glows && !gDepthPrepass) {   // (0.10.4) tritium and glow paint on attachments too: a sight's dots
            unsigned gc = b.glowColor;
            drawMeshUnlit(ms[i], M, Color{(unsigned char)(gc >> 24), (unsigned char)(gc >> 16), (unsigned char)(gc >> 8), 255});
        } else if (!tint.a) drawPartMesh(ms[i], M, col, b, a);
        else drawMesh(ms[i], M, col, a);
        if (!tint.a && pass == 0) { drawMarksOn(b, M); drawCounterOn(b, M); }   // its engravings, and a counter showing the gun's rounds
    }
    if (pass == 1) rlEnableDepthMask();
    }
    setSpecular(0.3f);
}
void drawDesignModel(const std::string& key, const Design& d, Matrix M) {
    // (the same design object as last time: its meshes are still good; comparing whole blueprints every frame is slow)
    static std::map<std::string, const Design*> seen;
    auto it = gAttMeshes.find(key);
    if (it == gAttMeshes.end() || seen[key] != &d || it->second.m.size() != d.bodies.size()) { attMeshes(key, d); seen[key] = &d; }
    const auto& ms = gAttMeshes[key].m;
    for (int pass = 0; pass < 2; pass++) {
        if (pass == 1) rlDisableDepthMask();
        for (size_t i = 0; i < d.bodies.size() && i < ms.size(); i++) {
            const BodyDef& b = d.bodies[i];
            if ((b.opacity < 0.99) != (pass == 1)) continue;
            V2 c = centroidOf(b);
            Matrix Mb = MatrixMultiply(MatrixTranslate((float)c.x * U, -(float)c.y * U, (float)(b.z * U)), M);
            setSurfaceFor(b.material, (float)b.wear);
            if (b.glows && !gDepthPrepass) {
                unsigned gc = b.glowColor;
                drawMeshUnlit(ms[i], Mb, Color{(unsigned char)(gc >> 24), (unsigned char)(gc >> 16), (unsigned char)(gc >> 8), 255});
            } else drawPartMesh(ms[i], Mb, hexColor(b.color), b, (float)b.opacity);
            if (pass == 0) drawMarksOn(b, Mb);
        }
        if (pass == 1) rlEnableDepthMask();
    }
    setSpecular(0.3f);
}
static float gOpticAlpha = 1;   // the optic you're aiming through fades (you look through it, not at it)
void setOpticSeeThrough(float alpha) { gOpticAlpha = alpha; }
void drawWorldTripod(const std::string& key, const Design& t, Vector3 head, double yaw, float fold) {
    V2 h = tripodHead(t);
    float s = 1.0f / (1000 * U);
    float c = (float)std::cos(yaw), sn = (float)std::sin(yaw);
    // its frame: x forward (the way it faces), y up, z to its right; rows map that to the map
    Matrix Rm = {c, 0, -sn, 0, 0, 1, 0, 0, sn, 0, c, 0, 0, 0, 0, 1};
    Matrix M = MatrixTranslate(-(float)h.x * U, (float)h.y * U, 0);
    M = MatrixMultiply(M, MatrixScale(1, std::clamp(fold, 0.05f, 1.f), 1));
    M = MatrixMultiply(M, MatrixScale(s, s, s));
    M = MatrixMultiply(M, Rm);
    M = MatrixMultiply(M, MatrixTranslate(head.x, head.y, head.z));
    drawDesignModel("tripod:" + key, t, M);
}
void drawAttachments(const std::vector<RB>& list) {
    auto delta = [&](const std::string& carrier) {   // a part it rides on that has moved (a slide with a rail): with it
        int bi = A.design.bodyIndex(carrier);
        if (bi < 0) return MatrixIdentity();
        for (auto& r : list) if (r.tmpl == bi) {
            V2 c = centroidOf(A.design.bodies[bi]);
            return MatrixMultiply(MatrixInvert(MatrixTranslate((float)c.x * U, -(float)c.y * U, bodyZ(bi))), r.M);
        }
        return MatrixIdentity();
    };
    for (auto& it : A.fitItems) {
        if (it.att.attach.job == "tripod") continue;   // (0.10.5) tripods stand on the ground, not on the gun
        if (it.att.attach.job == "magazine") {   // (0.10.6) the gun's magazine now: drawn wherever each copy of it is
            int t = swappedMagPart(it);
            const BodyDef* am = nullptr;
            for (auto& b : it.att.bodies) if (b.magazine && !b.magFixed) { am = &b; break; }
            if (t < 0 || !am || !A.S) continue;
            V2 ca = centroidOf(*am);
            fit::P3 sp = it.spot();
            V2 cn{ca.x + it.xf.O.x - sp.x, ca.y + it.xf.O.y - sp.y};   // its middle as fitted (gun mm)
            Matrix base = fitMatrix(it), in = MatrixInvert(MatrixTranslate((float)cn.x * U, -(float)cn.y * U, bodyZ(t)));
            const std::string& part = A.design.bodies[t].id;
            for (auto& b : A.S->bodies) {
                if (b.gone || (b.tmpl.empty() ? b.id : b.tmpl) != part) continue;
                Matrix M = poseMatrix(t, b.x * 1000, b.y * 1000, b.a, b.roll);
                if (b.isMag) { float dz = (float)(b.z * 1000 - A.design.bodies[t].z) * U; if (std::fabs(dz) > 1e-5f) M = MatrixMultiply(M, MatrixTranslate(0, 0, dz)); }
                drawAttachment(it.file, it.att, MatrixMultiply(base, MatrixMultiply(in, M)), 1.f, Color{0, 0, 0, 0});
            }
            continue;
        }
        drawAttachment(it.file, it.att, MatrixMultiply(fitMatrix(it), delta(fitCarrier(it))), it.att.attach.job == "optic" ? gOpticAlpha : 1.f, Color{0, 0, 0, 0});
    }
    if (A.fitting && !A.fitPick.empty() && A.fitHover.on) {   // where the one being placed would go: green if it can, red if not
        auto ss = fit::sites(A.design, A.fitItems);
        if (A.fitHover.site >= 0 && A.fitHover.site < (int)ss.size()) {
            fit::Item g; g.file = A.fitPick; g.att = A.fitPickD; g.site = ss[A.fitHover.site].key(); g.along = A.fitHover.along;
            g.xf = fit::place(g.att, ss[A.fitHover.site], g.along);
            bool ok = A.fitHover.why.empty();
            drawAttachment(g.file, g.att, MatrixMultiply(fitMatrix(g), delta(fitCarrier(g))), 0.55f, ok ? Color{110, 230, 140, 255} : Color{255, 100, 80, 255});
        }
    }
}

// Shadows on the test bench (0.9.14, the owner's: "keep improving the lighting"): the gun's own solid parts drawn into
// a depth picture from the room's main light, so it shades itself (a slide over the frame, a trigger in its guard) and
// casts onto the table, the vise and the floor. Before the 3D view is begun (it draws into its own picture).
static bool benchShadowed() {
    return CFG.shadows && !A.showcase && !A.posing && A.screen == Screen::Workshop && !A.design.bodies.empty();   // (the designer too)
}
void benchShadowPass() {
    static RenderTexture2D rt{};
    const int SIZE = 2048;
    if (!benchShadowed()) { setShadow(false); return; }
    if (rt.id == 0) {
        rt.id = rlLoadFramebuffer();
        rt.texture.width = rt.texture.height = SIZE;
        rlEnableFramebuffer(rt.id);
        rt.depth.id = rlLoadTextureDepth(SIZE, SIZE, false);
        rt.depth.width = rt.depth.height = SIZE; rt.depth.format = 19; rt.depth.mipmaps = 1;
        rlFramebufferAttach(rt.id, rt.depth.id, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_TEXTURE2D, 0);
        rlDisableFramebuffer();
    }
    ensureMeshes();
    const auto& D = A.design;
    double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
    for (auto& b : D.bodies) for (auto& p : b.pts) { x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); y0 = std::min(y0, p.y); y1 = std::max(y1, p.y); }
    Vector3 focus{(float)((x0 + x1) / 2) * U, -(float)((y0 + y1) / 2) * U + plateY() * 0, 0};
    focus.y = -(float)((y0 + y1) / 2) * U;
    float span = (float)std::max(x1 - x0, y1 - y0) * U * 1.7f + 25;   // (the gun and the table round it)
    // toward the main light: the bunker's (bunker.cpp) on the test bench, the workshop's (gfx.hpp Lighting) in the designer
    Vector3 dir = A.mode == Mode::Test ? Vector3Normalize(Vector3{-0.2f, 0.9f, 0.38f}) : Vector3Normalize(Vector3{-0.42f, 0.85f, 0.55f});
    Camera3D cam{};
    cam.position = Vector3Add(focus, Vector3Scale(dir, 200));
    cam.target = focus; cam.up = {1, 0, 0}; cam.fovy = span; cam.projection = CAMERA_ORTHOGRAPHIC;
    setShadow(false);
    rlDrawRenderBatchActive();
    BeginTextureMode(rt);
    rlClearColor(255, 255, 255, 255);
    rlClearScreenBuffers();
    BeginMode3D(cam);
    Matrix vp = MatrixMultiply(rlGetMatrixModelview(), rlGetMatrixProjection());
    for (auto& r : renderList()) if (D.bodies[r.tmpl].opacity >= 0.99) drawMesh(A.meshes[r.tmpl].mesh, r.M, WHITE);
    if (A.mode == Mode::Test) drawTestBunkerCasters();
    EndMode3D();
    EndTextureMode();
    setShadow(true, vp, rt.depth.id, 1.0f / SIZE);
}
static void drawSceneImpl(bool gunOnly);
void drawScene() { drawSceneImpl(false); }
void drawGunOnly() { drawSceneImpl(true); }   // (the firing range: just the gun, every part solid)
static void drawSceneImpl(bool gunOnly) {
    auto& D = A.design;
    ensureMeshes();
    float py = plateY();
    SceneLook look = sceneLook();
    if (!gunOnly) setFog(A.showcase ? Color{16, 18, 22, 255} : look.fog);
    bool building = A.mode == Mode::Build && !A.showcase;
    // (0.9.7, the owner's: no studs and no gun holder on the bench) Test mode stands in the test-firing bunker, the gun
    // clamped in its vise; the designer has the workbench (or a plain floor); Pose has its own floor
    static bool bunkerLit = false;
    bool bunker = !A.showcase && !A.posing && !gunOnly && A.mode == Mode::Test && A.screen == Screen::Workshop && !A.wiggle;
    if (!gunOnly) {
        if (bunker) { drawTestBunker(D, py); bunkerLit = true; }
        else if (bunkerLit) { testBunkerLightsOff(); bunkerLit = false; }
    }
    if (!A.showcase && !gunOnly && !bunker) {
        if (building && CFG.workbench) drawWorkbench();
        else if (!A.posing || !building) drawFloor(py);
    }
    (void)look;
    // drafting board behind the part plane
    if (building && !gunOnly) {
        float back = 0;
        for (size_t i = 0; i < D.bodies.size(); i++) back = std::min(back, bodyZ((int)i) - bodyDepth(D.bodies[i]) / 2);
        drawBoard(back - 0.6f);
        refDrawBehind();   // (reference pictures of the real gun, to trace over)
    }
    auto list = renderList();
    auto isGhost = [&](const RB& r) {
        if (D.bodies[r.tmpl].opacity < 0.99) return true;   // clear: always drawn see-through
        if (building && partFaint(D, D.bodies[r.tmpl])) return true;   // a faint editor layer: see-through, for working round it
        if (A.showcase || gunOnly) return false;  // on the menu it looks like a finished gun
        const BodyDef& d = D.bodies[r.tmpl];
        if (building && A.sel.kind == 1 && A.sel.idx == r.tmpl && !d.magazine) return false;   // a selected magazine stays see-through: its rounds show
        if (building && A.sel.kind == 2 && A.sel.idx >= 0 && A.sel.idx < (int)D.joints.size()) {   // a spring or pin picked: see in to it
            const std::string& t = D.joints[A.sel.idx].type;
            if (t == "spring" || t == "pin") return true;
        }
        if (A.cutaway && cutAwayPart(D, r.tmpl)) return true;  // the near skin: cut away to show the inside
        return A.xray && d.ghost;
    };
    // heat (0.9.24): a hot barrel glows dull red to orange; an energy weapon's emitter, magnets and fins in its colour of heat
    double glowBarrel = 0, glowEnergy = 0;
    int glowChamber = D.bodyIndex(D.breech.chamber);
    if (!building && D.energy.on) glowEnergy = std::clamp((energy::heatPct() - 55) / 70, 0.0, 1.0);
    else if (!building && A.S) glowBarrel = std::clamp((A.S->barrelC - 420) / 380, 0.0, 1.0);
    std::vector<char> hotPiece;   // a gun's barrel: the chamber part and any Barrel-tool barrels, with all welded to them (as heat::barrel)
    if (glowBarrel > 0) {
        hotPiece.assign(D.bodies.size(), 0);
        auto take = [&](int k) { for (int w : weldedWith(D, k)) if (w >= 0 && w < (int)hotPiece.size()) hotPiece[w] = 1; };
        if (glowChamber >= 0) take(glowChamber);
        for (int k = 0; k < (int)D.bodies.size(); k++) if (D.bodies[k].barrel.on) take(k);
    }
    auto glowOf = [&](int i) -> double {
        if (glowBarrel <= 0 && glowEnergy <= 0) return 0;
        const BodyDef& b = D.bodies[i];
        if (glowEnergy > 0) return i == glowChamber || b.magnet || b.heatSink ? glowEnergy : 0;
        return i < (int)hotPiece.size() && hotPiece[i] ? glowBarrel : 0;
    };
    // opaque parts
    for (auto& r : list) {
        if (isGhost(r)) continue;
        Color c = hexColor(D.bodies[r.tmpl].color);
        double g = glowOf(r.tmpl);
        if (g > 0) {   // (0.9.27, the owner's "make the heat radiate from the muzzle"): it glows hottest at the muzzle,
            // fading back along the gun, reaching further the hotter it is; its own light, so it shows in the dark too
            const auto& br = D.breech;
            float zc = glowChamber >= 0 ? (float)(D.bodies[glowChamber].z * U) : 0.f;
            Vector3 at = Vector3Transform(W3(br.muzzle, zc), rlGetMatrixTransform());
            double L = std::max(60.0, std::hypot(br.muzzle.x - br.face.x, br.muzzle.y - br.face.y));
            setGlow(at, (float)((0.3 + 0.9 * g) * L * U), (float)std::pow(g, 0.7));
        }
        if (building && partPicked(r.tmpl)) c = shade(c, 1.12f);
        else if (building && A.sel.kind == 1 && A.sel.idx < (int)D.bodies.size() && !D.bodies[r.tmpl].weld.empty() &&
                 D.bodies[r.tmpl].weld == D.bodies[A.sel.idx].weld) c = shade(c, 1.07f);  // the rest of its welded piece
        if (!building && r.sb && r.sb == A.hover) c = shade(c, 1.18f);
        setSurfaceFor(D.bodies[r.tmpl].material, (float)D.bodies[r.tmpl].wear);
        if (D.bodies[r.tmpl].glows && !gDepthPrepass) {   // (0.9.28) tritium, glow paint: its own light, the same by day or night
            unsigned gc = D.bodies[r.tmpl].glowColor;
            drawMeshUnlit(A.meshes[r.tmpl].mesh, r.M, Color{(unsigned char)(gc >> 24), (unsigned char)(gc >> 16), (unsigned char)(gc >> 8), 255});
        } else drawPartMesh(A.meshes[r.tmpl].mesh, r.M, c, D.bodies[r.tmpl]);
        if (g > 0) setGlow({0, 0, 0}, 1, 0);
    }
    setSpecular(0.3f);
    if (A.mode == Mode::Test) drawAttachments(list);   // attachments on the gun (never in the designer: they aren't part of it)
    for (auto& r : list) if (!isGhost(r)) drawMarks(r.tmpl, r.M);   // engravings, on the parts they're cut into
    drawCounters(list);   // ammo counter displays
    for (auto& r : list) drawRifling(r.tmpl, r.M);
    drawEngravePreview();
    // turning bolts' lugs, and bolt handles (a turning bolt's, or a straight pull's on its bolt body)
    for (auto& r : list) {
        auto& d = D.bodies[r.tmpl];
        if (building && !partShown(D, d)) continue;
        if (d.rollOn && d.lugs.on) drawLugs(d, r.M);
        else if (d.rollOn && d.handle > 0) {   // (older designs: the two small lugs it was always drawn with)
            V2 c = centroidOf(d);
            double x1 = -1e9;
            for (auto& p : d.pts) x1 = std::max(x1, p.x);
            float hd = bodyDepth(d) / 2;
            float lx = (float)(x1 - 7 - c.x) * U;
            for (float sgn : {1.f, -1.f}) {
                Matrix L = MatrixMultiply(MatrixScale(0.7f, 0.9f, 0.55f), MatrixTranslate(lx, 0, sgn * (hd + 0.25f)));
                drawMesh(G.cube, MatrixMultiply(L, r.M), shade(hexColor(d.color), 0.8f));
            }
        }
        if (d.handle > 0 && (d.rollOn || d.ctrl == "handle")) {
            bool hot = !building && r.sb && (A.handleBody == r.sb || (A.hover == r.sb && (A.hoverHandle || !d.rollOn)));
            drawHandle(d, r.M, hot);
        }
    }
    // magazine contents
    for (auto& r : list) {
        if (!D.bodies[r.tmpl].magazine) continue;
        // with physical feeding the top round is a real part of its own, held under the lips
        drawMagRounds(r, r.sb ? r.sb->rounds : D.bodies[r.tmpl].magCap, r.sb && r.sb->top ? 1 : 0);
    }
    // a magazine swung out to the side, in the designer: drawn where you draw it (to edit), and see-through where it goes
    if (building && !gunOnly) for (auto& r : list) {
        if (!swungMagazine(r.tmpl) || r.sb) continue;
        RB g = r; g.M = swungMatrix(r.tmpl);
        drawMesh(A.meshes[r.tmpl].mesh, g.M, shade(hexColor(D.bodies[r.tmpl].color), 1.25f), 0.5f);
        drawMagRounds(g, D.bodies[r.tmpl].magCap, 0);
    }
    // joints
    auto hiddenPart = [&](const std::string& id) { int i = D.bodyIndex(id); return building && i >= 0 && !partShown(D, D.bodies[i]); };
    for (size_t ji = 0; ji < D.joints.size(); ji++) {
        auto& j = D.joints[ji];
        if (hiddenPart(j.a) || hiddenPart(j.b)) continue;   // (a hidden editor layer: its springs and pins too)
        bool selJ = building && A.sel.kind == 2 && A.sel.idx == (int)ji;
        Color steel = selJ ? Color{255, 200, 60, 255} : Color{196, 202, 212, 255};
        if (j.type == "pin") {
            // a pin is drawn at its own size and look, through the two parts it joins (a weld just makes the parts one,
            // so there is nothing to draw)
            if (j.pinHead == 4 && !selJ) continue;   // hidden
            V2 p = curMM(j.a, j.p);
            float z0 = 1e9f, z1 = -1e9f;
            for (const std::string& pid : jointParts(j)) for (const std::string* id : {&pid}) {
                int bi = D.bodyIndex(*id);
                if (bi < 0) continue;
                float c = bodyZ(bi), h = bodyDepth(D.bodies[bi]) / 2;
                z0 = std::min(z0, c - h); z1 = std::max(z1, c + h);
            }
            if (z0 > z1) { z0 = -1; z1 = 1; }
            if (j.pinLen > 0) { float m = (z0 + z1) / 2, h = (float)(j.pinLen / 2) * U; z0 = m - h; z1 = m + h; }
            float r = (float)(j.pinDia / 2) * U;
            Color pc = selJ ? steel : j.pinColor.empty() ? Color{196, 202, 212, 255} : hexColor(j.pinColor);
            float al = j.pinHead == 4 ? 0.4f : 1.f;
            if (j.pinHead == 3) {   // a roll pin: a split tube, the slit a dark line along it
                drawCyl(W3(p, z0 + 0.02f), W3(p, z1 - 0.02f), r, pc, al);
                Vector3 m = W3(p, (z0 + z1) / 2);
                drawBox({m.x, m.y + r * 0.97f, m.z}, {r * 0.28f, r * 0.12f, z1 - z0 - 0.02f}, shade(pc, 0.25f), MatrixIdentity(), al);
            } else drawCyl(W3(p, z0), W3(p, z1), r, pc, al);
            if (j.pinHead == 1) {   // flat heads: a wider, thin disc at each end
                float t = std::max(0.08f, r * 0.6f);
                drawCyl(W3(p, z0 - t), W3(p, z0), r * 1.7f, pc, al);
                drawCyl(W3(p, z1), W3(p, z1 + t), r * 1.7f, pc, al);
            } else if (j.pinHead == 2) {   // round heads: domes
                drawSphereLit(W3(p, z0), r * 1.45f, pc, al);
                drawSphereLit(W3(p, z1), r * 1.45f, pc, al);
            }
        } else if (j.type == "weld") {
        } else if (j.type == "track") {
            // a track is a path, not a part: on the bench it isn't drawn at all, and in the designer it's faint unless
            // it belongs to what's selected (a slot in a moving part can reach well outside it)
            if (!building) continue;
            bool mine = selJ || (A.sel.kind == 1 && A.sel.idx >= 0 && A.sel.idx < (int)D.bodies.size() &&
                                 (D.bodies[A.sel.idx].id == j.a || D.bodies[A.sel.idx].id == j.b));
            float zb = frontZ(j.b) + 0.02f, w = mine ? 0.26f : 0.12f, al = mine ? 1.f : 0.3f;
            for (size_t k = 0; k + 1 < j.path.size(); k++) {
                Vector3 a = W3(curMM(j.b, j.path[k]), zb), b = W3(curMM(j.b, j.path[k + 1]), zb);
                Vector3 mid = Vector3Scale(Vector3Add(a, b), 0.5f), dd = Vector3Subtract(b, a);
                float len = Vector3Length(dd) + w, ang = std::atan2(dd.y, dd.x);
                drawBox(mid, {len, w, 0.04f}, selJ ? Color{120, 90, 30, 255} : Color{28, 32, 40, 255}, MatrixRotateZ(ang), al);
            }
            V2 f = curMM(j.a, j.p);
            float z = std::max(frontZ(j.a), frontZ(j.b)) + 0.2f;
            if (mine) drawCyl(W3(f, -z), W3(f, z), 0.14f, Color{240, 170, 60, 255});
        } else if (j.type == "spring" && j.kind == "leaf") {
            V2 root = curMM(j.a, j.pa), tipDesign = curMM(j.a, j.pb), contact = curMM(j.b, j.pb);
            // the leaf bends from its clamped root to where it touches the other part
            bool ba = A.design.bodyIndex(j.a) >= 0, bb = A.design.bodyIndex(j.b) >= 0;   // between the two parts' depths
            float z = (ba && bb ? (partZ(j.a) + partZ(j.b)) / 2 : ba ? partZ(j.a) : partZ(j.b)) + 0.3f;
            Vector3 a = W3(root, z), b = W3(contact, z), mid0 = W3({(root.x + tipDesign.x) / 2, (root.y + tipDesign.y) / 2}, z);
            Vector3 mid = Vector3Lerp(mid0, Vector3Scale(Vector3Add(a, b), 0.5f), 0.6f);
            Color lc = selJ ? Color{255, 200, 60, 255} : Color{176, 190, 208, 255};
            drawLeaf(ji * 3, a, mid, b, 0.06f, 0.5f, lc);
        } else if (j.type == "spring") {
            // at the depth of the part it pushes (the first one, or the second if the first is the ground)
            float z = A.design.bodyIndex(j.a) >= 0 ? partZ(j.a) : partZ(j.b);
            Vector3 a = W3(curMM(j.a, j.pa), z), b = W3(curMM(j.b, j.pb), z);
            bool buckled = false; double bowM = 0;
            if (A.S) for (auto& J : A.S->joints) if (J.defIndex == (int)ji) { buckled = J.buckled; bowM = J.bow; }
            Color sc = selJ ? Color{255, 200, 60, 255} : buckled ? Color{235, 120, 90, 255} : j.springColor.empty() ? Color{176, 190, 208, 255} : hexColor(j.springColor);
            float cr = (float)j.coilDia / 2 * U, wr = std::max(0.02f, (float)j.wire / 2 * U);
            if (j.rod && Vector3Distance(a, b) > 1e-4f) {   // its own guide rod: fixed to one end, pointing along the spring
                Vector3 from = j.rodAt == 0 ? a : b, to = j.rodAt == 0 ? b : a;
                Vector3 dir = Vector3Normalize(Vector3Subtract(to, from));
                float rr = (float)springRodDia(j) / 2 * U, len = (float)springRodLen(j) * U;
                Color rc = j.rodColor.empty() ? Color{150, 156, 166, 255} : hexColor(j.rodColor);
                drawCyl(from, Vector3Add(from, Vector3Scale(dir, len)), rr, rc);
                drawCyl(Vector3Subtract(from, Vector3Scale(dir, std::max(0.06f, wr * 2))), from, cr * 1.05f, rc);   // the collar the spring sits on
            }
            Vector3 bow{0, 0, 0};
            if (buckled && bowM > 0) {   // bowed out sideways in a smooth arc, in the side view so you can see it
                Vector3 ax = Vector3Normalize(Vector3Subtract(b, a)), side = Vector3CrossProduct(ax, {0, 0, 1});
                if (Vector3Length(side) > 1e-4f) {
                    side = Vector3Normalize(side);
                    if (side.y > 0) side = Vector3Negate(side);
                    bow = Vector3Scale(side, (float)(bowM * 1000) * U);
                }
            }
            drawCoil(ji * 3, a, b, cr, wr, j.turns, sc, bow);
        } else if (j.type == "magwell" && building && j.path.size() >= 2) {
            float z = frontZ(j.a) + 0.15f;
            Vector3 a = W3(j.path.front(), z), b = W3(j.path.back(), z);
            Color mc = selJ ? Color{255, 200, 60, 255} : Color{110, 220, 150, 255};
            int n = 14;
            if (!gDepthPrepass) for (int k = 0; k < n; k += 2) DrawLine3D(Vector3Lerp(a, b, (float)k / n), Vector3Lerp(a, b, (float)(k + 1) / n), mc);
            drawSphereLit(a, 0.35f, mc);
            drawSphereLit(b, 0.35f, mc);
        }
    }
    // controls: an arrow where the finger pushes
    for (auto& r : list) {
        auto& d = D.bodies[r.tmpl];
        if (d.ctrl == "none" || (!building && !(r.sb && r.sb == A.hover))) continue;
        V2 c = centroidOf(d);
        Vector3 p = Vector3Transform({(float)(d.ctrlPt.x - c.x) * U, -(float)(d.ctrlPt.y - c.y) * U, bodyDepth(d) / 2 + 0.2f}, r.M);
        Vector3 dir{(float)std::cos(d.ctrlDir * DEG2RAD), -(float)std::sin(d.ctrlDir * DEG2RAD), 0};
        drawCyl(Vector3Subtract(p, Vector3Scale(dir, 1.6f)), Vector3Subtract(p, Vector3Scale(dir, 0.35f)), 0.06f, Color{120, 230, 200, 255});
        drawCyl(Vector3Subtract(p, Vector3Scale(dir, 0.45f)), p, 0.17f, Color{120, 230, 200, 255}, 1, &G.cone);
    }
    if (building && D.breech.on && D.breech.ignition == "striker" && !D.breech.striker.empty()) drawSphereLit(W3(D.breech.strikerTip, frontZ(D.breech.striker) + 0.2f), 0.3f, Color{255, 122, 89, 255});
    // chamber and feeding
    auto& br = D.breech;
    CylGeo cyg = cylGeo();
    if (cyg.ok) {   // a revolving cylinder: a round (or a fired case) in each chamber that holds one, turning with it
        double shown = A.S && sim::hasCylinder(*A.S) ? gCylShown : 0;
        V2 to{cyg.face.x + cyg.u.x, cyg.face.y + cyg.u.y};
        int cur = A.S && sim::hasCylinder(*A.S) ? A.S->cylAt : 0;
        for (int j = 0; j < cyg.n; j++) {
            int st = !A.S || !sim::hasCylinder(*A.S) ? (br.loaded ? 1 : 0) : j == cur ? (A.S->chambered ? 1 : A.S->spent ? 2 : 0) : A.S->cyl[j];
            if (st == 0) continue;
            double turns = j - shown;
            float zc = bodyZ(cyg.part);   // (the cylinder's own depth: it needn't sit on the gun's middle)
            Vector3 o = cylPoint(cyg, cyg.face, zc, turns), o2 = cylPoint(cyg, to, zc, turns);
            drawCartridgeAt(o, Vector3Normalize(Vector3Subtract(o2, o)), st == 2);
        }
    }
    if (br.on && br.hasFace && !cyg.ok) {
        if (A.S) {
            const V2* mz = br.hasMuzzle ? &br.muzzle : nullptr;
            if (A.S->chambered) drawCartridge(br.chamber, br.face, 0, false, nullptr, mz);
            if (A.S->inTransit) drawCartridge(br.breech, br.face, 0, false, nullptr, mz);
            if (A.S->spent && A.S->physicalFeed) drawCartridge(br.chamber, br.face, 0, true, nullptr, mz);  // empty case still in the chamber
        } else if (br.loaded) drawCartridge(br.chamber, br.face, 0, false, nullptr, br.hasMuzzle ? &br.muzzle : nullptr);
        for (size_t k = 0; k < br.more.size(); k++) {  // the further chambers (the simulation keeps chamber 0 swapped in between steps)
            auto& c = br.more[k];
            if (A.S && k + 1 < A.S->chambers.size()) {
                auto& st = A.S->chambers[k + 1];
                const Cartridge* cc = c.ownCart ? &c.cart : nullptr;
                const V2* mz = c.hasMuzzle ? &c.muzzle : nullptr;
                if (st.chambered) drawCartridge(c.chamber, c.face, 0, false, cc, mz);
                if (st.spent && A.S->physicalFeed) drawCartridge(c.chamber, c.face, 0, true, cc, mz);
            } else if (!A.S && c.loaded) drawCartridge(c.chamber, c.face, 0, false, c.ownCart ? &c.cart : nullptr, c.hasMuzzle ? &c.muzzle : nullptr);
        }
    }
    if (br.on && br.hasFace && !A.design.energy.on) {   // (0.10.2) percussion caps: each nipple, the cap on it, and a ramrod at work
        int n = 1 + (int)br.more.size();
        for (int k = 0; k < n; k++) {
            const std::string& cid = k == 0 ? br.chamber : br.more[k - 1].chamber;
            const Cartridge& cc = k == 0 || !br.more[k - 1].ownCart ? br.cart : br.more[k - 1].cart;
            bool ml = A.S ? muzzle::isMuzzle(*A.S, k) : cc.kind == "muzzle";
            if (!(ml || cc.capFired())) continue;
            int ci = D.bodyIndex(cid);
            if (ci < 0) continue;
            float zc = bodyZ(ci);
            V2 np = muzzle::nippleAt(D, k);
            V2 face = k == 0 ? br.face : br.more[k - 1].face, mz = k == 0 ? br.muzzle : br.more[k - 1].muzzle;
            double L = std::hypot(mz.x - face.x, mz.y - face.y);
            V2 u = L > 1e-6 ? V2{(mz.x - face.x) / L, (mz.y - face.y) / L} : V2{1, 0}, up{u.y, -u.x};
            if (up.y > 0) up = {-up.x, -up.y};
            Vector3 tip = W3(curMM(cid, np), zc), base = W3(curMM(cid, {np.x - up.x * 4, np.y - up.y * 4}), zc);
            Vector3 ax = Vector3Normalize(Vector3Subtract(tip, base));
            const muzzle::CapSize& cap = muzzle::capFor(D);
            setSurface(0.7f, 0.45f);
            drawCyl(base, tip, (float)(cap.dia / 2 - 0.35) * U, Color{92, 96, 104, 255});   // the nipple
            bool capped = A.S ? (muzzle::capIndex(*A.S, k) < (int)A.S->capped.size() && A.S->capped[muzzle::capIndex(*A.S, k)]) : true;
            if (capped) {   // a copper cap pressed on it (a musket cap with its skirt)
                setSurface(1.f, 0.35f);
                Vector3 c0 = Vector3Subtract(tip, Vector3Scale(ax, 2.6f * U)), c1 = Vector3Add(tip, Vector3Scale(ax, 0.5f * U));
                drawCyl(c0, c1, (float)(cap.dia / 2 + 0.25) * U, Color{184, 98, 52, 255});
                if (std::string(cap.id) == "musket") drawCyl(c0, Vector3Add(c0, Vector3Scale(ax, 0.4f * U)), (float)(cap.dia / 2 + 1.4) * U, Color{184, 98, 52, 255});
            }
            setSurface(0.7f, 0.4f);
        }
        if (A.S) {   // the ramrod, while it's in use: down the bore from the muzzle and back out
            int k = 0;
            double depth = muzzle::ramrod(*A.S, k);
            if (depth >= 0 && k < n) {
                const std::string& cid = k == 0 ? br.chamber : br.more[k - 1].chamber;
                int ci = D.bodyIndex(cid);
                V2 face = k == 0 ? br.face : br.more[k - 1].face, mz = k == 0 ? br.muzzle : br.more[k - 1].muzzle;
                double L = std::hypot(mz.x - face.x, mz.y - face.y);
                if (ci >= 0 && L > 1) {
                    V2 u{(mz.x - face.x) / L, (mz.y - face.y) / L};
                    const auto& bb = D.bodies[ci].barrel;
                    double bore = bb.muzzle() ? bb.bore : br.cart.bulletDia;
                    double powder = A.S->design.breech.cart.caseLen;   // (the ball sits on the powder)
                    double in = depth * std::max(0.0, L - powder - bore), rod = L + 90;
                    V2 t = {mz.x - u.x * in, mz.y - u.y * in}, e = {t.x + u.x * rod, t.y + u.y * rod};
                    float zc = bodyZ(ci);
                    setSurface(0.75f, 0.4f);
                    drawCyl(W3(curMM(cid, t), zc), W3(curMM(cid, e), zc), (float)(bore * 0.42 / 2) * U, Color{150, 152, 158, 255});
                    drawCyl(W3(curMM(cid, t), zc), W3(curMM(cid, {t.x + u.x * 8, t.y + u.y * 8}), zc), (float)(bore * 0.86 / 2) * U, Color{170, 160, 140, 255});   // its tip
                }
            }
        }
        setSpecular(0.3f);
    }
    for (auto& s : A.shells) drawCartridgeAt(Vector3Subtract(s.p, Vector3Scale(s.dir, s.len / 2)), s.dir, true);
    drawSeatedClip();   // (0.10.20) a stripper clip in its guides over the magazine
    for (auto& k : A.flungClips) {   // empty clips flicked out, tumbling away
        double L = stripperClipLen(A.design.breech.cart, k.n);
        drawStripperClip(Vector3Subtract(k.p, Vector3Scale(k.dn, (float)(L / 2 * U))), k.fw, k.dn, k.n, 0, A.design.breech.cart, -1, 0);
    }
    // loose rounds: on the bench, in the hand, or sitting in the open action
    if (A.S) for (auto& b : A.S->bodies) {
        if (!b.isRound || b.gone) continue;
        if (A.posing && b.rs == sim::RS::Loose) continue;  // (no bench to lie on while posing)
        V2 h = sim::wpt(b, {b.headLx, 0}), t = sim::wpt(b, {b.headLx + 0.001, 0});
        float z = (float)((b.z + b.zVis) * 1000) * U;  // cases fly out sideways through the port; double-position feed comes in from the side
        Vector3 o = W3({h.x * 1000, h.y * 1000}, z), o2 = W3({t.x * 1000, t.y * 1000}, z);
        const Cartridge* rc = nullptr;  // a round from a further chamber is that chamber's cartridge
        if (b.slot > 0 && b.slot < (int)A.S->chambers.size()) rc = &A.S->chambers[b.slot].cart;
        drawCartridgeAt(o, Vector3Normalize(Vector3Subtract(o2, o)), b.isCase, &b == A.hover ? 1.3f : 1.f, rc);
    }
    // the hand: a line from where you grabbed the part to the cursor
    if (A.S && A.S->hand.on && A.S->hand.b && A.dragKind == 3) {
        V2 g = sim::wpt(*A.S->hand.b, A.S->hand.l);
        float z = A.grabZ + 0.05f;
        Vector3 a = W3({g.x * 1000, g.y * 1000}, z), b = W3({A.S->hand.t.x * 1000, A.S->hand.t.y * 1000}, z);
        drawCyl(a, b, 0.07f, Color{255, 210, 80, 255});
        drawSphereLit(a, 0.32f, Color{255, 210, 80, 255});
        drawSphereLit(b, 0.45f, Color{255, 236, 190, 255});
    }
    // ghosts drawn last, see-through
    rlDisableDepthMask();
    for (auto& p : A.puffs) drawSphereLit(p.p, p.r, Color{215, 215, 220, 255}, std::clamp(p.life / p.max, 0.f, 1.f) * 0.28f);
    for (auto& r : list) {
        if (!isGhost(r)) continue;
        Color c = hexColor(D.bodies[r.tmpl].color);
        {
            Color gc = (!building && r.sb && r.sb == A.hover) ? shade(c, 1.4f) : c;
            float ga = r.sb && r.sb == A.hover ? 0.42f : 0.26f;
            double op = D.bodies[r.tmpl].opacity;
            bool xr = !(A.showcase || gunOnly) && ((A.xray && D.bodies[r.tmpl].ghost) || (A.cutaway && cutAwayPart(D, r.tmpl)));
            if (op < 0.99) ga = xr ? std::min(ga, (float)op) : (float)op;   // (a clear part: its own opacity; x-rayed, whichever is clearer)
            if (building && partFaint(D, D.bodies[r.tmpl])) ga = std::min(ga, 0.13f);
            setSurfaceFor(D.bodies[r.tmpl].material, (float)D.bodies[r.tmpl].wear);
            drawPartMesh(A.meshes[r.tmpl].mesh, r.M, gc, D.bodies[r.tmpl], ga);
        }
    }
    setSpecular(0.3f);
    rlEnableDepthMask();
    for (auto& r : list) {
        bool selB = building && partPicked(r.tmpl);
        bool hov = !building && r.sb && r.sb == A.hover;
        drawOutline(r.tmpl, r.M, (selB || hov) ? Color{255, 205, 60, 255} : isGhost(r) ? look.ink : Color{18, 22, 30, 170});
    }
    if (building && !gunOnly) refDrawFront();
    // muzzle flash (unlit)
    // (at the muzzle of the chamber that fired last)
    std::string fc = br.chamber; V2 fm = br.muzzle; bool fh = br.hasMuzzle;
    if (A.S && br.on) {
        double last = A.S->chambers.empty() ? -1e9 : A.S->chambers[0].shotT;
        for (size_t k = 0; k < br.more.size() && k + 1 < A.S->chambers.size(); k++)
            if (A.S->chambers[k + 1].shotT > last) { last = A.S->chambers[k + 1].shotT; fc = br.more[k].chamber; fm = br.more[k].muzzle; fh = br.more[k].hasMuzzle; }
    }
    if (A.flash > 0 && br.on && fh && !gDepthPrepass) {
        Vector3 m = W3(curMM(fc, fm), 0);
        Vector3 ax = Vector3Normalize(Vector3Subtract(W3(curMM(fc, {fm.x + 1, fm.y}), 0), m));
        float k = A.flash / 0.12f;
        if (A.design.energy.on) {   // an energy weapon's muzzle glows its shots' colour
            Color c = energy::colorOf(A.design);
            BeginBlendMode(BLEND_ADDITIVE);
            rlDisableDepthMask();
            DrawSphere(Vector3Add(m, Vector3Scale(ax, 1.0f)), 1.6f * k + 0.5f, Color{(unsigned char)(170 + c.r / 3), (unsigned char)(170 + c.g / 3), (unsigned char)(170 + c.b / 3), 230});
            DrawSphere(Vector3Add(m, Vector3Scale(ax, 2.2f)), 2.8f * k + 0.6f, Color{c.r, c.g, c.b, 110});
            DrawSphere(Vector3Add(m, Vector3Scale(ax, 2.2f)), 5.5f * k + 1.2f, Color{c.r, c.g, c.b, 35});
            rlEnableDepthMask();
            EndBlendMode();
        } else {   // (0.9.28, the owner's "more glow"): added light, not paint: a white-hot core, a flame cone, petals of fire
            // round it at a new angle each shot, and a wide soft halo; bigger for a stronger round
            k = std::min(1.f, A.flash / 0.08f);
            float e = (float)std::clamp(std::sqrt(std::max(1.0, br.cart.energy()) / 500.0), 0.7, 2.2);
            unsigned seed = (unsigned)(A.S ? A.S->shots : 0) * 2654435761u;
            float spin = (float)((seed >> 8) % 1000) / 1000.f * 6.2832f;
            Vector3 p1 = Vector3Normalize(Vector3CrossProduct(ax, {0, 0, 1})), p2 = Vector3CrossProduct(ax, p1);
            BeginBlendMode(BLEND_ADDITIVE);
            rlDisableDepthMask();
            DrawSphere(Vector3Add(m, Vector3Scale(ax, 1.2f * e)), (1.3f * k + 0.4f) * e, Color{255, 240, 200, 255});
            DrawCylinderEx(m, Vector3Add(m, Vector3Scale(ax, (7.f * k + 1.5f) * e)), (1.3f * k + 0.3f) * e, 0.15f, 12, Color{255, 170, 70, 190});
            for (int q = 0; q < 4; q++) {
                float a = spin + q * 1.5708f;
                Vector3 side = Vector3Add(Vector3Scale(p1, std::cos(a)), Vector3Scale(p2, std::sin(a)));
                Vector3 tip = Vector3Add(m, Vector3Scale(Vector3Add(Vector3Scale(ax, 0.8f), Vector3Scale(side, 0.6f)), (3.6f * k + 0.6f) * e));
                DrawCylinderEx(Vector3Add(m, Vector3Scale(ax, 0.5f * e)), tip, 0.45f * k * e + 0.1f, 0.05f, 8, Color{255, 140, 50, 150});
            }
            const float rs[5] = {2.0f, 3.0f, 4.2f, 5.4f, 6.8f};   // (layers of halo, each fainter, so it fades softly)
            const unsigned char as[5] = {48, 30, 20, 13, 8};
            for (int q = 0; q < 5; q++) DrawSphere(Vector3Add(m, Vector3Scale(ax, 2.5f * e)), (rs[q] * k + 0.3f * (q + 1)) * e, Color{255, (unsigned char)(130 - q * 8), 40, as[q]});
            rlEnableDepthMask();
            EndBlendMode();
        }
    }
}

bool cutAwayPart(const Design& D, int i) {
    if (i < 0 || i >= (int)D.bodies.size()) return false;
    const BodyDef& d = D.bodies[i];
    if (d.z - d.thick / 2 <= 0.5) return false;   // (not wholly on the near side)
    double outer = -1e9;
    for (auto& b : D.bodies) if (!b.magazine) outer = std::max(outer, b.z + b.thick / 2);
    return d.z + d.thick / 2 >= outer - 3;        // (the near skin, not a small part inside it)
}
