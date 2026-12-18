# P3. Charts and backing-track controls

**Status** Draft proposal · [Song spec index](README.md) · [Roadmap](../../architecture/roadmap.md) · [Live sound terms](../../architecture/terms.md) · [Current contract](../current/media/charts-and-practice.md)

## In a show or rehearsal

You open a song's PDF chart in Gig Notepad and select one of its backing tracks to rehearse. Pressing Play or jumping back ten seconds should affect the selected track. A hardware button assigned to a specific other track keeps that assignment. If you switch songs or recordings, the old practice loop or a late Play command should never affect the newly selected recording. What Start and Fade Stop should do, and whether opening a song should stop break music, are open choices.

## Current behavior and migration starting point

[Charts and practice](../current/media/charts-and-practice.md) and [Backing playback](../current/media/backing-playback.md) show the current Notepad picker, fixed-strip MIDI and the legacy break-player accessor. Start with one action on the same resolved backing deck. Keep the legacy targets and chart page persistence until the replacement and its compatibility are explicit.

## Proposed rules

A chart is an attachment to a song. A backing part is a song media assignment with an explicit playback destination in the rack. Gig Notepad is a surface for seeing the current song's chart and operating the chosen backing target. Chart, backing audio and a song's tempo can refer to the same arrangement. They retain independent runtime state unless an explicit sync mode ties them together.

- The song MUST own its chart references, text, track assignment, markers, routing and authored starting settings. Keep the chart's saved starting page distinct from the session's page position where both are offered. Attachments resolve through the [song reference policy](s3-song-save-and-schema.md). An absent PDF or media file MUST be diagnosed without substituting a same-named asset.
- Play/Pause, Fade Stop, seek to start, seek by seconds, seek to marker and chart page turns MUST have explicit target and effect. Seek by seconds clamps to the playable range. Define separately whether “Start” seeks to file time zero or to authored cue-in. Fade Stop has a declared post-fade position. Pausing and starting during count-in have defined transitions.
- The same backing target selected through the strip, Notepad, MIDI and remote MUST use one transport contract. Support more than one backing strip by selecting an explicit target, or define a unique default that resolves deterministically. A binding to “selected backing track” follows that explicit session selection and must show which player it would affect. A command captured for one song instance MUST never operate on the next song's player.
- Practice actions that only affect the chart viewer require a view context. Backing actions can operate independently of the window when they have a resolved target. A gesture intended only for an unavailable viewer needs an explicit consumption policy. Existing Notepad note bindings get a migration case so opening or closing the window cannot silently steal playable notes under the new rules.
- Break music is a separate transport context from song backing and its playhead. Reuse the MP3 engine where appropriate. Operations for a break deck MUST address that deck explicitly. Define whether break music fades or stops on full song recall before attaching an implicit transition to it.

- A–B loop points and practice speed MUST have a declared session lifetime tied to the backing target and song instance. Changing the selected media or recalling a song MUST invalidate stale loop and speed operations. The currently shipped practice controls can remain the adapter while the shared session owns that state. [Practice example on trunk](../../architecture/current-state.md#one-example-of-a-change-that-crosses-boundaries)

**Open decisions** [D6 backing and break transport boundaries](../../architecture/decisions.md#d6-where-should-playback-start-and-stop)

## Proposed acceptance examples

| Given | Action | Expected result |
| --- | --- | --- |
| A chart has two eligible backing strips and the second is selected for practice. | Use Play, −10 s, +10 s and Fade Stop through the supported surfaces. | Contextual operations address the selected player. A fixed-strip binding stays with its declared target. Positions clamp to the selected media boundaries. Close the window and confirm availability follows the defined command context. |
| Two backing strips use the same layout and the first has an active practice loop and reduced speed. | Select the other strip, then load a different song into the original position. | The first practice settings cannot silently affect the newly selected media or the next song. |

## Related specs

[P4 Metronome, count-in, and who hears them](p4-click-cue-count-in-and-timing.md) · [P5 What the screen and tablet say is happening](p5-runtime-readout.md) · [S2 What carries over when you start a new song](s2-live-state-and-new-song.md) · [S3 What Save Song keeps](s3-song-save-and-schema.md)
