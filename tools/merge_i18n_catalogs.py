#!/usr/bin/env python3
"""Merge fanfare-i18n-kit batch catalogs into flat runtime i18n/<lang>.json files.

Usage:
    python tools/merge_i18n_catalogs.py --source C:/z/fanfare-i18n-kit/docs/i18n
"""
from __future__ import annotations

import argparse
import json
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
OUT_DIR = REPO_ROOT / "i18n"

NATIVE_NAMES = {
    "bn": "বাংলা",
    "de": "Deutsch",
    "el": "Ελληνικά",
    "es": "Español",
    "fr": "Français",
    "hi": "हिन्दी",
    "hu": "Magyar",
    "id": "Bahasa Indonesia",
    "it": "Italiano",
    "ja": "日本語",
    "ko": "한국어",
    "ms": "Bahasa Melayu",
    "nl": "Nederlands",
    "pa": "ਪੰਜਾਬੀ",
    "pl": "Polski",
    "pt": "Português",
    "ru": "Русский",
    "th": "ไทย",
    "tl": "Filipino",
    "tr": "Türkçe",
    "uk": "Українська",
    "vi": "Tiếng Việt",
    "zh": "简体中文",
}


def main() -> int:
    parser = argparse.ArgumentParser(description="Merge batch catalogs into runtime i18n/<lang>.json files.")
    parser.add_argument("--source", type=Path, required=True, help="Path to fanfare-i18n-kit/docs/i18n")
    args = parser.parse_args()

    src_dir: Path = args.source
    batches_dir = src_dir / "batches"
    if not batches_dir.is_dir():
        raise FileNotFoundError(f"Missing batches dir: {batches_dir}")

    # Load English source map: id -> en
    id_to_en: dict[str, str] = {}
    for p in sorted(batches_dir.glob("batch-*.json")):
        for item in json.loads(p.read_text(encoding="utf-8-sig")):
            id_to_en[item["id"]] = item["en"]

    # Group catalog-<lang>-batch-<NN>.json by language
    lang_files: dict[str, list[Path]] = {}
    for p in sorted(src_dir.glob("catalog-*-batch-*.json")):
        parts = p.stem.split("-")
        if len(parts) >= 4:
            lang = parts[1]
            lang_files.setdefault(lang, []).append(p)

    OUT_DIR.mkdir(parents=True, exist_ok=True)
    for lang, files in sorted(lang_files.items()):
        by_id: dict[str, str] = {}
        by_en: dict[str, str] = {}
        for p in sorted(files):
            data = json.loads(p.read_text(encoding="utf-8-sig"))
            tr = data.get("translations") or {}
            for sid, val in tr.items():
                if not isinstance(val, str) or not val.strip():
                    continue
                by_id[sid] = val
                en = id_to_en.get(sid)
                if en and en not in by_en:
                    by_en[en] = val

        payload = {
            "_lang": lang,
            "_native": NATIVE_NAMES.get(lang, lang.upper()),
            "byId": by_id,
            "byEn": by_en,
        }
        out_path = OUT_DIR / f"{lang}.json"
        out_path.write_text(json.dumps(payload, ensure_ascii=False, separators=(",", ":")) + "\n", encoding="utf-8")
        print(f"Wrote {out_path.relative_to(REPO_ROOT).as_posix()} ({len(by_id)} ids, {len(by_en)} en keys, {out_path.stat().st_size:,} bytes)")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
