# P4. Metronome, count-in, and who hears them

**Status** Draft proposal · [Song spec index](README.md) · [Roadmap](../../architecture/roadmap.md) · [Live sound terms](../../architecture/terms.md) · [Current contract](../current/media/click-and-clock.md)

## In a show or rehearsal

You want the audience to hear the backing recording and the band to hear the count-in in their monitors. Those are separate routes. Also, the metronome running at the same speed as the backing track doesn't mean its ticks land on the recorded beats. The spec keeps those cases distinct and preserves the older backing count-in behavior. Whether rehearsal needs the metronome to follow the recording is an open choice.

## Current behavior and migration starting point

[Click and clock](../current/media/click-and-clock.md) shows the song tempo, host clock, track-local count-in and current FOH fallback. First verify the actual signals with a two-output and separate-monitor setup. A recall that stops click or a new synchronization or output policy changes the current contract.

## Proposed rules

- Keep **authored song tempo**, **effective engine tempo**, **track tempo metadata** and **beat phase** distinct. The effective tempo may come from external MIDI clock. Saving the song preserves its authored tempo. A track's BPM estimate alone cannot align click with a rendered track.
- Song click MUST support explicit start, stop and toggle through the declared clock source. [S2](s2-live-state-and-new-song.md) owns what resets during song load and New Song. Entering practice does not change a rig's physical routing or live clock source on its own.
- Backing count-in MUST declare which clock and meter it uses. Legacy songs with a track-local count-in preserve the existing track-tempo or 120 BPM and four-beat behavior through compatibility. A new synchronized mode, if selected, MUST specify beat origin, meter, downbeat, resume and seek resynchronization, variable tempo handling and behavior when external clock conflicts. A PDF page has no implied time. Page or section cues require an explicit authoring reference.
- Backing split cue and count-in MUST stay on the appropriate monitoring route. Software click can be sent to FOH only according to the effective Stage Setup output policy. If a two-output setup cannot provide an independent IEM feed, signal that state and use only the declared fallback. FOH playback of the backing track and FOH routing of its cue are separate decisions.

**Open decisions** [D3 timing and audience fallback](../../architecture/decisions.md#d3-should-the-metronome-follow-the-backing-track) · [D7 transport state on song change](../../architecture/decisions.md#d7-what-should-stop-or-carry-over-when-a-song-changes)

## Proposed acceptance examples

| Given | Action | Expected result |
| --- | --- | --- |
| The song has a BPM and meter that differ from the backing track's legacy count-in while external MIDI clock is present. | Start song click, play backing, seek, then recall a new song. | The chosen timing mode and output routing are observable. Authored tempo is preserved on Save. The legacy count-in retains its behavior. The new song starts stopped and stale operations never reach it. |
| The rig has only FOH outputs. | Start software click and load a backing file with a split cue. | The selected routing policy determines whether software click reaches FOH. The backing cue stays off FOH. |

## Related specs

[P3 Charts and backing-track controls](p3-chart-and-backing-targets.md) · [P5 What the screen and tablet say is happening](p5-runtime-readout.md) · [S2 What carries over when you start a new song](s2-live-state-and-new-song.md) · [C5 Audience and headphone mix controls](../control/c5-mixer-semantics.md)
