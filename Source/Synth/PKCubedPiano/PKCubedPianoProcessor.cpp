#include "PKCubedPianoProcessor.h"

#include "Params.hpp"

namespace Fanfare {

PKCubedPianoProcessor::PKCubedPianoProcessor()
    : engine_(std::make_unique<PKCubedPiano::PKCubedPianoEngine>())
{
    for (int i = 0; i < PKCubedPianoParam::Count; ++i)
        params_[(size_t)i].store(PKCubedPiano::kParams[i].def, std::memory_order_relaxed);
    velocityConfig_ = PKCubedPiano::VelocityCurveConfig::classical();
}

PKCubedPianoProcessor::~PKCubedPianoProcessor() = default;

// ---------------------------------------------------------------------------
// Bank lifecycle
// ---------------------------------------------------------------------------

bool PKCubedPianoProcessor::loadBankFromFile(const juce::File& file) {
    if (!file.existsAsFile()) {
        lastError_ = "Bank file not found: " + file.getFullPathName();
        return false;
    }
    const std::string path = file.getFullPathName().toStdString();
    if (!engine_->loadBankFromFile(path)) {
        lastError_ = juce::String(engine_->lastError());
        return false;
    }
    lastError_.clear();

    // Apply format-specific parameter defaults for any params the user hasn't touched.
    applyCachedParameters();

    // Auto-select the format-appropriate default velocity curve.
    if (engine_->bankFormat() == PKCubedPiano::BankFormat::UprightBNK4)
        velocityConfig_ = PKCubedPiano::VelocityCurveConfig::uprightDefault();
    else
        velocityConfig_ = PKCubedPiano::VelocityCurveConfig::classical();
    engine_->setVelocityCurve(velocityConfig_);

    return true;
}

void PKCubedPianoProcessor::unloadBank() {
    engine_->unloadBank();
}

bool PKCubedPianoProcessor::isLoaded() const {
    return engine_->isLoaded();
}

PKCubedPiano::BankFormat PKCubedPianoProcessor::bankFormat() const {
    return engine_->bankFormat();
}

juce::String PKCubedPianoProcessor::getLastError() const {
    return lastError_;
}

bool PKCubedPianoProcessor::hasDampers() const {
    return engine_->bankFormat() == PKCubedPiano::BankFormat::GrandBNK5;
}

bool PKCubedPianoProcessor::hasResonator() const {
    return engine_->bankFormat() == PKCubedPiano::BankFormat::GrandBNK5;
}

bool PKCubedPianoProcessor::hasHalfPedal() const {
    return engine_->bankFormat() == PKCubedPiano::BankFormat::GrandBNK5;
}

bool PKCubedPianoProcessor::hasSostenuto() const {
    return engine_->bankFormat() == PKCubedPiano::BankFormat::GrandBNK5;
}

bool PKCubedPianoProcessor::hasFeltSets() const {
    return engine_->bankFormat() == PKCubedPiano::BankFormat::UprightBNK4;
}

// ---------------------------------------------------------------------------
// Audio thread
// ---------------------------------------------------------------------------

void PKCubedPianoProcessor::prepare(double sampleRate, int maxBlockSize) {
    engine_->prepare(sampleRate, maxBlockSize);
    applyCachedParameters();
}

void PKCubedPianoProcessor::reset() {
    engine_->reset();
}

void PKCubedPianoProcessor::pushMidiToEngine(const juce::MidiMessage& msg,
                                              PKCubedPiano::PKCubedPianoEngine& eng) {
    const int n = msg.getRawDataSize();
    if (n >= 3 && n <= 4) {
        uint8_t data[4] = {};
        std::memcpy(data, msg.getRawData(), (size_t)n);
        // Apply input velocity shaping to note-on messages.
        if ((data[0] & 0xF0) == 0x90 && data[2] > 0) {
            const float shaped = eng.velocityCurve().shapeVelocityNorm(
                static_cast<float>(data[2]) / 127.0f);
            data[2] = static_cast<uint8_t>(juce::jlimit(1, 127,
                static_cast<int>(shaped * 127.0f + 0.5f)));
        }
        eng.midi(data, 3);
    }
}

void PKCubedPianoProcessor::processBlock(juce::AudioBuffer<float>& buffer,
                                          juce::MidiBuffer& midiMessages) {
    const int numSamples = buffer.getNumSamples();
    if (numSamples <= 0)
        return;

    if (!enabled.load(std::memory_order_relaxed) || !engine_->isLoaded()) {
        buffer.clear();
        return;
    }

    float* L = buffer.getWritePointer(0);
    float* R = buffer.getNumChannels() > 1 ? buffer.getWritePointer(1) : L;

    // Sample-accurate MIDI: slice the block at each event's sample position.
    // Render the audio chunk before each event, push the event, then render
    // the remaining tail. This eliminates up-to-one-buffer of MIDI jitter.
    int pos = 0;
    for (const auto metadata : midiMessages) {
        const int eventPos = juce::jlimit(0, numSamples, metadata.samplePosition);
        if (eventPos > pos) {
            engine_->render(L + pos, R + pos, static_cast<uint32_t>(eventPos - pos));
            pos = eventPos;
        }
        pushMidiToEngine(metadata.getMessage(), *engine_);
    }
    if (pos < numSamples) {
        engine_->render(L + pos, R + pos, static_cast<uint32_t>(numSamples - pos));
    }
}

// ---------------------------------------------------------------------------
// Parameters
// ---------------------------------------------------------------------------

void PKCubedPianoProcessor::setParameter(int index, float value) {
    if (index < 0 || index >= PKCubedPianoParam::Count)
        return;
    const auto& info = PKCubedPiano::kParams[index];
    const float clamped = juce::jlimit(info.min, info.max, value);
    params_[(size_t)index].store(clamped, std::memory_order_release);
    engine_->setParameter(index, clamped);
}

float PKCubedPianoProcessor::getParameter(int index) const {
    if (index < 0 || index >= PKCubedPianoParam::Count)
        return 0.f;
    return params_[(size_t)index].load(std::memory_order_acquire);
}

juce::String PKCubedPianoProcessor::getParameterName(int index) const {
    const bool isBNK4 = engine_->bankFormat() == PKCubedPiano::BankFormat::UprightBNK4;
    switch (index) {
        case PKCubedPianoParam::Knock:              return "Knock";
        case PKCubedPianoParam::Tone:               return "Tone";
        case PKCubedPianoParam::Soften:             return "Soften";
        case PKCubedPianoParam::Release:            return "Release";
        case PKCubedPianoParam::Drift:              return "Drift";
        case PKCubedPianoParam::Tuning:             return "Tuning";
        case PKCubedPianoParam::Room:               return "Room";
        case PKCubedPianoParam::Volume:             return "Volume";
        case PKCubedPianoParam::SoftPedal_QuietPedal:
            return isBNK4 ? "Quiet Pedal" : "Soft Pedal";
        case PKCubedPianoParam::KeyTaps_Mechanics:
            return isBNK4 ? "Mechanics" : "Key Taps";
        case PKCubedPianoParam::Sustain:            return "Sustain";
        case PKCubedPianoParam::Sostenuto_FeltBehind:
            return isBNK4 ? "Felt Behind" : "Sostenuto";
        case PKCubedPianoParam::Hammers:            return "Hammers";
        case PKCubedPianoParam::Pedals:             return "Pedals";
        case PKCubedPianoParam::Resonance:          return "Resonance";
        default:                                    return "Unknown";
    }
}

void PKCubedPianoProcessor::applyCachedParameters() {
    for (int i = 0; i < PKCubedPianoParam::Count; ++i)
        engine_->setParameter(i, params_[(size_t)i].load(std::memory_order_relaxed));
}

// ---------------------------------------------------------------------------
// Velocity curve
// ---------------------------------------------------------------------------

void PKCubedPianoProcessor::setVelocityPreset(int presetIndex) {
    switch (presetIndex) {
        case 0:  velocityConfig_ = PKCubedPiano::VelocityCurveConfig::classical();     break;
        case 1:  velocityConfig_ = PKCubedPiano::VelocityCurveConfig::stage();         break;
        case 2:  velocityConfig_ = PKCubedPiano::VelocityCurveConfig::studio();        break;
        case 3:  velocityConfig_ = PKCubedPiano::VelocityCurveConfig::uprightDefault(); break;
        default: return;
    }
    engine_->setVelocityCurve(velocityConfig_);
}

void PKCubedPianoProcessor::setVelocityCurve(const PKCubedPiano::VelocityCurveConfig& config) {
    if (!config.isValid())
        return;
    velocityConfig_ = config;
    engine_->setVelocityCurve(config);
}

int PKCubedPianoProcessor::getVelocityHardFrom() const {
    return engine_->velocityCurve().hardFrom();
}

// ---------------------------------------------------------------------------
// Per-key fine-tune
// ---------------------------------------------------------------------------

void PKCubedPianoProcessor::setFineTuneCents(int key, float cents) {
    engine_->setFineTuneCents(key, cents);
}

float PKCubedPianoProcessor::getFineTuneCents(int key) const {
    return engine_->getFineTuneCents(key);
}

void PKCubedPianoProcessor::resetFineTune() {
    engine_->resetFineTune();
}

// ---------------------------------------------------------------------------
// UI feedback
// ---------------------------------------------------------------------------

float PKCubedPianoProcessor::getKeyLevel(int key) const {
    return engine_->keyLevel(key);
}

bool PKCubedPianoProcessor::isSustainActive() const {
    return engine_->sustainActive();
}

bool PKCubedPianoProcessor::isSostenutoActive() const {
    return engine_->sostenutoActive();
}

bool PKCubedPianoProcessor::isSoftActive() const {
    return engine_->softActive();
}

// ---------------------------------------------------------------------------
// State persistence
// ---------------------------------------------------------------------------

juce::var PKCubedPianoProcessor::getState() const {
    auto* o = new juce::DynamicObject();
    o->setProperty("enabled", enabled.load(std::memory_order_relaxed));
    for (int i = 0; i < PKCubedPianoParam::Count; ++i) {
        o->setProperty(juce::String("param_") + juce::String(i),
                       static_cast<double>(params_[(size_t)i].load(std::memory_order_relaxed)));
    }
    o->setProperty("velShapeMode", velocityConfig_.shapeMode);
    o->setProperty("velShapeCurve", static_cast<double>(velocityConfig_.shapeCurve));
    o->setProperty("velShapeMidX", static_cast<double>(velocityConfig_.shapeMidX));
    o->setProperty("velShapeMin", velocityConfig_.shapeMin);
    o->setProperty("velShapeMax", velocityConfig_.shapeMax);
    o->setProperty("velHardFrom", velocityConfig_.hardFrom);
    o->setProperty("velOutputScale", static_cast<double>(velocityConfig_.outputScale));
    for (int i = 0; i < PKCubedPiano::VelocityCurveConfig::kNumPoints; ++i) {
        o->setProperty(juce::String("velPtV_") + juce::String(i),
                       static_cast<double>(velocityConfig_.velocities[(size_t)i]));
        o->setProperty(juce::String("velPtDb_") + juce::String(i),
                       static_cast<double>(velocityConfig_.gainsDb[(size_t)i]));
    }
    // Per-key fine-tune.
    for (int k = 0; k < 128; ++k) {
        const float ft = engine_->getFineTuneCents(k);
        if (ft != 0.f)
            o->setProperty(juce::String("fineTune_") + juce::String(k), static_cast<double>(ft));
    }
    return juce::var(o);
}

void PKCubedPianoProcessor::applyState(const juce::var& state) {
    if (!state.isObject())
        return;
    enabled.store(static_cast<bool>(state.getProperty("enabled", false)), std::memory_order_release);
    for (int i = 0; i < PKCubedPianoParam::Count; ++i) {
        const juce::String key = juce::String("param_") + juce::String(i);
        if (state.hasProperty(key)) {
            const float v = static_cast<float>(static_cast<double>(state.getProperty(key, 0.0)));
            params_[(size_t)i].store(v, std::memory_order_release);
        }
    }
    applyCachedParameters();

    velocityConfig_.shapeMode  = static_cast<int>(state.getProperty("velShapeMode", 1));
    velocityConfig_.shapeCurve = static_cast<float>(static_cast<double>(state.getProperty("velShapeCurve", 0.0)));
    velocityConfig_.shapeMidX  = static_cast<float>(static_cast<double>(state.getProperty("velShapeMidX", 0.5)));
    velocityConfig_.shapeMin   = static_cast<int>(state.getProperty("velShapeMin", 1));
    velocityConfig_.shapeMax   = static_cast<int>(state.getProperty("velShapeMax", 127));
    velocityConfig_.hardFrom   = static_cast<int>(state.getProperty("velHardFrom", 118));
    velocityConfig_.outputScale = static_cast<float>(static_cast<double>(state.getProperty("velOutputScale", 0.5)));
    for (int i = 0; i < PKCubedPiano::VelocityCurveConfig::kNumPoints; ++i) {
        const juce::String kv = juce::String("velPtV_") + juce::String(i);
        const juce::String kd = juce::String("velPtDb_") + juce::String(i);
        if (state.hasProperty(kv))
            velocityConfig_.velocities[(size_t)i] = static_cast<float>(static_cast<double>(state.getProperty(kv, 0.0)));
        if (state.hasProperty(kd))
            velocityConfig_.gainsDb[(size_t)i] = static_cast<float>(static_cast<double>(state.getProperty(kd, 0.0)));
    }
    if (velocityConfig_.isValid())
        engine_->setVelocityCurve(velocityConfig_);

    // Per-key fine-tune.
    for (int k = 0; k < 128; ++k) {
        const juce::String key = juce::String("fineTune_") + juce::String(k);
        if (state.hasProperty(key))
            engine_->setFineTuneCents(k, static_cast<float>(static_cast<double>(state.getProperty(key, 0.0))));
    }
}

} // namespace Fanfare
