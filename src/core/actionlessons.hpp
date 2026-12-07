#pragma once
// Working actions, built step by step on the blank frame (0.10.6, the owner's backlog: "tutorials for working weapon
// systems: blowback, short recoil, long recoil, bolt action, gas operated, gas operated with a rotating bolt").
// The lessons' "Do it for me" buttons call these, and the tests build every action from them and fire it, so a player
// who gets stuck always ends up with a gun that works. Nothing here is special-cased in the physics: each stage only
// adds ordinary parts, joints and settings, the same ones the tools make.
#include "design.hpp"
#include <string>
#include <vector>

namespace actlessons {
struct ActionLesson { const char* key; const char* title; std::vector<const char*> stages; };
const std::vector<ActionLesson>& actionLessons();
// (0.10.19, the owner's: "a lot of people are having trouble just getting started; the tutorial needs to guide the player
// step by step through making some basic firearms") whole guns for beginners: a magazine-fed pistol and a bolt-action
// rifle, each built from the Barrel tool's barrel, plain blocks, a fitted magazine and the usual joints. Real feeding.
const std::vector<ActionLesson>& gunLessons();
bool isGunLesson(const std::string& key);
// adds one stage of that action to the design (a stage already there is left alone); "" or what went wrong
std::string build(Design& d, const std::string& action, const std::string& stage);
// whether the design already has that stage (made by the player's own tools or by build)
bool done(const Design& d, const std::string& action, const std::string& stage);
// every stage in turn, from the blank frame
Design buildAll(const std::string& action);
// the parts a stage works on, found by name, else by role (so the player's own parts are used where they drew them)
int barrelOf(const Design& d);
int boltOf(const Design& d);
}
