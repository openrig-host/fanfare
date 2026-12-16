# Recording and take audition

[Current internal contracts](../README.md) · Observed on `ba11528`

How the FOH mix is handed to disk, and how playing a take differs from recording it.

## Owners and callers

`MasterWavRecorder` owns file writers, the background writer thread and audition state. `FanfareEngine` feeds it the processed FOH bus. The recorder window starts and stops operations and displays the results.

## Observed contract

- `startRecording` chooses the target and format and creates a threaded writer. The audio callback calls `recordBlock`, which tries the writer lock and can skip that block. On the normal write path the sample count advances without checking the writer result. [Start and writer creation](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MasterWavRecorder.h#L143) · [Audio-to-writer handoff](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MasterWavRecorder.h#L251)
- Stop detaches the writer under its lock and destroys it outside the lock so flushing can finish away from audio. The returned file is based on its presence on disk. Audition loads and prepares samples before the callback reads and mixes them. [Stop and audition preparation](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MasterWavRecorder.h#L228)
- The recording tap is post-master FOH and precedes audition mixing into the buses. The final hardware mix can therefore differ from the recording. [Recorder tap](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.h#L1103) · [Audition mix](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/MasterWavRecorder.h#L367)

## When changing this area

Keep encoding and file work on the writer or preparation path. A UI state such as recording, stopped, file exists or duration displayed is separate from proof that all requested audio was recorded.

## Verification

Decode a known take and compare expected samples and length. For storage or writer changes, test opening failure, write rejection or contention, stop and replay. Exercise every affected format.

## Related contracts

[Mixer and output stages](../audio/mix-and-outputs.md) · [Render loop](../audio/render-loop.md) · [Backing playback](../media/backing-playback.md)
