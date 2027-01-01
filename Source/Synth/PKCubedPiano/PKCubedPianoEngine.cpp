#include "PKCubedPianoEngine.hpp"

#include <fstream>

namespace Fanfare {
namespace PKCubedPiano {

namespace {
// Measured 88-key RMS voicing trims (dB) for Yamaha Grand (BNK5), averaged
// across vel=60/85/105 against a smooth acoustic contour. Corrects the -12 dB
// D#6/E6 hole, the B2-E3 seesaw, and the C6-D6 hot spot while preserving the
// natural bass-to-treble acoustic slope.
constexpr float kGrandDefaultKeyGainDb[128] = {
    +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, +0.00f,
    +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, +0.00f,
    +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, -0.09f, -0.08f, +0.23f,
    +0.20f, -0.23f, -0.20f, -0.51f, -0.48f, +0.52f, +0.53f, -0.94f,
    -0.91f, +0.34f, +0.33f, +0.44f, +0.43f, -1.14f, -1.20f, -1.27f,
    +0.14f, +0.02f, -0.09f, -0.51f, -0.64f, -0.74f, +2.40f, +2.43f,
    +2.50f, -1.56f, -1.43f, +2.58f, +2.74f, -0.43f, -0.21f, +0.03f,
    -0.88f, -0.62f, -0.37f, -0.42f, -0.14f, -0.81f, -0.54f, +0.92f,
    +1.14f, -0.44f, -0.13f, +0.69f, +1.07f, +0.92f, +1.29f, -1.47f,
    -1.07f, +1.06f, +1.41f, -0.80f, -0.47f, -1.71f, -1.43f, -1.60f,
    -1.48f, -1.67f, -1.83f, -3.05f, -3.47f, -2.48f, -3.09f, +7.80f,
    +7.40f, +0.00f, +0.00f, +0.41f, +0.10f, -0.52f, -0.71f, -0.81f,
    -0.90f, -1.56f, -1.63f, +2.78f, +2.75f, +1.95f, +1.97f, -0.75f,
    -0.66f, -0.12f, +0.02f, +1.19f, +1.36f, +0.00f, +0.00f, +0.00f,
    +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, +0.00f,
    +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, +0.00f,
};

// Measured 88-key transient/voicing trims (dB) for Family Upright (BNK4).
// Tames the sharp hammer-transient peak spikes from C6/D#6 upward (-15.4 dB
// peaks at D#6/E6 and A#6/B6, and -17.0 dB across C7-F7 vs ~-19.5 dB midband)
// so the top octaves sit evenly without sounding shouty.
constexpr float kUprightDefaultKeyGainDb[128] = {
    +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, // 0..7
    +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, // 8..15
    +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, // 16..23
    +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, // 24..31
    +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, // 32..39
    +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, // 40..47
    +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, // 48..55
    +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, // 56..63
    +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, // 64..71
    +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, // 72..79
    +0.00f, +0.00f, +0.00f, +0.00f, -0.50f, -0.50f, -0.50f, -3.50f, // 80..87 (C6..D#6)
    -3.50f, -1.00f, -1.80f, -1.80f, -1.80f, -1.80f, -4.00f, -4.00f, // 88..95 (E6..B6)
    -3.50f, -3.50f, -3.50f, -3.50f, -3.50f, -3.50f, -2.50f, -2.50f, // 96..103 (C7..G7)
    -2.50f, -2.50f, -2.50f, -2.50f, -2.50f, +0.00f, +0.00f, +0.00f, // 104..111 (G#7..C8)
    +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, // 112..119
    +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, +0.00f, // 120..127
};
} // namespace

PKCubedPianoEngine::PKCubedPianoEngine() {
    resetFineTune();
    resetKeyGain();
}

void PKCubedPianoEngine::applyDefaultVoicing(BankFormat format) {
    if (format == BankFormat::GrandBNK5) {
        for (int i = 0; i < 128; ++i)
            keyGainDb_[i].store(kGrandDefaultKeyGainDb[i], std::memory_order_release);
    } else if (format == BankFormat::UprightBNK4) {
        for (int i = 0; i < 128; ++i)
            keyGainDb_[i].store(kUprightDefaultKeyGainDb[i], std::memory_order_release);
    } else {
        resetKeyGain();
    }
}

PKCubedPianoEngine::~PKCubedPianoEngine() { unloadBank(); }

void PKCubedPianoEngine::publishState(std::shared_ptr<const LoadedState> state) {
    std::atomic_store_explicit(&loadedState_, std::move(state), std::memory_order_release);
}

std::shared_ptr<const PKCubedPianoEngine::LoadedState>
PKCubedPianoEngine::buildState(std::vector<uint8_t>&& data) {
    auto state = std::make_shared<LoadedState>();
    state->bankData = std::move(data);

    state->bank = std::make_unique<Bank>();
    std::string error;
    if (!PKCubedPiano::loadBankFromMemory(state->bankData.data(), state->bankData.size(),
                                           *state->bank, error)) {
        lastError_ = error;
        return nullptr;
    }

    // Build the pick table with the current velocity curve's hardFrom.
    // rebuildPickTable writes to the inactive buffer and swaps atomically,
    // so this is safe even though the state isn't published yet.
    PKCubedPiano::rebuildPickTable(*state->bank, velocityCurve_.hardFrom());

    applyDefaultVoicing(state->bank->format);

    state->engine = std::make_unique<Engine>(*state->bank, velocityCurve_, fineTuneCents_, keyGainDb_);
    state->engine->prepare(sampleRate_, static_cast<uint32_t>(maxBlockSize_));

    return state;
}

bool PKCubedPianoEngine::loadBankFromFile(const std::string& path) {
    lastError_.clear();

    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) {
        lastError_ = "Cannot open bank file: " + path;
        return false;
    }
    const std::streamsize size = file.tellg();
    if (size <= 0) {
        lastError_ = "Bank file is empty: " + path;
        return false;
    }
    file.seekg(0, std::ios::beg);

    // Read into a local buffer first. The old state stays live until the
    // new one is fully built and published — no UAF window.
    std::vector<uint8_t> data(static_cast<size_t>(size));
    if (!file.read(reinterpret_cast<char*>(data.data()), size)) {
        lastError_ = "Failed to read bank file: " + path;
        return false;
    }

    auto state = buildState(std::move(data));
    if (!state)
        return false;

    publishState(std::move(state));
    return true;
}

bool PKCubedPianoEngine::loadBankFromMemory(const uint8_t* data, size_t size) {
    lastError_.clear();

    // Copy into an owned buffer so the LoadedState holds the bytes.
    std::vector<uint8_t> copy(data, data + size);
    auto state = buildState(std::move(copy));
    if (!state)
        return false;

    publishState(std::move(state));
    return true;
}

void PKCubedPianoEngine::unloadBank() {
    // Atomic store of nullptr. Any audio thread currently inside render()/
    // midi() holds a shared_ptr copy and keeps the old state alive until
    // it finishes. No UAF.
    publishState(nullptr);
}

bool PKCubedPianoEngine::isLoaded() const {
    return snapshot() != nullptr;
}

BankFormat PKCubedPianoEngine::bankFormat() const {
    auto state = snapshot();
    return state ? state->bank->format : BankFormat::None;
}

int PKCubedPianoEngine::setVelocityCurve(const VelocityCurveConfig& config) {
    const int oldHardFrom = velocityCurve_.hardFrom();
    const int newHardFrom = velocityCurve_.setConfig(config);
    if (newHardFrom != oldHardFrom) {
        // rebuildPickTable writes to the inactive pick buffer and swaps
        // atomically — safe to call while the audio thread reads via pickAt().
        auto state = snapshot();
        if (state)
            PKCubedPiano::rebuildPickTable(*state->bank, newHardFrom);
    }
    return newHardFrom;
}

void PKCubedPianoEngine::rebuildPickTable() {
    auto state = snapshot();
    if (state)
        PKCubedPiano::rebuildPickTable(*state->bank, velocityCurve_.hardFrom());
}

void PKCubedPianoEngine::prepare(double sampleRate, int maxBlockSize) {
    sampleRate_ = sampleRate > 1000.0 ? sampleRate : 44100.0;
    maxBlockSize_ = maxBlockSize > 0 ? maxBlockSize : 512;
    auto state = snapshot();
    if (state)
        state->engine->prepare(sampleRate_, static_cast<uint32_t>(maxBlockSize_));
}

void PKCubedPianoEngine::reset() {
    auto state = snapshot();
    if (state)
        state->engine->prepare(sampleRate_, static_cast<uint32_t>(maxBlockSize_));
}

void PKCubedPianoEngine::render(float* L, float* R, uint32_t n) {
    // Single atomic load. The shared_ptr copy keeps the LoadedState alive
    // for the entire render call even if the UI thread unloads concurrently.
    auto state = snapshot();
    if (!state) {
        std::fill_n(L, n, 0.f);
        std::fill_n(R, n, 0.f);
        return;
    }
    state->engine->render(L, R, n);
}

void PKCubedPianoEngine::midi(const uint8_t* data, uint32_t n) {
    auto state = snapshot();
    if (!state)
        return;
    state->engine->midi(data, n);
}

void PKCubedPianoEngine::setParameter(int index, float value) {
    auto state = snapshot();
    if (state)
        state->engine->set(index, value);
}

float PKCubedPianoEngine::getParameter(int index) const {
    auto state = snapshot();
    return state ? state->engine->get(index) : 0.f;
}

float PKCubedPianoEngine::keyLevel(int key) const {
    auto state = snapshot();
    if (!state || key < 0 || key >= 128)
        return 0.f;
    return state->engine->level[key].load(std::memory_order_relaxed);
}

bool PKCubedPianoEngine::sustainActive() const {
    auto state = snapshot();
    return state && state->engine->sustained.load(std::memory_order_relaxed);
}

bool PKCubedPianoEngine::sostenutoActive() const {
    auto state = snapshot();
    return state && state->engine->kept.load(std::memory_order_relaxed);
}

bool PKCubedPianoEngine::softActive() const {
    auto state = snapshot();
    return state && state->engine->softened.load(std::memory_order_relaxed);
}

} // namespace PKCubedPiano
} // namespace Fanfare
