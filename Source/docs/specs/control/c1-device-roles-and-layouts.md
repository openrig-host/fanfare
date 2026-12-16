# C1. Which keyboard or controller does each job

**Status** Draft proposal · [Control spec index](README.md) · [Roadmap](../../architecture/roadmap.md) · [Live sound terms](../../architecture/terms.md) · [Current contract](../current/control/stage-setup.md)

## In a show or rehearsal

At home the piano sound and the organ sound might use one keyboard. At a gig you might want the organ on a second keyboard. A Stage Setup lets you assign the physical keyboards to jobs such as Main Keys and Upper Keys without editing every song. If Upper Keys is missing, the chosen fallback should be clear. The mixer controller keeps its own assignment, even if it sends some of the same messages as the keyboard.

## Current behavior and migration starting point

[Stage Setup](../current/control/stage-setup.md) and [Controller layouts](../current/control/controller-layouts.md) show the name-based role mapping, unresolved-role fallback and global controller profile. Compare one- and two-keyboard setups before changing fallback or building independent layouts. Choose [D8](../../architecture/decisions.md#d8-what-should-happen-when-a-controller-is-missing) before adopting the proposed default for an unassigned role.

## Proposed rules

A **device** is an observed MIDI endpoint. A **role** is its assigned job in a Stage Setup. A **layout** labels and interprets the controls the device sends in a particular mode. A **binding** connects a gesture from a source to an action and target. One endpoint may cover several roles, and a role may use a different endpoint in another Stage Setup.

- An explicit endpoint assignment MUST prefer available identifiers and use a saved name or other descriptor for discovery and manual recovery. A changed name, absent endpoint or two ambiguous devices MUST be distinguishable. Existing name-based assignments remain eligible where the match is unambiguous. Give the musician a way to identify the port by playing it. Name collisions must never silently combine devices.
- Resolve playable roles against the active Stage Setup with an explicit missing-role policy. For new roles the conservative default is no input until assigned. Migrate old all-inputs behavior with a marker for its legacy origin. Reusing Main Keys for Upper Keys MUST produce a clear effective route. A keyboard replacement should inherit performance-control bindings only where a role, layout and conditioning contract make the gesture equivalent or the user explicitly maps it.
- A Stage Setup MUST support independent layouts for the KeyLab and nanoKONTROL. Existing templates and the global profile supply import defaults. Button behavior, absolute or relative values and drawbar ordering belong to the hardware mode. Replacing or editing a layout should change bindings only via a declared source resolution or migration.
- Audio routing MUST distinguish logical FOH, IEM and direct outputs from an available physical channel. Stage Setup activation reports the effective device, missing or fallback routing and room FX owner. When hardware is absent, follow the configured fallback and surface the effective route. The audio engine continues to own final channel bounds and render rules.

## Proposed acceptance examples

| Given | Action | Expected result |
| --- | --- | --- |
| Piano and organ refer to Main Keys and Upper Keys in a two-board song. | Change to a one-board setup with Upper Keys explicitly using Main Keys, then to one with Upper Keys unassigned. | First both roles resolve to the one keyboard and song splits/layers decide sound. Then Upper Keys is inactive. The control surface and its faders retain their own route. |
| Two enabled endpoints have identical display names and only a legacy saved name is available. | Resolve the Control Surface role. | Report the ambiguity and allow the operator to identify the endpoint by playing it. |

## Related specs

[C3 Which assignment wins when you use a control](c3-resolve-before-dispatch.md) · [C4 Keeping controls responsive and existing assignments working](c4-execution-boundary-and-compatibility.md) · [C5 Audience and headphone mix controls](c5-mixer-semantics.md)
