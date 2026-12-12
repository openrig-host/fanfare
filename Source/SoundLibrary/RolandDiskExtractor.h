#pragma once

#include <JuceHeader.h>
#include "SoundLibrary/SoundLibraryCatalog.h"
#include <array>
#include <functional>
#include <vector>

namespace Fanfare {
namespace RolandDiskExtractor {

constexpr int kKeymapNoteStart = 12;
constexpr int kKeymapNoteCount = 109; // MIDI notes 12..120
constexpr int kMaxTonesPerDisk = 32;

struct ToneBlock {
    int toneIndex = 0;
    juce::String name;
    juce::int64 dataOffset = 0;
    juce::int64 dataBytes = 0;
    int waveBank = 0;        // 0 = Bank A, 1 = Bank B
    int waveSegmentTop = 0;  // 0..17
    int waveSegmentLen = 0;  // 0..18
    juce::int64 startPoint = 0;
    juce::int64 endPoint = 0;
    int rootNote = 60;
    bool hasLoop = false;
    juce::int64 loopStart = 0;
    juce::int64 loopEnd = 0;
    int loopMode = 0;        // 0 = forward, 1 = alternating, 2 = one-shot, 3 = reverse
    double sampleRate = 30000.0;
    int level = 127;         // 0..127
    int transpose = 0;       // semitones
    int fineTune = 0;        // cents
    bool valid = false;
    bool provisional = false;
};

struct PatchBlock {
    int patchIndex = 0;
    juce::String name;
    int bendRange = 2;
    int keyMode = 0;         // 0 = Normal, 1 = V-Sw, 2 = X-Fade, 3 = V-Mix, 4 = Unison
    int velThreshold = 64;   // 0..127
    std::array<int, kKeymapNoteCount> toneLayer1{};
    std::array<int, kKeymapNoteCount> toneLayer2{};
    bool hasMappedTones = false;

    PatchBlock() {
        toneLayer1.fill(-1);
        toneLayer2.fill(-1);
    }
};

struct DiskImage {
    juce::String system;            // "S-50", "S-550", "S-330", "W-30", "S-series", "unknown"
    juce::int64 sizeBytes = 0;
    std::vector<PatchBlock> patches;
    std::vector<ToneBlock> tones;
    juce::StringArray warnings;
    bool provisional = false;
};

struct ExtractResult {
    juce::File wavFile;
    juce::String toneName;
    int rootNote = 60;
    bool hasLoop = false;
    juce::int64 loopStart = 0;
    juce::int64 loopEnd = 0;
    int loopMode = 0;
    juce::int64 frames = 0;
    double sampleRate = 30000.0;
    bool provisional = false;
};

struct Sf2CompileResult {
    juce::File sf2File;
    juce::String patchName;
    juce::String system;
    int zoneCount = 0;
    int sampleCount = 0;
    int rootNote = 60;
    bool hasLoop = false;
    double sampleRate = 30000.0;
    bool provisional = false;
};

// Decodes signed 12-bit linear PCM into normalized floats.
std::vector<float> unpack12BitLinear(const void* packedBytes, size_t numPackedBytes);

// Decodes signed 12-bit linear PCM directly into 16-bit signed PCM (exact << 4 shift).
std::vector<juce::int16> unpack12BitLinearToInt16(const void* packedBytes, size_t numPackedBytes);

// Scans a disk image for its machine generation, patch keymaps, and tone blocks.
bool parseDiskImage(const juce::File& image, DiskImage& out, juce::String& error);

// Unpacks `toneIndex` from `image` and writes a 24-bit WAV with loop metadata.
bool extractTone(const juce::File& image, int toneIndex, const juce::File& outputWav,
                 ExtractResult& result, juce::String& error);

// Compiles `patchIndex` from a Roland S-series disk image into a multi-zone SoundFont 2 bank.
bool compilePatchToSf2(const juce::File& diskImage, int patchIndex, const juce::File& outSf2,
                       Sf2CompileResult& result, juce::String& error,
                       const juce::String& preferredPatchName = {},
                       const std::function<void(double, const juce::String&)>& progress = {});

// Writes 24-bit mono PCM plus an "smpl" chunk. `samples` are normalized floats.
bool writeWav24WithLoop(const juce::File& outputWav, const std::vector<float>& samples,
                        double sampleRate, int rootNote, bool hasLoop, juce::int64 loopStart,
                        juce::int64 loopEnd, int loopMode, juce::String& error);

} // namespace RolandDiskExtractor
} // namespace Fanfare
