#pragma once

#include "BoutiqueLookAndFeel.h"
#include "ButtonRoles.h"
#include "FanfareConstants.h"
#include "I18n.h"
#include "MidiLearnBus.h"
#include "MixerStripLabels.h"
#include "StageSetupManager.h"
#include "ThemeManager.h"
#include <cstdint>
#include <vector>

namespace Fanfare {

// Rig-wide overview and quick-learn editor for Stage Setup MIDI mappings
// (all mixer strips, Click, and Backing Track), plus song-level overrides.
class StageMidiControlsEditor final : public juce::Component,
                                      public juce::ListBoxModel,
                                      private juce::ChangeListener {
public:
  struct Callbacks {
    std::function<int()> stripLimit;
    std::function<juce::String(int)> stripLabel;
    std::function<int(StageControl, int)> legacy;
    std::function<void(StageControl, int strip, int expectedCC)> clearLegacy;
    std::function<void()> showMonitor;
    std::function<juce::String()> songName;
    std::function<std::uint64_t()> songSessionGen;
    std::function<void(std::function<void(bool)> onComplete)> onSaveSong;
  };

  explicit StageMidiControlsEditor(Callbacks c) : callbacks(std::move(c)) {
    context.setFont(BoutiqueLookAndFeel::uiFont(12.5f, true));
    context.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::text));
    addAndMakeVisible(context);

    hint.setFont(BoutiqueLookAndFeel::uiFont(11.0f));
    hint.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::textDim));
    hint.setText(TR_ID("stage-midi:shared-position",
                       "Shared mappings follow the strip number across songs using this setup."),
                 juce::dontSendNotification);
    addAndMakeVisible(hint);

    for (const auto &item : stageActions)
      action.addItem(juce::String(item.group) + " / " + item.label,
                     static_cast<int>(item.action) + 1);
    action.setSelectedId(1, juce::dontSendNotification);

    scope.addItem(TR_ID("cc-stage:every-song", "Every song"), 1);
    scope.addItem(TR_ID("cc-stage:just-this-song", "Just this song"), 2);
    scope.setSelectedId(1, juce::dontSendNotification);

    source.setTextWhenNothingSelected(
        TR_ID("stage-midi:choose-source", "Choose a controller role"));

    const auto labelField = [](juce::Label &label, juce::ComboBox &field,
                               const juce::String &text) {
      label.setText(text, juce::dontSendNotification);
      label.setFont(BoutiqueLookAndFeel::uiFont(11.0f, true));
      label.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::engrave));
      field.setTitle(text);
    };
    labelField(actionLabel, action, TR_ID("stage-midi:command", "Action"));
    labelField(targetLabel, target, TR_ID("stage-midi:mixer-strip", "Strip"));
    labelField(scopeLabel, scope, TR_ID("stage-midi:scope", "Save to"));
    labelField(sourceLabel, source, TR_ID("stage-midi:source", "Controller"));

    action.onChange = [this] {
      cancelLearn();
      rebuildTargets();
      refresh();
    };
    target.onChange = scope.onChange = source.onChange = [this] {
      cancelLearn();
      refresh();
    };

    follow.setButtonText(TR_ID("stage-midi:click-follow", "Click follows CC value"));
    follow.onClick = [this] { cancelLearn(); };

    learn.setButtonText(TR_ID("cc-stage:learn", "Learn"));
    setButtonRole(learn, ButtonRole::Primary);
    learn.setTooltip(TR_ID("stage-midi:learn-tip",
                           "Click, then move a fader or button on your selected controller."));
    learn.onClick = [this] { arm(); };

    tableHeader.setText(TR_ID("stage-midi:table-header", "ACTIVE MAPPINGS"),
                        juce::dontSendNotification);
    tableHeader.setFont(BoutiqueLookAndFeel::uiFont(11.0f, true));
    tableHeader.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::engrave));

    list.setModel(this);
    list.setRowHeight(28);
    list.setColour(juce::ListBox::backgroundColourId, ThemeManager::get(Theme::Role::sunken));
    list.setColour(juce::ListBox::outlineColourId, ThemeManager::get(Theme::Role::border));
    list.setOutlineThickness(1);

    inherit.setButtonText(TR_ID("stage-midi:use-stage", "Use Stage Setup"));
    inherit.onClick = [this] { editSong(false); };

    disable.setButtonText(TR_ID("stage-midi:mute-in-song", "Mute in song"));
    disable.onClick = [this] { editSong(true); };

    remove.setButtonText(TR_ID("stage-midi:remove-shared", "Remove shared"));
    setButtonRole(remove, ButtonRole::Danger);
    remove.onClick = [this] { removeShared(); };

    saveSongBtn.setButtonText(TR_ID("cc-stage:save-song", "Save Song"));
    setButtonRole(saveSongBtn, ButtonRole::Primary);
    saveSongBtn.onClick = [this] { saveSongNow(); };

    monitor.setButtonText(TR_ID("stage-midi:monitor", "MIDI Monitor"));
    monitor.onClick = [this] {
      if (callbacks.showMonitor)
        callbacks.showMonitor();
      if (auto *window = findParentComponentOfClass<juce::DialogWindow>())
        window->exitModalState(0);
    };

    status.setJustificationType(juce::Justification::centredLeft);
    status.setFont(BoutiqueLookAndFeel::uiFont(11.5f));
    status.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::warn));

    for (auto *child : std::initializer_list<juce::Component *>{
             &actionLabel, &targetLabel, &scopeLabel, &sourceLabel, &action,
             &target, &scope, &source, &follow, &learn, &tableHeader, &list,
             &inherit, &disable, &remove, &saveSongBtn, &monitor, &status})
      addAndMakeVisible(*child);

    trackedSongGeneration = currentSongSessionGen();
    StageSetupManager::getInstance().addChangeListener(this);
    rebuildTargets();
    updateSaveButton();
    refresh();
    setSize(740, 470);
  }

  ~StageMidiControlsEditor() override {
    cancelLearn();
    StageSetupManager::getInstance().removeChangeListener(this);
  }

  bool hasUnsavedSongChanges() const { return songDirty; }
  bool canSaveSong() const { return static_cast<bool>(callbacks.onSaveSong); }
  std::uint64_t getSongGeneration() const { return trackedSongGeneration; }

  void syncToSongChange(const juce::String &newSongName, std::uint64_t newSongGen) {
    trackedSongGeneration = newSongGen;
    cancelLearn();
    songDirty = false;
    updateSaveButton();
    const juce::String display =
        newSongName.isNotEmpty() ? newSongName : TR_ID("label:5404d7a3", "Untitled song");
    status.setText(
        TR_ID("cc-stage:song-switched", "Switched to song: {song}").replace("{song}", display),
        juce::dontSendNotification);
    rebuildTargets();
    refresh();
  }

  void updateSongName() {
    refresh();
  }

  void saveSongNow(std::function<void(bool)> onDone = {}) {
    if (!callbacks.onSaveSong) {
      if (onDone)
        onDone(false);
      return;
    }
    juce::Component::SafePointer<StageMidiControlsEditor> safe(this);
    const std::uint64_t expectedGen = trackedSongGeneration;
    callbacks.onSaveSong([safe, expectedGen, onDone = std::move(onDone)](bool saved) {
      const bool validForSong =
          (safe != nullptr && safe->trackedSongGeneration == expectedGen &&
           safe->currentSongSessionGen() == expectedGen);
      if (validForSong) {
        if (saved) {
          safe->songDirty = false;
          safe->updateSaveButton();
          safe->status.setText(TR_ID("cc-stage:song-saved", "Song changes saved."),
                               juce::dontSendNotification);
        } else {
          safe->status.setText(TR_ID("cc-stage:song-not-saved", "Song was not saved."),
                               juce::dontSendNotification);
        }
      }
      if (onDone)
        onDone(validForSong && saved);
    });
  }

  void paint(juce::Graphics &g) override {
    const auto &t = ThemeManager::getInstance().active();
    g.fillAll(t.panel);
    if (!addCardBounds.isEmpty()) {
      g.setColour(t.panelAlt);
      g.fillRoundedRectangle(addCardBounds.toFloat(), 6.0f);
      g.setColour(t.border);
      g.drawRoundedRectangle(addCardBounds.toFloat(), 6.0f, 1.0f);
    }
  }

  void resized() override {
    auto area = getLocalBounds().reduced(12);
    context.setBounds(area.removeFromTop(20));
    hint.setBounds(area.removeFromTop(18));
    area.removeFromTop(6);

    // Compact Add/Learn bar
    const int addH = follow.isVisible() ? 86 : 60;
    addCardBounds = area.removeFromTop(addH);
    auto inner = addCardBounds.reduced(8, 6);
    auto row = inner.removeFromTop(46);

    const auto placeField = [](juce::Label &l, juce::ComboBox &c, juce::Rectangle<int> b) {
      l.setBounds(b.removeFromTop(16));
      c.setBounds(b.removeFromTop(26));
    };

    const int learnW = 92;
    auto learnCol = row.removeFromRight(learnW);
    learnCol.removeFromTop(16);
    learn.setBounds(learnCol.removeFromTop(26).reduced(2, 0));
    row.removeFromRight(4);

    const int w = row.getWidth();
    placeField(actionLabel, action, row.removeFromLeft(w * 28 / 100).reduced(2, 0));
    placeField(targetLabel, target, row.removeFromLeft(w * 24 / 100).reduced(2, 0));
    placeField(sourceLabel, source, row.removeFromLeft(w * 26 / 100).reduced(2, 0));
    placeField(scopeLabel, scope, row.reduced(2, 0));

    if (follow.isVisible()) {
      inner.removeFromTop(4);
      follow.setBounds(inner.removeFromTop(22));
    }

    area.removeFromTop(8);
    status.setBounds(area.removeFromBottom(22));
    area.removeFromBottom(4);

    auto buttons = area.removeFromBottom(28);
    monitor.setBounds(buttons.removeFromRight(104).reduced(2, 0));
    buttons.removeFromRight(4);
    if (saveSongBtn.isVisible()) {
      saveSongBtn.setBounds(buttons.removeFromRight(96).reduced(2, 0));
      buttons.removeFromRight(6);
    }
    const int bw = juce::jmin(132, buttons.getWidth() / 3);
    inherit.setBounds(buttons.removeFromLeft(bw).reduced(2, 0));
    disable.setBounds(buttons.removeFromLeft(bw).reduced(2, 0));
    remove.setBounds(buttons.removeFromLeft(bw).reduced(2, 0));

    area.removeFromBottom(6);
    tableHeader.setBounds(area.removeFromTop(18));
    area.removeFromTop(3);
    list.setBounds(area);
  }

  // ---- ListBoxModel ----
  int getNumRows() override { return rows.empty() ? 1 : (int)rows.size(); }

  void paintListBoxItem(int rowNumber, juce::Graphics &g, int width, int height,
                        bool rowIsSelected) override {
    const auto &t = ThemeManager::getInstance().active();
    if (rows.empty()) {
      g.fillAll(t.sunken);
      g.setColour(t.textDim);
      g.setFont(BoutiqueLookAndFeel::uiFont(12.0f));
      g.drawText(TR_ID("stage-midi:empty-list",
                       "No Stage Setup MIDI mappings yet. Pick an action above and click Learn."),
                 10, 0, width - 20, height, juce::Justification::centredLeft, true);
      return;
    }
    if (rowNumber < 0 || rowNumber >= (int)rows.size())
      return;

    const auto &item = rows[rowNumber];
    g.setColour(rowIsSelected ? t.accent.withAlpha(0.18f)
                              : ((rowNumber % 2 == 0) ? t.sunken : t.panelAlt));
    g.fillRect(0, 0, width, height - 1);

    juce::Rectangle<int> r(8, 3, width - 16, height - 6);

    // Scope badge on right
    auto scopeRect = r.removeFromRight(98);
    g.setColour(item.scopeColour.withAlpha(0.16f));
    g.fillRoundedRectangle(scopeRect.toFloat(), 4.0f);
    g.setColour(item.scopeColour);
    g.setFont(BoutiqueLookAndFeel::uiFont(10.0f, true));
    g.drawText(item.scopeLabel, scopeRect, juce::Justification::centred, true);
    r.removeFromRight(8);

    // Target on left
    auto targetRect = r.removeFromLeft(juce::jmin(240, r.getWidth() * 46 / 100));
    g.setColour(item.dimmed ? t.textDim : t.text);
    g.setFont(BoutiqueLookAndFeel::uiFont(12.0f, true));
    g.drawText(item.targetText, targetRect, juce::Justification::centredLeft, true);
    r.removeFromLeft(8);

    // Binding summary in middle
    g.setColour(item.dimmed ? t.textDim : t.text);
    g.setFont(BoutiqueLookAndFeel::monoFont(11.5f));
    g.drawText(item.bindingText, r, juce::Justification::centredLeft, true);
  }

  void selectedRowsChanged(int lastRowSelected) override {
    if (syncingSelection || rows.empty() || lastRowSelected < 0 ||
        lastRowSelected >= (int)rows.size())
      return;
    cancelLearn();
    const auto &item = rows[lastRowSelected];
    syncingSelection = true;
    action.setSelectedId(static_cast<int>(item.binding.action) + 1,
                         juce::dontSendNotification);
    rebuildTargets();
    if (stageAction(item.binding.action).needsStrip && item.binding.strip >= 0)
      target.setSelectedId(item.binding.strip + 1, juce::dontSendNotification);
    scope.setSelectedId(item.isSongOverride ? 2 : 1, juce::dontSendNotification);
    if (item.binding.role.isNotEmpty()) {
      for (size_t i = 0; i < roleNames.size(); ++i) {
        if (roleNames[i].equalsIgnoreCase(item.binding.role)) {
          source.setSelectedId((int)(i + 1), juce::dontSendNotification);
          break;
        }
      }
    }
    follow.setVisible(stageAction(item.binding.action).allowsFollow);
    follow.setToggleState(item.binding.follow, juce::dontSendNotification);
    syncingSelection = false;
    updateSelectionButtons();
    resized();
    repaint();
  }

private:
  struct RowItem {
    StageControlBinding binding;
    bool isSongOverride = false;
    bool dimmed = false;
    juce::String targetText;
    juce::String bindingText;
    juce::String scopeLabel;
    juce::Colour scopeColour;
  };

  StageControl command() const {
    return static_cast<StageControl>(juce::jmax(0, action.getSelectedId() - 1));
  }

  int strip() const {
    return stageAction(command()).needsStrip ? target.getSelectedId() - 1 : -1;
  }

  juce::String selectedRoleName() const {
    const int idx = source.getSelectedId() - 1;
    if (idx >= 0 && idx < (int)roleNames.size())
      return roleNames[(size_t)idx];
    return {};
  }

  void updateSaveButton() {
    saveSongBtn.setVisible(static_cast<bool>(callbacks.onSaveSong));
    saveSongBtn.setEnabled(songDirty);
    saveSongBtn.setButtonText(
        songDirty ? TR_ID("cc-stage:save-song-dirty", "Save Song *")
                  : TR_ID("cc-stage:save-song", "Save Song"));
    resized();
  }

  void rebuildTargets() {
    const auto previous = target.getSelectedId();
    target.clear(juce::dontSendNotification);
    const bool needsStrip = stageAction(command()).needsStrip;
    const auto label = needsStrip ? TR_ID("stage-midi:mixer-strip", "Strip")
                                  : TR_ID("stage-midi:target", "Target");
    targetLabel.setText(label, juce::dontSendNotification);
    target.setTitle(label);
    if (!needsStrip) {
      target.setTextWhenNothingSelected(TR_ID("stage-midi:current-song", "Current song"));
      target.setEnabled(false);
      return;
    }
    const auto activeLimit = callbacks.stripLimit ? callbacks.stripLimit() : FanfareConstants::kNumSlots;
    for (int i = 1; i < FanfareConstants::kNumSlots; ++i) {
      juce::String lbl = callbacks.stripLabel ? callbacks.stripLabel(i) : mixerStripPositionLabel(i);
      if (i >= activeLimit)
        lbl += " (" + TR_ID("stage-midi:strip-unused", "unused") + ")";
      target.addItem(lbl, i + 1);
    }
    if (command() != StageControl::backingPlayPause)
      target.addItem(callbacks.stripLabel ? callbacks.stripLabel(0) : mixerStripPositionLabel(0), 1);
    const bool hasTargets = target.getNumItems() > 0;
    target.setEnabled(hasTargets);
    target.setTextWhenNothingSelected(
        hasTargets ? TR_ID("stage-midi:choose-strip", "Choose a strip")
                   : TR_ID("stage-midi:no-strips", "No strips available"));
    if (target.indexOfItemId(previous) >= 0)
      target.setSelectedId(previous, juce::dontSendNotification);
    else if (hasTargets)
      target.setSelectedItemIndex(0, juce::dontSendNotification);
  }

  static juce::String describes(const StageControlBinding &binding) {
    if (binding.disabled)
      return TR_ID("cc-stage:muted-sub", "Disabled in this song");
    return (binding.gesture == StageGesture::note ? "Note " : "CC ") +
           juce::String(binding.cc) + "  (" + binding.role +
           (binding.channel ? " / Ch " + juce::String(binding.channel) : " / Omni") +
           (binding.follow ? " / Follow" : "") + ")";
  }

  void refresh() {
    auto &manager = StageSetupManager::getInstance();
    const auto setup = manager.getActiveSetup();
    const juce::String chosenRole = selectedRoleName();
    source.clear(juce::dontSendNotification);
    roleNames.clear();
    int id = 1;
    int firstAvailable = 0;
    for (const auto &role : setup.bindings) {
      if (role.physicalDeviceName.isEmpty())
        continue;
      roleNames.push_back(role.aliasName);
      const int matches = manager.countEnabledSourceMatches(role.physicalDeviceName);
      const bool available = (matches == 1);
      juce::String itemText = role.aliasName + " / " + role.physicalDeviceName;
      if (matches > 1)
        itemText += " [" + TR_ID("stage-midi:status-ambiguous", "AMBIGUOUS") + "]";
      else if (matches == 0)
        itemText += " [" + TR_ID("stage-midi:status-offline", "offline") + "]";
      source.addItem(itemText, id);
      source.setItemEnabled(id, available);
      if (available && firstAvailable == 0)
        firstAvailable = id;
      if (available && role.aliasName.equalsIgnoreCase(chosenRole))
        source.setSelectedId(id, juce::dontSendNotification);
      ++id;
    }
    if (source.getSelectedId() == 0 && firstAvailable > 0)
      source.setSelectedId(firstAvailable, juce::dontSendNotification);

    const auto song = callbacks.songName ? callbacks.songName() : juce::String();
    const juce::String displaySong =
        song.isEmpty() ? TR_ID("label:5404d7a3", "Untitled song") : song;
    context.setText(TR_ID("stage-midi:active-setup", "Active setup") + ": " + setup.name +
                        "   |   " + TR_ID("stage-midi:song-label", "Song") + ": " +
                        displaySong,
                    juce::dontSendNotification);

    follow.setVisible(stageAction(command()).allowsFollow);
    rebuildRows();
    updateSelectionButtons();
    resized();
    repaint();
  }

  void rebuildRows() {
    rows.clear();
    auto &manager = StageSetupManager::getInstance();
    const auto setup = manager.getActiveSetup();
    const auto overrides = manager.getSongControlOverrides();
    const juce::Colour greenCol(0xff4cc38a);
    const juce::Colour amberCol(0xffe29542);
    const auto &t = ThemeManager::getInstance().active();

    auto makeTargetText = [this](StageControl act, int st) {
      juce::String s(stageAction(act).label);
      if (st >= 0) {
        const juce::String stripStr = callbacks.stripLabel ? callbacks.stripLabel(st)
                                                           : mixerStripPositionLabel(st);
        s += " / " + stripStr;
      }
      return s;
    };

    auto appendStatusSuffix = [&](RowItem &r, const StageControlBinding &b, bool isSong) {
      if (b.disabled)
        return;
      const auto devices = manager.resolveDeviceName(StageSetupManager::toAliasToken(b.role));
      if (devices.size() != 1) {
        r.bindingText += "  [" + TR_ID("stage-midi:status-offline", "offline") + "]";
        r.dimmed = true;
      } else {
        const int matches = manager.countEnabledSourceMatches(devices[0]);
        if (matches == 0) {
          r.bindingText += "  [" + TR_ID("stage-midi:status-offline", "offline") + "]";
          r.dimmed = true;
        } else if (matches > 1) {
          r.bindingText += "  [" + TR_ID("stage-midi:status-ambiguous", "AMBIGUOUS") + "]";
          r.dimmed = true;
        }
      }
      if (!r.dimmed && manager.hasControlCollision(b.action, b.strip, isSong)) {
        r.bindingText += "  [" + TR_ID("stage-midi:badge-conflict", "Conflict") + "]";
        r.scopeLabel = TR_ID("stage-midi:badge-conflict", "Conflict");
        r.scopeColour = t.warn;
      }
    };

    for (const auto &binding : setup.controls) {
      const bool shadowed = std::any_of(overrides.begin(), overrides.end(),
          [&](const auto &ov) { return ov.targets(binding); });
      RowItem r;
      r.binding = binding;
      r.isSongOverride = false;
      r.targetText = makeTargetText(binding.action, binding.strip);
      r.bindingText = describes(binding);
      if (shadowed) {
        r.dimmed = true;
        r.scopeLabel = TR_ID("stage-midi:badge-overridden", "Overridden");
        r.scopeColour = t.textDim;
      } else {
        r.scopeLabel = TR_ID("cc-stage:badge-every", "Every song");
        r.scopeColour = greenCol;
        appendStatusSuffix(r, binding, false);
      }
      rows.push_back(std::move(r));
    }

    for (const auto &binding : overrides) {
      RowItem r;
      r.binding = binding;
      r.isSongOverride = true;
      r.dimmed = binding.disabled;
      r.targetText = makeTargetText(binding.action, binding.strip);
      r.bindingText = describes(binding);
      r.scopeLabel = binding.disabled ? TR_ID("cc-stage:badge-muted", "Muted")
                                      : TR_ID("cc-stage:badge-song", "This song");
      r.scopeColour = binding.disabled ? t.textDim : amberCol;
      appendStatusSuffix(r, binding, true);
      rows.push_back(std::move(r));
    }

    tableHeader.setText(TR_ID("stage-midi:table-header-count", "ACTIVE MAPPINGS ({count})")
                            .replace("{count}", juce::String((int)rows.size())),
                        juce::dontSendNotification);
    list.updateContent();
  }

  void updateSelectionButtons() {
    auto &manager = StageSetupManager::getInstance();
    const auto overrides = manager.getSongControlOverrides();
    const auto shared = manager.getControl(command(), strip());
    const auto local = std::find_if(overrides.begin(), overrides.end(),
                                    [this](const auto &binding) {
                                      return binding.action == command() &&
                                             binding.strip == strip();
                                    });
    const int legacy = callbacks.legacy ? callbacks.legacy(command(), strip()) : -1;
    const bool targetExists = !stageAction(command()).needsStrip || target.getSelectedId() > 0;

    learn.setEnabled(targetExists && source.getSelectedId() > 0);
    remove.setEnabled(shared.has_value());
    inherit.setEnabled(local != overrides.end() || legacy >= 0);
    inherit.setButtonText(shared ? TR_ID("stage-midi:use-stage", "Use Stage Setup")
                                 : TR_ID("stage-midi:clear-song", "Clear song mapping"));
    disable.setEnabled(targetExists && (local == overrides.end() || !local->disabled));
  }

  void cancelLearn() {
    ++learnGeneration;
    MidiLearnBus::getInstance().disarmIfOwner(this);
    learn.setButtonText(TR_ID("cc-stage:learn", "Learn"));
    setButtonRole(learn, ButtonRole::Primary);
  }

  void arm() {
    auto &bus = MidiLearnBus::getInstance();
    if (bus.isArmedForOwner(this)) {
      cancelLearn();
      status.setText(TR_ID("cc-stage:learn-cancelled", "Learn cancelled."),
                     juce::dontSendNotification);
      return;
    }
    auto &manager = StageSetupManager::getInstance();
    const juce::String role = selectedRoleName();
    if (role.isEmpty())
      return;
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
    auto finish = [safe, binding, setupId, songGeneration, song, generation,
                   device = devices[0]](int number, int channel,
                                        StageGesture gesture) mutable {
      if (safe == nullptr || safe->learnGeneration != generation)
        return;
      safe->cancelLearn();
      auto &m = StageSetupManager::getInstance();
      const auto sources = m.resolveDeviceName(StageSetupManager::toAliasToken(binding.role));
      if (m.getActiveSetupId() != setupId ||
          (song && m.getSongControlGeneration() != songGeneration) ||
          !sources.contains(device) || !m.isControlSourceAvailable(device)) {
        safe->status.setText(
            TR_ID("cc-stage:changed-relearn",
                  "The setup, song, or controller changed. Try Learn again."),
            juce::dontSendNotification);
        return;
      }
      binding.cc = number;
      binding.channel = channel;
      binding.gesture = gesture;
      const bool ok = song ? m.setSongControl(setupId, binding) : m.setControl(setupId, binding);
      if (ok && song) {
        const int liveLegacy = safe->callbacks.legacy ? safe->callbacks.legacy(binding.action, binding.strip) : -1;
        if (liveLegacy >= 0 && safe->callbacks.clearLegacy)
          safe->callbacks.clearLegacy(binding.action, binding.strip, liveLegacy);
        safe->songDirty = true;
        safe->updateSaveButton();
      }
      if (ok) {
        safe->status.setText(
            song ? TR_ID("cc-stage:saved-song",
                         "Assigned for this song only. Save the song to keep it.")
                 : TR_ID("cc-stage:saved-setup",
                         "Saved to Stage Setup (applies to every song)."),
            juce::dontSendNotification);
      } else {
        safe->status.setText(
            (!song && m.didLastSaveFail())
                ? TR_ID("cc-stage:write-failed",
                        "Could not write Stage Setup file to disk. Check folder permissions.")
                : TR_ID("cc-stage:conflict",
                        "That gesture conflicts with another active mapping."),
            juce::dontSendNotification);
      }
      safe->refresh();
    };

    MidiLearnBus::Target input;
    input.label = "Stage Setup / " + juce::String(stageAction(command()).label);
    input.stageSource = devices[0];
    const bool continuous = stageAction(command()).continuous;
    input.minimumValue = continuous ? 0 : 64;
    if (!continuous && !binding.follow)
      input.onBindNote = [finish](int note, int channel) mutable {
        finish(note, channel, StageGesture::note);
      };
    bus.arm(std::move(input), this, [finish](int cc, int channel) mutable {
      finish(cc, channel, StageGesture::cc);
    });
    learn.setButtonText(TR_ID("cc-stage:cancel", "Cancel"));
    setButtonRole(learn, ButtonRole::Danger);
    status.setText(TR_ID("cc-stage:listening-status",
                         "Move a fader or button on {device} ({scope})...")
                       .replace("{device}", devices[0])
                       .replace("{scope}",
                                song ? TR_ID("cc-stage:just-this-song", "Just this song")
                                     : TR_ID("cc-stage:every-song", "Every song")),
                   juce::dontSendNotification);
  }

  void editSong(bool isDisabled) {
    cancelLearn();
    auto &manager = StageSetupManager::getInstance();
    const auto cmd = command();
    const int st = strip();
    const auto overrides = manager.getSongControlOverrides();
    const auto shared = manager.getControl(cmd, st);
    const auto local = std::find_if(overrides.begin(), overrides.end(),
                                    [cmd, st](const auto &b) {
                                      return b.action == cmd && b.strip == st;
                                    });
    const int legacy = callbacks.legacy ? callbacks.legacy(cmd, st) : -1;

    // Legacy-only strip with no song override and no shared replacement:
    // confirm before clearing the only working CC across snapshots.
    if (!isDisabled && local == overrides.end() && legacy >= 0 && !shared.has_value()) {
      const std::uint64_t expectedSongGen = currentSongSessionGen();
      const int expectedLegacyCC = legacy;
      juce::Component::SafePointer<StageMidiControlsEditor> safe(this);
      juce::AlertWindow::showAsync(
          juce::MessageBoxOptions()
              .withIconType(juce::MessageBoxIconType::WarningIcon)
              .withTitle(TR_ID("cc-stage:clear-legacy-title", "Clear legacy CC?"))
              .withMessage(TR_ID(
                  "cc-stage:clear-legacy-body",
                  "No shared Stage Setup mapping exists for this control yet. Removing legacy CC {cc} will leave this control unassigned until you Learn a new one.")
                               .replace("{cc}", juce::String(expectedLegacyCC)))
              .withButton(TR_ID("cc-stage:clear", "Clear"))
              .withButton(TR_ID("stage-transfer:cancel", "Cancel"))
              .withAssociatedComponent(this),
          [safe, cmd, st, expectedSongGen, expectedLegacyCC](int result) {
            if (safe == nullptr || result != 1)
              return;
            const int liveLegacy = safe->callbacks.legacy ? safe->callbacks.legacy(cmd, st) : -1;
            if (safe->currentSongSessionGen() != expectedSongGen ||
                liveLegacy != expectedLegacyCC) {
              safe->status.setText(
                  TR_ID("cc-stage:changed-relearn",
                        "The setup, song, or controller changed. Try Learn again."),
                  juce::dontSendNotification);
              safe->refresh();
              return;
            }
            if (safe->callbacks.clearLegacy)
              safe->callbacks.clearLegacy(cmd, st, expectedLegacyCC);
            safe->songDirty = true;
            safe->updateSaveButton();
            safe->status.setText(TR_ID("cc-stage:cleared-legacy",
                                       "Cleared legacy CC. Save the song to keep this change."),
                                 juce::dontSendNotification);
            safe->refresh();
          });
      return;
    }

    const bool hadLocal = (local != overrides.end());
    StageControlBinding binding{cmd, st};
    binding.disabled = isDisabled;
    if (manager.setSongControl(manager.getActiveSetupId(), binding)) {
      if (legacy >= 0 && callbacks.clearLegacy)
        callbacks.clearLegacy(binding.action, binding.strip, legacy);
      songDirty = true;
      updateSaveButton();
      if (!isDisabled && !hadLocal && legacy >= 0) {
        status.setText(TR_ID("cc-stage:cleared-legacy",
                             "Cleared legacy CC. Save the song to keep this change."),
                       juce::dontSendNotification);
      } else {
        status.setText(TR_ID("cc-stage:reverted",
                             "Updated song override. Save the song to keep this change."),
                       juce::dontSendNotification);
      }
      refresh();
    } else {
      status.setText(TR_ID("cc-stage:revert-conflict",
                           "Cannot revert: the Stage Setup mapping conflicts with another active control in this song."),
                     juce::dontSendNotification);
    }
  }

  void removeShared() {
    cancelLearn();
    auto &manager = StageSetupManager::getInstance();
    const auto setup = manager.getActiveSetup();
    const auto id = setup.id;
    const StageControlBinding binding{command(), strip()};
    juce::Component::SafePointer<StageMidiControlsEditor> safe(this);
    juce::AlertWindow::showAsync(
        juce::MessageBoxOptions()
            .withIconType(juce::MessageBoxIconType::WarningIcon)
            .withTitle(TR_ID("cc-stage:clear-shared-title", "Remove shared mapping"))
            .withMessage(
                TR_ID("cc-stage:clear-shared-body",
                      "Remove this shared mapping from {setup}? This affects every song using this Stage Setup.")
                    .replace("{setup}", setup.name))
            .withButton(TR_ID("cc-stage:remove", "Remove"))
            .withButton(TR_ID("stage-transfer:cancel", "Cancel"))
            .withAssociatedComponent(this),
        [safe, id, binding](int result) {
          if (safe == nullptr || result != 1)
            return;
          auto &m = StageSetupManager::getInstance();
          if (m.setControl(id, binding)) {
            safe->status.setText(TR_ID("cc-stage:cleared-shared",
                                       "Removed shared mapping from Stage Setup."),
                                 juce::dontSendNotification);
            safe->refresh();
          } else if (m.didLastSaveFail()) {
            safe->status.setText(TR_ID("cc-stage:write-failed",
                                       "Could not write Stage Setup file to disk. Check folder permissions."),
                                 juce::dontSendNotification);
          }
        });
  }

  std::uint64_t currentSongSessionGen() const {
    return callbacks.songSessionGen ? callbacks.songSessionGen() : trackedSongGeneration;
  }

  void changeListenerCallback(juce::ChangeBroadcaster *) override {
    // Only reset songDirty when MainComponent's song session actually switches
    // (NOT on same-song strip removal, which bumps StageSetupManager's control generation).
    const auto liveSongGen = currentSongSessionGen();
    if (liveSongGen != trackedSongGeneration) {
      const auto song = callbacks.songName ? callbacks.songName() : juce::String();
      syncToSongChange(song, liveSongGen);
      return;
    }
    rebuildTargets();
    refresh();
  }

  Callbacks callbacks;
  juce::Rectangle<int> addCardBounds;
  juce::Label context, actionLabel, targetLabel, scopeLabel, sourceLabel, hint,
      tableHeader, status;
  juce::ComboBox action, target, scope, source;
  juce::ToggleButton follow;
  juce::ListBox list;
  juce::TextButton learn, inherit, disable, remove, saveSongBtn, monitor;
  std::vector<juce::String> roleNames;
  std::vector<RowItem> rows;
  bool syncingSelection = false;
  bool songDirty = false;
  std::uint64_t trackedSongGeneration = 0;
  unsigned learnGeneration = 0;
};

class StageMidiControlsDialogWindow final : public juce::DialogWindow {
public:
  StageMidiControlsDialogWindow(StageMidiControlsEditor *content,
                                const juce::String &title)
      : juce::DialogWindow(title, ThemeManager::get(Theme::Role::panel), true, true),
        editorContent(content) {
    setUsingNativeTitleBar(true);
    setContentOwned(content, true);
    setResizable(true, false);
    setResizeLimits(640, 400, 1300, 900);
    centreWithSize(getWidth(), getHeight());
  }

  void syncToSongChange(const juce::String &newSongName, std::uint64_t newSongGen) {
    if (editorContent != nullptr)
      editorContent->syncToSongChange(newSongName, newSongGen);
  }

  void updateSongName() {
    if (editorContent != nullptr)
      editorContent->updateSongName();
  }

  void closeButtonPressed() override {
    if (deleting)
      return;
    if (editorContent != nullptr && editorContent->hasUnsavedSongChanges() &&
        editorContent->canSaveSong()) {
      const std::uint64_t promptSongGen = editorContent->getSongGeneration();
      juce::Component::SafePointer<StageMidiControlsDialogWindow> safeThis(this);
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
            if (result == 1 && safeThis->editorContent != nullptr) {
              if (safeThis->editorContent->getSongGeneration() != promptSongGen)
                return;
              safeThis->editorContent->saveSongNow([safeThis](bool saved) {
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

  StageMidiControlsEditor *editorContent = nullptr;
  bool deleting = false;
};

} // namespace Fanfare
