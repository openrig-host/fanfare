# Song preparation, application and result

[Current internal contracts](../README.md) · Observed on `ba11528`

How a song request gets from a file to the playing rack, and who publishes what happened.

## Owners and callers

`MainComponent::loadRigAsync` owns the desktop request and presentation. `RigTransitioner` owns the worker, `RigBuilder` the preparation, and `FanfareEngine::applyRig` changes the live rack during a quiet window.

## Observed contract

- The worker loads and migrates the document, promotes or clears staged work as available, then asks the builder to prepare plug-ins. Build can report missing plug-ins and continue. Clean Slate can clear the live rack before preparing the replacement. [Transition worker](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/RigTransitioner.h#L102) · [Build and partial failure](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/RigTransitioner.h#L166)
- The worker posts the apply call to the message thread. `applyRig` can return early when its quiet window is denied. The existing callback signals that it finished, and the worker uses this as its apply result. A timeout flag checked before apply cannot undo a call that already entered the engine. [Apply handoff](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/RigTransitioner.h#L197) · [Apply guard](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.cpp#L1762)
- After a reported success the desktop sets the current file, records a recent song, refreshes the rack, sends Song On Load MIDI and updates setlist state. The `loadRigFromFile` entry point separately writes `lastSongPath` before starting the transition and changes the song label without waiting for completion. On this baseline, the label, startup-reopen path, current file, setlist cursor and playing rack can disagree. [Success publication](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MainComponent_RigOps.cpp#L454) · [Setlist publication](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MainComponent_RigOps.cpp#L491) · [Entry-point side effects](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MainComponent_RigOps.cpp#L636)

## When changing this area

Use the existing foreground transition for desktop song requests. Keep parsed state, prepared instances, applied state and published state distinct. For any change to cancel, timeout or clear behavior, account for both ordinary and Clean Slate loads.

## Verification

Exercise a normal load, parse failure, missing plug-in and denial of the quiet window. For handoff changes, hold the queued apply or the build at a known point. Check the rack, visible song, startup-reopen path, outgoing MIDI and setlist result through both direct and setlist requests.

## Related contracts

[Setlists and preload](../song/setlist-and-preload.md) · [Plug-in instances](../host/plugin-instances.md) · [Render guard](../audio/render-loop.md) · [Desktop lifecycle](../host/application-lifecycle.md)
