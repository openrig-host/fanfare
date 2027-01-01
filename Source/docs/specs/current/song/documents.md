# Song files, strip files and save history

[Current internal contracts](../README.md) · Observed on `ba11528`

What belongs to a saved arrangement and how the supported read, capture and write paths differ.

## Owners and callers

`RigSerializer` detects and migrates song schema versions and encodes typed song and strip data. The live engine captures and applies rack state. `MainComponent` chooses files and calls `SaveHistory` around normal load and save.

## Observed contract

- Song JSON contains channels, plug-in state, snapshots, note tabs, media references and song click settings. Validation rejects unsupported future versions and certain invalid structures. The raw parsed data is consumed by the builder and engine. [Song data](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/RigModel.h#L216) · [Parse and migrate](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/RigSerializer.h#L50)
- Normal Save calls `exportRigToJson`, which captures the active snapshot before writing. A song's live strip record writes one base `level` and a separate `iemOffset` trim. On load that one base initializes both faders. Snapshot state stores separate bases. Typed song serialization and strip interchange have separate paths, so a round trip through one does not establish what the others keep. [Desktop save](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MainComponent_RigOps.cpp#L816) · [Live export](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.cpp#L1381) · [Channel fields](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.cpp#L1426) · [Song application](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.cpp#L1880) · [Snapshot fields](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.cpp#L1696) · [Strip codec](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/RigSerializer.cpp#L801)
- Full song saves use a temp file and backup. Save history records versions and has a restore path. Media and plug-in references can point outside the song file. Both `RackSlot::getChainSize()` and `RigSerializer` (typed song `songToVar`/`varToSong` and strip `serializeStripVar`/`parseStripVar` codecs) include additive `isGrand73`/`grand73State` fields across all four chain positions while preserving default loading for legacy files. [Atomic save](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/RigSerializer.h#L83) · [Save history](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/SaveHistory.h#L266)

## When changing this area

For a saved field, inventory the live Save, song apply, typed, snapshot and strip paths that own or reuse it. Reuse field helpers such as `StripState` for values with the same meaning. Keep defaulting and migration tests in the path that reads real existing files.

## Verification

Use an old fixture and explicit expected values. Save and reopen through the desktop engine, test typed and strip round trips if they carry the field, and inspect a failed write or restore when changing file operations.

## Related contracts

[Song transition](../song/transition.md) · [Snapshots](../song/snapshots.md) · [Settings and storage](../platform/application-data.md) · [Mixer values](../audio/mix-and-outputs.md)
