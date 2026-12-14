#pragma once

#include <JuceHeader.h>
#include "SoundLibrary/SoundLibraryCatalog.h"
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <vector>

// SoundLibraryStore.h - on-disk library layout and the installed registry.
//
//   <root>/Library/<Category>/<instrument id>/patch.wav | patch.sf2
//   <root>/Library/<Category>/<instrument id>/instrument.meta.json
//   <root>/Library/Banks/<bank key>.sf2        (one copy shared by every preset
//                                               of a multi-preset SoundFont bank)
//   <root>/Library/installed_manifest.json
//   <local appdata>/Fanfare/Cache/tmp/<id>.part          (Windows)
//   ~/Library/Caches/Fanfare/tmp/<id>.part               (macOS)
//
// Installs made by older builds live in <Category>/<display name>/ and stay valid:
// every record carries the absolute path of its playable file.
//
// The registry is guarded by a mutex; readers receive copies, never references
// into the live vector, so the UI thread and download workers cannot race.

namespace Fanfare {

namespace StoreLayout {
inline constexpr const char* manifestName = "installed_manifest.json";
inline constexpr const char* metaName = "instrument.meta.json";
inline constexpr const char* banksFolder = "Banks";
inline constexpr int manifestFormat = 1;
inline constexpr int existsCacheTtlMs = 1500;
} // namespace StoreLayout

struct InstalledInstrument {
    juce::String id;
    juce::String name;
    juce::String primaryFile; // absolute path to the playable patch (or shared bank)
    juce::String metaFile;    // absolute path to instrument.meta.json
    juce::String format;
    juce::String categoryToken; // musical category, so imports survive a restart
    juce::String catalogVersion;
    juce::int64 bytes = 0;
    juce::int64 installedAtMs = 0;
    SoundAttribution attribution;

    // Tone description carried over from extraction (root note + loop points).
    int rootNote = 60;
    bool hasLoop = false;
    juce::int64 loopStart = 0;
    juce::int64 loopEnd = 0;
    int loopMode = 0;
    double sampleRate = 0.0;

    // Preset selection inside primaryFile; sharedBank marks a file that other
    // records may reference too.
    int bankIndex = 0;
    int presetIndex = 0;
    bool sharedBank = false;
};

// What the engine needs in order to play a cached patch.
struct SoundLibraryPatch {
    juce::File file;
    int rootNote = 60;
    bool hasLoop = false;
    double loopStartSeconds = 0.0;
    double loopEndSeconds = 0.0;
    juce::String displayName;
    int bankIndex = 0;
    int presetIndex = 0;
    bool sharedBank = false;
};
class SoundLibraryStore {
public:
    static SoundLibraryStore& getInstance();

    juce::File libraryRoot() const;
    juce::File banksDirectory() const;
    juce::File cacheTmpDir() const;
    juce::File directoryFor(const SoundInstrument& inst) const;

    // Re-reads installed_manifest.json (cheap; called on overlay open, after each
    // completed download and when the storage root changes). A corrupt manifest
    // is backed up and rebuilt from the instrument.meta.json files.
    void refresh();

    std::optional<InstalledInstrument> findInstalled(const juce::String& id) const;
    std::vector<InstalledInstrument> installed() const;
    bool isInstalled(const juce::String& id) const { return findInstalled(id).has_value(); }
    int installedCount() const;

    // True when `inst` belongs to a multi-preset SoundFont bank that is stored once.
    static bool usesSharedBank(const SoundInstrument& inst);
    static juce::String sharedBankKey(const SoundInstrument& inst);

    // Where the playable file of a fresh install of `inst` goes (the shared bank
    // for multi-preset SoundFonts, otherwise the instrument folder's patch file).
    juce::File patchFileFor(const SoundInstrument& inst) const;

    // Copies `source` into the shared bank slot of `inst` unless an identical
    // bank is already there. Thread-safe against concurrent preset installs.
    bool installSharedBank(const SoundInstrument& inst, const juce::File& source,
                           juce::File& bankFile, juce::String& error);

    // Registers a finished install. Writes instrument.meta.json, then rewrites the
    // manifest atomically.
    bool recordInstalled(const SoundInstrument& inst, const juce::File& patchFile,
                         const InstalledInstrument& details);

    // Drops a record and its files (used by "Remove download"). Only paths inside
    // libraryRoot() are deleted, and a shared bank only when nothing else uses it.
    bool removeInstalled(const juce::String& id);

    // Drops every record referencing `primaryFilePath`, deletes their metadata
    // folders safely, and deletes the shared bank file itself when inside
    // libraryRoot(). Returns the number of removed preset records.
    int removeSharedBank(const juce::String& primaryFilePath);

    // Number of installed records pointing at `primaryFilePath`.
    int sharedBankReferenceCount(const juce::String& primaryFilePath) const;

    bool rootIsWritable() const;

    // Absolute path of a patch for playback plus its tone metadata.
    bool loadPatch(const SoundInstrument& inst, SoundLibraryPatch& out) const;

private:
    SoundLibraryStore() = default;

    juce::File manifestFile() const;
    bool writeManifestLocked(juce::String& error) const;
    void rebuildFromMetaFilesLocked();
    void discoverLooseLocalSoundFontsLocked();
    bool fileExistsCached(const juce::String& path) const;
    bool isInsideLibrary(const juce::File& f) const;
    bool referencedByOtherLocked(const juce::File& f, const juce::String& exceptId) const;
    static InstalledInstrument recordFromVar(const juce::var& v);
    static juce::var varFromRecord(const InstalledInstrument& r);

    mutable std::mutex recordsMutex;
    std::mutex bankMutex;
    std::vector<InstalledInstrument> records;
    std::set<juce::String> pendingBanks;
    mutable std::map<juce::String, std::pair<juce::int64, bool>> existsCache;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SoundLibraryStore)
};

} // namespace Fanfare