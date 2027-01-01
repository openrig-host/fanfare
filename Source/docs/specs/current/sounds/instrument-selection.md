# Built-in instrument and sound selection

[Current internal contracts](../README.md) · Observed on `ba11528`

How the Sounds browser selects an instrument or preset for a rack strip and how that choice survives reopening the song.

## Owners and callers

`EnginePresetSources` collects `SoundEntry` objects from the instrument engines and user libraries. `SoundLoader` translates a selection into an update on a `RackSlot` chain position. The processor owns its engine-specific preset state, and song capture and restore carry that state through the rack.

## Observed contract

- The browser catalog combines engine-specific factory and user entries, adds curation, and marks Quadra and Grand 73 entries whose sample bank is absent. A catalog entry identifies an engine and preset or patch; the engine state remains the playable representation. Grand 73 (`Source/Synth/Grand73/Grand73Processor.h`, `Source/Synth/Grand73/ui/Grand73Component.cpp`) defaults to the shared Chateau Grand SF2 and also supports optional PKCubed FLAC-streaming piano bodies (`Yamaha Church Grand` `BNK5`, `Family Upright` and `Family Upright (Felt)` `BNK4` via `Source/Synth/PKCubedPiano/PKCubedPianoProcessor.h`, loaded asynchronously from disk), shaping the active body through 5-band Tone EQ, Room Spaces, and MIDI/Expression controls; song persistence writes additive `isGrand73` + `grand73State` (including additive `pianoBody`, default `0`) keys in `FanfareEngine.cpp`. [Catalog and curation](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/Sounds/EnginePresetSources.h#L18) · [Quadra catalog entries](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/Sounds/EnginePresetSources.h#L30)
- The Sounds loader can fill an empty chain position or replace one marked `fromSounds`. A manually occupied position is protected. Live save and restore carry the marker through typed song state, which lets a browser-managed position remain replaceable after reopening a song. [Replacement rules](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/Sounds/SoundLoader.h#L20) · [Capture](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.cpp#L2681) · [Restore](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.cpp#L2890) · [Replacement and round-trip tests](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/tools/selftest.cpp#L3720)
- Quadra’s seamless path checks for a patch and sample bank, then can return `Staging` while its completion callback reports the result. Other engines use a synchronous path. Some, including Hairspray and Poloshirt, change the processor type before confirming that the requested patch exists. A `Failed` result alone therefore gives no guarantee that the chain position is untouched. [Quadra lookup and staging](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/Sounds/SoundLoader.h#L169) · [Hairspray and Poloshirt](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/Sounds/SoundLoader.h#L98)

## When changing this area

Add sound sources through catalog collection and invoke the existing loader from a new browser surface. Use the existing slot and processor lifecycle and test what remains playable if replacement fails or is superseded. Treat downloaded bank placement as a separate operation.

## Verification

Use the existing curated preset, replacement and round-trip cases. Add cases for a missing or invalid preset, a missing sample bank and two closely spaced selections that complete asynchronously. Assert the actual processor type, playable state, visible result and `fromSounds` flag.

## Related contracts

[Sound Library installation](../sounds/library-install.md) · [Plug-in and processor instances](../host/plugin-instances.md) · [Song documents](../song/documents.md)
