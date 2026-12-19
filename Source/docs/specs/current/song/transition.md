# Song preparation, application and result

[Current internal contracts](../README.md) · Rechecked against upstream `1746c15` and the phase 1A changes

How a song request gets from a file to the playing rack, and who publishes what happened.

## Owners and callers

`MainComponent::loadRigAsync` owns the desktop request and presentation. `RigTransitioner` owns the worker, `RigBuilder` the preparation, and `FanfareEngine::applyRig` changes the live rack during a quiet window.

## Observed contract

- The worker promotes or clears staged work, loads and migrates the document, then asks the builder to prepare plug-ins. A missing plug-in can leave the song playable with a warning. Clean Slate releases discarded preload plug-ins on the message thread before clearing the previous instrument and effect rack. If the engine refuses that clear, the load stops before building the replacement. [Worker](../../../../RigTransitioner.h) · [Builder](../../../../RigBuilder.h)
- The engine reports whether it applied the song or cleared the rack. The worker asks the message thread to run the mutation. Cancellation or timeout can stop it while it is queued. Once the engine starts, the worker waits for the actual result before clearing staged work and reporting completion. [Transition](../../../../RigTransitioner.h) · [Engine](../../../../FanfareEngine.cpp)
- A committed recall updates the current file, remembered startup song, recent songs, rack display and setlist playing file. It sends Song On Load MIDI once and moves the cursor for a setlist-entry recall. An ordinary refused or cancelled recall keeps the playing song and cursor. A refused quiet window cannot publish the requested song. [Desktop completion](../../../../MainComponent_RigOps.cpp)
- When Clean Slate succeeds in clearing the rack and the later recall fails or is cancelled, the desktop clears the playing-song indication. It keeps the cursor and remembered startup song as recovery references and explains how to restore the rack. If an exception interrupts mutation, the desktop reports that it cannot confirm the rack state. [Desktop recovery](../../../../MainComponent_RigOps.cpp)

## When changing this area

Use the existing foreground transition for desktop song requests. Keep parsed state, prepared instances, applied state and published state distinct. For any change to cancel, timeout or clear behavior, account for both ordinary and Clean Slate loads.

## Verification

Run `selftest --song-recall`. It exercises the real transition worker with ordinary and Clean Slate fixtures. It checks a denied apply, a denied Clean Slate clear, cancellation before and after apply starts, cancellation after Clean Slate cleared the rack, a successful retry and a committed song with a missing plug-in.

Rehearse through both direct and setlist requests in the desktop app. Observe the audible rack, visible song, startup-reopen path, cursor and outgoing MIDI. Use copied data and a representative audio setup. The headless case observes the engine and the callback returned to the desktop. [Regression cases](../../../../../tools/selftest.cpp#L225)

## Related contracts

[Setlists and preload](../song/setlist-and-preload.md) · [Plug-in instances](../host/plugin-instances.md) · [Render guard](../audio/render-loop.md) · [Desktop lifecycle](../host/application-lifecycle.md)
