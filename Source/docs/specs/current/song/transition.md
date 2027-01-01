# Song preparation, application and result

[Current internal contracts](../README.md) · Updated in Batch A1a off `f5f688d4b`

How a song request gets from a file to the playing rack, and who publishes what happened.

## Owners and callers

`MainComponent::loadRigAsync` owns the desktop request and presentation. `RigTransitioner` owns the worker, `RigBuilder` the preparation, and `FanfareEngine::applyRig` / `clearAllRacks` change the live rack during a quiet window.

## Observed contract

- The worker promotes or clears staged work, loads and migrates the document, then asks the builder to prepare plug-ins. A missing plug-in can leave the song playable with a warning. Clean Slate first clears the previous unpinned instrument and effect rack via `clearAllRacks(false)` (preserving pinned strips). If the engine refuses that clear, the load stops before building the replacement. [Worker](../../../../RigTransitioner.h) · [Builder](../../../../RigBuilder.h)
- `FanfareEngine::applyRig` and `clearAllRacks` return `bool` (`false` when the document is invalid or `ScopedAudioQuietWindow` is denied) and increment `committedRackId` only on a committed mutation. `RigTransitioner` runs each mutation on the message thread through `PendingMutation` CAS synchronization (`waiting -> running` vs `waiting -> cancelled/timedOut`). Cancellation or timeout while `waiting` prevents entry; once `running`, the worker waits for the actual result before clearing staging or posting `RigTransitioner::Result` (`outcome`, `message`, `previousRack`, `failedPlugins`, `requestId`, `committedRackId`). [Transition](../../../../RigTransitioner.h) · [Engine](../../../../FanfareEngine.cpp)
- Cancelling during the 50 ms UI deferral before `transitionToFile` starts sets `cancelledBeforeStart`, hides the overlay, calls `SetlistManager::finishRigLoad()`, and leaves the current song intact.
- A committed recall (`Outcome::applied`) updates `currentRigFile`, increments `songSessionGeneration`, notifies open CC mapping windows, writes `lastSongPath`, records recent songs, updates the label/rack/snapshots, fires Song On Load MIDI once, and updates setlist playing state and cursor. An ordinary refused or cancelled recall (`PreviousRack::retained`) leaves all of those untouched. [Desktop completion](../../../../MainComponent_RigOps.cpp)
- When Clean Slate clears the rack and the later recall fails or is cancelled (`PreviousRack::cleared`), or when a mutation throws (`PreviousRack::unknown`), the desktop clears `currentRigFile` and `SetlistManager::playingFile`, increments `songSessionGeneration` (so stale async overwrite dialogs cannot write the empty/unknown rack over the prior song), notifies CC mapping windows, sets the title to `No song loaded` (`TR_ID("label:no_song_loaded", ...)`), and keeps the cursor and `lastSongPath` as recovery references with an explicit recovery message. [Desktop recovery](../../../../MainComponent_RigOps.cpp)

## When changing this area

Use the existing foreground transition for desktop song requests. Keep parsed state, prepared instances, applied state and published state distinct. For any change to cancel, timeout or clear behavior, account for both ordinary and Clean Slate loads, persistent strips, and `songSessionGeneration` invalidation.

## Verification

`selftest --song-recall` (also executed in `selftest_unit`) exercises denied apply, denied Clean Slate clear, cancel before queued apply, cancel after Clean Slate clear, retry committing with incremented `committedRackId`, cancel after `applyRig` has already started, and missing-plugin reporting. Verify the desktop `MainComponent_RigOps.cpp` build and interactive cancellation/retry on hardware before promoting a release tag. [Regression test](../../../../../tools/selftest.cpp)

## Related contracts

[Setlists and preload](../song/setlist-and-preload.md) · [New Song](new-song.md) · [Plug-in instances](../host/plugin-instances.md) · [Render guard](../audio/render-loop.md) · [Desktop lifecycle](../host/application-lifecycle.md)
