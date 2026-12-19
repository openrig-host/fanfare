# Setlist navigation, shortcut maps and preload

[Current internal contracts](../README.md) · Includes migration step 1B

How Fanfare chooses the next file, where it records its place in the show, and what it prepares in advance.

## Owners and callers

`SetlistManager` owns the ordered song entries, the live position and the background preloader. The desktop and Tablet HUD use that manager to navigate. The top-bar song shortcuts carry their own file bindings.

## Observed contract

- A shared `.orsetlist` stores the ordered paths. The live session stores the active and resume positions separately. In memory, each row has an ID, so two rows can refer to the same song and still be selected separately. Existing numbered `.orset` files can be imported. [Setlist files](../../../../SetlistManager.h#L384) · [Session data](../../../../SetlistManager.h#L440)
- Desktop Next, Tablet Next, Next Up and preload advance from the same row. The next row can point to a missing file. The desktop shows it as missing, the HUD reports it as missing and preload waits for an available file at that position. Next stops at the end of the list. [Next row](../../../../SetlistManager.h#L357) · [Desktop readout](../../../../MainComponent_RigOps.cpp#L265) · [Tablet status](../../../../Web/OpenRigWebServer.cpp#L2010)
- A setlist row click carries the selected position into recall. Direct file requests, including top-bar shortcuts, carry a file path. The Tablet HUD's Queue Song action appends an existing file to the list. [Desktop entry selection](../../../../MainComponent_RigOps.cpp#L95) · [Shortcut bindings](../../../../MainComponent_RigOps.cpp#L485) · [Tablet dispatch](../../../../Web/OpenRigWebServer.cpp#L1251)
- A matching file path and ready result can be reused when a foreground load starts. Retargeting cancels a pending build, a completed load consumes readiness and Clean Slate songs skip background preparation. [Preload loop](../../../../SetlistManager.h#L61) · [Foreground handoff](../../../../SetlistManager.h#L200)
- During desktop shutdown the setlist manager joins the worker and discards warm plug-ins before the engine goes away. The worker moves retired instances out of the warm cache and leaves their destruction to the message thread. A vendor creation already submitted can finish after cancellation with its own format resources. A late result cannot publish readiness or enter the engine's cache. [Worker lifecycle](../../../../SetlistManager.h#L20) · [Build attempt ownership](../../../../RigBuilder.h#L399) · [Desktop shutdown](../host/application-lifecycle.md)

## When changing this area

Use the existing manager to compute next or select a position. Check both desktop and HUD and follow the chosen entry through queued work. A matching path alone does not establish that the on-disk song still has the same contents.

## Verification

Use a set containing the same file twice, a missing file and a numbered shortcut. Test selecting a row, reaching the end, loading while a preload is pending and modifying a song after preload. Run the `selftest_preload_shutdown` CTest case for detachment during a pending vendor request.

## Related contracts

[Song transition](../song/transition.md) · [Desktop shutdown](../host/application-lifecycle.md) · [Tablet HUD](../control/tablet-hud.md) · [Song and set files](../song/documents.md)
