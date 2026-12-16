# Decisions about how Fanfare should behave

[Software manual](../README.md) · [Live sound terms](terms.md) · [What Fanfare does today](current-state.md)

These are open decisions for the draft song and control specs. Take up an example if that workflow becomes a priority. Start with the situation you can picture onstage and describe what you expect to hear or see. Record the chosen outcome and the slice it applies to when a decision is made. For project-wide engineering risks and current evidence, start with the [platform assessment](platform-assessment.md).

<a id="d1-mixer-addressing-and-live-adjustments"></a>

## D1. What should a physical fader follow?

At soundcheck, you assign fader 3 on a hardware controller to the third mixer channel in Fanfare. That channel holds piano in the first song and organ in the next. When you reach for fader 3 in the next song, should it still control channel 3? Or should it find the piano wherever it is, then do nothing if the song has no piano? A fixed position gives the surface a predictable layout. Following an instrument can help when song layouts vary. We could let the musician choose which behavior each fader uses.

There is a second choice about live adjustments. Suppose the singer asks for more piano in their headphones during soundcheck. When the musician switches from the Verse snapshot to the Chorus snapshot, should that adjustment carry through the show, or should Chorus restore its own saved levels? Decide separately which changes should last for the show and which the musician should be able to save for future shows. [D4 covers what Save does](#d4-what-should-save-song-keep).

**Try first.** Switch between two songs with different mixer layouts using numbered faders, then change the headphone mix and switch snapshots. For each step, write down which instrument should move and which level should carry over. [C2](../specs/control/c2-actions-bindings-and-targets.md) · [C5](../specs/control/c5-mixer-semantics.md) · [S4](../specs/song/s4-snapshot-recall.md)

<a id="d2-show-navigation-and-shortcuts"></a>

## D2. What comes next after a song request?

You have just played the second song in a set. Someone requests an encore, so you open it directly from the song library or a shortcut. When you press **Next** after the encore, should Fanfare resume at song three? If the encore also appears later in the set, should choosing it directly move your place in the set, or should that require choosing the specific setlist row?

A separate **Play Next** action could let you insert one request and then return to the show order. Decide whether that is a workflow people need, whether the numbered shortcut bank still serves a purpose, and what the operator should see when the next file is missing or its row has been removed.

The current Next button steps one row, while Next Up and preload can skip a missing file and wrap. Agree whether Next should stop at the missing row or skip it, and whether the show ends or wraps after the last entry. The existing Tablet HUD Queue Song action appends to the setlist. [Current setlist contract](../specs/current/song/setlist-and-preload.md)

**Try first.** Check what trunk does with a song that appears twice and an encore loaded from the Library. Compare that with the draft option in which a direct song load leaves your place intact. Check which song Next Up shows before and after the encore. [P1](../specs/song/p1-setlist-and-shortcut-identity.md) · [P2](../specs/song/p2-navigation-and-readiness.md)

<a id="d3-practice-timing"></a>

## D3. Should the metronome follow the backing track?

You open a chart, start the backing track, and turn on the metronome in your headphones. There are three different things it could do.

| Choice | What you would hear |
| --- | --- |
| Run independently | The metronome keeps the speed you set. The backing track can start, pause, or jump to a new spot independently. |
| Match the backing track's speed | The metronome ticks at the same rate. Its ticks can still land between the beats in the recording. |
| Line up with the beats in the recording | The ticks land with the recording, including after a jump or a practice loop. Fanfare needs information about where the beats are in the file. |

If we add an option to follow the track, decide whether it is saved with the song, remembered as a practice preference, or used only until the song changes. Also decide how it should behave when you slow the track down, loop a passage, or use an external device for timing. Turning a PDF page would need a separate, deliberate link to a place in the recording.

Decide separately who should hear the click when the usual monitor outputs are missing. Today the software click can fall back to the audience mix, while the backing player's split cue and count-in go to the monitor mix. Keep those signal paths separate in the rehearsal. [Current click and cue routing](../specs/current/media/click-and-clock.md)

**Try first.** Operate Play and Click separately on a chart where the song's metronome and the backing track's count-in use different speeds or beat groupings. Try jumping back ten seconds. Describe whether matching speed is enough or the ticks need to land on the recorded beats. [P4](../specs/song/p4-click-cue-count-in-and-timing.md)

<a id="d4-song-and-snapshot-capture"></a>

## D4. What should Save Song keep?

You recall the Chorus snapshot, turn up the organ, and press **Save Song**. When you reopen the song tomorrow, what level should the organ start at? After switching to Verse and back to Chorus, should Chorus use the newly saved level or the Chorus level you had stored before? The app paths reviewed for this manual capture the active snapshot during song save, so one button can affect both.

The choice is whether to preserve that combined action or require a separate **Save Snapshot**. The combined action is quick. Separate actions make it easier to save the song's starting sound without accidentally changing a section of the performance. Also decide which snapshot, if any, should be shown as applied when the song opens.

**Try first.** Save and reopen a copy of a song with two snapshots, then switch between them. If independent headphone levels are fixed first, keep the existing capture policy for that slice. [Observed save behavior](../specs/current/song/documents.md) · [Observed snapshot behavior](../specs/current/song/snapshots.md) · [S3](../specs/song/s3-song-save-and-schema.md) · [S4](../specs/song/s4-snapshot-recall.md)

<a id="d5-snapshot-and-linked-processing"></a>

## D5. Can a song section change a shared sound setting?

Suppose we add a way for several songs to stay linked to the same vocal preset so you can adjust microphone tone in one place. A saved Chorus snapshot has different tone settings for that channel. When you switch to Chorus, should it keep using the shared preset? Or should Chorus be able to store a deliberate exception just for that section?

Keeping the shared setting makes one adjustment apply wherever the preset is used. Allowing an exception gives sections more flexibility, and the app needs to make clear which setting wins. If exceptions are allowed, decide what a later edit to the preset does to settings the Chorus did or did not change.

**Try first if this is picked up.** In a trial build, link one vocal preset to a song with two snapshots, change the preset, then switch snapshots. Start with the option where the linked setting stays in effect and listen for places where a deliberate section-specific exception would help. [S4](../specs/song/s4-snapshot-recall.md) · [S5](../specs/song/s5-shared-processing-and-prepared-dependencies.md)

<a id="d6-backing-and-break-transport-boundaries"></a>

## D6. Where should playback start and stop?

The backing recording starts with eight seconds of material you usually skip. You mark the place where you want the song to begin. Should **Start** jump to the beginning of the file or to your marked start? After **Fade Stop** lowers the track to silence, where should a subsequent **Play** begin?

Break music is a separate case. When the band is returning from intermission, should opening the next song let break music continue until someone stops it, fade it automatically, or stop it immediately? Continuing allows you to get the next song ready while the break music plays. Automatic stopping is useful if choosing the song also means the performance is about to begin.

**Try first.** Run Start, Fade Stop, and Play from the player, Notepad, and any assigned controller or remote command. Test loading a song while break music plays. Record the existing results before choosing one expected behavior for each operation. [P3](../specs/song/p3-chart-and-backing-targets.md)

## D7. What should stop or carry over when a song changes?

You have the click running and a chart and backing track open. First choose New Song, then repeat the setup and recall a different saved song. Decide which controls should keep working, which transport should stop, and what should be blank or taken from the new song. For New Song, decide when to prompt before discarding authored work, such as chart notes or a saved mix change. Cover break music separately in D6.

**Try first.** Compare New Song, ordinary recall and startup reopen with a running click, a paused track and edited notes. Include an empty plug-in rack with changed notes. Record what is playing, what is displayed and what Save or reopen keeps. [Current New Song](../specs/current/song/new-song.md) · [Current song files](../specs/current/song/documents.md) · [Current clock](../specs/current/media/click-and-clock.md) · [S2](../specs/song/s2-live-state-and-new-song.md)

## D8. What should happen when a controller is missing?

You open a two-keyboard song on a smaller rig and the Upper Keys device is missing. Fanfare can currently let MIDI from another enabled port reach a strip when its role can't be resolved. Decide whether an existing setup should keep that fallback and what a newly assigned role should do. Also decide what the player should see if more than one connected port matches the saved name.

**Try first.** Open a copied song with separate Main Keys and Upper Keys assignments, remove the second keyboard, and play each connected device. Compare that with a setup where you deliberately reassign the missing role. Include a held chord or pedal during the change. [Current Stage Setup](../specs/current/control/stage-setup.md) · [Held notes and sustain](../specs/current/audio/notes-and-sustain.md) · [C1](../specs/control/c1-device-roles-and-layouts.md)
