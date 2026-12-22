#pragma once

#include <JuceHeader.h>
#include "../../BoutiqueLookAndFeel.h"
#include "../../I18n.h"
#include "../FanfareSynthProcessorImpl.h"
#include "../SynthParams.h"
#include "HairsprayUiPrimitives.h"

namespace FanfareSynth::Ui {

// Stage-ready Perform Mode: patch summary banner, 4 tall ticked faders with CC badges,
// FX mix sliders, and quick FX bypass pills.
class HairsprayPerformView : public juce::Component {
public:
  HairsprayPerformView(FanfareSynthProcessor &processor,
                       SynthTelemetrySink &telemetry)
      : proc(processor), sink(telemetry),
        fCut(ParamId::cutoff, processor, telemetry, TR("CUTOFF")),
        fRes(ParamId::reso, processor, telemetry, TR("RESO")),
        fAtk(ParamId::atk, processor, telemetry, TR("ATTACK")),
        fRel(ParamId::rel, processor, telemetry, TR("RELEASE")),
        sEnv(ParamId::filtEnvAmt, processor, telemetry, TR("ENV AMT")),
        sCho(ParamId::choMix, processor, telemetry, TR("CHORUS") + " " + TR("MIX")),
        sDly(ParamId::dlyMix, processor, telemetry, TR("DELAY") + " " + TR("MIX")),
        sRev(ParamId::revMix, processor, telemetry, TR("REVERB") + " " + TR("MIX")) {
    fCut.setShowCcBadge(true);
    fRes.setShowCcBadge(true);
    fAtk.setShowCcBadge(true);
    fRel.setShowCcBadge(true);
    sEnv.setShowCcBadge(true);
    sCho.setShowCcBadge(true);
    sDly.setShowCcBadge(true);
    sRev.setShowCcBadge(true);

    addAndMakeVisible(fCut);
    addAndMakeVisible(fRes);
    addAndMakeVisible(fAtk);
    addAndMakeVisible(fRel);
    addAndMakeVisible(sEnv);
    addAndMakeVisible(sCho);
    addAndMakeVisible(sDly);
    addAndMakeVisible(sRev);

    auto initChip = [this](juce::TextButton &b, const juce::String &lbl,
                           std::function<void(bool)> onTog) {
      b.setButtonText(lbl);
      b.setClickingTogglesState(true);
      b.setColour(juce::TextButton::buttonOnColourId, HairsprayStyle::kAmber.withAlpha(0.26f));
      b.setColour(juce::TextButton::textColourOnId, HairsprayStyle::kAmberSoft);
      b.onClick = [this, &b, fn = std::move(onTog)] { fn(b.getToggleState()); };
      addAndMakeVisible(b);
    };

    initChip(choByp, TR("CHORUS"), [this](bool on) {
      proc.setParam(ParamId::choMode, on ? 2.0f : 0.0f, true);
      sink.handleParamEdited(ParamId::choMode);
    });
    initChip(dlyByp, TR("DELAY"), [this](bool on) {
      proc.setParam(ParamId::dlyMix, on ? 0.22f : 0.0f, true);
      sink.handleParamEdited(ParamId::dlyMix);
      syncFromProcessor();
    });
    initChip(revByp, TR("REVERB"), [this](bool on) {
      proc.setParam(ParamId::revMix, on ? 0.25f : 0.0f, true);
      sink.handleParamEdited(ParamId::revMix);
      syncFromProcessor();
    });
    initChip(eqByp, TR("3-BAND EQ"), [this](bool on) {
      proc.setParam(ParamId::eqOn, on ? 1.0f : 0.0f, true);
      sink.handleParamEdited(ParamId::eqOn);
    });

    syncFromProcessor();
  }

  void setPatchInfo(int indexOneBased, const juce::String &name) {
    patchNum = indexOneBased;
    patchName = name;
    repaint();
  }

  void syncFromProcessor() {
    fCut.syncFromProcessor();
    fRes.syncFromProcessor();
    fAtk.syncFromProcessor();
    fRel.syncFromProcessor();
    sEnv.syncFromProcessor();
    sCho.syncFromProcessor();
    sDly.syncFromProcessor();
    sRev.syncFromProcessor();

    choByp.setToggleState(proc.getParam(ParamId::choMode) > 0.5f, juce::dontSendNotification);
    dlyByp.setToggleState(proc.getParam(ParamId::dlyMix) > 0.01f, juce::dontSendNotification);
    revByp.setToggleState(proc.getParam(ParamId::revMix) > 0.01f, juce::dontSendNotification);
    eqByp.setToggleState(proc.getParam(ParamId::eqOn) > 0.5f, juce::dontSendNotification);
    repaint();
  }

  void paint(juce::Graphics &g) override {
    HairsprayStyle::paintZoneCard(g, bannerRect.toFloat(), {}, true);
    HairsprayStyle::paintZoneCard(g, leftCardRect.toFloat(), TR("FILTER") + " & " + TR("AMP ENV"), false);
    HairsprayStyle::paintZoneCard(g, rightCardRect.toFloat(), "FX " + TR("MIX"), false);

    // Banner content
    auto b = bannerRect.reduced(14, 8);
    auto rightChips = b.removeFromRight(juce::jmin(360, b.getWidth() / 2));

    g.setColour(HairsprayStyle::kAmber);
    g.setFont(BoutiqueLookAndFeel::monoFont(10.0f, true));
    g.drawText(TR("LIVE STAGE CONTROLS"), b.removeFromTop(14),
               juce::Justification::centredLeft, false);

    const juce::String numPrefix =
        patchNum > 0 ? (juce::String(patchNum).paddedLeft('0', 3) + " · ") : "";
    g.setColour(HairsprayStyle::kTextBright);
    g.setFont(BoutiqueLookAndFeel::uiFont(20.0f, true));
    g.drawText(numPrefix + patchName, b, juce::Justification::centredLeft, true);

    // Info chips on right of banner
    const auto &defs = paramDefs();
    const std::array<std::pair<juce::String, juce::String>, 4> chips = {{
        {TR("VOICE"), formatParamValue(defs[ParamId::voiceMode], proc.getParam(ParamId::voiceMode)) + " · 16V"},
        {TR("UNISON STACK"), formatParamValue(defs[ParamId::unison], proc.getParam(ParamId::unison))},
        {"OSC 1", formatParamValue(defs[ParamId::o1Pan], proc.getParam(ParamId::o1Pan), true)},
        {"OSC 2", formatParamValue(defs[ParamId::o2Pan], proc.getParam(ParamId::o2Pan), true)}
    }};
    const int cw = (rightChips.getWidth() - 18) / 4;
    for (int i = 0; i < 4; ++i) {
      auto cr = rightChips.removeFromLeft(cw).reduced(0, 6);
      rightChips.removeFromLeft(6);
      g.setColour(HairsprayStyle::kInsetBg);
      g.fillRoundedRectangle(cr.toFloat(), 4.5f);
      g.setColour(juce::Colour(0xFF252630));
      g.drawRoundedRectangle(cr.toFloat(), 4.5f, 0.9f);
      g.setColour(HairsprayStyle::kTextMuted);
      g.setFont(BoutiqueLookAndFeel::condensedFont(9.0f, 0.06f));
      g.drawText(chips[(size_t)i].first, cr.removeFromTop(cr.getHeight() / 2),
                 juce::Justification::centred, false);
      g.setColour(HairsprayStyle::kAmberSoft);
      g.setFont(BoutiqueLookAndFeel::monoFont(10.0f, false));
      g.drawText(chips[(size_t)i].second, cr, juce::Justification::centred, false);
    }

    // Divider above FX bypass chips
    g.setColour(HairsprayStyle::kDivider);
    g.drawHorizontalLine(bypRowRect.getY() - 8, (float)rightCardRect.getX() + 12.0f,
                         (float)rightCardRect.getRight() - 12.0f);

    // Hint footer
    g.setColour(juce::Colour(0xFF6F6C66));
    g.setFont(BoutiqueLookAndFeel::uiFont(10.0f, false));
    g.drawText(TR("Right-click any control to MIDI Learn or enter an exact value"),
               footerHintRect, juce::Justification::centredLeft, true);
  }

  void resized() override {
    auto area = getLocalBounds();
    footerHintRect = area.removeFromBottom(16);
    area.removeFromBottom(4);

    bannerRect = area.removeFromTop(66);
    area.removeFromTop(8);

    const int halfW = (area.getWidth() - 8) / 2;
    leftCardRect = area.removeFromLeft(halfW);
    area.removeFromLeft(8);
    rightCardRect = area;

    // Left: 4 tall faders
    {
      auto l = leftCardRect.reduced(14, 10);
      l.removeFromTop(18);
      const int fw = l.getWidth() / 4;
      fCut.setBounds(l.removeFromLeft(fw));
      fRes.setBounds(l.removeFromLeft(fw));
      fAtk.setBounds(l.removeFromLeft(fw));
      fRel.setBounds(l);
    }

    // Right: 4 sliders + bypass pills
    {
      auto r = rightCardRect.reduced(14, 10);
      r.removeFromTop(18);
      bypRowRect = r.removeFromBottom(26);
      r.removeFromBottom(14);

      const int sh = juce::jmin(34, (r.getHeight() - 30) / 4);
      const int gap = juce::jmax(6, (r.getHeight() - sh * 4) / 5);
      r.removeFromTop(gap);
      sEnv.setBounds(r.removeFromTop(sh));
      r.removeFromTop(gap);
      sCho.setBounds(r.removeFromTop(sh));
      r.removeFromTop(gap);
      sDly.setBounds(r.removeFromTop(sh));
      r.removeFromTop(gap);
      sRev.setBounds(r.removeFromTop(sh));

      auto br = bypRowRect;
      const int bw = (br.getWidth() - 18) / 4;
      choByp.setBounds(br.removeFromLeft(bw));
      br.removeFromLeft(6);
      dlyByp.setBounds(br.removeFromLeft(bw));
      br.removeFromLeft(6);
      revByp.setBounds(br.removeFromLeft(bw));
      br.removeFromLeft(6);
      eqByp.setBounds(br);
    }
  }

private:
  FanfareSynthProcessor &proc;
  SynthTelemetrySink &sink;
  int patchNum = 1;
  juce::String patchName;

  HairsprayParamVerticalFader fCut, fRes, fAtk, fRel;
  HairsprayParamSlider sEnv, sCho, sDly, sRev;
  juce::TextButton choByp, dlyByp, revByp, eqByp;

  juce::Rectangle<int> bannerRect, leftCardRect, rightCardRect, bypRowRect, footerHintRect;
};

} // namespace FanfareSynth::Ui
