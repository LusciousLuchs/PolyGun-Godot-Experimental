#pragma once
// Muzzle loaders and percussion caps (0.10.2, the owner's: "muzzle loaders with powder and ball and percussion caps,
// which should be standardised, and paper cartridges; variable calibre rather than a set ammo type; being soft lead,
// a slightly larger ball should still fit").
//
// A barrel loaded from the muzzle (BarrelDef::kind "muzzle") has no chamber: a breech plug closes its back end. Its load
// is worked out here from the bore, the powder and the ball, not picked from a list, and handed to the rest of the game
// as an ordinary Cartridge (kind "muzzle") so firing, recoil, sound and the range need nothing special. Loading is done
// by hand, step by step (powder, ball, ram, cap), each taking its time; mistakes (no ball, two charges, a ball not rammed
// home, a ball down a dry barrel) do what they would. Caps come in the standard sizes; the nipple takes one size.
#include <string>
#include <vector>
#include "design.hpp"

namespace sim { struct Sim; }

namespace muzzle {

struct CapSize { const char* id; const char* name; double dia; double seconds; double misfire; };
const std::vector<CapSize>& capSizes();                    // #10, #11, #12, musket (top hat)
const CapSize& capOf(const std::string& id, double boreMM); // the one named, else the usual for that bore
const CapSize& capFor(const Design& d);                     // the gun's nipple
struct Caliber { const char* name; double mm; };
const std::vector<Caliber>& calibers();                     // common bores, .31 to .75
std::string caliberName(double mm);                         // ".54" (hundredths of an inch)

double plugLength(const BarrelDef& b);                      // mm of breech plug at the back of the bore
bool boreEnds(const BodyDef& b, V2& face, V2& muzzle);      // the plug's face and the muzzle (design mm)
double boreLength(const BodyDef& b);                        // plug face to muzzle, mm
double usualGrains(const BarrelDef& b, double boreLen);
double grains(const BarrelDef& b, double boreLen);          // as set, else the usual
double ballDia(const BarrelDef& b);                         // as set, else the usual fit
double ballMass(const BarrelDef& b);                        // g, one projectile
const char* shotName(const std::string& shot);
struct Fit {
    double over = 0;        // mm the ball (with its patch) is bigger than the bore (< 0: windage, it rattles)
    bool goes = true;       // it can be started down the bore at all
    double rams = 1;        // how much longer it takes to ram (tight is slow)
    double loss = 1;        // share of the speed it keeps (gas blows past a loose ball)
    double spread = 0;      // radians either way (smoothbore, a ball the rifling doesn't take, windage)
    bool grips = true;      // the rifling takes it (spins it)
    std::string words;      // in game terms
};
Fit fitOf(const BarrelDef& b);
double velocity(const BarrelDef& b, double grains, double massG, double boreLen);   // m/s for that much powder behind that weight
Cartridge loadOf(const BodyDef& barrel);                    // the usual load as a cartridge (kind "muzzle")
V2 nippleAt(const Design& d, int chamber = 0);              // where the cap sits (design mm)

// ---- in the simulation (the Sim's own fields: muzzleCh, charge, fired, capped, loading)
void setup(sim::Sim& S);                    // at build: which chambers are loaded from the muzzle, start loaded and capped
bool isMuzzle(const sim::Sim& S, int k);
bool anyMuzzle(const sim::Sim& S);
bool needsCap(const sim::Sim& S, int k);    // fired by a percussion cap
bool anyCaps(const sim::Sim& S);
int capIndex(const sim::Sim& S, int k);     // its place in Sim::capped (a cylinder: the chamber in line)
bool capFails(sim::Sim& S);                 // the cap goes off but doesn't light the charge (a roll against its size's rate)
void shot(sim::Sim& S);                     // the swapped-in muzzle chamber fires: what it throws, burst/bulged barrels
enum Step { Powder, Ball, Paper, Ram, Cap, Cock, PullBall, STEPS };
const char* stepName(int step);
double stepTime(const sim::Sim& S, int step, int chamber);
void queue(sim::Sim& S, int step, int chamber, double grains = 0);   // one step, after whatever is being done
int reload(sim::Sim& S);                    // queue everything to make it ready (loads for empty bores, caps, cock); loads queued, -1 if nothing to do
bool busy(const sim::Sim& S);
std::string doing(const sim::Sim& S);       // "Ramming it home  1.2 s" ("" when idle)
void tick(sim::Sim& S, double dt);          // (sim::run calls it)
double ramrod(const sim::Sim& S, int& chamber);   // the ramrod's tip down the bore, 0 muzzle .. 1 home (< 0: not in use)
void loadNow(sim::Sim& S);                  // everything loaded, rammed, capped and cocked at once (the reliability test)
bool cock(sim::Sim& S);                     // the built-in hammer drawn back by the thumb; false if it isn't cocked that way
std::string state(const sim::Sim& S, int k);   // what's down this bore, in words
bool lastShot(const sim::Sim& S, int k, double& v, double& massG, int& balls);   // the last muzzle shot from chamber k

}  // namespace muzzle
