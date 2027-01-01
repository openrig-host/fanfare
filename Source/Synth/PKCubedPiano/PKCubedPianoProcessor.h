// PKCubedPianoProcessor — thin JUCE-friendly wrapper around PKCubedPianoEngine.
// Supports both BNK4 (Upright Piano) and BNK5 (Yamaha Grand Piano) from a
// single processor interface with format-aware parameter labels.
//
// Threading: processBlock() is audio-thread real-time safe (no locks, no
// allocations). All other methods may be called from the UI thread.
#pragma once

#include <JuceHeader.h>

#include <array>
#include <atomic>
#include <memory>
#include <string>

#include "InstrumentConfig.hpp"
#include "VelocityCurve.hpp"
#include "PKCubedPianoEngine.hpp"

namespace Fanfare {

// Unified parameter indices (superset of both formats).
// See Params.hpp for the full mapping table.
struct PKCubedPianoParam {
    enum Index {
        Knock = 0,
        Tone,
        Soften,
        Release,
        Drift,
        Tuning,
        Room,
        Volume,
        SoftPedal_QuietPedal,   // BNK5: soft pedal / BNK4: quiet (felt) pedal
        KeyTaps_Mechanics,      // BNK5: key taps / BNK4: mechanics noises
        Sustain,
        Sostenuto_FeltBehind,   // BNK5: sostenuto / BNK4: felt from behind
        Hammers,                // BNK5 only
        Pedals,                 // BNK5 only
        Resonance,              // BNK5 only
        Count
    };
};

class PKCubedPianoProcessor {
public:
    PKCubedPianoProcessor();
    ~PKCubedPianoProcessor();

    // ---- Bank lifecycle (UI thread) ----

    bool loadBankFromFile(const juce::File& file);
    void unloadBank();

    bool isLoaded() const;
    PKCubedPiano::BankFormat bankFormat() const;
    juce::String getLastError() const;

    // Format capability queries.
    bool hasDampers() const;
    bool hasResonator() const;
    bool hasHalfPedal() const;
    bool hasSostenuto() const;
    bool hasFeltSets() const;

    // ---- Audio thread ----

    void prepare(double sampleRate, int maxBlockSize);
    void reset();
    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages);

    // ---- Parameters (audio-thread safe for set/get) ----

    void setParameter(int index, float value);
    float getParameter(int index) const;
    int getParameterCount() const { return PKCubedPianoParam::Count; }

    // Returns a format-appropriate display name for a parameter.
    juce::String getParameterName(int index) const;

    // Named parameter accessors.
    void setKnock(float v)     { setParameter(PKCubedPianoParam::Knock, v); }
    void setTone(float v)      { setParameter(PKCubedPianoParam::Tone, v); }
    void setSoften(float v)    { setParameter(PKCubedPianoParam::Soften, v); }
    void setRelease(float v)   { setParameter(PKCubedPianoParam::Release, v); }
    void setDrift(float v)     { setParameter(PKCubedPianoParam::Drift, v); }
    void setTuning(float v)    { setParameter(PKCubedPianoParam::Tuning, v); }
    void setRoom(float v)      { setParameter(PKCubedPianoParam::Room, v); }
    void setVolume(float v)    { setParameter(PKCubedPianoParam::Volume, v); }
    void setResonance(float v) { setParameter(PKCubedPianoParam::Resonance, v); }

    float getKnock() const     { return getParameter(PKCubedPianoParam::Knock); }
    float getTone() const      { return getParameter(PKCubedPianoParam::Tone); }
    float getSoften() const    { return getParameter(PKCubedPianoParam::Soften); }
    float getRelease() const   { return getParameter(PKCubedPianoParam::Release); }
    float getDrift() const     { return getParameter(PKCubedPianoParam::Drift); }
    float getTuning() const    { return getParameter(PKCubedPianoParam::Tuning); }
    float getRoom() const      { return getParameter(PKCubedPianoParam::Room); }
    float getVolume() const    { return getParameter(PKCubedPianoParam::Volume); }
    float getResonance() const { return getParameter(PKCubedPianoParam::Resonance); }

    // ---- Felt/quiet pedal (BNK4) ----

    void setFeltPedal(bool down)    { setParameter(PKCubedPianoParam::SoftPedal_QuietPedal, down ? 1.f : 0.f); }
    void setFeltBehind(bool behind) { setParameter(PKCubedPianoParam::Sostenuto_FeltBehind, behind ? 1.f : 0.f); }
    bool isFeltPedalDown() const    { return getParameter(PKCubedPianoParam::SoftPedal_QuietPedal) > 0.5f; }
    bool isFeltBehind() const       { return getParameter(PKCubedPianoParam::Sostenuto_FeltBehind) > 0.5f; }

    // ---- Velocity curve (UI thread for setters) ----

    // Applies a built-in preset: 0=Classical, 1=Stage, 2=Studio, 3=UprightDefault.
    void setVelocityPreset(int presetIndex);
    void setVelocityCurve(const PKCubedPiano::VelocityCurveConfig& config);
    int getVelocityHardFrom() const;

    // ---- Per-key fine-tune (lock-free) ----

    void setFineTuneCents(int key, float cents);
    float getFineTuneCents(int key) const;
    void resetFineTune();

    // ---- UI feedback ----

    float getKeyLevel(int key) const;
    bool isSustainActive() const;
    bool isSostenutoActive() const;
    bool isSoftActive() const;

    // ---- State persistence ----

    juce::var getState() const;
    void applyState(const juce::var& state);

    std::atomic<bool> enabled{false};

private:
    std::unique_ptr<PKCubedPiano::PKCubedPianoEngine> engine_;
    juce::String lastError_;

    std::array<std::atomic<float>, PKCubedPianoParam::Count> params_;
    PKCubedPiano::VelocityCurveConfig velocityConfig_;

    void applyCachedParameters();
    void pushMidiToEngine(const juce::MidiMessage& msg, PKCubedPiano::PKCubedPianoEngine& eng);
};

} // namespace Fanfare
