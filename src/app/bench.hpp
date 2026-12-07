// Gunsmith3D - Test mode: simulation playback, grabbing, effects.
#pragma once
#include "solver.hpp"
#include "app/app.hpp"

void testInput(bool overUI);
// The selector key (bench and range): a drawn lever bound to "selector" is pushed while it's held; otherwise the fire
// control group's selector goes to its next position (with a click and a note)
void turnSelector(sim::Sim& S, bool held, bool pressed);
// the built-in bolt catch's key (K): with the slide held open it lets it go (while held down); otherwise a press pushes the
// catch up, so the slide stays back once it's pulled past the catch (0.10.15). Returns what Sim::slideRelease should be.
bool slideCatchKey(sim::Sim& S, bool down, bool pressed);
void stepSim(float dt);
void stepEffects(float dt);
