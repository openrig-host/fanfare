# New Song and live rack reset

[Current internal contracts](../README.md) · Observed on `ba11528`

New Song clears selected live state and switches the desktop to an untitled song. It uses a different entry point from loading a saved song.

## Owners and callers

The desktop menu and welcome flow call `MainComponent::resetToNewSong`. That method owns the confirmation and visible reset. `FanfareEngine` owns clearing the rack and resetting snapshots.

## Observed contract

- Confirmation checks for certain occupied chain positions and master plug-ins. This is a check for loaded processing. It can proceed automatically when that check finds nothing, regardless of whether the active song has authored changes such as notes or fader levels. [New Song confirmation](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MainComponent_RigOps.cpp#L751) · [Prompt decision](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MainComponent_RigOps.cpp#L796)
- Reset closes editors, asks the engine to clear the rack and reset snapshots, clears the desktop file and button selection, then applies default strip names and the Untitled song label. It does not run the saved-song transition or apply a blank document. The reset function has no explicit chart, backing settings, click or app-wide trigger reset. [Reset sequence](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MainComponent_RigOps.cpp#L766)
- Rack clearing uses an audio quiet window and returns early if it cannot acquire one. The desktop proceeds from the void clear call to the rest of its reset. Visible Untitled state is therefore insufficient evidence that the rack was cleared. [Rack clear guard](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.cpp#L3672) · [Desktop reset](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MainComponent_RigOps.cpp#L766)

## When changing this area

Characterize New Song and ordinary file recall separately. Follow the existing owners for saved defaults, chart and transport state, and command context. Treat the confirmation, rack-reset result and desktop state as separate checks until a single result drives the operation.

## Verification

Try New Song from an empty rack with edited notes and levels, a populated rack, and a rack whose quiet window is denied. Observe confirmation, rack and snapshot state, displayed song, click, chart and backing state, and the startup-reopen path. Check the same from a Song Save and reload to establish where the entry points differ.

## Related contracts

[Song transition](transition.md) · [Song documents](documents.md) · [Snapshots](snapshots.md) · [Charts and practice](../media/charts-and-practice.md) · [Click and clock](../media/click-and-clock.md)
