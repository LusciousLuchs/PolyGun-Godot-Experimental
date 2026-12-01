// Gunsmith3D - The test-firing bunker: the room the bench's Test mode stands in (a concrete bunker, the gun clamped in
// a vise on a steel table, firing into a tube through the wall). Sized round the design.
#pragma once
#include "design.hpp"

void drawTestBunker(const Design& D, float tableTopY);   // its room, lights and lamps (the gun's drawn by the caller after)
void testBunkerLightsOff();
void drawTestBunkerCasters();                            // the table, vise and floor, for the bench's shadow picture                              // back to the workshop's lighting
#include "raylib.h"
void bunkerClampCamera(Camera3D& cam);                   // while the bunker shows: the camera kept inside its walls
