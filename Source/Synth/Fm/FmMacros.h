#pragma once

#include <algorithm>
#include <cmath>
#include "FmCore4.h"
#include "FmVoice.h"
#include "FmVoiceData.h"

namespace FanfareFm::Macros {

inline constexpr float kCentre = 0.5f;
inline constexpr int kBrightnessRange = 30;
inline constexpr int kAttackRange = 40;
inline constexpr int kReleaseRange = 40;
inline constexpr int kMaxEgValue = 99;

inline constexpr int kRate1Byte = 0;
inline constexpr int kRate4Byte = 3;
inline constexpr int kOutputLevelByte = 16;

struct RelativeMacros {
  float brightness = kCentre;
  float attack = kCentre;
  float release = kCentre;
};

inline int shifted(int base, float norm, int range) noexcept {
  const float delta = (norm - kCentre) * 2.0f * static_cast<float>(range);
  return std::clamp(base + static_cast<int>(std::lround(delta)), 0, kMaxEgValue);
}

inline bool isCarrierOp(int numOps, int algorithm, int engineOp) noexcept {
  return numOps == 6 ? FmCore6W::isAudioCarrier(algorithm, engineOp)
                     : FmCore4::isCarrier(algorithm, engineOp);
}

// Writes only the operator bytes the three relative macros own, so absolute
// macros and manual edits made since `base` was captured are left untouched.
inline void applyRelative(const FmPatch &base, FmPatch &live, int numOps,
                          int algorithm, const RelativeMacros &m) noexcept {
  for (int eOp = 0; eOp < numOps; ++eOp) {
    const int off = FmVoice::opOffset(eOp, numOps);
    if (!isCarrierOp(numOps, algorithm, eOp))
      live.d[off + kOutputLevelByte] = static_cast<uint8_t>(
          shifted(base.d[off + kOutputLevelByte], m.brightness, kBrightnessRange));
    live.d[off + kRate1Byte] = static_cast<uint8_t>(
        shifted(base.d[off + kRate1Byte], m.attack, kAttackRange));
    live.d[off + kRate4Byte] = static_cast<uint8_t>(
        shifted(base.d[off + kRate4Byte], m.release, kReleaseRange));
  }
}

} // namespace FanfareFm::Macros
