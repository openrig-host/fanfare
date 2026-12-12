# **Fanfare Sound Library & Auto-Downloader Specification**

## **Engineering Architecture & Format-Agnostic Asset Pipeline**

# **1\. Overview & Product Vision**

## **1.1 Goal**

Fanfare is an open-source, low-latency C++/JUCE VST host and live performance audio workstation targeting Windows and macOS under the GNU General Public License v3 (GPLv3). The goal of the Sound Library Browser and Auto-Downloader is to eliminate external patch management, manual folder routing, and manual archive extraction for live musicians. The system integrates a curated, cloud-indexed sample repository directly into Fanfare’s core runtime.

## **1.2 User Experience Principle: Total Format Invisibility**

Musicians on stage or in rehearsal think in musical concepts—not disk sectors, archive wrappers, or binary container specifications:

* **Musical Categorization:** Instruments are presented strictly by musical category (*Piano & Keys*, *Bass*, *Strings & Orchestral*, *Brass & Winds*, *Synth & Pads*, *Drums & Percussion*, *Choir & Vox*, *FX*).  
* **Zero Container Exposure:** File extensions (`.sf2`, `.out`, `.img`, `.s50`, `.iso`), allocation tables, and extraction parameters are hidden from primary interaction surfaces.  
* **Single-Action Workflow:** The user clicks **Download** on a vector-illustrated card. The engine downloads the payload in the background, validates integrity, extracts individual playable patches, normalizes audio parameters, and updates the state to **Load**. Clicking **Load** connects the patch directly to the active audio synthesis graph.  
* **Attribution Transparency:** All sound design sources, physical archives, licenses, and maintainers are credited via an inspector popover.

## **1.3 Phasing & Roadmap Scope**

* **Phase 1 (Immediate Scope):**  
  * Core JSON Catalog Manifest architecture with offline fallback.  
  * Vector SVG asset pipeline with dynamic theme shading.  
  * Asynchronous HTTP/HTTPS download queue running on background worker pools.  
  * Native SoundFont 2 (SF2) decoding and synthesis via the embedded `tsf` (TinySoundFont) engine.  
  * Native Roland S-50, S-550, S-330, and W-30 floppy disk image extractor (unpacking 12-bit linear PCM directly into multi-loop 24-bit/32-bit RIFF WAVs with `smpl` chunks).  
* **Phase 2 (Future Expansion):**  
  * Roland S-7xx Series (S-750, S-760, S-770) 16-bit disk and CD-ROM ISO extraction.  
  * Akai S-Series (S900, S1000, S3000) disk parsing using GPL-compatible extraction modules (`akaiutil` / `akai-fs` logic) via HTTP range requests and local container mounting.

# **2\. User Experience & UI Specification**

## **2.1 Library Browser Layout**

The Sound Library Browser is implemented as a top-level overlay inside Fanfare, matching both the **Front Panel Dark** and **Front Panel Bright** design systems.

* **Top Control Bar:**  
  * **Category Filter Strip:** Horizontal button strip with categories: *All*, *Piano & Keys*, *Bass*, *Strings & Orchestral*, *Brass & Winds*, *Synth & Pads*, *Drums & Percussion*, *Choir & Vox*, *FX*.  
  * **Search Bar:** Real-time fuzzy filtering querying instrument name, author, tags, and origin hardware.  
  * **Cache Filter Toggle:** Three-way segment switch: *All Instruments*, *Downloaded Only*, *Cloud Available*.  
* **Main Card Grid:**  
  * Dynamic, responsive layout implemented via `juce::ListBox` / `juce::TableListBox` or flex-based virtualized card layout (`juce::FlexBox`).  
  * Optimized viewport virtualization: cards outside the visible frame are culled to prevent CPU/GPU rendering overhead during live audio execution.

## **2.2 Instrument Card Anatomy**

| Component | Visual / Structural Behavior | Interactive State |
| :---- | :---- | :---- |
| **Vector Artwork Canvas** | Centered 120x80 dp container rendering category/hardware vector templates. | Dynamically restyled via theme palette tokens. Scaled losslessly across HiDPI/Retina screens. |
| **Header & Badge** | Primary headline: Title (e.g., "Warm MKS-80 Pad"). Badge: Musical Sub-genre. | Truncated cleanly with ellipsis if width is exceeded. Never displays file extensions. |
| **Action Button** | Right-aligned stateful action button with dynamic label and visual iconography. | Four discrete states: **Download** (idle), **Downloading \[X%\]** (radial/linear progress), **Load** (cached locally), **Active** (loaded into audio engine). |
| **Attribution Footer** | Subdued micro-copy displaying archive/author (e.g., "Roland S-Series Archive", "GeneralUser GS"). | Contains an **Info ("i")** glyph. Clicking launches a non-modal inspector popover with license details and links. |

## **2.3 Attribution & License Inspector Popover**

Clicking the info glyph on any card opens a transient popover displaying:

* Instrument / Patch Full Name  
* Original Media Title (e.g., *Roland L-501 Sound Library Disk \#03*)  
* Author / Curator Credit (e.g., *S-Group Archive / Christian Deinhardt*)  
* License Model (e.g., *Creative Commons CC0 1.0*, *Public Domain*, *Free-to-Use Sampling Archive*)  
* External URL linking directly to the upstream source repository.

# **3\. Unified Catalog Manifest Schema**

The sound catalog is driven by an immutable local JSON manifest (`fanfare_catalog.json`) packaged inside the application bundle, which can synchronize against a remote endpoint on launch without blocking startup.

## **3.1 Catalog Manifest Specification (`fanfare_catalog.json`)**

```
{
  "$schema": "https://fanfare.audio/schemas/catalog.v1.json",
  "version": "1.0.4",
  "generated_at": "2025-02-15T00:00:00Z",
  "instruments": [
    {
      "id": "roland-s50-mks80-strings",
      "name": "Analog MKS Strings",
      "category": "Strings & Orchestral",
      "tags": ["analog", "vintage", "synth-strings", "roland", "12bit"],
      "svg_icon": "icon_synth_analog_warm",
      "format": "roland_s50",
      "url": "https://sgroup.ca/archive/roland/s50/disks/L-501_Strings.zip",
      "sha256": "4a5c88e990c76dbbeae4e12e126a79854ef4560a80b1e1d0339d10e8e97fc188",
      "target_tone": {
        "disk_type": "s50",
        "tone_index": 1,
        "sub_tone_name": "MKS80 STR 1"
      },
      "attribution": {
        "source": "Roland S-Series Archive",
        "author": "Roland Corporation / S-Group",
        "license": "Public Domain / Historical Archive",
        "license_terms": "Freely distributable for musical and performance use.",
        "source_url": "https://sgroup.ca"
      }
    },
    {
      "id": "gu-yamaha-grand-piano",
      "name": "Concert Grand Piano",
      "category": "Piano & Keys",
      "tags": ["acoustic", "grand", "piano", "multisampled"],
      "svg_icon": "icon_acoustic_piano_grand",
      "format": "sf2",
      "url": "https://raw.githubusercontent.com/marmooo/free-soundfonts/main/piano.sf2",
      "sha256": "1298ef90a1458b29381cde34901f4a9b23049581023948019283401928340192",
      "target_tone": {
        "bank_index": 0,
        "preset_index": 0
      },
      "attribution": {
        "source": "GeneralUser GS / Marmooo Distribution",
        "author": "S. Christian Collins",
        "license": "CC-BY-4.0",
        "license_terms": "Attribution required in project documentation.",
        "source_url": "https://www.schristiancollins.com/generaluser.php"
      }
    }
  ]
}
```

# **4\. Vector Graphics (SVG) Pipeline**

## **4.1 Asset Rationale & Memory Footprint**

* **Lightweight Binary Distribution:** Standard PNG/bitmap graphics at multiple DPI targets (1x, 2x, 3x) would bloat the Fanfare binary by 40–80 MB. An equivalent library of 100 SVG instruments requires less than 150 KB total storage.  
* **Resolution Independence:** SVG guarantees sharp rendering on Windows 10/11 displays (100%–250% scaling) and macOS Retina/Liquid Retina screens.  
* **Dynamic Palette Inversion:** By structuring vector source files with CSS-like token classes, the UI engine dynamically replaces hardcoded stroke and fill hex values with active theme colors (e.g., `#FF7700` high-visibility amber for Dark Mode, `#1B365D` navy for Bright Mode).

## **4.2 Template Architecture & Generation**

The graphics pipeline combines a base collection of 8–12 foundational instrument silhouettes with deterministic procedural badges.

```
       [Base Vector Silhouette]            [Origin Badge / Texture]
        (e.g., Grand Piano Path)              (e.g., 12-Bit Floppy)
                   \                                /
                    \                              /
                     v                            v
               +----------------------------------------+
               |     Python Catalog SVG Compositor      |
               |  - Validates XML structure             |
               |  - Replaces theme tokens (COLOR_ACC)   |
               |  - Strips CSS, metadata & doctypes     |
               +----------------------------------------+
                                  |
                                  v
                   [Optimized Compressed Asset]
                    (Embedded in Binary / ZIP)
```

## **4.3 Parser Rules & JUCE Compatibility Constraints**

JUCE's internal SVG parser (`juce::parseSVG`) supports a constrained subset of the SVG 1.1 specification. The following rules are enforced by pre-commit linting:

* **Allowed Primitives:** `<svg>`, `<g>`, `<path>`, `<rect>`, `<circle>`, `<ellipse>`, `<line>`, `<polyline>`, `<polygon>`, `<linearGradient>`, `<radialGradient>`, `<defs>`, `<use>`.  
* **Forbidden Elements:** Do not use `<foreignObject>`, `<filter>`, `<feDropShadow>`, `<feGaussianBlur>`, or embedded `<style>` blocks with complex CSS selectors. All styling must use inline presentation attributes (`fill="..."`, `stroke="..."`, `stroke-width="..."`).  
* **Runtime Caching Imperative:** SVG files must never be reparsed inside a UI paint cycle.  
  * Every SVG asset is parsed exactly once on catalog initialization into a `std::unique_ptr<juce::Drawable>`.  
  * For list virtualization, drawables are rasterized once at the current component scale into a `juce::Image` and cached via a hash map keyed by `(asset_id, display_scale_factor)`.

# **5\. Backend Architecture & Download Pipeline**

```
 [UI Interaction] (Card: Download Button)
         |
         v
 [DownloadManager::enqueueDownload(InstrumentID)]
         |
         +-----> Spawns juce::ThreadPoolJob (Background Worker)
                      |
                      v
         [juce::URL::createInputStream()]
                      |
                      +---> Streams into: AppData/Fanfare/Cache/tmp/{id}.download
                      |     (Updates atomic<float> progress -> MessageManager UI)
                      v
         [Integrity Validation: SHA-256 Checksum]
                      |
                      +---> [Mismatch] -> Fire Error -> Abort & Cleanup
                      v
         [Format-Specific Decoder Pipeline]
         |                                \
         | (SF2 Container)                 | (Roland Floppy Archive)
         v                                 v
   Move to Local Storage             Run RolandDiskExtractor
   ~/Library/.../Instrument.sf2      Unpack PCM -> Write Target WAV + 'smpl'
         \                                 /
          +---------------+---------------+
                          |
                          v
        [Update: installed_manifest.json]
                          |
                          v
        [juce::MessageManager::callAsync()]
        (Notifies Card: Switch State to "Load")
```

## **5.1 Storage Directory Structure**

Fanfare maintains cross-platform paths according to standard operating system specifications:

* **Temporary Scratch Directory:**  
  * Windows: `%LOCALAPPDATA%\Fanfare\Cache\tmp\`  
  * macOS: `~/Library/Caches/Fanfare/tmp/`  
  * Assets are downloaded with a `.part` extension and cleared immediately upon completion or pipeline abort.  
* **Persistent Library Directory:**  
  * Path: `~/Documents/Fanfare/Library/<Category>/<Instrument_Name>/`  
  * Contains the target playable audio file (`patch.sf2` or `patch.wav`) alongside an immutable metadata signature file (`instrument.meta.json`).  
* **Installed Registry:**  
  * Path: `~/Documents/Fanfare/Library/installed_manifest.json`  
  * Simple fast-lookup index containing local paths, download timestamps, versions, and full attribution manifests.

## **5.2 Asynchronous Worker Implementation Details**

The background download task is derived from `juce::ThreadPoolJob`:

* **Non-Blocking Execution:** Runs entirely detached from the JUCE Message Thread and the High-Priority Audio Thread.  
* **Network Throttling & Streaming:** Uses `juce::URL::DownloadTaskOptions` or direct chunked stream polling via `juce::WebInputStream`.  
* **Atomic Progress Reporting:** Downloader instance writes transfer percentages to `std::atomic<float> progressFraction`. The UI polls this value inside a 30 Hz timer rather than posting asynchronous messages across threads for every incoming TCP frame.  
* **Thread-Safe Cancellation:** The worker regularly checks `shouldExit()`; on user cancellation, the open socket is closed, the thread exits gracefully, and the `.part` file is deleted.

# **6\. Format Decoders & Unified Playback Engine**

## **6.1 Source A: SoundFont 2 (SF2) via TinySoundFont**

* **Synthesis Engine:** TinySoundFont (`tsf.h`), an MIT-licensed, zero-dependency C/C++ single-header library.  
* **Integration Strategy:** Embedded directly within Fanfare's synthesis graph via an internal processor wrapper (`Fanfare::TsfSynthEngine`).  
* **Operational Characteristics:**  
  * Loads `.sf2` binaries directly from local disk storage into RAM using memory-mapped buffers.  
  * Translates incoming real-time MIDI events (Note On, Note Off, Pitch Bend, Modulation, Aftertouch) directly into multi-zone voice rendering.  
  * Preserves native SoundFont resonant low-pass filters, LFO routing, and multi-stage volume/modulation envelopes without audio quality loss.  
* **C++ Engine Wrapper Interface:**

```
#pragma once
#define TSF_IMPLEMENTATION
#include "tsf.h"
#include <juce_audio_basics/juce_audio_basics.h>

namespace fanfare {

class SoundFontVoiceEngine {
public:
    SoundFontVoiceEngine() : tsfHandle(nullptr) {}
    ~SoundFontVoiceEngine() { unload(); }

    bool loadSoundFont(const juce::File& file, int presetIndex = 0) {
        unload();
        tsfHandle = tsf_load_filename(file.getFullPathName().toRawUTF8());
        if (!tsfHandle) return false;

        tsf_set_output(tsfHandle, TSF_STEREO_INTERLEAVED, 44100, 0.0f);
        if (presetIndex < tsf_get_presetcount(tsfHandle)) {
            tsf_set_presetindex(tsfHandle, 0, presetIndex);
        }
        return true;
    }

    void renderNextBlock(juce::AudioBuffer<float>& outputBuffer, juce::MidiBuffer& midiMessages) {
        if (!tsfHandle) return;

        // Process incoming MIDI buffer
        for (const auto metadata : midiMessages) {
            const auto msg = metadata.getMessage();
            if (msg.isNoteOn()) {
                tsf_note_on(tsfHandle, msg.getChannel() - 1, msg.getNoteNumber(), msg.getFloatVelocity());
            } else if (msg.isNoteOff()) {
                tsf_note_off(tsfHandle, msg.getChannel() - 1, msg.getNoteNumber());
            } else if (msg.isController() && msg.getControllerNumber() == 64) {
                // Sustain pedal handling
                tsf_channel_set_sustain(tsfHandle, msg.getChannel() - 1, msg.getControllerValue() >= 64);
            }
        }

        // Render samples directly into scratch buffers and map to JUCE outputs
        const int numSamples = outputBuffer.getNumSamples();
        scratchBuffer.resize(static_cast<size_t>(numSamples * 2));
        tsf_render_float(tsfHandle, scratchBuffer.data(), numSamples, 0);

        for (int i = 0; i < numSamples; ++i) {
            outputBuffer.addSample(0, i, scratchBuffer[i * 2]);
            outputBuffer.addSample(1, i, scratchBuffer[i * 2 + 1]);
        }
    }

    void unload() {
        if (tsfHandle) {
            tsf_close(tsfHandle);
            tsfHandle = nullptr;
        }
    }

private:
    tsf* tsfHandle;
    std::vector<float> scratchBuffer;
};

} // namespace fanfare
```

## **6.2 Source B: Roland S-Series Archive 12-Bit Disk Extractor**

The S-Group archive contains vintage Roland S-50, S-550, S-330, and W-30 floppy disk dumps. These representations store raw 12-bit linear PCM audio split across proprietary sector structures.

### **6.2.1 Media Physical Layout & Sector Structs**

* **Floppy Formats:** 720 KB 3.5" Double Density (80 tracks, 2 heads, 9 sectors/track, 512 bytes/sector) or 1.44 MB High Density.  
* **Tone Metadata Block:**  
  * Located at predictable byte offsets depending on system architecture (e.g., S-50 Tone Parameter blocks reside at Track 0, Head 1 / Track 1).  
  * Stores sample length (in words), loop mode (Forward, Alternating, One-Shot), loop start point, loop end point, original pitch (MIDI root key), and sample rate flag (30 kHz vs 15 kHz).

### **6.2.2 12-Bit Linear Bit-Packing Decompression**

Roland S-Series hardware packs two 12-bit audio samples into 3 successive bytes (24 bits total). The extraction algorithm decodes these binary chunks into normalized 32-bit floating-point arrays:

```
 Byte 0: [S0_11 S0_10 S0_09 S0_08 S0_07 S0_06 S0_05 S0_04]
 Byte 1: [S0_03 S0_02 S0_01 S0_00 | S1_11 S1_10 S0_09 S1_08]
 Byte 2: [S1_07 S1_06 S1_05 S1_04 S1_03 S1_02 S1_01 S1_00]
```

```
#include <vector>
#include <cstdint>

namespace fanfare {

class RolandBitUnpacker {
public:
    static std::vector<float> unpack12BitLinear(const uint8_t* packedBytes, size_t numPackedBytes) {
        std::vector<float> output;
        output.reserve((numPackedBytes / 3) * 2);

        for (size_t i = 0; i + 2 < numPackedBytes; i += 3) {
            uint8_t b0 = packedBytes[i];
            uint8_t b1 = packedBytes[i + 1];
            uint8_t b2 = packedBytes[i + 2];

            // Reconstruct sample 0 (12-bit signed)
            int16_t s0 = static_cast<int16_t>((b0 << 4) | (b1 >> 4));
            if (s0 & 0x0800) s0 |= 0xF000; // Sign extension for two's complement

            // Reconstruct sample 1 (12-bit signed)
            int16_t s1 = static_cast<int16_t>(((b1 & 0x0F) << 8) | b2);
            if (s1 & 0x0800) s1 |= 0xF000; // Sign extension for two's complement

            // Convert to normalized 32-bit float [-1.0f, 1.0f]
            output.push_back(static_cast<float>(s0) / 2048.0f);
            output.push_back(static_cast<float>(s1) / 2048.0f);
        }
        return output;
    }
};

} // namespace fanfare
```

### **6.2.3 RIFF `smpl` Chunk Injection**

When exporting the unpacked raw audio into a `.wav` file, standard audio encoders lose loop boundaries and root note assignments. Fanfare writes an extended RIFF header with an explicit `"smpl"` chunk (Chunk ID `0x6C706D73`):

```
struct RiffSmplLoop {
    uint32_t cuePointId;
    uint32_t type;         // 0 = Forward Loop, 1 = Alternating Loop
    uint32_t start;        // Loop start in sample frames
    uint32_t end;          // Loop end in sample frames
    uint32_t fraction;     // Sub-sample phase offset
    uint32_t playCount;    // 0 = Infinite
};

struct RiffSmplChunkHeader {
    char     chunkId[4];   // "smpl"
    uint32_t chunkSize;
    uint32_t manufacturer;
    uint32_t product;
    uint32_t samplePeriod; // 1e9 / sampleRate (in nanoseconds)
    uint32_t midiUnityNote;// Root note [0-127]
    uint32_t midiPitchFraction;
    uint32_t smpteFormat;
    uint32_t smpteOffset;
    uint32_t numSampleLoops;
    uint32_t samplerData;
    RiffSmplLoop loop;     // Primary loop parameters
};
```

The output file is written to the persistent category library folder. Fanfare's onboard standard sample player (`juce::SamplerSound` / `juce::Synthesiser`) consumes this exported file directly.

## **6.3 Unified Front-Panel Control Mapping**

Regardless of whether an instrument is sourced from an SF2 bank or an extracted 12-bit Roland disk image, Fanfare maps the sound to a uniform set of front-panel controls:

| Control Parameter | Internal Mapping (SF2 / TinySoundFont) | Internal Mapping (Roland Extracted WAV) | Stage HUD / WebSocket Binding |
| :---- | :---- | :---- | :---- |
| **Attack** | Scales SF2 Generator `volEnvAttack` | Controls JUCE Synthesiser envelope attack time | `/fanfare/engine/param/attack` |
| **Decay** | Scales SF2 Generator `volEnvDecay` | Controls JUCE Synthesiser envelope decay time | `/fanfare/engine/param/decay` |
| **Sustain** | Scales SF2 Generator `volEnvSustain` | Sets JUCE Synthesiser envelope sustain level | `/fanfare/engine/param/sustain` |
| **Release** | Scales SF2 Generator `volEnvRelease` | Sets JUCE Synthesiser envelope release time | `/fanfare/engine/param/release` |
| **Cutoff** | Maps directly to `initialFilterFc` | Routes audio through post-sampler State Variable Filter | `/fanfare/engine/param/filter_cutoff` |
| **Resonance** | Maps directly to `initialFilterQ` | Adjusts Q on post-sampler State Variable Filter | `/fanfare/engine/param/filter_res` |
| **Tuning** | Adjusts global pitch/cents modifier | Transposes sample playback rate | `/fanfare/engine/param/pitch_cents` |
| **Gain / Trim** | Channel volume scaling | Buffer output multiplication factor | `/fanfare/engine/param/master_gain` |

All eight macro parameters bind automatically to the Tablet Stage HUD via Fanfare's onboard WebSocket RPC server.

# **7\. Licensing, Attribution & Legal Compliance**

## **7.1 GPLv3 Compatibility Matrix**

Fanfare is published under the terms of the GNU General Public License version 3 (GPLv3).

* **TinySoundFont (`tsf.h`):** Released under the permissive MIT/Zlib license. Fully compatible with GPLv3 binaries.  
* **Akai Import Engine (Phase 2):** Akai utilities derived from `akaiutil` / `akai-fs` are licensed under GNU GPLv2 or GPLv2-or-later. Linking GPLv2-or-later code into Fanfare's GPLv3 codebase conforms to Free Software Foundation licensing guidelines.  
* **JUCE Framework:** Licensed under GPLv3 for open-source distribution.

## **7.2 Sample Licensing & Archival Hygiene**

* **Zero Copyrighted Sample Redistribution:** The Fanfare installation binary ships with no proprietary third-party commercial samples.  
* **Curated Content Boundaries:**  
  * Curated SF2 banks must carry explicit open permissive licenses (Creative Commons CC0, CC-BY, Public Domain, or explicit freeware distribution grants).  
  * Archival disk dumps (e.g., historical Roland S-50 user floppy images) are restricted to freeware, public-domain, and historical user-group distributions hosted on external servers.  
* **License Registry Persistence:** Every download writes an entry into `installed_manifest.json`. If a musician exports their performance setup or transfers a showfile, the manifest preserves the original authors' copyright notices and license text.

# **8\. Implementation Milestones & Testing Checklist**

## **8.1 Implementation Milestones**

| Milestone | Core Deliverables | Verification & Success Criteria |
| :---- | :---- | :---- |
| **M1: Catalog Schema & Pipeline** | JSON schema specification, validation tooling, and Python SVG asset generator. | CI validation passes schema tests; headless build verifies 50 instrument SVGs match JUCE parsing constraints. |
| **M2: UI Browser & SVG Engine** | Responsive card grid layout, category filtering, search parser, and DPI-aware SVG cache. | Grid maintains steady 60 FPS scrolling on 4K display; dark and bright theme switching operates without memory leaks. |
| **M3: Async Worker & Storage** | Thread-safe download manager, SHA-256 integrity check, and local file registry. | Download of a 15 MB SF2 file completes in background with active UI progress indication; cancel cleanly deletes `.part` files. |
| **M4: TinySoundFont Synth** | Direct C++ `tsf` integration inside Fanfare's audio graph with 8-parameter macro mapping. | Multi-velocity piano patch plays with zero latency spikes or buffer underruns at 64 samples buffer size. |
| **M5: Roland 12-Bit Extractor** | Binary parser for `.OUT`/`.IMG` floppy images, 12-bit PCM decompression, and RIFF `smpl` exporter. | Extraction of Roland S-50 Strings disk generates loop-accurate WAV file; root key and loop points match hardware behavior. |

## **8.2 QA & Testing Checklist**

### **Performance & Memory**

* Memory allocations do not occur on the Audio Thread during download, extraction, or playback.  
* Virtualized card list allocates graphics memory only for visible cards.  
* Memory usage remains under 250 MB with 20 cached SoundFonts loaded into memory.

### **Audio Verification**

* Waveform phase cancellation tests verify 12-bit PCM unpacking matches reference byte decoders bit-for-bit.  
* RIFF `smpl` loops transition smoothly without audible DC offset clicks or transient zero-crossing dropouts.  
* TinySoundFont responds predictably to pitch wheel manipulation, modulation wheel (CC1), and damper pedal (CC64).

### **Edge Cases & Recovery**

* Network loss during download triggers an auto-retry or clean abort without leaving orphaned file descriptors.  
* Corrupted zip archives or SHA-256 checksum mismatches display clear user-facing error dialogs and discard corrupted payloads.  
* Read-only library directory permissions trigger an informative diagnostic dialog prompting the user to update folder access permissions.

