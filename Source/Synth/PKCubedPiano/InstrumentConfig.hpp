// Instrument configuration for the unified Fanfare PKCubed Piano engine.
// Supports both BNK4 (Upright Piano) and BNK5 (Yamaha Grand Piano) bank formats.
// Derived from PKCubed's plugin.conf files:
//   https://github.com/PKCubed/VST-Yamaha-Grand-Piano
//   https://github.com/PKCubed/VST-Upright-Piano
#pragma once

namespace Fanfare {
namespace PKCubedPiano {

// ---- Bank format detection ----
enum class BankFormat {
    None = 0,
    UprightBNK4 = 4,   // 'BNK4' magic — Upright Piano
    GrandBNK5 = 5,     // 'BNK5' magic — Yamaha Grand Piano
};

// ---- Format-specific constants ----

// BNK5 (Yamaha Grand):
static constexpr int kGrandSets = 1;           // single mic position
static constexpr int kGrandNoises = 8;         // noise kinds 2..9
static constexpr int kGrandUndampedFrom = 89;  // first key without a damper

// BNK4 (Upright):
static constexpr int kUprightSets = 3;         // 0=normal, 1=felt top, 2=felt behind
static constexpr int kUprightNoises = 6;       // noise kinds 2..7
static constexpr int kUprightUndampedFrom = 90; // top strings have no dampers (relTime)

// Unified superset dimensions:
static constexpr int kMaxSets = 3;             // max(kGrandSets, kUprightSets)
static constexpr int kMaxNoises = 8;           // max(kGrandNoises, kUprightNoises)

// ---- Unified noise kinds (superset of both formats) ----
// BNK4 uses kinds 0..5, BNK5 uses kinds 0..7.
// Kinds 6,7 (kRinging, kOpen) are BNK5-only.
enum Noise {
    kLift = 0,       // both: key release / hammer falls back
    kPedalDown = 1,  // both: sustain pedal down
    kPedalUp = 2,    // both: sustain pedal up
    kTap = 3,        // both: key tap
    kLeftDown = 4,   // BNK5: soft pedal down / BNK4: quiet pedal down
    kLeftUp = 5,     // BNK5: soft pedal up   / BNK4: quiet pedal up
    kRinging = 6,    // BNK5 only: string remains after damper
    kOpen = 7,       // BNK5 only: open string resonance (FFT source)
    kNoises = 8,
};

// BNK4 maps its noise kinds differently:
//   kind 2 -> kLift, 3 -> kPedalDown, 4 -> kPedalUp, 5 -> kTap,
//   6 -> kQuietDown (maps to kLeftDown), 7 -> kQuietUp (maps to kLeftUp)
// BNK5 maps its noise kinds:
//   kind 2 -> kLift, 3 -> kPedalDown, 4 -> kPedalUp, 5 -> kTap,
//   6 -> kLeftDown, 7 -> kLeftUp, 8 -> kRinging, 9 -> kOpen

} // namespace PKCubedPiano
} // namespace Fanfare
