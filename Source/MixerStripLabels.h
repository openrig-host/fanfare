#pragma once

#include "I18n.h"

namespace Fanfare {

// The desk reserves engine position zero for Monitor In. Numbered strips
// start at position one, including when an earlier strip is hidden.
inline juce::String mixerStripPositionLabel(int position) {
    if (position == 0)
        return TR_ID("stage-midi:monitor-in", "Monitor In");
    return TR_ID("stage-midi:strip-number", "Strip {number}")
        .replace("{number}", juce::String(position));
}

inline bool isDefaultMixerStripName(int position, const juce::String& name) {
    const auto number = juce::String(position);
    return name.isEmpty() || name.equalsIgnoreCase("Slot " + number)
        || name.equalsIgnoreCase("Slot " + juce::String(position + 1))
        || name.equalsIgnoreCase("Channel " + number)
        || name.equalsIgnoreCase("Strip " + number)
        || (position == 0 && name.equalsIgnoreCase("Monitor In"));
}

inline juce::String mixerStripDisplayName(int position, const juce::String& name, bool autoName) {
    const auto trimmed = name.trim();
    return trimmed.isEmpty() || (autoName && isDefaultMixerStripName(position, trimmed))
        ? mixerStripPositionLabel(position) : TR(trimmed);
}

inline juce::String mixerStripTargetLabel(int position, const juce::String& name, bool autoName) {
    const auto label = mixerStripPositionLabel(position);
    const auto displayName = mixerStripDisplayName(position, name, autoName);
    return displayName == label ? label : label + " / " + displayName;
}

} // namespace Fanfare
