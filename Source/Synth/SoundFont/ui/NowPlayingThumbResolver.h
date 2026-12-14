#pragma once

#include <JuceHeader.h>
#include <cstddef>

namespace Fanfare::NowPlayingThumbs {

struct Blob {
    const unsigned char* data = nullptr;
    std::size_t size = 0;

    bool isValid() const noexcept { return data != nullptr && size > 0; }
};

/** Explicit thumbnail id, e.g. "rock_b3". Returns an invalid Blob for unknown ids. */
Blob forThumbnailId(const juce::String& thumbnailId);

/** Resolution order: explicit thumbnailId, exact bundled patch name, whole-word keywords
    in the patch name, then category. */
Blob forUserPatch(const juce::String& thumbnailId,
                  const juce::String& patchName,
                  const juce::String& categoryToken);

/** Raw SF2 preset names: whole-word keyword match only (no substring guesses). */
Blob forPresetName(const juce::String& presetName);

/** Exposed for tests: the id a given input resolves to, or empty. */
juce::String resolveUserPatchId(const juce::String& thumbnailId,
                                const juce::String& patchName,
                                const juce::String& categoryToken);
juce::String resolvePresetId(const juce::String& presetName);

/** Lowercase alphanumeric whole-word tokens used by thumbnail and pack resolvers. */
juce::StringArray wordTokens(const juce::String& text);

} // namespace Fanfare::NowPlayingThumbs
