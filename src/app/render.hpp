// Gunsmith3D - 3D scene drawing.
#pragma once
#include "app/app.hpp"

struct RB { int tmpl; Matrix M; float roll; sim::Body* sb; };
Mesh buildPartMesh(const BodyDef& d, bool rough);   // a part's solid (see render.cpp)
void drawAttachments(const std::vector<RB>& list);
// Cutaway view: part i is cut away (drawn see-through) when it lies wholly on the near side AND is part of the gun's
// near skin (its near face within 3 mm of the outermost one), so small parts inside stay solid
bool cutAwayPart(const Design& D, int i);
// a whole design (a gun on a shop display), its meshes kept under `key`; M takes the design frame (mm x U) to the world
void drawDesignModel(const std::string& key, const Design& d, Matrix M);
void setOpticSeeThrough(float alpha);   // the range: an optic fades while you aim through it   // fitted attachments on the gun, riding on their parts  // one part to draw: template index, pose, live body (Test)
// A rotating bolt's handle as drawn: it turns with the bolt about the bore axis.
struct BoltHandle {
    Vector3 base, tip, axis;   // world: root on the bore axis, knob, bore direction
    float radius = 0;          // knob distance from the axis (world units)
    double localMM = 0;        // root position along the bolt from its centre (mm)
    float restDeg = 20;        // at roll 0 the handle points this far below level
};
bool boltHandle(const RB& r, BoltHandle& h);

std::vector<RB> renderList();
bool mainPart(const sim::Body& b);
float plateY();
std::vector<V2> caseProfile(const Cartridge& c);
std::vector<V2> bulletProfile(const Cartridge& c);
std::vector<V2> hullProfile(const Cartridge& c, bool fired);  // shotshells only; empty otherwise
struct FinBox { double x, r, len, h, th, ang; };   // (0.10.17) a fin: middle along the axis and out from it, size, turn about the axis
void roundFinBoxes(const Cartridge& c, std::vector<FinBox>& out);
void drawRoundFins(const Cartridge& c, Matrix M, Color col);
void drawRoundModel(const Cartridge& c, Matrix M, bool cut);   // (the round designer) the whole round; cut: half taken away, inside showing   // M: the round's frame (+X along it, head at 0, world units)
void drawScene();
// (0.10.20) stripper clips: the model (top = the thumb's end, dn toward the magazine, fw along the rounds; world), its
// length (mm), where one sits over the magazine now (the gun's drawing mm, z in world units; n = its rounds' room)
void drawStripperClip(Vector3 top, Vector3 fw, Vector3 dn, int n, int left, const Cartridge& c, double slide, double exitMM);
double stripperClipLen(const Cartridge& c, int n);
bool clipSeatOf(const Design& D, const BodyDef& m, V2& top, V2& dn, V2& fw);
bool clipSeatNow(V2& top, V2& dn, V2& fw, float& z, int& n);
void drawGunOnly();   // the gun alone (the firing range draws it in the hands)

// The designer's workbench (for scale): where its top is and where the ruler lies, from the design's size (mm).
struct BenchLayout { double x0, x1, top, zFront, zBack, rulerX0, rulerLen, rulerZ; bool ok = false; };
BenchLayout benchLayout();

void benchShadowPass();   // the test bench's shadows: call before the 3D view is begun (setShadow(false) after it)

// (0.10.5) a tripod standing in the world: its head (where a gun sits) at `head` (map metres), facing yaw (radians, as the
// player's), its legs folded toward the head by `fold` (1 standing, less while carried or unfolding)
void drawWorldTripod(const std::string& key, const Design& t, Vector3 head, double yaw, float fold = 1);
