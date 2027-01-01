# Releasing Fanfare

Recipe for cutting a release by hand, written so any engineer or LLM can follow it without Antigravity. Companion docs: [BUILDING.md](BUILDING.md) (toolchain details) and [installer/STORE_SUBMISSION.md](installer/STORE_SUBMISSION.md) (Partner Center).

Items marked **[CONFIRM]** were inferred from the repo, not verified against the maintainer's real habits. Fix them in this file once confirmed.

## Deliverables

| # | Deliverable | Built by | Goes to GitHub Release? |
|---|---|---|---|
| 1 | Standalone `Fanfare.exe` | Local Windows build | Yes |
| 2 | `Fanfare-<X.Y.Z>-x64.msi` | `tools/build_installers.ps1` | Yes |
| 3 | `Fanfare-<X.Y.Z>-x64.msix` | `tools/build_installers.ps1` | **No.** Microsoft Store only |
| 4 | Manual and site updates (`docs/manual.html` → also uploaded as `Fanfare-v<X.Y>-Manual.html`) | Hand-edit `docs/` | **Yes** (Pages + Release) |
| 5 | Portable zip `Fanfare-v<X.Y>-win64-full.zip` | `tools/build_installers.ps1` | Yes |
| 6 | Checksums `SHA256SUMS.txt` | `Get-FileHash -Algorithm SHA256` | Yes |
| 7 | Release notes | Hand-written | Body of the GitHub Release |
| 8 | `Fanfare-v<X.Y>-macOS-Universal.zip` | Local notarized Mac build or CI | Yes, uploaded to Release |

## Version naming

Follow semantic versioning per [release-policy.md](Source/docs/specs/current/platform/release-policy.md) — feature promotions bump minor (`v2.1.0`, `v2.2.0`), fixes bump patch (`v2.1.1`). Keep all forms in sync:

| Form | Example | Used in |
|---|---|---|
| Git tag & release title | `v2.1.0` | immutable `refs/tags/v*` tag, GitHub Release title, manual |
| Project version `X.Y.Z` | `2.1.0` | `project(Fanfare VERSION ...)` in `CMakeLists.txt`, exe VERSIONINFO, mac bundle |
| Installer version | `2.1.0` | `-Version` for the installer script: MSI `2.1.0`, MSIX `2.1.0.0` |

## 0. Prerequisites (Windows machine)

- Visual Studio 2022 or 2026 with the Desktop development with C++ workload.
- CMake 3.15+ on PATH.
- JUCE **8.0.12** (not 9) at `C:\JUCE`. ASIO headers must exist in `C:\JUCE\modules\juce_audio_devices\native\asio\`. CMake enables ASIO automatically when they are present.
- Windows SDK (for `makeappx.exe`, and `signtool.exe` if signing).
- Internet on first run: the installer script downloads portable WiX 3.14 into `installer/.tools/wix314`, and CMake fetches the CLAP headers.
- Official Windows release builds include `Source/FeedbackSecret_local.h` (gitignored). Without it, the release binary has the feedback client disabled.
- Optional: an Authenticode cert for signing (see step 3).
- Always close any running `Fanfare.exe` before building. The linker fails otherwise (LNK1104).

## 1. Pre-flight

1. Be on `trunk` with a clean tree: `git status`, `git pull`.
2. Bump `project(Fanfare VERSION X.Y.Z ...)` in `CMakeLists.txt` and `OPENRIG_VERSION_*` in `Source/Version.h`.
3. **Standing rule:** Update the in-app **What's New** list (`kItems` in `Source/StartupWelcomeModal.h`) to match the new version.
4. Update `ROADMAP.md`: move shipped items to Done.
5. Do the doc edits from step 5 now, so the source zip contains them.
6. Commit: `release: v1.88 (1.8.80) -- <short summary>`.

## 2. Build `Fanfare.exe`

```powershell
cmake -S . -B build-win -G "Visual Studio 18 2026" -A x64 -DJUCE_ROOT=C:/JUCE
cmake --build build-win --config Release --target Fanfare selftest
ctest --test-dir build-win -C Release --output-on-failure
```

Use `"Visual Studio 17 2022"` on VS 2022. The `build-win` folder is already configured with VS 2026 and x64. Do not proceed if ctest fails.

Output: `build-win\Fanfare_artefacts\Release\Fanfare.exe`. Copy it to the repo root as `Fanfare.exe`. The installer script expects it there by default, and `*.exe` is gitignored so it won't be committed.

Smoke test: launch it, confirm the About/version text matches, confirm the audio device list shows ASIO.

Before promoting any `v*` Recommended Release tag, run the local 3-tier QA suite and attach the resulting `qa-report.json` to the GitHub Release as the verification receipt:

```powershell
python tools/run_release_qa.py
```

## 3. Build MSI and MSIX

```powershell
powershell -ExecutionPolicy Bypass -File tools\build_installers.ps1 `
    -Version 1.88.0 -DisplayVersion 1.88 -PublishToDocs
```

- Output lands in `installer\output\`: `Fanfare-1.88.0-x64.msi` and `.msix`.
- `-PublishToDocs` also copies the MSI to `docs\downloads\`. Never overwrite an existing versioned file there.
- The defaults already carry the Store identity (`Opencore-Fanfare.FanfareLive`). To change it, pass `-StoreIdentityName`, `-StorePublisher` and `-StorePublisherDisplayName`.
- `-Format Msi` or `-Format Msix` builds just one of them.
- Signing: GitHub Release `.exe` and `.msi` builds are unsigned. If you ever need to sign them, pass `-CertThumbprint <sha1>` or `-PfxPath ... -PfxPassword ...` (required by Partner Center for external "EXE or MSI" slots). An MSIX uploaded to Partner Center does not need local signing because Microsoft signs it.
- The MSI uses a fixed UpgradeCode (`9B4E73D1-...`) for in-place upgrades. Never change it.

Verify: install the MSI over the previous version and check it upgrades cleanly (no duplicate Add/Remove entry).

## 4. Microsoft Store (MSIX, not uploaded to GitHub)

Follow Option A in [installer/STORE_SUBMISSION.md](installer/STORE_SUBMISSION.md): upload the `.msix` in Partner Center under Packages. The `runFullTrust` justification text is in that doc. Keep the `.msix` out of the GitHub release.

## 5. Docs and manual updates

Edit under `docs/`. GitHub Pages serves this folder.

- `docs/manual.html`: add or update sections for new features and bump the version strings. They are currently stale and inconsistent (title says v1.82, header says v1.811). Check `<title>`, the `og:title`, the `<h1 id="logo">` and the table of contents.
- `docs/index.html`: update the version text and download links. Link to the new `docs/downloads/Fanfare-<X.Y.Z>-x64.msi`.
- New screenshots go in `docs/` as `fanfare_v1_<NN>_console.jpg`.
- `docs/llms.txt` and `docs/sitemap.xml`: update if pages or features were added.
- `docs/blog/`: optional post, named `YYYY-MM-DD-slug.html`, plus an entry in `docs/blog/index.html`.
- `GETTING_STARTED.md`: touch only if install steps changed.

## 6. Portable distribution zip

`tools/build_installers.ps1` automatically builds `installer\output\Fanfare-v<X.Y>-win64-full.zip` in step 3 (containing `Fanfare.exe` plus the bundled presets, sysex banks, and demo strips). No manual zip step is needed. GitHub automatically generates source tarballs/zips from the git tag.

## 7. Release notes vs. Changelog

Keep **[CHANGELOG.md](CHANGELOG.md)** (the detailed technical ledger) separate from **[RELEASE_NOTES.md](RELEASE_NOTES.md)** (the musician-facing GitHub Release body):

- Update `CHANGELOG.md` with engineering/subsystem bullets as usual.
- Add a new top section in `RELEASE_NOTES.md` (and paste that section as the GitHub Release body). Start every Recommended Release (`vX.Y.Z`) with the mandatory **Gig Risk Header** from [release-policy.md](Source/docs/specs/current/platform/release-policy.md), and write bullets as **active solutions and fixes** (*"Fanfare no longer..."* / *"Switching songs now..."*) rather than dry internal diff summaries:

```markdown
# Fanfare v2.1.0

Promoted from Nightly <short-sha>
Touches audio engine: Yes (<concrete subsystems>) | No (<concrete subsystems>)
Safe to update mid-tour: Yes | No

One-paragraph stage summary.

## What's Fixed & Improved on Stage
- **<Problem solved or capability unlocked>:** ...

## Downloads
- Windows installer: Fanfare-2.1.0-x64.msi
- Windows portable: Fanfare.exe / Fanfare-v2.1.0-win64-full.zip
- macOS (Universal, Apple Silicon + Intel, signed & notarized): Fanfare-v2.1.0-macOS-Universal.zip
- Microsoft Store: https://apps.microsoft.com/detail/9mw95413hg69

Known issues / upgrade notes.
```

Source the bullets from `git log <previous-tag>..HEAD --oneline` and the ROADMAP Done list. Credit contributors by name (merged PRs).

## 8. Tag, push, create the GitHub release

```powershell
git tag v2.1.0
git push origin trunk --tags
```

Pushing to `trunk` triggers CI (`build-windows` with bundled JUCE 8.0.12 ASIO headers + `build-macos-arch` / `package-macos-universal`) and updates the rolling `nightly` pre-release. Pushing a `v*` tag builds, signs, and notarizes the Universal macOS bundle as well. Published `v*` tags are immutable via GitHub Tag Rulesets.

Create the release (web UI at https://github.com/openrig-host/fanfare/releases/new, or `gh release create v2.1.0`). Generate `SHA256SUMS.txt` for every uploaded binary first:

```powershell
$assets = @(
    "Fanfare.exe",
    "installer\output\Fanfare-2.1.0-x64.msi",
    "installer\output\Fanfare-v2.1.0-win64-full.zip",
    "build-mac\Fanfare-v2.1.0-macOS-Universal.zip"
) | Where-Object { Test-Path $_ }
$assets | ForEach-Object {
    $h = (Get-FileHash -Path $_ -Algorithm SHA256).Hash.ToLower()
    "$h  $(Split-Path $_ -Leaf)"
} | Set-Content -Path "installer\output\SHA256SUMS.txt" -Encoding ascii
```

Attach:

1. `Fanfare.exe`
2. `installer\output\Fanfare-2.1.0-x64.msi`
3. `installer\output\Fanfare-v2.1.0-win64-full.zip`
4. `Fanfare-v2.1.0-Manual.html` (copy of `docs\manual.html`)
5. `installer\output\SHA256SUMS.txt`
6. `qa-report.json` (from `python tools/run_release_qa.py`)

Do **not** attach the `.msix`, `.msixupload`, `.appxsym` or `.pdb`.

## 9. Add the macOS build

1. In GitHub, open Actions, then the "Build Fanfare (Windows & macOS)" run for the `v*` tag, and download the signed & notarized `Fanfare-macOS` artifact (`Fanfare-macOS-Universal.zip`).
2. Rename it to `Fanfare-v2.1.0-macOS-Universal.zip` and include it in `SHA256SUMS.txt`.
3. Upload it to the release and update the macOS Sparkle appcast per [tools/SPARKLE_RELEASE.md](tools/SPARKLE_RELEASE.md).

## 10. Post-release checklist

- [ ] Release page shows all expected assets (exe, msi, portable zip, manual html, mac zip, `SHA256SUMS.txt`) and no msix.
- [ ] MSI download URL on GitHub Pages returns 200 with no redirect.
- [ ] Fresh install of the MSI launches and shows the right version.
- [ ] MSIX submitted in Partner Center.
- [ ] Manual, index and ROADMAP show the new version.
- [ ] `git tag` and `CMakeLists.txt` versions agree.

## Known gaps

- `tools/update_release_assets.py` and `tools/publish_release_161.py` hardcode old 1.60 and 1.61 filenames and tokens. They're historical one-offs. Don't use them without rewriting.
- No script automates steps 5 to 9. Candidates: a `tools/release.ps1` that runs steps 2, 3 and 6 and prints the `gh release create` command.
