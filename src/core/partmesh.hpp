// PolyGun - a part's display solid without any graphics library (for the Godot build, and any other renderer).
// The same solid the raylib build draws (app/render.cpp partBase/partCutters/partFinish): the outline extruded (with
// rounded edges), turned on a lathe, shaped in depth or a free 3D mesh; its cuts, bore, chamber and cylinder holes
// made; smooth shading; leaned if tilted.
#pragma once
#include "design.hpp"
#include <vector>

namespace partmesh {

// Triangles, three corners each, in MILLIMETRES in the part's own frame: centred on the outline's middle
// (centroidOf), y UP (designs are drawn y down), z measured from the part's depth (BodyDef::z). Normals point out.
// uv: box-mapped in picture tiles when the part has a picture or wear, else 0.
struct Tris { std::vector<float> v, n, uv; };

// The part's solid. `cuts` false: uncut (fast). `D` gives the cylinder of a revolver (the breech's chamber part).
Tris solid(const Design& D, const BodyDef& part, bool cuts = true);

// A cartridge, head at the origin pointing along +x (mm): case (or block of propellant), bullet, and a shotshell's hull.
// hullFiredT: the hull opened after firing; finT: a rocket's or a finned round's fins (render.cpp roundFinBoxes)
struct RoundTris { Tris caseT, bulletT, hullT, hullFiredT, finT; };
RoundTris round(const Cartridge& c);

// A smooth coil from a to b (mm, any frame): a tube along the helix.
Tris coil(const double a[3], const double b[3], double coilR, double wireR, double turns);

}  // namespace partmesh
