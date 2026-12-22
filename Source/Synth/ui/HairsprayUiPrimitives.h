#pragma once

#include <JuceHeader.h>
#include <cmath>
#include <functional>
#include <vector>
#include "../../BoutiqueLookAndFeel.h"
#include "../../I18n.h"
#include "../../ThemeManager.h"
#include "../FanfareSynthProcessorImpl.h"
#include "../SynthParams.h"
#include "SynthControlCallbacks.h"

namespace FanfareSynth::Ui {

namespace HairsprayStyle {
inline const juce::Colour kAmber{0xFFE87A24};
inline const juce::Colour kAmberSoft{0xFFFFC387};
inline const juce::Colour kCyan{0xFF4EC4D4};
inline const juce::Colour kBlue{0xFF6FB3FF};
inline const juce::Colour kZoneBg{0xE80F0F12};
inline const juce::Colour kFocusBg{0xEE111014};
inline const juce::Colour kInsetBg{0xFF09090C};
inline const juce::Colour kZoneBorder{0xFF282932};
inline const juce::Colour kDivider{0xFF22232B};
inline const juce::Colour kTextBright{0xFFF3EFE8};
inline const juce::Colour kTextDim{0xFF9E9B95};
inline const juce::Colour kTextMuted{0xFF7D7A74};
inline const juce::Colour kBtnBg{0xFF1B1B20};
inline const juce::Colour kBtnBorder{0xFF34343E};
inline const juce::Colour kPowerRed{0xFFD94148};

inline void paintZoneCard(juce::Graphics &g, juce::Rectangle<float> r,
                          const juce::String &title, bool focused = false) {
  g.setColour(focused ? kFocusBg : kZoneBg);
  g.fillRoundedRectangle(r, 7.0f);
  g.setColour(focused ? kAmber.withAlpha(0.68f) : kZoneBorder);
  g.drawRoundedRectangle(r.reduced(0.5f), 7.0f, focused ? 1.25f : 1.0f);
  if (title.isNotEmpty()) {
    g.setColour(focused ? kAmber : kTextMuted);
    g.setFont(BoutiqueLookAndFeel::condensedFont(10.5f, 0.12f));
    g.drawText(title, (int)r.getX() + 10, (int)r.getY() + 5,
               (int)r.getWidth() - 20, 14, juce::Justification::centredLeft,
               true);
  }
}

inline juce::Path makeWaveIcon(int shapeIdx, juce::Rectangle<float> b) {
  juce::Path p;
  const float x = b.getX(), y = b.getY(), w = b.getWidth(), h = b.getHeight();
  const float top = y + 1.0f, bot = y + h - 1.0f, mid = y + h * 0.5f;
  switch (shapeIdx) {
  case 0: // Saw
    p.startNewSubPath(x, bot);
    p.lineTo(x + w * 0.5f, top);
    p.lineTo(x + w * 0.5f, bot);
    p.lineTo(x + w, top);
    break;
  case 1: // Pulse / Square
    p.startNewSubPath(x, bot);
    p.lineTo(x, top);
    p.lineTo(x + w * 0.48f, top);
    p.lineTo(x + w * 0.48f, bot);
    p.lineTo(x + w, bot);
    p.lineTo(x + w, top);
    break;
  case 2: // Triangle
    p.startNewSubPath(x, mid);
    p.lineTo(x + w * 0.25f, top);
    p.lineTo(x + w * 0.75f, bot);
    p.lineTo(x + w, mid);
    break;
  case 3: // Saw + Pulse
    p.startNewSubPath(x, bot);
    p.lineTo(x + w * 0.35f, top + 1.0f);
    p.lineTo(x + w * 0.35f, bot);
    p.lineTo(x + w * 0.65f, bot);
    p.lineTo(x + w * 0.65f, top);
    p.lineTo(x + w, top);
    break;
  case 4: // Wavetable / Sine-wave
    p.startNewSubPath(x, mid);
    p.cubicTo(x + w * 0.22f, top - 1.5f, x + w * 0.32f, top - 1.5f,
              x + w * 0.5f, mid);
    p.cubicTo(x + w * 0.68f, bot + 1.5f, x + w * 0.78f, bot + 1.5f, x + w,
              mid);
    break;
  case 5: // Sample & Hold
    p.startNewSubPath(x, y + h * 0.7f);
    p.lineTo(x + w * 0.26f, y + h * 0.7f);
    p.lineTo(x + w * 0.26f, y + h * 0.2f);
    p.lineTo(x + w * 0.52f, y + h * 0.2f);
    p.lineTo(x + w * 0.52f, y + h * 0.85f);
    p.lineTo(x + w * 0.78f, y + h * 0.85f);
    p.lineTo(x + w * 0.78f, y + h * 0.4f);
    p.lineTo(x + w, y + h * 0.4f);
    break;
  default:
    break;
  }
  return p;
}
} // namespace HairsprayStyle

// Compact segmented pill bar (supports text or vector wave icons)
class HairspraySegmentedControl : public juce::Component {
public:
  struct Option {
    int value = 0;
    juce::String label;
    int iconShape = -1; // >= 0 draws HairsprayStyle::makeWaveIcon
    juce::String tooltip;
  };

  std::function<void(int)> onChange;
  std::function<void()> onRightClick;

  void setOptions(std::vector<Option> opts, juce::Colour accent = HairsprayStyle::kAmber) {
    options = std::move(opts);
    accentCol = accent;
    repaint();
  }

  void setSelectedValue(int val) {
    if (selectedValue != val) {
      selectedValue = val;
      repaint();
    }
  }

  int getSelectedValue() const noexcept { return selectedValue; }

  void paint(juce::Graphics &g) override {
    if (options.empty())
      return;
    const auto b = getLocalBounds().toFloat().reduced(0.5f);
    g.setColour(juce::Colour(0xFF141418));
    g.fillRoundedRectangle(b, 4.0f);

    const float segW = b.getWidth() / (float)options.size();
    for (size_t i = 0; i < options.size(); ++i) {
      auto sr = juce::Rectangle<float>(b.getX() + (float)i * segW, b.getY(),
                                       segW, b.getHeight());
      const bool on = (options[i].value == selectedValue);
      const bool hov = ((int)i == hoveredIdx);
      if (on) {
        g.setColour(accentCol.withAlpha(0.24f));
        g.fillRect(sr.reduced(0.5f));
        g.setColour(accentCol);
        g.fillRect(sr.getX() + 1.0f, sr.getBottom() - 2.0f,
                   sr.getWidth() - 2.0f, 2.0f);
      } else if (hov) {
        g.setColour(juce::Colours::white.withAlpha(0.05f));
        g.fillRect(sr.reduced(0.5f));
      }

      if (i > 0) {
        g.setColour(juce::Colour(0xFF2A2A32));
        g.drawVerticalLine((int)std::round(sr.getX()), b.getY() + 1.0f,
                           b.getBottom() - 1.0f);
      }

      const juce::Colour fg =
          on ? HairsprayStyle::kAmberSoft
             : (hov ? HairsprayStyle::kTextBright : HairsprayStyle::kTextDim);
      g.setColour(fg);

      if (options[i].iconShape >= 0) {
        const bool hasText = options[i].label.isNotEmpty();
        const float iconW = 13.0f;
        const float iconH = 9.0f;
        if (hasText) {
          const float totalW = iconW + 18.0f;
          const float startX = sr.getCentreX() - totalW * 0.5f;
          auto iconR = juce::Rectangle<float>(startX, sr.getCentreY() - iconH * 0.5f,
                                              iconW, iconH);
          g.strokePath(HairsprayStyle::makeWaveIcon(options[i].iconShape, iconR),
                       juce::PathStrokeType(1.35f, juce::PathStrokeType::curved,
                                            juce::PathStrokeType::rounded));
          g.setFont(BoutiqueLookAndFeel::condensedFont(10.0f, 0.04f));
          g.drawText(options[i].label, (int)(startX + iconW + 2.0f),
                     (int)sr.getY(), 20, (int)sr.getHeight(),
                     juce::Justification::centredLeft, false);
        } else {
          auto iconR = sr.withSizeKeepingCentre(iconW, iconH);
          g.strokePath(HairsprayStyle::makeWaveIcon(options[i].iconShape, iconR),
                       juce::PathStrokeType(1.35f, juce::PathStrokeType::curved,
                                            juce::PathStrokeType::rounded));
        }
      } else {
        g.setFont(BoutiqueLookAndFeel::condensedFont(
            juce::jmin(11.0f, sr.getHeight() * 0.54f), 0.05f));
        g.drawFittedText(options[i].label, sr.toNearestInt().reduced(2, 0),
                         juce::Justification::centred, 1, 0.85f);
      }
    }

    g.setColour(juce::Colour(0xFF2E2E36));
    g.drawRoundedRectangle(b, 4.0f, 1.0f);
  }

  void mouseMove(const juce::MouseEvent &e) override {
    updateHover(e.x);
  }
  void mouseExit(const juce::MouseEvent &) override {
    hoveredIdx = -1;
    repaint();
  }
  void mouseDown(const juce::MouseEvent &e) override {
    if (e.mods.isPopupMenu()) {
      if (onRightClick)
        onRightClick();
      return;
    }
    if (options.empty())
      return;
    const int idx = juce::jlimit(
        0, (int)options.size() - 1,
        (int)((float)e.x / juce::jmax(1.0f, (float)getWidth()) *
              (float)options.size()));
    selectedValue = options[(size_t)idx].value;
    repaint();
    if (onChange)
      onChange(selectedValue);
  }

private:
  void updateHover(int mx) {
    if (options.empty())
      return;
    const int idx = juce::jlimit(
        0, (int)options.size() - 1,
        (int)((float)mx / juce::jmax(1.0f, (float)getWidth()) *
              (float)options.size()));
    if (idx != hoveredIdx) {
      hoveredIdx = idx;
      repaint();
    }
  }

  std::vector<Option> options;
  int selectedValue = 0;
  int hoveredIdx = -1;
  juce::Colour accentCol = HairsprayStyle::kAmber;
};

// Compact horizontal parameter slider with label, value readout, bipolar center tick, & MIDI Learn
class HairsprayParamSlider : public juce::Component {
public:
  HairsprayParamSlider(int paramIndex, FanfareSynthProcessor &processor,
                       SynthTelemetrySink &telemetry,
                       const juce::String &displayLabel,
                       juce::Colour fillColour = HairsprayStyle::kAmber)
      : paramIdx(paramIndex), proc(processor), sink(telemetry),
        labelText(displayLabel), fillCol(fillColour) {
    setMouseCursor(juce::MouseCursor::LeftRightResizeCursor);
    syncFromProcessor();
  }

  void setCustomAccent(juce::Colour c) {
    fillCol = c;
    repaint();
  }

  void setShowCcBadge(bool show) {
    showCc = show;
    repaint();
  }

  void syncFromProcessor() {
    const float v = proc.getParam(paramIdx);
    const auto &d = paramDefs()[(size_t)paramIdx];
    const float n = valueToNormalized(d, v);
    const int cc = proc.getCCForParamIndex(paramIdx);
    if (std::abs(n - normVal) > 1e-4f || cc != cachedCc) {
      normVal = n;
      cachedCc = cc;
      repaint();
    }
  }

  int getParamIndex() const noexcept { return paramIdx; }

  void paint(juce::Graphics &g) override {
    const auto &d = paramDefs()[(size_t)paramIdx];
    auto area = getLocalBounds();
    auto head = area.removeFromTop(13);

    g.setColour(HairsprayStyle::kTextDim);
    g.setFont(BoutiqueLookAndFeel::condensedFont(10.0f, 0.05f));
    const juce::String valStr = formatParamValue(d, proc.getParam(paramIdx), false);
    const int valW = juce::jmin(56, head.getWidth() / 2);
    auto valArea = head.removeFromRight(valW);
    if (showCc) {
      auto ccArea = head.removeFromRight(38).reduced(1, 0);
      const bool hasCc = cachedCc >= 0;
      g.setColour(hasCc ? juce::Colour(0xFF121C2A) : juce::Colours::transparentBlack);
      g.fillRoundedRectangle(ccArea.toFloat(), 2.5f);
      g.setColour(hasCc ? juce::Colour(0xFF2B4870) : juce::Colour(0xFF3A3A44));
      g.drawRoundedRectangle(ccArea.toFloat(), 2.5f, 0.8f);
      g.setColour(hasCc ? HairsprayStyle::kBlue : HairsprayStyle::kTextMuted);
      g.setFont(BoutiqueLookAndFeel::monoFont(8.5f, hasCc));
      g.drawText(hasCc ? ("CC " + juce::String(cachedCc)) : TR("Learn"),
                 ccArea, juce::Justification::centred, false);
    }

    g.setColour(HairsprayStyle::kTextDim);
    g.setFont(BoutiqueLookAndFeel::condensedFont(10.0f, 0.05f));
    g.drawText(labelText, head, juce::Justification::centredLeft, true);

    g.setColour(HairsprayStyle::kTextBright);
    g.setFont(BoutiqueLookAndFeel::monoFont(10.0f, false));
    g.drawText(valStr, valArea, juce::Justification::centredRight, false);

    auto trk = area.toFloat();
    const float cy = trk.getCentreY();
    auto rail = juce::Rectangle<float>(trk.getX(), cy - 2.0f, trk.getWidth(), 4.0f);
    g.setColour(juce::Colour(0xFF1B1C24));
    g.fillRoundedRectangle(rail, 2.0f);
    g.setColour(juce::Colour(0xFF2B2C35));
    g.drawRoundedRectangle(rail, 2.0f, 0.8f);

    if (d.bipolar) {
      const float midX = rail.getCentreX();
      g.setColour(juce::Colour(0xFF5A5B66));
      g.drawVerticalLine((int)std::round(midX), cy - 5.0f, cy + 5.0f);
      const float x1 = rail.getX() + juce::jmin(0.5f, normVal) * rail.getWidth();
      const float x2 = rail.getX() + juce::jmax(0.5f, normVal) * rail.getWidth();
      g.setColour(fillCol);
      g.fillRoundedRectangle(juce::Rectangle<float>(x1, cy - 2.0f,
                                                    juce::jmax(1.0f, x2 - x1), 4.0f),
                             2.0f);
    } else {
      g.setColour(fillCol);
      g.fillRoundedRectangle(
          juce::Rectangle<float>(rail.getX(), cy - 2.0f,
                                 normVal * rail.getWidth(), 4.0f),
          2.0f);
    }

    const float tx = rail.getX() + normVal * rail.getWidth();
    auto thumb = juce::Rectangle<float>(tx - 4.5f, cy - 5.5f, 9.0f, 11.0f);
    juce::ColourGradient tg(juce::Colour(0xFF4B4D57), thumb.getX(), thumb.getY(),
                            juce::Colour(0xFF25262E), thumb.getX(),
                            thumb.getBottom(), false);
    g.setGradientFill(tg);
    g.fillRoundedRectangle(thumb, 2.0f);
    g.setColour(hovered || dragging ? HairsprayStyle::kAmberSoft
                                    : juce::Colour(0xFF6B6D7A));
    g.drawRoundedRectangle(thumb, 2.0f, 0.9f);
  }

  void mouseEnter(const juce::MouseEvent &) override {
    hovered = true;
    sink.handleParamHovered(paramIdx);
    repaint();
  }
  void mouseExit(const juce::MouseEvent &) override {
    hovered = false;
    repaint();
  }
  void mouseDown(const juce::MouseEvent &e) override {
    if (e.mods.isPopupMenu()) {
      sink.showParamContextMenu(paramIdx, this);
      return;
    }
    dragging = true;
    dragStartX = e.x;
    dragStartNorm = normVal;
    sink.handleParamTouchState(paramIdx, true, e.mods.isShiftDown());
    if (!e.mods.isShiftDown())
      applyFromX(e.x);
  }
  void mouseDrag(const juce::MouseEvent &e) override {
    if (!dragging)
      return;
    sink.handleParamTouchState(paramIdx, true, e.mods.isShiftDown());
    if (e.mods.isShiftDown()) {
      const float delta = (float)(e.x - dragStartX) / juce::jmax(180.0f, (float)getWidth() * 3.5f);
      applyNorm(juce::jlimit(0.0f, 1.0f, dragStartNorm + delta));
    } else {
      applyFromX(e.x);
    }
  }
  void mouseUp(const juce::MouseEvent &) override {
    if (dragging) {
      dragging = false;
      sink.handleParamTouchState(paramIdx, false, false);
      repaint();
    }
  }
  void mouseDoubleClick(const juce::MouseEvent &) override {
    const auto &d = paramDefs()[(size_t)paramIdx];
    proc.setParam(paramIdx, d.def, true);
    syncFromProcessor();
    sink.handleParamEdited(paramIdx);
  }
  void mouseWheelMove(const juce::MouseEvent &e,
                      const juce::MouseWheelDetails &w) override {
    const auto &d = paramDefs()[(size_t)paramIdx];
    const float step = e.mods.isShiftDown() ? d.wheelNormStep * 0.25f : d.wheelNormStep;
    applyNorm(juce::jlimit(0.0f, 1.0f, normVal + (w.deltaY > 0 ? step : -step)));
  }

private:
  void applyFromX(int x) {
    applyNorm(juce::jlimit(0.0f, 1.0f, (float)x / juce::jmax(1.0f, (float)getWidth())));
  }
  void applyNorm(float n) {
    const auto &d = paramDefs()[(size_t)paramIdx];
    proc.setParam(paramIdx, normalizedToValue(d, n), true);
    normVal = valueToNormalized(d, proc.getParam(paramIdx));
    repaint();
    sink.handleParamEdited(paramIdx);
  }

  int paramIdx = 0;
  FanfareSynthProcessor &proc;
  SynthTelemetrySink &sink;
  juce::String labelText;
  juce::Colour fillCol;
  float normVal = 0.0f;
  int cachedCc = -1;
  bool showCc = false;
  bool hovered = false;
  bool dragging = false;
  int dragStartX = 0;
  float dragStartNorm = 0.0f;
};

// Authentic Fanfare / Quadra / DYN rotary knob (uses BoutiqueLookAndFeel::drawRotarySlider)
// with optional live LFO modulation arc & dot overlay (used on Cutoff).
class HairsprayParamKnob : public juce::Component {
public:
  HairsprayParamKnob(int paramIndex, FanfareSynthProcessor &processor,
                     SynthTelemetrySink &telemetry,
                     const juce::String &displayLabel,
                     juce::Colour accent = HairsprayStyle::kAmber,
                     bool compactMode = false)
      : paramIdx(paramIndex), proc(processor), sink(telemetry),
        labelText(displayLabel), accentCol(accent), compact(compactMode) {
    slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    slider.setRange(0.0, 1.0, 0.0);
    slider.setRotaryParameters(juce::MathConstants<float>::pi * 1.25f,
                               juce::MathConstants<float>::pi * 2.75f, true);
    slider.setColour(juce::Slider::rotarySliderFillColourId, accentCol);
    slider.setColour(juce::Slider::thumbColourId, accentCol);
    slider.setMouseDragSensitivity(170);

    slider.onValueChange = [this] {
      if (suppressCallback)
        return;
      const auto &d = paramDefs()[(size_t)paramIdx];
      proc.setParam(paramIdx, normalizedToValue(d, (float)slider.getValue()), true);
      sink.handleParamEdited(paramIdx);
      repaint();
    };
    slider.onDragStart = [this] {
      sink.handleParamTouchState(paramIdx, true,
                                 juce::ModifierKeys::currentModifiers.isShiftDown());
    };
    slider.onDragEnd = [this] {
      sink.handleParamTouchState(paramIdx, false, false);
    };
    slider.addMouseListener(this, false);
    addAndMakeVisible(slider);
    syncFromProcessor();
  }

  ~HairsprayParamKnob() override { slider.removeMouseListener(this); }

  void setModOverlay(float depthNorm, float lfoBipolar) {
    if (std::abs(depthNorm - modDepth) > 0.002f ||
        (depthNorm > 0.002f && std::abs(lfoBipolar - modLfo) > 0.005f)) {
      modDepth = depthNorm;
      modLfo = lfoBipolar;
      repaint();
    }
  }

  void syncFromProcessor() {
    const auto &d = paramDefs()[(size_t)paramIdx];
    const float n = valueToNormalized(d, proc.getParam(paramIdx));
    if (std::abs(n - (float)slider.getValue()) > 1e-4f) {
      suppressCallback = true;
      slider.setValue(n, juce::dontSendNotification);
      suppressCallback = false;
      repaint();
    }
  }

  void resized() override {
    auto b = getLocalBounds();
    const int footerH = compact ? 22 : 26;
    auto knobArea = b.withTrimmedBottom(footerH);
    const int side = juce::jmin(knobArea.getWidth(), knobArea.getHeight());
    slider.setBounds(knobArea.withSizeKeepingCentre(side, side));
  }

  void paint(juce::Graphics &g) override {
    const auto &d = paramDefs()[(size_t)paramIdx];
    auto b = getLocalBounds();
    const int footerH = compact ? 22 : 26;
    auto footer = b.removeFromBottom(footerH);
    auto lblR = footer.removeFromTop(compact ? 11 : 13);
    g.setColour(HairsprayStyle::kTextDim);
    g.setFont(BoutiqueLookAndFeel::condensedFont(compact ? 9.5f : 10.5f, 0.05f));
    g.drawFittedText(labelText, lblR, juce::Justification::centred, 1, 0.85f);

    g.setColour(HairsprayStyle::kTextBright);
    g.setFont(BoutiqueLookAndFeel::monoFont(compact ? 9.5f : 10.5f, false));
    g.drawText(formatParamValue(d, proc.getParam(paramIdx), false), footer,
               juce::Justification::centred, false);
  }

  void paintOverChildren(juce::Graphics &g) override {
    if (modDepth <= 0.005f)
      return;
    const auto sb = slider.getBounds().toFloat();
    if (sb.isEmpty())
      return;
    const float cx = sb.getCentreX();
    const float cy = sb.getCentreY();
    const float r = juce::jmin(sb.getWidth(), sb.getHeight()) * 0.44f;
    const float a0 = juce::MathConstants<float>::pi * 1.25f;
    const float sweep = juce::MathConstants<float>::pi * 1.50f;
    const float curNorm = (float)slider.getValue();
    const float lo = juce::jlimit(0.0f, 1.0f, curNorm - modDepth * 0.45f);
    const float hi = juce::jlimit(0.0f, 1.0f, curNorm + modDepth * 0.45f);
    const float dotNorm = juce::jlimit(0.0f, 1.0f, curNorm + modLfo * modDepth * 0.45f);

    juce::Path modArc;
    modArc.addCentredArc(cx, cy, r, r, 0.0f, a0 + lo * sweep, a0 + hi * sweep, true);
    g.setColour(HairsprayStyle::kBlue.withAlpha(0.55f));
    g.strokePath(modArc, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved,
                                              juce::PathStrokeType::rounded));

    const float ang = a0 + dotNorm * sweep - juce::MathConstants<float>::halfPi;
    const float dx = cx + r * std::cos(ang);
    const float dy = cy + r * std::sin(ang);
    g.setColour(juce::Colour(0xFFA9D4FF));
    g.fillEllipse(dx - 2.6f, dy - 2.6f, 5.2f, 5.2f);
  }

  void mouseDown(const juce::MouseEvent &e) override {
    if (e.mods.isPopupMenu())
      sink.showParamContextMenu(paramIdx, this);
  }
  void mouseDoubleClick(const juce::MouseEvent &) override {
    const auto &d = paramDefs()[(size_t)paramIdx];
    proc.setParam(paramIdx, d.def, true);
    syncFromProcessor();
    sink.handleParamEdited(paramIdx);
  }
  void mouseEnter(const juce::MouseEvent &) override {
    sink.handleParamHovered(paramIdx);
  }

private:
  int paramIdx = 0;
  FanfareSynthProcessor &proc;
  SynthTelemetrySink &sink;
  juce::String labelText;
  juce::Colour accentCol;
  bool compact = false;
  bool suppressCallback = false;
  float modDepth = 0.0f;
  float modLfo = 0.0f;
  juce::Slider slider;
};

// Authentic Fanfare / DYN vertical fader with side tick ladder + label + readout + optional CC badge
class HairsprayParamVerticalFader : public juce::Component {
public:
  HairsprayParamVerticalFader(int paramIndex, FanfareSynthProcessor &processor,
                              SynthTelemetrySink &telemetry,
                              const juce::String &displayLabel,
                              juce::Colour accent = HairsprayStyle::kAmber)
      : paramIdx(paramIndex), proc(processor), sink(telemetry),
        labelText(displayLabel), accentCol(accent) {
    slider.setSliderStyle(juce::Slider::LinearVertical);
    slider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    slider.setRange(0.0, 1.0, 0.0);
    slider.setColour(juce::Slider::trackColourId, accentCol);
    slider.setColour(juce::Slider::thumbColourId, accentCol);

    slider.onValueChange = [this] {
      if (suppressCallback)
        return;
      const auto &d = paramDefs()[(size_t)paramIdx];
      proc.setParam(paramIdx, normalizedToValue(d, (float)slider.getValue()), true);
      sink.handleParamEdited(paramIdx);
      repaint();
    };
    slider.onDragStart = [this] {
      sink.handleParamTouchState(paramIdx, true,
                                 juce::ModifierKeys::currentModifiers.isShiftDown());
    };
    slider.onDragEnd = [this] {
      sink.handleParamTouchState(paramIdx, false, false);
    };
    slider.addMouseListener(this, false);
    addAndMakeVisible(slider);
    syncFromProcessor();
  }

  ~HairsprayParamVerticalFader() override { slider.removeMouseListener(this); }

  void setParamIndex(int newParamIdx, juce::Colour newAccent) {
    paramIdx = newParamIdx;
    accentCol = newAccent;
    slider.setColour(juce::Slider::trackColourId, accentCol);
    slider.setColour(juce::Slider::thumbColourId, accentCol);
    syncFromProcessor();
    repaint();
  }

  void setShowCcBadge(bool show) {
    showCc = show;
    resized();
    repaint();
  }

  void syncFromProcessor() {
    const auto &d = paramDefs()[(size_t)paramIdx];
    const float n = valueToNormalized(d, proc.getParam(paramIdx));
    const int cc = proc.getCCForParamIndex(paramIdx);
    if (std::abs(n - (float)slider.getValue()) > 1e-4f || cc != cachedCc) {
      suppressCallback = true;
      slider.setValue(n, juce::dontSendNotification);
      suppressCallback = false;
      cachedCc = cc;
      repaint();
    }
  }

  void resized() override {
    auto b = getLocalBounds();
    const int footerH = showCc ? 40 : 26;
    auto trackArea = b.withTrimmedBottom(footerH);
    slider.setBounds(trackArea.withSizeKeepingCentre(
        juce::jmin(34, trackArea.getWidth()), trackArea.getHeight()));
  }

  void paint(juce::Graphics &g) override {
    const auto &d = paramDefs()[(size_t)paramIdx];
    auto b = getLocalBounds();
    const int footerH = showCc ? 40 : 26;
    auto footer = b.removeFromBottom(footerH);

    // Side tick ladder matching DYN vertical faders
    auto sb = slider.getBounds().toFloat();
    if (sb.getHeight() > 30.0f) {
      const float topY = sb.getY() + 8.0f;
      const float botY = sb.getBottom() - 8.0f;
      const float cx = sb.getCentreX();
      for (int i = 0; i <= 10; ++i) {
        const bool maj = (i == 0 || i == 5 || i == 10);
        const float y = topY + (botY - topY) * ((float)i / 10.0f);
        const float inner = 9.0f;
        const float len = maj ? 7.0f : 4.5f;
        g.setColour(maj ? juce::Colour(0xFF606270) : juce::Colour(0xFF393B45));
        g.drawHorizontalLine((int)std::round(y), cx - inner - len, cx - inner);
        g.drawHorizontalLine((int)std::round(y), cx + inner, cx + inner + len);
      }
    }

    auto lblR = footer.removeFromTop(12);
    g.setColour(HairsprayStyle::kTextDim);
    g.setFont(BoutiqueLookAndFeel::condensedFont(9.5f, 0.05f));
    g.drawFittedText(labelText, lblR, juce::Justification::centred, 1, 0.85f);

    auto valR = footer.removeFromTop(12);
    g.setColour(HairsprayStyle::kTextBright);
    g.setFont(BoutiqueLookAndFeel::monoFont(9.5f, false));
    g.drawText(formatParamValue(d, proc.getParam(paramIdx), false), valR,
               juce::Justification::centred, false);

    if (showCc) {
      auto ccR = footer.reduced(4, 1);
      const bool hasCc = cachedCc >= 0;
      g.setColour(hasCc ? juce::Colour(0xFF121C2A) : juce::Colours::transparentBlack);
      g.fillRoundedRectangle(ccR.toFloat(), 2.5f);
      g.setColour(hasCc ? juce::Colour(0xFF2B4870) : juce::Colour(0xFF3A3A44));
      g.drawRoundedRectangle(ccR.toFloat(), 2.5f, 0.8f);
      g.setColour(hasCc ? HairsprayStyle::kBlue : HairsprayStyle::kTextMuted);
      g.setFont(BoutiqueLookAndFeel::monoFont(8.5f, hasCc));
      g.drawText(hasCc ? ("CC " + juce::String(cachedCc)) : TR("Learn"),
                 ccR, juce::Justification::centred, false);
    }
  }

  void mouseDown(const juce::MouseEvent &e) override {
    if (e.mods.isPopupMenu())
      sink.showParamContextMenu(paramIdx, this);
  }
  void mouseDoubleClick(const juce::MouseEvent &) override {
    const auto &d = paramDefs()[(size_t)paramIdx];
    proc.setParam(paramIdx, d.def, true);
    syncFromProcessor();
    sink.handleParamEdited(paramIdx);
  }
  void mouseEnter(const juce::MouseEvent &) override {
    sink.handleParamHovered(paramIdx);
  }

private:
  int paramIdx = 0;
  FanfareSynthProcessor &proc;
  SynthTelemetrySink &sink;
  juce::String labelText;
  juce::Colour accentCol;
  bool showCc = false;
  bool suppressCallback = false;
  int cachedCc = -1;
  juce::Slider slider;
};

// Compact integer stepper (- 0 st +) for OSC 2 SEMI and Pitch Bend Range
class HairspraySemiStepper : public juce::Component {
public:
  HairspraySemiStepper(int paramIndex, FanfareSynthProcessor &processor,
                       SynthTelemetrySink &telemetry,
                       const juce::String &displayLabel)
      : paramIdx(paramIndex), proc(processor), sink(telemetry),
        labelText(displayLabel) {
    auto styleBtn = [](juce::TextButton &b, const juce::String &txt) {
      b.setButtonText(txt);
      b.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF15161B));
      b.setColour(juce::TextButton::textColourOffId, HairsprayStyle::kTextBright);
    };
    styleBtn(minusBtn, "-");
    styleBtn(plusBtn, "+");
    minusBtn.onClick = [this] { step(-1); };
    plusBtn.onClick = [this] { step(1); };
    addAndMakeVisible(minusBtn);
    addAndMakeVisible(plusBtn);
  }

  void syncFromProcessor() { repaint(); }

  void resized() override {
    auto b = getLocalBounds();
    b.removeFromTop(12);
    auto row = b.reduced(0, 1);
    const int bw = juce::jmin(20, row.getWidth() / 3);
    minusBtn.setBounds(row.removeFromLeft(bw));
    plusBtn.setBounds(row.removeFromRight(bw));
  }

  void paint(juce::Graphics &g) override {
    const auto &d = paramDefs()[(size_t)paramIdx];
    auto b = getLocalBounds();
    auto head = b.removeFromTop(12);
    g.setColour(HairsprayStyle::kTextDim);
    g.setFont(BoutiqueLookAndFeel::condensedFont(10.0f, 0.05f));
    g.drawText(labelText, head, juce::Justification::centredLeft, true);

    auto row = b.reduced(0, 1).toFloat();
    g.setColour(HairsprayStyle::kInsetBg);
    g.fillRoundedRectangle(row, 4.0f);
    g.setColour(juce::Colour(0xFF2B2C35));
    g.drawRoundedRectangle(row, 4.0f, 0.9f);

    g.setColour(HairsprayStyle::kTextBright);
    g.setFont(BoutiqueLookAndFeel::monoFont(10.0f, false));
    g.drawText(formatParamValue(d, proc.getParam(paramIdx), false),
               row.toNearestInt(), juce::Justification::centred, false);
  }

  void mouseDown(const juce::MouseEvent &e) override {
    if (e.mods.isPopupMenu())
      sink.showParamContextMenu(paramIdx, this);
  }
  void mouseDoubleClick(const juce::MouseEvent &) override {
    const auto &d = paramDefs()[(size_t)paramIdx];
    proc.setParam(paramIdx, d.def, true);
    repaint();
    sink.handleParamEdited(paramIdx);
  }

private:
  void step(int delta) {
    const auto &d = paramDefs()[(size_t)paramIdx];
    const float next = juce::jlimit(d.min, d.max, proc.getParam(paramIdx) + (float)delta);
    proc.setParam(paramIdx, next, true);
    repaint();
    sink.handleParamEdited(paramIdx);
  }

  int paramIdx = 0;
  FanfareSynthProcessor &proc;
  SynthTelemetrySink &sink;
  juce::String labelText;
  juce::TextButton minusBtn, plusBtn;
};

// Quadra-style per-oscillator Level slider + inline Pan rotary dial
class HairsprayOscLevelPanRow : public juce::Component {
public:
  HairsprayOscLevelPanRow(int levelParamIdx, int panParamIdx,
                          FanfareSynthProcessor &processor,
                          SynthTelemetrySink &telemetry)
      : lvlIdx(levelParamIdx), panIdx(panParamIdx), proc(processor),
        sink(telemetry) {
    panSlider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    panSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    panSlider.setRange(-1.0, 1.0, 0.0);
    panSlider.setRotaryParameters(juce::MathConstants<float>::pi * 1.25f,
                                  juce::MathConstants<float>::pi * 2.75f, true);
    panSlider.setColour(juce::Slider::rotarySliderFillColourId, HairsprayStyle::kCyan);
    panSlider.setColour(juce::Slider::thumbColourId, HairsprayStyle::kCyan);
    panSlider.setDoubleClickReturnValue(true, 0.0);
    panSlider.onValueChange = [this] {
      if (suppressPan)
        return;
      proc.setParam(panIdx, (float)panSlider.getValue(), true);
      sink.handleParamEdited(panIdx);
      repaint();
    };
    panSlider.addMouseListener(this, false);
    addAndMakeVisible(panSlider);
    syncFromProcessor();
  }

  ~HairsprayOscLevelPanRow() override { panSlider.removeMouseListener(this); }

  void syncFromProcessor() {
    const float lvl = proc.getParam(lvlIdx);
    const float pan = proc.getParam(panIdx);
    bool changed = false;
    if (std::abs(lvl - cachedLvl) > 1e-4f) {
      cachedLvl = lvl;
      changed = true;
    }
    if (std::abs(pan - (float)panSlider.getValue()) > 1e-4f) {
      suppressPan = true;
      panSlider.setValue(pan, juce::dontSendNotification);
      suppressPan = false;
      changed = true;
    }
    if (changed)
      repaint();
  }

  void resized() override {
    auto b = getLocalBounds().reduced(6, 2);
    auto panZone = b.removeFromRight(72);
    panSlider.setBounds(panZone.removeFromLeft(24).withSizeKeepingCentre(22, 22));
    panTextBounds = panZone;
    volTextBounds = b.removeFromLeft(50);
    volTrackBounds = b.reduced(4, 0);
  }

  void paint(juce::Graphics &g) override {
    auto r = getLocalBounds().toFloat().reduced(0.5f);
    g.setColour(HairsprayStyle::kInsetBg);
    g.fillRoundedRectangle(r, 4.5f);
    g.setColour(juce::Colour(0xFF24252E));
    g.drawRoundedRectangle(r, 4.5f, 0.9f);

    g.setColour(juce::Colour(0xFFA9C8CF));
    g.setFont(BoutiqueLookAndFeel::monoFont(10.0f, false));
    g.drawText("Vol:" + juce::String((int)std::lround(cachedLvl * 100.0f)) + "%",
               volTextBounds, juce::Justification::centredLeft, false);

    // Cyan volume slider rail
    const auto tr = volTrackBounds.toFloat();
    const float cy = tr.getCentreY();
    auto rail = juce::Rectangle<float>(tr.getX(), cy - 2.0f, tr.getWidth(), 4.0f);
    g.setColour(juce::Colour(0xFF1B1D26));
    g.fillRoundedRectangle(rail, 2.0f);
    g.setColour(HairsprayStyle::kCyan);
    g.fillRoundedRectangle(rail.withWidth(cachedLvl * rail.getWidth()), 2.0f);

    const float tx = rail.getX() + cachedLvl * rail.getWidth();
    auto thumb = juce::Rectangle<float>(tx - 4.0f, cy - 5.5f, 8.0f, 11.0f);
    g.setColour(juce::Colour(0xFF3E424C));
    g.fillRoundedRectangle(thumb, 2.0f);
    g.setColour(juce::Colour(0xFF7B8190));
    g.drawRoundedRectangle(thumb, 2.0f, 0.8f);

    // Divider before Pan
    g.setColour(juce::Colour(0xFF262730));
    g.drawVerticalLine(panSlider.getX() - 4, r.getY() + 3.0f, r.getBottom() - 3.0f);

    g.setColour(juce::Colour(0xFFA9C8CF));
    g.setFont(BoutiqueLookAndFeel::monoFont(9.5f, false));
    const auto &pd = paramDefs()[(size_t)panIdx];
    g.drawText(formatParamValue(pd, proc.getParam(panIdx), true),
               panTextBounds, juce::Justification::centredLeft, false);
  }

  void mouseDown(const juce::MouseEvent &e) override {
    if (e.eventComponent == &panSlider) {
      if (e.mods.isPopupMenu())
        sink.showParamContextMenu(panIdx, &panSlider);
      return;
    }
    if (e.mods.isPopupMenu()) {
      sink.showParamContextMenu(lvlIdx, this);
      return;
    }
    if (volTrackBounds.expanded(4, 6).contains(e.getPosition())) {
      draggingVol = true;
      applyVolX(e.x);
    }
  }
  void mouseDrag(const juce::MouseEvent &e) override {
    if (draggingVol)
      applyVolX(e.x);
  }
  void mouseUp(const juce::MouseEvent &) override {
    draggingVol = false;
  }
  void mouseDoubleClick(const juce::MouseEvent &e) override {
    if (e.eventComponent == &panSlider)
      return;
    const auto &d = paramDefs()[(size_t)lvlIdx];
    proc.setParam(lvlIdx, d.def, true);
    syncFromProcessor();
    sink.handleParamEdited(lvlIdx);
  }

private:
  void applyVolX(int x) {
    const float n = juce::jlimit(
        0.0f, 1.0f,
        (float)(x - volTrackBounds.getX()) /
            juce::jmax(1.0f, (float)volTrackBounds.getWidth()));
    proc.setParam(lvlIdx, n, true);
    cachedLvl = proc.getParam(lvlIdx);
    repaint();
    sink.handleParamEdited(lvlIdx);
  }

  int lvlIdx = 0;
  int panIdx = 0;
  FanfareSynthProcessor &proc;
  SynthTelemetrySink &sink;
  float cachedLvl = 0.85f;
  bool draggingVol = false;
  bool suppressPan = false;
  juce::Slider panSlider;
  juce::Rectangle<int> volTextBounds, volTrackBounds, panTextBounds;
};

} // namespace FanfareSynth::Ui
