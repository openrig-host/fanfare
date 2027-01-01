# Roadmap

The README says what Fanfare is. This file says what comes next. Statuses
are honest and dated. **Done** means it shipped in a release. **In flight**
means a PR or branch exists but is not yet merged on `trunk`. **Planned**
means decided and not started. **Open** questions get answered when the
work starts.

Audited against `origin/trunk` @ `f5f688d4b` (`v2.1.0` + PR #59) on 2027-01-01.

---

## 0. Current focus — `2.1.x` stabilization (keep the engine, harden ownership)

A full source audit of `v2.1.0` (`f5f688d4b`) confirmed the core engine
design is worth keeping: quiet-window synchronization, parallel DSP with
inline participation and hang containment, patch-remain draining, isolated
plugin scanning/quarantine, independent FOH/IEM buses, and predecoded
backing-track playback. The defects found are distributed ownership gaps
where two subsystems independently decide song identity, worker lifetime,
chain occupancy, MIDI release ownership, or buffer capacity.

**Policy:** Avoid a broad monolithic `2.1.1` rewrite. Ship small,
independently verifiable, rollback-safe patch PRs that preserve song/strip
JSON compatibility, routing/MIDI semantics, persistent strips, and
Windows/macOS support. Every release follows
[release-policy.md](Source/docs/specs/current/platform/release-policy.md)
(mandatory Gig Risk Header, CTest + offline probes, CI green, bidirectional
`v2.1.0` <-> `v2.1.x` JSON readability).

### Execution queue

| Batch / Target | Scope | Status | Tracking |
|---|---|---|---|
| **A0 — Baseline** | Verify every audit finding against `f5f688d4b`, record toolchain/deps (MSVC 19.51, JUCE 8.0.12 + ASIO), run CTest (3/3 pass) + isolated MIDI & `RackSlot` probes | **Done** | Verified 2027-01-01; Appendix A MIDI probe reproduced 3/3 failures live, `RackSlot` probe reproduced 2/2 failures live |
| **A1a (`v2.1.1`)** | Truthful song recall outcome: `applyRig()`/`clearAllRacks()` return `bool` + `committedRackId`, `RigTransitioner::Result` + `PendingMutation` CAS, `cancelledBeforeStart`, `songSessionGeneration` bump on Clean Slate clear-then-fail, `--song-recall` tests & contract updates | **Merged on trunk** | [PR #62](https://github.com/openrig-host/fanfare/pull/62) (merged `732524c17`; Windows ASIO + macOS arm64 green) |
| **Hotfix G2 + G1 (`v2.1.1` fast-lane)** | **G2:** Grand 73 persistence in `RackSlot::getChainSize()` and all 6 `RigSerializer.cpp` typed song/strip codec paths.<br>**G1:** Bounded lock-free 128-entry `std::array<std::atomic<int>, 128>` CC passthrough remap table eliminating cross-lock UB. | **CI green** | [PR #63](https://github.com/openrig-host/fanfare/pull/63) (`fix/v211-grand73-persistence-and-cc-race`, Windows ASIO + macOS arm64 green; local CTest 3/3 + `--hotfix-g1-g2` 8/8 pass) |
| **A1b** | Generation-scoped private `PreloadBatch`, content-hash matching on promotion, consumption metadata validation (`path`, `state`, `sampleRate`, `maxBlockSize`), and stop caching failed `setStateInformation` restores | **Planned** | `SetlistManager.h`, `RigBuilder.h`, `RigTransitioner.h`, `FanfareEngine.{h,cpp}` |
| **A2 (`v2.1.2`)** | **A2a:** Cancel/join preloader & scanner before teardown and retain shared host services for abandoned timed-out plugin builds (reproduced live during A1a test timeout).<br>**A2b:** Copy hardware inputs to owned scratch before worker dispatch; validate buffer capacity before bus clears or MIDI consumption; eliminate in-render `masterFxScratch.setSize`. | **Planned** | Prior art: `origin/codex/refactor-preload-shutdown` (`fa5e30ca3`) |
| **A3 remainder (`v2.1.3`)** | Single-owner module exclusivity (eliminate zombie built-ins & render shadowing, respect Grand 73/SoundFont shared backing); complete remaining 3-to-4 chain migration sites (panic, `setSwapPair`, preloader, aux restore, orphan editors, key nav, swap picker). *Strip collapse is already 4-slot clean on `f5f688d4b`.* | **Planned** | G1 & G2 split out into fast-lane PR #63 |
| **A4 (`v2.1.4`)** | Unified bounded per-strip MIDI release ledger keyed by `(deviceBit, channel, rawNote) -> emittedPitch`; per-device sustain rescue; stall recovery parity; preserve releases across quiet windows; extend `OfflineProbes` to per-device MIDI streams | **Planned** | `SlotPatchRemain.h`, `FanfareEngine.h`, `MainComponent.cpp` |
| **A5 (`v2.1.5`)** | Five independent P1/race PRs:<br>• **A5a:** Remote media-bank snapshot race (`Mp3PlayerProcessor.h`, `OpenRigWebServer.cpp`)<br>• **A5b:** MIDI feedback selector/swap/dedup, Pedalboard param label, locked catalog snapshots, serialized `known_plugins.tmp` writeback, plugin metadata off `pluginLock`<br>• **A5c:** Nested subgroup serial/parallel parity, overlapping FOH/IEM offset warning, click scratch > 2048 frames, meter tap clarity<br>• **A5d:** Modal shortcut isolation (Space behind overlays) + dormant Windows power scheme teardown (`FANFARE_POWER_SCHEME_MGMT`)<br>• **A5e:** Outbound MIDI delivery & clock reliability — decouple MIDI output open/close from RT send (`midiOutputLock` try-lock in `FanfareEngine.h:1015-1058` currently drops external note-offs, sustain, CC/PC, and skips `clockOutGen.generateBlock`), add bounded preallocated outbound queue with per-event-category delivery/overflow/disconnect policies and drop/late telemetry (verified via MIDI loopback) | **Planned** | Partial prior art for A5c: `origin/codex/refactor-output-routing` (`7f0a1ee41`). A5e added from 4th-reviewer (Qwen) audit & verified on `f5f688d4b` |

### 0.1 Continuous verification and engine reliability

**Status:** In development

Fanfare is undertaking a comprehensive architectural hardening programme
informed by four independent engine audits. Alongside this work, we are
developing [TestTube](https://github.com/openrig-host/TestTube), an
independent, open-source software verification framework designed for
continuous testing in both conventional and AI-assisted development
workflows. Fanfare serves as its first reference implementation.

Planned and in-progress verification capabilities:

- Automated unit, integration and regression testing.
- Real-time audio safety and concurrency verification.
- Adaptive test selection based on code changes.
- Deterministic audio and MIDI correctness testing.
- Plugin failure and recovery testing.
- Performance and resource consumption benchmarking.
- Long-duration simulated live performances.
- Independent pass/fail verification and release acceptance criteria.

TestTube complements — it does not replace — physical rig testing before
Recommended Releases. The goal is not merely to fix existing defects, but
to prevent their reintroduction as Fanfare evolves, publishing measurable
verification results as the infrastructure matures.

| What players need | Status |
|---|---|
| Updates don't reintroduce previously fixed bugs | **In development** |
| Engine changes undergo automated regression testing | **In development** |
| Performance regressions are detected before release | **Planned** |
| Releases have documented, reproducible verification results | **Planned** |

---

## 1. Next minor — `2.2.0` resource ownership & deterministic transitions

Starts after `2.1.x` P0/P1 gates pass and before-benchmarks are captured
(startup time, working set/private bytes, idle thread count, DB query count,
bank scans, callback p99/p99.9/max):

- **Shared media catalog & lazy decks:** single `LibraryDatabase`/bank cache
  owner (no startup settings writes during hydration), lazy per-strip
  `Mp3PlayerProcessor` creation (removing 56 idle startup threads and ~35 MiB
  idle buffers), audio-owned playback timeline with block-boundary commands
  (eliminating `AudioTransportSource` contention and message-thread marker
  jitter), and retiring unlocked `getPlaylist()`.
- **Lazy chain modules & negotiated scratch:** off-thread first-use
  allocation replacing 784 eagerly constructed module objects across 28
  strips; negotiated capacities + non-allocating views.
- **Deterministic warm song preparation:** explicit `Prepared | ReusePending |
  Degraded | Committed` statuses; dual-instance preload for changed
  same-plugin patches when RAM permits, or per-strip isolation during
  unavoidable reuse.
- **Indirect callback & callable lifetime audit (from 4th-reviewer audit):**
  inspect all indirect calls originating on the audio thread (starting with
  `RackSlot::midiRouteCallback` -> `FanfareEngine.cpp:104` `slots[targetSlot]->injectMidi(buffer)`),
  confirm zero alloc/block/IO and safe lifetime/replacement, document the
  RT contract, and strengthen `tools/scan_audio_path.py` beyond regexes.
- **Transition telemetry & tablet polling:** measure callback deadlines and
  underruns independently of the 500 ms post-load suppression window; gate
  5 Hz mixer signature checks on active client count; clarify
  `getCallbackLock()` ownership.

---

## 2. Follow-up — `2.3.x` incremental architecture consolidation

Behavior-preserving cleanups strictly after `2.2.0`:

- **Incremental decomposition of `FanfareEngine` and `MainComponent`
  (expanded from 4th-reviewer audit):** separate subsystem ownership and
  interfaces — not just splitting lines into `.cpp` files — toward clear
  owners for Audio Render, MIDI Router, Rig Transition Manager, Plugin
  Lifecycle, Mixer & Output Router, Media Service, Engine Telemetry, and
  State Persistence.
- Single tagged/owned `ChainSlot` entry with unified metadata, parameter,
  and editor lifecycle (preserving JSON formats).
- Factor shared chain render preamble/postamble in `RackSlot.h` with
  bit-exact parity tests.
- Replace shared mutable static invalid-slot fallback in
  `RackSlot::getChainSlotSettings`.
- Deduplicate scene capture and first-free-slot lookup; fix MIDI Out
  indentation; replace biased per-call shuffle RNG with uniform `N-1`
  selection; progressively move heavyweight header bodies to `.cpp` files.

---

## 3. Ongoing — Engineering maturity & permanent regression programme

Continuous investment alongside feature and stabilization work (elevated
from the 4th-reviewer audit):

- **Permanent automated suite covering:** MIDI routing (device isolation,
  sustain, transpose, note ownership), Patch Remain (held notes, scene
  changes, release rescue), scene transitions (cancellation, failed loads,
  stale preload), serialization (every instrument & chain position), plugin
  hosting (failed init, timeouts, shutdown), parallel DSP (serial vs
  parallel equivalence), RT safety (allocations, contention, buffer
  capacity), MIDI output (clock timing, note delivery, disconnect
  recovery), media playback (loop boundaries, seeking, concurrency), web
  API (auth, concurrent requests, state consistency), and performance
  (startup time, idle memory, CPU, transition latency).
- Long-duration reliability soaks, performance regression tracking, and
  physical live-rig validation before Recommended Releases.

---

## 4. Shipped milestones (summary through `v2.1.0` + PR #59)

- **Reliability & hosting (`v1.89`):** Out-of-process plugin scanner
  (`--scan-plugin`) with watchdog timeout and auto-quarantine, dead-man's-pedal
  crash-on-load quarantine, zero-latency stereo-linked brickwall
  `MasterOutputLimiter` on FOH/IEM, VST3/LV2/VST2.4/CLAP (+ AU on macOS).
- **Mixing & stage workflows (`v1.85`–`v2.1.0`):** Per-strip solo, 75+
  embedded controller templates, On-Load MIDI (PC/CC/SysEx), bidirectional
  MIDI CC feedback, Stage Setup shared MIDI controls unified across songs
  (PR #59), 23-language UI localization, Smart Plugin Picker, Master MIDI
  Clock & tap tempo.
- **Built-in instruments (`v1.90`–`v2.1.0`):** Grand 73 Concert Piano,
  Doo-B Organ studio console, HotelBar EP studio console, Quadra SF2/SFZ
  workstation (Cloud Sound Library + dual-layer Part A/B + FX), Poloshirt
  FM, Hairspray synth, Pedalboard + NAM.

---

## 5. Longer-term product ideas (not started)

None of these is committed to a date:

- **Native SFZ streaming engine** alongside SF2 compilation.
- **True mid-set runtime plugin crash isolation** (out-of-process live
  audio hosting with shared-memory IPC — separate architecture project).
- **ChordPro lyric/chord charts** synced to song playback.
- **Multi-track stems** (streaming, not RAM-resident).
- **Rig edit undo.**
- **WiringView** read-only routing diagram.
- **In-app feedback/template requests** to the existing server endpoint.
- **MP3 player passage slow-down / time-stretch & A-B loop:**
  pitch-preserving tempo reduction and quick A-B passage looping right in
  the MP3 player for woodshedding and learning tricky sections during
  rehearsal (extending the existing Gig Notepad A-B loop / 75%/85%
  key-lock controls).
- **Master MIDI Clock Phase 2/3:** internal synth/delay/arp tempo sync,
  optional per-song tempo maps and MTC output.

## Not planned (for now, with reasons)

- **Linux.** macOS Universal is already supported; revisit if enough players ask.
- **A patch-cable node graph.** The mixer is the identity of the app.
- **Gamified warmups and lesson modes.** No streaks, scores, or tutor
  gimmicks — Fanfare is a gig and rehearsal tool.
- **Multitrack per-strip recording.** The FOH WAV recorder covers the gig.

## Releases

Channel and version rules live in
[release-policy.md](Source/docs/specs/current/platform/release-policy.md):
`trunk` feeds the rolling `nightly` pre-release; public Recommended
Releases (`vX.Y.Z`) are promoted from rig-tested commits; crash/data-loss
patches (`vX.Y.Z+1`) ship any day. Windows ships from the Microsoft Store
and GitHub Releases; macOS ships from GitHub Releases as
`Fanfare-v<version>-macOS-Universal.zip`.
