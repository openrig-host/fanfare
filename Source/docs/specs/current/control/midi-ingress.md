# MIDI input, Learn and app commands

[Current internal contracts](../README.md) · Observed on `ba11528`

Where one MIDI message becomes a command, a Learn assignment or playable input.

## Owners and callers

`MainComponent::handleIncomingMidiMessage` receives hardware events. `StageSetupManager` conditions them, `MidiLearnBus` offers to capture them, and `SetupMidiTriggers` owns the app-wide trigger table. Playable events go to collectors and then per-strip routing in the engine.

## Observed contract

- Enabled external clock and start/stop are handled before ordinary events. Other messages go through Stage conditioning or the backup map. CC Learn runs before live CC commands. Chart Note bindings can consume both press and release. Channel-10 drum/pad notes pass straight to playable and sampler routing (the legacy hardcoded Channel-10 quick-load shortcut was removed so controller pads never pop up the Load Song dialog). [MIDI ingress](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MainComponent.h#L692) · [Learn and chart handling](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MainComponent.h#L797) · [Shortcut notes](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MainComponent.h#L935)
- Program Change mode can ignore, forward or switch. Switch mode checks the app trigger table, then a learned or explicitly assigned snapshot match, then the snapshot index. Songs, Setlist entries, and Snapshots can be assigned an explicit Program Change (`1..128` displayed, `0 = Off`, persisted as raw MIDI `0..127` / `-1` = off) and MIDI channel (`Omni` or `1..16`) via `ProgramChangePickerPopover`, which also offers to enable `PcSwitchRig` mode when Program Change mode is not set to switch. The app table persists separately and CC edge tracking is keyed by channel and CC number. The strip applies its own filtered fader, mute, swap, parameter and pass-through rules. [Program Change](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MainComponent.h#L821) · [PC picker](../../../../ProgramChangePickerPopover.h) · [Trigger lookup and edges](../../../../SetupMidiTriggers.h) · [Strip CC processing](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/RackSlot.h#L2572)
- Commands that need the UI use message-thread callbacks. Some capture a strip or snapshot index. The callback's view may have changed by execution time, so verifying that a target is still the intended one matters when changing those commands. [Backing and practice CC paths](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MainComponent.h#L896)

## When changing this area

Find the store that already owns the assignment. Follow its Learn path and runtime dispatch together. Check whether the message is consumed, forwarded, or assigned while the editor listens. A new app-wide route can affect musical notes even when its target UI is unavailable.

## Verification

Try Learn before an already assigned trigger, two devices sending the same CC, press and release across a song switch, and both Program Change switching and forwarding. Check the destination state and any sound or MIDI that also passes through.

## Related contracts

[Stage Setup](../control/stage-setup.md) · [Strip MIDI assignments](strip-midi-assignments.md) · [Controller layouts](controller-layouts.md) · [Held notes](../audio/notes-and-sustain.md) · [Charts and practice](../media/charts-and-practice.md) · [Setlist and shortcuts](../song/setlist-and-preload.md)
