#pragma once

#include <JuceHeader.h>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <thread>

#include "SoundFontEngine.h"
#include "SfzEngine.h"

namespace Fanfare {

/** Modular SoundFont 2 layer (Part A or Part B) with its own async loader,
    ADSR, filter, coarse/fine tuning, and mix level. */
class SoundFontLayer {
public:
    enum class LoadState { Idle, Loading, Failed, Ready };

    static constexpr float kNeutralMacro = 0.5f;
    static constexpr float kDefaultSustain = 1.0f;
    static constexpr float kDefaultLevel = 0.5f;
    static constexpr float kMaxCoarseSemitones = 24.0f;
    static constexpr float kMaxFineCents = 100.0f;
    static constexpr float kCentsPerSemitone = 100.0f;
    static constexpr int kScopePoints = 64;
    static constexpr double kSwapCrossfadeSec = 0.16;
    static constexpr double kSwapFadeInSec = 0.015;
    static constexpr double kDeactivateFadeSec = 0.16;
    static constexpr double kActivateFadeSec = 0.015;

    SoundFontLayer() {
        activeNoteMap.fill(-1);
        for (auto& s : scopeRing)
            s.store(0.0f, std::memory_order_relaxed);
        fadeScratch.setSize(2, SoundFontEngine::kDefaultMaxBlock, false, true, false);
        engine = makeEngine();
        sfzEngine = makeSfzEngine();
    }

    ~SoundFontLayer() {
        {
            std::lock_guard<std::mutex> lk(loadMu);
            loadQuit = true;
        }
        loadCv.notify_all();
        if (loadWorker.joinable())
            loadWorker.join();
    }

    std::atomic<bool> active{true};
    std::atomic<float> level{kDefaultLevel};
    std::atomic<float> pan{0.0f}; // -1.0 (L) .. 0.0 (C) .. +1.0 (R)
    std::atomic<float> attack{kNeutralMacro};
    std::atomic<float> decay{kNeutralMacro};
    std::atomic<float> sustainLvl{kDefaultSustain};
    std::atomic<float> release{kNeutralMacro};
    std::atomic<float> cutoff{kNeutralMacro};
    std::atomic<float> resonance{kNeutralMacro};
    std::atomic<float> filtAttack{0.05f};
    std::atomic<float> filtDecay{0.35f};
    std::atomic<float> filtSustain{0.35f};
    std::atomic<float> filtRelease{0.35f};
    std::atomic<float> filtEnvAmt{0.0f}; // -1..+1, 0 = bypassed (100% backwards-compatible)
    std::atomic<float> coarseTune{0.0f};
    std::atomic<float> fineTune{0.0f};
    std::atomic<int> bank{0};
    std::atomic<int> preset{0};
    std::atomic<int> lowNote{0};
    std::atomic<int> highNote{127};
    std::atomic<int> velocityCurve{0};   // 0=Linear, 1=Soft, 2=Hard, 3=Fixed
    std::atomic<float> velocitySense{1.0f}; // 0..1 (0=flat fixed level, 1=full dynamic)

    // Lock-free telemetry for live UI VU meter & oscilloscope
    float getPeakLevel() const { return peakLevel.load(std::memory_order_relaxed); }
    void copyScopePoints(std::array<float, kScopePoints>& out) const {
        for (int i = 0; i < kScopePoints; ++i)
            out[(size_t)i] = scopeRing[(size_t)i].load(std::memory_order_relaxed);
    }

    void prepare(double sampleRate, int maxBlockSize) {
        sr.store(sampleRate > kMinSampleRate ? sampleRate : kFallbackSampleRate,
                 std::memory_order_release);
        blockCapacity.store(juce::jmax(1, maxBlockSize), std::memory_order_release);
        juce::SpinLock::ScopedLockType sl(engineLock);
        fadeScratch.setSize(2, blockCapacity.load(), false, true, false);
        fadeOutSamplesRemaining = 0;
        fadeOutTotalSamples = 0;
        fadeInSamplesRemaining = 0;
        fadeInTotalSamples = 0;
        activeLayerGain = active.load(std::memory_order_relaxed) ? 1.0f : 0.0f;
        hasFadingTail.store(false, std::memory_order_release);
        filterAdsr.setSampleRate(sr.load());
        filterAdsr.reset();
        filterHeldNotes = 0;
        engine->setSampleRate(sr.load());
        engine->prepare(blockCapacity.load());
        engine->allSoundOff();
        if (sfzEngine != nullptr) {
            sfzEngine->setSampleRate(sr.load());
            sfzEngine->prepare(blockCapacity.load());
            sfzEngine->allSoundOff();
        }
        if (fadingEngine != nullptr) {
            fadingEngine->setSampleRate(sr.load());
            fadingEngine->prepare(blockCapacity.load());
            fadingEngine->allSoundOff();
        }
        if (fadingSfz != nullptr) {
            fadingSfz->setSampleRate(sr.load());
            fadingSfz->prepare(blockCapacity.load());
            fadingSfz->allSoundOff();
        }
    }

    void resetMacrosToDefault(bool resetLevel = false) {
        attack.store(kNeutralMacro, std::memory_order_release);
        decay.store(kNeutralMacro, std::memory_order_release);
        sustainLvl.store(kDefaultSustain, std::memory_order_release);
        release.store(kNeutralMacro, std::memory_order_release);
        cutoff.store(kNeutralMacro, std::memory_order_release);
        resonance.store(kNeutralMacro, std::memory_order_release);
        filtAttack.store(0.05f, std::memory_order_release);
        filtDecay.store(0.35f, std::memory_order_release);
        filtSustain.store(0.35f, std::memory_order_release);
        filtRelease.store(0.35f, std::memory_order_release);
        filtEnvAmt.store(0.0f, std::memory_order_release);
        coarseTune.store(0.0f, std::memory_order_release);
        fineTune.store(0.0f, std::memory_order_release);
        pan.store(0.0f, std::memory_order_release);
        if (resetLevel)
            level.store(kDefaultLevel, std::memory_order_release);
    }

    void allSoundOff() {
        juce::SpinLock::ScopedLockType sl(engineLock);
        activeNoteMap.fill(-1);
        engine->allSoundOff();
        if (sfzEngine != nullptr)
            sfzEngine->allSoundOff();
        if (fadingEngine != nullptr)
            fadingEngine->allSoundOff();
        if (fadingSfz != nullptr)
            fadingSfz->allSoundOff();
        fadeOutSamplesRemaining = 0;
        fadeInSamplesRemaining = 0;
        hasFadingTail.store(false, std::memory_order_release);
    }

    bool needsFadeRender() const noexcept {
        return hasFadingTail.load(std::memory_order_acquire) ||
               lastVoiceCount.load(std::memory_order_relaxed) > 0;
    }

    LoadState loadState() const {
        return static_cast<LoadState>(loadStateValue.load(std::memory_order_acquire));
    }
    bool isLoadInProgress() const { return loadState() == LoadState::Loading; }
    bool lastLoadFailed() const { return loadState() == LoadState::Failed; }

    juce::String loadTargetName() const {
        const juce::ScopedLock sl(statusLock);
        return pendingName;
    }
    juce::String lastLoadError() const {
        const juce::ScopedLock sl(statusLock);
        return loadErrorText;
    }
    juce::String currentRequestedPath() const {
        const juce::ScopedLock sl(statusLock);
        return requestedPath;
    }
    double loadElapsedSeconds() const {
        if (!isLoadInProgress())
            return 0.0;
        const auto started = loadStartedMs.load(std::memory_order_relaxed);
        return (double)(juce::Time::getMillisecondCounter() - started) * 0.001;
    }

    bool isLoaded() const {
        return cachedLoaded.load(std::memory_order_acquire);
    }
    juce::File loadedFile() const {
        const juce::ScopedLock sl(statusLock);
        return cachedLoadedFile;
    }
    int presetCount() const {
        return cachedPresetCount.load(std::memory_order_acquire);
    }
    juce::String presetName(int presetIndex) const {
        juce::SpinLock::ScopedLockType sl(engineLock);
        if (usingSfz)
            return (presetIndex == 0 && sfzEngine != nullptr && sfzEngine->isLoaded())
                       ? sfzEngine->loadedFile().getFileNameWithoutExtension()
                       : juce::String();
        return engine->presetName(presetIndex);
    }
    int presetBankNumber(int presetIndex) const {
        juce::SpinLock::ScopedLockType sl(engineLock);
        return usingSfz ? 0 : engine->presetBankNumber(presetIndex);
    }
    int presetProgramNumber(int presetIndex) const {
        juce::SpinLock::ScopedLockType sl(engineLock);
        return usingSfz ? 0 : engine->presetProgramNumber(presetIndex);
    }
    int activeVoiceCount() const { return lastVoiceCount.load(std::memory_order_relaxed); }

    struct PreloadedBank {
        juce::File file;
        bool isSfz = false;
        bool ok = false;
        int presetCount = 0;
        std::unique_ptr<SoundFontEngine> sf2;
        std::unique_ptr<SfzEngine> sfz;
    };

    double currentSampleRate() const noexcept { return sr.load(std::memory_order_acquire); }

    static PreloadedBank preloadBankOffThread(const juce::File& file, double sampleRate) {
        PreloadedBank out;
        out.file = file;
        out.isSfz = file.hasFileExtension(".sfz");
        if (out.isSfz) {
            out.sfz = std::make_unique<SfzEngine>();
            out.sfz->setSampleRate(sampleRate);
            out.ok = out.sfz->load(file);
            out.presetCount = out.ok ? 1 : 0;
        } else {
            out.sf2 = std::make_unique<SoundFontEngine>();
            out.ok = out.sf2->load(file);
            if (out.ok) {
                out.sf2->setSampleRate(sampleRate);
                out.presetCount = out.sf2->presetCount();
            }
        }
        return out;
    }

    void installPreloadedBank(PreloadedBank&& preloaded, int targetBank, int targetPreset) {
        if (!preloaded.ok)
            return;
        {
            std::lock_guard<std::mutex> lk(loadMu);
            ++loadGeneration;
            loadPending = false;
        }
        const double currentSr = sr.load(std::memory_order_acquire);
        const int blockCap = blockCapacity.load(std::memory_order_acquire);
        std::unique_ptr<SoundFontEngine> garbageSf2;
        std::unique_ptr<SfzEngine> garbageSfz;

        if (preloaded.isSfz && preloaded.sfz != nullptr) {
            preloaded.sfz->setSampleRate(currentSr);
            preloaded.sfz->prepare(blockCap);
            auto spareSf2 = makeEngine();
            {
                juce::SpinLock::ScopedLockType sl(engineLock);
                const bool outgoingAudible = usingSfz
                                                 ? (sfzEngine != nullptr && sfzEngine->activeVoiceCount() > 0)
                                                 : (engine != nullptr && engine->activeVoiceCount() > 0);
                if (outgoingAudible) {
                    garbageSf2 = std::move(fadingEngine);
                    garbageSfz = std::move(fadingSfz);
                    if (usingSfz) {
                        fadingSfz = std::move(sfzEngine);
                        fadingWasSfz = true;
                        sfzEngine = std::move(preloaded.sfz);
                    } else {
                        fadingEngine = std::move(engine);
                        fadingWasSfz = false;
                        engine = std::move(spareSf2);
                        garbageSfz = std::move(sfzEngine);
                        sfzEngine = std::move(preloaded.sfz);
                    }
                    fadeOutTotalSamples = juce::jmax(1, static_cast<int>(currentSr * kSwapCrossfadeSec));
                    fadeOutSamplesRemaining = fadeOutTotalSamples;
                    fadeInTotalSamples = juce::jmax(1, static_cast<int>(currentSr * kSwapFadeInSec));
                    fadeInSamplesRemaining = fadeInTotalSamples;
                    activeNoteMap.fill(-1);
                    hasFadingTail.store(true, std::memory_order_release);
                } else {
                    garbageSfz = std::move(sfzEngine);
                    sfzEngine = std::move(preloaded.sfz);
                }
                usingSfz = true;
                liveBank = 0;
                livePreset = 0;
            }
            spareSf2.reset();
        } else if (!preloaded.isSfz && preloaded.sf2 != nullptr) {
            preloaded.sf2->setSampleRate(currentSr);
            preloaded.sf2->prepare(blockCap);
            preloaded.sf2->selectPreset(targetBank, targetPreset);
            {
                juce::SpinLock::ScopedLockType sl(engineLock);
                const bool outgoingAudible = usingSfz
                                                 ? (sfzEngine != nullptr && sfzEngine->activeVoiceCount() > 0)
                                                 : (engine != nullptr && engine->activeVoiceCount() > 0);
                if (outgoingAudible) {
                    garbageSf2 = std::move(fadingEngine);
                    garbageSfz = std::move(fadingSfz);
                    if (usingSfz) {
                        fadingSfz = std::move(sfzEngine);
                        fadingWasSfz = true;
                        garbageSf2 = std::move(engine);
                        engine = std::move(preloaded.sf2);
                    } else {
                        fadingEngine = std::move(engine);
                        fadingWasSfz = false;
                        engine = std::move(preloaded.sf2);
                    }
                    fadeOutTotalSamples = juce::jmax(1, static_cast<int>(currentSr * kSwapCrossfadeSec));
                    fadeOutSamplesRemaining = fadeOutTotalSamples;
                    fadeInTotalSamples = juce::jmax(1, static_cast<int>(currentSr * kSwapFadeInSec));
                    fadeInSamplesRemaining = fadeInTotalSamples;
                    activeNoteMap.fill(-1);
                    hasFadingTail.store(true, std::memory_order_release);
                } else {
                    garbageSf2 = std::move(engine);
                    engine = std::move(preloaded.sf2);
                }
                usingSfz = false;
                liveBank = targetBank;
                livePreset = targetPreset;
            }
        }
        garbageSf2.reset();
        garbageSfz.reset();
        preloaded.sf2.reset();
        preloaded.sfz.reset();
        bank.store(targetBank, std::memory_order_release);
        preset.store(targetPreset, std::memory_order_release);
        {
            const juce::ScopedLock sl(statusLock);
            pendingName = preloaded.file.getFileNameWithoutExtension();
            requestedPath = preloaded.file.getFullPathName();
            cachedLoadedFile = preloaded.file;
            loadErrorText.clear();
        }
        cachedPresetCount.store(preloaded.presetCount, std::memory_order_release);
        cachedLoaded.store(true, std::memory_order_release);
        loadStateValue.store(static_cast<int>(LoadState::Ready), std::memory_order_release);
    }

    void loadFileAsync(const juce::File& file) {
        {
            const juce::ScopedLock sl(statusLock);
            pendingName = file.getFileNameWithoutExtension();
            requestedPath = file.getFullPathName();
            loadErrorText.clear();
        }
        loadStartedMs.store(juce::Time::getMillisecondCounter(), std::memory_order_relaxed);
        loadStateValue.store(static_cast<int>(LoadState::Loading), std::memory_order_release);
        {
            std::lock_guard<std::mutex> lk(loadMu);
            loadTarget = file;
            loadPending = true;
            ++loadGeneration;
        }
        startLoadWorker();
        loadCv.notify_one();
    }

    bool loadFile(const juce::File& file) {
        unsigned int generation;
        {
            std::lock_guard<std::mutex> lk(loadMu);
            generation = ++loadGeneration;
            loadPending = false;
        }
        {
            const juce::ScopedLock sl(statusLock);
            pendingName = file.getFileNameWithoutExtension();
            requestedPath = file.getFullPathName();
            loadErrorText.clear();
        }
        return parseAndSwap(file, generation);
    }

    void unload() {
        {
            std::lock_guard<std::mutex> lk(loadMu);
            ++loadGeneration;
            loadPending = false;
        }
        auto empty = makeEngine();
        auto emptySfz = makeSfzEngine();
        std::unique_ptr<SoundFontEngine> oldFadingSf2;
        std::unique_ptr<SfzEngine> oldFadingSfz;
        {
            juce::SpinLock::ScopedLockType sl(engineLock);
            std::swap(engine, empty);
            std::swap(sfzEngine, emptySfz);
            oldFadingSf2 = std::move(fadingEngine);
            oldFadingSfz = std::move(fadingSfz);
            fadeOutSamplesRemaining = 0;
            fadeInSamplesRemaining = 0;
            activeLayerGain = 0.0f;
            hasFadingTail.store(false, std::memory_order_release);
            usingSfz = false;
            liveBank = -1;
            livePreset = -1;
        }
        empty.reset();
        emptySfz.reset();
        oldFadingSf2.reset();
        oldFadingSfz.reset();
        {
            const juce::ScopedLock sl(statusLock);
            pendingName.clear();
            requestedPath.clear();
            loadErrorText.clear();
            cachedLoadedFile = juce::File();
        }
        cachedLoaded.store(false, std::memory_order_release);
        cachedPresetCount.store(0, std::memory_order_release);
        lastVoiceCount.store(0, std::memory_order_relaxed);
        loadStateValue.store(static_cast<int>(LoadState::Idle), std::memory_order_release);
    }

    void selectPresetNow() {
        juce::SpinLock::ScopedLockType sl(engineLock);
        const int wantedBank = bank.load(std::memory_order_relaxed);
        const int wantedPreset = preset.load(std::memory_order_relaxed);
        if (wantedBank == liveBank && wantedPreset == livePreset)
            return;
        liveBank = wantedBank;
        livePreset = wantedPreset;
        engine->selectPreset(liveBank, livePreset);
    }

    void invalidateLivePreset() {
        juce::SpinLock::ScopedLockType sl(engineLock);
        liveBank = -1;
        livePreset = -1;
    }

    void renderInto(juce::AudioBuffer<float>& dest, juce::AudioBuffer<float>& scratch,
                    const juce::MidiBuffer& midi, bool clearDestination,
                    float globalTuningSemitones, float globalGainDb, bool forceSilent) {
        if (clearDestination)
            dest.clear();

        juce::SpinLock::ScopedTryLockType sl(engineLock);
        if (!sl.isLocked())
            return;

        const int numCh = dest.getNumChannels();
        const int numSamples = dest.getNumSamples();
        const double currentSr = sr.load(std::memory_order_relaxed);
        const bool loadedNow = usingSfz ? (sfzEngine != nullptr && sfzEngine->isLoaded()) : engine->isLoaded();
        const bool wantActive = !forceSilent && active.load(std::memory_order_relaxed) && loadedNow;

        auto mixOutgoingTail = [&]() {
            if (fadeOutSamplesRemaining <= 0 || numSamples <= 0 || numCh <= 0)
                return;
            const bool hasTailEngine = fadingWasSfz ? (fadingSfz != nullptr) : (fadingEngine != nullptr);
            if (!hasTailEngine || fadeScratch.getNumChannels() < numCh || fadeScratch.getNumSamples() < numSamples) {
                fadeOutSamplesRemaining = 0;
                return;
            }
            juce::AudioBuffer<float> tailView(fadeScratch.getArrayOfWritePointers(), numCh, numSamples);
            tailView.clear();
            if (fadingWasSfz)
                fadingSfz->render(tailView, emptyMidi);
            else
                fadingEngine->render(tailView, emptyMidi);

            const int step = juce::jmin(numSamples, fadeOutSamplesRemaining);
            const float startGain = fadeOutTotalSamples > 0
                                        ? static_cast<float>(fadeOutSamplesRemaining) / static_cast<float>(fadeOutTotalSamples)
                                        : 0.0f;
            fadeOutSamplesRemaining -= step;
            const float endGain = fadeOutTotalSamples > 0
                                      ? static_cast<float>(fadeOutSamplesRemaining) / static_cast<float>(fadeOutTotalSamples)
                                      : 0.0f;
            for (int ch = 0; ch < numCh; ++ch) {
                tailView.applyGainRamp(ch, 0, step, startGain, endGain);
                dest.addFrom(ch, 0, tailView, ch, 0, step);
            }
            if (fadeOutSamplesRemaining <= 0) {
                if (fadingWasSfz && fadingSfz != nullptr)
                    fadingSfz->allSoundOff();
                else if (!fadingWasSfz && fadingEngine != nullptr)
                    fadingEngine->allSoundOff();
            }
        };

        if (!wantActive) {
            const bool hasLiveVoices = loadedNow &&
                                       ((usingSfz && sfzEngine != nullptr && sfzEngine->activeVoiceCount() > 0) ||
                                        (!usingSfz && engine->activeVoiceCount() > 0));
            if (hasLiveVoices && activeLayerGain > 0.0005f && numSamples > 0 && numCh > 0) {
                const float fadeSamples = static_cast<float>(juce::jmax(1.0, currentSr * kDeactivateFadeSec));
                const float startGain = activeLayerGain;
                const float endGain = juce::jmax(0.0f, startGain - static_cast<float>(numSamples) / fadeSamples);
                activeLayerGain = endGain;

                auto renderFadeOut = [&](juce::AudioBuffer<float>& outBuf) {
                    if (usingSfz && sfzEngine != nullptr)
                        sfzEngine->render(outBuf, emptyMidi);
                    else
                        engine->render(outBuf, emptyMidi);
                    for (int ch = 0; ch < numCh; ++ch)
                        outBuf.applyGainRamp(ch, 0, numSamples, startGain, endGain);
                };
                if (clearDestination) {
                    renderFadeOut(dest);
                } else {
                    scratch.setSize(numCh, numSamples, false, false, true);
                    renderFadeOut(scratch);
                    for (int ch = 0; ch < numCh; ++ch)
                        dest.addFrom(ch, 0, scratch, ch, 0, numSamples);
                }
                if (activeLayerGain <= 0.0005f) {
                    activeLayerGain = 0.0f;
                    activeNoteMap.fill(-1);
                    if (usingSfz && sfzEngine != nullptr)
                        sfzEngine->allSoundOff();
                    else
                        engine->allSoundOff();
                }
            } else {
                activeLayerGain = 0.0f;
                activeNoteMap.fill(-1);
                if (usingSfz && sfzEngine != nullptr && sfzEngine->activeVoiceCount() > 0)
                    sfzEngine->allSoundOff();
                else if (!usingSfz && engine->activeVoiceCount() > 0)
                    engine->allSoundOff();
            }
            mixOutgoingTail();
            const bool stillFading = (activeLayerGain > 0.0005f) || (fadeOutSamplesRemaining > 0);
            hasFadingTail.store(stillFading, std::memory_order_release);
            lastVoiceCount.store(stillFading ? 1 : 0, std::memory_order_relaxed);
            peakLevel.store(peakLevel.load(std::memory_order_relaxed) * 0.7f, std::memory_order_relaxed);
            for (int i = 0; i < kScopePoints; ++i)
                scopeRing[(size_t)i].store(0.0f, std::memory_order_relaxed);
            return;
        }

        if (!usingSfz && !isLoadInProgress()) {
            const int wantedBank = bank.load(std::memory_order_relaxed);
            const int wantedPreset = preset.load(std::memory_order_relaxed);
            if (wantedBank != liveBank || wantedPreset != livePreset) {
                liveBank = wantedBank;
                livePreset = wantedPreset;
                engine->selectPreset(liveBank, livePreset);
            }
        }

        applyMacrosToEngine(globalTuningSemitones, globalGainDb, dest.getNumSamples());

        const int coarseSemis = juce::roundToInt(juce::jlimit(
            -kMaxCoarseSemitones, kMaxCoarseSemitones, coarseTune.load(std::memory_order_relaxed)));
        const int loKey = juce::jlimit(0, 127, lowNote.load(std::memory_order_relaxed));
        const int hiKey = juce::jlimit(loKey, 127, highNote.load(std::memory_order_relaxed));
        const bool keyFiltered = (loKey > 0 || hiKey < 127);
        const int vCurve = juce::jlimit(0, 3, velocityCurve.load(std::memory_order_relaxed));
        const float vSense = juce::jlimit(0.0f, 1.0f, velocitySense.load(std::memory_order_relaxed));
        const bool velShaped = (vCurve != 0 || vSense < 0.999f);
        const juce::MidiBuffer* renderMidi = &midi;
        if (!midi.isEmpty()) {
            transposedMidi.clear();
            for (const auto meta : midi) {
                auto msg = meta.getMessage();
                if (msg.isNoteOn()) {
                    const int rawNote = msg.getNoteNumber();
                    if (rawNote < loKey || rawNote > hiKey)
                        continue;
                    if (velShaped) {
                        const float rawV = juce::jlimit(1.0f / 127.0f, 1.0f, msg.getFloatVelocity());
                        float curved = rawV;
                        if (vCurve == 1)      curved = std::pow(rawV, 0.65f);
                        else if (vCurve == 2) curved = std::pow(rawV, 1.55f);
                        else if (vCurve == 3) curved = 0.85f;
                        const float blended = 0.85f + (curved - 0.85f) * vSense;
                        msg.setVelocity(juce::jlimit(1.0f / 127.0f, 1.0f, blended));
                    }
                    const int shifted = juce::jlimit(0, 127, rawNote + coarseSemis);
                    if (activeNoteMap[(size_t)rawNote] >= 0 && activeNoteMap[(size_t)rawNote] != shifted)
                        transposedMidi.addEvent(juce::MidiMessage::noteOff(msg.getChannel(), activeNoteMap[(size_t)rawNote]),
                                                meta.samplePosition);
                    activeNoteMap[(size_t)rawNote] = static_cast<int8_t>(shifted);
                    ++filterHeldNotes;
                    filterAdsr.noteOn();
                    msg.setNoteNumber(shifted);
                } else if (msg.isNoteOff()) {
                    const int rawNote = msg.getNoteNumber();
                    if (activeNoteMap[(size_t)rawNote] < 0 && (rawNote < loKey || rawNote > hiKey))
                        continue;
                    const int shifted = activeNoteMap[(size_t)rawNote] >= 0
                                            ? static_cast<int>(activeNoteMap[(size_t)rawNote])
                                            : juce::jlimit(0, 127, rawNote + coarseSemis);
                    activeNoteMap[(size_t)rawNote] = -1;
                    filterHeldNotes = juce::jmax(0, filterHeldNotes - 1);
                    if (filterHeldNotes == 0)
                        filterAdsr.noteOff();
                    msg.setNoteNumber(shifted);
                } else if (msg.isAllNotesOff() || msg.isAllSoundOff()) {
                    activeNoteMap.fill(-1);
                    filterHeldNotes = 0;
                    filterAdsr.noteOff();
                }
                transposedMidi.addEvent(msg, meta.samplePosition);
            }
            renderMidi = &transposedMidi;
        }

        auto renderTarget = [&](juce::AudioBuffer<float>& outBuf) {
            if (usingSfz && sfzEngine != nullptr)
                sfzEngine->render(outBuf, *renderMidi);
            else
                engine->render(outBuf, *renderMidi);
        };
        auto applyEntryEnvelopes = [&](juce::AudioBuffer<float>& outBuf) {
            if (activeLayerGain < 0.9995f && numSamples > 0) {
                const float fadeSamples = static_cast<float>(juce::jmax(1.0, currentSr * kActivateFadeSec));
                const float startG = activeLayerGain;
                const float endG = juce::jmin(1.0f, startG + static_cast<float>(numSamples) / fadeSamples);
                activeLayerGain = endG;
                for (int ch = 0; ch < numCh; ++ch)
                    outBuf.applyGainRamp(ch, 0, numSamples, startG, endG);
            } else {
                activeLayerGain = 1.0f;
            }
            if (fadeInSamplesRemaining > 0 && fadeInTotalSamples > 0 && numSamples > 0) {
                const int step = juce::jmin(numSamples, fadeInSamplesRemaining);
                const float startG = static_cast<float>(fadeInTotalSamples - fadeInSamplesRemaining) /
                                     static_cast<float>(fadeInTotalSamples);
                fadeInSamplesRemaining -= step;
                const float endG = static_cast<float>(fadeInTotalSamples - fadeInSamplesRemaining) /
                                   static_cast<float>(fadeInTotalSamples);
                for (int ch = 0; ch < numCh; ++ch)
                    outBuf.applyGainRamp(ch, 0, step, startG, endG);
            }
        };
        const float panVal = juce::jlimit(-1.0f, 1.0f, pan.load(std::memory_order_relaxed));
        const bool applyPan = (numCh >= 2 && std::abs(panVal) > 0.001f);
        const float panGainL = applyPan && panVal > 0.0f
                                   ? std::cos(panVal * juce::MathConstants<float>::halfPi)
                                   : 1.0f;
        const float panGainR = applyPan && panVal < 0.0f
                                   ? std::cos(-panVal * juce::MathConstants<float>::halfPi)
                                   : 1.0f;
        auto publishTelemetry = [&](const juce::AudioBuffer<float>& srcBuf) {
            if (numSamples <= 0 || srcBuf.getNumChannels() <= 0)
                return;
            const float* ch0 = srcBuf.getReadPointer(0);
            const float* ch1 = srcBuf.getNumChannels() > 1 ? srcBuf.getReadPointer(1) : ch0;
            float pk = 0.0f;
            for (int i = 0; i < numSamples; i += 2) {
                const float v = juce::jmax(std::abs(ch0[i]), std::abs(ch1[i]));
                if (v > pk)
                    pk = v;
            }
            const float prev = peakLevel.load(std::memory_order_relaxed);
            peakLevel.store(pk > prev ? pk : (prev * 0.86f + pk * 0.14f), std::memory_order_relaxed);
            for (int k = 0; k < kScopePoints; ++k) {
                const int idx = (k * numSamples) / kScopePoints;
                const float mono = 0.5f * (ch0[idx] + ch1[idx]);
                scopeRing[(size_t)k].store(mono, std::memory_order_relaxed);
            }
        };

        if (clearDestination) {
            renderTarget(dest);
            applyEntryEnvelopes(dest);
            if (applyPan) {
                dest.applyGain(0, 0, numSamples, panGainL);
                dest.applyGain(1, 0, numSamples, panGainR);
            }
            mixOutgoingTail();
            publishTelemetry(dest);
        } else {
            scratch.setSize(numCh, numSamples, false, false, true);
            renderTarget(scratch);
            applyEntryEnvelopes(scratch);
            if (applyPan) {
                scratch.applyGain(0, 0, numSamples, panGainL);
                scratch.applyGain(1, 0, numSamples, panGainR);
            }
            publishTelemetry(scratch);
            for (int ch = 0; ch < numCh; ++ch)
                dest.addFrom(ch, 0, scratch, ch, 0, numSamples);
            mixOutgoingTail();
        }
        hasFadingTail.store(fadeOutSamplesRemaining > 0, std::memory_order_release);
        const int voices = (usingSfz && sfzEngine != nullptr) ? sfzEngine->activeVoiceCount()
                                                              : engine->activeVoiceCount();
        lastVoiceCount.store(voices, std::memory_order_relaxed);
    }

private:
    static constexpr double kMinSampleRate = 8000.0;
    static constexpr double kFallbackSampleRate = 44100.0;
    static constexpr float kEnvelopeOctaveSpan = 6.0f;
    static constexpr float kMaxAttackAddSec = 5.0f;
    static constexpr float kMaxDecayAddSec = 15.0f;
    static constexpr float kMaxReleaseAddSec = 12.0f;
    static constexpr float kCutoffMinHz = 80.0f;
    static constexpr float kCutoffRangeRatio = 250.0f;
    static constexpr float kCutoffOctaveSpan = 6.0f;
    static constexpr float kResonanceDownOctaves = 2.0f;
    static constexpr float kResonanceUpOctaves = 7.0f;
    static constexpr float kSustainPresetThreshold = 0.999f;
    static constexpr float kMinLayerGainDb = -60.0f;

    std::unique_ptr<SoundFontEngine> makeEngine() const {
        auto e = std::make_unique<SoundFontEngine>();
        e->setSampleRate(sr.load(std::memory_order_acquire));
        e->prepare(blockCapacity.load(std::memory_order_acquire));
        return e;
    }

    std::unique_ptr<SfzEngine> makeSfzEngine() const {
        auto e = std::make_unique<SfzEngine>();
        e->setSampleRate(sr.load(std::memory_order_acquire));
        e->prepare(blockCapacity.load(std::memory_order_acquire));
        return e;
    }

    void applyMacrosToEngine(float globalTuningSemitones, float globalGainDb, int blockSamples = 256) {
        const float a = attack.load(std::memory_order_relaxed);
        const float d = decay.load(std::memory_order_relaxed);
        const float s = sustainLvl.load(std::memory_order_relaxed);
        const float r = release.load(std::memory_order_relaxed);
        float c = cutoff.load(std::memory_order_relaxed);
        const float envAmt = juce::jlimit(-1.0f, 1.0f, filtEnvAmt.load(std::memory_order_relaxed));
        if (std::abs(envAmt) > 0.001f) {
            const float fa = juce::jlimit(0.0f, 1.0f, filtAttack.load(std::memory_order_relaxed));
            const float fd = juce::jlimit(0.0f, 1.0f, filtDecay.load(std::memory_order_relaxed));
            const float fs = juce::jlimit(0.0f, 1.0f, filtSustain.load(std::memory_order_relaxed));
            const float fr = juce::jlimit(0.0f, 1.0f, filtRelease.load(std::memory_order_relaxed));
            juce::ADSR::Parameters fp;
            fp.attack  = 0.002f + fa * fa * 2.5f;
            fp.decay   = 0.010f + fd * fd * 4.0f;
            fp.sustain = fs;
            fp.release = 0.010f + fr * fr * 4.0f;
            filterAdsr.setParameters(fp);
            float envVal = 0.0f;
            const int n = juce::jmax(1, blockSamples);
            for (int si = 0; si < n; ++si)
                envVal = filterAdsr.getNextSample();
            c = juce::jlimit(0.0f, 1.0f, c + envVal * envAmt * 0.55f);
        }
        const float q = resonance.load(std::memory_order_relaxed);
        const float fine = juce::jlimit(-kMaxFineCents, kMaxFineCents,
                                        fineTune.load(std::memory_order_relaxed));
        const float lvl = juce::jlimit(0.0f, 1.0f, level.load(std::memory_order_relaxed));

        auto envScale = [](float k) {
            if (k <= kNeutralMacro)
                return std::exp2((k - kNeutralMacro) * kEnvelopeOctaveSpan);
            const float u = (k - kNeutralMacro) * 2.0f;
            return 1.0f + u * 3.0f;
        };
        auto envAdd = [](float k, float maxSec) {
            if (k <= kNeutralMacro)
                return 0.0f;
            const float u = (k - kNeutralMacro) * 2.0f;
            return u * u * maxSec;
        };

        engine->setEnvelopeMacros(envScale(a), envScale(d),
                                  s >= kSustainPresetThreshold ? -1.0f : s, envScale(r));
        engine->setEnvelopeAdds(envAdd(a, kMaxAttackAddSec), envAdd(d, kMaxDecayAddSec),
                                envAdd(r, kMaxReleaseAddSec));

        const float resScale = q <= kNeutralMacro
                                   ? std::exp2((q - kNeutralMacro) * kResonanceDownOctaves)
                                   : std::exp2((q - kNeutralMacro) * kResonanceUpOctaves);
        const float tuningTotal = globalTuningSemitones + (fine / kCentsPerSemitone);
        const float layerDb = lvl <= 0.001f ? kMinLayerGainDb : juce::Decibels::gainToDecibels(lvl);
        const float gainTotalDb = globalGainDb + layerDb;

        if (usingSfz && sfzEngine != nullptr) {
            if (c < kNeutralMacro) {
                const float maxHz = kCutoffMinHz * std::pow(kCutoffRangeRatio, c * 2.0f);
                sfzEngine->setFilterCutoffMaxHz(maxHz);
                sfzEngine->setFilterMacros(1.0f, resScale);
            } else {
                sfzEngine->setFilterCutoffMaxHz(0.0f);
                sfzEngine->setFilterMacros(std::exp2((c - kNeutralMacro) * kCutoffOctaveSpan), resScale);
            }
            sfzEngine->setTuningSemitones(tuningTotal);
            sfzEngine->setGainDb(gainTotalDb);
            return;
        }

        engine->setEnvelopeMacros(envScale(a), envScale(d),
                                  s >= kSustainPresetThreshold ? -1.0f : s, envScale(r));
        engine->setEnvelopeAdds(envAdd(a, kMaxAttackAddSec), envAdd(d, kMaxDecayAddSec),
                                envAdd(r, kMaxReleaseAddSec));

        if (c < kNeutralMacro) {
            const float maxHz = kCutoffMinHz * std::pow(kCutoffRangeRatio, c * 2.0f);
            engine->setFilterCutoffMaxHz(maxHz);
            engine->setFilterMacros(1.0f, resScale);
        } else {
            engine->setFilterCutoffMaxHz(0.0f);
            engine->setFilterMacros(std::exp2((c - kNeutralMacro) * kCutoffOctaveSpan), resScale);
        }

        engine->setTuningSemitones(tuningTotal);
        engine->setGainDb(gainTotalDb);
    }

    bool parseAndSwap(const juce::File& file, unsigned int generation) {
        const bool isSfz = file.hasFileExtension(".sfz");
        if (isSfz) {
            auto freshSfz = makeSfzEngine();
            const bool ok = freshSfz->load(file);

            bool superseded;
            {
                std::lock_guard<std::mutex> lk(loadMu);
                superseded = generation != loadGeneration;
            }
            if (superseded)
                return ok;

            if (ok) {
                {
                    juce::SpinLock::ScopedLockType sl(engineLock);
                    std::swap(sfzEngine, freshSfz);
                    sfzEngine->setSampleRate(sr.load(std::memory_order_acquire));
                    usingSfz = true;
                    liveBank = 0;
                    livePreset = 0;
                }
                freshSfz.reset();
                {
                    const juce::ScopedLock sl(statusLock);
                    cachedLoadedFile = file;
                }
                cachedPresetCount.store(1, std::memory_order_release);
                cachedLoaded.store(true, std::memory_order_release);
                loadStateValue.store(static_cast<int>(LoadState::Ready), std::memory_order_release);
            } else {
                {
                    const juce::ScopedLock sl(statusLock);
                    loadErrorText = juce::String("Could not load ") + file.getFileName() +
                                    (file.existsAsFile() ? " - not a readable SFZ instrument"
                                                         : " - file not found");
                }
                loadStateValue.store(static_cast<int>(LoadState::Failed), std::memory_order_release);
            }
            return ok;
        }

        auto fresh = makeEngine();
        const bool ok = fresh->load(file);

        bool superseded;
        {
            std::lock_guard<std::mutex> lk(loadMu);
            superseded = generation != loadGeneration;
        }
        if (superseded)
            return ok;

        if (ok) {
            const int pCount = fresh->presetCount();
            const int wantedBank = bank.load(std::memory_order_relaxed);
            const int wantedPreset = preset.load(std::memory_order_relaxed);
            fresh->setSampleRate(sr.load(std::memory_order_acquire));
            fresh->selectPreset(wantedBank, wantedPreset);
            {
                juce::SpinLock::ScopedLockType sl(engineLock);
                std::swap(engine, fresh);
                usingSfz = false;
                liveBank = wantedBank;
                livePreset = wantedPreset;
            }
            fresh.reset();
            {
                const juce::ScopedLock sl(statusLock);
                cachedLoadedFile = file;
            }
            cachedPresetCount.store(pCount, std::memory_order_release);
            cachedLoaded.store(true, std::memory_order_release);
            loadStateValue.store(static_cast<int>(LoadState::Ready), std::memory_order_release);
        } else {
            {
                const juce::ScopedLock sl(statusLock);
                loadErrorText = juce::String("Could not load ") + file.getFileName() +
                                (file.existsAsFile() ? " - not a readable SoundFont 2 bank"
                                                     : " - file not found");
            }
            loadStateValue.store(static_cast<int>(LoadState::Failed), std::memory_order_release);
        }
        return ok;
    }

    void startLoadWorker() {
        if (loadWorker.joinable())
            return;
        loadWorker = std::thread([this] { loadWorkerLoop(); });
    }

    void loadWorkerLoop() {
        for (;;) {
            juce::File file;
            unsigned int generation;
            {
                std::unique_lock<std::mutex> lk(loadMu);
                loadCv.wait(lk, [&] { return loadQuit || loadPending; });
                if (loadQuit)
                    return;
                file = loadTarget;
                generation = loadGeneration;
                loadPending = false;
            }
            parseAndSwap(file, generation);
        }
    }

    std::unique_ptr<SoundFontEngine> engine;
    std::unique_ptr<SfzEngine> sfzEngine;
    std::unique_ptr<SoundFontEngine> fadingEngine;
    std::unique_ptr<SfzEngine> fadingSfz;
    bool usingSfz = false;
    bool fadingWasSfz = false;
    int fadeOutSamplesRemaining = 0;
    int fadeOutTotalSamples = 0;
    int fadeInSamplesRemaining = 0;
    int fadeInTotalSamples = 0;
    float activeLayerGain = 1.0f;
    std::atomic<bool> hasFadingTail{false};
    juce::AudioBuffer<float> fadeScratch;
    juce::MidiBuffer emptyMidi;
    mutable juce::SpinLock engineLock;
    std::array<int8_t, 128> activeNoteMap{};
    juce::MidiBuffer transposedMidi;
    std::atomic<int> lastVoiceCount{0};
    std::atomic<float> peakLevel{0.0f};
    std::array<std::atomic<float>, kScopePoints> scopeRing{};
    int liveBank = -1;
    int livePreset = -1;
    juce::ADSR filterAdsr;
    int filterHeldNotes = 0;
    std::atomic<double> sr{kFallbackSampleRate};
    std::atomic<int> blockCapacity{SoundFontEngine::kDefaultMaxBlock};

    std::thread loadWorker;
    std::mutex loadMu;
    std::condition_variable loadCv;
    bool loadPending = false, loadQuit = false;
    unsigned int loadGeneration = 0;
    juce::File loadTarget;
    std::atomic<int> loadStateValue{static_cast<int>(LoadState::Idle)};
    std::atomic<juce::uint32> loadStartedMs{0};
    mutable juce::CriticalSection statusLock;
    juce::String pendingName, loadErrorText, requestedPath;
    juce::File cachedLoadedFile;
    std::atomic<bool> cachedLoaded{false};
    std::atomic<int> cachedPresetCount{0};
};

} // namespace Fanfare
