#pragma once

#include <JuceHeader.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <limits>
#include <map>
#include <string>
#include <vector>

namespace Fanfare {
namespace SfzSf2 {

namespace SfzConst {
constexpr int KeyMin = 0;
constexpr int KeyMax = 127;
constexpr int VelMin = 0;
constexpr int VelMax = 127;
constexpr int DefaultRootKey = 60;
constexpr int SemitonesPerOctave = 12;
constexpr int OctaveNumberOffset = 1;
constexpr int MaxIncludeDepth = 8;
constexpr double PanLimit = 100.0;
constexpr juce::int64 Unset = -1;
constexpr juce::int64 EndUnset = std::numeric_limits<juce::int64>::min();
constexpr juce::int64 EndDisabled = -1;
constexpr int CentsPerSemitone = 100;
} // namespace SfzConst

enum class LoopMode { NoLoop, OneShot, Continuous, Sustain };

struct Region {
    juce::File sampleFile;
    int loKey = SfzConst::KeyMin, hiKey = SfzConst::KeyMax;
    int rootKey = SfzConst::DefaultRootKey;
    int loVel = SfzConst::VelMin, hiVel = SfzConst::VelMax;
    LoopMode loopMode = LoopMode::NoLoop;
    juce::int64 loopStart = SfzConst::Unset; // frames
    juce::int64 loopEnd = SfzConst::Unset;   // frames, inclusive last frame of the loop
    juce::int64 offset = 0;                  // frames
    juce::int64 endFrame = SfzConst::EndUnset; // frames, inclusive last frame played
    double pan = 0.0;                        // -100..100
    int tuneCents = 0;                       // tune + transpose * 100
    double volumeDb = 0.0;
    double attackSec = -1.0;
    double releaseSec = -1.0;
};

struct PresetSource {
    juce::String name;
    std::vector<Region> regions;
};

namespace SfzDetail {

struct OpcodeState {
    juce::String sample;
    juce::String defaultPath;
    int loKey = SfzConst::KeyMin, hiKey = SfzConst::KeyMax;
    int rootKey = SfzConst::DefaultRootKey;
    int loVel = SfzConst::VelMin, hiVel = SfzConst::VelMax;
    LoopMode loopMode = LoopMode::NoLoop;
    juce::int64 loopStart = SfzConst::Unset, loopEnd = SfzConst::Unset;
    juce::int64 offset = 0, endFrame = SfzConst::EndUnset;
    double pan = 0.0;
    int tune = 0, transpose = 0;
    double volume = 0.0;
    double attack = -1.0, release = -1.0;
    juce::String trigger;
    int seqPosition = 1;
    double loRand = 0.0;
    std::map<int, int> loCc;
};

using Defines = std::map<juce::String, juce::String>;

inline int parseNoteOrInt(const juce::String &value) {
    const auto v = value.trim();
    if (v.isEmpty())
        return 0;
    const auto first = v[0];
    if (!((first >= 'a' && first <= 'g') || (first >= 'A' && first <= 'G')))
        return v.getIntValue();

    static const int semitoneOfLetter[7] = {9, 11, 0, 2, 4, 5, 7}; // a b c d e f g
    int semitone = semitoneOfLetter[juce::CharacterFunctions::toLowerCase(first) - 'a'];
    int pos = 1;
    if (v.length() > pos && (v[pos] == '#' || v[pos] == 'b' || v[pos] == 'B')) {
        semitone += v[pos] == '#' ? 1 : -1;
        ++pos;
    }
    const int octave = v.substring(pos).getIntValue();
    return (octave + SfzConst::OctaveNumberOffset) * SfzConst::SemitonesPerOctave + semitone;
}

inline LoopMode parseLoopMode(const juce::String &value) {
    const auto v = value.trim().toLowerCase();
    if (v == "loop_continuous")
        return LoopMode::Continuous;
    if (v == "loop_sustain")
        return LoopMode::Sustain;
    if (v == "one_shot")
        return LoopMode::OneShot;
    return LoopMode::NoLoop;
}

inline void applyOpcode(OpcodeState &s, const juce::String &key, const juce::String &value) {
    const auto clampKey = [](int k) { return juce::jlimit(SfzConst::KeyMin, SfzConst::KeyMax, k); };
    if (key == "sample")
        s.sample = value.trim();
    else if (key == "default_path")
        s.defaultPath = value.trim();
    else if (key == "key") {
        s.loKey = s.hiKey = s.rootKey = clampKey(parseNoteOrInt(value));
    } else if (key == "lokey")
        s.loKey = clampKey(parseNoteOrInt(value));
    else if (key == "hikey")
        s.hiKey = clampKey(parseNoteOrInt(value));
    else if (key == "pitch_keycenter")
        s.rootKey = clampKey(parseNoteOrInt(value));
    else if (key == "lovel")
        s.loVel = juce::jlimit(SfzConst::VelMin, SfzConst::VelMax, value.getIntValue());
    else if (key == "hivel")
        s.hiVel = juce::jlimit(SfzConst::VelMin, SfzConst::VelMax, value.getIntValue());
    else if (key == "loop_mode" || key == "loopmode")
        s.loopMode = parseLoopMode(value);
    else if (key == "loop_start" || key == "loopstart")
        s.loopStart = value.getLargeIntValue();
    else if (key == "loop_end" || key == "loopend")
        s.loopEnd = value.getLargeIntValue();
    else if (key == "offset")
        s.offset = juce::jmax<juce::int64>(0, value.getLargeIntValue());
    else if (key == "end")
        s.endFrame = value.getLargeIntValue();
    else if (key == "pan")
        s.pan = juce::jlimit(-SfzConst::PanLimit, SfzConst::PanLimit, value.getDoubleValue());
    else if (key == "tune")
        s.tune = (int)std::lround(value.getDoubleValue());
    else if (key == "transpose")
        s.transpose = value.getIntValue();
    else if (key == "volume")
        s.volume = value.getDoubleValue();
    else if (key == "ampeg_attack")
        s.attack = juce::jmax(0.0, value.getDoubleValue());
    else if (key == "ampeg_release")
        s.release = juce::jmax(0.0, value.getDoubleValue());
    else if (key == "trigger")
        s.trigger = value.trim().toLowerCase();
    else if (key == "seq_position")
        s.seqPosition = value.getIntValue();
    else if (key == "lorand")
        s.loRand = value.getDoubleValue();
    else if (key.startsWith("locc")) {
        const int cc = key.substring(4).getIntValue();
        if (cc >= 0)
            s.loCc[cc] = value.getIntValue();
    } else if (key.startsWith("on_locc")) {
        const int cc = key.substring(7).getIntValue();
        if (cc >= 0)
            s.loCc[cc] = value.getIntValue();
    }
}

inline std::string stripComments(const std::string &src) {
    std::string out;
    out.reserve(src.size());
    for (std::size_t i = 0; i < src.size();) {
        if (src.compare(i, 2, "//") == 0) {
            while (i < src.size() && src[i] != '\n')
                ++i;
        } else if (src.compare(i, 2, "/*") == 0) {
            const auto close = src.find("*/", i + 2);
            i = close == std::string::npos ? src.size() : close + 2;
        } else {
            out.push_back(src[i++]);
        }
    }
    return out;
}

inline juce::String substituteDefines(juce::String line, const Defines &defines) {
    if (defines.empty() || !line.contains("$"))
        return line;
    std::vector<const Defines::value_type *> ordered;
    for (const auto &d : defines)
        ordered.push_back(&d);
    std::sort(ordered.begin(), ordered.end(),
              [](auto *a, auto *b) { return a->first.length() > b->first.length(); });
    for (const auto *d : ordered)
        line = line.replace(d->first, d->second);
    return line;
}

inline void expandSource(const juce::File &file, Defines &defines, int depth, juce::String &out) {
    if (depth > SfzConst::MaxIncludeDepth || !file.existsAsFile())
        return;
    const auto text = juce::String::fromUTF8(
        stripComments(file.loadFileAsString().toStdString()).c_str());
    for (const auto &raw : juce::StringArray::fromLines(text)) {
        const auto line = raw.trim();
        if (line.startsWith("#define")) {
            auto rest = line.fromFirstOccurrenceOf("#define", false, false).trim();
            const auto name = rest.upToFirstOccurrenceOf(" ", false, false).trim();
            const auto value = rest.fromFirstOccurrenceOf(" ", false, false).trim();
            if (name.startsWithChar('$'))
                defines[name] = value;
        } else if (line.startsWith("#include")) {
            const auto afterQuote = line.fromFirstOccurrenceOf("\"", false, false);
            const auto path = afterQuote.substring(0, afterQuote.lastIndexOfChar('"'))
                                  .replaceCharacter('\\', '/');
            if (path.isNotEmpty())
                expandSource(file.getParentDirectory().getChildFile(path), defines, depth + 1,
                             out);
        } else {
            out << substituteDefines(raw, defines) << "\n";
        }
    }
}

inline bool isOpcodeChar(char c) {
    return std::isalnum((unsigned char)c) != 0 || c == '_' || c == '$';
}

inline bool startsOpcodeAt(const std::string &s, std::size_t i) {
    std::size_t k = i;
    while (k < s.size() && isOpcodeChar(s[k]))
        ++k;
    return k > i && k < s.size() && s[k] == '=';
}

struct Token {
    bool isHeader = false;
    juce::String name;
    juce::String value;
};

inline std::vector<Token> tokenize(const juce::String &text) {
    const std::string s = text.toStdString();
    std::vector<Token> tokens;
    std::size_t i = 0;
    const auto isSpace = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };

    while (i < s.size()) {
        if (isSpace(s[i])) {
            ++i;
            continue;
        }
        if (s[i] == '<') {
            const auto close = s.find('>', i);
            if (close == std::string::npos)
                break;
            tokens.push_back({true,
                              juce::String::fromUTF8(s.substr(i + 1, close - i - 1).c_str())
                                  .trim()
                                  .toLowerCase(),
                              {}});
            i = close + 1;
            continue;
        }
        if (!startsOpcodeAt(s, i)) {
            while (i < s.size() && !isSpace(s[i]))
                ++i;
            continue;
        }

        std::size_t keyEnd = i;
        while (isOpcodeChar(s[keyEnd]))
            ++keyEnd;
        const auto key = juce::String(s.substr(i, keyEnd - i)).toLowerCase();

        const std::size_t valueStart = keyEnd + 1;
        std::size_t j = valueStart;
        while (j < s.size() && s[j] != '\n' && s[j] != '\r') {
            if (s[j] == ' ' || s[j] == '\t') {
                std::size_t k = j;
                while (k < s.size() && (s[k] == ' ' || s[k] == '\t'))
                    ++k;
                if (k < s.size() && (s[k] == '<' || startsOpcodeAt(s, k)))
                    break;
            }
            ++j;
        }
        tokens.push_back(
            {false, key,
             juce::String::fromUTF8(s.substr(valueStart, j - valueStart).c_str()).trim()});
        i = j;
    }
    return tokens;
}

inline juce::String joinSamplePath(const OpcodeState &r) {
    auto sample = r.sample.replaceCharacter('\\', '/');
    auto dir = r.defaultPath.replaceCharacter('\\', '/');
    if (dir.isEmpty())
        return sample;
    if (!dir.endsWithChar('/'))
        dir << "/";
    return dir + sample;
}

inline bool isPlayableTrigger(const juce::String &trigger) {
    return trigger.isEmpty() || trigger == "attack" || trigger == "first" || trigger == "legato";
}

inline bool hasRequiredCcGate(const std::map<int, int> &loCc) {
    for (const auto &entry : loCc) {
        if (entry.second > 0)
            return true;
    }
    return false;
}

inline bool buildRegion(const OpcodeState &r, const juce::File &sfzDir, Region &out) {
    if (r.sample.isEmpty() || r.sample.startsWithChar('*') || !isPlayableTrigger(r.trigger) ||
        r.endFrame == SfzConst::EndDisabled || r.seqPosition > 1 || r.loRand > 0.0 ||
        hasRequiredCcGate(r.loCc))
        return false;
    if (r.loKey > r.hiKey || r.loVel > r.hiVel)
        return false;

    out.sampleFile = sfzDir.getChildFile(joinSamplePath(r));
    out.loKey = r.loKey;
    out.hiKey = r.hiKey;
    out.rootKey = r.rootKey;
    out.loVel = r.loVel;
    out.hiVel = r.hiVel;
    out.loopMode = r.loopMode;
    out.loopStart = r.loopStart;
    out.loopEnd = r.loopEnd;
    out.offset = r.offset;
    out.endFrame = r.endFrame;
    out.pan = r.pan;
    out.tuneCents = r.tune + r.transpose * SfzConst::CentsPerSemitone;
    out.volumeDb = r.volume;
    out.attackSec = r.attack;
    out.releaseSec = r.release;
    return true;
}

} // namespace SfzDetail

inline std::vector<Region> parseSfzFile(const juce::File &sfzFile) {
    using namespace SfzDetail;
    enum class Scope { None, Control, Global, Master, Group, Region, Ignored };

    std::vector<Region> regions;
    juce::String source;
    Defines defines;
    expandSource(sfzFile, defines, 0, source);

    const auto sfzDir = sfzFile.getParentDirectory();
    OpcodeState base, global, master, group, region;
    Scope scope = Scope::None;

    const auto flushRegion = [&] {
        if (scope != Scope::Region)
            return;
        Region built;
        if (buildRegion(region, sfzDir, built))
            regions.push_back(std::move(built));
    };

    for (const auto &token : tokenize(source)) {
        if (token.isHeader) {
            flushRegion();
            if (token.name == "control")
                scope = Scope::Control;
            else if (token.name == "global") {
                scope = Scope::Global;
                global = base;
                master = global;
                group = master;
            } else if (token.name == "master") {
                scope = Scope::Master;
                master = global;
                group = master;
            } else if (token.name == "group") {
                scope = Scope::Group;
                group = master;
            } else if (token.name == "region") {
                scope = Scope::Region;
                region = group;
            } else
                scope = Scope::Ignored;
            continue;
        }
        switch (scope) {
        case Scope::Control:
            applyOpcode(base, token.name, token.value);
            applyOpcode(global, token.name, token.value);
            applyOpcode(master, token.name, token.value);
            applyOpcode(group, token.name, token.value);
            break;
        case Scope::Global:
            applyOpcode(global, token.name, token.value);
            applyOpcode(master, token.name, token.value);
            applyOpcode(group, token.name, token.value);
            break;
        case Scope::Master:
            applyOpcode(master, token.name, token.value);
            applyOpcode(group, token.name, token.value);
            break;
        case Scope::Group:
            applyOpcode(group, token.name, token.value);
            break;
        case Scope::Region:
            applyOpcode(region, token.name, token.value);
            break;
        default:
            break;
        }
    }
    flushRegion();
    return regions;
}

inline bool isIgnoredSfzPath(const juce::File &f) {
    return f.getFileName().startsWith("._") ||
           f.getFullPathName().containsIgnoreCase("__MACOSX");
}

// One preset per .sfz file, largest first so preset 0 is the primary instrument.
inline bool parseSfzTree(const juce::File &treeDir, std::vector<PresetSource> &out,
                         juce::String &error) {
    if (!treeDir.isDirectory()) {
        error = "sample tree folder not found: " + treeDir.getFullPathName();
        return false;
    }
    auto sfzFiles = treeDir.findChildFiles(juce::File::findFiles, true, "*.sfz");
    sfzFiles.sort();
    if (sfzFiles.isEmpty()) {
        error = "no .sfz files in the sample tree";
        return false;
    }
    for (const auto &f : sfzFiles) {
        if (isIgnoredSfzPath(f))
            continue;
        auto regions = parseSfzFile(f);
        if (regions.empty())
            continue;
        std::stable_sort(regions.begin(), regions.end(), [](const Region &a, const Region &b) {
            if (a.loKey != b.loKey)
                return a.loKey < b.loKey;
            if (a.rootKey != b.rootKey)
                return a.rootKey < b.rootKey;
            return a.loVel < b.loVel;
        });
        out.push_back({f.getFileNameWithoutExtension(), std::move(regions)});
    }
    if (out.empty()) {
        error = "no playable regions in the sample tree";
        return false;
    }
    std::stable_sort(out.begin(), out.end(), [](const PresetSource &a, const PresetSource &b) {
        return a.regions.size() > b.regions.size();
    });
    return true;
}

} // namespace SfzSf2
} // namespace Fanfare
