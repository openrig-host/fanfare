// tools/selftest.cpp - headless self-test harness for Fanfare.
// NOT part of the app build. Links against the app objects (minus Main.obj)
// and exercises the real load path without a GUI, audio device, or any
// power/affinity changes (those live in MainComponent, not the engine).
//
// Usage:
//   selftest <song.json> [--parse-only]   load one song, run all checks
//   selftest --web <port>                 start the tablet web server, idle
//
// Exit code: 0 = all checks passed, 1 = failures, 2 = usage error.

#include <JuceHeader.h>
#include "AppSettings.h"
#include "AudioSettingsXml.h"
#include "ControllerTemplateLibrary.h"
#include "CpuTopology.h"
#include "FanfareEngine.h"
#include "GlitchTelemetry.h"
#include "HelpLauncher.h"
#include "LiveMidiMonitorState.h"
#include "MasterOutputLimiter.h"
#include "MixerStripLabels.h"
#include "NoteRangeComponent.h"
#include "PianoKeyGeometry.h"
#include "SamplerDragPayloads.h"
#include "StageKeyboardDock.h"
#include "StageSetupManager.h"
#include "SetlistManager.h"
#include "OutOfProcessPluginScanner.h"
#include "PluginPickerModel.h"
#include "PluginQuarantine.h"
#include "RigBuilder.h"
#include "RigTransitioner.h"
#include "FanfareConstants.h"
#include "PluginBuildGate.h"
#include "SetupMidiTriggers.h"
#include "StripState.h"
#include "LushReverb.h"
#include "PedalboardProcessor.h"
#include "Synth/Fm/FmSynthProcessor.h"
#include "Synth/Fm/FmMacros.h"
#include "Sounds/EnginePresetSources.h"
#include "Sounds/SoundLoader.h"
#include "Synth/SoundFont/SoundFontEngine.h"
#include "Synth/SoundFont/SoundFontProcessor.h"
#include "YoutubeDownloadManager.h"
#include "Web/OpenRigWebServer.h"
#include "SoundLibrary/SoundLibraryArtwork.h"
#include "SoundLibrary/SoundLibraryBrowser.h"
#include "SoundLibrary/SoundLibraryCatalog.h"
#include "SoundLibrary/SoundLibraryDownloader.h"
#include "SoundLibrary/SoundCategoryFxRecipe.h"
#include "SoundLibrary/SoundLibraryIso.h"
#include "SoundLibrary/SoundLibraryMd5.h"
#include "SoundLibrary/SoundLibrarySfzSf2Compiler.h"
#include "SoundLibrary/SoundLibraryStore.h"
#include "SoundLibrary/PkwareExplode.h"
#include "SoundLibrary/RolandDiskExtractor.h"
#include "Synth/SoundFont/ui/NowPlayingThumbResolver.h"
#include "Synth/SoundFont/ui/NowPlayingCard.h"
#include <atomic>
#include <cmath>
#include <limits>
#include <optional>
#ifndef _WIN32
#include <csignal>
#endif
#include <cstdio>
#include <functional>
#include <thread>

namespace {

template <typename CheckFn>
void runSongRecallOutcomeTests(CheckFn&& check) {
    using Transition = Fanfare::RigTransitioner;
    constexpr float oldLevel = 0.25f;
    constexpr float newLevel = 0.75f;
    const juce::TemporaryFile song(".json");
    const juce::TemporaryFile cleanSlateSong(".json");
    const juce::TemporaryFile missingPluginSong(".json");
    const auto missingPlugin = song.getFile().getSiblingFile(
        song.getFile().getFileNameWithoutExtension() + "-missing.vst3");
    const auto missingPluginPath = juce::JSON::toString(juce::var(missingPlugin.getFullPathName()));
    const bool saved = song.getFile().replaceWithText(
        R"({"version":2,"fohMasterLevel":0.75,"channels":[]})") &&
        cleanSlateSong.getFile().replaceWithText(
        R"({"version":2,"freshBuild":true,"fohMasterLevel":0.75,"channels":[]})") &&
        missingPluginSong.getFile().replaceWithText(
            R"({"version":2,"fohMasterLevel":0.25,"channels":[{"chain":[{"name":"Unavailable","path":)" +
            missingPluginPath + "}]}]}");
    check(saved, "Song recall: wrote ordinary, Clean Slate and missing plug-in fixtures");
    if (!saved)
        return;

    FanfareEngine engine;
    Transition transition(engine);
    engine.setFohMasterLevel(oldLevel);
    auto* keyboard = engine.getSlot(1);
    keyboard->setChainSlotSynth(0, true);
    const auto initialRackId = engine.getCommittedRackId();

    struct Completion {
        juce::WaitableEvent received;
        std::optional<Transition::Result> result;
    };
    const auto start = [&](const juce::File& file, std::function<void(juce::String)> progress = {}) {
        const auto completion = std::make_shared<Completion>();
        const bool dispatched = juce::MessageManager::callSync([&] {
            transition.transitionToFile(file, {std::move(progress),
                [completion](const Transition::Result& result) {
                    completion->result = result;
                    completion->received.signal();
                }});
        });
        return dispatched ? completion : nullptr;
    };
    const auto finish = [&](const std::shared_ptr<Completion>& completion)
        -> std::optional<Transition::Result> {
        // Missing plug-in fixtures run both off-thread and message-thread
        // discovery attempts (several seconds on Windows).
        if (completion && completion->received.wait(30000) && transition.waitForThreadToExit(30000))
            return completion->result;
        transition.stopTransition();
        return std::nullopt;
    };

    {
        const FanfareEngine::ScopedAudioQuietWindow quietWindow(engine);
        check(quietWindow.acquired(), "Song recall: acquired fixture quiet window");

        const auto refused = finish(start(song.getFile()));
        check(refused && refused->outcome == Transition::Outcome::failed &&
                  refused->previousRack == Transition::PreviousRack::retained &&
                  refused->requestId > 0 &&
                  refused->committedRackId == initialRackId &&
                  engine.getCommittedRackId() == initialRackId &&
                  engine.getFohMasterLevel() == oldLevel && keyboard->isChainSlotSynth(0),
              "Song recall: denied apply reports failure and retains the old rack");

        const auto refusedClear = finish(start(cleanSlateSong.getFile()));
        check(refusedClear && refusedClear->outcome == Transition::Outcome::failed &&
                  refusedClear->previousRack == Transition::PreviousRack::retained &&
                  refusedClear->requestId > refused->requestId &&
                  refusedClear->committedRackId == initialRackId &&
                  refusedClear->message.containsIgnoreCase("Clean Slate") &&
                  engine.getFohMasterLevel() == oldLevel && keyboard->isChainSlotSynth(0),
              "Song recall: denied Clean Slate clear keeps the old rack and stops the switch");
    }

    const auto cancelled = finish(start(song.getFile(), [&](const juce::String& progress) {
        if (progress == "Applying...")
            transition.requestCancel();
    }));
    check(cancelled && cancelled->outcome == Transition::Outcome::cancelled &&
              cancelled->previousRack == Transition::PreviousRack::retained &&
              cancelled->committedRackId == initialRackId &&
              engine.getFohMasterLevel() == oldLevel && keyboard->isChainSlotSynth(0),
          "Song recall: cancellation before the queued apply retains the old rack");

    const auto cleared = finish(start(cleanSlateSong.getFile(), [&](const juce::String& progress) {
        if (progress == "Building plugins...")
            transition.requestCancel();
    }));
    check(cleared && cleared->outcome == Transition::Outcome::cancelled &&
              cleared->previousRack == Transition::PreviousRack::cleared &&
              cleared->committedRackId > initialRackId &&
              engine.getFohMasterLevel() == oldLevel && !keyboard->isChainSlotSynth(0),
          "Song recall: cancellation after Clean Slate reports the cleared rack");

    const auto afterClearRackId = engine.getCommittedRackId();
    const auto retry = finish(start(song.getFile()));
    check(retry && retry->outcome == Transition::Outcome::applied &&
              retry->failedPlugins.empty() &&
              retry->committedRackId > afterClearRackId &&
              engine.getCommittedRackId() == retry->committedRackId &&
              engine.getFohMasterLevel() == newLevel,
          "Song recall: an ordinary retry commits the requested song");

    engine.setFohMasterLevel(oldLevel);
    struct ApplyingGate {
        juce::WaitableEvent progressReceived;
        juce::WaitableEvent releaseProgress;
    };
    const auto gate = std::make_shared<ApplyingGate>();
    const auto committing = start(song.getFile(), [gate](const juce::String& progress) {
        if (progress == "Applying...") {
            gate->progressReceived.signal();
            gate->releaseProgress.wait(5000);
        }
    });
    const bool sawProgress = gate->progressReceived.wait(5000);
    bool applyStarted = false;
    if (sawProgress) {
        const juce::ScopedLock lock(engine.getCallbackLock());
        gate->releaseProgress.signal();
        const auto deadline = juce::Time::getMillisecondCounterHiRes() + 3000.0;
        while (!engine.isRigTransitioning() && juce::Time::getMillisecondCounterHiRes() < deadline)
            juce::Thread::sleep(1);
        applyStarted = engine.isRigTransitioning();
        transition.requestCancel();
    }
    const auto committed = finish(committing);
    check(applyStarted && committed && committed->outcome == Transition::Outcome::applied &&
              committed->committedRackId > retry->committedRackId &&
              engine.getFohMasterLevel() == newLevel,
          "Song recall: cancellation after apply starts reports the actual commit");

    const auto degraded = finish(start(missingPluginSong.getFile()));
    check(degraded && degraded->outcome == Transition::Outcome::applied &&
              degraded->failedPlugins.size() == 1 &&
              committed && degraded->committedRackId > committed->committedRackId &&
              engine.getFohMasterLevel() == oldLevel,
          "Song recall: a missing plug-in is reported with the committed song");
}

template <typename CheckFn>
void runPreloadTransactionTests(CheckFn&& check) {
    struct TestDoublePlugin : juce::AudioPluginInstance {
        juce::String pluginName;
        juce::String pluginPath;
        explicit TestDoublePlugin(juce::String n, juce::String p)
            : pluginName(std::move(n)), pluginPath(std::move(p)) {}
        void fillInPluginDescription(juce::PluginDescription& d) const override {
            d.name = pluginName;
            d.fileOrIdentifier = pluginPath;
            d.pluginFormatName = "TestDouble";
            d.isInstrument = true;
        }
        const juce::String getName() const override { return pluginName; }
        void prepareToPlay(double, int) override {}
        void releaseResources() override {}
        void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}
        double getTailLengthSeconds() const override { return 0.0; }
        bool acceptsMidi() const override { return true; }
        bool producesMidi() const override { return false; }
        juce::AudioProcessorEditor* createEditor() override { return nullptr; }
        bool hasEditor() const override { return false; }
        int getNumPrograms() override { return 1; }
        int getCurrentProgram() override { return 0; }
        void setCurrentProgram(int) override {}
        const juce::String getProgramName(int) override { return {}; }
        void changeProgramName(int, const juce::String&) override {}
        void getStateInformation(juce::MemoryBlock&) override {}
        void setStateInformation(const void*, int) override {}
    };

    FanfareEngine engine;
    engine.prepareToPlay(512, 48000.0);

    const juce::String key = FanfareEngine::stagingKeyFor(0, 0, true);
    const juce::String pathA = engine.normalizePath("C:/Plugins/PianoA.vst3");
    const juce::String pathB = engine.normalizePath("C:/Plugins/OrganB.vst3");
    const juce::String stateA = "c3RhdGVB";
    const juce::String stateB = "c3RhdGVC";

    // 1. Barrier stale-publication race: Preload B pauses before commit, Song C
    //    advances generation, B resumes -> commit must reject B and C sees empty cache.
    {
        const juce::TemporaryFile songB(".json");
        const bool wroteB = songB.getFile().replaceWithText(R"({"version":2,"channels":[]})");
        check(wroteB, "PreloadTx: wrote Song B fixture");

        Fanfare::SetlistPreloaderThread preloader(&engine);
        juce::WaitableEvent enteredBarrier;
        juce::WaitableEvent releaseBarrier;
        preloader.onBeforeCommitBatch = [&]() {
            enteredBarrier.signal();
            releaseBarrier.wait(5000);
        };

        preloader.preloadSetup(songB.getFile());
        const bool hitBarrier = enteredBarrier.wait(5000);
        // Song C arrives while B is paused right before commitPreloadedBatch
        const auto genC = engine.beginPreloadGeneration();
        releaseBarrier.signal();
        // Wait for preloader worker to finish its rejected commit attempt
        const auto deadline = juce::Time::getMillisecondCounterHiRes() + 5000.0;
        while (preloader.isPreloading() && juce::Time::getMillisecondCounterHiRes() < deadline)
            juce::Thread::sleep(5);

        const juce::String hashB = FanfareEngine::computeRigContentHash(songB.getFile().loadFileAsString());
        const bool promotedStaleB = engine.promotePreloadedToStagedIfMatch(songB.getFile(), hashB);
        check(hitBarrier && genC > 0 && !promotedStaleB && !preloader.getIsPreloaded(),
              "PreloadTx: stale Preload B paused at barrier is rejected after Song C supersedes generation");
        preloader.stopThread(5000);
    }

    // 2. Direct generation-scoped batch commit + in-place file edit invalidation
    {
        const juce::TemporaryFile songB(".json");
        const juce::String v1 = R"({"version":2,"fohMasterLevel":0.5,"channels":[]})";
        const juce::String v2 = R"({"version":2,"fohMasterLevel":0.9,"channels":[]})";
        songB.getFile().replaceWithText(v1);
        const juce::String hash1 = FanfareEngine::computeRigContentHash(v1);
        const juce::String hash2 = FanfareEngine::computeRigContentHash(v2);

        const auto genB = engine.beginPreloadGeneration();
        FanfareEngine::PreloadBatch batch;
        batch.generation = genB;
        batch.sourceFile = songB.getFile();
        batch.contentHash = hash1;
        batch.plugins[key] = {std::make_unique<TestDoublePlugin>("PianoA", pathA),
                              pathA, stateA, 48000.0, 512, true};
        batch.failedKeys.insert("S:1:0");
        check(engine.commitPreloadedBatch(std::move(batch)),
              "PreloadTx: active generation batch commits cleanly");

        // Edit Song B in place on disk -> content hash changes -> promotion must reject
        songB.getFile().replaceWithText(v2);
        check(hash1 != hash2 &&
                  !engine.promotePreloadedToStagedIfMatch(songB.getFile(), hash2) &&
                  !engine.stagingHasKey(key) &&
                  !engine.isStagedBuildFailed("S:1:0"),
              "PreloadTx: in-place file edit invalidates preloaded batch and scoped failures");
    }

    // 3. Consumption metadata validation (path, state, sampleRate, maxBlockSize)
    {
        auto stage = [&](const juce::String& p, const juce::String& st, double sr, int bs, bool stateOk) {
            engine.pushStagedPlugin(key, {std::make_unique<TestDoublePlugin>("Plug", p),
                                          p, st, sr, bs, stateOk});
        };

        std::unique_ptr<juce::AudioPluginInstance> out;
        bool restoreOk = true;

        stage(pathA, stateA, 48000.0, 512, true);
        check(!engine.popStagedPlugin(key, pathB, stateA, out, &restoreOk) && out == nullptr &&
                  !engine.stagingHasKey(key),
              "PreloadTx: mismatched plugin path is rejected and discarded on pop");

        stage(pathA, stateA, 48000.0, 512, true);
        check(!engine.popStagedPlugin(key, pathA, stateB, out, &restoreOk) && out == nullptr,
              "PreloadTx: mismatched state blob is rejected on pop");

        stage(pathA, stateA, 44100.0, 512, true);
        check(!engine.popStagedPlugin(key, pathA, stateA, out, &restoreOk) && out == nullptr,
              "PreloadTx: mismatched sample rate is rejected on pop");

        stage(pathA, stateA, 48000.0, 128, true);
        check(!engine.popStagedPlugin(key, pathA, stateA, out, &restoreOk) && out == nullptr,
              "PreloadTx: insufficient block size is rejected on pop");

        stage(pathA, stateA, 48000.0, 512, false);
        check(engine.popStagedPlugin(key, pathA, stateA, out, &restoreOk) &&
                  out != nullptr && !restoreOk,
              "PreloadTx: exact metadata match pops instance and preserves stateRestoreOk=false");
    }

    // 4. Failed-state-cache guard (#3): failed setStateInformation must NOT be cached
    {
        engine.pushStagedPlugin(key, {std::make_unique<TestDoublePlugin>("PianoA", pathA),
                                      pathA, stateA, 48000.0, 512, false});
        auto* pvObj = new juce::DynamicObject();
        pvObj->setProperty("path", pathA);
        pvObj->setProperty("state", stateA);
        engine.loadPluginFromVarSmart(0, 0, juce::var(pvObj), true);
        check(!engine.isPluginStateIdentical(key, stateA),
              "PreloadTx: failed setStateInformation is not cached in lastAppliedPluginStates");
    }

    // 5. Scoped failure isolation: discarded preload batch failures do not poison Song C
    {
        const auto genB = engine.beginPreloadGeneration();
        FanfareEngine::PreloadBatch staleBatch;
        staleBatch.generation = genB;
        staleBatch.failedKeys.insert("S:2:0");
        engine.invalidatePreloadGeneration();
        check(!engine.commitPreloadedBatch(std::move(staleBatch)) &&
                  !engine.isStagedBuildFailed("S:2:0"),
              "PreloadTx: discarded preload batch failures do not poison foreground staging");
    }

    // 6. Monotonic generation invalidation returns new generation > prior generation
    {
        const auto gen1 = engine.beginPreloadGeneration();
        const auto gen2 = engine.invalidatePreloadGeneration();
        const auto gen3 = engine.beginPreloadGeneration();
        check(gen1 > 0 && gen2 > gen1 && gen3 > gen2,
              "PreloadTx: begin/invalidate preload generations strictly increase");
        FanfareEngine::PreloadBatch oldBatch;
        oldBatch.generation = gen1;
        check(!engine.commitPreloadedBatch(std::move(oldBatch)),
              "PreloadTx: superseded generation cannot commit after invalidation");
    }
}

template <typename CheckFn>
void runGrand73AndCCPassthroughHotfixTests(CheckFn&& check) {
    // G2: Grand 73 persistence across getChainSize() and RigSerializer typed song + strip codecs
    {
        auto slotPtr = std::make_unique<RackSlot>("Grand73HotfixTest");
        auto& slot = *slotPtr;
        slot.setChainSlotGrand73(3, true);
        check(slot.getChainSize() == 4,
              "G2: Grand 73 only in slot 4 reports getChainSize() == 4");

        auto* stateObj = new juce::DynamicObject();
        stateObj->setProperty("body", "concert");
        stateObj->setProperty("volume", 0.82);
        const juce::var g73State(stateObj);

        Fanfare::Song song;
        song.name = "Grand73RoundTrip";
        Fanfare::SongSlot ss;
        ss.name = "Piano";
        ss.chain.resize(4);
        ss.chain[3].isGrand73 = true;
        ss.chain[3].grand73State = g73State;
        ss.chain[3].name = "Grand 73";
        song.slots.push_back(ss);

        const juce::String songJson = Fanfare::RigSerializer::serializeSong(song);
        Fanfare::Song parsedSong;
        const bool songOk = Fanfare::RigSerializer::varToSong(juce::JSON::parse(songJson), parsedSong) &&
                            !parsedSong.slots.empty() &&
                            parsedSong.slots[0].chain.size() == 4 &&
                            parsedSong.slots[0].chain[3].isGrand73 &&
                            parsedSong.slots[0].chain[3].grand73State.isObject() &&
                            parsedSong.slots[0].chain[3].grand73State
                                .getProperty("body", "").toString() == "concert";
        check(songOk, "G2: typed Song round-trip preserves Grand 73 in slot 4");

        const juce::String stripJson = Fanfare::RigSerializer::serializeStrip(ss);
        const juce::var stripVar = juce::JSON::parse(stripJson);
        Fanfare::SongSlot parsedStrip;
        const bool stripOk = Fanfare::RigSerializer::parseStripVar(stripVar, parsedStrip) &&
                             parsedStrip.chain.size() == 4 &&
                             parsedStrip.chain[3].isGrand73 &&
                             parsedStrip.chain[3].grand73State.isObject() &&
                             parsedStrip.chain[3].grand73State
                                 .getProperty("body", "").toString() == "concert";
        check(stripOk, "G2: .orstrip round-trip preserves Grand 73 in slot 4");

        // Legacy fixture without isGrand73/grand73State still defaults cleanly
        Fanfare::Song legacy;
        check(Fanfare::RigSerializer::varToSong(
                  juce::JSON::parse(R"({"version":2,"channels":[{"name":"Old","chain":[{"name":"Synth","isSynth":true}]}]})"),
                  legacy) &&
                  legacy.slots.size() == 1 &&
                  legacy.slots[0].chain.size() == 1 &&
                  !legacy.slots[0].chain[0].isGrand73,
              "G2: legacy song without Grand 73 fields deserializes cleanly");
    }

    // G1: Lock-free atomic CC passthrough remap table
    {
        auto slotPtr = std::make_unique<RackSlot>("CCPassthroughHotfixTest");
        auto& slot = *slotPtr;
        slot.addCCPassthrough(11, 74);
        auto map = slot.getCCPassthroughMap();
        check(map.size() == 1 && map.at(11) == 74 && slot.isCCAllowed(11),
              "G1: addCCPassthrough records remap and auto-allows incoming CC");

        juce::MidiBuffer buf;
        buf.addEvent(juce::MidiMessage::controllerEvent(1, 11, 100), 0);
        slot.applyCCPassthrough(buf);
        bool saw74 = false;
        for (const auto meta : buf) {
            const auto m = meta.getMessage();
            if (m.isController() && m.getControllerNumber() == 74 && m.getControllerValue() == 100)
                saw74 = true;
        }
        check(saw74, "G1: applyCCPassthrough remaps CC11 -> CC74");

        // Concurrent mutation vs applyCCMappings + applyCCPassthrough stress (no cross-lock UB)
        slot.mapCCToParameter(11, 0, "test_param", 0, 0.0f, 1.0f, false, false);
        std::atomic<bool> stop{false};
        std::thread writer([&] {
            for (int i = 0; i < 2000; ++i) {
                if ((i & 3) == 0)
                    slot.clearAllCCPassthroughs();
                else if ((i & 1) == 0)
                    slot.addCCPassthrough(11, 70 + (i % 10));
                else
                    slot.removeCCPassthrough(11);
            }
            stop.store(true, std::memory_order_release);
        });
        int blocks = 0;
        while (!stop.load(std::memory_order_acquire)) {
            juce::MidiBuffer stress;
            stress.addEvent(juce::MidiMessage::controllerEvent(1, 11, 64), 0);
            bool consumed[128] = {};
            slot.applyCCMappings(stress, consumed);
            slot.applyCCPassthrough(stress);
            ++blocks;
        }
        writer.join();
        check(blocks > 0, "G1: concurrent CC passthrough mutation and audio reads complete cleanly");

        slot.clearAllCCPassthroughs();
        check(slot.getCCPassthroughMap().empty(),
              "G1: clearAllCCPassthroughs clears all entries");
    }
}

template <typename CheckFn>
void runDefectRegressionTests(CheckFn&& check) {
    // MasterOutputLimiter: brickwall ceiling, NaN safety, stereo linking, unity passthrough
    {
        Fanfare::MasterOutputLimiter lim;
        lim.prepare(48000.0, {-0.3f, 1.2f, 50.0f, 64});
        const float ceiling = lim.getCeilingLinear();

        // Quiet signal passes through with 0 dB gain reduction
        std::vector<float> qL(256, 0.1f), qR(256, -0.1f);
        const auto qPeaks = lim.processStereo(qL.data(), qR.data(), 256);
        check(std::abs(qPeaks.peakL - 0.1f) < 1e-4f &&
                  std::abs(qPeaks.peakR - 0.1f) < 1e-4f &&
                  std::abs(lim.getGainReductionDb()) < 1e-3f,
              "MasterOutputLimiter: quiet signal passes at unity with zero GR");

        // Hot +12 dBFS signal is capped at ceiling and reports negative gain reduction
        std::vector<float> hL(512), hR(512);
        for (int i = 0; i < 512; ++i) {
            hL[(size_t)i] = 4.0f * std::sin((float)i * 0.1f);
            hR[(size_t)i] = 0.5f * std::sin((float)i * 0.1f);
        }
        const auto hPeaks = lim.processStereo(hL.data(), hR.data(), 512);
        check(hPeaks.peakL <= ceiling + 1e-5f && hPeaks.peakR <= ceiling + 1e-5f &&
                  lim.getGainReductionDb() < -6.0f,
              "MasterOutputLimiter: hot signal is strictly capped below ceiling with GR telemetry");

        // NaN injection mutes 64 samples without poisoning limiter envelope
        lim.reset();
        std::vector<float> nL(256, 0.25f), nR(256, 0.25f);
        nL[0] = std::numeric_limits<float>::quiet_NaN();
        const auto nPeaks = lim.processStereo(nL.data(), nR.data(), 256);
        bool allFinite = true;
        for (float v : nL)
            if (!std::isfinite(v)) allFinite = false;
        check(allFinite && nL[0] == 0.0f && nL[32] == 0.0f && nL[128] > 0.2f && nPeaks.peakL > 0.2f,
              "MasterOutputLimiter: NaN triggers mute hold and recovers cleanly without poisoning envelope");
    }

    // PluginQuarantine: dead-man's-pedal round-trip + crash recovery + engine quarantine enforcement
    {
        const juce::File tempDir = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                       .getChildFile("fanfare_selftest_quarantine_" + juce::Uuid().toString());
        tempDir.createDirectory();
        auto& q = Fanfare::PluginQuarantine::getInstance();
        q.setStorageDirectoryForTesting(tempDir);

        // Clean scoped load writes and then deletes the pedal file
        {
            Fanfare::PluginQuarantine::ScopedLoadPedal pedal("C:/Fake/Healthy.vst3", "Healthy");
            check(q.getPedalFile().existsAsFile(),
                  "PluginQuarantine: ScopedLoadPedal writes pedal file while load is active");
        }
        check(!q.getPedalFile().existsAsFile(),
              "PluginQuarantine: ScopedLoadPedal deletes pedal file after clean load");

        // Simulated crash leaves pedal on disk; next startup recovers and clears it
        q.beginLoad("C:/Fake/Crasher.vst3", "Crasher");
        check(q.getPedalFile().existsAsFile(),
              "PluginQuarantine: simulated crash leaves pedal file on disk");
        const auto recovered = q.consumeCrashedLoadPedals();
        check(recovered.size() == 1 &&
                  recovered[0].path == "C:/Fake/Crasher.vst3" &&
                  recovered[0].name == "Crasher" &&
                  !q.getPedalFile().existsAsFile(),
              "PluginQuarantine: consumeCrashedLoadPedals recovers crashed plugin and cleans up pedal");

        q.clearTestingDirectory();
        tempDir.deleteRecursively();
    }

    // OutOfProcessPluginScanner: XML round-trip + live worker IPC (ok, crash, timeout)
    {
        const juce::File tempDir = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                       .getChildFile("fanfare_selftest_oop_" + juce::Uuid().toString());
        tempDir.createDirectory();

        juce::OwnedArray<juce::PluginDescription> srcDescs;
        auto* d = new juce::PluginDescription();
        d->name = "TestSynth";
        d->pluginFormatName = "VST3";
        d->manufacturerName = "FanfareTest";
        d->fileOrIdentifier = "C:/Fake/TestSynth.vst3";
        d->uniqueId = 0x12345678;
        d->isInstrument = true;
        srcDescs.add(d);

        const juce::File xmlFile = tempDir.getChildFile("descs.xml");
        std::vector<juce::PluginDescription> loadedDescs;
        check(Fanfare::OutOfProcessPluginScanner::writeDescriptionsXml(xmlFile, srcDescs) &&
                  Fanfare::OutOfProcessPluginScanner::readDescriptionsXml(xmlFile, loadedDescs) &&
                  loadedDescs.size() == 1 &&
                  loadedDescs[0].name == "TestSynth" &&
                  loadedDescs[0].uniqueId == 0x12345678,
              "OutOfProcessPluginScanner: PluginDescription XML round-trips cleanly");

        const juce::File selfExe = juce::File::getSpecialLocation(juce::File::currentExecutableFile);
        const auto okScan = Fanfare::OutOfProcessPluginScanner::scanIdentifier(
            "VST3", tempDir.getChildFile("nonexistent.vst3").getFullPathName(), 5000, nullptr, selfExe);
        check(okScan.outcome == Fanfare::OutOfProcessPluginScanner::Outcome::Ok &&
                  okScan.descriptions.empty(),
              "OutOfProcessPluginScanner: child worker IPC completes cleanly for missing plugin");

        // Simulated worker crash (non-zero exit code)
        const juce::File crashReq = tempDir.getChildFile("crash_req.json");
        crashReq.replaceWithText(R"({"format":"VST3","identifier":"x","outputFile":"x","testCrash":true})");
        juce::ChildProcess crashChild;
        bool crashStarted = crashChild.start(juce::StringArray{
            selfExe.getFullPathName(), Fanfare::OutOfProcessPluginScanner::kWorkerFlag,
            crashReq.getFullPathName()});
        crashChild.waitForProcessToFinish(5000);
        check(crashStarted && crashChild.getExitCode() == 139,
              "OutOfProcessPluginScanner: simulated worker crash exits non-zero without affecting parent");

        // Simulated worker hang killed by timeout
        const juce::File hangReq = tempDir.getChildFile("hang_req.json");
        hangReq.replaceWithText(R"({"format":"VST3","identifier":"x","outputFile":"x","testSleepMs":6000})");
        juce::ChildProcess hangChild;
        bool hangStarted = hangChild.start(juce::StringArray{
            selfExe.getFullPathName(), Fanfare::OutOfProcessPluginScanner::kWorkerFlag,
            hangReq.getFullPathName()});
        bool finishedEarly = hangChild.waitForProcessToFinish(350);
        if (!finishedEarly)
            hangChild.kill();
        check(hangStarted && !finishedEarly,
              "OutOfProcessPluginScanner: hung worker is detected and terminated cleanly");

        tempDir.deleteRecursively();
    }

    {
        auto& list = Fanfare::SetlistManager::getInstance();
        auto temp = juce::File::getSpecialLocation(juce::File::tempDirectory)
                        .getNonexistentChildFile("fanfare-setlist", "");
        temp.createDirectory();
        const auto first = temp.getChildFile("First.json");
        const auto second = temp.getChildFile("Second.json");
        const auto missing = temp.getChildFile("Missing.json");
        first.replaceWithText("{}");
        second.replaceWithText("{}");
        list.importAssignments({first.getFullPathName(), "", missing.getFullPathName(),
                                first.getFullPathName(), second.getFullPathName()});
        const auto entries = list.getEntries();
        check(entries.size() == 4 && entries[0].id != entries[2].id
                  && list.getStepIndex(1) == 0,
              "Setlist imports assigned entries and distinguishes repeated songs");
        list.setActiveEntry(entries[0].id);
        check(list.getStepIndex(1) == 1 && list.getNextPreloadTarget() == missing,
              "Next and preload resolve the same missing song without silently skipping it");
        list.moveSetupUp(2);
        list.setActiveEntry(entries[2].id);
        check(list.getActiveIndex() == 1 && list.getNextPreloadTarget() == missing,
              "Setlist keeps the selected occurrence through a reorder");
        list.setActiveEntry(entries[3].id);
        check(list.getStepIndex(1) == -1 && list.getNextPreloadTarget() == juce::File{},
              "Next and preload stop at the end of the setlist");
        list.removeSetup(3);
        check(list.getActiveIndex() == -1 && list.getStepIndex(1) == -1,
              "Removing the last playing entry does not jump back to the first");
        list.setActiveEntry(entries[2].id);
        const auto saved = temp.getChildFile("Set.orsetlist");
        check(list.saveSetlist(saved), "Shared setlist saves successfully");
        const auto session = list.sessionState();
        list.clearSetlist();
        check(list.loadSetlist(saved) && list.getActiveIndex() == -1
                  && list.getSetupsSnapshot() == juce::Array<juce::File>{first, first, missing},
              "Setlist saves order separately from live position");
        check(list.restoreSession(session) && list.getActiveIndex() == 1
                  && list.getCurrentSetlistFile() == saved,
              "Reopening a live session restores the setlist and repeated occurrence");
        const auto moved = temp.getChildFile("Moved.json");
        check(first.moveFileTo(moved), "Setlist relocation fixture moves the original song");
        list.songMoved(first, moved);
        check(list.getSetupsSnapshot() == juce::Array<juce::File>{moved, moved, missing}
                  && list.loadSetlist(saved)
                  && list.getSetupsSnapshot() == juce::Array<juce::File>{moved, moved, missing},
              "An in-app song move updates duplicate entries and previously saved setlists");
        const auto map = temp.getChildFile("Old.orset");
        auto* oldMap = new juce::DynamicObject();
        oldMap->setProperty("setup_1", first.getFullPathName());
        oldMap->setProperty("setup_3", second.getFullPathName());
        map.replaceWithText(juce::JSON::toString(juce::var(oldMap)));
        check(list.loadSetlist(map) && list.getCurrentSetlistFile() == juce::File{}
                  && list.getSetupsSnapshot() == juce::Array<juce::File>{moved, second},
              "Legacy queue maps can be imported as ordered, unsaved setlists");
        list.clearSetlist();
        temp.deleteRecursively();
    }

    {
        FanfareEngine eng;
        eng.setSongClickBpm(93.0);
        eng.getClickTrack().setBeatsPerBar(6);
        eng.getClickTrack().setMode(Fanfare::IemClickTrack::CountIn2Bars);
        eng.setMasterBpm(145.0); // Simulate the live BPM received from MIDI clock.
        const auto saved = eng.exportRigToJson();
        const auto typed = eng.getSongRepresentation();
        const auto savedClick = Fanfare::RigSerializer::readSongClickSettings(juce::JSON::parse(saved));
        check(savedClick.bpm == 93.0 && savedClick.beatsPerBar == 6 &&
                  typed.click.bpm == 93.0 && typed.click.beatsPerBar == 6
                  && savedClick.mode == Fanfare::IemClickTrack::CountIn2Bars,
              "Song click: saves the chosen BPM and signature instead of the live MIDI clock BPM");

        Fanfare::Song roundTripped;
        check(Fanfare::RigSerializer::varToSong(Fanfare::RigSerializer::songToVar(typed), roundTripped) &&
                  roundTripped.click.bpm == 93.0 && roundTripped.click.beatsPerBar == 6
                  && roundTripped.click.mode == Fanfare::IemClickTrack::CountIn2Bars,
              "Song click: typed serialization round-trips tempo and signature");

        eng.setSongClickBpm(112.0);
        eng.getClickTrack().setBeatsPerBar(3);
        eng.getClickTrack().setEnabled(true);
        eng.importRigFromJson(saved);
        check(eng.getSongClickBpm() == 93.0 && eng.getMasterBpm() == 93.0 &&
                  eng.getClickTrack().getBpm() == 93.0f && eng.getClickTrack().getBeatsPerBar() == 6 &&
                  eng.getClickTrack().getMode() == Fanfare::IemClickTrack::CountIn2Bars &&
                  !eng.getClickTrack().isEnabled(),
              "Song click: restores tempo, meter and count-in and starts stopped");
        eng.importRigFromJson(R"({"version":2,"channels":[]})");
        eng.importRigFromJson(R"({"version":2,"clickBpm":"bad","clickBeatsPerBar":0,"channels":[]})");
        check(eng.getSongClickBpm() == 120.0 && eng.getClickTrack().getBeatsPerBar() == 4
                  && eng.getClickTrack().getMode() == Fanfare::IemClickTrack::Continuous,
              "Song click: older songs use stable defaults for missing or invalid settings");

        eng.setMidiClockInEnabled(true);
        eng.setMasterBpm(107.0);
        eng.importRigFromJson(saved);
        check(eng.getSongClickBpm() == 93.0 && eng.getMasterBpm() == 107.0
                  && eng.getClickTrack().getBpm() == 107.0f,
              "Song click: loading a song keeps external MIDI clock in charge of live tempo");
    }

    {
        FanfareEngine eng;
        eng.getClickTrack().setBeatsPerBar(1);
        const auto click = Fanfare::RigSerializer::readSongClickSettings(
            juce::JSON::parse(eng.exportRigToJson()));
        check(click.beatsPerBar == 1, "Song click: 1/1 survives a song round trip");

        Fanfare::IemClickTrack unaccented, accented;
        unaccented.setBeatsPerBar(1);
        for (auto* track : {&unaccented, &accented}) {
            track->prepare(48000.0);
            track->setBpm(120.0f);
            track->setEnabled(true);
        }
        juce::AudioBuffer<float> plain(1, 25024), normal(1, 1024);
        plain.clear();
        normal.clear();
        unaccented.processIntoIem(plain, plain.getNumSamples());
        accented.processIntoIem(normal, normal.getNumSamples());
        const auto* p = plain.getReadPointer(0);
        const auto* n = normal.getReadPointer(0);
        check(std::equal(p, p + 1024, p + 24000) && !std::equal(p, p + 1024, n),
              "1/1 renders equal ticks with the unaccented click sound");
    }

    // Defect 1: compMakeupDb & compPreset persist through rig, scene, strip, and RigSerializer
    {
        FanfareEngine eng;
        auto* s0 = eng.getSlot(0);
        s0->getStrip().compEnabled.store(true);
        s0->getStrip().compAmount.store(0.65f);
        s0->getStrip().compMakeupDb.store(7.5f);
        s0->getStrip().compPreset.store(3);

        const auto exportedJson = eng.exportRigToJson();

        // Overwrite with distinct values, then re-import exported JSON
        s0->getStrip().compEnabled.store(false);
        s0->getStrip().compAmount.store(0.0f);
        s0->getStrip().compMakeupDb.store(-5.0f);
        s0->getStrip().compPreset.store(0);
        eng.importRigFromJson(exportedJson);
        check(s0->getStrip().compEnabled.load() &&
              std::abs(s0->getStrip().compAmount.load() - 0.65f) < 1e-4f &&
              std::abs(s0->getStrip().compMakeupDb.load() - 7.5f) < 1e-4f &&
              s0->getStrip().compPreset.load() == 3,
              "D1: rig export/import preserves compMakeupDb and compPreset");

        // Scene snapshot/recall round-trip
        eng.saveCurrentStateToScene(0);
        s0->getStrip().compMakeupDb.store(-3.0f);
        s0->getStrip().compPreset.store(1);
        eng.loadScene(0);
        check(std::abs(s0->getStrip().compMakeupDb.load() - 7.5f) < 1e-4f &&
              s0->getStrip().compPreset.load() == 3,
              "D1: scene save/load restores compMakeupDb and compPreset");

        // Strip file round-trip
        const auto exportedSlot = eng.exportSlot(0);
        const auto stripJson = Fanfare::RigSerializer::serializeStrip(exportedSlot);
        const auto tempStrip = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                   .getChildFile("fanfare_selftest_defect1_strip.json");
        tempStrip.deleteFile();
        tempStrip.replaceWithText(stripJson);
        Fanfare::SongSlot loadedSlot;
        const bool readStripOk = Fanfare::RigSerializer::readStripFromFile(tempStrip, loadedSlot);
        tempStrip.deleteFile();
        eng.importSlot(1, loadedSlot);
        check(readStripOk &&
              std::abs(eng.getSlot(1)->getStrip().compMakeupDb.load() - 7.5f) < 1e-4f &&
              eng.getSlot(1)->getStrip().compPreset.load() == 3,
              "D1: strip serialize/read/import preserves compMakeupDb and compPreset");

        // RigSerializer Song model round-trip and legacy default fallback
        Fanfare::Song parsedSong;
        const bool varOk = Fanfare::RigSerializer::varToSong(juce::JSON::parse(exportedJson), parsedSong);
        Fanfare::Song reparsedSong;
        const bool serOk = varOk && Fanfare::RigSerializer::varToSong(
            juce::JSON::parse(Fanfare::RigSerializer::serializeSong(parsedSong)), reparsedSong);
        check(serOk && !reparsedSong.slots.empty() &&
              std::abs(reparsedSong.slots[0].strip.compMakeupDb - 7.5f) < 1e-4f &&
              reparsedSong.slots[0].strip.compPreset == 3,
              "D1: RigSerializer preserves compMakeupDb and compPreset");

        auto legacyVar = juce::JSON::parse(exportedJson);
        if (auto* chans = legacyVar.getProperty("channels", juce::var()).getArray()) {
            if (!chans->isEmpty()) {
                if (auto* stripObj = chans->getReference(0).getProperty("strip", juce::var()).getDynamicObject()) {
                    stripObj->removeProperty("compMakeupDb");
                    stripObj->removeProperty("compPreset");
                }
            }
        }
        if (auto* scs = legacyVar.getProperty("scenes", juce::var()).getArray()) {
            if (!scs->isEmpty()) {
                if (auto* sts = scs->getReference(0).getProperty("states", juce::var()).getArray()) {
                    if (!sts->isEmpty()) {
                        if (auto* stObj = sts->getReference(0).getDynamicObject()) {
                            stObj->removeProperty("compMakeupDb");
                            stObj->removeProperty("compPreset");
                        }
                    }
                }
            }
        }
        Fanfare::Song legacySong;
        const bool legacyOk = Fanfare::RigSerializer::varToSong(legacyVar, legacySong);
        check(legacyOk && !legacySong.slots.empty() &&
              std::abs(legacySong.slots[0].strip.compMakeupDb - 0.0f) < 1e-4f &&
              legacySong.slots[0].strip.compPreset == 0 &&
              !legacySong.scenes.empty() && !legacySong.scenes[0].slotStates.empty() &&
              std::abs(legacySong.scenes[0].slotStates[0].strip.compMakeupDb - 0.0f) < 1e-4f &&
              legacySong.scenes[0].slotStates[0].strip.compPreset == 0,
              "D1: missing compMakeupDb/compPreset default safely to 0");
    }

    // Defect 2: per-layer MIDI channel persists across rig, clear/reload, and strip files
    {
        FanfareEngine eng;
        auto* s0 = eng.getSlot(0);
        s0->setChainSlotSynth(0, true);
        s0->getChainSlotSettings(0).midiChannel.store(7);
        s0->setChainSlotFm(1, true);
        s0->getChainSlotSettings(1).midiChannel.store(12);

        const auto rigJson = eng.exportRigToJson();
        s0->getChainSlotSettings(0).midiChannel.store(0);
        s0->getChainSlotSettings(1).midiChannel.store(0);
        eng.clearAllRacks();
        eng.importRigFromJson(rigJson);
        check(s0->getChainSlotSettings(0).midiChannel.load() == 7 &&
              s0->getChainSlotSettings(1).midiChannel.load() == 12,
              "D2: rig export/clear/import preserves per-layer midiChannel");

        const auto slotModel = eng.exportSlot(0);
        const auto stripJson = Fanfare::RigSerializer::serializeStrip(slotModel);
        const auto tempStrip = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                   .getChildFile("fanfare_selftest_defect2_strip.json");
        tempStrip.deleteFile();
        tempStrip.replaceWithText(stripJson);
        Fanfare::SongSlot loadedStrip;
        const bool readOk = Fanfare::RigSerializer::readStripFromFile(tempStrip, loadedStrip);
        tempStrip.deleteFile();
        eng.importSlot(2, loadedStrip);
        check(readOk &&
              eng.getSlot(2)->getChainSlotSettings(0).midiChannel.load() == 7 &&
              eng.getSlot(2)->getChainSlotSettings(1).midiChannel.load() == 12,
              "D2: strip serialize/read/import preserves per-layer midiChannel");

        auto noChVar = juce::JSON::parse(rigJson);
        if (auto* chans = noChVar.getProperty("channels", juce::var()).getArray()) {
            if (!chans->isEmpty()) {
                if (auto* chArr = chans->getReference(0).getProperty("chain", juce::var()).getArray()) {
                    for (int p = 0; p < chArr->size(); ++p) {
                        if (auto* po = chArr->getReference(p).getDynamicObject())
                            po->removeProperty("midiChannel");
                    }
                }
            }
        }
        eng.applyRig(noChVar);
        check(s0->getChainSlotSettings(0).midiChannel.load() == 0 &&
              s0->getChainSlotSettings(1).midiChannel.load() == 0,
              "D2: loading JSON without layer midiChannel resets layer channel to 0 (Strip)");
    }

    // Defect 3: arpeggiator defaults agree across live processor, scene SlotState, and SongSlot::ArpParams
    {
        SimpleArpeggiator arp;
        SlotState st;
        Fanfare::SongSlot::ArpParams ap;
        check(std::abs(arp.bpm.load() - FanfareConstants::kDefaultArpBpm) < 1e-4f &&
              arp.octavesUp.load() == FanfareConstants::kDefaultArpOctavesUp &&
              arp.octavesDown.load() == FanfareConstants::kDefaultArpOctavesDown &&
              std::abs(arp.gate.load() - FanfareConstants::kDefaultArpGate) < 1e-4f &&
              arp.patternIdx.load() == FanfareConstants::kDefaultArpPatternIdx &&
              std::abs(st.arp.bpm - FanfareConstants::kDefaultArpBpm) < 1e-4f &&
              st.arp.octavesUp == FanfareConstants::kDefaultArpOctavesUp &&
              st.arp.octavesDown == FanfareConstants::kDefaultArpOctavesDown &&
              std::abs(st.arp.gate - FanfareConstants::kDefaultArpGate) < 1e-4f &&
              st.arp.patternIdx == FanfareConstants::kDefaultArpPatternIdx &&
              std::abs(ap.bpm - FanfareConstants::kDefaultArpBpm) < 1e-4f &&
              ap.octavesUp == FanfareConstants::kDefaultArpOctavesUp &&
              ap.octavesDown == FanfareConstants::kDefaultArpOctavesDown &&
              std::abs(ap.gate - FanfareConstants::kDefaultArpGate) < 1e-4f &&
              ap.patternIdx == FanfareConstants::kDefaultArpPatternIdx,
              "D3: arpeggiator defaults match FanfareConstants::kDefaultArp* everywhere");
    }

    {
        using Action = SetupMidiTriggers::BackingAction;
        const auto playKey = SetupMidiTriggers::backingTriggerKey(1, Action::playPause);
        const auto stopKey = SetupMidiTriggers::backingTriggerKey(1, Action::fadeStop);
        const auto play = SetupMidiTriggers::parseBackingTrigger(playKey);
        const auto stop = SetupMidiTriggers::parseBackingTrigger(stopKey);
        check(play && stop && play->slotIndex == 1 && stop->slotIndex == 1 &&
                  play->action == Action::playPause && stop->action == Action::fadeStop &&
                  !SetupMidiTriggers::parseBackingTrigger(playKey + ".json"),
              "Backing Track MIDI: Strip 1 supports independent Play/Pause and Fade Stop bindings");
        check(!SetupMidiTriggers::parseBackingTrigger(
                  SetupMidiTriggers::backingTriggerKey(0, Action::playPause)),
              "Backing Track MIDI: the Monitor In slot is excluded");
    }

    // Defect 4: MP3 ListenerList supports auto-unbypass and external listeners simultaneously
    {
        struct CountingMp3Listener : Mp3PlayerProcessor::Listener {
            int playStartedCount = 0;
            void mp3PlayStarted() override { ++playStartedCount; }
        };

        const auto tempWav = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                 .getChildFile("fanfare_selftest_mp3_listener.wav");
        tempWav.deleteFile();
        bool wavWritten = false;
        {
            juce::WavAudioFormat wavFormat;
            std::unique_ptr<juce::FileOutputStream> fos(tempWav.createOutputStream());
            if (fos && fos->openedOk()) {
                std::unique_ptr<juce::AudioFormatWriter> writer(
                    wavFormat.createWriterFor(fos.get(), 44100.0, 2, 16, {}, 0));
                if (writer) {
                    fos.release();
                    juce::AudioBuffer<float> silence(2, 4410);
                    silence.clear();
                    wavWritten = writer->writeFromAudioSampleBuffer(silence, 0, silence.getNumSamples());
                }
            }
        }

        auto mp3Slot = std::make_unique<RackSlot>("TestMp3");
        mp3Slot->setBypass(true);
        mp3Slot->getMp3Player().prepare(44100.0, 512);
        CountingMp3Listener listener;
        mp3Slot->getMp3Player().addListener(&listener);

        const bool loaded = wavWritten && mp3Slot->getMp3Player().loadFileToDeck(0, tempWav, false);
        mp3Slot->getMp3Player().play();

        check(loaded && !mp3Slot->isBypassed() && listener.playStartedCount >= 1,
              "D4: MP3 play notifies both RackSlot auto-unbypass and external listener");

        mp3Slot->getMp3Player().stop();
        mp3Slot->getMp3Player().removeListener(&listener);
        tempWav.deleteFile();
    }

    // SlotPatchRemain: per-strip scene Patch Remain bookkeeping
    {
        using PatchRemain = Fanfare::SlotPatchRemain;
        constexpr double sr = 48000.0;
        constexpr int block = 256;

        // A note is released at the pitch it was opened at, even if the scene
        // changed the strip's transpose while it was held.
        {
            PatchRemain pr;
            pr.recordActiveNote(60, 60);
            check(pr.hasActiveNotes(), "PatchRemain: a sent note is tracked");
            pr.recordActiveNote(60, 60); // retrigger must not double-count
            check(pr.activeNoteCount() == 1,
                  "PatchRemain: retriggering the same raw note is not double-counted");
            int sent = -1;
            check(!pr.consumeActiveNote(61, sent),
                  "PatchRemain: a note the strip never opened is not released");
            check(pr.consumeActiveNote(60, sent) && sent == 60,
                  "PatchRemain: Note-Off returns the pitch the note was opened at");
            check(!pr.hasActiveNotes(),
                  "PatchRemain: releasing a note clears the active count");
            check(!pr.consumeActiveNote(60, sent),
                  "PatchRemain: a second release of the same note is ignored");

            PatchRemain up;
            up.recordActiveNote(64, 76); // opened with transpose +12
            check(up.consumeActiveNote(64, sent) && sent == 76,
                  "PatchRemain: a transposed note is released at its sent pitch");
        }

        // A drain keeps running while keys or the pedal are down, then ends
        // after a short run of silent blocks once everything is released.
        {
            PatchRemain pr;
            pr.recordActiveNote(60, 60);
            pr.startDrain();
            bool finished = false;
            for (int b = 0; b < 100; ++b)
                finished = pr.updateDrainAfterBlock(0.0f, block, sr);
            check(pr.isDraining() && !finished,
                  "PatchRemain: a drain runs on while a note is held, even in silence");

            int sent = -1;
            pr.consumeActiveNote(60, sent);
            int silentBlocks = 0;
            while (pr.isDraining() && silentBlocks < 1000) {
                ++silentBlocks;
                pr.updateDrainAfterBlock(0.0f, block, sr);
            }
            check(silentBlocks == PatchRemain::kSilenceHoldBlocks,
                  "PatchRemain: the drain ends after the silence hold once released");
        }

        {
            PatchRemain pr;
            pr.startDrain();
            pr.setSustain(true);
            for (int b = 0; b < 100; ++b)
                pr.updateDrainAfterBlock(0.0f, block, sr);
            check(pr.isDraining(),
                  "PatchRemain: CC64 sustain keeps a drain open in silence");
            pr.setSustain(false);
            for (int b = 0; b < PatchRemain::kSilenceHoldBlocks; ++b)
                pr.updateDrainAfterBlock(0.0f, block, sr);
            check(!pr.isDraining(),
                  "PatchRemain: releasing the pedal lets the drain finish");
        }

        // A decaying tail above the silence floor keeps the strip alive.
        {
            PatchRemain pr;
            pr.startDrain();
            for (int b = 0; b < 40; ++b)
                pr.updateDrainAfterBlock(0.25f, block, sr);
            check(pr.isDraining(),
                  "PatchRemain: an audible tail keeps the drain alive");
        }

        // Neither a drone nor a stuck note can render forever.
        {
            PatchRemain pr;
            pr.startDrain();
            int relBlocks = 0;
            while (pr.isDraining() && relBlocks < 100000) {
                ++relBlocks;
                pr.updateDrainAfterBlock(0.5f, block, sr);
            }
            const int wantBlocks =
                (int)(PatchRemain::kMaxDrainSeconds * sr) / block;
            check(!pr.isDraining() && relBlocks == wantBlocks,
                  "PatchRemain: a drone that never decays is cut by the drain cap");

            PatchRemain held;
            held.recordActiveNote(60, 60);
            held.startDrain();
            int heldBlocks = 0;
            while (held.isDraining() && heldBlocks < 100000) {
                ++heldBlocks;
                held.updateDrainAfterBlock(0.5f, block, sr);
            }
            const int wantHeldBlocks =
                (int)(PatchRemain::kMaxHeldDrainSeconds * sr) / block;
            check(!held.isDraining() && heldBlocks == wantHeldBlocks,
                  "PatchRemain: a note held forever is bounded by the hard drain cap");
        }

        // cancelDrain ends a drain at once (manual MUTE / PANIC).
        {
            PatchRemain pr;
            pr.recordActiveNote(60, 60);
            pr.startDrain();
            pr.cancelDrain();
            check(!pr.isDraining(),
                  "PatchRemain: cancelDrain stops a drain immediately");
            pr.clearAll();
            check(!pr.hasActiveNotes() && !pr.isSustainHeld(),
                  "PatchRemain: clearAll forgets notes and the pedal");
        }
    }
}

// Scene Patch Remain, driven through the real processAudio.
//
// Strip 0 hosts the built-in synth. Three scenes are saved from the live rack:
// 0 keeps the strip live, 1 mutes it, 2 transposes it up an octave. Recalling a
// scene must never cut a held note: a muted strip rings out and drains, and a
// transpose change no longer panics the whole rack. Manual MUTE keeps its
// immediate-silence behaviour.
template <typename CheckFn>
void runPatchRemainTests(CheckFn&& check) {
    constexpr int kBlockSize = 512;
    constexpr double kSampleRate = 44100.0;

    FanfareEngine engine;
    engine.prepareToPlay(kBlockSize, kSampleRate);

    auto* s0 = engine.getSlot(0);
    s0->setChainSlotSynth(0, true);
    s0->getChainSlotSettings(0).enabled.store(true);
    s0->setBypass(false);
    s0->setFohEnabled(true);
    s0->setChannelLevel(0.8f);
    s0->setMidiChannelOverride(0);

    juce::AudioBuffer<float> inBuf(2, kBlockSize);
    inBuf.clear();
    juce::AudioBuffer<float> outBuf(4, kBlockSize);
    const float* inPtrs[2] = {inBuf.getReadPointer(0), inBuf.getReadPointer(1)};
    float* outPtrs[4] = {outBuf.getWritePointer(0), outBuf.getWritePointer(1),
                         outBuf.getWritePointer(2), outBuf.getWritePointer(3)};

    auto render = [&](juce::MidiBuffer& midi) {
        for (int ch = 0; ch < 4; ++ch)
            juce::FloatVectorOperations::clear(outPtrs[ch], kBlockSize);
        engine.processAudio(inPtrs, 2, outPtrs, 4, kBlockSize, midi);
        float peak = 0.0f;
        for (int ch = 0; ch < 4; ++ch) {
            for (int n = 0; n < kBlockSize; ++n)
                peak = juce::jmax(peak, std::abs(outPtrs[ch][n]));
        }
        return peak;
    };
    auto renderSilent = [&]() {
        juce::MidiBuffer empty;
        return render(empty);
    };

    // Baseline before any scene work: the strip has to make sound at all, so a
    // later silence means the scene transition did it, not the harness.
    juce::MidiBuffer baselineOn;
    baselineOn.addEvent(juce::MidiMessage::noteOn(1, 60, (juce::uint8)100), 0);
    render(baselineOn);
    float baselinePeak = 0.0f;
    for (int blk = 0; blk < 3; ++blk)
        baselinePeak = juce::jmax(baselinePeak, renderSilent());
    std::printf("  patch-remain baseline peak=%.6f slotPeak=%.6f active=%d\n",
                baselinePeak, s0->getLeftPeak(), (int)s0->hasActivePlugins());
    check(baselinePeak > 1e-4f,
          "PatchRemain: the strip plays a held note before any scene work");
    juce::MidiBuffer baselineOff;
    baselineOff.addEvent(juce::MidiMessage::noteOff(1, 60), 0);
    render(baselineOff);

    engine.saveCurrentStateToScene(0); // strip 0 live
    s0->setBypass(true);
    engine.saveCurrentStateToScene(1); // strip 0 muted
    s0->setBypass(false);
    s0->setTransposeOctaves(1); // +12 semitones
    engine.saveCurrentStateToScene(2); // strip 0 transposed
    s0->setTransposeOctaves(0);
    engine.loadScene(0);
    check(!s0->isBypassed() && !s0->isDraining(),
          "PatchRemain: the live scene leaves the strip playing, no drain");

    // Setting up the scenes toggled the strip's mute by hand, which queues an
    // un-bypass panic for the next block. A running audio callback always
    // flushes that before anybody plays; flush it here too, otherwise the panic
    // wipes out the very first note-on of this test.
    renderSilent();
    renderSilent();

    juce::MidiBuffer noteOn;
    noteOn.addEvent(juce::MidiMessage::noteOn(1, 60, (juce::uint8)100), 0);
    render(noteOn);
    float preSwitchPeak = 0.0f;
    for (int blk = 0; blk < 3; ++blk)
        preSwitchPeak = juce::jmax(preSwitchPeak, renderSilent());
    std::printf("  patch-remain held-note peak=%.6f slotPeak=%.6f\n", preSwitchPeak,
                s0->getLeftPeak());
    check(preSwitchPeak > 1e-4f,
          "PatchRemain: the held note is audible before the scene switch");

    // --- Scene mutes the strip while the note is held -----------------------
    engine.loadScene(1);
    check(s0->isBypassed() && s0->isDraining(),
          "PatchRemain: a scene muting a strip with held notes starts a drain");

    float ringingPeak = 0.0f;
    for (int blk = 0; blk < 4; ++blk)
        ringingPeak = juce::jmax(ringingPeak, renderSilent());
    std::printf("  patch-remain muted-strip ringing peak=%.6f\n", ringingPeak);
    check(ringingPeak > 1e-4f,
          "PatchRemain: the muted strip keeps ringing while the note is held");

    juce::MidiBuffer lateNoteOn;
    lateNoteOn.addEvent(juce::MidiMessage::noteOn(1, 64, (juce::uint8)100), 0);
    render(lateNoteOn);
    check(!s0->getPatchRemain().isNoteTracked(64),
          "PatchRemain: new notes are not opened on a muted strip");

    juce::MidiBuffer noteOff;
    noteOff.addEvent(juce::MidiMessage::noteOff(1, 60), 0);
    render(noteOff);
    check(!s0->getPatchRemain().hasActiveNotes(),
          "PatchRemain: the Note-Off still reaches the muted strip");

    int drainBlocks = 0;
    while (s0->isDraining() && drainBlocks < 2000) {
        ++drainBlocks;
        renderSilent();
    }
    check(!s0->isDraining(),
          "PatchRemain: the drain ends once the released tail has decayed");
    check(renderSilent() < 1e-6f,
          "PatchRemain: the drained strip is silent");

    // --- Scene changes transpose while the note is held --------------------
    engine.loadScene(0);
    check(!s0->isBypassed(), "PatchRemain: recalling the live scene un-mutes the strip");

    juce::MidiBuffer noteOn2;
    noteOn2.addEvent(juce::MidiMessage::noteOn(1, 60, (juce::uint8)100), 0);
    render(noteOn2);
    engine.loadScene(2);
    renderSilent();
    check(s0->getTransposeOctaves() == 1,
          "PatchRemain: the transposing scene applied its transpose");
    check(s0->getPatchRemain().isNoteTracked(60),
          "PatchRemain: a transpose change does not panic the held note away");

    juce::MidiBuffer noteOff2;
    noteOff2.addEvent(juce::MidiMessage::noteOff(1, 60), 0);
    render(noteOff2);
    check(!s0->getPatchRemain().hasActiveNotes(),
          "PatchRemain: the Note-Off releases the original pitch after a transpose change");

    // --- Manual MUTE keeps its immediate-silence behaviour ------------------
    engine.loadScene(0);
    juce::MidiBuffer noteOn3;
    noteOn3.addEvent(juce::MidiMessage::noteOn(1, 60, (juce::uint8)100), 0);
    render(noteOn3);
    renderSilent();
    s0->setBypass(true);
    check(!s0->isDraining() && !s0->isAudioActive(),
          "PatchRemain: manual MUTE cuts the strip without starting a drain");
    float mutePeak = 0.0f;
    for (int blk = 0; blk < 3; ++blk)
        mutePeak = juce::jmax(mutePeak, renderSilent());
    check(mutePeak < 1e-6f, "PatchRemain: manual MUTE silences the strip immediately");

    // --- Multi-device sustain OR-merging + Shared Sustain (CC64) ------------
    {
        Fanfare::SlotPatchRemain pr;
        check(pr.updateSustainForDevice(1u << 0, true) && pr.isSustainHeld(),
              "SharedSustain: Pedal A down latches sustain");
        check(pr.updateSustainForDevice(1u << 1, true) && pr.isSustainHeld(),
              "SharedSustain: Pedal B down while A held keeps sustain active");
        check(!pr.updateSustainForDevice(1u << 1, false) && pr.isSustainHeld(),
              "SharedSustain: lifting Pedal B suppresses CC64=0 while Pedal A is still held");
        check(pr.updateSustainForDevice(1u << 0, false) && !pr.isSustainHeld(),
              "SharedSustain: lifting Pedal A releases sustain once all pedals are up");
    }

    {
        // Strip 0 listens only to Device 1 (bit 1). Device 0 (bit 0) is another keyboard.
        s0->setBypass(false);
        s0->setMidiInputDeviceMask(1u << 1);
        s0->setSharedSustain(false);
        s0->getPatchRemain().clearAll();

        juce::MidiBuffer mergedEmpty;
        juce::MidiBuffer devBufs[2];
        devBufs[0].addEvent(juce::MidiMessage::noteOn(1, 62, (juce::uint8)100), 0);
        devBufs[0].addEvent(juce::MidiMessage::controllerEvent(1, 64, 127), 0);
        outBuf.clear();
        engine.processAudio(inPtrs, 2, outPtrs, 4, kBlockSize, mergedEmpty, devBufs, 2);
        check(!s0->getPatchRemain().isNoteTracked(62) && !s0->getPatchRemain().isSustainHeld(),
              "SharedSustain: when OFF, Device 0 notes and sustain stay isolated from Device 1 strip");

        // Turn Shared Sustain ON: Device 0's notes still stay isolated, but its CC64 sustains Strip 0.
        s0->setSharedSustain(true);
        outBuf.clear();
        engine.processAudio(inPtrs, 2, outPtrs, 4, kBlockSize, mergedEmpty, devBufs, 2);
        check(!s0->getPatchRemain().isNoteTracked(62) && s0->getPatchRemain().isSustainHeld(),
              "SharedSustain: when ON, Device 0 sustain reaches Device 1 strip without bleeding notes");

        // Serialization round-trip via exportRigToJson / importRigFromJson
        const auto savedJson = engine.exportRigToJson();
        s0->setSharedSustain(false);
        engine.importRigFromJson(savedJson);
        check(s0->isSharedSustainEnabled(),
              "SharedSustain: rig export/import round-trips sharedSustain per strip");

        s0->setSharedSustain(false);
        s0->setMidiInputDeviceMask(RackSlot::kAllMidiDevicesMask);
    }
}

template <typename CheckFn>
void runOfflineRenderTest(CheckFn&& check) {
    FanfareEngine engine;
    constexpr int kBlockSize = 512;
    constexpr double kSampleRate = 44100.0;
    engine.prepareToPlay(kBlockSize, kSampleRate);

    auto* s0 = engine.getSlot(0);
    s0->setChainSlotSynth(0, true);
    s0->getChainSlotSettings(0).enabled.store(true);
    s0->setBypass(false);
    s0->setFohEnabled(true);
    s0->setChannelLevel(0.8f);
    s0->setMidiChannelOverride(0);
    s0->getStrip().compEnabled.store(true);
    s0->getStrip().compAmount.store(0.5f);
    s0->getStrip().compMakeupDb.store(3.0f);
    s0->getStrip().compPreset.store(2);
    s0->getStrip().eqEnabled.store(true);

    juce::AudioBuffer<float> inBuf(2, kBlockSize);
    inBuf.clear();
    juce::AudioBuffer<float> outBuf(4, kBlockSize);
    const float* inPtrs[2] = {inBuf.getReadPointer(0), inBuf.getReadPointer(1)};
    float* outPtrs[4] = {
        outBuf.getWritePointer(0), outBuf.getWritePointer(1),
        outBuf.getWritePointer(2), outBuf.getWritePointer(3)
    };

    float maxPeak = 0.0f;
    bool allFinite = true;
    for (int blk = 0; blk < 10; ++blk) {
        juce::MidiBuffer midi;
        if (blk == 0)
            midi.addEvent(juce::MidiMessage::noteOn(1, 60, (juce::uint8)100), 0);
        if (blk == 6)
            midi.addEvent(juce::MidiMessage::noteOff(1, 60), 0);

        outBuf.clear();
        engine.processAudio(inPtrs, 2, outPtrs, 4, kBlockSize, midi);

        for (int ch = 0; ch < outBuf.getNumChannels(); ++ch) {
            const float* rp = outBuf.getReadPointer(ch);
            for (int n = 0; n < kBlockSize; ++n) {
                const float v = rp[n];
                if (!std::isfinite(v))
                    allFinite = false;
                else
                    maxPeak = juce::jmax(maxPeak, std::abs(v));
            }
        }
    }

    const bool underrun = engine.consumeAudioUnderrun();
    std::printf("  offline-render active peak=%.6f finite=%d underrun=%d\n",
                maxPeak, (int)allFinite, (int)underrun);
    check(allFinite && maxPeak > 1e-4f && maxPeak < 10.0f && !underrun,
          "OfflineRender: built-in synth produces finite bounded non-silent audio");

    s0->setBypass(true);
    for (int blk = 0; blk < 20; ++blk) {
        juce::MidiBuffer emptyMidi;
        outBuf.clear();
        engine.processAudio(inPtrs, 2, outPtrs, 4, kBlockSize, emptyMidi);
    }

    float bypassPeak = 0.0f;
    bool bypassFinite = true;
    {
        juce::MidiBuffer emptyMidi;
        outBuf.clear();
        engine.processAudio(inPtrs, 2, outPtrs, 4, kBlockSize, emptyMidi);
        for (int ch = 0; ch < outBuf.getNumChannels(); ++ch) {
            const float* rp = outBuf.getReadPointer(ch);
            for (int n = 0; n < kBlockSize; ++n) {
                const float v = rp[n];
                if (!std::isfinite(v))
                    bypassFinite = false;
                else
                    bypassPeak = juce::jmax(bypassPeak, std::abs(v));
            }
        }
    }
    std::printf("  offline-render bypassed peak=%.6f finite=%d\n",
                bypassPeak, (int)bypassFinite);
    check(bypassFinite && bypassPeak < 1e-6f,
          "OfflineRender: bypassed slot renders silence");
}

// Solo, driven through the real processAudio.
//
// Two strips are fed steady DC from the test inputs, 0.25 into strip 0 and
// 0.125 into strip 1, so the value left on each bus says exactly which strips
// got through. Strip 2 is a group with no input of its own: it only passes on
// what its members send it.
//
// The same scenario list runs once per engine path. A MIDI OUT chain slot
// makes a strip count as a DSP candidate without touching its audio, so with
// two such strips the engine takes its parallel path, whose three summing
// loops are written separately from the sequential one.
template <typename CheckFn>
void runSoloRenderTest(CheckFn&& check) {
    constexpr int kBlockSize = 512;
    constexpr double kSampleRate = 44100.0;

    auto runOnPath = [&](const char* path, bool parallel) {
        FanfareEngine engine;
        engine.prepareToPlay(kBlockSize, kSampleRate);
        engine.setParallelProcessingEnabled(parallel);
        engine.setActiveDspHelperLimit(1);

        auto setup = [](RackSlot* s, int inputChannel) {
            s->setChainSlotMidiOut(0, -1, 1, juce::String(), juce::String());
            s->setBypass(false);
            s->setSoloed(false);
            s->setInputChannelIndex(inputChannel);
            s->setInputStereo(false);
            s->setChannelLevel(1.0f);
            s->setFohEnabled(true);
            s->setIemEnabled(true);
            s->setOutputTarget(-1);
        };
        RackSlot* s0 = engine.getSlot(0);
        RackSlot* s1 = engine.getSlot(1);
        RackSlot* s2 = engine.getSlot(2);
        setup(s0, 0);
        setup(s1, 1);
        setup(s2, -1);

        juce::AudioBuffer<float> inBuf(2, kBlockSize);
        juce::FloatVectorOperations::fill(inBuf.getWritePointer(0), 0.25f, kBlockSize);
        juce::FloatVectorOperations::fill(inBuf.getWritePointer(1), 0.125f, kBlockSize);
        juce::AudioBuffer<float> outBuf(4, kBlockSize);
        const float* inPtrs[2] = {inBuf.getReadPointer(0), inBuf.getReadPointer(1)};
        float* outPtrs[4] = {
            outBuf.getWritePointer(0), outBuf.getWritePointer(1),
            outBuf.getWritePointer(2), outBuf.getWritePointer(3)
        };

        // Mirrors the engine's rule for the strips set up here; every other strip is muted.
        auto dspCandidates = [&]() {
            const bool groupIsTarget = s0->getOutputTarget() == 2 || s1->getOutputTarget() == 2;
            int n = 0;
            for (int i = 0; i < 3; ++i) {
                RackSlot* s = engine.getSlot(i);
                const bool isTarget = (i == 2) && groupIsTarget;
                if (!isTarget && !s->isBypassed() && s->hasActivePlugins())
                    ++n;
            }
            return n;
        };

        // Two blocks, so nothing is still ramping. Reports the last FOH-L and IEM-L sample.
        auto render = [&](float& foh, float& iem) {
            juce::MidiBuffer emptyMidi;
            for (int blk = 0; blk < 2; ++blk) {
                outBuf.clear();
                engine.processAudio(inPtrs, 2, outPtrs, 4, kBlockSize, emptyMidi);
            }
            foh = outBuf.getSample(0, kBlockSize - 1);
            iem = outBuf.getSample(2, kBlockSize - 1);
        };
        auto isCut = [](RackSlot* s) { return s->isSoloCut(); };

        int parallelScenarios = 0;
        auto expectBuses = [&](const char* what, float wantFoh, float wantIem,
                               bool cut0, bool cut1, bool cut2) {
            float foh = 0.0f, iem = 0.0f;
            render(foh, iem);
            const int candidates = dspCandidates();
            if (parallel && candidates > 1)
                ++parallelScenarios;
            const bool ok = std::abs(foh - wantFoh) < 1e-4f && std::abs(iem - wantIem) < 1e-4f &&
                            isCut(s0) == cut0 && isCut(s1) == cut1 && isCut(s2) == cut2;
            std::printf("  solo %-4s %-44s FOH %.3f (want %.3f)  IEM %.3f (want %.3f)  "
                        "cut %d%d%d (want %d%d%d)  dsp %d\n",
                        path, what, foh, wantFoh, iem, wantIem,
                        (int)isCut(s0), (int)isCut(s1), (int)isCut(s2), (int)cut0, (int)cut1, (int)cut2,
                        candidates);
            check(ok, (juce::String("Solo [") + path + "]: " + what).toRawUTF8());
        };

        // Until strip 2 becomes a group below, it is just an unmuted strip with no
        // input: while a solo is active that excludes it, it is cut like any other.
        expectBuses("nothing soloed", 0.375f, 0.375f, false, false, false);
        s0->setSoloed(true);
        expectBuses("solo strip 0", 0.25f, 0.25f, false, true, true);
        s1->setSoloed(true);
        expectBuses("solo strips 0 and 1", 0.375f, 0.375f, false, false, true);
        s0->setSoloed(false);
        expectBuses("release strip 0, strip 1 stays soloed", 0.125f, 0.125f, true, false, true);
        s1->setBypass(true);
        expectBuses("mute the only soloed strip: none left", 0.25f, 0.25f, false, false, false);
        s1->setBypass(false);
        expectBuses("unmute it: the solo re-engages", 0.125f, 0.125f, true, false, true);
        s1->setSoloed(false);

        // Strip 0 now feeds group 2. Members reach IEM directly; the group reaches FOH only.
        s0->setOutputTarget(2);
        expectBuses("strip 0 into group 2, nothing soloed", 0.375f, 0.375f, false, false, false);
        s0->setSoloed(true);
        expectBuses("solo a member: its group passes it", 0.25f, 0.25f, false, true, false);
        s0->setSoloed(false);
        s2->setSoloed(true);
        expectBuses("solo the group: its members pass", 0.25f, 0.25f, false, true, false);
        s2->setSoloed(false);
        s1->setSoloed(true);
        expectBuses("solo the strip outside the group", 0.125f, 0.125f, true, false, true);
        s2->setBypass(true);
        expectBuses("same, group muted: no member leaks", 0.125f, 0.125f, true, false, false);
        s1->setSoloed(false);
        s0->setSoloed(true);
        expectBuses("solo a member of a muted group", 0.0f, 0.25f, false, true, false);
        s2->setBypass(false);
        s0->setSoloed(false);
        expectBuses("all released", 0.375f, 0.375f, false, false, false);

        if (parallel)
            check(parallelScenarios >= 10,
                  "Solo [par]: the scenarios had the two DSP candidates the parallel path needs");
    };

    runOnPath("seq", false);
    runOnPath("par", true);
}

template <typename CheckFn>
void runPhase2Tests(CheckFn&& check) {
    // Item 1: StripState canonical JSON codecs + legacy scene musette/channelMode handling
    {
        Fanfare::ChannelStripSettings src;
        src.gateEnabled = true;
        src.gateThreshold = -42.5f;
        src.eqEnabled = true;
        src.eqCurveMode = true;
        src.hpfFreq = 85.0f;
        src.lowShelfGain = 2.5f;
        src.highShelfGain = -1.5f;
        src.eqVolGain = 1.0f;
        src.eqMasterGain = -0.5f;
        src.eqBands[3] = 4.25f;
        src.compEnabled = true;
        src.compAmount = 0.72f;
        src.compMakeupDb = 5.5f;
        src.compPreset = 2;
        src.chorusEnabled = true;
        src.chorusRate = 2.3f;
        src.chorusMix = 0.45f;
        src.delayEnabled = true;
        src.delayMode = 3;
        src.delayTimeMs = 420.0f;
        src.delayFeedback = 0.48f;
        src.delayTone = 4800.0f;
        src.delayMix = 0.31f;
        src.reverbEnabled = true;
        src.reverbSize = 0.77f;
        src.reverbMix = 0.28f;
        src.irEnabled = true;
        src.irMix = 0.4f;
        src.irPath = "Hall";
        src.musetteEnabled = true;
        src.musetteCents = 14.0f;
        src.musetteMode = 2;
        src.musetteMix = 0.33f;
        src.channelMode = 2;

        juce::DynamicObject::Ptr stripObj = new juce::DynamicObject();
        Fanfare::writeStripToObject(*stripObj, src, true);
        Fanfare::ChannelStripSettings dst;
        Fanfare::readStripFromObject(juce::var(stripObj.get()), dst, true);
        check(dst.gateEnabled == src.gateEnabled &&
              std::abs(dst.gateThreshold - src.gateThreshold) < 1e-4f &&
              dst.eqCurveMode == src.eqCurveMode &&
              std::abs(dst.eqBands[3] - src.eqBands[3]) < 1e-4f &&
              std::abs(dst.compMakeupDb - src.compMakeupDb) < 1e-4f &&
              dst.compPreset == src.compPreset &&
              dst.delayMode == src.delayMode &&
              dst.irPath == src.irPath &&
              dst.musetteEnabled == src.musetteEnabled &&
              dst.musetteMode == src.musetteMode &&
              dst.channelMode == src.channelMode,
              "Item1: writeStripToObject/readStripFromObject round-trips all fields");

        Fanfare::ArpParams arpSrc{true, 134.0f, 2, 1, 0.65f, 2};
        Fanfare::HarmParams harmSrc{true, 2, 1, 1, 5};
        for (bool scenePrefixed : {false, true}) {
            juce::DynamicObject::Ptr obj = new juce::DynamicObject();
            Fanfare::writeArpToObject(*obj, arpSrc, scenePrefixed);
            Fanfare::writeHarmToObject(*obj, harmSrc, scenePrefixed);
            Fanfare::ArpParams arpDst;
            Fanfare::HarmParams harmDst;
            Fanfare::readArpFromObject(juce::var(obj.get()), arpDst, scenePrefixed);
            Fanfare::readHarmFromObject(juce::var(obj.get()), harmDst, scenePrefixed);
            check(arpDst.enabled == arpSrc.enabled &&
                  std::abs(arpDst.bpm - arpSrc.bpm) < 1e-4f &&
                  arpDst.octavesUp == arpSrc.octavesUp &&
                  arpDst.octavesDown == arpSrc.octavesDown &&
                  std::abs(arpDst.gate - arpSrc.gate) < 1e-4f &&
                  arpDst.patternIdx == arpSrc.patternIdx &&
                  harmDst.enabled == harmSrc.enabled &&
                  harmDst.octavesUp == harmSrc.octavesUp &&
                  harmDst.octavesDown == harmSrc.octavesDown &&
                  harmDst.africaMode == harmSrc.africaMode &&
                  harmDst.harmonyTargetSlot == harmSrc.harmonyTargetSlot,
                  scenePrefixed ? "Item1: scene-prefixed Arp/Harm JSON round-trip OK"
                                : "Item1: song-nested Arp/Harm JSON round-trip OK");
        }

        // Legacy scene JSON without musette/channelMode must NOT clobber live musette/channelMode;
        // newly captured scenes DO snapshot and restore musette/channelMode.
        FanfareEngine eng;
        auto* s0 = eng.getSlot(0);
        const auto baseJson = eng.exportRigToJson();
        auto legacyRig = juce::JSON::parse(baseJson);
        if (auto* scs = legacyRig.getProperty("scenes", juce::var()).getArray()) {
            if (!scs->isEmpty()) {
                if (auto* sts = scs->getReference(0).getProperty("states", juce::var()).getArray()) {
                    if (!sts->isEmpty()) {
                        if (auto* stObj = sts->getReference(0).getDynamicObject()) {
                            stObj->removeProperty("musetteEnabled");
                            stObj->removeProperty("musetteCents");
                            stObj->removeProperty("musette3Reed");
                            stObj->removeProperty("musetteMode");
                            stObj->removeProperty("musetteMix");
                            stObj->removeProperty("channelMode");
                        }
                    }
                }
            }
        }
        eng.applyRig(legacyRig);
        s0->getStrip().musetteEnabled.store(true);
        s0->getStrip().channelMode.store(2);
        eng.loadScene(0);
        check(s0->getStrip().musetteEnabled.load() == true &&
              s0->getStrip().channelMode.load() == 2,
              "Item1: legacy scene without musette/channelMode preserves live values");

        eng.saveCurrentStateToScene(0);
        s0->getStrip().musetteEnabled.store(false);
        s0->getStrip().channelMode.store(0);
        eng.loadScene(0);
        check(s0->getStrip().musetteEnabled.load() == true &&
              s0->getStrip().channelMode.load() == 2,
              "Item1: newly captured scene snapshots and restores musette/channelMode");
    }

    // Item 6: AppSettings isolated persistence, .bak creation, and corrupt-file guard
    {
        const auto tmpFile = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                 .getChildFile("fanfare_selftest_appsettings.json");
        const auto bakFile = tmpFile.getSiblingFile(tmpFile.getFileName() + ".bak");
        tmpFile.deleteFile();
        bakFile.deleteFile();

        {
            Fanfare::AppSettings s1(tmpFile);
            check(s1.setBool("flagA", true) &&
                  s1.setInt("portNum", 8123) &&
                  s1.setString("bindScope", "lan") &&
                  s1.update([](juce::DynamicObject& o) { o.setProperty("extra", "ok"); }),
                  "Item6: AppSettings writes typed values atomically");
            check(bakFile.existsAsFile(), "Item6: AppSettings writes .bak backup on update");

            Fanfare::AppSettings s2(tmpFile);
            check(s2.getBool("flagA", false) == true &&
                  s2.getInt("portNum", 0) == 8123 &&
                  s2.getString("bindScope") == "lan" &&
                  s2.getString("extra") == "ok",
                  "Item6: fresh AppSettings instance reloads persisted values");
        }

        const juce::String corruptRaw = "{not valid json";
        tmpFile.replaceWithText(corruptRaw);
        {
            Fanfare::AppSettings sCorrupt(tmpFile);
            const bool writeOk = sCorrupt.setBool("flagA", false);
            check(!writeOk && tmpFile.loadFileAsString() == corruptRaw,
                  "Item6: AppSettings refuses to clobber corrupt non-empty JSON");
        }
        tmpFile.deleteFile();
        bakFile.deleteFile();
    }

    // Item 7: WebServer bind scope (Off / Loopback), auth gating, and offline manual extraction
    {
        FanfareEngine eng;
        OpenRig::WebServer server(eng, nullptr);

        check(server.startServer(0, OpenRig::WebServer::BindScope::Off) && !server.isRunning(),
              "Item7: BindScope::Off keeps server stopped");

        const int testPort = 18924;
        const bool startedLoopback =
            server.startServer(testPort, OpenRig::WebServer::BindScope::Loopback);
        check(startedLoopback && server.isRunning() &&
              server.getBindScope() == OpenRig::WebServer::BindScope::Loopback,
              "Item7: BindScope::Loopback starts server cleanly");

        int authStatus = 0;
        juce::String authBody;
        if (auto stream = juce::URL("http://127.0.0.1:" + juce::String(testPort) +
                                    "/api/status?token=" + server.getSessionToken())
                              .createInputStream(juce::URL::InputStreamOptions(
                                                     juce::URL::ParameterHandling::inAddress)
                                                     .withConnectionTimeoutMs(2000)
                                                     .withStatusCode(&authStatus))) {
            authBody = stream->readEntireStreamAsString();
        }
        const auto parsedStatus = juce::JSON::parse(authBody);
        check(authStatus == 200 && parsedStatus.isObject() &&
              (bool)parsedStatus.getProperty("ok", false),
              "Item7: authenticated GET /api/status returns 200 JSON over loopback");

        int unauthStatus = 0;
        (void)juce::URL("http://127.0.0.1:" + juce::String(testPort) + "/api/status")
            .createInputStream(juce::URL::InputStreamOptions(
                                   juce::URL::ParameterHandling::inAddress)
                                   .withConnectionTimeoutMs(2000)
                                   .withStatusCode(&unauthStatus));
        check(unauthStatus == 401, "Item7: unauthenticated GET /api/status returns 401");

        server.stopServer();
        check(!server.isRunning(), "Item7: WebServer stopServer shuts down cleanly");

        const juce::File manualFile = Fanfare::ensureOfflineManualExtracted();
        const juce::File cssFile = manualFile.getParentDirectory()
                                       .getChildFile("assets-readonly")
                                       .getChildFile("css")
                                       .getChildFile("main.css");
        check(manualFile.existsAsFile() && manualFile.getSize() > 1000 &&
              cssFile.existsAsFile(),
              "Item7: offline manual extracts without running web server");
    }
}

template <typename CheckFn>
void runPhase3Tests(CheckFn&& check) {
    // Items 2 & 7: IWebHost decoupling, dispatchApiPost table, and plugin mirror unregistration
    {
        struct MockWebHost final : public OpenRig::IWebHost {
            int lastRecalledScene = -1;
            juce::File lastLoadedRig;
            int lastLoadedSetlistIdx = -1;
            double cpuUsage = 17.5;
            int underruns = 3;
            bool thermalWarn = false;
            int cpuTempC = 64;
            juce::String thermalBadge = "THERMAL";

            void recallSnapshot(int sceneIdx) override { lastRecalledScene = sceneIdx; }
            void loadRigFromFile(const juce::File& file, int targetSetlistIndex = -1) override {
                lastLoadedRig = file;
                lastLoadedSetlistIdx = targetSetlistIndex;
            }
            double getCpuUsage() override { return cpuUsage; }
            int getAudioUnderruns() const override { return underruns; }
            bool isThermalWarningActive() const override { return thermalWarn; }
            int getCpuTemperatureCelsius() const override { return cpuTempC; }
            juce::String getThermalBadgeText() const override { return thermalBadge; }
        };

        FanfareEngine eng;
        MockWebHost host;
        OpenRig::WebServer server(eng, &host);

        const auto unknownRes = juce::JSON::parse(
            server.dispatchApiPost("/api/does/not/exist", juce::var()));
        check(unknownRes.isObject() &&
              !(bool)unknownRes.getProperty("ok", true) &&
              unknownRes.getProperty("error", "").toString() == "endpoint not found",
              "Phase3: unknown POST route returns endpoint not found");

        const auto panicRes = juce::JSON::parse(
            server.dispatchApiPost("/api/panic", juce::var()));
        check(panicRes.isObject() && (bool)panicRes.getProperty("ok", false),
              "Phase3: POST /api/panic dispatches cleanly via command table");

        juce::DynamicObject::Ptr badScenePayload = new juce::DynamicObject();
        badScenePayload->setProperty("index", 99999);
        const auto badSceneRes = juce::JSON::parse(
            server.dispatchApiPost("/api/scenes/select",
                                   juce::var(badScenePayload.get())));
        check(badSceneRes.isObject() &&
              !(bool)badSceneRes.getProperty("ok", true),
              "Phase3: POST /api/scenes/select validates bounds via command table");

        void* const handleA = reinterpret_cast<void*>(static_cast<uintptr_t>(0x1234));
        void* const handleB = reinterpret_cast<void*>(static_cast<uintptr_t>(0x9999));
        server.registerPluginMirrorSource(nullptr, handleA, "TestPlugin");
        check(server.hasPluginMirrorTarget(),
              "Phase3: registerPluginMirrorSource registers active target");

        server.unregisterPluginMirrorSource(nullptr, handleB);
        check(server.hasPluginMirrorTarget(),
              "Phase3: unregisterPluginMirrorSource ignores mismatched window handle");

        server.unregisterPluginMirrorSource(nullptr, handleA);
        check(!server.hasPluginMirrorTarget(),
              "Phase3: unregisterPluginMirrorSource clears matching window handle");
    }

    // Item 2: CpuTopology & GlitchTelemetry extracted from MainComponent
    {
        check(Fanfare::countBitsInMask(0b10110ULL) == 3,
              "Phase3: countBitsInMask counts set bits accurately");
        const auto topo = Fanfare::queryCpuTopology();
#ifdef _WIN32
        check(topo.sysMask != 0 && !topo.physicalCoreMasks.empty(),
              "Phase3: queryCpuTopology detects Windows processor masks");
#else
        (void)topo;
        check(true, "Phase3: queryCpuTopology compiles cleanly off-Windows");
#endif

        Fanfare::GlitchTelemetry telemetry;
        const juce::int64 t0 = juce::Time::getHighResolutionTicks();
        const juce::int64 normalStep =
            juce::Time::secondsToHighResolutionTicks(0.0029);
        const juce::int64 glitchStep =
            juce::Time::secondsToHighResolutionTicks(0.050);
        const juce::int64 sleepStep =
            juce::Time::secondsToHighResolutionTicks(6.0);

        telemetry.recordCallbackArrival(t0, 128, 44100.0, false, 0);
        telemetry.recordCallbackDurationMs(1.1, 2.9);
        telemetry.recordCallbackArrival(t0 + normalStep, 128, 44100.0, false, 0);
        telemetry.recordCallbackDurationMs(1.2, 2.9);
        check(telemetry.getAudioUnderruns() == 0,
              "Phase3: normal callback interval records zero underruns");

        const juce::int64 tGlitch = t0 + normalStep + glitchStep;
        telemetry.recordCallbackArrival(tGlitch, 128, 44100.0, false, 0);
        double actual = 0.0, expected = 0.0, duration = 0.0;
        const bool hadPending = telemetry.consumePendingGlitch(actual, expected, duration);
        check(telemetry.getAudioUnderruns() == 1 && hadPending &&
              actual >= 45.0 && expected > 2.0 && duration > 1.0,
              "Phase3: stalled callback increments underrun count and captures pending glitch");

        int late = 0, heavy = 0;
        double maxInt = 0.0, maxDur = 0.0;
        const bool hadJitter = telemetry.drainJitterStats(late, heavy, maxInt, maxDur);
        check(hadJitter && late == 1 && heavy == 0 && maxInt >= 45.0,
              "Phase3: drainJitterStats returns late callback count and max interval");

        // Multi-second OS sleep/hibernate gap (>5000ms with <500ms callback duration) must not increment underruns
        telemetry.recordCallbackArrival(tGlitch + sleepStep, 128, 44100.0, false, 0);
        check(telemetry.getAudioUnderruns() == 1,
              "Phase3: sleep/suspend timestamp gap suppresses fake underrun");

        const auto tmpLog = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                .getChildFile("fanfare_selftest_glitch_log.txt");
        tmpLog.deleteFile();
        telemetry.logAudioGlitch(50.0, 2.9, 1.2, "CPU: 12%", "RAM: 500MB", "OK");
        telemetry.logAudioNanSpike(1, 42, 0.0f);
        telemetry.flushGlitchLog(tmpLog);
        const juce::String logText = tmpLog.loadFileAsString();
        check(tmpLog.existsAsFile() &&
              logText.contains("[AUDIO UNDERRUN GLITCH]") &&
              logText.contains("[SAMPLE CORRUPTION / NAN SPIKE]"),
              "Phase3: GlitchTelemetry batches and flushes glitch + NaN entries to disk");
        telemetry.flushGlitchLog(tmpLog);
        check(tmpLog.loadFileAsString() == logText,
              "Phase3: second flushGlitchLog is a no-op once buffer is drained");
        tmpLog.deleteFile();
    }

    // MacPhase2: AU identifier handling, bundle-aware exists check, and safe Windows -> macOS VST3 remapping
    {
        check(FanfareConstants::isAudioUnitIdentifier("AudioUnit:Synths/aumu,NiK8,NiMa"),
              "MacPhase2: recognizes AudioUnit identifier");
        check(!FanfareConstants::isAudioUnitIdentifier("/Library/Audio/Plug-Ins/VST3/Kontakt 8.vst3"),
              "MacPhase2: does not confuse VST3 path with AudioUnit identifier");
        check(FanfareConstants::pluginExistsOnDisk("AudioUnit:Synths/aumu,NiK8,NiMa"),
              "MacPhase2: AudioUnit identifier passes pluginExistsOnDisk");

        const auto tmpBundle = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                   .getChildFile("FanfareTestPlugin.vst3");
        tmpBundle.deleteRecursively();
        tmpBundle.createDirectory();
        check(FanfareConstants::pluginExistsOnDisk(tmpBundle.getFullPathName()),
              "MacPhase2: directory-bundle .vst3 passes pluginExistsOnDisk");
        tmpBundle.deleteRecursively();

        FanfareEngine eng;
        check(eng.normalizePath("AudioUnit:Synths/aumu,NiK8,NiMa") == "AudioUnit:Synths/aumu,NiK8,NiMa",
              "MacPhase2: normalizePath preserves AudioUnit identifier case");

        const std::vector<FanfareEngine::PluginInfo> macInstalled = {
            {"Kontakt 8", "/Library/Audio/Plug-Ins/VST3/Kontakt 8.vst3"},
            {"JUNO-106", "/Library/Audio/Plug-Ins/VST3/Roland/JUNO-106.vst3"},
            {"UVIWorkstation", "/Library/Audio/Plug-Ins/VST3/UVIWorkstation.vst3"},
            {"Super 8 (AU)", "AudioUnit:Synths/aumu,NiS8,NiMa"},
            {"DupA", "/Library/Audio/Plug-Ins/VST3/A/Dup.vst3"},
            {"DupB", "/Library/Audio/Plug-Ins/VST3/B/Dup.vst3"},
        };

        // The Windows root below is deliberately not a real install folder: the
        // remap runs on paths that must not already exist on the build machine.
        check(FanfareEngine::resolveWindowsVst3PathFromList(
                  "D:\\VST3Library\\Kontakt 8.vst3", macInstalled) ==
                  "/Library/Audio/Plug-Ins/VST3/Kontakt 8.vst3",
              "MacPhase2: remaps exact Windows VST3 filename to macOS VST3");
        check(FanfareEngine::resolveWindowsVst3PathFromList(
                  "D:\\VST3Library\\Roland\\JUNO-106\\JUNO-106(VST3 64bit).vst3", macInstalled) ==
                  "/Library/Audio/Plug-Ins/VST3/Roland/JUNO-106.vst3",
              "MacPhase2: remaps (VST3 64bit) suffixed Windows VST3 to macOS VST3");
        check(FanfareEngine::resolveWindowsVst3PathFromList(
                  "D:\\VST3Library\\UVIWorkstation.vst3\\Contents\\x86_64-win\\UVIWorkstation.vst3", macInstalled) ==
                  "/Library/Audio/Plug-Ins/VST3/UVIWorkstation.vst3",
              "MacPhase2: unwraps Windows VST3 inner Contents/x86_64-win path");
        check(FanfareEngine::resolveWindowsVst3PathFromList(
                  "D:\\VST3Library\\Super 8.vst3", macInstalled) ==
                  "D:\\VST3Library\\Super 8.vst3",
              "MacPhase2: never remaps Windows VST3 path to an AudioUnit identifier");
        check(FanfareEngine::resolveWindowsVst3PathFromList(
                  "D:\\VST3Library\\Dup.vst3", macInstalled) ==
                  "D:\\VST3Library\\Dup.vst3",
              "MacPhase2: refuses ambiguous multiple-match VST3 remapping");
    }

    // PluginHosts: VST2 / CLAP identifiers, format routing, existence checks and
    // rig persistence. These run without any plugin installed.
    {
        // --- identifier parsing ---
        const auto clapParts = FanfareConstants::splitPluginIdentifier(
            "C:\\Program Files\\Common Files\\CLAP\\u-he.clap#com.u-he.Diva");
        check(clapParts.file == "C:\\Program Files\\Common Files\\CLAP\\u-he.clap" &&
                  clapParts.id == "com.u-he.Diva",
              "PluginHosts: splits a CLAP 'path#pluginId' identifier");

        const auto vst2Parts = FanfareConstants::splitPluginIdentifier(
            "C:\\Program Files\\VstPlugins\\WaveShell1-VST 14.0.dll#4e0a1b2c");
        check(vst2Parts.file.endsWithIgnoreCase(".dll") && vst2Parts.id == "4e0a1b2c",
              "PluginHosts: splits a VST2 shell 'path#uniqueId' identifier");

        const auto plainParts =
            FanfareConstants::splitPluginIdentifier("/Library/Audio/Plug-Ins/VST3/Kontakt 8.vst3");
        check(plainParts.file == "/Library/Audio/Plug-Ins/VST3/Kontakt 8.vst3" &&
                  plainParts.id.isEmpty(),
              "PluginHosts: plain plugin paths have no sub-plugin id");

        check(FanfareConstants::pluginFileFromIdentifier("AudioUnit:Synths/aumu,NiK8,NiMa") ==
                  "AudioUnit:Synths/aumu,NiK8,NiMa",
              "PluginHosts: AudioUnit identifiers survive identifier normalization");

        // --- format detection ---
        check(FanfareConstants::isClapPluginFile("C:/Plugins/u-he.clap#com.u-he.Diva") &&
                  !FanfareConstants::isClapPluginFile("C:/Plugins/Foo.vst"),
              "PluginHosts: .clap detection ignores the sub-plugin suffix");

        check(FanfareConstants::isVst2PluginFile("C:/VST/WaveShell1.dll#4e0a1b2c") &&
                  FanfareConstants::isVst2PluginFile("/Library/Audio/Plug-Ins/VST/Foo.vst") &&
                  !FanfareConstants::isVst2PluginFile("C:/VST3/Foo.vst3#uid"),
              "PluginHosts: VST2 detection covers .dll / .vst and skips .vst3");

        check(FanfareConstants::pluginFormatTag("C:/Plugins/u-he.clap#com.u-he.Diva") == "(CLAP)" &&
                  FanfareConstants::pluginFormatTag("C:/VST/WaveShell1.dll#4e0a1b2c") == "(VST2)" &&
                  FanfareConstants::pluginFormatTag("C:/VST3/Foo.vst3") == "(VST3)" &&
                  FanfareConstants::pluginFormatTag("AudioUnit:Synths/aumu,NiK8,NiMa") == "(AU)" &&
                  FanfareConstants::pluginFormatTag("http://example.com/lv2/foo") == "(LV2)",
              "PluginHosts: display tags mirror the existing AU / LV2 / VST3 conventions");

        // --- pluginExistsOnDisk with a sub-plugin id ---
        const auto tempDir = juce::File::getSpecialLocation(juce::File::tempDirectory);
        const auto tempClap = tempDir.getChildFile("FanfareSelftestHost.clap");
        const auto tempDll = tempDir.getChildFile("FanfareSelftestHost.dll");
        tempClap.deleteRecursively();
        tempDll.deleteFile();

        tempClap.createDirectory(); // macOS-style .clap bundle
        tempDll.replaceWithText("stub");

        check(FanfareConstants::pluginExistsOnDisk(tempClap.getFullPathName() + "#com.vendor.plugin"),
              "PluginHosts: .clap bundle with '#pluginId' exists on disk");
        check(FanfareConstants::pluginExistsOnDisk(tempDll.getFullPathName() + "#4e0a1b2c"),
              "PluginHosts: VST2 dll with '#uniqueId' exists on disk");
        check(!FanfareConstants::pluginExistsOnDisk(
                  tempDir.getChildFile("FanfareSelftestMissing.dll").getFullPathName() + "#4e0a1b2c"),
              "PluginHosts: missing VST2 dll with '#uniqueId' is reported missing");

        tempClap.deleteRecursively();
        tempDll.deleteFile();

        // --- format routing ---
        FanfareEngine eng;
        if (auto* clapFormat = eng.findFormatForPath("C:/Plugins/u-he.clap#com.u-he.Diva"))
            check(clapFormat->getName() == "CLAP",
                  "PluginHosts: findFormatForPath routes a CLAP identifier to the CLAP format");
        else
            check(false, "PluginHosts: findFormatForPath returns a format for a CLAP identifier");

        if (auto* vst2Format = eng.findFormatForPath("C:/VST/WaveShell1.dll#4e0a1b2c"))
            check(vst2Format->getName() == "VST",
                  "PluginHosts: findFormatForPath routes a VST2 shell identifier to the VST format");
        else
            check(false, "PluginHosts: findFormatForPath returns a format for a VST2 identifier");

        if (auto* vst3Format = eng.findFormatForPath("C:/VST3/Foo.vst3"))
            check(vst3Format->getName() == "VST3",
                  "PluginHosts: findFormatForPath still routes .vst3 to VST3");
        else
            check(false, "PluginHosts: findFormatForPath returns a format for a .vst3 path");

        // --- rig / strip persistence of "#id" identifiers ---
        Fanfare::SongSlot hostSlot;
        hostSlot.name = "HostSlot";

        Fanfare::PluginState clapPlugin;
        clapPlugin.name = "Diva (CLAP)";
        clapPlugin.path = "C:\\Program Files\\Common Files\\CLAP\\u-he.clap#com.u-he.Diva";
        clapPlugin.stateBase64 = "AAAA";
        clapPlugin.uid = 4242;
        hostSlot.chain.push_back(clapPlugin);

        Fanfare::PluginState vst2Plugin;
        vst2Plugin.name = "WaveShell (VST2)";
        vst2Plugin.path = "C:\\Program Files\\VstPlugins\\WaveShell1-VST 14.0.dll#4e0a1b2c";
        hostSlot.chain.push_back(vst2Plugin);

        const auto hostStripJson = Fanfare::RigSerializer::serializeStrip(hostSlot);
        const auto tempStripHost = tempDir.getChildFile("fanfare_selftest_pluginhosts_strip.json");
        tempStripHost.deleteFile();
        tempStripHost.replaceWithText(hostStripJson);

        Fanfare::SongSlot reloadedHost;
        const bool hostStripOk =
            Fanfare::RigSerializer::readStripFromFile(tempStripHost, reloadedHost);
        tempStripHost.deleteFile();

        check(hostStripOk && reloadedHost.chain.size() == 2 &&
                  reloadedHost.chain[0].path == clapPlugin.path &&
                  reloadedHost.chain[0].uid == 4242 &&
                  reloadedHost.chain[0].stateBase64 == "AAAA" &&
                  reloadedHost.chain[1].path == vst2Plugin.path,
              "PluginHosts: strip round-trip preserves CLAP and VST2 '#id' identifiers");

        Fanfare::Song hostSong;
        hostSong.name = "HostSong";
        hostSong.slots.push_back(hostSlot);

        Fanfare::Song parsedHostSong;
        const bool hostSongOk = Fanfare::RigSerializer::varToSong(
            juce::JSON::parse(Fanfare::RigSerializer::serializeSong(hostSong)), parsedHostSong);

        check(hostSongOk && !parsedHostSong.slots.empty() &&
                  parsedHostSong.slots[0].chain.size() == 2 &&
                  parsedHostSong.slots[0].chain[0].path == clapPlugin.path &&
                  parsedHostSong.slots[0].chain[1].path == vst2Plugin.path,
              "PluginHosts: rig round-trip preserves CLAP and VST2 '#id' identifiers");
    }
}

template <typename CheckFn>
void runEvaluationRegressionTests(CheckFn&& check) {
    // M6.1: PedalboardProcessor state serialization round-trip
    {
        Fanfare::PedalboardProcessor pb;
        pb.prepareToPlay(48000.0, 512);
        pb.enabled.store(true);
        pb.setCurrentPresetName("EvalTestBoard");
        pb.setPedalNativeFx(0, Fanfare::PedalboardProcessor::NativeFxType::TubeDrive);
        pb.setPedalEnabled(0, true);
        pb.setPedalParallel(0, true);
        pb.setPedalMix(0, 0.37f);
        pb.setPedalNativeFx(1, Fanfare::PedalboardProcessor::NativeFxType::DynCabIr);
        pb.setPedalIrPath(1, "builtin://warm_cab_2x12");

        const auto st = pb.getState();
        auto* pedalsArr = st.getProperty("pedals", juce::var()).getArray();
        bool p0Ok = false, p1Ok = false;
        if (pedalsArr != nullptr && pedalsArr->size() >= 2) {
            const auto& p0 = pedalsArr->getReference(0);
            const auto& p1 = pedalsArr->getReference(1);
            p0Ok = p0.getProperty("nativeId", "").toString() == "native:tube_drive" &&
                   (bool)p0.getProperty("enabled", false) &&
                   (bool)p0.getProperty("parallel", false) &&
                   std::abs((double)p0.getProperty("mix", 0.0) - 0.37) < 1e-3;
            p1Ok = p1.getProperty("nativeId", "").toString() == "native:dyn_cab_ir" &&
                   p1.getProperty("irPath", "").toString() == "builtin://warm_cab_2x12";
        }
        check(st.getProperty("presetName", "").toString() == "EvalTestBoard" &&
                  (bool)st.getProperty("enabled", false) && p0Ok && p1Ok,
              "Eval-M6: PedalboardProcessor getState() serializes native pedals, mix, parallel & IR path");
    }

    // M6.2: LushReverb NaN resilience
    {
        FanfareDSP::LushReverb rev;
        rev.prepare(48000.0);
        std::vector<float> bufL(256, 0.0f), bufR(256, 0.0f);
        bufL[0] = std::numeric_limits<float>::quiet_NaN();
        bufR[0] = std::numeric_limits<float>::quiet_NaN();
        bufL[1] = 0.5f;
        bufR[1] = -0.5f;
        rev.processStereo(bufL.data(), bufR.data(), 256, FanfareDSP::LushReverb::Hall, 0.7f, 0.4f, 0.5f, 0.5f);

        std::fill(bufL.begin(), bufL.end(), 0.25f);
        std::fill(bufR.begin(), bufR.end(), 0.25f);
        rev.processStereo(bufL.data(), bufR.data(), 256, FanfareDSP::LushReverb::Hall, 0.7f, 0.4f, 0.5f, 0.5f);
        bool allFinite = true;
        for (int i = 0; i < 256; ++i) {
            if (!std::isfinite(bufL[(size_t)i]) || !std::isfinite(bufR[(size_t)i])) {
                allFinite = false;
                break;
            }
        }
        check(allFinite, "Eval-D21: LushReverb recovers to finite output after NaN input");
    }

    check(Fanfare::mixerStripTargetLabel(0, "Slot 1", true) == "Monitor In"
          && Fanfare::mixerStripTargetLabel(1, "Slot 2", true) == "Strip 1"
          && Fanfare::mixerStripTargetLabel(2, "Keys", false) == "Strip 2 / Keys"
          && Fanfare::mixerStripTargetLabel(3, "Slot 4", false) == "Strip 3 / Slot 4",
          "Mixer strips: legacy defaults use mixer positions and custom names survive");

    // M6.3: FanfareEngine::applyRig resets slots on short or absent channels array
    {
        FanfareEngine eng;
        eng.prepareToPlay(512, 48000.0);
        if (auto* s3 = eng.getSlot(3)) {
            s3->setName("DirtySlot");
            s3->setBypass(false);
            s3->setChannelLevel(0.95f);
        }

        // Short channels array (only 1 slot)
        auto* shortRig = new juce::DynamicObject();
        juce::Array<juce::var> chans;
        auto* c0 = new juce::DynamicObject();
        c0->setProperty("name", "Lead");
        chans.add(juce::var(c0));
        shortRig->setProperty("channels", chans);
        eng.applyRig(juce::var(shortRig));

        const bool trailingReset = eng.getSlot(3) != nullptr &&
                                   eng.getSlot(3)->getName() == "Slot 4" &&
                                   eng.getSlot(3)->isBypassed();
        check(trailingReset, "Eval-D5: applyRig resets trailing slots when channels array is short");

        // Absent channels key resets Monitor In and the first numbered strip.
        eng.getSlot(1)->setNameManual("Old lead");
        eng.getSlot(1)->setBypass(false);
        auto* emptyRig = new juce::DynamicObject();
        eng.applyRig(juce::var(emptyRig));
        const auto& monitor = *eng.getSlot(0);
        const auto& firstStrip = *eng.getSlot(1);
        const bool monitorReset = monitor.getName() == "Monitor In" && monitor.isBypassed();
        const bool firstStripReset = firstStrip.isNameAuto() && firstStrip.isBypassed()
            && Fanfare::mixerStripDisplayName(1, firstStrip.getName(), firstStrip.isNameAuto()) == "Strip 1";
        check(monitorReset && firstStripReset,
              "Eval-D5: applyRig resets Monitor In and the first numbered strip when channels are absent");
    }

    // M6.4: FmSynthProcessor::prepare(0.0, 512) clamps sample rate safely
    {
        FmSynthProcessor fm;
        fm.prepare(0.0, 512);
        juce::AudioBuffer<float> buf(2, 512);
        buf.clear();
        juce::MidiBuffer midi;
        midi.addEvent(juce::MidiMessage::noteOn(1, 60, (juce::uint8)100), 10);
        fm.processBlock(buf, midi);
        bool finiteOk = true;
        for (int ch = 0; ch < 2; ++ch) {
            const float* p = buf.getReadPointer(ch);
            for (int i = 0; i < 512; ++i) {
                if (!std::isfinite(p[i])) {
                    finiteOk = false;
                    break;
                }
            }
        }
        check(finiteOk, "Eval-D20/D3: FmSynthProcessor::prepare(0.0) clamps rate and renders finite sub-block audio");
    }

    // ControllerTemplateLibrary: embedded count, non-CC filtering, fullName, CK88 drawbar row
    {
        const auto& templates = Fanfare::ControllerTemplateLibrary::all();
        check(templates.size() >= 75, "Templates: all 75 CC-carrying embedded controller templates load");
        bool foundCk = false;
        bool nordNoDup = false;
        bool padGridNoZeroCc = true;
        for (const auto& t : templates) {
            if (t.id == "yamaha-ck61-ck73-ck88") {
                foundCk = t.hasDrawbarRow &&
                          t.drawbars9 == std::array<int, 9>{{77, 78, 79, 80, 81, 82, 83, 85, 86}};
            }
            if (t.id == "nord-stage-3") {
                nordNoDup = (t.fullName() == "Nord Stage 3");
            }
            if (t.id == "akai-apc-mini-mk2") {
                for (const auto& c : t.controls) {
                    if (c.cc == 0)
                        padGridNoZeroCc = false;
                }
            }
        }
        check(foundCk, "Templates: Yamaha CK61/73/88 drawbar row matches 77-83,85-86");
        check(nordNoDup, "Templates: fullName avoids doubled manufacturer prefix");
        check(padGridNoZeroCc, "Templates: note-only controls are not imported as CC 0");
    }

    // AudioSettingsXml: a CoreAudio input device with no active channels is not reopened
    {
        auto setupXml = [](const char* inChans, const char* deviceType = "CoreAudio") {
            juce::XmlElement xml("DEVICESETUP");
            xml.setAttribute("deviceType", deviceType);
            xml.setAttribute("audioOutputDeviceName", "Roland Digital Piano");
            xml.setAttribute("audioInputDeviceName", "Roland Digital Piano");
            if (inChans != nullptr)
                xml.setAttribute("audioDeviceInChans", inChans);
            return xml;
        };

        auto noChannels = setupXml("0");
        Fanfare::AudioSettingsXml::dropInputDeviceWithoutChannels(noChannels);
        check(!noChannels.hasAttribute("audioInputDeviceName") &&
                  noChannels.getStringAttribute("audioOutputDeviceName") == "Roland Digital Piano",
              "AudioSettingsXml: input with zero channels is dropped, output kept");

        auto defaultChannels = setupXml(nullptr);
        Fanfare::AudioSettingsXml::dropInputDeviceWithoutChannels(defaultChannels);
        check(!defaultChannels.hasAttribute("audioInputDeviceName"),
              "AudioSettingsXml: input with no saved channel list is dropped");

        auto activeChannels = setupXml("11");
        Fanfare::AudioSettingsXml::dropInputDeviceWithoutChannels(activeChannels);
        check(activeChannels.getStringAttribute("audioInputDeviceName") == "Roland Digital Piano",
              "AudioSettingsXml: input with active channels is kept");

        auto asioNoChannels = setupXml("0", "ASIO");
        Fanfare::AudioSettingsXml::dropInputDeviceWithoutChannels(asioNoChannels);
        check(asioNoChannels.getStringAttribute("audioInputDeviceName") == "Roland Digital Piano",
              "AudioSettingsXml: non-CoreAudio setups are left alone");
    }

    // LiveMidiMonitorState + StageKeyboardDock range programming
    {
        Fanfare::LiveMidiMonitorState mon;
        mon.handleMessage(juce::MidiMessage::noteOn(1, 36, (juce::uint8)100));
        mon.handleMessage(juce::MidiMessage::noteOn(1, 96, (juce::uint8)90));
        mon.handleMessage(juce::MidiMessage::controllerEvent(1, 1, 77));
        mon.handleMessage(juce::MidiMessage::controllerEvent(1, 64, 127));
        mon.handleMessage(juce::MidiMessage::pitchWheel(1, 12000));

        uint64_t lo = 0, hi = 0;
        int pb = 0, mw = 0;
        bool sus = false;
        mon.getSnapshot(lo, hi, pb, mw, sus);
        check(mon.isNoteActive(36) && mon.isNoteActive(96) && !mon.isNoteActive(60) &&
                  mw == 77 && sus && pb == 12000,
              "StageKeyboard: LiveMidiMonitorState tracks low/high notes, PB, MW, and Sustain");

        mon.handleMessage(juce::MidiMessage::noteOff(1, 36));
        check(!mon.isNoteActive(36) && mon.isNoteActive(96),
              "StageKeyboard: noteOff clears individual note without affecting held notes");

        mon.handleMessage(juce::MidiMessage::controllerEvent(1, 123, 0));
        check(!mon.isNoteActive(96),
              "StageKeyboard: CC 123 All Notes Off clears all held notes");

        FanfareEngine eng;
        if (auto* slot = eng.getSlot(1))
            slot->setChainSlotSynth(0, true);
        Fanfare::StageKeyboardDock::Callbacks cbs;
        Fanfare::StageKeyboardDock dock(eng, mon, std::move(cbs));
        check(Fanfare::StageKeyboardDock::kMinNote == 0 &&
                  Fanfare::StageKeyboardDock::kMaxNote == 127,
              "StageKeyboard: exposes full 128-MIDI-note (C-1..G9) keybed range");
        dock.setBounds(0, 0, 1700, Fanfare::StageKeyboardDock::kExpandedHeight);
        dock.setTargetSlotIndex(1);
        dock.setActiveLayer(0);
        dock.armRangeLearn();
        check(dock.isLearning(), "StageKeyboard: armRangeLearn enters MIDI learn mode");
        dock.handleMidiNote(36);
        check(dock.isLearning(), "StageKeyboard: first learned key keeps learner armed for high key");
        dock.handleMidiNote(84);
        auto* slot = eng.getSlot(1);
        check(!dock.isLearning() && slot != nullptr &&
                  slot->getChainSlotSettings(0).lowNote.load() == 36 &&
                  slot->getChainSlotSettings(0).highNote.load() == 84 &&
                  slot->getLowNote() == 36 && slot->getHighNote() == 84,
              "StageKeyboard: two-key learn programs layer 1 and syncs overall strip range");

        // Extended keyswitch + upper octave range learn across 128 notes
        dock.armRangeLearn();
        dock.handleMidiNote(12);  // C0 keyswitch
        dock.handleMidiNote(115); // G8 high note
        check(!dock.isLearning() && slot != nullptr &&
                  slot->getChainSlotSettings(0).lowNote.load() == 12 &&
                  slot->getChainSlotSettings(0).highNote.load() == 115 &&
                  slot->getLowNote() == 12 && slot->getHighNote() == 115,
              "StageKeyboard: extended low/high range learn (C0..G8) programs layer and strip");

        // Interop with non-modal NoteRangeComponent
        if (slot != nullptr) {
            NoteRangeComponent nr(*slot, {}, &mon, 0);
            int syncedLayer = -1;
            nr.onActiveSocketChanged = [&](int sock) {
                syncedLayer = sock;
                dock.setActiveLayer(sock);
            };
            check(nr.isLearning() && nr.getActiveSocket() == 0,
                  "NoteRange+StageKeyboard: NoteRangeComponent starts armed on active socket 0");
            nr.handleMidiNote(48);
            nr.handleMidiNote(72);
            check(!nr.isLearning() &&
                      slot->getChainSlotSettings(0).lowNote.load() == 48 &&
                      slot->getChainSlotSettings(0).highNote.load() == 72,
                  "NoteRange+StageKeyboard: two-key learn updates socket 0 and disarms");
            nr.setActiveSocket(1, true);
            if (nr.onActiveSocketChanged)
                nr.onActiveSocketChanged(nr.getActiveSocket());
            check(syncedLayer == 1 && dock.getActiveLayer() == 1,
                  "NoteRange+StageKeyboard: active socket syncs to StageKeyboardDock layer");

            // Sampler pad drag payload + StageKeyboard drop assignment + split-strip note gate
            const auto payloadVar = Fanfare::SamplerPadDragPayload::toVar(1, 2, "snare.wav");
            Fanfare::SamplerPadDragPayload parsedPayload;
            Fanfare::SamplerPadDragPayload bogusPayload;
            check(Fanfare::SamplerPadDragPayload::fromVar(payloadVar, parsedPayload) &&
                      parsedPayload.slotIndex == 1 && parsedPayload.padIndex == 2 &&
                      parsedPayload.sampleName == "snare.wav" &&
                      !Fanfare::SamplerPadDragPayload::fromVar(juce::var("not_a_pad"), bogusPayload),
                  "SamplerDrag: payload serializes/deserializes and rejects non-pad drags");

            int editedSlot = -1;
            int editedPad = -1;
            Fanfare::StageKeyboardDock::Callbacks samplerCbs;
            samplerCbs.onSamplerEdited = [&](int sIdx, int pIdx) {
                editedSlot = sIdx;
                editedPad = pIdx;
            };
            Fanfare::StageKeyboardDock samplerDock(eng, mon, std::move(samplerCbs));
            samplerDock.setBounds(0, 0, 1700, Fanfare::StageKeyboardDock::kExpandedHeight);

            const juce::File tmpWav = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                          .getChildFile("fanfare_sampler_drag_test.wav");
            tmpWav.deleteFile();
            {
                juce::WavAudioFormat wavFmt;
                if (auto out = tmpWav.createOutputStream()) {
                    std::unique_ptr<juce::AudioFormatWriter> writer(
                        wavFmt.createWriterFor(out.release(), 44100.0, 1, 16, {}, 0));
                    if (writer != nullptr) {
                        juce::AudioBuffer<float> silence(1, 64);
                        silence.clear();
                        writer->writeFromAudioSampleBuffer(silence, 0, 64);
                    }
                }
            }

            {
                auto padCfg = slot->getSampler().getSlotConfig(2);
                padCfg.wavPath = tmpWav.getFullPathName();
                slot->getSampler().setSlotConfig(2, padCfg);
            }

            const bool singleOk = samplerDock.assignSamplerPadToNote(1, 2, 24, false);
            const auto singleCfg = slot->getSampler().getSlotConfig(2);
            check(singleOk && editedSlot == 1 && editedPad == 2 &&
                      slot->getSampler().enabled.load() &&
                      singleCfg.keyLow == 24 && singleCfg.keyHigh == 24 && singleCfg.rootNote == 24,
                  "SamplerDrag: single drop assigns keyLow=keyHigh=rootNote and enables sampler");

            // Layer 1 split to 60..96 while pad 2 lives at C1 (24)
            slot->getChainSlotSettings(0).lowNote.store(60);
            slot->getChainSlotSettings(0).highNote.store(96);
            slot->syncStripNoteRangeFromLayers();
            check(slot->getSampler().hasActivePadForNote(24) &&
                      slot->isNoteInRange(24) &&
                      !slot->isNoteInRange(30) &&
                      slot->isNoteInRange(64),
                  "SamplerDrag: active sampler pad bypasses split-layer block on assigned key");

            const bool extendOk = samplerDock.assignSamplerPadToNote(1, 2, 36, true);
            const auto extCfg = slot->getSampler().getSlotConfig(2);
            check(extendOk && extCfg.keyLow == 24 && extCfg.keyHigh == 36 &&
                      slot->isNoteInRange(30),
                  "SamplerDrag: Shift+drop extends pad key range and updates note gate");

            {
                auto padCfg = slot->getSampler().getSlotConfig(2);
                padCfg.wavPath.clear();
                slot->getSampler().setSlotConfig(2, padCfg);
            }
            tmpWav.deleteFile();

            // 4-Layer parity (chainIndex == 3) across RackSlot, NoteRangeComponent, and StageKeyboardDock
            check(RackSlot::kMaxChainSlots == 4 &&
                      NoteRangeComponent::kNumSockets == 4 &&
                      Fanfare::StageKeyboardDock::kNumLayers == 4,
                  "FourLayerParity: RackSlot, NoteRangeComponent, and StageKeyboardDock expose 4 layers");

            slot->setChainSlotSynth(3, true);
            const bool layer4SynthOk = slot->isChainSlotSynth(3) &&
                                       (&slot->getSynth(3) != &slot->getSynth(2));
            slot->setChainSlotSynth(3, false);
            slot->setChainSlotEp(3, true);
            const bool layer4EpOk = slot->isChainSlotEp(3) &&
                                    (&slot->getEpPiano(3) != &slot->getEpPiano(2));
            check(layer4SynthOk && layer4EpOk,
                  "FourLayerParity: built-in synth and EP engines instantiate distinct slot-4 processors");

            slot->getSampler().enabled.store(false);
            slot->getChainSlotSettings(0).enabled.store(false);
            slot->getChainSlotSettings(1).enabled.store(false);
            slot->getChainSlotSettings(2).enabled.store(false);
            slot->getChainSlotSettings(3).enabled.store(true);
            slot->getChainSlotSettings(3).lowNote.store(72);
            slot->getChainSlotSettings(3).highNote.store(96);
            slot->syncStripNoteRangeFromLayers();
            check(slot->getLowNote() == 72 && slot->getHighNote() == 96 &&
                      slot->isNoteInRange(84) && !slot->isNoteInRange(60),
                  "FourLayerParity: layer 4 note range syncs strip envelope and gates incoming MIDI");
            slot->setChainSlotEp(3, false);

            nr.setActiveSocket(3, true);
            if (nr.onActiveSocketChanged)
                nr.onActiveSocketChanged(nr.getActiveSocket());
            nr.handleMidiNote(60);
            nr.handleMidiNote(84);
            samplerDock.setSelectedSamplerPad(5);
            check(nr.getActiveSocket() == 3 && dock.getActiveLayer() == 3 &&
                      slot->getChainSlotSettings(3).lowNote.load() == 60 &&
                      slot->getChainSlotSettings(3).highNote.load() == 84 &&
                      samplerDock.getSelectedSamplerPad() == 5,
                  "FourLayerParity: NoteRangeComponent socket 4 learn syncs with StageKeyboardDock L4 and pad selection");

            // PianoKeyGeometry contiguous keys & 128-note hit-testing
            const juce::Rectangle<float> geomBed(0.0f, 0.0f, 1500.0f, 70.0f);
            float c4L = 0.0f, c4R = 0.0f, cs4L = 0.0f, cs4R = 0.0f, d4L = 0.0f, d4R = 0.0f;
            Fanfare::PianoKeyGeometry::computeNoteXSpan(geomBed, 60, c4L, c4R);
            Fanfare::PianoKeyGeometry::computeNoteXSpan(geomBed, 61, cs4L, cs4R);
            Fanfare::PianoKeyGeometry::computeNoteXSpan(geomBed, 62, d4L, d4R);
            bool all128HitOk = true;
            for (int n = Fanfare::PianoKeyGeometry::kMinNote; n <= Fanfare::PianoKeyGeometry::kMaxNote; ++n) {
                float lx = 0.0f, rx = 0.0f;
                Fanfare::PianoKeyGeometry::computeNoteXSpan(geomBed, n, lx, rx);
                const float cx = 0.5f * (lx + rx);
                const float cy = Fanfare::PianoKeyGeometry::isBlackKey(n) ? 10.0f : 60.0f;
                if (Fanfare::PianoKeyGeometry::hitTestPianoKey(geomBed, {cx, cy}) != n) {
                    all128HitOk = false;
                    break;
                }
            }
            check(std::abs(c4R - d4L) < 1.0e-3f && cs4L < c4R && cs4R > d4L && all128HitOk,
                  "PianoKeyGeometry: contiguous white keys, overlapping black keys, and exact 128-note hit-testing");
        }
    }
}

//==============================================================================
// Renders the real Sound Library overlay offscreen to PNG so the layout can be
// reviewed without a window. Not a test: a design snapshot tool.
bool runSoundLibrarySnapshot(const juce::File& out, const juce::String& activeId = {},
                             const juce::String& searchText = {}) {
    using namespace Fanfare;

    SoundLibraryCatalog::getInstance().load();
    SoundLibraryStore::getInstance().refresh();

    auto& themes = ThemeManager::getInstance();
    const int originalThemeIndex = themes.getCurrentIndex();
    const auto themeNames = themes.getThemeNames();

    auto findTheme = [&themeNames](const juce::String& needle) {
        for (int i = 0; i < themeNames.size(); ++i)
            if (themeNames[i].containsIgnoreCase(needle))
                return i;
        return -1;
    };

    struct Shot { juce::String label; int themeIndex; juce::File file; };

    std::vector<Shot> shots;
    shots.push_back({ "dark", findTheme("Dark"), out });
    shots.push_back({ "bright", findTheme("Bright"),
                      out.getSiblingFile(out.getFileNameWithoutExtension() + "-bright.png") });

    constexpr int width = 1600, height = 900;
    bool allOk = true;

    for (const auto& shot : shots) {
        if (shot.themeIndex >= 0)
            themes.setCurrentByIndex(shot.themeIndex);

        SoundLibraryBrowser::Actions actions;
        actions.onClose = [] {};
        auto browser = std::make_unique<SoundLibraryBrowser>(std::move(actions));
        if (activeId.isNotEmpty())
            browser->setActiveInstrument(activeId);
        browser->setBounds(0, 0, width, height);
        if (searchText.isNotEmpty())
            browser->setSearchText(searchText);

        juce::Image image(juce::Image::ARGB, width, height, true);
        {
            juce::Graphics g(image);
            browser->paintEntireComponent(g, true);
        }

        shot.file.deleteFile();
        bool wrote = false;
        {
            juce::FileOutputStream stream(shot.file);
            if (stream.openedOk()) {
                juce::PNGImageFormat png;
                wrote = png.writeImageToStream(image, stream);
                stream.flush();
            }
        }

        std::printf("  %s theme -> %s (%s, %d x %d)\n", shot.label.toRawUTF8(),
                    shot.file.getFullPathName().toRawUTF8(), wrote ? "ok" : "FAILED", width, height);
        allOk = allOk && wrote;
    }

    if (originalThemeIndex >= 0)
        themes.setCurrentByIndex(originalThemeIndex);

    return allOk;
}

//==============================================================================
// Sound Library pipeline: catalog parsing, vector artwork, 12-bit Roland
// extraction, RIFF smpl export and the transfer integrity gate.
template <typename CheckFn>
void runSoundLibraryTests(CheckFn&& check) {
    using namespace Fanfare;

    // ---- catalog ---------------------------------------------------------
    auto& catalog = SoundLibraryCatalog::getInstance();
    const auto& items = catalog.instruments();
    check(items.size() >= 20, "SoundLibrary: bundled catalog parses with 20+ instruments");
    check(catalog.version().isNotEmpty(), "SoundLibrary: catalog reports a version");

    bool allDescribed = true;
    bool uniqueIds = true;
    bool noExtensions = true;
    juce::StringArray ids;
    for (const auto& inst : items) {
        if (inst.id.isEmpty() || inst.name.isEmpty() || inst.attribution.source.isEmpty() ||
            inst.attribution.license.isEmpty() || inst.artworkId.isEmpty())
            allDescribed = false;
        if (ids.contains(inst.id))
            uniqueIds = false;
        ids.add(inst.id);

        const juce::String fields[] = {inst.name, inst.id, inst.hardware};
        for (const auto& field : fields) {
            const auto lower = field.toLowerCase();
            if (lower.contains(".sf2") || lower.contains(".out") || lower.contains(".img") ||
                lower.contains(".iso") || lower.contains(".s50"))
                noExtensions = false;
        }
    }
    check(allDescribed, "SoundLibrary: every instrument carries name, category, artwork and attribution");
    check(uniqueIds, "SoundLibrary: instrument ids are unique");
    check(noExtensions, "SoundLibrary: user-facing text never exposes container extensions");

    // ---- search & filters ------------------------------------------------
    check(!catalog.query({}, "piano", nullptr, SoundCacheFilter::All).empty(),
          "SoundLibrary: search matches instrument names");
    check(!catalog.query({}, "florestan", nullptr, SoundCacheFilter::All).empty(),
          "SoundLibrary: search reaches author attribution");
    check(catalog.query({}, "zzzznotathing", nullptr, SoundCacheFilter::All).empty(),
          "SoundLibrary: unmatched queries return nothing (AND semantics)");

    auto bassOnly = catalog.query({SoundCategory::Bass}, {}, nullptr, SoundCacheFilter::All);
    bool bassExact = !bassOnly.empty();
    for (const auto* m : bassOnly)
        if (m->category != SoundCategory::Bass)
            bassExact = false;
    check(bassExact, "SoundLibrary: category filter is exact");

    auto cachedAll = catalog.query({}, {}, [](const SoundInstrument&) { return true; },
                                   SoundCacheFilter::DownloadedOnly);
    check(cachedAll.size() == items.size(),
          "SoundLibrary: 'downloaded only' keeps every match when all are cached");
    auto cloudNone = catalog.query({}, {}, [](const SoundInstrument&) { return true; },
                                   SoundCacheFilter::CloudOnly);
    check(cloudNone.empty(), "SoundLibrary: 'cloud' filter hides cached instruments");

    // ---- vector artwork --------------------------------------------------
    const auto artworkIds = SoundLibraryArtwork::allIds();
    int parsedOk = 0;
    int renderedOk = 0;
    for (const auto& id : artworkIds) {
        auto xml = juce::XmlDocument::parse(SoundLibraryArtwork::svgSource(id));
        if (xml != nullptr && juce::Drawable::createFromSVG(*xml) != nullptr)
            ++parsedOk;

        juce::Image image(juce::Image::ARGB, 96, 64, true);
        {
            juce::Graphics g(image);
            SoundLibraryArtwork::paint(g, id, image.getBounds().toFloat(), juce::Colour(0xFF3FD0C9));
        }
        bool anyPixel = false;
        juce::Image::BitmapData pixels(image, juce::Image::BitmapData::readOnly);
        for (int y = 0; y < image.getHeight() && !anyPixel; ++y)
            for (int x = 0; x < image.getWidth(); ++x)
                if (pixels.getPixelColour(x, y).getAlpha() > 0) {
                    anyPixel = true;
                    break;
                }
        if (anyPixel)
            ++renderedOk;
    }
    check(parsedOk == artworkIds.size(), "SoundLibraryArtwork: every SVG parses inside JUCE's parser");
    check(renderedOk == artworkIds.size(), "SoundLibraryArtwork: every SVG rasterizes visible pixels");
    check(SoundLibraryArtwork::cacheStats().rasters > 0,
          "SoundLibraryArtwork: raster cache is populated (paint never re-parses)");

    // ---- 12-bit codec ----------------------------------------------------
    {
        std::vector<juce::int16> expected;
        for (int v = -2048; v <= 2047; v += 37)
            expected.push_back((juce::int16)v);

        std::vector<juce::uint8> packed;
        for (size_t i = 0; i + 1 < expected.size(); i += 2) {
            const auto a = (juce::uint16)(expected[i] & 0x0FFF);
            const auto b = (juce::uint16)(expected[i + 1] & 0x0FFF);
            packed.push_back((juce::uint8)((a >> 4) & 0xFF));
            packed.push_back((juce::uint8)(((a & 0x0F) << 4) | (b & 0x0F)));
            packed.push_back((juce::uint8)((b >> 4) & 0xFF));
        }

        const auto decoded = RolandDiskExtractor::unpack12BitLinear(packed.data(), packed.size());
        bool bitExact = !decoded.empty() && decoded.size() == (expected.size() / 2) * 2;
        for (size_t i = 0; i < decoded.size() && bitExact; ++i)
            if (std::abs(decoded[i] - (float)expected[i] / 2048.0f) > 1.0e-6f)
                bitExact = false;

        check(bitExact, "Roland 12-bit: unpack is bit-exact against a reference packer");
        check(decoded.size() * 3 == packed.size() * 2,
              "Roland 12-bit: exactly two samples per three packed bytes");
    }

    // ---- RIFF + smpl -----------------------------------------------------
    auto work = juce::File::getSpecialLocation(juce::File::tempDirectory)
                    .getChildFile("fanfare-selftest-soundlib");
    work.createDirectory();

    {
        auto wav = work.getChildFile("loop.wav");
        wav.deleteFile();

        std::vector<float> samples(1000);
        for (int i = 0; i < 1000; ++i)
            samples[(size_t)i] = (float)std::sin((double)i * 0.05) * 0.5f;

        juce::String error;
        const bool wrote =
            RolandDiskExtractor::writeWav24WithLoop(wav, samples, 30000.0, 48, true, 100, 900, 0, error);
        check(wrote, "RIFF: 24-bit WAV with an smpl loop chunk is written");

        juce::MemoryBlock raw;
        wav.loadFileAsData(raw);
        const auto* bytes = static_cast<const char*>(raw.getData());
        auto findTag = [&raw, bytes](const char* tag) -> juce::int64 {
            for (size_t i = 0; i + 4 <= raw.getSize(); i += 2)
                if (std::memcmp(bytes + i, tag, 4) == 0)
                    return (juce::int64)i;
            return -1;
        };

        check(std::memcmp(bytes, "RIFF", 4) == 0 && std::memcmp(bytes + 8, "WAVE", 4) == 0,
              "RIFF: container header tags are canonical");

        const auto smplPos = findTag("smpl");
        check(smplPos > 0, "RIFF: smpl chunk is present");
        if (smplPos > 0) {
            const auto* smpl = reinterpret_cast<const juce::uint8*>(bytes + smplPos);
            auto u32 = [](const juce::uint8* p) {
                return (juce::uint32)(p[0] | (p[1] << 8) | (p[2] << 16) | ((juce::uint32)p[3] << 24));
            };
            check(u32(smpl + 8 + 12) == 48, "RIFF: smpl carries the MIDI unity note");
            check(u32(smpl + 8 + 28) == 1 && u32(smpl + 8 + 44) == 100 && u32(smpl + 8 + 48) == 900,
                  "RIFF: smpl carries loop count, start and end");
        }

        juce::WavAudioFormat format;
        std::unique_ptr<juce::AudioFormatReader> reader(
            format.createReaderFor(new juce::FileInputStream(wav), true));
        check(reader != nullptr && reader->numChannels == 1 && reader->lengthInSamples == 1000 &&
                  std::abs(reader->sampleRate - 30000.0) < 1.0,
              "RIFF: exported patch reads back as mono 30 kHz PCM");

        if (reader != nullptr) {
            juce::AudioBuffer<float> buffer(1, 1000);
            reader->read(&buffer, 0, 1000, 0, true, false);
            float worst = 0.0f;
            for (int i = 0; i < 1000; ++i)
                worst = juce::jmax(worst, std::abs(buffer.getSample(0, i) - samples[(size_t)i]));
            check(worst < 1.0e-4f, "RIFF: 24-bit PCM round-trips the decoded samples");
        }
    }

    // ---- disk image + extraction ----------------------------------------
    {
        auto image = work.getChildFile("s50-test.img");
        image.deleteFile();

        juce::MemoryBlock disk;
        disk.setSize((size_t)(720 * 1024));
        disk.fillWith(0);
        auto* arch = static_cast<juce::uint8*>(disk.getData());
        std::memcpy(arch, "ROLAND S-50 TEST DISK", 21);

        // Directory table at 0x200: one tone entry, sector count at +28.
        std::memcpy(arch + 0x200, "MKS80STR", 8);
        std::memcpy(arch + 0x208, "S50", 3);
        const juce::uint32 sectors = 8;
        std::memcpy(arch + 0x21C, &sectors, 4);

        const juce::int64 payloadOffset = 0x200 + 64 * 32;
        const juce::int64 payloadBytes = 8 * 512;

        std::vector<float> reference;
        for (int i = 0; i < (int)(payloadBytes / 3 * 2); ++i)
            reference.push_back((float)(1500.0 * std::sin((double)i * 0.02)) / 2048.0f);

        std::vector<juce::uint8> packed;
        for (size_t i = 0; i + 1 < reference.size() && packed.size() < (size_t)payloadBytes; i += 2) {
            const auto a = (juce::uint16)((juce::int16)std::lround(reference[i] * 2048.0f) & 0x0FFF);
            const auto b = (juce::uint16)((juce::int16)std::lround(reference[i + 1] * 2048.0f) & 0x0FFF);
            packed.push_back((juce::uint8)((a >> 4) & 0xFF));
            packed.push_back((juce::uint8)(((a & 0x0F) << 4) | (b & 0x0F)));
            packed.push_back((juce::uint8)((b >> 4) & 0xFF));
        }
        std::memcpy(arch + payloadOffset, packed.data(), packed.size());

        image.replaceWithData(disk.getData(), disk.getSize());

        RolandDiskExtractor::DiskImage parsed;
        juce::String error;
        check(RolandDiskExtractor::parseDiskImage(image, parsed, error) && parsed.tones.size() == 1,
              "Roland extractor: S-50 directory yields one tone");
        check(parsed.system.containsIgnoreCase("S-50"),
              "Roland extractor: machine generation is detected from the image");

        auto extractedWav = work.getChildFile("extracted.wav");
        RolandDiskExtractor::ExtractResult result;
        const bool extracted = RolandDiskExtractor::extractTone(image, 0, extractedWav, result, error);
        if (!extracted)
            std::printf("    extract error: %s (tone offset %lld, bytes %lld, packed %d)\n",
                        error.toRawUTF8(), (long long)parsed.tones.front().dataOffset,
                        (long long)parsed.tones.front().dataBytes, (int)packed.size());
        check(extracted, "Roland extractor: tone extracts from a 720 KB disk image");
        check(result.toneName.startsWithIgnoreCase("MKS80STR"),
              "Roland extractor: tone name is read from the directory entry");
        check(result.frames == (juce::int64)(packed.size() / 3 * 2),
              "Roland extractor: unpacked frame count matches the payload");

        if (extracted) {
            juce::WavAudioFormat format;
            std::unique_ptr<juce::AudioFormatReader> reader(
                format.createReaderFor(new juce::FileInputStream(extractedWav), true));
            check(reader != nullptr && reader->lengthInSamples == result.frames,
                  "Roland extractor: exported WAV length matches the decoded tone");

            if (reader != nullptr) {
                juce::AudioBuffer<float> buffer(1, (int)result.frames);
                reader->read(&buffer, 0, (int)result.frames, 0, true, false);
                float worst = 0.0f;
                for (int i = 0; i < (int)result.frames; ++i)
                    worst = juce::jmax(worst, std::abs(buffer.getSample(0, i) - reference[(size_t)i]));
                // Tolerance is half a 12-bit LSB (1/4096) plus 24-bit rounding.
                check(worst < 1.0e-3f, "Roland extractor: 12-bit decode matches the reference waveform");
            }
        }

        // Fallback path: an image with no tone directory.
        auto rawImage = work.getChildFile("raw.img");
        rawImage.deleteFile();
        juce::MemoryBlock rawDisk;
        rawDisk.setSize(64 * 1024);
        rawDisk.fillWith(0x11);
        rawImage.replaceWithData(rawDisk.getData(), rawDisk.getSize());

        RolandDiskExtractor::DiskImage fallback;
        check(RolandDiskExtractor::parseDiskImage(rawImage, fallback, error) &&
                  fallback.tones.size() == 1 && fallback.tones.front().provisional &&
                  !fallback.warnings.isEmpty(),
              "Roland extractor: directory-less images fall back to a flagged raw tone");
    }

    // ---- SFZ -> SF2 compiler ---------------------------------------------
    {
        const auto tree = work.getChildFile("sfz-tree");
        tree.deleteRecursively();
        tree.getChildFile("samples").createDirectory();

        const auto writeWav = [](const juce::File &file, int bits, int channels, int rate, int frames) {
            juce::MemoryOutputStream wav;
            const int bytesPerSample = bits / 8;
            const int dataBytes = frames * channels * bytesPerSample;
            wav.write("RIFF", 4);
            wav.writeInt(36 + dataBytes);
            wav.write("WAVEfmt ", 8);
            wav.writeInt(16);
            wav.writeShort(1);
            wav.writeShort((short)channels);
            wav.writeInt(rate);
            wav.writeInt(rate * channels * bytesPerSample);
            wav.writeShort((short)(channels * bytesPerSample));
            wav.writeShort((short)bits);
            wav.write("data", 4);
            wav.writeInt(dataBytes);
            for (int i = 0; i < frames * channels; ++i) {
                for (int b = 0; b < bytesPerSample; ++b)
                    wav.writeByte(b == bytesPerSample - 1 ? (char)(i % 64) : 0);
            }
            file.replaceWithData(wav.getData(), wav.getDataSize());
        };
        writeWav(tree.getChildFile("samples/a.wav"), 24, 2, 48000, 400);
        writeWav(tree.getChildFile("samples/b.wav"), 16, 1, 44100, 300);

        tree.getChildFile("piano.sfz").replaceWithText(
            "<control>\n\tdefault_path=samples/\n"
            "<group> lokey=c3\n\thikey=c4 pitch_keycenter=f#3\n"
            "<region> sample=a.wav lovel=1 hivel=64\n"
            "<region> sample=b.wav\n\tloop_mode=loop_continuous loop_start=10\n\tloop_end=200 key=Db2\n");

        const auto bankFile = work.getChildFile("sfz-out.sf2");
        bankFile.deleteFile();
        juce::String sfzError;
        double lastFraction = 0.0;
        const bool compiled = SfzSf2::compileSfzTreeToSf2(
            tree, bankFile, "SfzSelfTest", nullptr, sfzError,
            [&](double fraction, const juce::String &) { lastFraction = fraction; });
        check(compiled && bankFile.existsAsFile() && lastFraction == 1.0,
              "SFZ compiler: compiles a tiny multi-format tree");

        juce::MemoryBlock bytes;
        bankFile.loadFileAsData(bytes);
        const auto *p = static_cast<const juce::uint8 *>(bytes.getData());
        const auto u32 = [&](size_t o) {
            return (juce::uint32)p[o] | ((juce::uint32)p[o + 1] << 8) |
                   ((juce::uint32)p[o + 2] << 16) | ((juce::uint32)p[o + 3] << 24);
        };
        bool structure = bytes.getSize() > 64 && std::memcmp(p, "RIFF", 4) == 0 &&
                         std::memcmp(p + 8, "sfbk", 4) == 0 && u32(4) + 8 == bytes.getSize();
        size_t pos = 12;
        int lists = 0;
        size_t shdrBytes = 0, igenBytes = 0;
        while (structure && pos + 8 <= bytes.getSize()) {
            const auto size = (size_t)u32(pos + 4);
            if (std::memcmp(p + pos, "LIST", 4) != 0 || size % 2 != 0 ||
                pos + 8 + size > bytes.getSize()) {
                structure = false;
                break;
            }
            ++lists;
            if (std::memcmp(p + pos + 8, "pdta", 4) == 0) {
                size_t sub = pos + 12;
                while (sub + 8 <= pos + 8 + size) {
                    const auto subSize = (size_t)u32(sub + 4);
                    if (std::memcmp(p + sub, "shdr", 4) == 0)
                        shdrBytes = subSize;
                    if (std::memcmp(p + sub, "igen", 4) == 0)
                        igenBytes = subSize;
                    sub += 8 + subSize;
                }
            }
            pos += 8 + size;
        }
        check(structure && lists == 3 && pos == bytes.getSize(),
              "SFZ compiler: RIFF sfbk contains INFO, sdta and pdta lists with consistent sizes");
        check(shdrBytes == 3 * 46 && igenBytes % 4 == 0 && igenBytes >= 2 * 4 * 4,
              "SFZ compiler: shdr holds 2 samples plus a 46-byte EOS record, igen is record aligned");

        const auto gatedSfz = work.getChildFile("cc-gated.sfz");
        gatedSfz.replaceWithText(
            "<group> locc64=64\n"
            "<region> sample=samples/a.wav key=60\n"
            "<group> locc64=0\n"
            "<region> sample=samples/b.wav key=60\n");
        const auto parsedRegions = SfzSf2::parseSfzFile(gatedSfz);
        check(parsedRegions.size() == 1 && parsedRegions[0].sampleFile.getFileName() == "b.wav",
              "SFZ parser: skips CC-gated (locc64=64) resonance regions");
    }

    // ---- transfer integrity gate ----------------------------------------
    {
        auto payload = work.getChildFile("payload.sf2");
        juce::MemoryBlock riff;
        riff.setSize(4096);
        std::memcpy(riff.getData(), "RIFF", 4);
        payload.replaceWithData(riff.getData(), riff.getSize());

        SoundInstrument inst;
        inst.id = "selftest-integrity";
        inst.name = "Selftest Payload";
        inst.format = "sf2";
        inst.url = juce::URL(payload).toString(true);
        inst.sha256 = juce::String::repeatedString("0", 64);
        inst.expectedBytes = 4096;

        auto& manager = SoundLibraryDownloadManager::getInstance();
        manager.enqueue(inst);

        SoundDownloadSnapshot snapshot;
        for (int i = 0; i < 400; ++i) {
            snapshot = manager.snapshot(inst.id);
            if (snapshot.isFinished())
                break;
            juce::Thread::sleep(20);
        }

        check(snapshot.stage == SoundDownloadStage::Failed,
              "Download: a bad SHA-256 fails the transfer");
        check(!SoundLibraryStore::getInstance().cacheTmpDir().getChildFile(inst.id + ".part").existsAsFile(),
              "Download: a failed transfer leaves no .part file behind");
        check(!SoundLibraryStore::getInstance().isInstalled(inst.id),
              "Download: a failed transfer is never registered as installed");
        manager.clearFinished();
    }

    const auto stats = SoundLibraryArtwork::cacheStats();
    std::printf("  [INFO] sound library: %d instruments, %d artwork rasters (%.1f KB)\n",
                (int)items.size(), stats.rasters, (double)stats.rasterBytes / 1024.0);

    // ---- SoundFont 2 engine (TinySoundFont wrapper) ------------------------
    // Uses a real bank from the local library when one is installed; the check
    // is skipped (not failed) on a machine with nothing downloaded yet.
    {
        juce::File sf2;
        for (const auto& rec : SoundLibraryStore::getInstance().installed()) {
            const juce::File candidate(rec.primaryFile);
            if (candidate.hasFileExtension("sf2") && candidate.existsAsFile()) {
                sf2 = candidate;
                break;
            }
        }

        if (sf2.existsAsFile()) {
            SoundFontEngine engine;
            check(engine.load(sf2), "SoundFont: a real bank loads through tsf");
            check(engine.presetCount() > 0, "SoundFont: loaded bank exposes presets");

            // GM banks address presets by program number, so pick the first one
            // the bank actually answers to rather than assuming program 0.
            int firstProgram = -1;
            for (int p = 0; p < 128 && firstProgram < 0; ++p)
                if (engine.presetIndexFor(0, p) >= 0)
                    firstProgram = p;
            check(firstProgram >= 0, "SoundFont: bank 0 exposes at least one program");
            check(firstProgram < 0 || engine.selectPreset(0, firstProgram),
                  "SoundFont: an existing bank 0 / program is selectable");
            check(!engine.bankPresetName(0, firstProgram < 0 ? 0 : firstProgram).isEmpty(),
                  "SoundFont: the selected program reports a name");

            engine.setSampleRate(44100.0);
            juce::AudioBuffer<float> buffer(2, 4410);
            juce::MidiBuffer midi;
            midi.addEvent(juce::MidiMessage::noteOn(1, 60, (juce::uint8)100), 0);
            engine.render(buffer, midi);

            double sumSq = 0.0;
            bool anyNaN = false;
            for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
                for (int i = 0; i < buffer.getNumSamples(); ++i) {
                    const float s = buffer.getSample(ch, i);
                    if (!std::isfinite(s))
                        anyNaN = true;
                    sumSq += (double)s * s;
                }
            const double rms = std::sqrt(sumSq / (double)(buffer.getNumChannels() * buffer.getNumSamples()));
            check(!anyNaN, "SoundFont: rendered block contains no NaN/Inf");
            check(rms > 1.0e-4, "SoundFont: note-on renders audible audio");
            check(engine.activeVoiceCount() > 0, "SoundFont: voices are active after note-on");

            juce::MidiBuffer off;
            off.addEvent(juce::MidiMessage::noteOff(1, 60), 0);
            engine.render(buffer, off);
            juce::AudioBuffer<float> tail(2, 22050);
            engine.render(tail);
            double tailSumSq = 0.0;
            for (int ch = 0; ch < tail.getNumChannels(); ++ch)
                for (int i = 0; i < tail.getNumSamples(); ++i)
                    tailSumSq += (double)tail.getSample(ch, i) * tail.getSample(ch, i);
            const double tailRms = std::sqrt(tailSumSq / (double)(tail.getNumChannels() * tail.getNumSamples()));
            check(tailRms < rms, "SoundFont: note-off releases the voice (output decays)");

            // Verify pmod/imod filter modulation opens brightness on high velocity for MuseScore_General Bright Piano (0:1) if present
            const juce::File museScore("D:/FanfareSoundLibrary/Library/Banks/1ce2b5cb4c050c584f6f.sf2");
            if (museScore.existsAsFile()) {
                SoundFontEngine msEngine;
                if (msEngine.load(museScore) && msEngine.selectPreset(0, 1)) {
                    msEngine.setSampleRate(44100.0);
                    juce::AudioBuffer<float> hiBuf(2, 4410);
                    juce::MidiBuffer hiMidi;
                    hiMidi.addEvent(juce::MidiMessage::noteOn(1, 60, (juce::uint8)120), 0);
                    msEngine.render(hiBuf, hiMidi);
                    double hiEnergy = 0.0, totalEnergy = 0.0;
                    double prev = 0.0;
                    for (int i = 0; i < hiBuf.getNumSamples(); ++i) {
                        const double s = hiBuf.getSample(0, i);
                        const double hp = s - prev;
                        prev = s;
                        hiEnergy += hp * hp;
                        totalEnergy += s * s;
                    }
                    check(totalEnergy > 1.0e-5 && (hiEnergy / totalEnergy) > 0.02,
                          "SoundFont: pmod/imod filter modulation keeps Bright Grand Piano (0:1) bright at high velocity");
                }
            }
            engine.unload();
            check(!engine.isLoaded(), "SoundFont: unload releases the bank");
        } else {
            std::printf("  [SKIP] SoundFont engine checks (no .sf2 installed in the local library)\n");
        }
    }
}

// Hermetic checks for the built-in SoundFont chain slot, the artwork table and
// the permanent archive cache helpers. No network, no bank files, no writes
// into the user's app directory.
template <typename CheckFn>
void runSoundFontSlotTests(CheckFn&& check) {
    using namespace Fanfare;

    // ---- artwork table: the 14 embedded icons cover every catalog id --------
    {
        auto& catalog = SoundLibraryCatalog::getInstance();
        catalog.load();

        const auto ids = SoundLibraryArtwork::allIds();
        check(ids.size() >= 14, "Artwork: at least 14 icons are embedded");
        int resolved = 0, total = 0;
        for (const auto& inst : catalog.instruments()) {
            ++total;
            const auto plain = inst.artworkId.startsWith("icon_")
                                   ? inst.artworkId.substring(5)
                                   : inst.artworkId;
            if (SoundLibraryArtwork::svgSource(inst.artworkId).isNotEmpty() ||
                SoundLibraryArtwork::svgSource(plain).isNotEmpty())
                ++resolved;
        }
        check(total > 800, "Catalog: the embedded S-Group index is in (800+ instruments)");
        check(resolved == total,
              ("Artwork: every one of " + juce::String(total) +
               " catalog instruments resolves an artwork id")
                  .toRawUTF8());
        bool sgroupEntry = false;
        bool stubGone = true;
        for (const auto& inst : catalog.instruments()) {
            if (inst.id == "sgroup-RSB-501-d1-P1")
                sgroupEntry = inst.isRolandDisk() && inst.url.contains("sgroup.ca") &&
                              inst.sha256.startsWith("5ace6657");
            if (inst.id == "roland-s50-strings" || inst.id == "roland-w30-bass")
                stubGone = false;
        }
        check(sgroupEntry,
              "Sgroup embed: RSB-501 disk 1 / P1 present with the pinned mirror URL");
        check(stubGone, "Sgroup embed: the awaiting-mirror Roland stubs are replaced");
        for (const auto& wanted : {"piano_keys", "keys_organ", "keys_accordion",
                                   "electric_piano", "bass", "strings", "brass_winds",
                                   "synth_pad", "drums", "choir_vox", "fx", "guitar",
                                   "badge_roland", "badge_sf2"}) {
            bool found = false;
            for (const auto& id : ids)
                if (id == wanted) {
                    found = true;
                    break;
                }
            check(found, (juce::String("Artwork: id embedded: ") + wanted).toRawUTF8());
        }

        const auto sample = SoundLibraryArtwork::svgSource("icon_bass");
        check(sample.contains("viewBox=\"0 0 120 80\""), "Artwork: 3:2 120x80 viewBox");
        check(sample.contains("#FF7700") || sample.contains("#FFAA33"),
              "Artwork: sources paint with the theme tokens");
        check(!sample.containsIgnoreCase("<text") && !sample.containsIgnoreCase("<style") &&
                  !sample.containsIgnoreCase("foreignObject") && !sample.containsIgnoreCase("<filter"),
              "Artwork: sources stay inside the JUCE parser subset");

        // ---- per-category auto-FX recipes (s50-s550 plan D5) ----------------
        const auto piano = soundCategoryFxRecipe(SoundCategory::PianoKeys);
        check(piano.irReverb && juce::String(piano.irPresetId) == "builtin://wood_room" &&
                  std::abs(piano.irMix - 0.18f) < 1e-4f && !piano.chorus,
              "Auto-FX: piano & keys -> wood room IR, no chorus");
        const auto bass = soundCategoryFxRecipe(SoundCategory::Bass);
        check(!bass.irReverb && !bass.chorus && bass.lushReverbMix <= 0.0f,
              "Auto-FX: bass stays dry");
        const auto choir = soundCategoryFxRecipe(SoundCategory::ChoirVox);
        check(choir.irReverb && juce::String(choir.irPresetId) == "builtin://cathedral" &&
                  std::abs(choir.irMix - 0.35f) < 1e-4f && choir.chorus &&
                  std::abs(choir.chorusMix - 0.22f) < 1e-4f,
              "Auto-FX: choir & vox -> cathedral IR + chorus");
        const auto drums = soundCategoryFxRecipe(SoundCategory::DrumsPercussion);
        check(drums.irReverb && juce::String(drums.irPresetId) == "builtin://vintage_plate",
              "Auto-FX: drums -> vintage plate");
    }

    // ---- SoundFontProcessor: state round-trip and silent unloaded path ------
    {
        Fanfare::SoundFontProcessor proc;
        check(proc.macroId(0) != nullptr && juce::String(proc.macroId(0)) == "attack",
              "SoundFont slot: macro ids are stable");
        check(std::abs(proc.macroDefault("sustain") - 1.0f) < 1.0e-6f &&
                  std::abs(proc.macroDefault("attack") - 0.5f) < 1.0e-6f,
              "SoundFont slot: sustain defaults to keep-preset, others to neutral");

        // Heap-allocated: juce::var takes ownership of DynamicObject pointers.
        auto* state = new juce::DynamicObject();
        state->setProperty("path", ""); // no bank: everything below stays hermetic
        state->setProperty("bank", 3);
        state->setProperty("preset", 42);
        state->setProperty("attack", 0.25f);
        state->setProperty("decay", 0.4f);
        state->setProperty("sustain", 0.8f);
        state->setProperty("release", 0.6f);
        state->setProperty("cutoff", 0.7f);
        state->setProperty("resonance", 0.3f);
        state->setProperty("tuning", 0.65f);
        state->setProperty("gain", 0.9f);
        proc.applyState(juce::var(state));

        const auto saved = proc.getState();
        Fanfare::SoundFontProcessor restored;
        restored.applyState(saved);
        check(restored.bank.load() == 3 && restored.preset.load() == 42,
              "SoundFont slot: bank/preset survive a state round-trip");
        check(std::abs(restored.attack.load() - 0.25f) < 1.0e-6f &&
                  std::abs(restored.decay.load() - 0.4f) < 1.0e-6f &&
                  std::abs(restored.sustainLvl.load() - 0.8f) < 1.0e-6f &&
                  std::abs(restored.release.load() - 0.6f) < 1.0e-6f,
              "SoundFont slot: envelope macros survive a state round-trip");
        check(std::abs(restored.cutoff.load() - 0.7f) < 1.0e-6f &&
                  std::abs(restored.resonance.load() - 0.3f) < 1.0e-6f &&
                  std::abs(restored.tuning.load() - 0.65f) < 1.0e-6f &&
                  std::abs(restored.gain.load() - 0.9f) < 1.0e-6f,
              "SoundFont slot: filter/tuning/gain macros survive a state round-trip");
        check(!restored.isLoaded(), "SoundFont slot: no bank loaded when path is empty");

        juce::AudioBuffer<float> buffer(2, 256);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < 256; ++i)
                buffer.setSample(ch, i, 0.5f);
        juce::MidiBuffer midi;
        midi.addEvent(juce::MidiMessage::noteOn(1, 60, 0.9f), 0);
        restored.enabled.store(true);
        restored.processBlock(buffer, midi);
        bool silent = true;
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < 256; ++i)
                if (std::abs(buffer.getSample(ch, i)) > 1.0e-9f)
                    silent = false;
        check(silent, "SoundFont slot: processing without a bank renders silence");
        check(restored.ccMappableParams().size() == SoundFontProcessor::kTotalCcParams &&
                  restored.getCCForParam("cutoff") == 74 &&
                  restored.getCCForParam("gain") == 7 &&
                  restored.getCCForParam("partD_pan") == -1,
              "SoundFont slot: macro CC map is complete");
        restored.setCCForParam("partB_coarseTune", 21);
        juce::AudioBuffer<float> ccBuf(2, 64);
        ccBuf.clear();
        juce::MidiBuffer ccMidi;
        ccMidi.addEvent(juce::MidiMessage::controllerEvent(1, 21, 127), 0);
        restored.processBlock(ccBuf, ccMidi);
        check(std::abs(restored.partB.coarseTune.load() - 24.0f) < 0.1f,
              "SoundFont slot: MIDI Learn CC updates any SoundCart parameter in processBlock");

        // Part A + Part B + Coarse/Fine + Delay + 3-Band EQ state round-trip
        SoundFontProcessor dual;
        dual.coarseTune.store(12.0f);
        dual.fineTune.store(-15.0f);
        dual.partALevel.store(0.85f);
        dual.partAPan.store(-0.4f);
        dual.partALowNote.store(36);
        dual.partAHighNote.store(72);
        dual.partAVelocityCurve.store(2);
        dual.partAVelocitySense.store(0.65f);
        dual.delayMix.store(0.4f);
        dual.delayTimeMs.store(450.0f);
        dual.delayFeedback.store(0.55f);
        dual.eqLowFreq.store(140.0f);
        dual.eqLowGainDb.store(4.5f);
        dual.eqMidFreq.store(2200.0f);
        dual.eqMidGainDb.store(-3.0f);
        dual.eqHighFreq.store(8000.0f);
        dual.eqHighGainDb.store(5.0f);
        dual.partB.active.store(true);
        dual.partB.coarseTune.store(-12.0f);
        dual.partB.fineTune.store(20.0f);
        dual.partB.level.store(0.65f);
        dual.partB.pan.store(0.6f);
        dual.partB.lowNote.store(48);
        dual.partB.highNote.store(84);
        dual.partB.velocityCurve.store(1);
        dual.partB.velocitySense.store(0.35f);
        dual.partC.active.store(true);
        dual.partC.coarseTune.store(7.0f);
        dual.partC.level.store(0.55f);
        dual.partC.pan.store(-0.75f);
        dual.partC.lowNote.store(60);
        dual.partC.highNote.store(96);
        dual.partD.active.store(true);
        dual.partD.fineTune.store(-8.0f);
        dual.partD.level.store(0.45f);
        dual.partD.pan.store(0.85f);
        dual.partD.lowNote.store(72);
        dual.partD.highNote.store(108);
        dual.partA.active.store(false);
        SoundFontProcessor dualRestored;
        dualRestored.applyState(dual.getState());
        const auto nearEq = [](float a, float b) { return std::abs(a - b) < 1.0e-4f; };
        check(!dualRestored.partA.active.load() &&
                  dualRestored.partALowNote.load() == 36 &&
                  dualRestored.partAHighNote.load() == 72 &&
                  dualRestored.partAVelocityCurve.load() == 2 &&
                  nearEq(dualRestored.partAVelocitySense.load(), 0.65f) &&
                  nearEq(dualRestored.coarseTune.load(), 12.0f) &&
                  nearEq(dualRestored.fineTune.load(), -15.0f) &&
                  nearEq(dualRestored.partAPan.load(), -0.4f) &&
                  nearEq(dualRestored.delayMix.load(), 0.4f) &&
                  nearEq(dualRestored.delayTimeMs.load(), 450.0f) &&
                  nearEq(dualRestored.eqLowGainDb.load(), 4.5f) &&
                  nearEq(dualRestored.eqMidFreq.load(), 2200.0f) &&
                  nearEq(dualRestored.eqHighGainDb.load(), 5.0f) &&
                  dualRestored.partB.active.load() &&
                  dualRestored.partB.lowNote.load() == 48 &&
                  dualRestored.partB.highNote.load() == 84 &&
                  dualRestored.partB.velocityCurve.load() == 1 &&
                  nearEq(dualRestored.partB.velocitySense.load(), 0.35f) &&
                  nearEq(dualRestored.partB.coarseTune.load(), -12.0f) &&
                  nearEq(dualRestored.partB.fineTune.load(), 20.0f) &&
                  nearEq(dualRestored.partB.pan.load(), 0.6f) &&
                  dualRestored.partC.active.load() &&
                  dualRestored.partC.lowNote.load() == 60 &&
                  dualRestored.partC.highNote.load() == 96 &&
                  nearEq(dualRestored.partC.coarseTune.load(), 7.0f) &&
                  nearEq(dualRestored.partC.pan.load(), -0.75f) &&
                  dualRestored.partD.active.load() &&
                  dualRestored.partD.lowNote.load() == 72 &&
                  dualRestored.partD.highNote.load() == 108 &&
                  nearEq(dualRestored.partD.fineTune.load(), -8.0f) &&
                  nearEq(dualRestored.partD.pan.load(), 0.85f),
              "SoundFont slot: 4-Part (A/B/C/D), Key Ranges, Pan, Coarse/Fine tune, Delay, and 3-band EQ survive state round-trip");

        // Strip Preset serialization must preserve Quadra (isSoundFont + full soundFontState)
        SongSlot quadraStrip;
        quadraStrip.name = "Quadra Split";
        quadraStrip.chain.resize(1);
        quadraStrip.chain[0].isSoundFont = true;
        quadraStrip.chain[0].soundFontState = dual.getState();
        const auto quadraStripJson = RigSerializer::serializeStrip(quadraStrip);
        const auto tempQuadraStrip = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                         .getChildFile("fanfare_selftest_quadra_strip.json");
        tempQuadraStrip.deleteFile();
        tempQuadraStrip.replaceWithText(quadraStripJson);
        SongSlot quadraStripRestored;
        const bool quadraStripOk = RigSerializer::readStripFromFile(tempQuadraStrip, quadraStripRestored);
        tempQuadraStrip.deleteFile();
        SoundFontProcessor fromStrip;
        if (quadraStripOk && !quadraStripRestored.chain.empty())
            fromStrip.applyState(quadraStripRestored.chain[0].soundFontState);
        check(quadraStripOk && !quadraStripRestored.chain.empty() &&
                  quadraStripRestored.chain[0].isSoundFont &&
                  fromStrip.partALowNote.load() == 36 &&
                  fromStrip.partB.lowNote.load() == 48 &&
                  fromStrip.partC.highNote.load() == 96 &&
                  fromStrip.partD.highNote.load() == 108,
              "Strip Preset serialization preserves Quadra and all 4 part key ranges");

        // UserSoundPatchStore bankName + patchesForFile + removePatchesForFile
        const auto patchRoot = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                   .getChildFile("fanfare-user-patch-test");
        patchRoot.deleteRecursively();
        patchRoot.createDirectory();
        auto& upStore = UserSoundPatchStore::getInstance();
        upStore.refresh(patchRoot);
        UserSoundPatch u1;
        u1.name = "Warm Brass";
        u1.sf2Path = patchRoot.getChildFile("SGM.sf2").getFullPathName();
        u1.bankName = "SGM V2.01";
        u1.coarseTune = -12.0f;
        upStore.savePatch(u1);
        check(upStore.patchesForFile(u1.sf2Path).size() == 1 &&
                  upStore.patchesForFile(u1.sf2Path)[0].bankName == "SGM V2.01",
              "UserSoundPatchStore: tracks dependent patches by SF2 path and bankName");
        check(upStore.removePatchesForFile(u1.sf2Path) == 1 &&
                  upStore.patchesForFile(u1.sf2Path).empty(),
              "UserSoundPatchStore: removePatchesForFile cleans up dependent user patches");
        patchRoot.deleteRecursively();

        // UserSoundPatch round-trip: description, thumbnailId, leslieMix and MIDI Learn ccMap persist
        {
            const auto rtRoot = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                    .getChildFile("fanfare-user-patch-roundtrip");
            rtRoot.deleteRecursively();
            rtRoot.createDirectory();
            upStore.refresh(rtRoot);
            UserSoundPatch rt;
            rt.name = "Roundtrip Organ";
            rt.description = "Test description";
            rt.thumbnailId = "rock_b3";
            rt.leslieMix = 0.4f;
            rt.ccMap["leslieFast"] = 64;
            rt.sf2Path = rtRoot.getChildFile("organ.sf2").getFullPathName();
            upStore.savePatch(rt);
            upStore.refresh(rtRoot);
            juce::String savedId;
            for (const auto& p : upStore.patches())
                if (p.name == "Roundtrip Organ")
                    savedId = p.id;
            const auto loaded = upStore.findPatch(savedId);
            check(loaded.has_value() && loaded->description == "Test description" &&
                      loaded->thumbnailId == "rock_b3" && std::abs(loaded->leslieMix - 0.4f) < 1.0e-4f &&
                      loaded->ccMap.count("leslieFast") == 1 && loaded->ccMap.at("leslieFast") == 64,
                  "UserSoundPatch: description, thumbnailId, leslieMix and ccMap survive save/reload");

            bool hasRockB3 = false;
            juce::String rockId;
            for (const auto& p : upStore.patches())
                if (p.name == "Rock B3") {
                    hasRockB3 = true;
                    rockId = p.id;
                }
            check(hasRockB3, "UserSoundPatch: bundled patches merge into an empty library");
            upStore.removePatch(rockId);
            upStore.refresh(rtRoot);
            bool rockBack = false;
            for (const auto& p : upStore.patches())
                rockBack = rockBack || p.name == "Rock B3";
            check(!rockBack, "UserSoundPatch: a deleted bundled patch stays deleted after refresh");
            rtRoot.deleteRecursively();
        }

        // Bundled merge survives an ID collision (local patch reusing a bundled patch's id)
        {
            const auto colRoot = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                     .getChildFile("fanfare-user-patch-collision");
            colRoot.deleteRecursively();
            colRoot.createDirectory();
            colRoot.getChildFile(UserSoundPatchStore::kFileName)
                .replaceWithText(R"({"version":1,"patches":[{"id":"user_e8996e4110724f8c9b4bc8ccb31d75fd",)"
                                 R"("name":"Fanfare Pad","sf2Path":"","bank":0,"preset":0}]})");
            upStore.refresh(colRoot);
            int pads = 0;
            bool grand = false;
            for (const auto& p : upStore.patches()) {
                pads += p.name == "Fanfare Pad" ? 1 : 0;
                grand = grand || p.name == "Fanfare Grand (Chateau Piano)";
            }
            check(pads == 1 && grand,
                  "UserSoundPatch: bundled Fanfare Grand still appears when a local patch reuses its id");
            colRoot.deleteRecursively();
        }

        // Now Playing thumbnails: explicit mapping, whole-word keywords, no substring false hits
        {
            using namespace Fanfare::NowPlayingThumbs;
            check(resolvePresetId("Deep Bass").isEmpty() && resolvePresetId("Step Sequence").isEmpty(),
                  "Thumbs: 'ep' inside other words does not pick an electric piano photo");
            check(resolvePresetId("12 String Guitar").isEmpty(),
                  "Thumbs: guitar presets never get the orchestra photo");
            check(resolveUserPatchId({}, "Fanfare Pad", "synth_pads") == "fanfare_pad" &&
                      resolveUserPatchId({}, "Rock B3", "piano_keys") == "rock_b3",
                  "Thumbs: bundled patch names map to their own photos");
            check(resolveUserPatchId({}, "My Funky Clav", "piano_keys") == "stage_clavinet",
                  "Thumbs: keywords in a custom patch name beat the category fallback");
            check(resolveUserPatchId("phased_rhodes", "Anything", "bass") == "phased_rhodes",
                  "Thumbs: explicit thumbnailId wins");
            check(Fanfare::packThumbnailIdFor("Tyros Brass", "C:/Lib/bank-yamaha-tyros-4/patch.sf2") ==
                      "bank-yamaha-tyros-4",
                  "Thumbs: packThumbnailIdFor prioritizes loaded file path over title tokens");
            check(Fanfare::packThumbnailIdFor("Clean Guitar", "C:/Lib/bank-guitars-universal-v15/patch.sf2") ==
                      "bank-guitars-universal-v15" &&
                      Fanfare::packThumbnailIdFor("GM Bass", "C:/Lib/bank-sgm-sal-guit-bass-v13/patch.sf2") ==
                          "bank-sgm-sal-guit-bass-v13",
                  "Thumbs: packThumbnailIdFor recognizes SGM and Guitars Universal packs");
        }

        // Portable SF2 path resolution: generic "patch.sf2" never hijacks to the wrong installed pack
        {
            const auto portRoot = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                      .getChildFile("fanfare-portable-sf2-test");
            portRoot.deleteRecursively();
            const auto tyrosFile = portRoot.getChildFile("bank-yamaha-tyros-4").getChildFile("patch.sf2");
            const auto grandsFile = portRoot.getChildFile("bank-2grands-plus-v40").getChildFile("patch.sf2");
            tyrosFile.getParentDirectory().createDirectory();
            grandsFile.getParentDirectory().createDirectory();
            tyrosFile.replaceWithText("tyros");
            grandsFile.replaceWithText("2grands");

            std::vector<InstalledInstrument> fakeInstalled;
            {
                InstalledInstrument r;
                r.id = "bank-yamaha-tyros-4";
                r.name = "Yamaha Tyros 4";
                r.primaryFile = tyrosFile.getFullPathName();
                fakeInstalled.push_back(r);
            }
            {
                InstalledInstrument r;
                r.id = "bank-2grands-plus-v40";
                r.name = "2Grands Plus Instruments v4.0";
                r.primaryFile = grandsFile.getFullPathName();
                fakeInstalled.push_back(r);
            }

            // Case 1: missing path ending in bank-2grands-plus-v40\patch.sf2 (no catalogId)
            juce::String pathA = "Z:\\NonExistentLibrary\\Piano & Keys\\bank-2grands-plus-v40\\patch.sf2";
            UserSoundPatchStore::resolvePortableSf2Path(portRoot, {}, "2Grands Plus Instruments v4.0", pathA,
                                                        fakeInstalled);
            check(juce::File(pathA) == grandsFile,
                  "PortablePath: generic patch.sf2 resolves to bank-2grands-plus-v40, not first installed pack");

            // Case 2: explicit catalogId wins even when bankName is empty and path is generic
            juce::String pathB = "Z:\\Moved\\SomeFolder\\patch.sf2";
            UserSoundPatchStore::resolvePortableSf2Path(portRoot, "bank-2grands-plus-v40", {}, pathB, fakeInstalled);
            check(juce::File(pathB) == grandsFile,
                  "PortablePath: explicit catalogId resolves directly to the matching pack");

            // Case 3: legacy non-generic filename missing -> falls back to legacy bank-name catalogId
            juce::String pathC = "D:\\Missing\\2Grands-Plus-Instruments-bs16i-v4.0.sf2";
            UserSoundPatchStore::resolvePortableSf2Path(portRoot, {}, "2Grands-Plus-Instruments-bs16i-v4.0", pathC,
                                                        fakeInstalled);
            check(juce::File(pathC) == grandsFile,
                  "PortablePath: legacy bundled bank name maps cleanly to bank-2grands-plus-v40");

            // Case 4: catalogId persists through UserSoundPatch save/reload
            UserSoundPatch catPatch;
            catPatch.name = "CatalogId Roundtrip";
            catPatch.sf2Path = grandsFile.getFullPathName();
            catPatch.catalogId = "bank-2grands-plus-v40";
            catPatch.partBEnabled = true;
            catPatch.partBSf2Path = tyrosFile.getFullPathName();
            catPatch.partBCatalogId = "bank-yamaha-tyros-4";
            upStore.refresh(portRoot);
            upStore.savePatch(catPatch);
            upStore.refresh(portRoot);
            bool catOk = false;
            for (const auto& p : upStore.patches()) {
                if (p.name == "CatalogId Roundtrip")
                    catOk = (p.catalogId == "bank-2grands-plus-v40" && p.partBCatalogId == "bank-yamaha-tyros-4");
            }
            check(catOk, "UserSoundPatch: catalogId and partBCatalogId survive save/reload");

            portRoot.deleteRecursively();
        }

        // MIDI Learn: CC assignments reset to defaults so they never bleed between patches
        {
            SoundFontProcessor ccProc;
            ccProc.setCCForParam("leslieFast", 64);
            ccProc.setCCForParam("leslieMix", 20);
            ccProc.resetCCAssignmentsToDefaults();
            check(ccProc.getCCForParam("leslieFast") == SoundFontProcessor::defaultCCForParam("leslieFast") &&
                      ccProc.getCCForParam("leslieMix") == SoundFontProcessor::defaultCCForParam("leslieMix"),
                  "SoundFont: resetCCAssignmentsToDefaults clears learned CCs");
        }

        // Native SFZ engine (sfizz) playback test
        const auto sfzDir = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                .getChildFile("fanfare-sfz-engine-test");
        sfzDir.deleteRecursively();
        sfzDir.createDirectory();
        {
            juce::AudioBuffer<float> tone(1, 4410);
            for (int i = 0; i < 4410; ++i)
                tone.setSample(0, i, 0.4f * std::sin(2.0f * juce::MathConstants<float>::pi * 440.0f * i / 44100.0f));
            const auto wavFile = sfzDir.getChildFile("a4.wav");
            juce::WavAudioFormat wavFmt;
            if (auto out = std::unique_ptr<juce::FileOutputStream>(wavFile.createOutputStream())) {
                if (auto writer = std::unique_ptr<juce::AudioFormatWriter>(
                        wavFmt.createWriterFor(out.get(), 44100.0, 1, 16, {}, 0))) {
                    out.release();
                    writer->writeFromAudioSampleBuffer(tone, 0, 4410);
                }
            }
            const auto sfzFile = sfzDir.getChildFile("sine.sfz");
            sfzFile.replaceWithText("<region> sample=a4.wav key=69\n");

            SoundFontProcessor sfzProc;
            sfzProc.prepare(44100.0, 512);
            sfzProc.enabled.store(true);
            check(sfzProc.loadFile(sfzFile), "SfzEngine: loads .sfz file natively via sfizz");
            juce::AudioBuffer<float> sfzOut(2, 512);
            juce::MidiBuffer sfzMidi;
            sfzMidi.addEvent(juce::MidiMessage::noteOn(1, 69, (juce::uint8)100), 0);
            sfzProc.processBlock(sfzOut, sfzMidi);
            double sfzEnergy = 0.0;
            for (int i = 0; i < 512; ++i)
                sfzEnergy += sfzOut.getSample(0, i) * sfzOut.getSample(0, i);
            check(sfzEnergy > 1.0e-4 && sfzProc.activeVoiceCount() > 0,
                  "SfzEngine: note-on renders audible audio natively via sfizz");

            // Coarse tune moved while a key is held: the note-off must still release the voice
            const auto loopSfz = sfzDir.getChildFile("loop.sfz");
            loopSfz.replaceWithText("<region> sample=a4.wav lokey=0 hikey=127 pitch_keycenter=69 "
                                    "loop_mode=loop_continuous loop_start=0 loop_end=4000 ampeg_release=0.01\n");
            SoundFontProcessor tuneProc;
            tuneProc.prepare(44100.0, 512);
            tuneProc.enabled.store(true);
            if (tuneProc.loadFile(loopSfz)) {
                juce::AudioBuffer<float> tuneOut(2, 512);
                juce::MidiBuffer on;
                on.addEvent(juce::MidiMessage::noteOn(1, 60, (juce::uint8)100), 0);
                tuneProc.processBlock(tuneOut, on);
                tuneProc.coarseTune.store(7.0f);
                juce::MidiBuffer none;
                tuneProc.processBlock(tuneOut, none);
                juce::MidiBuffer off;
                off.addEvent(juce::MidiMessage::noteOff(1, 60), 0);
                tuneProc.processBlock(tuneOut, off);
                for (int b = 0; b < 40; ++b)
                    tuneProc.processBlock(tuneOut, none);
                check(tuneProc.activeVoiceCount() == 0,
                      "SoundFont: changing coarse tune while a key is held leaves no stuck note");
            } else {
                check(false, "SoundFont: coarse-tune stuck-note test could not load its looped SFZ");
            }
        }
        sfzDir.deleteRecursively();
    }

    // ---- permanent archive cache helpers ------------------------------------
    {
        const auto key = SoundLibraryDownloadManager::archiveCacheKey(
            "https://mirror.example.org/samples/Roland/S50/RSB-501/501_1.zip");
        check(key.length() == 20, "Archive cache: URL key is a 20-char digest");
        check(key == SoundLibraryDownloadManager::archiveCacheKey(
                         "https://mirror.example.org/samples/Roland/S50/RSB-501/501_1.zip"),
              "Archive cache: URL key is stable");
        check(key != SoundLibraryDownloadManager::archiveCacheKey(
                         "https://mirror.example.org/samples/Roland/S50/RSB-501/501_10.zip"),
              "Archive cache: different URLs map to different cache entries");

        const auto path = SoundLibraryDownloadManager::cachedArchivePath(
            "https://mirror.example.org/samples/501_1.zip?raw=1");
        check(path.getFileName().startsWith("501_1.zip-"),
              "Archive cache: cached file keeps a readable name");
        check(path.getParentDirectory() == SoundLibraryDownloadManager::archiveCacheDirectory(),
              "Archive cache: payloads live under archiveCacheDirectory");
    }

    // ---- sgroup scrape-format adapter ---------------------------------------
    {
        const char* sgroupSample = R"( {
          "source": "Test user-group archive",
          "source_url": "https://example.org/archive/",
          "license": "Freeware historical archive",
          "sets": [
            { "id": "TS-1", "series": "S50", "title": "Test Set",
              "disks": [
                { "index": 1, "title": "Test Disk", "zip": "t1.zip",
                  "url": "https://example.org/t1.zip",
                  "bytes": 609041, "sha256": "abc",
                  "patches": [ {"slot": "P1", "name": "Slappy Drum Kit"},
                               {"slot": "P3", "name": "Tenor Sax"} ] },
                { "index": 2, "title": "No Mirror Disk", "zip": "t2.zip",
                  "url": "", "sha256": "", "bytes": 1,
                  "patches": [ {"slot": "P1", "name": "Hidden"} ] }
              ] }
          ] } )";
        juce::String error;
        std::vector<SoundInstrument> parsed;
        check(SoundLibraryCatalog::parseSgroupDiskManifest(sgroupSample, parsed, error),
              "Sgroup adapter: scrape format parses");
        check(error.isEmpty(), "Sgroup adapter: no error on a well-formed manifest");
        check(parsed.size() == 2, "Sgroup adapter: one instrument per patch, disks without a mirror skipped");
        bool sawDrum = false, sawSax = false;
        for (const auto& inst : parsed) {
            if (inst.id == "sgroup-TS-1-d1-P1") {
                sawDrum = true;
                check(inst.category == SoundCategory::DrumsPercussion &&
                          inst.toneIndex == 0 && inst.url == "https://example.org/t1.zip" &&
                          inst.sha256 == "abc" && inst.artworkId == "icon_badge_roland",
                      "Sgroup adapter: P1 drum entry maps format/tone/artwork");
            }
            if (inst.id == "sgroup-TS-1-d1-P3") {
                sawSax = true;
                check(inst.toneIndex == 2 &&
                          inst.category == SoundCategory::BrassWinds,
                      "Sgroup adapter: slot number becomes the tone index");
            }
        }
        check(sawDrum && sawSax, "Sgroup adapter: expected instrument ids present");
    }

    // ---- ISO9660 member extraction (SoundFont CD images) ---------------------
    {
        // Synthesize a minimal ISO: PVD at LBA 16, root directory extent at
        // LBA 18 holding one file record TEST.SF2;1 whose data lives at LBA 20.
        const int sectorSize = 2048;
        const int imageSectors = 24;
        juce::MemoryBlock iso((std::size_t)(imageSectors * sectorSize), true);
        auto *bytes = static_cast<juce::uint8 *>(iso.getData());
        bytes[0x8000] = 1; // volume descriptor type: primary
        std::memcpy(bytes + 0x8001, "CD001", 5);
        auto *rootRec = bytes + 0x8000 + 156;
        rootRec[0] = 34;
        *reinterpret_cast<juce::uint32 *>(rootRec + 2) = 18;  // dir extent LBA
        *reinterpret_cast<juce::uint32 *>(rootRec + 10) = sectorSize;
        rootRec[25] = 2; // directory flag
        rootRec[32] = 1;
        rootRec[33] = 0; // root name byte
        auto *dirRec = bytes + 18 * sectorSize;
        const char memberName[] = "TEST.SF2;1";
        const int recLen = 33 + (int)sizeof(memberName) - 1;
        dirRec[0] = (juce::uint8)recLen;
        *reinterpret_cast<juce::uint32 *>(dirRec + 2) = 20; // file extent LBA
        *reinterpret_cast<juce::uint32 *>(dirRec + 10) = 6; // size
        dirRec[25] = 0;                                     // file flag
        dirRec[32] = (juce::uint8)(sizeof(memberName) - 1);
        std::memcpy(dirRec + 33, memberName, sizeof(memberName) - 1);
        std::memcpy(bytes + 20 * sectorSize, "RIFFxxxxsfbk", 12);

        auto fixture = juce::File::getSpecialLocation(juce::File::tempDirectory)
                           .getChildFile("fanfare_iso_fixture.iso");
        fixture.replaceWithData(iso.getData(), iso.getSize());

        check(Fanfare::fileLooksLikeIso(fixture), "ISO: CD001 magic detected");
        std::vector<Fanfare::IsoMemberInfo> members;
        juce::String isoError;
        check(Fanfare::collectIsoMembers(fixture, members, isoError) &&
                  members.size() == 1 && members[(size_t)0].name == "TEST.SF2",
              "ISO: directory walk finds the member");
        check(Fanfare::fileLooksLikeIso(fixture) &&
                  [&] {
                    juce::File extracted;
                    juce::String err;
                    return Fanfare::extractIsoSoundFont(fixture, "", fixture.getParentDirectory(),
                                                        extracted, err) &&
                           extracted.getSize() == 6 &&
                           extracted.loadFileAsString().startsWith("RIFF");
                  }(),
              "ISO: largest .sf2 member extracts correctly");
        fixture.getParentDirectory()
            .getChildFile("TEST.SF2")
            .deleteFile();
        fixture.deleteFile();
    }

    // ---- SFZ + WAV -> SF2 compile, then load through the real engine ---------
    {
        // Synthesize a two-region SFZ tree with sine-wave samples.
        auto tree = juce::File::getSpecialLocation(juce::File::tempDirectory)
                        .getChildFile("fanfare_sfz_fixture");
        tree.deleteRecursively();
        tree.createDirectory();

        auto writeSineWav = [&](const juce::String &name, double freq) {
            std::vector<juce::int16> pcm(4410); // 100 ms at 44.1 kHz
            for (std::size_t i = 0; i < pcm.size(); ++i)
                pcm[i] = (juce::int16)std::lround(
                    12000.0 * std::sin(2.0 * juce::MathConstants<double>::pi * freq *
                                       (double)i / 44100.0));
            juce::MemoryBlock wav;
            const juce::uint32 dataSize = (juce::uint32)(pcm.size() * 2);
            wav.setSize(44 + dataSize, true);
            auto *w = static_cast<juce::uint8 *>(wav.getData()); // AFTER setSize
            auto put = [&](juce::uint32 v, int at) {
                for (int i = 0; i < 4; ++i)
                    w[at + i] = (juce::uint8)((v >> (8 * i)) & 0xFF);
            };
            std::memcpy(w, "RIFF", 4);
            put(36 + dataSize, 4);
            std::memcpy(w + 8, "WAVEfmt ", 8);
            put(16, 16);
            w[20] = 1; // PCM
            w[22] = 1; // mono
            put(44100, 24);
            put(44100 * 2, 28);
            w[34] = 16; // bits
            std::memcpy(w + 36, "data", 4);
            put(dataSize, 40);
            for (std::size_t i = 0; i < pcm.size(); ++i) {
                w[44 + i * 2] = (juce::uint8)((juce::uint16)pcm[i] & 0xFF);
                w[45 + i * 2] = (juce::uint8)(((juce::uint16)pcm[i] >> 8) & 0xFF);
            }
            tree.getChildFile(name).replaceWithData(wav.getData(), wav.getSize());
        };
        writeSineWav("note60.wav", 261.63); // C4
        writeSineWav("note64.wav", 329.63); // E4

        tree.getChildFile("piano.sfz")
            .replaceWithText(
                "<control> default_path=\n"
                "<group> volume=-3\n"
                "<region> sample=note60.wav key=60\n"
                "<region> sample=note64.wav key=64\n");

        auto compiled = tree.getChildFile("compiled.sf2");
        juce::String compileError;
        const bool compiledOk = Fanfare::SfzSf2::compileSfzTreeToSf2(
            tree, compiled, "Selftest Piano", nullptr, compileError);
        check(compiledOk, ("SFZ compile: tree converts to an SF2 bank" +
                           (compiledOk ? juce::String() : " [" + compileError + "]"))
                              .toRawUTF8());
        check(compiled.getSize() > 2000, "SFZ compile: output bank is non-trivial");

        Fanfare::SoundFontEngine engine;
        check(engine.load(compiled), "SFZ compile: tsf loads the compiled bank");
        check(engine.presetCount() == 1, "SFZ compile: bank exposes one preset");
        juce::AudioBuffer<float> buffer(2, 4410);
        juce::MidiBuffer midi;
        midi.addEvent(juce::MidiMessage::noteOn(1, 60, 0.9f), 0);
        engine.render(buffer, midi);
        double sumSq = 0.0;
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            for (int i = 0; i < buffer.getNumSamples(); ++i)
                sumSq += (double)buffer.getSample(ch, i) * (double)buffer.getSample(ch, i);
        const double rms = std::sqrt(sumSq / (double)(buffer.getNumChannels() *
                                                      buffer.getNumSamples()));
        check(rms > 1.0e-3, "SFZ compile: compiled bank plays the mapped note");
        engine.unload();

        // ---- MD5 sanity against RFC 1321 vectors -----------------------------
        check(Fanfare::SoundLibraryMd5::hashHex("", 0) ==
                  "d41d8cd98f00b204e9800998ecf8427e",
              "MD5: empty-string vector");
        check(Fanfare::SoundLibraryMd5::hashHex("abc", 3) ==
                  "900150983cd24fb0d6963f7d28e17f72",
              "MD5: abc vector");
        tree.deleteRecursively();
    }

    // ---- Roland S-50/S-550 real layout + multi-zone SF2 compile --------------
    {
        auto workDir = juce::File::getSpecialLocation(juce::File::tempDirectory)
                           .getChildFile("fanfare_roland_sf2_fixture");
        workDir.deleteRecursively();
        workDir.createDirectory();

        auto packSine12Bit = [](juce::uint8* dst, int numSamples, double freqHz, double sr) {
            for (int i = 0; i + 1 < numSamples; i += 2) {
                const auto s0 = (juce::int16)std::lround(
                    1600.0 * std::sin(2.0 * juce::MathConstants<double>::pi * freqHz * (double)i / sr));
                const auto s1 = (juce::int16)std::lround(
                    1600.0 * std::sin(2.0 * juce::MathConstants<double>::pi * freqHz * (double)(i + 1) / sr));
                const auto a = (juce::uint16)(s0 & 0x0FFF);
                const auto b = (juce::uint16)(s1 & 0x0FFF);
                const size_t off = (size_t)(i / 2) * 3;
                dst[off + 0] = (juce::uint8)((a >> 4) & 0xFF);
                dst[off + 1] = (juce::uint8)(((a & 0x0F) << 4) | (b & 0x0F));
                dst[off + 2] = (juce::uint8)((b >> 4) & 0xFF);
            }
        };
        auto putU24BE = [](juce::uint8* dst, juce::uint32 v) {
            dst[0] = (juce::uint8)((v >> 16) & 0xFF);
            dst[1] = (juce::uint8)((v >> 8) & 0xFF);
            dst[2] = (juce::uint8)(v & 0xFF);
        };

        // Synthetic 737,280-byte S-50 .OUT disk image.
        juce::MemoryBlock s50(720 * 1024, true);
        auto* d = static_cast<juce::uint8*>(s50.getData());
        std::memcpy(d, "S-50 MT25A", 10);

        // Patch 0 at 0x0FC00 (512 B): maps MIDI 36..59 -> Tone 0, MIDI 60..84 -> Tone 1.
        auto* p0 = d + 0x0FC00;
        std::memcpy(p0, "E.Piano 1   ", 12);
        p0[0x0C] = 2;  // bend range
        p0[0x0E] = 0;  // Normal key mode
        p0[0x10] = 64; // vel threshold
        std::memset(p0 + 0x11, 0xFF, 109);
        std::memset(p0 + 0x7E, 0xFF, 109);
        for (int note = 36; note <= 59; ++note)
            p0[0x11 + (note - 12)] = 0;
        for (int note = 60; note <= 84; ++note)
            p0[0x11 + (note - 12)] = 1;

        // Tone 0 at 0x10E00 (128 B): Bank A, Seg 0, 30 kHz, root C3 (48), forward loop.
        auto* t0 = d + 0x10E00;
        std::memcpy(t0, "EP Low  ", 8);
        t0[0x0B] = 0;  // 30 kHz
        t0[0x0C] = 48; // C3
        t0[0x0D] = 0;  // Bank A
        t0[0x0E] = 0;  // Seg 0
        t0[0x0F] = 1;  // 1 segment
        putU24BE(t0 + 0x10, 0);
        putU24BE(t0 + 0x13, 6000);
        putU24BE(t0 + 0x16, 1000);
        t0[0x19] = 0;   // Forward loop
        t0[0x3E] = 127; // Level

        // Tone 1 at 0x10E80 (128 B): Bank A, Seg 1, 15 kHz, root C5 (72), forward loop.
        auto* t1 = d + 0x10E80;
        std::memcpy(t1, "EP High ", 8);
        t1[0x0B] = 1;  // 15 kHz
        t1[0x0C] = 72; // C5
        t1[0x0D] = 0;  // Bank A
        t1[0x0E] = 1;  // Seg 1
        t1[0x0F] = 1;  // 1 segment
        putU24BE(t1 + 0x10, 12288);
        putU24BE(t1 + 0x13, 12288 + 6000);
        putU24BE(t1 + 0x16, 12288 + 1000);
        t1[0x19] = 0;   // Forward loop
        t1[0x3E] = 120; // Level

        // Wave Bank A: Segment 0 at 0x12000, Segment 1 at 0x12000 + 18432 (0x16800).
        packSine12Bit(d + 0x12000, 6000, 220.0, 30000.0);
        packSine12Bit(d + 0x12000 + 18432, 6000, 523.25, 15000.0);

        const auto s50File = workDir.getChildFile("501_1.OUT");
        s50File.replaceWithData(s50.getData(), s50.getSize());

        RolandDiskExtractor::DiskImage parsed;
        juce::String err;
        check(RolandDiskExtractor::parseDiskImage(s50File, parsed, err) &&
                  !parsed.provisional && parsed.system == "S-50" &&
                  parsed.tones.size() == 2 && parsed.patches.size() == 1 &&
                  parsed.patches[0].name == "E.Piano 1",
              "Roland S-50: real 720 KB layout parses patches and tones with provisional=false");

        const auto outSf2 = workDir.getChildFile("epiano1.sf2");
        RolandDiskExtractor::Sf2CompileResult compiled;
        const bool ok = RolandDiskExtractor::compilePatchToSf2(s50File, 0, outSf2, compiled, err);
        check(ok && !compiled.provisional && compiled.zoneCount == 2 && compiled.sampleCount == 2 &&
                  outSf2.existsAsFile(),
              "Roland S-50: compilePatchToSf2 produces a 2-zone, 2-sample SF2 bank");

        auto renderNoteRms = [](SoundFontEngine& eng, int midiNote) {
            eng.allSoundOff();
            {
                juce::AudioBuffer<float> drain(2, 1024);
                eng.render(drain);
            }
            juce::AudioBuffer<float> buf(2, 4410);
            juce::MidiBuffer midi;
            midi.addEvent(juce::MidiMessage::noteOn(1, midiNote, 0.9f), 0);
            eng.render(buf, midi);
            double sumSq = 0.0;
            for (int ch = 0; ch < buf.getNumChannels(); ++ch)
                for (int i = 0; i < buf.getNumSamples(); ++i)
                    sumSq += (double)buf.getSample(ch, i) * (double)buf.getSample(ch, i);
            return std::sqrt(sumSq / (double)(buf.getNumChannels() * buf.getNumSamples()));
        };

        SoundFontEngine engine;
        check(engine.load(outSf2) && engine.presetCount() == 1,
              "Roland S-50 SF2: SoundFontEngine loads compiled bank with 1 preset");
        engine.setSampleRate(44100.0);
        check(renderNoteRms(engine, 48) > 1.0e-3,
              "Roland S-50 SF2: lower key zone (note 48) renders audio");
        check(renderNoteRms(engine, 72) > 1.0e-3,
              "Roland S-50 SF2: upper key zone (note 72) renders audio");
        check(renderNoteRms(engine, 24) < 1.0e-6,
              "Roland S-50 SF2: unmapped key (note 24) stays silent");
        engine.unload();

        // S-550 256-byte patch stride check: second patch lives at 0x0FC00 + 256.
        std::memcpy(d, "S550 MT25B", 10);
        auto* p1 = d + 0x0FC00 + 256;
        std::memcpy(p1, "Bass 1      ", 12);
        std::memset(p1 + 0x11, 0xFF, 109);
        std::memset(p1 + 0x7E, 0xFF, 109);
        for (int note = 36; note <= 60; ++note)
            p1[0x11 + (note - 12)] = 0;
        const auto s550File = workDir.getChildFile("5501_1.OUT");
        s550File.replaceWithData(s50.getData(), s50.getSize());
        RolandDiskExtractor::DiskImage parsed550;
        check(RolandDiskExtractor::parseDiskImage(s550File, parsed550, err) &&
                  !parsed550.provisional && parsed550.system == "S-550" &&
                  parsed550.patches.size() == 2 && parsed550.patches[1].name == "Bass 1",
              "Roland S-550: 256-byte patch stride parses multiple patches");

        workDir.deleteRecursively();
    }

    // ---- PKWARE Implode (ZIP Method 6) decompression ------------------------
    {
        // Encode a 42-byte payload ("ROLAND S-550 IMPLODE!" repeated twice) using
        // Method 6 (flags=0: 2 trees, 4K window, uniform 6-bit length/distance trees).
        const char* expectedStr = "ROLAND S-550 IMPLODE!ROLAND S-550 IMPLODE!";
        const size_t expectedLen = std::strlen(expectedStr);

        std::vector<juce::uint8> stream;
        // Uniform 6-bit Length tree (64 symbols = 4 runs of 16, bit length 6 -> 0xF5).
        stream.push_back(0x03);
        for (int i = 0; i < 4; ++i)
            stream.push_back(0xF5);
        // Uniform 6-bit Distance tree (64 symbols).
        stream.push_back(0x03);
        for (int i = 0; i < 4; ++i)
            stream.push_back(0xF5);

        juce::uint32 bitBuf = 0;
        int bitCount = 0;
        auto pushBits = [&](juce::uint32 val, int n) {
            bitBuf |= (val << bitCount);
            bitCount += n;
            while (bitCount >= 8) {
                stream.push_back((juce::uint8)(bitBuf & 0xFF));
                bitBuf >>= 8;
                bitCount -= 8;
            }
        };
        auto pushMsbBits = [&](juce::uint32 val, int n) {
            for (int i = n - 1; i >= 0; --i)
                pushBits((val >> i) & 1u, 1);
        };

        // 21 raw literal bytes.
        for (int i = 0; i < 21; ++i) {
            pushBits(1, 1);
            pushBits((juce::uint8)expectedStr[i], 8);
        }
        // Back-reference: distance = 21 (distLow = 20, distHigh = 0 -> code 63-0 = 63),
        // length = 21 (lenSym = 19 -> code 63-19 = 44).
        pushBits(0, 1);
        pushBits(20, 6);
        pushMsbBits(63, 6);
        pushMsbBits(44, 6);
        if (bitCount > 0)
            stream.push_back((juce::uint8)(bitBuf & 0xFF));

        std::vector<juce::uint8> decoded;
        juce::String explodeErr;
        const bool exploded = PkwareExplode::explode(stream.data(), stream.size(), 0,
                                                     expectedLen, decoded, explodeErr);
        check(exploded && decoded.size() == expectedLen &&
                  std::memcmp(decoded.data(), expectedStr, expectedLen) == 0,
              "PkwareExplode: decompresses a Method-6 stream with literals and back-reference");

        // Wrap the Method-6 stream in a minimal ZIP archive and extract via extractLargestDiskImage.
        auto zipWork = juce::File::getSpecialLocation(juce::File::tempDirectory)
                           .getChildFile("fanfare_implode_zip_fixture");
        zipWork.deleteRecursively();
        zipWork.createDirectory();

        const char* memberName = "5501_1.OUT";
        const juce::uint16 nameLen = (juce::uint16)std::strlen(memberName);
        const juce::uint32 crc =
            PkwareExplode::crc32(reinterpret_cast<const juce::uint8*>(expectedStr), expectedLen);

        std::vector<juce::uint8> zip;
        auto put16 = [&](juce::uint16 v) {
            zip.push_back((juce::uint8)(v & 0xFF));
            zip.push_back((juce::uint8)((v >> 8) & 0xFF));
        };
        auto put32 = [&](juce::uint32 v) {
            for (int i = 0; i < 4; ++i)
                zip.push_back((juce::uint8)((v >> (8 * i)) & 0xFF));
        };

        // Local File Header
        put32(0x04034B50u);
        put16(10);
        put16(0); // flags: 2 trees, 4K window
        put16(6); // method: Implode
        put16(0);
        put16(0);
        put32(crc);
        put32((juce::uint32)stream.size());
        put32((juce::uint32)expectedLen);
        put16(nameLen);
        put16(0);
        zip.insert(zip.end(), memberName, memberName + nameLen);
        zip.insert(zip.end(), stream.begin(), stream.end());

        // Central Directory File Header
        const juce::uint32 cdOffset = (juce::uint32)zip.size();
        put32(0x02014B50u);
        put16(10);
        put16(10);
        put16(0);
        put16(6);
        put16(0);
        put16(0);
        put32(crc);
        put32((juce::uint32)stream.size());
        put32((juce::uint32)expectedLen);
        put16(nameLen);
        put16(0);
        put16(0);
        put16(0);
        put16(0);
        put32(0);
        put32(0); // local header offset
        zip.insert(zip.end(), memberName, memberName + nameLen);
        const juce::uint32 cdSize = (juce::uint32)zip.size() - cdOffset;

        // End of Central Directory
        put32(0x06054B50u);
        put16(0);
        put16(0);
        put16(1);
        put16(1);
        put32(cdSize);
        put32(cdOffset);
        put16(0);

        const auto zipFile = zipWork.getChildFile("5501_1.zip");
        zipFile.replaceWithData(zip.data(), zip.size());
        juce::File extractedImg;
        const bool zipOk = PkwareExplode::extractLargestDiskImage(zipFile, zipWork, extractedImg, explodeErr);
        check(zipOk && extractedImg.getFileName() == "5501_1.OUT" &&
                  extractedImg.loadFileAsString() == expectedStr,
              "PkwareExplode: extracts a Method-6 .OUT member from a ZIP with CRC-32 verification");
        zipWork.deleteRecursively();
    }

    // Scale Harmony & Chord Trigger (Ripchord .rpc import + stuck-note proof release)
    {
        OctaveHarmonizer h;
        h.prepare(48000.0);
        // A Major diatonic 3rd below: E4 (64) -> C#4 (61), D4 (62) -> B3 (59)
        const int e4Harm = OctaveHarmonizer::computeHarmonyNote(64, 9, OctaveHarmonizer::ScaleMajor, -2, 0);
        const int d4Harm = OctaveHarmonizer::computeHarmonyNote(62, 9, OctaveHarmonizer::ScaleMajor, -2, 0);
        const int fixed4th = OctaveHarmonizer::computeHarmonyNote(64, 9, OctaveHarmonizer::ScaleMajor,
                                                                  OctaveHarmonizer::fixedSemisSpec(-5), 0);
        check(e4Harm == 61 && d4Harm == 59 && fixed4th == 59,
              "ScaleHarmony: A Major diatonic 3rds below & fixed -5 st compute exact notes");

        // Ripchord .rpc XML import + Chord Trigger playback + clean NoteOff release
        const juce::String rpcXml =
            "<ripchord><preset name=\"Test Pack\">"
            "<input note=\"48\"><chord name=\"Cmaj7\" notes=\"48;52;55;59\"/></input>"
            "</preset></ripchord>";
        juce::String presetName;
        int trigCount = 0;
        const bool okRpc = h.importRipchordXml(rpcXml, presetName, trigCount);
        check(okRpc && presetName == "Test Pack" && trigCount == 1 &&
              h.getChordForTrigger(48).size() == 4,
              "ChordTrigger: Ripchord (.rpc) XML parses trigger and 4-note chord");

        h.enabled.store(true);
        h.mode.store(OctaveHarmonizer::ModeChordTrigger);
        juce::MidiBuffer mb;
        mb.addEvent(juce::MidiMessage::noteOn(1, 48, (juce::uint8)100), 0);
        h.processBlock(mb, 256, nullptr, 0);
        int noteOns = 0;
        for (const auto meta : mb)
            if (meta.getMessage().isNoteOn()) ++noteOns;
        check(noteOns == 4, "ChordTrigger: pressing trigger note 48 emits all 4 chord NoteOns");

        // Even if the chord map is cleared while key 48 is held, NoteOff still releases all 4 notes!
        h.clearAllChords();
        juce::MidiBuffer mbOff;
        mbOff.addEvent(juce::MidiMessage::noteOff(1, 48), 0);
        h.processBlock(mbOff, 256, nullptr, 0);
        int noteOffs = 0;
        for (const auto meta : mbOff)
            if (meta.getMessage().isNoteOff()) ++noteOffs;
        check(noteOffs >= 4, "ChordTrigger: NoteOff releases all generated voices with zero stuck notes");
    }

    // StageSetupManager: alias resolution, 1-board collapse, per-device conditioning, JSON round-trip
    {
        const juce::TemporaryFile stageStore(".json");
        Fanfare::StageSetupManager sm(stageStore.getFile());

        juce::var testJson = juce::JSON::parse(R"({
            "version": 1,
            "activeSetupId": "s-1board",
            "globalAliases": ["Main Keys", "Upper Keys", "Control Surface"],
            "setups": [
                {
                    "id": "s-2board",
                    "name": "Cover Band 2-Board",
                    "description": "CK88 + KeyLab 61",
                    "artworkKey": "dual_rig",
                    "bindings": [
                        { "aliasName": "Main Keys", "physicalDeviceName": "Yamaha CK88" },
                        { "aliasName": "Upper Keys", "physicalDeviceName": "Arturia KeyLab 61" },
                        { "aliasName": "Control Surface", "physicalDeviceName": "nanoKONTROL2" }
                    ]
                },
                {
                    "id": "s-1board",
                    "name": "Solo 1-Board",
                    "description": "CK88 only",
                    "artworkKey": "single_board",
                    "bindings": [
                        { "aliasName": "Main Keys", "physicalDeviceName": "Yamaha CK88", "transposeSemis": 2, "invertSustain": true,
                          "ccRemaps": [ { "srcCC": 7, "dstCC": 11 } ] },
                        { "aliasName": "Upper Keys", "physicalDeviceName": "Yamaha CK88" },
                        { "aliasName": "Control Surface", "physicalDeviceName": "M-VAVE SMC-Mixer" }
                    ]
                }
            ]
        })");
        check(sm.fromJsonVar(testJson), "StageSetups: JSON loads cleanly");

        const auto rMain = sm.resolveDeviceName("@Main Keys");
        const auto rUpper = sm.resolveDeviceName("@Upper Keys");
        const auto rRaw = sm.resolveDeviceName("Legacy Raw Board");
        check(rMain.size() == 1 && rMain[0] == "Yamaha CK88" &&
              rUpper.size() == 1 && rUpper[0] == "Yamaha CK88" &&
              rRaw.size() == 1 && rRaw[0] == "Legacy Raw Board",
              "StageSetups: 1-board rig maps both @Main Keys and @Upper Keys to CK88; raw names pass through");

        const auto condNote = sm.conditionIncomingMidi("Yamaha CK88", juce::MidiMessage::noteOn(1, 60, (juce::uint8)90));
        const auto condSus  = sm.conditionIncomingMidi("Yamaha CK88", juce::MidiMessage::controllerEvent(1, 64, 127));
        const auto condCc   = sm.conditionIncomingMidi("Yamaha CK88", juce::MidiMessage::controllerEvent(1, 7, 80));
        bool didCond = false;
        (void)sm.conditionIncomingMidi("Yamaha CK88", juce::MidiMessage::noteOn(1, 60, (juce::uint8)90), &didCond);
        bool didNotCond = true;
        (void)sm.conditionIncomingMidi("Unrelated Board", juce::MidiMessage::noteOn(1, 60, (juce::uint8)90), &didNotCond);
        check(condNote.getNoteNumber() == 62 &&
              condSus.getControllerNumber() == 64 && condSus.getControllerValue() == 0 &&
              condCc.getControllerNumber() == 11 && condCc.getControllerValue() == 80 &&
              didCond && !didNotCond,
              "StageSetups: per-device transpose (+2), sustain invert, CC 7->11 remap & didCondition flag work");

        // Per-note transpose tracking: changing transpose to 0 while note 60 is held
        // must still emit NoteOff for 62 (the transposed note), preventing stuck notes!
        auto activeCopy = sm.getActiveSetup();
        for (auto& b : activeCopy.bindings)
            if (b.aliasName == "Main Keys") b.transposeSemis = 0;
        sm.updateSetup(activeCopy);
        const auto condOff = sm.conditionIncomingMidi("Yamaha CK88", juce::MidiMessage::noteOff(1, 60));
        check(condOff.getNoteNumber() == 62,
              "StageSetups: NoteOff uses transpose recorded at NoteOn (no stuck notes on mid-hold edit)");

        // Unassigned alias detection (fail-safe triggers All Inputs fallback in MainComponent)
        check(sm.isUnresolvedAlias("@Missing Role") && !sm.isUnresolvedAlias("Legacy Raw Board"),
              "StageSetups: unresolved aliases are flagged while raw physical names pass through");

        // Per-controller Velocity Curves (Linear / Soft / Hard / Max) + JSON round-trip
        check(Fanfare::applyVelocityCurve(64, Fanfare::VelocityCurve::Linear) == 64 &&
              Fanfare::applyVelocityCurve(64, Fanfare::VelocityCurve::Soft) > 64 &&
              Fanfare::applyVelocityCurve(64, Fanfare::VelocityCurve::Hard) < 64 &&
              Fanfare::applyVelocityCurve(1,  Fanfare::VelocityCurve::Hard) >= 1 &&
              Fanfare::applyVelocityCurve(12, Fanfare::VelocityCurve::Max) == 127 &&
              Fanfare::applyVelocityCurve(0,  Fanfare::VelocityCurve::Max) == 0,
              "StageSetups: velocity curve math shapes Note-On velocities and preserves vel 0 / >=1 floor");

        {
            auto vcSetup = sm.getActiveSetup();
            for (auto& b : vcSetup.bindings) {
                if (b.aliasName == "Main Keys") {
                    b.forceChannel = 0;
                    b.transposeSemis = 0;
                    b.invertSustain = false;
                    b.ccRemaps.clear();
                    b.velocityCurve = Fanfare::VelocityCurve::Soft;
                }
            }
            sm.updateSetup(vcSetup);
            bool didVelCond = false;
            const auto softOn = sm.conditionIncomingMidi(
                "Yamaha CK88", juce::MidiMessage::noteOn(1, 60, (juce::uint8)64), &didVelCond);
            const auto softZeroOff = sm.conditionIncomingMidi(
                "Yamaha CK88", juce::MidiMessage::noteOn(1, 60, (juce::uint8)0));
            check(didVelCond && softOn.isNoteOn() && softOn.getVelocity() > 64 &&
                  softZeroOff.getVelocity() == 0,
                  "StageSetups: velocity-curve-only binding activates conditioning and leaves Note-On vel 0 untouched");

            // Round-trip velocityCurve through JSON
            const auto exported = sm.toJsonVar();
            check(sm.fromJsonVar(exported), "StageSetups: JSON with velocityCurve reloads cleanly");
            bool foundSoft = false;
            for (const auto& b : sm.getActiveSetup().bindings)
                if (b.aliasName == "Main Keys" && b.velocityCurve == Fanfare::VelocityCurve::Soft)
                    foundSoft = true;
            check(foundSoft, "StageSetups: velocityCurve persists through JSON round-trip");
        }

        // SetupMidiTrigger 1-based PC display formatting with optional channel
        {
            SetupMidiTrigger pcOmni{true, 0, 0, false, false};
            SetupMidiTrigger pcCh{true, 41, 3, false, false};
            SetupMidiTrigger ccCh{false, 7, 2, false, false};
            check(pcOmni.toString() == "PC 1" &&
                  pcCh.toString() == "PC 42 ch3" &&
                  ccCh.toString() == "CC 7 ch2",
                  "SetupMidiTrigger: toString renders 1-based PC (1-128) and optional channel");
        }

        {
            using Fanfare::StageControl;
            using Fanfare::StageControlBinding;
            using Fanfare::StageControlEdge;
            using Fanfare::StageGesture;
            using Fanfare::MissingMidiRole;
            const juce::StringArray ports{"Yamaha CK88", "Arturia KeyLab 61", "nanoKONTROL2", "M-VAVE SMC-Mixer"};
            sm.setEnabledMidiSources(ports);
            sm.setActiveSetupById("s-2board");
            check(sm.resolveInputRoute("@Main Keys", ports).device == "Yamaha CK88"
                && sm.resolveInputRoute("@Upper Keys", ports).device == "Arturia KeyLab 61",
                "Stage MIDI: two keyboards resolve to independent roles");
            auto duplicate = ports;
            duplicate.add("Arturia KeyLab 61");
            check(sm.resolveInputRoute("@Upper Keys", duplicate).device.isEmpty(),
                "Stage MIDI: a duplicate display name cannot silently play both endpoints");
            auto setup = sm.getActiveSetup();
            for (auto& role : setup.bindings)
                if (role.aliasName == "Upper Keys")
                    role.missing = MissingMidiRole::mainKeys;
            sm.updateSetup(setup);
            auto unplugged = ports;
            unplugged.removeString("Arturia KeyLab 61");
            check(sm.resolveInputRoute("@Upper Keys", unplugged).device == "Yamaha CK88",
                "Stage MIDI: explicit missing Upper Keys fallback follows Main Keys");
            check(sm.resolveInputRoute("@Missing Role", ports).legacyAllInputs,
                "Stage MIDI: existing unresolved role retains legacy fallback");

            StageControlBinding fader{StageControl::foh, 1, "Control Surface", 16, 1};
            StageControlBinding mute{StageControl::mute, 1, "Control Surface", 37, 1, false, StageGesture::note};
            check(sm.setControl("s-2board", fader) && sm.setControl("s-2board", mute),
                "Stage MIDI: fader and note pad save in the shared setup");
            check(!sm.setSongControl("s-2board", {StageControl::iem, 1, "Control Surface", 16, 1}),
                "Stage MIDI: a song mapping cannot steal an unrelated shared command");

            int hits = 0;
            int lastValue = -1;
            bool wasSong = false;
            StageControlEdge lastEdge = StageControlEdge::none;
            const auto accept = [&](const auto& binding, int value, StageControlEdge edge) {
                ++hits;
                lastValue = value;
                wasSong = binding.songScoped;
                lastEdge = edge;
                return true;
            };
            const auto cc = [&](const juce::String& device, int number, int value, int channel = 1) {
                return sm.dispatchControl(device, juce::MidiMessage::controllerEvent(channel, number, value),
                    juce::MidiMessage::controllerEvent(7, 90, value), accept);
            };
            check(cc("nanoKONTROL2", 16, 65) && lastValue == 65 && !wasSong
                && !cc("Arturia KeyLab 61", 16, 80) && !cc("nanoKONTROL2", 16, 80, 2),
                "Stage MIDI: raw CC and exact source/channel match while the same keyboard CC is forwarded");
            fader.cc = 17;
            check(sm.setSongControl("s-2board", fader) && !cc("nanoKONTROL2", 16, 66)
                && cc("nanoKONTROL2", 17, 67) && wasSong,
                "Stage MIDI: song assignment wins for the target");
            auto song = juce::JSON::parse(R"({"version":2,"channels":[{"name":"Monitor In"},{"name":"Keys"}]})");
            song.getDynamicObject()->setProperty("stageControlOverrides", sm.exportSongControls());
            Fanfare::Song typed;
            check(Fanfare::RigSerializer::varToSong(song, typed)
                && Fanfare::RigSerializer::songToVar(typed).getProperty("stageControlOverrides", {}).size() == 1,
                "Stage MIDI: song overrides round-trip through the song serializer");
            const auto snapshot = sm.exportSongControls();
            fader.cc = -1;
            fader.disabled = true;
            check(sm.setSongControl("s-2board", fader) && !cc("nanoKONTROL2", 16, 68),
                "Stage MIDI: explicit disable suppresses inheritance");
            sm.loadSongControls({});
            check(cc("nanoKONTROL2", 16, 69) && !wasSong,
                "Stage MIDI: song with no overrides inherits the shared fader");
            sm.loadSongControls(snapshot);
            check(cc("nanoKONTROL2", 17, 70) && wasSong,
                "Stage MIDI: reopening the song restores its override");
            sm.loadSongControls({});

            const auto on = juce::MidiMessage::noteOn(1, 37, static_cast<juce::uint8>(100));
            const auto off = juce::MidiMessage::noteOff(1, 37);
            const auto conditioned = juce::MidiMessage::noteOn(7, 39, static_cast<juce::uint8>(100));
            check(sm.dispatchNote("nanoKONTROL2", "test-nano", on, conditioned, accept)
                && lastEdge == StageControlEdge::press, "Stage MIDI: stage pad uses raw note before conditioning");
            const int pressed = hits;
            check(sm.dispatchNote("nanoKONTROL2", "test-nano", on, conditioned, accept) && hits == pressed,
                "Stage MIDI: repeated pad note is consumed without another toggle");
            sm.setActiveSetupById("s-1board");
            check(!sm.dispatchNote("Arturia KeyLab 61", "test-keys", off, off, accept)
                && sm.dispatchNote("nanoKONTROL2", "test-nano", off, off, accept) && hits == pressed,
                "Stage MIDI: only the original endpoint owns the note release after a rig change");
            check(sm.resolveInputRoute("@Upper Keys", ports).device == "Yamaha CK88",
                "Stage MIDI: both roles map to the same keyboard in the one-board setup");

            check(sm.setControl("s-1board", {StageControl::click, -1, "Control Surface", 44, 0, true})
                && cc("M-VAVE SMC-Mixer", 44, 100, 1) && lastEdge == StageControlEdge::press
                && cc("M-VAVE SMC-Mixer", 44, 100, 2) && lastEdge == StageControlEdge::press
                && cc("M-VAVE SMC-Mixer", 44, 30, 1) && lastEdge == StageControlEdge::release,
                "Stage MIDI: Follow CC edges stay independent across channels");
            const auto persisted = sm.toJsonVar();
            check(sm.fromJsonVar(persisted) && sm.getControl(StageControl::click, -1)->rawInput,
                "Stage MIDI: new shared bindings preserve raw input policy on restart");
            sm.setEnabledMidiSources({});
            check(!cc("M-VAVE SMC-Mixer", 44, 100), "Stage MIDI: a missing device does not leave an active command");

            // Regression #1: Reverting a disabled shared mapping cannot re-expose a collision
            sm.setActiveSetupById("s-2board");
            sm.setEnabledMidiSources({"nanoKONTROL2", "M-VAVE SMC-Mixer"});
            sm.loadSongControls({});
            const StageControlBinding sharedFoh22{StageControl::foh, 1, "Control Surface", 22, 1, false, StageGesture::cc, false, true};
            check(sm.setControl("s-2board", sharedFoh22),
                "Stage MIDI regression: assign shared CC 22 to Strip 1 FOH");
            StageControlBinding disableFoh{StageControl::foh, 1};
            disableFoh.disabled = true;
            check(sm.setSongControl("s-2board", disableFoh),
                "Stage MIDI regression: disable Strip 1 FOH in current song");
            const StageControlBinding songMute22{StageControl::mute, 2, "Control Surface", 22, 1, false, StageGesture::cc, false, true};
            check(sm.setSongControl("s-2board", songMute22),
                "Stage MIDI regression: reuse CC 22 for song-local Strip 2 Mute while Strip 1 FOH is disabled");
            StageControlBinding revertFoh{StageControl::foh, 1};
            revertFoh.disabled = false;
            check(!sm.setSongControl("s-2board", revertFoh),
                "Stage MIDI regression: reverting disabled Strip 1 FOH is rejected while CC 22 collides with Strip 2 Mute");
            StageControlBinding clearMute2{StageControl::mute, 2};
            check(sm.setSongControl("s-2board", clearMute2) && sm.setSongControl("s-2board", revertFoh),
                "Stage MIDI regression: reverting Strip 1 FOH succeeds once the colliding song override is cleared");

            // Regression #1b: Collapsing two controller roles onto one physical device flags collision
            check(sm.addGlobalAlias("Second Faders"), "Stage MIDI regression: add second role");
            auto collapsed = sm.getActiveSetup();
            for (auto& b : collapsed.bindings)
                if (b.aliasName == "Second Faders") b.physicalDeviceName = "M-VAVE SMC-Mixer";
            sm.updateSetup(collapsed);
            const StageControlBinding secondRole22{StageControl::mute, 3, "Second Faders", 22, 1, false, StageGesture::cc, false, true};
            check(sm.setControl("s-2board", secondRole22),
                "Stage MIDI regression: learn CC 22 on separate physical device");
            collapsed = sm.getActiveSetup();
            for (auto& b : collapsed.bindings)
                if (b.aliasName == "Second Faders") b.physicalDeviceName = "nanoKONTROL2";
            sm.updateSetup(collapsed);
            check(sm.hasControlCollision(StageControl::foh, 1, false)
                  && sm.hasControlCollision(StageControl::mute, 3, false),
                "Stage MIDI regression: collapsing two roles onto one device surfaces collision on both bindings");
            // Clean up the intentional collision and temporary role before subsequent binding tests.
            check(sm.setControl("s-2board", StageControlBinding{StageControl::mute, 3}),
                "Stage MIDI regression: clear colliding binding after verifying collision detection");
            check(sm.removeGlobalAlias("Second Faders"),
                "Stage MIDI regression: remove temporary Second Faders role");

            // Regression (Mistral P1): Two simultaneous pre-existing collision pairs must NEVER
            // freeze the mapping table (removing one colliding binding or editing an unrelated one works).
            {
                check(sm.addGlobalAlias("Dup A") && sm.addGlobalAlias("Dup B"),
                    "Stage MIDI regression: add Dup A / Dup B roles");
                auto twoRole = sm.getActiveSetup();
                for (auto& b : twoRole.bindings) {
                    if (b.aliasName == "Dup A") b.physicalDeviceName = "nanoKONTROL2";
                    else if (b.aliasName == "Dup B") b.physicalDeviceName = "M-VAVE SMC-Mixer";
                }
                sm.updateSetup(twoRole);
                check(sm.setControl("s-2board", {StageControl::foh, 5, "Dup A", 50, 1, false, StageGesture::cc, false, true})
                      && sm.setControl("s-2board", {StageControl::foh, 6, "Dup B", 50, 1, false, StageGesture::cc, false, true})
                      && sm.setControl("s-2board", {StageControl::mute, 5, "Dup A", 51, 1, false, StageGesture::cc, false, true})
                      && sm.setControl("s-2board", {StageControl::mute, 6, "Dup B", 51, 1, false, StageGesture::cc, false, true}),
                    "Stage MIDI regression: bind two pairs on separate physical devices");
                // Collapse Dup B onto nanoKONTROL2 -> BOTH pairs (50 and 51) now collide simultaneously!
                twoRole = sm.getActiveSetup();
                for (auto& b : twoRole.bindings)
                    if (b.aliasName == "Dup B") b.physicalDeviceName = "nanoKONTROL2";
                sm.updateSetup(twoRole);
                check(sm.hasControlCollision(StageControl::foh, 5, false)
                      && sm.hasControlCollision(StageControl::mute, 5, false),
                    "Stage MIDI regression: both collapsed pairs report collisions");
                // Editing an unrelated target and removing one colliding binding must BOTH succeed!
                check(sm.setControl("s-2board", {StageControl::iem, 7, "Dup A", 52, 1, false, StageGesture::cc, false, true}),
                    "Stage MIDI regression: unrelated binding still succeeds despite two pre-existing collision pairs");
                check(sm.setControl("s-2board", StageControlBinding{StageControl::foh, 6})
                      && !sm.hasControlCollision(StageControl::foh, 5, false)
                      && sm.hasControlCollision(StageControl::mute, 5, false),
                    "Stage MIDI regression: removing one colliding binding succeeds without getting blocked by the second pair");
                check(sm.setControl("s-2board", StageControlBinding{StageControl::mute, 6})
                      && sm.setControl("s-2board", StageControlBinding{StageControl::foh, 5})
                      && sm.setControl("s-2board", StageControlBinding{StageControl::mute, 5})
                      && sm.setControl("s-2board", StageControlBinding{StageControl::iem, 7})
                      && sm.removeGlobalAlias("Dup A") && sm.removeGlobalAlias("Dup B"),
                    "Stage MIDI regression: clean up Dup A / Dup B test bindings and roles");
            }

            // Regression (Mistral P2): getSongSuppressMaskForStrip only suppresses legacy CCs when
            // the song override is disabled (muted) OR its role resolves to an enabled device.
            {
                check(sm.addGlobalAlias("Maybe Surface"), "Stage MIDI regression: add Maybe Surface role");
                auto s = sm.getActiveSetup();
                for (auto& b : s.bindings)
                    if (b.aliasName == "Maybe Surface") b.physicalDeviceName = "nanoKONTROL2";
                sm.updateSetup(s);
                check(sm.setSongControl("s-2board", {StageControl::foh, 8, "Maybe Surface", 60, 1, false, StageGesture::cc, false, true}),
                    "Stage MIDI regression: assign song override on Maybe Surface");
                check((sm.getSongSuppressMaskForStrip(8) & 1u) != 0,
                    "Stage MIDI regression: resolved active song override suppresses legacy FOH CC");
                // Unassign Maybe Surface (like moving to Setup B where that controller does not exist)
                s = sm.getActiveSetup();
                for (auto& b : s.bindings)
                    if (b.aliasName == "Maybe Surface") b.physicalDeviceName.clear();
                sm.updateSetup(s);
                check((sm.getSongSuppressMaskForStrip(8) & 1u) == 0,
                    "Stage MIDI regression: unassigned song override does NOT suppress legacy FOH CC");
                // Explicitly disabled (muted) override ALWAYS suppresses legacy FOH CC even without a role
                StageControlBinding muteFoh8{StageControl::foh, 8};
                muteFoh8.disabled = true;
                check(sm.setSongControl("s-2board", muteFoh8) && (sm.getSongSuppressMaskForStrip(8) & 1u) != 0,
                    "Stage MIDI regression: explicitly muted song override always suppresses legacy FOH CC");
                check(sm.setSongControl("s-2board", StageControlBinding{StageControl::foh, 8})
                      && sm.removeGlobalAlias("Maybe Surface"),
                    "Stage MIDI regression: clean up Maybe Surface test role");
            }

            // Regression #2: removeGlobalAlias immediately invalidates the live control dispatch cache
            check(sm.addGlobalAlias("Temp Pad"), "Stage MIDI regression: add Temp Pad role");
            auto withTemp = sm.getActiveSetup();
            for (auto& b : withTemp.bindings)
                if (b.aliasName == "Temp Pad") b.physicalDeviceName = "M-VAVE SMC-Mixer";
            sm.updateSetup(withTemp);
            const StageControlBinding tempFoh{StageControl::foh, 4, "Temp Pad", 27, 1, false, StageGesture::cc, false, true};
            check(sm.setControl("s-2board", tempFoh) && cc("M-VAVE SMC-Mixer", 27, 90),
                "Stage MIDI regression: Temp Pad binding dispatches before role removal");
            check(sm.removeGlobalAlias("Temp Pad") && !cc("M-VAVE SMC-Mixer", 27, 90),
                "Stage MIDI regression: removing a global role immediately stops its hardware dispatch");

            // Regression #12: Disconnecting a controller while holding a pad retires heldNotes
            const StageControlBinding noteClick{StageControl::click, -1, "Control Surface", 36, 1, false, StageGesture::note, false, true};
            check(sm.setControl("s-2board", noteClick),
                "Stage MIDI regression: bind Note 36 to Click");
            auto dispatchNoteOn = [&](const juce::String& dev, const juce::String& ep, int noteNum) {
                int hits = 0;
                const auto msg = juce::MidiMessage::noteOn(1, noteNum, (juce::uint8)100);
                sm.dispatchNote(dev, ep, msg, msg, [&](const StageControlBinding&, int, Fanfare::StageControlEdge) {
                    ++hits;
                    return true;
                });
                return hits;
            };
            check(dispatchNoteOn("nanoKONTROL2", "ep-nk2", 36) == 1,
                "Stage MIDI regression: initial Note On triggers Click");
            check(dispatchNoteOn("nanoKONTROL2", "ep-nk2", 36) == 0,
                "Stage MIDI regression: held Note On repeat is suppressed");
            sm.setEnabledMidiSources({});
            sm.setEnabledMidiSources({"nanoKONTROL2"});
            check(dispatchNoteOn("nanoKONTROL2", "ep-nk2", 36) == 1,
                "Stage MIDI regression: first Note On after disconnect/reconnect fires cleanly");

            // Regression #4: Unwritable settings destination rolls back shared mutation & reports write failure.
            // The settings path's parent directory is a regular file, so no settings file can
            // ever be created beneath it on any platform. (An earlier version pointed the
            // settings path at an existing empty directory, which only fails on Windows/macOS:
            // JUCE's POSIX replaceWithText deletes an empty target directory via remove() and
            // recreates it as a regular file, so the write silently succeeds on Linux.)
            const juce::File blockerFile = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                               .getNonexistentChildFile("fanfare_unwritable_blocker", ".tmp");
            check(blockerFile.replaceWithText("blocker"),
                  "Stage MIDI regression: create blocking file as unwritable target");
            const juce::File unwritablePath = blockerFile.getChildFile("stage_settings.json");
            {
                Fanfare::StageSetupManager unwritableSm(unwritablePath);
                const auto activeId = unwritableSm.getActiveSetupId();
                auto setup = unwritableSm.getActiveSetup();
                setup.bindings[0].physicalDeviceName = "nanoKONTROL2";
                unwritableSm.updateSetup(setup);
                unwritableSm.setEnabledMidiSources({"nanoKONTROL2"});
                const StageControlBinding doomed{StageControl::foh, 1, setup.bindings[0].aliasName, 21, 1, false, StageGesture::cc, false, true};
                check(!unwritableSm.setControl(activeId, doomed)
                      && unwritableSm.didLastSaveFail()
                      && !unwritableSm.getControl(StageControl::foh, 1).has_value(),
                    "Stage MIDI regression: failed Stage Setup write rolls back in-memory binding and sets didLastSaveFail");
            }
            blockerFile.deleteFile();

            // Regression P3: Fresh default Stage Setup seeds roles as MissingMidiRole::unassigned
            {
                const juce::File freshPath = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                                 .getNonexistentChildFile("fanfare_fresh_stage_setup", ".json");
                Fanfare::StageSetupManager freshSm(freshPath);
                const auto defSetup = freshSm.getActiveSetup();
                const bool allUnassigned = !defSetup.bindings.empty() && std::all_of(
                    defSetup.bindings.begin(), defSetup.bindings.end(),
                    [](const Fanfare::DeviceAliasBinding& b) {
                        return b.missing == Fanfare::MissingMidiRole::unassigned;
                    });
                check(allUnassigned,
                    "Stage Setup regression: fresh default installation seeds roles with MissingMidiRole::unassigned");
            }

            // Regression #6: Song-local Stage suppress mask blocks resurrected legacy CC & selective snapshot clear
            {
                FanfareEngine snapEng;
                auto* s1 = snapEng.getSlot(1);
                s1->setFohCC(7);
                snapEng.saveCurrentStateToScene(0);
                snapEng.createNewScene("Snap 2");
                s1->setFohCC(7);
                snapEng.saveCurrentStateToScene(1);
                snapEng.createNewScene("Snap 3");
                s1->setFohCC(11); // distinct snapshot-specific legacy CC
                snapEng.saveCurrentStateToScene(2);
                snapEng.loadScene(0);

                // Suppress FOH via song-local Stage override/mute mask and recall Snap 2
                s1->setStageControlSuppressMask(1u);
                snapEng.loadScene(1);
                s1->setFohLevel(0.25f);
                juce::MidiBuffer cc7Buf;
                cc7Buf.addEvent(juce::MidiMessage::controllerEvent(1, 7, 127), 0);
                bool consumedCCs[128]{};
                s1->applyCCMappings(cc7Buf, consumedCCs);
                check(std::abs(s1->getFohLevel() - 0.25f) < 0.01f,
                    "Stage MIDI regression: song-local Stage suppress mask blocks legacy fohCC even after snapshot recall");

                // Selective snapshot migration clears CC 7 across Snap 1 & Snap 2 while preserving distinct CC 11 in Snap 3
                s1->setStageControlSuppressMask(0u);
                snapEng.clearLegacyMixerCCAcrossSnapshots(1, 0, 7);
                snapEng.loadScene(0);
                const int ccSnap1 = s1->getFohCC();
                snapEng.loadScene(1);
                const int ccSnap2 = s1->getFohCC();
                snapEng.loadScene(2);
                const int ccSnap3 = s1->getFohCC();
                check(ccSnap1 == -1 && ccSnap2 == -1 && ccSnap3 == 11,
                    "Stage MIDI regression: clearLegacyMixerCCAcrossSnapshots clears matching legacy CC across snapshots and preserves distinct snapshot CCs");
            }
        }

        const juce::TemporaryFile singleFile(".json");
        const juce::TemporaryFile libraryFile(".json");
        const juce::TemporaryFile destinationStore(".json");
        Fanfare::StageSetupManager destination(destinationStore.getFile());
        check(destination.fromJsonVar(testJson) && sm.addGlobalAlias("Tour Faders"),
            "Stage Setup transfer: destination and source can have different roles");
        const auto originalActive = destination.getActiveSetupId();
        auto audioProfile = sm.getAllSetups().front();
        audioProfile.audio.includeAudio = true;
        audioProfile.audio.outputDeviceName = "Stage Interface";
        sm.updateSetup(audioProfile);
        const auto sourceSetups = sm.getAllSetups();
        const auto& source = sourceSetups.front();
        check(!source.controls.empty() && sm.exportSetupToFile(source.id, singleFile.getFile()),
            "Stage Setup transfer: export the selected setup with shared controls");
        const auto importedId = destination.importSetupFromFile(singleFile.getFile());
        const auto afterImport = destination.getAllSetups();
        check(importedId.isNotEmpty() && importedId != source.id
            && destination.getActiveSetupId() == originalActive
            && afterImport.size() == 3 && afterImport[0].id == "s-2board"
            && afterImport[0].name == "Cover Band 2-Board" && afterImport[1].id == "s-1board"
            && afterImport.back().name == "Cover Band 2-Board (2)",
            "Stage Setup transfer: a colliding import adds a copy and keeps the destination active");
        check(sm.exportToFile(libraryFile.getFile())
            && destination.importSetupFromFile(libraryFile.getFile()).isEmpty()
            && !destination.importFromFile(singleFile.getFile())
            && destination.getAllSetups().size() == afterImport.size(),
            "Stage Setup transfer: single and full-library imports reject each other's files");
        Fanfare::StageSetupManager reopened(destinationStore.getFile());
        const auto savedSetups = reopened.getAllSetups();
        const auto& copied = savedSetups.back();
        const auto knownRole = std::find_if(copied.bindings.begin(), copied.bindings.end(), [](const auto& b) {
            return b.aliasName == "Control Surface" && b.physicalDeviceName == "nanoKONTROL2";
        });
        const auto& destinationRoles = savedSetups.front().bindings;
        check(reopened.getActiveSetupId() == originalActive && copied.id == importedId
            && knownRole != copied.bindings.end() && !copied.controls.empty() && !source.controls.empty()
            && copied.audio.includeAudio && copied.audio.outputDeviceName == "Stage Interface"
            && copied.controls.front().cc == source.controls.front().cc
            && copied.controls.front().targets(source.controls.front())
            && std::any_of(destinationRoles.begin(), destinationRoles.end(), [](const auto& b) {
                return b.aliasName == "Tour Faders" && b.physicalDeviceName.isEmpty()
                    && b.missing == Fanfare::MissingMidiRole::unassigned;
            }), "Stage Setup transfer: restart preserves controls and leaves new roles unassigned in other setups");
    }

    // Master MIDI Clock Engine: TapTempoTracker, MidiClockInTracker, MidiClockOutGenerator
    {
        Fanfare::TapTempoTracker tap;
        check(!tap.registerTap(1000.0).has_value(), "MidiClock: first tap seeds window without BPM");
        auto b1 = tap.registerTap(1500.0); // 500ms -> 120 BPM
        auto b2 = tap.registerTap(2000.0);
        auto b3 = tap.registerTap(2500.0);
        check(b1.has_value() && std::abs(*b1 - 120.0) < 0.1 &&
              b2.has_value() && std::abs(*b2 - 120.0) < 0.1 &&
              b3.has_value() && std::abs(*b3 - 120.0) < 0.1,
              "MidiClock: TapTempoTracker averages steady 120 BPM taps");
        // Bounce guard (< 220ms) ignored
        check(!tap.registerTap(2600.0).has_value(), "MidiClock: TapTempoTracker ignores <220ms bounce");
        // Phrase timeout (> 2000ms) resets cleanly
        check(!tap.registerTap(5000.0).has_value(), "MidiClock: TapTempoTracker resets after >2s gap");
        auto bFast = tap.registerTap(5333.333); // 333.33ms -> 180 BPM
        check(bFast.has_value() && std::abs(*bFast - 180.0) < 0.5,
              "MidiClock: TapTempoTracker locks cleanly to 180 BPM after reset");

        Fanfare::MidiClockInTracker clkIn;
        clkIn.setSourceDeviceName("Drummer SPD-SX");
        check(clkIn.acceptsDevice("Drummer SPD-SX") && !clkIn.acceptsDevice("Random Synth"),
              "MidiClock: ClockInTracker filters by configured MIDI input device name");
        // Wrong device never updates BPM
        check(!clkIn.processPulse("Random Synth", 100.0).has_value() &&
              !clkIn.processPulse("Random Synth", 120.8333).has_value(),
              "MidiClock: ClockInTracker ignores pulses from non-selected ports");
        // 120 BPM at 24 PPQN = 20.833333 ms per pulse
        (void)clkIn.processPulse("Drummer SPD-SX", 1000.0);
        std::optional<double> lockedBpm;
        for (int p = 1; p <= 24; ++p)
            lockedBpm = clkIn.processPulse("Drummer SPD-SX", 1000.0 + p * (60000.0 / (120.0 * 24.0)));
        check(lockedBpm.has_value() && std::abs(*lockedBpm - 120.0) < 0.2,
              "MidiClock: ClockInTracker locks to 120 BPM from configured source");
        // Glitch pulse (< 5ms) rejected
        check(!clkIn.processPulse("Drummer SPD-SX", 1502.0).has_value(),
              "MidiClock: ClockInTracker rejects <5ms glitch pulses");

        Fanfare::MidiClockOutGenerator clkOut;
        clkOut.setSendTransport(true);
        clkOut.requestStart();
        juce::MidiBuffer buf;
        int startCount = 0;
        int stopCount = 0;
        int clockCount = 0;
        // Render exactly 1.0 second at 48 kHz in 256-sample blocks at 120 BPM (expect 48 ticks + 1 start)
        const int blockSize = 256;
        int totalSamples = 0;
        while (totalSamples < 48000) {
            const int n = juce::jmin(blockSize, 48000 - totalSamples);
            clkOut.generateBlock(120.0, 48000.0, n, true, true, buf);
            for (const auto meta : buf) {
                const auto msg = meta.getMessage();
                if (msg.isMidiStart()) ++startCount;
                else if (msg.isMidiStop()) ++stopCount;
                else if (msg.isMidiClock()) ++clockCount;
            }
            totalSamples += n;
        }
        check(startCount == 1 && stopCount == 0 && (clockCount == 48 || clockCount == 49),
              "MidiClock: ClockOutGenerator emits Start (0xFA) and 24 PPQN ticks (~48/sec at 120 BPM)");

        clkOut.requestStop();
        clkOut.generateBlock(120.0, 48000.0, 256, true, false, buf);
        for (const auto meta : buf)
            if (meta.getMessage().isMidiStop()) ++stopCount;
        check(stopCount == 1, "MidiClock: ClockOutGenerator emits Stop (0xFC) on transport stop");

        // Per-channel Click Output bitmask routing (e.g. Out 3, 4, 8 selected; Out 1-2 silent)
        {
            FanfareEngine clkEng;
            check(clkEng.getClickOutputMask() == 0, "ClickOut: defaults to IEM Bus (mask 0)");
            clkEng.toggleClickOutputChannel(2); // Out 3
            clkEng.toggleClickOutputChannel(3); // Out 4
            clkEng.toggleClickOutputChannel(7); // Out 8
            const uint64_t expected = (uint64_t(1) << 2) | (uint64_t(1) << 3) | (uint64_t(1) << 7);
            check(clkEng.getClickOutputMask() == expected,
                  "ClickOut: toggleClickOutputChannel sets independent per-channel bits (Out 3, 4, 8)");
            clkEng.toggleClickOutputChannel(3); // Clear Out 4
            check(clkEng.getClickOutputMask() == ((uint64_t(1) << 2) | (uint64_t(1) << 7)),
                  "ClickOut: toggleClickOutputChannel clears individual channel without affecting others");
            clkEng.setClickOutputMask(0);
            check(clkEng.getClickOutputMask() == 0, "ClickOut: setClickOutputMask(0) restores IEM Bus default");

            // All 5 synthesized click tones render finite, non-zero audio
            bool allTonesOk = true;
            for (int tone = 0; tone <= 4; ++tone) {
                Fanfare::IemClickTrack ct;
                ct.prepare(48000.0);
                ct.setSound(tone);
                ct.setLevel(0.8f);
                ct.setEnabled(true);
                juce::AudioBuffer<float> cb(1, 512);
                cb.clear();
                ct.processIntoIem(cb, 512, nullptr);
                float peak = 0.0f;
                for (int s = 0; s < 512; ++s) {
                    const float v = cb.getSample(0, s);
                    if (!std::isfinite(v)) allTonesOk = false;
                    peak = juce::jmax(peak, std::abs(v));
                }
                if (peak < 0.01f) allTonesOk = false;
            }
            check(allTonesOk, "ClickTone: all 5 synthesized tones (Woodblock, Rimshot, Cowbell, Beep, SoftPulse) render finite non-zero audio");

            // 1-bar count-in fires outCountInCompleted after 4 beats (2.0s at 120 BPM)
            {
                Fanfare::IemClickTrack ci;
                ci.prepare(48000.0);
                ci.setBpm(120.0f);
                ci.setBeatsPerBar(4);
                ci.setMode(Fanfare::IemClickTrack::CountIn1Bar);
                ci.setEnabled(true);
                juce::AudioBuffer<float> cb(1, 256);
                bool finished = false;
                for (int b = 0; b < 400 && !finished; ++b) {
                    cb.clear();
                    ci.processIntoIem(cb, 256, nullptr, &finished);
                }
                check(finished && !ci.isEnabled(),
                      "ClickCountIn: 1-Bar count-in completes after 4 beats and signals clock start");
            }

            // Clock latency offset clamping, engine tap tempo, and per-snapshot BPM override
            clkEng.setMidiClockOutOffsetMs(-8.5);
            check(std::abs(clkEng.getMidiClockOutOffsetMs() - (-8.5)) < 1e-6,
                  "MidiClock: setMidiClockOutOffsetMs stores latency offset");
            clkEng.setMidiClockOutOffsetMs(-99.0);
            check(std::abs(clkEng.getMidiClockOutOffsetMs() - (-30.0)) < 1e-6,
                  "MidiClock: setMidiClockOutOffsetMs clamps to [-30, +30] ms");

            clkEng.setSongClickBpm(110.0);
            (void)clkEng.registerTapTempo(1000.0);
            auto engineTap = clkEng.registerTapTempo(1500.0);
            check(engineTap.has_value() && std::abs(clkEng.getMasterBpm() - 120.0) < 0.5,
                  "MidiClock: FanfareEngine::registerTapTempo updates live master BPM");

            clkEng.setSongClickBpm(112.0);
            clkEng.setSceneBpmOverride(0, 148.0);
            check(std::abs(clkEng.getSceneBpmOverride(0) - 148.0) < 1e-6,
                  "MidiClock: setSceneBpmOverride stores section tempo override");
            clkEng.loadScene(0);
            check(std::abs(clkEng.getMasterBpm() - 148.0) < 1e-6 &&
                  std::abs(clkEng.getSongClickBpm() - 112.0) < 1e-6,
                  "MidiClock: loadScene applies snapshot bpmOverride without overwriting song BPM");
            clkEng.setSceneBpmOverride(0, 0.0);
            clkEng.loadScene(0);
            check(std::abs(clkEng.getMasterBpm() - 112.0) < 1e-6,
                  "MidiClock: snapshot with bpmOverride 0 restores song BPM on recall");
        }
    }

    // Full HarmParams round-trip (all new fields) + Exact Legacy Africa Part 2 & C Split presets
    {
        Fanfare::HarmParams hs;
        hs.enabled = true;
        hs.mode = OctaveHarmonizer::ModeChordTrigger;
        hs.scaleRoot = 4;
        hs.scaleType = OctaveHarmonizer::ScaleDorian;
        hs.voice1Spec = -3;
        hs.voice2Spec = OctaveHarmonizer::fixedSemisSpec(7);
        hs.muteOriginal = true;
        hs.unmappedPassThrough = false;
        hs.chordMap = "48:48,52,55;50:50,53,57";
        for (bool scenePref : {false, true}) {
            juce::DynamicObject::Ptr o = new juce::DynamicObject();
            Fanfare::writeHarmToObject(*o, hs, scenePref);
            Fanfare::HarmParams hd;
            Fanfare::readHarmFromObject(juce::var(o.get()), hd, scenePref);
            check(hd.mode == hs.mode && hd.scaleRoot == hs.scaleRoot &&
                  hd.scaleType == hs.scaleType && hd.voice1Spec == hs.voice1Spec &&
                  hd.voice2Spec == hs.voice2Spec && hd.muteOriginal == hs.muteOriginal &&
                  hd.unmappedPassThrough == hs.unmappedPassThrough && hd.chordMap == hs.chordMap,
                  scenePref ? "HarmParams: all new Scale/Chord fields round-trip (scene)"
                            : "HarmParams: all new Scale/Chord fields round-trip (song)");
        }

        OctaveHarmonizer hLegacy;
        hLegacy.populateLegacyAfricaPart2(36, 96);
        const auto e4 = hLegacy.getChordForTrigger(64); // E4 -> {60 (C4), 64 (E4)}
        const auto a4 = hLegacy.getChordForTrigger(69); // A4 -> {65 (F4), 69 (A4)}
        check(e4.size() == 2 && e4[0] == 60 && e4[1] == 64 &&
              a4.size() == 2 && a4[0] == 65 && a4[1] == 69,
              "Africa Part 2 exact preset: E4->C4 and A4->F4 match legacy pitch-class table");

        hLegacy.populateLegacyPlayInCSplit(24, 96);
        const auto c3 = hLegacy.getChordForTrigger(48); // >=48: 47 (B2) & 42 (F#2)
        const auto c2 = hLegacy.getChordForTrigger(36); // <48:  71 (B4) & 66 (F#4)
        check(c3.size() == 2 && c3[0] == 42 && c3[1] == 47 &&
              c2.size() == 2 && c2[0] == 66 && c2[1] == 71,
              "Africa Play in C Split exact preset matches legacy africaMode == 3");
    }

    {
        using namespace FanfareFm;
        constexpr int kOps = 6;
        constexpr int kAlg = 0;
        FmPatch base;
        initPatch(base);
        for (int e = 0; e < kOps; ++e) {
            const int off = FmVoice::opOffset(e, kOps);
            base.d[off + Macros::kOutputLevelByte] = 60;
            base.d[off + Macros::kRate1Byte] = 50;
            base.d[off + Macros::kRate4Byte] = 50;
        }

        FmPatch live = base;
        live.d[135] = 5;
        Macros::RelativeMacros m;
        m.brightness = 1.0f;
        m.attack = 0.0f;
        Macros::applyRelative(base, live, kOps, kAlg, m);

        bool modsBrightened = true, carriersUntouched = true, attackSlowed = true,
             releaseUntouched = true;
        for (int e = 0; e < kOps; ++e) {
            const int off = FmVoice::opOffset(e, kOps);
            const int level = live.d[off + Macros::kOutputLevelByte];
            if (Macros::isCarrierOp(kOps, kAlg, e))
                carriersUntouched = carriersUntouched && level == 60;
            else
                modsBrightened = modsBrightened && level == 60 + Macros::kBrightnessRange;
            attackSlowed = attackSlowed &&
                           live.d[off + Macros::kRate1Byte] == 50 - Macros::kAttackRange;
            releaseUntouched = releaseUntouched && live.d[off + Macros::kRate4Byte] == 50;
        }
        check(modsBrightened && carriersUntouched,
              "FM macros: Brightness raises modulator levels and leaves carriers alone");
        check(attackSlowed && releaseUntouched,
              "FM macros: Attack shifts every R1 and Release stays at centre");
        check(live.d[135] == 5,
              "FM macros: relative macros never overwrite unrelated patch bytes");

        Macros::RelativeMacros centred;
        FmPatch roundTrip = live;
        Macros::applyRelative(base, roundTrip, kOps, kAlg, centred);
        bool restored = true;
        for (int e = 0; e < kOps; ++e) {
            const int off = FmVoice::opOffset(e, kOps);
            restored = restored && roundTrip.d[off + Macros::kOutputLevelByte] == 60 &&
                       roundTrip.d[off + Macros::kRate1Byte] == 50;
        }
        check(restored, "FM macros: returning to centre restores the original patch values");
    }

    {
        using namespace Fanfare::Sounds;
        const auto libRoot = Fanfare::SoundLibraryStore::getInstance().libraryRoot();
        const auto all = collectAllSounds(libRoot);
        check(!all.empty(), "Fanfare Sounds: collectAllSounds populates built-in catalog");

        int matchedCurated = 0;
        for (const auto &e : all)
            if (e.isCurated)
                ++matchedCurated;
        check(matchedCurated == static_cast<int>(curatedPicks().size()),
              "Fanfare Sounds: every curated pick resolves to a real preset");

        auto findSound = [&](EngineKind eng, const juce::String &name) -> const SoundEntry * {
            for (const auto &e : all)
                if (e.engine == eng && e.presetName.equalsIgnoreCase(name))
                    return &e;
            return nullptr;
        };

        const auto *harmosolo = findSound(EngineKind::Poloshirt, "Harmosolo");
        const auto *vibeCoda = findSound(EngineKind::DooB, "vibe coda");
        const auto *markOne = findSound(EngineKind::HotelBar, "Mark I Stage");
        const auto *jumpBrass = findSound(EngineKind::Hairspray, "Jump 1984 Brass");
        check(harmosolo != nullptr && harmosolo->isCurated &&
                  vibeCoda != nullptr && markOne != nullptr && jumpBrass != nullptr,
              "Fanfare Sounds: Harmosolo, vibe coda, Mark I Stage & Jump 1984 Brass are present");

        auto testSlot = std::make_unique<RackSlot>("Test Strip");
        juce::String msg;
        check(canLoadIntoSlot(*testSlot, 0), "Fanfare Sounds: empty slot allows loading");

        const auto r1 = loadSoundIntoSlot(*testSlot, 0, *harmosolo, libRoot, msg);
        check(r1 == LoadResult::Loaded && testSlot->isChainSlotFm(0) &&
                  testSlot->isChainSlotFromSounds(0) &&
                  testSlot->getFmSynth(0).getCurrentPresetName().equalsIgnoreCase("Harmosolo"),
              "Fanfare Sounds: loads Harmosolo into empty slot and marks fromSounds");

        const auto r2 = loadSoundIntoSlot(*testSlot, 0, *vibeCoda, libRoot, msg);
        check(r2 == LoadResult::Loaded && testSlot->isChainSlotB3(0) &&
                  !testSlot->isChainSlotFm(0) && testSlot->isChainSlotFromSounds(0),
              "Fanfare Sounds: swaps in place when slot came from Sounds");

        // Manually configured slot (fromSounds = false) must be protected
        testSlot->setChainSlotFromSounds(0, false);
        const auto r3 = loadSoundIntoSlot(*testSlot, 0, *markOne, libRoot, msg);
        check(r3 == LoadResult::BlockedOccupied && testSlot->isChainSlotB3(0) &&
                  !testSlot->isChainSlotEp(0),
              "Fanfare Sounds: refuses to overwrite a manually configured slot");

        // Round-trip fromSounds through RigSerializer
        Fanfare::Song song;
        Fanfare::SongSlot ss;
        Fanfare::PluginState ps;
        ps.isFm = true;
        ps.fromSounds = true;
        ss.chain.push_back(ps);
        song.slots.push_back(ss);
        Fanfare::Song reparsed;
        check(Fanfare::RigSerializer::varToSong(Fanfare::RigSerializer::songToVar(song), reparsed) &&
                  !reparsed.slots.empty() && !reparsed.slots[0].chain.empty() &&
                  reparsed.slots[0].chain[0].fromSounds,
              "Fanfare Sounds: fromSounds tag round-trips through RigSerializer");
    }

    // Persistent channel strips (exp/sears-wish-book, live session lock)
    {
        FanfareEngine eng;
        eng.prepareToPlay(256, 48000.0);
        auto* s0 = eng.getSlot(0);
        auto* s1 = eng.getSlot(1);
        check(s0 != nullptr && s1 != nullptr && !s0->isPersistent() && !s1->isPersistent(),
              "Persistent strips: slots default to unpinned");

        s0->setName("Core Piano");
        s0->setChannelLevel(0.91f);
        s0->setMidiChannelOverride(2);
        s0->setBypass(false);
        s0->setSoloed(true);
        s0->setPersistent(true);
        s0->setChainSlotSynth(0, true);
        s0->getChainSlotSettings(0).enabled.store(true);
        check(eng.isSlotPersistent(0) && !eng.isSlotPersistent(1),
              "Persistent strips: engine reports pinned state accurately");

        s1->setName("Song A Pad");
        s1->setChannelLevel(0.45f);
        s1->setPersistent(false);

        // Option A: live session lock must NOT pollute song JSON files
        const juce::var saved = juce::JSON::parse(eng.exportRigToJson());
        auto* savedChans = saved.getProperty("channels", juce::var()).getArray();
        check(savedChans != nullptr && savedChans->size() >= 2 &&
                  !savedChans->getReference(0).hasProperty("persistent") &&
                  !savedChans->getReference(1).hasProperty("persistent"),
              "Persistent strips: exportRigToJson does not pollute song JSON with persistent flags");

        // Switch to a different rig with new data on both slots
        auto makeChan = [](const juce::String& name, double level, int midiCh, bool pinned) {
            auto* o = new juce::DynamicObject();
            o->setProperty("name", name);
            o->setProperty("level", level);
            o->setProperty("midiChannel", midiCh);
            o->setProperty("persistent", pinned);
            return juce::var(o);
        };
        juce::Array<juce::var> nextChans;
        nextChans.add(makeChan("Overwrite Attempt", 0.12, 7, false));
        nextChans.add(makeChan("Song B Lead", 0.77, 3, true));
        auto* nextRig = new juce::DynamicObject();
        nextRig->setProperty("channels", nextChans);
        eng.applyRig(juce::var(nextRig));

        check(s0->getName() == "Core Piano" &&
                  std::abs(s0->getFohLevel() - 0.91f) < 0.01f &&
                  s0->getMidiChannelOverride() == 2 &&
                  s0->isPersistent() &&
                  !s0->isSoloed() &&
                  s0->isChainSlotSynth(0),
              "Persistent strips: applyRig leaves pinned slot untouched and clears stale solo");
        check(s1->getName() == "Song B Lead" &&
                  std::abs(s1->getFohLevel() - 0.77f) < 0.01f &&
                  !s1->isPersistent(),
              "Persistent strips: unpinned slot updates normally without ratcheting persistent from song JSON");

        // Snapshots (loadScene) must skip pinned slots while updating unpinned slots
        eng.resetScenesToDefault();
        s0->setBypass(false);
        s0->setChannelLevel(0.91f);
        s1->setBypass(false);
        s1->setChannelLevel(0.77f);
        eng.saveCurrentStateToScene(0);
        // Temporarily unpin to capture a scene that mutes slot 0 and slot 1
        s0->setPersistent(false);
        s0->setBypass(true);
        s0->setChannelLevel(0.10f);
        s1->setBypass(true);
        s1->setChannelLevel(0.15f);
        eng.createNewScene("Muted Scene");
        int curSceneIdx = 0;
        const int mutedSceneIdx = (int)eng.getSceneNamesSnapshot(curSceneIdx).size() - 1;
        // Restore slot 0 as pinned & live, then recall "Muted Scene"
        s0->setPersistent(true);
        s0->setBypass(false);
        s0->setChannelLevel(0.91f);
        s1->setBypass(false);
        s1->setChannelLevel(0.77f);
        eng.loadScene(mutedSceneIdx);
        check(!s0->isBypassed() && std::abs(s0->getFohLevel() - 0.91f) < 0.01f &&
                  s1->isBypassed() && std::abs(s1->getFohLevel() - 0.15f) < 0.01f,
              "Persistent strips: loadScene skips pinned slot while updating unpinned slot");

        // Audio-thread spillover test: pinned slot keeps sounding through applyRig()
        // despite songSwitchPanicTriggered and the 2s postLoadFadeRemaining window.
        s0->setMidiChannelOverride(0); // Omni
        s0->setFohEnabled(true);
        s0->setBypass(false);
        s0->setChannelLevel(0.9f);
        s1->setBypass(true);
        eng.prepareToPlay(256, 48000.0);

        juce::AudioBuffer<float> inBuf(2, 256);
        inBuf.clear();
        const float* inPtrs[2] = { inBuf.getReadPointer(0), inBuf.getReadPointer(1) };
        juce::AudioBuffer<float> outBuf(4, 256);
        auto renderBlock = [&](juce::MidiBuffer& mb) -> float {
            outBuf.clear();
            float* outPtrs[4] = { outBuf.getWritePointer(0), outBuf.getWritePointer(1),
                                  outBuf.getWritePointer(2), outBuf.getWritePointer(3) };
            eng.processAudio(inPtrs, 2, outPtrs, 4, 256, mb);
            return juce::jmax(outBuf.getMagnitude(0, 0, 256), outBuf.getMagnitude(1, 0, 256));
        };

        // Flush any pending unbypass panic from the scene-capture setup above,
        // then play a held note on pinned slot 0 and let its attack settle.
        juce::MidiBuffer emptyMidi;
        renderBlock(emptyMidi);
        juce::MidiBuffer noteOn;
        noteOn.addEvent(juce::MidiMessage::noteOn(1, 60, (juce::uint8)110), 0);
        renderBlock(noteOn);
        float prePeak = 0.0f;
        for (int b = 0; b < 4; ++b)
            prePeak = juce::jmax(prePeak, renderBlock(emptyMidi));
        check(prePeak > 1e-4f,
              "Persistent strips (audio): pinned synth strip renders audible note before song switch");

        // Trigger a full song switch (arms songSwitchPanic + 2s postLoadFade)
        auto* switchRig = new juce::DynamicObject();
        switchRig->setProperty("channels", juce::Array<juce::var>());
        eng.applyRig(juce::var(switchRig));

        // Immediately render inside the 1.5s hard-mute window with NO new Note-On
        float duringSwitchPeak = 0.0f;
        for (int b = 0; b < 4; ++b)
            duringSwitchPeak = juce::jmax(duringSwitchPeak, renderBlock(emptyMidi));
        check(duringSwitchPeak > 1e-4f && s0->getName() == "Core Piano" &&
                  s0->isChainSlotSynth(0) && s0->getPatchRemain().isNoteTracked(60),
              "Persistent strips (audio): pinned note rings uninterrupted through applyRig panic & post-load mute");

        // Manual emergency Panic must STILL kill held notes on pinned strips
        eng.triggerPanic();
        float postManualPanicPeak = 0.0f;
        for (int b = 0; b < 40; ++b)
            postManualPanicPeak = renderBlock(emptyMidi);
        check(!s0->getPatchRemain().isNoteTracked(60) && postManualPanicPeak < duringSwitchPeak * 0.25f,
              "Persistent strips (audio): manual triggerPanic() still kills held notes on pinned strip");

        // clearAllRacks() preserves pinned slots; clearAllRacks(true) clears them
        eng.clearAllRacks();
        check(s0->isChainSlotSynth(0),
              "Persistent strips: clearAllRacks() preserves pinned slot chain");
        eng.clearAllRacks(true);
        check(!s0->isChainSlotSynth(0),
              "Persistent strips: clearAllRacks(true) force-clears pinned slot chain");
    }

    // ---- Bidirectional CC feedback for mapped parameters (Discussion #20) ---
    {
        check(RackSlot::ccValueFromParamValue(0.0f, 0.0f, 1.0f, false, false) == 0 &&
                  RackSlot::ccValueFromParamValue(1.0f, 0.0f, 1.0f, false, false) == 127 &&
                  RackSlot::ccValueFromParamValue(0.5f, 0.0f, 1.0f, false, false) == 64,
              "CC feedback: linear 0..1 param scales to 0/64/127");
        check(RackSlot::ccValueFromParamValue(0.2f, 0.2f, 0.8f, false, false) == 0 &&
                  RackSlot::ccValueFromParamValue(0.5f, 0.2f, 0.8f, false, false) == 64 &&
                  RackSlot::ccValueFromParamValue(0.8f, 0.2f, 0.8f, false, false) == 127,
              "CC feedback: sub-range [0.2, 0.8] inverse-scales cleanly");
        check(RackSlot::ccValueFromParamValue(0.25f, 0.0f, 1.0f, true, false) == 95 &&
                  RackSlot::ccValueFromParamValue(1.0f, 0.0f, 1.0f, true, false) == 0,
              "CC feedback: inverted mapping flips outgoing CC value");
        check(RackSlot::ccValueFromParamValue(0.9f, 0.0f, 1.0f, false, true) == 127 &&
                  RackSlot::ccValueFromParamValue(0.1f, 0.0f, 1.0f, false, true) == 0 &&
                  RackSlot::ccValueFromParamValue(0.9f, 0.0f, 1.0f, true, true) == 0,
              "CC feedback: toggle mode emits 0/127 respecting invert");
        check(RackSlot::ccValueFromParamValue(0.5f, 0.5f, 0.5f, false, false) == 127 &&
                  RackSlot::ccValueFromParamValue(0.4f, 0.5f, 0.5f, false, false) == 0,
              "CC feedback: degenerate min==max range avoids divide-by-zero");

        auto fbSlot = std::make_unique<RackSlot>("Feedback Test");
        fbSlot->setChainSlotEp(0, true);
        fbSlot->applyBuiltinParameter(0, 1, 0.75f); // HotelBar EP Tone
        float readBack = 0.0f;
        check(fbSlot->tryReadBuiltinParameter(0, 1, readBack) &&
                  std::abs(readBack - 0.75f) < 1.0e-3f,
              "CC feedback: tryReadBuiltinParameter matches applyBuiltinParameter (EP Tone)");

        fbSlot->mapCCToParameter(74, 0, "", 1, 0.0f, 1.0f, false, false);
        std::vector<std::pair<int, int>> out;
        fbSlot->collectMappedFeedbackCCs(out);
        check(out.size() == 1 && out[0].first == 74 && out[0].second == 95,
              "CC feedback: collectMappedFeedbackCCs emits CC 74=95 for EP Tone 0.75");

        fbSlot->setCCInvert(74, true);
        out.clear();
        fbSlot->collectMappedFeedbackCCs(out);
        check(out.size() == 1 && out[0].first == 74 && out[0].second == 32,
              "CC feedback: inverted mapped parameter emits CC 74=32");
    }
}

// Runs one real catalog transfer end to end (HTTP, SHA-256 gate, install).
// Exercises the live pipeline; not part of --unit.
int runSoundLibraryFetch(const juce::String& instrumentId) {
    using namespace Fanfare;

    auto& catalog = SoundLibraryCatalog::getInstance();
    catalog.load();

    const auto* inst = catalog.findById(instrumentId);
    if (inst == nullptr) {
        std::printf("no catalog entry with id '%s'\n", instrumentId.toRawUTF8());
        return 2;
    }
    if (inst->url.isEmpty()) {
        std::printf("'%s' has no curated mirror yet\n", inst->name.toRawUTF8());
        return 3;
    }

    auto stageName = [](SoundDownloadStage s) -> const char* {
        switch (s) {
            case SoundDownloadStage::Idle: return "IDLE";
            case SoundDownloadStage::Queued: return "QUEUED";
            case SoundDownloadStage::Transferring: return "TRANSFER";
            case SoundDownloadStage::Verifying: return "VERIFY";
            case SoundDownloadStage::Extracting: return "EXTRACT";
            case SoundDownloadStage::Complete: return "COMPLETE";
            case SoundDownloadStage::Failed: return "FAILED";
            case SoundDownloadStage::Cancelled: return "CANCELLED";
            case SoundDownloadStage::Unavailable: return "UNAVAILABLE";
        }
        return "?";
    };

    auto& downloads = SoundLibraryDownloadManager::getInstance();
    std::printf("fetching '%s' from %s\n", inst->name.toRawUTF8(), inst->url.toRawUTF8());
    downloads.enqueue(*inst);

    SoundDownloadSnapshot snap;
    SoundDownloadStage lastStage = SoundDownloadStage::Idle;
    int lastDecile = -1;
    for (int tick = 0; tick < 3600; ++tick) { // up to 6 minutes at 100 ms
        snap = downloads.snapshot(inst->id);
        const int decile = (int)(snap.fraction * 10.0f);
        if (snap.stage != lastStage || decile != lastDecile) {
            std::printf("  %-9s %3.0f%%  %lld / %lld bytes  %s\n", stageName(snap.stage),
                        snap.fraction * 100.0f, (long long)snap.bytesDone,
                        (long long)snap.bytesTotal, snap.detail.toRawUTF8());
            lastStage = snap.stage;
            lastDecile = decile;
        }
        if (snap.isFinished())
            break;
        juce::Thread::sleep(100);
    }

    SoundLibraryStore::getInstance().refresh();
    const auto record = SoundLibraryStore::getInstance().findInstalled(inst->id);
    std::printf("  result: %s %s\n", stageName(snap.stage),
                snap.error.isNotEmpty() ? snap.error.toRawUTF8() : "-");
    if (record.has_value())
        std::printf("  installed: %s (%lld bytes)\n", record->primaryFile.toRawUTF8(),
                    (long long)record->bytes);

    const bool ok = snap.stage == SoundDownloadStage::Complete && record.has_value();
    return ok ? 0 : 1;
}

int runSelftestBody(int argc, char** argv, std::atomic<bool>& run) {
    int failures = 0;
    auto check = [&](bool cond, const char* msg) {
        std::printf("  [%s] %s\n", cond ? "PASS" : "FAIL", msg);
        if (!cond)
            ++failures;
    };

    // Core security, RT hygiene, and build-gate unit checks
    check(YoutubeDownloadManager::isValidDownloadUrl("https://www.youtube.com/watch?v=dQw4w9WgXcQ"),
          "M1: valid https URL accepted");
    check(!YoutubeDownloadManager::isValidDownloadUrl("--exec calc.exe"),
          "M1: leading dash option-injection rejected");
    check(!YoutubeDownloadManager::isValidDownloadUrl("file:///C:/Windows/System32/calc.exe"),
          "M1: non-http scheme rejected");
    check(!YoutubeDownloadManager::isValidDownloadUrl("https://example.com/a b"),
          "M1: whitespace in URL rejected");
    check(Fanfare::pluginRequiresMessageThread("C:\\Program Files\\Common Files\\VST3\\Kontakt 8.vst3"),
          "L5: Kontakt 8 matches message-thread requirement");
    check(!Fanfare::pluginRequiresMessageThread("C:\\Users\\driver\\VST3\\CleanSynth.vst3"),
          "L5: parent directory named 'driver' does not false-positive");
    const juce::String cleanVst3("CleanSynth.VST3");
    check(!Fanfare::pluginRequiresMessageThread(cleanVst3),
          "L5: ordinary VST3 keeps the existing rig-build routing");
#if JUCE_MAC
    check(Fanfare::interactivePluginRequiresMessageThread(cleanVst3, "VST3"),
          "L5: macOS routes interactive VST3 loads to the message thread");
#else
    check(!Fanfare::interactivePluginRequiresMessageThread(cleanVst3, "VST3"),
          "L5: interactive VST3 keeps the existing non-macOS routing");
#endif
    const juce::String analogLabPath("\\library\\audio\\plug-ins\\vst3\\analog lab v.vst3");
#if JUCE_MAC
    check(Fanfare::pluginRequiresMessageThread(analogLabPath),
          "macOS: saved Analog Lab V instances use the message thread");
#else
    check(!Fanfare::pluginRequiresMessageThread(analogLabPath),
          "Non-macOS: Analog Lab V keeps its existing build routing");
#endif
    check(FanfareEngine::stagingKeyFor(-1, 0, true).isNotEmpty(),
          "H2: master FX staging key is non-empty");

    if (juce::String(argv[1]) == "--song-recall") {
        runSongRecallOutcomeTests(check);
        return failures ? 1 : 0;
    }

    if (juce::String(argv[1]) == "--hotfix-g1-g2") {
        runGrand73AndCCPassthroughHotfixTests(check);
        return failures ? 1 : 0;
    }

    if (juce::String(argv[1]) == "--preload-tx") {
        runPreloadTransactionTests(check);
        return failures ? 1 : 0;
    }

    if (juce::String(argv[1]) == "--unit") {
        runSongRecallOutcomeTests(check);
        runGrand73AndCCPassthroughHotfixTests(check);
        runPreloadTransactionTests(check);
        auto& triggers = SetupMidiTriggers::getInstance();
        using CcEdge = SetupMidiTriggers::CcEdge;
        check(triggers.trackCcEdge(104, 0, 3) == CcEdge::none &&
                  triggers.trackCcEdge(104, 64, 3) == CcEdge::press,
              "Click MIDI: a CC press is detected at the activation threshold");
        check(triggers.trackCcEdge(104, 127, 3) == CcEdge::none &&
                  triggers.trackCcEdge(104, 63, 3) == CcEdge::none &&
                  triggers.trackCcEdge(104, 65, 3) == CcEdge::none,
              "Click MIDI: a held slider and jitter around the threshold don't retrigger");
        check(triggers.trackCcEdge(104, 0, 4) == CcEdge::none &&
                  triggers.trackCcEdge(104, 127, 3) == CcEdge::none &&
                  triggers.trackCcEdge(104, 48, 3) == CcEdge::release &&
                  triggers.trackCcEdge(104, 0, 3) == CcEdge::none &&
                  triggers.trackCcEdge(104, 127, 3) == CcEdge::press,
              "Click MIDI: only releasing the same CC on the same channel rearms it");
        runDefectRegressionTests(check);
        // Smart Plugin Picker: VST3 moduleinfo.json, vendor cleanup, deduplication,
        // fuzzy/initials search, and additive known_plugins.json round-trip
        {
            using namespace Fanfare::PluginPickerModel;

            // 1. Steinberg SDK moduleinfo.json with trailing commas (Instrument)
            const juce::String instJson = R"({
                "Name": "Hammond B-3X",
                "Factory Info": {
                    "Vendor": "IK Multimedia Production srl",
                    "Flags": { "Unicode": true, },
                },
                "Classes": [
                    {
                        "Category": "Audio Module Class",
                        "Name": "Hammond B-3X",
                        "Sub Categories": ["Instrument", "Synth",],
                    },
                ],
            })";
            Vst3ModuleMeta instMeta;
            check(parseVst3ModuleInfoJson(instJson, instMeta) &&
                      instMeta.vendor == "IK Multimedia" &&
                      instMeta.hasTypeMetadata && instMeta.isInstrument,
                  "SmartPicker: moduleinfo.json trailing commas + vendor cleanup + Instrument");

            // 2. FX moduleinfo.json with pipe-delimited Sub Categories
            const juce::String fxJson = R"({
                "Factory Info": { "Vendor": "Native Instruments GmbH" },
                "Classes": [
                    { "Category": "Audio Module Class", "Sub Categories": "Fx|Reverb" }
                ]
            })";
            Vst3ModuleMeta fxMeta;
            check(parseVst3ModuleInfoJson(fxJson, fxMeta) &&
                      fxMeta.vendor == "Native Instruments" &&
                      fxMeta.hasTypeMetadata && !fxMeta.isInstrument,
                  "SmartPicker: moduleinfo.json FX pipe-string + GmbH cleanup");

            // 3. Smart path inference walks past per-plugin wrapper folder (Roland/ZENOLOGY/ZENOLOGY.vst3)
            const juce::File tempRoot = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                            .getChildFile("fanfare_picker_test_" + juce::Uuid().toString());
            const juce::File rolandPlug = tempRoot.getChildFile("VST3").getChildFile("Roland")
                                              .getChildFile("ZENOLOGY").getChildFile("ZENOLOGY.vst3");
            rolandPlug.getParentDirectory().createDirectory();
            rolandPlug.create();
            check(inferManufacturerFromPathSmart(rolandPlug.getFullPathName()) == "Roland",
                  "SmartPicker: skips per-plugin folder to infer parent vendor (Roland)");
            tempRoot.deleteRecursively();

            // 4. Multi-format deduplication + sibling metadata cross-pollination
            std::vector<ExternalPluginInput> inputs;
            inputs.push_back({10, "Omnisphere (VST2)", "C:/VstPlugins/Omnisphere.dll",
                              "Spectrasonics", true, true, true, false, 1000});
            inputs.push_back({11, "Omnisphere", "C:/Program Files/Common Files/VST3/Omnisphere.vst3",
                              "Other", true, false, false, true, 2500});
            inputs.push_back({12, "Omnisphere (CLAP)", "C:/Program Files/Common Files/CLAP/Omnisphere.clap",
                              "Other", true, false, false, false, 500});
            inputs.push_back({13, "Raum", "C:/Program Files/Common Files/VST3/Raum.vst3",
                              "Native Instruments GmbH", true, false, true, false, 0});

            const auto groups = buildDeduplicatedExternalGroups(inputs);
            check(groups.size() == 2 &&
                      groups[0].displayName == "Omnisphere" &&
                      groups[0].manufacturer == "Spectrasonics" &&
                      groups[0].hasTypeMetadata && groups[0].isInstrument &&
                      groups[0].favorite && groups[0].lastUsedMs == 2500 &&
                      groups[0].variants.size() == 3 &&
                      groups[0].variants[0].formatTag == "CLAP" &&
                      groups[0].variants[1].formatTag == "VST3" &&
                      groups[0].variants[2].formatTag == "VST2" &&
                      groups[1].displayName == "Raum" &&
                      groups[1].manufacturer == "Native Instruments" &&
                      groups[1].hasTypeMetadata && !groups[1].isInstrument,
                  "SmartPicker: collapses CLAP/VST3/VST2 duplicates and cross-pollinates vendor, type, favorite & recents");

            // 5. Fuzzy & initials matching
            check(fuzzyMatchScore("k8", "Kontakt 8", "Native Instruments") > 0 &&
                      fuzzyMatchScore("p5", "Prophet-5 V", "Arturia") > 0 &&
                      fuzzyMatchScore("g73", "Grand 73", "Fanfare") > 0 &&
                      fuzzyMatchScore("Kontakt 8", "Kontakt 8", "Native Instruments") >
                          fuzzyMatchScore("k8", "Kontakt 8", "Native Instruments") &&
                      fuzzyMatchScore("zzzzz", "Kontakt 8", "Native Instruments") == 0,
                  "SmartPicker: fuzzy & initials search matches k8/p5/g73 and ranks exact higher");

            // 6. Additive PluginInfo JSON serialization + legacy compatibility
            FanfareEngine::PluginInfo orig;
            orig.name = "Omnisphere";
            orig.path = "C:/Program Files/Common Files/VST3/Omnisphere.vst3";
            orig.manufacturer = "Spectrasonics";
            orig.enabled = true;
            orig.hasTypeMetadata = true;
            orig.isInstrument = true;
            orig.favorite = true;
            orig.lastUsedMs = 1798378500000LL;
            const auto roundTrip = FanfareEngine::deserializePluginInfo(
                FanfareEngine::serializePluginInfo(orig));
            check(roundTrip.name == orig.name &&
                      roundTrip.manufacturer == "Spectrasonics" &&
                      roundTrip.hasTypeMetadata && roundTrip.isInstrument &&
                      roundTrip.favorite && roundTrip.lastUsedMs == orig.lastUsedMs,
                  "SmartPicker: PluginInfo additive metadata round-trips cleanly through JSON");

            const auto legacyVar = juce::JSON::parse(
                R"({"name":"LegacyPlug","path":"C:/VST3/LegacyPlug.vst3","manufacturer":"Acme","enabled":true})");
            const auto legacyInfo = FanfareEngine::deserializePluginInfo(legacyVar);
            check(legacyInfo.name == "LegacyPlug" && legacyInfo.manufacturer == "Acme" &&
                      legacyInfo.enabled && !legacyInfo.hasTypeMetadata &&
                      !legacyInfo.favorite && legacyInfo.lastUsedMs == 0,
                  "SmartPicker: legacy known_plugins.json entries deserialize with safe defaults");
        }
        runOfflineRenderTest(check);
        runPatchRemainTests(check);
        runSoloRenderTest(check);
        runPhase2Tests(check);
        runPhase3Tests(check);
        runEvaluationRegressionTests(check);
        runSoundLibraryTests(check);
        runSoundFontSlotTests(check);
        return failures ? 1 : 0;
    }

    if (juce::String(argv[1]) == "--offline-render") {
        runOfflineRenderTest(check);
        runPatchRemainTests(check);
        runSoloRenderTest(check);
        return failures ? 1 : 0;
    }

    // Renders the real Sound Library overlay to PNG files so the layout can be
    // reviewed without a display (design snapshots, not a functional test).
    if (juce::String(argv[1]) == "--soundlib-snapshot") {
        const auto target = juce::File(argc > 2 ? argv[2] : "soundlib.png");
        const auto activeId = argc > 3 ? juce::String(argv[3]) : juce::String();
        const auto searchText = argc > 4 ? juce::String(argv[4]) : juce::String();
        const bool ok = runSoundLibrarySnapshot(target, activeId, searchText);
        std::printf("sound library snapshot -> %s (%s)\n", target.getFullPathName().toRawUTF8(),
                    ok ? "ok" : "failed");
        return ok ? 0 : 1;
    }

    if (juce::String(argv[1]) == "--soundlib-fetch" && argc > 2)
        return runSoundLibraryFetch(juce::String(argv[2]));

    if (juce::String(argv[1]) == "--web") {
        const int port = argc > 2 ? std::atoi(argv[2]) : 8080;
        FanfareEngine engine;
        OpenRig::WebServer server(engine, nullptr);
        const bool started = server.startServer(port);
        std::printf("web server on 127.0.0.1:%d started=%d\n", port, (int)started);
        check(started, "web server starts");
        while (run.load())
            juce::Thread::sleep(200);
        server.stopServer();
        return started ? 0 : 1;
    }

    const bool parseOnly = argc > 2 && juce::String(argv[2]) == "--parse-only";
    juce::File file(argv[1]);
    std::printf("== %s (%lld bytes)\n", file.getFileName().toRawUTF8(),
                (long long)file.getSize());
    std::fflush(stdout);
    if (!file.existsAsFile()) {
        std::printf("  [FAIL] file exists\n");
        return 1;
    }

    const auto text = file.loadFileAsString();
    const auto t0 = juce::Time::getCurrentTime();
    const auto parsed = juce::JSON::parse(text);
    const double parseMs = (juce::Time::getCurrentTime() - t0).inMilliseconds();
    check(parsed.isObject(), "song JSON parses to an object");
    std::printf("  parse: %.1f ms\n", parseMs);
    if (!parsed.isObject()) {
        return 1;
    }

    FanfareEngine engine;
    if (!parseOnly) {
        const auto t1 = juce::Time::getCurrentTime();
        auto res = Fanfare::RigBuilder::build(engine, parsed);
        const double buildMs = (juce::Time::getCurrentTime() - t1).inMilliseconds();
        std::printf("  build: ok=%d built=%d reused=%d failed=%d in %.0f ms\n",
                    (int)res.ok, res.builtCount, res.reusedCount,
                    (int)res.failedEntries.size(), buildMs);
        for (auto& fe : res.failedEntries)
            std::printf("    failed-entry: %s\n", fe.key.toRawUTF8());
        if (!res.error.isEmpty())
            std::printf("    error: %s\n", res.error.toRawUTF8());
        check(res.ok, "RigBuilder::build reports ok");

        int slotsWithPlugins = 0, totalChain = 0;
        for (int i = 0; i < FanfareConstants::kNumSlots; ++i) {
            auto* s = engine.getSlot(i);
            totalChain += s->getChainSize();
            if (s->hasActivePlugins())
                ++slotsWithPlugins;
        }
        std::printf("  live slots with plugins: %d, total chain entries: %d (built/staged: %d)\n",
                    slotsWithPlugins, totalChain, res.builtCount + res.reusedCount);
        check(res.builtCount + res.reusedCount > 0, "plugins were built/staged by RigBuilder");

        engine.getSlot(1)->setBypass(true);
        engine.saveCurrentStateToScene(0);
        engine.getSlot(1)->setBypass(false);
        engine.loadScene(0);
        check(engine.getSlot(1)->isBypassed(), "scene save/recall restores slot bypass");

        const auto e1 = engine.exportRigToJson();
        engine.clearAllRacks();
        auto res2 = Fanfare::RigBuilder::build(engine, juce::JSON::parse(e1));
        const auto e2 = engine.exportRigToJson();
        std::printf("  round-trip: export1=%d bytes export2=%d bytes rebuilt=%d\n",
                    (int)e1.length(), (int)e2.length(), res2.builtCount + res2.reusedCount);
        check(e1 == e2, "export->rebuild->export is byte-stable");
        std::printf("  [INFO] rebuild after clear: built=%d reused=%d (staging cache may serve these)\n",
                    res2.builtCount, res2.reusedCount);
    }

    std::printf("== %s: %s (%d failures)\n", file.getFileName().toRawUTF8(),
                failures ? "FAIL" : "OK", failures);
    return failures ? 1 : 0;
}

} // namespace

#if JUCE_MAC
namespace juce { extern void initialiseNSApplication(); }
#endif

int main(int argc, char** argv) {
#ifndef _WIN32
    std::signal(SIGPIPE, SIG_IGN);
#endif
    // Unbuffered so a crash never hides the checks that came before it.
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 2) {
        std::printf("usage: selftest <song.json> [--parse-only] | --web <port> | --unit | --offline-render | --song-recall | --hotfix-g1-g2 | --preload-tx\n"
                    "       selftest --soundlib-fetch <instrument-id>\n"
                    "       selftest --soundlib-snapshot <out.png> [active-instrument-id]\n");
        return 2;
    }

    if (argc >= 3 && std::strcmp(argv[1], Fanfare::OutOfProcessPluginScanner::kWorkerFlag) == 0) {
        juce::ScopedJuceInitialiser_GUI gui;
        return Fanfare::OutOfProcessPluginScanner::runWorkerForRequestFile(juce::File(argv[2]));
    }

    std::atomic<bool> run{true};
#if JUCE_MAC
    juce::initialiseNSApplication();
    juce::ScopedJuceInitialiser_GUI gui;
    auto* mm = juce::MessageManager::getInstance();
    int exitCode = 0;
    struct SelftestWorker : juce::Thread {
        int argc;
        char** argv;
        std::atomic<bool>& runFlag;
        juce::MessageManager* msgMgr;
        int& outCode;
        SelftestWorker(int c, char** v, std::atomic<bool>& r, juce::MessageManager* m, int& ec)
            : juce::Thread("selftest-worker", 8 * 1024 * 1024),
              argc(c), argv(v), runFlag(r), msgMgr(m), outCode(ec) {}
        void run() override {
            outCode = runSelftestBody(argc, argv, runFlag);
            msgMgr->stopDispatchLoop();
        }
    } worker(argc, argv, run, mm, exitCode);
    worker.startThread();
    mm->runDispatchLoop();
    worker.stopThread(5000);
    return exitCode;
#else
    std::atomic<bool> ready{false};
    juce::MessageManager* mm = nullptr;
    std::thread pump([&] {
        juce::ScopedJuceInitialiser_GUI gui;
        mm = juce::MessageManager::getInstance();
        ready.store(true);
        mm->runDispatchLoop();
    });
    while (!ready.load())
        juce::Thread::sleep(5);

    const int exitCode = runSelftestBody(argc, argv, run);
    mm->stopDispatchLoop();
    pump.join();
    return exitCode;
#endif
}
