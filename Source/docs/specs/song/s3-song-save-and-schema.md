# S3. What Save Song keeps

**Status** Draft proposal · [Song spec index](README.md) · [Roadmap](../../architecture/roadmap.md) · [Live sound terms](../../architecture/terms.md) · [Current contract](../current/song/documents.md)

## In a show or rehearsal

The audience needs less organ, but the performer wants more organ in their headphones. You set those levels independently, save the song, and reopen it. Each mix should return to its own saved level. If you open an older file that saved just one level, Fanfare uses the older meaning for that value. A chart, recording, or preset that is missing should still be identifiable so you can find it again. Whether Save Song should also update the selected snapshot is a separate open choice.

## Current behavior and migration starting point

[Song documents](../current/song/documents.md) records the one-base channel field, separate snapshot fields and differing write paths. Start with a full-song save and reopen fixture and keep the existing snapshot capture behavior until D4 is decided. Verify strip interchange separately before sharing field handling.

## Proposed rules

The compatibility boundary is the document codec. A field's default, legacy import, resolved meaning and export belong to that boundary even while the old engine paths coexist. Begin with mix fields and processing references. Adopt one shared implementation per field group for full-song, snapshot and strip paths when those paths carry the same field.

- Full Song Save MUST round-trip separate FOH base level, IEM base level and IEM trim. A legacy scalar `level` supplies the historical base value for both mixes when independent saved values are absent. The loader MUST preserve separate values wherever the file actually represents them. Avoid reading a snapshot just to infer base mix fields unless the migration explicitly establishes that intent.
- The codec MUST distinguish absent or inherited, explicit override, and disabled or cleared when those meanings differ. It also distinguishes an unresolved dependency from an intentional disable. Saving after resolution MUST preserve the ownership and inheritance intent. Examples include inherited Stage Controls, an empty room FX chain and a missing linked preset.
- Save MUST write authored song data through an atomic replacement with backup behavior. Preserve opaque plug-in state, missing dependency references and unrecognized supported-version data that the operation did not replace. Old readers and writers must have an explicit compatibility strategy before new fields change the outcome for a shared file.
- Media paths and preset paths MUST pass through a common reference policy even if their underlying storage differs. Preserve the old location for diagnostics and relink. When a portable relative reference can be resolved unambiguously, allow it. Ask for a relink on ambiguity. Saving alone must not substitute a different track, PDF or song with the same basename.

**Open decisions** [D4 save and snapshot capture](../../architecture/decisions.md#d4-what-should-save-song-keep)

## Proposed acceptance examples

| Given | Action | Expected result |
| --- | --- | --- |
| A saved strip has FOH 0.75, IEM base 0.35 and IEM trim 0.80. | Save, reopen and export and import the strip. Repeat with a legacy file containing only a scalar level. | Reopen and strip import preserve the three authored values. The legacy level supplies both base faders. |

## Related specs

[S4 Switching between sections of a song](s4-snapshot-recall.md) · [S5 Sharing sound settings across songs](s5-shared-processing-and-prepared-dependencies.md) · [C5 Audience and headphone mix controls](../control/c5-mixer-semantics.md) · [P3 Charts and backing-track controls](p3-chart-and-backing-targets.md)
