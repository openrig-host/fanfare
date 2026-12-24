#pragma once

#include <JuceHeader.h>
#include "AppSettings.h"
#include "FanfareConstants.h"
#include <unordered_map>
#include <vector>

namespace Fanfare {

struct LanguageInfo {
    const char* code;
    const char* nativeName;
    bool isCjk;
};

/**
    Message-thread localization service for Fanfare.
    - Loads UTF-8 JSON catalogs from `<appDir>/i18n/<lang>.json` (seeded from
      BundledAssetsData.h; users can edit or drop overrides there live).
    - Lookup by stable ID (`trId`) or English source (`tr`), silently falling
      back to English if missing or empty.
    - Never allocate or call from the audio thread.
*/
class I18n : public juce::ChangeBroadcaster {
public:
    static I18n& getInstance() {
        static I18n instance;
        return instance;
    }

    static const std::vector<LanguageInfo>& supportedLanguages() {
        static const std::vector<LanguageInfo> langs = {
            { "en", "English",           false },
            { "bn", "\xE0\xA6\xAC\xE0\xA6\xBE\xE0\xA6\x82\xE0\xA6\xB2\xE0\xA6\xBE", true },
            { "de", "Deutsch",           false },
            { "el", "\xCE\x95\xCE\xBB\xCE\xBB\xCE\xB7\xCE\xBD\xCE\xB9\xCE\xBA\xCE\xAC", false },
            { "es", "Espa\xC3\xB1ol",    false },
            { "fr", "Fran\xC3\xA7" "ais", false },
            { "hi", "\xE0\xA4\xB9\xE0\xA4\xBF\xE0\xA4\xA8\xE0\xA5\x8D\xE0\xA4\xA6\xE0\xA5\x80", true },
            { "hu", "Magyar",            false },
            { "id", "Bahasa Indonesia",  false },
            { "it", "Italiano",          false },
            { "ja", "\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E", true },
            { "ko", "\xED\x95\x9C\xEA\xB5\xAD\xEC\x96\xB4", true },
            { "ms", "Bahasa Melayu",     false },
            { "nl", "Nederlands",        false },
            { "pa", "\xE0\xA8\xAA\xE0\xA9\xB0\xE0\xA8\x9C\xE0\xA8\xBE\xE0\xA8\xAC\xE0\xA9\x80", true },
            { "pl", "Polski",            false },
            { "pt", "Portugu\xC3\xAAs",  false },
            { "ru", "\xD0\xA0\xD1\x83\xD1\x81\xD1\x81\xD0\xBA\xD0\xB8\xD0\xB9", true },
            { "th", "\xE0\xB9\x84\xE0\xB8\x97\xE0\xB8\xA2", true },
            { "tl", "Filipino",          false },
            { "tr", "T\xC3\xBCrk\xC3\xA7" "e", false },
            { "uk", "\xD0\xA3\xD0\xBA\xD1\x80\xD0\xB0\xD1\x97\xD0\xBD\xD1\x81\xD1\x8C\xD0\xBA\xD0\xB0", true },
            { "vi", "Ti\xE1\xBA\xBFng Vi\xE1\xBB\x87t", false },
            { "zh", "\xE7\xAE\x80\xE4\xBD\x93\xE4\xB8\xAD\xE6\x96\x87", true },
        };
        return langs;
    }

    static bool isSupportedCode(const juce::String& code) {
        const auto c = code.trim().toLowerCase();
        for (const auto& l : supportedLanguages())
            if (c == l.code)
                return true;
        return false;
    }

    static juce::String parseCliLangOverride(const juce::String& commandLine) {
        auto tokens = juce::StringArray::fromTokens(commandLine, true);
        for (int i = 0; i < tokens.size(); ++i) {
            auto t = tokens[i].unquoted();
            if (t.startsWithIgnoreCase("--lang="))
                return t.fromFirstOccurrenceOf("=", false, false).trim().toLowerCase();
            if (t.equalsIgnoreCase("--lang") && i + 1 < tokens.size())
                return tokens[i + 1].unquoted().trim().toLowerCase();
        }
        return {};
    }

    void initialise(const juce::String& commandLine = {}) {
        const auto cli = parseCliLangOverride(commandLine);
        if (cli.isNotEmpty() && isSupportedCode(cli)) {
            setLanguage(cli, false);
            return;
        }

        const auto saved = AppSettings::getInstance().getString("uiLanguage", {}).trim().toLowerCase();
        if (saved.isNotEmpty() && isSupportedCode(saved)) {
            setLanguage(saved, false);
            return;
        }

        // First-launch OS locale detection
        auto sysLang = juce::SystemStats::getUserLanguage().trim().toLowerCase();
        if (sysLang.containsChar('-'))
            sysLang = sysLang.upToFirstOccurrenceOf("-", false, false);
        if (sysLang.containsChar('_'))
            sysLang = sysLang.upToFirstOccurrenceOf("_", false, false);

        if (sysLang == "fil")
            sysLang = "tl";
        if (isSupportedCode(sysLang))
            setLanguage(sysLang, false);
        else
            setLanguage("en", false);
    }

    bool setLanguage(const juce::String& code, bool persist = true) {
        const auto norm = code.trim().toLowerCase();
        const auto target = isSupportedCode(norm) ? norm : juce::String("en");

        // Snapshot previous translations -> English source so live UI refreshes
        // can recover true English keys even when the app started in a non-English locale.
        prevTranslatedToEn.clear();
        for (const auto& kv : byEn) {
            const auto trLow = kv.second.trim().toLowerCase().toStdString();
            if (!trLow.empty() && prevTranslatedToEn.find(trLow) == prevTranslatedToEn.end())
                prevTranslatedToEn[trLow] = juce::String::fromUTF8(kv.first.c_str());
        }

        byId.clear();
        byEn.clear();
        byEnLower.clear();
        activeLang = target;
        cjkActive = false;

        for (const auto& l : supportedLanguages()) {
            if (target == l.code) {
                cjkActive = l.isCjk;
                break;
            }
        }

        bool loaded = true;
        if (target != "en") {
            loaded = loadCatalogForLanguage(target);
            if (!loaded) {
                activeLang = "en";
                cjkActive = false;
            }
        }

        if (persist)
            AppSettings::getInstance().setString("uiLanguage", activeLang);

        if (activeLang == "en")
            juce::LocalisedStrings::setCurrentMappings(nullptr);

        sendChangeMessage();
        return loaded;
    }

    bool loadCatalogFromJsonText(const juce::String& jsonText) {
        auto parsed = juce::JSON::parse(jsonText);
        if (!parsed.isObject())
            return false;
        auto* root = parsed.getDynamicObject();
        if (!root)
            return false;

        byId.clear();
        byEn.clear();
        byEnLower.clear();

        if (auto* idObj = root->getProperty("byId").getDynamicObject()) {
            for (const auto& prop : idObj->getProperties()) {
                const auto val = unescapeCatalogText(prop.value.toString());
                if (val.isNotEmpty())
                    byId[prop.name.toString().toStdString()] = val;
            }
        }
        if (auto* enObj = root->getProperty("byEn").getDynamicObject()) {
            for (const auto& prop : enObj->getProperties()) {
                const auto val = unescapeCatalogText(prop.value.toString());
                if (val.isNotEmpty()) {
                    const auto key = prop.name.toString();
                    byEn[key.toStdString()] = val;
                    const auto low = key.trim().toLowerCase().toStdString();
                    if (byEnLower.find(low) == byEnLower.end())
                        byEnLower[low] = val;
                }
            }
        }
        applyJuceLocalisedStrings();
        return !byId.empty() || !byEn.empty();
    }

    juce::String resolveToEnglish(const juce::String& text) const {
        const auto low = text.trim().toLowerCase().toStdString();
        auto it = prevTranslatedToEn.find(low);
        if (it != prevTranslatedToEn.end())
            return it->second;
        return text;
    }

    juce::String getLanguage() const { return activeLang; }
    juce::String getIsoBadge() const { return activeLang.toUpperCase(); }
    bool isCjkActive() const { return cjkActive; }
    size_t getLoadedIdCount() const { return byId.size(); }

    juce::String getPreferredCjkFontName() const {
#if JUCE_MAC
        if (activeLang == "ja") return "Hiragino Sans";
        if (activeLang == "ko") return "Apple SD Gothic Neo";
        if (activeLang == "zh") return "PingFang SC";
        if (activeLang == "th") return "Thonburi";
        if (activeLang == "hi") return "Devanagari Sangam MN";
        if (activeLang == "pa") return "Kohinoor Gurmukhi";
        if (activeLang == "bn") return "Kohinoor Bangla";
#elif JUCE_WINDOWS
        if (activeLang == "ja") return "Yu Gothic UI";
        if (activeLang == "ko") return "Malgun Gothic";
        if (activeLang == "zh") return "Microsoft YaHei UI";
        if (activeLang == "th") return "Leelawadee UI";
        if (activeLang == "hi" || activeLang == "pa" || activeLang == "bn") return "Nirmala UI";
#else
        if (activeLang == "ja") return "Noto Sans CJK JP";
        if (activeLang == "ko") return "Noto Sans CJK KR";
        if (activeLang == "zh") return "Noto Sans CJK SC";
        if (activeLang == "th") return "Noto Sans Thai";
        if (activeLang == "hi") return "Noto Sans Devanagari";
        if (activeLang == "pa") return "Noto Sans Gurmukhi";
        if (activeLang == "bn") return "Noto Sans Bengali";
#endif
        return {};
    }

    juce::String tr(const char* enUtf8) const {
        if (!enUtf8 || !*enUtf8)
            return {};
        const auto en = juce::String::fromUTF8(enUtf8);
        return tr(en);
    }

    juce::String tr(const juce::String& en) const {
        if (en.isEmpty() || activeLang == "en" || byEn.empty())
            return en;
        auto it = byEn.find(en.toStdString());
        if (it != byEn.end() && it->second.isNotEmpty())
            return it->second;
        auto lit = byEnLower.find(en.trim().toLowerCase().toStdString());
        if (lit != byEnLower.end() && lit->second.isNotEmpty())
            return lit->second;
        return en;
    }

    static bool hasSavedLanguagePreference() {
        return AppSettings::getInstance().getString("uiLanguage", {}).trim().isNotEmpty();
    }

    juce::String trId(const char* id, const char* enFallbackUtf8) const {
        if (activeLang == "en")
            return enFallbackUtf8 ? juce::String::fromUTF8(enFallbackUtf8) : juce::String();
        if (id && *id && !byId.empty()) {
            auto it = byId.find(id);
            if (it != byId.end() && it->second.isNotEmpty())
                return it->second;
        }
        return tr(enFallbackUtf8);
    }

    // Exact byId lookup with English fallback. Never consults the byEn map, so
    // web HUD strings served over /api/i18n stay consistent with their own
    // catalog entries instead of picking up unrelated desktop translations of
    // the same English word.
    juce::String trIdExact(const char* id, const char* enFallbackUtf8) const {
        if (activeLang != "en" && id && *id && !byId.empty()) {
            auto it = byId.find(id);
            if (it != byId.end() && it->second.isNotEmpty())
                return it->second;
        }
        return enFallbackUtf8 ? juce::String::fromUTF8(enFallbackUtf8) : juce::String();
    }

    // Optional external override directory for tests or custom installations
    void setSearchDirectoryOverride(const juce::File& dir) {
        searchDirOverride = dir;
    }

private:
    I18n() = default;

    static juce::String unescapeCatalogText(juce::String s) {
        if (s.containsChar('\\')) {
            s = s.replace("\\n", "\n").replace("\\\"", "\"");
        }
        return s;
    }

    void applyJuceLocalisedStrings() const {
        if (activeLang == "en" || byEn.empty()) {
            juce::LocalisedStrings::setCurrentMappings(nullptr);
            return;
        }
        static const char* kJuceKeys[] = {
            "Audio device type:",
            "Output:",
            "Input:",
            "Test",
            "Active MIDI inputs:",
            "MIDI Output:",
            "<< none >>",
            "Sample rate:",
            "Audio buffer size:",
            "Control Panel",
        };
        juce::String fileText = "language: " + activeLang + "\n";
        for (const char* k : kJuceKeys) {
            auto it = byEn.find(k);
            if (it != byEn.end() && it->second.isNotEmpty()) {
                fileText << "\"" << juce::String(k).replace("\"", "\\\"")
                         << "\" = \"" << it->second.replace("\"", "\\\"") << "\"\n";
            }
        }
        juce::LocalisedStrings::setCurrentMappings(new juce::LocalisedStrings(fileText, true));
    }

    bool loadCatalogForLanguage(const juce::String& lang) {
        const juce::String fileName = lang + ".json";
        std::vector<juce::File> candidates;
        if (searchDirOverride.isDirectory())
            candidates.push_back(searchDirOverride.getChildFile(fileName));

        // 1. User AppData override / seeded location
        candidates.push_back(FanfareConstants::getAppDirectory().getChildFile("i18n").getChildFile(fileName));

        // 2. Next to executable (portable / dev builds)
        auto exeDir = juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory();
        candidates.push_back(exeDir.getChildFile("i18n").getChildFile(fileName));
        candidates.push_back(exeDir.getParentDirectory().getChildFile("Resources").getChildFile("i18n").getChildFile(fileName));

        // 3. Current working directory (CI / repo root)
        candidates.push_back(juce::File::getCurrentWorkingDirectory().getChildFile("i18n").getChildFile(fileName));

        for (const auto& f : candidates) {
            if (f.existsAsFile()) {
                juce::MemoryBlock mb;
                if (f.loadFileAsData(mb) && mb.getSize() > 0) {
                    const auto text = juce::String::fromUTF8(static_cast<const char*>(mb.getData()),
                                                             static_cast<int>(mb.getSize()));
                    if (loadCatalogFromJsonText(text))
                        return true;
                }
            }
        }
        return false;
    }

    juce::String activeLang { "en" };
    bool cjkActive = false;
    juce::File searchDirOverride;
    std::unordered_map<std::string, juce::String> byId;
    std::unordered_map<std::string, juce::String> byEn;
    std::unordered_map<std::string, juce::String> byEnLower;
    std::unordered_map<std::string, juce::String> prevTranslatedToEn;
};

inline juce::String TR(const char* enUtf8) {
    return I18n::getInstance().tr(enUtf8);
}

inline juce::String TR(const juce::String& en) {
    return I18n::getInstance().tr(en);
}

inline juce::String TR_ID(const char* id, const char* enUtf8) {
    return I18n::getInstance().trId(id, enUtf8);
}

} // namespace Fanfare

// Short global helpers for UI call sites
using Fanfare::TR;
using Fanfare::TR_ID;
