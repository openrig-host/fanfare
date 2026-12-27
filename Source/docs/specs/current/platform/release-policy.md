# Release and channel policy

[Current internal contracts](../README.md) · Policy contract (un-anchored; governs publishing surface and format compatibility)

Which commits become public releases, how long each minor line is supported, and what guarantees a gigging musician can rely on when updating or rolling back.

## Channels

- **Nightly (`nightly` tag, `prerelease: true`):** Rolling build published automatically from `trunk` once the Windows x64 CI job passes; the macOS Universal zip is attached when its job succeeds, otherwise the stale Mac asset is removed and the notes say the Mac build is missing. For dogfooding on real rigs and early testing. Never pushed to `/releases/latest`, the macOS Sparkle appcast, or the Microsoft Store.
- **Recommended Release (`vX.Y.Z` tag, non-prerelease):** The build most musicians should run. Avoid calling it "Stable" — promise verifiable channel properties instead of zero bugs. Promoted from a `trunk`/nightly commit that has run cleanly on real rigs without incident (target ceiling: roughly monthly when eligible work exists; never forced to meet a calendar date). Only Recommended Releases update `/releases/latest`, Sparkle, and the Microsoft Store.
- **Hotfix Patches (`vX.Y.Z+1`):** Crash, regression, or lost-sound fixes ship on any day via cherry-pick onto the active release line (`release/X.Y`) without dragging unbaked features from `trunk`. When publishing a backported patch for a previous minor line after a newer minor has shipped (e.g., `v2.0.3` after `v2.1.0`), pass `--latest=false` to `gh release create` so `/releases/latest` remains pinned to the newest minor line.

## Support window & version discipline

- **Version discipline:** Feature promotions bump minor (`v2.1.0`, `v2.2.0`); fixes bump patch (`v2.1.1`). Never bump major for routine work.
- **Bounded support window:** Each minor line (`vX.Y.x`) is supported until the next minor ships, **plus one month**. After that window closes, fixes land only on the current minor line.
- **No forced updates:** Users may skip multiple minors and jump directly to current, or decline updates mid-tour without nagging.

## Mandatory release notes header

Every Recommended Release (`vX.Y.Z`) must start with a two-line **Gig Risk Header** carrying a concrete subsystem list (so `"Yes"` conveys actionable scope rather than boilerplate), plus the promoted commit SHA:

```text
Promoted from Nightly <short-sha>
Touches audio engine: Yes (<subsystems, e.g. MIDI clock out, click routing>) | No (<subsystems, e.g. classic strip UI only>)
Safe to update mid-tour: Yes | No
```

## Immutability & rollback guarantees

- **Immutable tags and installers:** Published `v*` tags and their installers are never rewritten or deleted. Enforcement mechanism: a GitHub Repository Tag Ruleset on `refs/tags/v*` restricting deletion and non-fast-forward updates (force-pushes). Every previous release installer remains downloadable on GitHub Releases.
- **Bidirectional rig readability:** Song/rig JSON (`*.json`), Stage Setups (`stage_setups.json`), and `AppSettings` changes must remain additive with safe defaults across adjacent minors so a user trying Nightly or rolling back to the previous Recommended Release can still open their saved rigs. Never silently upgrade a saved song file in place in a way that breaks rollback; any future breaking format change requires an explicit schema version and pre-upgrade backup.

## Related contracts

[Build, tests and release](build-test-release.md) · [Song documents](../song/documents.md) · [Application data](../platform/application-data.md)
