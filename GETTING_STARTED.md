# Getting Started with Fanfare (Windows & macOS Live Host)

Welcome to **Fanfare**! Fanfare is a standalone live-performance **VST3 / VST2 / CLAP / AudioUnit / LV2** host built for **Windows 10/11 x64** and **macOS Universal (Apple Silicon & Intel)**. This guide walks you through your first 5 minutes with Fanfare: launching the app, configuring audio & MIDI, playing the six built-in instruments (**Grand 73 Concert Piano**, **Quadra**, **Doo-B Organ**, **HotelBar Electric Piano**, **Poloshirt FM**, **Hairspray**), recording straight from FOH, and tuning your machine for dropout-free stage performance.

---

## 1. Download & Launch

1. Go to the [Fanfare Releases Page](https://github.com/openrig-host/fanfare/releases/latest) (or the [Microsoft Store](https://apps.microsoft.com/detail/9mw95413hg69?hl=en-US&gl=CA) for signed Windows installs).
2. **Windows:** Install the `.msi` or download the standalone `Fanfare.exe` / portable `.zip`, place it in any local folder, and double-click to launch.
3. **macOS:** Download the signed and notarized Universal `Fanfare.app` bundle (`arm64` + `x86_64`) and drag it into **Applications**. It includes Sparkle auto-updates and opens cleanly without Gatekeeper workarounds.
   - **Microphone authorization:** macOS treats audio interface inputs as "Microphone" access. Click **Allow** when prompted, or enable **Fanfare** under **System Settings → Privacy & Security → Microphone** and relaunch.
4. **Stage Power Rule:** Always run your laptop plugged into its **AC power supply** during rehearsals and gigs. On battery power, laptops aggressively downclock the CPU, sleep USB ports, and generate interrupts that cause audio clicks.

---

## 2. Initial Setup (Audio & MIDI)

When Fanfare launches, the **Welcome Screen** gives you quick actions for creating or opening songs and scanning plugins (reopen it anytime via **`Help → Welcome screen...`**). To configure your hardware, open **`Rig → Audio & MIDI settings...`** from the top menu bar (or click the **Settings** gear icon at the bottom of the left rail):

1. **Audio Settings (ASIO on Windows / CoreAudio on macOS)**:
   - **Windows:** Select **ASIO** as your audio device type and choose your interface driver (for example, *Yamaha Steinberg USB ASIO*, *UMC ASIO Driver*, *Focusrite USB ASIO*). Fallback: **Windows Audio (WASAPI)**.
   - **macOS:** Select your **CoreAudio** interface (or Built-in Output for rehearsal).
   - Set your sample rate (`44.1 kHz` or `48 kHz`) and buffer size (`128` to `256` samples for low-latency live play).

2. **MIDI Input Device & Stage Setups**:
   - Enable your keyboard controller(s) in Audio & MIDI Settings (for example, *Yamaha CK88*, *Roland RD-88*, *Impact LX61+*, *KeyLab Essential 88*).
   - Use **`Rig → Stage Setups...`** to map strips to logical hardware roles (such as *Main Board* / *Top Board*) and share controller mappings across songs so swapping keyboards between studio and gig takes one click.
   - **Live USB Hotplug & Auto-Recovery:** When a USB cable gets yanked mid-set, plug it back in and count to three. Fanfare silences held notes on disconnect, shows `LAT: RECONNECT...` in the top bar, and restores both your audio driver and USB MIDI inputs automatically.

---

## 3. Engine & CPU Tuning

Click the **Settings** gear icon and open **ENGINE & CPU TUNING** to inspect or tailor how Fanfare schedules real-time audio:

- **Hybrid CPU Core Mode (P-Cores Only, Default ON):** Locks real-time ASIO and DSP threads onto fast Performance cores while steering UI rendering and background setlist preloading onto Efficiency cores. Switch to *Use All Cores* on homogeneous CPUs if you want extra polyphony headroom.
- **Shelter CPU Core 0 (Default ON):** Keeps real-time audio off Core 0, where Windows routes Wi-Fi, USB hub, and battery driver interrupts.
- **Block Windows 11 EcoQoS Power Throttling (Default ON):** Prevents Windows 11 from clocking down Fanfare when plugin editor windows are in front or the main window is minimized.
- **DSP Multiprocessing Pipeline (Parallel Work-Sharing Default):** Splits heavy multi-synth rigs across physical Performance cores alongside the audio callback using a lock-free queue. Switch to *Sequential Inline* anytime for single-synth rigs or troubleshooting.

---

## 4. Scanning Your Plugins (VST3 / VST2 / CLAP / LV2 / AU)

Fanfare scans standard system plugin folders (`VST3`, `VST2`, `CLAP`, `LV2`, plus `AudioUnit` on macOS) in an isolated out-of-process worker so a bad plugin cannot hang the host:

1. Open **`Rig → Scan for plugins`** from the menu bar (or click **Scan plug-ins...** on the Startup Welcome screen).
2. Any plugin that crashes or hangs during scan or load is automatically quarantined so the rest of your rig stays safe.

---

## 5. Build Your First Rig

### Step A: Load a Plugin or Play the Built-In Instruments
1. Click **`+`** on any channel strip slot (`1`, `2`, `3`, or `4`) to open the **Smart Plugin Picker** or **Fanfare Sounds** browser. Click **`E`** on any loaded layer to open its floating editor window.
2. **Six built-in stage instruments (zero external plugins required):** Every channel strip has **4 chain slots** (`1`–`4`) that can host external plugins, MIDI-Out layers, or Fanfare's onboard instruments:
   - **Grand 73 Concert Piano:** Dedicated acoustic grand piano console backed by the Sound Library.
   - **Quadra Workstation:** 4-part SF2/SFZ sample workstation with free commercial-safe sound packs, onboard FX, and seamless crossfading.
   - **Doo-B Organ:** 91-tonewheel B3 organ with studio console UI and Dual Leslie 122/147/760.
   - **HotelBar Electric Piano:** Physical-modeling Room 73 Rhodes & Room 200A Wurlitzer with studio console UI.
   - **Poloshirt FM:** 32-voice DX7/DX100/TX81Z-compatible FM synthesizer with 560+ vintage presets and `.syx` import.
   - **Hairspray:** 16-voice analog + wavetable polysynth with stage presets and dual LIVE/EDIT views.
   - **Hybrid Strips (`Strips` sidebar):** Load included `.orstrip` combos that stack multiple instruments and effects in one click.

### Step B: Set Key Split / Note Range
1. Click **`...`** at the bottom of the channel strip (or click the note range readout under the strip name) and choose **`Note range & transpose...`**.
2. Strike the lowest key and highest key on your controller to define the split zone, then click **Done**.

### Step C: Map Hardware Knobs, Faders & Controller Templates (**`CC`**)
1. Click **`CC`** at the bottom of the channel strip (or right-click / long-press **Mute**, **FOH**, or **IEM** on the mixer) to open the unified **CC Assignment Manager**.
2. Choose from 78 built-in keyboard templates (`Rig → Controller profile...`) or click **Learn** and move any hardware control to bind shared Stage Setup controls (**Every song**) or song-local plugin/passthrough controls (**Just this song**).

---

## 6. Saving, Setlists, Version History & Stage Telemetry

- **Save Song & Version History:** Press **`Ctrl+S`** (`Cmd+S` on macOS) to save your Song, or click **`... → Save strip preset...`** to save a reusable `.orstrip` brick. Every save writes atomically with a `.bak` backup and records a timestamped snapshot — right-click any Song, Set, or Strip in the left Library Sidebar and choose **`Version history...`** to restore any earlier version.
- **Rig Doctor (Setup Diagnostics & Repair):** If a saved `.json` song ever fails to load after a third-party plugin update, right-click it in **Songs** and choose **`Diagnose & repair (Rig Doctor)...`** (or **`Tools → Rig doctor...`**) to dry-run plugins in isolation and set any broken slot to **`RESET`**, **`OFF`**, or **`REMOVE`** without losing your faders, splits, or scenes.
- **Left Rail, Next-Up Capsule & `1–9` Snapshot Hotkeys:** Use the left icon rail to switch between **Songs**, **Strips**, **Setlist**, **Queue**, and **MIDI Monitor**. While you play, Fanfare preloads the next song on non-audio cores and lights up the **`Next-Up`** capsule in the top bar; press **`1`–`9`** anytime to recall Snapshots instantly.
- **Panic Button:** Click the red **`Panic`** button at the top-right (or press `P`) to send All Notes Off and Sustain Off across every slot in the next audio block.
- **Telemetry Footer:** The bottom bar displays your live audio device (`SR / buffer`), Song status, color-thresholded `CPU`, `LAT`, `RAM`, and `XRUNS`. Click `XRUNS:` anytime to reset the counter and open `audio_underrun_log.txt`.

---

## Next Steps

- Click **DYN** on any strip for the built-in channel strip (Gate, 10-band RTA POST EQ, Compressor, Delay, Chorus, Convolution Reverb, Musette detuner, and 12-slot NAM Pedalboard).
- Explore the **8-Pad Sampler**, **Arpeggiator / Scale Harmony / Chord Trigger**, **Dual-Deck Break Music Player**, **Master MIDI Clock**, **FOH Mains Recorder**, and **Wireless Tablet Stage HUD**.
- See [BUILDING.md](BUILDING.md) if you want to compile Fanfare from source, or [Stage Survival Manual](https://openrig-host.github.io/fanfare/manual.html) for the full 31-section guide.
