// Gunsmith3D - 2D overlay over the 3D view.
#pragma once
#include "app/app.hpp"

void drawOverlay();
// (0.10.9) the mirror plane the panel is pointing at (drawn bright; axis -1: none), set each frame by the panel
extern int gPlaneHotAxis;
extern double gPlaneHotAt;
