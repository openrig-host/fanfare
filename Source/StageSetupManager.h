#pragma once

#include <JuceHeader.h>
#include <atomic>
#include <vector>

#include "FanfareConstants.h"

namespace Fanfare {

struct MidiCcRemap {
    int srcCC = -1;
    int dstCC = -1;
};

struct DeviceAliasBinding {
    juce::String aliasName;
    juce::String physicalDeviceName; // empty = unassigned
    int forceChannel = 0;            // 0 = keep original, 1..16 = force channel
    int transposeSemis = 0;          // -24..+24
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

    // --- Mutations ---
    void setActiveSetupById(const juce::String& id) {
        {
            const juce::SpinLock::ScopedLockType sl(lock);
            bool found = false;
            for (const auto& s : setups)
                if (s.id == id) { found = true; break; }
            if (!found) return;
            activeSetupId = id;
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
    // Updates the live monitor, completes click-to-Learn if armed, and applies any
    // per-device conditioning (channel force, transpose, sustain invert, CC remaps).
    juce::MidiMessage conditionIncomingMidi(const juce::String& physicalDeviceName,
                                            const juce::MidiMessage& in) {
        // 1. Update live monitor (ignore active sensing / clock noise)
        if (!in.isActiveSense() && !in.isMidiClock()) {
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
                }
            }
            if (learned) {
                juce::MessageManager::callAsync([this] {
                    save();
                    sendChangeMessage();
                });
            }
        }

        // 3. Apply per-device conditioning from the active Stage Setup
        DeviceAliasBinding matched;
        bool hasConditioning = false;
        {
            const juce::SpinLock::ScopedLockType sl(lock);
            for (const auto& s : setups) {
                if (s.id == activeSetupId) {
                    for (const auto& b : s.bindings) {
                        if (b.physicalDeviceName.isNotEmpty() &&
                            b.physicalDeviceName.equalsIgnoreCase(physicalDeviceName)) {
                            if (b.forceChannel > 0 || b.transposeSemis != 0 ||
                                b.invertSustain || !b.ccRemaps.empty()) {
                                matched = b;
                                hasConditioning = true;
                            }
                            break;
                        }
                    }
                    break;
                }
            }
        }

        if (!hasConditioning)
            return in;

        juce::MidiMessage m = in;
        if (matched.forceChannel >= 1 && matched.forceChannel <= 16 && m.getChannel() > 0)
            m.setChannel(matched.forceChannel);

        if (matched.transposeSemis != 0 && (m.isNoteOn() || m.isNoteOff())) {
            const int n = juce::jlimit(0, 127, m.getNoteNumber() + matched.transposeSemis);
            m.setNoteNumber(n);
        }

        if (m.isController()) {
            int cc = m.getControllerNumber();
            int val = m.getControllerValue();
            if (matched.invertSustain && cc == 64)
                val = 127 - val;
            for (const auto& rm : matched.ccRemaps) {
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
};

} // namespace Fanfare
