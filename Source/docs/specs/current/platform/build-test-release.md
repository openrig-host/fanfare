# Desktop builds, verification and release artifacts

[Current internal contracts](../README.md) · Observed on `ba11528`

What the automated targets exercise and what must be checked on a packaged app or real device.

## Owners and callers

The top-level CMake project builds the desktop app and `selftest` from shared production sources. The EP-B3 plug-in has a separate CMake project. The CI workflow verifies supported compilation lanes. The release runbooks define packaging and update checks for distributable artifacts.

## Observed contract

- The desktop app and `selftest` share a list of production source files. CTest runs unit and offline-render modes and adds the source-based audio scanner when Python is found. Those modes exercise selected engine and adapter paths. App startup, the audio device and the packaged UI have their own entry points. [Shared sources](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/CMakeLists.txt#L256) · [CTest registration](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/CMakeLists.txt#L526) · [Audio scanner scope](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/tools/scan_audio_path.py#L11) · [Desktop startup](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/Main.cpp#L27)
- Windows CI builds and runs CTest without ASIO, and macOS CI builds a universal app, runs CTest and packages an artifact. The independent EP-B3 build registers its own rendering and VST3 loading tests. [Windows CI](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/.github/workflows/build.yml#L10) · [macOS CI](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/.github/workflows/build.yml#L54) · [EP-B3 tests](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/plugin/CMakeLists.txt#L126) · [EP-B3 VST3 load](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/plugin/CMakeLists.txt#L151)
- The macOS Sparkle release path prepares a universal app with release options, signs and packages it, then publishes and verifies its feed. Its initial smoke test exercises install, channel visibility, update and relaunch. Test the shipped artifact to establish those results. [Sparkle preparation](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/tools/SPARKLE_RELEASE.md#L40) · [Publication and verification](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/tools/SPARKLE_RELEASE.md#L76) · [Update smoke test](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/tools/SPARKLE_RELEASE.md#L97)
- Release QA (added on `exp/i18n-bake`): `python tools/run_release_qa.py` is the single-command gate. Tier 1 runs the CTest targets (`selftest_unit`, `selftest_offline_render`, `audio_path_scan`) from the configured build tree. Tier 2 launches the real app with `--run-qa-suite=<report.json>` (parsed in `Source/Main.cpp` next to `--capture-screenshots`; implemented in `Source/MainComponent_QA.cpp` + `Source/QA/OfflineProbes.cpp`), which drives offline `FanfareEngine::processAudio` probes (instruments, panic decay, FOH/IEM bus isolation, strip DSP chain, MIDI FX, song round-trip), a 22-language UI sweep (cross-language leak detector, truncation/overflow warnings, bounds sanity, Perform/Edit mode switches) and live `GET /api/i18n` + `/api/status` probes against the app's own web server, then writes a JSON report and exits 0/1. Tier 3 verifies manuals, docs site i18n and screenshots on disk. The runner merges all tiers into `qa-report.json` and exits non-zero on any failure.
- **Release channels and promotion policy:** Pushes to `trunk` feed only the rolling `nightly` GitHub pre-release (`publish-nightly` job in `.github/workflows/build.yml`, marked `prerelease: true`, never pushed to Sparkle or Microsoft Store). Public **Recommended Releases** (`vX.Y.Z` tags) are promoted from commits that have survived real-rig use (~monthly ceiling when eligible work exists; crash/regression/lost-sound patches `vX.Y.Z+1` ship any day). Published `v*` tags and installers are immutable so rollback always works; release notes carry the two-line Gig Risk Header (`Touches audio engine: Yes/No` and `Safe to update mid-tour: Yes/No`), and song/rig JSON changes remain additive/backwards-readable so downgrading never strands a user's rigs.

## When changing this area

Use the narrowest existing real entry point to prove the contract. Extend the relevant CTest target when the fault can be controlled there. For shared instruments, check EP-B3 where applicable. For an app or release claim, identify the artifact, architecture, platform, profile and relevant hardware.

## Verification

Record which CTest modes and targets ran, then separately verify the shipped bundle or installer where the change affects it. Exercise fresh launch, reopen last song and orderly quit for a lifecycle change. Use a real audio device, MIDI controller, plug-in or update installation for claims that depend on them.

## Related contracts

[Application lifecycle](../host/application-lifecycle.md) · [Audio device session](../host/device-session.md) · [Render loop](../audio/render-loop.md) · [Generated assets](../platform/generated-assets.md)
