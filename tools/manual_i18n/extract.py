#!/usr/bin/env python3
"""Extract docs/manual.html into sharded English chunks, template.html, images.json, and manifest.json."""

from __future__ import annotations

import argparse
import html
import re
import sys
from datetime import datetime, timezone
from pathlib import Path
from typing import Dict, List, Tuple

sys.path.insert(0, str(Path(__file__).resolve().parent))
from common import (
    EN_DIR,
    IMAGES_PATH,
    MANIFEST_PATH,
    MANUAL_I18N_DIR,
    SOURCE_MANUAL,
    TEMPLATE_PATH,
    sha256_text,
    write_json,
)

IMG_TAG_RE = re.compile(r"<img\b([^>]*?)/?>", flags=re.IGNORECASE | re.DOTALL)
ALT_ATTR_RE = re.compile(r'\balt="([^"]*)"', flags=re.IGNORECASE)
VERIFY_COMMENT_RE = re.compile(r"\s*<!--\s*VERIFY\([^)]*\):.*?-->\s*", flags=re.DOTALL)
IMG_CAPTION_RE = re.compile(
    r'(\[\[IMG_\d+\]\])\s*<span\s+class="img-caption">(.*?)</span>',
    flags=re.DOTALL,
)


def _extract_img_placeholders(
    section_html: str, images: Dict[str, dict], img_alts: Dict[str, str]
) -> str:
    """Replace <img ...> tags with [[IMG_N]] and record their structure in images.json."""

    def repl(match: re.Match) -> str:
        attrs = match.group(1)
        alt_match = ALT_ATTR_RE.search(attrs)
        alt_text = html.unescape(alt_match.group(1)) if alt_match else ""
        # Remove alt="..." from stored template attributes so build.py can inject localized alt
        attrs_no_alt = ALT_ATTR_RE.sub("", attrs)
        attrs_no_alt = re.sub(r"\s+", " ", attrs_no_alt).strip()

        idx = len(images) + 1
        token = f"[[IMG_{idx}]]"
        images[token] = {
            "attrs_no_alt": attrs_no_alt,
            "en_alt": alt_text,
        }
        img_alts[token] = alt_text
        return token

    return IMG_TAG_RE.sub(repl, section_html)


def _extract_img_captions(section_html: str, img_captions: Dict[str, str]) -> str:
    """Move <span class="img-caption"> text into chrome img_captions, keyed by image token.

    Captions live in the chrome (like img_alts) so they are translatable per language
    and editing a caption never changes a section chunk's sha256.
    """

    def repl(match: re.Match) -> str:
        token = match.group(1)
        img_captions[token] = html.unescape(match.group(2)).strip()
        return token

    return IMG_CAPTION_RE.sub(repl, section_html)


def _word_count(text: str) -> int:
    plain = re.sub(r"<[^>]+>", " ", text)
    plain = re.sub(r"\[\[IMG_\d+\]\]", " ", plain)
    plain = html.unescape(plain)
    return len(re.findall(r"\S+", plain))


def _dedent_section(raw: str) -> str:
    lines = raw.replace("\r\n", "\n").split("\n")
    # Trim leading/trailing blank lines
    while lines and not lines[0].strip():
        lines.pop(0)
    while lines and not lines[-1].strip():
        lines.pop()
    return "\n".join(lines) + "\n"


def extract_manual(source_path: Path) -> dict:
    raw = source_path.read_text(encoding="utf-8").replace("\r\n", "\n")

    chrome: Dict[str, object] = {}
    images: Dict[str, dict] = {}
    img_alts: Dict[str, str] = {}
    img_captions: Dict[str, str] = {}
    template = raw

    # 1. <html lang="en">
    template, n = re.subn(r'<html\s+lang="en">', '<html lang="{{LANG}}">', template, count=1)
    if n != 1:
        raise RuntimeError("Could not locate <html lang=\"en\"> in manual.html")

    # 2. <title>, meta description, og:title, og:description, canonical
    def sub_capture(pattern: str, key: str, replacement: str) -> None:
        nonlocal template
        m = re.search(pattern, template, flags=re.DOTALL)
        if not m:
            raise RuntimeError(f"Could not match {key} with pattern {pattern}")
        chrome[key] = html.unescape(m.group(1))
        template = template[: m.start(1)] + replacement + template[m.end(1) :]

    sub_capture(r"<title>(.*?)</title>", "meta_title", "{{META_TITLE}}")
    sub_capture(
        r'<meta\s+name="description"\s+content="([^"]*)"\s*/>',
        "meta_description",
        "{{META_DESCRIPTION}}",
    )
    sub_capture(
        r'<meta\s+property="og:title"\s+content="([^"]*)"\s*/>',
        "og_title",
        "{{OG_TITLE}}",
    )
    sub_capture(
        r'<meta\s+property="og:description"\s+content="([^"]*)"\s*/>',
        "og_description",
        "{{OG_DESCRIPTION}}",
    )

    template, n = re.subn(
        r'<link\s+rel="canonical"\s+href="https://openrig-host\.github\.io/fanfare/manual\.html"\s*/>',
        "{{CANONICAL_AND_HREFLANG}}",
        template,
        count=1,
    )
    if n != 1:
        raise RuntimeError("Could not locate canonical link in manual.html")

    # 3. Sidebar header title, subtitle, nav-filter placeholder + language switcher slot
    sub_capture(
        r'<h1\s+id="logo"><a\s+href="#workflow">(.*?)</a></h1>',
        "header_title",
        "{{HEADER_TITLE}}",
    )
    sub_capture(
        r'<h1\s+id="logo">.*?</h1>\s*<p>(.*?)</p>',
        "header_subtitle",
        "{{HEADER_SUBTITLE}}",
    )
    m_filter = re.search(
        r'(<input\s+type="text"\s+id="nav-filter"\s+placeholder=")([^"]*)("\s*/>)',
        template,
    )
    if not m_filter:
        raise RuntimeError("Could not locate #nav-filter input")
    chrome["nav_filter_placeholder"] = html.unescape(m_filter.group(2))
    template = (
        template[: m_filter.start()]
        + m_filter.group(1)
        + "{{NAV_FILTER_PLACEHOLDER}}"
        + m_filter.group(3)
        + template[m_filter.end() :]
    )
    # Replace the hand-written language switcher with the build-time slot so the
    # generated template contains exactly one switcher (build.py renders it dynamically).
    template, n = re.subn(
        r'<label\s+class="lang-row".*?</label>',
        "{{LANG_SWITCHER}}",
        template,
        count=1,
        flags=re.DOTALL,
    )
    if n != 1:
        raise RuntimeError("Could not locate the hand-written .lang-row switcher in manual.html")

    # 4. Sidebar <nav id="nav"><ul> ... </ul></nav>
    m_nav = re.search(r'(<nav\s+id="nav">\s*<ul>)(.*?)(</ul>\s*</nav>)', template, flags=re.DOTALL)
    if not m_nav:
        raise RuntimeError("Could not locate <nav id=\"nav\">")
    nav_items: List[Dict[str, str]] = []
    for li_m in re.finditer(
        r'<li><a\s+href="#([^"]+)"(?:\s+class="([^"]*)")?>(.*?)</a></li>',
        m_nav.group(2),
        flags=re.DOTALL,
    ):
        nav_items.append(
            {
                "id": li_m.group(1),
                "class": li_m.group(2) or "",
                "label": html.unescape(li_m.group(3)),
            }
        )
    chrome["nav_items"] = nav_items
    template = template[: m_nav.start(2)] + "\n{{NAV_ITEMS}}\n\t\t\t\t\t" + template[m_nav.end(2) :]

    # 5. Hero block (.manual-hero)
    m_hero = re.search(
        r'(<div\s+class="manual-hero container">)(.*?)(</div>\s*\n\s*<!-- 1\. WORKFLOW -->)',
        template,
        flags=re.DOTALL,
    )
    if not m_hero:
        raise RuntimeError("Could not locate .manual-hero container")
    hero_body = m_hero.group(2)
    m_h1 = re.search(r"<h1>(.*?)</h1>", hero_body, flags=re.DOTALL)
    m_intro = re.search(r"</h1>\s*<p>(.*?)</p>", hero_body, flags=re.DOTALL)
    if not m_h1 or not m_intro:
        raise RuntimeError("Could not parse hero h1/intro")
    hero_cards: List[Dict[str, str]] = []
    for c_m in re.finditer(
        r'<a\s+class="manual-card"\s+href="#([^"]+)"><h3>(.*?)\s*<span\s+class="arrow">&rarr;</span></h3><p>(.*?)</p></a>',
        hero_body,
        flags=re.DOTALL,
    ):
        hero_cards.append(
            {
                "href": c_m.group(1),
                "title": html.unescape(c_m.group(2).strip()),
                "desc_html": c_m.group(3).strip(),
            }
        )
    chrome["hero"] = {
        "title": html.unescape(m_h1.group(1).strip()),
        "intro_html": m_intro.group(1).strip(),
        "cards": hero_cards,
    }
    template = template[: m_hero.start(2)] + "\n{{HERO}}\n\t\t\t\t\t\t" + template[m_hero.end(2) :]

    # 6. Extract all <section id="..."> inside <div id="main"> ... </div>
    m_main = re.search(
        r'(<div\s+id="main">)(.*?)(</div>\s*\n\s*<!-- Footer -->)',
        template,
        flags=re.DOTALL,
    )
    if not m_main:
        raise RuntimeError("Could not locate <div id=\"main\">")
    main_body = m_main.group(2)

    chunks: List[dict] = []
    EN_DIR.mkdir(parents=True, exist_ok=True)

    sec_pat = re.compile(r'(<section\s+id="([^"]+)">)(.*?)(</section>)', flags=re.DOTALL)
    sec_index = 0

    def repl_section(m: re.Match) -> str:
        nonlocal sec_index
        sec_index += 1
        sec_id = m.group(2)
        inner = m.group(3)
        # Strip internal developer VERIFY comments before handing to translators
        inner = VERIFY_COMMENT_RE.sub("\n", inner)
        # Replace <img> tags with [[IMG_N]]
        inner = _extract_img_placeholders(inner, images, img_alts)
        # Move caption spans into chrome img_captions (keeps section sha stable)
        inner = _extract_img_captions(inner, img_captions)
        inner_clean = _dedent_section(inner)

        filename = f"{sec_index:02d}-{sec_id}.html"
        (EN_DIR / filename).write_text(inner_clean, encoding="utf-8", newline="\n")
        chunks.append(
            {
                "index": sec_index,
                "id": sec_id,
                "kind": "section",
                "file": filename,
                "sha256": sha256_text(inner_clean),
                "words": _word_count(inner_clean),
            }
        )
        return f"{m.group(1)}\n{{{{SECTION:{sec_id}}}}}\n\t\t\t\t\t\t\t{m.group(4)}"

    new_main_body = sec_pat.sub(repl_section, main_body)
    template = template[: m_main.start(2)] + new_main_body + template[m_main.end(2) :]

    # 7. Footer links
    m_foot = re.search(
        r'(<section\s+id="footer">.*?<ul\s+class="copyright">)(.*?)(</ul>)',
        template,
        flags=re.DOTALL,
    )
    if not m_foot:
        raise RuntimeError("Could not locate footer copyright list")
    chrome["footer_html"] = m_foot.group(2).strip()
    template = template[: m_foot.start(2)] + "{{FOOTER_HTML}}" + template[m_foot.end(2) :]

    # Attach image alts and captions to chrome so they are translatable alongside UI chrome
    chrome["img_alts"] = img_alts
    chrome["img_captions"] = img_captions

    # Write 00-chrome.json and prepend to chunks
    chrome_path = EN_DIR / "00-chrome.json"
    write_json(chrome_path, chrome)
    chrome_text = chrome_path.read_text(encoding="utf-8")
    chunks.insert(
        0,
        {
            "index": 0,
            "id": "chrome",
            "kind": "chrome",
            "file": "00-chrome.json",
            "sha256": sha256_text(chrome_text),
            "words": _word_count(chrome_text),
        },
    )

    # Write template.html, images.json, manifest.json
    MANUAL_I18N_DIR.mkdir(parents=True, exist_ok=True)
    TEMPLATE_PATH.write_text(template, encoding="utf-8", newline="\n")
    write_json(IMAGES_PATH, images)

    manifest = {
        "schema_version": 1,
        "source": str(source_path.relative_to(SOURCE_MANUAL.parents[1])).replace("\\", "/"),
        "source_sha256": sha256_text(raw),
        "extracted_utc": datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "chunk_count": len(chunks),
        "image_count": len(images),
        "chunks": chunks,
    }
    write_json(MANIFEST_PATH, manifest)
    return manifest


def main() -> int:
    parser = argparse.ArgumentParser(description="Extract docs/manual.html into sharded manual-i18n/en/ chunks.")
    parser.add_argument("--source", type=Path, default=SOURCE_MANUAL, help="Path to English manual.html")
    args = parser.parse_args()

    manifest = extract_manual(args.source)
    total_words = sum(c["words"] for c in manifest["chunks"])
    print(
        f"Extracted {manifest['chunk_count']} chunks ({total_words:,} words) "
        f"and {manifest['image_count']} image placeholders -> {MANUAL_I18N_DIR}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
