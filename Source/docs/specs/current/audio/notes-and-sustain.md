# Held notes, sustain and panic

[Current internal contracts](../README.md) · Observed on `ba11528`

How the rack releases the notes a player actually sounded, including after a change of range, transpose or routing.

## Owners and callers

`RackSlot` filters and routes strip and layer MIDI. `SlotPatchRemain` owns per-strip held-note, sustain and drain bookkeeping. The engine coordinates release rescue and panic during graph or scene changes.

## Observed contract

- The strip tracks the original note and the pitch it sent so a matching Note Off can reach the old pitch after transpose changes. Sustain tracks the contributing device bits. Layer filters have their own held-note masks, since an old release may need to cross a new range. [Held notes and sustain](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/SlotPatchRemain.h#L51) · [Layer filtering](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/RackSlot.h#L2972)
- Snapshot recall can arm release rescue when the device or channel changes. Soft bypass lets held notes and tails drain, while manual mute has a different immediate behavior. Full song application resets performance state and requests panic. [Snapshot path](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.cpp#L236) · [Drain state](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/SlotPatchRemain.h#L156) · [Full-song apply](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.cpp#L1785)
- A parallel stall path saves pending releases before returning to silence. Release handling therefore has callers in the normal MIDI route and in engine recovery. [Stall recovery](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.h#L803)

## When changing this area

Use the existing held-note and sustain bookkeeping when changing range, transpose, conditioning or mute behavior. Audit strip and layer paths and preserve the distinction between a snapshot transition and a hard mute or panic.

## Verification

Hold keys and a sustain pedal across a snapshot, port change, split change and note release. Add duplicate-pitch input from two sources when changing identity rules. Existing selftests exercise note release and tail behavior through the engine.

## Related contracts

[Snapshots](../song/snapshots.md) · [MIDI event handling](../control/midi-ingress.md) · [Render recovery](../audio/render-loop.md)
