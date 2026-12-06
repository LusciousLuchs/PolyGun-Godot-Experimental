// Gunsmith3D - the Engrave tool: an engraving pen for drawing lines and writing text on any part's surface. Looks only:
// engravings never change how a part moves or collides. They go with their part (see followMarks).
#include "app/engrave.hpp"
#include "app/app.hpp"
#include "app/carvetool.hpp"
#include "app/view.hpp"
#include "app/gfx.hpp"
#include "app/render.hpp"
#include "app/energy.hpp"
#include "solver.hpp"
#include "heat.hpp"
#include "raymath.h"
#include "rlgl.h"
#include <algorithm>
#include <cmath>

namespace {
// a surface point the mouse is over, on the selected part (or any part: `any`), in design mm
bool surfaceAt(int& body, P3d& p, P3d& n) {
    Vector3 wp, wn;
    if (!carvePick(body, wp, wn)) return false;
    const BodyDef& d = A.design.bodies[body];
    p = {wp.x / U, -wp.y / U, (wp.z - bodyZ(body)) / U + d.z};
    n = {wn.x, -wn.y, wn.z};
    return true;
}
double dist(P3d a, P3d b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }
bool selectedPart() { return A.sel.kind == 1 && A.sel.idx >= 0 && A.sel.idx < (int)A.design.bodies.size(); }
void finishLine() {
    if (A.engraving && A.engraveBody >= 0 && A.engraveBody < (int)A.design.bodies.size() && A.engraveCur.pts.size() >= 2) {
        auto& b = A.design.bodies[A.engraveBody];
        if (b.marks.empty()) { b.markRef = b.pts; b.markRefZ = b.z; b.markRefThick = b.thick; }
        b.marks.push_back(A.engraveCur);
    }
    A.engraveCur = MarkDef();
    A.engraving = false;
}
MarkDef textMark(P3d p, P3d n) {
    MarkDef m;
    m.pts = {p}; m.n = {n};
    m.text = A.engraveText; m.size = A.engraveSize; m.width = A.engraveWidth; m.color = A.engraveColor;
    m.right = textRightFor(n, A.engraveTurn);
    return m;
}
// the design mm -> world mapping of part i's own drawing frame (its mesh's), and how the part sits now
Vector3 local(const BodyDef& d, V2 c, P3d p) { return {(float)(p.x - c.x) * U, -(float)(p.y - c.y) * U, (float)(p.z - d.z) * U}; }
}  // namespace

void engraveInput(bool overUI) {
    if (A.engraving) {   // drawing a line: follow the pen while it's on the part
        if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT)) { finishLine(); commit(); return; }
        int i; P3d p, n;
        bool on = surfaceAt(i, p, n) && i == A.engraveBody;
        if (!on) {   // off the part: this line ends; another starts where the pen comes back on
            if (A.engraveCur.pts.size() >= 2) { int keep = A.engraveBody; finishLine(); A.engraving = true; A.engraveBody = keep; }
            else A.engraveCur = MarkDef();
            return;
        }
        if (A.engraveCur.pts.empty()) { A.engraveCur.width = A.engraveWidth; A.engraveCur.color = A.engraveColor; }
        if (A.engraveCur.pts.empty() || dist(p, A.engraveCur.pts.back()) > std::max(0.25, A.engraveWidth * 0.6)) {
            A.engraveCur.pts.push_back(p); A.engraveCur.n.push_back(n);
        }
        return;
    }
    if (overUI || !IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) return;
    int i; P3d p, n;
    if (!surfaceAt(i, p, n)) { toast("Click on a part to engrave it."); return; }
    if (!(selectedPart() && A.sel.idx == i)) {   // the first click picks the part
        A.sel = {1, i, -1}; A.selVs.clear();
        toast(A.engraveMode == 1 ? "Picked. Now click where the text goes." : A.engraveMode == 2 ? "Picked. Now click a line or a word to erase it." : "Picked. Now draw on it.");
        return;
    }
    auto& b = A.design.bodies[i];
    if (A.engraveMode == 0) {
        A.engraving = true; A.engraveBody = i;
        A.engraveCur = MarkDef(); A.engraveCur.width = A.engraveWidth; A.engraveCur.color = A.engraveColor;
        A.engraveCur.pts = {p}; A.engraveCur.n = {n};
    } else if (A.engraveMode == 1) {
        if (A.engraveText.empty()) { toast("Type the text in the panel first."); return; }
        if (b.marks.empty()) { b.markRef = b.pts; b.markRefZ = b.z; b.markRefThick = b.thick; }
        b.marks.push_back(textMark(p, n));
        commit();
    } else {   // erase: the line or word nearest the click, on screen
        Vector2 m = GetMousePosition();
        int best = -1; float bd = 10;
        for (int k = 0; k < (int)b.marks.size(); k++)
            for (auto& l : markLines(b.marks[k]))
                for (size_t q = 0; q + 1 < l.size(); q++) {
                    Vector2 a = toScreen(W3({l[q].p.x, l[q].p.y}, bodyZ(i) + (float)(l[q].p.z - b.z) * U));
                    Vector2 e = toScreen(W3({l[q + 1].p.x, l[q + 1].p.y}, bodyZ(i) + (float)(l[q + 1].p.z - b.z) * U));
                    Vector2 ab = Vector2Subtract(e, a);
                    float t = Vector2DotProduct(ab, ab) > 0 ? std::clamp(Vector2DotProduct(Vector2Subtract(m, a), ab) / Vector2DotProduct(ab, ab), 0.f, 1.f) : 0;
                    float dd = Vector2Distance(m, Vector2Add(a, Vector2Scale(ab, t)));
                    if (dd < bd) { bd = dd; best = k; }
                }
        if (best < 0) { toast("Nothing engraved there."); return; }
        b.marks.erase(b.marks.begin() + best);
        commit();
    }
}

// lines as thin strips lying on the surface (a hair above it, so they show)
static void strip(const std::vector<MarkPt>& l, const BodyDef& d, V2 c, Matrix M, float width, Color col) {
    for (size_t q = 0; q + 1 < l.size(); q++) {
        Vector3 a = Vector3Transform(local(d, c, l[q].p), M), b = Vector3Transform(local(d, c, l[q + 1].p), M);
        P3d nd = l[q].n;
        Vector3 nl = {(float)nd.x, -(float)nd.y, (float)nd.z};
        Vector3 n = Vector3Normalize(Vector3Subtract(Vector3Transform(Vector3Add(local(d, c, l[q].p), nl), M), a));
        Vector3 dir = Vector3Subtract(b, a);
        if (Vector3Length(dir) < 1e-7f) continue;
        Vector3 side = Vector3Scale(Vector3Normalize(Vector3CrossProduct(n, dir)), width * U / 2);
        Vector3 lift = Vector3Scale(n, 0.08f * U);
        Vector3 a1 = Vector3Add(Vector3Add(a, side), lift), a2 = Vector3Add(Vector3Subtract(a, side), lift);
        Vector3 b1 = Vector3Add(Vector3Add(b, side), lift), b2 = Vector3Add(Vector3Subtract(b, side), lift);
        DrawTriangle3D(a1, b1, b2, col); DrawTriangle3D(a1, b2, b1, col);
        DrawTriangle3D(a1, b2, a2, col); DrawTriangle3D(a1, a2, b2, col);
    }
}
void drawMarksOn(const BodyDef& d, Matrix M) {   // (0.10.4) any part's engravings: an attachment's too
    if (d.marks.empty()) return;
    V2 c = centroidOf(d);
    for (auto& m : d.marks)
        for (auto& l : markLines(m)) strip(l, d, c, M, (float)m.width, hexColor(m.color));
}
void drawMarks(int tmpl, Matrix M) {
    const BodyDef& d = A.design.bodies[tmpl];
    if (d.marks.empty() && !(A.engraving && A.engraveBody == tmpl)) return;
    V2 c = centroidOf(d);
    for (auto& m : d.marks)
        for (auto& l : markLines(m)) strip(l, d, c, M, (float)m.width, hexColor(m.color));
    if (A.engraving && A.engraveBody == tmpl)
        for (auto& l : markLines(A.engraveCur)) strip(l, d, c, M, (float)A.engraveCur.width, hexColor(A.engraveCur.color));
}
void drawEngravePreview() {   // Text: the words, faint, where a click would put them
    if (A.tool != Tool::Engrave || A.mode != Mode::Build || A.engraveMode != 1 || A.engraveText.empty() || !selectedPart()) return;
    int i; P3d p, n;
    if (!surfaceAt(i, p, n) || i != A.sel.idx) return;
    const BodyDef& d = A.design.bodies[i];
    V2 c = centroidOf(d);
    Matrix M = MatrixTranslate((float)c.x * U, -(float)c.y * U, bodyZ(i));
    MarkDef m = textMark(p, n);
    Color col = hexColor(m.color); col.a = 140;
    for (auto& l : markLines(m)) strip(l, d, c, M, (float)m.width, col);
}

// Ammo counters: a part marked as one shows the rounds left (an energy weapon's charge) in glowing digits on both its
// faces, as big as fits. In the designer (no gun running) it shows what it holds full.
int counterValue() {
    const Design& D = A.design;
    if (D.energy.on) return A.S || A.screen != Screen::Workshop || A.mode == Mode::Test ? energy::shown(D) : D.energy.shots;
    if (!A.S) {
        int n = 0;
        for (auto& b : D.bodies) if (b.magazine) n = std::max(n, b.magCap > 0 ? b.magCap : 0);
        return n + (D.breech.on ? 1 : 0);
    }
    const sim::Body* m = sim::seatedMag(*A.S);
    return (m ? m->rounds : 0) + sim::chamberedCount(*A.S);
}
// what a full one shows: an energy weapon's battery, else the magazine (seated, or the biggest drawn) and the chamber
int counterFull() {
    const Design& D = A.design;
    if (D.energy.on) return D.energy.kind == "rail" ? heat::rail(D).shots : D.energy.shots;
    if (A.S && sim::hasCylinder(*A.S)) return (int)A.S->cyl.size();
    int cap = 0;
    if (A.S) if (const sim::Body* m = sim::seatedMag(*A.S); m && m->d) cap = m->d->magCap;
    if (cap <= 0) for (auto& b : D.bodies) if (b.magazine) cap = std::max(cap, b.magCap);
    return std::max(1, cap + (D.breech.on ? 1 : 0));
}
namespace {
P3d pAdd(P3d a, P3d b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
P3d pMul(P3d a, double k) { return {a.x * k, a.y * k, a.z * k}; }
P3d pCross(P3d a, P3d b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
P3d flipY(P3d v) { return {v.x, -v.y, v.z}; }
// a flat quad on the face (a backing screen), a hair above it and under the digits
void faceQuad(const BodyDef& d, V2 c, Matrix M, P3d o, P3d r, P3d u, P3d n, double w, double h, Color col) {
    Vector3 nl = Vector3Normalize({(float)n.x, -(float)n.y, (float)n.z});
    auto at = [&](double a, double b) {
        Vector3 p = local(d, c, pAdd(o, pAdd(pMul(r, a), pMul(u, b))));
        return Vector3Transform(Vector3Add(p, Vector3Scale(nl, 0.04f * U)), M);
    };
    Vector3 p00 = at(-w / 2, -h / 2), p10 = at(w / 2, -h / 2), p11 = at(w / 2, h / 2), p01 = at(-w / 2, h / 2);
    DrawTriangle3D(p00, p10, p11, col); DrawTriangle3D(p00, p11, p10, col);
    DrawTriangle3D(p00, p11, p01, col); DrawTriangle3D(p00, p01, p11, col);
}
}  // namespace
// Ammo counters (0.9.28: the owner's "a lot more configurable", "a battery level indicator bar"): which face, what it
// shows (rounds, rounds/full, percent, a bar, a battery gauge, heat), size, a quarter turn, nudges, leading zeros, a
// label, a low colour that can flash, and a backing screen
// one counter part drawn at M (its drawing transform), showing value of full
static void counterOn(const BodyDef& d, Matrix M, int value, int full) {
    const auto& L = d.cnt;
    double frac = std::clamp((double)value / full, 0.0, 1.0);
    bool heatShow = L.show == "heat";
    double heatV = A.design.energy.on ? energy::heatPct() : (A.S ? A.S->barrelC : heat::AMBIENT);
    if (heatShow) frac = A.design.energy.on ? std::clamp(heatV / 100.0, 0.0, 1.0) : std::clamp((heatV - heat::AMBIENT) / (heat::RUINED - heat::AMBIENT), 0.0, 1.0);
    // the words
    std::string txt;
    auto pad = [&](int v) { std::string t = std::to_string(v); while ((int)t.size() < L.digits) t = "0" + t; return t; };
    if (heatShow) txt = pad((int)std::lround(heatV)) + (A.design.energy.on ? "%" : "C");
    else if (L.show == "both") txt = pad(value) + "/" + std::to_string(full);
    else if (L.show == "percent") txt = pad((int)std::lround(frac * 100)) + "%";
    else txt = pad(value);
    bool gauge = L.show == "bar" || L.show == "battery";
    // its colour: low (by what's left, or for heat by how hot) in its low colour, flashing if asked
    unsigned cc = d.counterColor;
    bool low = L.lowAt > 0 && (heatShow ? frac * 100 >= 100 - L.lowAt : frac * 100 <= L.lowAt);
    if (low) cc = L.lowColor;
    if (low && L.flash && std::fmod(GetTime(), 0.6) < 0.3) return;
    Color col{(unsigned char)(cc >> 24), (unsigned char)(cc >> 16), (unsigned char)(cc >> 8), 255};
    // the faces it's on
    double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
    for (auto& q : d.pts) { x0 = std::min(x0, q.x); x1 = std::max(x1, q.x); y0 = std::min(y0, q.y); y1 = std::max(y1, q.y); }
    double xm = (x0 + x1) / 2, ym = (y0 + y1) / 2, zn = d.z + d.thick / 2, zf = d.z - d.thick / 2;
    struct Face { P3d o, n, r; double w, h; };
    std::vector<Face> faces;
    auto add = [&](const std::string& f) {
        if (f == "near") faces.push_back({{xm, ym, zn}, {0, 0, 1}, {1, 0, 0}, x1 - x0, y1 - y0});
        else if (f == "far") faces.push_back({{xm, ym, zf}, {0, 0, -1}, {-1, 0, 0}, x1 - x0, y1 - y0});
        else if (f == "top") faces.push_back({{xm, y0, d.z}, {0, -1, 0}, {1, 0, 0}, x1 - x0, d.thick});
        else if (f == "bottom") faces.push_back({{xm, y1, d.z}, {0, 1, 0}, {1, 0, 0}, x1 - x0, d.thick});
        else if (f == "back") faces.push_back({{x0, ym, d.z}, {-1, 0, 0}, {0, 0, 1}, d.thick, y1 - y0});
        else if (f == "front") faces.push_back({{x1, ym, d.z}, {1, 0, 0}, {0, 0, -1}, d.thick, y1 - y0});
    };
    if (L.face == "sides" || L.face.empty()) { add("near"); add("far"); } else add(L.face);
    V2 c = centroidOf(d);
    for (auto& f : faces) {
        // the way it reads, turned on the face; "up" as the lettering has it (marks.cpp lays glyphs in a y-up frame)
        P3d up0 = flipY(pCross(flipY(f.n), flipY(f.r)));
        double t = L.turn * DEG2RAD;
        P3d r = pAdd(pMul(f.r, std::cos(t)), pMul(up0, std::sin(t)));
        P3d up = flipY(pCross(flipY(f.n), flipY(r)));
        double W = f.w, H = f.h;
        if (L.turn == 90 || L.turn == 270) std::swap(W, H);
        P3d o = pAdd(f.o, pAdd(pMul(r, L.dx), pMul(up, L.dy)));
        if (L.panel) {
            unsigned pc = L.panelColor;
            faceQuad(d, c, M, o, r, up, f.n, W * 0.94, H * 0.9, Color{(unsigned char)(pc >> 24), (unsigned char)(pc >> 16), (unsigned char)(pc >> 8), 255});
        }
        bool labelled = !L.label.empty();
        double mainH = labelled ? H * 0.58 : H;   // (the label takes the top part)
        P3d mainO = labelled ? pAdd(o, pMul(up, -H * 0.17)) : o;
        if (labelled) {
            double lh = std::min(H * 0.22, L.size > 0 ? L.size * 0.6 : 1e9), lw = 0;
            strokeText(L.label, lh, &lw);
            if (lw > W * 0.85) lh *= W * 0.85 / std::max(1e-6, lw);
            MarkDef m; m.text = L.label; m.size = lh; m.width = std::max(0.2, lh * 0.14) * L.weight;
            m.pts = {pAdd(o, pMul(up, H * 0.31))}; m.n = {f.n}; m.right = r;
            for (auto& l : markLines(m)) strip(l, d, c, M, (float)m.width, col);
        }
        if (gauge) {   // a bar, or a battery: an outline, a nub at its end, cells that empty as it runs down
            bool batt = L.show == "battery";
            double bw = W * (batt ? 0.76 : 0.84), bh = std::min(mainH * 0.62, bw * (batt ? 0.42 : 0.3));
            if (L.size > 0) bh = std::min(bh, L.size);
            double lw = std::max(0.25, bh * 0.09) * L.weight;
            P3d bo = pAdd(mainO, pMul(r, batt ? -W * 0.03 : 0));
            auto pt = [&](double a, double b) { return pAdd(bo, pAdd(pMul(r, a), pMul(up, b))); };
            auto line = [&](std::vector<P3d> ps, double width) {
                MarkDef m; m.pts = ps; m.n.assign(ps.size(), f.n); m.width = width;
                for (auto& l : markLines(m)) strip(l, d, c, M, (float)width, col);
            };
            line({pt(-bw / 2, -bh / 2), pt(bw / 2, -bh / 2), pt(bw / 2, bh / 2), pt(-bw / 2, bh / 2), pt(-bw / 2, -bh / 2)}, lw);
            if (batt) {   // the terminal
                double nw = bh * 0.14, nh = bh * 0.42;
                line({pt(bw / 2 + lw / 2 + nw / 2, -nh / 2), pt(bw / 2 + lw / 2 + nw / 2, nh / 2)}, nw);
            }
            double iw = bw - lw * 3, ih = bh - lw * 3;
            if (iw > 0 && ih > 0) {
                if (batt) {
                    int n = std::max(2, L.barCells), lit = (int)std::ceil(frac * n - 1e-9);
                    double gap = lw * 0.8, cw = (iw - gap * (n - 1)) / n;
                    if (cw > 0)
                        for (int k = 0; k < lit; k++) { double a = -iw / 2 + k * (cw + gap); line({pt(a, 0), pt(a + cw, 0)}, ih); }
                } else if (frac > 0) line({pt(-iw / 2, 0), pt(-iw / 2 + iw * frac, 0)}, ih);
            }
            continue;
        }
        double h = L.size > 0 ? L.size : mainH * 0.62, w = 0;
        strokeText(txt, h, &w);
        if (L.size <= 0 && w > W * 0.85) h *= W * 0.85 / std::max(1e-6, w);
        MarkDef m;
        m.text = txt; m.size = h; m.width = std::max(0.25, h * 0.14) * L.weight;
        m.pts = {mainO}; m.n = {f.n}; m.right = r;
        for (auto& l : markLines(m)) strip(l, d, c, M, (float)m.width, col);
    }
}
void drawCounters(const std::vector<RB>& list) {
    int value = -1, full = 1;
    for (auto& rb : list) {
        if (rb.tmpl < 0 || rb.tmpl >= (int)A.design.bodies.size()) continue;
        const BodyDef& d = A.design.bodies[rb.tmpl];
        if (!d.counter || d.pts.size() < 3) continue;
        if (value < 0) { value = std::max(0, counterValue()); full = std::max(1, counterFull()); }
        counterOn(d, rb.M, value, full);
    }
}
// (0.10.4) a counter on a fitted attachment shows the gun it's fitted to
void drawCounterOn(const BodyDef& d, Matrix M) {
    if (!d.counter || d.pts.size() < 3) return;
    counterOn(d, M, std::max(0, counterValue()), std::max(1, counterFull()));
}
