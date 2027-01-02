#pragma once

#include <JuceHeader.h>
#include "../../../I18n.h"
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
#include "QuadraBrushedMetalData.h"
#include "QuadraSoundPickerPopover.h"
#include "../../../SoundLibrary/SoundLibraryPaths.h"
#include "../../../SoundLibrary/SoundLibraryArtwork.h"
#include "NowPlayingCard.h"
#include "QuadraLibraryDrawer.h"
#include "QuadraUiConstants.h"
#include "QuadraUserPatchIO.h"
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
#include "../SoundFontPresetCatalog.h"

class SoundFontComponent : public juce::Component,
                           private juce::Timer,
                           private juce::FileDragAndDropTarget {
public:
  SoundFontComponent(RackSlot &slot, std::function<void()> onClose, int chainIdx = 0)
      : slotRef(slot), chainIndex(juce::jlimit(0, 2, chainIdx)),
        proc(slot.getSoundFont(chainIndex)), closeCallback(std::move(onClose)) {
    setWantsKeyboardFocus(true);

    titleLbl.setText(TR_ID("label:e86b46a2", "QUADRAQ"), juce::dontSendNotification);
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
    editModeBtn.setButtonText(TR("EDIT"));
    editModeBtn.setTooltip(TR_ID("tooltip:ac3cdb8f", "Switch between the Quadra 4-bay Hardware Rack view and the Full Sound Editor"));
    editModeBtn.onClick = [this] { setEditMode(!editMode); };
    addAndMakeVisible(editModeBtn);

    collapseDecksBtn.setButtonText("^");
    collapseDecksBtn.setTooltip(TR("Collapse or expand the 4 tape decks to give the Sound Library more vertical space"));
    collapseDecksBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF252D38));
    collapseDecksBtn.onClick = [this] {
      decksCollapsed = !decksCollapsed;
      collapseDecksBtn.setButtonText(decksCollapsed ? "v" : "^");
      resized();
      repaint();
    };
    addAndMakeVisible(collapseDecksBtn);

    brushedMetalBg = juce::ImageFileFormat::loadFrom(
        QuadraBrushedMetalData::kMetalJpg, QuadraBrushedMetalData::kMetalJpgSize);
    quadraRtaSmoothed.fill(-80.0f);

    // [AMP | FILTER] envelope mode toggle + bipolar ENV AMT machined dial
    envAmpBtn.setButtonText(TR("AMP"));
    envAmpBtn.setTooltip(TR("Edit Part Amp Envelope (Attack, Decay, Sustain, Release)"));
    envAmpBtn.onClick = [this] { setEditingFilterEnv(false); };
    addChildComponent(envAmpBtn);

    envFiltBtn.setButtonText(TR("FILTER"));
    envFiltBtn.setTooltip(TR("Edit Part Filter Envelope (modulates Cutoff when ENV AMT != 0%)"));
    envFiltBtn.onClick = [this] { setEditingFilterEnv(true); };
    addChildComponent(envFiltBtn);

    filtEnvAmtDial.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    filtEnvAmtDial.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    filtEnvAmtDial.setRange(-1.0, 1.0, 0.01);
    filtEnvAmtDial.setDoubleClickReturnValue(true, 0.0);
    filtEnvAmtDial.setColour(juce::Slider::rotarySliderFillColourId, juce::Colour(0xFF22D3EE));
    filtEnvAmtDial.setLookAndFeel(&soundCartLnf);
    filtEnvAmtDial.setTooltip(TR("Filter Envelope Amount (-100% to +100%; 0% = bypassed)"));
    filtEnvAmtDial.onValueChange = [this] {
      const float v = static_cast<float>(filtEnvAmtDial.getValue());
      proc.layer(activePart).filtEnvAmt.store(v, std::memory_order_relaxed);
      updateFiltEnvAmtLabel();
    };
    addChildComponent(filtEnvAmtDial);

    filtEnvAmtLbl.setJustificationType(juce::Justification::centred);
    filtEnvAmtLbl.setFont(BoutiqueLookAndFeel::condensedFont(9.5f, 0.05f));
    filtEnvAmtLbl.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::textDim));
    addChildComponent(filtEnvAmtLbl);
    updateFiltEnvAmtLabel();

    sidebarToggleBtn.setButtonText(TR_ID("button:2a548c9d", "<< LIB"));
    sidebarToggleBtn.setTooltip(TR_ID("tooltip:26bb44e0", "Show or collapse the Left Patch & Sound Library drawer"));
    sidebarToggleBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF252D38));
    sidebarToggleBtn.onClick = [this] {
      if (isNarrowEditLayout)
        libraryDrawerOpen = !libraryDrawerOpen;
      else
        librarySidebarOpen = !librarySidebarOpen;
      resized();
      repaint();
      focusDrawerIfOpen();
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

    popOutBtn.setButtonText(TR("POPOUT"));
    popOutBtn.setTooltip(TR_ID("tooltip:b024c91b", "Pop Quadra out into a separate window (drag to a second monitor) or dock back into Fanfare"));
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
      pb.powerBtn.setTooltip(TR_ID("tooltip:cda2f080", "Enable or mute Part ") + partLetter(p) + " [Right-click to MIDI Learn]");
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

      pb.editBtn.setButtonText(TR("EDIT"));
      pb.editBtn.setTooltip(TR_ID("tooltip:ff3ea507", "Open full editor focused on Part ") + partLetter(p));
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
          l.setTooltip(TR_ID("tooltip:b47bef8a", "Coarse Transpose (-24..+24 st) - click to type a number, or double-click slider for 0"));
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
        activePart = p;
        refreshMixerButtons();
        refreshPartTargetButtons();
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
      m.levelSlider.setTooltip(TR_ID("tooltip:3e269a0f", "Part ") + partLetter(p) + " Volume [Right-click to MIDI Learn]");
      m.levelSlider.onValueChange = [this, p] {
        const float v = static_cast<float>(mixer[p].levelSlider.getValue());
        if (p == 0)
          proc.partALevel.store(v, std::memory_order_relaxed);
        else
          proc.layer(p).level.store(v, std::memory_order_relaxed);
        updateMixerLabels(p);
      };
      addAndMakeVisible(m.levelSlider);

      m.levelLbl.setJustificationType(juce::Justification::centredRight);
      m.levelLbl.setFont(BoutiqueLookAndFeel::monoFont(8.5f));
      m.levelLbl.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::textDim));
      m.levelLbl.setInterceptsMouseClicks(false, false);
      addAndMakeVisible(m.levelLbl);

      m.panSlider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
      m.panSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
      m.panSlider.setRange(-1.0, 1.0, 0.01);
      m.panSlider.setDoubleClickReturnValue(true, 0.0);
      m.panSlider.setColour(juce::Slider::rotarySliderFillColourId, col.brighter(0.15f));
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
      m.panLbl.setInterceptsMouseClicks(false, false);
      addAndMakeVisible(m.panLbl);
    }

    // Selectable Mod FX (Off / Stereo Tremolo / Leslie 122 Rotary)
    modTypeBox.addItem(TR_ID("menu:9dd61960", "OFF"), 1);
    modTypeBox.addItem(TR_ID("menu:7c1986f8", "TREMOLO"), 2);
    modTypeBox.addItem(TR_ID("menu:3a7e464f", "LESLIE 122"), 3);
    modTypeBox.setTooltip(TR_ID("tooltip:97797b52", "Select additional modulation FX: Stereo Suitcase Tremolo or Dual-Rotor Leslie 122"));
    modTypeBox.onChange = [this] {
      const int mode = juce::jlimit(0, 2, modTypeBox.getSelectedId() - 1);
      proc.modFxType.store(mode, std::memory_order_release);
      refreshModFxUi();
    };
    addAndMakeVisible(modTypeBox);

    leslieSpeedBtn.setClickingTogglesState(true);
    leslieSpeedBtn.setTooltip(TR_ID("tooltip:2c3e1b7b", "Toggle Leslie 122 rotor speed (Slow / Fast) [Right-click to MIDI Learn]"));
    leslieSpeedBtn.addMouseListener(this, false);
    leslieSpeedBtn.onClick = [this] {
      proc.leslieFast.store(leslieSpeedBtn.getToggleState(), std::memory_order_release);
      refreshModFxUi();
    };
    addAndMakeVisible(leslieSpeedBtn);

    auto setupModFader = [this](juce::Slider &s, juce::Label &l, double defVal,
                                const juce::String &tip, std::function<void(float)> onChange) {
      s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
      s.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
      s.setRange(0.0, 1.0, 0.005);
      s.setDoubleClickReturnValue(true, defVal);
      s.setColour(juce::Slider::backgroundColourId, ThemeManager::get(Theme::Role::border));
      s.setColour(juce::Slider::rotarySliderFillColourId, juce::Colour(0xFFE8C882));
      s.setColour(juce::Slider::rotarySliderOutlineColourId, juce::Colour(0xFF28313D));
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

    powerBtn.setButtonText(proc.enabled.load() ? TR("ON") : TR("OFF"));
    powerBtn.setToggleState(proc.enabled.load(), juce::dontSendNotification);
    powerBtn.setTooltip(TR_ID("tooltip:8cab1243", "Enable or bypass the Quadra slot"));
    powerBtn.onClick = [this] {
      proc.enabled.store(powerBtn.getToggleState());
      powerBtn.setButtonText(powerBtn.getToggleState() ? TR("ON") : TR("OFF"));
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
    closeBtn.setTooltip(TR_ID("tooltip:ba64307b", "Close Quadra"));
    closeBtn.onClick = [this] {
      if (closeCallback)
        closeCallback();
    };
    addAndMakeVisible(closeBtn);

    panicBtn.setButtonText(TR_ID("button:901a62e8", "ALL OFF"));
    panicBtn.setTooltip(TR_ID("tooltip:074263a2", "Silence all held notes"));
    panicBtn.setColour(juce::TextButton::buttonColourId,
                       ThemeManager::get(Theme::Role::danger).darker(0.35f));
    panicBtn.onClick = [this] { proc.requestPanic(); };
    addAndMakeVisible(panicBtn);

    savePatchBtn.setButtonText(TR_ID("button:98da570d", "SAVE PATCH..."));
    savePatchBtn.setTooltip(TR_ID("tooltip:c8d285b0", "Save Parts A-D presets, level, pan, tuning, FX, and EQ as a categorized user patch"));
    savePatchBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF2B6E68));
    savePatchBtn.onClick = [this] { promptSavePatch(); };
    addAndMakeVisible(savePatchBtn);

    initSoundBtn.setButtonText(TR_ID("button:5b5b1574", "INIT SOUND"));
    initSoundBtn.setTooltip(TR_ID("tooltip:3972cf23", "Initialize all 4 parts, FX, EQ, splits, and velocity to a clean default patch"));
    initSoundBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF333C48));
    initSoundBtn.onClick = [this] { initializeWholeSound(); };
    addAndMakeVisible(initSoundBtn);

    banksBtn.setButtonText(TR_ID("button:a86ccad6", "DOWNLOAD SOUNDS..."));
    banksBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFFB35300));
    banksBtn.setTooltip(TR_ID("tooltip:9b762336", "Open Download Sounds to browse and download large SF2/SFZ libraries"));
    banksBtn.onClick = [this] {
      if (embeddedLibrary != nullptr)
        embeddedLibrary->setBrowseCloud(true);
      else if (onOpenCloudCatalog)
        onOpenCloudCatalog();
    };
    addAndMakeVisible(banksBtn);

    libraryBtn.setButtonText(TR_ID("button:20124afc", "IMPORT .SF2"));
    libraryBtn.setTooltip(TR_ID("tooltip:2f7a38b8", "Import a local SoundFont (.sf2)"));
    libraryBtn.onClick = [this] {
      if (embeddedLibrary != nullptr)
        embeddedLibrary->promptImport(libraryBtn.getScreenBounds());
    };
    addAndMakeVisible(libraryBtn);

    libPathBtn.setTooltip(TR_ID("tooltip:b8326a4d", "Click to change where Fanfare stores downloaded SoundFont libraries"));
    libPathBtn.setColour(juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
    libPathBtn.setColour(juce::TextButton::textColourOffId, ThemeManager::get(Theme::Role::textDim));
    libPathBtn.onClick = [this] { chooseLibraryRoot(); };
    addAndMakeVisible(libPathBtn);
    refreshLibPathButton();

    // Setup all 4 part bays (A, B, C, D — all visible simultaneously in 2x2 Edit Mode)
    for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p) {
      auto &ui = parts[(size_t)p];
      ui.targetBtn.setButtonText(TR_ID("button:0e19f30c", "PART ") + partLetter(p));
      ui.targetBtn.setTooltip(TR_ID("tooltip:6c96540f", "Click to target library loads into Part ") + partLetter(p));
      ui.targetBtn.onClick = [this, p] {
        activePart = p;
        refreshPartTargetButtons();
        repaint();
      };
      addAndMakeVisible(ui.targetBtn);

      ui.bankBox.setTooltip(TR_ID("tooltip:f67b0d62", "Select local SoundFont bank for Part ") + partLetter(p));
      ui.bankBox.setTextWhenNothingSelected(TR_ID("q:select_sf2", "Select SF2 bank..."));
      ui.bankBox.onChange = [this, p] { applySelectedBank(p); };
      addAndMakeVisible(ui.bankBox);

      ui.presetBox.setTooltip(TR_ID("tooltip:cc4b8767", "Select preset for Part ") + partLetter(p));
      ui.presetBox.setTextWhenNothingSelected(TR_ID("q:no_presets", "No presets"));
      ui.presetBox.onChange = [this, p] { applySelectedPreset(p); };
      addAndMakeVisible(ui.presetBox);

      ui.filterBox.setTextToShowWhenEmpty(TR("Filter..."), ThemeManager::get(Theme::Role::textDim));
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

      ui.loadBtn.setButtonText(TR_ID("button:c9acc083", ".SF2..."));
      ui.loadBtn.setTooltip(TR_ID("tooltip:44923741", "Pick any .sf2 or .sfz file from disk for Part ") + partLetter(p));
      ui.loadBtn.onClick = [this, p] {
        activePart = p;
        refreshPartTargetButtons();
        chooseBankFile(p);
      };
      addAndMakeVisible(ui.loadBtn);

      ui.initPartBtn.setButtonText(TR_ID("button:d4d38386", "INIT"));
      ui.initPartBtn.setTooltip("Initialize Part " + partLetter(p) +
                                " (clear sound, reset ADSR/filter/tuning/pan/key range/velocity)");
      ui.initPartBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF282F3A));
      ui.initPartBtn.onClick = [this, p] { initializePart(p); };
      addAndMakeVisible(ui.initPartBtn);

      ui.statusLbl.setJustificationType(juce::Justification::centredLeft);
      ui.statusLbl.setFont(BoutiqueLookAndFeel::monoFont(9.0f));
      addAndMakeVisible(ui.statusLbl);

      ui.velCurveBox.addItem(TR_ID("menu:a525062d", "CURVE: LIN"), 1);
      ui.velCurveBox.addItem(TR_ID("menu:11d564f4", "CURVE: SOFT"), 2);
      ui.velCurveBox.addItem(TR_ID("menu:e7be05cf", "CURVE: HARD"), 3);
      ui.velCurveBox.addItem(TR_ID("menu:6d690242", "CURVE: FIX"), 4);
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
      ctrl.setColour(juce::Slider::backgroundColourId, ThemeManager::get(Theme::Role::border));
      ctrl.setColour(juce::Slider::trackColourId, accent);
      ctrl.setColour(juce::Slider::rotarySliderFillColourId, accent);
      ctrl.setColour(juce::Slider::rotarySliderOutlineColourId, juce::Colour(0xFF28313D));
      ctrl.setColour(juce::Slider::thumbColourId, accent.brighter(0.25f));

      ctrl.setLookAndFeel(&soundCartLnf);
      ctrl.addMouseListener(this, false);
      ctrl.setTooltip(controlTooltipFor(i));
      ctrl.onValueChange = [this, i] {
        setControlParam(i, static_cast<float>(controls[(size_t)i].getValue()));
        updateControlLabel(i);
        if (i < kFxControlStart && (i % 8) < 4) {
          const int p = i / 8;
          if (!adsrPanelBounds.isEmpty())
            repaint(adsrPanelBounds);
          else if (!parts[(size_t)p].adsrBounds.isEmpty())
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
        sl.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        sl.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        sl.setRange(0.0, 1.0, 0.005);
        sl.setColour(juce::Slider::backgroundColourId, ThemeManager::get(Theme::Role::border));
        sl.setColour(juce::Slider::rotarySliderFillColourId, partAccent(activePart));
        sl.setColour(juce::Slider::rotarySliderOutlineColourId, juce::Colour(0xFF28313D));
        sl.setColour(juce::Slider::trackColourId, juce::Colour(0xFF4DB6AC));
        sl.setColour(juce::Slider::thumbColourId, juce::Colour(0xFF80CBC4));
        sl.setLookAndFeel(&soundCartLnf);
        sl.addMouseListener(this, false);
        sl.setTooltip(TR_ID("tooltip:f01abb44", "Right-click to MIDI Learn CC"));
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
    for (const auto &def : Fanfare::SoundFontProcessor::ccParamTable()) {
      const int cc = proc.getCCForParam(def.id);
      if (cc >= 0 && cc <= 127 && cc != def.defaultCC)
        allowCCForPatch(cc);
    }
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
        const auto sfState = Fanfare::QuadraUserPatchIO::buildProcessorState(up, sf2File);
        revokePatchAllowedCCs();
        for (const auto &[paramId, cc] : up.ccMap) {
          if (cc >= 0 && cc <= 127)
            allowCCForPatch(cc);
        }
        for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p)
          parts[(size_t)p].filterBox.setText({}, false);
        proc.resetCCAssignmentsToDefaults();
        juce::Component::SafePointer<SoundFontComponent> safeSf(this);
        proc.applyStateSeamless(sfState, [safeSf](bool) {
          if (safeSf == nullptr)
            return;
          safeSf->refreshMixerButtons();
          safeSf->syncControlsFromProc();
          safeSf->slotRef.refreshAutoNameIfSoleInstrument();
          for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p) {
            safeSf->refreshBankBox(p);
            safeSf->refreshPresetBox(p);
          }
          safeSf->repaint();
        });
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
        activeUserPatchThumbnailId = up.thumbnailId;
        activeUserPatchEdited = false;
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
    filtEnvAmtDial.setLookAndFeel(nullptr);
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

    if (dark && brushedMetalBg.isValid()) {
      g.saveState();
      juce::Path clip;
      clip.addRoundedRectangle(bounds, 10.0f);
      g.reduceClipRegion(clip);
      g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
      g.drawImage(brushedMetalBg, bounds, juce::RectanglePlacement::fillDestination);
      juce::ColourGradient vignette(juce::Colour(0x2E06080C), bounds.getX(), bounds.getY(),
                                    juce::Colour(0x7206080C), bounds.getX(), bounds.getBottom(), false);
      g.setGradientFill(vignette);
      g.fillRect(bounds);
      g.restoreState();
    } else {
      juce::ColourGradient sheen(
          ThemeManager::get(Theme::Role::panelAlt).withAlpha(0.98f), bounds.getX(),
          bounds.getY(), ThemeManager::get(Theme::Role::panel).withAlpha(0.98f),
          bounds.getX(), bounds.getBottom(), false);
      g.setFillType(sheen);
      g.fillRoundedRectangle(bounds, 10.0f);
    }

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
        g.drawText(TR_ID("drawtext:a327d395", "DECK ") + partLetter(p) + "  " + juce::String::charToString(0x00B7) + "  " + hdrSuffix,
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
      Fanfare::paintNowPlayingCard(g, nowPlayingBounds, buildNowPlayingModel());
      return;
    }

    // --- EDIT MODE: Always-visible 4-Part Mixer Strip + Dual Pair Editor + FX + EQ ---
    if (!collapsedLibRailBounds.isEmpty())
      Fanfare::paintCollapsedLibraryRail(g, collapsedLibRailBounds.toFloat());

    for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p) {
      const auto &cb = mixer[p].cardBounds;
      if (cb.isEmpty())
        continue;
      const auto col = partAccent(p);
      const bool on = proc.layer(p).active.load(std::memory_order_relaxed);
      const bool isTarget = (activePart == p);
      g.setColour(juce::Colour(0xFF0A0E14).withAlpha(on ? 0.88f : 0.62f));
      g.fillRoundedRectangle(cb.toFloat(), 6.0f);
      g.setColour(isTarget ? col.withAlpha(0.92f)
                           : (on ? col.withAlpha(0.32f)
                                 : juce::Colours::white.withAlpha(0.10f)));
      g.drawRoundedRectangle(cb.toFloat().reduced(0.5f), 6.0f, isTarget ? 1.5f : 1.0f);

      // Subtle sound/preset name right next to the Part ON/OFF pill
      if (!mixer[p].patchNameBounds.isEmpty()) {
        const auto pName = currentPresetDisplayForPart(p);
        const bool isEmpty = pName.isEmpty() || pName.startsWithIgnoreCase("EMPTY");
        g.setColour(isEmpty ? ThemeManager::get(Theme::Role::textDim).withAlpha(0.75f)
                            : juce::Colour(0xFFE2E8F0));
        g.setFont(BoutiqueLookAndFeel::condensedFont(10.5f, 0.02f));
        g.drawText(isEmpty ? TR("Empty - optional layer") : pName,
                   mixer[p].patchNameBounds, juce::Justification::centredLeft, true);
      }

      const auto &mb = mixer[p].meterBounds;
      if (!mb.isEmpty()) {
        auto mrf = mb.toFloat();
        g.setColour(juce::Colour(0xFF070A0E));
        g.fillRoundedRectangle(mrf, 2.0f);
        const float pk = mixer[p].smoothedMeterLevel;
        const float db = pk > 1e-4f ? juce::Decibels::gainToDecibels(pk) : -48.0f;
        const float norm = juce::jlimit(0.0f, 1.0f, (db + 48.0f) / 48.0f);
        if (norm > 0.01f) {
          const float fh = mrf.getHeight() * norm;
          auto fillRect = mrf.withTop(mrf.getBottom() - fh);
          juce::Colour meterCol = norm > 0.88f ? juce::Colour(0xFFFF4B4B)
                                 : (norm > 0.68f ? juce::Colour(0xFFFFB033)
                                                 : col.brighter(0.25f));
          if (!on)
            meterCol = meterCol.withAlpha(0.35f);
          g.setColour(meterCol);
          g.fillRoundedRectangle(fillRect, 2.0f);
        }
        g.setColour(juce::Colours::white.withAlpha(0.10f));
        g.drawRoundedRectangle(mrf, 2.0f, 0.7f);
      }
    }

    // Focused Single-Part Hero Editor + 3 recessed dark-glass sub-panels (ADSR | Sliders | Filter & Tune Dials)
    for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p) {
      const auto &bayRect = parts[(size_t)p].bayBounds;
      if (bayRect.isEmpty())
        continue;
      auto r = bayRect.toFloat();
      const juce::Colour accent = partAccent(p);
      const bool isTarget = (activePart == p);
      const bool partEnabled = proc.layer(p).active.load(std::memory_order_relaxed);
      g.setColour(juce::Colour(0xFF0B0F16).withAlpha(partEnabled ? 0.86f : 0.65f));
      g.fillRoundedRectangle(r, 8.0f);
      g.setColour(isTarget ? accent.withAlpha(0.85f)
                           : juce::Colours::white.withAlpha(0.10f));
      g.drawRoundedRectangle(r.reduced(0.5f), 8.0f, isTarget ? 1.5f : 1.0f);

      auto drawRecessedBox = [&](const juce::Rectangle<int> &box) {
        if (box.isEmpty())
          return;
        auto bf = box.toFloat();
        g.setColour(juce::Colour(0xCC06090F));
        g.fillRoundedRectangle(bf, 7.0f);
        g.setColour(juce::Colours::white.withAlpha(0.08f));
        g.drawRoundedRectangle(bf.reduced(0.5f), 7.0f, 1.0f);
      };
      drawRecessedBox(adsrPanelBounds);
      drawRecessedBox(slidersPanelBounds);
      drawRecessedBox(dialsPanelBounds);

      // Live ADSR numeric readout top-right of the ADSR recessed box (matches mockup)
      if (!adsrReadoutBounds.isEmpty()) {
        const int base = p * 8;
        const int aMs = juce::roundToInt(controlValue(base + 0) * 1000.0f);
        const int dMs = juce::roundToInt(controlValue(base + 1) * 1000.0f);
        const int sPct = juce::roundToInt(controlValue(base + 2) * 100.0f);
        const int rMs = juce::roundToInt(controlValue(base + 3) * 1000.0f);
        const juce::String summary = juce::String(aMs) + "ms / " + juce::String(dMs) + "ms / " +
                                     juce::String(sPct) + "% / " + juce::String(rMs) + "ms";
        g.setColour(juce::Colour(0xFF94A3B8));
        g.setFont(BoutiqueLookAndFeel::monoFont(8.8f));
        g.drawText(summary, adsrReadoutBounds, juce::Justification::centredRight, true);
      }

      if (!parts[(size_t)p].adsrBounds.isEmpty()) {
        const int base = p * 8;
        const juce::Colour envAccent = editingFilterEnv ? juce::Colour(0xFF22D3EE) : accent;
        Fanfare::paintAdsrCurve(g, parts[(size_t)p].adsrBounds.toFloat(),
                                controlValue(base + 0), controlValue(base + 1),
                                controlValue(base + 2), controlValue(base + 3),
                                partEnabled ? envAccent : envAccent.withAlpha(0.35f));
      }
    }

    // Shared FX & 3-Band EQ section frames
    for (const auto &sec : fxSectionBoxes) {
      if (sec.bounds.isEmpty())
        continue;
      auto r = sec.bounds.toFloat();
      g.setColour(juce::Colour(0xCC090D14));
      g.fillRoundedRectangle(r, 7.0f);
      g.setColour(juce::Colours::white.withAlpha(0.09f));
      g.drawRoundedRectangle(r.reduced(0.5f), 7.0f, 1.0f);
      g.setColour(sec.accent.withAlpha(0.92f));
      g.setFont(BoutiqueLookAndFeel::monoFont(9.0f, true));
      g.drawText(sec.title, r.withHeight(16.0f).reduced(8, 1),
                 juce::Justification::centredLeft, false);
    }

    if (!eqCurveBounds.isEmpty()) {
      auto eqr = eqCurveBounds.toFloat();
      // Live FFT RTA spectrum + subtle freq grid behind the draggable 3-Band EQ curve
      g.setColour(juce::Colour(0xFF070A0F));
      g.fillRoundedRectangle(eqr, 4.0f);
      {
        const float srHz = (float)proc.getSampleRateHz();
        const float minF = 30.0f, maxF = 18000.0f;
        const float logRange = std::log10(maxF / minF);
        auto freqToX = [&](float hz) {
          const float norm = juce::jlimit(0.0f, 1.0f, std::log10(juce::jmax(minF, hz) / minF) / logRange);
          return eqr.getX() + norm * eqr.getWidth();
        };
        g.setColour(juce::Colour(0xFF16202E));
        for (float f : {100.0f, 1000.0f, 10000.0f}) {
          const float gx = freqToX(f);
          g.drawVerticalLine((int)gx, eqr.getY() + 2.0f, eqr.getBottom() - 2.0f);
        }
        juce::Path rtaFill, rtaLine;
        const int numBins = Fanfare::SoundFontProcessor::kRtaFftSize / 2;
        bool started = false;
        for (int b = 1; b < numBins; ++b) {
          const float hz = (float)b * srHz / (float)Fanfare::SoundFontProcessor::kRtaFftSize;
          if (hz < minF || hz > maxF)
            continue;
          const float px = freqToX(hz);
          const float db = quadraRtaSmoothed[(size_t)b];
          const float normY = juce::jlimit(0.0f, 1.0f, (db + 72.0f) / 72.0f);
          const float py = eqr.getBottom() - 2.0f - normY * (eqr.getHeight() - 8.0f);
          if (!started) {
            rtaFill.startNewSubPath(px, eqr.getBottom() - 1.0f);
            rtaFill.lineTo(px, py);
            rtaLine.startNewSubPath(px, py);
            started = true;
          } else {
            rtaFill.lineTo(px, py);
            rtaLine.lineTo(px, py);
          }
        }
        if (started) {
          rtaFill.lineTo(eqr.getRight() - 1.0f, eqr.getBottom() - 1.0f);
          rtaFill.closeSubPath();
          juce::ColourGradient rtaGrad(juce::Colour(0x5238BDF8), eqr.getX(), eqr.getY(),
                                       juce::Colour(0x0638BDF8), eqr.getX(), eqr.getBottom(), false);
          g.setGradientFill(rtaGrad);
          g.fillPath(rtaFill);
          g.setColour(juce::Colour(0x9938BDF8));
          g.strokePath(rtaLine, juce::PathStrokeType(1.1f));
        }
        g.setColour(juce::Colour(0x8864748B));
        g.setFont(BoutiqueLookAndFeel::monoFont(8.5f));
        g.drawText("100", (int)freqToX(100.0f) - 10, (int)eqr.getBottom() - 12, 24, 11, juce::Justification::centred);
        g.drawText("1k",  (int)freqToX(1000.0f) - 10, (int)eqr.getBottom() - 12, 20, 11, juce::Justification::centred);
        g.drawText("10k", (int)freqToX(10000.0f) - 12, (int)eqr.getBottom() - 12, 24, 11, juce::Justification::centred);
      }
      Fanfare::paintEqResponseCurve(g, eqr,
                                    controlValue(kEqControlStart + 0), controlValue(kEqControlStart + 1),
                                    controlValue(kEqControlStart + 2), controlValue(kEqControlStart + 3),
                                    controlValue(kEqControlStart + 4), controlValue(kEqControlStart + 5),
                                    partAccent(activePart));
      // Compact RTA POST badge in top-right of EQ display
      auto pill = eqr.withHeight(14.0f).withWidth(48.0f).withPosition(eqr.getRight() - 52.0f, eqr.getY() + 3.0f);
      g.setColour(juce::Colour(0xCC090D13));
      g.fillRoundedRectangle(pill, 3.0f);
      g.setColour(juce::Colour(0xFF243247));
      g.drawRoundedRectangle(pill, 3.0f, 0.8f);
      g.setColour(juce::Colour(0xFF38BDF8));
      g.setFont(BoutiqueLookAndFeel::monoFont(7.8f, true));
      g.drawText("RTA POST", pill, juce::Justification::centred, false);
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
      envAmpBtn.setVisible(false);
      envFiltBtn.setVisible(false);
      filtEnvAmtDial.setVisible(false);
      filtEnvAmtLbl.setVisible(false);
      const int rackH = decksCollapsed
                            ? 44
                            : juce::jlimit(212, 286, (bounds.getHeight() * 42) / 100);
      rackChassisBounds = bounds.removeFromTop(rackH);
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
      popOutBtn.setBounds(header.removeFromRight(56).reduced(0, 3));
      header.removeFromRight(3);
      powerBtn.setBounds(header.removeFromRight(46).reduced(0, 3));
      panicBtn.setBounds(header.removeFromRight(56).reduced(0, 3));
      header.removeFromRight(4);
      savePatchBtn.setBounds(header.removeFromRight(compactHeader ? 82 : 94).reduced(0, 3));
      header.removeFromRight(4);
      initSoundBtn.setBounds(header.removeFromRight(compactHeader ? 70 : 78).reduced(0, 3));
      header.removeFromRight(4);
      editModeBtn.setBounds(header.removeFromRight(60).reduced(0, 3));
      header.removeFromRight(4);
      collapseDecksBtn.setVisible(true);
      collapseDecksBtn.setBounds(header.removeFromRight(26).reduced(0, 3));

      if (decksCollapsed) {
        for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p) {
          auto &pb = perfBays[(size_t)p];
          pb.bayBounds = {};
          pb.vuBounds = {};
          pb.scopeBounds = {};
          pb.presetBarBounds = {};
          pb.powerBtn.setVisible(false);
          pb.editBtn.setVisible(false);
          for (int k = 0; k < 4; ++k) {
            pb.knobs[(size_t)k].setVisible(false);
            pb.labels[(size_t)k].setVisible(false);
          }
        }
      } else {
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
          pb.powerBtn.setVisible(true);
          pb.editBtn.setVisible(true);
          for (int k = 0; k < 4; ++k) {
            pb.knobs[(size_t)k].setVisible(true);
            pb.labels[(size_t)k].setVisible(true);
          }

          auto inner = bay.reduced(7, 4);
          auto topBar = inner.removeFromTop(18);
          pb.editBtn.setBounds(topBar.removeFromRight(42).reduced(0, 1));
          topBar.removeFromRight(4);
          pb.powerBtn.setBounds(topBar.removeFromRight(44).reduced(0, 1));

          inner.removeFromTop(rackH < 250 ? 2 : 4);
          auto lcdRow = inner.removeFromTop(rackH < 250 ? 40 : 54);
          const int vuW = juce::jmin(92, (lcdRow.getWidth() * 38) / 100);
          pb.vuBounds = lcdRow.removeFromRight(vuW);
          lcdRow.removeFromRight(5);
          pb.scopeBounds = lcdRow;

          inner.removeFromTop(rackH < 250 ? 2 : 4);
          pb.presetBarBounds = inner.removeFromTop(rackH < 250 ? 19 : 21);

          inner.removeFromTop(rackH < 250 ? 3 : 5);
          const int ctrlW = inner.getWidth() / 4;
          for (int k = 0; k < 4; ++k) {
            auto cell = (k == 3) ? inner : inner.removeFromLeft(ctrlW);
            pb.labels[(size_t)k].setBounds(cell.removeFromBottom(14));
            if (k == 3) {
              pb.knobs[(size_t)k].setBounds(
                  cell.withSizeKeepingCentre(24, juce::jmax(38, cell.getHeight() - 2)));
            } else {
              const int ks = juce::jmin(60, juce::jmin(cell.getWidth() - 4, cell.getHeight() - 2));
              pb.knobs[(size_t)k].setBounds(cell.withSizeKeepingCentre(ks, ks));
            }
          }
        }
      }

      // When embedded library is active, skip the redundant middle Download/LIB bar
      // (Download Sounds is already a tab and LIB path is already in the footer).
      if (embeddedLibrary != nullptr) {
        banksBtn.setVisible(false);
        libraryBtn.setVisible(false);
        libPathBtn.setVisible(false);
        bounds.removeFromTop(6);
      } else {
        banksBtn.setVisible(true);
        libraryBtn.setVisible(true);
        libPathBtn.setVisible(true);
        bounds.removeFromTop(6);
        auto libBar = bounds.removeFromTop(24);
        banksBtn.setBounds(libBar.removeFromLeft(154));
        libBar.removeFromLeft(6);
        libraryBtn.setBounds(libBar.removeFromLeft(96));
        libPathBtn.setBounds(libBar.removeFromRight(220));
        bounds.removeFromTop(4);
      }

      const bool showNowPlaying =
          bounds.getHeight() >= 110 && bounds.getWidth() >= 980 &&
          (embeddedLibrary == nullptr || embeddedLibrary->isShowingLocalLibrary());
      if (showNowPlaying) {
        const int npW = juce::jlimit(250, 310, (bounds.getWidth() * 24) / 100);
        nowPlayingBounds = bounds.removeFromLeft(npW);
        bounds.removeFromLeft(8);
      } else {
        nowPlayingBounds = {};
      }
      if (embeddedLibrary != nullptr) {
        embeddedLibrary->setVisible(bounds.getHeight() >= 110);
        embeddedLibrary->setBounds(bounds);
        embeddedLibrary->onViewTabChanged = [this] {
          resized();
          repaint();
        };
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
    collapseDecksBtn.setVisible(false);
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
    popOutBtn.setBounds(header.removeFromRight(56).reduced(0, 2));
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
    isNarrowEditLayout = (bounds.getWidth() < Fanfare::QuadraUi::Layout::kNarrowEditWidth);
    if (!isNarrowEditLayout)
      libraryDrawerOpen = false;
    const bool libVisible = isNarrowEditLayout ? libraryDrawerOpen : librarySidebarOpen;
    sidebarToggleBtn.setButtonText(libVisible ? "<< LIB" : "LIB >>");

    if (libVisible && !isNarrowEditLayout) {
      collapsedLibRailBounds = {};
      drawerBackdrop.setVisible(false);
      const int sideW = juce::jlimit(Fanfare::QuadraUi::Layout::kDockedSidebarMinWidth,
                                     Fanfare::QuadraUi::Layout::kDockedSidebarMaxWidth,
                                     (bounds.getWidth() * Fanfare::QuadraUi::Layout::kDockedSidebarPercent) / 100);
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
      collapsedLibRailBounds = bounds.removeFromLeft(Fanfare::QuadraUi::Layout::kCollapsedRailWidth);
      bounds.removeFromLeft(Fanfare::QuadraUi::Layout::kCollapsedRailGap);

      if (libVisible && isNarrowEditLayout) {
        const int drawerW = juce::jlimit(Fanfare::QuadraUi::Layout::kDrawerMinWidth,
                                         Fanfare::QuadraUi::Layout::kDrawerMaxWidth,
                                         (fullBodyBounds.getWidth() * Fanfare::QuadraUi::Layout::kDrawerWidthPercent) / 100);
        drawerBackdrop.setDrawerWidth(drawerW);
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

    // Always-visible 4-Part Mixer Strip (A | B | C | D: Top = Power + Patch, Bottom = wide Vol Fader + Pan Mini-Dial)
    auto mixRow = bounds.removeFromTop(58);
    const int cardGap = 6;
    const int cardW = (mixRow.getWidth() - cardGap * 3) / 4;
    for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p) {
      auto card = (p == 3) ? mixRow : mixRow.removeFromLeft(cardW);
      if (p < 3)
        mixRow.removeFromLeft(cardGap);
      mixer[p].cardBounds = card;
      auto inner = card.reduced(6, 4);
      auto topR = inner.removeFromTop(20);
      mixer[p].powerBtn.setBounds(topR.removeFromLeft(50));
      topR.removeFromLeft(5);
      mixer[p].meterBounds = topR.removeFromLeft(5).reduced(0, 2);
      topR.removeFromLeft(6);
      mixer[p].levelLbl.setBounds(topR.removeFromRight(46));
      topR.removeFromRight(4);
      mixer[p].patchNameBounds = topR;

      inner.removeFromTop(3);
      auto panBlock = inner.removeFromRight(62);
      mixer[p].panLbl.setBounds(panBlock.removeFromRight(28));
      const int panSize = juce::jmin(28, panBlock.getHeight());
      mixer[p].panSlider.setBounds(panBlock.withSizeKeepingCentre(panSize, panSize));
      inner.removeFromRight(6);
      mixer[p].levelSlider.setBounds(inner.reduced(0, 3));
    }

    bounds.removeFromTop(5);

    // Focused Single-Part Studio Editor (balanced height: cap middle hero so envelope/sliders stay crisp & give FX/EQ generous room)
    const int availH = bounds.getHeight();
    const int fxH = juce::jlimit(156, 232, (availH * 36) / 100);
    const int maxBayH = juce::jmax(230, availH - fxH - 6);
    auto activeBayArea = bounds.removeFromTop(juce::jmin(340, maxBayH));

    for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p) {
      auto &ui = parts[(size_t)p];
      const bool isSelected = (p == activePart);

      ui.targetBtn.setVisible(isSelected);
      ui.initPartBtn.setVisible(isSelected);
      ui.loadBtn.setVisible(isSelected);
      ui.bankBox.setVisible(isSelected);
      ui.presetBox.setVisible(isSelected);
      ui.filterBox.setVisible(isSelected);
      ui.lowKeyBtn.setVisible(isSelected);
      ui.highKeyBtn.setVisible(isSelected);
      ui.velCurveBox.setVisible(isSelected);
      ui.velSenseLbl.setVisible(isSelected);
      ui.velSenseSlider.setVisible(isSelected);
      ui.statusLbl.setVisible(isSelected);
      for (int k = 0; k < 8; ++k) {
        controls[(size_t)(p * 8 + k)].setVisible(isSelected);
        controlLabels[(size_t)(p * 8 + k)].setVisible(isSelected);
      }

      if (!isSelected) {
        ui.bayBounds = {};
        ui.adsrBounds = {};
        continue;
      }

      ui.bayBounds = activeBayArea;
      auto inner = ui.bayBounds.reduced(14, 10);

      // Row 1: PART badge | Bank selector | .SF2 | INIT
      auto topRow = inner.removeFromTop(26);
      ui.targetBtn.setBounds(topRow.removeFromLeft(66));
      topRow.removeFromLeft(6);
      ui.initPartBtn.setBounds(topRow.removeFromRight(52));
      topRow.removeFromRight(6);
      ui.loadBtn.setBounds(topRow.removeFromRight(56));
      topRow.removeFromRight(6);
      ui.bankBox.setBounds(topRow);

      inner.removeFromTop(6);

      // Row 2: Preset selector | Filter | Key Range (L / H)
      auto midRow = inner.removeFromTop(24);
      ui.highKeyBtn.setBounds(midRow.removeFromRight(56));
      midRow.removeFromRight(4);
      ui.lowKeyBtn.setBounds(midRow.removeFromRight(56));
      midRow.removeFromRight(8);
      ui.filterBox.setBounds(midRow.removeFromRight(120));
      midRow.removeFromRight(8);
      ui.presetBox.setBounds(midRow);

      inner.removeFromTop(8);

      // Bottom utility bar: Status | Velocity Curve | Velocity Sensitivity
      auto botRow = inner.removeFromBottom(22);
      ui.velSenseSlider.setBounds(botRow.removeFromRight(92).reduced(0, 2));
      botRow.removeFromRight(4);
      ui.velSenseLbl.setBounds(botRow.removeFromRight(86));
      botRow.removeFromRight(8);
      ui.velCurveBox.setBounds(botRow.removeFromRight(110));
      botRow.removeFromRight(8);
      ui.statusLbl.setBounds(botRow);
      inner.removeFromBottom(8);

      // Main Studio Stage: 3 recessed dark-glass panels [ADSR + AMP/FILTER] | [4 ADSR Sliders] | [3 Filter + 2 Tune Dials]
      // Cap stage height at 205px so the envelope trapezoid and vertical sliders keep crisp hardware proportions
      auto stageArea = inner.withSizeKeepingCentre(inner.getWidth(), juce::jmin(inner.getHeight(), 205));
      const int panelGap = 10;
      const int adsrW = juce::jlimit(190, 310, (stageArea.getWidth() * 32) / 100);
      adsrPanelBounds = stageArea.removeFromLeft(adsrW);
      stageArea.removeFromLeft(panelGap);

      const int dialColW = juce::jlimit(220, 330, (stageArea.getWidth() * 54) / 100);
      dialsPanelBounds = stageArea.removeFromRight(dialColW);
      stageArea.removeFromRight(panelGap);
      slidersPanelBounds = stageArea;

      {
        auto adsrIn = adsrPanelBounds.reduced(10, 8);
        auto envTabRow = adsrIn.removeFromTop(20);
        envAmpBtn.setVisible(true);
        envFiltBtn.setVisible(true);
        envAmpBtn.setBounds(envTabRow.removeFromLeft(46));
        envTabRow.removeFromLeft(3);
        envFiltBtn.setBounds(envTabRow.removeFromLeft(56));
        envTabRow.removeFromLeft(6);
        adsrReadoutBounds = envTabRow;
        adsrIn.removeFromTop(8);
        ui.adsrBounds = adsrIn;
      }

      // ADSR (0..3) as crisp vertical sliders inside center recessed panel
      const juce::Colour envCol = editingFilterEnv ? juce::Colour(0xFF22D3EE) : partAccent(p);
      for (int k = 0; k < 4; ++k) {
        controls[(size_t)(p * 8 + k)].setSliderStyle(juce::Slider::LinearVertical);
        controls[(size_t)(p * 8 + k)].setColour(juce::Slider::trackColourId, envCol);
      }
      layoutControlsInArea(slidersPanelBounds.reduced(8, 10), p * 8, 4, true);

      // Right recessed panel: Top row (3 machined dials) CUTOFF | RESO | ENV AMT; Bottom row (2) COARSE | FINE
      for (int k = 4; k < 8; ++k) {
        controls[(size_t)(p * 8 + k)].setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        controls[(size_t)(p * 8 + k)].setColour(juce::Slider::rotarySliderFillColourId, partAccent(p));
      }
      filtEnvAmtDial.setColour(juce::Slider::rotarySliderFillColourId,
                               editingFilterEnv ? juce::Colour(0xFF22D3EE) : partAccent(p));
      auto dialArea = dialsPanelBounds.reduced(10, 8);
      const int dialRowH = (dialArea.getHeight() - 6) / 2;
      auto dialRow1 = dialArea.removeFromTop(dialRowH);
      dialArea.removeFromTop(6);
      auto dialRow2 = dialArea;

      const int cellW3 = dialRow1.getWidth() / 3;
      layoutControlsInArea(dialRow1.removeFromLeft(cellW3 * 2), p * 8 + 4, 2, false);
      auto envAmtCell = dialRow1;
      filtEnvAmtDial.setVisible(true);
      filtEnvAmtLbl.setVisible(true);
      {
        const int eSize = juce::jlimit(34, 52, juce::jmin(envAmtCell.getWidth() - 6, envAmtCell.getHeight() - 20));
        auto blk = envAmtCell.withSizeKeepingCentre(envAmtCell.getWidth(), juce::jmin(envAmtCell.getHeight(), eSize + 19));
        filtEnvAmtDial.setBounds(blk.removeFromTop(eSize).withSizeKeepingCentre(eSize, eSize));
        blk.removeFromTop(3);
        filtEnvAmtLbl.setBounds(blk.removeFromTop(15));
      }

      layoutControlsInArea(dialRow2, p * 8 + 6, 2, false);
    }

    bounds.removeFromTop(5);

    // Mod FX (Tremolo / Leslie 122) + Shared FX (6 faders) + Interactive 3-Band EQ (draggable curve + 6 knobs)
    auto fxRow = bounds.removeFromTop(fxH);
    const int modW = juce::jmin(246, (fxRow.getWidth() * 19) / 100);
    const int fxW = (fxRow.getWidth() * 30) / 100;
    fxSectionBoxes[0] = {fxRow.removeFromLeft(modW), TR("SHARED MOD (TREM / LESLIE)"), juce::Colour(0xFFE8C882)};
    fxRow.removeFromLeft(gap);
    fxSectionBoxes[1] = {fxRow.removeFromLeft(fxW),
                         TR("PART") + " " + partLetter(activePart) + " " + TR("FX (REV SHARED)"),
                         partAccent(activePart)};
    fxRow.removeFromLeft(gap);
    fxSectionBoxes[2] = {fxRow,
                         TR("PART") + " " + partLetter(activePart) + " " + TR("3-BAND EQ (DRAG POINTS)"),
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
      auto packDial = [](juce::Rectangle<int> col, juce::Slider &sl, juce::Label &lb, int maxSz) {
        const int sz = juce::jlimit(28, maxSz, juce::jmin(col.getWidth() - 4, col.getHeight() - 20));
        auto blk = col.withSizeKeepingCentre(col.getWidth(), juce::jmin(col.getHeight(), sz + 19));
        sl.setBounds(blk.removeFromTop(sz).withSizeKeepingCentre(sz, sz));
        blk.removeFromTop(3);
        lb.setBounds(blk.removeFromTop(15));
      };
      packDial(rCol, modRateSlider, modRateLbl, 48);
      packDial(dCol, modDepthSlider, modDepthLbl, 48);
      packDial(mCol, leslieMixSlider, leslieMixLbl, 48);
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
          fxCtxSliders[(size_t)s].setColour(juce::Slider::rotarySliderFillColourId, partAccent(activePart));
          const int ksz = juce::jlimit(30, 50, juce::jmin(col.getWidth() - 4, col.getHeight() - 20));
          auto blk = col.withSizeKeepingCentre(col.getWidth(), juce::jmin(col.getHeight(), ksz + 19));
          fxCtxSliders[(size_t)s].setBounds(blk.removeFromTop(ksz).withSizeKeepingCentre(ksz, ksz));
          blk.removeFromTop(3);
          fxCtxLabels[(size_t)s].setBounds(blk.removeFromTop(15));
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
      if (verticalFaders) {
        auto labelArea = cell.removeFromBottom(15);
        controlLabels[(size_t)idx].setBounds(labelArea);
        const int faderW = juce::jmin(24, juce::jmax(18, cell.getWidth() - 6));
        controls[(size_t)idx].setBounds(
            cell.withSizeKeepingCentre(faderW, juce::jmax(34, cell.getHeight() - 1)));
      } else {
        const int knobSize = juce::jlimit(30, 54, juce::jmin(cell.getWidth() - 6, cell.getHeight() - 20));
        auto blk = cell.withSizeKeepingCentre(cell.getWidth(), juce::jmin(cell.getHeight(), knobSize + 19));
        controls[(size_t)idx].setBounds(blk.removeFromTop(knobSize).withSizeKeepingCentre(knobSize, knobSize));
        blk.removeFromTop(3);
        controlLabels[(size_t)idx].setBounds(blk.removeFromTop(15));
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
    const auto acc = partAccent(activePart);
    for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p) {
      const bool sel = (activePart == p);
      parts[(size_t)p].targetBtn.setButtonText(TR("PART").toUpperCase() + " " + partLetter(p));
      parts[(size_t)p].targetBtn.setColour(
          juce::TextButton::buttonColourId,
          sel ? partAccent(p) : ThemeManager::get(Theme::Role::panel));
      parts[(size_t)p].targetBtn.setColour(
          juce::TextButton::textColourOffId,
          sel ? juce::Colour(0xFF0A0E14) : ThemeManager::get(Theme::Role::text));
    }
    fxSectionBoxes[1].title = TR("PART").toUpperCase() + " " + partLetter(activePart) + " " + TR("FX (REV SHARED)").toUpperCase();
    fxSectionBoxes[1].accent = acc;
    fxSectionBoxes[2].title = TR("PART").toUpperCase() + " " + partLetter(activePart) + " " + TR("3-BAND EQ (DRAG POINTS)").toUpperCase();
    fxSectionBoxes[2].accent = acc;
    for (int s = 0; s < 4; ++s)
      fxCtxSliders[(size_t)s].setColour(juce::Slider::rotarySliderFillColourId, acc);
    refreshContextFxUi();
    for (int i = kEqControlStart; i < kTotalControls; ++i) {
      controls[(size_t)i].setColour(juce::Slider::rotarySliderFillColourId, acc);
      controls[(size_t)i].setValue(controlValue(i), juce::dontSendNotification);
      updateControlLabel(i);
    }
    syncEnvTabUi();
    if (editMode)
      resized();
    repaint();
  }

  void setEditingFilterEnv(bool filt) {
    editingFilterEnv = filt;
    syncEnvTabUi();
    resized();
    repaint();
  }

  void syncEnvTabUi() {
    const auto acc = partAccent(activePart);
    envAmpBtn.setButtonText(TR("AMP").toUpperCase());
    envFiltBtn.setButtonText(TR("FILTER").toUpperCase());
    envAmpBtn.setColour(juce::TextButton::buttonColourId,
                        !editingFilterEnv ? acc : ThemeManager::get(Theme::Role::panel));
    envAmpBtn.setColour(juce::TextButton::textColourOffId,
                        !editingFilterEnv ? juce::Colour(0xFF0A0E14) : ThemeManager::get(Theme::Role::textDim));
    envFiltBtn.setColour(juce::TextButton::buttonColourId,
                         editingFilterEnv ? juce::Colour(0xFF22D3EE) : ThemeManager::get(Theme::Role::panel));
    envFiltBtn.setColour(juce::TextButton::textColourOffId,
                         editingFilterEnv ? juce::Colour(0xFF0A0E14) : ThemeManager::get(Theme::Role::textDim));
    const int base = activePart * 8;
    for (int k = 0; k < 4; ++k) {
      controls[(size_t)(base + k)].setValue(controlValue(base + k), juce::dontSendNotification);
      updateControlLabel(base + k);
    }
    filtEnvAmtDial.setValue(proc.layer(activePart).filtEnvAmt.load(std::memory_order_relaxed),
                            juce::dontSendNotification);
    updateFiltEnvAmtLabel();
  }

  void updateFiltEnvAmtLabel() {
    const int pct = juce::roundToInt(proc.layer(activePart).filtEnvAmt.load(std::memory_order_relaxed) * 100.0f);
    juce::String txt = TR("ENV AMT").toUpperCase();
    if (pct != 0)
      txt += " " + juce::String(pct > 0 ? "+" : "") + juce::String(pct) + "%";
    filtEnvAmtLbl.setText(txt, juce::dontSendNotification);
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
    if (editMode) {
      for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p) {
        refreshBankBox(p);
        refreshPresetBox(p);
      }
    }
    syncControlsFromProc();
    refreshMixerButtons();
    refreshPartTargetButtons();
    resized();
    repaint();
  }

  void applyModeVisibility() {
    editModeBtn.setButtonText(editMode ? TR_ID("q:to_perform", "To Perform Mode") : "EDIT");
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
      return TR_ID("q:empty_pick", "EMPTY - PICK A SOUND");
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
      txt = "FILTER " + juce::String(juce::roundToInt(v * 100.0f)) + "%";
    } else {
      const int st = juce::roundToInt(v);
      txt = "TUNE " + juce::String(st > 0 ? "+" : "") + juce::String(st);
    }
    perfBays[(size_t)p].labels[(size_t)k].setText(txt, juce::dontSendNotification);
  }

  void refreshMixerButtons() {
    for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p) {
      const bool on = proc.layer(p).active.load(std::memory_order_relaxed);
      const auto btnCol = on ? partAccent(p)
                             : ThemeManager::get(Theme::Role::bypassed);
      mixer[p].powerBtn.setToggleState(on, juce::dontSendNotification);
      mixer[p].powerBtn.setButtonText(partLetter(p) + (on ? ":ON" : ":OFF"));
      mixer[p].powerBtn.setColour(juce::TextButton::buttonColourId, btnCol);
      mixer[p].powerBtn.setColour(juce::TextButton::buttonOnColourId, btnCol);
      mixer[p].powerBtn.setColour(juce::TextButton::textColourOnId, juce::Colour(0xFF0A0E14));
      mixer[p].powerBtn.setColour(juce::TextButton::textColourOffId, ThemeManager::get(Theme::Role::textDim));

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
    mixer[p].levelLbl.setText(TR_ID("label:568ee289", "Vol:") + juce::String(pct) + "%", juce::dontSendNotification);
    const float pan = static_cast<float>(mixer[p].panSlider.getValue());
    const int panInt = juce::roundToInt(std::abs(pan) * 100.0f);
    juce::String panStr = "C";
    if (pan < -0.02f)
      panStr = "L" + juce::String(panInt);
    else if (pan > 0.02f)
      panStr = "R" + juce::String(panInt);
    mixer[p].panLbl.setText(TR_ID("label:0273459d", "Pan:") + panStr, juce::dontSendNotification);
  }

  void refreshModFxUi() {
    const int mode = juce::jlimit(0, 2, proc.modFxType.load(std::memory_order_relaxed));
    const bool fast = proc.leslieFast.load(std::memory_order_relaxed);
    modTypeBox.setSelectedId(mode + 1, juce::dontSendNotification);
    const bool isLeslie = (mode == Fanfare::SoundFontFxChain::ModLeslie);
    leslieSpeedBtn.setToggleState(fast && isLeslie, juce::dontSendNotification);
    leslieSpeedBtn.setEnabled(isLeslie);
    leslieSpeedBtn.setButtonText(fast ? TR("FAST") : TR("SLOW"));
    const auto speedColour = !isLeslie ? ThemeManager::get(Theme::Role::panel)
                                       : (fast ? Fanfare::QuadraUi::Colours::kLeslieFast
                                               : Fanfare::QuadraUi::Colours::kLeslieSlow);
    leslieSpeedBtn.setColour(juce::TextButton::buttonColourId, speedColour);
    leslieSpeedBtn.setColour(juce::TextButton::buttonOnColourId, speedColour);
    leslieSpeedBtn.setAlpha(isLeslie ? 1.0f : 0.45f);
    const bool active = (mode != Fanfare::SoundFontFxChain::ModOff);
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
      masterLbl.setText(TR_ID("label:5c502904", "VOL OFF"), juce::dontSendNotification);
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
      return TR(kPartLabels[i % 8]).toUpperCase();
    if (i >= kFxControlStart && i < kTotalControls)
      return TR(kFxLabels[i - kFxControlStart]).toUpperCase();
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
      return TR("Part") + " " + partLetter(i / 8) + " " + TR(kPartTips[i % 8]);
    if (i >= kFxControlStart && i < kTotalControls)
      return TR(kFxTips[i - kFxControlStart]);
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
      if (editMode && e.eventComponent != this) {
        for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p) {
          if (e.eventComponent == &mixer[p].levelSlider ||
              e.eventComponent == &mixer[p].panSlider ||
              e.eventComponent == &mixer[p].powerBtn) {
            if (activePart != p) {
              activePart = p;
              refreshPartTargetButtons();
              repaint();
            }
            break;
          }
        }
      }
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
          focusDrawerIfOpen();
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
        safe->refreshBankBox(p);
        safe->refreshPresetBox(p);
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
      menu.addItem(2, TR_ID("menu:1ceb911d", "Clear MIDI CC (CC ") + juce::String(currentCC) + ")");
    if (defaultCC >= 0 && defaultCC != currentCC)
      menu.addItem(3, TR_ID("menu:01b14d90", "Restore Default CC (CC ") + juce::String(defaultCC) + ")");
    if (targetSlider != nullptr) {
      menu.addSeparator();
      menu.addItem(4, TR_ID("menu:779aeab6", "Reset to Default"));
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

    if (proc.modFxType.load(std::memory_order_relaxed) == Fanfare::SoundFontFxChain::ModLeslie) {
      const bool fastNow = proc.leslieFast.load(std::memory_order_relaxed);
      const float mixNow = proc.leslieMix.load(std::memory_order_relaxed);
      if (fastNow != leslieSpeedBtn.getToggleState() ||
          std::abs(mixNow - static_cast<float>(leslieMixSlider.getValue())) > 0.005f) {
        leslieMixSlider.setValue(mixNow, juce::dontSendNotification);
        refreshModFxUi();
      }
    }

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
        parts[(size_t)p].statusLbl.setText(TR_ID("label:3531ef79", "LOADING ") + layer.loadTargetName() + "  " +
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
            enabledNow ? (p == 0 ? TR("Part A: pick a bank or user patch")
                                 : (TR("Part") + " " + partLetter(p) + ": " + TR("optional stack layer")))
                       : "BYPASSED",
            juce::dontSendNotification);
        parts[(size_t)p].statusLbl.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::textDim));
      }
    }

    savePatchBtn.setEnabled(proc.isLoaded() && !proc.isLoadInProgress());
    voicePillLbl.setText(juce::String(voices) + " " + TR(voices == 1 ? "VOICE" : "VOICES"),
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
      for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p) {
        const float rawPk = proc.layer(p).getPeakLevel();
        float &sm = mixer[p].smoothedMeterLevel;
        const float prevSm = sm;
        if (rawPk > sm)
          sm = rawPk;
        else
          sm *= 0.78f;
        if (sm < 0.0005f)
          sm = 0.0f;
        if ((sm > 0.0f || prevSm > 0.0f) && !mixer[p].meterBounds.isEmpty())
          repaint(mixer[p].meterBounds);
      }
      if (!eqCurveBounds.isEmpty()) {
        std::fill(quadraRtaBuf.begin(), quadraRtaBuf.end(), 0.0f);
        proc.copyRtaSamples(quadraRtaBuf.data());
        quadraRtaWindow.multiplyWithWindowingTable(quadraRtaBuf.data(),
                                                   Fanfare::SoundFontProcessor::kRtaFftSize);
        quadraRtaFft.performFrequencyOnlyForwardTransform(quadraRtaBuf.data());
        const float norm = 2.0f / (float)Fanfare::SoundFontProcessor::kRtaFftSize;
        const int numBins = Fanfare::SoundFontProcessor::kRtaFftSize / 2;
        bool anyLive = false;
        for (int b = 0; b < numBins; ++b) {
          const float mag = quadraRtaBuf[(size_t)b] * norm;
          const float db = juce::Decibels::gainToDecibels(mag, -80.0f);
          float &sm = quadraRtaSmoothed[(size_t)b];
          sm = (db > sm) ? (sm * 0.35f + db * 0.65f) : (sm * 0.84f + db * 0.16f);
          if (sm > -70.0f)
            anyLive = true;
        }
        if (anyLive || voices > 0)
          repaint(eqCurveBounds);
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
      if (editingFilterEnv && k < 4) {
        auto &layer = proc.layer(p);
        switch (k) {
        case 0: layer.filtAttack.store(v, std::memory_order_relaxed); break;
        case 1: layer.filtDecay.store(v, std::memory_order_relaxed); break;
        case 2: layer.filtSustain.store(v, std::memory_order_relaxed); break;
        case 3: layer.filtRelease.store(v, std::memory_order_relaxed); break;
        default: break;
        }
        return;
      }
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
      if (editingFilterEnv && k < 4) {
        const auto &layer = proc.layer(p);
        switch (k) {
        case 0: return layer.filtAttack.load();
        case 1: return layer.filtDecay.load();
        case 2: return layer.filtSustain.load();
        case 3: return layer.filtRelease.load();
        default: return 0.35f;
        }
      }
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
      controlLabels[(size_t)i].setText(TR_ID("label:be68acc8", "LEARN"), juce::dontSendNotification);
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
    ui.corePackFiles.clear();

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

    juce::File coreFile, orchFile;
    for (const auto &rec : records) {
      if (rec.id == "bank-fanfare-core-v1")
        coreFile = juce::File(rec.primaryFile);
      else if (rec.id == "bank-fanfare-orchestra-guitars-v1")
        orchFile = juce::File(rec.primaryFile);
    }
    const bool hasBothCorePacks = coreFile.existsAsFile() && orchFile.existsAsFile();
    const bool currentIsCorePack = currentFile.existsAsFile() &&
                                   (currentFile == coreFile || currentFile == orchFile);

    if (hasBothCorePacks) {
      ui.corePackFiles.push_back({coreFile, "Core"});
      ui.corePackFiles.push_back({orchFile, "Orch"});
      ui.bankFiles.push_back(juce::File()); // sentinel for "All Core Sounds (Grouped)"
      ui.bankBox.addItem("All Core Sounds (Grouped by Type)", 1);
    }

    std::set<juce::String> seenPaths;
    int selectedId = (hasBothCorePacks && (currentIsCorePack || ui.unifiedCoreMode)) ? 1 : 0;
    ui.unifiedCoreMode = (selectedId == 1);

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
      if (selectedId == 0 && currentFile.existsAsFile() && f == currentFile)
        selectedId = itemId;
    }

    if (currentFile.existsAsFile() &&
        seenPaths.count(currentFile.getFullPathName().toLowerCase()) == 0) {
      ui.bankFiles.push_back(currentFile);
      const int itemId = (int)ui.bankFiles.size();
      ui.bankBox.addItem(juce::URL::removeEscapeChars(currentFile.getFileNameWithoutExtension()) +
                             "  [External .SF2]", itemId);
      selectedId = itemId;
      ui.unifiedCoreMode = false;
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
    if (chosen == juce::File() && !ui.corePackFiles.empty()) {
      ui.unifiedCoreMode = true;
      refreshPresetBox(p);
      return;
    }
    ui.unifiedCoreMode = false;
    if (chosen.existsAsFile() && chosen != proc.layer(p).loadedFile())
      loadPatchIntoPart(p, chosen, 0, 0);
    else
      refreshPresetBox(p);
  }

  void refreshPresetBox(int p) {
    auto &ui = parts[(size_t)p];
    ui.presetBox.clear(juce::dontSendNotification);
    ui.unifiedPresets.clear();

    const auto &layer = proc.layer(p);
    const auto filter = ui.filterBox.getText().trim().toLowerCase();
    const int activeBank = (p == 0 ? proc.bank.load() : proc.layer(p).bank.load());
    const int activePreset = (p == 0 ? proc.preset.load() : proc.layer(p).preset.load());
    const auto currentFile = layer.loadedFile();

    // Unified Core Sounds mode: merge Core + Orchestra-Guitars and group by type!
    if (ui.unifiedCoreMode && !ui.corePackFiles.empty()) {
      std::map<int, std::vector<int>> byCategory;
      int matchCount = 0;
      for (const auto &src : ui.corePackFiles) {
        const auto scanned = Fanfare::SoundFontPresetCatalog::readPresetsCached(src.first, src.second);
        for (const auto &entry : scanned) {
          if (filter.isNotEmpty() && !entry.name.toLowerCase().contains(filter))
            continue;
          const int uIdx = (int)ui.unifiedPresets.size();
          ui.unifiedPresets.push_back(entry);
          byCategory[(int)entry.category].push_back(uIdx);
          ++matchCount;
        }
      }
      ui.filterBox.setEnabled(!ui.unifiedPresets.empty() || filter.isNotEmpty());

      int matchingId = 0;
      int firstId = 0;
      for (const auto &kv : byCategory) {
        ui.presetBox.addSectionHeading(
            Fanfare::SoundFontPresetCatalog::categoryTitle(
                static_cast<Fanfare::SoundFontPresetCatalog::Category>(kv.first)));
        for (int uIdx : kv.second) {
          const auto &e = ui.unifiedPresets[(size_t)uIdx];
          const int itemId = uIdx + 1;
          const auto label = e.name + "  [" + e.sourceTag + " " +
                             juce::String(e.bank) + ":" + juce::String(e.program) + "]";
          ui.presetBox.addItem(label, itemId);
          if (firstId == 0)
            firstId = itemId;
          if (e.sf2File == currentFile && e.bank == activeBank && e.program == activePreset)
            matchingId = itemId;
        }
      }

      if (matchCount == 0) {
        ui.presetBox.setTextWhenNothingSelected(filter.isNotEmpty() ? "No matches" : TR_ID("q:no_presets", "No presets"));
      } else if (matchingId > 0) {
        ui.presetBox.setTextWhenNothingSelected("Select sound");
        ui.presetBox.setSelectedId(matchingId, juce::dontSendNotification);
      } else if (filter.isEmpty() && firstId > 0) {
        ui.presetBox.setTextWhenNothingSelected("Select sound");
        ui.presetBox.setSelectedId(firstId, juce::dontSendNotification);
      } else {
        ui.presetBox.setTextWhenNothingSelected(juce::String(matchCount) + " matches");
      }
      return;
    }

    const int totalPresets = layer.presetCount();
    const int limit = juce::jmin(totalPresets, kMaxDisplayedPresets);
    ui.filterBox.setEnabled(totalPresets > 0);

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
      ui.presetBox.setTextWhenNothingSelected(TR_ID("q:no_presets", "No presets"));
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

    if (ui.unifiedCoreMode && idx < (int)ui.unifiedPresets.size()) {
      const auto chosen = ui.unifiedPresets[(size_t)idx];
      if (chosen.sf2File != proc.layer(p).loadedFile()) {
        loadPatchIntoPart(p, chosen.sf2File, chosen.bank, chosen.program);
        markUserPatchEdited();
        return;
      }
      auto &layer = proc.layer(p);
      if (p == 0) {
        proc.bank.store(chosen.bank, std::memory_order_relaxed);
        proc.preset.store(chosen.program, std::memory_order_relaxed);
        proc.attack.store(0.5f, std::memory_order_relaxed);
        proc.decay.store(0.5f, std::memory_order_relaxed);
        proc.sustainLvl.store(1.0f, std::memory_order_relaxed);
        proc.release.store(0.5f, std::memory_order_relaxed);
        proc.cutoff.store(0.5f, std::memory_order_relaxed);
        proc.resonance.store(0.5f, std::memory_order_relaxed);
      } else {
        layer.bank.store(chosen.bank, std::memory_order_relaxed);
        layer.preset.store(chosen.program, std::memory_order_relaxed);
        layer.resetMacrosToDefault(false);
      }
      markUserPatchEdited();
      clearStripAutoFx();
      syncControlsFromProc();
      return;
    }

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
    markUserPatchEdited();
    clearStripAutoFx();
    syncControlsFromProc();
  }

  void markUserPatchEdited() {
    if (activeUserPatchId.isNotEmpty() && !activeUserPatchEdited) {
      activeUserPatchEdited = true;
      repaint();
    }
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
    markUserPatchEdited();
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
    if (!loaded.existsAsFile()) {
      juce::AlertWindow::showMessageBoxAsync(
          juce::MessageBoxIconType::InfoIcon,
          "Save User Patch",
          "Load a sound into Deck A before saving a User Patch.");
      return;
    }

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
      alert->addButton("Save as New", 1, juce::KeyPress(juce::KeyPress::returnKey));
      alert->addButton("Overwrite \"" + activeUserPatchName + "\"", 2);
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

          auto up = Fanfare::QuadraUserPatchIO::captureFromProcessor(
              safe->proc,
              {loaded, loadedB, loadedC, loadedD},
              {friendlyBank, friendlyBankB, friendlyBankC, friendlyBankD});
          if (result == 2 && safe->activeUserPatchId.isNotEmpty()) {
            up.id = safe->activeUserPatchId;
            up.description = safe->activeUserPatchDescription;
            up.thumbnailId = safe->activeUserPatchThumbnailId;
          }
          up.name = patchName;
          up.categoryToken = Fanfare::soundCategoryToken(catEnum);
          Fanfare::UserSoundPatchStore::getInstance().savePatch(up);
          safe->activeUserPatchId = up.id;
          safe->activeUserPatchName = up.name;
          safe->activeUserPatchCategory = up.categoryToken;
          safe->activeUserPatchDescription = up.description;
          safe->activeUserPatchThumbnailId = up.thumbnailId;
          safe->activeUserPatchEdited = false;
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
    libPathBtn.setButtonText(TR_ID("button:16966111", "LIB: ") + root);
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
        "Quadra ships with two commercial-safe starter packs: Fanfare Core v1.0 (~922 MB, recommended) "
        "and Fanfare Orchestra & Guitars v1.0 (~1.05 GB, CC0) - about 2 GB combined.\n\n"
        "Do you have to download them? No. Should you? Totally - Chateau Grand, 6-layer Salamander C5, "
        "full stage keys/organs/GM banks, VSCO 2 CE orchestral ensembles, and 3-layer Strat guitars "
        "give you a gig-ready instrument out of the box, completely free for commercial use.\n\n"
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
              "Download Quadra 2-Pack Library (~2 GB Total)?",
              "Library folder set to:\n" + dir.getFullPathName() +
                  "\n\nWe strongly recommend grabbing BOTH companion packs together:\n"
                  "  1. Fanfare Core v1.0 (922 MB) - Chateau Grand, 6-layer Salamander C5, EPs, clavinets, organs, full GM & drums\n"
                  "  2. Fanfare Orchestra & Guitars v1.0 (1.05 GB, CC0) - 19 VSCO 2 CE orchestral sections, 6 orchestral ensembles & Amped Strat guitars\n\n"
                  "Together they unlock Quadra's full commercial-safe library (~2 GB total). Downloads run in the "
                  "background while you keep playing, and you can delete or re-download either pack anytime.",
              juce::MessageBoxIconType::NoIcon);
          dlAlert->addButton("Download Both Packs (~2 GB)", 1, juce::KeyPress(juce::KeyPress::returnKey));
          dlAlert->addButton("Browse Packs First", 0, juce::KeyPress(juce::KeyPress::escapeKey));

          dlAlert->enterModalState(
              true,
              juce::ModalCallbackFunction::create([safe, dlAlert](int dlRes) {
                std::unique_ptr<juce::AlertWindow> guard(dlAlert);
                if (safe == nullptr || dlRes != 1)
                  return;
                auto &catalog = Fanfare::SoundLibraryCatalog::getInstance();
                catalog.load();
                if (const auto *inst1 = catalog.findById("bank-fanfare-core-v1"))
                  Fanfare::SoundLibraryDownloadManager::getInstance().enqueue(*inst1);
                if (const auto *inst2 = catalog.findById("bank-fanfare-orchestra-guitars-v1"))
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
    revokePatchAllowedCCs();
    proc.resetCCAssignmentsToDefaults();
    activeUserPatchId.clear();
    activeUserPatchName.clear();
    activeUserPatchCategory.clear();
    activeUserPatchDescription.clear();
    activeUserPatchThumbnailId.clear();
    activeUserPatchEdited = false;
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
    const auto &kTabAccents = Fanfare::QuadraUi::Colours::kFxTabAccents;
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
    const auto &kTabAccents = Fanfare::QuadraUi::Colours::kFxSliderAccents;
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
      fxTypeBox.addItem(TR_ID("menu:77f2916d", "Tube Warm"), 2);
      fxTypeBox.addItem(TR_ID("menu:dcbcf910", "Twin Amp"), 3);
      fxTypeBox.addItem(TR_ID("menu:1ec1b241", "Overdrive"), 4);
      fxTypeBox.setSelectedId(juce::jlimit(0, 3, pfx.ampType.load()) + 1, juce::dontSendNotification);
      for (int s = 0; s < 4; ++s)
        fxCtxSliders[(size_t)s].setRange(0.0, 1.0, 0.005);
      fxCtxSliders[0].setValue(pfx.ampDrive.load(), juce::dontSendNotification);
      fxCtxSliders[1].setValue(pfx.ampTone.load(), juce::dontSendNotification);
      fxCtxSliders[2].setValue(pfx.ampMix.load(), juce::dontSendNotification);
      fxCtxSliders[3].setValue(pfx.ampLevel.load(), juce::dontSendNotification);
    } else if (activeFxTab == 1) {
      fxTypeBox.addItem(TR_ID("menu:77791ded", "Juno Chorus"), 1);
      fxTypeBox.addItem(TR_ID("menu:c7e8d6eb", "Vintage Phaser"), 2);
      fxTypeBox.addItem(TR_ID("menu:8dd08559", "Stereo Flanger"), 3);
      fxTypeBox.setSelectedId(juce::jlimit(0, 2, pfx.chorusType.load()) + 1, juce::dontSendNotification);
      for (int s = 0; s < 4; ++s)
        fxCtxSliders[(size_t)s].setRange(0.0, 1.0, 0.005);
      fxCtxSliders[0].setValue(pfx.chorusMix.load(), juce::dontSendNotification);
      fxCtxSliders[1].setValue(pfx.chorusRate.load(), juce::dontSendNotification);
      fxCtxSliders[2].setValue(pfx.chorusDepth.load(), juce::dontSendNotification);
      fxCtxSliders[3].setValue(pfx.chorusFeedback.load(), juce::dontSendNotification);
    } else if (activeFxTab == 2) {
      fxTypeBox.addItem(TR_ID("menu:3f8dd52b", "Ping-Pong"), 1);
      fxTypeBox.addItem(TR_ID("menu:8859bab7", "Stereo"), 2);
      fxTypeBox.addItem(TR_ID("menu:bee67588", "Tape Echo"), 3);
      fxTypeBox.addItem(TR_ID("menu:f87408ab", "Slapback"), 4);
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
      fxTypeBox.addItem(TR_ID("menu:5f9d86dd", "Hall"), 1);
      fxTypeBox.addItem(TR_ID("menu:9ad0263a", "Room"), 2);
      fxTypeBox.addItem(TR_ID("menu:b8a5e1bf", "Plate"), 3);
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
      fxCtxLabels[0].setText(TR_ID("label:1433af7f", "DRIVE"), juce::dontSendNotification);
      fxCtxLabels[1].setText(TR_ID("label:4001facf", "TONE"), juce::dontSendNotification);
      fxCtxLabels[2].setText("MIX", juce::dontSendNotification);
      fxCtxLabels[3].setText(TR_ID("label:3e9163d9", "LEVEL"), juce::dontSendNotification);
    } else if (activeFxTab == 1) {
      fxCtxLabels[0].setText("MIX", juce::dontSendNotification);
      fxCtxLabels[1].setText(TR_ID("label:4f02e545", "RATE"), juce::dontSendNotification);
      fxCtxLabels[2].setText(TR_ID("label:7e7b6d6d", "DEPTH"), juce::dontSendNotification);
      fxCtxLabels[3].setText(TR_ID("label:95ec5dd8", "FDBK"), juce::dontSendNotification);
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
      fxCtxLabels[1].setText(TR_ID("label:8a513534", "SIZE"), juce::dontSendNotification);
      fxCtxLabels[2].setText(TR_ID("label:9c5bf30d", "DAMP"), juce::dontSendNotification);
      fxCtxLabels[3].setText(TR_ID("label:0c1fca9e", "SEND"), juce::dontSendNotification);
    }
  }

  struct PartUi {
    juce::Rectangle<int> bayBounds, adsrBounds;
    juce::TextButton targetBtn, loadBtn, initPartBtn, lowKeyBtn, highKeyBtn;
    juce::ComboBox bankBox, presetBox, velCurveBox;
    juce::Slider velSenseSlider;
    std::vector<juce::File> bankFiles;
    std::vector<std::pair<juce::File, juce::String>> corePackFiles;
    std::vector<Fanfare::SoundFontPresetCatalog::Entry> unifiedPresets;
    bool unifiedCoreMode = false;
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
    popOutBtn.setButtonText(popped ? TR("DOCK") : TR("POPOUT"));
    if (resizer != nullptr)
      resizer->setVisible(!popped);
  }
  bool getIsPoppedOut() const noexcept { return isPoppedOut; }

private:
  void allowCCForPatch(int cc) {
    if (cc < 0 || cc > 127)
      return;
    if (!slotRef.isPassAllCCsDirect() && !slotRef.isCCAllowed(cc))
      patchAllowedCCs.insert(cc);
    slotRef.allowCC(cc);
  }

  void revokePatchAllowedCCs() {
    if (!slotRef.isPassAllCCsDirect()) {
      for (int cc : patchAllowedCCs)
        slotRef.blockCC(cc);
    }
    patchAllowedCCs.clear();
  }

  void focusDrawerIfOpen() {
    if (drawerBackdrop.isVisible())
      drawerBackdrop.grabKeyboardFocus();
  }

  Fanfare::NowPlayingModel buildNowPlayingModel() const {
    Fanfare::NowPlayingModel m;
    m.loaded = proc.isLoaded();
    int activeCount = 0;
    for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p) {
      if (proc.layer(p).active.load(std::memory_order_relaxed) && proc.layer(p).isLoaded()) {
        ++activeCount;
        m.deckSummaries.add("Deck " + partLetter(p) + ": " + currentPresetDisplayForPart(p));
      }
    }
    m.activePartCount = activeCount;

    const bool hasUserPatch = activeUserPatchName.isNotEmpty();
    const auto deckAName = currentPresetDisplayForPart(0);
    m.title = hasUserPatch ? (activeUserPatchEdited ? activeUserPatchName + " (edited)" : activeUserPatchName)
                           : (m.loaded ? deckAName : TR_ID("q:no_preset_loaded", "No Preset Loaded"));
    if (hasUserPatch && !activeUserPatchEdited)
      m.description = activeUserPatchDescription;

    if (hasUserPatch && !activeUserPatchEdited)
      m.photo = Fanfare::NowPlayingThumbs::forUserPatch(activeUserPatchThumbnailId, activeUserPatchName,
                                                        activeUserPatchCategory);
    else if (m.loaded)
      m.photo = Fanfare::NowPlayingThumbs::forPresetName(deckAName);
    m.packThumbnailId = Fanfare::packThumbnailIdFor(
        (hasUserPatch && !activeUserPatchEdited) ? activeUserPatchName : deckAName,
        proc.loadedFile().getFullPathName());
    m.fallbackIconId = activeUserPatchCategory.isNotEmpty() ? ("icon_" + activeUserPatchCategory)
                                                            : juce::String("icon_piano_keys");

    if (m.loaded) {
      const int modType = proc.modFxType.load(std::memory_order_relaxed);
      if (modType == Fanfare::SoundFontFxChain::ModTremolo)
        m.activeFx.add("Tremolo");
      else if (modType == Fanfare::SoundFontFxChain::ModLeslie)
        m.activeFx.add("Leslie 122");
      for (int p = 0; p < Fanfare::SoundFontProcessor::kNumParts; ++p) {
        if (!proc.layer(p).active.load(std::memory_order_relaxed) || !proc.layer(p).isLoaded())
          continue;
        auto pfx = const_cast<Fanfare::SoundFontProcessor &>(proc).partFx(p);
        if (pfx.ampType.load(std::memory_order_relaxed) > 0 && pfx.ampMix.load(std::memory_order_relaxed) > 0.01f)
          m.activeFx.addIfNotAlreadyThere("Amp Drive");
        if (pfx.chorusMix.load(std::memory_order_relaxed) > 0.01f) {
          const int ct = pfx.chorusType.load(std::memory_order_relaxed);
          m.activeFx.addIfNotAlreadyThere(ct == 1 ? "Phaser" : (ct == 2 ? "Flanger" : "Juno Chorus"));
        }
        if (pfx.delayMix.load(std::memory_order_relaxed) > 0.01f)
          m.activeFx.addIfNotAlreadyThere("Delay");
      }
      if (proc.reverbMix.load(std::memory_order_relaxed) > 0.01f) {
        const int rt = proc.reverbType.load(std::memory_order_relaxed);
        m.activeFx.add(rt == 1 ? "Room Reverb" : (rt == 2 ? "Plate Reverb" : "Hall Reverb"));
      }
    }
    return m;
  }

  juce::Rectangle<int> rackChassisBounds, realisticBadgeBounds, masterLedBounds, masterScopeBounds, nowPlayingBounds;
  juce::Rectangle<int> collapsedLibRailBounds;
  juce::Rectangle<int> adsrPanelBounds, adsrReadoutBounds, slidersPanelBounds, dialsPanelBounds;
  Fanfare::QuadraLibraryDrawerBackdrop drawerBackdrop;
  std::array<float, Fanfare::SoundFontProcessor::kNumParts> reelAngles{0.0f, 0.8f, 1.6f, 2.4f};
  std::array<float, Fanfare::SoundFontProcessor::kNumParts> reelVel{0.0f, 0.0f, 0.0f, 0.0f};
  bool perfNeedsSettleRepaint = true;
  juce::TextButton editModeBtn, collapseDecksBtn, sidebarToggleBtn, popOutBtn;
  juce::TextButton envAmpBtn, envFiltBtn;
  juce::Slider filtEnvAmtDial;
  juce::Label filtEnvAmtLbl;
  juce::Image brushedMetalBg;
  bool decksCollapsed = false;
  bool editingFilterEnv = false;
  juce::dsp::FFT quadraRtaFft{Fanfare::SoundFontProcessor::kRtaFftOrder};
  juce::dsp::WindowingFunction<float> quadraRtaWindow{
      (size_t)Fanfare::SoundFontProcessor::kRtaFftSize,
      juce::dsp::WindowingFunction<float>::hann};
  std::array<float, Fanfare::SoundFontProcessor::kRtaFftSize * 2> quadraRtaBuf{};
  std::array<float, Fanfare::SoundFontProcessor::kRtaFftSize / 2> quadraRtaSmoothed{};
  bool librarySidebarOpen = true;
  bool libraryDrawerOpen = false;
  bool isNarrowEditLayout = false;
  bool isPoppedOut = false;

  struct PartMixerUi {
    juce::Rectangle<int> cardBounds, meterBounds, patchNameBounds;
    float smoothedMeterLevel = 0.0f;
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
  juce::String activeUserPatchThumbnailId;
  bool activeUserPatchEdited = false;
  std::set<int> patchAllowedCCs;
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
