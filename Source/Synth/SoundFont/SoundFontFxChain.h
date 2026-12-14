#pragma once

#include <JuceHeader.h>
#include <algorithm>
#include <cmath>
#include <vector>

#include "../../LushReverb.h"
#include "../B3/B3Leslie122.h"
#include "../dsp/JunoChorus.h"

namespace Fanfare {

/** Shared stereo post-FX chain for the SoundFont player:
    Amp/Drive -> Mod FX (Tremolo/Leslie) -> Chorus/Phaser/Flanger -> Delay (PingPong/Stereo/Tape/Slap)
    -> Lush Reverb (Hall/Room/Plate) -> 3-Band Sweepable EQ. */
class SoundFontFxChain {
public:
    enum ModFxType : int { ModOff = 0, ModTremolo = 1, ModLeslie = 2 };
    enum AmpDriveType : int { AmpOff = 0, AmpTubeWarm = 1, AmpTwin = 2, AmpOverdrive = 3 };
    enum ChorusModType : int { ChorusJuno = 0, ChorusPhaser = 1, ChorusFlanger = 2 };
    enum DelayType : int { DelayPingPong = 0, DelayStereo = 1, DelayTape = 2, DelaySlapback = 3 };
    enum ReverbType : int { RevHall = 0, RevRoom = 1, RevPlate = 2 };

    static constexpr float kAudibleThreshold = 0.001f;
    static constexpr float kMinEqGainDb = 0.05f;
    static constexpr float kDelayMinMs = 40.0f;
    static constexpr float kDelayMaxMs = 800.0f;
    static constexpr float kDelayMaxFeedback = 0.80f;

    void prepare(double sampleRate, int maxBlockSize) {
        sr = sampleRate > 8000.0 ? sampleRate : 44100.0;
        leslie.prepare(sr);
        leslie.setCabinetType(B3::Leslie122::Cab122Open);
        leslie.setRoomMix(0.18f);
        leslieDryL.assign(static_cast<size_t>(juce::jmax(1024, maxBlockSize)), 0.0f);
        leslieDryR.assign(static_cast<size_t>(juce::jmax(1024, maxBlockSize)), 0.0f);
        leslieMixSmoother.prepare(sr, kSmoothSec, 1.0f);
        tremoloPhase = 0.0;
        leslieWasActive = false;
        chorus.prepare(sr);
        reverb.prepare(sr);
        chorusMixSmoother.prepare(sr, kSmoothSec, 0.0f);
        delayTimeSmoother.prepare(sr, kDelaySmoothSec, 0.32f * (float)sr);

        const int maxDelaySamples = static_cast<int>(std::ceil(sr * (kDelayMaxMs * 0.001f))) + 64;
        delayLineL.setMaximumDelayInSamples(maxDelaySamples);
        delayLineR.setMaximumDelayInSamples(maxDelaySamples);
        const int maxFlangeSamples = static_cast<int>(std::ceil(sr * 0.015)) + 32;
        flangeLineL.setMaximumDelayInSamples(maxFlangeSamples);
        flangeLineR.setMaximumDelayInSamples(maxFlangeSamples);
        juce::dsp::ProcessSpec spec{sr, static_cast<juce::uint32>(juce::jmax(1, maxBlockSize)), 1};
        delayLineL.prepare(spec);
        delayLineR.prepare(spec);
        delayLineL.reset();
        delayLineR.reset();
        flangeLineL.prepare(spec);
        flangeLineR.prepare(spec);
        flangeLineL.reset();
        flangeLineR.reset();
        delayDampL = 0.0f;
        delayDampR = 0.0f;
        tapeWowPhase = 0.0;
        phaserPhase = 0.0;
        flangerPhase = 0.0;
        phaserApL.fill(0.0f);
        phaserApR.fill(0.0f);
        phaserFbL = phaserFbR = 0.0f;
        flangeFbL = flangeFbR = 0.0f;
        ampToneStateL = ampToneStateR = 0.0f;
        ampCabStateL = ampCabStateR = 0.0f;
        ampDcInL = ampDcOutL = ampDcInR = ampDcOutR = 0.0f;

        for (int i = 0; i < 3; ++i) {
            eqL[i].prepare(spec);
            eqR[i].prepare(spec);
            eqL[i].reset();
            eqR[i].reset();
        }
        lastLowFreq = lastMidFreq = lastHighFreq = -1.0f;
        lastLowGain = lastMidGain = lastHighGain = 999.0f;
    }

    void reset() {
        leslie.reset();
        leslieWasActive = false;
        tremoloPhase = 0.0;
        reverb.reset();
        reverbWasActive = false;
        delayLineL.reset();
        delayLineR.reset();
        flangeLineL.reset();
        flangeLineR.reset();
        delayDampL = 0.0f;
        delayDampR = 0.0f;
        delayWasActive = false;
        tapeWowPhase = 0.0;
        phaserPhase = 0.0;
        flangerPhase = 0.0;
        phaserApL.fill(0.0f);
        phaserApR.fill(0.0f);
        phaserFbL = phaserFbR = 0.0f;
        flangeFbL = flangeFbR = 0.0f;
        ampToneStateL = ampToneStateR = 0.0f;
        ampCabStateL = ampCabStateR = 0.0f;
        ampDcInL = ampDcOutL = ampDcInR = ampDcOutR = 0.0f;
        for (int i = 0; i < 3; ++i) {
            eqL[i].reset();
            eqR[i].reset();
        }
    }

    struct Params {
        int ampType = 0;         // 0=Off, 1=Tube Warm, 2=Twin Amp, 3=Overdrive
        float ampDrive = 0.35f;  // 0..1
        float ampTone = 0.55f;   // 0..1
        float ampMix = 1.0f;     // 0..1
        float ampLevel = 0.5f;   // 0..1 (0.5 = unity)

        int modFxType = 0;       // 0 = Off, 1 = Stereo Tremolo, 2 = Leslie 122 Rotary
        float modFxRate = 0.45f; // Tremolo rate (0.8..10 Hz) / Leslie warmth
        float modFxDepth = 0.65f;// Tremolo depth / Leslie stereo width
        bool leslieFast = false; // Leslie Fast/Slow speed
        float leslieMix = 1.0f;  // Leslie dry/wet mix (0..1)

        int chorusType = 0;      // 0=Juno Chorus, 1=Phaser, 2=Flanger
        float chorusMix = 0.0f;
        float chorusRate = 0.45f;
        float chorusDepth = 0.55f;
        float chorusFeedback = 0.35f;

        int delayType = 0;       // 0=Ping-Pong, 1=Stereo, 2=Tape, 3=Slapback
        float delayMix = 0.0f;
        float delayTimeMs = 320.0f;
        float delayFeedback = 0.35f;
        float delayTone = 0.65f;

        int reverbType = 0;      // 0=Hall, 1=Room, 2=Plate
        float reverbMix = 0.0f;
        float reverbSize = 0.35f;
        float reverbDamping = 0.50f;

        float eqLowFreq = 110.0f;
        float eqLowGainDb = 0.0f;
        float eqMidFreq = 1200.0f;
        float eqMidGainDb = 0.0f;
        float eqHighFreq = 6500.0f;
        float eqHighGainDb = 0.0f;
    };

    void process(float* left, float* right, int numSamples, const Params& p) {
        if (left == nullptr || right == nullptr || numSamples <= 0)
            return;

        processAmpDrive(left, right, numSamples, p);
        processModFx(left, right, numSamples, p);
        processSpatialMod(left, right, numSamples, p);
        processDelay(left, right, numSamples, p);
        processReverb(left, right, numSamples, p);
        processEq(left, right, numSamples, p);
    }

    /** Per-part lightweight insert chain: Amp/Drive -> Chorus/Phaser/Flanger -> Delay -> 3-Band EQ. */
    void processInsert(float* left, float* right, int numSamples, const Params& p) {
        if (left == nullptr || right == nullptr || numSamples <= 0)
            return;
        processAmpDrive(left, right, numSamples, p);
        processSpatialMod(left, right, numSamples, p);
        processDelay(left, right, numSamples, p);
        processEq(left, right, numSamples, p);
    }

    /** Shared master bus: Mod FX (Tremolo / Leslie 122) on main, plus shared LushReverb on revSendL/R. */
    void processSharedBus(float* mainL, float* mainR,
                          float* revSendL, float* revSendR,
                          int numSamples, const Params& p) {
        if (mainL == nullptr || mainR == nullptr || numSamples <= 0)
            return;
        processModFx(mainL, mainR, numSamples, p);
        if (revSendL != nullptr && revSendR != nullptr && p.reverbMix > kAudibleThreshold) {
            const float rawMix = juce::jlimit(0.0f, 1.0f, p.reverbMix);
            const float rawSize = juce::jlimit(0.0f, 1.0f, p.reverbSize);
            const float damp = juce::jlimit(0.05f, 0.95f, p.reverbDamping);
            const float shapedWet = std::pow(rawMix, kReverbMixCurve) * kReverbMaxWet;
            const float shapedSize = std::pow(rawSize, kReverbSizeCurve) * kReverbMaxSize;
            auto ch = FanfareDSP::LushReverb::Hall;
            if (p.reverbType == RevRoom)
                ch = FanfareDSP::LushReverb::Room;
            else if (p.reverbType == RevPlate)
                ch = FanfareDSP::LushReverb::Plate;
            reverb.processStereo(revSendL, revSendR, numSamples, ch, shapedSize, damp, shapedWet, 0.0f);
            reverbWasActive = true;
            for (int i = 0; i < numSamples; ++i) {
                mainL[i] += revSendL[i];
                mainR[i] += revSendR[i];
            }
        } else if (reverbWasActive) {
            reverb.reset();
            reverbWasActive = false;
        }
    }

private:
    static constexpr double kSmoothSec = 0.02;
    static constexpr double kDelaySmoothSec = 0.04;
    static constexpr float kChorusRate = 0.6f;
    static constexpr float kChorusDepth = 0.5f;
    static constexpr float kReverbDamping = 0.50f;
    static constexpr float kReverbDryDuck = 0.25f;
    static constexpr float kReverbMixCurve = 1.75f;
    static constexpr float kReverbMaxWet = 0.55f;
    static constexpr float kReverbSizeCurve = 1.60f;
    static constexpr float kReverbMaxSize = 0.85f;
    static constexpr float kDelayMixCurve = 1.75f;
    static constexpr float kDelayMaxWet = 0.55f;
    static constexpr float kFeedbackDampCoeff = 0.32f;
    static constexpr float kMidBandQ = 1.0f;

    void processAmpDrive(float* left, float* right, int numSamples, const Params& p) {
        if (p.ampType <= AmpOff)
            return;
        const float mix = juce::jlimit(0.0f, 1.0f, p.ampMix);
        if (mix <= kAudibleThreshold)
            return;
        const float drive = juce::jlimit(0.0f, 1.0f, p.ampDrive);
        const float tone = juce::jlimit(0.0f, 1.0f, p.ampTone);
        const float outGain = 0.25f + juce::jlimit(0.0f, 1.0f, p.ampLevel) * 1.50f;

        const float preGain = (p.ampType == AmpTubeWarm)
            ? (1.2f + drive * 4.5f)
            : (p.ampType == AmpTwin)
                ? (1.5f + drive * 7.5f)
                : (2.2f + drive * 12.0f);
        const float asymBias = (p.ampType == AmpTubeWarm) ? 0.14f : (p.ampType == AmpTwin ? 0.10f : 0.06f);
        const float toneHz = 1200.0f + tone * 7800.0f;
        const float toneAlpha = static_cast<float>(1.0 - std::exp(-juce::MathConstants<double>::twoPi * toneHz / sr));
        const float cabHz = (p.ampType == AmpTubeWarm) ? 9500.0f : (p.ampType == AmpTwin ? 4800.0f : 3800.0f);
        const float cabAlpha = static_cast<float>(1.0 - std::exp(-juce::MathConstants<double>::twoPi * cabHz / sr));
        const float normScale = 1.0f / std::tanh(1.0f + preGain * 0.28f);

        auto shapeSample = [&](float x, float& dcIn, float& dcOut, float& tState, float& cState) -> float {
            const float driven = x * preGain + asymBias * (x * x);
            float sat = (p.ampType == AmpTubeWarm)
                ? (driven / (1.0f + std::abs(driven) * 0.72f))
                : std::tanh(driven);
            // Simple DC blocker after asymmetric bias
            const float dc = sat - dcIn + 0.995f * dcOut;
            dcIn = sat;
            dcOut = dc;
            tState += (dc - tState) * toneAlpha;
            cState += (tState - cState) * cabAlpha;
            return cState * normScale * outGain;
        };

        for (int i = 0; i < numSamples; ++i) {
            const float dryL = left[i], dryR = right[i];
            const float wetL = shapeSample(dryL, ampDcInL, ampDcOutL, ampToneStateL, ampCabStateL);
            const float wetR = shapeSample(dryR, ampDcInR, ampDcOutR, ampToneStateR, ampCabStateR);
            left[i] = dryL * (1.0f - mix) + wetL * mix;
            right[i] = dryR * (1.0f - mix) + wetR * mix;
        }
    }

    void processSpatialMod(float* left, float* right, int numSamples, const Params& p) {
        const float mix = juce::jlimit(0.0f, 1.0f, p.chorusMix);
        if (p.chorusType == ChorusJuno) {
            chorusMixSmoother.setTarget(mix);
            if (mix > kAudibleThreshold || chorusMixSmoother.current > kAudibleThreshold) {
                const float rate = juce::jlimit(0.05f, 1.0f, p.chorusRate);
                const float depth = juce::jlimit(0.05f, 1.0f, p.chorusDepth);
                chorus.process(left, right, numSamples, 1, rate, depth, chorusMixSmoother);
            }
            return;
        }
        if (mix <= kAudibleThreshold)
            return;

        if (p.chorusType == ChorusPhaser) {
            // Musical exponential taper: 0.05 Hz (0%) -> 0.39 Hz (50% sweet spot) -> 3.0 Hz (100%)
            const double normRate = static_cast<double>(juce::jlimit(0.0f, 1.0f, p.chorusRate));
            const double rateHz = 0.05 * std::pow(60.0, normRate);
            const float depth = juce::jlimit(0.05f, 1.0f, p.chorusDepth);
            const float fb = juce::jlimit(0.0f, 0.82f, p.chorusFeedback * 0.82f);
            const double phaseInc = juce::MathConstants<double>::twoPi * rateHz / sr;
            for (int i = 0; i < numSamples; ++i) {
                const float lfoL = 0.5f + 0.5f * static_cast<float>(std::sin(phaserPhase));
                const float lfoR = 0.5f + 0.5f * static_cast<float>(std::cos(phaserPhase));
                // Exponential sweep (180 Hz .. 3200 Hz) for lush vintage EP swoosh
                const float freqL = 180.0f * std::pow(18.0f, depth * lfoL);
                const float freqR = 180.0f * std::pow(18.0f, depth * lfoR);
                const float wL = static_cast<float>(std::tan(juce::MathConstants<double>::pi * freqL / sr));
                const float wR = static_cast<float>(std::tan(juce::MathConstants<double>::pi * freqR / sr));
                const float aL = (wL - 1.0f) / (wL + 1.0f);
                const float aR = (wR - 1.0f) / (wR + 1.0f);

                float xL = left[i] + phaserFbL * fb;
                float xR = right[i] + phaserFbR * fb;
                for (int st = 0; st < 6; ++st) {
                    const float yL = aL * xL + phaserApL[(size_t)st];
                    phaserApL[(size_t)st] = xL - aL * yL;
                    xL = yL;
                    const float yR = aR * xR + phaserApR[(size_t)st];
                    phaserApR[(size_t)st] = xR - aR * yR;
                    xR = yR;
                }
                phaserFbL = juce::jlimit(-2.0f, 2.0f, xL);
                phaserFbR = juce::jlimit(-2.0f, 2.0f, xR);
                left[i] = left[i] * (1.0f - 0.5f * mix) + xL * (0.5f * mix);
                right[i] = right[i] * (1.0f - 0.5f * mix) + xR * (0.5f * mix);
                phaserPhase += phaseInc;
                if (phaserPhase >= juce::MathConstants<double>::twoPi)
                    phaserPhase -= juce::MathConstants<double>::twoPi;
            }
        } else if (p.chorusType == ChorusFlanger) {
            // Musical exponential taper: 0.04 Hz (0%) -> 0.28 Hz (50% sweet spot) -> 2.0 Hz (100%)
            const double normRate = static_cast<double>(juce::jlimit(0.0f, 1.0f, p.chorusRate));
            const double rateHz = 0.04 * std::pow(50.0, normRate);
            const float depth = juce::jlimit(0.0f, 1.0f, p.chorusDepth);
            const float fb = juce::jlimit(0.0f, 0.78f, p.chorusFeedback * 0.78f);
            const double phaseInc = juce::MathConstants<double>::twoPi * rateHz / sr;
            const float minMs = 0.6f;
            const float sweepMs = 0.4f + depth * 5.2f;
            for (int i = 0; i < numSamples; ++i) {
                const float lfoL = 0.5f + 0.5f * static_cast<float>(std::sin(flangerPhase));
                const float lfoR = 0.5f + 0.5f * static_cast<float>(std::sin(flangerPhase + 1.5707963));
                const float dL = (minMs + lfoL * sweepMs) * 0.001f * static_cast<float>(sr);
                const float dR = (minMs + lfoR * sweepMs) * 0.001f * static_cast<float>(sr);
                const float tapL = flangeLineL.popSample(0, dL, true);
                const float tapR = flangeLineR.popSample(0, dR, true);
                flangeLineL.pushSample(0, juce::jlimit(-2.0f, 2.0f, left[i] + tapL * fb));
                flangeLineR.pushSample(0, juce::jlimit(-2.0f, 2.0f, right[i] + tapR * fb));
                left[i] = left[i] * (1.0f - 0.5f * mix) + tapL * (0.5f * mix);
                right[i] = right[i] * (1.0f - 0.5f * mix) + tapR * (0.5f * mix);
                flangerPhase += phaseInc;
                if (flangerPhase >= juce::MathConstants<double>::twoPi)
                    flangerPhase -= juce::MathConstants<double>::twoPi;
            }
        }
    }

    void processReverb(float* left, float* right, int numSamples, const Params& p) {
        if (p.reverbMix > kAudibleThreshold) {
            const float rawMix = juce::jlimit(0.0f, 1.0f, p.reverbMix);
            const float rawSize = juce::jlimit(0.0f, 1.0f, p.reverbSize);
            const float damp = juce::jlimit(0.05f, 0.95f, p.reverbDamping);
            const float shapedWet = std::pow(rawMix, kReverbMixCurve) * kReverbMaxWet;
            const float shapedSize = std::pow(rawSize, kReverbSizeCurve) * kReverbMaxSize;
            const float dryGain = 1.0f - shapedWet * kReverbDryDuck;
            auto ch = FanfareDSP::LushReverb::Hall;
            if (p.reverbType == RevRoom)
                ch = FanfareDSP::LushReverb::Room;
            else if (p.reverbType == RevPlate)
                ch = FanfareDSP::LushReverb::Plate;
            reverb.processStereo(left, right, numSamples, ch, shapedSize, damp, shapedWet, dryGain);
            reverbWasActive = true;
        } else if (reverbWasActive) {
            reverb.reset();
            reverbWasActive = false;
        }
    }

    void processModFx(float* left, float* right, int numSamples, const Params& p) {
        if (p.modFxType == ModTremolo) {
            if (leslieWasActive) {
                leslie.reset();
                leslieWasActive = false;
            }
            const float depth = juce::jlimit(0.0f, 1.0f, p.modFxDepth);
            if (depth <= kAudibleThreshold)
                return;
            const double rateHz = 0.8 + 9.2 * static_cast<double>(juce::jlimit(0.0f, 1.0f, p.modFxRate));
            const double phaseInc = juce::MathConstants<double>::twoPi * rateHz / sr;
            for (int i = 0; i < numSamples; ++i) {
                const float s = static_cast<float>(std::sin(tremoloPhase));
                const float gainL = 1.0f - depth * 0.5f * (1.0f - s);
                const float gainR = 1.0f - depth * 0.5f * (1.0f + s);
                left[i] *= gainL;
                right[i] *= gainR;
                tremoloPhase += phaseInc;
                if (tremoloPhase >= juce::MathConstants<double>::twoPi)
                    tremoloPhase -= juce::MathConstants<double>::twoPi;
            }
        } else if (p.modFxType == ModLeslie) {
            const float targetMix = juce::jlimit(0.0f, 1.0f, p.leslieMix);
            if (!leslieWasActive)
                leslieMixSmoother.reset(targetMix);
            leslieMixSmoother.setTarget(targetMix);
            if (targetMix <= kAudibleThreshold && leslieMixSmoother.current <= kAudibleThreshold) {
                if (leslieWasActive) {
                    leslie.reset();
                    leslieWasActive = false;
                }
                return;
            }
            leslie.setBypass(false);
            leslie.setMode(p.leslieFast ? B3::Leslie122::Fast : B3::Leslie122::Slow);
            leslie.setMicSpread(0.30f + 0.65f * juce::jlimit(0.0f, 1.0f, p.modFxDepth));
            leslie.setWarmth(0.20f + 0.65f * juce::jlimit(0.0f, 1.0f, p.modFxRate));
            if (targetMix >= 0.999f && leslieMixSmoother.current >= 0.999f) {
                leslie.process(left, right, numSamples);
            } else {
                const int chunkCapacity = static_cast<int>(leslieDryL.size());
                for (int offset = 0; offset < numSamples; offset += chunkCapacity) {
                    const int n = juce::jmin(chunkCapacity, numSamples - offset);
                    float* l = left + offset;
                    float* r = right + offset;
                    std::copy_n(l, n, leslieDryL.data());
                    std::copy_n(r, n, leslieDryR.data());
                    leslie.process(l, r, n);
                    for (int i = 0; i < n; ++i) {
                        const float wet = leslieMixSmoother.next();
                        const float dry = 1.0f - wet;
                        l[i] = leslieDryL[static_cast<size_t>(i)] * dry + l[i] * wet;
                        r[i] = leslieDryR[static_cast<size_t>(i)] * dry + r[i] * wet;
                    }
                }
            }
            leslieWasActive = true;
        } else if (leslieWasActive) {
            leslie.reset();
            leslieWasActive = false;
        }
    }

    void processDelay(float* left, float* right, int numSamples, const Params& p) {
        const float rawMix = juce::jlimit(0.0f, 1.0f, p.delayMix);
        if (rawMix <= kAudibleThreshold) {
            if (delayWasActive) {
                delayLineL.reset();
                delayLineR.reset();
                delayDampL = 0.0f;
                delayDampR = 0.0f;
                delayWasActive = false;
            }
            return;
        }
        delayWasActive = true;
        const float mix = std::pow(rawMix, kDelayMixCurve) * kDelayMaxWet;

        const float fb = (p.delayType == DelaySlapback)
            ? juce::jlimit(0.0f, 0.35f, p.delayFeedback * 0.45f)
            : juce::jlimit(0.0f, kDelayMaxFeedback, p.delayFeedback);
        const float timeMs = (p.delayType == DelaySlapback)
            ? (40.0f + (juce::jlimit(kDelayMinMs, kDelayMaxMs, p.delayTimeMs) - kDelayMinMs) * (120.0f / (kDelayMaxMs - kDelayMinMs)))
            : juce::jlimit(kDelayMinMs, kDelayMaxMs, p.delayTimeMs);
        const float targetSamples = timeMs * 0.001f * static_cast<float>(sr);
        delayTimeSmoother.setTarget(targetSamples);
        const float dampAlpha = (p.delayType == DelayTape)
            ? (0.12f + juce::jlimit(0.0f, 1.0f, p.delayTone) * 0.45f)
            : (0.20f + juce::jlimit(0.0f, 1.0f, p.delayTone) * 0.72f);
        const double wowInc = juce::MathConstants<double>::twoPi * 0.55 / sr;

        for (int i = 0; i < numSamples; ++i) {
            float dSamples = delayTimeSmoother.next();
            if (p.delayType == DelayTape) {
                const float wow = static_cast<float>(std::sin(tapeWowPhase)) * (0.0018f * static_cast<float>(sr));
                dSamples = juce::jmax(16.0f, dSamples + wow);
                tapeWowPhase += wowInc;
                if (tapeWowPhase >= juce::MathConstants<double>::twoPi)
                    tapeWowPhase -= juce::MathConstants<double>::twoPi;
            }
            const float dSamplesR = (p.delayType == DelayPingPong) ? (dSamples * 0.75f)
                                  : (p.delayType == DelaySlapback ? dSamples * 0.96f : dSamples);
            const float tapL = delayLineL.popSample(0, dSamples, true);
            const float tapR = delayLineR.popSample(0, dSamplesR, true);

            delayDampL += (tapL - delayDampL) * dampAlpha;
            delayDampR += (tapR - delayDampR) * dampAlpha;

            float fbL = delayDampL;
            float fbR = delayDampR;
            if (p.delayType == DelayTape) {
                fbL = std::tanh(fbL * 1.35f) * 0.85f;
                fbR = std::tanh(fbR * 1.35f) * 0.85f;
            }

            if (p.delayType == DelayPingPong) {
                delayLineL.pushSample(0, left[i] + fbR * fb);
                delayLineR.pushSample(0, right[i] + fbL * fb);
            } else {
                delayLineL.pushSample(0, left[i] + fbL * fb);
                delayLineR.pushSample(0, right[i] + fbR * fb);
            }

            left[i] += tapL * mix;
            right[i] += tapR * mix;
        }
    }

    void processEq(float* left, float* right, int numSamples, const Params& p) {
        const bool lowActive = std::abs(p.eqLowGainDb) > kMinEqGainDb;
        const bool midActive = std::abs(p.eqMidGainDb) > kMinEqGainDb;
        const bool highActive = std::abs(p.eqHighGainDb) > kMinEqGainDb;
        if (!lowActive && !midActive && !highActive)
            return;

        updateEqCoefficients(p);

        for (int i = 0; i < numSamples; ++i) {
            float l = left[i];
            float r = right[i];
            if (lowActive) {
                l = eqL[0].processSample(l);
                r = eqR[0].processSample(r);
            }
            if (midActive) {
                l = eqL[1].processSample(l);
                r = eqR[1].processSample(r);
            }
            if (highActive) {
                l = eqL[2].processSample(l);
                r = eqR[2].processSample(r);
            }
            left[i] = l;
            right[i] = r;
        }
    }

    void updateEqCoefficients(const Params& p) {
        const float lowF = juce::jlimit(40.0f, 400.0f, p.eqLowFreq);
        const float midF = juce::jlimit(250.0f, 6000.0f, p.eqMidFreq);
        const float highF = juce::jlimit(2000.0f, static_cast<float>(sr * 0.45), p.eqHighFreq);
        const float lowG = juce::jlimit(-12.0f, 12.0f, p.eqLowGainDb);
        const float midG = juce::jlimit(-12.0f, 12.0f, p.eqMidGainDb);
        const float highG = juce::jlimit(-12.0f, 12.0f, p.eqHighGainDb);

        if (std::abs(lowF - lastLowFreq) > 0.5f || std::abs(lowG - lastLowGain) > 0.02f) {
            auto c = juce::dsp::IIR::Coefficients<float>::makeLowShelf(
                sr, lowF, 0.7071f, juce::Decibels::decibelsToGain(lowG));
            *eqL[0].coefficients = *c;
            *eqR[0].coefficients = *c;
            lastLowFreq = lowF;
            lastLowGain = lowG;
        }
        if (std::abs(midF - lastMidFreq) > 1.0f || std::abs(midG - lastMidGain) > 0.02f) {
            auto c = juce::dsp::IIR::Coefficients<float>::makePeakFilter(
                sr, midF, kMidBandQ, juce::Decibels::decibelsToGain(midG));
            *eqL[1].coefficients = *c;
            *eqR[1].coefficients = *c;
            lastMidFreq = midF;
            lastMidGain = midG;
        }
        if (std::abs(highF - lastHighFreq) > 1.0f || std::abs(highG - lastHighGain) > 0.02f) {
            auto c = juce::dsp::IIR::Coefficients<float>::makeHighShelf(
                sr, highF, 0.7071f, juce::Decibels::decibelsToGain(highG));
            *eqL[2].coefficients = *c;
            *eqR[2].coefficients = *c;
            lastHighFreq = highF;
            lastHighGain = highG;
        }
    }

    double sr = 44100.0;
    B3::Leslie122 leslie;
    std::vector<float> leslieDryL, leslieDryR;
    FanfareSynth::Dsp::OnePoleSmoother leslieMixSmoother;
    double tremoloPhase = 0.0;
    bool leslieWasActive = false;
    FanfareSynth::Dsp::JunoChorus chorus;
    FanfareDSP::LushReverb reverb;
    bool reverbWasActive = false;
    FanfareSynth::Dsp::OnePoleSmoother chorusMixSmoother;
    FanfareSynth::Dsp::OnePoleSmoother delayTimeSmoother;
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Linear> delayLineL{48000};
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Linear> delayLineR{48000};
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Linear> flangeLineL{1024};
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Linear> flangeLineR{1024};
    float delayDampL = 0.0f, delayDampR = 0.0f;
    bool delayWasActive = false;
    double tapeWowPhase = 0.0;
    double phaserPhase = 0.0, flangerPhase = 0.0;
    std::array<float, 6> phaserApL{}, phaserApR{};
    float phaserFbL = 0.0f, phaserFbR = 0.0f;
    float flangeFbL = 0.0f, flangeFbR = 0.0f;
    float ampToneStateL = 0.0f, ampToneStateR = 0.0f;
    float ampCabStateL = 0.0f, ampCabStateR = 0.0f;
    float ampDcInL = 0.0f, ampDcOutL = 0.0f, ampDcInR = 0.0f, ampDcOutR = 0.0f;
    juce::dsp::IIR::Filter<float> eqL[3], eqR[3];
    float lastLowFreq = -1.0f, lastMidFreq = -1.0f, lastHighFreq = -1.0f;
    float lastLowGain = 999.0f, lastMidGain = 999.0f, lastHighGain = 999.0f;
};

} // namespace Fanfare
