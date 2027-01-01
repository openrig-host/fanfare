# Stage Setup, device roles and templates

[Current internal contracts](../README.md) · Observed on `ba11528`

How a song refers to a job such as Main Keys and how the selected setup maps that job to equipment.

## Owners and callers

`StageSetupManager` owns profiles, roles, physical names and per-device MIDI conditioning. `ControllerProfile` holds the active controller layout used by the UI and relevant instruments. The desktop applies audio-device choices and publishes strip input masks.

## Observed contract

- A strip can name a physical port or a Stage Setup role. The desktop builds its live mask from enabled device identifiers. A role with one matching port uses that port. A duplicate display name is ambiguous and does not broadcast to both endpoints. Explicit missing-role policies are **Use Main Keys**, **Leave unassigned**, and **All MIDI inputs (legacy)**. Existing unresolved roles retain their historical fallback where no physical assignment was saved. New roles and newly created setups default to unassigned. Two roles may explicitly use the same keyboard. [Role resolution](../../../../StageSetupManager.h) · [Mask publication](../../../../MainComponent.cpp)
- **CC Assignment Manager (Mixer & Strip tab)** and **Stage Setups → MIDI Mappings** both edit device-qualified FOH level, IEM base level, and Mute via `StageSetupManager` (with every plugin/instrument/rack CC entry point routed through `MainComponent::openCCMappingDialogForSlot`), while **Stage Setups → MIDI Mappings** also provides a rig-wide clickable overview table including Click and backing-track Play/Pause. Shared bindings (`Every song`) address mixer positions and are written immediately to the active Stage Setup (rolling back in-memory mutations and surfacing an error if disk persistence fails). Effective collision validation runs on every control mutation, including reverting a disabled song override, and unresolved collisions (e.g. collapsing two roles onto one keyboard) are flagged in the UI. Per-song overrides (`Just this song`) and mutes are stored in the song file with confirmed async Save Song reporting and song-switch resync. Removing a global role immediately rebuilds conditioning and control caches; disconnecting a MIDI endpoint retires its held stage-note entries. New shared hardware bindings learn raw CC or Note On as appropriate, using the exact learned channel, and fresh default setups seed roles as `unassigned`. Click can toggle or follow a CC threshold. Existing experimental records without an input policy keep conditioned behavior. The room-effects field from the earlier prototype is carried through the profile serializer. [Strip CC module](../../../../CCMixerStripModule.h) · [Mapping overview](../../../../StageMidiControlsEditor.h) · [Binding owner](../../../../StageSetupManager.h)
- Incoming conditioning can force a MIDI channel, transpose notes, shape Note-On velocity curves (`Linear`, `Soft`, `Hard`, `Max` — preserving velocity `0` as Note-Off and clamping non-zero Note-Ons to `1..127`), invert sustain polarity (`CC 64`), or remap CCs for the source. The MIDI callback uses the backup-keyboard remap when Stage Setup conditioning does not apply. A saved layout describes controls and drawbars. It is a different concept from a live role or per-strip learned assignment. [Stage conditioning](../../../../StageSetupManager.h) (`DeviceAliasBinding::velocityCurve`, `applyVelocityCurve`, `StageSetupManager::conditionIncomingMidi`) · [Conditioning UI](../../../../StageSetupModal.h) (`DeviceConditioningPopover`) · [Backup route](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MainComponent.h#L725) · [Controller profile](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/ControllerProfile.h#L28)
- A Stage Setup may capture an audio configuration and output offsets. Desktop activation attempts to apply these and may use driver fallbacks. Song apply can also set output offsets. Order affects the hardware route. [Stage activation](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MainComponent_Menus.cpp#L2356) · [Song apply](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.cpp#L1785)
- **Export → Export selected setup** writes one portable profile with its MIDI roles, conditioning, shared controls, and captured audio settings. **Import → Import one setup** adds a copy with a fresh ID and a distinct name while keeping the active setup. New role names are added to the global list and remain unassigned in other setups. The imported copy can be reviewed before activation, including changing device names that differ between computers. Full export and restore continue to use the library format. Song overrides are stored in song files. [Transfer controls](../../../../StageSetupModal.h) · [File handling](../../../../StageSetupManager.h)

## When changing this area

Use roles when a song should follow whichever keyboard has that job. Resolve through the existing desktop mask refresh when inventory or setup changes. Keep hardware naming, a controller's message layout, and the action assigned to a gesture distinct.

## Verification

Exercise a one- and two-keyboard rig, unassigned and explicit Main Keys fallback, identical port names, the same CC on a keyboard and controller, and an override or disable across song switches and restart. Check the effective assignment in the editor and confirm input and dispatch in the [MIDI monitor](midi-ingress.md#live-verification).

Export one setup and import it into a library that already has a setup with that name. Check that both copies exist and the active setup stays selected. Reopen the library and verify the imported copy still has its device roles and shared mappings.

## Related contracts

[Audio and MIDI devices](../host/device-session.md) · [MIDI event handling](../control/midi-ingress.md) · [Controller layouts](controller-layouts.md)
