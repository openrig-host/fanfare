#include "RackSlotComponent.h"
#include "I18n.h"
#include "StageSetupManager.h"
#include "ButtonRoles.h"
#include "ThemeManager.h"
#include "Logger.h"
#include "IMidiNoteLearner.h"
#include "MainComponent.h"

namespace {
juce::String midiNoteName(double v) {
  static const char *names[] = {"C",  "C#", "D",  "D#", "E",  "F",
                                "F#", "G",  "G#", "A",  "A#", "B"};
  int n = juce::jlimit(0, 127, (int)v);
  return juce::String(names[n % 12]) + juce::String(n / 12 - 1);
}

bool isBlackKey(int note) {
  int n = note % 12;
  return (n == 1 || n == 3 || n == 6 || n == 8 || n == 10);
}

juce::Colour resolveStripCategoryColor(const RackSlot &slot, int slotIndex,
                                       bool isMonitorIn, bool isAccordion,
                                       bool isReturn) {
  juce::Colour c = slot.getChannelColor();
  if (c == juce::Colour(0xff2a2a2a)) {
    if (isMonitorIn)
      return ThemeManager::get(Theme::Role::catMonitor);
    if (isAccordion)
      return ThemeManager::get(Theme::Role::catAccordion);
    if (isReturn)
      return ThemeManager::get(Theme::Role::catReturn);
    if (slotIndex == 1 || slot.getName().containsIgnoreCase("CK88") ||
        slot.getName().containsIgnoreCase("RD88") ||
        slot.getName().containsIgnoreCase("Keyboard"))
      return ThemeManager::get(Theme::Role::catKeyboard);
    return ThemeManager::get(Theme::Role::catDefault);
  }
  return c;
}

// Per-instrument layer config: enable, level, and key range. Bound live to the
// slot's ChainSlotSettings. Implements IMidiNoteLearner so MainComponent can
// route incoming MIDI notes to it for range learning.
class PluginStackConfigComp : public juce::Component,
                              public juce::Timer,
                              public IMidiNoteLearner {
public:
  PluginStackConfigComp(RackSlot &s, int chainIdx) : slot(s), idx(chainIdx) {
    auto &cs = slot.getChainSlotSettings(idx);

    const juce::String layerTitle = slot.getPluginName(idx);
    enableBtn.setButtonText(layerTitle.isNotEmpty()
                                ? ("ENABLED  —  " + layerTitle)
                                : ("ENABLED  (SLOT " + juce::String(idx + 1) + ")"));
    enableBtn.setClickingTogglesState(true);
    enableBtn.setToggleState(cs.enabled.load(), juce::dontSendNotification);
    enableBtn.onClick = [this] {
      slot.getChainSlotSettings(idx).enabled.store(enableBtn.getToggleState());
    };
    addAndMakeVisible(enableBtn);

    levelSlider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    levelSlider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 52, 16);
    levelSlider.setRange(0.0, 1.5, 0.01);
    levelSlider.setValue(cs.level.load(), juce::dontSendNotification);
    levelSlider.textFromValueFunction = [](double v) { return juce::String(v, 2); };
    levelSlider.onValueChange = [this] {
      slot.getChainSlotSettings(idx).level.store((float)levelSlider.getValue());
    };
    addAndMakeVisible(levelSlider);

    levelLabel.setText(TR_ID("label:7c97d009", "LAYER LEVEL"), juce::dontSendNotification);
    levelLabel.setFont(BoutiqueLookAndFeel::condensedFont(11.0f, 0.06f));
    levelLabel.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::engrave));
    levelLabel.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(levelLabel);

    lowNote = cs.lowNote.load();
    highNote = cs.highNote.load();

    // Start in learn mode automatically
    learning = true;
    learnedLow = -1;
    learnedHigh = -1;
    startTimerHz(20);

    doneBtn.setButtonText("DONE");
    Fanfare::setButtonRole(doneBtn, Fanfare::ButtonRole::Primary);
    doneBtn.onClick = [this] {
      if (auto *co = findParentComponentOfClass<juce::CallOutBox>())
        co->dismiss();
    };
    addAndMakeVisible(doneBtn);

    resetBtn.setButtonText("RESET");
    Fanfare::setButtonRole(resetBtn, Fanfare::ButtonRole::Danger);
    resetBtn.onClick = [this] {
      learnedLow = -1;
      learnedHigh = -1;
      lowNote = 0;
      highNote = 127;
      auto &cs2 = slot.getChainSlotSettings(idx);
      cs2.lowNote.store(0);
      cs2.highNote.store(127);
      repaint();
    };
    addAndMakeVisible(resetBtn);

    setSize(380, 250);
  }

  ~PluginStackConfigComp() override { stopTimer(); }

  void resized() override {
    auto b = getLocalBounds().reduced(10);
    enableBtn.setBounds(b.removeFromTop(24));
    b.removeFromTop(4);
    levelLabel.setBounds(b.removeFromTop(14));
    levelSlider.setBounds(b.removeFromTop(58));
    b.removeFromTop(4);

    auto btnRow = b.removeFromBottom(28);
    int bw = btnRow.getWidth() / 2;
    doneBtn.setBounds(btnRow.removeFromLeft(bw).reduced(2));
    resetBtn.setBounds(btnRow.reduced(2));

    b.removeFromBottom(4);
    keyboardArea = b;
  }

  void paint(juce::Graphics &g) override {
    g.fillAll(ThemeManager::get(Theme::Role::panel));

    auto titleArea = keyboardArea.withHeight(16).translated(0, -2);
    g.setColour(ThemeManager::get(Theme::Role::foh));
    g.setFont(BoutiqueLookAndFeel::condensedFont(12.0f, 0.06f));
    g.drawText(TR_ID("drawtext:b86b7eee", "PLAY NOTES TO SET RANGE"), titleArea, juce::Justification::centred);

    g.setColour(ThemeManager::get(Theme::Role::textDim));
    g.setFont(BoutiqueLookAndFeel::monoFont(11.0f, true));
    g.drawText(TR_ID("drawtext:62571a03", "LOW: ") + midiNoteName(lowNote), keyboardArea.getX(), keyboardArea.getY() - 2,
               88, 16, juce::Justification::left);
    g.drawText(TR_ID("drawtext:d528ff5b", "HIGH: ") + midiNoteName(highNote), keyboardArea.getRight() - 88, keyboardArea.getY() - 2,
               88, 16, juce::Justification::right);

    auto kbArea = keyboardArea.toFloat().withTrimmedTop(16.0f);
    drawKeyboard(g, kbArea);
    drawRangeOverlay(g, kbArea);
  }

  void mouseDown(const juce::MouseEvent &e) override {
    auto kbArea = keyboardArea.toFloat().withTrimmedTop(16.0f);
    if (kbArea.contains(e.position)) {
      learnedLow = -1;
      learnedHigh = -1;
      updateNoteFromMouse(e.position, kbArea);
    }
  }

  void mouseDrag(const juce::MouseEvent &e) override {
    auto kbArea = keyboardArea.toFloat().withTrimmedTop(16.0f);
    if (kbArea.contains(e.position)) {
      updateNoteFromMouse(e.position, kbArea);
    }
  }

  void handleMidiNote(int noteNumber) override {
    if (!learning)
      return;

    if (learnedLow < 0) {
      learnedLow = noteNumber;
      learnedHigh = noteNumber;
    } else {
      learnedLow = std::min(learnedLow, noteNumber);
      learnedHigh = std::max(learnedHigh, noteNumber);
    }

    lowNote = learnedLow;
    highNote = learnedHigh;
    auto &cs = slot.getChainSlotSettings(idx);
    cs.lowNote.store(lowNote);
    cs.highNote.store(highNote);
    slot.syncStripNoteRangeFromLayers();
    if (learnedLow != learnedHigh)
      learning = false;
    repaint();
  }

  bool isLearning() const override { return learning; }

private:
  RackSlot &slot;
  int idx;
  int lowNote = 0;
  int highNote = 127;
  bool learning = true;
  int learnedLow = -1;
  int learnedHigh = -1;

  juce::ToggleButton enableBtn;
  juce::Slider levelSlider;
  juce::Label levelLabel;
  juce::TextButton doneBtn, resetBtn;
  juce::Rectangle<int> keyboardArea;

  void timerCallback() override { repaint(); }

  void drawKeyboard(juce::Graphics &g, juce::Rectangle<float> area) {
    float noteWidth = area.getWidth() / 128.0f;
    for (int i = 0; i < 128; ++i) {
      if (!isBlackKey(i)) {
        juce::Rectangle<float> noteRect(area.getX() + i * noteWidth, area.getY(),
                                        noteWidth, area.getHeight());
        g.setColour(juce::Colour(0xFFE8E6DE));
        g.fillRect(noteRect.reduced(0.3f));
        if (i % 12 == 0) {
          g.setColour(juce::Colour(0xFF454A4F));
          g.setFont(8.0f);
          g.drawText("C" + juce::String(i / 12 - 1), noteRect,
                     juce::Justification::centredBottom);
        }
      }
    }
    for (int i = 0; i < 128; ++i) {
      if (isBlackKey(i)) {
        juce::Rectangle<float> noteRect(area.getX() + i * noteWidth,
                                        area.getY(), noteWidth,
                                        area.getHeight() * 0.6f);
        g.setColour(juce::Colour(0xFF1A1E21));
        g.fillRect(noteRect);
      }
    }
  }

  void drawRangeOverlay(juce::Graphics &g, juce::Rectangle<float> area) {
    float noteWidth = area.getWidth() / 128.0f;
    float x1 = area.getX() + lowNote * noteWidth;
    float x2 = area.getX() + (highNote + 1) * noteWidth;

    g.setColour(ThemeManager::get(Theme::Role::sunken).withAlpha(0.72f));
    g.fillRect(area.withWidth(x1 - area.getX()));
    g.fillRect(area.withX(x2).withWidth(area.getRight() - x2));

    g.setColour(ThemeManager::get(Theme::Role::foh).withAlpha(0.34f));
    g.fillRect(juce::Rectangle<float>(x1, area.getY(), x2 - x1, area.getHeight()));

    g.setColour(ThemeManager::get(Theme::Role::foh));
    g.drawVerticalLine((int)x1, area.getY() - 2, area.getBottom() + 2);
    g.drawVerticalLine((int)x2, area.getY() - 2, area.getBottom() + 2);
  }

  void updateNoteFromMouse(juce::Point<float> p, juce::Rectangle<float> area) {
    float normalizedX = (p.getX() - area.getX()) / area.getWidth();
    int note = juce::jlimit(0, 127, (int)(normalizedX * 128.0f));

    if (std::abs(note - lowNote) < std::abs(note - highNote)) {
      lowNote = note;
    } else {
      highNote = note;
    }

    int actualLow = std::min(lowNote, highNote);
    int actualHigh = std::max(lowNote, highNote);
    lowNote = actualLow;
    highNote = actualHigh;

    auto &cs = slot.getChainSlotSettings(idx);
    cs.lowNote.store(actualLow);
    cs.highNote.store(actualHigh);
    slot.syncStripNoteRangeFromLayers();
    repaint();
  }
};

// Channel Setup Drawer (gear icon on Studio nameplate):
// Source, Output Target, and per-layer level / MIDI channel / enable controls.
class ChannelSetupDrawerComp : public juce::Component {
public:
  ChannelSetupDrawerComp(RackSlot &s, int slotIdx, juce::ComboBox &inSel,
                         juce::ComboBox &outSel, bool isReturnStrip,
                         std::function<void()> onOpenDyn,
                         std::function<void()> onChanged)
      : slot(s), inputSel(inSel), outputSel(outSel), isReturn(isReturnStrip),
        openDynCb(std::move(onOpenDyn)), changedCb(std::move(onChanged)) {
    const auto &t = ThemeManager::getInstance().active();

    titleLbl.setText(TR_ID("label:3819a4b1", "CHANNEL SETUP - STRIP ") +
                         (slotIdx == 0 ? juce::String("M") : juce::String(slotIdx)),
                     juce::dontSendNotification);
    titleLbl.setFont(BoutiqueLookAndFeel::condensedFont(12.0f, 0.08f));
    titleLbl.setColour(juce::Label::textColourId, t.textDim);
    addAndMakeVisible(titleLbl);

    sourceLbl.setText(TR_ID("label:ce2867a1", "AUDIO IN"), juce::dontSendNotification);
    sourceLbl.setFont(BoutiqueLookAndFeel::condensedFont(10.0f, 0.08f));
    sourceLbl.setColour(juce::Label::textColourId, t.textFaint);
    addAndMakeVisible(sourceLbl);

    for (int i = 0; i < inputSel.getNumItems(); ++i)
      sourceCombo.addItem(inputSel.getItemText(i), inputSel.getItemId(i));
    sourceCombo.setSelectedId(inputSel.getSelectedId(), juce::dontSendNotification);
    sourceCombo.onChange = [this] {
      inputSel.setSelectedId(sourceCombo.getSelectedId(), juce::sendNotification);
      if (changedCb) changedCb();
    };
    addAndMakeVisible(sourceCombo);

    midiInLbl.setText(TR_ID("label:27d7840b", "MIDI IN"), juce::dontSendNotification);
    midiInLbl.setFont(BoutiqueLookAndFeel::condensedFont(10.0f, 0.08f));
    midiInLbl.setColour(juce::Label::textColourId, t.textFaint);
    addAndMakeVisible(midiInLbl);

    Fanfare::setButtonRole(midiInBtn, Fanfare::ButtonRole::Standard);
    midiInBtn.onClick = [this] { showMidiInputMenu(); };
    addAndMakeVisible(midiInBtn);
    refreshMidiInButtonText();

    sharedSustainToggle.setButtonText(TR_ID("button:f837aebb", "Accept sustain (CC64) from any keyboard"));
    sharedSustainToggle.setToggleState(slot.isSharedSustainEnabled(),
                                       juce::dontSendNotification);
    sharedSustainToggle.setTooltip(
        "OFF (default): Only sustain pedals plugged into the MIDI keyboard(s) selected above "
        "will sustain this strip, keeping each keyboard isolated (e.g. pedaling piano on your "
        "bottom board will not sustain a lead on your top board).\n\n"
        "ON: Any sustain pedal plugged into any connected keyboard will hold notes on this "
        "strip, without routing notes from other keyboards here. Useful when you bring one "
        "sustain pedal on your bottom board and want it to also hold pads or strings on a top "
        "board.\n\n"
        "If multiple sustain pedals feed this strip, Fanfare OR-merges them so lifting one "
        "pedal will not drop a chord held by another.");
    sharedSustainToggle.onClick = [this] {
      slot.setSharedSustain(sharedSustainToggle.getToggleState());
      if (changedCb) changedCb();
    };
    addAndMakeVisible(sharedSustainToggle);

    if (!isReturn) {
      outputLbl.setText(TR_ID("label:1f648b02", "AUDIO OUT"), juce::dontSendNotification);
      outputLbl.setFont(BoutiqueLookAndFeel::condensedFont(10.0f, 0.08f));
      outputLbl.setColour(juce::Label::textColourId, t.textFaint);
      addAndMakeVisible(outputLbl);

      for (int i = 0; i < outputSel.getNumItems(); ++i)
        outputCombo.addItem(outputSel.getItemText(i), outputSel.getItemId(i));
      outputCombo.setSelectedId(outputSel.getSelectedId(), juce::dontSendNotification);
      outputCombo.onChange = [this] {
        outputSel.setSelectedId(outputCombo.getSelectedId(), juce::sendNotification);
        if (changedCb) changedCb();
      };
      addAndMakeVisible(outputCombo);
    }

    layersLbl.setText(TR("LAYERS") + juce::String::fromUTF8(" \xc2\xb7 ") + TR("MIDI CHANNEL (DEFAULT \"STRIP\")"),
                      juce::dontSendNotification);
    layersLbl.setFont(BoutiqueLookAndFeel::condensedFont(10.0f, 0.08f));
    layersLbl.setColour(juce::Label::textColourId, t.textFaint);
    addAndMakeVisible(layersLbl);

    const juce::Colour layerCols[kNumLayers] = { t.catKeyboard, t.accent, t.foh, t.iem };
    for (int i = 0; i < kNumLayers; ++i) {
      auto &r = rows[i];
      auto &cs = slot.getChainSlotSettings(i);
      juce::String nm = slot.getPluginName(i);
      if (nm.isEmpty() && slot.isChainSlotMidiOut(i))
        nm = "MIDI: " + slot.getChainSlotMidiOutName(i);

      r.color = layerCols[i];
      r.nameLbl.setText(nm.isEmpty() ? juce::String::fromUTF8("\xe2\x80\x94 empty \xe2\x80\x94") : nm,
                        juce::dontSendNotification);
      r.nameLbl.setFont(BoutiqueLookAndFeel::uiFont(11.0f, nm.isNotEmpty()));
      r.nameLbl.setColour(juce::Label::textColourId, nm.isNotEmpty() ? t.text : t.textFaint);
      addAndMakeVisible(r.nameLbl);

      juce::String rng = nm.isEmpty()
          ? ""
          : (midiNoteName(cs.lowNote.load()) + "-" + midiNoteName(cs.highNote.load()));
      r.rangeLbl.setText(rng, juce::dontSendNotification);
      r.rangeLbl.setFont(BoutiqueLookAndFeel::monoFont(9.5f, false));
      r.rangeLbl.setColour(juce::Label::textColourId, t.textDim);
      addAndMakeVisible(r.rangeLbl);

      r.lvlSlider.setSliderStyle(juce::Slider::LinearHorizontal);
      r.lvlSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
      r.lvlSlider.setRange(0.0, 1.5, 0.01);
      r.lvlSlider.setValue(cs.level.load(), juce::dontSendNotification);
      r.lvlSlider.onValueChange = [this, i] {
        slot.getChainSlotSettings(i).level.store((float)rows[i].lvlSlider.getValue());
        if (changedCb) changedCb();
      };
      addAndMakeVisible(r.lvlSlider);

      r.chCombo.addItem(TR_ID("menu:3192fdbb", "Strip"), 1);
      for (int ch = 1; ch <= 16; ++ch)
        r.chCombo.addItem(juce::String(ch), ch + 1);
      int curCh = juce::jlimit(0, 16, cs.midiChannel.load());
      r.chCombo.setSelectedId(curCh + 1, juce::dontSendNotification);
      r.chCombo.setTooltip(TR_ID("tooltip:5ea123fb", "MIDI channel: Strip or 1-16"));
      r.chCombo.onChange = [this, i] {
        int sel = rows[i].chCombo.getSelectedId() - 1;
        slot.getChainSlotSettings(i).midiChannel.store(juce::jlimit(0, 16, sel));
        if (changedCb) changedCb();
      };
      addAndMakeVisible(r.chCombo);

      r.enableBtn.setButtonText(cs.enabled.load() ? "ON" : "OFF");
      r.enableBtn.setClickingTogglesState(true);
      r.enableBtn.setToggleState(cs.enabled.load(), juce::dontSendNotification);
      Fanfare::setButtonRole(r.enableBtn, cs.enabled.load() ? Fanfare::ButtonRole::Primary
                                                            : Fanfare::ButtonRole::Subtle);
      r.enableBtn.onClick = [this, i] {
        bool on = rows[i].enableBtn.getToggleState();
        slot.getChainSlotSettings(i).enabled.store(on);
        rows[i].enableBtn.setButtonText(on ? "ON" : "OFF");
        Fanfare::setButtonRole(rows[i].enableBtn, on ? Fanfare::ButtonRole::Primary
                                                     : Fanfare::ButtonRole::Subtle);
        if (changedCb) changedCb();
      };
      addAndMakeVisible(r.enableBtn);
    }

    if (!isReturn) {
      dynBtn.setButtonText(TR_ID("button:ccf60de1", "Open DYN"));
      Fanfare::setButtonRole(dynBtn, Fanfare::ButtonRole::Standard);
      dynBtn.onClick = [this] {
        auto cb = openDynCb;
        if (auto *co = findParentComponentOfClass<juce::CallOutBox>())
          co->dismiss();
        if (cb) cb();
      };
      addAndMakeVisible(dynBtn);
    }

    doneBtn.setButtonText("Done");
    Fanfare::setButtonRole(doneBtn, Fanfare::ButtonRole::Primary);
    doneBtn.onClick = [this] {
      if (auto *co = findParentComponentOfClass<juce::CallOutBox>())
        co->dismiss();
    };
    addAndMakeVisible(doneBtn);

    setSize(336, (isReturn ? 340 : 390) + (kNumLayers - 3) * 32);
  }

  void paint(juce::Graphics &g) override {
    const auto &t = ThemeManager::getInstance().active();
    g.fillAll(t.raised);
    for (int i = 0; i < kNumLayers; ++i) {
      if (!rowBounds[i].isEmpty()) {
        g.setColour(t.panelAlt);
        g.fillRoundedRectangle(rowBounds[i].toFloat(), 3.0f);
        g.setColour(t.border);
        g.drawRoundedRectangle(rowBounds[i].toFloat(), 3.0f, 1.0f);
        g.setColour(rows[i].color);
        g.fillEllipse((float)rowBounds[i].getX() + 6.0f,
                      (float)rowBounds[i].getCentreY() - 4.0f, 8.0f, 8.0f);
      }
    }
  }

  void resized() override {
    auto b = getLocalBounds().reduced(10);
    titleLbl.setBounds(b.removeFromTop(18));
    b.removeFromTop(6);

    sourceLbl.setBounds(b.removeFromTop(14));
    sourceCombo.setBounds(b.removeFromTop(24));
    b.removeFromTop(6);

    if (!isReturn) {
      outputLbl.setBounds(b.removeFromTop(14));
      outputCombo.setBounds(b.removeFromTop(24));
      b.removeFromTop(6);
    }

    midiInLbl.setBounds(b.removeFromTop(14));
    midiInBtn.setBounds(b.removeFromTop(24));
    b.removeFromTop(3);
    sharedSustainToggle.setBounds(b.removeFromTop(22));
    b.removeFromTop(6);

    layersLbl.setBounds(b.removeFromTop(14));
    b.removeFromTop(4);

    auto btnRow = b.removeFromBottom(28);
    if (!isReturn) {
      int half = btnRow.getWidth() / 2;
      dynBtn.setBounds(btnRow.removeFromLeft(half).reduced(2, 0));
      doneBtn.setBounds(btnRow.reduced(2, 0));
    } else {
      doneBtn.setBounds(btnRow);
    }
    b.removeFromBottom(8);

    for (int i = 0; i < kNumLayers; ++i) {
      auto row = b.removeFromTop(28);
      rowBounds[i] = row;
      auto inner = row.reduced(4, 3);
      inner.removeFromLeft(14); // color dot
      rows[i].enableBtn.setBounds(inner.removeFromRight(32));
      inner.removeFromRight(4);
      rows[i].chCombo.setBounds(inner.removeFromRight(56));
      inner.removeFromRight(4);
      rows[i].lvlSlider.setBounds(inner.removeFromRight(58));
      inner.removeFromRight(4);
      rows[i].rangeLbl.setBounds(inner.removeFromRight(50));
      rows[i].nameLbl.setBounds(inner);
      b.removeFromTop(4);
    }
  }

private:
  RackSlot &slot;
  juce::ComboBox &inputSel;
  juce::ComboBox &outputSel;
  bool isReturn = false;
  std::function<void()> openDynCb;
  std::function<void()> changedCb;

  juce::Label titleLbl, sourceLbl, midiInLbl, outputLbl, layersLbl;
  juce::ComboBox sourceCombo, outputCombo;
  juce::TextButton midiInBtn;
  juce::ToggleButton sharedSustainToggle;

  void refreshMidiInButtonText() {
    const auto devs = slot.getMidiInputDevices();
    const auto &stageMgr = Fanfare::StageSetupManager::getInstance();
    bool anyUnresolved = false;
    for (const auto &d : devs) {
      if (stageMgr.isUnresolvedAlias(d)) {
        anyUnresolved = true;
        break;
      }
    }
    if (devs.isEmpty()) {
      midiInBtn.setButtonText(TR_ID("button:6ad79c05", "All MIDI Inputs"));
      midiInBtn.setTooltip(TR_ID("tooltip:b593437b", "All connected MIDI devices route to this strip. Click to select specific devices."));
    } else if (devs.size() == 1) {
      midiInBtn.setButtonText(anyUnresolved ? (devs[0] + " (UNASSIGNED -> All)") : devs[0]);
      midiInBtn.setTooltip(anyUnresolved
          ? ("Role " + devs[0] + " has no device assigned in the active Stage Setup - falling back to All MIDI Inputs. Open Rig > Stage Setups to assign it.")
          : ("MIDI Input: " + devs[0]));
    } else if (devs.size() == 2) {
      midiInBtn.setButtonText(devs[0] + ", " + devs[1] + (anyUnresolved ? " (!)" : ""));
      midiInBtn.setTooltip(TR_ID("tooltip:68fa18cf", "MIDI Inputs: ") + devs.joinIntoString(", ") +
                           (anyUnresolved ? " (one or more roles unassigned)" : ""));
    } else {
      midiInBtn.setButtonText(juce::String(devs.size()) + " MIDI devices" + (anyUnresolved ? " (!)" : ""));
      midiInBtn.setTooltip("MIDI Inputs: " + devs.joinIntoString(", ") +
                           (anyUnresolved ? " (one or more roles unassigned)" : ""));
    }
  }

  void showMidiInputMenu() {
    juce::PopupMenu menu;
    const auto selected = slot.getMidiInputDevices();
    menu.addItem(1, TR_ID("menu:9ca31486", "All MIDI Inputs"), true, selected.isEmpty());
    menu.addSeparator();

    juce::StringArray menuDeviceNames;

    // 1. Stage Setup Roles (Aliases) — recommended so songs follow rig swaps
    const auto &stageMgr = Fanfare::StageSetupManager::getInstance();
    const auto aliases = stageMgr.getGlobalAliasNames();
    if (!aliases.isEmpty()) {
      menu.addSectionHeader("Stage Setup Roles (" + stageMgr.getActiveSetupName() + ")");
      for (const auto &alias : aliases) {
        const auto token = Fanfare::StageSetupManager::toAliasToken(alias);
        const int idx = menuDeviceNames.size();
        menuDeviceNames.add(token);
        menu.addItem(2 + idx, stageMgr.describeAliasMapping(alias), true,
                     selected.contains(token) || selected.contains(alias));
      }
      menu.addSeparator();
    }

    // 2. Direct Physical MIDI Ports (backwards-compatible)
    menu.addSectionHeader("Physical MIDI Ports");
    const auto available = juce::MidiInput::getAvailableDevices();
    for (int i = 0; i < available.size(); ++i) {
      const auto &nm = available[i].name;
      const int idx = menuDeviceNames.size();
      menuDeviceNames.add(nm);
      menu.addItem(2 + idx, nm, true, selected.contains(nm));
    }
    for (const auto &saved : selected) {
      if (!menuDeviceNames.contains(saved) &&
          !menuDeviceNames.contains(Fanfare::StageSetupManager::toAliasToken(saved))) {
        const int idx = menuDeviceNames.size();
        menuDeviceNames.add(saved);
        menu.addItem(2 + idx, saved + " (offline)", true, true);
      }
    }

    juce::Component::SafePointer<ChannelSetupDrawerComp> safeThis(this);
    menu.showMenuAsync(
        juce::PopupMenu::Options().withTargetComponent(&midiInBtn),
        [safeThis, menuDeviceNames](int result) {
          if (safeThis == nullptr || result <= 0)
            return;
          if (result == 1) {
            safeThis->slot.setMidiInputDevices({});
          } else {
            const int idx = result - 2;
            if (idx >= 0 && idx < menuDeviceNames.size()) {
              const auto &nm = menuDeviceNames[idx];
              auto devs = safeThis->slot.getMidiInputDevices();
              if (devs.contains(nm))
                devs.removeString(nm);
              else
                devs.add(nm);
              safeThis->slot.setMidiInputDevices(devs);
            }
          }
          safeThis->refreshMidiInButtonText();
          if (safeThis->changedCb)
            safeThis->changedCb();
        });
  }
  static constexpr int kNumLayers = RackSlot::kMaxChainSlots;

  struct LayerRow {
    juce::Colour color;
    juce::Label nameLbl, rangeLbl;
    juce::Slider lvlSlider;
    juce::ComboBox chCombo;
    juce::TextButton enableBtn;
  } rows[kNumLayers];
  juce::Rectangle<int> rowBounds[kNumLayers];
  juce::TextButton dynBtn, doneBtn;
};
} // namespace

RackSlotComponent::RackSlotComponent(RackSlot &s, int index, juce::LookAndFeel &laf)
    : slot(s), slotIndex(index) {
  slotBtnMouseListener.owner = this;
  longPressListener.owner = this;

  addAndMakeVisible(channelSlider);
  channelSlider.setLookAndFeel(&laf);
  channelSlider.setComponentID("foh");
  channelSlider.setSliderStyle(juce::Slider::LinearVertical);
  channelSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
  channelSlider.setRange(0.0, 1.0);
  channelSlider.onValueChange = [this]() {
    float val = (float)channelSlider.getValue();
    if (faderTarget == FaderTarget::Iem) {
      slot.setIemLevel(val);
    } else if (faderTarget == FaderTarget::Foh) {
      slot.setFohLevel(val);
    } else {
      slot.setFohLevel(val);
      if (slot.areFadersLinked()) {
        slot.setIemLevel(val);
        iemSlider.setValue(val, juce::dontSendNotification);
      }
    }
  };

  addAndMakeVisible(iemSlider);
  iemSlider.setLookAndFeel(&laf);
  iemSlider.setComponentID("iem");
  iemSlider.setSliderStyle(juce::Slider::LinearVertical);
  iemSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
  iemSlider.setRange(0.0, 1.0);
  iemSlider.onValueChange = [this]() {
    float val = (float)iemSlider.getValue();
    slot.setIemLevel(val);
    if (slot.areFadersLinked()) {
      slot.setFohLevel(val);
      channelSlider.setValue(val, juce::dontSendNotification);
    }
  };

  addAndMakeVisible(linkButton);
  linkButton.setVisible(false);
  linkButton.setButtonText(TR_ID("button:3d67ca5b", "LINK"));
  Fanfare::setButtonRole(linkButton, Fanfare::ButtonRole::Subtle);
  linkButton.setClickingTogglesState(true);
  linkButton.setToggleState(true, juce::dontSendNotification);
  linkButton.setTooltip(TR_ID("tooltip:8c540c84", "Link FOH/IEM faders"));
  linkButton.onClick = [this]() {
    bool linked = linkButton.getToggleState();
    slot.setFadersLinked(linked);
    linkButton.setButtonText(linked ? "LINK" : "UNLK");
  };

  addAndMakeVisible(iemOffsetKnob);
  iemOffsetKnob.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
  iemOffsetKnob.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
  iemOffsetKnob.setRange(0.0, 2.0);
  iemOffsetKnob.setValue(1.0);
  iemOffsetKnob.setTooltip(TR_ID("tooltip:aca7f3a8", "IEM Trim (relative to the IEM fader)"));
  iemOffsetKnob.onValueChange = [this] {
    slot.setIemOffset((float)iemOffsetKnob.getValue());
  };

  addAndMakeVisible(inputSelector);
  inputSelector.setTooltip(TR_ID("tooltip:ede9854d", "Select hardware input channel"));
  inputSelector.addItem(TR_ID("menu:9a1d45eb", "---"), 1);
  inputSelector.setSelectedId(1, juce::dontSendNotification);
  inputSelector.onChange = [this]() {
    int id = inputSelector.getSelectedId();
    if (id >= 1002) {
      slot.setInputStereo(true);
      slot.setInputChannelIndex(id - 1002);
    } else if (id >= 2) {
      slot.setInputStereo(false);
      slot.setInputChannelIndex(id - 2);
    } else {
      slot.setInputStereo(false);
      slot.setInputChannelIndex(-1);
    }
    repaint();
  };

  addAndMakeVisible(outputSelector);
  outputSelector.setTooltip(TR_ID("tooltip:bba34772", "Select output target (Main FOH/IEM, Direct Hardware Out, or Subgroup)"));
  outputSelector.onChange = [this]() {
    int selId = outputSelector.getSelectedId();
    int target = selId - 2;
    slot.setOutputTarget(target);
    if (onRename) {
      onRename();
    }
  };

  addAndMakeVisible(fohRoutingBtn);
  fohRoutingBtn.setClickingTogglesState(true);
  fohRoutingBtn.setButtonText(TR_ID("button:f9a001e4", "FOH"));
  Fanfare::setButtonRole(fohRoutingBtn, Fanfare::ButtonRole::Foh);
  fohRoutingBtn.getProperties().set("isSendToggle", true);
  fohRoutingBtn.setTooltip(TR_ID("tooltip:44d01b26", "FOH Send: Routes this channel's signal to the Front of House mix. Hold to learn a FOH fader CC."));
  fohRoutingBtn.setToggleState(slot.isFohEnabled(), juce::dontSendNotification);
  fohRoutingBtn.onClick = [this]() {
    if (suppressLongPressClick) {
      suppressLongPressClick = false;
      fohRoutingBtn.setToggleState(slot.isFohEnabled(), juce::dontSendNotification);
      return;
    }
    slot.setFohEnabled(fohRoutingBtn.getToggleState());
  };
  fohRoutingBtn.addMouseListener(&longPressListener, false);

  if (slot.getName() == "Monitor In") {
    fohRoutingBtn.setVisible(false);
  }

  addAndMakeVisible(iemRoutingBtn);
  iemRoutingBtn.setClickingTogglesState(true);
  iemRoutingBtn.setButtonText(TR_ID("button:6b79c474", "IEM"));
  Fanfare::setButtonRole(iemRoutingBtn, Fanfare::ButtonRole::Iem);
  iemRoutingBtn.getProperties().set("isSendToggle", true);
  iemRoutingBtn.setTooltip(TR_ID("tooltip:9fae3e02", "IEM Send: Routes this channel's signal to your In-Ear Monitors mix. Hold to learn an IEM fader CC."));
  iemRoutingBtn.setToggleState(slot.isIemEnabled(), juce::dontSendNotification);
  iemRoutingBtn.onClick = [this]() {
    if (suppressLongPressClick) {
      suppressLongPressClick = false;
      iemRoutingBtn.setToggleState(slot.isIemEnabled(), juce::dontSendNotification);
      return;
    }
    slot.setIemEnabled(iemRoutingBtn.getToggleState());
  };
  iemRoutingBtn.addMouseListener(&longPressListener, false);

  if (slot.getName() == "Monitor In") {
    iemRoutingBtn.setEnabled(false);
    iemRoutingBtn.setToggleState(true, juce::dontSendNotification);
  }

  addAndMakeVisible(bypassButton);
  bypassButton.setButtonText("MUTE");
  Fanfare::setButtonRole(bypassButton, Fanfare::ButtonRole::Mute);
  bypassButton.setTooltip(TR_ID("tooltip:5933838c", "Mute Strip: Instantly cuts all audio output for this strip. Hold to learn a mute CC."));
  bypassButton.setClickingTogglesState(true);
  bypassButton.onClick = [this] {
    if (suppressLongPressClick) {
      suppressLongPressClick = false;
      bypassButton.setToggleState(slot.isBypassed(), juce::dontSendNotification);
      return;
    }
    bool m = bypassButton.getToggleState();
    slot.setBypass(m);
    if (onBypassChanged)
      onBypassChanged(m);
  };
  bypassButton.addMouseListener(&longPressListener, false);

  addAndMakeVisible(soloButton);
  Fanfare::setButtonRole(soloButton, Fanfare::ButtonRole::Foh);
  soloButton.setTooltip("Solo: silences every other strip while this one is soloed. "
                        "Press again to release. Solo is not saved with the song.");
  soloButton.setClickingTogglesState(true);
  soloButton.onClick = [this] {
    slot.setSoloed(soloButton.getToggleState());
    collapsedSoloBtn.setToggleState(soloButton.getToggleState(), juce::dontSendNotification);
  };

  addChildComponent(expandBtn);
  expandBtn.setButtonText("+");
  Fanfare::setButtonRole(expandBtn, Fanfare::ButtonRole::Subtle);
  expandBtn.setTooltip(TR_ID("tooltip:7f09334a", "Click to Expand Channel Strip"));
  expandBtn.onClick = [this] { setCollapsed(false); };

  addChildComponent(collapsedMuteBtn);
  collapsedMuteBtn.setButtonText("M");
  Fanfare::setButtonRole(collapsedMuteBtn, Fanfare::ButtonRole::Mute);
  collapsedMuteBtn.setTooltip(TR_ID("tooltip:bdaf712b", "Muted: Click to Unmute and Expand. Hold to learn a mute CC."));
  collapsedMuteBtn.setClickingTogglesState(true);
  collapsedMuteBtn.onClick = [this] {
    if (suppressLongPressClick) {
      suppressLongPressClick = false;
      collapsedMuteBtn.setToggleState(slot.isBypassed(), juce::dontSendNotification);
      return;
    }
    bool m = collapsedMuteBtn.getToggleState();
    slot.setBypass(m);
    bypassButton.setToggleState(m, juce::dontSendNotification);
    if (!m) setCollapsed(false);
    if (onBypassChanged) onBypassChanged(m);
  };
  collapsedMuteBtn.addMouseListener(&longPressListener, false);

  addChildComponent(collapsedSoloBtn);
  Fanfare::setButtonRole(collapsedSoloBtn, Fanfare::ButtonRole::Foh);
  collapsedSoloBtn.setTooltip("Solo: silences every other strip while this one is soloed. "
                              "Press again to release.");
  collapsedSoloBtn.setClickingTogglesState(true);
  collapsedSoloBtn.onClick = [this] {
    slot.setSoloed(collapsedSoloBtn.getToggleState());
    soloButton.setToggleState(collapsedSoloBtn.getToggleState(), juce::dontSendNotification);
  };

  addAndMakeVisible(collapseBtn);
  collapseBtn.setButtonText("-");
  Fanfare::setButtonRole(collapseBtn, Fanfare::ButtonRole::Subtle);
  collapseBtn.setTooltip(TR_ID("tooltip:262f90a0", "Collapse Channel Strip"));
  collapseBtn.onClick = [this] { setCollapsed(true); };

  if (!isReturn) {
    addAndMakeVisible(pinButton);
    Fanfare::setButtonRole(pinButton, Fanfare::ButtonRole::Primary);
    pinButton.setTooltip(TR_ID("tooltip:a386b74c", "Pin Strip (Session Lock): keep this strip, its plugins, and active reverb/delay tails untouched across song switches. Not saved in song files."));
    pinButton.setClickingTogglesState(true);
    prevPersistent = slot.isPersistent();
    pinButton.setToggleState(prevPersistent, juce::dontSendNotification);
    pinButton.onClick = [this] {
      const bool pinned = pinButton.getToggleState();
      slot.setPersistent(pinned);
      prevPersistent = pinned;
      repaint();
    };
  }

  for (int i = 0; i < RackSlot::kMaxChainSlots; ++i) {
    addAndMakeVisible(slotBtns[i]);
    Fanfare::setButtonRole(slotBtns[i], Fanfare::ButtonRole::PluginSlot);
    slotBtns[i].getProperties().set("isPluginSlot", true);
    slotBtns[i].addMouseListener(&slotBtnMouseListener, false);
    const auto initName = slot.getPluginName(i);
    slotBtns[i].setButtonText(initName.isEmpty() ? ("SLOT " + juce::String(i + 1)) : initName);
    slotBtns[i].onClick = [this, i] {
      if (onShowPluginMenu)
        onShowPluginMenu(i);
    };

    addAndMakeVisible(editGuiBtns[i]);
    editGuiBtns[i].setButtonText("E");
    Fanfare::setButtonRole(editGuiBtns[i], Fanfare::ButtonRole::Subtle);
    editGuiBtns[i].setTooltip(TR_ID("tooltip:ee494d14", "Open Plugin Editor Window"));
    editGuiBtns[i].onClick = [this, i] {
      if (slot.isChainSlotMidiOut(i)) {
        if (onEditMidiOut)
          onEditMidiOut(i);
      } else if (onOpenEditor) {
        onOpenEditor(i);
      }
    };
  }

  addAndMakeVisible(ccButton);
  ccButton.setButtonText(TR_ID("button:18a5d470", "CC"));
  Fanfare::setButtonRole(ccButton, Fanfare::ButtonRole::Standard);
  ccButton.setTooltip(TR_ID("tooltip:f04a5da6", "CC Mapping: Opens the assignment manager for mapping MIDI continuous controllers."));
  ccButton.onClick = [this] {
    if (onShowCCDialog)
      onShowCCDialog(0);
  };

  addAndMakeVisible(noteRangeButton);
  noteRangeButton.setButtonText(TR_ID("button:e761ad33", "RANGE"));
  Fanfare::setButtonRole(noteRangeButton, Fanfare::ButtonRole::Standard);
  noteRangeButton.setTooltip(TR_ID("tooltip:307e47da", "RANGE: Per-socket note ranges/splits and strip transpose. Lights amber when this strip is range-limited or transposed."));
  noteRangeButton.onClick = [this] {
    if (onShowNoteRangeDialog)
      onShowNoteRangeDialog();
  };

  addAndMakeVisible(customizeButton);
  customizeButton.setButtonText(TR_ID("button:d76ebb8d", "DYN"));
  Fanfare::setButtonRole(customizeButton, Fanfare::ButtonRole::Standard);
  customizeButton.setTooltip(TR_ID("tooltip:e7a955fc", "Dynamics (DYN): Opens the channel strip processor (Gate, EQ, Compressor)."));
  customizeButton.onClick = [this] {
    if (onShowChannelStrip)
      onShowChannelStrip();
  };

  addAndMakeVisible(arpButton);
  arpButton.setButtonText("MIDI");
  Fanfare::setButtonRole(arpButton, Fanfare::ButtonRole::Standard);
  arpButton.setTooltip(TR_ID("tooltip:f86fd961", "MIDI FX: Opens the built-in arpeggiator and harmonizer controls."));
  arpButton.onClick = [this] {
    if (onShowArpeggiator)
      onShowArpeggiator();
  };

  addAndMakeVisible(samplerButton);
  samplerButton.setButtonText(TR_ID("button:bfa36d1b", "SMP"));
  Fanfare::setButtonRole(samplerButton, Fanfare::ButtonRole::Standard);
  samplerButton.setTooltip(TR_ID("tooltip:86dd9a0b", "Open Sampler"));
  samplerButton.onClick = [this] {
    if (onShowSampler)
      onShowSampler();
  };

  addAndMakeVisible(mp3Button);
  mp3Button.setButtonText(TR_ID("button:e7161e17", "MP3"));
  Fanfare::setButtonRole(mp3Button, Fanfare::ButtonRole::Standard);
  mp3Button.setTooltip(TR_ID("tooltip:60a6f3e0", "Open MP3 Playlist Player"));
  mp3Button.onClick = [this] {
    if (onShowMp3Player)
      onShowMp3Player();
  };

  addAndMakeVisible(quadraButton);
  quadraButton.setButtonText(TR_ID("button:454825ea", "QUADRA"));
  Fanfare::setButtonRole(quadraButton, Fanfare::ButtonRole::Standard);
  quadraButton.setTooltip(TR_ID("tooltip:8e0e57ce", "Open Quadra 4-Part SoundFont/SFZ Workstation (Right-click to Bypass or Remove)"));
  quadraButton.onClick = [this] {
    if (onShowSoundFont)
      onShowSoundFont();
  };

  addAndMakeVisible(synthButton);
  synthButton.setButtonText(TR_ID("button:e109cf3f", "SYN"));
  Fanfare::setButtonRole(synthButton, Fanfare::ButtonRole::Standard);
  synthButton.setTooltip(TR_ID("tooltip:4590bacc", "Open the built-in Hairspray Polysynth (pads / leads / basses)"));
  synthButton.onClick = [this] {
    if (onShowSynth)
      onShowSynth();
  };

  addAndMakeVisible(saveStripBtn);
  saveStripBtn.setButtonText(TR_ID("button:27478eed", "SAVE"));
  Fanfare::setButtonRole(saveStripBtn, Fanfare::ButtonRole::Standard);
  saveStripBtn.setTooltip(TR_ID("tooltip:16168ca4", "Save this strip to file"));
  saveStripBtn.onClick = [this] {
    if (onSaveStrip)
      onSaveStrip();
  };

  addAndMakeVisible(loadStripBtn);
  loadStripBtn.setButtonText(TR_ID("button:4a2b04ad", "LOAD"));
  Fanfare::setButtonRole(loadStripBtn, Fanfare::ButtonRole::Standard);
  loadStripBtn.setTooltip(TR_ID("tooltip:ad6e68c4", "Load a strip from file"));
  loadStripBtn.onClick = [this] {
    if (onLoadStripFile || onLoadStrip)
      showLoadStripMenu();
  };

  addChildComponent(stripMenuBtn);
  Fanfare::setButtonRole(stripMenuBtn, Fanfare::ButtonRole::Subtle);
  stripMenuBtn.setTooltip(TR_ID("tooltip:a777c1aa", "Strip actions: MIDI FX, Sampler, Synths, MP3 deck, Presets, Rename, Colour. Lights amber when any of these is active."));
  stripMenuBtn.onClick = [this] { showStripActionsMenu(); };

  addAndMakeVisible(midiLed);
  addChildComponent(mp3BadgeBtn);
  mp3BadgeBtn.setTooltip(TR_ID("tooltip:e6adc51b", "Click: Play / Pause (with Xfade) | Right-click: Open MP3 Player"));
  mp3BadgeBtn.onClick = [this] {
    auto &mp3 = slot.getMp3Player();
    if (mp3.isPlaying() && !mp3.isFadingOutToPause())
      mp3.pauseWithFadeOut();
    else
      mp3.play();
  };
  mp3BadgeBtn.onRightClick = [this] {
    if (onShowMp3Player)
      onShowMp3Player();
  };

  addAndMakeVisible(noteRangeLabel);
  noteRangeLabel.setJustificationType(juce::Justification::centred);
  noteRangeLabel.setFont(BoutiqueLookAndFeel::monoFont(9.5f, true));
  noteRangeLabel.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::engrave));
  noteRangeLabel.setMouseCursor(juce::MouseCursor::PointingHandCursor);
  noteRangeLabel.setTooltip(TR_ID("tooltip:3fc8d83d", "Click to edit note range & keyboard split"));
  noteRangeLabelListener.owner = this;
  noteRangeLabel.addMouseListener(&noteRangeLabelListener, false);

  for (auto *b : {&ccButton, &noteRangeButton, &customizeButton, &arpButton,
                  &samplerButton, &mp3Button, &quadraButton, &synthButton, &bypassButton, &soloButton, &fohRoutingBtn, &iemRoutingBtn,
                  &saveStripBtn, &loadStripBtn})
    b->addMouseListener(this, false);

  // Studio focused-layer inline controls (visible only when focused in Studio mode)
  addChildComponent(layerTrimSlider);
  layerTrimSlider.setSliderStyle(juce::Slider::LinearHorizontal);
  layerTrimSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
  layerTrimSlider.setRange(0.0, 1.5, 0.01);
  layerTrimSlider.setTooltip(TR_ID("tooltip:16c334ec", "Layer trim (pre-fader)"));
  layerTrimSlider.onValueChange = [this] {
    slot.getChainSlotSettings(selectedLayer).level.store((float)layerTrimSlider.getValue());
  };

  for (auto *b : {&layerChangeLinkBtn, &keyboardRangeBtn,
                  &changeInstBtn, &editLayerGuiBtn}) {
    addChildComponent(*b);
    Fanfare::setButtonRole(*b, Fanfare::ButtonRole::Subtle);
  }
  layerChangeLinkBtn.onClick = [this] {
    if (onShowPluginMenu) onShowPluginMenu(selectedLayer);
  };
  changeInstBtn.onClick = [this] {
    if (onShowPluginMenu) onShowPluginMenu(selectedLayer);
  };
  keyboardRangeBtn.onClick = [this] { showPluginConfigMenu(selectedLayer); };
  editLayerGuiBtn.onClick = [this] {
    if (onOpenEditor) onOpenEditor(selectedLayer);
  };

  addChildComponent(faderTargetBtn);
  Fanfare::setButtonRole(faderTargetBtn, Fanfare::ButtonRole::Subtle);
  faderTargetBtn.setTooltip(TR_ID("tooltip:a64d4e4a", "Fader target: click to cycle BOTH -> FOH -> IEM"));
  faderTargetBtn.onClick = [this] {
    faderTarget = (faderTarget == FaderTarget::Both) ? FaderTarget::Foh
                : (faderTarget == FaderTarget::Foh)  ? FaderTarget::Iem
                                                     : FaderTarget::Both;
    if (faderTarget == FaderTarget::Both) {
      slot.setFadersLinked(true);
      faderTargetBtn.setButtonText(TR_ID("button:016ee060", "BOTH"));
      Fanfare::setButtonRole(faderTargetBtn, Fanfare::ButtonRole::Subtle);
      channelSlider.setComponentID("foh");
      channelSlider.setValue(slot.getFohLevel(), juce::dontSendNotification);
    } else if (faderTarget == FaderTarget::Foh) {
      slot.setFadersLinked(false);
      faderTargetBtn.setButtonText("FOH");
      Fanfare::setButtonRole(faderTargetBtn, Fanfare::ButtonRole::Primary);
      channelSlider.setComponentID("foh");
      channelSlider.setValue(slot.getFohLevel(), juce::dontSendNotification);
    } else {
      slot.setFadersLinked(false);
      faderTargetBtn.setButtonText("IEM");
      Fanfare::setButtonRole(faderTargetBtn, Fanfare::ButtonRole::Standard);
      channelSlider.setComponentID("iem");
      channelSlider.setValue(slot.getIemLevel(), juce::dontSendNotification);
    }
    channelSlider.repaint();
  };

  prevUnusedEmpty = isUnusedEmptyStrip();
  startTimer(25);
}

RackSlotComponent::~RackSlotComponent() {
  channelSlider.setLookAndFeel(nullptr);
  iemSlider.setLookAndFeel(nullptr);
  stopTimer();
}

void RackSlotComponent::lookAndFeelChanged() {
  const auto rangeStr = getActiveNoteRangeString();
  const bool isCustomSplit = !rangeStr.containsIgnoreCase("(Full)");
  noteRangeLabel.setColour(juce::Label::textColourId,
                           isCustomSplit ? ThemeManager::get(Theme::Role::foh)
                                         : ThemeManager::get(Theme::Role::engrave));
  resized();
  repaint();
}

bool RackSlotComponent::hasConfiguredSourceOrLayer() const {
  if (slot.getInputChannelIndex() >= 0)
    return true;
  if (kMp3DecksEnabled && slot.getMp3Player().hasAnyTracks())
    return true;
  for (int i = 0; i < RackSlot::kMaxChainSlots; ++i) {
    if (slot.getPluginInstance(i) != nullptr || slot.isChainSlotMidiOut(i) ||
        slot.isChainSlotSynth(i) || slot.isChainSlotFm(i) || slot.isChainSlotB3(i) ||
        slot.isChainSlotEp(i) || slot.isChainSlotSoundFont(i) ||
        slot.isChainSlotGrand73(i))
      return true;
  }
  return false;
}

bool RackSlotComponent::isUnusedEmptyStrip() const {
  if (!canHideEmptyStrip())
    return false;
  const auto n = slot.getName().trim();
  if (n.isNotEmpty() && !n.startsWithIgnoreCase("Slot "))
    return false;
  return true;
}

bool RackSlotComponent::hasMidiTransform() const {
  return slot.getArpeggiator().enabled.load() || slot.getHarmonizer().enabled.load() ||
         slot.getTransposeSemis() != 0 || std::abs(slot.getVelocityCurve()) >= 0.001f ||
         std::abs(slot.getVelocityCurveMidX() - 0.5f) >= 0.001f ||
         slot.getVelocityMin() != 1 || slot.getVelocityMax() != 127 ||
         !slot.getAllowSustain() || !slot.getAllowModWheel() || !slot.getAllowPitchBend() ||
         !slot.getAllowAftertouch() || !slot.getAllowProgramChange();
}

bool RackSlotComponent::canHideEmptyStrip() const {
  if (isMonitorIn || isReturn || slotIndex == 0 || slotIndex >= 100 ||
      slot.isPersistent() || hasConfiguredSourceOrLayer() ||
      slot.hasActivePlugins() || hasMidiTransform())
    return false;
  for (int i = 0; i < RackSlot::kMaxChainSlots; ++i)
    if (slot.isChainSlotPedalboard(i))
      return false;
  return !slot.getSampler().hasConfiguredPads();
}

void RackSlotComponent::Mp3BadgeButton::paintButton(juce::Graphics &g,
                                                    bool isOver,
                                                    bool isDown) {
  const auto &t = ThemeManager::getInstance().active();
  auto r = getLocalBounds().toFloat().reduced(0.5f);
  if (r.isEmpty())
    return;

  const juce::Colour baseCol = playing ? t.ok : t.accent;
  const float fillAlpha =
      isDown ? 0.30f
             : (isOver ? 0.24f
                       : (playing ? (0.18f + 0.08f * pulsePhase) : 0.16f));
  const float borderAlpha = (isOver || playing) ? 0.90f : 0.65f;
  const float radius = compact ? 3.0f : 3.5f;

  g.setColour(baseCol.withAlpha(fillAlpha));
  g.fillRoundedRectangle(r, radius);
  g.setColour(baseCol.withAlpha(borderAlpha));
  g.drawRoundedRectangle(r, radius, 1.0f);

  const juce::Colour fgCol =
      isOver ? t.text : baseCol.interpolatedWith(t.text, 0.32f);
  g.setColour(fgCol);

  if (compact) {
    g.setFont(t.isStudio() ? BoutiqueLookAndFeel::monoFont(9.5f, true)
                           : BoutiqueLookAndFeel::condensedFont(9.5f, 0.04f));
    g.drawFittedText(playing ? "PAUSE" : "PLAY", getLocalBounds().reduced(1, 0),
                     juce::Justification::centred, 1, 0.75f);
    return;
  }

  auto inner = r.reduced(6.0f, 0.0f);
  auto iconArea = inner.removeFromLeft(13.0f).withSizeKeepingCentre(11.0f, 11.0f);

  if (playing) {
    // Crisp pause bars (click to pause with fade-out)
    const float barW = 2.6f;
    const float barH = iconArea.getHeight() - 2.4f;
    const float barY = iconArea.getY() + 1.2f;
    g.fillRoundedRectangle(iconArea.getX() + 1.8f, barY, barW, barH, 0.8f);
    g.fillRoundedRectangle(iconArea.getRight() - 1.8f - barW, barY, barW, barH, 0.8f);
  } else {
    // Crisp play triangle (click to play / resume)
    juce::Path tri;
    tri.addTriangle(iconArea.getX() + 1.8f, iconArea.getY() + 1.2f,
                    iconArea.getX() + 1.8f, iconArea.getBottom() - 1.2f,
                    iconArea.getRight() - 1.0f, iconArea.getCentreY());
    g.fillPath(tri);
  }

  inner.removeFromLeft(3.0f);
  juce::String label = playing ? "Pause" : "Play";
  if (trackCount > 0 && getWidth() >= 96)
    label << " (" << juce::String(trackCount) << ")";

  g.setFont(t.isStudio() ? BoutiqueLookAndFeel::uiFont(11.0f, true)
                         : BoutiqueLookAndFeel::condensedFont(11.5f, 0.05f));
  g.drawFittedText(label, inner.toNearestInt(), juce::Justification::centredLeft,
                   1, 0.85f);
}

void RackSlotComponent::timerCallback() {
  const float decay = 0.90f;

  float peakL = FanfareLog::amplitudeToLogScale(slot.getLeftPeak() *
                                                slot.getChannelLevel());
  float peakR = FanfareLog::amplitudeToLogScale(slot.getRightPeak() *
                                                slot.getChannelLevel());

  curLeft = (peakL > curLeft) ? (curLeft + (peakL - curLeft) * 0.65f) : (curLeft * decay);
  curRight = (peakR > curRight) ? (curRight + (peakR - curRight) * 0.65f) : (curRight * decay);

  const int lastNote = slot.getAndClearLastMidiNote();
  const bool hadMidi = slot.getAndClearMidiActivity();
  if (hadMidi || lastNote >= 0) {
    midiLed.flash();
    for (int i = 0; i < slot.getVisibleChainSlots(); ++i) {
      if (getLayerDisplayName(i).isNotEmpty()) {
        const auto &cs = slot.getChainSlotSettings(i);
        if (cs.enabled.load()) {
          if (lastNote < 0 || (lastNote >= cs.lowNote.load() && lastNote <= cs.highNote.load()))
            layerFlashAlpha[i] = 1.0f;
        }
      }
    }
  }
  bool flashActive = false;
  for (int i = 0; i < RackSlot::kMaxChainSlots; ++i) {
    if (layerFlashAlpha[i] > 0.02f) {
      layerFlashAlpha[i] *= 0.70f;
      flashActive = true;
    } else {
      layerFlashAlpha[i] = 0.0f;
    }
  }
  if (flashActive && ThemeManager::isStudio() && !isCollapsed && !studioRangeBarBounds.isEmpty())
    repaint(studioRangeBarBounds);

  // MP3 strip badge/button: visible whenever MP3 tracks/playlists are loaded on this strip
  if (kMp3DecksEnabled && !isReturn && !isMonitorIn) {
    auto &mp3 = slot.getMp3Player();
    const bool mp3Loaded = mp3.hasAnyTracks();
    const bool mp3Playing = mp3Loaded && mp3.isPlaying() && !mp3.isFadingOutToPause();
    const int mp3Count = mp3Loaded ? mp3.getPlaylistCount() : 0;
    const float pulse =
        mp3Playing ? (0.5f + 0.5f * std::sin((float)juce::Time::getMillisecondCounter() * 0.008f))
                   : 0.0f;

    mp3BadgeBtn.setState(mp3Count, mp3Playing, pulse);

    if (mp3Loaded != prevMp3Loaded) {
      prevMp3Loaded = mp3Loaded;
      Fanfare::setButtonRole(mp3Button, mp3Loaded ? Fanfare::ButtonRole::Primary
                                                  : Fanfare::ButtonRole::Standard);
      mp3Button.setToggleState(mp3Loaded, juce::dontSendNotification);
      resized();
      repaint();
    }
    const juce::String curTitle = mp3Loaded ? mp3.getCurrentOrFirstTrackTitle() : juce::String();
    if (mp3Playing != prevMp3Playing || mp3Count != prevMp3Count || curTitle != prevMp3Title) {
      prevMp3Playing = mp3Playing;
      prevMp3Count = mp3Count;
      prevMp3Title = curTitle;
      juce::String tip = "Open MP3 Playlist Player";
      if (mp3Loaded) {
        tip = mp3Playing ? "Pause MP3 (fade out)" : "Play / Resume MP3";
        if (mp3Count > 0)
          tip << " - " << juce::String(mp3Count) << (mp3Count == 1 ? " track" : " tracks");
        if (curTitle.isNotEmpty())
          tip << ": " << curTitle;
        tip << " (Right-click to open player)";
      }
      mp3BadgeBtn.setTooltip(tip);
      mp3Button.setTooltip(tip);
      repaint();
    }

    bool quadraActive = false;
    for (int c = 0; c < RackSlot::kMaxChainSlots; ++c) {
      if (slot.isChainSlotSoundFont(c) && slot.getSoundFont(c).enabled.load(std::memory_order_relaxed)) {
        quadraActive = true;
        break;
      }
    }
    if (quadraActive != prevQuadraActive) {
      prevQuadraActive = quadraActive;
      Fanfare::setButtonRole(quadraButton, quadraActive ? Fanfare::ButtonRole::Primary
                                                        : Fanfare::ButtonRole::Standard);
      if (quadraActive) {
        quadraButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF6D4C9E));
        quadraButton.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xFF6D4C9E));
        quadraButton.setColour(juce::TextButton::textColourOffId, juce::Colours::white);
        quadraButton.setColour(juce::TextButton::textColourOnId, juce::Colours::white);
      } else {
        quadraButton.removeColour(juce::TextButton::buttonColourId);
        quadraButton.removeColour(juce::TextButton::buttonOnColourId);
        quadraButton.removeColour(juce::TextButton::textColourOffId);
        quadraButton.removeColour(juce::TextButton::textColourOnId);
      }
      quadraButton.setToggleState(quadraActive, juce::dontSendNotification);
      quadraButton.repaint();
    }
  }

  const auto rangeStr = getActiveNoteRangeString();
  noteRangeLabel.setText(rangeStr, juce::dontSendNotification);

  // Tool lights (Studio): KEY lit when the strip is range-limited or
  // transposed; "..." lit when any of its buried performance tools is active.
  const bool keyLit = !isReturn && (slot.getLowNote() > 0 || slot.getHighNote() < 127 ||
                                    slot.getTransposeSemis() != 0);
  const bool toolsActive =
      !isReturn && !isMonitorIn &&
      (slot.getArpeggiator().enabled.load() || slot.getHarmonizer().enabled.load() ||
       slot.getSampler().enabled.load() || slot.hasAnySynthSlot() ||
       (kMp3DecksEnabled && slot.getMp3Player().hasAnyTracks()));
  if (keyLit != prevKeyLit) {
    prevKeyLit = keyLit;
    noteRangeButton.getProperties().set("toolActive", keyLit);
    noteRangeButton.repaint();
  }
  if (toolsActive != prevToolsActive) {
    prevToolsActive = toolsActive;
    stripMenuBtn.getProperties().set("toolActive", toolsActive);
    stripMenuBtn.repaint();
  }
  const bool isCustomSplit = !rangeStr.containsIgnoreCase("(Full)");
  noteRangeLabel.setColour(juce::Label::textColourId,
                           isCustomSplit ? ThemeManager::get(Theme::Role::foh)
                                         : ThemeManager::get(Theme::Role::engrave));

  bool metersChanged = (std::abs(curLeft - prevLeft) > 0.001f ||
                        std::abs(curRight - prevRight) > 0.001f);
  if (metersChanged) {
    prevLeft = curLeft;
    prevRight = curRight;
    if (cachedMeterArea.getWidth() > 0)
      repaint(cachedMeterArea);
  }

  bool stateChanged = false;
  int numBtns = isReturn ? 2 : RackSlot::kMaxChainSlots;
  bool anyPlugin = false;
  const juce::Colour categoryCol =
      resolveStripCategoryColor(slot, slotIndex, isMonitorIn, isAccordion, isReturn);
  const bool hasDistinctCat =
      (categoryCol != ThemeManager::get(Theme::Role::catDefault) &&
       categoryCol != juce::Colour(0xff2a2a2a));
  const juce::Colour slotAccentCol =
      hasDistinctCat ? categoryCol : ThemeManager::get(Theme::Role::accent);

  for (int i = 0; i < RackSlot::kMaxChainSlots; ++i) {
    if (i >= numBtns) {
      slotBtns[i].setVisible(false);
      editGuiBtns[i].setVisible(false);
      continue;
    }

    auto name = slot.getPluginName(i);
    bool isMidiOut = slot.isChainSlotMidiOut(i);
    if (isMidiOut)
      name = "MIDI > " + slot.getChainSlotMidiOutName(i) +
             " ch" + juce::String(slot.getChainSlotMidiOutChannel(i));
    if (i >= prevSlotNames.size()) {
      prevSlotNames.add("");
    }
    if (prevSlotNames[i] != name) {
      prevSlotNames.set(i, name);
      slotBtns[i].setButtonText(name.isEmpty() ? ("SLOT " + juce::String(i + 1)) : name);
      stateChanged = true;
    }
    bool isSynth = slot.isChainSlotSynth(i) || slot.isChainSlotFm(i) ||
                   slot.isChainSlotB3(i) || slot.isChainSlotEp(i) ||
                   slot.isChainSlotSoundFont(i) || slot.isChainSlotGrand73(i);
    bool hasPlugin = slot.getPluginInstance(i) != nullptr || isMidiOut || isSynth;
    if (hasPlugin)
      anyPlugin = true;
    editGuiBtns[i].setButtonText(isMidiOut ? "M" : "E");
    slotBtns[i].getProperties().set("isPluginSlot", true);
    slotBtns[i].getProperties().set("hasPlugin", hasPlugin);
    slotBtns[i].getProperties().set("isMidiOut", isMidiOut);
    slotBtns[i].getProperties().set("isSynth", isSynth);
    slotBtns[i].getProperties().set("slotAccent", (int)slotAccentCol.getARGB());
  }

  const bool synthActiveNow = slot.hasAnySynthSlot();
  if (synthActiveNow != prevSynthActive) {
    prevSynthActive = synthActiveNow;
    Fanfare::setButtonRole(synthButton, synthActiveNow
                                            ? Fanfare::ButtonRole::Primary
                                            : Fanfare::ButtonRole::Standard);
    synthButton.setToggleState(synthActiveNow, juce::dontSendNotification);
    stateChanged = true;
  }

  if (anyPlugin != cachedHasAnyPlugin) {
    cachedHasAnyPlugin = anyPlugin;
    stateChanged = true;
  }

  bool unusedNow = isUnusedEmptyStrip();
  const bool midiTransform = hasMidiTransform();
  if (midiTransform != prevMidiTransform) {
    prevMidiTransform = midiTransform;
    Fanfare::setButtonRole(arpButton, midiTransform ? Fanfare::ButtonRole::Primary
                                                  : Fanfare::ButtonRole::Standard);
    arpButton.setToggleState(midiTransform, juce::dontSendNotification);
  }
  const bool shouldReveal = vacant && !canHideEmptyStrip();
  if (unusedNow != prevUnusedEmpty || shouldReveal) {
    if (shouldReveal) {
      vacant = false;
      isCollapsed = false;
    }
    prevUnusedEmpty = unusedNow;
    resized();
    stateChanged = true;
    if (onCollapseChanged)
      onCollapseChanged(isCollapsed);
  }

  if (slot.isBypassed() != prevBypassed) {
    prevBypassed = slot.isBypassed();
    bypassButton.setToggleState(prevBypassed, juce::dontSendNotification);
    collapsedMuteBtn.setToggleState(prevBypassed, juce::dontSendNotification);
    stateChanged = true;
  }
  if (slot.isSoloed() != prevSoloed) {
    prevSoloed = slot.isSoloed();
    soloButton.setToggleState(prevSoloed, juce::dontSendNotification);
    collapsedSoloBtn.setToggleState(prevSoloed, juce::dontSendNotification);
    stateChanged = true;
  }
  if (!isReturn && slot.isPersistent() != prevPersistent) {
    prevPersistent = slot.isPersistent();
    pinButton.setToggleState(prevPersistent, juce::dontSendNotification);
    stateChanged = true;
  }
  // Another strip's solo silences this one: the panel is drawn like a muted strip.
  if (slot.isSoloCut() != prevSoloCut) {
    prevSoloCut = slot.isSoloCut();
    stateChanged = true;
  }
  if (slot.isFohEnabled() != prevFohEnabled) {
    prevFohEnabled = slot.isFohEnabled();
    fohRoutingBtn.setToggleState(prevFohEnabled, juce::dontSendNotification);
    stateChanged = true;
  }
  if (slot.isIemEnabled() != prevIemEnabled) {
    prevIemEnabled = slot.isIemEnabled();
    iemRoutingBtn.setToggleState(prevIemEnabled, juce::dontSendNotification);
    stateChanged = true;
  }
  const float curIemOffset = slot.getIemOffset();
  if (!isMonitorIn && !isReturn && std::abs(curIemOffset - prevIemOffset) > 0.005f) {
    prevIemOffset = curIemOffset;
    if (std::abs(curIemOffset - 1.0f) <= 0.015f) {
      iemRoutingBtn.setButtonText("IEM");
      iemRoutingBtn.setTooltip(
          "IEM Send: Routes this channel's signal to your In-Ear Monitors mix (0.0 dB trim; adjust IEM Trim in DYN). Hold to learn an IEM fader CC.");
    } else if (curIemOffset <= 0.005f) {
      iemRoutingBtn.setButtonText(TR_ID("button:84c3cd3c", "IEM OFF"));
      iemRoutingBtn.setTooltip(
          "IEM Send: Strip IEM Trim is set to OFF (-inf dB) in DYN. Open DYN to raise IEM Trim.");
    } else {
      const float db = juce::Decibels::gainToDecibels(curIemOffset, -60.0f);
      const juce::String dbStr =
          (db >= 0.0f ? "+" : "") + juce::String(db, 1) + "dB";
      iemRoutingBtn.setButtonText(TR_ID("button:d1deb0d1", "IEM ") + dbStr);
      iemRoutingBtn.setTooltip(
          "IEM Send: Strip IEM Trim is " + dbStr +
          " relative to the IEM fader (adjust in DYN). Hold to learn an IEM fader CC.");
    }
    stateChanged = true;
  }
  if (slot.getLowNote() != prevLowNote || slot.getHighNote() != prevHighNote) {
    prevLowNote = slot.getLowNote();
    prevHighNote = slot.getHighNote();
    stateChanged = true;
  }

  const float targetLvl = (faderTarget == FaderTarget::Iem) ? slot.getIemLevel() : slot.getFohLevel();
  if (std::abs(channelSlider.getValue() - targetLvl) > 0.001f)
    channelSlider.setValue(targetLvl, juce::dontSendNotification);
  if (isAccordion) {
    if (std::abs(iemOffsetKnob.getValue() - slot.getIemOffset()) > 0.001f)
      iemOffsetKnob.setValue(slot.getIemOffset(), juce::dontSendNotification);
  } else {
    if (std::abs(iemSlider.getValue() - slot.getIemLevel()) > 0.001f)
      iemSlider.setValue(slot.getIemLevel(), juce::dontSendNotification);
  }

  if (stateChanged)
    repaint();
}

void RackSlotComponent::setCollapsed(bool shouldCollapse) {
  if (isCollapsed != shouldCollapse) {
    isCollapsed = shouldCollapse;
    resized();
    repaint();
    if (onCollapseChanged)
      onCollapseChanged(isCollapsed);
  }
}

void RackSlotComponent::paint(juce::Graphics &g) {
  const auto &t = ThemeManager::getInstance().active();
  const juce::Colour categoryCol =
      resolveStripCategoryColor(slot, slotIndex, isMonitorIn, isAccordion, isReturn);
  const bool hasDistinctColor =
      (categoryCol != juce::Colour(0xff2a2a2a) && categoryCol != t.catDefault);

  const bool isCustomColor = (slot.getChannelColor() != juce::Colour(0xff2a2a2a));
  const float stripTintAmt =
      isCustomColor ? (slot.isBypassed() ? 0.10f : 0.22f)
                    : (hasDistinctColor ? (slot.isBypassed() ? 0.04f : 0.09f) : 0.0f);
  const float borderTintAmt =
      hasDistinctColor ? (isCustomColor ? (slot.isBypassed() ? 0.22f : 0.50f) : 0.25f) : 0.0f;

  if (isCollapsed) {
    auto bounds = getLocalBounds().toFloat().reduced(0.5f);

    if (isUnusedEmptyStrip()) {
      const bool hovered = isMouseOver(true);
      g.setColour(hovered ? t.panelAlt : t.sunken);
      g.fillRoundedRectangle(bounds, 3.0f);

      g.setColour(hovered ? t.accent.withAlpha(0.75f) : t.hairline);
      g.drawRoundedRectangle(bounds, 3.0f, 1.0f);

      // Top strip number
      g.setFont(t.isStudio() ? BoutiqueLookAndFeel::monoFont(10.5f, false)
                             : BoutiqueLookAndFeel::condensedFont(10.5f, 0.04f));
      g.setColour(hovered ? t.text : t.textDim);
      g.drawText(juce::String(slotIndex + 1),
                 juce::Rectangle<float>(bounds.getX(), bounds.getY() + 4.0f, bounds.getWidth(), 14.0f),
                 juce::Justification::centred, false);

      // Center "+" badge + Add label
      g.setFont(t.isStudio() ? BoutiqueLookAndFeel::uiFont(17.0f, false)
                             : BoutiqueLookAndFeel::condensedFont(18.0f, 0.0f));
      g.setColour(hovered ? t.accent : t.textDim);
      g.drawText("+",
                 juce::Rectangle<float>(bounds.getX(), bounds.getCentreY() - 18.0f,
                                        bounds.getWidth(), 20.0f),
                 juce::Justification::centred, false);
      g.setFont(t.isStudio() ? BoutiqueLookAndFeel::uiFont(10.0f, false)
                             : BoutiqueLookAndFeel::condensedFont(9.5f, 0.05f));
      g.setColour(hovered ? t.accent : t.engrave);
      g.drawText(t.isStudio() ? "Add" : "ADD",
                 juce::Rectangle<float>(bounds.getX(), bounds.getCentreY() + 2.0f,
                                        bounds.getWidth(), 13.0f),
                 juce::Justification::centred, false);
      return;
    }

    // Collapsed populated / muted strip
    juce::Colour bg = (slot.isBypassed() || slot.isSoloCut()) ? t.sunken
                    : ((slotIndex % 2 == 0) ? t.panel : t.panelAlt);
    if (stripTintAmt > 0.0f)
      bg = bg.interpolatedWith(categoryCol, stripTintAmt);
    g.setColour(bg);
    g.fillRoundedRectangle(bounds, 3.0f);

    // Top stage-tape stripe (3px in Studio, 4px in Front Panel)
    const float collapsedTapeH = t.isStudio() ? 3.0f : 4.0f;
    g.setColour(slot.isBypassed() ? categoryCol.withAlpha(0.45f) : categoryCol);
    g.fillRect(bounds.getX() + 1.0f, bounds.getY() + 1.0f,
               bounds.getWidth() - 2.0f, collapsedTapeH);

    juce::Colour collapsedBorder = t.border;
    if (borderTintAmt > 0.0f)
      collapsedBorder = collapsedBorder.interpolatedWith(categoryCol, borderTintAmt);
    if (slot.isSoloCut())
      collapsedBorder = t.faderCapFoh; // solo-cut rim, matches the expanded strips
    g.setColour(collapsedBorder);
    g.drawRoundedRectangle(bounds, 3.0f, 1.0f);

    // Vertical strip title
    const float titleTop = mp3BadgeBtn.isVisible() ? 58.0f : 36.0f;
    const float titleBottomPad = mp3BadgeBtn.isVisible() ? 90.0f : 68.0f;
    auto textArea = juce::Rectangle<float>(3.0f, titleTop, bounds.getWidth() - 10.0f,
                                           bounds.getHeight() - titleBottomPad);
    if (textArea.getHeight() > 30.0f) {
      juce::Graphics::ScopedSaveState sss(g);
      float cx = textArea.getCentreX();
      float cy = textArea.getCentreY();
      g.addTransform(juce::AffineTransform::rotation(juce::MathConstants<float>::halfPi, cx, cy));

      juce::String nameText = TR(slot.getName().trim());
      const bool nameIsDefault = nameText.isEmpty() ||
          nameText.equalsIgnoreCase("Slot " + juce::String(slotIndex)) ||
          nameText.equalsIgnoreCase("Slot " + juce::String(slotIndex + 1)) ||
          nameText.equalsIgnoreCase("Channel " + juce::String(slotIndex));
      if (kMp3DecksEnabled && prevMp3Loaded && prevMp3Title.isNotEmpty() && nameIsDefault)
        nameText = prevMp3Title;
      else if (nameText.isEmpty())
        nameText = "Slot " + juce::String(slotIndex + 1);
      juce::String label = (isReturn || isMonitorIn)
                               ? nameText
                               : (juce::String(slotIndex) + ". " + nameText);
      if (slot.isPersistent()) label += " [PIN]";
      if (slot.isBypassed() && !t.isStudio()) label += " [MUTED]";
      else if (slot.isSoloCut()) label += " [SOLO]";

      g.setColour((slot.isBypassed() || slot.isSoloCut()) ? t.textDim : t.text);
      g.setFont(t.isStudio() ? BoutiqueLookAndFeel::uiFont(12.0f, true)
                             : BoutiqueLookAndFeel::condensedFont(12.0f, 0.05f));
      juce::Rectangle<float> rotRect(cx - textArea.getHeight() / 2.0f,
                                     cy - textArea.getWidth() / 2.0f,
                                     textArea.getHeight(), textArea.getWidth());
      g.drawText(t.isStudio() ? label : label.toUpperCase(), rotRect,
                 juce::Justification::centred, true);
    }

    if (!cachedMeterArea.isEmpty()) {
      drawVerticalMeter(g, cachedMeterArea, curLeft, curRight,
                        t.meterLow, t.meterMid, t.meterPeak);
    }
    if (slot.isPersistent()) {
      g.setColour(t.accent.withAlpha(0.85f));
      g.drawRoundedRectangle(bounds, 3.0f, 1.5f);
    }
    return;
  }

  // Expanded channel strip
  auto bounds = getLocalBounds().toFloat().reduced(0.5f);
  juce::Colour panelFace = (slot.isBypassed() || slot.isSoloCut()) ? t.sunken
                         : ((slotIndex % 2 == 0) ? t.panel : t.panelAlt);
  if (stripTintAmt > 0.0f)
    panelFace = panelFace.interpolatedWith(categoryCol, stripTintAmt);

  g.setColour(panelFace);
  g.fillRoundedRectangle(bounds, 3.0f);

  // Top stage-tape category stripe (3px flat in Studio, 4px + bevel in Front Panel)
  juce::Colour tapeCol = slot.isPersistent() ? t.accent
                       : (hasDistinctColor ? categoryCol : t.borderStrong);
  if (slot.isBypassed() && !slot.isPersistent())
    tapeCol = tapeCol.withAlpha(0.45f);
  g.setColour(tapeCol);
  g.fillRect(bounds.getX() + 1.0f, bounds.getY() + 1.0f,
             bounds.getWidth() - 2.0f, t.isStudio() ? 3.0f : 4.0f);
  if (slot.isPersistent()) {
    g.setColour(t.accent.withAlpha(0.85f));
    g.drawRoundedRectangle(bounds, 3.0f, 1.5f);
  }

  if (!t.isStudio()) {
    g.setColour(t.bevelHi);
    g.drawHorizontalLine((int)bounds.getY() + 5, bounds.getX() + 2.0f, bounds.getRight() - 2.0f);
  }

  // Strip border (accent when focused in Studio, otherwise tinted when a strip colour is active)
  juce::Colour stripBorder = (t.isStudio() && isFocused) ? t.accent : t.border;
  if (!(t.isStudio() && isFocused) && borderTintAmt > 0.0f)
    stripBorder = stripBorder.interpolatedWith(categoryCol, borderTintAmt);
  // Solo-cut rim: the lit-S amber marks "silenced by another strip's solo;
  // comes straight back on release". Real mute keeps its own colouring.
  if (slot.isSoloCut())
    stripBorder = t.faderCapFoh;
  g.setColour(stripBorder);
  g.drawRoundedRectangle(bounds, 3.0f, (t.isStudio() && isFocused) ? 1.5f : 1.0f);

  if (t.isStudio()) {
    // --- STUDIO "AFTER" LAYOUT ---
    // 1. Stack Head: summary badge + layer count
    if (!studioStackHeadBounds.isEmpty()) {
      auto sh = studioStackHeadBounds;
      // Leave room for collapseBtn + midiLed on the right (already positioned in resized)
      auto badgeArea = sh.withTrimmedRight(34);
      juce::StringArray activeNames;
      for (int i = 0; i < RackSlot::kMaxChainSlots; ++i) {
        juce::String nm = getLayerDisplayName(i);
        if (nm.isNotEmpty())
          activeNames.add(nm);
      }
      const int nLayers = activeNames.size();
      const juce::String summaryText = nLayers > 0 ? activeNames.joinIntoString(" + ")
                                                   : (isReturn ? TR("Aux Return") : TR("Empty"));

      auto countArea = badgeArea.removeFromRight(42);
      g.setColour(t.panelAlt);
      g.fillRoundedRectangle(badgeArea.toFloat(), 3.0f);
      g.setColour(t.border);
      g.drawRoundedRectangle(badgeArea.toFloat(), 3.0f, 1.0f);
      g.setColour(nLayers > 0 ? t.text : t.textFaint);
      g.setFont(BoutiqueLookAndFeel::uiFont(9.5f, false));
      g.drawFittedText(summaryText, badgeArea.reduced(4, 0),
                       juce::Justification::centredLeft, 1, 0.8f);

      if (!isReturn) {
        g.setColour(t.accent);
        g.setFont(BoutiqueLookAndFeel::uiFont(9.0f, true));
        g.drawText(juce::String(nLayers) + " " + (nLayers == 1 ? TR("lyr") : TR("lyrs")),
                   countArea, juce::Justification::centredRight, false);
      }
    }

    // 2. I/O Chips: IN <x> | OUT <y>
    if (!studioInChipBounds.isEmpty()) {
      g.setColour(t.sunken);
      g.fillRoundedRectangle(studioInChipBounds.toFloat(), 3.0f);
      g.setColour(t.border);
      g.drawRoundedRectangle(studioInChipBounds.toFloat(), 3.0f, 1.0f);
      juce::String inTxt = "-";
      const int hwIdx = slot.getInputChannelIndex();
      if (hwIdx >= 0) {
        inTxt = slot.isInputStereo()
                    ? (juce::String(hwIdx + 1) + "+" + juce::String(hwIdx + 2))
                    : juce::String(hwIdx + 1);
      }
      g.setColour(t.textDim);
      g.setFont(BoutiqueLookAndFeel::uiFont(9.0f, false));
      g.drawFittedText("IN " + inTxt, studioInChipBounds.reduced(3, 0),
                       juce::Justification::centred, 1, 0.8f);
    }
    if (!studioOutChipBounds.isEmpty()) {
      g.setColour(t.sunken);
      g.fillRoundedRectangle(studioOutChipBounds.toFloat(), 3.0f);
      g.setColour(t.border);
      g.drawRoundedRectangle(studioOutChipBounds.toFloat(), 3.0f, 1.0f);
      juce::String outTxt = outputSelector.getText();
      if (outTxt.isEmpty()) outTxt = "FOH";
      if (outTxt.containsIgnoreCase("Main")) outTxt = "FOH";
      g.setColour(t.foh);
      g.setFont(BoutiqueLookAndFeel::uiFont(9.0f, true));
      g.drawFittedText("OUT " + outTxt, studioOutChipBounds.reduced(3, 0),
                       juce::Justification::centred, 1, 0.8f);
    }

    // 3. Nameplate: Strip # badge, title, gear icon, key-range bar
    if (!studioPlateBounds.isEmpty()) {
      auto plateF = studioPlateBounds.toFloat();
      Fanfare::ModalFrame::paintRecessedWell(g, plateF, 3.0f);
      if (hasDistinctColor) {
        if (isCustomColor) {
          g.setColour(categoryCol.withAlpha(slot.isBypassed() ? 0.06f : 0.14f));
          g.fillRoundedRectangle(plateF.reduced(1.0f), 2.5f);
        }
        g.setColour(slot.isBypassed() ? categoryCol.withAlpha(0.35f) : categoryCol);
        g.fillRect(plateF.getX() + 1.0f, plateF.getY() + 2.0f, 2.5f, plateF.getHeight() - 4.0f);
      }

      // Strip number badge (click = focus)
      if (!studioStripNumBounds.isEmpty()) {
        g.setColour(isFocused ? t.accent.withAlpha(0.18f) : t.panelAlt);
        g.fillRoundedRectangle(studioStripNumBounds.toFloat(), 3.0f);
        g.setColour(isFocused ? t.accent : t.borderStrong);
        g.drawRoundedRectangle(studioStripNumBounds.toFloat(), 3.0f, 1.0f);
        g.setColour(isFocused ? t.accent : t.text);
        g.setFont(BoutiqueLookAndFeel::monoFont(11.0f, true));
        juce::String numStr = isReturn ? ("R" + juce::String(slotIndex - 99))
                                       : (isMonitorIn ? "M" : juce::String(slotIndex));
        g.drawText(numStr, studioStripNumBounds, juce::Justification::centred, false);
      }

      // Gear setup button
      if (!studioSetupBtnBounds.isEmpty()) {
        g.setColour(t.panelAlt);
        g.fillRoundedRectangle(studioSetupBtnBounds.toFloat(), 3.0f);
        g.setColour(t.border);
        g.drawRoundedRectangle(studioSetupBtnBounds.toFloat(), 3.0f, 1.0f);
        g.setColour(t.textDim);
        g.setFont(BoutiqueLookAndFeel::uiFont(11.0f, false));
        g.drawText(juce::String::fromUTF8("\xe2\x9a\x99"), studioSetupBtnBounds,
                   juce::Justification::centred, false);
      }

      // Strip title
      juce::String title = TR(slot.getName().trim());
      const bool titleIsDefault = title.isEmpty() ||
          title.equalsIgnoreCase("Slot " + juce::String(slotIndex)) ||
          title.equalsIgnoreCase("Slot " + juce::String(slotIndex + 1)) ||
          title.equalsIgnoreCase("Channel " + juce::String(slotIndex));
      if (kMp3DecksEnabled && prevMp3Loaded && prevMp3Title.isNotEmpty() && titleIsDefault)
        title = prevMp3Title;
      else if (title.isEmpty())
        title = "Slot " + juce::String(slotIndex + 1);
      int titleLeft = studioStripNumBounds.isEmpty() ? (int)plateF.getX() + 5 : studioStripNumBounds.getRight() + 3;
      int titleRight = studioSetupBtnBounds.isEmpty() ? (int)plateF.getRight() - 4 : studioSetupBtnBounds.getX() - 2;
      g.setColour(slot.isBypassed() ? t.textDim : (slot.isSoloCut() ? t.faderCapFoh : t.text));
      g.setFont(BoutiqueLookAndFeel::uiFont(11.0f, true));
      g.drawFittedText(title, titleLeft, (int)plateF.getY() + 3,
                       juce::jmax(10, titleRight - titleLeft), 15,
                       juce::Justification::centred, 1, 0.78f);

      // Key-range bar with octave ticks + colored bands
      if (!studioRangeBarBounds.isEmpty()) {
        auto rb = studioRangeBarBounds.toFloat();
        g.setColour(juce::Colour(0xFF101114));
        g.fillRoundedRectangle(rb, 2.0f);
        g.setColour(juce::Colour(0xFF2C2D31));
        for (int n = 12; n < 127; n += 12) {
          float tx = rb.getX() + (n / 127.0f) * rb.getWidth();
          g.fillRect(tx, rb.getY(), 1.0f, rb.getHeight());
        }
        for (int i = 0; i < RackSlot::kMaxChainSlots; ++i) {
          if (getLayerDisplayName(i).isEmpty()) continue;
          const auto &cs = slot.getChainSlotSettings(i);
          if (!cs.enabled.load()) continue;
          float l = (cs.lowNote.load() / 127.0f) * rb.getWidth();
          float r = (cs.highNote.load() / 127.0f) * rb.getWidth();
          float bw = juce::jmax(2.0f, r - l);
          juce::Colour lc = getLayerColor(i);
          float alpha = 0.50f + 0.50f * layerFlashAlpha[i];
          g.setColour(lc.withAlpha(alpha));
          g.fillRect(rb.getX() + l, rb.getY(), bw, rb.getHeight());
          g.setColour(lc);
          g.fillRect(rb.getX() + l, rb.getY(), 1.0f, rb.getHeight());
          g.fillRect(rb.getX() + l + bw - 1.0f, rb.getY(), 1.0f, rb.getHeight());
        }
      }
    }

    // 4. Inline Layers Stack (LAYERS · 1–3) + selDetail when focused
    if (!studioStackBounds.isEmpty()) {
      auto sb = studioStackBounds.toFloat();
      g.setColour(t.sunken);
      g.fillRoundedRectangle(sb, 4.0f);
      g.setColour(t.border);
      g.drawRoundedRectangle(sb, 4.0f, 1.0f);

      g.setColour(t.textFaint);
      g.setFont(BoutiqueLookAndFeel::condensedFont(9.0f, 0.08f));
      g.drawText(TR("LAYERS") + juce::String::fromUTF8(" \xc2\xb7 1\xe2\x80\x93" "4"),
                 (int)sb.getX() + 5, (int)sb.getY() + 3, (int)sb.getWidth() - 10, 12,
                 juce::Justification::centredLeft, false);

      const bool showRangeCol = getWidth() >= 126;
      const bool compactLayers = !showRangeCol;
      for (int i = 0; i < RackSlot::kMaxChainSlots; ++i) {
        auto row = studioLayerRowBounds[i];
        if (row.isEmpty()) continue;
        const juce::String lName = getLayerDisplayName(i);
        const bool empty = lName.isEmpty();
        const auto &cs = slot.getChainSlotSettings(i);
        const bool enabled = cs.enabled.load();
        const bool isSel = (i == selectedLayer);

        if (isSel && isFocused) {
          g.setColour(t.panelAlt);
          g.fillRoundedRectangle(row.toFloat(), 2.5f);
          g.setColour(t.borderStrong);
          g.drawRoundedRectangle(row.toFloat(), 2.5f, 1.0f);
        }

        int nameLeft = row.getX() + 6;
        if (compactLayers) {
          // Compact 3px colored left accent bar replaces number badge + dot, reclaiming ~21px for the plugin name
          g.setColour(empty ? juce::Colour(0xFF3A3B3F) : getLayerColor(i));
          g.fillRoundedRectangle((float)row.getX() + 1.0f, (float)row.getY() + 3.0f,
                                 3.0f, (float)row.getHeight() - 6.0f, 1.5f);
        } else {
          // Layer index badge (1..4)
          auto idBox = row.withWidth(14).reduced(0, 3);
          g.setColour(t.panelAlt);
          g.fillRoundedRectangle(idBox.toFloat(), 2.0f);
          g.setColour(t.textFaint);
          g.setFont(BoutiqueLookAndFeel::monoFont(8.5f, false));
          g.drawText(juce::String(i + 1), idBox, juce::Justification::centred, false);

          // Color dot
          g.setColour(empty ? juce::Colour(0xFF3A3B3F) : getLayerColor(i));
          g.fillEllipse((float)idBox.getRight() + 3.0f, (float)row.getCentreY() - 3.5f, 7.0f, 7.0f);
          nameLeft = idBox.getRight() + 13;
        }

        // Enable check box on far right
        auto enBox = studioLayerEnableBounds[i];
        if (!enBox.isEmpty()) {
          g.setColour(t.panelAlt);
          g.fillRoundedRectangle(enBox.toFloat(), 2.0f);
          g.setColour(t.border);
          g.drawRoundedRectangle(enBox.toFloat(), 2.0f, 1.0f);
          if (!empty && enabled) {
            g.setColour(t.foh);
            g.setFont(BoutiqueLookAndFeel::uiFont(compactLayers ? 8.5f : 10.0f, true));
            g.drawText(juce::String::fromUTF8("\xe2\x9c\x93"), enBox, juce::Justification::centred, false);
          }
        }

        // E button (edit GUI) — shown on wide/focused strips
        auto edBox = studioLayerEditBounds[i];
        if (!empty && !edBox.isEmpty()) {
          g.setColour(t.panelAlt);
          g.fillRoundedRectangle(edBox.toFloat(), 2.0f);
          g.setColour(t.border);
          g.drawRoundedRectangle(edBox.toFloat(), 2.0f, 1.0f);
          g.setColour(t.textDim);
          g.setFont(BoutiqueLookAndFeel::uiFont(9.0f, true));
          g.drawText("E", edBox, juce::Justification::centred, false);
        }

        int nameRight = (!edBox.isEmpty() && !empty) ? edBox.getX() - 2
                                                     : (!enBox.isEmpty() ? enBox.getX() - 2 : row.getRight() - 2);
        if (showRangeCol && !empty) {
          int rngW = 38;
          auto rngRect = juce::Rectangle<int>(nameRight - rngW, row.getY(), rngW, row.getHeight());
          g.setColour(t.textFaint);
          g.setFont(BoutiqueLookAndFeel::monoFont(8.0f, false));
          g.drawText(midiNoteName(cs.lowNote.load()) + "-" + midiNoteName(cs.highNote.load()),
                     rngRect, juce::Justification::centredRight, false);
          nameRight -= (rngW + 2);
        }

        if (!empty && !compactLayers && cs.parallel.load()) {
          auto pBadge = juce::Rectangle<int>(nameRight - 14, row.getY() + 3, 13, row.getHeight() - 6);
          g.setColour(t.iem.withAlpha(0.22f));
          g.fillRoundedRectangle(pBadge.toFloat(), 2.0f);
          g.setColour(t.iem);
          g.setFont(BoutiqueLookAndFeel::monoFont(7.5f, true));
          g.drawText("P", pBadge, juce::Justification::centred, false);
          nameRight -= 16;
        }

        const int nameW = juce::jmax(0, nameRight - nameLeft);
        if (nameW > 4) {
          auto nameRect = juce::Rectangle<int>(nameLeft, row.getY() + 2, nameW, row.getHeight() - 4);
          if (empty) {
            g.setColour(t.borderStrong);
            g.drawRoundedRectangle(nameRect.toFloat(), 2.0f, 0.8f);
            g.setColour(t.accent);
            g.setFont(BoutiqueLookAndFeel::uiFont(compactLayers ? 8.5f : 9.0f, false));
            g.drawFittedText(compactLayers ? TR("+ Add") : TR("+ Load instrument"), nameRect.reduced(2, 0),
                             juce::Justification::centredLeft, 1, 0.72f);
          } else {
            g.setColour(enabled ? t.text : t.textFaint);
            g.setFont(BoutiqueLookAndFeel::uiFont(compactLayers ? 9.0f : 9.5f, false));
            g.drawFittedText(lName, nameRect, juce::Justification::centredLeft, 1, 0.72f);
          }
        }
      }

      // Focused detail section (selDetail)
      if (isFocused && !studioSelRangeBounds.isEmpty()) {
        int divY = studioSelRangeBounds.getY() - 18;
        g.setColour(t.border);
        g.drawHorizontalLine(divY, sb.getX() + 4.0f, sb.getRight() - 4.0f);

        const juce::String selName = getLayerDisplayName(selectedLayer);
        juce::String hdr = "SEL L" + juce::String(selectedLayer + 1) +
                           (selName.isNotEmpty() ? (" - " + selName) : " - EMPTY");
        g.setColour(t.textFaint);
        g.setFont(BoutiqueLookAndFeel::condensedFont(8.5f, 0.08f));
        g.drawFittedText(hdr, (int)sb.getX() + 5, divY + 2, (int)sb.getWidth() - 56, 14,
                         juce::Justification::centredLeft, 1, 0.8f);

        // Interactive key-range bar with draggable handles
        auto sr = studioSelRangeBounds.toFloat();
        g.setColour(juce::Colour(0xFF101114));
        g.fillRoundedRectangle(sr, 2.0f);
        const auto &scs = slot.getChainSlotSettings(selectedLayer);
        float l = (scs.lowNote.load() / 127.0f) * sr.getWidth();
        float r = (scs.highNote.load() / 127.0f) * sr.getWidth();
        float bw = juce::jmax(2.0f, r - l);
        juce::Colour lc = getLayerColor(selectedLayer);
        g.setColour(lc.withAlpha(0.45f));
        g.fillRect(sr.getX() + l, sr.getY(), bw, sr.getHeight());
        g.setColour(juce::Colour(0xFFE6E6E6).withAlpha(0.9f));
        g.fillRoundedRectangle(sr.getX() + l - 2.0f, sr.getY() + 1.0f, 5.0f, sr.getHeight() - 2.0f, 1.0f);
        g.fillRoundedRectangle(sr.getX() + r - 3.0f, sr.getY() + 1.0f, 5.0f, sr.getHeight() - 2.0f, 1.0f);

        g.setColour(t.textFaint);
        g.setFont(BoutiqueLookAndFeel::condensedFont(8.0f, 0.06f));
        g.drawText(TR_ID("drawtext:7de16d6e", "TRIM"), (int)sb.getX() + 5, studioSelRangeBounds.getBottom() + 4, 28, 14,
                   juce::Justification::centredLeft, false);
      }
    }

    // 5. Vertical console scribble tape along the left of the fader (sized to fit label)
    if (!studioTapeBounds.isEmpty()) {
      const bool dimmed = slot.isBypassed();
      juce::String tapeLabel = TR(slot.getName().trim());
      bool isDefaultName = tapeLabel.isEmpty() ||
          tapeLabel.equalsIgnoreCase("Slot " + juce::String(slotIndex)) ||
          tapeLabel.equalsIgnoreCase("Slot " + juce::String(slotIndex + 1)) ||
          tapeLabel.equalsIgnoreCase("Channel " + juce::String(slotIndex));
      if (kMp3DecksEnabled && prevMp3Loaded && prevMp3Title.isNotEmpty()) {
        tapeLabel = prevMp3Title;
        isDefaultName = false;
      } else if (tapeLabel.isEmpty()) {
        tapeLabel = "Strip " + juce::String(slotIndex);
      }

      static const juce::String kTapeFontName = []() -> juce::String {
        auto names = juce::Font::findAllTypefaceNames();
        for (const char *candidate : {"Segoe Print", "Ink Free", "Bradley Hand ITC", "Bahnschrift"}) {
          if (names.contains(candidate))
            return candidate;
        }
        return juce::Font::getDefaultSansSerifFontName();
      }();

      const float maxTapeH = (float)studioTapeBounds.getHeight();
      const float tapeW = (float)studioTapeBounds.getWidth();
      const float fontSize = juce::jlimit(13.5f, 16.5f, tapeW * 0.84f);
      const juce::Font tapeFont(juce::FontOptions(kTapeFontName, fontSize, juce::Font::bold));

      juce::GlyphArrangement ga;
      ga.addLineOfText(tapeFont, tapeLabel, 0.0f, 0.0f);
      const float measuredW = ga.getBoundingBox(0, -1, true).getWidth();
      const float desiredH = juce::jlimit(juce::jmin(56.0f, maxTapeH), maxTapeH, measuredW + 26.0f);
      const float tapeY = studioTapeBounds.getCentreY() - desiredH * 0.5f;
      const juce::Rectangle<float> tf((float)studioTapeBounds.getX(), tapeY, tapeW, desiredH);

      g.setColour(juce::Colours::black.withAlpha(0.35f));
      g.fillRoundedRectangle(tf.translated(1.0f, 1.0f), 1.5f);
      g.setColour(juce::Colour(0xFFDDD7C8).withAlpha(dimmed ? 0.45f : 0.90f));
      g.fillRoundedRectangle(tf, 1.5f);
      g.setColour(juce::Colour(0xFF9F9888).withAlpha(dimmed ? 0.35f : 0.65f));
      g.drawRoundedRectangle(tf, 1.5f, 0.75f);
      if (hasDistinctColor) {
        g.setColour(categoryCol.withAlpha(dimmed ? 0.40f : 0.88f));
        g.fillRect(tf.getX() + 1.0f, tf.getY() + 1.0f, tf.getWidth() - 2.0f, 3.0f);
      }

      g.saveState();
      g.reduceClipRegion(tf.toNearestInt().reduced(1, 5));
      g.addTransform(juce::AffineTransform::rotation(
          -juce::MathConstants<float>::halfPi, tf.getCentreX(), tf.getCentreY()));

      g.setFont(tapeFont);
      g.setColour(juce::Colour(0xFF15171C).withAlpha(isDefaultName ? 0.62f : (dimmed ? 0.55f : 0.94f)));

      const int textLen = juce::jmax(20, (int)desiredH - 14);
      const int textH = juce::jmax(14, (int)tapeW);
      g.drawFittedText(tapeLabel,
                       (int)tf.getCentreX() - textLen / 2,
                       (int)tf.getCentreY() - textH / 2,
                       textLen, textH,
                       juce::Justification::centred, 1, 0.78f);
      g.restoreState();
    }
  } else {
    // --- FRONT PANEL (ORIGINAL) NAMEPLATE ---
    auto nameplateRect = juce::Rectangle<float>(3.0f, 107.0f, bounds.getWidth() - 5.0f, 32.0f);
    Fanfare::ModalFrame::paintRecessedWell(g, nameplateRect, 2.5f);

    if (hasDistinctColor) {
      if (isCustomColor) {
        g.setColour(categoryCol.withAlpha(slot.isBypassed() ? 0.06f : 0.16f));
        g.fillRoundedRectangle(nameplateRect.reduced(1.0f), 2.0f);
      }
      g.setColour(slot.isBypassed() ? categoryCol.withAlpha(0.35f) : categoryCol);
      g.fillRect(nameplateRect.getX() + 1.0f, nameplateRect.getY() + 2.0f,
                 3.0f, nameplateRect.getHeight() - 4.0f);
    }

    g.setColour(slot.isBypassed() ? t.textDim : (slot.isSoloCut() ? t.faderCapFoh : t.text));
    g.setFont(BoutiqueLookAndFeel::condensedFont(12.5f, 0.03f));
    juce::String plateTitle = TR(slot.getName().trim());
    const bool plateIsDefault = plateTitle.isEmpty() ||
        plateTitle.equalsIgnoreCase("Slot " + juce::String(slotIndex)) ||
        plateTitle.equalsIgnoreCase("Slot " + juce::String(slotIndex + 1)) ||
        plateTitle.equalsIgnoreCase("Channel " + juce::String(slotIndex));
    if (kMp3DecksEnabled && prevMp3Loaded && prevMp3Title.isNotEmpty() && plateIsDefault)
      plateTitle = prevMp3Title;
    if (!isReturn && !isMonitorIn)
      plateTitle = juce::String(slotIndex) + " " + plateTitle;
    g.drawFittedText(plateTitle.toUpperCase(),
                     (int)nameplateRect.getX() + 4, (int)nameplateRect.getY() + 2,
                     (int)nameplateRect.getWidth() - 8, 16,
                     juce::Justification::centred, 1, 0.78f);

    if (isReturn) {
      g.setColour(t.engrave);
      g.setFont(BoutiqueLookAndFeel::condensedFont(10.5f, 0.06f));
      auto vacantArea = slotBtns[2].getBounds();
      if (!vacantArea.isEmpty())
        g.drawFittedText(TR("AUX RETURN"), vacantArea, juce::Justification::centred, 1, 0.80f);
    }
  }

  // Dedicated stereo segmented LED meter beside the fader
  if (!cachedMeterArea.isEmpty()) {
    drawVerticalMeter(g, cachedMeterArea, curLeft, curRight,
                      t.meterLow, t.meterMid, t.meterPeak);
  }

  // Subtle 2px per-strip DSP load bar at bottom edge
  {
    float load = juce::jlimit(0.0f, 1.0f, slot.getCpuUsage());
    if (load > 0.005f) {
      juce::Colour loadCol = (load < 0.6f) ? t.meterLow
                           : (load < 0.85f ? t.meterMid : t.meterPeak);
      g.setColour(loadCol.withAlpha(0.85f));
      g.fillRect(bounds.getX() + 2.0f, bounds.getBottom() - 2.5f,
                 (bounds.getWidth() - 4.0f) * load, 2.0f);
    }
  }
}

void RackSlotComponent::drawVerticalMeter(juce::Graphics &g, juce::Rectangle<int> area,
                                          float L, float R, juce::Colour low,
                                          juce::Colour mid, juce::Colour high) {
  if (area.isEmpty())
    return;
  int segs = juce::jlimit(24, FanfareConstants::kMeterSegments, area.getHeight() / 4);
  BoutiqueLookAndFeel::drawStereoSegmentedMeter(g, area.toFloat(), L, R, segs, low, mid, high);
}

void RackSlotComponent::resized() {
  if (isCollapsed) {
    for (int i = 0; i < RackSlot::kMaxChainSlots; ++i) {
      slotBtns[i].setVisible(false);
      editGuiBtns[i].setVisible(false);
    }
    inputSelector.setVisible(false);
    outputSelector.setVisible(false);
    bypassButton.setVisible(false);
    soloButton.setVisible(false);
    fohRoutingBtn.setVisible(false);
    iemRoutingBtn.setVisible(false);
    ccButton.setVisible(false);
    noteRangeButton.setVisible(false);
    customizeButton.setVisible(false);
    arpButton.setVisible(false);
    samplerButton.setVisible(false);
    synthButton.setVisible(false);
    mp3Button.setVisible(false);
    quadraButton.setVisible(false);
    saveStripBtn.setVisible(false);
    loadStripBtn.setVisible(false);
    stripMenuBtn.setVisible(false);
    linkButton.setVisible(false);
    channelSlider.setVisible(false);
    iemSlider.setVisible(false);
    iemOffsetKnob.setVisible(false);
    noteRangeLabel.setVisible(false);
    collapseBtn.setVisible(false);
    pinButton.setVisible(false);
    layerTrimSlider.setVisible(false);
    layerChangeLinkBtn.setVisible(false);
    keyboardRangeBtn.setVisible(false);
    changeInstBtn.setVisible(false);
    editLayerGuiBtn.setVisible(false);
    faderTargetBtn.setVisible(false);
    studioStackHeadBounds = {};
    studioInChipBounds = {};
    studioOutChipBounds = {};
    studioPlateBounds = {};
    studioStackBounds = {};
    studioSelRangeBounds = {};

    if (isUnusedEmptyStrip()) {
      expandBtn.setVisible(false);
      collapsedMuteBtn.setVisible(false);
      collapsedSoloBtn.setVisible(false);
      midiLed.setVisible(false);
      mp3BadgeBtn.setVisible(false);
      cachedMeterArea = {};
      setTooltip("Empty Strip " + juce::String(slotIndex + 1) +
                 " - Click to expand next strip (Right-click to choose any empty strip)");
      return;
    }

    setTooltip(juce::String());
    expandBtn.setVisible(true);
    expandBtn.setBounds(2, 5, getWidth() - 4, 20);

    collapsedMuteBtn.setVisible(true);
    collapsedMuteBtn.setBounds(2, getHeight() - 25, getWidth() - 4, 20);
    collapsedMuteBtn.setToggleState(slot.isBypassed(), juce::dontSendNotification);
    // A collapsed strip is only 28px wide, so solo stacks above mute.
    collapsedSoloBtn.setVisible(true);
    collapsedSoloBtn.setBounds(2, getHeight() - 47, getWidth() - 4, 20);
    collapsedSoloBtn.setToggleState(slot.isSoloed(), juce::dontSendNotification);

    const bool showMp3Badge =
        kMp3DecksEnabled && !isReturn && !isMonitorIn && slot.getMp3Player().hasAnyTracks();
    mp3BadgeBtn.setCompact(true);
    mp3BadgeBtn.setVisible(showMp3Badge);
    if (showMp3Badge) {
      mp3BadgeBtn.setBounds(2, 27, getWidth() - 4, 18);
      midiLed.setVisible(true);
      midiLed.setBounds(getWidth() / 2 - 4, 48, 8, 8);
      cachedMeterArea = juce::Rectangle<int>(getWidth() - 7, 58, 5, juce::jmax(0, getHeight() - 110));
    } else {
      midiLed.setVisible(true);
      midiLed.setBounds(getWidth() / 2 - 4, 27, 8, 8);
      cachedMeterArea = juce::Rectangle<int>(getWidth() - 7, 38, 5, juce::jmax(0, getHeight() - 90));
    }
    return;
  }

  // Expanded mode
  setTooltip(juce::String());
  expandBtn.setVisible(false);
  collapsedMuteBtn.setVisible(false);
  collapsedSoloBtn.setVisible(false);

  const bool studio = ThemeManager::isStudio();
  for (int i = 0; i < (isReturn ? 2 : RackSlot::kMaxChainSlots); ++i) {
    slotBtns[i].setVisible(!studio);
    editGuiBtns[i].setVisible(!studio);
  }
  inputSelector.setVisible(!studio && !isReturn);
  outputSelector.setVisible(!studio && !isReturn);
  bypassButton.setVisible(true);
  soloButton.setVisible(true);
  fohRoutingBtn.setVisible(true);
  iemRoutingBtn.setVisible(true);
  channelSlider.setVisible(true);
  ccButton.setVisible(!isReturn);
  noteRangeButton.setVisible(!isReturn);
  noteRangeLabel.setVisible(!isReturn);
  customizeButton.setVisible(!isReturn && !isMonitorIn);
  arpButton.setVisible(!isReturn && !isMonitorIn);
  samplerButton.setVisible(!isReturn && !isMonitorIn);
  mp3Button.setVisible(!isReturn && !isMonitorIn);
  quadraButton.setVisible(!isReturn && !isMonitorIn);
  synthButton.setVisible(!isReturn && !isMonitorIn && !studio);
  saveStripBtn.setVisible(!isReturn && !studio);
  loadStripBtn.setVisible(!isReturn && !studio);
  stripMenuBtn.setVisible(false);
  iemOffsetKnob.setVisible(isAccordion);
  linkButton.setVisible(false);
  iemSlider.setVisible(false);
  midiLed.setVisible(true);

  const bool showFocusDetail = studio && isFocused && !isReturn && !isMonitorIn;
  layerTrimSlider.setVisible(showFocusDetail);
  layerChangeLinkBtn.setVisible(showFocusDetail);
  keyboardRangeBtn.setVisible(showFocusDetail);
  changeInstBtn.setVisible(showFocusDetail);
  editLayerGuiBtn.setVisible(showFocusDetail);
  faderTargetBtn.setVisible(studio);

  const bool showMp3Badge =
      kMp3DecksEnabled && !isReturn && !isMonitorIn && slot.getMp3Player().hasAnyTracks();
  mp3BadgeBtn.setCompact(false);
  mp3BadgeBtn.setVisible(showMp3Badge);

  auto bounds = getLocalBounds();
  bounds.removeFromTop(5); // clear 3px top tape + bevel

  if (studio) {
    auto inner = bounds.reduced(4, 0);

    // 1. Stack Head (22px)
    studioStackHeadBounds = inner.removeFromTop(20);
    collapseBtn.setVisible(!isReturn);
    if (!isReturn) {
      collapseBtn.setBounds(studioStackHeadBounds.getRight() - 18,
                            studioStackHeadBounds.getY() + 1, 18, 18);
      collapseBtn.toFront(true);
      midiLed.setBounds(collapseBtn.getX() - 12,
                        studioStackHeadBounds.getCentreY() - 4, 8, 8);
    } else {
      midiLed.setBounds(studioStackHeadBounds.getRight() - 10,
                        studioStackHeadBounds.getCentreY() - 4, 8, 8);
    }
    inner.removeFromTop(2);

    // 2. I/O Chips (20px) - hidden on Aux Returns (they receive internal aux buses, not hardware inputs)
    if (!isReturn) {
      auto ioRow = inner.removeFromTop(18);
      int half = (ioRow.getWidth() - 3) / 2;
      studioInChipBounds = ioRow.removeFromLeft(half);
      ioRow.removeFromLeft(3);
      studioOutChipBounds = ioRow;
      inner.removeFromTop(4);
    } else {
      studioInChipBounds = {};
      studioOutChipBounds = {};
    }

    // 3. Nameplate (52px for normal strips, 36px for return)
    studioPlateBounds = inner.removeFromTop(isReturn ? 36 : 52);
    int numSz = (getWidth() < 120) ? 18 : 22;
    studioStripNumBounds = juce::Rectangle<int>(
        studioPlateBounds.getX() + 4, studioPlateBounds.getY() + 4, numSz, numSz);
    studioSetupBtnBounds = juce::Rectangle<int>(
        studioPlateBounds.getRight() - 20, studioPlateBounds.getY() + 3, 17, 17);
    if (!isReturn) {
      int rbLeft = studioStripNumBounds.getRight() + 4;
      int rbRight = studioPlateBounds.getRight() - 4;
      studioRangeBarBounds = juce::Rectangle<int>(
          rbLeft, studioPlateBounds.getY() + 21,
          juce::jmax(16, rbRight - rbLeft), 11);
      noteRangeLabel.setBounds(rbLeft, studioPlateBounds.getY() + 34,
                               juce::jmax(16, rbRight - rbLeft), 14);
    } else {
      studioRangeBarBounds = {};
    }
    inner.removeFromTop(4);

    // 4. Bottom MUTE / FOH / IEM (64px) + ctrlRow (20px)
    auto buttonArea = bounds.removeFromBottom(64);
    const int btnHeight = 21;
    auto muteRow = buttonArea.removeFromTop(btnHeight).reduced(3, 1);
    soloButton.setBounds(muteRow.removeFromLeft(22));
    muteRow.removeFromLeft(2);
    if (!isReturn) {
      pinButton.setVisible(true);
      pinButton.setBounds(muteRow.removeFromLeft(22));
      muteRow.removeFromLeft(2);
    } else {
      pinButton.setVisible(false);
    }
    bypassButton.setBounds(muteRow);
    fohRoutingBtn.setBounds(buttonArea.removeFromTop(btnHeight).reduced(3, 1));
    iemRoutingBtn.setBounds(buttonArea.removeFromTop(btnHeight).reduced(3, 1));

    if (!isReturn) {
      if (isMonitorIn) {
        auto ctrlRow1 = bounds.removeFromBottom(20);
        int colWidth = ctrlRow1.getWidth() / 2;
        ccButton.setBounds(ctrlRow1.removeFromLeft(colWidth).reduced(2, 1));
        noteRangeButton.setBounds(ctrlRow1.reduced(2, 1));
      } else {
        auto quadraRow = bounds.removeFromBottom(21);
        auto ctrlRow2 = bounds.removeFromBottom(20);
        auto ctrlRow1 = bounds.removeFromBottom(20);
        int w1 = ctrlRow1.getWidth() / 3;
        ccButton.setBounds(ctrlRow1.removeFromLeft(w1).reduced(2, 1));
        customizeButton.setBounds(ctrlRow1.removeFromLeft(w1).reduced(1, 1));
        noteRangeButton.setBounds(ctrlRow1.reduced(2, 1));
        int w2 = ctrlRow2.getWidth() / 3;
        arpButton.setBounds(ctrlRow2.removeFromLeft(w2).reduced(2, 1));
        samplerButton.setBounds(ctrlRow2.removeFromLeft(w2).reduced(1, 1));
        mp3Button.setBounds(ctrlRow2.reduced(2, 1));
        quadraButton.setBounds(quadraRow.reduced(2, 1));
      }
    }
    bounds.removeFromBottom(3);

    // Synchronize inner bounds bottom with bounds bottom
    inner = inner.withBottom(bounds.getBottom());

    // 5. Fixed 4-slot Inline Layers Stack (LAYERS · 1–4) — keeps all 24 strip faders level!
    if (!isReturn && !isMonitorIn) {
      constexpr int kBaseStackH = 114;
      constexpr int kFocusedStackH = 192;
      constexpr int kMinFaderAreaH = 150;
      const bool fitFocusDetail =
          isFocused && (inner.getHeight() - kFocusedStackH >= kMinFaderAreaH);
      layerTrimSlider.setVisible(fitFocusDetail);
      layerChangeLinkBtn.setVisible(fitFocusDetail);
      keyboardRangeBtn.setVisible(fitFocusDetail);
      changeInstBtn.setVisible(fitFocusDetail);
      editLayerGuiBtn.setVisible(fitFocusDetail);

      const int stackH = fitFocusDetail ? kFocusedStackH : kBaseStackH;
      studioStackBounds = inner.removeFromBottom(juce::jmin(stackH, juce::jmax(kBaseStackH, inner.getHeight() - kMinFaderAreaH)));
      auto sb = studioStackBounds.reduced(4, 3);
      sb.removeFromTop(14); // "LAYERS · 1–4" header
      const bool compactLayers = getWidth() < 126;
      for (int i = 0; i < RackSlot::kMaxChainSlots; ++i) {
        studioLayerRowBounds[i] = sb.removeFromTop(21);
        if (i + 1 < RackSlot::kMaxChainSlots)
          sb.removeFromTop(2);
        auto r = studioLayerRowBounds[i];
        if (compactLayers) {
          studioLayerEnableBounds[i] = r.removeFromRight(14).reduced(0, 3);
          r.removeFromRight(2);
          studioLayerEditBounds[i] = r.removeFromRight(16).reduced(0, 3);
        } else {
          studioLayerEnableBounds[i] = r.removeFromRight(18).reduced(0, 2);
          r.removeFromRight(2);
          studioLayerEditBounds[i] = r.removeFromRight(22).reduced(0, 2);
        }
      }
      if (fitFocusDetail) {
        sb.removeFromTop(4);
        auto hdrRow = sb.removeFromTop(14);
        layerChangeLinkBtn.setBounds(hdrRow.removeFromRight(52));
        sb.removeFromTop(2);
        studioSelRangeBounds = sb.removeFromTop(15);
        sb.removeFromTop(3);
        auto trimRow = sb.removeFromTop(16);
        trimRow.removeFromLeft(30); // "TRIM" label
        layerTrimSlider.setBounds(trimRow);
        sb.removeFromTop(3);
        auto actionRow = sb.removeFromTop(20);
        const int thirdW = (actionRow.getWidth() - 6) / 3;
        keyboardRangeBtn.setBounds(actionRow.removeFromLeft(thirdW));
        actionRow.removeFromLeft(3);
        changeInstBtn.setBounds(actionRow.removeFromLeft(thirdW));
        actionRow.removeFromLeft(3);
        editLayerGuiBtn.setBounds(actionRow);
        syncFocusedLayerControls();
      } else {
        studioSelRangeBounds = {};
      }
      inner.removeFromBottom(4);
    } else {
      studioStackBounds = {};
      studioSelRangeBounds = {};
      for (int i = 0; i < RackSlot::kMaxChainSlots; ++i) {
        studioLayerRowBounds[i] = {};
        studioLayerEditBounds[i] = {};
        studioLayerEnableBounds[i] = {};
      }
    }

    // 6. Fader & Meter in remaining middle area
    auto faderArea = inner.reduced(2, 2);
    if (showMp3Badge) {
      mp3BadgeBtn.setBounds(faderArea.removeFromTop(21).reduced(2, 0));
      faderArea.removeFromTop(3);
    }
    if (isAccordion) {
      int knobSize = 38;
      iemOffsetKnob.setBounds(faderArea.getCentreX() - knobSize / 2, faderArea.getY(),
                              knobSize, knobSize);
      faderArea.removeFromTop(knobSize + 4);
    }
    auto targetRow = faderArea.removeFromTop(17);
    faderTargetBtn.setBounds(targetRow.withSizeKeepingCentre(44, 16));
    faderArea.removeFromTop(2);
    auto faderBox = faderArea.reduced(0, 4);
    int meterW = 10;
    int faderW = 26;
    const bool showTape = !isReturn && !isMonitorIn &&
                          faderBox.getWidth() >= 62 && faderBox.getHeight() >= 76;
    if (showTape) {
      const int tapeW = (faderBox.getWidth() >= 96) ? 22 : 19;
      const int gap1 = 3;
      const int gap2 = 5;
      const int totalW = tapeW + gap1 + faderW + gap2 + meterW;
      const int startX = faderBox.getCentreX() - totalW / 2;
      studioTapeBounds = juce::Rectangle<int>(
          startX, faderBox.getY() + 6, tapeW, juce::jmax(44, faderBox.getHeight() - 12));
      const int faderX = startX + tapeW + gap1;
      channelSlider.setBounds(faderX, faderBox.getY(), faderW, faderBox.getHeight());
      cachedMeterArea = juce::Rectangle<int>(faderX + faderW + gap2, faderBox.getY() + 2,
                                             meterW, juce::jmax(16, faderBox.getHeight() - 4));
    } else {
      studioTapeBounds = {};
      int pairW = faderW + 6 + meterW;
      int pairX = faderBox.getCentreX() - pairW / 2;
      channelSlider.setBounds(pairX, faderBox.getY(), faderW, faderBox.getHeight());
      cachedMeterArea = juce::Rectangle<int>(pairX + faderW + 6, faderBox.getY() + 2,
                                             meterW, juce::jmax(16, faderBox.getHeight() - 4));
    }
    return;
  }

  // --- FRONT PANEL (ORIGINAL) LAYOUT ---
  // Top area: plugin rows + input selector + output selector
  // Aux Returns keep three rows: two buttons plus the AUX RETURN vacancy.
  const int slotRows = isReturn ? 3 : RackSlot::kMaxChainSlots;
  auto topArea = bounds.removeFromTop(20 * (slotRows + 2));
  for (int i = 0; i < slotRows; ++i) {
    auto row = topArea.removeFromTop(20).reduced(3, 1);
    if (i == 0) {
      auto collapseBounds = row.removeFromRight(19);
      row.removeFromRight(1);
      collapseBtn.setBounds(collapseBounds);
      collapseBtn.setVisible(true);
      collapseBtn.toFront(true);
    }
    int editBtnWidth = juce::jlimit(18, 22, (int)(row.getWidth() * 0.21f));
    editGuiBtns[i].setBounds(row.removeFromRight(editBtnWidth));
    row.removeFromRight(1);
    slotBtns[i].setBounds(row);
  }

  auto inputRow = topArea.removeFromTop(20).reduced(3, 1);
  auto ledBox = inputRow.removeFromRight(12);
  midiLed.setBounds(ledBox.withSizeKeepingCentre(8, 8));
  inputRow.removeFromRight(1);
  inputSelector.setBounds(inputRow);

  auto outputRow = topArea.removeFromTop(20).reduced(3, 1);
  outputSelector.setBounds(outputRow);

  // Reserve Strip Nameplate well
  const auto nameplateWell = bounds.removeFromTop(36);
  noteRangeLabel.setBounds(4, nameplateWell.getY() + 18, getWidth() - 8, 14);

  // Bottom area: MUTE / FOH / IEM caps
  auto buttonArea = bounds.removeFromBottom(64);
  const int btnHeight = 21;
  auto muteRow = buttonArea.removeFromTop(btnHeight).reduced(3, 1);
  soloButton.setBounds(muteRow.removeFromLeft(22));
  muteRow.removeFromLeft(2);
  if (!isReturn) {
    pinButton.setVisible(true);
    pinButton.setBounds(muteRow.removeFromLeft(22));
    muteRow.removeFromLeft(2);
  } else {
    pinButton.setVisible(false);
  }
  bypassButton.setBounds(muteRow);
  fohRoutingBtn.setBounds(buttonArea.removeFromTop(btnHeight).reduced(3, 1));
  iemRoutingBtn.setBounds(buttonArea.removeFromTop(btnHeight).reduced(3, 1));

  // CC / KEY / DYN row above MUTE (in Studio: CC / DYN / KEY / ... menu)
  auto ctrlRow = bounds.removeFromBottom(20);
  if (studio && !isReturn) {
    if (isMonitorIn) {
      int colWidth = ctrlRow.getWidth() / 3;
      ccButton.setBounds(ctrlRow.removeFromLeft(colWidth).reduced(2, 1));
      noteRangeButton.setBounds(ctrlRow.removeFromLeft(colWidth).reduced(1, 1));
      stripMenuBtn.setBounds(ctrlRow.reduced(2, 1));
    } else {
      int colWidth = ctrlRow.getWidth() / 4;
      ccButton.setBounds(ctrlRow.removeFromLeft(colWidth).reduced(2, 1));
      customizeButton.setBounds(ctrlRow.removeFromLeft(colWidth).reduced(1, 1));
      noteRangeButton.setBounds(ctrlRow.removeFromLeft(colWidth).reduced(1, 1));
      stripMenuBtn.setBounds(ctrlRow.reduced(2, 1));
    }
  } else {
    int colWidth = ctrlRow.getWidth() / 3;
    ccButton.setBounds(ctrlRow.removeFromLeft(colWidth).reduced(2, 1));
    noteRangeButton.setBounds(ctrlRow.removeFromLeft(colWidth).reduced(1, 1));
    customizeButton.setBounds(ctrlRow.reduced(2, 1));
  }

  bounds.removeFromBottom(2);
  if (!isReturn && !isMonitorIn) {
    auto quadraRow = bounds.removeFromBottom(20);
    quadraButton.setBounds(quadraRow.reduced(3, 1));
    bounds.removeFromBottom(2);
  }
  auto faderArea = bounds.reduced(2, 2);
  if (showMp3Badge) {
    mp3BadgeBtn.setBounds(faderArea.removeFromTop(21).reduced(2, 0));
    faderArea.removeFromTop(3);
  }

  // Side utility buttons (Front Panel) + dedicated non-overlapping fader & stereo LED meter
  const int w = getWidth();
  const bool hasSideBtns = (!isReturn && !isMonitorIn);
  constexpr int kMinCenterSpan = 36;
  const int availSide = juce::jmax(0, (w - 10 - kMinCenterSpan) / 2);
  const int sideWidth = hasSideBtns ? juce::jlimit(22, 38, availSide) : 4;
  const int leftX = 3;
  const int stackTop = juce::jmax(faderArea.getY(), faderArea.getCentreY() - 50);

  arpButton.setBounds(leftX, stackTop, sideWidth, 22);
  samplerButton.setBounds(leftX, stackTop + 26, sideWidth, 22);
  synthButton.setBounds(leftX, stackTop + 52, sideWidth, 22);
  mp3Button.setVisible(kMp3DecksEnabled && !isReturn && !isMonitorIn);
  mp3Button.setBounds(leftX, stackTop + 78, sideWidth, 22);

  if (!isReturn) {
    const int utilW = hasSideBtns ? sideWidth : juce::jlimit(22, 36, availSide);
    saveStripBtn.setBounds(w - utilW - 3, stackTop, utilW, 22);
    loadStripBtn.setBounds(w - utilW - 3, stackTop + 26, utilW, 22);
  }

  const int centerSpanLeft = hasSideBtns ? (leftX + sideWidth + 2) : 6;
  const int centerSpanRight = (!isReturn) ? (saveStripBtn.getX() - 2) : (w - 6);
  const int centerSpanW = juce::jmax(28, centerSpanRight - centerSpanLeft);

  const int meterW = juce::jlimit(8, 13, centerSpanW / 4);
  const int faderW = juce::jlimit(18, 28, centerSpanW - meterW - 3);
  const int pairW = faderW + 3 + meterW;
  const int pairX = centerSpanLeft + juce::jmax(0, (centerSpanW - pairW) / 2);

  if (isAccordion) {
    int knobSize = 38;
    iemOffsetKnob.setBounds(pairX + (pairW - knobSize) / 2, faderArea.getY(),
                            knobSize, knobSize);
    faderArea.removeFromTop(knobSize + 4);
  }

  channelSlider.setBounds(pairX, faderArea.getY(), faderW, faderArea.getHeight());
  iemSlider.setVisible(false);
  cachedMeterArea = juce::Rectangle<int>(pairX + faderW + 3, faderArea.getY() + 4,
                                         meterW, juce::jmax(16, faderArea.getHeight() - 8));
}

void RackSlotComponent::setSpecialModes(bool monitorIn, bool accordion, bool returns) {
  isMonitorIn = monitorIn;
  isAccordion = accordion;
  isReturn = returns;

  if (isCollapsed)
    return;

  linkButton.setVisible(false);
  iemSlider.setVisible(false);
  iemOffsetKnob.setVisible(isAccordion);

  customizeButton.setVisible(!isReturn && !isMonitorIn);
  arpButton.setVisible(!isReturn && !isMonitorIn);
  samplerButton.setVisible(!isReturn && !isMonitorIn);
  synthButton.setVisible(!isReturn && !isMonitorIn);

  ccButton.setVisible(!isReturn);
  noteRangeButton.setVisible(!isReturn);
  noteRangeLabel.setVisible(!isReturn);
  saveStripBtn.setVisible(!isReturn);
  loadStripBtn.setVisible(!isReturn);
  inputSelector.setVisible(!isReturn && !ThemeManager::isStudio());
  outputSelector.setVisible(!isReturn && !ThemeManager::isStudio());

  resized();
}

juce::ComboBox &RackSlotComponent::getInputSelector() { return inputSelector; }

juce::Rectangle<int> RackSlotComponent::getNoteRangeButtonBounds() {
  if (noteRangeButton.isVisible() && !noteRangeButton.getBounds().isEmpty())
    return getLocalArea(this, noteRangeButton.getBounds());
  if (noteRangeLabel.isVisible() && !noteRangeLabel.getBounds().isEmpty())
    return getLocalArea(this, noteRangeLabel.getBounds());
  return getLocalArea(this, stripMenuBtn.getBounds());
}

void RackSlotComponent::mouseDoubleClick(const juce::MouseEvent &e) {
  if (!isCollapsed && (studioPlateBounds.contains(e.getPosition()) ||
                       studioTapeBounds.contains(e.getPosition()) ||
                       (!ThemeManager::isStudio() && e.y >= 105 && e.y <= 140))) {
    showRenameDialog();
    return;
  }
  if (onOpenEditor)
    onOpenEditor(0);
}

void RackSlotComponent::mouseEnter(const juce::MouseEvent &) {
  if (isCollapsed && isUnusedEmptyStrip())
    repaint();
}

void RackSlotComponent::mouseExit(const juce::MouseEvent &) {
  if (isCollapsed && isUnusedEmptyStrip())
    repaint();
}

void RackSlotComponent::mouseMove(const juce::MouseEvent &e) {
  if (isCollapsed && isUnusedEmptyStrip()) {
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
    return;
  }
  if (!isCollapsed && e.x >= getWidth() - 6) {
    setMouseCursor(juce::MouseCursor::LeftRightResizeCursor);
    return;
  }
  if (!isCollapsed && ThemeManager::isStudio()) {
    const auto pt = e.getPosition();
    for (int i = 0; i < RackSlot::kMaxChainSlots; ++i) {
      if (studioLayerRowBounds[i].contains(pt)) {
        const juce::String lName = getLayerDisplayName(i);
        if (lName.isNotEmpty()) {
          const auto &cs = slot.getChainSlotSettings(i);
          setTooltip("L" + juce::String(i + 1) + ": " + lName + " (" +
                     midiNoteName(cs.lowNote.load()) + " - " +
                     midiNoteName(cs.highNote.load()) + ")");
        } else {
          setTooltip(TR_ID("tooltip:7c885976", "Layer ") + juce::String(i + 1) + ": Click to load an instrument or FX");
        }
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
        return;
      }
    }
    setTooltip(juce::String());
  }
  setMouseCursor(juce::MouseCursor::NormalCursor);
}

void RackSlotComponent::mouseWheelMove(const juce::MouseEvent &e,
                                       const juce::MouseWheelDetails &wheel) {
  if (onHorizontalScroll) {
    if (std::abs(wheel.deltaX) > 0.001f) {
      onHorizontalScroll(juce::roundToInt(-wheel.deltaX * 260.0f));
      return;
    }
    const auto rel = e.getEventRelativeTo(this);
    if (isCollapsed || e.mods.isShiftDown() || rel.y < 145) {
      if (std::abs(wheel.deltaY) > 0.001f) {
        onHorizontalScroll(juce::roundToInt(-wheel.deltaY * 220.0f));
        return;
      }
    }
  }
  juce::Component::mouseWheelMove(e, wheel);
}

void RackSlotComponent::mouseDown(const juce::MouseEvent &e) {
  if (isCollapsed) {
    if (isUnusedEmptyStrip() && e.mods.isRightButtonDown() &&
        onRightClickUnusedEmpty) {
      onRightClickUnusedEmpty();
      return;
    }
    if (!e.mods.isRightButtonDown() || isUnusedEmptyStrip()) {
      setCollapsed(false);
    }
    return;
  }

  // Right-edge grab handle to resize expanded channel strip width
  if (!isCollapsed && e.x >= getWidth() - 6 && !e.mods.isRightButtonDown()) {
    isDraggingRightEdge = true;
    if (onStartDragWidth)
      onStartDragWidth();
    return;
  }

  if (e.mods.isRightButtonDown()) {
    if (e.eventComponent == &quadraButton) {
      int sfChain = -1;
      for (int c = 0; c < RackSlot::kMaxChainSlots; ++c) {
        if (slot.isChainSlotSoundFont(c)) {
          sfChain = c;
          break;
        }
      }
      juce::PopupMenu m;
      m.addItem(1, TR_ID("menu:747366a9", "Open Quadra Workstation"));
      if (sfChain >= 0) {
        const bool isOn = slot.getSoundFont(sfChain).enabled.load(std::memory_order_relaxed);
        m.addItem(2, isOn ? "Turn Off / Bypass Quadra" : "Turn On Quadra");
        m.addSeparator();
        m.addItem(3, TR_ID("menu:a22432f1", "Remove Quadra from Strip"));
      }
      juce::Component::SafePointer<RackSlotComponent> safe(this);
      m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&quadraButton),
                      [safe, sfChain](int res) {
                        if (safe == nullptr) return;
                        if (res == 1 && safe->onShowSoundFont) {
                          safe->onShowSoundFont();
                        } else if (res == 2 && sfChain >= 0) {
                          auto &sf = safe->slot.getSoundFont(sfChain);
                          const bool next = !sf.enabled.load(std::memory_order_relaxed);
                          sf.enabled.store(next, std::memory_order_release);
                          if (!next)
                            sf.requestPanic();
                          safe->repaint();
                        } else if (res == 3 && sfChain >= 0) {
                          safe->slot.getSoundFont(sfChain).requestPanic();
                          safe->slot.setChainSlotSoundFont(sfChain, false);
                          safe->repaint();
                        }
                      });
      return;
    }
    if (e.eventComponent != nullptr && e.eventComponent != this) {
      showButtonHelpPopup(e.eventComponent);
      return;
    }
    if (ThemeManager::isStudio() && !isReturn) {
      showStripActionsMenu();
      return;
    }
    if (e.y < 140) {
      if (onShowChannelStrip)
        onShowChannelStrip();
    }
    return;
  }
  if (e.eventComponent == this && e.y <= 8) {
    showColorPalette();
    return;
  }

  if (ThemeManager::isStudio() && e.eventComponent == this) {
    const auto pos = e.getPosition();
    if (studioStripNumBounds.contains(pos)) {
      if (onFocusRequested) onFocusRequested();
      return;
    }
    if (studioSetupBtnBounds.contains(pos)) {
      showChannelSetupDrawer(this);
      return;
    }
    if (!isReturn && studioInChipBounds.contains(pos)) {
      inputSelector.showPopup();
      return;
    }
    if (!isReturn && studioOutChipBounds.contains(pos)) {
      outputSelector.showPopup();
      return;
    }
    if (isFocused && !studioSelRangeBounds.isEmpty() &&
        studioSelRangeBounds.expanded(4, 2).contains(pos)) {
      const auto &cs = slot.getChainSlotSettings(selectedLayer);
      float w = (float)studioSelRangeBounds.getWidth();
      float lx = studioSelRangeBounds.getX() + (cs.lowNote.load() / 127.0f) * w;
      float hx = studioSelRangeBounds.getX() + (cs.highNote.load() / 127.0f) * w;
      draggingRangeHandle = (std::abs(pos.x - lx) <= std::abs(pos.x - hx)) ? 1 : 2;
      return;
    }
    for (int i = 0; i < RackSlot::kMaxChainSlots; ++i) {
      if (!studioLayerRowBounds[i].contains(pos)) continue;
      const bool empty = getLayerDisplayName(i).isEmpty();
      if (e.mods.isPopupMenu()) {
        juce::PopupMenu lm;
        lm.addItem(1, TR_ID("menu:41012b22", "Select / Load plugin..."));
        if (!empty) {
          lm.addItem(2, TR_ID("menu:af0912f8", "Edit plugin GUI..."));
          lm.addItem(3, TR_ID("menu:502b4417", "Parallel FX blend (PAR)"), true, slot.getChainSlotSettings(i).parallel.load());
          lm.addItem(4, TR_ID("menu:12a3b504", "Layer range / level config..."));
          lm.addSeparator();
          lm.addItem(5, TR_ID("menu:9d06e471", "Remove / Clear layer"));
        }
        juce::Component::SafePointer<RackSlotComponent> safe(this);
        lm.showMenuAsync(juce::PopupMenu::Options(), [safe, i](int r) {
          if (safe == nullptr || r == 0) return;
          if (r == 1 && safe->onShowPluginMenu) safe->onShowPluginMenu(i);
          else if (r == 2 && safe->onOpenEditor) safe->onOpenEditor(i);
          else if (r == 3) {
            auto &cs = safe->slot.getChainSlotSettings(i);
            cs.parallel.store(!cs.parallel.load());
            safe->repaint();
          } else if (r == 4) safe->showPluginConfigMenu(i);
          else if (r == 5 && safe->onClearLayer) safe->onClearLayer(i);
        });
        return;
      }
      if (!empty && studioLayerEditBounds[i].contains(pos)) {
        if (onOpenEditor) onOpenEditor(i);
        return;
      }
      if (!empty && studioLayerEnableBounds[i].contains(pos)) {
        auto &cs = slot.getChainSlotSettings(i);
        cs.enabled.store(!cs.enabled.load());
        slot.syncStripNoteRangeFromLayers();
        repaint();
        return;
      }
      selectedLayer = i;
      syncFocusedLayerControls();
      if (onShowPluginMenu) onShowPluginMenu(i);
      return;
    }
  }
}

void RackSlotComponent::mouseDrag(const juce::MouseEvent &e) {
  if (isDraggingRightEdge) {
    if (onDragWidth)
      onDragWidth(e.getDistanceFromDragStartX());
    return;
  }
  if (draggingRangeHandle != 0 && !studioSelRangeBounds.isEmpty()) {
    float norm = juce::jlimit(0.0f, 1.0f,
        (float)(e.x - studioSelRangeBounds.getX()) / (float)studioSelRangeBounds.getWidth());
    int note = juce::jlimit(0, 127, (int)std::round(norm * 127.0f));
    auto &cs = slot.getChainSlotSettings(selectedLayer);
    if (draggingRangeHandle == 1)
      cs.lowNote.store(juce::jmin(note, cs.highNote.load()));
    else
      cs.highNote.store(juce::jmax(note, cs.lowNote.load()));
    slot.syncStripNoteRangeFromLayers();
    repaint();
  }
}

void RackSlotComponent::mouseUp(const juce::MouseEvent &) {
  if (isDraggingRightEdge)
    isDraggingRightEdge = false;
  draggingRangeHandle = 0;
}

void RackSlotComponent::showButtonHelpPopup(juce::Component *src) {
  juce::String title, description;

  auto match = [&](juce::Component &btn, const juce::String &t,
                   const juce::String &d) -> bool {
    if (src == &btn) {
      title = t;
      description = d;
      return true;
    }
    return false;
  };

  if (!(match(ccButton, "CC Parameter Mappings",
              "Opens the assignment manager for mapping MIDI continuous "
              "controllers to plugin parameters on this channel.") ||
        match(noteRangeButton, "Note Range Filter",
              "Restricts this channel strip to a specific key range on your "
              "controller. Notes outside the range are ignored.") ||
        match(customizeButton, "Dynamics Section (DYN)",
              "Opens the channel strip processor: Noise Gate, 10-band EQ, "
              "Compressor, and Aux Send routing for spatial mixing.") ||
        match(arpButton, "MIDI FX (Arpeggiator)",
              "Opens the built-in arpeggiator and harmonizer controls for "
              "this channel.") ||
        match(samplerButton, "Sampler (SMP)",
              "Opens the sample playback engine, allowing you to load and "
              "trigger audio samples across the keyboard.") ||
        match(mp3Button, "MP3 Playlist",
              "Opens the MP3 playlist engine for between-set music playback.") ||
        match(soloButton, "Solo",
              "Silences every other strip while this one is soloed. Press again "
              "to release. Solo is not saved with the song.") ||
        match(bypassButton, "Mute Strip",
              "Instantly cuts all audio output for this track. Click again "
              "to restore. Hold to learn a mute CC.") ||
        match(fohRoutingBtn, "FOH Send",
              "Routes this channel's signal to the Front of House mix "
              "(audience speakers). Hold to learn a FOH fader CC.") ||
        match(iemRoutingBtn, "IEM Send",
              "Routes this channel's signal to your In-Ear Monitor mix "
              "(personal headphones). Hold to learn an IEM fader CC.") ||
        match(saveStripBtn, "Save Strip",
              "Saves this entire channel strip configuration to a file for "
              "reuse in other songs.") ||
        match(loadStripBtn, "Load Strip",
              "Loads a previously saved channel strip from a file or the "
              "library sidebar.")))
    return;

  juce::PopupMenu menu;
  menu.addItem(1, TR_ID("menu:84449454", "What is this?"));
  menu.showMenuAsync(
      juce::PopupMenu::Options().withTargetComponent(src),
      [title, description](int result) {
        if (result == 1) {
          juce::AlertWindow::showMessageBoxAsync(
              juce::MessageBoxIconType::InfoIcon, title, description, "Got it");
        }
      });
}

const juce::Array<juce::Colour> &RackSlotComponent::getPalette() {
  // Stage-tape tones matched to the Tablet HUD ZONE_COLORS
  static const juce::Array<juce::Colour> p = {
      juce::Colour(0xff2a2a2a), // Default
      juce::Colour(0xff3d8fb8), // Stage Blue
      juce::Colour(0xff4a9a68), // Sage Green
      juce::Colour(0xffc98a2e), // Warm Amber
      juce::Colour(0xffb8564f), // Coral Red
      juce::Colour(0xff8668b0), // Muted Violet
      juce::Colour(0xff3a9a8c), // Deep Teal
      juce::Colour(0xffb59b3b), // Brass Gold
      juce::Colour(0xff6e7f8d), // Slate Steel
      juce::Colour(0xffa86488)  // Rose Tape
  };
  return p;
}

void RackSlotComponent::showColorPalette() {
  static const char *names[] = {
      "Default",     "Stage Blue",   "Sage Green", "Warm Amber", "Coral Red",
      "Muted Violet","Deep Teal",    "Brass Gold", "Slate Steel","Rose Tape"};
  juce::PopupMenu menu;
  menu.addSectionHeader("Strip Stage-Tape Color");
  const auto &pal = getPalette();
  for (int i = 0; i < pal.size(); ++i) {
    juce::String label = (i < 10) ? juce::String(names[i]) : pal[i].toDisplayString(true);
    menu.addItem(i + 1, label, true, slot.getChannelColor() == pal[i]);
  }

  juce::Component::SafePointer<RackSlotComponent> safe(this);
  menu.showMenuAsync(juce::PopupMenu::Options(),
                     [safe, pal](int result) {
                       if (safe == nullptr || result <= 0)
                         return;
                       safe->slot.setChannelColor(pal[result - 1]);
                       safe->repaint();
                     });
}

void RackSlotComponent::showRenameDialog() {
  auto *alertWindow = new juce::AlertWindow(
      "Rename Strip",
      "Enter a new name for this strip:", juce::MessageBoxIconType::NoIcon);
  alertWindow->addTextEditor("name", slot.getName(), "Name:");
  alertWindow->addButton("OK", 1, juce::KeyPress(juce::KeyPress::returnKey));
  alertWindow->addButton("Cancel", 0,
                         juce::KeyPress(juce::KeyPress::escapeKey));

  juce::Component::SafePointer<RackSlotComponent> safe(this);
  alertWindow->enterModalState(
      true,
      juce::ModalCallbackFunction::create([safe, alertWindow](int result) {
        if (safe != nullptr && result == 1) {
          auto newName = alertWindow->getTextEditorContents("name");
          safe->slot.setNameManual(newName);
          if (newName.trim().isEmpty())
            safe->slot.refreshAutoNameIfSoleInstrument();
          if (safe->onRename) {
            safe->onRename();
          }
          safe->repaint();
        }
        delete alertWindow;
      }));
}

void RackSlotComponent::showStripActionsMenu() {
  juce::PopupMenu menu;
  const juce::String hdr = slot.getName().isNotEmpty()
                               ? slot.getName()
                               : ("Strip " + juce::String(slotIndex + 1));
  menu.addSectionHeader(hdr);
  // Note range (KEY), DYN and CC now have their own buttons in the strip's
  // control row, so the menu carries the buried tools only, grouped:
  if (!isMonitorIn) {
    menu.addSectionHeader("Performance");
    menu.addItem(3, TR_ID("menu:0f44e5d2", "MIDI effects (Arp / Harmonizer)..."));
    menu.addItem(4, TR_ID("menu:3b3b6cc8", "8-pad sampler..."));
    menu.addItem(5, TR_ID("menu:491b4e97", "Hairspray Polysynth..."));
    menu.addItem(12, TR_ID("menu:56d63d1d", "Poloshirt FM..."));
    menu.addItem(13, TR_ID("menu:3c249be4", "Doo-B organ..."));
    menu.addItem(14, TR_ID("menu:54f9dac2", "HotelBar e-piano..."));
    menu.addItem(17, TR_ID("menu:7c64e2e6", "Quadra (SF2/SFZ)..."));
    if (kMp3DecksEnabled)
      menu.addItem(6, TR_ID("menu:d9f6603e", "MP3 playlist deck..."));
    menu.addSeparator();
  }
  menu.addSectionHeader("Strip");
  menu.addItem(8, TR_ID("menu:f7be107c", "Save strip preset..."));
  menu.addItem(15, TR_ID("menu:347f27e6", "Save multi-strip preset..."));
  menu.addItem(9, TR_ID("menu:b7f90992", "Load strip preset..."));
  menu.addSeparator();
  menu.addItem(10, TR_ID("menu:29ff48a6", "Rename strip..."));
  menu.addItem(11, TR_ID("menu:33a8b852", "Strip colour..."));
  menu.addSeparator();
  if (onClearStrip) {
    menu.addItem(16, TR_ID("menu:clear_strip_plugins", "Clear Plug-ins") + "...");
    if (!isMonitorIn)
      menu.addItem(18, TR_ID("menu:clear_rack_strip", "Clear Strip") + "...");
  }

  juce::Component::SafePointer<RackSlotComponent> safe(this);
  menu.showMenuAsync(
      juce::PopupMenu::Options().withTargetComponent(stripMenuBtn.isVisible() ? (juce::Component*)&stripMenuBtn : this),
      [safe](int r) {
        if (safe == nullptr || r == 0)
          return;
        switch (r) {
          case 1: if (safe->onShowNoteRangeDialog) safe->onShowNoteRangeDialog(); break;
          case 2: if (safe->onShowChannelStrip) safe->onShowChannelStrip(); break;
          case 3: if (safe->onShowArpeggiator) safe->onShowArpeggiator(); break;
          case 4: if (safe->onShowSampler) safe->onShowSampler(); break;
          case 5: if (safe->onShowSynth) safe->onShowSynth(); break;
          case 6: if (safe->onShowMp3Player) safe->onShowMp3Player(); break;
          case 7: if (safe->onShowCCDialog) safe->onShowCCDialog(0); break;
          case 8: if (safe->onSaveStrip) safe->onSaveStrip(); break;
          case 15: if (safe->onSaveMultiStrip) safe->onSaveMultiStrip(); break;
          case 9: safe->showLoadStripMenu(); break;
          case 10: safe->showRenameDialog(); break;
          case 11: safe->showColorPalette(); break;
          case 16: if (safe->onClearStrip) safe->onClearStrip(false); break;
          case 18: if (safe->onClearStrip) safe->onClearStrip(true); break;
          case 12: if (safe->onShowFm) safe->onShowFm(); break;
          case 13: if (safe->onShowB3) safe->onShowB3(); break;
          case 14: if (safe->onShowEp) safe->onShowEp(); break;
          case 17: if (safe->onShowSoundFont) safe->onShowSoundFont(); break;
          default: break;
        }
      });
}

void RackSlotComponent::showLoadStripMenu() {
  auto stripsDir = FanfareConstants::getAppDirectory().getChildFile("strips");
  juce::Array<juce::File> stripFiles;
  if (stripsDir.isDirectory())
    stripsDir.findChildFiles(stripFiles, juce::File::findFiles, false,
                             "*.orstrip");
  stripFiles.sort();

  if (stripFiles.isEmpty()) {
    if (onLoadStrip)
      onLoadStrip();
    return;
  }

  juce::PopupMenu menu;
  int id = 1;
  for (const auto &f : stripFiles)
    menu.addItem(id++, f.getFileNameWithoutExtension());
  menu.addSeparator();
  menu.addItem(999, TR_ID("menu:4f3a07d4", "Browse for file..."));

  auto filesCopy = stripFiles;
  juce::Component::SafePointer<RackSlotComponent> safe(this);
  menu.showMenuAsync(juce::PopupMenu::Options(),
                     [safe, filesCopy](int result) {
                       if (safe == nullptr || result == 0)
                         return;
                       if (result == 999) {
                         if (safe->onLoadStrip)
                           safe->onLoadStrip();
                         return;
                       }
                       int idx = result - 1;
                       if (idx >= 0 && idx < filesCopy.size()) {
                         if (safe->onLoadStripFile)
                           safe->onLoadStripFile(filesCopy[idx]);
                       }
                     });
}

bool RackSlotComponent::isInterestedInDragSource(
    const juce::DragAndDropTarget::SourceDetails &details) {
  if (slot.isBypassed())
    return false;
  return details.description.toString().endsWithIgnoreCase(".orstrip");
}

void RackSlotComponent::itemDropped(
    const juce::DragAndDropTarget::SourceDetails &details) {
  juce::File presetFile(details.description.toString());
  if (presetFile.existsAsFile() && onLoadPresetFile)
    onLoadPresetFile(presetFile);
}

void RackSlotComponent::showPluginConfigMenu(int chainIndex) {
  if (chainIndex < 0 || chainIndex >= slot.getChainSize())
    return;
  if (!slot.getPluginInstance(chainIndex) &&
      !slot.isChainSlotMidiOut(chainIndex) &&
      !slot.isChainSlotSynth(chainIndex) &&
      !slot.isChainSlotFm(chainIndex) &&
      !slot.isChainSlotB3(chainIndex) &&
      !slot.isChainSlotEp(chainIndex) &&
      !slot.isChainSlotSoundFont(chainIndex) &&
      !slot.isChainSlotGrand73(chainIndex))
    return;

  auto *comp = new PluginStackConfigComp(slot, chainIndex);

  if (auto *mainComp = findParentComponentOfClass<MainComponent>()) {
    mainComp->setActiveMidiNoteLearner(comp);
  }

  const auto anchorBounds =
      (ThemeManager::isStudio() && !studioLayerRowBounds[chainIndex].isEmpty())
          ? localAreaToGlobal(studioLayerRowBounds[chainIndex])
          : slotBtns[chainIndex].getScreenBounds();

  juce::CallOutBox::launchAsynchronously(
      std::unique_ptr<juce::Component>(comp),
      anchorBounds, nullptr);
}

void RackSlotComponent::SlotBtnMouseListener::mouseDown(const juce::MouseEvent &e) {
  if (!owner || !e.mods.isRightButtonDown())
    return;
  auto *src = e.originalComponent != nullptr ? e.originalComponent : e.eventComponent;
  for (int i = 0; i < RackSlot::kMaxChainSlots; ++i) {
    for (auto *c = src; c != nullptr; c = c->getParentComponent()) {
      if (c == &owner->slotBtns[i]) {
        owner->showPluginConfigMenu(i);
        return;
      }
    }
  }
}

void RackSlotComponent::NoteRangeLabelListener::mouseDown(const juce::MouseEvent &e) {
  leftPressArmed = (owner != nullptr &&
                    e.originalComponent == &owner->noteRangeLabel &&
                    e.mods.isLeftButtonDown() &&
                    !e.mods.isPopupMenu() &&
                    e.getNumberOfClicks() == 1);
}

void RackSlotComponent::NoteRangeLabelListener::mouseUp(const juce::MouseEvent &e) {
  const bool wasArmed = leftPressArmed;
  leftPressArmed = false;
  if (!wasArmed || owner == nullptr || !owner->onShowNoteRangeDialog)
    return;
  const auto rel = e.getEventRelativeTo(&owner->noteRangeLabel);
  if (!owner->noteRangeLabel.getLocalBounds().contains(rel.getPosition()))
    return;
  const juce::int64 nowMs = juce::Time::getCurrentTime().toMilliseconds();
  if (nowMs - lastOpenMs < 300)
    return;
  lastOpenMs = nowMs;
  owner->onShowNoteRangeDialog();
}

void RackSlotComponent::LongPressMouseListener::mouseDown(const juce::MouseEvent &e) {
  if (!owner)
    return;
  fired = false;
  holdMs = 0;
  owner->suppressLongPressClick = false;
  if (e.eventComponent == &owner->bypassButton ||
      e.eventComponent == &owner->collapsedMuteBtn)
    armTarget = 3; // mute
  else if (e.eventComponent == &owner->fohRoutingBtn)
    armTarget = 1; // FOH fader
  else
    armTarget = 2; // IEM fader
  startTimer(50);
}

void RackSlotComponent::LongPressMouseListener::mouseDrag(const juce::MouseEvent &e) {
  (void)e;
  stopTimer();
}

void RackSlotComponent::LongPressMouseListener::mouseUp(const juce::MouseEvent &e) {
  (void)e;
  stopTimer();
  // Component::mouseUp (and any synchronous Button::onClick) has already run
  // before MouseListener::mouseUp. If the pointer was released outside the
  // button so onClick did not fire, clear suppressLongPressClick and resync
  // button toggle states so the flag never eats a subsequent click.
  if (owner != nullptr && owner->suppressLongPressClick) {
    owner->suppressLongPressClick = false;
    owner->fohRoutingBtn.setToggleState(owner->slot.isFohEnabled(), juce::dontSendNotification);
    owner->iemRoutingBtn.setToggleState(owner->slot.isIemEnabled(), juce::dontSendNotification);
    owner->bypassButton.setToggleState(owner->slot.isBypassed(), juce::dontSendNotification);
    owner->collapsedMuteBtn.setToggleState(owner->slot.isBypassed(), juce::dontSendNotification);
  }
  fired = false;
}

void RackSlotComponent::LongPressMouseListener::timerCallback() {
  holdMs += 50;
  if (holdMs >= 600 && !fired) {
    fired = true;
    stopTimer();
    owner->longPressLearnArmed(armTarget);
  }
}

void RackSlotComponent::longPressLearnArmed(int armTarget) {
  suppressLongPressClick = true;
  if (onShowCCDialog)
    onShowCCDialog(armTarget);
}

juce::String RackSlotComponent::getActiveNoteRangeString() const {
  int stripLow = slot.getLowNote();
  int stripHigh = slot.getHighNote();

  int stackLow = 127;
  int stackHigh = 0;
  bool hasInstruments = false;

  for (int i = 0; i < RackSlot::kMaxChainSlots; ++i) {
    bool isInst = slot.isChainSlotMidiOut(i) || slot.isChainSlotSynth(i) ||
                  slot.isChainSlotFm(i) || slot.isChainSlotB3(i) ||
                  slot.isChainSlotEp(i) || slot.isChainSlotSoundFont(i) ||
                  slot.isChainSlotGrand73(i);
    if (auto *p = slot.getPluginInstance(i))
      isInst = isInst || p->getPluginDescription().isInstrument;
    if (isInst && slot.getChainSlotSettings(i).enabled.load()) {
      stackLow = juce::jmin(stackLow, slot.getChainSlotSettings(i).lowNote.load());
      stackHigh = juce::jmax(stackHigh, slot.getChainSlotSettings(i).highNote.load());
      hasInstruments = true;
    }
  }

  int activeLow = stripLow;
  int activeHigh = stripHigh;

  if (hasInstruments) {
    activeLow = juce::jmax(stripLow, stackLow);
    activeHigh = juce::jmin(stripHigh, stackHigh);
  }

  if (activeLow == 0 && activeHigh == 127)
    return "C-1 - G9 (Full)";

  return midiNoteName(activeLow) + " - " + midiNoteName(activeHigh);
}

void RackSlotComponent::updateInputSelector() {
  const int input = slot.getInputChannelIndex();
  const int id = input < 0 ? 1 : input + (slot.isInputStereo() ? 1002 : 2);
  inputSelector.setSelectedId(id, juce::dontSendNotification);
}

void RackSlotComponent::updateOutputSelector() {
  outputSelector.clear(juce::dontSendNotification);
  outputSelector.addItem(TR_ID("menu:4c5f6b44", "Main FOH/IEM"), 1);

  outputSelector.addSeparator();
  if (auto *rootMenu = outputSelector.getRootMenu())
    rootMenu->addSectionHeader("Direct Hardware Outs");
  outputSelector.addItem(TR_ID("menu:82e24b62", "Direct: Out 1+2 (Stereo)"), 200 + 2);
  outputSelector.addItem(TR_ID("menu:e268afb6", "Direct: Out 3+4 (Stereo)"), 202 + 2);
  outputSelector.addItem(TR_ID("menu:f31d6757", "Direct: Out 5 (Mono)"), 104 + 2);
  outputSelector.addItem(TR_ID("menu:77892ff5", "Direct: Out 6 (Mono)"), 105 + 2);
  outputSelector.addItem(TR_ID("menu:c9f85001", "Direct: Out 7 (Mono)"), 106 + 2);
  outputSelector.addItem(TR_ID("menu:475ba103", "Direct: Out 8 (Mono)"), 107 + 2);
  outputSelector.addItem(TR_ID("menu:2df686c4", "Direct: Out 1 (Mono)"), 100 + 2);
  outputSelector.addItem(TR_ID("menu:32d52f34", "Direct: Out 2 (Mono)"), 101 + 2);
  outputSelector.addItem(TR_ID("menu:3700147a", "Direct: Out 3 (Mono)"), 102 + 2);
  outputSelector.addItem(TR_ID("menu:080866a4", "Direct: Out 4 (Mono)"), 103 + 2);
  outputSelector.addItem(TR_ID("menu:644eb28f", "Direct: Out 5+6 (Stereo)"), 204 + 2);
  outputSelector.addItem(TR_ID("menu:04a1d564", "Direct: Out 7+8 (Stereo)"), 206 + 2);

  int numSlots = FanfareConstants::kNumSlots;
  if (slotIndex >= 0 && slotIndex < numSlots) {
    bool headerAdded = false;
    for (int i = slotIndex + 1; i < numSlots; ++i) {
      if (!headerAdded) {
        outputSelector.addSeparator();
        if (auto *rootMenu = outputSelector.getRootMenu())
          rootMenu->addSectionHeader("Subgroup to Strip");
        headerAdded = true;
      }
      juce::String name = "Strip " + juce::String(i + 1);
      if (getSlotName) {
        juce::String customName = getSlotName(i);
        if (customName.isNotEmpty()) {
          name += ": " + customName;
        }
      }
      outputSelector.addItem(name, i + 2);
    }
  }

  int target = slot.getOutputTarget();
  outputSelector.setSelectedId(target + 2, juce::dontSendNotification);
}

void RackSlotComponent::setFocused(bool shouldFocus) {
  if (isFocused == shouldFocus)
    return;
  isFocused = shouldFocus;
  if (isFocused)
    syncFocusedLayerControls();
  resized();
  repaint();
}

void RackSlotComponent::setSelectedLayer(int layerIdx) {
  selectedLayer = juce::jlimit(0, RackSlot::kMaxChainSlots - 1, layerIdx);
  syncFocusedLayerControls();
  repaint();
}

void RackSlotComponent::syncFocusedLayerControls() {
  const auto &cs = slot.getChainSlotSettings(selectedLayer);
  layerTrimSlider.setValue(cs.level.load(), juce::dontSendNotification);
  const bool empty = getLayerDisplayName(selectedLayer).isEmpty();
  layerChangeLinkBtn.setButtonText(empty ? "LOAD" : "CHANGE");
  changeInstBtn.setButtonText(empty ? "Load..." : "Change...");
  editLayerGuiBtn.setButtonText(TR_ID("button:f3375129", "Edit L") + juce::String(selectedLayer + 1) + " GUI");
  editLayerGuiBtn.setEnabled(!empty);
}

juce::Colour RackSlotComponent::getLayerColor(int layerIdx) const {
  const auto &t = ThemeManager::getInstance().active();
  switch (juce::jlimit(0, 3, layerIdx)) {
    case 0: return t.catKeyboard;
    case 1: return t.accent;
    case 2: return t.foh;
    default: return t.iem;
  }
}

juce::String RackSlotComponent::getLayerDisplayName(int layerIdx) const {
  if (layerIdx < 0 || layerIdx >= RackSlot::kMaxChainSlots)
    return {};
  juce::String nm = slot.getPluginName(layerIdx);
  if (nm.isEmpty() && slot.isChainSlotMidiOut(layerIdx))
    nm = "MIDI: " + slot.getChainSlotMidiOutName(layerIdx);
  return nm;
}

void RackSlotComponent::showChannelSetupDrawer(juce::Component *anchor) {
  juce::Component::SafePointer<RackSlotComponent> safeThis(this);
  auto comp = std::make_unique<ChannelSetupDrawerComp>(
      slot, slotIndex, inputSelector, outputSelector, isReturn,
      [safeThis] {
        if (safeThis && safeThis->onShowChannelStrip)
          safeThis->onShowChannelStrip();
      },
      [safeThis] {
        if (safeThis) {
          if (safeThis->onMidiInputDevicesChanged)
            safeThis->onMidiInputDevicesChanged();
          safeThis->syncFocusedLayerControls();
          safeThis->repaint();
        }
      });
  auto anchorRect = studioSetupBtnBounds.isEmpty()
                        ? getScreenBounds()
                        : localAreaToGlobal(studioSetupBtnBounds);
  juce::CallOutBox::launchAsynchronously(std::move(comp), anchorRect,
                                         anchor ? anchor->getTopLevelComponent() : nullptr);
}

juce::Rectangle<int> RackSlotComponent::getLayersStackBounds() const {
  return studioStackBounds;
}

juce::Rectangle<int> RackSlotComponent::getDynButtonBounds() const {
  return customizeButton.getBounds();
}

juce::Rectangle<int> RackSlotComponent::getMp3ButtonBounds() const {
  return mp3Button.getBounds();
}

juce::Rectangle<int> RackSlotComponent::getQuadraButtonBounds() const {
  return quadraButton.getBounds();
}

juce::Rectangle<int> RackSlotComponent::getSamplerButtonBounds() const {
  return samplerButton.getBounds();
}

juce::Rectangle<int> RackSlotComponent::getMidiModifierBounds() const {
  return arpButton.getBounds();
}

juce::Rectangle<int> RackSlotComponent::getAudioIoBounds() const {
  if (!studioInChipBounds.isEmpty() || !studioOutChipBounds.isEmpty())
    return studioInChipBounds.getUnion(studioOutChipBounds);
  return inputSelector.getBounds().getUnion(outputSelector.getBounds());
}
