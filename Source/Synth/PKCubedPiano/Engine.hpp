// Unified sampler engine for both BNK4 (Upright Piano) and BNK5 (Yamaha Grand Piano).
// No framework code in here.
// Vendored from PKCubed VST-Yamaha-Grand-Piano and VST-Upright-Piano (MIT / CC BY 4.0).
// https://github.com/PKCubed/VST-Yamaha-Grand-Piano
// https://github.com/PKCubed/VST-Upright-Piano
//
// Based on Yamaha Grand's newer Engine.hpp (the superset). BNK4 format branches:
//   - No damper curves (simple relTime release envelope)
//   - No FFT resonator (Strings.hpp bypassed)
//   - Binary sustain pedal (no half-pedaling)
//   - No sostenuto
//   - Felt/quiet pedal selects sample set 0/1/2
//   - Simpler pick table (no hard/middle/fill logic)
#pragma once

#if defined(_MSC_VER) && !defined(_USE_MATH_DEFINES)
# define _USE_MATH_DEFINES
#endif
#include <cmath>
#ifndef M_PI
# define M_PI 3.14159265358979323846
#endif

#include "Bank.hpp"
#include "Params.hpp"
#include "Strings.hpp"
#include "Dampers.hpp"
#include "VelocityCurve.hpp"
#include <algorithm>
#include <atomic>
#include <cstring>
#include <memory>

namespace Fanfare {
namespace PKCubedPiano {

struct Smooth { float v = 0, t = 0, k = 1; void set(float x) { t = x; } void jump(float x) { v = t = x; } float next() { return v += (t - v) * k; } };

class Reverb {                                   // 8-line feedback delay network, Householder mixing
    std::vector<float> buf[8]; int pos[8] = {}, len[8] = {}; float lp[8] = {}, g[8] = {}; std::vector<float> pre; int pp = 0; float hp[2] = {}, hc = 0, dc = 0;
public:
    void init(double sr) {
        static const float ms[8] = { 23.1f, 29.7f, 34.3f, 41.9f, 48.7f, 56.3f, 63.1f, 71.9f };
        for (int i = 0; i < 8; ++i) { len[i] = (int)(ms[i] * sr / 1000) | 1; buf[i].assign(len[i], 0.f); pos[i] = 0; lp[i] = 0; g[i] = std::pow(10.f, -3.f * ms[i] / 1000 / 1.9f); }
        pre.assign((size_t)(sr * .012) + 1, 0.f); pp = 0; hp[0] = hp[1] = 0;
        hc = 1 - std::exp(-2 * (float)M_PI * 140 / (float)sr); dc = 1 - std::exp(-2 * (float)M_PI * 3200 / (float)sr);
    }
    void run(float l, float r, float& ol, float& orr) {
        float d[8], s = 0; const float m = pre[pp]; pre[pp] = (l + r) * .5f; if (++pp == (int)pre.size()) pp = 0;
        for (int i = 0; i < 8; ++i) { d[i] = buf[i][pos[i]]; lp[i] += (d[i] - lp[i]) * dc; d[i] = lp[i]; s += d[i]; }
        s *= .25f; const float side = (l - r) * .5f;
        for (int i = 0; i < 8; ++i) { buf[i][pos[i]] = (d[i] - s) * g[i] + m * .5f + ((i & 1) ? -side : side) * .35f + 1e-18f; if (++pos[i] == len[i]) pos[i] = 0; }
        float a = d[0] - d[2] + d[4] - d[6], b = d[1] - d[3] + d[5] - d[7];
        hp[0] += (a - hp[0]) * hc; hp[1] += (b - hp[1]) * hc; ol = (a - hp[0]) * .6f; orr = (b - hp[1]) * .6f;
    }
};

// The Tone knob: three shelves whose heights grow with the knob, so flat (0) changes nothing at all.
class ToneEq {
    struct Shelf { float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, s[2][2] = {}; } q[3]; double sr = 48000; float now = 99;
    void shelf(Shelf& x, double f, double db, bool high, double slope) {
        const double A = std::pow(10., db / 40), o = 2 * M_PI * std::min(f, sr * .45) / sr, c = std::cos(o), k = std::sqrt(A) * std::sin(o) * std::sqrt((A + 1 / A) * (1 / slope - 1) + 2), s = high ? -1 : 1, d = 1 / ((A + 1) + s * (A - 1) * c + k);
        x.b0 = (float)(A * ((A + 1) - s * (A - 1) * c + k) * d); x.b1 = (float)(s * 2 * A * ((A - 1) - s * (A + 1) * c) * d); x.b2 = (float)(A * ((A + 1) - s * (A - 1) * c - k) * d);
        x.a1 = (float)(-s * 2 * ((A - 1) + s * (A + 1) * c) * d); x.a2 = (float)(((A + 1) + s * (A - 1) * c - k) * d);
    }
public:
    void init(double rate) { sr = rate; now = 99; for (auto& x : q) x = Shelf(); }
    void set(float t) {
        if (t == now) return; now = t; const bool d = t < 0; const double a = std::fabs(t);
        shelf(q[0], d ? 300 : 400, (d ? 9 : -2) * a, false, d ? .7 : .8); shelf(q[1], d ? 1700 : 1300, (d ? -23 : 3.8) * a, true, d ? .8 : 1); shelf(q[2], 7500, (d ? 0 : 16) * a, true, .9);
    }
    float run(int c, float x) { for (auto& f : q) { const float y = f.b0 * x + f.s[c][0] + 1e-18f; f.s[c][0] = f.b1 * x - f.a1 * y + f.s[c][1]; f.s[c][1] = f.b2 * x - f.a2 * y; x = y; } return x; }
};

// Keeps loud passages under the ceiling by turning them down smoothly.
class Limiter {
    std::vector<float> dl, dr, box; int n = 1, at = 0, hold = 0; float low = 1, up = 0; double sum = 0;
public:
    void init(double sr) { n = std::max(8, (int)(sr * .002)); dl.assign(n, 0.f); dr.assign(n, 0.f); box.assign(n, 1.f); sum = n; at = 0; hold = 0; low = 1; up = 1 - std::exp(-1 / (.12f * (float)sr)); }
    void run(float& l, float& r) {
        static constexpr float top = .94f; const float pk = std::max(std::fabs(l), std::fabs(r)), need = pk > top ? top / pk : 1.f;
        if (need <= low) { low = need; hold = n; } else if (hold > 0) --hold; else low = std::min(need, low + (1.0001f - low) * up);
        sum += low - box[at]; box[at] = low; std::swap(l, dl[at]); std::swap(r, dr[at]); if (++at == n) { at = 0; sum = 0; for (float q : box) sum += q; }
        const float g = (float)(sum / n); if (g < 1) { l *= g; r *= g; } l = std::max(-1.f, std::min(1.f, l)); r = std::max(-1.f, std::min(1.f, r));
    }
};

class Engine {
    static constexpr int kVoices = 128, kSounding = 96;
    // Voice struct is the BNK5 superset. BNK4 leaves damper/resonator fields unused.
    struct Voice {
        const Region* r = nullptr; double pos = 0; float inc = 1, gain = 0, env = 0, envInc = 1, rel = 1, relMul = 1, lpL = 0, lpR = 0, lpK = 1, drift = 0, phase = 0, rate = 0; int key = -1; bool held = false, note = false, open = false; uint32_t age = 0, let = 0; float relWas = 1, heal = 0, toL = 1, toR = 1, hold = 1, pow = 0, wait = 0, t = 0, tWas = 0, sink = 0, g[3] = {1, 1, 1}, lo[2] = {}, mi[2] = {}; const unsigned char (*curve)[kDampSteps] = nullptr; bool going = false;
    } v[kVoices];
    std::unique_ptr<Stream[]> streams{ new Stream[kVoices] };
    Stream& stream(const Voice& x) { return streams[&x - v]; }
    const Bank& bank;
    const AtomicVelocityCurve& velocityCurve;
    const std::array<std::atomic<float>, 128>& fineTuneCents;
    const std::array<std::atomic<float>, 128>& keyGainDb;
    double sr = 48000; float p[kParamCount]; Smooth tone, room, vol, bend; ToneEq eq; Reverb rev; Resonator strings; Limiter limit;
    // Pedal state
    bool pedal = false; float lift = 0;           // BNK5: analog lift 0..1 / BNK4: unused
    bool foot = false;                             // BNK4: binary foot switch
    float footAnalog = 0;                          // BNK5: analog foot position 0..1
    float softFoot = 0; bool midFoot = false, mid = false, thump = false, shift = false;
    uint32_t clock = 0, seed = 7; int rr = 0;
    uint32_t turns[kMaxNoises] = {}, when[kMaxNoises] = {}; int crowd[kMaxNoises] = {};
    uint8_t hit[128] = {}; bool sost[128] = {}; uint8_t turn[128] = {}; bool down[128] = {};
    float tuneNow = 0; std::vector<float> mechBuf[2];
    uint32_t awake = 0;  // BNK4: suppresses pedal noise during first 0.5s

    bool isBNK4() const { return bank.format == BankFormat::UprightBNK4; }
    bool isBNK5() const { return bank.format == BankFormat::GrandBNK5; }

    float rnd() { seed = seed * 1664525u + 1013904223u; return (float)(seed >> 8) / 16777216.f * 2 - 1; }

    // ---- BNK4-specific: simple release envelope ----
    // Top strings (key >= 90) have no dampers; bass strings ring longer.
    float relTime(int key, float t60) const {
        if (key >= kUprightUndampedFrom) t60 = std::max(t60, 3.5f);
        else t60 *= 1.f + std::max(0, 60 - key) * .012f;
        return std::pow(10.f, -3.f / (t60 * (float)sr));
    }

    // ---- BNK5-specific: damper curve system ----
    static float settled(float hold) { return std::min(1.f, std::max(0.f, std::log(std::max(hold, .01f) * 4) / std::log(4.f))); }

    void damp(Voice& x) {
        if (isBNK4()) return;  // BNK4 uses relTime instead
        x.wait = 0; if (x.key >= kGrandUndampedFrom) { x.relMul = std::pow(10.f, -3.f / (30.f * (float)sr)); return; }
        const float s = settled(x.hold), k = p[kRing] / 50, heard = std::sqrt(x.pow) * x.rel, ring = heard / kTail * k * k * std::pow(10.f, kLong * s / 20) * (1 - lift); x.curve = kDamp[std::max(0, x.key - kDampFirst)]; pace(x); if (ring * kTail < 2e-5f) return;
        const int key = x.key; const float hold = x.hold; for (const auto& q : bank.noises[0][kRinging]) if (q.root == key) {
            Voice& y = alloc(); y = Voice(); y.r = &q; stream(y).start(&q); y.key = key; y.age = clock; y.gain = ring; y.env = 1; y.inc = (float)(q.rate / sr * std::pow(2., -q.cents * (1 - p[kTuning] / 100) / 1200.));
            y.lpK = 1 - std::exp(-2 * (float)M_PI * std::min(.45f * (float)sr, 9000 * std::pow(std::max(hold, .25f) * 4, -kDull) * std::pow(2.f, std::min(0.f, (hit[key] - 105) / 25.f))) / (float)sr);
        }
    }
    void pace(Voice& x) { if (isBNK4()) return; x.sink = 1 / (fading() / kParams[kRelease].def * (1 + kSlow * settled(x.hold)) * (float)sr); }
    void lifted(Voice& x) { x.held = true; x.wait = x.heal = 0; }
    static float left(const Voice& x, int band) {
        if (!x.curve || x.t <= 0) return 1; const float at = x.t / kDampStep; const int i = (int)at; if (i >= kDampSteps - 1) return 0; const float a = x.curve[band][i], b = x.curve[band][i + 1]; return std::pow(10.f, -(a + (b - a) * (at - i)) / 40);
    }
    static float most(const Voice& x) { return x.curve ? std::max(x.g[0], std::max(x.g[1], x.g[2])) : 1.f; }
    static constexpr float kTail = .12f, kLong = 9, kDull = 1, kSlow = .1f;
    float soonest(int key) const { return (key < 40 ? .16f : .085f) * (.5f + .5f * std::min(1.f, std::max(0.f, (hit[key] - 100) / 15.f))); }

    // ---- Noise handling (format-specific) ----
    void noise(Noise kind, int key, float gain) {
        if (isBNK4()) {
            // BNK4: mechanics knob controls all noises; different selection logic.
            const float m = p[kTaps] / 100;  // kTaps maps to Mechanics for BNK4
            const auto& all = bank.noises[0][kind];
            if (m < .005f || all.empty()) return;
            crowd[kind] = clock - when[kind] < (uint32_t)(sr * .02) ? crowd[kind] + 1 : 1; when[kind] = clock;
            const int want = kind == kLift && key < 45 ? 36 : 72; const Region* r = nullptr;
            for (size_t i = 0; i < all.size(); ++i) { const Region& q = all[++turns[kind] % all.size()]; if (q.root == want) { r = &q; break; } }
            if (!r) return;
            Voice& x = alloc(); x = Voice(); x.r = r; stream(x).start(r); x.key = -1; x.age = clock; x.env = 1; x.inc = (float)(r->rate / sr * std::pow(2., (key - want) / 120. + rnd() * .05));
            x.gain = gain * m * std::pow(10.f, rnd() * .1f) / crowd[kind];
        } else {
            // BNK5: per-kind knob mapping.
            static constexpr int knob[kMaxNoises] = { kHammers, kPedals, kPedals, kTaps, kPedals, kPedals, kRing, kRing };
            const float m = p[knob[kind]] * p[knob[kind]] / 10000; const auto& all = bank.noises[0][kind]; if (m < .0001f || all.empty()) return;
            crowd[kind] = clock - when[kind] < (uint32_t)(sr * .02) ? crowd[kind] + 1 : 1; when[kind] = clock; const Region* r = &all[++turns[kind] % all.size()];
            if (kind == kTap) {
                const uint32_t nth = turns[kind] % std::min<size_t>(3, all.size()); const auto keyDist = [&](const Region& q) { return std::abs(q.root - key); };
                for (const auto& q : all) { uint32_t nearer = 0; for (const auto& o : all) nearer += keyDist(o) < keyDist(q) || (keyDist(o) == keyDist(q) && &o < &q); if (nearer == nth) r = &q; }
            }
            Voice& x = alloc(); x = Voice(); x.r = r; stream(x).start(r); x.key = -1; x.age = clock; x.env = 1; x.inc = (float)(r->rate / sr * std::pow(2., rnd() * .02));
            x.gain = gain * m * std::pow(10.f, rnd() * .06f) / crowd[kind];
            if (kind == kLift) { const float side = std::min(1.f, std::max(-1.f, (key - 64) / 44.f)); x.toL = std::pow(10.f, -side * .1f); x.toR = 1 / x.toL; }
        }
    }

    // ---- Pedal handling (format-specific) ----
    void pedals() {
        if (isBNK4()) {
            // BNK4: binary sustain + felt/quiet pedal switch.
            const bool soft = p[kSoft] > .5f;  // kSoft maps to kFelt for BNK4
            if (soft != shift) { shift = soft; if (awake > (uint32_t)(sr * .5)) noise(soft ? kLeftDown : kLeftUp, 72, soft ? .009f : .017f); }
            const bool now = foot || p[kSustain] > .5f;
            if (now == pedal) return; pedal = now; sustained = now; noise(now ? kPedalDown : kPedalUp, 72, .017f);
            if (!now) for (auto& x : v) if (x.r && x.note && x.held && !down[x.key]) letGo(x);
        } else {
            // BNK5: analog sustain with half-pedaling + sostenuto + soft pedal.
            const float pos = std::max(footAnalog, std::min(1.f, p[kSustain])), up = std::min(1.f, std::max(0.f, (pos * 127 - 24) / 40));
            if (pos > .5f && !thump) { thump = true; noise(kPedalDown, 72, .009f); } else if (pos < .15f && thump) { thump = false; noise(kPedalUp, 72, .009f); }
            if (soft() > .5f && !shift) { shift = true; noise(kLeftDown, 72, .009f); } else if (soft() < .15f && shift) { shift = false; noise(kLeftUp, 72, .008f); }
            softened = soft() > .2f; const bool m = midFoot || p[kSostenuto] > .5f; if (m != mid) {
                mid = kept = m; if (m) { for (int i = 0; i < 128; ++i) sost[i] = down[i] || pedal; }
                else { std::memset(sost, 0, sizeof sost); if (!pedal) for (auto& x : v) if (x.r && x.note && x.held && !down[x.key]) letGo(x); }
            }
            if (up == lift) return; lift = up; pedal = up >= 1; sustained = up > 0;
            for (auto& x : v) if (x.r && x.note && !x.going && !free(x.key)) { if (x.held) letGo(x); else if (x.wait <= 0) pace(x); }
                else if (x.r && x.note && !x.going && !x.held && x.rel * most(x) > .001f) lifted(x);
        }
    }

    bool free(int key) const { return pedal || down[key] || sost[key]; }
    float fading() const { return p[kRelease] * std::pow(80.f, lift); }
    float soft() const { return std::max(softFoot, p[kSoft]); }

    void fadeOut(Voice& x, float t60) { x.note = x.going = true; x.held = x.open = false; x.heal = 0; x.key = -1; x.relMul = std::pow(10.f, -3.f / (t60 * (float)sr)); }

    Voice& alloc() {
        const auto heard = [&](const Voice& x) {
            if (isBNK4()) return x.env * x.rel * x.gain * (x.held ? 4.f : 1.f) / (1.f + (clock - x.age) / (float)sr);
            return std::max(x.env, .5f) * x.rel * most(x) * x.gain * (x.held ? 4.f : 1.f) / (1.f + (clock - x.age) / (float)sr);
        };
        Voice *best = nullptr, *any = nullptr, *free = nullptr; float low = 1e9f, lowAny = 1e9f; int n = 0;
        for (auto& x : v) { if (!x.r) { free = &x; continue; } const float q = heard(x); if (q < lowAny) { lowAny = q; any = &x; } if (x.going) continue; ++n; if (q < low) { low = q; best = &x; } }
        if (n >= kSounding && best) fadeOut(*best, .06f);
        return free ? *free : *any;
    }

    void knock(int key, float amount) {
        if (amount < .0001f || bank.knocks.empty()) return;
        Voice& x = alloc(); x = Voice(); x.r = &bank.knocks[rr++ % bank.knocks.size()]; stream(x).start(x.r); x.key = key; x.age = clock;
        x.inc = (float)(x.r->rate / sr * std::pow(2., (key - 72) / 60. + rnd() * .04)); x.gain = amount; x.env = 1;
    }

public:
    std::atomic<float> level[128]; std::atomic<bool> sustained, kept, softened;

    Engine(const Bank& b, const AtomicVelocityCurve& curve,
           const std::array<std::atomic<float>, 128>& fineTune,
           const std::array<std::atomic<float>, 128>& keyGain)
        : bank(b), velocityCurve(curve), fineTuneCents(fineTune), keyGainDb(keyGain) {
        for (int i = 0; i < 128; ++i) { level[i] = 0; }
        for (int i = 0; i < kParamCount; ++i) p[i] = kParams[i].def;
        applyFormatDefaults(b.format, p);
        sustained = kept = softened = false;
    }

    void prepare(double s, uint32_t maxBlockSize) {
        sr = s;
        const uint32_t scratch = std::max(8192u, maxBlockSize);
        for (auto& q : mechBuf) q.assign(scratch, 0.f);
        rev.init(s); limit.init(s);
        if (isBNK5()) strings.init(bank, kOpen, s);
        for (auto& x : v) x = Voice();
        eq.init(s); pedal = midFoot = mid = thump = shift = false;
        foot = false; footAnalog = 0; softFoot = 0; lift = 0;
        sustained = kept = softened = false; awake = 0;
        std::memset(sost, 0, sizeof sost); std::memset(down, 0, sizeof down); std::memset(turn, 0, sizeof turn);
        const float k = 1 - std::exp(-1.f / (.02f * (float)s));
        tone.k = room.k = vol.k = bend.k = k;
        for (int i = 0; i < kParamCount; ++i) set(i, p[i]);
        tone.jump(tone.t); room.jump(room.t); vol.jump(vol.t); bend.jump(1);
    }

    float get(int i) const { return p[i]; }
    void set(int i, float x) {
        p[i] = std::min(kParams[i].max, std::max(kParams[i].min, x));
        if (i == kTone) tone.set(p[i] / 100);
        if (i == kRoom) {
            // BNK4: squared response / BNK5: linear
            if (isBNK4()) room.set(p[i] * p[i] / 10000);
            else room.set(p[i] * .0125f);
        }
        if (i == kVolume) vol.set(p[i] <= -36 ? 0.f : std::pow(10.f, (p[i] + 1) / 20));
    }

    void on(int key, int vel) {
        const Region *fit[8], *r; int n = 0;

        int group;
        float gainScale = 1.f;
        if (isBNK4()) {
            // BNK4: set selected by felt/behind state.
            const bool felt = p[kSoft] > .5f;
            const int set = felt ? (p[kSostenuto] > .5f ? 2 : 1) : 0;
            group = bank.pickAt(set, key, vel);
            if (felt) gainScale = 0.562f;  // kLoss: quiet pedal is 5 dB softer
        } else {
            // BNK5: set 0, with una corda velocity reduction.
            const float una = soft();
            group = bank.pickAt(0, key, std::max(1, (int)(vel * (1 - .15f * una) + .5f)));
            gainScale = std::pow(10.f, -.125f * una);
        }

        for (auto& q : bank.notes) if (q.group == group && n < 8) fit[n++] = &q;
        if (!n) return; r = fit[turn[key]++ % n];
        const float a = vel / 127.f;

        // Same-key repeated note handling.
        for (auto& x : v) if (x.r && x.note && x.key == key && !x.held) {
            if (isBNK4()) { x.held = true; if (clock - x.let <= instant()) x.heal = x.relWas; }
            else { lifted(x); if (clock - x.let <= instant()) { x.heal = x.relWas; x.t = x.tWas; } }
        }
        if (isBNK5()) {
            for (auto& x : v) if (x.r && x.r->kind == 2 + kRinging && !x.going && x.key == key && clock - x.age <= instant()) fadeOut(x, .03f);
        }
        for (;;) {
            Voice* least = nullptr; float low = 1e9f; int ringing = 0;
            for (auto& x : v) if (x.r && x.note && x.held && x.key == key) {
                ++ringing;
                const float q = isBNK4() ? x.gain * x.rel / (1 + (clock - x.age) / (float)sr)
                                         : x.gain * x.rel * most(x) / (1 + (clock - x.age) / (float)sr);
                if (q < low) { low = q; least = &x; }
            }
            if (ringing < 8) break; fadeOut(*least, 1.5f);
        }

        Voice& x = alloc(); x = Voice(); x.r = r; stream(x).start(r); x.key = key; x.note = x.held = x.open = true; x.age = clock;

        // Tuning: preserved PKCubed math + optional per-key fine-tune override.
        const float fineTune = fineTuneCents[key].load(std::memory_order_relaxed);
        const float cents = (key - r->root) * 100.f - r->cents * (1 - p[kTuning] / 100) + rnd() * 14.f * p[kDrift] / 100 + fineTune;
        x.inc = (float)(r->rate / sr * std::pow(2., cents / 1200.));
        const float keyTrimDb = keyGainDb[key].load(std::memory_order_relaxed);
        const float keyTrim = (keyTrimDb != 0.f) ? std::pow(10.f, keyTrimDb / 20.f) : 1.f;
        x.gain = velocityCurve.strength(vel) * gainScale * keyTrim;

        const float at = p[kSoften] / 1000 * (float)sr; x.envInc = at < 1 ? 1.f : 1.f / at;

        // Played softer than recorded: a little darker.
        const float open = isBNK4() ? 1 - std::max(0, r->vel - vel) * .0115f
                                     : 1 - std::max(0, r->vel - vel) * .0115f - .4f * soft();
        const float fc = std::min((float)sr * .45f, 440.f * std::pow(2.f, (key - 69) / 12.f) * 1.5f + 500.f * std::pow(2.f, open * 5.2f)); x.lpK = 1 - std::exp(-2 * (float)M_PI * fc / (float)sr);
        x.rate = (.35f + .25f * std::fabs(rnd())) * 2 * (float)M_PI / (float)sr; x.phase = rnd() * (float)M_PI;
        down[key] = true;
        if (isBNK5()) hit[key] = (uint8_t)vel;

        const float k = p[kKnock] / 1000;
        knock(key, k * (.25f + .75f * a));
        if (isBNK4()) noise(kTap, key, .12f * std::sqrt(velocityCurve.strength(vel)));
        else noise(kTap, key, .021f * std::sqrt(velocityCurve.strength(vel)));
    }

    void unpackAhead(uint32_t n) {
        int playing = 0; for (auto& x : v) if (x.r && !stream(x).ends()) ++playing;
        for (int todo = playing ? 1 + (int)(playing * std::min(n, 4096u) * 2 / Stream::kBlock) : 0; todo > 0; --todo) {
            Voice* next = nullptr; float soon = 1e9f; for (auto& x : v) if (x.r && stream(x).space((uint32_t)x.pos)) { const float t = stream(x).left((uint32_t)x.pos) / x.inc; if (t < soon) { soon = t; next = &x; } }
            if (!next) break; stream(*next).step((uint32_t)next->pos);
        }
    }

    uint32_t instant() const { return (uint32_t)(sr * .05); }

    void letGo(Voice& x) {
        if (isBNK4()) {
            // BNK4: simple release envelope.
            x.held = x.open = false; x.let = clock; x.relWas = x.heal > 0 ? x.heal : x.rel; x.heal = 0;
            x.relMul = relTime(x.key, p[kRelease]);
        } else {
            // BNK5: damper curve system.
            x.held = x.open = false; x.let = clock; x.relWas = x.heal > 0 ? x.heal : x.rel; x.tWas = x.t; x.relMul = 1; x.heal = 0; x.hold = (clock - x.age) / (float)sr; x.wait = std::max(0.f, soonest(x.key) - x.hold) * (float)sr; x.hold = std::max(x.hold, soonest(x.key)); if (x.wait <= 0) damp(x);
        }
    }

    void fallBack(int key) {
        if (isBNK4()) noise(kLift, key, .04f);
        else noise(kLift, key, .024f * (.6f + .4f * hit[key] / 127.f));
    }

    void off(int key) {
        if (!down[key]) return;
        Voice *newest = nullptr, *other = nullptr; for (auto& x : v) if (x.r && x.note && x.open && x.key == key) { if (!newest || clock - x.age < clock - newest->age) { other = newest; newest = &x; } else other = &x; }
        if (newest && other) { const bool swap = clock - newest->age <= instant(); (swap ? other : newest)->open = false; if (!swap) fallBack(key); return; }
        if (newest) newest->open = false;
        down[key] = false; knock(key, p[kKnock] / 1000 * .22f); fallBack(key);
        if (isBNK4()) { if (!pedal) for (auto& x : v) if (x.r && x.note && x.held && x.key == key) letGo(x); }
        else { if (!free(key)) for (auto& x : v) if (x.r && x.note && x.held && x.key == key) letGo(x); }
    }

    void midi(const uint8_t* d, uint32_t n) {
        if (n < 3) return; pedals(); const int st = d[0] & 0xF0, a = d[1] & 127, b = d[2] & 127;
        if (st == 0x90 && b) on(a, b); else if (st == 0x80 || st == 0x90) off(a);
        else if (st == 0xE0) bend.set(std::pow(2.f, ((b * 128 + a) - 8192) / 8192.f * 2 / 12));
        else if (st == 0xB0 && a == 64) {
            if (isBNK4()) { foot = b >= 64; pedals(); }
            else { footAnalog = b / 127.f; pedals(); }
        }
        else if (st == 0xB0 && a == 66 && isBNK5()) { midFoot = b >= 64; pedals(); }
        else if (st == 0xB0 && a == 67 && isBNK5()) softFoot = b / 127.f;
        else if (st == 0xB0 && a == 121) { foot = false; footAnalog = 0; softFoot = 0; midFoot = false; pedals(); }
        else if (st == 0xB0 && (a == 120 || a == 123)) {
            foot = false; footAnalog = 0; midFoot = false;
            std::memset(down, 0, sizeof down);
            if (isBNK5()) std::memset(sost, 0, sizeof sost);
            pedals();
            for (auto& x : v) if (x.r && a == 120) fadeOut(x, .015f); else if (x.r && x.note && x.held) letGo(x);
        }
    }

    // Zero heap allocations. small[] pre-sized in prepare().
    void render(float* L, float* R, uint32_t n) {
        pedals(); unpackAhead(n);
        const float hk = 1 - std::exp(-1 / (.004f * (float)sr)), dr = p[kDrift] / 100 * .011f;
        float pk = 0, gk = 0, k1 = 0, k2 = 0;
        if (isBNK5()) {
            pk = 1 - std::exp(-1 / (.025f * (float)sr));
            gk = 1 - std::exp(-1 / (.002f * (float)sr));
            k1 = 1 - std::exp(-2 * (float)M_PI * 300 / (float)sr);
            k2 = 1 - std::exp(-2 * (float)M_PI * 2000 / (float)sr);
        }
        for (uint32_t i = 0; i < n; ++i) { L[i] = R[i] = 0; }
        float *mL = mechBuf[0].data(), *mR = mechBuf[1].data(); std::fill_n(mL, n, 0.f); std::fill_n(mR, n, 0.f);

        if (isBNK5()) {
            for (auto& x : v) if (x.r && x.wait > 0 && (x.wait -= n) <= 0) damp(x);
        }

        const float b0 = bend.v; for (uint32_t i = 0; i < n; ++i) bend.next(); const float bs = n ? (bend.v - b0) / n : 0;
        for (auto& x : v) {
            if (!x.r) continue; Stream& s = stream(x); const double end = x.r->frames;
            const bool own = isBNK4() ? (x.r->kind >= 2) : (x.r->kind >= 2 && x.r->kind != 2 + kRinging);
            float *oL = own ? mL : L, *oR = own ? mR : R; float to[3] = {x.g[0], x.g[1], x.g[2]};
            for (uint32_t i = 0; i < n; ++i) {
                if (x.pos >= end || x.rel < 1e-5f || (isBNK5() && x.curve && !x.held && most(x) < 3e-5f)) { x.r = nullptr; break; }
                const uint32_t k = (uint32_t)x.pos; const float f = (float)(x.pos - k); while (!s.ready(k)) s.step(k); const int16_t* q = s.at(k); float o[2];
                for (int c = 0; c < 2; ++c) { const float a = k ? q[c - 2] : 0.f, b = q[c], d = q[c + 2], e = q[c + 4]; const float c1 = .5f * (d - a), c2 = a - 2.5f * b + 2 * d - .5f * e, c3 = .5f * (e - a) + 1.5f * (b - d); o[c] = (((c3 * f + c2) * f + c1) * f + b) * (1 / 32768.f); }
                if (!x.held && x.note) x.rel *= x.relMul; else if (x.heal > 0) { x.rel += (x.heal - x.rel) * hk; if (x.heal - x.rel < 1e-4f) { x.rel = x.heal; x.heal = 0; } }
                const float en = x.env >= 1 ? 1.f : x.env * x.env * (3 - 2 * x.env); if (x.env < 1) x.env = std::min(1.f, x.env + x.envInc);
                x.lpL += (o[0] - x.lpL) * x.lpK; x.lpR += (o[1] - x.lpR) * x.lpK; const float g = x.gain * x.rel * en; float wl = x.lpL, wr = x.lpR;

                if (isBNK5() && x.curve) {
                    if (!x.held) x.t += x.sink; if (!(i & 15)) for (int c = 0; c < 3; ++c) to[c] = left(x, c);
                    for (int c = 0; c < 3; ++c) x.g[c] += (to[c] - x.g[c]) * gk; x.lo[0] += (wl - x.lo[0]) * k1; x.lo[1] += (wr - x.lo[1]) * k1; x.mi[0] += (wl - x.mi[0]) * k2; x.mi[1] += (wr - x.mi[1]) * k2;
                    wl = x.lo[0] * x.g[0] + (x.mi[0] - x.lo[0]) * x.g[1] + (wl - x.mi[0]) * x.g[2]; wr = x.lo[1] * x.g[0] + (x.mi[1] - x.lo[1]) * x.g[1] + (wr - x.mi[1]) * x.g[2];
                }

                if (isBNK5()) x.pow += ((wl * wl + wr * wr) * .5f * x.gain * x.gain * en * en - x.pow) * pk;
                oL[i] += wl * g * x.toL; oR[i] += wr * g * x.toR;
                float w = 0; if (dr > 0 && x.note) { x.phase += x.rate; w = std::sin(x.phase) * dr; }
                x.pos += x.inc * (b0 + bs * i) * (1 + w);
            }
        }

        // Resonance: BNK5 only, and skipped entirely when p[kRing] == 0.
        const float along = isBNK5() ? p[kRing] * p[kRing] / 2500 : 0.f;
        const bool resonanceActive = along > 0.f && strings.active();
        for (uint32_t i = 0; i < n; ++i) {
            float l = L[i], r = R[i], a = 0.f, b = 0.f;
            if (resonanceActive) { const float in = (l + r) * .5f; strings.run(in, lift, a, b); l += a * along; r += b * along; }
            const float t = tone.next(); if (!(i & 31)) eq.set(std::fabs(t - tone.t) < 1e-4f ? tone.t : t);
            l = eq.run(0, l) + mL[i]; r = eq.run(1, r) + mR[i];
            rev.run(l, r, a, b); const float w = room.next(), g = vol.next(); L[i] = (l + a * w) * g; R[i] = (r + b * w) * g; limit.run(L[i], R[i]);
        }

        clock += n; if (awake < 1u << 30) awake += n;
        float lv[128] = {};
        for (auto& x : v) if (x.r && x.note && x.key >= 0) {
            const float level = isBNK4() ? x.gain * x.rel * std::exp(-(float)(clock - x.age) / (float)sr * .5f)
                                          : x.gain * x.rel * most(x) * std::exp(-(float)(clock - x.age) / (float)sr * .5f);
            lv[x.key] = std::max(lv[x.key], level);
        }
        for (int i = 0; i < 128; ++i) level[i].store(lv[i], std::memory_order_relaxed);
    }
};

} // namespace PKCubedPiano
} // namespace Fanfare
