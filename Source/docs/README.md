# Fanfare software manual

Use this manual to understand how Fanfare works, agree on a change, and work out how to deliver it safely. Start with the current contract for the code you are touching. Start with the rehearsal example when discussing a proposed change to the experience.

| Start here | What it covers |
| --- | --- |
| [How upstream trunk works](architecture/current-state.md) | The current application across live audio, instruments, files, remote, devices and releases. |
| [Current internal contracts](specs/current/README.md) | Individual source-backed references for developers and agents. Find the existing owner, callers, saved and live state, and what to verify before changing a behavior. |
| [Platform architecture assessment](architecture/platform-assessment.md) | What already works well, the risks worth checking first, and ways to make Fanfare easier to change. |
| [Architecture roadmap](architecture/roadmap.md) | Proposed engineering checks and improvements based on the trunk assessment. |
| [Worked decisions](architecture/decisions.md) | Situations to try together if a draft song or control proposal is taken up. |
| [Live sound and Fanfare terms](architecture/terms.md) | What you hear or operate when the manual talks about a monitor mix, snapshot, click, or other live sound term. |
| [Draft song specs](specs/song/README.md) | Proposed behavior for opening, saving or switching songs, working through a set, and practicing with a chart and track. |
| [Draft control specs](specs/control/README.md) | Proposed behavior for keyboards, control assignments and mix adjustments. |
| [Agent-assisted migration plan](architecture/migration-plan.md) | Implementation slices, agent handoffs, compatibility and rehearsals that keep the current workflows usable. |
| [Development and verification](architecture/engineering-practice.md) | Review evidence, test coverage, generated assets and release checks for ongoing changes. |
| [Documentation review](architecture/documentation-review.md) | Where the manual drifted, what was corrected, and which decisions or proofs still matter for future changes. |

## Follow the current behavior into a change

1. **Observed behavior.** Read the relevant current contract and confirm it on the source revision you are changing. Identify the owner, callers, data, live effect and failure outcome. This includes legacy behavior that people may depend on.
2. **Intended behavior.** Read the linked draft and its decisions when proposing a change. The draft's rules and acceptance examples apply to the behavior selected for the work. Agree on any open choice that would affect the result.
3. **Migration.** Identify the smallest change that reaches the selected outcome. Link the current contract and the chosen part of the draft. Record compatibility, a test of what actually changes, and how to withdraw the change. [Migration plan](architecture/migration-plan.md#sequence-and-exit-checks)
4. **Contract update.** When a change alters behavior or what another component can rely on, update its current contract in the same change. Cite the code, record the evidence available, and label any remaining uncertainty. [Development and verification](architecture/engineering-practice.md#before-and-after-an-internal-change)

## Review a proposed change together

1. Pick the rehearsal or show example. Say what the performer does, what they should hear or see, and what should happen if something goes wrong.
2. Check whether the example matches the intended way to use Fanfare. If two workflows are reasonable, record the choice and the reason in the [decision register](architecture/decisions.md).
3. Bring the agreed result into the numbered spec and its acceptance example. Developers and agents use the implementation rules to check details such as which setting is saved or what happens when two devices send the same message.

The assessment is evidence about upstream trunk. The draft specs and worked decisions are examples of how to describe a proposed change. The project's own roadmap and review determine what work to take up.

## Maintain the manual

- Each numbered draft owns one proposed behavior in its own file. Refer to it by ID and link when another spec, a change description or a test depends on it. Keep the ID stable if the title changes. A selected slice can ship before the rest of a draft is adopted.
- Each current contract has its own file. Link to the owning contract when a workflow crosses components. Update it when evidence from a source change or a reproduction changes what people can rely on. [Current contract maintenance](specs/current/README.md#use-and-maintain-these-contracts)
- Each spec records its status and acceptance examples. **MUST** describes a rule for implementation. In a draft it remains a proposed rule. Once a decision is agreed, update the owning spec and record the reasoning and effect on existing songs, settings, or controls.
- Keep observed behavior in the owning current contract. The architecture review summarizes important interactions, the decisions record choices, and the roadmap and migration plan sequence the work. Pin source references to the revision actually inspected.
- When a requirement changes, update affected acceptance examples and follow the spec's related links. Check current entry points, legacy data and any applicable real-time constraints. Link to any remaining decision instead of duplicating the rule.
