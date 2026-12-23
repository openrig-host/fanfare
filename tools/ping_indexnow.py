#!/usr/bin/env python3
"""Ping IndexNow (Bing, Yandex, Naver, Seznam, Yep) with all URLs in docs/sitemap.xml."""
import json
import pathlib
import sys
import urllib.error
import urllib.request
import xml.etree.ElementTree as ET

INDEXNOW_KEY = "f4a9e2c7b1d84e3f9a6c2d5e8b7f1a04"
HOST = "openrig-host.github.io"
KEY_LOCATION = f"https://{HOST}/fanfare/{INDEXNOW_KEY}.txt"
ENDPOINT = "https://api.indexnow.org/indexnow"
SITEMAP = pathlib.Path(__file__).resolve().parent.parent / "docs" / "sitemap.xml"


def load_sitemap_urls(sitemap_path: pathlib.Path) -> list[str]:
    tree = ET.parse(sitemap_path)
    root = tree.getroot()
    ns = {"sm": "http://www.sitemaps.org/schemas/sitemap/0.9"}
    urls = [el.text.strip() for el in root.findall("sm:url/sm:loc", ns) if el.text and el.text.strip()]
    return urls


def main() -> int:
    # Verify key file is publicly reachable before pinging IndexNow
    try:
        with urllib.request.urlopen(KEY_LOCATION, timeout=15) as r:
            body = r.read().decode("utf-8").strip()
            if r.status != 200 or body != INDEXNOW_KEY:
                print(f"Key check failed at {KEY_LOCATION}: HTTP {r.status}, body={body!r}")
                return 1
    except Exception as exc:
        print(f"Key file not yet reachable at {KEY_LOCATION}: {exc}")
        return 1

    urls = load_sitemap_urls(SITEMAP)
    if not urls:
        print(f"No URLs found in {SITEMAP}")
        return 1

    payload = json.dumps({
        "host": HOST,
        "key": INDEXNOW_KEY,
        "keyLocation": KEY_LOCATION,
        "urlList": urls,
    }).encode("utf-8")

    req = urllib.request.Request(
        ENDPOINT,
        data=payload,
        method="POST",
        headers={"Content-Type": "application/json; charset=utf-8"},
    )
    try:
        with urllib.request.urlopen(req, timeout=20) as resp:
            print(f"IndexNow accepted {len(urls)} URLs (HTTP {resp.status} {resp.reason}).")
            return 0
    except urllib.error.HTTPError as err:
        detail = err.read().decode("utf-8", errors="replace")
        print(f"IndexNow HTTP {err.code}: {detail}")
        return 1


if __name__ == "__main__":
    sys.exit(main())
