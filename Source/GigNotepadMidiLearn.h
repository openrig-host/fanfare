#pragma once

#include "MidiLearnBus.h"
#include "I18n.h"
#include "SetupMidiTriggers.h"

namespace Fanfare {

inline juce::String notepadMidiTooltip(const char* key, const juce::String& description) {
    auto& bindings = SetupMidiTriggers::getInstance();
    juce::StringArray controls;
    const auto cc = bindings.getTrigger(key);
    const auto note = bindings.getTrigger(SetupMidiTriggers::notepadNoteKey(key));
    if (cc.number >= 0)
        controls.add(cc.toString());
    if (note.number >= 0)
        controls.add(note.toString() + ", ch " + juce::String(note.channel));
    return description + (controls.isEmpty() ? "" : " (" + controls.joinIntoString("; ") + ")");
}

inline void learnNotepadMidi(juce::Button& button, const char* key,
                            const juce::String& label, const juce::String& tooltip) {
    juce::Component::SafePointer<juce::Button> safeButton(&button);
    auto bind = [safeButton, key, tooltip](int number, int channel, bool isNote) {
        if (safeButton == nullptr)
            return;
        SetupMidiTrigger trigger;
        trigger.isProgramChange = false;
        trigger.isNoteOn = isNote;
        trigger.number = number;
        trigger.channel = channel;
        SetupMidiTriggers::getInstance().setTrigger(
            isNote ? SetupMidiTriggers::notepadNoteKey(key) : juce::String(key), trigger);
        safeButton->setTooltip(notepadMidiTooltip(key, tooltip));
    };
    MidiLearnBus::Target target;
    target.label = label;
    target.targetId = key;
    target.minimumValue = SetupMidiTriggers::kCcPressValue;
    target.onBind = [bind](int cc) { bind(cc, 0, false); };
    target.onBindNote = [bind](int note, int channel) { bind(note, channel, true); };
    MidiLearnBus::getInstance().arm(std::move(target), &button);
}

inline void showNotepadMidiMenu(juce::Button& button, const char* key,
                               const juce::String& label, const juce::String& tooltip) {
    auto& bindings = SetupMidiTriggers::getInstance();
    juce::PopupMenu menu;
    menu.addItem(1, TR_ID("menu:5e48a0a8", "Learn MIDI"));
    menu.addItem(2, TR_ID("menu:6862204b", "Clear CC binding"), bindings.getTrigger(key).number >= 0);
    menu.addItem(3, TR_ID("menu:90ec8caa", "Clear note binding"), bindings.getTrigger(SetupMidiTriggers::notepadNoteKey(key)).number >= 0);
    juce::Component::SafePointer<juce::Button> safeButton(&button);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&button),
        [safeButton, key, label, tooltip](int choice) {
            if (safeButton == nullptr)
                return;
            if (choice == 1) {
                learnNotepadMidi(*safeButton, key, label, tooltip);
            } else if (choice == 2 || choice == 3) {
                SetupMidiTriggers::getInstance().clearTrigger(
                    choice == 3 ? SetupMidiTriggers::notepadNoteKey(key) : juce::String(key));
                safeButton->setTooltip(notepadMidiTooltip(key, tooltip));
            }
        });
}

} // namespace Fanfare
