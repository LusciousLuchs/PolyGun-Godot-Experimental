// Gunsmith3D - energy weapons' sounds (see energysound.hpp). Each is a few layers: a sharp transient (a burst of
// filtered noise), a tonal body (a frequency-modulated sweep, so it has the bite of a "zap" rather than a pure beep),
// often a low thump under it, then soft saturation and a short two-tap echo so it sits in a space.
#include "energysound.hpp"

#include <algorithm>
#include <cmath>

namespace esound {
namespace {
constexpr double PI2 = 6.283185307179586;
struct Noise { unsigned s = 0x9E3779B9u; double next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (s / 4294967295.0) * 2 - 1; } };
struct LP { double y = 0; double run(double x, double fc) { double a = 1 - std::exp(-PI2 * fc / RATE); y += a * (x - y); return y; } };
struct HP { LP l; double run(double x, double fc) { return x - l.run(x, fc); } };
// attack then exponential decay (k per second), as a gain
double env(double t, double attack, double k) { return (t < attack ? t / attack : 1.0) * std::exp(-k * std::max(0.0, t - attack)); }
// soft saturation, a short two-tap echo (each darker), a fade at the end, and a level
void finish(std::vector<float>& v, double drive, double peak, double echo = 0.25, double fadeMs = 15) {
    for (auto& x : v) x = (float)(std::tanh(drive * x) / std::tanh(drive));
    if (echo > 0) {
        std::vector<float> d = v;
        LP l1, l2;
        int d1 = RATE * 72 / 1000, d2 = RATE * 151 / 1000;
        for (size_t i = 0; i < v.size(); i++) {
            double e = 0;
            if (i >= (size_t)d1) e += echo * l1.run(d[i - d1], 3500);
            if (i >= (size_t)d2) e += echo * 0.5 * l2.run(d[i - d2], 2200);
            v[i] += (float)e;
        }
    }
    int fade = (int)(RATE * fadeMs / 1000);
    for (int i = 0; i < fade && i < (int)v.size(); i++) v[v.size() - 1 - i] *= (float)(i / (double)fade);
    double m = 1e-9;
    for (auto x : v) m = std::max(m, (double)std::fabs(x));
    for (auto& x : v) x = (float)(x * peak / m);
}
// a laser bolt: an FM sweep falling from a bright 2.9 kHz to ~260 Hz, a buzzing half-pitch layer, a crack of noise
std::vector<float> bolt(double pitch, double len, unsigned seed, double noiseAmt) {
    int n = (int)(RATE * len);
    std::vector<float> v(n);
    Noise nz; nz.s ^= seed;
    LP buzzLp; HP crackHp;
    double ph = 0, mph = 0, ph2 = 0;
    for (int i = 0; i < n; i++) {
        double t = (double)i / RATE;
        double f = pitch * (260 + 2600 * std::exp(-t * 26));
        double I = 2.4 * std::exp(-t * 18);
        mph += f * 0.5 / RATE; ph += f / RATE; ph2 += f * 0.5 / RATE;
        double body = std::sin(PI2 * ph + I * std::sin(PI2 * mph));
        double buzz = buzzLp.run(std::tanh(3 * std::sin(PI2 * ph2)), 2400) * 0.35;
        double crack = crackHp.run(nz.next(), 1800) * std::exp(-t * 520) * 0.9 * noiseAmt;
        double fizz = nz.next() * 0.05 * noiseAmt * std::exp(-t * 30);
        v[i] = (float)((body + buzz) * env(t, 0.0015, 13) + crack + fizz);
    }
    return v;
}
}  // namespace

std::vector<float> make(const std::string& w) {
    std::vector<float> v;
    if (w == "bolt") { v = bolt(1.0, 0.34, 1, 1.0); finish(v, 1.6, 0.85); }
    else if (w == "scatter") {   // three bolts a hair apart, detuned, rougher
        std::vector<float> a = bolt(0.9, 0.3, 2, 1.6), b = bolt(1.0, 0.3, 3, 1.6), c = bolt(1.13, 0.3, 4, 1.6);
        v.assign(RATE * 32 / 100, 0);
        int ob = RATE * 4 / 1000, oc = RATE * 9 / 1000;
        for (size_t i = 0; i < v.size(); i++) {
            double s = (i < a.size() ? a[i] : 0) + (i >= (size_t)ob && i - ob < b.size() ? b[i - ob] : 0) + (i >= (size_t)oc && i - oc < c.size() ? c[i - oc] : 0);
            v[i] = (float)(s / 2.2);
        }
        finish(v, 2.0, 0.85);
    } else if (w == "plasma") {   // a deep thump under a bubbling FM "vwoom", with crackle
        int n = RATE * 75 / 100;
        v.assign(n, 0);
        Noise nz; LP crackLp, bodyLp;
        double sph = 0, ph = 0, mph = 0;
        for (int i = 0; i < n; i++) {
            double t = (double)i / RATE;
            double fs = 38 + 95 * std::exp(-t * 3), f = 110 + 420 * std::exp(-t * 7), I = 3.0 * std::exp(-t * 5);
            sph += fs / RATE; ph += f / RATE; mph += f * 1.41 / RATE;
            double thump = std::sin(PI2 * sph) * env(t, 0.003, 6) * 0.9;
            double body = bodyLp.run(std::sin(PI2 * ph + I * std::sin(PI2 * mph)), 1800) * env(t, 0.004, 5.5) * 0.55 * (1 + 0.25 * std::sin(PI2 * 18 * t));
            double sp = std::fabs(nz.next()) > 0.93 ? nz.next() : 0;   // (sparse sparks)
            double crackle = crackLp.run(sp * 3, 3000) * env(t, 0.002, 8) * 0.35;
            v[i] = (float)(thump + body + crackle);
        }
        finish(v, 1.8, 0.9, 0.3, 40);
    } else if (w == "rail") {   // a railgun: a hard electric snap and crack, a deep thump, the rails ringing down
        int n = RATE * 9 / 10;
        v.assign(n, 0);
        Noise nz; HP crackHp; LP thumpLp, ringLp;
        double sph = 0, r1 = 0, r2 = 0;
        for (int i = 0; i < n; i++) {
            double t = (double)i / RATE;
            double snap = crackHp.run(nz.next(), 2500) * std::exp(-t * 260) * 1.4;   // (the slug breaking the air)
            double fs = 45 + 160 * std::exp(-t * 18);
            sph += fs / RATE;
            double thump = thumpLp.run(std::sin(PI2 * sph), 400) * env(t, 0.002, 7) * 1.1;
            r1 += (1830 - 400 * std::exp(-t * 4)) / RATE; r2 += 2740.0 / RATE;   // (the rails ringing, a little out of tune)
            double ring = (std::sin(PI2 * r1) + 0.6 * std::sin(PI2 * r2)) * env(t, 0.004, 4.5) * 0.18 * (1 + 0.3 * std::sin(PI2 * 31 * t));
            double hiss = ringLp.run(nz.next(), 5000) * env(t, 0.001, 12) * 0.15;
            v[i] = (float)(snap + thump + ring + hiss);
        }
        finish(v, 2.2, 0.9, 0.35, 60);
    } else if (w == "beam") {   // one second exactly, every frequency a whole number of hertz: it loops without a seam
        int n = RATE;
        v.assign(n, 0);
        Noise nz;
        for (int i = 0; i < n; i++) {
            double t = (double)i / RATE, s = 0;
            for (int k = 1; k <= 10; k++) s += std::sin(PI2 * 110 * k * t) / k * (k % 2 ? 1.0 : 0.6);   // a soft sawtooth
            s = s * 0.45 + std::sin(PI2 * 113 * t) * 0.25 + std::sin(PI2 * 880 * t) * 0.06 * (1 + std::sin(PI2 * 7 * t));
            s *= 0.85 + 0.15 * std::sin(PI2 * 6 * t);   // (a slow throb)
            s += nz.next() * 0.04;                       // (sizzle)
            v[i] = (float)s;
        }
        double m = 1e-9; for (auto x : v) m = std::max(m, (double)std::fabs(x));
        for (auto& x : v) x = (float)(std::tanh(1.3 * x / m) / std::tanh(1.3) * 0.6);
    } else if (w == "beamoff") {   // the beam letting go: its hum falling away
        int n = RATE * 35 / 100;
        v.assign(n, 0);
        Noise nz; LP l;
        double ph = 0;
        for (int i = 0; i < n; i++) {
            double t = (double)i / RATE, f = 60 + 160 * std::exp(-t * 9);
            ph += f / RATE;
            double s = 0;
            for (int k = 1; k <= 6; k++) s += std::sin(PI2 * ph * k) / k;
            v[i] = (float)((s * 0.6 + l.run(nz.next(), 1500) * 0.3) * env(t, 0.001, 10));
        }
        finish(v, 1.3, 0.55, 0.15, 20);
    } else if (w == "empty") {   // nothing left: a soft click, then a low falling two-note blip, quiet
        int n = RATE * 19 / 100;
        v.assign(n, 0);
        Noise nz; LP l;
        for (int i = 0; i < n; i++) {
            double t = (double)i / RATE;
            double click = l.run(nz.next(), 3500) * std::exp(-t * 900) * 0.6;
            auto note = [&](double t0, double len, double f) {
                double u = (t - t0) / len;
                if (u < 0 || u > 1) return 0.0;
                double e = std::sin(3.14159265 * u); e *= e;   // (rises and falls smoothly: no click)
                return (std::sin(PI2 * f * (t - t0)) + 0.18 * std::sin(PI2 * 2 * f * (t - t0))) * e;
            };
            v[i] = (float)(click + 0.35 * note(0.012, 0.06, 620) + 0.35 * note(0.075, 0.1, 410));
        }
        finish(v, 1.0, 0.45, 0.0, 10);
    } else if (w == "swapout") {   // the latch, the battery sliding out, a falling whine as it lets go
        int n = RATE * 38 / 100;
        v.assign(n, 0);
        Noise nz; LP l1, l2;
        double ph = 0;
        for (int i = 0; i < n; i++) {
            double t = (double)i / RATE, f = 200 + 700 * std::exp(-t * 8);
            ph += f / RATE;
            double click = l1.run(nz.next(), 4000) * std::exp(-t * 700);
            double clunk = std::sin(PI2 * 120 * t) * env(t, 0.001, 40) * 0.6;
            double sw = std::clamp((t - 0.04) / 0.21, 0.0, 1.0), slide = l2.run(nz.next(), 900) * 0.25 * std::sin(3.14159265 * sw);
            double whine = std::sin(PI2 * ph) * env(t, 0.01, 7) * 0.25;
            v[i] = (float)(click + clunk + slide + whine);
        }
        finish(v, 1.4, 0.6, 0.15, 20);
    } else if (w == "swapin") {   // seated with a clunk, then charging up to a little "ready" ping
        int n = RATE * 62 / 100;
        v.assign(n, 0);
        Noise nz; LP l1;
        double ph = 0;
        for (int i = 0; i < n; i++) {
            double t = (double)i / RATE;
            double click = l1.run(nz.next(), 4000) * std::exp(-t * 700);
            double clunk = std::sin(PI2 * 100 * t) * env(t, 0.001, 30) * 0.8;
            double u = std::clamp((t - 0.06) / 0.42, 0.0, 1.0), f = 200 + 1400 * u * u;
            ph += f / RATE;
            double whine = std::sin(PI2 * ph) * 0.22 * u * std::clamp((0.5 - t) / 0.03, 0.0, 1.0) * (t > 0.06 ? 1.0 : 0.0);
            double ping = t > 0.48 ? std::sin(PI2 * 1320 * (t - 0.48)) * env(t - 0.48, 0.002, 18) * 0.4 : 0.0;
            v[i] = (float)(click + clunk + whine + ping);
        }
        finish(v, 1.3, 0.6, 0.2, 20);
    }
    return v;
}
}  // namespace esound
