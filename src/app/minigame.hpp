// Gunsmith3D - career mode: making a copy's parts by hand, at the machine, in real time (instead of waiting for the
// day's hours). Walk up to the mill, lathe, welding table, brake press or furnace and press F: the camera goes onto the
// work and you do the job with the mouse. How well you do it is the copy's quality (career::doStep).
//   mill / print  trace the part's outline with the cutter        turn  cut the spinning bar down to the drawing's profile
//   weld          run the bead along the seam at an even speed     fold  bend to the angle, allowing for springback
//   heat          hold the furnace in the band to soak, then quench
#pragma once
#include "raylib.h"
#include <string>

namespace gmap { struct Entity; }

bool miniWants(const gmap::Entity& e, std::string* prompt);   // a manufacturing station: the F prompt (what it would do)
bool miniStart(int entityIndex);    // F at that station: false (and a toast) if nothing needs it
bool miniActive();
bool miniUpdate(float dt);          // every frame on foot, before walking: true while a minigame runs
bool miniCamera(Camera3D& cam);     // the camera on the work while one runs
void miniDraw3D();                  // in the 3D pass (after the stations)
void miniHud();                     // after the 3D pass
void miniDebugStart();              // screenshots: GUNSMITH_MINIGAME=kind[,bot seconds]
