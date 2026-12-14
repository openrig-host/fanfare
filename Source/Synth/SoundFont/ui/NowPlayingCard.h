#pragma once

#include <JuceHeader.h>
#include "NowPlayingThumbResolver.h"

namespace Fanfare {

struct NowPlayingModel {
    bool loaded = false;
    int activePartCount = 1;
    juce::String title;
    juce::String description;
    NowPlayingThumbs::Blob photo;
    juce::String packThumbnailId;
    juce::String fallbackIconId;
    juce::StringArray deckSummaries;
    juce::StringArray activeFx;
};

/** Pure painter: everything it shows comes from the model, so it stays testable and
    free of processor access. */
void paintNowPlayingCard(juce::Graphics& g, juce::Rectangle<int> area, const NowPlayingModel& model);

/** Pack artwork id for the bundled SF2 a patch or preset is built on. */
juce::String packThumbnailIdFor(const juce::String& title, const juce::String& loadedFilePath);

} // namespace Fanfare
