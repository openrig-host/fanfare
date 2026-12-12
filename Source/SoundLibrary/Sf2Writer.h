#pragma once

#include <JuceHeader.h>
#include <atomic>
#include <cstring>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

namespace Fanfare {
namespace SfzSf2 {

using ProgressCallback = std::function<void(double fraction, const juce::String &stage)>;

namespace Sf2Const {
constexpr int VersionMajor = 2;
constexpr int VersionMinor = 1;
constexpr const char *SoundEngineName = "EMU8000";
constexpr int NameWidth = 20;
constexpr int PaddingFrames = 46;
constexpr int BytesPerFrame = 2;
constexpr int PresetsPerBank = 128;
constexpr int MaxIndex16 = 65535;
constexpr juce::uint64 MaxRiffBytes = 0xFFFFFFFFull;
constexpr int ModRecordBytes = 10;
constexpr int CoarseUnit = 32768;
constexpr int MonoSampleType = 1;

namespace Gen {
constexpr juce::uint16 StartAddrsOffset = 0;
constexpr juce::uint16 EndAddrsOffset = 1;
constexpr juce::uint16 StartAddrsCoarseOffset = 4;
constexpr juce::uint16 EndAddrsCoarseOffset = 12;
constexpr juce::uint16 Pan = 17;
constexpr juce::uint16 AttackVolEnv = 34;
constexpr juce::uint16 ReleaseVolEnv = 38;
constexpr juce::uint16 Instrument = 41;
constexpr juce::uint16 KeyRange = 43;
constexpr juce::uint16 VelRange = 44;
constexpr juce::uint16 InitialAttenuation = 48;
constexpr juce::uint16 CoarseTune = 51;
constexpr juce::uint16 FineTune = 52;
constexpr juce::uint16 SampleId = 53;
constexpr juce::uint16 SampleModes = 54;
} // namespace Gen
} // namespace Sf2Const

struct Sf2Zone {
    int sampleIndex = 0;
    int loKey = 0, hiKey = 127;
    int loVel = 0, hiVel = 127;
    juce::int64 startOffset = 0;
    juce::int64 endOffset = 0; // <= 0
    int pan = 0;               // tenths of a percent, -500..500
    std::optional<int> attackTimecents;
    std::optional<int> releaseTimecents;
    int attenuationCb = 0;
    int coarseTune = 0;
    int fineTune = 0;
    int sampleMode = 0;
};

struct Sf2SampleHeader {
    juce::String name;
    int dataIndex = 0;
    bool looped = false;
    juce::int64 loopStart = 0; // frames from sample start
    juce::int64 loopEnd = 0;   // frames from sample start, first frame after the loop
    int sampleRate = 44100;
    int rootKey = 60;
};

struct Sf2Preset {
    juce::String name;
    std::vector<Sf2Zone> zones;
};

struct Sf2Bank {
    juce::String name;
    std::vector<juce::int64> dataFrames;
    std::vector<Sf2SampleHeader> samples;
    std::vector<Sf2Preset> presets;
};

using Sf2SampleStreamer = std::function<bool(int dataIndex, juce::OutputStream &out)>;

namespace Sf2Detail {

class ByteWriter {
public:
    std::vector<juce::uint8> bytes;

    void u8(juce::uint32 v) { bytes.push_back((juce::uint8)(v & 0xFF)); }
    void u16(juce::uint32 v) {
        u8(v);
        u8(v >> 8);
    }
    void u32(juce::uint64 v) {
        for (int i = 0; i < 4; ++i)
            u8((juce::uint32)(v >> (8 * i)));
    }
    void fourCC(const char *id) {
        for (int i = 0; i < 4; ++i)
            u8((juce::uint8)id[i]);
    }
    void chunkHeader(const char *id, juce::uint64 size) {
        fourCC(id);
        u32(size);
    }
    void fixedName(const juce::String &name, int width) {
        const auto ascii = sanitize(name);
        for (int i = 0; i < width; ++i)
            u8(i < width - 1 && i < ascii.length() ? (juce::uint8)ascii[i] : 0);
    }
    void evenZString(const juce::String &text) {
        const auto ascii = sanitize(text);
        for (int i = 0; i < ascii.length(); ++i)
            u8((juce::uint8)ascii[i]);
        u8(0);
        if (bytes.size() & 1)
            u8(0);
    }
    void zeros(int count) { bytes.insert(bytes.end(), (std::size_t)count, 0); }
    void append(const ByteWriter &other) {
        bytes.insert(bytes.end(), other.bytes.begin(), other.bytes.end());
    }
    void table(const char *id, const ByteWriter &payload) {
        chunkHeader(id, payload.bytes.size());
        append(payload);
    }

    static juce::String sanitize(const juce::String &s) {
        juce::String out;
        for (int i = 0; i < s.length(); ++i) {
            const auto c = s[i];
            out += (c >= 32 && c < 127) ? (juce::juce_wchar)c : (juce::juce_wchar)'_';
        }
        return out;
    }
};

using Gens = std::vector<std::pair<juce::uint16, juce::uint16>>;

inline juce::uint16 gen16(int value) {
    return (juce::uint16)(juce::int16)juce::jlimit(-32768, 32767, value);
}

inline void addSplitOffset(Gens &gens, juce::uint16 fineOp, juce::uint16 coarseOp,
                           juce::int64 offset, Gens &coarseOut) {
    if (offset == 0)
        return;
    const auto coarse = (int)(offset / Sf2Const::CoarseUnit);
    const auto fine = (int)(offset - (juce::int64)coarse * Sf2Const::CoarseUnit);
    if (fine != 0)
        gens.push_back({fineOp, gen16(fine)});
    if (coarse != 0)
        coarseOut.push_back({coarseOp, gen16(coarse)});
}

inline Gens buildZoneGens(const Sf2Zone &z) {
    Gens gens;
    gens.push_back({Sf2Const::Gen::KeyRange,
                    (juce::uint16)(juce::jlimit(0, 127, z.loKey) |
                                   (juce::jlimit(0, 127, z.hiKey) << 8))});
    gens.push_back({Sf2Const::Gen::VelRange,
                    (juce::uint16)(juce::jlimit(0, 127, z.loVel) |
                                   (juce::jlimit(0, 127, z.hiVel) << 8))});

    Gens fine, coarse;
    addSplitOffset(fine, Sf2Const::Gen::StartAddrsOffset, Sf2Const::Gen::StartAddrsCoarseOffset,
                   z.startOffset, coarse);
    Gens endFine, endCoarse;
    addSplitOffset(endFine, Sf2Const::Gen::EndAddrsOffset, Sf2Const::Gen::EndAddrsCoarseOffset,
                   z.endOffset, endCoarse);
    gens.insert(gens.end(), fine.begin(), fine.end());
    gens.insert(gens.end(), endFine.begin(), endFine.end());
    gens.insert(gens.end(), coarse.begin(), coarse.end());
    gens.insert(gens.end(), endCoarse.begin(), endCoarse.end());

    if (z.pan != 0)
        gens.push_back({Sf2Const::Gen::Pan, gen16(z.pan)});
    if (z.attackTimecents)
        gens.push_back({Sf2Const::Gen::AttackVolEnv, gen16(*z.attackTimecents)});
    if (z.releaseTimecents)
        gens.push_back({Sf2Const::Gen::ReleaseVolEnv, gen16(*z.releaseTimecents)});
    if (z.attenuationCb != 0)
        gens.push_back({Sf2Const::Gen::InitialAttenuation, gen16(z.attenuationCb)});
    if (z.coarseTune != 0)
        gens.push_back({Sf2Const::Gen::CoarseTune, gen16(z.coarseTune)});
    if (z.fineTune != 0)
        gens.push_back({Sf2Const::Gen::FineTune, gen16(z.fineTune)});
    if (z.sampleMode != 0)
        gens.push_back({Sf2Const::Gen::SampleModes, gen16(z.sampleMode)});
    gens.push_back({Sf2Const::Gen::SampleId, gen16(z.sampleIndex)});
    return gens;
}

inline void writeGen(ByteWriter &w, juce::uint16 op, juce::uint16 amount) {
    w.u16(op);
    w.u16(amount);
}

inline void writeTerminalPresetHeader(ByteWriter &phdr, int bagIndex) {
    phdr.fixedName("EOP", Sf2Const::NameWidth);
    phdr.u16(0);
    phdr.u16(0);
    phdr.u16((juce::uint32)bagIndex);
    phdr.zeros(12);
}

inline bool buildPdta(const Sf2Bank &bank, const std::vector<juce::int64> &dataStarts,
                      ByteWriter &pdta, juce::String &error) {
    ByteWriter phdr, pbag, pmod, pgen, inst, ibag, imod, igen, shdr;
    const int presetCount = (int)bank.presets.size();
    if (presetCount == 0 || presetCount > Sf2Const::PresetsPerBank * Sf2Const::PresetsPerBank) {
        error = "invalid preset count";
        return false;
    }
    if (bank.samples.empty() || bank.samples.size() > (std::size_t)Sf2Const::MaxIndex16) {
        error = "sample count out of SF2 range";
        return false;
    }

    juce::uint64 zoneCount = 0, genCount = 0;
    for (int p = 0; p < presetCount; ++p) {
        const auto &preset = bank.presets[(std::size_t)p];
        phdr.fixedName(preset.name, Sf2Const::NameWidth);
        phdr.u16((juce::uint32)(p % Sf2Const::PresetsPerBank));
        phdr.u16((juce::uint32)(p / Sf2Const::PresetsPerBank));
        phdr.u16((juce::uint32)p);
        phdr.zeros(12);

        pbag.u16((juce::uint32)p);
        pbag.u16(0);
        writeGen(pgen, Sf2Const::Gen::Instrument, (juce::uint16)p);

        inst.fixedName(preset.name, Sf2Const::NameWidth);
        inst.u16((juce::uint32)zoneCount);

        for (const auto &zone : preset.zones) {
            if (zone.sampleIndex < 0 || zone.sampleIndex >= (int)bank.samples.size()) {
                error = "zone references a missing sample";
                return false;
            }
            if (genCount > (juce::uint64)Sf2Const::MaxIndex16 ||
                zoneCount > (juce::uint64)Sf2Const::MaxIndex16) {
                error = "bank has too many zones for SF2 16-bit indices";
                return false;
            }
            ibag.u16((juce::uint32)genCount);
            ibag.u16(0);
            const auto gens = buildZoneGens(zone);
            for (const auto &g : gens)
                writeGen(igen, g.first, g.second);
            genCount += gens.size();
            ++zoneCount;
        }
    }
    if (genCount > (juce::uint64)Sf2Const::MaxIndex16 ||
        zoneCount > (juce::uint64)Sf2Const::MaxIndex16) {
        error = "bank has too many zones for SF2 16-bit indices";
        return false;
    }

    writeTerminalPresetHeader(phdr, presetCount);
    pbag.u16((juce::uint32)presetCount);
    pbag.u16(0);
    writeGen(pgen, 0, 0);
    pmod.zeros(Sf2Const::ModRecordBytes);

    inst.fixedName("EOI", Sf2Const::NameWidth);
    inst.u16((juce::uint32)zoneCount);
    ibag.u16((juce::uint32)genCount);
    ibag.u16(0);
    writeGen(igen, 0, 0);
    imod.zeros(Sf2Const::ModRecordBytes);

    for (const auto &s : bank.samples) {
        const auto start = dataStarts[(std::size_t)s.dataIndex];
        const auto end = start + bank.dataFrames[(std::size_t)s.dataIndex];
        shdr.fixedName(s.name, Sf2Const::NameWidth);
        shdr.u32((juce::uint64)start);
        shdr.u32((juce::uint64)end);
        shdr.u32((juce::uint64)(s.looped ? start + s.loopStart : start));
        shdr.u32((juce::uint64)(s.looped ? start + s.loopEnd : start));
        shdr.u32((juce::uint32)juce::jlimit(400, 96000, s.sampleRate));
        shdr.u8((juce::uint32)juce::jlimit(0, 127, s.rootKey));
        shdr.u8(0);
        shdr.u16(0);
        shdr.u16(Sf2Const::MonoSampleType);
    }
    shdr.fixedName("EOS", Sf2Const::NameWidth);
    shdr.zeros(26);

    pdta.table("phdr", phdr);
    pdta.table("pbag", pbag);
    pdta.table("pmod", pmod);
    pdta.table("pgen", pgen);
    pdta.table("inst", inst);
    pdta.table("ibag", ibag);
    pdta.table("imod", imod);
    pdta.table("igen", igen);
    pdta.table("shdr", shdr);
    return true;
}

inline ByteWriter buildInfoList(const juce::String &bankName) {
    ByteWriter info;
    info.chunkHeader("ifil", 4);
    info.u16(Sf2Const::VersionMajor);
    info.u16(Sf2Const::VersionMinor);

    ByteWriter engine;
    engine.evenZString(Sf2Const::SoundEngineName);
    info.table("isng", engine);

    ByteWriter name;
    name.evenZString(bankName);
    info.table("INAM", name);
    return info;
}

inline bool reportCancelled(std::atomic<bool> *cancel, juce::String &error) {
    if (cancel != nullptr && cancel->load(std::memory_order_relaxed)) {
        error = "cancelled";
        return true;
    }
    return false;
}

} // namespace Sf2Detail

// Streams sample data straight into the file; pdta/INFO are small and built in memory.
// Written through a temporary file so a failed or cancelled run never leaves a partial bank.
inline bool writeSf2Bank(const juce::File &outFile, const Sf2Bank &bank,
                         const Sf2SampleStreamer &streamer, std::atomic<bool> *cancel,
                         const ProgressCallback &progress, juce::String &error) {
    std::vector<juce::int64> dataStarts;
    dataStarts.reserve(bank.dataFrames.size());
    juce::uint64 smplBytes = 0;
    for (const auto frames : bank.dataFrames) {
        dataStarts.push_back((juce::int64)(smplBytes / Sf2Const::BytesPerFrame));
        smplBytes += (juce::uint64)(frames + Sf2Const::PaddingFrames) * Sf2Const::BytesPerFrame;
    }

    Sf2Detail::ByteWriter pdta;
    if (!Sf2Detail::buildPdta(bank, dataStarts, pdta, error))
        return false;
    const auto info = Sf2Detail::buildInfoList(bank.name);

    const juce::uint64 sdtaListSize = 4 + 8 + smplBytes;
    const juce::uint64 riffSize =
        4 + (12 + info.bytes.size()) + (8 + sdtaListSize) + (12 + pdta.bytes.size());
    if (riffSize > Sf2Const::MaxRiffBytes) {
        error = "bank exceeds the 4 GB SF2 limit";
        return false;
    }

    Sf2Detail::ByteWriter head;
    head.chunkHeader("RIFF", riffSize);
    head.fourCC("sfbk");
    head.chunkHeader("LIST", 4 + info.bytes.size());
    head.fourCC("INFO");
    head.append(info);
    head.chunkHeader("LIST", sdtaListSize);
    head.fourCC("sdta");
    head.chunkHeader("smpl", smplBytes);

    const auto parent = outFile.getParentDirectory();
    if (!parent.isDirectory() && !parent.createDirectory()) {
        error = "cannot create " + parent.getFullPathName();
        return false;
    }

    juce::TemporaryFile temp(outFile);
    {
        juce::FileOutputStream out(temp.getFile());
        if (!out.openedOk()) {
            error = "cannot write " + temp.getFile().getFullPathName();
            return false;
        }
        out.write(head.bytes.data(), head.bytes.size());

        const std::vector<juce::uint8> padding(
            (std::size_t)Sf2Const::PaddingFrames * Sf2Const::BytesPerFrame, 0);
        juce::uint64 written = 0;
        for (std::size_t i = 0; i < bank.dataFrames.size(); ++i) {
            if (Sf2Detail::reportCancelled(cancel, error))
                return false;
            const auto before = out.getPosition();
            if (!streamer((int)i, out)) {
                if (error.isEmpty())
                    error = "failed to read sample data";
                return false;
            }
            const auto produced = out.getPosition() - before;
            if (produced != bank.dataFrames[i] * Sf2Const::BytesPerFrame) {
                error = "sample data length mismatch";
                return false;
            }
            out.write(padding.data(), padding.size());
            written += (juce::uint64)produced + padding.size();
            if (progress)
                progress(smplBytes > 0 ? (double)written / (double)smplBytes : 1.0,
                         "Writing samples");
        }

        Sf2Detail::ByteWriter tail;
        tail.chunkHeader("LIST", 4 + pdta.bytes.size());
        tail.fourCC("pdta");
        tail.append(pdta);
        out.write(tail.bytes.data(), tail.bytes.size());
        out.flush();
        if (!out.getStatus().wasOk()) {
            error = "write failed for " + outFile.getFullPathName();
            return false;
        }
    }

    if (!temp.overwriteTargetFileWithTemporary()) {
        error = "cannot replace " + outFile.getFullPathName();
        return false;
    }
    return true;
}

} // namespace SfzSf2
} // namespace Fanfare
