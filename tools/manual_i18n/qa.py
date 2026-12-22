#!/usr/bin/env python3
"""Cross-model QA reviewer for translated manual-i18n chunks."""

from __future__ import annotations

import argparse
import json
import os
import re
import socket
import sys
import urllib.error
import urllib.request
from datetime import datetime, timezone
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from common import (
    EN_DIR,
    MANUAL_I18N_DIR,
    available_languages,
    build_chapter_glossary,
    load_manifest,
    meta_path_for,
    parse_chapter_filter,
    read_json,
    write_json,
)
from verify import verify_chunk


def _call_qa(
    base_url: str,
    model: str,
    api_key: str,
    system_prompt: str,
    user_prompt: str,
    timeout: int,
) -> dict:
    url = base_url.rstrip("/") + "/chat/completions"
    payload = {
        "model": model,
        "temperature": 0.1,
        "messages": [
            {"role": "system", "content": system_prompt},
            {"role": "user", "content": user_prompt},
        ],
    }
    headers = {"Content-Type": "application/json"}
    if api_key:
        headers["Authorization"] = f"Bearer {api_key}"

    req = urllib.request.Request(
        url,
        data=json.dumps(payload).encode("utf-8"),
        headers=headers,
        method="POST",
    )
    with urllib.request.urlopen(req, timeout=timeout) as resp:
        data = json.loads(resp.read().decode("utf-8"))

    content = data["choices"][0]["message"]["content"]
    content = re.sub(r"<think>.*?</think>", "", content, flags=re.DOTALL).strip()
    m = re.match(r"^```[a-zA-Z0-9_-]*\s*\n(.*?)\n```\s*$", content, flags=re.DOTALL)
    if m:
        content = m.group(1).strip()
    return json.loads(content)


def main() -> int:
    parser = argparse.ArgumentParser(description="Run cross-model QA review on translated manual chunks.")
    parser.add_argument("--lang", required=True, help="Comma-separated language codes (e.g. de)")
    parser.add_argument("--chapters", help="Optional chapter filter (e.g. 01,03,17)")
    parser.add_argument("--base-url", required=True, help="OpenAI-compatible base URL")
    parser.add_argument("--model", required=True, help="Reviewer model name (must differ from translator)")
    parser.add_argument("--api-key-env", default="", help="Env var name for API key")
    parser.add_argument("--timeout", type=int, default=240, help="HTTP timeout in seconds")
    parser.add_argument("--allow-same-model", action="store_true", help="Override different-model safety check")
    parser.add_argument("--force", action="store_true", help="Re-run QA even if already PASS")
    args = parser.parse_args()

    manifest = load_manifest()
    chunks = parse_chapter_filter(args.chapters, manifest["chunks"])
    lang_map = available_languages()
    langs = [x.strip() for x in args.lang.split(",") if x.strip()]
    api_key = os.environ.get(args.api_key_env, "") if args.api_key_env else ""
    machine = os.environ.get("COMPUTERNAME") or socket.gethostname()

    for lang in langs:
        lang_native = lang_map.get(lang, lang)
        lang_dir = MANUAL_I18N_DIR / lang
        qa_dir = lang_dir / "qa"
        qa_dir.mkdir(parents=True, exist_ok=True)

        for ch in chunks:
            status, errs, _ = verify_chunk(lang, ch)
            if status != "PASS":
                print(f"[{lang}] {ch['file']}: SKIP QA (mechanical gate is {status})")
                continue

            m_path = meta_path_for(lang_dir, ch["file"])
            meta = read_json(m_path) if m_path.exists() else {}
            if not args.force and meta.get("qa") == "PASS":
                print(f"[{lang}] {ch['file']}: SKIP (already QA PASS)")
                continue

            tr_model = meta.get("model", "")
            if not args.allow_same_model and tr_model and tr_model.lower() == args.model.lower():
                print(
                    f"[{lang}] {ch['file']}: REFUSED (translator model '{tr_model}' == QA model '{args.model}'). "
                    "Use a different model or --allow-same-model."
                )
                continue

            en_text = (EN_DIR / ch["file"]).read_text(encoding="utf-8")
            tr_text = (lang_dir / ch["file"]).read_text(encoding="utf-8")
            glossary = build_chapter_glossary(en_text, lang)
            glossary_lines = "\n".join(f'  - "{en}" -> "{tr}"' for en, tr in glossary)

            system_prompt = (
                f"You are a senior audio/MIDI technical translator reviewing a {lang_native} ({lang}) "
                "translation of a chapter from the Fanfare live-performance VST host manual.\n"
                "Check ONLY for real defects:\n"
                "1. Mistranslated audio/MIDI/stage terms (e.g. solo, mute, drawbar, preamp, buffer, hotplug, sustain).\n"
                "2. UI button/menu names that contradict the provided UI glossary.\n"
                "3. Dropped or inverted safety warnings (Panic, AC Power Brick, IEM-only, mute states).\n"
                "4. Awkward literal translations of idioms/humor or broken grammar.\n"
                "Do NOT nitpick stylistic preferences that are natural and accurate.\n\n"
                "Return ONLY valid JSON with this exact schema:\n"
                '{"verdict": "PASS" | "FIX", "summary": "1 sentence", '
                '"issues": [{"severity": "high" | "medium" | "low", "quote": "...", "problem": "...", "suggestion": "..."}]}'
            )
            user_prompt = (
                f"UI GLOSSARY ({lang}):\n{glossary_lines or '(none)'}\n\n"
                f"=== ENGLISH SOURCE ===\n{en_text}\n\n"
                f"=== {lang.upper()} TRANSLATION ===\n{tr_text}"
            )

            print(f"[{lang}] {ch['file']}: reviewing via {args.model}...")
            report = _call_qa(args.base_url, args.model, api_key, system_prompt, user_prompt, args.timeout)
            report["chunk"] = ch["file"]
            report["lang"] = lang
            report["source_sha256"] = ch["sha256"]
            report["qa_model"] = args.model
            report["qa_machine"] = machine
            report["qa_utc"] = datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")

            write_json(qa_dir / f"{Path(ch['file']).stem}.qa.json", report)

            high_issues = [i for i in report.get("issues", []) if i.get("severity") == "high"]
            verdict = "PASS" if (report.get("verdict") == "PASS" and not high_issues) else "FIX"
            meta["qa"] = verdict
            meta["qa_model"] = args.model
            meta["qa_utc"] = report["qa_utc"]
            meta["qa_issue_count"] = len(report.get("issues", []))
            write_json(m_path, meta)

            print(
                f"[{lang}] {ch['file']}: QA {verdict} "
                f"({len(report.get('issues', []))} issues, {len(high_issues)} high)"
            )

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
