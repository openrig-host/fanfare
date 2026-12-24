#!/usr/bin/env python3
"""Reassemble docs/manual-<lang>.html from manual-i18n/template.html and translated chunks."""

from __future__ import annotations

import argparse
import html
import re
import sys
from pathlib import Path
from typing import Dict, List

sys.path.insert(0, str(Path(__file__).resolve().parent))
from common import (
    DOCS_DIR,
    EN_DIR,
    IMAGES_PATH,
    MANUAL_I18N_DIR,
    TEMPLATE_PATH,
    available_languages,
    load_manifest,
    read_json,
)
from verify import verify_chunk

IMG_PLACEHOLDER_RE = re.compile(r"\[\[IMG_\d+\]\]")
BASE_URL = "https://openrig-host.github.io/fanfare"


IMG_SRC_RE = re.compile(r'src="([^"]+)"')


CONSOLE_MAP_HOTSPOTS = """\t\t\t\t\t\t\t\t\t\t\t<button type="button" class="console-hotspot" data-zone="0" style="left:0.5%; top:0.6%; width:49%; height:5.8%;"><span class="console-pin">1</span></button>
\t\t\t\t\t\t\t\t\t\t\t<button type="button" class="console-hotspot" data-zone="1" style="left:50%; top:0.6%; width:49.4%; height:5.8%;"><span class="console-pin">2</span></button>
\t\t\t\t\t\t\t\t\t\t\t<button type="button" class="console-hotspot" data-zone="2" style="left:0.5%; top:6.7%; width:98.9%; height:4.4%;"><span class="console-pin">3</span></button>
\t\t\t\t\t\t\t\t\t\t\t<button type="button" class="console-hotspot" data-zone="3" style="left:0.4%; top:11.6%; width:3.0%; height:82.5%;"><span class="console-pin">4</span></button>
\t\t\t\t\t\t\t\t\t\t\t<button type="button" class="console-hotspot" data-zone="4" style="left:3.6%; top:11.6%; width:17.4%; height:82.5%;"><span class="console-pin">5</span></button>
\t\t\t\t\t\t\t\t\t\t\t<button type="button" class="console-hotspot" data-zone="5" style="left:21.3%; top:11.6%; width:32.2%; height:14.5%;"><span class="console-pin">6</span></button>
\t\t\t\t\t\t\t\t\t\t\t<button type="button" class="console-hotspot" data-zone="6" style="left:21.3%; top:26.5%; width:32.2%; height:39.0%;"><span class="console-pin">7</span></button>
\t\t\t\t\t\t\t\t\t\t\t<button type="button" class="console-hotspot" data-zone="7" style="left:21.3%; top:65.8%; width:32.2%; height:12.2%;"><span class="console-pin">8</span></button>
\t\t\t\t\t\t\t\t\t\t\t<button type="button" class="console-hotspot" data-zone="8" style="left:21.3%; top:78.3%; width:32.2%; height:7.5%;"><span class="console-pin">9</span></button>
\t\t\t\t\t\t\t\t\t\t\t<button type="button" class="console-hotspot" data-zone="9" style="left:21.3%; top:86.1%; width:32.2%; height:8.0%;"><span class="console-pin">10</span></button>
\t\t\t\t\t\t\t\t\t\t\t<button type="button" class="console-hotspot" data-zone="10" style="left:54.0%; top:11.6%; width:20.6%; height:82.5%;"><span class="console-pin">11</span></button>
\t\t\t\t\t\t\t\t\t\t\t<button type="button" class="console-hotspot" data-zone="11" style="left:75.0%; top:11.6%; width:7.2%; height:82.5%;"><span class="console-pin">12</span></button>
\t\t\t\t\t\t\t\t\t\t\t<button type="button" class="console-hotspot" data-zone="12" style="left:82.5%; top:11.6%; width:11.0%; height:82.5%;"><span class="console-pin">13</span></button>
\t\t\t\t\t\t\t\t\t\t\t<button type="button" class="console-hotspot" data-zone="13" style="left:93.8%; top:11.6%; width:5.7%; height:82.5%;"><span class="console-pin">14</span></button>
\t\t\t\t\t\t\t\t\t\t\t<button type="button" class="console-hotspot" data-zone="14" style="left:0.5%; top:94.5%; width:98.9%; height:5.2%;"><span class="console-pin">15</span></button>"""


def _render_console_map_wrapper(img_tag: str) -> str:
    return (
        '<div class="image fit">\n'
        '\t\t\t\t\t\t\t\t\t\t<div class="console-map-wrap" id="consoleMap">\n'
        f'\t\t\t\t\t\t\t\t\t\t\t{img_tag}\n'
        f'{CONSOLE_MAP_HOTSPOTS}\n'
        '\t\t\t\t\t\t\t\t\t\t</div>\n'
        '\t\t\t\t\t\t\t\t\t\t<div class="console-map-hintbar" id="consoleMapHint">Interactive Console Map - click any numbered zone (1-15) for a detailed pop-up &amp; chapter link</div>\n'
        '\t\t\t\t\t\t\t\t\t\t<div class="console-inspector" id="consoleInspector" role="dialog" aria-live="polite" aria-label="Console zone details">\n'
        '\t\t\t\t\t\t\t\t\t\t\t<div class="console-inspector-head">\n'
        '\t\t\t\t\t\t\t\t\t\t\t\t<span class="console-inspector-badge" id="ciBadge">ZONE 1 OF 15</span>\n'
        '\t\t\t\t\t\t\t\t\t\t\t\t<div class="console-inspector-nav">\n'
        '\t\t\t\t\t\t\t\t\t\t\t\t\t<button type="button" id="ciPrev">&larr; Prev</button>\n'
        '\t\t\t\t\t\t\t\t\t\t\t\t\t<button type="button" id="ciNext">Next &rarr;</button>\n'
        '\t\t\t\t\t\t\t\t\t\t\t\t\t<button type="button" class="console-inspector-close" id="ciClose" aria-label="Close">&times;</button>\n'
        '\t\t\t\t\t\t\t\t\t\t\t\t</div>\n'
        '\t\t\t\t\t\t\t\t\t\t\t</div>\n'
        '\t\t\t\t\t\t\t\t\t\t\t<div class="console-inspector-title" id="ciTitle"></div>\n'
        '\t\t\t\t\t\t\t\t\t\t\t<p class="console-inspector-desc" id="ciDesc"></p>\n'
        '\t\t\t\t\t\t\t\t\t\t\t<ul class="console-inspector-bullets" id="ciBullets" style="display:none;"></ul>\n'
        '\t\t\t\t\t\t\t\t\t\t\t<div class="console-inspector-actions">\n'
        '\t\t\t\t\t\t\t\t\t\t\t\t<a class="console-inspector-link" id="ciLink" href="#main-mixer">Open Chapter &rarr;</a>\n'
        '\t\t\t\t\t\t\t\t\t\t\t</div>\n'
        '\t\t\t\t\t\t\t\t\t\t</div>\n'
        '\t\t\t\t\t\t\t\t\t</div>'
    )


def _restore_images(
    section_html: str,
    images: Dict[str, dict],
    img_alts: Dict[str, str],
    img_captions: Dict[str, str],
    lang: str = "en",
) -> str:
    if "<span class=\"image fit\">[[IMG_1]]</span>" in section_html and "[[IMG_1]]" in images:
        info = images["[[IMG_1]]"]
        alt = img_alts.get("[[IMG_1]]") or info.get("en_alt", "")
        alt_escaped = html.escape(alt, quote=True)
        attrs = info["attrs_no_alt"]
        if lang != "en":
            src_match = IMG_SRC_RE.search(attrs)
            if src_match:
                orig_src = src_match.group(1)
                localized_rel = Path("screenshots") / lang / Path(orig_src).name
                if (DOCS_DIR / localized_rel).is_file():
                    attrs = IMG_SRC_RE.sub(
                        f'src="{localized_rel.as_posix()}"', attrs, count=1
                    )
        img_tag = f'<img {attrs} alt="{alt_escaped}" />'
        section_html = section_html.replace(
            '<span class="image fit">[[IMG_1]]</span>',
            _render_console_map_wrapper(img_tag),
            1,
        )

    def repl(match: re.Match) -> str:
        token = match.group(0)
        info = images.get(token)
        if not info:
            return token
        alt = img_alts.get(token) or info.get("en_alt", "")
        alt_escaped = html.escape(alt, quote=True)
        attrs = info["attrs_no_alt"]
        if lang != "en":
            src_match = IMG_SRC_RE.search(attrs)
            if src_match:
                orig_src = src_match.group(1)
                localized_rel = Path("screenshots") / lang / Path(orig_src).name
                if (DOCS_DIR / localized_rel).is_file():
                    attrs = IMG_SRC_RE.sub(
                        f'src="{localized_rel.as_posix()}"', attrs, count=1
                    )
        out = f'<img {attrs} alt="{alt_escaped}" />'
        caption = img_captions.get(token) or ""
        if caption:
            out += f'<span class="img-caption">{html.escape(caption)}</span>'
        return out

    return IMG_PLACEHOLDER_RE.sub(repl, section_html)


def _render_nav(nav_items: List[dict]) -> str:
    lines = []
    for item in nav_items:
        cls = f' class="{item["class"]}"' if item.get("class") else ""
        label = html.escape(item["label"])
        lines.append(f'\t\t\t\t\t\t<li><a href="#{item["id"]}"{cls}>{label}</a></li>')
    return "\n".join(lines)


def _render_hero(hero: dict) -> str:
    title = html.escape(hero["title"])
    intro = hero["intro_html"]
    card_lines = []
    for c in hero["cards"]:
        c_title = html.escape(c["title"])
        card_lines.append(
            f'\t\t\t\t\t\t\t\t<a class="manual-card" href="#{c["href"]}">'
            f'<h3>{c_title} <span class="arrow">&rarr;</span></h3>'
            f'<p>{c["desc_html"]}</p></a>'
        )
    cards_block = "\n".join(card_lines)
    return (
        f"\t\t\t\t\t\t\t<h1>{title}</h1>\n"
        f"\t\t\t\t\t\t\t<p>{intro}</p>\n"
        f'\t\t\t\t\t\t\t<div class="manual-cards">\n'
        f"{cards_block}\n"
        f"\t\t\t\t\t\t\t</div>"
    )


def _render_hreflang(current_lang: str, built_langs: List[str]) -> str:
    canonical_file = "manual.html" if current_lang == "en" else f"manual-{current_lang}.html"
    lines = [
        f'<link rel="canonical" href="{BASE_URL}/{canonical_file}" />',
        f'\t\t<link rel="alternate" hreflang="x-default" href="{BASE_URL}/manual.html" />',
        f'\t\t<link rel="alternate" hreflang="en" href="{BASE_URL}/manual.html" />',
    ]
    for code in sorted(built_langs):
        if code == "en":
            continue
        lines.append(
            f'\t\t<link rel="alternate" hreflang="{code}" href="{BASE_URL}/manual-{code}.html" />'
        )
    return "\n".join(lines)


def _render_site_links(lang: str) -> str:
    home_href = "index.html" if lang == "en" else f"index-{lang}.html"
    dl_href = f"{home_href}#download"
    genie_href = "help.html" if lang == "en" else f"help.html?lang={lang}"

    home_lbl = "Home"
    dl_lbl = "Download"
    genie_lbl = "Stage Genie"

    if lang != "en":
        site_path = DOCS_DIR / "site-i18n.json"
        help_path = DOCS_DIR / "help-i18n.json"
        if help_path.is_file():
            help_data = read_json(help_path)
            if isinstance(help_data.get(lang), dict):
                home_lbl = help_data[lang].get("navHome") or home_lbl
        if site_path.is_file():
            site_data = read_json(site_path)
            nav = (site_data.get(lang) or {}).get("nav") or {}
            dl_lbl = nav.get("download") or dl_lbl
            genie_lbl = nav.get("genie") or genie_lbl

    return (
        '<div class="sidebar-quick-links">'
        f'<a href="{home_href}">{html.escape(home_lbl)}</a>'
        f'<a class="ql-download" href="{dl_href}">{html.escape(dl_lbl)}</a>'
        f'<a href="{genie_href}">{html.escape(genie_lbl)}</a>'
        '</div>'
    )


def _render_lang_switcher(current_lang: str, built_langs: List[str], lang_names: Dict[str, str]) -> str:
    options = []
    all_codes = ["en"] + sorted(c for c in built_langs if c != "en")
    for code in all_codes:
        if code != "en" and code != current_lang and not (DOCS_DIR / f"manual-{code}.html").is_file():
            continue
        href = "manual.html" if code == "en" else f"manual-{code}.html"
        label = "English" if code == "en" else lang_names.get(code, code)
        sel = " selected" if code == current_lang else ""
        options.append(f'<option value="{href}"{sel}>{html.escape(label)}</option>')
    opts_html = "".join(options)
    return (
        '<label class="lang-row" for="lang-switcher">'
        '<span class="lang-label">'
        '<svg viewBox="0 0 24 24" width="13" height="13" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">'
        '<circle cx="12" cy="12" r="10"/><path d="M2 12h20"/><path d="M12 2a15.3 15.3 0 0 1 4 10 15.3 15.3 0 0 1-4 10 15.3 15.3 0 0 1-4-10 15.3 15.3 0 0 1 4-10z"/>'
        '</svg>'
        '<span>Language</span>'
        '</span>'
        '<select id="lang-switcher" aria-label="Change language" '
        'onchange="if(this.value) window.location.href=this.value;">'
        f"{opts_html}</select>"
        '</label>'
    )


def build_language(
    lang: str,
    built_langs: List[str],
    allow_partial: bool = False,
    output_path: Path | None = None,
) -> Path:
    manifest = load_manifest()
    template = TEMPLATE_PATH.read_text(encoding="utf-8")
    images = read_json(IMAGES_PATH)
    en_chrome = read_json(EN_DIR / "00-chrome.json")
    lang_names = available_languages()

    lang_dir = EN_DIR if lang == "en" else (MANUAL_I18N_DIR / lang)

    # Gate check first
    if lang != "en":
        failures = []
        missing = []
        for ch in manifest["chunks"]:
            status, errs, _ = verify_chunk(lang, ch)
            if status == "FAIL":
                failures.append((ch["file"], errs))
            elif status == "MISSING":
                missing.append(ch["file"])
        if failures:
            msg = "\n".join(f"  {f}: {e}" for f, e in failures[:10])
            raise RuntimeError(f"Refusing to build [{lang}] - {len(failures)} chunk(s) failed verify.py:\n{msg}")
        if missing and not allow_partial:
            raise RuntimeError(
                f"Refusing to build [{lang}] - {len(missing)} chunk(s) missing. "
                "Use --allow-partial to preview with English fallback."
            )

    # Chrome (fallback to English if partial)
    chrome_path = lang_dir / "00-chrome.json"
    chrome = read_json(chrome_path) if chrome_path.exists() else en_chrome
    img_alts = dict(en_chrome.get("img_alts", {}))
    img_alts.update(chrome.get("img_alts", {}))
    img_captions = dict(en_chrome.get("img_captions", {}))
    img_captions.update(chrome.get("img_captions", {}))

    out = template
    out = out.replace("{{LANG}}", lang)
    out = out.replace("{{META_TITLE}}", html.escape(chrome["meta_title"]))
    out = out.replace("{{META_DESCRIPTION}}", html.escape(chrome["meta_description"], quote=True))
    out = out.replace("{{OG_TITLE}}", html.escape(chrome["og_title"], quote=True))
    out = out.replace("{{OG_DESCRIPTION}}", html.escape(chrome["og_description"], quote=True))
    out = out.replace("{{CANONICAL_AND_HREFLANG}}", _render_hreflang(lang, built_langs))
    out = out.replace("{{HEADER_TITLE}}", html.escape(chrome["header_title"]))
    out = out.replace("{{HEADER_SUBTITLE}}", html.escape(chrome["header_subtitle"]))
    out = out.replace(
        "{{NAV_FILTER_PLACEHOLDER}}",
        html.escape(chrome["nav_filter_placeholder"], quote=True),
    )
    out = out.replace("{{LANG_SWITCHER}}", _render_lang_switcher(lang, built_langs, lang_names))
    out = out.replace("{{SITE_LINKS}}", _render_site_links(lang))
    out = out.replace("{{NAV_ITEMS}}", _render_nav(chrome["nav_items"]))
    out = out.replace("{{HERO}}", _render_hero(chrome["hero"]))
    out = out.replace("{{FOOTER_HTML}}", chrome["footer_html"])

    for ch in manifest["chunks"]:
        if ch["kind"] != "section":
            continue
        sec_path = lang_dir / ch["file"]
        if sec_path.exists():
            sec_html = sec_path.read_text(encoding="utf-8")
        elif allow_partial:
            sec_html = (EN_DIR / ch["file"]).read_text(encoding="utf-8")
        else:
            raise FileNotFoundError(sec_path)
        sec_html = _restore_images(sec_html, images, img_alts, img_captions, lang=lang)
        out = out.replace(f"{{{{SECTION:{ch['id']}}}}}", sec_html.rstrip("\n"))

    # Sanity check: no unreplaced template markers
    leftover = re.findall(r"\{\{[A-Z0-9_:]+\}\}", out)
    if leftover:
        raise RuntimeError(f"Unreplaced template markers in [{lang}]: {leftover}")

    if output_path is None:
        filename = "manual.html" if lang == "en" else f"manual-{lang}.html"
        output_path = DOCS_DIR / filename

    output_path.parent.mkdir(parents=True, exist_ok=True)
    output_path.write_text(out, encoding="utf-8", newline="\n")
    return output_path


def main() -> int:
    parser = argparse.ArgumentParser(description="Build localized docs/manual-<lang>.html files.")
    parser.add_argument("--lang", help="Comma-separated language codes (e.g. de or de,fr)")
    parser.add_argument("--all", action="store_true", help="Build all languages present in manual-i18n/")
    parser.add_argument(
        "--allow-partial",
        action="store_true",
        help="Allow missing chapters (fall back to English) for pilot previews",
    )
    parser.add_argument(
        "--check-en",
        type=Path,
        help="Round-trip test: build English into this temp path instead of touching docs/manual.html",
    )
    args = parser.parse_args()

    if args.check_en:
        out = build_language("en", ["en"], output_path=args.check_en)
        print(f"Round-trip English build OK -> {out} ({out.stat().st_size:,} bytes)")
        return 0

    existing_langs = sorted(
        d.name for d in MANUAL_I18N_DIR.iterdir()
        if d.is_dir() and d.name != "en"
    )
    if args.all:
        targets = existing_langs
    elif args.lang:
        targets = [x.strip() for x in args.lang.split(",") if x.strip()]
    else:
        parser.error("Specify --lang <code>, --all, or --check-en <path>")

    built_langs = sorted(set(existing_langs) | set(targets))
    for lang in targets:
        out = build_language(lang, built_langs, allow_partial=args.allow_partial)
        print(f"Built [{lang}] -> {out} ({out.stat().st_size:,} bytes)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
