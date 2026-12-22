#include "OfflineProbes.h"

#include "../FanfareEngine.h"

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <exception>

namespace Fanfare::QA {
namespace {

// ---------------------------------------------------------------------------
// Offline engine / DSP probes for the release QA suite.
//
// Every probe drives a local FanfareEngine through processAudio() exactly like
// tools/selftest.cpp does (see runOfflineRenderTest, runPatchRemainTests and
// runSoloRenderTest), so no audio hardware, no MessageManager and no GUI
// objects are involved. Safe to call from the message thread.
//
// Output channel map (FanfareEngine defaults, verified in
// FanfareEngine::processAudio's bus-copy section: fohOutputOffset = 0,
// iemOutputOffset = 2): out 0/1 = FOH L/R, out 2/3 = IEM L/R.
// ---------------------------------------------------------------------------

constexpr int kBlockSize = 512;
constexpr double kSampleRate = 44100.0;
constexpr int kNumOutputs = 4;
constexpr int kFohL = 0;
constexpr int kFohR = 1;
constexpr int kIemL = 2;
constexpr int kIemR = 3;

juce::String formatString(const char* fmt, ...) {
    char buf[512];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    buf[sizeof(buf) - 1] = '\0';
    return juce::String(buf);
}

// Shared offline render harness. Mirrors the buffer setup used by
// tools/selftest.cpp (runOfflineRenderTest / runSoloRenderTest).
struct OfflineRig {
    FanfareEngine engine;
    juce::AudioBuffer<float> inBuf{2, kBlockSize};
    juce::AudioBuffer<float> outBuf{kNumOutputs, kBlockSize};
    const float* inPtrs[2] = {nullptr, nullptr};
    float* outPtrs[kNumOutputs] = {nullptr, nullptr, nullptr, nullptr};
    double sinePhase = 0.0;

    OfflineRig() {
        inBuf.clear();
        outBuf.clear();
        inPtrs[0] = inBuf.getReadPointer(0);
        inPtrs[1] = inBuf.getReadPointer(1);
        for (int ch = 0; ch < kNumOutputs; ++ch)
            outPtrs[ch] = outBuf.getWritePointer(ch);
        engine.prepareToPlay(kBlockSize, kSampleRate);
    }

    RackSlot* slot(int index) {
        return (index >= 0 && index < engine.getNumSlots()) ? engine.getSlot(index) : nullptr;
    }

    void renderBlock(juce::MidiBuffer& midi) {
        outBuf.clear();
        engine.processAudio(inPtrs, 2, outPtrs, kNumOutputs, kBlockSize, midi);
    }

    void renderSilentBlock() {
        juce::MidiBuffer empty;
        renderBlock(empty);
    }

    // Phase-continuous sine on hardware input 0 (input-driven probes).
    void fillSineInput(float amplitude, float freqHz) {
        float* dst = inBuf.getWritePointer(0);
        const double twoPi = 2.0 * juce::MathConstants<double>::pi;
        const double step = twoPi * (double)freqHz / kSampleRate;
        for (int n = 0; n < kBlockSize; ++n) {
            dst[n] = amplitude * (float)std::sin(sinePhase);
            sinePhase += step;
            if (sinePhase >= twoPi)
                sinePhase -= twoPi;
        }
        juce::FloatVectorOperations::clear(inBuf.getWritePointer(1), kBlockSize);
    }

    // Stats over every output channel of the last rendered block.
    struct Stats {
        double sumSq = 0.0;
        float peak = 0.0f;
        bool finite = true;
        long count = 0;
    };

    Stats measureLastBlock() const {
        Stats s;
        for (int ch = 0; ch < kNumOutputs; ++ch) {
            const float* rp = outBuf.getReadPointer(ch);
            for (int n = 0; n < kBlockSize; ++n) {
                const float v = rp[n];
                if (!std::isfinite(v)) {
                    s.finite = false;
                    continue;
                }
                s.sumSq += (double)v * (double)v;
                s.peak = juce::jmax(s.peak, std::fabs(v));
                ++s.count;
            }
        }
        return s;
    }

    // RMS over one output channel pair of the last rendered block.
    double rmsOfChannels(int chA, int chB) const {
        double sumSq = 0.0;
        long count = 0;
        for (int ch : {chA, chB}) {
            const float* rp = outBuf.getReadPointer(ch);
            for (int n = 0; n < kBlockSize; ++n) {
                const float v = rp[n];
                if (std::isfinite(v)) {
                    sumSq += (double)v * (double)v;
                    ++count;
                }
            }
        }
        return count > 0 ? std::sqrt(sumSq / (double)count) : 0.0;
    }
};

// Common slot setup, copied from tools/selftest.cpp runOfflineRenderTest.
void configureCommonSlot(RackSlot* s) {
    s->setBypass(false);
    s->setFohEnabled(true);
    s->setIemEnabled(true);
    s->setChannelLevel(0.8f);
    s->setMidiChannelOverride(0);
}

// ---------------------------------------------------------------------------
// Probe 1: per-instrument render probes
// ---------------------------------------------------------------------------

enum class ProbeInstrument {
    quadra,
    doobB3,
    hotelBarEp,
    hairspray,
    poloshirtFm,
    sampler,
    pedalboard
};

const char* instrumentIdName(ProbeInstrument kind) {
    switch (kind) {
        case ProbeInstrument::quadra:      return "quadra";
        case ProbeInstrument::doobB3:      return "doob-b3";
        case ProbeInstrument::hotelBarEp:  return "hotelbar-ep";
        case ProbeInstrument::hairspray:   return "hairspray";
        case ProbeInstrument::poloshirtFm: return "poloshirt-fm";
        case ProbeInstrument::sampler:     return "sampler";
        case ProbeInstrument::pedalboard:  return "pedalboard";
    }
    return "unknown";
}

const char* instrumentTitle(ProbeInstrument kind) {
    switch (kind) {
        case ProbeInstrument::quadra:      return "Quadra (SoundFont chain)";
        case ProbeInstrument::doobB3:      return "Doo-B (B3 organ chain)";
        case ProbeInstrument::hotelBarEp:  return "HotelBar (EP chain)";
        case ProbeInstrument::hairspray:   return "Hairspray (synth chain)";
        case ProbeInstrument::poloshirtFm: return "Poloshirt (FM chain)";
        case ProbeInstrument::sampler:     return "Sampler (pad sample)";
        case ProbeInstrument::pedalboard:  return "Pedalboard (FX chain, input-driven)";
    }
    return "unknown";
}

void addFailedInstrumentChecks(ProbeReport& report, const juce::String& baseId,
                               const juce::String& title, const juce::String& detail) {
    report.addCheck(baseId + ".rms", title + ": non-silent render", false, detail);
    report.addCheck(baseId + ".finite", title + ": all samples finite", false, detail);
    report.addCheck(baseId + ".peak", title + ": peak within limiter bounds", false, detail);
}

// The SoundFont engine (Quadra) needs a real .sf2 bank; none is bundled with
// the app, so look for one installed in the user's Fanfare folders. This
// mirrors tools/selftest.cpp, which skips its own SoundFont render check when
// no bank is installed.
juce::File findInstalledSoundFont() {
    juce::Array<juce::File> roots;
    roots.add(FanfareConstants::getAppDirectory());
    roots.add(juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
                  .getChildFile("Fanfare"));
    for (const auto& root : roots) {
        if (!root.isDirectory())
            continue;
        juce::Array<juce::File> found;
        root.findChildFiles(found, juce::File::findFiles, true, "*.sf2");
        for (const auto& f : found)
            if (f.existsAsFile() && f.getSize() > 0)
                return f;
    }
    return {};
}

// Synthesizes a 2-second 440 Hz sine WAV for the sampler probe (a one-shot
// long enough to cover the whole 40-block measurement window).
juce::File writeProbeToneWav() {
    const juce::File f = juce::File::getSpecialLocation(juce::File::tempDirectory)
                             .getChildFile("fanfare_qa_probe_tone.wav");
    f.deleteFile();
    juce::WavAudioFormat wavFmt;
    std::unique_ptr<juce::OutputStream> out = f.createOutputStream();
    if (out != nullptr) {
        const auto options = juce::AudioFormatWriterOptions{}
                                 .withSampleRate(kSampleRate)
                                 .withNumChannels(1)
                                 .withBitsPerSample(16);
        auto writer = wavFmt.createWriterFor(out, options);
        if (writer != nullptr) {
            const int numSamples = (int)(2.0 * kSampleRate);
            juce::AudioBuffer<float> buf(1, numSamples);
            float* dst = buf.getWritePointer(0);
            const double step = 2.0 * juce::MathConstants<double>::pi * 440.0 / kSampleRate;
            for (int n = 0; n < numSamples; ++n)
                dst[n] = 0.5f * (float)std::sin(step * (double)n);
            writer->writeFromAudioSampleBuffer(buf, 0, numSamples);
        }
    }
    return f.existsAsFile() ? f : juce::File();
}

void runInstrumentProbe(ProbeReport& report, ProbeInstrument kind) {
    const juce::String name = instrumentIdName(kind);
    const juce::String title = instrumentTitle(kind);
    const juce::String baseId = juce::String("dsp.instrument.") + name;
    juce::File tempWav;

    try {
        OfflineRig rig;
        RackSlot* s0 = rig.slot(0);
        if (s0 == nullptr) {
            addFailedInstrumentChecks(report, baseId, title, "engine exposes no slot 0");
            return;
        }
        configureCommonSlot(s0);

        bool inputDriven = false;
        juce::String setupDetail;

        switch (kind) {
            case ProbeInstrument::quadra: {
                s0->setChainSlotSoundFont(0, true);
                s0->getChainSlotSettings(0).enabled.store(true);
                const juce::File sf2 = findInstalledSoundFont();
                if (sf2 == juce::File()) {
                    addFailedInstrumentChecks(report, baseId, title,
                        "SoundFont chain configured via setChainSlotSoundFont(0, true), but no .sf2 "
                        "bank is installed on this machine (searched "
                        + FanfareConstants::getAppDirectory().getFullPathName()
                        + " and <user documents>/Fanfare recursively). The SoundFont engine has no "
                        "built-in fallback bank; tools/selftest.cpp skips its own SoundFont render "
                        "check for the same reason. No pass was faked.");
                    return;
                }
                if (!s0->getSoundFont(0).loadFile(sf2)) {
                    addFailedInstrumentChecks(report, baseId, title,
                        "setChainSlotSoundFont(0, true) ok, but SoundFontProcessor::loadFile failed for "
                        + sf2.getFullPathName());
                    return;
                }
                setupDetail = " bank=" + sf2.getFileName();
                break;
            }
            case ProbeInstrument::doobB3:
                s0->setChainSlotB3(0, true);
                s0->getChainSlotSettings(0).enabled.store(true);
                setupDetail = " defaultPreset=vibe coda";
                break;
            case ProbeInstrument::hotelBarEp:
                s0->setChainSlotEp(0, true);
                s0->getChainSlotSettings(0).enabled.store(true);
                setupDetail = " defaultPreset=Mark II Ballad";
                break;
            case ProbeInstrument::hairspray:
                s0->setChainSlotSynth(0, true);
                s0->getChainSlotSettings(0).enabled.store(true);
                break;
            case ProbeInstrument::poloshirtFm:
                s0->setChainSlotFm(0, true);
                s0->getChainSlotSettings(0).enabled.store(true);
                setupDetail = " defaultFactoryVoice";
                break;
            case ProbeInstrument::sampler: {
                tempWav = writeProbeToneWav();
                if (tempWav == juce::File()) {
                    addFailedInstrumentChecks(report, baseId, title,
                        "could not synthesize the probe tone WAV in the temp directory");
                    return;
                }
                SamplerProcessor::SlotConfig cfg;
                cfg.wavPath = tempWav.getFullPathName();
                cfg.rootNote = 60;
                cfg.keyLow = 0;
                cfg.keyHigh = 127;
                cfg.volume = 1.0f;
                cfg.isLooping = false; // 2 s one-shot covers the 40-block window
                s0->getSampler().setSlotConfig(0, cfg);
                s0->getSampler().enabled.store(true);
                setupDetail = " pad0=2s 440Hz sine one-shot rootNote=60";
                break;
            }
            case ProbeInstrument::pedalboard:
                // The pedalboard is an FX chain, not an instrument: it processes the
                // strip's audio input, so this probe feeds a steady sine into hardware
                // input 0 (the same input path tools/selftest.cpp runSoloRenderTest
                // uses with DC). An empty board passes audio through dry.
                s0->setChainSlotPedalboard(0, true);
                s0->getChainSlotSettings(0).enabled.store(true);
                s0->setInputChannelIndex(0);
                s0->setInputStereo(false);
                inputDriven = true;
                setupDetail = " input=sine 440Hz amp0.25 on hardware input 0";
                break;
        }

        double sumSq = 0.0;
        float peak = 0.0f;
        bool finite = true;
        long count = 0;
        for (int blk = 0; blk < 40; ++blk) {
            juce::MidiBuffer midi;
            if (blk == 0)
                midi.addEvent(juce::MidiMessage::noteOn(1, 60, (juce::uint8)100), 0);
            if (inputDriven)
                rig.fillSineInput(0.25f, 440.0f);
            rig.renderBlock(midi);
            if (blk >= 2) {
                const OfflineRig::Stats st = rig.measureLastBlock();
                if (!st.finite)
                    finite = false;
                sumSq += st.sumSq;
                count += st.count;
                peak = juce::jmax(peak, st.peak);
            }
        }

        const float rms = count > 0 ? (float)std::sqrt(sumSq / (double)count) : 0.0f;
        std::printf("[qa-probes] instrument %s rms=%.6f peak=%.6f\n",
                    name.toRawUTF8(), (double)rms, (double)peak);
        std::fflush(stdout);

        const juce::String metrics =
            formatString("rms=%.6f peak=%.6f over blocks 2..39 of 40 "
                         "(noteOn ch1 note60 vel100 at sample 0 of block 0)%s",
                         (double)rms, (double)peak, setupDetail.toRawUTF8());
        report.addCheck(baseId + ".rms", title + ": non-silent render", rms > 1e-4f, metrics);
        report.addCheck(baseId + ".finite", title + ": all samples finite", finite,
                        finite ? metrics : "NaN or Inf detected in output; " + metrics);
        report.addCheck(baseId + ".peak", title + ": peak within limiter bounds", peak <= 1.0f,
                        formatString("peak=%.6f (pass criterion <= 1.0f)%s",
                                     (double)peak, setupDetail.toRawUTF8()));
    } catch (const std::exception& e) {
        addFailedInstrumentChecks(report, baseId, title, juce::String("probe threw: ") + e.what());
    } catch (...) {
        addFailedInstrumentChecks(report, baseId, title, "probe threw: unknown exception");
    }

    if (tempWav != juce::File())
        tempWav.deleteFile();
}

// ---------------------------------------------------------------------------
// Probe 2: panic decay
// ---------------------------------------------------------------------------

void runPanicDecayProbe(ProbeReport& report) {
    const char* id = "dsp.panic.decay";
    const char* title = "Panic decays a held + sustained note to silence";
    try {
        OfflineRig rig;
        RackSlot* s0 = rig.slot(0);
        if (s0 == nullptr) {
            report.addCheck(id, title, false, "engine exposes no slot 0");
            return;
        }
        configureCommonSlot(s0);
        s0->setChainSlotSynth(0, true);
        s0->getChainSlotSettings(0).enabled.store(true);

        // Block 0: noteOn C4 vel 100 + sustain pedal down (CC64 127).
        {
            juce::MidiBuffer midi;
            midi.addEvent(juce::MidiMessage::noteOn(1, 60, (juce::uint8)100), 0);
            midi.addEvent(juce::MidiMessage::controllerEvent(1, 64, 127), 0);
            rig.renderBlock(midi);
        }

        // Blocks 1..9: the held + sustained note must be audible, otherwise the
        // decay measurement below would prove nothing.
        double sumSq = 0.0;
        long count = 0;
        float peak = 0.0f;
        for (int blk = 0; blk < 9; ++blk) {
            rig.renderSilentBlock();
            const OfflineRig::Stats st = rig.measureLastBlock();
            sumSq += st.sumSq;
            count += st.count;
            peak = juce::jmax(peak, st.peak);
        }
        const float preRms = count > 0 ? (float)std::sqrt(sumSq / (double)count) : 0.0f;
        if (preRms <= 1e-4f) {
            report.addCheck(id, title, false,
                            formatString("no sound before panic (rms=%.6f over blocks 1..9); "
                                         "harness or synth config issue, panic decay not measurable",
                                         (double)preRms));
            return;
        }
        std::printf("[qa-probes] panic pre-rms=%.6f peak=%.6f\n", (double)preRms, (double)peak);
        std::fflush(stdout);

        // triggerPanic() is enough on its own: FanfareEngine::processAudio
        // consumes panicTriggered and, for every slot with active plugins,
        // queues allNotesOff (CC123), allSoundOff (CC120), sustain-off (CC64=0)
        // and allControllersOff (CC121) on channels 1..16, plus direct
        // allNotesOff()/panicNow()/requestPanic() calls on the built-in
        // instruments and a PatchRemain clearAll().
        rig.engine.triggerPanic();

        // Render a long window and sample the decay curve: instrument release
        // envelopes and effect tails may legitimately ring past the panic, so
        // the pass criterion is applied to the FINAL window while the curve is
        // recorded in the detail string for diagnosis.
        constexpr int kPostBlocks = 400; // ~4.6 s at 512/44100
        double postSumSq = 0.0;
        long postCount = 0;
        juce::String curve;
        for (int blk = 0; blk < kPostBlocks; ++blk) {
            rig.renderSilentBlock();
            if (blk == 9 || blk == 39 || blk == 79 || blk == 159 || blk == 319 || blk >= kPostBlocks - 10) {
                const OfflineRig::Stats st = rig.measureLastBlock();
                const float rms = st.count > 0 ? (float)std::sqrt(st.sumSq / (double)st.count) : 0.0f;
                curve += formatString(" b%d=%.6f", blk, (double)rms);
            }
            if (blk >= kPostBlocks - 10) {
                const OfflineRig::Stats st = rig.measureLastBlock();
                postSumSq += st.sumSq;
                postCount += st.count;
            }
        }
        const float postRms = postCount > 0 ? (float)std::sqrt(postSumSq / (double)postCount) : 0.0f;
        std::printf("[qa-probes] panic post-rms=%.6f curve=%s\n", (double)postRms, curve.toRawUTF8());
        std::fflush(stdout);

        report.addCheck(id, title, postRms < 1e-4f,
                        formatString("pre-panic rms=%.6f (blocks 1..9, noteOn+CC64=127 held); "
                                     "post-panic rms=%.6f over the last 10 of %d rendered blocks "
                                     "(pass criterion < 1e-4); decay curve:%s",
                                     (double)preRms, (double)postRms, kPostBlocks, curve.toRawUTF8()));
    } catch (const std::exception& e) {
        report.addCheck(id, title, false, juce::String("probe threw: ") + e.what());
    } catch (...) {
        report.addCheck(id, title, false, "probe threw: unknown exception");
    }
}

// ---------------------------------------------------------------------------
// Probe 3: FOH / IEM bus isolation
// ---------------------------------------------------------------------------

void runBusIsolationProbe(ProbeReport& report) {
    const char* idIem = "dsp.busIsolation.iemChanges";
    const char* idFoh = "dsp.busIsolation.fohStable";
    try {
        OfflineRig rig;
        RackSlot* s0 = rig.slot(0);
        if (s0 == nullptr) {
            report.addCheck(idIem, "IEM bus follows per-strip IEM trim", false, "engine exposes no slot 0");
            report.addCheck(idFoh, "FOH bus unaffected by IEM trim", false, "engine exposes no slot 0");
            return;
        }

        // Steady DC reference through the strip input, mirroring the harness in
        // tools/selftest.cpp runSoloRenderTest ("fed steady DC from the test
        // inputs so the value left on each bus says exactly which strips got
        // through"). DC is used instead of a held synth note because it makes
        // the gain math exact: sumToBuses() sends fohLevel to the FOH bus and
        // iemLevel * iemOffset to the IEM bus, so with 0.25 DC and 0.8 faders
        // the buses must read 0.2 / 0.2 and, after trim 1.0 -> 0.2, 0.2 / 0.04.
        s0->setChainSlotMidiOut(0, -1, 1, juce::String(), juce::String());
        s0->setBypass(false);
        s0->setSoloed(false);
        s0->setInputChannelIndex(0);
        s0->setInputStereo(false);
        s0->setFohLevel(0.8f);
        s0->setIemLevel(0.8f);
        s0->setFohEnabled(true);
        s0->setIemEnabled(true);
        s0->setIemOffset(1.0f);
        s0->setOutputTarget(-1);

        juce::FloatVectorOperations::fill(rig.inBuf.getWritePointer(0), 0.25f, kBlockSize);
        juce::FloatVectorOperations::clear(rig.inBuf.getWritePointer(1), kBlockSize);

        // Renders 4 blocks and averages the last 2 (the per-block gain ramp in
        // sumToBuses' addFromWithRamp settles within one block).
        auto measureBuses = [&](float& fohRms, float& iemRms) {
            float fAcc = 0.0f;
            float iAcc = 0.0f;
            for (int blk = 0; blk < 4; ++blk) {
                rig.renderSilentBlock();
                if (blk >= 2) {
                    fAcc += (float)rig.rmsOfChannels(kFohL, kFohR);
                    iAcc += (float)rig.rmsOfChannels(kIemL, kIemR);
                }
            }
            fohRms = fAcc / 2.0f;
            iemRms = iAcc / 2.0f;
        };

        float fohBefore = 0.0f, iemBefore = 0.0f, fohAfter = 0.0f, iemAfter = 0.0f;
        measureBuses(fohBefore, iemBefore);
        s0->setIemOffset(0.2f); // significant trim change: 1.0 -> 0.2
        measureBuses(fohAfter, iemAfter);

        std::printf("[qa-probes] bus-isolation foh %.6f -> %.6f, iem %.6f -> %.6f\n",
                    (double)fohBefore, (double)fohAfter, (double)iemBefore, (double)iemAfter);
        std::fflush(stdout);

        const bool iemChanged = iemBefore > 1e-4f && iemAfter < 0.5f * iemBefore;
        report.addCheck(idIem, "IEM bus follows per-strip IEM trim", iemChanged,
                        formatString("IEM bus (out %d/%d) rms before=%.6f after=%.6f with iemOffset "
                                     "1.0 -> 0.2 (expect ~0.2x; pass if it drops below 0.5x and the "
                                     "baseline was audible)",
                                     kIemL, kIemR, (double)iemBefore, (double)iemAfter));

        const float fohDev = fohBefore > 0.0f ? std::fabs(fohAfter - fohBefore) / fohBefore : 1.0f;
        const bool fohStable = fohBefore > 1e-4f && fohDev <= 0.01f;
        report.addCheck(idFoh, "FOH bus unaffected by IEM trim", fohStable,
                        formatString("FOH bus (out %d/%d) rms before=%.6f after=%.6f (deviation "
                                     "%.3f%%, pass criterion <= 1%%)",
                                     kFohL, kFohR, (double)fohBefore, (double)fohAfter,
                                     (double)(fohDev * 100.0f)));
    } catch (const std::exception& e) {
        report.addCheck(idIem, "IEM bus follows per-strip IEM trim", false,
                        juce::String("probe threw: ") + e.what());
        report.addCheck(idFoh, "FOH bus unaffected by IEM trim", false,
                        juce::String("probe threw: ") + e.what());
    } catch (...) {
        report.addCheck(idIem, "IEM bus follows per-strip IEM trim", false, "probe threw: unknown exception");
        report.addCheck(idFoh, "FOH bus unaffected by IEM trim", false, "probe threw: unknown exception");
    }
}

// ---------------------------------------------------------------------------
// Probe 4: strip DSP chain smoke test
// ---------------------------------------------------------------------------

void runStripChainProbe(ProbeReport& report) {
    const char* id = "dsp.stripChain.finite";
    const char* title = "Strip DSP chain smoke (gate, 10-band EQ, comp, delay, LushReverb, musette, 6 built-in IRs) stays finite";
    try {
        OfflineRig rig;
        RackSlot* s0 = rig.slot(0);
        if (s0 == nullptr) {
            report.addCheck(id, title, false, "engine exposes no slot 0");
            return;
        }
        configureCommonSlot(s0);
        s0->setChainSlotSynth(0, true);
        s0->getChainSlotSettings(0).enabled.store(true);

        auto& strip = s0->getStrip();
        juce::StringArray stepLog;
        bool allFinite = true;
        int blockCounter = 0;

        // Renders 4 blocks (re-injecting the held note every 8 blocks so the
        // source stays alive) and checks every output sample for NaN/Inf.
        auto renderAndCheck = [&](const char* stepName) -> bool {
            bool finite = true;
            float peak = 0.0f;
            for (int b = 0; b < 4; ++b) {
                juce::MidiBuffer midi;
                if ((blockCounter % 8) == 0)
                    midi.addEvent(juce::MidiMessage::noteOn(1, 60, (juce::uint8)100), 0);
                ++blockCounter;
                rig.renderBlock(midi);
                const OfflineRig::Stats st = rig.measureLastBlock();
                if (!st.finite)
                    finite = false;
                peak = juce::jmax(peak, st.peak);
            }
            stepLog.add(formatString("%s:%s(peak%.4f)", stepName,
                                     finite ? "ok" : "NONFINITE", (double)peak));
            return finite;
        };

        if (!renderAndCheck("baseline"))
            allFinite = false;

        strip.gateEnabled.store(true);
        strip.gateThreshold.store(-40.0f);
        if (!renderAndCheck("gate"))
            allFinite = false;

        strip.eqEnabled.store(true);
        for (int b = 0; b < 10; ++b)
            strip.eqBands[b].store((b % 2 == 0) ? 3.0f : -3.0f);
        strip.eqVolGain.store(1.0f);
        strip.eqMasterGain.store(0.0f);
        if (!renderAndCheck("eq10band"))
            allFinite = false;

        strip.compEnabled.store(true);
        strip.compAmount.store(0.5f);
        strip.compMakeupDb.store(3.0f);
        strip.compPreset.store(2);
        if (!renderAndCheck("comp"))
            allFinite = false;

        strip.delayEnabled.store(true);
        strip.delayMode.store(1); // ping-pong
        strip.delayTimeMs.store(375.0f);
        strip.delayFeedback.store(0.35f);
        strip.delayTone.store(6500.0f);
        strip.delayMix.store(0.25f);
        if (!renderAndCheck("delay"))
            allFinite = false;

        strip.reverbEnabled.store(true);
        strip.reverbSize.store(0.7f);
        strip.reverbMix.store(0.3f);
        if (!renderAndCheck("lushReverb"))
            allFinite = false;

        strip.musetteEnabled.store(true);
        strip.musetteCents.store(6.0f);
        strip.musetteMode.store(1); // 3-reed MMM
        strip.musetteMix.store(0.25f);
        if (!renderAndCheck("musette"))
            allFinite = false;

        // Each of the 6 built-in convolution IRs, one at a time. The IR list
        // lives in FanfareDSP::ConvolutionReverb (ChannelStripProcessor.h),
        // not in LushReverb.h.
        const auto* presets = FanfareDSP::ConvolutionReverb::getBuiltinPresets();
        for (int i = 0; i < FanfareDSP::ConvolutionReverb::kNumBuiltinPresets; ++i) {
            const bool loadOk = strip.getIRReverb().loadPresetByIndex(i);
            strip.irEnabled.store(true);
            strip.irMix.store(0.3f);
            const bool finite = renderAndCheck(presets[i].id);
            if (!loadOk) {
                allFinite = false;
                stepLog.add(formatString("irload:%s:LOADFAILED", presets[i].id));
            }
            if (!finite)
                allFinite = false;
        }

        std::printf("[qa-probes] strip-chain finite=%d steps=%d\n",
                    (int)allFinite, (int)stepLog.size());
        std::fflush(stdout);

        report.addCheck(id, title, allFinite, stepLog.joinIntoString(" "));
    } catch (const std::exception& e) {
        report.addCheck(id, title, false, juce::String("probe threw: ") + e.what());
    } catch (...) {
        report.addCheck(id, title, false, "probe threw: unknown exception");
    }
}

// ---------------------------------------------------------------------------
// Probe 5: MIDI FX & note range
// ---------------------------------------------------------------------------

void runMidiFxTransposeProbe(ProbeReport& report) {
    const char* id = "dsp.midiFx.transpose";
    const char* title = "Transpose shifts incoming notes by the configured semitones/octaves";
    try {
        OfflineRig rig;
        RackSlot* s0 = rig.slot(0);
        if (s0 == nullptr) {
            report.addCheck(id, title, false, "engine exposes no slot 0");
            return;
        }
        configureCommonSlot(s0);
        s0->setChainSlotSynth(0, true);
        s0->getChainSlotSettings(0).enabled.store(true);

        // The engine router (FanfareEngine::processAudio) applies the strip's
        // transpose to every note it forwards and records the sent pitch in
        // PatchRemain, so consumeActiveNote() reads back exactly which pitch
        // reached the instrument.
        auto sentPitchForNote60 = [&]() -> int {
            juce::MidiBuffer midi;
            midi.addEvent(juce::MidiMessage::noteOn(1, 60, (juce::uint8)100), 0);
            rig.renderBlock(midi);
            int sent = -1;
            if (!s0->getPatchRemain().consumeActiveNote(60, sent))
                return -1;
            return sent;
        };

        s0->setTransposeOctaves(0);
        s0->setTransposeSemitones(0);
        const int pitchBase = sentPitchForNote60();  // want 60
        s0->setTransposeSemitones(7);
        const int pitchUp7 = sentPitchForNote60();   // want 67
        s0->setTransposeSemitones(0);
        s0->setTransposeOctaves(1);
        const int pitchUpOct = sentPitchForNote60(); // want 72
        s0->setTransposeOctaves(0);

        // Audio sanity: the forwarded (transposed) notes actually render sound.
        double sumSq = 0.0;
        long count = 0;
        for (int blk = 0; blk < 6; ++blk) {
            rig.renderSilentBlock();
            const OfflineRig::Stats st = rig.measureLastBlock();
            sumSq += st.sumSq;
            count += st.count;
        }
        const float audioRms = count > 0 ? (float)std::sqrt(sumSq / (double)count) : 0.0f;

        const bool pass = pitchBase == 60 && pitchUp7 == 67 && pitchUpOct == 72 && audioRms > 1e-4f;
        std::printf("[qa-probes] transpose base=%d +7=%d +oct=%d rms=%.6f\n",
                    pitchBase, pitchUp7, pitchUpOct, (double)audioRms);
        std::fflush(stdout);

        report.addCheck(id, title, pass,
                        formatString("router sent pitches for input note 60: transpose 0 -> %d "
                                     "(want 60), +7 semitones -> %d (want 67), +1 octave -> %d "
                                     "(want 72); post-transpose render rms=%.6f. Read back via "
                                     "SlotPatchRemain::consumeActiveNote, which records the exact "
                                     "pitch the engine router forwarded to the instrument.",
                                     pitchBase, pitchUp7, pitchUpOct, (double)audioRms));
    } catch (const std::exception& e) {
        report.addCheck(id, title, false, juce::String("probe threw: ") + e.what());
    } catch (...) {
        report.addCheck(id, title, false, "probe threw: unknown exception");
    }
}

void runMidiFxOctaverProbe(ProbeReport& report) {
    const char* id = "dsp.midiFx.octaver";
    const char* title = "Octaver adds the configured octave doubling";
    try {
        auto countNoteOn = [](const juce::MidiBuffer& buf, int note) {
            int n = 0;
            for (const auto meta : buf) {
                const auto m = meta.getMessage();
                if (m.isNoteOn() && m.getNoteNumber() == note)
                    ++n;
            }
            return n;
        };

        // (a) Processor-level verification with OctaveHarmonizer, the exact
        // class RackSlot::processBlock runs (RackSlot.h calls
        // harmonizer.processBlock(midiMessages, ...)).
        bool origKept = false, upDoubled = false, downDoubled = false;
        {
            OctaveHarmonizer h;
            h.prepare(kSampleRate);
            h.enabled.store(true);
            h.mode.store(OctaveHarmonizer::ModeOctaver);
            h.octavesUp.store(1);
            h.octavesDown.store(0);
            h.africaMode.store(0);
            juce::MidiBuffer buf;
            buf.addEvent(juce::MidiMessage::noteOn(1, 60, (juce::uint8)100), 0);
            h.processBlock(buf, kBlockSize, nullptr, 0);
            origKept = countNoteOn(buf, 60) > 0;
            upDoubled = countNoteOn(buf, 72) > 0;
        }
        {
            OctaveHarmonizer h;
            h.prepare(kSampleRate);
            h.enabled.store(true);
            h.mode.store(OctaveHarmonizer::ModeOctaver);
            h.octavesUp.store(0);
            h.octavesDown.store(1);
            h.africaMode.store(0);
            juce::MidiBuffer buf;
            buf.addEvent(juce::MidiMessage::noteOn(1, 60, (juce::uint8)100), 0);
            h.processBlock(buf, kBlockSize, nullptr, 0);
            downDoubled = countNoteOn(buf, 48) > 0;
        }

        // (b) End-to-end smoke: the slot's own harmonizer (getHarmonizer())
        // configured for +1 octave must render finite, non-silent audio
        // through the real engine path.
        OfflineRig rig;
        RackSlot* s0 = rig.slot(0);
        if (s0 == nullptr) {
            report.addCheck(id, title, false, "engine exposes no slot 0");
            return;
        }
        configureCommonSlot(s0);
        s0->setChainSlotSynth(0, true);
        s0->getChainSlotSettings(0).enabled.store(true);
        auto& harm = s0->getHarmonizer();
        harm.enabled.store(true);
        harm.mode.store(OctaveHarmonizer::ModeOctaver);
        harm.octavesUp.store(1);
        harm.octavesDown.store(0);

        bool finite = true;
        double sumSq = 0.0;
        long count = 0;
        for (int blk = 0; blk < 8; ++blk) {
            juce::MidiBuffer midi;
            if (blk == 0 || blk == 4)
                midi.addEvent(juce::MidiMessage::noteOn(1, 60, (juce::uint8)100), 0);
            rig.renderBlock(midi);
            const OfflineRig::Stats st = rig.measureLastBlock();
            if (!st.finite)
                finite = false;
            sumSq += st.sumSq;
            count += st.count;
        }
        const float rms = count > 0 ? (float)std::sqrt(sumSq / (double)count) : 0.0f;
        const bool e2eOk = finite && rms > 1e-4f;

        const bool pass = origKept && upDoubled && downDoubled && e2eOk;
        std::printf("[qa-probes] octaver orig=%d up=%d down=%d e2e-rms=%.6f\n",
                    (int)origKept, (int)upDoubled, (int)downDoubled, (double)rms);
        std::fflush(stdout);

        report.addCheck(id, title, pass,
                        formatString("OctaveHarmonizer (the class RackSlot runs) with noteOn 60: "
                                     "octavesUp=1 emits the +12 voice (72 found=%d), octavesDown=1 "
                                     "emits the -12 voice (48 found=%d), original 60 kept=%d; "
                                     "end-to-end slot render with the slot harmonizer enabled: "
                                     "rms=%.6f finite=%d. Generated voices are summed inside the "
                                     "slot, so per-voice audio isolation is not observable from the "
                                     "outside; the doubling is verified at the MIDI processor output.",
                                     (int)upDoubled, (int)downDoubled, (int)origKept,
                                     (double)rms, (int)finite));
    } catch (const std::exception& e) {
        report.addCheck(id, title, false, juce::String("probe threw: ") + e.what());
    } catch (...) {
        report.addCheck(id, title, false, "probe threw: unknown exception");
    }
}

void runMidiFxScaleHarmonyProbe(ProbeReport& report) {
    const char* id = "dsp.midiFx.scaleHarmony";
    const char* title = "Scale harmony computes correct diatonic/fixed harmony notes";
    try {
        // OctaveHarmonizer::computeHarmonyNote is the exact static function the
        // scale-harmony mode calls; it is pure and directly verifiable, so no
        // audio inference is needed.
        const int thirdAbove = OctaveHarmonizer::computeHarmonyNote(
            60, 0, OctaveHarmonizer::ScaleMajor, 2, 0);
        const int thirdBelow = OctaveHarmonizer::computeHarmonyNote(
            60, 0, OctaveHarmonizer::ScaleMajor, -2, 0);
        const int fixedFifth = OctaveHarmonizer::computeHarmonyNote(
            60, 0, OctaveHarmonizer::ScaleMajor, OctaveHarmonizer::fixedSemisSpec(7), 0);

        const bool pass = thirdAbove == 64 && thirdBelow == 57 && fixedFifth == 67;
        std::printf("[qa-probes] scale-harmony 3rdAbove=%d 3rdBelow=%d fixed+7=%d\n",
                    thirdAbove, thirdBelow, fixedFifth);
        std::fflush(stdout);

        report.addCheck(id, title, pass,
                        formatString("computeHarmonyNote(C4, root C, major): voice +2 (3rd above) "
                                     "-> %d (want 64 = E4), voice -2 (3rd below) -> %d (want 57 = A3), "
                                     "fixed +7 semitones -> %d (want 67 = G4). Verified on the pure "
                                     "static API the scale-harmony mode calls.",
                                     thirdAbove, thirdBelow, fixedFifth));
    } catch (const std::exception& e) {
        report.addCheck(id, title, false, juce::String("probe threw: ") + e.what());
    } catch (...) {
        report.addCheck(id, title, false, "probe threw: unknown exception");
    }
}

void runMidiFxNoteRangeProbe(ProbeReport& report) {
    const char* id = "dsp.midiFx.noteRange";
    const char* title = "Note-range filtering blocks notes outside [lowNote, highNote]";
    try {
        OfflineRig rig;
        RackSlot* s0 = rig.slot(0);
        if (s0 == nullptr) {
            report.addCheck(id, title, false, "engine exposes no slot 0");
            return;
        }
        configureCommonSlot(s0);
        s0->setChainSlotSynth(0, true);
        s0->getChainSlotSettings(0).enabled.store(true);

        // Exclude note 60 from the only occupied layer.
        s0->getChainSlotSettings(0).lowNote.store(62);
        s0->getChainSlotSettings(0).highNote.store(127);
        s0->syncStripNoteRangeFromLayers();

        const bool apiBlocks60 = !s0->isNoteInRange(60);
        const bool apiPasses64 = s0->isNoteInRange(64);

        double sumSq = 0.0;
        long count = 0;
        for (int blk = 0; blk < 10; ++blk) {
            juce::MidiBuffer midi;
            if (blk == 0)
                midi.addEvent(juce::MidiMessage::noteOn(1, 60, (juce::uint8)100), 0);
            rig.renderBlock(midi);
            const OfflineRig::Stats st = rig.measureLastBlock();
            sumSq += st.sumSq;
            count += st.count;
        }
        const float rmsExcluded = count > 0 ? (float)std::sqrt(sumSq / (double)count) : 0.0f;

        // Re-include note 60 and confirm the same note now sounds.
        s0->getChainSlotSettings(0).lowNote.store(0);
        s0->syncStripNoteRangeFromLayers();
        const bool apiPasses60 = s0->isNoteInRange(60);

        sumSq = 0.0;
        count = 0;
        for (int blk = 0; blk < 10; ++blk) {
            juce::MidiBuffer midi;
            if (blk == 0)
                midi.addEvent(juce::MidiMessage::noteOn(1, 60, (juce::uint8)100), 0);
            rig.renderBlock(midi);
            const OfflineRig::Stats st = rig.measureLastBlock();
            sumSq += st.sumSq;
            count += st.count;
        }
        const float rmsIncluded = count > 0 ? (float)std::sqrt(sumSq / (double)count) : 0.0f;

        const bool pass = apiBlocks60 && apiPasses64 && apiPasses60 &&
                          rmsExcluded < 1e-4f && rmsIncluded > 1e-4f;
        std::printf("[qa-probes] note-range excluded-rms=%.6f included-rms=%.6f\n",
                    (double)rmsExcluded, (double)rmsIncluded);
        std::fflush(stdout);

        report.addCheck(id, title, pass,
                        formatString("layer range 62..127: isNoteInRange(60)=%d (want 0), "
                                     "isNoteInRange(64)=%d (want 1), rendered rms=%.6f (want < 1e-4); "
                                     "range 0..127: isNoteInRange(60)=%d (want 1), rendered "
                                     "rms=%.6f (want > 1e-4). The engine router gates incoming notes "
                                     "on RackSlot::isNoteInRange and the per-layer filter re-checks "
                                     "chainSettings[lowNote..highNote].",
                                     (int)!apiBlocks60, (int)apiPasses64, (double)rmsExcluded,
                                     (int)apiPasses60, (double)rmsIncluded));
    } catch (const std::exception& e) {
        report.addCheck(id, title, false, juce::String("probe threw: ") + e.what());
    } catch (...) {
        report.addCheck(id, title, false, "probe threw: unknown exception");
    }
}

// ---------------------------------------------------------------------------
// Probe 6: song JSON round-trip
// ---------------------------------------------------------------------------

juce::String chainTypeFlags(const RackSlot* s, int c) {
    juce::String f;
    if (s->isChainSlotSynth(c))     f += "synth ";
    if (s->isChainSlotFm(c))        f += "fm ";
    if (s->isChainSlotB3(c))        f += "b3 ";
    if (s->isChainSlotEp(c))        f += "ep ";
    if (s->isChainSlotSoundFont(c)) f += "soundfont ";
    if (s->isChainSlotPedalboard(c)) f += "pedalboard ";
    if (s->isChainSlotMidiOut(c))   f += "midiout ";
    return f.trim();
}

void runSongRoundTripProbe(ProbeReport& report) {
    const char* id = "dsp.songRoundTrip.match";
    const char* title = "Song JSON save/load round-trip (chain types, faders, mute)";
    const juce::File tmp = juce::File::getSpecialLocation(juce::File::tempDirectory)
                               .getChildFile("fanfare_qa_offline_roundtrip.json");
    try {
        FanfareEngine engA;
        RackSlot* a0 = engA.getSlot(0);
        RackSlot* a1 = engA.getSlot(1);
        RackSlot* a2 = engA.getSlot(2);
        if (a0 == nullptr || a1 == nullptr || a2 == nullptr) {
            report.addCheck(id, title, false, "engine exposes fewer than 3 slots");
            return;
        }

        // Small rig: 3 slots, different chain types, distinct fader levels,
        // one muted.
        a0->setName("QA Synth");
        a0->setChainSlotSynth(0, true);
        a0->getChainSlotSettings(0).enabled.store(true);
        a0->setChannelLevel(0.8f);
        a0->setBypass(false);

        a1->setName("QA EP");
        a1->setChainSlotEp(0, true);
        a1->getChainSlotSettings(0).enabled.store(true);
        a1->setChannelLevel(0.6f);
        a1->setBypass(false);

        a2->setName("QA B3 muted");
        a2->setChainSlotB3(0, true);
        a2->getChainSlotSettings(0).enabled.store(true);
        a2->setChannelLevel(0.5f);
        a2->setBypass(true); // the muted strip

        const juce::String json = engA.exportRigToJson();
        tmp.deleteFile();
        const bool saved = Fanfare::RigSerializer::save(tmp, json);

        FanfareEngine engB;
        bool applied = false;
        juce::String loadError;
        if (saved) {
            const auto loadResult = Fanfare::RigSerializer::load(tmp);
            if (loadResult.ok) {
                engB.applyRig(loadResult.rig);
                applied = true;
            } else {
                loadError = loadResult.errorMessage;
            }
        }

        juce::StringArray mismatches;
        if (!saved)
            mismatches.add("RigSerializer::save failed for " + tmp.getFullPathName());
        if (saved && !applied)
            mismatches.add("RigSerializer::load/applyRig failed: " + loadError);
        if (engB.getNumSlots() != engA.getNumSlots())
            mismatches.add(formatString("slot count %d != %d",
                                        engB.getNumSlots(), engA.getNumSlots()));

        if (applied) {
            for (int i = 0; i < 3; ++i) {
                const RackSlot* a = engA.getSlot(i);
                const RackSlot* b = engB.getSlot(i);
                if (a == nullptr || b == nullptr) {
                    mismatches.add(formatString("slot %d missing after load", i));
                    continue;
                }
                for (int c = 0; c < RackSlot::kMaxChainSlots; ++c) {
                    const juce::String fa = chainTypeFlags(a, c);
                    const juce::String fb = chainTypeFlags(b, c);
                    if (fa != fb)
                        mismatches.add(formatString("slot %d chain %d types '%s' != '%s'",
                                                    i, c, fa.toRawUTF8(), fb.toRawUTF8()));
                }
                if (std::fabs(a->getFohLevel() - b->getFohLevel()) > 1e-3f)
                    mismatches.add(formatString("slot %d foh level %.3f != %.3f",
                                                i, (double)a->getFohLevel(), (double)b->getFohLevel()));
                if (std::fabs(a->getIemLevel() - b->getIemLevel()) > 1e-3f)
                    mismatches.add(formatString("slot %d iem level %.3f != %.3f",
                                                i, (double)a->getIemLevel(), (double)b->getIemLevel()));
                if (a->isBypassed() != b->isBypassed())
                    mismatches.add(formatString("slot %d mute %d != %d",
                                                i, (int)a->isBypassed(), (int)b->isBypassed()));
            }
        }

        const bool pass = mismatches.isEmpty();
        std::printf("[qa-probes] song round-trip %s\n", pass ? "match" : "MISMATCH");
        std::fflush(stdout);

        report.addCheck(id, title, pass,
                        pass ? formatString("slots=%d; slots 0..2 chain types, foh/iem levels and "
                                            "mute states match (synth@0.80 live, ep@0.60 live, "
                                            "b3@0.50 muted); temp file written via "
                                            "RigSerializer::save and re-read via RigSerializer::load "
                                            "+ applyRig on a second fresh engine",
                                            engA.getNumSlots())
                             : mismatches.joinIntoString("; "));
    } catch (const std::exception& e) {
        report.addCheck(id, title, false, juce::String("probe threw: ") + e.what());
    } catch (...) {
        report.addCheck(id, title, false, "probe threw: unknown exception");
    }

    tmp.deleteFile();
    tmp.getSiblingFile(tmp.getFileName() + ".bak").deleteFile();
}

} // namespace

void runOfflineProbes(ProbeReport& report) {
    std::printf("[qa-probes] offline engine/DSP probes start\n");
    std::fflush(stdout);

    // 1. Per-instrument render probes (fresh engine each).
    runInstrumentProbe(report, ProbeInstrument::quadra);
    runInstrumentProbe(report, ProbeInstrument::doobB3);
    runInstrumentProbe(report, ProbeInstrument::hotelBarEp);
    runInstrumentProbe(report, ProbeInstrument::hairspray);
    runInstrumentProbe(report, ProbeInstrument::poloshirtFm);
    runInstrumentProbe(report, ProbeInstrument::sampler);
    runInstrumentProbe(report, ProbeInstrument::pedalboard);

    // 2. Panic decay.
    runPanicDecayProbe(report);

    // 3. FOH / IEM bus isolation.
    runBusIsolationProbe(report);

    // 4. Strip DSP chain smoke.
    runStripChainProbe(report);

    // 5. MIDI FX & note range.
    runMidiFxTransposeProbe(report);
    runMidiFxOctaverProbe(report);
    runMidiFxScaleHarmonyProbe(report);
    runMidiFxNoteRangeProbe(report);

    // 6. Song JSON round-trip.
    runSongRoundTripProbe(report);

    std::printf("[qa-probes] offline probes done checks=%d failed=%d\n",
                (int)report.checks.size(), report.numFailed());
    std::fflush(stdout);
}

} // namespace Fanfare::QA
