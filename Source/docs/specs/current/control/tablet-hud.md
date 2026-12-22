# Tablet HUD commands, status and embedded client

[Current internal contracts](../README.md) · Observed on `ba11528`

How browser requests reach the playing app and how the HUD learns what happened.

## Owners and callers

`OpenRig::WebServer` handles local HTTP and WebSocket traffic. `IWebHost` connects selected app actions back to the desktop. The server also accesses `FanfareEngine` directly for some mixer and player operations.

## Observed contract

- Song and snapshot actions can go through `IWebHost`. Some mixer and transport actions use engine setters directly. Several commands queue work on the message thread, so acceptance of the request and the eventual change are separate outcomes. [Host interface](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/Web/OpenRigWebServer.h#L49) · [Song and setlist commands](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/Web/OpenRigWebServer.cpp#L1208) · [Mixer commands](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/Web/OpenRigWebServer.cpp#L1330)
- Status and mixer projections sample app and engine values. The legacy web IEM field represents trim. Notepad JSON describes chart tabs; chart bytes are served by a separate request. A plug-in editor mirror has a separate target and lifetime. [Status JSON](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/Web/OpenRigWebServer.cpp#L1979) · [Chart route](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/Web/OpenRigWebServer.cpp#L1866) · [Editor mirror](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/Web/OpenRigWebServer.h#L99)
- The status field `activePreset` comes from the active setlist file and falls back to `DEFAULT SONG`. A direct load can leave the setlist cursor on another file. The status field can then name a different song from the playing rack. The MP3 transport also uses the legacy engine player accessor independently of Notepad's selected backing strip. [Status source](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/Web/OpenRigWebServer.cpp#L1979) · [Direct load and cursor](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MainComponent_RigOps.cpp#L492) · [Remote player target](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/Web/OpenRigWebServer.cpp#L1198)
- The executable serves compiled-in JavaScript, HTML and CSS. Updating only the source web UI leaves the shipped assets unchanged until regeneration. [Embedded serving](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/Web/OpenRigWebServer.cpp#L2365) · [Generator inputs](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/Web/generate_assets.ps1#L31)

## Tablet HUD localization (added on `exp/i18n-bake`)

- `GET /api/i18n` returns `{ "lang": "<current_code>", "strings": { "<hud_key>": "<localized_text>", ... } }`. The `strings` object covers every key in the `kHudStrings` table in `Source/Web/OpenRigWebServer.cpp` (145 `hud:*` keys; master list `tools/hud_i18n_keys.json`). Values are resolved on the message thread through `Fanfare::I18n::trIdExact`, which reads the `byId` map of the active catalog and falls back to the embedded English string - it never consults the desktop `byEn` map, so web strings cannot pick up unrelated desktop translations of the same English word. Like the other `/api/*` GET routes it requires the session token (header, `?token=` query or `fanfare_session` cookie) and an allowed origin.
- `GET /api/status` (and the WebSocket `status` / `setlist_changed` payloads built from the same `buildStatusJson()`) now include a `"lang"` field with the current I18n language code, so connected tablets can detect live language changes on the host.
- The embedded client (`Source/Web/static/index.html` + `app.js`) wires static strings through `data-i18n` / `data-i18n-title` / `data-i18n-placeholder` attributes and dynamic strings through a small `t(key, fallback)` / `tf(key, fallback, params)` helper (`{placeholder}` substitution). It fetches `/api/i18n` once at load and re-fetches automatically whenever a status payload reports a `lang` different from the last fetched one, then re-applies the DOM attributes and re-renders dynamic views (status, notepad, mixer, DJ player).
- Translations live in the existing bundled catalogs: each `i18n/<lang>.json` carries the 145 `hud:*` keys in its `byId` object (English is the source language and has no catalog; its strings are the C++ fallbacks). Fragments are authored in `tools/hud_translations/<lang>.json` and merged with `python tools/merge_hud_translations.py` (validates key parity, placeholders, empty values, em dashes, mojibake). After changing catalogs or web assets, re-bake both generated headers: `python tools/generate_bundled_assets.py` (catalogs into `Source/BundledAssetsData.h`) and `powershell -File Source/Web/generate_assets.ps1` (web UI into `Source/Web/EmbeddedWebAssets.h`).

## When changing this area

Keep request parsing, execution and status projection consistent. Extend the existing dispatch table and application action where one exists. Retain existing wire field meanings or introduce a compatible replacement explicitly.

## Verification

Use `dispatchApiPost` for validation and dispatch coverage, then observe the engine after the queued action. Test the shipped, embedded client and refresh/reconnect while a song or chart changes when those views are affected.

## Related contracts

[Mixer and outputs](../audio/mix-and-outputs.md) · [Setlist and preload](../song/setlist-and-preload.md) · [Charts](../media/charts-and-practice.md) · [Generated assets](../platform/generated-assets.md)
