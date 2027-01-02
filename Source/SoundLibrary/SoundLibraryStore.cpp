#include "SoundLibrary/SoundLibraryStore.h"

#include "SoundLibrary/SoundLibraryPaths.h"
#include "SoundLibrary/SoundLibrarySha256.h"

namespace Fanfare {

namespace {

juce::File appDataRoot() {
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("Fanfare");
}

juce::File scratchRoot() {
#if JUCE_WINDOWS
    const auto local = juce::SystemStats::getEnvironmentVariable("LOCALAPPDATA", {});
    if (local.isNotEmpty())
        return juce::File(local).getChildFile("Fanfare").getChildFile("Cache").getChildFile("tmp");
    return appDataRoot().getChildFile("Cache").getChildFile("tmp");
#elif JUCE_MAC
    return juce::File::getSpecialLocation(juce::File::userHomeDirectory)
        .getChildFile("Library")
        .getChildFile("Caches")
        .getChildFile("Fanfare")
        .getChildFile("tmp");
#else
    // Linux/other POSIX: honor XDG_CACHE_HOME, default ~/.cache/fanfare/tmp.
    const auto xdgCache = juce::SystemStats::getEnvironmentVariable("XDG_CACHE_HOME", {});
    if (xdgCache.isNotEmpty())
        return juce::File(xdgCache.unquoted()).getChildFile("fanfare").getChildFile("tmp");
    return juce::File::getSpecialLocation(juce::File::userHomeDirectory)
        .getChildFile(".cache")
        .getChildFile("fanfare")
        .getChildFile("tmp");
#endif
}

juce::var attributionToVar(const SoundAttribution& a) {
    auto* obj = new juce::DynamicObject();
    obj->setProperty("source", a.source);
    obj->setProperty("author", a.author);
    obj->setProperty("license", a.license);
    obj->setProperty("license_terms", a.licenseTerms);
    obj->setProperty("source_url", a.sourceUrl);
    obj->setProperty("media_title", a.mediaTitle);
    return juce::var(obj);
}

SoundAttribution attributionFromVar(const juce::var& v) {
    SoundAttribution a;
    if (auto* obj = v.getDynamicObject()) {
        a.source = obj->getProperty("source").toString();
        a.author = obj->getProperty("author").toString();
        a.license = obj->getProperty("license").toString();
        a.licenseTerms = obj->getProperty("license_terms").toString();
        a.sourceUrl = obj->getProperty("source_url").toString();
        a.mediaTitle = obj->getProperty("media_title").toString();
    }
    return a;
}

juce::String sanitiseFolderName(const juce::String& raw) {
    auto name = raw.trim();
    if (name.isEmpty())
        name = "Untitled";
    for (auto ch : juce::String("\\/:*?\"<>|"))
        name = name.replaceCharacter(ch, '-');
    return name;
}

juce::String relativeTo(const juce::File& root, const juce::File& f) {
    return f.getRelativePathFrom(root).replaceCharacter('\\', '/');
}

} // namespace

//==============================================================================
SoundLibraryStore& SoundLibraryStore::getInstance() {
    static SoundLibraryStore instance;
    static std::once_flag initialised;
    std::call_once(initialised, [] { instance.refresh(); });
    return instance;
}

juce::File SoundLibraryStore::libraryRoot() const {
    const auto root = soundLibraryStorageRoot();
    if (root.getFullPathName().isNotEmpty())
        return root.getFileName().equalsIgnoreCase("Library") ? root : root.getChildFile("Library");
#if JUCE_LINUX
    // XDG data home keeps multi-GB sample payloads out of ~/.config and does
    // not depend on xdg-user-dirs (which is often unset on stage/headless boxes).
    const auto xdgData = juce::SystemStats::getEnvironmentVariable("XDG_DATA_HOME", {});
    if (xdgData.isNotEmpty())
        return juce::File(xdgData.unquoted()).getChildFile("Fanfare").getChildFile("Library");
    return juce::File::getSpecialLocation(juce::File::userHomeDirectory)
        .getChildFile(".local")
        .getChildFile("share")
        .getChildFile("Fanfare")
        .getChildFile("Library");
#else
    return juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
        .getChildFile("Fanfare")
        .getChildFile("Library");
#endif
}

juce::File SoundLibraryStore::banksDirectory() const {
    return libraryRoot().getChildFile(StoreLayout::banksFolder);
}

juce::File SoundLibraryStore::cacheTmpDir() const {
    const auto root = soundLibraryStorageRoot();
    if (root.getFullPathName().isNotEmpty())
        return root.getChildFile("tmp");
    return scratchRoot();
}

juce::File SoundLibraryStore::manifestFile() const {
    return libraryRoot().getChildFile(StoreLayout::manifestName);
}

juce::File SoundLibraryStore::directoryFor(const SoundInstrument& inst) const {
    return libraryRoot()
        .getChildFile(sanitiseFolderName(soundCategoryLabel(inst.category)))
        .getChildFile(sanitiseFolderName(inst.id));
}

bool SoundLibraryStore::usesSharedBank(const SoundInstrument& inst) {
    if (!inst.isSoundFont() || inst.url.isEmpty())
        return false;
    int sharing = 0;
    for (const auto& other : SoundLibraryCatalog::getInstance().instruments())
        if (other.isSoundFont() && other.url == inst.url &&
            other.archiveMember == inst.archiveMember && ++sharing > 1)
            return true;
    return false;
}

juce::String SoundLibraryStore::sharedBankKey(const SoundInstrument& inst) {
    const auto source = inst.url + "|" + inst.archiveMember;
    return SoundLibrarySha256::hashHex(source.toRawUTF8(), (size_t)source.getNumBytesAsUTF8())
        .substring(0, 20);
}

juce::File SoundLibraryStore::patchFileFor(const SoundInstrument& inst) const {
    if (inst.isPkCubedBank()) {
        const auto fileName = inst.attribution.mediaTitle.isNotEmpty()
                                  ? inst.attribution.mediaTitle
                                  : (sanitiseFolderName(inst.id) + ".bin");
        return libraryRoot().getChildFile("pkcubed").getChildFile(fileName);
    }
    if (usesSharedBank(inst))
        return banksDirectory().getChildFile(sharedBankKey(inst) + ".sf2");
    return directoryFor(inst).getChildFile("patch.sf2");
}

bool SoundLibraryStore::rootIsWritable() const {
    auto root = libraryRoot();
    if (!root.isDirectory() && !root.createDirectory())
        return false;
    auto probe = root.getChildFile(".write_probe");
    const bool ok = probe.replaceWithText("probe");
    probe.deleteFile();
    return ok;
}

bool SoundLibraryStore::isInsideLibrary(const juce::File& f) const {
    const auto root = libraryRoot();
    return f.getFullPathName().isNotEmpty() && f != root && f.isAChildOf(root);
}

bool SoundLibraryStore::fileExistsCached(const juce::String& path) const {
    const auto now = juce::Time::getMillisecondCounter();
    auto it = existsCache.find(path);
    if (it != existsCache.end() &&
        (juce::int64)now - it->second.first < StoreLayout::existsCacheTtlMs)
        return it->second.second;
    const bool exists = juce::File(path).existsAsFile();
    existsCache[path] = {(juce::int64)now, exists};
    return exists;
}

//==============================================================================
void SoundLibraryStore::refresh() {
    const std::lock_guard<std::mutex> lock(recordsMutex);
    records.clear();
    existsCache.clear();

    const auto file = manifestFile();
    if (!file.existsAsFile()) {
        rebuildFromMetaFilesLocked();
        discoverLooseLocalSoundFontsLocked();
        return;
    }

    const auto parsed = juce::JSON::parse(file);
    auto* list = parsed.getProperty("instruments", {}).getArray();
    if (list == nullptr) {
        const auto backup = file.getSiblingFile(
            file.getFileNameWithoutExtension() + ".corrupt-" +
            juce::String(juce::Time::currentTimeMillis()) + ".json");
        file.copyFileTo(backup);
        DBG("SoundLibraryStore: corrupt manifest backed up to " << backup.getFullPathName());
        rebuildFromMetaFilesLocked();
        discoverLooseLocalSoundFontsLocked();
        return;
    }

    for (const auto& v : *list)
        records.push_back(recordFromVar(v));
    discoverLooseLocalSoundFontsLocked();
}

void SoundLibraryStore::discoverLooseLocalSoundFontsLocked() {
    std::set<juce::String> knownPaths;
    for (const auto& r : records) {
        if (r.primaryFile.isNotEmpty())
            knownPaths.insert(juce::File(r.primaryFile).getFullPathName().toLowerCase());
    }

    const auto root = libraryRoot();
    const auto banks = banksDirectory();
    const auto storageRoot = soundLibraryStorageRoot();

    juce::Array<juce::File> candidates;
    if (root.isDirectory())
        root.findChildFiles(candidates, juce::File::findFiles, true, "*.sf2");
    if (storageRoot.isDirectory() && storageRoot != root) {
        juce::Array<juce::File> topLevel;
        storageRoot.findChildFiles(topLevel, juce::File::findFiles, false, "*.sf2");
        candidates.addArray(topLevel);
    }

    auto inferCategoryToken = [](const juce::File& f) -> juce::String {
        const auto parentName = f.getParentDirectory().getFileName();
        for (int i = 0; i < (int)SoundCategory::Count; ++i) {
            const auto cat = (SoundCategory)i;
            if (parentName.equalsIgnoreCase(soundCategoryLabel(cat)) ||
                parentName.equalsIgnoreCase(soundCategoryToken(cat)))
                return soundCategoryToken(cat);
        }
        return soundCategoryToken(SoundCategory::PianoKeys);
    };

    for (const auto& f : candidates) {
        if (!f.existsAsFile() || f.getSize() <= 0)
            continue;
        if (banks.isDirectory() && (f == banks || f.isAChildOf(banks)))
            continue;

        const auto fullLower = f.getFullPathName().toLowerCase();
        if (knownPaths.count(fullLower) > 0)
            continue;
        knownPaths.insert(fullLower);

        const auto pathHash =
            SoundLibrarySha256::hashHex(fullLower.toRawUTF8(), (size_t)fullLower.getNumBytesAsUTF8())
                .substring(0, 12);

        InstalledInstrument rec;
        rec.id = "local-" + pathHash;
        rec.name = f.getFileNameWithoutExtension().replaceCharacter('_', ' ').trim();
        if (rec.name.isEmpty())
            rec.name = f.getFileName();
        rec.primaryFile = f.getFullPathName();
        rec.format = "sf2";
        rec.categoryToken = inferCategoryToken(f);
        rec.bytes = f.getSize();
        rec.installedAtMs = f.getLastModificationTime().toMilliseconds();
        rec.attribution.source = "Local SoundFont";
        rec.attribution.author = "On disk";
        rec.attribution.license = "Local file";
        rec.attribution.mediaTitle = f.getFileName();
        records.push_back(std::move(rec));
    }
}

void SoundLibraryStore::rebuildFromMetaFilesLocked() {
    const auto root = libraryRoot();
    if (!root.isDirectory())
        return;

    juce::Array<juce::File> metas;
    root.findChildFiles(metas, juce::File::findFiles, true, StoreLayout::metaName);
    for (const auto& meta : metas) {
        const auto parsedMeta = juce::JSON::parse(meta);
        auto* obj = parsedMeta.getDynamicObject();
        if (obj == nullptr)
            continue;

        InstalledInstrument r = recordFromVar(parsedMeta);
        const auto bankRelative = obj->getProperty("bank_file").toString();
        const auto patchName = obj->getProperty("primary_file").toString();
        const auto payload = bankRelative.isNotEmpty() ? root.getChildFile(bankRelative)
                                                       : meta.getSiblingFile(patchName);
        if (r.id.isEmpty() || !payload.existsAsFile())
            continue;
        r.primaryFile = payload.getFullPathName();
        r.metaFile = meta.getFullPathName();
        if (r.bytes == 0)
            r.bytes = payload.getSize();
        records.push_back(r);
    }

    if (!records.empty()) {
        juce::String error;
        if (!writeManifestLocked(error))
            DBG("SoundLibraryStore: could not persist rebuilt manifest: " << error);
    }
}

std::optional<InstalledInstrument> SoundLibraryStore::findInstalled(const juce::String& id) const {
    const std::lock_guard<std::mutex> lock(recordsMutex);
    for (const auto& r : records)
        if (r.id == id) {
            // A record whose payload vanished (user moved the folder) is stale.
            if (fileExistsCached(r.primaryFile))
                return r;
            return std::nullopt;
        }
    return std::nullopt;
}

std::vector<InstalledInstrument> SoundLibraryStore::installed() const {
    const std::lock_guard<std::mutex> lock(recordsMutex);
    return records;
}

int SoundLibraryStore::installedCount() const {
    const std::lock_guard<std::mutex> lock(recordsMutex);
    return (int)records.size();
}

//==============================================================================
bool SoundLibraryStore::installSharedBank(const SoundInstrument& inst, const juce::File& source,
                                          juce::File& bankFile, juce::String& error) {
    const std::lock_guard<std::mutex> bankLock(bankMutex);
    bankFile = patchFileFor(inst);

    const auto dir = bankFile.getParentDirectory();
    if (!dir.isDirectory() && !dir.createDirectory()) {
        error = "cannot create the shared bank folder";
        return false;
    }

    {
        const std::lock_guard<std::mutex> lock(recordsMutex);
        pendingBanks.insert(bankFile.getFullPathName());
    }

    if (bankFile.existsAsFile() && bankFile.getSize() == source.getSize())
        return true;

    const auto partial = bankFile.getSiblingFile(bankFile.getFileName() + ".part");
    partial.deleteFile();
    if (!source.copyFileTo(partial) || partial.getSize() != source.getSize()) {
        partial.deleteFile();
        error = "cannot copy the bank into the library";
        return false;
    }
    bankFile.deleteFile();
    if (!partial.moveFileTo(bankFile)) {
        partial.deleteFile();
        error = "cannot finalise the shared bank";
        return false;
    }
    return true;
}

bool SoundLibraryStore::recordInstalled(const SoundInstrument& inst, const juce::File& patchFile,
                                        const InstalledInstrument& details) {
    InstalledInstrument rec = details;
    const auto dir = directoryFor(inst);
    rec.id = inst.id;
    rec.name = inst.name;
    rec.primaryFile = patchFile.getFullPathName();
    rec.metaFile = dir.getChildFile(StoreLayout::metaName).getFullPathName();
    rec.format = inst.format;
    rec.categoryToken = soundCategoryToken(inst.category);
    rec.catalogVersion = SoundLibraryCatalog::getInstance().version();
    rec.attribution = inst.attribution;
    rec.bankIndex = inst.bankIndex;
    rec.presetIndex = inst.presetIndex;
    rec.sharedBank = patchFile.isAChildOf(banksDirectory());
    if (rec.installedAtMs == 0)
        rec.installedAtMs = juce::Time::currentTimeMillis();
    if (rec.bytes == 0 && patchFile.existsAsFile())
        rec.bytes = patchFile.getSize();

    if (dir.isDirectory() || dir.createDirectory()) {
        auto meta = varFromRecord(rec);
        if (auto* obj = meta.getDynamicObject()) {
            obj->setProperty("primary_file", patchFile.getFileName());
            obj->setProperty("bank_file",
                             rec.sharedBank ? relativeTo(libraryRoot(), patchFile) : juce::String());
        }
        dir.getChildFile(StoreLayout::metaName).replaceWithText(juce::JSON::toString(meta, true));
    }

    const std::lock_guard<std::mutex> lock(recordsMutex);
    bool replaced = false;
    for (auto& existing : records) {
        if (existing.id == rec.id) {
            existing = rec;
            replaced = true;
            break;
        }
    }
    if (!replaced)
        records.push_back(rec);
    existsCache.erase(rec.primaryFile);
    pendingBanks.erase(rec.primaryFile);

    juce::String error;
    if (!writeManifestLocked(error)) {
        DBG("SoundLibraryStore: failed to write installed manifest: " << error);
        return false;
    }
    return true;
}

bool SoundLibraryStore::referencedByOtherLocked(const juce::File& f, const juce::String& exceptId) const {
    for (const auto& r : records) {
        if (r.id == exceptId)
            continue;
        const juce::File other(r.primaryFile);
        if (other == f || other.isAChildOf(f))
            return true;
    }
    return pendingBanks.count(f.getFullPathName()) > 0;
}

int SoundLibraryStore::sharedBankReferenceCount(const juce::String& primaryFilePath) const {
    if (primaryFilePath.isEmpty())
        return 0;
    const juce::File target(primaryFilePath);
    const std::lock_guard<std::mutex> lock(recordsMutex);
    int count = 0;
    for (const auto& r : records) {
        if (juce::File(r.primaryFile) == target)
            ++count;
    }
    return count;
}

bool SoundLibraryStore::removeInstalled(const juce::String& id) {
    const std::lock_guard<std::mutex> bankLock(bankMutex);
    juce::File payload;
    juce::File folderToDelete;
    juce::File bankToDelete;
    {
        const std::lock_guard<std::mutex> lock(recordsMutex);
        size_t index = records.size();
        for (size_t i = 0; i < records.size(); ++i)
            if (records[i].id == id)
                index = i;
        if (index == records.size())
            return false;

        const auto rec = records[index];
        records.erase(records.begin() + (long)index);
        existsCache.erase(rec.primaryFile);

        payload = juce::File(rec.primaryFile);
        const bool isLooseLocal = rec.metaFile.isEmpty() && rec.id.startsWith("local-");
        if (isLooseLocal) {
            const auto storageRoot = soundLibraryStorageRoot();
            const bool inStorage =
                storageRoot.getFullPathName().isNotEmpty() && payload.isAChildOf(storageRoot);
            if ((isInsideLibrary(payload) || inStorage) && !referencedByOtherLocked(payload, id))
                bankToDelete = payload;
        } else if (rec.sharedBank && isInsideLibrary(payload)) {
            if (!referencedByOtherLocked(payload, id))
                bankToDelete = payload;
        } else if (isInsideLibrary(payload.getParentDirectory()) &&
                   payload.getParentDirectory() != banksDirectory() &&
                   !referencedByOtherLocked(payload.getParentDirectory(), id)) {
            folderToDelete = payload.getParentDirectory();
        }

        const auto metaDir = juce::File(rec.metaFile).getParentDirectory();
        if (isInsideLibrary(metaDir) && metaDir != banksDirectory() &&
            !referencedByOtherLocked(metaDir, id))
            juce::File(rec.metaFile).deleteFile();
        if (isInsideLibrary(metaDir) && metaDir.isDirectory() &&
            metaDir.getNumberOfChildFiles(juce::File::findFilesAndDirectories) == 0)
            metaDir.deleteFile();

        juce::String error;
        if (!writeManifestLocked(error))
            DBG("SoundLibraryStore: manifest write failed after remove: " << error);
    }

    if (folderToDelete != juce::File() && folderToDelete.isDirectory())
        folderToDelete.deleteRecursively();
    if (bankToDelete != juce::File())
        bankToDelete.deleteFile();
    return true;
}

int SoundLibraryStore::removeSharedBank(const juce::String& primaryFilePath) {
    if (primaryFilePath.isEmpty())
        return 0;

    const std::lock_guard<std::mutex> bankLock(bankMutex);
    const juce::File target(primaryFilePath);
    std::vector<InstalledInstrument> removedRecords;
    juce::File bankToDelete;
    {
        const std::lock_guard<std::mutex> lock(recordsMutex);
        for (auto it = records.begin(); it != records.end();) {
            if (juce::File(it->primaryFile) == target) {
                removedRecords.push_back(*it);
                existsCache.erase(it->primaryFile);
                it = records.erase(it);
            } else {
                ++it;
            }
        }
        if (removedRecords.empty())
            return 0;

        existsCache.erase(target.getFullPathName());

        for (const auto& rec : removedRecords) {
            const juce::File metaFile(rec.metaFile);
            const auto metaDir = metaFile.getParentDirectory();
            if (isInsideLibrary(metaDir) && metaDir != banksDirectory() &&
                !referencedByOtherLocked(metaDir, {})) {
                metaFile.deleteFile();
                if (metaDir.isDirectory() &&
                    metaDir.getNumberOfChildFiles(juce::File::findFilesAndDirectories) == 0) {
                    metaDir.deleteFile();
                }
            }
        }

        if (isInsideLibrary(target) && !referencedByOtherLocked(target, {}))
            bankToDelete = target;

        juce::String error;
        if (!writeManifestLocked(error))
            DBG("SoundLibraryStore: manifest write failed after removeSharedBank: " << error);
    }

    if (bankToDelete != juce::File() && bankToDelete.existsAsFile())
        bankToDelete.deleteFile();
    return (int)removedRecords.size();
}

bool SoundLibraryStore::writeManifestLocked(juce::String& error) const {
    auto root = libraryRoot();
    if (!root.isDirectory() && !root.createDirectory()) {
        error = "cannot create library folder: " + root.getFullPathName();
        return false;
    }

    juce::Array<juce::var> list;
    for (const auto& r : records) {
        if (r.metaFile.isEmpty() && r.id.startsWith("local-"))
            continue;
        list.add(varFromRecord(r));
    }

    auto* rootObj = new juce::DynamicObject();
    rootObj->setProperty("format", StoreLayout::manifestFormat);
    rootObj->setProperty("catalog_version", SoundLibraryCatalog::getInstance().version());
    rootObj->setProperty("updated_at_ms", juce::Time::currentTimeMillis());
    rootObj->setProperty("instruments", list);
    const auto text = juce::JSON::toString(juce::var(rootObj));

    const auto file = manifestFile();
    const auto staged = file.getSiblingFile(file.getFileName() + ".tmp");
    {
        juce::FileOutputStream out(staged);
        if (!out.openedOk()) {
            error = "cannot write " + staged.getFullPathName();
            return false;
        }
        out.setPosition(0);
        out.truncate();
        out.writeText(text, false, false, "\n");
        out.flush();
        if (out.getStatus().failed()) {
            error = "cannot write " + staged.getFullPathName();
            staged.deleteFile();
            return false;
        }
    }

    const bool swapped = file.existsAsFile() ? staged.replaceFileIn(file) : staged.moveFileTo(file);
    if (!swapped) {
        staged.deleteFile();
        error = "cannot replace " + file.getFullPathName();
        return false;
    }
    return true;
}

InstalledInstrument SoundLibraryStore::recordFromVar(const juce::var& v) {
    InstalledInstrument r;
    if (auto* obj = v.getDynamicObject()) {
        r.id = obj->getProperty("id").toString();
        r.name = obj->getProperty("name").toString();
        r.primaryFile = obj->getProperty("primary_file").toString();
        r.metaFile = obj->getProperty("meta_file").toString();
        r.format = obj->getProperty("format").toString();
        r.categoryToken = obj->getProperty("category").toString();
        r.catalogVersion = obj->getProperty("catalog_version").toString();
        r.bytes = (juce::int64)obj->getProperty("bytes");
        r.installedAtMs = (juce::int64)obj->getProperty("installed_at_ms");
        r.rootNote = (int)obj->getProperty("root_note");
        r.hasLoop = (bool)obj->getProperty("has_loop");
        r.loopStart = (juce::int64)obj->getProperty("loop_start");
        r.loopEnd = (juce::int64)obj->getProperty("loop_end");
        r.loopMode = (int)obj->getProperty("loop_mode");
        r.sampleRate = (double)obj->getProperty("sample_rate");
        r.bankIndex = (int)obj->getProperty("bank_index");
        r.presetIndex = (int)obj->getProperty("preset_index");
        r.sharedBank = (bool)obj->getProperty("shared_bank");
        r.attribution = attributionFromVar(obj->getProperty("attribution"));
    }
    return r;
}

juce::var SoundLibraryStore::varFromRecord(const InstalledInstrument& r) {
    auto* obj = new juce::DynamicObject();
    obj->setProperty("id", r.id);
    obj->setProperty("name", r.name);
    obj->setProperty("primary_file", r.primaryFile);
    obj->setProperty("meta_file", r.metaFile);
    obj->setProperty("format", r.format);
    obj->setProperty("category", r.categoryToken);
    obj->setProperty("catalog_version", r.catalogVersion);
    obj->setProperty("bytes", r.bytes);
    obj->setProperty("installed_at_ms", r.installedAtMs);
    obj->setProperty("root_note", r.rootNote);
    obj->setProperty("has_loop", r.hasLoop);
    obj->setProperty("loop_start", r.loopStart);
    obj->setProperty("loop_end", r.loopEnd);
    obj->setProperty("loop_mode", r.loopMode);
    obj->setProperty("sample_rate", r.sampleRate);
    obj->setProperty("bank_index", r.bankIndex);
    obj->setProperty("preset_index", r.presetIndex);
    obj->setProperty("shared_bank", r.sharedBank);
    obj->setProperty("attribution", attributionToVar(r.attribution));
    return juce::var(obj);
}

bool SoundLibraryStore::loadPatch(const SoundInstrument& inst, SoundLibraryPatch& out) const {
    out = {};
    const auto rec = findInstalled(inst.id);
    if (!rec.has_value()) {
        // Fall back to probing the expected location so a hand-copied library
        // still loads even when the registry is missing an entry.
        auto probe = patchFileFor(inst);
        if (!probe.existsAsFile())
            return false;
        out.file = probe;
        out.displayName = inst.name;
        out.bankIndex = inst.bankIndex;
        out.presetIndex = inst.presetIndex;
        out.sharedBank = usesSharedBank(inst);
        return true;
    }

    out.file = juce::File(rec->primaryFile);
    if (!out.file.existsAsFile())
        return false;
    out.displayName = rec->name.isNotEmpty() ? rec->name : inst.name;
    out.rootNote = rec->rootNote > 0 ? rec->rootNote : 60;
    out.hasLoop = rec->hasLoop;
    out.loopStartSeconds = rec->sampleRate > 0.0 ? (double)rec->loopStart / rec->sampleRate : 0.0;
    out.loopEndSeconds = rec->sampleRate > 0.0 ? (double)rec->loopEnd / rec->sampleRate : 0.0;
    out.bankIndex = inst.bankIndex;
    out.presetIndex = inst.presetIndex;
    out.sharedBank = rec->sharedBank;
    return true;
}

} // namespace Fanfare