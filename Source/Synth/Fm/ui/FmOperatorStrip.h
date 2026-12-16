#pragma once

#include <JuceHeader.h>
#include <functional>
#include "../FmSynthProcessor.h"
#include "FmEnvelopeGeometry.h"
#include "FmOpAddress.h"
#include "FmUiMetrics.h"

namespace FanfareFm::Ui {

class FmOperatorStrip : public juce::Component,
                        public juce::SettableTooltipClient {
public:
  FmOperatorStrip(FmSynthProcessor &processor, int displayOp)
      : proc(processor), dispOp(displayOp) {
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
    setTooltip("Click to edit operator " + juce::String(dispOp) +
               ". Click LED to mute, or drag bottom bar to set output level.");
  }

  std::function<void(int)> onSelected;
  std::function<void(int, bool)> onEnabledToggled;
  std::function<void(int, int)> onLevelChanged;

  void setSelected(bool shouldBeSelected) {
    if (selected == shouldBeSelected)
      return;
    selected = shouldBeSelected;
    repaint();
  }

  void resized() override {
    auto area = getLocalBounds().reduced(6, 4);
    auto title = area.removeFromTop(Metrics::kStripTitleHeight);
    ledRect = title.removeFromRight(Metrics::kStripLedSize)
                  .withSizeKeepingCentre(Metrics::kStripLedSize, Metrics::kStripLedSize);
    badgeRect = title.removeFromRight(34).reduced(0, 1);
    titleRect = title;
    freqRect = area.removeFromTop(Metrics::kStripFreqHeight);
    area.removeFromTop(2);
    levelRect = area.removeFromBottom(Metrics::kStripLevelBarHeight);
    area.removeFromBottom(3);
    envRect = area;
  }

  void paint(juce::Graphics &g) override {
    const bool active = OpAddress::isActive(proc, dispOp);
    const bool enabled = OpAddress::isEnabled(proc, dispOp);
    const bool carrier = OpAddress::isCarrier(proc, dispOp);
    const juce::Colour roleCol = ThemeManager::get(
        !active ? Theme::Role::borderStrong
                : (carrier ? Theme::Role::foh : Theme::Role::iem));

    const auto b = getLocalBounds().toFloat().reduced(0.5f);
    g.setColour(ThemeManager::get(selected ? Theme::Role::raised
                                           : (hovered ? Theme::Role::panelAlt
                                                      : Theme::Role::panel)));
    g.fillRoundedRectangle(b, 3.0f);
    g.setColour(selected ? ThemeManager::get(Theme::Role::accent)
                         : ThemeManager::get(Theme::Role::border));
    g.drawRoundedRectangle(b, 3.0f, selected ? 1.6f : 1.0f);
    g.setColour(roleCol.withAlpha(enabled ? 0.95f : 0.35f));
    g.fillRect(juce::Rectangle<float>(b.getX() + 1.0f, b.getY() + 0.5f,
                                      b.getWidth() - 2.0f, 2.0f));

    const float contentAlpha = enabled ? 1.0f : 0.45f;
    g.setColour(ThemeManager::get(Theme::Role::text).withAlpha(contentAlpha));
    g.setFont(BoutiqueLookAndFeel::condensedFont(13.0f, 0.06f));
    g.drawFittedText("OP" + juce::String(dispOp), titleRect,
                     juce::Justification::centredLeft, 1);

    g.setColour(roleCol.withAlpha(contentAlpha));
    g.setFont(BoutiqueLookAndFeel::condensedFont(9.5f, 0.04f));
    g.drawFittedText(carrier ? "CAR" : "MOD", badgeRect, juce::Justification::centred, 1);

    const auto led = ledRect.toFloat().reduced(2.0f);
    g.setColour(enabled ? ThemeManager::get(Theme::Role::ok)
                        : ThemeManager::get(Theme::Role::bypassed));
    g.fillEllipse(led);
    g.setColour(ThemeManager::get(Theme::Role::borderStrong));
    g.drawEllipse(led, 1.0f);

    const auto &p = proc.uiPatch();
    const int off = OpAddress::byteOffset(proc, dispOp);
    g.setColour(roleCol.withAlpha(contentAlpha));
    g.setFont(BoutiqueLookAndFeel::monoFont(10.5f, true));
    g.drawFittedText(formatOpFrequency(p.d[off + 17], p.d[off + 18], p.d[off + 19]),
                     freqRect, juce::Justification::centredLeft, 1, 0.8f);

    paintEnvelope(g, roleCol, contentAlpha, off);
    paintLevelBar(g, roleCol, contentAlpha, off);
  }

  void mouseEnter(const juce::MouseEvent &) override {
    hovered = true;
    repaint();
  }
  void mouseExit(const juce::MouseEvent &) override {
    hovered = false;
    repaint();
  }

  void mouseMove(const juce::MouseEvent &e) override {
    const bool overBar = levelRect.expanded(2, 4).contains(e.getPosition());
    setMouseCursor(overBar ? juce::MouseCursor::LeftRightResizeCursor
                           : juce::MouseCursor::PointingHandCursor);
  }

  void mouseDown(const juce::MouseEvent &e) override {
    if (ledRect.expanded(3).contains(e.getPosition())) {
      if (onEnabledToggled)
        onEnabledToggled(dispOp, !OpAddress::isEnabled(proc, dispOp));
      return;
    }
    if (levelRect.expanded(2, 4).contains(e.getPosition())) {
      draggingLevel = true;
      updateLevelFromX(e.position.x);
      return;
    }
    if (onSelected)
      onSelected(dispOp);
  }

  void mouseDrag(const juce::MouseEvent &e) override {
    if (draggingLevel)
      updateLevelFromX(e.position.x);
  }

  void mouseUp(const juce::MouseEvent &) override {
    draggingLevel = false;
  }

private:
  void paintEnvelope(juce::Graphics &g, juce::Colour col, float alpha, int off) const {
    if (envRect.isEmpty())
      return;
    const auto box = envRect.toFloat();
    g.setColour(ThemeManager::get(Theme::Role::sunken));
    g.fillRoundedRectangle(box, 2.0f);
    const auto shape = Envelope::computeShape(proc.uiPatch(), off, box);
    g.setColour(col.withAlpha(0.14f * alpha));
    g.fillPath(Envelope::buildFill(shape, box));
    g.setColour(col.withAlpha(0.9f * alpha));
    g.strokePath(Envelope::buildCurve(shape), juce::PathStrokeType(1.2f));
  }

  void paintLevelBar(juce::Graphics &g, juce::Colour col, float alpha, int off) const {
    if (levelRect.isEmpty())
      return;
    const auto track = levelRect.toFloat();
    g.setColour(ThemeManager::get(Theme::Role::trackGroove));
    g.fillRoundedRectangle(track, 2.0f);
    const float norm = juce::jlimit(
        0.0f, 1.0f, static_cast<float>(proc.uiPatch().d[off + 16]) / Envelope::kMaxLevel);
    g.setColour(col.withAlpha(0.9f * alpha));
    g.fillRoundedRectangle(track.withWidth(track.getWidth() * norm), 2.0f);
  }

  void updateLevelFromX(float x) {
    if (levelRect.getWidth() <= 0 || !OpAddress::isActive(proc, dispOp))
      return;
    const float norm = juce::jlimit(
        0.0f, 1.0f, (x - static_cast<float>(levelRect.getX())) / static_cast<float>(levelRect.getWidth()));
    const int nextLvl = static_cast<int>(std::lround(norm * Envelope::kMaxLevel));
    const int off = OpAddress::byteOffset(proc, dispOp);
    if (proc.uiPatch().d[off + 16] == nextLvl)
      return;
    proc.uiPatch().d[off + 16] = static_cast<uint8_t>(nextLvl);
    if (onLevelChanged)
      onLevelChanged(dispOp, nextLvl);
    repaint();
  }

  FmSynthProcessor &proc;
  int dispOp = 1;
  bool selected = false;
  bool hovered = false;
  bool draggingLevel = false;
  juce::Rectangle<int> titleRect, badgeRect, ledRect, freqRect, envRect, levelRect;
};

} // namespace FanfareFm::Ui
