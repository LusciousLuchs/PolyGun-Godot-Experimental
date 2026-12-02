// Gunsmith3D - Career mode (stage 1): a small gun business in a post-NFA America (every gun is legal to own).
// You design guns as always; here they're rated from the bench, built copy by copy (that takes hours), sold through an
// online store where buyers leave reviews, and built to order for customers' contracts. Days pass when you end them.
// No graphics here: the app's career screen (app/career, ui/panel_career) shows it and runs the slow bench tests.
#pragma once
#include "design.hpp"

#include <map>
#include <string>
#include <vector>

namespace career {

// Manufacturing (0.9.19, the owner's plan: do the steps yourself at the machines, or wait for the hours; machines that
// automate them later). A copy is made in steps, worked out from the gun's parts; each kind of step is one job per copy.
//   mill  solid metal or wood parts, cut on the milling machine      turn  round parts and barrels, on the lathe
//   print polymer parts (milled by hand, or a 3D printer)            weld  welded pieces, at the welding table
//   fold  thin flat metal parts, bent on the brake press              heat  hardening springs and the bolt, the furnace
struct StepNeed {
    std::string kind;            // mill, turn, print, weld, fold, heat
    int parts = 0;               // how many parts (or welded pieces) it covers
    double hours = 0;            // its share of the copy's build hours
    std::string part;            // the biggest of them (named in the minigame)
    std::vector<V2> shape;       // that part's outline (mill/print/fold/weld) or turned profile (turn), mm, about its middle
};
const char* stepName(const std::string& kind);      // "Milling", "Turning"...
const char* stepStation(const std::string& kind);   // the station type you do it at by hand: "station_mill"...
std::vector<StepNeed> stepsOf(const Design& d);
// The machines that do a step on their own, overnight (bought on the store, placed in a workshop like any station)
struct MachineKind { const char* id; const char* name; const char* blurb; const char* step; double price, upkeep; int perNight; };
const std::vector<MachineKind>& machineKinds();      // cnc, autolathe, printer, robotweld
const MachineKind* machineKind(const std::string& id);

// A gun's rating sheet, worked out from the gun and a bench test
struct GunSheet {
    std::string name;            // the blueprint's name (its file in Blueprints)
    bool rated = false;          // the bench test has been run
    double jamRate = 0;          // % of rounds that jammed in the test
    int fired = 0;               // rounds fired in it
    bool manual = false;         // worked by hand (bolt, pump, single shot)
    std::string cheats;          // the bench test ran with cheats on ("auto feed"...): "" for none
    std::string caliber;         // the cartridge's name
    double energy = 0, velocity = 0;   // J, m/s (muzzle)
    double massKg = 0;           // empty
    double recoil = 0;           // how hard it kicks: the gun's backward speed per shot, m/s
    double barrelMm = 0;
    double moa = 0;              // estimated group size, minutes of angle (smaller is better)
    int capacity = 0;            // rounds in a magazine (0: loaded one at a time)
    bool twoHands = false;
    bool posed = true;           // its hold is set in Pose (else nobody knows how it's held: one or two hands)
    int parts = 0;               // parts to make (not counting magazines' rounds)
    double buildHours = 0;       // to make one copy
    double materialCost = 0;     // $ of material in one copy
    std::vector<StepNeed> steps; // how a copy is made (stepsOf)
    bool energyGun = false;      // an energy weapon (the neon career): `energy` is its power in watts, it never jams
    std::string ekind;           // ...and its kind: plasma, bolt, beam, scatter
    double value() const;        // what a buyer thinks it's worth, $
    double quality() const;      // 0 .. 1: reliability, accuracy, handling together
};
// Everything but the bench test (instant). `jamRate`/`fired` come from a reliability test, run by the app.
GunSheet sheetOf(const Design& d);

struct Review { int day = 0; std::string gun, who, text; int stars = 3; };
struct Listing { std::string gun; double price = 0; bool active = true; int sold = 0; };
struct Build {                          // copies being made, in order
    std::string gun; int qty = 0; double hoursDone = 0;
    // the copy on the bench now: steps you've done by hand, and the chance it comes out flawed from how you did them
    std::vector<std::string> doneSteps;
    double risk = 0;
    // machines' work ahead: for each step kind, how many copies (from this one on; the next one if you did this one by
    // hand) it's already done for
    std::map<std::string, int> ahead;
};

// A customer's order to a brief. Paid on delivery, once the delivered gun passes the bench test.
struct Contract {
    int id = 0;
    std::string client, title, brief;
    // what it must be (0 / empty: anything)
    double minEnergy = 0, maxEnergy = 0;   // J at the muzzle: the class of round
    double maxJam = 0;                     // % jams in the test, at most
    double maxKg = 0;
    int minCapacity = 0;
    int hands = 0;                         // 1 one-handed, 2 two-handed, 0 either
    double maxMoa = 0;
    int qty = 1;
    double pay = 0;                        // $ for all of them
    int dueDay = 0;
    int state = 0;                         // 0 offered, 1 accepted, 2 delivered, 3 lapsed (missed or turned down),
                                           // 4 passed the bench test, waiting for its range demonstration
    bool demo = false;                     // a big order: after the bench test, you show it on the range
    std::string delivered, verdict;
};
// What the gun misses of the brief (empty: it meets it all)
std::vector<std::string> shortfalls(const Contract& c, const GunSheet& s);

// Stage 2: the people who build your guns, and the workstations they work at (placed in your workshop map)
struct Employee {
    std::string name, specialty;           // machinist (turned and cut parts), assembler (many parts), finisher (checks copies)
    double skill = 0.5;                    // 0 .. 1: how fast, and how rarely a copy comes out flawed; grows with the days
    double wage = 150;                     // $ a day
    int days = 0;
};
// Stage 3: someone at your counter
struct Walkin {
    int id = 0;
    std::string name, idName, request;     // the name on the form, the name on their ID, what they're after
    int hands = 0;                         // 1 a handgun, 2 a long gun, 0 anything
    double minEnergy = 0, maxEnergy = 0, budget = 0;
    std::string dob, idDob, idExpires;     // date of birth on the form and on the ID, and when the ID runs out
    std::string trouble;                   // "" a clean sale; else why they can't buy (the check denies them, or their
                                           // ID doesn't match the form, or it's expired): refuse, and call the police
    bool checked = false;
    std::string result;                    // the background check's answer: PROCEED or DENIED
    int state = 0;                         // 0 waiting, 1 sold, 2 sent away, 3 reported to the police
    int prop = 1;                          // the property they came into
    std::string interest;                  // a gun they saw on display there and want to see ("" none)
    // the paperwork (0.8.2): the transfer form they fill in, their ID, and the check you run
    std::string address, idAddress;        // what they wrote; what's on their ID
    std::string idNumber, idState;         // their licence (a made-up format)
    std::string sex, height, weight, birthPlace;
    std::string answers;                   // the form's questions (FORM_QUESTIONS), one letter each: Y, N, or ' ' left blank
    bool signedForm = true;
    std::vector<std::string> flaws;        // mistakes on the form they'd fix if handed it back: blank, unsigned, address, dob
    bool scanned = false;
    std::string scan;                      // the ID scanner's answer: VALID, EXPIRED, NOT VALID
    std::string txn;                       // the check's transaction number
    bool badPaper = false;                 // sold to with mistakes still on the form
    // (0.8.47) not everyone wants a gun: "gun", "ammo" (boxes of ammunition), "accessory" (a holster, a sling, a spare
    // magazine...) or "cleaning" (their own gun cleaned: a job for your bench). Only a gun needs the paperwork.
    std::string want = "gun";
    int qty = 1;                           // boxes they're after (ammo, accessories)
    std::string theirGun;                  // cleaning: the gun they brought in
    double jobHours = 0, jobPay = 0;       // cleaning: how long it takes, what they'll pay
    // what you'd got to at the counter, kept when you walk away from it: the check system's fields and the step open
    std::string typed[4];
    int step = 0;
    // (0.9.22) the neon career: the kind of energy weapon they're after ("" any), and who they are if they're someone
    // special ("stranger": the tall man in the leather jacket who wants a plasma rifle in the 40-watt range)
    std::string ekind, who;
};
// A job taken in at the counter (a gun to clean): done at your bench before the day's builds, paid when it's done
struct Job { int id = 0; std::string who, what; double hours = 0, done = 0, pay = 0; };
// Plain words for what's wrong with their paperwork (empty: nothing to see): mistakes on the form, an ID that doesn't
// match it or has run out, the scanner's answer, answers that mean they can't buy. For players who'd rather not read
// every line (Settings > Interface > Paperwork help).
std::vector<std::string> paperworkProblems(const Walkin& w);

// The transfer form's questions (a made-up form, in plain words). The first must be answered Yes; the rest No: any
// other answer means they can't buy.
const std::vector<std::string>& formQuestions();

// Properties (0.8, the owner's plan): you start selling out of your home garage and move up to a shack, a strip-mall unit
// and a warehouse, and can own several at once. Each is a fixed building (its walls and storefront come with it) that
// you fill as you like, up to its size; each is set to sell (a store: walk-ins, displays), make (a workshop: its
// workstations and staff count) or both.
struct PropertyKind { const char* id; const char* name; const char* blurb; double price, upkeep; int stations, staff; };
const std::vector<PropertyKind>& propertyKinds();   // garage, shack, retail, warehouse
const PropertyKind& propertyKind(const std::string& id);
struct Property {
    int id = 1;
    std::string kind = "garage";
    std::string role = "both";               // store, workshop, both
    std::string name;                         // "" = the kind's name
    std::map<std::string, int> stations;      // what's placed in it (from its map): bench, lathe, mill, qc, counter
    double rating = 0;                        // the store's rating, 0..5 stars (from its map: displays, decoration, light)
    std::vector<std::string> shown;           // the guns on its displays
    int city = -1;                            // where it is (places::cities()), -1 not chosen yet
    std::string address;                      // its made-up street address there
    bool sells() const { return role != "workshop"; }
    bool makes() const { return role != "store"; }
};

struct Career {
    bool on = false;
    double money = 6000;
    int day = 1;
    double reputation = 0;                 // 0 unknown .. 100 famous: more buyers, better contracts
    double hoursPerDay = 8;                // your own working day (employees add to this, later)
    std::map<std::string, GunSheet> sheets;
    std::map<std::string, int> stock;      // copies made and not yet sold
    std::vector<Listing> listings;
    std::vector<Build> builds;
    std::vector<Review> reviews;
    std::vector<Contract> contracts;
    std::vector<std::string> news;         // what happened at the end of the last day
    unsigned rng = 12345;
    int nextId = 1;
    double hoursToday = 0;                 // (hours already worked today by hand: none yet)
    // stage 2
    std::vector<Employee> staff, candidates;
    int candidatesDay = 0;
    int shopTier = 0;                      // your building: how many workstations fit (shopStations)
    std::map<std::string, int> stations;   // workstations placed in your workshop: bench, lathe, mill, qc (and counter)
    std::map<std::string, int> flawed;     // of the stock, copies with a flaw nobody caught (they jam more)
    // stage 3
    std::vector<Walkin> walkins;
    int badForms = 0;                       // sales made on forms with mistakes, since the last inspection
    // properties (0.8)
    std::vector<Property> props;
    int here = 1;                           // the property you're in
    // taxes: profit since the last tax day, paid each week (federal and your main property's state)
    double taxable = 0, taxesPaid = 0;
    int taxDay = 1;
    // accessories: plain boxes (magazines, ammunition, holsters, slings, cleaning kits...) sold in your stores
    int accessories = 0;                    // boxes in stock
    double accPrice = 45;                   // what you sell one for
    // (0.8.47) early income: boxes of ammunition sold at the counter, and cleaning jobs
    int ammo = 0;                           // boxes in stock
    double ammoPrice = 24;                  // what you sell a box for
    std::vector<Job> jobs;
    // (0.9.19) automation bought on the store: how many of each machine you own (they work once placed in a workshop)
    std::map<std::string, int> machines;
    // (0.9.22) which career: "" the gunsmith's (real guns, paperwork, contracts), "neon" an energy-weapon shop in a neon
    // city (energy weapons rated in watts, no paperwork, no contracts yet)
    std::string kind;
    bool strangerServed = false;            // neon: the tall stranger got his plasma rifle
    int strangerVisits = 0;
    bool neon() const { return kind == "neon"; }
};
void addStranger(Career& c);   // (neon) the tall stranger walks in now, first in the queue (tests, screenshots)
double energyWatts(const Design& d);
const char* placeName(const Career& c, const std::string& kind);   // a property kind's name (the neon city has its own)    // an energy weapon's power: its damage a second / 3.75 (a stock plasma rifle ~40 W)
Property* propertyById(Career& c, int id);
const Property* propertyById(const Career& c, int id);
void ensureProperties(Career& c);
// The home garage is only the starter: owning a retail unit or a warehouse moves the business out of it (it's dropped;
// buyProperty and ensureProperties do it). True if a garage went.
bool leaveGarage(Career& c);           // an older career: its one shop becomes its first property
bool buyProperty(Career& c, const std::string& kind, const std::string& role, std::string* why = nullptr);   // (the new one's id is the last in props)
bool sellProperty(Career& c, int id, std::string* why = nullptr);   // 60% back; never the last one
int stationRoom(const Career& c);           // workstations that count today: each making property's, up to its size
int staffRoom(const Career& c);             // employees you have room for
double dailyUpkeep(const Career& c);
void sumStations(Career& c);
void setLocation(Career& c, Property& p, int city);   // a property's city, and a made-up street address there
std::string propertyAddress(const Property& p);       // "" if it has no place yet
constexpr double ACC_COST = 18;             // a box of accessories, wholesale
bool buyAccessories(Career& c, int boxes, std::string* why = nullptr);
constexpr double AMMO_COST = 12;            // a box of ammunition, wholesale
bool buyAmmo(Career& c, int boxes, std::string* why = nullptr);
// a customer after ammunition or accessories: sold from stock at your price (no paperwork). True if they bought.
bool sellSupplies(Career& c, int walkinId, int boxes, std::string* why = nullptr);
// a customer's gun to clean: taken in as a job (paid when it's done, at the end of a day)
bool takeJob(Career& c, int walkinId, std::string* why = nullptr);
// The paperwork done for you: the form handed back if it has mistakes, the ID scanned, the check filled in from the
// ID and submitted. Returns the check's answer.
std::string doPaperwork(Career& c, int walkinId);
double taxRate(const Career& c);            // percent of profit, this week
double accessoryChance(const Property& p);  // the chance a customer in this store buys a box (accessory stands help)                // Career::stations from the making properties' own (call after a property's map changes)
// a person's body from their first name: "male", "female", or "" (a name either could have)
std::string bodyForName(const std::string& name);
int shopStations(int tier);                // workstations your building has room for
double shopUpgradeCost(int tier);          // to move up from this tier ($; 0: the biggest)
const char* shopName(int tier);
const char* tierName(double reputation);   // how well known you are
const char* tierName(double reputation, bool neon);   // ...in the neon city's words when neon
// Your working day plus your staff's, as today's workstations allow (per employee: their hours, and whether their
// station suits them)
double workHours(const Career& c);
void refreshCandidates(Career& c);         // a new few people looking for work (each week, or when asked)
bool hire(Career& c, int candidate, std::string* why = nullptr);
void letGo(Career& c, int employee);
// Stage 3: the counter. Run the check, then sell (true if they bought it), send them away, or call the police.
void runCheck(Career& c, int walkinId);   // (as if their ID's details were typed in right)
bool fixForm(Career& c, int walkinId);     // hand their form back: they correct its mistakes (true if there were any)
std::string scanId(Career& c, int walkinId);   // VALID, EXPIRED or NOT VALID
// the check system: what you typed in. NO MATCH (a typo, or details that aren't on their ID: try again), or PROCEED,
// DELAYED (not today) or DENIED for the person on the ID
std::string submitCheck(Career& c, int walkinId, const std::string& last, const std::string& first, const std::string& dob, const std::string& idNumber);
bool sellToWalkin(Career& c, int walkinId, const std::string& gun, double price, std::string* why = nullptr);
void refuseWalkin(Career& c, int walkinId, bool police);
// Stage 4: a big order's range demonstration: hits on paper out of the rounds fired. Paid if it passes.
bool demoResult(Career& c, int contractId, const std::string& gun, int hits, int shots);
constexpr int DEMO_SHOTS = 20, DEMO_HITS = 12;
Career newCareer(unsigned seed, const std::string& kind = "");
std::string careerToJson(const Career& c);
bool careerFromJson(const std::string& text, Career& c);

// Start making copies: pays for their material now. False (and why) if you can't.
bool startBuild(Career& c, const std::string& gun, int qty, std::string* why = nullptr);
// Manufacturing by hand: the next build that still needs this kind of step on its current copy (-1: none)
int buildNeeding(const Career& c, const std::string& kind);
// Whether the build's current copy still needs this step
bool stepPending(const Career& c, int buildIndex, const std::string& kind);
// A step done by hand at its machine, scored 0 (botched) .. 1 (perfect). Under 0.15 the work is scrapped (its share of the
// material lost, the step still to do); otherwise it's done, its hours count, and a rough job raises the copy's chance
// of coming out flawed. The copy is finished as soon as every step is done. Reported in `msg`.
struct StepResult { bool done = false, scrapped = false, copyFinished = false, flawed = false; double lost = 0; std::string msg; };
StepResult doStep(Career& c, int buildIndex, const std::string& kind, double score);
bool buyMachine(Career& c, const std::string& id, std::string* why = nullptr);
// how many of a machine are working (owned, and placed in a workshop)
int machinesWorking(const Career& c, const std::string& id);

// The end of the day: the day's hours go into the builds in order; online buyers order (from stock) and some leave
// reviews; new contracts come in, overdue ones lapse. Reported in c.news.
void endDay(Career& c);
// Hand a contract the copies (from stock) of a gun whose sheet was just tested. Paid if it meets the brief; if not, the
// copies come back and the verdict says why. True if paid.
bool deliver(Career& c, int contractId, const std::string& gun, const GunSheet& tested);
// A sale refused at the counter is fine; a sale to someone who failed the check is a fine and a hit to reputation
// (the owner's choice: no harsher consequence in a cozy game). (Used by the storefront, stage 3.)
void soldToProhibited(Career& c);

// (tests, screenshots) n more customers at that property's counter
void addWalkins(Career& c, int n, int prop);
}  // namespace career
