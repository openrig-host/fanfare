# Fanfare Manual i18n Pipeline (`tools/manual_i18n`)

Distributed, Git-coordinated translation pipeline for `docs/manual.html`.
Designed so multiple machines (local LLMs, Colab tunnels, cloud APIs, or IDE agents like Antigravity/ZCode/Mistral Vibe) can translate and review chapters in parallel with **zero merge conflicts**, **zero external Python dependencies** (Python 3.10+ stdlib only), and **automatic UI terminology alignment** with `i18n/<lang>.json`.

---

## 1. How It Works (4 Stages)

```text
docs/manual.html (canonical English source — the ONLY file edited by hand)
   │
   ▼  1. extract.py (deterministic, no LLM)
manual-i18n/
  ├── template.html          # CSS, JS, layout shell with {{SECTION:id}} slots
  ├── images.json            # [[IMG_N]] placeholder table (protects src/style/size)
  ├── manifest.json          # SHA-256 hash of every English chunk
  └── en/
      ├── 00-chrome.json     # <head> meta, nav labels, hero cards, footer, image alts
      ├── 01-workflow.html   # Inner HTML of <section id="workflow">
      └── ... 31-community.html
   │
   ▼  2. translate.py  (or in-session agent authoring)
manual-i18n/<lang>/
  ├── 00-chrome.json         + 00-chrome.meta.json
  ├── 01-workflow.html       + 01-workflow.meta.json
  └── ...
   │
   ▼  3. verify.py (mechanical gate) + qa.py (cross-model review)
   │
   ▼  4. build.py (deterministic reassembly)
docs/manual-<lang>.html      # Shares assets-readonly/ and screenshots; adds hreflang + switcher
```

### Why Sharded + Hash-Tracked?
1. **Zero Git merge conflicts:** Every `(language, chapter)` is its own file. Machine A can translate `de` chapters `01-15`, Machine B can translate `de` chapters `16-31`, and Machine C can translate `fr` all on the same branch.
2. **Incremental updates forever:** When `docs/manual.html` is edited later (e.g. a new v2.1 chapter or Quadra update), re-running `extract.py` updates `manifest.json`. Only chapters whose SHA-256 changed are flagged `STALE`; untouched chapters are never re-translated.
3. **Exact UI label consistency:** `translate.py` scans every English chapter for `<code>...</code>` and `A -> B` menu paths, matches them against `i18n/<lang>.json` (`byEn`), and injects a chapter-specific **Exact UI Labels** table into the prompt.
4. **Protected HTML structure:** `<img>` tags are replaced with `[[IMG_N]]` during extraction and restored during `build.py`, so LLMs cannot corrupt image paths, classes, or inline styles.

---

## 2. Quickstart Commands (Run from Repo Root)

### Check current status across all languages
```powershell
python tools/manual_i18n/status.py
```

### Re-extract English source after editing `docs/manual.html`
```powershell
python tools/manual_i18n/extract.py
```

### Pilot run (recommended first: 3 chapters in 1-2 languages)
Chapters `01` (`workflow`: prose + humor), `03` (`no-sound`: table), and `17` (`b3-organ`: heavy technical jargon):
```powershell
# Inspect the generated prompt + auto-injected UI glossary first (no API call)
python tools/manual_i18n/translate.py --lang de --chapters 01,03,17 --dry-run-prompt

# Translate using local LM Studio / Ollama / Colab tunnel (OpenAI-compatible endpoint)
python tools/manual_i18n/translate.py --lang de --chapters 01,03,17 `
  --base-url http://127.0.0.1:1234/v1 --model qwen3-32b

# Or using a cloud API (key read from env var, NEVER committed to git)
python tools/manual_i18n/translate.py --lang ja --chapters 01,03,17 `
  --base-url https://api.example.com/v1 --api-key-env MY_API_KEY --model my-model
```

### Run the mechanical verification gate
```powershell
python tools/manual_i18n/verify.py --lang de
python tools/manual_i18n/verify.py --all
```

### Run cross-model QA review (MUST use a different model than the translator)
```powershell
python tools/manual_i18n/qa.py --lang de --chapters 01,03,17 `
  --base-url https://api.example.com/v1 --api-key-env QA_API_KEY --model reviewer-model
```

### Build the final HTML manual(s)
```powershell
# Build a completed language -> docs/manual-de.html
python tools/manual_i18n/build.py --lang de

# Preview a partial pilot (untranslated chapters fall back to English)
python tools/manual_i18n/build.py --lang de --allow-partial

# Build all languages that pass verify.py
python tools/manual_i18n/build.py --all
```

---

## 3. Multi-Machine Git Workflow

No database or coordinator server is needed. Git *is* the work queue.

1. **Pull first on every machine:**
   ```powershell
   git pull --rebase --autostash
   python tools/manual_i18n/status.py
   ```
2. **Assign disjoint work** (by language or by chapter range):
   - Machine A: `python tools/manual_i18n/translate.py --lang de --chapters 00-15 --auto-commit --auto-push ...`
   - Machine B: `python tools/manual_i18n/translate.py --lang de --chapters 16-31 --auto-commit --auto-push ...`
   - Machine C: `python tools/manual_i18n/translate.py --lang fr,es --auto-commit --auto-push ...`
3. **Resume safely:** `translate.py` checks `<chunk>.meta.json` before every chapter. If `source_sha256` matches `manifest.json` and `gate == "PASS"`, it skips it automatically. Pass `--force` to redo a chapter from scratch.
4. **Never commit API keys:** Always pass `--api-key-env ENV_VAR_NAME` (keys live in OS environment variables only).

---

## 4. Model & Voice Rules (Lessons from UI i18n)

- **Avoid small local models (<= 9B, e.g. `qwen3.5-9b`) for final prose.** The manual relies on musician idioms and dry humor ("The Bass Player Incident", "From Newfoundland Fish Tunes to Baguettes", "The People's Key!"). Small models translate idioms literally and hallucinate technical terms, especially in `ja`, `ko`, `zh`, `el`, `hu`, `pl`, and `nl`.
- **Where local LLMs shine:** Strong 24B-35B+ local models (e.g. Qwen 32B/35B, Gemma 27B, Mistral Small 24B) are great for Western European drafts (`de`, `fr`, `es`, `pt`, `it`, `nl`) or running overnight QA checks.
- **Where frontier / Colab H100 models shine:** Non-Latin and complex European languages (`ja`, `ko`, `zh`, `el`, `pl`, `hu`, `tl`), and the cross-model `qa.py` review pass.
- **Voice rules:**
  - Plain, confident, musician-to-musician register (informal/direct where natural, matching the app's UI catalog).
  - Translate the *joke and intent* naturally rather than word-for-word.
  - **No em dashes** (`—` / `&mdash;`): use hyphens (` - `), colons, or parentheses. `verify.py` enforces this.
  - **Never translate** brand/product names (`Fanfare`, `Quadra`, `BLEEP-216`, `CoplanDX`, `HotelBar`, `Doo-B`, `Leslie`, `TONE3000`, `Ripchord`, `Kontakt`, `Omnisphere`), protocols/formats (`ASIO`, `WASAPI`, `CoreAudio`, `VST3`, `VST2`, `CLAP`, `LV2`, `AU`, `MIDI`, `CC`, `FOH`, `IEM`, `NAM`, `SF2`, `SFZ`, `WAV`, `MP3`), file extensions (`.orstrip`, `.json`, `.orset`, `.syx`, `.nam`, `.rpc`, `.bak`), or `#anchor` IDs.

---

## 5. Instructions for AI Agents (Antigravity / ZCode / Mistral Vibe)

If Dave points you at this folder and asks you to translate or review manual chapters:
1. Run `git pull --rebase --autostash` and `python tools/manual_i18n/status.py`.
2. If translating **in-session** (writing files directly instead of calling an external API):
   - Read the English source chunk in `manual-i18n/en/<chunk>` and run `python tools/manual_i18n/translate.py --lang <lang> --chapters <nn> --dry-run-prompt` to get the exact UI glossary and rules for that chapter.
   - Write the translated file to `manual-i18n/<lang>/<chunk>`.
   - Write `manual-i18n/<lang>/<chunk-stem>.meta.json` with `source_sha256` from `manual-i18n/manifest.json`, your model name, machine name, UTC timestamp, `"gate": "PENDING"`, `"qa": "PENDING"`.
   - Run `python tools/manual_i18n/verify.py --lang <lang> --update-meta` and fix every error until it passes with 0 errors.
3. Never edit `manual-i18n/en/*` directly; always edit `docs/manual.html` and re-run `extract.py`.
4. Never mark `"qa": "PASS"` for a chapter you translated yourself; QA must be run by a different model.
5. Keep `Source/Web/static/manual.html` (embedded offline manual) English-only so the app binary does not bloat.
