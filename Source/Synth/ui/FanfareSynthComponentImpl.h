#pragma once

#include <JuceHeader.h>
#include <array>
#include <cmath>
#include <functional>
#include <vector>
#include "../../BoutiqueLookAndFeel.h"
#include "../../FanfareConstants.h"
#include "../../I18n.h"
#include "../../MidiLearnBus.h"
#include "../../RackSlot.h"
#include "../../SynthMidiSetupDialog.h"
#include "../../ThemeManager.h"
#include "../FanfareSynthProcessorImpl.h"
#include "../SoundFont/ui/QuadraBrushedMetalData.h"
#include "../SynthConstants.h"
#include "../SynthParams.h"
#include "HairsprayEditView.h"
#include "HairsprayPerformView.h"
#include "HairsprayPresetSidebar.h"
#include "HairsprayUiPrimitives.h"
#include "SynthControlCallbacks.h"

class FanfareSynthComponent : public juce::Component,
                              private FanfareSynth::Ui::SynthTelemetrySink,
                              private juce::Timer {
public:
  static juce::Rectangle<int>
  computeOverlayBoundsForHost(juce::Rectangle<int> hostBounds) noexcept {
    const int availW = juce::jmax(320, hostBounds.getWidth() - 24);
    const int availH = juce::jmax(280, hostBounds.getHeight() - 24);
    const int targetW = juce::jmin(availW, juce::jlimit(960, 1220, (int)(hostBounds.getWidth() * 0.90f)));
    const int targetH = juce::jmin(availH, juce::jlimit(580, 700, (int)(hostBounds.getHeight() * 0.84f)));
    return hostBounds.withSizeKeepingCentre(targetW, targetH);
  }

  void updateForHostBounds(juce::Rectangle<int> hostBounds) {
    if (minimized) {
      const int w = juce::jmin(920, juce::jmax(560, hostBounds.getWidth() - 24));
      const int h = 44;
      applyingHostBounds = true;
      setBounds(hostBounds.getCentreX() - w / 2, hostBounds.getBottom() - h - 28, w, h);
      applyingHostBounds = false;
      return;
    }
    if (userDraggedCorner && getWidth() > 0 && getHeight() > 0) {
      const int maxW = juce::jmax(320, hostBounds.getWidth() - 16);
      const int maxH = juce::jmax(280, hostBounds.getHeight() - 16);
      applyingHostBounds = true;
      setBounds(hostBounds.withSizeKeepingCentre(juce::jmin(getWidth(), maxW),
                                                 juce::jmin(getHeight(), maxH)));
      applyingHostBounds = false;
      return;
    }
    applyingHostBounds = true;
    if (overlayDragger.userMoved && getWidth() > 0 && getHeight() > 0) {
      auto target = computeOverlayBoundsForHost(hostBounds);
      setBounds(getX(), getY(), target.getWidth(), target.getHeight());
      Fanfare::OverlayDragger::clampToParent(*this);
    } else {
      setBounds(computeOverlayBoundsForHost(hostBounds));
    }
    applyingHostBounds = false;
  }

  void mouseDown(const juce::MouseEvent &e) override {
    if (patchLcdRect.contains(e.getPosition())) {
      showPresetBrowserMenu();
      return;
    }
    overlayDragger.beginDrag(*this, e, 44);
  }
  void mouseDrag(const juce::MouseEvent &e) override { overlayDragger.continueDrag(*this, e); }
  void mouseUp(const juce::MouseEvent &) override { overlayDragger.endDrag(); }

  FanfareSynthComponent(RackSlot &slot, std::function<void()> onClose,
                        int chainIdx = 0)
      : slotRef(slot), chainIndex(juce::jlimit(0, 3, chainIdx)),
        synth(slot.getSynth(chainIndex)), closeCallback(std::move(onClose)),
        editView(synth, *this), performView(synth, *this) {
    using namespace FanfareSynth;

    brushedMetalBg = juce::ImageFileFormat::loadFrom(
        QuadraBrushedMetalData::kMetalJpg, QuadraBrushedMetalData::kMetalJpgSize);

    initHeaderControls();

    sidebar.onLoadPreset = [this](int idx) { loadPresetAtIndex(idx); };
    sidebar.onDeleteUserPreset = [this](int idx) { promptDeleteUserPresetAt(idx); };
    addAndMakeVisible(sidebar);
    addAndMakeVisible(editView);
    addAndMakeVisible(performView);

    setViewMode(true /*editMode*/, false /*sidebarOpen*/);

    resizeLimits.setSizeLimits(920, 560, 1480, 900);
    resizer = std::make_unique<juce::ResizableCornerComponent>(this, &resizeLimits);
    addAndMakeVisible(*resizer);

    refreshPresetCatalog();
    captureCompareBaselineFromCurrent();
    syncAllControlsFromProcessor();
    updateBypassVisualState();
    refreshHeaderState();

    startTimerHz(UiMetrics::kTelemetryTimerHz);
  }

  std::function<void()> onOpenNoteRange;
  std::function<void()> onOpenCCDialog;
  std::function<void()> onOpenMidiEffects;
  std::function<void()> onTogglePopOut;

  void setPoppedOut(bool popped) {
    popOutBtn.setButtonText(popped ? TR("DOCK") : TR("POPOUT"));
    if (resizer != nullptr)
      resizer->setVisible(!popped && !minimized);
  }

  juce::Rectangle<int> getMidiButtonScreenBounds() const {
    return midiBtn.getScreenBounds();
  }

  void showMidiRoutingDialog() {
    auto *dlg = new SynthMidiSetupDialog(
        slotRef, chainIndex, false /*isFm*/,
        [this] { if (onOpenNoteRange) onOpenNoteRange(); },
        [this] { if (onOpenCCDialog) onOpenCCDialog(); },
        [this] { if (onOpenMidiEffects) onOpenMidiEffects(); });
    dlg->setSize(520, 440);
    auto &box = juce::CallOutBox::launchAsynchronously(
        std::unique_ptr<juce::Component>(dlg),
        midiBtn.getScreenBounds(),
        this);
    box.setDismissalMouseClicksAreAlwaysConsumed(true);
  }

  ~FanfareSynthComponent() override {
    stopTimer();
    if (compareActive && preCompareWorkingState.isObject())
      synth.applyState(preCompareWorkingState, true);
    Fanfare::MidiLearnBus::getInstance().disarmIfOwner(this);
  }

  void paint(juce::Graphics &g) override {
    using namespace FanfareSynth::Ui;
    auto bounds = getLocalBounds().toFloat();
    const bool dark = ThemeManager::getInstance().active().dark;

    // Quadra-matched brushed metal chassis background
    if (dark && brushedMetalBg.isValid()) {
      g.saveState();
      juce::Path clip;
      clip.addRoundedRectangle(bounds, 8.0f);
      g.reduceClipRegion(clip);
      g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
      g.drawImage(brushedMetalBg, bounds, juce::RectanglePlacement::fillDestination);
      juce::ColourGradient vignette(juce::Colour(0x2E06080C), bounds.getX(), bounds.getY(),
                                    juce::Colour(0x7406080C), bounds.getX(), bounds.getBottom(), false);
      g.setGradientFill(vignette);
      g.fillRect(bounds);
      g.restoreState();
    } else {
      g.setColour(ThemeManager::get(Theme::Role::background));
      g.fillRoundedRectangle(bounds, 8.0f);
    }

    // Quadra-matched top amber accent bar
    g.setColour(HairsprayStyle::kAmber.withAlpha(0.88f));
    g.fillRoundedRectangle(bounds.withHeight(3.0f), 2.0f);

    // Header bar background
    auto hdr = getLocalBounds().withHeight(42).withTrimmedTop(3).toFloat();
    g.setColour(juce::Colour(0xE014151A));
    g.fillRect(hdr);
    g.setColour(juce::Colour(0xFF2B2C35));
    g.drawHorizontalLine((int)hdr.getBottom(), 0.0f, (float)getWidth());

    // Brand title + slot pill
    g.setColour(HairsprayStyle::kTextBright);
    g.setFont(BoutiqueLookAndFeel::condensedFont(14.5f, 0.10f));
    g.drawText("HAIRSPRAY", brandRect, juce::Justification::centredLeft, false);

    g.setColour(juce::Colour(0xFF23242C));
    g.fillRoundedRectangle(slotPillRect.toFloat(), 3.0f);
    g.setColour(juce::Colour(0xFFB4B0A8));
    g.setFont(BoutiqueLookAndFeel::monoFont(10.0f, true));
    g.drawText("S" + juce::String(chainIndex + 1), slotPillRect,
               juce::Justification::centred, false);

    // Inline master VOL label
    g.setColour(HairsprayStyle::kTextDim);
    g.setFont(BoutiqueLookAndFeel::monoFont(9.5f, false));
    g.drawText("VOL", volLabelRect, juce::Justification::centredRight, false);

    // Patch selector LCD pill
    {
      auto r = patchLcdRect.toFloat();
      g.setColour(HairsprayStyle::kInsetBg);
      g.fillRoundedRectangle(r, 4.5f);
      g.setColour(transientStatusError.isNotEmpty()
                      ? juce::Colour(0xFFE05252)
                      : juce::Colour(0xFF282934));
      g.drawRoundedRectangle(r, 4.5f, 1.0f);

      auto inner = patchLcdRect.reduced(22, 0);
      if (synth.isPresetDirty()) {
        auto modR = inner.removeFromRight(28);
        g.setColour(HairsprayStyle::kAmber);
        g.setFont(BoutiqueLookAndFeel::monoFont(9.0f, true));
        g.drawText("MOD", modR, juce::Justification::centred, false);
      }

      const juce::String curName = synth.getCurrentPresetName();
      const int idx = findPresetIndexByName(curName);
      const juce::String label =
          transientStatusError.isNotEmpty()
              ? transientStatusError
              : ((idx >= 0 ? (juce::String(idx + 1).paddedLeft('0', 3) + " · ") : "") +
                 curName);
      g.setColour(transientStatusError.isNotEmpty()
                      ? juce::Colour(0xFFFF7A7A)
                      : HairsprayStyle::kAmberSoft);
      g.setFont(BoutiqueLookAndFeel::monoFont(11.0f, false));
      g.drawText(label, inner, juce::Justification::centred, true);
    }

    // 16 Voice Activity LEDs (2x8 grid) + count
    {
      const int voices = synth.getActiveVoiceCount();
      const int x0 = voiceLedRect.getX();
      const int y0 = voiceLedRect.getCentreY() - 6;
      for (int i = 0; i < 16; ++i) {
        const int col = i % 8;
        const int row = i / 8;
        const bool lit = i < voices;
        const float lx = (float)(x0 + col * 7);
        const float ly = (float)(y0 + row * 7);
        g.setColour(lit ? juce::Colour(0xFFFF9A40) : juce::Colour(0xFF292830));
        g.fillEllipse(lx, ly, 4.5f, 4.5f);
      }
      g.setColour(HairsprayStyle::kTextMuted);
      g.setFont(BoutiqueLookAndFeel::monoFont(10.0f, false));
      g.drawText(juce::String(voices) + "/16", voiceCountRect,
                 juce::Justification::centredLeft, false);
    }

    // Outer frame border
    g.setColour(ThemeManager::get(Theme::Role::borderStrong).withAlpha(0.9f));
    g.drawRoundedRectangle(bounds.reduced(0.5f), 8.0f, 1.2f);
  }

  void resized() override {
    if (!applyingHostBounds && resizer != nullptr && resizer->isMouseButtonDown())
      userDraggedCorner = true;

    auto area = getLocalBounds();
    auto hdr = area.removeFromTop(42).withTrimmedTop(3).reduced(8, 5);

    // Left cluster: Presets, Brand, Slot, VOL slider, Patch LCD, Compare, Init, Save
    presetsBtn.setBounds(hdr.removeFromLeft(66));
    hdr.removeFromLeft(6);
    brandRect = hdr.removeFromLeft(78);
    slotPillRect = hdr.removeFromLeft(24).reduced(0, 4);
    hdr.removeFromLeft(6);

    volLabelRect = hdr.removeFromLeft(22);
    hdr.removeFromLeft(3);
    masterVolSlider.setBounds(hdr.removeFromLeft(66));
    hdr.removeFromLeft(8);

    // Right cluster: Window controls (Popout, X) + Instrument controls (ON, MIDI, Voices)
    closeBtn.setBounds(hdr.removeFromRight(24));
    hdr.removeFromRight(4);
    popOutBtn.setBounds(hdr.removeFromRight(56));
    hdr.removeFromRight(10);

    powerBtn.setBounds(hdr.removeFromRight(36));
    hdr.removeFromRight(4);
    midiBtn.setBounds(hdr.removeFromRight(42));
    hdr.removeFromRight(6);
    voiceCountRect = hdr.removeFromRight(30);
    voiceLedRect = hdr.removeFromRight(58);
    hdr.removeFromRight(8);

    // Patch selector + Compare / Init / Save on remaining left
    const int patchW = juce::jlimit(148, 210, hdr.getWidth() / 3);
    patchLcdRect = hdr.removeFromLeft(patchW);
    prevBtn.setBounds(patchLcdRect.getX() + 1, patchLcdRect.getY() + 1, 20, patchLcdRect.getHeight() - 2);
    nextBtn.setBounds(patchLcdRect.getRight() - 21, patchLcdRect.getY() + 1, 20, patchLcdRect.getHeight() - 2);
    hdr.removeFromLeft(5);

    compareBtn.setBounds(hdr.removeFromLeft(62));
    hdr.removeFromLeft(4);
    initBtn.setBounds(hdr.removeFromLeft(38));
    hdr.removeFromLeft(4);
    saveBtn.setBounds(hdr.removeFromLeft(48));
    hdr.removeFromLeft(6);

    // Center mode segmented pill in remaining space
    const int modeW = juce::jmin(156, juce::jmax(100, hdr.getWidth()));
    modeSeg.setBounds(hdr.withSizeKeepingCentre(modeW, hdr.getHeight()));

    if (minimized) {
      sidebar.setVisible(false);
      editView.setVisible(false);
      performView.setVisible(false);
      return;
    }

    if (sidebarOpen) {
      sidebar.setVisible(true);
      sidebar.setBounds(area.removeFromLeft(226));
    } else {
      sidebar.setVisible(false);
    }

    auto body = area.reduced(8, 7);
    editView.setVisible(editMode);
    performView.setVisible(!editMode);
    if (editMode)
      editView.setBounds(body);
    else
      performView.setBounds(body);

    if (resizer != nullptr)
      resizer->setBounds(getWidth() - 16, getHeight() - 16, 15, 15);
  }

private:
  struct PresetEntry {
    bool isUser = false;
    int factoryIndex = -1;
    juce::File userFile;
    juce::String category;
    juce::String name;
  };

  void initHeaderControls() {
    using namespace FanfareSynth;
    using namespace FanfareSynth::Ui;

    auto styleHdrBtn = [](juce::TextButton &b, const juce::String &txt,
                          const juce::String &tip = {}) {
      b.setButtonText(txt);
      if (tip.isNotEmpty())
        b.setTooltip(tip);
      b.setColour(juce::TextButton::buttonColourId, HairsprayStyle::kBtnBg);
      b.setColour(juce::TextButton::textColourOffId, juce::Colour(0xFFBCB8B0));
    };

    styleHdrBtn(presetsBtn, "Presets >");
    presetsBtn.onClick = [this] {
      sidebarOpen = !sidebarOpen;
      presetsBtn.setButtonText(sidebarOpen ? "< Presets" : "Presets >");
      resized();
    };
    addAndMakeVisible(presetsBtn);

    masterVolSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    masterVolSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    masterVolSlider.setRange(0.0, 1.0, 0.0);
    masterVolSlider.setColour(juce::Slider::trackColourId, HairsprayStyle::kAmber);
    masterVolSlider.setColour(juce::Slider::thumbColourId, HairsprayStyle::kAmber);
    masterVolSlider.setDoubleClickReturnValue(true, 0.80);
    masterVolSlider.onValueChange = [this] {
      if (suppressVolCallback)
        return;
      synth.setParam(ParamId::volume, (float)masterVolSlider.getValue(), true);
      handleParamEdited(ParamId::volume);
    };
    addAndMakeVisible(masterVolSlider);

    styleHdrBtn(prevBtn, "<", TR_ID("tooltip:956621d3", "Previous patch"));
    prevBtn.setColour(juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
    prevBtn.onClick = [this] { stepPreset(-1); };
    addAndMakeVisible(prevBtn);

    styleHdrBtn(nextBtn, ">", TR_ID("tooltip:1dacec02", "Next patch"));
    nextBtn.setColour(juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
    nextBtn.onClick = [this] { stepPreset(1); };
    addAndMakeVisible(nextBtn);

    styleHdrBtn(compareBtn, TR_ID("button:bf1190e7", "COMPARE"),
                TR("Temporarily audition the unedited preset before your tweaks"));
    compareBtn.setClickingTogglesState(true);
    compareBtn.setColour(juce::TextButton::buttonOnColourId, HairsprayStyle::kAmber.withAlpha(0.30f));
    compareBtn.setColour(juce::TextButton::textColourOnId, HairsprayStyle::kAmberSoft);
    compareBtn.onClick = [this] { toggleCompareMode(); };
    addAndMakeVisible(compareBtn);

    styleHdrBtn(initBtn, TR("INIT"),
                TR_ID("tooltip:b068da44", "Reset all parameters to a clean Init Patch"));
    initBtn.onClick = [this] { loadInitPatch(); };
    addAndMakeVisible(initBtn);

    styleHdrBtn(saveBtn, TR("Save"),
                TR_ID("tooltip:a5ef68bb", "Save current patch as a user preset"));
    saveBtn.onClick = [this] { promptSaveUserPreset(); };
    addAndMakeVisible(saveBtn);

    modeSeg.setOptions({{0, TR("PERFORM")}, {1, TR("Edit").toUpperCase()}});
    modeSeg.onChange = [this](int v) {
      setViewMode(v == 1, v == 0);
    };
    addAndMakeVisible(modeSeg);

    styleHdrBtn(midiBtn, TR("MIDI"),
                TR_ID("tooltip:9f24d345", "MIDI Routing & Splits: Note Range, CC Assignments, and MIDI Transformer"));
    midiBtn.onClick = [this] { showMidiRoutingDialog(); };
    addAndMakeVisible(midiBtn);

    styleHdrBtn(powerBtn, TR("ON"),
                TR_ID("tooltip:d432b101", "Enable or bypass the native synth on this rack slot"));
    powerBtn.setClickingTogglesState(true);
    powerBtn.setColour(juce::TextButton::buttonOnColourId, HairsprayStyle::kPowerRed);
    powerBtn.setColour(juce::TextButton::textColourOnId, juce::Colours::white);
    powerBtn.onClick = [this] {
      const bool on = powerBtn.getToggleState();
      synth.enabled.store(on);
      powerBtn.setButtonText(on ? TR("ON") : TR("OFF"));
      updateBypassVisualState();
      repaint();
    };
    addAndMakeVisible(powerBtn);

    styleHdrBtn(popOutBtn, TR("POPOUT"),
                TR_ID("tooltip:49552464", "Pop synth out to a separate window (for a second monitor) or dock back"));
    popOutBtn.onClick = [this] {
      if (onTogglePopOut)
        onTogglePopOut();
    };
    addAndMakeVisible(popOutBtn);

    styleHdrBtn(closeBtn, "X", TR_ID("tooltip:f2e43b7f", "Close synth editor"));
    closeBtn.onClick = [this] {
      if (closeCallback)
        closeCallback();
    };
    addAndMakeVisible(closeBtn);
  }

  void setViewMode(bool isEdit, bool openSidebar) {
    editMode = isEdit;
    sidebarOpen = openSidebar;
    modeSeg.setSelectedValue(editMode ? 1 : 0);
    presetsBtn.setButtonText(sidebarOpen ? "< Presets" : "Presets >");
    resized();
    repaint();
  }

  void syncAllControlsFromProcessor() {
    for (int i = 0; i < FanfareSynth::kNumParams; ++i)
      cachedUiParams[(size_t)i] = synth.getParam(i);

    suppressVolCallback = true;
    masterVolSlider.setValue(synth.getParam(FanfareSynth::ParamId::volume),
                             juce::dontSendNotification);
    suppressVolCallback = false;

    const bool on = synth.enabled.load();
    powerBtn.setToggleState(on, juce::dontSendNotification);
    powerBtn.setButtonText(on ? TR("ON") : TR("OFF"));

    editView.syncFromProcessor();
    performView.syncFromProcessor();
    refreshHeaderState();
  }

  void updateBypassVisualState() {
    const float alpha = synth.enabled.load() ? 1.0f : 0.78f;
    editView.setAlpha(alpha);
    performView.setAlpha(alpha);
  }

  // ===== Telemetry & Context Menu Callbacks ==================================

  void handleParamHovered(int paramIdx) override {
    if (!isDraggingControl)
      focusedParamIdx = paramIdx;
  }

  void handleParamTouchState(int paramIdx, bool dragging,
                             bool fineMode) override {
    if (compareActive && dragging)
      exitCompareKeepCurrent();
    focusedParamIdx = paramIdx;
    isDraggingControl = dragging;
    isFineGearActive = dragging && fineMode;
    transientStatusError.clear();
  }

  void handleParamEdited(int paramIdx) override {
    if (compareActive)
      exitCompareKeepCurrent();
    focusedParamIdx = paramIdx;
    cachedUiParams[(size_t)paramIdx] = synth.getParam(paramIdx);
    refreshHeaderState();
  }

  void showParamContextMenu(int paramIdx, juce::Component *anchor) override {
    using namespace FanfareSynth;
    const auto &d = paramDefs()[(size_t)paramIdx];
    const int currentCC = synth.getCCForParamIndex(paramIdx);
    const int defaultCC = d.defaultCC;
    const bool armedHere =
        Fanfare::MidiLearnBus::getInstance().isArmed() &&
        learningParamIdx == paramIdx;

    juce::PopupMenu menu;
    menu.addSectionHeader(juce::String(d.label) + "  (" +
                          formatParamValue(d, synth.getParam(paramIdx), true) +
                          ")");
    if (d.kind == KindContinuous)
      menu.addItem(1, TR_ID("menu:c408999b", "Enter Exact Value..."));
    menu.addItem(2, "Reset to Default (" + formatParamValue(d, d.def, true) + ")");
    menu.addSeparator();
    menu.addItem(3, armedHere ? "Cancel MIDI Learn" : "MIDI Learn CC...", true, armedHere);
    if (currentCC >= 0)
      menu.addItem(4, TR_ID("menu:93dc4fbe", "Clear CC Mapping (CC ") + juce::String(currentCC) + ")");
    if (defaultCC >= 0 && currentCC != defaultCC)
      menu.addItem(5, "Restore Default CC (CC " + juce::String(defaultCC) + ")");

    juce::Component::SafePointer<FanfareSynthComponent> safeThis(this);
    menu.showMenuAsync(
        juce::PopupMenu::Options().withTargetComponent(anchor),
        [safeThis, paramIdx, defaultCC, armedHere](int result) {
          if (safeThis == nullptr || result == 0)
            return;
          if (result == 1) {
            safeThis->promptExactParamValue(paramIdx);
          } else if (result == 2) {
            const auto &def = FanfareSynth::paramDefs()[(size_t)paramIdx];
            safeThis->synth.setParam(paramIdx, def.def, true);
            safeThis->syncAllControlsFromProcessor();
          } else if (result == 3) {
            if (armedHere) {
              Fanfare::MidiLearnBus::getInstance().disarm();
              safeThis->learningParamIdx = -1;
              return;
            }
            const auto &def = FanfareSynth::paramDefs()[(size_t)paramIdx];
            Fanfare::MidiLearnBus::Target t;
            t.label = "Synth: " + juce::String(def.label);
            t.targetId = "synth." + juce::String(def.id);
            t.onBind = [safeThis, paramIdx](int cc) {
              if (safeThis == nullptr)
                return;
              safeThis->synth.setCCForParamIndex(paramIdx, cc);
              safeThis->slotRef.allowCC(cc);
              safeThis->learningParamIdx = -1;
              safeThis->syncAllControlsFromProcessor();
            };
            safeThis->learningParamIdx = paramIdx;
            Fanfare::MidiLearnBus::getInstance().arm(t, safeThis.getComponent());
          } else if (result == 4) {
            safeThis->synth.setCCForParamIndex(paramIdx, -1);
            safeThis->syncAllControlsFromProcessor();
          } else if (result == 5) {
            safeThis->synth.setCCForParamIndex(paramIdx, defaultCC);
            if (defaultCC >= 0)
              safeThis->slotRef.allowCC(defaultCC);
            safeThis->syncAllControlsFromProcessor();
          }
        });
  }

  void promptExactParamValue(int paramIdx) {
    using namespace FanfareSynth;
    const auto &d = paramDefs()[(size_t)paramIdx];
    juce::Component::SafePointer<FanfareSynthComponent> safeThis(this);
    auto *w = new juce::AlertWindow(
        d.label, TR_ID("menu:c408999b", "Enter Exact Value..."),
        juce::MessageBoxIconType::NoIcon, this);
    w->addTextEditor("val", formatEditableText(d, synth.getParam(paramIdx)));
    w->addButton("OK", 1, juce::KeyPress(juce::KeyPress::returnKey));
    w->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    w->enterModalState(
        true,
        juce::ModalCallbackFunction::create([safeThis, w, paramIdx](int res) {
          const juce::String txt = w->getTextEditorContents("val").trim();
          delete w;
          if (res != 1 || safeThis == nullptr)
            return;
          float parsed = 0.0f;
          if (parseParamText(paramDefs()[(size_t)paramIdx], txt, parsed)) {
            safeThis->synth.setParam(paramIdx, parsed, true);
            safeThis->syncAllControlsFromProcessor();
          }
        }));
  }

  // ===== Live Audio->UI Telemetry Timer ======================================

  void timerCallback() override {
    if (editMode)
      editView.tickAnimations();

    const int voices = synth.getActiveVoiceCount();
    if (voices != lastVoiceCount) {
      lastVoiceCount = voices;
      repaint(voiceLedRect.getUnion(voiceCountRect));
    }

    bool externalChange = false;
    for (int i = 0; i < FanfareSynth::kNumParams; ++i) {
      if (isDraggingControl && i == focusedParamIdx)
        continue;
      const float live = synth.getParam(i);
      if (std::abs(live - cachedUiParams[(size_t)i]) > 1e-5f) {
        cachedUiParams[(size_t)i] = live;
        externalChange = true;
      }
    }

    if (externalChange) {
      syncAllControlsFromProcessor();
    } else if (learningParamIdx >= 0 &&
               !Fanfare::MidiLearnBus::getInstance().isArmed()) {
      learningParamIdx = -1;
    }
  }

  void refreshHeaderState() {
    const juce::String curName = synth.getCurrentPresetName();
    const int idx = findPresetIndexByName(curName);
    compareBtn.setEnabled(synth.isPresetDirty() || compareActive);
    performView.setPatchInfo(idx >= 0 ? (idx + 1) : 0, curName);
    sidebar.setActivePresetName(curName);
    repaint(patchLcdRect);
  }

  // ===== Presets, Compare, Save, Delete ======================================

  void refreshPresetCatalog() {
    presetList.clear();
    const auto &factory = FanfareSynthProcessor::factoryPresets();
    for (int i = 0; i < factory.size(); ++i) {
      PresetEntry e;
      e.isUser = false;
      e.factoryIndex = i;
      e.category = factory[i].getProperty("cat", "Patches").toString();
      e.name = factory[i].getProperty("name", "Patch").toString();
      presetList.push_back(e);
    }

    userPresetDir = FanfareConstants::getAppDirectory().getChildFile(
        FanfareSynth::StateSchema::kUserPresetsSubdir);
    if (userPresetDir.isDirectory()) {
      auto files = userPresetDir.findChildFiles(juce::File::findFiles, false, "*.json");
      files.sort();
      for (const auto &f : files) {
        PresetEntry e;
        e.isUser = true;
        e.userFile = f;
        e.category = "User";
        e.name = f.getFileNameWithoutExtension();
        presetList.push_back(e);
      }
    }

    std::vector<FanfareSynth::Ui::HairsprayPresetRowItem> rows;
    rows.reserve(presetList.size());
    for (size_t i = 0; i < presetList.size(); ++i) {
      FanfareSynth::Ui::HairsprayPresetRowItem r;
      r.catalogIndex = (int)i;
      r.isUser = presetList[i].isUser;
      r.category = presetList[i].category;
      r.name = presetList[i].name;
      rows.push_back(r);
    }
    sidebar.setCatalog(rows, synth.getCurrentPresetName());
  }

  int findPresetIndexByName(const juce::String &name) const {
    for (size_t i = 0; i < presetList.size(); ++i)
      if (presetList[i].isUser && presetList[i].name.equalsIgnoreCase(name))
        return (int)i;
    for (size_t i = 0; i < presetList.size(); ++i)
      if (!presetList[i].isUser && presetList[i].name.equalsIgnoreCase(name))
        return (int)i;
    return -1;
  }

  void showPresetBrowserMenu() {
    refreshPresetCatalog();
    juce::PopupMenu mainMenu;
    const juce::String activeName = synth.getCurrentPresetName();

    juce::String lastCat;
    juce::PopupMenu subMenu;
    bool hasSubItems = false;
    bool anyUserPresets = false;

    auto flushCategory = [&]() {
      if (hasSubItems) {
        mainMenu.addSubMenu(lastCat, subMenu);
        subMenu.clear();
        hasSubItems = false;
      }
    };

    for (size_t i = 0; i < presetList.size(); ++i) {
      const auto &e = presetList[i];
      if (e.isUser)
        anyUserPresets = true;
      if (e.category != lastCat) {
        flushCategory();
        lastCat = e.category;
      }
      const bool ticked = e.name.equalsIgnoreCase(activeName);
      if (e.category == "Init") {
        mainMenu.addItem((int)i + 1, e.name, true, ticked);
        mainMenu.addSeparator();
        lastCat.clear();
      } else {
        subMenu.addItem((int)i + 1, e.name, true, ticked);
        hasSubItems = true;
      }
    }
    flushCategory();

    if (!anyUserPresets) {
      juce::PopupMenu emptyUserMenu;
      emptyUserMenu.addItem(99999, TR_ID("menu:c517a123", "No user presets saved yet (click SAVE)"),
                            false, false);
      mainMenu.addSeparator();
      mainMenu.addSubMenu(TR_ID("fm:user_presets", "User Presets"), emptyUserMenu);
    }

    juce::Component::SafePointer<FanfareSynthComponent> safeThis(this);
    mainMenu.showMenuAsync(
        juce::PopupMenu::Options().withTargetScreenArea(localAreaToGlobal(patchLcdRect)),
        [safeThis](int result) {
          if (safeThis == nullptr || result <= 0 ||
              result > (int)safeThis->presetList.size())
            return;
          safeThis->loadPresetAtIndex(result - 1);
        });
  }

  void loadPresetAtIndex(int idx) {
    if (idx < 0 || idx >= (int)presetList.size())
      return;
    exitCompareDiscardSnapshot();
    transientStatusError.clear();

    const auto &entry = presetList[(size_t)idx];
    if (entry.isUser) {
      const auto parsed = juce::JSON::parse(entry.userFile);
      if (!parsed.isObject()) {
        transientStatusError = "ERROR: Corrupt preset '" + entry.name + "'";
        refreshHeaderState();
        return;
      }
      const bool wasEnabled = synth.enabled.load();
      synth.applyState(parsed, true);
      synth.enabled.store(wasEnabled);
      synth.setPresetMetadata(entry.name, false);
    } else {
      synth.applyPreset(FanfareSynthProcessor::factoryPresets()[entry.factoryIndex]);
    }

    captureCompareBaselineFromCurrent();
    syncAllControlsFromProcessor();
  }

  void stepPreset(int delta) {
    refreshPresetCatalog();
    if (presetList.empty())
      return;
    const int n = (int)presetList.size();
    int cur = findPresetIndexByName(synth.getCurrentPresetName());
    if (cur < 0)
      cur = 0;
    loadPresetAtIndex((cur + delta + n) % n);
  }

  void loadInitPatch() {
    exitCompareDiscardSnapshot();
    transientStatusError.clear();
    synth.applyDefaults();
    synth.setPresetMetadata(FanfareSynth::StateSchema::kDefaultInitPresetName, false);
    captureCompareBaselineFromCurrent();
    syncAllControlsFromProcessor();
  }

  void captureCompareBaselineFromCurrent() {
    const int idx = findPresetIndexByName(synth.getCurrentPresetName());
    if (idx >= 0 && !synth.isPresetDirty()) {
      compareBaselineState = synth.getState();
    } else if (idx >= 0) {
      FanfareSynthProcessor temp;
      const auto &entry = presetList[(size_t)idx];
      if (entry.isUser) {
        const auto parsed = juce::JSON::parse(entry.userFile);
        if (parsed.isObject())
          temp.applyState(parsed, true);
      } else {
        temp.applyPreset(FanfareSynthProcessor::factoryPresets()[entry.factoryIndex]);
      }
      compareBaselineState = temp.getState();
    } else {
      compareBaselineState = synth.getState();
    }
  }

  void toggleCompareMode() {
    const bool wantCompare = compareBtn.getToggleState();
    if (wantCompare && compareBaselineState.isObject()) {
      preCompareWorkingState = synth.getState();
      const bool wasEnabled = synth.enabled.load();
      synth.applyState(compareBaselineState, true);
      synth.enabled.store(wasEnabled);
      compareActive = true;
    } else {
      if (compareActive && preCompareWorkingState.isObject()) {
        const bool wasEnabled = synth.enabled.load();
        synth.applyState(preCompareWorkingState, true);
        synth.enabled.store(wasEnabled);
      }
      compareActive = false;
      compareBtn.setToggleState(false, juce::dontSendNotification);
    }
    syncAllControlsFromProcessor();
  }

  void exitCompareKeepCurrent() {
    compareActive = false;
    preCompareWorkingState = juce::var();
    compareBtn.setToggleState(false, juce::dontSendNotification);
  }

  void exitCompareDiscardSnapshot() {
    compareActive = false;
    preCompareWorkingState = juce::var();
    compareBtn.setToggleState(false, juce::dontSendNotification);
  }

  void promptSaveUserPreset() {
    if (compareActive) {
      compareBtn.setToggleState(false, juce::dontSendNotification);
      toggleCompareMode();
    }

    juce::Component::SafePointer<FanfareSynthComponent> safeThis(this);
    auto *w = new juce::AlertWindow(
        "Save Synth Preset", "Enter a name for this user preset:",
        juce::MessageBoxIconType::NoIcon, this);
    const juce::String suggested = synth.getCurrentPresetName();
    w->addTextEditor("name", suggested.isNotEmpty() ? suggested : "My Patch");
    w->addButton(TR("Save"), 1, juce::KeyPress(juce::KeyPress::returnKey));
    w->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    w->enterModalState(
        true,
        juce::ModalCallbackFunction::create([safeThis, w](int result) {
          const juce::String rawName = w->getTextEditorContents("name").trim();
          delete w;
          if (result != 1 || rawName.isEmpty() || safeThis == nullptr)
            return;
          auto dir = FanfareConstants::getAppDirectory().getChildFile(
              FanfareSynth::StateSchema::kUserPresetsSubdir);
          if (!dir.exists() && !dir.createDirectory()) {
            safeThis->transientStatusError = "ERROR: Could not create preset folder";
            safeThis->refreshHeaderState();
            return;
          }
          safeThis->synth.setPresetMetadata(rawName, false);
          auto state = safeThis->synth.getState();
          auto file = dir.getChildFile(juce::File::createLegalFileName(rawName) + ".json");
          if (!file.replaceWithText(juce::JSON::toString(state))) {
            safeThis->transientStatusError = "ERROR: Failed writing preset file";
            safeThis->refreshHeaderState();
            return;
          }
          safeThis->transientStatusError.clear();
          safeThis->refreshPresetCatalog();
          safeThis->captureCompareBaselineFromCurrent();
          safeThis->refreshHeaderState();
        }));
  }

  void promptDeleteUserPresetAt(int idx) {
    if (idx < 0 || idx >= (int)presetList.size() || !presetList[(size_t)idx].isUser)
      return;
    const auto fileToDelete = presetList[(size_t)idx].userFile;
    const juce::String delName = presetList[(size_t)idx].name;

    juce::Component::SafePointer<FanfareSynthComponent> safeThis(this);
    auto *w = new juce::AlertWindow(
        "Delete User Preset",
        "Delete user preset '" + delName + "'?",
        juce::MessageBoxIconType::WarningIcon, this);
    w->addButton(TR_ID("button:b58f347a", "DEL"), 1, juce::KeyPress(juce::KeyPress::returnKey));
    w->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    w->enterModalState(
        true,
        juce::ModalCallbackFunction::create([safeThis, w, fileToDelete](int res) {
          delete w;
          if (res != 1 || safeThis == nullptr)
            return;
          fileToDelete.deleteFile();
          safeThis->refreshPresetCatalog();
          safeThis->synth.setPresetDirty(true);
          safeThis->refreshHeaderState();
        }));
  }

  RackSlot &slotRef;
  int chainIndex = 0;
  FanfareSynthProcessor &synth;
  std::function<void()> closeCallback;

  juce::Image brushedMetalBg;

  // Header controls
  juce::TextButton presetsBtn, prevBtn, nextBtn, compareBtn, initBtn, saveBtn;
  juce::TextButton midiBtn, powerBtn, popOutBtn, closeBtn;
  juce::Slider masterVolSlider;
  FanfareSynth::Ui::HairspraySegmentedControl modeSeg;
  juce::Rectangle<int> brandRect, slotPillRect, volLabelRect, patchLcdRect;
  juce::Rectangle<int> voiceLedRect, voiceCountRect;

  // Body views
  FanfareSynth::Ui::HairsprayPresetSidebar sidebar;
  FanfareSynth::Ui::HairsprayEditView editView;
  FanfareSynth::Ui::HairsprayPerformView performView;

  juce::ComponentBoundsConstrainer resizeLimits;
  std::unique_ptr<juce::ResizableCornerComponent> resizer;

  std::array<float, FanfareSynth::kNumParams> cachedUiParams{};
  std::vector<PresetEntry> presetList;
  juce::File userPresetDir;

  juce::var compareBaselineState;
  juce::var preCompareWorkingState;
  juce::String transientStatusError;

  int focusedParamIdx = FanfareSynth::ParamId::cutoff;
  int learningParamIdx = -1;
  int lastVoiceCount = -1;
  bool editMode = true;
  bool sidebarOpen = false;
  bool isDraggingControl = false;
  bool isFineGearActive = false;
  bool compareActive = false;
  bool suppressVolCallback = false;
  bool applyingHostBounds = false;
  bool userDraggedCorner = false;
  bool minimized = false;

  Fanfare::OverlayDragger overlayDragger;

  JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(FanfareSynthComponent)
};
