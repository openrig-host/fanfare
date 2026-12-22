#pragma once

#include <JuceHeader.h>
#include "BoutiqueLookAndFeel.h"
#include "ButtonRoles.h"
#include "SoundLibrary/SoundLibraryBackgroundTask.h"
#include "SoundLibrary/SoundLibraryBusyOverlay.h"
#include "SoundLibrary/SoundLibraryCatalog.h"
#include "SoundLibrary/SoundLibraryFavorites.h"
#include "SoundLibrary/SoundLibraryQueuePanel.h"
#include "SoundLibrary/SoundLibraryStore.h"
#include "SoundLibrary/SoundLibraryUserPatches.h"
#include "ThemeManager.h"

#include <map>
#include <memory>
#include <set>
#include <vector>

// SoundLibraryBrowser - the top-level Sound Library overlay.
//
// Layout (see docs/Fanfare Sound Library & Auto-Downloader Specification.md):
//
//   +------------------------------------------------------------------------+
//   | SOUND LIBRARY            3 cached / 24 cloud       Import  Folder  Close|
//   | [ALL][PIANO & KEYS][BASS][STRINGS]...                 [All][On disk][Cloud]
//   | [search...........................]            showing 24 of 24        |
//   |                                                                        |
//   |   +--------------------+  +--------------------+  +--------------------+|
//   |   | artwork   title     |  |                    |  |                    ||
//   |   |           pills     |  |                    |  |                    ||
//   |   |  micro-copy   [LOAD]|  |                    |  |                    ||
//   |   +--------------------+  +--------------------+  +--------------------+|
//   | Library path                                       status / toast      |
//   +------------------------------------------------------------------------+
//
// Format invisibility is enforced here: no card, badge or tooltip ever shows a
// container extension - only musical categories, sub-genres and attribution.

namespace Fanfare {

class SoundLibraryBrowser : public juce::Component,
                            private juce::Timer,
                            private juce::ChangeListener {
public:
    enum class Mode { LocalLibrary, CloudCatalog, EmbeddedLocal };

    struct Actions {
        std::function<void()> onClose;
        std::function<void()> onOpenCloudCatalog;
        // Loads a cached patch into the audio graph. Returns the footer status
        // line to display ("Loaded into Slot 1 / Pad 1"), or empty on failure.
        std::function<juce::String(const SoundInstrument&, const SoundLibraryPatch&)> onLoadPatch;
        // Loads a saved user patch into the audio graph.
        std::function<juce::String(const UserSoundPatch&)> onLoadUserPatch;
    };

    explicit SoundLibraryBrowser(Actions actionsToUse, Mode modeToUse = Mode::LocalLibrary);
    ~SoundLibraryBrowser() override;

    // Re-reads local store and updates visible instruments.
    void refreshLibrary();
    void setBrowseCloud(bool cloud);
    bool isShowingLocalLibrary() const { return !embeddedCloudView && !showingQueueView; }
    std::function<void()> onViewTabChanged;
    void promptImport(juce::Rectangle<int> anchorScreenBounds);

    // Marks which instrument the engine is currently playing from the library.
    void setActiveInstrument(const juce::String& id);
    void setLoadHandler(std::function<juce::String(const SoundInstrument&, const SoundLibraryPatch&)> handler);
    // Applies a query to the search field (used by tests and deep links).
    void setSearchText(const juce::String& text);

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseMove(const juce::MouseEvent& e) override;
    void mouseExit(const juce::MouseEvent& e) override;
    void mouseDown(const juce::MouseEvent& e) override;
    bool keyPressed(const juce::KeyPress& key) override;
    void parentHierarchyChanged() override;

private:
    class Grid;

    enum class LocalFilter { UserPatches = 0, AllLocal, FavoritesOnly, Count };
    enum class CloudSourceFilter { AllCloud = 0, RolandSSeries, LargeSoundFonts, Count };
    enum class SortMode { Name = 0, Installed, Size, Hardware, Count };

    struct CardState {
        bool installed = false;
        bool active = false;
        bool playReady = false;
        bool unavailable = false;
        bool busy = false;
        bool paused = false;
        bool failed = false;
        bool sharedBank = false;
        bool favorite = false;
        float progress = 0.0f;
        juce::int64 bytes = 0;
        juce::String shortLabel;
        juce::String detail;
        juce::String error;
    };

    friend class Grid;

    void timerCallback() override;
    void changeListenerCallback(juce::ChangeBroadcaster*) override;

    void rebuildVisibleList();
    void applySort();
    CardState stateFor(const SoundInstrument& inst) const;
    void handleCardAction(const SoundInstrument& inst, bool removeRequest = false);
    void enqueueDownloadWithWarning(const SoundInstrument& inst);
    void ensureDownloadLocationConfigured(std::function<void()> onReady);
    void setEmbeddedView(bool cloud, bool queue);
    void toggleFavorite(const SoundInstrument& inst);
    void showCardContextMenu(const SoundInstrument& inst, juce::Rectangle<int> anchorScreenBounds);
    void revealInstrumentInExplorer(const SoundInstrument& inst);
    void copySourceUrl(const SoundInstrument& inst);
    void showSortMenu();
    void clearSearch();
    bool hasSearchText() const;
    juce::String emptyStateHeadline() const;
    juce::String emptyStateHint() const;
    void requestRemove(const SoundInstrument& inst);
    void performRemove(const SoundInstrument& inst);
    void performRemoveSharedBank(const juce::String& primaryFile, const juce::String& name);
    void requestPurge();
    bool siblingTransferBusy(const SoundInstrument& inst) const;
    bool showingCloud() const;
    bool isUserPatchId(const juce::String& id) const;
    void applyStorageRoot(const juce::File& dir);
    void startTask(std::unique_ptr<SoundLibraryBackgroundTask> newTask);
    void pollTask();
    void layoutHeader();
    void showInfoPopover(const SoundInstrument& inst, juce::Rectangle<int> anchorScreenBounds);
    void showToast(const juce::String& text, bool isError);
    void closeOverlay();

    void paintHeader(juce::Graphics& g);
    void paintEmbeddedTopBar(juce::Graphics& g);
    void paintToolbar(juce::Graphics& g);
    void paintFooter(juce::Graphics& g);
    void paintChip(juce::Graphics& g, juce::Rectangle<int> r, const juce::String& text,
                   bool selected, bool hovered, juce::Colour tint) const;
    void paintGhostButton(juce::Graphics& g, juce::Rectangle<int> r, const juce::String& text,
                          bool hovered, bool isClose) const;
    void paintSortButton(juce::Graphics& g) const;
    void paintSearchClearButton(juce::Graphics& g) const;

    void pickDiskImageToImport(SoundCategory category);
    void runImport(const juce::File& image, SoundCategory category);

    Mode mode = Mode::LocalLibrary;
    Actions actions;
    juce::TextEditor search;
    juce::Viewport viewport;
    std::unique_ptr<Grid> grid;

    juce::Rectangle<int> panelBounds;
    juce::Rectangle<int> headerBounds;
    juce::Rectangle<int> embeddedBarBounds;
    juce::Rectangle<int> viewToggleLocalBounds;
    juce::Rectangle<int> viewToggleCloudBounds;
    juce::Rectangle<int> viewToggleQueueBounds;
    juce::Rectangle<int> cloudBannerBounds;
    juce::Rectangle<int> toolbarBounds;
    juce::Rectangle<int> footerBounds;
    std::vector<juce::Rectangle<int>> chipBounds;   // index 0 = "All"
    std::vector<juce::Rectangle<int>> filterBounds;
    juce::Rectangle<int> sortBounds;
    juce::Rectangle<int> searchClearBounds;
    juce::Rectangle<int> getMoreBounds, importBounds, folderBounds, purgeBounds, closeBounds;
    juce::Rectangle<int> libraryLabelBounds;

    bool embeddedCloudView = false;
    bool showingQueueView = false;
    int selectedCategory = -1; // -1 = All
    LocalFilter localFilter = LocalFilter::UserPatches;
    CloudSourceFilter cloudSourceFilter = CloudSourceFilter::AllCloud;
    std::array<int, (std::size_t)SoundCategory::Count> categoryCounts{};
    int totalCategoryCount = 0;
    juce::String categoryChipLabel(int chipIndex) const;
    void updateCategoryCounts();
    SortMode sortMode = SortMode::Name;
    int hoverChip = -1;
    int hoverFilter = -1;
    int hoverViewToggle = -1;
    bool hoverSort = false;
    bool hoverSearchClear = false;
    bool hoverGetMore = false;
    bool hoverImport = false;
    bool hoverFolder = false;
    bool hoverPurge = false;
    bool hoverLibraryLabel = false;
    bool hoverClose = false;
    juce::int64 cachedArchiveBytes = 0;
    int lastKnownInstalledCount = -1;
    int lastKnownActiveCount = -1;

    SoundLibraryFavorites favorites;

    juce::String activeInstrumentId;
    SoundLibraryBusyOverlay busyOverlay;
    std::unique_ptr<SoundLibraryQueuePanel> queuePanel;
    std::unique_ptr<SoundLibraryBackgroundTask> activeTask;
    juce::uint32 lastCacheWalkMs = 0;
    juce::String toastText;
    bool toastIsError = false;
    juce::uint32 toastExpiryMs = 0;

    std::vector<SoundInstrument> importedInstruments;
    std::vector<SoundInstrument> userPatchInstruments;
    std::map<juce::String, UserSoundPatch> userPatchesById;
    std::set<juce::String> sessionCompletedCloudIds;
    std::vector<const SoundInstrument*> visibleInstruments;
    std::vector<juce::String> snapshotKeys; // ids with active downloads

    std::unique_ptr<juce::FileChooser> importChooser;
    std::unique_ptr<juce::FileChooser> libraryDirChooser;
    SoundCategory pendingImportCategory = SoundCategory::FX;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SoundLibraryBrowser)
};

} // namespace Fanfare
