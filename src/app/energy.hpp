// Gunsmith3D - energy weapons in use (0.9.21): the charge, the trigger, the battery swap and the shots' sounds; and on
// the bench, the shots flying down the bunker's tube (the range fires them into the world itself, range.cpp).
#pragma once
#include "design.hpp"
#include "raylib.h"

namespace energy {
void reset(const Design& d);                     // a fresh battery (a new gun in your hands)
int tick(const Design& d, double dt, bool trigger, bool pressed);   // the shots to fire now (a beam: see beaming)
bool beaming();                                  // the beam is on this frame
bool swap(const Design& d);                      // R: change the battery (false: it has a power source inside)
bool swapping();
float batteryOut(const Design& d, float* along = nullptr);   // 0..1 how far the battery is out of its socket (the swap)
double charge();
// heat (0.9.24, core heat.hpp): percent of what it can take; venting = the safety cut-out holding it until 40%
double heatPct();
bool venting();
bool melted();
int fizzles();
void setHeat(double h);   // (tests and screenshots)
int shown(const Design& d);                      // what its ammo counter shows
void shotSound(const Design& d);
void beamSound(const Design& d, float dt);
Color colorOf(const Design& d);
// the bench: shots in the gun's own frame (design mm), drawn in the 3D view
void benchFire(const Design& d);
void benchStep(const Design& d, float dt);
void benchDraw(const Design& d);
void benchClear();
}
