# Desktop builds, verification and release artifacts

[Current internal contracts](../README.md) · Observed on `7cd24417`

What the automated targets exercise and what must be checked on a packaged app or real device.

## Owners and callers

The top-level CMake project builds the desktop app and `selftest` from shared production sources. The EP-B3 plug-in has a separate CMake project. The CI workflow verifies supported compilation lanes. The release runbooks define packaging and update checks for distributable artifacts.

## Observed contract

- The desktop app and `selftest` share a list of production source files (`FANFARE_COMMON_SOURCES`). CTest registers `selftest_unit`, `selftest_offline_render`, `pkcubed_piano_curve`, and (when Python is found) `audio_path_scan`. Those modes exercise selected engine and adapter paths; app startup, the audio device, and the packaged UI have their own entry points. [CMakeLists.txt](https://github.com/openrig-host/fanfare/blob/7cd24417/CMakeLists.txt) · [tools/scan_audio_path.py](https://github.com/openrig-host/fanfare/blob/7cd24417/tools/scan_audio_path.py) · [Source/Main.cpp](https://github.com/openrig-host/fanfare/blob/7cd24417/Source/Main.cpp)
- Linux CI (`build-linux`, added on `feat/linux-port`) configures with Ninja + GCC on `ubuntu-latest` after installing the JUCE Linux dev packages (ALSA, JACK, freetype + fontconfig, X11/Xext/Xrender/Xrandr/Xinerama/Xcursor/Xcomposite, GL/GLU, curl, SQLite3), builds `Fanfare`, `selftest` and `pkcubed_piano_test` with bounded parallelism (the large Fanfare translation units need ~1-1.5 GB each), and runs all four CTest targets headlessly. Linux artifacts are **not** uploaded or published to `nightly` in Phase 1; they join the rolling nightly only after real-hardware verification. Phase 1 Linux limitations (CLAP GUI embedding, embedded PDF viewer, stage hotspot, native-window plugin mirror, AppImage) are listed in [BUILDING.md](https://github.com/openrig-host/fanfare/blob/7cd24417/BUILDING.md). [Linux CI](https://github.com/openrig-host/fanfare/blob/7cd24417/.github/workflows/build.yml)
- Windows CI (`build-windows`) verifies bundled ASIO headers, builds Release `Fanfare` and `selftest` **with ASIO**, runs CTest, and uploads `Fanfare-Windows-x64` (`Fanfare.exe`). [Windows CI](https://github.com/openrig-host/fanfare/blob/7cd24417/.github/workflows/build.yml)
- macOS CI (`build-macos-arch` + `package-macos-universal`) builds `arm64` + runs CTest on pull requests (1 Mac runner, with `cancel-in-progress` for superseded PR commits), and builds both `arm64` and `x86_64`, merges a Universal `Fanfare.app`, signs and notarizes on `v*` tag pushes or manual dispatch, and uploads `Fanfare-macOS` on `trunk` / tag / dispatch runs. [macOS CI](https://github.com/openrig-host/fanfare/blob/7cd24417/.github/workflows/build.yml)
- Rolling Nightly (`publish-nightly`) runs on `push` to `trunk` whenever `build-windows` succeeds (`if: always() && needs.build-windows.result == 'success'`); the macOS zip is optional, a missing Mac build is flagged in the notes, and the `nightly` tag is force-moved to the built commit before notes are generated so `generate-notes` and the source archive track the real SHA. macOS per-arch jobs allow 120 minutes and keep per-arch app bundles for 5 days so `gh run rerun --failed` can re-merge them. The job is serialized under `concurrency: { group: publish-nightly, cancel-in-progress: true }` so Windows and macOS assets cannot interleave across commits, and updates the single `nightly` GitHub pre-release (`prerelease: true`). [Nightly publish](https://github.com/openrig-host/fanfare/blob/7cd24417/.github/workflows/build.yml)
- The standalone `Fanfare EP-B3` plug-in project (`plugin/CMakeLists.txt`, VST3/AU/Standalone) compiles the live `Source/Synth/` headers independently and registers its own `render` and `vst3_load` tests. [plugin/CMakeLists.txt](https://github.com/openrig-host/fanfare/blob/7cd24417/plugin/CMakeLists.txt)
- The macOS Sparkle release path prepares a universal app with release options, signs and packages it, then publishes and verifies its feed. Its initial smoke test exercises install, channel visibility, update and relaunch. Test the shipped artifact to establish those results. [tools/SPARKLE_RELEASE.md](https://github.com/openrig-host/fanfare/blob/7cd24417/tools/SPARKLE_RELEASE.md)
- Local pre-promotion QA runner (`tools/run_release_qa.py`): runs locally rather than on `windows-latest` because Tier 2 launches the real GUI app (`MainWindow`), opens overlays across 22 languages, and stands up its embedded web server (`--run-qa-suite=<report.json>` in `Source/Main.cpp`, `Source/MainComponent_QA.cpp`, `Source/QA/OfflineProbes.cpp`), requiring a desktop session rather than a headless hosted runner. Tier 1 runs CTest, Tier 2 runs offline DSP/MIDI/round-trip probes + 22-language UI sweep + live `/api/i18n` & `/api/status` probes, and Tier 3 verifies manuals, docs site i18n, and screenshots, writing `qa-report.json` and exiting non-zero on failure. [tools/run_release_qa.py](https://github.com/openrig-host/fanfare/blob/7cd24417/tools/run_release_qa.py)

## When changing this area

Use the narrowest existing real entry point to prove the contract. Extend the relevant CTest target when the fault can be controlled there. For shared instruments, check EP-B3 where applicable. For an app or release claim, identify the artifact, architecture, platform, profile and relevant hardware.

## Verification

Record which CTest modes and targets ran, then separately verify the shipped bundle or installer where the change affects it. Before promoting any `v*` Recommended Release tag, run `python tools/run_release_qa.py` locally against the promoted commit and attach the resulting `qa-report.json` to the GitHub Release as the verification receipt. Exercise fresh launch, reopen last song and orderly quit for a lifecycle change. Use a real audio device, MIDI controller, plug-in or update installation for claims that depend on them.

## Related contracts

[Release and channel policy](release-policy.md) · [Application lifecycle](../host/application-lifecycle.md) · [Audio device session](../host/device-session.md) · [Render loop](../audio/render-loop.md) · [Generated assets](../platform/generated-assets.md)
