// Unified parameter definitions for the Fanfare PKCubed Piano engine.
// Uses the Yamaha Grand's 15-param layout as the superset; BNK4 (Upright)
// maps its 12 params onto the same indices where they overlap.
//
// Parameter index mapping:
//   idx  Yamaha Grand (BNK5)       Upright (BNK4)
//   0    Knock                     Knock
//   1    Tone                      Tone
//   2    Soften                    Soften
//   3    Release                   Release
//   4    Drift                     Drift
//   5    Tuning                    Tuning
//   6    Room                      Room
//   7    Volume                    Volume
//   8    Soft pedal                Quiet pedal (felt)
//   9    Key taps                  Mechanics
//   10   Sustain pedal             Sustain pedal
//   11   Sostenuto pedal           Quiet pedal from behind
//   12   Hammers                   (unused)
//   13   Pedals                    (unused)
//   14   Resonance                 (unused — no FFT resonator)
//
// Vendored from PKCubed VST-Yamaha-Grand-Piano and VST-Upright-Piano (MIT / CC BY 4.0).
#pragma once
#include "InstrumentConfig.hpp"

namespace Fanfare {
namespace PKCubedPiano {

enum Param {
    kKnock, kTone, kSoften, kRelease, kDrift, kTuning, kRoom, kVolume,
    kSoft,        // BNK5: soft pedal switch / BNK4: quiet (felt) pedal switch
    kTaps,        // BNK5: key taps / BNK4: mechanics noises
    kSustain,     // both: sustain pedal switch
    kSostenuto,   // BNK5: sostenuto / BNK4: felt from behind toggle
    kHammers,     // BNK5 only: hammers/dampers falling back
    kPedals,      // BNK5 only: pedal noises level
    kRing,        // BNK5 only: sympathetic resonance level
    kParamCount
};

struct ParamInfo { const char *name, *symbol, *unit; float min, max, def; };

// Unified parameter info. Names shown are for BNK5; the processor wrapper
// provides format-appropriate labels for BNK4.
static const ParamInfo kParams[kParamCount] = {
    { "Knock",     "knock",     "%",  0.f,   100.f, 0.f  },
    { "Tone",      "tone",      "",  -100.f, 100.f, 0.f  },
    { "Soften",    "soften",    "ms", 0.f,   600.f, 0.f  },
    { "Release",   "release",   "s",  0.1f,  6.f,   0.7f },
    { "Drift",     "drift",     "%",  0.f,   100.f, 0.f  },
    { "Tuning",    "tuning",    "%",  0.f,   100.f, 0.f  },  // 0 = equal temperament, 100 = raw recorded piano
    { "Room",      "room",      "%",  0.f,   100.f, 10.f },  // BNK5 default 10, BNK4 default 50
    { "Volume",    "volume",    "dB", -36.f, 12.f,  0.f  },
    { "Soft/Felt", "soft",      "",   0.f,   1.f,   0.f  },  // BNK5: soft pedal / BNK4: quiet (felt) pedal
    { "Taps/Mech", "taps",      "%",  0.f,   100.f, 40.f },  // BNK5: key taps (def 40) / BNK4: mechanics (def 0)
    { "Sustain",   "sustain",   "",   0.f,   1.f,   0.f  },
    { "Sost/Behind","sostenuto","",   0.f,   1.f,   0.f  },  // BNK5: sostenuto / BNK4: felt from behind
    { "Hammers",   "hammers",   "%",  0.f,   100.f, 60.f },  // BNK5 only
    { "Pedals",    "pedals",    "%",  0.f,   100.f, 60.f },  // BNK5 only
    { "Resonance", "resonance", "%",  0.f,   100.f, 50.f },  // BNK5 only
};

// Format-specific default overrides applied after bank load.
inline void applyFormatDefaults(BankFormat format, float* params) {
    if (format == BankFormat::UprightBNK4) {
        params[kRoom] = 50.f;   // Upright default: half room
        params[kTaps] = 0.f;    // Upright default: mechanics off
        params[kHammers] = 0.f; // unused in BNK4
        params[kPedals] = 0.f;  // unused in BNK4
        params[kRing] = 0.f;    // unused in BNK4 (no resonator)
    }
}

} // namespace PKCubedPiano
} // namespace Fanfare
