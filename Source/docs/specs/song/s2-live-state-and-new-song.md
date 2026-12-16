# S2. What carries over when you start a new song

**Status** Draft proposal · [Song spec index](README.md) · [Roadmap](../../architecture/roadmap.md) · [Live sound terms](../../architecture/terms.md) · [Current contract](../current/song/new-song.md)

## In a show or rehearsal

You have a chart open, a track paused halfway through, and a fader assignment that only belongs to the current song. You choose New Song. The proposal is to start with a blank arrangement and stopped playback while keeping the keyboards, audio equipment, and other settings from your selected Stage Setup. If you made changes intended for the old song, the app should recognize them before discarding them. The document rules below say which changes are intended for a song and which only last while you are using it.

## Current behavior and migration starting point

[New Song and rack reset](../current/song/new-song.md) documents the existing occupied-rack prompt and the separate reset path. [Click and clock](../current/media/click-and-clock.md) describes tempo and click state on file recall. First capture what reset and recall each keep, including chart, transport, mix and bindings. The draft below is one candidate for [D7](../../architecture/decisions.md#d7-what-should-stop-or-carry-over-when-a-song-changes).

## Proposed rules

- Playback position, play/pause, running click, solo, held notes, button edges, pending actions, learn capture and preload jobs MUST be runtime state. Loading a document starts with stopped song playback and click. A future deliberate auto-start feature requires its own saved policy.
- A new song MUST be created from the same declared defaults used to interpret absent fields on a new document. The operation clears previous song bindings, attachments, linked processing, snapshots, outgoing MIDI and transient state. Stage Setup hardware, the Stage mixer defaults and room processing still resolve for the new song. A discard prompt MUST follow actual authored changes, including click settings, mix, notes or attachments. A loudness change or other runtime action only counts as authored when handled according to S3.
- The application MUST distinguish an edit to authored state from a temporary live action. Every state-changing operation needs a defined capture policy, including mixer levels and PDF page turns. Session recovery data may remember a position or selection using the declared fields for that session. Explicit Save projects the documented authored or captured state into the song file.
- Song-scoped actions deferred onto another thread MUST capture the intended song instance. The destination verifies that instance before applying the action. The same principle applies to a Learn operation targeted at a particular song, Stage Setup or device assignment.

## Proposed acceptance examples

| Given | Action | Expected result |
| --- | --- | --- |
| A deferred action or Learn capture is pending for song A. | Commit B before the deferred work runs. | The action cannot affect B or save a binding in B. |
| A is playing, with a loaded chart, a non-default click and a song mapping exception. | Create New Song. | The confirmation recognizes authored state. After commit the new song has blank attachments and song mappings, stopped transport and the Stage Setup's inherited defaults. |

## Related specs

[S1 Switching songs during a show](s1-song-transition.md) · [S3 What Save Song keeps](s3-song-save-and-schema.md) · [C4 Keeping controls responsive and existing assignments working](../control/c4-execution-boundary-and-compatibility.md) · [P3 Charts and backing-track controls](p3-chart-and-backing-targets.md)
