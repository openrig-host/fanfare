# Snapshots within the loaded song

[Current internal contracts](../README.md) · Observed on `ba11528`

How a saved Verse or Chorus setting changes the playing rack without building a replacement song.

## Owners and callers

The engine stores scenes inside the song. `Scene` and `SlotState` hold per-snapshot values. The desktop rail and Program Change path ask the engine to recall a scene by index.

## Observed contract

- Stored scene data captures a subset of strip and playing state, including mix, ranges, transpose, DSP and MIDI settings. A scene can also carry a Program Change trigger and outgoing MIDI actions. The implementation applies current scene strip states by position. [Scene fields](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/Scene.h#L12) · [Apply scene](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.cpp#L236)
- Recall uses soft bypass and release rescue for some routing changes. It can change the levels or note ranges while held notes are still being tracked, and sends scene on-load MIDI after applying the scene. [Scene recall](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.cpp#L236) · [Held notes](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/SlotPatchRemain.h#L4)
- Song Save captures the current rack into the selected scene before writing. Full song apply reads the channel data, scene records and saved scene index. It can restore a display selection without executing the same operation as an explicit scene recall. [Save capture](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.cpp#L1381) · [Read scene index](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.cpp#L2349) · [Desktop snapshot command](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MainComponent_RigOps.cpp#L170)
- Scene records can carry legacy strip MIDI state. Where present, recall can change learned fader and mute CCs, channel override, input devices and shared sustain for the strip. Omitting those fields can take a different compatibility path. Preserve field-presence behavior when changing the codec. [Read optional MIDI state](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.cpp#L2327) · [Apply scene](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.cpp#L236)

## When changing this area

Trace scene capture, file representation and recall together when adding a recallable field. Use the normal scene command for a UI or MIDI entry point. Preserve soft changes and release behavior unless deliberately changing the performance contract.

## Verification

Hold a note across a snapshot that narrows its split or changes transpose, and verify release. For saved values, compare pressing the current snapshot button with reopening the song and then pressing the same button.

## Related contracts

[Song files](../song/documents.md) · [Song transitions](../song/transition.md) · [Notes and sustain](../audio/notes-and-sustain.md) · [MIDI dispatch](../control/midi-ingress.md)
