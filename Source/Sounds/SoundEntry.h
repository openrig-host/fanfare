#pragma once

#include <JuceHeader.h>
#include "SoundCategories.h"

namespace Fanfare::Sounds {

struct SoundEntry {
  EngineKind engine = EngineKind::Quadra;
  SoundCategory category = SoundCategory::Piano;
  juce::String displayName;
  juce::String subtitle;
  juce::String badge;

  bool isCurated = false;
  int curatedRank = 9999;
  bool isUser = false;
  bool needsDownload = false;

  // Engine-specific preset reference
  juce::String presetName;
  juce::String fmProvenance;
  juce::String quadraPatchId;
  juce::File userFile;
};

} // namespace Fanfare::Sounds
