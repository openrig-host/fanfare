#pragma once

#include "QaTypes.h"

namespace Fanfare::QA {

// Offline engine & DSP probes. Runs entirely without audio hardware by
// driving a local FanfareEngine through processAudio() exactly like
// tools/selftest.cpp does. Safe to call from the message thread before the
// UI sweep; takes a few seconds at most.
//
// Covers:
//   - Per-instrument Note-On render probes (Quadra, Doo-B B3, HotelBar EP,
//     Hairspray, Poloshirt FM, Sampler, Pedalboard): non-zero RMS, finite
//     samples, peak within limiter bounds.
//   - Panic decay (Note-On + Sustain CC64, then panic) to silence.
//   - FOH/IEM bus isolation under per-strip IEM trim changes.
//   - Strip DSP chain smoke test (gate, EQ, comp, delay, reverb, musette, IRs).
//   - MIDI FX & note-range filtering (transpose, octaver, harmony, range).
//   - Song JSON save/clear/reload round-trip.
void runOfflineProbes(ProbeReport &report);

} // namespace Fanfare::QA
