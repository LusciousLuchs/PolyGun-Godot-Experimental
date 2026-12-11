// Rust and grime (0.9.30) baked into a picture that repeats seamlessly, with its height alongside (0.10.13). No
// graphics: the raylib game (app/usertex.cpp) and the Godot one turn the result into their own textures.
#include "wearbake.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace wearbake {

namespace {
struct Rng { uint64_t s; double next() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return (s >> 11) * (1.0 / 9007199254740992.0); } };
uint32_t hash3(int x, int y, uint32_t seed) {
    uint32_t h = seed * 0x9E3779B1u ^ (uint32_t)x * 0x85EBCA77u ^ (uint32_t)y * 0xC2B2AE3Du;
    h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; h ^= h >> 15;
    return h;
}
double lattice(int x, int y, int P, uint32_t seed) { x = ((x % P) + P) % P; y = ((y % P) + P) % P; return (hash3(x, y, seed) & 0xFFFFFF) / 16777215.0; }
double vnoise(double u, double v, int P, uint32_t seed) {   // u, v in 0..1: repeats every 1
    double x = u * P, y = v * P;
    int ix = (int)std::floor(x), iy = (int)std::floor(y);
    double fx = x - ix, fy = y - iy;
    fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
    double a = lattice(ix, iy, P, seed), b = lattice(ix + 1, iy, P, seed), c = lattice(ix, iy + 1, P, seed), d = lattice(ix + 1, iy + 1, P, seed);
    return (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fy;
}
double fbm(double u, double v, int P, int oct, uint32_t seed) {
    double s = 0, amp = 0.5, tot = 0;
    for (int o = 0; o < oct; o++) { s += amp * vnoise(u, v, P << o, seed + o * 101); tot += amp; amp *= 0.5; }
    return s / tot;
}
double sstep(double a, double b, double x) { double t = std::clamp((x - a) / (b - a), 0.0, 1.0); return t * t * (3 - 2 * t); }
struct Px { float r, g, b; };
}

std::vector<float> heights(const Picture& p, bool isHeight, int n) {
    std::vector<float> h((size_t)n * n, 0.75f);
    if (p.w <= 0 || p.h <= 0 || (int)p.rgba.size() < p.w * p.h * 4) return h;
    for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) {
        const unsigned char* c = &p.rgba[((size_t)(y * p.h / n) * p.w + x * p.w / n) * 4];
        h[y * n + x] = isHeight ? c[0] / 255.f : (0.299f * c[0] + 0.587f * c[1] + 0.114f * c[2]) / 255.f;
    }
    if (!isHeight) {   // brightness: blurred a little (noise in a photo isn't shape), then stretched between its 1st and 99th hundredths
        std::vector<float> b(h.size());
        for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) {
            float s = 0;
            for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) s += h[((y + dy + n) % n) * n + (x + dx + n) % n];
            b[y * n + x] = s / 9;
        }
        std::vector<float> sorted = b;
        std::sort(sorted.begin(), sorted.end());
        float lo = sorted[sorted.size() / 100], hi = sorted[sorted.size() * 99 / 100];
        for (size_t i = 0; i < b.size(); i++) h[i] = std::clamp((b[i] - lo) / std::max(hi - lo, 1e-4f), 0.f, 1.f);
    }
    return h;
}

Result bake(const Picture& pic, const std::vector<float>& picHeights, double picRelief, int baseR, int baseG, int baseB, int kind,
            double wear, const std::string& seedText, float brighten) {
    const int wq = (int)std::lround(std::clamp(wear, 0.0, 1.0) * 20);
    double w = wq / 20.0;
    const int N = 512;
    uint32_t seed = 2166136261u;
    for (char ch : seedText) seed = (seed ^ (unsigned char)ch) * 16777619u;
    std::vector<Px> px(N * N);
    // (0.10.13) the surface's height alongside, in shares of the tile's width: the picture's own relief, then rust
    // scale standing up, pits and cracks sunk in, scratches cut a little in
    std::vector<float> hg(N * N, 0.f);
    if ((int)picHeights.size() == N * N)
        for (int i = 0; i < N * N; i++) hg[i] = (float)(picHeights[i] * picRelief);
    // the clean surface: its colour, or its own picture (resampled to the tile) tinted by the colour
    for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
        Px p{(float)baseR, (float)baseG, (float)baseB};
        if (pic.w > 0 && pic.h > 0 && (int)pic.rgba.size() >= pic.w * pic.h * 4) {
            const unsigned char* c = &pic.rgba[((size_t)(y * pic.h / N) * pic.w + x * pic.w / N) * 4];
            p = {c[0] * baseR / 255.f, c[1] * baseG / 255.f, c[2] * baseB / 255.f};
        }
        px[y * N + x] = p;
    }
    auto mix = [](Px& p, Px q, double t) { t = std::clamp(t, 0.0, 1.0); p.r += (float)((q.r - p.r) * t); p.g += (float)((q.g - p.g) * t); p.b += (float)((q.b - p.b) * t); };
    auto lum = [](const Px& p) { return 0.3 * p.r + 0.59 * p.g + 0.11 * p.b; };
    for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
        double u = (x + 0.5) / N, v = (y + 0.5) / N;
        double b = fbm(u, v, 4, 4, seed), f = fbm(u, v, 32, 3, seed + 7), g = fbm(u, v, 6, 3, seed + 13);
        Px& p = px[y * N + x];
        // grime: dark smudges in patches, more of them the dirtier it is
        double grime = w * (0.14 + 0.5 * sstep(0.45, 0.8, g));
        mix(p, {38, 30, 22}, grime);
        if (kind == 0) {   // rust: a brown cast over it all, then blotches growing until they cover it
            mix(p, {92, 60, 38}, 0.35 * w);
            double t = 1 - 1.1 * w;
            double cover = sstep(t, t + 0.22, b * 0.72 + f * 0.28);
            Px rust{(float)(58 + 52 * f), (float)(38 + 28 * f), (float)(24 + 12 * f)};   // dull brown scale
            double o = fbm(u, v, 12, 3, seed + 29);
            if (o > 0.6) mix(rust, {150, 68, 32}, (o - 0.6) * 2.6);   // fresh orange, in patches
            mix(p, rust, cover * 0.93);
            hg[y * N + x] += (float)(0.0016 * cover * (0.4 + 0.6 * fbm(u, v, 48, 2, seed + 31)));   // scale, flaking
        } else if (kind == 1) {   // copper, brass, bronze: darkened, with green where water sat
            mix(p, {86, 56, 36}, 0.45 * w);
            double t = 1 - 0.9 * w;
            double green = sstep(t, t + 0.2, (1 - b) * 0.7 + f * 0.3);
            mix(p, {78, 146, 118}, green * 0.85);
            hg[y * N + x] += (float)(0.0005 * green);
        } else if (kind == 2) {   // aluminum, titanium: dulled, a chalky white bloom in spots
            mix(p, {150, 150, 146}, 0.3 * w);
            if (f > 1 - 0.22 * w) { mix(p, {214, 212, 204}, (f - (1 - 0.22 * w)) * 5); hg[y * N + x] += (float)(0.0004 * std::min(1.0, (f - (1 - 0.22 * w)) * 5)); }
        } else if (kind == 3) {   // wood: darkened and dried
            mix(p, {50, 34, 22}, 0.25 * w * b);
        } else if (kind == 4) {   // plastics: faded by the sun
            mix(p, {128, 126, 120}, 0.2 * w * b);
        }
    }
    Rng rng{(uint64_t)seed * 2654435761ull + 12345};
    auto idx = [&](double x, double y) { int ix = ((int)std::floor(x) % N + N) % N, iy = ((int)std::floor(y) % N + N) % N; return iy * N + ix; };
    auto at = [&](double x, double y) -> Px& { return px[idx(x, y)]; };
    // pits: dark holes, with a rust ring on steel
    int pits = (int)(w * (kind <= 2 ? 420 : kind == 5 ? 30 : 260));
    for (int k = 0; k < pits; k++) {
        double cx = rng.next() * N, cy = rng.next() * N, r = 0.7 + std::pow(rng.next(), 2.2) * (kind <= 2 ? 4.0 : 2.6);
        Px hole = kind == 0 ? Px{40, 22, 14} : kind == 1 ? Px{48, 70, 56} : kind == 2 ? Px{90, 90, 88} : Px{0, 0, 0};
        int R = (int)std::ceil(r * 2.2);
        for (int dy = -R; dy <= R; dy++) for (int dx = -R; dx <= R; dx++) {
            double d = std::hypot(dx, dy);
            Px& p = at(cx + dx, cy + dy);
            if (kind == 0 && d < r * 2.1) mix(p, {150, 70, 32}, 0.45 * (1 - sstep(r, r * 2.1, d)));
            double prof = kind >= 3 ? 1 - sstep(r * 0.6, r, d) : 1 - sstep(r * 0.55, r, d);
            if (kind >= 3) { Px dark{p.r * 0.35f, p.g * 0.35f, p.b * 0.35f}; mix(p, dark, prof); }
            else mix(p, hole, 0.9 * prof);
            hg[idx(cx + dx, cy + dy)] -= (float)(0.0028 * prof * std::min(1.0, r / 2.0));
        }
    }
    // a line drawn soft-edged, wrapping round the tile
    auto stroke = [&](double x0, double y0, double x1, double y1, double width, auto colourOf, double strength, double dig) {
        double L = std::hypot(x1 - x0, y1 - y0);
        int n = std::max(2, (int)(L * 2));
        for (int i = 0; i <= n; i++) {
            double t = (double)i / n, x = x0 + (x1 - x0) * t, y = y0 + (y1 - y0) * t;
            double fade = std::sin(3.14159265 * t);   // tapering at both ends
            int R = (int)std::ceil(width);
            for (int dy = -R; dy <= R; dy++) for (int dx = -R; dx <= R; dx++) {
                double d = std::hypot(dx + (x - std::floor(x)) - 0.5, dy + (y - std::floor(y)) - 0.5);
                double a = (1 - sstep(width * 0.4, width, d)) * strength * (0.4 + 0.6 * fade) / (n / L * 1.2 + 1);
                if (a <= 0) continue;
                Px& p = at(x + dx, y + dy);
                mix(p, colourOf(p), a);
                hg[idx(x + dx, y + dy)] -= (float)(dig * std::min(a, 1.0));
            }
        }
    };
    // scratches: through to bright bare metal; lighter on wood; whitish on plastic
    int scr = (int)(w * (kind == 3 ? 260 : kind == 4 ? 200 : kind == 5 ? 60 : 170));
    for (int k = 0; k < scr; k++) {
        double x = rng.next() * N, y = rng.next() * N;
        double ang = kind == 3 ? (rng.next() - 0.5) * 1.2 : rng.next() * 3.14159265;
        if (rng.next() < 0.35) ang = (rng.next() - 0.5) * 0.5;   // many run along the gun, as hands and holsters rub
        double L = 5 + std::pow(rng.next(), 2.2) * (kind == 3 ? 110 : 70), s = 0.3 + 0.55 * rng.next();
        auto col = [&](const Px& p) -> Px {
            if (kind == 0 || kind == 2) return {168, 176, 186};          // bare steel, a little blue
            if (kind == 1) return {226, 152, 92};                         // bright copper
            if (kind == 3) return {std::min(255.f, p.r * 1.5f + 28), std::min(255.f, p.g * 1.5f + 22), std::min(255.f, p.b * 1.4f + 14)};
            double l = lum(p);
            return {(float)std::min(255.0, l + 90), (float)std::min(255.0, l + 90), (float)std::min(255.0, l + 92)};
        };
        stroke(x, y, x + std::cos(ang) * L, y + std::sin(ang) * L, rng.next() < 0.15 ? 1.6 : 0.95, col, s, 0.0012);
    }
    // cracks: wood splits along its grain, plastic crazes in any direction, with branches
    if ((kind == 3 || kind == 4) && w > 0.25) {
        int cracks = (int)((w - 0.25) * (kind == 3 ? 14 : 9));
        for (int k = 0; k < cracks; k++) {
            double x = rng.next() * N, y = rng.next() * N;
            double ang = kind == 3 ? (rng.next() - 0.5) * 0.25 : rng.next() * 6.2831853;
            int segs = 6 + (int)(rng.next() * 14);
            for (int sg = 0; sg < segs; sg++) {
                double L = 6 + rng.next() * 14;
                double nx = x + std::cos(ang) * L, ny = y + std::sin(ang) * L;
                auto dark = [](const Px& p) -> Px { return {p.r * 0.22f, p.g * 0.2f, p.b * 0.18f}; };
                stroke(x, y, nx, ny, 1.25 - 0.5 * sg / segs, dark, 1.0, 0.004);
                if (kind == 4 && rng.next() < 0.18) {   // a branch
                    double ba = ang + (rng.next() < 0.5 ? 1 : -1) * (0.6 + rng.next() * 0.6), bl = 8 + rng.next() * 18;
                    stroke(nx, ny, nx + std::cos(ba) * bl, ny + std::sin(ba) * bl, 0.8, dark, 0.8, 0.003);
                }
                x = nx; y = ny;
                ang += (rng.next() - 0.5) * (kind == 3 ? 0.35 : 0.9);
            }
        }
    }
    Result R;
    R.n = N;
    R.rgba.resize((size_t)N * N * 4);
    for (int i = 0; i < N * N; i++) {
        R.rgba[i * 4] = (unsigned char)std::clamp(px[i].r * brighten, 0.f, 255.f);
        R.rgba[i * 4 + 1] = (unsigned char)std::clamp(px[i].g * brighten, 0.f, 255.f);
        R.rgba[i * 4 + 2] = (unsigned char)std::clamp(px[i].b * brighten, 0.f, 255.f);
        R.rgba[i * 4 + 3] = 255;
    }
    // the height: stretched to 0..1, its range the relief
    float lo = *std::min_element(hg.begin(), hg.end()), hi = *std::max_element(hg.begin(), hg.end());
    float rng01 = std::max(hi - lo, 1e-5f);
    for (auto& v : hg) v = (v - lo) / rng01;
    R.height = std::move(hg);
    R.relief = rng01;
    return R;
}

}  // namespace wearbake
