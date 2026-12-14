#pragma once

#include <JuceHeader.h>
#include "SoundLibrary/BundledUserPatches.h"
#include "SoundLibrary/SoundLibraryStore.h"

#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <vector>

namespace Fanfare {

struct UserSoundPatch {
    juce::String id;
    juce::String name;
    juce::String description;
    juce::String thumbnailId;
    juce::String sf2Path;
    juce::String catalogId;
    juce::String bankName;
    juce::String categoryToken;
    int bank = 0;
    int preset = 0;
    float attack = 0.5f;
    float decay = 0.5f;
    float sustain = 1.0f;
    float release = 0.5f;
    float cutoff = 0.5f;
    float resonance = 0.5f;
    int ampType = 0;
    float ampDrive = 0.35f;
    float ampTone = 0.55f;
    float ampMix = 1.0f;
    float ampLevel = 0.5f;
    int modFxType = 0;
    float modFxRate = 0.45f;
    float modFxDepth = 0.65f;
    bool leslieFast = false;
    float leslieMix = 1.0f;
    int chorusType = 0;
    float chorusMix = 0.0f;
    float chorusRate = 0.45f;
    float chorusDepth = 0.55f;
    float chorusFeedback = 0.35f;
    int reverbType = 0;
    float reverbMix = 0.0f;
    float reverbSize = 0.55f;
    float reverbDamping = 0.50f;
    int delayType = 0;
    float delayMix = 0.0f;
    float delayTimeMs = 320.0f;
    float delayFeedback = 0.35f;
    float delayTone = 0.65f;
    float eqLowFreq = 110.0f;
    float eqLowGainDb = 0.0f;
    float eqMidFreq = 1200.0f;
    float eqMidGainDb = 0.0f;
    float eqHighFreq = 6500.0f;
    float eqHighGainDb = 0.0f;
    float partAReverbSend = 1.0f;
    struct PartFx {
        int ampType = 0;
        float ampDrive = 0.35f;
        float ampTone = 0.55f;
        float ampMix = 1.0f;
        float ampLevel = 0.5f;
        int chorusType = 0;
        float chorusMix = 0.0f;
        float chorusRate = 0.45f;
        float chorusDepth = 0.55f;
        float chorusFeedback = 0.35f;
        int delayType = 0;
        float delayMix = 0.0f;
        float delayTimeMs = 320.0f;
        float delayFeedback = 0.35f;
        float delayTone = 0.65f;
        float eqLowFreq = 110.0f;
        float eqLowGainDb = 0.0f;
        float eqMidFreq = 1200.0f;
        float eqMidGainDb = 0.0f;
        float eqHighFreq = 6500.0f;
        float eqHighGainDb = 0.0f;
        float reverbSend = 1.0f;
    };
    std::array<PartFx, 3> auxPartFx{}; // Parts B, C, D
    float tuning = 0.5f;
    float gain = 0.5f;
    struct AuxPart {
        bool enabled = false;
        juce::String sf2Path;
        juce::String catalogId;
        juce::String bankName;
        int bank = 0;
        int preset = 0;
        float attack = 0.5f;
        float decay = 0.5f;
        float sustain = 1.0f;
        float release = 0.5f;
        float cutoff = 0.5f;
        float resonance = 0.5f;
        float coarseTune = 0.0f;
        float fineTune = 0.0f;
        float level = 0.8f;
        float pan = 0.0f;
        int lowNote = 0;
        int highNote = 127;
        int velocityCurve = 0;
        float velocitySense = 1.0f;
    };

    bool partAEnabled = true;
    float partALevel = 1.0f;
    float partAPan = 0.0f;
    int partALowNote = 0;
    int partAHighNote = 127;
    int partAVelocityCurve = 0;
    float partAVelocitySense = 1.0f;
    float partBalance = 0.5f;
    float coarseTune = 0.0f;
    float fineTune = 0.0f;
    bool partBEnabled = false;
    juce::String partBSf2Path;
    juce::String partBCatalogId;
    juce::String partBBankName;
    int partBBank = 0;
    int partBPreset = 0;
    float partBAttack = 0.5f;
    float partBDecay = 0.5f;
    float partBSustain = 1.0f;
    float partBRelease = 0.5f;
    float partBCutoff = 0.5f;
    float partBResonance = 0.5f;
    float partBCoarseTune = 0.0f;
    float partBFineTune = 0.0f;
    float partBLevel = 0.8f;
    float partBPan = 0.0f;
    int partBLowNote = 0;
    int partBHighNote = 127;
    int partBVelocityCurve = 0;
    float partBVelocitySense = 1.0f;
    AuxPart partC;
    AuxPart partD;
    std::map<juce::String, int> ccMap;
    juce::int64 createdAtMs = 0;

    int activePartCount() const {
        return (partAEnabled ? 1 : 0) + (partBEnabled ? 1 : 0) + (partC.enabled ? 1 : 0) + (partD.enabled ? 1 : 0);
    }
};

class UserSoundPatchStore {
public:
    static constexpr const char* kFileName = "user_patches.json";
    static constexpr const char* kDismissedBundledKey = "dismissedBundled";
    static constexpr int kSchemaVersion = 1;

    static UserSoundPatchStore& getInstance() {
        static UserSoundPatchStore instance;
        return instance;
    }

    void refresh(const juce::File& libraryRoot) {
        std::lock_guard<std::mutex> lock(mutex);
        rootDir = libraryRoot;
        items.clear();
        dismissedBundledNames.clear();

        const auto file = patchesFileLocked();
        if (file.existsAsFile()) {
            const auto parsed = juce::JSON::parse(file);
            if (parsed.isArray()) {
                loadArrayLocked(parsed);
            } else if (auto* obj = parsed.getDynamicObject()) {
                const auto entries = obj->getProperty("patches");
                if (entries.isArray())
                    loadArrayLocked(entries);
                if (const auto* dismissed = obj->getProperty(kDismissedBundledKey).getArray())
                    for (const auto& name : *dismissed)
                        dismissedBundledNames.insert(name.toString().toLowerCase());
            }
        }
        for (auto& p : items) {
            resolvePortableSf2Path(libraryRoot, p.catalogId, p.bankName, p.sf2Path);
            if (p.partBEnabled)
                resolvePortableSf2Path(libraryRoot, p.partBCatalogId, p.partBBankName, p.partBSf2Path);
            if (p.partC.enabled)
                resolvePortableSf2Path(libraryRoot, p.partC.catalogId, p.partC.bankName, p.partC.sf2Path);
            if (p.partD.enabled)
                resolvePortableSf2Path(libraryRoot, p.partD.catalogId, p.partD.bankName, p.partD.sf2Path);
        }
        mergeBundledPatchesLocked(libraryRoot);
    }

    bool savePatch(UserSoundPatch patch) {
        std::lock_guard<std::mutex> lock(mutex);
        ensureRootLocked();

        if (patch.id.isEmpty())
            patch.id = "user_" + juce::Uuid().toString();
        if (patch.createdAtMs <= 0)
            patch.createdAtMs = juce::Time::currentTimeMillis();

        bool replaced = false;
        for (auto& existing : items) {
            if (existing.id == patch.id) {
                existing = patch;
                replaced = true;
                break;
            }
        }
        if (!replaced)
            items.push_back(std::move(patch));

        return writeLocked();
    }

    bool removePatch(const juce::String& id) {
        if (id.isEmpty())
            return false;

        std::lock_guard<std::mutex> lock(mutex);
        ensureRootLocked();

        const auto prevSize = items.size();
        juce::String removedName;
        for (const auto& p : items)
            if (p.id == id)
                removedName = p.name;
        items.erase(std::remove_if(items.begin(), items.end(),
                                   [&id](const UserSoundPatch& p) { return p.id == id; }),
                    items.end());
        if (items.size() == prevSize)
            return false;
        if (removedName.isNotEmpty() && isBundledPatchName(removedName))
            dismissedBundledNames.insert(removedName.toLowerCase());

        return writeLocked();
    }

    std::vector<UserSoundPatch> patches() const {
        std::lock_guard<std::mutex> lock(mutex);
        return items;
    }

    std::optional<UserSoundPatch> findPatch(const juce::String& id) const {
        if (id.isEmpty())
            return std::nullopt;
        std::lock_guard<std::mutex> lock(mutex);
        for (const auto& p : items) {
            if (p.id == id)
                return p;
        }
        return std::nullopt;
    }

    std::vector<UserSoundPatch> patchesForFile(const juce::String& sf2Path) const {
        std::vector<UserSoundPatch> matches;
        const auto target = normalizedPath(sf2Path);
        if (target.isEmpty())
            return matches;
        std::lock_guard<std::mutex> lock(mutex);
        for (const auto& p : items) {
            if (patchUsesFile(p, target))
                matches.push_back(p);
        }
        return matches;
    }

    int removePatchesForFile(const juce::String& sf2Path) {
        const auto target = normalizedPath(sf2Path);
        if (target.isEmpty())
            return 0;
        std::lock_guard<std::mutex> lock(mutex);
        ensureRootLocked();
        const auto prevSize = items.size();
        items.erase(std::remove_if(items.begin(), items.end(),
                                   [&target](const UserSoundPatch& p) { return patchUsesFile(p, target); }),
                    items.end());
        const int removed = static_cast<int>(prevSize - items.size());
        if (removed > 0)
            writeLocked();
        return removed;
    }

    juce::File root() const {
        std::lock_guard<std::mutex> lock(mutex);
        return rootDir;
    }

    juce::File patchesFile() const {
        std::lock_guard<std::mutex> lock(mutex);
        return patchesFileLocked();
    }

    static juce::String catalogIdForInstalledFile(const juce::File& file) {
        const auto target = normalizedPath(file.getFullPathName());
        if (target.isEmpty())
            return {};
        const auto installed = SoundLibraryStore::getInstance().installed();
        for (const auto& rec : installed) {
            if (normalizedPath(rec.primaryFile).equalsIgnoreCase(target))
                return rec.id;
        }
        return {};
    }

    static bool isGenericPatchFileName(const juce::String& fileName) {
        const auto lower = fileName.toLowerCase();
        return lower == "patch.sf2" || lower == "patch.sfz" || lower == "patch.wav";
    }

    static juce::String legacyCatalogIdForBankName(const juce::String& bankName) {
        const auto lower = bankName.toLowerCase();
        if (lower.isEmpty())
            return {};
        if (lower.contains("fanfare-core") || lower.contains("fanfare core"))
            return "bank-fanfare-core-v1";
        if (lower.contains("fanfare-orchestra") || lower.contains("fanfare orchestra"))
            return "bank-fanfare-orchestra-guitars-v1";
        if (lower.contains("2grands"))
            return "bank-2grands-plus-v40";
        if (lower.contains("nice-instruments") || lower.contains("nice instruments"))
            return "bank-nice-instruments-v13";
        if (lower.contains("fazioli") || lower.contains("f308"))
            return "bank-fazioli-f308-v26";
        if (lower.contains("essential keys") || lower.contains("essential-keys"))
            return "bank-essential-keys-v96";
        if (lower.contains("tyros"))
            return "bank-yamaha-tyros-4";
        if (lower.contains("dsoundfont"))
            return "bank-dsoundfont-v4";
        if (lower.contains("sgm-v2.01") || lower.contains("sgm v2.01") || lower.contains("sal-guit-bass"))
            return "bank-sgm-sal-guit-bass-v13";
        if (lower.contains("guitars-universal") || lower.contains("guitars universal"))
            return "bank-guitars-universal-v15";
        if (lower.contains("synth02") || lower.contains("sfcd"))
            return "sfcd-ii-synth02s";
        return {};
    }

    static void resolvePortableSf2Path(const juce::File& libraryRoot,
                                       const juce::String& catalogId,
                                       const juce::String& bankName,
                                       juce::String& path,
                                       const std::vector<InstalledInstrument>& installed) {
        if (path.isEmpty())
            return;
        if (juce::File(path).existsAsFile())
            return;

        const auto slashPath = path.replaceCharacter('\\', '/');
        const auto lastSlash = slashPath.lastIndexOfChar('/');
        const auto fileName = lastSlash >= 0 ? slashPath.substring(lastSlash + 1) : slashPath;
        juce::String parentDir;
        if (lastSlash > 0) {
            const auto withoutFile = slashPath.substring(0, lastSlash);
            const auto prevSlash = withoutFile.lastIndexOfChar('/');
            parentDir = prevSlash >= 0 ? withoutFile.substring(prevSlash + 1) : withoutFile;
        }

        auto findByCatalogId = [&installed](const juce::String& targetId) -> juce::String {
            if (targetId.isEmpty())
                return {};
            for (const auto& rec : installed) {
                if (rec.id.equalsIgnoreCase(targetId) && juce::File(rec.primaryFile).existsAsFile())
                    return juce::File(rec.primaryFile).getFullPathName();
            }
            return {};
        };

        // Pass 1: explicit catalogId
        if (const auto hit = findByCatalogId(catalogId); hit.isNotEmpty()) {
            path = hit;
            return;
        }

        // Pass 2: parent folder name matches an installed catalog ID (e.g. .../bank-2grands-plus-v40/patch.sf2)
        if (parentDir.isNotEmpty()) {
            if (const auto hit = findByCatalogId(parentDir); hit.isNotEmpty()) {
                path = hit;
                return;
            }
        }

        // Pass 3: exact filename match, ONLY when the filename is not a generic "patch.sf2"
        if (fileName.isNotEmpty() && !isGenericPatchFileName(fileName)) {
            for (const auto& rec : installed) {
                const juce::File rf(rec.primaryFile);
                if (rf.existsAsFile() && rf.getFileName().equalsIgnoreCase(fileName)) {
                    path = rf.getFullPathName();
                    return;
                }
            }
        }

        // Pass 4: exact bankName matches installed record name or ID
        if (bankName.isNotEmpty()) {
            for (const auto& rec : installed) {
                const juce::File rf(rec.primaryFile);
                if (rf.existsAsFile() &&
                    (rec.name.equalsIgnoreCase(bankName) || rec.id.equalsIgnoreCase(bankName))) {
                    path = rf.getFullPathName();
                    return;
                }
            }
        }

        // Pass 5: legacy bundled bank name -> exact catalog ID
        if (const auto inferredId = legacyCatalogIdForBankName(bankName); inferredId.isNotEmpty()) {
            if (const auto hit = findByCatalogId(inferredId); hit.isNotEmpty()) {
                path = hit;
                return;
            }
        }

        // Pass 6: local library folder fallback (non-generic filename only)
        if (libraryRoot.isDirectory() && fileName.isNotEmpty() && !isGenericPatchFileName(fileName)) {
            const auto candidate = libraryRoot.getChildFile("Piano & Keys").getChildFile(fileName);
            if (candidate.existsAsFile())
                path = candidate.getFullPathName();
        }
    }

    static void resolvePortableSf2Path(const juce::File& libraryRoot,
                                       const juce::String& catalogId,
                                       const juce::String& bankName,
                                       juce::String& path) {
        resolvePortableSf2Path(libraryRoot, catalogId, bankName, path,
                               SoundLibraryStore::getInstance().installed());
    }

private:
    UserSoundPatchStore() = default;

    void ensureRootLocked() {
        if (rootDir == juce::File())
            rootDir = SoundLibraryStore::getInstance().libraryRoot();
    }

    juce::File patchesFileLocked() const {
        if (rootDir == juce::File())
            return {};
        return rootDir.getChildFile(kFileName);
    }

    void loadArrayLocked(const juce::var& arr) {
        const auto* values = arr.getArray();
        if (values == nullptr)
            return;

        for (const auto& entry : *values) {
            auto patch = patchFromVar(entry);
            if (patch.id.isNotEmpty() && patch.name.isNotEmpty())
                items.push_back(std::move(patch));
        }
    }

    bool writeLocked() const {
        if (rootDir == juce::File())
            return false;
        if (!rootDir.isDirectory() && !rootDir.createDirectory())
            return false;

        auto rootObj = std::make_unique<juce::DynamicObject>();
        rootObj->setProperty("version", kSchemaVersion);

        juce::Array<juce::var> list;
        list.ensureStorageAllocated(static_cast<int>(items.size()));
        for (const auto& patch : items)
            list.add(varFromPatch(patch));
        rootObj->setProperty("patches", list);
        if (!dismissedBundledNames.empty()) {
            juce::Array<juce::var> dismissed;
            for (const auto& name : dismissedBundledNames)
                dismissed.add(name);
            rootObj->setProperty(kDismissedBundledKey, dismissed);
        }

        const auto json = juce::JSON::toString(juce::var(rootObj.release()), true);
        const auto target = patchesFileLocked();
        const auto temp = rootDir.getChildFile(juce::String(kFileName) + ".tmp");

        if (temp.replaceWithText(json, false, false, "\n") && temp.moveFileTo(target))
            return true;

        temp.deleteFile();
        return target.replaceWithText(json, false, false, "\n");
    }

    static UserSoundPatch patchFromVar(const juce::var& v) {
        UserSoundPatch p;
        auto* obj = v.getDynamicObject();
        if (obj == nullptr)
            return p;

        p.id = obj->getProperty("id").toString().trim();
        p.name = obj->getProperty("name").toString();
        if (obj->hasProperty("description"))
            p.description = obj->getProperty("description").toString();
        if (obj->hasProperty("thumbnailId"))
            p.thumbnailId = obj->getProperty("thumbnailId").toString();
        p.sf2Path = obj->getProperty("sf2Path").toString();
        if (obj->hasProperty("catalogId"))
            p.catalogId = obj->getProperty("catalogId").toString().trim();
        p.bankName = obj->getProperty("bankName").toString();
        p.categoryToken = obj->getProperty("categoryToken").toString();
        p.bank = static_cast<int>(obj->getProperty("bank"));
        p.preset = static_cast<int>(obj->getProperty("preset"));
        if (obj->hasProperty("attack"))
            p.attack = static_cast<float>(static_cast<double>(obj->getProperty("attack")));
        if (obj->hasProperty("decay"))
            p.decay = static_cast<float>(static_cast<double>(obj->getProperty("decay")));
        if (obj->hasProperty("sustain"))
            p.sustain = static_cast<float>(static_cast<double>(obj->getProperty("sustain")));
        if (obj->hasProperty("release"))
            p.release = static_cast<float>(static_cast<double>(obj->getProperty("release")));
        if (obj->hasProperty("cutoff"))
            p.cutoff = static_cast<float>(static_cast<double>(obj->getProperty("cutoff")));
        if (obj->hasProperty("resonance"))
            p.resonance = static_cast<float>(static_cast<double>(obj->getProperty("resonance")));
        if (obj->hasProperty("modFxType"))
            p.modFxType = static_cast<int>(obj->getProperty("modFxType"));
        if (obj->hasProperty("modFxRate"))
            p.modFxRate = static_cast<float>(static_cast<double>(obj->getProperty("modFxRate")));
        if (obj->hasProperty("ampType"))
            p.ampType = static_cast<int>(obj->getProperty("ampType"));
        if (obj->hasProperty("ampDrive"))
            p.ampDrive = static_cast<float>(static_cast<double>(obj->getProperty("ampDrive")));
        if (obj->hasProperty("ampTone"))
            p.ampTone = static_cast<float>(static_cast<double>(obj->getProperty("ampTone")));
        if (obj->hasProperty("ampMix"))
            p.ampMix = static_cast<float>(static_cast<double>(obj->getProperty("ampMix")));
        if (obj->hasProperty("ampLevel"))
            p.ampLevel = static_cast<float>(static_cast<double>(obj->getProperty("ampLevel")));
        if (obj->hasProperty("modFxDepth"))
            p.modFxDepth = static_cast<float>(static_cast<double>(obj->getProperty("modFxDepth")));
        if (obj->hasProperty("leslieFast"))
            p.leslieFast = static_cast<bool>(obj->getProperty("leslieFast"));
        if (obj->hasProperty("leslieMix"))
            p.leslieMix = static_cast<float>(static_cast<double>(obj->getProperty("leslieMix")));
        if (obj->hasProperty("chorusType"))
            p.chorusType = static_cast<int>(obj->getProperty("chorusType"));
        if (obj->hasProperty("chorusMix"))
            p.chorusMix = static_cast<float>(static_cast<double>(obj->getProperty("chorusMix")));
        if (obj->hasProperty("chorusRate"))
            p.chorusRate = static_cast<float>(static_cast<double>(obj->getProperty("chorusRate")));
        if (obj->hasProperty("chorusDepth"))
            p.chorusDepth = static_cast<float>(static_cast<double>(obj->getProperty("chorusDepth")));
        if (obj->hasProperty("chorusFeedback"))
            p.chorusFeedback = static_cast<float>(static_cast<double>(obj->getProperty("chorusFeedback")));
        if (obj->hasProperty("reverbType"))
            p.reverbType = static_cast<int>(obj->getProperty("reverbType"));
        if (obj->hasProperty("reverbMix"))
            p.reverbMix = static_cast<float>(static_cast<double>(obj->getProperty("reverbMix")));
        if (obj->hasProperty("reverbSize"))
            p.reverbSize = static_cast<float>(static_cast<double>(obj->getProperty("reverbSize")));
        if (obj->hasProperty("reverbDamping"))
            p.reverbDamping = static_cast<float>(static_cast<double>(obj->getProperty("reverbDamping")));
        if (obj->hasProperty("delayType"))
            p.delayType = static_cast<int>(obj->getProperty("delayType"));
        if (obj->hasProperty("delayMix"))
            p.delayMix = static_cast<float>(static_cast<double>(obj->getProperty("delayMix")));
        if (obj->hasProperty("delayTimeMs"))
            p.delayTimeMs = static_cast<float>(static_cast<double>(obj->getProperty("delayTimeMs")));
        if (obj->hasProperty("delayFeedback"))
            p.delayFeedback = static_cast<float>(static_cast<double>(obj->getProperty("delayFeedback")));
        if (obj->hasProperty("delayTone"))
            p.delayTone = static_cast<float>(static_cast<double>(obj->getProperty("delayTone")));
        if (obj->hasProperty("eqLowFreq"))
            p.eqLowFreq = static_cast<float>(static_cast<double>(obj->getProperty("eqLowFreq")));
        if (obj->hasProperty("eqLowGainDb"))
            p.eqLowGainDb = static_cast<float>(static_cast<double>(obj->getProperty("eqLowGainDb")));
        if (obj->hasProperty("eqMidFreq"))
            p.eqMidFreq = static_cast<float>(static_cast<double>(obj->getProperty("eqMidFreq")));
        if (obj->hasProperty("eqMidGainDb"))
            p.eqMidGainDb = static_cast<float>(static_cast<double>(obj->getProperty("eqMidGainDb")));
        if (obj->hasProperty("eqHighFreq"))
            p.eqHighFreq = static_cast<float>(static_cast<double>(obj->getProperty("eqHighFreq")));
        if (obj->hasProperty("eqHighGainDb"))
            p.eqHighGainDb = static_cast<float>(static_cast<double>(obj->getProperty("eqHighGainDb")));
        if (obj->hasProperty("partAReverbSend"))
            p.partAReverbSend = static_cast<float>(static_cast<double>(obj->getProperty("partAReverbSend")));
        static constexpr const char* kAuxFxPrefixes[3] = {"partB", "partC", "partD"};
        for (int idx = 0; idx < 3; ++idx)
            readPartFx(obj, kAuxFxPrefixes[idx], p.auxPartFx[(size_t)idx]);
        if (obj->hasProperty("tuning"))
            p.tuning = static_cast<float>(static_cast<double>(obj->getProperty("tuning")));
        if (obj->hasProperty("gain"))
            p.gain = static_cast<float>(static_cast<double>(obj->getProperty("gain")));
        if (obj->hasProperty("partAEnabled"))
            p.partAEnabled = static_cast<bool>(obj->getProperty("partAEnabled"));
        if (obj->hasProperty("partALevel"))
            p.partALevel = static_cast<float>(static_cast<double>(obj->getProperty("partALevel")));
        if (obj->hasProperty("partAPan"))
            p.partAPan = static_cast<float>(static_cast<double>(obj->getProperty("partAPan")));
        if (obj->hasProperty("partALowNote"))
            p.partALowNote = static_cast<int>(obj->getProperty("partALowNote"));
        if (obj->hasProperty("partAHighNote"))
            p.partAHighNote = static_cast<int>(obj->getProperty("partAHighNote"));
        if (obj->hasProperty("partAVelocityCurve"))
            p.partAVelocityCurve = static_cast<int>(obj->getProperty("partAVelocityCurve"));
        if (obj->hasProperty("partAVelocitySense"))
            p.partAVelocitySense = static_cast<float>(static_cast<double>(obj->getProperty("partAVelocitySense")));
        if (obj->hasProperty("partBalance"))
            p.partBalance = static_cast<float>(static_cast<double>(obj->getProperty("partBalance")));
        if (obj->hasProperty("coarseTune"))
            p.coarseTune = static_cast<float>(static_cast<double>(obj->getProperty("coarseTune")));
        if (obj->hasProperty("fineTune"))
            p.fineTune = static_cast<float>(static_cast<double>(obj->getProperty("fineTune")));
        p.partBEnabled = static_cast<bool>(obj->getProperty("partBEnabled"));
        p.partBSf2Path = obj->getProperty("partBSf2Path").toString();
        if (obj->hasProperty("partBCatalogId"))
            p.partBCatalogId = obj->getProperty("partBCatalogId").toString().trim();
        p.partBBankName = obj->getProperty("partBBankName").toString();
        p.partBBank = static_cast<int>(obj->getProperty("partBBank"));
        p.partBPreset = static_cast<int>(obj->getProperty("partBPreset"));
        if (obj->hasProperty("partBAttack"))
            p.partBAttack = static_cast<float>(static_cast<double>(obj->getProperty("partBAttack")));
        if (obj->hasProperty("partBDecay"))
            p.partBDecay = static_cast<float>(static_cast<double>(obj->getProperty("partBDecay")));
        if (obj->hasProperty("partBSustain"))
            p.partBSustain = static_cast<float>(static_cast<double>(obj->getProperty("partBSustain")));
        if (obj->hasProperty("partBRelease"))
            p.partBRelease = static_cast<float>(static_cast<double>(obj->getProperty("partBRelease")));
        if (obj->hasProperty("partBCutoff"))
            p.partBCutoff = static_cast<float>(static_cast<double>(obj->getProperty("partBCutoff")));
        if (obj->hasProperty("partBResonance"))
            p.partBResonance = static_cast<float>(static_cast<double>(obj->getProperty("partBResonance")));
        if (obj->hasProperty("partBCoarseTune"))
            p.partBCoarseTune = static_cast<float>(static_cast<double>(obj->getProperty("partBCoarseTune")));
        if (obj->hasProperty("partBFineTune"))
            p.partBFineTune = static_cast<float>(static_cast<double>(obj->getProperty("partBFineTune")));
        if (obj->hasProperty("partBLevel"))
            p.partBLevel = static_cast<float>(static_cast<double>(obj->getProperty("partBLevel")));
        if (obj->hasProperty("partBPan"))
            p.partBPan = static_cast<float>(static_cast<double>(obj->getProperty("partBPan")));
        if (obj->hasProperty("partBLowNote"))
            p.partBLowNote = static_cast<int>(obj->getProperty("partBLowNote"));
        if (obj->hasProperty("partBHighNote"))
            p.partBHighNote = static_cast<int>(obj->getProperty("partBHighNote"));
        if (obj->hasProperty("partBVelocityCurve"))
            p.partBVelocityCurve = static_cast<int>(obj->getProperty("partBVelocityCurve"));
        if (obj->hasProperty("partBVelocitySense"))
            p.partBVelocitySense = static_cast<float>(static_cast<double>(obj->getProperty("partBVelocitySense")));
        readAuxPart(obj, "partC", p.partC);
        readAuxPart(obj, "partD", p.partD);
        if (obj->hasProperty("ccMap")) {
            if (auto* ccObj = obj->getProperty("ccMap").getDynamicObject()) {
                for (const auto& kv : ccObj->getProperties())
                    p.ccMap[kv.name.toString()] = static_cast<int>(kv.value);
            }
        }
        p.createdAtMs = static_cast<juce::int64>(obj->getProperty("createdAtMs"));
        return p;
    }

    static juce::var varFromPatch(const UserSoundPatch& p) {
        auto obj = std::make_unique<juce::DynamicObject>();
        obj->setProperty("id", p.id);
        obj->setProperty("name", p.name);
        if (p.description.isNotEmpty())
            obj->setProperty("description", p.description);
        if (p.thumbnailId.isNotEmpty())
            obj->setProperty("thumbnailId", p.thumbnailId);
        obj->setProperty("sf2Path", p.sf2Path);
        if (p.catalogId.isNotEmpty())
            obj->setProperty("catalogId", p.catalogId);
        obj->setProperty("bankName", p.bankName);
        obj->setProperty("categoryToken", p.categoryToken);
        obj->setProperty("bank", p.bank);
        obj->setProperty("preset", p.preset);
        obj->setProperty("attack", p.attack);
        obj->setProperty("decay", p.decay);
        obj->setProperty("sustain", p.sustain);
        obj->setProperty("release", p.release);
        obj->setProperty("cutoff", p.cutoff);
        obj->setProperty("resonance", p.resonance);
        obj->setProperty("ampType", p.ampType);
        obj->setProperty("ampDrive", p.ampDrive);
        obj->setProperty("ampTone", p.ampTone);
        obj->setProperty("ampMix", p.ampMix);
        obj->setProperty("ampLevel", p.ampLevel);
        obj->setProperty("modFxType", p.modFxType);
        obj->setProperty("modFxRate", p.modFxRate);
        obj->setProperty("modFxDepth", p.modFxDepth);
        obj->setProperty("leslieFast", p.leslieFast);
        obj->setProperty("leslieMix", p.leslieMix);
        obj->setProperty("chorusType", p.chorusType);
        obj->setProperty("chorusMix", p.chorusMix);
        obj->setProperty("chorusRate", p.chorusRate);
        obj->setProperty("chorusDepth", p.chorusDepth);
        obj->setProperty("chorusFeedback", p.chorusFeedback);
        obj->setProperty("reverbType", p.reverbType);
        obj->setProperty("reverbMix", p.reverbMix);
        obj->setProperty("reverbSize", p.reverbSize);
        obj->setProperty("reverbDamping", p.reverbDamping);
        obj->setProperty("delayType", p.delayType);
        obj->setProperty("delayMix", p.delayMix);
        obj->setProperty("delayTimeMs", p.delayTimeMs);
        obj->setProperty("delayFeedback", p.delayFeedback);
        obj->setProperty("delayTone", p.delayTone);
        obj->setProperty("eqLowFreq", p.eqLowFreq);
        obj->setProperty("eqLowGainDb", p.eqLowGainDb);
        obj->setProperty("eqMidFreq", p.eqMidFreq);
        obj->setProperty("eqMidGainDb", p.eqMidGainDb);
        obj->setProperty("eqHighFreq", p.eqHighFreq);
        obj->setProperty("eqHighGainDb", p.eqHighGainDb);
        obj->setProperty("partAReverbSend", p.partAReverbSend);
        static constexpr const char* kAuxFxPrefixes[3] = {"partB", "partC", "partD"};
        for (int idx = 0; idx < 3; ++idx)
            writePartFx(obj.get(), kAuxFxPrefixes[idx], p.auxPartFx[(size_t)idx]);
        obj->setProperty("tuning", p.tuning);
        obj->setProperty("gain", p.gain);
        obj->setProperty("partAEnabled", p.partAEnabled);
        obj->setProperty("partALevel", p.partALevel);
        obj->setProperty("partAPan", p.partAPan);
        obj->setProperty("partALowNote", p.partALowNote);
        obj->setProperty("partAHighNote", p.partAHighNote);
        obj->setProperty("partAVelocityCurve", p.partAVelocityCurve);
        obj->setProperty("partAVelocitySense", p.partAVelocitySense);
        obj->setProperty("partBalance", p.partBalance);
        obj->setProperty("coarseTune", p.coarseTune);
        obj->setProperty("fineTune", p.fineTune);
        obj->setProperty("partBEnabled", p.partBEnabled);
        obj->setProperty("partBSf2Path", p.partBSf2Path);
        if (p.partBCatalogId.isNotEmpty())
            obj->setProperty("partBCatalogId", p.partBCatalogId);
        obj->setProperty("partBBankName", p.partBBankName);
        obj->setProperty("partBBank", p.partBBank);
        obj->setProperty("partBPreset", p.partBPreset);
        obj->setProperty("partBAttack", p.partBAttack);
        obj->setProperty("partBDecay", p.partBDecay);
        obj->setProperty("partBSustain", p.partBSustain);
        obj->setProperty("partBRelease", p.partBRelease);
        obj->setProperty("partBCutoff", p.partBCutoff);
        obj->setProperty("partBResonance", p.partBResonance);
        obj->setProperty("partBCoarseTune", p.partBCoarseTune);
        obj->setProperty("partBFineTune", p.partBFineTune);
        obj->setProperty("partBLevel", p.partBLevel);
        obj->setProperty("partBPan", p.partBPan);
        obj->setProperty("partBLowNote", p.partBLowNote);
        obj->setProperty("partBHighNote", p.partBHighNote);
        obj->setProperty("partBVelocityCurve", p.partBVelocityCurve);
        obj->setProperty("partBVelocitySense", p.partBVelocitySense);
        writeAuxPart(obj.get(), "partC", p.partC);
        writeAuxPart(obj.get(), "partD", p.partD);
        if (!p.ccMap.empty()) {
            auto ccObj = std::make_unique<juce::DynamicObject>();
            for (const auto& [paramId, cc] : p.ccMap)
                ccObj->setProperty(paramId, cc);
            obj->setProperty("ccMap", juce::var(ccObj.release()));
        }
        obj->setProperty("createdAtMs", p.createdAtMs);
        return juce::var(obj.release());
    }

    static juce::String normalizedPath(const juce::String& path) {
        if (path.isEmpty())
            return {};
        return juce::File(path).getFullPathName().replaceCharacter('\\', '/');
    }

    static void readAuxPart(const juce::DynamicObject* obj, const juce::String& prefix,
                            UserSoundPatch::AuxPart& out) {
        out.enabled = static_cast<bool>(obj->getProperty(prefix + "Enabled"));
        out.sf2Path = obj->getProperty(prefix + "Sf2Path").toString();
        if (obj->hasProperty(prefix + "CatalogId"))
            out.catalogId = obj->getProperty(prefix + "CatalogId").toString().trim();
        out.bankName = obj->getProperty(prefix + "BankName").toString();
        out.bank = static_cast<int>(obj->getProperty(prefix + "Bank"));
        out.preset = static_cast<int>(obj->getProperty(prefix + "Preset"));
        auto readF = [obj, &prefix](const char* suffix, float& dst) {
            if (obj->hasProperty(prefix + suffix))
                dst = static_cast<float>(static_cast<double>(obj->getProperty(prefix + suffix)));
        };
        readF("Attack", out.attack);
        readF("Decay", out.decay);
        readF("Sustain", out.sustain);
        readF("Release", out.release);
        readF("Cutoff", out.cutoff);
        readF("Resonance", out.resonance);
        readF("CoarseTune", out.coarseTune);
        readF("FineTune", out.fineTune);
        readF("Level", out.level);
        readF("Pan", out.pan);
        if (obj->hasProperty(prefix + "LowNote"))
            out.lowNote = static_cast<int>(obj->getProperty(prefix + "LowNote"));
        if (obj->hasProperty(prefix + "HighNote"))
            out.highNote = static_cast<int>(obj->getProperty(prefix + "HighNote"));
        if (obj->hasProperty(prefix + "VelocityCurve"))
            out.velocityCurve = static_cast<int>(obj->getProperty(prefix + "VelocityCurve"));
        if (obj->hasProperty(prefix + "VelocitySense"))
            out.velocitySense = static_cast<float>(static_cast<double>(obj->getProperty(prefix + "VelocitySense")));
    }

    static void writeAuxPart(juce::DynamicObject* obj, const juce::String& prefix,
                             const UserSoundPatch::AuxPart& in) {
        obj->setProperty(prefix + "Enabled", in.enabled);
        obj->setProperty(prefix + "Sf2Path", in.sf2Path);
        if (in.catalogId.isNotEmpty())
            obj->setProperty(prefix + "CatalogId", in.catalogId);
        obj->setProperty(prefix + "BankName", in.bankName);
        obj->setProperty(prefix + "Bank", in.bank);
        obj->setProperty(prefix + "Preset", in.preset);
        obj->setProperty(prefix + "Attack", in.attack);
        obj->setProperty(prefix + "Decay", in.decay);
        obj->setProperty(prefix + "Sustain", in.sustain);
        obj->setProperty(prefix + "Release", in.release);
        obj->setProperty(prefix + "Cutoff", in.cutoff);
        obj->setProperty(prefix + "Resonance", in.resonance);
        obj->setProperty(prefix + "CoarseTune", in.coarseTune);
        obj->setProperty(prefix + "FineTune", in.fineTune);
        obj->setProperty(prefix + "Level", in.level);
        obj->setProperty(prefix + "Pan", in.pan);
        obj->setProperty(prefix + "LowNote", in.lowNote);
        obj->setProperty(prefix + "HighNote", in.highNote);
        obj->setProperty(prefix + "VelocityCurve", in.velocityCurve);
        obj->setProperty(prefix + "VelocitySense", in.velocitySense);
    }

    static void readPartFx(const juce::DynamicObject* obj, const juce::String& prefix,
                           UserSoundPatch::PartFx& fx) {
        auto readI = [obj, &prefix](const char* suffix, int& dst) {
            if (obj->hasProperty(prefix + suffix))
                dst = static_cast<int>(obj->getProperty(prefix + suffix));
        };
        auto readF = [obj, &prefix](const char* suffix, float& dst) {
            if (obj->hasProperty(prefix + suffix))
                dst = static_cast<float>(static_cast<double>(obj->getProperty(prefix + suffix)));
        };
        readI("_ampType", fx.ampType);
        readF("_ampDrive", fx.ampDrive);
        readF("_ampTone", fx.ampTone);
        readF("_ampMix", fx.ampMix);
        readF("_ampLevel", fx.ampLevel);
        readI("_chorusType", fx.chorusType);
        readF("_chorusMix", fx.chorusMix);
        readF("_chorusRate", fx.chorusRate);
        readF("_chorusDepth", fx.chorusDepth);
        readF("_chorusFeedback", fx.chorusFeedback);
        readI("_delayType", fx.delayType);
        readF("_delayMix", fx.delayMix);
        readF("_delayTimeMs", fx.delayTimeMs);
        readF("_delayFeedback", fx.delayFeedback);
        readF("_delayTone", fx.delayTone);
        readF("_eqLowFreq", fx.eqLowFreq);
        readF("_eqLowGainDb", fx.eqLowGainDb);
        readF("_eqMidFreq", fx.eqMidFreq);
        readF("_eqMidGainDb", fx.eqMidGainDb);
        readF("_eqHighFreq", fx.eqHighFreq);
        readF("_eqHighGainDb", fx.eqHighGainDb);
        readF("_reverbSend", fx.reverbSend);
    }

    static void writePartFx(juce::DynamicObject* obj, const juce::String& prefix,
                            const UserSoundPatch::PartFx& fx) {
        obj->setProperty(prefix + "_ampType", fx.ampType);
        obj->setProperty(prefix + "_ampDrive", fx.ampDrive);
        obj->setProperty(prefix + "_ampTone", fx.ampTone);
        obj->setProperty(prefix + "_ampMix", fx.ampMix);
        obj->setProperty(prefix + "_ampLevel", fx.ampLevel);
        obj->setProperty(prefix + "_chorusType", fx.chorusType);
        obj->setProperty(prefix + "_chorusMix", fx.chorusMix);
        obj->setProperty(prefix + "_chorusRate", fx.chorusRate);
        obj->setProperty(prefix + "_chorusDepth", fx.chorusDepth);
        obj->setProperty(prefix + "_chorusFeedback", fx.chorusFeedback);
        obj->setProperty(prefix + "_delayType", fx.delayType);
        obj->setProperty(prefix + "_delayMix", fx.delayMix);
        obj->setProperty(prefix + "_delayTimeMs", fx.delayTimeMs);
        obj->setProperty(prefix + "_delayFeedback", fx.delayFeedback);
        obj->setProperty(prefix + "_delayTone", fx.delayTone);
        obj->setProperty(prefix + "_eqLowFreq", fx.eqLowFreq);
        obj->setProperty(prefix + "_eqLowGainDb", fx.eqLowGainDb);
        obj->setProperty(prefix + "_eqMidFreq", fx.eqMidFreq);
        obj->setProperty(prefix + "_eqMidGainDb", fx.eqMidGainDb);
        obj->setProperty(prefix + "_eqHighFreq", fx.eqHighFreq);
        obj->setProperty(prefix + "_eqHighGainDb", fx.eqHighGainDb);
        obj->setProperty(prefix + "_reverbSend", fx.reverbSend);
    }

    static bool patchUsesFile(const UserSoundPatch& p, const juce::String& normalizedTarget) {
        if (normalizedPath(p.sf2Path).equalsIgnoreCase(normalizedTarget))
            return true;
        if (p.partBEnabled && normalizedPath(p.partBSf2Path).equalsIgnoreCase(normalizedTarget))
            return true;
        if (p.partC.enabled && normalizedPath(p.partC.sf2Path).equalsIgnoreCase(normalizedTarget))
            return true;
        if (p.partD.enabled && normalizedPath(p.partD.sf2Path).equalsIgnoreCase(normalizedTarget))
            return true;
        return false;
    }

    static juce::var bundledPatchEntries() {
        const auto parsed = juce::JSON::parse(
            juce::String::fromUTF8(kBundledUserPatchesJson, kBundledUserPatchesJsonSize));
        if (auto* obj = parsed.getDynamicObject())
            return obj->getProperty("patches");
        return {};
    }

    static bool isBundledPatchName(const juce::String& name) {
        const auto entries = bundledPatchEntries();
        if (const auto* arr = entries.getArray())
            for (const auto& entry : *arr)
                if (entry.getProperty("name", {}).toString().equalsIgnoreCase(name))
                    return true;
        return false;
    }

    void mergeBundledPatchesLocked(const juce::File& libraryRoot) {
        const auto entries = bundledPatchEntries();
        if (!entries.isArray())
            return;
        for (const auto& entry : *entries.getArray()) {
            auto p = patchFromVar(entry);
            if (p.id.isEmpty())
                continue;
            if (dismissedBundledNames.count(p.name.toLowerCase()) > 0)
                continue;
            bool exists = false;
            for (auto& cur : items) {
                if (cur.name.equalsIgnoreCase(p.name)) {
                    if (cur.description.isEmpty() && p.description.isNotEmpty())
                        cur.description = p.description;
                    if (cur.thumbnailId.isEmpty() && p.thumbnailId.isNotEmpty())
                        cur.thumbnailId = p.thumbnailId;
                    exists = true;
                    break;
                }
            }
            if (exists)
                continue;
            for (const auto& cur : items) {
                if (cur.id == p.id) {
                    p.id = "user_bundled_" + juce::String::toHexString(p.name.hashCode64());
                    break;
                }
            }
            resolvePortableSf2Path(libraryRoot, p.catalogId, p.bankName, p.sf2Path);
            if (p.partBEnabled)
                resolvePortableSf2Path(libraryRoot, p.partBCatalogId, p.partBBankName, p.partBSf2Path);
            if (p.partC.enabled)
                resolvePortableSf2Path(libraryRoot, p.partC.catalogId, p.partC.bankName, p.partC.sf2Path);
            if (p.partD.enabled)
                resolvePortableSf2Path(libraryRoot, p.partD.catalogId, p.partD.bankName, p.partD.sf2Path);
            const bool requiresInstalled = static_cast<bool>(entry.getProperty("requiresInstalledPack", false));
            if (requiresInstalled && !juce::File(p.sf2Path).existsAsFile())
                continue;
            items.push_back(std::move(p));
        }
    }

    mutable std::mutex mutex;
    juce::File rootDir;
    std::vector<UserSoundPatch> items;
    std::set<juce::String> dismissedBundledNames;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(UserSoundPatchStore)
};

} // namespace Fanfare
