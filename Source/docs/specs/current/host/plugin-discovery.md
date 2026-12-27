# Plug-in discovery and quarantine

[Current internal contracts](../README.md) · Observed on `ba11528`

How discovered plug-ins are identified, cached and marked unavailable after scan or load failures.

## Owners and callers

The engine owns the list of available plug-ins and the description cache. `OutOfProcessPluginScanner` runs discovery in a child process. `PluginQuarantine` stores the marker used to recover from an interrupted plug-in load.

## Observed contract

- The scanner gets a request identifying format and plug-in, then reads the worker's description result. The parent can stop the child on cancellation or timeout and distinguish those outcomes from launch failures, crashes and successful descriptions. [Scanner interface](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/OutOfProcessPluginScanner.h#L20) · [Worker process loop](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/OutOfProcessPluginScanner.cpp#L184)
- Scan failures, disabled entries and load-time quarantine influence different decisions. A marker is written when a guarded load begins and removed on normal completion. On startup, the engine can consume leftover markers and mark entries quarantined. [Guarded load markers](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/PluginQuarantine.h#L92) · [Saved plug-in list and recovery](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.cpp#L1271)
- Discovery and description lookup feed instance construction and the smart Plugin Picker. On list load and after scans, `FanfareEngine::enrichAvailablePluginsMetadata()` enriches missing vendor and Instrument/FX classification without loading plug-in binaries: it checks `plugin_desc_cache.xml`, parses VST3 `Contents/Resources/moduleinfo.json` (tolerating Steinberg SDK trailing commas), reads Win32 `VS_VERSION_INFO` `CompanyName` directly from disk on Windows, walks past per-plug-in wrapper folders, and cross-pollinates non-generic vendor/type metadata across sibling formats. [Metadata enrichment](Source/FanfareEngine.cpp) · [Picker model](Source/PluginPickerModel.h)
- `known_plugins.json` stores additive, rollback-safe fields (`hasTypeMetadata`, `isInstrument`, `favorite`, `lastUsedMs`) alongside `name`, `path`, `manufacturer`, `enabled`, and quarantine state. Built-in picker favorites and recent timestamps live in `AppSettings` (`pickerFavoriteBuiltins`, `pickerRecentBuiltins`). `PluginPickerOverlay` groups multi-format duplicates by normalized base name (`CLAP > VST3 > AU > LV2 > VST2`) with clickable per-format pills, vector-star favorites, a recently-used chip strip, a pinned built-in bar, fuzzy/initials search, and full keyboard navigation. [PluginPickerOverlay](Source/PluginPickerOverlay.h)
- Discovery and description lookup feed instance construction. Plug-in selection, embedded editors and playing an already loaded instance involve separate code and lifetimes. [Description lookup](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.cpp#L3993)

## When changing this area

Use the existing format lookup, registry and quarantine path for new discovery work. Keep the identity representable in saved songs and strips. A scan that succeeds is evidence that discovery worked, with runtime tests still needed for playback and state restore.

## Verification

Verify a normal scan, empty or invalid descriptions, and a worker that times out. Test lookup after restart and the distinction between ordinary disabled entries and quarantine.

## Related contracts

[Plug-in instances](../host/plugin-instances.md) · [Application data](../platform/application-data.md) · [Song files](../song/documents.md)
