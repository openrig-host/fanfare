#pragma once

#include <JuceHeader.h>
#include <array>
#include <cstring>
#include <functional>
#include <map>
#include <set>
#include <vector>

#include "../../../RackSlot.h"
#include "../../../AppSettings.h"
#include "../../../ThemeManager.h"
#include "../../../BoutiqueLookAndFeel.h"
#include "../../../MidiLearnBus.h"
#include "SoundCartVisuals.h"
#include "QuadraSoundPickerPopover.h"
#include "../../../SoundLibrary/SoundLibraryPaths.h"
#include "../../../SoundLibrary/SoundLibraryArtwork.h"
#include "../../../SoundLibrary/UserPatchThumbs.h"
#include "../../../SoundLibrary/SoundLibraryBrowser.h"
#include "../../../SoundLibrary/SoundLibraryCatalog.h"
#include "../../../SoundLibrary/SoundLibraryDownloader.h"
#include "../../../SoundLibrary/SoundLibraryStore.h"
#include "../../../SoundLibrary/SoundLibraryUserPatches.h"
#include "../../../SoundLibrary/SoundCategoryFxRecipe.h"
#if __has_include("SoundLibrary/SoundLibraryHeroes.inc")
#include "SoundLibrary/SoundLibraryHeroes.inc"
#define FANFARE_HAS_HERO_IMAGES 1
#endif
#include "../SoundFontProcessor.h"

class SoundFontComponent : public juce::Component,
                           private juce::Timer,
                           private juce::FileDragAndDropTarget {
public:
  SoundFontComponent(RackSlot &slot, std::function<void()> onClose, int chainIdx = 0)
      : slotRef(slot), chainIndex(juce::jlimit(0, 2, chainIdx)),
        proc(slot.getSoundFont(chainIndex)), closeCallback(std::move(onClose)) {
    setWantsKeyboardFocus(true);

    titleLbl.setText("QUADRA", juce::dontSendNotification);
    titleLbl.setFont(BoutiqueLookAndFeel::condensedFont(16.5f, 0.08f));
    titleLbl.setColour(juce::Label::textColourId, juce::Colour(0xFFE8C882));
    titleLbl.setJustificationType(juce::Justification::bottomLeft);
    addAndMakeVisible(titleLbl);

    {
      auto sub = slotRef.getName().isNotEmpty() ? slotRef.getName() : juce::String("Strip 1");
      if (chainIndex > 0)
        sub << " (Slot " << juce::String(chainIndex + 1) << ")";
      subtitleLbl.setText(sub, juce::dontSendNotification);
      subtitleLbl.setFont(BoutiqueLookAndFeel::monoFont(9.0f));
      subtitleLbl.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::textDim));
      subtitleLbl.setJustificationType(juce::Justification::topLeft);
      addAndMakeVisible(subtitleLbl);
    }

    // Performance / Full Edit mode toggle
    editModeBtn.setButtonText("EDIT");
    editModeBtn.setTooltip("Switch between the Quadra 4-bay Hardware Rack view and the Full Sound Editor");
    editModeBtn.onClick = [this] { setEditMode(!editMode); };
    addAndMakeVisible(editModeBtn);

    sidebarToggleBtn.setButtonText("<< LIB");
    sidebarToggleBtn.setTooltip("Show or collapse the Left Patch & Sound Library drawer");
    sidebarToggleBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF252D38));
    sidebarToggleBtn.onClick = [this] {
      if (isNarrowEditLayout)
        libraryDrawerOpen = !libraryDrawerOpen;
      else
        librarySidebarOpen = !librarySidebarOpen;
      resized();
      repaint();
    };
    addAndMakeVisible(sidebarToggleBtn);

    drawerBackdrop.onDismiss = [this] {
      if (libraryDrawerOpen) {
        libraryDrawerOpen = false;
        resized();
        repaint();
      }
    };
    addChildComponent(drawerBackdrop);

    popOutBtn.setButtonText("POP");
    popOutBtn.setTooltip("Pop Quadra out into a separate window (drag to a second monitor) or dock back into Fanfare");
    popOutBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF252D38));
    popOutBtn.onClick = [this] {
      if (onTogglePopOut)
        onTogglePopOut();
    };
    addAndMakeVisible(popOutBtn);

    // 4-Bay Hardware Rack Front-End controls (visible in Performance mode)
    for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p) {
      auto &pb = perfBays[(size_t)p];
      const auto col = partAccent(p);

      pb.powerBtn.setClickingTogglesState(true);
      pb.powerBtn.setTooltip("Enable or mute Part " + partLetter(p) + " [Right-click to MIDI Learn]");
      pb.powerBtn.addMouseListener(this, false);
      pb.powerBtn.onClick = [this, p] {
        const bool on = perfBays[(size_t)p].powerBtn.getToggleState();
        proc.layer(p).active.store(on, std::memory_order_release);
        if (!on)
          proc.layer(p).allSoundOff();
        refreshMixerButtons();
        repaint();
      };
      addAndMakeVisible(pb.powerBtn);

      pb.editBtn.setButtonText("EDIT");
      pb.editBtn.setTooltip("Open full editor focused on Part " + partLetter(p));
      pb.editBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF1E2630));
      pb.editBtn.onClick = [this, p] { setEditMode(true, p); };
      addAndMakeVisible(pb.editBtn);

      static constexpr const char *kPerfLbl[4] = {"LEVEL", "PAN", "FILTER", "COARSE"};
      for (int k = 0; k < 4; ++k) {
        auto &s = pb.knobs[(size_t)k];
        auto &l = pb.labels[(size_t)k];
        const bool isFader = (k == 3);
        s.setSliderStyle(isFader ? juce::Slider::LinearVertical
                                 : juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        if (k == 0) {
          s.setRange(0.0, 1.0, 0.005);
          s.setDoubleClickReturnValue(true, 0.5);
        } else if (k == 1) {
          s.setRange(-1.0, 1.0, 0.01);
          s.setDoubleClickReturnValue(true, 0.0);
        } else if (k == 2) {
          s.setRange(0.0, 1.0, 0.005);
          s.setDoubleClickReturnValue(true, 0.5);
        } else {
          s.setRange(-24.0, 24.0, 1.0);
          s.setDoubleClickReturnValue(true, 0.0);
          s.setVelocityBasedMode(true);
          s.setVelocityModeParameters(0.65, 1, 0.08, true);
        }
        const auto ringCol = (k == 2) ? juce::Colour(0xFF64D8FF) : col;
        s.setColour(juce::Slider::rotarySliderFillColourId, ringCol);
        s.setColour(juce::Slider::rotarySliderOutlineColourId, juce::Colour(0xFF28313D));
        s.setColour(juce::Slider::trackColourId, ringCol);
        s.setColour(juce::Slider::backgroundColourId, juce::Colour(0xFF222A34));
        s.setColour(juce::Slider::thumbColourId, ringCol.brighter(0.30f));
        s.setLookAndFeel(&soundCartLnf);
        s.addMouseListener(this, false);
        s.onValueChange = [this, p, k] {
          const float v = static_cast<float>(perfBays[(size_t)p].knobs[(size_t)k].getValue());
          if (k == 0) {
            if (p == 0) proc.partALevel.store(v, std::memory_order_relaxed);
            else proc.layer(p).level.store(v, std::memory_order_relaxed);
          } else if (k == 1) {
            if (p == 0) proc.partAPan.store(v, std::memory_order_relaxed);
            else proc.layer(p).pan.store(v, std::memory_order_relaxed);
          } else if (k == 2) {
            if (p == 0) proc.cutoff.store(v, std::memory_order_relaxed);
            else proc.layer(p).cutoff.store(v, std::memory_order_relaxed);
          } else {
            if (p == 0) proc.coarseTune.store(v, std::memory_order_relaxed);
            else proc.layer(p).coarseTune.store(v, std::memory_order_relaxed);
          }
          updatePerfKnobLabel(p, k);
        };
        addAndMakeVisible(s);

        l.setText(kPerfLbl[k], juce::dontSendNotification);
        l.setJustificationType(juce::Justification::centred);
        l.setFont(BoutiqueLookAndFeel::monoFont(8.2f));
        l.setColour(juce::Label::textColourId, juce::Colour(0xFFB5C4D4));
        if (k == 3) {
          l.setEditable(true, false, false);
          l.setTooltip("Coarse Transpose (-24..+24 st) - click to type a number, or double-click slider for 0");
          l.onTextChange = [this, p] {
            auto txt = perfBays[(size_t)p].labels[3].getText().trim();
            txt = txt.retainCharacters("-+0123456789");
            if (txt.isEmpty()) {
              updatePerfKnobLabel(p, 3);
              return;
            }
            const int st = juce::jlimit(-24, 24, txt.getIntValue());
            perfBays[(size_t)p].knobs[3].setValue((double)st, juce::sendNotificationSync);
            updatePerfKnobLabel(p, 3);
          };
        }
        addAndMakeVisible(l);
      }
    }

    // Always-visible 4-Part Mixer Strip (A, B, C, D: ON/OFF + LEVEL + PAN)
    for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p) {
      auto &m = mixer[p];
      const auto col = partAccent(p);
      m.powerBtn.setClickingTogglesState(true);
      m.powerBtn.setTooltip("Enable or mute Part " + partLetter(p) + " [Right-click to MIDI Learn]");
      m.powerBtn.addMouseListener(this, false);
      m.powerBtn.onClick = [this, p] {
        const bool on = mixer[p].powerBtn.getToggleState();
        proc.layer(p).active.store(on, std::memory_order_release);
        if (!on)
          proc.layer(p).allSoundOff();
        refreshMixerButtons();
        repaint();
      };
      addAndMakeVisible(m.powerBtn);

      m.levelSlider.setSliderStyle(juce::Slider::LinearHorizontal);
      m.levelSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
      m.levelSlider.setRange(0.0, 1.0, 0.005);
      m.levelSlider.setDoubleClickReturnValue(true, 0.5);
      m.levelSlider.setColour(juce::Slider::trackColourId, col);
      m.levelSlider.setLookAndFeel(&soundCartLnf);
      m.levelSlider.addMouseListener(this, false);
      m.levelSlider.setTooltip("Part " + partLetter(p) + " Volume [Right-click to MIDI Learn]");
      m.levelSlider.onValueChange = [this, p] {
        const float v = static_cast<float>(mixer[p].levelSlider.getValue());
        if (p == 0)
          proc.partALevel.store(v, std::memory_order_relaxed);
        else
          proc.layer(p).level.store(v, std::memory_order_relaxed);
        updateMixerLabels(p);
      };
      addAndMakeVisible(m.levelSlider);

      m.levelLbl.setJustificationType(juce::Justification::centredLeft);
      m.levelLbl.setFont(BoutiqueLookAndFeel::monoFont(8.5f));
      m.levelLbl.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::textDim));
      addAndMakeVisible(m.levelLbl);

      m.panSlider.setSliderStyle(juce::Slider::LinearHorizontal);
      m.panSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
      m.panSlider.setRange(-1.0, 1.0, 0.01);
      m.panSlider.setDoubleClickReturnValue(true, 0.0);
      m.panSlider.getProperties().set("centeredFill", true);
      m.panSlider.setColour(juce::Slider::trackColourId, col.brighter(0.15f));
      m.panSlider.setLookAndFeel(&soundCartLnf);
      m.panSlider.addMouseListener(this, false);
      m.panSlider.setTooltip("Part " + partLetter(p) + " Stereo Pan (L..C..R) [Right-click to MIDI Learn]");
      m.panSlider.onValueChange = [this, p] {
        const float v = static_cast<float>(mixer[p].panSlider.getValue());
        if (p == 0)
          proc.partAPan.store(v, std::memory_order_relaxed);
        else
          proc.layer(p).pan.store(v, std::memory_order_relaxed);
        updateMixerLabels(p);
      };
      addAndMakeVisible(m.panSlider);

      m.panLbl.setJustificationType(juce::Justification::centredLeft);
      m.panLbl.setFont(BoutiqueLookAndFeel::monoFont(8.5f));
      m.panLbl.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::textDim));
      addAndMakeVisible(m.panLbl);
    }

    // Selectable Mod FX (Off / Stereo Tremolo / Leslie 122 Rotary)
    modTypeBox.addItem("OFF", 1);
    modTypeBox.addItem("TREMOLO", 2);
    modTypeBox.addItem("LESLIE 122", 3);
    modTypeBox.setTooltip("Select additional modulation FX: Stereo Suitcase Tremolo or Dual-Rotor Leslie 122");
    modTypeBox.onChange = [this] {
      const int mode = juce::jlimit(0, 2, modTypeBox.getSelectedId() - 1);
      proc.modFxType.store(mode, std::memory_order_release);
      refreshModFxUi();
    };
    addAndMakeVisible(modTypeBox);

    leslieSpeedBtn.setClickingTogglesState(true);
    leslieSpeedBtn.setTooltip("Toggle Leslie 122 rotor speed (Slow / Fast) [Right-click to MIDI Learn]");
    leslieSpeedBtn.addMouseListener(this, false);
    leslieSpeedBtn.onClick = [this] {
      proc.leslieFast.store(leslieSpeedBtn.getToggleState(), std::memory_order_release);
      refreshModFxUi();
    };
    addAndMakeVisible(leslieSpeedBtn);

    auto setupModFader = [this](juce::Slider &s, juce::Label &l, double defVal,
                                const juce::String &tip, std::function<void(float)> onChange) {
      s.setSliderStyle(juce::Slider::LinearVertical);
      s.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
      s.setRange(0.0, 1.0, 0.005);
      s.setDoubleClickReturnValue(true, defVal);
      s.setColour(juce::Slider::backgroundColourId, ThemeManager::get(Theme::Role::border));
      s.setColour(juce::Slider::trackColourId, juce::Colour(0xFFE8C882));
      s.setColour(juce::Slider::thumbColourId, juce::Colour(0xFFFFD88A));
      s.setLookAndFeel(&soundCartLnf);
      s.addMouseListener(this, false);
      s.setTooltip(tip);
      s.onValueChange = [this, &s, cb = std::move(onChange)] {
        cb(static_cast<float>(s.getValue()));
        refreshModFxUi();
      };
      addAndMakeVisible(s);
      l.setJustificationType(juce::Justification::centred);
      l.setFont(BoutiqueLookAndFeel::monoFont(8.5f));
      l.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::text));
      addAndMakeVisible(l);
    };
    setupModFader(modRateSlider, modRateLbl, 0.45,
                  "Tremolo Rate (Hz) or Leslie Warmth/Drive [Right-click to MIDI Learn]",
                  [this](float v) { proc.modFxRate.store(v, std::memory_order_relaxed); });
    setupModFader(modDepthSlider, modDepthLbl, 0.65,
                  "Tremolo Depth or Leslie Stereo Width [Right-click to MIDI Learn]",
                  [this](float v) { proc.modFxDepth.store(v, std::memory_order_relaxed); });
    setupModFader(leslieMixSlider, leslieMixLbl, 1.0,
                  "Leslie 122 Dry/Wet Mix (%) [Right-click to MIDI Learn]",
                  [this](float v) { proc.leslieMix.store(v, std::memory_order_relaxed); });
    leslieMixLbl.setMinimumHorizontalScale(0.65f);

    // Top Master Volume slider (sum of Parts A + B + C + D)
    masterSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    masterSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    masterSlider.setRange(0.0, 1.0, 0.005);
    masterSlider.setDoubleClickReturnValue(true, 0.5);
    masterSlider.setColour(juce::Slider::trackColourId, juce::Colour(0xFFFFAA33));
    masterSlider.setLookAndFeel(&soundCartLnf);
    masterSlider.addMouseListener(this, false);
    masterSlider.onValueChange = [this] {
      proc.gain.store(static_cast<float>(masterSlider.getValue()), std::memory_order_relaxed);
      updateTopMixLabels();
    };
    addAndMakeVisible(masterSlider);

    masterLbl.setJustificationType(juce::Justification::centredLeft);
    masterLbl.setFont(BoutiqueLookAndFeel::monoFont(9.5f));
    masterLbl.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::textDim));
    addAndMakeVisible(masterLbl);

    voicePillLbl.setJustificationType(juce::Justification::centred);
    voicePillLbl.setFont(BoutiqueLookAndFeel::monoFont(10.0f));
    addAndMakeVisible(voicePillLbl);

    powerBtn.setButtonText(proc.enabled.load() ? "ON" : "OFF");
    powerBtn.setToggleState(proc.enabled.load(), juce::dontSendNotification);
    powerBtn.setTooltip("Enable or bypass the Quadra slot");
    powerBtn.onClick = [this] {
      proc.enabled.store(powerBtn.getToggleState());
      powerBtn.setButtonText(powerBtn.getToggleState() ? "ON" : "OFF");
      powerBtn.setColour(juce::TextButton::buttonColourId,
                         powerBtn.getToggleState()
                             ? ThemeManager::get(Theme::Role::ok)
                             : ThemeManager::get(Theme::Role::bypassed));
    };
    powerBtn.setColour(juce::TextButton::buttonColourId,
                       proc.enabled.load() ? ThemeManager::get(Theme::Role::ok)
                                           : ThemeManager::get(Theme::Role::bypassed));
    addAndMakeVisible(powerBtn);

    closeBtn.setButtonText("X");
    closeBtn.setTooltip("Close Quadra");
    closeBtn.onClick = [this] {
      if (closeCallback)
        closeCallback();
    };
    addAndMakeVisible(closeBtn);

    panicBtn.setButtonText("ALL OFF");
    panicBtn.setTooltip("Silence all held notes");
    panicBtn.setColour(juce::TextButton::buttonColourId,
                       ThemeManager::get(Theme::Role::danger).darker(0.35f));
    panicBtn.onClick = [this] { proc.requestPanic(); };
    addAndMakeVisible(panicBtn);

    savePatchBtn.setButtonText("SAVE PATCH...");
    savePatchBtn.setTooltip("Save Parts A-D presets, level, pan, tuning, FX, and EQ as a categorized user patch");
    savePatchBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF2B6E68));
    savePatchBtn.onClick = [this] { promptSavePatch(); };
    addAndMakeVisible(savePatchBtn);

    initSoundBtn.setButtonText("INIT SOUND");
    initSoundBtn.setTooltip("Initialize all 4 parts, FX, EQ, splits, and velocity to a clean default patch");
    initSoundBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF333C48));
    initSoundBtn.onClick = [this] { initializeWholeSound(); };
    addAndMakeVisible(initSoundBtn);

    banksBtn.setButtonText("DOWNLOAD SOUNDS...");
    banksBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFFB35300));
    banksBtn.setTooltip("Open Download Sounds to browse and download large SF2/SFZ libraries");
    banksBtn.onClick = [this] {
      if (embeddedLibrary != nullptr)
        embeddedLibrary->setBrowseCloud(true);
      else if (onOpenCloudCatalog)
        onOpenCloudCatalog();
    };
    addAndMakeVisible(banksBtn);

    libraryBtn.setButtonText("IMPORT .SF2");
    libraryBtn.setTooltip("Import a local SoundFont (.sf2)");
    libraryBtn.onClick = [this] {
      if (embeddedLibrary != nullptr)
        embeddedLibrary->promptImport(libraryBtn.getScreenBounds());
    };
    addAndMakeVisible(libraryBtn);

    libPathBtn.setTooltip("Click to change where Fanfare stores downloaded SoundFont libraries");
    libPathBtn.setColour(juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
    libPathBtn.setColour(juce::TextButton::textColourOffId, ThemeManager::get(Theme::Role::textDim));
    libPathBtn.onClick = [this] { chooseLibraryRoot(); };
    addAndMakeVisible(libPathBtn);
    refreshLibPathButton();

    // Setup all 4 part bays (A, B, C, D — all visible simultaneously in 2x2 Edit Mode)
    for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p) {
      auto &ui = parts[(size_t)p];
      ui.targetBtn.setButtonText("PART " + partLetter(p));
      ui.targetBtn.setTooltip("Click to target library loads into Part " + partLetter(p));
      ui.targetBtn.onClick = [this, p] {
        activePart = p;
        refreshPartTargetButtons();
        repaint();
      };
      addAndMakeVisible(ui.targetBtn);

      ui.bankBox.setTooltip("Select local SoundFont bank for Part " + partLetter(p));
      ui.bankBox.setTextWhenNothingSelected("Select SF2 bank...");
      ui.bankBox.onChange = [this, p] { applySelectedBank(p); };
      addAndMakeVisible(ui.bankBox);

      ui.presetBox.setTooltip("Select preset for Part " + partLetter(p));
      ui.presetBox.setTextWhenNothingSelected("No presets");
      ui.presetBox.onChange = [this, p] { applySelectedPreset(p); };
      addAndMakeVisible(ui.presetBox);

      ui.filterBox.setTextToShowWhenEmpty("Filter...", ThemeManager::get(Theme::Role::textDim));
      ui.filterBox.setFont(BoutiqueLookAndFeel::monoFont(10.5f));
      ui.filterBox.setColour(juce::TextEditor::backgroundColourId, juce::Colour(0xFF151A22));
      ui.filterBox.setColour(juce::TextEditor::outlineColourId, ThemeManager::get(Theme::Role::border));
      ui.filterBox.setColour(juce::TextEditor::focusedOutlineColourId, partAccent(p));
      ui.filterBox.setColour(juce::TextEditor::textColourId, ThemeManager::get(Theme::Role::text));
      ui.filterBox.setEscapeAndReturnKeysConsumed(false);
      ui.filterBox.onTextChange = [this, p] { refreshPresetBox(p); };
      ui.filterBox.onEscapeKey = [this, p] { parts[(size_t)p].filterBox.clear(); };
      addAndMakeVisible(ui.filterBox);

      ui.lowKeyBtn.setTooltip("Part " + partLetter(p) +
                              " Low Key: click then play a note on your MIDI keyboard or the bottom Stage Keyboard. "
                              "Right-click to reset to full range.");
      ui.lowKeyBtn.addMouseListener(this, false);
      ui.lowKeyBtn.onClick = [this, p] { toggleKeyRangeLearn(p, false); };
      addAndMakeVisible(ui.lowKeyBtn);

      ui.highKeyBtn.setTooltip("Part " + partLetter(p) +
                               " High Key: click then play a note on your MIDI keyboard or the bottom Stage Keyboard. "
                               "Right-click to reset to full range.");
      ui.highKeyBtn.addMouseListener(this, false);
      ui.highKeyBtn.onClick = [this, p] { toggleKeyRangeLearn(p, true); };
      addAndMakeVisible(ui.highKeyBtn);

      ui.loadBtn.setButtonText(".SF2...");
      ui.loadBtn.setTooltip("Pick any .sf2 or .sfz file from disk for Part " + partLetter(p));
      ui.loadBtn.onClick = [this, p] {
        activePart = p;
        refreshPartTargetButtons();
        chooseBankFile(p);
      };
      addAndMakeVisible(ui.loadBtn);

      ui.initPartBtn.setButtonText("INIT");
      ui.initPartBtn.setTooltip("Initialize Part " + partLetter(p) +
                                " (clear sound, reset ADSR/filter/tuning/pan/key range/velocity)");
      ui.initPartBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF282F3A));
      ui.initPartBtn.onClick = [this, p] { initializePart(p); };
      addAndMakeVisible(ui.initPartBtn);

      ui.statusLbl.setJustificationType(juce::Justification::centredLeft);
      ui.statusLbl.setFont(BoutiqueLookAndFeel::monoFont(9.0f));
      addAndMakeVisible(ui.statusLbl);

      ui.velCurveBox.addItem("CURVE: LIN", 1);
      ui.velCurveBox.addItem("CURVE: SOFT", 2);
      ui.velCurveBox.addItem("CURVE: HARD", 3);
      ui.velCurveBox.addItem("CURVE: FIX", 4);
      ui.velCurveBox.setTooltip("Part " + partLetter(p) + " Velocity Curve (Linear / Soft / Hard / Fixed)");
      ui.velCurveBox.onChange = [this, p] {
        const int c = juce::jlimit(0, 3, parts[(size_t)p].velCurveBox.getSelectedId() - 1);
        if (p == 0)
          proc.partAVelocityCurve.store(c, std::memory_order_release);
        proc.layer(p).velocityCurve.store(c, std::memory_order_release);
      };
      addAndMakeVisible(ui.velCurveBox);

      ui.velSenseSlider.setSliderStyle(juce::Slider::LinearHorizontal);
      ui.velSenseSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
      ui.velSenseSlider.setRange(0.0, 1.0, 0.01);
      ui.velSenseSlider.setDoubleClickReturnValue(true, 1.0);
      ui.velSenseSlider.setColour(juce::Slider::trackColourId, partAccent(p));
      ui.velSenseSlider.setLookAndFeel(&soundCartLnf);
      ui.velSenseSlider.setTooltip("Part " + partLetter(p) + " Velocity Sensitivity (0% = flat level, 100% = full dynamic)");
      ui.velSenseSlider.onValueChange = [this, p] {
        const float s = static_cast<float>(parts[(size_t)p].velSenseSlider.getValue());
        if (p == 0)
          proc.partAVelocitySense.store(s, std::memory_order_release);
        proc.layer(p).velocitySense.store(s, std::memory_order_release);
        parts[(size_t)p].velSenseLbl.setText(
            "VEL SENS:" + juce::String(juce::roundToInt(s * 100.0f)) + "%", juce::dontSendNotification);
      };
      addAndMakeVisible(ui.velSenseSlider);

      ui.velSenseLbl.setJustificationType(juce::Justification::centredRight);
      ui.velSenseLbl.setFont(BoutiqueLookAndFeel::monoFont(8.5f));
      ui.velSenseLbl.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::textDim));
      addAndMakeVisible(ui.velSenseLbl);
    }

    // Setup all 44 controls (Part A: 0..7, B: 8..15, C: 16..23, D: 24..31, Shared FX: 32..37, EQ: 38..43)
    for (int i = 0; i < kTotalControls; ++i) {
      auto &ctrl = controls[(size_t)i];
      auto &lbl = controlLabels[(size_t)i];
      const bool isVerticalFader = (i < kEqControlStart);
      ctrl.setSliderStyle(isVerticalFader ? juce::Slider::LinearVertical
                                          : juce::Slider::RotaryHorizontalVerticalDrag);
      ctrl.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
      configureControlRange(i);

      const juce::Colour accent = controlAccent(i);
      if (isVerticalFader) {
        ctrl.setColour(juce::Slider::backgroundColourId, ThemeManager::get(Theme::Role::border));
        ctrl.setColour(juce::Slider::trackColourId, accent);
        ctrl.setColour(juce::Slider::thumbColourId, accent.brighter(0.25f));
      } else {
        ctrl.setColour(juce::Slider::rotarySliderFillColourId, accent);
        ctrl.setColour(juce::Slider::rotarySliderOutlineColourId, ThemeManager::get(Theme::Role::border));
        ctrl.setColour(juce::Slider::thumbColourId, accent.brighter(0.25f));
      }

      ctrl.setLookAndFeel(&soundCartLnf);
      ctrl.addMouseListener(this, false);
      ctrl.setTooltip(controlTooltipFor(i));
      ctrl.onValueChange = [this, i] {
        setControlParam(i, static_cast<float>(controls[(size_t)i].getValue()));
        updateControlLabel(i);
        if (i < kFxControlStart && (i % 8) < 4) {
          const int p = i / 8;
          if (!parts[(size_t)p].adsrBounds.isEmpty())
            repaint(parts[(size_t)p].adsrBounds);
        } else if (i >= kEqControlStart && !eqCurveBounds.isEmpty()) {
          repaint(eqCurveBounds);
        }
      };
      addAndMakeVisible(ctrl);

      lbl.setText(controlLabelFor(i), juce::dontSendNotification);
      lbl.setJustificationType(juce::Justification::centred);
      lbl.setFont(BoutiqueLookAndFeel::monoFont(8.5f));
      lbl.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::text));
      if (i < kFxControlStart && ((i % 8) == 6 || (i % 8) == 7)) {
        const bool isFine = ((i % 8) == 7);
        lbl.setEditable(true, false, false);
        lbl.setTooltip(isFine ? "Fine Tune (-100..+100 ct) - click to type a number"
                              : "Coarse Transpose (-24..+24 st) - click to type a number");
        lbl.onTextChange = [this, i, isFine] {
          auto txt = controlLabels[(size_t)i].getText().trim().retainCharacters("-+0123456789");
          if (txt.isEmpty()) {
            updateControlLabel(i);
            return;
          }
          const int lim = isFine ? 100 : 24;
          const int val = juce::jlimit(-lim, lim, txt.getIntValue());
          controls[(size_t)i].setValue((double)val, juce::sendNotificationSync);
          updateControlLabel(i);
        };
      }
      addAndMakeVisible(lbl);
    }

    // 4-tab context-switching FX Rack (AMP / MOD / DLY / REV)
    {
      static constexpr const char *kTabLabels[4] = {"AMP", "MOD", "DLY", "REV"};
      static constexpr const char *kTabTips[4] = {
          "Amp & Saturation (Tube Warm / Twin Amp / Overdrive)",
          "Modulation FX (Juno Chorus / Vintage Phaser / Stereo Flanger)",
          "Delay (Ping-Pong / Stereo / Tape Echo / Slapback)",
          "Reverb (Hall / Room / Plate)"};
      for (int t = 0; t < 4; ++t) {
        fxTabBtns[(size_t)t].setButtonText(kTabLabels[t]);
        fxTabBtns[(size_t)t].setTooltip(kTabTips[t]);
        fxTabBtns[(size_t)t].onClick = [this, t] {
          activeFxTab = t;
          refreshContextFxUi();
          resized();
          repaint();
        };
        addAndMakeVisible(fxTabBtns[(size_t)t]);
      }
      fxTypeBox.onChange = [this] {
        const int sel = juce::jmax(0, fxTypeBox.getSelectedId() - 1);
        auto fx = proc.partFx(activePart);
        if (activeFxTab == 0)
          fx.ampType.store(juce::jlimit(0, 3, sel), std::memory_order_release);
        else if (activeFxTab == 1)
          fx.chorusType.store(juce::jlimit(0, 2, sel), std::memory_order_release);
        else if (activeFxTab == 2)
          fx.delayType.store(juce::jlimit(0, 3, sel), std::memory_order_release);
        else
          proc.reverbType.store(juce::jlimit(0, 2, sel), std::memory_order_release);
        refreshContextFxUi();
        repaint();
      };
      addAndMakeVisible(fxTypeBox);

      for (int s = 0; s < 4; ++s) {
        auto &sl = fxCtxSliders[(size_t)s];
        auto &lb = fxCtxLabels[(size_t)s];
        sl.setSliderStyle(juce::Slider::LinearVertical);
        sl.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        sl.setRange(0.0, 1.0, 0.005);
        sl.setColour(juce::Slider::backgroundColourId, ThemeManager::get(Theme::Role::border));
        sl.setColour(juce::Slider::trackColourId, juce::Colour(0xFF4DB6AC));
        sl.setColour(juce::Slider::thumbColourId, juce::Colour(0xFF80CBC4));
        sl.setLookAndFeel(&soundCartLnf);
        sl.addMouseListener(this, false);
        sl.setTooltip("Right-click to MIDI Learn CC");
        sl.onValueChange = [this, s] {
          const float v = static_cast<float>(fxCtxSliders[(size_t)s].getValue());
          auto fx = proc.partFx(activePart);
          if (activeFxTab == 0) {
            if (s == 0) fx.ampDrive.store(v, std::memory_order_relaxed);
            else if (s == 1) fx.ampTone.store(v, std::memory_order_relaxed);
            else if (s == 2) fx.ampMix.store(v, std::memory_order_relaxed);
            else if (s == 3) fx.ampLevel.store(v, std::memory_order_relaxed);
          } else if (activeFxTab == 1) {
            if (s == 0) fx.chorusMix.store(v, std::memory_order_relaxed);
            else if (s == 1) fx.chorusRate.store(v, std::memory_order_relaxed);
            else if (s == 2) fx.chorusDepth.store(v, std::memory_order_relaxed);
            else if (s == 3) fx.chorusFeedback.store(v, std::memory_order_relaxed);
          } else if (activeFxTab == 2) {
            if (s == 0) fx.delayMix.store(v, std::memory_order_relaxed);
            else if (s == 1) fx.delayTimeMs.store(v, std::memory_order_relaxed);
            else if (s == 2) fx.delayFeedback.store(v, std::memory_order_relaxed);
            else if (s == 3) fx.delayTone.store(v, std::memory_order_relaxed);
          } else {
            if (s == 0) proc.reverbMix.store(v, std::memory_order_relaxed);
            else if (s == 1) proc.reverbSize.store(v, std::memory_order_relaxed);
            else if (s == 2) proc.reverbDamping.store(v, std::memory_order_relaxed);
            else if (s == 3) fx.reverbSend.store(v, std::memory_order_relaxed);
          }
          updateContextFxLabels();
          refreshFxTabVisuals();
          repaint(fxSectionBoxes[1].bounds);
        };
        addAndMakeVisible(sl);

        lb.setJustificationType(juce::Justification::centred);
        lb.setFont(BoutiqueLookAndFeel::monoFont(8.5f));
        lb.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::text));
        addAndMakeVisible(lb);
      }
      refreshContextFxUi();
    }

    refreshMixerButtons();
    refreshPartTargetButtons();
    syncControlsFromProc();
    for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p) {
      lastLoadState[p] = proc.layer(p).loadState();
      lastLoadedFile[p] = proc.layer(p).loadedFile();
      refreshBankBox(p);
      refreshPresetBox(p);
    }
    lastStoreInstalledCount = Fanfare::SoundLibraryStore::getInstance().installedCount();

    {
      Fanfare::SoundLibraryBrowser::Actions libActions;
      libActions.onOpenCloudCatalog = [this] {
        if (embeddedLibrary != nullptr)
          embeddedLibrary->setBrowseCloud(true);
        else if (onOpenCloudCatalog)
          onOpenCloudCatalog();
      };
      libActions.onLoadPatch = [this](const Fanfare::SoundInstrument &inst,
                                      const Fanfare::SoundLibraryPatch &patch) -> juce::String {
        if (inst.isSoundFont() || patch.file.hasFileExtension(".sf2") || patch.file.hasFileExtension(".sfz")) {
          loadPatchIntoPart(activePart, patch.file, inst.bankIndex, inst.presetIndex);
          return "Loaded " + patch.displayName + " into Part " + partLetter(activePart);
        }
        return {};
      };
      libActions.onLoadUserPatch = [this](const Fanfare::UserSoundPatch &up) -> juce::String {
        const juce::File sf2File(up.sf2Path);
        if (!sf2File.existsAsFile())
          return {};
        auto *sfState = new juce::DynamicObject();
        sfState->setProperty("partAEnabled", up.partAEnabled);
        sfState->setProperty("path", sf2File.getFullPathName());
        sfState->setProperty("bank", up.bank);
        sfState->setProperty("preset", up.preset);
        sfState->setProperty("attack", up.attack);
        sfState->setProperty("decay", up.decay);
        sfState->setProperty("sustain", up.sustain);
        sfState->setProperty("release", up.release);
        sfState->setProperty("cutoff", up.cutoff);
        sfState->setProperty("resonance", up.resonance);
        sfState->setProperty("coarseTune", up.coarseTune);
        sfState->setProperty("fineTune", up.fineTune);
        sfState->setProperty("partALevel", up.partALevel);
        sfState->setProperty("partAPan", up.partAPan);
        sfState->setProperty("partALowNote", up.partALowNote);
        sfState->setProperty("partAHighNote", up.partAHighNote);
        sfState->setProperty("partAVelocityCurve", up.partAVelocityCurve);
        sfState->setProperty("partAVelocitySense", up.partAVelocitySense);
        sfState->setProperty("partBalance", up.partBalance);
        sfState->setProperty("ampType", up.ampType);
        sfState->setProperty("ampDrive", up.ampDrive);
        sfState->setProperty("ampTone", up.ampTone);
        sfState->setProperty("ampMix", up.ampMix);
        sfState->setProperty("ampLevel", up.ampLevel);
        sfState->setProperty("modFxType", up.modFxType);
        sfState->setProperty("modFxRate", up.modFxRate);
        sfState->setProperty("modFxDepth", up.modFxDepth);
        sfState->setProperty("leslieFast", up.leslieFast);
        sfState->setProperty("leslieMix", up.leslieMix);
        sfState->setProperty("chorusType", up.chorusType);
        sfState->setProperty("chorusMix", up.chorusMix);
        sfState->setProperty("chorusRate", up.chorusRate);
        sfState->setProperty("chorusDepth", up.chorusDepth);
        sfState->setProperty("chorusFeedback", up.chorusFeedback);
        sfState->setProperty("delayType", up.delayType);
        sfState->setProperty("delayMix", up.delayMix);
        sfState->setProperty("delayTimeMs", up.delayTimeMs);
        sfState->setProperty("delayFeedback", up.delayFeedback);
        sfState->setProperty("delayTone", up.delayTone);
        sfState->setProperty("reverbType", up.reverbType);
        sfState->setProperty("reverbMix", up.reverbMix);
        sfState->setProperty("reverbSize", up.reverbSize);
        sfState->setProperty("reverbDamping", up.reverbDamping);
        sfState->setProperty("eqLowFreq", up.eqLowFreq);
        sfState->setProperty("eqLowGainDb", up.eqLowGainDb);
        sfState->setProperty("eqMidFreq", up.eqMidFreq);
        sfState->setProperty("eqMidGainDb", up.eqMidGainDb);
        sfState->setProperty("eqHighFreq", up.eqHighFreq);
        sfState->setProperty("eqHighGainDb", up.eqHighGainDb);
        sfState->setProperty("tuning", up.tuning);
        sfState->setProperty("gain", up.gain);
        sfState->setProperty("partBEnabled", up.partBEnabled);
        sfState->setProperty("partBPath", up.partBSf2Path);
        sfState->setProperty("partBBank", up.partBBank);
        sfState->setProperty("partBPreset", up.partBPreset);
        sfState->setProperty("partBAttack", up.partBAttack);
        sfState->setProperty("partBDecay", up.partBDecay);
        sfState->setProperty("partBSustain", up.partBSustain);
        sfState->setProperty("partBRelease", up.partBRelease);
        sfState->setProperty("partBCutoff", up.partBCutoff);
        sfState->setProperty("partBResonance", up.partBResonance);
        sfState->setProperty("partBCoarseTune", up.partBCoarseTune);
        sfState->setProperty("partBFineTune", up.partBFineTune);
        sfState->setProperty("partBLevel", up.partBLevel);
        sfState->setProperty("partBPan", up.partBPan);
        sfState->setProperty("partBLowNote", up.partBLowNote);
        sfState->setProperty("partBHighNote", up.partBHighNote);
        sfState->setProperty("partBVelocityCurve", up.partBVelocityCurve);
        sfState->setProperty("partBVelocitySense", up.partBVelocitySense);
        auto writeAux = [sfState](const juce::String &prefix, const Fanfare::UserSoundPatch::AuxPart &ap) {
          sfState->setProperty(prefix + "Enabled", ap.enabled);
          sfState->setProperty(prefix + "Path", ap.sf2Path);
          sfState->setProperty(prefix + "Bank", ap.bank);
          sfState->setProperty(prefix + "Preset", ap.preset);
          sfState->setProperty(prefix + "Attack", ap.attack);
          sfState->setProperty(prefix + "Decay", ap.decay);
          sfState->setProperty(prefix + "Sustain", ap.sustain);
          sfState->setProperty(prefix + "Release", ap.release);
          sfState->setProperty(prefix + "Cutoff", ap.cutoff);
          sfState->setProperty(prefix + "Resonance", ap.resonance);
          sfState->setProperty(prefix + "CoarseTune", ap.coarseTune);
          sfState->setProperty(prefix + "FineTune", ap.fineTune);
          sfState->setProperty(prefix + "Level", ap.level);
          sfState->setProperty(prefix + "Pan", ap.pan);
          sfState->setProperty(prefix + "LowNote", ap.lowNote);
          sfState->setProperty(prefix + "HighNote", ap.highNote);
          sfState->setProperty(prefix + "VelocityCurve", ap.velocityCurve);
          sfState->setProperty(prefix + "VelocitySense", ap.velocitySense);
        };
        writeAux("partC", up.partC);
        writeAux("partD", up.partD);
        sfState->setProperty("partAReverbSend", up.partAReverbSend);
        static constexpr const char *kAuxFxPrefixes[3] = {"partB", "partC", "partD"};
        for (int idx = 0; idx < 3; ++idx) {
          const auto &fx = up.auxPartFx[(size_t)idx];
          const juce::String pf(kAuxFxPrefixes[idx]);
          sfState->setProperty(pf + "_ampType", fx.ampType);
          sfState->setProperty(pf + "_ampDrive", fx.ampDrive);
          sfState->setProperty(pf + "_ampTone", fx.ampTone);
          sfState->setProperty(pf + "_ampMix", fx.ampMix);
          sfState->setProperty(pf + "_ampLevel", fx.ampLevel);
          sfState->setProperty(pf + "_chorusType", fx.chorusType);
          sfState->setProperty(pf + "_chorusMix", fx.chorusMix);
          sfState->setProperty(pf + "_chorusRate", fx.chorusRate);
          sfState->setProperty(pf + "_chorusDepth", fx.chorusDepth);
          sfState->setProperty(pf + "_chorusFeedback", fx.chorusFeedback);
          sfState->setProperty(pf + "_delayType", fx.delayType);
          sfState->setProperty(pf + "_delayMix", fx.delayMix);
          sfState->setProperty(pf + "_delayTimeMs", fx.delayTimeMs);
          sfState->setProperty(pf + "_delayFeedback", fx.delayFeedback);
          sfState->setProperty(pf + "_delayTone", fx.delayTone);
          sfState->setProperty(pf + "_eqLowFreq", fx.eqLowFreq);
          sfState->setProperty(pf + "_eqLowGainDb", fx.eqLowGainDb);
          sfState->setProperty(pf + "_eqMidFreq", fx.eqMidFreq);
          sfState->setProperty(pf + "_eqMidGainDb", fx.eqMidGainDb);
          sfState->setProperty(pf + "_eqHighFreq", fx.eqHighFreq);
          sfState->setProperty(pf + "_eqHighGainDb", fx.eqHighGainDb);
          sfState->setProperty(pf + "_reverbSend", fx.reverbSend);
        }
        if (!up.ccMap.empty()) {
          auto *ccObj = new juce::DynamicObject();
          for (const auto &[paramId, cc] : up.ccMap)
            ccObj->setProperty(paramId, cc);
          sfState->setProperty("ccMap", juce::var(ccObj));
        }
        for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p)
          parts[(size_t)p].filterBox.setText({}, false);
        proc.applyState(juce::var(sfState));
        clearStripAutoFx();
        refreshMixerButtons();
        syncControlsFromProc();
        slotRef.refreshAutoNameIfSoleInstrument();
        for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p) {
          refreshBankBox(p);
          refreshPresetBox(p);
        }
        activeUserPatchId = up.id;
        activeUserPatchName = up.name;
        activeUserPatchCategory = up.categoryToken;
        activeUserPatchDescription = up.description;
        repaint();
        return "Loaded " + up.name + " into Quadra";
      };
      embeddedLibrary = std::make_unique<Fanfare::SoundLibraryBrowser>(
          std::move(libActions), Fanfare::SoundLibraryBrowser::Mode::EmbeddedLocal);
      addAndMakeVisible(embeddedLibrary.get());
    }

    resizeLimits.setSizeLimits(kMinOverlayWidth, kMinOverlayHeight, 1680, 1080);
    resizer = std::make_unique<juce::ResizableCornerComponent>(this, &resizeLimits);
    addAndMakeVisible(*resizer);

    startTimerHz(30);
    applyModeVisibility();

    juce::Component::SafePointer<SoundFontComponent> safeInit(this);
    juce::MessageManager::callAsync([safeInit] {
      if (safeInit != nullptr)
        safeInit->maybePromptFirstRunOnboarding();
    });
  }

  ~SoundFontComponent() override {
    stopTimer();
    Fanfare::MidiLearnBus::getInstance().disarmIfOwner(this);
    for (auto &sl : fxCtxSliders) {
      sl.removeMouseListener(this);
      sl.setLookAndFeel(nullptr);
    }
    for (auto &ui : parts) {
      ui.lowKeyBtn.removeMouseListener(this);
      ui.highKeyBtn.removeMouseListener(this);
      ui.velSenseSlider.setLookAndFeel(nullptr);
    }
    for (auto &pb : perfBays) {
      pb.powerBtn.removeMouseListener(this);
      for (auto &k : pb.knobs) {
        k.removeMouseListener(this);
        k.setLookAndFeel(nullptr);
      }
    }
    for (auto &m : mixer) {
      m.powerBtn.removeMouseListener(this);
      m.levelSlider.removeMouseListener(this);
      m.levelSlider.setLookAndFeel(nullptr);
      m.panSlider.removeMouseListener(this);
      m.panSlider.setLookAndFeel(nullptr);
    }
    leslieSpeedBtn.removeMouseListener(this);
    modRateSlider.removeMouseListener(this);
    modRateSlider.setLookAndFeel(nullptr);
    modDepthSlider.removeMouseListener(this);
    modDepthSlider.setLookAndFeel(nullptr);
    leslieMixSlider.removeMouseListener(this);
    leslieMixSlider.setLookAndFeel(nullptr);
    masterSlider.removeMouseListener(this);
    masterSlider.setLookAndFeel(nullptr);
    for (auto &ctrl : controls) {
      ctrl.removeMouseListener(this);
      ctrl.setLookAndFeel(nullptr);
    }
  }

  void refreshEmbeddedLibrary() {
    if (embeddedLibrary != nullptr)
      embeddedLibrary->refreshLibrary();
    for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p)
      refreshBankBox(p);
  }

  void setLibraryCallbacks(std::function<void()> openLibraryCb,
                           std::function<void()> openCloudCb) {
    onOpenLibrary = std::move(openLibraryCb);
    onOpenCloudCatalog = std::move(openCloudCb);
  }

  void updateForHostBounds(const juce::Rectangle<int> &hostBounds) {
    if (minimized) {
      setBounds(hostBounds.getWidth() - 360, 8, 352, 44);
      return;
    }
    applyingHostBounds = true;
    const int maxW = juce::jmax(kMinOverlayWidth, hostBounds.getWidth() - kHostMargin);
    const int maxH = juce::jmax(kMinOverlayHeight, hostBounds.getHeight() - kHostMargin);
    const int w = userResized ? juce::jlimit(kMinOverlayWidth, maxW, getWidth())
                              : juce::jmin(kMaxOverlayWidth, maxW);
    const int h = userResized ? juce::jlimit(kMinOverlayHeight, maxH, getHeight())
                              : juce::jmin(kMaxOverlayHeight, maxH);
    if (overlayDragger.userMoved && getWidth() > 0 && getHeight() > 0) {
      setBounds(getX(), getY(), w, h);
      Fanfare::OverlayDragger::clampToParent(*this);
    } else {
      setBounds(hostBounds.getCentreX() - w / 2, juce::jmax(8, hostBounds.getCentreY() - h / 2), w, h);
    }
    applyingHostBounds = false;
  }

  void paint(juce::Graphics &g) override {
    auto bounds = getLocalBounds().toFloat();
    const auto dark = ThemeManager::getInstance().active().dark;

    juce::ColourGradient sheen(
        ThemeManager::get(Theme::Role::panelAlt).withAlpha(0.98f), bounds.getX(),
        bounds.getY(), ThemeManager::get(Theme::Role::panel).withAlpha(0.98f),
        bounds.getX(), bounds.getBottom(), false);
    g.setFillType(sheen);
    g.fillRoundedRectangle(bounds, 10.0f);

    g.setColour(juce::Colour(0xFFFF7700).withAlpha(dark ? 0.85f : 0.9f));
    g.fillRoundedRectangle(bounds.removeFromTop(3.5f), 2.0f);

    g.setColour(ThemeManager::get(Theme::Role::borderStrong).withAlpha(0.9f));
    g.drawRoundedRectangle(bounds.reduced(0.5f), 10.0f, 1.4f);
    g.setColour(juce::Colours::white.withAlpha(dark ? 0.05f : 0.35f));
    g.drawRoundedRectangle(bounds.reduced(1.8f), 8.6f, 1.0f);

    if (!editMode) {
      // --- PERFORMANCE MODE: Brushed Gunmetal 4-Bay Hardware Rack ---
      if (!rackChassisBounds.isEmpty()) {
        auto cr = rackChassisBounds.toFloat();
        juce::ColourGradient chassis(juce::Colour(0xFF1F252D), cr.getX(), cr.getY(),
                                     juce::Colour(0xFF12161C), cr.getX(), cr.getBottom(), false);
        g.setGradientFill(chassis);
        g.fillRoundedRectangle(cr, 6.0f);
        g.setColour(juce::Colours::white.withAlpha(0.08f));
        g.drawRoundedRectangle(cr.reduced(0.5f), 6.0f, 1.0f);
        Fanfare::paintRackEars(g, cr, 20.0f);
      }

      if (!masterLedBounds.isEmpty())
        Fanfare::paintMasterLedMeter(g, masterLedBounds.toFloat(),
                                     proc.getMasterPeakL(), proc.getMasterPeakR());
      if (!realisticBadgeBounds.isEmpty())
        Fanfare::paintRealisticBadge(g, realisticBadgeBounds.toFloat());
      if (!masterScopeBounds.isEmpty()) {
        std::array<float, Fanfare::SoundFontLayer::kScopePoints> mScope{};
        proc.copyMasterScope(mScope);
        Fanfare::paintLcdScope(g, masterScopeBounds.toFloat(), mScope.data(),
                               (int)mScope.size(), juce::Colour(0xFF64D8FF), proc.enabled.load());
      }

      for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p) {
        const auto &pb = perfBays[(size_t)p];
        if (pb.bayBounds.isEmpty())
          continue;
        const auto r = pb.bayBounds.toFloat();
        const auto col = partAccent(p);
        const bool on = proc.layer(p).active.load(std::memory_order_relaxed);
        const bool isTarget = (activePart == p);

        // Recessed hardware bay plate
        juce::ColourGradient plate(juce::Colour(0xFF171C23), r.getX(), r.getY(),
                                   juce::Colour(0xFF0E1217), r.getX(), r.getBottom(), false);
        g.setGradientFill(plate);
        g.fillRoundedRectangle(r, 6.0f);
        g.setColour(isTarget ? col.withAlpha(0.85f)
                             : (on ? col.withAlpha(0.32f)
                                   : juce::Colours::white.withAlpha(0.10f)));
        g.drawRoundedRectangle(r.reduced(0.5f), 6.0f, isTarget ? 1.5f : 1.0f);

        // Top section header bar ("PART A   SECTION 1")
        auto hdr = r.withHeight(18.0f);
        g.setColour(juce::Colour(0xFF232A34).withAlpha(on ? 0.92f : 0.55f));
        g.fillRoundedRectangle(hdr.reduced(1.0f, 1.0f), 4.0f);
        g.setColour(on ? col.brighter(0.25f) : ThemeManager::get(Theme::Role::textDim));
        g.setFont(BoutiqueLookAndFeel::monoFont(9.0f, true));
        const int loKey = (p == 0) ? proc.partALowNote.load(std::memory_order_relaxed)
                                   : proc.layer(p).lowNote.load(std::memory_order_relaxed);
        const int hiKey = (p == 0) ? proc.partAHighNote.load(std::memory_order_relaxed)
                                   : proc.layer(p).highNote.load(std::memory_order_relaxed);
        const juce::String hdrSuffix =
            (loKey > 0 || hiKey < 127)
                ? (noteNameForKey(loKey) + "-" + noteNameForKey(hiKey))
                : ("TAPE " + juce::String(p + 1));
        g.drawText("DECK " + partLetter(p) + "  " + juce::String::charToString(0x00B7) + "  " + hdrSuffix,
                   hdr.reduced(8.0f, 0.0f), juce::Justification::centredLeft, false);

        // Smoked-glass Cassette Tape Well (spinning reels + center oscilloscope) + warm backlit analog VU meter
        if (!pb.scopeBounds.isEmpty()) {
          std::array<float, Fanfare::SoundFontLayer::kScopePoints> pScope{};
          proc.layer(p).copyScopePoints(pScope);
          const bool hasTape = proc.layer(p).isLoaded() || proc.layer(p).isLoadInProgress();
          Fanfare::paintCassetteDeckWell(g, pb.scopeBounds.toFloat(), col, on,
                                         hasTape, reelAngles[(size_t)p],
                                         currentPresetDisplayForPart(p),
                                         pScope.data(), (int)pScope.size());
        }
        if (!pb.vuBounds.isEmpty())
          Fanfare::paintMiniAnalogVu(g, pb.vuBounds.toFloat(), proc.layer(p).getPeakLevel(), on);

        // Glowing cyan/amber preset readout LCD strip
        if (!pb.presetBarBounds.isEmpty()) {
          const auto pr = pb.presetBarBounds.toFloat();
          g.setColour(juce::Colour(0xFF070C12));
          g.fillRoundedRectangle(pr, 3.5f);
          g.setColour(juce::Colours::white.withAlpha(0.08f));
          g.drawRoundedRectangle(pr.reduced(0.5f), 3.5f, 0.8f);
          const auto pName = currentPresetDisplayForPart(p);
          g.setColour(on ? (pName.startsWith("EMPTY") ? ThemeManager::get(Theme::Role::textDim)
                                                      : juce::Colour(0xFF7BE3FF))
                         : ThemeManager::get(Theme::Role::textDim).withAlpha(0.6f));
          g.setFont(BoutiqueLookAndFeel::condensedFont(11.5f, 0.05f));
          g.drawText(pName, pr.reduced(16.0f, 0.0f), juce::Justification::centred, true);
          // Subtle clickable dropdown indicator on the right of the preset LCD bar
          g.setColour(juce::Colour(0xFF7BE3FF).withAlpha(on ? 0.55f : 0.25f));
          juce::Path chev;
          const float cx = pr.getRight() - 9.0f;
          const float cy = pr.getCentreY();
          chev.startNewSubPath(cx - 3.5f, cy - 1.5f);
          chev.lineTo(cx, cy + 2.5f);
          chev.lineTo(cx + 3.5f, cy - 1.5f);
          g.strokePath(chev, juce::PathStrokeType(1.3f));
        }
      }
      paintNowPlayingCard(g, nowPlayingBounds);
      return;
    }

    // --- EDIT MODE: Always-visible 4-Part Mixer Strip + Dual Pair Editor + FX + EQ ---
    if (!collapsedLibRailBounds.isEmpty()) {
      const auto rr = collapsedLibRailBounds.toFloat();
      g.setColour(juce::Colour(0xFF131922));
      g.fillRoundedRectangle(rr, 5.0f);
      g.setColour(juce::Colour(0xFFFF8C00).withAlpha(0.65f));
      g.fillRoundedRectangle(rr.withWidth(2.5f).reduced(0.0f, 3.0f), 1.2f);
      g.setColour(ThemeManager::get(Theme::Role::border).withAlpha(0.75f));
      g.drawRoundedRectangle(rr.reduced(0.5f), 5.0f, 1.0f);

      // Subtle double-chevron near the top pointing right to signal expand/slide-out
      g.setColour(juce::Colour(0xFFFFA726).withAlpha(0.90f));
      const float cx = rr.getCentreX() + 0.5f;
      const float cy = rr.getY() + 18.0f;
      for (int k = 0; k < 2; ++k) {
        const float ox = (k == 0) ? -3.0f : 1.5f;
        juce::Path chev;
        chev.startNewSubPath(cx + ox - 2.0f, cy - 4.0f);
        chev.lineTo(cx + ox + 2.0f, cy);
        chev.lineTo(cx + ox - 2.0f, cy + 4.0f);
        g.strokePath(chev, juce::PathStrokeType(1.4f));
      }

      // Vertical "LIBRARY" label along the collapsed rail
      {
        juce::Graphics::ScopedSaveState ss(g);
        g.addTransform(juce::AffineTransform::rotation(-juce::MathConstants<float>::halfPi,
                                                       rr.getCentreX(), rr.getCentreY()));
        g.setColour(ThemeManager::get(Theme::Role::textDim).brighter(0.25f));
        g.setFont(BoutiqueLookAndFeel::monoFont(9.5f, true));
        g.drawText("LIBRARY",
                   juce::Rectangle<float>(rr.getCentreX() - 48.0f, rr.getCentreY() - 10.0f, 96.0f, 20.0f),
                   juce::Justification::centred, false);
      }
    }

    for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p) {
      const auto &cb = mixer[p].cardBounds;
      if (cb.isEmpty())
        continue;
      const auto col = partAccent(p);
      const bool on = proc.layer(p).active.load(std::memory_order_relaxed);
      const bool isTarget = (activePart == p);
      g.setColour(juce::Colour(0xFF0E1217).withAlpha(on ? 0.95f : 0.55f));
      g.fillRoundedRectangle(cb.toFloat(), 5.0f);
      g.setColour(isTarget ? col.withAlpha(0.85f)
                           : (on ? col.withAlpha(0.32f)
                                 : ThemeManager::get(Theme::Role::border).withAlpha(0.55f)));
      g.drawRoundedRectangle(cb.toFloat().reduced(0.5f), 5.0f, isTarget ? 1.4f : 1.0f);
    }

    // All 4 part bays simultaneously in a 2x2 Quad Grid (A/B top, C/D bottom)
    for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p) {
      const auto &bayRect = parts[(size_t)p].bayBounds;
      if (bayRect.isEmpty())
        continue;
      auto r = bayRect.toFloat();
      const juce::Colour accent = partAccent(p);
      const bool isTarget = (activePart == p);
      const bool partEnabled = proc.layer(p).active.load(std::memory_order_relaxed);
      g.setColour(juce::Colour(0xFF0E1217).withAlpha(partEnabled ? 0.95f : 0.55f));
      g.fillRoundedRectangle(r, 6.0f);
      g.setColour(isTarget ? accent.withAlpha(0.78f)
                           : ThemeManager::get(Theme::Role::border).withAlpha(0.6f));
      g.drawRoundedRectangle(r.reduced(0.5f), 6.0f, isTarget ? 1.4f : 1.0f);

      if (!parts[(size_t)p].adsrBounds.isEmpty()) {
        const int base = p * 8;
        Fanfare::paintAdsrCurve(g, parts[(size_t)p].adsrBounds.toFloat(),
                                controlValue(base + 0), controlValue(base + 1),
                                controlValue(base + 2), controlValue(base + 3),
                                partEnabled ? accent : accent.withAlpha(0.35f));
      }
    }

    // Shared FX & 3-Band EQ section frames
    for (const auto &sec : fxSectionBoxes) {
      if (sec.bounds.isEmpty())
        continue;
      auto r = sec.bounds.toFloat();
      g.setColour(juce::Colours::black.withAlpha(dark ? 0.24f : 0.06f));
      g.fillRoundedRectangle(r, 6.0f);
      g.setColour(ThemeManager::get(Theme::Role::border).withAlpha(0.55f));
      g.drawRoundedRectangle(r.reduced(0.5f), 6.0f, 1.0f);
      g.setColour(sec.accent.withAlpha(0.85f));
      g.setFont(BoutiqueLookAndFeel::monoFont(9.0f));
      g.drawText(sec.title, r.withHeight(14.0f).reduced(8, 0),
                 juce::Justification::centredLeft, false);
    }

    if (!eqCurveBounds.isEmpty()) {
      Fanfare::paintEqResponseCurve(g, eqCurveBounds.toFloat(),
                                    controlValue(kEqControlStart + 0), controlValue(kEqControlStart + 1),
                                    controlValue(kEqControlStart + 2), controlValue(kEqControlStart + 3),
                                    controlValue(kEqControlStart + 4), controlValue(kEqControlStart + 5),
                                    partAccent(activePart));
    }
  }

  void paintOverChildren(juce::Graphics &g) override {
    if (!editMode)
      return;
    // Highlighted amber pill tint + border on "To Perform Mode" so it stands out cleanly
    {
      auto eb = editModeBtn.getBounds().toFloat();
      if (!eb.isEmpty() && editModeBtn.isVisible()) {
        g.setColour(juce::Colour(0xFFFF8C00).withAlpha(0.28f));
        g.fillRoundedRectangle(eb.reduced(0.5f), 4.0f);
        g.setColour(juce::Colour(0xFFFFA726));
        g.drawRoundedRectangle(eb.reduced(0.75f), 4.0f, 1.4f);
      }
    }
    if (drawerBackdrop.isVisible())
      return;
    auto pfx = const_cast<Fanfare::SoundFontProcessor&>(proc).partFx(activePart);
    const bool activeFlags[4] = {
        pfx.ampType.load(std::memory_order_relaxed) > 0 && pfx.ampMix.load(std::memory_order_relaxed) > 0.005f,
        pfx.chorusMix.load(std::memory_order_relaxed) > 0.005f,
        pfx.delayMix.load(std::memory_order_relaxed) > 0.005f,
        proc.reverbMix.load(std::memory_order_relaxed) > 0.005f &&
            pfx.reverbSend.load(std::memory_order_relaxed) > 0.005f};
    static const juce::Colour tabCols[4] = {
        juce::Colour(0xFFFF9800), juce::Colour(0xFF26A69A),
        juce::Colour(0xFF29B6F6), juce::Colour(0xFFAB47BC)};
    for (int t = 0; t < 4; ++t) {
      auto tb = fxTabBtns[(size_t)t].getBounds().toFloat();
      if (tb.isEmpty() || !fxTabBtns[(size_t)t].isVisible())
        continue;
      if (activeFlags[t]) {
        g.setColour(tabCols[t].withAlpha(0.26f));
        g.fillRoundedRectangle(tb.reduced(0.5f), 4.0f);
        g.setColour(tabCols[t]);
        g.fillEllipse(tb.getRight() - 9.0f, tb.getCentreY() - 2.5f, 5.0f, 5.0f);
      }
      if (t == activeFxTab) {
        g.setColour(tabCols[t].brighter(0.25f));
        g.drawRoundedRectangle(tb.reduced(0.75f), 4.0f, 1.5f);
      } else if (activeFlags[t]) {
        g.setColour(tabCols[t].withAlpha(0.65f));
        g.drawRoundedRectangle(tb.reduced(0.75f), 4.0f, 1.0f);
      }
    }
  }

  void resized() override {
    auto bounds = getLocalBounds().reduced(10);
    const int gap = 8;

    if (!editMode) {
      // --- PERFORMANCE MODE: Brushed Gunmetal Hardware Rack + Embedded Library ---
      rackChassisBounds = bounds.removeFromTop(286);
      auto rackInner = rackChassisBounds.reduced(26, 6);

      // Rack Top Header: REALISTIC | Brand | Master LED | Master Scope | Master Vol | Voices | EDIT | Save | Panic | ON | X
      auto header = rackInner.removeFromTop(32);
      const bool compactHeader = (rackInner.getWidth() < 1040);
      realisticBadgeBounds = header.removeFromLeft(compactHeader ? 82 : 96).reduced(0, 4);
      header.removeFromLeft(4);
      auto brandBox = header.removeFromLeft(compactHeader ? 76 : 92);
      titleLbl.setBounds(brandBox.withHeight(20));
      subtitleLbl.setBounds(brandBox.withTrimmedTop(19));
      masterLedBounds = header.removeFromLeft(compactHeader ? 86 : 116).reduced(0, 6);
      header.removeFromLeft(6);
      if (compactHeader) {
        masterScopeBounds = {};
      } else {
        masterScopeBounds = header.removeFromLeft(juce::jmin(190, juce::jmax(100, header.getWidth() - 560))).reduced(0, 2);
        header.removeFromLeft(10);
      }

      masterLbl.setBounds(header.removeFromLeft(compactHeader ? 62 : 72));
      masterSlider.setBounds(header.removeFromLeft(compactHeader ? 76 : 94).reduced(0, 4));
      header.removeFromLeft(6);

      voicePillLbl.setBounds(header.removeFromLeft(compactHeader ? 58 : 68).reduced(0, 5));
      closeBtn.setBounds(header.removeFromRight(30).reduced(0, 3));
      popOutBtn.setBounds(header.removeFromRight(40).reduced(0, 3));
      header.removeFromRight(3);
      powerBtn.setBounds(header.removeFromRight(46).reduced(0, 3));
      panicBtn.setBounds(header.removeFromRight(56).reduced(0, 3));
      header.removeFromRight(4);
      savePatchBtn.setBounds(header.removeFromRight(compactHeader ? 82 : 94).reduced(0, 3));
      header.removeFromRight(4);
      initSoundBtn.setBounds(header.removeFromRight(compactHeader ? 70 : 78).reduced(0, 3));
      header.removeFromRight(4);
      editModeBtn.setBounds(header.removeFromRight(60).reduced(0, 3));

      rackInner.removeFromTop(6);

      // 4 Side-by-Side Hardware Bays (PART A | PART B | PART C | PART D)
      const int bayGap = 8;
      const int bayW = (rackInner.getWidth() - bayGap * 3) / 4;
      for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p) {
        auto bay = (p == 3) ? rackInner : rackInner.removeFromLeft(bayW);
        if (p < 3)
          rackInner.removeFromLeft(bayGap);
        auto &pb = perfBays[(size_t)p];
        pb.bayBounds = bay;

        auto inner = bay.reduced(7, 4);
        auto topBar = inner.removeFromTop(18);
        pb.editBtn.setBounds(topBar.removeFromRight(42).reduced(0, 1));
        topBar.removeFromRight(4);
        pb.powerBtn.setBounds(topBar.removeFromRight(44).reduced(0, 1));

        inner.removeFromTop(4);
        auto lcdRow = inner.removeFromTop(54);
        const int vuW = juce::jmin(92, (lcdRow.getWidth() * 38) / 100);
        pb.vuBounds = lcdRow.removeFromRight(vuW);
        lcdRow.removeFromRight(5);
        pb.scopeBounds = lcdRow;

        inner.removeFromTop(4);
        pb.presetBarBounds = inner.removeFromTop(21);

        inner.removeFromTop(5);
        const int ctrlW = inner.getWidth() / 4;
        for (int k = 0; k < 4; ++k) {
          auto cell = (k == 3) ? inner : inner.removeFromLeft(ctrlW);
          pb.labels[(size_t)k].setBounds(cell.removeFromBottom(14));
          if (k == 3) {
            pb.knobs[(size_t)k].setBounds(
                cell.withSizeKeepingCentre(24, juce::jmax(56, cell.getHeight() - 2)));
          } else {
            const int ks = juce::jmin(60, juce::jmin(cell.getWidth() - 4, cell.getHeight() - 2));
            pb.knobs[(size_t)k].setBounds(cell.withSizeKeepingCentre(ks, ks));
          }
        }
      }

      bounds.removeFromTop(6);
      auto libBar = bounds.removeFromTop(24);
      banksBtn.setBounds(libBar.removeFromLeft(154));
      libBar.removeFromLeft(6);
      libraryBtn.setBounds(libBar.removeFromLeft(96));
      libPathBtn.setBounds(libBar.removeFromRight(220));

      bounds.removeFromTop(4);
      if (bounds.getHeight() >= 110 && bounds.getWidth() >= 980) {
        const int npW = juce::jlimit(250, 310, (bounds.getWidth() * 24) / 100);
        nowPlayingBounds = bounds.removeFromLeft(npW);
        bounds.removeFromLeft(8);
      } else {
        nowPlayingBounds = {};
      }
      if (embeddedLibrary != nullptr) {
        embeddedLibrary->setVisible(bounds.getHeight() >= 110);
        embeddedLibrary->setBounds(bounds);
      }
      drawerBackdrop.setVisible(false);
      collapsedLibRailBounds = {};

      if (!applyingHostBounds && resizer != nullptr && resizer->isMouseButtonDown())
        userResized = true;
      if (resizer != nullptr) {
        resizer->setBounds(getWidth() - 18, getHeight() - 18, 16, 16);
        resizer->toFront(false);
      }
      return;
    }

    // --- EDIT MODE: Full Sound Editor ---
    rackChassisBounds = {};
    masterLedBounds = {};
    masterScopeBounds = {};

    // Header Bar: [LIB toggle] | Brand | Master Vol Slider | Voices | PERFORM | Actions
    auto header = bounds.removeFromTop(28);
    sidebarToggleBtn.setBounds(header.removeFromLeft(58).reduced(0, 2));
    header.removeFromLeft(6);
    auto brandBox = header.removeFromLeft(96);
    titleLbl.setBounds(brandBox.withHeight(18));
    subtitleLbl.setBounds(brandBox.withTrimmedTop(17));
    header.removeFromLeft(6);

    masterLbl.setBounds(header.removeFromLeft(74));
    masterSlider.setBounds(header.removeFromLeft(110).reduced(0, 3));
    header.removeFromLeft(8);

    voicePillLbl.setBounds(header.removeFromLeft(70).reduced(0, 4));
    closeBtn.setBounds(header.removeFromRight(32).reduced(0, 2));
    popOutBtn.setBounds(header.removeFromRight(42).reduced(0, 2));
    header.removeFromRight(3);
    powerBtn.setBounds(header.removeFromRight(48).reduced(0, 2));
    panicBtn.setBounds(header.removeFromRight(60).reduced(0, 2));
    header.removeFromRight(4);
    savePatchBtn.setBounds(header.removeFromRight(94).reduced(0, 2));
    header.removeFromRight(4);
    initSoundBtn.setBounds(header.removeFromRight(80).reduced(0, 2));
    header.removeFromRight(6);
    editModeBtn.setBounds(header.removeFromRight(126).reduced(0, 2));

    bounds.removeFromTop(5);

    // Collapsible full-height Left Patch & Library Sidebar (docked when wide, slide-over drawer when narrow)
    const auto fullBodyBounds = bounds;
    isNarrowEditLayout = (bounds.getWidth() < 1020);
    if (!isNarrowEditLayout)
      libraryDrawerOpen = false;
    const bool libVisible = isNarrowEditLayout ? libraryDrawerOpen : librarySidebarOpen;
    sidebarToggleBtn.setButtonText(libVisible ? "<< LIB" : "LIB >>");

    if (libVisible && !isNarrowEditLayout) {
      collapsedLibRailBounds = {};
      drawerBackdrop.setVisible(false);
      const int sideW = juce::jlimit(295, 355, (bounds.getWidth() * 23) / 100);
      auto sideArea = bounds.removeFromLeft(sideW);
      bounds.removeFromLeft(gap);

      auto sideTop = sideArea.removeFromTop(24);
      const int halfBtn = (sideTop.getWidth() - 4) / 2;
      banksBtn.setVisible(true);
      libraryBtn.setVisible(true);
      libPathBtn.setVisible(false);
      banksBtn.setBounds(sideTop.removeFromLeft(halfBtn));
      sideTop.removeFromLeft(4);
      libraryBtn.setBounds(sideTop);
      sideArea.removeFromTop(4);
      if (embeddedLibrary != nullptr) {
        embeddedLibrary->setVisible(true);
        embeddedLibrary->setBounds(sideArea);
      }
    } else {
      collapsedLibRailBounds = bounds.removeFromLeft(22);
      bounds.removeFromLeft(5);

      if (libVisible && isNarrowEditLayout) {
        const int drawerW = juce::jlimit(270, 330, (fullBodyBounds.getWidth() * 36) / 100);
        drawerBackdrop.drawerWidth = drawerW;
        drawerBackdrop.setBounds(fullBodyBounds);
        drawerBackdrop.setVisible(true);
        drawerBackdrop.toFront(false);

        auto sideArea = fullBodyBounds.withWidth(drawerW).reduced(7, 6);
        auto sideTop = sideArea.removeFromTop(24);
        const int halfBtn = (sideTop.getWidth() - 4) / 2;
        banksBtn.setVisible(true);
        libraryBtn.setVisible(true);
        libPathBtn.setVisible(false);
        banksBtn.setBounds(sideTop.removeFromLeft(halfBtn));
        sideTop.removeFromLeft(4);
        libraryBtn.setBounds(sideTop);
        banksBtn.toFront(false);
        libraryBtn.toFront(false);
        sideArea.removeFromTop(4);
        if (embeddedLibrary != nullptr) {
          embeddedLibrary->setVisible(true);
          embeddedLibrary->setBounds(sideArea);
          embeddedLibrary->toFront(false);
        }
      } else {
        drawerBackdrop.setVisible(false);
        banksBtn.setVisible(false);
        libraryBtn.setVisible(false);
        libPathBtn.setVisible(false);
        if (embeddedLibrary != nullptr)
          embeddedLibrary->setVisible(false);
      }
    }

    // Always-visible 4-Part Mixer Strip (A | B | C | D: Power + Level + Pan)
    auto mixRow = bounds.removeFromTop(30);
    const int cardGap = 6;
    const int cardW = (mixRow.getWidth() - cardGap * 3) / 4;
    for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p) {
      auto card = (p == 3) ? mixRow : mixRow.removeFromLeft(cardW);
      if (p < 3)
        mixRow.removeFromLeft(cardGap);
      mixer[p].cardBounds = card;
      auto inner = card.reduced(5, 3);
      mixer[p].powerBtn.setBounds(inner.removeFromLeft(44));
      inner.removeFromLeft(5);
      const int halfMix = (inner.getWidth() - 6) / 2;
      auto lvlArea = inner.removeFromLeft(halfMix);
      inner.removeFromLeft(6);
      auto panArea = inner;
      mixer[p].levelLbl.setBounds(lvlArea.removeFromLeft(42));
      mixer[p].levelSlider.setBounds(lvlArea);
      mixer[p].panLbl.setBounds(panArea.removeFromLeft(36));
      mixer[p].panSlider.setBounds(panArea);
    }

    bounds.removeFromTop(5);

    // 2x2 Quad Grid: Row 1 = Part A | Part B, Row 2 = Part C | Part D (ALL 4 VISIBLE, FULL VERTICAL HEIGHT!)
    const int fxH = juce::jlimit(104, 134, (bounds.getHeight() * 20) / 100);
    const int availForBays = bounds.getHeight() - fxH - 12;
    const int rowH = juce::jlimit(145, 310, availForBays / 2);
    const int halfW = (bounds.getWidth() - gap) / 2;
    auto row1 = bounds.removeFromTop(rowH);
    parts[0].bayBounds = row1.removeFromLeft(halfW);
    row1.removeFromLeft(gap);
    parts[1].bayBounds = row1;

    bounds.removeFromTop(5);
    auto row2 = bounds.removeFromTop(rowH);
    parts[2].bayBounds = row2.removeFromLeft(halfW);
    row2.removeFromLeft(gap);
    parts[3].bayBounds = row2;

    for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p) {
      auto &ui = parts[(size_t)p];
      auto inner = ui.bayBounds.reduced(8, 5);
      auto topRow = inner.removeFromTop(22);
      ui.targetBtn.setBounds(topRow.removeFromLeft(52));
      topRow.removeFromLeft(4);
      ui.initPartBtn.setBounds(topRow.removeFromRight(40));
      topRow.removeFromRight(4);
      ui.loadBtn.setBounds(topRow.removeFromRight(46));
      topRow.removeFromRight(4);
      ui.bankBox.setBounds(topRow);

      inner.removeFromTop(4);
      auto midRow = inner.removeFromTop(21);
      ui.highKeyBtn.setBounds(midRow.removeFromRight(48));
      midRow.removeFromRight(2);
      ui.lowKeyBtn.setBounds(midRow.removeFromRight(48));
      midRow.removeFromRight(4);
      ui.filterBox.setBounds(midRow.removeFromRight(78));
      midRow.removeFromRight(4);
      ui.presetBox.setBounds(midRow);

      inner.removeFromTop(4);
      auto botRow = inner.removeFromBottom(20);
      ui.velSenseSlider.setBounds(botRow.removeFromRight(68).reduced(0, 2));
      botRow.removeFromRight(2);
      ui.velSenseLbl.setBounds(botRow.removeFromRight(76));
      botRow.removeFromRight(4);
      ui.velCurveBox.setBounds(botRow.removeFromRight(90));
      botRow.removeFromRight(6);
      ui.statusLbl.setBounds(botRow);
      inner.removeFromBottom(3);

      // Compact EG/ADSR diagram on the LEFT right beside the ADSR sliders
      const int adsrW = juce::jmin(126, inner.getWidth() / 4);
      auto adsrCol = inner.removeFromLeft(adsrW);
      const int adsrH = juce::jlimit(48, 76, adsrCol.getHeight() / 2 + 12);
      ui.adsrBounds = adsrCol.withSizeKeepingCentre(adsrCol.getWidth(), adsrH);
      inner.removeFromLeft(6);
      layoutControlsInArea(inner, p * 8, 8, true);
    }

    bounds.removeFromTop(5);

    // Mod FX (Tremolo / Leslie 122) + Shared FX (6 faders) + Interactive 3-Band EQ (draggable curve + 6 knobs)
    auto fxRow = bounds.removeFromTop(fxH);
    const int modW = juce::jmin(246, (fxRow.getWidth() * 19) / 100);
    const int fxW = (fxRow.getWidth() * 30) / 100;
    fxSectionBoxes[0] = {fxRow.removeFromLeft(modW), "SHARED MOD (TREM / LESLIE)", juce::Colour(0xFFE8C882)};
    fxRow.removeFromLeft(gap);
    fxSectionBoxes[1] = {fxRow.removeFromLeft(fxW),
                         "PART " + partLetter(activePart) + " FX  (REV SHARED)",
                         partAccent(activePart)};
    fxRow.removeFromLeft(gap);
    fxSectionBoxes[2] = {fxRow,
                         "PART " + partLetter(activePart) + " 3-BAND EQ  (DRAG POINTS)",
                         partAccent(activePart)};

    {
      auto modInner = fxSectionBoxes[0].bounds.withTrimmedTop(15).reduced(6, 2);
      auto leftStack = modInner.removeFromLeft(juce::jmin(86, (modInner.getWidth() * 40) / 100));
      modTypeBox.setBounds(leftStack.removeFromTop(23));
      leftStack.removeFromTop(5);
      leslieSpeedBtn.setBounds(leftStack.removeFromTop(23));
      modInner.removeFromLeft(6);
      const int colW = modInner.getWidth() / 3;
      auto rCol = modInner.removeFromLeft(colW);
      auto dCol = modInner.removeFromLeft(colW);
      auto mCol = modInner;
      modRateLbl.setBounds(rCol.removeFromBottom(14));
      modRateSlider.setBounds(rCol.withSizeKeepingCentre(22, juce::jmax(30, rCol.getHeight() - 1)));
      modDepthLbl.setBounds(dCol.removeFromBottom(14));
      modDepthSlider.setBounds(dCol.withSizeKeepingCentre(22, juce::jmax(30, dCol.getHeight() - 1)));
      leslieMixLbl.setBounds(mCol.removeFromBottom(14));
      leslieMixSlider.setBounds(mCol.withSizeKeepingCentre(22, juce::jmax(30, mCol.getHeight() - 1)));
    }
    {
      auto fxInner = fxSectionBoxes[1].bounds.withTrimmedTop(15).reduced(6, 2);
      auto tabRow = fxInner.removeFromTop(20);
      const int tabGap = 3;
      const int tabW = (tabRow.getWidth() - tabGap * 3) / 4;
      for (int t = 0; t < 4; ++t) {
        fxTabBtns[(size_t)t].setBounds(tabRow.removeFromLeft(tabW));
        if (t < 3)
          tabRow.removeFromLeft(tabGap);
      }
      fxInner.removeFromTop(4);
      auto leftType = fxInner.removeFromLeft(juce::jmin(112, (fxInner.getWidth() * 34) / 100));
      fxTypeBox.setBounds(leftType.removeFromTop(24));
      fxInner.removeFromLeft(6);

      const int visibleCount = (activeFxTab == 1 && proc.partFx(activePart).chorusType.load() == 0) ? 3 : 4;
      const int colW = fxInner.getWidth() / juce::jmax(1, visibleCount);
      for (int s = 0; s < 4; ++s) {
        const bool show = editMode && (s < visibleCount);
        fxCtxSliders[(size_t)s].setVisible(show);
        fxCtxLabels[(size_t)s].setVisible(show);
        if (show) {
          auto col = fxInner.removeFromLeft(colW);
          fxCtxLabels[(size_t)s].setBounds(col.removeFromBottom(14));
          const int fw = juce::jmin(24, juce::jmax(18, col.getWidth() - 6));
          fxCtxSliders[(size_t)s].setBounds(col.withSizeKeepingCentre(fw, juce::jmax(30, col.getHeight() - 1)));
        }
      }
    }
    {
      auto eqInner = fxSectionBoxes[2].bounds.withTrimmedTop(14).reduced(6, 2);
      eqCurveBounds = eqInner.removeFromLeft(juce::jmin(230, (eqInner.getWidth() * 36) / 100));
      eqInner.removeFromLeft(8);
      layoutControlsInArea(eqInner, kEqControlStart, 6, false);
    }

    if (!applyingHostBounds && resizer != nullptr && resizer->isMouseButtonDown())
      userResized = true;
    if (resizer != nullptr) {
      resizer->setBounds(getWidth() - 18, getHeight() - 18, 16, 16);
      resizer->toFront(false);
    }
  }

private:
  void layoutControlsInArea(juce::Rectangle<int> area, int startIdx, int count, bool verticalFaders) {
    const int maxCellW = verticalFaders ? 56 : 74;
    const int kw = juce::jmin(maxCellW, area.getWidth() / juce::jmax(1, count));
    const int totalUsed = kw * count;
    auto packed = area.withSizeKeepingCentre(totalUsed, area.getHeight());
    for (int j = 0; j < count; ++j) {
      const int idx = startIdx + j;
      auto cell = packed.removeFromLeft(kw);
      auto labelArea = cell.removeFromBottom(15);
      controlLabels[(size_t)idx].setBounds(labelArea);
      if (verticalFaders) {
        const int faderW = juce::jmin(24, juce::jmax(18, cell.getWidth() - 6));
        controls[(size_t)idx].setBounds(
            cell.withSizeKeepingCentre(faderW, juce::jmax(34, cell.getHeight() - 1)));
      } else {
        const int knobSize = juce::jmin(62, cell.getHeight() - 1);
        controls[(size_t)idx].setBounds(cell.withSizeKeepingCentre(knobSize, knobSize));
      }
    }
  }

  static juce::String partLetter(int p) {
    static constexpr const char *kLetters[4] = {"A", "B", "C", "D"};
    return kLetters[juce::jlimit(0, 3, p)];
  }

  static juce::Colour partAccent(int p) {
    static const juce::Colour kColors[4] = {
        juce::Colour(0xFFFF7700), juce::Colour(0xFF4DB6AC),
        juce::Colour(0xFFE8C882), juce::Colour(0xFF90CAF9)};
    return kColors[juce::jlimit(0, 3, p)];
  }

  void refreshPartTargetButtons() {
    for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p) {
      const bool sel = (activePart == p);
      parts[(size_t)p].targetBtn.setButtonText("PART " + partLetter(p));
      parts[(size_t)p].targetBtn.setColour(
          juce::TextButton::buttonColourId,
          sel ? partAccent(p).darker(0.30f) : ThemeManager::get(Theme::Role::panel));
    }
    fxSectionBoxes[1].title = "PART " + partLetter(activePart) + " FX  (REV SHARED)";
    fxSectionBoxes[1].accent = partAccent(activePart);
    fxSectionBoxes[2].title = "PART " + partLetter(activePart) + " 3-BAND EQ  (DRAG POINTS)";
    fxSectionBoxes[2].accent = partAccent(activePart);
    refreshContextFxUi();
    for (int i = kEqControlStart; i < kTotalControls; ++i) {
      controls[(size_t)i].setValue(controlValue(i), juce::dontSendNotification);
      updateControlLabel(i);
    }
    repaint();
  }

  void setEditMode(bool enable, int focusPart = -1) {
    soundPickerPopover.reset();
    editMode = enable;
    if (!editMode) {
      keyLearnPart = -1;
      Fanfare::MidiLearnBus::getInstance().disarmIfOwner(this);
    }
    if (focusPart >= 0 && focusPart < Fanfare::SoundFontProcessor::kNumParts)
      activePart = focusPart;
    applyModeVisibility();
    syncControlsFromProc();
    refreshMixerButtons();
    refreshPartTargetButtons();
    resized();
    repaint();
  }

  void applyModeVisibility() {
    editModeBtn.setButtonText(editMode ? "To Perform Mode" : "EDIT");
    editModeBtn.setColour(juce::TextButton::buttonColourId,
                          editMode ? juce::Colour(0xFFD96B00) : juce::Colour(0xFF28557A));
    editModeBtn.setColour(juce::TextButton::textColourOffId, juce::Colours::white);
    sidebarToggleBtn.setVisible(editMode);
    if (!editMode) {
      banksBtn.setVisible(true);
      libraryBtn.setVisible(true);
      libPathBtn.setVisible(true);
    }

    for (auto &pb : perfBays) {
      pb.powerBtn.setVisible(!editMode);
      pb.editBtn.setVisible(!editMode);
      for (auto &k : pb.knobs)
        k.setVisible(!editMode);
      for (auto &l : pb.labels)
        l.setVisible(!editMode);
    }

    for (auto &m : mixer) {
      m.powerBtn.setVisible(editMode);
      m.levelSlider.setVisible(editMode);
      m.levelLbl.setVisible(editMode);
      m.panSlider.setVisible(editMode);
      m.panLbl.setVisible(editMode);
    }
    for (auto &sl : fxCtxSliders) {
      sl.removeMouseListener(this);
      sl.setLookAndFeel(nullptr);
    }
    for (auto &ui : parts) {
      ui.targetBtn.setVisible(editMode);
      ui.loadBtn.setVisible(editMode);
      ui.initPartBtn.setVisible(editMode);
      ui.bankBox.setVisible(editMode);
      ui.presetBox.setVisible(editMode);
      ui.filterBox.setVisible(editMode);
      ui.lowKeyBtn.setVisible(editMode);
      ui.highKeyBtn.setVisible(editMode);
      ui.velCurveBox.setVisible(editMode);
      ui.velSenseSlider.setVisible(editMode);
      ui.velSenseLbl.setVisible(editMode);
      ui.statusLbl.setVisible(editMode);
    }
    for (int i = 0; i < kTotalControls; ++i) {
      const bool isLegacyFx = (i >= kFxControlStart && i < kEqControlStart);
      controls[(size_t)i].setVisible(editMode && !isLegacyFx);
      controlLabels[(size_t)i].setVisible(editMode && !isLegacyFx);
    }
    for (int t = 0; t < 4; ++t)
      fxTabBtns[(size_t)t].setVisible(editMode);
    fxTypeBox.setVisible(editMode);
    for (int s = 0; s < 4; ++s) {
      fxCtxSliders[(size_t)s].setVisible(editMode);
      fxCtxLabels[(size_t)s].setVisible(editMode);
    }
    if (editMode)
      refreshContextFxUi();
    modTypeBox.setVisible(editMode);
    leslieSpeedBtn.setVisible(editMode);
    modRateSlider.setVisible(editMode);
    modRateLbl.setVisible(editMode);
    modDepthSlider.setVisible(editMode);
    modDepthLbl.setVisible(editMode);
    leslieMixSlider.setVisible(editMode);
    leslieMixLbl.setVisible(editMode);
  }

  juce::String currentPresetDisplayForPart(int p) const {
    const auto &layer = proc.layer(p);
    if (layer.isLoadInProgress())
      return "LOADING " + layer.loadTargetName() + "...";
    if (!layer.isLoaded())
      return "EMPTY - PICK A SOUND";
    const int b = (p == 0) ? proc.bank.load() : layer.bank.load();
    const int pr = (p == 0) ? proc.preset.load() : layer.preset.load();
    const int count = layer.presetCount();
    for (int i = 0; i < count; ++i) {
      if (layer.presetBankNumber(i) == b && layer.presetProgramNumber(i) == pr) {
        const auto nm = layer.presetName(i);
        if (nm.isNotEmpty())
          return nm.toUpperCase();
      }
    }
    return juce::URL::removeEscapeChars(layer.loadedFile().getFileNameWithoutExtension()).toUpperCase();
  }

  void updatePerfKnobLabel(int p, int k) {
    if (p < 0 || p >= Fanfare::SoundFontProcessor::kNumParts || k < 0 || k >= 4)
      return;
    const float v = static_cast<float>(perfBays[(size_t)p].knobs[(size_t)k].getValue());
    juce::String txt;
    if (k == 0) {
      txt = "LVL " + juce::String(juce::roundToInt(v * 100.0f)) + "%";
    } else if (k == 1) {
      const int pi = juce::roundToInt(std::abs(v) * 100.0f);
      txt = (v < -0.02f) ? ("L" + juce::String(pi)) : ((v > 0.02f) ? ("R" + juce::String(pi)) : "CENTER");
    } else if (k == 2) {
      txt = "FLT " + juce::String(juce::roundToInt(v * 100.0f)) + "%";
    } else {
      const int st = juce::roundToInt(v);
      txt = "TUNE " + juce::String(st > 0 ? "+" : "") + juce::String(st);
    }
    perfBays[(size_t)p].labels[(size_t)k].setText(txt, juce::dontSendNotification);
  }

  void refreshMixerButtons() {
    for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p) {
      const bool on = proc.layer(p).active.load(std::memory_order_relaxed);
      const auto btnCol = on ? partAccent(p).darker(0.25f)
                             : ThemeManager::get(Theme::Role::bypassed);
      mixer[p].powerBtn.setToggleState(on, juce::dontSendNotification);
      mixer[p].powerBtn.setButtonText(partLetter(p) + (on ? ":ON" : ":OFF"));
      mixer[p].powerBtn.setColour(juce::TextButton::buttonColourId, btnCol);

      perfBays[(size_t)p].powerBtn.setToggleState(on, juce::dontSendNotification);
      perfBays[(size_t)p].powerBtn.setButtonText(on ? "ON" : "OFF");
      perfBays[(size_t)p].powerBtn.setColour(juce::TextButton::buttonColourId,
                                             on ? juce::Colour(0xFF1F7FA8)
                                                : ThemeManager::get(Theme::Role::bypassed));
    }
  }

  void updateMixerLabels(int p) {
    if (p < 0 || p >= Fanfare::SoundFontProcessor::kNumParts)
      return;
    const int pct = juce::roundToInt(static_cast<float>(mixer[p].levelSlider.getValue()) * 100.0f);
    mixer[p].levelLbl.setText("L:" + juce::String(pct) + "%", juce::dontSendNotification);
    const float pan = static_cast<float>(mixer[p].panSlider.getValue());
    const int panInt = juce::roundToInt(std::abs(pan) * 100.0f);
    juce::String panStr = "C";
    if (pan < -0.02f)
      panStr = "L" + juce::String(panInt);
    else if (pan > 0.02f)
      panStr = "R" + juce::String(panInt);
    mixer[p].panLbl.setText("P:" + panStr, juce::dontSendNotification);
  }

  void refreshModFxUi() {
    const int mode = juce::jlimit(0, 2, proc.modFxType.load(std::memory_order_relaxed));
    const bool fast = proc.leslieFast.load(std::memory_order_relaxed);
    modTypeBox.setSelectedId(mode + 1, juce::dontSendNotification);
    leslieSpeedBtn.setToggleState(fast, juce::dontSendNotification);
    leslieSpeedBtn.setEnabled(mode == Fanfare::SoundFontFxChain::ModLeslie);
    leslieSpeedBtn.setButtonText(fast ? "FAST" : "SLOW");
    leslieSpeedBtn.setColour(juce::TextButton::buttonColourId,
                             mode != Fanfare::SoundFontFxChain::ModLeslie
                                 ? ThemeManager::get(Theme::Role::panel)
                                 : (fast ? juce::Colour(0xFFB35300) : juce::Colour(0xFF2B6E68)));
    const bool active = (mode != Fanfare::SoundFontFxChain::ModOff);
    const bool isLeslie = (mode == Fanfare::SoundFontFxChain::ModLeslie);
    modRateSlider.setEnabled(active);
    modDepthSlider.setEnabled(active);
    leslieMixSlider.setEnabled(isLeslie);
    modRateLbl.setText(isLeslie ? "DRIVE" : "RATE",
                       juce::dontSendNotification);
    modDepthLbl.setText(isLeslie ? "WIDTH" : "DEPTH",
                        juce::dontSendNotification);
    const int mixPct = juce::roundToInt(proc.leslieMix.load(std::memory_order_relaxed) * 100.0f);
    leslieMixLbl.setText(isLeslie ? ("MIX " + juce::String(mixPct) + "%") : "MIX",
                         juce::dontSendNotification);
  }

  static juce::String mixerActiveParamId(int p) {
    static constexpr const char *kIds[4] = {"partA_active", "partB_active", "partC_active", "partD_active"};
    return kIds[juce::jlimit(0, 3, p)];
  }

  void updateTopMixLabels() {
    for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p)
      updateMixerLabels(p);
    const float rawGain = static_cast<float>(masterSlider.getValue());
    if (rawGain <= 0.005f) {
      masterLbl.setText("VOL OFF", juce::dontSendNotification);
    } else {
      const float db = (rawGain < 0.5f) ? (-60.0f * (1.0f - (rawGain / 0.5f)))
                                        : ((rawGain - 0.5f) * 24.0f);
      masterLbl.setText(juce::String("VOL ") + (db > 0.05f ? "+" : "") + juce::String(db, 1) + "dB",
                        juce::dontSendNotification);
    }
  }

  void configureControlRange(int i) {
    auto &c = controls[(size_t)i];
    const int localInPart = (i < kFxControlStart) ? (i % 8) : -1;
    if (localInPart == 6) {
      c.setRange(-24.0, 24.0, 1.0);
      c.setDoubleClickReturnValue(true, 0.0);
      c.setVelocityBasedMode(true);
      c.setVelocityModeParameters(0.65, 1, 0.08, true);
      return;
    }
    if (localInPart == 7) {
      c.setRange(-100.0, 100.0, 1.0);
      c.setDoubleClickReturnValue(true, 0.0);
      c.setVelocityBasedMode(true);
      c.setVelocityModeParameters(0.65, 1, 0.08, true);
      return;
    }
    const int fxOff = i - kFxControlStart;
    switch (fxOff) {
    case 2: // DELAY TIME ms
      c.setRange(40.0, 800.0, 1.0);
      c.setDoubleClickReturnValue(true, 320.0);
      break;
    case 3: // DELAY FDBK
      c.setRange(0.0, 0.80, 0.01);
      c.setDoubleClickReturnValue(true, 0.35);
      break;
    case 6: // EQ LOW FREQ
      c.setRange(40.0, 400.0, 1.0);
      c.setSkewFactorFromMidPoint(120.0);
      c.setDoubleClickReturnValue(true, 110.0);
      break;
    case 8: // EQ MID FREQ
      c.setRange(250.0, 6000.0, 1.0);
      c.setSkewFactorFromMidPoint(1200.0);
      c.setDoubleClickReturnValue(true, 1200.0);
      break;
    case 10: // EQ HIGH FREQ
      c.setRange(2000.0, 16000.0, 10.0);
      c.setSkewFactorFromMidPoint(6000.0);
      c.setDoubleClickReturnValue(true, 6500.0);
      break;
    case 7: // EQ LOW GAIN
    case 9: // EQ MID GAIN
    case 11: // EQ HIGH GAIN
      c.setRange(-12.0, 12.0, 0.1);
      c.setDoubleClickReturnValue(true, 0.0);
      break;
    default:
      c.setRange(0.0, 1.0, 0.005);
      c.setDoubleClickReturnValue(
          true, (localInPart == 2) ? 1.0
                                   : ((fxOff == 0 || fxOff == 1 || fxOff == 4)
                                          ? 0.0
                                          : (fxOff == 5 ? 0.35 : 0.5)));
      break;
    }
  }

  static juce::Colour controlAccent(int i) {
    if (i < kFxControlStart) {
      const int p = i / 8;
      const int k = i % 8;
      return k < 6 ? partAccent(p) : juce::Colour(0xFFE8C882);
    }
    if (i < kEqControlStart)
      return juce::Colour(0xFF4DB6AC);
    return juce::Colour(0xFF90CAF9);
  }

  static juce::String controlLabelFor(int i) {
    static constexpr const char *kPartLabels[8] = {
        "ATTACK", "DECAY", "SUSTAIN", "RELEASE", "CUTOFF", "RESO", "COARSE", "FINE"};
    static constexpr const char *kFxLabels[12] = {
        "CHORUS", "DLY MIX", "DLY TIME", "DLY FDBK", "REVERB", "REV SIZE",
        "LOW Hz", "LOW dB", "MID Hz", "MID dB", "HIGH Hz", "HIGH dB"};
    if (i >= 0 && i < kFxControlStart)
      return kPartLabels[i % 8];
    if (i >= kFxControlStart && i < kTotalControls)
      return kFxLabels[i - kFxControlStart];
    return {};
  }

  static juce::String controlTooltipFor(int i) {
    static constexpr const char *kPartTips[8] = {
        "Attack", "Decay", "Sustain", "Release", "Cutoff", "Resonance",
        "Coarse Tune (-24..+24 st)", "Fine Tune (-100..+100 ct)"};
    static constexpr const char *kFxTips[12] = {
        "Juno Chorus Mix", "Stereo Delay Mix", "Delay Time (ms)", "Delay Feedback",
        "Lush Reverb Mix", "Reverb Size", "EQ Low Shelf Freq", "EQ Low Shelf Gain",
        "EQ Mid Peak Freq", "EQ Mid Peak Gain", "EQ High Shelf Freq", "EQ High Shelf Gain"};
    if (i >= 0 && i < kFxControlStart)
      return "Part " + partLetter(i / 8) + " " + kPartTips[i % 8];
    if (i >= kFxControlStart && i < kTotalControls)
      return kFxTips[i - kFxControlStart];
    return {};
  }

  static juce::String mixerLevelParamId(int p) {
    static constexpr const char *kIds[4] = {"partALevel", "partB_level", "partC_level", "partD_level"};
    return kIds[juce::jlimit(0, 3, p)];
  }

  static juce::String mixerPanParamId(int p) {
    static constexpr const char *kIds[4] = {"partA_pan", "partB_pan", "partC_pan", "partD_pan"};
    return kIds[juce::jlimit(0, 3, p)];
  }

  juce::String paramIdForControl(int i) const {
    if (i >= 0 && i < kFxControlStart) {
      const int p = i / 8;
      const int k = i % 8;
      static constexpr const char *kPartAIds[8] = {
          "attack", "decay", "sustain", "release", "cutoff", "resonance", "coarseTune", "fineTune"};
      static constexpr const char *kSuffixes[8] = {
          "_attack", "_decay", "_sustain", "_release", "_cutoff", "_resonance", "_coarseTune", "_fineTune"};
      if (p == 0)
        return juce::String(kPartAIds[k]);
      return "part" + partLetter(p) + kSuffixes[k];
    }
    static constexpr std::array<const char *, 12> kFxIds = {
        "chorusMix", "delayMix", "delayTimeMs", "delayFeedback", "reverbMix", "reverbSize",
        "eqLowFreq", "eqLowGainDb", "eqMidFreq", "eqMidGainDb", "eqHighFreq", "eqHighGainDb"};
    return (i >= kFxControlStart && i < kTotalControls)
               ? juce::String(kFxIds[(size_t)(i - kFxControlStart)])
               : juce::String();
  }

  void mouseDown(const juce::MouseEvent &e) override {
    if (!e.mods.isPopupMenu()) {
      if (e.eventComponent == this) {
        const auto pos = e.getPosition();
        if (!editMode) {
          if (soundPickerPopover != nullptr && !soundPickerPopover->getBounds().contains(pos)) {
            soundPickerPopover.reset();
            return;
          }
          for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p) {
            if (perfBays[(size_t)p].bayBounds.contains(pos)) {
              activePart = p;
              if (!proc.layer(p).active.load(std::memory_order_relaxed)) {
                proc.layer(p).active.store(true, std::memory_order_release);
                refreshMixerButtons();
              }
              repaint();
              if (perfBays[(size_t)p].presetBarBounds.contains(pos) ||
                  perfBays[(size_t)p].scopeBounds.contains(pos))
                showQuickSoundPickerForPart(p, perfBays[(size_t)p].presetBarBounds);
              return;
            }
          }
          overlayDragger.beginDrag(*this, e, 40);
          return;
        }
        if (collapsedLibRailBounds.contains(pos)) {
          if (isNarrowEditLayout)
            libraryDrawerOpen = true;
          else
            librarySidebarOpen = true;
          resized();
          repaint();
          return;
        }
        if (eqCurveBounds.contains(pos)) {
          draggedEqBand = Fanfare::hitTestEqBand(
              eqCurveBounds.toFloat(), pos.toFloat(),
              controlValue(kEqControlStart + 0), controlValue(kEqControlStart + 1),
              controlValue(kEqControlStart + 2), controlValue(kEqControlStart + 3),
              controlValue(kEqControlStart + 4), controlValue(kEqControlStart + 5));
          if (draggedEqBand >= 0) {
            applyEqCurveDrag(pos.toFloat());
            return;
          }
        }
        for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p) {
          if (mixer[p].cardBounds.contains(pos)) {
            activePart = p;
            refreshPartTargetButtons();
            repaint();
            return;
          }
        }
        for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p) {
          if (parts[(size_t)p].adsrBounds.contains(pos)) {
            const int base = p * 8;
            draggedAdsrPoint = Fanfare::hitTestAdsrPoint(
                parts[(size_t)p].adsrBounds.toFloat(), pos.toFloat(),
                controlValue(base + 0), controlValue(base + 1),
                controlValue(base + 2), controlValue(base + 3));
            if (draggedAdsrPoint >= 0) {
              draggedAdsrPart = p;
              applyAdsrCurveDrag(pos.toFloat());
              return;
            }
          }
          if (parts[(size_t)p].bayBounds.contains(pos)) {
            activePart = p;
            refreshPartTargetButtons();
            repaint();
            return;
          }
        }
        overlayDragger.beginDrag(*this, e, 40);
      }
      return;
    }

    for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p) {
      if (e.eventComponent == &parts[(size_t)p].lowKeyBtn ||
          e.eventComponent == &parts[(size_t)p].highKeyBtn) {
        resetPartKeyRange(p);
        return;
      }
    }
    for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p) {
      auto &pb = perfBays[(size_t)p];
      if (e.eventComponent == &pb.powerBtn) {
        showMidiLearnMenuForParam(mixerActiveParamId(p), &pb.powerBtn, -50 - p);
        return;
      }
      if (e.eventComponent == &pb.knobs[0]) {
        showMidiLearnMenuForParam(mixerLevelParamId(p), &pb.knobs[0], -60 - p);
        return;
      }
      if (e.eventComponent == &pb.knobs[1]) {
        showMidiLearnMenuForParam(mixerPanParamId(p), &pb.knobs[1], -70 - p);
        return;
      }
      if (e.eventComponent == &pb.knobs[2]) {
        const auto pid = (p == 0) ? juce::String("cutoff") : ("part" + partLetter(p) + "_cutoff");
        showMidiLearnMenuForParam(pid, &pb.knobs[2], -80 - p);
        return;
      }
      if (e.eventComponent == &pb.knobs[3]) {
        const auto pid = (p == 0) ? juce::String("coarseTune") : ("part" + partLetter(p) + "_coarseTune");
        showMidiLearnMenuForParam(pid, &pb.knobs[3], -90 - p);
        return;
      }
    }
    for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p) {
      if (e.eventComponent == &mixer[p].powerBtn) {
        showMidiLearnMenuForParam(mixerActiveParamId(p), &mixer[p].powerBtn, -30 - p);
        return;
      }
      if (e.eventComponent == &mixer[p].levelSlider) {
        showMidiLearnMenuForParam(mixerLevelParamId(p), &mixer[p].levelSlider, -10 - p);
        return;
      }
      if (e.eventComponent == &mixer[p].panSlider) {
        showMidiLearnMenuForParam(mixerPanParamId(p), &mixer[p].panSlider, -20 - p);
        return;
      }
    }
    if (e.eventComponent == &leslieSpeedBtn) {
      showMidiLearnMenuForParam("leslieFast", &leslieSpeedBtn, -40);
      return;
    }
    if (e.eventComponent == &modRateSlider) {
      showMidiLearnMenuForParam("modFxRate", &modRateSlider, -41);
      return;
    }
    if (e.eventComponent == &modDepthSlider) {
      showMidiLearnMenuForParam("modFxDepth", &modDepthSlider, -42);
      return;
    }
    if (e.eventComponent == &leslieMixSlider) {
      showMidiLearnMenuForParam("leslieMix", &leslieMixSlider, -43);
      return;
    }
    for (int s = 0; s < 4; ++s) {
      if (e.eventComponent == &fxCtxSliders[(size_t)s]) {
        const auto pid = fxCtxParamId(s);
        if (pid.isNotEmpty())
          showMidiLearnMenuForParam(pid, &fxCtxSliders[(size_t)s], -100 - s);
        return;
      }
    }
    if (e.eventComponent == &masterSlider) {
      showMidiLearnMenuForParam("gain", &masterSlider, -2);
      return;
    }
    for (int i = 0; i < kTotalControls; ++i) {
      if (e.eventComponent == &controls[(size_t)i]) {
        showMidiLearnMenuForParam(paramIdForControl(i), &controls[(size_t)i], i);
        return;
      }
    }
  }

  void mouseDrag(const juce::MouseEvent &e) override {
    if (e.eventComponent == this) {
      if (draggedEqBand >= 0) {
        applyEqCurveDrag(e.getPosition().toFloat());
        return;
      }
      if (draggedAdsrPart >= 0 && draggedAdsrPoint >= 0) {
        applyAdsrCurveDrag(e.getPosition().toFloat());
        return;
      }
      overlayDragger.continueDrag(*this, e);
    }
  }

  void mouseUp(const juce::MouseEvent &) override {
    draggedEqBand = -1;
    draggedAdsrPart = -1;
    draggedAdsrPoint = -1;
    overlayDragger.endDrag();
  }

  void applyAdsrCurveDrag(juce::Point<float> pt) {
    if (draggedAdsrPart < 0 || draggedAdsrPart >= Fanfare::SoundFontProcessor::kNumParts)
      return;
    const auto inner = parts[(size_t)draggedAdsrPart].adsrBounds.toFloat().reduced(6.0f, 5.0f);
    const float w = juce::jmax(1.0f, inner.getWidth());
    const float h = juce::jmax(1.0f, inner.getHeight());
    const int base = draggedAdsrPart * 8;

    if (draggedAdsrPoint == 0) {
      const float a = juce::jlimit(0.0f, 1.0f, (((pt.x - inner.getX()) / w) - 0.04f) / 0.28f);
      controls[(size_t)(base + 0)].setValue(a, juce::sendNotificationSync);
    } else if (draggedAdsrPoint == 1) {
      const float aW = (0.04f + 0.28f * controlValue(base + 0)) * w;
      const float d = juce::jlimit(0.0f, 1.0f, (((pt.x - inner.getX() - aW) / w) - 0.05f) / 0.28f);
      const float s = juce::jlimit(0.0f, 1.0f, (inner.getBottom() - pt.y) / h);
      controls[(size_t)(base + 1)].setValue(d, juce::sendNotificationSync);
      controls[(size_t)(base + 2)].setValue(s, juce::sendNotificationSync);
    } else if (draggedAdsrPoint == 2) {
      const float r = juce::jlimit(0.0f, 1.0f, (((inner.getRight() - pt.x) / w) - 0.06f) / 0.28f);
      const float s = juce::jlimit(0.0f, 1.0f, (inner.getBottom() - pt.y) / h);
      controls[(size_t)(base + 3)].setValue(r, juce::sendNotificationSync);
      controls[(size_t)(base + 2)].setValue(s, juce::sendNotificationSync);
    }
  }

  void applyEqCurveDrag(juce::Point<float> pt) {
    if (draggedEqBand == 0) {
      auto [f, db] = Fanfare::eqPointToFreqGain(eqCurveBounds.toFloat(), pt, 40.0f, 400.0f);
      controls[kEqControlStart + 0].setValue(std::round(f), juce::sendNotificationSync);
      controls[kEqControlStart + 1].setValue(db, juce::sendNotificationSync);
    } else if (draggedEqBand == 1) {
      auto [f, db] = Fanfare::eqPointToFreqGain(eqCurveBounds.toFloat(), pt, 250.0f, 6000.0f);
      controls[kEqControlStart + 2].setValue(std::round(f), juce::sendNotificationSync);
      controls[kEqControlStart + 3].setValue(db, juce::sendNotificationSync);
    } else if (draggedEqBand == 2) {
      auto [f, db] = Fanfare::eqPointToFreqGain(eqCurveBounds.toFloat(), pt, 2000.0f, 16000.0f);
      controls[kEqControlStart + 4].setValue(std::round(f), juce::sendNotificationSync);
      controls[kEqControlStart + 5].setValue(db, juce::sendNotificationSync);
    }
  }

  void showQuickSoundPickerForPart(int p, juce::Rectangle<int> anchorLocal) {
    soundPickerPopover.reset();

    const auto curFile = proc.layer(p).loadedFile();
    const int curBank = (p == 0) ? proc.bank.load() : proc.layer(p).bank.load();
    const int curPreset = (p == 0) ? proc.preset.load() : proc.layer(p).preset.load();

    Fanfare::QuadraSoundPickerPopover::Callbacks cbs;
    juce::Component::SafePointer<SoundFontComponent> safe(this);
    cbs.onSelectPreset = [safe, p](const juce::File &file, int bankNum, int progNum) {
      if (safe == nullptr || !file.existsAsFile())
        return;
      auto &layer = safe->proc.layer(p);
      if (layer.loadedFile() == file && layer.isLoaded()) {
        layer.active.store(true, std::memory_order_release);
        if (p == 0) {
          safe->proc.bank.store(bankNum, std::memory_order_relaxed);
          safe->proc.preset.store(progNum, std::memory_order_relaxed);
          safe->proc.partALevel.store(0.5f, std::memory_order_relaxed);
        } else {
          layer.bank.store(bankNum, std::memory_order_relaxed);
          layer.preset.store(progNum, std::memory_order_relaxed);
          layer.level.store(0.5f, std::memory_order_relaxed);
        }
        safe->clearStripAutoFx();
        safe->refreshMixerButtons();
        safe->syncControlsFromProc();
        safe->repaint();
      } else {
        safe->loadPatchIntoPart(p, file, bankNum, progNum);
      }
    };
    cbs.onSelectUserPatch = [safe, p](const Fanfare::UserSoundPatch &up) {
      if (safe == nullptr)
        return;
      const juce::File f(up.sf2Path);
      if (f.existsAsFile())
        safe->loadPatchIntoPart(p, f, up.bank, up.preset);
    };
    cbs.onLoadFromDisk = [safe, p] {
      if (safe != nullptr)
        safe->chooseBankFile(p);
    };
    cbs.onDownloadPacks = [safe] {
      if (safe == nullptr)
        return;
      if (safe->embeddedLibrary != nullptr)
        safe->embeddedLibrary->setBrowseCloud(true);
      else if (safe->onOpenCloudCatalog)
        safe->onOpenCloudCatalog();
    };
    cbs.onLibraryChanged = [safe] {
      if (safe != nullptr)
        safe->refreshEmbeddedLibrary();
    };
    cbs.onClose = [safe] {
      if (safe != nullptr) {
        safe->soundPickerPopover.reset();
        safe->repaint();
      }
    };

    soundPickerPopover = std::make_unique<Fanfare::QuadraSoundPickerPopover>(
        p, curFile, curBank, curPreset, std::move(cbs));
    const int popW = juce::jmin(1160, getWidth() - 24);
    const int popH = juce::jmin(670, getHeight() - 54);
    const int popX = (getWidth() - popW) / 2;
    const int popY = juce::jlimit(36, juce::jmax(36, getHeight() - popH - 12),
                                  anchorLocal.getBottom() + 4);
    soundPickerPopover->setBounds(popX, popY, popW, popH);
    addAndMakeVisible(soundPickerPopover.get());
    soundPickerPopover->toFront(true);
    soundPickerPopover->focusSearch();
  }

  void showMidiLearnMenuForParam(const juce::String &paramId, juce::Component *targetComp, int controlIdx) {
    if (paramId.isEmpty() || targetComp == nullptr)
      return;
    auto *targetSlider = dynamic_cast<juce::Slider *>(targetComp);
    const int currentCC = proc.getCCForParam(paramId);
    const int defaultCC = Fanfare::SoundFontProcessor::defaultCCForParam(paramId);
    const bool armedHere =
        Fanfare::MidiLearnBus::getInstance().isArmed() && learningControlIdx == controlIdx;

    juce::PopupMenu menu;
    menu.addSectionHeader("Quadra: " + Fanfare::SoundFontProcessor::paramDisplayLabel(paramId));
    menu.addItem(1, armedHere ? "Cancel MIDI Learn" : "Learn MIDI CC...");
    if (currentCC >= 0)
      menu.addItem(2, "Clear MIDI CC (CC " + juce::String(currentCC) + ")");
    if (defaultCC >= 0 && defaultCC != currentCC)
      menu.addItem(3, "Restore Default CC (CC " + juce::String(defaultCC) + ")");
    if (targetSlider != nullptr) {
      menu.addSeparator();
      menu.addItem(4, "Reset to Default");
    }

    juce::Component::SafePointer<SoundFontComponent> safe(this);
    menu.showMenuAsync(
        juce::PopupMenu::Options().withTargetComponent(targetComp),
        [safe, controlIdx, paramId, defaultCC, armedHere, targetSlider](int result) {
          if (safe == nullptr || result <= 0)
            return;
          if (result == 1) {
            if (armedHere) {
              Fanfare::MidiLearnBus::getInstance().disarm();
              safe->learningControlIdx = -99;
              if (controlIdx >= 0)
                safe->updateControlLabel(controlIdx);
              return;
            }
            Fanfare::MidiLearnBus::Target t;
            t.label = "Quadra: " + Fanfare::SoundFontProcessor::paramDisplayLabel(paramId);
            t.targetId = "quadra." + paramId;
            t.onBind = [safe, controlIdx, paramId](int cc) {
              if (safe == nullptr)
                return;
              safe->proc.setCCForParam(paramId, cc);
              safe->slotRef.allowCC(cc);
              safe->learningControlIdx = -99;
              if (controlIdx >= 0)
                safe->updateControlLabel(controlIdx);
            };
            safe->learningControlIdx = controlIdx;
            Fanfare::MidiLearnBus::getInstance().arm(t, safe.getComponent());
            if (controlIdx >= 0)
              safe->updateControlLabel(controlIdx);
          } else if (result == 2) {
            safe->proc.setCCForParam(paramId, -1);
            if (controlIdx >= 0)
              safe->updateControlLabel(controlIdx);
          } else if (result == 3) {
            safe->proc.setCCForParam(paramId, defaultCC);
            safe->slotRef.allowCC(defaultCC);
            if (controlIdx >= 0)
              safe->updateControlLabel(controlIdx);
          } else if (result == 4 && targetSlider != nullptr) {
            targetSlider->setValue(targetSlider->getDoubleClickReturnValue(), juce::sendNotificationSync);
          }
        });
  }

  void timerCallback() override {
    if (!editMode) {
      const int vNow = proc.activeVoiceCount();
      for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p) {
        const bool spinning = proc.layer(p).active.load(std::memory_order_relaxed) &&
                              proc.layer(p).isLoaded() &&
                              (proc.layer(p).getPeakLevel() > 0.002f || vNow > 0);
        const float targetVel = spinning ? 0.24f : 0.0f;
        reelVel[(size_t)p] += (targetVel - reelVel[(size_t)p]) * 0.28f;
        if (reelVel[(size_t)p] > 0.001f) {
          reelAngles[(size_t)p] += reelVel[(size_t)p];
          if (reelAngles[(size_t)p] > juce::MathConstants<float>::twoPi)
            reelAngles[(size_t)p] -= juce::MathConstants<float>::twoPi;
        }
      }
    }
    if (keyLearnPart >= 0 && keyLearnPart < Fanfare::SoundFontProcessor::kNumParts) {
      const uint32_t seq = proc.getLastReceivedNoteSeq();
      if (seq != keyLearnBaselineSeq) {
        const int note = juce::jlimit(0, 127, proc.getLastReceivedNote());
        int lo = (keyLearnPart == 0) ? proc.partALowNote.load(std::memory_order_relaxed)
                                     : proc.layer(keyLearnPart).lowNote.load(std::memory_order_relaxed);
        int hi = (keyLearnPart == 0) ? proc.partAHighNote.load(std::memory_order_relaxed)
                                     : proc.layer(keyLearnPart).highNote.load(std::memory_order_relaxed);
        if (keyLearnHigh) {
          hi = note;
          if (lo > hi)
            lo = hi;
        } else {
          lo = note;
          if (hi < lo)
            hi = lo;
        }
        if (keyLearnPart == 0) {
          proc.partALowNote.store(lo, std::memory_order_release);
          proc.partAHighNote.store(hi, std::memory_order_release);
          proc.partA.lowNote.store(lo, std::memory_order_release);
          proc.partA.highNote.store(hi, std::memory_order_release);
        } else {
          proc.layer(keyLearnPart).lowNote.store(lo, std::memory_order_release);
          proc.layer(keyLearnPart).highNote.store(hi, std::memory_order_release);
        }
        keyLearnPart = -1;
        refreshKeyRangeButtons();
        repaint();
      }
    }

    const int voices = proc.activeVoiceCount();
    const bool enabledNow = proc.enabled.load();
    const int storeCountNow = Fanfare::SoundLibraryStore::getInstance().installedCount();

    if (storeCountNow != lastStoreInstalledCount) {
      lastStoreInstalledCount = storeCountNow;
      for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p)
        refreshBankBox(p);
    }

    for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p) {
      const auto &layer = proc.layer(p);
      const auto st = layer.loadState();
      const auto f = layer.loadedFile();
      const bool fileChanged = (st == Fanfare::SoundFontLayer::LoadState::Ready && f != lastLoadedFile[p]);
      if (st != lastLoadState[p] || fileChanged) {
        lastLoadState[p] = st;
        if (st == Fanfare::SoundFontLayer::LoadState::Ready) {
          lastLoadedFile[p] = f;
          parts[(size_t)p].filterBox.setText({}, false);
          refreshBankBox(p);
          refreshPresetBox(p);
        }
        if (!nowPlayingBounds.isEmpty())
          repaint(nowPlayingBounds);
        if (!rackChassisBounds.isEmpty())
          repaint(rackChassisBounds);
      }

      if (layer.isLoadInProgress()) {
        parts[(size_t)p].statusLbl.setText("LOADING " + layer.loadTargetName() + "  " +
                                               juce::String(layer.loadElapsedSeconds(), 1) + "s",
                                           juce::dontSendNotification);
        parts[(size_t)p].statusLbl.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::warn));
      } else if (layer.lastLoadFailed()) {
        parts[(size_t)p].statusLbl.setText(layer.lastLoadError(), juce::dontSendNotification);
        parts[(size_t)p].statusLbl.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::danger));
      } else if (layer.isLoaded()) {
        const bool isOn = layer.active.load(std::memory_order_relaxed);
        parts[(size_t)p].statusLbl.setText(
            "PART " + partLetter(p) + (isOn ? ": " : " (MUTED): ") +
                juce::String(layer.presetCount()) + " presets",
            juce::dontSendNotification);
        parts[(size_t)p].statusLbl.setColour(
            juce::Label::textColourId,
            isOn ? partAccent(p).brighter(0.15f) : ThemeManager::get(Theme::Role::textDim));
      } else {
        parts[(size_t)p].statusLbl.setText(
            enabledNow ? (p == 0 ? "Part A: pick a bank or user patch"
                                 : ("Part " + partLetter(p) + ": optional stack layer"))
                       : "BYPASSED",
            juce::dontSendNotification);
        parts[(size_t)p].statusLbl.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::textDim));
      }
    }

    savePatchBtn.setEnabled(proc.isLoaded() && !proc.isLoadInProgress());
    voicePillLbl.setText(juce::String(voices) + (voices == 1 ? " VOICE" : " VOICES"),
                         juce::dontSendNotification);
    voicePillLbl.setColour(juce::Label::textColourId,
                           voices > 0 ? juce::Colour(0xFFFFAA33)
                                      : ThemeManager::get(Theme::Role::textDim));

    // Keep UI sliders & knobs visually in sync with incoming MIDI CCs
    if (!masterSlider.isMouseButtonDown()) {
      const float gNow = proc.gain.load(std::memory_order_relaxed);
      if (std::abs(static_cast<float>(masterSlider.getValue()) - gNow) > 0.002f) {
        masterSlider.setValue(gNow, juce::dontSendNotification);
        updateTopMixLabels();
      }
    }
    for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p) {
      const float lvl = (p == 0) ? proc.partALevel.load(std::memory_order_relaxed)
                                 : proc.layer(p).level.load(std::memory_order_relaxed);
      const float pan = (p == 0) ? proc.partAPan.load(std::memory_order_relaxed)
                                 : proc.layer(p).pan.load(std::memory_order_relaxed);
      const float cut = (p == 0) ? proc.cutoff.load(std::memory_order_relaxed)
                                 : proc.layer(p).cutoff.load(std::memory_order_relaxed);
      const float crs = (p == 0) ? proc.coarseTune.load(std::memory_order_relaxed)
                                 : proc.layer(p).coarseTune.load(std::memory_order_relaxed);
      if (!mixer[p].levelSlider.isMouseButtonDown() &&
          std::abs(static_cast<float>(mixer[p].levelSlider.getValue()) - lvl) > 0.002f) {
        mixer[p].levelSlider.setValue(lvl, juce::dontSendNotification);
        updateMixerLabels(p);
      }
      if (!mixer[p].panSlider.isMouseButtonDown() &&
          std::abs(static_cast<float>(mixer[p].panSlider.getValue()) - pan) > 0.002f) {
        mixer[p].panSlider.setValue(pan, juce::dontSendNotification);
        updateMixerLabels(p);
      }
      if (!perfBays[(size_t)p].knobs[0].isMouseButtonDown() &&
          std::abs(static_cast<float>(perfBays[(size_t)p].knobs[0].getValue()) - lvl) > 0.002f) {
        perfBays[(size_t)p].knobs[0].setValue(lvl, juce::dontSendNotification);
        updatePerfKnobLabel(p, 0);
      }
      if (!perfBays[(size_t)p].knobs[1].isMouseButtonDown() &&
          std::abs(static_cast<float>(perfBays[(size_t)p].knobs[1].getValue()) - pan) > 0.002f) {
        perfBays[(size_t)p].knobs[1].setValue(pan, juce::dontSendNotification);
        updatePerfKnobLabel(p, 1);
      }
      if (!perfBays[(size_t)p].knobs[2].isMouseButtonDown() &&
          std::abs(static_cast<float>(perfBays[(size_t)p].knobs[2].getValue()) - cut) > 0.002f) {
        perfBays[(size_t)p].knobs[2].setValue(cut, juce::dontSendNotification);
        updatePerfKnobLabel(p, 2);
      }
      if (!perfBays[(size_t)p].knobs[3].isMouseButtonDown() &&
          std::abs(static_cast<float>(perfBays[(size_t)p].knobs[3].getValue()) - crs) > 0.1f) {
        perfBays[(size_t)p].knobs[3].setValue(crs, juce::dontSendNotification);
        updatePerfKnobLabel(p, 3);
      }
    }
    if (editMode) {
      for (int i = 0; i < kTotalControls; ++i) {
        const float v = controlValue(i);
        if (!controls[(size_t)i].isMouseButtonDown() &&
            std::abs(static_cast<float>(controls[(size_t)i].getValue()) - v) > 0.002f) {
          controls[(size_t)i].setValue(v, juce::dontSendNotification);
          updateControlLabel(i);
        }
      }
      for (int s = 0; s < 4; ++s) {
        if (!fxCtxSliders[(size_t)s].isVisible() || fxCtxSliders[(size_t)s].isMouseButtonDown())
          continue;
        const float v = fxCtxParamValue(s);
        if (std::abs(static_cast<float>(fxCtxSliders[(size_t)s].getValue()) - v) > 0.002f) {
          fxCtxSliders[(size_t)s].setValue(v, juce::dontSendNotification);
          updateContextFxLabels();
          refreshFxTabVisuals();
          repaint(fxSectionBoxes[1].bounds);
        }
      }
    }

    if (!editMode && !rackChassisBounds.isEmpty()) {
      bool perfAnimating = (voices > 0) ||
                           (proc.getMasterPeakL() > 0.0005f) ||
                           (proc.getMasterPeakR() > 0.0005f);
      if (!perfAnimating) {
        for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p) {
          if (proc.layer(p).getPeakLevel() > 0.0005f || reelVel[(size_t)p] > 0.001f) {
            perfAnimating = true;
            break;
          }
        }
      }
      if (perfAnimating) {
        repaint(rackChassisBounds);
        perfNeedsSettleRepaint = true;
      } else if (perfNeedsSettleRepaint) {
        repaint(rackChassisBounds);
        perfNeedsSettleRepaint = false;
      }
    }
  }

  void setControlParam(int i, float v) {
    if (i >= 0 && i < kFxControlStart) {
      const int p = i / 8;
      const int k = i % 8;
      if (p == 0) {
        switch (k) {
        case 0: proc.attack.store(v, std::memory_order_relaxed); break;
        case 1: proc.decay.store(v, std::memory_order_relaxed); break;
        case 2: proc.sustainLvl.store(v, std::memory_order_relaxed); break;
        case 3: proc.release.store(v, std::memory_order_relaxed); break;
        case 4: proc.cutoff.store(v, std::memory_order_relaxed); break;
        case 5: proc.resonance.store(v, std::memory_order_relaxed); break;
        case 6: proc.coarseTune.store(v, std::memory_order_relaxed); break;
        case 7: proc.fineTune.store(v, std::memory_order_relaxed); break;
        default: break;
        }
      } else {
        auto &layer = proc.layer(p);
        switch (k) {
        case 0: layer.attack.store(v, std::memory_order_relaxed); break;
        case 1: layer.decay.store(v, std::memory_order_relaxed); break;
        case 2: layer.sustainLvl.store(v, std::memory_order_relaxed); break;
        case 3: layer.release.store(v, std::memory_order_relaxed); break;
        case 4: layer.cutoff.store(v, std::memory_order_relaxed); break;
        case 5: layer.resonance.store(v, std::memory_order_relaxed); break;
        case 6: layer.coarseTune.store(v, std::memory_order_relaxed); break;
        case 7: layer.fineTune.store(v, std::memory_order_relaxed); break;
        default: break;
        }
      }
      return;
    }
    auto pfx = proc.partFx(activePart);
    switch (i - kFxControlStart) {
    case 0: pfx.chorusMix.store(v, std::memory_order_relaxed); break;
    case 1: pfx.delayMix.store(v, std::memory_order_relaxed); break;
    case 2: pfx.delayTimeMs.store(v, std::memory_order_relaxed); break;
    case 3: pfx.delayFeedback.store(v, std::memory_order_relaxed); break;
    case 4: proc.reverbMix.store(v, std::memory_order_relaxed); break;
    case 5: proc.reverbSize.store(v, std::memory_order_relaxed); break;
    case 6: pfx.eqLowFreq.store(v, std::memory_order_relaxed); break;
    case 7: pfx.eqLowGainDb.store(v, std::memory_order_relaxed); break;
    case 8: pfx.eqMidFreq.store(v, std::memory_order_relaxed); break;
    case 9: pfx.eqMidGainDb.store(v, std::memory_order_relaxed); break;
    case 10: pfx.eqHighFreq.store(v, std::memory_order_relaxed); break;
    case 11: pfx.eqHighGainDb.store(v, std::memory_order_relaxed); break;
    default: break;
    }
  }

  float controlValue(int i) const {
    if (i >= 0 && i < kFxControlStart) {
      const int p = i / 8;
      const int k = i % 8;
      if (p == 0) {
        switch (k) {
        case 0: return proc.attack.load();
        case 1: return proc.decay.load();
        case 2: return proc.sustainLvl.load();
        case 3: return proc.release.load();
        case 4: return proc.cutoff.load();
        case 5: return proc.resonance.load();
        case 6: return proc.coarseTune.load();
        case 7: return proc.fineTune.load();
        default: return 0.5f;
        }
      }
      const auto &layer = proc.layer(p);
      switch (k) {
      case 0: return layer.attack.load();
      case 1: return layer.decay.load();
      case 2: return layer.sustainLvl.load();
      case 3: return layer.release.load();
      case 4: return layer.cutoff.load();
      case 5: return layer.resonance.load();
      case 6: return layer.coarseTune.load();
      case 7: return layer.fineTune.load();
      default: return 0.5f;
      }
    }
    auto pfx = const_cast<Fanfare::SoundFontProcessor&>(proc).partFx(activePart);
    switch (i - kFxControlStart) {
    case 0: return pfx.chorusMix.load();
    case 1: return pfx.delayMix.load();
    case 2: return pfx.delayTimeMs.load();
    case 3: return pfx.delayFeedback.load();
    case 4: return proc.reverbMix.load();
    case 5: return proc.reverbSize.load();
    case 6: return pfx.eqLowFreq.load();
    case 7: return pfx.eqLowGainDb.load();
    case 8: return pfx.eqMidFreq.load();
    case 9: return pfx.eqMidGainDb.load();
    case 10: return pfx.eqHighFreq.load();
    case 11: return pfx.eqHighGainDb.load();
    default: return 0.5f;
    }
  }

  void updateControlLabel(int i) {
    const auto paramId = paramIdForControl(i);
    const int cc = proc.getCCForParam(paramId);
    const bool isLearning =
        Fanfare::MidiLearnBus::getInstance().isArmed() && learningControlIdx == i;
    if (isLearning) {
      controlLabels[(size_t)i].setText("LEARN", juce::dontSendNotification);
      controlLabels[(size_t)i].setColour(juce::Label::textColourId, juce::Colour(0xFFFFAA33));
      return;
    }
    controlLabels[(size_t)i].setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::text));
    juce::String tip = controlTooltipFor(i);
    if (cc >= 0)
      tip << "  [CC " << juce::String(cc) << " - right-click to MIDI Learn]";
    else
      tip << "  [Right-click to MIDI Learn]";
    controls[(size_t)i].setTooltip(tip);

    const float v = static_cast<float>(controls[(size_t)i].getValue());
    juce::String text = controlLabelFor(i);
    const int fxOff = i - kFxControlStart;
    if (i < kFxControlStart && (i % 8) == 6) {
      const int st = juce::roundToInt(v);
      text = "TUNE " + juce::String(st > 0 ? "+" : "") + juce::String(st) + "st";
    } else if (i < kFxControlStart && (i % 8) == 7) {
      const int ct = juce::roundToInt(v);
      text = "FINE " + juce::String(ct > 0 ? "+" : "") + juce::String(ct) + "ct";
    } else if (fxOff == 2) {
      text = juce::String(juce::roundToInt(v)) + "MS";
    } else if (fxOff == 6 || fxOff == 8) {
      text = v >= 1000.0f ? (juce::String(v / 1000.0f, 1) + "k") : (juce::String(juce::roundToInt(v)));
    } else if (fxOff == 10) {
      text = juce::String(v / 1000.0f, 1) + "k";
    } else if (fxOff == 7 || fxOff == 9 || fxOff == 11) {
      text = (v > 0.05f ? "+" : "") + juce::String(v, 1) + "dB";
    }
    controlLabels[(size_t)i].setText(text, juce::dontSendNotification);
  }

  void syncControlsFromProc() {
    for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p) {
      const float lvl = (p == 0) ? proc.partALevel.load() : proc.layer(p).level.load();
      const float pan = (p == 0) ? proc.partAPan.load() : proc.layer(p).pan.load();
      const float cut = (p == 0) ? proc.cutoff.load() : proc.layer(p).cutoff.load();
      const float crs = (p == 0) ? proc.coarseTune.load() : proc.layer(p).coarseTune.load();
      const int vCurve = (p == 0) ? proc.partAVelocityCurve.load() : proc.layer(p).velocityCurve.load();
      const float vSense = (p == 0) ? proc.partAVelocitySense.load() : proc.layer(p).velocitySense.load();
      parts[(size_t)p].velCurveBox.setSelectedId(juce::jlimit(0, 3, vCurve) + 1, juce::dontSendNotification);
      parts[(size_t)p].velSenseSlider.setValue(juce::jlimit(0.0f, 1.0f, vSense), juce::dontSendNotification);
      parts[(size_t)p].velSenseLbl.setText(
          "VEL SENS:" + juce::String(juce::roundToInt(juce::jlimit(0.0f, 1.0f, vSense) * 100.0f)) + "%",
          juce::dontSendNotification);
      mixer[p].levelSlider.setValue(lvl, juce::dontSendNotification);
      mixer[p].panSlider.setValue(pan, juce::dontSendNotification);
      perfBays[(size_t)p].knobs[0].setValue(lvl, juce::dontSendNotification);
      perfBays[(size_t)p].knobs[1].setValue(pan, juce::dontSendNotification);
      perfBays[(size_t)p].knobs[2].setValue(cut, juce::dontSendNotification);
      perfBays[(size_t)p].knobs[3].setValue(crs, juce::dontSendNotification);
      for (int k = 0; k < 4; ++k)
        updatePerfKnobLabel(p, k);
    }
    masterSlider.setValue(proc.gain.load(), juce::dontSendNotification);
    modRateSlider.setValue(proc.modFxRate.load(), juce::dontSendNotification);
    modDepthSlider.setValue(proc.modFxDepth.load(), juce::dontSendNotification);
    leslieMixSlider.setValue(proc.leslieMix.load(), juce::dontSendNotification);
    refreshModFxUi();
    refreshContextFxUi();
    refreshKeyRangeButtons();
    updateTopMixLabels();
    for (int i = 0; i < kTotalControls; ++i) {
      controls[(size_t)i].setValue(controlValue(i), juce::dontSendNotification);
      updateControlLabel(i);
    }
    for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p)
      if (!parts[(size_t)p].adsrBounds.isEmpty())
        repaint(parts[(size_t)p].adsrBounds);
    if (!eqCurveBounds.isEmpty())
      repaint(eqCurveBounds);
  }

  juce::String friendlyBankNameForFile(const juce::File &f) const {
    if (!f.existsAsFile())
      return {};
    auto &store = Fanfare::SoundLibraryStore::getInstance();
    auto &catalog = Fanfare::SoundLibraryCatalog::getInstance();
    const auto target = f.getFullPathName().toLowerCase();
    for (const auto &rec : store.installed()) {
      const juce::File rf(rec.primaryFile);
      if (rf.getFullPathName().toLowerCase() != target)
        continue;
      if (rec.sharedBank) {
        const auto fileStem = rf.getFileNameWithoutExtension().toLowerCase();
        for (const auto &bank : catalog.sf2Banks()) {
          if (const auto *rep = catalog.findById(bank.representativeId)) {
            if (Fanfare::SoundLibraryStore::sharedBankKey(*rep).toLowerCase() == fileStem &&
                bank.name.isNotEmpty())
              return bank.name;
          }
        }
        auto friendly = rec.attribution.mediaTitle.upToLastOccurrenceOf(".", false, false);
        if (friendly.isNotEmpty())
          return friendly;
      }
      if (rec.name.isNotEmpty())
        return rec.name;
    }
    return juce::URL::removeEscapeChars(f.getFileNameWithoutExtension());
  }

  void refreshBankBox(int p) {
    auto &ui = parts[(size_t)p];
    ui.bankBox.clear(juce::dontSendNotification);
    ui.bankFiles.clear();

    auto &store = Fanfare::SoundLibraryStore::getInstance();
    store.refresh();
    const auto records = store.installed();
    lastStoreInstalledCount = (int)records.size();

    const auto currentFile = proc.layer(p).loadedFile();
    std::map<juce::String, juce::String> sharedBankNamesByKey;
    auto &catalog = Fanfare::SoundLibraryCatalog::getInstance();
    for (const auto &bank : catalog.sf2Banks()) {
      if (const auto *rep = catalog.findById(bank.representativeId)) {
        const auto key = Fanfare::SoundLibraryStore::sharedBankKey(*rep);
        if (key.isNotEmpty() && bank.name.isNotEmpty())
          sharedBankNamesByKey[key.toLowerCase()] = bank.name;
      }
    }

    std::set<juce::String> seenPaths;
    int selectedId = 0;

    for (const auto &rec : records) {
      const juce::File f(rec.primaryFile);
      if (!f.existsAsFile() || (!f.hasFileExtension(".sf2") && !f.hasFileExtension(".sfz")))
        continue;
      const auto key = f.getFullPathName().toLowerCase();
      if (seenPaths.count(key) > 0)
        continue;
      seenPaths.insert(key);

      ui.bankFiles.push_back(f);
      const int itemId = (int)ui.bankFiles.size();
      const auto cat = Fanfare::soundCategoryLabel(
          Fanfare::soundCategoryFromToken(rec.categoryToken));
      juce::String label;
      if (rec.sharedBank) {
        const auto fileStem = f.getFileNameWithoutExtension().toLowerCase();
        const auto it = sharedBankNamesByKey.find(fileStem);
        juce::String friendly = (it != sharedBankNamesByKey.end())
                                    ? it->second
                                    : rec.attribution.mediaTitle.upToLastOccurrenceOf(".", false, false);
        if (friendly.isEmpty())
          friendly = rec.name;
        label = friendly;
      } else {
        label = rec.name + "  [" + cat + "]";
      }
      ui.bankBox.addItem(label, itemId);
      if (currentFile.existsAsFile() && f == currentFile)
        selectedId = itemId;
    }

    if (currentFile.existsAsFile() &&
        seenPaths.count(currentFile.getFullPathName().toLowerCase()) == 0) {
      ui.bankFiles.push_back(currentFile);
      const int itemId = (int)ui.bankFiles.size();
      ui.bankBox.addItem(juce::URL::removeEscapeChars(currentFile.getFileNameWithoutExtension()) +
                             "  [External .SF2]", itemId);
      selectedId = itemId;
    }

    ui.bankBox.setTextWhenNothingSelected(
        ui.bankFiles.empty() ? "No local banks - click DOWNLOAD SOUNDS" : "Select SF2 bank...");
    if (selectedId > 0)
      ui.bankBox.setSelectedId(selectedId, juce::dontSendNotification);
  }

  void applySelectedBank(int p) {
    auto &ui = parts[(size_t)p];
    const int id = ui.bankBox.getSelectedId();
    if (id <= 0 || id > (int)ui.bankFiles.size())
      return;
    const auto &chosen = ui.bankFiles[(size_t)(id - 1)];
    if (chosen.existsAsFile() && chosen != proc.layer(p).loadedFile())
      loadPatchIntoPart(p, chosen, 0, 0);
  }

  void refreshPresetBox(int p) {
    auto &ui = parts[(size_t)p];
    ui.presetBox.clear(juce::dontSendNotification);
    const auto &layer = proc.layer(p);
    const int totalPresets = layer.presetCount();
    const int limit = juce::jmin(totalPresets, kMaxDisplayedPresets);
    ui.filterBox.setEnabled(totalPresets > 0);

    const auto filter = ui.filterBox.getText().trim().toLowerCase();
    struct PresetItem {
      int presetIndex = 0;
      int bankNum = 0;
      int progNum = 0;
      juce::String entry;
    };

    std::map<int, std::vector<PresetItem>> byBank;
    int matchCount = 0;
    for (int i = 0; i < limit; ++i) {
      const int bankNum = layer.presetBankNumber(i);
      const int progNum = layer.presetProgramNumber(i);
      const auto name = layer.presetName(i);
      const auto entry = juce::String(bankNum) + ":" + juce::String(progNum) + "  " +
                         (name.isNotEmpty() ? name : "(unnamed)");
      if (filter.isNotEmpty() && !entry.toLowerCase().contains(filter))
        continue;
      byBank[bankNum].push_back({i, bankNum, progNum, entry});
      ++matchCount;
    }

    const bool multipleBanks = byBank.size() > 1;
    const int activeBank = (p == 0 ? proc.bank.load() : proc.layer(p).bank.load());
    const int activePreset = (p == 0 ? proc.preset.load() : proc.layer(p).preset.load());
    int matchingId = 0;
    int firstId = 0;

    for (const auto &kv : byBank) {
      if (multipleBanks) {
        const auto heading = kv.first == kGmPercussionBank
                                 ? juce::String("Bank 128 (Percussion)")
                                 : ("Bank " + juce::String(kv.first));
        ui.presetBox.addSectionHeading(heading);
      }
      for (const auto &item : kv.second) {
        const int itemId = item.presetIndex + 1;
        ui.presetBox.addItem(item.entry, itemId);
        if (firstId == 0)
          firstId = itemId;
        if (item.bankNum == activeBank && item.progNum == activePreset)
          matchingId = itemId;
      }
    }

    if (totalPresets == 0) {
      ui.presetBox.setTextWhenNothingSelected("No presets");
    } else if (matchCount == 0) {
      ui.presetBox.setTextWhenNothingSelected("No matches");
    } else if (matchingId > 0) {
      ui.presetBox.setTextWhenNothingSelected("Select preset");
      ui.presetBox.setSelectedId(matchingId, juce::dontSendNotification);
    } else if (filter.isEmpty() && firstId > 0) {
      ui.presetBox.setTextWhenNothingSelected("Select preset");
      ui.presetBox.setSelectedId(firstId, juce::dontSendNotification);
    } else {
      ui.presetBox.setTextWhenNothingSelected(juce::String(matchCount) + " matches");
    }
  }

  void applySelectedPreset(int p) {
    auto &ui = parts[(size_t)p];
    const int idx = ui.presetBox.getSelectedId() - 1;
    if (idx < 0)
      return;
    auto &layer = proc.layer(p);
    const int bankNum = layer.presetBankNumber(idx);
    const int progNum = layer.presetProgramNumber(idx);
    if (p == 0) {
      proc.bank.store(bankNum, std::memory_order_relaxed);
      proc.preset.store(progNum, std::memory_order_relaxed);
      proc.attack.store(0.5f, std::memory_order_relaxed);
      proc.decay.store(0.5f, std::memory_order_relaxed);
      proc.sustainLvl.store(1.0f, std::memory_order_relaxed);
      proc.release.store(0.5f, std::memory_order_relaxed);
      proc.cutoff.store(0.5f, std::memory_order_relaxed);
      proc.resonance.store(0.5f, std::memory_order_relaxed);
    } else {
      layer.bank.store(bankNum, std::memory_order_relaxed);
      layer.preset.store(progNum, std::memory_order_relaxed);
      layer.resetMacrosToDefault(false);
    }
    clearStripAutoFx();
    syncControlsFromProc();
  }

  void loadPatchIntoPart(int p, const juce::File &file, int bankNum, int progNum) {
    parts[(size_t)p].filterBox.setText({}, false);
    if (p == 0) {
      auto *sfState = new juce::DynamicObject();
      sfState->setProperty("path", file.getFullPathName());
      sfState->setProperty("bank", bankNum);
      sfState->setProperty("preset", progNum);
      proc.applyState(juce::var(sfState));
      proc.resetMacrosToDefault();
    } else {
      auto &layer = proc.layer(p);
      layer.active.store(true, std::memory_order_release);
      layer.bank.store(bankNum, std::memory_order_release);
      layer.preset.store(progNum, std::memory_order_release);
      layer.resetMacrosToDefault(true);
      layer.loadFileAsync(file);
      refreshMixerButtons();
    }
    clearStripAutoFx();
    syncControlsFromProc();
    slotRef.refreshAutoNameIfSoleInstrument();
    refreshBankBox(p);
    refreshPresetBox(p);
    repaint();
  }

  bool isInterestedInFileDrag(const juce::StringArray &files) override {
    for (const auto &f : files)
      if (f.toLowerCase().endsWith(".sf2") || f.toLowerCase().endsWith(".sfz"))
        return true;
    return false;
  }

  void filesDropped(const juce::StringArray &files, int x, int y) override {
    int targetPart = activePart;
    for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p) {
      const auto &b = editMode ? parts[(size_t)p].bayBounds : perfBays[(size_t)p].bayBounds;
      if (b.contains(x, y)) {
        targetPart = p;
        break;
      }
    }
    for (const auto &f : files) {
      juce::File bank(f);
      if (bank.existsAsFile() && (f.toLowerCase().endsWith(".sf2") || f.toLowerCase().endsWith(".sfz"))) {
        loadPatchIntoPart(targetPart, bank, 0, 0);
        return;
      }
    }
  }

  void clearStripAutoFx() {
    auto &strip = slotRef.getStrip();
    strip.irEnabled.store(false, std::memory_order_relaxed);
    strip.reverbEnabled.store(false, std::memory_order_relaxed);
    strip.chorusEnabled.store(false, std::memory_order_relaxed);
  }

  void promptSavePatch() {
    const auto loaded = proc.loadedFile();
    if (!loaded.existsAsFile())
      return;

    juce::String defaultName = activeUserPatchName;
    if (defaultName.isEmpty()) {
      for (int i = 0; i < proc.presetCount(); ++i) {
        if (proc.presetBankNumber(i) == proc.bank.load() &&
            proc.presetProgramNumber(i) == proc.preset.load()) {
          defaultName = proc.presetName(i);
          break;
        }
      }
    }
    if (defaultName.isEmpty())
      defaultName = loaded.getFileNameWithoutExtension();
    if (defaultName.isEmpty())
      defaultName = "Custom Patch";

    const auto friendlyBank = friendlyBankNameForFile(loaded);
    const auto loadedB = proc.partB.loadedFile();
    const auto friendlyBankB = friendlyBankNameForFile(loadedB);
    const auto loadedC = proc.partC.loadedFile();
    const auto friendlyBankC = friendlyBankNameForFile(loadedC);
    const auto loadedD = proc.partD.loadedFile();
    const auto friendlyBankD = friendlyBankNameForFile(loadedD);

    const bool hasExistingUserPatch = activeUserPatchId.isNotEmpty();
    auto *alert = new juce::AlertWindow(
        hasExistingUserPatch ? "Save / Update User Patch" : "Save User Patch",
        hasExistingUserPatch
            ? ("Update \"" + activeUserPatchName + "\" in place, or save as a new User Patch.")
            : ("Saves to your User Patches list (linked to " + friendlyBank + ")."),
        juce::MessageBoxIconType::NoIcon);
    alert->addTextEditor("name", defaultName, "Patch Name:");

    juce::StringArray categoryChoices;
    int defaultCatIdx = 0;
    for (int c = 0; c < static_cast<int>(Fanfare::SoundCategory::Count); ++c) {
      const auto cat = static_cast<Fanfare::SoundCategory>(c);
      categoryChoices.add(Fanfare::soundCategoryLabel(cat));
      if (activeUserPatchCategory.isNotEmpty() &&
          activeUserPatchCategory.equalsIgnoreCase(Fanfare::soundCategoryToken(cat)))
        defaultCatIdx = c;
    }
    alert->addComboBox("category", categoryChoices, "Category:");
    if (auto *cb = alert->getComboBoxComponent("category"))
      cb->setSelectedItemIndex(defaultCatIdx, juce::dontSendNotification);
    if (hasExistingUserPatch) {
      alert->addButton("Update Existing", 2, juce::KeyPress(juce::KeyPress::returnKey));
      alert->addButton("Save as New", 1);
    } else {
      alert->addButton("Save", 1, juce::KeyPress(juce::KeyPress::returnKey));
    }
    alert->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));

    juce::Component::SafePointer<SoundFontComponent> safe(this);
    alert->enterModalState(
        true,
        juce::ModalCallbackFunction::create([safe, alert, loaded, friendlyBank, loadedB, friendlyBankB,
                                             loadedC, friendlyBankC, loadedD, friendlyBankD](int result) {
          std::unique_ptr<juce::AlertWindow> guard(alert);
          if (safe == nullptr || result == 0)
            return;
          const auto patchName = alert->getTextEditorContents("name").trim();
          if (patchName.isEmpty())
            return;

          const int catIdx = alert->getComboBoxComponent("category") != nullptr
                                 ? alert->getComboBoxComponent("category")->getSelectedItemIndex()
                                 : 0;
          const auto catEnum = static_cast<Fanfare::SoundCategory>(
              juce::jlimit(0, static_cast<int>(Fanfare::SoundCategory::Count) - 1, catIdx));

          Fanfare::UserSoundPatch up;
          if (result == 2 && safe->activeUserPatchId.isNotEmpty()) {
            up.id = safe->activeUserPatchId;
            up.description = safe->activeUserPatchDescription;
          }
          up.name = patchName;
          up.sf2Path = loaded.getFullPathName();
          up.bankName = friendlyBank;
          up.categoryToken = Fanfare::soundCategoryToken(catEnum);
          up.bank = safe->proc.bank.load();
          up.preset = safe->proc.preset.load();
          up.attack = safe->proc.attack.load();
          up.decay = safe->proc.decay.load();
          up.sustain = safe->proc.sustainLvl.load();
          up.release = safe->proc.release.load();
          up.cutoff = safe->proc.cutoff.load();
          up.resonance = safe->proc.resonance.load();
          up.coarseTune = safe->proc.coarseTune.load();
          up.fineTune = safe->proc.fineTune.load();
          up.partAEnabled = safe->proc.partA.active.load();
          up.partALevel = safe->proc.partALevel.load();
          up.partAPan = safe->proc.partAPan.load();
          up.partALowNote = safe->proc.partALowNote.load();
          up.partAHighNote = safe->proc.partAHighNote.load();
          up.partAVelocityCurve = safe->proc.partAVelocityCurve.load();
          up.partAVelocitySense = safe->proc.partAVelocitySense.load();
          up.partBalance = safe->proc.partBalance.load();
          up.ampType = safe->proc.ampType.load();
          up.ampDrive = safe->proc.ampDrive.load();
          up.ampTone = safe->proc.ampTone.load();
          up.ampMix = safe->proc.ampMix.load();
          up.ampLevel = safe->proc.ampLevel.load();
          up.modFxType = safe->proc.modFxType.load();
          up.modFxRate = safe->proc.modFxRate.load();
          up.modFxDepth = safe->proc.modFxDepth.load();
          up.leslieFast = safe->proc.leslieFast.load();
          up.leslieMix = safe->proc.leslieMix.load();
          up.chorusType = safe->proc.chorusType.load();
          up.chorusMix = safe->proc.chorusMix.load();
          up.chorusRate = safe->proc.chorusRate.load();
          up.chorusDepth = safe->proc.chorusDepth.load();
          up.chorusFeedback = safe->proc.chorusFeedback.load();
          up.delayType = safe->proc.delayType.load();
          up.delayMix = safe->proc.delayMix.load();
          up.delayTimeMs = safe->proc.delayTimeMs.load();
          up.delayFeedback = safe->proc.delayFeedback.load();
          up.delayTone = safe->proc.delayTone.load();
          up.reverbType = safe->proc.reverbType.load();
          up.reverbMix = safe->proc.reverbMix.load();
          up.reverbSize = safe->proc.reverbSize.load();
          up.reverbDamping = safe->proc.reverbDamping.load();
          up.eqLowFreq = safe->proc.eqLowFreq.load();
          up.eqLowGainDb = safe->proc.eqLowGainDb.load();
          up.eqMidFreq = safe->proc.eqMidFreq.load();
          up.eqMidGainDb = safe->proc.eqMidGainDb.load();
          up.eqHighFreq = safe->proc.eqHighFreq.load();
          up.eqHighGainDb = safe->proc.eqHighGainDb.load();
          up.tuning = safe->proc.tuning.load();
          up.gain = safe->proc.gain.load();
          up.partBEnabled = safe->proc.partB.active.load() && loadedB.existsAsFile();
          if (up.partBEnabled) {
            up.partBSf2Path = loadedB.getFullPathName();
            up.partBBankName = friendlyBankB;
            up.partBBank = safe->proc.partB.bank.load();
            up.partBPreset = safe->proc.partB.preset.load();
            up.partBAttack = safe->proc.partB.attack.load();
            up.partBDecay = safe->proc.partB.decay.load();
            up.partBSustain = safe->proc.partB.sustainLvl.load();
            up.partBRelease = safe->proc.partB.release.load();
            up.partBCutoff = safe->proc.partB.cutoff.load();
            up.partBResonance = safe->proc.partB.resonance.load();
            up.partBCoarseTune = safe->proc.partB.coarseTune.load();
            up.partBFineTune = safe->proc.partB.fineTune.load();
            up.partBLevel = safe->proc.partB.level.load();
            up.partBPan = safe->proc.partB.pan.load();
            up.partBLowNote = safe->proc.partB.lowNote.load();
            up.partBHighNote = safe->proc.partB.highNote.load();
            up.partBVelocityCurve = safe->proc.partB.velocityCurve.load();
            up.partBVelocitySense = safe->proc.partB.velocitySense.load();
          }
          auto captureAux = [](const Fanfare::SoundFontLayer &layer, const juce::File &f,
                               const juce::String &bName, Fanfare::UserSoundPatch::AuxPart &dst) {
            dst.enabled = layer.active.load() && f.existsAsFile();
            if (!dst.enabled)
              return;
            dst.sf2Path = f.getFullPathName();
            dst.bankName = bName;
            dst.bank = layer.bank.load();
            dst.preset = layer.preset.load();
            dst.attack = layer.attack.load();
            dst.decay = layer.decay.load();
            dst.sustain = layer.sustainLvl.load();
            dst.release = layer.release.load();
            dst.cutoff = layer.cutoff.load();
            dst.resonance = layer.resonance.load();
            dst.coarseTune = layer.coarseTune.load();
            dst.fineTune = layer.fineTune.load();
            dst.level = layer.level.load();
            dst.pan = layer.pan.load();
            dst.lowNote = layer.lowNote.load();
            dst.highNote = layer.highNote.load();
            dst.velocityCurve = layer.velocityCurve.load();
            dst.velocitySense = layer.velocitySense.load();
          };
          captureAux(safe->proc.partC, loadedC, friendlyBankC, up.partC);
          captureAux(safe->proc.partD, loadedD, friendlyBankD, up.partD);
          up.partAReverbSend = safe->proc.partReverbSend[0].load();
          for (int idx = 0; idx < 3; ++idx) {
            auto src = safe->proc.partFx(idx + 1);
            auto &dst = up.auxPartFx[(size_t)idx];
            dst.ampType = src.ampType.load();
            dst.ampDrive = src.ampDrive.load();
            dst.ampTone = src.ampTone.load();
            dst.ampMix = src.ampMix.load();
            dst.ampLevel = src.ampLevel.load();
            dst.chorusType = src.chorusType.load();
            dst.chorusMix = src.chorusMix.load();
            dst.chorusRate = src.chorusRate.load();
            dst.chorusDepth = src.chorusDepth.load();
            dst.chorusFeedback = src.chorusFeedback.load();
            dst.delayType = src.delayType.load();
            dst.delayMix = src.delayMix.load();
            dst.delayTimeMs = src.delayTimeMs.load();
            dst.delayFeedback = src.delayFeedback.load();
            dst.delayTone = src.delayTone.load();
            dst.eqLowFreq = src.eqLowFreq.load();
            dst.eqLowGainDb = src.eqLowGainDb.load();
            dst.eqMidFreq = src.eqMidFreq.load();
            dst.eqMidGainDb = src.eqMidGainDb.load();
            dst.eqHighFreq = src.eqHighFreq.load();
            dst.eqHighGainDb = src.eqHighGainDb.load();
            dst.reverbSend = src.reverbSend.load();
          }
          const auto &ccTable = Fanfare::SoundFontProcessor::ccParamTable();
          for (const auto &def : ccTable) {
            const int cc = safe->proc.getCCForParam(def.id);
            if (cc != def.defaultCC)
              up.ccMap[def.id] = cc;
          }
          Fanfare::UserSoundPatchStore::getInstance().savePatch(up);
          safe->activeUserPatchId = up.id;
          safe->activeUserPatchName = up.name;
          safe->activeUserPatchCategory = up.categoryToken;
          safe->activeUserPatchDescription = up.description;
          safe->refreshEmbeddedLibrary();
        }));
  }

  void chooseBankFile(int p) {
    auto startDir = proc.layer(p).loadedFile().existsAsFile()
                        ? proc.layer(p).loadedFile().getParentDirectory()
                        : juce::File::getSpecialLocation(juce::File::userDocumentsDirectory);
    auto fcPtr = std::make_shared<juce::FileChooser>(
        "Choose a SoundFont 2 or SFZ instrument", startDir, "*.sf2;*.SF2;*.sfz;*.SFZ");
    juce::Component::SafePointer<SoundFontComponent> safe(this);
    fcPtr->launchAsync(
        juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [safe, fcPtr, p](const juce::FileChooser &fc) {
          if (safe == nullptr)
            return;
          const auto result = fc.getResult();
          if (result.existsAsFile())
            safe->loadPatchIntoPart(p, result, 0, 0);
        });
  }

  void refreshLibPathButton() {
    auto dir = Fanfare::soundLibraryStorageRoot();
    if (dir.getFullPathName().isEmpty())
      dir = FanfareConstants::getSoundLibraryCacheDirectory().getParentDirectory();
    auto root = dir.getFullPathName();
    if (root.length() > 26)
      root = "..." + root.substring(root.length() - 23);
    libPathBtn.setButtonText("LIB: " + root);
  }

  void maybePromptFirstRunOnboarding() {
    static bool promptedThisSession = false;
    if (promptedThisSession)
      return;
    const auto configuredRoot = Fanfare::AppSettings::getInstance().getString("soundLibraryRoot", "").trim();
    if (configuredRoot.isNotEmpty() || Fanfare::SoundLibraryStore::getInstance().installedCount() > 0)
      return;
    promptedThisSession = true;

    auto *alert = new juce::AlertWindow(
        "Welcome to Quadra - Sample Library Setup",
        "Quadra ships with two curated starter packs: 2Grands Plus Instruments (~720 MB, recommended) "
        "and Nice Instruments Extended (~380 MB) - about 1.1 GB combined.\n\n"
        "Do you have to download them? No. Should you? Totally - 720 MB is modest in sampled piano "
        "terms and these sounds punch way above their weight. Even if you usually use larger libraries, "
        "having them onboard makes larger setups more manageable and faster to load.\n\n"
        "First, pick a roomy drive or folder where Fanfare will store your offline sound packs "
        "(you can delete or add packs anytime).",
        juce::MessageBoxIconType::NoIcon);
    alert->addButton("Choose Folder...", 1, juce::KeyPress(juce::KeyPress::returnKey));
    alert->addButton("Skip for Now", 0, juce::KeyPress(juce::KeyPress::escapeKey));

    juce::Component::SafePointer<SoundFontComponent> safe(this);
    alert->enterModalState(
        true,
        juce::ModalCallbackFunction::create([safe, alert](int result) {
          std::unique_ptr<juce::AlertWindow> guard(alert);
          if (safe == nullptr || result != 1)
            return;
          safe->chooseLibraryRootAndOfferEssentialKeys();
        }));
  }

  void chooseLibraryRootAndOfferEssentialKeys() {
    auto initial = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory);
    auto fcPtr = std::make_shared<juce::FileChooser>(
        "Choose a Roomy Folder for Your Quadra Library", initial);
    juce::Component::SafePointer<SoundFontComponent> safe(this);
    fcPtr->launchAsync(
        juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
        [safe, fcPtr](const juce::FileChooser &fc) {
          if (safe == nullptr)
            return;
          const auto dir = fc.getResult();
          if (!dir.isDirectory())
            return;
          Fanfare::AppSettings::getInstance().setString("soundLibraryRoot", dir.getFullPathName());
          safe->refreshLibPathButton();
          safe->refreshEmbeddedLibrary();
          if (safe->embeddedLibrary != nullptr)
            safe->embeddedLibrary->setBrowseCloud(true);

          auto *dlAlert = new juce::AlertWindow(
              "Download Quadra 2-Pack Library (~1.1 GB Total)?",
              "Library folder set to:\n" + dir.getFullPathName() +
                  "\n\nWe strongly recommend grabbing BOTH companion packs together:\n"
                  "  1. 2Grands Plus Instruments (722 MB) - flagship grands, Rhodes, Wurli, organs, strings & guitars\n"
                  "  2. Nice Instruments Extended (382 MB) - stereo horn section, orchestral strings, CP80, clav & synths\n\n"
                  "Together they unlock Quadra's full Curated Library (~1.1 GB total). Downloads run in the "
                  "background while you keep playing, and you can delete or re-download either pack anytime.",
              juce::MessageBoxIconType::NoIcon);
          dlAlert->addButton("Download Both Packs (~1.1 GB)", 1, juce::KeyPress(juce::KeyPress::returnKey));
          dlAlert->addButton("Browse Packs First", 0, juce::KeyPress(juce::KeyPress::escapeKey));

          dlAlert->enterModalState(
              true,
              juce::ModalCallbackFunction::create([safe, dlAlert](int dlRes) {
                std::unique_ptr<juce::AlertWindow> guard(dlAlert);
                if (safe == nullptr || dlRes != 1)
                  return;
                auto &catalog = Fanfare::SoundLibraryCatalog::getInstance();
                catalog.load();
                if (const auto *inst1 = catalog.findById("bank-2grands-plus-v40"))
                  Fanfare::SoundLibraryDownloadManager::getInstance().enqueue(*inst1);
                if (const auto *inst2 = catalog.findById("bank-nice-instruments-v13"))
                  Fanfare::SoundLibraryDownloadManager::getInstance().enqueue(*inst2);
              }));
        });
  }

  void chooseLibraryRoot() {
    auto initial = Fanfare::soundLibraryStorageRoot();
    if (initial.getFullPathName().isEmpty())
      initial = FanfareConstants::getSoundLibraryCacheDirectory().getParentDirectory();
    auto fcPtr = std::make_shared<juce::FileChooser>(
        "Choose SoundFont Library Folder", initial);
    juce::Component::SafePointer<SoundFontComponent> safe(this);
    fcPtr->launchAsync(
        juce::FileBrowserComponent::openMode |
            juce::FileBrowserComponent::canSelectDirectories,
        [safe, fcPtr](const juce::FileChooser &fc) {
          if (safe == nullptr)
            return;
          const auto dir = fc.getResult();
          if (dir.isDirectory()) {
            Fanfare::AppSettings::getInstance().setString("soundLibraryRoot",
                                                          dir.getFullPathName());
            safe->refreshLibPathButton();
            safe->refreshEmbeddedLibrary();
          }
        });
  }

  RackSlot &slotRef;
  int chainIndex;
  Fanfare::SoundFontProcessor &proc;
  std::function<void()> closeCallback;
  bool minimized = false;
  bool editMode = false; // false = 4-Bay Hardware Rack Performance View, true = 2x2 Full Sound Editor
  int activePart = 0;

  static constexpr int kFxControlStart = 32;
  static constexpr int kEqControlStart = 38;
  static constexpr int kTotalControls = 44;
  static constexpr int kMaxDisplayedPresets = 4096;
  static constexpr int kGmPercussionBank = 128;
  static constexpr int kMinOverlayWidth = 960;
  static constexpr int kMinOverlayHeight = 560;
  static constexpr int kMaxOverlayWidth = 1520;
  static constexpr int kMaxOverlayHeight = 980;
  static constexpr int kHostMargin = 20;

  static juce::String noteNameForKey(int midiNote) {
    return juce::MidiMessage::getMidiNoteName(juce::jlimit(0, 127, midiNote), true, true, 3);
  }

  void toggleKeyRangeLearn(int p, bool isHigh) {
    if (p < 0 || p >= Fanfare::SoundFontProcessor::kNumParts)
      return;
    if (keyLearnPart == p && keyLearnHigh == isHigh) {
      keyLearnPart = -1;
    } else {
      keyLearnPart = p;
      keyLearnHigh = isHigh;
      keyLearnBaselineSeq = proc.getLastReceivedNoteSeq();
    }
    refreshKeyRangeButtons();
  }

  void resetPartKeyRange(int p) {
    if (p < 0 || p >= Fanfare::SoundFontProcessor::kNumParts)
      return;
    if (keyLearnPart == p)
      keyLearnPart = -1;
    if (p == 0) {
      proc.partALowNote.store(0, std::memory_order_release);
      proc.partAHighNote.store(127, std::memory_order_release);
      proc.partA.lowNote.store(0, std::memory_order_release);
      proc.partA.highNote.store(127, std::memory_order_release);
    } else {
      proc.layer(p).lowNote.store(0, std::memory_order_release);
      proc.layer(p).highNote.store(127, std::memory_order_release);
    }
    refreshKeyRangeButtons();
    repaint();
  }

  void refreshKeyRangeButtons() {
    for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p) {
      auto &ui = parts[(size_t)p];
      const int lo = (p == 0) ? proc.partALowNote.load(std::memory_order_relaxed)
                              : proc.layer(p).lowNote.load(std::memory_order_relaxed);
      const int hi = (p == 0) ? proc.partAHighNote.load(std::memory_order_relaxed)
                              : proc.layer(p).highNote.load(std::memory_order_relaxed);
      const bool learnLo = (keyLearnPart == p && !keyLearnHigh);
      const bool learnHi = (keyLearnPart == p && keyLearnHigh);
      const bool splitActive = (lo > 0 || hi < 127);

      ui.lowKeyBtn.setButtonText(learnLo ? "KEY?" : ("L:" + noteNameForKey(lo)));
      ui.highKeyBtn.setButtonText(learnHi ? "KEY?" : ("H:" + noteNameForKey(hi)));

      const auto normalBg = ThemeManager::get(Theme::Role::panel);
      const auto splitBg = partAccent(p).darker(0.55f);
      const auto learnBg = juce::Colour(0xFFB35300);
      ui.lowKeyBtn.setColour(juce::TextButton::buttonColourId,
                             learnLo ? learnBg : (splitActive ? splitBg : normalBg));
      ui.highKeyBtn.setColour(juce::TextButton::buttonColourId,
                              learnHi ? learnBg : (splitActive ? splitBg : normalBg));
    }
  }

  void initializePart(int p) {
    if (p < 0 || p >= Fanfare::SoundFontProcessor::kNumParts)
      return;
    if (keyLearnPart == p)
      keyLearnPart = -1;
    auto &layer = proc.layer(p);
    layer.unload();
    layer.resetMacrosToDefault(true);
    layer.lowNote.store(0, std::memory_order_release);
    layer.highNote.store(127, std::memory_order_release);
    layer.velocityCurve.store(0, std::memory_order_release);
    layer.velocitySense.store(1.0f, std::memory_order_release);
    if (p == 0) {
      proc.attack.store(0.5f, std::memory_order_release);
      proc.decay.store(0.5f, std::memory_order_release);
      proc.sustainLvl.store(1.0f, std::memory_order_release);
      proc.release.store(0.5f, std::memory_order_release);
      proc.cutoff.store(0.5f, std::memory_order_release);
      proc.resonance.store(0.5f, std::memory_order_release);
      proc.coarseTune.store(0.0f, std::memory_order_release);
      proc.fineTune.store(0.0f, std::memory_order_release);
      proc.partALevel.store(0.5f, std::memory_order_release);
      proc.partAPan.store(0.0f, std::memory_order_release);
      proc.partALowNote.store(0, std::memory_order_release);
      proc.partAHighNote.store(127, std::memory_order_release);
      proc.partAVelocityCurve.store(0, std::memory_order_release);
      proc.partAVelocitySense.store(1.0f, std::memory_order_release);
      proc.bank.store(0, std::memory_order_release);
      proc.preset.store(0, std::memory_order_release);
      layer.active.store(true, std::memory_order_release);
    } else {
      layer.active.store(false, std::memory_order_release);
    }
    parts[(size_t)p].filterBox.setText({}, false);
    lastLoadedFile[p] = juce::File();
    refreshBankBox(p);
    refreshPresetBox(p);
    refreshMixerButtons();
    syncControlsFromProc();
    slotRef.refreshAutoNameIfSoleInstrument();
    repaint();
  }

  void initializeWholeSound() {
    keyLearnPart = -1;
    activeUserPatchId.clear();
    activeUserPatchName.clear();
    activeUserPatchCategory.clear();
    activeUserPatchDescription.clear();
    proc.resetMacrosToDefault();
    for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p)
      initializePart(p);
    proc.partBalance.store(0.5f, std::memory_order_release);
    proc.tuning.store(0.5f, std::memory_order_release);
    proc.gain.store(0.5f, std::memory_order_release);
    proc.ampType.store(0, std::memory_order_release);
    proc.ampDrive.store(0.35f, std::memory_order_release);
    proc.ampTone.store(0.55f, std::memory_order_release);
    proc.ampMix.store(1.0f, std::memory_order_release);
    proc.ampLevel.store(0.5f, std::memory_order_release);
    proc.modFxType.store(0, std::memory_order_release);
    proc.modFxRate.store(0.45f, std::memory_order_release);
    proc.modFxDepth.store(0.65f, std::memory_order_release);
    proc.leslieFast.store(false, std::memory_order_release);
    proc.leslieMix.store(1.0f, std::memory_order_release);
    proc.chorusType.store(0, std::memory_order_release);
    proc.chorusMix.store(0.0f, std::memory_order_release);
    proc.chorusRate.store(0.45f, std::memory_order_release);
    proc.chorusDepth.store(0.55f, std::memory_order_release);
    proc.chorusFeedback.store(0.35f, std::memory_order_release);
    proc.delayType.store(0, std::memory_order_release);
    proc.delayMix.store(0.0f, std::memory_order_release);
    proc.delayTimeMs.store(320.0f, std::memory_order_release);
    proc.delayFeedback.store(0.35f, std::memory_order_release);
    proc.delayTone.store(0.65f, std::memory_order_release);
    proc.reverbType.store(0, std::memory_order_release);
    proc.reverbMix.store(0.0f, std::memory_order_release);
    proc.reverbSize.store(0.35f, std::memory_order_release);
    proc.reverbDamping.store(0.50f, std::memory_order_release);
    proc.eqLowFreq.store(110.0f, std::memory_order_release);
    proc.eqLowGainDb.store(0.0f, std::memory_order_release);
    proc.eqMidFreq.store(1200.0f, std::memory_order_release);
    proc.eqMidGainDb.store(0.0f, std::memory_order_release);
    proc.eqHighFreq.store(6500.0f, std::memory_order_release);
    proc.eqHighGainDb.store(0.0f, std::memory_order_release);
    syncControlsFromProc();
    repaint();
  }

  juce::String fxCtxParamId(int s) const {
    if (activeFxTab == 0) {
      static constexpr const char *kIds[4] = {"ampDrive", "ampTone", "ampMix", "ampLevel"};
      return (s >= 0 && s < 4) ? kIds[s] : "";
    }
    if (activeFxTab == 1) {
      static constexpr const char *kIds[4] = {"chorusMix", "chorusRate", "chorusDepth", "chorusFeedback"};
      return (s >= 0 && s < 4) ? kIds[s] : "";
    }
    if (activeFxTab == 2) {
      static constexpr const char *kIds[4] = {"delayMix", "delayTimeMs", "delayFeedback", "delayTone"};
      return (s >= 0 && s < 4) ? kIds[s] : "";
    }
    static constexpr const char *kIds[4] = {"reverbMix", "reverbSize", "reverbDamping", ""};
    return (s >= 0 && s < 4) ? kIds[s] : "";
  }

  float fxCtxParamValue(int s) const {
    auto pfx = const_cast<Fanfare::SoundFontProcessor&>(proc).partFx(activePart);
    if (activeFxTab == 0) {
      if (s == 0) return pfx.ampDrive.load(std::memory_order_relaxed);
      if (s == 1) return pfx.ampTone.load(std::memory_order_relaxed);
      if (s == 2) return pfx.ampMix.load(std::memory_order_relaxed);
      return pfx.ampLevel.load(std::memory_order_relaxed);
    }
    if (activeFxTab == 1) {
      if (s == 0) return pfx.chorusMix.load(std::memory_order_relaxed);
      if (s == 1) return pfx.chorusRate.load(std::memory_order_relaxed);
      if (s == 2) return pfx.chorusDepth.load(std::memory_order_relaxed);
      return pfx.chorusFeedback.load(std::memory_order_relaxed);
    }
    if (activeFxTab == 2) {
      if (s == 0) return pfx.delayMix.load(std::memory_order_relaxed);
      if (s == 1) return pfx.delayTimeMs.load(std::memory_order_relaxed);
      if (s == 2) return pfx.delayFeedback.load(std::memory_order_relaxed);
      return pfx.delayTone.load(std::memory_order_relaxed);
    }
    if (s == 0) return proc.reverbMix.load(std::memory_order_relaxed);
    if (s == 1) return proc.reverbSize.load(std::memory_order_relaxed);
    if (s == 2) return proc.reverbDamping.load(std::memory_order_relaxed);
    return pfx.reverbSend.load(std::memory_order_relaxed);
  }

  void refreshFxTabVisuals() {
    static const juce::Colour kTabAccents[4] = {
        juce::Colour(0xFFFF9800), juce::Colour(0xFF26A69A),
        juce::Colour(0xFF29B6F6), juce::Colour(0xFFAB47BC)};
    auto pfx = proc.partFx(activePart);
    const bool activeFlags[4] = {
        pfx.ampType.load(std::memory_order_relaxed) > 0 && pfx.ampMix.load(std::memory_order_relaxed) > 0.005f,
        pfx.chorusMix.load(std::memory_order_relaxed) > 0.005f,
        pfx.delayMix.load(std::memory_order_relaxed) > 0.005f,
        proc.reverbMix.load(std::memory_order_relaxed) > 0.005f &&
            pfx.reverbSend.load(std::memory_order_relaxed) > 0.005f};
    for (int t = 0; t < 4; ++t) {
      const bool sel = (t == activeFxTab);
      const bool eng = activeFlags[t];
      fxTabBtns[(size_t)t].setColour(juce::TextButton::textColourOffId,
                                     (sel || eng) ? kTabAccents[t].brighter(0.35f)
                                                  : ThemeManager::get(Theme::Role::textDim));
      fxTabBtns[(size_t)t].repaint();
    }
  }

  void refreshContextFxUi() {
    static const juce::Colour kTabAccents[4] = {
        juce::Colour(0xFFFFB74D), juce::Colour(0xFF4DB6AC),
        juce::Colour(0xFF4FC3F7), juce::Colour(0xFFBA68C8)};
    refreshFxTabVisuals();
    auto pfx = proc.partFx(activePart);

    const juce::Colour acc = kTabAccents[juce::jlimit(0, 3, activeFxTab)];
    for (auto &sl : fxCtxSliders) {
      sl.setColour(juce::Slider::trackColourId, acc);
      sl.setColour(juce::Slider::thumbColourId, acc.brighter(0.25f));
    }

    fxTypeBox.clear(juce::dontSendNotification);
    if (activeFxTab == 0) {
      fxTypeBox.addItem("Off", 1);
      fxTypeBox.addItem("Tube Warm", 2);
      fxTypeBox.addItem("Twin Amp", 3);
      fxTypeBox.addItem("Overdrive", 4);
      fxTypeBox.setSelectedId(juce::jlimit(0, 3, pfx.ampType.load()) + 1, juce::dontSendNotification);
      for (int s = 0; s < 4; ++s)
        fxCtxSliders[(size_t)s].setRange(0.0, 1.0, 0.005);
      fxCtxSliders[0].setValue(pfx.ampDrive.load(), juce::dontSendNotification);
      fxCtxSliders[1].setValue(pfx.ampTone.load(), juce::dontSendNotification);
      fxCtxSliders[2].setValue(pfx.ampMix.load(), juce::dontSendNotification);
      fxCtxSliders[3].setValue(pfx.ampLevel.load(), juce::dontSendNotification);
    } else if (activeFxTab == 1) {
      fxTypeBox.addItem("Juno Chorus", 1);
      fxTypeBox.addItem("Vintage Phaser", 2);
      fxTypeBox.addItem("Stereo Flanger", 3);
      fxTypeBox.setSelectedId(juce::jlimit(0, 2, pfx.chorusType.load()) + 1, juce::dontSendNotification);
      for (int s = 0; s < 4; ++s)
        fxCtxSliders[(size_t)s].setRange(0.0, 1.0, 0.005);
      fxCtxSliders[0].setValue(pfx.chorusMix.load(), juce::dontSendNotification);
      fxCtxSliders[1].setValue(pfx.chorusRate.load(), juce::dontSendNotification);
      fxCtxSliders[2].setValue(pfx.chorusDepth.load(), juce::dontSendNotification);
      fxCtxSliders[3].setValue(pfx.chorusFeedback.load(), juce::dontSendNotification);
    } else if (activeFxTab == 2) {
      fxTypeBox.addItem("Ping-Pong", 1);
      fxTypeBox.addItem("Stereo", 2);
      fxTypeBox.addItem("Tape Echo", 3);
      fxTypeBox.addItem("Slapback", 4);
      fxTypeBox.setSelectedId(juce::jlimit(0, 3, pfx.delayType.load()) + 1, juce::dontSendNotification);
      fxCtxSliders[0].setRange(0.0, 1.0, 0.005);
      fxCtxSliders[1].setRange(40.0, 800.0, 1.0);
      fxCtxSliders[2].setRange(0.0, 0.80, 0.005);
      fxCtxSliders[3].setRange(0.0, 1.0, 0.005);
      fxCtxSliders[0].setValue(pfx.delayMix.load(), juce::dontSendNotification);
      fxCtxSliders[1].setValue(pfx.delayTimeMs.load(), juce::dontSendNotification);
      fxCtxSliders[2].setValue(pfx.delayFeedback.load(), juce::dontSendNotification);
      fxCtxSliders[3].setValue(pfx.delayTone.load(), juce::dontSendNotification);
    } else {
      fxTypeBox.addItem("Hall", 1);
      fxTypeBox.addItem("Room", 2);
      fxTypeBox.addItem("Plate", 3);
      fxTypeBox.setSelectedId(juce::jlimit(0, 2, proc.reverbType.load()) + 1, juce::dontSendNotification);
      for (int s = 0; s < 4; ++s)
        fxCtxSliders[(size_t)s].setRange(0.0, 1.0, 0.005);
      fxCtxSliders[0].setValue(proc.reverbMix.load(), juce::dontSendNotification);
      fxCtxSliders[1].setValue(proc.reverbSize.load(), juce::dontSendNotification);
      fxCtxSliders[2].setValue(proc.reverbDamping.load(), juce::dontSendNotification);
      fxCtxSliders[3].setValue(pfx.reverbSend.load(), juce::dontSendNotification);
    }
    updateContextFxLabels();
  }

  void updateContextFxLabels() {
    if (activeFxTab == 0) {
      fxCtxLabels[0].setText("DRIVE", juce::dontSendNotification);
      fxCtxLabels[1].setText("TONE", juce::dontSendNotification);
      fxCtxLabels[2].setText("MIX", juce::dontSendNotification);
      fxCtxLabels[3].setText("LEVEL", juce::dontSendNotification);
    } else if (activeFxTab == 1) {
      fxCtxLabels[0].setText("MIX", juce::dontSendNotification);
      fxCtxLabels[1].setText("RATE", juce::dontSendNotification);
      fxCtxLabels[2].setText("DEPTH", juce::dontSendNotification);
      fxCtxLabels[3].setText("FDBK", juce::dontSendNotification);
    } else if (activeFxTab == 2) {
      const float ms = static_cast<float>(fxCtxSliders[1].getValue());
      const int shownMs = (proc.partFx(activePart).delayType.load() == 3)
          ? juce::roundToInt(40.0f + (ms - 40.0f) * (120.0f / 760.0f))
          : juce::roundToInt(ms);
      fxCtxLabels[0].setText("MIX", juce::dontSendNotification);
      fxCtxLabels[1].setText(juce::String(shownMs) + "MS", juce::dontSendNotification);
      fxCtxLabels[2].setText("FDBK", juce::dontSendNotification);
      fxCtxLabels[3].setText("TONE", juce::dontSendNotification);
    } else {
      fxCtxLabels[0].setText("MIX", juce::dontSendNotification);
      fxCtxLabels[1].setText("SIZE", juce::dontSendNotification);
      fxCtxLabels[2].setText("DAMP", juce::dontSendNotification);
      fxCtxLabels[3].setText("SEND", juce::dontSendNotification);
    }
  }

  struct PartUi {
    juce::Rectangle<int> bayBounds, adsrBounds;
    juce::TextButton targetBtn, loadBtn, initPartBtn, lowKeyBtn, highKeyBtn;
    juce::ComboBox bankBox, presetBox, velCurveBox;
    juce::Slider velSenseSlider;
    std::vector<juce::File> bankFiles;
    juce::TextEditor filterBox;
    juce::Label statusLbl, velSenseLbl;
  };
  std::array<PartUi, Fanfare::SoundFontProcessor::kNumParts> parts;

  struct PerfSectionUi {
    juce::Rectangle<int> bayBounds, scopeBounds, vuBounds, presetBarBounds;
    juce::TextButton powerBtn, editBtn;
    std::array<juce::Slider, 4> knobs;
    std::array<juce::Label, 4> labels;
  };
  std::array<PerfSectionUi, Fanfare::SoundFontProcessor::kNumParts> perfBays;
public:
  std::function<void()> onTogglePopOut;
  void setPoppedOut(bool popped) {
    isPoppedOut = popped;
    popOutBtn.setButtonText(popped ? "DOCK" : "POP");
    if (resizer != nullptr)
      resizer->setVisible(!popped);
  }
  bool getIsPoppedOut() const noexcept { return isPoppedOut; }

private:
  void paintNowPlayingCard(juce::Graphics &g, juce::Rectangle<int> area) const {
    if (area.isEmpty())
      return;
    const auto r = area.toFloat();
    g.setColour(juce::Colour(0xFF0E1218));
    g.fillRoundedRectangle(r, 7.0f);
    g.setColour(juce::Colour(0xFFFF8C00).withAlpha(0.70f));
    g.fillRoundedRectangle(r.withHeight(2.5f), 1.5f);
    g.setColour(ThemeManager::get(Theme::Role::border).withAlpha(0.7f));
    g.drawRoundedRectangle(r.reduced(0.5f), 7.0f, 1.0f);

    auto inner = area.reduced(12, 10);
    // Header row: NOW PLAYING pill + active part count
    auto hdr = inner.removeFromTop(18);
    g.setColour(juce::Colour(0xFFFF8C00));
    g.setFont(BoutiqueLookAndFeel::monoFont(9.5f, true));
    g.drawText("NOW PLAYING", hdr.removeFromLeft(96), juce::Justification::centredLeft, false);

    int activeCount = 0;
    juce::StringArray partSummary;
    for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p) {
      if (proc.layer(p).active.load(std::memory_order_relaxed) && proc.layer(p).isLoaded()) {
        ++activeCount;
        partSummary.add("Deck " + partLetter(p) + ": " + currentPresetDisplayForPart(p));
      }
    }
    const juce::String countText = juce::String(juce::jmax(1, activeCount)) + "-PART";
    g.setColour(juce::Colour(0xFF64D8FF));
    g.setFont(BoutiqueLookAndFeel::monoFont(9.0f, true));
    g.drawText(countText, hdr, juce::Justification::centredRight, false);

    inner.removeFromTop(6);
    // Thumbnail well
    const int thumbH = juce::jlimit(78, 128, inner.getHeight() / 3);
    auto thumbBox = inner.removeFromTop(thumbH).toFloat();
    g.setColour(juce::Colour(0xFF151B24));
    g.fillRoundedRectangle(thumbBox, 6.0f);

    // Resolve bespoke User Patch / preset stage photo first, then pack thumbnail, then vector art
    bool drewThumb = false;
    const auto pTitleLower = (activeUserPatchName + " " + currentPresetDisplayForPart(0)).toLowerCase();
    const auto matchKey = activeUserPatchName.isNotEmpty()
                              ? activeUserPatchName.toLowerCase()
                              : currentPresetDisplayForPart(0).toLowerCase();
    if (proc.isLoaded() || activeUserPatchName.isNotEmpty()) {
      const unsigned char *rawPtr = nullptr;
      std::size_t rawSize = 0;
      if (matchKey.contains("bombastic") || matchKey.contains("orchestra") ||
          matchKey.contains("symphon") || matchKey.contains("timpani") ||
          (matchKey.contains("string") && !matchKey.contains("guitar"))) {
        rawPtr = Fanfare::UserPatchThumbs::kBombasticOrchestra;
        rawSize = Fanfare::UserPatchThumbs::kBombasticOrchestraSize;
      } else if (matchKey.contains("leslie") && matchKey.contains("clav")) {
        rawPtr = Fanfare::UserPatchThumbs::kLesliedClavinet;
        rawSize = Fanfare::UserPatchThumbs::kLesliedClavinetSize;
      } else if (matchKey.contains("phased") && matchKey.contains("clav")) {
        rawPtr = Fanfare::UserPatchThumbs::kPhasedClavinet;
        rawSize = Fanfare::UserPatchThumbs::kPhasedClavinetSize;
      } else if (matchKey.contains("stage") && matchKey.contains("clav")) {
        rawPtr = Fanfare::UserPatchThumbs::kStageClavinet;
        rawSize = Fanfare::UserPatchThumbs::kStageClavinetSize;
      } else if (matchKey.contains("clav")) {
        rawPtr = Fanfare::UserPatchThumbs::kStageClavinet;
        rawSize = Fanfare::UserPatchThumbs::kStageClavinetSize;
      } else if (matchKey.contains("phased") && matchKey.contains("rhodes")) {
        rawPtr = Fanfare::UserPatchThumbs::kPhasedRhodes;
        rawSize = Fanfare::UserPatchThumbs::kPhasedRhodesSize;
      } else if (matchKey.contains("rock b3") || matchKey.contains("b3") ||
                 matchKey.contains("hammond") || matchKey.contains("organ")) {
        rawPtr = Fanfare::UserPatchThumbs::kRockB3;
        rawSize = Fanfare::UserPatchThumbs::kRockB3Size;
      } else if (matchKey.contains("fanfare pad") || matchKey.contains("pad")) {
        rawPtr = Fanfare::UserPatchThumbs::kFanfarePad;
        rawSize = Fanfare::UserPatchThumbs::kFanfarePadSize;
      } else if (matchKey.contains("chateau")) {
        rawPtr = Fanfare::UserPatchThumbs::kChateauGrand;
        rawSize = Fanfare::UserPatchThumbs::kChateauGrandSize;
      } else if (matchKey.contains("yamaha") || matchKey.contains("c5")) {
        rawPtr = Fanfare::UserPatchThumbs::kYamahaC5;
        rawSize = Fanfare::UserPatchThumbs::kYamahaC5Size;
      } else if (matchKey.contains("don't stop") || matchKey.contains("grand") ||
                 matchKey.contains("piano")) {
        rawPtr = Fanfare::UserPatchThumbs::kArenaGrand;
        rawSize = Fanfare::UserPatchThumbs::kArenaGrandSize;
      } else if (matchKey.contains("synth") || matchKey.contains("rhodes") ||
                 matchKey.contains("wurli") || matchKey.contains("ep") ||
                 matchKey.contains("lead")) {
        rawPtr = Fanfare::UserPatchThumbs::kStageSynths;
        rawSize = Fanfare::UserPatchThumbs::kStageSynthsSize;
      }
      if (rawPtr != nullptr && rawSize > 0) {
        const juce::Image img = juce::ImageCache::getFromMemory(rawPtr, static_cast<int>(rawSize));
        if (img.isValid()) {
          juce::Graphics::ScopedSaveState ss(g);
          juce::Path clip;
          clip.addRoundedRectangle(thumbBox, 6.0f);
          g.reduceClipRegion(clip);
          g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
          g.drawImageWithin(img,
                            juce::roundToInt(thumbBox.getX()), juce::roundToInt(thumbBox.getY()),
                            juce::roundToInt(thumbBox.getWidth()), juce::roundToInt(thumbBox.getHeight()),
                            juce::RectanglePlacement::fillDestination, false);
          drewThumb = true;
        }
      }
    }

    const auto fPath = proc.loadedFile().getFullPathName().toLowerCase();
    juce::String thumbId = "bank-2grands-plus-v40";
    if (pTitleLower.contains("horn") || pTitleLower.contains("brass") || pTitleLower.contains("call me al") ||
        fPath.contains("nice-instruments") || fPath.contains("nice instruments"))
      thumbId = "bank-nice-instruments-v13";
    else if (pTitleLower.contains("rhodes") || pTitleLower.contains("wurli") || pTitleLower.contains("ep") ||
             fPath.contains("essential"))
      thumbId = "bank-essential-keys-v96";
    else if (fPath.contains("fazioli"))
      thumbId = "bank-fazioli-f308-v26";
    else if (fPath.contains("dsoundfont"))
      thumbId = "bank-dsoundfont-v4";
    else if (fPath.contains("tyros"))
      thumbId = "bank-yamaha-tyros-4";
    else if (fPath.contains("synth02") || fPath.contains("sfcd"))
      thumbId = "sfcd-ii-synth02s";

    if (!drewThumb && (!proc.isLoaded() || !Fanfare::SoundLibraryArtwork::paintPackThumbnail(g, thumbId, thumbBox, 6.0f))) {
      const juce::String artId = activeUserPatchCategory.isNotEmpty()
          ? ("icon_" + activeUserPatchCategory)
          : juce::String("icon_piano_keys");
      Fanfare::SoundLibraryArtwork::paint(g, artId, thumbBox.reduced(16.0f, 10.0f), juce::Colour(0xFFFF9800));
    }
    g.setColour(juce::Colours::white.withAlpha(0.12f));
    g.drawRoundedRectangle(thumbBox.reduced(0.5f), 6.0f, 1.0f);

    inner.removeFromTop(10);
    // Big bold preset title
    const juce::String titleText = activeUserPatchName.isNotEmpty()
        ? activeUserPatchName
        : (proc.isLoaded() ? currentPresetDisplayForPart(0) : juce::String("No Preset Loaded"));
    g.setColour(ThemeManager::get(Theme::Role::text));
    g.setFont(BoutiqueLookAndFeel::uiFont(16.0f, true));
    g.drawFittedText(titleText, inner.removeFromTop(38), juce::Justification::topLeft, 2, 0.88f);

    inner.removeFromTop(6);
    if (proc.isLoaded() && activeUserPatchDescription.isNotEmpty()) {
      const int descH = juce::jmin(92, juce::jmax(48, inner.getHeight() / 2));
      g.setColour(ThemeManager::get(Theme::Role::text).withAlpha(0.88f));
      g.setFont(BoutiqueLookAndFeel::uiFont(12.0f));
      g.drawFittedText(activeUserPatchDescription, inner.removeFromTop(descH),
                       juce::Justification::topLeft, 5, 0.90f);
      inner.removeFromTop(6);
    }

    // Paragraph blurb summarizing decks + active FX
    juce::String blurb;
    if (!proc.isLoaded()) {
      blurb = "Select any User Patch from the library on the right, or click a tape deck above to load a sound.";
    } else {
      blurb = partSummary.joinIntoString("  |  ") + ".";
      juce::StringArray fxList;
      if (proc.modFxType.load(std::memory_order_relaxed) == 1) fxList.add("Tremolo");
      else if (proc.modFxType.load(std::memory_order_relaxed) == 2) fxList.add("Leslie 122");
      for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p) {
        if (!proc.layer(p).active.load(std::memory_order_relaxed) || !proc.layer(p).isLoaded())
          continue;
        auto pfx = const_cast<Fanfare::SoundFontProcessor&>(proc).partFx(p);
        if (pfx.ampType.load(std::memory_order_relaxed) > 0 && pfx.ampMix.load(std::memory_order_relaxed) > 0.01f)
          fxList.addIfNotAlreadyThere("Amp Drive");
        if (pfx.chorusMix.load(std::memory_order_relaxed) > 0.01f) {
          const int ct = pfx.chorusType.load(std::memory_order_relaxed);
          fxList.addIfNotAlreadyThere(ct == 1 ? "Phaser" : (ct == 2 ? "Flanger" : "Juno Chorus"));
        }
        if (pfx.delayMix.load(std::memory_order_relaxed) > 0.01f)
          fxList.addIfNotAlreadyThere("Delay");
      }
      if (proc.reverbMix.load(std::memory_order_relaxed) > 0.01f) {
        const int rt = proc.reverbType.load(std::memory_order_relaxed);
        fxList.add(rt == 1 ? "Room Reverb" : (rt == 2 ? "Plate Reverb" : "Hall Reverb"));
      }
      if (!fxList.isEmpty())
        blurb << "\n\nActive FX: " << fxList.joinIntoString(", ") << ".";
    }
    g.setColour(ThemeManager::get(Theme::Role::textDim));
    g.setFont(BoutiqueLookAndFeel::uiFont(11.0f));
    g.drawFittedText(blurb, inner, juce::Justification::topLeft, 8, 0.90f);
  }

  struct DrawerBackdrop : public juce::Component {
    int drawerWidth = 300;
    std::function<void()> onDismiss;

    void paint(juce::Graphics &g) override {
      const auto r = getLocalBounds().toFloat();
      const float dw = static_cast<float>(juce::jmin(drawerWidth, getWidth()));
      g.setColour(juce::Colours::black.withAlpha(0.45f));
      g.fillRect(r.withTrimmedLeft(dw));
      juce::ColourGradient shadow(juce::Colours::black.withAlpha(0.55f), dw, 0.0f,
                                  juce::Colours::transparentBlack, dw + 14.0f, 0.0f, false);
      g.setGradientFill(shadow);
      g.fillRect(dw, 0.0f, 14.0f, r.getHeight());
      const auto panel = r.withWidth(dw);
      g.setColour(juce::Colour(0xFF0E1218));
      g.fillRoundedRectangle(panel, 6.0f);
      g.setColour(juce::Colour(0xFFFF8C00).withAlpha(0.75f));
      g.fillRoundedRectangle(panel.withWidth(2.5f).reduced(0.0f, 3.0f), 1.2f);
      g.setColour(ThemeManager::get(Theme::Role::border).withAlpha(0.85f));
      g.drawRoundedRectangle(panel.reduced(0.5f), 6.0f, 1.0f);
    }

    void mouseDown(const juce::MouseEvent &e) override {
      if (e.x > drawerWidth && onDismiss)
        onDismiss();
    }
  };

  juce::Rectangle<int> rackChassisBounds, realisticBadgeBounds, masterLedBounds, masterScopeBounds, nowPlayingBounds;
  juce::Rectangle<int> collapsedLibRailBounds;
  DrawerBackdrop drawerBackdrop;
  std::array<float, Fanfare::SoundFontProcessor::kNumParts> reelAngles{0.0f, 0.8f, 1.6f, 2.4f};
  std::array<float, Fanfare::SoundFontProcessor::kNumParts> reelVel{0.0f, 0.0f, 0.0f, 0.0f};
  bool perfNeedsSettleRepaint = true;
  juce::TextButton editModeBtn, sidebarToggleBtn, popOutBtn;
  bool librarySidebarOpen = true;
  bool libraryDrawerOpen = false;
  bool isNarrowEditLayout = false;
  bool isPoppedOut = false;

  struct PartMixerUi {
    juce::Rectangle<int> cardBounds;
    juce::TextButton powerBtn;
    juce::Label levelLbl, panLbl;
    juce::Slider levelSlider, panSlider;
  };
  std::array<PartMixerUi, Fanfare::SoundFontProcessor::kNumParts> mixer;

  std::array<Fanfare::SoundFontLayer::LoadState, Fanfare::SoundFontProcessor::kNumParts> lastLoadState{
      Fanfare::SoundFontLayer::LoadState::Idle, Fanfare::SoundFontLayer::LoadState::Idle,
      Fanfare::SoundFontLayer::LoadState::Idle, Fanfare::SoundFontLayer::LoadState::Idle};
  std::array<juce::File, Fanfare::SoundFontProcessor::kNumParts> lastLoadedFile;
  int lastStoreInstalledCount = -1;
  std::function<void()> onOpenLibrary;
  std::function<void()> onOpenCloudCatalog;

  struct SectionBox {
    juce::Rectangle<int> bounds;
    juce::String title;
    juce::Colour accent;
  };
  std::array<SectionBox, 3> fxSectionBoxes;

  Fanfare::OverlayDragger overlayDragger;
  juce::ComponentBoundsConstrainer resizeLimits;
  std::unique_ptr<juce::ResizableCornerComponent> resizer;
  bool userResized = false;
  bool applyingHostBounds = false;
  Fanfare::SoundCartLookAndFeel soundCartLnf;
  int learningControlIdx = -99;
  int keyLearnPart = -1;
  bool keyLearnHigh = false;
  uint32_t keyLearnBaselineSeq = 0;
  juce::String activeUserPatchId, activeUserPatchName, activeUserPatchCategory, activeUserPatchDescription;
  int draggedEqBand = -1;
  int draggedAdsrPart = -1;
  int draggedAdsrPoint = -1;
  juce::Rectangle<int> eqCurveBounds;

  int activeFxTab = 0; // 0=AMP, 1=MOD, 2=DLY, 3=REV
  std::array<juce::TextButton, 4> fxTabBtns;
  juce::ComboBox fxTypeBox;
  std::array<juce::Slider, 4> fxCtxSliders;
  std::array<juce::Label, 4> fxCtxLabels;

  juce::Label titleLbl, subtitleLbl, voicePillLbl, masterLbl, modRateLbl, modDepthLbl, leslieMixLbl;
  juce::Slider masterSlider, modRateSlider, modDepthSlider, leslieMixSlider;
  juce::ComboBox modTypeBox;
  juce::TextButton leslieSpeedBtn;
  juce::TextButton powerBtn, panicBtn, savePatchBtn, initSoundBtn, libraryBtn, banksBtn, closeBtn, libPathBtn;
  std::unique_ptr<Fanfare::SoundLibraryBrowser> embeddedLibrary;
  std::unique_ptr<Fanfare::QuadraSoundPickerPopover> soundPickerPopover;
  std::array<juce::Slider, kTotalControls> controls;
  std::array<juce::Label, kTotalControls> controlLabels;

  JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SoundFontComponent)
};
