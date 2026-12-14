#pragma once

#include <JuceHeader.h>
#include <array>
#include <map>
#include <vector>

namespace Fanfare {

// Lightweight RIFF/SF2 'phdr' preset header scanner + instrument-family classifier.
// Reads only the preset-header chunk (a few KB) without loading audio samples,
// allowing Quadra's preset picker to combine Fanfare-Core-v1 and
// Fanfare-Orchestra-Guitars-v1 into one type-grouped menu.
class SoundFontPresetCatalog {
public:
    enum Category : int {
        CatPianoKeys = 0,
        CatOrgan,
        CatStringsOrch,
        CatBrassSaxes,
        CatWoodwinds,
        CatGuitarBass,
        CatSynthPads,
        CatDrumsPerc,
        CatOther,
        CatCount
    };

    struct Entry {
        juce::File sf2File;
        juce::String sourceTag; // e.g. "Core" or "Orch"
        int bank = 0;
        int program = 0;
        juce::String name;
        Category category = CatOther;
    };

    static juce::String categoryTitle(Category c) {
        switch (c) {
            case CatPianoKeys:   return "Piano, EPs & Accordions";
            case CatOrgan:       return "Organs (B3 & Pipe)";
            case CatStringsOrch: return "Strings, Choir & Orchestra";
            case CatBrassSaxes:  return "Brass & Saxes";
            case CatWoodwinds:   return "Woodwinds";
            case CatGuitarBass:  return "Guitars & Basses";
            case CatSynthPads:   return "Synths & Pads";
            case CatDrumsPerc:   return "Drums, Timpani & Percussion";
            default:             return "Other / GM";
        }
    }

    static Category classify(int bank, int program, const juce::String& name) {
        if (bank == 128)
            return CatDrumsPerc;
        const auto n = name.toLowerCase();

        if (n.contains("orch") || n.contains("string") || n.contains("violin") ||
            n.contains("viola") || n.contains("cello") || n.contains("celli") ||
            n.contains("contrabass") || n.contains("harp") || n.contains("choir") ||
            n.contains("voice") || n.contains("vox") || n.contains("pizz") ||
            n.contains("spicc") || n.contains("ensemble")) {
            if (n.contains("synth string"))
                return CatSynthPads;
            return CatStringsOrch;
        }
        if (n.contains("timpani") || n.contains("perc") || n.contains("glock") ||
            n.contains("marimba") || n.contains("xylo") || n.contains("chime") ||
            n.contains("vibra") || n.contains("drum") || n.contains("kit") ||
            n.contains("bell") || n.contains("steel"))
            return CatDrumsPerc;
        if (n.contains("organ") || n.contains("b3") || n.contains("drawbar") ||
            n.contains("harmonium") || n.contains("church"))
            return CatOrgan;
        if (n.contains("brass") || n.contains("horn") || n.contains("trumpet") ||
            n.contains("trombone") || n.contains("tuba") || n.contains("sax") ||
            n.contains("hrn")) {
            if (n.contains("synth brass"))
                return CatSynthPads;
            return CatBrassSaxes;
        }
        if (n.contains("flute") || n.contains("oboe") || n.contains("clarinet") ||
            n.contains("bassoon") || n.contains("piccolo") || n.contains("recorder") ||
            n.contains("english horn") || n.contains("whistle") || n.contains("ocarina"))
            return CatWoodwinds;
        if (n.contains("strat") || n.contains("guitar") || n.contains("gtr") ||
            n.contains("bass") || n.contains("rbx") || n.contains("lately") ||
            n.contains("fretless") || n.contains("slap"))
            return CatGuitarBass;
        if (n.contains("synth") || n.contains("pad") || n.contains("lead") ||
            n.contains("poly") || n.contains("sweep") || n.contains("atmos") ||
            n.contains("silky") || n.contains("saw") || n.contains("square") ||
            n.contains("warm") || n.contains("halo") || n.contains("bowed") ||
            n.contains("metallic") || n.contains("fx"))
            return CatSynthPads;
        if (n.contains("piano") || n.contains("grand") || n.contains("chateau") ||
            n.contains("salamander") || n.contains("rhodes") || n.contains("wurl") ||
            n.contains("cp80") || n.contains("pianet") || n.contains("ep") ||
            n.contains("clav") || n.contains("harpsi") || n.contains("accord") ||
            n.contains("bandon") || n.contains("celest") || n.contains("music box") ||
            n.contains("honky"))
            return CatPianoKeys;

        // GM Program fallback
        if (program >= 0 && program <= 7)   return CatPianoKeys;
        if (program >= 8 && program <= 15)  return CatDrumsPerc;
        if (program >= 16 && program <= 20) return CatOrgan;
        if (program >= 21 && program <= 23) return CatPianoKeys; // Accordions
        if (program >= 24 && program <= 39) return CatGuitarBass;
        if (program >= 40 && program <= 55) return CatStringsOrch;
        if (program >= 56 && program <= 63) return CatBrassSaxes;
        if (program >= 64 && program <= 67) return CatBrassSaxes; // Saxes
        if (program >= 68 && program <= 79) return CatWoodwinds;
        if (program >= 80 && program <= 103) return CatSynthPads;
        if (program >= 112)                 return CatDrumsPerc;
        return CatOther;
    }

    static std::vector<Entry> readPresetsCached(const juce::File& sf2File, const juce::String& sourceTag) {
        const auto key = sf2File.getFullPathName().toLowerCase() + "|" +
                         juce::String(sf2File.getLastModificationTime().toMilliseconds());
        {
            const juce::SpinLock::ScopedLockType sl(cacheLock());
            auto it = cache().find(key);
            if (it != cache().end())
                return it->second;
        }

        std::vector<Entry> out = scanPhdr(sf2File, sourceTag);
        {
            const juce::SpinLock::ScopedLockType sl(cacheLock());
            cache()[key] = out;
        }
        return out;
    }

private:
    static juce::SpinLock& cacheLock() {
        static juce::SpinLock lk;
        return lk;
    }

    static std::map<juce::String, std::vector<Entry>>& cache() {
        static std::map<juce::String, std::vector<Entry>> c;
        return c;
    }

    static std::vector<Entry> scanPhdr(const juce::File& sf2File, const juce::String& sourceTag) {
        std::vector<Entry> out;
        if (!sf2File.existsAsFile())
            return out;

        std::unique_ptr<juce::FileInputStream> in(sf2File.createInputStream());
        if (!in || !in->openedOk())
            return out;

        const juce::int64 fileLen = in->getTotalLength();
        if (fileLen < 12)
            return out;

        char hdr[12]{};
        if (in->read(hdr, 12) != 12 || std::memcmp(hdr, "RIFF", 4) != 0 || std::memcmp(hdr + 8, "sfbk", 4) != 0)
            return out;

        auto readU32 = [](const uint8_t* p) -> uint32_t {
            return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
        };
        auto readU16 = [](const uint8_t* p) -> uint16_t {
            return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
        };

        // Walk top-level RIFF chunks; skip 'sdta' (sample data) in O(1) seek, parse 'pdta' -> 'phdr'
        juce::int64 pos = 12;
        while (pos + 8 <= fileLen) {
            in->setPosition(pos);
            uint8_t ch[8]{};
            if (in->read(ch, 8) != 8)
                break;
            const uint32_t chunkSize = readU32(ch + 4);
            const juce::int64 payloadPos = pos + 8;
            const juce::int64 nextPos = payloadPos + (juce::int64)chunkSize + (chunkSize & 1u);

            if (std::memcmp(ch, "LIST", 4) == 0 && chunkSize >= 4) {
                char listType[4]{};
                if (in->read(listType, 4) == 4 && std::memcmp(listType, "pdta", 4) == 0) {
                    juce::int64 subPos = payloadPos + 4;
                    const juce::int64 listEnd = juce::jmin(fileLen, payloadPos + (juce::int64)chunkSize);
                    while (subPos + 8 <= listEnd) {
                        in->setPosition(subPos);
                        uint8_t sc[8]{};
                        if (in->read(sc, 8) != 8)
                            break;
                        const uint32_t subSize = readU32(sc + 4);
                        constexpr uint32_t kMaxPhdrBytes = 38u * 65536u;
                        if (std::memcmp(sc, "phdr", 4) == 0 && subSize >= 38 && subSize <= kMaxPhdrBytes) {
                            const int count = (int)(subSize / 38);
                            juce::MemoryBlock mb(subSize);
                            if (in->read(mb.getData(), (int)subSize) == (int)subSize) {
                                const uint8_t* base = static_cast<const uint8_t*>(mb.getData());
                                for (int i = 0; i < count - 1; ++i) { // last entry is EOP sentinel
                                    const uint8_t* rec = base + i * 38;
                                    char nameBuf[21]{};
                                    std::memcpy(nameBuf, rec, 20);
                                    const auto nm = juce::String::fromUTF8(nameBuf).trim();
                                    const int prog = (int)readU16(rec + 20);
                                    const int bank = (int)readU16(rec + 22);
                                    Entry e;
                                    e.sf2File = sf2File;
                                    e.sourceTag = sourceTag;
                                    e.bank = bank;
                                    e.program = prog;
                                    e.name = nm.isNotEmpty() ? nm : "(unnamed)";
                                    e.category = classify(bank, prog, e.name);
                                    out.push_back(std::move(e));
                                }
                            }
                            return out;
                        }
                        subPos += 8 + (juce::int64)subSize + (subSize & 1u);
                    }
                    return out;
                }
            }
            pos = nextPos;
        }
        return out;
    }
};

} // namespace Fanfare
