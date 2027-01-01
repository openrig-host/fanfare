#pragma once

#include "BoutiqueLookAndFeel.h"
#include "ButtonRoles.h"
#include "CCMixerStripModule.h"
#include "ControllerProfile.h"
#include "FanfareThumbsBinaryData.h"
#include "HelpLauncher.h"
#include "I18n.h"
#include "MidiLearnBus.h"
#include "MixerStripLabels.h"
#include "RackSlot.h"
#include "StageSetupManager.h"
#include "ThemeManager.h"
#include <JuceHeader.h>
#include <cmath>
#include <cstdint>
#include <map>
#include <memory>

/**
    Detects parameter value changes on a plugin. Used by Quick Learn to
    auto-bind when the user wiggles a plugin knob.
*/
class ParamChangeDetector : public juce::AudioProcessorListener {
public:
  juce::Component::SafePointer<juce::Component> safeOwner;
  std::function<void(juce::AudioProcessor *, int)> onParameterChanged;

  void audioProcessorParameterChanged(juce::AudioProcessor *processor,
                                      int parameterIndex, float) override {
    juce::MessageManager::callAsync(
        [safe = safeOwner, this, processor, parameterIndex] {
          if (safe != nullptr && onParameterChanged)
            onParameterChanged(processor, parameterIndex);
        });
  }

  void audioProcessorChanged(
      juce::AudioProcessor *,
      const juce::AudioProcessorListener::ChangeDetails &) override {}
};

struct CCMappingContext {
  int stripIndex = -1;
  juce::String songName;
  std::uint64_t songGeneration = 0;
  // Async save callback: invokes onComplete(true) only after confirmed disk write.
  std::function<void(std::function<void(bool)> onComplete)> onSaveSong;
  std::function<void()> onOpenStageOverview;
  std::function<void()> onOpenStageSetups;
  std::function<void(Fanfare::StageControl, int legacyCC)> onClearLegacyControl;
};

/**
    Unified, laptop-compact CC Assignment Manager.
    Tab 1: Mixer & Strip (Stage Setup shared FOH / IEM / Mute + per-song overrides)
    Tab 2: Plugin CCs (Quick Learn, manual map, range/invert/toggle, keyboard templates)
    Tab 3: Passthrough & Swap (CC remap + Instrument A/B swap + template request)
    Bottom: Unified scrollable "All Assignments on Strip" overview list + Save Song footer.
*/
class CCMappingComponent : public juce::Component,
                           public juce::ComboBox::Listener,
                           public juce::Button::Listener,
                           public juce::ListBoxModel,
                           private juce::ChangeListener {
public:
  using LearnBus = Fanfare::MidiLearnBus;
  using Context = CCMappingContext;

  static int parseOptionalCC(const juce::TextEditor &ed) {
    auto txt = ed.getText().trim();
    if (txt.isEmpty())
      return -1;
    return juce::jlimit(0, 127, txt.getIntValue());
  }

  static juce::String formatOptionalCC(int cc) {
    return (cc >= 0 && cc <= 127) ? juce::String(cc) : juce::String();
  }

  bool hasUnsavedSongChanges() const { return songDirty; }
  bool canSaveSong() const { return static_cast<bool>(context.onSaveSong); }
  int getStripIndex() const { return context.stripIndex; }
  std::uint64_t getSongGeneration() const { return context.songGeneration; }

  void saveSongNow(std::function<void(bool)> onDone = {}) {
    if (!context.onSaveSong) {
      if (onDone)
        onDone(false);
      return;
    }
    juce::Component::SafePointer<CCMappingComponent> safe(this);
    const std::uint64_t expectedGen = context.songGeneration;
    context.onSaveSong([safe, expectedGen, onDone = std::move(onDone)](bool saved) {
      const bool validForSong =
          (safe != nullptr && safe->context.songGeneration == expectedGen);
      if (validForSong) {
        if (saved) {
          safe->songDirty = false;
          safe->updateSaveButton();
          safe->statusLabel.setText(
              TR_ID("cc-stage:song-saved", "Song changes saved."),
              juce::dontSendNotification);
        } else {
          safe->statusLabel.setText(
              TR_ID("cc-stage:song-not-saved", "Song was not saved."),
              juce::dontSendNotification);
        }
      }
      if (onDone)
        onDone(validForSong && saved);
    });
  }

  void syncToSongChange(const juce::String &newSongName, std::uint64_t newSongGen) {
    disarmAllLearn();
    context.songName = newSongName;
    context.songGeneration = newSongGen;
    songDirty = false;
    {
      int ov = slot.getMidiChannelOverride();
      int id = (ov == -1) ? 1 : (ov == 0 ? 2 : (ov == -2 ? 3 : 3 + ov));
      chSelector.setSelectedId(id, juce::dontSendNotification);
    }
    refreshPluginList();
    refreshSwapCombos();
    if (mixerModule)
      mixerModule->syncToSongChange(newSongName, newSongGen);
    updateSetupBadge();
    updateMappingList();
    mappingList.updateContent();
    updateTabTitles();
    updateSaveButton();
    selectedRowsChanged(-1);
    const juce::String display =
        newSongName.isNotEmpty() ? newSongName : TR_ID("label:5404d7a3", "Untitled song");
    statusLabel.setText(
        TR_ID("cc-stage:song-switched", "Switched to song: {song}").replace("{song}", display),
        juce::dontSendNotification);
  }

  void updateSongName(const juce::String &newSongName) {
    context.songName = newSongName;
    if (mixerModule)
      mixerModule->updateSongName(newSongName);
    updateSetupBadge();
    repaint();
  }

  int learnChannelFilter() const {
    const int id = learnChSelector.getSelectedId();
    return id > 1 ? id - 1 : -1;
  }

  juce::String ccConflictNote(int cc) const {
    auto existing = slot.getCCMappings();
    auto it = existing.find(cc);
    if (it == existing.end())
      return {};
    const auto &m = it->second;
    auto names = slot.getParameterNames(m.chainIndex);
    juce::String target =
        (m.parameterIndex >= 0 && m.parameterIndex < names.size())
            ? names[m.parameterIndex]
            : juce::String("another control");
    return " Replaced CC" + juce::String(cc) + " (was " + target + ").";
  }

  CCMappingComponent(RackSlot &s, int autoArmLearn = 0, Context ctx = {})
      : slot(s), context(std::move(ctx)) {
    paramDetector.safeOwner = this;

    // --- Header buttons ---
    Fanfare::styleHelpButton(helpBtn, "#cc-assignments",
                             "Open the CC Assignments & Inverse Drawbar "
                             "section of the User's Manual");
    addAndMakeVisible(helpBtn);

    closeBtn.setButtonText(TR_ID("button:0e1fd637", "CLOSE"));
    Fanfare::setButtonRole(closeBtn, Fanfare::ButtonRole::Danger);
    closeBtn.setTooltip(TR_ID("tooltip:bcbb783b", "Close CC Assignment Manager"));
    closeBtn.onClick = [this] {
      disarmAllLearn();
      if (auto *co = findParentComponentOfClass<juce::CallOutBox>()) {
        co->dismiss();
      } else if (auto *dw = findParentComponentOfClass<juce::DialogWindow>()) {
        juce::Component::SafePointer<juce::DialogWindow> safeDw(dw);
        juce::MessageManager::callAsync([safeDw] {
          if (safeDw != nullptr)
            safeDw->userTriedToCloseWindow();
        });
      }
    };
    addAndMakeVisible(closeBtn);

    // --- Top context strip: MIDI Ch override + Active Stage Setup badge ---
    addAndMakeVisible(chLabel);
    chLabel.setText(TR_ID("label:71d1c0d8", "MIDI Ch:"), juce::dontSendNotification);
    addAndMakeVisible(chSelector);
    chSelector.addItem(TR_ID("menu:f3e839c4", "Global"), 1);
    chSelector.addItem(TR_ID("menu:ef6e49d6", "Omni"), 2);
    chSelector.addItem(TR_ID("menu:4cc5ed9d", "None (Routed Only)"), 3);
    for (int ch = 1; ch <= 16; ++ch)
      chSelector.addItem(TR_ID("menu:5ee2c1f9", "Ch ") + juce::String(ch), 3 + ch);
    {
      int ov = slot.getMidiChannelOverride();
      int id = (ov == -1) ? 1 : (ov == 0 ? 2 : (ov == -2 ? 3 : 3 + ov));
      chSelector.setSelectedId(id, juce::dontSendNotification);
    }
    chSelector.onChange = [this] {
      int id = chSelector.getSelectedId();
      int ov = (id == 1) ? -1 : (id == 2 ? 0 : (id == 3 ? -2 : id - 3));
      slot.setMidiChannelOverride(ov);
      markSongDirty();
    };

    addAndMakeVisible(setupBadgeLabel);
    setupBadgeLabel.setJustificationType(juce::Justification::centredRight);
    setupBadgeLabel.setFont(BoutiqueLookAndFeel::uiFont(11.5f, true));
    setupBadgeLabel.setColour(juce::Label::textColourId,
                              ThemeManager::get(Theme::Role::textDim));

    // --- Tabs ---
    tabMixerBtn.setButtonText(TR_ID("cc-stage:tab-mixer", "Mixer & Strip"));
    tabPluginBtn.setButtonText(TR_ID("cc-stage:tab-plugins", "Plugin CCs"));
    tabPassBtn.setButtonText(TR_ID("cc-stage:tab-pass", "Passthrough & Swap"));
    tabMixerBtn.onClick = [this] { setActiveTab(0); };
    tabPluginBtn.onClick = [this] { setActiveTab(1); };
    tabPassBtn.onClick = [this] { setActiveTab(2); };
    addAndMakeVisible(tabMixerBtn);
    addAndMakeVisible(tabPluginBtn);
    addAndMakeVisible(tabPassBtn);

    // --- Tab 0: Stage Setup Mixer & Strip module ---
    Fanfare::CCMixerStripModule::Callbacks mixerCbs;
    mixerCbs.onStatus = [this](const juce::String &msg) {
      statusLabel.setText(msg, juce::dontSendNotification);
    };
    mixerCbs.onSongDirty = [this] { markSongDirty(); };
    mixerCbs.onBindingsChanged = [this] {
      updateMappingList();
      mappingList.updateContent();
      updateTabTitles();
    };
    mixerCbs.onOpenStageOverview = [this] {
      if (context.onOpenStageOverview)
        context.onOpenStageOverview();
    };
    mixerCbs.onOpenStageSetups = [this] {
      if (context.onOpenStageSetups)
        context.onOpenStageSetups();
    };
    mixerCbs.onClearLegacyControl = [this](Fanfare::StageControl ctrl, int legacyCC) {
      if (context.onClearLegacyControl) {
        context.onClearLegacyControl(ctrl, legacyCC);
      } else {
        if (ctrl == Fanfare::StageControl::foh) slot.setFohCC(-1);
        else if (ctrl == Fanfare::StageControl::iem) slot.setIemCC(-1);
        else if (ctrl == Fanfare::StageControl::mute) slot.setMuteCC(-1);
      }
    };
    mixerModule = std::make_unique<Fanfare::CCMixerStripModule>(
        slot, context.stripIndex, context.songName, std::move(mixerCbs),
        context.songGeneration);
    addAndMakeVisible(*mixerModule);

    // --- Tab 1: Plugin CCs ---
    addAndMakeVisible(pluginSelector);
    pluginSelector.setTextWhenNothingSelected(
        TR_ID("menu:6e347e92", "Select Plugin..."));
    pluginSelector.addListener(this);
    refreshPluginList();

    addAndMakeVisible(paramSelector);
    paramSelector.setTextWhenNothingSelected(
        TR_ID("menu:636a21ae", "Select Parameter..."));
    paramSelector.setEnabled(false);

    addAndMakeVisible(quickLearnBtn);
    quickLearnBtn.setButtonText(TR_ID("button:1aee11d1", "QUICK"));
    Fanfare::setButtonRole(quickLearnBtn, Fanfare::ButtonRole::Foh);
    quickLearnBtn.setClickingTogglesState(true);
    quickLearnBtn.setTooltip(TR("Quick Learn: wiggle a CC then wiggle a plugin "
                                "parameter (either order). Binds instantly."));
    quickLearnBtn.onClick = [this] {
      if (quickLearnBtn.getToggleState())
        armQuickLearn();
      else
        disarmQuickLearn();
    };

    addAndMakeVisible(ccLabel);
    ccLabel.setText(TR_ID("label:d9340993", "CC#:"), juce::dontSendNotification);
    addAndMakeVisible(ccEditor);
    ccEditor.setInputRestrictions(3, "0123456789");

    addAndMakeVisible(lastCCBtn);
    lastCCBtn.setButtonText(TR_ID("button:e631dfd4", "LAST CC"));
    Fanfare::setButtonRole(lastCCBtn, Fanfare::ButtonRole::Standard);
    lastCCBtn.setTooltip(
        TR("Fill in the last CC that was received. Move a knob/fader/pad first, "
           "then press this and MAP."));
    lastCCBtn.onClick = [this] {
      const auto cap = LearnBus::getInstance().lastCapture();
      if (cap.ccNum < 0) {
        statusLabel.setText(
            "No CC seen yet - move a controller knob or press a pad first.",
            juce::dontSendNotification);
        return;
      }
      ccEditor.setText(juce::String(cap.ccNum), true);
      statusLabel.setText(
          TR_ID("label:6639492e", "Using last CC") + juce::String(cap.ccNum) +
              " (" +
              (cap.label.isNotEmpty() ? cap.label : juce::String("live")) + ")",
          juce::dontSendNotification);
    };

    addAndMakeVisible(minLabel);
    minLabel.setText(TR_ID("label:38d56c0e", "Min:"), juce::dontSendNotification);
    addAndMakeVisible(minEditor);
    minEditor.setText(TR_ID("label:8b466543", "0.00"));
    minEditor.setInputRestrictions(5, "0123456789.");

    addAndMakeVisible(maxLabel);
    maxLabel.setText(TR_ID("label:cdb76ff7", "Max:"), juce::dontSendNotification);
    addAndMakeVisible(maxEditor);
    maxEditor.setText(TR_ID("label:5e32ac2c", "1.00"));
    maxEditor.setInputRestrictions(5, "0123456789.");

    addAndMakeVisible(invBtn);
    invBtn.setButtonText(TR_ID("button:bdcc4b83", "INV"));
    Fanfare::setButtonRole(invBtn, Fanfare::ButtonRole::Foh);
    invBtn.setTooltip(
        TR("Invert CC direction (pull-down increases value, for B3 drawbars)"));
    invBtn.setClickingTogglesState(true);
    invBtn.addListener(this);

    addAndMakeVisible(togBtn);
    togBtn.setButtonText(TR_ID("button:8b7d6f68", "TOG"));
    Fanfare::setButtonRole(togBtn, Fanfare::ButtonRole::Foh);
    togBtn.setTooltip(TR("Toggle mode: each press flips the parameter between Min "
                         "and Max (press = on, press again = off)"));
    togBtn.setClickingTogglesState(true);
    togBtn.addListener(this);

    addAndMakeVisible(mapBtn);
    mapBtn.setButtonText(TR_ID("button:aaefcc35", "MAP"));
    Fanfare::setButtonRole(mapBtn, Fanfare::ButtonRole::Standard);
    mapBtn.addListener(this);

    addAndMakeVisible(learnBtn);
    learnBtn.setButtonText(TR_ID("button:20203eed", "LEARN"));
    Fanfare::setButtonRole(learnBtn, Fanfare::ButtonRole::Primary);
    learnBtn.setTooltip(TR_ID("tooltip:e7c9b1e8",
                              "Arm learn: wiggle a knob to bind the selected param"));
    learnBtn.addListener(this);

    // Keyboard profile row (inside Tab 1)
    addAndMakeVisible(keyboardRowLabel);
    keyboardRowLabel.setText(TR_ID("label:eb0661bb", "Keyboard:"),
                             juce::dontSendNotification);

    addAndMakeVisible(makerSelector);
    makerSelector.setTextWhenNothingSelected(TR("Manufacturer..."));
    {
      const auto makers = Fanfare::ControllerTemplateLibrary::makers();
      for (size_t i = 0; i < makers.size(); ++i)
        makerSelector.addItem(makers[i], (int)(100 + i));
    }
    makerSelector.onChange = [this] { refreshKeyboardSelectorForMaker(); };

    addAndMakeVisible(keyboardSelector);
    keyboardSelector.setTextWhenNothingSelected(TR("Select keyboard..."));
    keyboardSelector.onChange = [this] { applySelectedKeyboardTemplate(); };

    addAndMakeVisible(ck88PresetBtn);
    Fanfare::setButtonRole(ck88PresetBtn, Fanfare::ButtonRole::Standard);
    ck88PresetBtn.setTooltip(
        TR("Allow every control in your active keyboard profile on this strip "
           "(click). Right-click or press Edit to customize."));
    ck88PresetBtn.addListener(this);
    ck88PresetBtn.addMouseListener(this, false);

    addAndMakeVisible(editProfileBtn);
    editProfileBtn.setButtonText(TR_ID("button:aec957ab", "Edit..."));
    Fanfare::setButtonRole(editProfileBtn, Fanfare::ButtonRole::Subtle);
    editProfileBtn.setTooltip(
        TR("Open the two-pane Manufacturer/Keyboard picker and verify or Learn "
           "individual CCs"));
    editProfileBtn.onClick = [] { Fanfare::showControllerProfileEditor(); };

    // Selected plugin-mapping editor row (inside Tab 1)
    addAndMakeVisible(selMinLabel);
    selMinLabel.setText(TR_ID("label:a3e5357f", "Sel Min:"),
                        juce::dontSendNotification);
    addAndMakeVisible(selMinEditor);
    selMinEditor.setInputRestrictions(5, "0123456789.");
    selMinEditor.onTextChange = [this] { applySelectedRange(); };

    addAndMakeVisible(selMaxLabel);
    selMaxLabel.setText(TR_ID("label:cdb76ff7", "Max:"),
                        juce::dontSendNotification);
    addAndMakeVisible(selMaxEditor);
    selMaxEditor.setInputRestrictions(5, "0123456789.");
    selMaxEditor.onTextChange = [this] { applySelectedRange(); };

    addAndMakeVisible(selLearnBtn);
    selLearnBtn.setButtonText(TR_ID("button:d7e209c9", "RE-LEARN"));
    Fanfare::setButtonRole(selLearnBtn, Fanfare::ButtonRole::Primary);
    selLearnBtn.onClick = [this] { armSelectedRelearn(); };

    addAndMakeVisible(selInvBtn);
    selInvBtn.setButtonText(TR_ID("button:bdcc4b83", "INV"));
    Fanfare::setButtonRole(selInvBtn, Fanfare::ButtonRole::Foh);
    selInvBtn.setTooltip(
        TR_ID("tooltip:f7794e11", "Toggle invert on selected mapping"));
    selInvBtn.setClickingTogglesState(true);
    selInvBtn.onClick = [this] { toggleSelectedInvert(); };

    addAndMakeVisible(selTogBtn);
    selTogBtn.setButtonText(TR_ID("button:8b7d6f68", "TOG"));
    Fanfare::setButtonRole(selTogBtn, Fanfare::ButtonRole::Foh);
    selTogBtn.setTooltip(TR("Toggle latch mode on selected mapping (press = on, "
                            "press again = off)"));
    selTogBtn.setClickingTogglesState(true);
    selTogBtn.onClick = [this] { toggleSelectedToggleMode(); };

    addAndMakeVisible(delBtn);
    delBtn.setButtonText(TR_ID("button:a80ccdcb", "DELETE"));
    Fanfare::setButtonRole(delBtn, Fanfare::ButtonRole::Danger);
    delBtn.onClick = [this] { deleteSelected(); };

    // --- Tab 2: Passthrough & Swap ---
    addAndMakeVisible(passFromLabel);
    passFromLabel.setText(TR_ID("label:3269acf2", "Pass:"),
                          juce::dontSendNotification);
    passFromLabel.setTooltip(
        TR("CC Passthrough: remap incoming CC to a different "
           "CC for plugin internal learn"));
    addAndMakeVisible(passFromEditor);
    passFromEditor.setInputRestrictions(3, "0123456789");
    passFromEditor.setTooltip(TR_ID("tooltip:4f5dfa4c", "Incoming CC number"));

    addAndMakeVisible(passToLabel);
    passToLabel.setText(">", juce::dontSendNotification);
    addAndMakeVisible(passToEditor);
    passToEditor.setInputRestrictions(3, "0123456789");
    passToEditor.setTooltip(
        TR_ID("tooltip:de3d0d55", "Outgoing CC number (what the plugin receives)"));

    addAndMakeVisible(passBtn);
    passBtn.setButtonText(TR_ID("button:a29281cd", "PASS"));
    Fanfare::setButtonRole(passBtn, Fanfare::ButtonRole::Standard);
    passBtn.setTooltip(
        TR("Add CC passthrough remap (for plugins with internal MIDI learn)"));
    passBtn.addListener(this);

    addAndMakeVisible(learnChLabel);
    learnChLabel.setText(TR_ID("label:a4fb12c2", "Learn Ch:"),
                         juce::dontSendNotification);
    learnChLabel.setTooltip(
        TR_ID("tooltip:03e9e5cc", "Only capture learn CCs from this MIDI channel."));
    addAndMakeVisible(learnChSelector);
    learnChSelector.addItem(TR_ID("menu:a042e5c7", "Any"), 1);
    for (int ch = 1; ch <= 16; ++ch)
      learnChSelector.addItem("Ch " + juce::String(ch), 1 + ch);
    {
      const int ov = slot.getMidiChannelOverride();
      learnChSelector.setSelectedId(ov >= 1 && ov <= 16 ? 1 + ov : 1,
                                    juce::dontSendNotification);
    }

    addAndMakeVisible(swapLabel);
    swapLabel.setText(TR_ID("label:f9f2515e", "Swap:"),
                      juce::dontSendNotification);
    swapLabel.setTooltip(TR("Instrument swap: one CC alternates which of the two "
                            "plugins plays (both stay loaded)"));
    addAndMakeVisible(swapACombo);
    swapACombo.setTooltip(
        TR_ID("tooltip:3875a5f5", "First plugin of the swap pair"));
    addAndMakeVisible(swapBCombo);
    swapBCombo.setTooltip(
        TR_ID("tooltip:918db722", "Second plugin of the swap pair"));
    addAndMakeVisible(swapCCEditor);
    swapCCEditor.setInputRestrictions(3, "0123456789");
    swapCCEditor.setTooltip(
        TR("CC that toggles the swap (press = B plays, press again = A plays)"));
    addAndMakeVisible(swapLearnBtn);
    swapLearnBtn.setButtonText("L");
    Fanfare::setButtonRole(swapLearnBtn, Fanfare::ButtonRole::Primary);
    swapLearnBtn.setTooltip(
        TR("Learn instrument swap CC (press = B plays, press again = A plays)"));
    swapLearnBtn.onClick = [this] { armSwapLearn(); };
    refreshSwapCombos();
    swapACombo.onChange = [this] { applySwapBinding(); };
    swapBCombo.onChange = [this] { applySwapBinding(); };
    swapCCEditor.onTextChange = [this] { applySwapBinding(); };

    addAndMakeVisible(requestTemplateBtn);
    requestTemplateBtn.setButtonText(
        TR_ID("button:b59aff80", "Make a request..."));
    Fanfare::setButtonRole(requestTemplateBtn, Fanfare::ButtonRole::Subtle);
    requestTemplateBtn.setTooltip(
        TR("Keyboard missing or needs verification? Send a controller request to "
           "the developer."));
    requestTemplateBtn.onClick = [] {
      if (!Fanfare::FeedbackClient::enabled()) {
        juce::AlertWindow::showMessageBoxAsync(
            juce::MessageBoxIconType::InfoIcon, "Feedback unavailable",
            "This build was compiled without the feedback feature.");
        return;
      }
      Fanfare::showControllerSuggestDialog();
    };

    // --- Pinned "All Assignments on Strip" overview list ---
    addAndMakeVisible(listHeaderLabel);
    listHeaderLabel.setFont(BoutiqueLookAndFeel::uiFont(11.5f, true));
    listHeaderLabel.setColour(juce::Label::textColourId,
                              ThemeManager::get(Theme::Role::engrave));

    addAndMakeVisible(listRemoveBtn);
    listRemoveBtn.setButtonText(TR_ID("cc-stage:remove-selected", "Remove"));
    Fanfare::setButtonRole(listRemoveBtn, Fanfare::ButtonRole::Danger);
    listRemoveBtn.setTooltip(
        TR_ID("cc-stage:remove-selected-tip",
              "Remove the selected Plugin CC, Passthrough, or Swap assignment."));
    listRemoveBtn.onClick = [this] { deleteSelected(); };
    listRemoveBtn.setEnabled(false);

    addAndMakeVisible(mappingList);
    mappingList.setModel(this);
    mappingList.setColour(juce::ListBox::backgroundColourId,
                          ThemeManager::get(Theme::Role::sunken));
    mappingList.setColour(juce::ListBox::outlineColourId,
                          ThemeManager::get(Theme::Role::border));
    mappingList.setOutlineThickness(1);
    mappingList.setRowHeight(24);

    // --- Footer status + Save Song ---
    addAndMakeVisible(statusLabel);
    statusLabel.setColour(juce::Label::textColourId,
                          ThemeManager::get(Theme::Role::warn));
    statusLabel.setFont(BoutiqueLookAndFeel::uiFont(11.5f));

    addAndMakeVisible(saveSongBtn);
    saveSongBtn.setButtonText(TR_ID("cc-stage:save-song", "Save Song"));
    Fanfare::setButtonRole(saveSongBtn, Fanfare::ButtonRole::Primary);
    saveSongBtn.setTooltip(
        TR_ID("cc-stage:save-song-tip",
              "Save song-only CC and override changes to the current song file."));
    saveSongBtn.onClick = [this] { saveSongNow(); };
    updateSaveButton();

    // Label styling
    const auto lblFont =
        ThemeManager::isStudio()
            ? BoutiqueLookAndFeel::uiFont(12.0f, true)
            : juce::Font(juce::FontOptions("Barlow Condensed", 12.0f,
                                           juce::Font::bold));
    for (auto *lbl : {&swapLabel, &chLabel, &minLabel, &maxLabel, &ccLabel,
                      &passFromLabel, &passToLabel, &selMinLabel, &selMaxLabel,
                      &learnChLabel, &keyboardRowLabel}) {
      lbl->setFont(lblFont);
      lbl->setColour(juce::Label::textColourId,
                     ThemeManager::get(Theme::Role::engrave));
    }

    syncKeyboardSelectorsFromProfile();
    Fanfare::ControllerProfile::get().addChangeListener(this);
    Fanfare::StageSetupManager::getInstance().addChangeListener(this);

    updateSetupBadge();
    updateMappingList();
    mappingList.updateContent();
    updateTabTitles();
    setActiveTab(0);
    selectedRowsChanged(-1);
    setSize(700, 510);

    // Opened via long-press on the strip's FOH / IEM / MUTE button
    if (autoArmLearn == 1) {
      if (context.stripIndex >= 0)
        mixerModule->armControl(Fanfare::StageControl::foh);
      else
        armFaderLearn(true);
    } else if (autoArmLearn == 2) {
      if (context.stripIndex >= 0)
        mixerModule->armControl(Fanfare::StageControl::iem);
      else
        armFaderLearn(false);
    } else if (autoArmLearn == 3) {
      if (context.stripIndex >= 0)
        mixerModule->armControl(Fanfare::StageControl::mute);
      else
        armMuteLearn();
    }
  }

  ~CCMappingComponent() override {
    Fanfare::ControllerProfile::get().removeChangeListener(this);
    Fanfare::StageSetupManager::getInstance().removeChangeListener(this);
    disarmAllLearn();
  }

  void refreshPluginList() {
    pluginSelector.clear(juce::dontSendNotification);
    bool hasPlugins = false;
    for (int i = 0; i < slot.getChainSize(); ++i) {
      auto name = slot.getPluginName(i);
      if (name.isNotEmpty()) {
        pluginSelector.addItem(name, i + 1);
        hasPlugins = true;
      }
    }
    if (!hasPlugins) {
      pluginSelector.setTextWhenNothingSelected(
          TR_ID("label:e005b673", "No Plugins Loaded"));
      pluginSelector.setEnabled(false);
    } else {
      pluginSelector.setTextWhenNothingSelected(
          TR_ID("label:dd87ffbd", "Select Plugin..."));
      pluginSelector.setEnabled(true);
    }
    paramSelector.clear(juce::dontSendNotification);
    paramSelector.setTextWhenNothingSelected(
        TR_ID("label:3f05d7d1", "Select Parameter..."));
    paramSelector.setEnabled(false);
  }

  void updateParamSelector(int chainIndex) {
    paramSelector.clear(juce::dontSendNotification);
    auto params = slot.getParameterNames(chainIndex);
    if (params.isEmpty()) {
      paramSelector.setTextWhenNothingSelected(
          TR_ID("label:48a7712a", "No Params"));
      paramSelector.setEnabled(false);
      return;
    }
    int id = 1;
    for (const auto &p : params)
      paramSelector.addItem(p, id++);
    paramSelector.setTextWhenNothingSelected(
        TR_ID("label:3f05d7d1", "Select Parameter..."));
    paramSelector.setEnabled(true);
  }

  juce::String getParamId(int chainIndex, int paramIndex) const {
    if (auto *plugin = slot.getPluginInstance(chainIndex)) {
      auto &params = plugin->getParameters();
      if (paramIndex >= 0 && paramIndex < (int)params.size())
        if (auto *withId = dynamic_cast<juce::AudioProcessorParameterWithID *>(
                params[paramIndex]))
          return withId->paramID;
    }
    return {};
  }

  void comboBoxChanged(juce::ComboBox *box) override {
    if (box == &pluginSelector) {
      int id = box->getSelectedId();
      if (id > 0)
        updateParamSelector(id - 1);
      else {
        paramSelector.clear(juce::dontSendNotification);
        paramSelector.setEnabled(false);
      }
    }
  }

  void buttonClicked(juce::Button *b) override {
    if (b == &mapBtn)
      addManualMapping();
    else if (b == &learnBtn)
      armNewParamLearn();
    else if (b == &passBtn)
      addPassthroughMapping();
    else if (b == &ck88PresetBtn)
      applyControllerProfile();
  }

  void mouseDown(const juce::MouseEvent &e) override {
    if (e.eventComponent == &ck88PresetBtn && e.mods.isPopupMenu()) {
      Fanfare::showControllerProfileEditor();
      return;
    }
    juce::Component::mouseDown(e);
  }

  // ---- Fallback legacy fader/mute learn (used when stripIndex < 0) ----
  void armFaderLearn(bool isFoh) {
    disarmAllLearn();
    const auto gen = ++learnGeneration;
    const auto songGen = context.songGeneration;
    Fanfare::LearnTarget t;
    t.channelFilter = learnChannelFilter();
    t.isFader = true;
    t.isFohFader = isFoh;

    juce::Component::SafePointer<CCMappingComponent> safe(this);
    LearnBus::getInstance().arm(t, this, [safe, isFoh, gen, songGen](int cc, int) {
      if (safe == nullptr || safe->learnGeneration != gen ||
          safe->context.songGeneration != songGen)
        return;
      if (isFoh)
        safe->slot.setFohCC(cc);
      else
        safe->slot.setIemCC(cc);
      safe->slot.allowCC(cc);
      safe->refreshAfterCapture(cc);
    });
    statusLabel.setText(
        TR_ID("label:f43af8df", "LEARNING: ") +
            (isFoh ? juce::String("FOH fader") : juce::String("IEM fader")),
        juce::dontSendNotification);
  }

  void armMuteLearn() {
    disarmAllLearn();
    const auto gen = ++learnGeneration;
    const auto songGen = context.songGeneration;
    Fanfare::LearnTarget t;
    t.channelFilter = learnChannelFilter();
    t.isFader = true;

    juce::Component::SafePointer<CCMappingComponent> safe(this);
    LearnBus::getInstance().arm(t, this, [safe, gen, songGen](int cc, int) {
      if (safe == nullptr || safe->learnGeneration != gen ||
          safe->context.songGeneration != songGen)
        return;
      safe->slot.setMuteCC(cc);
      safe->slot.allowCC(cc);
      safe->refreshAfterCapture(cc);
    });
    statusLabel.setText(
        TR_ID("label:b7ecfd1c",
              "LEARNING: mute toggle (press = mute, again = unmute)"),
        juce::dontSendNotification);
  }

  // ---- Instrument swap ----
  void refreshSwapCombos() {
    auto fill = [this](juce::ComboBox &box, const juce::String &hint) {
      box.clear(juce::dontSendNotification);
      for (int i = 0; i < juce::jmin(3, slot.getChainSize()); ++i) {
        auto name = slot.getPluginName(i);
        if (name.isNotEmpty())
          box.addItem(name, i + 1);
      }
      box.setTextWhenNothingSelected(hint);
    };
    fill(swapACombo, TR("Pick A"));
    fill(swapBCombo, TR("Pick B"));
    swapACombo.setSelectedId(slot.getSwapA() + 1, juce::dontSendNotification);
    swapBCombo.setSelectedId(slot.getSwapB() + 1, juce::dontSendNotification);
    swapCCEditor.setText(formatOptionalCC(slot.getSwapCC()),
                         juce::dontSendNotification);
  }

  void applySwapBinding() {
    const int prevCC = slot.getSwapCC();
    int a = swapACombo.getSelectedId() - 1;
    int b = swapBCombo.getSelectedId() - 1;
    if (a < 0 || b < 0) {
      slot.setSwapPair(-1, a, b);
      if (prevCC >= 0)
        markSongDirty();
      updateMappingList();
      mappingList.updateContent();
      return;
    }
    if (a == b) {
      statusLabel.setText(
          TR_ID("label:ee2a31e5", "Swap: pick two different plugins."),
          juce::dontSendNotification);
      return;
    }
    int cc = parseOptionalCC(swapCCEditor);
    if (cc < 0) {
      slot.setSwapPair(-1, a, b);
      if (prevCC >= 0)
        markSongDirty();
      updateMappingList();
      mappingList.updateContent();
      return;
    }
    slot.setSwapPair(cc, a, b);
    markSongDirty();
    updateMappingList();
    mappingList.updateContent();
    statusLabel.setText(TR_ID("label:c00a4315", "Swap bound: CC") +
                            juce::String(cc) + " toggles " +
                            slot.getPluginName(a) + " / " +
                            slot.getPluginName(b),
                        juce::dontSendNotification);
  }

  void armSwapLearn() {
    int a = swapACombo.getSelectedId() - 1;
    int b = swapBCombo.getSelectedId() - 1;
    if (a < 0 || b < 0 || a == b) {
      statusLabel.setText(
          TR_ID("label:aa3c15a0",
                "Pick two different plugins for the swap first."),
          juce::dontSendNotification);
      return;
    }
    disarmAllLearn();
    const auto gen = ++learnGeneration;
    const auto songGen = context.songGeneration;
    Fanfare::LearnTarget t;
    t.channelFilter = learnChannelFilter();
    t.isFader = true;

    juce::Component::SafePointer<CCMappingComponent> safe(this);
    LearnBus::getInstance().arm(t, this, [safe, a, b, gen, songGen](int cc, int) {
      if (safe == nullptr || safe->learnGeneration != gen ||
          safe->context.songGeneration != songGen)
        return;
      safe->slot.setSwapPair(cc, a, b);
      safe->refreshAfterCapture(cc);
    });
    statusLabel.setText(TR_ID("label:e9a1cd4e", "LEARNING: instrument swap"),
                        juce::dontSendNotification);
  }

  void armNewParamLearn() {
    int chainIdx = pluginSelector.getSelectedId() - 1;
    int paramIdx = paramSelector.getSelectedId() - 1;
    if (chainIdx < 0 || paramIdx < 0) {
      statusLabel.setText(
          TR_ID("label:dc8203c9", "Select a plugin and parameter first."),
          juce::dontSendNotification);
      return;
    }
    float mn = juce::jlimit(0.0f, 1.0f, minEditor.getText().getFloatValue());
    float mx = juce::jlimit(0.0f, 1.0f, maxEditor.getText().getFloatValue());
    armParamLearn(chainIdx, paramIdx, mn, mx, invBtn.getToggleState(),
                  togBtn.getToggleState());
  }

  void armParamLearn(int chainIdx, int paramIdx, float mn, float mx,
                     bool inv = false, bool tog = false) {
    auto names = slot.getParameterNames(chainIdx);
    if (paramIdx < 0 || paramIdx >= names.size()) {
      statusLabel.setText(
          TR_ID("label:b27b210a", "Selected parameter is no longer available."),
          juce::dontSendNotification);
      return;
    }
    disarmAllLearn();
    const auto gen = ++learnGeneration;
    const auto songGen = context.songGeneration;
    mn = juce::jlimit(0.0f, 1.0f, mn);
    mx = juce::jlimit(0.0f, 1.0f, mx);
    juce::String paramId = getParamId(chainIdx, paramIdx);
    juce::String pname = names[paramIdx];

    Fanfare::LearnTarget t;
    t.channelFilter = learnChannelFilter();
    t.isFader = false;
    t.chainIndex = chainIdx;
    t.paramId = paramId;
    t.parameterIndex = paramIdx;

    juce::Component::SafePointer<CCMappingComponent> safe(this);
    LearnBus::getInstance().arm(
        t, this,
        [safe, chainIdx, paramIdx, paramId, mn, mx, inv, tog, gen,
         songGen](int cc, int) {
          if (safe == nullptr || safe->learnGeneration != gen ||
              safe->context.songGeneration != songGen)
            return;
          safe->slot.mapCCToParameter(cc, chainIdx, paramId, paramIdx, mn, mx,
                                      inv, tog);
          safe->refreshAfterCapture(cc);
        });
    statusLabel.setText("LEARNING: " + slot.getName() + " -> " + pname,
                        juce::dontSendNotification);
  }

  void armSelectedRelearn() {
    int row = mappingList.getSelectedRow();
    if (row < 0 || row >= (int)mappings.size())
      return;
    auto &m = mappings[row];
    if (m.type != MappingItem::Parameter)
      return;
    armParamLearn(m.mapping.chainIndex, m.mapping.parameterIndex,
                  m.mapping.minValue, m.mapping.maxValue, m.mapping.invert,
                  m.mapping.toggle);
  }

  // ---- Quick Learn ----
  void armQuickLearn() {
    disarmAllLearn();
    const auto gen = ++learnGeneration;
    const auto songGen = context.songGeneration;
    quickLearn.active = true;
    quickLearn.hasCC = false;
    quickLearn.hasParam = false;
    quickLearn.armedAtMs = (juce::int64)juce::Time::getMillisecondCounter();
    quickLearn.baseline.clear();
    quickLearn.bestDelta = 0.0f;
    quickLearn.bestChain = -1;
    quickLearn.bestParam = -1;
    quickLearn.commitPending = false;
    quickLearnBtn.setToggleState(true, juce::dontSendNotification);

    for (int i = 0; i < slot.getChainSize(); ++i) {
      if (auto *p = slot.getPluginInstance(i)) {
        auto &params = p->getParameters();
        for (int j = 0; j < (int)params.size(); ++j)
          quickLearn.baseline[i * 100000 + j] = params[j]->getValue();
      }
    }

    paramDetector.safeOwner = this;
    paramDetector.onParameterChanged = [this](juce::AudioProcessor *proc,
                                              int paramIdx) {
      if (!quickLearn.active || quickLearn.hasParam)
        return;
      if ((juce::int64)juce::Time::getMillisecondCounter() -
              quickLearn.armedAtMs <
          200)
        return;

      int chainIdx = -1;
      for (int i = 0; i < slot.getChainSize(); ++i) {
        if (slot.getPluginInstance(i) == proc) {
          chainIdx = i;
          break;
        }
      }
      if (chainIdx < 0 || paramIdx < 0 ||
          paramIdx >= (int)proc->getParameters().size())
        return;

      const float now = proc->getParameters()[paramIdx]->getValue();
      auto it = quickLearn.baseline.find(chainIdx * 100000 + paramIdx);
      if (it == quickLearn.baseline.end())
        return;

      const float delta = std::abs(now - it->second);
      if (delta < 0.004f)
        return;

      if (delta > quickLearn.bestDelta) {
        quickLearn.bestDelta = delta;
        quickLearn.bestChain = chainIdx;
        quickLearn.bestParam = paramIdx;
      }

      if (!quickLearn.commitPending) {
        quickLearn.commitPending = true;
        juce::Component::SafePointer<CCMappingComponent> safe(this);
        juce::Timer::callAfterDelay(180, [safe] {
          if (safe != nullptr)
            safe->commitQuickParam();
        });
      }
    };

    for (int i = 0; i < slot.getChainSize(); ++i) {
      if (auto *p = slot.getPluginInstance(i))
        p->addListener(&paramDetector);
    }

    Fanfare::LearnTarget t;
    t.channelFilter = learnChannelFilter();
    t.isFader = false;
    t.label = "QUICK LEARN";
    juce::Component::SafePointer<CCMappingComponent> safe(this);
    LearnBus::getInstance().arm(t, this, [safe, gen, songGen](int cc, int) {
      if (safe == nullptr || safe->learnGeneration != gen ||
          safe->context.songGeneration != songGen)
        return;
      safe->onCCWiggled(cc);
    });

    statusLabel.setText(
        "QUICK LEARN: move a plugin knob, then a CC (either order).",
        juce::dontSendNotification);
  }

  void commitQuickParam() {
    quickLearn.commitPending = false;
    if (!quickLearn.active || quickLearn.hasParam)
      return;
    if (quickLearn.bestChain < 0 || quickLearn.bestParam < 0)
      return;
    onParamWiggled(quickLearn.bestChain, quickLearn.bestParam);
  }

  void disarmQuickLearn() {
    if (!quickLearn.active)
      return;
    ++learnGeneration;
    quickLearn.active = false;
    quickLearn.hasCC = false;
    quickLearn.hasParam = false;
    quickLearnBtn.setToggleState(false, juce::dontSendNotification);
    for (int i = 0; i < slot.getChainSize(); ++i) {
      if (auto *p = slot.getPluginInstance(i))
        p->removeListener(&paramDetector);
    }
    LearnBus::getInstance().disarmIfOwner(this);
  }

  void disarmAllLearn() {
    ++learnGeneration;
    disarmQuickLearn();
    if (mixerModule)
      mixerModule->cancelLearn();
    LearnBus::getInstance().disarmIfOwner(this);
  }

  void onCCWiggled(int cc) {
    if (!quickLearn.active)
      return;
    if (!quickLearn.hasParam) {
      quickLearn.hasCC = true;
      quickLearn.cc = cc;
      statusLabel.setText("QUICK LEARN: CC" + juce::String(cc) +
                              " captured. Now move a plugin knob.",
                          juce::dontSendNotification);
      const auto gen = ++learnGeneration;
      const auto songGen = context.songGeneration;
      Fanfare::LearnTarget t;
      t.channelFilter = learnChannelFilter();
      t.isFader = false;
      t.label = "QUICK LEARN";
      juce::Component::SafePointer<CCMappingComponent> safe(this);
      LearnBus::getInstance().arm(t, this, [safe, gen, songGen](int cc2, int) {
        if (safe == nullptr || safe->learnGeneration != gen ||
            safe->context.songGeneration != songGen)
          return;
        safe->onCCWiggled(cc2);
      });
      return;
    }
    completeQuickLearn(cc, quickLearn.chainIndex, quickLearn.paramIndex,
                       quickLearn.paramId);
  }

  void onParamWiggled(int chainIdx, int paramIdx) {
    if (!quickLearn.active || paramIdx < 0)
      return;

    juce::String paramId;
    juce::String pname;
    if (auto *plugin = slot.getPluginInstance(chainIdx)) {
      auto &params = plugin->getParameters();
      if (paramIdx < (int)params.size()) {
        pname = params[paramIdx]->getName(64);
        if (auto *withId = dynamic_cast<juce::AudioProcessorParameterWithID *>(
                params[paramIdx]))
          paramId = withId->paramID;
      }
    }

    if (!quickLearn.hasCC) {
      quickLearn.hasParam = true;
      quickLearn.chainIndex = chainIdx;
      quickLearn.paramIndex = paramIdx;
      quickLearn.paramId = paramId;
      quickLearn.paramName = pname;
      statusLabel.setText("QUICK LEARN: " + pname +
                              " captured. Now wiggle a CC.",
                          juce::dontSendNotification);
      return;
    }
    completeQuickLearn(quickLearn.cc, chainIdx, paramIdx, paramId);
  }

  void completeQuickLearn(int cc, int chainIdx, int paramIdx,
                          const juce::String &paramId) {
    float mn = minEditor.getText().getFloatValue();
    float mx = maxEditor.getText().getFloatValue();
    if (mn < 0.0f || mn > 1.0f)
      mn = 0.0f;
    if (mx < 0.0f || mx > 1.0f)
      mx = 1.0f;
    bool inv = invBtn.getToggleState();
    bool tog = togBtn.getToggleState();
    const juce::String conflict = ccConflictNote(cc);
    slot.mapCCToParameter(cc, chainIdx, paramId, paramIdx, mn, mx, inv, tog);

    disarmQuickLearn();
    markSongDirty();
    updateMappingList();
    mappingList.updateContent();
    updateTabTitles();
    auto paramNames = slot.getParameterNames(chainIdx);
    const juce::String boundParamName =
        (paramIdx >= 0 && paramIdx < paramNames.size()) ? paramNames[paramIdx]
                                                        : "Unknown";
    statusLabel.setText(TR_ID("label:1c70ba9a", "QUICK LEARN bound: CC") +
                            juce::String(cc) + " -> " +
                            slot.getPluginName(chainIdx) + " : " +
                            boundParamName + (inv ? " [INV]" : "") +
                            (tog ? " [TOG]" : "") + conflict,
                        juce::dontSendNotification);
  }

  void toggleSelectedInvert() {
    int row = mappingList.getSelectedRow();
    if (row < 0 || row >= (int)mappings.size())
      return;
    auto &m = mappings[row];
    if (m.type != MappingItem::Parameter)
      return;
    bool newState = selInvBtn.getToggleState();
    slot.setCCInvert(m.cc, newState);
    m.mapping.invert = newState;
    markSongDirty();
    updateMappingList();
    mappingList.repaintRow(row);
    statusLabel.setText(TR_ID("label:956bafa2", "CC") + juce::String(m.cc) +
                            (newState ? " inverted." : " normal."),
                        juce::dontSendNotification);
  }

  void toggleSelectedToggleMode() {
    int row = mappingList.getSelectedRow();
    if (row < 0 || row >= (int)mappings.size())
      return;
    auto &m = mappings[row];
    if (m.type != MappingItem::Parameter)
      return;
    bool newState = selTogBtn.getToggleState();
    slot.setCCToggle(m.cc, newState);
    m.mapping.toggle = newState;
    markSongDirty();
    updateMappingList();
    mappingList.repaintRow(row);
    statusLabel.setText("CC" + juce::String(m.cc) +
                            (newState ? " toggle mode." : " direct mode."),
                        juce::dontSendNotification);
  }

  // ---- Unified "All Assignments on Strip" ListBoxModel ----
  int getNumRows() override { return (int)mappings.size(); }

  void paintListBoxItem(int rowNumber, juce::Graphics &g, int width, int height,
                        bool rowIsSelected) override {
    if (rowNumber < 0 || rowNumber >= (int)mappings.size())
      return;
    const auto &t = ThemeManager::getInstance().active();
    const auto &m = mappings[rowNumber];
    g.setColour(rowIsSelected ? t.accent.withAlpha(0.18f)
                              : ((rowNumber % 2 == 0) ? t.sunken : t.panelAlt));
    g.fillRect(0, 0, width, height - 1);

    // Left category pill
    juce::Rectangle<int> rowRect(6, 3, width - 12, height - 6);
    auto tagRect = rowRect.removeFromLeft(66);
    g.setColour(m.tagColour.withAlpha(0.18f));
    g.fillRoundedRectangle(tagRect.toFloat(), 4.0f);
    g.setColour(m.tagColour);
    g.setFont(BoutiqueLookAndFeel::uiFont(9.5f, true));
    g.drawText(m.tagText, tagRect, juce::Justification::centred, true);

    rowRect.removeFromLeft(8);

    // Right scope badge
    if (m.scopeText.isNotEmpty()) {
      auto scopeRect = rowRect.removeFromRight(78);
      g.setColour(m.scopeColour.withAlpha(0.15f));
      g.fillRoundedRectangle(scopeRect.toFloat(), 4.0f);
      g.setColour(m.scopeColour);
      g.setFont(BoutiqueLookAndFeel::uiFont(9.5f, true));
      g.drawText(m.scopeText, scopeRect, juce::Justification::centred, true);
      rowRect.removeFromRight(6);
    }

    // Main text
    g.setColour(m.dimmed ? t.textDim : t.text);
    g.setFont(BoutiqueLookAndFeel::monoFont(11.5f));
    g.drawText(m.summaryText, rowRect, juce::Justification::centredLeft, true);
  }

  void selectedRowsChanged(int lastRowSelected) override {
    const bool hasSel =
        (lastRowSelected >= 0 && lastRowSelected < (int)mappings.size());
    const bool isParam =
        hasSel && mappings[lastRowSelected].type == MappingItem::Parameter;
    const bool isRemovable =
        hasSel && (mappings[lastRowSelected].type == MappingItem::Parameter ||
                   mappings[lastRowSelected].type == MappingItem::Passthrough ||
                   mappings[lastRowSelected].type == MappingItem::Swap);

    selMinEditor.setEnabled(isParam);
    selMaxEditor.setEnabled(isParam);
    selLearnBtn.setEnabled(isParam);
    selInvBtn.setEnabled(isParam);
    selTogBtn.setEnabled(isParam);
    delBtn.setEnabled(isRemovable);
    listRemoveBtn.setEnabled(isRemovable);

    if (isParam) {
      const auto &m = mappings[lastRowSelected];
      selMinEditor.setText(juce::String(m.mapping.minValue, 2),
                           juce::dontSendNotification);
      selMaxEditor.setText(juce::String(m.mapping.maxValue, 2),
                           juce::dontSendNotification);
      selInvBtn.setToggleState(m.mapping.invert, juce::dontSendNotification);
      selTogBtn.setToggleState(m.mapping.toggle, juce::dontSendNotification);
    } else {
      selMinEditor.setText(TR_ID("label:1ae8e3d3", "--"),
                           juce::dontSendNotification);
      selMaxEditor.setText("--", juce::dontSendNotification);
      selInvBtn.setToggleState(false, juce::dontSendNotification);
      selTogBtn.setToggleState(false, juce::dontSendNotification);
    }

    if (hasSel) {
      const auto type = mappings[lastRowSelected].type;
      if (type == MappingItem::Mixer && activeTab != 0)
        setActiveTab(0);
      else if (type == MappingItem::Parameter && activeTab != 1)
        setActiveTab(1);
      else if ((type == MappingItem::Passthrough || type == MappingItem::Swap) &&
               activeTab != 2)
        setActiveTab(2);
    }
  }

  void addManualMapping() {
    const auto ccTxt = ccEditor.getText().trim();
    int cc = ccTxt.isEmpty() ? -1 : ccTxt.getIntValue();
    int chainIdx = pluginSelector.getSelectedId() - 1;
    int paramIdx = paramSelector.getSelectedId() - 1;
    auto params = (chainIdx >= 0) ? slot.getParameterNames(chainIdx)
                                  : juce::StringArray{};
    if (cc < 0 || cc > 127 || chainIdx < 0 || paramIdx < 0 ||
        paramIdx >= params.size()) {
      statusLabel.setText(
          TR_ID("label:e307b135",
                "Select plugin, parameter, and a valid CC (0-127)."),
          juce::dontSendNotification);
      return;
    }
    float mn = juce::jlimit(0.0f, 1.0f, minEditor.getText().getFloatValue());
    float mx = juce::jlimit(0.0f, 1.0f, maxEditor.getText().getFloatValue());
    bool inv = invBtn.getToggleState();
    bool tog = togBtn.getToggleState();
    juce::String paramId = getParamId(chainIdx, paramIdx);
    const juce::String conflict = ccConflictNote(cc);
    slot.mapCCToParameter(cc, chainIdx, paramId, paramIdx, mn, mx, inv, tog);
    markSongDirty();
    updateMappingList();
    mappingList.updateContent();
    updateTabTitles();
    ccEditor.setText("");
    invBtn.setToggleState(false, juce::dontSendNotification);
    togBtn.setToggleState(false, juce::dontSendNotification);
    statusLabel.setText(TR_ID("label:1e54f78f", "Mapped CC") +
                            juce::String(cc) + (inv ? " [INV]" : "") +
                            (tog ? " [TOG]" : "") + "." + conflict,
                        juce::dontSendNotification);
  }

  void addPassthroughMapping() {
    const auto inTxt = passFromEditor.getText().trim();
    const auto outTxt = passToEditor.getText().trim();
    int inCC = inTxt.isEmpty() ? -1 : inTxt.getIntValue();
    int outCC = outTxt.isEmpty() ? -1 : outTxt.getIntValue();
    if (inCC < 0 || inCC > 127 || outCC < 0 || outCC > 127) {
      statusLabel.setText(
          TR_ID("label:715a1d6a",
                "Enter valid CC numbers (0-127) for passthrough."),
          juce::dontSendNotification);
      return;
    }
    slot.addCCPassthrough(inCC, outCC);
    markSongDirty();
    updateMappingList();
    mappingList.updateContent();
    updateTabTitles();
    passFromEditor.setText("");
    passToEditor.setText("");
    statusLabel.setText(TR_ID("label:3806b4ed", "Passthrough: CC") +
                            juce::String(inCC) + " > CC" + juce::String(outCC) +
                            ".",
                        juce::dontSendNotification);
  }

  void applyControllerProfile() {
    auto &prof = Fanfare::ControllerProfile::get();
    auto ccs = prof.assignedCCs();
    if (ccs.empty()) {
      Fanfare::showControllerProfileEditor();
      return;
    }
    for (int cc : ccs)
      slot.allowCC(cc);
    markSongDirty();
    const auto profName = prof.getName();
    const juce::String label =
        profName.isNotEmpty() ? profName : "Controller profile";
    statusLabel.setText(label + ": allowed " + juce::String((int)ccs.size()) +
                            " controls on this strip.",
                        juce::dontSendNotification);
  }

  void deleteSelected() {
    int row = mappingList.getSelectedRow();
    if (row < 0 || row >= (int)mappings.size())
      return;
    const auto m = mappings[row];
    if (m.type == MappingItem::Passthrough) {
      slot.removeCCPassthrough(m.cc);
      markSongDirty();
      statusLabel.setText(TR_ID("label:9da730cb", "Removed CC") +
                              juce::String(m.cc),
                          juce::dontSendNotification);
    } else if (m.type == MappingItem::Parameter) {
      slot.unmapCC(m.cc);
      markSongDirty();
      statusLabel.setText(TR_ID("label:9da730cb", "Removed CC") +
                              juce::String(m.cc),
                          juce::dontSendNotification);
    } else if (m.type == MappingItem::Swap) {
      slot.setSwapPair(-1, slot.getSwapA(), slot.getSwapB());
      swapCCEditor.setText("", juce::dontSendNotification);
      markSongDirty();
      statusLabel.setText(TR_ID("cc-stage:removed-swap", "Removed A/B swap binding."),
                          juce::dontSendNotification);
    } else {
      return;
    }
    updateMappingList();
    mappingList.updateContent();
    updateTabTitles();
    selectedRowsChanged(mappingList.getSelectedRow());
  }

  void applySelectedRange() {
    int row = mappingList.getSelectedRow();
    if (row < 0 || row >= (int)mappings.size())
      return;
    auto &m = mappings[row];
    if (m.type != MappingItem::Parameter)
      return;
    float mn = juce::jlimit(0.0f, 1.0f, selMinEditor.getText().getFloatValue());
    float mx = juce::jlimit(0.0f, 1.0f, selMaxEditor.getText().getFloatValue());
    slot.mapCCToParameter(m.cc, m.mapping.chainIndex, m.mapping.paramId,
                          m.mapping.parameterIndex, mn, mx, m.mapping.invert,
                          m.mapping.toggle);
    m.mapping.minValue = mn;
    m.mapping.maxValue = mx;
    markSongDirty();
    updateMappingList();
    mappingList.repaintRow(row);
  }

  void updateMappingList() {
    mappings.clear();
    const auto &t = ThemeManager::getInstance().active();
    const juce::Colour fohCol(0xff4cc38a);
    const juce::Colour iemCol(0xff5aa9e6);
    const juce::Colour muteCol(0xffe06c65);
    const juce::Colour amberCol(0xffe29542);

    // 1. Strip Mixer controls (FOH / IEM / Mute)
    auto &mgr = Fanfare::StageSetupManager::getInstance();
    const auto overrides = mgr.getSongControlOverrides();
    struct MixerSpec {
      Fanfare::StageControl ctrl;
      const char *tag;
      juce::Colour col;
      int legacyCC;
    };
    const MixerSpec specs[3] = {
        {Fanfare::StageControl::foh, "FOH", fohCol, slot.getFohCC()},
        {Fanfare::StageControl::iem, "IEM", iemCol, slot.getIemCC()},
        {Fanfare::StageControl::mute, "MUTE", muteCol, slot.getMuteCC()}};

    for (const auto &sp : specs) {
      std::optional<Fanfare::StageControlBinding> shared;
      std::optional<Fanfare::StageControlBinding> local;
      if (context.stripIndex >= 0) {
        shared = mgr.getControl(sp.ctrl, context.stripIndex);
        for (const auto &ov : overrides) {
          if (ov.action == sp.ctrl && ov.strip == context.stripIndex) {
            local = ov;
            break;
          }
        }
      }

      if (local.has_value()) {
        MappingItem item;
        item.type = MappingItem::Mixer;
        item.tagText = sp.tag;
        item.tagColour = sp.col;
        if (local->disabled) {
          item.summaryText =
              TR_ID("cc-stage:muted-sub", "Disabled in this song");
          item.scopeText = TR_ID("cc-stage:badge-muted", "Muted");
          item.scopeColour = t.textDim;
          item.dimmed = true;
        } else {
          const juce::String gStr =
              (local->gesture == Fanfare::StageGesture::note ? "Note " : "CC ") +
              juce::String(local->cc);
          item.summaryText = gStr + "  (" + local->role +
                             (local->channel > 0
                                  ? (" / Ch " + juce::String(local->channel))
                                  : " / Omni") +
                             ")";
          item.scopeText = TR_ID("cc-stage:badge-song", "This song");
          item.scopeColour = amberCol;
        }
        mappings.push_back(std::move(item));
      } else if (sp.legacyCC >= 0) {
        MappingItem item;
        item.type = MappingItem::Mixer;
        item.cc = sp.legacyCC;
        item.tagText = sp.tag;
        item.tagColour = sp.col;
        item.summaryText = Fanfare::ControllerProfile::get().describeCC(sp.legacyCC) +
                           "  (" + TR_ID("cc-stage:legacy-sub", "Song legacy CC") + ")";
        item.scopeText = TR_ID("cc-stage:badge-legacy", "Legacy CC");
        item.scopeColour = amberCol;
        mappings.push_back(std::move(item));
      } else if (shared.has_value()) {
        MappingItem item;
        item.type = MappingItem::Mixer;
        item.tagText = sp.tag;
        item.tagColour = sp.col;
        const juce::String gStr =
            (shared->gesture == Fanfare::StageGesture::note ? "Note " : "CC ") +
            juce::String(shared->cc);
        item.summaryText = gStr + "  (" + shared->role +
                           (shared->channel > 0
                                ? (" / Ch " + juce::String(shared->channel))
                                : " / Omni") +
                           ")";
        item.scopeText = TR_ID("cc-stage:badge-every", "Every song");
        item.scopeColour = fohCol;
        mappings.push_back(std::move(item));
      }
    }

    // 2. Instrument A/B Swap
    if (slot.getSwapCC() >= 0 && slot.getSwapA() >= 0 && slot.getSwapB() >= 0) {
      MappingItem item;
      item.type = MappingItem::Swap;
      item.cc = slot.getSwapCC();
      item.tagText = "SWAP";
      item.tagColour = iemCol;
      item.summaryText = Fanfare::ControllerProfile::get().describeCC(item.cc) +
                         "  " + slot.getPluginName(slot.getSwapA()) + " <-> " +
                         slot.getPluginName(slot.getSwapB());
      item.scopeText = TR_ID("cc-stage:badge-song", "This song");
      item.scopeColour = amberCol;
      mappings.push_back(std::move(item));
    }

    // 3. Plugin Parameter mappings
    auto map = slot.getCCMappings();
    for (const auto &pair : map) {
      MappingItem item;
      item.type = MappingItem::Parameter;
      item.cc = pair.first;
      item.mapping = pair.second;
      item.tagText = "PLUGIN";
      item.tagColour = t.accent;
      juce::String pluginName = slot.getPluginName(item.mapping.chainIndex);
      auto params = slot.getParameterNames(item.mapping.chainIndex);
      juce::String paramName =
          (item.mapping.parameterIndex >= 0 &&
           item.mapping.parameterIndex < params.size())
              ? params[item.mapping.parameterIndex]
              : "Unknown";
      item.summaryText = Fanfare::ControllerProfile::get().describeCC(item.cc) +
                         "  " + pluginName + " : " + paramName + "  [" +
                         juce::String(item.mapping.minValue, 2) + "-" +
                         juce::String(item.mapping.maxValue, 2) + "]" +
                         (item.mapping.invert ? " [INV]" : "") +
                         (item.mapping.toggle ? " [TOG]" : "");
      item.scopeText = TR_ID("cc-stage:badge-song", "This song");
      item.scopeColour = amberCol;
      mappings.push_back(std::move(item));
    }

    // 4. Passthrough mappings
    auto ptMap = slot.getCCPassthroughMap();
    for (const auto &pair : ptMap) {
      MappingItem item;
      item.type = MappingItem::Passthrough;
      item.cc = pair.first;
      item.outgoingCC = pair.second;
      item.tagText = "PASS";
      item.tagColour = fohCol;
      item.summaryText = Fanfare::ControllerProfile::get().describeCC(item.cc) +
                         "  ->  CC" +
                         juce::String(item.outgoingCC).paddedLeft('0', 3);
      item.scopeText = TR_ID("cc-stage:badge-song", "This song");
      item.scopeColour = amberCol;
      mappings.push_back(std::move(item));
    }

    const juce::String stripLbl =
        context.stripIndex >= 0
            ? Fanfare::mixerStripPositionLabel(context.stripIndex)
            : slot.getName();
    listHeaderLabel.setText(
        TR_ID("cc-stage:all-assignments-on",
              "ALL ASSIGNMENTS ON {strip} ({count})")
            .replace("{strip}", stripLbl.toUpperCase())
            .replace("{count}", juce::String((int)mappings.size())),
        juce::dontSendNotification);
  }

  void refreshAfterCapture(int boundCC) {
    markSongDirty();
    updateMappingList();
    mappingList.updateContent();
    updateTabTitles();
    swapCCEditor.setText(formatOptionalCC(slot.getSwapCC()),
                         juce::dontSendNotification);
    if (mixerModule)
      mixerModule->refresh();

    juce::String msg = "Learned CC" + juce::String(boundCC) + ".";
    bool hasParam = slot.getCCMappings().count(boundCC) > 0;
    if (boundCC == slot.getFohCC() && boundCC >= 0)
      msg += "  WARNING: also controls FOH fader.";
    else if (boundCC == slot.getIemCC() && boundCC >= 0)
      msg += "  WARNING: also controls IEM fader.";
    else if (hasParam)
      msg += "  Bound to parameter.";
    statusLabel.setText(msg, juce::dontSendNotification);
  }

  void paint(juce::Graphics &g) override {
    const bool inCallOut =
        (findParentComponentOfClass<juce::CallOutBox>() != nullptr);
    const juce::Image kHeaderBanner = juce::ImageCache::getFromMemory(
        FanfareThumbsData::header_cc_manager_jpg,
        FanfareThumbsData::header_cc_manager_jpgSize);
    Fanfare::ModalFrame::paintOverlayScrimAndPanel(
        g, getLocalBounds(), getLocalBounds(),
        TR("CC ASSIGNMENT MANAGER") + " // " + slot.getName().toUpperCase(), 38,
        !inCallOut, kHeaderBanner);

    if (!tabContentBounds.isEmpty()) {
      const auto &t = ThemeManager::getInstance().active();
      g.setColour(t.panelAlt.withAlpha(0.45f));
      g.fillRoundedRectangle(tabContentBounds.toFloat(), 6.0f);
      g.setColour(t.border.withAlpha(0.65f));
      g.drawRoundedRectangle(tabContentBounds.toFloat(), 6.0f, 1.0f);
    }
  }

  void resized() override {
    auto r = getLocalBounds().reduced(10);
    closeBtn.setBounds(getWidth() - 74, 7, 62, 24);
    helpBtn.setBounds(getWidth() - 144, 7, 62, 24);
    r.removeFromTop(34);

    // Context bar: MIDI Ch override left, Active Stage Setup right
    {
      auto topRow = r.removeFromTop(24);
      chLabel.setJustificationType(juce::Justification::centredLeft);
      chLabel.setBounds(topRow.removeFromLeft(54));
      chSelector.setBounds(topRow.removeFromLeft(155));
      setupBadgeLabel.setBounds(topRow);
    }

    r.removeFromTop(6);

    // Tab strip
    {
      auto tabRow = r.removeFromTop(26);
      const int tabW = 148;
      tabMixerBtn.setBounds(tabRow.removeFromLeft(tabW).reduced(1, 0));
      tabRow.removeFromLeft(4);
      tabPluginBtn.setBounds(tabRow.removeFromLeft(tabW).reduced(1, 0));
      tabRow.removeFromLeft(4);
      tabPassBtn.setBounds(tabRow.removeFromLeft(166).reduced(1, 0));
    }

    r.removeFromTop(6);

    // Footer bar (status left, Save Song right)
    auto footer = r.removeFromBottom(26);
    if (saveSongBtn.isVisible()) {
      saveSongBtn.setBounds(footer.removeFromRight(96).reduced(0, 1));
      footer.removeFromRight(8);
    }
    statusLabel.setBounds(footer);
    r.removeFromBottom(6);

    // Tab content box: 200px for Mixer & Strip gives 126px tall cards (zero overlap)
    const int tabHeight = (activeTab == 0) ? 200 : (activeTab == 1 ? 148 : 96);
    tabContentBounds = r.removeFromTop(tabHeight);
    auto tabInner = tabContentBounds.reduced(8);

    const int rowH = 26;
    const int gap = 7;

    // Tab 0: Mixer & Strip
    if (mixerModule)
      mixerModule->setBounds(tabInner);

    // Tab 1: Plugin CCs
    {
      auto pArea = tabInner;
      // Row 1: Plugin + Param + Quick Learn
      auto row1 = pArea.removeFromTop(rowH);
      quickLearnBtn.setBounds(row1.removeFromRight(62).reduced(0, 1));
      row1.removeFromRight(6);
      const int plugW = juce::jmax(180, row1.getWidth() * 44 / 100);
      pluginSelector.setBounds(row1.removeFromLeft(plugW));
      row1.removeFromLeft(6);
      paramSelector.setBounds(row1);

      pArea.removeFromTop(gap);

      // Row 2: CC#, Last CC, Min, Max, TOG, INV, MAP, LEARN
      auto row2 = pArea.removeFromTop(rowH);
      learnBtn.setBounds(row2.removeFromRight(60).reduced(0, 1));
      row2.removeFromRight(4);
      mapBtn.setBounds(row2.removeFromRight(48).reduced(0, 1));
      row2.removeFromRight(4);
      invBtn.setBounds(row2.removeFromRight(36).reduced(0, 1));
      row2.removeFromRight(4);
      togBtn.setBounds(row2.removeFromRight(38).reduced(0, 1));
      row2.removeFromRight(6);

      ccLabel.setJustificationType(juce::Justification::centredRight);
      minLabel.setJustificationType(juce::Justification::centredRight);
      maxLabel.setJustificationType(juce::Justification::centredRight);

      ccLabel.setBounds(row2.removeFromLeft(30));
      row2.removeFromLeft(3);
      ccEditor.setBounds(row2.removeFromLeft(38));
      row2.removeFromLeft(4);
      lastCCBtn.setBounds(row2.removeFromLeft(64).reduced(0, 1));
      row2.removeFromLeft(6);
      minLabel.setBounds(row2.removeFromLeft(30));
      row2.removeFromLeft(3);
      minEditor.setBounds(row2.removeFromLeft(42));
      row2.removeFromLeft(6);
      maxLabel.setBounds(row2.removeFromLeft(32));
      row2.removeFromLeft(3);
      maxEditor.setBounds(row2.removeFromLeft(42));

      pArea.removeFromTop(gap);

      // Row 3: Keyboard template picker + Apply + Edit
      auto row3 = pArea.removeFromTop(rowH);
      keyboardRowLabel.setJustificationType(juce::Justification::centredLeft);
      keyboardRowLabel.setBounds(row3.removeFromLeft(64));
      editProfileBtn.setBounds(row3.removeFromRight(56).reduced(0, 1));
      row3.removeFromRight(4);
      ck88PresetBtn.setBounds(row3.removeFromRight(124).reduced(0, 1));
      row3.removeFromRight(6);
      const int makerW = juce::jmax(110, row3.getWidth() * 40 / 100);
      makerSelector.setBounds(row3.removeFromLeft(makerW));
      row3.removeFromLeft(5);
      keyboardSelector.setBounds(row3);

      pArea.removeFromTop(gap);

      // Row 4: Selected Plugin CC editor
      auto row4 = pArea.removeFromTop(rowH);
      selMinLabel.setJustificationType(juce::Justification::centredRight);
      selMaxLabel.setJustificationType(juce::Justification::centredRight);
      selMinLabel.setBounds(row4.removeFromLeft(54));
      row4.removeFromLeft(3);
      selMinEditor.setBounds(row4.removeFromLeft(46));
      row4.removeFromLeft(6);
      selMaxLabel.setBounds(row4.removeFromLeft(32));
      row4.removeFromLeft(3);
      selMaxEditor.setBounds(row4.removeFromLeft(46));
      row4.removeFromLeft(8);
      selLearnBtn.setBounds(row4.removeFromLeft(74).reduced(0, 1));
      row4.removeFromLeft(5);
      selInvBtn.setBounds(row4.removeFromLeft(38).reduced(0, 1));
      row4.removeFromLeft(5);
      selTogBtn.setBounds(row4.removeFromLeft(40).reduced(0, 1));
      delBtn.setBounds(row4.removeFromRight(68).reduced(0, 1));
    }

    // Tab 2: Passthrough & Swap
    {
      auto pArea = tabInner;
      // Row 1: Passthrough + Learn Ch
      auto row1 = pArea.removeFromTop(rowH);
      passFromLabel.setJustificationType(juce::Justification::centredRight);
      passToLabel.setJustificationType(juce::Justification::centred);
      learnChLabel.setJustificationType(juce::Justification::centredRight);

      requestTemplateBtn.setBounds(row1.removeFromRight(126).reduced(0, 1));
      row1.removeFromRight(8);
      learnChSelector.setBounds(row1.removeFromRight(72));
      row1.removeFromRight(4);
      learnChLabel.setBounds(row1.removeFromRight(58));
      row1.removeFromRight(10);

      passFromLabel.setBounds(row1.removeFromLeft(40));
      row1.removeFromLeft(4);
      passFromEditor.setBounds(row1.removeFromLeft(46));
      row1.removeFromLeft(4);
      passToLabel.setBounds(row1.removeFromLeft(16));
      row1.removeFromLeft(4);
      passToEditor.setBounds(row1.removeFromLeft(46));
      row1.removeFromLeft(6);
      passBtn.setBounds(row1.removeFromLeft(54).reduced(0, 1));

      pArea.removeFromTop(10);

      // Row 2: Instrument A/B Swap
      auto row2 = pArea.removeFromTop(rowH);
      swapLabel.setJustificationType(juce::Justification::centredRight);
      swapLabel.setBounds(row2.removeFromLeft(40));
      row2.removeFromLeft(4);
      swapLearnBtn.setBounds(row2.removeFromRight(32).reduced(0, 1));
      row2.removeFromRight(5);
      swapCCEditor.setBounds(row2.removeFromRight(46));
      row2.removeFromRight(6);
      auto combos = row2;
      swapBCombo.setBounds(combos.removeFromRight(combos.getWidth() / 2 - 3));
      combos.removeFromRight(6);
      swapACombo.setBounds(combos);
    }

    r.removeFromTop(8);

    // Pinned All Assignments list header + ListBox
    auto listHead = r.removeFromTop(22);
    listRemoveBtn.setBounds(listHead.removeFromRight(70).reduced(0, 1));
    listHead.removeFromRight(6);
    listHeaderLabel.setBounds(listHead);
    r.removeFromTop(4);
    mappingList.setBounds(r);
  }

private:
  void setActiveTab(int tabIdx) {
    const int nextTab = juce::jlimit(0, 2, tabIdx);
    if (nextTab != activeTab)
      disarmAllLearn();
    activeTab = nextTab;
    Fanfare::setButtonRole(tabMixerBtn, activeTab == 0
                                            ? Fanfare::ButtonRole::Primary
                                            : Fanfare::ButtonRole::Standard);
    Fanfare::setButtonRole(tabPluginBtn, activeTab == 1
                                             ? Fanfare::ButtonRole::Primary
                                             : Fanfare::ButtonRole::Standard);
    Fanfare::setButtonRole(tabPassBtn, activeTab == 2
                                           ? Fanfare::ButtonRole::Primary
                                           : Fanfare::ButtonRole::Standard);

    if (mixerModule)
      mixerModule->setVisible(activeTab == 0);

    const bool showPlugins = (activeTab == 1);
    for (juce::Component *c :
         std::initializer_list<juce::Component *>{
             &pluginSelector, &paramSelector, &quickLearnBtn, &ccLabel,
             &ccEditor, &lastCCBtn, &minLabel, &minEditor, &maxLabel,
             &maxEditor, &invBtn, &togBtn, &mapBtn, &learnBtn,
             &keyboardRowLabel, &makerSelector, &keyboardSelector,
             &ck88PresetBtn, &editProfileBtn, &selMinLabel, &selMinEditor,
             &selMaxLabel, &selMaxEditor, &selLearnBtn, &selInvBtn, &selTogBtn,
             &delBtn})
      c->setVisible(showPlugins);

    const bool showPass = (activeTab == 2);
    for (juce::Component *c :
         std::initializer_list<juce::Component *>{
             &passFromLabel, &passFromEditor, &passToLabel, &passToEditor,
             &passBtn, &learnChLabel, &learnChSelector, &swapLabel, &swapACombo,
             &swapBCombo, &swapCCEditor, &swapLearnBtn, &requestTemplateBtn})
      c->setVisible(showPass);

    resized();
    repaint();
  }

  void updateTabTitles() {
    const int pluginCount = (int)slot.getCCMappings().size();
    const juce::String pBase = TR_ID("cc-stage:tab-plugins", "Plugin CCs");
    tabPluginBtn.setButtonText(pluginCount > 0
                                   ? (pBase + " (" + juce::String(pluginCount) + ")")
                                   : pBase);
  }

  void updateSetupBadge() {
    const auto setup = Fanfare::StageSetupManager::getInstance().getActiveSetup();
    const juce::String song =
        context.songName.isNotEmpty() ? context.songName
                                      : TR_ID("label:5404d7a3", "Untitled song");
    setupBadgeLabel.setText(
        TR_ID("cc-stage:setup-badge", "Stage Setup: {setup}  |  Song: {song}")
            .replace("{setup}", setup.name)
            .replace("{song}", song),
        juce::dontSendNotification);
  }

  void markSongDirty() {
    songDirty = true;
    updateSaveButton();
  }

  void updateSaveButton() {
    const bool show = static_cast<bool>(context.onSaveSong);
    saveSongBtn.setVisible(show);
    saveSongBtn.setEnabled(songDirty);
    saveSongBtn.setButtonText(
        songDirty ? TR_ID("cc-stage:save-song-dirty", "Save Song *")
                  : TR_ID("cc-stage:save-song", "Save Song"));
    resized();
  }

  void changeListenerCallback(juce::ChangeBroadcaster *source) override {
    if (source == &Fanfare::ControllerProfile::get()) {
      syncKeyboardSelectorsFromProfile();
    } else if (source == &Fanfare::StageSetupManager::getInstance()) {
      updateSetupBadge();
    }
    updateMappingList();
    mappingList.updateContent();
    updateTabTitles();
  }

  void syncKeyboardSelectorsFromProfile() {
    const auto profName = Fanfare::ControllerProfile::get().getName().trim();
    ck88PresetBtn.setButtonText(
        profName.isNotEmpty() ? (TR("Apply") + " " + profName)
                              : TR("Apply keyboard"));
    const auto makers = Fanfare::ControllerTemplateLibrary::makers();
    const auto &all = Fanfare::ControllerTemplateLibrary::all();
    for (size_t mi = 0; mi < makers.size(); ++mi) {
      auto indices =
          Fanfare::ControllerTemplateLibrary::indicesForMaker(makers[mi]);
      for (size_t ki = 0; ki < indices.size(); ++ki) {
        if (all[indices[ki]].fullName().equalsIgnoreCase(profName)) {
          makerSelector.setSelectedId((int)(100 + mi),
                                      juce::dontSendNotification);
          populateKeyboardSelector(makers[mi], (int)ki);
          return;
        }
      }
    }
  }

  void populateKeyboardSelector(const juce::String &maker, int selectRow = -1) {
    keyboardSelector.clear(juce::dontSendNotification);
    filteredTemplateIndices =
        Fanfare::ControllerTemplateLibrary::indicesForMaker(maker);
    const auto &all = Fanfare::ControllerTemplateLibrary::all();
    for (size_t i = 0; i < filteredTemplateIndices.size(); ++i) {
      const auto &t = all[filteredTemplateIndices[i]];
      keyboardSelector.addItem(t.modelAndModeDisplay(), (int)(200 + i));
    }
    if (selectRow >= 0 && selectRow < (int)filteredTemplateIndices.size())
      keyboardSelector.setSelectedId(200 + selectRow,
                                     juce::dontSendNotification);
    else
      keyboardSelector.setTextWhenNothingSelected(TR("Select keyboard..."));
  }

  void refreshKeyboardSelectorForMaker() {
    const int id = makerSelector.getSelectedId();
    if (id < 100)
      return;
    const auto makers = Fanfare::ControllerTemplateLibrary::makers();
    const size_t mi = (size_t)(id - 100);
    if (mi >= makers.size())
      return;
    populateKeyboardSelector(makers[mi], -1);
  }

  void applySelectedKeyboardTemplate() {
    const int id = keyboardSelector.getSelectedId();
    if (id < 200)
      return;
    const size_t ki = (size_t)(id - 200);
    if (ki >= filteredTemplateIndices.size())
      return;
    const auto &t =
        Fanfare::ControllerTemplateLibrary::all()[filteredTemplateIndices[ki]];
    std::vector<Fanfare::ControllerControl> ctrls;
    ctrls.reserve(t.controls.size());
    for (const auto &c : t.controls)
      ctrls.push_back({c.name, c.cc});

    auto &prof = Fanfare::ControllerProfile::get();
    if (t.hasDrawbarRow) {
      const juce::String rowName =
          t.drawbarRowName.isNotEmpty() ? t.drawbarRowName : t.fullName();
      prof.setProfile(t.fullName(), ctrls, t.drawbars9, rowName);
    } else {
      prof.setProfile(t.fullName(), ctrls);
      prof.clearDrawbarRow();
    }
    prof.save();
    for (const auto &c : ctrls) {
      if (c.cc >= 0 && c.cc <= 127)
        slot.allowCC(c.cc);
    }
    markSongDirty();
    updateMappingList();
    mappingList.updateContent();
    statusLabel.setText(
        "Loaded " + t.fullName() + " (" + juce::String((int)ctrls.size()) +
            " controls allowed on this strip)" +
            (t.verified ? "." : " [unverified - press Edit... to verify]."),
        juce::dontSendNotification);
  }

  RackSlot &slot;
  Context context;
  int activeTab = 0;
  bool songDirty = false;
  std::uint64_t learnGeneration = 0;
  juce::Rectangle<int> tabContentBounds;

  std::unique_ptr<Fanfare::CCMixerStripModule> mixerModule;

  juce::TextButton tabMixerBtn, tabPluginBtn, tabPassBtn;
  juce::Label setupBadgeLabel, listHeaderLabel;
  juce::TextButton listRemoveBtn, saveSongBtn;

  juce::Label swapLabel, minLabel, maxLabel, selMinLabel, selMaxLabel, chLabel,
      ccLabel, statusLabel, passFromLabel, passToLabel, learnChLabel,
      keyboardRowLabel;
  juce::TextEditor swapCCEditor, minEditor, maxEditor, selMinEditor,
      selMaxEditor, ccEditor, passFromEditor, passToEditor;
  juce::ComboBox pluginSelector, paramSelector, chSelector, swapACombo,
      swapBCombo, learnChSelector, makerSelector, keyboardSelector;
  juce::TextButton swapLearnBtn, learnBtn, mapBtn, selLearnBtn, delBtn, passBtn,
      ck88PresetBtn, editProfileBtn, requestTemplateBtn, invBtn, togBtn,
      selInvBtn, selTogBtn, quickLearnBtn, lastCCBtn, helpBtn, closeBtn;
  juce::ListBox mappingList;

  struct MappingItem {
    enum Type { Mixer, Swap, Parameter, Passthrough };
    Type type = Parameter;
    int cc = -1;
    int outgoingCC = -1;
    RackSlot::CCMapping mapping;
    juce::String tagText;
    juce::Colour tagColour;
    juce::String summaryText;
    juce::String scopeText;
    juce::Colour scopeColour;
    bool dimmed = false;
  };
  std::vector<MappingItem> mappings;
  std::vector<size_t> filteredTemplateIndices;

  ParamChangeDetector paramDetector;

  struct QuickLearnState {
    bool active = false;
    bool hasCC = false;
    int cc = -1;
    bool hasParam = false;
    int chainIndex = -1;
    int paramIndex = -1;
    juce::String paramId;
    juce::String paramName;
    juce::int64 armedAtMs = 0;
    std::map<int, float> baseline;
    float bestDelta = 0.0f;
    int bestChain = -1;
    int bestParam = -1;
    bool commitPending = false;
  } quickLearn;

  JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CCMappingComponent)
};

class CCMappingDialogWindow final : public juce::DialogWindow {
public:
  CCMappingDialogWindow(CCMappingComponent *content, const juce::String &title)
      : juce::DialogWindow(title, ThemeManager::get(Theme::Role::panel), true,
                           true),
        ccContent(content) {
    setUsingNativeTitleBar(true);
    setContentOwned(content, true);
    setResizable(true, false);
    setResizeLimits(620, 440, 2000, 1600);
    centreWithSize(getWidth(), getHeight());
  }

  void syncToSongChange(const juce::String &newSongName, std::uint64_t newSongGen) {
    if (ccContent != nullptr)
      ccContent->syncToSongChange(newSongName, newSongGen);
  }

  void updateSongName(const juce::String &newSongName) {
    if (ccContent != nullptr)
      ccContent->updateSongName(newSongName);
  }

  int getStripIndex() const {
    return ccContent != nullptr ? ccContent->getStripIndex() : -1;
  }

  void closeButtonPressed() override {
    if (deleting)
      return;
    if (ccContent != nullptr && ccContent->hasUnsavedSongChanges() &&
        ccContent->canSaveSong()) {
      const std::uint64_t promptSongGen = ccContent->getSongGeneration();
      juce::Component::SafePointer<CCMappingDialogWindow> safeThis(this);
      juce::AlertWindow::showAsync(
          juce::MessageBoxOptions()
              .withIconType(juce::MessageBoxIconType::QuestionIcon)
              .withTitle(TR_ID("cc-stage:unsaved-title", "Save song changes?"))
              .withMessage(TR_ID(
                  "cc-stage:unsaved-body",
                  "You made song-only CC changes in this dialog. Save them to the current song before closing? Closing without saving keeps them active in memory until you save or switch songs."))
              .withButton(TR_ID("cc-stage:save-and-close", "Save & Close"))
              .withButton(TR_ID("cc-stage:close-no-save", "Close (keep unsaved)"))
              .withButton(TR_ID("stage-transfer:cancel", "Cancel"))
              .withAssociatedComponent(this),
          [safeThis, promptSongGen](int result) {
            if (safeThis == nullptr || result == 0)
              return;
            if (result == 1 && safeThis->ccContent != nullptr) {
              if (safeThis->ccContent->getSongGeneration() != promptSongGen)
                return;
              safeThis->ccContent->saveSongNow([safeThis](bool saved) {
                if (safeThis != nullptr && saved)
                  safeThis->finishClose();
              });
              return;
            }
            safeThis->finishClose();
          });
      return;
    }
    finishClose();
  }

  bool escapeKeyPressed() override {
    closeButtonPressed();
    return true;
  }

private:
  void finishClose() {
    if (deleting)
      return;
    deleting = true;
    juce::MessageManager::callAsync([this] { delete this; });
  }

  CCMappingComponent *ccContent = nullptr;
  bool deleting = false;
};

inline CCMappingDialogWindow *showCCMappingWindow(
    juce::Component * /*parent*/, RackSlot &slot, int autoArmLearn = 0,
    const juce::String &stripName = {}, CCMappingComponent::Context ctx = {}) {
  auto *cc = new CCMappingComponent(slot, autoArmLearn, std::move(ctx));
  cc->setSize(700, 510);
  auto *d = new CCMappingDialogWindow(
      cc, stripName.isNotEmpty() ? (TR("CC Assignment") + " - " + stripName)
                                 : juce::String("CC Assignment"));
  d->setVisible(true);
  d->toFront(true);
  juce::Component::SafePointer<CCMappingDialogWindow> safeD(d);
  juce::Timer::callAfterDelay(60, [safeD]() {
    if (safeD != nullptr) {
      safeD->toFront(true);
      safeD->grabKeyboardFocus();
    }
  });
  return d;
}
