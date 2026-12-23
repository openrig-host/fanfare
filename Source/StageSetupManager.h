#pragma once

#include <JuceHeader.h>
#include <atomic>
#include <cmath>
#include <vector>

#include "FanfareConstants.h"

namespace Fanfare {

enum class VelocityCurve : int {
    Linear = 0,
    Soft   = 1, // Concave boost for stiff/heavy weighted boards
    Hard   = 2, // Convex tame for light/mushy synth-action boards
    Max    = 3  // Fixed full velocity (127)
};

inline juce::String velocityCurveToString(VelocityCurve curve) {
    switch (curve) {
        case VelocityCurve::Soft: return "soft";
        case VelocityCurve::Hard: return "hard";
        case VelocityCurve::Max:  return "max";
        case VelocityCurve::Linear:
        default:                  return "linear";
    }
}

inline VelocityCurve velocityCurveFromInt(int value) noexcept {
    switch (value) {
        case 1:  return VelocityCurve::Soft;
        case 2:  return VelocityCurve::Hard;
        case 3:  return VelocityCurve::Max;
        default: return VelocityCurve::Linear;
    }
}

inline VelocityCurve velocityCurveFromVar(const juce::var& v) {
    if (v.isInt() || v.isInt64() || v.isDouble())
        return velocityCurveFromInt((int)v);
    const auto s = v.toString().trim().toLowerCase();
    if (s == "soft") return VelocityCurve::Soft;
    if (s == "hard") return VelocityCurve::Hard;
    if (s == "max")  return VelocityCurve::Max;
    return VelocityCurve::Linear;
}

// Shapes a Note-On velocity (1..127). Preserves 0 (Note-Off) untouched and
// guarantees any non-zero input maps to 1..127 so Note-Ons never drop to Note-Off.
inline int applyVelocityCurve(int velocity, VelocityCurve curve) noexcept {
    if (velocity <= 0)
        return 0;
    const int clamped = juce::jlimit(1, 127, velocity);
    switch (curve) {
        case VelocityCurve::Linear:
            return clamped;
        case VelocityCurve::Soft: {
            const float x = (float)clamped / 127.0f;
            const float y = std::pow(x, 0.60f);
            return juce::jlimit(1, 127, (int)std::lround(y * 127.0f));
        }
        case VelocityCurve::Hard: {
            const float x = (float)clamped / 127.0f;
            const float y = std::pow(x, 1.65f);
            return juce::jlimit(1, 127, (int)std::lround(y * 127.0f));
        }
        case VelocityCurve::Max:
            return 127;
        default:
            return clamped;
    }
}

struct MidiCcRemap {
    int srcCC = -1;
    int dstCC = -1;
};

struct DeviceAliasBinding {
    juce::String aliasName;
    juce::String physicalDeviceName; // empty = unassigned
    int forceChannel = 0;            // 0 = keep original, 1..16 = force channel
    int transposeSemis = 0;          // -24..+24
    VelocityCurve velocityCurve = VelocityCurve::Linear;
    bool invertSustain = false;
    std::vector<MidiCcRemap> ccRemaps;
};

struct AudioSetupSnapshot {
    bool includeAudio = false;
    juce::String deviceTypeName;           // e.g. "ASIO", "Windows Audio"
    juce::String outputDeviceName;         // e.g. "Yamaha Steinberg USB ASIO"
    juce::String inputDeviceName;
    double sampleRate = 48000.0;
    int bufferSize = 128;
    juce::String inputChannelsBitString;
    juce::String outputChannelsBitString;
    int fohOutputOffset = 0;
    int iemOutputOffset = 2;
};

struct StageSetupProfile {
    juce::String id;
    juce::String name;
    juce::String description;
    juce::String artworkKey = "single_board"; // single_board | dual_rig | rack_interface | home_studio
    juce::String controllerProfileName;
    std::vector<DeviceAliasBinding> bindings;
    AudioSetupSnapshot audio;
};

// Manages named Stage Setups (MIDI device aliases for keyboards & controllers,
// per-device MIDI conditioning, and optional Audio/ASIO + FOH/IEM routing).
// Persisted independently of songs in %APPDATA%/Fanfare/settings/stage_setups.json.
class StageSetupManager : public juce::ChangeBroadcaster {
public:
    static constexpr const char* kAliasPrefix = "@";

    static StageSetupManager& getInstance() {
        static StageSetupManager instance;
        return instance;
    }

    static juce::File settingsFile() {
        return FanfareConstants::getAppDirectory()
            .getChildFile("settings")
            .getChildFile("stage_setups.json");
    }

    static juce::String toAliasToken(const juce::String& aliasName) {
        if (aliasName.startsWith(kAliasPrefix))
            return aliasName;
        return juce::String(kAliasPrefix) + aliasName;
    }

    static juce::String stripAliasPrefix(const juce::String& s) {
        return s.startsWith(kAliasPrefix) ? s.substring(1) : s;
    }

    // --- Queries ---
    juce::StringArray getGlobalAliasNames() const {
        const juce::SpinLock::ScopedLockType sl(lock);
        return globalAliases;
    }

    std::vector<StageSetupProfile> getAllSetups() const {
        const juce::SpinLock::ScopedLockType sl(lock);
        return setups;
    }

    juce::String getActiveSetupId() const {
        const juce::SpinLock::ScopedLockType sl(lock);
        return activeSetupId;
    }

    StageSetupProfile getActiveSetup() const {
        const juce::SpinLock::ScopedLockType sl(lock);
        for (const auto& s : setups)
            if (s.id == activeSetupId)
                return s;
        return setups.empty() ? StageSetupProfile{} : setups.front();
    }

    juce::String getActiveSetupName() const {
        const juce::SpinLock::ScopedLockType sl(lock);
        for (const auto& s : setups)
            if (s.id == activeSetupId)
                return s.name;
        return "Default Setup";
    }

    // Resolves a strip's stored MIDI input name.
    // - If `nameOrAlias` matches a global alias (with or without leading '@'),
    //   returns the physical device name mapped in the active Stage Setup
    //   (empty if that alias is unassigned in the active setup).
    // - Otherwise returns { nameOrAlias } unchanged for 100% backwards compatibility.
    juce::StringArray resolveDeviceName(const juce::String& nameOrAlias) const {
        const juce::SpinLock::ScopedLockType sl(lock);
        const bool explicitAlias = nameOrAlias.startsWith(kAliasPrefix);
        const juce::String clean = stripAliasPrefix(nameOrAlias);

        bool isKnownAlias = false;
        for (const auto& a : globalAliases) {
            if (a.equalsIgnoreCase(clean)) {
                isKnownAlias = true;
                break;
            }
        }
        if (!isKnownAlias && !explicitAlias)
            return { nameOrAlias };

        for (const auto& s : setups) {
            if (s.id == activeSetupId) {
                for (const auto& b : s.bindings) {
                    if (b.aliasName.equalsIgnoreCase(clean)) {
                        if (b.physicalDeviceName.isNotEmpty())
                            return { b.physicalDeviceName };
                        return {};
                    }
                }
                break;
            }
        }
        return {};
    }

    // Resolves a display label for a strip's MIDI input token (e.g. "@Main Keys -> Yamaha CK88").
    juce::String describeAliasMapping(const juce::String& aliasName) const {
        const auto resolved = resolveDeviceName(toAliasToken(aliasName));
        if (resolved.isEmpty())
            return aliasName + "  (unassigned)";
        return aliasName + "  ->  " + resolved[0];
    }

    bool isAliasTokenOrKnown(const juce::String& nameOrAlias) const {
        if (nameOrAlias.startsWith(kAliasPrefix))
            return true;
        const juce::SpinLock::ScopedLockType sl(lock);
        for (const auto& a : globalAliases)
            if (a.equalsIgnoreCase(nameOrAlias))
                return true;
        return false;
    }

    bool isUnresolvedAlias(const juce::String& nameOrAlias) const {
        return isAliasTokenOrKnown(nameOrAlias) && resolveDeviceName(nameOrAlias).isEmpty();
    }

    void setLiveMonitorActive(bool active) {
        liveMonitorActive.store(active, std::memory_order_release);
    }

    // --- Mutations ---
    void setActiveSetupById(const juce::String& id) {
        {
            const juce::SpinLock::ScopedLockType sl(lock);
            bool found = false;
            for (const auto& s : setups)
                if (s.id == id) { found = true; break; }
            if (!found) return;
            activeSetupId = id;
            rebuildConditioningCacheLocked();
        }
        save();
        sendChangeMessage();
    }

    juce::String createSetup(const juce::String& name, const juce::String& duplicateFromId = {}) {
        StageSetupProfile p;
        p.id = juce::Uuid().toString();
        p.name = name.trim().isNotEmpty() ? name.trim() : "New Stage Setup";

        {
            const juce::SpinLock::ScopedLockType sl(lock);
            if (duplicateFromId.isNotEmpty()) {
                for (const auto& s : setups) {
                    if (s.id == duplicateFromId) {
                        p = s;
                        p.id = juce::Uuid().toString();
                        p.name = name.trim().isNotEmpty() ? name.trim() : (s.name + " (Copy)");
                        break;
                    }
                }
            } else {
                for (const auto& a : globalAliases) {
                    DeviceAliasBinding b;
                    b.aliasName = a;
                    p.bindings.push_back(std::move(b));
                }
            }
            setups.push_back(p);
            activeSetupId = p.id;
            rebuildConditioningCacheLocked();
        }
        save();
        sendChangeMessage();
        return p.id;
    }

    void updateSetup(const StageSetupProfile& updated) {
        {
            const juce::SpinLock::ScopedLockType sl(lock);
            for (auto& s : setups) {
                if (s.id == updated.id) {
                    s = updated;
                    ensureAllGlobalAliasesPresentLocked(s);
                    break;
                }
            }
            rebuildConditioningCacheLocked();
        }
        save();
        sendChangeMessage();
    }

    bool deleteSetup(const juce::String& id) {
        {
            const juce::SpinLock::ScopedLockType sl(lock);
            if (setups.size() <= 1)
                return false; // always keep at least 1 setup
            auto it = std::remove_if(setups.begin(), setups.end(),
                                     [&](const StageSetupProfile& s) { return s.id == id; });
            if (it == setups.end())
                return false;
            setups.erase(it, setups.end());
            if (activeSetupId == id)
                activeSetupId = setups.front().id;
            rebuildConditioningCacheLocked();
        }
        save();
        sendChangeMessage();
        return true;
    }

    bool addGlobalAlias(const juce::String& rawName) {
        const auto name = stripAliasPrefix(rawName).trim();
        if (name.isEmpty()) return false;
        {
            const juce::SpinLock::ScopedLockType sl(lock);
            for (const auto& a : globalAliases)
                if (a.equalsIgnoreCase(name)) return false;
            globalAliases.add(name);
            for (auto& s : setups)
                ensureAllGlobalAliasesPresentLocked(s);
        }
        save();
        sendChangeMessage();
        return true;
    }

    bool removeGlobalAlias(const juce::String& aliasName) {
        const auto clean = stripAliasPrefix(aliasName);
        {
            const juce::SpinLock::ScopedLockType sl(lock);
            int idx = -1;
            for (int i = 0; i < globalAliases.size(); ++i)
                if (globalAliases[i].equalsIgnoreCase(clean)) { idx = i; break; }
            if (idx < 0) return false;
            globalAliases.remove(idx);
            for (auto& s : setups) {
                s.bindings.erase(
                    std::remove_if(s.bindings.begin(), s.bindings.end(),
                                   [&](const DeviceAliasBinding& b) {
                                       return b.aliasName.equalsIgnoreCase(clean);
                                   }),
                    s.bindings.end());
            }
        }
        save();
        sendChangeMessage();
        return true;
    }

    // --- Live MIDI Learn & Conditioning (called on MIDI ingress thread) ---
    void armLearnForAlias(const juce::String& setupId, const juce::String& aliasName) {
        const juce::SpinLock::ScopedLockType sl(lock);
        learnSetupId = setupId;
        learnAliasName = stripAliasPrefix(aliasName);
        learnArmed.store(true, std::memory_order_release);
    }

    void cancelLearn() {
        learnArmed.store(false, std::memory_order_release);
        const juce::SpinLock::ScopedLockType sl(lock);
        learnSetupId.clear();
        learnAliasName.clear();
    }

    bool isLearnArmed() const {
        return learnArmed.load(std::memory_order_acquire);
    }

    juce::String getLearnAliasName() const {
        const juce::SpinLock::ScopedLockType sl(lock);
        return learnAliasName;
    }

    struct LiveMidiSnapshot {
        juce::String deviceName;
        juce::String summary;
        juce::int64 timestampMs = 0;
    };

    LiveMidiSnapshot getLastLiveMidi() const {
        const juce::SpinLock::ScopedLockType sl(monitorLock);
        return lastLiveMidi;
    }

    // Called from MainComponent::handleIncomingMidiMessage for every physical MIDI event.
    // Updates the live monitor (only when modal is open), completes click-to-Learn if armed,
    // and applies per-device conditioning using a flat pre-built cache + per-note transpose
    // tracking so NoteOffs never stick even if transpose changes mid-hold.
    juce::MidiMessage conditionIncomingMidi(const juce::String& physicalDeviceName,
                                            const juce::MidiMessage& in,
                                            bool* outDidCondition = nullptr) {
        if (outDidCondition != nullptr)
            *outDidCondition = false;

        // 1. Update live monitor ONLY when Stage Setups UI is open (zero allocs otherwise)
        if (liveMonitorActive.load(std::memory_order_acquire) &&
            !in.isActiveSense() && !in.isMidiClock()) {
            const juce::int64 now = juce::Time::currentTimeMillis();
            juce::String summary;
            if (in.isNoteOn() && in.getVelocity() > 0)
                summary = "Note On " + juce::MidiMessage::getMidiNoteName(in.getNoteNumber(), true, true, 3)
                        + " (vel " + juce::String(in.getVelocity()) + ", ch " + juce::String(in.getChannel()) + ")";
            else if (in.isNoteOff() || (in.isNoteOn() && in.getVelocity() == 0))
                summary = "Note Off " + juce::MidiMessage::getMidiNoteName(in.getNoteNumber(), true, true, 3);
            else if (in.isController())
                summary = "CC " + juce::String(in.getControllerNumber()) + " = "
                        + juce::String(in.getControllerValue()) + " (ch " + juce::String(in.getChannel()) + ")";
            else if (in.isPitchWheel())
                summary = "Pitch Bend (ch " + juce::String(in.getChannel()) + ")";
            else if (in.isProgramChange())
                summary = "Program Change " + juce::String(in.getProgramChangeNumber());

            if (summary.isNotEmpty()) {
                const juce::SpinLock::ScopedLockType msl(monitorLock);
                lastLiveMidi.deviceName = physicalDeviceName;
                lastLiveMidi.summary = summary;
                lastLiveMidi.timestampMs = now;
            }
        }

        // 2. If Learn is armed and we received a meaningful user gesture, bind it!
        if (learnArmed.load(std::memory_order_acquire) && physicalDeviceName.isNotEmpty() &&
            ((in.isNoteOn() && in.getVelocity() > 0) || in.isController() || in.isProgramChange())) {
            bool learned = false;
            {
                const juce::SpinLock::ScopedLockType sl(lock);
                if (learnArmed.exchange(false, std::memory_order_acq_rel)) {
                    for (auto& s : setups) {
                        if (s.id == learnSetupId) {
                            for (auto& b : s.bindings) {
                                if (b.aliasName.equalsIgnoreCase(learnAliasName)) {
                                    b.physicalDeviceName = physicalDeviceName;
                                    learned = true;
                                    break;
                                }
                            }
                            break;
                        }
                    }
                    learnSetupId.clear();
                    learnAliasName.clear();
                    if (learned)
                        rebuildConditioningCacheLocked();
                }
            }
            if (learned) {
                juce::MessageManager::callAsync([this] {
                    save();
                    sendChangeMessage();
                });
            }
        }

        // 3. Apply per-device conditioning from the flat pre-built cache (no vector copies)
        CachedConditioningEntry matched;
        bool hasConditioning = false;
        if (hasAnyActiveConditioning.load(std::memory_order_acquire)) {
            const juce::SpinLock::ScopedLockType csl(condCacheLock);
            for (int i = 0; i < condCacheCount; ++i) {
                if (condCache[(size_t)i].physicalDeviceName.equalsIgnoreCase(physicalDeviceName)) {
                    matched = condCache[(size_t)i];
                    hasConditioning = true;
                    break;
                }
            }
        }

        // Even if transpose was just turned off, check if a held note had an active transpose recorded!
        const bool isNoteOnMsg  = in.isNoteOn() && in.getVelocity() > 0;
        const bool isNoteOffMsg = in.isNoteOff() || (in.isNoteOn() && in.getVelocity() == 0);
        int8_t noteTransposeToUse = hasConditioning ? (int8_t)matched.transposeSemis : (int8_t)0;

        if (isNoteOnMsg || isNoteOffMsg) {
            const int rawNote = in.getNoteNumber();
            if (rawNote >= 0 && rawNote < 128) {
                const juce::SpinLock::ScopedLockType nsl(noteStateLock);
                const int devHash = std::abs(physicalDeviceName.hashCode()) % kNoteTrackBuckets;
                if (isNoteOnMsg) {
                    activeNoteTranspose[(size_t)devHash][(size_t)rawNote] = noteTransposeToUse;
                } else {
                    const int8_t prevTr = activeNoteTranspose[(size_t)devHash][(size_t)rawNote];
                    activeNoteTranspose[(size_t)devHash][(size_t)rawNote] = 0;
                    if (prevTr != 0) {
                        noteTransposeToUse = prevTr;
                        hasConditioning = true;
                    }
                }
            }
        }

        if (!hasConditioning)
            return in;

        if (outDidCondition != nullptr)
            *outDidCondition = true;

        juce::MidiMessage m = in;
        if (matched.forceChannel >= 1 && matched.forceChannel <= 16 && m.getChannel() > 0)
            m.setChannel(matched.forceChannel);

        if (noteTransposeToUse != 0 && (isNoteOnMsg || isNoteOffMsg)) {
            const int n = juce::jlimit(0, 127, m.getNoteNumber() + (int)noteTransposeToUse);
            m.setNoteNumber(n);
        }

        if (isNoteOnMsg && matched.velocityCurve != VelocityCurve::Linear) {
            const int shapedVel = applyVelocityCurve((int)m.getVelocity(), matched.velocityCurve);
            m = juce::MidiMessage::noteOn(juce::jmax(1, m.getChannel()),
                                          m.getNoteNumber(),
                                          (juce::uint8)shapedVel);
            m.setTimeStamp(in.getTimeStamp());
        }

        if (m.isController()) {
            int cc = m.getControllerNumber();
            int val = m.getControllerValue();
            if (matched.invertSustain && cc == 64)
                val = 127 - val;
            for (int r = 0; r < matched.ccRemapCount; ++r) {
                const auto& rm = matched.ccRemaps[(size_t)r];
                if (rm.srcCC >= 0 && rm.srcCC <= 127 &&
                    rm.dstCC >= 0 && rm.dstCC <= 127 &&
                    cc == rm.srcCC) {
                    cc = rm.dstCC;
                    break;
                }
            }
            m = juce::MidiMessage::controllerEvent(juce::jmax(1, m.getChannel()), cc, val);
            m.setTimeStamp(in.getTimeStamp());
        }

        return m;
    }

    // --- Persistence & Portability ---
    juce::var toJsonVar() const {
        const juce::SpinLock::ScopedLockType sl(lock);
        auto* root = new juce::DynamicObject();
        root->setProperty("version", 1);
        root->setProperty("activeSetupId", activeSetupId);

        juce::Array<juce::var> aliasArr;
        for (const auto& a : globalAliases)
            aliasArr.add(a);
        root->setProperty("globalAliases", aliasArr);

        juce::Array<juce::var> setupsArr;
        for (const auto& s : setups)
            setupsArr.add(profileToVar(s));
        root->setProperty("setups", setupsArr);
        return juce::var(root);
    }

    bool fromJsonVar(const juce::var& v) {
        if (!v.isObject())
            return false;

        juce::StringArray loadedAliases;
        if (auto* arr = v.getProperty("globalAliases", juce::var()).getArray()) {
            for (const auto& item : *arr) {
                const auto s = stripAliasPrefix(item.toString()).trim();
                if (s.isNotEmpty() && !loadedAliases.contains(s))
                    loadedAliases.add(s);
            }
        }
        if (loadedAliases.isEmpty())
            loadedAliases = defaultAliasNames();

        std::vector<StageSetupProfile> loadedSetups;
        if (auto* arr = v.getProperty("setups", juce::var()).getArray()) {
            for (const auto& item : *arr) {
                if (!item.isObject()) continue;
                StageSetupProfile p = varToProfile(item);
                if (p.id.isEmpty()) p.id = juce::Uuid().toString();
                if (p.name.isEmpty()) p.name = "Unnamed Setup";
                loadedSetups.push_back(std::move(p));
            }
        }
        if (loadedSetups.empty())
            return false;

        const juce::String loadedActive = v.getProperty("activeSetupId", juce::String()).toString();
        {
            const juce::SpinLock::ScopedLockType sl(lock);
            globalAliases = loadedAliases;
            setups = std::move(loadedSetups);
            for (auto& s : setups)
                ensureAllGlobalAliasesPresentLocked(s);
            activeSetupId = setups.front().id;
            for (const auto& s : setups)
                if (s.id == loadedActive) { activeSetupId = loadedActive; break; }
            rebuildConditioningCacheLocked();
        }
        return true;
    }

    void save() const {
        const auto f = settingsFile();
        f.getParentDirectory().createDirectory();
        f.replaceWithText(juce::JSON::toString(toJsonVar(), true));
    }

    void load() {
        const auto f = settingsFile();
        if (f.existsAsFile()) {
            const auto parsed = juce::JSON::parse(f.loadFileAsString());
            if (fromJsonVar(parsed))
                return;
        }
        seedDefaults();
    }

    bool exportToFile(const juce::File& target) const {
        return target.replaceWithText(juce::JSON::toString(toJsonVar(), true));
    }

    bool importFromFile(const juce::File& source) {
        if (!source.existsAsFile()) return false;
        const auto parsed = juce::JSON::parse(source.loadFileAsString());
        if (!fromJsonVar(parsed)) return false;
        save();
        sendChangeMessage();
        return true;
    }

private:
    StageSetupManager() {
        load();
    }

    static juce::StringArray defaultAliasNames() {
        return { "Main Keys", "Upper Keys", "Control Surface", "Pedals" };
    }

    void seedDefaults() {
        const juce::SpinLock::ScopedLockType sl(lock);
        globalAliases = defaultAliasNames();
        setups.clear();

        StageSetupProfile def;
        def.id = juce::Uuid().toString();
        def.name = "Default Stage Setup";
        def.description = "Assign your keyboards, fader controllers (like nanoKONTROL2 or Bluetooth), and audio interface here. Create additional setups to switch between bands or studio rigs in one click.";
        def.artworkKey = "single_board";
        ensureAllGlobalAliasesPresentLocked(def);
        setups.push_back(std::move(def));
        activeSetupId = setups.front().id;
        rebuildConditioningCacheLocked();
    }

    static constexpr int kMaxCachedCondEntries = 32;
    static constexpr int kMaxCachedCcRemaps    = 16;
    static constexpr int kNoteTrackBuckets     = 16;

    struct CachedConditioningEntry {
        juce::String physicalDeviceName;
        int forceChannel = 0;
        int transposeSemis = 0;
        VelocityCurve velocityCurve = VelocityCurve::Linear;
        bool invertSustain = false;
        int ccRemapCount = 0;
        std::array<MidiCcRemap, kMaxCachedCcRemaps> ccRemaps{};
    };

    void rebuildConditioningCacheLocked() {
        const juce::SpinLock::ScopedLockType csl(condCacheLock);
        condCacheCount = 0;
        for (const auto& s : setups) {
            if (s.id != activeSetupId)
                continue;
            for (const auto& b : s.bindings) {
                if (b.physicalDeviceName.isEmpty())
                    continue;
                if (b.forceChannel == 0 && b.transposeSemis == 0 &&
                    b.velocityCurve == VelocityCurve::Linear &&
                    !b.invertSustain && b.ccRemaps.empty())
                    continue;
                if (condCacheCount >= kMaxCachedCondEntries)
                    break;
                auto& entry = condCache[(size_t)condCacheCount++];
                entry.physicalDeviceName = b.physicalDeviceName;
                entry.forceChannel = b.forceChannel;
                entry.transposeSemis = b.transposeSemis;
                entry.velocityCurve = b.velocityCurve;
                entry.invertSustain = b.invertSustain;
                entry.ccRemapCount = juce::jmin((int)b.ccRemaps.size(), kMaxCachedCcRemaps);
                for (int r = 0; r < entry.ccRemapCount; ++r)
                    entry.ccRemaps[(size_t)r] = b.ccRemaps[(size_t)r];
            }
            break;
        }
        hasAnyActiveConditioning.store(condCacheCount > 0, std::memory_order_release);
    }

    void ensureAllGlobalAliasesPresentLocked(StageSetupProfile& s) const {
        for (const auto& a : globalAliases) {
            bool found = false;
            for (const auto& b : s.bindings) {
                if (b.aliasName.equalsIgnoreCase(a)) { found = true; break; }
            }
            if (!found) {
                DeviceAliasBinding b;
                b.aliasName = a;
                s.bindings.push_back(std::move(b));
            }
        }
    }

    static juce::var profileToVar(const StageSetupProfile& p) {
        auto* o = new juce::DynamicObject();
        o->setProperty("id", p.id);
        o->setProperty("name", p.name);
        o->setProperty("description", p.description);
        o->setProperty("artworkKey", p.artworkKey);
        o->setProperty("controllerProfileName", p.controllerProfileName);

        juce::Array<juce::var> bArr;
        for (const auto& b : p.bindings) {
            auto* bo = new juce::DynamicObject();
            bo->setProperty("aliasName", b.aliasName);
            bo->setProperty("physicalDeviceName", b.physicalDeviceName);
            bo->setProperty("forceChannel", b.forceChannel);
            bo->setProperty("transposeSemis", b.transposeSemis);
            bo->setProperty("velocityCurve", velocityCurveToString(b.velocityCurve));
            bo->setProperty("invertSustain", b.invertSustain);
            juce::Array<juce::var> rmArr;
            for (const auto& rm : b.ccRemaps) {
                auto* rmo = new juce::DynamicObject();
                rmo->setProperty("srcCC", rm.srcCC);
                rmo->setProperty("dstCC", rm.dstCC);
                rmArr.add(juce::var(rmo));
            }
            bo->setProperty("ccRemaps", rmArr);
            bArr.add(juce::var(bo));
        }
        o->setProperty("bindings", bArr);

        auto* ao = new juce::DynamicObject();
        ao->setProperty("includeAudio", p.audio.includeAudio);
        ao->setProperty("deviceTypeName", p.audio.deviceTypeName);
        ao->setProperty("outputDeviceName", p.audio.outputDeviceName);
        ao->setProperty("inputDeviceName", p.audio.inputDeviceName);
        ao->setProperty("sampleRate", p.audio.sampleRate);
        ao->setProperty("bufferSize", p.audio.bufferSize);
        ao->setProperty("inputChannelsBitString", p.audio.inputChannelsBitString);
        ao->setProperty("outputChannelsBitString", p.audio.outputChannelsBitString);
        ao->setProperty("fohOutputOffset", p.audio.fohOutputOffset);
        ao->setProperty("iemOutputOffset", p.audio.iemOutputOffset);
        o->setProperty("audio", juce::var(ao));

        return juce::var(o);
    }

    static StageSetupProfile varToProfile(const juce::var& v) {
        StageSetupProfile p;
        p.id = v.getProperty("id", juce::String()).toString();
        p.name = v.getProperty("name", juce::String()).toString();
        p.description = v.getProperty("description", juce::String()).toString();
        p.artworkKey = v.getProperty("artworkKey", "single_board").toString();
        p.controllerProfileName = v.getProperty("controllerProfileName", juce::String()).toString();

        if (auto* bArr = v.getProperty("bindings", juce::var()).getArray()) {
            for (const auto& bv : *bArr) {
                if (!bv.isObject()) continue;
                DeviceAliasBinding b;
                b.aliasName = stripAliasPrefix(bv.getProperty("aliasName", juce::String()).toString());
                b.physicalDeviceName = bv.getProperty("physicalDeviceName", juce::String()).toString();
                b.forceChannel = (int)bv.getProperty("forceChannel", 0);
                b.transposeSemis = (int)bv.getProperty("transposeSemis", 0);
                b.velocityCurve = velocityCurveFromVar(bv.getProperty("velocityCurve", "linear"));
                b.invertSustain = (bool)bv.getProperty("invertSustain", false);
                if (auto* rmArr = bv.getProperty("ccRemaps", juce::var()).getArray()) {
                    for (const auto& rmv : *rmArr) {
                        if (!rmv.isObject()) continue;
                        MidiCcRemap rm;
                        rm.srcCC = (int)rmv.getProperty("srcCC", -1);
                        rm.dstCC = (int)rmv.getProperty("dstCC", -1);
                        if (rm.srcCC >= 0 && rm.dstCC >= 0)
                            b.ccRemaps.push_back(rm);
                    }
                }
                if (b.aliasName.isNotEmpty())
                    p.bindings.push_back(std::move(b));
            }
        }

        if (auto av = v.getProperty("audio", juce::var()); av.isObject()) {
            p.audio.includeAudio = (bool)av.getProperty("includeAudio", false);
            p.audio.deviceTypeName = av.getProperty("deviceTypeName", juce::String()).toString();
            p.audio.outputDeviceName = av.getProperty("outputDeviceName", juce::String()).toString();
            p.audio.inputDeviceName = av.getProperty("inputDeviceName", juce::String()).toString();
            p.audio.sampleRate = (double)av.getProperty("sampleRate", 48000.0);
            p.audio.bufferSize = (int)av.getProperty("bufferSize", 128);
            p.audio.inputChannelsBitString = av.getProperty("inputChannelsBitString", juce::String()).toString();
            p.audio.outputChannelsBitString = av.getProperty("outputChannelsBitString", juce::String()).toString();
            p.audio.fohOutputOffset = (int)av.getProperty("fohOutputOffset", 0);
            p.audio.iemOutputOffset = (int)av.getProperty("iemOutputOffset", 2);
        }

        return p;
    }

    mutable juce::SpinLock lock;
    juce::StringArray globalAliases;
    std::vector<StageSetupProfile> setups;
    juce::String activeSetupId;

    std::atomic<bool> learnArmed{false};
    juce::String learnSetupId;
    juce::String learnAliasName;

    mutable juce::SpinLock monitorLock;
    LiveMidiSnapshot lastLiveMidi;
    std::atomic<bool> liveMonitorActive{false};

    mutable juce::SpinLock condCacheLock;
    std::array<CachedConditioningEntry, kMaxCachedCondEntries> condCache{};
    int condCacheCount = 0;
    std::atomic<bool> hasAnyActiveConditioning{false};

    mutable juce::SpinLock noteStateLock;
    std::array<std::array<int8_t, 128>, kNoteTrackBuckets> activeNoteTranspose{};
};

} // namespace Fanfare
