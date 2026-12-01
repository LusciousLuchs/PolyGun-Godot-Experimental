// Gunsmith3D - the new graphics engine's first test (bgfx; Vulkan, Direct3D 12 or OpenGL): a window of our own (GLFW),
// the engine started on the chosen backend, and a box lit by the new lit shader. Proves the build, the shaders and the
// backend on each system before the game's screens move over.
//   gunsmith3d_gfx2probe [vulkan|d3d12|opengl] [--frames N] [--shot file.png]
#include <bgfx/bgfx.h>
#include <bx/math.h>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#if defined(_WIN32)
#define GLFW_EXPOSE_NATIVE_WIN32
#else
#define GLFW_EXPOSE_NATIVE_X11
#endif
#include <GLFW/glfw3native.h>

#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>
#include <vector>

#include "shaders/gen/vs_lit_vk.h"
#include "shaders/gen/fs_lit_vk.h"
#include "shaders/gen/vs_lit_gl.h"
#include "shaders/gen/fs_lit_gl.h"
#include "shaders/gen/vs_lit_dx.h"
#include "shaders/gen/fs_lit_dx.h"

namespace {
struct Vtx { float x, y, z, nx, ny, nz; uint32_t abgr; };

bgfx::ShaderHandle shaderFor(bool vertex) {
    const uint8_t* p = nullptr; uint32_t n = 0;
    switch (bgfx::getRendererType()) {
    case bgfx::RendererType::Vulkan: p = vertex ? vs_lit_vk : fs_lit_vk; n = vertex ? sizeof(vs_lit_vk) : sizeof(fs_lit_vk); break;
    case bgfx::RendererType::Direct3D12: p = vertex ? vs_lit_dx : fs_lit_dx; n = vertex ? sizeof(vs_lit_dx) : sizeof(fs_lit_dx); break;
    default: p = vertex ? vs_lit_gl : fs_lit_gl; n = vertex ? sizeof(vs_lit_gl) : sizeof(fs_lit_gl); break;
    }
    return bgfx::createShader(bgfx::makeRef(p, n));
}

// the screenshot comes back from the GPU through this
struct Shots : bgfx::CallbackI {
    std::string file;
    bool saved = false;
    void fatal(const char* f, uint16_t l, bgfx::Fatal::Enum, const char* s) override { std::fprintf(stderr, "FATAL %s:%d %s\n", f, l, s); std::exit(1); }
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
    void screenShot(const char*, uint32_t w, uint32_t h, uint32_t pitch, bgfx::TextureFormat::Enum, const void* data, uint32_t, bool yflip) override {
        // a plain PPM: no image library needed for the test
        FILE* f = std::fopen(file.c_str(), "wb");
        if (!f) return;
        std::fprintf(f, "P6\n%u %u\n255\n", w, h);
        const uint8_t* px = (const uint8_t*)data;
        std::vector<uint8_t> row(w * 3);
        for (uint32_t y = 0; y < h; y++) {
            const uint8_t* src = px + (yflip ? (h - 1 - y) : y) * pitch;
            for (uint32_t x = 0; x < w; x++) { row[x * 3] = src[x * 4 + 2]; row[x * 3 + 1] = src[x * 4 + 1]; row[x * 3 + 2] = src[x * 4]; }   // (BGRA)
            std::fwrite(row.data(), 1, row.size(), f);
        }
        std::fclose(f);
        saved = true;
    }
};
}  // namespace

int main(int argc, char** argv) {
    bgfx::RendererType::Enum want = bgfx::RendererType::Vulkan;
    int frames = 0;
    Shots shots;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "opengl") want = bgfx::RendererType::OpenGL;
        else if (a == "d3d12") want = bgfx::RendererType::Direct3D12;
        else if (a == "vulkan") want = bgfx::RendererType::Vulkan;
        else if (a == "--frames" && i + 1 < argc) frames = std::atoi(argv[++i]);
        else if (a == "--shot" && i + 1 < argc) shots.file = argv[++i];
    }
    if (!glfwInit()) { std::fprintf(stderr, "no window system\n"); return 1; }
    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);   // (the engine makes its own Vulkan/D3D/GL context)
    const int W = 1280, H = 720;
    GLFWwindow* win = glfwCreateWindow(W, H, "Gunsmith3D - new engine test", nullptr, nullptr);
    if (!win) { std::fprintf(stderr, "no window\n"); return 1; }
    bgfx::renderFrame();   // (single-threaded: the engine renders on this thread)
    bgfx::Init init;
    init.type = want;
    init.callback = &shots;
#if defined(_WIN32)
    init.swapChain.nwh = glfwGetWin32Window(win);
#else
    init.swapChain.ndt = glfwGetX11Display();
    init.swapChain.nwh = (void*)(uintptr_t)glfwGetX11Window(win);
    init.platformData.type = bgfx::NativeWindowHandleType::Default;
#endif
    init.swapChain.width = W; init.swapChain.height = H;
    init.reset = BGFX_RESET_VSYNC | BGFX_RESET_MSAA_X4;
    init.fallback = true;   // (a backend that won't start: the next one)
    if (!bgfx::init(init)) { std::fprintf(stderr, "the engine didn't start on %s\n", bgfx::getRendererName(want)); return 1; }
    std::printf("engine: %s\n", bgfx::getRendererName(bgfx::getRendererType()));
    glfwSetWindowTitle(win, (std::string("Gunsmith3D new engine test - running on ") + bgfx::getRendererName(bgfx::getRendererType())).c_str());
    std::fflush(stdout);

    bgfx::VertexLayout layout;
    layout.begin().add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float).add(bgfx::Attrib::Normal, 3, bgfx::AttribType::Float)
          .add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true).end();
    // a box: six faces, each its own four corners (flat normals)
    std::vector<Vtx> v; std::vector<uint16_t> idx;
    const float n6[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    for (auto& n : n6) {
        float ux = n[1] != 0 || n[2] != 0 ? 1.f : 0.f, uy = n[0] != 0 ? 1.f : 0.f, uz = 0;
        float vx = n[1] * uz - n[2] * uy, vy = n[2] * ux - n[0] * uz, vz = n[0] * uy - n[1] * ux;
        uint16_t b = (uint16_t)v.size();
        for (int k = 0; k < 4; k++) {
            float s = (k == 0 || k == 3) ? -1.f : 1.f, t = k < 2 ? -1.f : 1.f;
            v.push_back({n[0] + s * ux + t * vx, n[1] + s * uy + t * vy, n[2] + s * uz + t * vz, n[0], n[1], n[2], 0xffffffff});
        }
        idx.insert(idx.end(), {b, uint16_t(b + 1), uint16_t(b + 2), b, uint16_t(b + 2), uint16_t(b + 3)});
    }
    auto vb = bgfx::createVertexBuffer(bgfx::copy(v.data(), (uint32_t)(v.size() * sizeof(Vtx))), layout);
    auto ib = bgfx::createIndexBuffer(bgfx::copy(idx.data(), (uint32_t)(idx.size() * 2)));
    auto prog = bgfx::createProgram(shaderFor(true), shaderFor(false), true);
    auto uBase = bgfx::createUniform("u_base", bgfx::UniformType::Vec4), uSurf = bgfx::createUniform("u_surface", bgfx::UniformType::Vec4);
    auto uView = bgfx::createUniform("u_viewPos", bgfx::UniformType::Vec4), uLight = bgfx::createUniform("u_lightDir", bgfx::UniformType::Vec4);
    auto uLCol = bgfx::createUniform("u_lightCol", bgfx::UniformType::Vec4), uSky = bgfx::createUniform("u_ambSky", bgfx::UniformType::Vec4);
    auto uGnd = bgfx::createUniform("u_ambGround", bgfx::UniformType::Vec4);
    bgfx::setViewClear(0, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH, 0x1e2229ff, 1.0f, 0);

    for (int f = 0; !glfwWindowShouldClose(win) && (frames <= 0 || f < frames); f++) {
        glfwPollEvents();
        const bx::Vec3 eye{4.f, 3.f, -6.f}, at{0, 0, 0};
        float view[16], proj[16];
        bx::mtxLookAt(view, eye, at);
        bx::mtxProj(proj, 50.f, (float)W / H, 0.1f, 100.f, bgfx::getCaps()->homogeneousDepth);
        bgfx::setViewTransform(0, view, proj);
        bgfx::setViewRect(0, 0, 0, W, H);
        bgfx::touch(0);
        const float vp[4] = {eye.x, eye.y, eye.z, 0}, L[4] = {-0.42f, 0.85f, -0.55f, 0}, LC[4] = {1.0f, 0.96f, 0.9f, 0};
        const float sky[4] = {0.70f, 0.75f, 0.84f, 0}, gnd[4] = {0.42f, 0.41f, 0.40f, 0};
        bgfx::setUniform(uView, vp); bgfx::setUniform(uLight, L); bgfx::setUniform(uLCol, LC);
        bgfx::setUniform(uSky, sky); bgfx::setUniform(uGnd, gnd);
        struct Part { float x, sx, sy, sz, r, g, b, metal, rough; };
        const Part parts[] = {{-1.6f, 0.9f, 0.6f, 0.6f, 0.23f, 0.43f, 0.77f, 0.7f, 0.4f},   // a blue slide
                              {0.0f, 0.6f, 0.9f, 0.6f, 0.48f, 0.32f, 0.21f, 0.0f, 0.62f},   // a wooden grip
                              {1.6f, 0.9f, 0.4f, 0.6f, 0.84f, 0.66f, 0.31f, 1.0f, 0.28f}};  // a brass block
        for (auto& p : parts) {
            float mtx[16], s[16], t[16], rot[16];
            bx::mtxScale(s, p.sx, p.sy, p.sz);
            bx::mtxRotateY(rot, 0.4f + f * 0.01f);
            float sr[16]; bx::mtxMul(sr, s, rot);
            bx::mtxTranslate(t, p.x, 0, 0);
            bx::mtxMul(mtx, sr, t);
            bgfx::setTransform(mtx);
            const float base[4] = {p.r, p.g, p.b, 1}, surf[4] = {p.metal, p.rough, 1.3f, 0};
            bgfx::setUniform(uBase, base); bgfx::setUniform(uSurf, surf);
            bgfx::setVertexBuffer(0, vb); bgfx::setIndexBuffer(ib);
            bgfx::setState((BGFX_STATE_DEFAULT & ~BGFX_STATE_CULL_MASK) | BGFX_STATE_CULL_CCW);   // (the box is wound the other way)
            bgfx::submit(0, prog);
        }
        if (!shots.file.empty() && frames > 0 && f == frames - 3) bgfx::requestScreenShot(BGFX_INVALID_HANDLE, shots.file.c_str());
        bgfx::frame();
    }
    for (int k = 0; k < 3; k++) bgfx::frame();   // (let a requested screenshot come back)
    bgfx::destroy(prog); bgfx::destroy(vb); bgfx::destroy(ib);
    for (auto u : {uBase, uSurf, uView, uLight, uLCol, uSky, uGnd}) bgfx::destroy(u);
    bgfx::shutdown();
    glfwDestroyWindow(win);
    glfwTerminate();
    if (!shots.file.empty()) std::printf("screenshot %s\n", shots.saved ? "saved" : "not saved");
    return 0;
}
