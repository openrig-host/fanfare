#!/usr/bin/env python3
"""Stage a disposable pair of Fanfare builds and a signed loopback appcast."""
import argparse
import json
import plistlib
import shutil
import subprocess
from pathlib import Path
from urllib.parse import urlsplit
from xml.etree import ElementTree as ET


def stage(app, destination, profile, version, build, entitlements):
    subprocess.run(["ditto", str(app), str(destination)], check=True)
    path = destination / "Contents/Info.plist"
    with path.open("rb") as file:
        info = plistlib.load(file)
    info["CFBundleShortVersionString"] = version
    info["CFBundleVersion"] = build
    info["LSEnvironment"] = {"HOME": str(profile), "CFFIXED_USER_HOME": str(profile)}
    with path.open("wb") as file:
        plistlib.dump(info, file)
    subprocess.run(["codesign", "--force", "--sign", "-", "--entitlements",
                    str(entitlements), str(destination)], check=True)
    subprocess.run(["codesign", "--verify", "--deep", "--strict", str(destination)], check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("app", type=Path)
    parser.add_argument("sparkle", type=Path, help="extracted Sparkle distribution")
    parser.add_argument("key", type=Path, help="private test key file")
    parser.add_argument("output", type=Path, help="new, disposable demo directory")
    parser.add_argument("--song", type=Path, help="saved song to copy to the demo profile")
    args = parser.parse_args()
    with (args.app / "Contents/Info.plist").open("rb") as file:
        info = plistlib.load(file)
    if info["CFBundleIdentifier"] != "com.fanfare.app.sparkle-demo":
        parser.error("use a Fanfare build configured with FANFARE_SPARKLE_DEMO")

    output = args.output.resolve()
    output.mkdir(parents=True)
    install = output / "install"
    update = output / "update"
    feed = output / "feed"
    profile = output / "profile"
    settings = profile / "Library/Fanfare"
    for folder in (install, update, feed, settings, profile / "Library/Caches/com.juce.locks"):
        folder.mkdir(parents=True)
    (profile / ".fanfare-sparkle-demo-profile").touch()
    preferences = {"webRemoteBindScope": "off", "reopenLastSong": bool(args.song),
                   "showWelcomeOnStartup": False}
    if args.song:
        copy = settings / args.song.name
        shutil.copy2(args.song, copy)
        preferences["lastSongPath"] = str(copy)
    (settings / "ui_settings.json").write_text(json.dumps(preferences))

    entitlements = Path(__file__).resolve().parents[1] / "installer/macos/entitlements.plist"
    installed_app = install / "Fanfare.app"
    update_app = update / "Fanfare.app"
    stage(args.app, installed_app, profile, "1.89.0", "1890001", entitlements)
    stage(args.app, update_app, profile, "1.89.1", "1890002", entitlements)
    archive = feed / "Fanfare-test-update.zip"
    subprocess.run(["ditto", "-c", "-k", "--sequesterRsrc", "--keepParent",
                    str(update_app), str(archive)], check=True)
    signature = subprocess.check_output([
        str(args.sparkle / "bin/sign_update"), "-f", str(args.key), "-p", str(archive)
    ], text=True).strip()
    namespace = "http://www.andymatuschak.org/xml-namespaces/sparkle"
    ET.register_namespace("sparkle", namespace)
    rss = ET.Element("rss", version="2.0")
    channel = ET.SubElement(rss, "channel")
    ET.SubElement(channel, "title").text = "Fanfare local test updates"
    item = ET.SubElement(channel, "item")
    ET.SubElement(item, "title").text = "Fanfare Sparkle test update"
    ET.SubElement(item, "description").text = "Local update demo from build 1890001 to 1890002."
    ET.SubElement(item, f"{{{namespace}}}version").text = "1890002"
    ET.SubElement(item, f"{{{namespace}}}shortVersionString").text = "1.89.1"
    feed_url = info["SUFeedURL"]
    ET.SubElement(item, "enclosure", {
        "url": feed_url.rsplit("/", 1)[0] + "/" + archive.name,
        "type": "application/octet-stream",
        "length": str(archive.stat().st_size),
        f"{{{namespace}}}edSignature": signature,
    })
    ET.ElementTree(rss).write(feed / "appcast.xml", encoding="utf-8", xml_declaration=True)
    port = urlsplit(feed_url).port
    launcher = output / "Start Sparkle Demo.command"
    launcher.write_text(f"""#!/bin/zsh
set -e
cd -- "$(dirname -- "$0")"
python3 -m http.server {port} --bind 127.0.0.1 --directory feed &
server=$!
trap 'kill "$server" 2>/dev/null || true' EXIT
for attempt in {{1..20}}; do
    if curl --fail --silent http://localhost:{port}/appcast.xml >/dev/null; then
        break
    fi
    kill -0 "$server"
    sleep 0.2
done
open -n install/Fanfare.app
wait "$server"
""")
    launcher.chmod(0o755)
    print(launcher)


if __name__ == "__main__":
    main()
