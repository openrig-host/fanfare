#pragma once

#include <JuceHeader.h>
#include <array>
#include <cmath>
#include "../../BoutiqueLookAndFeel.h"
#include "../../I18n.h"
#include "../FanfareSynthProcessorImpl.h"
#include "../SynthParams.h"
#include "HairsprayUiPrimitives.h"

namespace FanfareSynth::Ui {

// Dual always-drawn Amp (amber) + Filter (blue) ADSR display with live playhead dot
class HairsprayEnvelopeDisplay : public juce::Component {
public:
  HairsprayEnvelopeDisplay(FanfareSynthProcessor &processor) : proc(processor) {}

  void setEditingFilterEnv(bool filterActive) {
    if (editingFilter != filterActive) {
      editingFilter = filterActive;
      repaint();
    }
  }

  void updateLiveTelemetry(float ampLevel, int ampStage,
                           float filtLevel, int filtStage) {
    const bool active = (ampStage != 0 || filtStage != 0);
    if (active || wasActive) {
      liveAmpLvl = ampLevel;
      liveAmpStage = ampStage;
      liveFiltLvl = filtLevel;
      liveFiltStage = filtStage;
      wasActive = active;
      repaint();
    }
  }

  void paint(juce::Graphics &g) override {
    const auto b = getLocalBounds().toFloat().reduced(0.5f);
    g.setColour(HairsprayStyle::kInsetBg);
    g.fillRoundedRectangle(b, 5.0f);

    // Subtle grid
    g.setColour(juce::Colour(0xFF1A1B22));
    for (int i = 1; i < 4; ++i) {
      const float gy = b.getY() + b.getHeight() * ((float)i / 4.0f);
      g.drawHorizontalLine((int)std::round(gy), b.getX() + 1.0f, b.getRight() - 1.0f);
      const float gx = b.getX() + b.getWidth() * ((float)i / 4.0f);
      g.drawVerticalLine((int)std::round(gx), b.getY() + 1.0f, b.getBottom() - 1.0f);
    }

    const auto ampGeom = computeGeom(ParamId::atk, ParamId::dec, ParamId::sus, ParamId::rel, b);
    const auto fltGeom = computeGeom(ParamId::fatk, ParamId::fdec, ParamId::fsus, ParamId::frel, b);

    const auto &ghost = editingFilter ? ampGeom : fltGeom;
    const auto &active = editingFilter ? fltGeom : ampGeom;
    const juce::Colour ghostCol = editingFilter ? HairsprayStyle::kAmber : HairsprayStyle::kBlue;
    const juce::Colour actCol = editingFilter ? HairsprayStyle::kBlue : HairsprayStyle::kAmber;

    // Ghost curve (dashed)
    {
      auto gp = makeCurvePath(ghost);
      juce::Path dashed;
      const float dashes[2] = {4.0f, 4.0f};
      juce::PathStrokeType(1.4f).createDashedStroke(dashed, gp, dashes, 2);
      g.setColour(ghostCol.withAlpha(0.50f));
      g.fillPath(dashed);
    }

    // Active curve fill + stroke
    {
      auto ap = makeCurvePath(active);
      auto fillPath = ap;
      fillPath.lineTo(active.xR, active.yB);
      fillPath.lineTo(active.x0, active.yB);
      fillPath.closeSubPath();
      g.setColour(actCol.withAlpha(0.16f));
      g.fillPath(fillPath);

      g.setColour(actCol);
      g.strokePath(ap, juce::PathStrokeType(2.2f, juce::PathStrokeType::curved,
                                            juce::PathStrokeType::rounded));
    }

    // Live playhead dot when a voice is sounding
    const int st = editingFilter ? liveFiltStage : liveAmpStage;
    const float lvl = editingFilter ? liveFiltLvl : liveAmpLvl;
    if (st > 0) {
      float px = active.x0;
      float py = active.yB - lvl * (active.yB - active.yT);
      if (st == 1) { // Attack
        px = juce::jmap(lvl, 0.0f, 1.0f, active.x0, active.xA);
      } else if (st == 2) { // Decay / Sustain
        const float sNorm = proc.getParam(editingFilter ? ParamId::fsus : ParamId::sus);
        const float frac = (1.0f - sNorm > 0.01f)
                               ? juce::jlimit(0.0f, 1.0f, (1.0f - lvl) / (1.0f - sNorm))
                               : 1.0f;
        px = juce::jmap(frac, 0.0f, 1.0f, active.xA, active.xD + (active.xS - active.xD) * 0.5f);
      } else { // Release
        const float sNorm = juce::jmax(0.02f, proc.getParam(editingFilter ? ParamId::fsus : ParamId::sus));
        const float frac = juce::jlimit(0.0f, 1.0f, 1.0f - (lvl / sNorm));
        px = juce::jmap(frac, 0.0f, 1.0f, active.xS, active.xR);
      }
      g.setColour(juce::Colours::white.withAlpha(0.18f));
      g.drawVerticalLine((int)std::round(px), b.getY() + 2.0f, b.getBottom() - 2.0f);
      g.setColour(editingFilter ? juce::Colour(0xFFCFE6FF) : juce::Colour(0xFFFFD2A6));
      g.fillEllipse(px - 3.8f, py - 3.8f, 7.6f, 7.6f);
    }

    // Compact visual swatch legend using already-translated AMP ENV / FILTER ENV keys
    {
      const float ly = b.getBottom() - 9.0f;
      float lx = b.getX() + 7.0f;
      auto drawSwatch = [&](const juce::String &lbl, juce::Colour col, bool isSolid) {
        if (isSolid) {
          g.setColour(col);
          g.drawLine(lx, ly, lx + 12.0f, ly, 2.0f);
        } else {
          g.setColour(col.withAlpha(0.75f));
          g.drawLine(lx, ly, lx + 4.5f, ly, 1.5f);
          g.drawLine(lx + 7.5f, ly, lx + 12.0f, ly, 1.5f);
        }
        lx += 15.0f;
        g.setColour(juce::Colour(0xFF7D7A74));
        g.setFont(BoutiqueLookAndFeel::condensedFont(8.5f, 0.04f));
        const int tw = (int)std::ceil(g.getCurrentFont().getStringWidthFloat(lbl)) + 2;
        g.drawText(lbl, (int)lx, (int)(ly - 6.0f), tw, 12, juce::Justification::centredLeft, false);
        lx += (float)tw + 8.0f;
      };
      drawSwatch(TR("AMP ENV"), HairsprayStyle::kAmber, !editingFilter);
      drawSwatch(TR("FILTER ENV"), HairsprayStyle::kBlue, editingFilter);
    }

    g.setColour(juce::Colour(0xFF23242C));
    g.drawRoundedRectangle(b, 5.0f, 1.0f);
  }

private:
  struct EnvGeom {
    float x0 = 0, xA = 0, xD = 0, xS = 0, xR = 0;
    float yT = 0, yS = 0, yB = 0;
  };

  EnvGeom computeGeom(int pA, int pD, int pS, int pR,
                      juce::Rectangle<float> b) const {
    const auto &defs = paramDefs();
    const float nA = valueToNormalized(defs[(size_t)pA], proc.getParam(pA));
    const float nD = valueToNormalized(defs[(size_t)pD], proc.getParam(pD));
    const float nS = juce::jlimit(0.0f, 1.0f, proc.getParam(pS));
    const float nR = valueToNormalized(defs[(size_t)pR], proc.getParam(pR));

    const float padX = 8.0f;
    const float availW = juce::jmax(20.0f, b.getWidth() - padX * 2.0f);
    EnvGeom g;
    g.x0 = b.getX() + padX;
    g.yT = b.getY() + 10.0f;
    g.yB = b.getBottom() - 18.0f;
    g.yS = g.yB - nS * (g.yB - g.yT);
    g.xA = g.x0 + 4.0f + nA * (availW * 0.28f);
    g.xD = g.xA + 4.0f + nD * (availW * 0.26f);
    g.xS = juce::jmin(b.getRight() - padX - 18.0f, g.xD + availW * 0.22f);
    g.xR = juce::jmin(b.getRight() - padX, g.xS + 4.0f + nR * (availW * 0.24f));
    return g;
  }

  static juce::Path makeCurvePath(const EnvGeom &g) {
    juce::Path p;
    p.startNewSubPath(g.x0, g.yB);
    p.lineTo(g.xA, g.yT);
    p.lineTo(g.xD, g.yS);
    p.lineTo(g.xS, g.yS);
    p.lineTo(g.xR, g.yB);
    return p;
  }

  FanfareSynthProcessor &proc;
  bool editingFilter = false;
  float liveAmpLvl = 0.0f;
  float liveFiltLvl = 0.0f;
  int liveAmpStage = 0;
  int liveFiltStage = 0;
  bool wasActive = false;
};

// Compact 28px live pulsing LFO waveform trace + moving blue dot
class HairsprayLfoScope : public juce::Component {
public:
  HairsprayLfoScope(FanfareSynthProcessor &processor) : proc(processor) {}

  void tick(float phaseNorm, float lfoVal) {
    phase = phaseNorm;
    value = lfoVal;
    repaint();
  }

  void paint(juce::Graphics &g) override {
    const auto b = getLocalBounds().toFloat().reduced(0.5f);
    g.setColour(HairsprayStyle::kInsetBg);
    g.fillRoundedRectangle(b, 4.0f);

    const float cy = b.getCentreY();
    const float amp = (b.getHeight() - 8.0f) * 0.5f;
    g.setColour(juce::Colour(0xFF1F2028));
    g.drawHorizontalLine((int)std::round(cy), b.getX() + 1.0f, b.getRight() - 1.0f);

    const int wave = (int)std::lround(proc.getParam(ParamId::lfoWave));
    static constexpr float kShSteps[8] = {0.6f, -0.4f, 0.9f, -0.8f, 0.2f, -0.1f, 0.7f, -0.6f};

    juce::Path trace;
    const int steps = 96;
    for (int i = 0; i <= steps; ++i) {
      const float t = (float)i / (float)steps;
      const float ph = std::fmod(t * 2.0f, 1.0f);
      float y = 0.0f;
      switch (wave) {
      case 0: y = (ph < 0.5f) ? (4.0f * ph - 1.0f) : (3.0f - 4.0f * ph); break;
      case 1: y = (ph < 0.5f) ? 1.0f : -1.0f; break;
      case 2: y = kShSteps[(i * 8 / steps) & 7]; break;
      default: y = std::sin(ph * juce::MathConstants<float>::twoPi); break;
      }
      const float px = b.getX() + 2.0f + t * (b.getWidth() - 4.0f);
      const float py = cy - y * amp;
      if (i == 0)
        trace.startNewSubPath(px, py);
      else
        trace.lineTo(px, py);
    }

    g.setColour(HairsprayStyle::kBlue);
    g.strokePath(trace, juce::PathStrokeType(1.35f, juce::PathStrokeType::curved,
                                             juce::PathStrokeType::rounded));

    const float dotX = b.getX() + 2.0f + (phase * 0.5f) * (b.getWidth() - 4.0f);
    const float dotY = cy - juce::jlimit(-1.0f, 1.0f, value) * amp;
    g.setColour(juce::Colour(0xFFA9D4FF));
    g.fillEllipse(dotX - 2.8f, dotY - 2.8f, 5.6f, 5.6f);

    g.setColour(juce::Colour(0xFF23242C));
    g.drawRoundedRectangle(b, 4.0f, 1.0f);
  }

private:
  FanfareSynthProcessor &proc;
  float phase = 0.0f;
  float value = 0.0f;
};

// Live FFT RTA POST spectrum analyzer + draggable 3-Band EQ curve matching Quadra Edit
class HairsprayRtaEqDisplay : public juce::Component {
public:
  HairsprayRtaEqDisplay(FanfareSynthProcessor &processor,
                        SynthTelemetrySink &telemetry)
      : proc(processor), sink(telemetry),
        fft(FanfareSynthProcessor::kRtaFftOrder),
        window(FanfareSynthProcessor::kRtaFftSize,
               juce::dsp::WindowingFunction<float>::hann) {
    rtaSmoothed.fill(-80.0f);
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
  }

  void tickRta() {
    std::array<float, FanfareSynthProcessor::kRtaFftSize> samples{};
    proc.copyRtaSamples(samples.data());
    window.multiplyWithWindowingTable(samples.data(), samples.size());
    fftData.fill(0.0f);
    std::copy(samples.begin(), samples.end(), fftData.begin());
    fft.performFrequencyOnlyForwardTransform(fftData.data());

    const int numBins = FanfareSynthProcessor::kRtaFftSize / 2;
    const float scale = 2.0f / (float)FanfareSynthProcessor::kRtaFftSize;
    for (int i = 0; i < numBins; ++i) {
      const float mag = fftData[(size_t)i] * scale;
      const float db = juce::Decibels::gainToDecibels(mag, -80.0f);
      const float prev = rtaSmoothed[(size_t)i];
      rtaSmoothed[(size_t)i] = (db > prev) ? (prev * 0.45f + db * 0.55f)
                                           : (prev * 0.84f + db * 0.16f);
    }
    repaint();
  }

  void paint(juce::Graphics &g) override {
    const auto r = getLocalBounds().toFloat().reduced(0.5f);
    g.setColour(juce::Colour(0xFF070A0F));
    g.fillRoundedRectangle(r, 4.5f);

    const float srHz = (float)proc.getSampleRateHz();
    const float minF = 30.0f, maxF = 18000.0f;
    const float logRange = std::log10(maxF / minF);
    auto freqToX = [&](float hz) {
      const float norm = juce::jlimit(0.0f, 1.0f, std::log10(juce::jmax(minF, hz) / minF) / logRange);
      return r.getX() + norm * r.getWidth();
    };

    // Grid lines
    g.setColour(juce::Colour(0xFF16202E));
    g.drawHorizontalLine((int)std::round(r.getCentreY()), r.getX() + 1.0f, r.getRight() - 1.0f);
    for (float f : {100.0f, 1000.0f, 10000.0f})
      g.drawVerticalLine((int)std::round(freqToX(f)), r.getY() + 2.0f, r.getBottom() - 2.0f);

    // Live FFT RTA spectrum
    juce::Path rtaFill, rtaLine;
    const int numBins = FanfareSynthProcessor::kRtaFftSize / 2;
    bool started = false;
    for (int b = 1; b < numBins; ++b) {
      const float hz = (float)b * srHz / (float)FanfareSynthProcessor::kRtaFftSize;
      if (hz < minF || hz > maxF)
        continue;
      const float px = freqToX(hz);
      const float normY = juce::jlimit(0.0f, 1.0f, (rtaSmoothed[(size_t)b] + 72.0f) / 72.0f);
      const float py = r.getBottom() - 2.0f - normY * (r.getHeight() - 8.0f);
      if (!started) {
        rtaFill.startNewSubPath(px, r.getBottom() - 1.0f);
        rtaFill.lineTo(px, py);
        rtaLine.startNewSubPath(px, py);
        started = true;
      } else {
        rtaFill.lineTo(px, py);
        rtaLine.lineTo(px, py);
      }
    }
    if (started) {
      rtaFill.lineTo(r.getRight() - 1.0f, r.getBottom() - 1.0f);
      rtaFill.closeSubPath();
      juce::ColourGradient rtaGrad(juce::Colour(0x5238BDF8), r.getX(), r.getY(),
                                   juce::Colour(0x0638BDF8), r.getX(), r.getBottom(), false);
      g.setGradientFill(rtaGrad);
      g.fillPath(rtaFill);
      g.setColour(juce::Colour(0x9938BDF8));
      g.strokePath(rtaLine, juce::PathStrokeType(1.1f));
    }

    // 3-Band EQ curve + draggable nodes
    const bool eqEnabled = proc.getParam(ParamId::eqOn) > 0.5f;
    const float lowDb = proc.getParam(ParamId::eqLow);
    const float midDb = proc.getParam(ParamId::eqMid);
    const float midHz = proc.getParam(ParamId::eqMidFreq);
    const float highDb = proc.getParam(ParamId::eqHigh);

    const float xLow = freqToX(100.0f);
    const float xMid = freqToX(midHz);
    const float xHigh = freqToX(5500.0f);

    auto evalDb = [&](float x) {
      const float nx = (x - r.getX()) / juce::jmax(1.0f, r.getWidth());
      const float nL = (xLow - r.getX()) / juce::jmax(1.0f, r.getWidth());
      const float nM = (xMid - r.getX()) / juce::jmax(1.0f, r.getWidth());
      const float nH = (xHigh - r.getX()) / juce::jmax(1.0f, r.getWidth());
      const float l = lowDb / (1.0f + std::exp((nx - nL) / 0.055f));
      const float m = midDb * std::exp(-std::pow((nx - nM) / 0.11f, 2.0f));
      const float h = highDb / (1.0f + std::exp(-(nx - nH) / 0.055f));
      return l + m + h;
    };
    auto dbToY = [&](float db) {
      return r.getCentreY() - (db / 14.0f) * (r.getHeight() * 0.44f);
    };

    juce::Path curve;
    const int nPts = 72;
    for (int i = 0; i <= nPts; ++i) {
      const float px = r.getX() + ((float)i / (float)nPts) * r.getWidth();
      const float py = dbToY(eqEnabled ? evalDb(px) : 0.0f);
      if (i == 0)
        curve.startNewSubPath(px, py);
      else
        curve.lineTo(px, py);
    }
    g.setColour(eqEnabled ? HairsprayStyle::kAmber : juce::Colour(0xFF5A5B64));
    g.strokePath(curve, juce::PathStrokeType(1.8f, juce::PathStrokeType::curved,
                                             juce::PathStrokeType::rounded));

    const std::array<juce::Point<float>, 3> nodes = {
        juce::Point<float>(xLow, dbToY(eqEnabled ? lowDb : 0.0f)),
        juce::Point<float>(xMid, dbToY(eqEnabled ? midDb : 0.0f)),
        juce::Point<float>(xHigh, dbToY(eqEnabled ? highDb : 0.0f))};
    for (int i = 0; i < 3; ++i) {
      const bool active = (dragNode == i);
      g.setColour(active ? juce::Colours::white : HairsprayStyle::kAmberSoft);
      g.fillEllipse(nodes[(size_t)i].x - (active ? 4.2f : 3.2f),
                    nodes[(size_t)i].y - (active ? 4.2f : 3.2f),
                    active ? 8.4f : 6.4f, active ? 8.4f : 6.4f);
    }

    // Frequency labels
    g.setColour(juce::Colour(0x8864748B));
    g.setFont(BoutiqueLookAndFeel::monoFont(8.0f));
    g.drawText("100", (int)freqToX(100.0f) - 10, (int)r.getBottom() - 11, 22, 10, juce::Justification::centred);
    g.drawText("1k", (int)freqToX(1000.0f) - 10, (int)r.getBottom() - 11, 20, 10, juce::Justification::centred);
    g.drawText("10k", (int)freqToX(10000.0f) - 12, (int)r.getBottom() - 11, 24, 10, juce::Justification::centred);

    g.setColour(juce::Colour(0xFF23242C));
    g.drawRoundedRectangle(r, 4.5f, 1.0f);
  }

  void mouseDown(const juce::MouseEvent &e) override {
    const auto r = getLocalBounds().toFloat().reduced(0.5f);
    const float xNorm = juce::jlimit(0.0f, 1.0f, (e.position.x - r.getX()) / juce::jmax(1.0f, r.getWidth()));
    dragNode = (xNorm < 0.30f) ? 0 : (xNorm > 0.70f ? 2 : 1);
    applyDrag(e.position);
  }
  void mouseDrag(const juce::MouseEvent &e) override {
    if (dragNode >= 0)
      applyDrag(e.position);
  }
  void mouseUp(const juce::MouseEvent &) override {
    dragNode = -1;
    repaint();
  }
  void mouseDoubleClick(const juce::MouseEvent &) override {
    proc.setParam(ParamId::eqLow, 0.0f, true);
    proc.setParam(ParamId::eqMid, 0.0f, true);
    proc.setParam(ParamId::eqHigh, 0.0f, true);
    sink.handleParamEdited(ParamId::eqMid);
    repaint();
  }

private:
  void applyDrag(juce::Point<float> pt) {
    const auto r = getLocalBounds().toFloat().reduced(0.5f);
    const float db = juce::jlimit(
        -12.0f, 12.0f,
        (r.getCentreY() - pt.y) / juce::jmax(1.0f, r.getHeight() * 0.44f) * 14.0f);
    if (dragNode == 0) {
      proc.setParam(ParamId::eqLow, db, true);
      sink.handleParamEdited(ParamId::eqLow);
    } else if (dragNode == 1) {
      const float nx = juce::jlimit(0.0f, 1.0f, (pt.x - r.getX()) / juce::jmax(1.0f, r.getWidth()));
      const float hz = juce::jlimit(200.0f, 6000.0f, 30.0f * std::pow(18000.0f / 30.0f, nx));
      proc.setParam(ParamId::eqMid, db, true);
      proc.setParam(ParamId::eqMidFreq, hz, true);
      sink.handleParamEdited(ParamId::eqMid);
    } else if (dragNode == 2) {
      proc.setParam(ParamId::eqHigh, db, true);
      sink.handleParamEdited(ParamId::eqHigh);
    }
    repaint();
  }

  FanfareSynthProcessor &proc;
  SynthTelemetrySink &sink;
  juce::dsp::FFT fft;
  juce::dsp::WindowingFunction<float> window;
  std::array<float, FanfareSynthProcessor::kRtaFftSize * 2> fftData{};
  std::array<float, FanfareSynthProcessor::kRtaFftSize / 2> rtaSmoothed{};
  int dragNode = -1;
};

} // namespace FanfareSynth::Ui
