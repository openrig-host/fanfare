#!/usr/bin/env python3
"""Scrape the S-Group Roland archive (S50 + S550) into a machine readable index.

Output: tools/sgroup/sgroup_disks.json

For every RSB library set the archive publishes one ZIP per original floppy disk
(each ZIP holds a single 720 KB `.OUT` sector dump). The archive's own
`ReadMes/rsblst.txt` supplies the human readable disk titles and the patch list
(`P1..P16`) of every disk, so the two sources are merged here.

Nothing is redistributed: only URLs, sizes and checksums are recorded, exactly
as the sound-library downloader needs them.

Usage:
    python scrape.py [--no-hash] [--delay 1.0] [--out sgroup_disks.json]
"""

import argparse
import datetime
import hashlib
import json
import os
import re
import ssl
import sys
import time
import urllib.error
import urllib.request

BASE = "https://www.sgroup.ca/archive/samples/Roland/"
SET_IDS = ("S50", "S550")
USER_AGENT = "FanfareSoundLibraryScraper/1.0 (+https://github.com/fanfare-audio)"

HREF = re.compile(r'href="([^"]+)"')

# rsblst.txt is a plain-text catalogue. S-50 disks list patches as `P1..P16`,
# S-550 disks as `I11..I28` (bank letter + program), and both wrap titles.
SET_HEADING = re.compile(r"^(RSB-\d+)\s+(.+)$")
DISK_HEADING = re.compile(r"^DISK\s*#\s*(\d+)\s*:?\s*(.*)$", re.IGNORECASE)
DISK_FILENAME = re.compile(r"RSB[_ ]?\d+[_ ]\d+\s*\.\s*ZIP", re.IGNORECASE)
PATCH_LINE = re.compile(r"^([PI]\d+)[\s\t]+(.+?)\s*$", re.IGNORECASE)


def fetch(url, retries=4, delay=1.0):
    ctx = ssl.create_default_context()
    last = None
    for attempt in range(retries):
        try:
            req = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
            with urllib.request.urlopen(req, context=ctx, timeout=60) as response:
                return response.read()
        except (urllib.error.URLError, urllib.error.HTTPError, TimeoutError) as exc:
            last = exc
            time.sleep(delay * (attempt + 1) * 2)
    raise RuntimeError(f"failed to fetch {url}: {last}")


def head_size(url):
    req = urllib.request.Request(url, headers={"User-Agent": USER_AGENT}, method="HEAD")
    with urllib.request.urlopen(req, timeout=60) as response:
        return int(response.headers.get("Content-Length", "0"))


def stream_sha256(url):
    digest = hashlib.sha256()
    total = 0
    req = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
    with urllib.request.urlopen(req, timeout=120) as response:
        while True:
            chunk = response.read(1 << 16)
            if not chunk:
                break
            digest.update(chunk)
            total += len(chunk)
    return digest.hexdigest(), total


def clean_title(text):
    """Strip the ZIP filename and normalise the tabs the readme uses as columns."""
    return re.sub(r"\s+", " ", DISK_FILENAME.sub("", text)).strip()


def parse_readme(text):
    """Return {set_id: {'title': str, 'disks': {index: {'title':..,'patches':[(slot,name)]}}}}."""
    catalog = {}
    current_set = None
    current_disk = None
    pending_title = None

    for raw in text.splitlines():
        line = raw.rstrip()
        if not line.strip():
            continue

        stripped = line.strip()

        is_patch = PATCH_LINE.match(stripped) is not None
        is_disk = DISK_HEADING.match(stripped) is not None
        is_set = SET_HEADING.match(stripped) is not None and "DISK" not in stripped.upper()

        # A disk heading may wrap over two lines before the ZIP name appears.
        if pending_title is not None and not is_patch and not is_disk and not is_set:
            cleaned = clean_title(stripped)
            if cleaned:
                current_disk["title"] = (current_disk["title"] + " " + cleaned).strip()
            pending_title = None
            continue

        pending_title = None

        if is_set:
            m = SET_HEADING.match(stripped)
            current_set = m.group(1).upper()
            catalog[current_set] = {"title": m.group(2).strip(), "disks": {}}
            current_disk = None
            continue

        if is_disk and current_set is not None:
            m = DISK_HEADING.match(stripped)
            index = int(m.group(1))
            title = clean_title(m.group(2))
            current_disk = {"title": title, "patches": []}
            catalog[current_set]["disks"][index] = current_disk
            # The title continues on the next line when no ZIP name was on this one.
            if not DISK_FILENAME.search(m.group(2)):
                pending_title = True
            continue

        if is_patch and current_disk is not None:
            m = PATCH_LINE.match(stripped)
            name = m.group(2).strip().strip("$").strip()
            if name and not DISK_FILENAME.search(name):
                current_disk["patches"].append([m.group(1), name])
            continue

    return catalog


def scrape_set(set_id, delay):
    listing = fetch(BASE + set_id + "/").decode("latin-1")
    set_dirs = sorted({h.strip("/") for h in HREF.findall(listing) if re.fullmatch(r"RSB-?\d+/?", h)})
    out = []
    for set_dir in set_dirs:
        set_url = f"{BASE}{set_id}/{set_dir}/"
        page = fetch(set_url).decode("latin-1")
        zips = sorted({h for h in HREF.findall(page) if h.lower().endswith(".zip")})
        out.append({"id": set_dir, "url": set_url, "zips": zips})
        time.sleep(delay)
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--delay", type=float, default=1.0)
    ap.add_argument("--no-hash", action="store_true")
    ap.add_argument("--out", default=os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                                  "sgroup_disks.json"))
    ap.add_argument("--refresh-titles", action="store_true",
                    help="re-read rsblst.txt and re-apply disk titles/patch lists to "
                         "an existing index without downloading the disks again")
    args = ap.parse_args()

    readme_url = f"{BASE}ReadMes/rsblst.txt"
    print(f"reading catalogue {readme_url}", flush=True)
    catalog = parse_readme(fetch(readme_url).decode("latin-1"))
    print(f"catalogue: {len(catalog)} sets, "
          f"{sum(len(s['disks']) for s in catalog.values())} disks, "
          f"{sum(len(d['patches']) for s in catalog.values() for d in s['disks'].values())} patches",
          flush=True)

    if args.refresh_titles:
        with open(args.out, encoding="utf-8") as handle:
            existing = json.load(handle)
        applied = 0
        for library_set in existing["sets"]:
            meta = catalog.get(library_set["id"].upper())
            if meta is None:
                continue
            for disk in library_set["disks"]:
                disk_meta = meta["disks"].get(disk["index"])
                if disk_meta is None:
                    continue
                disk["title"] = clean_title(disk_meta["title"]) or clean_title(disk["title"])
                disk["patches"] = [{"slot": slot, "name": name}
                                   for slot, name in disk_meta["patches"]]
                applied += 1
        existing["patch_count"] = sum(len(d["patches"]) for s in existing["sets"]
                                      for d in s["disks"])
        with open(args.out, "w", encoding="utf-8", newline="\n") as handle:
            json.dump(existing, handle, indent=1, ensure_ascii=False)
            handle.write("\n")
        print(f"refreshed titles on {applied} disks, "
              f"{existing['patch_count']} patches", flush=True)
        return 0

    result = {
        "source": "Roland Sampler Users' Group archive (sgroup.ca)",
        "source_url": BASE,
        "catalog_url": readme_url,
        "license": "Historical user-group archive: free-to-use downloads hosted by sgroup.ca. "
                   "Fanfare links rather than redistributes.",
        "scraped_at": datetime.datetime.now(datetime.timezone.utc)
                              .strftime("%Y-%m-%dT%H:%M:%SZ"),
        "sets": [],
    }

    total_disks = 0
    for set_id in SET_IDS:
        print(f"== {set_id}", flush=True)
        sets = scrape_set(set_id, args.delay)
        for entry in sets:
            meta = catalog.get(entry["id"].upper(), {"title": "", "disks": {}})
            disks = []
            for zip_name in entry["zips"]:
                m = re.match(r"(\d+)_(\d+)\.zip$", zip_name, re.IGNORECASE)
                if not m:
                    continue  # RSB_501_10.zip style duplicates / whole-set archives
                index = int(m.group(2))
                url = f"{entry['url']}{zip_name}"
                disk_meta = meta["disks"].get(index, {"title": "", "patches": []})
                record = {
                    "index": index,
                    "title": disk_meta["title"] or f"Disk {index}",
                    "zip": zip_name,
                    "url": url,
                    "bytes": 0,
                    "sha256": "",
                    "patches": [{"slot": slot, "name": name}
                                for slot, name in disk_meta["patches"]],
                }
                try:
                    if args.no_hash:
                        record["bytes"] = head_size(url)
                    else:
                        record["sha256"], record["bytes"] = stream_sha256(url)
                except Exception as exc:  # noqa: BLE001 - report and keep going
                    print(f"   !! {zip_name}: {exc}", flush=True)
                    time.sleep(args.delay * 3)
                print(f"   {entry['id']} disk {index:>2} {disk_meta['title'][:44]:<44} "
                      f"{record['bytes']:>8} B  {len(record['patches'])} patches", flush=True)
                disks.append(record)
                total_disks += 1
                time.sleep(args.delay)
            result["sets"].append({
                "id": entry["id"],
                "series": set_id,
                "title": meta["title"],
                "url": entry["url"],
                "disks": disks,
            })

    result["disk_count"] = total_disks
    result["patch_count"] = sum(len(d["patches"]) for s in result["sets"] for d in s["disks"])

    with open(args.out, "w", encoding="utf-8", newline="\n") as handle:
        json.dump(result, handle, indent=1, ensure_ascii=False)
        handle.write("\n")

    print(f"\nwrote {args.out}: {len(result['sets'])} sets, {total_disks} disks, "
          f"{result['patch_count']} patches", flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
