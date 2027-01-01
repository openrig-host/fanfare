// Runtime-editable velocity curve for the unified Fanfare PKCubed Piano engine.
// Supports both BNK4 (Upright) and BNK5 (Yamaha Grand) with format-appropriate presets.
//
// Upstream defaults:
//   BNK5 Yamaha:  vel={1,30,55,85,100,115,127}  dB={-42,-28,-17.5,-6,0,5,8}  hardFrom=118  scale=0.50
//   BNK4 Upright: vel={1,30,64,100,127}          dB={-40,-24,-14,0,3.1}       (no hard)     scale=0.70
#pragma once

#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace Fanfare {
namespace PKCubedPiano {

// ---------------------------------------------------------------------------
// VelocityCurveConfig — describes a 7-point velocity-to-dB curve plus the
// hardFrom threshold and an optional input velocity-shaping stage.
// ---------------------------------------------------------------------------
struct VelocityCurveConfig {
    static constexpr int kNumPoints = 7;

    std::array<float, kNumPoints> velocities{};
    std::array<float, kNumPoints> gainsDb{};

    // Velocity at which "hard" samples (recorded ff) become eligible.
    // BNK4 has no hard samples; hardFrom is ignored for BNK4.
    int hardFrom = 118;

    // Overall output scale (BNK5 uses 0.50, BNK4 uses 0.70).
    float outputScale = 0.50f;

    // Input velocity shaping (matches Grand73Processor::shapeVelocityNorm).
    int    shapeMode  = 1;      // 0=Soft, 1=Linear, 2=Hard
    float  shapeCurve = 0.0f;   // -1..1 fine adjustment
    float  shapeMidX  = 0.5f;   // 0.15..0.85 midpoint warp
    int    shapeMin   = 1;      // output velocity floor (1..126)
    int    shapeMax   = 127;    // output velocity ceiling (2..127)

    // ---- Built-in presets ----

    // BNK5 Yamaha upstream default: -42 dB to +8 dB, hardFrom = 118.
    static VelocityCurveConfig classical() {
        VelocityCurveConfig c;
        c.velocities = { 1.f, 30.f, 55.f, 85.f, 100.f, 115.f, 127.f };
        c.gainsDb    = { -42.f, -28.f, -17.5f, -6.f, 0.f, 5.f, 8.f };
        c.hardFrom   = 118;
        c.outputScale = 0.50f;
        return c;
    }

    // Tighter live-band dynamic floor: -26 dB to +6 dB, hardFrom = 108.
    static VelocityCurveConfig stage() {
        VelocityCurveConfig c;
        c.velocities = { 1.f, 30.f, 55.f, 85.f, 100.f, 115.f, 127.f };
        c.gainsDb    = { -26.f, -18.f, -11.f, -4.f, 0.f, 3.5f, 6.f };
        c.hardFrom   = 108;
        c.outputScale = 0.50f;
        return c;
    }

    // Balanced middle ground: -34 dB to +7 dB, hardFrom = 114.
    static VelocityCurveConfig studio() {
        VelocityCurveConfig c;
        c.velocities = { 1.f, 30.f, 55.f, 85.f, 100.f, 115.f, 127.f };
        c.gainsDb    = { -34.f, -23.f, -14.f, -5.f, 0.f, 4.f, 7.f };
        c.hardFrom   = 114;
        c.outputScale = 0.50f;
        return c;
    }

    // BNK4 Upright upstream default: 5-point curve expanded to 7 points.
    // Upstream: {1,-40}, {30,-24}, {64,-14}, {100,0}, {127,3.1} with 0.70 scale.
    // No hard samples in BNK4, so hardFrom is set to 128 (never reached).
    static VelocityCurveConfig uprightDefault() {
        VelocityCurveConfig c;
        // Expand 5 upstream points to 7 by interpolating:
        //   1->-40, 30->-24, 64->-14, 100->0, 127->3.1
        // Add intermediate points at 47 and 82 for smoother 7-point curve.
        c.velocities = { 1.f, 30.f, 47.f, 64.f, 82.f, 100.f, 127.f };
        c.gainsDb    = { -40.f, -24.f, -19.f, -14.f, -7.f, 0.f, 3.1f };
        c.hardFrom   = 128;  // BNK4 has no hard samples
        c.outputScale = 0.70f;
        return c;
    }

    // ---- Validation ----

    bool isValid() const {
        for (int i = 0; i < kNumPoints; ++i) {
            if (!std::isfinite(velocities[i]) || !std::isfinite(gainsDb[i]))
                return false;
            if (i > 0 && velocities[i] <= velocities[i - 1])
                return false;
        }
        if (velocities[0] < 0.f || velocities[kNumPoints - 1] > 127.f)
            return false;
        if (hardFrom < 1 || hardFrom > 128)
            return false;
        if (!std::isfinite(outputScale) || outputScale <= 0.f)
            return false;
        return true;
    }

    // ---- Curve lookup ----

    // Returns the gain (linear) for a given MIDI velocity [0, 127].
    float strength(int vel) const {
        const int v = vel < 0 ? 0 : (vel > 127 ? 127 : vel);
        int i = 0;
        while (i < kNumPoints - 2 && v > velocities[i + 1])
            ++i;
        const float v0 = velocities[i], v1 = velocities[i + 1];
        const float db0 = gainsDb[i], db1 = gainsDb[i + 1];
        const float t = (v1 > v0) ? (v - v0) / (v1 - v0) : 0.f;
        const float db = db0 + (db1 - db0) * t;
        return outputScale * std::pow(10.f, db / 20.f);
    }

    // Applies the input velocity-shaping stage (matches Grand73Processor::shapeVelocityNorm).
    float shapeVelocityNorm(float inNorm) const {
        const float x = inNorm < 0.f ? 0.f : (inNorm > 1.f ? 1.f : inNorm);
        const float mx = shapeMidX < 0.15f ? 0.15f : (shapeMidX > 0.85f ? 0.85f : shapeMidX);
        const float xWarpExp = std::log(0.5f) / std::log(mx);
        const float xw = (x > 0.0f) ? std::pow(x, xWarpExp) : 0.0f;
        const float fine = shapeCurve < -1.f ? -1.f : (shapeCurve > 1.f ? 1.f : shapeCurve);
        const float baseExp = (shapeMode == 0) ? 0.65f : (shapeMode == 2 ? 1.55f : 1.0f);
        float expVal = baseExp * std::pow(2.0f, fine * 0.85f);
        if (expVal < 0.35f) expVal = 0.35f;
        if (expVal > 2.8f) expVal = 2.8f;
        const float curved = std::pow(xw, expVal);
        const int loI = shapeMin < 1 ? 1 : (shapeMin > 126 ? 126 : shapeMin);
        const int hiI = shapeMax < 2 ? 2 : (shapeMax > 127 ? 127 : shapeMax);
        const float lo = static_cast<float>(loI) / 127.0f;
        const float hi = static_cast<float>(hiI) / 127.0f;
        const float range = hi - lo > 0.01f ? hi - lo : 0.01f;
        float result = lo + curved * range;
        if (result < 0.01f) result = 0.01f;
        if (result > 1.0f) result = 1.0f;
        return result;
    }
};

// ---------------------------------------------------------------------------
// AtomicVelocityCurve — lock-free, audio-thread-safe velocity curve state.
// Double-buffered: the writer prepares a new buffer off-thread, then
// atomically swaps the active index.
// ---------------------------------------------------------------------------
class AtomicVelocityCurve {
public:
    AtomicVelocityCurve() {
        setConfig(VelocityCurveConfig::classical());
    }

    // Called from the UI / non-audio thread. Returns the new hardFrom.
    int setConfig(const VelocityCurveConfig& config) {
        if (!config.isValid())
            return hardFrom_.load(std::memory_order_relaxed);

        const int back = 1 - active_.load(std::memory_order_acquire);
        auto& buf = buffers_[back];

        for (int v = 0; v < 128; ++v)
            buf.gains[v] = config.strength(v);

        buf.shapeMode  = config.shapeMode;
        buf.shapeCurve = config.shapeCurve;
        buf.shapeMidX  = config.shapeMidX;
        buf.shapeMin   = config.shapeMin;
        buf.shapeMax   = config.shapeMax;
        buf.hardFrom   = config.hardFrom;

        hardFrom_.store(config.hardFrom, std::memory_order_release);
        active_.store(back, std::memory_order_release);
        return config.hardFrom;
    }

    // Audio-thread safe: returns the gain for a MIDI velocity [0, 127].
    float strength(int vel) const {
        const int v = vel < 0 ? 0 : (vel > 127 ? 127 : vel);
        const int idx = active_.load(std::memory_order_acquire);
        return buffers_[idx].gains[v];
    }

    int hardFrom() const {
        return hardFrom_.load(std::memory_order_acquire);
    }

    // Audio-thread safe: applies input velocity shaping.
    float shapeVelocityNorm(float inNorm) const {
        const int idx = active_.load(std::memory_order_acquire);
        const auto& buf = buffers_[idx];
        const float x = inNorm < 0.f ? 0.f : (inNorm > 1.f ? 1.f : inNorm);
        const float mx = buf.shapeMidX < 0.15f ? 0.15f : (buf.shapeMidX > 0.85f ? 0.85f : buf.shapeMidX);
        const float xWarpExp = std::log(0.5f) / std::log(mx);
        const float xw = (x > 0.0f) ? std::pow(x, xWarpExp) : 0.0f;
        const float fine = buf.shapeCurve < -1.f ? -1.f : (buf.shapeCurve > 1.f ? 1.f : buf.shapeCurve);
        const float baseExp = (buf.shapeMode == 0) ? 0.65f : (buf.shapeMode == 2 ? 1.55f : 1.0f);
        float expVal = baseExp * std::pow(2.0f, fine * 0.85f);
        if (expVal < 0.35f) expVal = 0.35f;
        if (expVal > 2.8f) expVal = 2.8f;
        const float curved = std::pow(xw, expVal);
        const int loI = buf.shapeMin < 1 ? 1 : (buf.shapeMin > 126 ? 126 : buf.shapeMin);
        const int hiI = buf.shapeMax < 2 ? 2 : (buf.shapeMax > 127 ? 127 : buf.shapeMax);
        const float lo = static_cast<float>(loI) / 127.0f;
        const float hi = static_cast<float>(hiI) / 127.0f;
        const float range = hi - lo > 0.01f ? hi - lo : 0.01f;
        float result = lo + curved * range;
        if (result < 0.01f) result = 0.01f;
        if (result > 1.0f) result = 1.0f;
        return result;
    }

private:
    struct CurveBuffer {
        std::array<float, 128> gains{};
        int   shapeMode  = 1;
        float shapeCurve = 0.0f;
        float shapeMidX  = 0.5f;
        int   shapeMin   = 1;
        int   shapeMax   = 127;
        int   hardFrom   = 118;
    };

    CurveBuffer buffers_[2];
    std::atomic<int> active_{0};
    std::atomic<int> hardFrom_{118};
};

} // namespace PKCubedPiano
} // namespace Fanfare
