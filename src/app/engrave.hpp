// Gunsmith3D - the Engrave tool (see engrave.cpp).
#pragma once
#include "design.hpp"
#include <vector>
#include "raylib.h"

void engraveInput(bool overUI);          // Build mode, Engrave tool: draw, write or erase on the selected part
void drawMarks(int tmpl, Matrix M);      // (3D) part tmpl's engravings, where the part is drawn (M: its drawing transform)
void drawEngravePreview();               // (3D) Text: the words under the cursor before the click

struct RB;
int counterFull();                                // what a full one shows
int counterValue();                               // what an ammo counter shows now
void drawCounters(const std::vector<RB>& list);
void drawMarksOn(const BodyDef& d, Matrix M);   // (0.10.4) any part's engravings (an attachment's), M: its drawing transform
void drawCounterOn(const BodyDef& d, Matrix M); // an ammo counter on an attachment: the gun's rounds   // ammo counter displays, on their parts
