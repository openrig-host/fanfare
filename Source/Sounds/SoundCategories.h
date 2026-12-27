#pragma once

#include <JuceHeader.h>
#include <array>

namespace Fanfare::Sounds {

enum class EngineKind : int {
  Quadra = 0,
  DooB,
  HotelBar,
  Hairspray,
  Poloshirt,
  Grand73,
  Count
};

enum class SoundCategory : int {
  Piano = 0,
  ElectricPiano,
  Organ,
  StringsOrchestra,
  BrassWinds,
  Pads,
  LeadsBass,
  BellsMallets,
  GuitarsPlucks,
  FxAtmospheres,
  MySounds,
  Count
};

inline constexpr int kCategoryCount = static_cast<int>(SoundCategory::Count);

inline const char *categoryLabel(SoundCategory cat) noexcept {
  static constexpr std::array<const char *, kCategoryCount> kLabels = {{
      "Piano",
      "Electric Piano & Clav",
      "Organ",
      "Strings & Orchestra",
      "Brass & Winds",
      "Pads",
      "Synth Leads & Bass",
      "Bells & Mallets",
      "Guitars & Plucks",
      "FX & Atmospheres",
      "My Sounds",
  }};
  const int idx = static_cast<int>(cat);
  return (idx >= 0 && idx < kCategoryCount) ? kLabels[static_cast<size_t>(idx)] : "Piano";
}

inline const char *engineLabel(EngineKind eng) noexcept {
  switch (eng) {
  case EngineKind::Quadra:    return "Quadra Workstation";
  case EngineKind::DooB:      return "Doo-B Organ";
  case EngineKind::HotelBar:  return "HotelBar Electric Piano";
  case EngineKind::Hairspray: return "Hairspray Polysynth";
  case EngineKind::Poloshirt: return "Poloshirt FM";
  case EngineKind::Grand73:   return "Grand 73";
  default:                    return "Built-in";
  }
}

inline const char *engineShortBadge(EngineKind eng) noexcept {
  switch (eng) {
  case EngineKind::Quadra:    return "QUADRA";
  case EngineKind::DooB:      return "DOO-B";
  case EngineKind::HotelBar:  return "HOTELBAR";
  case EngineKind::Hairspray: return "HAIRSPRAY";
  case EngineKind::Poloshirt: return "POLOSHIRT";
  case EngineKind::Grand73:   return "GRAND 73";
  default:                    return "BUILT-IN";
  }
}

inline SoundCategory mapFmCategory(const juce::String &fmCat) {
  if (fmCat == "Piano & Keys")          return SoundCategory::Piano;
  if (fmCat == "Electric Piano & Clav") return SoundCategory::ElectricPiano;
  if (fmCat == "Organ")                 return SoundCategory::Organ;
  if (fmCat == "Pads & Strings")        return SoundCategory::Pads;
  if (fmCat == "Brass & Winds")         return SoundCategory::BrassWinds;
  if (fmCat == "Leads & Synth" || fmCat == "Bass")
                                        return SoundCategory::LeadsBass;
  if (fmCat == "Bells & Mallets")       return SoundCategory::BellsMallets;
  if (fmCat == "Plucked & Guitar")      return SoundCategory::GuitarsPlucks;
  if (fmCat == "User Presets")          return SoundCategory::MySounds;
  return SoundCategory::FxAtmospheres;
}

inline SoundCategory mapHairsprayCategory(const juce::String &hsCat) {
  if (hsCat == "Pads & Strings" || hsCat == "90s Ballad & Shimmer")
                                        return SoundCategory::Pads;
  if (hsCat == "Leads & Solos" || hsCat == "Basses" ||
      hsCat == "80s Icons" || hsCat == "90s Classics" || hsCat == "Juno Heritage")
                                        return SoundCategory::LeadsBass;
  if (hsCat == "Arp, Keys & Plucks")    return SoundCategory::BellsMallets;
  if (hsCat == "User Presets")          return SoundCategory::MySounds;
  return SoundCategory::FxAtmospheres;
}

inline SoundCategory mapQuadraPatchCategory(const juce::String &name,
                                            const juce::String &token) {
  const auto lower = name.toLowerCase();
  if (lower.contains("rhodes") || lower.contains("clav") ||
      lower.contains("ballad ep") || lower.contains("fm ep"))
    return SoundCategory::ElectricPiano;
  if (lower.contains("b3") || lower.contains("organ") || lower.contains("accordion"))
    return SoundCategory::Organ;
  if (lower.contains("guitar") || lower.contains("strat"))
    return SoundCategory::GuitarsPlucks;
  if (lower.contains("horn") || lower.contains("brass") ||
      lower.contains("woodwind") || lower.contains("trumpet"))
    return SoundCategory::BrassWinds;
  if (lower.contains("string") || lower.contains("orchestra") ||
      lower.contains("trailer") || lower.contains("choir"))
    return SoundCategory::StringsOrchestra;
  if (lower.contains("pad") || lower.contains("synthwave"))
    return SoundCategory::Pads;

  if (token == "strings_orchestral" || token == "strings_orch" || token == "choir_vox")
    return SoundCategory::StringsOrchestra;
  if (token == "brass_winds") return SoundCategory::BrassWinds;
  if (token == "synth_pads")  return SoundCategory::Pads;
  if (token == "bass")        return SoundCategory::LeadsBass;
  if (token == "fx")          return SoundCategory::FxAtmospheres;
  return SoundCategory::Piano;
}

} // namespace Fanfare::Sounds
