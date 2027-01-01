#pragma once

#include <JuceHeader.h>
#include <array>
#include <atomic>
#include <cmath>
#include <vector>

#include "../../LushReverb.h"
#include "../../SoundLibrary/SoundLibraryStore.h"
#include "../../SoundLibrary/SoundLibraryUserPatches.h"
#include "../PKCubedPiano/PKCubedPianoProcessor.h"
#include "../SoundFont/SoundFontProcessor.h"
#include "../dsp/SynthEq3Band.h"

namespace Fanfare {

// ---------------------------------------------------------------------------
// Grand73Processor - Dedicated Concert Grand studio instrument for Fanfare.
// Locks to the single shared Concert Grand SF2 from Fanfare's Sound Library
// and shapes it through 5-band Tone EQ + Analog warmth, Room Spaces
// (Hall/Stage/Studio/Chamber + Close/Room mic), Velocity Curve shaping,
// CC64 Half-Pedal, CC11 Expression, CC67 Soft Pedal, and lock-free UI
// keyboard feedback. Zero heap allocations in processBlock.
// ---------------------------------------------------------------------------
class Grand73Processor {
public:
  enum class PianoBody : int {
    ChateauGrand = 0,
    YamahaGrand = 1,
    FamilyUpright = 2,
    FamilyUprightFelt = 3,
    Count = 4
  };

  static constexpr int kNumFactoryPresets = 5;
  static constexpr int kNumVelPoints = 5;
  static constexpr int kPreDelayBufSize = 8192;
  static constexpr int kPreDelayMask = kPreDelayBufSize - 1;

  struct FactoryPreset {
    const char *name;
    bool eqOn, eqAnalog;
    float low, lowMid, highMid, high, air;
    int roomMode; // 0=Hall, 1=Stage, 2=Studio, 3=Chamber
    float size, decay, preDelayMs, damp, mix;
    bool roomPerspective;
    int velMode; // 0=Soft, 1=Linear, 2=Hard
    float velCurve;
    int velMin, velMax;
    bool halfPedal;
    int cc67Soft;
  };

  static const std::array<FactoryPreset, kNumFactoryPresets> &factoryPresets() {
    static const std::array<FactoryPreset, kNumFactoryPresets> kPresets = {{
        {"1973 Studio", true, true, 1.8f, -1.2f, 2.4f, 0.5f, 2.1f,
         3, 0.36f, 0.32f, 10.0f, 0.58f, 0.11f, false, 1, 0.0f, 1, 127, true, 0},
        {"Intimate Felt Stage", true, true, 1.2f, 0.8f, -1.4f, -3.2f, -2.5f,
         1, 0.44f, 0.40f, 12.0f, 0.68f, 0.22f, false, 0, -0.35f, 1, 118, true, 48},
        {"Cathedral Concert Hall", true, true, 1.0f, -0.6f, 1.2f, 0.8f, 1.6f,
         0, 0.88f, 0.84f, 36.0f, 0.34f, 0.46f, true, 1, 0.0f, 1, 127, true, 0},
        {"Bright Pop Studio", true, false, -0.5f, -2.0f, 3.2f, 2.2f, 3.0f,
         2, 0.32f, 0.28f, 8.0f, 0.52f, 0.16f, false, 2, 0.35f, 12, 127, true, 0},
        {"Warm Jazz Chamber", true, true, 2.2f, 1.0f, -0.4f, -1.2f, 0.4f,
         3, 0.54f, 0.48f, 16.0f, 0.58f, 0.30f, true, 0, -0.20f, 1, 122, true, 20},
    }};
    return kPresets;
  }

  static std::vector<juce::String> factoryPresetNames() {
    std::vector<juce::String> names;
    names.reserve(kNumFactoryPresets);
    for (const auto &p : factoryPresets())
      names.emplace_back(p.name);
    return names;
  }

  static juce::File locateConcertGrandSf2(const juce::File &soundLibraryRoot) {
    auto &store = UserSoundPatchStore::getInstance();
    if (soundLibraryRoot.isDirectory())
      store.refresh(soundLibraryRoot);
    for (const auto &up : store.patches()) {
      const auto lower = up.name.toLowerCase();
      if (lower.contains("chateau") || lower.contains("fanfare grand")) {
        const juce::File f(up.sf2Path);
        if (f.existsAsFile())
          return f;
      }
    }
    if (soundLibraryRoot.isDirectory()) {
      const auto matches = soundLibraryRoot.findChildFiles(
          juce::File::findFiles, true, "*Chateau*Grand*.sf2");
      if (!matches.isEmpty())
        return matches[0];
    }
    return {};
  }

  static juce::File locatePkCubedBank(const juce::File &soundLibraryRoot,
                                      PianoBody body) {
    const char *fileName = nullptr;
    if (body == PianoBody::YamahaGrand)
      fileName = "yamaha_grand_bank.bin";
    else if (body == PianoBody::FamilyUpright ||
             body == PianoBody::FamilyUprightFelt)
      fileName = "upright_bank.bin";
    else
      return {};

    auto searchRoot = [&](const juce::File &root) -> juce::File {
      if (!root.isDirectory())
        return {};
      const auto sub = root.getChildFile("pkcubed").getChildFile(fileName);
      if (sub.existsAsFile())
        return sub;
      const auto direct = root.getChildFile(fileName);
      if (direct.existsAsFile())
        return direct;
      return {};
    };

    if (auto f = searchRoot(soundLibraryRoot); f.existsAsFile())
      return f;

    // Also check SoundLibraryStore's active Library root (where Sound Library
    // downloads place pkcubed/<fileName>).
    if (auto f = searchRoot(SoundLibraryStore::getInstance().libraryRoot());
        f.existsAsFile())
      return f;

    // Dev staging fallback for local testing before Sound Library hosting.
    const juce::File devStaging("e:/fanfare-dev/staging/pkcubed-banks");
    if (devStaging.isDirectory()) {
      const auto devFile = devStaging.getChildFile(fileName);
      if (devFile.existsAsFile())
        return devFile;
    }
    return {};
  }

  static bool isPkCubedBankAvailable(const juce::File &soundLibraryRoot,
                                     PianoBody body) {
    if (body == PianoBody::ChateauGrand)
      return true;
    return locatePkCubedBank(soundLibraryRoot, body).existsAsFile();
  }

  static bool ensureConcertGrandLoaded(SoundFontProcessor &sf,
                                       const juce::File &soundLibraryRoot) {
    const juce::File sf2 = locateConcertGrandSf2(soundLibraryRoot);
    if (!sf2.existsAsFile())
      return false;
    sf.enabled.store(true, std::memory_order_release);
    if (sf.isLoaded() && sf.partA.currentRequestedPath() == sf2.getFullPathName())
      return true;
    sf.loadFileAsync(sf2);
    return true;
  }

  Grand73Processor() { applyFactoryPreset(0); }

  ~Grand73Processor() {
    if (aliveFlag)
      aliveFlag->store(false, std::memory_order_release);
  }

  void setSoundLibraryRoot(const juce::File &root) {
    soundLibraryRootCached = root;
  }

  juce::File getSoundLibraryRoot() const { return soundLibraryRootCached; }

  bool isBankLoading() const noexcept {
    return bankLoading.load(std::memory_order_acquire);
  }

  bool selectPianoBody(PianoBody body, const juce::File &soundLibraryRoot = {}) {
    if (soundLibraryRoot.isDirectory())
      soundLibraryRootCached = soundLibraryRoot;

    const int bodyInt = juce::jlimit(0, static_cast<int>(PianoBody::Count) - 1,
                                     static_cast<int>(body));
    pianoBody.store(bodyInt, std::memory_order_release);

    if (body == PianoBody::ChateauGrand) {
      loadGeneration.fetch_add(1, std::memory_order_acq_rel);
      bankLoading.store(false, std::memory_order_release);
      return true;
    }

    // PKCubed pianos already carry rich natural body resonance; start them in
    // light Chamber ambience instead of heavy Hall reverb.
    roomMode.store(3, std::memory_order_release); // Chamber
    roomSize.store(0.36f, std::memory_order_release);
    roomDecay.store(0.32f, std::memory_order_release);
    roomPreDelayMs.store(10.0f, std::memory_order_release);
    roomDamping.store(0.58f, std::memory_order_release);
    roomMix.store(0.11f, std::memory_order_release);
    micRoomPerspective.store(false, std::memory_order_release);

    const bool wantYamaha = (body == PianoBody::YamahaGrand);
    auto &slotPtr = wantYamaha ? yamahaGrandProc : familyUprightProc;

    // Fast path: this bank is already cached in memory -> instant switch!
    if (auto existing = std::atomic_load_explicit(&slotPtr,
                                                  std::memory_order_acquire)) {
      if (existing->isLoaded()) {
        if (body == PianoBody::FamilyUpright) {
          existing->setFeltPedal(false);
          existing->setFeltBehind(false);
        } else if (body == PianoBody::FamilyUprightFelt) {
          existing->setFeltPedal(true);
          existing->setFeltBehind(false);
        }
        std::atomic_store_explicit(&pkCubedProc, existing,
                                   std::memory_order_release);
        bankLoading.store(false, std::memory_order_release);
        return true;
      }
    }

    const juce::File bankFile = locatePkCubedBank(soundLibraryRootCached, body);
    if (!bankFile.existsAsFile()) {
      bankLoading.store(false, std::memory_order_release);
      return false;
    }

    const uint64_t gen = loadGeneration.fetch_add(1, std::memory_order_acq_rel) + 1;
    bankLoading.store(true, std::memory_order_release);
    const double sr = sampleRate;
    const int bs = lastMaxBlockSize;
    auto alive = aliveFlag;

    juce::Thread::launch([this, alive, gen, bankFile, body, wantYamaha, sr, bs]() {
      auto proc = std::make_shared<PKCubedPianoProcessor>();
      proc->prepare(sr, bs);
      if (!proc->loadBankFromFile(bankFile)) {
        if (alive->load(std::memory_order_acquire) &&
            loadGeneration.load(std::memory_order_acquire) == gen) {
          bankLoading.store(false, std::memory_order_release);
        }
        return;
      }
      proc->enabled.store(true, std::memory_order_release);
      applyPkBodyParams(*proc, body);

      if (!alive->load(std::memory_order_acquire))
        return;

      auto &cacheSlot = wantYamaha ? yamahaGrandProc : familyUprightProc;
      std::atomic_store_explicit(&cacheSlot, proc, std::memory_order_release);

      if (loadGeneration.load(std::memory_order_acquire) != gen)
        return;

      std::atomic_store_explicit(&pkCubedProc, std::move(proc),
                                 std::memory_order_release);
      bankLoading.store(false, std::memory_order_release);
    });
    return true;
  }

  void ensureActiveBodyLoaded(SoundFontProcessor &sf,
                              const juce::File &soundLibraryRoot) {
    soundLibraryRootCached = soundLibraryRoot;
    ensureConcertGrandLoaded(sf, soundLibraryRoot);
    const auto body =
        static_cast<PianoBody>(pianoBody.load(std::memory_order_acquire));
    if (body != PianoBody::ChateauGrand)
      selectPianoBody(body, soundLibraryRoot);
  }

  void prepare(double sampleRateHz, int maxBlockSize) {
    sampleRate = sampleRateHz > 1000.0 ? sampleRateHz : 44100.0;
    lastMaxBlockSize = juce::jmax(256, maxBlockSize);
    eqLowBand.prepare(sampleRate);
    eqHighBand.prepare(sampleRate);
    reverb.prepare(sampleRate);
    lpfStateL = 0.0f;
    lpfStateR = 0.0f;
    wetScratch.setSize(2, lastMaxBlockSize);
    shapedMidi.clear();
    shapedMidi.ensureSize(2048);
    if (auto pk = std::atomic_load_explicit(&yamahaGrandProc,
                                            std::memory_order_acquire))
      pk->prepare(sampleRate, lastMaxBlockSize);
    if (auto pk = std::atomic_load_explicit(&familyUprightProc,
                                            std::memory_order_acquire))
      pk->prepare(sampleRate, lastMaxBlockSize);
    reset();
  }

  void reset() {
    eqLowBand.reset();
    eqHighBand.reset();
    reverb.reset();
    lpfStateL = 0.0f;
    lpfStateR = 0.0f;
    preBufL.fill(0.0f);
    preBufR.fill(0.0f);
    preWrite = 0;
    uiNotesLo.store(0, std::memory_order_relaxed);
    uiNotesHi.store(0, std::memory_order_relaxed);
    peakL.store(0.0f, std::memory_order_relaxed);
    peakR.store(0.0f, std::memory_order_relaxed);
    if (auto pk = std::atomic_load_explicit(&pkCubedProc,
                                            std::memory_order_acquire))
      pk->reset();
  }

  void requestPanic() noexcept {
    uiNotesLo.store(0, std::memory_order_relaxed);
    uiNotesHi.store(0, std::memory_order_relaxed);
    pendingPkPanic.store(true, std::memory_order_release);
  }

  void applyFactoryPreset(int index) {
    const auto &all = factoryPresets();
    const int idx = juce::jlimit(0, kNumFactoryPresets - 1, index);
    const auto &p = all[static_cast<size_t>(idx)];
    presetName = p.name;
    eqEnabled.store(p.eqOn, std::memory_order_release);
    eqAnalog.store(p.eqAnalog, std::memory_order_release);
    eqLowDb.store(p.low, std::memory_order_release);
    eqLowMidDb.store(p.lowMid, std::memory_order_release);
    eqHighMidDb.store(p.highMid, std::memory_order_release);
    eqHighDb.store(p.high, std::memory_order_release);
    eqAirDb.store(p.air, std::memory_order_release);
    eqLowMidHz.store(320.0f, std::memory_order_release);
    eqHighMidHz.store(2400.0f, std::memory_order_release);
    roomMode.store(p.roomMode, std::memory_order_release);
    roomSize.store(p.size, std::memory_order_release);
    roomDecay.store(p.decay, std::memory_order_release);
    roomPreDelayMs.store(p.preDelayMs, std::memory_order_release);
    roomDamping.store(p.damp, std::memory_order_release);
    roomMix.store(p.mix, std::memory_order_release);
    micRoomPerspective.store(p.roomPerspective, std::memory_order_release);
    velCurveMode.store(p.velMode, std::memory_order_release);
    velCurve.store(p.velCurve, std::memory_order_release);
    velMidX.store(0.5f, std::memory_order_release);
    velMin.store(p.velMin, std::memory_order_release);
    velMax.store(p.velMax, std::memory_order_release);
    resetVelPointsFromCurve();
    halfPedal.store(p.halfPedal, std::memory_order_release);
    cc67Soft.store(p.cc67Soft, std::memory_order_release);
  }

  bool loadPresetByName(const juce::String &name) {
    if (name.equalsIgnoreCase("Concert Grand - 1973 Studio")) {
      applyFactoryPreset(0);
      return true;
    }
    const auto &all = factoryPresets();
    for (int i = 0; i < kNumFactoryPresets; ++i) {
      if (name.equalsIgnoreCase(all[static_cast<size_t>(i)].name)) {
        applyFactoryPreset(i);
        return true;
      }
    }
    return false;
  }

  float evalParametricVelNorm(float inNorm) const noexcept {
    const float x = juce::jlimit(0.0f, 1.0f, inNorm);
    const float mx = juce::jlimit(0.15f, 0.85f, velMidX.load(std::memory_order_relaxed));
    const float xWarpExp = std::log(0.5f) / std::log(mx);
    const float xw = (x > 0.0f) ? std::pow(x, xWarpExp) : 0.0f;
    const int mode = velCurveMode.load(std::memory_order_relaxed);
    const float fine =
        juce::jlimit(-1.0f, 1.0f, velCurve.load(std::memory_order_relaxed));
    const float baseExp = (mode == 0) ? 0.65f : (mode == 2 ? 1.55f : 1.0f);
    const float expVal =
        juce::jlimit(0.35f, 2.8f, baseExp * std::pow(2.0f, fine * 0.85f));
    const float curved = std::pow(xw, expVal);
    const float lo =
        static_cast<float>(juce::jlimit(1, 126, velMin.load(std::memory_order_relaxed))) /
        127.0f;
    const float hi =
        static_cast<float>(juce::jlimit(2, 127, velMax.load(std::memory_order_relaxed))) /
        127.0f;
    return juce::jlimit(0.01f, 1.0f, lo + curved * juce::jmax(0.01f, hi - lo));
  }

  void resetVelPointsFromCurve() noexcept {
    static constexpr float kDefaultX[kNumVelPoints] = {0.16f, 0.34f, 0.52f, 0.72f, 0.88f};
    for (int i = 0; i < kNumVelPoints; ++i) {
      velPtsX[static_cast<size_t>(i)].store(kDefaultX[i], std::memory_order_release);
      velPtsY[static_cast<size_t>(i)].store(evalParametricVelNorm(kDefaultX[i]),
                                            std::memory_order_release);
    }
    velCustomPoints.store(false, std::memory_order_release);
    rebuildVelLut();
  }

  void setVelPoint(int idx, float x, float y) noexcept {
    if (idx < 0 || idx >= kNumVelPoints)
      return;
    const float minX = (idx == 0)
                           ? 0.06f
                           : velPtsX[static_cast<size_t>(idx - 1)].load(std::memory_order_relaxed) + 0.05f;
    const float maxX = (idx == kNumVelPoints - 1)
                           ? 0.94f
                           : velPtsX[static_cast<size_t>(idx + 1)].load(std::memory_order_relaxed) - 0.05f;
    const float cx = juce::jlimit(minX, juce::jmax(minX, maxX), x);
    const float cy = juce::jlimit(0.01f, 1.0f, y);
    velPtsX[static_cast<size_t>(idx)].store(cx, std::memory_order_release);
    velPtsY[static_cast<size_t>(idx)].store(cy, std::memory_order_release);
    velCustomPoints.store(true, std::memory_order_release);
    rebuildVelLut();
  }

  // Builds a smooth monotone cubic Hermite (Fritsch-Carlson PCHIP) lookup
  // table from (0, lo) -> 5 draggable control points -> (1, hi).
  void rebuildVelLut() noexcept {
    constexpr int kN = kNumVelPoints + 2;
    float xs[kN], ys[kN];
    const float lo =
        static_cast<float>(juce::jlimit(1, 126, velMin.load(std::memory_order_relaxed))) /
        127.0f;
    const float hi =
        static_cast<float>(juce::jlimit(2, 127, velMax.load(std::memory_order_relaxed))) /
        127.0f;
    xs[0] = 0.0f;
    ys[0] = lo;
    for (int i = 0; i < kNumVelPoints; ++i) {
      xs[i + 1] = velPtsX[static_cast<size_t>(i)].load(std::memory_order_relaxed);
      ys[i + 1] = velPtsY[static_cast<size_t>(i)].load(std::memory_order_relaxed);
    }
    xs[kN - 1] = 1.0f;
    ys[kN - 1] = hi;

    float h[kN - 1], d[kN - 1], m[kN];
    for (int i = 0; i < kN - 1; ++i) {
      h[i] = juce::jmax(1e-4f, xs[i + 1] - xs[i]);
      d[i] = (ys[i + 1] - ys[i]) / h[i];
    }
    m[0] = d[0];
    m[kN - 1] = d[kN - 2];
    for (int i = 1; i < kN - 1; ++i) {
      if (d[i - 1] * d[i] <= 0.0f) {
        m[i] = 0.0f;
      } else {
        const float w1 = 2.0f * h[i] + h[i - 1];
        const float w2 = h[i] + 2.0f * h[i - 1];
        m[i] = (w1 + w2) / (w1 / d[i - 1] + w2 / d[i]);
      }
    }

    for (int k = 0; k < 128; ++k) {
      const float x = static_cast<float>(k) / 127.0f;
      int seg = 0;
      while (seg < kN - 2 && x > xs[seg + 1])
        ++seg;
      const float t = juce::jlimit(0.0f, 1.0f, (x - xs[seg]) / h[seg]);
      const float t2 = t * t;
      const float t3 = t2 * t;
      const float h00 = 2.0f * t3 - 3.0f * t2 + 1.0f;
      const float h10 = t3 - 2.0f * t2 + t;
      const float h01 = -2.0f * t3 + 3.0f * t2;
      const float h11 = t3 - t2;
      const float y = h00 * ys[seg] + h10 * h[seg] * m[seg] +
                      h01 * ys[seg + 1] + h11 * h[seg] * m[seg + 1];
      velLut[static_cast<size_t>(k)].store(juce::jlimit(0.01f, 1.0f, y),
                                           std::memory_order_release);
    }
  }

  float shapeVelocityNorm(float inNorm) const noexcept {
    if (!velCustomPoints.load(std::memory_order_relaxed))
      return evalParametricVelNorm(inNorm);
    const float fIdx = juce::jlimit(0.0f, 127.0f, inNorm * 127.0f);
    const int i0 = static_cast<int>(fIdx);
    const int i1 = juce::jmin(127, i0 + 1);
    const float frac = fIdx - static_cast<float>(i0);
    const float y0 = velLut[static_cast<size_t>(i0)].load(std::memory_order_relaxed);
    const float y1 = velLut[static_cast<size_t>(i1)].load(std::memory_order_relaxed);
    return juce::jlimit(0.01f, 1.0f, y0 + (y1 - y0) * frac);
  }

  void pushUiNote(int midiNote, bool isDown, int vel = 96) noexcept {
    const uint32_t packed = (static_cast<uint32_t>(midiNote & 0x7f)) |
                            ((isDown ? 1u : 0u) << 7) |
                            (static_cast<uint32_t>(vel & 0x7f) << 8);
    const int w = uiFifoWrite.load(std::memory_order_relaxed);
    const int next = (w + 1) & kUiFifoMask;
    if (next != uiFifoRead.load(std::memory_order_acquire)) {
      uiFifo[static_cast<size_t>(w)].store(packed, std::memory_order_relaxed);
      uiFifoWrite.store(next, std::memory_order_release);
    }
  }

  bool isNoteActiveForUi(int midiNote) const noexcept {
    if (midiNote < 0 || midiNote > 127)
      return false;
    if (midiNote < 64)
      return ((uiNotesLo.load(std::memory_order_relaxed) >> midiNote) & 1ull) != 0;
    return ((uiNotesHi.load(std::memory_order_relaxed) >> (midiNote - 64)) & 1ull) != 0;
  }

  void processBlock(SoundFontProcessor &sf, juce::AudioBuffer<float> &buffer,
                    juce::MidiBuffer &midiMessages) {
    const int n = buffer.getNumSamples();
    if (n <= 0 || !enabled.load(std::memory_order_relaxed)) {
      peakL.store(0.0f, std::memory_order_relaxed);
      peakR.store(0.0f, std::memory_order_relaxed);
      return;
    }

    shapedMidi.clear();
    uint64_t loMask = uiNotesLo.load(std::memory_order_relaxed);
    uint64_t hiMask = uiNotesHi.load(std::memory_order_relaxed);

    auto recordNote = [&](int note, bool down) {
      if (note < 0 || note > 127)
        return;
      if (note < 64) {
        if (down) loMask |= (1ull << note);
        else loMask &= ~(1ull << note);
      } else {
        if (down) hiMask |= (1ull << (note - 64));
        else hiMask &= ~(1ull << (note - 64));
      }
    };

    int r = uiFifoRead.load(std::memory_order_relaxed);
    while (r != uiFifoWrite.load(std::memory_order_acquire)) {
      const uint32_t packed =
          uiFifo[static_cast<size_t>(r)].load(std::memory_order_relaxed);
      r = (r + 1) & kUiFifoMask;
      const int note = static_cast<int>(packed & 0x7fu);
      const bool down = ((packed >> 7) & 1u) != 0;
      const int vel = static_cast<int>((packed >> 8) & 0x7fu);
      if (down) {
        const float sv = shapeVelocityNorm(static_cast<float>(vel) / 127.0f);
        shapedMidi.addEvent(juce::MidiMessage::noteOn(1, note, sv), 0);
      } else {
        shapedMidi.addEvent(juce::MidiMessage::noteOff(1, note), 0);
      }
      recordNote(note, down);
    }
    uiFifoRead.store(r, std::memory_order_release);

    for (auto it = midiMessages.begin(); it != midiMessages.end(); ++it) {
      const auto md = *it;
      const auto msg = md.getMessage();
      if (msg.isNoteOn()) {
        const float shaped = shapeVelocityNorm(msg.getFloatVelocity());
        shapedMidi.addEvent(
            juce::MidiMessage::noteOn(msg.getChannel(), msg.getNoteNumber(), shaped),
            md.samplePosition);
        recordNote(msg.getNoteNumber(), true);
      } else if (msg.isNoteOff()) {
        shapedMidi.addEvent(msg, md.samplePosition);
        recordNote(msg.getNoteNumber(), false);
      } else if (msg.isController()) {
        const int cc = msg.getControllerNumber();
        const int val = msg.getControllerValue();
        if (cc == 64) {
          cc64Sustain.store(val, std::memory_order_relaxed);
          const int outVal = halfPedal.load(std::memory_order_relaxed)
                                 ? val
                                 : (val >= 64 ? 127 : 0);
          shapedMidi.addEvent(
              juce::MidiMessage::controllerEvent(msg.getChannel(), 64, outVal),
              md.samplePosition);
        } else if (cc == 11) {
          cc11Expr.store(val, std::memory_order_relaxed);
          shapedMidi.addEvent(msg, md.samplePosition);
        } else if (cc == 67) {
          cc67Soft.store(val, std::memory_order_relaxed);
          shapedMidi.addEvent(msg, md.samplePosition);
        } else if (cc == 1) {
          cc1Mod.store(val, std::memory_order_relaxed);
          shapedMidi.addEvent(msg, md.samplePosition);
        } else {
          shapedMidi.addEvent(msg, md.samplePosition);
        }
      } else {
        shapedMidi.addEvent(msg, md.samplePosition);
      }
    }
    uiNotesLo.store(loMask, std::memory_order_relaxed);
    uiNotesHi.store(hiMask, std::memory_order_relaxed);

    // Render underlying piano body (PKCubed BNK4/BNK5 or Chateau Grand SF2).
    const int activeBody = pianoBody.load(std::memory_order_acquire);
    auto pk = (activeBody != static_cast<int>(PianoBody::ChateauGrand))
                  ? std::atomic_load_explicit(&pkCubedProc,
                                              std::memory_order_acquire)
                  : std::shared_ptr<PKCubedPianoProcessor>{};
    const bool usingPkCubed = (pk != nullptr && pk->isLoaded());
    if (usingPkCubed) {
      if (pendingPkPanic.exchange(false, std::memory_order_acq_rel)) {
        shapedMidi.addEvent(juce::MidiMessage::controllerEvent(1, 120, 0), 0);
      }
      pk->processBlock(buffer, shapedMidi);
    } else {
      pendingPkPanic.store(false, std::memory_order_relaxed);
      sf.processBlock(buffer, shapedMidi);
    }

    float *left = buffer.getWritePointer(0);
    float *right =
        buffer.getNumChannels() > 1 ? buffer.getWritePointer(1) : left;

    // Soft Pedal (CC67 una corda darkening + subtle attenuation for SF2;
    // PKCubed handles CC67 natively via soft/felt pedal).
    const float softAmt =
        usingPkCubed
            ? 0.0f
            : static_cast<float>(
                  juce::jlimit(0, 127, cc67Soft.load(std::memory_order_relaxed))) /
                  127.0f;
    if (softAmt > 0.02f) {
      const float cutoff = 16000.0f - 11500.0f * softAmt;
      const float alpha = juce::jlimit(
          0.02f, 0.99f,
          1.0f - std::exp(-juce::MathConstants<float>::twoPi * cutoff /
                          static_cast<float>(sampleRate)));
      const float softGain = 1.0f - 0.25f * softAmt;
      for (int s = 0; s < n; ++s) {
        lpfStateL += alpha * (left[s] - lpfStateL);
        lpfStateR += alpha * (right[s] - lpfStateR);
        left[s] = lpfStateL * softGain;
        right[s] = lpfStateR * softGain;
      }
    }

    // 5-Band Tone EQ + optional Analog Transformer Warmth.
    if (eqEnabled.load(std::memory_order_relaxed)) {
      eqLowBand.process(left, right, n, true,
                        eqLowDb.load(std::memory_order_relaxed),
                        eqLowMidDb.load(std::memory_order_relaxed),
                        juce::jlimit(120.0f, 1200.0f,
                                     eqLowMidHz.load(std::memory_order_relaxed)),
                        eqHighDb.load(std::memory_order_relaxed));
      eqHighBand.process(left, right, n, true, 0.0f,
                         eqHighMidDb.load(std::memory_order_relaxed),
                         juce::jlimit(1000.0f, 6000.0f,
                                      eqHighMidHz.load(std::memory_order_relaxed)),
                         eqAirDb.load(std::memory_order_relaxed));
    }
    const float modWarm =
        static_cast<float>(
            juce::jlimit(0, 127, cc1Mod.load(std::memory_order_relaxed))) /
        127.0f;
    const float warmth =
        (eqAnalog.load(std::memory_order_relaxed) ? 0.20f : 0.0f) +
        modWarm * 0.25f;
    if (warmth > 0.01f) {
      const float drive = 1.0f + warmth * 2.2f;
      const float inv = 1.0f / std::tanh(drive);
      for (int s = 0; s < n; ++s) {
        left[s] = std::tanh(left[s] * drive) * inv;
        right[s] = std::tanh(right[s] * drive) * inv;
      }
    }

    // Room Spaces (Pre-delay + LushReverb Hall/Stage/Studio/Chamber + Close/Room).
    const float baseMix =
        juce::jlimit(0.0f, 1.0f, roomMix.load(std::memory_order_relaxed));
    const bool isRoomMic =
        micRoomPerspective.load(std::memory_order_relaxed);
    const float effMix = juce::jlimit(
        0.0f, 0.92f, isRoomMic ? (baseMix * 1.35f + 0.10f) : baseMix);
    if (effMix > 0.005f && wetScratch.getNumSamples() >= n) {
      float *wL = wetScratch.getWritePointer(0);
      float *wR = wetScratch.getWritePointer(1);
      const int preSamp = juce::jlimit(
          0, kPreDelayBufSize - 2,
          static_cast<int>(
              juce::jlimit(0.0f, 120.0f,
                           roomPreDelayMs.load(std::memory_order_relaxed)) *
              0.001f * static_cast<float>(sampleRate)));
      for (int s = 0; s < n; ++s) {
        preBufL[static_cast<size_t>(preWrite)] = left[s];
        preBufR[static_cast<size_t>(preWrite)] = right[s];
        const int rp = (preWrite - preSamp) & kPreDelayMask;
        wL[s] = preBufL[static_cast<size_t>(rp)];
        wR[s] = preBufR[static_cast<size_t>(rp)];
        preWrite = (preWrite + 1) & kPreDelayMask;
      }

      const int rm = roomMode.load(std::memory_order_relaxed);
      auto ch = FanfareDSP::LushReverb::Character::Hall;
      if (rm == 1) ch = FanfareDSP::LushReverb::Character::Plate;
      else if (rm == 2) ch = FanfareDSP::LushReverb::Character::Room;
      else if (rm == 3) ch = FanfareDSP::LushReverb::Character::StripMorph;

      const float sz = juce::jlimit(
          0.0f, 1.0f,
          0.5f * (roomSize.load(std::memory_order_relaxed) +
                  roomDecay.load(std::memory_order_relaxed)));
      reverb.processStereo(
          wL, wR, n, ch, sz,
          juce::jlimit(0.0f, 1.0f, roomDamping.load(std::memory_order_relaxed)),
          1.0f, 0.0f);
      const float dryG = isRoomMic ? (1.0f - effMix * 0.45f) : 1.0f;
      for (int s = 0; s < n; ++s) {
        left[s] = left[s] * dryG + wL[s] * effMix;
        right[s] = right[s] * dryG + wR[s] * effMix;
      }
    }

    // Master output gain + CC11 expression scaling + peak meters.
    const float exprScale =
        0.25f +
        0.75f * (static_cast<float>(juce::jlimit(
                     0, 127, cc11Expr.load(std::memory_order_relaxed))) /
                 127.0f);
    const float outGain =
        juce::jlimit(0.0f, 1.5f, masterOutput.load(std::memory_order_relaxed)) *
        exprScale;
    float pL = 0.0f, pR = 0.0f;
    for (int s = 0; s < n; ++s) {
      left[s] *= outGain;
      right[s] *= outGain;
      pL = juce::jmax(pL, std::fabs(left[s]));
      pR = juce::jmax(pR, std::fabs(right[s]));
    }
    peakL.store(pL, std::memory_order_relaxed);
    peakR.store(pR, std::memory_order_relaxed);
  }

  juce::var getState() const {
    auto *o = new juce::DynamicObject();
    o->setProperty("presetName", presetName);
    o->setProperty("pianoBody", pianoBody.load(std::memory_order_relaxed));
    o->setProperty("eqEnabled", eqEnabled.load(std::memory_order_relaxed));
    o->setProperty("eqAnalog", eqAnalog.load(std::memory_order_relaxed));
    o->setProperty("eqLowDb", static_cast<double>(eqLowDb.load(std::memory_order_relaxed)));
    o->setProperty("eqLowMidDb", static_cast<double>(eqLowMidDb.load(std::memory_order_relaxed)));
    o->setProperty("eqHighMidDb", static_cast<double>(eqHighMidDb.load(std::memory_order_relaxed)));
    o->setProperty("eqHighDb", static_cast<double>(eqHighDb.load(std::memory_order_relaxed)));
    o->setProperty("eqAirDb", static_cast<double>(eqAirDb.load(std::memory_order_relaxed)));
    o->setProperty("eqLowMidHz", static_cast<double>(eqLowMidHz.load(std::memory_order_relaxed)));
    o->setProperty("eqHighMidHz", static_cast<double>(eqHighMidHz.load(std::memory_order_relaxed)));
    o->setProperty("roomMode", roomMode.load(std::memory_order_relaxed));
    o->setProperty("roomSize", static_cast<double>(roomSize.load(std::memory_order_relaxed)));
    o->setProperty("roomDecay", static_cast<double>(roomDecay.load(std::memory_order_relaxed)));
    o->setProperty("roomPreDelayMs", static_cast<double>(roomPreDelayMs.load(std::memory_order_relaxed)));
    o->setProperty("roomDamping", static_cast<double>(roomDamping.load(std::memory_order_relaxed)));
    o->setProperty("roomMix", static_cast<double>(roomMix.load(std::memory_order_relaxed)));
    o->setProperty("micRoomPerspective", micRoomPerspective.load(std::memory_order_relaxed));
    o->setProperty("velCurveMode", velCurveMode.load(std::memory_order_relaxed));
    o->setProperty("velCurve", static_cast<double>(velCurve.load(std::memory_order_relaxed)));
    o->setProperty("velMidX", static_cast<double>(velMidX.load(std::memory_order_relaxed)));
    o->setProperty("velCustomPoints", velCustomPoints.load(std::memory_order_relaxed));
    {
      juce::Array<juce::var> px, py;
      for (int i = 0; i < kNumVelPoints; ++i) {
        px.add(static_cast<double>(velPtsX[static_cast<size_t>(i)].load(std::memory_order_relaxed)));
        py.add(static_cast<double>(velPtsY[static_cast<size_t>(i)].load(std::memory_order_relaxed)));
      }
      o->setProperty("velPtsX", px);
      o->setProperty("velPtsY", py);
    }
    o->setProperty("velMin", velMin.load(std::memory_order_relaxed));
    o->setProperty("velMax", velMax.load(std::memory_order_relaxed));
    o->setProperty("halfPedal", halfPedal.load(std::memory_order_relaxed));
    o->setProperty("cc67Soft", cc67Soft.load(std::memory_order_relaxed));
    o->setProperty("cc11Expr", cc11Expr.load(std::memory_order_relaxed));
    o->setProperty("cc1Mod", cc1Mod.load(std::memory_order_relaxed));
    o->setProperty("masterOutput", static_cast<double>(masterOutput.load(std::memory_order_relaxed)));
    return juce::var(o);
  }

  void applyState(const juce::var &v) {
    if (!v.isObject())
      return;
    presetName = v.getProperty("presetName", presetName).toString();
    pianoBody.store(
        juce::jlimit(0, static_cast<int>(PianoBody::Count) - 1,
                     static_cast<int>(v.getProperty("pianoBody", 0))),
        std::memory_order_release);
    eqEnabled.store(static_cast<bool>(v.getProperty("eqEnabled", true)), std::memory_order_release);
    eqAnalog.store(static_cast<bool>(v.getProperty("eqAnalog", true)), std::memory_order_release);
    eqLowDb.store(static_cast<float>(static_cast<double>(v.getProperty("eqLowDb", 1.8))), std::memory_order_release);
    eqLowMidDb.store(static_cast<float>(static_cast<double>(v.getProperty("eqLowMidDb", -1.2))), std::memory_order_release);
    eqHighMidDb.store(static_cast<float>(static_cast<double>(v.getProperty("eqHighMidDb", 2.4))), std::memory_order_release);
    eqHighDb.store(static_cast<float>(static_cast<double>(v.getProperty("eqHighDb", 0.5))), std::memory_order_release);
    eqAirDb.store(static_cast<float>(static_cast<double>(v.getProperty("eqAirDb", 2.1))), std::memory_order_release);
    eqLowMidHz.store(juce::jlimit(120.0f, 1200.0f, static_cast<float>(static_cast<double>(v.getProperty("eqLowMidHz", 320.0)))), std::memory_order_release);
    eqHighMidHz.store(juce::jlimit(1000.0f, 6000.0f, static_cast<float>(static_cast<double>(v.getProperty("eqHighMidHz", 2400.0)))), std::memory_order_release);
    roomMode.store(juce::jlimit(0, 3, static_cast<int>(v.getProperty("roomMode", 0))), std::memory_order_release);
    roomSize.store(static_cast<float>(static_cast<double>(v.getProperty("roomSize", 0.62))), std::memory_order_release);
    roomDecay.store(static_cast<float>(static_cast<double>(v.getProperty("roomDecay", 0.58))), std::memory_order_release);
    roomPreDelayMs.store(static_cast<float>(static_cast<double>(v.getProperty("roomPreDelayMs", 18.0))), std::memory_order_release);
    roomDamping.store(static_cast<float>(static_cast<double>(v.getProperty("roomDamping", 0.42))), std::memory_order_release);
    roomMix.store(static_cast<float>(static_cast<double>(v.getProperty("roomMix", 0.28))), std::memory_order_release);
    micRoomPerspective.store(static_cast<bool>(v.getProperty("micRoomPerspective", false)), std::memory_order_release);
    velCurveMode.store(juce::jlimit(0, 2, static_cast<int>(v.getProperty("velCurveMode", 1))), std::memory_order_release);
    velCurve.store(static_cast<float>(static_cast<double>(v.getProperty("velCurve", 0.0))), std::memory_order_release);
    velMidX.store(juce::jlimit(0.15f, 0.85f, static_cast<float>(static_cast<double>(v.getProperty("velMidX", 0.5)))), std::memory_order_release);
    velMin.store(juce::jlimit(1, 126, static_cast<int>(v.getProperty("velMin", 1))), std::memory_order_release);
    velMax.store(juce::jlimit(2, 127, static_cast<int>(v.getProperty("velMax", 127))), std::memory_order_release);
    const bool hasCustomPts = static_cast<bool>(v.getProperty("velCustomPoints", false));
    const auto pxVar = v.getProperty("velPtsX", juce::var());
    const auto pyVar = v.getProperty("velPtsY", juce::var());
    if (hasCustomPts && pxVar.isArray() && pyVar.isArray() &&
        pxVar.getArray()->size() == kNumVelPoints &&
        pyVar.getArray()->size() == kNumVelPoints) {
      for (int i = 0; i < kNumVelPoints; ++i) {
        velPtsX[static_cast<size_t>(i)].store(
            juce::jlimit(0.05f, 0.95f, static_cast<float>(static_cast<double>((*pxVar.getArray())[i]))),
            std::memory_order_release);
        velPtsY[static_cast<size_t>(i)].store(
            juce::jlimit(0.01f, 1.0f, static_cast<float>(static_cast<double>((*pyVar.getArray())[i]))),
            std::memory_order_release);
      }
      velCustomPoints.store(true, std::memory_order_release);
      rebuildVelLut();
    } else {
      resetVelPointsFromCurve();
    }
    halfPedal.store(static_cast<bool>(v.getProperty("halfPedal", true)), std::memory_order_release);
    cc67Soft.store(juce::jlimit(0, 127, static_cast<int>(v.getProperty("cc67Soft", 0))), std::memory_order_release);
    cc11Expr.store(juce::jlimit(0, 127, static_cast<int>(v.getProperty("cc11Expr", 100))), std::memory_order_release);
    cc1Mod.store(juce::jlimit(0, 127, static_cast<int>(v.getProperty("cc1Mod", 12))), std::memory_order_release);
    masterOutput.store(static_cast<float>(static_cast<double>(v.getProperty("masterOutput", 0.82))), std::memory_order_release);
  }

  std::atomic<bool> enabled{false};
  std::atomic<int> pianoBody{static_cast<int>(PianoBody::ChateauGrand)};
  juce::String presetName{"1973 Studio"};

  std::atomic<bool> eqEnabled{true};
  std::atomic<bool> eqAnalog{true};
  std::atomic<float> eqLowDb{1.8f};
  std::atomic<float> eqLowMidDb{-1.2f};
  std::atomic<float> eqHighMidDb{2.4f};
  std::atomic<float> eqHighDb{0.5f};
  std::atomic<float> eqAirDb{2.1f};
  std::atomic<float> eqLowMidHz{320.0f};
  std::atomic<float> eqHighMidHz{2400.0f};

  std::atomic<int> roomMode{3};
  std::atomic<float> roomSize{0.36f};
  std::atomic<float> roomDecay{0.32f};
  std::atomic<float> roomPreDelayMs{10.0f};
  std::atomic<float> roomDamping{0.58f};
  std::atomic<float> roomMix{0.11f};
  std::atomic<bool> micRoomPerspective{false};

  std::atomic<int> velCurveMode{1};
  std::atomic<float> velCurve{0.0f};
  std::atomic<float> velMidX{0.5f};
  std::atomic<bool> velCustomPoints{false};
  std::array<std::atomic<float>, kNumVelPoints> velPtsX{};
  std::array<std::atomic<float>, kNumVelPoints> velPtsY{};
  std::array<std::atomic<float>, 128> velLut{};
  std::atomic<int> velMin{1};
  std::atomic<int> velMax{127};
  std::atomic<int> cc64Sustain{64};
  std::atomic<bool> halfPedal{true};
  std::atomic<int> cc11Expr{100};
  std::atomic<int> cc67Soft{0};
  std::atomic<int> cc1Mod{12};

  std::atomic<float> masterOutput{0.82f};
  std::atomic<float> peakL{0.0f};
  std::atomic<float> peakR{0.0f};

private:
  static void applyPkBodyParams(PKCubedPianoProcessor &proc, PianoBody body) {
    // Let Grand 73's Room Spaces own reverb so we don't double-reverb.
    proc.setRoom(0.0f);
    proc.setTuning(0.0f);
    if (body == PianoBody::YamahaGrand) {
      proc.setVelocityPreset(1); // Stage curve
      proc.setResonance(50.0f);
      proc.setParameter(PKCubedPianoParam::KeyTaps_Mechanics, 40.0f);
      proc.setParameter(PKCubedPianoParam::Hammers, 60.0f);
      proc.setParameter(PKCubedPianoParam::Pedals, 60.0f);
    } else if (body == PianoBody::FamilyUpright) {
      proc.setVelocityPreset(3); // UprightDefault
      proc.setFeltPedal(false);
      proc.setFeltBehind(false);
      proc.setParameter(PKCubedPianoParam::KeyTaps_Mechanics, 25.0f);
    } else if (body == PianoBody::FamilyUprightFelt) {
      proc.setVelocityPreset(3); // UprightDefault
      proc.setFeltPedal(true);
      proc.setFeltBehind(false);
      proc.setParameter(PKCubedPianoParam::KeyTaps_Mechanics, 30.0f);
    }
  }

  static constexpr int kUiFifoSize = 64;
  static constexpr int kUiFifoMask = kUiFifoSize - 1;

  double sampleRate = 44100.0;
  int lastMaxBlockSize = 512;
  juce::File soundLibraryRootCached;
  std::shared_ptr<PKCubedPianoProcessor> pkCubedProc;
  std::shared_ptr<PKCubedPianoProcessor> yamahaGrandProc;
  std::shared_ptr<PKCubedPianoProcessor> familyUprightProc;
  std::shared_ptr<std::atomic<bool>> aliveFlag{
      std::make_shared<std::atomic<bool>>(true)};
  std::atomic<uint64_t> loadGeneration{0};
  std::atomic<bool> bankLoading{false};
  std::atomic<bool> pendingPkPanic{false};
  FanfareSynth::Dsp::SynthEq3Band eqLowBand;
  FanfareSynth::Dsp::SynthEq3Band eqHighBand;
  FanfareDSP::LushReverb reverb;
  float lpfStateL = 0.0f;
  float lpfStateR = 0.0f;
  std::array<float, kPreDelayBufSize> preBufL{}, preBufR{};
  int preWrite = 0;
  juce::AudioBuffer<float> wetScratch;
  juce::MidiBuffer shapedMidi;

  std::atomic<uint64_t> uiNotesLo{0};
  std::atomic<uint64_t> uiNotesHi{0};
  std::array<std::atomic<uint32_t>, kUiFifoSize> uiFifo{};
  std::atomic<int> uiFifoWrite{0};
  std::atomic<int> uiFifoRead{0};
};

} // namespace Fanfare
