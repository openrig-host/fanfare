#!/usr/bin/env python3
"""Prepare a notarized macOS ZIP and publish its signed Sparkle appcast."""
import argparse
import base64
from datetime import datetime, timezone
from email.utils import format_datetime
import hashlib
import json
from pathlib import Path
import plistlib
import re
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory
import xml.etree.ElementTree as ET

REPO = "openrig-host/fanfare"
BRANCH = "trunk"
FEED_PATH = "docs/appcast.xml"
FEED_URL = "https://openrig-host.github.io/fanfare/appcast.xml"
ACCOUNT = "fanfare-release"
BUNDLE_ID = "com.fanfare.app"
SPARKLE = "http://www.andymatuschak.org/xml-namespaces/sparkle"
ROOT = Path(__file__).resolve().parent.parent
ET.register_namespace("sparkle", SPARKLE)


def field(name):
    return f"{{{SPARKLE}}}{name}"


def run(*args, **kwargs):
    return subprocess.run(args, check=True, **kwargs)


def output(*args):
    return run(*args, stdout=subprocess.PIPE, text=True).stdout.strip()


def api(path, missing=False):
    result = subprocess.run(
        ["gh", "api", f"repos/{REPO}/{path}"], capture_output=True, text=True
    )
    if missing and result.returncode and "HTTP 404" in result.stderr:
        return None
    if result.returncode:
        raise ValueError(result.stderr.strip())
    return json.loads(result.stdout)


def sign(sdk, *args):
    return output(str(sdk / "bin/sign_update"), "--account", ACCOUNT, *args)


def read_feed(sdk, path):
    endpoint = f"contents/{FEED_PATH}?ref={BRANCH}"
    existing = api(endpoint, missing=True)
    if existing:
        path.write_bytes(base64.b64decode(existing["content"]))
        sign(sdk, "--verify", str(path))
        tree = ET.parse(path)
        channel = tree.find("channel")
        if tree.getroot().tag != "rss" or channel is None:
            raise ValueError("Expected a Sparkle RSS appcast")
        return channel, tree, existing["sha"]
    tree = ET.ElementTree(ET.Element("rss", {"version": "2.0"}))
    channel = ET.SubElement(tree.getroot(), "channel")
    ET.SubElement(channel, "title").text = "Fanfare Updates"
    ET.SubElement(channel, "link").text = FEED_URL
    ET.SubElement(channel, field("bundleIdentifier")).text = BUNDLE_ID
    return channel, tree, None


def next_number(channel):
    versions = [int(item.findtext(field("version"), "")) for item in channel.findall("item")]
    return max(versions, default=1999999) + 1


def add_item(channel, release, archive):
    number = release["number"]
    stream = release["channel"]
    if number < next_number(channel):
        raise ValueError("Build number already used. Either resume the same publication or rebuild with the next number.")
    # Keep one build per channel. No delta updates depend on earlier enclosures.
    for item in channel.findall("item"):
        if item.findtext(field("channel"), "stable") == stream:
            channel.remove(item)
    item = ET.SubElement(channel, "item")
    ET.SubElement(item, "title").text = f'Fanfare {release["version"]} ({number})'
    ET.SubElement(item, "pubDate").text = format_datetime(datetime.now(timezone.utc))
    ET.SubElement(item, field("version")).text = str(number)
    ET.SubElement(item, field("shortVersionString")).text = release["version"]
    ET.SubElement(item, field("minimumSystemVersion")).text = release["minimum_system"]
    if stream == "nightly":
        ET.SubElement(item, field("channel")).text = stream
    ET.SubElement(item, "enclosure", {
        "url": asset_url(release, archive),
        "length": str(archive.stat().st_size),
        "type": "application/octet-stream",
        field("edSignature"): release["signature"],
    })


def asset_url(release, archive):
    return f'https://github.com/{REPO}/releases/download/{release["tag"]}/{archive.name}'


def digest(path):
    value = hashlib.sha256()
    with path.open("rb") as file:
        for chunk in iter(lambda: file.read(1024 * 1024), b""):
            value.update(chunk)
    return value.hexdigest()


def prepare(args):
    if not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9._-]*", args.tag):
        raise ValueError("Use a release tag made of letters, numbers, periods, underscores and hyphens")
    app = args.app.resolve()
    with (app / "Contents/Info.plist").open("rb") as file:
        info = plistlib.load(file)
    key = output(str(args.sparkle / "bin/generate_keys"), "--account", ACCOUNT, "-p")
    expected = {"CFBundleIdentifier": BUNDLE_ID, "SUFeedURL": FEED_URL,
                "SURequireSignedFeed": True, "SUPublicEDKey": key}
    if not key or any(info.get(name) != value for name, value in expected.items()):
        raise ValueError("Build the release bundle with the production feed and the release public key")
    if app.name != "Fanfare.app" or not re.fullmatch(r"[1-9][0-9]*", info["CFBundleVersion"]):
        raise ValueError("Expected Fanfare.app with an integer CFBundleVersion")
    binary = app / "Contents/MacOS" / info["CFBundleExecutable"]
    run("lipo", "-verify_arch", "arm64", "x86_64", str(binary))
    commit = output("git", "-C", str(ROOT), "rev-parse", "HEAD")
    if info.get("FanfareSourceRevision") != commit:
        raise ValueError("Reconfigure and build from the commit being released")
    if output("git", "-C", str(ROOT), "status", "--porcelain", "--untracked-files=no"):
        raise ValueError("Prepare releases from a clean source checkout")
    args.output.mkdir()
    archive = args.output / f"Fanfare-{args.tag}-macOS-Universal.zip"
    with TemporaryDirectory() as staging:
        staged_app = Path(staging) / app.name
        run("ditto", str(app), str(staged_app))
        run(str(ROOT / "tools/sign_and_notarize_mac.sh"),
            str(staged_app), args.tag, str(archive.resolve()))
    signature = sign(args.sparkle, "-p", str(archive))
    sign(args.sparkle, "--verify", str(archive), signature)
    manifest = {
        "tag": args.tag, "channel": args.channel, "commit": commit,
        "number": int(info["CFBundleVersion"]), "version": info["CFBundleShortVersionString"],
        "minimum_system": info["LSMinimumSystemVersion"], "archive": archive.name,
        "sha256": digest(archive), "signature": signature,
    }
    (args.output / "release.json").write_text(json.dumps(manifest, indent=2) + "\n")
    print(f"Prepared {archive}. Review release.json before publishing.")


def publish_release(release, archive):
    tag = release["tag"]
    nightly = release["channel"] == "nightly"
    metadata = api(f"releases/tags/{tag}", missing=True)
    if metadata is None:
        # Include drafts when looking for a release left by an interrupted upload.
        drafts = output("gh", "release", "list", "--repo", REPO, "--limit", "100",
                        "--json", "tagName,isDraft")
        if any(row["tagName"] == tag and row["isDraft"] for row in json.loads(drafts)):
            raise ValueError(f"An unpublished draft for {tag} exists. Inspect it on GitHub before retrying.")
        # Require a fresh tag so GitHub cannot silently ignore the requested target commit.
        if api(f"git/ref/tags/{tag}", missing=True):
            raise ValueError(f"Tag {tag} already exists. Choose a new tag for this Sparkle release.")
        options = ["--prerelease"] if nightly else []
        run("gh", "release", "create", tag, str(archive), "--repo", REPO,
            "--target", release["commit"], "--title", tag, "--generate-notes", *options)
        metadata = api(f"releases/tags/{tag}")
    commit = api(f"commits/{tag}")
    if commit["sha"] != release["commit"] or metadata["prerelease"] != nightly or metadata["draft"]:
        raise ValueError(f"Existing release {tag} does not match the prepared release")
    expected_digest = "sha256:" + release["sha256"]
    if not any(asset["name"] == archive.name and asset["digest"] == expected_digest
               for asset in metadata["assets"]):
        raise ValueError(f"GitHub has no matching uploaded asset for {tag}")
    run("curl", "--fail", "--silent", "--show-error", "--location", "--head",
        "--retry", "5", "--retry-all-errors", "--output", "/dev/null",
        asset_url(release, archive))


def publish(args):
    release = json.loads((args.output / "release.json").read_text())
    archive = args.output / release["archive"]
    if digest(archive) != release["sha256"]:
        raise ValueError("Archive differs from the prepared release")
    sign(args.sparkle, "--verify", str(archive), release["signature"])
    if api(f'compare/{release["commit"]}...{BRANCH}')["status"] not in {"identical", "ahead"}:
        raise ValueError(f"Prepared commit must be on upstream {BRANCH}")
    with TemporaryDirectory() as staging:
        feed = Path(staging) / "appcast.xml"
        channel, tree, sha = read_feed(args.sparkle, feed)
        for item in channel.findall("item"):
            enclosure = item.find("enclosure")
            if enclosure is not None and enclosure.get("url") == asset_url(release, archive):
                if enclosure.get(field("edSignature")) != release["signature"]:
                    raise ValueError("Published appcast has a different signature for this asset")
                print(f"Already in the signed appcast. Check Pages at {FEED_URL}.")
                return
        add_item(channel, release, archive)
        ET.indent(tree)
        tree.write(feed, encoding="utf-8", xml_declaration=True)
        sign(args.sparkle, str(feed))
        sign(args.sparkle, "--verify", str(feed))
        publish_release(release, archive)
        payload = {"message": f'Publish Sparkle appcast for {release["tag"]}',
                   "branch": BRANCH, "content": base64.b64encode(feed.read_bytes()).decode("ascii")}
        if sha:
            payload["sha"] = sha
        run("gh", "api", "--method", "PUT", f"repos/{REPO}/contents/{FEED_PATH}",
            "--input", "-", input=json.dumps(payload), text=True, stdout=subprocess.DEVNULL)
    print(f"Published release and committed signed appcast. Check Pages at {FEED_URL}.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sparkle", type=Path, required=True, help="unpacked Sparkle SDK")
    commands = parser.add_subparsers(dest="action", required=True)
    commands.add_parser("next", help="print the next shared stable/nightly build number")
    prepare_parser = commands.add_parser("prepare", help="sign and notarize a local release archive")
    prepare_parser.add_argument("--app", type=Path, required=True)
    prepare_parser.add_argument("--tag", required=True)
    prepare_parser.add_argument("--channel", choices=("stable", "nightly"), required=True)
    prepare_parser.add_argument("output", type=Path, help="new release staging directory")
    publish_parser = commands.add_parser("publish", help="publish a prepared release and update Pages")
    publish_parser.add_argument("output", type=Path, help="prepared release staging directory")
    args = parser.parse_args()
    args.sparkle = args.sparkle.resolve()
    if args.action == "next":
        with TemporaryDirectory() as staging:
            channel, _, _ = read_feed(args.sparkle, Path(staging) / "appcast.xml")
            print(next_number(channel))
    elif args.action == "prepare":
        prepare(args)
    else:
        publish(args)


if __name__ == "__main__":
    try:
        main()
    except (ValueError, OSError, subprocess.CalledProcessError) as error:
        sys.exit(str(error))
