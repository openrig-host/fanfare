# C3. Which assignment wins when you use a control

**Status** Draft proposal · [Control spec index](README.md) · [Roadmap](../../architecture/roadmap.md) · [Live sound terms](../../architecture/terms.md) · [Current contract](../current/control/midi-ingress.md)

## In a show or rehearsal

A knob normally changes the headphone level, but in one song you want a different knob to do that job. You should be able to see which one works in that song. If the keyboard and mixer controller both send CC16, only the device assigned to the headphone level should change it. If you hold a pad while switching setups, releasing it should finish the original action safely.

## Current behavior and migration starting point

[MIDI ingress](../current/control/midi-ingress.md) and [Strip MIDI assignments](../current/control/strip-midi-assignments.md) document present precedence and consumption. Stage Setup conditions input, and app and song mappings live in separate stores. Record the winner, forwarded message and release behavior for one existing command before changing its lookup.

## Proposed rules

1. Each action MUST declare its eligible scopes. For a target eligible in several scopes, the proposed order is song exception or explicit disable, current Stage Setup default, then explicitly eligible app fallback. A disable suppresses the effective binding for that target in that context. An absent override signals inheritance. An override with an unavailable source stays visible and inactive. The default for host performance commands is to avoid unexpected fallthrough from such an override. An intentional fallback can be declared and shown.
2. Scope priority for a given target and collision handling across targets are separate rules. Resolve both against the current effective context. New host bindings that make the same device/gesture drive two unrelated commands MUST be rejected or explicitly resolved before activation. Intentional fan-out requires an explicit route. Existing ambiguous assignments can retain a known compatibility winner with a diagnostic until the musician makes a choice. A source that is unavailable or a target that rejects the action MUST have a defined routing outcome. Iteration order must never be the policy.
3. Learn and dispatch MUST use the same representation of a gesture for a binding. Preserve both raw endpoint/gesture and the conditioned playable message at ingress. For new device-qualified hardware commands, prefer capturing raw source gestures so a keyboard transpose does not move a control pad. Preserve existing conditioned CC behavior via compatibility decoding until those records are migrated or relearned. Monitoring should expose both values when conditioning changed them.
4. Edge and note ownership MUST include the endpoint and gesture, with target/context where needed. One device's release cannot re-arm another device's press. A consumed Note On requires an owned Note Off, even across remaps, source disconnect or song/Stage changes. Playable notes and sustain must retain their release behavior when roles or snapshots change. Document legacy setlist notes and Program Change defaults as compatibility paths before moving them into this model.
5. Each effective binding MUST report its source, decoded gesture, action, target, scope and status such as active, inherited, disabled, shadowed, unresolved or unavailable. Explicitly report whether an event is consumed, forwarded or captured for editing. Learn should guard the current target and scope and should avoid executing the action being learned. Range and parameter Learn may pass through by explicit policy where the editor relies on auditioning.

### Proposed dispatch outcomes for first migrated host commands

| Resolver outcome | What happens to the input |
| --- | --- |
| Eligible Learn capture | Capture once in the intended scope. Consume unless that editor opted into audition passthrough. A consumed Note On owns the matching Note Off. |
| One effective live command | Execute once on its declared value or edge. Consume by default. Declared forwarding and approved fan-out are part of the binding policy. |
| Effective command reserved for a target that is temporarily unavailable | Retain the diagnostic state. A host-reserved CC or pad stays reserved while unavailable. A gesture explicitly marked playable follows its playable route. Lower-scope commands need a declared fallback. |
| Explicitly disabled command | Stop resolving that action for the target. A separately valid action may use the gesture only if the effective collision policy permits it. Otherwise apply the ordinary playable routing policy. |
| No matching command and no held command note | Send ordinary musical input to the role and strip routing path. Process legacy Program Change or fixed shortcut rules only where the particular legacy mode has been retained. |

For example, mapping nanoKONTROL Knob 1 to a numbered IEM base fader resolves the control surface endpoint, its raw CC16 in the selected hardware mode, the IEM base-level action and the mixer position on the committed song. The stored target is still that position after song recall. A mixer command that targets a particular organ strip in the song resolves to that strip's current position and becomes unresolved if the strip was removed. These cases converge only at the engine setter.

## Proposed acceptance examples

| Given | Action | Expected result |
| --- | --- | --- |
| KeyLab and nanoKONTROL both send CC16 on channel 1. | Bind the nanoKONTROL knob to IEM base and send CC16 from each device. | Only the intended source drives IEM base. A compatible KeyLab instrument mapping remains usable. Diagnostics show the source, action, target and route. |
| Two devices share a button number, or a note pad is physically held during a setup switch. | Send alternating presses and releases, including a release after the switch. | Each gesture has one owner and no device re-arms the other. No stuck note, false toggle or release sent to an unrelated instrument. |
| Stage mute and a legacy app shortcut use the same effective gesture. | Learn a song exception and disable or inherit the targeted mute. | The resolver shows the exact competing commands and requires an explicit decision for a new conflict. The effective result after disable or inherit is the same in the view and runtime. |

## Related specs

[C1 Which keyboard or controller does each job](c1-device-roles-and-layouts.md) · [C2 What a button or fader controls](c2-actions-bindings-and-targets.md) · [C4 Keeping controls responsive and existing assignments working](c4-execution-boundary-and-compatibility.md)
