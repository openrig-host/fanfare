#include "SoundLibrary/SoundLibraryCatalog.h"
#include "FanfareConstants.h"

#include <algorithm>
#include <initializer_list>
#include <mutex>
#include <string>

namespace Fanfare {

namespace {

//==============================================================================
// The bundled manifest. This is the shipping catalog: everything here is a
// real, license-clean source with a pinned SHA-256 (so the integrity stage of
// the download pipeline is exercised on every first-run download).
//
// Curated sources:
//   * Florestan-subset  - Nando Florestan, Public Domain (per the SF2 ICOP
//                         chunk). 17 presets, 520 KB, mirrors the TinySoundFont
//                         example bank.
//   * MuseScore_General - FluidR3 lineage, MIT. 215 MB full GM bank; presets
//                         from this bank share one download.
//
// The Roland S-series entries carry no `url`: public mirrors of the S-Group
// archive are not curated yet, so they surface as "awaiting mirror" and the
// loader stays reachable through the browser's "Import disk image..." action,
// which runs the same 12-bit extractor against a user's own disk dump.
// Keep each raw string below MSVC's 16,380-byte literal limit.
constexpr std::initializer_list<const char*> kCatalogJsonChunks = {
    R"FANFAREJSON(
{
  "$schema": "https://fanfare.audio/schemas/catalog.v1.json",
  "version": "1.0.4",
  "generated_at": "2025-02-15T00:00:00Z",
  "instruments": [
    {
      "id": "florestan-piano",
      "name": "Florestan Grand",
      "category": "piano_keys",
      "tags": ["acoustic", "grand", "piano", "multisampled", "velocity"],
      "artwork": "icon_piano_keys",
      "hardware": "GM",
      "format": "sf2",
      "url": "https://raw.githubusercontent.com/schellingb/TinySoundFont/master/examples/florestan-subset.sf2",
      "sha256": "1d890349a4bf0ae8d932000f0157633c03b81e127e479e069238ff382db44a32",
      "bytes": 531786,
      "target_tone": { "bank_index": 0, "preset_index": 2 },
      "attribution": {
        "source": "Florestan-subset bank",
        "author": "Nando Florestan",
        "license": "Public Domain",
        "license_terms": "Released to the public domain by the author; free to redistribute and perform.",
        "source_url": "https://github.com/schellingb/TinySoundFont",
        "media_title": "florestan-subset.sf2"
      }
    },
    {
      "id": "florestan-organ-church",
      "name": "Cathedral Drawbars",
      "category": "piano_keys",
      "tags": ["organ", "church", "pipe", "sustained", "chapel"],
      "artwork": "icon_keys_organ",
      "hardware": "GM",
      "format": "sf2",
      "url": "https://raw.githubusercontent.com/schellingb/TinySoundFont/master/examples/florestan-subset.sf2",
      "sha256": "1d890349a4bf0ae8d932000f0157633c03b81e127e479e069238ff382db44a32",
      "bytes": 531786,
      "target_tone": { "bank_index": 0, "preset_index": 19 },
      "attribution": {
        "source": "Florestan-subset bank",
        "author": "Nando Florestan",
        "license": "Public Domain",
        "license_terms": "Released to the public domain by the author; free to redistribute and perform.",
        "source_url": "https://github.com/schellingb/TinySoundFont",
        "media_title": "florestan-subset.sf2"
      }
    },
    {
      "id": "florestan-accordion",
      "name": "Musette Accordion",
      "category": "piano_keys",
      "tags": ["accordion", "musette", "reed", "folk", "french"],
      "artwork": "icon_keys_accordion",
      "hardware": "GM",
      "format": "sf2",
      "url": "https://raw.githubusercontent.com/schellingb/TinySoundFont/master/examples/florestan-subset.sf2",
      "sha256": "1d890349a4bf0ae8d932000f0157633c03b81e127e479e069238ff382db44a32",
      "bytes": 531786,
      "target_tone": { "bank_index": 0, "preset_index": 21 },
      "attribution": {
        "source": "Florestan-subset bank",
        "author": "Nando Florestan",
        "license": "Public Domain",
        "license_terms": "Released to the public domain by the author; free to redistribute and perform.",
        "source_url": "https://github.com/schellingb/TinySoundFont",
        "media_title": "florestan-subset.sf2"
      }
    },
    {
      "id": "mscore-grand-piano",
      "name": "Concert Grand Piano",
      "category": "piano_keys",
      "tags": ["acoustic", "grand", "piano", "multisampled", "stage"],
      "artwork": "icon_piano_keys",
      "hardware": "GM",
      "format": "sf2",
      "url": "https://ftp.osuosl.org/pub/musescore/soundfont/MuseScore_General/MuseScore_General.sf2",
      "sha256": "ee51d2c4b1525e70f19a45909c4fd7a2e26d91d115fa89dbf5a6bc413d8b9bf3",
      "bytes": 215614036,
      "target_tone": { "bank_index": 0, "preset_index": 0 },
      "attribution": {
        "source": "MuseScore General 0.2",
        "author": "Frank Wen, Michael Cowgill, S. Christian Collins",
        "license": "MIT",
        "license_terms": "FluidR3 lineage. Acknowledgements and copyright notices must be retained in any derivative work.",
        "source_url": "https://ftp.osuosl.org/pub/musescore/soundfont/MuseScore_General/",
        "media_title": "MuseScore_General.sf2"
      }
    },
    {
      "id": "mscore-bright-grand",
      "name": "Bright Studio Grand",
      "category": "piano_keys",
      "tags": ["piano", "bright", "pop", "cutting", "stage"],
      "artwork": "icon_piano_keys",
      "hardware": "GM",
      "format": "sf2",
      "url": "https://ftp.osuosl.org/pub/musescore/soundfont/MuseScore_General/MuseScore_General.sf2",
      "sha256": "ee51d2c4b1525e70f19a45909c4fd7a2e26d91d115fa89dbf5a6bc413d8b9bf3",
      "bytes": 215614036,
      "target_tone": { "bank_index": 0, "preset_index": 1 },
      "attribution": {
        "source": "MuseScore General 0.2",
        "author": "Frank Wen, Michael Cowgill, S. Christian Collins",
        "license": "MIT",
        "license_terms": "FluidR3 lineage. Acknowledgements and copyright notices must be retained in any derivative work.",
        "source_url": "https://ftp.osuosl.org/pub/musescore/soundfont/MuseScore_General/",
        "media_title": "MuseScore_General.sf2"
      }
    },
    {
      "id": "mscore-tine-ep",
      "name": "Tine Electric Piano",
      "category": "piano_keys",
      "tags": ["electric", "tine", "rhodes", "vintage", "suitcase"],
      "artwork": "icon_electric_piano",
      "hardware": "GM",
      "format": "sf2",
      "url": "https://ftp.osuosl.org/pub/musescore/soundfont/MuseScore_General/MuseScore_General.sf2",
      "sha256": "ee51d2c4b1525e70f19a45909c4fd7a2e26d91d115fa89dbf5a6bc413d8b9bf3",
      "bytes": 215614036,
      "target_tone": { "bank_index": 0, "preset_index": 4 },
      "attribution": {
        "source": "MuseScore General 0.2",
        "author": "Frank Wen, Michael Cowgill, S. Christian Collins",
        "license": "MIT",
        "license_terms": "FluidR3 lineage. Acknowledgements and copyright notices must be retained in any derivative work.",
        "source_url": "https://ftp.osuosl.org/pub/musescore/soundfont/MuseScore_General/",
        "media_title": "MuseScore_General.sf2"
      }
    },
    {
      "id": "mscore-drawbar-organ",
      "name": "Drawbar Organ",
      "category": "piano_keys",
      "tags": ["organ", "drawbar", "hammond", "gospel", "soul"],
      "artwork": "icon_keys_organ",
      "hardware": "GM",
      "format": "sf2",
      "url": "https://ftp.osuosl.org/pub/musescore/soundfont/MuseScore_General/MuseScore_General.sf2",
      "sha256": "ee51d2c4b1525e70f19a45909c4fd7a2e26d91d115fa89dbf5a6bc413d8b9bf3",
      "bytes": 215614036,
      "target_tone": { "bank_index": 0, "preset_index": 16 },
      "attribution": {
        "source": "MuseScore General 0.2",
        "author": "Frank Wen, Michael Cowgill, S. Christian Collins",
        "license": "MIT",
        "license_terms": "FluidR3 lineage. Acknowledgements and copyright notices must be retained in any derivative work.",
        "source_url": "https://ftp.osuosl.org/pub/musescore/soundfont/MuseScore_General/",
        "media_title": "MuseScore_General.sf2"
      }
    },
    {
      "id": "florestan-synth-bass",
      "name": "Analog Synth Bass",
      "category": "bass",
      "tags": ["synth", "bass", "analog", "sub", "eighties"],
      "artwork": "icon_bass",
      "hardware": "GM",
      "format": "sf2",
      "url": "https://raw.githubusercontent.com/schellingb/TinySoundFont/master/examples/florestan-subset.sf2",
      "sha256": "1d890349a4bf0ae8d932000f0157633c03b81e127e479e069238ff382db44a32",
      "bytes": 531786,
      "target_tone": { "bank_index": 0, "preset_index": 38 },
      "attribution": {
        "source": "Florestan-subset bank",
        "author": "Nando Florestan",
        "license": "Public Domain",
        "license_terms": "Released to the public domain by the author; free to redistribute and perform.",
        "source_url": "https://github.com/schellingb/TinySoundFont",
        "media_title": "florestan-subset.sf2"
      }
    },
    {
      "id": "florestan-bass-and-lead",
      "name": "Bass & Lead Split",
      "category": "bass",
      "tags": ["split", "lead", "bass", "synth", "layer"],
      "artwork": "icon_synth_pad",
      "hardware": "GM",
      "format": "sf2",
      "url": "https://raw.githubusercontent.com/schellingb/TinySoundFont/master/examples/florestan-subset.sf2",
      "sha256": "1d890349a4bf0ae8d932000f0157633c03b81e127e479e069238ff382db44a32",
      "bytes": 531786,
      "target_tone": { "bank_index": 0, "preset_index": 87 },
      "attribution": {
        "source": "Florestan-subset bank",
        "author": "Nando Florestan",
        "license": "Public Domain",
        "license_terms": "Released to the public domain by the author; free to redistribute and perform.",
        "source_url": "https://github.com/schellingb/TinySoundFont",
        "media_title": "florestan-subset.sf2"
      }
    },
    {
      "id": "mscore-fingered-bass",
      "name": "Fingered Electric Bass",
      "category": "bass",
      "tags": ["electric", "bass", "finger", "roundwound", "pop"],
      "artwork": "icon_bass",
      "hardware": "GM",
      "format": "sf2",
      "url": "https://ftp.osuosl.org/pub/musescore/soundfont/MuseScore_General/MuseScore_General.sf2",
      "sha256": "ee51d2c4b1525e70f19a45909c4fd7a2e26d91d115fa89dbf5a6bc413d8b9bf3",
      "bytes": 215614036,
      "target_tone": { "bank_index": 0, "preset_index": 33 },
      "attribution": {
        "source": "MuseScore General 0.2",
        "author": "Frank Wen, Michael Cowgill, S. Christian Collins",
        "license": "MIT",
        "license_terms": "FluidR3 lineage. Acknowledgements and copyright notices must be retained in any derivative work.",
        "source_url": "https://ftp.osuosl.org/pub/musescore/soundfont/MuseScore_General/",
        "media_title": "MuseScore_General.sf2"
      }
    },
    {
      "id": "florestan-violin",
      "name": "Solo Violin",
      "category": "strings_orchestral",
      "tags": ["violin", "solo", "bowed", "expressive", "chamber"],
      "artwork": "icon_strings",
      "hardware": "GM",
      "format": "sf2",
      "url": "https://raw.githubusercontent.com/schellingb/TinySoundFont/master/examples/florestan-subset.sf2",
      "sha256": "1d890349a4bf0ae8d932000f0157633c03b81e127e479e069238ff382db44a32",
      "bytes": 531786,
      "target_tone": { "bank_index": 0, "preset_index": 40 },
      "attribution": {
        "source": "Florestan-subset bank",
        "author": "Nando Florestan",
        "license": "Public Domain",
        "license_terms": "Released to the public domain by the author; free to redistribute and perform.",
        "source_url": "https://github.com/schellingb/TinySoundFont",
        "media_title": "florestan-subset.sf2"
      }
    },
    {
      "id": "florestan-pizzicato",
      "name": "Pizzicato Strings",
      "category": "strings_orchestral",
      "tags": ["pizzicato", "strings", "plucked", "short", "film"],
      "artwork": "icon_strings",
      "hardware": "GM",
      "format": "sf2",
      "url": "https://raw.githubusercontent.com/schellingb/TinySoundFont/master/examples/florestan-subset.sf2",
      "sha256": "1d890349a4bf0ae8d932000f0157633c03b81e127e479e069238ff382db44a32",
      "bytes": 531786,
      "target_tone": { "bank_index": 0, "preset_index": 45 },
      "attribution": {
        "source": "Florestan-subset bank",
        "author": "Nando Florestan",
        "license": "Public Domain",
        "license_terms": "Released to the public domain by the author; free to redistribute and perform.",
        "source_url": "https://github.com/schellingb/TinySoundFont",
        "media_title": "florestan-subset.sf2"
      }
    },
    {
      "id": "florestan-orchestra-hit",
      "name": "Orchestra Hit",
      "category": "strings_orchestral",
      "tags": ["stab", "hit", "orchestral", "eighties", "impact"],
      "artwork": "icon_brass_winds",
      "hardware": "GM",
      "format": "sf2",
      "url": "https://raw.githubusercontent.com/schellingb/TinySoundFont/master/examples/florestan-subset.sf2",
      "sha256": "1d890349a4bf0ae8d932000f0157633c03b81e127e479e069238ff382db44a32",
      "bytes": 531786,
      "target_tone": { "bank_index": 0, "preset_index": 55 },
      "attribution": {
)FANFAREJSON",
    R"FANFAREJSON(        "source": "Florestan-subset bank",
        "author": "Nando Florestan",
        "license": "Public Domain",
        "license_terms": "Released to the public domain by the author; free to redistribute and perform.",
        "source_url": "https://github.com/schellingb/TinySoundFont",
        "media_title": "florestan-subset.sf2"
      }
    },
    {
      "id": "mscore-strings-slow",
      "name": "Slow String Ensemble",
      "category": "strings_orchestral",
      "tags": ["strings", "ensemble", "pad", "warm", "cinematic"],
      "artwork": "icon_strings",
      "hardware": "GM",
      "format": "sf2",
      "url": "https://ftp.osuosl.org/pub/musescore/soundfont/MuseScore_General/MuseScore_General.sf2",
      "sha256": "ee51d2c4b1525e70f19a45909c4fd7a2e26d91d115fa89dbf5a6bc413d8b9bf3",
      "bytes": 215614036,
      "target_tone": { "bank_index": 0, "preset_index": 49 },
      "attribution": {
        "source": "MuseScore General 0.2",
        "author": "Frank Wen, Michael Cowgill, S. Christian Collins",
        "license": "MIT",
        "license_terms": "FluidR3 lineage. Acknowledgements and copyright notices must be retained in any derivative work.",
        "source_url": "https://ftp.osuosl.org/pub/musescore/soundfont/MuseScore_General/",
        "media_title": "MuseScore_General.sf2"
      }
    },
    {
      "id": "mscore-cello",
      "name": "Cello Section",
      "category": "strings_orchestral",
      "tags": ["cello", "low", "bowed", "warm", "section"],
      "artwork": "icon_strings",
      "hardware": "GM",
      "format": "sf2",
      "url": "https://ftp.osuosl.org/pub/musescore/soundfont/MuseScore_General/MuseScore_General.sf2",
      "sha256": "ee51d2c4b1525e70f19a45909c4fd7a2e26d91d115fa89dbf5a6bc413d8b9bf3",
      "bytes": 215614036,
      "target_tone": { "bank_index": 0, "preset_index": 42 },
      "attribution": {
        "source": "MuseScore General 0.2",
        "author": "Frank Wen, Michael Cowgill, S. Christian Collins",
        "license": "MIT",
        "license_terms": "FluidR3 lineage. Acknowledgements and copyright notices must be retained in any derivative work.",
        "source_url": "https://ftp.osuosl.org/pub/musescore/soundfont/MuseScore_General/",
        "media_title": "MuseScore_General.sf2"
      }
    },
    {
      "id": "florestan-brass-section",
      "name": "Brass Section",
      "category": "brass_winds",
      "tags": ["brass", "section", "stab", "soul", "punch"],
      "artwork": "icon_brass_winds",
      "hardware": "GM",
      "format": "sf2",
      "url": "https://raw.githubusercontent.com/schellingb/TinySoundFont/master/examples/florestan-subset.sf2",
      "sha256": "1d890349a4bf0ae8d932000f0157633c03b81e127e479e069238ff382db44a32",
      "bytes": 531786,
      "target_tone": { "bank_index": 0, "preset_index": 61 },
      "attribution": {
        "source": "Florestan-subset bank",
        "author": "Nando Florestan",
        "license": "Public Domain",
        "license_terms": "Released to the public domain by the author; free to redistribute and perform.",
        "source_url": "https://github.com/schellingb/TinySoundFont",
        "media_title": "florestan-subset.sf2"
      }
    },
    {
      "id": "florestan-pan-flute",
      "name": "Pan Flute",
      "category": "brass_winds",
      "tags": ["flute", "breathy", "folk", "solo", "pastoral"],
      "artwork": "icon_brass_winds",
      "hardware": "GM",
      "format": "sf2",
      "url": "https://raw.githubusercontent.com/schellingb/TinySoundFont/master/examples/florestan-subset.sf2",
      "sha256": "1d890349a4bf0ae8d932000f0157633c03b81e127e479e069238ff382db44a32",
      "bytes": 531786,
      "target_tone": { "bank_index": 0, "preset_index": 75 },
      "attribution": {
        "source": "Florestan-subset bank",
        "author": "Nando Florestan",
        "license": "Public Domain",
        "license_terms": "Released to the public domain by the author; free to redistribute and perform.",
        "source_url": "https://github.com/schellingb/TinySoundFont",
        "media_title": "florestan-subset.sf2"
      }
    },
    {
      "id": "florestan-bagpipe",
      "name": "Highland Bagpipe",
      "category": "brass_winds",
      "tags": ["bagpipe", "drone", "celtic", "reed", "folk"],
      "artwork": "icon_brass_winds",
      "hardware": "GM",
      "format": "sf2",
      "url": "https://raw.githubusercontent.com/schellingb/TinySoundFont/master/examples/florestan-subset.sf2",
      "sha256": "1d890349a4bf0ae8d932000f0157633c03b81e127e479e069238ff382db44a32",
      "bytes": 531786,
      "target_tone": { "bank_index": 0, "preset_index": 109 },
      "attribution": {
        "source": "Florestan-subset bank",
        "author": "Nando Florestan",
        "license": "Public Domain",
        "license_terms": "Released to the public domain by the author; free to redistribute and perform.",
        "source_url": "https://github.com/schellingb/TinySoundFont",
        "media_title": "florestan-subset.sf2"
      }
    },
    {
      "id": "mscore-trumpet",
      "name": "Solo Trumpet",
      "category": "brass_winds",
      "tags": ["trumpet", "brass", "solo", "jazz", "bright"],
      "artwork": "icon_brass_winds",
      "hardware": "GM",
      "format": "sf2",
      "url": "https://ftp.osuosl.org/pub/musescore/soundfont/MuseScore_General/MuseScore_General.sf2",
      "sha256": "ee51d2c4b1525e70f19a45909c4fd7a2e26d91d115fa89dbf5a6bc413d8b9bf3",
      "bytes": 215614036,
      "target_tone": { "bank_index": 0, "preset_index": 56 },
      "attribution": {
        "source": "MuseScore General 0.2",
        "author": "Frank Wen, Michael Cowgill, S. Christian Collins",
        "license": "MIT",
        "license_terms": "FluidR3 lineage. Acknowledgements and copyright notices must be retained in any derivative work.",
        "source_url": "https://ftp.osuosl.org/pub/musescore/soundfont/MuseScore_General/",
        "media_title": "MuseScore_General.sf2"
      }
    },
    {
      "id": "mscore-french-horns",
      "name": "French Horn Section",
      "category": "brass_winds",
      "tags": ["horn", "french", "warm", "orchestral", "swell"],
      "artwork": "icon_brass_winds",
      "hardware": "GM",
      "format": "sf2",
      "url": "https://ftp.osuosl.org/pub/musescore/soundfont/MuseScore_General/MuseScore_General.sf2",
      "sha256": "ee51d2c4b1525e70f19a45909c4fd7a2e26d91d115fa89dbf5a6bc413d8b9bf3",
      "bytes": 215614036,
      "target_tone": { "bank_index": 0, "preset_index": 60 },
      "attribution": {
        "source": "MuseScore General 0.2",
        "author": "Frank Wen, Michael Cowgill, S. Christian Collins",
        "license": "MIT",
        "license_terms": "FluidR3 lineage. Acknowledgements and copyright notices must be retained in any derivative work.",
        "source_url": "https://ftp.osuosl.org/pub/musescore/soundfont/MuseScore_General/",
        "media_title": "MuseScore_General.sf2"
      }
    },
    {
      "id": "florestan-polysynth",
      "name": "Polysynth Stack",
      "category": "synth_pads",
      "tags": ["synth", "poly", "analog", "stack", "eighties"],
      "artwork": "icon_synth_pad",
      "hardware": "GM",
      "format": "sf2",
      "url": "https://raw.githubusercontent.com/schellingb/TinySoundFont/master/examples/florestan-subset.sf2",
      "sha256": "1d890349a4bf0ae8d932000f0157633c03b81e127e479e069238ff382db44a32",
      "bytes": 531786,
      "target_tone": { "bank_index": 0, "preset_index": 90 },
      "attribution": {
        "source": "Florestan-subset bank",
        "author": "Nando Florestan",
        "license": "Public Domain",
        "license_terms": "Released to the public domain by the author; free to redistribute and perform.",
        "source_url": "https://github.com/schellingb/TinySoundFont",
        "media_title": "florestan-subset.sf2"
      }
    },
    {
      "id": "florestan-soundtrack",
      "name": "Soundtrack Pad",
      "category": "synth_pads",
      "tags": ["pad", "atmosphere", "film", "wide", "slow"],
      "artwork": "icon_synth_pad",
      "hardware": "GM",
      "format": "sf2",
      "url": "https://raw.githubusercontent.com/schellingb/TinySoundFont/master/examples/florestan-subset.sf2",
      "sha256": "1d890349a4bf0ae8d932000f0157633c03b81e127e479e069238ff382db44a32",
      "bytes": 531786,
      "target_tone": { "bank_index": 0, "preset_index": 97 },
      "attribution": {
        "source": "Florestan-subset bank",
        "author": "Nando Florestan",
        "license": "Public Domain",
        "license_terms": "Released to the public domain by the author; free to redistribute and perform.",
        "source_url": "https://github.com/schellingb/TinySoundFont",
        "media_title": "florestan-subset.sf2"
      }
    },
    {
      "id": "mscore-warm-pad",
      "name": "Warm Analog Pad",
      "category": "synth_pads",
      "tags": ["pad", "warm", "analog", "soft", "ambient"],
      "artwork": "icon_synth_pad",
      "hardware": "GM",
      "format": "sf2",
      "url": "https://ftp.osuosl.org/pub/musescore/soundfont/MuseScore_General/MuseScore_General.sf2",
      "sha256": "ee51d2c4b1525e70f19a45909c4fd7a2e26d91d115fa89dbf5a6bc413d8b9bf3",
      "bytes": 215614036,
      "target_tone": { "bank_index": 0, "preset_index": 89 },
      "attribution": {
        "source": "MuseScore General 0.2",
        "author": "Frank Wen, Michael Cowgill, S. Christian Collins",
        "license": "MIT",
        "license_terms": "FluidR3 lineage. Acknowledgements and copyright notices must be retained in any derivative work.",
        "source_url": "https://ftp.osuosl.org/pub/musescore/soundfont/MuseScore_General/",
        "media_title": "MuseScore_General.sf2"
      }
    },
    {
      "id": "florestan-marimba",
      "name": "Concert Marimba",
      "category": "drums_percussion",
      "tags": ["marimba", "mallet", "wood", "tuned", "percussion"],
      "artwork": "icon_drums",
      "hardware": "GM",
      "format": "sf2",
      "url": "https://raw.githubusercontent.com/schellingb/TinySoundFont/master/examples/florestan-subset.sf2",
      "sha256": "1d890349a4bf0ae8d932000f0157633c03b81e127e479e069238ff382db44a32",
      "bytes": 531786,
      "target_tone": { "bank_index": 0, "preset_index": 12 },
      "attribution": {
        "source": "Florestan-subset bank",
        "author": "Nando Florestan",
        "license": "Public Domain",
        "license_terms": "Released to the public domain by the author; free to redistribute and perform.",
        "source_url": "https://github.com/schellingb/TinySoundFont",
        "media_title": "florestan-subset.sf2"
      }
    },
    {
      "id": "florestan-music-box",
      "name": "Music Box Bells",
      "category": "drums_percussion",
      "tags": ["music box", "bells", "celesta", "tinkle", "lullaby"],
      "artwork": "icon_drums",
      "hardware": "GM",
      "format": "sf2",
      "url": "https://raw.githubusercontent.com/schellingb/TinySoundFont/master/examples/florestan-subset.sf2",
      "sha256": "1d890349a4bf0ae8d932000f0157633c03b81e127e479e069238ff382db44a32",
      "bytes": 531786,
      "target_tone": { "bank_index": 0, "preset_index": 10 },
      "attribution": {
        "source": "Florestan-subset bank",
        "author": "Nando Florestan",
        "license": "Public Domain",
        "license_terms": "Released to the public domain by the author; free to redistribute and perform.",
        "source_url": "https://github.com/schellingb/TinySoundFont",
        "media_title": "florestan-subset.sf2"
      }
    },
    {
      "id": "florestan-taiko",
      "name": "Taiko Ensemble",
      "category": "drums_percussion",
      "tags": ["taiko", "drum", "low", "impact", "cinematic"],
      "artwork": "icon_drums",
      "hardware": "GM",
      "format": "sf2",
      "url": "https://raw.githubusercontent.com/schellingb/TinySoundFont/master/examples/florestan-subset.sf2",
)FANFAREJSON",
    R"FANFAREJSON(      "sha256": "1d890349a4bf0ae8d932000f0157633c03b81e127e479e069238ff382db44a32",
      "bytes": 531786,
      "target_tone": { "bank_index": 0, "preset_index": 116 },
      "attribution": {
        "source": "Florestan-subset bank",
        "author": "Nando Florestan",
        "license": "Public Domain",
        "license_terms": "Released to the public domain by the author; free to redistribute and perform.",
        "source_url": "https://github.com/schellingb/TinySoundFont",
        "media_title": "florestan-subset.sf2"
      }
    },
    {
      "id": "mscore-standard-kit",
      "name": "Standard Drum Kit",
      "category": "drums_percussion",
      "tags": ["kit", "acoustic", "backbeat", "multi", "stage"],
      "artwork": "icon_drums",
      "hardware": "GM",
      "format": "sf2",
      "url": "https://ftp.osuosl.org/pub/musescore/soundfont/MuseScore_General/MuseScore_General.sf2",
      "sha256": "ee51d2c4b1525e70f19a45909c4fd7a2e26d91d115fa89dbf5a6bc413d8b9bf3",
      "bytes": 215614036,
      "target_tone": { "bank_index": 128, "preset_index": 0 },
      "attribution": {
        "source": "MuseScore General 0.2",
        "author": "Frank Wen, Michael Cowgill, S. Christian Collins",
        "license": "MIT",
        "license_terms": "FluidR3 lineage. Acknowledgements and copyright notices must be retained in any derivative work.",
        "source_url": "https://ftp.osuosl.org/pub/musescore/soundfont/MuseScore_General/",
        "media_title": "MuseScore_General.sf2"
      }
    },
    {
      "id": "mscore-choir-aahs",
      "name": "Choir Aahs",
      "category": "choir_vox",
      "tags": ["choir", "vocal", "aahs", "ensemble", "epic"],
      "artwork": "icon_choir_vox",
      "hardware": "GM",
      "format": "sf2",
      "url": "https://ftp.osuosl.org/pub/musescore/soundfont/MuseScore_General/MuseScore_General.sf2",
      "sha256": "ee51d2c4b1525e70f19a45909c4fd7a2e26d91d115fa89dbf5a6bc413d8b9bf3",
      "bytes": 215614036,
      "target_tone": { "bank_index": 0, "preset_index": 52 },
      "attribution": {
        "source": "MuseScore General 0.2",
        "author": "Frank Wen, Michael Cowgill, S. Christian Collins",
        "license": "MIT",
        "license_terms": "FluidR3 lineage. Acknowledgements and copyright notices must be retained in any derivative work.",
        "source_url": "https://ftp.osuosl.org/pub/musescore/soundfont/MuseScore_General/",
        "media_title": "MuseScore_General.sf2"
      }
    },
    {
      "id": "florestan-nylon-guitar",
      "name": "Nylon String Guitar",
      "category": "strings_orchestral",
      "tags": ["guitar", "nylon", "classical", "plucked", "intimate"],
      "artwork": "icon_guitar",
      "hardware": "GM",
      "format": "sf2",
      "url": "https://raw.githubusercontent.com/schellingb/TinySoundFont/master/examples/florestan-subset.sf2",
      "sha256": "1d890349a4bf0ae8d932000f0157633c03b81e127e479e069238ff382db44a32",
      "bytes": 531786,
      "target_tone": { "bank_index": 0, "preset_index": 24 },
      "attribution": {
        "source": "Florestan-subset bank",
        "author": "Nando Florestan",
        "license": "Public Domain",
        "license_terms": "Released to the public domain by the author; free to redistribute and perform.",
        "source_url": "https://github.com/schellingb/TinySoundFont",
        "media_title": "florestan-subset.sf2"
      }
    },
    {
      "id": "mscore-ice-rain",
      "name": "Ice Rain Texture",
      "category": "fx",
      "tags": ["texture", "ambient", "rain", "shimmer", "pad"],
      "artwork": "icon_fx",
      "hardware": "GM",
      "format": "sf2",
      "url": "https://ftp.osuosl.org/pub/musescore/soundfont/MuseScore_General/MuseScore_General.sf2",
      "sha256": "ee51d2c4b1525e70f19a45909c4fd7a2e26d91d115fa89dbf5a6bc413d8b9bf3",
      "bytes": 215614036,
      "target_tone": { "bank_index": 0, "preset_index": 96 },
      "attribution": {
        "source": "MuseScore General 0.2",
        "author": "Frank Wen, Michael Cowgill, S. Christian Collins",
        "license": "MIT",
        "license_terms": "FluidR3 lineage. Acknowledgements and copyright notices must be retained in any derivative work.",
        "source_url": "https://ftp.osuosl.org/pub/musescore/soundfont/MuseScore_General/",
        "media_title": "MuseScore_General.sf2"
      }
    },
    {
      "id": "mscore-fret-noise",
      "name": "Fret Noise Scrape",
      "category": "fx",
      "tags": ["noise", "scrape", "texture", "guitar", "transition"],
      "artwork": "icon_fx",
      "hardware": "GM",
      "format": "sf2",
      "url": "https://ftp.osuosl.org/pub/musescore/soundfont/MuseScore_General/MuseScore_General.sf2",
      "sha256": "ee51d2c4b1525e70f19a45909c4fd7a2e26d91d115fa89dbf5a6bc413d8b9bf3",
      "bytes": 215614036,
      "target_tone": { "bank_index": 0, "preset_index": 120 },
      "attribution": {
        "source": "MuseScore General 0.2",
        "author": "Frank Wen, Michael Cowgill, S. Christian Collins",
        "license": "MIT",
        "license_terms": "FluidR3 lineage. Acknowledgements and copyright notices must be retained in any derivative work.",
        "source_url": "https://ftp.osuosl.org/pub/musescore/soundfont/MuseScore_General/",
        "media_title": "MuseScore_General.sf2"
      }
    },
        {
          "id": "sfcd-ii-acstgtr",
          "name": "Acoustic Guitar (SoundFont CD II)",
          "category": "strings_orchestral",
          "tags": [
            "sfcd",
            "creative",
            "cd-rom",
            "community"
          ],
          "artwork": "icon_badge_sf2",
          "hardware": "SoundFont CD II",
          "format": "sf2",
          "url": "https://archive.org/download/sfcd-ii-l-7/SFCD_II_L7.ISO",
          "sha256": "e4e1992c9b476e82ca8a1bba6a6e4835fd10ff83cc241f7984a9280180cc8022",
          "bytes": 318281728,
          "archive_member": "ACSTGTRM.SF2",
          "target_tone": {
            "bank_index": 0,
            "preset_index": 0
          },
          "attribution": {
            "source": "Creative SoundFont CD II",
            "author": "Creative Technology Ltd",
            "license": "Freely distributable with attribution (community archive copy)",
            "license_terms": "Historic Creative CD-ROM banks, distributed via archive.org. Fanfare links rather than redistributes.",
            "source_url": "https://archive.org/details/sfcd-ii-l-7",
            "media_title": "ACSTGTRM.SF2"
          }
        },
        {
          "id": "sfcd-ii-bastimps",
          "name": "Bastimps (SoundFont CD II)",
          "category": "drums_percussion",
          "tags": [
            "sfcd",
            "creative",
            "cd-rom",
            "community"
          ],
          "artwork": "icon_badge_sf2",
          "hardware": "SoundFont CD II",
          "format": "sf2",
          "url": "https://archive.org/download/sfcd-ii-l-7/SFCD_II_L7.ISO",
          "sha256": "e4e1992c9b476e82ca8a1bba6a6e4835fd10ff83cc241f7984a9280180cc8022",
          "bytes": 318281728,
          "archive_member": "BASTIMPS.SF2",
          "target_tone": {
            "bank_index": 0,
            "preset_index": 0
          },
          "attribution": {
            "source": "Creative SoundFont CD II",
            "author": "Creative Technology Ltd",
            "license": "Freely distributable with attribution (community archive copy)",
            "license_terms": "Historic Creative CD-ROM banks, distributed via archive.org. Fanfare links rather than redistributes.",
            "source_url": "https://archive.org/details/sfcd-ii-l-7",
            "media_title": "BASTIMPS.SF2"
          }
        },
        {
          "id": "sfcd-ii-chapstks",
          "name": "Chapman Stick (SoundFont CD II)",
          "category": "bass",
          "tags": [
            "sfcd",
            "creative",
            "cd-rom",
            "community"
          ],
          "artwork": "icon_badge_sf2",
          "hardware": "SoundFont CD II",
          "format": "sf2",
          "url": "https://archive.org/download/sfcd-ii-l-7/SFCD_II_L7.ISO",
          "sha256": "e4e1992c9b476e82ca8a1bba6a6e4835fd10ff83cc241f7984a9280180cc8022",
          "bytes": 318281728,
          "archive_member": "CHAPSTKS.SF2",
          "target_tone": {
            "bank_index": 0,
            "preset_index": 0
          },
          "attribution": {
            "source": "Creative SoundFont CD II",
            "author": "Creative Technology Ltd",
            "license": "Freely distributable with attribution (community archive copy)",
            "license_terms": "Historic Creative CD-ROM banks, distributed via archive.org. Fanfare links rather than redistributes.",
            "source_url": "https://archive.org/details/sfcd-ii-l-7",
            "media_title": "CHAPSTKS.SF2"
          }
        },
        {
          "id": "sfcd-ii-dulcimrs",
          "name": "Dulcimrs (SoundFont CD II)",
          "category": "strings_orchestral",
          "tags": [
            "sfcd",
            "creative",
            "cd-rom",
            "community"
          ],
          "artwork": "icon_badge_sf2",
          "hardware": "SoundFont CD II",
          "format": "sf2",
          "url": "https://archive.org/download/sfcd-ii-l-7/SFCD_II_L7.ISO",
          "sha256": "e4e1992c9b476e82ca8a1bba6a6e4835fd10ff83cc241f7984a9280180cc8022",
          "bytes": 318281728,
          "archive_member": "DULCIMRS.SF2",
          "target_tone": {
            "bank_index": 0,
            "preset_index": 0
          },
          "attribution": {
            "source": "Creative SoundFont CD II",
            "author": "Creative Technology Ltd",
            "license": "Freely distributable with attribution (community archive copy)",
            "license_terms": "Historic Creative CD-ROM banks, distributed via archive.org. Fanfare links rather than redistributes.",
            "source_url": "https://archive.org/details/sfcd-ii-l-7",
            "media_title": "DULCIMRS.SF2"
          }
        },
        {
          "id": "sfcd-ii-elperc",
          "name": "Electronic Percussion (SoundFont CD II)",
          "category": "drums_percussion",
          "tags": [
            "sfcd",
            "creative",
            "cd-rom",
            "community"
          ],
          "artwork": "icon_badge_sf2",
          "hardware": "SoundFont CD II",
          "format": "sf2",
          "url": "https://archive.org/download/sfcd-ii-l-7/SFCD_II_L7.ISO",
          "sha256": "e4e1992c9b476e82ca8a1bba6a6e4835fd10ff83cc241f7984a9280180cc8022",
          "bytes": 318281728,
          "archive_member": "ELPERC_M.SF2",
          "target_tone": {
            "bank_index": 0,
            "preset_index": 0
          },
          "attribution": {
            "source": "Creative SoundFont CD II",
            "author": "Creative Technology Ltd",
            "license": "Freely distributable with attribution (community archive copy)",
            "license_terms": "Historic Creative CD-ROM banks, distributed via archive.org. Fanfare links rather than redistributes.",
            "source_url": "https://archive.org/details/sfcd-ii-l-7",
            "media_title": "ELPERC_M.SF2"
          }
        },
        {
          "id": "sfcd-ii-elsitar",
          "name": "Electric Sitar (SoundFont CD II)",
          "category": "strings_orchestral",
          "tags": [
            "sfcd",
            "creative",
            "cd-rom",
            "community"
          ],
          "artwork": "icon_badge_sf2",
          "hardware": "SoundFont CD II",
          "format": "sf2",
          "url": "https://archive.org/download/sfcd-ii-l-7/SFCD_II_L7.ISO",
          "sha256": "e4e1992c9b476e82ca8a1bba6a6e4835fd10ff83cc241f7984a9280180cc8022",
          "bytes": 318281728,
          "archive_member": "ELSITARM.SF2",
          "target_tone": {
            "bank_index": 0,
            "preset_index": 0
          },
          "attribution": {
)FANFAREJSON",
    R"FANFAREJSON(            "source": "Creative SoundFont CD II",
            "author": "Creative Technology Ltd",
            "license": "Freely distributable with attribution (community archive copy)",
            "license_terms": "Historic Creative CD-ROM banks, distributed via archive.org. Fanfare links rather than redistributes.",
            "source_url": "https://archive.org/details/sfcd-ii-l-7",
            "media_title": "ELSITARM.SF2"
          }
        },
        {
          "id": "sfcd-ii-funkbas",
          "name": "Funk Bass (SoundFont CD II)",
          "category": "bass",
          "tags": [
            "sfcd",
            "creative",
            "cd-rom",
            "community"
          ],
          "artwork": "icon_badge_sf2",
          "hardware": "SoundFont CD II",
          "format": "sf2",
          "url": "https://archive.org/download/sfcd-ii-l-7/SFCD_II_L7.ISO",
          "sha256": "e4e1992c9b476e82ca8a1bba6a6e4835fd10ff83cc241f7984a9280180cc8022",
          "bytes": 318281728,
          "archive_member": "FUNKBASM.SF2",
          "target_tone": {
            "bank_index": 0,
            "preset_index": 0
          },
          "attribution": {
            "source": "Creative SoundFont CD II",
            "author": "Creative Technology Ltd",
            "license": "Freely distributable with attribution (community archive copy)",
            "license_terms": "Historic Creative CD-ROM banks, distributed via archive.org. Fanfare links rather than redistributes.",
            "source_url": "https://archive.org/details/sfcd-ii-l-7",
            "media_title": "FUNKBASM.SF2"
          }
        },
        {
          "id": "sfcd-ii-fuzzgtrs",
          "name": "Fuzz Guitars (SoundFont CD II)",
          "category": "strings_orchestral",
          "tags": [
            "sfcd",
            "creative",
            "cd-rom",
            "community"
          ],
          "artwork": "icon_badge_sf2",
          "hardware": "SoundFont CD II",
          "format": "sf2",
          "url": "https://archive.org/download/sfcd-ii-l-7/SFCD_II_L7.ISO",
          "sha256": "e4e1992c9b476e82ca8a1bba6a6e4835fd10ff83cc241f7984a9280180cc8022",
          "bytes": 318281728,
          "archive_member": "FUZZGTRS.SF2",
          "target_tone": {
            "bank_index": 0,
            "preset_index": 0
          },
          "attribution": {
            "source": "Creative SoundFont CD II",
            "author": "Creative Technology Ltd",
            "license": "Freely distributable with attribution (community archive copy)",
            "license_terms": "Historic Creative CD-ROM banks, distributed via archive.org. Fanfare links rather than redistributes.",
            "source_url": "https://archive.org/details/sfcd-ii-l-7",
            "media_title": "FUZZGTRS.SF2"
          }
        },
        {
          "id": "sfcd-ii-harmonis",
          "name": "Harmonica (SoundFont CD II)",
          "category": "brass_winds",
          "tags": [
            "sfcd",
            "creative",
            "cd-rom",
            "community"
          ],
          "artwork": "icon_badge_sf2",
          "hardware": "SoundFont CD II",
          "format": "sf2",
          "url": "https://archive.org/download/sfcd-ii-l-7/SFCD_II_L7.ISO",
          "sha256": "e4e1992c9b476e82ca8a1bba6a6e4835fd10ff83cc241f7984a9280180cc8022",
          "bytes": 318281728,
          "archive_member": "HARMONIS.SF2",
          "target_tone": {
            "bank_index": 0,
            "preset_index": 0
          },
          "attribution": {
            "source": "Creative SoundFont CD II",
            "author": "Creative Technology Ltd",
            "license": "Freely distributable with attribution (community archive copy)",
            "license_terms": "Historic Creative CD-ROM banks, distributed via archive.org. Fanfare links rather than redistributes.",
            "source_url": "https://archive.org/details/sfcd-ii-l-7",
            "media_title": "HARMONIS.SF2"
          }
        },
        {
          "id": "sfcd-ii-jazzgtrs",
          "name": "Jazz Guitars (SoundFont CD II)",
          "category": "strings_orchestral",
          "tags": [
            "sfcd",
            "creative",
            "cd-rom",
            "community"
          ],
          "artwork": "icon_badge_sf2",
          "hardware": "SoundFont CD II",
          "format": "sf2",
          "url": "https://archive.org/download/sfcd-ii-l-7/SFCD_II_L7.ISO",
          "sha256": "e4e1992c9b476e82ca8a1bba6a6e4835fd10ff83cc241f7984a9280180cc8022",
          "bytes": 318281728,
          "archive_member": "JAZZGTRS.SF2",
          "target_tone": {
            "bank_index": 0,
            "preset_index": 0
          },
          "attribution": {
            "source": "Creative SoundFont CD II",
            "author": "Creative Technology Ltd",
            "license": "Freely distributable with attribution (community archive copy)",
            "license_terms": "Historic Creative CD-ROM banks, distributed via archive.org. Fanfare links rather than redistributes.",
            "source_url": "https://archive.org/details/sfcd-ii-l-7",
            "media_title": "JAZZGTRS.SF2"
          }
        },
        {
          "id": "sfcd-ii-jazzkit",
          "name": "Jazz Drum Kit (SoundFont CD II)",
          "category": "drums_percussion",
          "tags": [
            "sfcd",
            "creative",
            "cd-rom",
            "community"
          ],
          "artwork": "icon_badge_sf2",
          "hardware": "SoundFont CD II",
          "format": "sf2",
          "url": "https://archive.org/download/sfcd-ii-l-7/SFCD_II_L7.ISO",
          "sha256": "e4e1992c9b476e82ca8a1bba6a6e4835fd10ff83cc241f7984a9280180cc8022",
          "bytes": 318281728,
          "archive_member": "JAZZKITM.SF2",
          "target_tone": {
            "bank_index": 0,
            "preset_index": 0
          },
          "attribution": {
            "source": "Creative SoundFont CD II",
            "author": "Creative Technology Ltd",
            "license": "Freely distributable with attribution (community archive copy)",
            "license_terms": "Historic Creative CD-ROM banks, distributed via archive.org. Fanfare links rather than redistributes.",
            "source_url": "https://archive.org/details/sfcd-ii-l-7",
            "media_title": "JAZZKITM.SF2"
          }
        },
        {
          "id": "sfcd-ii-latdru",
          "name": "Latin Drums (SoundFont CD II)",
          "category": "drums_percussion",
          "tags": [
            "sfcd",
            "creative",
            "cd-rom",
            "community"
          ],
          "artwork": "icon_badge_sf2",
          "hardware": "SoundFont CD II",
          "format": "sf2",
          "url": "https://archive.org/download/sfcd-ii-l-7/SFCD_II_L7.ISO",
          "sha256": "e4e1992c9b476e82ca8a1bba6a6e4835fd10ff83cc241f7984a9280180cc8022",
          "bytes": 318281728,
          "archive_member": "LATDRUMM.SF2",
          "target_tone": {
            "bank_index": 0,
            "preset_index": 0
          },
          "attribution": {
            "source": "Creative SoundFont CD II",
            "author": "Creative Technology Ltd",
            "license": "Freely distributable with attribution (community archive copy)",
            "license_terms": "Historic Creative CD-ROM banks, distributed via archive.org. Fanfare links rather than redistributes.",
            "source_url": "https://archive.org/details/sfcd-ii-l-7",
            "media_title": "LATDRUMM.SF2"
          }
        },
        {
          "id": "sfcd-ii-lathands",
          "name": "Latin Hands Percussion (SoundFont CD II)",
          "category": "drums_percussion",
          "tags": [
            "sfcd",
            "creative",
            "cd-rom",
            "community"
          ],
          "artwork": "icon_badge_sf2",
          "hardware": "SoundFont CD II",
          "format": "sf2",
          "url": "https://archive.org/download/sfcd-ii-l-7/SFCD_II_L7.ISO",
          "sha256": "e4e1992c9b476e82ca8a1bba6a6e4835fd10ff83cc241f7984a9280180cc8022",
          "bytes": 318281728,
          "archive_member": "LATHANDS.SF2",
          "target_tone": {
            "bank_index": 0,
            "preset_index": 0
          },
          "attribution": {
            "source": "Creative SoundFont CD II",
            "author": "Creative Technology Ltd",
            "license": "Freely distributable with attribution (community archive copy)",
            "license_terms": "Historic Creative CD-ROM banks, distributed via archive.org. Fanfare links rather than redistributes.",
            "source_url": "https://archive.org/details/sfcd-ii-l-7",
            "media_title": "LATHANDS.SF2"
          }
        },
        {
          "id": "sfcd-ii-mandolns",
          "name": "Mandolins (SoundFont CD II)",
          "category": "strings_orchestral",
          "tags": [
            "sfcd",
            "creative",
            "cd-rom",
            "community"
          ],
          "artwork": "icon_badge_sf2",
          "hardware": "SoundFont CD II",
          "format": "sf2",
          "url": "https://archive.org/download/sfcd-ii-l-7/SFCD_II_L7.ISO",
          "sha256": "e4e1992c9b476e82ca8a1bba6a6e4835fd10ff83cc241f7984a9280180cc8022",
          "bytes": 318281728,
          "archive_member": "MANDOLNS.SF2",
          "target_tone": {
            "bank_index": 0,
            "preset_index": 0
          },
          "attribution": {
            "source": "Creative SoundFont CD II",
            "author": "Creative Technology Ltd",
            "license": "Freely distributable with attribution (community archive copy)",
            "license_terms": "Historic Creative CD-ROM banks, distributed via archive.org. Fanfare links rather than redistributes.",
            "source_url": "https://archive.org/details/sfcd-ii-l-7",
            "media_title": "MANDOLNS.SF2"
          }
        },
        {
          "id": "sfcd-ii-mtldrums",
          "name": "Metal Drums (SoundFont CD II)",
          "category": "drums_percussion",
          "tags": [
            "sfcd",
            "creative",
            "cd-rom",
            "community"
          ],
          "artwork": "icon_badge_sf2",
          "hardware": "SoundFont CD II",
          "format": "sf2",
          "url": "https://archive.org/download/sfcd-ii-l-7/SFCD_II_L7.ISO",
          "sha256": "e4e1992c9b476e82ca8a1bba6a6e4835fd10ff83cc241f7984a9280180cc8022",
          "bytes": 318281728,
          "archive_member": "MTLDRUMS.SF2",
          "target_tone": {
            "bank_index": 0,
            "preset_index": 0
          },
          "attribution": {
            "source": "Creative SoundFont CD II",
            "author": "Creative Technology Ltd",
            "license": "Freely distributable with attribution (community archive copy)",
            "license_terms": "Historic Creative CD-ROM banks, distributed via archive.org. Fanfare links rather than redistributes.",
            "source_url": "https://archive.org/details/sfcd-ii-l-7",
            "media_title": "MTLDRUMS.SF2"
          }
        },
        {
          "id": "sfcd-ii-nylngtrl",
          "name": "Nylngtrl (SoundFont CD II)",
          "category": "strings_orchestral",
          "tags": [
            "sfcd",
            "creative",
            "cd-rom",
            "community"
          ],
          "artwork": "icon_badge_sf2",
          "hardware": "SoundFont CD II",
          "format": "sf2",
          "url": "https://archive.org/download/sfcd-ii-l-7/SFCD_II_L7.ISO",
          "sha256": "e4e1992c9b476e82ca8a1bba6a6e4835fd10ff83cc241f7984a9280180cc8022",
          "bytes": 318281728,
          "archive_member": "NYLNGTRL.SF2",
          "target_tone": {
            "bank_index": 0,
            "preset_index": 0
          },
          "attribution": {
            "source": "Creative SoundFont CD II",
            "author": "Creative Technology Ltd",
)FANFAREJSON",
    R"FANFAREJSON(            "license": "Freely distributable with attribution (community archive copy)",
            "license_terms": "Historic Creative CD-ROM banks, distributed via archive.org. Fanfare links rather than redistributes.",
            "source_url": "https://archive.org/details/sfcd-ii-l-7",
            "media_title": "NYLNGTRL.SF2"
          }
        },
        {
          "id": "sfcd-ii-orchhrp",
          "name": "Orchhrpm (SoundFont CD II)",
          "category": "strings_orchestral",
          "tags": [
            "sfcd",
            "creative",
            "cd-rom",
            "community"
          ],
          "artwork": "icon_badge_sf2",
          "hardware": "SoundFont CD II",
          "format": "sf2",
          "url": "https://archive.org/download/sfcd-ii-l-7/SFCD_II_L7.ISO",
          "sha256": "e4e1992c9b476e82ca8a1bba6a6e4835fd10ff83cc241f7984a9280180cc8022",
          "bytes": 318281728,
          "archive_member": "ORCHHRPM.SF2",
          "target_tone": {
            "bank_index": 0,
            "preset_index": 0
          },
          "attribution": {
            "source": "Creative SoundFont CD II",
            "author": "Creative Technology Ltd",
            "license": "Freely distributable with attribution (community archive copy)",
            "license_terms": "Historic Creative CD-ROM banks, distributed via archive.org. Fanfare links rather than redistributes.",
            "source_url": "https://archive.org/details/sfcd-ii-l-7",
            "media_title": "ORCHHRPM.SF2"
          }
        },
        {
          "id": "sfcd-ii-pizzbas",
          "name": "Pizzicato Bass (SoundFont CD II)",
          "category": "strings_orchestral",
          "tags": [
            "sfcd",
            "creative",
            "cd-rom",
            "community"
          ],
          "artwork": "icon_badge_sf2",
          "hardware": "SoundFont CD II",
          "format": "sf2",
          "url": "https://archive.org/download/sfcd-ii-l-7/SFCD_II_L7.ISO",
          "sha256": "e4e1992c9b476e82ca8a1bba6a6e4835fd10ff83cc241f7984a9280180cc8022",
          "bytes": 318281728,
          "archive_member": "PIZZBASM.SF2",
          "target_tone": {
            "bank_index": 0,
            "preset_index": 0
          },
          "attribution": {
            "source": "Creative SoundFont CD II",
            "author": "Creative Technology Ltd",
            "license": "Freely distributable with attribution (community archive copy)",
            "license_terms": "Historic Creative CD-ROM banks, distributed via archive.org. Fanfare links rather than redistributes.",
            "source_url": "https://archive.org/details/sfcd-ii-l-7",
            "media_title": "PIZZBASM.SF2"
          }
        },
        {
          "id": "sfcd-ii-popdrums",
          "name": "Pop Drums (SoundFont CD II)",
          "category": "drums_percussion",
          "tags": [
            "sfcd",
            "creative",
            "cd-rom",
            "community"
          ],
          "artwork": "icon_badge_sf2",
          "hardware": "SoundFont CD II",
          "format": "sf2",
          "url": "https://archive.org/download/sfcd-ii-l-7/SFCD_II_L7.ISO",
          "sha256": "e4e1992c9b476e82ca8a1bba6a6e4835fd10ff83cc241f7984a9280180cc8022",
          "bytes": 318281728,
          "archive_member": "POPDRUMS.SF2",
          "target_tone": {
            "bank_index": 0,
            "preset_index": 0
          },
          "attribution": {
            "source": "Creative SoundFont CD II",
            "author": "Creative Technology Ltd",
            "license": "Freely distributable with attribution (community archive copy)",
            "license_terms": "Historic Creative CD-ROM banks, distributed via archive.org. Fanfare links rather than redistributes.",
            "source_url": "https://archive.org/details/sfcd-ii-l-7",
            "media_title": "POPDRUMS.SF2"
          }
        },
        {
          "id": "sfcd-ii-popgtrss",
          "name": "Pop Guitars (SoundFont CD II)",
          "category": "strings_orchestral",
          "tags": [
            "sfcd",
            "creative",
            "cd-rom",
            "community"
          ],
          "artwork": "icon_badge_sf2",
          "hardware": "SoundFont CD II",
          "format": "sf2",
          "url": "https://archive.org/download/sfcd-ii-l-7/SFCD_II_L7.ISO",
          "sha256": "e4e1992c9b476e82ca8a1bba6a6e4835fd10ff83cc241f7984a9280180cc8022",
          "bytes": 318281728,
          "archive_member": "POPGTRSS.SF2",
          "target_tone": {
            "bank_index": 0,
            "preset_index": 0
          },
          "attribution": {
            "source": "Creative SoundFont CD II",
            "author": "Creative Technology Ltd",
            "license": "Freely distributable with attribution (community archive copy)",
            "license_terms": "Historic Creative CD-ROM banks, distributed via archive.org. Fanfare links rather than redistributes.",
            "source_url": "https://archive.org/details/sfcd-ii-l-7",
            "media_title": "POPGTRSS.SF2"
          }
        },
        {
          "id": "sfcd-ii-ratdrums",
          "name": "Ratm Drum Kit (SoundFont CD II)",
          "category": "drums_percussion",
          "tags": [
            "sfcd",
            "creative",
            "cd-rom",
            "community"
          ],
          "artwork": "icon_badge_sf2",
          "hardware": "SoundFont CD II",
          "format": "sf2",
          "url": "https://archive.org/download/sfcd-ii-l-7/SFCD_II_L7.ISO",
          "sha256": "e4e1992c9b476e82ca8a1bba6a6e4835fd10ff83cc241f7984a9280180cc8022",
          "bytes": 318281728,
          "archive_member": "RATDRUMS.SF2",
          "target_tone": {
            "bank_index": 0,
            "preset_index": 0
          },
          "attribution": {
            "source": "Creative SoundFont CD II",
            "author": "Creative Technology Ltd",
            "license": "Freely distributable with attribution (community archive copy)",
            "license_terms": "Historic Creative CD-ROM banks, distributed via archive.org. Fanfare links rather than redistributes.",
            "source_url": "https://archive.org/details/sfcd-ii-l-7",
            "media_title": "RATDRUMS.SF2"
          }
        },
        {
          "id": "sfcd-ii-rokbass",
          "name": "Rokbassm (SoundFont CD II)",
          "category": "bass",
          "tags": [
            "sfcd",
            "creative",
            "cd-rom",
            "community"
          ],
          "artwork": "icon_badge_sf2",
          "hardware": "SoundFont CD II",
          "format": "sf2",
          "url": "https://archive.org/download/sfcd-ii-l-7/SFCD_II_L7.ISO",
          "sha256": "e4e1992c9b476e82ca8a1bba6a6e4835fd10ff83cc241f7984a9280180cc8022",
          "bytes": 318281728,
          "archive_member": "ROKBASSM.SF2",
          "target_tone": {
            "bank_index": 0,
            "preset_index": 0
          },
          "attribution": {
            "source": "Creative SoundFont CD II",
            "author": "Creative Technology Ltd",
            "license": "Freely distributable with attribution (community archive copy)",
            "license_terms": "Historic Creative CD-ROM banks, distributed via archive.org. Fanfare links rather than redistributes.",
            "source_url": "https://archive.org/details/sfcd-ii-l-7",
            "media_title": "ROKBASSM.SF2"
          }
        },
        {
          "id": "sfcd-ii-synfx01",
          "name": "Synth FX (SoundFont CD II)",
          "category": "synth_pads",
          "tags": [
            "sfcd",
            "creative",
            "cd-rom",
            "community"
          ],
          "artwork": "icon_badge_sf2",
          "hardware": "SoundFont CD II",
          "format": "sf2",
          "url": "https://archive.org/download/sfcd-ii-l-7/SFCD_II_L7.ISO",
          "sha256": "e4e1992c9b476e82ca8a1bba6a6e4835fd10ff83cc241f7984a9280180cc8022",
          "bytes": 318281728,
          "archive_member": "SYNFX01M.SF2",
          "target_tone": {
            "bank_index": 0,
            "preset_index": 0
          },
          "attribution": {
            "source": "Creative SoundFont CD II",
            "author": "Creative Technology Ltd",
            "license": "Freely distributable with attribution (community archive copy)",
            "license_terms": "Historic Creative CD-ROM banks, distributed via archive.org. Fanfare links rather than redistributes.",
            "source_url": "https://archive.org/details/sfcd-ii-l-7",
            "media_title": "SYNFX01M.SF2"
          }
        },
        {
          "id": "sfcd-ii-synfx02",
          "name": "Synfx02M (SoundFont CD II)",
          "category": "synth_pads",
          "tags": [
            "sfcd",
            "creative",
            "cd-rom",
            "community"
          ],
          "artwork": "icon_badge_sf2",
          "hardware": "SoundFont CD II",
          "format": "sf2",
          "url": "https://archive.org/download/sfcd-ii-l-7/SFCD_II_L7.ISO",
          "sha256": "e4e1992c9b476e82ca8a1bba6a6e4835fd10ff83cc241f7984a9280180cc8022",
          "bytes": 318281728,
          "archive_member": "SYNFX02M.SF2",
          "target_tone": {
            "bank_index": 0,
            "preset_index": 0
          },
          "attribution": {
            "source": "Creative SoundFont CD II",
            "author": "Creative Technology Ltd",
            "license": "Freely distributable with attribution (community archive copy)",
            "license_terms": "Historic Creative CD-ROM banks, distributed via archive.org. Fanfare links rather than redistributes.",
            "source_url": "https://archive.org/details/sfcd-ii-l-7",
            "media_title": "SYNFX02M.SF2"
          }
        },
        {
          "id": "sfcd-ii-synth01s",
          "name": "Synth Bank 1 (SoundFont CD II)",
          "category": "synth_pads",
          "tags": [
            "sfcd",
            "creative",
            "cd-rom",
            "community"
          ],
          "artwork": "icon_badge_sf2",
          "hardware": "SoundFont CD II",
          "format": "sf2",
          "url": "https://archive.org/download/sfcd-ii-l-7/SFCD_II_L7.ISO",
          "sha256": "e4e1992c9b476e82ca8a1bba6a6e4835fd10ff83cc241f7984a9280180cc8022",
          "bytes": 318281728,
          "archive_member": "SYNTH01S.SF2",
          "target_tone": {
            "bank_index": 0,
            "preset_index": 0
          },
          "attribution": {
            "source": "Creative SoundFont CD II",
            "author": "Creative Technology Ltd",
            "license": "Freely distributable with attribution (community archive copy)",
            "license_terms": "Historic Creative CD-ROM banks, distributed via archive.org. Fanfare links rather than redistributes.",
            "source_url": "https://archive.org/details/sfcd-ii-l-7",
            "media_title": "SYNTH01S.SF2"
          }
        },
        {
          "id": "sfcd-ii-synth02s",
          "name": "Synth Bank 2 (SoundFont CD II)",
          "category": "synth_pads",
          "tags": [
            "sfcd",
            "creative",
            "cd-rom",
            "community"
          ],
          "artwork": "icon_badge_sf2",
          "hardware": "SoundFont CD II",
          "format": "sf2",
          "url": "https://archive.org/download/sfcd-ii-l-7/SFCD_II_L7.ISO",
          "sha256": "e4e1992c9b476e82ca8a1bba6a6e4835fd10ff83cc241f7984a9280180cc8022",
          "bytes": 318281728,
          "archive_member": "SYNTH02S.SF2",
          "target_tone": {
            "bank_index": 0,
            "preset_index": 0
          },
          "attribution": {
            "source": "Creative SoundFont CD II",
            "author": "Creative Technology Ltd",
            "license": "Freely distributable with attribution (community archive copy)",
)FANFAREJSON",
    R"FANFAREJSON(            "license_terms": "Historic Creative CD-ROM banks, distributed via archive.org. Fanfare links rather than redistributes.",
            "source_url": "https://archive.org/details/sfcd-ii-l-7",
            "media_title": "SYNTH02S.SF2"
          }
        },
        {
          "id": "sfcd-ii-synth03s",
          "name": "Synth Bank 3 (SoundFont CD II)",
          "category": "synth_pads",
          "tags": [
            "sfcd",
            "creative",
            "cd-rom",
            "community"
          ],
          "artwork": "icon_badge_sf2",
          "hardware": "SoundFont CD II",
          "format": "sf2",
          "url": "https://archive.org/download/sfcd-ii-l-7/SFCD_II_L7.ISO",
          "sha256": "e4e1992c9b476e82ca8a1bba6a6e4835fd10ff83cc241f7984a9280180cc8022",
          "bytes": 318281728,
          "archive_member": "SYNTH03S.SF2",
          "target_tone": {
            "bank_index": 0,
            "preset_index": 0
          },
          "attribution": {
            "source": "Creative SoundFont CD II",
            "author": "Creative Technology Ltd",
            "license": "Freely distributable with attribution (community archive copy)",
            "license_terms": "Historic Creative CD-ROM banks, distributed via archive.org. Fanfare links rather than redistributes.",
            "source_url": "https://archive.org/details/sfcd-ii-l-7",
            "media_title": "SYNTH03S.SF2"
          }
        },
        {
          "id": "sfcd-ii-synth04s",
          "name": "Synth Bank 4 (SoundFont CD II)",
          "category": "synth_pads",
          "tags": [
            "sfcd",
            "creative",
            "cd-rom",
            "community"
          ],
          "artwork": "icon_badge_sf2",
          "hardware": "SoundFont CD II",
          "format": "sf2",
          "url": "https://archive.org/download/sfcd-ii-l-7/SFCD_II_L7.ISO",
          "sha256": "e4e1992c9b476e82ca8a1bba6a6e4835fd10ff83cc241f7984a9280180cc8022",
          "bytes": 318281728,
          "archive_member": "SYNTH04S.SF2",
          "target_tone": {
            "bank_index": 0,
            "preset_index": 0
          },
          "attribution": {
            "source": "Creative SoundFont CD II",
            "author": "Creative Technology Ltd",
            "license": "Freely distributable with attribution (community archive copy)",
            "license_terms": "Historic Creative CD-ROM banks, distributed via archive.org. Fanfare links rather than redistributes.",
            "source_url": "https://archive.org/details/sfcd-ii-l-7",
            "media_title": "SYNTH04S.SF2"
          }
        },
        {
          "id": "sfcd-ii-synth05s",
          "name": "Synth Bank 5 (SoundFont CD II)",
          "category": "synth_pads",
          "tags": [
            "sfcd",
            "creative",
            "cd-rom",
            "community"
          ],
          "artwork": "icon_badge_sf2",
          "hardware": "SoundFont CD II",
          "format": "sf2",
          "url": "https://archive.org/download/sfcd-ii-l-7/SFCD_II_L7.ISO",
          "sha256": "e4e1992c9b476e82ca8a1bba6a6e4835fd10ff83cc241f7984a9280180cc8022",
          "bytes": 318281728,
          "archive_member": "SYNTH05S.SF2",
          "target_tone": {
            "bank_index": 0,
            "preset_index": 0
          },
          "attribution": {
            "source": "Creative SoundFont CD II",
            "author": "Creative Technology Ltd",
            "license": "Freely distributable with attribution (community archive copy)",
            "license_terms": "Historic Creative CD-ROM banks, distributed via archive.org. Fanfare links rather than redistributes.",
            "source_url": "https://archive.org/details/sfcd-ii-l-7",
            "media_title": "SYNTH05S.SF2"
          }
        },
        {
          "id": "sfcd-ii-twelvst",
          "name": "Twelve-String Guitar (SoundFont CD II)",
          "category": "strings_orchestral",
          "tags": [
            "sfcd",
            "creative",
            "cd-rom",
            "community"
          ],
          "artwork": "icon_badge_sf2",
          "hardware": "SoundFont CD II",
          "format": "sf2",
          "url": "https://archive.org/download/sfcd-ii-l-7/SFCD_II_L7.ISO",
          "sha256": "e4e1992c9b476e82ca8a1bba6a6e4835fd10ff83cc241f7984a9280180cc8022",
          "bytes": 318281728,
          "archive_member": "TWELVSTM.SF2",
          "target_tone": {
            "bank_index": 0,
            "preset_index": 0
          },
          "attribution": {
            "source": "Creative SoundFont CD II",
            "author": "Creative Technology Ltd",
            "license": "Freely distributable with attribution (community archive copy)",
            "license_terms": "Historic Creative CD-ROM banks, distributed via archive.org. Fanfare links rather than redistributes.",
            "source_url": "https://archive.org/details/sfcd-ii-l-7",
            "media_title": "TWELVSTM.SF2"
          }
        },
        {
          "id": "bank-accurate-salamander",
          "name": "Accurate Salamander Grand Piano V6.2e (SFZ+ samples, compiled on install)",
          "category": "piano_keys",
          "tags": [
            "piano",
            "grand",
            "sfz",
            "community",
            "hi-res"
          ],
          "artwork": "icon_piano_keys",
          "hardware": "General MIDI",
          "format": "sf2",
          "url": "https://archive.org/download/httpswww.ir.isas.jaxa.jpcyamauchaccuratesalamander/AccurateSalamanderGrandPianoV6.2e_48khz24bit.zip",
          "sha256": "",
          "md5": "9088f95ad7ecf1d8db5a98921709a4d7",
          "bytes": 1663779379,
          "target_tone": {
            "bank_index": 0,
            "preset_index": 0
          },
          "attribution": {
            "source": "AccurateSalamander V6.2e",
            "author": "Chisato Yamauchi (ISAS/JAXA)",
            "license": "CC-BY 3.0",
            "license_terms": "Creative Commons Attribution 3.0. Fanfare links rather than redistributes; the download is served by archive.org. SFZ+WAV tree compiled to a SoundFont bank at install time.",
            "source_url": "https://www.ir.isas.jaxa.jp/~cyamauch/AccurateSalamander/",
            "media_title": "AccurateSalamanderGrandPianoV6.2e_48khz24bit.zip"
          }
        },
        {
          "id": "bank-twilight-salamander",
          "name": "Twilight Salamander Grand Piano V6.2e (SFZ+ samples, compiled on install)",
          "category": "piano_keys",
          "tags": [
            "piano",
            "grand",
            "sfz",
            "community",
            "hi-res"
          ],
          "artwork": "icon_piano_keys",
          "hardware": "General MIDI",
          "format": "sf2",
          "url": "https://archive.org/download/httpswww.ir.isas.jaxa.jpcyamauchaccuratesalamander/TwilightSalamanderGrandPianoV6.2e_48khz24bit.zip",
          "sha256": "",
          "md5": "3d3079135fddc2a47bd926419c16d3c4",
          "bytes": 1693801023,
          "target_tone": {
            "bank_index": 0,
            "preset_index": 0
          },
          "attribution": {
            "source": "AccurateSalamander V6.2e",
            "author": "Chisato Yamauchi (ISAS/JAXA)",
            "license": "CC-BY 3.0",
            "license_terms": "Creative Commons Attribution 3.0. Fanfare links rather than redistributes; the download is served by archive.org. SFZ+WAV tree compiled to a SoundFont bank at install time.",
            "source_url": "https://www.ir.isas.jaxa.jp/~cyamauch/AccurateSalamander/",
            "media_title": "TwilightSalamanderGrandPianoV6.2e_48khz24bit.zip"
          }
        },
        {
          "id": "bank-moonlight-salamander",
          "name": "Moonlight Salamander Grand Piano V6.2e (SFZ+ samples, compiled on install)",
          "category": "piano_keys",
          "tags": [
            "piano",
            "grand",
            "sfz",
            "community",
            "hi-res"
          ],
          "artwork": "icon_piano_keys",
          "hardware": "General MIDI",
          "format": "sf2",
          "url": "https://archive.org/download/httpswww.ir.isas.jaxa.jpcyamauchaccuratesalamander/MoonlightSalamanderGrandPianoV6.2e_48khz24bit.zip",
          "sha256": "",
          "md5": "73eae4d175315d6edd7d3e511ae08050",
          "bytes": 1709764632,
          "target_tone": {
            "bank_index": 0,
            "preset_index": 0
          },
          "attribution": {
            "source": "AccurateSalamander V6.2e",
            "author": "Chisato Yamauchi (ISAS/JAXA)",
            "license": "CC-BY 3.0",
            "license_terms": "Creative Commons Attribution 3.0. Fanfare links rather than redistributes; the download is served by archive.org. SFZ+WAV tree compiled to a SoundFont bank at install time.",
            "source_url": "https://www.ir.isas.jaxa.jp/~cyamauch/AccurateSalamander/",
            "media_title": "MoonlightSalamanderGrandPianoV6.2e_48khz24bit.zip"
          }
        },
        {
          "id": "bank-noct-salamander",
          "name": "Noct Salamander Grand Piano V6.2e (SFZ+ samples, compiled on install)",
          "category": "piano_keys",
          "tags": [
            "piano",
            "grand",
            "sfz",
            "community",
            "hi-res"
          ],
          "artwork": "icon_piano_keys",
          "hardware": "General MIDI",
          "format": "sf2",
          "url": "https://archive.org/download/httpswww.ir.isas.jaxa.jpcyamauchaccuratesalamander/NoctSalamanderGrandPianoV6.2e_48khz24bit.zip",
          "sha256": "",
          "md5": "6c8c35e1a377742618fdf4516679af83",
          "bytes": 1722864991,
          "target_tone": {
            "bank_index": 0,
            "preset_index": 0
          },
          "attribution": {
            "source": "AccurateSalamander V6.2e",
            "author": "Chisato Yamauchi (ISAS/JAXA)",
            "license": "CC-BY 3.0",
            "license_terms": "Creative Commons Attribution 3.0. Fanfare links rather than redistributes; the download is served by archive.org. SFZ+WAV tree compiled to a SoundFont bank at install time.",
            "source_url": "https://www.ir.isas.jaxa.jp/~cyamauch/AccurateSalamander/",
            "media_title": "NoctSalamanderGrandPianoV6.2e_48khz24bit.zip"
          }
        },
    {
      "id": "bank-sgm-v201",
      "name": "SGM V2.01 (full GM bank)",
      "category": "piano_keys",
      "tags": ["gm", "general midi", "soundfont", "bank", "community"],
      "artwork": "icon_badge_sf2",
      "hardware": "General MIDI",
      "format": "sf2",
      "url": "https://archive.org/download/SGM-V2.01/SGM-V2.01.sf2",
      "sha256": "86f2dc4b6983257ce7f983e62afedd22ea35e6e53e3f391360d9f125ce1ea088",
      "bytes": 247406594,
      "target_tone": { "bank_index": 0, "preset_index": 0 },
      "attribution": {
        "source": "SGM V2.01",
        "author": "SonicLover and contributors",
        "license": "Freely distributable community soundfont",
        "license_terms": "Free community GM bank. Fanfare links rather than redistributes; the download is served by archive.org.",
        "source_url": "https://musical-artifacts.com/artifacts/855",
        "media_title": "SGM-V2.01.sf2"
      }
    },
    {
      "id": "bank-sgm-v201-nice-pianos",
      "name": "SGM v2.01 - Nice Pianos Guitars Bass (full GM bank)",
      "category": "piano_keys",
      "tags": ["gm", "general midi", "soundfont", "bank", "community"],
      "artwork": "icon_badge_sf2",
      "hardware": "General MIDI",
      "format": "sf2",
      "url": "https://archive.org/download/free-soundfonts-sf2-2019-04/SGM-v2.01-NicePianosGuitarsBass-V1.2.sf2",
      "sha256": "1b999795b8006c323e490596eb8c41acc0c50598748cb8bee9e71d75b54a6088",
      "bytes": 324800670,
      "target_tone": { "bank_index": 0, "preset_index": 0 },
      "attribution": {
        "source": "SGM v2.01",
)FANFAREJSON",
    R"FANFAREJSON(        "author": "SonicLover and contributors",
        "license": "Freely distributable community soundfont",
        "license_terms": "Free community GM bank. Fanfare links rather than redistributes; the download is served by archive.org.",
        "source_url": "https://musical-artifacts.com/artifacts/855",
        "media_title": "SGM-v2.01-NicePianosGuitarsBass-V1.2.sf2"
      }
    },
    {
      "id": "pkcubed-yamaha-grand",
      "name": "Yamaha Church Grand (PKCubed)",
      "category": "piano_keys",
      "tags": ["piano", "grand", "yamaha", "acoustic", "grand 73", "pkcubed", "flac", "recommended"],
      "artwork": "icon_piano_keys",
      "hardware": "RECOMMENDED",
      "format": "pkcubed",
      "url": "https://github.com/openrig-host/Fanfare-Core-Library/releases/download/v1.1-pkcubed/yamaha_grand_bank.bin",
      "bytes": 224830878,
      "sha256": "80df045936cc5c83bf33c262f368839019270e1366e2e8cce0fbbceefb41766e",
      "attribution": {
        "source": "PKCubed VST-Yamaha-Grand-Piano (via Fanfare Core Library)",
        "author": "PKCubed",
        "license": "CC BY 4.0 / MIT (Commercial OK)",
        "license_terms": "Recordings & samples Copyright (c) 2026 PKCubed, CC BY 4.0 (commercial use & modification allowed with credit to PKCubed). Engine code MIT. Used with permission.",
        "source_url": "https://github.com/PKCubed/VST-Yamaha-Grand-Piano",
        "media_title": "yamaha_grand_bank.bin"
      }
    },
    {
      "id": "pkcubed-family-upright",
      "name": "Family Upright & Felt Piano (PKCubed)",
      "category": "piano_keys",
      "tags": ["piano", "upright", "felt", "acoustic", "vintage", "grand 73", "pkcubed", "flac", "recommended"],
      "artwork": "icon_piano_keys",
      "hardware": "RECOMMENDED",
      "format": "pkcubed",
      "url": "https://github.com/openrig-host/Fanfare-Core-Library/releases/download/v1.1-pkcubed/upright_bank.bin",
      "bytes": 108609615,
      "sha256": "7e31147dbce41d1231f5661b60bad50e13d0814c035f2467383c89aee75764ee",
      "attribution": {
        "source": "PKCubed VST-Upright-Piano (via Fanfare Core Library)",
        "author": "PKCubed",
        "license": "CC BY 4.0 / MIT (Commercial OK)",
        "license_terms": "Recordings & samples Copyright (c) 2026 PKCubed, CC BY 4.0 (commercial use & modification allowed with credit to PKCubed). Engine code MIT. Used with permission.",
        "source_url": "https://github.com/PKCubed/VST-Upright-Piano",
        "media_title": "upright_bank.bin"
      }
    },
    {
      "id": "bank-fanfare-core-v1",
      "name": "Fanfare Core v1.0 (Flagship Stage Bank)",
      "category": "piano_keys",
      "tags": ["piano", "chateau", "salamander", "ep", "organ", "clavinet", "brass", "strings", "drums", "gm"],
      "artwork": "icon_piano_keys",
      "hardware": "RECOMMENDED",
      "format": "sf2",
      "url": "https://github.com/openrig-host/Fanfare-Core-Library/releases/download/v1.0/Fanfare-Core-v1.sf2",
      "bytes": 1289779902,
      "sha256": "8e34fc2db1eaf25f000e08db2b5f7456ca5c64ebcd4428272c7a19483bb2009b",
      "target_tone": { "bank_index": 0, "preset_index": 0 },
      "attribution": {
        "source": "Fanfare Core Library (GitHub)",
        "author": "Alexander Holm, Jeffrey Learman, Greg Sullivan, S. Christian Collins / MuseScore, Frank Wen, FreePats, John Nebauer & GD Craft",
        "license": "MIT / CC BY 3.0-4.0 / CC0 (Commercial OK)",
        "license_terms": "Commercial-safe flagship stage SoundFont assembled exclusively from MIT, CC BY 3.0/4.0, and CC0 Public Domain sources. Full per-preset credits in CREDITS.md.",
        "source_url": "https://github.com/openrig-host/Fanfare-Core-Library",
        "media_title": "Fanfare-Core-v1.sf2"
      }
    },
    {
      "id": "bank-fanfare-orchestra-guitars-v1",
      "name": "Fanfare Orchestra, Guitars & PKCubed Pianos v1.1",
      "category": "strings_orch",
      "tags": ["orchestra", "strings", "brass", "saxes", "winds", "timpani", "percussion", "pipe organ", "guitar", "strat", "bass", "nbo", "cc0", "piano", "pkcubed", "yamaha", "upright", "felt"],
      "artwork": "icon_strings",
      "hardware": "RECOMMENDED",
      "format": "sf2",
      "url": "https://github.com/openrig-host/Fanfare-Core-Library/releases/download/v1.1-bundle/Fanfare-Orchestra-Guitars-Pianos-v1.1.zip",
      "bytes": 1115074743,
      "sha256": "6a63bcdcbf906c44e6114773a04a7785969e8b4c923429a000e5d5c48a09002f",
      "target_tone": { "bank_index": 0, "preset_index": 0 },
      "attribution": {
        "source": "Fanfare Core Library (GitHub)",
        "author": "Jeff Glatt (No Budget Orchestra), S. Christian Collins (GeneralUser GS), Versilian Studios (VSCO 2 CE), FreePats contributors",
        "license": "CC BY / CC0 / GeneralUser v2.0 (Commercial OK)",
        "license_terms": "100% CC0 Public Domain orchestral & electric guitar/bass companion pack: 19 VSCO 2 CE orchestral presets (stage-leveled) plus FreePats Amped Clean, Jazz & Overdrive Strat guitars and Yamaha RBX / Lately basses.",
        "source_url": "https://github.com/openrig-host/Fanfare-Core-Library",
        "media_title": "Fanfare-Orchestra-Guitars-v1.sf2"
      }
    },
    {
      "id": "bank-2grands-plus-v40",
      "name": "2Grands Plus Instruments v4.0",
      "category": "piano_keys",
      "tags": ["piano", "grand", "ep", "organ", "strings", "guitar", "keys", "stage", "soundfonts4u"],
      "artwork": "icon_piano_keys",
      "hardware": "Stage Keys",
      "format": "sf2",
      "url": "https://huggingface.co/datasets/projectlosangeles/soundfonts4u/resolve/main/2Grands-Plus-Instruments-bs16i-v4.0.sf2",
      "bytes": 756820652,
      "target_tone": { "bank_index": 0, "preset_index": 0 },
      "attribution": {
        "source": "Soundfonts4U (John Nebauer)",
        "author": "John Nebauer / Soundfonts4U",
        "license": "CC BY-NC-SA 4.0 (Non-commercial, attribution)",
        "license_terms": "Curated dual-grand & stage instruments bank hosted on HuggingFace (projectlosangeles/soundfonts4u) under CC BY-NC-SA 4.0. Fanfare links directly rather than redistributing. Full credit to the original authors.",
        "source_url": "https://huggingface.co/datasets/projectlosangeles/soundfonts4u",
        "media_title": "2Grands-Plus-Instruments-bs16i-v4.0.sf2"
      }
    },
    {
      "id": "bank-nice-instruments-v13",
      "name": "Nice Instruments Extended v1.3",
      "category": "strings_orch",
      "tags": ["strings", "brass", "winds", "guitars", "bass", "synth", "band", "orchestra", "soundfonts4u"],
      "artwork": "icon_strings",
      "hardware": "Band & Orchestra",
      "format": "sf2",
      "url": "https://huggingface.co/datasets/projectlosangeles/soundfonts4u/resolve/main/Nice-Instruments-Extended-V1.3.sf2",
      "bytes": 400954432,
      "target_tone": { "bank_index": 0, "preset_index": 0 },
      "attribution": {
        "source": "Soundfonts4U (John Nebauer)",
        "author": "John Nebauer / Soundfonts4U",
        "license": "CC BY-NC-SA 4.0 (Non-commercial, attribution)",
        "license_terms": "Curated band & orchestral companion bank hosted on HuggingFace (projectlosangeles/soundfonts4u) under CC BY-NC-SA 4.0. Fanfare links directly rather than redistributing. Full credit to the original authors.",
        "source_url": "https://huggingface.co/datasets/projectlosangeles/soundfonts4u",
        "media_title": "Nice-Instruments-Extended-V1.3.sf2"
      }
    },
    {
      "id": "bank-essential-keys-v96",
      "name": "Essential Keys v9.6 (Stage Keys Collection)",
      "category": "piano_keys",
      "tags": ["piano", "rhodes", "ep", "organ", "keys", "stage", "soundfonts4u"],
      "artwork": "icon_piano_keys",
      "hardware": "Stage Keys",
      "format": "sf2",
      "url": "https://huggingface.co/datasets/projectlosangeles/soundfonts4u/resolve/main/Essential%20Keys-sforzando-v9.6.sf2",
      "bytes": 1015924932,
      "target_tone": { "bank_index": 0, "preset_index": 0 },
      "attribution": {
        "source": "Soundfonts4U (John Nebauer)",
        "author": "John Nebauer / Soundfonts4U",
        "license": "CC BY-NC-SA 4.0 (Non-commercial, attribution)",
        "license_terms": "Curated stage-keys collection hosted on HuggingFace (projectlosangeles/soundfonts4u) under CC BY-NC-SA 4.0. Fanfare links directly rather than redistributing. Full credit to the original authors.",
        "source_url": "https://huggingface.co/datasets/projectlosangeles/soundfonts4u",
        "media_title": "Essential Keys-sforzando-v9.6.sf2"
      }
    },
    {
      "id": "bank-fazioli-f308-v26",
      "name": "Dore Mark's Fazioli F308 (Concert Grand)",
      "category": "piano_keys",
      "tags": ["piano", "grand", "fazioli", "concert", "acoustic", "soundfonts4u"],
      "artwork": "icon_piano_keys",
      "hardware": "Fazioli F308",
      "format": "sf2",
      "url": "https://huggingface.co/datasets/projectlosangeles/soundfonts4u/resolve/main/Dore%20Mark%27s%20Fazioli%20F308-v2.6.sf2",
      "bytes": 313732108,
      "target_tone": { "bank_index": 0, "preset_index": 0 },
      "attribution": {
        "source": "Soundfonts4U (Dore Mark / John Nebauer)",
        "author": "Dore Mark, John Nebauer",
        "license": "CC BY-NC-SA 4.0 (Non-commercial, attribution)",
        "license_terms": "Italian concert grand piano hosted on HuggingFace (projectlosangeles/soundfonts4u) under CC BY-NC-SA 4.0. Fanfare links directly rather than redistributing. Full credit to the original authors.",
        "source_url": "https://huggingface.co/datasets/projectlosangeles/soundfonts4u",
        "media_title": "Dore Mark's Fazioli F308-v2.6.sf2"
      }
    },
    {
      "id": "bank-sgm-sal-guit-bass-v13",
      "name": "SGM v2.01 + Salamander, Guitars & Bass",
      "category": "bass",
      "tags": ["gm", "bass", "drums", "choir", "guitar", "piano", "salamander", "sgm", "soundfonts4u"],
      "artwork": "icon_bass",
      "hardware": "Full GM + Rhythm",
      "format": "sf2",
      "url": "https://huggingface.co/datasets/projectlosangeles/soundfonts4u/resolve/main/SGM-v2.01-Sal-Guit-Bass-V1.3.sf2",
      "bytes": 542932480,
      "target_tone": { "bank_index": 0, "preset_index": 0 },
      "attribution": {
        "source": "Soundfonts4U (Shan / Alexander Holm / John Nebauer)",
        "author": "Shan (SGM-V2.01), Alexander Holm (Salamander), John Nebauer (Soundfonts4U)",
        "license": "CC BY-NC-SA 4.0 (Non-commercial, attribution)",
        "license_terms": "Full GM bank upgraded with Salamander Grand, guitars, basses, drums, and choir on HuggingFace (projectlosangeles/soundfonts4u) under CC BY-NC-SA 4.0. Fanfare links directly rather than redistributing. Full credit to the original authors.",
        "source_url": "https://huggingface.co/datasets/projectlosangeles/soundfonts4u",
        "media_title": "SGM-v2.01-Sal-Guit-Bass-V1.3.sf2"
      }
    },
    {
      "id": "bank-guitars-universal-v15",
      "name": "Guitars Universal v1.5",
      "category": "strings_orchestral",
      "tags": ["guitar", "acoustic", "nylon", "electric", "jazz", "steel", "clean", "overdrive", "soundfonts4u"],
      "artwork": "icon_guitar",
      "hardware": "Guitar Collection",
      "format": "sf2",
      "url": "https://huggingface.co/datasets/projectlosangeles/soundfonts4u/resolve/main/Guitars-Universal-V1.5.sf2",
      "bytes": 157469318,
      "target_tone": { "bank_index": 0, "preset_index": 0 },
      "attribution": {
        "source": "Soundfonts4U (John Nebauer)",
        "author": "John Nebauer / Soundfonts4U",
        "license": "CC BY-NC-SA 4.0 (Non-commercial, attribution)",
        "license_terms": "Dedicated acoustic, nylon, jazz, and electric guitar collection hosted on HuggingFace (projectlosangeles/soundfonts4u) under CC BY-NC-SA 4.0. Fanfare links directly rather than redistributing. Full credit to the original authors.",
        "source_url": "https://huggingface.co/datasets/projectlosangeles/soundfonts4u",
        "media_title": "Guitars-Universal-V1.5.sf2"
      }
    },
    {
      "id": "bank-dsoundfont-v4",
      "name": "DSoundFont V4 (full GM/GS bank)",
      "category": "piano_keys",
      "tags": ["gm", "gs", "soundfont", "bank", "community"],
      "artwork": "icon_badge_sf2",
      "hardware": "General MIDI",
      "format": "sf2",
      "url": "https://archive.org/download/free-soundfonts-sf2-2019-04/DSoundFontV4.sf2",
      "md5": "5f4cc124f0beb26236ca9c66fac77f5f",
      "bytes": 580195370,
      "target_tone": { "bank_index": 0, "preset_index": 0 },
      "attribution": {
        "source": "DSoundFont V4",
        "author": "Community archive",
        "license": "Freely distributable community soundfont",
        "license_terms": "Free community GM/GS bank. Fanfare links rather than redistributes; the download is served by archive.org.",
        "source_url": "https://archive.org/details/free-soundfonts-sf2-2019-04",
        "media_title": "DSoundFontV4.sf2"
      }
    },
    {
      "id": "bank-yamaha-tyros-4",
      "name": "Yamaha Tyros 4 (arranger workstation bank)",
      "category": "piano_keys",
      "tags": ["yamaha", "tyros", "arranger", "keys", "brass", "guitar", "soundfont"],
      "artwork": "icon_badge_sf2",
      "hardware": "Tyros 4",
      "format": "sf2",
      "url": "https://archive.org/download/free-soundfonts-sf2-2019-04/yamaha%20tyros%204_just_t4_fixed.sf2",
      "md5": "fde54f17c07a38e151a8bd8883fe983f",
      "bytes": 526011878,
      "target_tone": { "bank_index": 0, "preset_index": 0 },
      "attribution": {
        "source": "Yamaha Tyros 4 SF2",
        "author": "Community archive",
        "license": "Freely distributable community soundfont",
        "license_terms": "Free community bank. Fanfare links rather than redistributes; the download is served by archive.org.",
        "source_url": "https://archive.org/details/free-soundfonts-sf2-2019-04",
        "media_title": "yamaha tyros 4_just_t4_fixed.sf2"
      }
    },
    {
      "id": "bank-timbres-of-heaven-34",
      "name": "Timbres Of Heaven V3.4 (GM/GS/XG/SFX bank)",
      "category": "piano_keys",
      "tags": ["gm", "gs", "xg", "timbres of heaven", "soundfont", "bank"],
)FANFAREJSON",
    R"FANFAREJSON(      "artwork": "icon_badge_sf2",
      "hardware": "General MIDI",
      "format": "sf2",
      "url": "https://archive.org/download/free-soundfonts-sf2-2019-04/Timbres%20Of%20Heaven%20GM_GS_XG_SFX%20V%203.4%20Final.sf2",
      "md5": "e42aa8b1d8abf85be07a59976acc85a6",
      "bytes": 395249188,
      "target_tone": { "bank_index": 0, "preset_index": 0 },
      "attribution": {
        "source": "Timbres Of Heaven V3.4",
        "author": "Don Allen",
        "license": "Freely distributable community soundfont",
        "license_terms": "Free community GM/GS/XG bank. Fanfare links rather than redistributes; the download is served by archive.org.",
        "source_url": "https://archive.org/details/free-soundfonts-sf2-2019-04",
        "media_title": "Timbres Of Heaven GM_GS_XG_SFX V 3.4 Final.sf2"
      }
    },
    {
      "id": "bank-fatboy-0786",
      "name": "FatBoy v0.786 (full GM bank)",
      "category": "piano_keys",
      "tags": ["gm", "fatboy", "general midi", "soundfont", "bank"],
      "artwork": "icon_badge_sf2",
      "hardware": "General MIDI",
      "format": "sf2",
      "url": "https://archive.org/download/free-soundfonts-sf2-2019-04/FatBoy-v0.786.sf2",
      "md5": "e506d8794c39360ee8571b45173328ff",
      "bytes": 330513518,
      "target_tone": { "bank_index": 0, "preset_index": 0 },
      "attribution": {
        "source": "FatBoy v0.786",
        "author": "ngc92",
        "license": "CC BY-SA 4.0",
        "license_terms": "Creative Commons Attribution-ShareAlike. Fanfare links rather than redistributes; the download is served by archive.org.",
        "source_url": "https://archive.org/details/free-soundfonts-sf2-2019-04",
        "media_title": "FatBoy-v0.786.sf2"
      }
    }
  ]
}
)FANFAREJSON",
};

//==============================================================================
// The S-Group Roland S-50/S-550 user-group index (tools/sgroup/sgroup_disks.json),
// embedded so Fanfare "already knows the library" - every disk is listed with its
// real mirror URL and pinned SHA-256 (see parseSgroupDiskManifest). Regenerate
// the .inc with `python tools/generate_soundlibrary_catalog.py` after a re-scrape.
#include "SoundLibrary/SoundLibraryCatalogSgroup.inc"

std::string joinManifest(std::initializer_list<const char*> chunks) {
    std::string json;
    for (const char* chunk : chunks)
        json += chunk;
    return json;
}

juce::String joinTags(const juce::StringArray& tags) { return tags.joinIntoString(" "); }

juce::String makeHaystack(const SoundInstrument& inst) {
    juce::String s;
    s << inst.name << ' ' << soundCategoryLabel(inst.category) << ' ' << inst.hardware << ' '
      << joinTags(inst.tags) << ' ' << inst.attribution.author << ' ' << inst.attribution.source
      << ' ' << inst.attribution.mediaTitle << ' ' << inst.subToneName;
    return s.toLowerCase();
}

constexpr int kS50MinPatchNumber = 1;
constexpr int kS50MaxPatchNumber = 8;
constexpr int kS550MinBankDigit = 1;
constexpr int kS550MaxBankDigit = 4;
constexpr int kS550PatchesPerBank = 8;

bool isAsciiLetter(juce::juce_wchar ch) {
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z');
}

bool containsWordToken(const juce::String& lowerText, const juce::String& token) {
    int pos = lowerText.indexOf(0, token);
    while (pos >= 0) {
        const bool leftBoundary = (pos == 0) || !isAsciiLetter(lowerText[pos - 1]);
        const int endPos = pos + token.length();
        const bool rightBoundary = (endPos >= lowerText.length()) || !isAsciiLetter(lowerText[endPos]);
        if (leftBoundary && rightBoundary)
            return true;
        pos = lowerText.indexOf(pos + 1, token);
    }
    return false;
}

int parseSgroupPatchSlot(const juce::String& slot) {
    const auto trimmed = slot.trim().toUpperCase();
    if (trimmed.startsWithChar('P')) {
        const int patchNumber = trimmed.substring(1).getIntValue();
        if (patchNumber >= kS50MinPatchNumber && patchNumber <= kS50MaxPatchNumber)
            return patchNumber - 1;
        return 0;
    }
    if (trimmed.startsWithChar('I') && trimmed.length() >= 3) {
        const int bankDigit = static_cast<int>(trimmed[1]) - '0';
        const int patchDigit = static_cast<int>(trimmed[2]) - '0';
        if (bankDigit >= kS550MinBankDigit && bankDigit <= kS550MaxBankDigit &&
            patchDigit >= kS50MinPatchNumber && patchDigit <= kS550PatchesPerBank)
            return (bankDigit - 1) * kS550PatchesPerBank + (patchDigit - 1);
        return 0;
    }
    return 0;
}

SoundCategory sgroupCategoryFor(const juce::String& name) {
    const auto n = name.toLowerCase();
    if (n.contains("drum") || n.contains("snare") || n.contains("kick") ||
        n.contains("cym") || n.contains("perc") || n.contains("timpani") ||
        n.contains("marimba") || n.contains("bell") || n.contains("clap") ||
        n.contains("hihat") || n.contains("hi-hat") || containsWordToken(n, "hat") ||
        n.contains("tomtom") || n.contains("tom-tom") || containsWordToken(n, "tom"))
        return SoundCategory::DrumsPercussion;
    if (n.contains("bass"))
        return SoundCategory::Bass;
    if (n.contains("sax") || n.contains("trumpet") || n.contains("flute") ||
        n.contains("brass") || n.contains("horn") || n.contains("oboe") ||
        n.contains("clarinet"))
        return SoundCategory::BrassWinds;
    if (n.contains("piano") || n.contains("e.piano") || n.contains("e.p") ||
        n.contains("keys") || n.contains("organ") || n.contains("clav") ||
        n.contains("rhodes") || n.contains("wurli") || n.contains("harpsi") ||
        containsWordToken(n, "ep"))
        return SoundCategory::PianoKeys;
    if (n.contains("string") || n.contains("violin") || n.contains("viola") ||
        n.contains("cello") || n.contains("orchestra") || n.contains("guitar") ||
        n.contains("harp"))
        return SoundCategory::StringsOrchestral;
    if (n.contains("choir") || n.contains("voice") || n.contains("vox"))
        return SoundCategory::ChoirVox;
    if (n.contains("sfx") || n.contains("fx") || n.contains("noise") ||
        n.contains("effect") || n.contains("orchhit") || containsWordToken(n, "hit"))
        return SoundCategory::FX;
    return SoundCategory::SynthPads;
}

// Merges `extra` into `items`, keeping the embedded catalog authoritative on
// id collisions.
void appendInstrumentsDedup(std::vector<SoundInstrument>& items,
                            std::vector<SoundInstrument>& extra) {
    for (auto& inst : extra) {
        bool duplicate = false;
        for (const auto& existing : items)
            if (existing.id == inst.id) {
                duplicate = true;
                break;
            }
        if (!duplicate)
            items.push_back(std::move(inst));
    }
}

// Optional external manifest in the embedded (catalog) schema. Missing file is
// fine - the seam is only exercised when an operator drops a file in.
void appendExternalManifestFile(std::vector<SoundInstrument>& items, const juce::File& file) {
    if (!file.existsAsFile())
        return;
    juce::String version, generatedAt, error;
    std::vector<SoundInstrument> extra;
    if (!SoundLibraryCatalog::parseManifest(file.loadFileAsString(), extra,
                                            version, generatedAt, error)) {
        DBG("SoundLibraryCatalog: external manifest " << file.getFileName()
            << " rejected: " << error);
        return;
    }
    appendInstrumentsDedup(items, extra);
}

void appendExternalSgroupFile(std::vector<SoundInstrument>& items, const juce::File& file) {
    if (!file.existsAsFile())
        return;
    juce::String error;
    std::vector<SoundInstrument> extra;
    if (!SoundLibraryCatalog::parseSgroupDiskManifest(file.loadFileAsString(), extra, error)) {
        DBG("SoundLibraryCatalog: external sgroup manifest " << file.getFileName()
            << " rejected: " << error);
        return;
    }
    appendInstrumentsDedup(items, extra);
}

} // namespace

//==============================================================================
juce::String soundCategoryLabel(SoundCategory c) {
    switch (c) {
        case SoundCategory::PianoKeys: return "Piano & Keys";
        case SoundCategory::Bass: return "Bass";
        case SoundCategory::StringsOrchestral: return "Strings & Orchestral";
        case SoundCategory::BrassWinds: return "Brass & Winds";
        case SoundCategory::SynthPads: return "Synth & Pads";
        case SoundCategory::DrumsPercussion: return "Drums & Percussion";
        case SoundCategory::ChoirVox: return "Choir & Vox";
        case SoundCategory::FX: return "FX";
        case SoundCategory::MultiInstrument: return "Multi-Instrument / Full Banks";
        case SoundCategory::Count:
        default: return {};
    }
}

juce::String soundCategoryShort(SoundCategory c) {
    switch (c) {
        case SoundCategory::PianoKeys: return "KEYS";
        case SoundCategory::Bass: return "BASS";
        case SoundCategory::StringsOrchestral: return "STRINGS";
        case SoundCategory::BrassWinds: return "BRASS";
        case SoundCategory::SynthPads: return "SYNTH";
        case SoundCategory::DrumsPercussion: return "DRUMS";
        case SoundCategory::ChoirVox: return "VOX";
        case SoundCategory::FX: return "FX";
        case SoundCategory::MultiInstrument: return "MULTI";
        case SoundCategory::Count:
        default: return {};
    }
}

juce::String soundCategoryToken(SoundCategory c) {
    switch (c) {
        case SoundCategory::PianoKeys: return "piano_keys";
        case SoundCategory::Bass: return "bass";
        case SoundCategory::StringsOrchestral: return "strings_orchestral";
        case SoundCategory::BrassWinds: return "brass_winds";
        case SoundCategory::SynthPads: return "synth_pads";
        case SoundCategory::DrumsPercussion: return "drums_percussion";
        case SoundCategory::ChoirVox: return "choir_vox";
        case SoundCategory::FX: return "fx";
        case SoundCategory::MultiInstrument: return "multi_instrument";
        case SoundCategory::Count:
        default: return {};
    }
}

SoundCategory soundCategoryFromToken(const juce::String& token) {
    for (int i = 0; i < (int)SoundCategory::Count; ++i)
        if (token.equalsIgnoreCase(soundCategoryToken((SoundCategory)i)))
            return (SoundCategory)i;
    return SoundCategory::PianoKeys;
}

//==============================================================================
SoundLibraryCatalog& SoundLibraryCatalog::getInstance() {
    static SoundLibraryCatalog instance;
    static std::once_flag initOnce;
    std::call_once(initOnce, [] { instance.load(); });
    return instance;
}

const char* SoundLibraryCatalog::embeddedManifestJson() {
    static const auto json = joinManifest(kCatalogJsonChunks);
    return json.c_str();
}

bool SoundLibraryCatalog::load() {
    items.clear();
    juce::String error;
    if (!parseManifest(juce::String::fromUTF8(embeddedManifestJson()), items, catalogVersion,
                       catalogGeneratedAt, error)) {
        DBG("SoundLibraryCatalog: bundled manifest failed to parse: " << error);
        items.clear();
        loaded = true;
        return false;
    }

    // The embedded S-Group index: every Roland S-50/S-550 disk with its real
    // mirror URL and pinned SHA-256, one instrument per patch. Errors here are
    // logged, never fatal (the bundled sf2 catalog above still stands alone).
    {
        juce::String sgroupError;
        std::vector<SoundInstrument> sgroup;
        static const auto json = juce::String::fromUTF8(joinManifest(kSgroupJsonChunks).c_str());
        if (parseSgroupDiskManifest(json, sgroup, sgroupError)) {
            appendInstrumentsDedup(items, sgroup);
        } else {
            DBG("SoundLibraryCatalog: embedded sgroup manifest rejected: " << sgroupError);
        }
    }

    // External-JSON seam: drop extra manifests into <app>/sound_library/ and
    // they are merged at load time. `catalog.json` uses the same schema as the
    // bundled manifest; `sgroup_disks.json` uses the tools/sgroup scrape
    // format. The embedded catalog stays authoritative on id collisions, and
    // a malformed external file is skipped with a log line, never fatal.
    const auto externalDir = FanfareConstants::getSoundLibraryCacheDirectory();
    appendExternalManifestFile(items, externalDir.getChildFile("catalog.json"));
    appendExternalSgroupFile(items, externalDir.getChildFile("sgroup_disks.json"));

    loaded = true;
    return true;
}

const SoundInstrument* SoundLibraryCatalog::findById(const juce::String& id) const {
    for (const auto& i : items)
        if (i.id == id)
            return &i;
    return nullptr;
}

std::vector<SoundBankSummary> SoundLibraryCatalog::sf2Banks() const {
    std::vector<SoundBankSummary> banks;
    for (const auto& i : items) {
        if (!i.isSoundFont() || !i.hasRemoteSource())
            continue;
        bool duplicate = false;
        for (const auto& bank : banks) {
            if (bank.url == i.url && bank.archiveMember == i.archiveMember) {
                duplicate = true;
                break;
            }
        }
        if (duplicate)
            continue;
        SoundBankSummary bank;
        bank.url = i.url;
        bank.archiveMember = i.archiveMember;
        bank.sha256 = i.sha256;
        bank.bytes = i.expectedBytes;
        if (i.archiveMember.isNotEmpty() && i.name.isNotEmpty()) {
            bank.name = i.name;
        } else {
            bank.name = i.attribution.source.isNotEmpty()
                            ? i.attribution.source
                            : (i.attribution.mediaTitle.isNotEmpty()
                                   ? i.attribution.mediaTitle
                                   : juce::File(i.url).getFileNameWithoutExtension());
        }
        bank.representativeId = i.id;
        banks.push_back(std::move(bank));
    }
    return banks;
}

bool SoundLibraryCatalog::parseManifest(const juce::String& json,
                                        std::vector<SoundInstrument>& out,
                                        juce::String& versionOut,
                                        juce::String& generatedAtOut,
                                        juce::String& errorOut) {
    out.clear();
    auto parsed = juce::JSON::parse(json);
    if (!parsed.isObject()) {
        errorOut = "manifest root is not a JSON object";
        return false;
    }

    versionOut = parsed.getProperty("version", juce::String()).toString();
    generatedAtOut = parsed.getProperty("generated_at", juce::String()).toString();

    auto* list = parsed.getProperty("instruments", {}).getArray();
    if (list == nullptr) {
        errorOut = "manifest has no instruments array";
        return false;
    }

    juce::StringArray seenIds;
    for (const auto& v : *list) {
        if (!v.isObject())
            continue;

        SoundInstrument inst;
        inst.id = v.getProperty("id", juce::String()).toString();
        if (inst.id.isEmpty()) {
            errorOut = "instrument entry without id";
            return false;
        }
        if (seenIds.contains(inst.id)) {
            errorOut = "duplicate instrument id: " + inst.id;
            return false;
        }
        seenIds.add(inst.id);

        inst.name = v.getProperty("name", inst.id).toString();
        inst.category = soundCategoryFromToken(v.getProperty("category", juce::String()).toString());
        inst.format = v.getProperty("format", "sf2").toString();
        inst.url = v.getProperty("url", juce::String()).toString();
        inst.sha256 = v.getProperty("sha256", juce::String()).toString();
        inst.md5 = v.getProperty("md5", juce::String()).toString();
        inst.artworkId = v.getProperty("artwork", juce::String()).toString();
        inst.hardware = v.getProperty("hardware", juce::String()).toString();
        inst.expectedBytes = (juce::int64)v.getProperty("bytes", 0);

        if (auto* tagArray = v.getProperty("tags", {}).getArray())
            for (const auto& t : *tagArray)
                inst.tags.add(t.toString());

        if (auto* tone = v.getProperty("target_tone", {}).getDynamicObject()) {
            inst.bankIndex = (int)tone->getProperty("bank_index");
            inst.presetIndex = (int)tone->getProperty("preset_index");
            inst.toneIndex = (int)tone->getProperty("tone_index");
            inst.subToneName = tone->getProperty("sub_tone_name").toString();
        }
        inst.archiveMember = v.getProperty("archive_member", juce::String()).toString();

        if (auto* att = v.getProperty("attribution", {}).getDynamicObject()) {
            inst.attribution.source = att->getProperty("source").toString();
            inst.attribution.author = att->getProperty("author").toString();
            inst.attribution.license = att->getProperty("license").toString();
            inst.attribution.licenseTerms = att->getProperty("license_terms").toString();
            inst.attribution.sourceUrl = att->getProperty("source_url").toString();
            inst.attribution.mediaTitle = att->getProperty("media_title").toString();
        }

        if (inst.artworkId.isEmpty())
            inst.artworkId = "icon_piano_keys";

        inst.searchHaystack = makeHaystack(inst);
        out.push_back(std::move(inst));
    }

    if (out.empty()) {
        errorOut = "manifest contains no usable instruments";
        return false;
    }
    return true;
}

bool SoundLibraryCatalog::parseSgroupDiskManifest(const juce::String& json,
                                                  std::vector<SoundInstrument>& out,
                                                  juce::String& errorOut) {
    auto parsed = juce::JSON::parse(json);
    if (!parsed.isObject()) {
        errorOut = "sgroup manifest root is not a JSON object";
        return false;
    }

    const auto source = parsed.getProperty("source", juce::String()).toString();
    const auto sourceUrl = parsed.getProperty("source_url", juce::String()).toString();
    const auto license = parsed.getProperty("license", juce::String()).toString();
    auto* sets = parsed.getProperty("sets", {}).getArray();
    if (sets == nullptr) {
        errorOut = "sgroup manifest has no sets array";
        return false;
    }

    juce::StringArray seenIds;
    for (const auto& setV : *sets) {
        if (!setV.isObject())
            continue;
        const auto setId = setV.getProperty("id", juce::String()).toString();
        const auto series = setV.getProperty("series", juce::String()).toString();
        const auto setTitle = setV.getProperty("title", juce::String()).toString();
        auto* disks = setV.getProperty("disks", {}).getArray();
        if (disks == nullptr)
            continue;

        for (const auto& diskV : *disks) {
            if (!diskV.isObject())
                continue;
            const auto diskUrl = diskV.getProperty("url", juce::String()).toString();
            if (diskUrl.isEmpty())
                continue; // no public mirror curated for this disk yet
            const auto diskIndex = (int)diskV.getProperty("index", 0);
            const auto diskTitle = diskV.getProperty("title", juce::String()).toString();
            const auto diskSha = diskV.getProperty("sha256", juce::String()).toString();
            const auto diskBytes = (juce::int64)diskV.getProperty("bytes", 0);
            auto* patches = diskV.getProperty("patches", {}).getArray();
            if (patches == nullptr)
                continue;

            for (const auto& patchV : *patches) {
                if (!patchV.isObject())
                    continue;
                SoundInstrument inst;
                const auto slot = patchV.getProperty("slot", juce::String()).toString();
                inst.id = "sgroup-" + setId + "-d" + juce::String(diskIndex) + "-" + slot;
                if (inst.id.isEmpty() || seenIds.contains(inst.id))
                    continue;
                seenIds.add(inst.id);

                inst.name = patchV.getProperty("name", juce::String()).toString();
                if (inst.name.isEmpty())
                    inst.name = diskTitle;
                inst.format = "roland_s50";
                inst.url = diskUrl;
                inst.sha256 = diskSha;
                inst.expectedBytes = diskBytes;
                inst.artworkId = "icon_badge_roland";
                inst.hardware = series.isNotEmpty() ? ("Roland " + series) : "Roland S-Series";
                inst.category = sgroupCategoryFor(inst.name);
                inst.toneIndex = parseSgroupPatchSlot(slot);
                inst.subToneName = inst.name;
                inst.tags.add("roland");
                inst.tags.add("12bit");
                if (series.isNotEmpty())
                    inst.tags.add(series.toLowerCase());
                inst.tags.add("user-group");

                inst.attribution.source = source.isNotEmpty() ? source : setTitle;
                inst.attribution.author = "Roland Corporation / S-Group";
                inst.attribution.license = license;
                inst.attribution.sourceUrl = sourceUrl;
                inst.attribution.mediaTitle = diskTitle;

                inst.searchHaystack = makeHaystack(inst);
                out.push_back(std::move(inst));
            }
        }
    }

    if (out.empty()) {
        errorOut = "sgroup manifest contains no usable disks";
        return false;
    }
    return true;
}

int SoundLibraryCatalog::fuzzyScore(const juce::String& haystack, const juce::String& query) {
    if (query.trim().isEmpty())
        return 1;

    const auto hay = haystack.toLowerCase();
    int total = 0;

    juce::StringArray terms;
    terms.addTokens(query.toLowerCase().trim(), " ", "");
    for (const auto& term : terms) {
        if (term.isEmpty())
            continue;
        const int pos = hay.indexOf(term);
        if (pos < 0)
            return 0; // every term must appear somewhere (AND semantics)

        // Prefix of a word scores higher than a mid-word hit, and a hit at the
        // very start of the haystack (the instrument name) scores highest.
        int score = 10;
        if (pos == 0)
            score = 60;
        else if (hay[pos - 1] == ' ')
            score = 40;
        score -= juce::jmin(20, pos / 8);
        total += juce::jmax(1, score);
    }
    return total;
}

std::vector<const SoundInstrument*>
SoundLibraryCatalog::query(const std::vector<SoundCategory>& categories,
                           const juce::String& searchText,
                           const std::function<bool(const SoundInstrument&)>& downloaded,
                           SoundCacheFilter filter) const {
    std::vector<std::pair<int, const SoundInstrument*>> scored;

    for (const auto& inst : items) {
        if (!categories.empty() &&
            std::find(categories.begin(), categories.end(), inst.category) == categories.end())
            continue;

        if (downloaded != nullptr) {
            const bool have = downloaded(inst);
            if (filter == SoundCacheFilter::DownloadedOnly && !have)
                continue;
            if (filter == SoundCacheFilter::CloudOnly && have)
                continue;
        }

        const int score = fuzzyScore(inst.searchHaystack, searchText);
        if (score <= 0)
            continue;
        scored.emplace_back(score, &inst);
    }

    std::stable_sort(scored.begin(), scored.end(),
                     [](const auto& a, const auto& b) { return a.first > b.first; });

    std::vector<const SoundInstrument*> result;
    result.reserve(scored.size());
    for (const auto& s : scored)
        result.push_back(s.second);
    return result;
}

} // namespace Fanfare
