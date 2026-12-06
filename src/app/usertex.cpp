// Gunsmith3D - the player's own textures (see usertex.hpp).
#include "app/usertex.hpp"
#include "app/app.hpp"
#include "app/paths.hpp"
#include "map.hpp"
#include <algorithm>
#include <sstream>
#include <fstream>
#include <cctype>
#include <filesystem>
#include <map>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <vector>

namespace fs = std::filesystem;

#include "app/builtin_textures.inc"

static std::vector<std::string> FILES;
static std::map<std::string, Texture2D> CACHE;

bool isImageFile(const std::string& path) {
    std::string e = fs::path(path).extension().string();
    std::transform(e.begin(), e.end(), e.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    return e == ".png" || e == ".jpg" || e == ".jpeg" || e == ".bmp" || e == ".tga" || e == ".qoi";
}

void scanUserTextures() {
    FILES.clear();
    std::error_code ec;
    if (fs::is_directory(TEXTURES_DIR, ec))
        for (auto& e : fs::directory_iterator(TEXTURES_DIR, ec))
            if (e.is_regular_file(ec) && isImageFile(e.path().string())) FILES.push_back(e.path().filename().string());
    std::sort(FILES.begin(), FILES.end());
    for (auto& f : FILES) gmap::materialIndex("user:" + f);  // so map blocks can use them too
}
const std::vector<std::string>& userTextureFiles() { return FILES; }
const std::vector<BuiltinTexture>& builtinTextures() {
    static std::vector<BuiltinTexture> list;
    if (list.empty()) for (auto& b : BUILTIN_TEX) list.push_back({std::string("builtin:") + b.id, b.name, b.scale, b.group});
    return list;
}
std::string textureName(const std::string& file) {
    for (auto& b : builtinTextures()) if (b.file == file) return b.name;
    return file;
}

static Image loadTexImage(const std::string& file) {   // RGBA8, at most 2048 across
    Image img{};
    if (file.rfind("builtin:", 0) == 0) {   // one of the game's own, from inside the game
        for (auto& b : BUILTIN_TEX) if (file.substr(8) == b.id) img = LoadImageFromMemory(".jpg", b.data, b.size);
    } else img = LoadImage((fs::path(TEXTURES_DIR) / file).string().c_str());
    if (!img.data) img = GenImageChecked(64, 64, 8, 8, Color{220, 60, 200, 255}, Color{30, 30, 30, 255});  // missing: loud on purpose
    int big = std::max(img.width, img.height);
    if (big > 2048) ImageResize(&img, img.width * 2048 / big, img.height * 2048 / big);  // plenty, and kind to the graphics card
    ImageFormat(&img, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    return img;
}
Texture2D userTexture(const std::string& file) {
    auto it = CACHE.find(file);
    if (it != CACHE.end()) return it->second;
    Image img = loadTexImage(file);
    Texture2D t = LoadTextureFromImage(img);
    UnloadImage(img);
    GenTextureMipmaps(&t);
    SetTextureFilter(t, TEXTURE_FILTER_TRILINEAR);
    SetTextureWrap(t, TEXTURE_WRAP_REPEAT);
    CACHE[file] = t;
    return t;
}

// ---------------------------------------------------------------- heights (0.10.13)
static std::map<std::string, HeightTex> HCACHE;
static double builtinRelief(const std::string& file) {
    if (file.rfind("builtin:", 0) == 0) for (auto& b : BUILTIN_TEX) if (file.substr(8) == b.id) return b.relief;
    return 0.0015;   // (a picture of the player's own: a gentle relief from its brightness)
}
// 0..1 heights for a picture, `n` across (resampled): its own height picture if it has one, else its brightness,
// softened and stretched to fill 0..1
static std::vector<float> pictureHeights(const std::string& file, int n) {
    std::vector<float> h(n * n, 0.75f);
    Image img{};
    bool own = false;
    if (file.rfind("builtin:", 0) == 0)
        for (auto& b : BUILTIN_TEX) if (file.substr(8) == b.id && b.hdata) { img = LoadImageFromMemory(".png", b.hdata, b.hsize); own = img.data != nullptr; }
    if (!img.data) img = loadTexImage(file);
    if (!img.data) return h;
    ImageFormat(&img, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    const Color* pd = (const Color*)img.data;
    for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) {
        const Color& c = pd[(y * img.height / n) * img.width + x * img.width / n];
        h[y * n + x] = own ? c.r / 255.f : (0.299f * c.r + 0.587f * c.g + 0.114f * c.b) / 255.f;
    }
    UnloadImage(img);
    if (!own) {   // brightness: blurred a little (noise in a photo isn't shape), then stretched between its 1st and 99th hundredths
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
static Texture2D heightToTexture(const std::vector<float>& h, int n) {
    Image img = GenImageColor(n, n, WHITE);
    Color* out = (Color*)img.data;
    for (int i = 0; i < n * n; i++) { unsigned char v = (unsigned char)std::clamp(h[i] * 255.f + 0.5f, 0.f, 255.f); out[i] = Color{v, v, v, 255}; }
    Texture2D t = LoadTextureFromImage(img);
    UnloadImage(img);
    GenTextureMipmaps(&t);
    SetTextureFilter(t, TEXTURE_FILTER_TRILINEAR);
    SetTextureWrap(t, TEXTURE_WRAP_REPEAT);
    return t;
}
HeightTex heightTexture(const std::string& picture) {
    auto it = HCACHE.find(picture);
    if (it != HCACHE.end()) return it->second;
    int n = 512;
    if (picture.rfind("builtin:", 0) != 0) {   // the player's own: as wide as the picture, at most 1024
        Image probe = LoadImage((fs::path(TEXTURES_DIR) / picture).string().c_str());
        if (probe.data) { n = std::clamp(std::max(probe.width, probe.height), 64, 1024); UnloadImage(probe); }
    }
    HeightTex H;
    H.tex = heightToTexture(pictureHeights(picture, n), n);
    H.relief = (float)builtinRelief(picture);
    H.texel = 1.f / n;
    HCACHE[picture] = H;
    return H;
}

std::string importTexture(const std::string& path) {
    if (!isImageFile(path)) return "";
    std::error_code ec;
    fs::create_directories(TEXTURES_DIR, ec);
    fs::path src(path), dst = fs::path(TEXTURES_DIR) / src.filename();
    if (fs::exists(dst, ec) && fs::equivalent(src, dst, ec)) return dst.filename().string();  // already in the folder
    for (int k = 2; fs::exists(dst, ec); k++)  // never overwrite: "rust (2).png"
        dst = fs::path(TEXTURES_DIR) / (src.stem().string() + " (" + std::to_string(k) + ")" + src.extension().string());
    fs::copy_file(src, dst, ec);
    if (ec) return "";
    scanUserTextures();
    return dst.filename().string();
}

void handleDroppedFiles() {
    if (!IsFileDropped()) return;
    FilePathList list = LoadDroppedFiles();
    int added = 0, carts = 0;
    std::string last, lastCart;
    for (unsigned i = 0; i < list.count; i++) {
        std::string p = list.paths[i], ext = p.size() > 5 ? p.substr(p.size() - 5) : "";
        for (auto& ch : ext) ch = (char)std::tolower((unsigned char)ch);
        if (ext == ".json" || (p.size() > 4 && p.substr(p.size() - 4) == ".txt")) {   // a cartridge (file or share code): into my cartridges
            std::ifstream in(p); std::stringstream ss; ss << in.rdbuf();
            Cartridge c;
            if (cartridgeFromText(ss.str(), c)) {
                bool found = false;
                for (auto& u : A.userCarts) if (u.name == c.name) { u = c; found = true; }
                if (!found) A.userCarts.push_back(c);
                carts++; lastCart = c.name;
            }
            continue;
        }
        std::string n = importTexture(list.paths[i]);
        if (!n.empty()) { added++; last = n; }
    }
    UnloadDroppedFiles(list);
    if (carts) {
        saveUserCartridges(A.userCarts);
        toast(carts == 1 ? "Added the cartridge " + lastCart + " to your cartridges." : "Added " + std::to_string(carts) + " cartridges to your cartridges.");
        return;
    }
    if (added == 1) toast("Added the texture " + last + ". Pick it under Surface on a part, or on the map editor's Textures tab.");
    else if (added > 1) toast("Added " + std::to_string(added) + " textures.");
    else toast("Only pictures (.png, .jpg, .bmp, .tga) and cartridge files (.json) can be dropped here.");
}

// ---------------------------------------------------------------- rust and grime (0.9.30)
// A part's surface worn by the years, baked into a picture that repeats seamlessly: its colour (or its own picture) with
// grime, then by what it's made of: rust blotches and pits on steel, green on copper and its alloys, a dull white bloom
// on aluminum; scratches through to bare metal; scratches, dents, pits and cracks on wood and plastics. Drawn with
// WEAR_TINT as the colour (the part's colour is baked in), so a highlight can still brighten it.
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
const Color WEAR_TINT{230, 230, 230, 255};
Texture2D wornTexture(const std::string& picture, Color base, int kind, double wear, const std::string& seedText) {
    int wq = (int)std::lround(std::clamp(wear, 0.0, 1.0) * 20);
    std::ostringstream key;
    key << "\x01wear|" << picture << '|' << (int)base.r << ',' << (int)base.g << ',' << (int)base.b << '|' << kind << '|' << wq << '|' << seedText;
    auto it = CACHE.find(key.str());
    if (it != CACHE.end()) return it->second;
    double w = wq / 20.0;
    const int N = 512;
    uint32_t seed = 2166136261u;
    for (char ch : seedText) seed = (seed ^ (unsigned char)ch) * 16777619u;
    std::vector<Px> px(N * N);
    // (0.10.13) the surface's height alongside, in shares of the tile's width: the picture's own relief, then rust
    // scale standing up, pits and cracks sunk in, scratches cut a little in
    std::vector<float> hg(N * N, 0.f);
    double picRelief = 0;
    if (!picture.empty()) {
        picRelief = builtinRelief(picture);
        std::vector<float> ph = pictureHeights(picture, N);
        for (int i = 0; i < N * N; i++) hg[i] = (float)(ph[i] * picRelief);
    }
    {   // the clean surface: its colour, or its own picture (resampled to the tile) tinted by the colour
        Image pic{};
        if (!picture.empty()) pic = loadTexImage(picture);
        const Color* pd = pic.data ? (const Color*)pic.data : nullptr;
        for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
            Px p{(float)base.r, (float)base.g, (float)base.b};
            if (pd) {
                const Color& c = pd[(y * pic.height / N) * pic.width + x * pic.width / N];
                p = {c.r * base.r / 255.f, c.g * base.g / 255.f, c.b * base.b / 255.f};
            }
            px[y * N + x] = p;
        }
        if (pic.data) UnloadImage(pic);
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
    // to the picture, brighter by 255 / WEAR_TINT so the tint brings it back to its own colours
    Image img = GenImageColor(N, N, WHITE);
    Color* out = (Color*)img.data;
    const float k = 255.f / WEAR_TINT.r;
    for (int i = 0; i < N * N; i++)
        out[i] = Color{(unsigned char)std::clamp(px[i].r * k, 0.f, 255.f), (unsigned char)std::clamp(px[i].g * k, 0.f, 255.f),
                       (unsigned char)std::clamp(px[i].b * k, 0.f, 255.f), 255};
    if (std::getenv("GUNSMITH_WEARPNG")) ExportImage(img, (std::string("wear_") + std::to_string(kind) + "_" + std::to_string(wq) + ".png").c_str());
    Texture2D t = LoadTextureFromImage(img);
    UnloadImage(img);
    GenTextureMipmaps(&t);
    SetTextureFilter(t, TEXTURE_FILTER_TRILINEAR);
    SetTextureWrap(t, TEXTURE_WRAP_REPEAT);
    CACHE[key.str()] = t;
    {   // the height: stretched to 0..1, its range the relief
        float lo = *std::min_element(hg.begin(), hg.end()), hi = *std::max_element(hg.begin(), hg.end());
        float rng01 = std::max(hi - lo, 1e-5f);
        for (auto& v : hg) v = (v - lo) / rng01;
        HeightTex H;
        H.tex = heightToTexture(hg, N);
        H.relief = rng01;
        H.texel = 1.f / N;
        HCACHE[key.str()] = H;
    }
    return t;
}
HeightTex wornHeight(const std::string& picture, Color base, int kind, double wear, const std::string& seedText) {
    int wq = (int)std::lround(std::clamp(wear, 0.0, 1.0) * 20);
    std::ostringstream key;
    key << "\x01wear|" << picture << '|' << (int)base.r << ',' << (int)base.g << ',' << (int)base.b << '|' << kind << '|' << wq << '|' << seedText;
    auto it = HCACHE.find(key.str());
    if (it == HCACHE.end()) { wornTexture(picture, base, kind, wear, seedText); it = HCACHE.find(key.str()); }
    return it == HCACHE.end() ? HeightTex{} : it->second;
}
