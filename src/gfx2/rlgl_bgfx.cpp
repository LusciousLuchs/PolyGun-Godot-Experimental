// Gunsmith3D - the new graphics engine underneath the game: raylib's drawing layer (rlgl) rebuilt on bgfx, so every
// screen draws through Vulkan, Direct3D 12 or OpenGL without the game's code changing. raylib's own modules (shapes,
// textures, text, models) and rlImGui call these functions exactly as they called the OpenGL ones.
//
// How it maps (see CLAUDE.md, "Renderer switch"):
//  - OpenGL's state (bound program, texture units, viewport, depth/cull/blend switches) is kept here as OpenGL keeps
//    it, and every draw takes a copy of it into a bgfx draw.
//  - Each change of render target or viewport, and each clear, starts a new bgfx view; views run in order.
//  - The game draws into its own screen picture (`gScreen`); the window gets it at the end of the frame (present).
//  - Pictures are stored bottom row first on every backend, as OpenGL stores them: on Vulkan and Direct3D the clip
//    position is flipped (u_clipFix in the shaders) and depth taken from -1..1 to 0..1, so the game's matrices,
//    gl_FragCoord tricks and render-texture flips all work unchanged.
//  - The game's shaders (GLSL) are matched by a marker comment "@gfx2:<name>" to precompiled bgfx programs
//    (src/gfx2/shaders). Float and int uniforms are vec4s there.
#include <bgfx/bgfx.h>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#if defined(_WIN32)
#define GLFW_EXPOSE_NATIVE_WIN32
#else
#define GLFW_EXPOSE_NATIVE_X11
#endif
#include <GLFW/glfw3native.h>
#ifdef None
#undef None
#endif
#ifdef Bool
#undef Bool
#endif
#ifdef Status
#undef Status
#endif
#ifdef Success
#undef Success
#endif

#include "rlgl.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

#include "shaders/gen/vs_default_vk.h"
#include "shaders/gen/vs_default_gl.h"
#include "shaders/gen/vs_default_dx.h"
#include "shaders/gen/vs_lit_vk.h"
#include "shaders/gen/vs_lit_gl.h"
#include "shaders/gen/vs_lit_dx.h"
#include "shaders/gen/vs_pos_vk.h"
#include "shaders/gen/vs_pos_gl.h"
#include "shaders/gen/vs_pos_dx.h"
#include "shaders/gen/fs_default_vk.h"
#include "shaders/gen/fs_default_gl.h"
#include "shaders/gen/fs_default_dx.h"
#include "shaders/gen/fs_lit_vk.h"
#include "shaders/gen/fs_lit_gl.h"
#include "shaders/gen/fs_lit_dx.h"
#include "shaders/gen/fs_bg_vk.h"
#include "shaders/gen/fs_bg_gl.h"
#include "shaders/gen/fs_bg_dx.h"
#include "shaders/gen/fs_grid_vk.h"
#include "shaders/gen/fs_grid_gl.h"
#include "shaders/gen/fs_grid_dx.h"
#include "shaders/gen/fs_ssao_vk.h"
#include "shaders/gen/fs_ssao_gl.h"
#include "shaders/gen/fs_ssao_dx.h"
#include "shaders/gen/fs_blur_vk.h"
#include "shaders/gen/fs_blur_gl.h"
#include "shaders/gen/fs_blur_dx.h"
#include "shaders/gen/fs_round_vk.h"
#include "shaders/gen/fs_round_gl.h"
#include "shaders/gen/fs_round_dx.h"
#include "shaders/gen/fs_present_vk.h"
#include "shaders/gen/fs_present_gl.h"
#include "shaders/gen/fs_present_dx.h"

// the hooks the window code (raylib's GLFW platform, built with GUNSMITH_BGFX) calls
extern "C" {
void rlBgfxAttach(void* window, int msaa);
void rlBgfxSetVsync(int on);
void rlBgfxFrame(void);
void rlBgfxPrefer(int renderer);       // 0 automatic, 1 Vulkan, 2 Direct3D 12, 3 OpenGL (before InitWindow)
const char* rlBgfxRendererName(void);  // what's running
const char* rlBgfxCardName(void);
}

namespace {

void logf(const char* fmt, ...) {
    va_list a; va_start(a, fmt);
    std::fprintf(stderr, "GFX2: "); std::vfprintf(stderr, fmt, a); std::fprintf(stderr, "\n");
    va_end(a);
}

// ------------------------------------------------------------------ matrices (as raylib's rlgl)
Matrix ident() { Matrix m{}; m.m0 = m.m5 = m.m10 = m.m15 = 1; return m; }
Matrix mul(Matrix l, Matrix r) {
    Matrix o;
    o.m0 = l.m0*r.m0 + l.m1*r.m4 + l.m2*r.m8 + l.m3*r.m12;   o.m1 = l.m0*r.m1 + l.m1*r.m5 + l.m2*r.m9 + l.m3*r.m13;
    o.m2 = l.m0*r.m2 + l.m1*r.m6 + l.m2*r.m10 + l.m3*r.m14;  o.m3 = l.m0*r.m3 + l.m1*r.m7 + l.m2*r.m11 + l.m3*r.m15;
    o.m4 = l.m4*r.m0 + l.m5*r.m4 + l.m6*r.m8 + l.m7*r.m12;   o.m5 = l.m4*r.m1 + l.m5*r.m5 + l.m6*r.m9 + l.m7*r.m13;
    o.m6 = l.m4*r.m2 + l.m5*r.m6 + l.m6*r.m10 + l.m7*r.m14;  o.m7 = l.m4*r.m3 + l.m5*r.m7 + l.m6*r.m11 + l.m7*r.m15;
    o.m8 = l.m8*r.m0 + l.m9*r.m4 + l.m10*r.m8 + l.m11*r.m12; o.m9 = l.m8*r.m1 + l.m9*r.m5 + l.m10*r.m9 + l.m11*r.m13;
    o.m10 = l.m8*r.m2 + l.m9*r.m6 + l.m10*r.m10 + l.m11*r.m14; o.m11 = l.m8*r.m3 + l.m9*r.m7 + l.m10*r.m11 + l.m11*r.m15;
    o.m12 = l.m12*r.m0 + l.m13*r.m4 + l.m14*r.m8 + l.m15*r.m12; o.m13 = l.m12*r.m1 + l.m13*r.m5 + l.m14*r.m9 + l.m15*r.m13;
    o.m14 = l.m12*r.m2 + l.m13*r.m6 + l.m14*r.m10 + l.m15*r.m14; o.m15 = l.m12*r.m3 + l.m13*r.m7 + l.m14*r.m11 + l.m15*r.m15;
    return o;
}
Matrix transpose(Matrix m) {
    Matrix o;
    o.m0 = m.m0; o.m1 = m.m4; o.m2 = m.m8; o.m3 = m.m12; o.m4 = m.m1; o.m5 = m.m5; o.m6 = m.m9; o.m7 = m.m13;
    o.m8 = m.m2; o.m9 = m.m6; o.m10 = m.m10; o.m11 = m.m14; o.m12 = m.m3; o.m13 = m.m7; o.m14 = m.m11; o.m15 = m.m15;
    return o;
}
Matrix invert(Matrix m) {
    float a00 = m.m0, a01 = m.m1, a02 = m.m2, a03 = m.m3, a10 = m.m4, a11 = m.m5, a12 = m.m6, a13 = m.m7;
    float a20 = m.m8, a21 = m.m9, a22 = m.m10, a23 = m.m11, a30 = m.m12, a31 = m.m13, a32 = m.m14, a33 = m.m15;
    float b00 = a00*a11 - a01*a10, b01 = a00*a12 - a02*a10, b02 = a00*a13 - a03*a10, b03 = a01*a12 - a02*a11;
    float b04 = a01*a13 - a03*a11, b05 = a02*a13 - a03*a12, b06 = a20*a31 - a21*a30, b07 = a20*a32 - a22*a30;
    float b08 = a20*a33 - a23*a30, b09 = a21*a32 - a22*a31, b10 = a21*a33 - a23*a31, b11 = a22*a33 - a23*a32;
    float det = b00*b11 - b01*b10 + b02*b09 + b03*b08 - b04*b07 + b05*b06;
    float d = det != 0 ? 1.0f/det : 0.0f;
    Matrix o;
    o.m0 = (a11*b11 - a12*b10 + a13*b09)*d;  o.m1 = (-a01*b11 + a02*b10 - a03*b09)*d;
    o.m2 = (a31*b05 - a32*b04 + a33*b03)*d;  o.m3 = (-a21*b05 + a22*b04 - a23*b03)*d;
    o.m4 = (-a10*b11 + a12*b08 - a13*b07)*d; o.m5 = (a00*b11 - a02*b08 + a03*b07)*d;
    o.m6 = (-a30*b05 + a32*b02 - a33*b01)*d; o.m7 = (a20*b05 - a22*b02 + a23*b01)*d;
    o.m8 = (a10*b10 - a11*b08 + a13*b06)*d;  o.m9 = (-a00*b10 + a01*b08 - a03*b06)*d;
    o.m10 = (a30*b04 - a31*b02 + a33*b00)*d; o.m11 = (-a20*b04 + a21*b02 - a23*b00)*d;
    o.m12 = (-a10*b09 + a11*b07 - a12*b06)*d; o.m13 = (a00*b09 - a01*b07 + a02*b06)*d;
    o.m14 = (-a30*b03 + a31*b01 - a32*b00)*d; o.m15 = (a20*b03 - a21*b01 + a22*b00)*d;
    return o;
}
// column-major floats, as glUniformMatrix4fv(transpose false) takes them
void toFloats(const Matrix& m, float* f) {
    f[0] = m.m0; f[1] = m.m1; f[2] = m.m2; f[3] = m.m3; f[4] = m.m4; f[5] = m.m5; f[6] = m.m6; f[7] = m.m7;
    f[8] = m.m8; f[9] = m.m9; f[10] = m.m10; f[11] = m.m11; f[12] = m.m12; f[13] = m.m13; f[14] = m.m14; f[15] = m.m15;
}

// ------------------------------------------------------------------ resources
struct Tex {
    bool used = false;
    bgfx::TextureHandle h = BGFX_INVALID_HANDLE;
    int w = 0, hgt = 0, format = 0, mips = 1;
    bool depth = false, rt = false, writeOnly = false;
    bgfx::TextureFormat::Enum fmt = bgfx::TextureFormat::RGBA8;
    int minF = RL_TEXTURE_FILTER_NEAREST, magF = RL_TEXTURE_FILTER_NEAREST;
    int wrapS = RL_TEXTURE_WRAP_REPEAT, wrapT = RL_TEXTURE_WRAP_REPEAT;
    int aniso = 0;
    std::vector<uint8_t> rgba;   // level 0 as RGBA8 (for making mipmaps), when it came that way
};
struct Fbo {
    bool used = false;
    unsigned color = 0, depth = 0;
    bool dirty = true;
    bgfx::FrameBufferHandle h = BGFX_INVALID_HANDLE;
};
struct Vbo { bool used = false; std::vector<uint8_t> data; bool dynamic = false; uint32_t version = 1; };
struct Attr { bool on = false; unsigned vbo = 0; int comp = 0, type = RL_FLOAT; bool norm = false; int stride = 0, offset = 0; };
struct Vao {
    bool used = false;
    Attr a[8];
    unsigned ebo = 0;
    bgfx::VertexBufferHandle vb = BGFX_INVALID_HANDLE; uint64_t vbStamp = 0; int vbCount = 0;
    bgfx::IndexBufferHandle ib = BGFX_INVALID_HANDLE; uint64_t ibStamp = 0;
};
struct Uni {
    std::string name;
    bgfx::UniformHandle h = BGFX_INVALID_HANDLE;
    bgfx::UniformType::Enum type = bgfx::UniformType::Vec4;
    uint16_t num = 1;
    std::vector<float> val;   // vec4s or mat4s
    int unit = 0;             // a sampler: the texture unit it reads (as glUniform1i)
    int stage = 0;            // a sampler: its register in our shaders
};
struct Prog {
    bool used = false;
    std::string vsName, fsName;
    bgfx::ProgramHandle h = BGFX_INVALID_HANDLE;
    std::vector<Uni> unis;
};

std::vector<Tex> gTex(1);
std::vector<Fbo> gFbo(1);
std::vector<Vbo> gVbo(1);
std::vector<Vao> gVao(1);
std::vector<Prog> gProg(1);

template <class T> unsigned newSlot(std::vector<T>& v) {
    for (size_t i = 1; i < v.size(); i++) if (!v[i].used) { v[i] = T(); v[i].used = true; return (unsigned)i; }
    v.emplace_back(); v.back().used = true; return (unsigned)(v.size() - 1);
}
template <class T> T* get(std::vector<T>& v, unsigned id) { return (id > 0 && id < v.size() && v[id].used) ? &v[id] : nullptr; }

// ------------------------------------------------------------------ the engine
GLFWwindow* gWin = nullptr;
bool gReady = false;
int gPrefer = 0;
bool gVsync = false, gMsaa = false;
bool gGL = true;          // the OpenGL backend (pictures already bottom row first)
bool gHomDepth = true;    // depth -1..1 in clip space
int gWinW = 0, gWinH = 0;
bgfx::VertexLayout gLayout;
bgfx::UniformHandle gClipFix = BGFX_INVALID_HANDLE;
bgfx::TextureFormat::Enum gDepthFmt = bgfx::TextureFormat::D24S8;

// the game's own picture (the default framebuffer)
bgfx::TextureHandle gScreenColor = BGFX_INVALID_HANDLE, gScreenDepth = BGFX_INVALID_HANDLE;
bgfx::FrameBufferHandle gScreen = BGFX_INVALID_HANDLE;
int gScreenW = 0, gScreenH = 0;
unsigned gPresentProg = 0;
unsigned gWhite = 0;

// OpenGL's state, kept as OpenGL keeps it
struct GLState {
    unsigned program = 0;               // glUseProgram
    int activeUnit = 0;                  // glActiveTexture
    unsigned unitTex[16] = {};           // glBindTexture per unit
    unsigned vao = 0, arrayBuffer = 0;   // bound VAO, GL_ARRAY_BUFFER
    float attrDefault[8][4] = {};        // glVertexAttrib*
    unsigned fbo = 0;
    int vpX = 0, vpY = 0, vpW = 0, vpH = 0;
    bool depthTest = false, depthMask = true, cull = true, blend = true, scissor = false, wire = false;
    int scX = 0, scY = 0, scW = 0, scH = 0;
    bool colorMask[4] = {true, true, true, true};
    float clear[4] = {0, 0, 0, 1};
    int blendMode = RL_BLEND_ALPHA;
    uint64_t blendState = 0;
    int bSrc = RL_SRC_ALPHA, bDst = RL_ONE_MINUS_SRC_ALPHA, bEq = RL_FUNC_ADD;
    int bSrcRGB = RL_SRC_ALPHA, bDstRGB = RL_ONE_MINUS_SRC_ALPHA, bSrcA = RL_SRC_ALPHA, bDstA = RL_ONE_MINUS_SRC_ALPHA;
    int bEqRGB = RL_FUNC_ADD, bEqA = RL_FUNC_ADD;
    bool customModified = false;
    float lineWidth = 1;
} GS;

// views: one per run of draws into one target with one viewport
uint16_t gView = 0;
bool gViewOpen = false;
const uint16_t MAX_VIEWS = 4000;

// ------------------------------------------------------------------ rlgl's own state (matrices, batch)
const int MAX_STACK = 32;
const int BATCH_VERTS = 8192 * 4;
const int BATCH_DRAWS = 256;
struct BVert { float x, y, z, nx, ny, nz, u, v; uint32_t abgr; };
struct BDraw { int mode = RL_QUADS; int count = 0; unsigned tex = 0; int start = 0; };
struct RLState {
    Matrix modelview = ident(), projection = ident(), transform = ident();
    Matrix* current = nullptr;
    int mode = RL_MODELVIEW;
    Matrix stack[MAX_STACK];
    int stackCount = 0;
    bool transformRequired = false;
    float tu = 0, tv = 0, nx = 0, ny = 0, nz = 1;
    unsigned char cr = 255, cg = 255, cb = 255, ca = 255;
    std::vector<BVert> verts;
    BDraw draws[BATCH_DRAWS];
    int drawCount = 1;
    float depth = -1.0f;
    unsigned activeTex[4] = {};   // RL_DEFAULT_BATCH_MAX_TEXTURE_UNITS
    unsigned shader = 0;
    int* shaderLocs = nullptr;
    unsigned defaultShader = 0;
    int defaultLocs[RL_MAX_SHADER_LOCATIONS];
    int fbW = 0, fbH = 0;
    double cullNear = RL_CULL_DISTANCE_NEAR, cullFar = RL_CULL_DISTANCE_FAR;
} RL;

// ------------------------------------------------------------------ shaders
struct Blob { const uint8_t* p; uint32_t n; };
Blob shaderBlob(const std::string& name) {
    bgfx::RendererType::Enum r = bgfx::getRendererType();
    int k = r == bgfx::RendererType::Vulkan ? 0 : r == bgfx::RendererType::Direct3D12 ? 2 : 1;
#define S(nm) if (name == #nm) { const uint8_t* a[3] = {nm##_vk, nm##_gl, nm##_dx}; uint32_t n[3] = {sizeof(nm##_vk), sizeof(nm##_gl), sizeof(nm##_dx)}; return {a[k], n[k]}; }
    S(vs_default) S(vs_lit) S(vs_pos)
    S(fs_default) S(fs_lit) S(fs_bg) S(fs_grid) S(fs_ssao) S(fs_blur) S(fs_round) S(fs_present)
#undef S
    return {nullptr, 0};
}
int samplerStage(const std::string& n) {
    if (n == "texture0") return 0;
    if (n == "depthTex") return 1;
    if (n == "occTex") return 2;
    if (n == "aoMap") return 6;
    if (n == "shadowMap") return 7;
    return 0;
}
std::string markerOf(const char* code, const char* fallback) {
    if (!code) return fallback;
    const char* m = std::strstr(code, "@gfx2:");
    if (!m) return "";
    m += 6;
    std::string s;
    while (*m && (std::isalnum((unsigned char)*m) || *m == '_')) s += *m++;
    return s;
}
unsigned loadProgram(const std::string& vs, const std::string& fs) {
    for (size_t i = 1; i < gProg.size(); i++) if (gProg[i].used && gProg[i].vsName == vs && gProg[i].fsName == fs) return (unsigned)i;
    Blob bv = shaderBlob("vs_" + vs), bf = shaderBlob("fs_" + fs);
    if (!bv.p || !bf.p) { logf("no compiled shader for %s/%s", vs.c_str(), fs.c_str()); return 0; }
    bgfx::ShaderHandle sv = bgfx::createShader(bgfx::makeRef(bv.p, bv.n));
    bgfx::ShaderHandle sf = bgfx::createShader(bgfx::makeRef(bf.p, bf.n));
    unsigned id = newSlot(gProg);
    Prog& P = gProg[id];
    P.vsName = vs; P.fsName = fs;
    for (bgfx::ShaderHandle s : {sv, sf}) {
        bgfx::UniformHandle hs[64];
        uint16_t n = bgfx::getShaderUniforms(s, hs, 64);
        for (uint16_t i = 0; i < n; i++) {
            bgfx::UniformInfo info;
            bgfx::getUniformInfo(hs[i], info);
            std::string nm = info.name;
            if (nm == "u_clipFix") continue;
            bool have = false;
            for (auto& u : P.unis) if (u.name == nm) have = true;
            if (have) continue;
            Uni u;
            u.name = nm; u.h = hs[i]; u.type = info.type; u.num = info.num ? info.num : 1;
            if (u.type == bgfx::UniformType::Mat4) u.val.assign(16 * u.num, 0.0f);
            else if (u.type == bgfx::UniformType::Mat3) u.val.assign(9 * u.num, 0.0f);
            else if (u.type == bgfx::UniformType::Vec4) u.val.assign(4 * u.num, 0.0f);
            if (u.type == bgfx::UniformType::Sampler) u.stage = samplerStage(nm);
            P.unis.push_back(u);
        }
    }
    P.h = bgfx::createProgram(sv, sf, true);
    return id;
}

// ------------------------------------------------------------------ textures
uint64_t samplerFlags(const Tex& t) {
    uint64_t f = 0;
    auto wrapU = [](int w) -> uint64_t { return w == RL_TEXTURE_WRAP_CLAMP ? BGFX_SAMPLER_U_CLAMP : (w == RL_TEXTURE_WRAP_MIRROR_REPEAT || w == RL_TEXTURE_WRAP_MIRROR_CLAMP) ? BGFX_SAMPLER_U_MIRROR : 0; };
    auto wrapV = [](int w) -> uint64_t { return w == RL_TEXTURE_WRAP_CLAMP ? BGFX_SAMPLER_V_CLAMP : (w == RL_TEXTURE_WRAP_MIRROR_REPEAT || w == RL_TEXTURE_WRAP_MIRROR_CLAMP) ? BGFX_SAMPLER_V_MIRROR : 0; };
    f |= wrapU(t.wrapS) | wrapV(t.wrapT);
    if (t.aniso > 1) return f | BGFX_SAMPLER_MIN_ANISOTROPIC | BGFX_SAMPLER_MAG_ANISOTROPIC;
    if (t.magF == RL_TEXTURE_FILTER_NEAREST) f |= BGFX_SAMPLER_MAG_POINT;
    switch (t.minF) {
    case RL_TEXTURE_FILTER_NEAREST: f |= BGFX_SAMPLER_MIN_POINT | BGFX_SAMPLER_MIP_POINT; break;
    case RL_TEXTURE_FILTER_LINEAR: f |= BGFX_SAMPLER_MIP_POINT; break;
    case RL_TEXTURE_FILTER_MIP_NEAREST: f |= BGFX_SAMPLER_MIN_POINT | BGFX_SAMPLER_MIP_POINT; break;
    case RL_TEXTURE_FILTER_NEAREST_MIP_LINEAR: f |= BGFX_SAMPLER_MIN_POINT; break;
    case RL_TEXTURE_FILTER_LINEAR_MIP_NEAREST: f |= BGFX_SAMPLER_MIP_POINT; break;
    default: break;
    }
    if (t.depth) f |= BGFX_SAMPLER_MIN_POINT | BGFX_SAMPLER_MAG_POINT | BGFX_SAMPLER_MIP_POINT;
    return f;
}
int bytesPer(int format) {
    switch (format) {
    case RL_PIXELFORMAT_UNCOMPRESSED_GRAYSCALE: return 1;
    case RL_PIXELFORMAT_UNCOMPRESSED_GRAY_ALPHA: case RL_PIXELFORMAT_UNCOMPRESSED_R5G6B5:
    case RL_PIXELFORMAT_UNCOMPRESSED_R5G5B5A1: case RL_PIXELFORMAT_UNCOMPRESSED_R4G4B4A4: case RL_PIXELFORMAT_UNCOMPRESSED_R16: return 2;
    case RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8: return 3;
    case RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8A8: case RL_PIXELFORMAT_UNCOMPRESSED_R32: return 4;
    case RL_PIXELFORMAT_UNCOMPRESSED_R16G16B16: return 6;
    case RL_PIXELFORMAT_UNCOMPRESSED_R16G16B16A16: return 8;
    case RL_PIXELFORMAT_UNCOMPRESSED_R32G32B32: return 12;
    case RL_PIXELFORMAT_UNCOMPRESSED_R32G32B32A32: return 16;
    default: return 0;   // compressed: not used by the game
    }
}
float half2f(uint16_t h) {
    uint32_t s = (h >> 15) & 1, e = (h >> 10) & 31, m = h & 1023;
    float v = e == 0 ? std::ldexp((float)m, -24) : e == 31 ? INFINITY : std::ldexp((float)(m | 1024), (int)e - 25);
    return s ? -v : v;
}
// one level into what bgfx takes: RGBA8, R32F or RGBA32F
bool convertTo(std::vector<uint8_t>& outv, const void* src, int w, int h, int format, bgfx::TextureFormat::Enum& fmt) {
    size_t n = (size_t)w * h;
    const uint8_t* s = (const uint8_t*)src;
    if (format == RL_PIXELFORMAT_UNCOMPRESSED_R32) {
        fmt = bgfx::TextureFormat::R32F;
        if (!src) return false;
        outv.assign((const uint8_t*)src, (const uint8_t*)src + n * 4);
        return true;
    }
    if (format == RL_PIXELFORMAT_UNCOMPRESSED_R32G32B32 || format == RL_PIXELFORMAT_UNCOMPRESSED_R32G32B32A32 ||
        format == RL_PIXELFORMAT_UNCOMPRESSED_R16 || format == RL_PIXELFORMAT_UNCOMPRESSED_R16G16B16 || format == RL_PIXELFORMAT_UNCOMPRESSED_R16G16B16A16) {
        fmt = bgfx::TextureFormat::RGBA32F;
        if (!src) return false;
        outv.assign(n * 16, 0);
        float* d = (float*)outv.data();
        for (size_t i = 0; i < n; i++) {
            float c[4] = {0, 0, 0, 1};
            if (format == RL_PIXELFORMAT_UNCOMPRESSED_R32G32B32) std::memcpy(c, (const float*)src + i * 3, 12);
            else if (format == RL_PIXELFORMAT_UNCOMPRESSED_R32G32B32A32) std::memcpy(c, (const float*)src + i * 4, 16);
            else {
                int k = format == RL_PIXELFORMAT_UNCOMPRESSED_R16 ? 1 : format == RL_PIXELFORMAT_UNCOMPRESSED_R16G16B16 ? 3 : 4;
                for (int j = 0; j < k; j++) c[j] = half2f(((const uint16_t*)src)[i * k + j]);
            }
            std::memcpy(d + i * 4, c, 16);
        }
        return true;
    }
    fmt = bgfx::TextureFormat::RGBA8;
    if (!src) return false;
    outv.assign(n * 4, 0);
    uint8_t* d = outv.data();
    for (size_t i = 0; i < n; i++) {
        uint8_t r = 0, g = 0, b = 0, a = 255;
        switch (format) {
        case RL_PIXELFORMAT_UNCOMPRESSED_GRAYSCALE: r = g = b = s[i]; break;
        case RL_PIXELFORMAT_UNCOMPRESSED_GRAY_ALPHA: r = g = b = s[i * 2]; a = s[i * 2 + 1]; break;
        case RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8: r = s[i * 3]; g = s[i * 3 + 1]; b = s[i * 3 + 2]; break;
        case RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8A8: r = s[i * 4]; g = s[i * 4 + 1]; b = s[i * 4 + 2]; a = s[i * 4 + 3]; break;
        case RL_PIXELFORMAT_UNCOMPRESSED_R5G6B5: { uint16_t p = ((const uint16_t*)s)[i]; r = (uint8_t)(((p >> 11) & 31) * 255 / 31); g = (uint8_t)(((p >> 5) & 63) * 255 / 63); b = (uint8_t)((p & 31) * 255 / 31); } break;
        case RL_PIXELFORMAT_UNCOMPRESSED_R5G5B5A1: { uint16_t p = ((const uint16_t*)s)[i]; r = (uint8_t)(((p >> 11) & 31) * 255 / 31); g = (uint8_t)(((p >> 6) & 31) * 255 / 31); b = (uint8_t)(((p >> 1) & 31) * 255 / 31); a = (p & 1) ? 255 : 0; } break;
        case RL_PIXELFORMAT_UNCOMPRESSED_R4G4B4A4: { uint16_t p = ((const uint16_t*)s)[i]; r = (uint8_t)(((p >> 12) & 15) * 17); g = (uint8_t)(((p >> 8) & 15) * 17); b = (uint8_t)(((p >> 4) & 15) * 17); a = (uint8_t)((p & 15) * 17); } break;
        default: r = g = b = 255; break;
        }
        d[i * 4] = r; d[i * 4 + 1] = g; d[i * 4 + 2] = b; d[i * 4 + 3] = a;
    }
    return true;
}
// half a picture's size (RGBA8, a 2x2 box)
std::vector<uint8_t> halve(const std::vector<uint8_t>& cur, int w, int h) {
    int nw = std::max(1, w / 2), nh = std::max(1, h / 2);
    std::vector<uint8_t> nx((size_t)nw * nh * 4);
    for (int y = 0; y < nh; y++) for (int x = 0; x < nw; x++) for (int k = 0; k < 4; k++) {
        int x0 = std::min(2 * x, w - 1), x1 = std::min(2 * x + 1, w - 1), y0 = std::min(2 * y, h - 1), y1 = std::min(2 * y + 1, h - 1);
        int sum = cur[((size_t)y0 * w + x0) * 4 + k] + cur[((size_t)y0 * w + x1) * 4 + k] + cur[((size_t)y1 * w + x0) * 4 + k] + cur[((size_t)y1 * w + x1) * 4 + k];
        nx[((size_t)y * nw + x) * 4 + k] = (uint8_t)((sum + 2) / 4);
    }
    return nx;
}
// a texture made empty and filled level by level (a texture made with its data can't be updated in bgfx); with
// mipmaps bgfx wants the whole chain: levels the game didn't give are halved from the last one given (RGBA8)
void uploadLevels(Tex& t, std::vector<std::vector<uint8_t>> levels, uint64_t flags) {
    bool hasMips = levels.size() > 1;
    int n = hasMips ? 1 + (int)std::floor(std::log2((double)std::max(t.w, t.hgt))) : 1;
    t.h = bgfx::createTexture2D((uint16_t)t.w, (uint16_t)t.hgt, hasMips, 1, t.fmt, flags);
    int w = t.w, h = t.hgt, pw = w, ph = h;
    for (int l = 0; l < n; l++) {
        if (l >= (int)levels.size()) {
            if (t.fmt != bgfx::TextureFormat::RGBA8) break;
            levels.push_back(halve(levels.back(), pw, ph));
        }
        const std::vector<uint8_t>& src = levels[l];
        if (!src.empty()) bgfx::updateTexture2D(t.h, 0, (uint8_t)l, 0, 0, (uint16_t)w, (uint16_t)h, bgfx::copy(src.data(), (uint32_t)src.size()));
        pw = w; ph = h;
        w = std::max(1, w / 2); h = std::max(1, h / 2);
    }
    t.mips = n;
}
// (re)make a texture's bgfx side: with its data (or none), as a render target when it's attached to one
void makeTex(Tex& t, const void* data, int mips) {
    if (bgfx::isValid(t.h)) bgfx::destroy(t.h);
    uint64_t flags = 0;
    if (t.depth) flags = t.writeOnly ? BGFX_TEXTURE_RT_WRITE_ONLY : BGFX_TEXTURE_RT;
    else if (t.rt) flags = BGFX_TEXTURE_RT;
    if (t.depth) {
        t.fmt = gDepthFmt;
        if (!t.writeOnly && !bgfx::isTextureValid(0, false, 1, bgfx::TextureFormat::D32F, BGFX_TEXTURE_RT) ) t.fmt = bgfx::TextureFormat::D16;
        else if (!t.writeOnly) t.fmt = bgfx::TextureFormat::D32F;   // (sampled: shadow pictures)
        t.h = bgfx::createTexture2D((uint16_t)t.w, (uint16_t)t.hgt, false, 1, t.fmt, flags);
        t.mips = 1;
        return;
    }
    if (!data || mips <= 1 || t.rt) {
        bgfx::TextureFormat::Enum fmt;
        std::vector<uint8_t> px;
        bool have = convertTo(px, data, t.w, t.hgt, t.format, fmt);
        t.fmt = fmt;
        if (fmt == bgfx::TextureFormat::RGBA8 && have) t.rgba = px;
        // (made without data, then filled: a texture made with its data can't be updated later in bgfx)
        t.h = bgfx::createTexture2D((uint16_t)t.w, (uint16_t)t.hgt, false, 1, fmt, flags);
        if (have && !t.rt) bgfx::updateTexture2D(t.h, 0, 0, 0, 0, (uint16_t)t.w, (uint16_t)t.hgt, bgfx::copy(px.data(), (uint32_t)px.size()));
        t.mips = 1;
        return;
    }
    // several levels given: all converted and handed over in one block
    bgfx::TextureFormat::Enum fmt = bgfx::TextureFormat::RGBA8;
    std::vector<std::vector<uint8_t>> levels;
    const uint8_t* p = (const uint8_t*)data;
    int w = t.w, h = t.hgt, bp = bytesPer(t.format);
    for (int l = 0; l < mips; l++) {
        std::vector<uint8_t> px;
        convertTo(px, p, w, h, t.format, fmt);
        if (l == 0 && fmt == bgfx::TextureFormat::RGBA8) t.rgba = px;
        levels.push_back(std::move(px));
        p += (size_t)w * h * bp;
        w = std::max(1, w / 2); h = std::max(1, h / 2);
    }
    t.fmt = fmt;
    uploadLevels(t, levels, flags);
}

// ------------------------------------------------------------------ views and draws
bool flipLayout(bool backbuffer) { return !gGL && !backbuffer; }
// a GL-style rectangle (bottom-left origin) into bgfx's top-left one for a target of height H
void toTopLeft(int x, int y, int w, int h, int H, bool backbuffer, uint16_t out[4]) {
    int ty = flipLayout(backbuffer) ? y : H - y - h;
    out[0] = (uint16_t)std::max(0, x); out[1] = (uint16_t)std::max(0, ty);
    out[2] = (uint16_t)std::max(0, w); out[3] = (uint16_t)std::max(0, h);
}
void ensureScreen();
bgfx::FrameBufferHandle targetOf(unsigned fbo, int& w, int& h) {
    if (fbo == 0) { ensureScreen(); w = gScreenW; h = gScreenH; return gScreen; }
    Fbo* F = get(gFbo, fbo);
    if (!F) { w = gScreenW; h = gScreenH; return gScreen; }
    Tex* c = get(gTex, F->color); Tex* d = get(gTex, F->depth);
    if (F->dirty || !bgfx::isValid(F->h)) {
        if (bgfx::isValid(F->h)) bgfx::destroy(F->h);
        bgfx::Attachment at[2]; int n = 0;
        if (c) { if (!c->rt) { c->rt = true; makeTex(*c, c->rgba.empty() ? nullptr : c->rgba.data(), 1); } at[n++].init(c->h, bgfx::Access::Write, 0, 1, 0, 0); }
        if (d) at[n++].init(d->h, bgfx::Access::Write, 0, 1, 0, 0);   // (no auto mipmaps: refused on depth)
        F->h = BGFX_INVALID_HANDLE; if (n) F->h = bgfx::createFrameBuffer((uint8_t)n, at, false);
        F->dirty = false;
        if (!bgfx::isValid(F->h) || std::getenv("GFX2_DEBUG")) logf("framebuffer %u: color %u depth %u -> valid %d (%dx%d)", fbo, F->color, F->depth, bgfx::isValid(F->h), c ? c->w : -1, c ? c->hgt : -1);
    }
    Tex* any = c ? c : d;
    w = any ? any->w : 1; h = any ? any->hgt : 1;
    return F->h;
}
int gFrameNo = 0;
bool dbgFrame() { static bool d = std::getenv("GFX2_DEBUG") != nullptr; return d && gFrameNo == 3; }
uint16_t newView() {
    if (gView >= MAX_VIEWS - 2) return MAX_VIEWS - 2;
    uint16_t v = gView++;
    if (dbgFrame()) logf("view %d: fbo %u vp %d,%d %dx%d", v, GS.fbo, GS.vpX, GS.vpY, GS.vpW, GS.vpH);
    bgfx::setViewMode(v, bgfx::ViewMode::Sequential);
    bgfx::setViewClear(v, BGFX_CLEAR_NONE);
    return v;
}
uint16_t gCur = 0;
int gCurH = 0;
void ensureView() {
    if (gViewOpen) return;
    int w, h;
    bgfx::FrameBufferHandle fb = targetOf(GS.fbo, w, h);
    gCur = newView();
    gCurH = h;
    bgfx::setViewFrameBuffer(gCur, fb);
    uint16_t r[4];
    toTopLeft(GS.vpX, GS.vpY, GS.vpW, GS.vpH, h, false, r);
    bgfx::setViewRect(gCur, r[0], r[1], r[2], r[3]);
    gViewOpen = true;
}

uint64_t glBlendFactor(int f) {
    switch (f) {
    case RL_ZERO: return BGFX_STATE_BLEND_ZERO;
    case RL_ONE: return BGFX_STATE_BLEND_ONE;
    case RL_SRC_COLOR: return BGFX_STATE_BLEND_SRC_COLOR;
    case RL_ONE_MINUS_SRC_COLOR: return BGFX_STATE_BLEND_INV_SRC_COLOR;
    case RL_SRC_ALPHA: return BGFX_STATE_BLEND_SRC_ALPHA;
    case RL_ONE_MINUS_SRC_ALPHA: return BGFX_STATE_BLEND_INV_SRC_ALPHA;
    case RL_DST_ALPHA: return BGFX_STATE_BLEND_DST_ALPHA;
    case RL_ONE_MINUS_DST_ALPHA: return BGFX_STATE_BLEND_INV_DST_ALPHA;
    case RL_DST_COLOR: return BGFX_STATE_BLEND_DST_COLOR;
    case RL_ONE_MINUS_DST_COLOR: return BGFX_STATE_BLEND_INV_DST_COLOR;
    case RL_SRC_ALPHA_SATURATE: return BGFX_STATE_BLEND_SRC_ALPHA_SAT;
    case RL_CONSTANT_COLOR: case RL_CONSTANT_ALPHA: return BGFX_STATE_BLEND_FACTOR;
    case RL_ONE_MINUS_CONSTANT_COLOR: case RL_ONE_MINUS_CONSTANT_ALPHA: return BGFX_STATE_BLEND_INV_FACTOR;
    default: return BGFX_STATE_BLEND_ONE;
    }
}
uint64_t glBlendEq(int e) {
    switch (e) {
    case RL_FUNC_SUBTRACT: return BGFX_STATE_BLEND_EQUATION_SUB;
    case RL_FUNC_REVERSE_SUBTRACT: return BGFX_STATE_BLEND_EQUATION_REVSUB;
    case RL_MIN: return BGFX_STATE_BLEND_EQUATION_MIN;
    case RL_MAX: return BGFX_STATE_BLEND_EQUATION_MAX;
    default: return BGFX_STATE_BLEND_EQUATION_ADD;
    }
}
void setBlendState() {
    switch (GS.blendMode) {
    case RL_BLEND_ALPHA: GS.blendState = BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_SRC_ALPHA, BGFX_STATE_BLEND_INV_SRC_ALPHA); break;
    case RL_BLEND_ADDITIVE: GS.blendState = BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_SRC_ALPHA, BGFX_STATE_BLEND_ONE); break;
    case RL_BLEND_MULTIPLIED: GS.blendState = BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_DST_COLOR, BGFX_STATE_BLEND_INV_SRC_ALPHA); break;
    case RL_BLEND_ADD_COLORS: GS.blendState = BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_ONE); break;
    case RL_BLEND_SUBTRACT_COLORS: GS.blendState = BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_ONE) | BGFX_STATE_BLEND_EQUATION(BGFX_STATE_BLEND_EQUATION_SUB); break;
    case RL_BLEND_ALPHA_PREMULTIPLY: GS.blendState = BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA); break;
    case RL_BLEND_CUSTOM: GS.blendState = BGFX_STATE_BLEND_FUNC(glBlendFactor(GS.bSrc), glBlendFactor(GS.bDst)) | BGFX_STATE_BLEND_EQUATION(glBlendEq(GS.bEq)); break;
    case RL_BLEND_CUSTOM_SEPARATE:
        GS.blendState = BGFX_STATE_BLEND_FUNC_SEPARATE(glBlendFactor(GS.bSrcRGB), glBlendFactor(GS.bDstRGB), glBlendFactor(GS.bSrcA), glBlendFactor(GS.bDstA))
                      | BGFX_STATE_BLEND_EQUATION_SEPARATE(glBlendEq(GS.bEqRGB), glBlendEq(GS.bEqA));
        break;
    default: break;
    }
}
uint64_t drawState(bool lines) {
    uint64_t s = 0;
    if (GS.colorMask[0]) s |= BGFX_STATE_WRITE_R;
    if (GS.colorMask[1]) s |= BGFX_STATE_WRITE_G;
    if (GS.colorMask[2]) s |= BGFX_STATE_WRITE_B;
    if (GS.colorMask[3]) s |= BGFX_STATE_WRITE_A;
    if (GS.depthTest) { s |= BGFX_STATE_DEPTH_TEST_LEQUAL; if (GS.depthMask) s |= BGFX_STATE_WRITE_Z; }
    if (GS.cull) s |= flipLayout(false) ? BGFX_STATE_CULL_CW : BGFX_STATE_CULL_CCW;
    s |= BGFX_STATE_FRONT_CCW;
    if (GS.blend) s |= GS.blendState;
    if (lines) s |= BGFX_STATE_PT_LINES;
    if (GS.wire && !lines) s |= BGFX_STATE_PT_LINES;   // (rough: wire mode isn't used by the game)
    if (gMsaa) s |= BGFX_STATE_MSAA;
    return s;
}
void setClipFix(bool backbuffer) {
    float f[4] = {flipLayout(backbuffer) ? -1.0f : 1.0f, gHomDepth ? 1.0f : 0.5f, gHomDepth ? 0.0f : 0.5f, 0};
    bgfx::setUniform(gClipFix, f);
}
// the bound program's uniforms and textures for this draw; unit 0 is `tex0` (a batch draw's texture) when given
void setProgramInputs(Prog& P, unsigned tex0, bool useTex0) {
    for (Uni& u : P.unis) {
        if (u.type == bgfx::UniformType::Sampler) {
            int unit = std::clamp(u.unit, 0, 15);
            unsigned id = (unit == 0 && useTex0) ? tex0 : GS.unitTex[unit];
            Tex* t = get(gTex, id);
            if (!t || !bgfx::isValid(t->h)) t = get(gTex, gWhite);
            bgfx::setTexture((uint8_t)u.stage, u.h, t->h, (uint32_t)samplerFlags(*t));
        } else bgfx::setUniform(u.h, u.val.data(), u.num);
    }
}
Uni* uniAt(int loc) {
    if (loc < 0) return nullptr;
    Prog* P = get(gProg, (unsigned)(loc >> 10));
    if (!P) return nullptr;
    size_t i = (size_t)(loc & 1023);
    return i < P->unis.size() ? &P->unis[i] : nullptr;
}
void setMatrixAt(int loc, const Matrix& m) {
    Uni* u = uniAt(loc);
    if (u && u->type == bgfx::UniformType::Mat4) toFloats(m, u->val.data());
}
void setScissorFor() {
    if (!GS.scissor) return;
    uint16_t r[4];
    toTopLeft(GS.scX, GS.scY, GS.scW, GS.scH, gCurH, false, r);
    bgfx::setScissor(r[0], r[1], r[2], r[3]);
}

// ------------------------------------------------------------------ the screen picture and present
void resetBackbuffer() {
    bgfx::SwapChain sc;
    sc.width = (uint32_t)std::max(gWinW, 1);
    sc.height = (uint32_t)std::max(gWinH, 1);
    bgfx::reset((gVsync ? BGFX_RESET_VSYNC : 0) | BGFX_RESET_MAXANISOTROPY, &sc);
}
void ensureScreen() {
    if (!gReady) return;
    int w = gWinW, h = gWinH;
    if (gWin) glfwGetFramebufferSize(gWin, &w, &h);
    w = std::max(w, 1); h = std::max(h, 1);
    if (bgfx::isValid(gScreen) && w == gScreenW && h == gScreenH) return;
    if (bgfx::isValid(gScreen)) bgfx::destroy(gScreen);
    uint64_t msaa = gMsaa ? BGFX_TEXTURE_RT_MSAA_X4 : 0;
    gScreenColor = bgfx::createTexture2D((uint16_t)w, (uint16_t)h, false, 1, bgfx::TextureFormat::RGBA8, BGFX_TEXTURE_RT | msaa);
    gScreenDepth = bgfx::createTexture2D((uint16_t)w, (uint16_t)h, false, 1, gDepthFmt, BGFX_TEXTURE_RT_WRITE_ONLY | msaa);
    bgfx::TextureHandle at[2] = {gScreenColor, gScreenDepth};
    gScreen = bgfx::createFrameBuffer(2, at, true);
    gScreenW = w; gScreenH = h;
    if (w != gWinW || h != gWinH) {
        gWinW = w; gWinH = h;
        resetBackbuffer();
    }
}
void drawFullscreen(uint16_t view, bgfx::TextureHandle tex, bool backbuffer) {
    if (bgfx::getAvailTransientVertexBuffer(6, gLayout) < 6) return;
    bgfx::TransientVertexBuffer tvb;
    bgfx::allocTransientVertexBuffer(&tvb, 6, gLayout);
    BVert* v = (BVert*)tvb.data;
    float P[6][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, -1}, {1, 1}, {-1, 1}};
    for (int i = 0; i < 6; i++) v[i] = {P[i][0], P[i][1], 0, 0, 0, 1, (P[i][0] + 1) / 2, (P[i][1] + 1) / 2, 0xffffffff};
    Prog& Pr = gProg[gPresentProg];
    float idm[16]; toFloats(ident(), idm);
    for (Uni& u : Pr.unis) if (u.name == "mvp") std::memcpy(u.val.data(), idm, sizeof idm);
    for (Uni& u : Pr.unis) {
        if (u.type == bgfx::UniformType::Sampler) bgfx::setTexture((uint8_t)u.stage, u.h, tex, BGFX_SAMPLER_POINT | BGFX_SAMPLER_UVW_CLAMP);
        else bgfx::setUniform(u.h, u.val.data(), u.num);
    }
    setClipFix(backbuffer);
    bgfx::setVertexBuffer(0, &tvb);
    bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
    bgfx::submit(view, Pr.h);
}

// ------------------------------------------------------------------ batch
void batchReset() {
    RL.verts.clear();
    for (auto& d : RL.draws) { d.mode = RL_QUADS; d.count = 0; d.tex = gWhite; d.start = 0; }
    RL.drawCount = 1;
    RL.depth = -1.0f;
    for (auto& t : RL.activeTex) t = 0;
}
void newDraw() {
    BDraw& last = RL.draws[RL.drawCount - 1];
    if (last.count > 0) {
        if (RL.drawCount >= BATCH_DRAWS) { rlDrawRenderBatchActive(); return; }
        RL.drawCount++;
        RL.draws[RL.drawCount - 1].start = (int)RL.verts.size();
    }
}

struct Callback : bgfx::CallbackI {
    void fatal(const char* f, uint16_t l, bgfx::Fatal::Enum c, const char* s) override {
        logf("fatal %s:%d %s", f, l, s);
        if (c != bgfx::Fatal::DebugCheck) std::abort();
    }
    void traceVargs(const char*, uint16_t, const char* fmt, va_list a) override { if (std::getenv("GFX2_TRACE")) std::vfprintf(stderr, fmt, a); }
    void profilerBegin(const char*, uint32_t, const char*, uint16_t) override {}
    void profilerBeginLiteral(const char*, uint32_t, const char*, uint16_t) override {}
    void profilerEnd() override {}
    uint32_t cacheReadSize(uint64_t) override { return 0; }
    bool cacheRead(uint64_t, void*, uint32_t) override { return false; }
    void cacheWrite(uint64_t, const void*, uint32_t) override {}
    void captureBegin(uint32_t, uint32_t, uint32_t, bgfx::TextureFormat::Enum, bool) override {}
    void captureEnd() override {}
    void captureFrame(const void*, uint32_t) override {}
    void screenShot(const char*, uint32_t, uint32_t, uint32_t, bgfx::TextureFormat::Enum, const void*, uint32_t, bool) override {}
} gCallback;

}  // namespace

// ================================================================== the window hooks
extern "C" void rlBgfxPrefer(int r) { gPrefer = r; }
extern "C" const char* rlBgfxCardName(void) {
    static char buf[96];
    if (!gReady) return "";
    const bgfx::Caps* c = bgfx::getCaps();
    const char* v = c->vendorId == BGFX_PCI_ID_AMD ? "AMD" : c->vendorId == BGFX_PCI_ID_NVIDIA ? "NVIDIA" : c->vendorId == BGFX_PCI_ID_INTEL ? "Intel"
                  : c->vendorId == BGFX_PCI_ID_SOFTWARE_RASTERIZER ? "software" : "other";
    std::snprintf(buf, sizeof buf, "%s (vendor %04x, device %04x)", v, c->vendorId, c->deviceId);
    return buf;
}
extern "C" const char* rlBgfxRendererName(void) { return gReady ? bgfx::getRendererName(bgfx::getRendererType()) : "none"; }

extern "C" void rlBgfxAttach(void* window, int msaa) {
    if (!window) return;   // (glfwMakeContextCurrent(NULL) when closing)
    if (gReady) return;
    gWin = (GLFWwindow*)window;
    gMsaa = msaa != 0;
    glfwGetFramebufferSize(gWin, &gWinW, &gWinH);
    bgfx::renderFrame();   // one thread: bgfx draws inside bgfx::frame()
    bgfx::RendererType::Enum order[4];
    int n = 0;
    const char* env = std::getenv("GUNSMITH_RENDERER");
    int pref = gPrefer;
    if (env) pref = !std::strcmp(env, "vulkan") ? 1 : !std::strcmp(env, "d3d12") ? 2 : !std::strcmp(env, "opengl") ? 3 : pref;
    if (pref == 1) order[n++] = bgfx::RendererType::Vulkan;
    if (pref == 2) order[n++] = bgfx::RendererType::Direct3D12;
    if (pref == 3) order[n++] = bgfx::RendererType::OpenGL;
    order[n++] = bgfx::RendererType::Vulkan;
#if defined(_WIN32)
    order[n++] = bgfx::RendererType::Direct3D12;
#endif
    order[n++] = bgfx::RendererType::OpenGL;
    for (int i = 0; i < n && !gReady; i++) {
        bgfx::Init init;
        init.type = order[i];
        init.callback = &gCallback;
#if defined(_WIN32)
        init.swapChain.nwh = glfwGetWin32Window(gWin);
#else
        init.swapChain.ndt = glfwGetX11Display();
        init.swapChain.nwh = (void*)(uintptr_t)glfwGetX11Window(gWin);
#endif
        init.platformData.type = bgfx::NativeWindowHandleType::Default;
        init.swapChain.width = (uint32_t)std::max(gWinW, 1);
        init.swapChain.height = (uint32_t)std::max(gWinH, 1);
        init.reset = (gVsync ? BGFX_RESET_VSYNC : 0) | BGFX_RESET_MAXANISOTROPY;
        init.limits.minTransientVbSize = 64u << 20;
        init.limits.minTransientIbSize = 16u << 20;
        init.fallback = false;
        if (bgfx::init(init)) gReady = true;
        else logf("%s didn't start, trying the next", bgfx::getRendererName(order[i]));
    }
    if (!gReady) { logf("no graphics backend started"); return; }
    const bgfx::Caps* caps = bgfx::getCaps();
    gGL = caps->originBottomLeft;
    gHomDepth = caps->homogeneousDepth;
    if (!bgfx::isTextureValid(0, false, 1, bgfx::TextureFormat::D24S8, BGFX_TEXTURE_RT_WRITE_ONLY)) gDepthFmt = bgfx::TextureFormat::D32F;
    logf("running on %s", bgfx::getRendererName(bgfx::getRendererType()));
    gLayout.begin()
        .add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float)
        .add(bgfx::Attrib::Normal, 3, bgfx::AttribType::Float)
        .add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
        .add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true)
        .end();
    gClipFix = bgfx::createUniform("u_clipFix", bgfx::UniformType::Vec4);
}

extern "C" void rlBgfxSetVsync(int on) {
    gVsync = on != 0;
    if (gReady) resetBackbuffer();
}

extern "C" void rlBgfxFrame(void) {
    if (!gReady) return;
    rlDrawRenderBatchActive();
    ensureScreen();
    uint16_t v = newView();
    bgfx::setViewFrameBuffer(v, BGFX_INVALID_HANDLE);
    bgfx::setViewRect(v, 0, 0, (uint16_t)gWinW, (uint16_t)gWinH);
    bgfx::setViewClear(v, BGFX_CLEAR_COLOR, 0x000000ff);
    bgfx::touch(v);
    {
        static int show = std::getenv("GFX2_SHOWTEX") ? std::atoi(std::getenv("GFX2_SHOWTEX")) : 0;
        Tex* t = show ? get(gTex, (unsigned)show) : nullptr;
        drawFullscreen(v, t && bgfx::isValid(t->h) ? t->h : gScreenColor, true);
    }
    bgfx::frame();
    if (std::getenv("GFX2_DEBUG")) {
        const bgfx::Stats* st = bgfx::getStats();
        logf("frame: %u draws, %u views, prims tri %u line %u", st->numDraw, gView, st->numPrims[0], st->numPrims[2]);
    }
    gView = 0;
    gViewOpen = false;
    gFrameNo++;
}

// ================================================================== rlgl
extern "C" {

void rlMatrixMode(int mode) {
    if (mode == RL_PROJECTION) RL.current = &RL.projection;
    else if (mode == RL_MODELVIEW) RL.current = &RL.modelview;
    RL.mode = mode;
}
void rlPushMatrix(void) {
    if (RL.stackCount >= MAX_STACK) { logf("matrix stack overflow"); return; }
    if (RL.mode == RL_MODELVIEW) { RL.transformRequired = true; RL.current = &RL.transform; }
    RL.stack[RL.stackCount++] = *RL.current;
}
void rlPopMatrix(void) {
    if (RL.stackCount > 0) *RL.current = RL.stack[--RL.stackCount];
    if (RL.stackCount == 0 && RL.mode == RL_MODELVIEW) { RL.current = &RL.modelview; RL.transformRequired = false; }
}
void rlLoadIdentity(void) { *RL.current = ident(); }
void rlTranslatef(float x, float y, float z) {
    Matrix t = ident(); t.m12 = x; t.m13 = y; t.m14 = z;
    *RL.current = mul(t, *RL.current);
}
void rlRotatef(float angle, float x, float y, float z) {
    Matrix r = ident();
    float l2 = x*x + y*y + z*z;
    if (l2 != 1.0f && l2 != 0.0f) { float il = 1.0f/std::sqrt(l2); x *= il; y *= il; z *= il; }
    float s = std::sin(angle*(float)M_PI/180.0f), c = std::cos(angle*(float)M_PI/180.0f), t = 1.0f - c;
    r.m0 = x*x*t + c; r.m1 = y*x*t + z*s; r.m2 = z*x*t - y*s; r.m3 = 0;
    r.m4 = x*y*t - z*s; r.m5 = y*y*t + c; r.m6 = z*y*t + x*s; r.m7 = 0;
    r.m8 = x*z*t + y*s; r.m9 = y*z*t - x*s; r.m10 = z*z*t + c; r.m11 = 0;
    r.m12 = r.m13 = r.m14 = 0; r.m15 = 1;
    *RL.current = mul(r, *RL.current);
}
void rlScalef(float x, float y, float z) {
    Matrix s = ident(); s.m0 = x; s.m5 = y; s.m10 = z;
    *RL.current = mul(s, *RL.current);
}
void rlMultMatrixf(const float* f) {
    Matrix m = {f[0], f[4], f[8], f[12], f[1], f[5], f[9], f[13], f[2], f[6], f[10], f[14], f[3], f[7], f[11], f[15]};
    *RL.current = mul(m, *RL.current);
}
void rlFrustum(double l, double r, double b, double t, double n, double f) {
    Matrix m{};
    float rl = (float)(r - l), tb = (float)(t - b), fn = (float)(f - n);
    m.m0 = ((float)n*2.0f)/rl; m.m5 = ((float)n*2.0f)/tb;
    m.m8 = ((float)r + (float)l)/rl; m.m9 = ((float)t + (float)b)/tb;
    m.m10 = -((float)f + (float)n)/fn; m.m11 = -1.0f;
    m.m14 = -((float)f*(float)n*2.0f)/fn;
    *RL.current = mul(*RL.current, m);
}
void rlOrtho(double l, double r, double b, double t, double n, double f) {
    Matrix m{};
    float rl = (float)(r - l), tb = (float)(t - b), fn = (float)(f - n);
    m.m0 = 2.0f/rl; m.m5 = 2.0f/tb; m.m10 = -2.0f/fn;
    m.m12 = -((float)l + (float)r)/rl; m.m13 = -((float)t + (float)b)/tb; m.m14 = -((float)f + (float)n)/fn; m.m15 = 1.0f;
    *RL.current = mul(*RL.current, m);
}
void rlViewport(int x, int y, int w, int h) {
    if (x != GS.vpX || y != GS.vpY || w != GS.vpW || h != GS.vpH) gViewOpen = false;
    GS.vpX = x; GS.vpY = y; GS.vpW = w; GS.vpH = h;
}
void rlSetClipPlanes(double n, double f) { RL.cullNear = n; RL.cullFar = f; }
double rlGetCullDistanceNear(void) { return RL.cullNear; }
double rlGetCullDistanceFar(void) { return RL.cullFar; }

void rlBegin(int mode) {
    BDraw& d = RL.draws[RL.drawCount - 1];
    if (d.mode != mode) {
        if (d.count > 0) newDraw();
        BDraw& n = RL.draws[RL.drawCount - 1];
        n.mode = mode; n.count = 0; n.tex = gWhite; n.start = (int)RL.verts.size();
    }
}
void rlEnd(void) { RL.depth += 1.0f/20000.0f; }
bool rlCheckRenderBatchLimit(int vCount) {
    if ((int)RL.verts.size() + vCount >= BATCH_VERTS) {
        int mode = RL.draws[RL.drawCount - 1].mode;
        unsigned tex = RL.draws[RL.drawCount - 1].tex;
        rlDrawRenderBatchActive();
        RL.draws[RL.drawCount - 1].mode = mode;
        RL.draws[RL.drawCount - 1].tex = tex;
        return true;
    }
    return false;
}
void rlVertex3f(float x, float y, float z) {
    float tx = x, ty = y, tz = z;
    if (RL.transformRequired) {
        const Matrix& T = RL.transform;
        tx = T.m0*x + T.m4*y + T.m8*z + T.m12;
        ty = T.m1*x + T.m5*y + T.m9*z + T.m13;
        tz = T.m2*x + T.m6*y + T.m10*z + T.m14;
    }
    if ((int)RL.verts.size() > BATCH_VERTS - 4) {
        BDraw& d = RL.draws[RL.drawCount - 1];
        if (d.mode == RL_LINES && d.count % 2 == 0) rlCheckRenderBatchLimit(3);
        else if (d.mode == RL_TRIANGLES && d.count % 3 == 0) rlCheckRenderBatchLimit(4);
        else if (d.mode == RL_QUADS && d.count % 4 == 0) rlCheckRenderBatchLimit(5);
    }
    BVert v{tx, ty, tz, RL.nx, RL.ny, RL.nz, RL.tu, RL.tv,
            (uint32_t)RL.cr | ((uint32_t)RL.cg << 8) | ((uint32_t)RL.cb << 16) | ((uint32_t)RL.ca << 24)};
    if (RL.draws[RL.drawCount - 1].count == 0) RL.draws[RL.drawCount - 1].start = (int)RL.verts.size();
    RL.verts.push_back(v);
    RL.draws[RL.drawCount - 1].count++;
}
void rlVertex2f(float x, float y) { rlVertex3f(x, y, RL.depth); }
void rlVertex2i(int x, int y) { rlVertex3f((float)x, (float)y, RL.depth); }
void rlTexCoord2f(float x, float y) { RL.tu = x; RL.tv = y; }
void rlNormal3f(float x, float y, float z) {
    float nx = x, ny = y, nz = z;
    if (RL.transformRequired) {
        const Matrix& T = RL.transform;
        nx = T.m0*x + T.m4*y + T.m8*z; ny = T.m1*x + T.m5*y + T.m9*z; nz = T.m2*x + T.m6*y + T.m10*z;
    }
    float l = std::sqrt(nx*nx + ny*ny + nz*nz);
    if (l != 0) { nx /= l; ny /= l; nz /= l; }
    RL.nx = nx; RL.ny = ny; RL.nz = nz;
}
void rlColor4ub(unsigned char r, unsigned char g, unsigned char b, unsigned char a) { RL.cr = r; RL.cg = g; RL.cb = b; RL.ca = a; }
void rlColor4f(float r, float g, float b, float a) { rlColor4ub((unsigned char)(r*255), (unsigned char)(g*255), (unsigned char)(b*255), (unsigned char)(a*255)); }
void rlColor3f(float r, float g, float b) { rlColor4ub((unsigned char)(r*255), (unsigned char)(g*255), (unsigned char)(b*255), 255); }

void rlSetTexture(unsigned int id) {
    if (id == 0) {
        if ((int)RL.verts.size() >= BATCH_VERTS) rlDrawRenderBatchActive();
        return;
    }
    BDraw& d = RL.draws[RL.drawCount - 1];
    if (d.tex != id) {
        if (d.count > 0) newDraw();
        BDraw& n = RL.draws[RL.drawCount - 1];
        n.tex = id; n.count = 0; n.start = (int)RL.verts.size();
    }
}

void rlDrawRenderBatchActive(void) {
    if (!gReady) { batchReset(); return; }
    if (!RL.verts.empty()) {
        Prog* P = get(gProg, RL.shader);
        if (!P) P = get(gProg, RL.defaultShader);
        int* locs = RL.shaderLocs ? RL.shaderLocs : RL.defaultLocs;
        Matrix mvp = mul(RL.modelview, RL.projection);
        setMatrixAt(locs[RL_SHADER_LOC_MATRIX_MVP], mvp);
        setMatrixAt(locs[RL_SHADER_LOC_MATRIX_PROJECTION], RL.projection);
        setMatrixAt(locs[RL_SHADER_LOC_MATRIX_VIEW], RL.modelview);
        setMatrixAt(locs[RL_SHADER_LOC_MATRIX_MODEL], RL.transform);
        setMatrixAt(locs[RL_SHADER_LOC_MATRIX_NORMAL], transpose(invert(RL.transform)));
        float white[4] = {1, 1, 1, 1};
        if (Uni* u = uniAt(locs[RL_SHADER_LOC_COLOR_DIFFUSE])) if (u->type == bgfx::UniformType::Vec4) std::memcpy(u->val.data(), white, 16);
        if (Uni* u = uniAt(locs[RL_SHADER_LOC_MAP_DIFFUSE])) u->unit = 0;
        for (int i = 0; i < 4; i++) if (RL.activeTex[i]) GS.unitTex[1 + i] = RL.activeTex[i];
        ensureView();
        int nv = (int)RL.verts.size();
        // quads become two triangles each
        int quadIdx = 0;
        for (int i = 0; i < RL.drawCount; i++) if (RL.draws[i].mode == RL_QUADS) quadIdx += RL.draws[i].count / 4 * 6;
        bgfx::TransientVertexBuffer tvb;
        bgfx::TransientIndexBuffer tib;
        bool okV = bgfx::getAvailTransientVertexBuffer((uint32_t)nv, gLayout) >= (uint32_t)nv;
        bool okI = quadIdx == 0 || bgfx::getAvailTransientIndexBuffer((uint32_t)quadIdx, true) >= (uint32_t)quadIdx;
        if (okV && okI && P) {
            bgfx::allocTransientVertexBuffer(&tvb, (uint32_t)nv, gLayout);
            std::memcpy(tvb.data, RL.verts.data(), (size_t)nv * sizeof(BVert));
            uint32_t* idx = nullptr;
            if (quadIdx) { bgfx::allocTransientIndexBuffer(&tib, (uint32_t)quadIdx, true); idx = (uint32_t*)tib.data; }
            int qi = 0;
            for (int i = 0; i < RL.drawCount; i++) {
                BDraw& d = RL.draws[i];
                if (d.count <= 0) continue;
                setProgramInputs(*P, d.tex, true);
                setClipFix(false);
                setScissorFor();
                if (d.mode == RL_QUADS) {
                    int nq = d.count / 4;
                    if (nq == 0) continue;
                    int first = qi;
                    for (int q = 0; q < nq; q++) {
                        uint32_t b = (uint32_t)(d.start + q * 4);
                        idx[qi++] = b; idx[qi++] = b + 1; idx[qi++] = b + 2; idx[qi++] = b; idx[qi++] = b + 2; idx[qi++] = b + 3;
                    }
                    bgfx::setVertexBuffer(0, &tvb);
                    bgfx::setIndexBuffer(&tib, (uint32_t)first, (uint32_t)(nq * 6));
                    bgfx::setState(drawState(false));
                } else {
                    int n = d.mode == RL_LINES ? d.count / 2 * 2 : d.count / 3 * 3;
                    if (n == 0) continue;
                    bgfx::setVertexBuffer(0, &tvb, (uint32_t)d.start, (uint32_t)n);
                    bgfx::setState(drawState(d.mode == RL_LINES));
                }
                bgfx::submit(gCur, P->h);
                if (dbgFrame()) logf("  batch %s/%s mode %d n %d tex %u depth %d", P->vsName.c_str(), P->fsName.c_str(), d.mode, d.count, d.tex, GS.depthTest);
            }
        }
        // as OpenGL's state is left after rlgl's batch draw
        GS.activeUnit = 0;
        GS.unitTex[0] = 0;
        GS.program = 0;
    }
    batchReset();
}
void rlDrawRenderBatch(rlRenderBatch*) { rlDrawRenderBatchActive(); }
void rlSetRenderBatchActive(rlRenderBatch*) { rlDrawRenderBatchActive(); }
rlRenderBatch rlLoadRenderBatch(int, int) { rlRenderBatch b{}; return b; }
void rlUnloadRenderBatch(rlRenderBatch) {}

// ---- state
void rlActiveTextureSlot(int slot) { GS.activeUnit = std::clamp(slot, 0, 15); }
void rlEnableTexture(unsigned int id) { GS.unitTex[GS.activeUnit] = id; }
void rlDisableTexture(void) { GS.unitTex[GS.activeUnit] = 0; }
void rlEnableTextureCubemap(unsigned int) {}
void rlDisableTextureCubemap(void) {}
void rlTextureParameters(unsigned int id, int param, int value) {
    Tex* t = get(gTex, id);
    if (!t) return;
    t->aniso = 0;
    switch (param) {
    case RL_TEXTURE_WRAP_S: t->wrapS = value; break;
    case RL_TEXTURE_WRAP_T: t->wrapT = value; break;
    case RL_TEXTURE_MAG_FILTER: t->magF = value; break;
    case RL_TEXTURE_MIN_FILTER: t->minF = value; break;
    case RL_TEXTURE_FILTER_ANISOTROPIC: t->aniso = value; break;
    default: break;
    }
}
void rlCubemapParameters(unsigned int, int, int) {}
void rlEnableShader(unsigned int id) { GS.program = id; }
void rlDisableShader(void) { GS.program = 0; }
void rlEnableFramebuffer(unsigned int id) { if (GS.fbo != id) gViewOpen = false; GS.fbo = id; }
void rlDisableFramebuffer(void) { if (GS.fbo != 0) gViewOpen = false; GS.fbo = 0; }
unsigned int rlGetActiveFramebuffer(void) { return GS.fbo; }
void rlActiveDrawBuffers(int) {}
void rlBlitFramebuffer(int, int, int, int, int, int, int, int, int) {}
void rlBindFramebuffer(unsigned int, unsigned int fb) { rlEnableFramebuffer(fb); }
void rlEnableColorBlend(void) { GS.blend = true; }
void rlDisableColorBlend(void) { GS.blend = false; }
void rlEnableDepthTest(void) { GS.depthTest = true; }
void rlDisableDepthTest(void) { GS.depthTest = false; }
void rlEnableDepthMask(void) { GS.depthMask = true; }
void rlDisableDepthMask(void) { GS.depthMask = false; }
void rlEnableBackfaceCulling(void) { GS.cull = true; }
void rlDisableBackfaceCulling(void) { GS.cull = false; }
void rlColorMask(bool r, bool g, bool b, bool a) { GS.colorMask[0] = r; GS.colorMask[1] = g; GS.colorMask[2] = b; GS.colorMask[3] = a; }
void rlSetCullFace(int) {}
void rlEnableScissorTest(void) { GS.scissor = true; }
void rlDisableScissorTest(void) { GS.scissor = false; }
void rlScissor(int x, int y, int w, int h) { GS.scX = x; GS.scY = y; GS.scW = w; GS.scH = h; }
void rlEnableWireMode(void) { GS.wire = true; }
void rlEnablePointMode(void) {}
void rlDisableWireMode(void) { GS.wire = false; }
void rlSetLineWidth(float w) { GS.lineWidth = w; }
float rlGetLineWidth(void) { return GS.lineWidth; }
void rlEnableSmoothLines(void) {}
void rlDisableSmoothLines(void) {}
void rlEnableStereoRender(void) {}
void rlDisableStereoRender(void) {}
bool rlIsStereoRenderEnabled(void) { return false; }
void rlClearColor(unsigned char r, unsigned char g, unsigned char b, unsigned char a) {
    GS.clear[0] = r/255.f; GS.clear[1] = g/255.f; GS.clear[2] = b/255.f; GS.clear[3] = a/255.f;
}
void rlClearScreenBuffers(void) {
    if (!gReady) return;
    int w, h;
    bgfx::FrameBufferHandle fb = targetOf(GS.fbo, w, h);
    uint16_t v = newView();
    bgfx::setViewFrameBuffer(v, fb);
    // OpenGL clears the whole picture (not just the viewport), within the scissor box if it's on
    uint16_t r[4] = {0, 0, (uint16_t)w, (uint16_t)h};
    if (GS.scissor) toTopLeft(GS.scX, GS.scY, GS.scW, GS.scH, h, false, r);
    bgfx::setViewRect(v, r[0], r[1], r[2], r[3]);
    uint32_t rgba = ((uint32_t)(GS.clear[0]*255.f + 0.5f) << 24) | ((uint32_t)(GS.clear[1]*255.f + 0.5f) << 16) |
                    ((uint32_t)(GS.clear[2]*255.f + 0.5f) << 8) | (uint32_t)(GS.clear[3]*255.f + 0.5f);
    bgfx::setViewClear(v, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH | BGFX_CLEAR_STENCIL, rgba, 1.0f, 0);
    if (dbgFrame()) logf("  clear %08x", rgba);
    bgfx::touch(v);
    gViewOpen = false;
}
void rlCheckErrors(void) {}
void rlSetBlendMode(int mode) {
    if (GS.blendMode != mode || ((mode == RL_BLEND_CUSTOM || mode == RL_BLEND_CUSTOM_SEPARATE) && GS.customModified)) {
        rlDrawRenderBatchActive();
        GS.blendMode = mode;
        setBlendState();
        GS.customModified = false;
    }
}
void rlSetBlendFactors(int s, int d, int e) {
    if (GS.bSrc != s || GS.bDst != d || GS.bEq != e) { GS.bSrc = s; GS.bDst = d; GS.bEq = e; GS.customModified = true; }
}
void rlSetBlendFactorsSeparate(int sr, int dr, int sa, int da, int er, int ea) {
    GS.bSrcRGB = sr; GS.bDstRGB = dr; GS.bSrcA = sa; GS.bDstA = da; GS.bEqRGB = er; GS.bEqA = ea; GS.customModified = true;
}

// ---- init
void rlglInit(int width, int height) {
    unsigned char px[4] = {255, 255, 255, 255};
    gWhite = rlLoadTexture(px, 1, 1, RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, 1);
    RL.defaultShader = gReady ? loadProgram("default", "default") : 0;
    for (int i = 0; i < RL_MAX_SHADER_LOCATIONS; i++) RL.defaultLocs[i] = -1;
    RL.defaultLocs[RL_SHADER_LOC_VERTEX_POSITION] = 0;
    RL.defaultLocs[RL_SHADER_LOC_VERTEX_TEXCOORD01] = 1;
    RL.defaultLocs[RL_SHADER_LOC_VERTEX_COLOR] = 3;
    RL.defaultLocs[RL_SHADER_LOC_MATRIX_MVP] = rlGetLocationUniform(RL.defaultShader, "mvp");
    RL.defaultLocs[RL_SHADER_LOC_COLOR_DIFFUSE] = rlGetLocationUniform(RL.defaultShader, "colDiffuse");
    RL.defaultLocs[RL_SHADER_LOC_MAP_DIFFUSE] = rlGetLocationUniform(RL.defaultShader, "texture0");
    gPresentProg = gReady ? loadProgram("default", "present") : 0;
    RL.shader = RL.defaultShader;
    RL.shaderLocs = RL.defaultLocs;
    for (int i = 0; i < MAX_STACK; i++) RL.stack[i] = ident();
    RL.transform = RL.projection = RL.modelview = ident();
    RL.current = &RL.modelview;
    RL.verts.reserve(BATCH_VERTS);
    batchReset();
    for (auto& a : GS.attrDefault) { a[0] = a[1] = a[2] = 0; a[3] = 1; }
    GS.depthTest = false; GS.blend = true; GS.cull = true;
    GS.blendMode = RL_BLEND_ALPHA; setBlendState();
    RL.fbW = width; RL.fbH = height;
    GS.vpX = 0; GS.vpY = 0; GS.vpW = width; GS.vpH = height;
    rlClearScreenBuffers();
}
void rlglClose(void) {
    if (!gReady) return;
    for (auto& t : gTex) if (t.used && bgfx::isValid(t.h)) bgfx::destroy(t.h);
    for (auto& f : gFbo) if (f.used && bgfx::isValid(f.h)) bgfx::destroy(f.h);
    for (auto& v : gVao) { if (v.used && bgfx::isValid(v.vb)) bgfx::destroy(v.vb); if (v.used && bgfx::isValid(v.ib)) bgfx::destroy(v.ib); }
    for (auto& p : gProg) if (p.used && bgfx::isValid(p.h)) bgfx::destroy(p.h);
    if (bgfx::isValid(gScreen)) bgfx::destroy(gScreen);
    if (bgfx::isValid(gClipFix)) bgfx::destroy(gClipFix);
    bgfx::shutdown();
    gReady = false;
}
void rlLoadExtensions(void*) {}
int rlGetVersion(void) { return RL_OPENGL_33; }
void rlSetFramebufferWidth(int w) { RL.fbW = w; }
int rlGetFramebufferWidth(void) { return RL.fbW; }
void rlSetFramebufferHeight(int h) { RL.fbH = h; }
int rlGetFramebufferHeight(void) { return RL.fbH; }
unsigned int rlGetTextureIdDefault(void) { return gWhite; }
unsigned int rlGetShaderIdDefault(void) { return RL.defaultShader; }
int* rlGetShaderLocsDefault(void) { return RL.defaultLocs; }

// ---- vertex buffers
unsigned int rlLoadVertexArray(void) { return newSlot(gVao); }
unsigned int rlLoadVertexBuffer(const void* buffer, int size, bool dynamic) {
    unsigned id = newSlot(gVbo);
    Vbo& b = gVbo[id];
    b.dynamic = dynamic;
    b.data.assign((size_t)std::max(size, 0), 0);
    if (buffer && size > 0) std::memcpy(b.data.data(), buffer, (size_t)size);
    GS.arrayBuffer = id;
    return id;
}
unsigned int rlLoadVertexBufferElement(const void* buffer, int size, bool dynamic) {
    unsigned id = rlLoadVertexBuffer(buffer, size, dynamic);
    if (Vao* v = get(gVao, GS.vao)) v->ebo = id;
    return id;
}
void rlUpdateVertexBuffer(unsigned int id, const void* data, int size, int offset) {
    Vbo* b = get(gVbo, id);
    if (!b || !data || size <= 0) return;
    if ((size_t)(offset + size) > b->data.size()) b->data.resize((size_t)(offset + size));
    std::memcpy(b->data.data() + offset, data, (size_t)size);
    b->version++;
}
void rlUpdateVertexBufferElements(unsigned int id, const void* data, int size, int offset) { rlUpdateVertexBuffer(id, data, size, offset); }
void rlUnloadVertexArray(unsigned int id) {
    Vao* v = get(gVao, id);
    if (!v) return;
    if (bgfx::isValid(v->vb)) bgfx::destroy(v->vb);
    if (bgfx::isValid(v->ib)) bgfx::destroy(v->ib);
    v->used = false;
    if (GS.vao == id) GS.vao = 0;
}
void rlUnloadVertexBuffer(unsigned int id) { if (Vbo* b = get(gVbo, id)) { b->used = false; b->data.clear(); b->data.shrink_to_fit(); } }
bool rlEnableVertexArray(unsigned int id) { GS.vao = id; return get(gVao, id) != nullptr; }
void rlDisableVertexArray(void) { GS.vao = 0; }
void rlEnableVertexBuffer(unsigned int id) { GS.arrayBuffer = id; }
void rlDisableVertexBuffer(void) { GS.arrayBuffer = 0; }
void rlEnableVertexBufferElement(unsigned int id) { if (Vao* v = get(gVao, GS.vao)) v->ebo = id; else if (gVao[0].used || true) gVao[0].ebo = id; }
void rlDisableVertexBufferElement(void) { if (Vao* v = get(gVao, GS.vao)) v->ebo = 0; }
Vao& curVao() { Vao* v = get(gVao, GS.vao); return v ? *v : gVao[0]; }
void rlEnableVertexAttribute(unsigned int i) { if (i < 8) curVao().a[i].on = true; }
void rlDisableVertexAttribute(unsigned int i) { if (i < 8) curVao().a[i].on = false; }
void rlSetVertexAttribute(unsigned int i, int comp, int type, bool norm, int stride, int offset) {
    if (i >= 8) return;
    Attr& a = curVao().a[i];
    a.vbo = GS.arrayBuffer; a.comp = comp; a.type = type; a.norm = norm; a.stride = stride; a.offset = offset;
}
void rlSetVertexAttributeDivisor(unsigned int, int) {}
void rlSetVertexAttributeDefault(int loc, const void* value, int type, int count) {
    if (loc < 0 || loc >= 8 || !value) return;
    const float* f = (const float*)value;
    int n = type == RL_SHADER_ATTRIB_FLOAT ? 1 : type == RL_SHADER_ATTRIB_VEC2 ? 2 : type == RL_SHADER_ATTRIB_VEC3 ? 3 : 4;
    (void)count;
    for (int k = 0; k < n; k++) GS.attrDefault[loc][k] = f[k];
}
void rlEnableStatePointer(int, void*) {}
void rlDisableStatePointer(int) {}


} // extern "C"

namespace {
// read attribute i of vertex v as up to 4 floats (colours as 0..1)
void readAttr(const Attr& a, const Vbo& b, int v, float out[4]) {
    int sz = a.type == RL_UNSIGNED_BYTE ? 1 : 4;
    int stride = a.stride ? a.stride : a.comp * sz;
    size_t off = (size_t)a.offset + (size_t)v * stride;
    if (off + (size_t)a.comp * sz > b.data.size()) return;
    const uint8_t* p = b.data.data() + off;
    for (int k = 0; k < a.comp && k < 4; k++) {
        if (a.type == RL_UNSIGNED_BYTE) out[k] = a.norm ? p[k] / 255.0f : (float)p[k];
        else { float f; std::memcpy(&f, p + k * 4, 4); out[k] = f; }
    }
}
int vertexCountOf(const Vao& V) {
    const Attr& a = V.a[0];
    const Vbo* b = (a.on && a.vbo < gVbo.size() && gVbo[a.vbo].used) ? &gVbo[a.vbo] : nullptr;
    if (!b) return 0;
    int stride = a.stride ? a.stride : a.comp * (a.type == RL_UNSIGNED_BYTE ? 1 : 4);
    return stride ? (int)((b->data.size() - a.offset) / stride) : 0;
}
// the VAO's buffers interleaved into the one layout the shaders take; kept until a buffer changes
bool buildVao(Vao& V) {
    uint64_t stamp = 1469598103934665603ull;
    for (int i = 0; i < 6; i++) {
        const Attr& a = V.a[i];
        uint64_t k = a.on ? ((uint64_t)a.vbo << 32) ^ (a.vbo < gVbo.size() ? gVbo[a.vbo].version : 0) ^ ((uint64_t)a.offset << 16) : 0;
        stamp = (stamp ^ (k + (uint64_t)i * 0x9e3779b97f4a7c15ull)) * 1099511628211ull;
    }
    for (int i = 0; i < 4; i++) for (int k = 0; k < 4; k++) { uint32_t f; std::memcpy(&f, &GS.attrDefault[i][k], 4); stamp = (stamp ^ f) * 1099511628211ull; }
    if (bgfx::isValid(V.vb) && stamp == V.vbStamp) return true;
    int n = vertexCountOf(V);
    if (n <= 0) return false;
    if (bgfx::isValid(V.vb)) bgfx::destroy(V.vb);
    const bgfx::Memory* m = bgfx::alloc((uint32_t)(n * sizeof(BVert)));
    BVert* out = (BVert*)m->data;
    const int map[4] = {0, 2, 1, 3};   // position, normal, texcoord, colour (raylib's attribute numbers)
    for (int v = 0; v < n; v++) {
        float f[4][4];
        for (int s = 0; s < 4; s++) {
            int ai = map[s];
            for (int k = 0; k < 4; k++) f[s][k] = GS.attrDefault[ai][k];
            const Attr& a = V.a[ai];
            if (a.on && a.vbo < gVbo.size() && gVbo[a.vbo].used) {
                if (s == 3 && a.type != RL_UNSIGNED_BYTE) f[s][3] = 1;
                readAttr(a, gVbo[a.vbo], v, f[s]);
            }
        }
        auto c = [](float x) { return (uint32_t)std::clamp((int)(x * 255.0f + 0.5f), 0, 255); };
        out[v] = {f[0][0], f[0][1], f[0][2], f[1][0], f[1][1], f[1][2], f[2][0], f[2][1],
                  c(f[3][0]) | (c(f[3][1]) << 8) | (c(f[3][2]) << 16) | (c(f[3][3]) << 24)};
    }
    V.vb = bgfx::createVertexBuffer(m, gLayout);
    V.vbStamp = stamp;
    V.vbCount = n;
    return true;
}
bool buildIndices(Vao& V) {
    Vbo* e = get(gVbo, V.ebo);
    if (!e || e->data.empty()) return false;
    uint64_t stamp = ((uint64_t)V.ebo << 32) ^ e->version;
    if (bgfx::isValid(V.ib) && stamp == V.ibStamp) return true;
    if (bgfx::isValid(V.ib)) bgfx::destroy(V.ib);
    V.ib = bgfx::createIndexBuffer(bgfx::copy(e->data.data(), (uint32_t)e->data.size()));
    V.ibStamp = stamp;
    return true;
}
void drawArrays(int offset, int count, bool indexed, uint32_t first) {
    static bool dbg = std::getenv("GFX2_DEBUG") != nullptr;
    static int said = 0;
    auto why = [&](const char* w) { if (dbg && said < 20) { said++; logf("mesh draw skipped: %s (program %u, vao %u, count %d)", w, GS.program, GS.vao, count); } };
    if (!gReady || count <= 0) return why("nothing");
    Prog* P = get(gProg, GS.program);
    if (!P) return why("no program");
    Vao& V = curVao();
    if (!buildVao(V)) return why("no vertices");
    if (indexed && !buildIndices(V)) return why("no indices");
    ensureView();
        logf("mesh draw: prog %s/%s verts %d count %d indexed %d view %d vp %d,%d %dx%d depth %d cull %d", P->vsName.c_str(), P->fsName.c_str(), V.vbCount, count, indexed, gCur, GS.vpX, GS.vpY, GS.vpW, GS.vpH, GS.depthTest, GS.cull);
    }
    setProgramInputs(*P, 0, false);
    setClipFix(false);
    setScissorFor();
    if (indexed) {
        bgfx::setVertexBuffer(0, V.vb);
        bgfx::setIndexBuffer(V.ib, first, (uint32_t)count);
    } else bgfx::setVertexBuffer(0, V.vb, (uint32_t)offset, (uint32_t)std::min(count, V.vbCount - offset));
    bgfx::setState(drawState(false));
    bgfx::submit(gCur, P->h);
    if (dbgFrame()) logf("  mesh %s/%s n %d", P->vsName.c_str(), P->fsName.c_str(), count);
}
}  // namespace

extern "C" {
void rlDrawVertexArray(int offset, int count) { drawArrays(offset, count, false, 0); }
void rlDrawVertexArrayElements(int offset, int count, const void* buffer) {
    drawArrays(0, count, true, (uint32_t)(offset + (int)((uintptr_t)buffer / 2)));
}
void rlDrawVertexArrayInstanced(int offset, int count, int) { rlDrawVertexArray(offset, count); }
void rlDrawVertexArrayElementsInstanced(int offset, int count, const void* buffer, int) { rlDrawVertexArrayElements(offset, count, buffer); }

// ---- textures
unsigned int rlLoadTexture(const void* data, int width, int height, int format, int mipmapCount) {
    unsigned id = newSlot(gTex);
    Tex& t = gTex[id];
    t.w = std::max(width, 1); t.hgt = std::max(height, 1); t.format = format;
    if (!gReady) return id;
    makeTex(t, data, mipmapCount);
    if (mipmapCount > 1) { t.magF = RL_TEXTURE_FILTER_LINEAR; t.minF = RL_TEXTURE_FILTER_MIP_LINEAR; }
    return id;
}
unsigned int rlLoadTextureDepth(int width, int height, bool useRenderBuffer) {
    unsigned id = newSlot(gTex);
    Tex& t = gTex[id];
    t.w = std::max(width, 1); t.hgt = std::max(height, 1); t.depth = true; t.writeOnly = useRenderBuffer;
    t.wrapS = t.wrapT = RL_TEXTURE_WRAP_CLAMP;
    if (gReady) makeTex(t, nullptr, 1);
    return id;
}
unsigned int rlLoadTextureCubemap(const void*, int, int, int) { return 0; }
void rlUpdateTexture(unsigned int id, int x, int y, int w, int h, int format, const void* data) {
    Tex* t = get(gTex, id);
    if (!t || !data || !gReady) return;
    bgfx::TextureFormat::Enum fmt;
    std::vector<uint8_t> px;
    if (!convertTo(px, data, w, h, format, fmt)) return;
    if (t->rt) return;   // (render targets are drawn into, not filled)
    if (fmt != t->fmt) {
        if (x == 0 && y == 0 && w == t->w && h == t->hgt) { t->format = format; makeTex(*t, data, 1); }
        return;
    }
    if (fmt == bgfx::TextureFormat::RGBA8 && t->rgba.size() == (size_t)t->w * t->hgt * 4)
        for (int r = 0; r < h; r++) std::memcpy(t->rgba.data() + ((size_t)(y + r) * t->w + x) * 4, px.data() + (size_t)r * w * 4, (size_t)w * 4);
    bgfx::updateTexture2D(t->h, 0, 0, (uint16_t)x, (uint16_t)y, (uint16_t)w, (uint16_t)h, bgfx::copy(px.data(), (uint32_t)px.size()));
}
void rlGetGlTextureFormats(int, unsigned int* a, unsigned int* b, unsigned int* c) { if (a) *a = 0; if (b) *b = 0; if (c) *c = 0; }
const char* rlGetPixelFormatName(unsigned int format) {
    static const char* names[] = {"UNKNOWN", "GRAYSCALE", "GRAY_ALPHA", "R5G6B5", "R8G8B8", "R5G5B5A1", "R4G4B4A4", "R8G8B8A8",
                                  "R32", "R32G32B32", "R32G32B32A32", "R16", "R16G16B16", "R16G16B16A16"};
    return format < sizeof(names) / sizeof(names[0]) ? names[format] : "COMPRESSED";
}
void rlUnloadTexture(unsigned int id) {
    Tex* t = get(gTex, id);
    if (!t) return;
    if (bgfx::isValid(t->h)) bgfx::destroy(t->h);
    t->used = false; t->rgba.clear(); t->rgba.shrink_to_fit();
    for (auto& f : gFbo) if (f.used && (f.color == id || f.depth == id)) { if (f.color == id) f.color = 0; if (f.depth == id) f.depth = 0; f.dirty = true; }
}
void rlGenTextureMipmaps(unsigned int id, int width, int height, int, int* mipmaps) {
    Tex* t = get(gTex, id);
    int levels = 1 + (int)std::floor(std::log((double)std::max(width, height)) / std::log(2.0));
    if (!t || t->rgba.empty() || !gReady || t->rt) { if (mipmaps) *mipmaps = t ? t->mips : 1; return; }
    std::vector<std::vector<uint8_t>> lv{t->rgba, halve(t->rgba, t->w, t->hgt)};
    if (bgfx::isValid(t->h)) bgfx::destroy(t->h);
    t->fmt = bgfx::TextureFormat::RGBA8;
    uploadLevels(*t, lv, 0);
    if (mipmaps) *mipmaps = levels;
}
void* rlReadTexturePixels(unsigned int id, int width, int height, int) {
    Tex* t = get(gTex, id);
    size_t n = (size_t)width * height * 4;
    void* p = std::calloc(n ? n : 4, 1);
    if (t && t->rgba.size() == n) std::memcpy(p, t->rgba.data(), n);
    return p;
}
// the game's picture as it stands, top row first (TakeScreenshot)
unsigned char* rlReadScreenPixels(int width, int height) {
    size_t n = (size_t)width * height * 4;
    unsigned char* out = (unsigned char*)std::calloc(n ? n : 4, 1);
    if (!gReady || !bgfx::isValid(gScreen)) return out;
    rlDrawRenderBatchActive();
    // copied into a plain picture first (the screen may be multisampled), then read back
    bgfx::TextureHandle plain = bgfx::createTexture2D((uint16_t)gScreenW, (uint16_t)gScreenH, false, 1, bgfx::TextureFormat::RGBA8, BGFX_TEXTURE_RT | BGFX_TEXTURE_BLIT_DST);
    bgfx::FrameBufferHandle pf = bgfx::createFrameBuffer(1, &plain, false);
    bgfx::TextureHandle rb = bgfx::createTexture2D((uint16_t)gScreenW, (uint16_t)gScreenH, false, 1, bgfx::TextureFormat::RGBA8, BGFX_TEXTURE_BLIT_DST | BGFX_TEXTURE_READ_BACK);
    uint16_t v = newView();
    bgfx::setViewFrameBuffer(v, pf);
    bgfx::setViewRect(v, 0, 0, (uint16_t)gScreenW, (uint16_t)gScreenH);
    bgfx::touch(v);
    // (the copy keeps the picture's own row order: drawn as an offscreen target, flipped like the game's draws)
    {
        static int show = std::getenv("GFX2_SHOWTEX") ? std::atoi(std::getenv("GFX2_SHOWTEX")) : 0;
        Tex* t = show ? get(gTex, (unsigned)show) : nullptr;
        drawFullscreen(v, t && bgfx::isValid(t->h) ? t->h : gScreenColor, false);
    }
    uint16_t vb = newView();
    bgfx::TextureRegion dst, src;
    dst.init(rb); src.init(plain);
    bgfx::blit(vb, dst, src);
    std::vector<uint8_t> buf((size_t)gScreenW * gScreenH * 4);
    bgfx::TextureRegion rr; rr.init(rb);
    uint32_t ready = bgfx::read(rr, buf.data());
    uint32_t f = 0;
    for (int guard = 0; guard < 10 && f < ready; guard++) f = bgfx::frame();
    gView = 0; gViewOpen = false;
    bgfx::destroy(pf); bgfx::destroy(plain); bgfx::destroy(rb);
    // memory row 0 is the bottom of the picture (as OpenGL's): flip to top first
    for (int y = 0; y < height && y < gScreenH; y++) {
        const uint8_t* src = buf.data() + (size_t)(gScreenH - 1 - y) * gScreenW * 4;
        std::memcpy(out + (size_t)y * width * 4, src, (size_t)std::min(width, gScreenW) * 4);
        for (int x = 0; x < width; x++) out[((size_t)y * width + x) * 4 + 3] = 255;
    }
    return out;
}

// ---- framebuffers
unsigned int rlLoadFramebuffer(void) { return newSlot(gFbo); }
void rlFramebufferAttach(unsigned int fbo, unsigned int tex, int attachType, int, int) {
    Fbo* F = get(gFbo, fbo);
    if (!F) return;
    if (attachType == RL_ATTACHMENT_DEPTH || attachType == RL_ATTACHMENT_STENCIL) F->depth = tex;
    else if (attachType == RL_ATTACHMENT_COLOR_CHANNEL0) F->color = tex;
    F->dirty = true;
    if (GS.fbo == fbo) gViewOpen = false;
}
bool rlFramebufferComplete(unsigned int id) { return get(gFbo, id) != nullptr; }
void rlUnloadFramebuffer(unsigned int id) {
    Fbo* F = get(gFbo, id);
    if (!F) return;
    if (bgfx::isValid(F->h)) bgfx::destroy(F->h);
    unsigned d = F->depth;
    F->used = false;
    if (d) rlUnloadTexture(d);   // (as rlgl does: the depth goes with the framebuffer)
    if (GS.fbo == id) { GS.fbo = 0; gViewOpen = false; }
}

// ---- shaders
unsigned int rlLoadShaderCode(const char* vsCode, const char* fsCode) {
    if (!gReady) return 0;
    std::string vs = markerOf(vsCode, "default"), fs = markerOf(fsCode, "default");
    if (vs.empty() || fs.empty()) {
        logf("a shader without a @gfx2 marker: drawn with the default one");
        return RL.defaultShader;
    }
    unsigned id = loadProgram(vs, fs);
    return id ? id : RL.defaultShader;
}
unsigned int rlCompileShader(const char*, int) { return 0; }
unsigned int rlLoadShaderProgram(unsigned int, unsigned int) { return 0; }
void rlUnloadShaderProgram(unsigned int) {}   // (programs are shared and kept: the game loads each once)
int rlGetLocationUniform(unsigned int shaderId, const char* name) {
    Prog* P = get(gProg, shaderId);
    if (!P || !name) return -1;
    for (size_t i = 0; i < P->unis.size(); i++) if (P->unis[i].name == name) return (int)((shaderId << 10) | i);
    return -1;
}
int rlGetLocationAttrib(unsigned int, const char* name) {
    if (!name) return -1;
    std::string n = name;
    if (n == "vertexPosition") return 0;
    if (n == "vertexTexCoord") return 1;
    if (n == "vertexNormal") return 2;
    if (n == "vertexColor") return 3;
    if (n == "vertexTangent") return 4;
    if (n == "vertexTexCoord2") return 5;
    return -1;
}
void rlSetUniform(int loc, const void* value, int type, int count) {
    Uni* u = uniAt(loc);
    if (!u || !value) return;
    if (u->type == bgfx::UniformType::Sampler) { u->unit = ((const int*)value)[0]; return; }
    if (u->type != bgfx::UniformType::Vec4) return;
    int comps = 1; bool ints = false;
    switch (type) {
    case RL_SHADER_UNIFORM_FLOAT: comps = 1; break;
    case RL_SHADER_UNIFORM_VEC2: comps = 2; break;
    case RL_SHADER_UNIFORM_VEC3: comps = 3; break;
    case RL_SHADER_UNIFORM_VEC4: comps = 4; break;
    case RL_SHADER_UNIFORM_INT: case RL_SHADER_UNIFORM_SAMPLER2D: comps = 1; ints = true; break;
    case RL_SHADER_UNIFORM_IVEC2: comps = 2; ints = true; break;
    case RL_SHADER_UNIFORM_IVEC3: comps = 3; ints = true; break;
    case RL_SHADER_UNIFORM_IVEC4: comps = 4; ints = true; break;
    default: comps = 1; ints = true; break;   // (unsigned: the game has none)
    }
    for (int i = 0; i < count && i < u->num; i++)
        for (int k = 0; k < comps; k++)
            u->val[i * 4 + k] = ints ? (float)((const int*)value)[i * comps + k] : ((const float*)value)[i * comps + k];
}
void rlSetUniformMatrix(int loc, Matrix mat) { setMatrixAt(loc, mat); }
void rlSetUniformMatrices(int loc, const Matrix* m, int count) {
    Uni* u = uniAt(loc);
    if (!u || u->type != bgfx::UniformType::Mat4) return;
    for (int i = 0; i < count && i < u->num; i++) toFloats(m[i], u->val.data() + i * 16);
}
void rlSetUniformSampler(int loc, unsigned int textureId) {
    Uni* u = uniAt(loc);
    if (!u) return;
    for (int i = 0; i < 4; i++) if (RL.activeTex[i] == textureId) { u->unit = 1 + i; return; }
    for (int i = 0; i < 4; i++) if (RL.activeTex[i] == 0) { u->unit = 1 + i; RL.activeTex[i] = textureId; return; }
}
void rlSetShader(unsigned int id, int* locs) {
    if (RL.shader != id) {
        rlDrawRenderBatchActive();
        RL.shader = id;
        RL.shaderLocs = locs;
    }
}
unsigned int rlLoadComputeShaderProgram(unsigned int) { return 0; }
void rlComputeShaderDispatch(unsigned int, unsigned int, unsigned int) {}
unsigned int rlLoadShaderBuffer(unsigned int, const void*, int) { return 0; }
void rlUnloadShaderBuffer(unsigned int) {}
void rlUpdateShaderBuffer(unsigned int, const void*, unsigned int, unsigned int) {}
void rlBindShaderBuffer(unsigned int, unsigned int) {}
void rlReadShaderBuffer(unsigned int, void*, unsigned int, unsigned int) {}
void rlCopyShaderBuffer(unsigned int, unsigned int, unsigned int, unsigned int, unsigned int) {}
unsigned int rlGetShaderBufferSize(unsigned int) { return 0; }
void rlBindImageTexture(unsigned int, unsigned int, int, bool) {}

// ---- matrices
Matrix rlGetMatrixModelview(void) { return RL.modelview; }
Matrix rlGetMatrixProjection(void) { return RL.projection; }
Matrix rlGetMatrixTransform(void) { return RL.transform; }   // (as rlgl: the push/pop transform only)
Matrix rlGetMatrixProjectionStereo(int) { return RL.projection; }
Matrix rlGetMatrixViewOffsetStereo(int) { return ident(); }
void rlSetMatrixProjection(Matrix p) { RL.projection = p; }
void rlSetMatrixModelview(Matrix v) { RL.modelview = v; }
void rlSetMatrixProjectionStereo(Matrix, Matrix) {}
void rlSetMatrixViewOffsetStereo(Matrix, Matrix) {}
void rlLoadDrawCube(void) {}
void rlLoadDrawQuad(void) {}

}  // extern "C"
