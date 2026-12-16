# S5. Sharing sound settings across songs

**Status** Draft proposal · [Song spec index](README.md) · [Roadmap](../../architecture/roadmap.md) · [Live sound terms](../../architecture/terms.md) · [Current contract](../current/audio/strip-processing.md)

## In a show or rehearsal

Suppose several songs can stay linked to a shared vocal preset. You update its tone for a particular microphone and change one setting just for a particular song. Saving that song should keep both its link to the shared preset and the change that belongs to the song. If the preset file is missing, the app should tell you and use the available fallback. A song should come up with the same settings whether you open it directly or Fanfare gets it ready ahead of time.

## Current behavior and migration starting point

[Strip processing](../current/audio/strip-processing.md) documents effects shared by instrument layers within one strip. Cross-song linked presets and Stage-owned room effects are proposed here. [Preload](../current/song/setlist-and-preload.md) documents current path-based reuse. Test stale prepared work separately before introducing new persistent links.

## Proposed rules

- Resolver inputs MUST distinguish the song's reference, its authored override and fallback values, and the currently available external preset. Build and apply share the same resolved dependency state for a commit. Missing dependencies use the documented fallback or mark the song degraded. Keep unresolved references usable for later relink.
- Updating a shared preset is an explicit write at that preset. A song save MUST preserve the reference and local exceptions. Resolving room FX MUST retain original song master FX, so saving under a particular Stage Setup does not transfer the room chain into every song.
- Preload reuse MUST consider the file revision and any dependencies actually included in the warm plan. Dependencies intentionally resolved at commit are reported separately. The validity key need not incorporate devices or assets that have no effect on the staged artifact. Normal cold and warm loads MUST result in equivalent resolved state.

**Open decisions** [D5 linked DSP precedence](../../architecture/decisions.md#d5-can-a-song-section-change-a-shared-sound-setting)

## Proposed acceptance examples

| Given | Action | Expected result |
| --- | --- | --- |
| A is using Stage room FX and linked strip processing with a local override. | Save, switch Stage Setup, remove the preset, and reopen A. | The underlying song master chains and link survive. The documented fallback applies and the missing path is diagnosable. |

## Related specs

[S1 Switching songs during a show](s1-song-transition.md) · [S3 What Save Song keeps](s3-song-save-and-schema.md) · [S4 Switching between sections of a song](s4-snapshot-recall.md) · [P2 Where Next takes you](p2-navigation-and-readiness.md)
