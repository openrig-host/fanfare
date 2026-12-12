#pragma once

#include <JuceHeader.h>
#include <array>
#include <vector>

namespace Fanfare {

struct CuratedQuadraGroup {
    const char* title;
    uint32_t accentArgb;
    int column; // 0, 1, or 2 (balanced 3-column workstation view)
};

enum class CuratedPack : uint8_t {
    TwoGrands = 0,       // 2Grands-Plus-Instruments-bs16i-v4.0.sf2
    NiceInstruments = 1  // Nice-Instruments-Extended-V1.3.sf2
};

struct CuratedQuadraPreset {
    int group;
    CuratedPack pack;
    int bank;
    int program;
    const char* name;
    bool isStar;
    const char* note;
};

inline constexpr std::array<CuratedQuadraGroup, 8> kCuratedQuadraGroups = {{
    {"PIANOS & GRANDS",         0xFFFF9E44, 0},
    {"ELECTRIC PIANOS & CLAV",  0xFFFFCA64, 0},
    {"ORGANS & ACCORDIONS",     0xFFE57373, 0},
    {"STRINGS & ORCHESTRA",     0xFF64D8FF, 1},
    {"BRASS & WINDS",           0xFFFFD54F, 1},
    {"GUITARS & PLUCKS",        0xFF81C784, 2},
    {"SYNTHS & PADS",           0xFFBA68C8, 2},
    {"FOLK, WORLD & PERC",      0xFF4DB6AC, 2}
}};

inline const std::vector<CuratedQuadraPreset>& curatedQuadraPresets() {
    static const std::vector<CuratedQuadraPreset> list = {
        // 0: PIANOS & GRANDS (Col 0)
        {0, CuratedPack::TwoGrands,       0,  8, "Dynamic Chateau Grand", true,
         "Flagship 8/10 dynamic grand; opens up strong and eases off softly."},
        {0, CuratedPack::NiceInstruments, 0, 21, "CP80 Electric Grand",   false,
         "Classic dry CP80 electric grand; responds great to Chorus and Reverb."},
        {0, CuratedPack::TwoGrands,       0,  0, "Large Concert Grand",   false,
         "Neutral, mix-friendly acoustic grand fallback."},

        // 1: ELECTRIC PIANOS & CLAV (Col 0)
        {1, CuratedPack::TwoGrands,       0, 11, "Rhodes EP",             true,
         "Core dry Rhodes foundation; pair with Quadra Stereo Tremolo or Chorus."},
        {1, CuratedPack::TwoGrands,       0, 14, "Wurlitzer EP",          true,
         "Phenomenal core Wurlitzer EP."},
        {1, CuratedPack::TwoGrands,       0, 15, "DX7 EP",                false,
         "Classic velocity-responsive FM electric piano."},
        {1, CuratedPack::NiceInstruments, 0, 16, "FM Bell EP",            false,
         "Brighter bell-forward DX7 EP; great for 80s ballads or layering."},
        {1, CuratedPack::NiceInstruments, 0, 18, "Clavinet",              false,
         "Raw funky clavinet; shape bite with EQ."},
        {1, CuratedPack::NiceInstruments, 0, 22, "Harpsichord",           false,
         "Clean, crisp harpsichord."},

        // 2: ORGANS & ACCORDIONS (Col 0)
        {2, CuratedPack::TwoGrands,       0, 20, "Rotary Organ (Clean)",  true,
         "Clean slow-Leslie Hammond base; feed into Quadra Leslie 122 for drive & speed."},
        {2, CuratedPack::NiceInstruments, 0, 72, "Hammond Full Fast",     false,
         "Full-drawbar Hammond with fast Leslie."},
        {2, CuratedPack::NiceInstruments, 0, 74, "Rock Organ",            false,
         "Full-organ fast Leslie with distinct rock voicing."},
        {2, CuratedPack::TwoGrands,       0, 24, "Small Pipe Organ",      false,
         "Full-bodied dry mono pipe organ; add Reverb."},
        {2, CuratedPack::TwoGrands,       0, 25, "Pipe Organ Full",       false,
         "Larger dry mono pipe organ."},
        {2, CuratedPack::NiceInstruments, 0, 77, "Calliope (Principaux)", false,
         "Bright calliope-style reed/pipe character."},
        {2, CuratedPack::TwoGrands,       0, 42, "Accordion (Octaved)",   false,
         "Rich octaved accordion."},
        {2, CuratedPack::TwoGrands,       0, 43, "Italian Accordion",     false,
         "Musette accordion with detuned reeds."},

        // 3: STRINGS & ORCHESTRA (Col 1)
        {3, CuratedPack::TwoGrands,       0, 31, "Full Strings Vel",      true,
         "Standout dynamic strings: slow soft swells, fast attack when played hard."},
        {3, CuratedPack::NiceInstruments, 0, 28, "Chamber Strings SSO",   true,
         "Wide stereo string quartet."},
        {3, CuratedPack::NiceInstruments, 0, 39, "Bass Strings SSO",      true,
         "Beautiful stereo low string section; ideal bottom layer or LH split."},
        {3, CuratedPack::TwoGrands,       0, 34, "Full Orchestra",        false,
         "Strings + prominent woodwinds."},
        {3, CuratedPack::NiceInstruments, 0, 31, "Pizzicato Strings",     false,
         "Crisp mono pizzicato strings."},
        {3, CuratedPack::NiceInstruments, 0, 35, "Violin Vel SSO",        false,
         "Velocity-switched solo violin with sharp high-vel attack."},
        {3, CuratedPack::TwoGrands,       0, 37, "Two Violins",           false,
         "Expressive duo violins; loves Reverb."},
        {3, CuratedPack::NiceInstruments, 0, 38, "Viola SSO",             false,
         "Stereo viola section."},
        {3, CuratedPack::NiceInstruments, 0, 37, "Cello SSO",             false,
         "Stereo cello section (authentic cello range down to C2)."},
        {3, CuratedPack::NiceInstruments, 0, 30, "Mono Strings (90s)",    false,
         "Classic 90s ROMpler mono strings with fast hard-hit attack."},

        // 4: BRASS & WINDS (Col 1)
        {4, CuratedPack::NiceInstruments, 0, 50, "Stereo Brass Section",  true,
         "Flagship stereo brass ensemble; great standalone or stacked in Parts A-D."},
        {4, CuratedPack::NiceInstruments, 0, 45, "Trumpet +8 Vel",        true,
         "True velocity waveform switching; aggressive brass bite when pressed hard."},
        {4, CuratedPack::NiceInstruments, 0, 42, "Piccolo",               true,
         "Excellent in upper piccolo register."},
        {4, CuratedPack::TwoGrands,       0, 40, "Alto Sax",              false,
         "Tasteful velocity-responsive solo alto sax."},
        {4, CuratedPack::NiceInstruments, 0, 43, "Tenor Sax",             false,
         "Good tenor sax with nice honky edge on hard attack."},
        {4, CuratedPack::NiceInstruments, 0, 47, "French Horns",          false,
         "Stereo French horn section."},
        {4, CuratedPack::NiceInstruments, 0, 48, "Trombone",              false,
         "Velocity-responsive trombone."},
        {4, CuratedPack::NiceInstruments, 0, 49, "Tuba",                  false,
         "Warm low-end tuba; great anchor for custom brass sections."},
        {4, CuratedPack::TwoGrands,       0, 38, "Solo Flute (Stereo)",   false,
         "Expressive stereo solo flute."},
        {4, CuratedPack::NiceInstruments, 0, 55, "Pan Flute (Dual)",      false,
         "Dual L/R stereo pan flutes."},
        {4, CuratedPack::NiceInstruments, 0, 51, "Oboe",                  false,
         "Clean solo oboe."},
        {4, CuratedPack::NiceInstruments, 0, 52, "Clarinet",              false,
         "Clean solo clarinet."},
        {4, CuratedPack::NiceInstruments, 0, 53, "Bassoon",               false,
         "Clean solo bassoon."},

        // 5: GUITARS & PLUCKS (Col 2)
        {5, CuratedPack::NiceInstruments, 0,  1, "12-String Guitar",      true,
         "Rich doubled 12-string acoustic; responds great to Chorus/Reverb."},
        {5, CuratedPack::NiceInstruments, 0,  2, "Nylon Guitar Fret",     true,
         "Close-mic'd nylon guitar with great dynamic response."},
        {5, CuratedPack::TwoGrands,       0, 61, "LP Twin Electric",      true,
         "Les Paul through a Fender Twin amp."},
        {5, CuratedPack::TwoGrands,       0, 64, "Jazz Guitar",           true,
         "Warm, full-bodied clean jazz guitar."},
        {5, CuratedPack::TwoGrands,       0, 50, "Steel Acoustic",        false,
         "Plucked steel acoustic with finger/string nuance."},
        {5, CuratedPack::NiceInstruments, 0,  3, "Spanish V Slide",       false,
         "Velocity-triggered slide up into note when played hard."},
        {5, CuratedPack::TwoGrands,       0, 55, "Clean Strat",           false,
         "Clean Stratocaster-style tone."},
        {5, CuratedPack::TwoGrands,       0, 56, "Chorus Guitar",         false,
         "Layered chorused clean guitar."},
        {5, CuratedPack::TwoGrands,       0, 57, "Single Coil Tele",      false,
         "Crisp clean Telecaster-style tone."},
        {5, CuratedPack::NiceInstruments, 0, 60, "Mandolin Expression",   false,
         "Dual-layered chorused mandolin."},
        {5, CuratedPack::TwoGrands,       0, 67, "Overdrive Guitar",      false,
         "Distorted lead guitar; try stacking with Distortion Guitar (0:69)."},
        {5, CuratedPack::TwoGrands,       0, 69, "Distortion Guitar",     false,
         "Alternate distorted sample; stacks well L/R with Overdrive Guitar."},

        // 6: SYNTHS & PADS (Col 2)
        {6, CuratedPack::NiceInstruments, 0, 23, "Silky Pad",             false,
         "Smooth stereo analog pad."},
        {6, CuratedPack::TwoGrands,       0, 33, "Warm Pad",              false,
         "Light-chorus stereo analog warm pad; great under pianos."},
        {6, CuratedPack::TwoGrands,       0, 45, "Voyager-8 Pad",         false,
         "Big analog synth string pad; loves FX."},
        {6, CuratedPack::NiceInstruments, 0, 32, "Synth Strings 1",       false,
         "Pure bright analog synth strings; shape with cutoff."},
        {6, CuratedPack::NiceInstruments, 0, 33, "Synth Strings 2",       false,
         "Resonant analog synth strings with envelope sweep."},
        {6, CuratedPack::NiceInstruments, 0, 67, "Dual Saw Wave",         false,
         "Two layered saw synths for thickness."},
        {6, CuratedPack::NiceInstruments, 0, 70, "MiniMoog Bass/Lead",    false,
         "Low-endy mono octaved vintage analog synth."},

        // 7: FOLK, WORLD & PERC (Col 2)
        {7, CuratedPack::NiceInstruments, 0, 54, "Timpani",               false,
         "Nicely tuned mono timpani across the keyboard."},
        {7, CuratedPack::NiceInstruments, 0, 56, "Marimba",               false,
         "Natural, acoustic-sounding marimba."},
        {7, CuratedPack::NiceInstruments, 0, 57, "Fiddle Velocity",       false,
         "High-attack stereo fiddle."},
        {7, CuratedPack::NiceInstruments, 0, 59, "Banjo 5-String",        false,
         "Bright plucked 5-string banjo."},
        {7, CuratedPack::NiceInstruments, 0, 61, "Sitar",                 false,
         "Stereo sitar."},
        {7, CuratedPack::NiceInstruments, 0, 62, "Bagpipe (Split at F)",  false,
         "Low drone below middle F, melody chanter F and above."}
    };
    return list;
}

inline bool fileMatchesCuratedPack(const juce::File& f, CuratedPack pack) {
    const auto lower = f.getFileName().toLowerCase();
    if (pack == CuratedPack::TwoGrands)
        return lower.contains("2grands");
    return lower.contains("nice-instruments") || lower.contains("nice instruments");
}

} // namespace Fanfare
