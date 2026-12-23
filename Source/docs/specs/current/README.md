# Current internal contracts

[Software manual](../../README.md) · [How the app fits together](../../architecture/current-state.md) · [Development and verification](../../architecture/engineering-practice.md) · [Architecture roadmap](../../architecture/roadmap.md)

Start here when changing Fanfare's internals. Each page names the code that owns the behavior, the other parts that rely on it, and what to check when the behavior changes. A useful first question is where the change has to take effect. A fader may move on screen, an audio level may change in the room, and a song file may retain the value. Each result has a different point of verification.

These are observations from a source review of upstream trunk at [`ba11528`](https://github.com/openrig-host/fanfare/commit/ba115287d23f9eddc8fbcab437d8e9a3d086f681). The verification sections describe checks to run when touching a contract. Some pages document gaps in the existing behavior. For a proposed change, the migration plan links the observed behavior to the numbered draft, the first step and any open decision. [Proposal map](../../architecture/migration-plan.md#where-the-draft-proposals-fit) · [Draft song specs](../song/README.md) · [Draft control specs](../control/README.md)

## Find the contract

| Area | Contract | Start here if the change affects |
| --- | --- | --- |
| Desktop and host | [Application lifecycle](host/application-lifecycle.md) | Launch, reopening the last song, quit and callbacks owned by the desktop |
| | [Audio and MIDI device session](host/device-session.md) | Device setup, driver fallback, MIDI port registration and callback attachment |
| | [Plug-in discovery and quarantine](host/plugin-discovery.md) | Scanning, description caches, available formats and crash recovery |
| | [Plug-in instances, staging and editors](host/plugin-instances.md) | Preparation, applying or replacing an instance, and editor lifetime |
| Sound and signals | [Real-time render loop](audio/render-loop.md) | Device buffers, DSP workers, quiet windows and render stalls |
| | [Rack strips and shared processing](audio/strip-processing.md) | Instrument layers, effect order, MIDI Out and strip processing |
| | [Mixer and hardware outputs](audio/mix-and-outputs.md) | Audience and monitor levels, solo, sends, buses and direct routing |
| | [Held notes, sustain and panic](audio/notes-and-sustain.md) | Kept notes, release messages, sustain and bypass through a transition |
| | [Recording and take audition](audio/recording.md) | What the file captures, writer completion and where takes play back |
| Song and show | [Song and strip documents](song/documents.md) | File formats, old songs, Save and history |
| | [New Song and rack reset](song/new-song.md) | Discard confirmation, clearing the rack and switching to an untitled song |
| | [Song transition](song/transition.md) | Preparing, applying or cancelling a song and publishing the result |
| | [Snapshots](song/snapshots.md) | What a scene changes in the loaded song and how it is selected |
| | [Setlist navigation, shortcuts and preload](song/setlist-and-preload.md) | Set position, top buttons, Next and background preparation |
| Controls and client | [Stage Setup, roles and templates](control/stage-setup.md) | Hardware roles, device conditioning, layouts and setup activation |
| | [Controller layouts, templates and drawbars](control/controller-layouts.md) | Choosing a model and MIDI mode, profile labels and the B3 drawbar row |
| | [MIDI input, Learn and app commands](control/midi-ingress.md) | Event precedence, app-wide triggers and playable MIDI |
| | [Strip MIDI assignments](control/strip-midi-assignments.md) | Learned faders, switches, processor parameters and raw MIDI passthrough |
| | [Tablet HUD commands and status](control/tablet-hud.md) | Web commands, engine state publication and acknowledgements |
| Media and charts | [Backing tracks and break music](media/backing-playback.md) | Decks, per-strip playback, track binding, markers and split cues |
| | [Charts and practice transport](media/charts-and-practice.md) | PDFs, song note tabs, chart display, seek and loop |
| | [Click, count-in and clock](media/click-and-clock.md) | Tempo, external clock, metronome and audible cues |
| Built-in sounds | [Instrument and preset selection](sounds/instrument-selection.md) | Factory and user presets, Sounds browser replacement and patch state |
| | [Sound Library installation](sounds/library-install.md) | Downloads, extraction, shared banks and installed records |
| Data and delivery | [Application data and backups](platform/application-data.md) | Data roots, settings, migration, backups and isolated fixtures |
| | [Generated assets](platform/generated-assets.md) | Template, web, preset and installer payloads |
| | [Build, tests and release](platform/build-test-release.md) | CTest, separate plug-in targets, CI coverage and shipped artifacts |
| | [Release and channel policy](platform/release-policy.md) | Nightly vs Recommended Releases, support window, Gig Risk Header, immutability and rollback |

## Use and maintain these contracts

1. Start from the normal entry point. Follow it through the existing owner, the durable or live state it changes, and the code that reports the result. For a hardware fader, start with [MIDI input](control/midi-ingress.md), then [strip assignments](control/strip-midi-assignments.md) and [mixer outputs](audio/mix-and-outputs.md). Check [song saving](song/documents.md) if the value should persist.
2. Search for other callers and writers before adding a path. If the same operation intentionally behaves differently in two places, record both and the reason. Reuse existing ownership where it can satisfy the behavior, and record any new ownership in the relevant contract.
3. When changing behavior or changing what another component can rely on, update the owning page alongside the code. Link the affected contracts and the verification result where available. Keep unchanged observations tied to the revision inspected. For a pending patch, cite the new source path and symbol with the code review as evidence. Add a stable source link after the change lands. Move only the facts verified on the new revision.
4. Where results can disagree, test the handoff on both sides. A completed song request can disagree with the playing rack, and a stored sample can disagree with the install record. Preserve observed gaps as findings until a supported behavior is agreed and verified. [Song transition](song/transition.md) · [Sound Library installation](sounds/library-install.md)
