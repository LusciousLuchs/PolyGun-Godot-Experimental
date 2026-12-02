// Gunsmith3D - the Engrave tool (see engrave.cpp).
#pragma once
#include <vector>
#include "raylib.h"

void engraveInput(bool overUI);          // Build mode, Engrave tool: draw, write or erase on the selected part
void drawMarks(int tmpl, Matrix M);      // (3D) part tmpl's engravings, where the part is drawn (M: its drawing transform)
void drawEngravePreview();               // (3D) Text: the words under the cursor before the click

struct RB;
int counterFull();                                // what a full one shows
int counterValue();                               // what an ammo counter shows now
void drawCounters(const std::vector<RB>& list);   // ammo counter displays, on their parts
