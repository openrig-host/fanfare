# C2. What a button or fader controls

**Status** Draft proposal · [Control spec index](README.md) · [Roadmap](../../architecture/roadmap.md) · [Live sound terms](../../architecture/terms.md) · [Current contract](../current/control/strip-midi-assignments.md)

## In a show or rehearsal

A fader can mean “change mixer channel 3” or “change the organ.” When the organ moves to channel 5, those two assignments deliberately behave differently. For any assignment, you should be able to see what it controls before you move it. The same command for the same target should have the same effect whether it comes from the screen, hardware, or tablet. Which kind of assignment to use for shared faders is still open.

## Current behavior and migration starting point

[Strip MIDI assignments](../current/control/strip-midi-assignments.md) and [Mixer outputs](../current/audio/mix-and-outputs.md) show numeric targets and differences among desktop, MIDI and tablet. Share one existing action and target first. Stable song-object targets and a catalogue of new actions can follow once a real caller needs them.

## Proposed rules

An action has a stable identifier, value or trigger semantics, eligible target kinds, availability rules and an execution entry point. Bindings can refer to a rig mixer position, song object, setlist occurrence, device role, or an explicit contextual target such as the selected practice player. Names and numeric positions may be displayed together. An action identifier stays stable when its display name changes.

A candidate mixer-control slice can define `Set FOH level`, `Set IEM base level`, `Set IEM trim`, `Set mute`, `Toggle mute` and `Set` or `Toggle click`. Keep MIDI value conversion at the input boundary. Keep mute state and clock-related execution in their existing engine or session owner. The same operation and target from the desktop, MIDI and remote MUST produce the same state change. A useful compatibility alias preserves the old remote IEM wire semantics with a documented trim mapping. [Current remote fader handler](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/Web/OpenRigWebServer.cpp#L1330)

The first shared bindings may use fixed mixer positions, including an explicitly supported Monitor In target. A song exception that needs to follow an authored strip or layer uses song identity. A future selected-strip or named mixer-role mapping requires its own declared semantics. Changing the song, renaming a strip, moving position or replacing a layer MUST have a defined effect for each kind of target. A disappeared song object leaves a diagnosable unresolved binding.

**Open decisions** [D1 shared fader targets](../../architecture/decisions.md#d1-what-should-a-physical-fader-follow)

## Proposed acceptance examples

| Given | Action | Expected result |
| --- | --- | --- |
| One mapping targets mixer position 3 and a second mapping targets the organ strip as a song object. | Move the organ to mixer position 5. | The first mapping still resolves to position 3. The second resolves to the organ at position 5. |

## Related specs

[C3 Which assignment wins when you use a control](c3-resolve-before-dispatch.md) · [C4 Keeping controls responsive and existing assignments working](c4-execution-boundary-and-compatibility.md) · [C5 Audience and headphone mix controls](c5-mixer-semantics.md) · [S4 Switching between sections of a song](../song/s4-snapshot-recall.md) · [P1 Songs in a setlist and songs on shortcuts](../song/p1-setlist-and-shortcut-identity.md)
