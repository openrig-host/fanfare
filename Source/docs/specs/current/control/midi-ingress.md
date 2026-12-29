# MIDI input, Learn and app commands

[Current internal contracts](../README.md) · Observed on `ba11528`

Where one MIDI message becomes a command, a Learn assignment or playable input.

## Owners and callers

`MainComponent::handleIncomingMidiMessage` receives hardware events. `StageSetupManager` conditions them, `MidiLearnBus` offers to capture them, and `SetupMidiTriggers` owns the app-wide trigger table. Playable events go to collectors and then per-strip routing in the engine.

## Observed contract

- Enabled external clock and start/stop are handled before ordinary events. Other messages go through Stage conditioning or the backup map. CC Learn runs before live CC commands. Chart Note bindings can consume both press and release. Channel-10 drum/pad notes pass straight to playable and sampler routing (the legacy hardcoded Channel-10 quick-load shortcut was removed so controller pads never pop up the Load Song dialog). [MIDI ingress](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MainComponent.h#L692) · [Learn and chart handling](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MainComponent.h#L797) · [Shortcut notes](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MainComponent.h#L935)
- Program Change mode can ignore, forward or switch. Switch mode checks the app trigger table, then a learned or explicitly assigned snapshot match, then the snapshot index. Songs, Setlist entries, and Snapshots can be assigned an explicit Program Change (`1..128` displayed, `0 = Off`, persisted as raw MIDI `0..127` / `-1` = off) and MIDI channel (`Omni` or `1..16`) via `ProgramChangePickerPopover`, which also offers to enable `PcSwitchRig` mode when Program Change mode is not set to switch. The app table persists separately and CC edge tracking is keyed by channel and CC number. The strip applies its own filtered fader, mute, swap, parameter and pass-through rules. [Program Change](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MainComponent.h#L821) · [PC picker](../../../../ProgramChangePickerPopover.h) · [Trigger lookup and edges](../../../../SetupMidiTriggers.h) · [Strip CC processing](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/RackSlot.h#L2572)
- Commands that need the UI use message-thread callbacks. Some capture a strip or snapshot index. The callback's view may have changed by execution time, so verifying that a target is still the intended one matters when changing those commands. [Backing and practice CC paths](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MainComponent.h#L896)

## Stage Setup commands

Device-qualified Learn captures a raw incoming gesture before unrelated live commands. Stage CC/Note commands run before legacy app triggers once Learn has had its opportunity. The active Stage Setup and song rebuild the effective table. A song override or disable replaces the shared entry for a target. Same-source, same-channel conflicts for different scoped targets are rejected on assignment. Previously saved legacy strip CCs retain priority over a shared default for the same destination until the musician explicitly replaces or inherits it. App-wide and plug-in Learn paths keep their existing storage. [Ingress](../../../../MainComponent.h) · [Learn](../../../../MidiLearnBus.h) · [Scope and conflicts](../../../../StageSetupManager.h)

Toggle CCs use a press and release threshold and track raw channels independently. A claimed Note On retains its raw endpoint, channel and note until release, including while switching setups and when clearing a chart binding. Song-specific deferred commands recheck the song and setup before applying; scoped commands matched during rig apply are consumed. The live trace indicates playable input entering the strip router; it cannot report native plug-in MIDI Learn or certify that a particular downstream instrument sounded.

## Live verification

Open the **MIDI monitor** from the sidebar or the mapping editor. Play a note or move a control on each device. The event identifies the source, channel, input value, conditioning changes and the dispatch decision. Select a command in **Stage Setup → MIDI Mappings** to compare shared and song assignments. Check that an unrelated keyboard sending the same CC stays on the playable input path. Try one-board fallback, then switch songs and confirm inheritance, an explicit override and disable.

If a chart page or seek action captures a note, move that key or pad once. Review the live event, select **Clear chart note** and confirm the displayed action and MIDI note number. Only that note binding is cleared. Verify the same key then appears as playable input and the separate CC binding still works. [Monitor and clear action](../../../../MidiMonitorComponent.h)

## When changing this area

Find the store that already owns the assignment. Follow its Learn path and runtime dispatch together. Check whether the message is consumed, forwarded, or assigned while the editor listens. A new app-wide route can affect musical notes even when its target UI is unavailable.

## Verification

Try Learn before an already assigned trigger, two devices sending the same CC, press and release across a song switch, and both Program Change switching and forwarding. Check the destination state and any sound or MIDI that also passes through.

## Related contracts

[Stage Setup](../control/stage-setup.md) · [Strip MIDI assignments](strip-midi-assignments.md) · [Controller layouts](controller-layouts.md) · [Held notes](../audio/notes-and-sustain.md) · [Charts and practice](../media/charts-and-practice.md) · [Setlist and shortcuts](../song/setlist-and-preload.md)
