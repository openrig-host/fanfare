# Architecture improvement roadmap

[Software manual](../README.md) · [How upstream trunk works](current-state.md) · [Platform assessment](platform-assessment.md) · [Migration plan](migration-plan.md) · [Current internal contracts](../specs/current/README.md)

The upstream [project roadmap](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/ROADMAP.md) sets product priorities. This document proposes engineering work that protects those priorities. Start where a performer can lose the current song, get an unexpected output, or believe something was saved when only part of it was. Verify those behaviors on trunk before choosing which improvement to implement. The results should help future feature work in any area of Fanfare.

## Proposed work in order

The [migration plan](migration-plan.md#sequence-and-exit-checks) uses the same step IDs. Step 0 supplies evidence for choosing which reliability slice to take up first. Rehearsal results can change the order of steps 1A–1C. Each slice has its own review and can be accepted independently.

| Step | Work | What would demonstrate progress |
| --- | --- | --- |
| 0 | **Record a reliability baseline.** Check rejected song apply, quit during preload, interface loss and final audio outputs. [Priority checks](platform-assessment.md#highest-priority-checks-on-trunk) | A repeatable check identifies the actual rack, working devices or output signal and the available recovery path. Record the platforms, hardware and plug-ins tried. |
| 1A | **Report what song recall did.** Start at the existing song transition and its publication paths. [Observed song apply](../specs/current/song/transition.md) · [S1 proposal](../specs/song/s1-song-transition.md) | A rejected ordinary recall leaves the old rack and status in agreement. A failed Clean Slate recall reports what remains available. |
| 1B | **End preload work before shutdown.** Give the existing worker and engine a clear teardown order. [Observed lifecycle](../specs/current/host/application-lifecycle.md) · [Observed preload](../specs/current/song/setlist-and-preload.md) | A controlled quit during preload leaves no work targeting the released engine. Ordinary quit and startup still work in the exact bundle tested. |
| 1C | **Verify and address one output or device-recovery risk.** Choose a reproduced case involving the signal, device or callback deadline. [Observed mixer](../specs/current/audio/mix-and-outputs.md) · [Device session](../specs/current/host/device-session.md) · [Render loop](../specs/current/audio/render-loop.md) | A test checks actual output, usable device state or timing on the affected path. Preserve the intended mixer and recovery behavior. |
| 2 | **Prove one save, replacement or install through a failure.** Choose a representative song save, sound replacement, recording or Sound Library install. [Verification guide](engineering-practice.md#improve-the-confidence-ladder) | A successful result reaches the actual rack or file. A partial failure preserves prior work or explains what needs recovery. Old readers, writers and files are checked where relevant. |
| 3 | **Use an upcoming feature to prove a shared operation.** Start with one real action that needs a second caller. [Platform boundaries](platform-assessment.md#where-to-draw-boundaries-over-time) | A compatibility case and a parity test show the expected effect through both callers. |
| 4 | **Extend the proven path and retire adapters.** Move more callers as their work requires it. [Migration and rollback](migration-plan.md#reading-writing-and-rolling-back) | Each retiring path has an inventory of consumers, a supported route for old files or clients, and a verified way to recover. |

## Work on `architecture-refactor`

Phase 1 changed [recall reporting](../specs/current/song/transition.md), [preload shutdown](../specs/current/host/application-lifecycle.md) and [device output routing](../specs/current/audio/mix-and-outputs.md). Phase 2 exercised a failed [Hairspray preset replacement](../specs/current/sounds/instrument-selection.md) against a playing rack. Phase 3 used [MIDI and Tablet](../specs/current/control/tablet-hud.md) to prove the same independent monitor fader action.

Phase 4 begins with [strip fader ownership](../specs/current/audio/mix-and-outputs.md). The learned audience fader now uses the same setter as Tablet and desktop. Desktop and existing files share the explicit operation for setting both bases. The ambiguous internal channel-level methods have been removed. The [old file fields](../specs/current/song/documents.md) and [Tablet trim command](../specs/current/control/tablet-hud.md) are supported compatibility paths. Phase 4 continues in focused slices as new work reaches existing seams. Check the supported consumers and recovery path before retiring a compatibility adapter.

## What good looks like for a follow-up change

Keep one clear place to tell what is playing and what happened to a request. A keyboard, desktop window and tablet can each present that answer in the way that suits them. Keep the audio engine in charge of rendering and the device and plug-in adapters in charge of their platform-specific constraints. Use an explicit result for saved or installed files so support can distinguish a failed operation from a partly successful one.

Before promoting a candidate, test one ordinary performance path and one relevant failure. Use real old data for changes to file formats. Use a signal and known buffer settings for changes to audio. Use the exact intended app bundle for launch, reopen and quit checks. Keep the last tested build and compatible copies of show files available for rehearsal and recovery. [Verification guide](engineering-practice.md) · [Migration plan](migration-plan.md)

## Worked proposals

The song and control specs show how to express a behavior precisely once the desired experience is agreed. Examples include restoring separate audience and headphone levels, which named sound a fader should follow, what Next does after a request, and how a practice metronome relates to the recording. They can help test the design approach. Priority for a product feature comes from the project's goals and the evidence on trunk. [Song specs](../specs/song/README.md) · [Control specs](../specs/control/README.md) · [Open decisions](decisions.md)

Use the [proposal map](migration-plan.md#where-the-draft-proposals-fit) to find the observed behavior, prerequisites and compatibility case for a draft selected later.
