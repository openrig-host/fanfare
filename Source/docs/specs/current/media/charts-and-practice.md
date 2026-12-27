# Gig Notepad, charts and practice transport

[Current internal contracts](../README.md) · Observed on `ba11528`

How a song’s chart and the practice controls use the active song and its backing strips.

## Owners and callers

The engine carries the current note tabs. `GigNotepadComponent` edits and presents them, using a platform PDF viewer. `GigBackingTransport` overlays practice controls on a strip’s existing player. The web server exposes chart state and PDF bytes to the Tablet HUD.

## Observed contract

- Each note tab carries text and an optional PDF path and page. The engine restores tabs on song apply and supplies starter tabs when the loaded list is empty. Attaching or finding a PDF writes the current tabs back into the engine after validating that the asynchronous attachment still belongs to the intended tab. Saving the song persists those fields. [Note-tab fields](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/RigModel.h#L204) · [Load and default tabs](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.cpp#L2356) · [Attachment completion](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/GigNotepadComponent.h#L801) · [Song capture](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.cpp#L2498)
- Desktop PDF viewers differ on macOS and Windows. The browser receives chart metadata and fetches the file bytes through a separate endpoint. Treat a tab referring to a chart, a readable local file and a rendered page as three distinct outcomes. [Native viewers](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/GigNotepadComponent.h#L13) · [Chart endpoint](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/Web/OpenRigWebServer.cpp#L1866) · [Notepad state](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/Web/OpenRigWebServer.cpp#L2181)
- Practice transport resolves the current picker to a backing strip with a usable deck. Jump actions clamp the position to deck A’s duration. The practice speed cycles the same deck’s tempo ratio and selects key lock when slowing it down. [Target and readiness](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/GigBackingTransport.h#L214) · [Jump behavior](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/GigBackingTransport.h#L91) · [Speed behavior](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/GigBackingTransport.h#L278)
- A–B points and the loop switch belong to the Notepad transport component. The UI timer checks the loop only while the Notepad is showing. The runtime tempo ratio and the A–B loop are separate from the authored backing markers saved with a song. [Loop reset](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/GigBackingTransport.h#L227) · [Loop and timer](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/GigBackingTransport.h#L345) · [Saved backing settings](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/RigModel.h#L115)

## When changing this area

Reuse the tab model for chart data and the selected player for transport. Trace any new page or seek command through desktop and hardware entry points and the Tablet HUD where supported. If adding persistence, identify whether the value belongs to the song, the local viewer or a single practice session.

## Verification

Switch songs while choosing a chart. Try a moved chart, a tab with plain text, and desktop and Tablet page display. With two backing strips, exercise seek, speed and loop, then hide and reopen Notepad and save and reopen the song.

## Related contracts

[Backing playback](../media/backing-playback.md) · [Click and clock](../media/click-and-clock.md) · [MIDI ingress](../control/midi-ingress.md) · [Tablet HUD](../control/tablet-hud.md) · [Song documents](../song/documents.md)

### Recover a key that was learned as a chart command

When a chart command consumes a note, the MIDI monitor displays the source and action and offers to clear the exact Note binding. Its separate CC mapping remains assigned. The raw Note Off stays owned by the command until release even if the binding is cleared while held. [MIDI monitor verification](../control/midi-ingress.md#live-verification)
