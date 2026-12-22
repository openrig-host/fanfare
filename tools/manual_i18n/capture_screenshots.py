#!/usr/bin/env python3
"""Repeatable automated screenshot generator for Fanfare localized manuals.

Runs Fanfare.exe in --capture-screenshots mode across every onboard language
(or a chosen subset), writes screenshots into docs/screenshots/<lang>/, and
rebuilds docs/manual-<lang>.html via tools/manual_i18n/build.py so every
translated manual automatically displays its own localized UI screenshots.
"""

from __future__ import annotations

import argparse
import subprocess
import sys
from pathlib import Path

SCRIPT_DIR = Path(__file__).resolve().parent
REPO_ROOT = SCRIPT_DIR.parent.parent
DEFAULT_OUT = REPO_ROOT / "docs" / "screenshots"

CANDIDATE_EXES = [
    Path(r"C:\temp\fanfare-i18n-build\Fanfare_artefacts\Release\Fanfare.exe"),
    REPO_ROOT / "build-win" / "Fanfare_artefacts" / "Release" / "Fanfare.exe",
    REPO_ROOT / "Fanfare.exe",
]


def find_fanfare_exe(explicit: str | None) -> Path:
    if explicit:
        p = Path(explicit)
        if not p.is_file():
            raise FileNotFoundError(f"Fanfare executable not found: {p}")
        return p
    for cand in CANDIDATE_EXES:
        if cand.is_file():
            return cand
    raise FileNotFoundError(
        "Could not locate Fanfare.exe. Build it first or pass --exe <path>."
    )


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Capture localized Fanfare manual screenshots and rebuild HTML manuals."
    )
    parser.add_argument("--exe", help="Path to Fanfare.exe built with --capture-screenshots support")
    parser.add_argument(
        "--out",
        default=str(DEFAULT_OUT),
        help="Output root directory for per-language screenshots (default: docs/screenshots)",
    )
    parser.add_argument(
        "--langs",
        default="all",
        help="Comma-separated language codes or 'all' (default: all)",
    )
    parser.add_argument(
        "--screens",
        default="all",
        help="Comma-separated screen IDs or 'all' (default: all)",
    )
    parser.add_argument(
        "--skip-build",
        action="store_true",
        help="Skip running tools/manual_i18n/build.py --all after capturing",
    )
    args = parser.parse_args()

    exe = find_fanfare_exe(args.exe)
    out_root = Path(args.out).resolve()
    out_root.mkdir(parents=True, exist_ok=True)

    cmd = [
        str(exe),
        f"--capture-screenshots={out_root}",
        f"--capture-langs={args.langs}",
        f"--capture-screens={args.screens}",
    ]
    print(f"[capture] Running: {' '.join(cmd)}")
    proc = subprocess.run(cmd, check=False)
    if proc.returncode != 0:
        print(f"[capture] Fanfare exited with code {proc.returncode}", file=sys.stderr)
        return proc.returncode

    lang_dirs = sorted(p for p in out_root.iterdir() if p.is_dir())
    total_files = sum(len(list(d.glob("*.*"))) for d in lang_dirs)
    print(f"[capture] Captured {total_files} screenshot(s) across {len(lang_dirs)} language folder(s) in {out_root}")

    if not args.skip_build:
        build_script = SCRIPT_DIR / "build.py"
        manual_i18n_dir = REPO_ROOT / "manual-i18n"
        manual_langs = sorted(
            d.name for d in manual_i18n_dir.iterdir()
            if d.is_dir() and d.name != "en"
        )
        print(f"[capture] Rebuilding translated manuals ({', '.join(manual_langs)}) ...")
        built = 0
        skipped = []
        for code in manual_langs:
            bproc = subprocess.run(
                [sys.executable, str(build_script), "--lang", code],
                capture_output=True,
                text=True,
                check=False,
            )
            if bproc.returncode == 0:
                print(bproc.stdout.strip())
                built += 1
            else:
                skipped.append(code)
                reason = (bproc.stderr or bproc.stdout).strip().splitlines()[-1]
                print(f"[capture] SKIP manual [{code}]: {reason}")
        print(f"[capture] Manuals rebuilt: {built}, skipped (incomplete): {skipped}")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
