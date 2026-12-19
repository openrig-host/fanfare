# S1. Switching songs during a show

**Status** Draft proposal · [Song spec index](README.md) · [Roadmap](../../architecture/roadmap.md) · [Live sound terms](../../architecture/terms.md) · [Current contract](../current/song/transition.md)

## In a show or rehearsal

Song A is open and you press Next to load Song B. Until B is ready, the app should show A as the current song and keep A available for an ordinary recall. If the switch succeeds, the displayed song, the sound, and the controls should all move to B together. If the switch fails, report which song is actually available and keep your place in the set. Some plug-ins require the existing Clean Slate option to clear the old setup early. In that case, the app needs to tell you if A is no longer playable.

## Current behavior and migration starting point

[Song transition](../current/song/transition.md) records what phase 1A covers on its working branch. The engine's result drives publication, including failure before apply and recovery after an early Clean Slate clear. Setlist entry IDs already reach the desktop callback on the current trunk baseline. Broader song-instance and dependency rules below remain proposed.

## Proposed rules

A **song document** is the saved arrangement. A **prepared song** is a particular document revision with resolved references, routing, applicable overrides, dependencies and any staged plug-ins. A **song instance** is one committed activation in the live engine. Two recalls of the same file create distinct instances.

1. All full-song entry points MUST identify a song and the origin of the recall. Origins include an authored setlist occurrence, a direct Library or shortcut recall, startup reopen and New Song. The [setlist spec](p2-navigation-and-readiness.md) defines cursor effects for that origin.
2. Load MUST validate and resolve against a consistent Stage Setup and dependency revision. For a compatible update during preparation, rebuild affected inputs or revalidate before commit. An obsolete prepared plan MUST be discarded safely, including its staging resources. Keep the live graph available during ordinary validation and preparation.
3. The engine MUST return an explicit outcome. A committed outcome records the active song instance and any missing or degraded dependencies. Cancellation and failure report whether the previous song is still playable. A rejected quiet window MUST be recognized as a failed apply. An async callback completing is evidence that the callback finished.
4. Only a committed transition changes the current song identity, published rack and song control context, last-song recovery state and playing entry. Fire Song On Load MIDI once for that commit. Where a setlist entry is the origin, keep the playing file and occurrence update consistent. Publish enough state for the desktop, remote and MIDI routing to agree on which song is active.
5. Clean Slate is an existing early-teardown path for plug-ins requiring isolation. Before teardown the application MUST check that the request is still current. After teardown, a cancelled or failed result MUST describe the actual engine state and available recovery. The product can continue to support a marked Clean Slate path while normal recall preserves the prior graph before commit.

Reuse the engine's quiet window and staged plug-in path. Find the current apply, worker and desktop publication entry points in the [current contract](../current/song/transition.md).

| Commit result | Session effect | Observable result |
| --- | --- | --- |
| Committed | Promote the new song instance and any setlist occurrence in the same publication step. | Current song and effective bindings refer to the new instance. On Load MIDI runs once. |
| Committed with missing dependencies | Promote the new instance and publish the dependency diagnostics with it. | The musician can identify what loaded and what needs attention. |
| Cancelled or failed before mutation | Keep the previous live instance as the current song. | Previous song, cursor and bindings stay aligned. Show the request outcome and reason. |
| Failed after unavoidable destructive preparation | Invalidate the previous live instance if its graph is unavailable. Keep the last committed document and show cursor as recovery references. | The engine and surfaces show the actual availability and a recovery path. Neither song receives spurious On Load MIDI. |

## Proposed acceptance examples

| Given | Action | Expected result |
| --- | --- | --- |
| Song A is live at setlist entry A and the engine denies the quiet window for B. | Request B by Next, then by direct recall. | The attempt fails. A's engine, current file, cursor, click and bindings remain associated with A. B sends no On Load MIDI. |
| B refers to an unavailable plug-in and can otherwise load. | Recall B. | Result is committed with a missing dependency. Rack, context, status and cursor consistently refer to B. |

## Related specs

[S2 What carries over when you start a new song](s2-live-state-and-new-song.md) · [S5 Sharing sound settings across songs](s5-shared-processing-and-prepared-dependencies.md) · [P2 Where Next takes you](p2-navigation-and-readiness.md)
