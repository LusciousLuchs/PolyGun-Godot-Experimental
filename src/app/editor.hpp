// Gunsmith3D - Build mode: editing operations and drawing tools.
#pragma once
#include "app/app.hpp"

V2 measureSnap(V2 w);  // the Measure tool's snapping
BodyDef makeBarrel(V2 rear, V2 muzzle, const Cartridge& cart, int kind = 0);  // the Barrel tool's part (kind: App::barrelKind)
void rotateBody(int i, V2 centre, double deg);
bool partRingsInput(bool overUI);   // the selected part's rotation rings (Select tool): true while they have the mouse
void partRingsDraw();
bool cornerArrowsInput(bool overUI);   // Select tool: move arrows on the picked corners (true while they have the mouse)
void cornerArrowsDraw();
bool partArrowsInput(bool overUI);    // (0.10.11) Move tool, whole parts: arrows along, up and across the gun (across = its Z offset)
void partArrowsDraw();
bool pointArrowsInput(bool overUI);    // ...and on a picked point (a joint's dot, the breech face, the muzzle, a round path's dot)
void pointArrowsDraw();
bool pointGet(int kind, int i, int v, V2& p);   // a point by its handle kind (1 joint p, 2 path, 3 pa, 4 pb, 5 face, 6 muzzle, 8 round path)
void pointSet(int kind, int i, int v, V2 p);   // (14: where the bolt is caught open, 15: an open bolt's sear point: along the bore)
V2 boreBack(const BreechDef& br);
void partRingTest(int axis, double deg);   // (tests)  // turn in the side view (about Z), with what's attached
void moveBody(int i, double dx, double dy);
void deleteSel();
std::vector<int> pickedParts();         // (0.10.17) the selected part and every other one picked with it (indices)
std::vector<int> pickedPieces();        // ...and everything welded to them: what moves when they're dragged
bool partPicked(int i);                 // picked (the selected one or one of the others)
void tidyPicked();                      // drop picks that are gone (each frame)
void duplicateSel();
void finishBody();
void finishTrack();
void makeMagwell(const BodyDef& b);
void buildInput(bool overUI);
bool splitReady();          // false if the last edge split was a moment ago (hammering can't pile up corners)
void cornerLimitToast();    // "a part can have at most MAX_CORNERS corners"

void drawMoveGuides();   // (overlay) the lines a dragged part snapped to, and a number being typed for a move
bool moveTypedAfter();   // (Move) a number typed just after a move, then Enter: that move made exact
bool moveTypingOpen();   // a number can be typed for a move now
void drawHoverHelp();     // (overlay) what a click or drag will do where the mouse rests
int jointUnderMouse(Vector2 m);   // a spring or pin under the mouse (even inside parts), -1 none
