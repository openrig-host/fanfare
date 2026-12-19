# Built-in instrument and sound selection

[Current internal contracts](../README.md) · Includes the Phase 2 Hairspray replacement change

How the Sounds browser selects an instrument or preset for a rack strip and how that choice survives reopening the song.

## Owners and callers

`EnginePresetSources` collects `SoundEntry` objects from the instrument engines and user libraries. `SoundLoader` translates a selection into an update on a `RackSlot` chain position. The processor owns its engine-specific preset state, and song capture and restore carry that state through the rack.

## Observed contract

- The browser catalog combines engine-specific factory and user entries, adds curation, and marks Quadra entries whose sample bank is absent. A catalog entry identifies an engine and preset or patch; the engine state remains the playable representation. [Catalog and curation](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/Sounds/EnginePresetSources.h#L18) · [Quadra catalog entries](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/Sounds/EnginePresetSources.h#L30)
- The Sounds loader can fill an empty chain position or replace one marked `fromSounds`. A manually occupied position is protected. Live save and restore carry the marker through typed song state, which lets a browser-managed position remain replaceable after reopening a song. [Replacement rules](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/Sounds/SoundLoader.h#L20) · [Capture](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.cpp#L2681) · [Restore](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.cpp#L2890) · [Replacement and round-trip tests](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/tools/selftest.cpp#L3720)
- Quadra’s seamless path checks for a patch and sample bank, then can return `Staging` while its completion callback reports the result. Other engines use a synchronous path. The Poloshirt loader changes the processor type before looking up the requested preset. [Quadra lookup and staging](../../../../Sounds/SoundLoader.h#L171) · [Poloshirt replacement](../../../../Sounds/SoundLoader.h#L131)
- Hairspray resolves the factory preset or reads the user preset before changing the chain position. If that lookup fails, the playing instrument, its preset and its Sounds ownership remain in place. An existing user file must parse as a JSON object. A missing user file is eligible for a same-name factory preset, matched without regard to case. [Hairspray replacement](../../../../Sounds/SoundLoader.h#L98)

## When changing this area

Add sound sources through catalog collection and invoke the existing loader from a new browser surface. Use the existing slot and processor lifecycle and test what remains playable if replacement fails or is superseded. Treat downloaded bank placement as a separate operation.

## Verification

Run `selftest --sound-replacement` to exercise the Sounds browser loader with a truncated Hairspray user file. It checks the failure result, the prior processor and patch, a held note, and a successful retry after repair. It also checks the factory fallback for a missing user file. Use the existing curated preset and round-trip cases for other changes. For asynchronous replacement, exercise a missing sample bank and two closely spaced selections and check the final slot state. [Replacement regression](../../../../../tools/selftest.cpp#L4210)

## Related contracts

[Sound Library installation](../sounds/library-install.md) · [Plug-in and processor instances](../host/plugin-instances.md) · [Song documents](../song/documents.md)
