#pragma once

#include <JuceHeader.h>
#include <array>
#include "FanfareThumbsBinaryData.h"
#include "../SoundCategories.h"

namespace Fanfare::Sounds::Ui {

class SoundCategoryArtworkCache {
public:
  // catId: -1 = All Sounds, 0..kCategoryCount-1 = SoundCategory
  juce::Image getForCategoryId(int catId) {
    const int slot = (catId < 0 || catId >= kCategoryCount) ? 0 : (catId + 1);
    auto &img = cache[static_cast<size_t>(slot)];
    if (!img.isValid())
      img = decodeForCategoryId(catId);
    return img;
  }

  juce::Image getStageBackdrop() {
    if (!stageBackdrop.isValid())
      stageBackdrop = decodeFromBinary(FanfareThumbsData::sounds_stage_backdrop_jpg,
                                       FanfareThumbsData::sounds_stage_backdrop_jpgSize);
    return stageBackdrop;
  }

private:
  static juce::Image decodeFromBinary(const char *data, int size) {
    if (data == nullptr || size <= 0)
      return {};
    return juce::ImageFileFormat::loadFrom(data, static_cast<size_t>(size));
  }

  static juce::Image decodeForCategoryId(int catId) {
    if (catId < 0 || catId >= kCategoryCount)
      return decodeFromBinary(FanfareThumbsData::setup_dual_rig_jpg,
                              FanfareThumbsData::setup_dual_rig_jpgSize);

    switch (static_cast<SoundCategory>(catId)) {
    case SoundCategory::Piano:
      return decodeFromBinary(FanfareThumbsData::patch_chateau_grand_jpg,
                              FanfareThumbsData::patch_chateau_grand_jpgSize);
    case SoundCategory::ElectricPiano:
      return decodeFromBinary(FanfareThumbsData::patch_phased_rhodes_jpg,
                              FanfareThumbsData::patch_phased_rhodes_jpgSize);
    case SoundCategory::Organ:
      return decodeFromBinary(FanfareThumbsData::patch_rock_b3_jpg,
                              FanfareThumbsData::patch_rock_b3_jpgSize);
    case SoundCategory::StringsOrchestra:
      return decodeFromBinary(FanfareThumbsData::patch_string_orchestra_4pt_jpg,
                              FanfareThumbsData::patch_string_orchestra_4pt_jpgSize);
    case SoundCategory::BrassWinds:
      return decodeFromBinary(FanfareThumbsData::pack_nice_instruments_horns_jpg,
                              FanfareThumbsData::pack_nice_instruments_horns_jpgSize);
    case SoundCategory::Pads:
      return decodeFromBinary(FanfareThumbsData::patch_fanfare_pad_jpg,
                              FanfareThumbsData::patch_fanfare_pad_jpgSize);
    case SoundCategory::LeadsBass:
      return decodeFromBinary(FanfareThumbsData::setup_synth_fortress_jpg,
                              FanfareThumbsData::setup_synth_fortress_jpgSize);
    case SoundCategory::BellsMallets:
      return decodeFromBinary(FanfareThumbsData::cat_bells_mallets_jpg,
                              FanfareThumbsData::cat_bells_mallets_jpgSize);
    case SoundCategory::GuitarsPlucks:
      return decodeFromBinary(FanfareThumbsData::patch_glorious_el_guitar_jpg,
                              FanfareThumbsData::patch_glorious_el_guitar_jpgSize);
    case SoundCategory::FxAtmospheres:
      return decodeFromBinary(FanfareThumbsData::cat_fx_atmospheres_jpg,
                              FanfareThumbsData::cat_fx_atmospheres_jpgSize);
    case SoundCategory::MySounds:
      return decodeFromBinary(FanfareThumbsData::setup_home_studio_jpg,
                              FanfareThumbsData::setup_home_studio_jpgSize);
    default:
      return decodeFromBinary(FanfareThumbsData::setup_dual_rig_jpg,
                              FanfareThumbsData::setup_dual_rig_jpgSize);
    }
  }

  std::array<juce::Image, static_cast<size_t>(kCategoryCount) + 1> cache;
  juce::Image stageBackdrop;
};

} // namespace Fanfare::Sounds::Ui
