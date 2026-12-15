#pragma once

#include "ButtonRoles.h"
#include "FanfareEngine.h"
#include "GigNotepadMidiLearn.h"
#include "Mp3PlayerComponent.h"

namespace Fanfare {

class GigBackingTransport final : public juce::Component, private juce::Timer {
public:
    explicit GigBackingTransport(FanfareEngine& e) : engine(e) {
        track.setTextWhenNothingSelected("No backing track");
        track.setTooltip("Choose which song strip to control");
        track.onChange = [this] { refresh(); };
        addAndMakeVisible(track);

        setButtonRole(play, ButtonRole::Primary);
        play.setTooltip("Play or pause the selected song backing track");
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
        fade.setTooltip("Fade out and stop the selected song backing track");
        fade.onClick = [this] {
            if (auto* player = selectedPlayer(); player != nullptr
                && canPlay(*player) && player->isPlaying())
                player->stopWithFadeOut();
            refresh();
        };
        addAndMakeVisible(fade);

        setButtonRole(open, ButtonRole::Standard);
        open.setTooltip("Open this strip's Backing Track player to choose a file, edit markers, or learn MIDI");
        open.onClick = [this] {
            if (selectedPlayer() != nullptr && onOpenPlayer)
                onOpenPlayer(track.getSelectedId() - 1);
        };
        addAndMakeVisible(open);

        refresh();
        startTimerHz(5);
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
    std::function<void()> onAvailabilityChanged;
    bool hasPlayer() const { return !choices.empty(); }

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
        open.setBounds(row.removeFromRight(86).reduced(2, 1));
        fade.setBounds(row.removeFromRight(84).reduced(2, 1));
        forward.setBounds(row.removeFromRight(38).reduced(1, 1));
        back.setBounds(row.removeFromRight(38).reduced(1, 1));
        start.setBounds(row.removeFromRight(29).reduced(1, 1));
        play.setBounds(row.removeFromRight(66).reduced(2, 1));
        track.setBounds(row.reduced(2, 1));
    }

private:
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

    void refresh() {
        std::vector<Choice> next;
        for (int index = 0; index < engine.getNumSlots(); ++index) {
            auto* slot = engine.getSlot(index);
            auto& player = slot->getMp3Player();
            if (player.getPlayerMode() != Mp3PlayerProcessor::PlayerMode::BackingTrack)
                continue;
            const auto name = juce::File(player.getBoundTrackPath()).getFileNameWithoutExtension();
            next.push_back({index + 1, slot->getName() + " / " + (name.isEmpty() ? "Choose a track" : name)});
        }
        if (next != choices) {
            const bool wasAvailable = hasPlayer();
            const int previous = track.getSelectedId();
            choices = std::move(next);
            track.clear(juce::dontSendNotification);
            for (const auto& choice : choices)
                track.addItem(choice.name, choice.id);
            if (hasPlayer())
                track.setSelectedId(track.indexOfItemId(previous) >= 0 ? previous : choices.front().id,
                                    juce::dontSendNotification);
            if (wasAvailable != hasPlayer() && onAvailabilityChanged)
                onAvailabilityChanged();
        }
        auto* player = selectedPlayer();
        const bool isFading = player != nullptr && player->isBackingTrackFadePending();
        const bool isPlaying = player != nullptr && player->isPlaying();
        play.setButtonText(isFading ? "Fading..." : isPlaying ? "Pause" : "Play");
        const bool ready = player != nullptr && canPlay(*player);
        play.setEnabled(ready);
        for (auto* button : {&start, &back, &forward})
            button->setEnabled(ready);
        fade.setEnabled(player != nullptr && isPlaying && canPlay(*player));
        open.setEnabled(player != nullptr && (bool)onOpenPlayer);
    }

    void timerCallback() override {
        if (auto* notepad = getParentComponent(); notepad != nullptr && notepad->isShowing())
            refresh();
    }

    FanfareEngine& engine;
    juce::ComboBox track;
    juce::TextButton play{"Play"}, fade{"Fade Stop"}, open{"Open Player"};
    Mp3ContextButton start, back, forward;
    std::vector<Choice> choices;
};

} // namespace Fanfare
