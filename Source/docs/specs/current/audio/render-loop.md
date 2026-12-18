# Real-time render loop and graph changes

[Current internal contracts](../README.md) · Observed on `ba11528`

What the audio callback expects to have ready, how it shares work, and which paths may change the rack.

## Owners and callers

`MainComponent::audioDeviceIOCallbackWithContext` is the device entry point and tracks timing. `FanfareEngine::prepareToPlay` creates buffers. `processAudio` owns block processing and can share strip work with DSP helpers.

## Observed contract

- The engine prepares buffers for the configured sample rate and block size. The render path checks shape and returns to silence for some mismatches. A guarded graph change marks application in progress and waits for the callback and helper workers to leave before it mutates the rack. [Device callback](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MainComponent.cpp#L808) · [Preparation](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.cpp#L532) · [Audio entry](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.h#L256) · [Quiet window](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.h#L1206)
- Serial and parallel paths both feed the mix. The callback also works on jobs in parallel mode, waits with a bound for helper completion, and can flag an underrun, recover releases and switch toward serial rendering after repeated stalls. [Serial path](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.h#L699) · [Parallel stall and recovery](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.h#L767)
- Preallocation is an important design rule. One explicit exception in this revision is master-effects scratch growth in the callback when the channel requirement exceeds the prepared capacity. [Master-effects scratch](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.h#L977)

## When changing this area

Keep new file work, build work and expensive resource changes out of the render path. Follow the existing ownership and quiet-window protocol instead of adding a lock around graph edits. When modifying shared routing, check parity in both render paths.

## Verification

Use offline renders to compare actual samples, including serial and parallel. For timing or allocation changes, measure with the affected buffer sizes and realistic plug-ins and test the failure path. The static callback scan detects a limited set of patterns.

## Related contracts

[Mixer outputs](../audio/mix-and-outputs.md) · [Strip processing](strip-processing.md) · [Held notes and sustain](../audio/notes-and-sustain.md) · [Device preparation](../host/device-session.md) · [Build and test](../platform/build-test-release.md)
