// Gunsmith3D - design data (what the user draws). Units: millimetres, side elevation, y points down.
#pragma once
#include <map>
#include <string>
#include <vector>

struct V2 { double x = 0, y = 0; };

// A cartridge, described by the dimensions needed to draw it, feed it and work out its recoil.
struct Cartridge {
    std::string name = "9x19mm";
    double caseLen = 19.15, rimDia = 9.96, rimThick = 1.27, baseDia = 9.93;
    double shoulderDia = 9.65, shoulderAt = 19.15, neckDia = 9.65;   // shoulderAt = caseLen for straight cases
    double bulletDia = 9.01, oal = 29.69, noseLen = 7.5;
    double bulletMass = 7.45;   // g
    double velocity = 360;      // m/s, nominal
    bool rimmed = false;
    // the bullet's shape. "auto" is the original generic ogive, kept so older blueprints behave as they always did.
    std::string nose = "auto";          // auto, spitzer, round, flat, hollow, wadcutter, semiwad, ball, custom
    double meplat = 0;                  // flat tip, as a fraction of the bullet's diameter (0 = sharp)
    double tailLen = 0, tailDia = 0.8;  // boat tail: length (mm) and base diameter as a fraction of the bullet's
    double seat = 0;                    // how deep the bullet sits in the case (mm); 0 = a usual depth for the case
    std::vector<V2> custom;             // nose "custom": the outline drawn by hand, (mm from the bullet's base, radius mm)
    bool massFromShape = false;         // work the weight out from the shape (jacketed lead) instead of typing it
    // What kind of round it is. Older blueprints are all "centerfire" with one bullet, as before.
    //   centerfire  primer in the middle of the head
    //   rimfire     the priming is in the rim: the firing pin has to hit the rim's edge, not the middle
    //   shotshell   a hull (plastic or paper) on a brass head, crimped shut, holding shot or a slug; no bullet shows
    //   caseless    the propellant is the round's body and burns away: nothing is left to extract
    //   paper       (0.10.2) powder and bullet wrapped in paper: burns away like caseless, and a percussion cap on a nipple
    //               fires it (put on as the breech closes, as a pellet primer would)
    //   muzzle      (0.10.2) a muzzle-loader's load (powder and ball down the bore): made by the barrel, never picked
    std::string kind = "centerfire";
    int projectiles = 1;                // bullets, balls or pellets fired at once
    double shotDia = 0;                 // shotshells: pellet size, mm. 0 = a slug (bulletMass)
    double headLen = 8;                 // shotshells: the height of the brass head, mm
    unsigned hullColor = 0xB0302AFF;    // shotshells: the hull's colour (RGBA)
    // (0.10.17) Bigger weapons. Two more kinds:
    //   recoilless  a case with a blow-out back: with a vent (BreechDef::venturi) behind it the gas goes out the back and
    //               cancels the recoil; in a closed breech it's simply a big, hard-kicking round
    //   rocket      the projectile carries its own motor: thrown out of the tube by `velocity` (a kick charge, or the
    //               motor burning in the tube), then the motor pushes it on. Nothing is left behind to extract.
    // A projectile can carry explosive (`fill`), set off by a fuze; any kind can (a cannon shell is an ordinary cased
    // round with a fill). Defaults reproduce older cartridges: solid, no motor, no fins.
    std::string fill;                   // "" solid, "he" high explosive, "frag" fragmentation (smaller blast, wider), "heat"
                                        // shaped charge (small blast, goes through armour)
    double fillGrams = 0;               // explosive, g (TNT)
    std::string fuze = "impact";        // impact, time (goes off after fuzeTime even in the air)
    double fuzeTime = 0;                // s; with an impact fuze, > 0 = it destroys itself then if it hasn't hit anything
    double armAt = 0;                   // m: it doesn't go off closer than this (a dud that just thumps in)
    double motorGrams = 0;              // rocket: propellant in the motor, g
    double motorBurn = 0.5;             // rocket: s it burns
    double motorDelay = 0;              // rocket: s after leaving the tube before it lights (0 = at once)
    double motorIsp = 180;              // rocket: how hard its propellant pushes (seconds of specific impulse)
    int fins = 0;                       // fins round the tail (3 or more keep it point first without spin)
    double finSpan = 0, finChord = 0;   // fins: tip to tip across, mm (0: the body's width x 1.6), and their length along it
    bool tracer = false;                // a burning base you can watch fly
    unsigned bodyColor = 0;             // the projectile's paint (0: bare metal)
    bool rocket() const { return kind == "rocket"; }
    bool explosive() const { return !fill.empty() && fillGrams > 0; }
    double finSpanMM() const { return finSpan > 0 ? finSpan : std::max(bulletDia, baseDia) * 1.6; }
    double motorImpulse() const { return rocket() ? motorGrams / 1000.0 * motorIsp * 9.81 : 0; }   // N*s
    bool shot() const { return kind == "shotshell" && shotDia > 0; }
    double pelletMass() const { double r = shotDia / 20.0; return 4.18879 * r * r * r * 11.34; }  // g, a lead ball
    double payloadMass() const { return (shot() ? pelletMass() : bulletMass) * (projectiles < 1 ? 1 : projectiles); }  // g, all of it
    double headDia() const { return rimDia > baseDia ? rimDia : baseDia; }
    bool burnsAway() const { return kind == "caseless" || kind == "paper" || kind == "muzzle" || kind == "rocket"; }   // nothing left to extract
    bool capFired() const { return kind == "paper" || kind == "muzzle"; }                           // a percussion cap fires it
    double impulse() const { return payloadMass() / 1000.0 * velocity * 1.35; }  // N*s, payload plus a share for the gas
    double energy() const { return 0.5 * payloadMass() / 1000.0 * velocity * velocity; }  // J
};
const std::vector<Cartridge>& cartridgePresets();
std::vector<V2> cartridgeOutline(const Cartridge& c, bool caseOnly = false);  // side view, head at x = 0, axis along +x at y = 0 (mm)
// The bullet's half outline, (mm from the cartridge head, radius mm), from its base to its tip; it may turn back in
// at the tip (a hollow point). Empty for "auto", which keeps the original shape.
std::vector<V2> bulletShape(const Cartridge& c);
double bulletBase(const Cartridge& c);                     // where the bullet's base sits, mm from the head
double bulletShapeMass(const Cartridge& c);
double bulletLength(const Cartridge& c);                   // mm, base to tip
// How well a barrel's rifling spins this bullet to keep it point first (the Miller rule): about 1.4 and up is stable,
// 1 to 1.4 marginal, under 1 it tumbles. A smoothbore gives 0 (a bullet isn't spun at all).
double spinStability(const Cartridge& c, double twistMM, bool rifled);                // grams of jacketed lead in that shape
double ballisticCoefficient(const Cartridge& c);           // G1, estimated from the shape and weight
const char* noseStyles();                                  // "\0"-separated names for the shapes, in nose-id order
const char* noseId(int i);
int noseIndex(const std::string& id);
double cartridgeMass(const Cartridge& c);                   // loaded round, grams (bullet + brass estimate)
double spentCaseMass(const Cartridge& c);                   // what's left after the shot, grams (0 for caseless)
const char* cartKinds();                                    // "\0"-separated names, in kind-id order
const char* cartKindId(int i);
int cartKindIndex(const std::string& id);
std::vector<Cartridge> loadUserCartridges();                 // your cartridges: one .json each in their folder (setUserCartridgesDir),
                                                             // or cartridges.json next to the program before it is set
void setUserCartridgesDir(const std::string& dir);         // (the old cartridges.json list is moved in, one file each)
bool saveUserCartridges(const std::vector<Cartridge>& list);
// Sharing one cartridge: as a file (JSON with a "gunsmithCartridge" marker) or as a share code, one line of text to
// paste anywhere ("GS3D-CART1:" then the same JSON, compact, in base64). Reading takes either, or plain cartridge JSON.
std::string cartridgeFileText(const Cartridge& c);
std::string cartridgeShareCode(const Cartridge& c);
bool cartridgeFromText(const std::string& text, Cartridge& out);

// Procedural magazine settings (the magazine maker).
struct MagGen {
    bool on = false;
    int stack = 2;              // 1 single stack, 2 double stack
    double curve = 0;           // degrees the magazine bends forward over its length (banana mags)
    double wall = 1.2;          // mm
    double angle = 0;           // degrees from straight down (follows the well); 180 = on top
    int side = 0;               // 0 in the side view (below, above, slanted: see angle); +1 sticks out the right side, -1 the
                                // left: the rounds stack across the gun and come in sideways (the side view sees only the mouth)
    V2 top;                     // top centre (feed lips), design coords
    double H = 0, W = 0;        // generated height and width
    double extraH = 0, extraW = 0;   // mm longer / wider than the cartridge and capacity need (0: just fitted)
    bool byHand = false;        // reshaped by hand (corners, faces, scaled): its outline is kept as drawn, not refitted
    std::vector<V2> pts0;       // (not saved) the outline as last fitted: an outline that no longer matches was reshaped by hand
};

// A carve: a cutter of some shape pushed into a part from any direction, to some depth. Subtractive only.
struct CarveDef {
    std::string shape = "circle";        // circle, half (half circle), rect, tri, cove (a square corner less the circle through it: rounds an edge over)
    V2 at;                               // where the cutter enters, side view (design mm)
    double atZ = 0;                      // ...and at what depth, relative to the part's centre (mm, + = near side)
    double dx = 0, dy = 0, dz = -1;      // the way the cutter goes in (x forward, y down, z toward the near side)
    double spin = 0;                     // degrees: turns the shape about that direction
    double w = 6, h = 6;                 // mm across; circles and half circles stretch to w x h
    double depth = 4;                    // mm deep; 0 = right through
    std::string name;                    // the player's name for it ("" = described by its size)
};

// A barrel (the Barrel tool): a round part with a chamber cut at its breech end for one cartridge, and a bore through
// to the muzzle. Its ends come from its own shape; the firing system takes its chamber and muzzle from it.
struct BarrelDef {
    bool on = false;
    Cartridge cart;               // what its chamber is cut for
    bool rifled = true;           // false: smoothbore
    double twist = 254;           // rifling: mm of barrel per turn (254 = 1 in 10")
    int grooves = 6;
    int muzzleEnd = 1;            // which end is the muzzle, along the part's axis: +1 or -1
    // (0.10.2) Loaded from the muzzle: a breech plug closes its back end and no chamber is cut. Powder, then a ball (or
    // a paper cartridge holding both) go down the bore and are rammed home; a percussion cap on the nipple fires it.
    // The bore is any size: the load is worked out from it (core/muzzle.cpp), not picked from a list of cartridges.
    // "" = an ordinary barrel, chambered for `cart` (older blueprints).
    std::string kind;
    double bore = 13.72;          // muzzle: across the lands, mm (.54)
    double powder = 0;            // muzzle: grains of black powder a load (0 = the usual for this bore and length)
    double ball = 0;              // muzzle: the ball's diameter, mm (0 = the usual fit for the projectile and patch)
    std::string shot = "ball";    // muzzle: ball (round), minie (hollow base, expands), conical (solid)
    bool patch = true;            // muzzle: a greased cloth patch round a round ball
    bool paper = false;           // muzzle: loaded from paper cartridges (powder and ball wrapped together: quicker)
    // (0.10.17) its bore and chamber are taken out of its weight (a tube weighs what its walls do). New barrels; older
    // blueprints kept their solid weight, so they behave as before. JSON `weighed` only when true.
    bool weighed = false;
    bool muzzle() const { return on && kind == "muzzle"; }
};
struct P3d { double x, y, z; };
// A part made as a free 3D mesh (the 3D vertices tool): its corners anywhere in 3D (design mm: x forward, y down, z depth
// as BodyDef::z) and its faces as loops of corner numbers, each turning counter-clockwise seen from outside. When set,
// it is the part's shape: the display draws it, the physics cuts it into slabs through its depth, and the outline
// (pts, z, thick) is kept up to date from it (meshSync).
struct MeshDef {
    std::vector<P3d> v;
    std::vector<std::vector<int>> f;
};
// An engraving on a part's surface (the Engrave tool): a line drawn freehand, or a line of text. Looks only: it never
// changes how the part moves or collides. Points are in design mm like the outline (x, y down, z depth), lying on the
// surface; n is the surface's outward direction at each point. Text: pts[0] is its middle, `right` the way it reads.
struct MarkDef {
    std::vector<P3d> pts, n;
    std::string text;                    // "" = a drawn line
    double size = 4;                     // text: capital height (mm)
    P3d right{1, 0, 0};                  // text: the way it reads, along the surface
    double width = 0.4;                  // the cut's width (mm)
    std::string color = "#dcd8d0";      // the cut's colour (bright: bare metal showing through)
};
// Mounts for attachments. The gun has the mounts (rails and attachment points, made in the gun designer); attachments
// are designed and saved apart, and fitted to a gun's mounts outside the designer.
struct RailDef {           // this part is a Picatinny rail (MIL-STD-1913): attachments clamp anywhere along it, slot to slot
    bool on = false;
    V2 a, b;               // end to end along its mounting face, side view (design mm)
    int face = 0;          // which way the mounting face looks: 0 up, 1 down, 2 the gun's right side (+z), 3 its left (-z)
    std::string base;      // the part it sits on (welded to it)
};
struct MountDef {          // an attachment point on a part's surface: it takes attachments with the same type
    std::string type = "Custom";
    V2 at; double atZ = 0; // where: design mm, z from the part's middle (+ toward the gun's right side)
    double nx = 0, ny = -1, nz = 0;   // out of the surface (y points down)
    double spin = 0;       // degrees: which way an attachment on it faces, about that
};
// What a part is made of: how heavy (density), how it slides on other parts (friction, against steel = 1), its usual
// colour, and (career mode) what it costs and how long it takes to shape against steel
struct MaterialInfo { const char* id; const char* name; double density; double friction; const char* color; double costPerKg; double hoursK; const char* tip;
                     bool space = false; };   // space: a space-age material, offered for energy weapons (heat.cpp has their heat numbers)
const std::vector<MaterialInfo>& materials();
const MaterialInfo& materialOf(const std::string& id);   // unknown or "": steel
struct BodyDef;
double densityOf(const BodyDef& b);                      // kg per mm^3
double boreVolume(const BodyDef& b);                     // (0.10.17) mm^3 of bore and chamber a weighed barrel loses (else 0)
double roughMassKg(const BodyDef& b);                    // its weight from the drawing (typed mass, else outline x thickness, round ones as turned, less the bore)
int wearKind(const std::string& material);   // how it wears: 0 rusts (steel, iron), 1 turns green (copper, brass, bronze), 2 dulls white
                                             // (aluminum, titanium...), 3 wood, 4 plastics and the rest, 5 glass
double wearFriction(const BodyDef& b);       // how much more it grips for its rust and grime (1 = clean)

struct BodyDef {
    std::string id, name;
    bool fixed = false;
    std::string layer = "none";          // "none", "A", "B", "C"
    double thick = 10;                   // depth in mm (also drives mass)
    double z = 0;                        // depth position of its centre, mm (+ = the near side in side view, 0 = the bore)
    double mass = 0;                     // grams; 0 = from its volume and material
    std::string material;                // what it's made of (materials() ids); "" = steel (older blueprints)
    double damp = 0;                     // friction-like damping, 1/s
    std::string color = "#8e9ab4";
    std::string texture;                 // a picture from user/textures on its surface ("" = plain colour); the colour tints it
    double texScale = 40;                // mm before the picture repeats
    double texAngle = 0;                 // (0.10.15) the picture turned on the part, degrees (JSON texAngle only when set)
    double bump = 0.5;                   // (0.10.9) how deep the finish picture's relief looks, 0 flat..1 (looks only; JSON `bump` only when not 0.5)
    double wear = 0;                     // rust and grime 0 (clean) .. 1 (the worst): rust pits and scratches on metal, scratches,
                                         // pits and cracks on wood and plastics; rusty metal also grips (friction). JSON "wear"
    bool ghost = false;                  // drawn see-through in X-ray mode
    double opacity = 1;                  // how solid it looks: 1 solid .. 0.05 nearly clear (glass, see-through magazines); looks only
    double shade = 0;                    // smooth shading: faces meeting at less than this many degrees are lit as one smooth
                                         // surface, sharper corners stay crisp (0: flat faces, as before); looks only. JSON "shade"
    BarrelDef barrel;
    RailDef rail;                        // a Picatinny rail (the Rail tool)
    std::vector<MountDef> mounts;        // attachment points on it (the Mount tool)
    double tiltX = 0, tiltY = 0;         // degrees: leaned out of the side view about the part's middle (X: about the
                                         // gun's length, + top toward you; Y: about the upright, + front toward you)
    double rotZ = 0;                     // (0.9.39) degrees it has been turned in the side view, so the panel can show an absolute
                                         // X / Y / Z rotation; the outline itself carries the turn (JSON rotZ only when set)
    double smooth = 0;                   // 0..1: rounds the front and back edges (grips, dehorned slides). Looks only.
    // slides across the gun (0.9.35): the whole welded piece can move sideways between these, in mm from where it's
    // drawn (both 0: it can't), with a spring pushing it back to where it's drawn (N/mm, 0: none)
    double acrossMin = 0, acrossMax = 0, acrossK = 0;
    // swings out across the gun (0.10.17, Alpha 10): the whole welded piece turns about a hinge line lying in the side
    // view (a swing-out crane, a side-folding stock, a flip-up cover), out of the side view toward you or away.
    // Simplified, as the physics works in the side view: at home it's an ordinary part; swung out (past 1 degree) it is
    // held where it was in the side view and stops colliding there, while its swing is stopped by any part its turned
    // shape would run into (JSON swing only when on)
    struct Swing {
        bool on = false;
        V2 at{0, 0};          // a point on the hinge line (design mm)
        double dir = 0;       // the hinge line's direction in the side view (degrees, 0 = along the gun)
        double z = 0;         // the hinge's depth (mm across the gun)
        double min = 0, max = 90;   // how far it turns (degrees; + = the part's far-from-hinge side comes toward you)
        double k = 0;         // spring back toward as drawn (N mm per degree; 0 = none)
    } swing;
    bool nameAuto = false;               // (0.10.14) its name was given by the game from what it does ("Bolt (9x19mm)"), so it
                                         // follows along; typing a name clears it. "Part 7"-style names count as automatic too.
    bool bolt = false;                   // marked as a bolt (the panel's Bolt section): it closes the breech
    int edLayer = -1;                    // the editor layer it's in (Design::layers id; 0 = Main). -1: new, not placed yet
                                         // (the designer puts it in the layer you're working on). Editing only: no physics
    bool counter = false;                // an ammo counter display: the rounds (or charge) left shown on its faces (looks only)
    unsigned counterColor = 0x40E0FFFF;  // RGBA of its digits
    struct CounterLook {                 // (0.9.28, the owner's: "ammo counters need to be more configurable, a lot more")
        std::string face = "sides";      // sides (both), near, far, top, bottom, back, front
        std::string show = "rounds";     // rounds, both (12/30), percent, bar, heat
        int digits = 0;                  // at least this many (leading zeros)
        double size = 0;                 // digits' height, mm (0: as big as fits)
        int turn = 0;                    // degrees on the face: 0, 90, 180, 270
        double dx = 0, dy = 0;           // nudged across the face, mm
        double weight = 1;               // how thick the digits' lines are (x the usual)
        std::string label;               // a line of text above ("AMMO")
        int lowAt = 25;                  // % of full at which it turns its low colour (0: never)
        unsigned lowColor = 0xFF4632FF;
        bool flash = false;              // flashes when low
        bool panel = false;              // a backing screen behind the digits
        unsigned panelColor = 0x0A1016FF;
        int barCells = 10;               // a bar: how many cells
        bool operator==(const CounterLook& o) const {
            return face == o.face && show == o.show && digits == o.digits && size == o.size && turn == o.turn && dx == o.dx && dy == o.dy && weight == o.weight
                && label == o.label && lowAt == o.lowAt && lowColor == o.lowColor && flash == o.flash && panel == o.panel && panelColor == o.panelColor && barCells == o.barCells;
        }
    } cnt;
    bool glows = false;                  // (0.9.28) it glows by itself: tritium sights, glow paint (looks, and a little light)
    unsigned glowColor = 0x46FF6EFF;     // RGBA (tritium green)
    double glowLight = 0.3;              // 0..1: how much light it throws round it in the dark
    bool heatSink = false;               // cooling fins: its surface sheds heat three times as well (heat.cpp)
    bool magnet = false;                 // a railgun's magnet coil: each one along the rails makes it more efficient
    bool fcg = false;                    // marked as the fire control group: the built-in trigger, sear and hammer/striker
                                         // live here (with the selector's positions in the breech's settings)
    bool rollOn = false;                 // rotates about the bore (rotating bolt)
    double rollMin = 0, rollMax = 90;    // degrees (the throw: rollMax - rollMin; 90 a Mauser, 60 a Lee-Enfield)
    double handle = 0;                   // bolt handle length, mm
    // (0.9.7) a turning bolt's locking lugs, designed: they're drawn on it and they lock it. A lug has to turn through its
    // own width to leave its seat, so wide lugs need a long turn (more than the throw: it never opens); their size against
    // the cartridge's push decides whether they hold (too small: they shear on the shot). JSON "lugs" only when on.
    struct Lugs {
        bool on = false;
        int count = 2;                   // spaced evenly round the bolt
        double length = 9, height = 3;   // mm along the bolt, mm standing out from it
        double width = 45;               // degrees round the bolt each one covers
        double at = 2;                   // mm back from the bolt's front (or its back, rear lugs)
        bool rear = false;               // at the back of the bolt (a Lee-Enfield) instead of its head
        double angle = 0;                // degrees round the bolt the first sits at when locked (0: toward you)
        std::string color;               // "" = the bolt's own
    } lugs;
    // its handle (the built-in one, `handle` mm long), drawn as chosen. JSON "handleLook" only when not the defaults
    std::string handleShape = "straight"; // straight, bent (down at the end), swept (back toward the stock), flat (a butter knife)
    std::string handleKnob = "ball";      // ball, pear, flat, none
    double handleAt = 0.78;               // where along the bolt (0 its back, 1 its front)
    double handleRest = 20;               // degrees below level, the bolt turned shut
    double knobSize = 0;                  // mm across (0: from the handle's length)
    std::string handleColor;              // "" = the old brass look
    bool magazine = false;               // a magazine: removable (rides in a magwell joint), or built in (magFixed)
    bool magFixed = false;               // built in: part of the gun and loaded in place (internal box, tube, anything)
    int sideways = 0;                    // a side magazine: drawn (or fitted) in the side view like any other, then swung out
                                         // across the gun about its top round, +1 to the right, -1 to the left (Sten, Sterling).
                                         // The physics feeds it as a side magazine (sideMagsForSim); 0 = where it's drawn
    std::vector<V2> roundPath;           // how rounds sit inside (design coords, mm), from the feed end inward; empty = automatic
    std::string roundStyle = "side";     // side: side by side across the path (a box); line: nose to tail along it (a tube)
    std::string tubeFeed = "physical";   // a tube, with physical rounds: "physical" = the spring pushes each round out of the
                                         // mouth, where parts you draw (a lifter) take it; "simple" = it reaches the chamber
                                         // when the action opens (older blueprints)
    int magCap = 10;                     // rounds when full
    // feed lips and spring (physical feeding). The defaults are fitted to the cartridge; these nudge them.
    double lipHeight = 0;                // mm the top round sits above (+) or below (-) where the lips would normally hold it
    double lipRelease = 0.45;            // the lips let the round go once it has been pushed this far forward (fraction of its length;
                                         // not in the panel yet: the round is also let go as soon as its nose enters the chamber)
    double magSpring = 1;                // follower spring strength against a standard spring (1): how hard and fast rounds come up
    // any box magazine, fitted or drawn by hand (0 = as before: the fitted magazine's stack, else single)
    int magStack = 0;                    // 1 single stack, 2 double stack (staggered)
    // the top round: the angle it lies at (and slides off the lips along), and the way the follower pushes it out, both
    // degrees from the bore (round: 0 = parallel to the bore, + nose up; feed: 90 = straight up toward the bore, less
    // leans it forward). Off: worked out from the magazine's shape and round path, as before.
    bool roundSet = false, feedSet = false;
    double roundAngle = 0, feedAngle = 90;
    bool doubleFeed = false;             // double stack: feed alternately from each side (double position) instead of
                                         // tapering to one central round (single position)
    // a belt: no spring; a part you draw (the pawl) moves it on one round each time it travels pawlStroke from where it
    // rests. Rounds wait in the tray at the lips; the rest of the belt hangs out of the side of the gun.
    std::string feedPawl;                // "" = a spring brings rounds up (a box, a tube)
    double pawlStroke = 10;              // mm
    // clips: "stripper" (reloading adds one clip of clipSize rounds at a time), "enbloc" (the clip goes in with the rounds:
    // it can only be loaded empty, and the empty clip is thrown out after the last round)
    std::string clip = "none";
    int clipSize = 5;
    MagGen gen;
    // controls: parts you work with a key in Test mode (trigger, buttons, levers)
    std::string ctrl = "none";           // none, button, lever, trigger
    std::string key = "none";            // none, fire, magrelease, k1..k4
    V2 ctrlPt;                           // where the finger pushes (design coords)
    double ctrlDir = 180;                // push direction, degrees: 0 = forward (+x), 90 = down, 180 = rearward
    double ctrlForce = 25;               // N
    // shape: control polygon plus rounded corners and curved edges
    std::vector<V2> pts;
    std::vector<double> rad;             // corner radius at each vertex (mm)
    std::vector<double> bulge;           // edge i (pts[i] -> pts[i+1]) bows outward by this much (mm, negative = inward)
    std::vector<CarveDef> carves;        // cut out of the shape in 3D, in order
    // Hollow (0.8.27): the part is a shell. Its inside is its outline brought in by the wall at each edge (`edges[i]`:
    // the edge from corner i to i+1, < 0 = `wall`, 0 = no wall there: that side is open), and it runs through the
    // depth between the near and far walls (`sides` mm thick; < 0 = `wall`, 0 = open right through). The physics treats
    // the inside as empty space, like a cut; not for round or leaned parts. JSON `hollow` only when on.
    struct Hollow { bool on = false; double wall = 2; double sides = -1; std::vector<double> edges; } hollow;
    // Shaped in depth (empty: straight through, as drawn). Each corner has a point on the near face and one on the far
    // face: the near one is pts[i] at depth z + thick/2 + depthZn[i]; the far one is pts[i] + depthOff[i] at depth
    // z - thick/2 + depthZf[i]. The faces between are flat pieces between those points. depthRef: the outline these
    // were set for (so they can follow when corners are added or removed). Corners shaped this way are sharp.
    std::vector<V2> depthOff;
    std::vector<double> depthZn, depthZf;
    std::vector<V2> depthRef;
    MeshDef mesh;                        // a free 3D mesh (empty: shaped from the outline as above)
    std::vector<V2> meshRef;             // (not saved) the outline, depth and thickness last set from the mesh: when they're
    double meshRefZ = 0, meshRefThick = 0;   // changed as a whole (moved, turned, flipped, thicker), the mesh goes along
    unsigned long long meshSig = 0;      // (not saved) a fingerprint of the mesh when the outline was last set from it
    std::vector<MarkDef> marks;          // engravings (looks only)
    std::vector<V2> markRef;             // (not saved) the outline, depth and thickness the marks were last placed for:
    double markRefZ = 0, markRefThick = 0;   // when the whole part moves, turns or flips, they go with it (followMarks)
    std::string weld;                    // welded: every part with the same tag is one solid piece ("" = on its own)
    // A live mirror: two parts with the same tag are kept as mirror images of each other; edit either and the other
    // follows (shape, cuts, depth, thickness, tilt, look). "depth": across the gun (the far side's matching part);
    // "line": across the side-view line a-b. "" = not mirrored.
    std::string mirror;
    std::string mirrorKind = "depth";
    V2 mirrorA, mirrorB;
    double mirrorZ = 0;                  // (0.10.9) "depth": the plane across the gun it's mirrored over (mm; 0 = the gun's middle). JSON only when set
    bool round = false;                  // turned: the outline spun about its long middle line (barrels, rods, bolts);
                                         // its thickness is then its width across
    int roundSides = 0;                  // 0 = a circle; 3+ = that many flats (4 = the square bar it was drawn as, 8 = octagon)
    double roundTurn = 0;                // degrees the cross-section is turned about the axis (0 = a flat on top)
    double roundSweep = 360;             // degrees it goes round: less makes a wedge (a lug), centred on the Turn direction
    int roundAxis = 0;                   // the line it turns about, through its middle: 0 level (front to back), 1 upright,
                                         // 2 along its own length (for parts drawn at a slant), 3 at roundAxisDeg (turned
                                         // with the part: rotating a round part sets this, so its shape turns as drawn)
    double roundAxisDeg = 0;             // roundAxis 3: the axis's angle in the side view, degrees (0 level, 90 upright)
};

struct JointDef {
    std::string type;                    // pin weld track spring cam lug latch magwell
    std::string a, b = "world";
    V2 p, pa, pb;
    std::vector<V2> path;                // track / magwell path (on body b); magwell: path[0] = seated, last = exit
    std::vector<double> pathAng;         // magwell: the magazine's tilt at each path point (degrees): rock-in magazines
    bool lockRot = false;
    double pinDia = 3.2;                 // pin: how thick it is drawn (mm). The pivot itself is a point; the pin is not solid
    // pin looks (0.9.34): 0 plain rod, 1 flat heads, 2 round heads, 3 roll pin (split tube), 4 hidden; its length
    // (0 = through both parts exactly, else mm, centred on them); its colour ("" = steel)
    int pinHead = 0;
    double pinLen = 0;
    std::string pinColor;
    // pin (0.9.37): further parts on the same pin, beyond a and b, as many as wanted. Each turns on the same point
    // (JSON "more" only when any)
    std::vector<std::string> more;
    double k = 1, rest = 0, damp = 0;    // spring: N/mm, mm, N*s/m
    std::string kind = "coil";           // spring: coil or leaf
    std::string guide;                   // coil: guide rod part ("" = none, it can buckle)
    double coilDia = 8, wire = 1, turns = 12;  // coil: outer diameter, wire, active turns (sets solid height)
    // coil: its own guide rod (0.9.34), fixed to end 1 (rodAt 0) or end 2 (1) and pointing along the spring. dia 0 =
    // fits inside the coil, len 0 = 90% of the free length. A rod that covers the spring stops it bowing out; a short one
    // only steadies the part it covers (the rest is a shorter free column). colour "" = steel; springColor "" = steel
    bool rod = false;
    int rodAt = 0;
    double rodDia = 0, rodLen = 0;
    std::string rodColor, springColor;
    double preload = 1;                  // leaf: mm of deflection at rest
    bool flip = false;                   // leaf: push to the other side
    std::vector<V2> table;               // cam: x = travel mm, y = rotation deg
    double unlock = 45;                  // lug: degrees
    bool blockOpen = false;
    double catchAt = -30;                // latch: mm
    std::string rel;                     // latch: release part; magwell: catch button part
    double releaseAt = -2;               // latch: mm; magwell: button travel that releases the catch (mm)
    bool holdShut = false;               // latch: an action lock. Holds the part from going back past "catchAt" until the
                                         // release part has moved back "releaseAt" mm; it catches again when the part comes home
};

// A further chamber, with its own bore, breech face and muzzle (doubles, volley guns, a cylinder's chambers). The gun's
// first chamber is the BreechDef itself; these all take the same cartridge.
struct ChamberDef {
    std::string breech, chamber = "world";   // the part whose face closes it, and the part it's cut in
    V2 face, muzzle;
    bool hasMuzzle = false;
    bool loaded = true;
    bool ownCart = false;                    // cut for its own cartridge (a barrel's); otherwise the breech's
    Cartridge cart;
};
// A gas port: a hole drilled into a bore. Once the bullet has passed it, gas from behind the bullet fills a cylinder and
// pushes a piston, a part the player drew (a short-stroke tappet, a long-stroke rod welded to the carrier, or the carrier
// itself, fed by a tube: direct impingement), until the piston has moved its stroke and the gas escapes.
struct GasPortDef {
    int chamber = 0;              // which bore (0 the first, then BreechDef::more)
    double at = 100;              // mm from the breech face, along the bore
    double portDia = 2.5;         // mm: a bigger hole fills the cylinder faster (more push)
    std::string piston;           // the part the gas pushes ("" = nothing yet)
    double pistonDia = 12;        // mm: the piston's face, its area times the gas pressure is the push
    double stroke = 8;            // mm the piston moves before the gas gets past it and vents
    double dir = 0;               // degrees the push is turned from straight back along the bore
};
// A revolving cylinder (the breech's chamber part is the cylinder): it holds `chambers` rounds round its long axis (the
// middle line of its outline, the same as a turned part's), and turns one chamber at a time to bring the next in line
// with the bore. Only the chamber in line fires; the others sit out of the side view (a simplified treatment: they
// don't collide). It turns when the `indexBy` part (a hammer, a trigger) has moved `stroke` (degrees if it pivots on a
// pin, else mm; 0 = 20 degrees or 5 mm) and comes back; with none, every trigger pull turns it before it fires (double
// action). Loading swings it out: all chambers are emptied and filled at once (a reload), or one at a time by hand.
struct CylinderDef {
    bool on = false;
    int chambers = 6;
    std::string indexBy;
    double stroke = 0;
};
struct BreechDef {
    bool on = false;
    std::string breech, chamber = "world";
    bool hasFace = false, hasMuzzle = false;
    V2 face, muzzle;
    double impulse = 3, dur = 1, feed = 20;
    int rounds = 10;
    bool autoFire = false, loaded = true;
    double roundLen = 20, roundDia = 9;
    Cartridge cart;
    bool cartImpulse = true;             // take the recoil impulse from the cartridge
    std::string feedMode = "magazine";   // magazine, internal, single
    bool physicalFeed = false;           // rounds and cases are physical through the whole cycle (older blueprints: simplified)
    std::string ignition = "button";     // button (fires on the FIRE key) or striker (fires when a part hits the primer)
    std::string extractor = "auto";      // which edge of the rim the extractor claw grips: "top", "bottom", or "auto" (the side
                                         // away from the magazine: the top, unless the magazine is on top). The ejector has to
                                         // hit the case on the other side to flick it off the claw
    std::string striker;                 // part that hits the primer
    V2 strikerTip;
    double igniteSpeed = 1.5;            // m/s needed at impact
    // The built-in hammer or striker (ignition "button"): nothing to draw, but it still has to be cocked by the action.
    // Feeding, the bolt and extraction are always real parts; the fire control can be these settings or drawn parts.
    std::string hammer = "striker";      // what to call it: "hammer" or "striker" (wording only)
    double cockAt = 8;                   // mm the breech must open to cock it again; 0 = always cocked (older blueprints load as 0)
    std::string fireMode = "semi";       // safe, semi, auto, burst. Drawn parts (ignition "striker") decide this for themselves.
    std::vector<std::string> selector;   // the selector's positions in order (safe/semi/burst/auto); empty: no selector
    int burst = 3;                       // shots per pull in burst
    bool doubleAction = false;           // pulling the trigger cocks and drops it, so it fires even when not cocked
    double lockTime = 0;                 // ms from the trigger breaking to the shot
    std::vector<ChamberDef> more;        // further chambers (none in older blueprints)
    std::string fireOrder = "turn";      // with several chambers: "turn" fires the next loaded one per pull, "together" all at once
    // Open bolt (built-in fire control): a sear holds the breech part back, open, once it has come back cockAt mm. The
    // trigger lets it go; it runs forward, strips and chambers a round, and fires it as it closes (a fixed firing pin).
    // In semi it's caught again on the way back; in auto it runs as long as the trigger is held.
    bool openBolt = false;
    // Bolt hold-open (built in): once the magazine is empty (its follower up), the breech part is caught open as it
    // comes back past holdAt mm (0: far enough to pick up a round). Let go by the slide release (a key), by a loaded
    // magazine going in when holdReleaseMag is on, or by pulling it back a little further and letting go. A drawn catch
    // can do the same job: a control part "Lifted when the magazine is empty" (key "empty").
    bool holdOpen = false;
    double holdAt = 0;
    bool holdReleaseMag = false;
    // Feeding help (0.9.12): how firmly a round on its way from the magazine is guided into the chamber mouth, as if the
    // feed ramp and the chamber's mouth were always just right (its nose aimed at the mouth, its bouncing about damped).
    // 0 = only the parts as drawn guide it (as before 0.9.12), 1 = full help (the default).
    double feedHelp = 1.0;
    std::vector<GasPortDef> gas;         // gas ports (none in older blueprints)
    CylinderDef cylinder;                // a revolving cylinder (off in older blueprints)
    // (0.10.2) percussion caps (muzzle loaders and paper cartridges): the nipple's size ("" = by the bore: #10, #11, #12,
    // or the musket cap) and where it sits (design mm; not set: over the breech face)
    std::string nipple;
    V2 nippleAt;
    bool nippleSet = false;
    // (0.10.17) A vent behind the chamber (a recoilless gun's venturi, or a rocket tube left open at the back): mm across
    // its narrowest point; 0 = a closed breech, as before. Only rounds whose gas can get out backwards use it
    // (recoilless, rocket, caseless, paper); a brass case seals the breech whatever is behind it. JSON only when set.
    double venturi = 0;
    bool fullAuto() const { return fireMode == "auto" || (autoFire && fireMode != "burst"); }
};
void applyCartridge(BreechDef& b);      // copy round size and impulse from the cartridge
// (0.10.17) A shot with a vent behind it: what reaches the gun and the projectile.
struct VentShot {
    double push = 0;      // N*s the gun takes back (< 0: an over-sized vent pushes it forward)
    double velK = 1;      // the projectile's speed against the round's own
    double vented = 0;    // share of the propellant's gas that went out the back (0..1)
    double blastJ = 0;    // the energy that went out the back with it (the back-blast)
};
VentShot ventShot(const Cartridge& c, double venturiMM);
// the back is open wide enough for the round to go in that way (a rocket tube, a recoilless gun): loaded from behind any time
inline bool openBack(const BreechDef& b) { return b.venturi > 0 && b.venturi + 0.5 >= b.cart.headDia(); }
double propellantJ(const Cartridge& c);  // the propellant's energy, J (from the payload's energy and the kind of round)
// (0.10.17) An explosion's reach: lethal radius (m) and damage at its centre, from the fill
struct Blast { double radius = 0, damage = 0, pierce = 0; };   // pierce: share of armour it ignores
Blast blastOf(const Cartridge& c);
const char* fillNames();                 // "\0"-separated: Solid, High explosive, Fragmentation, Shaped charge
const char* fillId(int i);
int fillIndex(const std::string& id);
// the selector's next position (wraps round); "" if it has none
std::string nextSelector(const BreechDef& b);

// How the shooter holds the gun, posed on the bench (Test bench > Pose). The hands and the stock's butt are points on
// parts (they move with them); each hold (aim, hip, lowered) places the body against the gun. Older blueprints with grip
// markers load them as the hands and butt.
enum { DIGIT_THUMB, DIGIT_INDEX, DIGIT_MIDDLE, DIGIT_RING, DIGIT_PINKY, DIGIT_COUNT };
struct DigitPose {
    double bend[3] = {0, 0, 0};   // degrees at each joint from the base: + curls toward the palm
    double spread = 0;            // degrees sideways at the base (+ toward the little finger; the thumb: away from the palm)
    double oppose = 0;            // the thumb only: degrees it swings round in front of the palm to meet the fingers
};
struct HandHold {
    bool digitsSet = false;        // false: a preset that suits the hand (core/hand.cpp)
    DigitPose digits[DIGIT_COUNT];
    bool on = false;
    std::string part;
    V2 at;                 // the middle of the hand, or of the butt (design mm)
    double angle = 105;    // the line the fingers wrap round (or the butt pad's line), degrees: 0 toward the muzzle, 90 down
    // more freedom (all 0 / off: as before)
    double elbow = 0;      // degrees: the elbow swung round the line from shoulder to wrist (+ up and out)
    double twist = 0;      // degrees: the hand rolled about the grip line (on the gun) or about the forearm (off it)
    double dz = 0;         // mm: on the gun, lifted off its side (away from the gun)
    bool under = false;    // a support hand along a fore-end: slid down the side so its knuckles are at the part's top
                           // edge (the fingers wrap over it, clear of the sights); off: centred on its point
    bool free = false;     // off the gun (on = false) and placed somewhere: the wrist at `pos` (else it hangs at the side)
    double pos[3] = {0, -500, 0};   // free: the wrist, body frame mm (forward, up, right of the aiming eye)
};
struct BodyHold {
    bool set = false;      // false: worked out from the gun (holdOf)
    V2 eye;                // the aiming eye, in the gun's coordinates (mm)
    double eyeZ = 0;       // across the gun, mm: + is the gun's right side
    double yaw = 0;        // the body turned against the gun, degrees (+ = to its right)
    double tilt = 0;       // the muzzle lowered against the body, degrees
    // the shoulder pocket, where a stock's butt beds in: forward, up and right of the aiming eye, mm (body frame)
    double pocket[3] = {-90, -120, 25};
};
enum { HOLD_AIM, HOLD_HIGH, HOLD_LOW, HOLD_COUNT };   // aiming, high ready (muzzle up), low ready (muzzle down)
struct Pose { HandHold firing, support, butt; BodyHold hold[HOLD_COUNT]; };
// A recorded hand animation (inspecting, reloading, working a control): keys on a timeline, each where both hands
// are then. The hands start and end in the aiming hold and move smoothly through the keys. From a key that grips,
// that hand holds the part it's on and pulls it along (through the physics) until a later key lets go. A key can
// also drop the magazine or put a fresh one in. A slot with no keys isn't animated: the plain action happens instead.
struct AnimKey {
    double t = 0;                        // seconds from the start
    HandHold firing, support;
    bool gripF = false, gripS = false;   // from here, the hand holds its part and moves it
    std::string event;                   // "" | "dropmag" (the magazine is let go) | "freshmag" (a new one goes in) |
                                         // "clipin" (a stripper clip of rounds in the support hand) | "strip" (its rounds
                                         // pushed into the magazine one by one until the next key) | "clipout" (the clip goes) |
                                         // "loadround" (a round pushed in by hand: a built-in magazine with room, else the
                                         // open chamber) | "loadfill" (the built-in magazine topped up)
    double turn = -1;                    // a gripped part that turns (a bolt): how far it's turned from closed, degrees
                                         // (-1: the hand doesn't turn it)
    // the gun moved from the hold (brought up to look at it, tipped to see the port): forward, up, toward the gun's
    // right (mm), then raised muzzle, turned right, rolled right (degrees), about the firing hand. All 0: where the hold has it.
    double gun[6] = {0, 0, 0, 0, 0, 0};
};
struct Animation { std::vector<AnimKey> keys; };   // kept in time order
struct AnimHands {
    HandHold firing, support; bool gripF = false, gripS = false; double turn = -1; double gun[6] = {0, 0, 0, 0, 0, 0};
    // a hand going onto or off the gun (or between two places off it): the hand above is the nearer key's (what the
    // physics uses); for drawing, it moves from `from` toward `to` by `u` (-1: not moving between the two)
    HandHold fromF, toF, fromS, toS; double uF = -1, uS = -1;
};
bool gunMoved(const double g[6]);
const char* holdName(int h);
const char* holdKey(int h);
double defaultHandAngle(const std::string& which, const std::string& style = "");   // firing, support, butt
std::string heldWith(const struct Design& d);  // "one hand", "two hands", or "" with no firing hand placed
BodyHold holdOf(const struct Design& d, int h); // the hold as posed, or one worked out from the gun
// animations: the slots a gun has (the fixed ones, then one per control other than the trigger), their names, how
// long one runs (its last key, then back to the hold), and where the hands are at a moment of it
std::vector<std::string> animSlots(const struct Design& d);
std::string animSlotName(const struct Design& d, const std::string& slot);
// Several versions of one animation (a few reloads, for variety): "reload", "reload~2", "reload~3"... The game picks
// one of those that have keys at random each time (sim::playAnim). animBase drops the "~n"; animVersions lists the
// slot's versions that exist (the plain one always first); newAnimVersion is the next free name.
std::string animBase(const std::string& slot);
std::vector<std::string> animVersions(const struct Design& d, const std::string& slot);
std::string newAnimVersion(const struct Design& d, const std::string& slot);
double animLength(const Animation& a);
// a stripper clip in the support hand at time t: rounds still on it (-1: none in the hand), as the simulation would
// have it with the magazine empty (for drawing it while the animation is edited)
int clipAt(const struct Design& d, const Animation& a, double t);
int clipSizeOf(const struct Design& d);   // rounds a stripper clip holds for this gun (its magazine's setting, else 5)
AnimHands animAt(const struct Design& d, const Animation& a, double t);
Animation defaultInspect(const struct Design& d);   // a plain look over the gun (it's brought up and turned), for a gun with no "inspect"
// A gun made for NPCs to carry (like the simple guns enemies carry in some games): never reloaded, never runs out, not
// animated or simulated part by part; it just fires this fast, this wide, with its cartridge's bullet. Players can't
// take one.
// An attachment (the attachment designer): drawn with the same tools as a gun, saved apart (Attachments folder), and
// fitted to a gun's mounts later. Its job says what it does on a gun; its mount says how it goes on.
struct ReticleMark {               // one stroke of a reticle, in milliradians from the centre (x right, y up)
    int kind = 0;                  // 0 a line (x0, y0 to x1, y1), 1 a dot at (x0, y0), 2 a ring about (x0, y0), radius x1
    double x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    double size = 0.3;             // line width, dot size, ring thickness (mrad)
};
struct OpticDef {
    std::string kind = "reflex";   // reflex (a lit dot on a window, no magnification), scope (magnified, in a tube)
    double mag = 1, magMax = 0;    // magnification; magMax above mag: variable, from mag to magMax
    bool lensSet = false;          // false: the lenses are worked out from its shape (the ends, at mid height)
    V2 rear, front;                // lens centres, side view (design mm; across, at the attachment's middle)
    double eyeRelief = 80;         // scope: how far behind the rear lens your eye sits (mm)
    double objective = 40;         // scope: the front lens's diameter (mm)
    bool ffp = false;              // the reticle grows with the magnification (first focal plane)
    std::vector<ReticleMark> reticle;
    unsigned color = 0xE8302AFF;   // RGBA
    bool lit = true;               // glows (reflex dots always do)
};
struct AttachDef {
    bool on = false;
    std::string job = "other";     // optic grip bipod tripod bayonet light laser muzzle adapter stock magazine other
    std::string mount = "Picatinny";   // "Picatinny": clamps on a rail; anything else: fits attachment points of that kind
    bool atSet = false;            // false: where it mounts is worked out (the middle of its underside)
    V2 at; double atZ = 0;         // where it meets the rail's top, or the point (design mm)
    double clamp = 20;             // Picatinny: how much rail it takes (mm)
    std::string face = "under";    // which side meets the mount: under (sits on a rail, as drawn), top (hangs under one: a
                                   // grip), rear (its back end: onto a muzzle), front
    std::string muzzleKind = "brake";   // a muzzle device: brake (less kick), compensator (less climb), suppressor
                                        // (quiet, no flash, heard only close by), flashhider (a small flash)
    OpticDef optic;                // (a light or laser shines along this sight line, out of its front end)
    double beamDeg = 12;           // light: how wide its beam opens (degrees, edge to edge)
    double lumens = 600;           // light: how bright
    unsigned beamColor = 0;        // RGBA; 0: its kind's own (a light: warm white; a laser: red)
    double stab = 0;               // bayonet: damage a stab does (0: from how long the blade sticks out past the muzzle)
};
// a light's or laser's colour, its own or its kind's
unsigned beamColorOf(const AttachDef& a);
std::vector<ReticleMark> defaultReticle(const std::string& opticKind);   // a dot and ring (reflex), a duplex cross (scope)
void autoAttach(Design& d);        // fills in what isn't set by hand: the mount spot, the lenses
const std::vector<std::string>& attachJobs();
const char* attachJobName(const std::string& job);

// An energy weapon (0.9.21, the owner's: "sci-fi magic weapons for people who just want to have fun"): none of a real
// gun's requirements (no cartridge, breech, feeding or fire control); the parts are its looks. It shoots out of the
// muzzle point along the line from the breech face point, from a battery that plugs into its socket (swapped with R) or
// a power source inside it that recharges by itself. Kept in its own folder; fired on the range and the bench.
struct EnergyDef {
    bool on = false;
    std::string kind = "bolt";     // plasma (slow glowing balls), bolt (fast laser bolts), beam (a held laser), scatter (a
                                   // spread of bolts)
    int shots = 30;                // shots a battery holds (a beam: seconds of firing x 10)
    double rate = 6;               // shots a second
    bool autoFire = true;          // held trigger keeps firing (else one per pull)
    double damage = 25;            // per shot (a beam: per second)
    double speed = 120;            // m/s
    double spread = 0.4;           // degrees
    int pellets = 6;               // scatter: bolts a shot
    unsigned color = 0x30C0FFFF;   // RGBA of the shot
    std::string power = "battery"; // battery: one plugs into the socket; internal: recharges by itself
    std::string battery;           // the part that's the battery (slides out of its socket on a swap)
    double socketDeg = 270;        // which way the battery comes out (degrees in the side view: 270 down, 180 back)
    double swapTime = 1.2;         // seconds to change the battery
    double recharge = 4;           // internal: shots a second back once it rests (0.6 s after the last shot)
    bool cutout = true;            // heat (0.9.24): a safety cut-out stops it at 100% heat until it has cooled to 40%;
                                   // off, it keeps firing, misfires more and more, and melts past its limit
    // a railgun (kind "rail"): a slug thrown by magnets. Its speed comes from the energy, the rails' length (breech face
    // to muzzle) and the magnet coils (parts marked magnet); shots = slugs a magazine holds
    double slugGrams = 10;
    double shotKJ = 40;            // energy drawn from the battery per shot
    double batteryKJ = 600;        // a battery's store (shots a battery = batteryKJ / shotKJ, at most the slugs)
};
const std::vector<std::string>& energyKinds();
const char* energyKindName(const std::string& kind);
const char* energyKindBlurb(const std::string& kind);
void energyKindDefaults(EnergyDef& e, const std::string& kind);   // the kind's usual speed, rate, damage, colour
Design newEnergyWeapon();   // a starting energy weapon: a receiver, an emitter, a grip, a battery and an ammo counter
Design newRailgun();
// too heavy or too long to fire from the shoulder: it needs a tripod set down (the gun alone, not what's fitted to it)
constexpr double TRIPOD_KG = 15, TRIPOD_MM = 1500;
bool needsTripod(const Design& d, double* kg = nullptr, double* mm = nullptr);
// (0.10.5) tripods stand on the ground where the player sets them down (not fitted to the gun): a tripod is an attachment
// design with job "tripod"; its head is its mount spot (attach.at), its feet its lowest point
Design builtinTripod();            // the ready-made one: a cradle on a pintle, three legs, its head 850 mm up
double tripodFootY(const Design& t);   // design mm (y down): its lowest point
V2 tripodHead(const Design& t);        // where a gun sits on it (design mm)
// where a gun sits on a tripod: a mount point named "Tripod" on any part, else under its balance point (design mm, z across)
V2 gunTripodPoint(const Design& g, double* z = nullptr);        // a starting railgun: tungsten rails, six superconducting magnet coils, graphene fins
// a gun turned into an energy weapon (0.9.24, for blasters made from real guns): the same parts as its looks, the shots
// leaving along its bore, its first magazine the battery (else its own power), named "... (energy)"
Design energyFromGun(const Design& g);

struct NpcGunDef {
    bool on = false;
    double rpm = 300;      // shots a minute while the NPC holds the trigger
    int burst = 1;         // shots per pull (1: single shots)
    double spread = 2;     // degrees: how wide its shots go (NPC guns are meant to be a bit bad)
    double damage = 0;     // to the player per hit (0: from its bullet's energy, 1 point per 60 J)
};
// An editor layer: parts grouped so you can hide or lock some while you work on others (the internals while you shape
// the receiver round them). Layers are only for editing: the bench, the physics and the range always use every part.
struct EdLayer;
void magazineLayer(struct Design& d);   // a gun with a magazine keeps it in a layer of its own, "Magazine" (made when needed; parts in Main are moved there)
// The sights (0.9.41, the owner's: "a sight line setting with an offset, so guns can have offset sights, like the Bren
// or the Chauchat"): the line you aim along, from the rear sight to the front sight's tip, drawn in the side view and
// set across the gun by `z` (a Bren's sights sit off to the left of its top magazine). Aiming puts the eye on this line
// (the pose's aim hold and the range), and the range sights the gun in so the bullets meet the line at `zeroM`.
// Off: as before (the eye just over the top of the gun, or where the pose put it).
struct SightDef {
    bool on = false;
    V2 rear, front;          // design mm: the rear notch or aperture, and the tip of the front post
    double z = 0;            // across the gun, mm (+ the gun's right side, - its left)
    double zeroM = 0;        // sighted in at this distance, m (0: 25 m one hand, 100 m two hands)
    bool eyeOn = true;       // the aiming eye kept on the line (only its distance back is posed)
};
// The point on the sight line (extended either way) at this x
V2 sightPointAtX(const SightDef& s, double x);
void autoSights(struct Design& d);   // a sight line laid along the top of the gun, from over the breech to the muzzle
// A reference picture (0.8.62, the owner's: modelling real guns): a photo or drawing of the real gun laid behind the
// designer's side view (or under its top view), scaled to the gun's real size, to trace over. Looks only, for editing.
struct RefPicture {
    bool on = false;
    std::string file;            // in the user folder's References
    double x = 0, y = 0;         // the picture's top-left corner: side view design mm (x, y); top view (x, z)
    double mm = 0.2;             // millimetres per pixel
    double angle = 0;            // degrees it's turned (+ clockwise on screen in the side view)
    double opacity = 0.55;
    bool front = false;          // drawn over the parts (faint) instead of behind them
    bool flip = false;           // mirrored left to right (a photo of the other side)
    bool shown = true;
};
// A mirror plane (0.10.9, the owner's friend: "a set of axes you can assign by coordinate and then mirror over"): parts
// are mirrored over it. axis 0: x = at (front to back), 1: y = at (design y, + down: top to bottom), 2: z = at (side to
// side). JSON `mirrorPlanes` only when any.
struct MirrorPlane { int axis = 2; double at = 0; bool shown = true; };
struct EdLayer { int id = 0; std::string name = "Main"; bool visible = true, locked = false, faint = false; };   // (faint: shown see-through, can't be picked)
struct Design {
    std::string name = "Untitled action";
    double speed = 0.02;                 // slow-motion speed for shots
    double friction = 0.12;              // contact friction coefficient
    std::vector<BodyDef> bodies;
    std::vector<JointDef> joints;
    BreechDef breech;
    Pose pose;                           // how it's held (nothing placed in older blueprints)
    NpcGunDef npcGun;                    // made for NPCs only (off in older blueprints)
    std::vector<EdLayer> layers;         // editor layers (none in older blueprints: everything in Main)
    std::vector<MirrorPlane> mirrorPlanes;   // planes to mirror parts over (0.10.9)
    RefPicture refSide, refTop;          // reference pictures to trace (off in older blueprints)
    SightDef sights;                     // the sight line (off in older blueprints)
    bool fcgRequired = false;            // built-in fire control needs a part marked as the fire control group (new guns
                                         // since 0.8.39; older blueprints fire as they always did)
    AttachDef attach;                    // this is an attachment, not a gun (the attachment designer)
    EnergyDef energy;                    // an energy weapon (off in older blueprints)
    std::vector<std::pair<std::string, double>> addMass;   // (not saved) attachments fitted on: grams on the part they ride on
    std::map<std::string, Animation> anims;   // by slot: "work_action", "inspect", "reload", "reload_empty", "clear_jam", "control:<part id>"
    // where the blueprint came from (filled in when loading; saving always writes the current version)
    int format = 1;                      // blueprint format number (GUNSMITH_BLUEPRINT_FORMAT when saved)
    std::string savedWith;               // app version that saved it, "" for blueprints older than versioning

    int bodyIndex(const std::string& id) const {
        for (size_t i = 0; i < bodies.size(); i++) if (bodies[i].id == id) return (int)i;
        return -1;
    }
};
// Can it fire at all: drawn fire control (a striker part), or a part marked as the fire control group, or an older
// design that doesn't need one. `why` says what's missing.
bool hasFireControl(const Design& d, std::string* why = nullptr);
// editor layers: the one with this id (Main if there's none), whether a part is shown / can be picked
EdLayer layerOf(const Design& d, int id);
bool partShown(const Design& d, const BodyDef& b);
bool partLocked(const Design& d, const BodyDef& b);
bool partFaint(const Design& d, const BodyDef& b);      // its layer is shown faint (see-through, not pickable)
bool partPickable(const Design& d, const BodyDef& b);   // shown, not locked, not faint: the editor's tools can pick it

// Shape helpers: the outline actually used for physics and drawing.
void fixShape(BodyDef& b);                                     // keep rad/bulge sized to pts
std::vector<V2> outlineOf(const BodyDef& b);
V2 centroidOf(const BodyDef& b);
int magStackOf(const BodyDef& b);       // 1 or 2: a magazine's stack, set by hand or fitted
// The top round's angle and the follower's push, degrees from the bore (see BodyDef::roundAngle), as they work out:
// set by hand, else from the magazine's shape. False if it isn't a box magazine (a tube, a belt...).
bool magFeedAngles(const Design& D, const BodyDef& b, double& roundDeg, double& feedDeg);
// Where a magazine's top round lies, as drawn: its middle and the way it points (toward the muzzle), design mm.
bool magMouth(const Design& D, const BodyDef& b, V2& mid, V2& fwd);
// The side the magazine sticks out (+1 right, -1 left, 0 none): a swung-out one (sideways) or an older fitted one
int magSideOf(const BodyDef& b);
// For the physics: every swung-out magazine (BodyDef::sideways) becomes a side magazine fed across the gun (only its
// mouth in the side view, as long as it sticks out, its well holding it at the mouth). Applied to the simulation's
// own copy of the design; the drawn magazine keeps its shape for the eye.
void sideMagsForSim(Design& D);
std::vector<V2> circlePts(V2 c, double r, std::vector<double>* bulge);

// Editing operations (Sprocket-style shaping).
std::vector<BodyDef> splitBody(const BodyDef& b, V2 a, V2 c);   // knife cut along segment a-c; returns the pieces (1 if no cut)
void mirrorBody(BodyDef& b, V2 a, V2 c);
BodyDef mirrorImage(const BodyDef& src);                            // src reflected by its mirror link (shape and look)
void setMirrorPlane(BodyDef& b, int axis, double at);               // b's mirror link reflects over that plane (0.10.9)
bool mirroredOver(const BodyDef& b, int axis, double at);           // b's mirror link is that plane
BodyDef reflectedOver(const BodyDef& b, int axis, double at);       // b's shape and look reflected over that plane (its own mirror link kept)
int movePlaneMirrors(Design& d, int axis, double from, double to);  // live mirrors over a plane follow it when it moves; how many pairs
bool mirrorMatches(const BodyDef& src, const BodyDef& other);       // other already is src's mirror image
int mirrorPartner(const Design& d, int bodyIndex);                  // the other part of its live mirror, or -1
// Keeps live mirrors in step. With `prev`: the part of each pair that changed since then is copied to the other (if
// both changed, `prefer` when it's in the pair). Without: `prefer` is copied to its partner. Returns parts updated.
int syncMirrors(Design& d, const Design* prev = nullptr, int prefer = -1);                         // reflect across the line through a and c
void flipBody(BodyDef& b, bool horizontal);
// a round part's turning axis, as an angle (degrees, the side view): what roundAxis gives now
double roundAxisAngle(const BodyDef& b);
// a round part turned by deg (call before its outline turns): its axis goes with it
void turnRoundAxis(BodyDef& b, double deg);                      // flip about its own centre
constexpr int MAX_CORNERS = 1024;                                 // corners a part can be given (older blueprints may have more)
int subdivideBody(BodyDef& b);                                   // add a vertex in the middle of every edge, longest first, up to
                                                                 // MAX_CORNERS; returns how many were added
void simplifyBody(BodyDef& b, int maxCorners = MAX_CORNERS);
// Two parts' side outlines combined: op 0 merge (union), 1 keep the overlap (intersect), 2 cut b away from a. False (with
// why) when there's nothing to combine. The result fits the corner limit, within a grid step or so of the true shape.
// How far (mm) a coil spring with nothing inside it can be squeezed before it buckles sideways: the spring
// standard's formula (EN 13906-1) for ends seated flat, from its free length and mean coil diameter. A spring
// short for its width never buckles (returns a huge number).
double bucklingSqueeze(double freeLen, double coilDia, double wire);
// How far this coil spring can be squeezed before it bows out sideways (mm; 1e9 = never): a guide rod part, or its own
// rod over 90% of the free length, stops it; a shorter rod leaves the uncovered length free to buckle.
double springBuckleAt(const JointDef& j, double lenMM = -1);   // squeeze (mm) where it bows out; lenMM = its length now (a rod covers more of a squeezed spring)
double springRodDia(const JointDef& j);   // its rod's diameter as drawn (mm)
double springRodLen(const JointDef& j);   // its rod's length (mm)

// Engravings (see MarkDef): keep them on their part when it's moved, turned, flipped or mirrored as a whole, or made
// thicker or moved in depth (call after edits; cheap when there are none). Reshaping the outline leaves them where they are.
void followMarks(BodyDef& b);
// The way a part's track lets it slide from where it sits (degrees, as BodyDef::ctrlDir: 0 forward, 90 down), if it has
// one: a button's natural push direction.
bool trackDirection(const Design& d, const std::string& partId, double& deg);
// A mark as lines to draw (design mm), each point with its surface direction: text is spelt out in a single-stroke
// lettering (capitals, figures and common signs; small letters are written as capitals).
struct MarkPt { P3d p, n; };
std::vector<std::vector<MarkPt>> markLines(const MarkDef& m);
std::vector<std::vector<V2>> strokeText(const std::string& text, double height, double* width = nullptr);   // flat, x right, y up, centred
P3d textRightFor(P3d n, double turnDeg);   // the way text reads on a surface facing n (design axes), turned by turnDeg
// Shaped in depth (see BodyDef::depthOff): whether a part is, keeping it in step after its outline changed (call after
// edits), its corners on the near and far faces (x, y, z in mm), how deep it reaches, and its outline where the plane
// at depth z cuts it (one or more pieces)
bool depthShaped(const BodyDef& b);
void normalizeDepth(BodyDef& b);
void depthRings(const BodyDef& b, std::vector<P3d>& nearR, std::vector<P3d>& farR);
void depthSpan(const BodyDef& b, double& z0, double& z1);
std::vector<std::vector<V2>> depthSection(const BodyDef& b, double z);
std::vector<int> triangulateOutline(const std::vector<V2>& p);   // ear clipping, any winding: index triples
// the solid as triangles (outward, x y z mm): near face, far face, then two per side wall (tag: -1 near, -2 far, else the edge)
void depthTriangles(const BodyDef& b, std::vector<P3d>& v, std::vector<int>& tri, std::vector<int>* tag = nullptr);
// Free 3D meshes (BodyDef::mesh): whether a part is one; turning a part into one (its solid as it is now, shaped in
// depth or not); its triangles (with which face each came from); its span in depth; its outline(s) where the plane at
// depth z cuts it; and keeping the outline in step with it (call after edits: whole-part moves of the outline, depth
// or thickness carry the mesh along, then the outline is set from the mesh).
bool meshShaped(const BodyDef& b);
void meshFromPart(BodyDef& b);
void meshTriangles(const MeshDef& m, std::vector<int>& tri, std::vector<int>* faceOf = nullptr);
void meshSpan(const MeshDef& m, double& z0, double& z1);
std::vector<std::vector<V2>> meshSection(const MeshDef& m, double z);
void meshSync(BodyDef& b);
P3d meshFaceNormal(const MeshDef& m, int f);    // outward, unit
P3d meshFaceCentre(const MeshDef& m, int f);
void meshOrient(MeshDef& m);                     // turn every face to wind outward
// Editing: cut every face the plane (axis 0 x, 1 y, 2 z = at) crosses, adding corners where it crosses edges (a ring
// of new corners round the part: drag them to cave it in or bulge it out); returns the new corners. Extrude a face
// `dist` mm along its outward direction (new side faces); returns the moved face's corners. Split a face across from
// one corner to another. Remove corners (their faces close up; refused if it would leave fewer than 4).
std::vector<int> meshCut(MeshDef& m, int axis, double at);
std::vector<int> meshExtrude(MeshDef& m, int face, double dist);
// Several faces pushed out together (each corner along the average outward direction of its picked faces), as one
// block: faces that share an edge stay joined, side walls only round the outside edge. Returns the moved corners.
std::vector<int> meshExtrudeFaces(MeshDef& m, const std::vector<int>& faces, double dist);
// The corners joined into one at `at` (faces closing up round it; faces left with under 3 corners go). Returns the
// joined corner's index, or -1 if it would leave too little of the part.
int meshMergeVerts(MeshDef& m, const std::vector<int>& verts, P3d at);
// A new edge between corners a and b across a face they share (it's split in two). False if no face has both, or
// they're already neighbours.
bool meshConnect(MeshDef& m, int a, int b);
// A new corner part way (t) along the edge a-b, put into every face that has that edge. Returns it, or -1.
int meshSplitEdge(MeshDef& m, int a, int b, double t = 0.5);
// The side edge (across the thickness) at outline corner v of a flat part split in two: the part made a 3D mesh
// first. Returns the new mesh corner, or -1 (turned/leaned parts, or no such edge).
int splitSideEdge(BodyDef& b, int v, double t = 0.5);
// Every side edge split at the middle of the thickness (a ring of corners round the part). Returns the new corners.
std::vector<int> splitAllSideEdges(BodyDef& b);
bool meshRemoveVerts(MeshDef& m, std::vector<int> verts);
bool combineOutlines(const BodyDef& a, const BodyDef& b, int op, std::vector<V2>& out, std::string* why = nullptr,
                     std::vector<double>* rad = nullptr);   // given: rounded corners that survive keep their rounding
// Cuts corners off flat (a chamfer, or bevel in side view), each `size` mm back along both edges; `which` empty = all
// corners. Stops at the corner limit. Returns how many were cut.
int chamferCorners(BodyDef& b, double size, const std::vector<int>& which = {});    // drop the corners that change the shape least
int splitEdge(BodyDef& b, int edge);                             // add a vertex in the middle of one edge (on its curve); returns its index,
                                                                 // or -1 when the part already has MAX_CORNERS

// Magazine maker.
// Welding: parts that share a weld tag move as one piece. weldParts joins two parts (and whatever each was already
// welded to); unweld takes one part out of its piece. weldJointsToTags turns the weld joints older blueprints used
// into tags (a part welded to the ground becomes fixed).
void weldParts(Design& d, const std::string& a, const std::string& b);
// (0.9.38, the owner's: "tell me why a mechanism is unstable") a check of how the parts are joined, done on the drawing
// alone: loose moving parts, parts held twice (pinned at two spots, pinned and sliding in the same part), pins outside
// their parts, track riders off their slot, a frame part riding a moving part's track, moving parts drawn into each
// other. Plain words; part/joint name what to select (-1: none)
// (0.10.0, the owner's backlog: "mechanism helpers: ready-made toggles, levers, cams to drop in and reshape") a working
// mechanism of plain parts and ordinary joints put in at `at` (design mm), held by the frame part there (else the
// first fixed part, else the ground): "toggle" (two links on three pins and a bolt that slides back, a spring pushing it
// home: the knee folds up as the bolt goes back), "lever" (a bar on a pin with a return spring), "cam" (a slide whose
// slanted slot lifts a follower as it goes back). The new parts pass through others (Solid: none) until given layers.
// Returns the new parts' ids.
std::vector<std::string> addMechanism(Design& d, const std::string& kind, V2 at);
struct MechProblem { std::string text; int part = -1, joint = -1; bool serious = false; };
std::vector<MechProblem> mechanismProblems(const Design& d);
// (0.10.17) the same from the running physics: the gun run untouched for a moment (liveproblems.cpp)
std::vector<MechProblem> liveProblems(const Design& d, double seconds = 0.6);
// Every part a joint holds (a pin: a, b and its further parts; "world" left out)
std::vector<std::string> jointParts(const JointDef& j);
// A part is gone: joints on it go, except a pin that still holds two or more parts, which just lets it go
void dropPartJoints(Design& d, const std::string& id);
void unweld(Design& d, const std::string& id);
std::vector<int> weldedWith(const Design& d, int i);   // the parts in i's piece (including i)
void weldJointsToTags(Design& d);
// A fitted magazine reshaped by hand keeps its shape from then on; its rounds keep their place (they're laid along a
// round path made from where they were).
void freezeMagazine(BodyDef& b, const Cartridge& c);
std::vector<V2> autoRoundPath(const BodyDef& b, const Cartridge& c);   // where the rounds sit when nothing is drawn: feed spot first
void generateMagazine(Design& d, int bodyIndex);               // rebuild the magazine shape and its well
V2 magCentre(const MagGen& g, double s, double* phiDeg);       // point on the magazine centreline, s mm below the lips

// JSON in the same format as the browser prototype (extra fields are ignored there).
std::string designToJson(const Design& d, bool pretty = false);   // stamps the current version and format
// A note for the user if the blueprint came from a newer Gunsmith3D, "" otherwise.
std::string blueprintVersionNote(const Design& d);
bool designFromJson(const std::string& text, Design& out, std::string* err = nullptr);

// Height of the baseplate (mm, y down): below every part, with room for magazines to drop clear.
double groundLevelMM(const Design& d);
// How far (degrees) a turning bolt turns from shut before its lugs are free and it can be drawn back
double boltUnlockDeg(const BodyDef& d);
double materialStrengthMPa(const std::string& material);   // what it takes before it gives (yield, roughly)
// A turning bolt's lugs against a shot: how many times stronger they are than the push they hold (< 1: they shear).
// 0 when it has no designed lugs. `why`: what decides it, in words.
double lugStrength(const Design& d, const BodyDef& bolt, std::string* why = nullptr);
// The ways a bolt can open (the Bolt tab's "How it locks"), made from the parts you have: a turning bolt (lift the
// handle, then pull), a straight pull with a turning head (a bolt body with the handle drives the head round by a cam
// as it's pulled: Steyr-Mannlicher, Schmidt-Rubin), a straight pull with a tilting bolt (the bolt's back drops behind
// a shoulder; pulling lifts it out first: Lee Navy). Returns "" or what stopped it.
std::string makeTurnBolt(Design& d, int bolt);
std::string makeStraightPull(Design& d, int bolt, double camLen = 16);
std::string makeTiltingBolt(Design& d, int bolt, double rise = 2.5);
std::string boltActionKind(const Design& d, int bolt);     // "turn", "straight", "tilt", "fixed", "slide"


// Barrels: where a barrel part's chamber mouth and muzzle are (design mm), and the firing system kept in step with the
// barrels drawn: the first is the breech's chamber, the rest its further chambers, each with its own cartridge.
// Does nothing in a design without barrel parts (older blueprints keep their placed breech face and muzzle).
bool barrelEnds(const BodyDef& b, V2& rear, V2& muzzle);
void syncBarrels(Design& d);
// (0.10.14, the owner's: "smoothbore musket, rifled musket, smoothbore bored through and rifled bored through") the Barrel
// tool's kinds. Bored through: open at the back and chambered for a cartridge, loaded from the breech. Musket: closed by a
// breech plug, loaded from the muzzle (core/muzzle.cpp).
// (0.10.15) The owner's two coloured finish pictures (stained wood, blued steel) are grey now, tinted by the part's
// colour like the others: the colour that gives their original look ("" for any other picture)
std::string ownFinishColour(const std::string& texture);
enum BarrelKind { BK_RIFLED = 0, BK_SMOOTH = 1, BK_MUSKET = 2, BK_RIFLED_MUSKET = 3 };
const char* barrelKindName(int k);
int barrelKindOf(const BarrelDef& b);
BodyDef makeBarrelPart(V2 rear, V2 muzzle, const Cartridge& cart, int kind);   // the Barrel tool's part (no id or name)
void setBarrelKind(BodyDef& b, int kind);              // made into another kind (bore and outline follow)
Cartridge barrelProfileCart(const BarrelDef& b);       // what its outline is sized round (a musket: its bore and plug)
// after its cartridge or bore changed: the outline the tool drew for the old one is redrawn for the new one; a shape of
// the player's own is only thickened where the chamber or bore would break through its wall (a 12 gauge chamber cut in
// a 9 mm barrel used to take the whole barrel away)
bool refitBarrel(BodyDef& b, const BarrelDef& before);
// (0.10.14, the owner's: "dynamic naming of specific parts like the bolt or magazine") what a part is called from what
// it does ("" = nothing special), and the renaming of parts whose names are automatic
std::string roleName(const Design& d, const BodyDef& b);
bool defaultPartName(const std::string& n);            // "Part 7", "Part 7 copy"
void autoNameParts(Design& d);
std::vector<std::string> cartsClosedBy(const Design& d, const std::string& part);   // the cartridges of the chambers a part closes
int barrelCount(const Design& d);
struct PresetInfo { const char* key; const char* label; };
const std::vector<PresetInfo>& presetList();
Design loadPreset(const std::string& key);
