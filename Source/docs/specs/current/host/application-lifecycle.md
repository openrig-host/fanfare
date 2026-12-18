# Desktop application lifecycle

[Current internal contracts](../README.md) · Observed on `ba11528`

How the desktop starts, attaches services, reopens a song and releases those services on quit.

## Owners and callers

`FanfareApplication` owns process startup and the main window. `MainComponent` constructs and connects the desktop, `FanfareEngine`, device manager, foreground transition, setlist preloader and Tablet HUD. The engine owns the live rack and its DSP helpers.

## Observed contract

- The application has a separate scanner-worker entry path. Normal startup builds the window and calls `onStartupSplashFinished`, which can schedule reopening the last song. Starting the process and opening the saved song are separate events. [Application startup](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/Main.cpp#L40) · [Desktop startup](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MainComponent.cpp#L285) · [Reopen](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MainComponent_RigOps.cpp#L653)
- An engine callback lets the window close editors before a hosted plug-in is destroyed. Desktop teardown stops the HUD and foreground transition, destroys remaining editors, removes audio and MIDI callbacks and releases plug-ins. The engine destructor stops DSP helpers before its final release. [Editor callback](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MainComponent.cpp#L124) · [Desktop teardown](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MainComponent.cpp#L323) · [Engine destructor](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.cpp#L122)
- The setlist manager is a singleton with a background worker and a raw engine pointer. The reviewed desktop teardown removes its listener without an explicit preloader join. Treat quit during preload as a test gap. [Worker ownership](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/SetlistManager.h#L155) · [Desktop teardown](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MainComponent.cpp#L347)

## When changing this area

Use the existing startup and shutdown owners for a new service. Record who stops it, who owns its callbacks and which resources its work can still touch during shutdown. A GUI safe pointer covers the UI object's lifetime. Worker and engine lifetime need their own ordering.

## Verification

Launch the exact app with a disposable profile, reopen a saved song and quit. For changes to async ownership, hold the relevant work at a known point, then initiate quit and observe whether callbacks stop before resource release.

## Related contracts

[Audio and MIDI devices](../host/device-session.md) · [Plug-in instances and editors](../host/plugin-instances.md) · [Setlists and preload](../song/setlist-and-preload.md)
