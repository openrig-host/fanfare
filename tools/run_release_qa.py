#!/usr/bin/env python3
"""Fanfare 3-tier release QA runner.

Usage:
    python tools/run_release_qa.py [--skip-tier1] [--skip-tier2] [--skip-tier3]
                                   [--build-dir PATH] [--report PATH]

Tier 1 - Engine & real-time safety: runs the CTest targets
         (selftest_unit, selftest_offline_render, audio_path_scan) from the
         configured CMake build tree. Failures already present in
         tools/qa-baseline.json are labelled "pre-existing"; new failures are
         labelled "regression".
Tier 2 - Live app functional + i18n audit: launches the real Fanfare.exe with
         --run-qa-suite=<report.json> (offline DSP probes, 22-language UI
         sweep, live /api/i18n + /api/status probes) and merges its report.
Tier 3 - Docs, manuals & web gate: manual-i18n verify.py --all (704/704),
         23 HTML manuals, docs site i18n, 552 screenshots, and the HUD
         catalog/web-asset key parity gate.

Writes qa-report.json and exits 0 on pass, 1 on fail.
"""
from __future__ import annotations

import argparse
import json
import re
import subprocess
import sys
import tempfile
import time
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
DEFAULT_BUILD_DIR = Path("C:/temp/fanfare-i18n-build")
CMAKE_BIN = Path(
    "C:/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/"
    "CommonExtensions/Microsoft/CMake/CMake/bin"
)
BASELINE_FILE = REPO_ROOT / "tools" / "qa-baseline.json"

TIER1_TESTS = ["selftest_unit", "selftest_offline_render", "selftest_render", "audio_path_scan"]
HUD_LANGS = ["bn", "de", "el", "es", "fr", "hi", "hu", "id", "it", "ja", "ko", "ms",
             "nl", "pa", "pl", "pt", "ru", "th", "tl", "tr", "uk", "vi", "zh"]
ALL_LANGS = ["en"] + HUD_LANGS
EXPECTED_MANUAL_CHUNKS = 736          # 23 languages x 32 chunks
EXPECTED_SCREENSHOTS = 576            # 24 languages x 24 shots
EXPECTED_SHOTS_PER_LANG = 24
EXPECTED_HUD_KEYS = 145
EM_DASH = "\u2014"
PLACEHOLDER_RE = re.compile(r"\{[a-zA-Z_]+\}")


class Results:
    def __init__(self) -> None:
        self.tiers: dict[str, list[dict]] = {"tier1": [], "tier2": [], "tier3": []}

    def add(self, tier: str, name: str, ok: bool, detail: str = "",
            kind: str = "check") -> None:
        self.tiers[tier].append(
            {"name": name, "ok": bool(ok), "detail": detail, "kind": kind})

    def failures(self) -> list[dict]:
        out = []
        for tier, items in self.tiers.items():
            for it in items:
                if it["kind"] == "check" and not it["ok"]:
                    out.append({"tier": tier, **it})
        return out

    def warnings(self) -> list[dict]:
        out = []
        for tier, items in self.tiers.items():
            for it in items:
                if it["kind"] == "warning":
                    out.append({"tier": tier, **it})
        return out


def run_cmd(cmd: list[str], timeout: int, cwd: Path | None = None) -> subprocess.CompletedProcess:
    return subprocess.run(
        cmd, cwd=str(cwd) if cwd else None, capture_output=True, text=True,
        timeout=timeout, encoding="utf-8", errors="replace")


# ---------------------------------------------------------------- Tier 1
def tier1(res: Results, build_dir: Path) -> None:
    print("=== Tier 1: Engine & real-time safety (ctest) ===")
    ctest = CMAKE_BIN / "ctest.exe"
    if not ctest.exists():
        res.add("tier1", "ctest.available", False, f"ctest not found at {ctest}")
        return
    if not (build_dir / "CTestTestfile.cmake").exists():
        res.add("tier1", "buildtree.configured", False,
                f"{build_dir} is not a configured CMake build tree")
        return

    baseline = {}
    if BASELINE_FILE.exists():
        try:
            baseline = json.loads(BASELINE_FILE.read_text(encoding="utf-8")).get("tier1", {})
        except Exception:
            baseline = {}

    current = {}
    for test in TIER1_TESTS:
        # selftest_render is an alias some trees use; run whichever exists.
        try:
            proc = run_cmd(
                [str(ctest), "--test-dir", str(build_dir), "-C", "Release",
                 "-R", f"^{test}$", "--output-on-failure"],
                timeout=300, cwd=build_dir)
        except subprocess.TimeoutExpired:
            res.add("tier1", test, False, "timed out after 300s")
            current[test] = "fail"
            continue
        out = (proc.stdout or "") + (proc.stderr or "")
        no_tests = "No tests were found" in out
        ok = proc.returncode == 0 and not no_tests
        if no_tests:
            # Alias name not present in this tree; only report if no sibling ran.
            current[test] = "absent"
            continue
        current[test] = "pass" if ok else "fail"
        detail = ""
        if not ok:
            tail = "\n".join(out.strip().splitlines()[-12:])
            detail = tail[-1500:]
        res.add("tier1", test, ok, detail)
        print(f"  [{'PASS' if ok else 'FAIL'}] {test}")

    # Collapse alias duplicates: if selftest_offline_render ran, drop a
    # selftest_render 'absent' entry and vice versa.
    ran = {t for t, v in current.items() if v in ("pass", "fail")}
    for t in list(current):
        if current[t] == "absent" and ran:
            del current[t]

    new_baseline = {}
    for test, status in current.items():
        if status == "absent":
            continue
        prev = baseline.get(test)
        if status == "fail" and prev == "fail":
            kind = "pre-existing failure (also failing in baseline)"
            # keep as a check failure but labelled
            for it in res.tiers["tier1"]:
                if it["name"] == test:
                    it["detail"] = (kind + "\n" + it["detail"]).strip()
        elif status == "fail" and prev == "pass":
            for it in res.tiers["tier1"]:
                if it["name"] == test:
                    it["detail"] = ("REGRESSION (was passing in baseline)\n"
                                    + it["detail"]).strip()
        new_baseline[test] = status

    if not baseline:
        BASELINE_FILE.write_text(
            json.dumps({"tier1": new_baseline, "_note": "created by run_release_qa.py"},
                       indent=2), encoding="utf-8")
        print("  (no baseline existed; created tools/qa-baseline.json from this run)")
    else:
        # update baseline with current statuses so pre-existing tracking stays fresh
        merged = dict(baseline)
        merged.update(new_baseline)
        BASELINE_FILE.write_text(
            json.dumps({"tier1": merged}, indent=2), encoding="utf-8")


# ---------------------------------------------------------------- Tier 2
def tier2(res: Results, build_dir: Path) -> None:
    print("=== Tier 2: Live app functional + i18n audit (Fanfare.exe --run-qa-suite) ===")
    exe = build_dir / "Fanfare_artefacts" / "Release" / "Fanfare.exe"
    if not exe.exists():
        alt = build_dir / "Release" / "Fanfare.exe"
        if alt.exists():
            exe = alt
        else:
            res.add("tier2", "Fanfare.exe.present", False,
                    f"not found under {build_dir}; build the Release Fanfare target first")
            return

    with tempfile.TemporaryDirectory(prefix="fanfare-qa-") as td:
        app_report = Path(td) / "qa-app-report.json"
        cmd = [str(exe), f"--run-qa-suite={app_report}"]
        started = time.time()
        try:
            proc = run_cmd(cmd, timeout=420, cwd=build_dir)
        except subprocess.TimeoutExpired:
            res.add("tier2", "app.suite.completed", False, "timed out after 420s")
            return
        elapsed = time.time() - started
        stdout_tail = "\n".join((proc.stdout or "").strip().splitlines()[-25:])

        if not app_report.exists():
            res.add("tier2", "app.suite.report", False,
                    f"no report written (exit={proc.returncode})\n{stdout_tail[-1500:]}")
            return

        try:
            report = json.loads(app_report.read_text(encoding="utf-8"))
        except Exception as e:
            res.add("tier2", "app.suite.report", False, f"invalid JSON: {e}")
            return

        checks = report.get("checks", [])
        warnings = report.get("warnings", [])
        n_fail = 0
        for c in checks:
            ok = bool(c.get("pass"))
            if not ok:
                n_fail += 1
            res.add("tier2", f"app:{c.get('id', '?')}", ok,
                    f"{c.get('title', '')} {c.get('detail', '')}".strip()[:2000])
        for w in warnings:
            res.add("tier2", f"app-warn:{w.get('id', '?')}", True,
                    f"{w.get('title', '')} {w.get('detail', '')}".strip()[:2000],
                    kind="warning")
        res.add("tier2", "app.suite.completed", n_fail == 0 and proc.returncode == 0,
                f"{len(checks)} checks, {n_fail} failed, {len(warnings)} warnings, "
                f"exit={proc.returncode}, {elapsed:.1f}s")
        print(f"  app suite: {len(checks)} checks, {n_fail} failed, "
              f"{len(warnings)} warnings ({elapsed:.1f}s)")
        if n_fail:
            for c in checks:
                if not c.get("pass"):
                    print(f"    FAIL {c.get('id')}: {str(c.get('detail'))[:200]}")


# ---------------------------------------------------------------- Tier 3
def _parse_verify_summaries(text: str) -> tuple[int, int, int, int]:
    total_pass = total_stale = total_fail = total_missing = 0
    for m in re.finditer(
            r"Summary \[([a-z]{2})\]: PASS=(\d+), STALE=(\d+), FAIL=(\d+), MISSING=(\d+)",
            text):
        total_pass += int(m.group(2))
        total_stale += int(m.group(3))
        total_fail += int(m.group(4))
        total_missing += int(m.group(5))
    return total_pass, total_stale, total_fail, total_missing


def tier3(res: Results) -> None:
    print("=== Tier 3: Docs, manuals & web gate ===")
    docs = REPO_ROOT / "docs"

    # 3a. manual_i18n verify.py --all
    verify = REPO_ROOT / "tools" / "manual_i18n" / "verify.py"
    try:
        proc = run_cmd([sys.executable, str(verify), "--all", "--quiet"],
                       timeout=300, cwd=REPO_ROOT)
        out = (proc.stdout or "") + (proc.stderr or "")
        p, s, f, m = _parse_verify_summaries(out)
        ok = (p == EXPECTED_MANUAL_CHUNKS and s == 0 and f == 0 and m == 0
              and proc.returncode == 0)
        res.add("tier3", "manual_i18n.verify_all", ok,
                f"PASS={p}/{EXPECTED_MANUAL_CHUNKS} STALE={s} FAIL={f} MISSING={m} "
                f"(exit={proc.returncode})")
        print(f"  [{'PASS' if ok else 'FAIL'}] manual verify: PASS={p} "
              f"STALE={s} FAIL={f} MISSING={m}")
    except subprocess.TimeoutExpired:
        res.add("tier3", "manual_i18n.verify_all", False, "timed out")

    # 3b. 23 HTML manuals
    manuals_ok = True
    manual_details = []
    for lang in ALL_LANGS:
        name = "manual.html" if lang == "en" else f"manual-{lang}.html"
        path = docs / name
        if not path.exists():
            manuals_ok = False
            manual_details.append(f"{name}: MISSING FILE")
            continue
        text = path.read_text(encoding="utf-8", errors="replace")
        problems = []
        if "lang-row" not in text:
            problems.append("no .lang-row")
        if text.count("#lang-switcher {") != 1:
            problems.append(f"#lang-switcher base rule count={text.count('#lang-switcher {')}")
        if text.count("<option") != len(ALL_LANGS):
            problems.append(f"<option> count={text.count('<option')}")
        if problems:
            manuals_ok = False
            manual_details.append(f"{name}: {'; '.join(problems)}")
    res.add("tier3", "manuals.html", manuals_ok,
            "; ".join(manual_details) if manual_details else
            f"{len(ALL_LANGS)} manuals, each with .lang-row, 1 #lang-switcher rule, {len(ALL_LANGS)} <option>")
    print(f"  [{'PASS' if manuals_ok else 'FAIL'}] {len(ALL_LANGS)} HTML manuals")

    # 3c. docs site i18n
    site_ok = True
    site_details = []
    site_path = docs / "site-i18n.json"
    if not site_path.exists():
        site_ok = False
        site_details.append("site-i18n.json missing")
    else:
        try:
            site = json.loads(site_path.read_text(encoding="utf-8"))
            langs_present = sorted(site.keys())
            if langs_present != sorted(HUD_LANGS):
                site_ok = False
                site_details.append(f"langs={langs_present}")
            ref_keys = None
            for lang in HUD_LANGS:
                entry = site.get(lang)
                if not isinstance(entry, dict):
                    site_ok = False
                    site_details.append(f"{lang}: not an object")
                    continue
                keys = set(entry.keys())
                if ref_keys is None:
                    ref_keys = keys
                elif keys != ref_keys:
                    site_ok = False
                    missing = ref_keys - keys
                    extra = keys - ref_keys
                    site_details.append(
                        f"{lang}: missing={sorted(missing)} extra={sorted(extra)}")
        except Exception as e:
            site_ok = False
            site_details.append(f"site-i18n.json invalid: {e}")

    for page in ("index.html", "help.html"):
        path = docs / page
        if not path.exists():
            site_ok = False
            site_details.append(f"{page} missing")
            continue
        text = path.read_text(encoding="utf-8", errors="replace")
        opens = len(re.findall(r"<script[\s>]", text))
        closes = text.count("</script>")
        if opens != closes:
            site_ok = False
            site_details.append(f"{page}: unbalanced <script> ({opens}/{closes})")
        m = re.search(r"COMPLETE_MANUAL_LANGS\s*=\s*new Set\(\[([^\]]*)\]\)", text)
        if not m:
            site_ok = False
            site_details.append(f"{page}: COMPLETE_MANUAL_LANGS not found")
        else:
            listed = set(re.findall(r'"([a-z]{2})"', m.group(1)))
            if listed != set(HUD_LANGS):
                site_ok = False
                site_details.append(
                    f"{page}: COMPLETE_MANUAL_LANGS={sorted(listed)}")
    res.add("tier3", "docs.site_i18n", site_ok,
            "; ".join(site_details) if site_details else
            f"site-i18n.json {len(HUD_LANGS)} langs consistent; index/help scripts balanced; "
            "COMPLETE_MANUAL_LANGS complete")
    print(f"  [{'PASS' if site_ok else 'FAIL'}] docs site i18n")

    # 3d. screenshots
    shot_root = docs / "screenshots"
    total = 0
    shot_problems = []
    if not shot_root.is_dir():
        shot_problems.append("docs/screenshots missing")
    else:
        for lang in ALL_LANGS:
            d = shot_root / lang
            if not d.is_dir():
                shot_problems.append(f"{lang}/ missing")
                continue
            n = len([p for p in d.iterdir() if p.is_file()])
            total += n
            if n != EXPECTED_SHOTS_PER_LANG:
                shot_problems.append(f"{lang}: {n} files (expected {EXPECTED_SHOTS_PER_LANG})")
    shots_ok = not shot_problems and total == EXPECTED_SCREENSHOTS
    res.add("tier3", "docs.screenshots", shots_ok,
            "; ".join(shot_problems) if shot_problems else
            f"{total} screenshots across {len(ALL_LANGS)} languages")
    print(f"  [{'PASS' if shots_ok else 'FAIL'}] screenshots: {total}/{EXPECTED_SCREENSHOTS}")

    # 3e. HUD catalog / web-asset key parity gate
    hud_ok = True
    hud_details = []
    master_path = REPO_ROOT / "tools" / "hud_i18n_keys.json"
    try:
        master = {k: v for k, v in json.loads(
            master_path.read_text(encoding="utf-8")).items() if not k.startswith("_")}
    except Exception as e:
        master = {}
        hud_ok = False
        hud_details.append(f"master keys unreadable: {e}")
    if len(master) != EXPECTED_HUD_KEYS:
        hud_ok = False
        hud_details.append(f"master key count={len(master)} (expected {EXPECTED_HUD_KEYS})")

    # every key referenced by the web UI must exist in the master list
    web_sources = [REPO_ROOT / "Source" / "Web" / "static" / "index.html",
                   REPO_ROOT / "Source" / "Web" / "static" / "app.js"]
    used_keys = set()
    for src_path in web_sources:
        if not src_path.exists():
            hud_ok = False
            hud_details.append(f"{src_path.name} missing")
            continue
        text = src_path.read_text(encoding="utf-8", errors="replace")
        used_keys |= set(re.findall(r'data-i18n(?:-title|-placeholder)?="(hud:[^"]+)"', text))
        used_keys |= set(re.findall(r"\b(?:t|tf)\('((?:hud:)[^']+)'", text))
    unknown = sorted(used_keys - set(master))
    if unknown:
        hud_ok = False
        hud_details.append(f"web UI uses unknown keys: {unknown[:8]}")
    unused = sorted(set(master) - used_keys)
    if unused:
        hud_details.append(f"note: {len(unused)} master keys not referenced by web UI "
                           f"(e.g. {unused[:5]})")

    # C++ fallback table must carry every master key
    cpp_path = REPO_ROOT / "Source" / "Web" / "OpenRigWebServer.cpp"
    if cpp_path.exists():
        cpp = cpp_path.read_text(encoding="utf-8", errors="replace")
        missing_cpp = [k for k in master if f'"{k}"' not in cpp]
        if missing_cpp:
            hud_ok = False
            hud_details.append(f"keys missing from kHudStrings: {missing_cpp[:8]}")
        if 'path == "/api/i18n"' not in cpp:
            hud_ok = False
            hud_details.append("/api/i18n route missing")
        if 'setProperty("lang"' not in cpp:
            hud_ok = False
            hud_details.append('"lang" field missing from status JSON')
    else:
        hud_ok = False
        hud_details.append("OpenRigWebServer.cpp missing")

    # all 22 catalogs carry every key, non-empty, no em dash, placeholders intact
    for lang in HUD_LANGS:
        cat_path = REPO_ROOT / "i18n" / f"{lang}.json"
        if not cat_path.exists():
            hud_ok = False
            hud_details.append(f"i18n/{lang}.json missing")
            continue
        try:
            cat = json.loads(cat_path.read_text(encoding="utf-8-sig"))
        except Exception as e:
            hud_ok = False
            hud_details.append(f"i18n/{lang}.json invalid: {e}")
            continue
        by_id = cat.get("byId", {})
        for key, en in master.items():
            val = by_id.get(key)
            if not isinstance(val, str) or not val.strip():
                hud_ok = False
                hud_details.append(f"{lang}:{key} empty/missing")
                continue
            if EM_DASH in val:
                hud_ok = False
                hud_details.append(f"{lang}:{key} em dash")
            if PLACEHOLDER_RE.findall(en) != PLACEHOLDER_RE.findall(val):
                hud_ok = False
                hud_details.append(f"{lang}:{key} placeholder mismatch")
    res.add("tier3", "hud.i18n_parity", hud_ok,
            "; ".join(hud_details[:12]) if hud_details else
            f"{len(master)} hud:* keys consistent across master, C++ table, "
            f"web UI and {len(HUD_LANGS)} catalogs")
    print(f"  [{'PASS' if hud_ok else 'FAIL'}] HUD i18n parity "
          f"({len(master)} keys x {len(HUD_LANGS)} catalogs)")


# ---------------------------------------------------------------- main
def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--skip-tier1", action="store_true")
    ap.add_argument("--skip-tier2", action="store_true")
    ap.add_argument("--skip-tier3", action="store_true")
    ap.add_argument("--build-dir", default=str(DEFAULT_BUILD_DIR))
    ap.add_argument("--report", default=str(REPO_ROOT / "qa-report.json"))
    args = ap.parse_args()

    build_dir = Path(args.build_dir)
    res = Results()
    started = time.time()

    if not args.skip_tier1:
        tier1(res, build_dir)
    if not args.skip_tier2:
        tier2(res, build_dir)
    if not args.skip_tier3:
        tier3(res)

    elapsed = time.time() - started
    failures = res.failures()
    warnings = res.warnings()
    total_checks = sum(1 for items in res.tiers.values() for it in items
                       if it["kind"] == "check")

    print()
    print("================ QA SUMMARY ================")
    for tier in ("tier1", "tier2", "tier3"):
        items = [it for it in res.tiers[tier] if it["kind"] == "check"]
        passed = sum(1 for it in items if it["ok"])
        print(f"  {tier}: {passed}/{len(items)} checks passed")
    print(f"  total: {total_checks - len(failures)}/{total_checks} passed, "
          f"{len(warnings)} warnings, {elapsed:.1f}s")
    if warnings:
        # Many warnings repeat across languages/steps; print unique ones.
        seen = set()
        unique = []
        for w in warnings:
            key = (w["name"], w["detail"])
            if key not in seen:
                seen.add(key)
                unique.append(w)
        print(f"  warnings (non-fatal): {len(warnings)} total, {len(unique)} unique")
        for w in unique[:40]:
            print(f"    [{w['tier']}] {w['name']}: {w['detail'][:160]}")
        if len(unique) > 40:
            print(f"    ... and {len(unique) - 40} more unique (see qa-report.json)")
    if failures:
        print("  FAILURES:")
        for f in failures:
            print(f"    [{f['tier']}] {f['name']}: {f['detail'][:300]}")
    print(f"  RESULT: {'PASS' if not failures else 'FAIL'}")
    print("===========================================")

    report = {
        "ok": not failures,
        "elapsedSeconds": round(elapsed, 1),
        "summary": {
            "totalChecks": total_checks,
            "failed": len(failures),
            "warnings": len(warnings),
        },
        "tiers": res.tiers,
        "failures": failures,
    }
    report_path = Path(args.report)
    report_path.write_text(json.dumps(report, indent=2, ensure_ascii=False),
                           encoding="utf-8")
    print(f"  report written to {report_path}")
    return 0 if not failures else 1


if __name__ == "__main__":
    sys.exit(main())
