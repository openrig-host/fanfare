#pragma once

#include "ButtonRoles.h"
#include "MidiLearnBus.h"
#include "StageSetupManager.h"

namespace Fanfare {

class StageMidiControlsEditor final : public juce::Component, private juce::ChangeListener {
public:
    struct Callbacks {
        std::function<int()> stripLimit;
        std::function<juce::String(int)> stripName;
        std::function<int(StageControl, int)> legacy;
        std::function<void(StageControl, int)> clearLegacy;
        std::function<void()> showMonitor;
        std::function<juce::String()> songName;
    };

    explicit StageMidiControlsEditor(Callbacks c) : callbacks(std::move(c)) {
        for (const auto& item : stageActions)
            action.addItem(juce::String(item.group) + " / " + item.label, static_cast<int>(item.action) + 1);
        action.setSelectedId(1, juce::dontSendNotification);
        scope.addItem("Share in Stage Setup", 1);
        scope.addItem("Override in this song", 2);
        scope.setSelectedId(1, juce::dontSendNotification);
        source.setTextWhenNothingSelected("Choose a MIDI source role");
        action.setTitle("Command");
        target.setTitle("Mixer position");
        scope.setTitle("Save mapping in");
        source.setTitle("MIDI source role");
        action.onChange = [this] { cancelLearn(); rebuildTargets(); refresh(); };
        target.onChange = scope.onChange = source.onChange = [this] { cancelLearn(); refresh(); };
        follow.onClick = [this] { cancelLearn(); };
        setButtonRole(learn, ButtonRole::Primary);
        learn.onClick = [this] { arm(); };
        inherit.onClick = [this] { editSong(false); };
        disable.onClick = [this] { editSong(true); };
        remove.onClick = [this] { removeShared(); };
        monitor.onClick = [this] {
            callbacks.showMonitor();
            if (auto* window = findParentComponentOfClass<juce::DialogWindow>())
                window->exitModalState(0);
        };
        readout.setMultiLine(true);
        readout.setReadOnly(true);
        readout.setScrollbarsShown(true);
        readout.setCaretVisible(false);
        status.setJustificationType(juce::Justification::centredLeft);
        for (auto* child : std::initializer_list<juce::Component*>{
            &context, &action, &target, &scope, &source, &follow, &readout,
            &learn, &inherit, &disable, &remove, &monitor, &status})
            addAndMakeVisible(*child);
        StageSetupManager::getInstance().addChangeListener(this);
        rebuildTargets();
        refresh();
        setSize(720, 425);
    }

    ~StageMidiControlsEditor() override {
        cancelLearn();
        StageSetupManager::getInstance().removeChangeListener(this);
    }

    void paint(juce::Graphics& g) override { g.fillAll(ThemeManager::get(Theme::Role::panel)); }

    void resized() override {
        auto area = getLocalBounds().reduced(12);
        context.setBounds(area.removeFromTop(30));
        for (auto* pair : {&action, &scope}) {
            auto row = area.removeFromTop(34).reduced(0, 2);
            pair->setBounds(row.removeFromLeft(row.getWidth() / 2).reduced(2, 0));
            (pair == &action ? target : source).setBounds(row.reduced(2, 0));
        }
        follow.setBounds(area.removeFromTop(27));
        status.setBounds(area.removeFromBottom(40));
        auto buttons = area.removeFromBottom(32);
        const auto width = buttons.getWidth() / 5;
        for (auto* button : {&learn, &inherit, &disable, &remove, &monitor})
            button->setBounds(buttons.removeFromLeft(width).reduced(2, 0));
        readout.setBounds(area.reduced(0, 6));
    }

private:
    StageControl command() const { return static_cast<StageControl>(action.getSelectedId() - 1); }

    int strip() const { return stageAction(command()).needsStrip ? target.getSelectedId() - 1 : -1; }

    void rebuildTargets() {
        const auto previous = target.getSelectedId();
        target.clear(juce::dontSendNotification);
        if (!stageAction(command()).needsStrip) {
            target.setTextWhenNothingSelected("Current song");
            target.setEnabled(false);
            return;
        }
        target.setTextWhenNothingSelected("Choose a mixer position");
        target.setEnabled(true);
        const int first = command() == StageControl::backingPlayPause ? 1 : 0;
        for (int i = first; i < callbacks.stripLimit(); ++i)
            target.addItem("Strip " + juce::String(i) + " / " + callbacks.stripName(i), i + 1);
        if (target.getNumItems() > 0)
            target.setSelectedId(previous > first && previous <= callbacks.stripLimit() ? previous : first + 1,
                                 juce::dontSendNotification);
    }

    static juce::String describes(const StageControlBinding& binding) {
        if (binding.disabled)
            return "Disabled";
        return binding.role + " / " + (binding.gesture == StageGesture::note ? "Note " : "CC ")
            + juce::String(binding.cc) + (binding.channel ? " / ch " + juce::String(binding.channel) : " / omni")
            + (binding.follow ? " / follow" : "")
            + (binding.rawInput ? "" : " / conditioned (legacy)");
    }

    void refresh() {
        auto& manager = StageSetupManager::getInstance();
        const auto setup = manager.getActiveSetup();
        const auto chosen = source.getText().upToFirstOccurrenceOf(" / ", false, false);
        source.clear(juce::dontSendNotification);
        auto id = 1;
        for (const auto& role : setup.bindings) {
            if (role.physicalDeviceName.isEmpty())
                continue;
            source.addItem(role.aliasName + " / " + role.physicalDeviceName, id);
            const bool available = manager.isControlSourceAvailable(role.physicalDeviceName);
            source.setItemEnabled(id, available);
            if (available && (chosen == role.aliasName || source.getSelectedId() == 0))
                source.setSelectedId(id, juce::dontSendNotification);
            ++id;
        }
        const auto song = callbacks.songName();
        context.setText("Setup  " + setup.name + "     Song  " + (song.isEmpty() ? "Untitled" : song),
                        juce::dontSendNotification);
        follow.setVisible(stageAction(command()).allowsFollow);
        const auto overrides = manager.getSongControlOverrides();
        const auto shared = manager.getControl(command(), strip());
        const auto local = std::find_if(overrides.begin(), overrides.end(), [this](const auto& binding) {
            return binding.action == command() && binding.strip == strip();
        });
        const int legacy = callbacks.legacy(command(), strip());
        juce::String text = "Stage Setup  " + (shared ? describes(*shared) : "No shared mapping");
        text += "\nThis song  " + (local != overrides.end() ? describes(*local)
            : legacy >= 0 ? "Legacy CC " + juce::String(legacy) : "Inherits Stage Setup");
        text += "\nEffective  ";
        if (local == overrides.end() && legacy >= 0)
            text += "Legacy song CC " + juce::String(legacy);
        else if (const auto* binding = local != overrides.end() ? &*local : shared ? &*shared : nullptr) {
            const auto devices = manager.resolveDeviceName(StageSetupManager::toAliasToken(binding->role));
            text += describes(*binding);
            if (!binding->disabled)
                text += devices.size() == 1 && manager.isControlSourceAvailable(devices[0])
                    ? " / " + devices[0] : " / source missing or ambiguous";
        } else
            text += "No scoped assignment";
        text += "\n\nActive setup mappings\n";
        for (const auto& binding : setup.controls)
            text += juce::String(stageAction(binding.action).label)
                + (binding.strip >= 0 ? " / Strip " + juce::String(binding.strip) : juce::String{})
                + "  " + describes(binding) + "\n";
        text += "\nSong mappings\n";
        for (const auto& binding : overrides)
            text += juce::String(stageAction(binding.action).label)
                + (binding.strip >= 0 ? " / Strip " + juce::String(binding.strip) : juce::String{})
                + "  " + describes(binding) + "\n";
        readout.setText(text, false);
        const bool targetExists = !stageAction(command()).needsStrip || target.getSelectedId() > 0;
        learn.setEnabled(targetExists && source.getSelectedId() > 0);
        remove.setEnabled(shared.has_value());
        inherit.setEnabled(local != overrides.end() || legacy >= 0);
        inherit.setButtonText(shared ? "Use Stage Setup" : "Clear song mapping");
        disable.setEnabled(targetExists && (local == overrides.end() || !local->disabled));
    }

    void cancelLearn() {
        ++learnGeneration;
        MidiLearnBus::getInstance().disarmIfOwner(this);
        learn.setButtonText("Learn");
    }

    void arm() {
        auto& bus = MidiLearnBus::getInstance();
        if (bus.isArmedForOwner(this)) {
            cancelLearn();
            status.setText("Learn cancelled.", juce::dontSendNotification);
            return;
        }
        auto& manager = StageSetupManager::getInstance();
        const auto role = source.getText().upToFirstOccurrenceOf(" / ", false, false);
        const auto devices = manager.resolveDeviceName(StageSetupManager::toAliasToken(role));
        if (devices.size() != 1 || !manager.isControlSourceAvailable(devices[0]))
            return;
        const auto setupId = manager.getActiveSetupId();
        const auto songGeneration = manager.getSongControlGeneration();
        const bool song = scope.getSelectedId() == 2;
        StageControlBinding binding{command(), strip(), role};
        binding.follow = stageAction(command()).allowsFollow && follow.getToggleState();
        const auto generation = ++learnGeneration;
        juce::Component::SafePointer<StageMidiControlsEditor> safe(this);
        auto finish = [safe, binding, setupId, songGeneration, song, generation, device = devices[0]]
            (int number, int channel, StageGesture gesture) mutable {
            if (safe == nullptr || safe->learnGeneration != generation)
                return;
            safe->cancelLearn();
            auto& m = StageSetupManager::getInstance();
            const auto sources = m.resolveDeviceName(StageSetupManager::toAliasToken(binding.role));
            if (m.getActiveSetupId() != setupId || (song && m.getSongControlGeneration() != songGeneration)
                || !sources.contains(device) || !m.isControlSourceAvailable(device)) {
                safe->status.setText("The setup, song or source changed. Learn again.", juce::dontSendNotification);
                return;
            }
            binding.cc = number;
            binding.channel = channel;
            binding.gesture = gesture;
            const bool ok = song ? m.setSongControl(setupId, binding) : m.setControl(setupId, binding);
            if (ok && song)
                safe->callbacks.clearLegacy(binding.action, binding.strip);
            safe->status.setText(ok ? (song ? "Assigned. Save the song to keep it." : "Saved in Stage Setup.")
                                    : "That gesture conflicts with another scoped mapping.", juce::dontSendNotification);
            safe->refresh();
        };
        MidiLearnBus::Target input;
        input.label = "Stage Setup / " + juce::String(stageAction(command()).label);
        input.stageSource = devices[0];
        const bool continuous = stageAction(command()).continuous;
        input.minimumValue = continuous ? 0 : 64;
        if (!continuous && !binding.follow)
            input.onBindNote = [finish](int note, int channel) mutable { finish(note, channel, StageGesture::note); };
        bus.arm(std::move(input), this, [finish](int cc, int channel) mutable { finish(cc, channel, StageGesture::cc); });
        learn.setButtonText("Cancel Learn");
        status.setText("Send the control from " + devices[0] + ".", juce::dontSendNotification);
    }

    void editSong(bool isDisabled) {
        cancelLearn();
        auto& manager = StageSetupManager::getInstance();
        StageControlBinding binding{command(), strip()};
        binding.disabled = isDisabled;
        if (manager.setSongControl(manager.getActiveSetupId(), binding)) {
            callbacks.clearLegacy(binding.action, binding.strip);
            status.setText("Save the song to keep this change.", juce::dontSendNotification);
            refresh();
        }
    }

    void removeShared() {
        cancelLearn();
        auto& manager = StageSetupManager::getInstance();
        const auto id = manager.getActiveSetupId();
        const StageControlBinding binding{command(), strip()};
        juce::Component::SafePointer<StageMidiControlsEditor> safe(this);
        juce::AlertWindow::showAsync(
            juce::MessageBoxOptions().withTitle("Remove shared mapping")
                .withMessage("This changes the default for every song using the active Stage Setup.")
                .withButton("Remove").withButton("Cancel").withAssociatedComponent(this),
            [safe, id, binding](int result) {
                if (safe != nullptr && result == 1 &&
                    StageSetupManager::getInstance().setControl(id, binding))
                    safe->refresh();
            });
    }

    void changeListenerCallback(juce::ChangeBroadcaster*) override {
        rebuildTargets();
        refresh();
    }

    Callbacks callbacks;
    juce::Label context, status;
    juce::ComboBox action, target, scope, source;
    juce::ToggleButton follow{"Click follows CC value"};
    juce::TextEditor readout;
    juce::TextButton learn{"Learn"}, inherit{"Use Stage Setup"}, disable{"Disable in song"},
        remove{"Remove shared"}, monitor{"MIDI monitor"};
    unsigned learnGeneration = 0;
};

} // namespace Fanfare
