// Gunsmith3D - mechanism solver.
// Planar rigid bodies (x, y, in-plane angle) plus an optional roll angle about each body's bore axis,
// solved with XPBD at 8 kHz. Units inside: metres, kg, seconds. Design data stays in mm.
#pragma once
#include <array>
#include "design.hpp"
#include <deque>
#include <memory>
#include <string>
#include <vector>

namespace sim {

constexpr double H = 1.0 / 8000.0;   // substep, seconds
constexpr double D2R = 3.14159265358979323846 / 180.0;

// Where a physical cartridge is: on the bench or in a hand, guided in by hand, under the magazine lips,
// loose in the action, or held on the breech face by the extractor.
enum class RS { None, Loose, Staged, Presented, Free, Clawed, Tube };  // Tube: being pushed out of a tube magazine

struct Body {
    double tilt = 0;                     // presented round tipped nose-up by a feed ramp (rad, <= 0)
    const BodyDef* d = nullptr;
    std::string id;
    bool fixed = true;
    double x = 0, y = 0, a = 0, x0 = 0, y0 = 0;
    double vx = 0, vy = 0, w = 0, roll = 0, wr = 0;
    double m = 0, I = 0, invM = 0, invI = 0, Ir = 0, invIr = 0, rmin = 0, rmax = 0;
    double damp = 0;
    std::vector<V2> lp, samples;          // local polygon and boundary samples (m)
    // parts with many corners: which edges can be near a point (a grid over the part) and which edges cross each
    // horizontal band (for inside tests), so a contact looks at a few edges instead of all of them. Built by resample.
    struct Accel {
        size_t n = 0;                     // lp.size() it was built for (0 = none)
        double x0 = 0, y0 = 0, cell = 1, band = 1, y0band = 0;
        double lb[4] = {0, 0, 0, 0};      // the outline's own box (local)
        int gw = 0, gh = 0, nb = 0;
        std::vector<std::vector<int>> near; // per grid cell: edges within the contact reach of some point in it
        std::vector<std::vector<int>> close; // per grid cell: edges within `tight` of some point in it (shallow contacts)
        double tight = 0;
        std::vector<std::vector<int>> bands;
    } acc;
    std::vector<std::vector<V2>> cav;     // carved parts: cuts through this slice (local, m, convex). Empty for most parts
    std::vector<std::array<double, 4>> cavBox;   // each cut's box (x0, y0, x1, y1), to skip the ones nowhere near (setCavs)
    mutable double trigA = 1e300, trigC = 1, trigS = 0;   // cos/sin of `a`, kept while it doesn't change (wpt, lpt)
    bool slice = false;                  // one of the extra depth slices of a carved part (the part itself is the main slice)
    double fx = 0, fy = 0, tq = 0, tr = 0, px = 0, py = 0, pa = 0, pr = 0;
    double bb[4] = {0, 0, 0, 0};
    double z = 0, zh = 0;                // depth: centre and half thickness (m)
    double rfx = 0, rfy = 0;             // fixed parts: constraint impulse taken this substep (N s), for felt recoil
    // welded parts form one rigid assembly: a piece rides on its root, and pushes on it
    Body* root = nullptr;                // set on pieces: the part this one is welded to
    V2 off;                              // piece centre in the root's frame (m)
    double aOff = 0;
    std::vector<Body*> pieces;           // set on roots
    // parts welded to a rotating bolt turn with it: their outline and depth follow the bolt's roll
    Body* rollParent = nullptr;
    std::vector<V2> lp0;                 // outline at roll 0 (local, m)
    double z0 = 0, zh0 = 0, axisDy = 0, axisDz = 0;  // depth at roll 0; this part's centre relative to the bolt's axis (m)
    double rollShaped = 0;               // roll the current outline was built for
    bool isMag = false;                  // removable magazine
    bool builtInMag = false;             // a built-in magazine (internal box, tube): feeds the gun, loaded in place
    bool loose = false;                  // free body under gravity (dropped magazine)
    bool grounded = false;
    int rounds = 0;                      // magazines: rounds inside
    std::string tmpl;                    // spawned copies: id of the design part they copy
    // loose cartridges
    bool isRound = false;                // a physical round you can pick up and load
    bool staged = false;                 // sitting in the open action on the bore line, ready to be pushed home
    bool gone = false;                   // went into the chamber (the body is parked; skip it)
    double headLx = 0;                   // local x of the cartridge head (m); the round points along local +x
    double stageS = 0;                   // staged: how far the head sits behind the chamber (m)
    RS rs = RS::None;
    bool isCase = false;                 // an empty case (fired)
    bool inChamber = false;              // its nose went into the chamber mouth straight: the chamber now guides it
    int slot = 0;                        // which chamber it belongs to (several chambers: see Sim::chambers)
    bool wasOut = false;                 // has been clear of the chamber (so going back in means seating it)
    bool thrown = false;                 // knocked off the extractor (a case, or a live round racked out): it falls through
                                         // the action and lands on what's below rather than pushing it
    double vz = 0;                       // sideways speed (m/s): cases leaving through the ejection port, parts sliding across
    bool zFree = false;                  // a root that slides across the gun (BodyDef::acrossMin/Max), with its pieces
    double zBuilt = 0;                   // depth as built (m): where it's drawn
    // (0.10.17) a root whose welded piece swings out across the gun about a hinge in the side view (BodyDef::swing)
    const BodyDef* swDef = nullptr;      // the piece's part that has the hinge (null: it doesn't swing)
    double sw = 0, swv = 0, swI = 0;     // its swing (rad, + toward you), speed (rad/s), inertia about the hinge (kg m^2)
    double swX = 0, swY = 0, swA = 0;    // where it is held in the side view while swung out
    bool swOut = false;                  // swung out past 1 degree: held in the side view, not colliding there
    Body* mag = nullptr;                 // presented: the magazine holding it
    V2 lipsL, feedL;                     // presented: where its head starts and the feed direction, in the magazine's frame
                                         // (leaving a tube: the tube's mouth and the way out)
    V2 liftL{0, -1};                     // presented: the way the follower pushes it (toward the lips), in the magazine's frame
    int sideFeed = 0;                    // presented by a side magazine: which side (+1 right, -1 left). It sits in the bolt's
                                         // path; whatever rides over it pushes it back into the magazine sideways
    bool pushedIn = false;               // ...and it's pushed in just now
    V2 clawB, clawR;                     // clawed: the extractor's grip, on the breech and on the cartridge (local, m)
    Body* top = nullptr;                 // magazines: the round held up under the lips (physical feeding)
    Body* pawl = nullptr;                // belts: the part whose stroke moves the belt on
    bool pawlArmed = false, indexReady = true;  // belts: the pawl has caught the next link; a round is ready to come into the tray
    double zFeed = 0;                    // presented by a double-position magazine: how far off the centre line it started (m);
                                         // it comes into the chamber at an angle sideways
    double zVis = 0;                     // ...and where it's drawn, easing to the centre. It collides as if centred: the example
                                         // actions are built only as wide as a single stack (a wider action would make this real)
    double idle = 0;                     // seconds (real time) lying untouched: spent cases and dropped magazines are tidied away
    int born = 0;                        // spawned copies: the order they came in (the oldest goes first when there are too many)
};

enum class JT { Pin, Weld, Track, Spring, Cam, Lug, Latch, Magwell, AutoLug };   // (AutoLug: a turning bolt's own lock, see finishBuild)
enum class LatchState { Armed, Hold, Released };

struct Joint {
    std::vector<double> pathAng;         // magwell: the magazine's tilt at each path point (rad)
    const JointDef* j = nullptr;
    int defIndex = -1;
    JT type = JT::Pin;
    Body* A = nullptr;
    Body* B = nullptr;
    Body* R = nullptr;
    V2 la, lb, rel0, relR0, relRA0;     // (relRA0: an action lock's release part, measured from the held part)
    std::vector<V2> path;
    LatchState state = LatchState::Armed;
    bool engaged = false;
    double force = 0;
    bool attached = false, latched = false;  // magwell
    bool merged = false;                     // weld inside a rigid assembly: nothing left to solve
    V2 nrm;                                  // leaf spring: push direction in A's frame
    double un = 0;                           // AutoLug: radians the bolt turns from shut before it's free to move
    double strength = 0;                     // AutoLug: its designed lugs against the shot (< 1: they shear on it; 0: not designed)
    bool broken = false;                     // AutoLug: the lugs have sheared off: nothing holds the bolt any more
    bool raceway = false;                    // AutoLug: away from home it's held fully turned (a straight pull's head: its lugs in their raceways)
    double zOut = 0;                         // magwell of a side magazine: how far it has slid out sideways (m)
    bool buckled = false;                    // coil spring with no guide rod, bent sideways
    double bow = 0;                          // ...by this much at its middle (m)
};

// A control (trigger, button, lever) pushed by a key in Test mode.
struct Pusher {
    Body* b = nullptr;
    V2 l;                   // local point (m)
    double dx = -1, dy = 0; // world push direction
    double force = 25;      // N
    std::string key;        // fire, magrelease, k1..k4
    bool on = false;
    // the finger: it presses toward a point that moves at finger speed, with at most `force` newtons
    bool wasOn = false;
    V2 anchor;              // where the control point was when the press began (world, m)
    double ext = 0;         // how far the finger has pressed along the push direction (m)
    double heldT = 0, moved = 0;   // this press: how long (s), and the furthest it has gone along the push (m)
    bool stuckTold = false;        // (the app has said this press isn't moving it)
};

enum class Ev { Bang, Eject, EjectLive, Click, Chambered, Malfunction, MagLoaded, ClipOut, Index, Cap };   // Cap: a percussion cap went off and nothing else did   // Index: a cylinder turned one chamber  // MagLoaded: a round pushed into a magazine  // EjectLive: an unfired round thrown out

// What can go wrong when a gun cycles. Physical feeding lets these happen for real.
enum class Malf { None, FailureToFeed, DoubleFeed, Stovepipe, FailureToEject, FailureToReturn, LightStrike, FailureToCock, LugsSheared, Overheated, Count };
const char* malfName(Malf m);
const char* malfAdvice(Malf m);
struct Event { Ev kind; double t; };

struct Sim {
    Design design;                       // private copy; bodies point into it
    // barrel heat (0.9.24, heat.hpp): degrees C; past heat::FAILS rounds misfire more and more (Malf::Overheated, a
    // click: pull again); past heat::RUINED the barrel is ruined (the range throws its shots wide and slow)
    double barrelC = 20, barrelPer = 0, barrelCool = 0;
    bool barrelRuined = false;
    int heatMisfires = 0;
    unsigned heatRng = 0x2545F491u;
    std::vector<Body> bodies;
    Body world;
    std::vector<Joint> joints;
    std::vector<std::unique_ptr<JointDef>> autoJoints;   // joints the simulation adds itself (a turning bolt's lock)
    std::vector<std::pair<Body*, Body*>> pairs;
    // Physics failsafe (0.9.13): what each pair of parts costs (sampled every 32nd substep, seconds, fading), pairs the
    // failsafe stopped colliding, the round handling's cost, how long the physics has been over its budget, and what it
    // did, for the bench and range to show (taken and cleared by the caller)
    std::vector<float> pairCost; std::vector<char> pairOff;
    float roundCost = 0; long costTick = 0; double overT = 0;
    std::vector<std::string> notices;
    double t = 0, fireT = -1e9;
    bool trigger = false, pressed = false;
    bool chambered = true, inTransit = false, spent = false;
    int rounds = 0, shots = 0;
    std::vector<Event> events;
    Body* BR = nullptr;
    Body* CH = nullptr;
    V2 faceB, faceC, muzC;
    bool hasFace = false, hasMuzzle = false;
    struct Hand { bool on = false; Body* b = nullptr; V2 l, t; bool zSet = false; double tz = 0; } hand;   // (zSet: the hand also
                                         // moves it across the gun, to depth tz (m) at its grip)
    Hand animHand[2];                    // an animation's firing and support hands, each holding a part (same grip as the mouse)
    // a recorded animation playing (Design::anims): which, how far in (s of simulated time; < 0 = none), and how many
    // of its keys have passed (their events done)
    std::string animSlot;
    double animT = -1;
    size_t animKeysDone = 0;
    double animWait = 0;                 // how long it has waited for a gripped part to catch up (follows the gun)
    // a stripper clip in an animation (key events clipin / strip / clipout): rounds left on the clip in the hand (-1:
    // no clip), and while stripping, the rounds go into the magazine one by one between stripFrom and stripTo
    int clipLeft = -1, stripTotal = 0, stripDone = 0;
    double stripFrom = 0, stripTo = 0;
    // (0.10.20) the clip sits in its guides over the magazine once the stripping starts (until it's flicked out); a
    // strip with no animation (the bench's R, the range) runs on its own clock (< 0: none)
    bool clipSeated = false;
    double stripClock = -1;
    bool animTurning = false;            // it's turning a part (the bolt-turning grip is the animation's)
    struct { bool on = false; Body* b = nullptr; double t = 0, arm = 0; } rollHand;  // arm: lever (m) limiting the torque; 0 = no limit
    double handStrength = 250;           // N, the most force your hand applies (a firm pull: a stiff action like the long-recoil gun needs it)
    bool magRelease = false;             // magazine release button held
    double groundY = 0.3;                // m, baseplate height for loose parts
    // The gun simulates in its own frame. frameAccel is gravity (and, in a game, the shooter's motion) as felt
    // in that frame; frameForce is what the frame feels back from the moving parts: the recoil in your hands.
    V2 frameAccel{0, 9.81};              // m/s^2, gun frame (y down)
    V2 frameForce;                       // N, on the fixed parts this substep
    double recoilPeak = 0;               // N, largest rearward frame force since the last shot (1 ms average)
    double recoilWin[8] = {0};           // last 1 ms of rearward frame force
    int recoilIdx = 0;
    double recoilImpulse = 0;            // N s, rearward impulse into the frame since the last shot
    int mwIdx = -1;                      // magwell joint index
    const BodyDef* magTmpl = nullptr;    // design magazine, copied for new magazines
    std::deque<BodyDef> extraDefs;       // definitions of spawned magazines
    int spawned = 0;
    std::vector<Pusher> pushers;
    std::string feedMode = "magazine";   // magazine, internal, single
    bool strikerIgnition = false;
    Body* STR = nullptr;                 // striker / firing pin
    V2 strTip;                           // its tip, local (m)
    bool primed = true;                  // striker must back off before it can fire again
    // the built-in hammer or striker (no drawn parts)
    bool cocked = true;                  // ready to fall
    int burstLeft = 0;                   // shots left in this burst
    double igniteAt = -1;                // when the falling hammer reaches the primer (s); -1 = not falling
    bool deadPull = false;               // the last pull found it down (single action): the trigger did nothing
    // an open bolt (BreechDef::openBolt): the sear holds the breech part back; let go, it runs and fires as it closes
    // bolt hold-open (BreechDef::holdOpen): caught open on an empty magazine
    bool held = false;                   // held open
    bool hasEmptyKey = false;            // a control part lifted when the magazine is empty (worked out at build)
    bool holdArmed = true;               // it can catch (not while a released slide runs home past it)
    bool slideRelease = false;           // the slide release is pressed (a key)
    double lockAsk = 0;                  // (0.10.15) the catch pushed up by hand (K with the slide forward, or an animation's "lockback"):
                                         // for this long (s) it catches the breech once it's back past the catch, whatever the magazine
    double releaseAsk = 0;               // an animation's "release": the catch pressed down for this long (s)
    bool lockedByHand = false;           // caught that way: a hand still on the action doesn't lift it off until it has let go
    bool searHeld = false;               // the sear has the bolt
    bool searUp = true;                  // the sear will catch the bolt as it comes back past it
    bool boltFree = false;               // let go by the trigger: it fires when it closes on a round
    double homeT = -1;                   // when it got home with nothing to fire (a moment's grace for the round to seat)
    // gas ports (BreechDef::gas): the gas in each piston's cylinder since its bore last fired
    struct GasRun { Body* P = nullptr; double pc = 0, vol = 0, shot = -1e9, impulse = 0; V2 start; bool vented = false; };
    std::vector<GasRun> gas;
    bool gripped = false;                // the extractor has the chambered round (the breech closed on it)
    // physical feeding: rounds come up under the magazine lips, are stripped, ride the feed ramp, enter the chamber
    // only if they arrive straight, and are pulled out by the extractor and kicked clear by an ejector you draw
    bool physicalFeed = false;
    // cheats (sim::cheats(), set when it's built): auto feed (rounds go from the magazine into the chamber the simple way,
    // whatever the magazine and feed path are like) and brute force (an action that didn't cycle, or jammed, is
    // worked by an unseen strong hand straight away)
    bool cheatFeed = false, cheatForce = false;
    bool fcgOk = true;                   // it has fire control (hasFireControl): without, the trigger does nothing
    double cheatShot = -1e9, cheatOpen = 0, cheatT = -1e9;
    bool cheatDone = true;
    std::vector<double> chamberR;        // chamber radius every 0.5 mm from the chamber face (m)
    double gunBox[4] = {0, 0, 0, 0};     // x0, y0, x1, y1 (m) of the gun as drawn
    double gunZmin = 0, gunZmax = 0;     // depth the gun's parts span (m): a case beyond it has left the gun
    Malf malf = Malf::None;              // the jam the gun is in right now
    int malfCount[(int)Malf::Count] = {0};
    int fed = 0;                         // rounds fed into the chamber by the action
    double stuckT = 0;                   // how long the action has sat open and still
    bool breechSprung = false;           // a spring closes the breech (self-loading): a stuck open action is a jam
    bool cycledOpen = false;             // the breech opened far enough to pick up the next round
    // shot-to-shot variation (the reliability test sets these; 1 and 0 for a plain shot)
    double powerScale = 1;               // this round's power against the cartridge's nominal impulse
    double limp = 0;                     // how loosely the gun is held, 0 firm .. 1 free: the frame recoils with the slide
    // Several chambers. Each has its own breech face, bore and state. The chamber being worked on is in the fields
    // above (BR, CH, faceB ... gripped); useChamber() swaps another one in. Chamber 0 is the gun's first, and the one
    // the magazine feeds. With one chamber nothing is ever swapped and everything behaves as it always has.
    struct Chamber {
        Body* BR = nullptr; Body* CH = nullptr;
        V2 faceB, faceC, muzC;
        bool hasFace = false, hasMuzzle = false;
        bool chambered = false, inTransit = false, spent = false, gripped = false, cycledOpen = false;
        double shotT = -1e9;             // when this chamber last fired (its pressure lasts the cartridge's burn time)
        Cartridge cart;                  // what it's cut for (moved in and out of design.breech.cart with the rest)
        std::vector<double> chamberR;
        double impulse = 0;
    };
    std::vector<Chamber> chambers;       // [cur] is stale while it's swapped in
    // a revolving cylinder (BreechDef::cylinder): what each of its chambers holds (0 empty, 1 a live round, 2 a fired
    // case), which one is in line with the bore (its state lives in chamber 0's fields above: cyl[cylAt] is stale), and
    // the part that turns it, with how far through its stroke it is
    std::vector<int> cyl;
    int cylAt = 0;
    Body* cylBy = nullptr;
    bool cylPivot = false, cylArmed = true;
    double cylFrac = 0;                  // 0..1 of the way to the next chamber (for the eye)
    int cur = 0;                         // which chamber is in the fields above
    int nextChamber = 0;                 // fired in turn: the one to try first on the next pull
    // Muzzle loading and percussion caps (0.10.2, core/muzzle.cpp). Per chamber: whether it's loaded from the muzzle,
    // what's down its bore (powder under the ball, powder poured on top of a ball that went down dry, balls, rammed),
    // and the last shot it fired. Caps: one per chamber that a cap fires (and per cylinder chamber, after the others).
    // A muzzle-loaded chamber's `chambered` is "there's powder in it to go off".
    struct Charge { double grains = 0, over = 0; int balls = 0; bool rammed = true; };
    struct Fired { double v = 0, mass = 0; int balls = 0; };
    std::vector<char> muzzleCh;
    std::vector<Charge> charge;
    std::vector<Fired> fired;
    std::vector<char> capped;
    bool handCocked = false;             // the built-in hammer is cocked by the thumb (B), not by the action (a muzzle loader)
    double shotPower = 1;                // this shot's push against the cartridge's (a muzzle load's own charge)
    struct LoadStep { int kind = 0, chamber = 0; double dur = 0, grains = 0; };
    std::deque<LoadStep> loading;        // loading by hand, step by step: the first is being done
    double loadT = 0;                    // how far into it (s)
    unsigned capRng = 0x9E3779B9u;

    Body* find(const std::string& id);
};
void useChamber(Sim& S, int k);          // swap chamber k's state into the working fields (no-op with one chamber)
bool hasCylinder(const Sim& S);
void cylinderIndex(Sim& S);              // turn it one chamber (the next comes in line with the bore)
int cylinderLive(const Sim& S);          // live rounds in it, the one in line included
int cylinderReload(Sim& S);              // swing it out: empty every chamber, fill them all; rounds put in
double cylinderAngle(const Sim& S);      // degrees it has turned from where it was drawn (for the eye)
int chamberCount(const Sim& S);
bool anyChambered(Sim& S);               // a live round in any chamber
int chamberedCount(Sim& S);

std::unique_ptr<Sim> build(const Design& d);
void substep(Sim& S);
constexpr double PHYSICS_BUDGET_MS = 14;   // the bench and range: physics past this much real time a frame slows down instead
int run(Sim& S, double dt, int maxSteps = 0, double budgetMs = 0);   // budgetMs > 0: stop early past that much real time
                                                                    // (the game slows instead of freezing) and run the failsafe
// Cheats, for fun: not realistic. Every gun built while one is on uses it (bench, range, reliability tests, career);
// reports say so.
struct Cheats { bool autoFeed = false, bruteForce = false; };
Cheats& cheats();
std::string cheatsOn(const Sim& S);   // "" or "auto feed, brute force" (what this gun was built with)
void bruteForceTick(Sim& S);         // (run() calls it)
bool inBattery(const Sim& S);
double breechGap(const Sim& S);                // mm
V2 wpt(const Body& b, V2 l);                   // local (m) -> world (m)
V2 lpt(const Body& b, V2 w);                   // world (m) -> local (m)
double axial(const Body& A, const Body& B, V2 rel0);
V2 designToWorld(const Sim& S, const std::string& bodyId, V2 pmm);  // design point (mm) carried by body -> current (mm)

// magazines
Joint* magwell(Sim& S);
double holdPoint(const BreechDef& br);                    // mm open where a bolt hold-open catches
double searPoint(const BreechDef& br);                    // mm open where an open bolt's sear holds it
Body* seatedMag(Sim& S);                                   // attached and latched, or null
Body* spawnMagazine(Sim& S, V2 centreMM, bool seat);      // full magazine; seat=true puts it straight in the well
void dropMagazine(Sim& S);                                 // unlatch and pull the seated magazine out
void quickReload(Sim& S);                                  // drop the old magazine, seat a full one
// Recorded animations: start one (false if that slot has no keys: do the plain action instead), and whether one is
// playing. While it plays, its hands grip and move parts every substep.
bool playAnim(Sim& S, const std::string& slot, bool exact = false);   // a slot with versions ("reload~2"...) plays one of them at random (exact: just that one)
bool animPlaying(const Sim& S);
int clipInHand(const Sim& S);                              // rounds on a stripper clip the animation holds (-1: none)
int clipSeatedLeft(const Sim& S);                          // (0.10.20) rounds on a clip seated over the magazine (0: empty, still there; -1: none)
Body* clipTarget(Sim& S);                                  // the magazine a clip strips into (seated, else built in)
int benchStrip(Sim& S, int most = 1 << 30);                                  // seat a clip and strip it over half a second or so (no animation): rounds it will load, 0 if it can't
double clipSlide(const Sim& S);   // (0.10.0) while a clip is stripped: how far the next round has gone off it into the magazine (0..1), else -1
AnimHands animHandsNow(const Sim& S);                      // where the hands are now (the pose's hold when none plays)
bool magLoadPoint(const Sim& S, const Body& M, V2& w);     // where to hold a round to push it into this magazine (m)
int fillMagazines(Sim& S);
Body* clipMagazine(Sim& S);                                // the magazine stripper clips load (seated, else built in), when the gun takes them and it has room
bool clipOpen(Sim& S);                                     // the action open far enough for a clip to be stripped in over the magazine
int stripClip(Sim& S, int most = 1 << 30);                 // one clip's worth into it if the action's open (at most `most`); rounds added                                 // top up every magazine (seated and on the bench); rounds added
// Remove spent cases that have lain on the bench `caseLife` seconds, and magazines out of the gun (full or empty) nobody
// has touched for `magLife` seconds; and keep at most `maxLoose` magazines lying out, clearing the oldest first (never one
// in the gun or in the hand). Real time, so slow motion doesn't keep them about. Returns how many were removed.
int tidy(Sim& S, double dt, double caseLife = 10, double magLife = 20, int maxLoose = 6);
int looseMagazines(Sim& S);
void retireBody(Sim& S, Body& b);                          // take a spawned or loose body away (its room is reused)                                // magazines lying out of the gun (not held)
bool handLoad(Sim& S);                                     // drop a round straight into an open chamber (shortcut)
// loose rounds: physical cartridges. Hold one in the open action, in line with the bore and in front of the
// breech face, and it drops into place; closing the breech (or pushing it by hand) seats it in the chamber.
Body* spawnRound(Sim& S, V2 headMM, double vx = 0, double vy = 0);  // head position in mm, velocity m/s
Body* dropIntoChamber(Sim& S, int k);                             // a round pushed home into chamber k of an open action
int looseRounds(const Sim& S);                                       // rounds lying about (not chambered)
struct BoreLine { bool ok = false; V2 face, dir; double faceS = 0, faceLat = 0; };
int jamCount(const Sim& S);
BoreLine boreLine(const Sim& S);   // chamber mouth (m), bore direction, and where the breech face sits along it
void setKey(Sim& S, const std::string& key, bool down);    // press or release the controls bound to a key
bool hasControl(const Sim& S, const std::string& key);

// geometry helpers shared with the app
double polyArea(const std::vector<V2>& p);
V2 polyCentroid(const std::vector<V2>& p);
bool inPoly(double x, double y, const std::vector<V2>& p);
V2 closestOnSeg(V2 p, V2 a, V2 b, double* d2);
bool solidPoint(const Body& A, V2 l, V2& bq, double& d);   // is local point l inside A's material (d: how deep, m)
std::string partName(const Body& b);
void interpTable(const std::vector<V2>& tab, double u, double& val, double& slope);

}  // namespace sim
