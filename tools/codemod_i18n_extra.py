#!/usr/bin/env python3
"""Wrap batch-10 and batch-11 exact UI string literals in TR_ID(id, en)."""
from __future__ import annotations

import argparse
import json
import re
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
SOURCE_DIR = REPO_ROOT / "Source"

SAFE_CALL_RE = re.compile(
    r"""(?x)
    (?:
        setButtonText |
        setTooltip |
        setText |
        setTitle |
        setName |
        setTextWhenNothingSelected |
        setTextToShowWhenEmpty |
        addSectionHeader |
        addSubMenu |
        addItem |
        drawText |
        drawFittedText |
        TextButton |
        ToggleButton |
        HyperlinkButton |
        GroupComponent
    )\s*[\(\{]
    """
)

UNSAFE_LINE_RE = re.compile(
    r"""(?x)
    \bconstexpr\b |
    \bconst\s+char\s*\* |
    \bLOG_(?:INFO|WARN|ERROR|DEBUG)\b |
    \b(?:setProperty|getProperty|hasProperty|Identifier)\b |
    ^\s*\#
    """
)


def ensure_include(text: str, fpath: Path) -> str:
    if 'I18n.h"' in text:
        return text
    depth = len(fpath.relative_to(SOURCE_DIR).parts) - 1
    rel_inc = ("../" * depth) + "I18n.h"
    lines = text.splitlines(keepends=True)
    insert_at = 0
    for i, line in enumerate(lines):
        if line.startswith("#pragma once") or line.startswith("#include"):
            insert_at = i + 1
            if line.startswith("#include"):
                break
    lines.insert(insert_at, f'#include "{rel_inc}"\n')
    return "".join(lines)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--batches-dir", type=Path, required=True)
    parser.add_argument("--apply", action="store_true")
    args = parser.parse_args()

    # Load batch-10 and batch-11 only
    entries: list[tuple[str, str]] = []
    seen_en: set[str] = set()
    for name in ("batch-10.json", "batch-11.json"):
        p = args.batches_dir / name
        if not p.is_file():
            continue
        for item in json.loads(p.read_text(encoding="utf-8-sig")):
            sid = item["id"]
            en = item["en"]
            if not en or len(en.strip()) < 2 or en in seen_en:
                continue
            seen_en.add(en)
            entries.append((sid, en))

    # Longest strings first to avoid partial matches
    entries.sort(key=lambda x: -len(x[1]))

    total_wrapped = 0
    files_changed = 0

    for fpath in sorted(SOURCE_DIR.rglob("*")):
        if fpath.suffix not in (".h", ".cpp"):
            continue
        if fpath.name in ("I18n.h", "BundledAssetsData.h", "EmbeddedFonts.h", "EmbeddedMonoFonts.h"):
            continue
        orig = fpath.read_text(encoding="utf-8-sig", errors="replace")
        lines = orig.splitlines(keepends=True)
        changed = False

        for idx, line in enumerate(lines):
            if "TR_ID(" in line or "TR(" in line:
                continue
            if UNSAFE_LINE_RE.search(line):
                continue
            if not SAFE_CALL_RE.search(line):
                continue
            if '"' not in line:
                continue
            if idx + 1 < len(lines) and lines[idx + 1].lstrip().startswith('"'):
                continue
            if idx > 0 and lines[idx - 1].rstrip().endswith('"'):
                continue

            for sid, en in entries:
                lit = f'"{en}"'
                pos = line.find(lit)
                if pos < 0:
                    continue
                before = line[:pos].rstrip()
                after = line[pos + len(lit):].lstrip()
                if "//" in before:
                    continue
                if before.endswith('"') or after.startswith('"'):
                    continue
                # Must be separated by ( { , = ? :
                if before and before[-1] not in ("(", "{", ",", "=", "?", ":"):
                    continue
                # Skip macro concatenation right after
                if after and after[0].isalpha():
                    continue
                lines[idx] = line[:pos] + f'TR_ID("{sid}", {lit})' + line[pos + len(lit):]
                line = lines[idx]
                total_wrapped += 1
                changed = True

        if changed:
            files_changed += 1
            if args.apply:
                fpath.write_text(ensure_include("".join(lines), fpath), encoding="utf-8")
            print(f"  {fpath.relative_to(SOURCE_DIR).as_posix()}")

    mode = "APPLIED" if args.apply else "DRY-RUN"
    print(f"[{mode}] Wrapped {total_wrapped} batch-10/11 sites across {files_changed} files.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
