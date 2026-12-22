#pragma once

#include <JuceHeader.h>
#include "../../../I18n.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>
#include "../../../RackSlot.h"
#include "../../../ThemeManager.h"
#include "../FmSynthProcessor.h"
#include "FmControls.h"
#include "FmHeaderBar.h"
#include "FmOpAddress.h"
#include "FmOperatorCard.h"
#include "FmOperatorStrip.h"
#include "FmPlayPage.h"
#include "FmPresetCategories.h"
#include "FmRightDeck.h"
#include "FmUiMetrics.h"
#include "../../../SynthMidiSetupDialog.h"

class FmSynthComponent : public juce::Component,
                         public FanfareFm::Ui::FmTelemetrySink,
                         private juce::Timer {
public:
  static juce::Rectangle<int>
  computeOverlayBoundsForHost(juce::Rectangle<int> host) noexcept {
    using namespace FanfareFm::Ui::Metrics;
    const int availW = juce::jmax(320, host.getWidth() - kOverlayMarginFromHost);
    const int availH = juce::jmax(280, host.getHeight() - kOverlayMarginFromHost);
    const int targetW = juce::jmin(
        availW, juce::jlimit(kMinOverlayWidth, kMaxOverlayWidth,
                             static_cast<int>(host.getWidth() * 0.92f)));
    const int targetH = juce::jmin(
        availH, juce::jlimit(kMinOverlayHeight, kMaxOverlayHeight,
                             static_cast<int>(host.getHeight() * 0.86f)));
    return host.withSizeKeepingCentre(targetW, targetH);
  }

  void updateForHostBounds(juce::Rectangle<int> host) {
    if (minimized) {
      const int w = juce::jmin(920, juce::jmax(560, host.getWidth() - 24));
      const int h = 48;
      applyingHostBounds = true;
      setBounds(host.getCentreX() - w / 2, host.getBottom() - h - 28, w, h);
      applyingHostBounds = false;
      return;
    }
    if (userDraggedCorner && getWidth() > 0 && getHeight() > 0) {
      const int maxW = juce::jmax(320, host.getWidth() - 16);
      const int maxH = juce::jmax(280, host.getHeight() - 16);
      applyingHostBounds = true;
      setBounds(host.withSizeKeepingCentre(juce::jmin(getWidth(), maxW),
                                           juce::jmin(getHeight(), maxH)));
      applyingHostBounds = false;
      return;
    }
    applyingHostBounds = true;
    if (overlayDragger.userMoved && getWidth() > 0 && getHeight() > 0) {
      auto target = computeOverlayBoundsForHost(host);
      setBounds(getX(), getY(), target.getWidth(), target.getHeight());
      Fanfare::OverlayDragger::clampToParent(*this);
    } else {
      setBounds(computeOverlayBoundsForHost(host));
    }
    applyingHostBounds = false;
  }

  void mouseDown(const juce::MouseEvent &e) override { overlayDragger.beginDrag(*this, e, 48); }
  void mouseDrag(const juce::MouseEvent &e) override { overlayDragger.continueDrag(*this, e); }
  void mouseUp(const juce::MouseEvent &) override { overlayDragger.endDrag(); }

  FmSynthComponent(RackSlot &slot, std::function<void()> onClose,
                   int chainIdx = 0)
      : slotRef(slot), chainIndex(juce::jlimit(0, 2, chainIdx)),
        proc(slot.getFmSynth(chainIndex)), closeCallback(std::move(onClose)),
        header(proc), rightDeck(proc, slot, *this, [this] { commitPatchFromUi(); }),
        playPage(
            proc, *this, [this](int idx) { loadCatalogPreset(idx); },
            [this] { commitPatchFromUi(true); }),
        pageSwitch(juce::StringArray{TR("PLAY"), TR("EDIT")},
                   "PLAY: browse patches and use macros. EDIT: full operator control") {
    using namespace FanfareFm::Ui;

    header.setChainSlotIndex(chainIndex);
    addAndMakeVisible(header);

    header.onPowerToggled = [this](bool) {
      updateBypassVisualState();
      refreshLcdDisplay();
    };
    header.lcd.onOpenPresetMenu = [this] { showPresetBrowserMenu(); };
    header.prevBtn.onClick = [this] { stepPreset(-1); };
    header.nextBtn.onClick = [this] { stepPreset(1); };
    header.patchBtn.onClick = [this] { showPatchMenu(); };
    header.onOpenMidiDialog = [this] {
      showMidiRoutingDialog();
    };
    header.opacityBtn.onClick = [this] {
      opacityStep = (opacityStep + 1) % 3;
      static constexpr float kAlphas[3] = {1.0f, 0.82f, 0.65f};
      static constexpr const char *kLabels[3] = {"100%", "82%", "65%"};
      setAlpha(kAlphas[opacityStep]);
      header.opacityBtn.setButtonText(kLabels[opacityStep]);
    };
    header.minBtn.onClick = [this] {
      minimized = !minimized;
      header.minBtn.setButtonText(minimized ? "+" : "_");
      if (resizer) resizer->setVisible(!minimized);
      if (auto *p = getParentComponent())
        updateForHostBounds(p->getLocalBounds());
      else
        resized();
      repaint();
    };
    header.popOutBtn.onClick = [this] {
      if (onTogglePopOut)
        onTogglePopOut();
    };
    header.closeBtn.onClick = [this] {
      if (closeCallback)
        closeCallback();
    };

    addAndMakeVisible(pageSwitch);
    pageSwitch.setSelectedIndexSilent(kPagePlay);
    pageSwitch.onSelectionChanged = [this](int page) {
      showEditPage = (page == kPageEdit);
      layoutForPage();
    };

    const auto &specs = modeSpecs();
    for (size_t i = 0; i < specs.size(); ++i)
      modeBox.addItem(juce::String(specs[i].title) + "   (" + specs[i].archBadge +
                          ", " + specs[i].specSummary + ")",
                      static_cast<int>(i) + 1);
    modeBox.setTooltip(TR_ID("tooltip:c6513c45", "Synth architecture: DX7, DX21/100, dual layers, or TX81Z"));
    modeBox.onChange = [this] {
      const int modeIdx = modeBox.getSelectedId() - 1;
      if (modeIdx < 0 || modeIdx == proc.getMode())
        return;
      if (compareActive)
        exitCompareKeepCurrent();
      proc.setMode(modeIdx);
      focusedTelemetry.clear();
      transientStatus.clear();
      transientError = false;
      syncAllControlsFromProcessor();
      refreshLcdDisplay();
    };
    addAndMakeVisible(modeBox);

    for (int d = 0; d < 6; ++d) {
      operatorStrips[(size_t)d] = std::make_unique<FmOperatorStrip>(proc, d + 1);
      operatorStrips[(size_t)d]->onSelected = [this](int op) { selectOperator(op); };
      operatorStrips[(size_t)d]->onEnabledToggled = [this](int op, bool on) {
        OpAddress::setEnabled(proc, op, on);
        commitPatchFromUi();
      };
      operatorStrips[(size_t)d]->onLevelChanged = [this](int op, int lvl) {
        handleTelemetryEdited("OP" + juce::String(op) + " Output Level: " + juce::String(lvl));
        commitPatchFromUi();
      };
      addAndMakeVisible(*operatorStrips[(size_t)d]);

      operatorCards[(size_t)d] = std::make_unique<FmOperatorCard>(
          proc, d + 1, *this, [this] { commitPatchFromUi(); });
      addAndMakeVisible(*operatorCards[(size_t)d]);
    }

    addAndMakeVisible(rightDeck);
    rightDeck.onOperatorSelected = [this](int op) { selectOperator(op); };
    addAndMakeVisible(playPage);

    resizeLimits.setSizeLimits(Metrics::kMinOverlayWidth,
                               Metrics::kMinOverlayHeight,
                               Metrics::kMaxOverlayWidth,
                               Metrics::kMaxOverlayHeight);
    resizer =
        std::make_unique<juce::ResizableCornerComponent>(this, &resizeLimits);
    addAndMakeVisible(*resizer);

    proc.refreshPresetCatalog();
    captureCompareBaseline();
    syncAllControlsFromProcessor();
    updateBypassVisualState();
    refreshLcdDisplay();
    layoutForPage();

    startTimerHz(Metrics::kTelemetryTimerHz);
  }

  std::function<void()> onOpenNoteRange;
  std::function<void()> onOpenCCDialog;
  std::function<void()> onOpenMidiEffects;
  std::function<void()> onTogglePopOut;

  void setPoppedOut(bool popped) {
    header.popOutBtn.setButtonText(popped ? "DOCK" : "POPOUT");
    if (resizer != nullptr)
      resizer->setVisible(!popped && !minimized);
  }

  juce::Rectangle<int> getMidiButtonScreenBounds() const {
    return header.midiBtn.getScreenBounds();
  }

  void showMidiRoutingDialog() {
    auto *dlg = new SynthMidiSetupDialog(
        slotRef, chainIndex, true /*isFm*/,
        [this] { if (onOpenNoteRange) onOpenNoteRange(); },
        [this] { if (onOpenCCDialog) onOpenCCDialog(); },
        [this] { if (onOpenMidiEffects) onOpenMidiEffects(); });
    dlg->setSize(520, 440);
    auto &box = juce::CallOutBox::launchAsynchronously(
        std::unique_ptr<juce::Component>(dlg),
        header.midiBtn.getScreenBounds(),
        this);
    box.setDismissalMouseClicksAreAlwaysConsumed(true);
  }

  ~FmSynthComponent() override {
    stopTimer();
    if (compareActive && preCompareState.isObject())
      proc.applyState(preCompareState, true);
  }

  void paint(juce::Graphics &g) override {
    const auto bounds = getLocalBounds().toFloat();
    g.setColour(ThemeManager::get(Theme::Role::background));
    g.fillRoundedRectangle(bounds, 6.0f);
    g.setColour(ThemeManager::get(Theme::Role::borderStrong));
    g.drawRoundedRectangle(bounds.reduced(0.5f), 6.0f, 1.2f);
  }

  void resized() override {
    using namespace FanfareFm::Ui::Metrics;
    if (!applyingHostBounds && resizer != nullptr && resizer->isMouseButtonDown())
      userDraggedCorner = true;

    auto area = getLocalBounds().reduced(kOuterPadding);

    header.setBounds(area.removeFromTop(kHeaderHeight));
    area.removeFromTop(kSectionGap);

    auto toolbar = area.removeFromTop(kToolbarHeight);
    pageSwitch.setBounds(toolbar.removeFromLeft(kPageSwitchWidth));
    toolbar.removeFromLeft(2 * kSectionGap);
    modeBox.setBounds(toolbar.removeFromLeft(kModeBoxWidth));
    area.removeFromTop(kSectionGap);

    if (!showEditPage) {
      playPage.setBounds(area);
    } else {
      const int rightW = juce::jlimit(
          kRightDeckMinWidth, kRightDeckMaxWidth,
          static_cast<int>(area.getWidth() * kRightDeckWidthRatio));
      rightDeck.setBounds(area.removeFromRight(rightW));
      area.removeFromRight(kSectionGap);

      const int nOps = proc.uiNumOps();
      auto stripRow = area.removeFromTop(kStripHeight);
      const int stripW = (stripRow.getWidth() - (nOps - 1) * kStripGap) / nOps;
      int curX = stripRow.getX();
      for (int i = 0; i < nOps; ++i) {
        const int w = (i == nOps - 1) ? (stripRow.getRight() - curX) : stripW;
        operatorStrips[(size_t)i]->setBounds(curX, stripRow.getY(), w, stripRow.getHeight());
        curX += w + kStripGap;
      }
      area.removeFromTop(kSectionGap);

      for (auto &card : operatorCards)
        card->setBounds(area);
    }

    if (resizer != nullptr)
      resizer->setBounds(getWidth() - 16, getHeight() - 16, 15, 15);
  }

private:
  void commitPatchFromUi(bool fromMacro = false) {
    if (compareActive)
      exitCompareKeepCurrent();
    proc.commitUiPatch();
    proc.markDirty();
    rightDeck.syncFromProcessor();
    for (auto &op : operatorCards)
      if (op && !op->anyDragging())
        op->syncFromProcessor();
    for (auto &strip : operatorStrips)
      if (strip)
        strip->repaint();
    if (!fromMacro)
      playPage.resetRelativeMacros();
    playPage.syncFromProcessor();
    lastSyncedHash = computeEngineSnapshotHash();
    refreshLcdDisplay();
  }

  void selectOperator(int displayOp) {
    selectedOp = displayOp;
    layoutForPage();
  }

  void layoutForPage() {
    const int nOps = proc.uiNumOps();
    laidOutOps = nOps;
    selectedOp = juce::jlimit(1, nOps, selectedOp);
    playPage.setVisible(!showEditPage);
    rightDeck.setVisible(showEditPage);
    modeBox.setVisible(showEditPage);
    for (int d = 0; d < 6; ++d) {
      const bool inMode = (d + 1) <= nOps;
      operatorStrips[(size_t)d]->setVisible(showEditPage && inMode);
      operatorStrips[(size_t)d]->setSelected(d + 1 == selectedOp);
      operatorCards[(size_t)d]->setVisible(showEditPage && d + 1 == selectedOp);
    }
    rightDeck.setSelectedOperator(selectedOp);
    resized();
    repaint();
  }

  void handleTelemetryHover(const juce::String &text) override {
    if (!isControlDragging) {
      focusedTelemetry = text;
      transientStatus.clear();
      transientError = false;
      refreshLcdDisplay();
    }
  }

  void handleTelemetryTouch(const juce::String &text, bool dragging,
                            bool fineGear) override {
    if (compareActive && dragging)
      exitCompareKeepCurrent();
    focusedTelemetry = text;
    isControlDragging = dragging;
    isFineGear = dragging && fineGear;
    transientStatus.clear();
    transientError = false;
    refreshLcdDisplay();
  }

  void handleTelemetryEdited(const juce::String &text) override {
    if (compareActive)
      exitCompareKeepCurrent();
    focusedTelemetry = text;
    transientStatus.clear();
    transientError = false;
    refreshLcdDisplay();
  }

  bool anyWidgetDragging() const noexcept {
    if (isControlDragging || rightDeck.anyDragging())
      return true;
    for (const auto &op : operatorCards)
      if (op && op->anyDragging())
        return true;
    return false;
  }

  uint64_t computeEngineSnapshotHash() const noexcept {
    uint64_t h = 14695981039346656037ULL;
    const auto &p = proc.uiPatch();
    for (int i = 0; i < FanfareFm::kPatchSize; ++i) {
      h ^= static_cast<uint64_t>(p.d[i]);
      h *= 1099511628211ULL;
    }
    for (int i = 0; i < FmSynthProcessor::kNumFmFx; ++i) {
      const uint64_t fxQ =
          static_cast<uint64_t>(std::lround(proc.getFx(i) * 1000.0f));
      h ^= fxQ + static_cast<uint64_t>(i * 131);
      h *= 1099511628211ULL;
    }
    const uint64_t volQ =
        static_cast<uint64_t>(std::lround(proc.getVolume() * 1000.0f));
    h ^= (volQ + static_cast<uint64_t>(proc.getMode() << 16));
    h *= 1099511628211ULL;
    return h;
  }

  void syncAllControlsFromProcessor() {
    modeBox.setSelectedId(proc.getMode() + 1, juce::dontSendNotification);
    for (auto &op : operatorCards)
      if (op)
        op->syncFromProcessor();
    for (auto &strip : operatorStrips)
      if (strip)
        strip->repaint();
    rightDeck.syncFromProcessor();
    header.syncEnableButton();
    playPage.resetRelativeMacros();
    playPage.syncFromProcessor();
    if (proc.uiNumOps() != laidOutOps)
      layoutForPage();
    lastSyncedHash = computeEngineSnapshotHash();
  }

  void updateBypassVisualState() {
    const float bodyAlpha = proc.enabled.load() ? 1.0f : 0.78f;
    modeBox.setAlpha(bodyAlpha);
    rightDeck.setAlpha(bodyAlpha);
    playPage.setAlpha(bodyAlpha);
    for (auto &strip : operatorStrips)
      if (strip)
        strip->setAlpha(bodyAlpha);
    for (auto &op : operatorCards)
      if (op)
        op->setAlpha(bodyAlpha);
  }

  juce::String formatActiveFxSummary() const {
    juce::StringArray active;
    if (proc.getFx(FmSynthProcessor::fxChoMix) >= 0.02f) {
      const int mode =
          static_cast<int>(std::lround(proc.getFx(FmSynthProcessor::fxChoMode)));
      active.add(mode <= 0 ? "CHO I" : (mode == 1 ? "CHO II" : "CHO I+II"));
    }
    if (proc.getFx(FmSynthProcessor::fxDlyMix) >= 0.02f)
      active.add("DLY");
    if (proc.getFx(FmSynthProcessor::fxRevMix) >= 0.02f) {
      const int revType =
          static_cast<int>(std::lround(proc.getFx(FmSynthProcessor::fxRevType)));
      active.add(revType <= 0 ? "ROOM" : (revType == 1 ? "PLATE" : "HALL"));
    }
    return active.isEmpty() ? juce::String("DRY") : active.joinIntoString(" + ");
  }

  void refreshLcdDisplay() {
    const juce::String curName = proc.getCurrentPresetName();
    const int curIdx = proc.getCurrentPresetIndex();
    const int displayNum = curIdx >= 0 ? (curIdx + 1) : 0;
    const juce::String srcTag = proc.getCurrentPresetProvenance();

    header.lcd.setPatchDisplay(displayNum, FanfareFm::fmModeName(proc.uiMode()),
                               curName, proc.isPresetDirty(), srcTag);

    if (!proc.enabled.load()) {
      header.lcd.setTelemetryText("BYPASSED - click SYNTH: OFF to enable", false,
                                  false, true);
      return;
    }

    if (compareActive) {
      header.lcd.setTelemetryText("COMPARE: AUDITIONING UNEDITED PATCH", false,
                                  false, true);
      return;
    }

    if (transientStatus.isNotEmpty()) {
      header.lcd.setTelemetryText(transientStatus, false, transientError, false);
      return;
    }

    if (focusedTelemetry.isNotEmpty()) {
      header.lcd.setTelemetryText(focusedTelemetry, isFineGear, false, false);
      return;
    }

    const juce::String catName = proc.getCurrentPresetCategory();
    const juce::String algPart =
        "ALG " + juce::String(proc.uiEffectiveAlg() + 1).paddedLeft('0', 2);
    const juce::String summary =
        (catName.isNotEmpty() ? (catName + "  |  ") : juce::String()) +
        algPart + "  |  " + formatActiveFxSummary();
    header.lcd.setTelemetryText(summary, false, false, false);
  }

  void captureCompareBaseline() {
    compareBaselineState = proc.getState();
    compareActive = false;
    header.patchBtn.setToggleState(false, juce::dontSendNotification);
  }

  void exitCompareKeepCurrent() {
    compareActive = false;
    header.patchBtn.setToggleState(false, juce::dontSendNotification);
  }

  void toggleCompareMode() {
    if (!compareActive) {
      if (!compareBaselineState.isObject())
        return;
      preCompareState = proc.getState();
      proc.applyState(compareBaselineState, true);
      compareActive = true;
      header.patchBtn.setToggleState(true, juce::dontSendNotification);
    } else {
      if (preCompareState.isObject())
        proc.applyState(preCompareState, true);
      compareActive = false;
      header.patchBtn.setToggleState(false, juce::dontSendNotification);
    }
    syncAllControlsFromProcessor();
    refreshLcdDisplay();
  }

  void loadInitVoice() {
    if (compareActive)
      exitCompareKeepCurrent();
    FanfareFm::FmPatch p;
    FanfareFm::initPatch(p);
    proc.loadUiPatchRaw(p);
    proc.setFx(FmSynthProcessor::fxChoMix, 0.0f);
    proc.setFx(FmSynthProcessor::fxDlyMix, 0.0f);
    proc.setFx(FmSynthProcessor::fxRevMix, 0.0f);
    proc.setPresetMetadata("INIT VOICE", false, "INIT", "Init", -1);
    captureCompareBaseline();
    transientStatus = "Loaded clean dry Init Voice";
    transientError = false;
    syncAllControlsFromProcessor();
    refreshLcdDisplay();
  }

  void stepPreset(int delta) {
    if (compareActive)
      exitCompareKeepCurrent();
    const auto &cat = proc.getPresetCatalog();
    if (cat.empty())
      return;
    const int total = static_cast<int>(cat.size());
    int idx = proc.getCurrentPresetIndex();
    if (idx < 0 || idx >= total)
      idx = (delta >= 0) ? 0 : (total - 1);
    else
      idx = (idx + delta + total) % total;
    proc.loadPresetAtIndex(idx);
    captureCompareBaseline();
    focusedTelemetry.clear();
    transientStatus.clear();
    syncAllControlsFromProcessor();
    refreshLcdDisplay();
  }

  void loadCatalogPreset(int catalogIndex) {
    const auto &catalog = proc.getPresetCatalog();
    if (catalogIndex < 0 || catalogIndex >= static_cast<int>(catalog.size()))
      return;
    if (compareActive)
      exitCompareKeepCurrent();
    proc.loadPresetAtIndex(catalogIndex);
    captureCompareBaseline();
    focusedTelemetry.clear();
    transientStatus.clear();
    syncAllControlsFromProcessor();
    refreshLcdDisplay();
  }

  void showPresetBrowserMenu() {
    proc.refreshPresetCatalog();
    const auto &cat = proc.getPresetCatalog();
    const int activeIndex = proc.getCurrentPresetIndex();
    juce::PopupMenu menu;

    bool addedUserSep = false;
    for (const auto &catName : FanfareFm::Ui::orderedPresetCategories(cat)) {
      juce::PopupMenu sub;
      bool hasActive = false;
      int itemCount = 0;
      for (size_t i = 0; i < cat.size(); ++i) {
        if (cat[i].category != catName)
          continue;
        ++itemCount;
        const bool isCurrent = (static_cast<int>(i) == activeIndex);
        hasActive = hasActive || isCurrent;

        juce::String itemLabel = cat[i].name;
        if (cat[i].isImported) {
          itemLabel =
              juce::String(itemCount).paddedLeft('0', 2) + ". " + cat[i].name;
        } else if (!cat[i].isUser && cat[i].provenance.isNotEmpty()) {
          itemLabel += "   [" + cat[i].provenance + "]";
        }
        sub.addItem(static_cast<int>(i) + 1, itemLabel, true, isCurrent);
      }
      if (itemCount == 0)
        continue;

      juce::String menuLabel =
          (catName == "Imported Sysex" && activeSysexBankTitle.isNotEmpty())
              ? ("Imported SysEx: " + activeSysexBankTitle)
              : (catName + "  (" + juce::String(itemCount) + ")");
      menu.addSubMenu(menuLabel, sub, true, nullptr, hasActive);

      if (catName == FanfareFm::Ui::kUserPresetCategory && !addedUserSep) {
        menu.addSeparator();
        addedUserSep = true;
      }
    }

    juce::Component::SafePointer<FmSynthComponent> safeThis(this);
    menu.showMenuAsync(
        juce::PopupMenu::Options().withTargetComponent(&header.lcd),
        [safeThis](int res) {
          if (safeThis != nullptr && res > 0)
            safeThis->loadCatalogPreset(res - 1);
        });
  }
  void promptSavePreset() {
    juce::Component::SafePointer<FmSynthComponent> safeThis(this);
    auto *w = new juce::AlertWindow("Save Poloshirt FM Preset", "Preset name:",
                                    juce::MessageBoxIconType::NoIcon, this);
    w->addTextEditor("name", proc.getCurrentPresetName());
    w->addButton("Save", 1, juce::KeyPress(juce::KeyPress::returnKey));
    w->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    w->enterModalState(
        true, juce::ModalCallbackFunction::create([safeThis, w](int r) {
          const juce::String name = w->getTextEditorContents("name").trim();
          delete w;
          if (safeThis == nullptr || r != 1 || name.isEmpty())
            return;
          if (safeThis->proc.saveUserPreset(name)) {
            safeThis->transientStatus = "Saved user preset '" + name + "'";
            safeThis->transientError = false;
            safeThis->proc.refreshPresetCatalog();
            safeThis->captureCompareBaseline();
          } else {
            safeThis->transientStatus = "Could not write preset file";
            safeThis->transientError = true;
          }
          safeThis->refreshLcdDisplay();
        }));
  }

  void promptDeletePreset() {
    auto dir = FmSynthProcessor::userPresetDir();
    auto files = dir.findChildFiles(juce::File::findFiles, false, "*.json");
    const juce::String target =
        juce::File::createLegalFileName(proc.getCurrentPresetName());
    for (const auto &f : files) {
      if (f.getFileNameWithoutExtension().equalsIgnoreCase(target)) {
        f.deleteFile();
        transientStatus = "Deleted user preset '" + proc.getCurrentPresetName() + "'";
        transientError = false;
        proc.setPresetDirty(true);
        proc.refreshPresetCatalog();
        refreshLcdDisplay();
        return;
      }
    }
    transientStatus = "Active patch is a built-in library voice (cannot delete)";
    transientError = true;
    refreshLcdDisplay();
  }

  static bool isBuiltInFactoryBankFile(const juce::File &f) {
    const juce::String stem = f.getFileNameWithoutExtension();
    if (stem.startsWithIgnoreCase("ROM1") || stem.startsWithIgnoreCase("ROM2") ||
        stem.startsWithIgnoreCase("ROM3") || stem.startsWithIgnoreCase("ROM4"))
      return true;
    if (stem.startsWithIgnoreCase("dx100_dx7_") ||
        stem.startsWithIgnoreCase("tx81z_"))
      return true;
    return false;
  }

  static std::vector<juce::File> findExternalSysexBanks() {
    std::vector<juce::File> out;
    juce::Array<juce::File> roots;
    roots.add(juce::File::getSpecialLocation(juce::File::currentExecutableFile)
                  .getParentDirectory()
                  .getChildFile("fm-sysex"));
    roots.add(juce::File::getCurrentWorkingDirectory().getChildFile("fm-sysex"));
    roots.add(
        FmSynthProcessor::userPresetDir().getParentDirectory().getChildFile(
            "fm-sysex"));

    for (const auto &r : roots) {
      if (!r.isDirectory())
        continue;
      auto files = r.findChildFiles(juce::File::findFiles, true, "*.syx;*.SYX");
      for (const auto &f : files) {
        if (isBuiltInFactoryBankFile(f))
          continue;
        juce::FileInputStream fis(f);
        uint8_t h[6] = {0, 0, 0, 0, 0, 0};
        if (fis.read(h, 6) == 6 && h[0] == 0xF0 && h[1] == 0x43 &&
            (h[3] == 0x09 || h[3] == 0x00))
          out.push_back(f);
      }
      if (!out.empty())
        break;
    }

    std::sort(out.begin(), out.end(),
              [](const juce::File &a, const juce::File &b) {
                return a.getFullPathName().compareIgnoreCase(
                           b.getFullPathName()) < 0;
              });
    return out;
  }

  void loadSysexBankFile(const juce::File &f) {
    juce::String err;
    const int count = proc.importSysexFile(f, err);
    if (count > 0) {
      if (compareActive)
        exitCompareKeepCurrent();
      activeSysexBankTitle = f.getFileNameWithoutExtension();
      proc.refreshPresetCatalog();
      proc.loadImportedPatch(0);
      proc.setPresetDirty(false);
      captureCompareBaseline();
      transientStatus = "Imported " + juce::String(count) + " voice(s) from " +
                        f.getFileName();
      transientError = false;
      syncAllControlsFromProcessor();
    } else {
      transientStatus = "SysEx load failed: " + err;
      transientError = true;
    }
    refreshLcdDisplay();
  }

  static constexpr int kMenuImportSyx = 1;
  static constexpr int kMenuExportSyx = 2;
  static constexpr int kMenuCompare = 10;
  static constexpr int kMenuInit = 11;
  static constexpr int kMenuSave = 12;
  static constexpr int kMenuDelete = 13;
  static constexpr int kMenuCustomBankBase = 1000;
  static constexpr int kMenuImportedVoiceBase = 5000;

  void showPatchMenu() {
    const auto customBanks = findExternalSysexBanks();
    juce::PopupMenu menu;

    menu.addItem(kMenuCompare, "Compare with original patch", true, compareActive);
    menu.addItem(kMenuInit, "Init voice");
    menu.addItem(kMenuSave, "Save as user preset...");
    menu.addItem(kMenuDelete, "Delete user preset");
    menu.addSeparator();

    const auto &imported = proc.getImportedBank();
    if (!imported.empty()) {
      juce::PopupMenu activeSub;
      for (size_t i = 0; i < imported.size(); ++i) {
        activeSub.addItem(
            kMenuImportedVoiceBase + static_cast<int>(i),
            juce::String(static_cast<int>(i) + 1).paddedLeft('0', 2) + ". " +
                imported[i].name,
            true,
            proc.getCurrentPresetProvenance() == "SYX" &&
                imported[i].name == proc.getCurrentPresetName());
      }
      menu.addSubMenu(
          activeSysexBankTitle.isNotEmpty()
              ? ("Imported bank: " + activeSysexBankTitle)
              : ("Imported SysEx bank (" + juce::String(imported.size()) + " voices)"),
          activeSub, true, nullptr, true);
    }

    if (!customBanks.empty()) {
      juce::PopupMenu customSub;
      for (size_t i = 0; i < customBanks.size(); ++i)
        customSub.addItem(kMenuCustomBankBase + static_cast<int>(i),
                          customBanks[i].getFileName(), true,
                          customBanks[i].getFileNameWithoutExtension() ==
                              activeSysexBankTitle);
      menu.addSubMenu("Custom banks in fm-sysex/", customSub);
    }

    menu.addItem(kMenuImportSyx, "Import .syx bank or patch...");
    menu.addItem(kMenuExportSyx, "Export current patch as .syx...");

    juce::Component::SafePointer<FmSynthComponent> safeThis(this);
    menu.showMenuAsync(
        juce::PopupMenu::Options().withTargetComponent(&header.patchBtn),
        [safeThis, customBanks](int r) {
          if (safeThis != nullptr && r != 0)
            safeThis->handlePatchMenuResult(r, customBanks);
        });
  }

  void handlePatchMenuResult(int r, const std::vector<juce::File> &customBanks) {
    switch (r) {
    case kMenuCompare: toggleCompareMode(); return;
    case kMenuInit: loadInitVoice(); return;
    case kMenuSave: promptSavePreset(); return;
    case kMenuDelete: promptDeletePreset(); return;
    case kMenuImportSyx: importSysexFromDisk(); return;
    case kMenuExportSyx: exportCurrentPatchSysex(); return;
    default: break;
    }

    if (r >= kMenuImportedVoiceBase) {
      const int voiceIdx = r - kMenuImportedVoiceBase;
      if (voiceIdx >= 0 && voiceIdx < static_cast<int>(proc.getImportedBank().size())) {
        if (compareActive)
          exitCompareKeepCurrent();
        proc.loadImportedPatch(voiceIdx);
        proc.setPresetDirty(false);
        captureCompareBaseline();
        syncAllControlsFromProcessor();
        refreshLcdDisplay();
      }
    } else if (r >= kMenuCustomBankBase &&
               static_cast<size_t>(r - kMenuCustomBankBase) < customBanks.size()) {
      loadSysexBankFile(customBanks[static_cast<size_t>(r - kMenuCustomBankBase)]);
    }
  }
  void importSysexFromDisk() {
    juce::Component::SafePointer<FmSynthComponent> safeThis(this);
    auto chooser = std::make_shared<juce::FileChooser>(
        "Import DX7 SysEx Bank or Patch", juce::File(),
        "*.syx;*.SYX;*.sysex;*.bin");
    chooser->launchAsync(juce::FileBrowserComponent::openMode |
                             juce::FileBrowserComponent::canSelectFiles,
                         [safeThis, chooser](const juce::FileChooser &fc) {
                           if (safeThis == nullptr)
                             return;
                           const auto f = fc.getResult();
                           if (f != juce::File())
                             safeThis->loadSysexBankFile(f);
                         });
  }

  void exportCurrentPatchSysex() {
    juce::Component::SafePointer<FmSynthComponent> safeThis(this);
    const auto defaultName =
        juce::File::createLegalFileName(proc.getCurrentPresetName()) + ".syx";
    auto chooser = std::make_shared<juce::FileChooser>(
        "Export Single Voice DX7 SysEx",
        juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
            .getChildFile(defaultName),
        "*.syx");
    chooser->launchAsync(
        juce::FileBrowserComponent::saveMode |
            juce::FileBrowserComponent::canSelectFiles |
            juce::FileBrowserComponent::warnAboutOverwriting,
        [safeThis, chooser](const juce::FileChooser &fc) {
          if (safeThis == nullptr)
            return;
          const auto f = fc.getResult();
          if (f == juce::File())
            return;
          uint8_t raw[FanfareFm::kSingleSysexSize];
          FanfareFm::packSingleSysex(safeThis->proc.uiPatch(), raw);
          if (f.replaceWithData(raw, FanfareFm::kSingleSysexSize)) {
            safeThis->transientStatus = "Exported '" + f.getFileName() + "'";
            safeThis->transientError = false;
          } else {
            safeThis->transientStatus = "Could not write .syx file";
            safeThis->transientError = true;
          }
          safeThis->refreshLcdDisplay();
        });
  }

  void timerCallback() override {
    header.updateMeterTelemetry(proc.getOutputPeakL(), proc.getOutputPeakR(),
                                proc.getActiveVoices(),
                                proc.uiPolyphony());

    if (proc.syncFromAudio() && !anyWidgetDragging()) {
      syncAllControlsFromProcessor();
    } else if (!anyWidgetDragging()) {
      const uint64_t nowHash = computeEngineSnapshotHash();
      if (nowHash != lastSyncedHash)
        syncAllControlsFromProcessor();
    }
  }

  RackSlot &slotRef;
  int chainIndex = 0;
  FmSynthProcessor &proc;
  std::function<void()> closeCallback;

  FanfareFm::Ui::FmHeaderBar header;
  juce::ComboBox modeBox;
  std::array<std::unique_ptr<FanfareFm::Ui::FmOperatorStrip>, 6> operatorStrips;
  std::array<std::unique_ptr<FanfareFm::Ui::FmOperatorCard>, 6> operatorCards;
  FanfareFm::Ui::FmRightDeck rightDeck;
  FanfareFm::Ui::FmPlayPage playPage;
  FanfareFm::Ui::FmSegmentedSwitch pageSwitch;

  static constexpr int kPagePlay = 0;
  static constexpr int kPageEdit = 1;
  bool showEditPage = false;
  int selectedOp = 1;
  int laidOutOps = 0;

  juce::ComponentBoundsConstrainer resizeLimits;
  std::unique_ptr<juce::ResizableCornerComponent> resizer;

  juce::var compareBaselineState;
  juce::var preCompareState;
  bool compareActive = false;
  bool userDraggedCorner = false;
  bool applyingHostBounds = false;
  bool minimized = false;
  int opacityStep = 0;
  bool isControlDragging = false;
  bool isFineGear = false;
  bool transientError = false;

  uint64_t lastSyncedHash = 0;
  juce::String focusedTelemetry;
  juce::String transientStatus;
  juce::String activeSysexBankTitle;

  Fanfare::OverlayDragger overlayDragger;

  JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(FmSynthComponent)
};
