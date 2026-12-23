#pragma once

#include <JuceHeader.h>
#include <atomic>
#include <cmath>

namespace Fanfare {

/**
 * Lock-free, allocation-free synthesized metronome / count-in mixed
 * strictly into the IEM bus (never FOH).
 */
class IemClickTrack {
public:
  enum Mode : int { Continuous = 0, CountIn1Bar = 1, CountIn2Bars = 2 };
  enum Sound : int { Woodblock = 0, Rimshot = 1, Cowbell = 2, Beep = 3, SoftPulse = 4 };
  static constexpr double defaultBpm = 120.0;
  static constexpr int defaultBeatsPerBar = 4;

  void prepare(double sampleRate) {
    sr = sampleRate > 8000.0 ? sampleRate : 44100.0;
    resetPhase();
  }

  void setEnabled(bool on) {
    const bool prev = enabled.exchange(on, std::memory_order_acq_rel);
    if (on && !prev)
      restartPending.store(true, std::memory_order_release);
  }
  bool isEnabled() const noexcept { return enabled.load(std::memory_order_relaxed); }

  void resyncBeat1() noexcept {
    if (enabled.load(std::memory_order_relaxed))
      restartPending.store(true, std::memory_order_release);
  }

  void setBpm(float newBpm) {
    bpm.store(juce::jlimit(30.0f, 260.0f, newBpm), std::memory_order_relaxed);
  }
  float getBpm() const noexcept { return bpm.load(std::memory_order_relaxed); }

  void setBeatsPerBar(int beats) {
    beatsPerBar.store(juce::jlimit(1, 12, beats), std::memory_order_relaxed);
  }
  int getBeatsPerBar() const noexcept { return beatsPerBar.load(std::memory_order_relaxed); }

  void setMode(int m) {
    mode.store(juce::jlimit(0, 2, m), std::memory_order_relaxed);
  }
  int getMode() const noexcept { return mode.load(std::memory_order_relaxed); }

  void setLevel(float v) {
    level.store(juce::jlimit(0.0f, 1.0f, v), std::memory_order_relaxed);
  }
  float getLevel() const noexcept { return level.load(std::memory_order_relaxed); }

  void setSound(int s) noexcept {
    sound.store(juce::jlimit(0, 4, s), std::memory_order_relaxed);
  }
  int getSound() const noexcept { return sound.load(std::memory_order_relaxed); }

  int getCurrentBeat() const noexcept { return currentBeat.load(std::memory_order_relaxed); }

  void resetPhase() noexcept {
    sampleInBeat = 0;
    beatIndex = 0;
    totalBeatsPlayed = 0;
    env = 0.0f;
    phase1 = 0.0f;
    phase2 = 0.0f;
    currentBeat.store(0, std::memory_order_relaxed);
  }

  // Mixes click into iemBus (and optionally fallbackFohBus when the interface
  // has no dedicated IEM output pair so the click is not silently dropped).
  // Sets *outCountInCompleted = true on the exact block a 1-bar / 2-bar count-in finishes.
  void processIntoIem(juce::AudioBuffer<float> &iemBus, int numSamples,
                      juce::AudioBuffer<float> *fallbackFohBus = nullptr,
                      bool *outCountInCompleted = nullptr) noexcept {
    if (outCountInCompleted != nullptr)
      *outCountInCompleted = false;
    if (numSamples <= 0 || iemBus.getNumChannels() <= 0)
      return;

    const int barBeats = juce::jlimit(1, 12, beatsPerBar.load(std::memory_order_relaxed));
    if (restartPending.exchange(false, std::memory_order_acq_rel)) {
      resetPhase();
      triggerTick(barBeats > 1);
    }

    if (!enabled.load(std::memory_order_relaxed))
      return;

    const float curBpm = juce::jlimit(30.0f, 260.0f, bpm.load(std::memory_order_relaxed));
    const int curMode = mode.load(std::memory_order_relaxed);
    const float gain = level.load(std::memory_order_relaxed) * 0.45f;

    const int samplesPerBeat = juce::jmax(64, (int)std::lround(sr * 60.0 / (double)curBpm));

    float *ch0 = iemBus.getWritePointer(0);
    float *ch1 = iemBus.getNumChannels() > 1 ? iemBus.getWritePointer(1) : nullptr;
    float *fCh0 = (fallbackFohBus != nullptr && fallbackFohBus->getNumChannels() > 0)
                      ? fallbackFohBus->getWritePointer(0)
                      : nullptr;
    float *fCh1 = (fallbackFohBus != nullptr && fallbackFohBus->getNumChannels() > 1)
                      ? fallbackFohBus->getWritePointer(1)
                      : nullptr;

    for (int s = 0; s < numSamples; ++s) {
      if (sampleInBeat >= samplesPerBeat) {
        sampleInBeat = 0;
        ++totalBeatsPlayed;
        if (curMode != Continuous) {
          const int maxBeats = barBeats * (curMode == CountIn2Bars ? 2 : 1);
          if (totalBeatsPlayed >= maxBeats) {
            enabled.store(false, std::memory_order_relaxed);
            currentBeat.store(0, std::memory_order_relaxed);
            if (outCountInCompleted != nullptr)
              *outCountInCompleted = true;
            break;
          }
        }
        beatIndex = (beatIndex + 1) % barBeats;
        triggerTick(barBeats > 1 && beatIndex == 0);
      }

      if (env > 1.0e-5f) {
        phase1 += inc1;
        if (phase1 >= 1.0f) phase1 -= 1.0f;
        phase2 += inc2;
        if (phase2 >= 1.0f) phase2 -= 1.0f;

        constexpr float kTwoPi = 6.28318530717958647692f;
        float raw = 0.0f;
        switch (activeSound) {
          case Rimshot: {
            // Fast xorshift32 noise burst + woody stick resonance
            rngState ^= rngState << 13;
            rngState ^= rngState >> 17;
            rngState ^= rngState << 5;
            const float white = ((float)(int32_t)rngState) * (1.0f / 2147483648.0f);
            noiseLp += 0.42f * (white - noiseLp);
            const float tone = 0.62f * std::sin(kTwoPi * phase1) +
                               0.38f * std::sin(kTwoPi * phase2);
            raw = 0.55f * tone + 0.65f * noiseLp * noiseEnv;
            noiseEnv *= noiseDecay;
            break;
          }
          case Cowbell: {
            // Classic 808-style twin square-ish metallic partials
            const float s1 = phase1 < 0.5f ? 1.0f : -1.0f;
            const float s2 = phase2 < 0.5f ? 1.0f : -1.0f;
            raw = std::tanh(0.65f * (0.58f * s1 + 0.42f * s2));
            break;
          }
          case Beep: {
            // Clean quartz digital metronome sine beep
            raw = std::sin(kTwoPi * phase1);
            break;
          }
          case SoftPulse: {
            // Low-fatigue warm marimba-like IEM pulse
            raw = 0.85f * std::sin(kTwoPi * phase1) +
                  0.15f * std::sin(kTwoPi * phase2);
            break;
          }
          case Woodblock:
          default: {
            raw = 0.72f * std::sin(kTwoPi * phase1) +
                  0.28f * std::sin(kTwoPi * phase2);
            break;
          }
        }
        const float sig = raw * env * gain;
        ch0[s] += sig;
        if (ch1 != nullptr)
          ch1[s] += sig;
        if (fCh0 != nullptr)
          fCh0[s] += sig;
        if (fCh1 != nullptr)
          fCh1[s] += sig;
        env *= activeDecay;
      }

      ++sampleInBeat;
    }
  }

private:
  void triggerTick(bool accent) noexcept {
    const float srF = (float)sr;
    activeSound = juce::jlimit(0, 4, sound.load(std::memory_order_relaxed));
    float f1 = 1080.0f;
    float f2 = 1620.0f;
    float decaySec = accent ? 0.018f : 0.013f;

    switch (activeSound) {
      case Rimshot:
        f1 = accent ? 920.0f : 680.0f;
        f2 = accent ? 2150.0f : 1580.0f;
        decaySec = accent ? 0.015f : 0.010f;
        noiseEnv = accent ? 1.0f : 0.78f;
        noiseDecay = std::exp(-1.0f / (0.0055f * srF));
        noiseLp = 0.0f;
        break;
      case Cowbell:
        f1 = accent ? 587.0f : 540.0f;
        f2 = accent ? 845.0f : 800.0f;
        decaySec = accent ? 0.036f : 0.025f;
        break;
      case Beep:
        f1 = accent ? 1760.0f : 880.0f;
        f2 = f1;
        decaySec = accent ? 0.028f : 0.020f;
        break;
      case SoftPulse:
        f1 = accent ? 660.0f : 440.0f;
        f2 = accent ? 1320.0f : 880.0f;
        decaySec = accent ? 0.026f : 0.020f;
        break;
      case Woodblock:
      default:
        f1 = accent ? 1680.0f : 1080.0f;
        f2 = accent ? 2520.0f : 1620.0f;
        decaySec = accent ? 0.018f : 0.013f;
        break;
    }

    // Pitch count-in clicks distinctly higher (+major 3rd / brighter, tighter decay)
    // so performers immediately distinguish count-in beats from the main song click.
    if (mode.load(std::memory_order_relaxed) != Continuous) {
      f1 *= 1.25f;
      f2 *= 1.25f;
      decaySec *= 0.85f;
    }

    inc1 = f1 / srF;
    inc2 = f2 / srF;
    phase1 = 0.0f;
    phase2 = 0.0f;
    activeDecay = std::exp(-1.0f / (decaySec * srF));
    env = accent ? 1.0f : 0.68f;
    currentBeat.store(beatIndex + 1, std::memory_order_relaxed);
  }

  double sr = 44100.0;
  std::atomic<bool> enabled{false};
  std::atomic<bool> restartPending{false};
  std::atomic<float> bpm{(float)defaultBpm};
  std::atomic<int> beatsPerBar{defaultBeatsPerBar};
  std::atomic<int> mode{Continuous};
  std::atomic<int> sound{Woodblock};
  std::atomic<float> level{0.55f};
  std::atomic<int> currentBeat{0};

  int sampleInBeat = 0;
  int beatIndex = 0;
  int totalBeatsPlayed = 0;
  int activeSound = Woodblock;
  float env = 0.0f;
  float activeDecay = 0.998f;
  float noiseEnv = 0.0f;
  float noiseDecay = 0.99f;
  float noiseLp = 0.0f;
  uint32_t rngState = 0x12345678u;
  float phase1 = 0.0f, phase2 = 0.0f;
  float inc1 = 0.0f, inc2 = 0.0f;
};

} // namespace Fanfare
