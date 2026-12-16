# Setlist navigation, shortcut maps and preload

[Current internal contracts](../README.md) · Observed on `ba11528`

How Fanfare chooses the next file, where it records its place in the show, and what it prepares in advance.

## Owners and callers

`SetlistManager` owns the ordered file array, active integer index and background preloader. The desktop top-bar and shortcut maps supply file assignments. Song load reports which file and, when specified, which list position was chosen.

## Observed contract

- A setlist `.orsetlist` stores paths and an active index. A numbered `.orset` map uses numbered setup fields. Top-bar assignments can feed the list. An explicit load can carry a target index. A direct load may match the first position with the same file when the active file differs. [Setlist serialization](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/SetlistManager.h#L413) · [Top-bar sync](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/SetlistManager.h#L358) · [Shortcut files](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MainComponent_RigOps.cpp#L668) · [Active index after recall](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MainComponent_RigOps.cpp#L491)
- Next Up and preload use a file search that skips unavailable files and can wrap. Desktop and Tablet HUD Next step one index within bounds. An adjacent missing file can therefore leave Next with nothing to load even when Next Up shows a different file. The Tablet HUD computes its preload index by taking the first path match. Repeated paths can make that index differ from the position the preloader scanned to. [Preload selection](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/SetlistManager.h#L336) · [Desktop navigation](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MainComponent_Setup.cpp#L1794) · [Tablet navigation](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/Web/OpenRigWebServer.cpp#L1166) · [Tablet preload index](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/Web/OpenRigWebServer.cpp#L2013)
- The desktop's queue buttons are fixed-position song shortcut tiles. Clicking one requests the song in that slot. Dragging in or clearing a file changes the shortcut mapping and corresponding setlist slot. The ready and loading indicators compare the preload target by file, while the active tile generally follows the active index. Repeated paths can therefore share a readiness indication while representing different positions. [Queue button handlers](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MainComponent_Setup.cpp#L1996) · [Queue button state](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MainComponent_RigOps.cpp#L325)
- The preloader builds plugin work asynchronously. A matching file path and ready result can be reused when a foreground load starts. Retargeting invalidates a pending build, and Clean Slate songs skip background preparation. [Preload loop](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/SetlistManager.h#L59) · [Ready-file handoff](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/SetlistManager.h#L185)
- The Tablet HUD's Queue Song handler adds an existing file to the end of the setlist and reevaluates preload. A queued tablet row selection captures an index and looks up that index when the message-thread callback runs. [Queue Song and row selection](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/Web/OpenRigWebServer.cpp#L1226) · [Setlist append](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/SetlistManager.h#L213)

## When changing this area

Use the existing manager to compute next or select a position. Check both desktop and HUD and follow the chosen entry through queued work. A matching path alone does not establish that the on-disk song still has the same contents.

## Verification

Use a set containing the same file twice, a missing file and a numbered shortcut. Test selecting a row, next wrapping, loading while a preload is pending and modifying a song after preload.

## Related contracts

[Song transition](../song/transition.md) · [Desktop shutdown](../host/application-lifecycle.md) · [Tablet HUD](../control/tablet-hud.md) · [Song and set files](../song/documents.md)
