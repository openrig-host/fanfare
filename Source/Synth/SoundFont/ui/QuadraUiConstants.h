#pragma once

#include <JuceHeader.h>

namespace Fanfare::QuadraUi {

namespace Colours {
inline const juce::Colour kAccentAmber{0xFFFF8C00};
inline const juce::Colour kAccentAmberBright{0xFFFFA726};
inline const juce::Colour kCardBackground{0xFF0E1218};
inline const juce::Colour kRailBackground{0xFF131922};
inline const juce::Colour kThumbWell{0xFF151B24};
inline const juce::Colour kPartCountCyan{0xFF64D8FF};
inline const juce::Colour kIconFallback{0xFFFF9800};
inline const juce::Colour kLeslieSlow{0xFF2B6E68};
inline const juce::Colour kLeslieFast{0xFFB35300};
} // namespace Colours

namespace Layout {
constexpr int kNarrowEditWidth = 1020;
constexpr int kCollapsedRailWidth = 22;
constexpr int kCollapsedRailGap = 5;
constexpr int kDrawerWidthPercent = 36;
constexpr int kDrawerMinWidth = 270;
constexpr int kDrawerMaxWidth = 330;
constexpr int kDockedSidebarPercent = 23;
constexpr int kDockedSidebarMinWidth = 295;
constexpr int kDockedSidebarMaxWidth = 355;
constexpr float kDrawerShadowWidth = 14.0f;
constexpr float kScrimAlpha = 0.45f;
constexpr float kCardCornerRadius = 7.0f;
constexpr float kThumbCornerRadius = 6.0f;
constexpr int kThumbMinHeight = 78;
constexpr float kThumbAspect = 10.0f / 16.0f;
constexpr float kThumbMaxHeightFraction = 0.45f;
} // namespace Layout

} // namespace Fanfare::QuadraUi
