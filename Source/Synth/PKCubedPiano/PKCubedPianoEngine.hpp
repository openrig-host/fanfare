// PKCubedPianoEngine — owns the Bank (loaded from disk), the Engine, the
// runtime velocity curve, and per-key fine-tune overrides.
// Supports both BNK4 (Upright) and BNK5 (Yamaha Grand) from a single engine.
//
// Threading model:
//   - loadBankFromFile / unloadBank / setVelocityCurve / setFineTuneCents:
//     call from UI or background thread, NEVER from the audio thread.
//   - prepare / reset / render / midi / setParameter / getParameter:
//     call from the audio thread. Zero locks, zero allocations.
//
// Bank handoff uses a std::shared_ptr<const LoadedState> with C++17
// std::atomic_load/std::atomic_store free functions. The audio thread takes
// a single atomic_load at entry to render()/midi(); the shared_ptr copy
// guarantees the LoadedState stays alive for the duration of the call even
// if the UI thread concurrently swaps or clears the active state. The old
// state is destroyed only after the last audio-thread reference drops.
#pragma once

#include <array>
#include <atomic>
#include <memory>
#include <string>
#include <vector>

#include "Bank.hpp"
#include "Engine.hpp"
#include "VelocityCurve.hpp"

namespace Fanfare {
namespace PKCubedPiano {

class PKCubedPianoEngine {
public:
    PKCubedPianoEngine();
    ~PKCubedPianoEngine();

    // ---- Bank lifecycle (non-audio thread) ----

    bool loadBankFromFile(const std::string& path);
    bool loadBankFromMemory(const uint8_t* data, size_t size);
    void unloadBank();

    bool isLoaded() const;
    BankFormat bankFormat() const;
    std::string lastError() const { return lastError_; }

    // ---- Velocity curve (non-audio thread for setters) ----

    int setVelocityCurve(const VelocityCurveConfig& config);
    void rebuildPickTable();
    const AtomicVelocityCurve& velocityCurve() const { return velocityCurve_; }

    // ---- Per-key fine-tune (audio-thread safe for reads) ----

    void setFineTuneCents(int key, float cents) {
        if (key >= 0 && key < 128)
            fineTuneCents_[key].store(cents, std::memory_order_release);
    }
    float getFineTuneCents(int key) const {
        if (key < 0 || key >= 128) return 0.f;
        return fineTuneCents_[key].load(std::memory_order_acquire);
    }
    void resetFineTune() {
        for (int i = 0; i < 128; ++i)
            fineTuneCents_[i].store(0.f, std::memory_order_release);
    }

    // ---- Per-key voicing gain in dB (audio-thread safe for reads) ----

    void setKeyGainDb(int key, float db) {
        if (key >= 0 && key < 128)
            keyGainDb_[key].store(db, std::memory_order_release);
    }
    float getKeyGainDb(int key) const {
        if (key < 0 || key >= 128) return 0.f;
        return keyGainDb_[key].load(std::memory_order_acquire);
    }
    void resetKeyGain() {
        for (int i = 0; i < 128; ++i)
            keyGainDb_[i].store(0.f, std::memory_order_release);
    }
    void applyDefaultVoicing(BankFormat format);

    // ---- Audio thread interface ----

    void prepare(double sampleRate, int maxBlockSize);
    void reset();
    void render(float* L, float* R, uint32_t n);
    void midi(const uint8_t* data, uint32_t n);

    void setParameter(int index, float value);
    float getParameter(int index) const;
    int parameterCount() const { return kParamCount; }

    float keyLevel(int key) const;
    bool sustainActive() const;
    bool sostenutoActive() const;
    bool softActive() const;

private:
    // Immutable once published. Bundles everything the audio thread needs
    // so a single shared_ptr swap atomically hands off the entire state.
    struct LoadedState {
        std::vector<uint8_t> bankData;   // owns the bytes Region::data points into
        std::unique_ptr<Bank> bank;
        std::unique_ptr<Engine> engine;
    };

    // Publishes a fully-built state atomically. The old state (if any) is
    // destroyed when the last audio-thread reference drops.
    void publishState(std::shared_ptr<const LoadedState> state);

    // Takes a snapshot of the current state for the audio thread.
    // Returns nullptr when no bank is loaded.
    std::shared_ptr<const LoadedState> snapshot() const {
        return std::atomic_load_explicit(&loadedState_, std::memory_order_acquire);
    }

    // Builds a LoadedState from an owned buffer. On failure returns nullptr
    // and sets lastError_.
    std::shared_ptr<const LoadedState> buildState(std::vector<uint8_t>&& data);

    std::shared_ptr<const LoadedState> loadedState_;
    AtomicVelocityCurve velocityCurve_;
    std::array<std::atomic<float>, 128> fineTuneCents_;
    std::array<std::atomic<float>, 128> keyGainDb_;

    std::string lastError_;

    double sampleRate_ = 44100.0;
    int maxBlockSize_ = 512;
};

} // namespace PKCubedPiano
} // namespace Fanfare
