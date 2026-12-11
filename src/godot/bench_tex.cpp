// PolyGun on Godot: finishes on the parts (app/usertex.cpp and render.cpp's drawPartMesh): the game's built-in finish
// pictures and the player's own (the user folder's Textures), tinted by the part's colour; rust and grime baked by
// core wearbake; each finish's height picture as Godot's parallax depth and a normal map made from it, so the relief
// catches the light as in the raylib game's lit shader.
#include "bench.hpp"
#include "common.hpp"

#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/classes/image_texture.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>

#include "wearbake.hpp"

#include <algorithm>
#include <cstdlib>
#include <cmath>
#include <map>

#include "../app/builtin_textures.inc"

using namespace godot;

namespace polygun {

namespace {
const BuiltinTex* builtinOf(const std::string& file) {
    if (file.rfind("builtin:", 0) != 0) return nullptr;
    for (auto& b : BUILTIN_TEX) if (file.substr(8) == b.id) return &b;
    return nullptr;
}
Ref<Image> decode(const unsigned char* data, int size) {
    Ref<Image> img;
    img.instantiate();
    PackedByteArray buf;
    buf.resize(size);
    std::copy(data, data + size, buf.ptrw());
    bool png = size > 4 && data[0] == 0x89 && data[1] == 'P';
    Error e = png ? img->load_png_from_buffer(buf) : img->load_jpg_from_buffer(buf);
    if (e != OK) return Ref<Image>();
    return img;
}
// the user folder's Textures (app/paths.cpp: Documents/OAB Foundry/Gunsmith/User/Textures)
String texturesDir() {
    return OS::get_singleton()->get_system_dir(OS::SYSTEM_DIR_DOCUMENTS).path_join("OAB Foundry/Gunsmith/User/Textures");
}
// a picture as RGBA8, at most 2048 across (missing: a loud magenta check, as the game)
Ref<Image> loadPicture(const std::string& file) {
    Ref<Image> img;
    if (const BuiltinTex* b = builtinOf(file)) img = decode(b->data, b->size);
    else if (!file.empty()) {
        img.instantiate();
        if (img->load(texturesDir().path_join(gstr(file))) != OK) img = Ref<Image>();
    }
    if (img.is_null() || img->is_empty()) {
        img = Image::create_empty(64, 64, false, Image::FORMAT_RGBA8);
        for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++)
            img->set_pixel(x, y, ((x / 8 + y / 8) & 1) ? Color(220 / 255.f, 60 / 255.f, 200 / 255.f) : Color(30 / 255.f, 30 / 255.f, 30 / 255.f));
    }
    int big = std::max(img->get_width(), img->get_height());
    if (big > 2048) img->resize(img->get_width() * 2048 / big, img->get_height() * 2048 / big);
    img->convert(Image::FORMAT_RGBA8);
    return img;
}
wearbake::Picture toPicture(const Ref<Image>& img) {
    wearbake::Picture p;
    if (img.is_null()) return p;
    p.w = img->get_width(); p.h = img->get_height();
    PackedByteArray d = img->get_data();
    p.rgba.assign(d.ptr(), d.ptr() + d.size());
    return p;
}
double reliefOf(const std::string& file) {
    if (const BuiltinTex* b = builtinOf(file)) return b->relief;
    return 0.0015;   // (a picture of the player's own: a gentle relief from its brightness)
}
std::vector<float> heightsOf(const std::string& file, int n) {
    if (const BuiltinTex* b = builtinOf(file); b && b->hdata) {
        Ref<Image> h = decode(b->hdata, b->hsize);
        if (h.is_valid()) { h->convert(Image::FORMAT_RGBA8); return wearbake::heights(toPicture(h), true, n); }
    }
    return wearbake::heights(toPicture(loadPicture(file)), false, n);
}
Ref<ImageTexture> textureOf(const Ref<Image>& img) {
    img->generate_mipmaps();
    return ImageTexture::create_from_image(img);
}
// heights (0..1, n across) as Godot's height map (white high) and a normal map from their slopes, depth `relief` in
// shares of the picture's width
void heightMaps(const std::vector<float>& h, int n, double relief, Ref<ImageTexture>& height, Ref<ImageTexture>& normal) {
    PackedByteArray hb, nb;
    hb.resize((int64_t)n * n * 4);
    nb.resize((int64_t)n * n * 4);
    uint8_t *hp = hb.ptrw(), *np = nb.ptrw();
    auto H = [&](int x, int y) { return h[((y + n) % n) * n + (x + n) % n]; };
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
            uint8_t v = (uint8_t)std::clamp(H(x, y) * 255.f + 0.5f, 0.f, 255.f);
            uint8_t* q = hp + ((size_t)y * n + x) * 4;
            q[0] = q[1] = q[2] = v; q[3] = 255;
            // slopes in height per picture width: (h difference) x relief / (2 texels / n)
            double du = (H(x + 1, y) - H(x - 1, y)) * relief * n / 2, dv = (H(x, y + 1) - H(x, y - 1)) * relief * n / 2;
            double l = std::sqrt(du * du + dv * dv + 1);
            uint8_t* o = np + ((size_t)y * n + x) * 4;
            o[0] = (uint8_t)std::clamp((-du / l * 0.5 + 0.5) * 255, 0.0, 255.0);
            o[1] = (uint8_t)std::clamp((-dv / l * 0.5 + 0.5) * 255, 0.0, 255.0);
            o[2] = (uint8_t)std::clamp((1 / l * 0.5 + 0.5) * 255, 0.0, 255.0);
            o[3] = 255;
        }
    height = textureOf(Image::create_from_data(n, n, false, Image::FORMAT_RGBA8, hb));
    normal = textureOf(Image::create_from_data(n, n, false, Image::FORMAT_RGBA8, nb));
}
}  // namespace

// (screenshots, as the raylib game's main.cpp) GUNSMITH_SHADE, GUNSMITH_WEAR, GUNSMITH_MATS "id=material[:finish],...",
// GUNSMITH_TEXANGLE, GUNSMITH_NOPARALLAX, GUNSMITH_ROUNDEDGES, GUNSMITH_COUNTER "id,id"
void PolyGunBench::screenshotTweaks(Design& d) {
    auto env = [](const char* k) { return std::getenv(k); };
    if (const char* e = env("GUNSMITH_SHADE")) for (auto& b : d.bodies) b.shade = std::atof(e);
    if (const char* e = env("GUNSMITH_WEAR")) for (auto& b : d.bodies) b.wear = std::atof(e);
    if (const char* e = env("GUNSMITH_MATS")) {
        std::string s = e;
        size_t p = 0;
        while (p < s.size()) {
            size_t q = s.find(',', p);
            if (q == std::string::npos) q = s.size();
            std::string kv = s.substr(p, q - p);
            size_t eq = kv.find('=');
            if (eq != std::string::npos)
                for (auto& b : d.bodies)
                    if (b.id == kv.substr(0, eq)) {
                        std::string m = kv.substr(eq + 1), t;
                        size_t c = m.find(':');
                        if (c != std::string::npos) { t = m.substr(c + 1); m = m.substr(0, c); }
                        b.material = m; b.color = materialOf(m).color;
                        if (!t.empty()) { b.texture = "builtin:" + t; b.texScale = 100; if (const BuiltinTex* bt = builtinOf(b.texture)) b.texScale = bt->scale; }
                    }
            p = q + 1;
        }
    }
    if (const char* e = env("GUNSMITH_TEXANGLE")) for (auto& b : d.bodies) b.texAngle = std::atof(e);
    if (env("GUNSMITH_NOPARALLAX")) parallax = false;
    if (const char* e = env("GUNSMITH_ROUNDEDGES")) for (auto& b : d.bodies) if (!b.round) b.smooth = std::atof(e);
    if (const char* c = env("GUNSMITH_COUNTER")) {
        std::string ids = c, id;
        for (size_t i = 0; i <= ids.size(); i++) {
            if (i < ids.size() && ids[i] != ',') { id += ids[i]; continue; }
            int bi = d.bodyIndex(id);
            if (bi >= 0) d.bodies[bi].counter = true;
            id.clear();
        }
    }
}

// a part's finish: its picture (or worn surface), height and normal maps; cached by what makes them
const PolyGunBench::Finish& PolyGunBench::finishOf(const BodyDef& b) {
    bool worn = b.wear > 0.001;
    std::string key = b.texture;
    Color base = hexColor(b.color, Color(0.56f, 0.6f, 0.7f));
    int br = (int)std::lround(base.r * 255), bg = (int)std::lround(base.g * 255), bb = (int)std::lround(base.b * 255);
    int kind = wearKind(b.material);
    if (worn) key = "\x01wear|" + b.texture + "|" + std::to_string(br) + "," + std::to_string(bg) + "," + std::to_string(bb) + "|" +
                    std::to_string(kind) + "|" + std::to_string((int)std::lround(std::clamp(b.wear, 0.0, 1.0) * 20)) + "|" + b.id;
    auto it = finishes.find(key);
    if (it != finishes.end()) return it->second;
    Finish F;
    const int N = 512;
    if (worn) {
        std::vector<float> ph;
        double picRelief = 0;
        wearbake::Picture pic;
        if (!b.texture.empty()) { picRelief = reliefOf(b.texture); ph = heightsOf(b.texture, N); pic = toPicture(loadPicture(b.texture)); }
        wearbake::Result R = wearbake::bake(pic, ph, picRelief, br, bg, bb, kind, b.wear, b.id, 1.f);
        PackedByteArray d;
        d.resize((int64_t)R.rgba.size());
        std::copy(R.rgba.begin(), R.rgba.end(), d.ptrw());
        F.albedo = textureOf(Image::create_from_data(R.n, R.n, false, Image::FORMAT_RGBA8, d));
        F.relief = R.relief;
        heightMaps(R.height, R.n, R.relief, F.height, F.normal);
        F.baked = true;
    } else {
        F.albedo = textureOf(loadPicture(b.texture));
        int n = N;
        if (!builtinOf(b.texture)) n = std::clamp(std::max(F.albedo->get_width(), F.albedo->get_height()), 64, 1024);
        F.relief = reliefOf(b.texture);
        heightMaps(heightsOf(b.texture, n), n, F.relief, F.height, F.normal);
    }
    return finishes[key] = F;
}

void PolyGunBench::applyFinish(Ref<StandardMaterial3D>& m, const BodyDef& b) {
    if (b.wear <= 0.001 && b.texture.empty()) return;
    const Finish& F = finishOf(b);
    m->set_texture(BaseMaterial3D::TEXTURE_ALBEDO, F.albedo);
    if (F.baked) { Color a = m->get_albedo(); m->set_albedo(Color(1, 1, 1, a.a)); }   // (its colour is baked in)
    m->set_texture_filter(BaseMaterial3D::TEXTURE_FILTER_LINEAR_WITH_MIPMAPS_ANISOTROPIC);
    if (b.bump > 0.001 && bumpy) {   // the relief (Relief in the Look tab: 0.5 = as the finish is made)
        double k = b.bump / 0.5;
        m->set_feature(BaseMaterial3D::FEATURE_NORMAL_MAPPING, true);
        m->set_texture(BaseMaterial3D::TEXTURE_NORMAL, F.normal);
        m->set_normal_scale((float)std::min(4.0, k));
        if (parallax) {
            m->set_feature(BaseMaterial3D::FEATURE_HEIGHT_MAPPING, true);
            m->set_texture(BaseMaterial3D::TEXTURE_HEIGHTMAP, F.height);
            m->set_heightmap_deep_parallax(true);
            m->set_heightmap_scale((float)(F.relief * k * 100));   // (Godot's scale is a hundredth of the picture's width)
            m->set_heightmap_deep_parallax_min_layers(8);
            m->set_heightmap_deep_parallax_max_layers(24);
        }
    }
}

}  // namespace polygun
