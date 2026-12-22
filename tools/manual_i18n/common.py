"""Shared paths, language metadata, hashing, and UI-glossary helpers for manual_i18n."""

from __future__ import annotations

import hashlib
import html
import json
import re
from pathlib import Path
from typing import Dict, List, Tuple

REPO_ROOT = Path(__file__).resolve().parents[2]
DOCS_DIR = REPO_ROOT / "docs"
SOURCE_MANUAL = DOCS_DIR / "manual.html"
UI_I18N_DIR = REPO_ROOT / "i18n"

MANUAL_I18N_DIR = REPO_ROOT / "manual-i18n"
EN_DIR = MANUAL_I18N_DIR / "en"
TEMPLATE_PATH = MANUAL_I18N_DIR / "template.html"
IMAGES_PATH = MANUAL_I18N_DIR / "images.json"
MANIFEST_PATH = MANUAL_I18N_DIR / "manifest.json"

# Languages known to Fanfare (auto-extended by any i18n/<lang>.json present)
DEFAULT_LANGUAGES: Dict[str, str] = {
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

# Tokens that must NEVER be translated or mangled when they appear in English source
PROTECTED_TOKENS: Tuple[str, ...] = (
    "Fanfare",
    "Quadra",
    "BLEEP-216",
    "CoplanDX",
    "HotelBar",
    "Doo-B",
    "Leslie",
    "TONE3000",
    "Ripchord",
    "ASIO",
    "WASAPI",
    "CoreAudio",
    "VST3",
    "VST2",
    "CLAP",
    "LV2",
    "MIDI",
    "FOH",
    "IEM",
    "NAM",
    "SF2",
    "SFZ",
    "WAV",
    "MP3",
    "FLAC",
    "WebSocket",
    "SoftAP",
    "EcoQoS",
    "PROCHOT",
    ".orstrip",
    ".orset",
    ".json",
    ".syx",
    ".nam",
    ".rpc",
    ".bak",
    ".vst3",
    ".wav",
    ".mp3",
)

# Extra brand/tech tokens that should stay intact in prompts (not all hard-gated)
PROMPT_KEEP_ENGLISH: Tuple[str, ...] = PROTECTED_TOKENS + (
    "AU",
    "DSP",
    "EQ",
    "LFO",
    "ADSR",
    "BPM",
    "BBD",
    "IR",
    "CC",
    "DCO",
    "SVF",
    "HPF",
    "LPF",
    "FM",
    "OS",
    "CPU",
    "RAM",
    "USB",
    "QR",
    "GitHub",
    "MainStage",
    "Brainspawn Forte",
    "Yamaha",
    "Roland",
    "Hammond",
    "Fender Rhodes",
    "Wurlitzer",
    "Kontakt",
    "Omnisphere",
    "Spacebar",
)


def sha256_text(text: str) -> str:
    """Stable SHA-256 of normalized LF UTF-8 text."""
    normalized = text.replace("\r\n", "\n").replace("\r", "\n")
    return hashlib.sha256(normalized.encode("utf-8")).hexdigest()


def read_json(path: Path) -> dict:
    return json.loads(path.read_text(encoding="utf-8"))


def write_json(path: Path, data: dict) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    text = json.dumps(data, ensure_ascii=False, indent=2) + "\n"
    path.write_text(text, encoding="utf-8", newline="\n")


def available_languages() -> Dict[str, str]:
    """Return lang_code -> native_name map from i18n/*.json + defaults."""
    langs = dict(DEFAULT_LANGUAGES)
    if UI_I18N_DIR.exists():
        for p in sorted(UI_I18N_DIR.glob("*.json")):
            try:
                data = read_json(p)
                code = data.get("_lang") or p.stem
                native = data.get("_native") or langs.get(code, code)
                langs[code] = native
            except Exception:
                pass
    return dict(sorted(langs.items()))


def load_ui_catalog(lang: str) -> Dict[str, str]:
    """Load English -> Target UI string map from i18n/<lang>.json (byEn)."""
    path = UI_I18N_DIR / f"{lang}.json"
    if not path.exists():
        return {}
    data = read_json(path)
    by_en = data.get("byEn")
    if isinstance(by_en, dict):
        return {str(k): str(v) for k, v in by_en.items()}
    # Merged catalogs from the kit's verify_catalog.py store a flat map under "strings".
    strings = data.get("strings")
    if isinstance(strings, dict):
        return {str(k): str(v) for k, v in strings.items()}
    return {}


def _clean_ui_candidate(raw: str) -> str:
    """Unescape HTML entities and collapse whitespace for UI catalog lookup."""
    text = re.sub(r"<[^>]+>", "", raw)
    text = html.unescape(text)
    text = re.sub(r"\s+", " ", text).strip()
    return text


def build_chapter_glossary(en_text: str, lang: str, max_entries: int = 80) -> List[Tuple[str, str]]:
    """Find UI strings referenced in an English chapter that exist in i18n/<lang>.json.

    Matches:
      - Exact or case-insensitive <code>...</code> spans
      - Segments split on menu arrows ('->' / '→' / '&rarr;')
      - <strong>...</strong> labels that match UI controls
    """
    by_en = load_ui_catalog(lang)
    if not by_en:
        return []

    lower_map: Dict[str, Tuple[str, str]] = {}
    for en_k, tr_v in by_en.items():
        k_norm = en_k.strip()
        if not k_norm or k_norm == tr_v.strip():
            # Skip identical pass-throughs unless they are multi-word
            if " " not in k_norm and len(k_norm) <= 4:
                continue
        lower_map.setdefault(k_norm.lower(), (k_norm, tr_v))

    candidates: List[str] = []
    for pat in (r"<code>(.*?)</code>", r"<strong>(.*?)</strong>"):
        for m in re.finditer(pat, en_text, flags=re.DOTALL | re.IGNORECASE):
            cleaned = _clean_ui_candidate(m.group(1))
            if not cleaned:
                continue
            candidates.append(cleaned)
            # Split menu paths like "File → Build song from strips..."
            for sep in ("→", "->", "·", "/"):
                if sep in cleaned:
                    for part in cleaned.split(sep):
                        p = part.strip()
                        if p:
                            candidates.append(p)

    # Also check JSON values if en_text is a JSON string
    if en_text.lstrip().startswith("{"):
        try:
            obj = json.loads(en_text)
            for s in _iter_json_strings(obj):
                candidates.append(s.strip())
        except Exception:
            pass

    found: Dict[str, Tuple[str, str]] = {}
    for cand in candidates:
        key = cand.lower()
        if key in lower_map and key not in found:
            found[key] = lower_map[key]
            if len(found) >= max_entries:
                break

    return sorted(found.values(), key=lambda pair: pair[0].lower())


def _iter_json_strings(obj) -> List[str]:
    out: List[str] = []
    if isinstance(obj, str):
        out.append(obj)
    elif isinstance(obj, dict):
        for v in obj.values():
            out.extend(_iter_json_strings(v))
    elif isinstance(obj, list):
        for v in obj:
            out.extend(_iter_json_strings(v))
    return out


def load_manifest() -> dict:
    if not MANIFEST_PATH.exists():
        raise FileNotFoundError(
            f"Missing {MANIFEST_PATH}. Run 'python tools/manual_i18n/extract.py' first."
        )
    return read_json(MANIFEST_PATH)


def meta_path_for(lang_dir: Path, filename: str) -> Path:
    stem = Path(filename).stem
    return lang_dir / f"{stem}.meta.json"


def parse_chapter_filter(spec: str | None, chunks: List[dict]) -> List[dict]:
    """Parse --chapters specs like '01,03,17' or '01-15' or '00-31' or 'workflow,quadra'."""
    if not spec:
        return list(chunks)
    selected_indices = set()
    selected_ids = set()
    for part in spec.split(","):
        part = part.strip()
        if not part:
            continue
        if re.fullmatch(r"\d+-\d+", part):
            lo, hi = (int(x) for x in part.split("-"))
            for i in range(lo, hi + 1):
                selected_indices.add(i)
        elif part.isdigit():
            selected_indices.add(int(part))
        else:
            selected_ids.add(part.lower())

    out = []
    for ch in chunks:
        if ch["index"] in selected_indices or ch["id"].lower() in selected_ids:
            out.append(ch)
    return out
