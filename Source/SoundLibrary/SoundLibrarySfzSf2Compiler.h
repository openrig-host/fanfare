#pragma once

#include "SfzParser.h"
#include "Sf2Writer.h"
#include "WavSampleReader.h"

#include <JuceHeader.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <map>
#include <vector>

// Compiles an SFZ + WAV sample tree into a SoundFont 2.01 bank so community
// libraries and converted Roland disks route through SoundFontEngine.
//
// One preset per .sfz file (largest first), one zone per playable region,
// 16-bit mono sample data streamed straight into the file (multi-channel
// sources are averaged). Supported opcodes: sample, default_path, key, lokey,
// hikey, pitch_keycenter, lovel, hivel, loop_mode, loop_start, loop_end,
// offset, end, pan, tune, transpose, volume, ampeg_attack, ampeg_release,
// trigger (only attack/first/legato), lorand/seq_position (first take only),
// plus <control>/<global>/<master>/<group> inheritance, #define and #include.

namespace Fanfare {
namespace SfzSf2 {

namespace CompileConst {
constexpr double ParseStageEnd = 0.05;
constexpr double ScanStageEnd = 0.15;
constexpr int MaxNameChars = 19;
constexpr double CentibelsPerDb = 10.0;
constexpr int MaxAttenuationCb = 1440;
constexpr double PanToTenthPercent = 5.0;
constexpr int PanLimitTenthPercent = 500;
constexpr double TimecentsPerOctave = 1200.0;
constexpr double MinEnvelopeSeconds = 0.001;
constexpr int MinTimecents = -12000;
constexpr int MaxTimecents = 8000;
constexpr int CentsPerSemitone = 100;
constexpr int MaxCoarseTune = 120;
constexpr int MinLoopFrames = 2;
constexpr int SampleModeNone = 0;
constexpr int SampleModeLoop = 1;
constexpr int SampleModeLoopRelease = 3;
} // namespace CompileConst

namespace CompileDetail {

struct WavEntry {
    juce::File file;
    WavInfo info;
};

class WavCatalog {
public:
    // Returns the entry index, or -1 when the file cannot be used.
    int find(const juce::File &file) {
        const auto key = file.getFullPathName();
        const auto it = indexByPath.find(key);
        if (it != indexByPath.end())
            return it->second;
        WavEntry entry;
        entry.file = file;
        juce::String ignored;
        int index = -1;
        if (readWavInfo(file, entry.info, ignored)) {
            index = (int)entries.size();
            entries.push_back(std::move(entry));
        }
        indexByPath[key] = index;
        return index;
    }

    std::vector<WavEntry> entries;

private:
    std::map<juce::String, int> indexByPath;
};

inline int toTimecents(double seconds) {
    const double clamped = juce::jmax(seconds, CompileConst::MinEnvelopeSeconds);
    return juce::jlimit(CompileConst::MinTimecents, CompileConst::MaxTimecents,
                        (int)std::lround(CompileConst::TimecentsPerOctave * std::log2(clamped)));
}

struct LoopPoints {
    bool looped = false;
    juce::int64 start = 0;
    juce::int64 end = 0; // first frame after the loop
};

inline LoopPoints resolveLoop(const Region &region, const WavInfo &wav) {
    LoopPoints loop;
    const bool wantsLoop =
        region.loopMode == LoopMode::Continuous || region.loopMode == LoopMode::Sustain;
    if (!wantsLoop || wav.frames < CompileConst::MinLoopFrames)
        return loop;

    juce::int64 start = region.loopStart != SfzConst::Unset ? region.loopStart
                        : wav.hasLoop                       ? wav.loopStart
                                                            : 0;
    juce::int64 lastFrame = region.loopEnd != SfzConst::Unset ? region.loopEnd
                            : wav.hasLoop                     ? wav.loopEnd
                                                              : wav.frames - 1;
    start = juce::jlimit<juce::int64>(0, wav.frames - 2, start);
    lastFrame = juce::jlimit<juce::int64>(start + 1, wav.frames - 1, lastFrame);
    loop.looped = true;
    loop.start = start;
    loop.end = lastFrame + 1;
    return loop;
}

inline void applyTuning(Sf2Zone &zone, int tuneCents) {
    const int coarse = juce::jlimit(-CompileConst::MaxCoarseTune, CompileConst::MaxCoarseTune,
                                    tuneCents / CompileConst::CentsPerSemitone);
    zone.coarseTune = coarse;
    zone.fineTune = tuneCents - (tuneCents / CompileConst::CentsPerSemitone) *
                                    CompileConst::CentsPerSemitone;
}

inline Sf2Zone buildZone(const Region &region, const WavInfo &wav, const LoopPoints &loop,
                         int sampleIndex, double referenceVolumeDb) {
    Sf2Zone zone;
    zone.sampleIndex = sampleIndex;
    zone.loKey = region.loKey;
    zone.hiKey = region.hiKey;
    zone.loVel = region.loVel;
    zone.hiVel = region.hiVel;
    zone.startOffset = juce::jlimit<juce::int64>(0, wav.frames - 1, region.offset);
    if (region.endFrame != SfzConst::EndUnset)
        zone.endOffset = juce::jlimit<juce::int64>(zone.startOffset + 1 - wav.frames, 0,
                                                   region.endFrame + 1 - wav.frames);
    zone.pan = juce::jlimit(-CompileConst::PanLimitTenthPercent, CompileConst::PanLimitTenthPercent,
                            (int)std::lround(region.pan * CompileConst::PanToTenthPercent));
    if (region.attackSec >= 0.0)
        zone.attackTimecents = toTimecents(region.attackSec);
    if (region.releaseSec >= 0.0)
        zone.releaseTimecents = toTimecents(region.releaseSec);
    zone.attenuationCb = juce::jlimit(
        0, CompileConst::MaxAttenuationCb,
        (int)std::lround((referenceVolumeDb - region.volumeDb) * CompileConst::CentibelsPerDb));
    applyTuning(zone, region.tuneCents);
    if (loop.looped)
        zone.sampleMode = region.loopMode == LoopMode::Sustain ? CompileConst::SampleModeLoopRelease
                                                               : CompileConst::SampleModeLoop;
    return zone;
}

inline juce::String sampleKey(int dataIndex, int rootKey, const LoopPoints &loop) {
    return juce::String(dataIndex) + "|" + juce::String(rootKey) + "|" + juce::String((int)loop.looped) +
           "|" + juce::String(loop.start) + "|" + juce::String(loop.end);
}

inline double referenceVolume(const std::vector<PresetSource> &presets) {
    double maxDb = 0.0;
    for (const auto &p : presets)
        for (const auto &r : p.regions)
            maxDb = juce::jmax(maxDb, r.volumeDb);
    return maxDb;
}

inline void report(const ProgressCallback &progress, double fraction, const char *stage) {
    if (progress)
        progress(fraction, stage);
}

} // namespace CompileDetail

inline bool compileSfzTreeToSf2(const juce::File &treeDir, const juce::File &outSoundFont,
                                const juce::String &presetName, std::atomic<bool> *cancel,
                                juce::String &error, const ProgressCallback &progress = {}) {
    using namespace CompileDetail;

    report(progress, 0.0, "Parsing SFZ files");
    std::vector<PresetSource> sources;
    if (!parseSfzTree(treeDir, sources, error))
        return false;
    auto isPreferredPreset = [](const juce::String &name) {
        return name.containsIgnoreCase("flat.Recommended") ||
               name.containsIgnoreCase("sfz_live");
    };
    std::stable_sort(sources.begin(), sources.end(),
                     [&](const PresetSource &a, const PresetSource &b) {
                         const bool prefA = isPreferredPreset(a.name);
                         const bool prefB = isPreferredPreset(b.name);
                         if (prefA != prefB)
                             return prefA;
                         return a.regions.size() > b.regions.size();
                     });
    report(progress, CompileConst::ParseStageEnd, "Reading sample headers");

    WavCatalog catalog;
    Sf2Bank bank;
    bank.name = presetName;
    std::map<juce::String, int> sampleIndexByKey;
    const double referenceDb = referenceVolume(sources);

    std::size_t totalRegions = 0, doneRegions = 0;
    for (const auto &s : sources)
        totalRegions += s.regions.size();

    juce::uint64 totalZones = 0;
    juce::uint64 totalGens = 0;

    for (const auto &source : sources) {
        Sf2Preset preset;
        preset.name = sources.size() == 1 ? presetName : source.name;
        const std::size_t savedSampleCount = bank.samples.size();
        std::vector<juce::String> addedSampleKeys;
        juce::uint64 presetGens = 0;

        for (const auto &region : source.regions) {
            if (Sf2Detail::reportCancelled(cancel, error))
                return false;
            if (++doneRegions % 64 == 0)
                report(progress,
                       CompileConst::ParseStageEnd +
                           (CompileConst::ScanStageEnd - CompileConst::ParseStageEnd) *
                               (double)doneRegions / (double)totalRegions,
                       "Reading sample headers");

            const int dataIndex = catalog.find(region.sampleFile);
            if (dataIndex < 0)
                continue;
            const auto &wav = catalog.entries[(std::size_t)dataIndex].info;
            const auto loop = resolveLoop(region, wav);

            const auto key = sampleKey(dataIndex, region.rootKey, loop);
            auto it = sampleIndexByKey.find(key);
            if (it == sampleIndexByKey.end()) {
                if ((int)bank.dataFrames.size() <= dataIndex)
                    bank.dataFrames.resize((std::size_t)dataIndex + 1, 0);
                bank.dataFrames[(std::size_t)dataIndex] = wav.frames;

                Sf2SampleHeader header;
                header.name = region.sampleFile.getFileNameWithoutExtension().substring(
                    0, CompileConst::MaxNameChars);
                header.dataIndex = dataIndex;
                header.looped = loop.looped;
                header.loopStart = loop.start;
                header.loopEnd = loop.end;
                header.sampleRate = wav.sampleRate;
                header.rootKey = region.rootKey;
                it = sampleIndexByKey.emplace(key, (int)bank.samples.size()).first;
                addedSampleKeys.push_back(key);
                bank.samples.push_back(std::move(header));
            }
            const auto zone = buildZone(region, wav, loop, it->second, referenceDb);
            presetGens += Sf2Detail::buildZoneGens(zone).size();
            preset.zones.push_back(zone);
        }
        if (preset.zones.empty())
            continue;
        const juce::uint64 presetZones = preset.zones.size();
        if (!bank.presets.empty() &&
            (totalZones + presetZones > (juce::uint64)Sf2Const::MaxIndex16 ||
             totalGens + presetGens > (juce::uint64)Sf2Const::MaxIndex16 ||
             bank.samples.size() > (std::size_t)Sf2Const::MaxIndex16)) {
            bank.samples.resize(savedSampleCount);
            for (const auto &k : addedSampleKeys)
                sampleIndexByKey.erase(k);
            break;
        }
        totalZones += presetZones;
        totalGens += presetGens;
        bank.presets.push_back(std::move(preset));
    }

    if (bank.presets.empty()) {
        error = "no samples could be read from the tree";
        return false;
    }
    bank.dataFrames.resize(catalog.entries.size(), 0);
    for (std::size_t i = 0; i < catalog.entries.size(); ++i)
        if (bank.dataFrames[i] == 0)
            bank.dataFrames[i] = catalog.entries[i].info.frames;

    const Sf2SampleStreamer streamer = [&](int dataIndex, juce::OutputStream &out) {
        const auto &entry = catalog.entries[(std::size_t)dataIndex];
        return streamWavAsPcm16(entry.file, entry.info, out, error);
    };
    const ProgressCallback writeProgress = [&](double fraction, const juce::String &stage) {
        if (progress)
            progress(CompileConst::ScanStageEnd + (1.0 - CompileConst::ScanStageEnd) * fraction,
                     stage);
    };

    report(progress, CompileConst::ScanStageEnd, "Writing samples");
    if (!writeSf2Bank(outSoundFont, bank, streamer, cancel, writeProgress, error))
        return false;
    report(progress, 1.0, "Done");
    return true;
}

} // namespace SfzSf2
} // namespace Fanfare
