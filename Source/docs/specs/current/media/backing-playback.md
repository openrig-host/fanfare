# Backing tracks and break music

[Current internal contracts](../README.md) · Observed on `ba11528`

How the rack plays a song’s backing track and how the break-music commands find their player.

## Owners and callers

Each `RackSlot` exposes its own `Mp3PlayerProcessor`. The processor owns its decks, modes and playback operations. Song load and save copy the player settings. The desktop, hardware controls and Tablet HUD choose which player to operate.

## Observed contract

- The song model carries the per-strip mode, playlist, bound file path, markers, gain, split route, pitch and count-in. When restoring a strip, the engine loads the bound file into deck A only if the path exists. A stored path and a deck ready to play are separate facts. [Stored settings](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/RigModel.h#L115) · [Strip capture](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.cpp#L2593) · [Strip restore](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.cpp#L2790)
- The engine’s legacy break-player accessor resolves zero-based strip 10. Notepad resolves the chosen backing strip. Stage Setup backing MIDI resolves the strip position encoded in the binding and rechecks deck availability and fade status on the message thread. These surfaces can legitimately target different players. [Break-player accessor](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.h#L1963) · [Notepad target](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/GigBackingTransport.h#L218) · [MIDI dispatch](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MainComponent.h#L896)
- A backing player exposes a separate click or cue buffer from its split routing and count-in. The engine adds that buffer to the monitor mix. The song click is mixed by a separate path with its own fallback behavior. [Player split rendering](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/Mp3PlayerProcessor.h#L536) · [Engine cue mix](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.h#L949)
- Break playlist banks use a player-side application-data location. Song player settings carry per-strip playlist entries. Changes to either representation have different callers and recovery paths. [Playlist-bank path](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/Mp3PlayerProcessor.h#L1801) · [Song playlist capture](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.cpp#L2609)

## When changing this area

Use `Mp3PlayerProcessor` for playback actions and its existing readiness checks. Name the surface’s target before changing selection or adding a binding. Keep missing-file handling in load or resolution and route changes through the audio mix.

## Verification

Open a legacy break playlist and a song with two backing strips. Verify which deck each surface plays or fades, what happens on a missing file, and where the split cue is audible. Save and reopen to check placement and markers separately from transport state.

## Related contracts

[Charts and practice](../media/charts-and-practice.md) · [Click and clock](../media/click-and-clock.md) · [Mix and outputs](../audio/mix-and-outputs.md) · [Song documents](../song/documents.md) · [Tablet HUD](../control/tablet-hud.md)
