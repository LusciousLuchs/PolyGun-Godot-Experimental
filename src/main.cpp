// Gunsmith3D - Gunsmith3D entry point: command line, window, main loop.
#include "app/radio.hpp"
#include "app/pose.hpp"
#include "app/app.hpp"
#include "app/energy.hpp"
#include "npcai.hpp"
#include "app/pieces.hpp"
#include "app/fitbench.hpp"
#include "app/npcedit.hpp"
#include "app/careermode.hpp"
#include "app/sysinfo.hpp"
#include "app/perf.hpp"
#include "app/keys.hpp"
#include "app/gfx.hpp"
#include "app/audio.hpp"
#include "app/view.hpp"
#include "app/editor.hpp"
#include "app/meshtool.hpp"
#include "app/render.hpp"
#include "app/ao.hpp"
#include "app/overlay.hpp"
#include "app/bench.hpp"
#include "app/input.hpp"
#include "app/reltest.hpp"
#include "app/settings.hpp"
#include "app/updater.hpp"
#include "app/shop3d.hpp"
#include "app/doors.hpp"
#include "app/paths.hpp"
#include "app/usertex.hpp"
#include "app/fonts.hpp"
#include "app/scene.hpp"
#include "app/mapedit.hpp"
#include "ui/ui.hpp"
#include "app/range.hpp"
#include "solver.hpp"
#include "version.hpp"
#include "imgui.h"
#include "rlImGui.h"
#include "rlgl.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>
#include <fstream>
#include <sstream>

// (screenshots) GUNSMITH_GLOWSIGHTS: three glowing sight dots on top of the gun, a front post and two rear dots
static void glowSightsForShots(Design& d) {
    if (!std::getenv("GUNSMITH_GLOWSIGHTS")) return;
    double x0 = 1e9, x1 = -1e9, top = 1e9;
    for (auto& b : d.bodies) if (!b.magazine) for (auto& p : b.pts) { x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); top = std::min(top, p.y); }
    auto dot = [&](const char* id, double x, double z) {
        BodyDef b; b.id = id; b.name = "Sight dot"; b.fixed = true; b.thick = 2.4; b.z = z; b.glows = true; b.glowLight = 0.8;
        b.pts = {{x - 1.2, top - 2.4}, {x + 1.2, top - 2.4}, {x + 1.2, top + 0.2}, {x - 1.2, top + 0.2}};
        d.bodies.push_back(b);
    };
    dot("glow_front", x1 - 8, 0); dot("glow_rear_l", x0 + 12, -3.2); dot("glow_rear_r", x0 + 12, 3.2);
}
int main(int argc, char** argv) {
    installCrashHandler();
    // command-line options for automated screenshots
    std::string presetArg, shotPath, selectArg, demo;
    bool meshDemo = false;
    bool perfArg = false, charArg = false;
    int frames = 0;
    bool trackDraft = false, carveTool = false;
    float camYaw = -100, camPitch = 0, camDist = -1;
    int selCarveArg = -1;
    bool fireArg = false, sideArg = false, testArg = false, designerArg = false;
    int poseArg = -1;
    int relArg = 0;
    bool menuArg = false, settingsArg = false, pauseArg = false, benchArg = false;
    int introArg = 0;
    bool solidArg = false;
    std::string rangeArg, fittingArg, rangeLoadout; bool rangeAim = false, careerArg = false;
    double rangeYaw = 0, rangePitch = 0, rangeArmor = 0; bool rangeShot = false;
    int settingsPage = 0;
    bool useSettings = false;
    std::string mapArg; bool walkArg = false, npcArg = false;
    bool tutListArg = false; int tutArg = 0;
    int magCapArg = 0; double magCurveArg = -999; std::string cartArg;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--version" || a == "-v") { std::printf("PolyGun %s\n", version::full()); return 0; }
        if (a == "--help" || a == "-h") {
            std::printf("PolyGun %s\n\nUsage: gunsmith3d [options]\n"
                        "  --preset NAME   go straight to the designer with an example (blowback, tilting, boltaction, single, longrecoil, blank)\n"
                        "  --test          go straight to the test bench\n"
                        "  --side          start in side view\n"
                        "  --version       print the version and exit\n", version::full());
            return 0;
        }
        auto next = [&]() { return i + 1 < argc ? std::string(argv[++i]) : std::string(); };
        if (a == "--preset") presetArg = next();
        else if (a == "--shot") shotPath = next();
        else if (a == "--frames") frames = std::atoi(next().c_str());
        else if (a == "--fire") fireArg = true;
        else if (a == "--test") testArg = true;
        else if (a == "--pose") { testArg = true; poseArg = std::atoi(next().c_str()); }  // (screenshots) the pose editor at hold N
        else if (a == "--side") sideArg = true;
        else if (a == "--select") selectArg = next();
        else if (a == "--trackdraft") trackDraft = true;
        else if (a == "--cutpick") A.cutPick = true;
        else if (a == "--fitting") fittingArg = next();
        else if (a == "--rangeloadout") rangeLoadout = next();   // (screenshots) this loadout on the range gun
        else if (a == "--rangeaim") rangeAim = true;
        else if (a == "--career") careerArg = true;   // (screenshots) career mode's office; GUNSMITH_CAREERTAB, GUNSMITH_CAREERRATE, GUNSMITH_CAREERDAYS             // (screenshots) aiming   // (screenshots) the fitting bench, with this loadout ("-" for none)   // (screenshots) "Pick cuts in the view" on
        else if (a == "--measure") {   // (screenshots) a measuring line from x1 y1 to x2 y2 (mm), kept shown
            double v[4]; for (double& k : v) k = std::atof(next().c_str());
            A.measureA = {v[0], v[1]}; A.measureB = {v[2], v[3]}; A.measured = A.measureKeep = true;
        }
        else if (a == "--carvetool") carveTool = true;
        else if (a == "--meshdemo") meshDemo = true;   // (screenshots) the selected part made a 3D mesh, its sides caved in
        else if (a == "--rotate") A.rotateMode = true;   // (screenshots) the top bar's Rotate
        else if (a == "--cam") { camYaw = std::atof(next().c_str()); camPitch = std::atof(next().c_str()); }  // (screenshots) camera angles, radians        // (screenshots) pick the Carve tool
        else if (a == "--selcarve") selCarveArg = std::atoi(next().c_str());  // (screenshots) select carve N of the selected part   // (screenshots) start a track on the selected part
        else if (a == "--demo") demo = next();
        else if (a == "--designer") designerArg = true;
        else if (a == "--magcap") magCapArg = std::atoi(next().c_str());
        else if (a == "--magcurve") magCurveArg = std::atof(next().c_str());
        else if (a == "--cart") cartArg = next();
        else if (a == "--reltest") relArg = std::atoi(next().c_str());
        else if (a == "--menu") menuArg = true;
        else if (a == "--perf") perfArg = true;   // (screenshots) the performance overlay with full details
        else if (a == "--about") { menuArg = true; A.showAbout = true; }   // (screenshots of the About window)
        else if (a == "--careers") { menuArg = true; A.showCareerPicker = true; }   // (screenshots of the career list)
        else if (a == "--solid") solidArg = true;
        else if (a == "--dist") camDist = (float)std::atof(next().c_str());   // (screenshots) how far the camera is
        else if (a == "--range") rangeArg = next();
        else if (a == "--rangeshot") { rangeYaw = std::atof(next().c_str()); rangePitch = std::atof(next().c_str()); rangeArmor = std::atof(next().c_str()); rangeShot = true; }   // (screenshots) look, armour          // (screenshots) the firing range with an example gun            // (screenshots) every part solid (the x-ray view off)
        else if (a == "--intro") introArg = 1;              // (screenshots) the launch splash
        else if (a == "--eula") introArg = 2;               // (screenshots) the agreement screen
        else if (a == "--usesettings") useSettings = true;  // (screenshots) honour the settings file            // (screenshots) stay on the main menu
        else if (a == "--settings") settingsArg = true;    // (screenshots) open the settings
        else if (a == "--settingspage") { settingsArg = true; settingsPage = std::atoi(next().c_str()); }
        else if (a == "--pause") pauseArg = true;          // (screenshots) open the pause menu
        else if (a == "--benchpick") benchArg = true;      // (screenshots) open the test-bench picker
        else if (a == "--npcedit") npcArg = true;
        else if (a == "--character") charArg = true;   // (screenshots) the character editor
        else if (a == "--mapedit") mapArg = next();         // (screenshots) open the map editor: builtin, new, or a file
        else if (a == "--walk") walkArg = true;            // (screenshots) walk the map
        else if (a == "--tutorials") tutListArg = true;    // (screenshots) open the list of tutorials
        else if (a == "--tutorial") tutArg = std::atoi(next().c_str());  // (screenshots) start tutorial N (1 = the first)
    }

#if defined(__linux__)
    if (!std::getenv("WAYLAND_DISPLAY") && !std::getenv("DISPLAY")) {  // raylib would crash opening a window with no display
        std::fprintf(stderr, "PolyGun needs a desktop session to run (no Wayland or X11 display found).\n");
        return 1;
    }
#endif
    initAppFolder();     // Documents/OAB Foundry/Gunsmith on Windows: the settings and autosave (moved over from the game folder)
    loadSettings();
    applyDevTools();
    if (const char* c = std::getenv("GUNSMITH_CHEATS")) {   // (screenshots, tests) f: auto feed, b: brute force
        std::string s = c;
        CFG.cheatAutoFeed = s.find('f') != std::string::npos; CFG.cheatBruteForce = s.find('b') != std::string::npos;
        sim::cheats().autoFeed = CFG.cheatAutoFeed; sim::cheats().bruteForce = CFG.cheatBruteForce;
    }
    update::cleanup();   // the program file the last update moved aside
    if (((frames == 0 && shotPath.empty()) || std::getenv("GUNSMITH_UPDATE_API"))) update::start();   // (always: updates aren't optional; not for screenshot runs, unless testing it)
    setUserFolder(CFG.userDir.empty() ? defaultUserFolder() : CFG.userDir);   // your files: Blueprints, Levels, Rounds, ...
    setupUserFolders();  // (and files moved over from where older versions kept them)
    scanUserTextures();
    if (frames && !useSettings) CFG = Settings();  // automated screenshots use the defaults unless told otherwise
    if (const char* r = std::getenv("GUNSMITH_RES")) std::sscanf(r, "%dx%d", &CFG.resW, &CFG.resH);   // (screenshots) window size
    if (const char* e = std::getenv("GUNSMITH_METRIC")) CFG.metricLen = std::clamp(std::atoi(e), 0, 4);   // (screenshots)
    if (const char* u = std::getenv("GUNSMITH_MAPUNIT")) CFG.mapUnit = std::clamp(std::atoi(u), 0, 4);   // (screenshots) the Level editor's unit
#if defined(GUNSMITH_BGFX)
    rlBgfxPrefer(CFG.renderer);   // (Vulkan, DirectX 12 or OpenGL: Settings > Display)
#endif
    unsigned flags = FLAG_WINDOW_RESIZABLE | (CFG.msaa ? FLAG_MSAA_4X_HINT : 0) | (CFG.vsync ? FLAG_VSYNC_HINT : 0);
    SetConfigFlags(flags);
    if (perfArg) CFG.perfOverlay = 2;
    installLogCapture();   // (keeps the graphics driver's report for the About window)
    InitWindow(CFG.resW, CFG.resH, (std::string("PolyGun ") + version::text()).c_str());
    if (!IsWindowReady()) {  // no display (e.g. started over SSH): say so instead of crashing
        std::fprintf(stderr, "PolyGun could not open a window. Start it from a desktop session (Wayland or X11).\n");
        return 1;
    }
    SetWindowMinSize(960, 600);
    setGameIcon();
    SetExitKey(KEY_NULL);
    if (!frames && (CFG.windowMode != WindowMode::Windowed || CFG.monitor != 0)) applyDisplay();
    SetTargetFPS(CFG.fpsCap);
    initGfx();
    initScene();
    initViewFont();
    initSfx();
    setupImGui();
    gSnap = CFG.snap; A.snapOn = CFG.snapOn;

    A.userCarts = loadUserCartridges();
    std::ifstream in(autosavePath());
    if (!in) in.open(OLD_AUTOSAVE);  // carry work over from Action Lab 3D
    bool loaded = false;
    if (in && presetArg.empty()) { std::stringstream ss; ss << in.rdbuf(); loaded = designFromJson(ss.str(), A.design); }
    if (!loaded) A.design = loadPreset(presetArg.empty() ? "blank" : presetArg);   // (0.9.11: no example gun to start with)
    if (const char* h = std::getenv("GUNSMITH_MANYHOLES")) {   // (tests) every part over 30 mm long gets this many small holes
        int n = std::atoi(h);
        for (auto& b : A.design.bodies) {
            double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
            for (auto& p : b.pts) { x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); y0 = std::min(y0, p.y); y1 = std::max(y1, p.y); }
            if (x1 - x0 < 30 || b.magazine || b.round) continue;
            V2 c = centroidOf(b);
            for (int k = 0; k < n; k++) {
                CarveDef cv; cv.shape = (k % 3 == 2) ? "rect" : "circle";
                cv.at = {x0 + 4 + std::fmod(k * 7.3, std::max(1.0, x1 - x0 - 8)), c.y + std::fmod(k * 2.9, std::max(1.0, (y1 - y0) * 0.5)) - (y1 - y0) * 0.25};
                cv.atZ = b.thick / 2; cv.dz = -1; cv.w = cv.h = 2.5; cv.depth = (k % 2) ? 0 : 1.5;
                b.carves.push_back(cv);
            }
        }
    }
    if (const char* c = std::getenv("GUNSMITH_COUNTER")) {   // (screenshots) part ids made ammo counters: "slide,frame"
        std::string ids = c, id;
        for (size_t i = 0; i <= ids.size(); i++) {
            if (i < ids.size() && ids[i] != ',') { id += ids[i]; continue; }
            int bi = A.design.bodyIndex(id);
            if (bi >= 0) A.design.bodies[bi].counter = true;
            id.clear();
        }
    }
    glowSightsForShots(A.design);
    if (const char* c = std::getenv("GUNSMITH_CNTLOOK")) {   // (screenshots) every counter's look: "show,face,turn,label,panel,lowAt"
        char sh[16] = "", fa[16] = "", lb[24] = ""; int tu = 0, pa = 0, lo = 25;
        std::sscanf(c, "%15[^,],%15[^,],%d,%23[^,],%d,%d", sh, fa, &tu, lb, &pa, &lo);
        for (auto& b : A.design.bodies) if (b.counter) {
            if (*sh) b.cnt.show = sh;
            if (*fa) b.cnt.face = fa;
            b.cnt.turn = tu; if (std::string(lb) != "-") b.cnt.label = lb; b.cnt.panel = pa != 0; b.cnt.lowAt = lo;
        }
    }
    A.lastSnap = designToJson(A.design);
    A.vw = GetScreenWidth() - (int)PANEL_W;
    A.vh = GetScreenHeight() - (int)TOOLBAR_H;
    fitView();
    if (sideArg) sideView();
    if (!selectArg.empty()) { int i = A.design.bodyIndex(selectArg); if (i >= 0) A.sel = {1, i, -1}; A.tool = getenv("GUNSMITH_PUSHTOOL") ? Tool::Faces : Tool::Select; }
    if (!cartArg.empty()) for (auto& c : cartridgePresets()) if (c.name == cartArg) { A.design.breech.cart = c; A.design.breech.cartImpulse = true; applyCartridge(A.design.breech); }
    if (magCapArg > 0 || magCurveArg > -999 || !cartArg.empty()) {
        for (size_t i = 0; i < A.design.bodies.size(); i++) if (A.design.bodies[i].magazine && A.design.bodies[i].gen.on) {
            if (magCapArg > 0) A.design.bodies[i].magCap = magCapArg;
            if (magCurveArg > -999) A.design.bodies[i].gen.curve = magCurveArg;
            generateMagazine(A.design, (int)i);
        }
        fitView();
    }
    // the game opens on the main menu; the screenshot options go straight to the workshop
    bool direct = !menuArg && (!presetArg.empty() || !fittingArg.empty() || testArg || sideArg || fireArg || !demo.empty() || designerArg || !selectArg.empty() || relArg > 0 || pauseArg);
    if (direct) enterWorkshop(false);
    if (sideArg) sideView();
    if (const char* pm = std::getenv("GUNSMITH_PICKMORE")) {   // (screenshots) more parts picked with --select's: ids, comma-separated
        std::string s = pm; size_t a = 0;
        while (a <= s.size()) { size_t b = s.find(',', a); if (b == std::string::npos) b = s.size(); if (b > a) A.selMore.push_back(s.substr(a, b - a)); a = b + 1; }
    }
    if (!selectArg.empty()) { int i = A.design.bodyIndex(selectArg); if (i >= 0) { A.sel = {1, i, -1}; if (std::getenv("GUNSMITH_MARKBOLT")) A.design.bodies[i].bolt = true; if (std::getenv("GUNSMITH_ACROSSPART")) { A.design.bodies[i].acrossMin = -3; A.design.bodies[i].acrossMax = 6; A.design.bodies[i].acrossK = 0.4; } } }   // (screenshots) marked as a bolt
    if (const char* c = std::getenv("GUNSMITH_SELVS"); c && A.sel.kind == 1) {   // (screenshots) "v,v,...": pick these corners of the selected part
        A.selVs.clear(); A.selMode = 1; for (const char* q = c; q; q = std::strchr(q, ',')) { if (*q == ',') q++; A.selVs.push_back(std::atoi(q)); }
    }
    if (const char* c = std::getenv("GUNSMITH_PARTRING")) { int ax = 0; double dg = 0; A.rotateMode = true; if (std::sscanf(c, "%d,%lf", &ax, &dg) == 2) partRingTest(ax, dg); }   // (tests) the selected part's rings
    if (carveTool) A.tool = Tool::Carve;
    if (const char* e = std::getenv("GUNSMITH_SIDESPLIT"); e && A.sel.kind == 1) {   // (screenshots) the selected part's side edges split all round, the ring scaled by this
        auto ring = splitAllSideEdges(A.design.bodies[A.sel.idx]);
        A.tool = Tool::Mesh; meshPickCorners(ring); commit();
        double k = std::atof(e); if (k > 0 && k != 1) meshScalePicked(k, k, 1);
    }
    if (const char* e = std::getenv("GUNSMITH_JOINTDEMO")) {   // (screenshots) pins with heads, the recoil spring on its own rod, that spring picked (2: a pin picked)
        int pick = -1, pin = -1;
        for (size_t i = 0; i < A.design.joints.size(); i++) {
            JointDef& j = A.design.joints[i];
            if (j.type == "pin") { j.pinHead = 1; j.pinColor = "#d8b040"; if (pin < 0) pin = (int)i; }
            if (j.type == "spring" && j.kind == "coil" && !j.guide.empty() && j.guide != "striker" && pick < 0) {
                j.guide.clear(); j.rod = true; j.rodAt = 1; j.rodColor = "#303438"; j.springColor = "#c03028"; pick = (int)i;
            }
        }
        if (std::atoi(e) == 2) pick = pin;
        commit();
        if (pick >= 0) { A.sel = {2, pick, -1}; A.tool = Tool::Select; }
    }
    if (meshDemo && A.sel.kind != 1) {   // a plain block beside the gun, to show the tool on
        BodyDef blk; blk.id = "block"; blk.name = "Grip block"; blk.pts = {{200, 0}, {236, 0}, {236, 90}, {200, 90}}; blk.thick = 30; blk.z = 0; blk.color = "#8a6a4a";
        fixShape(blk);
        A.design.bodies.push_back(blk);
        A.sel = {1, (int)A.design.bodies.size() - 1, -1};
    }
    if (meshDemo && A.sel.kind == 1) {
        A.tool = Tool::Mesh;
        meshMakeFromSelected();
        const BodyDef& b = A.design.bodies[A.sel.idx];
        meshAddRing(2, b.z);
        meshScalePicked(0.75, 0.75, 1);
        if (const char* e = std::getenv("GUNSMITH_MESHFACE")) {   // (screenshots) "f,f,...": pick these faces and push them out 8 mm together
            meshFaces().clear(); meshSel().clear();
            for (std::string t; ; ) { const char* c = std::strchr(e, ','); t.assign(e, c ? c - e : std::strlen(e)); int f = std::atoi(t.c_str());
                const auto& mm = A.design.bodies[A.sel.idx].mesh; if (f >= 0 && f < (int)mm.f.size()) { meshFaces().push_back(f); for (int v : mm.f[f]) meshSel().push_back(v); } if (!c) break; e = c + 1; }
            meshExtrudeBy() = 8;
            if (std::getenv("GUNSMITH_MESHPUSH")) meshExtrudePicked();
        }
        if (const char* e = std::getenv("GUNSMITH_MESHSEL")) {   // (screenshots) "v,v,...": pick these corners
            meshSel().clear(); meshFaces().clear();
            for (const char* c = e; c; c = std::strchr(c, ',')) { if (*c == ',') c++; meshSel().push_back(std::atoi(c)); }
        }
        if (const char* e = std::getenv("GUNSMITH_MESHJOIN")) {   // (screenshots) "v,v,...": join these corners into one
            meshSel().clear(); meshFaces().clear();
            for (const char* c = e; c; c = std::strchr(c, ',')) { if (*c == ',') c++; meshSel().push_back(std::atoi(c)); }
            meshJoinPicked();
        }
    }
    if (const char* e = std::getenv("GUNSMITH_SHADE")) for (auto& b : A.design.bodies) b.shade = std::atof(e);   // (screenshots) smooth shading on every part
    if (const char* e = std::getenv("GUNSMITH_WEAR")) for (auto& b : A.design.bodies) b.wear = std::atof(e);   // (screenshots) rust and grime on every part
    if (const char* e = std::getenv("GUNSMITH_MATS")) {   // (screenshots) "id=material,id=material..."
        std::string s = e; size_t p = 0;
        while (p < s.size()) { size_t q = s.find(',', p); if (q == std::string::npos) q = s.size(); std::string kv = s.substr(p, q - p); size_t eq = kv.find('=');
            if (eq != std::string::npos) for (auto& b : A.design.bodies) if (b.id == kv.substr(0, eq)) {   // "material" or "material:finish" (a built-in finish's id)
                std::string m = kv.substr(eq + 1), t; size_t c = m.find(':'); if (c != std::string::npos) { t = m.substr(c + 1); m = m.substr(0, c); }
                b.material = m; b.color = materialOf(m).color; if (!t.empty()) { b.texture = "builtin:" + t; b.texScale = 100; for (auto& bt : builtinTextures()) if (bt.file == b.texture) b.texScale = bt.scale; } }
            p = q + 1; }
    }
    if (const char* e = std::getenv("GUNSMITH_TEXANGLE")) for (auto& b : A.design.bodies) b.texAngle = std::atof(e);   // (screenshots) every picture turned
    if (std::getenv("GUNSMITH_NOPARALLAX")) CFG.parallax = false;   // (screenshots) finishes without parallax depth
    if (const char* e = std::getenv("GUNSMITH_ROUNDEDGES")) for (auto& b : A.design.bodies) if (!b.round) b.smooth = std::atof(e);   // (screenshots) rounded edges on every flat part
    if (solidArg) A.xray = false;
    if (camYaw > -50) { A.yaw = camYaw; A.pitch = camPitch; }
    if (camDist > 0) A.dist = camDist;
    if (const char* z = std::getenv("GUNSMITH_ZOOM")) {  // (screenshots) "x y dist": look at a design point (mm) from close by
        double zx = 0, zy = 0, zd = 300; std::sscanf(z, "%lf %lf %lf", &zx, &zy, &zd);
        A.target = W3({zx, zy}, 0); A.dist = (float)zd * U;
    }
    if (selCarveArg >= 0) A.selCarve = selCarveArg;
    if (trackDraft && A.sel.kind == 1) {
        auto& b = A.design.bodies[A.sel.idx];
        A.tool = Tool::Track; A.draftHasF = true; A.drafting = true; A.draftA = b.id;
        A.draftF = sim::polyCentroid(b.pts); A.draft = {A.draftF};
    }
    if (const char* k = std::getenv("GUNSMITH_KIT")) {   // (screenshots) an action kit into the gun; GUNSMITH_KITFIT=<round> fits it to that round
        const Cartridge* fit = nullptr;
        if (const char* r = std::getenv("GUNSMITH_KITFIT")) for (auto& c : cartridgePresets()) if (c.name == r) fit = &c;
        insertActionKit(k, fit);
    }
    if (const char* e = std::getenv("GUNSMITH_MAGSIDE")) {   // (screenshots) every magazine swung out to the left (-1) or right (1)
        for (auto& b : A.design.bodies) if (b.magazine) b.sideways = std::atoi(e);
        if (const char* c = std::getenv("GUNSMITH_MAGCURVE")) for (int i = 0; i < (int)A.design.bodies.size(); i++)
            if (A.design.bodies[i].magazine && A.design.bodies[i].gen.on) { A.design.bodies[i].gen.curve = std::atof(c); generateMagazine(A.design, i); }
        commit();
    }
    if (const char* h = std::getenv("GUNSMITH_HOLLOW")) {   // (screenshots, tests) "part,wall,sides,open edge,open edge..." made hollow
        char id[64] = {0}; double w = 2, sd = -1;
        std::string spec = h;
        std::vector<std::string> f; size_t a = 0;
        while (true) { size_t c = spec.find(',', a); f.push_back(spec.substr(a, c == std::string::npos ? std::string::npos : c - a)); if (c == std::string::npos) break; a = c + 1; }
        int bi = f.empty() ? -1 : A.design.bodyIndex(f[0]);
        if (bi >= 0) {
            auto& b = A.design.bodies[bi];
            b.hollow.on = true;
            if (f.size() > 1) b.hollow.wall = std::atof(f[1].c_str());
            if (f.size() > 2) b.hollow.sides = std::atof(f[2].c_str());
            b.hollow.edges.assign(b.pts.size(), -1.0);
            for (size_t k = 3; k < f.size(); k++) { int e = std::atoi(f[k].c_str()); if (e >= 0 && e < (int)b.pts.size()) b.hollow.edges[e] = 0; }
            commit();
        }
        (void)id; (void)w; (void)sd;
    }   // (screenshots, tests) an action kit dropped into the loaded gun
    if (designerArg) { A.editCart = A.design.breech.cart; A.showCartDesigner = true; }
    if (const char* r3 = std::getenv("GUNSMITH_ROUND3D")) {   // (screenshots) the 3D round designer on a preset round ("1" = the gun's own)
        A.editCart = A.design.breech.cart;
        for (auto& c : cartridgePresets()) if (c.name == r3) A.editCart = c;
        A.showRound3D = true;
    }
    if (testArg || !demo.empty() || !fittingArg.empty()) setMode(Mode::Test);
    if (!fittingArg.empty()) { enterFitting(); if (fittingArg != "-") loadLoadout(fittingArg); }
    if (std::getenv("GUNSMITH_CLIPDEMO")) {   // (screenshots) stripper clips and a reload animation that strips one in over the action
        for (auto& b : A.design.bodies) if (b.magazine) b.clip = "stripper";
        const auto& br = A.design.breech;
        Animation an;
        AnimKey k; k.firing = A.design.pose.firing; k.support = A.design.pose.support;
        k.t = 0.3; k.event = "clipin"; an.keys.push_back(k);
        k.support.at = {br.face.x - br.cart.oal * 0.45, br.face.y - 50}; k.support.angle = 90; k.support.under = false;
        k.t = 0.8; k.event = "strip"; an.keys.push_back(k);
        k.support.at.y += 15; k.t = 1.6; k.event = ""; an.keys.push_back(k);
        k.t = 1.9; k.event = "clipout"; an.keys.push_back(k);
        A.design.anims["reload"] = an;
    }
    if (poseArg >= 0 && std::getenv("GUNSMITH_ANIM")) {   // (screenshots) "slot seconds": the animation editor at that moment
        char slot[64] = {0}; double t = 0;
        if (std::sscanf(std::getenv("GUNSMITH_ANIM"), "%63s %lf", slot, &t) >= 1) { A.animEdit = true; A.animSlot = slot; A.animT = t; }
    }
    if (poseArg >= 0) { A.poseHold = std::min(poseArg, 2); enterPose(); if (std::getenv("GUNSMITH_POSEHAND")) poseFocusHand(std::atoi(std::getenv("GUNSMITH_POSEHAND")));
        if (std::getenv("GUNSMITH_POSEFINGERS")) A.poseFingers = true;   // (screenshots) fingers mode
        if (const char* c = std::getenv("GUNSMITH_POSECAM")) std::sscanf(c, "%f %f %f", &A.yaw, &A.pitch, &A.dist);
        if (const char* c = std::getenv("GUNSMITH_BODYDRAG")) { void poseBodyDragTest(float); poseBodyDragTest((float)std::atof(c)); }   // (test) the body dragged sideways, px
        if (const char* c = std::getenv("GUNSMITH_RINGTEST")) { int id = 0, ax = 0; double dg = 0; if (std::sscanf(c, "%d,%d,%lf", &id, &ax, &dg) == 3) poseRingTest(id, ax, dg); }
        if (const char* c = std::getenv("GUNSMITH_ARROWTEST")) { int id = 0, ax = 0; double mm = 0; if (std::sscanf(c, "%d,%d,%lf", &id, &ax, &mm) == 3) poseArrowTest(id, ax, mm); } }   // (screenshots) "yaw pitch dist" round the hand
    A.showSettings = settingsArg; A.showPause = pauseArg; A.showBenchPicker = benchArg;
    settingsPageIndex(settingsPage);
    if (fireArg) fireDown();
    if (charArg) { enterCharacterEditor(); if (const char* e = std::getenv("GUNSMITH_NPCEND")) { NE.sel = std::atoi(e); NE.endPicked = true; } }
    if (careerArg) {
        enterCareer();
        if (const char* e = std::getenv("GUNSMITH_CAREERTAB")) careerSetTab(std::atoi(e));
        if (const char* e = std::getenv("GUNSMITH_CAREERRATE")) careerTestStart(e);
        if (const char* e = std::getenv("GUNSMITH_CAREERDELIVER")) { int id = std::atoi(e); const char* g = strchr(e, ':'); if (g) careerTestStart(g + 1, id); }   // "id:gun"
        if (std::getenv("GUNSMITH_CAREERDESIGN")) enterWorkshop(false);   // (the designer, opened from the office)
        if (const char* e = std::getenv("GUNSMITH_CAREERDEMO")) careerDemoStart(std::atoi(e));   // (a contract's range demonstration)
        if (const char* e = std::getenv("GUNSMITH_CAREERSHOP")) careerOpenWorkshop(std::atoi(e) == 2);   // (your workshop: 1 to build, 2 on foot)
        if (const char* e = std::getenv("GUNSMITH_SHOPREMOVE")) {   // (screenshots) take things out of your shop after it's opened: types, comma separated
            std::string t = std::string(",") + e + ",";
            auto& v = ME.map.ents;
            v.erase(std::remove_if(v.begin(), v.end(), [&](const gmap::Entity& x) { return t.find("," + x.type + ",") != std::string::npos; }), v.end());
        }
        if (std::getenv("GUNSMITH_DOOROPEN"))   // (screenshots) open every door on the map, as if from where you stand
            for (int i = 0; i < (int)ME.map.ents.size(); i++) if (ME.map.ents[i].type == "door") doors::toggle(ME.map, i, ME.pl.feet);
        if (const char* e = std::getenv("GUNSMITH_SHOPWALK")) { (void)e; shopWalk(); }   // (screenshots) press Walk
        if (const char* e = std::getenv("GUNSMITH_SHOPOPEN")) shopOpen(std::atoi(e));   // (screenshots) a thing in your shop, used
        if (const char* e = std::getenv("GUNSMITH_CAREERDAYS")) for (int k = std::atoi(e); k > 0; k--) career::endDay(CAREER);
        if (const char* e = std::getenv("GUNSMITH_WALKINS")) career::addWalkins(CAREER, std::atoi(e), CAREER.here);   // (screenshots) customers waiting
    }
    if (const char* c = std::getenv("GUNSMITH_NPCCAM")) std::sscanf(c, "%f,%f,%f,%f", &NE.dist, &NE.yaw, &NE.pitch, &NE.targetY);   // (screenshots) the NPC editor's camera
    if (const char* c = std::getenv("GUNSMITH_BOLTDEMO")) {   // (screenshots) designed lugs and a styled handle on the breech's bolt: "shape,knob,count"
        char sh[16] = "bent", kn[16] = "pear"; int n = 3;
        std::sscanf(c, "%15[^,],%15[^,],%d", sh, kn, &n);
        int k = A.design.bodyIndex(A.design.breech.breech);
        if (k >= 0) {
            BodyDef& b = A.design.bodies[k];
            b.lugs.on = true; b.lugs.count = n; b.lugs.width = 40; b.lugs.length = 10; b.lugs.height = 3; b.lugs.color = "#b8862f";
            for (auto& o : A.design.bodies) if (o.handle > 0) { o.handleShape = sh; o.handleKnob = kn; o.handleColor = "#3a2a1c"; }
            commit();
        }
    }
    if (const char* c = std::getenv("GUNSMITH_LOOK")) {   // (screenshots) the character maker's choices: body,hair,top,pants,extras
        char body[16] = "", hair[16] = "", top[16] = "", pants[16] = "", ex[16] = "", feet[16] = "", gst[16] = "", hst[16] = "", topc[16] = "", shc[16] = "";
        std::sscanf(c, "%15[^,],%15[^,],%15[^,],%15[^,],%15[^,],%15[^,],%15[^,],%15[^,],%15[^,],%15s", body, hair, top, pants, ex, feet, gst, hst, topc, shc);   // (then feet, glasses style, hat style, top colour, shoe colour)
        CharLook L; L.on = true; L.body = body; L.hair = hair; L.top = top; L.pants = pants;
        if (*feet) L.feet = feet;
        if (*gst) L.glassesStyle = gst;
        if (*hst) L.hatStyle = hst;
        if (*topc) L.topColor = std::string("#") + topc;
        if (*shc) L.shoes = std::string("#") + shc;
        std::string e = ex; L.belt = e.find('b') != std::string::npos; L.hat = e.find('c') != std::string::npos; L.headphones = e.find('h') != std::string::npos; L.glasses = e.find('g') != std::string::npos;
        NE.npc = characterFromLook(L, &NE.npc);
        if (const char* w = std::getenv("GUNSMITH_WALKPOSE")) NE.npc = npcai::walking(NE.npc, std::atof(w), 1.25);   // (screenshots) a moment of the walk
        npcCommit();
    }
    if (npcArg) { if (const char* k = std::getenv("GUNSMITH_NPC")) NE.npc = npcPreset(k); enterNpcEditor(); if (const char* k = std::getenv("GUNSMITH_NPC")) { NE.npc = npcPreset(k); NE.sel = 0; npcFrame(); }
        if (const char* e = std::getenv("GUNSMITH_NPCEND")) { NE.sel = std::atoi(e); NE.endPicked = true; } }   // (screenshots) this bone's end picked
    if (!mapArg.empty()) {
        enterMapEditor();
        if (mapArg == "builtin") meLoadBuiltin(); else if (mapArg == "new") meNew(); else meOpen(mapArg);
        ME.undo.clear();
        if (const char* e = std::getenv("GUNSMITH_MAPSEL")) { int i = std::atoi(e); if (i >= 0 && i < (int)ME.map.brushes.size()) ME.sel = {i}; }
        if (const char* e = std::getenv("GUNSMITH_MAPFACE")) ME.face = std::atoi(e);
        if (std::getenv("GUNSMITH_MAPTOP")) { ME.top = true; ME.topC = {40, 0, 0}; ME.topH = 70; }
        if (const char* e = std::getenv("GUNSMITH_MAPTOOL")) ME.tool = (MTool)std::atoi(e);
        if (const char* e = std::getenv("GUNSMITH_MAPLIGHT")) ME.lightMode = std::atoi(e);   // (screenshots) 0 as played, 1 work light, 2 fullbright
        if (const char* e = std::getenv("GUNSMITH_MAPENT")) {   // (screenshots) pick the nth light
            int k = std::atoi(e), seen = 0;
            for (size_t i = 0; i < ME.map.ents.size(); i++) if (ME.map.ents[i].type == "light" && seen++ == k) { ME.ent = (int)i; ME.sel.clear(); }
        }
        if (const char* e = std::getenv("GUNSMITH_MAPCAM")) std::sscanf(e, "%lf,%lf,%lf,%lf,%lf", &ME.cam.x, &ME.cam.y, &ME.cam.z, &ME.yaw, &ME.pitch);
        if (walkArg) meWalk(false);
    }
    if (tutListArg) A.showTutorials = true;
    if (!rangeArg.empty()) {   // an example's key, or a blueprint file
        Design rd = loadPreset(rangeArg);
        std::ifstream rin(rangeArg);
        if (rin) { std::stringstream ss; ss << rin.rdbuf(); designFromJson(ss.str(), rd); }
        glowSightsForShots(rd);
        if (const char* rc = std::getenv("GUNSMITH_RANGECART")) {   // (tests) "round name[,vent mm]": the gun loaded with another round
            std::string sp = rc, nm = sp.substr(0, sp.find(','));
            for (auto& c : cartridgePresets()) if (c.name == nm) { rd.breech.cart = c; break; }
            if (sp.find(',') != std::string::npos) rd.breech.venturi = std::atof(sp.c_str() + sp.find(',') + 1);
            applyCartridge(rd.breech);
        }
        gmap::Map rm = gmap::builtinRange();
        if (const char* mf = std::getenv("GUNSMITH_RANGEMAP")) {   // (screenshots) a map file instead of the practice range
            std::ifstream min(mf); std::stringstream ms; ms << min.rdbuf();
            gmap::Map m2; if (gmap::mapFromJson(ms.str(), m2)) rm = m2;
        }
        enterRange(rd, rm);
        if (rangeShot) rangeShotSetup(rangeYaw, rangePitch, rangeArmor);
        rangeShotExtras(rangeLoadout, rangeAim);
    }
    // a normal launch: the studio's splash, then the agreement until it's agreed to (screenshot runs skip them)
    if (introArg == 2) introForceEula();
    else if (introArg == 1 || (!frames && !direct && mapArg.empty() && !npcArg && !tutListArg && tutArg <= 0 && !settingsArg && rangeArg.empty())) introStart(false);
    if (tutArg > 0) startTutorial(tutArg - 1);

    int frame = 0;
    while (!WindowShouldClose() && !A.quit) {
        perf::frameStart();
        A.toastT = std::max(0.f, A.toastT - GetFrameTime());   // (messages fade on every screen, not only the workshop's)
        {   // the Level editor's status line goes after 8 seconds too
            static std::string lastStatus; static double statusAt = 0;
            if (ME.status != lastStatus) { lastStatus = ME.status; statusAt = GetTime(); }
            else if (!ME.status.empty() && GetTime() - statusAt > 8) { ME.status.clear(); lastStatus.clear(); }
        }
        cursorGuard();
        setNeonTheme(inCareer() && CAREER.neon());   // (the Neon career has its own colours)
        radioTick();
        if (actPressed(Act::PerfOverlay)) perf::toggle();
        if (actPressed(Act::Fullscreen)) toggleFullscreenKey();
        if (CFG.uiScaleAuto && IsWindowResized()) setUiScale(autoUiScale(), false);   // (auto size follows the window)   // F3: the frame rate and what's slowing the game down
        handleDroppedFiles();  // pictures dropped on the window become textures
        relPoll();
        applyAudio();
        autosaveTick();
        A.modalAtFrameStart = A.showPause || A.showSettings || A.showBenchPicker || A.showTutorials || A.showOpenWindow || A.showRangePicker || A.showAbout || A.showCareerPicker || A.showReport;
        bool menu = A.screen == Screen::Menu;
        TOOLBAR_H = menu ? 0.f : TOOLBAR_H_BASE * CFG.uiScale;
        if (relArg > 0 && frame == 2) { REL.rounds = relArg; relStart(); }
        float dt = std::min(GetFrameTime(), 0.05f);
        if (frames) dt = 1.f / 60;
        A.showcase = menu;
        A.viewX = menu ? GetScreenWidth() * 0.28f : 0.f;
        A.vw = menu ? GetScreenWidth() - (int)A.viewX : GetScreenWidth() - (int)PANEL_W;
        A.vh = GetScreenHeight() - (int)TOOLBAR_H;
        if (menu) { A.ortho = false; A.yaw += dt * 0.10f; A.pitch = 0.28f; }  // the last design turns slowly behind the menu
        float keepDist = A.dist;
        if (menu) A.dist *= 1.3f;
        updateCamera();
        A.dist = keepDist;

        careerTick();   // (career mode: back to the office after a range demonstration)
        if (A.screen == Screen::Range) {
            bool modal = A.showPause || A.showSettings || A.showTutorials;
            rangeUpdate(dt, modal);
            BeginDrawing();
            ClearBackground(Color{30, 34, 41, 255});
            { perf::Scope t(perf::Scene); rangeRender(); }
            rangeHud();
            rlImGuiBegin();
            if (A.showTutorials) tutorialsWindow();
            else if (modal) pauseMenu();
            else { rangeSpawnerWindow(); rangeGadgetWindow(); radioWindow(); }
            toastOverlay();
            perf::overlay();
            rlImGuiEnd();
            EndDrawing();
            frame++;
            if (frames && frame >= frames) { if (!shotPath.empty()) TakeScreenshot(shotPath.c_str()); break; }
            continue;
        }
        if (A.screen == Screen::MapEditor) {
            bool modal = A.showPause || A.showSettings || A.showTutorials;
            mapEditorUpdate(dt, modal);
            BeginDrawing();
            ClearBackground(Color{30, 34, 41, 255});
            { perf::Scope t(perf::Scene); mapEditorRender(); }
            if (shopActive()) careerRenderPortraits();   // (career: customers' faces for the counter's screen)
            rlImGuiBegin();
            if (!ME.walking) { mapToolbar(); mapPanel(); }
            if (shopActive()) shopWindows();   // (on foot: what you're using; building: the shop's checks)
            if (ME.walking && !modal) radioWindow();
            tutorialPanel();
            if (A.showTutorials) tutorialsWindow();
            else if (modal) pauseMenu();
            toastOverlay();
            perf::overlay();
            rlImGuiEnd();
            EndDrawing();
            frame++;
            if (frames && frame >= frames) { if (!shotPath.empty()) TakeScreenshot(shotPath.c_str()); break; }
            continue;
        }
        if (A.screen == Screen::NpcEditor) {
            bool modal = A.showPause || A.showSettings || A.showTutorials;
            npcEditorUpdate(dt, modal);
            BeginDrawing();
            ClearBackground(Color{30, 34, 41, 255});
            { perf::Scope t(perf::Scene); npcEditorRender(); }
            rlImGuiBegin();
            npcToolbar(); npcPanel();
            if (A.showTutorials) tutorialsWindow();
            else if (modal) pauseMenu();
            toastOverlay();
            perf::overlay();
            rlImGuiEnd();
            EndDrawing();
            frame++;
            if (frames && frame >= frames) { if (!shotPath.empty()) TakeScreenshot(shotPath.c_str()); break; }
            continue;
        }
        if (A.screen == Screen::Career) {
            bool modal = A.showPause || A.showSettings || A.showTutorials;
            BeginDrawing();
            ClearBackground(Color{30, 34, 41, 255});
            careerRenderPortraits();   // (customers' faces, drawn before the panels)
            rlImGuiBegin();
            careerScreen();
            if (A.showTutorials) tutorialsWindow();
            else if (modal) pauseMenu();
            toastOverlay();
            perf::overlay();
            rlImGuiEnd();
            EndDrawing();
            frame++;
            if (frames && frame >= frames) { if (!shotPath.empty()) TakeScreenshot(shotPath.c_str()); break; }
            continue;
        }
        if (introActive()) {
            BeginDrawing();
            ClearBackground(Color{8, 9, 11, 255});
            rlImGuiBegin();
            introFrame(dt);
            perf::overlay();
            rlImGuiEnd();
            EndDrawing();
            frame++;
            if (frames && frame >= frames) { if (!shotPath.empty()) TakeScreenshot(shotPath.c_str()); break; }
            continue;
        }
        if (menu) {
            BeginDrawing();
            ClearBackground(Color{14, 16, 19, 255});
            if (!CFG.menuPicture) {   // (with the workshop picture, the menu draws that instead)
                DrawRectangleGradientV(0, 0, GetScreenWidth(), A.vh, Color{40, 46, 56, 255}, Color{16, 18, 22, 255});
                { perf::Scope t(perf::Scene); beginViewport3D(); drawScene(); endViewport3D(); }
            }
            rlImGuiBegin();
            mainMenu();
            toastOverlay();
            perf::overlay();
            rlImGuiEnd();
            EndDrawing();
            frame++;
            if (frames && frame >= frames) { if (!shotPath.empty()) TakeScreenshot(shotPath.c_str()); break; }
            continue;
        }

        if (!demo.empty() && A.S) {  // scripted demos for automated screenshots
            auto& S = *A.S;
            if (demo == "reload") {
                if (frame == 5) { S.magRelease = true; }
                if (frame == 40) { S.magRelease = false; spawnSpareMag(); }
                if (frame == 70) {  // grab the new magazine and lift it towards the well
                    for (auto& b : S.bodies) if (b.isMag && !b.tmpl.empty()) {
                        A.grabTmpl = A.design.bodyIndex(b.tmpl);
                        S.hand.on = true; S.hand.b = &b; S.hand.l = {0, -0.02};
                        auto* J = sim::magwell(S);
                        V2 ex = sim::wpt(*J->B, J->path.back());
                        S.hand.t = {ex.x + 0.03, ex.y + 0.01};
                    }
                }
            }
            if (demo == "rack") {
                auto* sl = S.find("slide");
                if (sl && frame == 10) { A.grabTmpl = A.design.bodyIndex("slide"); S.hand.on = true; S.hand.b = sl; S.hand.l = {-0.06, -0.006}; S.hand.t = {sl->x0 - 0.06 - 0.03, sl->y0 - 0.006}; }
            }
        }
        if (const char* cb = std::getenv("GUNSMITH_CLIPBENCH"); cb && A.S && frame == std::atoi(cb)) {   // (screenshots) R with stripper clips, the magazine emptied
            bool benchClipLoad();
            for (auto& b : A.design.bodies) if (b.magazine) b.clip = "stripper";
            for (auto& b : A.S->bodies) if (b.d && b.d->magazine) { const_cast<BodyDef*>(b.d)->clip = "stripper"; b.rounds = 0; }
            A.S->chambered = false; A.running = true;
            benchClipLoad();
        }
        if (!demo.empty() && A.S && demo == "reload") A.S->magRelease = frame >= 5 && frame < 40;
        bool modal = A.showPause || A.showSettings || A.showTutorials;
        if (!modal) stepSim(dt);  // the bench stands still while a menu is open
        stepEffects(dt);

        BeginDrawing();
        ClearBackground(Color{30, 34, 41, 255});
        drawBackdrop(0, TOOLBAR_H, (float)A.vw, (float)A.vh);
        {
        perf::Scope sceneT(perf::Scene);   // (drawing the 3D view)
        benchShadowPass();
        aoPass(A.cam, A.ortho, (int)A.viewX, (int)TOOLBAR_H, A.vw, A.vh, 2.5f, [] {   // (shading in corners: 25 mm reach)
            if (A.posing || (A.S && sim::animPlaying(*A.S))) { rlPushMatrix(); rlMultMatrixf(MatrixToFloat(poseGunMatrix())); drawScene(); rlPopMatrix(); drawPoseBody(); }
            else drawScene();
        });
        beginViewport3D();
        if (A.posing || (A.S && sim::animPlaying(*A.S))) {  // the gun at this hold's tilt, and the mannequin holding it
            rlPushMatrix(); rlMultMatrixf(MatrixToFloat(poseGunMatrix())); drawScene(); rlPopMatrix();
            drawPoseBody();
        } else { drawScene(); if (A.design.energy.on && A.mode == Mode::Test) energy::benchDraw(A.design); }
        endViewport3D();
        setShadow(false);
        aoOff();
        }
        if (A.posing) drawPoseOverlay(); else { drawOverlay(); drawFitOverlay(); }
        if (A.mode == Mode::Test) DrawRectangleLinesEx({0, TOOLBAR_H, (float)A.vw, (float)A.vh}, 2, Color{238, 122, 32, 90});
        round3dRender();   // (0.10.17) the round designer's 3D view, drawn before the panels

        rlImGuiBegin();
        editedAny = false;
        A.releaseBtnHeld = false;
        if (demo.empty() && !modal && !A.modalAtFrameStart) handleViewportInput();
        toolbar();
        toolRail();
        bottomDock();
        if (A.mode == Mode::Test) testPanel(); else { buildPanel(); cartridgeDesigner(); round3dWindow(); refWindow(); sizeLabels(); }
        tutorialPanel();
        if (A.showTutorials) tutorialsWindow();
        else if (A.showPause || A.showSettings) pauseMenu();
        if (fireArg && frame < 30) A.fireBtnHeld = true;
        if (std::getenv("GUNSMITH_CUTDEMO") && frame == 5 && A.sel.kind == 1 && A.sel.idx >= 0 && A.sel.idx < (int)A.design.bodies.size()) {
            BodyDef& b = A.design.bodies[A.sel.idx];   // (screenshots) a slide's edges cut: chamfers along the top, a round-over below, a slot on top
            double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
            for (auto& p : b.pts) { x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); y0 = std::min(y0, p.y); y1 = std::max(y1, p.y); }
            for (int sd : {-1, 1}) {
                CarveDef c; c.shape = "rect"; c.w = c.h = 5; c.at = {x1, y0}; c.atZ = sd * b.thick / 2; c.dx = -1; c.dy = 0; c.dz = 0; c.spin = 45; c.depth = 0; b.carves.push_back(c);
            }
            CarveDef r; r.shape = "cove"; r.w = r.h = 6; r.at = {x1, y1 - 3}; r.atZ = b.thick / 2 - 3; r.dx = -1; r.dy = 0; r.dz = 0; r.depth = 0; r.spin = 0; b.carves.push_back(r);
            CarveDef sl; sl.shape = "rect"; sl.w = 30; sl.h = 4; sl.at = {(x0 + x1) / 2, y0}; sl.atZ = 0; sl.dx = 0; sl.dy = 1; sl.dz = 0; sl.depth = 3; b.carves.push_back(sl);
            if (std::string(std::getenv("GUNSMITH_CUTDEMO")) == "2") {   // a rounded slot in the side: a rectangle and a circle at each end, all as deep
                b.carves.clear();
                double cx = (x0 + x1) / 2, cy = (y0 + y1) / 2, L = std::min(40.0, (x1 - x0) * 0.5), H2 = std::min(8.0, (y1 - y0) * 0.6);
                CarveDef r2; r2.shape = "rect"; r2.w = L; r2.h = H2; r2.at = {cx, cy}; r2.atZ = b.thick / 2; r2.dz = -1; r2.dx = r2.dy = 0; r2.depth = 2; b.carves.push_back(r2);
                for (int e : {-1, 1}) { CarveDef c2 = r2; c2.shape = "circle"; c2.w = c2.h = H2; c2.at = {cx + e * L / 2, cy}; b.carves.push_back(c2); }
            }
            commit();
        }
        if (const char* e = std::getenv("GUNSMITH_ACROSSDEMO"); e && A.S) {   // (screenshots) the magazine dropped, then held off to the side by this many mm
            if (frame == 4) { A.running = true; sim::dropMagazine(*A.S); }
            if (frame == 14)
                for (auto& b : A.S->bodies) if (b.isMag && b.loose && !b.gone) {
                    A.S->hand = {true, &b, {0, 0}, {b.x0, b.y0 + 0.07}, true, b.zBuilt + std::atof(e) / 1000};
                    break;
                }
        }
        if (const char* e = std::getenv("GUNSMITH_LIVECHECK"); e && *e && frame == 2) {   // (screenshots) these parts come loose (ids), then Wiggle
            std::string ids = e;
            for (size_t a = 0; a <= ids.size();) { size_t b = ids.find(',', a); if (b == std::string::npos) b = ids.size();
                int i = A.design.bodyIndex(ids.substr(a, b - a)); if (i >= 0) A.design.bodies[i].fixed = false; a = b + 1; }
            commit(); A.wiggle = true; setMode(Mode::Test);
        }
        if (const char* e = std::getenv("GUNSMITH_SWINGDEMO"); e && A.sel.kind == 1 && A.sel.idx >= 0) {   // (screenshots) "deg[,edge]": the selected part swung out
            BodyDef& b = A.design.bodies[A.sel.idx];
            if (frame == 2) {
                if (std::getenv("GUNSMITH_SWINGWIGGLE")) A.wiggle = true;
                double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
                for (auto& q : b.pts) { x0 = std::min(x0, q.x); x1 = std::max(x1, q.x); y0 = std::min(y0, q.y); y1 = std::max(y1, q.y); }
                int edge = 0; double deg = 0; std::sscanf(e, "%lf,%d", &deg, &edge);
                b.swing.on = true; b.swing.min = -180; b.swing.max = 180; b.fixed = false;
                if (edge == 0) { b.swing.at = {(x0 + x1) / 2, y1}; b.swing.dir = 0; } else if (edge == 1) { b.swing.at = {(x0 + x1) / 2, y0}; b.swing.dir = 0; }
                else if (edge == 2) { b.swing.at = {x1, (y0 + y1) / 2}; b.swing.dir = 90; } else { b.swing.at = {x0, (y0 + y1) / 2}; b.swing.dir = 90; }
                b.swing.z = b.z + b.thick / 2;
                commit(); if (A.mode == Mode::Test) restartTest();
            }
            if (frame >= 4 && A.S) for (auto& sb : A.S->bodies) if (sb.swDef && !sb.root) {
                double deg = std::atof(e) * PI / 180;
                if (!sb.swOut) { sb.swX = sb.x; sb.swY = sb.y; sb.swA = sb.a; }
                sb.sw = deg; sb.swv = 0; sb.swOut = std::fabs(deg) > PI / 180;
            }
        }
        if (const char* e = std::getenv("GUNSMITH_HOLDOPEN"); e && frame == 2) { A.design.breech.holdOpen = true; A.design.breech.holdAt = std::atof(e); commit(); }   // (screenshots)
        if (const char* e = std::getenv("GUNSMITH_ARMPOINT"); e && frame == 3) {   // (screenshots) pick a point: "kind,i,v" (2 = a track's path point)
            std::sscanf(e, "%d,%d,%d", &A.armedKind, &A.armedI, &A.armedV);
            if (A.armedKind >= 1 && A.armedKind <= 4) A.sel = {2, A.armedI, -1};
        }
        if (std::getenv("GUNSMITH_CUTNUDGE") && A.sel.kind == 1 && A.sel.idx >= 0 && A.sel.idx < (int)A.design.bodies.size() && frame >= 10 && frame < 14) {
            BodyDef& b = A.design.bodies[A.sel.idx];   // (tests) cuts added, then one edited as dragging its size would
            if (b.carves.empty()) {
                V2 c = centroidOf(b);
                for (int k = 0; k < std::atoi(std::getenv("GUNSMITH_CUTNUDGE")); k++) {
                    CarveDef cv; cv.shape = "circle"; cv.at = {c.x - 40 + (k % 10) * 8, c.y - 4 + (k / 10) * 5}; cv.atZ = b.thick / 2; cv.dx = 0; cv.dy = 0; cv.dz = -1; cv.w = cv.h = 3; cv.depth = 2;
                    b.carves.push_back(cv);
                }
            } else b.carves[0].w += 0.3;
        }

        if (std::getenv("GUNSMITH_WELDFIN") && frame == 2) {   // (screenshots) cooling fins welded on top of the barrel's front
            int ci = A.design.bodyIndex(A.design.breech.chamber);
            if (ci >= 0) {
                double x1 = -1e9, y0 = 1e9;
                for (auto& p : A.design.bodies[ci].pts) { x1 = std::max(x1, p.x); y0 = std::min(y0, p.y); }
                for (int k = 0; k < 5; k++) {
                    BodyDef fin; fin.id = "fin" + std::to_string(k); fin.name = "Cooling fin"; fin.material = "aluminum"; fin.heatSink = true; fin.color = "#9aa0a8";
                    fin.thick = 16; fin.z = A.design.bodies[ci].z;
                    double x = x1 - 30 - k * 9;
                    fin.pts = {{x - 3, y0 - 9}, {x, y0 - 9}, {x, y0 + 0.5}, {x - 3, y0 + 0.5}};
                    A.design.bodies.push_back(fin);
                    weldParts(A.design, A.design.bodies[ci].id, fin.id);
                }
                commit();
            }
        }
        if (const char* e = std::getenv("GUNSMITH_CUTSTEPS"); e && A.sel.kind == 1 && A.sel.idx >= 0 && A.sel.idx < (int)A.design.bodies.size()) {
            // (tests) a cut added every 15 frames from frame 10, as a player would, and every slow frame printed
            static double last = GetTime();
            double now = GetTime();
            if (frame > 10 && now - last > 0.03) std::printf("CUTSTEPS frame %d: %.0f ms (%zu cuts)\n", frame, (now - last) * 1000, A.design.bodies[A.sel.idx].carves.size());
            last = now;
            static int added = 0;
            if (frame >= 10 && (frame - 10) % 15 == 0 && added < std::atoi(e)) {
                BodyDef& b = A.design.bodies[A.sel.idx];
                V2 c = centroidOf(b);
                CarveDef cv; cv.shape = "circle"; cv.at = {c.x - 40 + (added % 10) * 8, c.y - 4 + (added / 10) * 5}; cv.atZ = b.thick / 2; cv.dx = 0; cv.dy = 0; cv.dz = -1; cv.w = cv.h = 3; cv.depth = 2;
                b.carves.push_back(cv); added++;
                std::printf("CUTSTEPS frame %d: cut %d added\n", frame, added);
                commit();
            }
        }
        handleKeys();
        if (const char* cb = std::getenv("GUNSMITH_CLIPBENCH"); cb && A.S && frame == std::atoi(cb)) {   // (screenshots) R with stripper clips, the magazine emptied
            bool benchClipLoad();
            for (auto& b : A.design.bodies) if (b.magazine) b.clip = "stripper";
            for (auto& b : A.S->bodies) if (b.d && b.d->magazine) { const_cast<BodyDef*>(b.d)->clip = "stripper"; b.rounds = 0; }
            A.S->chambered = false; A.running = true;
            benchClipLoad();
        }
        if (!demo.empty() && A.S && demo == "reload") A.S->magRelease = frame >= 5 && frame < 40;
        hintOverlay();
        layerStrip();
        poseStrip();
        if (A.mode == Mode::Test) traceWindow();
        if (editedAny) A.uiDirty = true;
        if (A.uiDirty && !ImGui::IsAnyItemActive()) { commit(); A.uiDirty = false; }
        perf::overlay();
            rlImGuiEnd();
        EndDrawing();

        frame++;
        if (frames && frame == frames - 2)
            if (const char* e = std::getenv("GUNSMITH_PICKCAM")) {   // (tests) the designer's camera turned (yaw, pitch in radians) before picking
                float y = 0, p = 0; std::sscanf(e, "%f,%f", &y, &p);
                A.yaw = y; A.pitch = p; A.ortho = false;
            }
        if (frames && frame == frames - 1)
            if (const char* e = std::getenv("GUNSMITH_PICKAT")) {   // (tests) which parts are under this design point (mm, x,y,z)
                float x = 0, y = 0, z = 0; std::sscanf(e, "%f,%f,%f", &x, &y, &z);
                Vector2 sp = toScreen(W3({x, y}, z));
                SetMousePosition((int)sp.x, (int)sp.y);
            }
        if (frames && frame == frames && std::getenv("GUNSMITH_PICKAT")) {
            std::printf("PICK at %.0f,%.0f:", GetMousePosition().x, GetMousePosition().y);
            for (auto& h : bodiesUnderMouse()) std::printf(" [%s]", A.design.bodies[h.body].name.c_str());
            std::printf("\n"); std::fflush(stdout);
        }
        if (frames && frame >= frames) {
            if (!shotPath.empty()) TakeScreenshot(shotPath.c_str());
            break;
        }
    }
    relShutdown();
    careerShutdown();
    if (A.screen == Screen::MapEditor) leaveMapEditor();
    if (A.screen == Screen::NpcEditor) leaveNpcEditor();
    if (A.saveDue && CFG.autosave != AutosaveEvery::Off) save();
    saveSettings();
    rlImGuiShutdown();
    radioShutdown();
    if (SFX.ok) { UnloadSound(SFX.bang); UnloadSound(SFX.clack); UnloadSound(SFX.click); CloseAudioDevice(); }
    CloseWindow();
    return 0;
}
