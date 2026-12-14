#pragma once

#include <JuceHeader.h>
#include "SoundLibrary/SoundLibraryBrowser.h"
#include "ThemeManager.h"

namespace Fanfare {

// Standalone window offering S-Series and SoundFont banks that are not yet
// downloaded to the local library.
class SoundLibraryCloudWindow : public juce::DocumentWindow {
public:
    SoundLibraryCloudWindow(SoundLibraryBrowser::Actions actions,
                            std::function<void()> onWindowClose)
        : juce::DocumentWindow("Fanfare - Get More Sounds (S-Series & SoundFont Banks)",
                               ThemeManager::get(Theme::Role::panel),
                               juce::DocumentWindow::closeButton |
                                   juce::DocumentWindow::minimiseButton |
                                   juce::DocumentWindow::maximiseButton),
          onClose(std::move(onWindowClose)) {
        actions.onClose = [this] { closeButtonPressed(); };
        browser = new SoundLibraryBrowser(std::move(actions), SoundLibraryBrowser::Mode::CloudCatalog);
        setContentOwned(browser, false);
        setUsingNativeTitleBar(true);
        setResizable(true, true);
        setResizeLimits(kMinWidth, kMinHeight, kMaxWidth, kMaxHeight);
        centreWithSize(kDefaultWidth, kDefaultHeight);
        setVisible(true);
    }

    void closeButtonPressed() override {
        if (onClose)
            onClose();
    }

    void refreshCatalog() {
        if (browser != nullptr)
            browser->refreshLibrary();
    }

private:
    static constexpr int kDefaultWidth = 1080;
    static constexpr int kDefaultHeight = 740;
    static constexpr int kMinWidth = 760;
    static constexpr int kMinHeight = 520;
    static constexpr int kMaxWidth = 2400;
    static constexpr int kMaxHeight = 1600;

    SoundLibraryBrowser* browser = nullptr; // owned by DocumentWindow via setContentOwned
    std::function<void()> onClose;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SoundLibraryCloudWindow)
};

} // namespace Fanfare
