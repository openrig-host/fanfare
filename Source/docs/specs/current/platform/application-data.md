# Application data, startup migration and backups

[Current internal contracts](../README.md) · Observed on `ba11528`

Where settings, songs and other data live, and which services are responsible for preserving them.

## Owners and callers

`FanfareConstants` and `RigLibrary` define the default application and library paths. `AppSettings` owns general UI settings. Stage Setup, audio-device state, trigger bindings, plug-in discovery and Sound Library files each have their own owners. `SaveHistory` owns song and strip history.

## Observed contract

- The app root comes from the operating system’s user-data directory. `RigLibrary` delegates song and set directories to shared paths and defines the current working copy and strip preset path. Library startup can seed bundled content and copy legacy files to backup. The legacy flag is touched even when an individual copy fails. [Default root](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareConstants.h#L112) · [Common subdirectories](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareConstants.h#L304) · [Library paths](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/RigLibrary.h#L20) · [Legacy migration](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/RigLibrary.h#L85)
- The `AppSettings` singleton reads `ui_settings.json`, and tests or callers can construct it with an explicit file. Getters fall back to their defaults on an unreadable object. Writes refuse corrupt JSON, try a `.bak` copy and write through a sibling temporary file. [Settings entry points](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/AppSettings.h#L14) · [Corrupt-file handling and save](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/AppSettings.h#L125)
- History restore first attempts to snapshot the current file, stages and checks the replacement bytes, then replaces the target and records history. A direct settings write, a file-history restore and an in-memory song recall have different success and recovery points. [History restore](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/SaveHistory.h#L266)

## When changing this area

Find the file’s existing owner before adding a preference or changing a path. Use explicit file or directory seams where the owner offers them. When a workflow reaches several stores, check which stores use the default app root and which can be redirected before using a disposable profile.

## Verification

Verify first launch, migration with partial copy failure, a corrupt settings file, an unwritable replacement and recovery from a saved history entry. For a profile-dependent change, list the stores the chosen test profile actually isolates.

## Related contracts

[Song documents](../song/documents.md) · [Stage Setup](../control/stage-setup.md) · [Device session](../host/device-session.md) · [Plug-in discovery](../host/plugin-discovery.md) · [Sound Library installation](../sounds/library-install.md)
