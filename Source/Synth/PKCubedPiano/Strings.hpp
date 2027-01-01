// What rings along in the piano. How it answers was recorded by knocking on the wood, once with the sustain pedal down (all the strings are free) and once with it up
// (only the wood, the metal frame and the top strings, which have no dampers). Everything played is run through that answer, so what rings along keeps its own pitch,
// as in the piano (a convolution, in blocks of 512 samples).
// Vendored from PKCubed VST-Yamaha-Grand-Piano (MIT / CC BY 4.0).
// https://github.com/PKCubed/VST-Yamaha-Grand-Piano
// BNK5 (Yamaha Grand) only — BNK4 (Upright) has no FFT resonator.
#pragma once

#if defined(_MSC_VER) && !defined(_USE_MATH_DEFINES)
# define _USE_MATH_DEFINES
#endif
#include <cmath>
#ifndef M_PI
# define M_PI 3.14159265358979323846
#endif

#include "Bank.hpp"
#include <algorithm>
#include <complex>
#include <memory>
#include <vector>

namespace Fanfare {
namespace PKCubedPiano {

class Resonator {
    typedef std::complex<float> C; static constexpr int B = 512, N = 2 * B; int parts = 0, bins = 0, at = 0, now = 0; bool quiet = true; float gate = 1, free = 0, nearLift = 0, loud = 0, up = 1, off = 1, fall = 1, was = -1, rate = 48000;
    void clear() { std::fill(X.begin(), X.end(), C()); std::fill(in.begin(), in.end(), 0.f); std::fill(outL.begin(), outL.end(), 0.f); outR = outL; at = now = 0; gate = 1; free = nearLift = loud = 0; quiet = true; }
    std::vector<C> HL, HR, X, turn, w; std::vector<int> rev; std::vector<float> in, outL, outR;
    void fft(C* a, bool back) {
        for (int i = 0; i < N; ++i) if (i < rev[i]) std::swap(a[i], a[rev[i]]);
        for (int len = 2; len <= N; len <<= 1) for (int i = 0, s = N / len; i < N; i += len) for (int j = 0; j < len / 2; ++j) {
            const C t = turn[j * s]; const float c = t.real(), d = back ? -t.imag() : t.imag(), x = a[i + j + len / 2].real(), y = a[i + j + len / 2].imag(); const C v(x * c - y * d, x * d + y * c), u = a[i + j]; a[i + j] = u + v; a[i + j + len / 2] = u - v;
        }
    }
    void block() {
        for (int i = 0; i < N; ++i) w[i] = in[i]; std::copy(in.begin() + B, in.end(), in.begin()); fft(w.data(), false); now = (now + parts - 1) % parts; std::copy(w.begin(), w.begin() + bins, X.begin() + (size_t)now * bins);
        float *l = sumL.data(), *r = sumR.data(); std::fill(sumL.begin(), sumL.end(), 0.f); std::fill(sumR.begin(), sumR.end(), 0.f);
        for (int p = 0; p < parts; ++p) {
            const float *x = (const float*)&X[(size_t)((now + p) % parts) * bins], *a = (const float*)&HL[(size_t)p * bins], *b = (const float*)&HR[(size_t)p * bins];
            for (int i = 0; i < 2 * bins; i += 2) { l[i] += x[i] * a[i] - x[i + 1] * a[i + 1]; l[i + 1] += x[i] * a[i + 1] + x[i + 1] * a[i]; r[i] += x[i] * b[i] - x[i + 1] * b[i + 1]; r[i + 1] += x[i] * b[i + 1] + x[i + 1] * b[i]; }
        }
        std::fill(w.begin(), w.end(), C()); w[0] = C(l[0], r[0]); w[B] = C(l[2 * B], r[2 * B]); for (int i = 1; i < B; ++i) { const C a(l[2 * i], l[2 * i + 1]), b(r[2 * i], r[2 * i + 1]), j(0, 1); w[i] = a + j * b; w[N - i] = std::conj(a) + j * std::conj(b); }
        fft(w.data(), true); for (int i = 0; i < B; ++i) { outL[i] = w[B + i].real() / N; outR[i] = w[B + i].imag() / N; }
    }
    std::vector<float> sumL, sumR;
public:
    void init(const Bank& bank, int kind, double sr) {
        parts = 0; const auto& all = bank.noises[0][kind]; if (all.empty()) return; const Region& q = all[0]; std::vector<float> s; s.reserve((size_t)q.frames * 2); { std::unique_ptr<Stream> d(new Stream); d->start(&q); for (uint32_t k = 0; k + 4 < q.frames; ++k) { while (!d->ready(k)) d->step(k); const int16_t* a = d->at(k); s.push_back(a[0] / 32768.f); s.push_back(a[1] / 32768.f); } }
        const double step = q.rate / sr; const int len = (int)((s.size() / 2 - 4) / step) - B; if (len < B) return; parts = len / B; bins = B + 1; rate = (float)sr; const float g = q.cents * (float)step;
        rev.resize(N); turn.resize(N / 2); w.assign(N, C()); for (int i = 0, bits = 10; i < N; ++i) { int x = 0; for (int b = 0; b < bits; ++b) x |= ((i >> b) & 1) << (bits - 1 - b); rev[i] = x; } for (int i = 0; i < N / 2; ++i) turn[i] = std::polar(1.f, -2 * (float)M_PI * i / N);
        HL.assign((size_t)parts * bins, C()); HR = X = HL; sumL.assign(2 * bins, 0.f); sumR = sumL; in.assign(N, 0.f); outL.assign(B, 0.f); outR = outL; clear();
        for (int p = 0; p < parts; ++p) for (int c = 0; c < 2; ++c) {
            std::fill(w.begin(), w.end(), C()); for (int i = 0; i < B; ++i) { const double t = (p * (double)B + i + B) * step; const size_t k = (size_t)t; const float f = (float)(t - k); w[i] = g * (s[2 * k + c] * (1 - f) + s[2 * k + 2 + c] * f); }
            fft(w.data(), false); std::copy(w.begin(), w.begin() + bins, (c ? HR : HL).begin() + (size_t)p * bins);
        }
        up = 1 - std::exp(-1.f / (kOff * (float)sr)); off = 1 - std::exp(-1.f / (.01f * (float)sr)); was = -1;
    }

    // Returns true when the resonator has active parts (i.e. the FFT convolution will do work).
    bool active() const { return parts > 0; }

    // The felts do not leave the strings all at once, however quickly the pedal goes down: twice this long, in seconds.
    static constexpr float kOff = .06f;
    // One sample. lift: how far the dampers are up.
    void run(float x, float lift, float& l, float& r) {
        l = r = 0; if (!parts) return; if (lift > 0) quiet = false; else if (quiet) return;
        if (lift < free) free = nearLift = free + (lift - free) * off; else { nearLift += (lift - nearLift) * up; free += (nearLift - free) * up; } if (lift != was) { was = lift; fall = lift >= 1 ? 1.f : std::exp(-1.f / (.05f * std::pow(80.f, lift) * rate)); }
        gate *= fall; l = outL[at] * gate; r = outR[at] * gate; in[B + at] = x * free * gate;
        if (++at < B) return; at = 0; loud *= gate; if (lift <= 0 && loud < 1e-4f) { clear(); return; }
        if (gate < 1) { for (auto& q : X) q *= gate; for (int i = 0; i < B; ++i) in[i] *= gate; gate = 1; } if (lift > 0) loud = 1; block();
    }
};

} // namespace PKCubedPiano
} // namespace Fanfare
