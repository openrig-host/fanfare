#!/usr/bin/env python3
"""Print a live Languages x Chapters status matrix for manual-i18n/."""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from common import (
    DOCS_DIR,
    MANUAL_I18N_DIR,
    available_languages,
    load_manifest,
    meta_path_for,
    read_json,
)
from verify import verify_chunk


def main() -> int:
    parser = argparse.ArgumentParser(description="Show manual translation status matrix.")
    parser.add_argument("--lang", help="Optional comma-separated language filter")
    parser.add_argument("--verbose", action="store_true", help="Show per-chapter detail for filtered language(s)")
    args = parser.parse_args()

    manifest = load_manifest()
    chunks = manifest["chunks"]
    lang_map = available_languages()

    if args.lang:
        langs = [x.strip() for x in args.lang.split(",") if x.strip()]
    else:
        langs = list(lang_map.keys())

    print(
        f"Source: {manifest['source']} ({manifest['chunk_count']} chunks, "
        f"{sum(c['words'] for c in chunks):,} words, extracted {manifest['extracted_utc']})"
    )
    print()
    header = f"{'Lang':<6} {'Native':<12} {'QA_PASS':>7} {'DRAFT':>7} {'STALE':>7} {'FAIL':>6} {'MISS':>6}  {'Built HTML'}"
    print(header)
    print("-" * len(header))

    for lang in langs:
        qa_pass = draft = stale = fail = miss = 0
        lang_dir = MANUAL_I18N_DIR / lang
        for ch in chunks:
            status, _, _ = verify_chunk(lang, ch)
            if status == "MISSING":
                miss += 1
            elif status == "FAIL":
                fail += 1
            elif status == "STALE":
                stale += 1
            else:
                m_path = meta_path_for(lang_dir, ch["file"])
                meta = read_json(m_path) if m_path.exists() else {}
                if meta.get("qa") == "PASS":
                    qa_pass += 1
                else:
                    draft += 1

        built_file = DOCS_DIR / f"manual-{lang}.html"
        built_str = f"docs/manual-{lang}.html" if built_file.exists() else "-"
        native = lang_map.get(lang, lang)
        print(
            f"{lang:<6} {native:<12} {qa_pass:>7} {draft:>7} {stale:>7} {fail:>6} {miss:>6}  {built_str}"
        )

        if args.verbose:
            for ch in chunks:
                status, errs, _ = verify_chunk(lang, ch)
                m_path = meta_path_for(lang_dir, ch["file"])
                meta = read_json(m_path) if m_path.exists() else {}
                qa = meta.get("qa", "-")
                model = meta.get("model", "-")
                print(
                    f"   {ch['index']:02d} {ch['id']:<20} gate={status:<7} qa={qa:<8} model={model}"
                )

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
