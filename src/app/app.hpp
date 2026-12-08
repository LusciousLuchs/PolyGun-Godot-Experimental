// Gunsmith3D - Shared app state and helpers used by every module.
#pragma once
#include "fitting.hpp"
#include "raylib.h"
#include "raymath.h"
#include "design.hpp"
#include "solver.hpp"

#include <memory>
#include <string>
#include <utility>
#include <vector>
#if defined(GUNSMITH_BGFX)   // the new graphics engine (src/gfx2/rlgl_bgfx.cpp)
extern "C" {
void rlBgfxPrefer(int renderer);       // 0 automatic, 1 Vulkan, 2 DirectX 12, 3 OpenGL (before the window opens)
const char* rlBgfxRendererName(void);  // what's running
const char* rlBgfxCardName(void);      // the graphics card, as far as the engine can tell
}
#endif

// ---------------------------------------------------------------- constants
inline constexpr float U = 0.1f;          // world units per millimetre
inline constexpr float PANEL_W_BASE = 360.0f, TOOLBAR_H_BASE = 44.0f;
inline float PANEL_W = PANEL_W_BASE;      // right-hand panel (scaled with the UI)
inline float TOOLBAR_H = TOOLBAR_H_BASE;  // top bar (0 on the main menu)
inline constexpr const char* OLD_AUTOSAVE = "actionlab_autosave.json";  // from before the rename

// ---------------------------------------------------------------- app state
enum class Mode { Build, Test };
enum class Screen { Menu, Workshop, MapEditor, Range, NpcEditor, Career };  // the main menu, the designer / test bench, the map editor, or the firing range
enum class Tool { Select, Body, Pin, Weld, Track, Spring, Face, Muzzle, Rect, Circle, CtrlPt, StrikerTip, Knife, Mirror, RoundPath, Carve, Grip, Barrel, Measure, Faces, Engrave, Scale, Rail, Mount, Mesh, Count };
struct Sel { int kind = 0; int idx = -1; int v = -1; };  // kind 1 = body, 2 = joint
struct Handle { Vector2 s; int kind; int i; int v; };  // kind: 0 vertex, 1 joint p, 2 path, 3 pa, 4 pb, 5 face, 6 muzzle, 9 grip, 10 grip's direction, 11 a face to push (v: edge, -1 near, -2 far), 16 a side edge (v: corner; a press splits it)
struct BodyMesh { std::string key; Mesh mesh{}; bool ok = false; bool rough = false; double changedAt = -1e9; };   // rough: built without its cuts while being edited
struct Shell { Vector3 p, v, dir; float spin, life, len, r; Vector3 axisSpin; };
struct Puff { Vector3 p, v; float r, life, max; };
struct FlungClip { Vector3 p, v, fw, dn, spinAx; float life; int n; bool rest = false; };   // (0.10.20) an empty stripper clip flicked out on the bench (its middle)

struct App {
    Screen screen = Screen::Menu;
    bool benchOnly = false;              // came in through Test Bench on the menu: no designer
    bool showSettings = false, showPause = false, showBenchPicker = false, showTutorials = false, showRangePicker = false, showOpenWindow = false, showAbout = false, showCareerPicker = false, showReport = false;
    int tutLesson = -1, tutStep = 0;     // the tutorial in progress (-1: none) and its step
    std::unique_ptr<Design> stash;       // the sandbox design, kept aside while another gun is on the bench
    bool saveDue = false; double lastSave = 0;
    bool quit = false;
    bool showcase = false;               // the menu backdrop: just the gun, no editor helpers
    bool wiggle = false;                 // (0.10.0) the bench in the designer's room: drag the parts to see how they move (no bunker)
    float viewX = 0;                     // left edge of the 3D view (the menu shifts it right)
    bool modalAtFrameStart = false;      // a menu was open when this frame began (its Escape shouldn't reach the bench)
    Design design;
    std::vector<std::string> hist;
    std::vector<std::string> histLabel, futureLabel;   // what each step in hist / future did, in words (the History list)
    std::string nextLabel;               // set just before commit() to name the step ("" = worked out from what changed)
    std::vector<std::string> future;     // undone designs, for redo
    std::string lastSnap;
    Mode mode = Mode::Build;
    std::unique_ptr<sim::Sim> S;
    bool running = false;
    int blockKind = 0;                   // the Block tool: 0 a plain block, 1 rounded corners, 2 a wedge, 3 with a slot through it
    int barrelKind = 0;                  // the Barrel tool: BarrelKind (0.10.14: rifled / smoothbore bored through, smoothbore / rifled musket)
    bool circleTube = false;             // the Circle tool, lengthwise: a tube (a hole down its middle)
    bool circleLong = true;              // the Circle tool: a long round part lengthwise (a rod), or a round plate across the gun
    Tool tool = Tool::Select;            // (0.9.32: Move is where the designer starts; Push/pull is picked to reshape)
    std::string gripKind = "firing", gripStyle;  // the Grip tool places this kind (and style) of grip
    int chamberEdit = -1;
    V2 measureA, measureB; bool measured = false;  // the Measure tool's last line (mm)
    bool measureKeep = false;                      // keep showing it with the other tools (moving parts)
    int pressNext = -1;                  // a click (no drag) on the selected part picks this one, behind it
    int axisLock = 0;                    // while dragging: 1 side to side (X), 2 up and down (Y), 3 depth (Z), 0 free
    double zDrag = 0, zDragLast = 0;     // depth dragged so far (Z lock), mm
    bool posing = false;                 // the bench's pose editor (app/pose.cpp)
    bool rangeFit = false;               // the fitting bench opened from a crate on the range (the gun can't be edited)
    bool fitting = false;                // the bench's fitting bench: attachments onto the gun's mounts (app/fitbench.cpp)
    std::vector<fit::Item> fitItems;     // attachments on the gun now (never part of its blueprint; saved as loadouts)
    std::string fitPick;                 // the attachment being placed ("" = none)
    Design fitPickD;
    int fitSel = -1;                     // a fitted one, picked
    struct { int site = -1; double along = 0; std::string why; bool on = false; } fitHover;   // where the picked one would go
    int poseHold = 0;                    // which hold is being posed (HOLD_AIM ...)
    // recorded animations (Pose > Animations): editing one, which slot, the moment on its timeline shown, and a
    // preview running (hands only, no physics)
    bool animEdit = false, animPreview = false;
    std::string animSlot = "reload";
    double animT = 0;
    int poseDrag = -1;                   // the pose handle being dragged
    bool poseFingers = false;            // Pose: fingers mode (only the fingertips to grab, pressed and dragged at once; curl sliders in the view)
    int posePicked = -1;                 // the Pose dot clicked once: a second press drags it
    Vector2 posePress{};
    bool poseLive = false;
    int poseHand = 0, poseDigit = DIGIT_INDEX;  // the hand whose fingers are shown (0 firing, 1 support, -1 none) and the digit picked                // the Face and Muzzle tools place this further chamber's points (-1: the first chamber)
    Sel sel;
    bool snapOn = true, xray = true, sound = true, cutaway = false;  // cutaway: near-side parts drawn see-through
    float handN = 250;                   // hand strength on the bench (a test condition, so it lives here)
    sim::Body* hover = nullptr;
    int grabTmpl = -1;
    float grabZ = 0;                     // depth of the grabbed thing's front face (world units)
    bool hoverHandle = false;            // the cursor is on a bolt handle
    sim::Body* handleBody = nullptr;     // bolt being worked by its handle
    bool releaseBtnHeld = false, fireBtnHeld = false;
    // carving
    std::string carveShape = "circle";   // the Carve tool's cutter, size (for a plain click) and depth
    double carveW = 6, carveH = 6, carveDepth = 4;
    bool carveThrough = false;
    int selCarve = -1;                   // with a part selected: one of its carves
    int selMount = -1;                   // with a part selected: one of its attachment points
    std::string mountType = "Bayonet lug";   // what the Mount tool places next
    bool cutPick = false;                // "Pick cuts in the view": a click on one of the selected part's cuts picks it
    int dupCount = 1;                    // a cut's Duplicate: how many copies...
    double dupStep[3] = {0, 0, 0};       // ...each this far on from the last (design mm: x, y down, z)
    bool carveDrag = false; int carveBody = -1; Vector3 carveP{}, carveN{};  // pressed on this surface point (world)
    bool carveMove = false; int carveMoveIdx = -1;   // dragging one of the selected part's cuts by its dot
    CarveDef carveMoving; double carveGrab[3] = {0, 0, 0};   // ...where it is now, and where on it it was grabbed
    // the Engrave tool: draw lines or write text on a part's surface (looks only)
    int scaleHandle = -1;                // Scale tool: the box handle picked (a second press drags it)
    bool scaleDepth = true;              // a corner drag (keeping proportions) scales the thickness too
    bool scaleKeep = true;               // typed sizes keep the proportions
    int engraveMode = 0;                 // 0 draw, 1 text, 2 erase
    double engraveWidth = 0.4, engraveSize = 4, engraveTurn = 0;
    std::string engraveColor = "#dcd8d0", engraveText = "CAL. 9MM";
    bool engraving = false; int engraveBody = -1; MarkDef engraveCur;   // a line being drawn
    // Faces: a face of a part under the mouse (kind 0 a side wall, `edge` its edge; 1 the near face (+Z); 2 the far face)
    struct FacePick { int body = -1, kind = 0, edge = -1; Vector3 at{}; };
    FacePick faceHover, faceDrag, facePicked;   // facePicked: clicked once, a second press drags it
    bool faceDragging = false, faceFollow = false, faceExtruded = false;   // follow: E pressed, finish with a click
    bool faceLive = false;
    bool faceExtrudedWall = false;       // the face being drawn out is a side wall that just got two new corners
    // (0.10.11, the owner's: "change the selection system to how Sprocket does it: points, edges and faces in the right side
    // menu, several of each") what the Move tool picks: 0 whole parts, 1 points (corners), 2 edges, 3 faces
    int selMode = 0;
    std::vector<int> selEdges;           // picked edges of the selected part (edge e runs from corner e to e + 1)
    std::vector<FacePick> selFaces;      // picked faces of the selected part
    FacePick pressFace;                  // the face of the selected part under the mouse when it was pressed (a click picks it)
    bool cornerPicked = false;           // cornerDrag was clicked once: a second press drags it               // a face or corner drag has gone past the few-pixel dead zone
    std::vector<V2> faceOrig; double faceOrigZ = 0, faceOrigThick = 0; std::vector<CarveDef> faceOrigCarves;
    Vector2 faceStart{};
    // the selected part's corners in 3D (Faces tool): one on the near face and one on the far face for each, dragged on
    // their own to shape the part in depth
    struct CornerPick { int body = -1, idx = -1; bool far = false; };
    CornerPick cornerHover, cornerDrag;
    bool cornerDragging = false;
    double cornerOrigX = 0, cornerOrigY = 0, cornerOrigZ = 0, cornerZDrag = 0;
    int cornerPlane = 2;                 // the plane a corner is dragged in: 0 across the gun from the front (y-z), 1 from the top (x-z), 2 the side (x-y)
    // drafting
    bool drafting = false;
    std::vector<V2> draft;
    V2 draftF; std::string draftA; bool draftHasF = false;
    // dragging
    int dragKind = 0;  // 1 handle, 2 body, 3 hand, 4 orbit, 5 pan
    Handle dragH{};
    V2 dragStart{}, dragLast{};
    bool dragMoved = false;
    Vector2 dragPress{};                 // where the mouse went down: nothing moves until it has gone a few pixels (dragLive)
    bool dragLive = false;
    bool dragExtrude = false;            // a Shift-drag on an edge: extrude it once the drag starts
    int armedKind = -1, armedI = -2, armedV = -2;   // the handle (a joint's point, the breech face or muzzle, a round path point) picked once: a second press drags it
    Vector2 pressPos{};
    float lastClickT = -1; Vector2 lastClickPos{};
    std::vector<Handle> handles;
    // camera
    bool ortho = false;
    int activeLayer = 0;       // the editor layer new parts go into (Design::layers id; 0 = Main)
    bool rotateMode = false;   // the Select tool turns the selected part with rings (the top bar's Rotate) instead of only moving it
    Vector3 target{10, -3, 0};
    float yaw = 0.42f, pitch = 0.30f, dist = 40, orthoH = 26;
    Camera3D cam{};
    int vw = 800, vh = 600;
    // effects
    float flash = 0, clickT = 0;
    std::vector<Shell> shells;
    std::vector<FlungClip> flungClips;
    std::vector<Puff> puffs;
    std::vector<std::pair<double, std::vector<float>>> trace;
    std::vector<BodyMesh> meshes;
    std::string toast; float toastT = 0;
    bool uiDirty = false;
    char saveName[96] = "";              // the blueprint file it saves to; empty: named after the design
    V2 shapeStart{}; bool shaping = false;
    std::vector<int> selVs;              // selected vertices of the selected part
    // (0.10.17, Alpha 10) more whole parts picked with the selected one (Shift-click, or a box in Part mode), by id: they
    // move, copy, delete and take colour/material together; the selected part (sel) is the one the panel shows in full
    std::vector<std::string> selMore;
    std::vector<V2> dragOrig;            // vertex positions when a vertex/edge drag started
    V2 dragMM{};                         // mouse position (mm) when it started
    bool boxing = false; Vector2 boxStart{};
    bool showCartDesigner = false;
    bool showRound3D = false;          // (0.10.17) the round designer in 3D (edits editCart too)
    Cartridge editCart;
    std::vector<Cartridge> userCarts;
};
extern App A;

extern double gSnap;            // snap step in mm (0 = off)
extern const char* TOOL_HINT[]; // one hint per Tool, in enum order

Color hexColor(const std::string& h, Color def = {142, 154, 180, 255});
std::string colorHex(const float c[3]);
Color shade(Color c, float f);
Vector3 W3(V2 mm, float z);
V2 toMM(Vector3 w);
double snapv(double v, bool on);
std::string uid();
void save();
void autosaveTick();             // saves when the autosave setting says so
void enterWorkshop(bool benchOnly);
void enterBenchWith(const Design& d);  // put another gun on the bench, keeping the sandbox design aside
void backToMenu();
void commit();
std::string stepLabel(const std::string& beforeJson, const Design& now);   // what a step did, in words (History)
void undo();
int trackHolderAt(V2 w);     // part a track's slot would be cut in at w (-1 = the ground)
std::string trackHint();     // step-by-step prompt while a track is drawn
void finishRoundPath();   // the magazine's round path being drawn
void redo();
void toast(const std::string& t);
float bodyDepth(const BodyDef& b);
float bodyBias(int i);
float bodyZ(int i);
float bodyFront(int i);
// (0.10.17) a part leaned out of the side view (tiltX/Y) is drawn turned about its middle: these take a point or way as
// drawn (before the lean) to where it shows, and a ray back into the part's own drawing, so its corners and faces can be
// picked and pushed where you see them
bool leaned(int i);
Vector3 leanW(int i, Vector3 w);
Vector3 leanDir(int i, Vector3 v);
Ray unleanRay(int i, Ray r);
V2 mouseOnPart(int i);   // the mouse on the part's face toward you, in its own drawing (mm); mouseMM(bodyFront(i)) when not leaned
std::string bname(const std::string& id);
V2 curMM(const std::string& id, V2 p);
float frontZ(const std::string& id);
int magwellIndex(const std::string& magId);
void setMode(Mode m);
void restartTest();
void fireDown();
void spawnSpareMag();
void workAction();                // the bench: work the action (your animation, or the plain way from the parts)
void topUpMagazines();   // fill every magazine (T on the bench)
void spawnBenchRound(bool quiet = false);  // put a loose round on the baseplate under the action
void setTool(Tool t);
