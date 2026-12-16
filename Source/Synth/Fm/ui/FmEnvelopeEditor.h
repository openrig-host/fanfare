#pragma once

#include <JuceHeader.h>
#include <functional>
#include "../FmSynthProcessor.h"
#include "FmControls.h"
#include "FmEnvelopeGeometry.h"
#include "FmOpAddress.h"
#include "FmUiMetrics.h"

namespace FanfareFm::Ui {

class FmEnvelopeEditor : public juce::Component,
                         public juce::SettableTooltipClient {
public:
  FmEnvelopeEditor(FmSynthProcessor &processor, int displayOp,
                   FmTelemetrySink &telemetry, std::function<void()> onCommit)
      : proc(processor), dispOp(displayOp), sink(telemetry),
        commitCallback(std::move(onCommit)) {
    setTooltip("Drag a point: left and right change the rate, up and down "
               "change the level");
  }

  bool isDraggingNow() const noexcept { return dragHandle >= 0; }

  void paint(juce::Graphics &g) override {
    const bool active = OpAddress::isActive(proc, dispOp);
    const auto box = getLocalBounds().toFloat().reduced(0.5f);
    const juce::Colour roleCol = ThemeManager::get(
        !active ? Theme::Role::borderStrong
                : (OpAddress::isCarrier(proc, dispOp) ? Theme::Role::foh
                                                      : Theme::Role::iem));

    g.setColour(ThemeManager::get(Theme::Role::sunken));
    g.fillRoundedRectangle(box, 3.0f);
    g.setColour(ThemeManager::get(Theme::Role::border));
    g.drawRoundedRectangle(box, 3.0f, 1.0f);

    for (int quarter = 1; quarter < 4; ++quarter) {
      const float y = box.getY() + box.getHeight() * static_cast<float>(quarter) / 4.0f;
      g.setColour(ThemeManager::get(Theme::Role::border).withAlpha(0.45f));
      g.drawHorizontalLine(static_cast<int>(y), box.getX() + 2.0f, box.getRight() - 2.0f);
    }

    const auto shape = currentShape();
    if (active) {
      g.setColour(roleCol.withAlpha(0.16f));
      g.fillPath(Envelope::buildFill(shape, box));
    }
    g.setColour(active ? roleCol.withAlpha(0.95f)
                       : ThemeManager::get(Theme::Role::textFaint).withAlpha(0.45f));
    g.strokePath(Envelope::buildCurve(shape),
                 juce::PathStrokeType(2.0f, juce::PathStrokeType::curved,
                                      juce::PathStrokeType::rounded));
    if (!active)
      return;

    for (const int handle : kDraggable) {
      const auto pt = shape.pts[static_cast<size_t>(handle)];
      const bool lit = (handle == hoverHandle || handle == dragHandle);
      const float r = Metrics::kEnvelopeHandleRadius + (lit ? 1.5f : 0.0f);
      g.setColour(ThemeManager::get(Theme::Role::raised));
      g.fillEllipse(pt.x - r, pt.y - r, r * 2.0f, r * 2.0f);
      g.setColour(lit ? ThemeManager::get(Theme::Role::accent) : roleCol);
      g.drawEllipse(pt.x - r, pt.y - r, r * 2.0f, r * 2.0f, 1.6f);
    }

    const int labelHandle = dragHandle >= 0 ? dragHandle : hoverHandle;
    if (labelHandle >= 0) {
      const auto pt = shape.pts[static_cast<size_t>(labelHandle)];
      const juce::String text = readoutFor(labelHandle);
      const int textW = 92;
      const float x = juce::jlimit(2.0f, static_cast<float>(getWidth() - textW - 2),
                                   pt.x - textW * 0.5f);
      const float y = pt.y > 24.0f ? pt.y - 22.0f : pt.y + 10.0f;
      const juce::Rectangle<float> tag(x, y, static_cast<float>(textW), 15.0f);
      g.setColour(ThemeManager::get(Theme::Role::panel).withAlpha(0.92f));
      g.fillRoundedRectangle(tag, 2.5f);
      g.setColour(ThemeManager::get(Theme::Role::text));
      g.setFont(BoutiqueLookAndFeel::monoFont(10.5f, true));
      g.drawText(text, tag, juce::Justification::centred, false);
    }
  }

  void mouseMove(const juce::MouseEvent &e) override {
    const int next = hitHandle(e.position);
    if (next != hoverHandle) {
      hoverHandle = next;
      setMouseCursor(next >= 0 ? juce::MouseCursor::DraggingHandCursor
                               : juce::MouseCursor::NormalCursor);
      repaint();
    }
  }

  void mouseExit(const juce::MouseEvent &) override {
    hoverHandle = -1;
    repaint();
  }

  void mouseDown(const juce::MouseEvent &e) override {
    if (!OpAddress::isActive(proc, dispOp))
      return;
    dragHandle = hitHandle(e.position);
    if (dragHandle < 0)
      return;

    const auto &p = proc.uiPatch();
    const int off = OpAddress::byteOffset(proc, dispOp);
    const int seg = segmentFor(dragHandle);
    const auto shape = currentShape();
    anchorPos = e.position;
    anchorRate = seg >= 0 ? p.d[off + Envelope::kRateByte + seg] : 0;
    anchorLevel = p.d[off + Envelope::kLevelByte + levelIndexFor(dragHandle)];
    pxPerRateUnit = seg >= 0 ? Envelope::kSegmentSpan[static_cast<size_t>(seg)] /
                                   Envelope::kMaxLevel * shape.spanX /
                                   shape.totalWeight
                             : 1.0f;
    sink.handleTelemetryTouch(telemetryText(), true, false);
    repaint();
  }

  void mouseDrag(const juce::MouseEvent &e) override {
    if (dragHandle < 0)
      return;
    auto &p = proc.uiPatch();
    const int off = OpAddress::byteOffset(proc, dispOp);
    const auto box = getLocalBounds().toFloat().reduced(0.5f);

    p.d[off + Envelope::kLevelByte + levelIndexFor(dragHandle)] =
        static_cast<uint8_t>(juce::jlimit(
            0, Envelope::kMaxLevel,
            Envelope::yToLevel(box, Envelope::levelToY(box, anchorLevel) +
                                        (e.position.y - anchorPos.y))));

    const int seg = segmentFor(dragHandle);
    if (seg >= 0) {
      const float dx = e.position.x - anchorPos.x;
      p.d[off + Envelope::kRateByte + seg] = static_cast<uint8_t>(juce::jlimit(
          0, Envelope::kMaxLevel,
          static_cast<int>(std::lround(static_cast<float>(anchorRate) - dx / pxPerRateUnit))));
    }

    if (commitCallback)
      commitCallback();
    sink.handleTelemetryEdited(telemetryText());
    repaint();
  }

  void mouseUp(const juce::MouseEvent &) override {
    if (dragHandle < 0)
      return;
    dragHandle = -1;
    sink.handleTelemetryTouch(telemetryText(), false, false);
    repaint();
  }

private:
  static constexpr std::array<int, 4> kDraggable = {
      Envelope::Peak1Point, Envelope::Peak2Point, Envelope::SustainStartPoint,
      Envelope::EndPoint};

  Envelope::Shape currentShape() const {
    return Envelope::computeShape(proc.uiPatch(), OpAddress::byteOffset(proc, dispOp),
                                  getLocalBounds().toFloat().reduced(0.5f));
  }

  int hitHandle(juce::Point<float> pos) const {
    if (!OpAddress::isActive(proc, dispOp))
      return -1;
    const auto shape = currentShape();
    int best = -1;
    float bestDist = Metrics::kEnvelopeHitRadius;
    for (const int handle : kDraggable) {
      const float d = pos.getDistanceFrom(shape.pts[static_cast<size_t>(handle)]);
      if (d <= bestDist) {
        bestDist = d;
        best = handle;
      }
    }
    return best;
  }

  static int segmentFor(int handle) noexcept {
    switch (handle) {
    case Envelope::Peak1Point: return 0;
    case Envelope::Peak2Point: return 1;
    case Envelope::SustainStartPoint: return 2;
    case Envelope::EndPoint: return 3;
    default: return -1;
    }
  }

  static int levelIndexFor(int handle) noexcept {
    const int seg = segmentFor(handle);
    return seg >= 0 ? seg : 3;
  }

  juce::String readoutFor(int handle) const {
    const auto &p = proc.uiPatch();
    const int off = OpAddress::byteOffset(proc, dispOp);
    const int seg = segmentFor(handle);
    return "R" + juce::String(seg + 1) + " " +
           juce::String(p.d[off + Envelope::kRateByte + seg]) + "  L" +
           juce::String(seg + 1) + " " +
           juce::String(p.d[off + Envelope::kLevelByte + seg]);
  }

  juce::String telemetryText() const {
    const int handle = dragHandle >= 0 ? dragHandle : hoverHandle;
    return "OP" + juce::String(dispOp) + " Envelope  " +
           (handle >= 0 ? readoutFor(handle) : juce::String());
  }

  FmSynthProcessor &proc;
  int dispOp = 1;
  FmTelemetrySink &sink;
  std::function<void()> commitCallback;

  int hoverHandle = -1;
  int dragHandle = -1;
  juce::Point<float> anchorPos;
  int anchorRate = 0;
  int anchorLevel = 0;
  float pxPerRateUnit = 1.0f;
};

} // namespace FanfareFm::Ui
