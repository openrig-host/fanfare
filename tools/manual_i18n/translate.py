#!/usr/bin/env python3
"""OpenAI-compatible chapter translator for manual-i18n (works with LM Studio, Ollama, Colab, cloud APIs)."""

from __future__ import annotations

import argparse
import json
import os
import re
import socket
import subprocess
import sys
import urllib.error
import urllib.request
from datetime import datetime, timezone
from pathlib import Path
from typing import List, Tuple

sys.path.insert(0, str(Path(__file__).resolve().parent))
from common import (
    EN_DIR,
    MANUAL_I18N_DIR,
    PROMPT_KEEP_ENGLISH,
    REPO_ROOT,
    available_languages,
    build_chapter_glossary,
    load_manifest,
    meta_path_for,
    parse_chapter_filter,
    read_json,
    write_json,
)
from verify import verify_chunk


def _strip_code_fence(text: str) -> str:
    s = text.strip()
    m = re.match(r"^```[a-zA-Z0-9_-]*\s*\n(.*?)\n```\s*$", s, flags=re.DOTALL)
    return m.group(1).strip() if m else s


def _call_chat(
    base_url: str,
    model: str,
    api_key: str,
    system_prompt: str,
    user_prompt: str,
    temperature: float,
    timeout: int,
) -> str:
    url = base_url.rstrip("/") + "/chat/completions"
    payload = {
        "model": model,
        "temperature": temperature,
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
    try:
        with urllib.request.urlopen(req, timeout=timeout) as resp:
            data = json.loads(resp.read().decode("utf-8"))
    except urllib.error.HTTPError as e:
        body = e.read().decode("utf-8", errors="replace")[:500]
        raise RuntimeError(f"HTTP {e.code} from {url}: {body}") from e
    except Exception as e:
        raise RuntimeError(f"Request failed for {url}: {e}") from e

    choices = data.get("choices") or []
    if not choices:
        raise RuntimeError(f"Empty choices in response: {data}")
    content = choices[0].get("message", {}).get("content", "")
    # Strip any <think>...</think> blocks emitted by reasoning models
    content = re.sub(r"<think>.*?</think>", "", content, flags=re.DOTALL).strip()
    return _strip_code_fence(content)


def build_prompts(lang: str, lang_native: str, chunk: dict, en_text: str) -> Tuple[str, str]:
    glossary = build_chapter_glossary(en_text, lang)
    glossary_lines = "\n".join(f'  - "{en}" -> "{tr}"' for en, tr in glossary)
    glossary_block = (
        f"EXACT UI LABELS FROM FANFARE'S {lang.upper()} CATALOG (use these exact labels when referencing UI controls):\n"
        f"{glossary_lines}\n"
        if glossary_lines
        else "No direct UI catalog matches in this chunk.\n"
    )
    keep_list = ", ".join(PROMPT_KEEP_ENGLISH)

    if chunk["kind"] == "chrome":
        format_rule = (
            "Return ONLY valid JSON with the EXACT same keys, nav_items IDs/order, hero card hrefs/order, "
            "and img_alts keys. Translate only the human-readable string values (and HTML text inside "
            "intro_html/desc_html/footer_html while preserving all tags and hrefs). Do NOT wrap in markdown fences."
        )
    else:
        format_rule = (
            "Return ONLY the translated HTML fragment. Preserve EVERY HTML tag, attribute, class, "
            "table structure, href=\"#...\" anchor, external URL, and [[IMG_N]] placeholder EXACTLY as in English. "
            "Do NOT add <html>, <body>, <section>, or markdown ``` fences."
        )

    system_prompt = (
        f"You are translating the Fanfare live-performance VST host Stage Survival Manual from English "
        f"into {lang_native} ({lang}).\n\n"
        "VOICE & STYLE:\n"
        "- Plain, confident, musician-to-musician register (natural and practical, never robotic).\n"
        "- Translate dry humor, stage stories, and idioms naturally into the target language rather than word-for-word.\n"
        "- NEVER use em dashes (— or &mdash;); use ' - ', colons, or parentheses instead.\n"
        f"- NEVER translate these brand/tech/format tokens: {keep_list}.\n"
        "- Keep all keyboard shortcuts, MIDI CC numbers, note names (C1-B1, C#7), dB/ms/Hz values, and file paths intact.\n\n"
        f"{glossary_block}\n"
        f"OUTPUT FORMAT:\n{format_rule}\n"
    )

    user_prompt = (
        f"Translate chunk {chunk['index']:02d} ({chunk['id']}) into {lang_native} ({lang}):\n\n"
        f"{en_text}"
    )
    return system_prompt, user_prompt


def _git_commit_and_push(paths: List[Path], message: str, push: bool) -> None:
    rel_paths = [str(p.relative_to(REPO_ROOT)) for p in paths]
    subprocess.run(["git", "-C", str(REPO_ROOT), "add", "--", *rel_paths], check=True)
    res = subprocess.run(
        ["git", "-C", str(REPO_ROOT), "diff", "--cached", "--quiet"],
        check=False,
    )
    if res.returncode == 0:
        return
    subprocess.run(["git", "-C", str(REPO_ROOT), "commit", "-m", message], check=True)
    if push:
        subprocess.run(
            ["git", "-C", str(REPO_ROOT), "pull", "--rebase", "--autostash"],
            check=True,
        )
        subprocess.run(["git", "-C", str(REPO_ROOT), "push"], check=True)


def main() -> int:
    parser = argparse.ArgumentParser(description="Translate manual-i18n chunks using an OpenAI-compatible LLM.")
    parser.add_argument("--lang", required=True, help="Comma-separated language codes (e.g. de or de,fr)")
    parser.add_argument("--chapters", help="Chapter filter (e.g. 01,03,17 or 00-15 or workflow,quadra)")
    parser.add_argument("--base-url", default="http://127.0.0.1:1234/v1", help="OpenAI-compatible base URL")
    parser.add_argument("--model", default="", help="Model name to send to endpoint")
    parser.add_argument("--api-key-env", default="", help="Name of env var holding API key (optional for local)")
    parser.add_argument("--temperature", type=float, default=0.2, help="Sampling temperature (default 0.2)")
    parser.add_argument("--timeout", type=int, default=240, help="HTTP timeout per chapter in seconds")
    parser.add_argument("--force", action="store_true", help="Re-translate even if chunk already passed gate")
    parser.add_argument("--dry-run-prompt", action="store_true", help="Print system/user prompt + glossary and exit")
    parser.add_argument("--auto-commit", action="store_true", help="Git commit each passing chapter")
    parser.add_argument("--auto-push", action="store_true", help="Git pull --rebase && push after each commit")
    args = parser.parse_args()

    manifest = load_manifest()
    chunks = parse_chapter_filter(args.chapters, manifest["chunks"])
    lang_map = available_languages()
    langs = [x.strip() for x in args.lang.split(",") if x.strip()]
    api_key = os.environ.get(args.api_key_env, "") if args.api_key_env else ""
    machine = os.environ.get("COMPUTERNAME") or socket.gethostname()

    if not args.dry_run_prompt and not args.model:
        parser.error("--model is required unless --dry-run-prompt is set")

    for lang in langs:
        lang_native = lang_map.get(lang, lang)
        lang_dir = MANUAL_I18N_DIR / lang
        lang_dir.mkdir(parents=True, exist_ok=True)

        for ch in chunks:
            en_path = EN_DIR / ch["file"]
            tr_path = lang_dir / ch["file"]
            m_path = meta_path_for(lang_dir, ch["file"])
            en_text = en_path.read_text(encoding="utf-8")

            sys_p, usr_p = build_prompts(lang, lang_native, ch, en_text)
            if args.dry_run_prompt:
                print("=" * 72)
                print(f"PROMPT PREVIEW: [{lang}] {ch['file']}")
                print("=" * 72)
                print("--- SYSTEM ---")
                print(sys_p)
                print("--- USER (first 400 chars) ---")
                print(usr_p[:400] + ("..." if len(usr_p) > 400 else ""))
                continue

            if not args.force and tr_path.exists() and m_path.exists():
                meta = read_json(m_path)
                if meta.get("source_sha256") == ch["sha256"] and meta.get("gate") == "PASS":
                    print(f"[{lang}] {ch['file']}: SKIP (up-to-date & gate PASS)")
                    continue

            print(f"[{lang}] {ch['file']}: translating ({ch['words']} words) via {args.model}...")
            out = _call_chat(
                args.base_url, args.model, api_key, sys_p, usr_p, args.temperature, args.timeout
            )
            tr_path.write_text(out + "\n", encoding="utf-8", newline="\n")

            meta = {
                "chunk": ch["file"],
                "id": ch["id"],
                "lang": lang,
                "source_sha256": ch["sha256"],
                "model": args.model,
                "machine": machine,
                "updated_utc": datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
                "gate": "PENDING",
                "qa": "PENDING",
            }
            write_json(m_path, meta)

            status, errs, warns = verify_chunk(lang, ch, update_meta=True)
            if status == "FAIL":
                print(f"[{lang}] {ch['file']}: gate FAIL ({len(errs)} errors) - retrying once with feedback...")
                retry_user = (
                    f"{usr_p}\n\n"
                    "YOUR PREVIOUS OUTPUT FAILED MECHANICAL VERIFICATION. Fix ALL of these errors:\n"
                    + "\n".join(f"- {e}" for e in errs)
                    + "\n\nPrevious output to repair:\n"
                    + out
                )
                out2 = _call_chat(
                    args.base_url, args.model, api_key, sys_p, retry_user, args.temperature, args.timeout
                )
                tr_path.write_text(out2 + "\n", encoding="utf-8", newline="\n")
                status, errs, warns = verify_chunk(lang, ch, update_meta=True)

            print(f"[{lang}] {ch['file']}: {status} (errors={len(errs)}, warnings={len(warns)})")
            for e in errs:
                print(f"  ERROR: {e}")

            if status == "PASS" and args.auto_commit:
                _git_commit_and_push(
                    [tr_path, m_path],
                    f"docs(manual-i18n): {lang} {ch['file']} ({args.model})",
                    push=args.auto_push,
                )

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
