#!/usr/bin/env python3
"""Merge tools/hud_translations/<lang>.json into i18n/<lang>.json byId maps.

Adds every "hud:*" key from the per-language translation fragments into the
runtime catalogs' "byId" object. English is the source language (no en.json);
its strings are the fallbacks embedded in Source/Web/OpenRigWebServer.cpp.

Usage: python tools/merge_hud_translations.py [--check]
  --check  validate only; do not write anything.
"""
from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
MASTER = REPO_ROOT / "tools" / "hud_i18n_keys.json"
FRAG_DIR = REPO_ROOT / "tools" / "hud_translations"
I18N_DIR = REPO_ROOT / "i18n"

PLACEHOLDER_RE = re.compile(r"\{[a-zA-Z_]+\}")
EM_DASH = "\u2014"

# Tokens that must survive translation untouched.
PROTECTED_TOKENS = [
    "FANFARE", "FOH", "IEM", "DSP", "WS", "CPU", "MP3", "YouTube", "PDF",
    "VU", "MIDI", "AUTO-DJ", "MONO", "YAMAHA", "192k",
]


def looks_like_mojibake(s: str) -> bool:
    """Classic UTF-8-decoded-as-latin1 signature: U+00C3 (Ã) or U+00C2 (Â)
    followed by a character in the U+0080-U+00BF range."""
    for i, ch in enumerate(s[:-1]):
        if ch in ("\u00c3", "\u00c2") and 0x80 <= ord(s[i + 1]) <= 0xBF:
            return True
    return "\ufffd" in s

LANGS = ["de", "el", "es", "fr", "hi", "hu", "id", "it", "ja", "ko", "ms",
         "nl", "pa", "pl", "pt", "ru", "th", "tl", "tr", "uk", "vi", "zh"]


def load_master() -> dict:
    data = json.loads(MASTER.read_text(encoding="utf-8"))
    return {k: v for k, v in data.items() if not k.startswith("_")}


def validate_fragment(lang: str, frag: dict, master: dict) -> list[str]:
    errors = []
    master_keys = set(master)
    frag_keys = set(frag)
    missing = master_keys - frag_keys
    extra = frag_keys - master_keys
    if missing:
        errors.append(f"{lang}: missing keys: {sorted(missing)[:5]}")
    if extra:
        errors.append(f"{lang}: extra keys: {sorted(extra)[:5]}")
    for key in sorted(master_keys & frag_keys):
        en, tr = master[key], frag[key]
        if not isinstance(tr, str) or not tr.strip():
            errors.append(f"{lang}:{key}: empty value")
            continue
        if EM_DASH in tr:
            errors.append(f"{lang}:{key}: em dash in value")
        if PLACEHOLDER_RE.findall(en) != PLACEHOLDER_RE.findall(tr):
            errors.append(f"{lang}:{key}: placeholder mismatch en={PLACEHOLDER_RE.findall(en)} tr={PLACEHOLDER_RE.findall(tr)}")
        for tok in PROTECTED_TOKENS:
            if tok in en and tok not in tr:
                errors.append(f"{lang}:{key}: protected token {tok!r} lost")
        # mojibake heuristics: replacement char or double-encoding signature
        if looks_like_mojibake(tr):
            errors.append(f"{lang}:{key}: possible mojibake")
    return errors


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--check", action="store_true")
    args = ap.parse_args()

    master = load_master()
    all_errors: list[str] = []
    fragments = {}
    for lang in LANGS:
        p = FRAG_DIR / f"{lang}.json"
        if not p.exists():
            all_errors.append(f"{lang}: missing fragment file {p}")
            continue
        frag = json.loads(p.read_text(encoding="utf-8-sig"))
        fragments[lang] = frag
        all_errors.extend(validate_fragment(lang, frag, master))

    if all_errors:
        print("VALIDATION FAILED:")
        for e in all_errors:
            print("  " + e)
        return 1

    print(f"Validated {len(fragments)} language fragments x {len(master)} keys: OK")
    if args.check:
        return 0

    for lang, frag in fragments.items():
        catalog_path = I18N_DIR / f"{lang}.json"
        # Preserve the original on-disk format: single-line compact JSON.
        original = catalog_path.read_text(encoding="utf-8-sig")
        catalog = json.loads(original)
        by_id = catalog.setdefault("byId", {})
        added = 0
        for key, value in frag.items():
            if by_id.get(key) != value:
                by_id[key] = value
                added += 1
        trailing_nl = "\n" if original.endswith("\n") else ""
        catalog_path.write_text(
            json.dumps(catalog, ensure_ascii=False, separators=(",", ":")) + trailing_nl,
            encoding="utf-8",
        )
        print(f"  {lang}: {added} hud:* keys added/updated in {catalog_path.name}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
