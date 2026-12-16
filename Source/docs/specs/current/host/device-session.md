# Audio and MIDI device session

[Current internal contracts](../README.md) · Observed on `ba11528`

How the app selects hardware, prepares the engine and recovers from a device that disappears or stops providing audio.

## Owners and callers

`MainComponent` owns `juce::AudioDeviceManager`, the desired audio setup and the MIDI registration table. The device manager supplies callbacks. `FanfareEngine` consumes device buffers and prepared MIDI streams.

## Observed contract

- Audio settings are restored from `audio_settings.xml`. Keep the desired device and the device that actually opened separate. `audioDeviceAboutToStart` resets MIDI collectors and prepares the engine for the negotiated block size and rate. [Device restore](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MainComponent.cpp#L1405) · [Callback preparation](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MainComponent.cpp#L1851)
- Hotplug and retry bookkeeping limits MIDI probing. Driver recovery checks for a missing or closed device, callback stalls, and the case where a device opens but a callback never arrives. It defers some audio recovery while device selection or a song transition is active. [MIDI refresh](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MainComponent.cpp#L1021) · [Recovery checks](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MainComponent.cpp#L1173)
- Stage Setup can request an interface change with fallback rate and buffer settings or output-only operation. Updating a strip's device mask uses currently enabled device IDs and resolved port names. [Stage audio apply](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MainComponent_Menus.cpp#L2356) · [Strip devices](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MainComponent.cpp#L1876)

## When changing this area

Use the device manager path for opening or reopening hardware and the Stage Setup path for mapping a rig's roles. Preserve current fallback distinctions. UI that shows a device name should make clear whether it describes the request or what opened.

## Verification

Test startup with the preferred device absent, reconnect during a loaded song, and check real callbacks and working inputs and outputs. A Windows lane without ASIO cannot verify ASIO device behavior.

## Related contracts

[Desktop lifecycle](../host/application-lifecycle.md) · [Stage Setup](../control/stage-setup.md) · [Audio callback](../audio/render-loop.md)
