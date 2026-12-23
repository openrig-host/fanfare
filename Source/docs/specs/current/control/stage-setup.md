# Stage Setup, device roles and templates

[Current internal contracts](../README.md) · Observed on `ba11528`

How a song refers to a job such as Main Keys and how the selected setup maps that job to equipment.

## Owners and callers

`StageSetupManager` owns profiles, roles, physical names and per-device MIDI conditioning. `ControllerProfile` holds the active controller layout used by the UI and relevant instruments. The desktop applies audio-device choices and publishes strip input masks.

## Observed contract

- A role or literal device name can be saved in a strip. Resolution uses the active Stage Setup. The desktop builds the live mask from enabled device identifiers and resolved names. If all matches fail and a role is unresolved, the current fallback is All MIDI Inputs. [Role lookup](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/StageSetupManager.h#L113) · [Mask resolution and fallback](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MainComponent.cpp#L1876)
- Incoming conditioning can force a MIDI channel, transpose notes, shape Note-On velocity curves (`Linear`, `Soft`, `Hard`, `Max` — preserving velocity `0` as Note-Off and clamping non-zero Note-Ons to `1..127`), invert sustain polarity (`CC 64`), or remap CCs for the source. The MIDI callback uses the backup-keyboard remap when Stage Setup conditioning does not apply. A saved layout describes controls and drawbars. It is a different concept from a live role or per-strip learned assignment. [Stage conditioning](../../../../StageSetupManager.h) (`DeviceAliasBinding::velocityCurve`, `applyVelocityCurve`, `StageSetupManager::conditionIncomingMidi`) · [Conditioning UI](../../../../StageSetupModal.h) (`DeviceConditioningPopover`) · [Backup route](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MainComponent.h#L725) · [Controller profile](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/ControllerProfile.h#L28)
- A Stage Setup may capture an audio configuration and output offsets. Desktop activation attempts to apply these and may use driver fallbacks. Song apply can also set output offsets. Order affects the hardware route. [Stage activation](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MainComponent_Menus.cpp#L2356) · [Song apply](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.cpp#L1785)

## When changing this area

Use roles when a song should follow whichever keyboard has that job. Resolve through the existing desktop mask refresh when inventory or setup changes. Keep hardware naming, a controller's message layout, and the action assigned to a gesture distinct.

## Verification

Exercise a one- and two-keyboard rig, an unresolved role, a missing interface input, and two devices with similar names. Verify which source actually reaches each strip.

## Related contracts

[Audio and MIDI devices](../host/device-session.md) · [MIDI event handling](../control/midi-ingress.md) · [Controller layouts](controller-layouts.md)
