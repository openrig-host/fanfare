# Tablet HUD commands, status and embedded client

[Current internal contracts](../README.md) · Includes the Phase 3–4 mixer changes

How browser requests reach the playing app and how the HUD learns what happened.

## Owners and callers

`OpenRig::WebServer` handles local HTTP and WebSocket traffic. `IWebHost` connects selected app actions back to the desktop. The server also accesses `FanfareEngine` directly for some mixer and player operations.

## Observed contract

- Song and snapshot actions can go through `IWebHost`. Some mixer and transport actions use engine setters directly. Several commands queue work on the message thread, so acceptance of the request and the eventual change are separate outcomes. [Host interface](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/Web/OpenRigWebServer.h#L49) · [Song and setlist commands](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/Web/OpenRigWebServer.cpp#L1208) · [Mixer commands](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/Web/OpenRigWebServer.cpp#L1330)
- WebSocket `set_slot_fader` takes a zero-based rack slot and a numeric level on a 0–1 scale. Channel `foh` changes the audience base and `iemBase` changes the headphone base. The shared strip setters leave the other base and trim alone. Status and mixer slot data publish the bases as `fohLevel` and `iemBaseLevel`. Existing clients and the embedded Tablet HUD still use channel `iem` to change trim by multiplying the normalized value by two. The legacy `iemLevel` readout remains normalized trim and `iemOffset` remains the raw multiplier. [Command](../../../../Web/OpenRigWebServer.cpp#L1330) · [Shared slot readout](../../../../Web/OpenRigWebServer.cpp#L2185)
- Status and mixer projections sample app and engine values. The legacy web IEM field represents trim. Notepad JSON describes chart tabs; chart bytes are served by a separate request. A plug-in editor mirror has a separate target and lifetime. [Status JSON](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/Web/OpenRigWebServer.cpp#L1979) · [Chart route](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/Web/OpenRigWebServer.cpp#L1866) · [Editor mirror](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/Web/OpenRigWebServer.h#L99)
- The status field `activePreset` comes from the active setlist file and falls back to `DEFAULT SONG`. A direct load can leave the setlist cursor on another file. The status field can then name a different song from the playing rack. The MP3 transport also uses the legacy engine player accessor independently of Notepad's selected backing strip. [Status source](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/Web/OpenRigWebServer.cpp#L1979) · [Direct load and cursor](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MainComponent_RigOps.cpp#L492) · [Remote player target](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/Web/OpenRigWebServer.cpp#L1198)
- The executable serves compiled-in JavaScript, HTML and CSS. Updating only the source web UI leaves the shipped assets unchanged until regeneration. [Embedded serving](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/Web/OpenRigWebServer.cpp#L2365) · [Generator inputs](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/Web/generate_assets.ps1#L31)

## When changing this area

Keep request parsing, execution and status projection consistent. Extend the existing dispatch table and application action where one exists. Retain existing wire field meanings or introduce a compatible replacement explicitly.

## Verification

Use `dispatchApiPost` to cover POST validation and dispatch, then observe the engine after the queued action. The unit selftest also sends authenticated loopback WebSocket fader commands and checks both HTTP readouts, the legacy trim command and rendered parity with MIDI. Test the shipped, embedded client and refresh/reconnect while a song or chart changes when those views are affected. [Mixer fader regression](../../../../../tools/selftest.cpp#L1469)

## Related contracts

[Mixer and outputs](../audio/mix-and-outputs.md) · [Setlist and preload](../song/setlist-and-preload.md) · [Charts](../media/charts-and-practice.md) · [Generated assets](../platform/generated-assets.md)
