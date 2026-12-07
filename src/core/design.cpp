#include "carve.hpp"
#include "design.hpp"
#include "muzzle.hpp"
#include "version.hpp"
#include "json.hpp"
#include <algorithm>
#include <cctype>
#include <cstring>
#include <cmath>
#include <filesystem>
#include <set>
#include <fstream>
#include <sstream>

using json = nlohmann::json;
static const double PI_ = 3.14159265358979323846;

static json v2j(const V2& v) { return json::array({v.x, v.y}); }
static V2 j2v(const json& j) {
    V2 v;
    if (j.is_array() && j.size() >= 2) { v.x = j[0].get<double>(); v.y = j[1].get<double>(); }
    return v;
}
template <class T> static T opt(const json& j, const char* k, T def) {
    auto it = j.find(k);
    if (it == j.end() || it->is_null()) return def;
    try { return it->get<T>(); } catch (...) { return def; }
}

// ---------------------------------------------------------------- cartridges
static void cartHeavyToJson(const Cartridge& c, json& j);
static json cartToJson(const Cartridge& c) {
    json j = {{"name", c.name}, {"caseLen", c.caseLen}, {"rimDia", c.rimDia}, {"rimThick", c.rimThick}, {"baseDia", c.baseDia},
            {"shoulderDia", c.shoulderDia}, {"shoulderAt", c.shoulderAt}, {"neckDia", c.neckDia}, {"bulletDia", c.bulletDia},
            {"oal", c.oal}, {"noseLen", c.noseLen}, {"bulletMass", c.bulletMass}, {"velocity", c.velocity}, {"rimmed", c.rimmed},
            {"nose", c.nose}, {"meplat", c.meplat}, {"tailLen", c.tailLen}, {"tailDia", c.tailDia}, {"seat", c.seat},
            {"custom", [&] { json a = json::array(); for (auto& q : c.custom) a.push_back({q.x, q.y}); return a; }()},
            {"massFromShape", c.massFromShape}, {"kind", c.kind}, {"projectiles", c.projectiles}, {"shotDia", c.shotDia},
            {"headLen", c.headLen}, {"hullColor", c.hullColor}};
    cartHeavyToJson(c, j);
    return j;
}
static void cartHeavyToJson(const Cartridge& c, json& j) {   // (0.10.17) only what's set
    if (c.explosive()) { j["fill"] = c.fill; j["fillGrams"] = c.fillGrams; }
    if (c.fuze != "impact") j["fuze"] = c.fuze;
    if (c.fuzeTime > 0) j["fuzeTime"] = c.fuzeTime;
    if (c.armAt > 0) j["armAt"] = c.armAt;
    if (c.rocket()) j["motor"] = {{"grams", c.motorGrams}, {"burn", c.motorBurn}, {"delay", c.motorDelay}, {"isp", c.motorIsp}};
    if (c.fins > 0) j["fins"] = {{"count", c.fins}, {"span", c.finSpan}, {"chord", c.finChord}};
    if (c.tracer) j["tracer"] = true;
    if (c.bodyColor) j["bodyColor"] = c.bodyColor;
}
static void cartHeavyFromJson(const json& j, Cartridge& c) {
    c.fill = opt<std::string>(j, "fill", "");
    if (fillIndex(c.fill) == 0) c.fill.clear();
    c.fillGrams = std::max(0.0, opt<double>(j, "fillGrams", 0.0));
    c.fuze = opt<std::string>(j, "fuze", "impact") == "time" ? "time" : "impact";
    c.fuzeTime = std::clamp(opt<double>(j, "fuzeTime", 0.0), 0.0, 120.0);
    c.armAt = std::clamp(opt<double>(j, "armAt", 0.0), 0.0, 500.0);
    if (j.contains("motor") && j["motor"].is_object()) {
        const json& m = j["motor"];
        c.motorGrams = std::max(0.0, opt<double>(m, "grams", 0.0)); c.motorBurn = std::clamp(opt<double>(m, "burn", 0.5), 0.01, 30.0);
        c.motorDelay = std::clamp(opt<double>(m, "delay", 0.0), 0.0, 10.0); c.motorIsp = std::clamp(opt<double>(m, "isp", 180.0), 20.0, 400.0);
    }
    if (j.contains("fins") && j["fins"].is_object()) {
        const json& f = j["fins"];
        c.fins = std::clamp(opt<int>(f, "count", 0), 0, 12); c.finSpan = std::max(0.0, opt<double>(f, "span", 0.0)); c.finChord = std::max(0.0, opt<double>(f, "chord", 0.0));
    }
    c.tracer = opt<bool>(j, "tracer", false);
    c.bodyColor = opt<unsigned>(j, "bodyColor", 0u);
}
static Cartridge cartFromJson(const json& j) {
    Cartridge c;
    c.name = opt<std::string>(j, "name", c.name);
    c.caseLen = opt<double>(j, "caseLen", c.caseLen); c.rimDia = opt<double>(j, "rimDia", c.rimDia);
    c.rimThick = opt<double>(j, "rimThick", c.rimThick); c.baseDia = opt<double>(j, "baseDia", c.baseDia);
    c.shoulderDia = opt<double>(j, "shoulderDia", c.shoulderDia); c.shoulderAt = opt<double>(j, "shoulderAt", c.shoulderAt);
    c.neckDia = opt<double>(j, "neckDia", c.neckDia); c.bulletDia = opt<double>(j, "bulletDia", c.bulletDia);
    c.oal = opt<double>(j, "oal", c.oal); c.noseLen = opt<double>(j, "noseLen", c.noseLen);
    c.bulletMass = opt<double>(j, "bulletMass", c.bulletMass); c.velocity = opt<double>(j, "velocity", c.velocity);
    c.rimmed = opt<bool>(j, "rimmed", c.rimmed);
    c.nose = opt<std::string>(j, "nose", "auto");   // older cartridges keep the original shape
    if (noseIndex(c.nose) == 0) c.nose = "auto";
    c.meplat = std::clamp(opt<double>(j, "meplat", 0.0), 0.0, 0.95);
    c.tailLen = std::max(0.0, opt<double>(j, "tailLen", 0.0)); c.tailDia = std::clamp(opt<double>(j, "tailDia", 0.8), 0.3, 1.0);
    c.seat = std::max(0.0, opt<double>(j, "seat", 0.0));
    if (j.contains("custom") && j["custom"].is_array())
        for (auto& q : j["custom"]) if (q.is_array() && q.size() >= 2) c.custom.push_back({q[0].get<double>(), q[1].get<double>()});
    c.massFromShape = opt<bool>(j, "massFromShape", false);
    c.kind = cartKindId(cartKindIndex(opt<std::string>(j, "kind", "centerfire")));
    c.projectiles = std::clamp(opt<int>(j, "projectiles", 1), 1, 2000);
    c.shotDia = std::clamp(opt<double>(j, "shotDia", 0.0), 0.0, 30.0);
    c.headLen = std::clamp(opt<double>(j, "headLen", 8.0), 0.0, 60.0);
    c.hullColor = opt<unsigned>(j, "hullColor", 0xB0302AFF);
    cartHeavyFromJson(j, c);
    if (c.massFromShape) c.bulletMass = bulletShapeMass(c);
    return c;
}
static Cartridge mk(const char* n, double caseLen, double rim, double rimT, double base, double shDia, double shAt, double neck,
                    double bullet, double oal, double nose, double mass, double vel, bool rimmed) {
    Cartridge c;
    c.name = n; c.caseLen = caseLen; c.rimDia = rim; c.rimThick = rimT; c.baseDia = base; c.shoulderDia = shDia; c.shoulderAt = shAt;
    c.neckDia = neck; c.bulletDia = bullet; c.oal = oal; c.noseLen = nose; c.bulletMass = mass; c.velocity = vel; c.rimmed = rimmed;
    return c;
}
// Nominal published dimensions; bullet weights and velocities are typical loads, not a reloading reference.
// ---------------------------------------------------------------- bullet shapes
static const char* NOSE_IDS[] = {"auto", "spitzer", "round", "flat", "hollow", "wadcutter", "semiwad", "ball", "custom"};
const char* noseStyles() { return "Classic\0Spitzer\0Round nose\0Flat nose\0Hollow point\0Wadcutter\0Semi-wadcutter\0Round ball\0Custom (drawn)\0"; }
const char* noseId(int i) { return NOSE_IDS[std::clamp(i, 0, 8)]; }
int noseIndex(const std::string& id) { for (int i = 0; i < 9; i++) if (id == NOSE_IDS[i]) return i; return 0; }
double bulletBase(const Cartridge& c) {
    if (c.nose == "ball") return std::max(0.0, c.oal - c.bulletDia);
    double seat = c.seat > 0 ? c.seat : c.bulletDia * (c.shoulderAt < c.caseLen - 0.5 ? 1.1 : 0.55);  // bottleneck cases seat deeper
    return std::clamp(c.caseLen - seat, 0.5, c.oal - 1.0);
}
std::vector<V2> bulletShape(const Cartridge& c) {
    std::vector<V2> p;
    if (c.nose == "auto") return p;
    // the nose starts no further back than the case mouth: inside the case the bullet is full width
    double R = c.bulletDia / 2, xb = bulletBase(c), tip = c.oal, L = std::clamp(c.noseLen, 0.3, std::max(0.3, tip - std::max(xb, c.caseLen) - 0.2));
    double m = std::clamp(c.meplat, 0.0, 0.95) * R;
    if (c.nose == "custom" && c.custom.size() >= 2) {
        for (auto& q : c.custom) p.push_back({xb + q.x, std::max(0.0, q.y)});
        return p;
    }
    if (c.nose == "ball") {  // a sphere: the whole bullet is the "nose"
        for (int k = 0; k <= 16; k++) { double a = PI_ * k / 16; p.push_back({xb + R - R * std::cos(a), R * std::sin(a)}); }
        return p;
    }
    // base, with an optional boat tail
    double tl = std::clamp(c.tailLen, 0.0, (tip - xb) * 0.4);
    if (tl > 0.05) { p.push_back({xb, R * std::clamp(c.tailDia, 0.3, 1.0)}); p.push_back({xb + tl, R}); }
    else p.push_back({xb, R});
    double xn = tip - L;   // where the nose begins
    const int N = 10;
    if (c.nose == "spitzer") {  // a tangent ogive, cut off at the flat tip
        double rho = (L * L + R * R) / (2 * R);
        p.push_back({xn, R});
        for (int k = 1; k <= N; k++) {
            double x = L * k / N, r = std::sqrt(std::max(0.0, rho * rho - x * x)) + R - rho;  // x from the nose's start: R there, 0 at the tip
            if (r <= m) { p.push_back({xn + x, m}); break; }
            p.push_back({xn + x, r});
        }
        if (p.back().y > 0.01) p.push_back({p.back().x, 0});
    } else if (c.nose == "round" || c.nose == "hollow") {  // an elliptical round nose (a hollow point is blunter, with a cavity)
        double mm = c.nose == "hollow" ? std::max(m, 0.45 * R) : m;
        p.push_back({xn, R});
        for (int k = 1; k <= N; k++) {
            double x = L * k / N, r = R * std::sqrt(std::max(0.0, 1 - (x / L) * (x / L)));
            if (r <= mm) { p.push_back({xn + x, mm}); break; }
            p.push_back({xn + x, r});
        }
        if (c.nose == "hollow") {  // the cavity
            double depth = std::min(L * 0.6, mm * 1.6), xt = p.back().x;
            p.push_back({xt, mm * 0.7}); p.push_back({xt - depth, mm * 0.35}); p.push_back({xt - depth, 0});
        } else if (p.back().y > 0.01) p.push_back({p.back().x, 0});
    } else if (c.nose == "flat") {  // a truncated cone
        double mm = std::max(m, 0.55 * R);
        p.push_back({xn, R}); p.push_back({tip, mm}); p.push_back({tip, 0});
    } else if (c.nose == "wadcutter") {  // full diameter to a sharp-edged flat front
        p.push_back({tip - 0.3, R}); p.push_back({tip, R * 0.92}); p.push_back({tip, 0});
    } else if (c.nose == "semiwad") {  // a full-width shoulder, then a cone to a wide flat
        double sh = std::min(L * 0.25, 1.5), mm = std::max(m, 0.6 * R);
        p.push_back({xn, R}); p.push_back({xn + sh * 0.3, R * 0.86}); p.push_back({tip, mm}); p.push_back({tip, 0});
    } else {
        p.push_back({tip, R}); p.push_back({tip, 0});
    }
    return p;
}
double bulletLength(const Cartridge& c) { return std::max(c.bulletDia * 0.6, c.oal - bulletBase(c)); }
double spinStability(const Cartridge& c, double twistMM, bool rifled) {
    if (!rifled || twistMM <= 0) return 0;
    // the Miller rule, in its own units: grains, inches, calibers, with the speed correction
    double m = c.bulletMass * 15.4324, d = c.bulletDia / 25.4;
    if (d <= 0 || m <= 0) return 0;
    double t = (twistMM / 25.4) / d, l = (bulletLength(c) / 25.4) / d;
    double sg = 30.0 * m / (t * t * d * d * d * l * (1 + l * l));
    return sg * std::cbrt(std::max(100.0, c.velocity * 3.28084) / 2800.0);
}
double bulletShapeMass(const Cartridge& c) {
    auto p = bulletShape(c);
    if (p.size() < 2) return c.bulletMass;
    double v = 0;   // volume of revolution (mm^3); a cavity runs backwards along the axis and subtracts itself
    for (size_t i = 0; i + 1 < p.size(); i++) {
        double h = p[i + 1].x - p[i].x, r1 = p[i].y, r2 = p[i + 1].y;
        v += PI_ * h / 3 * (r1 * r1 + r1 * r2 + r2 * r2);
    }
    return std::max(0.05, v * 0.0109);   // jacketed lead, about 10.9 g/cm^3
}
double ballisticCoefficient(const Cartridge& c) {
    double d = c.bulletDia / 25.4, lb = c.bulletMass / 453.592;
    if (d <= 0) return 0;
    double sd = lb / (d * d);   // sectional density
    double i;                   // form factor against the G1 standard bullet: lower is sleeker
    double cal = c.noseLen / std::max(0.1, c.bulletDia);   // nose length in calibres
    const std::string& n = c.nose;
    if (n == "spitzer") i = std::clamp(1.15 - 0.22 * cal, 0.45, 1.0) * (1 + 0.6 * c.meplat);
    else if (n == "round" || n == "auto") i = 1.0;
    else if (n == "hollow") i = 1.1;
    else if (n == "flat") i = 1.2 + 0.4 * std::max(c.meplat, 0.55);
    else if (n == "wadcutter") i = 2.0;
    else if (n == "semiwad") i = 1.45;
    else if (n == "ball") i = 1.5;
    else {  // drawn: from how long and how pointed its front is
        auto p = bulletShape(c);
        double R = c.bulletDia / 2, start = c.oal, tipR = 0;
        for (auto& q : p) if (q.y < R * 0.98 && q.x > bulletBase(c) + 0.3) { start = std::min(start, q.x); }
        if (!p.empty()) tipR = p.back().y > 0 ? p.back().y : (p.size() >= 2 ? p[p.size() - 2].y : 0);
        double fin = (c.oal - start) / std::max(0.1, c.bulletDia);
        i = std::clamp(1.2 - 0.22 * fin + 0.8 * tipR / std::max(R, 0.01), 0.45, 2.2);
    }
    if (c.tailLen > 0.05 && n != "ball" && n != "custom") i *= 0.92;   // a boat tail
    return sd / i;
}

std::vector<V2> cartridgeOutline(const Cartridge& c, bool caseOnly) {
    // (x along the axis, radius) from the head to the bullet tip, then mirrored for the underside
    double rim = c.rimDia / 2, base = c.baseDia / 2, sh = c.shoulderDia / 2, neck = c.neckDia / 2, bul = c.bulletDia / 2;
    double sAt = std::min(c.shoulderAt, c.caseLen), ogive = std::max(1.0, std::min(c.noseLen, c.oal - c.caseLen));
    std::vector<V2> top = {{0, rim}, {c.rimThick, rim}};
    if (c.kind == "shotshell") {  // straight hull, crimped shut (a fired one has opened up)
        top.push_back({c.rimThick, base});
        double cr = std::min(3.0, c.caseLen * 0.08);
        top.push_back({c.caseLen - cr, base});
        if (caseOnly) { top.push_back({c.caseLen, base}); top.push_back({c.caseLen, base * 0.9}); }
        else top.push_back({c.caseLen, base * 0.62});
    } else {
    if (c.burnsAway()) top.push_back({c.rimThick, base});  // no rim, no groove: just the block (or the paper tube)
    else if (!c.rimmed) top.push_back({c.rimThick + 0.6, base * 0.86}), top.push_back({c.rimThick + 1.4, base});  // extractor groove
    else top.push_back({c.rimThick, base});
    top.push_back({sAt, sh});
    if (sAt < c.caseLen - 0.5) top.push_back({std::min(c.caseLen - 0.3, sAt + (sh - neck) * 1.6 + 0.3), neck});
    top.push_back({c.caseLen, caseOnly ? neck : std::max(neck, bul)});
    if (caseOnly) top.push_back({c.caseLen, neck * 0.82});  // the empty mouth
    auto shape = caseOnly ? std::vector<V2>{} : bulletShape(c);
    if (!shape.empty()) {  // the drawn shape, from where it leaves the case mouth (a ball can stand proud of a short case)
        double mouth = c.caseLen;
        bool started = false;
        for (size_t i = 0; i < shape.size(); i++) {
            if (shape[i].x <= mouth + 1e-6 && !started) continue;
            if (!started && i > 0) {  // where the outline crosses the mouth
                V2 a = shape[i - 1], b = shape[i];
                double t = b.x > a.x ? (mouth - a.x) / (b.x - a.x) : 0;
                top.push_back({mouth, a.y + (b.y - a.y) * std::clamp(t, 0.0, 1.0)});
            }
            started = true;
            top.push_back(shape[i]);
        }
        if (!started) top.push_back({c.oal, 0});
        // Real tips are never needle sharp, and a needle point would slide under a feed ramp instead of riding up it:
        // the outline that collides stops where the nose is down to about a quarter of the bullet's width.
        double minTip = bul * 0.28;
        for (size_t i = 1; i < top.size(); i++)
            if (top[i].x >= mouth && top[i].y < minTip && top[i - 1].y >= minTip) {
                V2 a = top[i - 1], b = top[i];
                double t = (a.y - minTip) / std::max(1e-9, a.y - b.y);
                double xc = a.x + (b.x - a.x) * t;
                bool cavity = false;   // a hollow point's mouth is a real flat front: keep it
                for (size_t k = i; k < top.size(); k++) if (top[k].x < top[k - 1].x - 1e-6) cavity = true;
                if (!cavity) { top.resize(i); top.push_back({xc, minTip}); top.push_back({std::max(xc, c.oal - 0.05), minTip * 0.6}); }
                break;
            }
    } else {
        double bodyEnd = std::max(c.caseLen, c.oal - ogive);
        if (!caseOnly) top.push_back({bodyEnd, bul});
        for (int k = 1; k <= 4 && !caseOnly; k++) {  // ogive
            double t = k / 4.0;
            top.push_back({bodyEnd + ogive * t, bul * std::sqrt(std::max(0.0, 1 - t * t * 0.92))});
        }
    }
    }  // (not a shotshell)
    std::vector<V2> out;
    for (auto& p : top) out.push_back({p.x, -p.y});
    for (int k = (int)top.size() - 1; k >= 0; k--)
        if (top[k].y > 1e-6) out.push_back({top[k].x, top[k].y});   // a point on the axis (a sharp tip) only once
    // and no zero-length edges anywhere
    std::vector<V2> clean;
    for (auto& p : out) if (clean.empty() || std::hypot(p.x - clean.back().x, p.y - clean.back().y) > 1e-4) clean.push_back(p);
    return clean;
}
// ---------------------------------------------------------------- how it's held
const char* holdName(int h) { return h == HOLD_HIGH ? "High ready" : h == HOLD_LOW ? "Low ready" : "Aim"; }
// (the high ready is saved as "hip" and the low ready as "lowered": their names before 0.8.18)
const char* holdKey(int h) { return h == HOLD_HIGH ? "hip" : h == HOLD_LOW ? "lowered" : "aim"; }
double defaultHandAngle(const std::string& which, const std::string& style) {
    if (which == "support") return style == "vertical" ? 95 : 0;    // fore-end: along the barrel, the hand under it
    if (which == "butt") return 90;                                 // the butt pad, upright
    return style == "wrist" ? 145 : 110;                            // pistol grip, raked back; a rifle's wrist
}
std::string heldWith(const Design& d) {
    return !d.pose.firing.on ? "" : d.pose.support.on ? "two hands" : "one hand";
}
V2 sightPointAtX(const SightDef& s, double x) {
    double dx = s.front.x - s.rear.x;
    if (std::fabs(dx) < 1) return {x, s.rear.y};
    return {x, s.rear.y + (s.front.y - s.rear.y) * (x - s.rear.x) / dx};
}
void autoSights(Design& d) {
    // the top of the gun over a stretch of x (not magazines, not see-through parts)
    auto topAt = [&](double xa, double xb) {
        double t = 1e9;
        for (auto& b : d.bodies) {
            if (b.magazine || b.opacity < 0.5) continue;
            for (auto& p : outlineOf(b)) if (p.x >= xa && p.x <= xb) t = std::min(t, p.y);
        }
        return t;
    };
    double x0 = 1e9, x1 = -1e9;
    for (auto& b : d.bodies) if (!b.magazine) for (auto& p : b.pts) { x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); }
    if (x0 > x1) { x0 = 0; x1 = 200; }
    const auto& br = d.breech;
    double xr = br.on && br.hasFace ? br.face.x : x0 + (x1 - x0) * 0.3;
    double xf = br.on && br.hasMuzzle ? br.muzzle.x - 8 : x1 - 8;
    if (xf - xr < 20) { xr = x0 + (x1 - x0) * 0.3; xf = x1 - 8; }
    double tr = topAt(xr - 15, xr + 15), tf = topAt(xf - 15, xf + 8);
    if (tr > 1e8) tr = topAt(x0, x1);
    if (tf > 1e8) tf = tr;
    if (tr > 1e8) tr = tf = 0;
    d.sights.on = true;
    d.sights.rear = {std::round(xr), std::round(tr - 4)};
    d.sights.front = {std::round(xf), std::round(tf - 4)};
}
// the aiming eye on the sight line (only its distance back is the hold's)
static void eyeOnSights(const Design& d, BodyHold& o) {
    if (!d.sights.on || !d.sights.eyeOn) return;
    o.eye = sightPointAtX(d.sights, o.eye.x);
    o.eyeZ = d.sights.z;
}
BodyHold holdOf(const Design& d, int h) {
    if (d.pose.hold[h].set) { BodyHold o = d.pose.hold[h]; if (h == HOLD_AIM) eyeOnSights(d, o); return o; }
    // the top of the gun (about where sights would be) and its rear
    double top = 1e9, x0 = 1e9, x1 = -1e9;
    for (auto& b : d.bodies) {
        if (b.magazine) continue;
        for (auto& p : b.pts) { top = std::min(top, p.y); x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); }
    }
    if (top > 1e8) { top = 0; x0 = 0; x1 = 200; }
    const Pose& P = d.pose;
    BodyHold o;
    double sight = top - 15;   // the eye just over the top line
    if (h == HOLD_HIGH) {
        // high ready: the muzzle tipped up 40 degrees, the firing hand in front of the chest, about 230 mm forward of
        // the eye and 330 mm below it once tipped (the eye placed in the gun's frame so the turn lands it there)
        V2 hand = P.firing.on ? P.firing.at : V2{P.butt.on ? P.butt.at.x + 200 : x0 + 100, top + 60};
        const double t = 40 * 3.14159265358979 / 180, fwd = 230, down = 330;
        double f = fwd * std::cos(t) - down * std::sin(t), dn = fwd * std::sin(t) + down * std::cos(t);   // (before the turn)
        o.eye = {hand.x - f, hand.y - dn}; o.eyeZ = -60;
        o.tilt = -40;
        if (P.butt.on) o.yaw = 25;
    } else {
        o.eye = {P.butt.on ? P.butt.at.x + 90 : P.firing.on ? P.firing.at.x - 440 : x0 - 450, sight};
        if (P.butt.on) o.yaw = 20;   // a shouldered gun: the body stands bladed, the support shoulder forward
        if (h == HOLD_LOW) o.tilt = 35;
        if (h == HOLD_AIM) eyeOnSights(d, o);
    }
    return o;
}
static const char* KIND_IDS[] = {"centerfire", "rimfire", "shotshell", "caseless", "paper", "recoilless", "rocket"};
const char* cartKinds() { return "Centrefire\0Rimfire\0Shotshell\0Caseless\0Paper (percussion cap)\0Recoilless\0Rocket\0"; }
const char* cartKindId(int i) { return KIND_IDS[std::clamp(i, 0, 6)]; }
int cartKindIndex(const std::string& id) { for (int i = 0; i < 7; i++) if (id == KIND_IDS[i]) return i; return 0; }
static const char* FILL_IDS[] = {"", "he", "frag", "heat"};
const char* fillNames() { return "Solid\0High explosive\0Fragmentation\0Shaped charge (anti-armour)\0"; }
const char* fillId(int i) { return FILL_IDS[std::clamp(i, 0, 3)]; }
int fillIndex(const std::string& id) { for (int i = 0; i < 4; i++) if (id == FILL_IDS[i]) return i; return 0; }
double propellantJ(const Cartridge& c) {
    // a gun turns about a third of its powder's energy into the projectile's; a recoilless round burns about two and a
    // half times as much for the same speed (most goes out the back); a rocket's kick charge is small
    double e = c.energy();
    if (c.kind == "recoilless") return e * 7.5;
    if (c.rocket()) return e * 2.0;
    return e * 3.0;
}
VentShot ventShot(const Cartridge& c, double venturi) {
    VentShot v;
    double p = c.payloadMass() / 1000.0 * c.velocity;   // the projectile's momentum
    double bore = std::max(0.1, c.rocket() ? std::max(c.baseDia, 0.1) : c.bulletDia);
    double r = venturi > 0 ? (venturi / bore) * (venturi / bore) : 0;   // the vent's area against the bore's
    if (c.kind == "recoilless") {
        // closed: all that gas goes forward with the shot (about the projectile's own momentum again) and it kicks hard;
        // a vent the bore's size lets the gas out the back fast enough to cancel the lot; bigger pushes the gun forward
        // and bleeds the pressure, so the projectile is slower
        double gas = 1.0;
        v.push = r <= 1 ? p * (1 + gas) * (1 - r) : -0.3 * p * std::min(1.0, r - 1);   // too big: a gentle shove forward
        v.velK = r <= 1 ? 1 + 0.08 * (1 - r) : std::max(0.45, 1 - 0.3 * (r - 1));
        v.vented = std::min(1.0, r);
    } else if (c.rocket()) {
        // open at the back the motor's blast goes straight out: barely a push; shut, it has nowhere to go but forward
        double open = std::min(1.0, r / 0.5);
        v.push = p * (2.5 * (1 - open) + 0.05 * open);
        v.velK = 1 + 0.3 * (1 - open);
        v.vented = open;
    } else if (c.kind == "caseless" || c.kind == "paper" || c.kind == "muzzle") {
        // nothing seals the breech but the shut action: a hole behind the charge lets the gas out, and the shot is weak
        double leak = std::min(1.0, r);
        v.push = c.impulse() * (1 - 0.7 * leak);
        v.velK = 1 - 0.8 * leak;
        v.vented = leak;
    } else {
        v.push = c.impulse();   // a case seals the breech: the vent does nothing
    }
    v.blastJ = propellantJ(c) * v.vented;
    return v;
}
Blast blastOf(const Cartridge& c) {
    Blast b;
    if (!c.explosive()) return b;
    double k = std::cbrt(c.fillGrams);   // (blast scales with the cube root of the charge)
    if (c.fill == "frag") { b.radius = 1.6 * k; b.damage = 45 * k; }
    else if (c.fill == "heat") { b.radius = 0.45 * k; b.damage = 70 * k; b.pierce = 0.9; }
    else { b.radius = 0.9 * k; b.damage = 60 * k; }
    return b;
}
double spentCaseMass(const Cartridge& c) {
    const double brass = 0.0085, plastic = 0.00095;  // g per mm^3
    if (c.burnsAway()) return 0;
    if (c.kind == "shotshell") {  // a thin brass head with a thick base wad, and a plastic hull
        double hl = std::clamp(c.headLen, 0.0, c.caseLen);
        double head = 3.14159 * c.baseDia * hl * 0.3 * brass + 3.14159 * c.headDia() * c.headDia() / 4 * 1.5 * brass;
        return head + 3.14159 * c.baseDia * c.caseLen * 0.6 * plastic + 1.0;  // + the base wad
    }
    double wall = 3.14159 * c.baseDia * c.caseLen * 0.35 * brass, head = 3.14159 * c.headDia() * c.headDia() / 4 * 3 * brass;
    if (c.kind == "rimfire") head *= 0.4;  // thin, folded head
    return wall + head;
}
double cartridgeMass(const Cartridge& c) {
    if (c.burnsAway()) {  // the block of propellant (or the powder in its paper, or down the bore)
        double r = c.baseDia / 2;
        return c.payloadMass() + 3.14159 * r * r * c.caseLen * (c.kind == "caseless" ? 0.0012 : 0.0009);
    }
    if (c.kind == "shotshell") return c.payloadMass() + spentCaseMass(c) + 2.0 /* wad and powder */;
    return c.payloadMass() + spentCaseMass(c);
}

const std::vector<Cartridge>& cartridgePresets() {
    static std::vector<Cartridge> v = [] {
        auto shaped = [](Cartridge c, const char* nose, double tail = 0) { c.nose = nose; c.tailLen = tail; return c; };
        auto kinded = [](Cartridge c, const char* kind) { c.kind = kind; return c; };
        auto heavy = [](Cartridge c, const char* fill, double grams) { c.fill = fill; c.fillGrams = grams; return c; };
        // 12 gauge, 2 3/4 inch: about 63.5 mm long once crimped, bore 18.5 mm
        auto shell = [](const char* n, unsigned col, double shotDia, int count, double vel, double slug = 0) {
            Cartridge c = mk(n, 63.5, 22.80, 1.50, 20.60, 20.60, 63.5, 20.60, 18.50, 63.5, 0, slug, vel, true);
            c.kind = "shotshell"; c.shotDia = shotDia; c.projectiles = count; c.hullColor = col; c.headLen = shotDia > 0 && shotDia < 4 ? 8 : 15;
            return c;
        };
        return std::vector<Cartridge>{
            shaped(mk("9x19mm", 19.15, 9.96, 1.27, 9.93, 9.65, 19.15, 9.65, 9.01, 29.69, 7.5, 7.45, 360, false), "round"),
            shaped(mk(".380 ACP", 17.30, 9.50, 1.10, 9.50, 9.50, 17.30, 9.50, 9.02, 25.00, 6.0, 6.15, 290, false), "round"),
            shaped(mk(".45 ACP", 22.80, 12.19, 1.24, 12.09, 12.01, 22.80, 12.01, 11.48, 32.40, 8.5, 14.90, 255, false), "round"),
            shaped(mk("5.56x45mm", 44.70, 9.60, 1.14, 9.58, 9.00, 36.50, 6.43, 5.70, 57.40, 14.0, 4.00, 940, false), "spitzer"),
            shaped(mk("7.62x39mm", 38.70, 11.35, 1.50, 11.35, 10.07, 30.50, 8.60, 7.92, 56.00, 14.0, 7.90, 730, false), "spitzer", 3.0),
            shaped(mk("7.62x54mmR", 53.72, 14.48, 1.60, 12.37, 11.61, 45.00, 8.53, 7.92, 77.16, 18.0, 9.60, 830, true), "spitzer", 3.0),
            kinded(shaped(mk(".41 Short", 11.70, 11.20, 1.00, 10.40, 10.40, 11.70, 10.40, 10.40, 23.40, 6.0, 8.40, 130, true), "round"), "rimfire"),
            kinded(shaped(mk(".22 LR", 15.57, 6.98, 1.04, 5.74, 5.74, 15.57, 5.74, 5.70, 25.40, 6.0, 2.59, 370, true), "round"), "rimfire"),
            shell("12 gauge 00 buck", 0xB0302AFF, 8.38, 9, 400),
            shell("12 gauge slug", 0x2F7A3AFF, 0, 1, 480, 28.35),
            shell("12 gauge birdshot", 0xC9A227FF, 2.41, 380, 370),
            shaped(mk(".38 Special", 29.30, 11.20, 1.40, 9.60, 9.60, 29.30, 9.60, 9.07, 39.40, 7.0, 10.20, 270, true), "round"),
            kinded(shaped(mk("6mm caseless", 26.0, 9.50, 0.0, 9.50, 9.50, 26.0, 9.50, 6.00, 36.0, 10.0, 5.0, 880, false), "spitzer"), "caseless"),
            // (0.10.2) a paper cartridge for a breech-loader: a linen-paper tube of powder with the bullet tied in front
            kinded(shaped(mk(".52 paper", 38.0, 13.60, 0.0, 13.60, 13.60, 38.0, 13.60, 13.40, 60.0, 11.0, 30.8, 370, false), "round"), "paper"),
            // (0.10.17) bigger weapons: cannon shells, a grenade, recoilless rounds and rockets (typical figures, rounded)
            heavy(shaped(mk(".50 BMG", 99.0, 20.40, 2.00, 20.40, 18.80, 77.0, 14.20, 12.95, 138.0, 30.0, 42.0, 890, false), "spitzer", 6.0), "", 0),
            heavy(shaped(mk("20x102mm HE", 102.0, 29.95, 2.00, 29.60, 27.30, 80.0, 21.80, 20.00, 168.0, 32.0, 100.0, 1030, false), "spitzer"), "he", 10),
            heavy(shaped(mk("30mm cannon HE", 165.0, 42.0, 2.5, 41.5, 37.0, 128.0, 31.5, 30.0, 290.0, 60.0, 390.0, 1080, false), "spitzer"), "he", 49),
            [&] { Cartridge c = heavy(shaped(mk("40mm grenade", 46.0, 43.0, 2.5, 41.5, 41.5, 46.0, 41.5, 40.0, 103.0, 24.0, 180.0, 76, true), "round"), "he", 32);
                  c.armAt = 15; c.bodyColor = 0x7A8A3AFF; return c; }(),
            [&] { Cartridge c = heavy(shaped(mk("75mm field gun HE", 350.0, 101.0, 4.0, 90.0, 90.0, 350.0, 78.0, 75.0, 670.0, 120.0, 6200.0, 500, true), "spitzer"), "he", 650);
                  c.bodyColor = 0x5D6340FF; return c; }(),
            [&] { Cartridge c = heavy(shaped(mk("37mm solid shot", 145.0, 50.0, 3.0, 46.0, 46.0, 145.0, 38.0, 37.0, 230.0, 40.0, 870.0, 880, true), "spitzer"), "", 0);
                  c.tracer = true; return c; }(),
            [&] { Cartridge c = heavy(shaped(mk("84mm recoilless HE", 170.0, 92.0, 0.0, 90.0, 90.0, 170.0, 86.0, 84.0, 450.0, 110.0, 3100.0, 240, false), "round"), "he", 520);
                  c.kind = "recoilless"; c.armAt = 20; c.bodyColor = 0x5D6340FF; return c; }(),
            [&] { Cartridge c = heavy(shaped(mk("57mm recoilless HEAT", 160.0, 64.0, 0.0, 62.0, 62.0, 160.0, 58.0, 57.0, 380.0, 90.0, 1250.0, 370, false), "spitzer"), "heat", 260);
                  c.kind = "recoilless"; c.armAt = 15; c.bodyColor = 0x2E3A2EFF; return c; }(),
            [&] { Cartridge c = heavy(shaped(mk("66mm rocket HEAT", 480.0, 66.0, 0.0, 66.0, 66.0, 480.0, 66.0, 66.0, 650.0, 130.0, 1000.0, 145, false), "spitzer"), "heat", 300);
                  c.kind = "rocket"; c.motorGrams = 110; c.motorBurn = 0.6; c.motorDelay = 0.05; c.fins = 6; c.armAt = 10; c.bodyColor = 0x4A5236FF; return c; }(),
            [&] { Cartridge c = heavy(shaped(mk("70mm rocket HE", 1060.0, 70.0, 0.0, 70.0, 70.0, 1060.0, 70.0, 70.0, 1400.0, 180.0, 10400.0, 45, false), "spitzer"), "he", 1050);
                  c.kind = "rocket"; c.motorGrams = 2700; c.motorBurn = 1.1; c.motorIsp = 190; c.fins = 4; c.finSpan = 180; c.armAt = 100; c.bodyColor = 0x6B6E4AFF; return c; }(),
            [&] { Cartridge c = heavy(shaped(mk("18mm hobby rocket", 70.0, 18.0, 0.0, 18.0, 18.0, 70.0, 18.0, 18.0, 150.0, 45.0, 40.0, 8, false), "spitzer"), "", 0);
                  c.kind = "rocket"; c.motorGrams = 12; c.motorBurn = 1.2; c.motorIsp = 80; c.fins = 3; c.finSpan = 60; c.finChord = 40; c.bodyColor = 0xE04030FF; return c; }(),
        };
    }();
    return v;
}
namespace {
const char* B64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
std::string b64enc(const std::string& in) {
    std::string out;
    int val = 0, bits = -6;
    for (unsigned char ch : in) {
        val = (val << 8) + ch; bits += 8;
        while (bits >= 0) { out.push_back(B64[(val >> bits) & 0x3F]); bits -= 6; }
    }
    if (bits > -6) out.push_back(B64[((val << 8) >> (bits + 8)) & 0x3F]);
    while (out.size() % 4) out.push_back('=');
    return out;
}
bool b64dec(const std::string& in, std::string& out) {
    out.clear();
    int val = 0, bits = -8;
    for (unsigned char ch : in) {
        if (ch == '=' ) break;
        if (std::isspace(ch)) continue;
        const char* p = std::strchr(B64, ch);
        if (!p || !ch) return false;
        val = (val << 6) + (int)(p - B64); bits += 6;
        if (bits >= 0) { out.push_back(char((val >> bits) & 0xFF)); bits -= 8; }
    }
    return !out.empty();
}
const char* CODE_PREFIX = "GS3D-CART1:";
}  // namespace
std::string cartridgeFileText(const Cartridge& c) {
    json j = cartToJson(c);
    j["gunsmithCartridge"] = 1;
    return j.dump(2);
}
std::string cartridgeShareCode(const Cartridge& c) { return std::string(CODE_PREFIX) + b64enc(cartToJson(c).dump()); }
bool cartridgeFromText(const std::string& text, Cartridge& out) {
    std::string t = text;
    while (!t.empty() && std::isspace((unsigned char)t.front())) t.erase(t.begin());
    while (!t.empty() && std::isspace((unsigned char)t.back())) t.pop_back();
    std::string body = t;
    size_t at = t.find(CODE_PREFIX);
    if (at != std::string::npos && !b64dec(t.substr(at + std::strlen(CODE_PREFIX)), body)) return false;
    json j = json::parse(body, nullptr, false);
    if (j.is_discarded() || !j.is_object() || !j.contains("caseLen") || !j.contains("bulletDia")) return false;
    out = cartFromJson(j);
    return true;
}

namespace {
std::string gCartsDir;   // "": the old cartridges.json list next to the program
std::vector<Cartridge> readCartList(const char* path) {
    std::vector<Cartridge> out;
    std::ifstream in(path);
    if (!in) return out;
    std::stringstream ss; ss << in.rdbuf();
    try {
        json j = json::parse(ss.str());
        if (j.is_array()) for (auto& c : j) out.push_back(cartFromJson(c));
    } catch (...) {}
    return out;
}
std::string cartFileName(const std::string& name) {
    std::string o;
    for (char ch : name) o += (std::strchr("<>:\"/\\|?*", ch) || (unsigned char)ch < 32) ? '-' : ch;
    while (!o.empty() && (o.back() == ' ' || o.back() == '.')) o.pop_back();
    return o.empty() ? "Cartridge" : o;
}
}  // namespace
void setUserCartridgesDir(const std::string& dir) {
    gCartsDir = dir;
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (fs::exists("cartridges.json", ec)) {   // the old list: each one into its own file, then the list is retired
        for (auto& c : readCartList("cartridges.json")) {
            fs::path p = fs::path(dir) / (cartFileName(c.name) + ".json");
            if (!fs::exists(p, ec)) std::ofstream(p) << cartridgeFileText(c);
        }
        fs::rename("cartridges.json", "cartridges.json.moved", ec);
    }
}
std::vector<Cartridge> loadUserCartridges() {
    if (gCartsDir.empty()) return readCartList("cartridges.json");
    namespace fs = std::filesystem;
    std::vector<Cartridge> out;
    std::error_code ec;
    for (auto& e : fs::directory_iterator(gCartsDir, ec)) {
        if (!e.is_regular_file(ec) || e.path().extension() != ".json") continue;
        std::ifstream in(e.path()); std::stringstream ss; ss << in.rdbuf();
        Cartridge c;
        if (cartridgeFromText(ss.str(), c)) out.push_back(c);
    }
    std::sort(out.begin(), out.end(), [](const Cartridge& a, const Cartridge& b) { return a.name < b.name; });
    return out;
}
bool saveUserCartridges(const std::vector<Cartridge>& list) {
    if (gCartsDir.empty()) {
        json j = json::array();
        for (auto& c : list) j.push_back(cartToJson(c));
        std::ofstream out("cartridges.json");
        if (!out) return false;
        out << j.dump(2);
        return true;
    }
    // each cartridge its own file; a cartridge file whose cartridge isn't in the list any more is removed
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::create_directories(gCartsDir, ec);
    bool ok = true;
    std::vector<std::string> keep;
    for (auto& c : list) {
        fs::path p = fs::path(gCartsDir) / (cartFileName(c.name) + ".json");
        std::ofstream f(p);
        if (!(f << cartridgeFileText(c))) ok = false;
        keep.push_back(p.filename().string());
    }
    for (auto& e : fs::directory_iterator(gCartsDir, ec)) {
        if (!e.is_regular_file(ec) || e.path().extension() != ".json") continue;
        if (std::find(keep.begin(), keep.end(), e.path().filename().string()) != keep.end()) continue;
        std::ifstream in(e.path()); std::stringstream ss; ss << in.rdbuf(); in.close();
        Cartridge c;
        if (cartridgeFromText(ss.str(), c)) fs::remove(e.path(), ec);
    }
    return ok;
}
// ---------------------------------------------------------------- barrels
bool barrelEnds(const BodyDef& b, V2& rear, V2& muzzle) {
    if (!b.barrel.on || b.pts.size() < 3) return false;
    carve::RoundAxis ax = carve::roundAxis(b);
    double u0 = 1e9, u1 = -1e9;
    for (auto& p : outlineOf(b)) { double u = (p.x - ax.o.x) * ax.dir.x + (p.y - ax.o.y) * ax.dir.y; u0 = std::min(u0, u); u1 = std::max(u1, u); }
    V2 a{ax.o.x + ax.dir.x * u0, ax.o.y + ax.dir.y * u0}, c{ax.o.x + ax.dir.x * u1, ax.o.y + ax.dir.y * u1};
    if (b.barrel.muzzleEnd > 0) { rear = a; muzzle = c; } else { rear = c; muzzle = a; }
    return true;
}
int barrelCount(const Design& d) { int n = 0; for (auto& b : d.bodies) if (b.barrel.on) n++; return n; }
void syncBarrels(Design& d) {
    std::vector<const BodyDef*> bs;
    for (auto& b : d.bodies) if (b.barrel.on) bs.push_back(&b);
    if (bs.empty()) return;
    BreechDef& br = d.breech;
    if (!br.on) { br = BreechDef(); br.on = true; br.physicalFeed = true; br.feedMode = "single"; }
    V2 rear, muz;
    // (0.10.2) a barrel loaded from the muzzle: its breech plug's face is the breech face, the plug is its own breech (it
    // never opens), and its load is worked out from the bore, the powder and the ball (core/muzzle.cpp)
    auto ends = [](const BodyDef& b, V2& r, V2& m) { if (b.barrel.muzzle()) muzzle::boreEnds(b, r, m); else barrelEnds(b, r, m); };
    auto cartOf = [](const BodyDef& b) { return b.barrel.muzzle() ? muzzle::loadOf(b) : b.barrel.cart; };
    ends(*bs[0], rear, muz);
    br.chamber = bs[0]->id; br.face = rear; br.hasFace = true; br.muzzle = muz; br.hasMuzzle = true;
    if (bs[0]->barrel.muzzle()) { br.breech = bs[0]->id; br.feedMode = "single"; br.physicalFeed = false; }
    else if (br.breech == bs[0]->id && !openBack(br)) { br.breech.clear(); br.physicalFeed = true; }   // (made back into a breech-loading barrel)
    br.cart = cartOf(*bs[0]); br.cartImpulse = true; applyCartridge(br);
    std::vector<ChamberDef> more;
    for (size_t k = 1; k < bs.size(); k++) {
        ChamberDef c;
        for (auto& o : br.more) if (o.chamber == bs[k]->id) c = o;   // keep what was set for it (its breech part, loaded)
        if (c.breech.empty()) c.breech = br.breech;
        if (bs[k]->barrel.muzzle()) c.breech = bs[k]->id;
        ends(*bs[k], rear, muz);
        c.chamber = bs[k]->id; c.face = rear; c.muzzle = muz; c.hasMuzzle = true;
        c.ownCart = true; c.cart = cartOf(*bs[k]);
        more.push_back(c);
    }
    br.more = more;
}
// ---- (0.10.14) barrel kinds, refitting, names from what parts do
const char* barrelKindName(int k) {
    static const char* n[] = {"Rifled, bored through", "Smoothbore, bored through", "Smoothbore musket", "Rifled musket"};
    return n[std::clamp(k, 0, 3)];
}
int barrelKindOf(const BarrelDef& b) {
    if (b.muzzle()) return b.rifled ? BK_RIFLED_MUSKET : BK_MUSKET;
    return b.rifled ? BK_RIFLED : BK_SMOOTH;
}
Cartridge barrelProfileCart(const BarrelDef& b) {
    Cartridge c = b.cart;
    if (b.muzzle()) { c.baseDia = c.rimDia = c.shoulderDia = b.bore + 4; c.bulletDia = b.bore; c.caseLen = 40; }   // (a thick breech end, like a musket's flats)
    return c;
}
static const double MUSKET_BORE = 17.53, RIFLED_MUSKET_BORE = 14.73;   // .69 (a smoothbore musket), .58 (a rifled musket)
static void barrelOutline(BodyDef& b, V2 rear, V2 muzzle, const Cartridge& cart) {   // thick over the chamber, slimmer beyond
    double dx = muzzle.x - rear.x, dy = muzzle.y - rear.y, L = std::hypot(dx, dy);
    if (L < 1e-6) return;
    V2 u{dx / L, dy / L}, n{-u.y, u.x};
    double rc = cart.headDia() / 2 + 4, rm = std::min(rc, std::max(cart.bulletDia / 2 + 3.5, rc * 0.55)), lc = cart.caseLen + 8;
    auto at = [&](double s, double r) { return V2{rear.x + u.x * s + n.x * r, rear.y + u.y * s + n.y * r}; };
    if (L > lc + 20) b.pts = {at(0, rc), at(lc, rc), at(lc + 15, rm), at(L, rm), at(L, -rm), at(lc + 15, -rm), at(lc, -rc), at(0, -rc)};
    else b.pts = {at(0, rc), at(L, rc), at(L, -rc), at(0, -rc)};
    b.rad.assign(b.pts.size(), 0.0); b.bulge.assign(b.pts.size(), 0.0);
    b.thick = 2 * rc;
}
std::string ownFinishColour(const std::string& t) {
    if (t == "builtin:stained_wood") return "#e14805";   // (tools/make_tintable.py: the originals' average, over the grey's)
    if (t == "builtin:blued_steel") return "#4b4f58";
    return "";
}
BodyDef makeBarrelPart(V2 rear, V2 muzzle, const Cartridge& cartIn, int kind) {
    BodyDef b;
    double dx = muzzle.x - rear.x, dy = muzzle.y - rear.y;
    double ang = std::atan2(dy, dx) * 180 / PI_;
    bool level = std::fabs(ang) < 3 || std::fabs(std::fabs(ang) - 180) < 3;
    if (level) { dy = 0; muzzle.y = rear.y; }
    b.layer = "ABC"; b.fixed = true; b.color = "#3f4654"; b.round = true; b.roundAxis = level ? 0 : 2;
    b.barrel.on = true; b.barrel.cart = cartIn; b.barrel.weighed = true;
    b.barrel.rifled = cartIn.kind != "shotshell";   // shot goes down a smooth bore; bullets, a rifled one
    if (kind == BK_RIFLED) b.barrel.rifled = true;
    if (kind == BK_SMOOTH) b.barrel.rifled = false;
    if (kind == BK_MUSKET || kind == BK_RIFLED_MUSKET) {
        b.barrel.kind = "muzzle";
        b.barrel.rifled = kind == BK_RIFLED_MUSKET;
        b.barrel.bore = b.barrel.rifled ? RIFLED_MUSKET_BORE : MUSKET_BORE;
        if (b.barrel.rifled) { b.barrel.shot = "minie"; b.barrel.twist = 72 * 25.4; b.barrel.grooves = 3; }   // (a Minie ball down a slow twist)
    }
    barrelOutline(b, rear, muzzle, barrelProfileCart(b.barrel));
    fixShape(b);
    carve::RoundAxis ax = carve::roundAxis(b);
    b.barrel.muzzleEnd = dx * ax.dir.x + dy * ax.dir.y >= 0 ? 1 : -1;
    return b;
}
bool refitBarrel(BodyDef& b, const BarrelDef& before) {
    if (!b.barrel.on || b.pts.size() < 3 || !b.mesh.v.empty()) return false;
    BodyDef old = b; old.barrel = before;
    V2 r, m;
    if (!barrelEnds(old, r, m)) return false;
    Cartridge oc = barrelProfileCart(before), nc = barrelProfileCart(b.barrel);
    {   // the outline the Barrel tool drew for the old one: drawn again for the new one
        BodyDef was = b; barrelOutline(was, r, m, oc);
        bool same = was.pts.size() == b.pts.size();
        for (size_t i = 0; same && i < b.pts.size(); i++) same = std::fabs(was.pts[i].x - b.pts[i].x) < 0.05 && std::fabs(was.pts[i].y - b.pts[i].y) < 0.05;
        for (size_t i = 0; same && i < b.rad.size(); i++) same = b.rad[i] < 0.01 && (i >= b.bulge.size() || std::fabs(b.bulge[i]) < 0.01);
        if (same) {
            if (std::fabs(oc.headDia() - nc.headDia()) < 1e-6 && std::fabs(oc.bulletDia - nc.bulletDia) < 1e-6 && std::fabs(oc.caseLen - nc.caseLen) < 1e-6) return false;
            barrelOutline(b, r, m, nc);
            return true;
        }
    }
    // a shape of the player's own: only thickened where the chamber or the bore would come through its wall
    carve::RoundAxis ax = carve::roundAxis(b);
    V2 u{m.x - r.x, m.y - r.y};
    double L = std::hypot(u.x, u.y);
    if (L < 1e-6) return false;
    u = {u.x / L, u.y / L};
    const double WALL = 1.2;
    bool ml = b.barrel.muzzle();
    double chamberR = std::max(nc.baseDia, nc.shoulderDia) / 2 + 0.2, boreR = (ml ? b.barrel.bore : nc.bulletDia) / 2, deep = ml ? 0 : nc.caseLen;
    bool moved = false;
    double most = 0;
    for (auto& p : b.pts) {
        double s = (p.x - r.x) * u.x + (p.y - r.y) * u.y;
        double v = ax.dir.x * (p.y - ax.o.y) - ax.dir.y * (p.x - ax.o.x);
        double need = (s < deep + 1 ? chamberR : boreR) + WALL;
        most = std::max(most, need);
        if (std::fabs(v) >= need || std::fabs(v) < 1e-6) continue;
        double k = (need - std::fabs(v)) * (v > 0 ? 1 : -1);
        p.x += -ax.dir.y * k; p.y += ax.dir.x * k;
        moved = true;
    }
    if (b.thick < 2 * most) { b.thick = 2 * most; moved = true; }
    return moved;
}
void setBarrelKind(BodyDef& b, int kind) {
    if (!b.barrel.on || barrelKindOf(b.barrel) == kind) return;
    BarrelDef before = b.barrel;
    auto& R = b.barrel;
    bool ml = kind == BK_MUSKET || kind == BK_RIFLED_MUSKET;
    if (ml && !R.muzzle()) {   // to a musket: the bore it had (a cartridge barrel's), or the usual for that kind of musket
        R.kind = "muzzle";
        R.bore = std::round(R.cart.bulletDia * 100) / 100;
        if (R.bore < 7) R.bore = kind == BK_RIFLED_MUSKET ? RIFLED_MUSKET_BORE : MUSKET_BORE;
    }
    if (!ml) R.kind.clear();
    R.rifled = kind == BK_RIFLED || kind == BK_RIFLED_MUSKET;
    if (kind == BK_RIFLED_MUSKET && R.shot == "ball" && !before.rifled) R.shot = "minie";
    if (kind == BK_MUSKET && R.shot == "minie") R.shot = "ball";
    refitBarrel(b, before);
}
bool defaultPartName(const std::string& n) {
    if (n.empty()) return true;
    if (n.rfind("Part ", 0) != 0 || n.size() < 6) return false;
    size_t i = 5;
    while (i < n.size() && std::isdigit((unsigned char)n[i])) i++;
    return i > 5 && (i == n.size() || n.compare(i, std::string::npos, " copy") == 0);
}
std::vector<std::string> cartsClosedBy(const Design& d, const std::string& part) {
    std::vector<std::string> out;
    if (!d.breech.on || part.empty()) return out;
    auto add = [&](const std::string& n) { if (std::find(out.begin(), out.end(), n) == out.end()) out.push_back(n); };
    auto nameOf = [&](const std::string& chamber, const Cartridge& c) {
        int i = d.bodyIndex(chamber);
        if (i >= 0 && d.bodies[i].barrel.muzzle()) return muzzle::caliberName(d.bodies[i].barrel.bore) + " ball";
        return c.name;
    };
    if (d.breech.breech == part) add(nameOf(d.breech.chamber, d.breech.cart));
    for (auto& c : d.breech.more) if (c.breech == part) add(nameOf(c.chamber, c.ownCart ? c.cart : d.breech.cart));
    return out;
}
std::string roleName(const Design& d, const BodyDef& b) {
    auto join = [](const std::vector<std::string>& v) { std::string s; for (auto& x : v) s += (s.empty() ? "" : ", ") + x; return s; };
    if (b.barrel.on) {
        int n = 0;
        for (auto& o : d.bodies) { if (&o == &b) break; if (o.barrel.on) n++; }
        std::string what = b.barrel.muzzle() ? muzzle::caliberName(b.barrel.bore) + (b.barrel.rifled ? " rifled musket" : " musket")
                                             : b.barrel.cart.name + (!b.barrel.rifled && b.barrel.cart.kind != "shotshell" ? ", smoothbore" : "");
        return (n ? "Barrel " + std::to_string(n + 1) : std::string("Barrel")) + " (" + what + ")";
    }
    if (b.magazine && d.breech.on)
        return std::string(b.magFixed ? "Built-in magazine" : "Magazine") + " (" + std::to_string(b.magCap) + " rounds, " + d.breech.cart.name + ")";
    std::vector<std::string> cs = cartsClosedBy(d, b.id);
    if (!cs.empty()) return std::string(b.fixed && !b.bolt ? "Breech block" : "Bolt") + " (" + join(cs) + ")";
    if (b.bolt) return "Bolt";
    return "";
}
void autoNameParts(Design& d) {
    std::set<std::string> taken;
    for (auto& b : d.bodies) if (!b.nameAuto && !defaultPartName(b.name)) taken.insert(b.name);
    for (size_t i = 0; i < d.bodies.size(); i++) {
        BodyDef& b = d.bodies[i];
        if (!b.nameAuto && !defaultPartName(b.name)) continue;
        std::string r = roleName(d, b);
        if (r.empty()) {   // it no longer does that job: back to a plain name
            if (b.nameAuto) { b.name = "Part " + std::to_string(i + 1); b.nameAuto = false; }
            continue;
        }
        std::string n = r;
        for (int k = 2; taken.count(n); k++) n = r + " " + std::to_string(k);
        taken.insert(n);
        b.name = n; b.nameAuto = true;
    }
}
void applyCartridge(BreechDef& b) {
    b.roundLen = b.cart.oal;
    b.roundDia = b.cart.headDia();
    if (b.cartImpulse) b.impulse = std::round(std::max(0.0, ventShot(b.cart, b.venturi).push) * 100) / 100;   // (a vent: what's left)
}

// ---------------------------------------------------------------- shapes
static bool inside(double x, double y, const std::vector<V2>& p) {
    bool c = false;
    for (size_t i = 0, j = p.size() - 1; i < p.size(); j = i++) {
        double xi = p[i].x, yi = p[i].y, xj = p[j].x, yj = p[j].y;
        if (((yi > y) != (yj > y)) && x < (xj - xi) * (y - yi) / (yj - yi) + xi) c = !c;
    }
    return c;
}
void fixShape(BodyDef& b) {
    b.rad.resize(b.pts.size(), 0.0);
    b.bulge.resize(b.pts.size(), 0.0);
}
std::vector<V2> outlineOf(const BodyDef& b) {
    const auto& P = b.pts;
    size_t n = P.size();
    if (n < 3) return P;
    bool any = false;
    for (size_t i = 0; i < n; i++) {
        if (i < b.rad.size() && b.rad[i] > 0.01) any = true;
        if (i < b.bulge.size() && std::fabs(b.bulge[i]) > 0.01) any = true;
    }
    if (!any) return P;
    struct Corner { V2 t1, t2, c; double r = 0; bool arc = false; };
    std::vector<Corner> C(n);
    for (size_t i = 0; i < n; i++) {
        V2 p = P[i], a = P[(i + n - 1) % n], q = P[(i + 1) % n];
        double r = i < b.rad.size() ? b.rad[i] : 0;
        C[i].t1 = C[i].t2 = p;
        if (r <= 0.01) continue;
        double la = std::hypot(a.x - p.x, a.y - p.y), lb = std::hypot(q.x - p.x, q.y - p.y);
        if (la < 1e-6 || lb < 1e-6) continue;
        V2 u1{(a.x - p.x) / la, (a.y - p.y) / la}, u2{(q.x - p.x) / lb, (q.y - p.y) / lb};
        double ang = std::acos(std::clamp(u1.x * u2.x + u1.y * u2.y, -1.0, 1.0)), half = ang / 2;
        if (half < 1e-3 || half > PI_ / 2 - 1e-3) continue;
        double t = r / std::tan(half), maxT = 0.48 * std::min(la, lb);
        if (t > maxT) { t = maxT; r = t * std::tan(half); }
        V2 bis{u1.x + u2.x, u1.y + u2.y};
        double bl = std::hypot(bis.x, bis.y);
        bis = {bis.x / bl, bis.y / bl};
        double d = r / std::sin(half);
        C[i] = {{p.x + u1.x * t, p.y + u1.y * t}, {p.x + u2.x * t, p.y + u2.y * t}, {p.x + bis.x * d, p.y + bis.y * d}, r, true};
    }
    std::vector<V2> out;
    for (size_t i = 0; i < n; i++) {
        const Corner& c = C[i];
        out.push_back(c.t1);
        if (c.arc) {
            double a0 = std::atan2(c.t1.y - c.c.y, c.t1.x - c.c.x), a1 = std::atan2(c.t2.y - c.c.y, c.t2.x - c.c.x);
            double da = std::remainder(a1 - a0, 2 * PI_);
            int m = std::max(2, (int)std::ceil(std::fabs(da) / (10 * PI_ / 180)));
            for (int k = 1; k <= m; k++) { double aa = a0 + da * k / m; out.push_back({c.c.x + c.r * std::cos(aa), c.c.y + c.r * std::sin(aa)}); }
        }
        // edge to the next corner, optionally bowed
        double s = i < b.bulge.size() ? b.bulge[i] : 0;
        if (std::fabs(s) > 0.01) {
            V2 st = c.t2, en = C[(i + 1) % n].t1;
            double ex = en.x - st.x, ey = en.y - st.y, len = std::hypot(ex, ey);
            if (len > 1e-6) {
                V2 nn{ey / len, -ex / len};
                V2 mid{(st.x + en.x) / 2, (st.y + en.y) / 2};
                if (inside(mid.x + nn.x * 0.01 * len, mid.y + nn.y * 0.01 * len, P)) nn = {-nn.x, -nn.y};  // make nn point outward
                double as = std::min(std::fabs(s), len * 0.5);
                double R = (len * len / 4 + as * as) / (2 * as), sg = s > 0 ? 1 : -1;
                double sweep = 2 * std::asin(std::min(1.0, len / (2 * R)));
                int m = std::max(4, (int)std::ceil(sweep / (8 * PI_ / 180)));
                for (int k = 1; k < m; k++) {
                    double tt = (double)k / m, x = (tt - 0.5) * len, y = std::sqrt(std::max(0.0, R * R - x * x)) - (R - as);
                    out.push_back({st.x + ex * tt + nn.x * y * sg, st.y + ey * tt + nn.y * y * sg});
                }
            }
        }
    }
    // drop near-duplicate points
    std::vector<V2> clean;
    for (auto& p : out)
        if (clean.empty() || std::hypot(p.x - clean.back().x, p.y - clean.back().y) > 0.05) clean.push_back(p);
    if (clean.size() > 3 && std::hypot(clean.front().x - clean.back().x, clean.front().y - clean.back().y) < 0.05) clean.pop_back();
    return clean.size() >= 3 ? clean : P;
}
V2 centroidOf(const BodyDef& b) {
    auto p = outlineOf(b);
    double a = 0, cx = 0, cy = 0;
    for (size_t i = 0, j = p.size() - 1; i < p.size(); j = i++) {
        double f = p[j].x * p[i].y - p[i].x * p[j].y;
        a += f; cx += (p[j].x + p[i].x) * f; cy += (p[j].y + p[i].y) * f;
    }
    if (std::fabs(a) < 1e-12) { V2 s; for (auto& q : p) { s.x += q.x; s.y += q.y; } return {s.x / p.size(), s.y / p.size()}; }
    a /= 2;
    return {cx / (6 * a), cy / (6 * a)};
}
std::vector<V2> circlePts(V2 c, double r, std::vector<double>* bulge) {
    if (bulge) bulge->assign(4, r * (1 - std::cos(PI_ / 4)));
    return {{c.x + r, c.y}, {c.x, c.y + r}, {c.x - r, c.y}, {c.x, c.y - r}};
}

// ---------------------------------------------------------------- knife, mirror, subdivide
namespace {
struct VR { V2 p; double rad = 0, bulge = 0; };  // a vertex with its corner radius and the curve of the edge after it
double distToBoundary(V2 q, const std::vector<VR>& P) {
    double best = 1e18;
    for (size_t i = 0; i < P.size(); i++) {
        V2 a = P[i].p, b = P[(i + 1) % P.size()].p;
        double dx = b.x - a.x, dy = b.y - a.y, l = dx * dx + dy * dy;
        double t = l > 0 ? std::clamp(((q.x - a.x) * dx + (q.y - a.y) * dy) / l, 0.0, 1.0) : 0;
        best = std::min(best, std::hypot(q.x - a.x - t * dx, q.y - a.y - t * dy));
    }
    return best;
}
void splitRec(const std::vector<VR>& P, V2 a, V2 c, int depth, std::vector<std::vector<VR>>& out) {
    size_t n = P.size();
    struct Hit { double t; size_t e; V2 p; };
    std::vector<Hit> hits;
    double sx = c.x - a.x, sy = c.y - a.y;
    for (size_t i = 0; i < n && depth < 10; i++) {
        V2 p = P[i].p, q = P[(i + 1) % n].p;
        double ex = q.x - p.x, ey = q.y - p.y, den = sx * ey - sy * ex;
        if (std::fabs(den) < 1e-12) continue;
        double t = ((p.x - a.x) * ey - (p.y - a.y) * ex) / den, u = ((p.x - a.x) * sy - (p.y - a.y) * sx) / den;
        if (t < -1e-9 || t > 1 + 1e-9 || u < -1e-9 || u >= 1 - 1e-9) continue;
        hits.push_back({t, i, {a.x + sx * t, a.y + sy * t}});
    }
    std::sort(hits.begin(), hits.end(), [](const Hit& x, const Hit& y) { return x.t < y.t; });
    std::vector<V2> poly;
    for (auto& v : P) poly.push_back(v.p);
    for (size_t k = 0; k + 1 < hits.size(); k++) {
        const Hit &h1 = hits[k], &h2 = hits[k + 1];
        if (h1.e == h2.e || std::hypot(h1.p.x - h2.p.x, h1.p.y - h2.p.y) < 0.05) continue;
        V2 mid{(h1.p.x + h2.p.x) / 2, (h1.p.y + h2.p.y) / 2};
        if (!inside(mid.x, mid.y, poly) || distToBoundary(mid, P) < 0.01) continue;
        // cut along the chord h1-h2: walk the outline both ways round
        auto piece = [&](const Hit& from, const Hit& to) {
            std::vector<VR> r;
            r.push_back({from.p, 0, 0});
            size_t i = (from.e + 1) % n;
            for (size_t guard = 0; guard < n; guard++) {
                VR v = P[i];
                if (i == to.e) v.bulge = 0;  // this edge is cut short
                r.push_back(v);
                if (i == to.e) break;
                i = (i + 1) % n;
            }
            r.push_back({to.p, 0, 0});
            std::vector<VR> clean;
            for (auto& v : r)
                if (clean.empty() || std::hypot(v.p.x - clean.back().p.x, v.p.y - clean.back().p.y) > 1e-3) clean.push_back(v);
            if (clean.size() > 2 && std::hypot(clean.front().p.x - clean.back().p.x, clean.front().p.y - clean.back().p.y) < 1e-3) clean.pop_back();
            return clean;
        };
        auto A1 = piece(h1, h2), A2 = piece(h2, h1);
        if (A1.size() >= 3 && A2.size() >= 3) {
            splitRec(A1, a, c, depth + 1, out);
            splitRec(A2, a, c, depth + 1, out);
            return;
        }
    }
    out.push_back(P);
}
}  // namespace

std::vector<BodyDef> splitBody(const BodyDef& b0, V2 a, V2 c) {
    BodyDef b = b0;
    fixShape(b);
    bool curved = false;
    for (double q : b.bulge) if (std::fabs(q) > 0.01) curved = true;
    if (curved) {  // bake curved edges into vertices first so the cut keeps their shape
        BodyDef flat = b;
        flat.pts = outlineOf(b);  // fillets and curves both become real vertices
        flat.rad.assign(flat.pts.size(), 0.0); flat.bulge.assign(flat.pts.size(), 0.0);
        b = flat;
    }
    std::vector<VR> P;
    for (size_t i = 0; i < b.pts.size(); i++) P.push_back({b.pts[i], b.rad[i], b.bulge[i]});
    std::vector<std::vector<VR>> pieces;
    splitRec(P, a, c, 0, pieces);
    std::vector<BodyDef> out;
    for (auto& pc : pieces) {
        BodyDef nb = b;
        nb.pts.clear(); nb.rad.clear(); nb.bulge.clear();
        for (auto& v : pc) {
            nb.pts.push_back({std::round(v.p.x * 100) / 100, std::round(v.p.y * 100) / 100});
            nb.rad.push_back(v.rad); nb.bulge.push_back(v.bulge);
        }
        nb.gen.on = false;
        out.push_back(nb);
    }
    return out;
}
double roundAxisAngle(const BodyDef& b) {
    carve::RoundAxis ax = carve::roundAxis(b);
    return std::atan2(ax.dir.y, ax.dir.x) * 180 / PI_;
}
// an axis angle as the plainest setting that gives it (level, upright, or turned)
static void setRoundAxisAngle(BodyDef& b, double deg) {
    double d = std::remainder(deg, 180.0);   // (an axis has no direction: -180..180 folds to -90..90)
    if (std::fabs(d) < 0.01) { b.roundAxis = 0; b.roundAxisDeg = 0; }
    else if (std::fabs(std::fabs(d) - 90) < 0.01) { b.roundAxis = 1; b.roundAxisDeg = 90; }
    else { b.roundAxis = 3; b.roundAxisDeg = d; }
}
void turnRoundAxis(BodyDef& b, double deg) {
    if (!b.round) return;
    setRoundAxisAngle(b, roundAxisAngle(b) + deg);
}
void mirrorBody(BodyDef& b, V2 a, V2 c) {
    fixShape(b);
    double dx = c.x - a.x, dy = c.y - a.y, l2 = dx * dx + dy * dy;
    if (l2 < 1e-12) return;
    if (b.round && b.roundAxis != 2) setRoundAxisAngle(b, 2 * std::atan2(dy, dx) * 180 / PI_ - roundAxisAngle(b));   // (its axis mirrored too)
    carve::mirrorCarves(b, a, c);
    auto refl = [&](V2 p) {
        double t = ((p.x - a.x) * dx + (p.y - a.y) * dy) / l2;
        V2 f{a.x + dx * t, a.y + dy * t};
        return V2{2 * f.x - p.x, 2 * f.y - p.y};
    };
    size_t n = b.pts.size();
    std::vector<V2> pts(n);
    std::vector<double> rad(n), bulge(n);
    for (size_t j = 0; j < n; j++) {  // reflect and reverse so the outline keeps its winding
        pts[j] = refl(b.pts[n - 1 - j]);
        rad[j] = b.rad[n - 1 - j];
        bulge[j] = b.bulge[(2 * n - 2 - j) % n];
    }
    if (depthShaped(b)) {   // the far face, and the depths, go with their corners
        V2 o0 = refl({0, 0});
        std::vector<V2> off(n); std::vector<double> zn(n), zf(n);
        for (size_t j = 0; j < n; j++) {
            V2 e = refl(b.depthOff[n - 1 - j]);
            off[j] = {e.x - o0.x, e.y - o0.y};
            zn[j] = b.depthZn[n - 1 - j]; zf[j] = b.depthZf[n - 1 - j];
        }
        b.depthOff = off; b.depthZn = zn; b.depthZf = zf;
    }
    for (auto& p : pts) { p.x = std::round(p.x * 100) / 100; p.y = std::round(p.y * 100) / 100; }
    b.pts = pts; b.rad = rad; b.bulge = bulge;
    if (!b.depthRef.empty()) b.depthRef = b.pts;
    if (meshShaped(b)) {   // a free 3D mesh: every corner reflected, every face turned round
        for (auto& v : b.mesh.v) { V2 q = refl({v.x, v.y}); v.x = q.x; v.y = q.y; }
        for (auto& f : b.mesh.f) std::reverse(f.begin(), f.end());
        b.meshRef = b.pts; b.meshRefZ = b.z; b.meshRefThick = b.thick;
    }
    if (b.ctrl != "none") {
        b.ctrlPt = refl(b.ctrlPt);
        V2 d0{std::cos(b.ctrlDir * PI_ / 180), std::sin(b.ctrlDir * PI_ / 180)}, o = refl({0, 0}), e = refl(d0);
        b.ctrlDir = std::atan2(e.y - o.y, e.x - o.x) * 180 / PI_;
    }
    b.gen.on = false;
}
void flipBody(BodyDef& b, bool horizontal) {
    V2 c = centroidOf(b);
    if (horizontal) mirrorBody(b, c, {c.x, c.y + 1});
    else mirrorBody(b, c, {c.x + 1, c.y});
}
int splitEdge(BodyDef& b, int e) {
    fixShape(b);
    int n = (int)b.pts.size();
    if (n < 2 || e < 0 || e >= n || n >= MAX_CORNERS) return -1;
    V2 p = b.pts[e], q = b.pts[(e + 1) % n];
    double ex = q.x - p.x, ey = q.y - p.y, len = std::hypot(ex, ey);
    V2 mid{(p.x + q.x) / 2, (p.y + q.y) / 2};
    double s = b.bulge[e], s2 = 0;
    if (std::fabs(s) > 0.01 && len > 1e-6) {  // a bowed edge: the new corner goes on the curve, and each half keeps the same arc
        V2 nn{ey / len, -ex / len};
        if (inside(mid.x + nn.x * 0.01 * len, mid.y + nn.y * 0.01 * len, b.pts)) nn = {-nn.x, -nn.y};  // outward, as outlineOf does
        double as = std::min(std::fabs(s), len * 0.5), c = len / 2;
        double R = (c * c + as * as) / (2 * as), c2 = std::sqrt(c * c + as * as) / 2;
        s2 = (R - std::sqrt(std::max(0.0, R * R - c2 * c2))) * (s > 0 ? 1 : -1);
        mid = {mid.x + nn.x * as * (s > 0 ? 1 : -1), mid.y + nn.y * as * (s > 0 ? 1 : -1)};
    }
    mid = {std::round(mid.x * 100) / 100, std::round(mid.y * 100) / 100};
    b.pts.insert(b.pts.begin() + e + 1, mid);
    b.rad.insert(b.rad.begin() + e + 1, 0.0);
    b.bulge[e] = s2;
    b.bulge.insert(b.bulge.begin() + e + 1, s2);
    return e + 1;
}
void simplifyBody(BodyDef& b, int maxCorners) {
    fixShape(b);
    while ((int)b.pts.size() > std::max(3, maxCorners)) {
        int n = (int)b.pts.size(), best = 0;
        double ba = 1e300;
        for (int i = 0; i < n; i++) {  // the corner whose triangle with its neighbours is smallest
            V2 a = b.pts[(i + n - 1) % n], p = b.pts[i], c = b.pts[(i + 1) % n];
            double ar = std::fabs((p.x - a.x) * (c.y - a.y) - (p.y - a.y) * (c.x - a.x)) + b.rad[i] * b.rad[i];
            if (ar < ba) { ba = ar; best = i; }
        }
        int prev = (best + n - 1) % n;
        b.bulge[prev] = (b.bulge[prev] + b.bulge[best]) / 2;
        b.pts.erase(b.pts.begin() + best); b.rad.erase(b.rad.begin() + best); b.bulge.erase(b.bulge.begin() + best);
    }
}
int subdivideBody(BodyDef& b) {
    fixShape(b);
    int n = (int)b.pts.size(), room = std::max(0, MAX_CORNERS - n);
    std::vector<int> order(n);
    for (int i = 0; i < n; i++) order[i] = i;
    auto len = [&](int i) { V2 p = b.pts[i], q = b.pts[(i + 1) % n]; return std::hypot(q.x - p.x, q.y - p.y); };
    std::stable_sort(order.begin(), order.end(), [&](int x, int y) { return len(x) > len(y); });
    order.resize(std::min(n, room));                 // the longest edges, if they can't all be split
    std::sort(order.rbegin(), order.rend());         // from the end, so earlier indices stay put
    int made = 0;
    for (int e : order) if (splitEdge(b, e) >= 0) made++;
    return made;
}

// ---------------------------------------------------------------- magazine maker
V2 magCentre(const MagGen& g, double s, double* phiDeg) {
    V2 p = g.top;
    int N = 40;
    double H = g.H > 1 ? g.H : 1, du = s / N;
    double phi = g.angle;
    for (int k = 0; k < N; k++) {
        double u = (k + 0.5) * du;
        phi = g.angle + g.curve * (u / H);
        p.x += std::sin(phi * PI_ / 180) * du;
        p.y += std::cos(phi * PI_ / 180) * du;
    }
    if (phiDeg) *phiDeg = g.angle + g.curve * (s / H);
    return p;
}
std::vector<V2> autoRoundPath(const BodyDef& b, const Cartridge& c) {
    double dia = c.headDia() * 1.02;
    const MagGen& g = b.gen;
    if (g.on && g.side == 0) {   // down the fitted magazine's middle, from the top round to the last
        double s0 = 3 + dia / 2, s1 = std::max(s0 + dia, g.H - 17);
        int n = std::fabs(g.curve) > 3 ? 6 : 1;
        std::vector<V2> p;
        for (int k = 0; k <= n; k++) {
            V2 q = magCentre(g, s0 + (s1 - s0) * k / n, nullptr);
            p.push_back({std::round(q.x * 100) / 100, std::round(q.y * 100) / 100});
        }
        return p;
    }
    if (g.on) return {};   // (across the gun: not in the side view)
    // a magazine you drew: the top round just under its top, the rest below it
    auto o = outlineOf(b);
    double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
    for (auto& p : b.pts) { x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); y0 = std::min(y0, p.y); y1 = std::max(y1, p.y); }
    if (x0 > x1) return {};
    V2 top{(x0 + x1) / 2, y0 + 1.5 + c.headDia() / 2};
    return {top, {top.x, std::max(top.y + dia, y1 - 2)}};
}
void freezeMagazine(BodyDef& b, const Cartridge& c) {
    if (!b.gen.on || b.gen.byHand) return;
    if (b.roundPath.size() < 2) { auto p = autoRoundPath(b, c); if (p.size() >= 2) b.roundPath = p; }
    b.gen.byHand = true;
}
void generateMagazine(Design& D, int bi) {
    if (bi < 0 || bi >= (int)D.bodies.size()) return;
    BodyDef& b = D.bodies[bi];
    MagGen& g = b.gen;
    const Cartridge& c = D.breech.cart;
    if (g.on && g.byHand) { b.magCap = std::clamp(b.magCap, 1, 250); g.pts0 = b.pts; return; }   // shaped by hand: left as it is
    int wi = -1;
    for (size_t i = 0; i < D.joints.size(); i++) if (D.joints[i].type == "magwell" && D.joints[i].a == b.id) wi = (int)i;
    const bool wasOn = g.on;
    if (!g.on) {  // first time: keep the top of the existing part where it is
        auto o = outlineOf(b);
        double x0 = 1e9, x1 = -1e9, y0 = 1e9;
        for (auto& p : o) { x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); y0 = std::min(y0, p.y); }
        g.top = {(x0 + x1) / 2, y0};
        g.on = true;
    }
    if (wi >= 0 && D.joints[wi].path.size() >= 2) {  // it follows the well's tilt, but never turns itself over: which way
        auto& j = D.joints[wi];                        // up it goes is set by the Well angle (a top magazine: 180)
        double pa = std::atan2(j.path.back().x - j.path.front().x, j.path.back().y - j.path.front().y) * 180 / PI_;
        if (!wasOn || std::fabs(std::remainder(pa - g.angle, 360.0)) <= 90) g.angle = pa;
    }
    b.magCap = std::clamp(b.magCap, 1, 250);
    double dia = c.headDia() * 1.02;
    double pitch = g.stack == 2 ? dia * 0.56 : dia * 0.98;
    double stackH = g.stack == 2 ? b.magCap * pitch + dia * 0.5 : b.magCap * pitch;
    g.H = std::max(10.0, 3 + stackH + 12 + 5 + g.extraH);  // lips, rounds, follower and spring, floorplate
    g.W = std::max(c.oal * 0.5, c.oal + 2 * g.wall + 3 + g.extraW);
    if (g.side != 0) {   // across the gun: the side view sees only its mouth, a box round the top round
        double yc = g.top.y + 3 + dia / 2, half = dia * (g.stack == 2 ? 0.9 : 0.55) + g.wall;
        double x0 = g.top.x - g.W / 2, x1 = g.top.x + g.W / 2;
        b.pts = {{x0, yc - half}, {x1, yc - half}, {x1, yc + half}, {x0, yc + half}};
        for (auto& q : b.pts) { q.x = std::round(q.x * 100) / 100; q.y = std::round(q.y * 100) / 100; }
        b.rad.assign(4, 1.0);
        b.bulge.assign(4, 0.0);
        b.mass = std::round(45 + 0.35 * g.H);
        b.thick = std::round(g.H);
        b.z = (g.side > 0 ? 1 : -1) * (dia / 2 + 0.5 + b.thick / 2);   // its mouth right beside the top round
        b.magazine = true;
        b.ghost = true;
        g.pts0 = b.pts;
        if (b.magFixed) {
            if (wi >= 0) D.joints.erase(D.joints.begin() + wi);
            return;
        }
        // the well holds it in the side view; it slides in and out across the gun (the simulation does that part)
        V2 p{g.top.x, g.top.y + 10};
        if (wi < 0) {
            JointDef j; j.type = "magwell"; j.a = b.id; j.b = "world";
            for (int i = (int)D.bodies.size() - 1; i >= 0; i--)
                if (D.bodies[i].fixed && inside(g.top.x, g.top.y + 2, outlineOf(D.bodies[i]))) { j.b = D.bodies[i].id; break; }
            if (j.b == "world") for (auto& o : D.bodies) if (o.fixed) { j.b = o.id; break; }
            D.joints.push_back(j);
            wi = (int)D.joints.size() - 1;
        }
        auto& j = D.joints[wi];
        j.p = p;
        j.path = {p, {p.x, p.y + 1}};
        j.pathAng = {0.0, 0.0};
        return;
    }
    int N = std::max(4, (int)std::ceil(std::fabs(g.curve) / 6) + 4);
    std::vector<V2> rear, front;
    for (int k = 0; k <= N; k++) {
        double s = g.H * k / N, phi;
        V2 m = magCentre(g, s, &phi);
        V2 nrm{std::cos(phi * PI_ / 180), -std::sin(phi * PI_ / 180)};  // points forward
        rear.push_back({m.x - nrm.x * g.W / 2, m.y - nrm.y * g.W / 2});
        front.push_back({m.x + nrm.x * g.W / 2, m.y + nrm.y * g.W / 2});
    }
    b.pts.clear();
    for (auto& p : rear) b.pts.push_back(p);
    for (int k = N; k >= 0; k--) b.pts.push_back(front[k]);
    for (auto& p : b.pts) { p.x = std::round(p.x * 100) / 100; p.y = std::round(p.y * 100) / 100; }
    b.rad.assign(b.pts.size(), 0.0);
    b.bulge.assign(b.pts.size(), 0.0);
    b.rad[N] = 2.5; b.rad[N + 1] = 2.5;  // rounded floorplate corners
    b.mass = std::round(45 + 0.35 * g.H);
    b.thick = std::round(std::max(12.0, c.headDia() * (g.stack == 2 ? 1.75 : 1.15) + 2));
    b.magazine = true;
    b.ghost = true;
    g.pts0 = b.pts;
    if (b.magFixed) {   // built in: no well to slide along
        if (wi >= 0) D.joints.erase(D.joints.begin() + wi);
        return;
    }
    // the well: straight, along the top of the magazine, long enough for it to drop clear
    double a = g.angle * PI_ / 180;
    V2 d0{std::sin(a), std::cos(a)};
    V2 p{g.top.x + d0.x * 10, g.top.y + d0.y * 10};
    double travel = g.H + 6;
    if (wi < 0) {
        JointDef j; j.type = "magwell"; j.a = b.id; j.b = "world";
        for (int i = (int)D.bodies.size() - 1; i >= 0; i--)
            if (D.bodies[i].fixed && inside(g.top.x, g.top.y + 2, outlineOf(D.bodies[i]))) { j.b = D.bodies[i].id; break; }
        if (j.b == "world") for (auto& o : D.bodies) if (o.fixed) { j.b = o.id; break; }
        D.joints.push_back(j);
        wi = (int)D.joints.size() - 1;
    }
    auto& j = D.joints[wi];
    if (j.path.size() > 2) {   // a shaped insertion path (bends, rock-in): keep its shape, moved to the new seat
        double dx = p.x - j.path.front().x, dy = p.y - j.path.front().y;
        for (auto& q : j.path) { q.x += dx; q.y += dy; }
        j.p = p;
        return;
    }
    j.p = p;
    j.path = {p, {p.x + d0.x * travel, p.y + d0.y * travel}};
    if (j.pathAng.size() != 2) j.pathAng.resize(2, 0.0);   // (a tilt at the mouth is kept)
}


int magSideOf(const BodyDef& b) {
    if (!b.magazine) return 0;
    if (b.sideways) return b.sideways > 0 ? 1 : -1;
    if (b.gen.on && b.gen.side) return b.gen.side > 0 ? 1 : -1;
    return 0;
}
static double areaOf(const std::vector<V2>& p) {
    double a = 0;
    for (size_t i = 0; i < p.size(); i++) { const V2& u = p[i]; const V2& v = p[(i + 1) % p.size()]; a += u.x * v.y - v.x * u.y; }
    return a / 2;
}
void sideMagsForSim(Design& D) {
    const Cartridge& c = D.breech.cart;
    for (int i = 0; i < (int)D.bodies.size(); i++) {
        BodyDef& b = D.bodies[i];
        if (!b.magazine || !b.sideways) continue;
        V2 mid, f;
        if (!magMouth(D, b, mid, f)) continue;
        const int side = b.sideways > 0 ? 1 : -1;
        const double dia = c.headDia() * 1.02;
        // as drawn: how far along the bore it spans, and how far from the top round's line it reaches (that's how
        // far it sticks out once swung)
        V2 n{-f.y, f.x};
        double p0 = 1e9, p1 = -1e9, reach = 0;
        auto outline = outlineOf(b);
        for (auto& q : outline) {
            double s = (q.x - mid.x) * f.x + (q.y - mid.y) * f.y, t = (q.x - mid.x) * n.x + (q.y - mid.y) * n.y;
            p0 = std::min(p0, s); p1 = std::max(p1, s); reach = std::max(reach, std::fabs(t));
        }
        if (p1 - p0 < c.oal * 0.5) { p0 = -c.oal / 2 - 2; p1 = c.oal / 2 + 2; }
        if (b.mass <= 0) b.mass = std::max(1.0, std::fabs(areaOf(outline)) * std::max(1.0, b.thick) * densityOf(b) * 1000);   // (its weight as drawn)
        const int stack = magStackOf(b);
        const double half = dia * (stack == 2 ? 0.9 : 0.55) + 1.2;
        // only its mouth in the side view: a box round the top round
        b.pts = {{mid.x + f.x * p0 - n.x * half, mid.y + f.y * p0 - n.y * half}, {mid.x + f.x * p1 - n.x * half, mid.y + f.y * p1 - n.y * half},
                 {mid.x + f.x * p1 + n.x * half, mid.y + f.y * p1 + n.y * half}, {mid.x + f.x * p0 + n.x * half, mid.y + f.y * p0 + n.y * half}};
        if (areaOf(b.pts) < 0) std::reverse(b.pts.begin(), b.pts.end());
        b.rad.assign(4, 0.0); b.bulge.assign(4, 0.0);
        b.carves.clear(); b.mesh = MeshDef(); b.depthOff.clear(); b.depthZn.clear(); b.depthZf.clear(); b.hollow.on = false;
        b.round = false; b.tiltX = b.tiltY = 0;
        b.thick = std::max(10.0, reach - dia / 2 - 0.5);
        b.z = side * (dia / 2 + 0.5 + b.thick / 2);
        b.roundPath.clear(); b.roundSet = b.feedSet = false;
        b.gen.on = true; b.gen.byHand = false; b.gen.side = side; b.gen.stack = stack;
        b.gen.top = {mid.x, mid.y - 3 - dia / 2 + b.lipHeight};   // (where the side magazine's lips put the top round's middle)
        b.ghost = true;
        b.sideways = 0;
        for (size_t k = 0; k < D.joints.size(); k++) {
            JointDef& j = D.joints[k];
            if (j.type != "magwell" || j.a != b.id) continue;
            if (b.magFixed) { D.joints.erase(D.joints.begin() + k); break; }
            V2 p{b.gen.top.x, b.gen.top.y + 10};   // the well holds it at the mouth; it slides out across the gun
            j.p = p; j.path = {p, {p.x, p.y + 1}}; j.pathAng = {0.0, 0.0};
            break;
        }
    }
}

// ---------------------------------------------------------------- welding: parts that are one piece
std::vector<int> weldedWith(const Design& d, int i) {
    std::vector<int> out;
    if (i < 0 || i >= (int)d.bodies.size()) return out;
    if (d.bodies[i].weld.empty()) return {i};
    for (int k = 0; k < (int)d.bodies.size(); k++) if (d.bodies[k].weld == d.bodies[i].weld) out.push_back(k);
    return out;
}
namespace {
bool mpInPoly(const std::vector<V2>& p, V2 q) {
    bool in = false;
    for (size_t a = 0, b = p.size() - 1; a < p.size(); b = a++)
        if ((p[a].y > q.y) != (p[b].y > q.y) && q.x < (p[b].x - p[a].x) * (q.y - p[a].y) / (p[b].y - p[a].y) + p[a].x) in = !in;
    return in;
}
double mpSegDist(V2 q, V2 a, V2 b) {
    double dx = b.x - a.x, dy = b.y - a.y, l2 = dx * dx + dy * dy;
    double t = l2 > 1e-12 ? std::clamp(((q.x - a.x) * dx + (q.y - a.y) * dy) / l2, 0.0, 1.0) : 0;
    return std::hypot(q.x - a.x - dx * t, q.y - a.y - dy * t);
}
double mpEdgeDist(const std::vector<V2>& p, V2 q) {
    double m = 1e18;
    for (size_t a = 0, b = p.size() - 1; a < p.size(); b = a++) m = std::min(m, mpSegDist(q, p[b], p[a]));
    return m;
}
}

std::vector<std::string> addMechanism(Design& d, const std::string& kind, V2 at) {
    std::vector<std::string> made;
    auto uid = [&](const std::string& base) {
        for (int n = 1;; n++) { std::string id = base + std::to_string(n); if (d.bodyIndex(id) < 0) return id; }
    };
    std::string frame = "world";
    for (int i = (int)d.bodies.size() - 1; i >= 0; i--) if (d.bodies[i].fixed && mpInPoly(outlineOf(d.bodies[i]), at)) { frame = d.bodies[i].id; break; }
    if (frame == "world") for (auto& b : d.bodies) if (b.fixed) { frame = b.id; break; }
    auto part = [&](const std::string& name, std::vector<V2> pts, const char* color, double thick = 6) {
        BodyDef b;
        b.id = uid("mech"); b.name = name; b.pts = pts; b.color = color; b.thick = thick; b.layer = "none";
        b.rad.assign(pts.size(), 0.0); b.bulge.assign(pts.size(), 0.0);
        d.bodies.push_back(b); made.push_back(b.id);
        return b.id;
    };
    auto bar = [&](V2 a, V2 b, double w) {   // a bar from a to b, w wide, its ends past the pins by half its width
        double dx = b.x - a.x, dy = b.y - a.y, l = std::hypot(dx, dy);
        if (l < 1e-9) { dx = 1; dy = 0; l = 1; }
        double ux = dx / l, uy = dy / l, nx = -uy * w / 2, ny = ux * w / 2, e = w / 2;
        V2 a2{a.x - ux * e, a.y - uy * e}, b2{b.x + ux * e, b.y + uy * e};
        return std::vector<V2>{{a2.x + nx, a2.y + ny}, {b2.x + nx, b2.y + ny}, {b2.x - nx, b2.y - ny}, {a2.x - nx, a2.y - ny}};
    };
    auto box = [&](V2 c, double w, double h) { return std::vector<V2>{{c.x - w / 2, c.y - h / 2}, {c.x + w / 2, c.y - h / 2}, {c.x + w / 2, c.y + h / 2}, {c.x - w / 2, c.y + h / 2}}; };
    auto pin = [&](const std::string& a, const std::string& b, V2 p) { JointDef j; j.type = "pin"; j.a = a; j.b = b; j.p = p; d.joints.push_back(j); };
    auto track = [&](const std::string& rider, const std::string& holder, V2 p, V2 to) { JointDef j; j.type = "track"; j.a = rider; j.b = holder; j.p = p; j.path = {p, to}; j.lockRot = true; d.joints.push_back(j); };
    auto spring = [&](const std::string& a, const std::string& b, V2 pa, V2 pb, double rest, double k) {
        JointDef j; j.type = "spring"; j.a = a; j.b = b; j.pa = pa; j.pb = pb; j.rest = rest; j.k = k; j.kind = "coil"; j.coilDia = 5; j.wire = 0.7; j.turns = 6;
        d.joints.push_back(j);
    };
    if (kind == "toggle") {
        V2 p0{at.x - 35, at.y}, p1{at.x, at.y - 3}, p2{at.x + 35, at.y};
        std::string l1 = part("Toggle link (rear)", bar(p0, p1, 9), "#6b7280");
        std::string l2 = part("Toggle link (front)", bar(p1, p2, 9), "#7b8594");
        V2 bc{p2.x + 16, p2.y};
        std::string bolt = part("Toggle bolt", box(bc, 32, 16), "#4b5563", 10);
        pin(l1, frame, p0); pin(l1, l2, p1); pin(l2, bolt, p2);
        track(bolt, frame, bc, {bc.x - 30, bc.y});
        // a coil from under the bolt's back to the frame behind the rear pin, a little squeezed: it pushes the bolt home
        V2 sa{bc.x - 16, bc.y + 6}, sb{p0.x - 10, bc.y + 6};
        spring(bolt, frame, sa, sb, std::fabs(sa.x - sb.x) + 8, 0.6);
    } else if (kind == "lever") {
        std::string lv = part("Lever", bar({at.x - 35, at.y}, {at.x + 35, at.y}, 8), "#6b7280");
        pin(lv, frame, at);
        // under its front end, at its drawn length: the lever rests level, and pressing that end down squeezes it
        spring(lv, frame, {at.x + 28, at.y + 4}, {at.x + 28, at.y + 20}, 16, 0.4);
    } else if (kind == "cam") {
        V2 sc = at;   // the slide, with a slot running back and up; the follower rides in it and in an upright slot in the frame
        std::string sl = part("Cam slide", box(sc, 56, 14), "#4b5563", 10);
        V2 fp{sc.x + 14, sc.y - 2};
        std::string fo = part("Cam follower", box({fp.x, fp.y - 10}, 10, 20), "#7b8594", 8);
        track(sl, frame, sc, {sc.x - 30, sc.y});
        track(fo, sl, fp, {fp.x + 30, fp.y - 12});   // (the slot in the slide: as it goes back, the follower climbs it)
        track(fo, frame, fp, {fp.x, fp.y - 12});     // (straight up in the frame)
        spring(sl, frame, {sc.x - 28, sc.y}, {sc.x - 46, sc.y}, 22, 0.5);
    }
    return made;
}

std::vector<MechProblem> mechanismProblems(const Design& d) {
    std::vector<MechProblem> out;
    if (d.energy.on) return out;   // (an energy weapon's parts are all held still)
    const int n = (int)d.bodies.size();
    // pieces: each part's welded piece, named by its first part
    std::vector<int> piece(n, -1);
    for (int i = 0; i < n; i++) if (piece[i] < 0) for (int k : weldedWith(d, i)) piece[k] = i;
    for (bool again = true; again;) {   // (weld joints join pieces too, as in older blueprints)
        again = false;
        for (auto& j : d.joints) {
            if (j.type != "weld") continue;
            int a = d.bodyIndex(j.a), b = d.bodyIndex(j.b);
            if (a < 0 || b < 0 || piece[a] == piece[b]) continue;
            int from = std::max(piece[a], piece[b]), to = std::min(piece[a], piece[b]);
            for (int i = 0; i < n; i++) if (piece[i] == from) piece[i] = to;
            again = true;
        }
    }
    auto pieceOf = [&](const std::string& id) { int k = d.bodyIndex(id); return k >= 0 ? piece[k] : -1; };   // -1: the ground
    auto fixedPiece = [&](int p) { if (p < 0) return true; for (int i = 0; i < n; i++) if (piece[i] == p && d.bodies[i].fixed) return true; return false; };
    auto name = [&](int i) { return d.bodies[i].name.empty() ? d.bodies[i].id : d.bodies[i].name; };
    auto pname = [&](int p) { return p < 0 ? std::string("the ground") : name(p); };
    auto solidOk = [](const BodyDef& b) { return !b.magazine && b.layer != "none" && !b.ghost; };
    // 1. moving pieces held by nothing (or only by a spring)
    for (int p = 0; p < n; p++) {
        if (piece[p] != p || fixedPiece(p)) continue;
        bool mag = false;
        for (int i = 0; i < n; i++) if (piece[i] == p && d.bodies[i].magazine) mag = true;
        if (mag) continue;
        int held = 0, springs = 0;
        for (auto& j : d.joints) {
            if (j.type == "weld") continue;
            bool on = false;
            for (auto& id : jointParts(j)) if (pieceOf(id) == p) on = true;
            if (j.type == "latch" && pieceOf(j.rel) == p) continue;
            if (!on) continue;
            if (j.type == "spring") springs++; else held++;
        }
        if (held == 0) {
            // held by its shape? (a tilting barrel rides in its slide with no pin or track): any of its corners or its middle
            // inside another solid part, or another's inside it, and they share a layer
            std::string rests;
            for (int i = 0; i < n && rests.empty(); i++) {
                if (piece[i] != p || !solidOk(d.bodies[i])) continue;
                auto oi = outlineOf(d.bodies[i]);
                for (int k = 0; k < n && rests.empty(); k++) {
                    if (piece[k] == p || !solidOk(d.bodies[k]) || d.bodies[k].layer != d.bodies[i].layer) continue;
                    auto ok = outlineOf(d.bodies[k]);
                    if (oi.size() < 3 || ok.size() < 3) continue;
                    bool touch = mpInPoly(ok, centroidOf(d.bodies[i])) || mpInPoly(oi, centroidOf(d.bodies[k]));
                    for (auto& q : oi) if (!touch && (mpInPoly(ok, q) || mpEdgeDist(ok, q) < 0.3)) touch = true;
                    for (auto& q : ok) if (!touch && mpInPoly(oi, q)) touch = true;
                    if (touch) rests = name(k);
                }
            }
            MechProblem m; m.part = p; m.serious = rests.empty();
            if (!rests.empty()) {
                m.text = name(p) + " has no pin or track: only its shape against " + rests + " holds it. Fine if it's meant to ride there (like a tilting barrel); try it in Wiggle.";
                out.push_back(m);
                continue;
            }
            m.text = springs ? name(p) + " is only held by a spring: it will swing about. Give it a track or a pin."
                             : name(p) + " can move but nothing holds it: it will fall. Give it a track or a pin, or make it part of the frame.";
            out.push_back(m);
        }
    }
    // 2. pins and tracks, joint by joint
    for (int ji = 0; ji < (int)d.joints.size(); ji++) {
        const JointDef& j = d.joints[ji];
        if (j.type == "pin") {
            for (auto& id : jointParts(j)) {
                int k = d.bodyIndex(id);
                if (k < 0) continue;
                const auto o = outlineOf(d.bodies[k]);
                if (o.size() >= 3 && !mpInPoly(o, j.p) && mpEdgeDist(o, j.p) > 0.5) {
                    MechProblem m; m.joint = ji; m.part = k;
                    m.text = "A pin sits outside " + name(k) + " (" + std::to_string((int)std::lround(mpEdgeDist(o, j.p))) +
                             " mm away): it holds it like an invisible arm. Drag the pin's dot onto the part.";
                    out.push_back(m);
                }
            }
        } else if (j.type == "track" && j.path.size() >= 2) {
            double m0 = 1e18;
            for (size_t k = 1; k < j.path.size(); k++) m0 = std::min(m0, mpSegDist(j.p, j.path[k - 1], j.path[k]));
            int ka = d.bodyIndex(j.a);
            if (m0 > 0.5) {
                MechProblem m; m.joint = ji; m.part = ka; m.serious = m0 > 3;
                m.text = (ka >= 0 ? name(ka) : std::string("A part")) + "'s slot doesn't start where it is (" + std::to_string((int)std::lround(m0)) +
                         " mm off): it will jump onto it. Drag the slot's dots to its dot.";
                out.push_back(m);
            }
            int pa = pieceOf(j.a), pb = pieceOf(j.b);
            if (ka >= 0 && fixedPiece(pa) && !fixedPiece(pb)) {
                MechProblem m; m.joint = ji; m.part = d.bodyIndex(j.b); m.serious = true;
                m.text = "The frame rides in a slot in " + pname(pb) + ", so " + pname(pb) + " moves the opposite way along it from how it's drawn. Pick the track: Make the moving part the rider.";
                out.push_back(m);
            }
        }
    }
    // 3. a piece held to the same other piece twice
    struct Hold { int a, b, ji; bool pin; V2 p; };
    std::vector<Hold> holds;
    for (int ji = 0; ji < (int)d.joints.size(); ji++) {
        const JointDef& j = d.joints[ji];
        if (j.type != "pin" && j.type != "track") continue;
        auto parts = jointParts(j);
        if (j.type == "track") parts = {j.a, j.b};
        if (j.b == "world") parts.push_back("world");
        for (size_t x = 0; x < parts.size(); x++)
            for (size_t y = x + 1; y < parts.size(); y++) {
                int a = parts[x] == "world" ? -1 : pieceOf(parts[x]), b = parts[y] == "world" ? -1 : pieceOf(parts[y]);
                if (a == b) continue;
                if (j.type == "pin" && x > 0 && y > 0) continue;   // (further parts each hang on the first)
                holds.push_back({std::min(a, b), std::max(a, b), ji, j.type == "pin", j.p});
            }
    }
    for (size_t x = 0; x < holds.size(); x++)
        for (size_t y = x + 1; y < holds.size(); y++) {
            const Hold &h = holds[x], &g = holds[y];
            if (h.a != g.a || h.b != g.b || h.ji == g.ji) continue;
            if (fixedPiece(h.a) && fixedPiece(h.b)) continue;
            MechProblem m; m.joint = g.ji; m.serious = true;
            m.part = h.b >= 0 && !fixedPiece(h.b) ? h.b : h.a;
            if (h.pin && g.pin) {
                if (std::hypot(h.p.x - g.p.x, h.p.y - g.p.y) < 0.3) continue;   // (the same spot: one pin drawn twice)
                m.text = pname(h.a) + " and " + pname(h.b) + " are pinned together at two spots: they can't turn, and the pins fight. Take one off, or weld them.";
            } else if (h.pin != g.pin) {
                m.text = pname(h.a) + " and " + pname(h.b) + " are pinned and slide in each other: the pin stops the slide. Take one off.";
            } else {
                m.text = pname(h.a) + " slides in " + pname(h.b) + " on two tracks: unless they run exactly together they fight. Take one off.";
            }
            out.push_back(m);
        }
    // 4. moving parts drawn into other parts they aren't joined to (they push apart and shake from the start)
    auto plain = [](const BodyDef& b) { return b.carves.empty() && !b.hollow.on && b.mesh.v.empty() && !b.round && b.depthZn.empty() && b.tiltX == 0 && b.tiltY == 0; };
    auto layersMeet = [](const std::string& x, const std::string& y) { for (char c : x) if (c >= 'A' && c <= 'C' && y.find(c) != std::string::npos) return true; return false; };
    std::set<std::pair<int, int>> joined;
    for (auto& j : d.joints) {
        auto ps = jointParts(j);
        for (auto& u : ps) for (auto& v : ps) { int a = pieceOf(u), b = pieceOf(v); if (a >= 0 && b >= 0) joined.insert({a, b}); }
    }
    int rubs = 0;
    for (int i = 0; i < n && rubs < 6; i++)
        for (int k = i + 1; k < n && rubs < 6; k++) {
            const BodyDef &A = d.bodies[i], &B = d.bodies[k];
            if (piece[i] == piece[k] || (fixedPiece(piece[i]) && fixedPiece(piece[k]))) continue;
            if (!solidOk(A) || !solidOk(B) || !plain(A) || !plain(B) || !layersMeet(A.layer, B.layer)) continue;
            if (std::fabs(A.z - B.z) >= (A.thick + B.thick) / 2 - 0.05) continue;
            if (joined.count({piece[i], piece[k]})) continue;
            const auto oa = outlineOf(A), ob = outlineOf(B);
            if (oa.size() < 3 || ob.size() < 3) continue;
            double deep = 0;
            for (auto& q : oa) if (mpInPoly(ob, q)) deep = std::max(deep, mpEdgeDist(ob, q));
            for (auto& q : ob) if (mpInPoly(oa, q)) deep = std::max(deep, mpEdgeDist(oa, q));
            if (deep < 0.3) continue;
            MechProblem m; m.part = fixedPiece(piece[i]) ? k : i; m.serious = deep > 1;
            char buf[32]; std::snprintf(buf, sizeof buf, "%.1f", deep);
            m.text = name(i) + " and " + name(k) + " are drawn " + buf + " mm into each other: they push apart and shake. Move one, thin one, or put one on layer none.";
            out.push_back(m); rubs++;
        }
    return out;
}

std::vector<std::string> jointParts(const JointDef& j) {
    std::vector<std::string> r;
    for (const std::string* id : {&j.a, &j.b}) if (!id->empty() && *id != "world") r.push_back(*id);
    if (j.type == "pin") for (auto& m : j.more) if (!m.empty() && m != "world") r.push_back(m);
    return r;
}

void dropPartJoints(Design& d, const std::string& id) {
    for (auto& j : d.joints) {
        if (j.type != "pin" || j.more.empty()) continue;
        j.more.erase(std::remove(j.more.begin(), j.more.end(), id), j.more.end());
        if (j.more.empty()) continue;
        if (j.a == id) { j.a = j.more.front(); j.more.erase(j.more.begin()); }
        else if (j.b == id) { j.b = j.more.front(); j.more.erase(j.more.begin()); }
    }
    d.joints.erase(std::remove_if(d.joints.begin(), d.joints.end(), [&](const JointDef& j) { return j.a == id || j.b == id || j.rel == id; }), d.joints.end());
}

void weldParts(Design& d, const std::string& a, const std::string& b) {
    int ia = d.bodyIndex(a), ib = d.bodyIndex(b);
    if (ia < 0 || ib < 0 || ia == ib) return;
    std::string tag = !d.bodies[ia].weld.empty() ? d.bodies[ia].weld : !d.bodies[ib].weld.empty() ? d.bodies[ib].weld : "w-" + d.bodies[ia].id;
    std::string other = d.bodies[ib].weld;
    for (auto& x : d.bodies) if (!other.empty() && x.weld == other) x.weld = tag;  // b's whole piece joins
    d.bodies[ia].weld = tag; d.bodies[ib].weld = tag;
}
void unweld(Design& d, const std::string& id) {
    int i = d.bodyIndex(id);
    if (i < 0 || d.bodies[i].weld.empty()) return;
    std::string tag = d.bodies[i].weld;
    d.bodies[i].weld.clear();
    std::vector<int> rest;
    for (int k = 0; k < (int)d.bodies.size(); k++) if (d.bodies[k].weld == tag) rest.push_back(k);
    if (rest.size() == 1) d.bodies[rest[0]].weld.clear();  // one part left on its own: not welded to anything
}
void weldJointsToTags(Design& d) {
    std::vector<JointDef> keep;
    for (auto& j : d.joints) {
        if (j.type != "weld") { keep.push_back(j); continue; }
        int ia = d.bodyIndex(j.a), ib = d.bodyIndex(j.b);
        if (ia >= 0 && (j.b == "world" || j.b.empty())) d.bodies[ia].fixed = true;  // welded to the ground: it doesn't move
        else if (ib >= 0 && j.a == "world") d.bodies[ib].fixed = true;
        else if (ia >= 0 && ib >= 0) weldParts(d, j.a, j.b);
    }
    d.joints = keep;
}

// ---------------------------------------------------------------- JSON
std::string designToJson(const Design& d, bool pretty) {
    json o;
    o["format"] = GUNSMITH_BLUEPRINT_FORMAT;
    o["savedWith"] = std::string("PolyGun ") + version::text();
    o["name"] = d.name;
    o["speed"] = d.speed;
    if (d.fcgRequired) o["fcgRequired"] = true;
    if (!d.layers.empty()) {
        json ls = json::array();
        for (auto& l : d.layers) { json jl = {{"id", l.id}, {"name", l.name}}; if (!l.visible) jl["hidden"] = true; if (l.locked) jl["locked"] = true; if (l.faint) jl["faint"] = true; ls.push_back(jl); }
        o["layers"] = ls;
    }
    if (!d.mirrorPlanes.empty()) {
        json mp = json::array();
        for (auto& p : d.mirrorPlanes) { json jp = {{"axis", p.axis}, {"at", p.at}}; if (!p.shown) jp["hidden"] = true; mp.push_back(jp); }
        o["mirrorPlanes"] = mp;
    }
    {
        json rs;
        auto put = [&](const char* k, const RefPicture& r) {
            if (!r.on) return;
            json j = {{"file", r.file}, {"x", r.x}, {"y", r.y}, {"mm", r.mm}, {"angle", r.angle}, {"opacity", r.opacity}};
            if (r.front) j["front"] = true;
            if (r.flip) j["flip"] = true;
            if (!r.shown) j["hidden"] = true;
            rs[k] = j;
        };
        put("side", d.refSide); put("top", d.refTop);
        if (!rs.empty()) o["refs"] = rs;
    }
    if (d.sights.on) {
        json s = {{"rear", {d.sights.rear.x, d.sights.rear.y}}, {"front", {d.sights.front.x, d.sights.front.y}}};
        if (d.sights.z != 0) s["z"] = d.sights.z;
        if (d.sights.zeroM > 0) s["zero"] = d.sights.zeroM;
        if (!d.sights.eyeOn) s["eye"] = false;
        o["sights"] = s;
    }
    o["friction"] = d.friction;
    o["bodies"] = json::array();
    for (auto& b : d.bodies) {
        json jb = {{"id", b.id}, {"name", b.name}, {"fixed", b.fixed}, {"layer", b.layer},
                   {"thick", b.thick}, {"z", b.z}, {"color", b.color}, {"damp", b.damp}, {"ghost", b.ghost}};
        if (b.smooth > 0) jb["smooth"] = b.smooth;
        if (b.bolt) jb["bolt"] = true;
        if (b.nameAuto) jb["nameAuto"] = true;
        if (b.acrossMin != 0 || b.acrossMax != 0) jb["across"] = {{"min", b.acrossMin}, {"max", b.acrossMax}, {"k", b.acrossK}};
        if (b.swing.on) jb["swing"] = {{"at", {b.swing.at.x, b.swing.at.y}}, {"dir", b.swing.dir}, {"z", b.swing.z}, {"min", b.swing.min}, {"max", b.swing.max}, {"k", b.swing.k}};
        if (b.fcg) jb["fcg"] = true;
        if (b.glows) jb["glow"] = {{"color", b.glowColor}, {"light", b.glowLight}};
        if (b.heatSink) jb["heatSink"] = true;
        if (b.magnet) jb["magnet"] = true;
        if (b.counter) {
            jb["counter"] = true; if (b.counterColor != 0x40E0FFFF) jb["counterColor"] = b.counterColor;
            const BodyDef::CounterLook& c = b.cnt, z{};
            if (!(c == z)) {   // (only what was changed)
                json jc = json::object();
                if (c.face != z.face) jc["face"] = c.face;
                if (c.show != z.show) jc["show"] = c.show;
                if (c.digits != z.digits) jc["digits"] = c.digits;
                if (c.size != z.size) jc["size"] = c.size;
                if (c.turn != z.turn) jc["turn"] = c.turn;
                if (c.dx != z.dx) jc["dx"] = c.dx;
                if (c.dy != z.dy) jc["dy"] = c.dy;
                if (c.weight != z.weight) jc["weight"] = c.weight;
                if (!c.label.empty()) jc["label"] = c.label;
                if (c.lowAt != z.lowAt) jc["lowAt"] = c.lowAt;
                if (c.lowColor != z.lowColor) jc["lowColor"] = c.lowColor;
                if (c.flash) jc["flash"] = true;
                if (c.panel) jc["panel"] = true;
                if (c.panelColor != z.panelColor) jc["panelColor"] = c.panelColor;
                if (c.barCells != z.barCells) jc["barCells"] = c.barCells;
                jb["counterLook"] = jc;
            }
        }
        if (b.edLayer > 0) jb["edLayer"] = b.edLayer;
        if (!b.weld.empty()) jb["weld"] = b.weld;
        if (depthShaped(b)) {
            json a = json::array();
            for (size_t i = 0; i < b.pts.size(); i++) a.push_back({b.depthOff[i].x, b.depthOff[i].y, b.depthZn[i], b.depthZf[i]});
            jb["depth"] = a;
        }
        if (meshShaped(b)) {   // a free 3D mesh: its corners and faces
            json vs = json::array(), fs = json::array();
            for (auto& v : b.mesh.v) vs.push_back({std::round(v.x * 1e4) / 1e4, std::round(v.y * 1e4) / 1e4, std::round(v.z * 1e4) / 1e4});
            for (auto& f : b.mesh.f) fs.push_back(f);
            jb["mesh"] = {{"v", vs}, {"f", fs}};
        }
        if (!b.marks.empty()) {
            json ms = json::array();
            for (auto& m : b.marks) {
                json pts = json::array(), ns = json::array();
                for (size_t k = 0; k < m.pts.size(); k++) {
                    pts.push_back({m.pts[k].x, m.pts[k].y, m.pts[k].z});
                    P3d n = k < m.n.size() ? m.n[k] : P3d{0, 0, 1};
                    ns.push_back({n.x, n.y, n.z});
                }
                json jm = {{"pts", pts}, {"n", ns}, {"width", m.width}, {"color", m.color}};
                if (!m.text.empty()) { jm["text"] = m.text; jm["size"] = m.size; jm["right"] = {m.right.x, m.right.y, m.right.z}; }
                ms.push_back(jm);
            }
            jb["marks"] = ms;
        }
        if (!b.mirror.empty()) {
            jb["mirror"] = b.mirror; jb["mirrorKind"] = b.mirrorKind;
            if (b.mirrorKind == "line") { jb["mirrorA"] = v2j(b.mirrorA); jb["mirrorB"] = v2j(b.mirrorB); }
            else if (b.mirrorZ != 0) jb["mirrorZ"] = b.mirrorZ;
        }
        if (!b.texture.empty()) { jb["texture"] = b.texture; jb["texScale"] = b.texScale; }
        if (b.texAngle != 0) jb["texAngle"] = b.texAngle;
        if (std::fabs(b.bump - 0.5) > 1e-9) jb["bump"] = b.bump;
        if (b.round) {
            jb["round"] = true;
            if (b.roundSides) jb["roundSides"] = b.roundSides;
            if (b.roundTurn != 0) jb["roundTurn"] = b.roundTurn;
            if (b.roundSweep < 360) jb["roundSweep"] = b.roundSweep;
            if (b.roundAxis) jb["roundAxis"] = b.roundAxis;
            if (b.roundAxis == 3) jb["roundAxisDeg"] = b.roundAxisDeg;
        }
        if (!b.carves.empty()) {
            json cs = json::array();
            for (auto& c : b.carves) {
                json jc = {{"shape", c.shape}, {"at", {c.at.x, c.at.y, c.atZ}}, {"dir", {c.dx, c.dy, c.dz}},
                           {"spin", c.spin}, {"w", c.w}, {"h", c.h}, {"depth", c.depth}};
                if (!c.name.empty()) jc["name"] = c.name;
                cs.push_back(jc);
            }
            jb["carves"] = cs;
        }
        if (b.hollow.on) {
            json h = {{"wall", b.hollow.wall}};
            if (b.hollow.sides >= 0) h["sides"] = b.hollow.sides;
            bool any = false; for (double e : b.hollow.edges) any |= e >= 0;
            if (any) h["edges"] = b.hollow.edges;
            jb["hollow"] = h;
        }
        if (b.mass > 0) jb["mass"] = b.mass;
        if (!b.material.empty() && b.material != "steel") jb["material"] = b.material;
        if (b.opacity < 0.999) jb["opacity"] = b.opacity;
        if (b.shade > 0) jb["shade"] = b.shade;
        if (b.wear > 0) jb["wear"] = b.wear;
        if (b.magazine) {
            jb["magazine"] = {{"cap", b.magCap}};
            if (b.lipHeight != 0) jb["magazine"]["lipHeight"] = b.lipHeight;
            if (b.lipRelease != 0.45) jb["magazine"]["lipRelease"] = b.lipRelease;
            if (b.magSpring != 1) jb["magazine"]["spring"] = b.magSpring;
            if (b.doubleFeed) jb["magazine"]["feed"] = "double";
            if (b.magStack) jb["magazine"]["stack"] = b.magStack;
            if (b.roundSet) jb["magazine"]["roundAngle"] = b.roundAngle;
            if (b.feedSet) jb["magazine"]["feedAngle"] = b.feedAngle;
            if (b.magFixed) jb["magazine"]["builtIn"] = true;
            if (b.sideways) jb["magazine"]["sideways"] = b.sideways > 0 ? 1 : -1;
            if (b.roundStyle != "side") jb["magazine"]["style"] = b.roundStyle;
            if (b.roundStyle == "line") jb["magazine"]["tubeFeed"] = b.tubeFeed;
            if (!b.feedPawl.empty()) jb["magazine"]["pawl"] = {{"part", b.feedPawl}, {"stroke", b.pawlStroke}};
            if (b.clip != "none") jb["magazine"]["clip"] = {{"kind", b.clip}, {"size", b.clipSize}};
            if (!b.roundPath.empty()) { json a = json::array(); for (auto& q : b.roundPath) a.push_back(v2j(q)); jb["magazine"]["roundPath"] = a; }
            if (b.gen.on) jb["magazine"]["gen"] = {{"stack", b.gen.stack}, {"curve", b.gen.curve}, {"wall", b.gen.wall}, {"angle", b.gen.angle}, {"side", b.gen.side}, {"top", v2j(b.gen.top)}, {"H", b.gen.H}, {"W", b.gen.W}};
            if (b.gen.on && (b.gen.extraH != 0 || b.gen.extraW != 0)) { jb["magazine"]["gen"]["extraH"] = b.gen.extraH; jb["magazine"]["gen"]["extraW"] = b.gen.extraW; }
            if (b.gen.on && b.gen.byHand) jb["magazine"]["gen"]["byHand"] = true;
        }
        if (b.tiltX != 0 || b.tiltY != 0) jb["tilt"] = {b.tiltX, b.tiltY};
        if (b.rotZ != 0) jb["rotZ"] = b.rotZ;
        if (b.rail.on) jb["rail"] = {{"a", {b.rail.a.x, b.rail.a.y}}, {"b", {b.rail.b.x, b.rail.b.y}}, {"face", b.rail.face}, {"base", b.rail.base}};
        if (!b.mounts.empty()) {
            json ms = json::array();
            for (auto& m : b.mounts) ms.push_back({{"type", m.type}, {"at", {m.at.x, m.at.y, m.atZ}}, {"n", {m.nx, m.ny, m.nz}}, {"spin", m.spin}});
            jb["mounts"] = ms;
        }
        if (b.barrel.on) {
            jb["barrel"] = {{"cartridge", cartToJson(b.barrel.cart)}, {"rifled", b.barrel.rifled}, {"twist", b.barrel.twist}, {"grooves", b.barrel.grooves}, {"muzzleEnd", b.barrel.muzzleEnd}};
            if (b.barrel.weighed) jb["barrel"]["weighed"] = true;
            if (b.barrel.muzzle()) {   // (0.10.2) loaded from the muzzle
                const BarrelDef& R = b.barrel;
                jb["barrel"]["muzzle"] = {{"bore", R.bore}, {"powder", R.powder}, {"ball", R.ball}, {"shot", R.shot}, {"patch", R.patch}, {"paper", R.paper}};
            }
        }
        if (b.rollOn) jb["roll"] = {{"on", true}, {"min", b.rollMin}, {"max", b.rollMax}, {"handle", b.handle}};
        if (b.lugs.on) {
            const auto& L = b.lugs;
            jb["lugs"] = {{"count", L.count}, {"length", L.length}, {"height", L.height}, {"width", L.width}, {"at", L.at}, {"rear", L.rear}, {"angle", L.angle}};
            if (!L.color.empty()) jb["lugs"]["color"] = L.color;
        }
        {
            const BodyDef dd;
            bool look = b.handleShape != dd.handleShape || b.handleKnob != dd.handleKnob || b.handleAt != dd.handleAt || b.handleRest != dd.handleRest ||
                        b.knobSize != dd.knobSize || !b.handleColor.empty() || (!b.rollOn && b.handle > 0);
            if (look) {
                jb["handleLook"] = {{"shape", b.handleShape}, {"knob", b.handleKnob}, {"at", b.handleAt}, {"rest", b.handleRest}, {"knobSize", b.knobSize}};
                if (!b.handleColor.empty()) jb["handleLook"]["color"] = b.handleColor;
                if (!b.rollOn) jb["handleLook"]["len"] = b.handle;
            }
        }
        if (b.ctrl != "none") jb["control"] = {{"kind", b.ctrl}, {"key", b.key}, {"at", v2j(b.ctrlPt)}, {"dir", b.ctrlDir}, {"force", b.ctrlForce}};
        json pts = json::array();
        for (auto& p : b.pts) pts.push_back(v2j(p));
        jb["pts"] = pts;
        bool anyR = false, anyB = false;
        for (double r : b.rad) if (r > 0) anyR = true;
        for (double s : b.bulge) if (s != 0) anyB = true;
        if (anyR) jb["rad"] = b.rad;
        if (anyB) jb["bulge"] = b.bulge;
        o["bodies"].push_back(jb);
    }
    o["joints"] = json::array();
    for (auto& j : d.joints) {
        json jj = {{"type", j.type}, {"a", j.a}, {"b", j.b}};
        if (j.type == "pin" || j.type == "weld") jj["p"] = v2j(j.p);
        if (j.type == "pin" && j.pinDia != 3.2) jj["dia"] = j.pinDia;
        if (j.type == "pin" && j.pinHead != 0) jj["head"] = j.pinHead;
        if (j.type == "pin" && j.pinLen > 0) jj["len"] = j.pinLen;
        if (j.type == "pin" && !j.pinColor.empty()) jj["color"] = j.pinColor;
        if (j.type == "pin" && !j.more.empty()) jj["more"] = j.more;
        if (j.type == "track" || j.type == "magwell") {
            jj["p"] = v2j(j.p);
            json p = json::array();
            for (auto& q : j.path) p.push_back(v2j(q));
            jj["path"] = p;
            jj["lockRot"] = j.lockRot;
            if (j.type == "magwell" && !j.rel.empty()) { jj["rel"] = j.rel; jj["releaseAt"] = j.releaseAt; }
        }
        if (j.type == "spring") {
            jj["pa"] = v2j(j.pa); jj["pb"] = v2j(j.pb); jj["k"] = j.k; jj["rest"] = j.rest; jj["damp"] = j.damp;
            jj["kind"] = j.kind;
            if (j.kind == "coil") {
                jj["guide"] = j.guide; jj["coilDia"] = j.coilDia; jj["wire"] = j.wire; jj["turns"] = j.turns;
                if (j.rod) {
                    json r = {{"at", j.rodAt}};
                    if (j.rodDia > 0) r["dia"] = j.rodDia;
                    if (j.rodLen > 0) r["len"] = j.rodLen;
                    if (!j.rodColor.empty()) r["color"] = j.rodColor;
                    jj["rod"] = r;
                }
            }
            if (!j.springColor.empty()) jj["color"] = j.springColor;
            else { jj["preload"] = j.preload; jj["flip"] = j.flip; }
        }
        if (j.type == "cam") { json t = json::array(); for (auto& q : j.table) t.push_back(v2j(q)); jj["table"] = t; }
        if (j.type == "lug") { jj["unlock"] = j.unlock; jj["blockOpen"] = j.blockOpen; }
        if (j.type == "magwell") { bool any = false; for (double a : j.pathAng) if (a != 0) any = true; if (any) jj["pathAng"] = j.pathAng; }
        if (j.type == "latch") { jj["catchAt"] = j.catchAt; jj["rel"] = j.rel; jj["releaseAt"] = j.releaseAt; if (j.holdShut) jj["holdShut"] = true; }
        o["joints"].push_back(jj);
    }
    if (d.breech.on) {
        auto& r = d.breech;
        json jb = {{"breech", r.breech}, {"chamber", r.chamber}, {"impulse", r.impulse}, {"dur", r.dur}, {"feed", r.feed},
                   {"rounds", r.rounds}, {"auto", r.autoFire}, {"loaded", r.loaded}, {"round", {r.roundLen, r.roundDia}},
                   {"cartridge", cartToJson(r.cart)}, {"cartImpulse", r.cartImpulse}, {"feedMode", r.feedMode}, {"physicalFeed", r.physicalFeed},
                   {"ignition", r.ignition}, {"extractor", r.extractor}, {"striker", r.striker}, {"strikerTip", v2j(r.strikerTip)}, {"igniteSpeed", r.igniteSpeed},
                   {"hammer", r.hammer}, {"cockAt", r.cockAt}, {"fireMode", r.fireMode}, {"burst", r.burst},
                   {"doubleAction", r.doubleAction}, {"lockTime", r.lockTime}};
        jb["auto"] = r.fullAuto();
        if (!r.selector.empty()) jb["selector"] = r.selector;
        jb["face"] = r.hasFace ? v2j(r.face) : json(nullptr);
        jb["muzzle"] = r.hasMuzzle ? v2j(r.muzzle) : json(nullptr);
        if (!r.more.empty()) {
            json a = json::array();
            for (auto& c : r.more)
            {
                json jc = {{"breech", c.breech}, {"chamber", c.chamber}, {"face", v2j(c.face)}, {"muzzle", c.hasMuzzle ? v2j(c.muzzle) : json(nullptr)}, {"loaded", c.loaded}};
                if (c.ownCart) jc["cartridge"] = cartToJson(c.cart);
                a.push_back(jc);
            }
            jb["more"] = a;
            jb["fireOrder"] = r.fireOrder;
        }
        if (r.openBolt) jb["openBolt"] = true;
        if (r.cylinder.on) {
            jb["cylinder"] = {{"chambers", r.cylinder.chambers}};
            if (!r.cylinder.indexBy.empty()) jb["cylinder"]["indexBy"] = r.cylinder.indexBy;
            if (r.cylinder.stroke > 0) jb["cylinder"]["stroke"] = r.cylinder.stroke;
        }
        if (r.feedHelp != 1.0) jb["feedHelp"] = r.feedHelp;
        if (!r.nipple.empty()) jb["nipple"] = r.nipple;
        if (r.nippleSet) jb["nippleAt"] = v2j(r.nippleAt);
        if (r.venturi > 0) jb["venturi"] = r.venturi;
        if (r.holdOpen) { jb["holdOpen"] = true; if (r.holdAt > 0) jb["holdAt"] = r.holdAt; if (r.holdReleaseMag) jb["holdReleaseMag"] = true; }
        if (!r.gas.empty()) {
            json g = json::array();
            for (auto& p : r.gas)
                g.push_back({{"chamber", p.chamber}, {"at", p.at}, {"portDia", p.portDia}, {"piston", p.piston}, {"pistonDia", p.pistonDia}, {"stroke", p.stroke}, {"dir", p.dir}});
            jb["gas"] = g;
        }
        o["breech"] = jb;
    } else o["breech"] = nullptr;
    {
        json P = json::object();
        auto hand = [](const HandHold& h) {
            json o;
            if (!h.on && h.free) o = json{{"free", {h.pos[0], h.pos[1], h.pos[2]}}};   // placed off the gun
            else o = json{{"part", h.part}, {"at", v2j(h.at)}, {"angle", h.angle}};
            if (h.elbow != 0) o["elbow"] = h.elbow;
            if (h.twist != 0) o["twist"] = h.twist;
            if (h.dz != 0 && h.on) o["dz"] = h.dz;
            if (h.under && h.on) o["under"] = true;
            if (h.digitsSet) {
                json a = json::array();
                for (auto& d : h.digits) a.push_back({d.bend[0], d.bend[1], d.bend[2], d.spread, d.oppose});
                o["digits"] = a;
            }
            return o;
        };
        if (d.pose.firing.on || d.pose.firing.free) P["firing"] = hand(d.pose.firing);
        if (d.pose.support.on || d.pose.support.free) P["support"] = hand(d.pose.support);
        if (d.pose.butt.on) P["butt"] = hand(d.pose.butt);
        for (int h = 0; h < HOLD_COUNT; h++) {
            const BodyHold& b = d.pose.hold[h];
            if (b.set) {
                P[holdKey(h)] = {{"eye", v2j(b.eye)}, {"eyeZ", b.eyeZ}, {"yaw", b.yaw}, {"tilt", b.tilt}};
                const BodyHold def;
                if (b.pocket[0] != def.pocket[0] || b.pocket[1] != def.pocket[1] || b.pocket[2] != def.pocket[2])
                    P[holdKey(h)]["pocket"] = {b.pocket[0], b.pocket[1], b.pocket[2]};
            }
        }
        if (!P.empty()) o["pose"] = P;
        if (d.npcGun.on) o["npcGun"] = {{"rpm", d.npcGun.rpm}, {"burst", d.npcGun.burst}, {"spread", d.npcGun.spread}};
        if (d.npcGun.on && d.npcGun.damage > 0) o["npcGun"]["damage"] = d.npcGun.damage;
        if (d.attach.on) {
            const auto& a = d.attach;
            json ja = {{"job", a.job}, {"mount", a.mount}, {"clamp", a.clamp}};
            if (a.face != "under") ja["face"] = a.face;
            if (a.job == "muzzle") ja["muzzleKind"] = a.muzzleKind;
            if (a.atSet) ja["at"] = {a.at.x, a.at.y, a.atZ};
            if (a.job == "optic") {
                const auto& op = a.optic;
                json jo = {{"kind", op.kind}, {"mag", op.mag}, {"magMax", op.magMax}, {"eyeRelief", op.eyeRelief}, {"objective", op.objective},
                           {"ffp", op.ffp}, {"color", op.color}, {"lit", op.lit}};
                if (op.lensSet) { jo["rear"] = {op.rear.x, op.rear.y}; jo["front"] = {op.front.x, op.front.y}; }
                json jr = json::array();
                for (auto& m : op.reticle) jr.push_back({m.kind, m.x0, m.y0, m.x1, m.y1, m.size});
                jo["reticle"] = jr;
                ja["optic"] = jo;
            }
            if (a.job == "light" || a.job == "laser") {
                json jb = json::object();
                if (a.job == "light") { jb["deg"] = a.beamDeg; jb["lumens"] = a.lumens; }
                if (a.beamColor) jb["color"] = a.beamColor;
                if (a.optic.lensSet) { jb["rear"] = {a.optic.rear.x, a.optic.rear.y}; jb["front"] = {a.optic.front.x, a.optic.front.y}; }
                ja["beam"] = jb;
            }
            if (a.job == "bayonet" && a.stab > 0) ja["stab"] = a.stab;
            o["attachment"] = ja;
        }
        if (d.energy.on) {
            const auto& e = d.energy;
            o["energy"] = {{"kind", e.kind}, {"shots", e.shots}, {"rate", e.rate}, {"auto", e.autoFire}, {"damage", e.damage}, {"speed", e.speed},
                           {"spread", e.spread}, {"pellets", e.pellets}, {"color", e.color}, {"power", e.power}, {"battery", e.battery},
                           {"socketDeg", e.socketDeg}, {"swapTime", e.swapTime}, {"recharge", e.recharge}};
            if (!e.cutout) o["energy"]["cutout"] = false;
            if (e.kind == "rail") { o["energy"]["slugGrams"] = e.slugGrams; o["energy"]["shotKJ"] = e.shotKJ; o["energy"]["batteryKJ"] = e.batteryKJ; }
        }
        json An = json::object();
        for (auto& [slot, a] : d.anims) {
            if (a.keys.empty()) continue;
            json ks = json::array();
            for (auto& k : a.keys) {
                json jk{{"t", k.t}};
                if (k.firing.on || k.firing.free) jk["firing"] = hand(k.firing);
                if (k.support.on || k.support.free) jk["support"] = hand(k.support);
                if (k.gripF) jk["gripF"] = true;
                if (k.gripS) jk["gripS"] = true;
                if (!k.event.empty()) jk["event"] = k.event;
                if (k.turn >= 0) jk["turn"] = k.turn;
                if (gunMoved(k.gun)) jk["gun"] = {k.gun[0], k.gun[1], k.gun[2], k.gun[3], k.gun[4], k.gun[5]};
                ks.push_back(jk);
            }
            An[slot] = ks;
        }
        if (!An.empty()) o["anims"] = An;
    }
    return pretty ? o.dump(2) : o.dump();
}

std::string blueprintVersionNote(const Design& d) {
    if (d.format <= GUNSMITH_BLUEPRINT_FORMAT) return "";
    return "This blueprint was saved by " + (d.savedWith.empty() ? std::string("a newer PolyGun") : d.savedWith) +
           ", which is newer than this one (" + version::text() + "). Some of it may not load correctly.";
}

bool designFromJson(const std::string& text, Design& out, std::string* err) {
    json o;
    try { o = json::parse(text); } catch (std::exception& e) { if (err) *err = e.what(); return false; }
    if (!o.is_object() || !o.contains("bodies") || !o["bodies"].is_array() || !o.contains("joints") || !o["joints"].is_array()) {
        if (err) *err = "missing bodies or joints";
        return false;
    }
    Design d;
    d.format = opt<int>(o, "format", 1);
    d.savedWith = opt<std::string>(o, "savedWith", "");
    d.name = opt<std::string>(o, "name", "Untitled action");
    d.speed = opt<double>(o, "speed", 0.02);
    d.fcgRequired = opt<bool>(o, "fcgRequired", false);
    d.layers.clear();
    if (o.contains("layers") && o["layers"].is_array())
        for (auto& jl : o["layers"]) {
            if (!jl.is_object()) continue;
            EdLayer l; l.id = std::max(0, jl.value("id", 0)); l.name = jl.value("name", std::string("Layer")); l.visible = !jl.value("hidden", false); l.locked = jl.value("locked", false); l.faint = jl.value("faint", false);
            d.layers.push_back(l);
        }
    d.mirrorPlanes.clear();
    if (o.contains("mirrorPlanes") && o["mirrorPlanes"].is_array())
        for (auto& jp : o["mirrorPlanes"]) {
            if (!jp.is_object()) continue;
            MirrorPlane p; p.axis = std::clamp(jp.value("axis", 2), 0, 2); p.at = jp.value("at", 0.0); p.shown = !jp.value("hidden", false);
            d.mirrorPlanes.push_back(p);
        }
    d.refSide = RefPicture{}; d.refTop = RefPicture{};
    if (o.contains("refs") && o["refs"].is_object()) {
        auto get = [&](const char* k, RefPicture& r) {
            if (!o["refs"].contains(k) || !o["refs"][k].is_object()) return;
            const json& j = o["refs"][k];
            r.on = true; r.file = j.value("file", std::string());
            r.x = j.value("x", 0.0); r.y = j.value("y", 0.0); r.mm = std::max(1e-4, j.value("mm", 0.2)); r.angle = j.value("angle", 0.0);
            r.opacity = j.value("opacity", 0.55); r.front = j.value("front", false); r.flip = j.value("flip", false); r.shown = !j.value("hidden", false);
        };
        get("side", d.refSide); get("top", d.refTop);
    }
    d.sights = SightDef{};
    if (o.contains("sights") && o["sights"].is_object()) {
        const json& s = o["sights"];
        auto v2 = [&](const char* k, V2& p) { if (s.contains(k) && s[k].is_array() && s[k].size() >= 2) p = {s[k][0].get<double>(), s[k][1].get<double>()}; };
        d.sights.on = true;
        v2("rear", d.sights.rear); v2("front", d.sights.front);
        d.sights.z = s.value("z", 0.0); d.sights.zeroM = s.value("zero", 0.0); d.sights.eyeOn = s.value("eye", true);
    }
    d.friction = opt<double>(o, "friction", 0.12);
    int n = 0;
    for (auto& jb : o["bodies"]) {
        BodyDef b;
        b.id = opt<std::string>(jb, "id", "b" + std::to_string(n++));
        b.name = opt<std::string>(jb, "name", b.id);
        b.fixed = opt<bool>(jb, "fixed", false);
        b.layer = opt<std::string>(jb, "layer", "none");
        b.z = opt<double>(jb, "z", 0.0);
        b.thick = opt<double>(jb, "thick", 10);
        b.mass = opt<double>(jb, "mass", 0);
        b.material = opt<std::string>(jb, "material", "");
        b.opacity = std::clamp(opt<double>(jb, "opacity", 1.0), 0.05, 1.0);
        b.shade = std::clamp(opt<double>(jb, "shade", 0.0), 0.0, 90.0);
        b.wear = std::clamp(opt<double>(jb, "wear", 0.0), 0.0, 1.0);
        b.damp = opt<double>(jb, "damp", 0);
        b.color = opt<std::string>(jb, "color", "#8e9ab4");
        b.ghost = opt<bool>(jb, "ghost", b.fixed);
        b.smooth = std::clamp(opt<double>(jb, "smooth", 0.0), 0.0, 1.0);
        b.bolt = opt<bool>(jb, "bolt", false);
        b.nameAuto = opt<bool>(jb, "nameAuto", false);
        if (jb.contains("across") && jb["across"].is_object()) {
            const auto& ja = jb["across"];
            b.acrossMin = std::min(0.0, opt<double>(ja, "min", 0.0)); b.acrossMax = std::max(0.0, opt<double>(ja, "max", 0.0));
            b.acrossK = std::max(0.0, opt<double>(ja, "k", 0.0));
        }
        if (jb.contains("swing") && jb["swing"].is_object()) {
            const auto& js = jb["swing"];
            b.swing.on = true;
            if (js.contains("at") && js["at"].is_array() && js["at"].size() == 2) b.swing.at = {js["at"][0].get<double>(), js["at"][1].get<double>()};
            b.swing.dir = opt<double>(js, "dir", 0.0); b.swing.z = opt<double>(js, "z", 0.0);
            b.swing.min = std::clamp(opt<double>(js, "min", 0.0), -180.0, 0.0); b.swing.max = std::clamp(opt<double>(js, "max", 90.0), 0.0, 180.0);
            b.swing.k = std::max(0.0, opt<double>(js, "k", 0.0));
        }
        b.fcg = opt<bool>(jb, "fcg", false);
        b.counter = opt<bool>(jb, "counter", false);
        b.heatSink = opt<bool>(jb, "heatSink", false);
        if (jb.contains("glow") && jb["glow"].is_object()) {
            b.glows = true;
            b.glowColor = opt<unsigned>(jb["glow"], "color", 0x46FF6EFFu);
            b.glowLight = std::clamp(opt<double>(jb["glow"], "light", 0.3), 0.0, 1.0);
        }
        b.magnet = opt<bool>(jb, "magnet", false);
        b.counterColor = opt<unsigned>(jb, "counterColor", 0x40E0FFFFu);
        if (jb.contains("counterLook") && jb["counterLook"].is_object()) {
            const auto& jc = jb["counterLook"];
            auto& c = b.cnt;
            c.face = opt<std::string>(jc, "face", "sides");
            c.show = opt<std::string>(jc, "show", "rounds");
            c.digits = std::clamp(opt<int>(jc, "digits", 0), 0, 6);
            c.size = std::clamp(opt<double>(jc, "size", 0.0), 0.0, 500.0);
            c.turn = ((opt<int>(jc, "turn", 0) % 360) + 360) % 360;
            c.dx = opt<double>(jc, "dx", 0.0); c.dy = opt<double>(jc, "dy", 0.0);
            c.weight = std::clamp(opt<double>(jc, "weight", 1.0), 0.2, 5.0);
            c.label = opt<std::string>(jc, "label", "");
            c.lowAt = std::clamp(opt<int>(jc, "lowAt", 25), 0, 100);
            c.lowColor = opt<unsigned>(jc, "lowColor", 0xFF4632FFu);
            c.flash = opt<bool>(jc, "flash", false);
            c.panel = opt<bool>(jc, "panel", false);
            c.panelColor = opt<unsigned>(jc, "panelColor", 0x0A1016FFu);
            c.barCells = std::clamp(opt<int>(jc, "barCells", 10), 2, 40);
        }
        b.edLayer = std::max(0, opt<int>(jb, "edLayer", 0));
        b.weld = opt<std::string>(jb, "weld", "");
        b.mirror = opt<std::string>(jb, "mirror", "");
        b.mirrorKind = opt<std::string>(jb, "mirrorKind", "depth");
        if (jb.contains("mirrorA")) b.mirrorA = j2v(jb["mirrorA"]);
        if (jb.contains("mirrorB")) b.mirrorB = j2v(jb["mirrorB"]);
        b.mirrorZ = opt<double>(jb, "mirrorZ", 0.0);
        b.round = opt<bool>(jb, "round", false);
        b.texture = opt<std::string>(jb, "texture", "");
        b.texScale = std::clamp(opt<double>(jb, "texScale", 40.0), 1.0, 5000.0);
        b.texAngle = std::remainder(opt<double>(jb, "texAngle", 0.0), 360.0);
        {   // (0.10.15) a white part with one of the owner's pictures was shown in the picture's own colours: keep that look
            std::string oc = ownFinishColour(b.texture);
            if (!oc.empty() && (b.color == "#ffffff" || b.color == "#FFFFFF")) b.color = oc;
        }
        b.bump = std::clamp(opt<double>(jb, "bump", 0.5), 0.0, 1.0);
        b.roundSides = std::clamp(opt<int>(jb, "roundSides", 0), 0, 64);
        if (b.roundSides > 0 && b.roundSides < 3) b.roundSides = 3;
        b.roundTurn = opt<double>(jb, "roundTurn", 0.0);
        b.roundSweep = std::clamp(opt<double>(jb, "roundSweep", 360.0), 1.0, 360.0);
        b.roundAxis = std::clamp(opt<int>(jb, "roundAxis", 0), 0, 3);
        b.roundAxisDeg = opt<double>(jb, "roundAxisDeg", 0.0);
        if (jb.contains("carves") && jb["carves"].is_array())
            for (auto& jc : jb["carves"]) {
                if (!jc.is_object()) continue;
                CarveDef c;
                c.shape = opt<std::string>(jc, "shape", "circle");
                if (jc.contains("at") && jc["at"].is_array() && jc["at"].size() == 3) { c.at = {jc["at"][0].get<double>(), jc["at"][1].get<double>()}; c.atZ = jc["at"][2].get<double>(); }
                if (jc.contains("dir") && jc["dir"].is_array() && jc["dir"].size() == 3) { c.dx = jc["dir"][0].get<double>(); c.dy = jc["dir"][1].get<double>(); c.dz = jc["dir"][2].get<double>(); }
                c.spin = opt<double>(jc, "spin", 0.0);
                c.w = std::max(0.2, opt<double>(jc, "w", 6.0));
                c.h = std::max(0.2, opt<double>(jc, "h", 6.0));
                c.depth = std::max(0.0, opt<double>(jc, "depth", 4.0));
                c.name = opt<std::string>(jc, "name", "");
                b.carves.push_back(c);
            }
        if (jb.contains("hollow") && jb["hollow"].is_object()) {
            auto& h = jb["hollow"];
            b.hollow.on = true;
            b.hollow.wall = std::max(0.2, opt<double>(h, "wall", 2.0));
            b.hollow.sides = opt<double>(h, "sides", -1.0);
            if (h.contains("edges") && h["edges"].is_array()) for (auto& e : h["edges"]) b.hollow.edges.push_back(e.is_number() ? e.get<double>() : -1.0);
        }
        if (jb.contains("roll") && jb["roll"].is_object()) {
            auto& r = jb["roll"];
            b.rollOn = opt<bool>(r, "on", false);
            b.rollMin = opt<double>(r, "min", 0);
            b.rollMax = opt<double>(r, "max", 90);
            b.handle = opt<double>(r, "handle", 0);
        }
        if (jb.contains("lugs") && jb["lugs"].is_object()) {
            auto& r = jb["lugs"]; auto& L = b.lugs;
            L.on = true;
            L.count = std::clamp(opt<int>(r, "count", 2), 1, 12);
            L.length = std::max(0.5, opt<double>(r, "length", 9)); L.height = std::max(0.2, opt<double>(r, "height", 3));
            L.width = std::clamp(opt<double>(r, "width", 45), 2.0, 300.0); L.at = opt<double>(r, "at", 2);
            L.rear = opt<bool>(r, "rear", false); L.angle = opt<double>(r, "angle", 0); L.color = opt<std::string>(r, "color", "");
        }
        if (jb.contains("handleLook") && jb["handleLook"].is_object()) {
            auto& r = jb["handleLook"];
            b.handleShape = opt<std::string>(r, "shape", "straight"); b.handleKnob = opt<std::string>(r, "knob", "ball");
            b.handleAt = std::clamp(opt<double>(r, "at", 0.78), 0.0, 1.0); b.handleRest = opt<double>(r, "rest", 20);
            b.knobSize = std::max(0.0, opt<double>(r, "knobSize", 0)); b.handleColor = opt<std::string>(r, "color", "");
            if (r.contains("len")) b.handle = std::max(0.0, opt<double>(r, "len", 0));
        }
        if (jb.contains("rail") && jb["rail"].is_object()) {
            auto& r = jb["rail"];
            auto v2 = [&](const char* k) { V2 p; if (r.contains(k) && r[k].is_array() && r[k].size() == 2) p = {r[k][0].get<double>(), r[k][1].get<double>()}; return p; };
            b.rail.on = true; b.rail.a = v2("a"); b.rail.b = v2("b");
            b.rail.face = std::clamp(opt<int>(r, "face", 0), 0, 3); b.rail.base = opt<std::string>(r, "base", "");
        }
        if (jb.contains("mounts") && jb["mounts"].is_array())
            for (auto& jm : jb["mounts"]) {
                if (!jm.is_object()) continue;
                MountDef m;
                m.type = opt<std::string>(jm, "type", "Custom");
                if (jm.contains("at") && jm["at"].is_array() && jm["at"].size() == 3) { m.at = {jm["at"][0].get<double>(), jm["at"][1].get<double>()}; m.atZ = jm["at"][2].get<double>(); }
                if (jm.contains("n") && jm["n"].is_array() && jm["n"].size() == 3) { m.nx = jm["n"][0].get<double>(); m.ny = jm["n"][1].get<double>(); m.nz = jm["n"][2].get<double>(); }
                m.spin = opt<double>(jm, "spin", 0.0);
                b.mounts.push_back(m);
            }
        if (jb.contains("barrel") && jb["barrel"].is_object()) {
            auto& jr = jb["barrel"];
            b.barrel.on = true;
            if (jr.contains("cartridge") && jr["cartridge"].is_object()) b.barrel.cart = cartFromJson(jr["cartridge"]);
            b.barrel.rifled = opt<bool>(jr, "rifled", true);
            b.barrel.twist = std::clamp(opt<double>(jr, "twist", 254.0), 50.0, 2000.0);
            b.barrel.grooves = std::clamp(opt<int>(jr, "grooves", 6), 2, 16);
            b.barrel.muzzleEnd = opt<int>(jr, "muzzleEnd", 1) < 0 ? -1 : 1;
            b.barrel.weighed = opt<bool>(jr, "weighed", false);
            if (jr.contains("muzzle") && jr["muzzle"].is_object()) {
                const auto& jm = jr["muzzle"];
                b.barrel.kind = "muzzle";
                b.barrel.bore = std::clamp(opt<double>(jm, "bore", 13.72), 2.0, 250.0);
                b.barrel.powder = std::clamp(opt<double>(jm, "powder", 0.0), 0.0, 200000.0);
                b.barrel.ball = std::clamp(opt<double>(jm, "ball", 0.0), 0.0, 250.0);
                b.barrel.shot = opt<std::string>(jm, "shot", "ball");
                if (b.barrel.shot != "minie" && b.barrel.shot != "conical" && b.barrel.shot != "iron" && b.barrel.shot != "shell") b.barrel.shot = "ball";
                b.barrel.patch = opt<bool>(jm, "patch", true);
                b.barrel.paper = opt<bool>(jm, "paper", false);
            }
        }
        if (jb.contains("tilt") && jb["tilt"].is_array() && jb["tilt"].size() >= 2) { b.tiltX = jb["tilt"][0].get<double>(); b.tiltY = jb["tilt"][1].get<double>(); }
        if (jb.contains("rotZ") && jb["rotZ"].is_number()) b.rotZ = jb["rotZ"].get<double>();
        if (jb.contains("magazine") && jb["magazine"].is_object()) {
            auto& m = jb["magazine"];
            b.magazine = true; b.magCap = opt<int>(m, "cap", 10);
            b.lipHeight = std::clamp(opt<double>(m, "lipHeight", 0.0), -5.0, 5.0);
            b.lipRelease = std::clamp(opt<double>(m, "lipRelease", 0.45), 0.1, 0.95);
            b.magSpring = std::clamp(opt<double>(m, "spring", 1.0), 0.1, 3.0);
            b.doubleFeed = opt<std::string>(m, "feed", "single") == "double";
            b.magStack = std::clamp(opt<int>(m, "stack", 0), 0, 2);
            if (m.contains("roundAngle")) { b.roundSet = true; b.roundAngle = opt<double>(m, "roundAngle", 0.0); }
            if (m.contains("feedAngle")) { b.feedSet = true; b.feedAngle = opt<double>(m, "feedAngle", 90.0); }
            b.magFixed = opt<bool>(m, "builtIn", false);
            b.sideways = std::clamp(opt<int>(m, "sideways", 0), -1, 1);
            b.roundStyle = opt<std::string>(m, "style", "side") == "line" ? "line" : "side";
            b.tubeFeed = opt<std::string>(m, "tubeFeed", "simple") == "physical" ? "physical" : "simple";  // older tubes: the simple way
            if (m.contains("pawl") && m["pawl"].is_object()) {
                b.feedPawl = opt<std::string>(m["pawl"], "part", "");
                b.pawlStroke = std::clamp(opt<double>(m["pawl"], "stroke", 10.0), 0.5, 500.0);
            }
            if (m.contains("clip") && m["clip"].is_object()) {
                std::string k = opt<std::string>(m["clip"], "kind", "none");
                b.clip = k == "stripper" || k == "enbloc" ? k : "none";
                b.clipSize = std::clamp(opt<int>(m["clip"], "size", 5), 1, 200);
            }
            if (m.contains("roundPath") && m["roundPath"].is_array()) for (auto& q : m["roundPath"]) b.roundPath.push_back(j2v(q));
            if (m.contains("gen") && m["gen"].is_object()) {
                auto& g = m["gen"];
                b.gen.on = true; b.gen.stack = opt<int>(g, "stack", 2); b.gen.curve = opt<double>(g, "curve", 0);
                b.gen.wall = opt<double>(g, "wall", 1.2); b.gen.angle = opt<double>(g, "angle", 0); b.gen.side = opt<int>(g, "side", 0);
                if (g.contains("top")) b.gen.top = j2v(g["top"]);
                b.gen.H = opt<double>(g, "H", 0); b.gen.W = opt<double>(g, "W", 0);
                b.gen.extraH = opt<double>(g, "extraH", 0.0); b.gen.extraW = opt<double>(g, "extraW", 0.0); b.gen.byHand = opt<bool>(g, "byHand", false);
            }
        }
        if (jb.contains("control") && jb["control"].is_object()) {
            auto& c = jb["control"];
            b.ctrl = opt<std::string>(c, "kind", "button"); b.key = opt<std::string>(c, "key", "none");
            if (c.contains("at")) b.ctrlPt = j2v(c["at"]);
            b.ctrlDir = opt<double>(c, "dir", 180); b.ctrlForce = opt<double>(c, "force", 25);
        }
        if (jb.contains("pts")) for (auto& p : jb["pts"]) b.pts.push_back(j2v(p));
        if (jb.contains("depth") && jb["depth"].is_array() && jb["depth"].size() == b.pts.size()) {
            for (auto& q : jb["depth"]) {
                if (!q.is_array() || q.size() < 4) { b.depthOff.clear(); b.depthZn.clear(); b.depthZf.clear(); break; }
                b.depthOff.push_back({q[0].get<double>(), q[1].get<double>()});
                b.depthZn.push_back(q[2].get<double>()); b.depthZf.push_back(q[3].get<double>());
            }
            b.depthRef = b.pts;
        }
        if (jb.contains("mesh") && jb["mesh"].is_object()) {
            const auto& jm = jb["mesh"];
            bool ok = jm.contains("v") && jm["v"].is_array() && jm.contains("f") && jm["f"].is_array();
            if (ok) for (auto& q : jm["v"]) { if (!q.is_array() || q.size() < 3) { ok = false; break; } b.mesh.v.push_back({q[0].get<double>(), q[1].get<double>(), q[2].get<double>()}); }
            if (ok) for (auto& q : jm["f"]) {
                if (!q.is_array()) { ok = false; break; }
                std::vector<int> L;
                for (auto& i : q) { int k = i.get<int>(); if (k < 0 || k >= (int)b.mesh.v.size()) { ok = false; break; } L.push_back(k); }
                if (!ok) break;
                if (L.size() >= 3) b.mesh.f.push_back(L);
            }
            if (!ok) b.mesh = {};
        }
        if (jb.contains("rad") && jb["rad"].is_array()) for (auto& r : jb["rad"]) b.rad.push_back(r.get<double>());
        if (jb.contains("bulge") && jb["bulge"].is_array()) for (auto& r : jb["bulge"]) b.bulge.push_back(r.get<double>());
        if (jb.contains("marks") && jb["marks"].is_array())
            for (auto& jm : jb["marks"]) {
                if (!jm.is_object() || !jm.contains("pts") || !jm["pts"].is_array()) continue;
                MarkDef m;
                auto p3 = [](const json& q) { return q.is_array() && q.size() >= 3 ? P3d{q[0].get<double>(), q[1].get<double>(), q[2].get<double>()} : P3d{0, 0, 0}; };
                for (auto& q : jm["pts"]) m.pts.push_back(p3(q));
                if (jm.contains("n") && jm["n"].is_array()) for (auto& q : jm["n"]) m.n.push_back(p3(q));
                m.n.resize(m.pts.size(), P3d{0, 0, 1});
                m.width = opt<double>(jm, "width", 0.4); m.color = opt<std::string>(jm, "color", "#dcd8d0");
                m.text = opt<std::string>(jm, "text", ""); m.size = opt<double>(jm, "size", 4);
                if (jm.contains("right")) m.right = p3(jm["right"]);
                if (!m.pts.empty()) b.marks.push_back(m);
            }
        fixShape(b);
        b.markRef = b.pts; b.markRefZ = b.z; b.markRefThick = b.thick;
        if (b.pts.size() >= 3) d.bodies.push_back(b);
    }
    for (auto& jj : o["joints"]) {
        JointDef j;
        j.type = opt<std::string>(jj, "type", "");
        j.a = opt<std::string>(jj, "a", "");
        j.b = opt<std::string>(jj, "b", "world");
        if (jj.contains("p")) j.p = j2v(jj["p"]);
        if (jj.contains("pa")) j.pa = j2v(jj["pa"]);
        if (jj.contains("pb")) j.pb = j2v(jj["pb"]);
        if (jj.contains("path")) for (auto& p : jj["path"]) j.path.push_back(j2v(p));
        if (jj.contains("table")) for (auto& p : jj["table"]) j.table.push_back(j2v(p));
        j.lockRot = opt<bool>(jj, "lockRot", false);
        j.pinDia = std::clamp(opt<double>(jj, "dia", 3.2), 0.3, 40.0);
        if (j.type == "pin") {
            j.pinHead = std::clamp(opt<int>(jj, "head", 0), 0, 4);
            j.pinLen = std::max(0.0, opt<double>(jj, "len", 0));
            j.pinColor = opt<std::string>(jj, "color", "");
            if (jj.contains("more") && jj["more"].is_array())
                for (auto& m : jj["more"]) if (m.is_string()) j.more.push_back(m.get<std::string>());
        }
        if (j.type == "spring") {
            j.springColor = opt<std::string>(jj, "color", "");
            if (jj.contains("rod") && jj["rod"].is_object()) {
                const json& r = jj["rod"];
                j.rod = true;
                j.rodAt = std::clamp(opt<int>(r, "at", 0), 0, 1);
                j.rodDia = std::max(0.0, opt<double>(r, "dia", 0));
                j.rodLen = std::max(0.0, opt<double>(r, "len", 0));
                j.rodColor = opt<std::string>(r, "color", "");
            }
        }
        j.k = opt<double>(jj, "k", 1);
        j.rest = opt<double>(jj, "rest", 0);
        j.damp = opt<double>(jj, "damp", 0);
        j.kind = opt<std::string>(jj, "kind", "coil");
        j.guide = opt<std::string>(jj, "guide", "");
        j.coilDia = opt<double>(jj, "coilDia", 8);
        j.wire = opt<double>(jj, "wire", 1);
        j.turns = opt<double>(jj, "turns", 12);
        j.preload = opt<double>(jj, "preload", 1);
        j.flip = opt<bool>(jj, "flip", false);
        j.unlock = opt<double>(jj, "unlock", 45);
        j.blockOpen = opt<bool>(jj, "blockOpen", false);
        j.catchAt = opt<double>(jj, "catchAt", -30);
        j.rel = opt<std::string>(jj, "rel", "");
        j.releaseAt = opt<double>(jj, "releaseAt", j.type == "magwell" ? 2.0 : -2.0);
        j.holdShut = opt<bool>(jj, "holdShut", false);
        if (jj.contains("pathAng") && jj["pathAng"].is_array()) for (auto& a : jj["pathAng"]) if (a.is_number()) j.pathAng.push_back(a.get<double>());
        static const char* ok[] = {"pin", "weld", "track", "spring", "cam", "lug", "latch", "magwell"};
        bool known = false;
        for (auto k : ok) if (j.type == k) known = true;
        if (known) d.joints.push_back(j);
    }
    weldJointsToTags(d);
    if (o.contains("breech") && o["breech"].is_object()) {
        auto& jb = o["breech"];
        auto& r = d.breech;
        r.on = true;
        r.breech = opt<std::string>(jb, "breech", "");
        r.chamber = opt<std::string>(jb, "chamber", "world");
        if (jb.contains("face") && jb["face"].is_array()) { r.hasFace = true; r.face = j2v(jb["face"]); }
        if (jb.contains("muzzle") && jb["muzzle"].is_array()) { r.hasMuzzle = true; r.muzzle = j2v(jb["muzzle"]); }
        r.impulse = opt<double>(jb, "impulse", 3);
        r.dur = opt<double>(jb, "dur", 1);
        r.feed = opt<double>(jb, "feed", 20);
        r.rounds = opt<int>(jb, "rounds", 10);
        r.autoFire = opt<bool>(jb, "auto", false);
        r.loaded = opt<bool>(jb, "loaded", true);
        if (jb.contains("round") && jb["round"].is_array() && jb["round"].size() >= 2) {
            r.roundLen = jb["round"][0].get<double>();
            r.roundDia = jb["round"][1].get<double>();
        }
        bool hasWell = false;
        for (auto& j : d.joints) if (j.type == "magwell") hasWell = true;
        if (jb.contains("cartridge") && jb["cartridge"].is_object()) {
            r.cart = cartFromJson(jb["cartridge"]);
            r.cartImpulse = opt<bool>(jb, "cartImpulse", true);
        } else if (jb.contains("cartridge") && jb["cartridge"].is_string()) {  // by preset name
            std::string nm = jb["cartridge"].get<std::string>();
            for (auto& c : cartridgePresets()) if (c.name == nm) r.cart = c;
            r.cartImpulse = opt<bool>(jb, "cartImpulse", true);
        } else {  // older blueprints: keep their own impulse and round size
            r.cartImpulse = false;
            r.cart.oal = r.roundLen; r.cart.rimDia = r.cart.baseDia = r.roundDia;
            r.cart.name = "Custom";
        }
        r.feedMode = opt<std::string>(jb, "feedMode", hasWell ? "magazine" : "internal");
        r.physicalFeed = opt<bool>(jb, "physicalFeed", false);
        r.ignition = opt<std::string>(jb, "ignition", "button");
        r.extractor = opt<std::string>(jb, "extractor", "auto");
        r.striker = opt<std::string>(jb, "striker", "");
        if (jb.contains("strikerTip")) r.strikerTip = j2v(jb["strikerTip"]);
        r.igniteSpeed = opt<double>(jb, "igniteSpeed", 1.5);
        r.hammer = opt<std::string>(jb, "hammer", "striker");
        r.cockAt = opt<double>(jb, "cockAt", 0);   // older blueprints: always cocked, as before
        r.fireMode = opt<std::string>(jb, "fireMode", r.autoFire ? "auto" : "semi");
        if (r.fireMode != "semi" && r.fireMode != "auto" && r.fireMode != "burst" && r.fireMode != "safe") r.fireMode = "semi";
        r.selector.clear();
        if (jb.contains("selector") && jb["selector"].is_array())
            for (auto& s : jb["selector"]) if (s.is_string()) { std::string m = s.get<std::string>(); if (m == "safe" || m == "semi" || m == "burst" || m == "auto") r.selector.push_back(m); }
        r.autoFire = r.fireMode == "auto";
        r.burst = std::max(2, opt<int>(jb, "burst", 3));
        r.doubleAction = opt<bool>(jb, "doubleAction", false);
        r.lockTime = std::max(0.0, opt<double>(jb, "lockTime", 0));
        if (jb.contains("more") && jb["more"].is_array())
            for (auto& jc : jb["more"]) {
                if (!jc.is_object() || !jc.contains("face") || !jc["face"].is_array()) continue;
                ChamberDef c;
                c.breech = opt<std::string>(jc, "breech", r.breech); c.chamber = opt<std::string>(jc, "chamber", r.chamber);
                c.face = j2v(jc["face"]);
                if (jc.contains("muzzle") && jc["muzzle"].is_array()) { c.hasMuzzle = true; c.muzzle = j2v(jc["muzzle"]); }
                c.loaded = opt<bool>(jc, "loaded", true);
                if (jc.contains("cartridge") && jc["cartridge"].is_object()) { c.ownCart = true; c.cart = cartFromJson(jc["cartridge"]); }
                r.more.push_back(c);
            }
        r.fireOrder = opt<std::string>(jb, "fireOrder", "turn") == "together" ? "together" : "turn";
        r.openBolt = opt<bool>(jb, "openBolt", false);
        r.holdOpen = opt<bool>(jb, "holdOpen", false);
        if (jb.contains("cylinder") && jb["cylinder"].is_object()) {
            const auto& jc = jb["cylinder"];
            r.cylinder.on = true;
            r.cylinder.chambers = std::clamp(opt<int>(jc, "chambers", 6), 2, 12);
            r.cylinder.indexBy = opt<std::string>(jc, "indexBy", "");
            r.cylinder.stroke = std::clamp(opt<double>(jc, "stroke", 0.0), 0.0, 180.0);
        }
        r.holdAt = opt<double>(jb, "holdAt", 0.0);
        r.holdReleaseMag = opt<bool>(jb, "holdReleaseMag", false);
        r.feedHelp = std::clamp(opt<double>(jb, "feedHelp", 1.0), 0.0, 1.0);
        r.nipple = opt<std::string>(jb, "nipple", "");
        r.venturi = std::max(0.0, opt<double>(jb, "venturi", 0.0));
        if (jb.contains("nippleAt") && jb["nippleAt"].is_array() && jb["nippleAt"].size() >= 2) { r.nippleAt = {jb["nippleAt"][0].get<double>(), jb["nippleAt"][1].get<double>()}; r.nippleSet = true; }
        if (jb.contains("gas") && jb["gas"].is_array())
            for (auto& jg : jb["gas"]) {
                if (!jg.is_object()) continue;
                GasPortDef p;
                p.chamber = std::max(0, opt<int>(jg, "chamber", 0)); p.at = opt<double>(jg, "at", 100.0); p.portDia = opt<double>(jg, "portDia", 2.5);
                p.piston = opt<std::string>(jg, "piston", ""); p.pistonDia = opt<double>(jg, "pistonDia", 12.0);
                p.stroke = opt<double>(jg, "stroke", 8.0); p.dir = opt<double>(jg, "dir", 0.0);
                r.gas.push_back(p);
            }
        if (r.cartImpulse) applyCartridge(r);
    }
    auto readHand = [&](const json& jh, HandHold& h, const char* which) {
        if (!jh.is_object()) return;
        h.elbow = opt<double>(jh, "elbow", 0.0); h.twist = opt<double>(jh, "twist", 0.0); h.dz = opt<double>(jh, "dz", 0.0);
        h.under = opt<bool>(jh, "under", false);
        if (jh.contains("free") && jh["free"].is_array() && jh["free"].size() == 3) {   // placed off the gun
            h.on = false; h.free = true;
            for (int q = 0; q < 3; q++) h.pos[q] = jh["free"][q].get<double>();
            return;
        }
        if (!jh.contains("at") || !jh["at"].is_array()) return;
        h.on = true; h.part = opt<std::string>(jh, "part", ""); h.at = j2v(jh["at"]);
        h.angle = opt<double>(jh, "angle", defaultHandAngle(which));
        if (jh.contains("digits") && jh["digits"].is_array() && jh["digits"].size() == DIGIT_COUNT) {
            h.digitsSet = true;
            for (int k = 0; k < DIGIT_COUNT; k++) {
                auto& q = jh["digits"][k];
                if (!q.is_array() || q.size() < 4) { h.digitsSet = false; break; }
                for (int s = 0; s < 3; s++) h.digits[k].bend[s] = q[s].get<double>();
                h.digits[k].spread = q[3].get<double>();
                h.digits[k].oppose = q.size() > 4 ? q[4].get<double>() : 0.0;
            }
        }
    };
    if (o.contains("pose") && o["pose"].is_object()) {
        auto& P = o["pose"];
        if (P.contains("firing")) readHand(P["firing"], d.pose.firing, "firing");
        if (P.contains("support")) readHand(P["support"], d.pose.support, "support");
        if (P.contains("butt")) readHand(P["butt"], d.pose.butt, "butt");
        for (int h = 0; h < HOLD_COUNT; h++) {
            if (!P.contains(holdKey(h)) || !P[holdKey(h)].is_object()) continue;
            auto& jh = P[holdKey(h)];
            BodyHold& b = d.pose.hold[h];
            b.set = true;
            if (jh.contains("eye")) b.eye = j2v(jh["eye"]);
            b.eyeZ = opt<double>(jh, "eyeZ", 0.0); b.yaw = opt<double>(jh, "yaw", 0.0); b.tilt = opt<double>(jh, "tilt", 0.0);
            if (jh.contains("pocket") && jh["pocket"].is_array() && jh["pocket"].size() == 3)
                for (int q = 0; q < 3; q++) b.pocket[q] = jh["pocket"][q].get<double>();
        }
    }
    if (o.contains("npcGun") && o["npcGun"].is_object()) {
        auto& g = o["npcGun"];
        d.npcGun.on = true;
        d.npcGun.rpm = std::clamp(opt<double>(g, "rpm", 300.0), 1.0, 3000.0);
        d.npcGun.burst = std::clamp(opt<int>(g, "burst", 1), 1, 50);
        d.npcGun.spread = std::clamp(opt<double>(g, "spread", 2.0), 0.0, 45.0);
        d.npcGun.damage = std::clamp(opt<double>(g, "damage", 0.0), 0.0, 1000.0);
    }
    if (o.contains("energy") && o["energy"].is_object()) {
        auto& je = o["energy"];
        auto& e = d.energy;
        e.on = true;
        e.kind = opt<std::string>(je, "kind", "bolt");
        e.shots = std::clamp(opt<int>(je, "shots", 30), 1, 9999);
        e.rate = std::clamp(opt<double>(je, "rate", 6.0), 0.2, 60.0);
        e.autoFire = opt<bool>(je, "auto", true);
        e.damage = std::clamp(opt<double>(je, "damage", 25.0), 0.0, 10000.0);
        e.speed = std::clamp(opt<double>(je, "speed", 120.0), 5.0, 3000.0);
        e.spread = std::clamp(opt<double>(je, "spread", 0.4), 0.0, 45.0);
        e.pellets = std::clamp(opt<int>(je, "pellets", 6), 1, 40);
        e.color = opt<unsigned>(je, "color", 0x30C0FFFFu);
        e.power = opt<std::string>(je, "power", "battery");
        e.battery = opt<std::string>(je, "battery", "");
        e.socketDeg = opt<double>(je, "socketDeg", 270.0);
        e.swapTime = std::clamp(opt<double>(je, "swapTime", 1.2), 0.1, 10.0);
        e.recharge = std::clamp(opt<double>(je, "recharge", 4.0), 0.0, 500.0);
        e.cutout = opt<bool>(je, "cutout", true);
        e.slugGrams = std::clamp(opt<double>(je, "slugGrams", 10.0), 0.5, 5000.0);
        e.shotKJ = std::clamp(opt<double>(je, "shotKJ", 40.0), 0.1, 100000.0);
        e.batteryKJ = std::clamp(opt<double>(je, "batteryKJ", 600.0), 0.1, 1e7);
    }
    if (o.contains("attachment") && o["attachment"].is_object()) {
        auto& ja = o["attachment"];
        auto& a = d.attach;
        a.on = true;
        a.job = opt<std::string>(ja, "job", "other");
        a.mount = opt<std::string>(ja, "mount", "Picatinny");
        a.clamp = std::clamp(opt<double>(ja, "clamp", 20.0), 3.0, 600.0);
        a.face = opt<std::string>(ja, "face", "under");
        a.muzzleKind = opt<std::string>(ja, "muzzleKind", "brake");
        if (ja.contains("at") && ja["at"].is_array() && ja["at"].size() == 3) { a.atSet = true; a.at = {ja["at"][0].get<double>(), ja["at"][1].get<double>()}; a.atZ = ja["at"][2].get<double>(); }
        a.stab = std::clamp(opt<double>(ja, "stab", 0.0), 0.0, 1000.0);
        if (ja.contains("beam") && ja["beam"].is_object()) {
            auto& jb = ja["beam"];
            a.beamDeg = std::clamp(opt<double>(jb, "deg", 12.0), 1.0, 120.0);
            a.lumens = std::clamp(opt<double>(jb, "lumens", 600.0), 10.0, 10000.0);
            a.beamColor = opt<unsigned>(jb, "color", 0u);
            auto v2 = [&](const char* k, V2& out) { if (jb.contains(k) && jb[k].is_array() && jb[k].size() == 2) { out = {jb[k][0].get<double>(), jb[k][1].get<double>()}; return true; } return false; };
            a.optic.lensSet = v2("rear", a.optic.rear) && v2("front", a.optic.front);
        }
        if (ja.contains("optic") && ja["optic"].is_object()) {
            auto& jo = ja["optic"];
            auto& op = a.optic;
            op.kind = opt<std::string>(jo, "kind", "reflex");
            op.mag = std::clamp(opt<double>(jo, "mag", 1.0), 1.0, 60.0);
            op.magMax = std::clamp(opt<double>(jo, "magMax", 0.0), 0.0, 60.0);
            op.eyeRelief = std::clamp(opt<double>(jo, "eyeRelief", 80.0), 0.0, 600.0);
            op.objective = std::clamp(opt<double>(jo, "objective", 40.0), 5.0, 120.0);
            op.ffp = opt<bool>(jo, "ffp", false);
            op.color = opt<unsigned>(jo, "color", 0xE8302AFFu);
            op.lit = opt<bool>(jo, "lit", true);
            auto v2 = [&](const char* k, V2& out) { if (jo.contains(k) && jo[k].is_array() && jo[k].size() == 2) { out = {jo[k][0].get<double>(), jo[k][1].get<double>()}; return true; } return false; };
            op.lensSet = v2("rear", op.rear) && v2("front", op.front);
            if (jo.contains("reticle") && jo["reticle"].is_array())
                for (auto& jm : jo["reticle"]) {
                    if (!jm.is_array() || jm.size() != 6) continue;
                    ReticleMark m{jm[0].get<int>(), jm[1].get<double>(), jm[2].get<double>(), jm[3].get<double>(), jm[4].get<double>(), jm[5].get<double>()};
                    op.reticle.push_back(m);
                }
        }
    }
    if (o.contains("anims") && o["anims"].is_object())
        for (auto& [slot, ks] : o["anims"].items()) {
            if (!ks.is_array()) continue;
            Animation a;
            for (auto& jk : ks) {
                if (!jk.is_object()) continue;
                AnimKey k;
                k.t = std::max(0.0, opt<double>(jk, "t", 0.0));
                if (jk.contains("firing")) readHand(jk["firing"], k.firing, "firing");
                if (jk.contains("support")) readHand(jk["support"], k.support, "support");
                k.gripF = opt<bool>(jk, "gripF", false); k.gripS = opt<bool>(jk, "gripS", false);
                k.event = opt<std::string>(jk, "event", "");
                k.turn = opt<double>(jk, "turn", -1.0);
                if (jk.contains("gun") && jk["gun"].is_array() && jk["gun"].size() == 6)
                    for (int q = 0; q < 6; q++) k.gun[q] = jk["gun"][q].get<double>();
                a.keys.push_back(k);
            }
            std::stable_sort(a.keys.begin(), a.keys.end(), [](const AnimKey& x, const AnimKey& y) { return x.t < y.t; });
            if (!a.keys.empty()) d.anims[slot] = a;
        }
    if (!(o.contains("pose") && o["pose"].is_object()) && o.contains("grips") && o["grips"].is_array()) {  // grip markers (dev22-23): the first of each kind
        for (auto& jg : o["grips"]) {
            if (!jg.is_object()) continue;
            std::string k = opt<std::string>(jg, "kind", "firing");
            HandHold& h = k == "support" ? d.pose.support : k == "shoulder" ? d.pose.butt : d.pose.firing;
            if (!h.on) {
                readHand(jg, h, k == "shoulder" ? "butt" : k.c_str());
                double a = std::fmod(std::fabs(h.angle), 180.0);
                if (k == "support" && (a < 45 || a > 135)) h.under = true;   // (0.8.20: knuckles at the top, clear of the sights)
            }
        }
    }
    for (auto& b : d.bodies) if (b.gen.on) b.gen.pts0 = b.pts;   // as fitted (or as reshaped): a later change is the player's
    out = d;
    return true;
}

double boltUnlockDeg(const BodyDef& d) {
    // designed lugs leave their seats once they've turned their own width (and a little); without, most of the way up
    if (d.lugs.on) return d.lugs.width + 3;
    return std::fabs(d.rollMax - d.rollMin) * 0.8;
}
double materialStrengthMPa(const std::string& m) {
    if (m == "" || m == "steel") return 900;      // a hardened bolt steel
    if (m == "iron") return 250;
    if (m == "brass") return 200;
    if (m == "aluminum") return 120;
    if (m == "copper") return 210;
    if (m == "bronze") return 350;
    if (m == "gunmetal") return 300;
    if (m == "alloy") return 420;
    if (m == "wood") return 35;
    if (m == "polymer") return 80;
    if (m == "rubber") return 10;
    if (m == "glass") return 40;
    if (m == "clear") return 60;
    if (m == "titanium") return 950;
    if (m == "ceramic") return 400;
    if (m == "graphene") return 1200;
    if (m == "tungsten") return 1500;
    if (m == "phasechange") return 60;
    if (m == "superconductor") return 300;
    if (m == "carbon") return 600;
    return 900;
}
double lugStrength(const Design& d, const BodyDef& b, std::string* why) {
    if (!b.lugs.on) return 0;
    const auto& L = b.lugs;
    // the shot's push on the bolt face at its peak (about 3.5 times the average the bench uses over the push)
    const BreechDef& br = d.breech;
    double push = std::max(1.0, br.impulse / (std::max(0.05, br.dur) / 1000) * 3.5);   // N
    double r = b.thick / 2;                                    // the bolt's radius
    double arc = (r + L.height / 2) * L.width * PI_ / 180;     // each lug's width round the bolt, mm
    double sigma = materialStrengthMPa(b.material);            // N per mm^2
    double shear = 0.6 * sigma * L.count * L.length * arc;     // sheared off at their roots
    double bear = sigma * L.count * L.height * arc;            // crushed on their faces
    double hold = std::min(shear, bear);
    if (why) {
        char t[200];
        std::snprintf(t, sizeof t, "The shot pushes the bolt back with about %.1f kN; its lugs hold %.1f kN before they %s.", push / 1000, hold / 1000,
                      bear < shear ? "crush (taller lugs hold more)" : "shear off (longer or wider lugs hold more)");
        *why = t;
    }
    return hold / push;
}
std::string boltActionKind(const Design& d, int i) {
    if (i < 0 || i >= (int)d.bodies.size()) return "fixed";
    const BodyDef& b = d.bodies[i];
    if (b.fixed) return "fixed";
    int tracks = 0;
    for (auto& j : d.joints) if (j.type == "track" && j.a == b.id) tracks++;
    if (b.rollOn) {
        for (auto& j : d.joints) if (j.type == "cam" && j.a == b.id) return "straight";
        return "turn";
    }
    if (tracks >= 2) return "tilt";
    return "slide";
}
namespace {
std::string freshId(const Design& d, const std::string& base) {
    std::string id = base;
    for (int n = 2; d.bodyIndex(id) >= 0; n++) id = base + "_" + std::to_string(n);
    return id;
}
void boltBounds(const BodyDef& b, double& x0, double& x1, double& y0, double& y1) {
    x0 = y0 = 1e9; x1 = y1 = -1e9;
    for (auto& p : b.pts) { x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); y0 = std::min(y0, p.y); y1 = std::max(y1, p.y); }
}
JointDef* trackOf(Design& d, const std::string& id) {
    for (auto& j : d.joints) if (j.type == "track" && j.a == id) return &j;
    return nullptr;
}
// undo any earlier straight pull or tilting bolt made from this bolt: its body and handle part, the extra joints
void unmakeBolt(Design& d, BodyDef& b) {
    std::string carrier;
    for (auto& j : d.joints) if ((j.type == "cam" && j.a == b.id) || (j.type == "track" && j.a == b.id && j.b != "world" && d.bodyIndex(j.b) >= 0 &&
                                    d.bodies[d.bodyIndex(j.b)].name == "Bolt body")) carrier = j.b;
    for (auto& j : d.joints) if (j.type == "track" && j.a == b.id && d.bodyIndex(j.b) >= 0 && d.bodies[d.bodyIndex(j.b)].name == "Operating handle") carrier = j.b;
    if (!carrier.empty()) {
        bool own = false;   // (the bolt keeps its own track; if it hasn't one, it takes the body's)
        for (auto& j : d.joints) if (j.type == "track" && j.a == b.id && j.b != carrier) own = true;
        if (!own)
            for (auto& j : d.joints) if (j.type == "track" && j.a == carrier && (j.b == "world" || (d.bodyIndex(j.b) >= 0 && d.bodies[d.bodyIndex(j.b)].fixed))) {
                JointDef t = j; t.a = b.id; d.joints.push_back(t); break;
            }
        for (size_t k = d.joints.size(); k-- > 0;) if (d.joints[k].a == carrier || d.joints[k].b == carrier) d.joints.erase(d.joints.begin() + k);
        int ci = d.bodyIndex(carrier);
        if (ci >= 0) { if (b.handle <= 0) b.handle = d.bodies[ci].handle; d.bodies.erase(d.bodies.begin() + ci); }
    }
    for (size_t k = d.joints.size(); k-- > 0;) if (d.joints[k].a == b.id && d.joints[k].type == "cam") d.joints.erase(d.joints.begin() + k);
    // a tilting bolt's second track goes; its first one is straight again
    int seen = 0;
    for (size_t k = 0; k < d.joints.size(); k++)
        if (d.joints[k].type == "track" && d.joints[k].a == b.id) {
            if (seen++ > 0) { d.joints.erase(d.joints.begin() + k); k--; }
        }
}
}  // namespace
std::string makeTurnBolt(Design& d, int i) {
    if (i < 0 || i >= (int)d.bodies.size()) return "Pick the bolt first.";
    BodyDef& b = d.bodies[i];
    if (b.fixed) return "A fixed part can't open: untick Fixed first.";
    int bi = i; std::string id = b.id;
    unmakeBolt(d, b);
    bi = d.bodyIndex(id);
    BodyDef& c = d.bodies[bi];
    c.rollOn = true;
    if (std::fabs(c.rollMax - c.rollMin) < 1) { c.rollMin = 0; c.rollMax = 90; }
    if (c.handle <= 0) c.handle = 30;
    if (c.ctrl == "handle") c.ctrl = "none";
    if (!trackOf(d, c.id)) return "It turns now; give it a track to slide on (How it moves > Slides) so it can be drawn back.";
    return "";
}
std::string makeStraightPull(Design& d, int i, double camLen) {
    camLen = std::max(camLen, 8.0);
    if (i < 0 || i >= (int)d.bodies.size()) return "Pick the bolt first.";
    if (d.bodies[i].fixed) return "A fixed part can't open: untick Fixed first.";
    std::string id = d.bodies[i].id;
    unmakeBolt(d, d.bodies[i]);
    int bi = d.bodyIndex(id);
    JointDef* tr = trackOf(d, id);
    if (!tr || tr->path.size() < 2) return "Put the bolt on a track first (How it moves > Slides): the bolt body rides on it.";
    BodyDef& b = d.bodies[bi];
    b.rollOn = true;
    if (std::fabs(b.rollMax - b.rollMin) < 1) { b.rollMin = 0; b.rollMax = 45; }
    double x0, x1, y0, y1;
    boltBounds(b, x0, x1, y0, y1);
    const BreechDef& br = d.breech;
    const double fwd = br.on && br.muzzle.x < br.face.x ? -1 : 1;
    const double yc = (y0 + y1) / 2, r = (y1 - y0) / 2, len = x1 - x0;
    // the bolt body: a sleeve over the back of the bolt, with the handle; it slides on the bolt's old track
    BodyDef c;
    c.id = freshId(d, b.id + "_body"); c.name = "Bolt body";
    c.layer = "none";   // (it carries the head by its joints; nothing to bump into)
    c.color = b.color; c.material = b.material; c.edLayer = b.edLayer;
    double back = fwd > 0 ? x0 : x1, cl = std::max(30.0, len * 0.55);
    double a0 = back - fwd * 12, a1 = back + fwd * cl;
    c.pts = {{std::min(a0, a1), yc - r * 1.3}, {std::max(a0, a1), yc - r * 1.3}, {std::max(a0, a1), yc + r * 1.3}, {std::min(a0, a1), yc + r * 1.3}};
    c.thick = b.thick * 1.3; c.z = b.z;
    c.mass = b.mass > 0 ? b.mass * 0.7 : 0;
    c.damp = 40;   // (worked by hand: it stays where the hand leaves it, it isn't shoved about by the head's cam)
    c.handle = b.handle > 0 ? b.handle : 30; b.handle = 0;
    c.handleShape = b.handleShape; c.handleKnob = b.handleKnob; c.handleColor = b.handleColor; c.knobSize = b.knobSize; c.handleRest = 0;
    c.handleAt = 0.35;
    c.ctrl = "handle"; c.ctrlPt = {back + fwd * cl * 0.35, yc}; c.ctrlDir = fwd > 0 ? 180 : 0;
    JointDef ct = *tr; ct.a = c.id;   // the body rides on a track of its own, alongside the bolt's (the head keeps its own: the receiver guides it)
    {   // anchored at its own middle (a track held far from a part's middle, with its turn locked, creeps along), and long
        // enough that the head, a slot's length behind it, still travels the whole way
        V2 m{(a0 + a1) / 2, yc}, sh{m.x - ct.p.x, m.y - ct.p.y};
        ct.p = m;
        for (auto& q : ct.path) { q.x += sh.x; q.y += sh.y; }
        auto far = std::min_element(ct.path.begin(), ct.path.end(), [&](const V2& u, const V2& v) { return u.x * fwd < v.x * fwd; });
        far->x -= fwd * camLen;
    }
    JointDef ht; ht.type = "track"; ht.a = b.id; ht.b = c.id; ht.p = {(x0 + x1) / 2, yc};
    // (how far the head can run ahead of its body; a millimetre of slack behind where it sits, so the head settling on
    // its lugs doesn't ratchet the body back)
    ht.path = {{ht.p.x - fwd * 1.0, yc}, {ht.p.x + fwd * camLen, yc}}; ht.lockRot = false;
    JointDef cam; cam.type = "cam"; cam.a = b.id; cam.b = c.id; cam.p = ht.p;
    const double th = b.rollMax - b.rollMin;
    // (a dwell first: the body's first 4 mm leave the head locked, so a body nudged off home doesn't start turning it)
    cam.table = {{-fwd * 2.0, b.rollMin}, {fwd * std::min(4.0, camLen * 0.35), b.rollMin}, {fwd * camLen, b.rollMin + th}};
    if (fwd < 0) std::reverse(cam.table.begin(), cam.table.end());
    d.bodies.push_back(c);
    d.joints.push_back(ct);
    d.joints.push_back(ht);
    d.joints.push_back(cam);
    return "";
}
std::string makeTiltingBolt(Design& d, int i, double rise) {
    if (i < 0 || i >= (int)d.bodies.size()) return "Pick the bolt first.";
    if (d.bodies[i].fixed) return "A fixed part can't open: untick Fixed first.";
    std::string id = d.bodies[i].id;
    unmakeBolt(d, d.bodies[i]);
    int bi = d.bodyIndex(id);
    JointDef* tr = trackOf(d, id);
    if (!tr || tr->path.size() < 2) return "Put the bolt on a track first (How it moves > Slides).";
    BodyDef& b = d.bodies[bi];
    b.rollOn = false;
    double x0, x1, y0, y1;
    boltBounds(b, x0, x1, y0, y1);
    const BreechDef& br = d.breech;
    const double fwd = br.on && br.muzzle.x < br.face.x ? -1 : 1;
    const double yc = (y0 + y1) / 2, len = x1 - x0;
    double pmin = 1e9, pmax = -1e9;
    for (auto& p : tr->path) { pmin = std::min(pmin, p.x - tr->p.x); pmax = std::max(pmax, p.x - tr->p.x); }
    const double stroke = pmax - pmin;
    const std::string rcv = tr->b;
    // its front rides straight along the bore (free to tip); its back drops into a notch in the receiver at home and is
    // lifted out of it by a slot in the operating handle as that's drawn back, before the handle takes the bolt along
    // (it tips about its face: a pivot further back dips the face into the chamber's edge as the back lifts)
    V2 pf{fwd > 0 ? x1 - 1.5 : x0 + 1.5, yc}, pr{fwd > 0 ? x0 + len * 0.12 : x1 - len * 0.12, yc};
    tr->p = pf; tr->lockRot = false;
    tr->path = {{pf.x - fwd * (stroke + rise * 2), pf.y}, pf};
    const double camLen = rise * 2.5;
    JointDef rt; rt.type = "track"; rt.a = b.id; rt.b = rcv; rt.p = pr; rt.lockRot = false;
    rt.path = {{pr.x - fwd * (stroke + rise * 2), pr.y - rise}, {pr.x, pr.y - rise}, pr};   // back along the top, then down the notch
    // the handle: a slide along the bolt's back on its own straight track, the bolt's back pin in its slanted slot
    BodyDef h;
    h.id = freshId(d, b.id + "_handle"); h.name = "Operating handle";
    h.layer = "none"; h.color = b.color; h.material = b.material; h.edLayer = b.edLayer;
    double hb = pr.x - fwd * 18, hf = pr.x + fwd * 30;
    h.pts = {{std::min(hb, hf), yc - 5}, {std::max(hb, hf), yc - 5}, {std::max(hb, hf), yc + 5}, {std::min(hb, hf), yc + 5}};
    h.thick = b.thick + 4; h.z = b.z; h.damp = 40;
    h.handle = b.handle > 0 ? b.handle : 28; b.handle = 0;
    h.handleShape = "straight"; h.handleKnob = b.handleKnob; h.handleColor = b.handleColor; h.handleRest = 0; h.handleAt = 0.2;
    h.ctrl = "handle"; h.ctrlPt = {hb + fwd * 8, yc}; h.ctrlDir = fwd > 0 ? 180 : 0;
    JointDef ht; ht.type = "track"; ht.a = h.id; ht.b = rcv; ht.p = {(hb + hf) / 2, yc}; ht.lockRot = true;
    ht.path = {{ht.p.x - fwd * (stroke + camLen + rise * 2), yc}, ht.p};
    JointDef sl; sl.type = "track"; sl.a = b.id; sl.b = h.id; sl.p = pr; sl.lockRot = false;
    sl.path = {pr, {pr.x + fwd * camLen, pr.y - rise}};   // the handle drawn back: the pin climbs its slot
    d.bodies.push_back(h);
    d.joints.push_back(rt);
    d.joints.push_back(ht);
    d.joints.push_back(sl);
    return "";
}
double groundLevelMM(const Design& d) {
    double y1 = 60, extra = 0;
    for (auto& b : d.bodies) for (auto& p : outlineOf(b)) y1 = std::max(y1, p.y);
    for (auto& j : d.joints) {
        if (j.type != "magwell" || j.path.size() < 2) continue;
        for (auto& b : d.bodies) {
            if (b.id != j.a) continue;
            double ymax = -1e9;
            for (auto& p : outlineOf(b)) ymax = std::max(ymax, p.y);
            double dropBottom = ymax + (j.path.back().y - j.path.front().y);
            extra = std::max(extra, dropBottom - y1);
        }
    }
    return y1 + std::max(0.0, extra) + 45;
}

// ---------------------------------------------------------------- presets (schematic, not copies of real parts)
#include "presets.inc"

const std::vector<PresetInfo>& presetList() {
    static std::vector<PresetInfo> v = [] {
        std::vector<PresetInfo> l;
        // (0.9.11, the owner's: "delete all the starter guns from the game") no example guns are offered anywhere: only
        // the blank frame a new design starts from. (The examples stay in the code for the tests' measurements and the
        // lessons' demonstrations; nothing lists them.)
        for (auto& p : PRESETS) if (std::string(p.key) == "blank") l.push_back({p.key, p.label});
        return l;
    }();
    return v;
}

// (tests and screenshots) a plain tube for a heavy round: a smooth barrel, a grip under it, the built-in trigger and
// hammer, its back open as wide as the round (so it loads from behind and vents there)
static Design plainLauncher(const std::string& round) {
    Design d;
    Cartridge c = cartridgePresets()[0];
    for (auto& k : cartridgePresets()) if (k.name == round) c = k;
    d.name = "Test launcher (" + c.name + ")";
    double len = std::max(600.0, c.oal * 2.2);
    BodyDef t = makeBarrelPart({0, 0}, {len, 0}, c, 1);
    t.id = "tube"; t.name = "Tube"; t.fixed = true;
    d.bodies.push_back(t);
    double r = c.headDia() / 2 + 4;
    BodyDef g; g.id = "grip"; g.name = "Grip"; g.fixed = true; g.thick = 30; g.material = "polymer";
    double gx = len * 0.35;
    g.pts = {{gx - 20, -r + 2}, {gx + 25, -r + 2}, {gx + 10, -r - 110}, {gx - 30, -r - 110}};
    fixShape(g); d.bodies.push_back(g);
    syncBarrels(d);
    d.breech.breech = "tube"; d.breech.chamber = "tube";
    d.breech.ignition = "button"; d.breech.hammer = "hammer"; d.breech.fireMode = "semi";
    d.breech.venturi = c.headDia() + 0.5;
    applyCartridge(d.breech);
    return d;
}

Design loadPreset(const std::string& key) {
    if (key.rfind("launcher:", 0) == 0) return plainLauncher(key.substr(9));
    if (key.rfind("energyfrom:", 0) == 0) return energyFromGun(loadPreset(key.substr(11)));   // (tests and screenshots) a gun made into an energy weapon
    if (key.rfind("energy", 0) == 0) {   // (tests and screenshots) the starting energy weapon, "energy:plasma" of a kind
        Design d = newEnergyWeapon();
        if (key.size() > 7) { energyKindDefaults(d.energy, key.substr(7)); d.energy.battery = "battery"; }
        if (key == "energy:rail") d = newRailgun();
        return d;
    }
    if (key == "rotbarrel") {
        // the blowback pistol with its barrel freed: it slides back 5 mm in the frame, a cam in the frame turns it 20
        // degrees after the first 1.5 mm, and its lugs hold it to the slide until it has turned 15 (Steyr-Hahn M1912)
        Design d = loadPreset("blowback");
        int bi = d.bodyIndex("barrel");
        if (bi < 0) return d;
        BodyDef& b = d.bodies[bi];
        b.fixed = false; b.rollOn = true; b.rollMin = 0; b.rollMax = 20; b.mass = 70;
        JointDef t; t.type = "track"; t.a = "barrel"; t.b = "grip_l"; t.p = {105, 20}; t.path = {{100, 20}, {105, 20}}; t.lockRot = true; d.joints.push_back(t);
        JointDef c; c.type = "cam"; c.a = "barrel"; c.b = "grip_l"; c.p = {105, 20}; c.table = {{0, 0}, {-1.5, 0}, {-4.5, 20}}; d.joints.push_back(c);
        JointDef l; l.type = "lug"; l.a = "barrel"; l.b = "slide"; l.unlock = 15; l.blockOpen = true; d.joints.push_back(l);
        d.name = "Rotating-barrel pistol";
        return d;
    }
    if (key == "straightpull" || key == "tiltpull") {
        // the bolt-action rifle, converted the way the Bolt tab does it
        Design d = loadPreset("boltaction");
        if (key == "straightpull") {
            makeStraightPull(d, d.bodyIndex("bolt"));
            d.name = "Straight-pull rifle (turning head)";
            return d;
        }
        // a tilting bolt locks at its back, so the turn bolt's lugs, their shoulders and its stop go; a rib under the
        // head strips each round off the magazine (the lower lug did), and the cocking piece reaches the sear even with
        // the bolt's back lifted
        for (const char* id : {"lug_r", "lug_l", "shoulder_r", "shoulder_l", "boltstop"}) { int k = d.bodyIndex(id); if (k >= 0) d.bodies.erase(d.bodies.begin() + k); }
        for (size_t k = d.joints.size(); k-- > 0;) if (d.joints[k].a.rfind("lug_", 0) == 0) d.joints.erase(d.joints.begin() + k);
        int bi = d.bodyIndex("bolt"), ci = d.bodyIndex("clug");
        if (bi < 0) return d;
        BodyDef rib; rib.id = "rib"; rib.name = "Feed rib"; rib.layer = d.bodies[bi].layer; rib.thick = 5; rib.mass = 6; rib.color = d.bodies[bi].color;
        rib.pts = {{108, 25.5}, {117, 25.5}, {117, 28.5}, {108, 28.5}}; rib.edLayer = d.bodies[bi].edLayer;
        if (d.bodies[bi].weld.empty()) d.bodies[bi].weld = "w-bolt";
        rib.weld = d.bodies[bi].weld;   // (welded to the bolt)
        d.bodies.push_back(rib);
        if (ci >= 0) for (auto& p : d.bodies[ci].pts) if (p.y > 30) p.y += 2.5;
        makeTiltingBolt(d, d.bodyIndex("bolt"));
        d.name = "Straight-pull rifle (tilting bolt)";
        return d;
    }
    const char* src = PRESET_BLANK;
    for (auto& p : PRESETS) if (key == p.key) src = p.json;
    Design d;
    designFromJson(src, d);
    for (size_t i = 0; i < d.bodies.size(); i++)
        if (d.bodies[i].magazine && d.bodies[i].gen.on) generateMagazine(d, (int)i);
    return d;
}

double bucklingSqueeze(double L0, double coilDia, double wire) {
    const double g = 0.385;   // shear over Young's modulus, spring steel
    const double nu = 0.5;    // seating: both ends flat against their parts
    double D = std::max(0.1, coilDia - wire);
    if (L0 <= 0) return 1e9;
    double t = (1 - g) / (0.5 + g) * std::pow(PI_ * D / (nu * L0), 2);
    if (t >= 1) return 1e9;   // short and stout: stable however far it's squeezed
    return L0 * 0.5 / (1 - g) * (1 - std::sqrt(1 - t));
}

double springRodDia(const JointDef& j) {
    double inner = std::max(0.3, j.coilDia - 2 * j.wire);
    return j.rodDia > 0 ? j.rodDia : std::max(0.3, inner - 0.4);
}
double springRodLen(const JointDef& j) {   // unset: a little shorter than the spring as drawn (it has to fit when the action is home)
    if (j.rodLen > 0) return j.rodLen;
    double drawn = std::hypot(j.pb.x - j.pa.x, j.pb.y - j.pa.y);
    return std::max(0.0, std::min(0.9 * j.rest, drawn > 0 ? 0.95 * drawn : 0.9 * j.rest));
}

double springBuckleAt(const JointDef& j, double lenMM) {
    if (!j.guide.empty()) return 1e9;
    if (!j.rod) return bucklingSqueeze(j.rest, j.coilDia, j.wire);
    double L0 = std::max(1e-6, j.rest), L = lenMM > 0 ? std::min(lenMM, L0) : L0;
    double cover = std::min(springRodLen(j), L);
    if (cover >= 0.85 * L) return 1e9;   // the rod fills nearly all of it as it is now
    // the uncovered part is a shorter free column, squeezed by the same share as the whole spring
    double Lf0 = (L - cover) * L0 / L, sk = bucklingSqueeze(Lf0, j.coilDia, j.wire);
    return sk >= 1e8 ? 1e9 : sk * L0 / Lf0;
}

// ---------------------------------------------------------------- tripods
// (0.9.28, the owner's: "over a certain weight and size it should use a tripod and not be fireable from the shoulder")
bool needsTripod(const Design& d, double* kgOut, double* mmOut) {
    if (d.attach.on) return false;
    double kg = 0, x0 = 1e9, x1 = -1e9;
    for (auto& b : d.bodies) {
        double a = 0;
        for (size_t i = 0; i < b.pts.size(); i++) { const V2& p = b.pts[i]; const V2& q = b.pts[(i + 1) % b.pts.size()]; a += p.x * q.y - q.x * p.y; }
        (void)a; kg += roughMassKg(b);
        if (!b.magazine) for (auto& p : b.pts) { x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); }
    }
    double mm = x1 > x0 ? x1 - x0 : 0;
    if (kgOut) *kgOut = kg;
    if (mmOut) *mmOut = mm;
    return kg > TRIPOD_KG || mm > TRIPOD_MM;
}

Design builtinTripod() {
    Design d;
    d.name = "Tripod";
    d.attach.on = true; d.attach.job = "tripod"; d.attach.mount = "Tripod"; d.attach.face = "top";
    d.attach.atSet = true; d.attach.at = {0, 0}; d.attach.atZ = 0;
    d.breech.on = false;
    auto part = [&](const char* id, const char* name, std::vector<V2> pts, double thick, double z, const char* color) {
        BodyDef b; b.id = id; b.name = name; b.pts = pts; b.thick = thick; b.z = z; b.fixed = true; b.color = color; b.weld = "tripod";
        d.bodies.push_back(b);
        return (int)d.bodies.size() - 1;
    };
    auto bar = [](V2 a, V2 b, double w) {   // a straight leg from a to b, w wide
        double dx = b.x - a.x, dy = b.y - a.y, l = std::hypot(dx, dy), nx = -dy / l * w / 2, ny = dx / l * w / 2;
        return std::vector<V2>{{a.x + nx, a.y + ny}, {b.x + nx, b.y + ny}, {b.x - nx, b.y - ny}, {a.x - nx, a.y - ny}};
    };
    part("cradle", "Cradle", {{-80, 0}, {80, 0}, {80, 26}, {-80, 26}}, 46, 0, "#3b4036");
    int pin = part("pintle", "Pintle", {{-13, 26}, {13, 26}, {13, 92}, {-13, 92}}, 26, 0, "#2b2e2a");
    d.bodies[pin].round = true; d.bodies[pin].roundAxis = 1;
    part("hub", "Hub", {{-38, 88}, {38, 88}, {38, 128}, {-38, 128}}, 70, 0, "#3b4036");
    part("front_leg", "Front leg", bar({20, 110}, {390, 850}, 26), 24, 0, "#4a4f44");
    // the back legs splay out to either side: drawn leaning back in the side view and leaned out across the gun
    for (int s : {-1, 1}) {
        int k = part(s < 0 ? "left_leg" : "right_leg", s < 0 ? "Left leg" : "Right leg", bar({-20, 75}, {-330, 880}, 26), 24, s * 150.0, "#4a4f44");
        d.bodies[k].tiltX = s * -21.9;   // (+X leans the top toward +z: the right leg's top comes in toward the hub)
    }
    part("front_foot", "Foot", {{364, 838}, {416, 838}, {416, 852}, {364, 852}}, 40, 0, "#22251f");
    return d;
}
double tripodFootY(const Design& t) {
    double y = -1e9;
    for (auto& b : t.bodies) for (auto& p : b.pts) y = std::max(y, p.y);
    return y > -1e8 ? y : 0;
}
V2 tripodHead(const Design& t) {
    if (t.attach.atSet) return t.attach.at;
    double y = 1e9, x0 = 1e9, x1 = -1e9;   // (worked out: the middle of its top)
    for (auto& b : t.bodies) for (auto& p : b.pts) { y = std::min(y, p.y); x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); }
    return y < 1e8 ? V2{(x0 + x1) / 2, y} : V2{0, 0};
}
V2 gunTripodPoint(const Design& g, double* zOut) {
    for (auto& b : g.bodies)
        for (auto& m : b.mounts) {
            std::string t = m.type; for (auto& c : t) c = (char)std::tolower((unsigned char)c);
            if (t.find("tripod") != std::string::npos) { if (zOut) *zOut = b.z + m.atZ; return m.at; }
        }
    // none: under its balance point, on the bottom of the frame there
    double a = 0, cx = 0;
    for (auto& b : g.bodies) {
        if (b.magazine) continue;
        V2 c = centroidOf(b);
        double ar = 0; for (size_t i = 0; i < b.pts.size(); i++) { const V2& p = b.pts[i]; const V2& q = b.pts[(i + 1) % b.pts.size()]; ar += p.x * q.y - q.x * p.y; }
        double w = std::fabs(ar / 2) * std::max(1.0, b.thick) * densityOf(b);
        a += w; cx += c.x * w;
    }
    cx = a > 0 ? cx / a : 0;
    double y = -1e9;
    for (auto& b : g.bodies) {
        if (b.magazine || !b.fixed) continue;
        auto o = outlineOf(b);
        for (size_t i = 0; i < o.size(); i++) {   // the frame's lowest edge over that point
            V2 p = o[i], q = o[(i + 1) % o.size()];
            if ((p.x - cx) * (q.x - cx) > 0 || std::fabs(q.x - p.x) < 1e-9) continue;
            y = std::max(y, p.y + (q.y - p.y) * (cx - p.x) / (q.x - p.x));
        }
    }
    if (y < -1e8) for (auto& b : g.bodies) if (!b.magazine) for (auto& p : b.pts) y = std::max(y, p.y);
    if (zOut) *zOut = 0;
    return {cx, y > -1e8 ? y : 0};
}

// ---------------------------------------------------------------- attachments
const std::vector<std::string>& attachJobs() {
    static const std::vector<std::string> j = {"optic", "grip", "bipod", "tripod", "bayonet", "light", "laser", "muzzle", "adapter", "stock", "magazine", "other"};
    return j;
}
const char* attachJobName(const std::string& job) {
    if (job == "optic") return "Optic (sight or scope)";
    if (job == "grip") return "Grip or handstop";
    if (job == "bipod") return "Bipod";
    if (job == "tripod") return "Tripod (heavy guns)";
    if (job == "bayonet") return "Bayonet";
    if (job == "light") return "Light";
    if (job == "laser") return "Laser";
    if (job == "muzzle") return "Muzzle device (brake, compensator, suppressor)";
    if (job == "adapter") return "Rail or mount adapter";
    if (job == "stock") return "Stock or brace";
    if (job == "magazine") return "Extended magazine";
    return "Other (just its weight)";
}
std::vector<ReticleMark> defaultReticle(const std::string& kind) {
    std::vector<ReticleMark> r;
    if (kind == "reflex") {   // a 2 MOA dot in a 65 MOA ring
        r.push_back({1, 0, 0, 0, 0, 0.58});
        r.push_back({2, 0, 0, 9.45, 0, 0.3});
    } else {                  // a duplex: thick posts, a thin cross in the middle
        r.push_back({0, -12, 0, -2, 0, 0.6}); r.push_back({0, 2, 0, 12, 0, 0.6}); r.push_back({0, 0, -12, 0, -2, 0.6});
        r.push_back({0, -2, 0, 2, 0, 0.12}); r.push_back({0, 0, -2, 0, 2, 0.12}); r.push_back({0, 0, 2, 0, 12, 0.6});
    }
    return r;
}
unsigned beamColorOf(const AttachDef& a) {
    if (a.beamColor) return a.beamColor;
    return a.job == "laser" ? 0xFF2A1EFFu : 0xFFF2DCFFu;
}
void autoAttach(Design& d) {
    auto& a = d.attach;
    if (!a.on) return;
    double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9, zc = 0, n = 0;
    for (auto& b : d.bodies) {
        for (auto& p : b.pts) { x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); y0 = std::min(y0, p.y); y1 = std::max(y1, p.y); }
        zc += b.z; n++;
    }
    if (n == 0) { x0 = -20; x1 = 20; y0 = -10; y1 = 10; }
    else zc /= n;
    if (!a.atSet) {   // the middle of the side that meets the mount
        if (a.face == "top") a.at = {(x0 + x1) / 2, y0};
        else if (a.face == "rear") a.at = {x0, (y0 + y1) / 2};
        else if (a.face == "front") a.at = {x1, (y0 + y1) / 2};
        else a.at = {(x0 + x1) / 2, y1};
        a.atZ = zc;
    }
    auto& op = a.optic;
    if (!op.lensSet) {   // through the longest part (a scope's tube, a sight's housing), at its middle height, end to end
        double best = -1, ym = (y0 + y1) / 2;
        for (auto& b : d.bodies) {
            double bx0 = 1e9, bx1 = -1e9, by0 = 1e9, by1 = -1e9;
            for (auto& p : b.pts) { bx0 = std::min(bx0, p.x); bx1 = std::max(bx1, p.x); by0 = std::min(by0, p.y); by1 = std::max(by1, p.y); }
            if (bx1 - bx0 > best + 1e-9) { best = bx1 - bx0; ym = (by0 + by1) / 2; }
        }
        op.rear = {x0, ym}; op.front = {x1, ym};
    }
    if (op.reticle.empty()) op.reticle = defaultReticle(op.kind);
}

// ---------------------------------------------------------------- materials
const std::vector<MaterialInfo>& materials() {
    // density g/cm^3; friction against steel on steel (1); colour; $ per kg of stock; hours to shape against steel
    static const std::vector<MaterialInfo> m = {
        {"steel", "Steel", 7.85, 1.0, "#5d636c", 8, 1.0, "Strong and heavy: barrels, bolts, slides, springs."},
        {"iron", "Iron", 7.2, 1.1, "#4a4c50", 4, 0.9, "Cast iron: cheap and heavy, a little rougher than steel."},
        {"brass", "Brass", 8.5, 0.8, "#b8953e", 14, 0.9, "Heavier than steel, and slides easily on it: bushings, guards, trim."},
        {"aluminum", "Aluminum", 2.7, 1.25, "#b9bec6", 7, 0.8, "A third of steel's weight, but grabs when it rubs (galls)."},
        {"alloy", "Aluminum alloy", 2.81, 1.1, "#3d4148", 16, 0.9, "Aircraft alloy, hard-anodised: light and strong, receivers and rails."},
        {"wood", "Wood", 0.65, 1.3, "#7a5233", 12, 1.3, "Walnut: light, warm, slow to shape. Stocks and grips."},
        {"polymer", "Polymer", 1.4, 0.75, "#232427", 9, 0.6, "Glass-filled nylon: light, slippery, quick to make once moulded."},
        {"rubber", "Rubber", 1.15, 3.0, "#1b1b1c", 6, 0.5, "Grippy and light: recoil pads, grip panels, buffers."},
        {"glass", "Glass", 2.5, 0.9, "#cfe8f0", 20, 1.2, "Clear and hard: lenses, sight windows. See-through when you pick it."},
        {"copper", "Copper", 8.96, 1.2, "#b87333", 10, 0.9, "Soft and heavy, carries heat very well; grabs a little when it rubs. Goes green with age."},
        {"bronze", "Bronze", 8.8, 0.7, "#a8793a", 15, 1.0, "Tin bronze: tough, and slides very easily on steel. Bushings, trigger guards, cannon."},
        {"gunmetal", "Gunmetal", 8.7, 0.75, "#6e6650", 13, 1.0, "Bronze with a little zinc, cast for old cannon and fittings: strong, slippery, and won't rust."},
        {"clear", "Clear polymer", 1.2, 0.8, "#d8dde0", 12, 0.6, "Polycarbonate: tough, light and see-through. Magazines you can see the rounds in."},
        // space-age (0.9.24): for energy weapons, where heat is the whole fight
        {"titanium", "Titanium alloy", 4.43, 1.2, "#8a8f99", 60, 1.4, "Strong as steel at half the weight, and takes heat a little better. Poor at carrying it away.", true},
        {"ceramic", "Ceramic composite", 3.2, 0.9, "#c9c4b8", 90, 1.6, "Silicon carbide: shrugs off heat that melts metal. An emitter made of it can run far hotter before it melts.", true},
        {"graphene", "Graphene composite", 1.7, 0.7, "#2b2d33", 220, 1.2, "Carries heat away better than anything: light fins of it cool a gun fast.", true},
        {"tungsten", "Tungsten", 19.3, 1.0, "#6f7378", 80, 2.0, "Very heavy, melts last of all: an emitter or rails that won't give up.", true},
        {"phasechange", "Phase-change heat sink", 2.0, 1.0, "#7fa8c0", 150, 0.8, "Cells that melt inside as they warm: they soak up huge heat for their weight. Weak, and no good as an emitter.", true},
        {"superconductor", "Superconducting coil", 6.4, 1.0, "#6fd0e0", 400, 1.5, "Railgun magnets that waste almost nothing while cold. Once the gun runs past half heat they stop superconducting.", true},
        {"carbon", "Carbon fibre", 1.6, 0.8, "#1c1e22", 120, 1.0, "Light and stiff: receivers and shrouds. Holds little heat.", true},
    };
    return m;
}
const MaterialInfo& materialOf(const std::string& id) {
    for (auto& x : materials()) if (id == x.id) return x;
    return materials()[0];
}
double densityOf(const BodyDef& b) { return materialOf(b.material).density * 1e-6; }
double boreVolume(const BodyDef& b) {
    if (!b.barrel.on || !b.barrel.weighed || b.pts.size() < 3) return 0;
    Cartridge c = barrelProfileCart(b.barrel);
    double a = roundAxisAngle(b) * PI_ / 180, ux = std::cos(a), uy = std::sin(a), lo = 1e18, hi = -1e18;
    for (auto& p : b.pts) { double s = p.x * ux + p.y * uy; lo = std::min(lo, s); hi = std::max(hi, s); }
    double L = std::max(0.0, hi - lo), bore = b.barrel.muzzle() ? b.barrel.bore : c.bulletDia;
    double ch = b.barrel.muzzle() ? 0 : std::min(L, c.caseLen), hd = std::max(bore, c.headDia());
    return PI_ / 4 * (bore * bore * L + (hd * hd - bore * bore) * ch);
}
double roughMassKg(const BodyDef& b) {
    if (b.mass > 0) return b.mass / 1000;
    double a = 0;
    for (size_t i = 0; i < b.pts.size(); i++) { const V2& p = b.pts[i]; const V2& q = b.pts[(i + 1) % b.pts.size()]; a += p.x * q.y - q.x * p.y; }
    double v = std::fabs(a / 2) * b.thick * (b.round ? PI_ / 4 : 1.0);   // (a turned part fills a quarter-circle less of its box)
    return std::max(v * 0.1, v - boreVolume(b)) * densityOf(b);
}
int wearKind(const std::string& m) {
    if (m == "" || m == "steel" || m == "iron" || m == "tungsten") return 0;
    if (m == "copper" || m == "brass" || m == "bronze" || m == "gunmetal" || m == "superconductor") return 1;
    if (m == "aluminum" || m == "alloy" || m == "titanium") return 2;
    if (m == "wood") return 3;
    if (m == "glass") return 5;
    return 4;
}
double wearFriction(const BodyDef& b) {
    // rust is rough and flaky: a fully rusted steel part grips half again as hard; green copper and dull aluminum a little;
    // grime on wood and plastics a touch
    if (b.wear <= 0) return 1;
    static const double K[6] = {0.6, 0.25, 0.2, 0.1, 0.1, 0.05};
    return 1 + K[wearKind(b.material)] * b.wear;
}

int magStackOf(const BodyDef& b) { return b.magStack ? b.magStack : (b.gen.on ? b.gen.stack : 1); }

bool hasFireControl(const Design& d, std::string* why) {
    if (!d.breech.on || !d.fcgRequired || d.breech.ignition == "striker") return true;
    for (auto& b : d.bodies) if (b.fcg) return true;
    if (why) *why = "No fire control group: tick Fire control on a part (Part tab) (the trigger, say), or draw the trigger, sear and hammer.";
    return false;
}
std::string nextSelector(const BreechDef& b) {
    if (b.selector.empty()) return "";
    auto it = std::find(b.selector.begin(), b.selector.end(), b.fireMode);
    if (it == b.selector.end() || ++it == b.selector.end()) return b.selector.front();
    return *it;
}

EdLayer layerOf(const Design& d, int id) {
    for (auto& l : d.layers) if (l.id == id) return l;
    if (id != 0) for (auto& l : d.layers) if (l.id == 0) return l;   // (a layer that's gone: its parts count as Main)
    return EdLayer();
}
bool partShown(const Design& d, const BodyDef& b) { return d.layers.empty() || layerOf(d, std::max(0, b.edLayer)).visible; }
bool partLocked(const Design& d, const BodyDef& b) { return !d.layers.empty() && layerOf(d, std::max(0, b.edLayer)).locked; }
bool partFaint(const Design& d, const BodyDef& b) { if (d.layers.empty()) return false; const EdLayer& l = layerOf(d, std::max(0, b.edLayer)); return l.visible && l.faint; }
bool partPickable(const Design& d, const BodyDef& b) { return partShown(d, b) && !partLocked(d, b) && !partFaint(d, b); }

void magazineLayer(Design& d) {
    bool any = false;
    for (auto& b : d.bodies) if (b.magazine) { any = true; break; }
    if (!any) return;
    int id = -1;
    for (auto& l : d.layers) if (l.name == "Magazine") { id = l.id; break; }
    if (id < 0) {
        if (d.layers.empty()) d.layers.push_back(EdLayer{});   // (Main)
        id = 1; for (auto& l : d.layers) id = std::max(id, l.id + 1);
        EdLayer l; l.id = id; l.name = "Magazine";
        d.layers.push_back(l);
    }
    for (auto& b : d.bodies) if (b.magazine && b.edLayer == 0) b.edLayer = id;
}

const std::vector<std::string>& energyKinds() { static const std::vector<std::string> k = {"plasma", "bolt", "beam", "scatter", "rail"}; return k; }
const char* energyKindName(const std::string& k) {
    return k == "plasma" ? "Plasma" : k == "beam" ? "Laser beam" : k == "scatter" ? "Scatter" : k == "rail" ? "Railgun" : "Laser bolts";
}
const char* energyKindBlurb(const std::string& k) {
    return k == "plasma" ? "Slow, glowing balls of plasma that hit hard."
         : k == "beam" ? "A steady beam for as long as you hold the trigger: it burns whatever it's on."
         : k == "scatter" ? "A spread of short bolts at once, like a shotgun."
         : k == "rail" ? "Magnets throw a metal slug far faster than any bullet. Hungry for power and very hot: more magnet coils and longer rails make it faster."
         : "Fast streaks of light, one per shot.";
}
void energyKindDefaults(EnergyDef& e, const std::string& k) {
    e.kind = k;
    if (k == "plasma") { e.speed = 45; e.rate = 2.5; e.damage = 60; e.spread = 0.6; e.color = 0x60FF70FF; e.shots = 12; e.autoFire = false; }
    else if (k == "beam") { e.speed = 1000; e.rate = 10; e.damage = 90; e.spread = 0; e.color = 0xFF3030FF; e.shots = 60; e.autoFire = true; }
    else if (k == "rail") { e.speed = 1500; e.rate = 1; e.damage = 0; e.spread = 0.05; e.color = 0x9FD8FFFF; e.shots = 12; e.autoFire = false; e.slugGrams = 10; e.shotKJ = 40; e.batteryKJ = 600; }
    else if (k == "scatter") { e.speed = 140; e.rate = 1.5; e.damage = 12; e.spread = 4; e.pellets = 8; e.color = 0xFFA030FF; e.shots = 8; e.autoFire = false; }
    else { e.speed = 160; e.rate = 7; e.damage = 22; e.spread = 0.4; e.color = 0x30C0FFFF; e.shots = 30; e.autoFire = true; }
}

Design newEnergyWeapon() {
    Design d;
    d.name = "New energy weapon";
    d.fcgRequired = false;
    auto part = [&](const char* id, const char* name, std::vector<V2> pts, double thick, const char* color, const char* weld) {
        BodyDef b; b.id = id; b.name = name; b.pts = pts; b.thick = thick; b.z = 0; b.fixed = true; b.color = color; b.weld = weld;
        b.material = "polymer";
        d.bodies.push_back(b);
        return (int)d.bodies.size() - 1;
    };
    part("receiver", "Receiver", {{0, 30}, {250, 30}, {262, 42}, {262, 68}, {0, 68}}, 34, "#3a4250", "body");
    int em = part("emitter", "Emitter", {{262, 42}, {350, 44}, {350, 56}, {262, 58}}, 22, "#9aa4b4", "body");
    d.bodies[em].material = "alloy";
    int co = part("coil", "Coil", {{280, 40}, {300, 40}, {300, 60}, {280, 60}}, 28, "#30c0ff", "body");
    d.bodies[co].material = "alloy";
    int fins = part("fins", "Cooling fins", {{200, 22}, {258, 22}, {258, 30}, {200, 30}}, 30, "#8c949e", "body");   // (heat: the fight)
    d.bodies[fins].material = "aluminum"; d.bodies[fins].heatSink = true;
    part("grip", "Grip", {{40, 68}, {72, 68}, {60, 140}, {26, 140}}, 30, "#22262e", "body");
    int bat = part("battery", "Battery", {{100, 68}, {150, 68}, {150, 118}, {100, 118}}, 26, "#d0a030", "");
    d.bodies[bat].fixed = false;   // (it slides out of its socket on a swap: looks only)
    int ctr = part("counter", "Ammo counter", {{150, 20}, {205, 20}, {205, 30}, {150, 30}}, 20, "#101418", "body");
    d.bodies[ctr].counter = true;
    d.breech.on = true;   // (only its face and muzzle points: where the shots leave from and which way)
    d.breech.hasFace = true; d.breech.hasMuzzle = true;
    d.breech.face = {60, 50}; d.breech.muzzle = {350, 50};
    d.breech.breech = "receiver"; d.breech.chamber = "emitter";   // (the emitter takes the heat: its material sets the melting point)
    d.energy.on = true;
    energyKindDefaults(d.energy, "bolt");
    d.energy.battery = "battery";
    return d;
}

Design newRailgun() {
    Design d;
    d.name = "New railgun";
    d.fcgRequired = false;
    auto part = [&](const char* id, const char* name, std::vector<V2> pts, double thick, const char* color, const char* mat, double z = 0) {
        BodyDef b; b.id = id; b.name = name; b.pts = pts; b.thick = thick; b.z = z; b.fixed = true; b.color = color; b.weld = "body";
        b.material = mat;
        d.bodies.push_back(b);
        return (int)d.bodies.size() - 1;
    };
    part("receiver", "Receiver", {{0, 30}, {300, 30}, {300, 78}, {0, 78}}, 44, "#2c3138", "carbon");
    part("stock", "Stock", {{-260, 40}, {0, 36}, {0, 76}, {-240, 110}, {-260, 110}}, 36, "#1d2026", "carbon");
    part("grip", "Grip", {{90, 78}, {124, 78}, {112, 150}, {78, 150}}, 30, "#1d2026", "polymer");
    int rt = part("railtop", "Top rail", {{300, 42}, {900, 42}, {900, 50}, {300, 50}}, 26, "#b0703a", "tungsten");
    int rb = part("railbottom", "Bottom rail", {{300, 58}, {900, 58}, {900, 66}, {300, 66}}, 26, "#b0703a", "tungsten");
    (void)rt; (void)rb;
    for (int i = 0; i < 6; i++) {   // the magnet coils along the rails
        double x = 330 + i * 95;
        std::string id = "magnet" + std::to_string(i + 1), nm = "Magnet coil " + std::to_string(i + 1);
        BodyDef b; b.id = id; b.name = nm; b.pts = {{x, 32}, {x + 50, 32}, {x + 50, 76}, {x, 76}}; b.thick = 48; b.fixed = true;
        b.color = "#2fb6d8"; b.weld = "body"; b.material = "superconductor"; b.magnet = true;
        d.bodies.push_back(b);
    }
    int fins = part("fins", "Cooling fins", {{300, 20}, {620, 20}, {620, 30}, {300, 30}}, 36, "#8c949e", "aluminum");
    d.bodies[fins].heatSink = true;
    int bat = part("battery", "Capacitor bank", {{150, 78}, {280, 78}, {280, 130}, {150, 130}}, 40, "#d0a030", "alloy");
    d.bodies[bat].fixed = false; d.bodies[bat].weld = "";
    int ctr = part("counter", "Ammo counter", {{180, 18}, {260, 18}, {260, 30}, {180, 30}}, 24, "#101418", "polymer");
    d.bodies[ctr].counter = true;
    d.breech.on = true; d.breech.hasFace = true; d.breech.hasMuzzle = true;
    d.breech.face = {300, 54}; d.breech.muzzle = {900, 54};
    d.breech.breech = "receiver"; d.breech.chamber = "railtop";
    d.energy.on = true;
    energyKindDefaults(d.energy, "rail");
    d.energy.battery = "battery";
    return d;
}

Design energyFromGun(const Design& g) {
    Design d = g;
    syncBarrels(d);   // (a gun drawn with barrels: its bore from them)
    auto& br = d.breech;
    double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
    for (auto& b : d.bodies) for (auto& p : b.pts) { x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); y0 = std::min(y0, p.y); y1 = std::max(y1, p.y); }
    if (!br.hasFace || !br.hasMuzzle) {   // no bore placed: along the top third of the gun, front to back
        double y = y0 + (y1 - y0) * 0.3;
        br.face = {x0 + (x1 - x0) * 0.3, y}; br.muzzle = {x1, y};
    }
    br.on = true; br.hasFace = true; br.hasMuzzle = true;
    if (d.bodyIndex(br.chamber) < 0 && !d.bodies.empty()) br.chamber = d.bodies[0].id;
    if (d.bodyIndex(br.breech) < 0) br.breech = br.chamber;
    br.more.clear(); br.cylinder.on = false;
    d.fcgRequired = false;
    d.energy = EnergyDef{};
    d.energy.on = true;
    energyKindDefaults(d.energy, "bolt");
    d.energy.power = "internal";
    for (auto& b : d.bodies) {
        b.barrel.on = false;   // (no bore or rifling cut: it's an emitter now)
        if (b.magazine) {      // the first magazine becomes the battery, the rest just looks
            if (d.energy.battery.empty()) { d.energy.battery = b.id; d.energy.power = "battery"; d.energy.shots = std::max(10, b.magCap); }
            b.magazine = false; b.gen.on = false; b.roundPath.clear(); b.feedPawl.clear();
            b.fixed = false;
        }
    }
    std::string n = d.name.empty() ? "Gun" : d.name;
    d.name = n + " (energy)";
    return d;
}
