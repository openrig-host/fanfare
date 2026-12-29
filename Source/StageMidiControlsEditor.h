#pragma once

#include "BoutiqueLookAndFeel.h"
#include "ButtonRoles.h"
#include "I18n.h"
#include "MidiLearnBus.h"
#include "MixerStripLabels.h"
#include "StageSetupManager.h"
#include "ThemeManager.h"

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
    std::function<void(StageControl, int)> clearLegacy;
    std::function<void()> showMonitor;
    std::function<juce::String()> songName;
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
             &inherit, &disable, &remove, &monitor, &status})
      addAndMakeVisible(*child);

    StageSetupManager::getInstance().addChangeListener(this);
    rebuildTargets();
    refresh();
    setSize(720, 460);
  }

  ~StageMidiControlsEditor() override {
    cancelLearn();
    StageSetupManager::getInstance().removeChangeListener(this);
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
    monitor.setBounds(buttons.removeFromRight(108).reduced(2, 0));
    buttons.removeFromRight(8);
    const int bw = juce::jmin(138, buttons.getWidth() / 3);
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
    auto scopeRect = r.removeFromRight(94);
    g.setColour(item.scopeColour.withAlpha(0.16f));
    g.fillRoundedRectangle(scopeRect.toFloat(), 4.0f);
    g.setColour(item.scopeColour);
    g.setFont(BoutiqueLookAndFeel::uiFont(10.0f, true));
    g.drawText(item.scopeLabel, scopeRect, juce::Justification::centred, true);
    r.removeFromRight(8);

    // Target on left
    auto targetRect = r.removeFromLeft(juce::jmin(240, r.getWidth() * 48 / 100));
    g.setColour(t.text);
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
    const auto &item = rows[lastRowSelected];
    syncingSelection = true;
    action.setSelectedId(static_cast<int>(item.action) + 1, juce::dontSendNotification);
    rebuildTargets();
    if (stageAction(item.action).needsStrip && item.strip >= 0)
      target.setSelectedId(item.strip + 1, juce::dontSendNotification);
    scope.setSelectedId(item.isSongOverride ? 2 : 1, juce::dontSendNotification);
    syncingSelection = false;
    updateSelectionButtons();
  }

private:
  struct RowItem {
    StageControl action = StageControl::foh;
    int strip = -1;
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
    const auto limit = callbacks.stripLimit ? callbacks.stripLimit() : 0;
    for (int i = 1; i < limit; ++i)
      target.addItem(callbacks.stripLabel(i), i + 1);
    if (limit > 0 && command() != StageControl::backingPlayPause)
      target.addItem(callbacks.stripLabel(0), 1);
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
    const auto chosen = source.getText().upToFirstOccurrenceOf(" / ", false, false);
    source.clear(juce::dontSendNotification);
    int id = 1;
    int firstAvailable = 0;
    for (const auto &role : setup.bindings) {
      if (role.physicalDeviceName.isEmpty())
        continue;
      source.addItem(role.aliasName + " / " + role.physicalDeviceName, id);
      const bool available = manager.isControlSourceAvailable(role.physicalDeviceName);
      source.setItemEnabled(id, available);
      if (available && firstAvailable == 0)
        firstAvailable = id;
      if (available && chosen == role.aliasName)
        source.setSelectedId(id, juce::dontSendNotification);
      ++id;
    }
    if (source.getSelectedId() == 0 && firstAvailable > 0)
      source.setSelectedId(firstAvailable, juce::dontSendNotification);

    const auto song = callbacks.songName ? callbacks.songName() : juce::String();
    context.setText(TR_ID("stage-midi:active-setup", "Active setup") + ": " + setup.name +
                        "   |   " + TR_ID("stage-midi:song-label", "Song") + ": " +
                        (song.isEmpty() ? "Untitled" : song),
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

    for (const auto &binding : setup.controls) {
      RowItem r;
      r.action = binding.action;
      r.strip = binding.strip;
      r.isSongOverride = false;
      r.targetText = makeTargetText(binding.action, binding.strip);
      r.bindingText = describes(binding);
      const auto devices = manager.resolveDeviceName(StageSetupManager::toAliasToken(binding.role));
      if (devices.size() != 1 || !manager.isControlSourceAvailable(devices[0])) {
        r.bindingText += "  [offline]";
        r.dimmed = true;
      }
      r.scopeLabel = TR_ID("cc-stage:badge-every", "Every song");
      r.scopeColour = greenCol;
      rows.push_back(std::move(r));
    }

    for (const auto &binding : overrides) {
      RowItem r;
      r.action = binding.action;
      r.strip = binding.strip;
      r.isSongOverride = true;
      r.dimmed = binding.disabled;
      r.targetText = makeTargetText(binding.action, binding.strip);
      r.bindingText = describes(binding);
      r.scopeLabel = binding.disabled ? TR_ID("cc-stage:badge-muted", "Muted")
                                      : TR_ID("cc-stage:badge-song", "This song");
      r.scopeColour = binding.disabled ? t.textDim : amberCol;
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
      if (ok && song && safe->callbacks.clearLegacy)
        safe->callbacks.clearLegacy(binding.action, binding.strip);
      safe->status.setText(
          ok ? (song ? TR_ID("cc-stage:saved-song",
                             "Assigned for this song only. Save the song to keep it.")
                     : TR_ID("cc-stage:saved-setup",
                             "Saved to Stage Setup (applies to every song)."))
             : TR_ID("cc-stage:conflict",
                     "That gesture conflicts with another active mapping."),
          juce::dontSendNotification);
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
    StageControlBinding binding{command(), strip()};
    binding.disabled = isDisabled;
    if (manager.setSongControl(manager.getActiveSetupId(), binding)) {
      if (callbacks.clearLegacy)
        callbacks.clearLegacy(binding.action, binding.strip);
      status.setText(TR_ID("cc-stage:reverted",
                           "Updated song override. Save the song to keep this change."),
                     juce::dontSendNotification);
      refresh();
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
          if (safe != nullptr && result == 1 &&
              StageSetupManager::getInstance().setControl(id, binding)) {
            safe->status.setText(TR_ID("cc-stage:cleared-shared",
                                       "Removed shared mapping from Stage Setup."),
                                 juce::dontSendNotification);
            safe->refresh();
          }
        });
  }

  void changeListenerCallback(juce::ChangeBroadcaster *) override {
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
  juce::TextButton learn, inherit, disable, remove, monitor;
  std::vector<RowItem> rows;
  bool syncingSelection = false;
  unsigned learnGeneration = 0;
};

} // namespace Fanfare
