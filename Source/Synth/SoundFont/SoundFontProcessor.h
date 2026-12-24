#pragma once

#include <JuceHeader.h>
#include <atomic>
#include <cmath>
#include <memory>

#include "SoundFontFxChain.h"
#include "SoundFontLayer.h"

namespace Fanfare {

class SoundFontProcessor {
public:
    using LoadState = SoundFontLayer::LoadState;

    SoundFontProcessor() {
        for (int p = 1; p < kNumParts; ++p) {
            layer(p).active.store(false, std::memory_order_release);
            layer(p).level.store(kDefaultPartBLevel, std::memory_order_release);
        }
        for (int i = 0; i < kTotalCcParams; ++i)
            ccAssignments[(size_t)i].store(ccParamTable()[(size_t)i].defaultCC, std::memory_order_relaxed);
    }

    ~SoundFontProcessor() {
        if (stagingAlive)
            stagingAlive->store(false, std::memory_order_release);
    }

    std::atomic<bool> enabled{false};

    // ---- Part A / Legacy macro atomics (kept for CC mapping & tests) ----
    std::atomic<float> attack{0.5f};
    std::atomic<float> decay{0.5f};
    std::atomic<float> sustainLvl{1.0f};
    std::atomic<float> release{0.5f};
    std::atomic<float> cutoff{0.5f};
    std::atomic<float> resonance{0.5f};
    std::atomic<float> tuning{0.5f};       // 0..1 -> -1 .. +1 semitones (global fine/legacy)
    std::atomic<float> gain{0.5f};         // 0..1 -> -12 .. +12 dB (master output)
    std::atomic<float> coarseTune{0.0f};   // -24 .. +24 semitones (Part A)
    std::atomic<float> fineTune{0.0f};     // -100 .. +100 cents (Part A)
    std::atomic<float> partALevel{0.5f};   // 0..1 (Part A mix)
    std::atomic<float> partAPan{0.0f};     // -1..+1 (Part A stereo pan)
    std::atomic<int> partALowNote{0};      // 0..127 (Part A key range low)
    std::atomic<int> partAHighNote{127};   // 0..127 (Part A key range high)
    std::atomic<int> partAVelocityCurve{0};   // 0=Linear, 1=Soft, 2=Hard, 3=Fixed
    std::atomic<float> partAVelocitySense{1.0f}; // 0..1 (velocity sensitivity)
    std::atomic<float> partBalance{0.5f};  // 0 = 100% A / 0% B, 0.5 = 100% A + 100% B, 1 = 0% A / 100% B
    std::atomic<int> bank{0};
    std::atomic<int> preset{0};

    // ---- Shared FX & 3-band sweepable EQ ----
    std::atomic<int> ampType{0};         // 0=Off, 1=Tube Warm, 2=Twin Amp, 3=Overdrive
    std::atomic<float> ampDrive{0.35f};
    std::atomic<float> ampTone{0.55f};
    std::atomic<float> ampMix{1.0f};
    std::atomic<float> ampLevel{0.5f};

    std::atomic<int> modFxType{0};       // 0 = Off, 1 = Tremolo, 2 = Leslie 122
    std::atomic<float> modFxRate{0.45f}; // Tremolo rate / Leslie warmth
    std::atomic<float> modFxDepth{0.65f};// Tremolo depth / Leslie width
    std::atomic<bool> leslieFast{false}; // Leslie Fast/Slow
    std::atomic<float> leslieMix{1.0f};  // Leslie dry/wet mix (0..1)

    std::atomic<int> chorusType{0};      // 0=Juno Chorus, 1=Phaser, 2=Flanger
    std::atomic<float> chorusMix{0.0f};
    std::atomic<float> chorusRate{0.45f};
    std::atomic<float> chorusDepth{0.55f};
    std::atomic<float> chorusFeedback{0.35f};

    std::atomic<int> delayType{0};       // 0=Ping-Pong, 1=Stereo, 2=Tape, 3=Slapback
    std::atomic<float> delayMix{0.0f};
    std::atomic<float> delayTimeMs{320.0f};
    std::atomic<float> delayFeedback{0.35f};
    std::atomic<float> delayTone{0.65f};

    std::atomic<int> reverbType{0};      // 0=Hall, 1=Room, 2=Plate
    std::atomic<float> reverbMix{0.0f};
    std::atomic<float> reverbSize{0.35f};
    std::atomic<float> reverbDamping{0.50f};
    std::atomic<float> eqLowFreq{110.0f};
    std::atomic<float> eqLowGainDb{0.0f};
    std::atomic<float> eqMidFreq{1200.0f};
    std::atomic<float> eqMidGainDb{0.0f};
    std::atomic<float> eqHighFreq{6500.0f};
    std::atomic<float> eqHighGainDb{0.0f};

    // ---- Per-part Reverb Send (into shared LushReverb) & Aux-Part Insert FX (B/C/D) ----
    struct PartInsertFxAtomics {
        std::atomic<int> ampType{0};
        std::atomic<float> ampDrive{0.35f};
        std::atomic<float> ampTone{0.55f};
        std::atomic<float> ampMix{1.0f};
        std::atomic<float> ampLevel{0.5f};

        std::atomic<int> chorusType{0};
        std::atomic<float> chorusMix{0.0f};
        std::atomic<float> chorusRate{0.45f};
        std::atomic<float> chorusDepth{0.55f};
        std::atomic<float> chorusFeedback{0.35f};

        std::atomic<int> delayType{0};
        std::atomic<float> delayMix{0.0f};
        std::atomic<float> delayTimeMs{320.0f};
        std::atomic<float> delayFeedback{0.35f};
        std::atomic<float> delayTone{0.65f};

        std::atomic<float> eqLowFreq{110.0f};
        std::atomic<float> eqLowGainDb{0.0f};
        std::atomic<float> eqMidFreq{1200.0f};
        std::atomic<float> eqMidGainDb{0.0f};
        std::atomic<float> eqHighFreq{6500.0f};
        std::atomic<float> eqHighGainDb{0.0f};

        void reset() {
            ampType.store(0, std::memory_order_release);
            ampDrive.store(0.35f, std::memory_order_release);
            ampTone.store(0.55f, std::memory_order_release);
            ampMix.store(1.0f, std::memory_order_release);
            ampLevel.store(0.5f, std::memory_order_release);
            chorusType.store(0, std::memory_order_release);
            chorusMix.store(0.0f, std::memory_order_release);
            chorusRate.store(0.45f, std::memory_order_release);
            chorusDepth.store(0.55f, std::memory_order_release);
            chorusFeedback.store(0.35f, std::memory_order_release);
            delayType.store(0, std::memory_order_release);
            delayMix.store(0.0f, std::memory_order_release);
            delayTimeMs.store(320.0f, std::memory_order_release);
            delayFeedback.store(0.35f, std::memory_order_release);
            delayTone.store(0.65f, std::memory_order_release);
            eqLowFreq.store(110.0f, std::memory_order_release);
            eqLowGainDb.store(0.0f, std::memory_order_release);
            eqMidFreq.store(1200.0f, std::memory_order_release);
            eqMidGainDb.store(0.0f, std::memory_order_release);
            eqHighFreq.store(6500.0f, std::memory_order_release);
            eqHighGainDb.store(0.0f, std::memory_order_release);
        }
    };
    std::array<PartInsertFxAtomics, 3> auxPartFx; // Parts B, C, D
    std::array<std::atomic<float>, 4> partReverbSend{
        std::atomic<float>{1.0f}, std::atomic<float>{1.0f},
        std::atomic<float>{1.0f}, std::atomic<float>{1.0f}};

    struct PartFxRefs {
        std::atomic<int>& ampType;
        std::atomic<float>& ampDrive;
        std::atomic<float>& ampTone;
        std::atomic<float>& ampMix;
        std::atomic<float>& ampLevel;
        std::atomic<int>& chorusType;
        std::atomic<float>& chorusMix;
        std::atomic<float>& chorusRate;
        std::atomic<float>& chorusDepth;
        std::atomic<float>& chorusFeedback;
        std::atomic<int>& delayType;
        std::atomic<float>& delayMix;
        std::atomic<float>& delayTimeMs;
        std::atomic<float>& delayFeedback;
        std::atomic<float>& delayTone;
        std::atomic<float>& eqLowFreq;
        std::atomic<float>& eqLowGainDb;
        std::atomic<float>& eqMidFreq;
        std::atomic<float>& eqMidGainDb;
        std::atomic<float>& eqHighFreq;
        std::atomic<float>& eqHighGainDb;
        std::atomic<float>& reverbSend;
    };

    PartFxRefs partFx(int p) {
        if (p >= 1 && p <= 3) {
            auto& x = auxPartFx[(size_t)(p - 1)];
            return {x.ampType, x.ampDrive, x.ampTone, x.ampMix, x.ampLevel,
                    x.chorusType, x.chorusMix, x.chorusRate, x.chorusDepth, x.chorusFeedback,
                    x.delayType, x.delayMix, x.delayTimeMs, x.delayFeedback, x.delayTone,
                    x.eqLowFreq, x.eqLowGainDb, x.eqMidFreq, x.eqMidGainDb, x.eqHighFreq, x.eqHighGainDb,
                    partReverbSend[(size_t)p]};
        }
        return {ampType, ampDrive, ampTone, ampMix, ampLevel,
                chorusType, chorusMix, chorusRate, chorusDepth, chorusFeedback,
                delayType, delayMix, delayTimeMs, delayFeedback, delayTone,
                eqLowFreq, eqLowGainDb, eqMidFreq, eqMidGainDb, eqHighFreq, eqHighGainDb,
                partReverbSend[0]};
    }

    static constexpr int kNumParts = 4;

    SoundFontLayer partA;
    SoundFontLayer partB;
    SoundFontLayer partC;
    SoundFontLayer partD;

    SoundFontLayer& layer(int index) {
        switch (index) {
        case 1: return partB;
        case 2: return partC;
        case 3: return partD;
        default: return partA;
        }
    }
    const SoundFontLayer& layer(int index) const {
        switch (index) {
        case 1: return partB;
        case 2: return partC;
        case 3: return partD;
        default: return partA;
        }
    }

    static constexpr int kNumMacros = 8;

    static const char* macroId(int i) {
        static const char* ids[kNumMacros] = {"attack", "decay", "sustain",
                                              "release", "cutoff", "resonance",
                                              "tuning", "gain"};
        return (i >= 0 && i < kNumMacros) ? ids[i] : "";
    }

    static float macroDefault(const juce::String& id) {
        return id == "sustain" ? 1.0f : 0.5f;
    }

    void prepare(double sampleRate, int maxBlockSize = SoundFontEngine::kDefaultMaxBlock) {
        const double safeSr = sampleRate > kMinSampleRate ? sampleRate : kFallbackSampleRate;
        const int safeBlock = juce::jmax(1, maxBlockSize);
        sr.store(safeSr, std::memory_order_release);
        blockCapacity.store(safeBlock, std::memory_order_release);
        for (int p = 0; p < kNumParts; ++p)
            layer(p).prepare(safeSr, safeBlock);
        layerScratch.setSize(2, safeBlock, false, false, true);
        reverbSendScratch.setSize(2, safeBlock, false, false, true);
        fxChain.prepare(safeSr, safeBlock);
        for (auto& c : partFxChains)
            c.prepare(safeSr, safeBlock);
        panicPending.store(false, std::memory_order_release);
    }

    void resetMacrosToDefault() {
        attack.store(kNeutralMacro, std::memory_order_release);
        decay.store(kNeutralMacro, std::memory_order_release);
        sustainLvl.store(kDefaultSustain, std::memory_order_release);
        release.store(kNeutralMacro, std::memory_order_release);
        cutoff.store(kNeutralMacro, std::memory_order_release);
        resonance.store(kNeutralMacro, std::memory_order_release);
        tuning.store(kNeutralMacro, std::memory_order_release);
        gain.store(kNeutralMacro, std::memory_order_release);
        coarseTune.store(0.0f, std::memory_order_release);
        fineTune.store(0.0f, std::memory_order_release);
        partALevel.store(kDefaultPartLevel, std::memory_order_release);
        partAPan.store(0.0f, std::memory_order_release);
        partALowNote.store(0, std::memory_order_release);
        partAHighNote.store(127, std::memory_order_release);
        partBalance.store(0.5f, std::memory_order_release);
        partA.resetMacrosToDefault(true);

        ampType.store(0, std::memory_order_release);
        ampDrive.store(0.35f, std::memory_order_release);
        ampTone.store(0.55f, std::memory_order_release);
        ampMix.store(1.0f, std::memory_order_release);
        ampLevel.store(0.5f, std::memory_order_release);
        modFxType.store(0, std::memory_order_release);
        modFxRate.store(0.45f, std::memory_order_release);
        modFxDepth.store(0.65f, std::memory_order_release);
        leslieFast.store(false, std::memory_order_release);
        leslieMix.store(1.0f, std::memory_order_release);
        chorusType.store(0, std::memory_order_release);
        chorusMix.store(kDefaultChorusMix, std::memory_order_release);
        chorusRate.store(0.45f, std::memory_order_release);
        chorusDepth.store(0.55f, std::memory_order_release);
        chorusFeedback.store(0.35f, std::memory_order_release);
        delayType.store(0, std::memory_order_release);
        delayMix.store(0.0f, std::memory_order_release);
        delayTimeMs.store(320.0f, std::memory_order_release);
        delayFeedback.store(0.35f, std::memory_order_release);
        delayTone.store(0.65f, std::memory_order_release);
        reverbType.store(0, std::memory_order_release);
        reverbMix.store(kDefaultReverbMix, std::memory_order_release);
        reverbSize.store(kDefaultReverbSize, std::memory_order_release);
        reverbDamping.store(0.50f, std::memory_order_release);
        eqLowFreq.store(110.0f, std::memory_order_release);
        eqLowGainDb.store(0.0f, std::memory_order_release);
        eqMidFreq.store(1200.0f, std::memory_order_release);
        eqMidGainDb.store(0.0f, std::memory_order_release);
        eqHighFreq.store(6500.0f, std::memory_order_release);
        eqHighGainDb.store(0.0f, std::memory_order_release);
        for (int p = 0; p < 3; ++p)
            auxPartFx[(size_t)p].reset();
        for (int p = 0; p < kNumParts; ++p) {
            partReverbSend[(size_t)p].store(1.0f, std::memory_order_release);
            partFxChains[(size_t)p].reset();
        }
        fxChain.reset();
    }

    void reset() {
        for (int p = 0; p < kNumParts; ++p)
            layer(p).allSoundOff();
        fxChain.reset();
        panicPending.store(false, std::memory_order_release);
    }

    void requestPanic() { panicPending.store(true, std::memory_order_release); }
    void allNotesOff() { requestPanic(); }

    // ---- Load state / introspection (Part A primary) ----
    LoadState loadState() const { return partA.loadState(); }
    bool isLoadInProgress() const { return partA.isLoadInProgress(); }
    bool lastLoadFailed() const { return partA.lastLoadFailed(); }
    juce::String loadTargetName() const { return partA.loadTargetName(); }
    juce::String lastLoadError() const { return partA.lastLoadError(); }
    double loadElapsedSeconds() const { return partA.loadElapsedSeconds(); }

    bool isLoaded() const { return partA.isLoaded(); }
    juce::File loadedFile() const { return partA.loadedFile(); }
    int presetCount() const { return partA.presetCount(); }
    juce::String presetName(int presetIndex) const { return partA.presetName(presetIndex); }
    int presetBankNumber(int presetIndex) const { return partA.presetBankNumber(presetIndex); }
    int presetProgramNumber(int presetIndex) const { return partA.presetProgramNumber(presetIndex); }
    float getMasterPeakL() const { return masterPeakL.load(std::memory_order_relaxed); }
    float getMasterPeakR() const { return masterPeakR.load(std::memory_order_relaxed); }
    int getLastReceivedNote() const { return lastReceivedNote.load(std::memory_order_relaxed); }
    uint32_t getLastReceivedNoteSeq() const { return lastReceivedNoteSeq.load(std::memory_order_acquire); }
    void copyMasterScope(std::array<float, SoundFontLayer::kScopePoints>& out) const {
        for (int i = 0; i < SoundFontLayer::kScopePoints; ++i)
            out[(size_t)i] = masterScope[(size_t)i].load(std::memory_order_relaxed);
    }

    int activeVoiceCount() const {
        int total = partA.activeVoiceCount();
        for (int p = 1; p < kNumParts; ++p)
            if (layer(p).active.load(std::memory_order_relaxed))
                total += layer(p).activeVoiceCount();
        return total;
    }

    void loadFileAsync(const juce::File& file) { partA.loadFileAsync(file); }
    bool loadFile(const juce::File& file) { return partA.loadFile(file); }
    void unload() {
        partA.unload();
        for (int p = 1; p < kNumParts; ++p) {
            layer(p).unload();
            layer(p).active.store(false, std::memory_order_release);
        }
    }

    void invalidateLivePreset() {
        for (int p = 0; p < kNumParts; ++p)
            layer(p).invalidateLivePreset();
    }

    // ---- State (the slot's `soundFontState` JSON var) ----
    // Preloads any new SF2/SFZ banks for Parts A-D on a background thread while
    // keeping the currently playing patch completely untouched until ready.
    bool applyStateSeamless(const juce::var& state, std::function<void(bool)> onReady = {}) {
        if (!state.isObject()) {
            if (onReady)
                onReady(false);
            return false;
        }
        auto* o = state.getDynamicObject();
        if (o == nullptr) {
            if (onReady)
                onReady(false);
            return false;
        }

        const auto& props = o->getProperties();
        struct PartReq {
            int partIndex = 0;
            juce::File file;
            int bankIdx = 0;
            int presetIdx = 0;
        };
        std::vector<PartReq> needed;

        const auto checkPart = [&](int pIdx, const juce::String& pathKey,
                                   const juce::String& bankKey, const juce::String& presetKey,
                                   const juce::String& enabledKey) {
            const bool partEnabled = (pIdx == 0)
                                         ? (bool)props.getWithDefault(enabledKey, true)
                                         : (bool)props.getWithDefault(enabledKey, false);
            if (!partEnabled)
                return;
            const juce::String path = props.getWithDefault(pathKey, juce::var()).toString();
            if (path.isEmpty())
                return;
            auto& lyr = layer(pIdx);
            if (path == lyr.currentRequestedPath() && lyr.isLoaded() && !lyr.lastLoadFailed())
                return;
            const int b = (int)props.getWithDefault(bankKey, 0);
            const int pr = (int)props.getWithDefault(presetKey, 0);
            needed.push_back({pIdx, juce::File(path), b, pr});
        };

        checkPart(0, "path", "bank", "preset", "partAEnabled");
        checkPart(1, "partBPath", "partBBank", "partBPreset", "partBEnabled");
        checkPart(2, "partCPath", "partCBank", "partCPreset", "partCEnabled");
        checkPart(3, "partDPath", "partDBank", "partDPreset", "partDEnabled");

        const uint64_t gen = stagingGen.fetch_add(1, std::memory_order_acq_rel) + 1;
        if (needed.empty()) {
            applyState(state);
            if (onReady)
                onReady(true);
            return false; // completed synchronously
        }

        const double sampleRate = sr.load(std::memory_order_acquire);
        auto alive = stagingAlive;
        auto stateCopy = state.clone();
        std::thread([this, alive, gen, needed = std::move(needed), sampleRate,
                     stateCopy = std::move(stateCopy), onReady = std::move(onReady)]() mutable {
            struct LoadedPart {
                int partIndex = 0;
                int bankIdx = 0;
                int presetIdx = 0;
                SoundFontLayer::PreloadedBank bankData;
            };
            auto loaded = std::make_shared<std::vector<LoadedPart>>();
            bool allOk = true;
            for (const auto& req : needed) {
                if (!alive->load(std::memory_order_acquire) ||
                    stagingGen.load(std::memory_order_acquire) != gen)
                    return;
                auto pre = SoundFontLayer::preloadBankOffThread(req.file, sampleRate);
                if (!pre.ok)
                    allOk = false;
                loaded->push_back({req.partIndex, req.bankIdx, req.presetIdx, std::move(pre)});
            }
            if (!alive->load(std::memory_order_acquire) ||
                stagingGen.load(std::memory_order_acquire) != gen)
                return;

            juce::MessageManager::callAsync([this, alive, gen, loaded, allOk,
                                             stateCopy = std::move(stateCopy),
                                             onReady = std::move(onReady)]() mutable {
                if (!alive->load(std::memory_order_acquire) ||
                    stagingGen.load(std::memory_order_acquire) != gen)
                    return;
                for (auto& lp : *loaded) {
                    if (lp.bankData.ok)
                        layer(lp.partIndex).installPreloadedBank(std::move(lp.bankData),
                                                                 lp.bankIdx, lp.presetIdx);
                }
                applyState(stateCopy);
                if (onReady)
                    onReady(allOk);
            });
        }).detach();
        return true; // staging asynchronously in background
    }

    void applyState(const juce::var& state) {
        if (!state.isObject())
            return;
        auto* o = state.getDynamicObject();
        if (o == nullptr)
            return;

        const auto& props = o->getProperties();
        const juce::String path = props.getWithDefault("path", juce::var()).toString();
        const juce::String alreadyRequested = partA.currentRequestedPath();
        const int nextBank = (int)props.getWithDefault("bank", bank.load());
        const int nextPreset = (int)props.getWithDefault("preset", preset.load());
        const bool isNewPatch = (path.isNotEmpty() && path != alreadyRequested) ||
                                nextBank != bank.load() || nextPreset != preset.load();
        if (isNewPatch) {
            attack.store(kNeutralMacro, std::memory_order_release);
            decay.store(kNeutralMacro, std::memory_order_release);
            sustainLvl.store(kDefaultSustain, std::memory_order_release);
            release.store(kNeutralMacro, std::memory_order_release);
            cutoff.store(kNeutralMacro, std::memory_order_release);
            resonance.store(kNeutralMacro, std::memory_order_release);
            coarseTune.store(0.0f, std::memory_order_release);
            fineTune.store(0.0f, std::memory_order_release);
            partALowNote.store(0, std::memory_order_release);
            partAHighNote.store(127, std::memory_order_release);
            partAVelocityCurve.store(0, std::memory_order_release);
            partAVelocitySense.store(1.0f, std::memory_order_release);
            tuning.store(kNeutralMacro, std::memory_order_release);
            gain.store(kNeutralMacro, std::memory_order_release);
        }

        partA.active.store((bool)props.getWithDefault("partAEnabled", true), std::memory_order_release);

        attack.store((float)props.getWithDefault("attack", attack.load()), std::memory_order_release);
        decay.store((float)props.getWithDefault("decay", decay.load()), std::memory_order_release);
        sustainLvl.store((float)props.getWithDefault("sustain", sustainLvl.load()), std::memory_order_release);
        release.store((float)props.getWithDefault("release", release.load()), std::memory_order_release);
        cutoff.store((float)props.getWithDefault("cutoff", cutoff.load()), std::memory_order_release);
        resonance.store((float)props.getWithDefault("resonance", resonance.load()), std::memory_order_release);
        partA.filtAttack.store((float)props.getWithDefault("filtAttack", 0.05f), std::memory_order_release);
        partA.filtDecay.store((float)props.getWithDefault("filtDecay", 0.35f), std::memory_order_release);
        partA.filtSustain.store((float)props.getWithDefault("filtSustain", 0.35f), std::memory_order_release);
        partA.filtRelease.store((float)props.getWithDefault("filtRelease", 0.35f), std::memory_order_release);
        partA.filtEnvAmt.store((float)props.getWithDefault("filtEnvAmt", 0.0f), std::memory_order_release);
        coarseTune.store((float)props.getWithDefault("coarseTune", coarseTune.load()), std::memory_order_release);
        fineTune.store((float)props.getWithDefault("fineTune", fineTune.load()), std::memory_order_release);
        partALevel.store((float)props.getWithDefault("partALevel", partALevel.load()), std::memory_order_release);
        partAPan.store((float)props.getWithDefault("partAPan", partAPan.load()), std::memory_order_release);
        partALowNote.store(juce::jlimit(0, 127, (int)props.getWithDefault("partALowNote", partALowNote.load())), std::memory_order_release);
        partAHighNote.store(juce::jlimit(0, 127, (int)props.getWithDefault("partAHighNote", partAHighNote.load())), std::memory_order_release);
        partAVelocityCurve.store(juce::jlimit(0, 3, (int)props.getWithDefault("partAVelocityCurve", partAVelocityCurve.load())), std::memory_order_release);
        partAVelocitySense.store(juce::jlimit(0.0f, 1.0f, (float)props.getWithDefault("partAVelocitySense", partAVelocitySense.load())), std::memory_order_release);
        partBalance.store((float)props.getWithDefault("partBalance", partBalance.load()), std::memory_order_release);
        tuning.store((float)props.getWithDefault("tuning", tuning.load()), std::memory_order_release);
        gain.store((float)props.getWithDefault("gain", gain.load()), std::memory_order_release);
        ampType.store(juce::jlimit(0, 3, (int)props.getWithDefault("ampType", ampType.load())), std::memory_order_release);
        ampDrive.store((float)props.getWithDefault("ampDrive", ampDrive.load()), std::memory_order_release);
        ampTone.store((float)props.getWithDefault("ampTone", ampTone.load()), std::memory_order_release);
        ampMix.store((float)props.getWithDefault("ampMix", ampMix.load()), std::memory_order_release);
        ampLevel.store((float)props.getWithDefault("ampLevel", ampLevel.load()), std::memory_order_release);
        modFxType.store((int)props.getWithDefault("modFxType", modFxType.load()), std::memory_order_release);
        modFxRate.store((float)props.getWithDefault("modFxRate", modFxRate.load()), std::memory_order_release);
        modFxDepth.store((float)props.getWithDefault("modFxDepth", modFxDepth.load()), std::memory_order_release);
        leslieFast.store((bool)props.getWithDefault("leslieFast", leslieFast.load()), std::memory_order_release);
        leslieMix.store((float)props.getWithDefault("leslieMix", 1.0f), std::memory_order_release);
        chorusType.store(juce::jlimit(0, 2, (int)props.getWithDefault("chorusType", chorusType.load())), std::memory_order_release);
        chorusMix.store((float)props.getWithDefault("chorusMix", chorusMix.load()), std::memory_order_release);
        chorusRate.store((float)props.getWithDefault("chorusRate", chorusRate.load()), std::memory_order_release);
        chorusDepth.store((float)props.getWithDefault("chorusDepth", chorusDepth.load()), std::memory_order_release);
        chorusFeedback.store((float)props.getWithDefault("chorusFeedback", chorusFeedback.load()), std::memory_order_release);
        delayType.store(juce::jlimit(0, 3, (int)props.getWithDefault("delayType", delayType.load())), std::memory_order_release);
        delayMix.store((float)props.getWithDefault("delayMix", delayMix.load()), std::memory_order_release);
        delayTimeMs.store((float)props.getWithDefault("delayTimeMs", delayTimeMs.load()), std::memory_order_release);
        delayFeedback.store((float)props.getWithDefault("delayFeedback", delayFeedback.load()), std::memory_order_release);
        delayTone.store((float)props.getWithDefault("delayTone", delayTone.load()), std::memory_order_release);
        reverbType.store(juce::jlimit(0, 2, (int)props.getWithDefault("reverbType", reverbType.load())), std::memory_order_release);
        reverbMix.store((float)props.getWithDefault("reverbMix", reverbMix.load()), std::memory_order_release);
        reverbSize.store((float)props.getWithDefault("reverbSize", reverbSize.load()), std::memory_order_release);
        reverbDamping.store((float)props.getWithDefault("reverbDamping", reverbDamping.load()), std::memory_order_release);
        eqLowFreq.store((float)props.getWithDefault("eqLowFreq", eqLowFreq.load()), std::memory_order_release);
        eqLowGainDb.store((float)props.getWithDefault("eqLowGainDb", eqLowGainDb.load()), std::memory_order_release);
        eqMidFreq.store((float)props.getWithDefault("eqMidFreq", eqMidFreq.load()), std::memory_order_release);
        eqMidGainDb.store((float)props.getWithDefault("eqMidGainDb", eqMidGainDb.load()), std::memory_order_release);
        eqHighFreq.store((float)props.getWithDefault("eqHighFreq", eqHighFreq.load()), std::memory_order_release);
        eqHighGainDb.store((float)props.getWithDefault("eqHighGainDb", eqHighGainDb.load()), std::memory_order_release);
        bank.store(nextBank, std::memory_order_release);
        preset.store(nextPreset, std::memory_order_release);
        syncPartAFromAtomics();

        if (path.isNotEmpty() && (path != alreadyRequested || partA.lastLoadFailed()))
            partA.loadFileAsync(juce::File(path));
        else
            partA.selectPresetNow();

        applyAuxPartState(partB, props, "partB");
        applyAuxPartState(partC, props, "partC");
        applyAuxPartState(partD, props, "partD");
        partReverbSend[0].store(juce::jlimit(0.0f, 1.0f, (float)props.getWithDefault("partAReverbSend", 1.0f)), std::memory_order_release);
        static constexpr const char* kAuxPrefixes[3] = {"partB", "partC", "partD"};
        for (int p = 1; p < kNumParts; ++p)
            applyAuxPartFxState(p, props, kAuxPrefixes[p - 1]);
        if (props.contains("ccMap") && props["ccMap"].isObject()) {
            if (auto* ccObj = props["ccMap"].getDynamicObject()) {
                for (const auto& kv : ccObj->getProperties())
                    setCCForParam(kv.name.toString(), static_cast<int>(kv.value));
            }
        }
    }

    juce::var getState() const {
        juce::String path = partA.currentRequestedPath();
        if (path.isEmpty())
            path = partA.loadedFile().getFullPathName();

        auto* o = new juce::DynamicObject();
        o->setProperty("partAEnabled", partA.active.load());
        o->setProperty("path", path);
        o->setProperty("bank", bank.load());
        o->setProperty("preset", preset.load());
        o->setProperty("attack", attack.load());
        o->setProperty("decay", decay.load());
        o->setProperty("sustain", sustainLvl.load());
        o->setProperty("release", release.load());
        o->setProperty("cutoff", cutoff.load());
        o->setProperty("resonance", resonance.load());
        o->setProperty("filtAttack", partA.filtAttack.load());
        o->setProperty("filtDecay", partA.filtDecay.load());
        o->setProperty("filtSustain", partA.filtSustain.load());
        o->setProperty("filtRelease", partA.filtRelease.load());
        o->setProperty("filtEnvAmt", partA.filtEnvAmt.load());
        o->setProperty("coarseTune", coarseTune.load());
        o->setProperty("fineTune", fineTune.load());
        o->setProperty("partALevel", partALevel.load());
        o->setProperty("partAPan", partAPan.load());
        o->setProperty("partALowNote", partALowNote.load());
        o->setProperty("partAHighNote", partAHighNote.load());
        o->setProperty("partAVelocityCurve", partAVelocityCurve.load());
        o->setProperty("partAVelocitySense", partAVelocitySense.load());
        o->setProperty("partBalance", partBalance.load());
        o->setProperty("tuning", tuning.load());
        o->setProperty("gain", gain.load());
        o->setProperty("ampType", ampType.load());
        o->setProperty("ampDrive", ampDrive.load());
        o->setProperty("ampTone", ampTone.load());
        o->setProperty("ampMix", ampMix.load());
        o->setProperty("ampLevel", ampLevel.load());
        o->setProperty("modFxType", modFxType.load());
        o->setProperty("modFxRate", modFxRate.load());
        o->setProperty("modFxDepth", modFxDepth.load());
        o->setProperty("leslieFast", leslieFast.load());
        o->setProperty("leslieMix", leslieMix.load());
        o->setProperty("chorusType", chorusType.load());
        o->setProperty("chorusMix", chorusMix.load());
        o->setProperty("chorusRate", chorusRate.load());
        o->setProperty("chorusDepth", chorusDepth.load());
        o->setProperty("chorusFeedback", chorusFeedback.load());
        o->setProperty("delayType", delayType.load());
        o->setProperty("delayMix", delayMix.load());
        o->setProperty("delayTimeMs", delayTimeMs.load());
        o->setProperty("delayFeedback", delayFeedback.load());
        o->setProperty("delayTone", delayTone.load());
        o->setProperty("reverbType", reverbType.load());
        o->setProperty("reverbMix", reverbMix.load());
        o->setProperty("reverbSize", reverbSize.load());
        o->setProperty("reverbDamping", reverbDamping.load());
        o->setProperty("eqLowFreq", eqLowFreq.load());
        o->setProperty("eqLowGainDb", eqLowGainDb.load());
        o->setProperty("eqMidFreq", eqMidFreq.load());
        o->setProperty("eqMidGainDb", eqMidGainDb.load());
        o->setProperty("eqHighFreq", eqHighFreq.load());
        o->setProperty("eqHighGainDb", eqHighGainDb.load());

        writeAuxPartState(partB, o, "partB");
        writeAuxPartState(partC, o, "partC");
        writeAuxPartState(partD, o, "partD");
        o->setProperty("partAReverbSend", partReverbSend[0].load());
        static constexpr const char* kAuxPrefixes[3] = {"partB", "partC", "partD"};
        for (int p = 1; p < kNumParts; ++p)
            writeAuxPartFxState(p, o, kAuxPrefixes[p - 1]);

        auto* ccObj = new juce::DynamicObject();
        const auto& table = ccParamTable();
        for (int i = 0; i < kTotalCcParams; ++i) {
            const int cc = ccAssignments[(size_t)i].load(std::memory_order_relaxed);
            if (cc != table[(size_t)i].defaultCC)
                ccObj->setProperty(table[(size_t)i].id, cc);
        }
        if (ccObj->getProperties().size() > 0)
            o->setProperty("ccMap", juce::var(ccObj));
        else
            delete ccObj;
        return juce::var(o);
    }

    // ---- MIDI CC mapping & MIDI Learn (all 31 parameters) ----
    struct CcParamDef {
        const char* id;
        const char* label;
        int defaultCC;
        float minVal;
        float maxVal;
        float midSkewVal; // <= minVal means linear
    };

    static constexpr int kTotalCcParams = 72;

    static const std::array<CcParamDef, kTotalCcParams>& ccParamTable() {
        static const std::array<CcParamDef, kTotalCcParams> table = {{
            {"attack",          "Part A Attack",       73,   0.0f,     1.0f,     0.0f},
            {"decay",           "Part A Decay",        75,   0.0f,     1.0f,     0.0f},
            {"sustain",         "Part A Sustain",      78,   0.0f,     1.0f,     0.0f},
            {"release",         "Part A Release",      72,   0.0f,     1.0f,     0.0f},
            {"cutoff",          "Part A Cutoff",       74,   0.0f,     1.0f,     0.0f},
            {"resonance",       "Part A Resonance",    71,   0.0f,     1.0f,     0.0f},
            {"coarseTune",      "Part A Coarse Tune",  -1, -24.0f,    24.0f,   -99.0f},
            {"fineTune",        "Part A Fine Tune",    -1,-100.0f,   100.0f,  -999.0f},
            {"partALevel",      "Part A Level",        -1,   0.0f,     1.0f,     0.0f},
            {"partB_attack",    "Part B Attack",       -1,   0.0f,     1.0f,     0.0f},
            {"partB_decay",     "Part B Decay",        -1,   0.0f,     1.0f,     0.0f},
            {"partB_sustain",   "Part B Sustain",      -1,   0.0f,     1.0f,     0.0f},
            {"partB_release",   "Part B Release",      -1,   0.0f,     1.0f,     0.0f},
            {"partB_cutoff",    "Part B Cutoff",       -1,   0.0f,     1.0f,     0.0f},
            {"partB_resonance", "Part B Resonance",    -1,   0.0f,     1.0f,     0.0f},
            {"partB_coarseTune","Part B Coarse Tune",  -1, -24.0f,    24.0f,   -99.0f},
            {"partB_fineTune",  "Part B Fine Tune",    -1,-100.0f,   100.0f,  -999.0f},
            {"partB_level",     "Part B Level",        -1,   0.0f,     1.0f,     0.0f},
            {"chorusMix",       "Chorus Mix",          93,   0.0f,     1.0f,     0.0f},
            {"delayMix",        "Delay Mix",           94,   0.0f,     1.0f,     0.0f},
            {"delayTimeMs",     "Delay Time (ms)",     -1,  40.0f,   800.0f,     0.0f},
            {"delayFeedback",   "Delay Feedback",      -1,   0.0f,     0.80f,    0.0f},
            {"reverbMix",       "Reverb Mix",          91,   0.0f,     1.0f,     0.0f},
            {"reverbSize",      "Reverb Size",         -1,   0.0f,     1.0f,     0.0f},
            {"eqLowFreq",       "EQ Low Freq",         -1,  40.0f,   400.0f,   120.0f},
            {"eqLowGainDb",     "EQ Low Gain",         -1, -12.0f,    12.0f,   -99.0f},
            {"eqMidFreq",       "EQ Mid Freq",         -1, 250.0f,  6000.0f,  1200.0f},
            {"eqMidGainDb",     "EQ Mid Gain",         -1, -12.0f,    12.0f,   -99.0f},
            {"eqHighFreq",      "EQ High Freq",        -1,2000.0f, 16000.0f,  6000.0f},
            {"eqHighGainDb",    "EQ High Gain",        -1, -12.0f,    12.0f,   -99.0f},
            {"gain",            "Master Gain",          7,   0.0f,     1.0f,     0.0f},
            {"partBalance",     "A/B Mix Balance",     -1,   0.0f,     1.0f,     0.0f},
            {"partA_pan",       "Part A Pan",          -1,  -1.0f,     1.0f,   -99.0f},
            {"partB_pan",       "Part B Pan",          -1,  -1.0f,     1.0f,   -99.0f},
            {"partC_attack",    "Part C Attack",       -1,   0.0f,     1.0f,     0.0f},
            {"partC_decay",     "Part C Decay",        -1,   0.0f,     1.0f,     0.0f},
            {"partC_sustain",   "Part C Sustain",      -1,   0.0f,     1.0f,     0.0f},
            {"partC_release",   "Part C Release",      -1,   0.0f,     1.0f,     0.0f},
            {"partC_cutoff",    "Part C Cutoff",       -1,   0.0f,     1.0f,     0.0f},
            {"partC_resonance", "Part C Resonance",    -1,   0.0f,     1.0f,     0.0f},
            {"partC_coarseTune","Part C Coarse Tune",  -1, -24.0f,    24.0f,   -99.0f},
            {"partC_fineTune",  "Part C Fine Tune",    -1,-100.0f,   100.0f,  -999.0f},
            {"partC_level",     "Part C Level",        -1,   0.0f,     1.0f,     0.0f},
            {"partC_pan",       "Part C Pan",          -1,  -1.0f,     1.0f,   -99.0f},
            {"partD_attack",    "Part D Attack",       -1,   0.0f,     1.0f,     0.0f},
            {"partD_decay",     "Part D Decay",        -1,   0.0f,     1.0f,     0.0f},
            {"partD_sustain",   "Part D Sustain",      -1,   0.0f,     1.0f,     0.0f},
            {"partD_release",   "Part D Release",      -1,   0.0f,     1.0f,     0.0f},
            {"partD_cutoff",    "Part D Cutoff",       -1,   0.0f,     1.0f,     0.0f},
            {"partD_resonance", "Part D Resonance",    -1,   0.0f,     1.0f,     0.0f},
            {"partD_coarseTune","Part D Coarse Tune",  -1, -24.0f,    24.0f,   -99.0f},
            {"partD_fineTune",  "Part D Fine Tune",    -1,-100.0f,   100.0f,  -999.0f},
            {"partD_level",     "Part D Level",        -1,   0.0f,     1.0f,     0.0f},
            {"partD_pan",       "Part D Pan",          -1,  -1.0f,     1.0f,   -99.0f},
            {"partA_active",    "Part A On/Off",       -1,   0.0f,     1.0f,     0.0f},
            {"partB_active",    "Part B On/Off",       -1,   0.0f,     1.0f,     0.0f},
            {"partC_active",    "Part C On/Off",       -1,   0.0f,     1.0f,     0.0f},
            {"partD_active",    "Part D On/Off",       -1,   0.0f,     1.0f,     0.0f},
            {"modFxType",       "Mod FX Mode",         -1,   0.0f,     2.0f,     0.0f},
            {"modFxRate",       "Mod FX Rate / Drive", -1,   0.0f,     1.0f,     0.0f},
            {"modFxDepth",      "Mod FX Depth / Width",-1,   0.0f,     1.0f,     0.0f},
            {"leslieFast",      "Leslie Fast/Slow",    -1,   0.0f,     1.0f,     0.0f},
            {"ampDrive",        "Amp Drive",           -1,   0.0f,     1.0f,     0.0f},
            {"ampTone",         "Amp Tone",            -1,   0.0f,     1.0f,     0.0f},
            {"ampMix",          "Amp Mix",             -1,   0.0f,     1.0f,     0.0f},
            {"ampLevel",        "Amp Level",           -1,   0.0f,     1.0f,     0.0f},
            {"chorusRate",      "Mod Rate",            -1,   0.0f,     1.0f,     0.0f},
            {"chorusDepth",     "Mod Depth",           -1,   0.0f,     1.0f,     0.0f},
            {"chorusFeedback",  "Mod Feedback",        -1,   0.0f,     1.0f,     0.0f},
            {"delayTone",       "Delay Tone",          -1,   0.0f,     1.0f,     0.0f},
            {"reverbDamping",   "Reverb Damping",      -1,   0.0f,     1.0f,     0.0f},
            {"leslieMix",       "Leslie Mix",          -1,   0.0f,     1.0f,     0.0f}
        }};
        return table;
    }

    static int ccParamIndex(const juce::String& id) {
        const auto& table = ccParamTable();
        for (int i = 0; i < kTotalCcParams; ++i)
            if (id == table[(size_t)i].id)
                return i;
        return -1;
    }

    juce::StringArray ccMappableParams() const {
        juce::StringArray out;
        for (const auto& def : ccParamTable())
            out.add(def.id);
        return out;
    }

    int getCCForParam(const juce::String& id) const {
        const int idx = ccParamIndex(id);
        return idx >= 0 ? ccAssignments[(size_t)idx].load(std::memory_order_relaxed) : -1;
    }

    void setCCForParam(const juce::String& id, int cc) {
        const int idx = ccParamIndex(id);
        if (idx >= 0)
            ccAssignments[(size_t)idx].store(cc >= 0 && cc <= 127 ? cc : -1, std::memory_order_relaxed);
    }

    void resetCCAssignmentsToDefaults() {
        const auto& table = ccParamTable();
        for (int i = 0; i < kTotalCcParams; ++i)
            ccAssignments[(size_t)i].store(table[(size_t)i].defaultCC, std::memory_order_relaxed);
    }

    static int defaultCCForParam(const juce::String& id) {
        const int idx = ccParamIndex(id);
        return idx >= 0 ? ccParamTable()[(size_t)idx].defaultCC : -1;
    }

    static juce::String paramDisplayLabel(const juce::String& id) {
        const int idx = ccParamIndex(id);
        return idx >= 0 ? juce::String(ccParamTable()[(size_t)idx].label) : id;
    }

    void setParamByIndexNormalized(int idx, float norm01) {
        if (idx < 0 || idx >= kTotalCcParams)
            return;
        const auto& def = ccParamTable()[(size_t)idx];
        const float u = juce::jlimit(0.0f, 1.0f, norm01);
        float val = def.minVal + u * (def.maxVal - def.minVal);
        if (def.midSkewVal > def.minVal && def.midSkewVal < def.maxVal) {
            const float midRatio = (def.midSkewVal - def.minVal) / (def.maxVal - def.minVal);
            const float exponent = std::log(0.5f) / std::log(juce::jlimit(0.01f, 0.99f, midRatio));
            val = def.minVal + std::pow(u, 1.0f / exponent) * (def.maxVal - def.minVal);
        }
        switch (idx) {
        case 0: attack.store(val, std::memory_order_relaxed); break;
        case 1: decay.store(val, std::memory_order_relaxed); break;
        case 2: sustainLvl.store(val, std::memory_order_relaxed); break;
        case 3: release.store(val, std::memory_order_relaxed); break;
        case 4: cutoff.store(val, std::memory_order_relaxed); break;
        case 5: resonance.store(val, std::memory_order_relaxed); break;
        case 6: coarseTune.store(std::round(val), std::memory_order_relaxed); break;
        case 7: fineTune.store(std::round(val), std::memory_order_relaxed); break;
        case 8: partALevel.store(val, std::memory_order_relaxed); break;
        case 9: partB.attack.store(val, std::memory_order_relaxed); break;
        case 10: partB.decay.store(val, std::memory_order_relaxed); break;
        case 11: partB.sustainLvl.store(val, std::memory_order_relaxed); break;
        case 12: partB.release.store(val, std::memory_order_relaxed); break;
        case 13: partB.cutoff.store(val, std::memory_order_relaxed); break;
        case 14: partB.resonance.store(val, std::memory_order_relaxed); break;
        case 15: partB.coarseTune.store(std::round(val), std::memory_order_relaxed); break;
        case 16: partB.fineTune.store(std::round(val), std::memory_order_relaxed); break;
        case 17: partB.level.store(val, std::memory_order_relaxed); break;
        case 18: chorusMix.store(val, std::memory_order_relaxed); break;
        case 19: delayMix.store(val, std::memory_order_relaxed); break;
        case 20: delayTimeMs.store(std::round(val), std::memory_order_relaxed); break;
        case 21: delayFeedback.store(val, std::memory_order_relaxed); break;
        case 22: reverbMix.store(val, std::memory_order_relaxed); break;
        case 23: reverbSize.store(val, std::memory_order_relaxed); break;
        case 24: eqLowFreq.store(std::round(val), std::memory_order_relaxed); break;
        case 25: eqLowGainDb.store(val, std::memory_order_relaxed); break;
        case 26: eqMidFreq.store(std::round(val), std::memory_order_relaxed); break;
        case 27: eqMidGainDb.store(val, std::memory_order_relaxed); break;
        case 28: eqHighFreq.store(std::round(val), std::memory_order_relaxed); break;
        case 29: eqHighGainDb.store(val, std::memory_order_relaxed); break;
        case 30: gain.store(val, std::memory_order_relaxed); break;
        case 31: partBalance.store(val, std::memory_order_relaxed); break;
        case 32: partAPan.store(val, std::memory_order_relaxed); break;
        case 33: partB.pan.store(val, std::memory_order_relaxed); break;
        case 34: partC.attack.store(val, std::memory_order_relaxed); break;
        case 35: partC.decay.store(val, std::memory_order_relaxed); break;
        case 36: partC.sustainLvl.store(val, std::memory_order_relaxed); break;
        case 37: partC.release.store(val, std::memory_order_relaxed); break;
        case 38: partC.cutoff.store(val, std::memory_order_relaxed); break;
        case 39: partC.resonance.store(val, std::memory_order_relaxed); break;
        case 40: partC.coarseTune.store(std::round(val), std::memory_order_relaxed); break;
        case 41: partC.fineTune.store(std::round(val), std::memory_order_relaxed); break;
        case 42: partC.level.store(val, std::memory_order_relaxed); break;
        case 43: partC.pan.store(val, std::memory_order_relaxed); break;
        case 44: partD.attack.store(val, std::memory_order_relaxed); break;
        case 45: partD.decay.store(val, std::memory_order_relaxed); break;
        case 46: partD.sustainLvl.store(val, std::memory_order_relaxed); break;
        case 47: partD.release.store(val, std::memory_order_relaxed); break;
        case 48: partD.cutoff.store(val, std::memory_order_relaxed); break;
        case 49: partD.resonance.store(val, std::memory_order_relaxed); break;
        case 50: partD.coarseTune.store(std::round(val), std::memory_order_relaxed); break;
        case 51: partD.fineTune.store(std::round(val), std::memory_order_relaxed); break;
        case 52: partD.level.store(val, std::memory_order_relaxed); break;
        case 53: partD.pan.store(val, std::memory_order_relaxed); break;
        case 54: partA.active.store(val >= 0.5f, std::memory_order_relaxed); break;
        case 55: partB.active.store(val >= 0.5f, std::memory_order_relaxed); break;
        case 56: partC.active.store(val >= 0.5f, std::memory_order_relaxed); break;
        case 57: partD.active.store(val >= 0.5f, std::memory_order_relaxed); break;
        case 58: modFxType.store(juce::jlimit(0, 2, juce::roundToInt(val)), std::memory_order_relaxed); break;
        case 59: modFxRate.store(val, std::memory_order_relaxed); break;
        case 60: modFxDepth.store(val, std::memory_order_relaxed); break;
        case 61: leslieFast.store(val >= 0.5f, std::memory_order_relaxed); break;
        case 62: ampDrive.store(val, std::memory_order_relaxed); break;
        case 63: ampTone.store(val, std::memory_order_relaxed); break;
        case 64: ampMix.store(val, std::memory_order_relaxed); break;
        case 65: ampLevel.store(val, std::memory_order_relaxed); break;
        case 66: chorusRate.store(val, std::memory_order_relaxed); break;
        case 67: chorusDepth.store(val, std::memory_order_relaxed); break;
        case 68: chorusFeedback.store(val, std::memory_order_relaxed); break;
        case 69: delayTone.store(val, std::memory_order_relaxed); break;
        case 70: reverbDamping.store(val, std::memory_order_relaxed); break;
        case 71: leslieMix.store(val, std::memory_order_relaxed); break;
        default: break;
        }
    }

    void processBlock(juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midi) {
        if (panicPending.exchange(false, std::memory_order_acq_rel)) {
            for (int p = 0; p < kNumParts; ++p)
                layer(p).allSoundOff();
        }

        for (const auto meta : midi) {
            const auto msg = meta.getMessage();
            if (msg.isNoteOn()) {
                lastReceivedNote.store(msg.getNoteNumber(), std::memory_order_relaxed);
                lastReceivedNoteSeq.fetch_add(1u, std::memory_order_release);
            } else if (msg.isController()) {
                const int cc = msg.getControllerNumber();
                const float norm = msg.getControllerValue() / 127.0f;
                for (int i = 0; i < kTotalCcParams; ++i) {
                    if (ccAssignments[(size_t)i].load(std::memory_order_relaxed) == cc)
                        setParamByIndexNormalized(i, norm);
                }
            }
        }

        syncPartAFromAtomics();
        const float bal = juce::jlimit(0.0f, 1.0f, partBalance.load(std::memory_order_relaxed));
        const float balScaleA = bal <= 0.5f ? 1.0f : juce::jlimit(0.0f, 1.0f, (1.0f - bal) * 2.0f);
        const float balScaleB = bal >= 0.5f ? 1.0f : juce::jlimit(0.0f, 1.0f, bal * 2.0f);
        partA.level.store(partALevel.load(std::memory_order_relaxed) * balScaleA, std::memory_order_relaxed);
        const float savedPartBLevel = partB.level.load(std::memory_order_relaxed);
        partB.level.store(savedPartBLevel * balScaleB, std::memory_order_relaxed);

        const float globalTuning = (tuning.load(std::memory_order_relaxed) - kNeutralMacro) * kTuningSemitoneSpan;
        const float rawGain = juce::jlimit(0.0f, 1.0f, gain.load(std::memory_order_relaxed));
        float globalGainDb = 0.0f;
        if (rawGain <= 0.005f)
            globalGainDb = -120.0f;
        else if (rawGain < kNeutralMacro)
            globalGainDb = -60.0f * (1.0f - (rawGain / kNeutralMacro));
        else
            globalGainDb = (rawGain - kNeutralMacro) * kGainDbSpan;

        const int numCh = buffer.getNumChannels();
        const int numSamples = buffer.getNumSamples();
        if (numCh >= 2 && numSamples > 0) {
            if (layerScratch.getNumChannels() < 2 || layerScratch.getNumSamples() < numSamples)
                layerScratch.setSize(2, numSamples, false, false, true);
            if (reverbSendScratch.getNumChannels() < 2 || reverbSendScratch.getNumSamples() < numSamples)
                reverbSendScratch.setSize(2, numSamples, false, false, true);
            buffer.clear();
            reverbSendScratch.clear(0, numSamples);

            auto renderAndProcessPart = [&](int p) {
                if (p != 0 && (!layer(p).active.load(std::memory_order_relaxed) || !layer(p).isLoaded()) &&
                    !layer(p).needsFadeRender())
                    return;
                juce::AudioBuffer<float> layerView(layerScratch.getArrayOfWritePointers(), 2, numSamples);
                layer(p).renderInto(layerView, layerView, midi, true, globalTuning, globalGainDb, false);
                auto fxRefs = partFx(p);
                SoundFontFxChain::Params pfx;
                pfx.ampType = fxRefs.ampType.load(std::memory_order_relaxed);
                pfx.ampDrive = fxRefs.ampDrive.load(std::memory_order_relaxed);
                pfx.ampTone = fxRefs.ampTone.load(std::memory_order_relaxed);
                pfx.ampMix = fxRefs.ampMix.load(std::memory_order_relaxed);
                pfx.ampLevel = fxRefs.ampLevel.load(std::memory_order_relaxed);
                pfx.chorusType = fxRefs.chorusType.load(std::memory_order_relaxed);
                pfx.chorusMix = fxRefs.chorusMix.load(std::memory_order_relaxed);
                pfx.chorusRate = fxRefs.chorusRate.load(std::memory_order_relaxed);
                pfx.chorusDepth = fxRefs.chorusDepth.load(std::memory_order_relaxed);
                pfx.chorusFeedback = fxRefs.chorusFeedback.load(std::memory_order_relaxed);
                pfx.delayType = fxRefs.delayType.load(std::memory_order_relaxed);
                pfx.delayMix = fxRefs.delayMix.load(std::memory_order_relaxed);
                pfx.delayTimeMs = fxRefs.delayTimeMs.load(std::memory_order_relaxed);
                pfx.delayFeedback = fxRefs.delayFeedback.load(std::memory_order_relaxed);
                pfx.delayTone = fxRefs.delayTone.load(std::memory_order_relaxed);
                pfx.eqLowFreq = fxRefs.eqLowFreq.load(std::memory_order_relaxed);
                pfx.eqLowGainDb = fxRefs.eqLowGainDb.load(std::memory_order_relaxed);
                pfx.eqMidFreq = fxRefs.eqMidFreq.load(std::memory_order_relaxed);
                pfx.eqMidGainDb = fxRefs.eqMidGainDb.load(std::memory_order_relaxed);
                pfx.eqHighFreq = fxRefs.eqHighFreq.load(std::memory_order_relaxed);
                pfx.eqHighGainDb = fxRefs.eqHighGainDb.load(std::memory_order_relaxed);
                partFxChains[(size_t)p].processInsert(layerScratch.getWritePointer(0),
                                                      layerScratch.getWritePointer(1),
                                                      numSamples, pfx);
                const float rSend = juce::jlimit(0.0f, 1.0f, fxRefs.reverbSend.load(std::memory_order_relaxed));
                for (int ch = 0; ch < 2; ++ch) {
                    const float* src = layerScratch.getReadPointer(ch);
                    buffer.addFrom(ch, 0, src, numSamples);
                    if (rSend > 0.001f)
                        reverbSendScratch.addFrom(ch, 0, src, numSamples, rSend);
                }
            };

            for (int p = 0; p < kNumParts; ++p)
                renderAndProcessPart(p);
            partB.level.store(savedPartBLevel, std::memory_order_relaxed);

            SoundFontFxChain::Params sharedFx;
            sharedFx.modFxType = modFxType.load(std::memory_order_relaxed);
            sharedFx.modFxRate = modFxRate.load(std::memory_order_relaxed);
            sharedFx.modFxDepth = modFxDepth.load(std::memory_order_relaxed);
            sharedFx.leslieFast = leslieFast.load(std::memory_order_relaxed);
            sharedFx.leslieMix = leslieMix.load(std::memory_order_relaxed);
            sharedFx.reverbType = reverbType.load(std::memory_order_relaxed);
            sharedFx.reverbMix = reverbMix.load(std::memory_order_relaxed);
            sharedFx.reverbSize = reverbSize.load(std::memory_order_relaxed);
            sharedFx.reverbDamping = reverbDamping.load(std::memory_order_relaxed);
            fxChain.processSharedBus(buffer.getWritePointer(0), buffer.getWritePointer(1),
                                     reverbSendScratch.getWritePointer(0), reverbSendScratch.getWritePointer(1),
                                     numSamples, sharedFx);

            if (rawGain <= 0.005f)
                buffer.clear();

            const int n = buffer.getNumSamples();
            const float* lPtr = buffer.getReadPointer(0);
            const float* rPtr = buffer.getReadPointer(1);
            float pkL = 0.0f, pkR = 0.0f;
            for (int i = 0; i < n; i += 2) {
                pkL = juce::jmax(pkL, std::abs(lPtr[i]));
                pkR = juce::jmax(pkR, std::abs(rPtr[i]));
            }
            const float prevL = masterPeakL.load(std::memory_order_relaxed);
            const float prevR = masterPeakR.load(std::memory_order_relaxed);
            masterPeakL.store(pkL > prevL ? pkL : (prevL * 0.84f + pkL * 0.16f), std::memory_order_relaxed);
            masterPeakR.store(pkR > prevR ? pkR : (prevR * 0.84f + pkR * 0.16f), std::memory_order_relaxed);
            for (int k = 0; k < SoundFontLayer::kScopePoints; ++k) {
                const int idx = (k * n) / SoundFontLayer::kScopePoints;
                masterScope[(size_t)k].store(0.5f * (lPtr[idx] + rPtr[idx]), std::memory_order_relaxed);
            }
            int wp = rtaWritePos.load(std::memory_order_relaxed);
            for (int i = 0; i < n; ++i) {
                rtaRing[(size_t)wp].store(0.5f * (lPtr[i] + rPtr[i]), std::memory_order_relaxed);
                wp = (wp + 1) & (kRtaFftSize - 1);
            }
            rtaWritePos.store(wp, std::memory_order_release);
        }
    }

    static constexpr int kRtaFftOrder = 10;
    static constexpr int kRtaFftSize = 1 << kRtaFftOrder;

    void copyRtaSamples(float* dest) const {
        const int wp = rtaWritePos.load(std::memory_order_acquire);
        for (int i = 0; i < kRtaFftSize; ++i)
            dest[i] = rtaRing[(size_t)((wp + i) & (kRtaFftSize - 1))].load(std::memory_order_relaxed);
    }

    double getSampleRateHz() const { return sr.load(std::memory_order_relaxed); }

private:
    static constexpr double kMinSampleRate = 8000.0;
    static constexpr double kFallbackSampleRate = 44100.0;
    static constexpr float kNeutralMacro = 0.5f;
    static constexpr float kDefaultSustain = 1.0f;
    static constexpr float kDefaultPartLevel = 0.5f;
    static constexpr float kDefaultPartBLevel = 0.5f;
    static constexpr float kDefaultChorusMix = 0.0f;
    static constexpr float kDefaultReverbMix = 0.0f;
    static constexpr float kDefaultReverbSize = 0.35f;
    static constexpr float kTuningSemitoneSpan = 2.0f;
    static constexpr float kGainDbSpan = 24.0f;

    void applyAuxPartState(SoundFontLayer& p, const juce::NamedValueSet& props, const juce::String& prefix) {
        if (props.contains(prefix + "Enabled"))
            p.active.store((bool)props.getWithDefault(prefix + "Enabled", false), std::memory_order_release);
        if (props.contains(prefix + "Pan"))
            p.pan.store((float)props.getWithDefault(prefix + "Pan", p.pan.load()), std::memory_order_release);
        if (props.contains(prefix + "Level"))
            p.level.store((float)props.getWithDefault(prefix + "Level", p.level.load()), std::memory_order_release);
        if (props.contains(prefix + "LowNote"))
            p.lowNote.store(juce::jlimit(0, 127, (int)props.getWithDefault(prefix + "LowNote", 0)), std::memory_order_release);
        else if (props.contains(prefix + "Path"))
            p.lowNote.store(0, std::memory_order_release);
        if (props.contains(prefix + "HighNote"))
            p.highNote.store(juce::jlimit(0, 127, (int)props.getWithDefault(prefix + "HighNote", 127)), std::memory_order_release);
        else if (props.contains(prefix + "Path"))
            p.highNote.store(127, std::memory_order_release);
        if (props.contains(prefix + "VelocityCurve"))
            p.velocityCurve.store(juce::jlimit(0, 3, (int)props.getWithDefault(prefix + "VelocityCurve", 0)), std::memory_order_release);
        else if (props.contains(prefix + "Path"))
            p.velocityCurve.store(0, std::memory_order_release);
        if (props.contains(prefix + "VelocitySense"))
            p.velocitySense.store(juce::jlimit(0.0f, 1.0f, (float)props.getWithDefault(prefix + "VelocitySense", 1.0f)), std::memory_order_release);
        else if (props.contains(prefix + "Path"))
            p.velocitySense.store(1.0f, std::memory_order_release);
        if (props.contains(prefix + "Path")) {
            const juce::String pPath = props.getWithDefault(prefix + "Path", juce::var()).toString();
            const int pBank = (int)props.getWithDefault(prefix + "Bank", p.bank.load());
            const int pPreset = (int)props.getWithDefault(prefix + "Preset", p.preset.load());
            p.bank.store(pBank, std::memory_order_release);
            p.preset.store(pPreset, std::memory_order_release);
            p.attack.store((float)props.getWithDefault(prefix + "Attack", p.attack.load()), std::memory_order_release);
            p.decay.store((float)props.getWithDefault(prefix + "Decay", p.decay.load()), std::memory_order_release);
            p.sustainLvl.store((float)props.getWithDefault(prefix + "Sustain", p.sustainLvl.load()), std::memory_order_release);
            p.release.store((float)props.getWithDefault(prefix + "Release", p.release.load()), std::memory_order_release);
            p.cutoff.store((float)props.getWithDefault(prefix + "Cutoff", p.cutoff.load()), std::memory_order_release);
            p.resonance.store((float)props.getWithDefault(prefix + "Resonance", p.resonance.load()), std::memory_order_release);
            p.filtAttack.store((float)props.getWithDefault(prefix + "FiltAttack", 0.05f), std::memory_order_release);
            p.filtDecay.store((float)props.getWithDefault(prefix + "FiltDecay", 0.35f), std::memory_order_release);
            p.filtSustain.store((float)props.getWithDefault(prefix + "FiltSustain", 0.35f), std::memory_order_release);
            p.filtRelease.store((float)props.getWithDefault(prefix + "FiltRelease", 0.35f), std::memory_order_release);
            p.filtEnvAmt.store((float)props.getWithDefault(prefix + "FiltEnvAmt", 0.0f), std::memory_order_release);
            p.coarseTune.store((float)props.getWithDefault(prefix + "CoarseTune", p.coarseTune.load()), std::memory_order_release);
            p.fineTune.store((float)props.getWithDefault(prefix + "FineTune", p.fineTune.load()), std::memory_order_release);
            p.level.store((float)props.getWithDefault(prefix + "Level", p.level.load()), std::memory_order_release);
            p.pan.store((float)props.getWithDefault(prefix + "Pan", p.pan.load()), std::memory_order_release);
            if (pPath.isNotEmpty() && (pPath != p.currentRequestedPath() || p.lastLoadFailed()))
                p.loadFileAsync(juce::File(pPath));
            else if (pPath.isNotEmpty())
                p.selectPresetNow();
        }
    }

    static void writeAuxPartState(const SoundFontLayer& p, juce::DynamicObject* o, const juce::String& prefix) {
        juce::String pPath = p.currentRequestedPath();
        if (pPath.isEmpty())
            pPath = p.loadedFile().getFullPathName();
        o->setProperty(prefix + "Enabled", p.active.load());
        o->setProperty(prefix + "Path", pPath);
        o->setProperty(prefix + "Bank", p.bank.load());
        o->setProperty(prefix + "Preset", p.preset.load());
        o->setProperty(prefix + "Attack", p.attack.load());
        o->setProperty(prefix + "Decay", p.decay.load());
        o->setProperty(prefix + "Sustain", p.sustainLvl.load());
        o->setProperty(prefix + "Release", p.release.load());
        o->setProperty(prefix + "Cutoff", p.cutoff.load());
        o->setProperty(prefix + "Resonance", p.resonance.load());
        o->setProperty(prefix + "FiltAttack", p.filtAttack.load());
        o->setProperty(prefix + "FiltDecay", p.filtDecay.load());
        o->setProperty(prefix + "FiltSustain", p.filtSustain.load());
        o->setProperty(prefix + "FiltRelease", p.filtRelease.load());
        o->setProperty(prefix + "FiltEnvAmt", p.filtEnvAmt.load());
        o->setProperty(prefix + "CoarseTune", p.coarseTune.load());
        o->setProperty(prefix + "FineTune", p.fineTune.load());
        o->setProperty(prefix + "Level", p.level.load());
        o->setProperty(prefix + "Pan", p.pan.load());
        o->setProperty(prefix + "LowNote", p.lowNote.load());
        o->setProperty(prefix + "HighNote", p.highNote.load());
        o->setProperty(prefix + "VelocityCurve", p.velocityCurve.load());
        o->setProperty(prefix + "VelocitySense", p.velocitySense.load());
    }

    void syncPartAFromAtomics() {
        partA.attack.store(attack.load(std::memory_order_relaxed), std::memory_order_relaxed);
        partA.decay.store(decay.load(std::memory_order_relaxed), std::memory_order_relaxed);
        partA.sustainLvl.store(sustainLvl.load(std::memory_order_relaxed), std::memory_order_relaxed);
        partA.release.store(release.load(std::memory_order_relaxed), std::memory_order_relaxed);
        partA.cutoff.store(cutoff.load(std::memory_order_relaxed), std::memory_order_relaxed);
        partA.resonance.store(resonance.load(std::memory_order_relaxed), std::memory_order_relaxed);
        partA.coarseTune.store(coarseTune.load(std::memory_order_relaxed), std::memory_order_relaxed);
        partA.fineTune.store(fineTune.load(std::memory_order_relaxed), std::memory_order_relaxed);
        partA.level.store(partALevel.load(std::memory_order_relaxed), std::memory_order_relaxed);
        partA.pan.store(partAPan.load(std::memory_order_relaxed), std::memory_order_relaxed);
        partA.lowNote.store(partALowNote.load(std::memory_order_relaxed), std::memory_order_relaxed);
        partA.highNote.store(partAHighNote.load(std::memory_order_relaxed), std::memory_order_relaxed);
        partA.velocityCurve.store(partAVelocityCurve.load(std::memory_order_relaxed), std::memory_order_relaxed);
        partA.velocitySense.store(partAVelocitySense.load(std::memory_order_relaxed), std::memory_order_relaxed);
        partA.bank.store(bank.load(std::memory_order_relaxed), std::memory_order_relaxed);
        partA.preset.store(preset.load(std::memory_order_relaxed), std::memory_order_relaxed);
    }

    void applyAuxPartFxState(int partIdx, const juce::NamedValueSet& props, const juce::String& prefix) {
        auto fx = partFx(partIdx);
        fx.ampType.store(juce::jlimit(0, 3, (int)props.getWithDefault(prefix + "_ampType", 0)), std::memory_order_release);
        fx.ampDrive.store((float)props.getWithDefault(prefix + "_ampDrive", 0.35f), std::memory_order_release);
        fx.ampTone.store((float)props.getWithDefault(prefix + "_ampTone", 0.55f), std::memory_order_release);
        fx.ampMix.store((float)props.getWithDefault(prefix + "_ampMix", 1.0f), std::memory_order_release);
        fx.ampLevel.store((float)props.getWithDefault(prefix + "_ampLevel", 0.5f), std::memory_order_release);
        fx.chorusType.store(juce::jlimit(0, 2, (int)props.getWithDefault(prefix + "_chorusType", 0)), std::memory_order_release);
        fx.chorusMix.store((float)props.getWithDefault(prefix + "_chorusMix", 0.0f), std::memory_order_release);
        fx.chorusRate.store((float)props.getWithDefault(prefix + "_chorusRate", 0.45f), std::memory_order_release);
        fx.chorusDepth.store((float)props.getWithDefault(prefix + "_chorusDepth", 0.55f), std::memory_order_release);
        fx.chorusFeedback.store((float)props.getWithDefault(prefix + "_chorusFeedback", 0.35f), std::memory_order_release);
        fx.delayType.store(juce::jlimit(0, 3, (int)props.getWithDefault(prefix + "_delayType", 0)), std::memory_order_release);
        fx.delayMix.store((float)props.getWithDefault(prefix + "_delayMix", 0.0f), std::memory_order_release);
        fx.delayTimeMs.store((float)props.getWithDefault(prefix + "_delayTimeMs", 320.0f), std::memory_order_release);
        fx.delayFeedback.store((float)props.getWithDefault(prefix + "_delayFeedback", 0.35f), std::memory_order_release);
        fx.delayTone.store((float)props.getWithDefault(prefix + "_delayTone", 0.65f), std::memory_order_release);
        fx.eqLowFreq.store((float)props.getWithDefault(prefix + "_eqLowFreq", 110.0f), std::memory_order_release);
        fx.eqLowGainDb.store((float)props.getWithDefault(prefix + "_eqLowGainDb", 0.0f), std::memory_order_release);
        fx.eqMidFreq.store((float)props.getWithDefault(prefix + "_eqMidFreq", 1200.0f), std::memory_order_release);
        fx.eqMidGainDb.store((float)props.getWithDefault(prefix + "_eqMidGainDb", 0.0f), std::memory_order_release);
        fx.eqHighFreq.store((float)props.getWithDefault(prefix + "_eqHighFreq", 6500.0f), std::memory_order_release);
        fx.eqHighGainDb.store((float)props.getWithDefault(prefix + "_eqHighGainDb", 0.0f), std::memory_order_release);
        fx.reverbSend.store(juce::jlimit(0.0f, 1.0f, (float)props.getWithDefault(prefix + "_reverbSend", 1.0f)), std::memory_order_release);
    }

    void writeAuxPartFxState(int partIdx, juce::DynamicObject* o, const juce::String& prefix) const {
        auto fx = const_cast<SoundFontProcessor*>(this)->partFx(partIdx);
        o->setProperty(prefix + "_ampType", fx.ampType.load());
        o->setProperty(prefix + "_ampDrive", fx.ampDrive.load());
        o->setProperty(prefix + "_ampTone", fx.ampTone.load());
        o->setProperty(prefix + "_ampMix", fx.ampMix.load());
        o->setProperty(prefix + "_ampLevel", fx.ampLevel.load());
        o->setProperty(prefix + "_chorusType", fx.chorusType.load());
        o->setProperty(prefix + "_chorusMix", fx.chorusMix.load());
        o->setProperty(prefix + "_chorusRate", fx.chorusRate.load());
        o->setProperty(prefix + "_chorusDepth", fx.chorusDepth.load());
        o->setProperty(prefix + "_chorusFeedback", fx.chorusFeedback.load());
        o->setProperty(prefix + "_delayType", fx.delayType.load());
        o->setProperty(prefix + "_delayMix", fx.delayMix.load());
        o->setProperty(prefix + "_delayTimeMs", fx.delayTimeMs.load());
        o->setProperty(prefix + "_delayFeedback", fx.delayFeedback.load());
        o->setProperty(prefix + "_delayTone", fx.delayTone.load());
        o->setProperty(prefix + "_eqLowFreq", fx.eqLowFreq.load());
        o->setProperty(prefix + "_eqLowGainDb", fx.eqLowGainDb.load());
        o->setProperty(prefix + "_eqMidFreq", fx.eqMidFreq.load());
        o->setProperty(prefix + "_eqMidGainDb", fx.eqMidGainDb.load());
        o->setProperty(prefix + "_eqHighFreq", fx.eqHighFreq.load());
        o->setProperty(prefix + "_eqHighGainDb", fx.eqHighGainDb.load());
        o->setProperty(prefix + "_reverbSend", fx.reverbSend.load());
    }

    SoundFontFxChain fxChain;
    std::array<SoundFontFxChain, kNumParts> partFxChains;
    juce::AudioBuffer<float> layerScratch;
    juce::AudioBuffer<float> reverbSendScratch;
    std::array<std::atomic<int>, kTotalCcParams> ccAssignments{};
    std::atomic<bool> panicPending{false};
    std::atomic<double> sr{kFallbackSampleRate};
    std::atomic<int> blockCapacity{SoundFontEngine::kDefaultMaxBlock};
    std::atomic<float> masterPeakL{0.0f};
    std::atomic<float> masterPeakR{0.0f};
    std::atomic<int> lastReceivedNote{-1};
    std::atomic<uint32_t> lastReceivedNoteSeq{0};
    std::array<std::atomic<float>, SoundFontLayer::kScopePoints> masterScope{};
    std::array<std::atomic<float>, kRtaFftSize> rtaRing{};
    std::atomic<int> rtaWritePos{0};
    std::shared_ptr<std::atomic<bool>> stagingAlive = std::make_shared<std::atomic<bool>>(true);
    std::atomic<uint64_t> stagingGen{0};
};

} // namespace Fanfare
