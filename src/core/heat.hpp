// Gunsmith3D - heat (0.9.24, the owner's: "all weapons, even guns, need cooling; too hot and the weapon fails; too hot
// and it melts and breaks, especially plasma; heat should be the biggest challenge of energy weapons").
//
// Energy weapons: every shot leaves waste heat in the gun (more for the inefficient kinds: plasma most). The heat is a
// percentage of what the gun can take: its parts' mass x their material's heat capacity holds it, their surface sheds
// it (better for materials that carry heat well, three times for parts marked as heat sinks). At 100% the safety
// cut-out stops it until it's down to 40%; with the cut-out off it keeps firing, misfires more and more, and past its
// melting point (set by the emitter's material: the breech's chamber part) it melts and is broken.
// Guns: the barrel (the chamber part and everything welded to it) warms by a share of each shot's energy and cools
// slowly. Hot (350 C) shots wander; past 500 C it starts refusing to fire until it cools; past 750 C the barrel is ruined.
#pragma once
#include "design.hpp"

namespace heat {
struct MatHeat { double cp; double cond; double melt; };   // J/(kg K), W/(m K), how much hotter than steel it melts (1)
MatHeat matHeat(const std::string& material);
double partMassKg(const BodyDef& b);

// energy weapons --------------------------------------------------------------------------------------------------
struct Energy {
    double eff = 0.4;          // share of the energy that becomes the shot
    double perShot = 0;        // heat % a shot (a beam: a second of it)
    double capacity = 0;       // J per % of heat (the whole gun)
    double cool = 0;           // per second: the share of its heat it sheds
    double meltAt = 160;       // heat % at which it melts
    int shotsToCutout = 0;     // from cold, firing flat out (a beam: tenths of a second)
    double coolSeconds = 0;    // from 100% down to 40%
};
Energy energy(const Design& d);
struct State { double heat = 0; bool venting = false, melted = false; unsigned rng = 0x9E3779B9u; };
enum class Shot { Fires, Blocked, Fizzles };
// a shot (frac 1) or a beam's slice of a second (frac dt): may it fire? Fires and Fizzles add the heat.
Shot shoot(State& s, const Energy& e, const EnergyDef& def, double frac = 1);
void cool(State& s, const Energy& e, double dt);

// a railgun --------------------------------------------------------------------------------------------------------
struct Rail {
    double lengthMm = 0;       // the rails: breech face to muzzle
    int coils = 0;             // parts marked magnet
    double superFrac = 0;      // the share of them that superconduct
    double eff = 0;            // at this heat
    double velocity = 0;       // m/s
    double joules = 0;         // the slug's energy
    int shots = 0;             // a battery's worth (at most the slugs a magazine holds)
};
Rail rail(const Design& d, double heatPct = 0);

// guns --------------------------------------------------------------------------------------------------------------
struct Barrel { double perShot = 0; double cool = 0; double massKg = 0; };   // C a shot, share shed a second
Barrel barrel(const Design& d);
constexpr double AMBIENT = 20, HOT = 350, FAILS = 500, RUINED = 750;
}
