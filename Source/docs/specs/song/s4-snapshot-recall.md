# S4. Switching between sections of a song

**Status** Draft proposal · [Song spec index](README.md) · [Roadmap](../../architecture/roadmap.md) · [Live sound terms](../../architecture/terms.md) · [Current contract](../current/song/snapshots.md)

## In a show or rehearsal

You're holding a keyboard chord as you switch from the Verse snapshot to Chorus. A snapshot recalls settings within the song that is already open, such as which sounds are enabled, what part of the keyboard plays them, and how loud they are. The new settings should take effect promptly and the held notes should release when you let go. The decisions below cover whether a soundcheck adjustment or shared sound setting should carry through the switch.

## Current behavior and migration starting point

[Snapshots](../current/song/snapshots.md) describes index-based recall, saved selection and the existing MIDI and held-note behavior. Preserve those behaviors while verifying which fields restore. Introduce stable identity only with a caller that needs it. Linked DSP behavior in the second example applies only if the linked-preset feature is adopted and D5 is decided.

## Proposed rules

1. A snapshot MUST target the already loaded song and apply an explicit subset of its values to a compatible live graph. It MUST have an identity within that song independent of its current position if bindings can follow it across a move. The selection highlight MUST distinguish restored song settings from a snapshot actually applied.
2. Preserve fast mixer and playing-state changes, soft bypass, held-note capture, sustain and release rescue. A snapshot may alter documented mix, ranges, layers or routing without instantiating an unrelated graph. Outgoing Snapshot MIDI runs only after the relevant recall, once per successful recall.
3. The snapshot MUST have a declared list of recallable properties. A host-wide binding replacement, active hardware role, external clock preference, or media playhead is outside the proposed subset. Read legacy snapshot MIDI fields through compatibility behavior while a project still relies on them. A future mode that deliberately remaps controls with a snapshot would need explicit ownership and precedence.
4. If linked processing is adopted, a field both linked to a preset and included in snapshot data needs one defined precedence. The starting proposal is that the linked setting stays in effect during snapshot recall. Test that result while applying the snapshot's other declared settings.

**Open decisions** [D1 live mix lifetime](../../architecture/decisions.md#d1-what-should-a-physical-fader-follow) · [D4 snapshot capture](../../architecture/decisions.md#d4-what-should-save-song-keep) · [D5 linked DSP precedence](../../architecture/decisions.md#d5-can-a-song-section-change-a-shared-sound-setting)

## Proposed acceptance examples

| Given | Action | Expected result |
| --- | --- | --- |
| A song is playing with IEM base 0.35 and a held note. A snapshot saves IEM base 0.50, trim 0.80 and a narrower range. | Recall the snapshot and release the old note. | IEM base and trim match the snapshot. The old note releases and the recall keeps the same song instance. |
| A strip has linked DSP and an older snapshot stores different DSP values for it. | Recall the older snapshot. | During initial migration the resolved linked DSP remains in effect. The snapshot applies its other declared settings. |

## Related specs

[S1 Switching songs during a show](s1-song-transition.md) · [S3 What Save Song keeps](s3-song-save-and-schema.md) · [S5 Sharing sound settings across songs](s5-shared-processing-and-prepared-dependencies.md) · [C3 Which assignment wins when you use a control](../control/c3-resolve-before-dispatch.md) · [C5 Audience and headphone mix controls](../control/c5-mixer-semantics.md)
