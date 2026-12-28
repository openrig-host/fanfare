#pragma once

#include "ButtonRoles.h"
#include "I18n.h"
#include "FanfareEngine.h"
#include "GigNotepadMidiLearn.h"
#include "MixerStripLabels.h"
#include "Mp3PlayerComponent.h"

namespace Fanfare {

class GigBackingTransport final : public juce::Component, private juce::Timer {
public:
    explicit GigBackingTransport(FanfareEngine& e) : engine(e) {
        track.setTextWhenNothingSelected("No backing track");
        track.setTooltip(TR_ID("tooltip:daea8b40", "Choose which song strip to control"));
        track.onChange = [this] { refresh(); };
        addAndMakeVisible(track);

        setButtonRole(addTrack, ButtonRole::Primary);
        addTrack.setTooltip(TR_ID("tooltip:667e89cf", "Bind a local audio file to a strip in this song"));
        addTrack.onClick = [this] { chooseBindingStrip(); };
        addAndMakeVisible(addTrack);

        setButtonRole(play, ButtonRole::Primary);
        play.setTooltip(TR_ID("tooltip:1664c4b2", "Play or pause the selected song backing track"));
        play.onClick = [this] {
            if (auto* player = selectedPlayer(); player != nullptr && canPlay(*player))
                player->togglePlayPause();
            refresh();
        };
        addAndMakeVisible(play);
        setupSeekButton(start, "|<", SetupMidiTriggers::kPracticeStartKey, "Back to start");
        setupSeekButton(back, "-10s", SetupMidiTriggers::kPracticeBackKey, "Back 10 seconds");
        setupSeekButton(forward, "+10s", SetupMidiTriggers::kPracticeForwardKey, "Forward 10 seconds");

        setButtonRole(fade, ButtonRole::Standard);
        fade.setTooltip(TR_ID("tooltip:a818cfb6", "Fade out and stop the selected song backing track"));
        fade.onClick = [this] {
            if (auto* player = selectedPlayer(); player != nullptr
                && canPlay(*player) && player->isPlaying())
                player->stopWithFadeOut();
            refresh();
        };
        addAndMakeVisible(fade);

        setButtonRole(speedBtn, ButtonRole::Standard);
        speedBtn.setTooltip(TR_ID("tooltip:bf76bc36", "Practice speed with pitch-preserving Key-Lock (100% / 85% / 75%)"));
        speedBtn.onClick = [this] { cyclePracticeSpeed(); };
        addAndMakeVisible(speedBtn);

        setButtonRole(loopABtn, ButtonRole::Standard);
        loopABtn.setTooltip(TR_ID("tooltip:ef33477c", "Set A-B practice loop start point (A)"));
        loopABtn.onClick = [this] { markLoopA(); };
        addAndMakeVisible(loopABtn);

        setButtonRole(loopBBtn, ButtonRole::Standard);
        loopBBtn.setTooltip(TR_ID("tooltip:fc455217", "Set A-B practice loop end point (B) and start looping"));
        loopBBtn.onClick = [this] { markLoopB(); };
        addAndMakeVisible(loopBBtn);

        setButtonRole(loopToggleBtn, ButtonRole::Standard);
        loopToggleBtn.setTooltip(TR_ID("tooltip:bff3b31d", "Toggle A-B practice loop (click when inactive with no points to clear)"));
        loopToggleBtn.onClick = [this] { toggleOrClearLoop(); };
        addAndMakeVisible(loopToggleBtn);

        setButtonRole(open, ButtonRole::Standard);
        open.setTooltip(TR_ID("tooltip:88a70f89", "Open this strip's Backing Track player to choose a file, edit markers, or learn MIDI"));
        open.onClick = [this] {
            if (selectedPlayer() != nullptr && onOpenPlayer)
                onOpenPlayer(track.getSelectedId() - 1);
        };
        addAndMakeVisible(open);

        refresh();
        startTimerHz(10);
    }

    ~GigBackingTransport() override {
        stopTimer();
        cancelMidiLearn();
    }

    void cancelMidiLearn() {
        auto& learn = MidiLearnBus::getInstance();
        for (auto* button : {&start, &back, &forward})
            learn.disarmIfOwner(button);
    }

    std::function<void(int)> onOpenPlayer;
    void invalidateTrackPicker() { ++bindingContext; }

    void seek(const juce::String& action) {
        auto* player = selectedPlayer();
        if (player == nullptr || !canPlay(*player))
            return;
        double position = 0.0;
        if (action == SetupMidiTriggers::kPracticeBackKey)
            position = player->getDeckPosition(0) - 10.0;
        else if (action == SetupMidiTriggers::kPracticeForwardKey)
            position = player->getDeckPosition(0) + 10.0;
        player->setDeckPosition(0, juce::jlimit(0.0, player->getDeckLength(0), position));
    }

    void resized() override {
        auto row = getLocalBounds();
        if (choices.empty()) {
            addTrack.setBounds(row.removeFromLeft(160).reduced(2, 1));
            return;
        }
        open.setBounds(row.removeFromRight(76).reduced(1, 1));
        fade.setBounds(row.removeFromRight(68).reduced(1, 1));
        loopToggleBtn.setBounds(row.removeFromRight(38).reduced(1, 1));
        loopBBtn.setBounds(row.removeFromRight(24).reduced(1, 1));
        loopABtn.setBounds(row.removeFromRight(24).reduced(1, 1));
        speedBtn.setBounds(row.removeFromRight(46).reduced(1, 1));
        forward.setBounds(row.removeFromRight(36).reduced(1, 1));
        back.setBounds(row.removeFromRight(36).reduced(1, 1));
        start.setBounds(row.removeFromRight(27).reduced(1, 1));
        play.setBounds(row.removeFromRight(58).reduced(1, 1));
        track.setBounds(row.reduced(2, 1));
    }

private:
    bool canBindToStrip(int index) const {
        if (!juce::isPositiveAndBelow(index, engine.getActiveSlotLimit()) || index == 0)
            return false;
        const auto& player = engine.getSlot(index)->getMp3Player();
        return !player.hasAnyTracks() && !player.isPlaying() && !player.isBackingTrackFadePending();
    }

    void chooseBindingStrip() {
        const auto context = ++bindingContext;
        juce::PopupMenu menu;
        menu.addSectionHeader("Choose a strip for the backing track");
        int count = 0;
        int last = -1;
        for (int index = 1; index < engine.getActiveSlotLimit(); ++index) {
            if (!canBindToStrip(index))
                continue;
            const auto& slot = *engine.getSlot(index);
            menu.addItem(index, mixerStripTargetLabel(index, slot.getName(), slot.isNameAuto()));
            last = index;
            ++count;
        }
        if (count == 0) {
            juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                "No strip available", "Add a strip or choose one without existing MP3 or DJ audio.");
            return;
        }
        if (count == 1) {
            chooseTrackFile(last, context);
            return;
        }
        juce::Component::SafePointer<GigBackingTransport> safeThis(this);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&addTrack),
            [safeThis, context](int strip) {
                if (safeThis != nullptr && strip > 0)
                    safeThis->chooseTrackFile(strip, context);
            });
    }

    void chooseTrackFile(int strip, std::uint64_t context) {
        if (bindingContext != context || !canBindToStrip(strip))
            return;
        chooser = std::make_unique<juce::FileChooser>("Select Backing Track for This Song",
            juce::File::getSpecialLocation(juce::File::userMusicDirectory),
            Mp3PlayerProcessor::backingTrackFileFilter, true, false, this);
        juce::Component::SafePointer<GigBackingTransport> safeThis(this);
        juce::Component::SafePointer<juce::TopLevelWindow> window(
            dynamic_cast<juce::TopLevelWindow*>(getTopLevelComponent()));
        chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [safeThis, window, strip, context](const juce::FileChooser& picker) {
                if (safeThis == nullptr || safeThis->bindingContext != context)
                    return;
                if (window != nullptr)
                    juce::MessageManager::callAsync([safeThis, window, context] {
                        if (safeThis != nullptr && window != nullptr && safeThis->bindingContext == context) {
                            window->setVisible(true);
                            window->toFront(true);
                        }
                    });
                const auto file = picker.getResult();
                if (!file.existsAsFile() || !safeThis->canBindToStrip(strip))
                    return;
                if (!safeThis->engine.getSlot(strip)->getMp3Player().bindBackingTrack(file)) {
                    juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                        "Could not open backing track", "Choose a readable audio file.");
                    return;
                }
                safeThis->refresh();
                safeThis->track.setSelectedId(strip + 1, juce::dontSendNotification);
                safeThis->refresh();
            });
    }

    void setupSeekButton(Mp3ContextButton& button, const char* text, const char* key,
                         const juce::String& description) {
        const auto tooltip = description + ". Right-click or Control-click to learn MIDI.";
        button.setButtonText(text);
        button.setTitle(description);
        button.setTooltip(notepadMidiTooltip(key, tooltip));
        setButtonRole(button, ButtonRole::Standard);
        button.onClick = [this, key] { seek(key); };
        button.onRightClick = [&button, key, description, tooltip] {
            showNotepadMidiMenu(button, key, description, tooltip);
        };
        addAndMakeVisible(button);
    }

    struct Choice {
        int id;
        juce::String name;
        bool operator==(const Choice&) const = default;
    };

    static bool canPlay(const Mp3PlayerProcessor& player) {
        return player.hasBackingTrackForMidi() && !player.isBackingTrackFadePending();
    }

    Mp3PlayerProcessor* selectedPlayer() {
        const int index = track.getSelectedId() - 1;
        if (!juce::isPositiveAndBelow(index, engine.getNumSlots()))
            return nullptr;
        auto& player = engine.getSlot(index)->getMp3Player();
        return player.getPlayerMode() == Mp3PlayerProcessor::PlayerMode::BackingTrack
            ? &player : nullptr;
    }

    void clearLoop() {
        loopA = -1.0;
        loopB = -1.0;
        loopEnabled = false;
        loopStripId = track.getSelectedId();
    }

    void markLoopA() {
        auto* player = selectedPlayer();
        if (player == nullptr || !canPlay(*player))
            return;
        loopStripId = track.getSelectedId();
        loopA = juce::jlimit(0.0, player->getDeckLength(0), player->getDeckPosition(0));
        if (loopB >= 0.0 && loopB <= loopA + 0.25) {
            loopB = -1.0;
            loopEnabled = false;
        }
        refresh();
    }

    void markLoopB() {
        auto* player = selectedPlayer();
        if (player == nullptr || !canPlay(*player))
            return;
        loopStripId = track.getSelectedId();
        const double pos = juce::jlimit(0.0, player->getDeckLength(0), player->getDeckPosition(0));
        if (loopA < 0.0)
            loopA = 0.0;
        if (pos > loopA + 0.25) {
            loopB = pos;
            loopEnabled = true;
            player->setDeckPosition(0, loopA);
        }
        refresh();
    }

    void toggleOrClearLoop() {
        if (loopA >= 0.0 && loopB > loopA + 0.25) {
            if (loopEnabled) {
                clearLoop();
            } else {
                loopEnabled = true;
                if (auto* player = selectedPlayer(); player != nullptr && canPlay(*player))
                    player->setDeckPosition(0, loopA);
            }
        } else {
            clearLoop();
        }
        refresh();
    }

    void cyclePracticeSpeed() {
        auto* player = selectedPlayer();
        if (player == nullptr || !canPlay(*player))
            return;
        const float cur = player->getDeckTempoRatio(0);
        float next = 1.0f;
        if (cur > 0.92f)
            next = 0.85f;
        else if (cur > 0.80f)
            next = 0.75f;
        else
            next = 1.0f;

        if (std::abs(next - 1.0f) > 0.002f)
            player->setSyncMode(Mp3PlayerProcessor::SyncMode::KeyLock);
        player->setDeckTempoRatio(0, next);
        refresh();
    }

    void refresh() {
        std::vector<Choice> next;
        for (int index = 0; index < engine.getNumSlots(); ++index) {
            auto* slot = engine.getSlot(index);
            auto& player = slot->getMp3Player();
            if (!player.hasBackingTrackForMidi())
                continue;
            const auto name = juce::File(player.getBoundTrackPath()).getFileNameWithoutExtension();
            next.push_back({index + 1, slot->getName() + " / " + (name.isEmpty() ? "Choose a track" : name)});
        }
        if (next != choices) {
            const int previous = track.getSelectedId();
            choices = std::move(next);
            track.clear(juce::dontSendNotification);
            for (const auto& choice : choices)
                track.addItem(choice.name, choice.id);
            if (!choices.empty())
                track.setSelectedId(track.indexOfItemId(previous) >= 0 ? previous : choices.front().id,
                                    juce::dontSendNotification);
        }
        if (track.getSelectedId() != loopStripId)
            clearLoop();

        const bool hasTrack = !choices.empty();
        if (addTrack.isVisible() == hasTrack) {
            addTrack.setVisible(!hasTrack);
            for (auto* control : std::array<juce::Component*, 11>{
                     &track, &play, &start, &back, &forward, &speedBtn, &loopABtn, &loopBBtn, &loopToggleBtn, &fade, &open})
                control->setVisible(hasTrack);
            resized();
        }
        auto* player = selectedPlayer();
        const bool isFading = player != nullptr && player->isBackingTrackFadePending();
        const bool isPlaying = player != nullptr && player->isPlaying();
        play.setButtonText(isFading ? "Fading..." : isPlaying ? "Pause" : "Play");
        const bool ready = player != nullptr && canPlay(*player);
        play.setEnabled(ready);
        for (auto* button : std::array<juce::Button*, 7>{&start, &back, &forward, &speedBtn, &loopABtn, &loopBBtn, &loopToggleBtn})
            button->setEnabled(ready);
        fade.setEnabled(player != nullptr && isPlaying && canPlay(*player));
        open.setEnabled(player != nullptr && (bool)onOpenPlayer);

        if (player != nullptr && ready) {
            const float ratio = player->getDeckTempoRatio(0);
            const int pct = juce::roundToInt(ratio * 100.0f);
            speedBtn.setButtonText(juce::String(pct) + "%");
            setButtonRole(speedBtn, pct < 99 ? ButtonRole::Foh : ButtonRole::Standard);

            if (loopEnabled && isPlaying && loopA >= 0.0 && loopB > loopA + 0.25) {
                const double pos = player->getDeckPosition(0);
                if (pos >= loopB || pos < loopA - 0.5)
                    player->setDeckPosition(0, loopA);
            }
        } else {
            speedBtn.setButtonText(TR_ID("button:8fd8ec65", "100%"));
            setButtonRole(speedBtn, ButtonRole::Standard);
        }

        setButtonRole(loopABtn, loopA >= 0.0 ? ButtonRole::Primary : ButtonRole::Standard);
        setButtonRole(loopBBtn, loopB >= 0.0 ? ButtonRole::Primary : ButtonRole::Standard);
        setButtonRole(loopToggleBtn, loopEnabled ? ButtonRole::Foh : ButtonRole::Standard);
    }

    void timerCallback() override {
        if (auto* notepad = getParentComponent(); notepad != nullptr && notepad->isShowing())
            refresh();
    }

    FanfareEngine& engine;
    juce::ComboBox track;
    juce::TextButton addTrack{"Add backing track..."}, play{"Play"}, fade{"Fade Stop"}, open{"Open Player"};
    juce::TextButton speedBtn{"100%"}, loopABtn{"A"}, loopBBtn{"B"}, loopToggleBtn{"A-B"};
    Mp3ContextButton start, back, forward;
    std::vector<Choice> choices;
    std::unique_ptr<juce::FileChooser> chooser;
    std::uint64_t bindingContext = 0;
    double loopA = -1.0;
    double loopB = -1.0;
    int loopStripId = -1;
    bool loopEnabled = false;
};

} // namespace Fanfare
