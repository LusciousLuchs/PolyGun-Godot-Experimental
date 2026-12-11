// PolyGun - The test-firing bunker's room (no graphics): a concrete bunker round the design, the gun clamped in a vise
// on a steel table, firing into a tube through the wall. Built as map blocks in local metres; app/bunker.cpp and the
// Godot bench draw it and light it.
#pragma once
#include "design.hpp"
#include "map.hpp"
#include <vector>

namespace bunker {

struct Lamp {
    gmap::V3 pos, dir{0, -1, 0};   // local metres
    float col[3] = {1, 1, 1};
    float power = 1, range = 5;    // as the game's lit shader takes them, per metre
    float cosCone = -2;            // -2: all round
};
struct Room {
    std::vector<gmap::Brush> room;   // local metres: x along the bore (+ toward the muzzle), y up from the table top, z toward you
    std::vector<Lamp> lamps;
    gmap::V3 lo, hi;                 // the room's inside (local metres)
    double cx = 0;                   // the local origin: design x (mm) of the gun's middle...
    double groundMM = 0;             // ...and the table top (design mm, y down)
    long long key = -1;              // changes when the room would
};
Room build(const Design& D, double groundMM, long long sameAs = -1);   // sameAs: a key the caller has (only cx and key filled)

}  // namespace bunker
