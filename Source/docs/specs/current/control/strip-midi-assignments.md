# Strip MIDI assignments and parameter targets

[Current internal contracts](../README.md) · Observed on `ba11528`

How a learned knob or switch reaches one mixer or processor target inside the selected strip.

## Owners and callers

`CCMappingComponent` (with `CCMixerStripModule`) edits and learns both per-strip Stage Setup shared mixer controls (`Every song` vs `Just this song` overrides via `StageSetupManager`) and per-song plugin/passthrough/swap assignments (`RackSlot`). `RackSlot` owns the legacy fader/switch fields, parameter map, swap pair, and passthrough rules. Song and strip capture and restore carry song-local assignments separately from Stage Setup shared controls and controller layouts.

## Observed contract

- A strip’s mixer assignments are individual CC fields. Its processor parameter map is keyed by CC number and stores a chain index, parameter identity or index, range, inversion and toggle mode. Setting an entry for the same CC replaces the parameter mapping for that CC. Toggle state and the held-press detector are runtime fields. [Learn writes the map](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/CCMappingComponent.h#L689) · [Map and transient state](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/RackSlot.h#L2186) · [Saved mixer assignments](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.cpp#L2548) · [Restore parameter map](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.cpp#L2819)
- Hosted plug-in resolution looks for a parameter ID first and falls back to the saved parameter index. The cache holds a pointer into the current instance. Song and strip restore revalidate these mappings after loading the chain. Built-in instruments also have an index-based parameter path. [Parameter resolution and refresh](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/RackSlot.h#L2191) · [Song refresh](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.cpp#L2196) · [Strip refresh](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.cpp#L2942) · [Built-in mapping](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/RackSlot.h#L2646)
- The strip applies mixer CC operations before taking the parameter-map try-lock. Resolved parameter CCs are normally consumed unless assigned passthrough. The filter also drops mixer CCs, with explicit direct-pass and armed-Learn exceptions. Parameter state and outgoing raw MIDI are separate effects to check. [Mixer and parameter ordering](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/RackSlot.h#L2582) · [Consumption and toggle](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/RackSlot.h#L2646) · [Filter exceptions](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/RackSlot.h#L2549)
- When global bidirectional MIDI controller feedback is enabled (`FanfareEngine::syncMidiFeedback`), Fanfare emits both mixer CCs (`fohCC`, `iemCC`, `muteCC`, `swapCC`) and mapped plugin/built-in parameter CCs (`RackSlot::collectMappedFeedbackCCs`) on the configured feedback device and channel. Parameter values are inverse-mapped through `RackSlot::ccValueFromParamValue` (handling sub-ranges, `invert`, and `toggle` mode), and built-in instrument parameters are read lock-free through `RackSlot::tryReadBuiltinParameter`. Outgoing values are deduplicated per CC via `lastFeedbackCC` to avoid redundant writes and echo loops; clicking **Sync Now** or re-enabling feedback forces a full resend.

Shared Stage Setup assignments reach the existing FOH, IEM base and mute setters. Learning a shared ("Every song") default preserves existing saved song legacy CCs. Explicitly migrating via **Use Stage** / **Clear legacy** clears the matching legacy CC on the live strip and across snapshots that share that same legacy CC (preserving intentionally distinct snapshot-specific CCs). When a song has an explicit song-local Stage override or Mute on a strip, `RackSlot::stageControlSuppressMask` prevents legacy `RackSlot::applyCCMappings()` from firing even if a snapshot recall restores an old legacy CC. [Stage Setup](stage-setup.md) · [Runtime precedence](midi-ingress.md#stage-setup-commands)

## When changing this area

Use the existing map and cache refresh when changing the strip editor or plug-in replacement. For an operation that should follow the active song or a controller across songs, resolve its scope before choosing a store. Check both ends of Learn, and search the filter and passthrough code when changing assignment behavior. Keep ``applyBuiltinParameter`` and ``tryReadBuiltinParameter`` symmetric when adding built-in parameter indices.

## Verification

Learn one fader and one processor parameter. Use the same CC number in different conditioned input paths, reload a song and a strip preset, reorder plug-in parameters in a fixture, and try direct passthrough. Observe both the intended destination and any raw message reaching the processor. For bidirectional feedback (Discussion #20), unit tests in ``tools/selftest.cpp`` verify ``ccValueFromParamValue`` scaling/inversion/toggle/degenerate ranges, ``tryReadBuiltinParameter``, and ``collectMappedFeedbackCCs``; live LED-ring hardware verification remains to be checked on a physical controller or virtual MIDI loopback.

## Related contracts

[MIDI ingress](../control/midi-ingress.md) · [Stage Setup](../control/stage-setup.md) · [Strip processing](../audio/strip-processing.md) · [Plug-in instances](../host/plugin-instances.md) · [Song documents](../song/documents.md)
