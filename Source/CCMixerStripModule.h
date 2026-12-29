#pragma once

#include <JuceHeader.h>
#include "BoutiqueLookAndFeel.h"
#include "ButtonRoles.h"
#include "I18n.h"
#include "MidiLearnBus.h"
#include "MixerStripLabels.h"
#include "RackSlot.h"
#include "StageSetupManager.h"
#include "ThemeManager.h"

namespace Fanfare {

// Compact 3-column studio console module for Strip FOH / IEM / Mute MIDI
// controls inside CCMappingComponent, backed by StageSetupManager (Every song)
// with per-song overrides (Just this song) and legacy RackSlot CC migration.
class CCMixerStripModule final : public juce::Component,
                                 private juce::ChangeListener {
public:
  struct Callbacks {
    std::function<void(const juce::String &)> onStatus;
    std::function<void()> onSongDirty;
    std::function<void()> onBindingsChanged;
    std::function<void()> onOpenStageOverview;
  };

  CCMixerStripModule(RackSlot &slotRef, int stripIdx, juce::String songTitle,
                     Callbacks cbs)
      : slot(slotRef), stripIndex(stripIdx), songName(std::move(songTitle)),
        callbacks(std::move(cbs)) {
    roleLabel.setText(TR_ID("cc-stage:controller", "Controller:"),
                      juce::dontSendNotification);
    roleLabel.setJustificationType(juce::Justification::centredLeft);
    addAndMakeVisible(roleLabel);

    roleCombo.setTextWhenNothingSelected(
        TR_ID("cc-stage:no-role", "Assign a role in Stage Setups"));
    roleCombo.setTooltip(TR_ID(
        "cc-stage:controller-tip",
        "Choose which Stage Setup controller role to listen to when Learning FOH, IEM, or Mute."));
    roleCombo.onChange = [this] { cancelLearn(); refresh(); };
    addAndMakeVisible(roleCombo);

    scopeLabel.setText(TR_ID("cc-stage:learn-saves-to", "Learn saves to:"),
                       juce::dontSendNotification);
    scopeLabel.setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(scopeLabel);

    scopeEveryBtn.setButtonText(TR_ID("cc-stage:every-song", "Every song"));
    scopeEveryBtn.setTooltip(TR_ID(
        "cc-stage:every-song-tip",
        "Saves into your active Stage Setup so this control follows this strip number across every song."));
    scopeEveryBtn.onClick = [this] {
      saveToStageSetup = true;
      cancelLearn();
      updateScopeButtons();
      refresh();
    };
    addAndMakeVisible(scopeEveryBtn);

    const juce::String songLabel =
        songName.isNotEmpty()
            ? TR_ID("cc-stage:just-this-song-named", "Just this song ({song})")
                  .replace("{song}", songName)
            : TR_ID("cc-stage:just-this-song", "Just this song");
    scopeSongBtn.setButtonText(songLabel);
    scopeSongBtn.setTooltip(TR_ID(
        "cc-stage:just-this-song-tip",
        "Saves only inside this song file, overriding your Stage Setup while this song is loaded."));
    scopeSongBtn.onClick = [this] {
      saveToStageSetup = false;
      cancelLearn();
      updateScopeButtons();
      refresh();
    };
    addAndMakeVisible(scopeSongBtn);

    for (size_t i = 0; i < 3; ++i) {
      auto &c = cards[i];
      c.control = kControls[i];
      c.primaryBtn.setButtonText(TR_ID("cc-stage:learn", "Learn"));
      c.primaryBtn.setTooltip(TR_ID(
          "cc-stage:learn-btn-tip",
          "Click, then move a fader or button on your selected controller to bind it."));
      c.primaryBtn.onClick = [this, i] { handlePrimaryAction(i); };
      addAndMakeVisible(c.primaryBtn);

      c.secondaryBtn.setButtonText("...");
      c.secondaryBtn.setTooltip(TR_ID(
          "cc-stage:more-btn-tip",
          "Override in this song, mute in this song, revert, or clear."));
      c.secondaryBtn.onClick = [this, i] { handleSecondaryAction(i); };
      addAndMakeVisible(c.secondaryBtn);
    }

    overviewBtn.setButtonText(TR_ID(
        "cc-stage:all-controls-link",
        "All Stage Setup controls (Click & Backing Track) ->"));
    overviewBtn.setTooltip(TR_ID(
        "cc-stage:all-controls-tip",
        "Open the rig-wide Stage Setup MIDI Mappings overview for all strips, Click, and Backing Track."));
    overviewBtn.onClick = [this] {
      if (callbacks.onOpenStageOverview)
        callbacks.onOpenStageOverview();
    };
    addAndMakeVisible(overviewBtn);

    StageSetupManager::getInstance().addChangeListener(this);
    updateScopeButtons();
    refresh();
  }

  ~CCMixerStripModule() override {
    cancelLearn();
    StageSetupManager::getInstance().removeChangeListener(this);
  }

  void armControl(StageControl control) {
    for (size_t i = 0; i < 3; ++i) {
      if (kControls[i] == control) {
        armCardLearn(i, saveToStageSetup);
        return;
      }
    }
  }

  void cancelLearn() {
    ++learnGeneration;
    armedCard = -1;
    MidiLearnBus::getInstance().disarmIfOwner(this);
    refresh();
  }

  void refresh() {
    auto &manager = StageSetupManager::getInstance();
    const auto setup = manager.getActiveSetup();
    const auto chosen = roleCombo.getText().upToFirstOccurrenceOf(" / ", false, false);
    roleCombo.clear(juce::dontSendNotification);
    int id = 1;
    int firstAvailableId = 0;
    for (const auto &binding : setup.bindings) {
      if (binding.physicalDeviceName.isEmpty())
        continue;
      roleCombo.addItem(binding.aliasName + " / " + binding.physicalDeviceName, id);
      const bool available = manager.isControlSourceAvailable(binding.physicalDeviceName);
      roleCombo.setItemEnabled(id, available);
      if (available && firstAvailableId == 0)
        firstAvailableId = id;
      if (available && binding.aliasName.equalsIgnoreCase(chosen))
        roleCombo.setSelectedId(id, juce::dontSendNotification);
      ++id;
    }
    if (roleCombo.getSelectedId() == 0 && firstAvailableId > 0)
      roleCombo.setSelectedId(firstAvailableId, juce::dontSendNotification);

    const bool hasRole = roleCombo.getSelectedId() > 0 && stripIndex >= 0;
    for (size_t i = 0; i < 3; ++i) {
      auto &c = cards[i];
      const auto state = inspectState(c.control);
      const bool isArmed = (armedCard == (int)i);
      if (isArmed) {
        c.primaryBtn.setButtonText(TR_ID("cc-stage:cancel", "Cancel"));
        setButtonRole(c.primaryBtn, ButtonRole::Danger);
        c.primaryBtn.setEnabled(true);
        c.secondaryBtn.setVisible(false);
      } else if (state.kind == StateKind::Legacy) {
        c.primaryBtn.setButtonText(TR_ID("cc-stage:use-stage", "Use Stage"));
        setButtonRole(c.primaryBtn, ButtonRole::Primary);
        c.primaryBtn.setEnabled(true);
        c.secondaryBtn.setButtonText(TR_ID("cc-stage:learn", "Learn"));
        c.secondaryBtn.setEnabled(hasRole);
        c.secondaryBtn.setVisible(true);
      } else if (state.kind == StateKind::Muted || state.kind == StateKind::SongOverride) {
        c.primaryBtn.setButtonText(TR_ID("cc-stage:learn", "Learn"));
        setButtonRole(c.primaryBtn, ButtonRole::Standard);
        c.primaryBtn.setEnabled(hasRole);
        c.secondaryBtn.setButtonText(state.hasShared
                                         ? TR_ID("cc-stage:revert", "Revert")
                                         : TR_ID("cc-stage:clear", "Clear"));
        c.secondaryBtn.setEnabled(true);
        c.secondaryBtn.setVisible(true);
      } else if (state.kind == StateKind::Shared) {
        c.primaryBtn.setButtonText(TR_ID("cc-stage:learn", "Learn"));
        setButtonRole(c.primaryBtn, ButtonRole::Standard);
        c.primaryBtn.setEnabled(hasRole);
        c.secondaryBtn.setButtonText("...");
        c.secondaryBtn.setEnabled(true);
        c.secondaryBtn.setVisible(true);
      } else {
        c.primaryBtn.setButtonText(TR_ID("cc-stage:learn", "Learn"));
        setButtonRole(c.primaryBtn, ButtonRole::Primary);
        c.primaryBtn.setEnabled(hasRole);
        c.secondaryBtn.setVisible(false);
      }
    }
    resized();
    repaint();
  }

  void paint(juce::Graphics &g) override {
    const auto &t = ThemeManager::getInstance().active();
    const juce::Colour accents[3] = {
        juce::Colour(0xff4cc38a), // FOH green
        juce::Colour(0xff5aa9e6), // IEM blue
        juce::Colour(0xffe06c65)  // Mute coral/red
    };
    const juce::String titles[3] = {
        TR_ID("cc-stage:foh-level", "FOH Level"),
        TR_ID("cc-stage:iem-level", "IEM Level"),
        TR_ID("cc-stage:strip-mute", "Strip Mute")
    };

    for (size_t i = 0; i < 3; ++i) {
      const auto &c = cards[i];
      auto r = c.bounds.toFloat();
      if (r.isEmpty())
        continue;
      const auto state = inspectState(c.control);
      const bool isArmed = (armedCard == (int)i);
      const bool isActive = (state.kind == StateKind::Shared ||
                             state.kind == StateKind::SongOverride ||
                             state.kind == StateKind::Legacy);

      // Card body
      g.setColour(t.panelAlt);
      g.fillRoundedRectangle(r, 6.0f);
      g.setColour(isArmed ? t.accent : t.border);
      g.drawRoundedRectangle(r, 6.0f, isArmed ? 1.5f : 1.0f);

      // Top colored accent rail
      g.setColour(isActive || isArmed ? accents[i] : t.border);
      g.fillRoundedRectangle(r.getX() + 1.0f, r.getY() + 1.0f, r.getWidth() - 2.0f, 3.0f, 1.5f);

      auto inner = c.bounds.reduced(10, 8);
      inner.removeFromTop(2);

      // Header row: title + scope pill
      auto headRow = inner.removeFromTop(18);
      g.setColour(t.text);
      g.setFont(BoutiqueLookAndFeel::uiFont(12.5f, true));
      g.drawText(titles[i], headRow.removeFromLeft(headRow.getWidth() - 78),
                 juce::Justification::centredLeft, true);

      juce::String badgeText;
      juce::Colour badgeCol = t.textDim;
      if (isArmed) {
        badgeText = TR_ID("cc-stage:listening", "Listening");
        badgeCol = t.accent;
      } else if (state.kind == StateKind::Shared) {
        badgeText = TR_ID("cc-stage:badge-every", "Every song");
        badgeCol = accents[0];
      } else if (state.kind == StateKind::SongOverride) {
        badgeText = TR_ID("cc-stage:badge-song", "This song");
        badgeCol = juce::Colour(0xffe29542);
      } else if (state.kind == StateKind::Legacy) {
        badgeText = TR_ID("cc-stage:badge-legacy", "Legacy CC");
        badgeCol = juce::Colour(0xffe29542);
      } else if (state.kind == StateKind::Muted) {
        badgeText = TR_ID("cc-stage:badge-muted", "Muted");
        badgeCol = t.textDim;
      } else {
        badgeText = TR_ID("cc-stage:badge-none", "None");
        badgeCol = t.textFaint;
      }
      g.setColour(badgeCol.withAlpha(0.16f));
      g.fillRoundedRectangle(headRow.toFloat(), 8.0f);
      g.setColour(badgeCol);
      g.setFont(BoutiqueLookAndFeel::uiFont(10.0f, true));
      g.drawText(badgeText, headRow, juce::Justification::centred, true);

      inner.removeFromTop(6);

      // Sunken readout well
      auto well = inner.removeFromTop(52);
      g.setColour(t.sunken);
      g.fillRoundedRectangle(well.toFloat(), 5.0f);
      g.setColour(t.border.withAlpha(0.7f));
      g.drawRoundedRectangle(well.toFloat(), 5.0f, 1.0f);

      auto wellText = well.reduced(8, 5);
      if (isArmed) {
        g.setColour(t.accent);
        g.setFont(BoutiqueLookAndFeel::uiFont(12.5f, true));
        g.drawText(TR_ID("cc-stage:move-control", "Move control..."),
                   wellText.removeFromTop(22), juce::Justification::centredLeft, true);
        g.setColour(t.textDim);
        g.setFont(BoutiqueLookAndFeel::uiFont(10.5f, false));
        g.drawText(roleCombo.getText().fromFirstOccurrenceOf(" / ", false, false),
                   wellText, juce::Justification::centredLeft, true);
      } else if (state.kind == StateKind::Legacy) {
        g.setColour(t.text);
        g.setFont(BoutiqueLookAndFeel::monoFont(16.0f, true));
        g.drawText("CC " + juce::String(state.legacyCC), wellText.removeFromTop(24),
                   juce::Justification::centredLeft, true);
        g.setColour(t.textDim);
        g.setFont(BoutiqueLookAndFeel::uiFont(10.5f, false));
        g.drawText(TR_ID("cc-stage:legacy-sub", "Song legacy CC"),
                   wellText, juce::Justification::centredLeft, true);
      } else if (state.kind == StateKind::Muted) {
        g.setColour(t.textDim);
        g.setFont(BoutiqueLookAndFeel::monoFont(15.0f, true));
        g.drawText(state.hasShared ? formatGesture(state.shared) : "--",
                   wellText.removeFromTop(24), juce::Justification::centredLeft, true);
        g.setFont(BoutiqueLookAndFeel::uiFont(10.5f, false));
        g.drawText(TR_ID("cc-stage:muted-sub", "Disabled in this song"),
                   wellText, juce::Justification::centredLeft, true);
      } else if (state.kind == StateKind::Shared || state.kind == StateKind::SongOverride) {
        const auto &b = (state.kind == StateKind::SongOverride) ? state.songOverride : state.shared;
        g.setColour(t.text);
        g.setFont(BoutiqueLookAndFeel::monoFont(16.0f, true));
        g.drawText(formatGesture(b), wellText.removeFromTop(24),
                   juce::Justification::centredLeft, true);
        g.setColour(t.textDim);
        g.setFont(BoutiqueLookAndFeel::uiFont(10.5f, false));
        const juce::String chStr = b.channel > 0 ? ("Ch " + juce::String(b.channel)) : "Omni";
        g.drawText(b.role + " / " + chStr, wellText, juce::Justification::centredLeft, true);
      } else {
        g.setColour(t.textFaint);
        g.setFont(BoutiqueLookAndFeel::monoFont(16.0f, true));
        g.drawText("--", wellText.removeFromTop(24),
                   juce::Justification::centredLeft, true);
        g.setFont(BoutiqueLookAndFeel::uiFont(10.5f, false));
        g.drawText(TR_ID("cc-stage:unassigned-sub", "Not assigned"),
                   wellText, juce::Justification::centredLeft, true);
      }
    }
  }

  void resized() override {
    auto r = getLocalBounds();
    auto topBar = r.removeFromTop(26);
    roleLabel.setBounds(topBar.removeFromLeft(66));
    roleCombo.setBounds(topBar.removeFromLeft(juce::jmin(210, topBar.getWidth() / 2)));

    const int songBtnW = juce::jlimit(115, 190, topBar.getWidth() - 185);
    scopeSongBtn.setBounds(topBar.removeFromRight(songBtnW).reduced(1, 0));
    scopeEveryBtn.setBounds(topBar.removeFromRight(84).reduced(1, 0));
    scopeLabel.setBounds(topBar.removeFromRight(92));

    r.removeFromTop(8);
    auto bottomLink = r.removeFromBottom(20);
    overviewBtn.setBounds(bottomLink.removeFromRight(290));

    r.removeFromBottom(6);
    const int gap = 8;
    const int cardW = (r.getWidth() - 2 * gap) / 3;
    for (size_t i = 0; i < 3; ++i) {
      auto cardRect = r.removeFromLeft(cardW);
      if (i < 2)
        r.removeFromLeft(gap);
      cards[i].bounds = cardRect;
      auto btnRow = cardRect.reduced(10, 8).removeFromBottom(24);
      if (cards[i].secondaryBtn.isVisible()) {
        const int secW = (cards[i].secondaryBtn.getButtonText() == "...") ? 34 : 62;
        cards[i].secondaryBtn.setBounds(btnRow.removeFromRight(secW));
        btnRow.removeFromRight(5);
        cards[i].primaryBtn.setBounds(btnRow);
      } else {
        cards[i].primaryBtn.setBounds(btnRow);
      }
    }
  }

private:
  static constexpr StageControl kControls[3] = {
      StageControl::foh, StageControl::iem, StageControl::mute};

  enum class StateKind { Unassigned, Shared, SongOverride, Muted, Legacy };
  struct ControlState {
    StateKind kind = StateKind::Unassigned;
    bool hasShared = false;
    StageControlBinding shared;
    StageControlBinding songOverride;
    int legacyCC = -1;
  };

  struct Card {
    StageControl control = StageControl::foh;
    juce::Rectangle<int> bounds;
    juce::TextButton primaryBtn, secondaryBtn;
  };

  static juce::String formatGesture(const StageControlBinding &b) {
    return (b.gesture == StageGesture::note ? "Note " : "CC ") + juce::String(b.cc);
  }

  int getLegacyCC(StageControl control) const {
    if (control == StageControl::foh) return slot.getFohCC();
    if (control == StageControl::iem) return slot.getIemCC();
    if (control == StageControl::mute) return slot.getMuteCC();
    return -1;
  }

  void clearLegacyCC(StageControl control) {
    if (control == StageControl::foh) slot.setFohCC(-1);
    else if (control == StageControl::iem) slot.setIemCC(-1);
    else if (control == StageControl::mute) slot.setMuteCC(-1);
  }

  ControlState inspectState(StageControl control) const {
    ControlState st;
    st.legacyCC = getLegacyCC(control);
    auto &manager = StageSetupManager::getInstance();
    if (stripIndex >= 0) {
      if (const auto sh = manager.getControl(control, stripIndex)) {
        st.hasShared = true;
        st.shared = *sh;
      }
      const auto overrides = manager.getSongControlOverrides();
      for (const auto &ov : overrides) {
        if (ov.action == control && ov.strip == stripIndex) {
          st.songOverride = ov;
          st.kind = ov.disabled ? StateKind::Muted : StateKind::SongOverride;
          return st;
        }
      }
    }
    if (st.legacyCC >= 0) {
      st.kind = StateKind::Legacy;
      return st;
    }
    if (st.hasShared) {
      st.kind = StateKind::Shared;
      return st;
    }
    st.kind = StateKind::Unassigned;
    return st;
  }

  void updateScopeButtons() {
    setButtonRole(scopeEveryBtn, saveToStageSetup ? ButtonRole::Primary : ButtonRole::Standard);
    setButtonRole(scopeSongBtn, !saveToStageSetup ? ButtonRole::Primary : ButtonRole::Standard);
  }

  void handlePrimaryAction(size_t idx) {
    if (armedCard == (int)idx) {
      cancelLearn();
      if (callbacks.onStatus)
        callbacks.onStatus(TR_ID("cc-stage:learn-cancelled", "Learn cancelled."));
      return;
    }
    const auto state = inspectState(cards[idx].control);
    if (state.kind == StateKind::Legacy) {
      clearLegacyCC(cards[idx].control);
      if (callbacks.onSongDirty) callbacks.onSongDirty();
      if (callbacks.onBindingsChanged) callbacks.onBindingsChanged();
      if (callbacks.onStatus)
        callbacks.onStatus(TR_ID("cc-stage:migrated-legacy",
            "Cleared legacy CC. This strip now inherits your Stage Setup mapping."));
      refresh();
      return;
    }
    armCardLearn(idx, saveToStageSetup);
  }

  void handleSecondaryAction(size_t idx) {
    const auto control = cards[idx].control;
    const auto state = inspectState(control);
    if (state.kind == StateKind::Legacy) {
      armCardLearn(idx, saveToStageSetup);
      return;
    }
    if (state.kind == StateKind::Muted || state.kind == StateKind::SongOverride) {
      StageControlBinding clearBinding{control, stripIndex};
      clearBinding.disabled = false;
      StageSetupManager::getInstance().setSongControl(
          StageSetupManager::getInstance().getActiveSetupId(), clearBinding);
      if (callbacks.onSongDirty) callbacks.onSongDirty();
      if (callbacks.onBindingsChanged) callbacks.onBindingsChanged();
      if (callbacks.onStatus)
        callbacks.onStatus(TR_ID("cc-stage:reverted",
            "Reverted to Stage Setup default. Save the song to keep this change."));
      refresh();
      return;
    }
    if (state.kind == StateKind::Shared) {
      juce::PopupMenu menu;
      menu.addItem(1, TR_ID("cc-stage:menu-override", "Override in this song (Learn)"));
      menu.addItem(2, TR_ID("cc-stage:menu-mute", "Mute in this song"));
      menu.addSeparator();
      menu.addItem(3, TR_ID("cc-stage:menu-clear-shared", "Clear from Stage Setup..."));
      juce::Component::SafePointer<CCMixerStripModule> safe(this);
      menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&cards[idx].secondaryBtn),
                         [safe, idx, control](int res) {
                           if (safe == nullptr || res == 0)
                             return;
                           if (res == 1) {
                             safe->armCardLearn(idx, false);
                           } else if (res == 2) {
                             StageControlBinding muteB{control, safe->stripIndex};
                             muteB.disabled = true;
                             StageSetupManager::getInstance().setSongControl(
                                 StageSetupManager::getInstance().getActiveSetupId(), muteB);
                             safe->clearLegacyCC(control);
                             if (safe->callbacks.onSongDirty) safe->callbacks.onSongDirty();
                             if (safe->callbacks.onBindingsChanged) safe->callbacks.onBindingsChanged();
                             if (safe->callbacks.onStatus)
                               safe->callbacks.onStatus(TR_ID("cc-stage:muted-status",
                                   "Muted this control for the current song only."));
                             safe->refresh();
                           } else if (res == 3) {
                             safe->confirmClearShared(control);
                           }
                         });
    }
  }

  void confirmClearShared(StageControl control) {
    auto &manager = StageSetupManager::getInstance();
    const auto setup = manager.getActiveSetup();
    const auto setupId = setup.id;
    juce::Component::SafePointer<CCMixerStripModule> safe(this);
    juce::AlertWindow::showAsync(
        juce::MessageBoxOptions()
            .withIconType(juce::MessageBoxIconType::WarningIcon)
            .withTitle(TR_ID("cc-stage:clear-shared-title", "Remove shared mapping"))
            .withMessage(TR_ID("cc-stage:clear-shared-body",
                               "Remove this shared mapping from {setup}? This affects every song using this Stage Setup.")
                             .replace("{setup}", setup.name))
            .withButton(TR_ID("cc-stage:remove", "Remove"))
            .withButton(TR_ID("stage-transfer:cancel", "Cancel"))
            .withAssociatedComponent(this),
        [safe, setupId, control](int result) {
          if (safe == nullptr || result != 1)
            return;
          StageControlBinding emptyB{control, safe->stripIndex};
          if (StageSetupManager::getInstance().setControl(setupId, emptyB)) {
            if (safe->callbacks.onBindingsChanged) safe->callbacks.onBindingsChanged();
            if (safe->callbacks.onStatus)
              safe->callbacks.onStatus(TR_ID("cc-stage:cleared-shared",
                  "Removed shared mapping from Stage Setup."));
            safe->refresh();
          }
        });
  }

  void armCardLearn(size_t idx, bool toStageSetup) {
    cancelLearn();
    if (stripIndex < 0 || roleCombo.getSelectedId() <= 0)
      return;
    auto &manager = StageSetupManager::getInstance();
    const auto role = roleCombo.getText().upToFirstOccurrenceOf(" / ", false, false);
    const auto devices = manager.resolveDeviceName(StageSetupManager::toAliasToken(role));
    if (devices.size() != 1 || !manager.isControlSourceAvailable(devices[0])) {
      if (callbacks.onStatus)
        callbacks.onStatus(TR_ID("cc-stage:source-unavailable",
            "Selected controller is not connected or enabled."));
      return;
    }

    const auto control = cards[idx].control;
    const auto setupId = manager.getActiveSetupId();
    const auto songGen = manager.getSongControlGeneration();
    const auto generation = ++learnGeneration;
    armedCard = (int)idx;

    StageControlBinding binding{control, stripIndex, role};
    juce::Component::SafePointer<CCMixerStripModule> safe(this);
    auto finish = [safe, binding, setupId, songGen, toStageSetup, generation, device = devices[0]]
        (int number, int channel, StageGesture gesture) mutable {
          if (safe == nullptr || safe->learnGeneration != generation)
            return;
          safe->cancelLearn();
          auto &m = StageSetupManager::getInstance();
          const auto sources = m.resolveDeviceName(StageSetupManager::toAliasToken(binding.role));
          if (m.getActiveSetupId() != setupId || (!toStageSetup && m.getSongControlGeneration() != songGen)
              || !sources.contains(device) || !m.isControlSourceAvailable(device)) {
            if (safe->callbacks.onStatus)
              safe->callbacks.onStatus(TR_ID("cc-stage:changed-relearn",
                  "The setup, song, or controller changed. Try Learn again."));
            return;
          }
          binding.cc = number;
          binding.channel = channel;
          binding.gesture = gesture;
          const bool ok = toStageSetup ? m.setControl(setupId, binding)
                                       : m.setSongControl(setupId, binding);
          if (ok) {
            safe->clearLegacyCC(binding.action);
            if (!toStageSetup && safe->callbacks.onSongDirty)
              safe->callbacks.onSongDirty();
            if (safe->callbacks.onBindingsChanged)
              safe->callbacks.onBindingsChanged();
            if (safe->callbacks.onStatus)
              safe->callbacks.onStatus(
                  toStageSetup
                      ? TR_ID("cc-stage:saved-setup", "Saved to Stage Setup (applies to every song).")
                      : TR_ID("cc-stage:saved-song", "Assigned for this song only. Save the song to keep it."));
          } else if (safe->callbacks.onStatus) {
            safe->callbacks.onStatus(TR_ID("cc-stage:conflict",
                "That gesture conflicts with another active mapping."));
          }
          safe->refresh();
        };

    MidiLearnBus::Target input;
    input.label = "Stage Setup / " + juce::String(stageAction(control).label);
    input.stageSource = devices[0];
    const bool continuous = stageAction(control).continuous;
    input.minimumValue = continuous ? 0 : 64;
    if (!continuous)
      input.onBindNote = [finish](int note, int channel) mutable { finish(note, channel, StageGesture::note); };
    MidiLearnBus::getInstance().arm(std::move(input), this,
        [finish](int cc, int channel) mutable { finish(cc, channel, StageGesture::cc); });

    if (callbacks.onStatus)
      callbacks.onStatus(TR_ID("cc-stage:listening-status",
                               "Move a fader or button on {device} ({scope})...")
                             .replace("{device}", devices[0])
                             .replace("{scope}", toStageSetup
                                                     ? TR_ID("cc-stage:every-song", "Every song")
                                                     : TR_ID("cc-stage:just-this-song", "Just this song")));
    refresh();
  }

  void changeListenerCallback(juce::ChangeBroadcaster *) override { refresh(); }

  RackSlot &slot;
  int stripIndex = -1;
  juce::String songName;
  Callbacks callbacks;
  bool saveToStageSetup = true;
  int armedCard = -1;
  unsigned learnGeneration = 0;

  juce::Label roleLabel, scopeLabel;
  juce::ComboBox roleCombo;
  juce::TextButton scopeEveryBtn, scopeSongBtn, overviewBtn;
  std::array<Card, 3> cards;
};

} // namespace Fanfare
