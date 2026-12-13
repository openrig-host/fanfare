#include "NowPlayingThumbResolver.h"

#include "FanfareThumbsBinaryData.h"
#include "../../../SoundLibrary/BundledUserPatches.h"

#include <array>
#include <map>

namespace Fanfare::NowPlayingThumbs {
namespace {

namespace Ids {
constexpr const char* kArenaGrand = "arena_grand";
constexpr const char* kChateauGrand = "chateau_grand";
constexpr const char* kYamahaC5 = "yamaha_c5";
constexpr const char* kStageSynths = "stage_synths";
constexpr const char* kBombasticOrchestra = "bombastic_orchestra";
constexpr const char* kLesliedClavinet = "leslied_clavinet";
constexpr const char* kPhasedClavinet = "phased_clavinet";
constexpr const char* kPhasedRhodes = "phased_rhodes";
constexpr const char* kRockB3 = "rock_b3";
constexpr const char* kStageClavinet = "stage_clavinet";
constexpr const char* kFanfarePad = "fanfare_pad";
constexpr const char* kGloriousElGuitar = "glorious_el_guitar";
constexpr const char* kStringOrchestra4Pt = "string_orchestra_4pt";
constexpr const char* kWoodwindSection = "woodwind_section";
constexpr const char* kOktoberfest = "oktoberfest";
constexpr const char* kRevelation = "revelation";
} // namespace Ids

struct AssetEntry {
    const char* id;
    const char* data;
    int size;
};

const std::array<AssetEntry, 16>& assetTable() {
    using namespace FanfareThumbsData;
    static const std::array<AssetEntry, 16> table = {{
        {Ids::kArenaGrand, patch_arena_grand_jpg, patch_arena_grand_jpgSize},
        {Ids::kChateauGrand, patch_chateau_grand_jpg, patch_chateau_grand_jpgSize},
        {Ids::kYamahaC5, patch_yamaha_c5_jpg, patch_yamaha_c5_jpgSize},
        {Ids::kStageSynths, patch_stage_synths_jpg, patch_stage_synths_jpgSize},
        {Ids::kBombasticOrchestra, patch_bombastic_orchestra_jpg, patch_bombastic_orchestra_jpgSize},
        {Ids::kLesliedClavinet, patch_leslied_clavinet_jpg, patch_leslied_clavinet_jpgSize},
        {Ids::kPhasedClavinet, patch_phased_clavinet_jpg, patch_phased_clavinet_jpgSize},
        {Ids::kPhasedRhodes, patch_phased_rhodes_jpg, patch_phased_rhodes_jpgSize},
        {Ids::kRockB3, patch_rock_b3_jpg, patch_rock_b3_jpgSize},
        {Ids::kStageClavinet, patch_stage_clavinet_jpg, patch_stage_clavinet_jpgSize},
        {Ids::kFanfarePad, patch_fanfare_pad_jpg, patch_fanfare_pad_jpgSize},
        {Ids::kGloriousElGuitar, patch_glorious_el_guitar_jpg, patch_glorious_el_guitar_jpgSize},
        {Ids::kStringOrchestra4Pt, patch_string_orchestra_4pt_jpg, patch_string_orchestra_4pt_jpgSize},
        {Ids::kWoodwindSection, patch_woodwind_section_jpg, patch_woodwind_section_jpgSize},
        {Ids::kOktoberfest, patch_oktoberfest_jpg, patch_oktoberfest_jpgSize},
        {Ids::kRevelation, patch_revelation_jpg, patch_revelation_jpgSize},
    }};
    return table;
}

const std::map<juce::String, juce::String>& bundledPatchThumbMap() {
    static const auto map = [] {
        std::map<juce::String, juce::String> m;
        const auto parsed = juce::JSON::parse(juce::String::fromUTF8(Fanfare::kBundledUserPatchesJson));
        if (auto* obj = parsed.getDynamicObject()) {
            if (const auto* arr = obj->getProperty("patches").getArray()) {
                for (const auto& entry : *arr) {
                    const auto name = entry.getProperty("name", {}).toString().trim().toLowerCase();
                    const auto thumb = entry.getProperty("thumbnailId", {}).toString().trim().toLowerCase();
                    if (name.isNotEmpty() && thumb.isNotEmpty())
                        m[name] = thumb;
                }
            }
        }
        return m;
    }();
    return map;
}

struct NameMapping {
    const char* name;
    const char* id;
};

constexpr std::array<NameMapping, 3> kCategoryThumbs = {{
    {"piano_keys", Ids::kArenaGrand},
    {"strings_orchestral", Ids::kBombasticOrchestra},
    {"synth_pads", Ids::kFanfarePad},
}};

struct KeywordRule {
    std::array<const char*, 4> words;
    const char* id;
};

// First match wins, so more specific instruments come before generic ones.
constexpr std::array<KeywordRule, 9> kPresetKeywordRules = {{
    {{"clavinet", "clav", nullptr, nullptr}, Ids::kStageClavinet},
    {{"rhodes", "wurlitzer", "wurli", nullptr}, Ids::kPhasedRhodes},
    {{"organ", "hammond", "b3", "tonewheel"}, Ids::kRockB3},
    {{"chateau", nullptr, nullptr, nullptr}, Ids::kChateauGrand},
    {{"yamaha", "c5", nullptr, nullptr}, Ids::kYamahaC5},
    {{"orchestra", "orchestral", "timpani", "symphonic"}, Ids::kBombasticOrchestra},
    {{"pad", "pads", "atmosphere", nullptr}, Ids::kFanfarePad},
    {{"grand", "piano", nullptr, nullptr}, Ids::kArenaGrand},
    {{"synth", "lead", "poly", nullptr}, Ids::kStageSynths},
}};

} // namespace

juce::StringArray wordTokens(const juce::String& text) {
    juce::StringArray tokens;
    tokens.addTokens(text.toLowerCase().retainCharacters("abcdefghijklmnopqrstuvwxyz0123456789 "), " ", {});
    tokens.removeEmptyStrings();
    return tokens;
}

Blob forThumbnailId(const juce::String& thumbnailId) {
    if (thumbnailId.isEmpty())
        return {};
    for (const auto& entry : assetTable())
        if (thumbnailId.equalsIgnoreCase(entry.id))
            return {reinterpret_cast<const unsigned char*>(entry.data),
                    static_cast<std::size_t>(entry.size)};
    return {};
}

juce::String resolveUserPatchId(const juce::String& thumbnailId,
                                const juce::String& patchName,
                                const juce::String& categoryToken) {
    if (forThumbnailId(thumbnailId).isValid())
        return thumbnailId.toLowerCase();
    const auto lowerName = patchName.trim().toLowerCase();
    const auto& bundled = bundledPatchThumbMap();
    if (const auto it = bundled.find(lowerName); it != bundled.end())
        return it->second;
    if (const auto byKeyword = resolvePresetId(patchName); byKeyword.isNotEmpty())
        return byKeyword;
    for (const auto& m : kCategoryThumbs)
        if (categoryToken.equalsIgnoreCase(m.name))
            return m.id;
    return {};
}

juce::String resolvePresetId(const juce::String& presetName) {
    const auto tokens = wordTokens(presetName);
    if (tokens.contains("guitar"))
        return {};
    for (const auto& rule : kPresetKeywordRules)
        for (const auto* word : rule.words)
            if (word != nullptr && tokens.contains(word))
                return rule.id;
    return {};
}

Blob forUserPatch(const juce::String& thumbnailId,
                  const juce::String& patchName,
                  const juce::String& categoryToken) {
    return forThumbnailId(resolveUserPatchId(thumbnailId, patchName, categoryToken));
}

Blob forPresetName(const juce::String& presetName) {
    return forThumbnailId(resolvePresetId(presetName));
}

} // namespace Fanfare::NowPlayingThumbs
