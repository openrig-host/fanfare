# Song click, player count-in and MIDI clock

[Current internal contracts](../README.md) · Includes migration step 1C

Where tempo and beat come from and which mixes get the audible cues.

## Owners and callers

`FanfareEngine` owns the authored song tempo and the effective host tempo. The engine’s IEM click generator renders the song click. Desktop MIDI ingress feeds external clock into the engine. Each backing player owns its own count-in.

## Observed contract

- Setting song click BPM also updates effective BPM. Setting effective BPM updates the plug-in playhead, click and strip arpeggiators without writing the stored song BPM. Song apply sets BPM and meter when those fields are present. This block leaves an absent legacy field and the click enable flag at their existing values. [Tempo setters](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.h#L1418) · [Song apply](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.cpp#L1804)
- With MIDI clock input enabled, the input callback consumes timing and start, continue and stop messages before Stage Setup conditioning. Smoothed pulses drive effective BPM, while start and stop change the plug-in playhead’s playing flag. The audio callback advances the host beat position and can send MIDI clock to the configured output. [Incoming clock](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MainComponent.h#L698) · [Host position and clock output](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.h#L921)
- The song click goes to the monitor mix. It also goes to the main mix when neither channel of the configured monitor pair is available for the current audio block. A single available monitor output keeps the click on the monitor mix. A backing count-in uses its loaded track BPM when it is at least 40, otherwise 120, and four beats per bar. The engine adds the backing cue and count-in to the monitor mix only. [Song click routing](../../../../FanfareEngine.h#L968) · [Backing count-in](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/Mp3PlayerProcessor.h#L666) · [Backing cue routing](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.h#L961)

## When changing this area

Reuse the engine’s tempo setters and keep the authored tempo, effective tempo, playhead playing flag, audible click toggle and each backing count-in separately identifiable. Check both cue paths when changing routing.

## Verification

Open a song with explicit BPM and meter, then a legacy song without them. Feed clock pulses and transport messages and verify effective tempo and playhead state separately from the saved tempo. Use `selftest --offline-render` to check the song click on a complete or partial monitor pair, and its main-output fallback when the monitor pair is unavailable. Check backing count-in separately at the actual outputs.

## Related contracts

[Backing playback](../media/backing-playback.md) · [Mix and outputs](../audio/mix-and-outputs.md) · [MIDI ingress](../control/midi-ingress.md) · [Song transition](../song/transition.md)
