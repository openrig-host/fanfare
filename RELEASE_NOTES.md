# Fanfare Release Notes

Plain-English, musician-facing notes for each Fanfare release: what changed on stage, what stopped getting in your way, and whether it is safe to install mid-tour.

For the detailed subsystem-by-subsystem engineering ledger, see **[CHANGELOG.md](CHANGELOG.md)**.

> **Writing convention for future releases:** Keep `CHANGELOG.md` as the technical record. Write entries here as **active solutions and fixes** from the player's chair (*"Fanfare now resets the clock to Bar 1 when you switch songs"* or *"Deleting a song in Chinese no longer claims you're deleting a preset"*), and start every Recommended Release (`vX.Y.Z`) with the mandatory two-line **Gig Risk Header** + promoted commit SHA per [release-policy.md](Source/docs/specs/current/platform/release-policy.md).

---

## v2.1.0 (Recommended Release)

```text
Touches audio engine: Yes (Grand 73 & Doo-B B3 built-in synths, SoundFontProcessor, Master MIDI Clock/Click, reused-plugin state timing)
Safe to update mid-tour: No (major feature release touching built-in synth DSP and MIDI Clock/Click; test in rehearsal before taking on tour)
```

For the full subsystem-by-subsystem engineering ledger, see **[CHANGELOG.md](CHANGELOG.md)**.

### Play & Mix Without Fighting the Rig
- **Hitting a drum pad on Channel 10 no longer pops open the Load Song dialog mid-song:** removed the legacy hardcoded Channel 10 quick-load shortcut so KeyLab, Akai, and Roland pads pass cleanly to playable and sampler routing.
- **Hunting through a long flat plugin list no longer slows down soundcheck:** the new **Smart Plugin Picker** deduplicates formats, groups by real vendor, and adds Favorites, Recents, format pills, and fuzzy initial search (`k8`, `p5`, `g73`) across all 23 bundled languages.
- **Switching songs no longer deadlocks reused plugins or drops variable-block SoundFont audio:** deferred reused-plugin state restoration past the audio quiet window and fixed `SoundFontProcessor` variable-block-size rendering.
- **Swapping between B3, Rhodes, Wurli, and acoustic piano no longer feels disconnected:** added the **Grand 73** concert piano, the **Doo-B** studio console with 4-circuit ADAA tube overdrive and tuned Leslie 122/147/760 physics (with cleaner -9 dB headroom), and the new **HotelBar** Room 200A/73 studio console UI (keeping the proven v2.0.2 Wurli engine while further 200A DSP polish continues on the roadmap).
- **Auditioning bundled patches no longer swamps your mix in reverb:** normalized patch categories and tamed excessive default reverb levels across bundled patches.

### Timing, Click & MIDI Clock That Stay Put on Stage
- **Song switches no longer carry leftover bar/beat phase into the next tune:** the transport snaps cleanly back to Bar 1 on song change, and a live **EXT clock lock badge** (`INT MASTER` / `EXT WAITING` / `EXT LOCKED` / `EXT LOST (HOLD)`) shows whether external clock is locked.
- **Count-in clicks no longer blend into the groove or fire MIDI Clock early:** count-in clicks pitch up a major 3rd, **MIDI Clock Start (`0xFA`)** fires squarely on Beat 1, and you now have 5 click tones plus per-channel multichannel click output routing.
- **External gear and touch dynamics no longer fight your hands:** added per-device **Velocity Curves** (`Soft`, `Linear`, `Hard`, `Max 127`) in Stage Setups, plus an explicit **MIDI Program Change picker** (`1-128` + channel/Omni) for songs, setlist entries, and snapshots.

### Languages, Manuals & Smaller Downloads
- **Bangla (`বাংলা`, `bn`) joins the lineup** as the 23rd translated language (24 total with English) across the desktop app, Stage Survival Manual, website, and Stage Genie.
- **Shared action buttons no longer suffer from context bleed** across Simplified Chinese, Indonesian, Russian, Ukrainian, and Punjabi, and reading the manual on a phone no longer clips the chapter drawer or language picker.
- **Fanfare downloads are no longer bloated by uncompressed bundled assets:** gzip-compressed `BundledAssetsData.h` trims ~3.88 MB off the binary.

*Thanks to [@scottanious](https://github.com/scottanious/fanfare) for the macOS CI build-matrix fix (PR #60).*

---

## v2.0.2 (Recommended Release)

```text
Touches audio engine: Yes (10-band RTA POST EQ analyzer tap)
Safe to update mid-tour: Yes (additive UI, i18n catalogs, and lock-free RTA display tap; song/rig JSON unchanged)
```

### Play & Mix Without Fighting the Screen
- **Fanfare now speaks 22 bundled languages out of the box (23 with English) with zero audio interruption:** flip languages live from the top-bar globe button across the entire desktop console, the wireless **Tablet Stage HUD**, 22 full HTML **Stage Survival Manuals** with localized screenshots, and **Stage Genie** (`help.html`).
- **See the frequency problem you are hearing while you EQ:** the `DYN` strip's 10-band Graphic EQ now overlays a real-time **RTA POST EQ** spectrum analyzer so harshness, mud, or feedback rings show up visually right under the sliders.
- **Tweaking Hairspray and Quadra patches no longer feels cramped:** redesigned **Hairspray** and **Quadra Edit** views give oscillators, filters, envelopes, and 4-part layer controls clear visual hierarchy on bright or dark stages.

---

## v2.0.1

### Patch Changes & Practice Without Dropouts
- **Auditioning built-in sounds no longer makes you hunt across five separate synth windows — or overwrite a loaded VST by mistake:** the unified **Fanfare Sounds** browser searches **Quadra**, **Doo-B**, **HotelBar**, **Hairspray**, and **Poloshirt FM** (plus your user patches) in one place, and warns you before replacing an occupied slot.
- **Switching Quadra patches while holding a chord no longer clicks or chops off your tail:** background SF2/SFZ bank staging crossfades smoothly in 160 ms while dropped layers fade out naturally.
- **Practicing tough sections no longer needs a separate slow-downer app or a printed binder:** **Gig Notepad** adds Dark-Stage Night Mode, MIDI pedal page turns, A-B Practice Loops, 75%/85%/100% pitch-locked slow-down, and live Wi-Fi PDF mirroring straight to your tablet HUD.
- **Swapping keyboards at a backline gig no longer forces you to edit every song:** **Stage Setups** (`Rig -> Stage Setups...`) binds your strips to logical roles like `@Main Keys` or `@Upper Keys` (up to 31 MIDI devices), so one-tap **Learn** at soundcheck rewires your whole setlist in seconds.
- **Recording the show no longer eats disk space with giant uncompressed WAVs unless you want them:** the lock-free FOH Mains Recorder now captures directly to **16/24-bit WAV, 16-bit FLAC, or 192/320 kbps MP3**, and console scribble strips now display the cued or playing MP3 break-music title automatically.
