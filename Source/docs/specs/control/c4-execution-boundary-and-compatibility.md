# C4. Keeping controls responsive and existing assignments working

**Status** Draft proposal · [Control spec index](README.md) · [Roadmap](../../architecture/roadmap.md) · [Live sound terms](../../architecture/terms.md) · [Current contract](../current/control/midi-ingress.md)

## In a show or rehearsal

While Fanfare opens a window or prepares a file, an ordinary fader move should still feel responsive. Old controller assignments should keep working during migration. A Learn action queued for the song you were editing must never land in a different song just because you switched before it finished. The rules below define which work is safe to do while audio is running and how old assignments are carried forward.

## Current behavior and migration starting point

[MIDI ingress](../current/control/midi-ingress.md) shows queued callbacks and [strip assignments](../current/control/strip-midi-assignments.md) shows direct fader updates and the parameter-map try-lock. Add a stale-target or timing check to the affected path first. A replacement adapter must keep the original route working until it is deliberately migrated.

## Proposed rules

- Keep continuous controls on an appropriate low-latency path. Resolve expensive policy, string references and file data off the audio thread. Publish bounded lookup data or stable handles for time-sensitive dispatch. Run window operations, file actions and other slow commands through an appropriate message or worker path, with context validation at execution time.
- Begin with adapters around Stage bindings and legacy song CCs. Preserve a legacy strip CC's input mask, channel filter and any passthrough until repair is explicit. A number match alone is insufficient to prove a legacy mapping and a source-qualified Stage default equivalent. Renaming a role, changing channel conditioning or connecting a replacement device MUST invalidate affected lookup state.
- Keep native-instrument and opaque plug-in Learn working as local mappings. The host can report what reaches the instrument and any host-owned map it can inspect. Integration with the host resolver is incremental and uses an adapter where a parameter or command has stable identity. Opaque plug-in state remains the processor's responsibility.
- Stage Setup, song and app-wide edits MUST have an explicit save boundary. Use a consistent meaning for inherit, disable and remove shared. A shared edit must warn of affected scope through its own command semantics. A song edit must stay with that song and follow the song's Save lifecycle.

## Proposed acceptance examples

| Given | Action | Expected result |
| --- | --- | --- |
| Legacy strip Learn is armed and the source, channel and passthrough policy are known. | Replace the MIDI device or commit a different song before the queued callback runs. | The old callback cannot save a binding against the newly active target. The legacy route still works in its original valid context. |
| A real controller continuously adjusts a mixer level while the editor is busy. | Move the fader through its range under a representative live load. | The control remains responsive. Verify the existing callback timing and underrun budget against the same rack and buffer settings. |

## Related specs

[C3 Which assignment wins when you use a control](c3-resolve-before-dispatch.md) · [S2 What carries over when you start a new song](../song/s2-live-state-and-new-song.md) · [S3 What Save Song keeps](../song/s3-song-save-and-schema.md)
