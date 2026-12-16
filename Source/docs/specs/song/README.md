# Song specs

Start with the thing you are trying to do. Each spec first describes what a performer would notice and then gives the rules and examples used to verify it.

The numbered specs are proposals. Each describes the current behavior it starts from, changes it would make, and examples to check after those changes are adopted. For song load, save, snapshots, setlists, charts and playback as implemented on trunk, start with the [current internal contracts](../current/README.md#find-the-contract).

[Software manual](../../README.md) · [Live sound terms](../../architecture/terms.md) · [Open decisions](../../architecture/decisions.md) · [Architecture roadmap](../../architecture/roadmap.md)

- [S1. Switching songs during a show](s1-song-transition.md)
- [S2. What carries over when you start a new song](s2-live-state-and-new-song.md)
- [S3. What Save Song keeps](s3-song-save-and-schema.md)
- [S4. Switching between sections of a song](s4-snapshot-recall.md)
- [S5. Sharing sound settings across songs](s5-shared-processing-and-prepared-dependencies.md)
- [P1. Songs in a setlist and songs on shortcuts](p1-setlist-and-shortcut-identity.md)
- [P2. Where Next takes you](p2-navigation-and-readiness.md)
- [P3. Charts and backing-track controls](p3-chart-and-backing-targets.md)
- [P4. Metronome, count-in, and who hears them](p4-click-cue-count-in-and-timing.md)
- [P5. What the screen and tablet say is happening](p5-runtime-readout.md)
