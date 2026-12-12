#include "SoundLibrary/RolandDiskExtractor.h"
#include "SoundLibrary/Sf2Writer.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>

namespace Fanfare {
namespace RolandDiskExtractor {

namespace {

constexpr juce::int64 kFloppy720K = 720 * 1024;
constexpr juce::int64 kFloppy1440K = 1440 * 1024;

// Roland S-50 / S-550 / S-330 / W-30 720 KB hardware floppy map
// (80 tracks x 2 heads x 9 sectors x 512 B = 737,280 B = 0xB4000).
constexpr juce::int64 kPatchTableOffset = 0x0FC00;
constexpr juce::int64 kToneTableOffset = 0x10E00;
constexpr juce::int64 kWaveBankAOffset = 0x12000;
constexpr juce::int64 kWaveBankBOffset = 0x63000;

constexpr int kSegmentsPerBank = 18;
constexpr int kSamplesPerSegment = 12288;
constexpr juce::int64 kBytesPerSegment = 18432; // 12288 samples * 3 / 2
constexpr juce::int64 kBytesPerBank = (juce::int64)kSegmentsPerBank * kBytesPerSegment;
constexpr juce::int64 kSamplesPerBank = (juce::int64)kSegmentsPerBank * kSamplesPerSegment;

constexpr int kS50PatchSize = 512;
constexpr int kS50PatchCount = 8;
constexpr int kS550PatchSize = 256;
constexpr int kS550PatchCount = 16;

constexpr int kToneRecordSize = 128;
constexpr int kToneRecordCount = kMaxTonesPerDisk;

constexpr double kSampleRate30k = 30000.0;
constexpr double kSampleRate15k = 15000.0;

// Tone record (128 B) field offsets.
constexpr int kToneNameOffset = 0x00;
constexpr int kToneNameLen = 8;
constexpr int kToneSourceToneOffset = 0x09;
constexpr int kToneOrigSubOffset = 0x0A;
constexpr int kToneSampleRateOffset = 0x0B;
constexpr int kToneOrigKeyOffset = 0x0C;
constexpr int kToneWaveBankOffset = 0x0D;
constexpr int kToneWaveSegTopOffset = 0x0E;
constexpr int kToneWaveSegLenOffset = 0x0F;
constexpr int kToneStartPointOffset = 0x10;
constexpr int kToneEndPointOffset = 0x13;
constexpr int kToneLoopPointOffset = 0x16;
constexpr int kToneLoopModeOffset = 0x19;
constexpr int kToneTransposeOffset = 0x24;
constexpr int kToneFineTuneOffset = 0x25;
constexpr int kToneLevelOffset = 0x3E;

// Patch record (512 B on S-50, 256 B on S-550/S-330/W-30) field offsets.
constexpr int kPatchNameOffset = 0x00;
constexpr int kPatchNameLen = 12;
constexpr int kPatchBendRangeOffset = 0x0C;
constexpr int kPatchKeyModeOffset = 0x0E;
constexpr int kPatchVelThreshOffset = 0x10;
constexpr int kPatchToneLayer1Offset = 0x11;
constexpr int kPatchToneLayer2Offset = 0x7E;

constexpr int kLoopModeForward = 0;
constexpr int kLoopModeAlternating = 1;
constexpr int kLoopModeOneShot = 2;
constexpr int kLoopModeReverse = 3;

constexpr int kKeyModeNormal = 0;
constexpr int kKeyModeVelSwitch = 1;
constexpr int kKeyModeXFade = 2;
constexpr int kKeyModeVMix = 3;
constexpr int kKeyModeUnison = 4;

bool isPrintableByte(juce::uint8 b) {
    return b >= 0x20 && b < 0x7F;
}

juce::String readFixedAscii(const juce::uint8* data, int len) {
    juce::String s;
    for (int i = 0; i < len; ++i) {
        const auto b = data[i];
        if (b == 0)
            break;
        if (!isPrintableByte(b))
            return {};
        s << (juce::juce_wchar)b;
    }
    return s.trim();
}

juce::String readDosAsciiName(const juce::uint8* data, int maxLen) {
    juce::String s;
    for (int i = 0; i < maxLen; ++i) {
        const auto b = data[i];
        if (b == 0 || b == ' ')
            break;
        if (!isPrintableByte(b))
            return {};
        s << (juce::juce_wchar)b;
    }
    return s.trim();
}

juce::int64 readU24BE(const juce::uint8* p) {
    return ((juce::int64)p[0] << 16) | ((juce::int64)p[1] << 8) | (juce::int64)p[2];
}

juce::String detectSystem(const juce::MemoryBlock& image) {
    const auto* bytes = static_cast<const juce::uint8*>(image.getData());
    const size_t size = image.getSize();
    const size_t probe = (size < static_cast<size_t>(64 * 1024)) ? size : static_cast<size_t>(64 * 1024);

    struct Marker { const char* text; const char* system; };
    static const Marker markers[] = {
        {"S-550", "S-550"}, {"S550", "S-550"}, {"S-330", "S-330"}, {"S330", "S-330"},
        {"W-30", "W-30"},   {"W30", "W-30"},   {"S-50", "S-50"},   {"S50", "S-50"},
        {"ROLAND", "S-50"},
    };

    for (const auto& m : markers) {
        const size_t len = std::strlen(m.text);
        if (len == 0 || len > probe)
            continue;
        for (size_t i = 0; i + len <= probe; ++i) {
            if (std::memcmp(bytes + i, m.text, len) == 0)
                return m.system;
        }
    }
    return {};
}

bool uses256BytePatches(const juce::String& system) {
    return system == "S-550" || system == "S-330" || system == "W-30";
}

juce::int64 bankByteOffset(int waveBank) {
    return waveBank == 1 ? kWaveBankBOffset : kWaveBankAOffset;
}

bool parseHardwareSSeriesLayout(const juce::MemoryBlock& image, DiskImage& out) {
    const auto size = (juce::int64)image.getSize();
    if (size < kFloppy720K)
        return false;

    const auto* bytes = static_cast<const juce::uint8*>(image.getData());

    struct RawToneMeta {
        ToneBlock block;
        int sourceTone = 0;
        bool isSubTone = false;
    };
    std::array<RawToneMeta, kToneRecordCount> rawTones;

    int validOriginalTones = 0;
    for (int t = 0; t < kToneRecordCount; ++t) {
        const auto* rec = bytes + kToneTableOffset + (juce::int64)t * kToneRecordSize;
        auto& meta = rawTones[(size_t)t];
        auto& tb = meta.block;
        tb.toneIndex = t;
        tb.name = readFixedAscii(rec + kToneNameOffset, kToneNameLen);
        meta.sourceTone = (int)rec[kToneSourceToneOffset];
        meta.isSubTone = (rec[kToneOrigSubOffset] == 1);

        const int srFlag = (int)rec[kToneSampleRateOffset];
        const int origKey = (int)rec[kToneOrigKeyOffset];
        const int waveBank = (int)rec[kToneWaveBankOffset];
        const int segTop = (int)rec[kToneWaveSegTopOffset];
        const int segLen = (int)rec[kToneWaveSegLenOffset];
        const juce::int64 rawStart = readU24BE(rec + kToneStartPointOffset);
        const juce::int64 rawEnd = readU24BE(rec + kToneEndPointOffset);
        const juce::int64 rawLoop = readU24BE(rec + kToneLoopPointOffset);
        const int loopMode = (int)rec[kToneLoopModeOffset];

        const bool plausibleHeader =
            waveBank <= 1 && srFlag <= 1 && loopMode <= 3 &&
            segTop < kSegmentsPerBank && segLen >= 1 && (segTop + segLen) <= kSegmentsPerBank &&
            (origKey == 0 || (origKey >= 11 && origKey <= 127));

        if (!plausibleHeader)
            continue;

        const bool hasSignal = tb.name.isNotEmpty() || (rawEnd > rawStart && rawEnd <= kSamplesPerBank);
        if (!hasSignal)
            continue;

        tb.waveBank = waveBank;
        tb.waveSegmentTop = segTop;
        tb.waveSegmentLen = segLen;
        tb.sampleRate = (srFlag == 1) ? kSampleRate15k : kSampleRate30k;
        tb.rootNote = (origKey >= 11 && origKey <= 127) ? origKey : 60;
        tb.loopMode = loopMode;

        const juce::int64 segBaseSample = (juce::int64)segTop * kSamplesPerSegment;
        const juce::int64 segTotalSamples = (juce::int64)segLen * kSamplesPerSegment;
        const juce::int64 segLimitSample = segBaseSample + segTotalSamples;

        juce::int64 startSample = rawStart;
        juce::int64 endSample = rawEnd;
        juce::int64 loopSample = rawLoop;

        if (endSample <= 0) {
            startSample = segBaseSample;
            endSample = segLimitSample;
            loopSample = segBaseSample;
        } else if (startSample < segBaseSample && endSample <= segTotalSamples) {
            // Segment-relative addressing fallback.
            startSample += segBaseSample;
            endSample += segBaseSample;
            loopSample += segBaseSample;
        }

        startSample = juce::jlimit<juce::int64>(segBaseSample, segLimitSample - 1, startSample);
        endSample = juce::jlimit<juce::int64>(startSample + 1, segLimitSample, endSample);
        loopSample = juce::jlimit<juce::int64>(startSample, endSample - 1, loopSample);

        tb.dataOffset = bankByteOffset(waveBank) + (juce::int64)segTop * kBytesPerSegment;
        tb.dataBytes = (juce::int64)segLen * kBytesPerSegment;
        tb.startPoint = startSample - segBaseSample;
        tb.endPoint = endSample - segBaseSample;
        tb.loopStart = loopSample - segBaseSample;
        tb.loopEnd = tb.endPoint;
        tb.hasLoop = (loopMode == kLoopModeForward || loopMode == kLoopModeAlternating) &&
                     (tb.loopEnd > tb.loopStart + 1);

        const int rawTranspose = (int)(juce::int8)rec[kToneTransposeOffset];
        const int rawFine = (int)(juce::int8)rec[kToneFineTuneOffset];
        const int rawLevel = (int)rec[kToneLevelOffset];
        tb.transpose = juce::jlimit(-48, 48, rawTranspose);
        tb.fineTune = juce::jlimit(-99, 99, (int)std::lround((double)rawFine * 100.0 / 64.0));
        tb.level = (rawLevel > 0 && rawLevel <= 127) ? rawLevel : 127;
        tb.valid = true;
        tb.provisional = false;
        ++validOriginalTones;
    }

    if (validOriginalTones == 0)
        return false;

    // Resolve sub-tones that inherit wave allocation from their source tone.
    for (int t = 0; t < kToneRecordCount; ++t) {
        auto& meta = rawTones[(size_t)t];
        if (meta.block.valid || !meta.isSubTone)
            continue;
        if (meta.sourceTone < 0 || meta.sourceTone >= kToneRecordCount)
            continue;
        const auto& src = rawTones[(size_t)meta.sourceTone].block;
        if (!src.valid)
            continue;
        const auto* rec = bytes + kToneTableOffset + (juce::int64)t * kToneRecordSize;
        if (meta.block.name.isEmpty())
            continue;
        meta.block = src;
        meta.block.toneIndex = t;
        meta.block.name = readFixedAscii(rec + kToneNameOffset, kToneNameLen);
        const int origKey = (int)rec[kToneOrigKeyOffset];
        if (origKey >= 11 && origKey <= 127)
            meta.block.rootNote = origKey;
        const int rawTranspose = (int)(juce::int8)rec[kToneTransposeOffset];
        const int rawFine = (int)(juce::int8)rec[kToneFineTuneOffset];
        const int rawLevel = (int)rec[kToneLevelOffset];
        meta.block.transpose = juce::jlimit(-48, 48, rawTranspose);
        meta.block.fineTune = juce::jlimit(-99, 99, (int)std::lround((double)rawFine * 100.0 / 64.0));
        meta.block.level = (rawLevel > 0 && rawLevel <= 127) ? rawLevel : 127;
        meta.block.valid = true;
        meta.block.provisional = false;
    }

    std::array<bool, kToneRecordCount> slotIsValid{};
    for (int t = 0; t < kToneRecordCount; ++t) {
        if (rawTones[(size_t)t].block.valid) {
            slotIsValid[(size_t)t] = true;
            out.tones.push_back(rawTones[(size_t)t].block);
        }
    }

    const bool is256 = uses256BytePatches(out.system);
    const int patchCount = is256 ? kS550PatchCount : kS50PatchCount;
    const int patchStride = is256 ? kS550PatchSize : kS50PatchSize;

    for (int p = 0; p < patchCount; ++p) {
        const juce::int64 patchOff = kPatchTableOffset + (juce::int64)p * patchStride;
        if (patchOff + patchStride > size)
            break;
        const auto* rec = bytes + patchOff;
        bool allZero = true;
        for (int b = 0; b < patchStride; ++b) {
            if (rec[b] != 0) {
                allZero = false;
                break;
            }
        }
        if (allZero)
            continue;

        PatchBlock patch;
        patch.patchIndex = p;
        patch.name = readFixedAscii(rec + kPatchNameOffset, kPatchNameLen);
        patch.bendRange = juce::jlimit(0, 12, (int)rec[kPatchBendRangeOffset]);
        patch.keyMode = juce::jlimit(0, 4, (int)rec[kPatchKeyModeOffset]);
        patch.velThreshold = juce::jlimit(0, 127, (int)rec[kPatchVelThreshOffset]);

        for (int k = 0; k < kKeymapNoteCount; ++k) {
            const int t1 = (int)rec[kPatchToneLayer1Offset + k];
            const int t2 = (int)rec[kPatchToneLayer2Offset + k];
            if (t1 < kToneRecordCount && slotIsValid[(size_t)t1]) {
                patch.toneLayer1[(size_t)k] = t1;
                patch.hasMappedTones = true;
            }
            if (t2 < kToneRecordCount && slotIsValid[(size_t)t2]) {
                patch.toneLayer2[(size_t)k] = t2;
                patch.hasMappedTones = true;
            }
        }

        if (patch.name.isNotEmpty() || patch.hasMappedTones)
            out.patches.push_back(std::move(patch));
    }

    out.provisional = false;
    return true;
}

// Legacy DOS 8.3 directory fallback for non-hardware dumps.
struct DirectoryEntry {
    juce::String name;
    juce::int64 startByte = 0;
    juce::int64 lengthBytes = 0;
};

std::vector<DirectoryEntry> scanDirectory(const juce::MemoryBlock& image, juce::StringArray& warnings) {
    std::vector<DirectoryEntry> entries;
    const auto* bytes = static_cast<const juce::uint8*>(image.getData());
    const auto size = (juce::int64)image.getSize();
    if (size < 0x420)
        return entries;

    const juce::int64 tableOffset = 0x200;
    const int kEntrySize = 32;
    const int kMaxEntries = 64;

    juce::int64 cursorBytes = 0;
    for (int i = 0; i < kMaxEntries; ++i) {
        const juce::int64 off = tableOffset + (juce::int64)i * kEntrySize;
        if (off + kEntrySize > size)
            break;

        const auto* e = bytes + off;
        auto name = readDosAsciiName(e, 8);
        auto ext = readDosAsciiName(e + 8, 3);
        if (name.isEmpty())
            break;

        const bool toneExtension = ext.equalsIgnoreCase("S50") || ext.equalsIgnoreCase("S55") ||
                                   ext.equalsIgnoreCase("S33") || ext.equalsIgnoreCase("W30") ||
                                   ext.equalsIgnoreCase("TNE") || ext.equalsIgnoreCase("TONE");
        if (!toneExtension)
            continue;

        DirectoryEntry entry;
        entry.name = name;
        if (ext.isNotEmpty())
            entry.name << "." << ext;

        juce::uint32 sectors = 0;
        std::memcpy(&sectors, e + 28, 4);
        if (sectors == 0 || sectors > (juce::uint32)(size / 512))
            sectors = 6;
        entry.lengthBytes = (juce::int64)sectors * 512;
        entry.startByte = cursorBytes;
        cursorBytes += entry.lengthBytes;
        entries.push_back(entry);
    }

    if (!entries.empty()) {
        const juce::int64 payloadStart = tableOffset + kMaxEntries * kEntrySize;
        juce::int64 total = 0;
        for (auto& e : entries)
            total += e.lengthBytes;
        if (payloadStart + total > size) {
            warnings.add("directory lengths exceed the image; clamping to the dump size");
            const juce::int64 available = juce::jmax<juce::int64>(0, size - payloadStart);
            const double scale = total > 0 ? (double)available / (double)total : 0.0;
            juce::int64 offset = 0;
            for (auto& e : entries) {
                e.startByte = payloadStart + offset;
                e.lengthBytes = juce::jmax<juce::int64>(3, (juce::int64)((double)e.lengthBytes * scale));
                offset += e.lengthBytes;
            }
        } else {
            for (auto& e : entries)
                e.startByte += payloadStart;
        }
    }

    return entries;
}

bool parseDiskImageData(const juce::MemoryBlock& data, const juce::String& fallbackName,
                        DiskImage& out, juce::String& error) {
    out = {};
    error.clear();

    if (data.getSize() < 1024) {
        error = "disk image is unreadable or too small";
        return false;
    }

    out.sizeBytes = (juce::int64)data.getSize();
    out.system = detectSystem(data);
    if (out.system.isEmpty()) {
        if (out.sizeBytes == kFloppy720K || out.sizeBytes == kFloppy1440K)
            out.system = "S-series";
        else
            out.system = "unknown";
    }

    if (parseHardwareSSeriesLayout(data, out))
        return true;

    auto entries = scanDirectory(data, out.warnings);
    if (!entries.empty()) {
        int idx = 0;
        for (auto& e : entries) {
            ToneBlock tone;
            tone.toneIndex = idx++;
            tone.name = e.name;
            tone.dataOffset = e.startByte;
            tone.dataBytes = e.lengthBytes;
            tone.rootNote = 60;
            tone.loopMode = kLoopModeOneShot;
            tone.sampleRate = kSampleRate30k;
            tone.valid = true;
            tone.provisional = true;
            out.tones.push_back(tone);
        }
        out.provisional = true;
        return true;
    }

    const juce::int64 header = juce::jmin<juce::int64>(out.sizeBytes, 0x400);
    ToneBlock tone;
    tone.toneIndex = 0;
    tone.name = fallbackName.toUpperCase();
    tone.dataOffset = header;
    tone.dataBytes = out.sizeBytes - header;
    tone.rootNote = 60;
    tone.loopMode = kLoopModeOneShot;
    tone.sampleRate = kSampleRate30k;
    tone.valid = true;
    tone.provisional = true;
    out.tones.push_back(tone);
    out.provisional = true;
    out.warnings.add("no tone directory found; exporting the raw payload as a single tone");
    return true;
}

const ToneBlock* findToneBySlot(const DiskImage& disk, int slot) {
    for (const auto& t : disk.tones)
        if (t.toneIndex == slot)
            return &t;
    return nullptr;
}

void appendU32(std::vector<juce::uint8>& out, juce::uint32 v) {
    out.push_back((juce::uint8)(v & 0xFF));
    out.push_back((juce::uint8)((v >> 8) & 0xFF));
    out.push_back((juce::uint8)((v >> 16) & 0xFF));
    out.push_back((juce::uint8)((v >> 24) & 0xFF));
}

void appendU16(std::vector<juce::uint8>& out, juce::uint16 v) {
    out.push_back((juce::uint8)(v & 0xFF));
    out.push_back((juce::uint8)((v >> 8) & 0xFF));
}

void appendTag(std::vector<juce::uint8>& out, const char* tag) {
    for (int i = 0; i < 4; ++i)
        out.push_back((juce::uint8)tag[i]);
}

struct KeyZoneSpec {
    int toneSlot = -1;
    int loKey = 0;
    int hiKey = 127;
    int loVel = 0;
    int hiVel = 127;
};

void collectContiguousZones(const std::array<int, kKeymapNoteCount>& layer,
                            const std::array<int, kKeymapNoteCount>* skipMatchingLayer,
                            int loVel, int hiVel, std::vector<KeyZoneSpec>& out) {
    int runTone = -1;
    int runStartKey = -1;

    auto flush = [&](int endKey) {
        if (runTone >= 0 && runStartKey >= 0 && endKey >= runStartKey) {
            out.push_back({runTone, runStartKey, endKey, loVel, hiVel});
        }
        runTone = -1;
        runStartKey = -1;
    };

    for (int k = 0; k < kKeymapNoteCount; ++k) {
        const int midiNote = kKeymapNoteStart + k;
        int tone = layer[(size_t)k];
        if (skipMatchingLayer != nullptr && (*skipMatchingLayer)[(size_t)k] == tone)
            tone = -1;
        if (tone != runTone) {
            flush(midiNote - 1);
            if (tone >= 0) {
                runTone = tone;
                runStartKey = midiNote;
            }
        }
    }
    flush(kKeymapNoteStart + kKeymapNoteCount - 1);
}

struct DecodedToneSample {
    std::vector<juce::int16> pcm;
    bool looped = false;
    juce::int64 loopStart = 0;
    juce::int64 loopEnd = 0;
    int sampleMode = 0;
};

bool decodeToneToInt16(const juce::MemoryBlock& diskData, const ToneBlock& tone,
                       DecodedToneSample& out) {
    out = {};
    const auto* bytes = static_cast<const juce::uint8*>(diskData.getData());
    const juce::int64 fileSize = (juce::int64)diskData.getSize();
    if (tone.dataOffset < 0 || tone.dataOffset >= fileSize)
        return false;

    const juce::int64 available = fileSize - tone.dataOffset;
    const juce::int64 usableBytes = juce::jmax<juce::int64>(0, juce::jmin(tone.dataBytes, available));
    if (usableBytes < 3)
        return false;

    auto full = unpack12BitLinearToInt16(bytes + tone.dataOffset, (size_t)usableBytes);
    if (full.empty())
        return false;

    const juce::int64 totalFrames = (juce::int64)full.size();
    const juce::int64 start = juce::jlimit<juce::int64>(0, totalFrames - 1, tone.startPoint);
    const juce::int64 end = tone.endPoint > start
                                ? juce::jlimit<juce::int64>(start + 1, totalFrames, tone.endPoint)
                                : totalFrames;
    const juce::int64 sliceLen = end - start;
    if (sliceLen <= 0)
        return false;

    out.pcm.assign(full.begin() + (std::ptrdiff_t)start, full.begin() + (std::ptrdiff_t)end);

    if (tone.loopMode == kLoopModeReverse) {
        std::reverse(out.pcm.begin(), out.pcm.end());
        out.looped = false;
        out.sampleMode = 0;
        return true;
    }

    if (tone.loopMode == kLoopModeOneShot || !tone.hasLoop) {
        out.looped = false;
        out.sampleMode = 0;
        return true;
    }

    const juce::int64 relLoopStart =
        juce::jlimit<juce::int64>(0, sliceLen - 1, tone.loopStart - start);
    const juce::int64 relLoopEnd =
        juce::jlimit<juce::int64>(relLoopStart + 1, sliceLen, tone.loopEnd - start);

    if (relLoopEnd <= relLoopStart + 1) {
        out.looped = false;
        out.sampleMode = 0;
        return true;
    }

    if (tone.loopMode == kLoopModeAlternating && relLoopEnd > relLoopStart + 2) {
        // Synthesize ping-pong loop by appending the reversed loop body.
        const juce::int64 reverseStart = relLoopEnd - 2;
        const juce::int64 reverseEnd = relLoopStart + 1;
        out.pcm.reserve((size_t)relLoopEnd + (size_t)(reverseStart - reverseEnd + 1));
        out.pcm.resize((size_t)relLoopEnd);
        for (juce::int64 i = reverseStart; i >= reverseEnd; --i)
            out.pcm.push_back(out.pcm[(size_t)i]);
        out.looped = true;
        out.loopStart = relLoopStart;
        out.loopEnd = (juce::int64)out.pcm.size();
        out.sampleMode = 1;
        return true;
    }

    out.looped = true;
    out.loopStart = relLoopStart;
    out.loopEnd = relLoopEnd;
    out.sampleMode = 1;
    return true;
}

int levelToAttenuationCb(int level) {
    if (level <= 0 || level >= 127)
        return 0;
    const double db = -20.0 * std::log10((double)level / 127.0);
    return juce::jlimit(0, 960, (int)std::lround(db * 10.0));
}

} // namespace

//==============================================================================
std::vector<float> unpack12BitLinear(const void* packedBytes, size_t numPackedBytes) {
    std::vector<float> output;
    if (packedBytes == nullptr)
        return output;

    output.reserve((numPackedBytes / 3) * 2);
    const auto* bytes = static_cast<const juce::uint8*>(packedBytes);

    for (size_t i = 0; i + 2 < numPackedBytes; i += 3) {
        const juce::uint8 b0 = bytes[i];
        const juce::uint8 b1 = bytes[i + 1];
        const juce::uint8 b2 = bytes[i + 2];

        juce::int16 s0 = (juce::int16)((b0 << 4) | (b1 >> 4));
        if (s0 & 0x0800)
            s0 |= (juce::int16)0xF000;

        juce::int16 s1 = (juce::int16)((b2 << 4) | (b1 & 0x0F));
        if (s1 & 0x0800)
            s1 |= (juce::int16)0xF000;

        output.push_back((float)s0 / 2048.0f);
        output.push_back((float)s1 / 2048.0f);
    }
    return output;
}

std::vector<juce::int16> unpack12BitLinearToInt16(const void* packedBytes, size_t numPackedBytes) {
    std::vector<juce::int16> output;
    if (packedBytes == nullptr)
        return output;

    output.reserve((numPackedBytes / 3) * 2);
    const auto* bytes = static_cast<const juce::uint8*>(packedBytes);

    for (size_t i = 0; i + 2 < numPackedBytes; i += 3) {
        const juce::uint8 b0 = bytes[i];
        const juce::uint8 b1 = bytes[i + 1];
        const juce::uint8 b2 = bytes[i + 2];

        juce::int16 s0 = (juce::int16)((b0 << 4) | (b1 >> 4));
        if (s0 & 0x0800)
            s0 |= (juce::int16)0xF000;

        juce::int16 s1 = (juce::int16)((b2 << 4) | (b1 & 0x0F));
        if (s1 & 0x0800)
            s1 |= (juce::int16)0xF000;

        output.push_back((juce::int16)(s0 << 4));
        output.push_back((juce::int16)(s1 << 4));
    }
    return output;
}

bool parseDiskImage(const juce::File& image, DiskImage& out, juce::String& error) {
    out = {};
    error.clear();

    if (!image.existsAsFile()) {
        error = "disk image not found: " + image.getFullPathName();
        return false;
    }

    juce::MemoryBlock data;
    if (!image.loadFileAsData(data)) {
        error = "disk image is unreadable: " + image.getFullPathName();
        return false;
    }

    return parseDiskImageData(data, image.getFileNameWithoutExtension(), out, error);
}

bool writeWav24WithLoop(const juce::File& outputWav, const std::vector<float>& samples,
                        double sampleRate, int rootNote, bool hasLoop, juce::int64 loopStart,
                        juce::int64 loopEnd, int loopMode, juce::String& error) {
    error.clear();
    if (samples.empty()) {
        error = "no samples to write";
        return false;
    }

    const int numFrames = (int)samples.size();
    const int bytesPerSample = 3;
    const int blockAlign = bytesPerSample;
    const juce::uint32 dataBytes = (juce::uint32)(numFrames * bytesPerSample);

    juce::MemoryBlock pcm;
    pcm.setSize((size_t)dataBytes);
    auto* dst = static_cast<juce::uint8*>(pcm.getData());
    for (int i = 0; i < numFrames; ++i) {
        const float clamped = juce::jlimit(-1.0f, 1.0f, samples[(size_t)i]);
        auto v = (juce::int32)std::lround((double)clamped * 8388607.0);
        v = juce::jlimit((juce::int32)-8388608, (juce::int32)8388607, v);
        dst[i * 3 + 0] = (juce::uint8)(v & 0xFF);
        dst[i * 3 + 1] = (juce::uint8)((v >> 8) & 0xFF);
        dst[i * 3 + 2] = (juce::uint8)((v >> 16) & 0xFF);
    }

    std::vector<juce::uint8> chunk;
    chunk.reserve((size_t)dataBytes + 128);

    appendTag(chunk, "RIFF");
    const juce::uint32 smplChunkSize = hasLoop ? 36u + 24u : 36u;
    appendU32(chunk, 0);
    appendTag(chunk, "WAVE");

    appendTag(chunk, "fmt ");
    appendU32(chunk, 16);
    appendU16(chunk, 1);
    appendU16(chunk, 1);
    appendU32(chunk, (juce::uint32)std::lround(sampleRate));
    appendU32(chunk, (juce::uint32)std::lround(sampleRate * blockAlign));
    appendU16(chunk, (juce::uint16)blockAlign);
    appendU16(chunk, (juce::uint16)(bytesPerSample * 8));

    appendTag(chunk, "smpl");
    appendU32(chunk, smplChunkSize);
    appendU32(chunk, 0);
    appendU32(chunk, 0);
    appendU32(chunk, (juce::uint32)std::lround(1.0e9 / juce::jmax(1.0, sampleRate)));
    appendU32(chunk, (juce::uint32)juce::jlimit(0, 127, rootNote));
    appendU32(chunk, 0);
    appendU32(chunk, 0);
    appendU32(chunk, 0);
    appendU32(chunk, hasLoop ? 1u : 0u);
    appendU32(chunk, 0);
    if (hasLoop) {
        const juce::int64 maxFrame = juce::jmax<juce::int64>(0, (juce::int64)numFrames - 1);
        const juce::uint32 start = (juce::uint32)juce::jlimit<juce::int64>(0, maxFrame, loopStart);
        const juce::uint32 end = (juce::uint32)juce::jlimit<juce::int64>(start, maxFrame, loopEnd);
        appendU32(chunk, 0);
        appendU32(chunk, (juce::uint32)juce::jlimit(0, 1, loopMode));
        appendU32(chunk, start);
        appendU32(chunk, end);
        appendU32(chunk, 0);
        appendU32(chunk, 0);
    }

    appendTag(chunk, "data");
    appendU32(chunk, dataBytes);
    chunk.insert(chunk.end(), dst, dst + dataBytes);
    if (dataBytes % 2 != 0)
        chunk.push_back(0);

    const juce::uint32 totalSize = (juce::uint32)(chunk.size() - 8);
    chunk[4] = (juce::uint8)(totalSize & 0xFF);
    chunk[5] = (juce::uint8)((totalSize >> 8) & 0xFF);
    chunk[6] = (juce::uint8)((totalSize >> 16) & 0xFF);
    chunk[7] = (juce::uint8)((totalSize >> 24) & 0xFF);

    auto parent = outputWav.getParentDirectory();
    if (!parent.isDirectory() && !parent.createDirectory()) {
        error = "cannot create " + parent.getFullPathName();
        return false;
    }

    {
        juce::FileOutputStream out(outputWav);
        if (!out.openedOk()) {
            error = "cannot open " + outputWav.getFullPathName() + " for writing";
            return false;
        }
        out.setPosition(0);
        out.truncate();
        const bool wrote = out.write(chunk.data(), chunk.size());
        out.flush();
        if (!wrote) {
            error = "failed writing " + outputWav.getFullPathName();
            return false;
        }
    }

    juce::WavAudioFormat format;
    std::unique_ptr<juce::AudioFormatReader> reader(
        format.createReaderFor(new juce::FileInputStream(outputWav), true));
    if (reader == nullptr) {
        error = "written WAV could not be re-read";
        return false;
    }
    if (reader->numChannels != 1 || reader->lengthInSamples < numFrames - 1) {
        error = "written WAV read back as " + juce::String(reader->numChannels) + "ch / " +
                juce::String(reader->lengthInSamples) + " frames, expected " +
                juce::String(numFrames);
        return false;
    }
    return true;
}

bool extractTone(const juce::File& image, int toneIndex, const juce::File& outputWav,
                 ExtractResult& result, juce::String& error) {
    result = {};
    error.clear();

    if (!image.existsAsFile()) {
        error = "disk image not found: " + image.getFullPathName();
        return false;
    }

    juce::MemoryBlock data;
    if (!image.loadFileAsData(data)) {
        error = "cannot read " + image.getFullPathName();
        return false;
    }

    DiskImage disk;
    if (!parseDiskImageData(data, image.getFileNameWithoutExtension(), disk, error))
        return false;

    if (disk.tones.empty()) {
        error = "no tones found in " + image.getFileName();
        return false;
    }

    const int index = juce::jlimit(0, (int)disk.tones.size() - 1, toneIndex);
    const auto& tone = disk.tones[(size_t)index];

    const auto* bytes = static_cast<const juce::uint8*>(data.getData());
    const juce::int64 available = (juce::int64)data.getSize() - tone.dataOffset;
    const juce::int64 usable = juce::jmax<juce::int64>(0, juce::jmin(tone.dataBytes, available));
    if (usable < 3) {
        error = "tone payload is empty";
        return false;
    }

    auto samples = unpack12BitLinear(bytes + tone.dataOffset, (size_t)usable);
    if (samples.empty()) {
        error = "tone payload decoded to zero samples";
        return false;
    }

    juce::int64 relLoopStart = tone.loopStart;
    juce::int64 relLoopEnd = tone.loopEnd;
    if (!tone.provisional && tone.endPoint > tone.startPoint) {
        const juce::int64 totalFrames = (juce::int64)samples.size();
        const juce::int64 start = juce::jlimit<juce::int64>(0, totalFrames - 1, tone.startPoint);
        const juce::int64 end = juce::jlimit<juce::int64>(start + 1, totalFrames, tone.endPoint);
        samples.assign(samples.begin() + (std::ptrdiff_t)start,
                       samples.begin() + (std::ptrdiff_t)end);
        relLoopStart = juce::jmax<juce::int64>(0, tone.loopStart - start);
        relLoopEnd = juce::jmax<juce::int64>(relLoopStart, tone.loopEnd - start);
    }

    if (!writeWav24WithLoop(outputWav, samples, tone.sampleRate, tone.rootNote, tone.hasLoop,
                            relLoopStart, relLoopEnd, tone.loopMode, error)) {
        return false;
    }

    result.wavFile = outputWav;
    result.toneName = tone.name;
    result.rootNote = tone.rootNote;
    result.hasLoop = tone.hasLoop;
    result.loopStart = relLoopStart;
    result.loopEnd = relLoopEnd;
    result.loopMode = tone.loopMode;
    result.frames = (juce::int64)samples.size();
    result.sampleRate = tone.sampleRate;
    result.provisional = tone.provisional;
    return true;
}

bool compilePatchToSf2(const juce::File& diskImage, int patchIndex, const juce::File& outSf2,
                       Sf2CompileResult& result, juce::String& error,
                       const juce::String& preferredPatchName,
                       const std::function<void(double, const juce::String&)>& progress) {
    result = {};
    error.clear();

    if (!diskImage.existsAsFile()) {
        error = "disk image not found: " + diskImage.getFullPathName();
        return false;
    }

    if (progress)
        progress(0.05, "Decoding Roland S-Series disk");

    juce::MemoryBlock data;
    if (!diskImage.loadFileAsData(data)) {
        error = "cannot read " + diskImage.getFullPathName();
        return false;
    }

    DiskImage disk;
    if (!parseDiskImageData(data, diskImage.getFileNameWithoutExtension(), disk, error))
        return false;

    result.system = disk.system;
    result.provisional = disk.provisional;

    if (disk.provisional) {
        error = "disk image does not match a recognized Roland S-series layout";
        return false;
    }

    if (disk.tones.empty()) {
        error = "no valid tones found in " + diskImage.getFileName();
        return false;
    }

    const PatchBlock* chosenPatch = nullptr;
    if (preferredPatchName.isNotEmpty()) {
        const auto needle = preferredPatchName.trim();
        for (const auto& p : disk.patches) {
            if (p.name.equalsIgnoreCase(needle)) {
                chosenPatch = &p;
                break;
            }
        }
    }
    if (chosenPatch == nullptr && !disk.patches.empty()) {
        for (const auto& p : disk.patches) {
            if (p.patchIndex == patchIndex) {
                chosenPatch = &p;
                break;
            }
        }
        if (chosenPatch == nullptr) {
            const int clamped = juce::jlimit(0, (int)disk.patches.size() - 1, patchIndex);
            chosenPatch = &disk.patches[(size_t)clamped];
        }
    }

    std::vector<KeyZoneSpec> zoneSpecs;
    juce::String patchName = diskImage.getFileNameWithoutExtension();

    if (chosenPatch != nullptr) {
        if (chosenPatch->name.isNotEmpty())
            patchName = chosenPatch->name;

        if (chosenPatch->hasMappedTones) {
            if (chosenPatch->keyMode == kKeyModeVelSwitch) {
                const int split = juce::jlimit(1, 126, chosenPatch->velThreshold);
                collectContiguousZones(chosenPatch->toneLayer1, nullptr, 0, split, zoneSpecs);
                collectContiguousZones(chosenPatch->toneLayer2, nullptr, split + 1, 127, zoneSpecs);
            } else if (chosenPatch->keyMode == kKeyModeXFade ||
                       chosenPatch->keyMode == kKeyModeVMix ||
                       chosenPatch->keyMode == kKeyModeUnison) {
                collectContiguousZones(chosenPatch->toneLayer1, nullptr, 0, 127, zoneSpecs);
                const auto* skipDup = (chosenPatch->keyMode == kKeyModeUnison)
                                          ? nullptr
                                          : &chosenPatch->toneLayer1;
                collectContiguousZones(chosenPatch->toneLayer2, skipDup, 0, 127, zoneSpecs);
            } else {
                collectContiguousZones(chosenPatch->toneLayer1, nullptr, 0, 127, zoneSpecs);
            }
        }
    }

    if (zoneSpecs.empty()) {
        const auto& fallbackTone = disk.tones.front();
        zoneSpecs.push_back({fallbackTone.toneIndex, 0, 127, 0, 127});
        if (patchName.isEmpty() && fallbackTone.name.isNotEmpty())
            patchName = fallbackTone.name;
    }

    if (progress)
        progress(0.25, "Compiling multi-zone SF2 bank");

    SfzSf2::Sf2Bank bank;
    bank.name = patchName;

    std::map<int, int> toneSlotToSampleIndex;
    std::vector<DecodedToneSample> decodedSamples;

    SfzSf2::Sf2Preset preset;
    preset.name = patchName;

    for (const auto& spec : zoneSpecs) {
        const ToneBlock* tone = findToneBySlot(disk, spec.toneSlot);
        if (tone == nullptr)
            continue;

        int sampleIndex = -1;
        auto it = toneSlotToSampleIndex.find(spec.toneSlot);
        if (it != toneSlotToSampleIndex.end()) {
            sampleIndex = it->second;
        } else {
            DecodedToneSample decoded;
            if (!decodeToneToInt16(data, *tone, decoded) || decoded.pcm.empty())
                continue;

            sampleIndex = (int)decodedSamples.size();
            toneSlotToSampleIndex[spec.toneSlot] = sampleIndex;

            SfzSf2::Sf2SampleHeader sh;
            sh.name = tone->name.isNotEmpty()
                          ? tone->name
                          : ("Tone " + juce::String(tone->toneIndex + 1));
            sh.dataIndex = sampleIndex;
            sh.looped = decoded.looped;
            sh.loopStart = decoded.loopStart;
            sh.loopEnd = decoded.loopEnd;
            sh.sampleRate = (int)std::lround(tone->sampleRate);
            sh.rootKey = juce::jlimit(0, 127, tone->rootNote);

            bank.dataFrames.push_back((juce::int64)decoded.pcm.size());
            bank.samples.push_back(std::move(sh));
            decodedSamples.push_back(std::move(decoded));
        }

        const auto& decoded = decodedSamples[(size_t)sampleIndex];
        SfzSf2::Sf2Zone zone;
        zone.sampleIndex = sampleIndex;
        zone.loKey = juce::jlimit(0, 127, spec.loKey);
        zone.hiKey = juce::jlimit(zone.loKey, 127, spec.hiKey);
        zone.loVel = juce::jlimit(0, 127, spec.loVel);
        zone.hiVel = juce::jlimit(zone.loVel, 127, spec.hiVel);
        zone.attenuationCb = levelToAttenuationCb(tone->level);
        zone.coarseTune = tone->transpose;
        zone.fineTune = tone->fineTune;
        zone.sampleMode = decoded.sampleMode;
        preset.zones.push_back(zone);
    }

    if (preset.zones.empty() || decodedSamples.empty()) {
        error = "no decodable tone wave data found for patch " + patchName;
        return false;
    }

    bank.presets.push_back(std::move(preset));

    const auto streamer = [&decodedSamples](int dataIndex, juce::OutputStream& out) -> bool {
        if (dataIndex < 0 || dataIndex >= (int)decodedSamples.size())
            return false;
        const auto& pcm = decodedSamples[(size_t)dataIndex].pcm;
        if (pcm.empty())
            return false;
        return out.write(pcm.data(), pcm.size() * sizeof(juce::int16));
    };

    const auto wrappedProgress = [&progress](double frac, const juce::String& stage) {
        if (progress)
            progress(0.30 + 0.70 * juce::jlimit(0.0, 1.0, frac), stage);
    };

    if (!SfzSf2::writeSf2Bank(outSf2, bank, streamer, nullptr, wrappedProgress, error))
        return false;

    result.sf2File = outSf2;
    result.patchName = patchName;
    result.system = disk.system;
    result.zoneCount = (int)bank.presets.front().zones.size();
    result.sampleCount = (int)bank.samples.size();
    result.rootNote = bank.samples.front().rootKey;
    result.hasLoop = bank.samples.front().looped;
    result.sampleRate = (double)bank.samples.front().sampleRate;
    result.provisional = false;
    return true;
}

} // namespace RolandDiskExtractor
} // namespace Fanfare
