# Guidance for changes to Fanfare internals

- Before editing, read the owning [current internal contract](docs/specs/current/README.md) and verify it against the checkout. Trace the normal callers, saved and live state, work on other threads, and the outcome on failure. Reuse the established owner when it can serve the change.
- For a behavior change, read the linked proposal, decision and [migration plan](docs/architecture/migration-plan.md). Use the behavior authorized by the task or an agreed decision. Draft rules and acceptance examples describe candidate behavior.
- Update the owning current contract in the same change when behavior, ownership, persistence, threading, recovery or compatibility changes. If an affected boundary has no page, add an individual contract. Cite the implementation and record what was verified, including legacy paths. If source and documentation disagree, identify the discrepancy and resolve it with evidence.
- Use the [review guide](docs/architecture/engineering-practice.md#before-and-after-an-internal-change) for the handoff. Link the contract and the check that demonstrates the effect at the actual consumer.
