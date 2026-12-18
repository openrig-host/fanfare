#!/usr/bin/env bash
# Signs, notarizes, staples, and zips Fanfare.app on macOS for GitHub Releases.
# Uses Hardened Runtime + installer/macos/entitlements.plist (NO App Sandbox, so
# third-party VST3/VST2/CLAP/LV2/AU plugins and external paths work cleanly).
#
# One-time setup on your Mac Mini:
#   1. Xcode -> Settings -> Accounts -> Manage Certificates -> "+" -> Developer ID Application
#   2. xcrun notarytool store-credentials "fanfare-notary" \
#        --apple-id "YOUR_APPLE_ID" --team-id "YOUR_TEAM_ID" --password "xxxx-xxxx-xxxx-xxxx"
#
# Usage:
#   ./tools/sign_and_notarize_mac.sh [path/to/Fanfare.app] [version_label] [output.zip]
# Example:
#   ./tools/sign_and_notarize_mac.sh build-mac/Fanfare_artefacts/Release/Fanfare.app 2.0-pre

set -euo pipefail

REPO_ROOT="$(cd "$(dirname "$0")/.." && pwd)"
APP_PATH="${1:-$REPO_ROOT/build-mac/Fanfare_artefacts/Release/Fanfare.app}"
VERSION="${2:-2.0-pre}"
ENTITLEMENTS="$REPO_ROOT/installer/macos/entitlements.plist"
KEYCHAIN_PROFILE="${NOTARY_PROFILE:-fanfare-notary}"
OUT_ZIP="${3:-$REPO_ROOT/build-mac/Fanfare-v${VERSION}-macOS-Universal.zip}"

if [[ ! -d "$APP_PATH" ]]; then
  echo "ERROR: Fanfare.app not found at: $APP_PATH" >&2
  exit 1
fi
if [[ ! -f "$ENTITLEMENTS" ]]; then
  echo "ERROR: Missing entitlements file: $ENTITLEMENTS" >&2
  exit 1
fi

IDENTITY="${SIGN_IDENTITY:-}"
if [[ -z "$IDENTITY" ]]; then
  IDENTITY="$(security find-identity -v -p codesigning | awk -F'"' '/Developer ID Application:/ {print $2; exit}')"
fi
if [[ -z "$IDENTITY" ]]; then
  echo "ERROR: No 'Developer ID Application' certificate found in Keychain." >&2
  echo "Open Xcode -> Settings -> Accounts -> Manage Certificates -> '+' -> Developer ID Application." >&2
  exit 1
fi

echo "==> Signing identity : $IDENTITY"
echo "==> App bundle       : $APP_PATH"
echo "==> Entitlements     : $ENTITLEMENTS"
echo "==> Output zip       : $OUT_ZIP"

echo ""
echo "[1/5] Signing Fanfare.app with Hardened Runtime..."
SPARKLE="$APP_PATH/Contents/Frameworks/Sparkle.framework/Versions/B"
if [[ -d "$SPARKLE" ]]; then
  # Sign the nested code first and retain the upstream helpers' entitlements.
  for component in "$SPARKLE"/XPCServices/*.xpc "$SPARKLE/Autoupdate" \
                   "$SPARKLE/Updater.app" "$SPARKLE"; do
    codesign --force --options runtime --timestamp \
      --preserve-metadata=entitlements --sign "$IDENTITY" "$component"
  done
  codesign --force --options runtime --timestamp \
    --entitlements "$ENTITLEMENTS" --sign "$IDENTITY" "$APP_PATH"
else
  codesign --force --deep --options runtime --timestamp \
    --entitlements "$ENTITLEMENTS" --sign "$IDENTITY" "$APP_PATH"
fi

echo "[2/5] Verifying code signature..."
codesign --verify --deep --strict --verbose=2 "$APP_PATH"

echo "[3/5] Zipping for Apple notarization..."
TMP_DIR="$(mktemp -d)"
trap 'rm -rf "$TMP_DIR"' EXIT
TMP_ZIP="$TMP_DIR/Fanfare-notary-upload.zip"
ditto -c -k --keepParent "$APP_PATH" "$TMP_ZIP"

echo "[4/5] Submitting to Apple notarytool (usually 30-90 seconds)..."
if [[ -n "${APPLE_ID:-}" && -n "${APPLE_TEAM_ID:-}" && -n "${APPLE_APP_PASSWORD:-}" ]]; then
  xcrun notarytool submit "$TMP_ZIP" \
    --apple-id "$APPLE_ID" \
    --team-id "$APPLE_TEAM_ID" \
    --password "$APPLE_APP_PASSWORD" \
    --wait
else
  xcrun notarytool submit "$TMP_ZIP" \
    --keychain-profile "$KEYCHAIN_PROFILE" \
    --wait
fi

echo "[5/5] Stapling notarization ticket & building final zip..."
xcrun stapler staple "$APP_PATH"
xcrun stapler validate "$APP_PATH"
spctl --assess --type execute -vv "$APP_PATH" || true

mkdir -p "$(dirname "$OUT_ZIP")"
rm -f "$OUT_ZIP" "$TMP_ZIP"
ditto -c -k --keepParent "$APP_PATH" "$OUT_ZIP"

echo ""
echo "SUCCESS! Signed, notarized & stapled zip ready:"
ls -lh "$OUT_ZIP"
