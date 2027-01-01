#pragma once

#include <JuceHeader.h>
#include <atomic>
#include <algorithm>
#include <cstdint>
#include <optional>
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

enum class MissingMidiRole { legacyAllInputs, mainKeys, unassigned };

struct DeviceAliasBinding {
    juce::String aliasName;
    juce::String physicalDeviceName; // empty = unassigned
    int forceChannel = 0;            // 0 = keep original, 1..16 = force channel
    int transposeSemis = 0;          // -24..+24
    VelocityCurve velocityCurve = VelocityCurve::Linear;
    bool invertSustain = false;
    std::vector<MidiCcRemap> ccRemaps;
    MissingMidiRole missing = MissingMidiRole::legacyAllInputs;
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

enum class StageControl { foh, iem, mute, click, backingPlayPause };
enum class StageGesture { cc, note };

struct StageAction {
    StageControl action;
    const char* id;
    const char* label;
    const char* group;
    bool needsStrip;
    bool continuous;
    bool allowsFollow;
};

inline constexpr StageAction stageActions[] {
    {StageControl::foh, "mixer.foh", "FOH level", "Mixer", true, true, false},
    {StageControl::iem, "mixer.iem", "IEM level", "Mixer", true, true, false},
    {StageControl::mute, "mixer.mute", "Mute", "Mixer", true, false, false},
    {StageControl::click, "click.toggle", "Start / stop", "Click", false, false, true},
    {StageControl::backingPlayPause, "backing.playPause", "Play / pause", "Backing Track", true, false, false},
};

inline constexpr const StageAction& stageAction(StageControl action) {
    return stageActions[static_cast<size_t>(action)];
}
enum class StageControlEdge { none, press, release };

struct StageControlBinding {
    StageControl action = StageControl::foh;
    int strip = -1;
    juce::String role;
    int cc = -1;
    int channel = 0;
    bool follow = false;
    StageGesture gesture = StageGesture::cc;
    bool disabled = false;
    bool rawInput = true;
    bool songScoped = false; // resolved at runtime

    bool targets(const StageControlBinding& other) const {
        return action == other.action && strip == other.strip;
    }
};

struct StageSetupProfile {
    juce::String id;
    juce::String name;
    juce::String description;
    juce::String artworkKey = "single_board"; // single_board | dual_rig | rack_interface | home_studio
    juce::String controllerProfileName;
    std::vector<DeviceAliasBinding> bindings;
    std::vector<StageControlBinding> controls;
    juce::var legacyRoomEffects;
    AudioSetupSnapshot audio;
};

// Manages named Stage Setups (MIDI device aliases for keyboards & controllers,
// per-device MIDI conditioning, and optional Audio/ASIO + FOH/IEM routing).
// Persisted independently of songs in %APPDATA%/Fanfare/settings/stage_setups.json.
class StageSetupManager : public juce::ChangeBroadcaster {
public:
    static constexpr const char* kAliasPrefix = "@";

    static StageSetupManager& getInstance() {
        static StageSetupManager instance(settingsFile());
        return instance;
    }

    explicit StageSetupManager(juce::File store) : settingsPath(std::move(store)) {
        load();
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

    std::optional<StageControlBinding> getControl(StageControl action, int strip) const {
        const juce::SpinLock::ScopedLockType sl(lock);
        for (const auto& setup : setups)
            if (setup.id == activeSetupId)
                for (const auto& binding : setup.controls)
                    if (binding.action == action && binding.strip == strip)
                        return binding;
        return std::nullopt;
    }

    std::vector<StageControlBinding> getSongControlOverrides() const {
        const juce::SpinLock::ScopedLockType sl(lock);
        return songControls;
    }

    std::uint64_t getSongControlGeneration() const noexcept { return songControlGeneration.load(); }

    bool isControlSourceAvailable(const juce::String& source) const {
        const juce::SpinLock::ScopedLockType guard(lock);
        return hasSingleEnabledSource(source);
    }

    int countEnabledSourceMatches(const juce::String& source) const {
        const juce::SpinLock::ScopedLockType guard(lock);
        if (source.isEmpty())
            return 0;
        return static_cast<int>(std::count_if(enabledSources.begin(), enabledSources.end(),
            [&](const auto& item) { return item.equalsIgnoreCase(source); }));
    }

    bool didLastSaveFail() const noexcept {
        return lastSaveWriteFailed.load(std::memory_order_acquire);
    }

    uint8_t getSongSuppressMaskForStrip(int strip) const {
        const juce::SpinLock::ScopedLockType sl(lock);
        const auto setup = std::find_if(setups.begin(), setups.end(),
            [&](const auto& item) { return item.id == activeSetupId; });
        uint8_t mask = 0;
        for (const auto& b : songControls) {
            if (b.strip != strip)
                continue;
            // Explicitly muted song controls always suppress legacy CCs.
            // Active song overrides only suppress legacy CCs when their role
            // resolves to a uniquely-enabled device in the active setup, so
            // switching to a rig where that role is unassigned does not leave
            // the strip silently dead.
            bool shouldSuppress = b.disabled;
            if (!shouldSuppress && setup != setups.end()) {
                const auto source = physicalDeviceForRole(*setup, b.role);
                shouldSuppress = source.isNotEmpty() && hasSingleEnabledSource(source);
            }
            if (!shouldSuppress)
                continue;
            if (b.action == StageControl::foh) mask |= 1u;
            else if (b.action == StageControl::iem) mask |= 2u;
            else if (b.action == StageControl::mute) mask |= 4u;
        }
        return mask;
    }

    bool hasControlCollision(StageControl action, int strip, bool songScoped) const {
        const juce::SpinLock::ScopedLockType sl(lock);
        const auto setup = std::find_if(setups.begin(), setups.end(),
            [&](const auto& item) { return item.id == activeSetupId; });
        if (setup == setups.end())
            return false;
        const auto effective = buildEffectiveBindingsLocked(*setup, setup->controls, songControls);
        const StageControlBinding* self = nullptr;
        for (const auto& e : effective) {
            if (e.action == action && e.strip == strip && e.songScoped == songScoped) {
                self = &e;
                break;
            }
        }
        if (self == nullptr)
            return false;
        for (const auto& other : effective) {
            if (&other == self)
                continue;
            if (overlaps(*setup, *self, other))
                return true;
        }
        return false;
    }

    void setEnabledMidiSources(juce::StringArray sources) {
        bool changed = false;
        {
            const juce::SpinLock::ScopedLockType guard(lock);
            if (enabledSources == sources)
                return;
            enabledSources = std::move(sources);
            changed = true;
            {
                const juce::SpinLock::ScopedLockType csl(controlLock);
                for (auto& held : heldNotes) {
                    if (held.note >= 0 && held.source.isNotEmpty()
                        && !enabledSources.contains(held.source, true))
                        held = {};
                }
            }
            rebuildControlCacheLocked();
        }
        if (changed)
            sendChangeMessage();
    }

    void retireHeldNotesForDisconnectedEndpoints(const juce::StringArray& activeEndpoints) {
        const juce::SpinLock::ScopedLockType guard(controlLock);
        for (auto& held : heldNotes) {
            if (held.note >= 0 && !activeEndpoints.contains(held.endpoint, true))
                held = {};
        }
    }

    void consumeLearnedNote(const juce::String& device, int channel, int note,
                            const juce::String& sourceName = {}) {
        const juce::SpinLock::ScopedLockType guard(controlLock);
        if (findHeldNote(device, channel, note) != heldNotes.end())
            return;
        if (auto free = findFreeNote(); free != heldNotes.end())
            *free = {sourceName.isNotEmpty() ? sourceName : device, device, channel, note};
    }

    bool suppressLegacyBackingPlayPause(int strip) const {
        const juce::SpinLock::ScopedLockType sl(lock);
        return std::any_of(songControls.begin(), songControls.end(), [&](const auto& binding) {
            return binding.action == StageControl::backingPlayPause && binding.strip == strip;
        });
    }

    juce::var exportSongControls() const { return controlsToVar(getSongControlOverrides()); }

    void loadSongControls(const juce::var& value) {
        {
            const juce::SpinLock::ScopedLockType sl(lock);
            songControls = controlsFromVar(value, true);
            ++songControlGeneration;
            rebuildControlCacheLocked();
        }
        sendChangeMessage();
    }

    void clearSongControlsForStrip(int strip) {
        {
            const juce::SpinLock::ScopedLockType sl(lock);
            const auto before = songControls.size();
            songControls.erase(std::remove_if(songControls.begin(), songControls.end(),
                [strip](const auto& binding) { return binding.strip == strip; }),
                songControls.end());
            if (songControls.size() == before)
                return;
            ++songControlGeneration;
            rebuildControlCacheLocked();
        }
        sendChangeMessage();
    }

    // A negative number without the disabled flag removes the song exception.
    bool setSongControl(const juce::String& setupId, const StageControlBinding& binding) {
        return changeControl(setupId, binding, true);
    }

    bool setControl(const juce::String& setupId, const StageControlBinding& binding) {
        return changeControl(setupId, binding, false);
    }

    template <typename Apply>
    bool dispatchControl(const juce::String& source, const juce::MidiMessage& raw,
                         const juce::MidiMessage& conditioned, Apply&& apply) {
        if (!hasStageControls.load(std::memory_order_acquire) || source.isEmpty())
            return false;
        std::optional<StageControlBinding> matched;
        auto edge = StageControlEdge::none;
        int value = 0;
        {
            const juce::SpinLock::ScopedLockType guard(controlLock);
            for (auto& entry : controlCache) {
                const auto& binding = entry.binding;
                const auto& input = binding.rawInput ? raw : conditioned;
                const int channel = input.getChannel();
                if (!input.isController() || channel < 1 || channel > 16
                    || !matches(entry, source, channel, input.getControllerNumber(), StageGesture::cc))
                    continue;
                value = input.getControllerValue();
                if (!stageAction(binding.action).continuous) {
                    // The identity of a held switch follows its raw channel even if a rule
                    // combines two channels into one conditioned channel.
                    auto& pressed = entry.pressed[static_cast<size_t>(raw.getChannel() - 1)];
                    if (!pressed && value >= 64) {
                        pressed = true;
                        edge = StageControlEdge::press;
                    } else if (pressed && value <= 48) {
                        pressed = false;
                        edge = StageControlEdge::release;
                    }
                }
                matched = binding;
                break;
            }
        }
        return matched && apply(*matched, value, edge);
    }

    template <typename Apply>
    bool dispatchNote(const juce::String& source, const juce::String& endpoint,
                      const juce::MidiMessage& raw, const juce::MidiMessage& conditioned, Apply&& apply) {
        if (source.isEmpty() || !raw.isNoteOnOrOff())
            return false;
        const auto channel = raw.getChannel();
        const auto note = raw.getNoteNumber();
        std::optional<StageControlBinding> matched;
        {
            const juce::SpinLock::ScopedLockType guard(controlLock);
            const auto held = findHeldNote(endpoint, channel, note);
            if (held != heldNotes.end()) {
                if (raw.isNoteOff())
                    *held = {};
                return true;
            }
            if (!raw.isNoteOn())
                return false;
            const auto free = findFreeNote();
            if (free == heldNotes.end())
                return false;
            for (const auto& entry : controlCache) {
                const auto& input = entry.binding.rawInput ? raw : conditioned;
                if (!input.isNoteOn() ||
                    !matches(entry, source, input.getChannel(), input.getNoteNumber(), StageGesture::note))
                    continue;
                *free = {source, endpoint, channel, note};
                matched = entry.binding;
                break;
            }
        }
        if (!matched)
            return false;
        if (apply(*matched, 127, StageControlEdge::press))
            return true;
        const juce::SpinLock::ScopedLockType guard(controlLock);
        const auto held = findHeldNote(endpoint, channel, note);
        if (held != heldNotes.end())
            *held = {};
        return false;
    }

    bool hasClickControl() const noexcept { return stageClickConfigured.load(std::memory_order_acquire); }

    struct InputRoute {
        juce::String device;
        bool legacyAllInputs = false;
    };

    InputRoute resolveInputRoute(const juce::String& nameOrAlias,
                                 const juce::StringArray& enabledDevices) const {
        const juce::SpinLock::ScopedLockType sl(lock);
        const auto role = stripAliasPrefix(nameOrAlias);
        if (!nameOrAlias.startsWith(kAliasPrefix) && !globalAliases.contains(role, true))
            return {nameOrAlias, false};
        for (const auto& setup : setups) {
            if (setup.id != activeSetupId)
                continue;

            const DeviceAliasBinding* main = nullptr;
            const DeviceAliasBinding* target = nullptr;
            for (const auto& binding : setup.bindings) {
                if (binding.aliasName.equalsIgnoreCase(role))
                    target = &binding;
                if (binding.aliasName.equalsIgnoreCase("Main Keys"))
                    main = &binding;
            }
            if (target == nullptr)
                return {{}, true};
            if (target->physicalDeviceName.isNotEmpty()
                && std::count_if(enabledDevices.begin(), enabledDevices.end(), [&](const auto& name) {
                    return name.equalsIgnoreCase(target->physicalDeviceName);
                }) == 1)
                return {target->physicalDeviceName, false};
            if (target->missing == MissingMidiRole::mainKeys && main != nullptr
                && main->physicalDeviceName.isNotEmpty()
                && std::count_if(enabledDevices.begin(), enabledDevices.end(), [&](const auto& name) {
                    return name.equalsIgnoreCase(main->physicalDeviceName);
                }) == 1)
                return {main->physicalDeviceName, false};
            return {{}, target->missing == MissingMidiRole::legacyAllInputs
                         && target->physicalDeviceName.isEmpty()};
        }
        return {{}, true};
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
                    b.missing = MissingMidiRole::unassigned;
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
                    auto controls = s.controls;
                    s = updated;
                    s.controls = std::move(controls);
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
            for (auto& s : setups) {
                DeviceAliasBinding binding;
                binding.aliasName = name;
                binding.missing = MissingMidiRole::unassigned;
                s.bindings.push_back(std::move(binding));
            }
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
            rebuildConditioningCacheLocked();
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

    bool save() const {
        const bool ok = writeSettings(toJsonVar());
        lastSaveWriteFailed.store(!ok, std::memory_order_release);
        return ok;
    }

    void load() {
        const auto& f = settingsPath;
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

    bool exportSetupToFile(const juce::String& setupId, const juce::File& target) const {
        juce::var profile;
        {
            const juce::SpinLock::ScopedLockType sl(lock);
            const auto setup = std::find_if(setups.begin(), setups.end(),
                [&](const auto& item) { return item.id == setupId; });
            if (setup == setups.end())
                return false;
            profile = profileToVar(*setup);
        }
        auto root = std::make_unique<juce::DynamicObject>();
        root->setProperty("format", "fanfare-stage-setup");
        root->setProperty("version", 1);
        root->setProperty("setup", profile);
        return target.replaceWithText(juce::JSON::toString(juce::var(root.release()), true));
    }

    // Import one portable profile as a new setup. The destination's active ID
    // and existing setup records are carried through to the saved library.
    juce::String importSetupFromFile(const juce::File& source) {
        const auto document = juce::JSON::parse(source.loadFileAsString());
        const auto profile = document.getProperty("setup", {});
        if (document.getProperty("format", {}).toString() != "fanfare-stage-setup"
            || document.getProperty("version", {}) != juce::var(1)
            || !profile.isObject() || !profile.getProperty("bindings", {}).isArray())
            return {};

        auto imported = varToProfile(profile);
        const auto baseName = imported.name.trim();
        if (baseName.isEmpty())
            return {};
        imported.id = juce::Uuid().toString();
        imported.name = baseName;

        const auto library = toJsonVar();
        auto savedSetups = library.getProperty("setups", {});
        auto savedAliases = library.getProperty("globalAliases", {});
        auto& setupsArray = *savedSetups.getArray();
        auto& aliasesArray = *savedAliases.getArray();
        const auto nameExists = [&](const juce::String& name) {
            return std::any_of(setupsArray.begin(), setupsArray.end(), [&](const auto& setup) {
                return setup.getProperty("name", {}).toString().equalsIgnoreCase(name);
            });
        };
        for (int suffix = 2; nameExists(imported.name); ++suffix)
            imported.name = baseName + " (" + juce::String(suffix) + ")";
        for (const auto& binding : imported.bindings) {
            const auto& role = binding.aliasName;
            if (std::none_of(aliasesArray.begin(), aliasesArray.end(), [&](const auto& value) {
                return value.toString().equalsIgnoreCase(role);
            })) {
                aliasesArray.add(role);
                for (const auto& existing : setupsArray) {
                    auto existingBindings = existing.getProperty("bindings", {});
                    auto& bindings = *existingBindings.getArray();
                    if (std::none_of(bindings.begin(), bindings.end(), [&](const auto& value) {
                        return value.getProperty("aliasName", {}).toString().equalsIgnoreCase(role);
                    })) {
                        auto* placeholder = new juce::DynamicObject();
                        placeholder->setProperty("aliasName", role);
                        placeholder->setProperty("missingRole", static_cast<int>(MissingMidiRole::unassigned));
                        bindings.add(juce::var(placeholder));
                    }
                }
            }
        }
        for (const auto& alias : aliasesArray) {
            const auto role = alias.toString();
            if (std::none_of(imported.bindings.begin(), imported.bindings.end(), [&](const auto& binding) {
                return binding.aliasName.equalsIgnoreCase(role);
            })) {
                DeviceAliasBinding binding;
                binding.aliasName = role;
                binding.missing = MissingMidiRole::unassigned;
                imported.bindings.push_back(std::move(binding));
            }
        }
        setupsArray.add(profileToVar(imported));

        if (!writeSettings(library))
            return {};
        fromJsonVar(library);
        sendChangeMessage();
        return imported.id;
    }

private:
    bool writeSettings(const juce::var& library) const {
        return settingsPath.getParentDirectory().createDirectory().wasOk()
            && settingsPath.replaceWithText(juce::JSON::toString(library, true));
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
        ensureAllGlobalAliasesPresentLocked(def, MissingMidiRole::unassigned);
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

    static juce::String physicalDeviceForRole(const StageSetupProfile& setup, const juce::String& role) {
        for (const auto& source : setup.bindings)
            if (source.aliasName.equalsIgnoreCase(role))
                return source.physicalDeviceName;
        return {};
    }

    static bool validTarget(StageControl action, int strip) {
        const auto index = static_cast<int>(action);
        if (!juce::isPositiveAndBelow(index, static_cast<int>(std::size(stageActions))))
            return false;
        if (!stageAction(action).needsStrip)
            return strip == -1;
        const int first = action == StageControl::backingPlayPause ? 1 : 0;
        return strip >= first && strip < FanfareConstants::kNumSlots;
    }

    static bool overlaps(const StageSetupProfile& setup, const StageControlBinding& a,
                         const StageControlBinding& b) {
        const auto source = physicalDeviceForRole(setup, a.role);
        return !a.disabled && !b.disabled && a.cc == b.cc && a.gesture == b.gesture
            && (a.channel == 0 || b.channel == 0 || a.channel == b.channel)
            && source.isNotEmpty() && source.equalsIgnoreCase(physicalDeviceForRole(setup, b.role));
    }

    static std::vector<StageControlBinding> buildEffectiveBindingsLocked(
        const StageSetupProfile& setup,
        const std::vector<StageControlBinding>& sharedControls,
        const std::vector<StageControlBinding>& localControls) {
        juce::ignoreUnused(setup);
        std::vector<StageControlBinding> effective;
        effective.reserve(localControls.size() + sharedControls.size());
        for (auto binding : localControls) {
            if (!binding.disabled) {
                binding.songScoped = true;
                effective.push_back(std::move(binding));
            }
        }
        for (auto binding : sharedControls) {
            const bool shadowed = std::any_of(localControls.begin(), localControls.end(),
                [&](const auto& local) { return local.targets(binding); });
            if (!shadowed && !binding.disabled) {
                binding.songScoped = false;
                effective.push_back(std::move(binding));
            }
        }
        return effective;
    }

    static bool hasNewCollisionForTargetLocked(
        const StageSetupProfile& setup,
        const std::vector<StageControlBinding>& sharedBefore,
        const std::vector<StageControlBinding>& localBefore,
        const std::vector<StageControlBinding>& sharedAfter,
        const std::vector<StageControlBinding>& localAfter,
        const StageControlBinding& mutatedTarget) {
        const auto effectiveBefore = buildEffectiveBindingsLocked(setup, sharedBefore, localBefore);
        const auto effectiveAfter = buildEffectiveBindingsLocked(setup, sharedAfter, localAfter);

        auto pairExistedBefore = [&](const StageControlBinding& a, const StageControlBinding& b) {
            for (size_t i = 0; i < effectiveBefore.size(); ++i) {
                for (size_t j = i + 1; j < effectiveBefore.size(); ++j) {
                    const auto& x = effectiveBefore[i];
                    const auto& y = effectiveBefore[j];
                    const bool sameOrder = x.targets(a) && y.targets(b);
                    const bool revOrder = x.targets(b) && y.targets(a);
                    if ((sameOrder || revOrder) && overlaps(setup, x, y))
                        return true;
                }
            }
            return false;
        };

        for (size_t i = 0; i < effectiveAfter.size(); ++i) {
            for (size_t j = i + 1; j < effectiveAfter.size(); ++j) {
                const auto& a = effectiveAfter[i];
                const auto& b = effectiveAfter[j];
                if (!a.targets(mutatedTarget) && !b.targets(mutatedTarget))
                    continue;
                if (overlaps(setup, a, b) && !pairExistedBefore(a, b))
                    return true;
            }
        }
        return false;
    }

    bool changeControl(const juce::String& setupId, const StageControlBinding& binding, bool song) {
        if (!song)
            lastSaveWriteFailed.store(false, std::memory_order_release);
        std::vector<StageControlBinding> previousSharedControls;
        {
            const juce::SpinLock::ScopedLockType sl(lock);
            const auto setup = std::find_if(setups.begin(), setups.end(),
                [&](const auto& item) { return item.id == setupId; });
            if (setup == setups.end() || setupId != activeSetupId
                || !validTarget(binding.action, binding.strip) || (binding.disabled && !song))
                return false;
            const auto& currentBindings = song ? songControls : setup->controls;
            if (binding.cc >= 0 && !binding.disabled) {
                const auto& action = stageAction(binding.action);
                if (binding.cc > 127 || binding.channel < 0 || binding.channel > 16
                    || (binding.gesture == StageGesture::note && (action.continuous || binding.follow))
                    || (binding.follow && !action.allowsFollow)
                    || physicalDeviceForRole(*setup, binding.role).isEmpty())
                    return false;
            }
            auto nextBindings = currentBindings;
            nextBindings.erase(std::remove_if(nextBindings.begin(), nextBindings.end(),
                [&](const auto& existing) { return existing.targets(binding); }), nextBindings.end());
            if (binding.cc >= 0 || binding.disabled)
                nextBindings.push_back(binding);

            // Reject only if this mutation introduces a NEW collision involving
            // the mutated target (covers adds, edits, and reverting a disabled
            // override, while keeping removal/cleanup always unblocked even when
            // unrelated pre-existing collisions exist).
            const auto& sharedAfter = song ? setup->controls : nextBindings;
            const auto& localAfter = song ? nextBindings : songControls;
            if (hasNewCollisionForTargetLocked(*setup, setup->controls, songControls,
                                               sharedAfter, localAfter, binding))
                return false;

            if (song) {
                songControls = std::move(nextBindings);
            } else {
                previousSharedControls = setup->controls;
                setup->controls = std::move(nextBindings);
            }
            rebuildControlCacheLocked();
        }
        if (!song && !save()) {
            // Note: all mutations run on the message thread; restore previous shared controls.
            {
                const juce::SpinLock::ScopedLockType sl(lock);
                const auto setup = std::find_if(setups.begin(), setups.end(),
                    [&](const auto& item) { return item.id == setupId; });
                if (setup != setups.end()) {
                    setup->controls = std::move(previousSharedControls);
                    rebuildControlCacheLocked();
                }
            }
            sendChangeMessage();
            return false;
        }
        sendChangeMessage();
        return true;
    }

    static juce::var controlsToVar(const std::vector<StageControlBinding>& bindings) {
        juce::Array<juce::var> controls;
        for (const auto& binding : bindings) {
            auto* control = new juce::DynamicObject();
            control->setProperty("action", static_cast<int>(binding.action));
            control->setProperty("target", stageAction(binding.action).id);
            control->setProperty("strip", binding.strip);
            control->setProperty("role", binding.role);
            control->setProperty("cc", binding.cc);
            control->setProperty("channel", binding.channel);
            control->setProperty("input", binding.rawInput ? "raw" : "conditioned");
            if (binding.follow)
                control->setProperty("follow", true);
            if (binding.gesture == StageGesture::note)
                control->setProperty("gesture", "note");
            if (binding.disabled)
                control->setProperty("disabled", true);
            controls.add(juce::var(control));
        }
        return controls;
    }

    static std::vector<StageControlBinding> controlsFromVar(const juce::var& value, bool song) {
        std::vector<StageControlBinding> controls;
        if (const auto* array = value.getArray()) {
            for (const auto& row : *array) {
                const auto id = row.getProperty("target", "").toString();
                int action = row.getProperty("action", -1);
                if (id.isNotEmpty()) {
                    const auto* info = std::find_if(std::begin(stageActions), std::end(stageActions),
                        [&](const auto& item) { return id == item.id; });
                    if (info == std::end(stageActions))
                        continue;
                    action = static_cast<int>(info->action);
                }
                StageControlBinding binding{static_cast<StageControl>(action),
                    static_cast<int>(row.getProperty("strip", -1)), row.getProperty("role", "").toString(),
                    static_cast<int>(row.getProperty("cc", -1)), static_cast<int>(row.getProperty("channel", 0)),
                    static_cast<bool>(row.getProperty("follow", false)),
                    row.getProperty("gesture", "").toString() == "note" ? StageGesture::note : StageGesture::cc,
                    song && static_cast<bool>(row.getProperty("disabled", false)),
                    row.getProperty("input", "").toString() == "raw"};
                if (!validTarget(binding.action, binding.strip))
                    continue;
                const auto& info = stageAction(binding.action);
                if (binding.disabled || (juce::isPositiveAndBelow(binding.cc, 128)
                    && binding.channel >= 0 && binding.channel <= 16 && binding.role.isNotEmpty()
                    && (!binding.follow || (info.allowsFollow && binding.gesture == StageGesture::cc))
                    && (binding.gesture == StageGesture::cc || !info.continuous)))
                    controls.push_back(std::move(binding));
            }
        }
        return controls;
    }

    bool hasSingleEnabledSource(const juce::String& source) const {
        return std::count_if(enabledSources.begin(), enabledSources.end(), [&](const auto& item) {
            return item.equalsIgnoreCase(source);
        }) == 1;
    }

    void rebuildControlCacheLocked() {
        std::vector<CachedStageControl> nextCache;
        bool foundClick = false;
        for (const auto& setup : setups) {
            if (setup.id != activeSetupId)
                continue;
            nextCache.reserve(songControls.size() + setup.controls.size());
            const auto add = [&](StageControlBinding binding, bool song) {
                binding.songScoped = song;
                auto source = physicalDeviceForRole(setup, binding.role);
                const bool available = source.isNotEmpty() && hasSingleEnabledSource(source);
                if (binding.action == StageControl::click && (song || available))
                    foundClick = true;
                if (!binding.disabled && available)
                    nextCache.push_back({binding, std::move(source), {}});
            };
            for (const auto& binding : songControls)
                add(binding, true);
            for (const auto& binding : setup.controls) {
                const auto shadow = std::any_of(songControls.begin(), songControls.end(), [&](const auto& song) {
                    return song.targets(binding);
                });
                if (!shadow)
                    add(binding, false);
            }
            break;
        }
        const bool anyControls = !nextCache.empty();
        {
            // Keep controlLock free of heap allocations/deallocations: copy pressed
            // state into pre-allocated nextCache, swap, then destroy old buffer outside lock.
            const juce::SpinLock::ScopedLockType csl(controlLock);
            for (auto& entry : nextCache) {
                auto held = std::find_if(controlCache.begin(), controlCache.end(), [&](const auto& prev) {
                    return prev.device.equalsIgnoreCase(entry.device)
                        && prev.binding.targets(entry.binding)
                        && prev.binding.cc == entry.binding.cc
                        && prev.binding.channel == entry.binding.channel
                        && prev.binding.gesture == entry.binding.gesture
                        && prev.binding.follow == entry.binding.follow
                        && prev.binding.rawInput == entry.binding.rawInput;
                });
                if (held != controlCache.end())
                    entry.pressed = held->pressed;
            }
            controlCache.swap(nextCache);
        }
        hasStageControls.store(anyControls, std::memory_order_release);
        stageClickConfigured.store(foundClick, std::memory_order_release);
    }

    void rebuildConditioningCacheLocked() {
        rebuildControlCacheLocked();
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

    void ensureAllGlobalAliasesPresentLocked(
        StageSetupProfile& s,
        MissingMidiRole defaultMissing = MissingMidiRole::legacyAllInputs) const {
        for (const auto& a : globalAliases) {
            bool found = false;
            for (const auto& b : s.bindings) {
                if (b.aliasName.equalsIgnoreCase(a)) { found = true; break; }
            }
            if (!found) {
                DeviceAliasBinding b;
                b.aliasName = a;
                b.missing = defaultMissing;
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
        if (!p.legacyRoomEffects.isVoid())
            o->setProperty("roomEffects", p.legacyRoomEffects);

        juce::Array<juce::var> bArr;
        for (const auto& b : p.bindings) {
            auto* bo = new juce::DynamicObject();
            bo->setProperty("aliasName", b.aliasName);
            bo->setProperty("physicalDeviceName", b.physicalDeviceName);
            bo->setProperty("forceChannel", b.forceChannel);
            bo->setProperty("transposeSemis", b.transposeSemis);
            bo->setProperty("velocityCurve", velocityCurveToString(b.velocityCurve));
            bo->setProperty("invertSustain", b.invertSustain);
            bo->setProperty("missingRole", static_cast<int>(b.missing));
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
        o->setProperty("controls", controlsToVar(p.controls));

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
        p.legacyRoomEffects = v.getProperty("roomEffects", {});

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
                const int missing = bv.getProperty("missingRole", 0);
                if (missing >= 0 && missing <= static_cast<int>(MissingMidiRole::unassigned))
                    b.missing = static_cast<MissingMidiRole>(missing);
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

        p.controls = controlsFromVar(v.getProperty("controls", {}), false);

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

    const juce::File settingsPath;
    mutable juce::SpinLock lock;
    juce::StringArray globalAliases;
    struct CachedStageControl {
        StageControlBinding binding;
        juce::String device;
        std::array<bool, 16> pressed{};
    };
    static bool matches(const CachedStageControl& entry, const juce::String& source,
                        int channel, int number, StageGesture gesture) {
        const auto& binding = entry.binding;
        return binding.gesture == gesture && binding.cc == number
            && (binding.channel == 0 || binding.channel == channel)
            && entry.device.equalsIgnoreCase(source);
    }

    struct HeldStageNote { juce::String source; juce::String endpoint; int channel = 0; int note = -1; };
    std::array<HeldStageNote, 256> heldNotes{};
    using HeldIterator = std::array<HeldStageNote, 256>::iterator;
    HeldIterator findHeldNote(const juce::String& endpoint, int channel, int note) {
        return std::find_if(heldNotes.begin(), heldNotes.end(), [&](const auto& key) {
            return key.note == note && key.channel == channel && key.endpoint == endpoint;
        });
    }
    HeldIterator findFreeNote() {
        return std::find_if(heldNotes.begin(), heldNotes.end(), [](const auto& key) { return key.note < 0; });
    }
    juce::StringArray enabledSources;
    std::vector<StageControlBinding> songControls;
    std::atomic<std::uint64_t> songControlGeneration{0};
    mutable std::atomic<bool> lastSaveWriteFailed{false};
    juce::SpinLock controlLock;
    std::vector<CachedStageControl> controlCache;
    std::atomic<bool> hasStageControls{false};
    std::atomic<bool> stageClickConfigured{false};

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
