<div align="center">

# Fanfare

### A Windows, macOS & Linux (Experimental) VST3 / VST2 / CLAP / AU / LV2 host for live performance

[![Latest Release](https://img.shields.io/github/v/release/openrig-host/fanfare?sort=date&cacheSeconds=900&color=ed786a&label=Latest%20Release)](https://github.com/openrig-host/fanfare/releases/latest)
[![Platform](https://img.shields.io/badge/platform-Windows%20x64%20%7C%20macOS%20Universal%20%7C%20Linux%20x86__64%20(Experimental)-blue.svg)](https://github.com/openrig-host/fanfare/releases)
[![License: GPL v3](https://img.shields.io/badge/License-GPLv3-blue.svg)](https://www.gnu.org/licenses/gpl-3.0.html)

A mixer-based Windows, macOS & Linux (Experimental) VST3 / VST2 / CLAP / AudioUnit / LV2 host and MIDI router engineered for live stage performance.

[Download](#download) · [Quadraq Plugin](https://openrig-host.github.io/Quadraq/) · [Audio Demos](#hear-the-built-in-instruments--quadra-library) · [Getting Started](GETTING_STARTED.md) · [Manual](https://openrig-host.github.io/fanfare/manual.html) · [Stage Genie](https://openrig-host.github.io/fanfare/help.html) · [Features](#features) · [TestTube QA](#automated-verification-with-testtube) · [Release Notes](RELEASE_NOTES.md) · [Changelog](CHANGELOG.md) · [How It Works](#how-it-works) · [Tested Plugins](#tested-third-party-plugins-vst3-vst2-clap-lv2--au) · [Discuss](https://github.com/openrig-host/fanfare/discussions)

<br/>

![Fanfare v2.1 Live Mixer Interface](docs/fanfare_v2_console.jpg)

</div>

> ### No complicated signal routing diagrams. Just a console built to play.
>
> Most live hosts start with a blank canvas and a tangle of virtual patch cables. Fanfare gives you the mixer you already know: **strips, buses, and mains**.
>
> Every channel strip holds your instruments and plugins alongside built-in **audio DSP** (10-band EQ, compression, delay, chorus, reverb, IR loader, 12-slot NAM pedalboard) and **MIDI processors** (splits, transpose, arpeggiator, Scale Harmony, Chord Trigger, per-strip CC maps), feeding independent **FOH** and **IEM** mixes on a lock-free real-time engine with atomic, glitch-free song changes.
>
> DAWs are for writing. Node graphs are for wiring. **Fanfare is built to perform with you.**

---

## Hear the Built-in Instruments & Quadra Library

Although Fanfare is designed to drive your collection of VST/CLAP/AU/LV2 instruments for live use, it comes with six onboard stage instruments browsable from one unified **Fanfare Sounds** browser: **Grand 73 Concert Piano**, **Quadra** (a 4-part SF2/SFZ workstation with seamless background crossfading, a free commercial-safe Sound Library, and 36 bundled presets), **Poloshirt FM** (a 32-voice DX7/DX100/TX81Z-compatible FM synth), **Hairspray** (a 16-voice analog + wavetable polysynth), **Doo-B** (a 91-tonewheel B3 organ with Dual Leslie 122), and **HotelBar** (a physical-modeling Rhodes + Wurlitzer electric piano).

Zero external VSTs in these recordings. Every clip below was captured straight off Fanfare's built-in **FOH Mains Recorder** using only the onboard instruments and free Quadra sound packs.

**[Open the interactive audio player ->](https://openrig-host.github.io/fanfare/#listen)** *(GitHub README strips embedded `<audio>` tags, so click any clip below or open the interactive player above.)*

| Instrument | Demo | Length |
| :--- | :--- | ---: |
| **Quadra Workstation** *(Free Commercial-Safe Sound Library)* | [Fanfare Grand (Chateau Piano)](https://openrig-host.github.io/fanfare/audio/quadra-fanfare-grand.mp3) | 0:24 |
| **Doo-B Organ** *(91-Tonewheel B3 + Dual Leslie 122)* | [Doo-B B3 - With Just Enough Dirt](https://openrig-host.github.io/fanfare/audio/doo-b-b3.mp3) | 0:45 |
| **Quadra Workstation** *(jRhodes3d + Tube Amp & Delay)* | [Amped Rhodes](https://openrig-host.github.io/fanfare/audio/quadra-amped-rhodes.mp3) | 0:16 |
| **Quadra Workstation** *(NBO Tuba + GeneralUser Accordions)* | [Oktoberfest: Tuba and Accordions](https://openrig-host.github.io/fanfare/audio/quadra-oktoberfest.mp3) | 0:09 |
| **Quadra Workstation** *(Widescreen Synth Strings & Brass)* | [Blade Runner Analog Pad](https://openrig-host.github.io/fanfare/audio/quadra-bladerunner.mp3) | 0:20 |
| **HotelBar Electric Piano** *(Room 73 Rhodes)* | [HotelBar Rhodes](https://openrig-host.github.io/fanfare/audio/hotelbar-rhodes.mp3) | 0:44 |
| **HotelBar Electric Piano** *(Room 200A Wurlitzer)* | [HotelBar Wurli - Clean & Fast Leslie](https://openrig-host.github.io/fanfare/audio/hotelbar-wurli.mp3) | 0:45 |
| **Poloshirt FM** *(32-Voice DX7 / DX21 / TX81Z)* | [Poloshirt FM - DX-7 Electric Piano](https://openrig-host.github.io/fanfare/audio/poloshirt-fm-dx7-piano.mp3) | 0:22 |
| **Hairspray Analog** *(16-Voice Analog + Wavetable)* | [Hairspray - 1984 Jump Brass](https://openrig-host.github.io/fanfare/audio/hairspray-jump.mp3) | 0:11 |
| **Hairspray Analog** *(16-Voice Analog + Wavetable)* | [Hairspray - Arpeggiated Polysynth](https://openrig-host.github.io/fanfare/audio/hairspray-polysynth.mp3) | 0:21 |
| **Hairspray Analog** *(16-Voice Analog + Wavetable)* | [Hairspray - Analog Pad](https://openrig-host.github.io/fanfare/audio/hairspray-analog-pad.mp3) | 0:26 |

---

## What is Fanfare?

Fanfare is a native **Windows, macOS & Linux (Experimental)** live-performance host built around a real mixer console (**strips, buses, and mains**) rather than blank patch-cable canvases. Load your VST3, VST2, CLAP, AudioUnit (macOS), or LV2 instruments alongside Fanfare's onboard instruments, shape them with per-strip audio and MIDI processors, and send independent mixes to Front of House and your In-Ears.

> **Just want the onboard instruments in your DAW? Check out [Quadraq](https://openrig-host.github.io/Quadraq/).**
> We spun Fanfare's six onboard instruments (Grand 73 with Chateau Grand + PKCubed's Yamaha Church Grand & Family Upright/Felt, Tapedeck SF2/SFZ workstation, Doo-B B3 Organ, HotelBar Rhodes/Wurli EP, Poloshirt 6-op FM, and Hairspray VA) into a standalone **4-slot workstation plugin** (**VST3 · CLAP · AU · Standalone** for Windows, macOS Universal, and Linux). Same free GPL v3 license, zero DRM, and shares the optional ~2.3 GB Sound Library with Fanfare. **[Website & audio demos](https://openrig-host.github.io/Quadraq/)** · **[Download installers](https://github.com/openrig-host/Quadraq/releases)**.

### Mixer Architecture: Strips, Buses & Mains

- **24 fixed channel strips.** Every strip hosts up to 4 stacked layers (plugins, built-in instruments, or external MIDI-out) with per-strip Solo (`S`), Mute, vertical Console Scribble Tape (auto-showing cued/playing MP3 track titles), and gain.
- **Six flagship onboard instruments + Fanfare Sounds.** Browse curated stage patches across **Grand 73 Concert Piano**, **Quadra** (4-part SF2/SFZ workstation with seamless crossfading and redesigned Edit view), **Doo-B Organ** (91-tonewheel B3 studio console + Dual Leslie 122/147/760), **HotelBar Electric Piano** (physical-modeling Room 73 Rhodes & Room 200A Wurlitzer studio console), **Poloshirt FM** (32-voice DX7/DX100/TX81Z FM with PLAY/EDIT views and 560+ patches), and **Hairspray** (16-voice analog/wavetable polysynth with redesigned LIVE/EDIT views). Every knob, drawbar, and switch is CC-mappable.
- **Per-strip audio DSP.** Built-in noise gate, 10-band RTA POST EQ, compressor, stereo/tape delay, chorus, reverb, convolution IR loader, and a 12-slot NAM / TONE3000 pedalboard on every strip.
- **Separate FOH & IEM buses + 4 Aux Returns.** Every strip feeds independent Front-of-House (`1-2`) and In-Ear Monitor (`3-4`) mixes with per-strip IEM Trim, direct hardware outs (`5-8`), 4 Aux Returns, and bus-level Master FX.

![Fanfare Sounds Unified 5-Engine Browser](docs/fanfare_sounds_v2.jpg)

### Precision MIDI & Keyboard Control

- **Stage Setups (`Rig -> Stage Setups...`).** Map strips to logical hardware roles (up to 31 MIDI controllers) instead of raw USB port names, with one-tap Learn, per-device transpose, sustain polarity inversion, and ASIO/CoreAudio + FOH/IEM routing capture.
- **Knows your keyboard out of the box.** Pick from 78 built-in Manufacturer/Keyboard CC templates (Yamaha CK/YC/Montage/Reface, Roland RD-2000/A-88MKII, Korg Nautilus/nanoKONTROL, Kurzweil K2700/Forte, Arturia KeyLab, Nektar, Nord, Novation, M-VAVE SMK-25/SMC-Mixer, Behringer, and more) so every knob and fader is named automatically, and hardware drawbars drive the Doo-B Organ directly.
- **Per-strip MIDI processors.** Key-range splits, transpose, arpeggiator, octave harmonizer, 4-octave Scale Harmony & Chord Trigger (with Ripchord `.rpc` import), and 8-pad WAV sample triggers stay locked to each strip.
- **Smart CC routing & learn.** Per-slot MIDI channel filtering, modeless arm-then-wiggle CC learn, bidirectional MIDI controller feedback, latching switch mode, and A/B instrument swaps.
- **Hardware synths welcome.** Any strip slot can send filtered MIDI out to an external hardware module instead of hosting a plugin.

### Built for Zero-Drama Show Flow

- **Atomic song changes & setlist preloading.** Songs build in the background and swap atomically; if anything goes wrong, the current song keeps playing, and setlists preload the next song while you play.
- **No stuck notes & USB hotplug recovery.** Panic kills all MIDI within one audio block, and unplugged USB interfaces or MIDI keyboards auto-recover cleanly without falling back to laptop speakers.
- **Gig Notepad & Wireless Tablet Stage HUD.** Per-song PDF chart viewer with Dark-Stage Night Mode, MIDI pedal/pad page turns, A-B Practice Loop, 75%/85%/100% Key-Lock slow-down, and built-in Wi-Fi web server mirroring live charts, touch faders, songs, scenes, and Plugin Mirror straight to any iPad, tablet, or phone.
- **5-Format FOH Mains Recorder & Take Audition Player.** Lock-free, one-click recording straight off the FOH main bus to **16-bit WAV, 24-bit WAV, 16-bit FLAC, 192 kbps MP3, or 320 kbps MP3**, with built-in take audition playback.
- **Break music & IEM click built in.** Dual-deck in-RAM MP3 player with Auto-DJ crossfades, playlists, BPM sync, Broadcast Auto-Leveler, and cue trimming, plus an IEM-only click/count-in with MIDI Learn.
- **Compact standalone executable (under 50 MB).** All 6 onboard instruments, strip DSP, 78 controller templates, bundled language catalogs, offline manual, and tablet HUD live inside a single portable executable (Windows `.exe`, signed & notarized Universal macOS `.app`, or Linux binary) with zero external DLLs or bloat.

### Languages, Localized Manuals & Stage Genie

- **Zero-restart live language switching.** Flip between English and **23 bundled UI languages** (24 total with English) right from the top-bar globe button, `View -> Language`, or `Tools -> Settings` without restarting or interrupting audio:
  - বাংলা (`bn`), Deutsch (`de`), Ελληνικά (`el`), Español (`es`), Français (`fr`), हिन्दी (`hi`), Magyar (`hu`), Bahasa Indonesia (`id`), Italiano (`it`), 日本語 (`ja`), 한국어 (`ko`), Bahasa Melayu (`ms`), Nederlands (`nl`), ਪੰਜਾਬੀ (`pa`), Polski (`pl`), Português (`pt`), Русский (`ru`), ไทย (`th`), Filipino (`tl`), Türkçe (`tr`), Українська (`uk`), Tiếng Việt (`vi`), and 简体中文 (`zh`).
- **Desktop + Tablet Stage HUD parity.** Every catalog covers ~2,000 UI strings across the desktop console and the wireless **Tablet Stage HUD / Touch Mixer** (`hud:*`), with native OS font shaping for CJK and Indic complex scripts.
- **Localized Stage Survival Manuals & Stage Genie.** Full 31-section HTML **[Stage Survival Manuals](https://openrig-host.github.io/fanfare/manual.html)** with localized UI screenshots are published for every supported language, alongside **[Stage Genie](https://openrig-host.github.io/fanfare/help.html)** — a no-login help assistant grounded directly in the official manuals.
- **Easy native-speaker contributions.** Catalogs live in plain UTF-8 JSON (`i18n/<lang>.json`, plus live user overrides in `<AppData>/Fanfare/i18n/`), so native gigging musicians can review or refine stage terminology without touching C++.

---

## Quick Start

1. **Install Fanfare.**
   - **Windows:** Install with no SmartScreen warning from the **[Microsoft Store](https://apps.microsoft.com/detail/9mw95413hg69?hl=en-US&gl=CA)**, or grab the latest `.msi` / `.exe` / portable `.zip` from **[GitHub Releases](https://github.com/openrig-host/fanfare/releases/latest)** (most current; Store certification trails by a few days).
   - **macOS (Signed & Notarized):** Grab the **Universal (`arm64` Apple Silicon + `x86_64` Intel)** `Fanfare.app` bundle from **[GitHub Releases](https://github.com/openrig-host/fanfare/releases/latest)** and drop it into Applications. It is Apple Developer ID signed, notarized, and stapled with Sparkle auto-updates, so it opens cleanly with zero Gatekeeper warnings.
     - **macOS Microphone Authorization:** Click **Allow** when macOS prompts *"Fanfare would like to access the microphone"* so CoreAudio can read audio interface inputs (or toggle **Fanfare** ON under **System Settings -> Privacy & Security -> Microphone**).
2. **Set up audio, MIDI & your keyboard CC map.** From the Startup Welcome screen or **`Rig -> Audio & MIDI settings...`**, pick your **ASIO** driver (Windows), **CoreAudio** interface (macOS), or **ALSA / JACK** device (Linux) and enable your MIDI controller. Then click **`Keyboard CC maps...`** (or **`Rig -> Controller profile...`**) to select from 78 built-in controller templates.
3. **Load a song or fill a slot.** Pick a recent song on the Welcome screen, double-click a song in the left **Songs** sidebar, or click **`+`** on any channel strip slot to open **Fanfare Sounds**, load a built-in instrument, or add a VST3 / VST2 / CLAP / LV2 / AU plugin.
4. **Set key ranges and MIDI mappings.** Open the strip **`...`** menu for **Note range & transpose**, or click **`CC`** to open the CC Assignment Manager.

> The full walkthrough is in **[GETTING_STARTED.md](GETTING_STARTED.md)**, the **[Stage Survival Manual](https://openrig-host.github.io/fanfare/manual.html)**, and **[Stage Genie](https://openrig-host.github.io/fanfare/help.html)**. See **[RELEASE_NOTES.md](RELEASE_NOTES.md)** for musician-facing release notes, **[CHANGELOG.md](CHANGELOG.md)** for the full technical changelog, and **[ROADMAP.md](ROADMAP.md)** for what is shipping next.

---

## Features

### The Rack
- **24 fixed slots.** One strip per slot, always in the same order.
- **FOH, IEM, and direct outs.** Separate FOH (1-2) and IEM (3-4) levels, mutes, and enables on every slot, 4 Aux Returns, plus direct hardware outputs (5, 6, 7, 8).
- **Input channel modes.** Switch any slot between Stereo, Mono (L+R), Mono (Left), and Mono (Right).
- **Per-slot MIDI routing.** Global default or per-strip multi-device routing and Stage Setups aliases.
- **4-layer instrument stacking.** Stack plugins, built-in instruments, or MIDI-out layers in one strip, each with its own level, note range, and bypass.

### Songs, Scenes, and Setlists
- **Songs (Rigs).** Full setups saved as human-readable, versioned JSON with automatic `.bak` backups and timestamped version history.
- **Snapshots Rail (`SNAPS`).** 0 ms recall of strip mutes, FOH/IEM volumes, key ranges, transpose, DSP, and CC overrides with `1-9` hotkeys and MIDI PC learn.
- **Setlists.** Ordered song lists with one-click load and automatic background preload of the next song.
- **Atomic transitions & rollback.** New rigs build and test off-thread, then swap atomically; if anything fails, the current rig keeps playing.

### DSP and Effects
![Channel Strip DSP](docs/channel_strip_dsp.png)

- **Channel strip on every slot.** Noise gate, 10-band Graphic EQ (Independent & Curve-Link modes), compressor with live gain-reduction meter, stereo/ping-pong/mono/tape delay with Tap Tempo, chorus, reverb, per-strip IEM Trim, convolution IR loader (6 built-in spaces + custom `.wav`), and 12-slot NAM / TONE3000 pedalboard.
- **Musette detuner.** Accordion-style MM (2-reed) and MMM (3-reed) detuning that keeps the attack dry, plus "TEMU Musette" for deliberately cheap, wild detune.
- **Sampler, Arpeggiator, Scale Harmony & Chord Trigger.** 8-pad WAV sampler with waveform editor, BPM-locked arpeggiator, octaver, 4-octave visual harmonizer, and Ripchord `.rpc` import.
- **Master FX.** Bus-level reverb, EQ, and compression on the main buses.

### Reliability & Real-Time Engine
- **Lock-free Parallel Work-Sharing DSP & Hybrid CPU Pinning.** Persistent real-time DSP workers pinned to Performance cores (with Core 0 interrupt shielding), keeping UI, disk streaming, and background preloading on Efficiency cores.
- **Live USB Hotplug & ASIO Auto-Recovery.** Detects disconnected interfaces or MIDI controllers, kills stuck notes, protects `audio_settings.xml`, and reconnects automatically when plugged back in.
- **Out-of-process Plugin Scanning & Rig Doctor.** Bad plugins are quarantined automatically; **Rig Doctor** (`Tools -> Rig doctor...` or `tools/rig_doctor.ps1`) diagnoses and repairs broken song files in place without losing scenes or routing.
- **One-Click XRUNS Telemetry & Thermal Guard.** Click `XRUNS:` in the bottom bar anytime to inspect `audio_underrun_log.txt`, with background thermal/power throttle alerts.

### Where your data lives
Everything is stored locally under `%APPDATA%/Fanfare/` (Windows), `~/Library/Application Support/Fanfare/` (macOS), or `~/.config/Fanfare/` & `~/.local/share/Fanfare/` (Linux):

| Folder | Contents |
|---|---|
| `songs/` | Rig files (`.json`) |
| `sets/` | Setlists |
| `strips/` | Reusable channel strip bricks (`.orstrip`) |
| `history/` & `backups/` | Timestamped version history snapshots & rotating `.bak` copies |
| `settings/` | Preferences, audio setup, Stage Setups, and global `controller_profile.json` |

---

## How It Works

```
                       Keyboard
                                │ MIDI
                                ▼
        ┌──────────────────────────────────────┐
        │            Fanfare Engine            │
        │   ┌─────┬─────┬─────┬─────┬─────┐   │
        │   │ S0  │ S1  │ S2  │ S3  │ ... │   │  <- Linear rack
        │   │ Mon │Kbd  │Organ│VSTi │Aux  │   │     (no cables)
        │   └─────┴─────┴─────┴─────┴─────┘   │
        │         │ FOH       │ IEM            │  <- Dual bus
        │         ▼           ▼                │
        │   Master FOH    Master IEM           │
        │     FX bus        FX bus             │
        └──────┬──────────────┬────────────────┘
               │              │
               ▼              ▼
           FOH Out        IEM Out
```

**What happens when you change songs:**

1. `SetlistManager` calls `RigTransitioner::transitionToFile(nextSong)`.
2. `RigBuilder` loads the new rig's plugins in parallel on worker threads (with sequential GUI-thread init for plugins that require it).
3. Each new plugin is configured, prepared, and state-restored off-thread into a staging cache.
4. The transitioner takes the lock, swaps pointers, and releases it.
5. The old rig unloads off the audio thread. The new one is live.
6. If anything failed along the way, the swap never happens and the current rig keeps playing.

---

## Tested Third-Party Plugins (VST3, VST2, CLAP, LV2 & AU)

Fanfare handles the quirks of major plugin vendors automatically: Native Instruments and Roland plugins initialize on the GUI thread, out-of-process scanning quarantines bad plugins, and plugins that throw or hang during load are caught and skipped. These third-party plugins are **not bundled with Fanfare**, but are confirmed working and routinely used on stage:

| Plugin | Vendor | Format | Type |
|---|---|---|---|
| **HALion 7** | Steinberg | VST3 | Flagship sampler & synth workstation |
| **HALion Sonic** | Steinberg | VST3 | Multi-timbral workstation |
| **Surge XT & Surge XT Effects** | Surge Synth Team | **CLAP** & VST3 | Open-source hybrid synthesizer & FX |
| **Kontakt / Kontakt 7 / Kontakt 8** | Native Instruments | VST3 | Sampler |
| **Komplete Kontrol** | Native Instruments | VST3 | Instrument host / wrapper |
| **Massive & Massive X** | Native Instruments | VST3 | Wavetable synthesizers |
| **Super 8** | Native Instruments | VST3 | Analog-style polysynth |
| **Replika XT & Flair** | Native Instruments | VST3 | Delay & flanger FX |
| **Supercharger GT & Vari Comp** | Native Instruments | VST3 | Tube & bus compressors |
| **Enhanced EQ, Passive EQ & Solid EQ** | Native Instruments | VST3 | Studio equalizers |
| **Omnisphere** | Spectrasonics | VST3 | Power synth |
| **Hammond B-3X** | IK Multimedia | VST3 | Tonewheel organ, with split & pedal note-range filters |
| **SampleTank 4** | IK Multimedia | VST3 | Sound & groove workstation |
| **Syntronik 2** | IK Multimedia | VST3 | Vintage synth collection |
| **MixBox** | IK Multimedia | VST3 | Channel strip and multi-FX |
| **TR5 Metering, British & White Channel** | IK Multimedia | VST3 | Metering & console channel strips |
| **JUNO-106** | Roland Cloud | VST3 | Polysynth |
| **JUPITER-8** | Roland Cloud | VST3 | Polysynth |
| **XV-5080** | Roland Cloud | VST3 | PCM rompler |
| **ZENOLOGY** | Roland Cloud | VST3 | ZEN-Core synth |
| **DX7 V** | Arturia | VST3 | FM synthesizer |
| **Jun-6 V** | Arturia | VST3 | Polysynth |
| **OP-Xa V** | Arturia | VST3 | Analog polysynth |
| **Stage-73 V2** | Arturia | VST3 | Rhodes electric piano |
| **Wurli V2** | Arturia | VST3 | Wurlitzer electric piano |
| **Chorus JUN-6, Rev PLATE-140 & Rotary CLS-222** | Arturia | VST3 | Chorus, plate reverb & rotary FX |
| **Pre 1973, Pre TridA, Bus EXCITER-104, FORCE & PEAK** | Arturia | VST3 | Preamps & bus processors |
| **EZkeys 2** | Toontrack | VST3 | Pianos |
| **UVI Workstation** | UVI | VST2 | Sampler |
| **Vaults** | The Crow Hill Company | VST3 | Free orchestral & keys instruments |
| **Waves (WaveShell1-VST3)** | Waves | VST3 | Mixing & mastering shell plugins |
| **Blue3 Organ** | Cherry Audio | VST3 | Tonewheel organ |
| **PolyMax** | Universal Audio | VST3 | Polysynth |
| **bx_meter & bx_console Focusrite SC** | Brainworx | VST3 | Metering & channel strip |
| **mvMeter2** | TBProAudio | VST2 | VU / loudness metering |

### Hardware

Used on stage with:

- **MIDI controllers:** Yamaha CK88, Roland RD-88, Nektar LX61+, Arturia KeyLab 88 Essential. Any class-compliant USB MIDI keyboard works.
- **Audio interfaces (ASIO / CoreAudio):** Yamaha Steinberg USB ASIO (CK88), Behringer UMC1820, Behringer UMC204HD, AKAI EIE Pro. Any interface with an ASIO or CoreAudio driver works.

---

## Download

- **Windows 10/11 (x64), Microsoft Store (Signed):** [**Get Fanfare Live on Microsoft Store**](https://apps.microsoft.com/detail/9mw95413hg69?hl=en-US&gl=CA) *(zero SmartScreen warnings; Store certification trails GitHub by a few days)*
- **Windows 10/11 (x64), GitHub Releases (Most Current):** [**Download Latest from GitHub Releases**](https://github.com/openrig-host/fanfare/releases/latest) *(`.msi` installer, standalone `Fanfare.exe`, and portable `.zip`; unsigned, click More info -> Run anyway)*
- **macOS Universal (Apple Silicon + Intel, Signed & Notarized):** [**Download Latest from GitHub Releases**](https://github.com/openrig-host/fanfare/releases/latest) *(Apple Developer ID signed and notarized with Sparkle auto-updates; zero Gatekeeper warnings)*
- **Linux (x86_64, Experimental):** [**Download Experimental Nightly**](https://github.com/openrig-host/fanfare/releases/tag/nightly) *(`Fanfare-nightly-Linux-x86_64-Experimental.tar.gz`, Ubuntu 24.04+, ALSA/JACK, VST3/LV2/CLAP hosting; unpack and run `./run-fanfare.sh`)*

> GitHub Actions CI runs Windows and macOS verification builds and unit tests on every push to `trunk`. Official ASIO-enabled Windows releases and signed/notarized macOS Universal releases are published directly to [GitHub Releases](https://github.com/openrig-host/fanfare/releases).

### Building it yourself

> **ASIO SDK licensing:** Steinberg licenses the ASIO SDK under either its proprietary license or GPL v3, and Fanfare is GPL v3. JUCE 8.0.12 ships the three ASIO headers inside its audio module (`C:\JUCE\modules\juce_audio_devices\native\asio\`: `asio.h`, `asiosys.h`, `iasiodrv.h`) and uses them by default. If they're missing, download the SDK from the [Steinberg Developer Portal](https://www.steinberg.net/developers/) and copy those three files in.

You'll need Visual Studio 2022+ (Desktop development with C++), CMake, and [JUCE 8.0.12](https://juce.com) at `C:\JUCE`:

```powershell
cmake -S . -B build -G "Visual Studio 18 2026" -DJUCE_ROOT=C:/JUCE
cmake --build build --config Release --target Fanfare selftest
```

Output is at `build\Fanfare_artefacts\Release\Fanfare.exe`.

For macOS builds, Visual Studio 2022 generator flags, and troubleshooting, see **[BUILDING.md](BUILDING.md)**.

For architecture, internal contracts, and the engineering roadmap, see the **[Fanfare software manual](Source/docs/README.md)**.

---

## Releases vs. Nightlies

- **Recommended Releases (roughly weekly):** Tagged `vX.Y.Z` builds that have been tested on real rigs and are signed/notarized on macOS (and published to the Microsoft Store on Windows). **For gigs, rehearsals, and performances, stick to Recommended Releases.**
- **Nightly Builds (rolling pre-release):** Built automatically from `trunk` with the latest fixes and features. They are intended to be functional and safe, and you can roll back to the latest Recommended Release anytime (song files stay backwards-compatible), but use them for early testing and rehearsals rather than show night.

---

## Built-In Diagnostics & Logging

Fanfare writes local diagnostic logs (`OpenRig_log.txt` and `audio_underrun_log.txt`) that have been a core part of stabilizing the app over the last year — capturing real glitches, buffer underruns, quarantined plugins, and crashes both in testing and out on gigs.

- When something hiccups or goes wrong, those logs let you pinpoint why instead of guessing (click `XRUNS:` in the bottom bar anytime to inspect underruns, or run **Rig Doctor** on a broken song file).
- **Coming next — Audio & Crash Doctor:** an opt-in diagnostic screen that analyzes your log **only when you ask it to**, explains likely causes (driver stalls, DSP overload, bad plugins, or Fanfare bugs), and gives you the option to share a scrubbed report with the developers. Nothing is ever sent automatically, and every log you choose to share directly makes Fanfare more solid for everyone.

---

## Automated Verification with TestTube

Fanfare's regression and release checks are backed by **[TestTube](https://github.com/openrig-host/TestTube)** — our companion open-source (GPL v3) verification framework.

TestTube brings existing test tools together (including Fanfare's CTest targets, offline audio render harness, real-time audio-path scanner, and persistence/preload tests), identifies tests relevant to a code change, and records repeatable pass/fail/unverified evidence against the code and requirements being checked.

- **Change-aware & fail-closed:** Maps git diffs to affected tests and contracts, retains mandatory smoke/critical tiers, and falls back conservatively to the full suite whenever build or policy files change.
- **Clear evidence:** Every run produces structured JSON receipts, JUnit XML, and Markdown reports showing exactly what was tested, what passed or failed, and what still requires hardware verification.
- **Fanfare integration:** Manifest and policy definitions live in [`qa/testtube/`](qa/testtube/README.md).

---

## License

**Fanfare is licensed under the [GNU General Public License v3.0](LICENSE).**

GPL v3 was picked on purpose. Steinberg offers the ASIO SDK under GPL v3 as an alternative to its proprietary license, so licensing Fanfare the same way keeps the ASIO builds legal to share.

- You can use, study, change, and share Fanfare, including the ASIO builds.
- If you **distribute** a modified version, as a binary or as source, you must release your changes under GPL v3 too.
- The ASIO headers aren't stored in this repo; they ship inside JUCE as described in [BUILDING.md](BUILDING.md).

## Credits

Built with [JUCE 8](https://juce.com) and supported by a growing community of gigging musicians and contributors on GitHub.

**Always free, and worth every penny.**
