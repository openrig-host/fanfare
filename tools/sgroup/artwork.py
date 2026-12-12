#!/usr/bin/env python3
"""Compose one vector artwork for every S-Group patch.

Every generated SVG obeys the JUCE parser subset documented in
docs/Fanfare Sound Library & Auto-Downloader Specification.md: no <style>, no
filters, no <text>, inline presentation attributes only, and the two theme
tokens (#FF7700 primary / #FFAA33 secondary) so the UI can re-tint the artwork
for the Front Panel Dark and Bright palettes.

Each patch artwork is deterministic from its identity:

    base silhouette (musical family)  +  disk signature  +  series badge

The signature (a run of short ticks whose count and lengths come from a hash of
the patch id) makes every card distinct while keeping the file tiny, and the
badge marks whether the patch came off an S-50 or an S-550 floppy.

Outputs (all regenerable, all checked in):
    Source/SoundLibrary/Artwork/sgroup/<id>.svg        one file per patch
    Source/SoundLibrary/SoundLibraryArtworkSgroup.cpp   embedded artwork table
    Source/SoundLibrary/SoundLibrarySgroupManifest.cpp  embedded catalog chunk
    tools/sgroup/contact-sheet.html                     design review sheet

Usage:
    python artwork.py [--data sgroup_disks.json] [--out-dir generated]
"""

import argparse
import hashlib
import json
import os
import re

# ---------------------------------------------------------------------------
# Base silhouettes, drawn in the same 120x80 space as the hand-written set.
# `#FF7700` is the primary token, `#FFAA33` the secondary/accent token.
# ---------------------------------------------------------------------------
STROKE = 'fill="none" stroke="#FF7700" stroke-width="2.2" stroke-linecap="round" stroke-linejoin="round"'

SILHOUETTES = {
    "piano_grand": [
        '<path d="M14 28 L34 28 L34 56 L14 56 Z"/>',
        '<path d="M20 28 L20 56 M26 28 L26 56" stroke-width="1.4" stroke="#FFAA33"/>',
        '<path d="M34 28 L72 24 C94 22 106 34 100 46 C95 57 80 62 72 60 L34 56 Z"/>',
        '<path d="M44 34 C62 32 82 34 92 44" stroke-width="1.5" stroke="#FFAA33"/>',
    ],
    "keys_electric": [
        '<path d="M16 50 L104 50 L104 62 L16 62 Z"/>',
        '<path d="M22 50 L22 58 M30 50 L30 58 M38 50 L38 58 M50 50 L50 58 M58 50 L58 58 '
        'M66 50 L66 58 M78 50 L78 58 M86 50 L86 58 M94 50 L94 58" stroke-width="1.5" stroke="#FFAA33"/>',
        '<path d="M24 50 C24 34 40 26 60 26 C80 26 96 34 96 50"/>',
        '<path d="M40 42 q8 -12 16 0 q8 12 16 0 q8 -12 16 0" stroke-width="1.6" stroke="#FFAA33"/>',
    ],
    "keys_organ": [
        '<path d="M20 16 L100 16 L100 64 L20 64 Z"/>',
        '<path d="M30 24 L30 42 M42 24 L42 42 M54 24 L54 42 M66 24 L66 42" stroke-width="1.5" stroke="#FFAA33"/>',
        '<path d="M25 32 L35 32 M37 26 L47 26 M49 38 L59 38 M61 29 L71 29" stroke="#FFAA33"/>',
        '<path d="M26 50 L94 50 L94 58 L26 58 Z"/>',
        '<path d="M34 50 L34 58 M44 50 L44 58 M56 50 L56 58 M66 50 L66 58 M76 50 L76 58 '
        'M86 50 L86 58" stroke-width="1.5" stroke="#FFAA33"/>',
    ],
    "keys_harpsichord": [
        '<path d="M22 24 L88 24 C98 32 100 44 94 52 L22 52 Z"/>',
        '<path d="M28 29 L28 45 M34 29 L34 45 M40 29 L40 45 M46 29 L46 45 M52 29 L52 45 '
        'M58 29 L58 45 M64 29 L64 45" stroke-width="1" stroke="#FFAA33"/>',
        '<path d="M22 43 L62 43 L62 52 L22 52 Z"/>',
        '<path d="M27 43 L27 52 M32 43 L32 52 M39 43 L39 52 M44 43 L44 52 M51 43 L51 52 '
        'M56 43 L56 52" stroke-width="1.2" stroke="#FFAA33"/>',
        '<path d="M88 24 C93 32 93 44 88 52" stroke-width="1.4" stroke="#FFAA33"/>',
    ],
    "keys_accordion": [
        '<path d="M18 24 L42 28 L42 56 L18 60 Z"/>',
        '<path d="M100 24 L78 28 L78 56 L100 60 Z"/>',
        '<path d="M42 28 L78 28 L78 56 L42 56 Z"/>',
        '<path d="M48 28 L52 56 M54 28 L58 56 M62 28 L66 56 M68 28 L72 56" stroke-width="1.5" stroke="#FFAA33"/>',
        '<path d="M24 34 L24 50 M28 33 L28 51 M32 32 L32 52 M36 31 L36 53" stroke-width="1.4" stroke="#FFAA33"/>',
        '<rect x="84" y="36" width="10" height="12" rx="2" stroke-width="1.6" stroke="#FFAA33"/>',
    ],
    "guitar_acoustic": [
        '<circle cx="46" cy="37" r="12"/>',
        '<circle cx="53" cy="56" r="16"/>',
        '<path d="M52 25 L96 11"/>',
        '<path d="M94 6 L104 4 L107 14 L97 17 Z"/>',
        '<circle cx="50" cy="41" r="4.6" stroke-width="1.6" stroke="#FFAA33"/>',
        '<path d="M40 66 L44 70 M62 46 L66 50" stroke-width="1.4" stroke="#FFAA33"/>',
    ],
    "guitar_electric": [
        '<path d="M40 34 C30 36 24 46 28 55 C32 65 44 70 54 64 C63 58 64 46 58 38 Z"/>',
        '<path d="M56 36 L98 15"/>',
        '<path d="M96 10 L106 7 L109 17 L99 20 Z"/>',
        '<path d="M32 44 L46 40 M31 52 L45 48" stroke-width="2.4" stroke="#FFAA33"/>',
        '<path d="M34 60 L48 56" stroke-width="1.4" stroke="#FFAA33"/>',
    ],
    "bass_electric": [
        '<circle cx="32" cy="50" r="13"/>',
        '<circle cx="45" cy="43" r="10"/>',
        '<path d="M45 43 L98 20"/>',
        '<path d="M96 22 L108 15 L112 22 L100 28 Z"/>',
        '<path d="M40 38 L96 14 M42 44 L98 20 M38 48 L94 24" stroke-width="1.2" stroke="#FFAA33"/>',
        '<path d="M27 46 L36 46 M27 52 L36 52" stroke-width="1.4" stroke="#FFAA33"/>',
    ],
    "strings_ensemble": [
        '<circle cx="52" cy="36" r="12"/>',
        '<circle cx="52" cy="54" r="14"/>',
        '<path d="M52 24 L52 12"/>',
        '<circle cx="52" cy="9" r="3"/>',
        '<path d="M50 22 L50 10 M54 22 L54 10" stroke-width="1.1" stroke="#FFAA33"/>',
        '<path d="M45 32 q7 4 0 8 M59 32 q-7 4 0 8" stroke-width="1.6" stroke="#FFAA33"/>',
        '<path d="M45 48 q7 4 0 8 M59 48 q-7 4 0 8" stroke-width="1.6" stroke="#FFAA33"/>',
        '<path d="M78 14 L94 64" stroke="#FFAA33"/>',
        '<path d="M76 18 L82 13 M90 60 L96 65" stroke-width="1.4"/>',
    ],
    "brass_ensemble": [
        '<path d="M12 42 L12 48"/>',
        '<path d="M12 42 L80 34 L80 54 L12 48 Z"/>',
        '<path d="M80 34 C90 32 99 35 105 44 C99 53 90 56 80 54 Z"/>',
        '<path d="M36 40 L36 24" stroke-width="4.5" stroke-linecap="round" stroke="#FFAA33"/>',
        '<path d="M50 39 L50 22" stroke-width="4.5" stroke-linecap="round" stroke="#FFAA33"/>',
        '<path d="M64 38 L64 20" stroke-width="4.5" stroke-linecap="round" stroke="#FFAA33"/>',
    ],
    "winds_flute": [
        '<path d="M14 46 L100 32 L102 42 L16 56 Z"/>',
        '<path d="M40 43 L40 49 M52 41 L52 47 M64 39 L64 45 M76 37 L76 43" stroke-width="1.5" stroke="#FFAA33"/>',
        '<ellipse cx="104" cy="37" rx="5" ry="4.5" stroke-width="1.8"/>',
        '<path d="M24 44 L34 42" stroke-width="3" stroke="#FFAA33"/>',
    ],
    "winds_sax": [
        '<path d="M44 11 L55 11" stroke-width="3" stroke="#FFAA33"/>',
        '<path d="M49 13 C49 20 50 24 55 27"/>',
        '<path d="M55 27 L55 45 C55 56 64 62 74 62"/>',
        '<path d="M74 62 C84 62 91 55 92 45 L84 44 C83 51 79 55 73 55"/>',
        '<circle cx="60" cy="33" r="2.6" stroke-width="1.4" stroke="#FFAA33"/>',
        '<circle cx="61" cy="41" r="2.6" stroke-width="1.4" stroke="#FFAA33"/>',
        '<circle cx="63" cy="49" r="2.6" stroke-width="1.4" stroke="#FFAA33"/>',
    ],
    "mallets": [
        '<path d="M18 52 L100 52" stroke-width="1.6" stroke="#FFAA33"/>',
        '<rect x="22" y="38" width="20" height="9" rx="2"/>',
        '<rect x="48" y="34" width="20" height="9" rx="2"/>',
        '<rect x="74" y="30" width="20" height="9" rx="2"/>',
        '<path d="M34 20 L56 44 M66 16 L44 42" stroke-width="1.8" stroke="#FFAA33"/>',
        '<circle cx="34" cy="18" r="4" stroke="#FFAA33"/>',
        '<circle cx="68" cy="14" r="4" stroke="#FFAA33"/>',
    ],
    "harp": [
        '<path d="M28 20 C26 44 26 54 24 68"/>',
        '<path d="M28 20 C48 16 76 26 94 44"/>',
        '<path d="M24 68 L94 44 L98 52 L28 76 Z"/>',
        '<path d="M38 62 L44 26 M50 58 L56 28 M62 54 L68 32 M74 50 L80 36" '
        'stroke-width="1.2" stroke="#FFAA33"/>',
    ],
    "perc_hand": [
        '<ellipse cx="40" cy="32" rx="15" ry="5"/>',
        '<path d="M25 32 L29 62 L51 62 L55 32"/>',
        '<ellipse cx="79" cy="40" rx="12" ry="4"/>',
        '<path d="M67 40 L70 64 L88 64 L91 40"/>',
        '<path d="M32 44 L48 44 M73 50 L86 50" stroke-width="1.4" stroke="#FFAA33"/>',
    ],
    "perc_bell": [
        '<path d="M60 14 L60 22"/>',
        '<path d="M46 52 C46 34 50 24 60 24 C70 24 74 34 74 52 Z"/>',
        '<path d="M42 52 L78 52" stroke-width="2.4"/>',
        '<path d="M56 58 L60 62 L64 58" stroke-width="1.6" stroke="#FFAA33"/>',
        '<path d="M30 44 C26 50 26 56 30 60 M90 44 C94 50 94 56 90 60" stroke-width="1.5" stroke="#FFAA33"/>',
    ],
    "synth_lead": [
        '<path d="M16 26 L104 26 L104 62 L16 62 Z"/>',
        '<circle cx="36" cy="40" r="7"/>',
        '<path d="M36 40 L36 33" stroke-width="1.8" stroke="#FFAA33"/>',
        '<circle cx="58" cy="40" r="7"/>',
        '<path d="M58 40 L63 35" stroke-width="1.8" stroke="#FFAA33"/>',
        '<path d="M74 32 L84 32 L84 36 L74 36 Z M76 40 L86 40 L86 44 L76 44 Z" stroke-width="1.4" stroke="#FFAA33"/>',
        '<path d="M24 54 q6 -8 12 0 q6 8 12 0 q6 -8 12 0 q6 8 12 0 q6 -8 12 0" stroke-width="1.6" stroke="#FFAA33"/>',
    ],
    "drums_kit": [
        '<circle cx="58" cy="52" r="16"/>',
        '<circle cx="58" cy="52" r="4.2" stroke-width="1.5" stroke="#FFAA33"/>',
        '<ellipse cx="24" cy="38" rx="11" ry="4"/>',
        '<path d="M13 38 L13 50 M35 38 L35 50"/>',
        '<path d="M24 50 L24 66" stroke-width="1.4" stroke="#FFAA33"/>',
        '<ellipse cx="95" cy="28" rx="10" ry="3.5"/>',
        '<path d="M95 31 L95 62 M86 62 L104 62" stroke-width="1.5" stroke="#FFAA33"/>',
        '<path d="M42 16 L60 38 M76 14 L60 36" stroke-width="1.8" stroke="#FFAA33"/>',
    ],
    "choir_vox": [
        '<rect x="46" y="12" width="20" height="28" rx="10"/>',
        '<path d="M50 20 L62 20 M50 26 L62 26 M50 32 L62 32" stroke-width="1.4" stroke="#FFAA33"/>',
        '<path d="M40 40 L40 44 M52 40 L52 44 M64 40 L64 44" stroke="#FFAA33"/>',
        '<path d="M56 40 L56 62 M44 62 L68 62"/>',
        '<path d="M30 18 q-8 12 0 24 M76 18 q8 12 0 24" stroke-width="1.6" stroke="#FFAA33"/>',
    ],
    "synth_pad": [
        '<path d="M16 22 L104 22 L104 60 L16 60 Z"/>',
        '<circle cx="34" cy="34" r="7"/>',
        '<circle cx="54" cy="34" r="7"/>',
        '<circle cx="74" cy="34" r="7"/>',
        '<path d="M34 34 L34 28 M54 34 L54 28 M74 34 L74 28" stroke-width="1.6" stroke="#FFAA33"/>',
        '<path d="M90 26 L90 50" stroke="#FFAA33"/>',
        '<path d="M85 42 L95 42" stroke="#FFAA33"/>',
        '<path d="M24 52 q7 -10 14 0 q7 10 14 0 q7 -10 14 0 q7 10 14 0" stroke="#FFAA33"/>',
    ],
    "ethnic": [
        '<path d="M18 52 L96 30" stroke-width="2.4"/>',
        '<path d="M30 50 L34 62 M52 44 L56 56 M74 38 L78 50" stroke-width="1.6" stroke="#FFAA33"/>',
        '<path d="M18 52 C14 58 20 64 26 60" stroke-width="1.8"/>',
        '<path d="M96 30 L104 28 L106 36 L98 38 Z" stroke-width="1.6" stroke="#FFAA33"/>',
        '<path d="M20 56 L94 34" stroke-width="1" stroke="#FFAA33"/>',
    ],
    "fx_texture": [
        '<path d="M30 66 C30 51.1 41.1 40 56 40" stroke="#FFAA33"/>',
        '<path d="M30 66 C30 44.6 48.6 26 70 26"/>',
        '<path d="M30 66 C30 38.7 56.7 12 84 12" stroke-width="1.6"/>',
        '<path d="M86 30 L86 44 M79 37 L93 37" stroke-width="1.8" stroke="#FFAA33"/>',
        '<circle cx="86" cy="37" r="9" stroke-width="1.4" stroke="#FFAA33"/>',
    ],
    "roland_floppy": [
        '<rect x="34" y="20" width="52" height="44" rx="4"/>',
        '<path d="M46 20 L46 36 L74 36 L74 20"/>',
        '<rect x="50" y="44" width="20" height="14" rx="2" stroke="#FFAA33" stroke-width="1.6"/>',
        '<circle cx="80" cy="28" r="2.2" fill="#FFAA33" stroke="none"/>',
    ],
}

# Keyword -> silhouette. Ordered: the first hit wins, so put specific words
# before generic ones ("e.piano" before "piano", "slap bass" before "bass").
FAMILY_KEYWORDS = [
    ("keys_accordion", ["accordion", "musette", "bandoneon", "concertina"]),
    ("keys_organ", ["organ", "drawbar", "hammond", "church", "cathedral", "pipe organ",
                    "rotary", "leslie", "gospel organ"]),
    ("keys_harpsichord", ["harpsi", "clavichord", "virginal", "cembalo"]),
    ("keys_electric", ["e.piano", "e. piano", "ep ", "elec piano", "electric piano", "e.pno",
                       "e.pno", "rhodes", "wurly", "wurlitzer", "tine", "clav", "dyno",
                       "fm piano", "pianet", "cp-", "mark i"]),
    ("piano_grand", ["piano", "grand", "upright", "honky", "forte", "mellow", "concert",
                     "steinway", "yamaha c"]),
    ("guitar_electric", ["strat", "tele", "les paul", "gibson", "rock lead", "dist gtr",
                         "overdrive", "muted gtr", "5ths", "pedal steel", "elec gtr",
                         "electric guitar", "power chord"]),
    ("guitar_acoustic", ["nylon", "steel string", "ac gtr", "ac. gtr", "acoustic guitar",
                        "ac.guitar", "12 string", "banjo", "mandolin", "dobro"]),
    ("bass_electric", ["bass", "fretless", "slap", "picked", "fingered", "thumb",
                       "contrabass", "bass guitar", "precision"]),
    ("strings_ensemble", ["strings", "violin", "cello", "viola", "pizz", "trem", "ensemble",
                          "sordino", "spiccato", "section", "quartet", "viello"]),
    ("brass_ensemble", ["brass", "trumpet", "horn", "trombone", "tuba", "flugel", "stab"]),
    ("winds_sax", ["sax", "saxophone", "tenor", "soprano", "bari", "alto sax", "trane"]),
    ("winds_flute", ["flute", "piccolo", "clarinet", "oboe", "basson", "bassoon", "recorder",
                     "ocarina", "shakuhachi", "pan pipe", "whistle", "woodwind", "reed"]),
    ("mallets", ["vibes", "vibraphone", "marimba", "glock", "xylophone", "xylo", "kalimba",
                 "balafon", "balaphone", "celesta", "steel drum", "mbira"]),
    ("harp", ["harp"]),
    ("perc_bell", ["bell", "gong", "chime", "tubular", "triangle", "singing bowl"]),
    ("drums_kit", ["drum", "kit", "snare", "snr", "kick", "tom", "ride", "hat", "crash",
                   "cymbal", "timpani", "brush", "rimshot"]),
    ("perc_hand", ["conga", "bongo", "djembe", "dumbek", "tabla", "tamb", "shaker", "perc",
                   "clap", "block", "wood", "shaker", "cowbell", "bata", "castanet"]),
    ("choir_vox", ["choir", "vox", "voice", "vocal", "ooh", "aah", "mmms", "angel",
                   "gregorian", "boys choir", "breathy"]),
    ("ethnic", ["sitar", "koto", "didgeridoo", "ethnic", "koto", "gamelan", "erhu",
                "native", "tribal", "koto", "oud", "bagpipe"]),
    ("synth_lead", ["lead", "solo", "square", "saw", "sync", "moog", "mono synth",
                    "pwm lead", "portamento"]),
    ("synth_pad", ["pad", "warm", "sweep", "hollow", "air", "string machine", "synth strings",
                   "atmos", "dream", "poly", "juno", "jx", "jupiter", "mks", "analog"]),
    ("fx_texture", ["fx", "noise", "wind", "rain", "water", "glass", "steam", "jungle",
                    "night", "animal", "thunder", "boom", "scary", "weird", "texture",
                    "backwards", "wild", "space", "cosmic", "hit", "orchestra hit"]),
]

FAMILY_CATEGORY = {
    "piano_grand": "piano_keys",
    "keys_electric": "piano_keys",
    "keys_organ": "piano_keys",
    "keys_harpsichord": "piano_keys",
    "keys_accordion": "piano_keys",
    "guitar_acoustic": "strings_orchestral",
    "guitar_electric": "strings_orchestral",
    "bass_electric": "bass",
    "strings_ensemble": "strings_orchestral",
    "harp": "strings_orchestral",
    "ethnic": "strings_orchestral",
    "brass_ensemble": "brass_winds",
    "winds_sax": "brass_winds",
    "winds_flute": "brass_winds",
    "mallets": "drums_percussion",
    "perc_hand": "drums_percussion",
    "perc_bell": "drums_percussion",
    "drums_kit": "drums_percussion",
    "choir_vox": "choir_vox",
    "synth_pad": "synth_pads",
    "synth_lead": "synth_pads",
    "fx_texture": "fx",
    "roland_floppy": "fx",
}

FAMILY_TAG = {
    "piano_grand": "piano",
    "keys_electric": "electric-piano",
    "keys_organ": "organ",
    "keys_harpsichord": "harpsichord",
    "keys_accordion": "accordion",
    "guitar_acoustic": "acoustic-guitar",
    "guitar_electric": "electric-guitar",
    "bass_electric": "bass",
    "strings_ensemble": "strings",
    "harp": "harp",
    "ethnic": "ethnic",
    "brass_ensemble": "brass",
    "winds_sax": "saxophone",
    "winds_flute": "woodwind",
    "mallets": "mallets",
    "perc_hand": "percussion",
    "perc_bell": "bells",
    "drums_kit": "drums",
    "choir_vox": "vocal",
    "synth_pad": "pad",
    "synth_lead": "lead",
    "fx_texture": "texture",
    "roland_floppy": "archive",
}


def classify(patch_name, disk_title):
    """Return (family, category_token, extra_tags) for a patch."""
    haystack = f"{patch_name} {disk_title}".lower()
    family = None
    for candidate, words in FAMILY_KEYWORDS:
        for word in words:
            if word in haystack:
                family = candidate
                break
        if family:
            break
    if family is None:
        family = "synth_pad"

    tags = [FAMILY_TAG[family]]

    # Keep the origin media's own words as tags: they are what a player
    # remembers ("Tenor", "Nylon", "Honky Tonk").
    for word in re.findall(r"[a-z0-9][a-z0-9'+]{2,}", disk_title.lower()):
        if word not in ("the", "and", "for", "with", "vol", "disks", "disk", "part",
                        "stereo", "sampler", "library", "sample"):
            if word not in tags:
                tags.append(word)

    return family, FAMILY_CATEGORY[family], tags[:8]


def signature_marks(seed_text):
    """Deterministic run of ticks that distinguishes sibling patches."""
    digest = hashlib.sha256(seed_text.encode("utf-8")).digest()
    count = 2 + digest[0] % 4              # 2..5 ticks
    marks = []
    x = 9.0
    for i in range(count):
        height = 3.0 + (digest[i + 1] % 4)  # 3..6 px
        width = 1.6 if digest[i + 2] % 3 else 2.6
        marks.append(f'<path d="M{x:.1f} {72.0 - height:.1f} L{x:.1f} 72" '
                     f'stroke="#FFAA33" stroke-width="{width}"/>')
        x += 4.4
    return marks


def series_badge(series):
    """Small hardware badge, top right: one floppy for S-50, two for S-550."""
    if series == "S550":
        return ['<rect x="82" y="6" width="12" height="12" rx="2" stroke-width="1.6"/>',
                '<rect x="97" y="6" width="12" height="12" rx="2" stroke-width="1.6" '
                'stroke="#FFAA33"/>',
                '<path d="M86 10 L90 10 M101 10 L105 10" stroke-width="1.3" stroke="#FFAA33"/>']
    return ['<rect x="90" y="6" width="12" height="12" rx="2" stroke-width="1.6"/>',
            '<path d="M94 10 L98 10 M96 10 L96 14" stroke-width="1.3" stroke="#FFAA33"/>']


def compose(family, series, seed_text):
    body = SILHOUETTES[family]
    lines = ['<svg xmlns="http://www.w3.org/2000/svg" width="120" height="80" viewBox="0 0 120 80">',
             f'  <g {STROKE}>']
    lines += [f'    {path}' for path in body]
    lines += [f'    {mark}' for mark in signature_marks(seed_text)]
    lines += [f'    {mark}' for mark in series_badge(series)]
    lines += ['  </g>', '</svg>']
    return "\n".join(lines) + "\n"


def slug(text):
    out = re.sub(r"[^a-z0-9]+", "-", text.lower()).strip("-")
    return out[:48] or "patch"


def cpp_escape(text):
    return text.replace("\\", "\\\\").replace('"', '\\"')


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    ap = argparse.ArgumentParser()
    ap.add_argument("--data", default=os.path.join(here, "sgroup_disks.json"))
    # Review artefacts only: the shipped browser uses the small glyph set in
    # Source/SoundLibrary/SoundLibraryArtwork.cpp, so generated output goes to
    # ./generated and never back into Source/.
    ap.add_argument("--out-dir", default=os.path.join(here, "generated"))
    ap.add_argument("--no-files", action="store_true", help="skip writing .svg files")
    args = ap.parse_args()

    with open(args.data, encoding="utf-8") as handle:
        data = json.load(handle)

    source_dir = args.out_dir
    svg_dir = os.path.join(source_dir, "svg")
    os.makedirs(source_dir, exist_ok=True)
    if not args.no_files:
        os.makedirs(svg_dir, exist_ok=True)

    entries = []       # (artwork_id, svg_text)
    instruments = []   # catalog records
    seen_ids = set()

    for library_set in data["sets"]:
        series = library_set["series"]                 # "S50" | "S550"
        hardware = "S-50" if series == "S50" else "S-550"
        for disk in library_set["disks"]:
            patches = disk["patches"] or [{"slot": "P1", "name": disk["title"]}]
            for patch in patches:
                slot = str(patch["slot"])
                name = patch["name"].strip()
                artwork_id = f"sg_{series.lower()}_{library_set['id'].lower().replace('-', '')}" \
                             f"_{disk['index']}_{slot.lower()}"
                # Sibling patches occasionally share a slot label in the archive
                # catalogue; keep every patch addressable with a stable suffix.
                suffix = 2
                while artwork_id in seen_ids:
                    artwork_id = f"{artwork_id.rsplit('_', 1)[0]}_{slot.lower()}_{suffix}"
                    suffix += 1
                seen_ids.add(artwork_id)
                instrument_id = artwork_id.replace("_", "-")
                family, category, tags = classify(name, disk["title"])
                svg = compose(family, series, instrument_id)

                if not args.no_files:
                    with open(os.path.join(svg_dir, artwork_id + ".svg"), "w",
                              encoding="utf-8", newline="\n") as handle:
                        handle.write(svg)
                entries.append((artwork_id, svg))

                instruments.append({
                    "id": instrument_id,
                    "name": name,
                    "category": category,
                    "tags": tags + ["roland", hardware.lower().replace("-", ""), "12bit", "archive"],
                    "artwork": artwork_id,
                    "family": family,
                    "hardware": hardware,
                    "url": disk["url"],
                    "sha256": disk["sha256"],
                    "bytes": disk["bytes"],
                    "slot_label": slot,
                    "tone_index": int(re.sub(r"\D", "", slot) or 0) % 100,
                    "disk_title": disk["title"],
                    "series_id": library_set["id"],
                    "disk_index": disk["index"],
                    "disk_url": library_set["url"],
                })

    # ---- embedded artwork table --------------------------------------------
    artwork_cpp = ["// Generated by tools/sgroup/artwork.py - do not edit by hand.",
                   "// One vector artwork per S-Group patch, composed from a musical",
                   "// silhouette plus a deterministic disk signature and hardware badge.",
                   "",
                   '#include "SoundLibrary/SoundLibraryArtworkSgroup.h"',
                   "",
                   "namespace Fanfare {",
                   "namespace SoundLibraryArtwork {",
                   "",
                   "namespace {",
                   "",
                   "const GeneratedSvg kSgroupArtwork[] = {"]
    for artwork_id, svg in entries:
        artwork_cpp.append(f'    {{"{artwork_id}",')
        artwork_cpp.append(f'     R"SGV({svg})SGV"}},')
    artwork_cpp.append("};")
    artwork_cpp.append("")
    artwork_cpp.append("} // namespace")
    artwork_cpp.append("")
    artwork_cpp.append("const GeneratedSvg* sgroupArtworkTable(int& count) {")
    artwork_cpp.append("    count = (int)(sizeof(kSgroupArtwork) / sizeof(kSgroupArtwork[0]));")
    artwork_cpp.append("    return kSgroupArtwork;")
    artwork_cpp.append("}")
    artwork_cpp.append("")
    artwork_cpp.append("} // namespace SoundLibraryArtwork")
    artwork_cpp.append("} // namespace Fanfare")
    artwork_cpp.append("")

    with open(os.path.join(source_dir, "SoundLibraryArtworkSgroup.cpp"), "w",
              encoding="utf-8", newline="\n") as handle:
        handle.write("\n".join(artwork_cpp))

    # ---- embedded catalog manifest ----------------------------------------
    manifest = {
        "version": "1.0.4+sgroup." + data["scraped_at"][:10].replace("-", ""),
        "generated_at": data["scraped_at"],
        "instruments": [
            {
                "id": item["id"],
                "name": item["name"],
                "category": item["category"],
                "tags": item["tags"],
                "artwork": item["artwork"],
                "hardware": item["hardware"],
                "format": "roland_s50",
                "url": item["url"],
                "sha256": item["sha256"],
                "bytes": item["bytes"],
                "target_tone": {
                    "disk_type": "s550" if item["hardware"] == "S-550" else "s50",
                    "tone_slot": item["slot_label"],
                    "tone_index": item["tone_index"],
                    "sub_tone_name": item["name"],
                },
                "attribution": {
                    "source": "Roland Sampler Users' Group archive",
                    "author": "Roland Corporation / S-Group archive (John Sellens)",
                    "license": "Free-to-use historical archive",
                    "license_terms": "Historic user-group disk dump, downloaded from sgroup.ca. "
                                     "Fanfare links to the archive and does not redistribute it.",
                    "source_url": data["source_url"],
                    "media_title": f"{item['series_id']} disk {item['disk_index']} - "
                                    f"{item['disk_title']}",
                },
                "extraction": "provisional",
            }
            for item in instruments
        ],
    }

    text = json.dumps(manifest, separators=(",", ":"), ensure_ascii=False)
    # MSVC caps a single string literal; emit <50 KB chunks joined at runtime.
    chunk_size = 48 * 1024
    chunks = [text[i:i + chunk_size] for i in range(0, len(text), chunk_size)]

    manifest_cpp = ["// Generated by tools/sgroup/artwork.py - do not edit by hand.",
                    "// Catalog chunk for the scraped Roland S-50 / S-550 archive.",
                    "",
                    '#include "SoundLibrary/SoundLibraryCatalogSgroup.h"',
                    "",
                    "namespace Fanfare {",
                    "namespace {",
                    "",
                    "const char* const kChunks[] = {"]
    for chunk in chunks:
        manifest_cpp.append(f'    "{cpp_escape(chunk)}"')
    manifest_cpp.append("};")
    manifest_cpp.append("")
    manifest_cpp.append("} // namespace")
    manifest_cpp.append("")
    manifest_cpp.append("juce::String sgroupManifestJson() {")
    manifest_cpp.append("    juce::String out;")
    manifest_cpp.append("    out.preallocateBytes((size_t)(sizeof(kChunks) / sizeof(kChunks[0])) * 49152);")
    manifest_cpp.append("    for (const auto* chunk : kChunks)")
    manifest_cpp.append("        out += juce::String::fromUTF8(chunk);")
    manifest_cpp.append("    return out;")
    manifest_cpp.append("}")
    manifest_cpp.append("")
    manifest_cpp.append("} // namespace Fanfare")
    manifest_cpp.append("")

    with open(os.path.join(source_dir, "SoundLibraryCatalogSgroup.cpp"), "w",
              encoding="utf-8", newline="\n") as handle:
        handle.write("\n".join(manifest_cpp))

    # ---- design review contact sheet --------------------------------------
    cards = []
    for item, (artwork_id, svg) in zip(instruments, entries):
        # Re-root the standalone document so it can sit inline in the sheet.
        body = re.sub(r'^<svg[^>]*>', '<svg viewBox="0 0 120 80">', svg.strip())
        cards.append(
            f'<div class="card"><div class="art">{body}</div>'
            f'<div class="name">{item["name"]}</div>'
            f'<div class="meta">{item["hardware"]} &middot; {item["disk_title"]}</div>'
            f'<div class="cat">{item["category"]}</div></div>')

    html = """<!doctype html><meta charset="utf-8"><title>S-Group artwork sheet</title>
<style>
 body{background:#12161b;color:#e8eef5;font:13px/1.3 "Segoe UI",system-ui,sans-serif;margin:0;padding:22px}
 h1{font-size:17px;letter-spacing:.14em;text-transform:uppercase;margin:0 0 4px}
 p.sub{margin:0 0 20px;color:#8c9aa8;font-size:12px}
 .grid{display:grid;grid-template-columns:repeat(6,1fr);gap:12px}
 .card{background:#1b222b;border:1px solid #2c3642;border-radius:10px;padding:10px 11px}
 .art{background:#0d1116;border-radius:7px;height:86px;display:flex;align-items:center;justify-content:center;margin-bottom:8px}
 .art svg{width:118px;height:79px}
 .name{font-size:11.5px;color:#dfe7ef;margin-bottom:2px;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
 .meta{font-size:9.5px;color:#8494a4;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
 .cat{font-size:8.5px;color:#f0954a;letter-spacing:.09em;text-transform:uppercase;margin-top:3px}
 .art g{stroke-width:2.2}
</style>
<h1>S-Group sample library &mdash; generated artwork</h1>
<p class="sub">__COUNT__ patches across __DISKS__ disks, __SETS__ library sets.
Tints are the theme tokens; the app re-colours primary #FF7700 and secondary #FFAA33.</p>
<div class="grid">
__CARDS__
</div>
"""
    html = (html.replace("__CARDS__", "\n".join(cards))
                .replace("__COUNT__", str(len(instruments)))
                .replace("__DISKS__", str(sum(len(s["disks"]) for s in data["sets"])))
                .replace("__SETS__", str(len(data["sets"]))))

    with open(os.path.join(here, "contact-sheet.html"), "w", encoding="utf-8",
              newline="\n") as handle:
        handle.write(html)

    # ---- one large card per silhouette family -----------------------------
    family_cards = []
    for family in SILHOUETTES:
        sample = next((i for i in instruments if i["family"] == family), None)
        svg = compose(family, "S50", family + "-preview")
        body = re.sub(r'^<svg[^>]*>', '<svg viewBox="0 0 120 80">', svg.strip())
        family_cards.append(
            f'<div class="fam"><div class="art">{body}</div>'
            f'<div class="name">{family}</div>'
            f'<div class="meta">'
            f'{FAMILY_CATEGORY[family]} &middot; '
            f'{sample["name"] if sample else "unused"}'
            f'</div></div>')

    fam_html = html.replace('<h1>S-Group sample library &mdash; generated artwork</h1>',
                            '<h1>Silhouette families</h1>')
    fam_html = fam_html.replace('.grid{display:grid;grid-template-columns:repeat(6,1fr);gap:12px}',
                                '.grid{display:grid;grid-template-columns:repeat(4,1fr);gap:16px}'
                                '.art{height:150px}.art svg{width:225px;height:150px}'
                                '.name{font-size:13px}.meta{font-size:10.5px}')
    fam_html = re.sub(r'<div class="grid">.*?</div>\n$',
                      '<div class="grid">\n' + "\n".join(family_cards) + '\n</div>\n',
                      fam_html, flags=re.S)
    fam_html = fam_html.replace("__COUNT__", str(len(SILHOUETTES)))

    with open(os.path.join(here, "contact-sheet-families.html"), "w", encoding="utf-8",
              newline="\n") as handle:
        handle.write(fam_html)

    families = {}
    for item in instruments:
        families[item["family"]] = families.get(item["family"], 0) + 1
    print(f"{len(instruments)} patches, {len(entries)} artworks, "
          f"{len(chunks)} manifest chunks ({len(text) / 1024:.0f} KB json)")
    for family, count in sorted(families.items(), key=lambda kv: -kv[1]):
        print(f"  {family:<18} {count}")
    missing = [f for f in SILHOUETTES if f not in families]
    if missing:
        print("  unused silhouettes:", ", ".join(missing))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
