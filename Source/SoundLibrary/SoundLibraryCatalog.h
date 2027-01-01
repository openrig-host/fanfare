#pragma once

#include <JuceHeader.h>
#include <vector>

// SoundLibraryCatalog.h - the immutable, bundled instrument manifest.
//
// The catalog is a JSON manifest (`fanfare_catalog.json`) compiled into the
// binary as a raw string. Every instrument is described in purely musical
// terms: category, tags, artwork id, and - hidden from the UI - the container
// format plus the upstream archive URL. Container extensions (`.sf2`, `.out`,
// `.img`) never reach a user-facing surface.
//
// Two source families are supported by the Phase 1 pipeline:
//   sf2         - a SoundFont 2 bank; `target_tone` selects one preset.
//   roland_s50  - a Roland S-50/S-550/S-330/W-30 disk image; `target_tone`
//                 selects one tone out of the disk.

namespace Fanfare {

enum class SoundCategory {
    PianoKeys = 0,
    Bass,
    StringsOrchestral,
    BrassWinds,
    SynthPads,
    DrumsPercussion,
    ChoirVox,
    FX,
    MultiInstrument,
    Count
};

juce::String soundCategoryLabel(SoundCategory c);   // "Piano & Keys"
juce::String soundCategoryShort(SoundCategory c);   // "PIANO"
juce::String soundCategoryToken(SoundCategory c);   // "piano_keys"
SoundCategory soundCategoryFromToken(const juce::String& token);

struct SoundAttribution {
    juce::String source;       // "MuseScore General 0.2"
    juce::String author;       // "Frank Wen, Michael Cowgill, S. Christian Collins"
    juce::String license;      // "MIT"
    juce::String licenseTerms; // free-form compliance note
    juce::String sourceUrl;    // upstream archive / project page
    juce::String mediaTitle;   // original media, e.g. "MuseScore_General.sf2"

    bool isEmpty() const {
        return source.isEmpty() && author.isEmpty() && license.isEmpty();
    }
};

struct SoundInstrument {
    juce::String id;
    juce::String name;
    juce::String format;      // "sf2" | "roland_s50"
    juce::String url;         // empty when no public mirror is curated yet
    juce::String sha256;      // empty when the upstream file is not pinned
    juce::String md5;         // archive.org pins MD5; used when sha256 is empty
    juce::String artworkId;
    juce::String hardware;    // origin hardware chip ("S-50", "SC-55 ROM")
    SoundCategory category = SoundCategory::PianoKeys;
    juce::StringArray tags;

    int bankIndex = 0;
    int presetIndex = 0;
    int toneIndex = 0;
    juce::String subToneName;
    juce::String archiveMember; // when the payload is a zip/ISO: which member
    juce::int64 expectedBytes = 0;

    SoundAttribution attribution;
    juce::String description;

    bool isSoundFont() const { return format.equalsIgnoreCase("sf2"); }
    bool isRolandDisk() const { return format.equalsIgnoreCase("roland_s50"); }
    bool isPkCubedBank() const { return format.equalsIgnoreCase("pkcubed"); }
    bool hasRemoteSource() const {
        return url.startsWithIgnoreCase("http://") || url.startsWithIgnoreCase("https://") ||
               url.startsWithIgnoreCase("file:");
    }
    bool isUnavailable() const { return !hasRemoteSource(); }

    // Built once at load: lowercased name + tags + author + source + hardware.
    juce::String searchHaystack;
};

inline juce::String packDescriptionFor(const SoundInstrument& inst) {
    if (inst.description.isNotEmpty())
        return inst.description;

    const auto key = (inst.id + " " + inst.name + " " + inst.attribution.source + " " +
                      inst.attribution.mediaTitle)
                         .toLowerCase();

    if (key.contains("pkcubed-yamaha") || key.contains("yamaha church grand"))
        return "PKCubed's 214 MB church Yamaha Grand Piano for Grand 73 (FLAC-streaming BNK5, CC BY 4.0): "
               "44 sampled keys (avg 5 velocity layers / 8 takes), 3-band measured damper curves, real IR sympathetic string "
               "resonance, half-pedaling, sostenuto, mechanical noises, and Fanfare's 88-key regulated voicing. Commercial OK with credit to PKCubed.";
    if (key.contains("pkcubed-family-upright") || key.contains("family upright"))
        return "PKCubed's 104 MB intimate Family Upright Piano for Grand 73 (FLAC-streaming BNK4, CC BY 4.0): "
               "warm vintage upright character with recorded normal and felt/quiet-pedal sets, auto-tuned equal temperament "
               "with authentic mechanical noises. Commercial OK with credit to PKCubed.";
    if (key.contains("fanfare-core"))
        return "Recommended first download: Fanfare's 1.2 GB commercial-safe flagship bank (271 presets) - "
               "Chateau Grand + 6-layer Salamander C5, 5-layer 1977 Rhodes MkI, Wurlitzer EP200, Yamaha CP80, "
               "Hohner Pianet T & Accordion, DX7 FM Pianos, full MuseScore General GM/drums, and FreePats basses. Commercial OK.";
    if (key.contains("fanfare-orchestra"))
        return "1.05 GB 100% CC0 Public Domain orchestral & guitar companion pack (31 presets): "
               "19 stage-leveled VSCO 2 CE orchestral sections/soloists, 6 orchestral ensembles (Slow Strings, Full Strings, "
               "Full Brass, Full Woodwinds, Full Orchestra, Bass & Timpani), plus FreePats Amped Clean, Jazz & Overdrive Strat guitars and basses.";
    if (key.contains("2grands"))
        return "Optional community Soundfonts4U stage bank (722 MB, 84 presets, CC BY-NC-SA) - "
               "concert grands, Rhodes & Wurlitzer EPs, organs, strings, guitars, and pads for personal / non-commercial use.";
    if (key.contains("nice-instruments") || key.contains("nice instruments"))
        return "Optional community Soundfonts4U band & orchestral bank (382 MB, 94 presets, CC BY-NC-SA) - "
               "strings, solo winds, horn sections, guitars, basses, and synth beds for personal / non-commercial use. "
               "Direct CDN download from HuggingFace.";
    if (key.contains("essential-keys") || key.contains("essential keys"))
        return "John Nebauer's 969 MB Soundfonts4U stage keys collection - "
               "concert grands, Rhodes & Wurlitzer EPs, drawbar organs, clavs, and lush pads voiced for live playing. "
               "Fast direct CDN download from HuggingFace - just click Download.";
    if (key.contains("fazioli"))
        return "Dore Mark's Fazioli F308 (299 MB) captures an Italian 10-foot concert grand with shimmering top-end "
               "clarity and rich, singing sustain. Ideal for solo piano, ballads, or layering with warm pads in Parts B-D. "
               "Fast direct CDN download from HuggingFace - just click Download.";
    if (key.contains("sal-guit-bass") || key.contains("sgm-sal-guit-bass"))
        return "Shan's beloved SGM v2.01 General MIDI workhorse upgraded by John Nebauer (518 MB) with Alexander Holm's "
               "Salamander Grand plus punchy basses, guitars, drums, and rich choirs. Great all-in-one rhythm and ensemble "
               "building blocks for Quadra. Direct CDN download from HuggingFace.";
    if (key.contains("guitars-universal") || key.contains("guitars universal"))
        return "A lean 150 MB Soundfonts4U collection dedicated entirely to guitars: steel-string acoustics, classical "
               "nylon, warm hollowbody jazz, glassy cleans, and rock electrics ready to layer or run through Quadra's "
               "onboard amp and chorus. Direct CDN download from HuggingFace.";
    if (key.contains("dsoundfont"))
        return "DSoundFont V4 is a 553 MB flagship General MIDI & GS workhorse built for real playing: "
               "punchy pop/rock pianos, warm layered strings, brass sections, and tight drum kits. "
               "One download gives you a gig-ready foundation - available free on Internet Archive, just click Download.";
    if (key.contains("tyros"))
        return "Captured from Yamaha's flagship Tyros 4 arranger workstation (502 MB), this bank shines "
               "where generic GM sets fall flat: expressive saxophones, solo brass, acoustic guitars, "
               "accordions, and stage keys. Hosted free on Internet Archive - just click Download.";
    if (key.contains("synth02s") || key.contains("synth bank 2"))
        return "Creative Labs offered a sample CD in the 90s to users of their Sound Blaster soundcards. "
               "Thirty years later, it's still a gem of interesting and useful synth brass, pads, and leads "
               "beyond the usual General MIDI fare. Free on Internet Archive - just click Download.";
    if (key.contains("timbres"))
        return "Timbres Of Heaven V3.4 (377 MB) is a classic, meticulously balanced GM/GS/XG bank "
               "known for sparkling electric pianos, punchy slap basses, rich orchestral strings, and "
               "vintage synth leads that sit cleanly in a live band mix.";
    if (key.contains("fatboy"))
        return "FatBoy v0.786 (315 MB) is a bold, modern General MIDI bank with thick low-end "
               "basses, aggressive synth leads, bright pianos, and hard-hitting percussion. Great for "
               "80s/90s pop, funk, rock, and upbeat stage setups.";
    if (key.contains("sgm"))
        return "SGM V2.01 (236 MB) is a legendary full GM bank prized for its crisp acoustic pianos, "
               "warm Rhodes/EP layers, articulate guitars, and tight synth brass. Lightweight enough to "
               "load quickly while covering an entire cover-set repertoire.";
    if (key.contains("musescore"))
        return "MuseScore General (205 MB, FluidR3 lineage) offers clean, natural acoustic instruments "
               "including concert grand pianos, chamber strings, woodwinds, and orchestral percussion. "
               "Balanced dynamics and zero bloat make it great for acoustic and ballad rigs.";
    if (key.contains("accurate") && key.contains("salamander"))
        return "Accurate Salamander Grand V6.2e (~1.6 GB download, compiled on install) captures a "
               "Yamaha C5 concert grand with 16 velocity layers per note. Warm, intimate, and "
               "hyper-expressive for solo piano, ballads, and layered piano-pad stacks.";
    if (key.contains("twilight") && key.contains("salamander"))
        return "Twilight Salamander Grand V6.2e (~1.6 GB download, compiled on install) is a "
               "stage-voiced Yamaha C5 grand tuned for atmospheric clarity and smooth sustain. Pairs "
               "effortlessly with strings or warm pads in Part B.";
    if (key.contains("noct") && key.contains("salamander"))
        return "Noct Salamander Grand V6.2e (~1.6 GB download, compiled on install) delivers a dark, "
               "cinematic Yamaha C5 character with deep low-end resonance and velvety soft layers, "
               "tailored for ambient sets and moody studio layers.";
    if (key.contains("generaluser"))
        return "GeneralUser GS is a compact (~30 MB), ultra-fast-loading GM/GS bank with surprisingly "
               "musical electric pianos, organs, strings, and brass. Perfect when you want instant "
               "patch switching with minimal RAM footprint.";
    if (key.contains("sonatina"))
        return "Sonatina Symphonic Orchestra provides clean, dry orchestral strings, brass, "
               "woodwinds, and choir sections sampled in a natural hall - ideal for layering lush "
               "symphonic beds underneath piano or synth.";
    if (inst.expectedBytes > 25LL * 1024LL * 1024LL)
        return "Large SoundFont bank (" +
               juce::String(juce::roundToInt(static_cast<double>(inst.expectedBytes) / (1024.0 * 1024.0))) +
               " MB) saved permanently to your local Quadra library once downloaded, making all "
               "of its presets instantly playable offline.";
    return {};
}

// Cache filters from the spec's three-way segment switch.
enum class SoundCacheFilter { All = 0, DownloadedOnly, CloudOnly };

// One downloadable SoundFont bank: several catalog instruments can share a
// single .sf2 payload (every MuseScore preset points at the same 205 MB
// download), so "get the big libraries" is offered per bank, not per patch.
struct SoundBankSummary {
    juce::String url;
    juce::String archiveMember;
    juce::String sha256;
    juce::int64 bytes = 0;
    juce::String name;            // human bank name (attribution source / media title)
    juce::String representativeId; // first instrument id sharing this URL + archive member
};

class SoundLibraryCatalog {
public:
    static SoundLibraryCatalog& getInstance();

    // Parses the embedded manifest. Safe to call twice; returns false only if
    // the bundled JSON is malformed (which the CI schema check guards).
    bool load();

    const std::vector<SoundInstrument>& instruments() const { return items; }
    const SoundInstrument* findById(const juce::String& id) const;

    // Unique downloadable SF2 banks (deduplicated by URL and archive member), in catalog order.
    std::vector<SoundBankSummary> sf2Banks() const;

    juce::String version() const { return catalogVersion; }
    juce::String generatedAt() const { return catalogGeneratedAt; }

    // Filtering used by the browser grid and by the headless self-test.
    // `categories` empty means "All". `downloaded` answers the cache filter;
    // pass nullptr for `downloaded` when the filter is All.
    std::vector<const SoundInstrument*>
    query(const std::vector<SoundCategory>& categories,
          const juce::String& searchText,
          const std::function<bool(const SoundInstrument&)>& downloaded,
          SoundCacheFilter filter) const;

    // 0 = no match, higher = better. Empty query matches everything.
    static int fuzzyScore(const juce::String& haystack, const juce::String& query);

    // Parses a manifest document. Exposed for the self-test and for a future
    // remote catalog sync; the bundled manifest goes through the same path.
    static bool parseManifest(const juce::String& json,
                              std::vector<SoundInstrument>& out,
                              juce::String& versionOut,
                              juce::String& generatedAtOut,
                              juce::String& errorOut);

    // Parses the tools/sgroup/sgroup_disks.json scrape format (sets -> disks
    // -> patches) into instruments, one per patch, all pointing at the disk
    // archive URL. Appends to `out`; duplicate ids inside `json` are skipped.
    // Exposed so the self-test and a future remote sync share one code path
    // with load()'s external-JSON merge.
    static bool parseSgroupDiskManifest(const juce::String& json,
                                        std::vector<SoundInstrument>& out,
                                        juce::String& errorOut);

    static const char* embeddedManifestJson();

private:
    SoundLibraryCatalog() = default;

    std::vector<SoundInstrument> items;
    juce::String catalogVersion;
    juce::String catalogGeneratedAt;
    bool loaded = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SoundLibraryCatalog)
};

} // namespace Fanfare
