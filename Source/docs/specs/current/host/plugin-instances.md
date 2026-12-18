# Plug-in instances, staging and editors

[Current internal contracts](../README.md) · Includes migration step 1B

How prepared plug-ins enter the rack and who owns a plug-in before and after replacement.

## Owners and callers

`RigBuilder` gathers plug-ins for a song; `FanfareEngine` owns the staging caches, live instances and replacement paths. `RackSlot` owns its chain sockets. `MainComponent` owns external editors.

## Observed contract

- Staging keys describe destination sockets, including strip, aux and master positions. The builder can reuse an instance when the path at that destination matches, to avoid building a second vendor instance. The engine separately tracks applied state so unchanged state can be skipped. [Build entries](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/RigBuilder.h#L92) · [Build and reuse](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/RigBuilder.h#L382) · [Staged and reused state](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.cpp#L3109)
- Thread rules depend on format, platform and plug-in. Some builds use the message thread and some a worker with a timeout. A timed-out detached in-process worker can still be inside a vendor call. This lifetime differs from a scan worker that can be killed. [Thread policy](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/PluginBuildGate.h#L108) · [Worker timeout](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/RigBuilder.h#L489)
- Background preload resolves the description while attached to the engine. The instance build then uses that description, a copy of the audio settings and shared plug-in format resources. That lets setlist shutdown join its worker while a submitted vendor request is still pending. Warm instances discarded by the worker are released on the message thread, where JUCE plug-in teardown can run. The existing foreground timeout path has separate lifetime rules. [Prepared build](../../../../FanfareEngine.cpp#L4787) · [Attempt handoff](../../../../RigBuilder.h#L399) · [Retired preload instances](../../../../FanfareEngine.cpp#L4960)
- When applying the rig, the engine keeps displaced instances for later destruction after audio can resume. The editor callback closes a view before its plug-in is destroyed. A reused plug-in can still run its state-restore call while the rack is quiet. [Apply guard and deferred release](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.cpp#L1762) · [Reused plug-in state](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.cpp#L3157) · [Editor hookup](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MainComponent.cpp#L124)

## When changing this area

Route new load paths through existing destination, vendor policy and editor-lifetime handling. Distinguish a discovered description, a prepared instance and a live instance. Keep synchronous fallback and reuse behavior visible in the result so a timeout is distinguishable from a completed replacement.

## Verification

Cover same plug-in with identical versus different state, a failed or missing plug-in, replacement with an editor open and cancellation during staging. Run `selftest_preload_shutdown` to check an in-flight preload. Use representative vendor plug-ins when changing thread policy.

## Related contracts

[Discovery and quarantine](../host/plugin-discovery.md) · [Song transition](../song/transition.md) · [Real-time render loop](../audio/render-loop.md)
