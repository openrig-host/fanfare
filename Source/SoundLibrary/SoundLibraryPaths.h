#pragma once

#include <JuceHeader.h>

#include "../AppSettings.h"
#include "../FanfareConstants.h"

// SoundLibraryPaths.h - the user-chosen Sound Library storage root.
//
// Downloads are big (0.5 MB - 1.7 GB banks, 300 MB CD images), so the storage
// location must not be hard-wired to the system drive. One AppSettings key
// ("soundLibraryRoot") redirects EVERYTHING - the permanent archive cache, the
// installed library and the extraction scratch space - to a folder of the
// user's choice. When unset, the historical defaults apply (AppData cache +
// Documents library), so nothing moves behind existing installs.

namespace Fanfare {

// Empty file when the user has not chosen a location (legacy defaults apply).
inline juce::File soundLibraryStorageRoot() {
    const auto saved = Fanfare::AppSettings::getInstance()
                           .getString("soundLibraryRoot", {});
    return saved.isNotEmpty() ? juce::File(saved) : juce::File();
}

// Permanent archive cache (URL-keyed payloads + sidecars).
inline juce::File soundLibraryArchiveCacheDir() {
    const auto root = soundLibraryStorageRoot();
    if (root.getFullPathName().isNotEmpty())
        return root.getChildFile("cache");
    return FanfareConstants::getSoundLibraryCacheDirectory();
}

// Convenience for callers that already resolved the root.
inline juce::File archiveCacheDirFor(const juce::File &storageRoot) {
    if (storageRoot.getFullPathName().isNotEmpty())
        return storageRoot.getChildFile("cache");
    return FanfareConstants::getSoundLibraryCacheDirectory();
}

} // namespace Fanfare
