#pragma once

#include <JuceHeader.h>
#include <array>
#include <atomic>
#include <algorithm>
#include <vector>

class OctaveHarmonizer {
public:
    enum Mode : int {
        ModeOctaver      = 0, // Classic octaves up/down (plus legacy africaMode if > 0)
        ModeScaleHarmony = 1, // Diatonic scale or fixed-interval harmony voices
        ModeChordTrigger = 2  // Per-key custom chord trigger (Ripchord-style)
    };

    enum ScaleType : int {
        ScaleMajor           = 0,
        ScaleNaturalMinor    = 1,
        ScaleHarmonicMinor   = 2,
        ScaleDorian          = 3,
        ScaleMixolydian      = 4,
        ScalePentatonicMajor = 5,
        ScalePentatonicMinor = 6,
        ScaleCount           = 7
    };

    // Voice specification encoding:
    //   0           = Off
    //  -7 .. -1     = Diatonic steps below (-2 = 3rd below, -3 = 4th below, -5 = 6th below, -7 = octave below)
    //  +1 .. +7     = Diatonic steps above (+2 = 3rd above, +4 = 5th above, +7 = octave above)
    //  100 .. 148   = Fixed chromatic semitones = (spec - 124), range -24 .. +24
    static constexpr int kFixedVoiceBase = 124;
    static constexpr int kFixedVoiceMin  = 100;
    static constexpr int kFixedVoiceMax  = 148;
    static constexpr int kMaxVoicesPerTrigger = 12;

    static constexpr int fixedSemisSpec(int semis) noexcept {
        return kFixedVoiceBase + semis;
    }

    static bool isFixedVoiceSpec(int spec) noexcept {
        return spec >= kFixedVoiceMin && spec <= kFixedVoiceMax;
    }

    static int decodeFixedSemis(int spec) noexcept {
        return spec - kFixedVoiceBase;
    }

    static juce::String noteName(int midiNote) {
        if (midiNote < 0 || midiNote > 127)
            return "--";
        static constexpr const char* kNames[12] = {
            "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"
        };
        const int octave = (midiNote / 12) - 1;
        return juce::String(kNames[midiNote % 12]) + juce::String(octave);
    }

    static juce::String rootName(int rootPc) {
        static constexpr const char* kNames[12] = {
            "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"
        };
        return kNames[((rootPc % 12) + 12) % 12];
    }

    static juce::String scaleName(int scaleType) {
        switch (scaleType) {
            case ScaleMajor:           return "Major";
            case ScaleNaturalMinor:    return "Natural Minor";
            case ScaleHarmonicMinor:   return "Harmonic Minor";
            case ScaleDorian:          return "Dorian";
            case ScaleMixolydian:      return "Mixolydian";
            case ScalePentatonicMajor: return "Major Pentatonic";
            case ScalePentatonicMinor: return "Minor Pentatonic";
            default:                   return "Major";
        }
    }

    static const std::vector<int>& scaleIntervals(int scaleType) {
        static const std::vector<int> kScales[ScaleCount] = {
            { 0, 2, 4, 5, 7, 9, 11 }, // Major
            { 0, 2, 3, 5, 7, 8, 10 }, // Natural Minor
            { 0, 2, 3, 5, 7, 8, 11 }, // Harmonic Minor
            { 0, 2, 3, 5, 7, 9, 10 }, // Dorian
            { 0, 2, 4, 5, 7, 9, 10 }, // Mixolydian
            { 0, 2, 4, 7, 9 },        // Major Pentatonic
            { 0, 3, 5, 7, 10 }        // Minor Pentatonic
        };
        const int idx = juce::jlimit(0, (int)ScaleCount - 1, scaleType);
        return kScales[idx];
    }

    // Computes a single harmony note for `midiNote` given root (0..11), scaleType,
    // and voiceSpec. Returns -1 if voiceSpec is 0 or result is out of 0..127.
    static int computeHarmonyNote(int midiNote, int rootPc, int scaleType,
                                  int voiceSpec, int transposeSemis = 0) {
        if (voiceSpec == 0 || midiNote < 0 || midiNote > 127)
            return -1;

        if (isFixedVoiceSpec(voiceSpec)) {
            const int out = midiNote + decodeFixedSemis(voiceSpec);
            return (out >= 0 && out <= 127) ? out : -1;
        }

        const auto& intervals = scaleIntervals(scaleType);
        const int n = (int)intervals.size();
        if (n == 0)
            return -1;

        const int root = ((rootPc % 12) + 12) % 12;
        const int logicalNote = midiNote - transposeSemis;
        const int rel = logicalNote - root;
        const int oct = (rel >= 0) ? (rel / 12) : ((rel - 11) / 12);
        const int pc = rel - oct * 12; // 0..11

        // Find nearest scale degree at or below pc
        int bestIdx = 0;
        int bestDist = 99;
        for (int i = 0; i < n; ++i) {
            const int d = std::abs(intervals[(size_t)i] - pc);
            if (d < bestDist) {
                bestDist = d;
                bestIdx = i;
            }
        }

        const int targetDeg = bestIdx + voiceSpec;
        const int degOctShift = (targetDeg >= 0) ? (targetDeg / n) : ((targetDeg - (n - 1)) / n);
        const int degMod = targetDeg - degOctShift * n;
        const int outNote = root + (oct + degOctShift) * 12 + intervals[(size_t)degMod] + transposeSemis;
        return (outNote >= 0 && outNote <= 127) ? outNote : -1;
    }

    OctaveHarmonizer() {
        std::fill(std::begin(localRefCount), std::end(localRefCount), 0);
        std::fill(std::begin(routedRefCount), std::end(routedRefCount), 0);
        std::fill(std::begin(activeGenCount), std::end(activeGenCount), 0);
        std::fill(std::begin(activeOrigLocal), std::end(activeOrigLocal), false);
        std::fill(std::begin(activeOrigLocalNote), std::end(activeOrigLocalNote), (int8_t)-1);
        for (int i = 0; i < 128; ++i) {
            chordLo[(size_t)i].store(0, std::memory_order_relaxed);
            chordHi[(size_t)i].store(0, std::memory_order_relaxed);
        }
        outputScratch.ensureSize(2048);
        targetOutputScratch.ensureSize(2048);
    }

    void prepare(double /*sr*/) {
        outputScratch.ensureSize(2048);
        targetOutputScratch.ensureSize(2048);
    }

    void reset() {
        needsFlush.store(true);
    }

    // --- Lock-free Chord Trigger table API (safe from UI & audio threads) ---
    void setChordForTrigger(int triggerNote, const std::vector<int>& notes) {
        if (triggerNote < 0 || triggerNote > 127)
            return;
        uint64_t lo = 0, hi = 0;
        int added = 0;
        for (int n : notes) {
            if (n < 0 || n > 127) continue;
            if (n < 64) {
                if ((lo & (1ULL << n)) == 0 && added < kMaxVoicesPerTrigger) {
                    lo |= (1ULL << n);
                    ++added;
                }
            } else {
                const int bit = n - 64;
                if ((hi & (1ULL << bit)) == 0 && added < kMaxVoicesPerTrigger) {
                    hi |= (1ULL << bit);
                    ++added;
                }
            }
        }
        chordLo[(size_t)triggerNote].store(lo, std::memory_order_release);
        chordHi[(size_t)triggerNote].store(hi, std::memory_order_release);
        chordMapRevision.fetch_add(1, std::memory_order_release);
    }

    void clearChordForTrigger(int triggerNote) {
        if (triggerNote < 0 || triggerNote > 127)
            return;
        chordLo[(size_t)triggerNote].store(0, std::memory_order_release);
        chordHi[(size_t)triggerNote].store(0, std::memory_order_release);
        chordMapRevision.fetch_add(1, std::memory_order_release);
    }

    void clearAllChords() {
        for (int i = 0; i < 128; ++i) {
            chordLo[(size_t)i].store(0, std::memory_order_relaxed);
            chordHi[(size_t)i].store(0, std::memory_order_relaxed);
        }
        chordMapRevision.fetch_add(1, std::memory_order_release);
        needsFlush.store(true);
    }

    bool hasChordForTrigger(int triggerNote) const {
        if (triggerNote < 0 || triggerNote > 127)
            return false;
        return chordLo[(size_t)triggerNote].load(std::memory_order_acquire) != 0 ||
               chordHi[(size_t)triggerNote].load(std::memory_order_acquire) != 0;
    }

    std::vector<int> getChordForTrigger(int triggerNote) const {
        std::vector<int> out;
        if (triggerNote < 0 || triggerNote > 127)
            return out;
        const uint64_t lo = chordLo[(size_t)triggerNote].load(std::memory_order_acquire);
        const uint64_t hi = chordHi[(size_t)triggerNote].load(std::memory_order_acquire);
        for (int n = 0; n < 64; ++n)
            if (lo & (1ULL << n)) out.push_back(n);
        for (int n = 0; n < 64; ++n)
            if (hi & (1ULL << n)) out.push_back(64 + n);
        return out;
    }

    int getMappedTriggerCount() const {
        int count = 0;
        for (int i = 0; i < 128; ++i)
            if (hasChordForTrigger(i)) ++count;
        return count;
    }

    // Populates diatonic triads (or 7th chords) across [lowNote..highNote] for each scale degree.
    void populateScaleChords(int rootPc, int scaleType, int lowNote, int highNote, bool include7th = false) {
        clearAllChords();
        const auto& intervals = scaleIntervals(scaleType);
        const int n = (int)intervals.size();
        if (n < 3) return;
        const int root = ((rootPc % 12) + 12) % 12;

        for (int note = juce::jmax(0, lowNote); note <= juce::jmin(127, highNote); ++note) {
            const int rel = note - root;
            const int oct = (rel >= 0) ? (rel / 12) : ((rel - 11) / 12);
            const int pc = rel - oct * 12;
            int deg = -1;
            for (int i = 0; i < n; ++i) {
                if (intervals[(size_t)i] == pc) { deg = i; break; }
            }
            if (deg < 0) continue; // only map in-scale notes

            std::vector<int> chord;
            auto noteAtStep = [&](int stepOffset) {
                const int t = deg + stepOffset;
                const int o = (t >= 0) ? (t / n) : ((t - (n - 1)) / n);
                const int m = t - o * n;
                return root + (oct + o) * 12 + intervals[(size_t)m];
            };
            chord.push_back(note);
            chord.push_back(noteAtStep(2));
            chord.push_back(noteAtStep(4));
            if (include7th && n >= 7)
                chord.push_back(noteAtStep(6));
            setChordForTrigger(note, chord);
        }
    }

    // Populates the exact legacy "Africa Part 2" pitch-class harmony table
    // (E->C, A->F, etc.) as an editable per-key Chord Trigger map.
    void populateLegacyAfricaPart2(int lowNote = 36, int highNote = 96) {
        clearAllChords();
        static constexpr int8_t kOffsets[12] = { -3, -3, -4, -4, -4, -3, -3, -3, -4, -4, -3, -3 };
        for (int note = juce::jmax(0, lowNote); note <= juce::jmin(127, highNote); ++note) {
            const int harm = note + (int)kOffsets[note % 12];
            std::vector<int> chord{ note };
            if (harm >= 0 && harm <= 127)
                chord.push_back(harm);
            setChordForTrigger(note, chord);
        }
    }

    // Populates the exact legacy "Play in C Split" (africaMode == 3) mapping
    // as an editable per-key Chord Trigger map.
    void populateLegacyPlayInCSplit(int lowNote = 24, int highNote = 96) {
        clearAllChords();
        for (int note = juce::jmax(0, lowNote); note <= juce::jmin(127, highNote); ++note) {
            const int transposed = note - 1;
            const int base = (note >= 48) ? transposed : (transposed + 36);
            const int harm = base - 5;
            std::vector<int> chord;
            if (base >= 0 && base <= 127) chord.push_back(base);
            if (harm >= 0 && harm <= 127) chord.push_back(harm);
            if (!chord.empty())
                setChordForTrigger(note, chord);
        }
    }

    // Copies the current Scale Harmony voices across [lowNote..highNote] into the per-key Chord Trigger map
    // so the user can fine-tune individual accidentals.
    void copyScaleHarmonyToChordMap(int lowNote = 36, int highNote = 96) {
        clearAllChords();
        const int r = scaleRoot.load();
        const int st = scaleType.load();
        const int v1 = voice1Spec.load();
        const int v2 = voice2Spec.load();
        const bool muteOrig = muteOriginal.load();
        for (int note = juce::jmax(0, lowNote); note <= juce::jmin(127, highNote); ++note) {
            std::vector<int> chord;
            if (!muteOrig) chord.push_back(note);
            const int h1 = computeHarmonyNote(note, r, st, v1, 0);
            const int h2 = computeHarmonyNote(note, r, st, v2, 0);
            if (h1 >= 0) chord.push_back(h1);
            if (h2 >= 0) chord.push_back(h2);
            if (!chord.empty())
                setChordForTrigger(note, chord);
        }
    }

    // Compact serialization: "48:48,52,55;50:50,53,57"
    juce::String serializeChordMap() const {
        juce::StringArray entries;
        for (int trig = 0; trig < 128; ++trig) {
            const auto notes = getChordForTrigger(trig);
            if (notes.empty()) continue;
            juce::StringArray ns;
            for (int n : notes) ns.add(juce::String(n));
            entries.add(juce::String(trig) + ":" + ns.joinIntoString(","));
        }
        return entries.joinIntoString(";");
    }

    void deserializeChordMap(const juce::String& data) {
        clearAllChords();
        if (data.trim().isEmpty())
            return;
        juce::StringArray entries;
        entries.addTokens(data, ";", "");
        for (const auto& entry : entries) {
            const int colon = entry.indexOfChar(':');
            if (colon <= 0) continue;
            const int trig = entry.substring(0, colon).getIntValue();
            if (trig < 0 || trig > 127) continue;
            juce::StringArray noteToks;
            noteToks.addTokens(entry.substring(colon + 1), ",", "");
            std::vector<int> notes;
            for (const auto& tok : noteToks) {
                const auto trimmed = tok.trim();
                if (trimmed.isNotEmpty()) {
                    const int n = trimmed.getIntValue();
                    if (n >= 0 && n <= 127)
                        notes.push_back(n);
                }
            }
            if (!notes.empty())
                setChordForTrigger(trig, notes);
        }
    }

    // Imports standard Ripchord (.rpc) XML preset files.
    // Supports <input note="48"><chord name="..." notes="48;52;55"/></input>
    // as well as comma-separated notes and child <note value="..."/> elements.
    bool importRipchordXml(const juce::String& xmlText, juce::String& outPresetName, int& outTriggerCount) {
        outPresetName.clear();
        outTriggerCount = 0;
        auto xml = juce::XmlDocument::parse(xmlText);
        if (xml == nullptr)
            return false;

        juce::XmlElement* presetElem = xml.get();
        if (presetElem->hasTagName("ripchord")) {
            if (auto* p = presetElem->getChildByName("preset"))
                presetElem = p;
        }
        outPresetName = presetElem->getStringAttribute("name", "Imported Ripchord Preset");

        clearAllChords();
        for (auto* child : presetElem->getChildIterator()) {
            if (!child->hasTagName("input") && !child->hasTagName("trigger"))
                continue;
            const int trig = child->getIntAttribute("note", -1);
            if (trig < 0 || trig > 127)
                continue;

            std::vector<int> notes;
            if (auto* chordElem = child->getChildByName("chord")) {
                const auto notesAttr = chordElem->getStringAttribute("notes");
                if (notesAttr.isNotEmpty()) {
                    juce::StringArray toks;
                    toks.addTokens(notesAttr, ";, ", "");
                    for (const auto& t : toks) {
                        if (t.trim().isNotEmpty()) {
                            const int n = t.trim().getIntValue();
                            if (n >= 0 && n <= 127)
                                notes.push_back(n);
                        }
                    }
                }
                for (auto* ne : chordElem->getChildIterator()) {
                    if (ne->hasTagName("note")) {
                        const int n = ne->getIntAttribute("value", ne->getIntAttribute("midi", -1));
                        if (n >= 0 && n <= 127)
                            notes.push_back(n);
                    }
                }
            } else if (child->hasAttribute("notes")) {
                juce::StringArray toks;
                toks.addTokens(child->getStringAttribute("notes"), ";, ", "");
                for (const auto& t : toks) {
                    if (t.trim().isNotEmpty()) {
                        const int n = t.trim().getIntValue();
                        if (n >= 0 && n <= 127)
                            notes.push_back(n);
                    }
                }
            }

            if (!notes.empty()) {
                setChordForTrigger(trig, notes);
                ++outTriggerCount;
            }
        }
        return outTriggerCount > 0;
    }

    // Live held-input-note bitmask for UI Record Chord & live preview (lock-free).
    void getHeldInputNotes(std::vector<int>& out) const {
        out.clear();
        const uint64_t lo = heldInputLo.load(std::memory_order_acquire);
        const uint64_t hi = heldInputHi.load(std::memory_order_acquire);
        for (int n = 0; n < 64; ++n)
            if (lo & (1ULL << n)) out.push_back(n);
        for (int n = 0; n < 64; ++n)
            if (hi & (1ULL << n)) out.push_back(64 + n);
    }

    int getLastInputNote() const {
        return lastInputNote.load(std::memory_order_acquire);
    }

    void processBlock(juce::MidiBuffer& midi, int /*numSamples*/,
                      juce::MidiBuffer* harmonyOutput = nullptr,
                      int transposeSemis = 0) {
        // Always track incoming physical notes (lock-free) so UI Record Chord works
        // even when the harmonizer is OFF.
        {
            uint64_t lo = heldInputLo.load(std::memory_order_relaxed);
            uint64_t hi = heldInputHi.load(std::memory_order_relaxed);
            bool changed = false;
            for (const auto meta : midi) {
                const auto msg = meta.getMessage();
                if (msg.isNoteOn() && msg.getVelocity() > 0) {
                    const int n = msg.getNoteNumber();
                    if (n >= 0 && n < 64) { lo |= (1ULL << n); changed = true; }
                    else if (n >= 64 && n < 128) { hi |= (1ULL << (n - 64)); changed = true; }
                    lastInputNote.store(n, std::memory_order_release);
                } else if (msg.isNoteOff() || (msg.isNoteOn() && msg.getVelocity() == 0)) {
                    const int n = msg.getNoteNumber();
                    if (n >= 0 && n < 64) { lo &= ~(1ULL << n); changed = true; }
                    else if (n >= 64 && n < 128) { hi &= ~(1ULL << (n - 64)); changed = true; }
                }
            }
            if (changed) {
                heldInputLo.store(lo, std::memory_order_release);
                heldInputHi.store(hi, std::memory_order_release);
            }
        }

        const bool isEnabled = enabled.load();
        bool hasRouteTarget = (harmonyTargetSlot.load() >= 0 && harmonyOutput != nullptr);
        const bool routeChanged = (hasRouteTarget != prevHadRouteTarget);
        prevHadRouteTarget = hasRouteTarget;
        const bool disabledEdge = (!isEnabled && prevEnabled);
        prevEnabled = isEnabled;

        const bool doFlush = needsFlush.exchange(false) || routeChanged || disabledEdge;

        if (!isEnabled && !doFlush)
            return;

        outputScratch.clear();
        targetOutputScratch.clear();

        juce::MidiBuffer& destinationBuffer = hasRouteTarget ? targetOutputScratch : outputScratch;
        int* harmRef = hasRouteTarget ? routedRefCount : localRefCount;

        if (doFlush) {
            for (int note = 0; note < 128; ++note) {
                if (localRefCount[note] > 0)
                    outputScratch.addEvent(juce::MidiMessage::noteOff(1, note), 0);
                if (routedRefCount[note] > 0) {
                    if (harmonyOutput != nullptr)
                        targetOutputScratch.addEvent(juce::MidiMessage::noteOff(1, note), 0);
                    outputScratch.addEvent(juce::MidiMessage::noteOff(1, note), 0);
                }
            }
            std::fill(std::begin(localRefCount), std::end(localRefCount), 0);
            std::fill(std::begin(routedRefCount), std::end(routedRefCount), 0);
            std::fill(std::begin(activeGenCount), std::end(activeGenCount), 0);
            std::fill(std::begin(activeOrigLocal), std::end(activeOrigLocal), false);
            std::fill(std::begin(activeOrigLocalNote), std::end(activeOrigLocalNote), (int8_t)-1);
        }

        if (!isEnabled) {
            for (const auto meta : midi)
                outputScratch.addEvent(meta.getMessage(), meta.samplePosition);
            if (harmonyOutput != nullptr)
                harmonyOutput->addEvents(targetOutputScratch, 0, -1, 0);
            midi.swapWith(outputScratch);
            return;
        }

        const int curMode = mode.load();
        const int up = octavesUp.load();
        const int down = octavesDown.load();
        const int africa = africaMode.load();
        const int sRoot = scaleRoot.load();
        const int sType = scaleType.load();
        const int v1 = voice1Spec.load();
        const int v2 = voice2Spec.load();
        const bool muteOrig = muteOriginal.load();
        const bool passUnmapped = unmappedPassThrough.load();

        auto addLocalNote = [&](int genNote, int vel, int pos) {
            if (genNote >= 0 && genNote < 128) {
                if (localRefCount[genNote] == 0)
                    outputScratch.addEvent(juce::MidiMessage::noteOn(1, genNote, (juce::uint8)vel), pos);
                localRefCount[genNote]++;
            }
        };

        auto addHarmonyNote = [&](int genNote, int vel, int pos) {
            if (genNote >= 0 && genNote < 128) {
                if (harmRef[genNote] == 0)
                    destinationBuffer.addEvent(juce::MidiMessage::noteOn(1, genNote, (juce::uint8)vel), pos);
                harmRef[genNote]++;
            }
        };

        auto releaseLocalNote = [&](int genNote, int pos) {
            if (genNote >= 0 && genNote < 128 && localRefCount[genNote] > 0) {
                localRefCount[genNote]--;
                if (localRefCount[genNote] == 0)
                    outputScratch.addEvent(juce::MidiMessage::noteOff(1, genNote), pos);
            }
        };

        auto releaseHarmonyNote = [&](int genNote, int pos) {
            if (genNote >= 0 && genNote < 128 && harmRef[genNote] > 0) {
                harmRef[genNote]--;
                if (harmRef[genNote] == 0)
                    destinationBuffer.addEvent(juce::MidiMessage::noteOff(1, genNote), pos);
            }
        };

        auto emitRecordedForNote = [&](int srcNote, int genNote, int vel, int pos) {
            if (genNote < 0 || genNote > 127)
                return;
            int& cnt = activeGenCount[srcNote];
            if (cnt < kMaxVoicesPerTrigger) {
                activeGenNotes[srcNote][cnt++] = (int8_t)genNote;
                addHarmonyNote(genNote, vel, pos);
            }
        };

        for (const auto meta : midi) {
            const auto msg = meta.getMessage();
            const int pos = meta.samplePosition;

            if (msg.isNoteOn() && msg.getVelocity() > 0) {
                const int note = msg.getNoteNumber();
                const int vel = msg.getVelocity();

                if (note < 0 || note >= 128) {
                    outputScratch.addEvent(msg, pos);
                    continue;
                }

                // If re-triggered without an intervening NoteOff, release previous voices cleanly
                if (activeOrigLocal[note] && activeOrigLocalNote[note] >= 0) {
                    releaseLocalNote((int)activeOrigLocalNote[note], pos);
                    activeOrigLocal[note] = false;
                    activeOrigLocalNote[note] = -1;
                }
                for (int i = 0; i < activeGenCount[note]; ++i)
                    releaseHarmonyNote((int)activeGenNotes[note][i], pos);
                activeGenCount[note] = 0;

                if (curMode == ModeChordTrigger) {
                    const uint64_t lo = chordLo[(size_t)note].load(std::memory_order_acquire);
                    const uint64_t hi = chordHi[(size_t)note].load(std::memory_order_acquire);
                    if (lo != 0 || hi != 0) {
                        for (int n = 0; n < 64; ++n)
                            if (lo & (1ULL << n)) emitRecordedForNote(note, n, vel, pos);
                        for (int n = 0; n < 64; ++n)
                            if (hi & (1ULL << n)) emitRecordedForNote(note, 64 + n, vel, pos);
                    } else if (passUnmapped) {
                        addLocalNote(note, vel, pos);
                        activeOrigLocal[note] = true;
                        activeOrigLocalNote[note] = (int8_t)note;
                    }
                } else if (curMode == ModeScaleHarmony) {
                    if (!muteOrig) {
                        addLocalNote(note, vel, pos);
                        activeOrigLocal[note] = true;
                        activeOrigLocalNote[note] = (int8_t)note;
                    }
                    const int h1 = computeHarmonyNote(note, sRoot, sType, v1, transposeSemis);
                    const int h2 = computeHarmonyNote(note, sRoot, sType, v2, transposeSemis);
                    if (h1 >= 0) emitRecordedForNote(note, h1, vel, pos);
                    if (h2 >= 0 && h2 != h1) emitRecordedForNote(note, h2, vel, pos);
                } else {
                    // ModeOctaver (includes legacy africaMode 1..3 for backwards compatibility)
                    if (africa != 3) {
                        addLocalNote(note, vel, pos);
                        activeOrigLocal[note] = true;
                        activeOrigLocalNote[note] = (int8_t)note;
                    }

                    if (africa == 1) {
                        emitRecordedForNote(note, note - 5, vel, pos);
                    } else if (africa == 2) {
                        static constexpr int8_t offsets[12] = { -3, -3, -4, -4, -4, -3, -3, -3, -4, -4, -3, -3 };
                        const int pc = (((note - transposeSemis) % 12) + 12) % 12;
                        emitRecordedForNote(note, note + offsets[pc], vel, pos);
                    } else if (africa == 3) {
                        const int transposed = note - 1;
                        const bool isPart1 = (note >= 48);
                        if (isPart1) {
                            addLocalNote(transposed, vel, pos);
                            activeOrigLocal[note] = true;
                            activeOrigLocalNote[note] = (int8_t)juce::jlimit(0, 127, transposed);
                            emitRecordedForNote(note, transposed - 5, vel, pos);
                        } else {
                            addLocalNote(transposed + 36, vel, pos);
                            activeOrigLocal[note] = true;
                            activeOrigLocalNote[note] = (int8_t)juce::jlimit(0, 127, transposed + 36);
                            emitRecordedForNote(note, transposed - 5 + 36, vel, pos);
                        }
                    } else {
                        for (int oct = 1; oct <= up; ++oct)
                            emitRecordedForNote(note, note + oct * 12, vel, pos);
                        for (int oct = 1; oct <= down; ++oct)
                            emitRecordedForNote(note, note - oct * 12, vel, pos);
                    }
                }
            } else if (msg.isNoteOff() || (msg.isNoteOn() && msg.getVelocity() == 0)) {
                const int note = msg.getNoteNumber();

                if (note < 0 || note >= 128) {
                    outputScratch.addEvent(msg, pos);
                    continue;
                }

                if (activeOrigLocal[note] && activeOrigLocalNote[note] >= 0) {
                    releaseLocalNote((int)activeOrigLocalNote[note], pos);
                    activeOrigLocal[note] = false;
                    activeOrigLocalNote[note] = -1;
                }
                for (int i = 0; i < activeGenCount[note]; ++i)
                    releaseHarmonyNote((int)activeGenNotes[note][i], pos);
                activeGenCount[note] = 0;
            } else {
                outputScratch.addEvent(msg, pos);
            }
        }

        if (harmonyOutput != nullptr)
            harmonyOutput->addEvents(targetOutputScratch, 0, -1, 0);
        midi.swapWith(outputScratch);
    }

    // Parameters — atomic, safe to write from message thread
    std::atomic<bool> enabled{false};
    std::atomic<int>  mode{ModeOctaver};
    std::atomic<int>  octavesUp{1};
    std::atomic<int>  octavesDown{0};
    std::atomic<int>  africaMode{0}; // legacy field, preserved for old song compatibility
    std::atomic<int>  harmonyTargetSlot{-1}; // -1 = local VST, >=0 = route voices to slot

    // Scale Harmony parameters
    std::atomic<int>  scaleRoot{9}; // 9 = A (default)
    std::atomic<int>  scaleType{ScaleMajor};
    std::atomic<int>  voice1Spec{-2}; // -2 = 3rd below in scale
    std::atomic<int>  voice2Spec{0};  // 0 = Off
    std::atomic<bool> muteOriginal{false};

    // Chord Trigger parameters
    std::atomic<bool> unmappedPassThrough{true};
    std::atomic<uint32_t> chordMapRevision{0};

    // Set this from the message thread whenever you change mode, enable, or want a panic.
    std::atomic<bool> needsFlush{false};

private:
    int localRefCount[128];
    int routedRefCount[128];
    int8_t activeGenNotes[128][kMaxVoicesPerTrigger] = {};
    int activeGenCount[128] = {};
    bool activeOrigLocal[128] = {};
    int8_t activeOrigLocalNote[128] = {};

    std::array<std::atomic<uint64_t>, 128> chordLo;
    std::array<std::atomic<uint64_t>, 128> chordHi;

    std::atomic<uint64_t> heldInputLo{0};
    std::atomic<uint64_t> heldInputHi{0};
    std::atomic<int> lastInputNote{-1};

    bool prevHadRouteTarget = false;
    bool prevEnabled = false;
    juce::MidiBuffer outputScratch;
    juce::MidiBuffer targetOutputScratch;
};
