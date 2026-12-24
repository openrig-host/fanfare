#!/usr/bin/env python3
"""Generate static SEO-indexable localized homepages (docs/index-<lang>.html)
and regenerate docs/sitemap.xml with full bidirectional hreflang clusters for
all 24 homepages and all 24 Stage Survival Manuals.

Run from repo root:
    python tools/build_localized_sites.py
"""
from __future__ import annotations

import datetime
import html
import json
import re
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
DOCS = REPO_ROOT / "docs"
INDEX_HTML = DOCS / "index.html"
SITE_I18N = DOCS / "site-i18n.json"
SITEMAP = DOCS / "sitemap.xml"
BASE_URL = "https://openrig-host.github.io/fanfare"

TODAY = datetime.date.today().isoformat()


def get_nested(obj, dotted: str):
    cur = obj
    for part in dotted.split("."):
        if isinstance(cur, list):
            idx = int(part)
            if 0 <= idx < len(cur):
                cur = cur[idx]
            else:
                return None
        elif isinstance(cur, dict) and part in cur:
            cur = cur[part]
        else:
            return None
    return cur


def strip_tags(s: str) -> str:
    return re.sub(r"\s+", " ", re.sub(r"<[^>]+>", "", s)).strip()


def build_hreflang_block(langs: list[str]) -> str:
    lines = [
        "\t<!-- HREFLANG_START -->",
        f'\t<link rel="alternate" hreflang="x-default" href="{BASE_URL}/" />',
        f'\t<link rel="alternate" hreflang="en" href="{BASE_URL}/" />',
    ]
    for code in langs:
        lines.append(
            f'\t<link rel="alternate" hreflang="{code}" href="{BASE_URL}/index-{code}.html" />'
        )
    lines.append("\t<!-- HREFLANG_END -->")
    return "\n".join(lines)


def localize_html(en_html: str, lang: str, pack: dict) -> str:
    out = en_html

    # 1. <html lang="...">
    out = re.sub(r'<html\s+lang="[^"]*"', f'<html lang="{lang}"', out, count=1)

    # 2. Canonical URL -> self-referencing index-<lang>.html
    out = re.sub(
        r'<link\s+rel="canonical"\s+href="[^"]*"\s*/>',
        f'<link rel="canonical" href="{BASE_URL}/index-{lang}.html" />',
        out,
        count=1,
    )

    # 3. Localized <title>, <meta name="description">, og:title, og:description
    hero_title = strip_tags(pack.get("hero", {}).get("titleHtml", ""))
    hero_sub = strip_tags(pack.get("hero", {}).get("sub", ""))
    if hero_title:
        page_title = html.escape(f"Fanfare - {hero_title}", quote=False)
        out = re.sub(r"<title>.*?</title>", f"<title>{page_title}</title>", out, count=1, flags=re.S)
        out = re.sub(
            r'<meta\s+property="og:title"\s+content="[^"]*"\s*/>',
            f'<meta property="og:title" content="{html.escape(f"Fanfare - {hero_title}", quote=True)}" />',
            out,
            count=1,
        )
    if hero_sub:
        desc_esc = html.escape(hero_sub, quote=True)
        out = re.sub(
            r'<meta\s+name="description"\s+content="[^"]*"\s*/>',
            f'<meta name="description" content="{desc_esc}" />',
            out,
            count=1,
        )
        out = re.sub(
            r'<meta\s+property="og:description"\s+content="[^"]*"\s*/>',
            f'<meta property="og:description" content="{desc_esc}" />',
            out,
            count=1,
        )

    # 4 & 5. Pre-render data-i18n="..." and data-i18n-html="..." elements
    # using tag-depth-aware matching so inner tags (<strong>, <code>, <span>,
    # or nested same-name tags) never truncate the replacement.
    def replace_i18n_attr(src: str, attr: str, escape_val: bool) -> str:
        open_re = re.compile(
            rf'<([a-zA-Z0-9]+)\b[^>]*\b{re.escape(attr)}="([^"]+)"[^>]*>',
            re.S,
        )
        result: list[str] = []
        pos = 0
        while True:
            m = open_re.search(src, pos)
            if not m:
                result.append(src[pos:])
                break
            tag = m.group(1)
            key = m.group(2)
            open_end = m.end()

            # Walk forward counting nested <tag ...> vs </tag> of the same tag name.
            token_re = re.compile(
                rf'<(/?){re.escape(tag)}\b[^>]*>',
                re.I | re.S,
            )
            depth = 1
            close_start = -1
            close_end = -1
            for tm in token_re.finditer(src, open_end):
                is_close = tm.group(1) == "/"
                is_self_closing = (not is_close) and tm.group(0).rstrip().endswith("/>")
                if is_self_closing:
                    continue
                if is_close:
                    depth -= 1
                    if depth == 0:
                        close_start = tm.start()
                        close_end = tm.end()
                        break
                else:
                    depth += 1

            if close_start == -1:
                result.append(src[pos:open_end])
                pos = open_end
                continue

            val = get_nested(pack, key)
            result.append(src[pos:open_end])
            if isinstance(val, str) and val:
                result.append(html.escape(val, quote=False) if escape_val else val)
            else:
                result.append(src[open_end:close_start])
            result.append(src[close_start:close_end])
            pos = close_end
        return "".join(result)

    out = replace_i18n_attr(out, "data-i18n", escape_val=True)
    out = replace_i18n_attr(out, "data-i18n-html", escape_val=False)

    # 6. Pre-swap manual & Stage Genie links
    manual_file = f"manual-{lang}.html" if (DOCS / f"manual-{lang}.html").is_file() else "manual.html"
    out = re.sub(r'href="manual\.html"(\s+data-manual-link)', f'href="{manual_file}"\\1', out)
    out = re.sub(r'href="help\.html"(\s+data-genie-link)', f'href="help.html?lang={lang}"\\1', out)

    # 7. Pre-swap localized screenshots where they exist under docs/screenshots/<lang>/
    def repl_img(m: re.Match) -> str:
        tag = m.group(0)
        bm = re.search(r'data-base-img="([^"]+)"', tag)
        if not bm:
            return tag
        base_name = bm.group(1)
        mapped = "fanfare_v1_82_console.jpg" if base_name == "fanfare_v2_console.jpg" else base_name
        loc_rel = f"screenshots/{lang}/{mapped}"
        if (DOCS / loc_rel).is_file():
            tag = re.sub(r'src="[^"]+"', f'src="{loc_rel}"', tag, count=1)
        return tag

    out = re.sub(r'<img\b[^>]*data-base-img="[^"]+"[^>]*>', repl_img, out)

    # 8. Mark the active <option value="<lang>"> as selected
    out = re.sub(r'(<option\s+value="en")\s+selected>', r"\1>", out)
    out = re.sub(
        rf'(<option\s+value="{re.escape(lang)}")>',
        r'\1 selected>',
        out,
        count=1,
    )

    return out


def build_sitemap(langs: list[str]) -> str:
    # Preserve any extra blog/static URLs already in sitemap.xml
    extra_urls = []
    if SITEMAP.is_file():
        old = SITEMAP.read_text(encoding="utf-8")
        for m in re.finditer(r"<url>\s*<loc>([^<]+)</loc>(.*?)</url>", old, re.S):
            loc = m.group(1).strip()
            if (
                loc == f"{BASE_URL}/"
                or re.search(r"/index-[a-z]{2}\.html$", loc)
                or re.search(r"/manual(?:-[a-z]{2})?\.html$", loc)
            ):
                continue
            extra_urls.append(m.group(0))

    def xhtml_links(url_for_en: str, pattern: str) -> str:
        ls = [
            f'    <xhtml:link rel="alternate" hreflang="x-default" href="{url_for_en}" />',
            f'    <xhtml:link rel="alternate" hreflang="en" href="{url_for_en}" />',
        ]
        for code in langs:
            ls.append(f'    <xhtml:link rel="alternate" hreflang="{code}" href="{pattern.format(code=code)}" />')
        return "\n".join(ls)

    home_links = xhtml_links(f"{BASE_URL}/", f"{BASE_URL}/index-{{code}}.html")
    manual_links = xhtml_links(f"{BASE_URL}/manual.html", f"{BASE_URL}/manual-{{code}}.html")

    blocks = []
    # Homepages (24)
    blocks.append(
        f"  <url>\n"
        f"    <loc>{BASE_URL}/</loc>\n"
        f"    <lastmod>{TODAY}</lastmod>\n"
        f"    <priority>1.0</priority>\n"
        f"{home_links}\n"
        f"  </url>"
    )
    for code in langs:
        blocks.append(
            f"  <url>\n"
            f"    <loc>{BASE_URL}/index-{code}.html</loc>\n"
            f"    <lastmod>{TODAY}</lastmod>\n"
            f"    <priority>0.9</priority>\n"
            f"{home_links}\n"
            f"  </url>"
        )

    # Manuals (24)
    blocks.append(
        f"  <url>\n"
        f"    <loc>{BASE_URL}/manual.html</loc>\n"
        f"    <lastmod>{TODAY}</lastmod>\n"
        f"    <priority>0.9</priority>\n"
        f"{manual_links}\n"
        f"  </url>"
    )
    for code in langs:
        blocks.append(
            f"  <url>\n"
            f"    <loc>{BASE_URL}/manual-{code}.html</loc>\n"
            f"    <lastmod>{TODAY}</lastmod>\n"
            f"    <priority>0.8</priority>\n"
            f"{manual_links}\n"
            f"  </url>"
        )

    # Extra static / blog pages preserved verbatim
    for blk in extra_urls:
        blocks.append("  " + blk.strip())

    return (
        '<?xml version="1.0" encoding="UTF-8"?>\n'
        '<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9"\n'
        '        xmlns:xhtml="http://www.w3.org/1999/xhtml">\n'
        + "\n".join(blocks)
        + "\n</urlset>\n"
    )


def main() -> int:
    site = json.loads(SITE_I18N.read_text(encoding="utf-8"))
    langs = sorted(site.keys())

    # Update hreflang block in docs/index.html first
    en_html = INDEX_HTML.read_text(encoding="utf-8")
    hreflang_block = build_hreflang_block(langs)
    en_html = re.sub(
        r"\t<!-- HREFLANG_START -->.*?<!-- HREFLANG_END -->",
        hreflang_block,
        en_html,
        count=1,
        flags=re.S,
    )
    INDEX_HTML.write_text(en_html, encoding="utf-8", newline="\n")

    for code in langs:
        out_html = localize_html(en_html, code, site[code])
        out_path = DOCS / f"index-{code}.html"
        out_path.write_text(out_html, encoding="utf-8", newline="\n")

    SITEMAP.write_text(build_sitemap(langs), encoding="utf-8", newline="\n")
    print(f"Generated {len(langs)} localized homepages (docs/index-<lang>.html) + updated docs/index.html & docs/sitemap.xml ({24 + 24} localized URLs).")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
