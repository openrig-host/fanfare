# New Song and live rack reset

[Current internal contracts](../README.md) · Observed on `ba11528`

New Song clears selected live state and switches the desktop to an untitled song. It uses a different entry point from loading a saved song.

## Owners and callers

The desktop menu and welcome flow call `MainComponent::resetToNewSong`. That method owns the confirmation and visible reset. `FanfareEngine` owns clearing the rack and resetting snapshots.

## Observed contract

- New Song confirms when an unpinned channel has configured processing, a source, media or MIDI transforms, or the master or Monitor In has loaded processing. Changes such as standalone fader levels or notes can still fall outside the prompt.
- [Rack reset](../../../FanfareEngine.cpp) clears unpinned channels’ plug-ins, mixer and routing, sample pads, MP3 decks and playlists, and MIDI processing and mappings. `clearAllRacks(includePersistent)` delegates to `clearRack(includePersistent, false)` and returns `bool`, incrementing `committedRackId` only when the quiet window succeeded. A pinned strip keeps its configuration. Monitor In uses the default hardware input when unpinned.
- [Desktop reset](../../../MainComponent_RigOps.cpp) clears song MIDI overrides and snapshots after the audio quiet window succeeds. The title, current file and visible rack are published only after success. If the engine cannot enter the quiet window, the prior song and rack stay active. Stage Setup mappings stay available.
- This is a rack reset and a switch to Untitled. Chart and application-wide transport have separate owners and do not run through saved-song transition.

## When changing this area

Characterize New Song and ordinary file recall separately. Follow the existing owners for saved defaults, chart and transport state, and command context. Treat the confirmation, rack-reset result and desktop state as separate checks until a single result drives the operation.

## Verification

Try New Song from an empty rack with edited notes and levels, a populated rack, and a rack whose quiet window is denied. Observe confirmation, rack and snapshot state, displayed song, click, chart and backing state, and the startup-reopen path. Check the same from a Song Save and reload to establish where the entry points differ.

## Related contracts

[Song transition](transition.md) · [Song documents](documents.md) · [Snapshots](snapshots.md) · [Charts and practice](../media/charts-and-practice.md) · [Click and clock](../media/click-and-clock.md)
