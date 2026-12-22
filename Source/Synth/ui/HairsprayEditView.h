#pragma once

#include <JuceHeader.h>
#include <array>
#include <memory>
#include <vector>
#include "../../BoutiqueLookAndFeel.h"
#include "../../I18n.h"
#include "../FanfareSynthProcessorImpl.h"
#include "../SynthParams.h"
#include "HairsprayUiPrimitives.h"
#include "HairsprayVisualDisplays.h"

namespace FanfareSynth::Ui {

// 4-zone compact widescreen Edit Mode matching the approved Hairspray v5 design
class HairsprayEditView : public juce::Component {
public:
  HairsprayEditView(FanfareSynthProcessor &processor,
                    SynthTelemetrySink &telemetry)
      : proc(processor), sink(telemetry),
        envDisplay(processor),
        lfoScope(processor),
        rtaEqDisplay(processor, telemetry),
        o1LvlPan(ParamId::o1Level, ParamId::o1Pan, processor, telemetry),
        o2LvlPan(ParamId::o2Level, ParamId::o2Pan, processor, telemetry),
        o1Morph(ParamId::pwmManual, processor, telemetry, TR("PW / MORPH")),
        o1Fine(ParamId::o1Detune, processor, telemetry, TR("FINE")),
        o2Semi(ParamId::o2Semi, processor, telemetry, TR("SEMI")),
        o2Fine(ParamId::o2Detune, processor, telemetry, TR("FINE")),
        subLvl(ParamId::subLevel, processor, telemetry, TR("SUB LVL")),
        noiseLvl(ParamId::noiseLevel, processor, telemetry, TR("NOISE")),
        pwmAmt(ParamId::pwmDepth, processor, telemetry, TR("PWM AMT")),
        pwmRt(ParamId::pwmRate, processor, telemetry, TR("PWM RATE")),
        envA(ParamId::atk, processor, telemetry, TR("ATTACK"), HairsprayStyle::kAmber),
        envD(ParamId::dec, processor, telemetry, TR("DECAY"), HairsprayStyle::kAmber),
        envS(ParamId::sus, processor, telemetry, TR("Sustain").toUpperCase(), HairsprayStyle::kAmber),
        envR(ParamId::rel, processor, telemetry, TR("RELEASE"), HairsprayStyle::kAmber),
        cutoffKnob(ParamId::cutoff, processor, telemetry, TR("CUTOFF")),
        resoKnob(ParamId::reso, processor, telemetry, TR("RESO")),
        envAmtKnob(ParamId::filtEnvAmt, processor, telemetry, TR("ENV AMT")),
        hpfSlider(ParamId::hpfFreq, processor, telemetry, TR("HPF FREQ")),
        vcfVelSlider(ParamId::velToFilt, processor, telemetry, TR("VCF VEL")),
        kybdSlider(ParamId::keyTrack, processor, telemetry, TR("KYBD TRK")),
        vcaVelSlider(ParamId::velToAmp, processor, telemetry, TR("VCA VEL")),
        bendStepper(ParamId::bendRange, processor, telemetry, TR("BEND")),
        glideSlider(ParamId::glideTime, processor, telemetry, TR("GLIDE")),
        detuneSlider(ParamId::uniDetune, processor, telemetry, TR("DETUNE")),
        widthSlider(ParamId::uniWidth, processor, telemetry, TR("WIDTH")),
        driftSlider(ParamId::vintage, processor, telemetry, TR("DRIFT")),
        lfoRateSlider(ParamId::lfoRate, processor, telemetry, TR("RATE")),
        lfoDelaySlider(ParamId::lfoDelay, processor, telemetry, TR("DELAY")),
        lfoPitchSlider(ParamId::lfoToPitch, processor, telemetry, TR("PITCH"), HairsprayStyle::kBlue),
        lfoPwmSlider(ParamId::pwmDepth, processor, telemetry, TR("PWM"), HairsprayStyle::kBlue),
        lfoCutSlider(ParamId::lfoToFilt, processor, telemetry, TR("CUTOFF"), HairsprayStyle::kBlue),
        lfoVcaSlider(ParamId::lfoToAmp, processor, telemetry, TR("VCA"), HairsprayStyle::kBlue),
        choRateSlider(ParamId::choRate, processor, telemetry, TR("RATE")),
        choDepthSlider(ParamId::choDepth, processor, telemetry, TR("DEPTH")),
        choMixSlider(ParamId::choMix, processor, telemetry, TR("MIX")),
        dlyTimeSlider(ParamId::dlyTime, processor, telemetry, TR("TIME")),
        dlyFbSlider(ParamId::dlyFb, processor, telemetry, TR("FEEDBACK")),
        dlyDampSlider(ParamId::dlyDamp, processor, telemetry, TR("DAMP")),
        dlyMixSlider(ParamId::dlyMix, processor, telemetry, TR("MIX")),
        revSizeSlider(ParamId::revSize, processor, telemetry, TR("SIZE")),
        revDampSlider(ParamId::revDamp, processor, telemetry, TR("DAMP")),
        revMixSlider(ParamId::revMix, processor, telemetry, TR("MIX")),
        eqLowKnob(ParamId::eqLow, processor, telemetry, TR("LOW"), HairsprayStyle::kAmber, true),
        eqMidKnob(ParamId::eqMid, processor, telemetry, TR("MID"), HairsprayStyle::kAmber, true),
        eqMidFreqKnob(ParamId::eqMidFreq, processor, telemetry, TR("MID FRQ"), HairsprayStyle::kAmber, true),
        eqHighKnob(ParamId::eqHigh, processor, telemetry, TR("HIGH"), HairsprayStyle::kAmber, true) {
    initSegmentedControls();
    addChildren();
    syncFromProcessor();
  }

  void syncFromProcessor() {
    auto enumInt = [this](int idx) { return (int)std::lround(proc.getParam(idx)); };

    o1OctSeg.setSelectedValue(enumInt(ParamId::o1Oct));
    o2OctSeg.setSelectedValue(enumInt(ParamId::o2Oct));

    const int w1 = enumInt(ParamId::o1Wave);
    const int w2 = enumInt(ParamId::o2Wave);
    o1WaveSeg.setSelectedValue(w1 >= 4 ? 4 : w1);
    o2WaveSeg.setSelectedValue(w2 >= 4 ? 4 : w2);
    o1WtPrev.setVisible(w1 >= 4);
    o1WtNext.setVisible(w1 >= 4);
    o2WtPrev.setVisible(w2 >= 4);
    o2WtNext.setVisible(w2 >= 4);

    subModeSeg.setSelectedValue(enumInt(ParamId::subWave));
    pwmSrcSeg.setSelectedValue(enumInt(ParamId::pwmSource));
    slopeSeg.setSelectedValue(enumInt(ParamId::filtSlope));
    polSeg.setSelectedValue(enumInt(ParamId::filtEnvPol));
    envSrcSeg.setSelectedValue(enumInt(ParamId::filtEnvSrc));
    vcaModeSeg.setSelectedValue(enumInt(ParamId::vcaMode));

    assignSeg.setSelectedValue(enumInt(ParamId::voiceMode));
    unisonSeg.setSelectedValue(enumInt(ParamId::unison));
    portaSeg.setSelectedValue(enumInt(ParamId::glideMode));
    lfoWaveSeg.setSelectedValue(enumInt(ParamId::lfoWave));
    lfoTrigSeg.setSelectedValue(enumInt(ParamId::lfoTrig));

    choModeSeg.setSelectedValue(enumInt(ParamId::choMode));
    revTypeSeg.setSelectedValue(enumInt(ParamId::revType));
    eqOnBtn.setToggleState(proc.getParam(ParamId::eqOn) > 0.5f, juce::dontSendNotification);
    eqOnBtn.setButtonText(proc.getParam(ParamId::eqOn) > 0.5f ? TR("ON") : TR("OFF"));

    o1LvlPan.syncFromProcessor();
    o2LvlPan.syncFromProcessor();
    o1Morph.syncFromProcessor();
    o1Fine.syncFromProcessor();
    o2Semi.syncFromProcessor();
    o2Fine.syncFromProcessor();
    subLvl.syncFromProcessor();
    noiseLvl.syncFromProcessor();
    pwmAmt.syncFromProcessor();
    pwmRt.syncFromProcessor();

    envA.syncFromProcessor();
    envD.syncFromProcessor();
    envS.syncFromProcessor();
    envR.syncFromProcessor();
    envDisplay.repaint();

    cutoffKnob.syncFromProcessor();
    resoKnob.syncFromProcessor();
    envAmtKnob.syncFromProcessor();
    hpfSlider.syncFromProcessor();
    vcfVelSlider.syncFromProcessor();
    kybdSlider.syncFromProcessor();
    vcaVelSlider.syncFromProcessor();

    bendStepper.syncFromProcessor();
    glideSlider.syncFromProcessor();
    detuneSlider.syncFromProcessor();
    widthSlider.syncFromProcessor();
    driftSlider.syncFromProcessor();

    lfoRateSlider.syncFromProcessor();
    lfoDelaySlider.syncFromProcessor();
    lfoPitchSlider.syncFromProcessor();
    lfoPwmSlider.syncFromProcessor();
    lfoCutSlider.syncFromProcessor();
    lfoVcaSlider.syncFromProcessor();

    choRateSlider.syncFromProcessor();
    choDepthSlider.syncFromProcessor();
    choMixSlider.syncFromProcessor();
    dlyTimeSlider.syncFromProcessor();
    dlyFbSlider.syncFromProcessor();
    dlyDampSlider.syncFromProcessor();
    dlyMixSlider.syncFromProcessor();
    revSizeSlider.syncFromProcessor();
    revDampSlider.syncFromProcessor();
    revMixSlider.syncFromProcessor();

    eqLowKnob.syncFromProcessor();
    eqMidKnob.syncFromProcessor();
    eqMidFreqKnob.syncFromProcessor();
    eqHighKnob.syncFromProcessor();
    rtaEqDisplay.repaint();
    repaint();
  }

  void tickAnimations() {
    const float lfoVal = proc.getLastLfoValue();
    const float lfoPh = proc.getLastLfoPhase();
    lfoScope.tick(lfoPh, lfoVal);
    cutoffKnob.setModOverlay(proc.getParam(ParamId::lfoToFilt), lfoVal);
    envDisplay.updateLiveTelemetry(proc.getLiveAmpEnvLevel(),
                                   proc.getLiveAmpEnvStage(),
                                   proc.getLiveFiltEnvLevel(),
                                   proc.getLiveFiltEnvStage());
    rtaEqDisplay.tickRta();
  }

  void paint(juce::Graphics &g) override {
    HairsprayStyle::paintZoneCard(g, sourcesRect.toFloat(), TR("DCO"), false);
    HairsprayStyle::paintZoneCard(g, filterEnvRect.toFloat(), TR("FILTER") + " & " + TR("AMP ENV"), true);
    HairsprayStyle::paintZoneCard(g, modRect.toFloat(), TR("VOICE") + " & " + TR("LFO"), false);
    HairsprayStyle::paintZoneCard(g, fxRect.toFloat(), "FX & " + TR("3-BAND EQ"), false);

    // Internal column dividers
    g.setColour(HairsprayStyle::kDivider);
    auto vDiv = [&](int x, juce::Rectangle<int> zr) {
      g.drawVerticalLine(x, (float)zr.getY() + 24.0f, (float)zr.getBottom() - 8.0f);
    };
    vDiv(srcCol1.getRight() + 6, sourcesRect);
    vDiv(srcCol2.getRight() + 6, sourcesRect);
    vDiv(feLeftCol.getRight() + 7, filterEnvRect);
    vDiv(modLeftCol.getRight() + 6, modRect);
    vDiv(fxLeftCol.getRight() + 6, fxRect);

    // Sub-section titles
    auto drawSub = [&](const juce::String &txt, juce::Rectangle<int> r) {
      g.setColour(juce::Colour(0xFFC9C4BB));
      g.setFont(BoutiqueLookAndFeel::condensedFont(10.5f, 0.08f));
      g.drawText(txt, r, juce::Justification::centredLeft, true);
    };

    drawSub("OSC 1", o1HeaderRect);
    drawSub("OSC 2", o2HeaderRect);
    drawSub(TR("SUB · NOISE · PWM"), subHeaderRect);
    drawSub(TR("VCF"), vcfHeaderRect);
    drawSub(TR("HPF") + " · " + TR("VCA"), hpfHeaderRect);
    drawSub(TR("VOICE"), voiceHeaderRect);
    drawSub(TR("LFO"), lfoHeaderRect);
    drawSub("FX", stageFxHeaderRect);
    drawSub(TR("3-BAND EQ"), eqHeaderRect);

    // Wavetable bank name badges when WT is selected
    auto drawWtBadge = [&](int paramId, juce::Rectangle<int> r) {
      const int w = (int)std::lround(proc.getParam(paramId));
      if (w < 4 || r.isEmpty())
        return;
      const auto &d = paramDefs()[(size_t)paramId];
      const juce::String bankName = formatParamValue(d, (float)w, false);
      g.setColour(juce::Colour(0xFF141418));
      g.fillRoundedRectangle(r.toFloat(), 4.0f);
      g.setColour(HairsprayStyle::kAmber.withAlpha(0.50f));
      g.drawRoundedRectangle(r.toFloat(), 4.0f, 0.8f);
      g.setColour(HairsprayStyle::kAmberSoft);
      g.setFont(BoutiqueLookAndFeel::monoFont(9.5f, false));
      g.drawText(bankName, r.reduced(16, 0), juce::Justification::centred, false);
    };
    drawWtBadge(ParamId::o1Wave, o1WtBadgeRect);
    drawWtBadge(ParamId::o2Wave, o2WtBadgeRect);

    // Active envelope ADSR summary readout
    {
      const auto &defs = paramDefs();
      const int pA = editingFilterEnv ? ParamId::fatk : ParamId::atk;
      const int pD = editingFilterEnv ? ParamId::fdec : ParamId::dec;
      const int pS = editingFilterEnv ? ParamId::fsus : ParamId::sus;
      const int pR = editingFilterEnv ? ParamId::frel : ParamId::rel;
      const juce::String ro =
          formatParamValue(defs[(size_t)pA], proc.getParam(pA)) + " / " +
          formatParamValue(defs[(size_t)pD], proc.getParam(pD)) + " / " +
          formatParamValue(defs[(size_t)pS], proc.getParam(pS)) + " / " +
          formatParamValue(defs[(size_t)pR], proc.getParam(pR));
      g.setColour(juce::Colour(0xFFD6D2CA));
      g.setFont(BoutiqueLookAndFeel::monoFont(10.5f, false));
      g.drawText(ro, envReadoutRect, juce::Justification::centredRight, false);
    }

    // Fader inset box background
    if (!envFaderBoxRect.isEmpty()) {
      g.setColour(HairsprayStyle::kInsetBg);
      g.fillRoundedRectangle(envFaderBoxRect.toFloat(), 5.0f);
      g.setColour(juce::Colour(0xFF23242C));
      g.drawRoundedRectangle(envFaderBoxRect.toFloat(), 5.0f, 1.0f);
    }

    // Small row labels
    auto drawTinyLbl = [&](const juce::String &txt, juce::Rectangle<int> r) {
      g.setColour(HairsprayStyle::kTextDim);
      g.setFont(BoutiqueLookAndFeel::condensedFont(9.5f, 0.05f));
      g.drawText(txt, r, juce::Justification::centredLeft, true);
    };
    drawTinyLbl("PWM SRC", pwmSrcLblRect);
    drawTinyLbl(TR("VOICE ASSIGN"), assignLblRect);
    drawTinyLbl(TR("UNISON STACK"), unisonLblRect);
    drawTinyLbl(TR("PORTAMENTO"), portaLblRect);
    if (fxTab == 0)
      drawTinyLbl(TR("MODE"), fxModeLblRect);
    else if (fxTab == 2)
      drawTinyLbl(TR("TANK"), fxModeLblRect);

    // RTA POST badge pill
    if (!rtaBadgeRect.isEmpty()) {
      g.setColour(juce::Colour(0xFF152438));
      g.fillRoundedRectangle(rtaBadgeRect.toFloat(), 3.0f);
      g.setColour(juce::Colour(0xFF2B4870));
      g.drawRoundedRectangle(rtaBadgeRect.toFloat(), 3.0f, 0.8f);
      g.setColour(HairsprayStyle::kBlue);
      g.setFont(BoutiqueLookAndFeel::monoFont(8.5f, true));
      g.drawText("RTA POST", rtaBadgeRect, juce::Justification::centred, false);
    }

    // Filter divider above HPF/Tracking/VCA
    g.setColour(HairsprayStyle::kDivider);
    g.drawHorizontalLine(hpfHeaderRect.getY() - 5, (float)feRightCol.getX(),
                         (float)feRightCol.getRight());
  }

  void resized() override {
    auto area = getLocalBounds();
    const int gap = 7;
    const int totalH = area.getHeight() - gap * 2;
    const int srcH = juce::jlimit(124, 152, (int)(totalH * 0.255f));
    const int feH = juce::jlimit(186, 232, (int)(totalH * 0.385f));

    sourcesRect = area.removeFromTop(srcH);
    area.removeFromTop(gap);
    filterEnvRect = area.removeFromTop(feH);
    area.removeFromTop(gap);
    auto botRow = area;
    const int halfW = (botRow.getWidth() - gap) / 2;
    modRect = botRow.removeFromLeft(halfW);
    botRow.removeFromLeft(gap);
    fxRect = botRow;

    layoutSources();
    layoutFilterEnv();
    layoutModulation();
    layoutEffects();
  }

private:
  void initSegmentedControls() {
    auto bindEnum = [this](HairspraySegmentedControl &seg, int paramIdx) {
      seg.onChange = [this, paramIdx](int v) {
        proc.setParam(paramIdx, (float)v, true);
        sink.handleParamEdited(paramIdx);
        syncFromProcessor();
      };
      seg.onRightClick = [this, paramIdx, &seg] {
        sink.showParamContextMenu(paramIdx, &seg);
      };
    };

    const std::vector<HairspraySegmentedControl::Option> octOpts = {
        {-2, "32'"}, {-1, "16'"}, {0, "8'"}, {1, "4'"}, {2, "2'"}};
    o1OctSeg.setOptions(octOpts);
    o2OctSeg.setOptions(octOpts);
    bindEnum(o1OctSeg, ParamId::o1Oct);
    bindEnum(o2OctSeg, ParamId::o2Oct);

    const std::vector<HairspraySegmentedControl::Option> waveOpts = {
        {0, "", 0, "Sawtooth"},
        {1, "", 1, "Pulse"},
        {2, "", 2, "Triangle"},
        {3, "", 3, "Saw + Pulse"},
        {4, "WT", 4, "Wavetable"}};
    auto bindWave = [this, &waveOpts](HairspraySegmentedControl &seg, int paramIdx) {
      seg.setOptions(waveOpts);
      seg.onChange = [this, paramIdx](int v) {
        const int cur = (int)std::lround(proc.getParam(paramIdx));
        const int target = (v == 4) ? (cur >= 4 ? cur : 4) : v;
        proc.setParam(paramIdx, (float)target, true);
        sink.handleParamEdited(paramIdx);
        syncFromProcessor();
      };
      seg.onRightClick = [this, paramIdx, &seg] {
        sink.showParamContextMenu(paramIdx, &seg);
      };
    };
    bindWave(o1WaveSeg, ParamId::o1Wave);
    bindWave(o2WaveSeg, ParamId::o2Wave);

    auto initWtArrow = [this](juce::TextButton &b, const juce::String &txt,
                              int paramIdx, int delta) {
      b.setButtonText(txt);
      b.onClick = [this, paramIdx, delta] {
        int cur = (int)std::lround(proc.getParam(paramIdx));
        if (cur < 4)
          cur = 4;
        const int numWt = 20; // indices 4..23
        const int next = 4 + ((cur - 4 + delta + numWt) % numWt);
        proc.setParam(paramIdx, (float)next, true);
        sink.handleParamEdited(paramIdx);
        syncFromProcessor();
      };
    };
    initWtArrow(o1WtPrev, "<", ParamId::o1Wave, -1);
    initWtArrow(o1WtNext, ">", ParamId::o1Wave, 1);
    initWtArrow(o2WtPrev, "<", ParamId::o2Wave, -1);
    initWtArrow(o2WtNext, ">", ParamId::o2Wave, 1);

    subModeSeg.setOptions({{0, "-1SQ"}, {1, "-2SQ"}, {2, "-2PL"}});
    bindEnum(subModeSeg, ParamId::subWave);

    pwmSrcSeg.setOptions({{0, "MAN"}, {1, "LFO"}, {2, "RATE"}, {3, "ENV"}});
    bindEnum(pwmSrcSeg, ParamId::pwmSource);

    envTabSeg.setOptions({{0, TR("AMP ENV")}, {1, TR("FILTER ENV")}});
    envTabSeg.onChange = [this](int v) {
      editingFilterEnv = (v == 1);
      const juce::Colour col = editingFilterEnv ? HairsprayStyle::kBlue : HairsprayStyle::kAmber;
      envA.setParamIndex(editingFilterEnv ? ParamId::fatk : ParamId::atk, col);
      envD.setParamIndex(editingFilterEnv ? ParamId::fdec : ParamId::dec, col);
      envS.setParamIndex(editingFilterEnv ? ParamId::fsus : ParamId::sus, col);
      envR.setParamIndex(editingFilterEnv ? ParamId::frel : ParamId::rel, col);
      envDisplay.setEditingFilterEnv(editingFilterEnv);
      repaint();
    };

    slopeSeg.setOptions({{0, "12dB"}, {1, "24dB"}});
    bindEnum(slopeSeg, ParamId::filtSlope);
    polSeg.setOptions({{0, "+"}, {1, "-"}});
    bindEnum(polSeg, ParamId::filtEnvPol);
    envSrcSeg.setOptions({{0, "FENV"}, {1, "AENV"}});
    bindEnum(envSrcSeg, ParamId::filtEnvSrc);
    vcaModeSeg.setOptions({{0, "ENV"}, {1, "GATE"}});
    bindEnum(vcaModeSeg, ParamId::vcaMode);

    assignSeg.setOptions({{0, "POLY"}, {1, "MONO"}, {2, "LEG"}});
    bindEnum(assignSeg, ParamId::voiceMode);
    unisonSeg.setOptions({{0, TR("OFF")}, {1, "2"}, {2, "4"}, {3, "6"}});
    bindEnum(unisonSeg, ParamId::unison);
    portaSeg.setOptions({{0, TR("OFF")}, {1, "I"}, {2, "II"}});
    bindEnum(portaSeg, ParamId::glideMode);

    lfoWaveSeg.setOptions({{0, "", 2, "Triangle"},
                           {1, "", 1, "Square"},
                           {2, "", 5, "Sample & Hold"},
                           {3, "", 4, "Sine"}});
    bindEnum(lfoWaveSeg, ParamId::lfoWave);
    lfoTrigSeg.setOptions({{0, "FREE"}, {1, "KEY"}});
    bindEnum(lfoTrigSeg, ParamId::lfoTrig);

    fxTabSeg.setOptions({{0, TR("CHORUS")}, {1, TR("DELAY")}, {2, TR("REVERB")}});
    fxTabSeg.onChange = [this](int v) {
      fxTab = v;
      updateFxTabVisibility();
      layoutEffects();
      repaint();
    };
    choModeSeg.setOptions({{0, TR("OFF")}, {1, "I"}, {2, "II"}, {3, "I+II"}, {4, "CUST"}});
    bindEnum(choModeSeg, ParamId::choMode);
    revTypeSeg.setOptions({{0, "ROOM"}, {1, "HALL"}, {2, "PLATE"}});
    bindEnum(revTypeSeg, ParamId::revType);

    eqOnBtn.setClickingTogglesState(true);
    eqOnBtn.setColour(juce::TextButton::buttonOnColourId, HairsprayStyle::kAmber.withAlpha(0.28f));
    eqOnBtn.setColour(juce::TextButton::textColourOnId, HairsprayStyle::kAmberSoft);
    eqOnBtn.onClick = [this] {
      const bool on = eqOnBtn.getToggleState();
      proc.setParam(ParamId::eqOn, on ? 1.0f : 0.0f, true);
      eqOnBtn.setButtonText(on ? TR("ON") : TR("OFF"));
      sink.handleParamEdited(ParamId::eqOn);
      rtaEqDisplay.repaint();
    };
  }

  void addChildren() {
    auto add = [this](juce::Component &c) { addAndMakeVisible(c); };
    add(o1OctSeg); add(o1WaveSeg); add(o1WtPrev); add(o1WtNext); add(o1LvlPan); add(o1Morph); add(o1Fine);
    add(o2OctSeg); add(o2WaveSeg); add(o2WtPrev); add(o2WtNext); add(o2LvlPan); add(o2Semi); add(o2Fine);
    add(subModeSeg); add(pwmSrcSeg); add(subLvl); add(noiseLvl); add(pwmAmt); add(pwmRt);

    add(envTabSeg); add(envDisplay); add(envA); add(envD); add(envS); add(envR);
    add(slopeSeg); add(polSeg); add(cutoffKnob); add(resoKnob); add(envAmtKnob);
    add(envSrcSeg); add(vcaModeSeg); add(hpfSlider); add(vcfVelSlider); add(kybdSlider); add(vcaVelSlider);

    add(assignSeg); add(unisonSeg); add(portaSeg); add(bendStepper);
    add(glideSlider); add(detuneSlider); add(widthSlider); add(driftSlider);
    add(lfoWaveSeg); add(lfoTrigSeg); add(lfoScope);
    add(lfoRateSlider); add(lfoDelaySlider);
    add(lfoPitchSlider); add(lfoPwmSlider); add(lfoCutSlider); add(lfoVcaSlider);

    add(fxTabSeg); add(choModeSeg); add(choRateSlider); add(choDepthSlider); add(choMixSlider);
    add(dlyTimeSlider); add(dlyFbSlider); add(dlyDampSlider); add(dlyMixSlider);
    add(revTypeSeg); add(revSizeSlider); add(revDampSlider); add(revMixSlider);

    add(eqOnBtn); add(rtaEqDisplay);
    add(eqLowKnob); add(eqMidKnob); add(eqMidFreqKnob); add(eqHighKnob);

    updateFxTabVisibility();
  }

  void updateFxTabVisibility() {
    const bool isCho = (fxTab == 0);
    const bool isDly = (fxTab == 1);
    const bool isRev = (fxTab == 2);
    choModeSeg.setVisible(isCho);
    choRateSlider.setVisible(isCho);
    choDepthSlider.setVisible(isCho);
    choMixSlider.setVisible(isCho);

    dlyTimeSlider.setVisible(isDly);
    dlyFbSlider.setVisible(isDly);
    dlyDampSlider.setVisible(isDly);
    dlyMixSlider.setVisible(isDly);

    revTypeSeg.setVisible(isRev);
    revSizeSlider.setVisible(isRev);
    revDampSlider.setVisible(isRev);
    revMixSlider.setVisible(isRev);
  }

  void layoutSources() {
    auto inner = sourcesRect.reduced(10, 6);
    inner.removeFromTop(16); // SOURCES zone title
    const int colGap = 12;
    const int colW = (inner.getWidth() - colGap * 2) / 3;
    srcCol1 = inner.removeFromLeft(colW);
    inner.removeFromLeft(colGap);
    srcCol2 = inner.removeFromLeft(colW);
    inner.removeFromLeft(colGap);
    srcCol3 = inner;

    // OSC 1
    {
      auto c = srcCol1;
      auto r1 = c.removeFromTop(20);
      o1OctSeg.setBounds(r1.removeFromRight(124));
      o1HeaderRect = r1;
      c.removeFromTop(4);

      auto r2 = c.removeFromTop(22);
      o1WaveSeg.setBounds(r2.removeFromLeft(156));
      r2.removeFromLeft(6);
      o1WtBadgeRect = r2.withWidth(juce::jmin(92, r2.getWidth()));
      o1WtPrev.setBounds(o1WtBadgeRect.getX() + 1, o1WtBadgeRect.getY() + 2, 16, o1WtBadgeRect.getHeight() - 4);
      o1WtNext.setBounds(o1WtBadgeRect.getRight() - 17, o1WtBadgeRect.getY() + 2, 16, o1WtBadgeRect.getHeight() - 4);
      c.removeFromTop(5);

      o1LvlPan.setBounds(c.removeFromTop(26));
      c.removeFromTop(4);

      auto r4 = c.removeFromTop(juce::jmin(28, c.getHeight()));
      const int hw = (r4.getWidth() - 8) / 2;
      o1Morph.setBounds(r4.removeFromLeft(hw));
      r4.removeFromLeft(8);
      o1Fine.setBounds(r4);
    }

    // OSC 2
    {
      auto c = srcCol2;
      auto r1 = c.removeFromTop(20);
      o2OctSeg.setBounds(r1.removeFromRight(124));
      o2HeaderRect = r1;
      c.removeFromTop(4);

      auto r2 = c.removeFromTop(22);
      o2WaveSeg.setBounds(r2.removeFromLeft(156));
      r2.removeFromLeft(6);
      o2WtBadgeRect = r2.withWidth(juce::jmin(92, r2.getWidth()));
      o2WtPrev.setBounds(o2WtBadgeRect.getX() + 1, o2WtBadgeRect.getY() + 2, 16, o2WtBadgeRect.getHeight() - 4);
      o2WtNext.setBounds(o2WtBadgeRect.getRight() - 17, o2WtBadgeRect.getY() + 2, 16, o2WtBadgeRect.getHeight() - 4);
      c.removeFromTop(5);

      o2LvlPan.setBounds(c.removeFromTop(26));
      c.removeFromTop(4);

      auto r4 = c.removeFromTop(juce::jmin(28, c.getHeight()));
      o2Semi.setBounds(r4.removeFromLeft(84));
      r4.removeFromLeft(8);
      o2Fine.setBounds(r4);
    }

    // SUB · NOISE · PWM
    {
      auto c = srcCol3;
      auto r1 = c.removeFromTop(20);
      subModeSeg.setBounds(r1.removeFromRight(114));
      subHeaderRect = r1;
      c.removeFromTop(4);

      auto r2 = c.removeFromTop(20);
      pwmSrcSeg.setBounds(r2.removeFromRight(156));
      pwmSrcLblRect = r2;
      c.removeFromTop(5);

      auto r3 = c.removeFromTop(26);
      const int hw = (r3.getWidth() - 8) / 2;
      subLvl.setBounds(r3.removeFromLeft(hw));
      r3.removeFromLeft(8);
      noiseLvl.setBounds(r3);
      c.removeFromTop(4);

      auto r4 = c.removeFromTop(juce::jmin(28, c.getHeight()));
      const int pw = (r4.getWidth() - 8) / 2;
      pwmAmt.setBounds(r4.removeFromLeft(pw));
      r4.removeFromLeft(8);
      pwmRt.setBounds(r4);
    }
  }

  void layoutFilterEnv() {
    auto inner = filterEnvRect.reduced(10, 6);
    inner.removeFromTop(16); // FILTER & ENVELOPE title
    const int colGap = 14;
    const int halfW = (inner.getWidth() - colGap) / 2;
    feLeftCol = inner.removeFromLeft(halfW);
    inner.removeFromLeft(colGap);
    feRightCol = inner;

    // Left: Envelope tabs + readout, then 5/12 graph + 7/12 faders
    {
      auto c = feLeftCol;
      auto top = c.removeFromTop(22);
      envTabSeg.setBounds(top.removeFromLeft(174));
      envReadoutRect = top;
      c.removeFromTop(6);

      const int graphW = (int)(c.getWidth() * 0.43f);
      envDisplay.setBounds(c.removeFromLeft(graphW));
      c.removeFromLeft(8);
      envFaderBoxRect = c;
      auto fb = c.reduced(6, 5);
      const int fw = fb.getWidth() / 4;
      envA.setBounds(fb.removeFromLeft(fw));
      envD.setBounds(fb.removeFromLeft(fw));
      envS.setBounds(fb.removeFromLeft(fw));
      envR.setBounds(fb);
    }

    // Right: VCF Filter 3 hero knobs + HPF / Tracking / VCA 2x2
    {
      auto c = feRightCol;
      auto top = c.removeFromTop(20);
      polSeg.setBounds(top.removeFromRight(42));
      top.removeFromRight(5);
      slopeSeg.setBounds(top.removeFromRight(78));
      vcfHeaderRect = top;
      c.removeFromTop(4);

      const int dialH = juce::jlimit(72, 92, (int)(c.getHeight() * 0.50f));
      auto dialRow = c.removeFromTop(dialH);
      const int dw = dialRow.getWidth() / 3;
      cutoffKnob.setBounds(dialRow.removeFromLeft(dw));
      resoKnob.setBounds(dialRow.removeFromLeft(dw));
      envAmtKnob.setBounds(dialRow);

      c.removeFromTop(9);
      auto subTop = c.removeFromTop(20);
      vcaModeSeg.setBounds(subTop.removeFromRight(74));
      subTop.removeFromRight(5);
      envSrcSeg.setBounds(subTop.removeFromRight(80));
      hpfHeaderRect = subTop;
      c.removeFromTop(4);

      const int rowH = juce::jmin(27, (c.getHeight() - 4) / 2);
      auto r1 = c.removeFromTop(rowH);
      const int hw = (r1.getWidth() - 10) / 2;
      hpfSlider.setBounds(r1.removeFromLeft(hw));
      r1.removeFromLeft(10);
      vcfVelSlider.setBounds(r1);
      c.removeFromTop(4);

      auto r2 = c.removeFromTop(rowH);
      kybdSlider.setBounds(r2.removeFromLeft(hw));
      r2.removeFromLeft(10);
      vcaVelSlider.setBounds(r2);
    }
  }

  void layoutModulation() {
    auto inner = modRect.reduced(10, 6);
    inner.removeFromTop(16);
    const int colGap = 12;
    const int halfW = (inner.getWidth() - colGap) / 2;
    modLeftCol = inner.removeFromLeft(halfW);
    inner.removeFromLeft(colGap);
    modRightCol = inner;

    // VOICE
    {
      auto c = modLeftCol;
      voiceHeaderRect = c.removeFromTop(16);
      c.removeFromTop(4);

      auto r1 = c.removeFromTop(20);
      assignSeg.setBounds(r1.removeFromRight(120));
      assignLblRect = r1;
      c.removeFromTop(4);

      auto r2 = c.removeFromTop(20);
      unisonSeg.setBounds(r2.removeFromRight(108));
      unisonLblRect = r2;
      c.removeFromTop(4);

      auto r3 = c.removeFromTop(20);
      portaSeg.setBounds(r3.removeFromRight(92));
      portaLblRect = r3;
      c.removeFromTop(5);

      auto r4 = c.removeFromTop(27);
      bendStepper.setBounds(r4.removeFromRight(72));
      r4.removeFromRight(8);
      glideSlider.setBounds(r4);
      c.removeFromTop(5);

      auto r5 = c.removeFromTop(juce::jmin(28, c.getHeight()));
      const int w3 = (r5.getWidth() - 12) / 3;
      detuneSlider.setBounds(r5.removeFromLeft(w3));
      r5.removeFromLeft(6);
      widthSlider.setBounds(r5.removeFromLeft(w3));
      r5.removeFromLeft(6);
      driftSlider.setBounds(r5);
    }

    // LFO
    {
      auto c = modRightCol;
      auto r1 = c.removeFromTop(20);
      lfoTrigSeg.setBounds(r1.removeFromRight(70));
      r1.removeFromRight(6);
      lfoWaveSeg.setBounds(r1.removeFromRight(104));
      lfoHeaderRect = r1;
      c.removeFromTop(4);

      lfoScope.setBounds(c.removeFromTop(26));
      c.removeFromTop(4);

      auto r2 = c.removeFromTop(26);
      const int hw = (r2.getWidth() - 8) / 2;
      lfoRateSlider.setBounds(r2.removeFromLeft(hw));
      r2.removeFromLeft(8);
      lfoDelaySlider.setBounds(r2);
      c.removeFromTop(6);

      auto r3 = c.removeFromTop(26);
      lfoPitchSlider.setBounds(r3.removeFromLeft(hw));
      r3.removeFromLeft(8);
      lfoPwmSlider.setBounds(r3);
      c.removeFromTop(4);

      auto r4 = c.removeFromTop(juce::jmin(26, c.getHeight()));
      lfoCutSlider.setBounds(r4.removeFromLeft(hw));
      r4.removeFromLeft(8);
      lfoVcaSlider.setBounds(r4);
    }
  }

  void layoutEffects() {
    auto inner = fxRect.reduced(10, 6);
    inner.removeFromTop(16);
    const int colGap = 12;
    const int halfW = (inner.getWidth() - colGap) / 2;
    fxLeftCol = inner.removeFromLeft(halfW);
    inner.removeFromLeft(colGap);
    fxRightCol = inner;

    // STAGE FX
    {
      auto c = fxLeftCol;
      auto r1 = c.removeFromTop(20);
      fxTabSeg.setBounds(r1.removeFromRight(146));
      stageFxHeaderRect = r1;
      c.removeFromTop(6);

      if (fxTab == 0) {
        auto mRow = c.removeFromTop(20);
        choModeSeg.setBounds(mRow.removeFromRight(156));
        fxModeLblRect = mRow;
        c.removeFromTop(6);
        choRateSlider.setBounds(c.removeFromTop(27));
        c.removeFromTop(5);
        choDepthSlider.setBounds(c.removeFromTop(27));
        c.removeFromTop(5);
        choMixSlider.setBounds(c.removeFromTop(27));
      } else if (fxTab == 1) {
        fxModeLblRect = {};
        dlyTimeSlider.setBounds(c.removeFromTop(27));
        c.removeFromTop(5);
        dlyFbSlider.setBounds(c.removeFromTop(27));
        c.removeFromTop(5);
        dlyDampSlider.setBounds(c.removeFromTop(27));
        c.removeFromTop(5);
        dlyMixSlider.setBounds(c.removeFromTop(27));
      } else {
        auto mRow = c.removeFromTop(20);
        revTypeSeg.setBounds(mRow.removeFromRight(138));
        fxModeLblRect = mRow;
        c.removeFromTop(6);
        revSizeSlider.setBounds(c.removeFromTop(27));
        c.removeFromTop(5);
        revDampSlider.setBounds(c.removeFromTop(27));
        c.removeFromTop(5);
        revMixSlider.setBounds(c.removeFromTop(27));
      }
    }

    // 3-BAND EQ + RTA POST
    {
      auto c = fxRightCol;
      auto r1 = c.removeFromTop(20);
      eqOnBtn.setBounds(r1.removeFromRight(36));
      r1.removeFromRight(5);
      rtaBadgeRect = r1.removeFromRight(56).reduced(0, 2);
      eqHeaderRect = r1;
      c.removeFromTop(5);

      const int eqH = juce::jlimit(52, 72, c.getHeight() - 62);
      rtaEqDisplay.setBounds(c.removeFromTop(eqH));
      c.removeFromTop(5);

      const int kw = c.getWidth() / 4;
      eqLowKnob.setBounds(c.removeFromLeft(kw));
      eqMidKnob.setBounds(c.removeFromLeft(kw));
      eqMidFreqKnob.setBounds(c.removeFromLeft(kw));
      eqHighKnob.setBounds(c);
    }
  }

  FanfareSynthProcessor &proc;
  SynthTelemetrySink &sink;
  bool editingFilterEnv = false;
  int fxTab = 0;

  // Displays
  HairsprayEnvelopeDisplay envDisplay;
  HairsprayLfoScope lfoScope;
  HairsprayRtaEqDisplay rtaEqDisplay;

  // Sources
  HairspraySegmentedControl o1OctSeg, o1WaveSeg, o2OctSeg, o2WaveSeg, subModeSeg, pwmSrcSeg;
  juce::TextButton o1WtPrev, o1WtNext, o2WtPrev, o2WtNext;
  HairsprayOscLevelPanRow o1LvlPan, o2LvlPan;
  HairsprayParamSlider o1Morph, o1Fine, subLvl, noiseLvl, pwmAmt, pwmRt;
  HairspraySemiStepper o2Semi;
  HairsprayParamSlider o2Fine;

  // Filter & Envelope
  HairspraySegmentedControl envTabSeg, slopeSeg, polSeg, envSrcSeg, vcaModeSeg;
  HairsprayParamVerticalFader envA, envD, envS, envR;
  HairsprayParamKnob cutoffKnob, resoKnob, envAmtKnob;
  HairsprayParamSlider hpfSlider, vcfVelSlider, kybdSlider, vcaVelSlider;

  // Modulation
  HairspraySegmentedControl assignSeg, unisonSeg, portaSeg, lfoWaveSeg, lfoTrigSeg;
  HairspraySemiStepper bendStepper;
  HairsprayParamSlider glideSlider, detuneSlider, widthSlider, driftSlider;
  HairsprayParamSlider lfoRateSlider, lfoDelaySlider;
  HairsprayParamSlider lfoPitchSlider, lfoPwmSlider, lfoCutSlider, lfoVcaSlider;

  // Effects & EQ
  HairspraySegmentedControl fxTabSeg, choModeSeg, revTypeSeg;
  HairsprayParamSlider choRateSlider, choDepthSlider, choMixSlider;
  HairsprayParamSlider dlyTimeSlider, dlyFbSlider, dlyDampSlider, dlyMixSlider;
  HairsprayParamSlider revSizeSlider, revDampSlider, revMixSlider;
  juce::TextButton eqOnBtn;
  HairsprayParamKnob eqLowKnob, eqMidKnob, eqMidFreqKnob, eqHighKnob;

  // Layout rects
  juce::Rectangle<int> sourcesRect, filterEnvRect, modRect, fxRect;
  juce::Rectangle<int> srcCol1, srcCol2, srcCol3, feLeftCol, feRightCol;
  juce::Rectangle<int> modLeftCol, modRightCol, fxLeftCol, fxRightCol;
  juce::Rectangle<int> o1HeaderRect, o2HeaderRect, subHeaderRect;
  juce::Rectangle<int> o1WtBadgeRect, o2WtBadgeRect, pwmSrcLblRect;
  juce::Rectangle<int> envReadoutRect, envFaderBoxRect, vcfHeaderRect, hpfHeaderRect;
  juce::Rectangle<int> voiceHeaderRect, lfoHeaderRect, assignLblRect, unisonLblRect, portaLblRect;
  juce::Rectangle<int> stageFxHeaderRect, eqHeaderRect, fxModeLblRect, rtaBadgeRect;
};

} // namespace FanfareSynth::Ui
