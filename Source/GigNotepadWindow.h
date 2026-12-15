#pragma once

#include <JuceHeader.h>
#include "AppSettings.h"
#include "GigNotepadComponent.h"
#include "ThemeManager.h"

class GigNotepadWindow : public juce::DocumentWindow {
public:
    GigNotepadWindow(FanfareEngine& engine, juce::Component& owner,
                     std::function<void(int)> openBackingPlayer)
        : DocumentWindow("Fanfare Gig Notepad & PDF Charts",
                         ThemeManager::get(Theme::Role::panel),
                         DocumentWindow::allButtons)
    {
        setUsingNativeTitleBar(true);
        setResizable(true, false);
        setResizeLimits(400, 300, 8192, 8192);

        setContentOwned(new GigNotepadComponent(engine, std::move(openBackingPlayer)), false);

#if JUCE_MAC
        mixerOwner = &owner;
#endif

        const auto state = Fanfare::AppSettings::getInstance().getString("gigNotepadWindowState");
        if (state.isEmpty() || !restoreWindowStateFromString(state))
            centreAroundComponent(&owner, 650, 520);
    }

    ~GigNotepadWindow() override {
        if (isVisible())
            saveWindowPosition();
#if JUCE_MAC
        removeMacWindowControls();
#endif
        clearContentComponent();
    }

    void showWindow() {
        setVisible(true);
        setMinimised(false);
#if JUCE_MAC
        fitToMacWorkArea();
#endif
        toFront(true);
    }

    void closeButtonPressed() override {
        static_cast<GigNotepadComponent*>(getContentComponent())->cancelPendingControls();
        saveWindowPosition();
        if (isFullScreen())
            setFullScreen(false);
        setVisible(false);
    }

    void handleMidiAction(const juce::String& action) {
        if (!isShowing() || isMinimised())
            return;
        auto* notepad = static_cast<GigNotepadComponent*>(getContentComponent());
        if (action == SetupMidiTriggers::kPdfNextPageKey)
            notepad->nextPdfPage();
        else if (action == SetupMidiTriggers::kPdfPrevPageKey)
            notepad->prevPdfPage();
        else if (SetupMidiTriggers::isPracticeSeek(action))
            notepad->seekBackingTrack(action);
    }

#if JUCE_MAC
protected:
    void visibilityChanged() override {
        juce::DocumentWindow::visibilityChanged();
        if (!isVisible())
            return;
        if (macWindowControls == nullptr)
            installMacWindowControls();
        fitToMacWorkArea();
    }
#endif

private:
#if JUCE_MAC
    void installMacWindowControls();
    void fitToMacWorkArea();
    void removeMacWindowControls();
    juce::Component::SafePointer<juce::Component> mixerOwner;
    void* macWindowControls = nullptr;
#endif

    void saveWindowPosition() {
        const auto state = getWindowStateAsString();
        Fanfare::AppSettings::getInstance().setString("gigNotepadWindowState",
                                                      state.startsWith("fs ") ? state.substring(3) : state);
    }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(GigNotepadWindow)
};
