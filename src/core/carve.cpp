// Gunsmith3D - carves (see carve.hpp).
#include "carve.hpp"
#include <array>
#include <algorithm>
#include <algorithm>
#include <cmath>

namespace carve {

using csg::cross;
using csg::dot;
using csg::unit;
static const double PI_ = 3.14159265358979323846;

void frame(const CarveDef& c, P3& u, P3& v, P3& d) {
    d = unit({c.dx, c.dy, c.dz});
    P3 u0 = P3{1, 0, 0} - d * d.x;          // forward, laid flat across the cutter
    if (dot(u0, u0) < 0.01) u0 = P3{0, 0, 1} - d * d.z;  // cutting along the bore: use the depth axis
    u0 = unit(u0);
    P3 v0 = cross(d, u0);
    double s = c.spin * PI_ / 180, cs = std::cos(s), sn = std::sin(s);
    u = u0 * cs + v0 * sn;
    v = v0 * cs - u0 * sn;
}

// (0.10.12, the owner's: "it's not possible to mirror parts with their cuts and it not be messed up") a cut reflected
// across any plane (through o, facing n; in design mm, with z = atZ), exactly: where it goes in, its direction and the
// shape's frame. A reflection turns a frame inside out, so the shape comes out flipped along u: every shape but the
// round-over (cove) is the same flipped that way; a cove is turned a quarter and its width and height swapped.
CarveDef reflected(const CarveDef& c, P3 o, P3 n) {
    n = unit(n);
    auto R = [&](P3 q) { return q - n * (2 * dot(q, n)); };
    P3 u, v, d;
    frame(c, u, v, d);
    P3 at{c.at.x, c.at.y, c.atZ};
    P3 at2 = o + R(at - o);
    CarveDef m = c;
    m.at = {at2.x, at2.y}; m.atZ = at2.z;
    P3 d2 = R(d), v2 = R(v);
    m.dx = d2.x; m.dy = d2.y; m.dz = d2.z;
    m.spin = 0;
    P3 u0, v0, dd;
    frame(m, u0, v0, dd);   // the frame at spin 0 for the new direction
    m.spin = std::atan2(-dot(v2, u0), dot(v2, v0)) * 180 / PI_;
    if (m.shape == "cove") { m.spin += 90; std::swap(m.w, m.h); }
    m.spin = std::remainder(m.spin, 360.0);
    if (std::fabs(m.spin) < 1e-9) m.spin = 0;
    return m;
}
CarveDef mirrored(const CarveDef& c, int axis, double mid) {
    P3 o{axis == 0 ? mid : 0, axis == 1 ? mid : 0, axis == 2 ? mid : 0}, n{axis == 0 ? 1.0 : 0, axis == 1 ? 1.0 : 0, axis == 2 ? 1.0 : 0};
    return reflected(c, o, n);
}

std::vector<V2> shape2D(const CarveDef& c, int segs) {
    double a = std::max(0.1, c.w) / 2, b = std::max(0.1, c.h) / 2;
    std::vector<V2> o;
    if (c.shape == "rect") o = {{-a, -b}, {a, -b}, {a, b}, {-a, b}};
    else if (c.shape == "tri") o = {{-a, -b}, {a, -b}, {0, b}};
    else if (c.shape == "cove") {  // (0.9.8) the space between a corner of the square and the circle through it: cut into an
        // edge it rounds it over. The square's corner is at +u +v; the arc is the circle round the opposite corner.
        int n = std::max(6, segs / 3);
        o.push_back({a, b});
        for (int i = 0; i <= n; i++) { double t = PI_ / 2 * i / n; o.push_back({-a + 2 * a * std::cos(t), -b + 2 * b * std::sin(t)}); }
    }
    else if (c.shape == "half") {  // flat side along u at the bottom, round over the top
        int n = std::max(4, segs / 2);
        for (int i = 0; i <= n; i++) { double t = PI_ * i / n; o.push_back({a * std::cos(t), -b + 2 * b * std::sin(t)}); }
    } else {
        for (int i = 0; i < segs; i++) { double t = 2 * PI_ * i / segs; o.push_back({a * std::cos(t), b * std::sin(t)}); }
    }
    return o;
}

double leadIn(const CarveDef& c) { return 0.3 + 0.5 * std::max(c.w, c.h); }

static Prism prismOf(const CarveDef& c, const BodyDef& b, const std::vector<V2>& shape) {
    P3 u, v, d;
    frame(c, u, v, d);
    double lead = leadIn(c), deep = c.depth > 0 ? c.depth : 2000.0;
    P3 s = P3{c.at.x, c.at.y, b.z + c.atZ} - d * lead;
    Prism p;
    for (auto& q : shape) {
        P3 a = s + u * q.x + v * q.y;
        p.lo.push_back(a);
        p.hi.push_back(a + d * (lead + deep));
    }
    return p;
}
Prism prism(const CarveDef& c, const BodyDef& b) { return prismOf(c, b, shape2D(c)); }
std::vector<Prism> prisms(const CarveDef& c, const BodyDef& b) {
    if (c.shape != "cove") return {prism(c, b)};
    // (concave: cut as convex wedges fanned from the square's corner, each a prism the cutting and the physics take as is)
    auto o = shape2D(c);
    std::vector<Prism> out;
    for (size_t i = 1; i + 1 < o.size(); i++) out.push_back(prismOf(c, b, {o[0], o[i], o[i + 1]}));
    return out;
}

std::vector<csg::Poly> prismPolys(const Prism& p, const CarveDef& c, bool fanCaps) {
    P3 u, v, d;
    frame(c, u, v, d);
    size_t n = p.lo.size();
    std::vector<csg::Poly> out;
    auto add = [&](std::vector<csg::Vert> vs, P3 want) {   // faced along `want` (outward)
        csg::Poly q = csg::makePoly(vs);
        if (dot(q.pn, want) < 0) {
            std::reverse(vs.begin(), vs.end());
            q = csg::makePoly(vs);
        }
        out.push_back(q);
    };
    std::vector<csg::Vert> lo, hi;
    for (size_t i = 0; i < n; i++) { lo.push_back({p.lo[i], d * -1}); hi.push_back({p.hi[i], d}); }
    if (fanCaps)   // a concave outline that is star-shaped from its first corner (the cove): the ends as fans from it
        for (size_t i = 1; i + 1 < n; i++) { add({lo[0], lo[i], lo[i + 1]}, d * -1); add({hi[0], hi[i], hi[i + 1]}, d); }
    else { add(lo, d * -1); add(hi, d); }
    // side walls: outward from the outline's winding in the cutter's own plane (0.9.37: the old test against the middle
    // point turned a concave cove's arc walls inward), smooth where the outline turns only a little (round cutters),
    // flat across corners
    double area2 = 0;
    for (size_t i = 0; i < n; i++) {
        const P3 &a = p.lo[i], &b = p.lo[(i + 1) % n];
        area2 += dot(a, u) * dot(b, v) - dot(b, u) * dot(a, v);
    }
    std::vector<P3> fn(n);
    for (size_t i = 0; i < n; i++) {
        P3 e = p.lo[(i + 1) % n] - p.lo[i];
        double eu = dot(e, u), ev = dot(e, v);
        P3 nn = u * ev - v * eu;   // right of the edge: outward when the outline runs counter-clockwise
        if (area2 < 0) nn = nn * -1;
        fn[i] = unit(nn);
    }
    auto vn = [&](size_t edge, size_t vert) {
        size_t other = vert == edge ? (edge + n - 1) % n : (edge + 1) % n;  // the wall on the other side of that corner
        P3 e = fn[edge], o = fn[other];
        if (dot(e, o) < std::cos(25 * PI_ / 180)) return e;
        return unit(e + o);
    };
    for (size_t i = 0; i < n; i++) {
        size_t j = (i + 1) % n;
        add({{p.lo[i], vn(i, i)}, {p.lo[j], vn(i, j)}, {p.hi[j], vn(i, j)}, {p.hi[i], vn(i, i)}}, fn[i]);
    }
    return out;
}

std::vector<csg::Poly> cutPolys(const CarveDef& c, const BodyDef& b) {
    // (0.9.37) a cove is cut as one solid: cutting it as fanned wedges one after another left slivers and teeth along
    // the rounded edge where the wedges' shared faces met the part
    return prismPolys(prism(c, b), c, c.shape == "cove");
}

static std::vector<V2> hull2(std::vector<V2> p) {
    std::sort(p.begin(), p.end(), [](V2 a, V2 b) { return a.x < b.x || (a.x == b.x && a.y < b.y); });
    if (p.size() < 3) return {};
    auto cr = [](V2 o, V2 a, V2 b) { return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x); };
    std::vector<V2> h(2 * p.size());
    size_t k = 0;
    for (size_t i = 0; i < p.size(); i++) { while (k >= 2 && cr(h[k - 2], h[k - 1], p[i]) <= 1e-12) k--; h[k++] = p[i]; }
    for (size_t i = p.size() - 1, t = k + 1; i-- > 0;) { while (k >= t && cr(h[k - 2], h[k - 1], p[i]) <= 1e-12) k--; h[k++] = p[i]; }
    h.resize(k - 1);
    return h.size() >= 3 ? h : std::vector<V2>{};
}

std::vector<V2> section(const Prism& p, double z) {
    std::vector<V2> pts;
    auto edge = [&](const P3& a, const P3& b) {
        double da = a.z - z, db = b.z - z;
        if (std::fabs(da) < 1e-9) pts.push_back({a.x, a.y});
        if (da * db < 0) { double t = da / (da - db); pts.push_back({a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t}); }
    };
    size_t n = p.lo.size();
    for (size_t i = 0; i < n; i++) {
        size_t j = (i + 1) % n;
        edge(p.lo[i], p.lo[j]); edge(p.hi[i], p.hi[j]); edge(p.lo[i], p.hi[i]);
        if (std::fabs(p.hi[i].z - z) < 1e-9) pts.push_back({p.hi[i].x, p.hi[i].y});
    }
    return hull2(pts);
}

static double area2(const std::vector<V2>& q) {
    double a = 0;
    for (size_t i = 0; i < q.size(); i++) { const V2 &p = q[i], &r = q[(i + 1) % q.size()]; a += p.x * r.y - r.x * p.y; }
    return a / 2;
}

bool inConvex(const std::vector<V2>& q, V2 p) {
    if (q.size() < 3) return false;
    bool pos = false, neg = false;
    for (size_t i = 0; i < q.size(); i++) {
        const V2 &a = q[i], &b = q[(i + 1) % q.size()];
        double c = (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x);
        if (c > 0) pos = true; else if (c < 0) neg = true;
        if (pos && neg) return false;
    }
    return true;
}

// A cut's fingerprint, to tell whether the cuts change between two depths.
struct Sig { double a, x0, y0, x1, y1; };
static Sig sigOf(const std::vector<V2>& q) {
    Sig s{std::fabs(area2(q)), 1e9, 1e9, -1e9, -1e9};
    for (auto& p : q) { s.x0 = std::min(s.x0, p.x); s.y0 = std::min(s.y0, p.y); s.x1 = std::max(s.x1, p.x); s.y1 = std::max(s.y1, p.y); }
    if (q.empty()) s = {0, 0, 0, 0, 0};
    return s;
}
static bool same(const std::vector<std::vector<V2>>& A, const std::vector<std::vector<V2>>& B, double tol) {
    if (A.size() != B.size()) return false;
    for (size_t i = 0; i < A.size(); i++) {
        Sig a = sigOf(A[i]), b = sigOf(B[i]);
        if (std::fabs(a.x0 - b.x0) > tol || std::fabs(a.y0 - b.y0) > tol || std::fabs(a.x1 - b.x1) > tol || std::fabs(a.y1 - b.y1) > tol) return false;
        if (std::fabs(a.a - b.a) > std::max(0.02, 0.02 * std::max(a.a, b.a))) return false;
    }
    return true;
}

// two sets of outlines with the same corners (within tol mm, in any order): a straight-sided stretch of a 3D shape
static bool sameCorners(const std::vector<std::vector<V2>>& A, const std::vector<std::vector<V2>>& B, double tol) {
    if (A.size() != B.size()) return false;
    for (size_t i = 0; i < A.size(); i++) {
        if (A[i].size() != B[i].size()) return false;
        for (int pass = 0; pass < 2; pass++) {
            const auto &P = pass ? B[i] : A[i], &Q = pass ? A[i] : B[i];
            for (auto& p : P) {
                bool hit = false;
                for (auto& q : Q) if (std::fabs(p.x - q.x) <= tol && std::fabs(p.y - q.y) <= tol) { hit = true; break; }
                if (!hit) return false;
            }
        }
    }
    return true;
}

bool tilted(const BodyDef& b) { return std::fabs(b.tiltX) > 1e-6 || std::fabs(b.tiltY) > 1e-6; }
void tiltMatrix(const BodyDef& b, double R[3][3]) {
    // + X leans the top (-y) toward the near side (+z); + Y swings the front (+x) toward the near side
    double ax = -b.tiltX * PI_ / 180, ay = -b.tiltY * PI_ / 180;
    double cx = std::cos(ax), sx = std::sin(ax), cy = std::cos(ay), sy = std::sin(ay);
    double Rx[3][3] = {{1, 0, 0}, {0, cx, -sx}, {0, sx, cx}};
    double Ry[3][3] = {{cy, 0, sy}, {0, 1, 0}, {-sy, 0, cy}};
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) { R[i][j] = 0; for (int k = 0; k < 3; k++) R[i][j] += Ry[i][k] * Rx[k][j]; }
}
void tiltDepth(const BodyDef& b, double& z0, double& z1) {
    double R[3][3]; tiltMatrix(b, R);
    V2 c = centroidOf(b);
    double t = std::max(0.5, b.thick) / 2;
    z0 = 1e9; z1 = -1e9;
    for (auto& p : outlineOf(b)) for (double dz : {-t, t}) {
        double z = R[2][0] * (p.x - c.x) + R[2][1] * (p.y - c.y) + R[2][2] * dz;
        z0 = std::min(z0, b.z + z); z1 = std::max(z1, b.z + z);
    }
}
static std::vector<V2> clipHalf(const std::vector<V2>& poly, double a, double bb, double c) {  // keep a*x + b*y <= c
    std::vector<V2> out;
    for (size_t i = 0; i < poly.size(); i++) {
        V2 p = poly[i], q = poly[(i + 1) % poly.size()];
        double fp = a * p.x + bb * p.y - c, fq = a * q.x + bb * q.y - c;
        if (fp <= 0) out.push_back(p);
        if ((fp < 0) != (fq < 0) && std::fabs(fp - fq) > 1e-12) { double t = fp / (fp - fq); out.push_back({p.x + (q.x - p.x) * t, p.y + (q.y - p.y) * t}); }
    }
    return out;
}
std::vector<std::vector<V2>> tiltSection(const BodyDef& b, double z) {
    // a point (x, y) at depth z is in the part when R^T (its offset from the middle) lies in the outline, within the thickness
    double R[3][3]; tiltMatrix(b, R);
    V2 c = centroidOf(b);
    double t = std::max(0.5, b.thick) / 2, qz = z - b.z;
    // R^T rows: part.x = R[0][0] qx + R[1][0] qy + R[2][0] qz, part.y = R[0][1] qx + R[1][1] qy + R[2][1] qz, part.z = R[0][2] ...
    double m00 = R[0][0], m01 = R[1][0], m10 = R[0][1], m11 = R[1][1], det = m00 * m11 - m01 * m10;
    if (std::fabs(det) < 0.25) {
        // (0.9.39) nearly edge on (leaned toward 90 degrees or past it): the old way divides by almost nothing, so the
        // part had no physics past 85 and the lean was capped there. Slice the turned solid itself instead.
        BodyDef f = b;
        f.tiltX = f.tiltY = 0; f.mesh = MeshDef{};
        meshFromPart(f);
        for (auto& p : f.mesh.v) {
            double q[3] = {p.x - c.x, p.y - c.y, p.z - b.z}, r[3];
            for (int i = 0; i < 3; i++) r[i] = R[i][0] * q[0] + R[i][1] * q[1] + R[i][2] * q[2];
            p = {c.x + r[0], c.y + r[1], b.z + r[2]};
        }
        return meshSection(f.mesh, z);
    }
    std::vector<V2> poly;
    for (auto& p : outlineOf(b)) {
        double px = p.x - c.x - R[2][0] * qz, py = p.y - c.y - R[2][1] * qz;
        double qx = (m11 * px - m01 * py) / det, qy = (-m10 * px + m00 * py) / det;
        poly.push_back({qx, qy});
    }
    // within the thickness: -t <= R[0][2] qx + R[1][2] qy + R[2][2] qz <= t
    double a = R[0][2], bb = R[1][2], k = R[2][2] * qz;
    poly = clipHalf(poly, a, bb, t - k);
    if (poly.size() >= 3) poly = clipHalf(poly, -a, -bb, t + k);
    if (poly.size() < 3) return {};
    for (auto& p : poly) { p.x += c.x; p.y += c.y; }
    return {poly};
}

// ---------------------------------------------------------------- hollow parts
bool hollowOn(const BodyDef& b) { return b.hollow.on && !b.round && !tilted(b) && b.pts.size() >= 3; }
static double edgeWall(const BodyDef& b, size_t i) {
    double e = i < b.hollow.edges.size() ? b.hollow.edges[i] : -1;
    return e < 0 ? b.hollow.wall : e;
}
std::vector<V2> hollowInside(const BodyDef& b) {
    const auto& P = b.pts;
    size_t n = P.size();
    double a2 = 0;
    for (size_t i = 0; i < n; i++) a2 += P[i].x * P[(i + 1) % n].y - P[(i + 1) % n].x * P[i].y;
    double s = a2 > 0 ? 1 : -1;   // which side is inside
    // each edge moved in by its wall (an open edge: pushed 3 mm out, so the inside breaks through it)
    struct L { V2 p, d; };
    std::vector<L> ls;
    for (size_t i = 0; i < n; i++) {
        V2 a = P[i], c = P[(i + 1) % n];
        double dx = c.x - a.x, dy = c.y - a.y, l = std::hypot(dx, dy);
        if (l < 1e-9) { ls.push_back({a, {1, 0}}); continue; }
        dx /= l; dy /= l;
        V2 in{-dy * s, dx * s};   // the inward normal
        double w = edgeWall(b, i);
        double off = w > 0 ? w : -3;
        ls.push_back({{a.x + in.x * off, a.y + in.y * off}, {dx, dy}});
    }
    std::vector<V2> out;
    for (size_t i = 0; i < n; i++) {   // the corner between edge i-1 and edge i
        const L& A = ls[(i + n - 1) % n]; const L& B = ls[i];
        double den = A.d.x * B.d.y - A.d.y * B.d.x;
        if (std::fabs(den) < 1e-9) { out.push_back(B.p); continue; }
        double t = ((B.p.x - A.p.x) * B.d.y - (B.p.y - A.p.y) * B.d.x) / den;
        out.push_back({A.p.x + A.d.x * t, A.p.y + A.d.y * t});
    }
    double b2 = 0;
    for (size_t i = 0; i < n; i++) b2 += out[i].x * out[(i + 1) % n].y - out[(i + 1) % n].x * out[i].y;
    if (b2 * a2 <= 0 || std::fabs(b2) < 1e-6) return {};   // walls thicker than the part: nothing inside
    return out;
}
static double cross3(V2 a, V2 b, V2 c) { return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x); }
static bool convexLoop(const std::vector<V2>& p) {
    double sg = 0;
    for (size_t i = 0; i < p.size(); i++) {
        double c = cross3(p[i], p[(i + 1) % p.size()], p[(i + 2) % p.size()]);
        if (std::fabs(c) < 1e-9) continue;
        if (sg == 0) sg = c; else if ((c > 0) != (sg > 0)) return false;
    }
    return true;
}
std::vector<std::vector<V2>> hollowPieces(const BodyDef& b) {
    if (!hollowOn(b)) return {};
    return convexPieces(hollowInside(b));
}
// (0.10.17) a 3D part's cross-section: the loops that lie inside another loop an odd number of times are holes, not
// solid. The holes go to the slab's cuts (in convex pieces, as the physics wants them); the rest stay its outlines.
void splitHoles(std::vector<std::vector<V2>>& loops, std::vector<std::vector<V2>>& cav) {
    if (loops.size() < 2) return;
    auto inside = [](const std::vector<V2>& poly, V2 p) {
        bool in = false;
        for (size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++)
            if (((poly[i].y > p.y) != (poly[j].y > p.y)) && p.x < (poly[j].x - poly[i].x) * (p.y - poly[i].y) / (poly[j].y - poly[i].y) + poly[i].x) in = !in;
        return in;
    };
    std::vector<std::vector<V2>> solid;
    for (size_t i = 0; i < loops.size(); i++) {
        if (loops[i].size() < 3) continue;
        V2 m{0, 0};   // (a point just inside this loop's first edge, so a loop sharing corners with another still counts right)
        for (auto& q : loops[i]) { m.x += q.x; m.y += q.y; }
        m.x /= loops[i].size(); m.y /= loops[i].size();
        V2 probe = loops[i][0];
        probe = {probe.x + (m.x - probe.x) * 1e-3, probe.y + (m.y - probe.y) * 1e-3};
        int depth = 0;
        for (size_t j = 0; j < loops.size(); j++) if (j != i && loops[j].size() >= 3 && inside(loops[j], probe)) depth++;
        if (depth % 2 == 0) solid.push_back(loops[i]);
        else for (auto& piece : convexPieces(loops[i])) cav.push_back(piece);
    }
    if (!solid.empty()) loops = solid;
}
std::vector<std::vector<V2>> convexPieces(const std::vector<V2>& in) {
    if (in.size() < 3) return {};
    if (convexLoop(in)) return {in};
    // ear clipping into triangles, then neighbours merged while they stay convex (Hertel-Mehlhorn)
    double a2 = 0;
    for (size_t i = 0; i < in.size(); i++) a2 += in[i].x * in[(i + 1) % in.size()].y - in[(i + 1) % in.size()].x * in[i].y;
    std::vector<int> idx(in.size());
    for (size_t i = 0; i < in.size(); i++) idx[i] = (int)i;
    if (a2 < 0) std::reverse(idx.begin(), idx.end());
    std::vector<std::array<int, 3>> tris;
    int guard = 0;
    while (idx.size() > 3 && guard++ < 10000) {
        bool cut = false;
        for (size_t k = 0; k < idx.size(); k++) {
            int ia = idx[(k + idx.size() - 1) % idx.size()], ib = idx[k], ic = idx[(k + 1) % idx.size()];
            if (cross3(in[ia], in[ib], in[ic]) <= 1e-9) continue;
            bool inside = false;
            for (int q : idx) {
                if (q == ia || q == ib || q == ic) continue;
                if (cross3(in[ia], in[ib], in[q]) >= 0 && cross3(in[ib], in[ic], in[q]) >= 0 && cross3(in[ic], in[ia], in[q]) >= 0) { inside = true; break; }
            }
            if (inside) continue;
            tris.push_back({ia, ib, ic});
            idx.erase(idx.begin() + k);
            cut = true;
            break;
        }
        if (!cut) break;
    }
    if (idx.size() == 3) tris.push_back({idx[0], idx[1], idx[2]});
    std::vector<std::vector<int>> polys;
    for (auto& t : tris) polys.push_back({t[0], t[1], t[2]});
    bool merged = true;
    while (merged) {
        merged = false;
        for (size_t i = 0; i < polys.size() && !merged; i++)
            for (size_t j = i + 1; j < polys.size() && !merged; j++) {
                auto& A = polys[i]; auto& B = polys[j];
                for (size_t a = 0; a < A.size() && !merged; a++) {
                    int u = A[a], v = A[(a + 1) % A.size()];
                    for (size_t bb = 0; bb < B.size(); bb++) {
                        if (B[bb] != v || B[(bb + 1) % B.size()] != u) continue;   // the shared edge, the other way round
                        std::vector<int> m;
                        for (size_t q = 0; q < A.size(); q++) { m.push_back(A[(a + 1 + q) % A.size()]); if (q == A.size() - 1) break; }
                        // A from v round to u, then B's other corners from after u back to before v
                        for (size_t q = 2; q < B.size(); q++) m.push_back(B[(bb + q) % B.size()]);
                        std::vector<V2> pp; for (int q : m) pp.push_back(in[q]);
                        if (convexLoop(pp)) { A = m; polys.erase(polys.begin() + j); merged = true; }
                        break;
                    }
                }
            }
    }
    std::vector<std::vector<V2>> out;
    for (auto& p : polys) { std::vector<V2> pp; for (int q : p) pp.push_back(in[q]); out.push_back(pp); }
    return out;
}
void hollowDepth(const BodyDef& b, double& z0, double& z1) {
    double t = std::max(0.5, b.thick), sd = b.hollow.sides < 0 ? b.hollow.wall : b.hollow.sides;
    z0 = b.z - t / 2 + sd; z1 = b.z + t / 2 - sd;
    if (sd <= 0) { z0 -= 1; z1 += 1; }   // (open right through)
}

std::vector<Slice> slices(const BodyDef& b, int maxSlices) {
    const bool meshed = meshShaped(b);   // a free 3D mesh: neither round nor tilted, whatever it says
    const bool shaped = (depthShaped(b) && !b.round && !tilted(b)) || meshed;
    const bool hol = hollowOn(b);
    if (b.carves.empty() && !b.round && !tilted(b) && !shaped && !hol) return {};
    if (tilted(b) && !b.round && !meshed) {  // even slabs through the depth the tilted part spans (its carves show, but don't collide yet)
        double z0, z1;
        tiltDepth(b, z0, z1);
        int n = std::clamp((int)std::ceil((z1 - z0) / 1.5), 3, std::max(3, maxSlices));
        std::vector<Slice> out;
        for (int k = 0; k < n; k++) {
            Slice sl; sl.z0 = z0 + (z1 - z0) * k / n; sl.z1 = z0 + (z1 - z0) * (k + 1) / n;
            sl.outlines = tiltSection(b, (sl.z0 + sl.z1) / 2);
            if (!sl.outlines.empty()) out.push_back(sl);
        }
        return out;
    }
    std::vector<Prism> P;
    for (auto& c : b.carves) for (auto& q : prisms(c, b)) P.push_back(q);
    double t = std::max(0.5, b.thick), zA = b.z - t / 2, zB = b.z + t / 2;
    double ox0 = 1e9, oy0 = 1e9, ox1 = -1e9, oy1 = -1e9;
    for (auto& p : b.pts) { ox0 = std::min(ox0, p.x); oy0 = std::min(oy0, p.y); ox1 = std::max(ox1, p.x); oy1 = std::max(oy1, p.y); }
    if (meshed) for (auto& p : b.mesh.v) { ox0 = std::min(ox0, p.x); oy0 = std::min(oy0, p.y); ox1 = std::max(ox1, p.x); oy1 = std::max(oy1, p.y); }
    ox0 -= 20; oy0 -= 20; ox1 += 20; oy1 += 20;  // (bowed edges reach a little outside the control points)
    std::vector<std::vector<V2>> hp = hol ? hollowPieces(b) : std::vector<std::vector<V2>>{};
    double hz0 = 0, hz1 = 0;
    if (hol) hollowDepth(b, hz0, hz1);
    auto cutsAt = [&](double z) {
        std::vector<std::vector<V2>> cav;
        if (z > hz0 && z < hz1) for (auto& q : hp) cav.push_back(q);   // the hollow inside
        for (auto& p : P) {
            auto s = section(p, z);
            if (s.empty()) continue;
            Sig g = sigOf(s);
            if (g.a < 1e-4 || g.x1 < ox0 || g.x0 > ox1 || g.y1 < oy0 || g.y0 > oy1) continue;
            cav.push_back(s);
        }
        return cav;
    };
    if (shaped) {   // shaped in depth: even slabs through all it spans, each its outline at that depth (less any cuts there)
        double z0, z1;
        if (meshed) meshSpan(b.mesh, z0, z1); else depthSpan(b, z0, z1);
        int n = std::clamp((int)std::ceil((z1 - z0) / 1.0), 3, std::max(3, maxSlices));
        std::vector<Slice> out;
        for (int k = 0; k < n; k++) {
            Slice sl; sl.z0 = z0 + (z1 - z0) * k / n; sl.z1 = z0 + (z1 - z0) * (k + 1) / n;
            double zm = (sl.z0 + sl.z1) / 2;
            sl.outlines = meshed ? meshSection(b.mesh, zm) : depthSection(b, zm);
            sl.cav = cutsAt(zm);
            if (meshed) splitHoles(sl.outlines, sl.cav);   // (0.10.17) a hole through the mesh is a hole in the physics too
            if (sl.outlines.empty()) continue;
            // (0.8.57) the same shape as the slab before it (a straight-sided stretch, no cut changing): one slab, not
            // several identical ones: the physics checks every slab against every part it meets
            if (!out.empty() && std::fabs(out.back().z1 - sl.z0) < 1e-6 && sameCorners(out.back().outlines, sl.outlines, 0.02) && same(out.back().cav, sl.cav, 0.02))
                out.back().z1 = sl.z1;
            else out.push_back(sl);
        }
        return out;
    }
    std::vector<double> br = {zA, zB};
    if (hol) { if (hz0 > zA && hz0 < zB) br.push_back(hz0); if (hz1 > zA && hz1 < zB) br.push_back(hz1); }
    if (b.round) {  // a round part changes all the way through: even slabs
        int n = std::clamp((int)std::ceil(t / 1.5), 4, 10);
        for (int k = 1; k < n; k++) br.push_back(zA + t * k / n);
    }
    auto shapeAt = [&](Slice& sl) {
        sl.cav = cutsAt((sl.z0 + sl.z1) / 2);
        if (b.round) sl.outlines = roundSection(b, (sl.z0 + sl.z1) / 2 - b.z);
    };
    for (auto& p : P)
        for (auto* ring : {&p.lo, &p.hi})
            for (auto& q : *ring) if (q.z > zA && q.z < zB) br.push_back(q.z);
    std::sort(br.begin(), br.end());
    std::vector<double> bp;
    for (double z : br) if (bp.empty() || z - bp.back() > 1e-4) bp.push_back(z);
    if (bp.back() < zB - 1e-9) bp.back() = zB;
    std::vector<Slice> out;
    for (size_t i = 0; i + 1 < bp.size(); i++) {
        double p = bp[i], q = bp[i + 1], e = std::min(1e-4, (q - p) / 4);
        bool vary = !same(cutsAt(p + e), cutsAt((p + q) / 2), 0.03) || !same(cutsAt(q - e), cutsAt((p + q) / 2), 0.03);
        int n = vary ? std::max(1, (int)std::ceil((q - p) / 0.5)) : 1;
        for (int k = 0; k < n; k++) {
            Slice sl; sl.z0 = p + (q - p) * k / n; sl.z1 = p + (q - p) * (k + 1) / n;
            shapeAt(sl);
            if (!b.round && !out.empty() && same(out.back().cav, sl.cav, 0.05)) out.back().z1 = sl.z1;  // no change: one slice
            else out.push_back(sl);
        }
    }
    // too many: merge the neighbours that differ least, weighted by how thick they are
    auto diff = [](const Slice& SA, const Slice& SB) {
        const auto &A = SA.cav, &B = SB.cav;
        double d = 0, oa = 0, ob = 0;
        for (auto& q : SA.outlines) oa += sigOf(q).a;
        for (auto& q : SB.outlines) ob += sigOf(q).a;
        d += std::fabs(oa - ob);
        if (A.size() != B.size()) { for (auto& q : A) d += sigOf(q).a; for (auto& q : B) d += sigOf(q).a; return d + 1; }
        for (size_t i = 0; i < A.size(); i++) {
            Sig a = sigOf(A[i]), b = sigOf(B[i]);
            d += std::fabs(a.a - b.a) + std::fabs(a.x0 - b.x0) + std::fabs(a.x1 - b.x1) + std::fabs(a.y0 - b.y0) + std::fabs(a.y1 - b.y1);
        }
        return d;
    };
    while ((int)out.size() > std::max(1, maxSlices)) {
        size_t best = 0; double bc = 1e18;
        for (size_t i = 0; i + 1 < out.size(); i++) {
            double c = diff(out[i], out[i + 1]) * (out[i + 1].z1 - out[i].z0);
            if (c < bc) { bc = c; best = i; }
        }
        out[best].z1 = out[best + 1].z1;
        shapeAt(out[best]);
        out.erase(out.begin() + best + 1);
    }
    if (b.round)  // depths the round part doesn't reach
        out.erase(std::remove_if(out.begin(), out.end(), [](const Slice& x) { return x.outlines.empty(); }), out.end());
    return out;
}

bool material(const std::vector<V2>& o, const std::vector<std::vector<V2>>& cav, double& area, V2& cen, double& J) {
    double y0 = 1e9, y1 = -1e9;
    for (auto& p : o) { y0 = std::min(y0, p.y); y1 = std::max(y1, p.y); }
    if (o.size() < 3 || y1 <= y0) return false;
    int rows = std::clamp((int)((y1 - y0) / 0.05), 200, 4000);
    double dy = (y1 - y0) / rows, A = 0, Sx = 0, Sy = 0, Sxx = 0, Syy = 0;
    std::vector<double> xs;
    std::vector<std::pair<double, double>> in, cut;
    auto crossings = [&](const std::vector<V2>& q, double y) {
        xs.clear();
        for (size_t i = 0; i < q.size(); i++) {
            const V2 &a = q[i], &b = q[(i + 1) % q.size()];
            if ((a.y <= y && y < b.y) || (b.y <= y && y < a.y)) xs.push_back(a.x + (y - a.y) * (b.x - a.x) / (b.y - a.y));
        }
        std::sort(xs.begin(), xs.end());
    };
    for (int r = 0; r < rows; r++) {
        double y = y0 + (r + 0.5) * dy;
        crossings(o, y);
        in.clear();
        for (size_t i = 0; i + 1 < xs.size(); i += 2) in.push_back({xs[i], xs[i + 1]});
        cut.clear();
        for (auto& c : cav) { crossings(c, y); if (xs.size() >= 2) cut.push_back({xs.front(), xs.back()}); }
        for (auto& c : cut) {  // take each cut out of the solid spans
            std::vector<std::pair<double, double>> nx;
            for (auto& s : in) {
                if (c.second <= s.first || c.first >= s.second) { nx.push_back(s); continue; }
                if (c.first > s.first) nx.push_back({s.first, c.first});
                if (c.second < s.second) nx.push_back({c.second, s.second});
            }
            in.swap(nx);
        }
        for (auto& s : in) {
            double a = s.first, b = s.second, L = b - a;
            A += L * dy; Sx += (b * b - a * a) / 2 * dy; Sy += y * L * dy;
            Sxx += (b * b * b - a * a * a) / 3 * dy; Syy += (y * y * L + L * dy * dy / 12) * dy;
        }
    }
    if (A < 1e-6) return false;
    area = A; cen = {Sx / A, Sy / A};
    J = std::max(0.0, Sxx + Syy - A * (cen.x * cen.x + cen.y * cen.y));
    return true;
}

double volume(const BodyDef& b) {
    std::vector<V2> o = outlineOf(b);
    double a = 0;
    for (size_t i = 0; i < o.size(); i++) { const V2 &p = o[i], &r = o[(i + 1) % o.size()]; a += p.x * r.y - r.x * p.y; }
    if (b.carves.empty() && !b.round) return std::fabs(a / 2) * b.thick;
    double v = 0;
    for (auto& s : slices(b)) {
        double ar, J; V2 c;
        if (s.outlines.empty()) { if (material(o, s.cav, ar, c, J)) v += ar * (s.z1 - s.z0); }
        else for (auto& q : s.outlines) if (material(q, s.cav, ar, c, J)) v += ar * (s.z1 - s.z0);
    }
    return v;
}
void moveCarves(BodyDef& b, double dx, double dy) { for (auto& c : b.carves) { c.at.x += dx; c.at.y += dy; } }
void mirrorCarves(BodyDef& b, V2 a, V2 c) {   // across the side-view line a-c (the plane through it, straight across the gun)
    double lx = c.x - a.x, ly = c.y - a.y, l = std::hypot(lx, ly);
    if (l < 1e-12) return;
    for (auto& k : b.carves) k = reflected(k, {a.x, a.y, 0}, {-ly / l, lx / l, 0});
}
void flipCarvesZ(BodyDef& b) { for (auto& c : b.carves) c = reflected(c, {0, 0, 0}, {0, 0, 1}); }   // across the part's middle plane (z)
void rethick(BodyDef& b, double oldThick) {
    double o = std::max(0.5, oldThick) / 2, n = std::max(0.5, b.thick) / 2;
    for (auto& c : b.carves) {
        if (std::fabs(c.atZ - o) < 0.05) c.atZ = n;
        else if (std::fabs(c.atZ + o) < 0.05) c.atZ = -n;
    }
}

}  // namespace carve
