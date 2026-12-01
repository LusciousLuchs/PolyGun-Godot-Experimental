// Gunsmith3D - Ambient occlusion (0.9.15): corners, crevices and where parts meet are shaded, the way a real room's
// light can't reach into them. The view's depth is drawn first into its own picture, the shading is worked out from it
// (screen-space: samples round each point, blurred), and the lit shader darkens its sky and ambient light by it.
#pragma once
#include "raylib.h"
#include <functional>

// Draw the depth of the 3D view (`draw` draws the scene with the current camera) into the occlusion picture, work out
// the shading, and hand it to the lit shader for the next draws. vx..vh: the view's place in the window (screen
// pixels, top-left origin, as raylib's mouse); radius: how far the shading reaches, in world units.
void aoPass(const Camera3D& cam, bool ortho, int vx, int vy, int vw, int vh, float radius, const std::function<void()>& draw);
void aoOff();                     // the lit shader stops using it (other screens)
bool aoEnabled();                 // Settings > Display > Shading in corners
