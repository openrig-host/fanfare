# Third-Party Notices — PKCubed Piano Engine (Unified BNK4 + BNK5)

## PKCubed Pianos

The native piano engine in this directory is derived from two PKCubed projects:

### Yamaha Grand Piano (BNK5)
- **Source:** https://github.com/PKCubed/VST-Yamaha-Grand-Piano
- **Engine code license:** MIT License — see `LICENSE-PKCubed-MIT`
- **Recordings / samples license:** CC BY 4.0 — https://creativecommons.org/licenses/by/4.0/

### Upright Piano (BNK4)
- **Source:** https://github.com/PKCubed/VST-Upright-Piano
- **Engine code license:** MIT License — see `LICENSE-PKCubed-MIT`
- **Recordings / samples license:** CC BY 4.0 — https://creativecommons.org/licenses/by/4.0/

### Attribution

> Piano samples and engine by **PKCubed** (https://www.pkcubed.net),
> licensed under CC BY 4.0. Engine code under the MIT License.

### Vendored files

| File | Origin | Changes |
|---|---|---|
| `dr_flac.h` | Both upstreams (identical) | None (verbatim) |
| `Dampers.hpp` | Yamaha `src/Dampers.hpp` | Namespaced; BNK5 only |
| `Strings.hpp` | Yamaha `src/Strings.hpp` | Namespaced; BNK5 only |
| `Params.hpp` | Both upstreams | Unified 15-param superset |
| `Bank.hpp` | Both upstreams | Unified BNK4/BNK5 detection + disk loading |
| `Bank.cpp` | Both upstreams | `.incbin`/`dladdr` removed; unified parser |
| `Engine.hpp` | Yamaha `src/Engine.hpp` (newer) | Format branches for BNK4/BNK5 |
| `InstrumentConfig.hpp` | Generated from both `plugin.conf` files | Unified constants |

New files written for Fanfare: `VelocityCurve.hpp`, `PKCubedPianoEngine.hpp/.cpp`,
`PKCubedPianoProcessor.h/.cpp`.

### What was NOT brought in

DPF framework, Pugl, PlutoVG, fonts, photo.jpg, UI code, and embedded
`bank.bin` files are intentionally excluded. In Fanfare, `bank.bin` files
are optional Sound Library downloads loaded from disk at runtime.
