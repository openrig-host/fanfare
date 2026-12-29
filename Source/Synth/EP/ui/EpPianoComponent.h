#pragma once

#include <JuceHeader.h>
#include "../../../I18n.h"
#include <array>
#include <cctype>
#include <cmath>
#include <functional>
#include <map>
#include <set>

#include "../../../RackSlot.h"
#include "../../../ThemeManager.h"
#include "../../../BoutiqueLookAndFeel.h"
#include "../EpPianoProcessor.h"
#include "HotelBarRoomAssets.h"
#include "../../SynthMidiLearn.h"

// ============================================================================
// EpPianoComponent — "HotelBar" Room 200A / Room 73 studio electric piano UI.
// Matches the Studio C / Doo-B hardware aesthetic:
//   - Slim espresso toolbar with brass HOTELBAR pill, presets & stereo LED meter
//   - Full-bleed raster Studio Lounge hero banner (swaps Room 200A <-> Room 73)
//   - Brushed-brass hardware control deck framed in walnut cheeks + brass screws:
//       * Engraved "The Lounge at Room 200A / 73" brass plate
//       * 6 left + 6 right fluted black-and-gold vintage knobs
//       * Center tortoiseshell/mahogany diamond escutcheon with hanging brass
//         "200A" / "73" motel key, clickable WURLI REED / RHODES TINE jewel
//         selectors, and DRIVE / CHORUS knobs
//       * Live-pulsing faceted ruby-red TREM pilot lamp
//   - Full-width 3D ivory/ebony clickable keyboard with crimson felt strip
// ============================================================================

class EpPianoComponent : public juce::Component, private juce::Timer {
public:
  EpPianoComponent(RackSlot &slot, std::function<void()> onClose, int chainIdx = 0)
      : slotRef(slot), chainIndex(juce::jlimit(0, 2, chainIdx)),
        proc(slot.getEpPiano(chainIndex)), closeCallback(std::move(onClose)),
        modeDiamond(proc),
        keyboard(proc),
        learnHelper(
            *this, slotRef, "HotelBar",
            [this](const juce::String &id) { return proc.getCCForParam(id); },
            [this](const juce::String &id, int cc) { proc.setCCForParam(id, cc); },
            [this](const juce::String &msg) {
              const bool active = learnHelper.isLearnMode() ||
                                  (Fanfare::MidiLearnBus::getInstance().isArmed() &&
                                   learnHelper.getArmedParamId().isNotEmpty());
              learnBtn.setToggleState(active, juce::dontSendNotification);
              learnBtn.setButtonText(active ? TR("MOVE CC...") : TR("LEARN"));
              if (msg.isNotEmpty())
                learnBtn.setTooltip(msg);
            }) {
    setWantsKeyboardFocus(true);

    // ---- Header controls ----
    powerBtn.setButtonText(proc.enabled.load() ? TR("ON") : TR("OFF"));
    powerBtn.setToggleState(proc.enabled.load(), juce::dontSendNotification);
    powerBtn.setTooltip(TR_ID("tooltip:8c39dda9", "Enable or bypass HotelBar on this rack slot"));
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

    prevBtn.setButtonText("<");
    prevBtn.setTooltip(TR_ID("tooltip:4db66099", "Previous preset"));
    prevBtn.onClick = [this] { stepPreset(-1); };
    addAndMakeVisible(prevBtn);

    nextBtn.setButtonText(">");
    nextBtn.setTooltip(TR_ID("tooltip:d6e3ea42", "Next preset"));
    nextBtn.onClick = [this] { stepPreset(1); };
    addAndMakeVisible(nextBtn);

    refreshPresetBox();
    presetBox.onChange = [this] {
      const int idx = presetBox.getSelectedId() - 1;
      if (idx >= 0)
        proc.loadPresetAtIndex(idx);
      syncControlsFromProc();
    };
    addAndMakeVisible(presetBox);

    saveBtn.setButtonText(TR("SAVE"));
    saveBtn.setTooltip(TR_ID("tooltip:e4500cd2", "Save current settings as a user preset"));
    saveBtn.onClick = [this] { promptSavePreset(); };
    addAndMakeVisible(saveBtn);

    panicBtn.setButtonText(TR_ID("button:901a62e8", "ALL OFF"));
    panicBtn.setTooltip(TR_ID("tooltip:f6c8fabd", "Silence all held HotelBar notes"));
    panicBtn.setColour(juce::TextButton::buttonColourId,
                       ThemeManager::get(Theme::Role::danger).darker(0.35f));
    panicBtn.onClick = [this] { proc.requestPanic(); };
    addAndMakeVisible(panicBtn);

    learnBtn.setButtonText(TR("LEARN"));
    learnBtn.setClickingTogglesState(true);
    learnBtn.setTooltip(TR_ID("tooltip:fd7eb43a", "MIDI Learn: click LEARN then click any knob (or right-click any knob)"));
    Fanfare::setButtonRole(learnBtn, Fanfare::ButtonRole::Standard);
    learnBtn.onClick = [this] {
      learnHelper.setLearnMode(learnBtn.getToggleState());
    };
    addAndMakeVisible(learnBtn);

    opacityBtn.setButtonText("100%");
    opacityBtn.setTooltip(TR("Cycle window opacity (100% / 82% / 65%)"));
    opacityBtn.onClick = [this] {
      opacityStep = (opacityStep + 1) % 3;
      static constexpr float kAlphas[3] = {1.0f, 0.82f, 0.65f};
      static constexpr const char *kLabels[3] = {"100%", "82%", "65%"};
      setAlpha(kAlphas[opacityStep]);
      opacityBtn.setButtonText(kLabels[opacityStep]);
    };
    addAndMakeVisible(opacityBtn);

    minBtn.setButtonText("_");
    minBtn.setTooltip(TR_ID("tooltip:e93be52c", "Minimize / restore HotelBar editor"));
    minBtn.onClick = [this] {
      minimized = !minimized;
      minBtn.setButtonText(minimized ? "+" : "_");
      if (auto *p = getParentComponent())
        updateForHostBounds(p->getLocalBounds());
      else
        resized();
      repaint();
    };
    addAndMakeVisible(minBtn);

    popOutBtn.setButtonText(TR("POPOUT"));
    popOutBtn.setTooltip(TR_ID("tooltip:d8ed7970", "Pop HotelBar EP out to a separate window (for a second screen) or dock back"));
    popOutBtn.onClick = [this] {
      if (onTogglePopOut)
        onTogglePopOut();
    };
    addAndMakeVisible(popOutBtn);

    closeBtn.setButtonText("X");
    closeBtn.setTooltip(TR_ID("tooltip:6ab1e128", "Close HotelBar editor"));
    closeBtn.onClick = [this] {
      if (closeCallback)
        closeCallback();
    };
    addAndMakeVisible(closeBtn);

    // ---- Center Tortoiseshell Diamond Mode Switch (WURLI REED <-> RHODES TINE) ----
    modeDiamond.onSelectMode = [this](int newMode) {
      if (proc.getMode() != newMode) {
        proc.setMode(newMode);
        proc.requestPanic();
        repaint();
      }
    };
    addAndMakeVisible(modeDiamond);

    // ---- 14 Hardware Knobs ----
    struct KnobDef {
      const char *id;
      const char *label;
      const char *tip;
      float value;
      bool onDarkDiamond;
      std::function<void(float)> set;
    };
    const std::array<KnobDef, 14> defs = {{
        {"volume",    "VOLUME",     "Master output level",                                proc.getVolume(),      false, [this](float v) { proc.setVolume(v); }},
        {"tone",      "TONE",       "Pickup coil & preamp brightness",                    proc.getTone(),        false, [this](float v) { proc.setTone(v); }},
        {"bark",      "BARK",       "Reed/tine pickup excursion and velocity bite",       proc.getBark(),        false, [this](float v) { proc.setBark(v); }},
        {"drive",     "DRIVE",      "Tube / 200A transistor preamp overdrive",            proc.getAmpDrive(),    true,  [this](float v) { proc.setAmpDrive(v); }},
        {"decay",     "DECAY",      "Sustain length of reeds or tines",                   proc.getDecay(),       false, [this](float v) { proc.setDecay(v); }},
        {"velCurve",  "VEL CURVE",  "Keyboard velocity response curve",                   proc.getVelCurve(),    false, [this](float v) { proc.setVelCurve(v); }},
        {"width",     "WIDTH",      "Stereo key-pan spread and room width",               proc.getStereoWidth(), false, [this](float v) { proc.setStereoWidth(v); }},
        {"tremRate",  "TREM RATE",  "Optical tremolo / vibrato speed (0.5 - 9 Hz)",       proc.getTremRate(),    false, [this](float v) { proc.setTremRate(v); }},
        {"tremDepth", "TREM DEPTH", "Optical tremolo / vibrato depth (scaled by Mod CC1)",proc.getTremDepth(),   false, [this](float v) { proc.setTremDepth(v); }},
        {"phaser",    "PHASER",     "6-stage vintage 70s analog stereo phaser",           proc.getPhaserMix(),   false, [this](float v) { proc.setPhaserMix(v); }},
        {"chorus",    "CHORUS",     "Analog BBD stereo chorus depth",                     proc.getChorusMix(),   true,  [this](float v) { proc.setChorusMix(v); }},
        {"leslie",    "LESLIE",     "Rotary speaker (Off / Slow Chorale / Fast)",         proc.getLeslieAmt(),   false, [this](float v) { proc.setLeslieAmt(v); }},
        {"delay",     "DELAY",      "Warm tape stereo ping-pong delay",                   proc.getDelayMix(),    false, [this](float v) { proc.setDelayMix(v); }},
        {"room",      "ROOM",       "Studio lounge room ambience",                        proc.getRoomMix(),     false, [this](float v) { proc.setRoomMix(v); }},
    }};

    for (int i = 0; i < 14; ++i) {
      auto &sl = knobs[(size_t)i];
      sl.setLookAndFeel(&knobLnf);
      sl.setSliderStyle(juce::Slider::RotaryVerticalDrag);
      sl.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
      sl.setRange(0.0, 1.0, 0.001);
      sl.setDoubleClickReturnValue(true, 0.5);
      sl.setValue(defs[(size_t)i].value, juce::dontSendNotification);
      sl.setTooltip(TR(defs[(size_t)i].tip));
      sl.setPopupDisplayEnabled(true, false, this);
      sl.onValueChange = [this, i, set = defs[(size_t)i].set] {
        set((float)knobs[(size_t)i].getValue());
      };
      addAndMakeVisible(sl);
      learnHelper.bind(sl, defs[(size_t)i].id, defs[(size_t)i].label);

      auto &lbl = knobLabels[(size_t)i];
      lbl.setText(TR(defs[(size_t)i].label), juce::dontSendNotification);
      lbl.setJustificationType(juce::Justification::centred);
      lbl.setFont(BoutiqueLookAndFeel::monoFont(10.0f, true));
      lbl.setColour(juce::Label::textColourId,
                    defs[(size_t)i].onDarkDiamond
                        ? juce::Colour(0xFFF3DFAF)
                        : juce::Colour(0xFF1F160A));
      lbl.setInterceptsMouseClicks(false, false);
      addAndMakeVisible(lbl);
    }
    learnHelper.bind(modeDiamond, "mode", "Mode (Room 73 / 200A)");

    addAndMakeVisible(keyboard);

    // Ensure DRIVE (3) and CHORUS (10) sit cleanly above the diamond background
    knobs[3].toFront(false);
    knobLabels[3].toFront(false);
    knobs[10].toFront(false);
    knobLabels[10].toFront(false);

    startTimerHz(24);
  }

  ~EpPianoComponent() override {
    stopTimer();
    for (auto &sl : knobs)
      sl.setLookAndFeel(nullptr);
  }

  void updateForHostBounds(juce::Rectangle<int> host) {
    lastHostBounds = host;
    if (minimized) {
      const int w = juce::jmin(980, juce::jmax(540, host.getWidth() - 24));
      const int h = 44;
      setBounds(host.getCentreX() - w / 2, host.getBottom() - h - 24, w, h);
      return;
    }
    const int w = juce::jmin(1020, juce::jmax(760, host.getWidth() - 20));
    const int h = juce::jmin(580, juce::jmax(440, host.getHeight() - 20));
    if (overlayDragger.userMoved) {
      setBounds(getX(), getY(), w, h);
      Fanfare::OverlayDragger::clampToParent(*this);
    } else {
      setBounds(host.withSizeKeepingCentre(w, h));
    }
  }

  void mouseDown(const juce::MouseEvent &e) override { overlayDragger.beginDrag(*this, e, 42); }
  void mouseDrag(const juce::MouseEvent &e) override { overlayDragger.continueDrag(*this, e); }
  void mouseUp(const juce::MouseEvent &) override { overlayDragger.endDrag(); }

  void paint(juce::Graphics &g) override {
    const bool isWurli = (proc.getMode() == EpPianoProcessor::Wurli);
    auto b = getLocalBounds().toFloat();

    // Outer espresso hardware chassis
    g.setColour(juce::Colour(0xFF14100D));
    g.fillRoundedRectangle(b, 8.0f);

    // 1. Slim Espresso Header Bar
    auto headerBar = b.withHeight(42.0f);
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xFF211B16), 0.0f, 0.0f,
                                           juce::Colour(0xFF130F0C), 0.0f, 42.0f, false));
    g.fillRoundedRectangle(headerBar, 8.0f);
    g.setColour(juce::Colour(0xFF3E3022));
    g.drawLine(0.0f, 41.5f, b.getWidth(), 41.5f, 1.0f);

    // Brushed-brass HOTELBAR pill badge in top-left
    auto pill = juce::Rectangle<float>(10.0f, 7.0f, 128.0f, 28.0f);
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xFFD5B16A), pill.getX(), pill.getY(),
                                           juce::Colour(0xFF947238), pill.getX(), pill.getBottom(), false));
    g.fillRoundedRectangle(pill, 14.0f);
    g.setColour(juce::Colour(0xFF533C18));
    g.drawRoundedRectangle(pill, 14.0f, 1.1f);
    // Tiny brass rivets on pill ends
    g.setColour(juce::Colour(0xFF3D2A10));
    g.fillEllipse(pill.getX() + 7.0f, pill.getCentreY() - 2.0f, 4.0f, 4.0f);
    g.fillEllipse(pill.getRight() - 11.0f, pill.getCentreY() - 2.0f, 4.0f, 4.0f);
    g.setColour(juce::Colour(0xFF1E1408));
    g.setFont(BoutiqueLookAndFeel::condensedFont(16.0f, 0.09f));
    g.drawText("HOTELBAR", pill.reduced(14.0f, 0.0f), juce::Justification::centred);

    // Segmented stereo LED level meter in top-right (left of opacity/min/popout/close)
    if (!ledMeterRect.isEmpty()) {
      auto m = ledMeterRect.toFloat();
      g.setColour(juce::Colour(0xFF0A0908));
      g.fillRoundedRectangle(m, 3.0f);
      g.setColour(juce::Colour(0xFF3A3025));
      g.drawRoundedRectangle(m, 3.0f, 0.9f);

      const float pl = juce::jlimit(0.0f, 1.0f, proc.getOutputPeakL() * 1.15f);
      const float pr = juce::jlimit(0.0f, 1.0f, proc.getOutputPeakR() * 1.15f);
      constexpr int kSegs = 16;
      const float innerX = m.getX() + 4.0f;
      const float innerW = m.getWidth() - 8.0f;
      const float segW = (innerW - (float)(kSegs - 1) * 1.5f) / (float)kSegs;
      const float rowH = (m.getHeight() - 7.0f) * 0.5f;
      for (int row = 0; row < 2; ++row) {
        const float level = (row == 0 ? pl : pr);
        const float ry = m.getY() + 2.5f + (float)row * (rowH + 2.0f);
        for (int s = 0; s < kSegs; ++s) {
          const float frac = ((float)s + 0.5f) / (float)kSegs;
          const bool lit = level >= frac * 0.95f;
          juce::Colour c = frac < 0.65f ? juce::Colour(0xFF4CD964)
                         : (frac < 0.85f ? juce::Colour(0xFFFFB830)
                                         : juce::Colour(0xFFE84030));
          g.setColour(lit ? c : c.withAlpha(0.14f));
          g.fillRoundedRectangle(innerX + (float)s * (segW + 1.5f), ry, segW, rowH, 1.0f);
        }
      }
    }

    if (minimized) {
      g.setColour(juce::Colour(0xFF4A3A26));
      g.drawRoundedRectangle(b.reduced(0.5f), 8.0f, 1.2f);
      return;
    }

    // 2. Studio Lounge Hero Banner (swaps Room 200A <-> Room 73!)
    if (!bannerRect.isEmpty()) {
      auto br = bannerRect.toFloat();
      const auto img = HotelBarAssets::getRoomBanner(isWurli);
      if (img.isValid()) {
        g.saveState();
        g.reduceClipRegion(bannerRect);
        g.setOpacity(1.0f);
        g.drawImage(img, br, juce::RectanglePlacement::fillDestination);
        // Subtle recessed shadow at top & bottom of studio banner
        g.setGradientFill(juce::ColourGradient(juce::Colour(0x70000000), 0.0f, br.getY(),
                                               juce::Colour(0x00000000), 0.0f, br.getY() + 18.0f, false));
        g.fillRect(br.withHeight(18.0f));
        g.setGradientFill(juce::ColourGradient(juce::Colour(0x00000000), 0.0f, br.getBottom() - 22.0f,
                                               juce::Colour(0x90000000), 0.0f, br.getBottom(), false));
        g.fillRect(br.withTop(br.getBottom() - 22.0f));
        g.restoreState();
      }
    }

    // 3. Walnut Console Frame + Brushed-Brass Control Deck
    if (!consoleRect.isEmpty()) {
      auto cr = consoleRect.toFloat();
      // Walnut wood cabinet top rail & side cheeks
      g.setGradientFill(juce::ColourGradient(juce::Colour(0xFF4A2E1B), cr.getX(), cr.getY(),
                                             juce::Colour(0xFF28170C), cr.getX(), cr.getBottom(), false));
      g.fillRect(cr);
      // Beveled walnut top lip highlight
      g.setColour(juce::Colour(0xFF7B5233).withAlpha(0.75f));
      g.drawLine(cr.getX(), cr.getY() + 1.0f, cr.getRight(), cr.getY() + 1.0f, 2.0f);
      g.setColour(juce::Colour(0xAA000000));
      g.drawLine(cr.getX(), cr.getY() + 7.5f, cr.getRight(), cr.getY() + 7.5f, 1.5f);

      // Brushed-brass hardware faceplate inset inside walnut cheeks
      auto pr = brassPlateRect.toFloat();
      g.setGradientFill(juce::ColourGradient(juce::Colour(0xFFC5A35F), pr.getX(), pr.getY(),
                                             juce::Colour(0xFF9C7B3E), pr.getX(), pr.getBottom(), false));
      g.fillRoundedRectangle(pr, 3.0f);

      // Subtle warm center spotlight sheen across brass plate
      g.setGradientFill(juce::ColourGradient(juce::Colour(0x28FFF0C2), pr.getCentreX(), pr.getY(),
                                             juce::Colour(0x00FFF0C2), pr.getX(), pr.getBottom(), true));
      g.fillRoundedRectangle(pr, 3.0f);

      // Fine horizontal brushed-metal grain
      g.setColour(juce::Colour(0x12000000));
      for (float yy = pr.getY() + 2.0f; yy < pr.getBottom(); yy += 3.0f)
        g.drawHorizontalLine((int)yy, pr.getX() + 2.0f, pr.getRight() - 2.0f);

      // Recessed inner bevel & shadow
      g.setColour(juce::Colour(0xFF3A2812));
      g.drawRoundedRectangle(pr, 3.0f, 1.4f);
      g.setColour(juce::Colour(0x45FFF3D0));
      g.drawLine(pr.getX() + 2.0f, pr.getY() + 1.5f, pr.getRight() - 2.0f, pr.getY() + 1.5f, 1.0f);

      // 4 realistic slotted brass corner screws
      const float sxL = pr.getX() + 11.0f;
      const float sxR = pr.getRight() - 11.0f;
      const float syT = pr.getY() + 11.0f;
      const float syB = pr.getBottom() - 11.0f;
      drawBrassScrew(g, sxL, syT, 4.6f, 0.45f);
      drawBrassScrew(g, sxR, syT, 4.6f, -0.35f);
      drawBrassScrew(g, sxL, syB, 4.6f, -0.50f);
      drawBrassScrew(g, sxR, syB, 4.6f, 0.30f);

      // Left engraved brass lounge plaque ("The Lounge at Room 200A / 73")
      if (!plaqueRect.isEmpty()) {
        auto plq = plaqueRect.toFloat();
        g.setColour(juce::Colour(0x50000000));
        g.fillRoundedRectangle(plq.translated(1.5f, 2.0f), 3.0f);
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xFFDDC07A), plq.getX(), plq.getY(),
                                               juce::Colour(0xFFB3914D), plq.getX(), plq.getBottom(), false));
        g.fillRoundedRectangle(plq, 3.0f);
        g.setColour(juce::Colour(0xFF4C3718));
        g.drawRoundedRectangle(plq, 3.0f, 1.1f);
        g.drawRoundedRectangle(plq.reduced(3.0f), 2.0f, 0.7f);
        // Corner pins
        for (auto pt : {juce::Point<float>(plq.getX() + 5.5f, plq.getY() + 5.5f),
                        juce::Point<float>(plq.getRight() - 5.5f, plq.getY() + 5.5f),
                        juce::Point<float>(plq.getX() + 5.5f, plq.getBottom() - 5.5f),
                        juce::Point<float>(plq.getRight() - 5.5f, plq.getBottom() - 5.5f)}) {
          g.setColour(juce::Colour(0xFF422E12));
          g.fillEllipse(pt.x - 1.6f, pt.y - 1.6f, 3.2f, 3.2f);
        }
        auto pTxt = plq.reduced(6.0f, 8.0f);
        g.setColour(juce::Colour(0xFF2B1C0B));
        g.setFont(BoutiqueLookAndFeel::monoFont(9.0f, true));
        g.drawText("THE", pTxt.removeFromTop(12.0f), juce::Justification::centred);
        g.setFont(BoutiqueLookAndFeel::condensedFont(19.0f, 0.04f));
        g.drawText("LOUNGE", pTxt.removeFromTop(21.0f), juce::Justification::centred);
        g.setColour(juce::Colour(0xFF4C3414));
        g.drawHorizontalLine((int)pTxt.getY() + 2, pTxt.getX() + 10.0f, pTxt.getRight() - 10.0f);
        pTxt.removeFromTop(6.0f);
        g.setFont(BoutiqueLookAndFeel::monoFont(8.5f, true));
        g.drawText(isWurli ? "AT ROOM 200A" : "AT ROOM 73",
                   pTxt.removeFromTop(14.0f), juce::Justification::centred);
        g.setFont(BoutiqueLookAndFeel::monoFont(7.5f, false));
        g.drawText("EST. 1974", pTxt, juce::Justification::centred);
      }

      // Far-right glowing faceted ruby-red TREM pilot lamp
      if (!tremLampRect.isEmpty()) {
        const auto lampC = tremLampRect.getCentre().toFloat();
        const float tremGlow = juce::jlimit(0.0f, 1.0f, proc.getTremIndicator());
        const bool on = proc.enabled.load(std::memory_order_relaxed);
        const float lit = on ? (0.34f + 0.66f * tremGlow) : 0.14f;

        // Warm outer bloom halo
        if (on) {
          const float haloR = 26.0f + 10.0f * tremGlow;
          g.setGradientFill(juce::ColourGradient(
              juce::Colour(0xFFFF3620).withAlpha(0.45f * lit), lampC.x, lampC.y,
              juce::Colour(0x00FF3620), lampC.x + haloR, lampC.y, true));
          g.fillEllipse(lampC.x - haloR, lampC.y - haloR, haloR * 2.0f, haloR * 2.0f);
        }

        // Drop shadow + knurled dark-brass bezel
        const float bezelR = 14.5f;
        g.setColour(juce::Colour(0x70000000));
        g.fillEllipse(lampC.x - bezelR + 1.5f, lampC.y - bezelR + 2.5f, bezelR * 2.0f, bezelR * 2.0f);
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xFFCCB072), lampC.x, lampC.y - bezelR,
                                               juce::Colour(0xFF5A431E), lampC.x, lampC.y + bezelR, false));
        g.fillEllipse(lampC.x - bezelR, lampC.y - bezelR, bezelR * 2.0f, bezelR * 2.0f);
        g.setColour(juce::Colour(0xFF2B1E0D));
        g.drawEllipse(lampC.x - bezelR, lampC.y - bezelR, bezelR * 2.0f, bezelR * 2.0f, 1.2f);

        // Faceted ruby jewel dome
        const float jewelR = 10.8f;
        g.setGradientFill(juce::ColourGradient(
            juce::Colour(0xFFFF9068).withMultipliedBrightness(0.45f + 0.55f * lit),
            lampC.x - 2.5f, lampC.y - 2.5f,
            juce::Colour(0xFF8C0D08).withMultipliedBrightness(0.35f + 0.65f * lit),
            lampC.x + jewelR, lampC.y + jewelR, true));
        g.fillEllipse(lampC.x - jewelR, lampC.y - jewelR, jewelR * 2.0f, jewelR * 2.0f);

        // Subtle diamond facet lines + specular glint
        g.setColour(juce::Colour(0x38FFFFFF).withMultipliedAlpha(lit));
        g.drawEllipse(lampC.x - jewelR * 0.55f, lampC.y - jewelR * 0.55f,
                      jewelR * 1.1f, jewelR * 1.1f, 0.9f);
        g.setColour(juce::Colours::white.withAlpha(0.68f * lit));
        g.fillEllipse(lampC.x - 4.2f, lampC.y - 4.8f, 4.4f, 3.2f);

        // Label below lamp
        g.setColour(juce::Colour(0xFF1F160A));
        g.setFont(BoutiqueLookAndFeel::monoFont(10.0f, true));
        g.drawText(isWurli ? "TREM" : "VIBE",
                   juce::Rectangle<float>(lampC.x - 24.0f, lampC.y + bezelR + 5.0f, 48.0f, 14.0f),
                   juce::Justification::centred);
      }
    }

    // Outer hairline border
    g.setColour(juce::Colour(0xFF4D3B26));
    g.drawRoundedRectangle(b.reduced(0.5f), 8.0f, 1.2f);
  }

  void resized() override {
    auto full = getLocalBounds();

    // 1. Slim top toolbar (42 px)
    auto header = full.removeFromTop(42).reduced(8, 6);
    header.removeFromLeft(136); // space for painted brass HOTELBAR pill
    powerBtn.setBounds(header.removeFromLeft(44).reduced(1));
    header.removeFromLeft(4);
    prevBtn.setBounds(header.removeFromLeft(22).reduced(1));
    nextBtn.setBounds(header.removeFromLeft(22).reduced(1));
    header.removeFromLeft(4);
    presetBox.setBounds(header.removeFromLeft(175).reduced(0, 1));
    header.removeFromLeft(4);
    saveBtn.setBounds(header.removeFromLeft(46).reduced(1));
    header.removeFromLeft(4);
    panicBtn.setBounds(header.removeFromLeft(56).reduced(1));
    header.removeFromLeft(4);
    learnBtn.setBounds(header.removeFromLeft(64).reduced(1));

    closeBtn.setBounds(header.removeFromRight(26).reduced(1));
    popOutBtn.setBounds(header.removeFromRight(56).reduced(1));
    minBtn.setBounds(header.removeFromRight(26).reduced(1));
    opacityBtn.setBounds(header.removeFromRight(42).reduced(1));
    header.removeFromRight(8);
    if (header.getWidth() >= 76)
      ledMeterRect = header.removeFromRight(juce::jmin(118, header.getWidth())).reduced(0, 3);
    else
      ledMeterRect = {};

    const bool showBody = !minimized;
    modeDiamond.setVisible(showBody);
    keyboard.setVisible(showBody);
    for (int i = 0; i < 14; ++i) {
      knobs[(size_t)i].setVisible(showBody);
      knobLabels[(size_t)i].setVisible(showBody);
    }
    if (!showBody)
      return;

    // 2. Bottom 3D Piano Keyboard (~17% of remaining height, clamped 78..104 px)
    const int kbdH = juce::jlimit(76, 102, (int)(full.getHeight() * 0.18f));
    auto kbdArea = full.removeFromBottom(kbdH);
    keyboard.setBounds(kbdArea);

    // 3. Middle Walnut + Brushed-Brass Control Deck (~42% of remaining height, clamped 172..216 px)
    const int deckH = juce::jlimit(172, 212, (int)(full.getHeight() * 0.46f));
    consoleRect = full.removeFromBottom(deckH);

    // 4. Top Studio Lounge Banner (everything between header and console deck)
    bannerRect = full;

    // Layout inside the brushed-brass control plate
    brassPlateRect = consoleRect.reduced(16, 10);
    auto inner = brassPlateRect.reduced(16, 10);

    // Far-left engraved brass plaque
    const int plaqueW = juce::jlimit(78, 104, (int)(inner.getWidth() * 0.105f));
    plaqueRect = inner.removeFromLeft(plaqueW).withSizeKeepingCentre(plaqueW - 4, 86);
    inner.removeFromLeft(8);

    // Far-right ruby TREM pilot lamp column
    const int lampW = juce::jlimit(56, 76, (int)(inner.getWidth() * 0.075f));
    tremLampRect = inner.removeFromRight(lampW).withSizeKeepingCentre(44, 44).translated(0, -4);
    inner.removeFromRight(6);

    // Center tortoiseshell diamond escutcheon
    const int diamondW = juce::jlimit(215, 270, (int)(inner.getWidth() * 0.30f));
    const int sideW = (inner.getWidth() - diamondW) / 2;
    auto leftCluster = inner.removeFromLeft(sideW);
    auto centerSlot = inner.removeFromLeft(diamondW);
    auto rightCluster = inner;

    modeDiamond.setBounds(centerSlot.expanded(4, 6));

    // Place 6 left knobs: top = VOLUME(0), TONE(1), BARK(2); bottom = TREM RATE(7), TREM DEPTH(8), PHASER(9)
    auto placeCluster = [&](juce::Rectangle<int> area, const std::array<int, 6> &ids) {
      const int cw = area.getWidth() / 3;
      const int ch = area.getHeight() / 2;
      const int kSize = juce::jlimit(44, 58, juce::jmin(cw - 8, ch - 18));
      for (int idx = 0; idx < 6; ++idx) {
        const int col = idx % 3;
        const int row = idx / 3;
        auto cell = juce::Rectangle<int>(area.getX() + col * cw, area.getY() + row * ch, cw, ch);
        auto lblArea = cell.removeFromBottom(15);
        knobs[(size_t)ids[(size_t)idx]].setBounds(cell.withSizeKeepingCentre(kSize, kSize));
        knobLabels[(size_t)ids[(size_t)idx]].setBounds(lblArea);
      }
    };
    placeCluster(leftCluster,  {0, 1, 2, 7, 8, 9});
    placeCluster(rightCluster, {4, 5, 6, 11, 12, 13});

    // Place DRIVE (3) top-center and CHORUS (10) bottom-center inside the diamond!
    // Mirror the labels inward into the wide belly of the diamond so CHORUS never
    // spills across the narrow bottom bezel point.
    const int dKnobSize = juce::jlimit(42, 54, centerSlot.getHeight() / 2 - 22);
    auto topHalf = centerSlot.withHeight(centerSlot.getHeight() / 2).reduced(0, 6);
    auto botHalf = centerSlot.withTop(centerSlot.getCentreY()).reduced(0, 6);

    auto drvLbl = topHalf.removeFromBottom(14);
    knobs[3].setBounds(topHalf.withSizeKeepingCentre(dKnobSize, dKnobSize));
    knobLabels[3].setBounds(drvLbl);

    auto choLbl = botHalf.removeFromTop(14);
    knobs[10].setBounds(botHalf.withSizeKeepingCentre(dKnobSize, dKnobSize));
    knobLabels[10].setBounds(choLbl);
  }

private:
  static void drawBrassScrew(juce::Graphics &g, float cx, float cy, float r, float slotAngle) {
    g.setColour(juce::Colour(0x66000000));
    g.fillEllipse(cx - r + 0.8f, cy - r + 1.2f, r * 2.0f, r * 2.0f);
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xFFE0C27C), cx - r * 0.5f, cy - r * 0.6f,
                                           juce::Colour(0xFF6B4F24), cx + r * 0.6f, cy + r * 0.7f, false));
    g.fillEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f);
    g.setColour(juce::Colour(0xFF2D1E0C));
    g.drawEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f, 0.8f);
    const float dx = std::cos(slotAngle) * r * 0.78f;
    const float dy = std::sin(slotAngle) * r * 0.78f;
    g.drawLine(cx - dx, cy - dy, cx + dx, cy + dy, 1.3f);
  }

  // ---- Chunky Fluted Black-and-Gold Vintage Hardware Knob ----
  struct HotelBarKnobLnf : public juce::LookAndFeel_V4 {
    void drawRotarySlider(juce::Graphics &g, int x, int y, int w, int h,
                          float sliderPos, float startAngle, float endAngle,
                          juce::Slider &) override {
      const float r = juce::jmin((float)w, (float)h) * 0.42f;
      const float cx = (float)x + (float)w * 0.5f;
      const float cy = (float)y + (float)h * 0.5f;
      const float angle = startAngle + sliderPos * (endAngle - startAngle);

      // Subtle radial dial ticks around perimeter
      const int numTicks = 11;
      for (int i = 0; i < numTicks; ++i) {
        const float t = (float)i / (float)(numTicks - 1);
        const float a = startAngle + t * (endAngle - startAngle);
        const float r1 = r + 2.2f;
        const float r2 = r + ((i == 0 || i == 5 || i == 10) ? 5.2f : 3.8f);
        g.setColour(t <= sliderPos + 0.02f ? juce::Colour(0xFF3E290F) : juce::Colour(0x602E2010));
        g.drawLine(cx + std::sin(a) * r1, cy - std::cos(a) * r1,
                   cx + std::sin(a) * r2, cy - std::cos(a) * r2,
                   (i == 0 || i == 5 || i == 10) ? 1.3f : 0.9f);
      }

      // Drop shadow
      g.setColour(juce::Colour(0x78000000));
      g.fillEllipse(cx - r + 1.5f, cy - r + 3.0f, r * 2.0f, r * 2.0f);

      // Dark knurled/fluted Bakelite outer skirt
      g.setGradientFill(juce::ColourGradient(juce::Colour(0xFF2B2621), cx, cy - r,
                                             juce::Colour(0xFF0E0C0A), cx, cy + r, false));
      g.fillEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f);
      // Subtle fluted ridges around outer rim
      g.setColour(juce::Colour(0x28FFDDA0));
      for (int k = 0; k < 18; ++k) {
        const float a = (float)k * (juce::MathConstants<float>::twoPi / 18.0f);
        g.drawLine(cx + std::sin(a) * (r * 0.78f), cy - std::cos(a) * (r * 0.78f),
                   cx + std::sin(a) * (r * 0.97f), cy - std::cos(a) * (r * 0.97f), 1.0f);
      }
      g.setColour(juce::Colour(0xFF4A3D2C));
      g.drawEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f, 1.0f);

      // Brushed champagne-gold metallic top cap
      const float capR = r * 0.66f;
      g.setGradientFill(juce::ColourGradient(juce::Colour(0xFFECD59B), cx - capR * 0.35f, cy - capR * 0.65f,
                                             juce::Colour(0xFF8B6E3A), cx + capR * 0.45f, cy + capR * 0.75f, false));
      g.fillEllipse(cx - capR, cy - capR, capR * 2.0f, capR * 2.0f);
      g.setColour(juce::Colour(0x55FFF5D6));
      g.drawEllipse(cx - capR, cy - capR, capR * 2.0f, capR * 2.0f, 0.9f);

      // Crisp dark pointer line
      const float px1 = cx + std::sin(angle) * (capR * 0.18f);
      const float py1 = cy - std::cos(angle) * (capR * 0.18f);
      const float px2 = cx + std::sin(angle) * (capR * 0.94f);
      const float py2 = cy - std::cos(angle) * (capR * 0.94f);
      g.setColour(juce::Colour(0xFF1A1208));
      g.drawLine(px1, py1, px2, py2, 2.3f);
    }
  };

  // ---- Center Tortoiseshell / Mahogany Diamond Escutcheon + Hanging Motel Key ----
  class ModeDiamondEscutcheon : public juce::Component, public juce::SettableTooltipClient {
  public:
    explicit ModeDiamondEscutcheon(EpPianoProcessor &p) : proc(p) {
      setMouseCursor(juce::MouseCursor::PointingHandCursor);
      setTooltip(TR_ID("tooltip:681d9dcd", "Click WURLI REED (Room 200A) or RHODES TINE (Room 73) to switch pianos"));
    }
    std::function<void(int)> onSelectMode;

    void paint(juce::Graphics &g) override {
      const bool isWurli = (proc.getMode() == EpPianoProcessor::Wurli);
      auto b = getLocalBounds().toFloat().reduced(16.0f, 6.0f);
      const float cx = b.getCentreX();
      const float cy = b.getCentreY();

      // Beveled elongated diamond path with slightly rounded vertices
      juce::Path diamond;
      diamond.startNewSubPath(b.getX(), cy);
      diamond.lineTo(cx, b.getY());
      diamond.lineTo(b.getRight(), cy);
      diamond.lineTo(cx, b.getBottom());
      diamond.closeSubPath();
      diamond = diamond.createPathWithRoundedCorners(12.0f);

      // Drop shadow onto brass plate
      g.setColour(juce::Colour(0x78000000));
      g.fillPath(diamond, juce::AffineTransform::translation(2.0f, 3.5f));

      // Outer brushed-brass beveled trim
      g.setGradientFill(juce::ColourGradient(juce::Colour(0xFFE7C87E), b.getX(), b.getY(),
                                             juce::Colour(0xFF7D5C25), b.getRight(), b.getBottom(), false));
      g.fillPath(diamond);

      // Inner glossy mahogany / tortoiseshell body
      auto innerRect = b.reduced(5.5f, 4.5f);
      juce::Path inner;
      inner.startNewSubPath(innerRect.getX(), cy);
      inner.lineTo(cx, innerRect.getY());
      inner.lineTo(innerRect.getRight(), cy);
      inner.lineTo(cx, innerRect.getBottom());
      inner.closeSubPath();
      inner = inner.createPathWithRoundedCorners(9.0f);

      g.setGradientFill(juce::ColourGradient(juce::Colour(0xFF5D2114), cx - 20.0f, innerRect.getY(),
                                             juce::Colour(0xFF280B06), cx + 30.0f, innerRect.getBottom(), false));
      g.fillPath(inner);
      // Warm tortoiseshell highlight blotch
      g.setGradientFill(juce::ColourGradient(juce::Colour(0x36C85A28), cx - 35.0f, cy - 12.0f,
                                             juce::Colour(0x00C85A28), cx + 30.0f, cy + 35.0f, true));
      g.fillPath(inner);
      g.setColour(juce::Colour(0xFF220904));
      g.strokePath(inner, juce::PathStrokeType(1.3f));

      // ---- Left: WURLI REED selector + jewel ----
      const float jewelR = 6.0f;
      const float leftJewelX = innerRect.getX() + 18.0f;
      const float rightJewelX = innerRect.getRight() - 18.0f;
      drawModeJewel(g, leftJewelX, cy, jewelR, isWurli);
      drawModeJewel(g, rightJewelX, cy, jewelR, !isWurli);

      g.setFont(BoutiqueLookAndFeel::condensedFont(12.5f, 0.05f));
      g.setColour(isWurli ? juce::Colour(0xFFFFEAB8) : juce::Colour(0xFFAD8F68));
      g.drawFittedText("WURLI\nREED",
                       juce::Rectangle<int>((int)(leftJewelX + 9.0f), (int)(cy - 18.0f), 48, 36),
                       juce::Justification::centred, 2);

      g.setColour(!isWurli ? juce::Colour(0xFFFFEAB8) : juce::Colour(0xFFAD8F68));
      g.drawFittedText("RHODES\nTINE",
                       juce::Rectangle<int>((int)(rightJewelX - 58.0f), (int)(cy - 18.0f), 50, 36),
                       juce::Justification::centred, 2);

      // ---- Hanging vintage brass motel key on left ring ("200A" / "73") ----
      const float ringX = b.getX() - 1.0f;
      const float ringY = cy - 4.0f;
      // Brass split ring
      g.setColour(juce::Colour(0x66000000));
      g.drawEllipse(ringX - 9.0f + 1.0f, ringY - 9.0f + 1.5f, 18.0f, 18.0f, 2.4f);
      g.setColour(juce::Colour(0xFFE0C078));
      g.drawEllipse(ringX - 9.0f, ringY - 9.0f, 18.0f, 18.0f, 2.2f);

      // Key bow (oval head) + blade hanging slightly angled
      g.saveState();
      g.addTransform(juce::AffineTransform::rotation(0.14f, ringX, ringY + 8.0f));
      const float bowX = ringX - 10.5f;
      const float bowY = ringY + 7.0f;
      // Key shadow
      g.setColour(juce::Colour(0x66000000));
      g.fillEllipse(bowX + 1.5f, bowY + 2.0f, 21.0f, 24.0f);
      g.fillRoundedRectangle(ringX - 3.0f + 1.5f, bowY + 21.0f + 2.0f, 6.0f, 34.0f, 1.5f);
      // Key brass fill
      g.setGradientFill(juce::ColourGradient(juce::Colour(0xFFEAD08C), bowX, bowY,
                                             juce::Colour(0xFF947032), bowX + 21.0f, bowY + 54.0f, false));
      g.fillEllipse(bowX, bowY, 21.0f, 24.0f);
      g.fillRoundedRectangle(ringX - 3.0f, bowY + 21.0f, 6.0f, 34.0f, 1.5f);
      // Key bitting teeth
      juce::Path teeth;
      teeth.startNewSubPath(ringX + 3.0f, bowY + 34.0f);
      teeth.lineTo(ringX + 6.5f, bowY + 36.0f);
      teeth.lineTo(ringX + 3.0f, bowY + 39.0f);
      teeth.lineTo(ringX + 6.0f, bowY + 42.0f);
      teeth.lineTo(ringX + 3.0f, bowY + 46.0f);
      teeth.lineTo(ringX + 6.5f, bowY + 49.0f);
      teeth.lineTo(ringX + 3.0f, bowY + 52.0f);
      teeth.closeSubPath();
      g.fillPath(teeth);
      g.setColour(juce::Colour(0xFF453012));
      g.drawEllipse(bowX, bowY, 21.0f, 24.0f, 1.0f);
      // Stamped room number
      g.setColour(juce::Colour(0xFF2B1C08));
      g.setFont(BoutiqueLookAndFeel::monoFont(7.8f, true));
      g.drawText(isWurli ? "200A" : "73",
                 juce::Rectangle<float>(bowX, bowY + 6.0f, 21.0f, 12.0f),
                 juce::Justification::centred);
      g.restoreState();
    }

    void mouseUp(const juce::MouseEvent &e) override {
      if (!e.mouseWasClicked() || !onSelectMode)
        return;
      if (e.x < getWidth() / 2)
        onSelectMode(EpPianoProcessor::Wurli);
      else
        onSelectMode(EpPianoProcessor::Rhodes);
    }

  private:
    static void drawModeJewel(juce::Graphics &g, float cx, float cy, float r, bool lit) {
      if (lit) {
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xAAFFE496), cx, cy,
                                               juce::Colour(0x00FFE496), cx + r * 2.6f, cy, true));
        g.fillEllipse(cx - r * 2.6f, cy - r * 2.6f, r * 5.2f, r * 5.2f);
      }
      g.setColour(juce::Colour(0xFF8C6B32));
      g.fillEllipse(cx - r - 1.5f, cy - r - 1.5f, (r + 1.5f) * 2.0f, (r + 1.5f) * 2.0f);
      g.setGradientFill(juce::ColourGradient(
          lit ? juce::Colour(0xFFFFFCE6) : juce::Colour(0xFF5A3B28), cx - 1.5f, cy - 1.5f,
          lit ? juce::Colour(0xFFE8A438) : juce::Colour(0xFF2A140C), cx + r, cy + r, true));
      g.fillEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f);
    }

    EpPianoProcessor &proc;
  };

  // ---- 3D-Shaded Ivory & Ebony Piano Keyboard with Crimson Felt Strip ----
  class StudioKeyboard : public juce::Component {
  public:
    explicit StudioKeyboard(EpPianoProcessor &p) : proc(p) {}

    void paint(juce::Graphics &g) override {
      auto b = getLocalBounds().toFloat();
      // Walnut end-cheeks
      const float cheekW = 16.0f;
      g.setGradientFill(juce::ColourGradient(juce::Colour(0xFF4B2E1B), 0.0f, b.getY(),
                                             juce::Colour(0xFF231309), 0.0f, b.getBottom(), false));
      g.fillRect(b);

      auto kb = b.reduced(cheekW, 0.0f);
      // Crimson felt strip along the top edge
      const float feltH = 4.0f;
      g.setColour(juce::Colour(0xFF7E151B));
      g.fillRect(kb.getX(), kb.getY(), kb.getWidth(), feltH);
      g.setColour(juce::Colour(0x66000000));
      g.fillRect(kb.getX(), kb.getY() + feltH, kb.getWidth(), 3.0f);

      auto keysRect = kb.withTrimmedTop(feltH);
      // 4 octaves: C2 (36) to C6 (84) -> 29 white keys
      constexpr int kStartNote = 36;
      constexpr int kNumWhite = 29;
      const float wkW = keysRect.getWidth() / (float)kNumWhite;

      // White keys
      int wi = 0;
      for (int n = kStartNote; n <= 84; ++n) {
        if (isBlack(n))
          continue;
        auto kr = juce::Rectangle<float>(keysRect.getX() + (float)wi * wkW,
                                         keysRect.getY(), wkW, keysRect.getHeight());
        const bool down = (n == pressedNote);
        g.setGradientFill(juce::ColourGradient(
            down ? juce::Colour(0xFFD8CCB4) : juce::Colour(0xFFF6F1E3), kr.getX(), kr.getY(),
            down ? juce::Colour(0xFFC0B196) : juce::Colour(0xFFE0D5BC), kr.getX(), kr.getBottom(), false));
        g.fillRect(kr.reduced(0.5f, 0.0f));
        // Bottom lip bevel
        g.setColour(juce::Colour(0xFFB5A88D));
        g.fillRect(kr.getX() + 0.5f, kr.getBottom() - 4.0f, kr.getWidth() - 1.0f, 4.0f);
        // Key-gap shadow
        g.setColour(juce::Colour(0xFF241E18));
        g.drawLine(kr.getRight(), kr.getY(), kr.getRight(), kr.getBottom(), 1.0f);
        ++wi;
      }

      // Black keys
      wi = 0;
      const float bkW = wkW * 0.62f;
      const float bkH = keysRect.getHeight() * 0.62f;
      for (int n = kStartNote; n < 84; ++n) {
        if (!isBlack(n)) {
          ++wi;
          continue;
        }
        const float bx = keysRect.getX() + (float)wi * wkW - bkW * 0.5f;
        auto br = juce::Rectangle<float>(bx, keysRect.getY(), bkW, bkH);
        const bool down = (n == pressedNote);
        // Key shadow onto white keys
        g.setColour(juce::Colour(0x58000000));
        g.fillRoundedRectangle(br.translated(1.5f, 2.5f), 2.0f);
        // Ebony body
        g.setGradientFill(juce::ColourGradient(
            down ? juce::Colour(0xFF3A3530) : juce::Colour(0xFF2A2623), br.getX(), br.getY(),
            juce::Colour(0xFF0B0A09), br.getX(), br.getBottom(), false));
        g.fillRoundedRectangle(br, 2.0f);
        // Subtle top bevel sheen
        g.setColour(juce::Colour(0x28FFFFFF));
        g.fillRect(br.getX() + 2.0f, br.getY() + 2.0f, br.getWidth() - 4.0f, br.getHeight() - 8.0f);
      }
    }

    void mouseDown(const juce::MouseEvent &e) override { triggerAt(e.position); }
    void mouseDrag(const juce::MouseEvent &e) override { triggerAt(e.position); }
    void mouseUp(const juce::MouseEvent &) override    { releasePressed(); }
    void mouseExit(const juce::MouseEvent &) override  { releasePressed(); }

  private:
    static bool isBlack(int midi) {
      const int pc = midi % 12;
      return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
    }

    int hitTestNote(juce::Point<float> p) const {
      auto keysRect = getLocalBounds().toFloat().reduced(16.0f, 0.0f).withTrimmedTop(4.0f);
      if (!keysRect.contains(p))
        return -1;
      constexpr int kStartNote = 36;
      constexpr int kNumWhite = 29;
      const float wkW = keysRect.getWidth() / (float)kNumWhite;
      const float bkW = wkW * 0.62f;
      const float bkH = keysRect.getHeight() * 0.62f;

      // Check black keys first (they sit on top)
      int wi = 0;
      for (int n = kStartNote; n < 84; ++n) {
        if (!isBlack(n)) { ++wi; continue; }
        const float bx = keysRect.getX() + (float)wi * wkW - bkW * 0.5f;
        if (juce::Rectangle<float>(bx, keysRect.getY(), bkW, bkH).contains(p))
          return n;
      }
      // White keys
      wi = 0;
      for (int n = kStartNote; n <= 84; ++n) {
        if (isBlack(n)) continue;
        const float wx = keysRect.getX() + (float)wi * wkW;
        if (p.x >= wx && p.x < wx + wkW)
          return n;
        ++wi;
      }
      return -1;
    }

    void triggerAt(juce::Point<float> p) {
      const int n = hitTestNote(p);
      if (n == pressedNote)
        return;
      releasePressed();
      if (n >= 0) {
        const float relY = juce::jlimit(0.25f, 1.0f, (p.y - 4.0f) / juce::jmax(1.0f, (float)getHeight() - 4.0f));
        pressedNote = n;
        proc.injectNote(n, true, relY);
        repaint();
      }
    }

    void releasePressed() {
      if (pressedNote >= 0) {
        proc.injectNote(pressedNote, false, 0.0f);
        pressedNote = -1;
        repaint();
      }
    }

    EpPianoProcessor &proc;
    int pressedNote = -1;
  };

  void timerCallback() override {
    const std::array<std::function<float()>, 14> getters = {
        [this] { return proc.getVolume(); },      [this] { return proc.getTone(); },
        [this] { return proc.getBark(); },        [this] { return proc.getAmpDrive(); },
        [this] { return proc.getDecay(); },       [this] { return proc.getVelCurve(); },
        [this] { return proc.getStereoWidth(); }, [this] { return proc.getTremRate(); },
        [this] { return proc.getTremDepth(); },   [this] { return proc.getPhaserMix(); },
        [this] { return proc.getChorusMix(); },   [this] { return proc.getLeslieAmt(); },
        [this] { return proc.getDelayMix(); },    [this] { return proc.getRoomMix(); }};
    for (int i = 0; i < 14; ++i) {
      if (!knobs[(size_t)i].isMouseButtonDownAnywhere())
        knobs[(size_t)i].setValue(getters[(size_t)i](), juce::dontSendNotification);
    }
    const bool isWurli = (proc.getMode() == EpPianoProcessor::Wurli);
    if (lastPaintedWurli != isWurli) {
      lastPaintedWurli = isWurli;
      modeDiamond.repaint();
      repaint();
    }
    if (powerBtn.getToggleState() != proc.enabled.load()) {
      powerBtn.setToggleState(proc.enabled.load(), juce::dontSendNotification);
      powerBtn.setButtonText(powerBtn.getToggleState() ? TR("ON") : TR("OFF"));
    }
    const int idx = proc.getCurrentPresetIndex();
    if (idx >= 0 && presetBox.getSelectedId() != idx + 1)
      presetBox.setSelectedId(idx + 1, juce::dontSendNotification);

    // Repaint live animated regions (LED meter + ruby TREM lamp)
    if (!ledMeterRect.isEmpty())
      repaint(ledMeterRect);
    if (!tremLampRect.isEmpty())
      repaint(tremLampRect.expanded(26));
  }

  void refreshPresetBox() {
    presetBox.clear(juce::dontSendNotification);
    const auto &cat = proc.getPresetCatalog();
    for (int i = 0; i < (int)cat.size(); ++i) {
      juce::String label = cat[(size_t)i].name;
      if (cat[(size_t)i].category.isNotEmpty())
        label += "  [" + cat[(size_t)i].category + "]";
      presetBox.addItem(label, i + 1);
    }
    const int idx = proc.getCurrentPresetIndex();
    if (idx >= 0)
      presetBox.setSelectedId(idx + 1, juce::dontSendNotification);
  }

  void stepPreset(int delta) {
    const auto &cat = proc.getPresetCatalog();
    if (cat.empty())
      return;
    int idx = proc.getCurrentPresetIndex();
    if (idx < 0)
      idx = 0;
    else
      idx = (idx + delta + (int)cat.size()) % (int)cat.size();
    proc.loadPresetAtIndex(idx);
    syncControlsFromProc();
  }

  void syncControlsFromProc() {
    refreshPresetBox();
    knobs[0].setValue(proc.getVolume(), juce::dontSendNotification);
    knobs[1].setValue(proc.getTone(), juce::dontSendNotification);
    knobs[2].setValue(proc.getBark(), juce::dontSendNotification);
    knobs[3].setValue(proc.getAmpDrive(), juce::dontSendNotification);
    knobs[4].setValue(proc.getDecay(), juce::dontSendNotification);
    knobs[5].setValue(proc.getVelCurve(), juce::dontSendNotification);
    knobs[6].setValue(proc.getStereoWidth(), juce::dontSendNotification);
    knobs[7].setValue(proc.getTremRate(), juce::dontSendNotification);
    knobs[8].setValue(proc.getTremDepth(), juce::dontSendNotification);
    knobs[9].setValue(proc.getPhaserMix(), juce::dontSendNotification);
    knobs[10].setValue(proc.getChorusMix(), juce::dontSendNotification);
    knobs[11].setValue(proc.getLeslieAmt(), juce::dontSendNotification);
    knobs[12].setValue(proc.getDelayMix(), juce::dontSendNotification);
    knobs[13].setValue(proc.getRoomMix(), juce::dontSendNotification);
    lastPaintedWurli = (proc.getMode() == EpPianoProcessor::Wurli);
    modeDiamond.repaint();
    repaint();
  }

  void promptSavePreset() {
    juce::Component::SafePointer<EpPianoComponent> safe(this);
    auto *w = new juce::AlertWindow("Save HotelBar Preset", "Preset name:",
                                    juce::MessageBoxIconType::NoIcon, this);
    w->addTextEditor("name", proc.getCurrentPresetName());
    w->addButton("Save", 1, juce::KeyPress(juce::KeyPress::returnKey));
    w->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    w->enterModalState(true, juce::ModalCallbackFunction::create(
        [safe, w](int r) {
          const juce::String name = w->getTextEditorContents("name").trim();
          delete w;
          if (safe == nullptr || r != 1 || name.isEmpty())
            return;
          if (safe->proc.saveUserPreset(name)) {
            safe->proc.refreshPresetCatalog();
            safe->refreshPresetBox();
          }
        }));
  }

  RackSlot &slotRef;
  int chainIndex;
  EpPianoProcessor &proc;
  std::function<void()> closeCallback;

  HotelBarKnobLnf knobLnf;
  juce::ToggleButton powerBtn;
public:
  std::function<void()> onTogglePopOut;
  void setPoppedOut(bool popped) {
    popOutBtn.setButtonText(popped ? TR("DOCK") : TR("POPOUT"));
  }
private:
  juce::TextButton prevBtn, nextBtn, saveBtn, panicBtn, learnBtn, opacityBtn, minBtn, popOutBtn, closeBtn;
  juce::ComboBox presetBox;
  ModeDiamondEscutcheon modeDiamond;
  StudioKeyboard keyboard;
  Fanfare::SynthMidiLearnHelper learnHelper;
  bool minimized = false;
  bool lastPaintedWurli = false;
  int opacityStep = 0;
  juce::Rectangle<int> lastHostBounds;
  juce::Rectangle<int> ledMeterRect, bannerRect, consoleRect, brassPlateRect, plaqueRect, tremLampRect;
  std::array<juce::Slider, 14> knobs;
  std::array<juce::Label, 14> knobLabels;
  Fanfare::OverlayDragger overlayDragger;
};
