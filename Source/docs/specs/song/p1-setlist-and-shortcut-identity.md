# P1. Songs in a setlist and songs on shortcuts

**Status** Draft proposal · [Song spec index](README.md) · [Roadmap](../../architecture/roadmap.md) · [Live sound terms](../../architecture/terms.md) · [Current contract](../current/song/setlist-and-preload.md)

## In a show or rehearsal

You plan to play the same tune at the start and again as a reprise. Both rows can point to the same saved song, and each row keeps its own place when you edit the show order. A numbered pad can also be a shortcut directly to a song. The spec explains which actions choose a row in the show and which simply open a song.

## Current behavior and migration starting point

[Setlist navigation and shortcuts](../current/song/setlist-and-preload.md) documents paths, row indices, fixed queue tiles and the tablet action that appends a song. Characterize those entry points with a repeated file and preserve append semantics while agreeing which operations should address a row or a song.

## Proposed rules

- A **setlist** has an ordered collection of song occurrences. Each **occurrence** has its own identity within that setlist. Two occurrences can reference the same song and remain distinct when reordered. Explicit operations that address an occurrence MUST carry its identity through async work. Persist occurrence IDs when required for durable references. Legacy lists of paths restore using deterministic file/order compatibility until IDs are available.
- A **song reference** identifies a document. Its path locates the document, and a stable ID can support moves when the application has established identity. Both absolute and legacy relative paths remain readable. A duplicate basename is an ambiguity to resolve explicitly. A copied song or Save As needs a defined identity policy so the app can distinguish a new chart arrangement from relocation of the original.
- A **shortcut** recalls its assigned song directly. Numbered MIDI pads may address a shortcut position. The legacy `.orset` format remains readable as a shortcut map and can be imported into an ordered setlist when the user chooses that operation. The `.orsetlist` show file stores show order. Session recovery carries the current setlist context and cursor separately.
- A desktop or remote control that selects a setlist occurrence MUST use the same occurrence operation as the other surfaces. A control that acts as a numbered shortcut uses the direct recall operation. For surfaces that share the current shortcut bank, decide whether they select an occurrence or recall a song before giving them different cursor effects. If a one-off queue is added, define how it affects Next, Skip, preload and resume. The remote append operation keeps its setlist meaning. [D2](../../architecture/decisions.md#d2-what-comes-next-after-a-song-request)

**Open decisions** [D2 setlist and shortcuts](../../architecture/decisions.md#d2-what-comes-next-after-a-song-request)

## Proposed acceptance examples

| Given | Action | Expected result |
| --- | --- | --- |
| A legacy setlist has two occurrences of the same song file. | Load it, move the second occurrence and save the show. | The two occurrences remain distinct. Moving or reloading one never replaces the other. The show file retains order and the shortcut bank retains its assignments. |

## Related specs

[P2 Where Next takes you](p2-navigation-and-readiness.md) · [S3 What Save Song keeps](s3-song-save-and-schema.md) · [C2 What a button or fader controls](../control/c2-actions-bindings-and-targets.md)
