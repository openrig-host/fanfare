# Plug-in instances, staging and editors

[Current internal contracts](../README.md) · Observed on `ba11528`

How prepared plug-ins enter the rack and who owns a plug-in before and after replacement.

## Owners and callers

`RigBuilder` gathers plug-ins for a song; `FanfareEngine` owns the staging caches, live instances and replacement paths. `RackSlot` owns its chain sockets. `MainComponent` owns external editors.

## Observed contract

- Staging keys describe destination sockets, including strip, aux and master positions. Each staged or preloaded socket carries a `FanfareEngine::StagedPluginEntry` (`instance`, `normalizedPath`, `stateBase64`, `sampleRate`, `maxBlockSize`, `stateRestoreOk`). `popStagedPlugin()` validates all four metadata dimensions at consumption and discards mismatched entries outside `stagingLock`. The builder can reuse an instance when the path at that destination matches, and `lastAppliedPluginStates` only caches states whose `setStateInformation` succeeded (`stateRestoreOk == true`) so a faulted restore retries on the next load. [Build entries](../../../../RigBuilder.h) · [Staged and reused state](../../../../FanfareEngine.cpp)
- Thread rules depend on format, platform and plug-in. Some builds use the message thread and some a worker with a timeout. A timed-out detached in-process worker can still be inside a vendor call. This lifetime differs from a scan worker that can be killed. [Thread policy](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/PluginBuildGate.h#L108) · [Worker timeout](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/RigBuilder.h#L489)
- When applying a rig or strip preset, the engine keeps displaced instances for later destruction after audio can resume. The editor callback closes a view before its plug-in is destroyed. Reused plug-ins whose state changed are queued during `ScopedAudioQuietWindow` (`pendingReusedStateRestores`) and restored via `flushPendingReusedStateRestores()` on the message thread **after** the quiet window and engine lock exit so live audio callbacks have resumed (preventing AB-BA deadlocks in heavy samplers such as Kontakt 8 that wait on an audio/DFD drain during `setStateInformation`). [Apply guard, deferred release and post-quiet state restore](../../../../FanfareEngine.cpp) (`applyRig`, `loadPluginFromVarSmart`, `flushPendingReusedStateRestores`) · [Editor hookup](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MainComponent.cpp#L124)

## When changing this area

Route new load paths through existing destination, vendor policy and editor-lifetime handling. Distinguish a discovered description, a prepared instance and a live instance. Keep synchronous fallback and reuse behavior visible in the result so a timeout is distinguishable from a completed replacement.

## Verification

Cover same plug-in with identical versus different state, a failed or missing plug-in, replacement with an editor open and cancellation during staging. Use representative vendor plug-ins when changing thread policy.

## Related contracts

[Discovery and quarantine](../host/plugin-discovery.md) · [Song transition](../song/transition.md) · [Real-time render loop](../audio/render-loop.md)
