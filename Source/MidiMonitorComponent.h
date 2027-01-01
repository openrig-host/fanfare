#pragma once

#include <JuceHeader.h>
#include "I18n.h"
#include "BoutiqueLookAndFeel.h"
#include "ButtonRoles.h"
#include "ControllerProfile.h"
#include "MidiLearnBus.h"
#include "SetupMidiTriggers.h"
#include "ThemeManager.h"
#include "FanfareConstants.h"

class MidiMonitorComponent : public juce::Component, public juce::Timer {
public:
  struct MidiEvent {
    juce::String text, routing, chartNoteAction;
    int channel = 0;
    juce::Colour colour;
    juce::int64 timestamp = 0;
    bool isNoteOn = false;
    int noteNumber = -1;
    int velocity = 0;
    int ccNumber = -1;
    int ccValue = 0;
  };

  MidiMonitorComponent() {
    startTimer(30);
    setInterceptsMouseClicks(false, true);
    addChildComponent(clearChartNote);
    clearChartNote.onClick = [this] { confirmClearChartNote(); };
  }

  ~MidiMonitorComponent() override { stopTimer(); }

  void addMidiMessage(const juce::MidiMessage& msg, const juce::String& source = {},
                      const juce::String& route = {}, const juce::MidiMessage* raw = nullptr,
                      const juce::String& chartNoteAction = {}) {
    const auto describe = [](const juce::MidiMessage& m) -> juce::String {
      if (m.isNoteOn() || m.isNoteOff())
        return juce::String(m.isNoteOn() ? "Note On " : "Note Off ")
            + juce::MidiMessage::getMidiNoteName(m.getNoteNumber(), true, true, 4)
            + " (" + juce::String(m.getNoteNumber()) + ")"
            + (m.isNoteOn() ? "  vel " + juce::String(m.getVelocity()) : juce::String{});
      if (m.isController())
        return "CC " + juce::String(m.getControllerNumber()) + "  value " + juce::String(m.getControllerValue());
      if (m.isProgramChange())
        return "PC " + juce::String(m.getProgramChangeNumber() + 1);
      if (m.isPitchWheel())
        return "Pitch bend " + juce::String(m.getPitchWheelValue());
      if (m.isChannelPressure())
        return "Channel pressure " + juce::String(m.getChannelPressureValue());
      if (m.isAftertouch())
        return "Poly pressure " + juce::String(m.getNoteNumber()) + "  value "
            + juce::String(m.getAfterTouchValue());
      if (m.isSysEx()) return "SysEx / " + juce::String(m.getSysExDataSize()) + " bytes";
      return m.getDescription();
    };
    const auto withChannel = [&](const juce::MidiMessage& m) {
      return describe(m) + (m.getChannel() > 0 ? "  ch " + juce::String(m.getChannel()) : juce::String{});
    };
    MidiEvent ev;
    ev.text = withChannel(msg);
    if (raw && withChannel(*raw) != ev.text)
      ev.text = withChannel(*raw) + " -> " + ev.text;
    ev.chartNoteAction = chartNoteAction;
    ev.channel = msg.getChannel();
    ev.routing = source + (source.isNotEmpty() && route.isNotEmpty() ? " / " : "") + route;
    ev.timestamp = juce::Time::getCurrentTime().toMilliseconds();
    ev.colour = ThemeManager::get(msg.isNoteOn() ? Theme::Role::midiNote
        : msg.isController() ? Theme::Role::midiCC : Theme::Role::midiOther);
    ev.isNoteOn = msg.isNoteOn();
    ev.noteNumber = msg.isNoteOnOrOff() ? msg.getNoteNumber() : -1;
    ev.velocity = msg.isNoteOn() ? msg.getVelocity() : 0;
    ev.ccNumber = msg.isController() ? msg.getControllerNumber() : -1;
    ev.ccValue = msg.isController() ? msg.getControllerValue() : 0;
    pushEvent(ev);
  }

  void resized() override {
    clearChartNote.setBounds(getLocalBounds().reduced(12, 4).removeFromTop(26));
  }

  void paint(juce::Graphics &g) override {
    const auto &t = ThemeManager::getInstance().active();
    Fanfare::ModalFrame::paintRecessedWell(g, getLocalBounds().toFloat().reduced(4.0f, 0.0f), 2.5f);

    int rowH = 18;
    int topOffset = clearChartNote.isVisible() ? 34 : 4;

    // CC-learn banner (zero emoji)
    if (armedLabelNow.isNotEmpty()) {
      g.setColour(t.midiArm);
      g.setFont(BoutiqueLookAndFeel::condensedFont(12.5f, 0.06f));
      g.drawText(TR_ID("drawtext:757f809c", "LEARNING: ") + armedLabelNow.toUpperCase(), 12, topOffset, getWidth() - 24, rowH,
                 juce::Justification::centredLeft, false);
      topOffset += rowH;
    } else if (lastCap.ccNum >= 0 &&
               juce::Time::getCurrentTime().toMilliseconds() - lastCap.timestamp < 2500) {
      g.setColour(t.foh);
      g.setFont(BoutiqueLookAndFeel::condensedFont(12.5f, 0.06f));
      g.drawText(TR_ID("drawtext:9654a6b4", "BOUND: ") + lastCap.label + " -> CC" + juce::String(lastCap.ccNum),
                 12, topOffset, getWidth() - 24, rowH, juce::Justification::centredLeft, false);
      topOffset += rowH;
    }

    const int eventHeight = rowH * 2 + 2;
    const int visibleRows = (getHeight() - topOffset - 4) / eventHeight;
    juce::GenericScopedLock<juce::CriticalSection> sl(lock);
    if (displayEvents.empty() && armedLabelNow.isEmpty()) {
      g.setColour(t.textFaint);
      g.setFont(BoutiqueLookAndFeel::uiFont(12.5f, false));
      g.drawText(TR_ID("drawtext:000f92ee", "Waiting for MIDI input..."), getLocalBounds().reduced(12),
                 juce::Justification::centred, false);
      return;
    }
    for (int i = 0; i < visibleRows && i < static_cast<int>(displayEvents.size()); ++i) {
      const auto& event = displayEvents[static_cast<size_t>(i)];
      juce::Rectangle<int> row(12, topOffset + i * eventHeight, getWidth() - 24, eventHeight);
      g.setColour(event.colour);
      g.setFont(BoutiqueLookAndFeel::monoFont(11.5f, false));
      g.drawText(event.text, row.removeFromTop(rowH), juce::Justification::centredLeft, true);
      g.setColour(t.textDim);
      g.setFont(BoutiqueLookAndFeel::uiFont(11.0f, false));
      g.drawText(event.routing, row, juce::Justification::centredLeft, true);
    }
  }

  void timerCallback() override {
    bool changed = false;
    {
      juce::GenericScopedLock<juce::CriticalSection> sl(lock);
      if (!pendingEvents.empty()) {
        for (const auto& event : pendingEvents)
          if (event.chartNoteAction.isNotEmpty())
            lastChartNote = event;
        displayEvents.insert(displayEvents.begin(), pendingEvents.begin(), pendingEvents.end());
        pendingEvents.clear();

        while (displayEvents.size() > 50)
          displayEvents.pop_back();
        changed = true;
      }

    }

    {
      auto &bus = Fanfare::MidiLearnBus::getInstance();
      juce::String newArmed = bus.armedLabel();
      auto newCap = bus.lastCapture();
      const juce::int64 nowMs = juce::Time::getCurrentTime().toMilliseconds();
      const bool boundBannerVisible =
          newArmed.isEmpty() && newCap.ccNum >= 0 && (nowMs - newCap.timestamp < 2500);
      if (newArmed != armedLabelNow ||
          newCap.ccNum != lastCap.ccNum ||
          newCap.timestamp != lastCap.timestamp ||
          boundBannerVisible ||
          wasBoundBannerVisible != boundBannerVisible) {
        changed = true;
      }
      armedLabelNow = newArmed;
      lastCap = newCap;
      wasBoundBannerVisible = boundBannerVisible;
    }

    const bool canClear = chartNoteStillAssigned(lastChartNote);
    if (clearChartNote.isVisible() != canClear) {
      clearChartNote.setVisible(canClear);
      changed = true;
    }
    if (canClear)
      clearChartNote.setButtonText("Clear chart note " + juce::String(lastChartNote.noteNumber));
    if (changed)
      repaint();
  }

  juce::CriticalSection &getLock() { return lock; }

private:
  static bool chartNoteStillAssigned(const MidiEvent& event) {
    if (event.chartNoteAction.isEmpty())
      return false;
    const auto key = SetupMidiTriggers::notepadNoteKey(event.chartNoteAction);
    const auto binding = SetupMidiTriggers::getInstance().getTrigger(key);
    return binding.number == event.noteNumber && (binding.channel == 0 || binding.channel == event.channel);
  }

  void confirmClearChartNote() {
    const auto event = lastChartNote;
    if (!chartNoteStillAssigned(event))
      return;
    const auto action = event.chartNoteAction.fromFirstOccurrenceOf("__fanfare_", false, false)
        .replaceCharacter('_', ' ').trim();
    juce::Component::SafePointer<MidiMonitorComponent> safe(this);
    juce::AlertWindow::showAsync(juce::MessageBoxOptions()
        .withTitle("Clear chart note binding")
        .withMessage("Remove MIDI note " + juce::String(event.noteNumber)
                     + " from " + action + "? The CC binding stays assigned.")
        .withButton("Clear note").withButton("Cancel").withAssociatedComponent(this),
        [safe, event](int result) {
          if (safe != nullptr && result == 1 && chartNoteStillAssigned(event))
            SetupMidiTriggers::getInstance().clearTrigger(SetupMidiTriggers::notepadNoteKey(event.chartNoteAction));
        });
  }

  MidiEvent lastChartNote;
  juce::TextButton clearChartNote;
  void pushEvent(const MidiEvent &ev) {
    juce::GenericScopedLock<juce::CriticalSection> sl(lock);
    if (pendingEvents.size() < 128)
      pendingEvents.push_back(ev);
  }

  juce::CriticalSection lock;
  std::vector<MidiEvent> pendingEvents;
  std::vector<MidiEvent> displayEvents;

  juce::String armedLabelNow;
  Fanfare::MidiLearnBus::Capture lastCap;
  bool wasBoundBannerVisible = false;

  JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MidiMonitorComponent)
};
