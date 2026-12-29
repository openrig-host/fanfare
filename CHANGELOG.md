# Fanfare Changelog

Release history and version highlights for **Fanfare** ([latest releases](https://github.com/openrig-host/fanfare/releases)).

---

## v2.1.0: Grand 73, Doo-B & HotelBar Consoles, Smart Plugin Picker, Master MIDI Clock & 23 Languages

*Thanks to [@scottanious](https://github.com/scottanious/fanfare) for the macOS build-matrix workflow fix (PR #60).*

- **Built-In Instruments & Studio Consoles:** Added **Grand 73** Concert Piano, redesigned **Doo-B** B3 console with 4-circuit ADAA tube overdrive (122 Tube, 147 Grind, Lord Stack, Warm Iron), calibrated Leslie 122/147/760 physics and -9 dB headroom, and added the **HotelBar** Room 200A/73 studio UI (retaining the proven v2.0.2 Wurli/EP DSP engine). Fixed bundled patch categories and tamed excessive default reverb levels.
- **Smart Plugin Picker:** New 3-column responsive picker with deduplication, real vendor grouping, Favorites, Recents, format filter pills, and fuzzy initial search (`k8`, `p5`, `g73`), localized across all 23 bundled languages.
- **Master MIDI Clock & Click Routing:** Timestamped multi-port MIDI Clock Out, Beat-1 MIDI Clock Start (`0xFA`), major-3rd count-in click, EXT clock lock status badge, Tap Tempo sync, per-snapshot tempo, 5 selectable click tones (Woodblock, Rimshot, Cowbell, Beep, Soft Pulse), and per-channel multichannel click output routing.
- **Stage MIDI Ergonomics & Stability:** Per-controller velocity curves (`Soft`, `Linear`, `Hard`, `Max 127`) in Stage Setups, explicit Program Change (`1-128` + channel/Omni) song/snapshot picker, deferred reused-plugin `setStateInformation` deadlock fix, `SoundFontProcessor` variable-block-size fix, classic strip layout QUADRA clearance fix, and removal of the legacy hardcoded Channel 10 quick-load shortcut.
- **23 Languages & Smaller Binary:** Added **Bangla (`bn`)** across app, manual, website, and Stage Genie (24 total with English), fixed context-bleed translations across 22 locales, responsive mobile manual navigation, and gzip-compressed `BundledAssetsData.h` (-3.88 MB binary size).

---

## v2.0.1: Fanfare Sounds, Quadra Crossfade, Poloshirt FM Overhaul & Gig Notepad Practice

- **Fanfare Sounds (Unified 5-Engine Browser):** Browse curated stage patches across **Quadra**, **Doo-B**, **HotelBar**, **Hairspray**, and **Poloshirt FM** plus your own user presets from a single categorized browser, with empty-slot safety so you never accidentally overwrite a VST strip.
- **Quadra 4-Part Multi-Timbral Workstation & Seamless Crossfading:** Background bank staging with click-free 160 ms crossfading and dropped-layer fade-out so held notes keep ringing cleanly during patch changes. Includes an optional ~2 GB commercial-safe Sound Library download plus **36 bundled starter patches** (including the 4-part **Fantasia Quadra Pad**).
- **Poloshirt FM Redesign:** New **PLAY** mode with categories, search, origin filters (`DX7 / DX100 / TX81Z / USER / SYX`), and 8 live stage macros, plus a clean **EDIT** view with visual operator strips (draggable level bars), draggable envelopes, and a clickable algorithm diagram.
- **Gig Notepad Practice & Tablet HUD PDF Charts:** Per-song PDF chart viewer with **Dark-Stage Night Mode**, MIDI pedal/pad page turns, **A-B Practice Loop**, **75%/85%/100% Key-Lock slow-down**, and responsive **Tablet Stage HUD PDF mirroring** over Wi-Fi (PR #16, thanks to `scottanious`).
- **5-Format FOH Recorder, Live MP3 Strip Labels & Sparkle macOS Updates:** Record straight off the FOH bus to **16/24-bit WAV, 16-bit FLAC, or 192/320 kbps MP3**; cued/playing MP3 track titles now appear directly on console strip scribble tape; and signed & notarized macOS Universal builds include **Sparkle** auto-updates (PR #15, thanks to `scottanious`).
- **Stage Setups (`Rig -> Stage Setups...`) & Scale Harmony / Chord Trigger (`MIDI -> CHORD MAP...`):** Logical hardware roles for up to 31 MIDI controllers, per-device transpose/sustain invert, ASIO + FOH/IEM routing capture, diatonic Scale Harmony, and Ripchord `.rpc` Chord Trigger import.

---

## v1.86: Native VST2 & CLAP Hosting

- **VST 2.4 Hosting, Clean-Room:** Fanfare hosts `.vst` / `.dll` VST2 plug-ins through JUCE's VST2 host, compiled against Fanfare's **own clean-room interface headers** (`Source/Vst2SDK/`) with no Steinberg SDK file needed, bundled, or redistributed (see `NOTICE.md`). Scans standard system paths and custom folders, splits shell plug-ins (Waves and friends) into individual plug-ins, and supports transport sync via `audioMasterGetTime`.
- **Native CLAP Hosting:** `.clap` plug-ins (CLAP 1.2, MIT headers) are hosted as a first-class format: multi-plug-in binaries, audio ports and buses, note ports (MIDI and CLAP dialects, including MPE), parameters exposed to **MIDI Learn / parameter mapping**, state saved into songs, embedded editors on Windows and macOS, and the strict CLAP main-thread/audio-thread contract honoured.
- **One picker, one plug-in manager, one rig format:** VST3, VST2, CLAP, LV2 and AU all appear in the same searchable picker with format badges, share custom scan folders in `Rig -> Plugin manager...`, and round-trip through existing song files. See [docs/VST2_AND_CLAP_HOSTING.md](docs/VST2_AND_CLAP_HOSTING.md).

---

## v1.85: Per-Strip Solo, Controller Templates, B3 Drawbars & macOS Fixes

*Thanks to [@scottanious](https://github.com/scottanious/fanfare) for tracking down and fixing the macOS VST3 loading deadlock and Audio Unit window/bus issues in [PR #4](https://github.com/openrig-host/fanfare/pull/4).*

- **Per-Strip Solo & Deck Transport Icons:** Press **`S`** on any channel strip (or the `S` hotkey on the focused strip) to solo it instantaneously without altering mute groups or saving solo state; solo-cut strips show an amber rim, and MP3 decks use universal play/pause/stop icons matching the tablet HUD.
- **Controller Template Library & B3 Drawbar Awareness:** Start from 75+ built-in keyboard CC templates in `Rig -> Controller profile...`. Templates with a 9-drawbar row automatically teach the **Doo-B Organ** `Auto` CC mode to follow physical sliders directly.
- **Optional Feedback Pipe:** `Suggest a controller...` and `Send a feature request...` send one-way feedback without leaving Fanfare, with offline spooling and a remote kill switch (see `docs/privacy.html`).
- **Stage & Utility Polish:** Home-strip MP3 Play/Pause with smooth Xfade pause, IEM Click MIDI Learn, and Setlist `+ Song` path fix for subfolder/external songs.
- **macOS VST3 & Audio Unit Fixes:** Interactive macOS VST3 loads no longer deadlock on the message thread, Audio Unit editors open and resize within display bounds, and auxiliary bus layouts are preserved when setting sample rate and block size.

---

## v1.84: Live-Gig Stability, Off-Lock NAM/IR & Sample-Accurate Synths

- **Live-Gig Safety & Recovery:** Fixed the `engineWedged` buffer-clear ordering race, bounded `ScopedAudioQuietWindow` so a wedged DSP helper aborts cleanly instead of hanging the UI, fixed the Web API timeout use-after-free, and fixed Plugin Mirror going dark after its first stop.
- **Audio & DSP:** Moved `.nam` and `.wav` Cab IR loading off the audio lock (eliminating dropouts on preset/song loads), added sample-accurate MIDI sub-block dispatch to the Poly and FM synths, clamped FM sample rate, and added NaN scrubbing to `LushReverb`.
- **Data Integrity, Security & Docs:** Snapshots save history before overwriting, writes `.tmp` before rotating `.bak`, checks slot 4 in New Song reset, caps concurrent web connections with a 5s header deadline, verifies `yt-dlp` download integrity, and updates `privacy.html` and `NOTICE.md`.

---

## v1.83: MIDI Learn Overhaul, Live Mode & Stability Fixes

*Thanks to [@arinaitwedavi-art](https://github.com/arinaitwedavi-art/fanfare/tree/surface) for tracking down and fixing these MIDI learn, layout, and lifecycle issues in their Surface fork and sharing them back under GPLv3.*

- **MIDI Learn Overhaul:** Modeless CC Assignment Window (clicking a plugin knob no longer dismisses learn), `Learn Ch:` channel filter, `LAST CC` one-click fill, Quick Learn parameter-burst fix, and lock-free Fader/Mute/Swap CCs.
- **Layout, Window & Live Mode (`Ctrl+L`):** Hide tool rail/sidebar and collapse unused strips in one keystroke, independent `View` menu toggles, lowered minimum window size to `760x520`, dark Windows DWM frame.
- **Stage Behaviour & Engine Fixes:** Single-instance focus on relaunch, cleaner exit with 6s watchdog fallback, 2 MB underrun log rotation, Reopen Last Song on startup, Clear Strip action, WebSocket mixer push (`notifyMixerChanged()`), and automatic 2-channel FOH click fallback.

---

## v1.82: Plugin Manager, LV2 Support, Searchable Picker & Synth Polish

*Thanks to [@maarthome](https://github.com/maarthome) for the ideas and feedback behind the Plugin Manager, searchable picker, LV2 support, and built-in synth Minimize & Opacity controls.*

- **Plugin Manager (`Rig -> Plugin manager...`):** Custom VST3 / LV2 scan folders, search, `All / Enabled / Disabled` filter, individual enable/disable toggles, and `Rescan Now`.
- **Searchable Plugin Picker & One-Click Slot Removal:** Auto-focused picker with `All / Built-in / VST3 & LV2` tabs, Manufacturer filter, direct `.vst3` browse, and prominent Remove/Clear Slot.
- **Native LV2 Plugin Support:** Native LV2 hosting and scanning alongside VST3 and AU.
- **Built-In Synth Minimize & Opacity Controls:** Compact docked minimize bar and `100% / 82% / 65%` opacity toggle across all built-in synths.
- **Poloshirt FM 32-Voice Polyphony & Key-Sync / Sustain Fixes:** Doubled polyphony from 16 to 32 voices, fixed Osc Key Sync and Dual-layer voice aliasing, and separated physically held vs. sustain-held notes.
- **Readable Narrow Strips, Bigger Scaling & Snake-Wise Pedalboard:** Text Size up to +60%, UI Scale up to 175%, snake-wise 12-slot Pedalboard layout, and clean 2-second startup splash.

---

## v1.8: Native macOS, HotelBar Electric Pianos & Built-In FOH WAV Recorder

- **Native macOS Universal Build (`arm64` + `x86_64`):** CoreAudio & CoreMIDI, VST3 and AudioUnit (AU) hosting, automatic Windows-to-macOS VST3 song remapping, App Nap / display-sleep prevention (`IOPMAssertion`), native RAM telemetry, and POSIX crash backtrace logging.
- **HotelBar Electric Piano Overhaul (`Room 73` Rhodes & `Room 200A` Wurlitzer):** Rebuilt physical-modeling electric pianos with 14 vintage controls, onboard Tube Drive, Tremolo, 6-stage Phaser, Juno Chorus, Leslie 122, Ping-Pong Delay, Lush Room Reverb, and 12 factory presets.
- **Built-In FOH Main Output WAV Recorder & Audition Player (`REC` / `WAV`):** Lock-free 24-bit stereo WAV recording straight from Master FOH paired with a built-in Take Manager & Audition Player.
- **Stage Stability Fixes:** 4-in/2-out sidechain effect crash fix, deferred plugin unload outside the audio lock, and clean macOS exit.

---

## v1.74: Lower CPU, Same Sound

- **B3 Organ & Convolution Reverb CPU Reduction:** Non-uniform convolution partitions sized for the live audio buffer, fast tube preamp approximations (accurate below -115 dB), and lookup tables for scanner chorus, Leslie chorus, and ping-pong delay.
- **Engine Hardening:** Modularized settings, CPU topology, glitch telemetry, strip state, and web host, plus an expanded `selftest` suite and automated real-time safety scan.

---

## v1.73: Snapshots Rail, Permanent Setlist Bar & B3 Upgrades

- **Far-Right Vertical Snapshots Rail (`SNAPS`):** Collapsible rail switching strip mutes, FOH/IEM volumes, key ranges, transpose, DSP, and CC overrides in 0 ms with color tags, `1-9` hotkeys, MIDI PC learn, and glitchless recall.
- **Permanent Auto-Preloading Top Setlist Bar:** Decoupled from Snapshots with amber/green preload LEDs.
- **Fanfare B3 Organ Upgrades:** Walnut wood-grain console texture, retuned 10-band studio voicing, zero-cancellation Leslie spread, and smoother Slow Leslie swirl.
- **Stage Survival Utilities:** One-click `Reset Audio`, IEM-only Click Track / Count-In, and global Backup Keyboard Input Remap.

---

## v1.7: Tonewheel & Wavetable Edition

- **Doo-B / Fanfare B3 91-Tonewheel Organ & Dual Leslie 122:** Synchronous tonewheel generator, key-click, crosstalk, harmonic percussion, LC scanner vibrato/chorus, 4x-oversampled AO-28 tube preamp, Dual Asynchronous Leslie 122, external `SAT VST` / `LESLIE VST` inserts, and custom Drawbar CC Learn.
- **Hairspray / BLEEP-216 20-Bank 64-Frame Wavetable Engine (96 Presets):** 20 mipmapped wavetable banks with 7 Nyquist-safe mip levels and morphing via `MAN`, `LFO`, `RATE`, or `ENV`.
- **Web Remote Live Plugin Mirror & Bugfixes (v1.61-v1.7):** Experimental touch-enabled Live Plugin Mirror, Live Rack IEM fader fix, Song JSON `extra` preservation, atomic setlist saves, and live MIDI status readout.

---

## v1.60: The 1984 Keyboard Rig Edition

- **Poloshirt / CoplanDX Multi-Engine FM Synthesizer:** Five selectable hardware topologies (6-op DX7, 4-op DX21/DX100, 8-waveform TX81Z, Dual 2x4, Dual 2x6) powered by `msfa`, with 558 categorized vintage FM presets and `.syx` bulk dump import.
- **Hairspray / BLEEP-216 16-Voice Analog Polysynth:** Dual PolyBLEP DCOs, Sub + Noise, 12/24 dB Cytomic SVF filter, 6-voice stereo unison, analog drift, BBD Chorus, Stereo Delay, and LushReverb.
- **Multi-Synth Chain Stacking & Hybrid Strips:** Ready-to-play dual-engine `.orstrip` presets combining FM bells/mallets with analog pads.

---

## v1.52 - v1.55: Rig Doctor, Two-Phase Loader & Studio Themes

- **Rig Doctor (`Tools -> Rig doctor...`):** Static validation, `.bak` diffing, log stall scan, isolated VST3 dry-run testing, and surgical plugin disable/reset/remove without losing scenes or routing.
- **Deadlock-Free Two-Phase VST3 Loader:** Sequential STA init for UI-bound plugins followed by parallel MTA worker builds, with segmented `[X/N]` progress and non-blocking Cancel.
- **Studio Themes, Ribbon Sidebar & Save Version History:** 5 flat Studio palettes (`Studio`, `Studio Scarlett`, `Studio Sapphire`, `Studio Jade`, `Studio Daylight`), vertical icon rail, Global Controller Profiles, embedded 100% offline Help Manual, and rotating timestamped save history.

---

## v1.1 - v1.41: Core Console, USB Hotplug & Hybrid CPU Engine

- **Live USB Hotplug & Automatic ASIO Recovery (v1.3):** Detects unplugged interfaces/MIDI controllers, kills stuck notes, protects `audio_settings.xml`, and auto-reconnects when plugged back in.
- **Lock-Free Parallel DSP & Hybrid P-Core/E-Core Pinning (v1.2-v1.3):** Persistent real-time DSP helpers pinned to Performance cores with Core 0 interrupt shielding.
- **XRUNS Telemetry, Thermal Guard & Milestone Update Check (v1.41):** Clickable XRUNS diagnostics, CPU thermal/power-throttle alerts, and quiet milestone update checks.
