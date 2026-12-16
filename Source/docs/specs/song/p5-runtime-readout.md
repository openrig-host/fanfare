# P5. What the screen and tablet say is happening

**Status** Draft proposal · [Song spec index](README.md) · [Roadmap](../../architecture/roadmap.md) · [Live sound terms](../../architecture/terms.md) · [Current contract](../current/control/tablet-hud.md)

## In a show or rehearsal

You press Play while reading the chart on a tablet. If a count-in is running, the app should be able to say that the recording itself hasn't started yet. When you open a different song, the desktop and tablet should agree on the new chart and whether its track is ready or playing. If the chart can't be shown, the explanation should tell you whether to find the file or check the tablet display.

## Current behavior and migration starting point

[Tablet HUD commands and status](../current/control/tablet-hud.md) shows where acknowledgements precede effects and where the displayed song comes from the setlist. Start with one existing status field backed by an observable engine result. Retain the old payload for clients that use it until the migration can prove parity.

## Proposed rules

Desktop, remote and MIDI diagnostics MUST use the same committed song instance and relevant transport targets to report status. At minimum expose media loaded, playing, paused, counting in, fading or unavailable, with a reason where a command cannot run. Also expose current chart page, effective click source and whether click is audible on FOH or IEM for the active output configuration. Distinguish a requested play operation from actual playback after preparation or count-in. Use existing playback and chart components as adapters and keep transport state with the session and engine.

Chart mirroring MUST use the selected song attachment and its resolved page and revision. A song change or reattachment invalidates the old view. A remote unavailable state distinguishes a missing chart from an unavailable remote renderer.

## Proposed acceptance examples

| Given | Action | Expected result |
| --- | --- | --- |
| A play request begins a count-in and the chart is visible on desktop and remote. | Observe both views until the backing part starts, then change songs. | They report the same committed target and distinguish count-in from playing. The previous chart and play state are invalidated together. |

## Related specs

[P2 Where Next takes you](p2-navigation-and-readiness.md) · [P3 Charts and backing-track controls](p3-chart-and-backing-targets.md) · [P4 Metronome, count-in, and who hears them](p4-click-cue-count-in-and-timing.md) · [S1 Switching songs during a show](s1-song-transition.md)
