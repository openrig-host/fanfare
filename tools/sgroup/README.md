# S-Group archive pipeline

Two scripts that index the [Roland Sampler Users' Group archive](https://www.sgroup.ca)
for the Sound Library. Neither script redistributes samples: they record URLs,
sizes and checksums, and the app downloads from sgroup.ca at the user's request.

## 1. `scrape.py` — index the archive

Walks the published directory listings for the S-50 and S-550 library sets
(`RSB-501 … RSB-508`, `RSB-5501 … RSB-5506`), HEADs every ZIP for its size and
streams it once to compute a SHA-256, then merges the human-readable disk titles
and patch lists out of the archive's own `ReadMes/rsblst.txt`.

```
python scrape.py                     # full index (~85 MB of traffic, ~4 min)
python scrape.py --refresh-titles    # re-read rsblst.txt only, no downloads
python scrape.py --no-hash           # sizes only, no checksums
```

Writes `sgroup_disks.json`:

```json
{ "sets": [ { "id": "RSB-501", "series": "S50", "title": "Sound bank for S-50 Sampler",
              "disks": [ { "index": 1, "title": "Electronic Piano No. 1",
                           "url": "https://www.sgroup.ca/archive/samples/Roland/S50/RSB-501/501_1.zip",
                           "bytes": 609041, "sha256": "…",
                           "patches": [ { "slot": "P1", "name": "Electronic Piano 1 vm" } ] } ] } ] }
```

S-50 disks label patches `P1…P16`; S-550 disks use the `I11…I28` bank/program
form. The quirks of the source list are handled: `DISK #8:` mixed case,
`DISK #10` with no colon, titles wrapping onto a second line, the
`RSB_501_1 .ZIP` spelling, and repeated slot labels.

`sgroup_disks.json` is **seed data for a remote catalog** (a JSON file on a
repository Fanfare controls, cached locally at runtime) — it is deliberately
*not* compiled into the binary, so dead URLs or new banks don't need a recompile.

## 2. `artwork.py` — silhouette reference set

Generates one SVG per patch composed from a musical silhouette, a hashed tick
signature and a hardware badge, plus a `contact-sheet-families.html` design
sheet. This was used to evaluate the per-patch illustration direction; the
shipped browser uses the small hand-drawn glyph set in
`Source/SoundLibrary/SoundLibraryArtwork.cpp` (hardware-styled cards, not 800
illustrations), so the per-patch SVGs are **not** generated into the build
anymore. Run it only to review artwork ideas:

```
python artwork.py --no-files     # writes the C++/HTML review artefacts only
```

## Status of the audio side

Transfers and checksums are live and verified end to end (a 609 KB disk
downloads, matches its pinned SHA-256, and is discarded cleanly when the
extractor cannot map the disk). The tone *directory* of these bootable
S-50/S-550 system disks is not decoded yet, so `SoundLibraryDownloader` refuses
a provisional extraction rather than installing full-scale noise, and the card's
info popover says so.

The plan is to compile each disk's multi-tone **Patch** (a keymap over several
12-bit **Tones** with velocity splits, loop points, root keys and TVF/TVA
envelopes) into a real `.sf2` in the local cache, and play both that and public
SF2 banks through the single `SoundFontEngine` (`Source/Synth/SoundFont/`,
TinySoundFont) as a first-class built-in instrument in the `RigModel` slot
model. 12-bit unpacking and RIFF `smpl` export are already exact and covered by
`selftest --unit`.
