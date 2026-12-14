# S-50/S-550 disk format — M0 spike notes (RSB-501 disk 1 + RSB-5501 disk 1)

Status: **first-pass structural map from two real disks, one per machine.**
This is the M0 deliverable from the s50-s550-sf2-playback plan. Measured on:

- S-50: `RSB-501/501_1.zip` (SHA-256 `5ace6657…ecf1d`, member `501_1.OUT`,
  737,280 B)
- S-550: `RSB-5501/5501_1.zip` (SHA-256 `0a3bc5d7…36e3292`, member
  `5501_1.OUT`, 737,280 B, zip dated 1994-04-13)

Next step: promote confident fields into `RolandDiskExtractor::parseDiskImage`
(M1), then decode one tone end to end (root/loop/rate) as the M0 exit gate.

## Container

737,280 bytes = 720 KB double-density floppy: 80 cylinders x 2 heads x 9
sectors x 512 B. All offsets below are linear byte offsets into the .OUT file.

## Region map

| Range | Size | Content |
|---|---|---|
| `0x00000-0x0EFFF` | ~60 KB | S-50 system / OS area. Starts `S-50 MT25A`, `S-50 System Ver. 2.0`, Roland copyright; menu strings at `0x6FAA` (`PATCH PRM`, `TONE PRM`, `LOOP`, `PITCH MOD`, `ENVELOPE`, `TONE MAP`) - these are OS strings, not disk structure. Includes a Caesar-shifted (+3) credit easter egg at `0x120` (`##Doo#Ghvljqhg...` = "  All Designed by Akira Matsui"). |
| `0x0FC00` | 512 B/slot | **PATCH table.** This disk: 3 named patches (`E.Piano 1 vm`, `E.Piano 1 mp`, `E.Piano 8vb`) followed by 8 blank slots (same keymap template, empty names) = 11 fixed slots. |
| `0x10E00` | 128 B/slot | **TONE table.** `EP A1 mp`, `EP A2 mp`, `EP A3 mp`, `EP A4 mp`, `EP A5 mp` (multisampled keys), continuing past `0x11000`. |
| `0x19000-0xB4000` | ~640 KB | **Sample data blob** (high entropy, no ASCII) - 12-bit packed linear PCM, matching the existing `unpack12BitLinear`. |
| `0xB4000-0xB9FFF` | 24 KB | Tail (reserved/system copy - unexamined). |

## PATCH record (512 B) — `0xFC00`

```
+0x00  12 B   patch name, space-padded ("E.Piano 1 vm")
+0x13  byte   0x03 (constant across the three named patches; slot/flag, TBD)
+0x14  3 B    64 07 00 (0x0764 = 1892 - tempo? length? TBD)
+0x17  ~15 B  KEYMAP RUN: 24 25 26 ... 2e 32 33 34 43 - strictly increasing
              key numbers (36..46, 50, 51, 52, 67). Split points / key
              assignment per tone. 15 entries + terminator.
+0x59  ~65 B  per-key byte table, values 1..7  (rises then falls)
+0xA8  ~129 B per-key byte table, values 8..15 (rises, falls, flats at top)
+0x128 7f 40  (127, 64 - velocity/volume defaults?)
```

The two long per-key tables are the most interesting unknown: 61-key S-50
keyboard maps, or TVF/TVA per-key curves. Both repeat identically in the blank
slots (so they are a *template*, not audio).

## TONE record (128 B) — `0x10E00`

```
+0x00  8 B    tone name, space-padded ("EP A1 mp")
+0x0C  byte   0x31 = 49 - candidate ROOT KEY (or tone number 1; verify: EP A2
              should carry 0x32 if it is a tone number)
+0x14  u16?   0xE45A = 58,458 - candidate LOOP LENGTH in samples
              (58458 / 15 kHz = 3.9 s, / 30 kHz = 1.9 s - both plausible for
              an e-piano multisample; verify by periodicity at the decode step)
+0x16  u16?   0x005A = 90
+0x18  bytes  00 00 56 00 41 00 (0x56 = 86, 0x41 = 65 - rate flag? gain? TBD)
+0x1E  u16?   0x1200 = 4608
+0x22  5x u16 7f 00 (127 - sustain/level defaults)
+0x30-+0x58   envelope/TVF-ish bytes (03 7f 7f 7d 03, 16 00 56 00, 7f 00 x3)
+0x58  d9 fc? 01 fc 02 01 ... 01 d9 (0x01FC = 508, 0x01D9 = 473 - loop
              start/end in some unit, or envelope times)
```

Field guesses are flagged, not confirmed. The decode validation loop for M0
exit: take a tone record, unpack 12-bit PCM from its candidate region, then
check (a) the waveform's fundamental matches the name's note (A1 vs A5),
(b) the candidate loop length is periodic in samples.

## What this means for the plan

- The current `parseDiskImage` DOS 8.3 directory guess at `0x200` is **wrong
  for hardware-native dumps** - the real structure is the fixed PATCH/TONE
  tables above (which also explains why the current path lands on
  `provisional`).
- **S-50 vs S-550 measured difference:** the region map is identical (patch
  table `0xFC00`, tone table `0x10E00`, same OS header style
  `S-50 MT25A` / `S550 MT25B`), but the patch-record stride differs:
  S-50 = **512 B**, S-550 = **256 B** (more patches fit the table - the
  S-550 disk carries `E.Piano 1 vm/mp/8161`, `Bass 1/2`, `Synth E.Bs 1`,
  `Wave 1` in the same region). M1 must branch on the header string.
- Sample area start (~0x19000) likely follows the last table + gap; a tone's
  `+0x14/+0x58` fields should resolve the exact start/loop - that is the
  remaining decode gap for M0 exit.

## Archive-format risk found during the spike

The 1994 S-550 zip uses PKWARE **implode** ("exploding"): Python's `zipfile`
cannot read it; info-zip `unzip` can. `juce::ZipFile` does not implement
explode either, so M3's `extractDiskImageFromArchive` will need a legacy
fallback for these archives (bundle a small explode decoder, or shell out to
an external unzip - decide when M3 lands). The 1987-era S-50 zips so far use
standard deflate/stored and extract fine.
