#!/usr/bin/env python3
"""Deterministic mechanical verification gate for translated manual chunks."""

from __future__ import annotations

import argparse
import html
import json
import re
import sys
from html.parser import HTMLParser
from pathlib import Path
from typing import Dict, List, Set, Tuple

sys.path.insert(0, str(Path(__file__).resolve().parent))
from common import (
    EN_DIR,
    MANUAL_I18N_DIR,
    PROTECTED_TOKENS,
    available_languages,
    load_manifest,
    meta_path_for,
    parse_chapter_filter,
    read_json,
    write_json,
)

VOID_ELEMENTS: Set[str] = {
    "area", "base", "br", "col", "embed", "hr", "img",
    "input", "link", "meta", "param", "source", "track", "wbr",
}

KEY_CLASSES: Set[str] = {
    "use-case-label",
    "table-wrapper",
    "alt",
    "row",
    "actions",
    "container",
}

IMG_PLACEHOLDER_RE = re.compile(r"\[\[IMG_\d+\]\]")
HREF_RE = re.compile(r'href="([^"]+)"', flags=re.IGNORECASE)
CLASS_RE = re.compile(r'class="([^"]+)"', flags=re.IGNORECASE)
EM_DASH_RE = re.compile(r"—|&mdash;|&#8212;|&#x2014;", flags=re.IGNORECASE)


class TagBalanceParser(HTMLParser):
    def __init__(self) -> None:
        super().__init__(convert_charrefs=False)
        self.stack: List[str] = []
        self.errors: List[str] = []
        self.counts: Dict[str, int] = {}

    def handle_starttag(self, tag: str, attrs) -> None:
        t = tag.lower()
        self.counts[t] = self.counts.get(t, 0) + 1
        if t not in VOID_ELEMENTS:
            self.stack.append(t)

    def handle_startendtag(self, tag: str, attrs) -> None:
        t = tag.lower()
        self.counts[t] = self.counts.get(t, 0) + 1

    def handle_endtag(self, tag: str) -> None:
        t = tag.lower()
        if t in VOID_ELEMENTS:
            return
        if not self.stack:
            self.errors.append(f"E_HTML_UNMATCHED_CLOSE: unexpected </{t}>")
            return
        if self.stack[-1] == t:
            self.stack.pop()
            return
        if t in self.stack:
            unclosed = []
            while self.stack and self.stack[-1] != t:
                unclosed.append(self.stack.pop())
            self.stack.pop()
            self.errors.append(
                f"E_HTML_UNCLOSED: <{', '.join(unclosed)}> not closed before </{t}>"
            )
        else:
            self.errors.append(f"E_HTML_UNMATCHED_CLOSE: unexpected </{t}>")

    def finalize(self) -> List[str]:
        if self.stack:
            self.errors.append(f"E_HTML_UNCLOSED_EOF: unclosed tags {self.stack}")
        return self.errors


def _prose_words(raw_html: str) -> List[str]:
    """Extract lowercase prose words outside <code> tags for untranslated-English detection."""
    no_code = re.sub(r"<code>.*?</code>", " ", raw_html, flags=re.DOTALL | re.IGNORECASE)
    plain = re.sub(r"<[^>]+>", " ", no_code)
    plain = IMG_PLACEHOLDER_RE.sub(" ", plain)
    plain = html.unescape(plain)
    return [w.lower() for w in re.findall(r"[A-Za-z]{4,}|[^\x00-\x7f\W\d_]{2,}", plain)]


def _extract_key_classes(raw_html: str) -> Dict[str, int]:
    counts: Dict[str, int] = {}
    for m in CLASS_RE.finditer(raw_html):
        for cls in m.group(1).split():
            if cls in KEY_CLASSES:
                counts[cls] = counts.get(cls, 0) + 1
    return counts


def verify_chrome(en_path: Path, tr_path: Path, lang: str) -> Tuple[List[str], List[str]]:
    errors: List[str] = []
    warnings: List[str] = []

    en = read_json(en_path)
    try:
        tr = read_json(tr_path)
    except Exception as exc:
        return [f"E_JSON_PARSE: {exc}"], []

    for req in (
        "meta_title",
        "meta_description",
        "og_title",
        "og_description",
        "header_title",
        "header_subtitle",
        "nav_filter_placeholder",
        "nav_items",
        "hero",
        "footer_html",
        "img_alts",
    ):
        if req not in tr:
            errors.append(f"E_CHROME_MISSING_KEY: {req}")

    if errors:
        return errors, warnings

    # Check nav_items IDs match 1:1
    en_nav_ids = [item["id"] for item in en["nav_items"]]
    tr_nav_ids = [item.get("id") for item in tr["nav_items"]] if isinstance(tr["nav_items"], list) else []
    if en_nav_ids != tr_nav_ids:
        errors.append("E_NAV_IDS_MISMATCH: nav_items IDs or order differ from English")

    # Check hero cards hrefs match 1:1
    en_cards = [c["href"] for c in en["hero"]["cards"]]
    tr_cards = (
        [c.get("href") for c in tr["hero"].get("cards", [])]
        if isinstance(tr.get("hero"), dict)
        else []
    )
    if en_cards != tr_cards:
        errors.append("E_HERO_CARDS_MISMATCH: hero card hrefs or count differ from English")

    # Check image alt keys
    en_alts = set(en.get("img_alts", {}).keys())
    tr_alts = set(tr.get("img_alts", {}).keys()) if isinstance(tr.get("img_alts"), dict) else set()
    missing_alts = sorted(en_alts - tr_alts)
    if missing_alts:
        warnings.append(f"W_MISSING_IMG_ALTS: {missing_alts[:5]} ({len(missing_alts)} total)")

    # Check image caption keys
    en_caps = set(en.get("img_captions", {}).keys())
    tr_caps = set(tr.get("img_captions", {}).keys()) if isinstance(tr.get("img_captions"), dict) else set()
    missing_caps = sorted(en_caps - tr_caps)
    if missing_caps:
        warnings.append(f"W_MISSING_IMG_CAPTIONS: {missing_caps[:5]} ({len(missing_caps)} total)")

    # Check em dashes across serialized chrome
    raw_tr = json.dumps(tr, ensure_ascii=False)
    if EM_DASH_RE.search(raw_tr):
        errors.append("E_EM_DASH: em dash found in chrome JSON (use ' - ', colon, or parentheses)")

    return errors, warnings


def verify_section(en_path: Path, tr_path: Path, lang: str) -> Tuple[List[str], List[str]]:
    errors: List[str] = []
    warnings: List[str] = []

    en_html = en_path.read_text(encoding="utf-8")
    tr_html = tr_path.read_text(encoding="utf-8")

    if not tr_html.strip():
        return ["E_EMPTY: translated file is empty"], []

    # 1. HTML tag balance + structural tag counts
    en_p = TagBalanceParser()
    en_p.feed(en_html)
    tr_p = TagBalanceParser()
    tr_p.feed(tr_html)
    errors.extend(tr_p.finalize())

    for tag in ("table", "tr", "th", "td", "blockquote"):
        en_c = en_p.counts.get(tag, 0)
        tr_c = tr_p.counts.get(tag, 0)
        if en_c != tr_c:
            errors.append(f"E_TAG_COUNT: <{tag}> count mismatch (en={en_c}, {lang}={tr_c})")

    # 2. [[IMG_N]] placeholders exact 1:1
    en_imgs = IMG_PLACEHOLDER_RE.findall(en_html)
    tr_imgs = IMG_PLACEHOLDER_RE.findall(tr_html)
    if en_imgs != tr_imgs:
        errors.append(f"E_IMG_PLACEHOLDER: mismatch (en={en_imgs}, {lang}={tr_imgs})")

    # 3. Links (internal #anchors and external URLs) exact multiset match
    en_hrefs = sorted(HREF_RE.findall(en_html))
    tr_hrefs = sorted(HREF_RE.findall(tr_html))
    if en_hrefs != tr_hrefs:
        errors.append(f"E_HREF_MISMATCH: links changed (en={en_hrefs}, {lang}={tr_hrefs})")

    # 4. Key CSS classes preserved
    en_cls = _extract_key_classes(en_html)
    tr_cls = _extract_key_classes(tr_html)
    if en_cls != tr_cls:
        errors.append(f"E_CLASS_MISMATCH: structural classes changed (en={en_cls}, {lang}={tr_cls})")

    # 5. Protected tokens preserved
    for tok in PROTECTED_TOKENS:
        if tok in en_html and tok not in tr_html:
            # Allow case-insensitive match for file extensions only if exact fails? No, keep strict for code/brands.
            errors.append(f"E_PROTECTED_TOKEN: missing '{tok}' present in English source")

    # 6. No em dashes (Fanfare docs voice rule)
    if EM_DASH_RE.search(tr_html):
        errors.append("E_EM_DASH: em dash found (use ' - ', colon, or parentheses)")

    # 7. Check for leaked markdown fences from LLM output
    if "```" in tr_html:
        errors.append("E_MARKDOWN_FENCE: '```' found in HTML output")

    # 8. Untranslated English heuristic (skip for lang == 'en')
    if lang != "en":
        en_words = set(_prose_words(en_html))
        tr_words = _prose_words(tr_html)
        if len(tr_words) >= 40 and en_words:
            overlap = sum(1 for w in tr_words if w in en_words) / len(tr_words)
            if overlap > 0.72:
                errors.append(
                    f"E_UNTRANSLATED: {overlap:.0%} of prose words still match English"
                )
            elif overlap > 0.50:
                warnings.append(
                    f"W_HIGH_EN_OVERLAP: {overlap:.0%} of prose words match English"
                )

    return errors, warnings


def verify_chunk(lang: str, chunk: dict, update_meta: bool = False) -> Tuple[str, List[str], List[str]]:
    """Return (status, errors, warnings). Status is PASS, FAIL, STALE, or MISSING."""
    en_path = EN_DIR / chunk["file"]
    lang_dir = MANUAL_I18N_DIR / lang
    tr_path = lang_dir / chunk["file"]
    m_path = meta_path_for(lang_dir, chunk["file"])

    if not tr_path.exists():
        return "MISSING", [], []

    if chunk["kind"] == "chrome":
        errors, warnings = verify_chrome(en_path, tr_path, lang)
    else:
        errors, warnings = verify_section(en_path, tr_path, lang)

    stale = False
    meta = read_json(m_path) if m_path.exists() else {}
    if lang != "en":
        recorded_sha = meta.get("source_sha256")
        if recorded_sha and recorded_sha != chunk["sha256"]:
            stale = True
            warnings.append("W_STALE: English source changed since this chunk was translated")
        elif not recorded_sha:
            warnings.append("W_NO_META: missing .meta.json provenance file")

    status = "FAIL" if errors else ("STALE" if stale else "PASS")

    if update_meta and lang != "en" and m_path.exists():
        meta["gate"] = "PASS" if not errors else "FAIL"
        meta["gate_errors"] = errors
        meta["gate_warnings"] = warnings
        write_json(m_path, meta)

    return status, errors, warnings


def main() -> int:
    parser = argparse.ArgumentParser(description="Verify translated manual-i18n chunks.")
    parser.add_argument("--lang", help="Comma-separated language codes (e.g. de or de,fr)")
    parser.add_argument("--all", action="store_true", help="Verify all languages present in manual-i18n/")
    parser.add_argument("--chapters", help="Optional chapter filter (e.g. 01,03,17 or 00-15)")
    parser.add_argument("--update-meta", action="store_true", help="Write gate results back into *.meta.json")
    parser.add_argument("--quiet", action="store_true", help="Print only failures and summary")
    args = parser.parse_args()

    manifest = load_manifest()
    chunks = parse_chapter_filter(args.chapters, manifest["chunks"])

    if args.all:
        langs = sorted(
            d.name for d in MANUAL_I18N_DIR.iterdir()
            if d.is_dir() and d.name != "en"
        )
    elif args.lang:
        langs = [x.strip() for x in args.lang.split(",") if x.strip()]
    else:
        parser.error("Specify --lang <code> or --all")

    if not langs:
        print("No translated language directories found in manual-i18n/.")
        return 0

    any_fail = False
    for lang in langs:
        pass_c = fail_c = stale_c = miss_c = 0
        for ch in chunks:
            status, errs, warns = verify_chunk(lang, ch, update_meta=args.update_meta)
            if status == "PASS":
                pass_c += 1
            elif status == "STALE":
                stale_c += 1
            elif status == "MISSING":
                miss_c += 1
            else:
                fail_c += 1
                any_fail = True

            if status == "FAIL" or (not args.quiet and status in ("PASS", "STALE") and warns):
                print(f"[{lang}] {ch['file']}: {status}")
                for e in errs:
                    print(f"  ERROR: {e}")
                for w in warns:
                    print(f"  WARN:  {w}")

        print(
            f"Summary [{lang}]: PASS={pass_c}, STALE={stale_c}, FAIL={fail_c}, MISSING={miss_c} "
            f"(of {len(chunks)} checked)"
        )

    return 1 if any_fail else 0


if __name__ == "__main__":
    raise SystemExit(main())
