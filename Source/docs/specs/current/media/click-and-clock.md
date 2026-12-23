# Song click, player count-in and MIDI clock

[Current internal contracts](../README.md) · Observed on `ba11528`

Where tempo and beat come from and which mixes get the audible cues.

## Owners and callers

`FanfareEngine` owns the authored song tempo and the effective host tempo. The engine’s IEM click generator renders the song click. Desktop MIDI ingress feeds external clock into the engine. Each backing player owns its own count-in.

## Observed contract

- Setting song click BPM also updates effective BPM. Setting effective BPM updates the plug-in playhead, click and strip arpeggiators without writing the stored song BPM. Song apply sets BPM and meter (`setSongTimeSignature`, syncing both `FanfarePlayHead` and `IemClickTrack`) when those fields are present. Snapshots may specify an optional `bpmOverride` (`30..260` BPM; `0` = follow song BPM) which updates effective BPM on `loadScene` without overwriting `songClickBpm`. This block leaves an absent legacy field and the click enable flag at their existing values. [Tempo setters](../../../../FanfareEngine.h) (`setSongClickBpm`, `setMasterBpm`, `setSongTimeSignature`, `setSceneBpmOverride`) · [Song apply](../../../../FanfareEngine.cpp)
- With MIDI clock input enabled, the input callback consumes timing and start, continue and stop messages before Stage Setup conditioning, filtered by the optional `MidiClockInTracker` source device name so multiple MIDI inputs never collide. Smoothed pulses drive effective BPM, Start resyncs Beat 1 and starts the playhead, and Stop halts the playhead. Tap Tempo (`kTapTempoKey`) and Beat-1 Resync (`kSyncBeat1Key`) can also be MIDI-learned to any CC footswitch/button via `SetupMidiTriggers`. The audio callback advances `FanfarePlayHead` PPQ, bar count, and last-bar-start unconditionally (even with zero MIDI outputs open), and emits timestamped 24 PPQN clock (`0xF8`) with configurable latency compensation (`midiClockOutOffsetMs`, `-30..+30 ms`) plus optional Start/Stop/Continue (`0xFA`/`0xFC`/`0xFB`) across all selected MIDI Clock Out ports via JUCE's background MIDI output thread. Panic, transport stop, and song switches also emit external All-Notes-Off (`CC 123`) and Sustain-Off (`CC 64 = 0`) across opened MIDI outputs for stop hygiene, and song switches reset `FanfarePlayHead` cleanly to Bar 1, Beat 1. When external MIDI Clock In drops out for `>500 ms`, Fanfare holds the last known BPM and reports `EXT LOST (HOLD)` in the Click popover until pulses resume. Clock routing preferences persist in `AppSettings`. [Clock engine](../../../../MidiClockEngine.h) (`TapTempoTracker`, `MidiClockInTracker`, `MidiClockOutGenerator`) · [Incoming clock](../../../../MainComponent.h) · [Host position and multi-port clock output](../../../../FanfareEngine.h) · [Click & Clock popover](../../../../MainComponent_Menus.cpp)
- By default (`clickOutputMask == 0`), the song click goes to the monitor mix and also falls back to the main mix if the first channel of the configured monitor pair is unavailable. When a custom per-channel bitmask is set via `setClickOutputMask` / `toggleClickOutputChannel` (e.g. `Out 3, 4, 8`) and at least one selected channel exists on the active interface, the song click renders once into a pre-allocated mono scratch buffer and sums strictly onto the selected hardware outputs (falling back to IEM/FOH if none of the selected channels exist on a smaller interface). `IemClickTrack` supports 5 allocation-free synthesized tones (`Woodblock`, `Rimshot`, `Cowbell`, `Beep`, `SoftPulse`), persisted with `clickOutputMask` in `AppSettings`. During `1-Bar` or `2-Bar` count-in modes, ticks are pitched distinctly higher (`×1.25` frequency, tighter decay) and signal completion on Beat 1 to resync `FanfarePlayHead` and emit MIDI Clock Start (`0xFA`). A backing count-in uses its loaded track BPM when it is at least 40, otherwise 120, and four beats per bar. The engine adds the backing cue and count-in to the monitor mix only. [Song click routing](../../../../FanfareEngine.h) (`setClickOutputMask`, `toggleClickOutputChannel`, `clickOutputMask`) · [Click tones](../../../../IemClickTrack.h) (`IemClickTrack::Sound`) · [Backing count-in](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/Mp3PlayerProcessor.h#L666) · [Backing cue routing](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.h#L961)

## When changing this area

Reuse the engine’s tempo setters and keep the authored tempo, effective tempo, playhead playing flag, audible click toggle and each backing count-in separately identifiable. Check both cue paths when changing routing.

## Verification

Open a song with explicit BPM and meter, then a legacy song without them. Feed clock pulses and transport messages and verify effective tempo and playhead state separately from the saved tempo. Check song click and backing count-in at the actual outputs with and without a dedicated monitor pair.

## Related contracts

[Backing playback](../media/backing-playback.md) · [Mix and outputs](../audio/mix-and-outputs.md) · [MIDI ingress](../control/midi-ingress.md) · [Song transition](../song/transition.md)
