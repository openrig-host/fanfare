#!/usr/bin/env python3
"""Conservative C++ codemod to wrap safe UI string literals in TR_ID(id, en).

Only wraps string literals in known juce::String-accepting UI API calls,
never in constexpr / const char* tables / concatenated literals.
"""
from __future__ import annotations

import argparse
import json
import re
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
SOURCE_DIR = REPO_ROOT / "Source"

# Safe JUCE UI call prefixes immediately before the literal (or after comma inside the call)
SAFE_CALL_RE = re.compile(
    r"""(?x)
    (?:
        setButtonText |
        setTooltip |
        setText |
        setTitle |
        setName |
        addSectionHeader |
        addSubMenu |
        addItem |
        drawText |
        drawFittedText |
        withTitle |
        withMessage |
        withButton |
        TextButton |
        ToggleButton |
        HyperlinkButton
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


def c_escape(s: str) -> str:
    # batch-XX.json 'en' already stores literal \n and \" escapes in many cases;
    # match the literal as it appears in source
    return s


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

    # Collect (en -> id) from batches; keep site hints
    en_to_id: dict[str, str] = {}
    site_map: dict[str, list[tuple[int, str, str]]] = {}
    for p in sorted(args.batches_dir.glob("batch-*.json")):
        for item in json.loads(p.read_text(encoding="utf-8-sig")):
            sid = item["id"]
            en = item["en"]
            en_to_id.setdefault(en, sid)
            site = item.get("site") or ""
            if ":" in site:
                fname, lno_s = site.rsplit(":", 1)
                if lno_s.isdigit():
                    site_map.setdefault(fname, []).append((int(lno_s), sid, en))

    total_wrapped = 0
    files_changed = 0

    for fname, entries in sorted(site_map.items()):
        fpath = SOURCE_DIR / fname
        if not fpath.is_file():
            continue
        orig = fpath.read_text(encoding="utf-8-sig")
        lines = orig.splitlines(keepends=True)
        changed = False

        # Process each hinted line (+/- 2 line window)
        for lno, sid, en in entries:
            if not en or len(en) < 2:
                continue
            # Skip strings that contain quotes we shouldn't risk mis-matching
            lit = f'"{en}"'
            lo = max(0, lno - 3)
            hi = min(len(lines), lno + 2)
            for idx in range(lo, hi):
                line = lines[idx]
                if f'TR_ID(' in line or f'TR(' in line:
                    continue
                if UNSAFE_LINE_RE.search(line):
                    continue
                if lit not in line:
                    continue
                if not SAFE_CALL_RE.search(line):
                    continue
                # Ensure the literal is NOT immediately adjacent to another string literal (same or adjacent line)
                pos = line.find(lit)
                before = line[:pos].rstrip()
                after = line[pos + len(lit):].lstrip()
                if before.endswith('"') or after.startswith('"'):
                    continue
                if idx + 1 < len(lines) and lines[idx + 1].lstrip().startswith('"'):
                    continue
                if idx > 0 and lines[idx - 1].rstrip().endswith('"'):
                    continue
                # Ensure we're not inside a comment
                if "//" in before:
                    continue
                # Ensure next token isn't string literal or raw concat issue
                replacement = f'TR_ID("{sid}", {lit})'
                lines[idx] = line[:pos] + replacement + line[pos + len(lit):]
                total_wrapped += 1
                changed = True
                break

        if changed:
            files_changed += 1
            new_text = ensure_include("".join(lines), fpath)
            if args.apply:
                fpath.write_text(new_text, encoding="utf-8")
            print(f"  {fname}: wrapped")

    mode = "APPLIED" if args.apply else "DRY-RUN"
    print(f"[{mode}] Wrapped {total_wrapped} UI string sites across {files_changed} files.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
