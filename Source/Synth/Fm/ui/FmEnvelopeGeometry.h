#pragma once

#include <JuceHeader.h>
#include <array>
#include <cmath>
#include "../FmVoiceData.h"

namespace FanfareFm::Ui::Envelope {

inline constexpr int kMaxLevel = 99;
inline constexpr float kSegmentBase = 0.0f;
inline constexpr std::array<float, 4> kSegmentSpan = {0.26f, 0.24f, 0.24f, 0.26f};
inline constexpr float kSustainWidth = 0.18f;
inline constexpr float kHorizontalInset = 3.0f;
inline constexpr float kVerticalInset = 2.5f;

inline constexpr int kRateByte = 0;
inline constexpr int kLevelByte = 4;

enum Point : int {
  StartPoint = 0,
  Peak1Point = 1,
  Peak2Point = 2,
  SustainStartPoint = 3,
  SustainEndPoint = 4,
  EndPoint = 5,
  PointCount = 6
};

struct Shape {
  std::array<juce::Point<float>, PointCount> pts{};
  float totalWeight = 1.0f;
  float spanX = 1.0f;
};

inline float levelToY(const juce::Rectangle<float> &box, int level) {
  const float norm =
      juce::jlimit(0.0f, 1.0f, static_cast<float>(level) / kMaxLevel);
  return box.getBottom() - kVerticalInset -
         norm * (box.getHeight() - 2.0f * kVerticalInset);
}

inline int yToLevel(const juce::Rectangle<float> &box, float y) {
  const float travel = juce::jmax(1.0f, box.getHeight() - 2.0f * kVerticalInset);
  const float norm =
      juce::jlimit(0.0f, 1.0f, (box.getBottom() - kVerticalInset - y) / travel);
  return static_cast<int>(std::lround(norm * kMaxLevel));
}

inline Shape computeShape(const FmPatch &p, int off,
                          const juce::Rectangle<float> &box) {
  std::array<float, 4> w{};
  for (size_t i = 0; i < 4; ++i)
    w[i] = kSegmentBase +
           (1.0f - static_cast<float>(p.d[off + kRateByte + static_cast<int>(i)]) /
                       kMaxLevel) *
               kSegmentSpan[i];

  Shape s;
  s.totalWeight = w[0] + w[1] + w[2] + kSustainWidth + w[3];
  const float x0 = box.getX() + kHorizontalInset;
  s.spanX = juce::jmax(8.0f, box.getWidth() - 2.0f * kHorizontalInset);

  const float x1 = x0 + s.spanX * (w[0] / s.totalWeight);
  const float x2 = x1 + s.spanX * (w[1] / s.totalWeight);
  const float x3 = x2 + s.spanX * (w[2] / s.totalWeight);
  const float x4 = x3 + s.spanX * (kSustainWidth / s.totalWeight);
  const float x5 = x0 + s.spanX;

  const float yEdge = levelToY(box, p.d[off + kLevelByte + 3]);
  const float y1 = levelToY(box, p.d[off + kLevelByte + 0]);
  const float y2 = levelToY(box, p.d[off + kLevelByte + 1]);
  const float y3 = levelToY(box, p.d[off + kLevelByte + 2]);

  s.pts = {{{x0, yEdge}, {x1, y1}, {x2, y2}, {x3, y3}, {x4, y3}, {x5, yEdge}}};
  return s;
}

inline juce::Path buildCurve(const Shape &s) {
  juce::Path curve;
  curve.startNewSubPath(s.pts[StartPoint]);
  for (int i = Peak1Point; i < PointCount; ++i)
    curve.lineTo(s.pts[static_cast<size_t>(i)]);
  return curve;
}

inline juce::Path buildFill(const Shape &s, const juce::Rectangle<float> &box) {
  juce::Path fill = buildCurve(s);
  fill.lineTo(s.pts[EndPoint].x, box.getBottom() - 1.5f);
  fill.lineTo(s.pts[StartPoint].x, box.getBottom() - 1.5f);
  fill.closeSubPath();
  return fill;
}

} // namespace FanfareFm::Ui::Envelope
