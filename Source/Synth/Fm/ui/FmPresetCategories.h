#pragma once

#include <JuceHeader.h>
#include <algorithm>
#include <vector>
#include "../FmPresets.h"
#include "../FmSynthProcessor.h"

namespace FanfareFm::Ui {

inline constexpr const char *kUserPresetCategory = "User Presets";

inline std::vector<juce::String>
orderedPresetCategories(const std::vector<FmSynthProcessor::PresetEntry> &catalog) {
  std::vector<juce::String> order;
  for (const auto &e : catalog) {
    if (e.isUser) {
      order.emplace_back(kUserPresetCategory);
      break;
    }
  }

  int canonicalCount = 0;
  const char *const *canonical = fmPresetCategoryOrder(canonicalCount);
  for (int c = 0; c < canonicalCount; ++c)
    order.push_back(juce::String::fromUTF8(canonical[c]));

  for (const auto &e : catalog)
    if (std::find(order.begin(), order.end(), e.category) == order.end())
      order.push_back(e.category);
  return order;
}

} // namespace FanfareFm::Ui
