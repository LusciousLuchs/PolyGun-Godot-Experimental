// Gunsmith3D - the player's own textures (see usertex.hpp).
#include "app/usertex.hpp"
#include "wearbake.hpp"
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
static wearbake::Picture toPicture(Image& img) {   // (RGBA8 already)
    wearbake::Picture p;
    if (!img.data) return p;
    ImageFormat(&img, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    p.w = img.width; p.h = img.height;
    p.rgba.assign((const unsigned char*)img.data, (const unsigned char*)img.data + (size_t)img.width * img.height * 4);
    return p;
}
static std::vector<float> pictureHeights(const std::string& file, int n) {
    Image img{};
    bool own = false;
    if (file.rfind("builtin:", 0) == 0)
        for (auto& b : BUILTIN_TEX) if (file.substr(8) == b.id && b.hdata) { img = LoadImageFromMemory(".png", b.hdata, b.hsize); own = img.data != nullptr; }
    if (!img.data) img = loadTexImage(file);
    if (!img.data) return std::vector<float>((size_t)n * n, 0.75f);
    wearbake::Picture p = toPicture(img);
    UnloadImage(img);
    return wearbake::heights(p, own, n);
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
const Color WEAR_TINT{230, 230, 230, 255};
Texture2D wornTexture(const std::string& picture, Color base, int kind, double wear, const std::string& seedText) {
    int wq = (int)std::lround(std::clamp(wear, 0.0, 1.0) * 20);
    std::ostringstream key;
    key << "\x01wear|" << picture << '|' << (int)base.r << ',' << (int)base.g << ',' << (int)base.b << '|' << kind << '|' << wq << '|' << seedText;
    auto it = CACHE.find(key.str());
    if (it != CACHE.end()) return it->second;
    std::vector<float> ph;
    double picRelief = 0;
    wearbake::Picture pic;
    if (!picture.empty()) {
        picRelief = builtinRelief(picture);
        ph = pictureHeights(picture, 512);
        Image im = loadTexImage(picture);
        pic = toPicture(im);
        if (im.data) UnloadImage(im);
    }
    wearbake::Result R = wearbake::bake(pic, ph, picRelief, base.r, base.g, base.b, kind, wear, seedText, 255.f / WEAR_TINT.r);
    const int N = R.n;
    Image img = GenImageColor(N, N, WHITE);
    std::copy(R.rgba.begin(), R.rgba.end(), (unsigned char*)img.data);
    if (std::getenv("GUNSMITH_WEARPNG")) ExportImage(img, (std::string("wear_") + std::to_string(kind) + "_" + std::to_string(wq) + ".png").c_str());
    Texture2D t = LoadTextureFromImage(img);
    UnloadImage(img);
    GenTextureMipmaps(&t);
    SetTextureFilter(t, TEXTURE_FILTER_TRILINEAR);
    SetTextureWrap(t, TEXTURE_WRAP_REPEAT);
    CACHE[key.str()] = t;
    {
        HeightTex H;
        H.tex = heightToTexture(R.height, N);
        H.relief = R.relief;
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
