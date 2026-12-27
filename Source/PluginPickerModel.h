#pragma once

#include <JuceHeader.h>
#include "FanfareConstants.h"
#include <algorithm>
#include <map>
#include <unordered_map>
#include <vector>

namespace Fanfare {
namespace PluginPickerModel {

struct Vst3ModuleMeta {
    juce::String vendor;
    bool isInstrument = false;
    bool hasTypeMetadata = false;
};

struct FormatVariant {
    juce::String formatTag; // "CLAP", "VST3", "AU", "LV2", "VST2"
    int pluginIndex = -1;
};

struct ExternalPluginInput {
    int pluginIndex = -1;
    juce::String name;
    juce::String path;
    juce::String manufacturer;
    bool enabled = true;
    bool isInstrument = false;
    bool hasTypeMetadata = false;
    bool favorite = false;
    juce::int64 lastUsedMs = 0;
};

struct DeduplicatedPluginGroup {
    juce::String displayName;
    juce::String normalizedKey;
    juce::String manufacturer;
    bool isInstrument = false;
    bool hasTypeMetadata = false;
    bool favorite = false;
    juce::int64 lastUsedMs = 0;
    std::vector<FormatVariant> variants; // ordered by preference: CLAP > VST3 > AU > LV2 > VST2

    int primaryPluginIndex() const noexcept {
        return variants.empty() ? -1 : variants[0].pluginIndex;
    }

    std::vector<int> allPluginIndices() const {
        std::vector<int> out;
        out.reserve(variants.size());
        for (const auto& v : variants)
            out.push_back(v.pluginIndex);
        return out;
    }
};

struct BuiltinSpec {
    int id = 0;
    const char* shortName = "";
    const char* title = "";
    const char* subtitle = "";
    bool isInstrument = true;
    juce::uint32 accentArgb = 0xffe08a2eff;
};

inline const std::vector<BuiltinSpec>& getBuiltinCatalog() {
    static const std::vector<BuiltinSpec> kCatalog = {
        {-10, "Sounds",     "Sounds",                  "Curated presets across all 6 engines",          true,  0xffe08a2eu},
        {-11, "Grand 73",   "Grand 73",                "Concert Grand Piano in Fanfare Studio C",       true,  0xffd49b4bu},
        {-6,  "Doo-B",      "Doo-B Organ",             "91-Tonewheel B3 + Dual Leslie",                 true,  0xffc96b3bu},
        {-7,  "HotelBar",   "HotelBar Electric Piano", "Room 73 Rhodes & Room 200A Wurli",              true,  0xff4ea3c8u},
        {-4,  "Hairspray",  "Hairspray Polysynth",     "16-Voice Analog + Wavetable",                   true,  0xffb36be6u},
        {-5,  "Poloshirt",  "Poloshirt FM",            "16-Voice DX7 / DX21 / TX81Z",                   true,  0xff4cb888u},
        {-9,  "Quadra",     "Quadra",                  "4-Part SF2/SFZ Workstation + FX",               true,  0xffe06e53u},
        {-8,  "Pedalboard", "Pedalboard FX Chain",     "12-Slot NAM / Stompbox Deck",                   false, 0xffd9534fu},
    };
    return kCatalog;
}

inline const BuiltinSpec* findBuiltinById(int id) {
    for (const auto& b : getBuiltinCatalog()) {
        if (b.id == id)
            return &b;
    }
    return nullptr;
}

inline bool isGenericManufacturer(const juce::String& mfg) {
    const juce::String t = mfg.trim();
    return t.isEmpty() ||
           t.equalsIgnoreCase("Other") ||
           t.equalsIgnoreCase("Unknown") ||
           t.equalsIgnoreCase("AudioUnit") ||
           t.equalsIgnoreCase("LV2") ||
           t.equalsIgnoreCase("VST3") ||
           t.equalsIgnoreCase("VST2");
}

inline juce::String cleanVendorName(const juce::String& raw) {
    juce::String s = raw.trim();
    if (s.isEmpty())
        return {};

    // Normalize common corporate legal suffixes so "Native Instruments GmbH"
    // and "Native Instruments" unify cleanly in the manufacturer filter.
    static const char* const kLegalSuffixes[] = {
        ", Inc.", " Inc.", ", Inc", " Inc",
        ", LLC", " LLC", ", L.L.C.", " L.L.C.",
        ", Ltd.", " Ltd.", ", Ltd", " Ltd",
        ", GmbH", " GmbH", " GmbH & Co. KG",
        " Production srl", " Production S.r.l.", " S.r.l.", " s.r.l.", " srl",
        ", Corp.", " Corp.", ", Corporation", " Corporation",
        ", Co., Ltd.", " Co., Ltd.", " Co.,Ltd.",
        " S.A.S.", " S.A.", " AB", " BV", " B.V."
    };

    bool changed = true;
    while (changed) {
        changed = false;
        for (const char* sfx : kLegalSuffixes) {
            const juce::String suffix(sfx);
            if (s.length() > suffix.length() + 2 && s.endsWithIgnoreCase(suffix)) {
                s = s.dropLastCharacters(suffix.length()).trim();
                if (s.endsWithChar(','))
                    s = s.dropLastCharacters(1).trim();
                changed = true;
            }
        }
    }

    // Well-known vendor casing/naming canonicalization
    if (s.equalsIgnoreCase("Roland Corporation") || s.equalsIgnoreCase("Roland Cloud"))
        return "Roland";

    return s;
}

inline juce::String normalizePluginBaseName(const juce::String& rawName) {
    juce::String s = rawName.trim();
    static const char* const kFormatSuffixes[] = {
        "(VST3 64bit)", "(VST3 32bit)", "(VST3)",
        "(VST2 64bit)", "(VST2 32bit)", "(VST2)", "(VST)",
        "(CLAP)", "(LV2)", "(AU)",
        "(64bit)", "(64-bit)", "(32bit)", "(32-bit)"
    };
    bool stripped = true;
    while (stripped) {
        stripped = false;
        for (const char* sfx : kFormatSuffixes) {
            const juce::String suffix(sfx);
            if (s.endsWithIgnoreCase(suffix)) {
                s = s.dropLastCharacters(suffix.length()).trim();
                stripped = true;
            }
        }
    }
    return s.isNotEmpty() ? s : rawName.trim();
}

inline juce::String pluginFormatTagClean(const juce::String& path) {
    juce::String tag = FanfareConstants::pluginFormatTag(path)
                           .removeCharacters("()")
                           .trim();
    return tag.isNotEmpty() ? tag : juce::String("VST3");
}

inline int pluginFormatPriority(const juce::String& formatTag) {
    if (formatTag.equalsIgnoreCase("CLAP")) return 5;
    if (formatTag.equalsIgnoreCase("VST3")) return 4;
    if (formatTag.equalsIgnoreCase("AU"))   return 3;
    if (formatTag.equalsIgnoreCase("LV2"))  return 2;
    if (formatTag.equalsIgnoreCase("VST2")) return 1;
    return 0;
}

inline bool isGenericPluginFolderName(const juce::String& folder) {
    const juce::String f = folder.trim();
    if (f.isEmpty())
        return true;
    static const char* const kGenericFolders[] = {
        "VST3", "VST2", "VST", "CLAP", "LV2", "AU",
        "Plug-Ins", "Plugins", "Common Files", "Audio",
        "VstPlugins", "VSTPlugins", "Steinberg",
        "Program Files", "Program Files (x86)",
        "x64", "x86", "64bit", "64-bit", "32bit",
        "Contents", "x86_64-win", "MacOS", "x86_64-linux", "arm64-win"
    };
    for (const char* g : kGenericFolders) {
        if (f.equalsIgnoreCase(g))
            return true;
    }
    return false;
}

inline juce::String inferManufacturerFromPathSmart(const juce::String& path) {
    if (FanfareConstants::isAudioUnitIdentifier(path))
        return "AudioUnit";
    if (FanfareConstants::isLv2Identifier(path))
        return "LV2";

    const juce::String filePath = FanfareConstants::pluginFileFromIdentifier(path);
    const juce::File f(filePath);
    const juce::String selfStem = normalizePluginBaseName(f.getFileNameWithoutExtension());

    juce::File dir = f.getParentDirectory();
    for (int depth = 0; depth < 3 && dir.exists() && dir != dir.getParentDirectory(); ++depth) {
        const juce::String dirName = dir.getFileName().trim();
        if (isGenericPluginFolderName(dirName))
            break;
        // Skip per-plugin wrapper folders like ".../Roland/ZENOLOGY/ZENOLOGY.vst3"
        // and walk up one level to find the real vendor folder ("Roland").
        if (depth == 0 && selfStem.isNotEmpty() && dirName.equalsIgnoreCase(selfStem)) {
            dir = dir.getParentDirectory();
            continue;
        }
        const juce::String cleaned = cleanVendorName(dirName);
        if (!isGenericManufacturer(cleaned))
            return cleaned;
        break;
    }
    return "Other";
}

// Strips trailing commas before '}' or ']' outside of quoted JSON strings so
// Steinberg VST3 SDK moduleinfo.json files parse cleanly with juce::JSON::parse.
inline juce::String stripJsonTrailingCommas(const juce::String& raw) {
    juce::String out;
    out.preallocateBytes((size_t)raw.getNumBytesAsUTF8() + 16);

    const auto* ptr = raw.toRawUTF8();
    const size_t len = raw.getNumBytesAsUTF8();
    bool inString = false;
    bool escaped = false;

    for (size_t i = 0; i < len; ++i) {
        const char c = ptr[i];
        if (inString) {
            out += juce::String::charToString((juce::juce_wchar)(unsigned char)c);
            if (escaped) {
                escaped = false;
            } else if (c == '\\') {
                escaped = true;
            } else if (c == '"') {
                inString = false;
            }
            continue;
        }
        if (c == '"') {
            inString = true;
            out += '"';
            continue;
        }
        if (c == ',') {
            // Look ahead past whitespace for '}' or ']'
            size_t j = i + 1;
            while (j < len && (ptr[j] == ' ' || ptr[j] == '\t' || ptr[j] == '\r' || ptr[j] == '\n'))
                ++j;
            if (j < len && (ptr[j] == '}' || ptr[j] == ']'))
                continue; // skip trailing comma
        }
        out += juce::String::charToString((juce::juce_wchar)(unsigned char)c);
    }
    return out;
}

inline void classifySubCategoryToken(const juce::String& token,
                                     bool& sawInstrument,
                                     bool& sawFx) {
    const juce::String t = token.trim().toLowerCase();
    if (t.isEmpty())
        return;
    if (t == "instrument" || t.contains("instrument") ||
        t == "synth" || t == "sampler" || t == "piano" ||
        t == "organ" || t == "drum" || t == "generator") {
        sawInstrument = true;
    } else if (t == "fx" || t.startsWith("fx") ||
               t == "dynamics" || t == "eq" || t == "reverb" ||
               t == "delay" || t == "filter" || t == "modulation" ||
               t == "distortion" || t == "mastering" || t == "analyzer" ||
               t == "restoration" || t == "spatial" || t == "pitch shift" ||
               t == "tools" || t == "network") {
        sawFx = true;
    }
}

inline bool parseVst3ModuleInfoJson(const juce::String& rawJson, Vst3ModuleMeta& out) {
    out = {};
    if (rawJson.trim().isEmpty())
        return false;

    const juce::var parsed = juce::JSON::parse(stripJsonTrailingCommas(rawJson));
    auto* root = parsed.getDynamicObject();
    if (root == nullptr)
        return false;

    if (auto* factoryObj = root->getProperty("Factory Info").getDynamicObject()) {
        const juce::String v = cleanVendorName(factoryObj->getProperty("Vendor").toString());
        if (!isGenericManufacturer(v))
            out.vendor = v;
    }

    bool sawInstrument = false;
    bool sawFx = false;
    if (auto* classes = root->getProperty("Classes").getArray()) {
        for (const auto& clsVar : *classes) {
            auto* clsObj = clsVar.getDynamicObject();
            if (clsObj == nullptr)
                continue;

            if (out.vendor.isEmpty()) {
                const juce::String v = cleanVendorName(clsObj->getProperty("Vendor").toString());
                if (!isGenericManufacturer(v))
                    out.vendor = v;
            }

            const juce::String cat = clsObj->getProperty("Category").toString().trim();
            if (cat.isNotEmpty() && !cat.equalsIgnoreCase("Audio Module Class"))
                continue;

            const juce::var subCats = clsObj->getProperty("Sub Categories");
            if (auto* arr = subCats.getArray()) {
                for (const auto& item : *arr) {
                    juce::StringArray parts;
                    parts.addTokens(item.toString(), "|,/", "");
                    for (const auto& tok : parts)
                        classifySubCategoryToken(tok, sawInstrument, sawFx);
                }
            } else if (subCats.isString()) {
                juce::StringArray parts;
                parts.addTokens(subCats.toString(), "|,/", "");
                for (const auto& tok : parts)
                    classifySubCategoryToken(tok, sawInstrument, sawFx);
            }
        }
    }

    if (sawInstrument || sawFx) {
        out.hasTypeMetadata = true;
        out.isInstrument = sawInstrument;
    }
    return out.vendor.isNotEmpty() || out.hasTypeMetadata;
}

inline bool readVst3ModuleInfo(const juce::File& vst3Path, Vst3ModuleMeta& out) {
    out = {};
    if (!vst3Path.exists())
        return false;

    juce::File bundleDir = vst3Path;
    if (!bundleDir.isDirectory()) {
        // Unwrap inner paths like Foo.vst3/Contents/x86_64-win/Foo.vst3
        juce::File cursor = vst3Path.getParentDirectory();
        for (int depth = 0; depth < 4 && cursor.exists() && cursor != cursor.getParentDirectory(); ++depth) {
            if (cursor.getFileName().endsWithIgnoreCase(".vst3") && cursor.isDirectory()) {
                bundleDir = cursor;
                break;
            }
            cursor = cursor.getParentDirectory();
        }
    }

    if (!bundleDir.isDirectory())
        return false;

    const juce::File moduleInfo = bundleDir.getChildFile("Contents")
                                      .getChildFile("Resources")
                                      .getChildFile("moduleinfo.json");
    if (!moduleInfo.existsAsFile() || moduleInfo.getSize() > 512 * 1024)
        return false;

    return parseVst3ModuleInfoJson(moduleInfo.loadFileAsString(), out);
}

// Fuzzy & word-initials matcher. Returns 0 for no match, higher score for better match.
// Examples: "k8" -> "Kontakt 8", "p5" -> "Prophet-5 V", "g73" -> "Grand 73".
inline int fuzzyMatchScore(const juce::String& queryRaw,
                           const juce::String& name,
                           const juce::String& secondary = {}) {
    const juce::String q = queryRaw.trim().toLowerCase();
    if (q.isEmpty())
        return 100;

    const juce::String nameLower = name.toLowerCase();
    const juce::String secLower = secondary.toLowerCase();

    if (nameLower == q)
        return 1000;
    if (nameLower.startsWith(q))
        return 880;

    // Word-start prefix match inside name (e.g. "piano" -> "Grand Piano", "8" -> "Kontakt 8")
    {
        const int idx = nameLower.indexOf(q);
        if (idx > 0) {
            const juce::juce_wchar prev = nameLower[idx - 1];
            const bool wordBoundary = (prev == ' ' || prev == '-' || prev == '_' || prev == '/' || prev == '.');
            return wordBoundary ? 760 : 660;
        }
    }

    // Multi-word query: every space-separated token matches name or secondary
    if (q.containsChar(' ')) {
        juce::StringArray tokens;
        tokens.addTokens(q, " ", "");
        tokens.removeEmptyStrings();
        if (tokens.size() > 1) {
            const juce::String combined = nameLower + " " + secLower;
            bool allHit = true;
            for (const auto& tok : tokens) {
                if (!combined.contains(tok)) {
                    allHit = false;
                    break;
                }
            }
            if (allHit)
                return 620;
        }
    }

    if (secLower.isNotEmpty() && secLower.contains(q))
        return 520;

    // Initials / acronym / tight subsequence match on name (requires >= 2 chars)
    if (q.length() >= 2 && !q.containsChar(' ')) {
        // First pass: prefer matching word boundaries, camelCase transitions, and digits
        // while allowing sequential continuation within the same token ("g73" -> G + 7 + 3).
        int qi = 0;
        int boundaryHits = 0;
        int firstMatch = -1;
        int lastMatch = -1;
        const int nLen = name.length();
        const int qLen = q.length();

        for (int ni = 0; ni < nLen && qi < qLen; ++ni) {
            const juce::juce_wchar nc = nameLower[ni];
            if (nc != q[qi])
                continue;

            const bool isStart = (ni == 0);
            const juce::juce_wchar prevRaw = isStart ? 0 : name[ni - 1];
            const juce::juce_wchar curRaw = name[ni];
            const bool isWordBoundary = isStart ||
                                        prevRaw == ' ' || prevRaw == '-' || prevRaw == '_' ||
                                        prevRaw == '/' || prevRaw == '.' ||
                                        (juce::CharacterFunctions::isUpperCase(curRaw) &&
                                         juce::CharacterFunctions::isLowerCase(prevRaw)) ||
                                        (juce::CharacterFunctions::isDigit(curRaw) &&
                                         !juce::CharacterFunctions::isDigit(prevRaw));
            const bool isContiguous = (lastMatch >= 0 && ni == lastMatch + 1);

            if (isWordBoundary || isContiguous) {
                if (firstMatch < 0) firstMatch = ni;
                lastMatch = ni;
                if (isWordBoundary) ++boundaryHits;
                ++qi;
            }
        }

        if (qi == qLen && boundaryHits >= 1) {
            const int spanPenalty = juce::jmin(80, juce::jmax(0, (lastMatch - firstMatch) - qLen) * 3);
            return 460 + boundaryHits * 20 - spanPenalty;
        }

        // Second pass: plain tight subsequence inside name (only for queries >= 3 chars
        // so short 2-letter queries don't produce noisy matches).
        if (qLen >= 3) {
            qi = 0;
            firstMatch = -1;
            lastMatch = -1;
            for (int ni = 0; ni < nLen && qi < qLen; ++ni) {
                if (nameLower[ni] == q[qi]) {
                    if (firstMatch < 0) firstMatch = ni;
                    lastMatch = ni;
                    ++qi;
                }
            }
            if (qi == qLen && (lastMatch - firstMatch) <= qLen * 3 + 4)
                return 310 - juce::jmin(60, (lastMatch - firstMatch) * 3);
        }
    }

    return 0;
}

// Collapses multi-format duplicates (e.g. Omnisphere VST3 + Omnisphere (VST2))
// into a single group ordered by CLAP > VST3 > AU > LV2 > VST2, cross-pollinating
// manufacturer, instrument/FX classification, favorite state, and recent timestamp.
inline std::vector<DeduplicatedPluginGroup> buildDeduplicatedExternalGroups(
    const std::vector<ExternalPluginInput>& inputs) {
    std::vector<DeduplicatedPluginGroup> groups;
    std::unordered_map<std::string, size_t> keyToGroup;
    groups.reserve(inputs.size());

    for (const auto& in : inputs) {
        if (!in.enabled || in.pluginIndex < 0)
            continue;

        const juce::String baseName = normalizePluginBaseName(in.name);
        const juce::String keyLower = baseName.toLowerCase();
        const std::string keyStd = keyLower.toStdString();

        const juce::String tag = pluginFormatTagClean(in.path);
        const juce::String cleanedMfg = cleanVendorName(in.manufacturer);

        auto it = keyToGroup.find(keyStd);
        if (it == keyToGroup.end()) {
            DeduplicatedPluginGroup g;
            g.displayName = baseName;
            g.normalizedKey = keyLower;
            g.manufacturer = isGenericManufacturer(cleanedMfg) ? juce::String("Other") : cleanedMfg;
            g.isInstrument = in.isInstrument;
            g.hasTypeMetadata = in.hasTypeMetadata;
            g.favorite = in.favorite;
            g.lastUsedMs = in.lastUsedMs;
            g.variants.push_back({tag, in.pluginIndex});
            keyToGroup[keyStd] = groups.size();
            groups.push_back(std::move(g));
        } else {
            auto& g = groups[it->second];
            // Prefer non-generic manufacturer from any sibling format
            if (isGenericManufacturer(g.manufacturer) && !isGenericManufacturer(cleanedMfg))
                g.manufacturer = cleanedMfg;
            // Cross-pollinate Instrument/FX metadata from scanned siblings
            if (in.hasTypeMetadata) {
                if (!g.hasTypeMetadata || in.isInstrument)
                    g.isInstrument = in.isInstrument;
                g.hasTypeMetadata = true;
            }
            g.favorite = g.favorite || in.favorite;
            if (in.lastUsedMs > g.lastUsedMs)
                g.lastUsedMs = in.lastUsedMs;

            bool sameTagExists = false;
            for (const auto& existingVar : g.variants) {
                if (existingVar.formatTag.equalsIgnoreCase(tag)) {
                    sameTagExists = true;
                    break;
                }
            }
            if (!sameTagExists)
                g.variants.push_back({tag, in.pluginIndex});
        }
    }

    for (auto& g : groups) {
        std::sort(g.variants.begin(), g.variants.end(),
                  [](const FormatVariant& a, const FormatVariant& b) {
                      return pluginFormatPriority(a.formatTag) > pluginFormatPriority(b.formatTag);
                  });
    }

    std::sort(groups.begin(), groups.end(),
              [](const DeduplicatedPluginGroup& a, const DeduplicatedPluginGroup& b) {
                  return a.displayName.compareIgnoreCase(b.displayName) < 0;
              });

    return groups;
}

} // namespace PluginPickerModel
} // namespace Fanfare
