// PolyGun on Godot: small helpers shared by the bench's files (see common.hpp).
#include "common.hpp"

#include <cmath>

#include <godot_cpp/variant/packed_float32_array.hpp>
#include <cstdio>
#if defined(_WIN32) || defined(__unix__)
#include <pthread.h>
#endif

using namespace godot;

namespace polygun {

Color hexColor(const std::string& h, Color def) {
    if ((h.size() != 7 && h.size() != 9) || h[0] != '#') return def;
    unsigned v = 0;
    if (std::sscanf(h.c_str() + 1, "%x", &v) != 1) return def;
    if (h.size() == 9) return Color((v >> 24 & 255) / 255.f, (v >> 16 & 255) / 255.f, (v >> 8 & 255) / 255.f, (v & 255) / 255.f);
    return Color((v >> 16 & 255) / 255.f, (v >> 8 & 255) / 255.f, (v & 255) / 255.f, 1);
}

// partmesh winds faces counter-clockwise from outside (OpenGL's way); Godot's front faces are clockwise, so each
// triangle's order is turned round.
void addSurface(Ref<ArrayMesh>& m, const partmesh::Tris& t, double scale) {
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
    if (!t.uv.empty()) {   // tangents from each triangle's picture directions (a finish's normal map needs them)
        PackedFloat32Array tg;
        tg.resize((int64_t)n * 4);
        for (size_t f = 0; f + 2 < n; f += 3) {
            Vector3 p0 = v[f], p1 = v[f + 1], p2 = v[f + 2];
            Vector2 u0 = uv[f], u1 = uv[f + 1], u2 = uv[f + 2];
            Vector3 e1 = p1 - p0, e2 = p2 - p0;
            Vector2 d1 = u1 - u0, d2 = u2 - u0;
            real_t r = d1.x * d2.y - d2.x * d1.y;
            Vector3 T(1, 0, 0), B(0, 1, 0);
            if (std::fabs(r) > 1e-12f) { T = (e1 * d2.y - e2 * d1.y) / r; B = (e2 * d1.x - e1 * d2.x) / r; }
            for (size_t k = f; k < f + 3; k++) {
                Vector3 N = nn[k];
                Vector3 tk = (T - N * N.dot(T));
                if (tk.length_squared() < 1e-12f) tk = N.cross(Vector3(0, 0, 1)).length_squared() > 1e-6f ? N.cross(Vector3(0, 0, 1)) : Vector3(1, 0, 0);
                tk = tk.normalized();
                real_t w = N.cross(tk).dot(B) < 0 ? -1.f : 1.f;
                tg.set((int64_t)k * 4, tk.x); tg.set((int64_t)k * 4 + 1, tk.y); tg.set((int64_t)k * 4 + 2, tk.z); tg.set((int64_t)k * 4 + 3, w);
            }
        }
        arr[Mesh::ARRAY_TANGENT] = tg;
    }
    m->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arr);
}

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

Basis alongX(Vector3 dir) {
    dir = dir.normalized();
    Vector3 x(1, 0, 0);
    real_t d = x.dot(dir);
    if (d > 0.99999f) return Basis();
    if (d < -0.99999f) return Basis(Vector3(0, 1, 0), (real_t)PI_);
    return Basis(x.cross(dir).normalized(), std::acos(d));
}
Basis frameX(Vector3 dir) {
    Vector3 x = dir.normalized(), up(0, 1, 0);
    if (std::fabs(x.dot(up)) > 0.98f) up = Vector3(0, 0, 1);
    Vector3 z = x.cross(up).normalized(), y = z.cross(x);
    return Basis(x, y, z);   // (columns)
}

}  // namespace polygun
