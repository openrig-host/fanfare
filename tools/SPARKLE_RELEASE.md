# Publish macOS updates with Sparkle

Mac users install the first Sparkle-enabled Fanfare once, then use **Tools > Check for Updates…**. **Tools > Receive nightly builds** opts them into previews. Both channels use the signed ZIPs and GitHub Pages site Fanfare already has.

## Give these steps to the release agent

Work on Dave's release Mac, in a clean checkout of `openrig-host/fanfare` on `trunk` after this change is merged. Run the local preparation steps first. Ask Dave before publishing a release or committing its appcast.

### 1. Set up the release Mac once

Use the existing Universal build toolchain from [BUILDING.md](../BUILDING.md), plus `gh` and Python 3.9 or newer. Run `gh auth status` and confirm the signed-in account can create releases and write `docs/appcast.xml` on `trunk`. GitHub Pages must deploy from `trunk` and `/docs`; leave its current settings in place.

Confirm an Apple **Developer ID Application** certificate and the existing `fanfare-notary` Keychain profile are available. If they're missing, use the setup comments at the top of [the notarization script](sign_and_notarize_mac.sh). If there are multiple certificates, set `SIGN_IDENTITY` to the certificate already used for Fanfare releases.

Download the [Sparkle 2.10.1 SDK](https://github.com/sparkle-project/Sparkle/releases/tag/2.10.1) and create Fanfare's Sparkle signing key in Keychain:

```bash
export SPARKLE="$HOME/.local/share/fanfare/Sparkle-2.10.1"
mkdir -p "$SPARKLE"
SDK_TARBALL="$(mktemp)"
curl --fail --location --output "$SDK_TARBALL" \
  https://github.com/sparkle-project/Sparkle/releases/download/2.10.1/Sparkle-2.10.1.tar.xz
printf '%s  %s\n' \
  1a856d2a9edb8e628de88121d7be04cf0e2167f8641650b78fca00b14244cf27 "$SDK_TARBALL" | \
  shasum -a 256 --check
tar -xJf "$SDK_TARBALL" -C "$SPARKLE"
rm "$SDK_TARBALL"
"$SPARKLE/bin/generate_keys" --account fanfare-release
```

Stop if any command fails. Have Dave back up the Sparkle private key in an encrypted location he controls using [Sparkle's key export instructions](https://sparkle-project.org/documentation/#3-set-up-signing). Only the public key is passed to CMake. The release agent uses Keychain directly for signing, so credentials stay out of repository files and GitHub Actions.

### 2. Prepare a release or nightly

Run the following in Bash from the checkout. Use a normal clone whose origin is `openrig-host/fanfare`. It uses one increasing build number across both channels, so run one publication at a time. Use a new tag each time. Tags for nightly builds can use the UTC date and short source commit.

```bash
export SPARKLE="$HOME/.local/share/fanfare/Sparkle-2.10.1"

prepare_fanfare() (
  set -euo pipefail
  channel="$1"
  tag="$2"
  git switch trunk
  git pull --ff-only
  number="$(python3 tools/publish_sparkle_release.py --sparkle "$SPARKLE" next)"
  number="${3:-$number}"
  public_key="$("$SPARKLE/bin/generate_keys" --account fanfare-release -p)"
  staging_tmp="${TMPDIR:-/tmp}"
  build="$(mktemp -d "${staging_tmp%/}/fanfare-sparkle-build.XXXXXXXX")"
  cmake -S . -B "$build" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release -DJUCE_ROOT="$HOME/JUCE" \
    -DFANFARE_MAC_UNIVERSAL=ON -DFANFARE_SPARKLE_RELEASE=ON \
    -DFANFARE_SPARKLE_FRAMEWORK="$SPARKLE/Sparkle.framework" \
    -DFANFARE_SPARKLE_FEED=https://openrig-host.github.io/fanfare/appcast.xml \
    -DFANFARE_SPARKLE_PUBLIC_KEY="$public_key" \
    -DFANFARE_SPARKLE_BUILD_NUMBER="$number"
  cmake --build "$build" --target Fanfare selftest --parallel
  ctest --test-dir "$build" --output-on-failure
  mkdir -p "$HOME/fanfare-release-staging"
  python3 tools/publish_sparkle_release.py --sparkle "$SPARKLE" prepare \
    --app "$build/Fanfare_artefacts/Release/Fanfare.app" \
    --channel "$channel" --tag "$tag" "$HOME/fanfare-release-staging/$tag"
)
```

For a nightly, use these commands after updating `trunk`:

```bash
tag="mac-nightly-$(date -u +%Y%m%d)-$(git rev-parse --short HEAD)"
prepare_fanfare nightly "$tag"
```

For a stable release, set `tag` to the new public release tag Dave has chosen and run `prepare_fanfare stable "$tag"`. The preparation step signs and notarizes the Universal app, staples the ticket, then signs the ZIP with Sparkle. Launch the prepared app from the ZIP, reopen a saved song, and review the staged `release.json` before publishing.

### 3. Publish and verify

For today's approved `tag`, execute from the same checkout:

```bash
python3 tools/publish_sparkle_release.py --sparkle "$SPARKLE" publish \
  "$HOME/fanfare-release-staging/$tag"
```

The script uploads the ZIP to GitHub Releases, verifies that it is publicly downloadable, then signs and commits the appcast. Nightlies are GitHub prereleases. The feed has the latest stable and the latest nightly. Complete any Windows assets for a stable release through the existing Windows release process. After Pages reports a successful deployment, verify the deployed feed:

```bash
check="$(mktemp -d)"
curl --fail --location \
  https://openrig-host.github.io/fanfare/appcast.xml -o "$check/appcast.xml"
"$SPARKLE/bin/sign_update" --account fanfare-release --verify "$check/appcast.xml"
grep -F "/releases/download/$tag/" "$check/appcast.xml"
```

If the ZIP published and the appcast step failed, rerun `publish` using the same staging directory. Keep the staged files and report the exact error if retry still fails. The script checks the existing artifact before uploading the feed. Users who already installed a newer nightly stay on it until a later stable build is available or they explicitly reinstall a stable ZIP.

### First release smoke test

1. Prepare two signed nightlies before publishing. Keep **A** as a local ZIP and publish only **B**.

   ```bash
   number="$(python3 tools/publish_sparkle_release.py --sparkle "$SPARKLE" next)"
   tag_a="mac-sparkle-test-$number"
   tag_b="mac-nightly-$((number + 1))"
   prepare_fanfare nightly "$tag_a" "$number"
   prepare_fanfare nightly "$tag_b" "$((number + 1))"
   tag="$tag_b"
   ```
2. Publish **B** as a nightly with Dave's approval. Wait for Pages and verify the feed. On a test Mac, install **A** in a writable Applications folder. Check for updates with nightlies off and confirm **B** is absent. Enable nightlies and check again. Install **B**, relaunch, reopen a saved song, and confirm the installed build number matches **B**.
3. Prepare and publish the first stable build with a higher number using the stable channel. Test on **B** with nightlies off. On the GitHub release page, tell users of older builds to download this first Sparkle-enabled build once.
4. To ship more nightlies, repeat the same prepare and publish commands on the release Mac using a fresh tag. A scheduled release-Mac job can use these commands after the first live test and explicit approval to publish unattended. It needs the signing Keychain unlocked and a GitHub login that can publish releases and trigger Pages deployments.
