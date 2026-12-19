# Plug-in discovery and quarantine

[Current internal contracts](../README.md) · Includes migration step 1B

How discovered plug-ins are identified, cached and marked unavailable after scan or load failures.

## Owners and callers

The engine owns the list of available plug-ins and the description cache. `OutOfProcessPluginScanner` runs discovery in a child process. `PluginQuarantine` stores the marker used to recover from an interrupted plug-in load.

## Observed contract

- The scanner gets a request identifying format and plug-in, then reads the worker's description result. The parent can stop the child on cancellation or timeout and distinguish those outcomes from launch failures, crashes and successful descriptions. [Scanner interface](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/OutOfProcessPluginScanner.h#L20) · [Worker process loop](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/OutOfProcessPluginScanner.cpp#L184)
- Preload cancellation also cancels its child discovery scan. If the child cannot launch, preload reports failure and leaves the in-process discovery fallback to foreground load. A cached description is still eligible for preload. [Description fallback](../../../../FanfareEngine.cpp#L4020) · [Child cancellation](../../../../OutOfProcessPluginScanner.cpp#L158)
- Scan failures, disabled entries and load-time quarantine influence different decisions. A marker is written when a guarded load begins and removed on normal completion. On startup, the engine can consume leftover markers and mark entries quarantined. [Guarded load markers](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/PluginQuarantine.h#L92) · [Saved plug-in list and recovery](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.cpp#L1271)
- Discovery and description lookup feed instance construction. Plug-in selection, embedded editors and playing an already loaded instance involve separate code and lifetimes. [Description lookup](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.cpp#L3993)

## When changing this area

Use the existing format lookup, registry and quarantine path for new discovery work. Keep the identity representable in saved songs and strips. A scan that succeeds is evidence that discovery worked, with runtime tests still needed for playback and state restore.

## Verification

Verify a normal scan, empty or invalid descriptions, and a worker that times out. Test lookup after restart and the distinction between ordinary disabled entries and quarantine.

## Related contracts

[Plug-in instances](../host/plugin-instances.md) · [Application data](../platform/application-data.md) · [Song files](../song/documents.md)
