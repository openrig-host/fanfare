# Fanfare Release Notes

Plain-English, musician-facing notes for each Fanfare release: what changed on stage, what stopped getting in your way, and whether it is safe to install mid-tour.

For the detailed subsystem-by-subsystem engineering ledger, see **[CHANGELOG.md](CHANGELOG.md)**.

> **Writing convention for future releases:** Keep `CHANGELOG.md` as the technical record. Write entries here as **active solutions and fixes** from the player's chair (*"Fanfare now resets the clock to Bar 1 when you switch songs"* or *"Deleting a song in Chinese no longer claims you're deleting a preset"*), and start every Recommended Release (`vX.Y.Z`) with the mandatory two-line **Gig Risk Header** + promoted commit SHA per [release-policy.md](Source/docs/specs/current/platform/release-policy.md).

---

## Upcoming in v2.1 (Rolling Nightly Preview)

*Nightly builds (`prerelease: true`) publish automatically from `trunk` for real-rig testing and never push to Microsoft Store or macOS Sparkle.*

### Timing, Click & MIDI Clock That Stay Put on Stage
- **Song switches now snap the transport cleanly back to Bar 1** instead of carrying leftover bar/beat phase into the next tune, and a live **EXT clock lock badge** (`INT MASTER` / `EXT WAITING` / `EXT LOCKED` / `EXT LOST (HOLD)`) tells you at a glance whether an external drummer track or hardware clock is actually locked.
- **Count-in clicks now pitch up a major 3rd** so your band hears the count-in clearly over stage wash, and **MIDI Clock Start (`0xFA`) fires squarely on Beat 1** instead of jumping the gun during count-in.
- **External gear and touch dynamics respond the way you set them:** added per-device **Velocity Curves** (`Soft`, `Linear`, `Hard`, `Max 127`) in Stage Setups, plus a dedicated **MIDI Program Change picker** (`1-128` + channel/Omni) for hands-free song and snapshot switching.

### Languages, Manuals & Mobile Fixes
- **Bangla (`বাংলা`, `bn`) joins the nightly lineup** as the 23rd translated language (24 total with English), using native OS complex-script shaping (`Nirmala UI` on Windows, `Kohinoor Bangla` on macOS).
- **Shared action buttons no longer suffer from context bleed:** deleting a song or take in Simplified Chinese now says *"Delete"* (`删除`) instead of *"Delete preset"*, removing an item in Indonesian says *"Remove"* (`Hapus`) instead of *"Delete action"*, Russian *"Off"* now says `Выкл.` instead of *"No"*, and Ukrainian no longer translates your *"Rig"* menu as an animal horn (`Ріг` -> `Риг`).
- **The Language Picker no longer scrambles Punjabi:** fixed a mixed-script UTF-8 escape that spliced Gujarati letters into `ਪੰਜਾਬੀ`, cleaned out three Hindi-spliced words in `pa.json`, and fixed six double-escaped multiline tooltip/scale keys across all catalogs so they actually translate at runtime.
- **Reading the Stage Survival Manual on a phone no longer cuts off the chapter drawer or language picker:** the mobile sidebar now overlays cleanly within the screen width instead of shoving the page off-canvas, and wide reference tables scroll horizontally instead of blowing out the viewport.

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
