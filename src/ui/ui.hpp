// Gunsmith3D - Editor panels (Dear ImGui).
#pragma once
#include "app/app.hpp"
#include "imgui.h"
#include "app/units.hpp"

extern bool editedAny;  // set when a panel widget changed the design this frame

// common.cpp
void markEdit();
void liveCheckCard();   // (0.10.17) run the gun for a moment and say what's unstable (panel_build.cpp)
extern int gLiveChecks;   // how many times "Is it stable?" has been run (the tutorials watch it)
// the owner's artwork (ui/art.cpp)
enum class Art { TitleSplash, MenuBackground, MenuLogo };
Texture2D artTexture(Art a);
constexpr bool TITLE_ART_IS_POLYGUN = false;   // (true once assets/logo has the PolyGun title splash and menu logo)
void setGameIcon();
void drawCover(ImDrawList* dl, Texture2D t, ImVec2 a, ImVec2 b, float alignX, ImU32 tint = IM_COL32_WHITE);
bool inputText(const char* label, std::string& s);
bool bodyCombo(const char* label, std::string& id, bool withWorld);
void numField(const char* label, double& v, double step, const char* fmt = "%.1f");
bool numFieldU(const char* label, double& v, double step, Q q, int decimals = -1, double lo = 0);  // shown in the player's units
void typeable();
bool unitsSwitch(float height);   // mm | in buttons for the toolbars
bool texturePicker(std::string& file);
bool finishTiles(std::string& file, unsigned int tint, const char* prefer = nullptr);   // prefer: the tab to open on (Metal/Wood/Polymer/Rubber)   // the finishes as big swatches in the part's colour (tint: ImU32)  // "Plain" or one of the pictures in user/textures, with add / open folder
                 // after a slider: double-click it to type a value
bool tipHover();                 // hovered, and tooltips are on
ImVec4 colGood(); ImVec4 colBad(); ImVec4 colWarn(); ImVec4 colAccent();
extern ImFont* gFontBold;
void setupImGui();               // fonts, theme, scale
void applyUiScale();
float autoUiScale();                       // a scale that suits this screen
void setUiScale(float s, bool chosen);     // change it now (and remember it as chosen)
void fileButtons();                        // Save, Save as and Open, for the top bar
void check(const char* label, bool& v);
bool accentButton(const char* label, bool on, ImVec2 size = {0, 0});
const char* JT_LABEL(const std::string& t);
std::string jointDesc(const JointDef& j);
void panelHeader();
// property rows: a muted label on the left, the control filling the right
void prop(const char* label, const char* tip = nullptr);
bool pNumU(const char* label, double& v, double step, Q q, int dec = -1, const char* tip = nullptr, double lo = 0);  // lo: the smallest it goes (sizes: 0)
constexpr double SIGNED = -1e9;  // lo for offsets and positions, which can be negative
bool pNum(const char* label, double& v, double step, const char* fmt, const char* tip = nullptr);
bool pCheck(const char* label, bool& v, const char* tip = nullptr);
bool pText(const char* label, std::string& s);
bool pBody(const char* label, std::string& id, bool withWorld);
bool section(const char* name, bool open);   // a fold-away heading (a bar with an accent edge)
bool tileButton(const char* icon, const char* label, float w, bool on = false);   // a big option tile (icon + name)
void heading(const char* t);                 // a quiet fixed heading
void headingBar(const char* t);   // (0.10.9) a section-style header that doesn't fold
bool dangerButton(const char* label, ImVec2 size = {0, 0});
void hintOverlay();
void layerStrip();
void poseStrip();    // Pose and animations: rings / arrows on or off, Fingers mode (panel_test.cpp)   // the design's layers at a glance, top right of the designer's view
void toastOverlay();
void npcToolbar();                // the NPC editor (panel_npc.cpp)
void npcPanel();
void styleUI();
void setNeonTheme(bool on);   // the Neon career's screens (magenta, cyan, near-black violet); off: the usual
bool neonTheme();
// intro.cpp: the studio's splash at launch, then the End User License Agreement until it's agreed to once
void introStart(bool eulaOnly);   // the splash then the agreement (if not yet agreed); eulaOnly: just the agreement
void introForceEula();            // (screenshots) the agreement, agreed or not
bool introActive();
void introFrame(float dt);        // draws it (inside an ImGui frame)
// toolbar.cpp
void toolbar();
void toolRail();
void bottomDock();   // the editing and view buttons, bottom left of the view (0.10.9)
float dockHeight(); // its height (0 when it isn't shown)
void reportWindow();      // (0.10.15) Report a problem: written in the game, sent as an issue on the game's GitHub page
void openReport(int kind);   // 0 something's broken, 1 the game crashed, 2 an idea
void crashNotice();       // main menu: a card if the game crashed last time (once per crash)
void tutorialsWindow();   // the list of lessons
void rangePicker();       // the firing range: which map and which gun
void careerPicker();
bool usMapPicker(const char* id, int& city, float width);   // a map of the US: click a city (true when it changed)      // career: carry on with one, start a new one, delete one
void tutorialPanel();     // the lesson in progress, over the view
void tutAnchor(const char* id);
bool tutAnchorAfter(bool r, const char* id);   // tutAnchor, passing a button's result through   // marks the last widget drawn, so a tutorial step can point at it
int tutorialsDoneCount();
void startTutorial(int lesson);   // (also used by automated screenshots)
void openExample(const char* key, const char* msg);   // open an example design (undo brings back the old one)
extern int gPanelTab;      // designer panel tab to open next frame (0 Inspect, 1 Outline, 2 Firing, 3 File), -1 none   // the designer tools down the left of the view
bool backdropList();             // workspace background: the choices with swatches
bool backdropCombo();            // ... the same as a dropdown
bool backdropColour();           // ... the colour for "Solid colour" (nothing otherwise)
bool backdropGrid(const char* label);
// panel_test.cpp
void traceWindow();
void testPanel();
// panel_build.cpp
void buildPanel();
// cartridge_designer.cpp
void cartridgeDesigner();
void cartridgeFields(Cartridge& c);     // (0.10.17) shared by the flat designer and the 3D one
void heavyRoundFields(Cartridge& c);    // fill, fuze, rocket motor, fins, tracer, paint
void cartridgeButtons(Cartridge& c);    // use it, save it, share it
void round3dRender();                   // (before the panels) the round designer's 3D view
void round3dWindow();
void refWindow();
void sizeLabels();         // the selected part's length, height and thickness, click to type them          // the designer's Reference pictures window
extern bool gShowRefs;
// panel_map.cpp
void mapToolbar();
void careerScreen();   // career mode's office (panel_career.cpp)
void careerSetTab(int t);
bool careerThingWindow(int thing);   // career on foot: 0 the office computer, 1 a workstation, 2 the counter, 3 the front door; false once closed
void mapPanel();
// menu.cpp
void mainMenu();
void pauseMenu();
void settingsWindow();
void settingsPageIndex(int i);   // (screenshots) open the settings on a page
void benchPicker();
