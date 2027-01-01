# Third-party components

Fanfare is licensed under GPL v3 (see [LICENSE](LICENSE)). The following
third-party code is included in this repository:

## TinySoundFont — `Source/Synth/SoundFont/tsf.h`

- Copyright (c) 2017-2025 Bernhard Schelling.
- From [TinySoundFont](https://github.com/schellingb/TinySoundFont) (v0.9), based on
  SFZero (Copyright (c) 2012 Steve Folta).
- Licensed under the **MIT License** (compatible with GPL v3).
- Vendored as a single header with small, clearly marked Fanfare modifications
  (every change carries a `/* [Fanfare] ... */` comment: global envelope,
  filter and tuning macro hooks used by the built-in SoundFont instrument, and
  MIDI CC1 mod-wheel filter lift). The MIT license header is retained in full.
  The implementation is compiled in exactly one translation unit
  (`Source/Synth/SoundFont/SoundFontEngine.cpp`). Fanfare's `SoundFontEngine`
  and `SoundFontProcessor` wrappers are original Fanfare code under GPL v3.

## msfa FM synthesis core — `Source/Synth/Fm/msfa/`

Files: `aligned_buf.h`, `controllers.h`, `env.cc/h`, `exp2.cc/h`,
`fm_core.cc/h`, `fm_op_kernel.cc/h`, `freqlut.cc/h`, `lfo.cc/h`,
`pitchenv.cc/h`, `sin.cc/h`, `synth.h`, `module.h`

- Copyright 2012 Google Inc. (Pascal Gauthier for later additions).
- From [Dexed](https://github.com/asb2m10/dexed) (`source/msfa/`).
- Licensed under the **Apache License 2.0** (see the license header in each
  file). Dexed's README states the msfa component remains Apache 2.0 so it
  can be shared between projects. Apache 2.0 is compatible with GPL v3.
- These files are vendored **unmodified**. `FmVoice.h` adapts msfa's
  `Dx7Note` (Apache 2.0, Copyright 2012 Google Inc. / Pascal Gauthier) for
  Fanfare's voice layer; the remaining FM engine, presets, and UI files are
  original Fanfare code under GPL v3. `FmSupport.cpp` provides the
  `dexed_trace` stub the core expects.

## DX7 voice/sysex data layout — `Source/Synth/Fm/FmVoiceData.h`

The 155-byte DX7 voice parameter map and the 32-voice bulk-dump
packing/unpacking are ported from Dexed's `core/Cartridge.cpp` and
`core/Program.cpp` (Dexed is GPL v3, same license as Fanfare). The DX7
"INIT VOICE" factory bytes are likewise from Dexed.

## TX81Z operator waveforms — `Source/Synth/Fm/FmWaves.h`

The 8 TX81Z operator waveform shapes are the ones measured/simulated by the
Csound `tx81z` opcode (and its sc-tx81z SuperCollider port), expressed as
closed-form single-cycle tables.

Everything else in `Source/Synth/Fm/` (`FmEngine.h`, `FmVoice.h`, `FmCore4.h`,
`FmPresets.h`, `FmSynthProcessor.h`, `ui/FmSynthComponent.h`) is original
Fanfare code under GPL v3.

## Neural Amp Modeler (NAM) stack — fetched at build time via `CMakeLists.txt`

### NeuralAmpModelerCore
- Copyright (c) Steven Atkinson and contributors.
- From [NeuralAmpModelerCore](https://github.com/sdatkinson/NeuralAmpModelerCore).
- Licensed under the **MIT License** (compatible with GPL v3).

### Eigen
- From [Eigen](https://eigen.tuxfamily.org/) (bundled as a submodule of `NeuralAmpModelerCore`).
- Licensed under the **Mozilla Public License 2.0 (MPL-2.0)** (compatible with GPL v3).

### nlohmann/json
- Copyright (c) Niels Lohmann.
- From [nlohmann/json](https://github.com/nlohmann/json) (bundled under `Dependencies/nlohmann` in `NeuralAmpModelerCore`).
- Licensed under the **MIT License** (compatible with GPL v3).

## CLAP hosting headers — fetched at build time via `CMakeLists.txt`

- From [free-audio/clap](https://github.com/free-audio/clap) (tag `1.2.2`).
- Licensed under the **MIT License** (compatible with GPL v3).
- Only the header-only C ABI (`include/clap/`) is used. Fanfare never compiles
  or redistributes CLAP sources, and `clap-juce-extensions` is *not* used:
  Fanfare is a CLAP **host**, not a CLAP plug-in.
- Hosting implementation (`Source/Clap*.{h,cpp}`) is original Fanfare code
  under GPL v3.

## sfizz SFZ synthesis engine — fetched at build time via `CMakeLists.txt`

- Copyright (c) 2021-2023, sfizz contributors.
- From [sfztools/sfizz](https://github.com/sfztools/sfizz) (tag `1.2.3`).
- Licensed under the **BSD 2-Clause License** (compatible with GPL v3).
- Linked statically (`sfizz::static`) for native SFZ playback in Quadra and
  Grand 73. `sfizz` bundles permissive third-party sub-libraries including
  Abseil (Apache 2.0), pugixml (MIT), KissFFT (BSD-3-Clause), WavPack
  (BSD-3-Clause), and audio file decoders (MIT / BSD / Unlicense).

## shine fixed-point MP3 encoder — fetched at build time via `CMakeLists.txt`

- From [toots/shine](https://github.com/toots/shine) (commit `1fbbe00843feece1166cc06b6599b91c5401edfa`).
- Licensed under the **GNU Library General Public License v2 (LGPL-2.0)**
  (compatible with GPL v3).
- Used for built-in FOH Mains MP3 recording (`192 kbps` / `320 kbps`).

## JUCE 8 & optional macOS Sparkle 2 — linked at build time

- **[JUCE](https://juce.com) (`8.0.12`):** Cross-platform audio/GUI framework
  linked under the **GPL v3** license. Steinberg ASIO SDK headers bundled in
  JUCE's audio module are used under the GPL v3 option of Steinberg's dual
  license.
- **[Sparkle 2](https://sparkle-project.org/) (macOS direct-download builds
  only, optional):** Auto-update framework licensed under the **MIT License**,
  bundled only when configured with `FANFARE_SPARKLE_RELEASE=ON` or
  `FANFARE_SPARKLE_DEMO=ON`.

## VST 2.x interface headers — in-repo, clean-room

`Source/Vst2SDK/pluginterfaces/vst2.x/aeffect.h` and `aeffectx.h` are **not**
Steinberg SDK files and are not derived from them. They are an independent
re-implementation of the publicly documented VST 2.4 binary interface,
written for interoperability so Fanfare can host VST 2.x plug-ins through
`juce::VSTPluginFormat`:

- Only interface facts are reproduced: the `AEffect` member order and sizes,
  the callback signatures, the numeric dispatcher / host opcode values, and
  the string/flag constants. Those values are the wire protocol - any host
  must match them exactly to talk to a real plug-in.
- No Steinberg source, comments, documentation text or file headers are
  copied, and no Steinberg SDK file is stored or redistributed in this
  repository or in the releases it produces.
- The files are part of Fanfare and licensed **GPL-3.0-or-later**, same as the
  rest of the project.

See `docs/VST2_AND_CLAP_HOSTING.md` for how the two back-ends are wired in.

