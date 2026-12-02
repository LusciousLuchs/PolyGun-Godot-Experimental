// Gunsmith3D - energy weapons' sounds, made from scratch (no recordings): layered synthesis, mono 44.1 kHz floats
// in -1..1. No graphics or audio device (the app turns them into sounds; the tests check them).
#pragma once
#include <string>
#include <vector>

namespace esound {
constexpr int RATE = 44100;
// which: "bolt" (a laser bolt), "scatter" (a spread of them), "plasma", "beam" (one second that loops seamlessly),
// "beamoff" (the beam letting go), "empty" (nothing left: a soft click and a low two-note blip), "swapout" (the
// battery unlatched and pulled), "swapin" (a fresh one seated and charging up)
std::vector<float> make(const std::string& which);
}
