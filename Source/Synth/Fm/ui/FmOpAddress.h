#pragma once

#include <cstdint>
#include "../FmCore4.h"
#include "../FmSynthProcessor.h"

namespace FanfareFm::Ui::OpAddress {

inline constexpr int kLegacyOpCount = 6;
inline constexpr int kOpBlockBytes = 21;
inline constexpr int kEnableMaskByte = 155;

inline bool isActive(const FmSynthProcessor &proc, int dispOp) noexcept {
  return dispOp >= 1 && dispOp <= proc.uiNumOps();
}

inline int engineIndex(const FmSynthProcessor &proc, int dispOp) noexcept {
  const int n = proc.uiNumOps();
  return (dispOp <= n) ? (n - dispOp) : (kLegacyOpCount - dispOp);
}

inline int byteOffset(const FmSynthProcessor &proc, int dispOp) noexcept {
  const int n = proc.uiNumOps();
  if (dispOp <= n)
    return FmVoice::opOffset(n - dispOp, n);
  return (kLegacyOpCount - dispOp) * kOpBlockBytes;
}

inline bool isCarrier(const FmSynthProcessor &proc, int dispOp) noexcept {
  if (!isActive(proc, dispOp))
    return false;
  const int alg = proc.uiEffectiveAlg();
  const int eOp = engineIndex(proc, dispOp);
  return proc.uiNumOps() == 6 ? FmCore6W::isAudioCarrier(alg, eOp)
                              : FmCore4::isCarrier(alg, eOp);
}

inline bool isEnabled(const FmSynthProcessor &proc, int dispOp) noexcept {
  if (!isActive(proc, dispOp))
    return false;
  const int eOp = engineIndex(proc, dispOp);
  return ((proc.uiPatch().d[kEnableMaskByte] >> eOp) & 1u) != 0;
}

inline void setEnabled(FmSynthProcessor &proc, int dispOp, bool on) noexcept {
  if (!isActive(proc, dispOp))
    return;
  const auto bit = static_cast<uint8_t>(1u << engineIndex(proc, dispOp));
  auto &mask = proc.uiPatch().d[kEnableMaskByte];
  if (on)
    mask = static_cast<uint8_t>(mask | bit);
  else
    mask = static_cast<uint8_t>(mask & ~bit);
}

} // namespace FanfareFm::Ui::OpAddress
