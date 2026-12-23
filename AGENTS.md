# Guidance for changes to Fanfare internals

- Before designing or editing a change to Fanfare's internals, read the owning [current internal contract](Source/docs/specs/current/README.md) and verify it against the checkout. Trace the normal callers, saved and live state, work on other threads, and the outcome on failure. Reuse the established owner when it can serve the change.
- For a behavior change, read the linked proposal, decision and [migration plan](Source/docs/architecture/migration-plan.md). Use the behavior authorized by the task or an agreed decision. Draft rules and acceptance examples describe candidate behavior.
- Update the owning current contract in the same change when behavior, ownership, persistence, threading, recovery or compatibility changes. If an affected boundary has no page, add an individual contract. Cite the implementation and record what was verified, including legacy paths. If source and documentation disagree, identify the discrepancy and resolve it with evidence.
- Use the [review guide](Source/docs/architecture/engineering-practice.md#before-and-after-an-internal-change) for the handoff. Link the contract and the check that demonstrates the effect at the actual consumer.

## Release & Channel Policy

- **Channels:** `trunk` feeds only the rolling `nightly` GitHub pre-release (`prerelease: true`, never Sparkle or Microsoft Store). Public **Recommended Releases** (`vX.Y.Z` tags — avoid calling them "Stable") are promoted from commits that have survived real-rig testing; crash/lost-sound patches (`vX.Y.Z+1`) ship any day. Each minor line is supported until the next minor ships, **plus one month**.
- **Version discipline & immutability:** Feature promotions bump minor (`2.1.0`, `2.2.0`); fixes bump patch (`2.1.1`). Never rewrite or delete a published `v*` tag or its installers (enforced via GitHub Tag Ruleset on `refs/tags/v*`).
- **Release notes:** Every Recommended Release must include the two-line Gig Risk Header (`Touches audio engine: Yes (<subsystems>) | No (<subsystems>)` and `Safe to update mid-tour: Yes/No`) and the promoted commit SHA.
- **Format & rollback safety:** Keep song/rig JSON changes additive with safe defaults so rigs remain readable when downgrading. Never silently upgrade a user's saved song files in place in a way that breaks rollback to the current Recommended Release. See [release-policy.md](Source/docs/specs/current/platform/release-policy.md).
