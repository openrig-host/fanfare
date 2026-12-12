#include "NowPlayingThumbResolver.h"

#include "../../../SoundLibrary/UserPatchThumbs.h"

#include <array>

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
    const unsigned char* data;
    const std::size_t* size;
};

const std::array<AssetEntry, 16>& assetTable() {
    using namespace Fanfare::UserPatchThumbs;
    static const std::array<AssetEntry, 16> table = {{
        {Ids::kArenaGrand, kArenaGrand, &kArenaGrandSize},
        {Ids::kChateauGrand, kChateauGrand, &kChateauGrandSize},
        {Ids::kYamahaC5, kYamahaC5, &kYamahaC5Size},
        {Ids::kStageSynths, kStageSynths, &kStageSynthsSize},
        {Ids::kBombasticOrchestra, kBombasticOrchestra, &kBombasticOrchestraSize},
        {Ids::kLesliedClavinet, kLesliedClavinet, &kLesliedClavinetSize},
        {Ids::kPhasedClavinet, kPhasedClavinet, &kPhasedClavinetSize},
        {Ids::kPhasedRhodes, kPhasedRhodes, &kPhasedRhodesSize},
        {Ids::kRockB3, kRockB3, &kRockB3Size},
        {Ids::kStageClavinet, kStageClavinet, &kStageClavinetSize},
        {Ids::kFanfarePad, kFanfarePad, &kFanfarePadSize},
        {Ids::kGloriousElGuitar, kGloriousElGuitar, &kGloriousElGuitarSize},
        {Ids::kStringOrchestra4Pt, kStringOrchestra4Pt, &kStringOrchestra4PtSize},
        {Ids::kWoodwindSection, kWoodwindSection, &kWoodwindSectionSize},
        {Ids::kOktoberfest, kOktoberfest, &kOktoberfestSize},
        {Ids::kRevelation, kRevelation, &kRevelationSize},
    }};
    return table;
}

struct NameMapping {
    const char* name;
    const char* id;
};

constexpr std::array<NameMapping, 16> kBundledPatchThumbs = {{
    {"fanfare grand (chateau piano)", Ids::kChateauGrand},
    {"amped rhodes", Ids::kStageSynths},
    {"don't stop believing - 2 pianos + chorus", Ids::kArenaGrand},
    {"yamaha c5 grand", Ids::kYamahaC5},
    {"bombastic orchestra", Ids::kBombasticOrchestra},
    {"leslie'd clavinet", Ids::kLesliedClavinet},
    {"phased clavinet", Ids::kPhasedClavinet},
    {"phased rhodes", Ids::kPhasedRhodes},
    {"rock b3", Ids::kRockB3},
    {"stage clavinet", Ids::kStageClavinet},
    {"fanfare pad", Ids::kFanfarePad},
    {"glorious el guitar", Ids::kGloriousElGuitar},
    {"string orchestra - 4 pt", Ids::kStringOrchestra4Pt},
    {"woodwind section", Ids::kWoodwindSection},
    {"oktoberfest: tuba and accordions", Ids::kOktoberfest},
    {"revelation: pipe organ + distorted guitar", Ids::kRevelation},
}};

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

juce::StringArray wordTokens(const juce::String& text) {
    juce::StringArray tokens;
    tokens.addTokens(text.toLowerCase().retainCharacters("abcdefghijklmnopqrstuvwxyz0123456789 "), " ", {});
    tokens.removeEmptyStrings();
    return tokens;
}

} // namespace

Blob forThumbnailId(const juce::String& thumbnailId) {
    if (thumbnailId.isEmpty())
        return {};
    for (const auto& entry : assetTable())
        if (thumbnailId.equalsIgnoreCase(entry.id))
            return {entry.data, *entry.size};
    return {};
}

juce::String resolveUserPatchId(const juce::String& thumbnailId,
                                const juce::String& patchName,
                                const juce::String& categoryToken) {
    if (forThumbnailId(thumbnailId).isValid())
        return thumbnailId.toLowerCase();
    const auto lowerName = patchName.trim().toLowerCase();
    for (const auto& m : kBundledPatchThumbs)
        if (lowerName == m.name)
            return m.id;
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
