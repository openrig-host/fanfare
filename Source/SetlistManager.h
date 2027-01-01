#pragma once

#include <JuceHeader.h>
#include <algorithm>
#include <optional>
#include <vector>
#include "FanfareEngine.h"
#include "AppSettings.h"
#include "RigLibrary.h"
#include "RigBuilder.h"
#include "RigSerializer.h"

namespace Fanfare {

class SetlistPreloaderThread : public juce::Thread {
public:
    SetlistPreloaderThread(FanfareEngine* e)
        : juce::Thread("Setlist Preloader"), engine(e) {}

    ~SetlistPreloaderThread() override {
        if (isThreadRunning()) {
            signalThreadShouldExit();
            requestSignal();
            stopThread(5000);
        }
    }

    // (Re)target the preload. Safe to call any time, even while a build is in
    // flight: the in-flight build is invalidated and the latest target wins
    // once the current build finishes. Never restarts a running thread.
    void preloadSetup(const juce::File& file) {
        if (engine == nullptr) return;
        const std::uint64_t gen = engine->beginPreloadGeneration();
        bool accepted = false;
        {
            const juce::ScopedLock sl(targetLock);
            if (gen > highestGeneration) {
                highestGeneration = gen;
                cancelFlag.store(true);          // any in-flight build result is now stale
                pendingGeneration = gen;
                pendingTarget = file;
                hasPendingTarget = file.existsAsFile();
                accepted = true;
            }
        }
        if (!accepted)
            return;
        isPreloaded = false;
        isPreloadFailed = false;
        requestSignal();
        if (!isThreadRunning())
            startThread(juce::Thread::Priority::normal);
        triggerChangeCallback();
    }

    // Cancel the current/queued preload. Does not kill the worker thread (the
    // destructor does that), so re-preloading later never races a restart.
    void stopPreloading() {
        std::uint64_t gen = 0;
        if (engine != nullptr)
            gen = engine->invalidatePreloadGeneration();
        bool accepted = false;
        {
            const juce::ScopedLock sl(targetLock);
            if (gen == 0 || gen > highestGeneration) {
                if (gen > highestGeneration)
                    highestGeneration = gen;
                cancelFlag.store(true);
                pendingGeneration = 0;
                activeGeneration = 0;
                hasPendingTarget = false;
                pendingTarget = juce::File{};
                setupFile = juce::File{};
                accepted = true;
            }
        }
        if (!accepted)
            return;
        isPreloaded = false;
        isPreloadFailed = false;
        requestSignal();
        triggerChangeCallback();
    }

    void run() override {
        if (engine != nullptr)
            engine->applyBackgroundThreadTuning();
        while (!threadShouldExit()) {
            juce::File target;
            std::uint64_t myGen = 0;
            {
                const juce::ScopedLock sl(targetLock);
                if (hasPendingTarget) {
                    target = pendingTarget;
                    setupFile = target;
                    myGen = pendingGeneration;
                    activeGeneration = myGen;
                    hasPendingTarget = false;
                    cancelFlag.store(false); // fresh build
                }
            }

            if (target == juce::File{} || myGen == 0) {
                targetChanged.wait(100); // idle until a new target arrives
                continue;
            }

            if (engine == nullptr) break;

            isBuilding = true;
            triggerChangeCallback();

            if (threadShouldExit() || cancelFlag.load()) { isBuilding = false; continue; }

            if (!target.existsAsFile()) {
                isPreloadFailed = true;
                isBuilding = false;
                triggerChangeCallback();
                continue;
            }
            const juce::String rawJson = target.loadFileAsString();
            if (rawJson.trim().isEmpty()) {
                isPreloadFailed = true;
                isBuilding = false;
                triggerChangeCallback();
                continue;
            }
            const juce::String contentHash = FanfareEngine::computeRigContentHash(rawJson);
            auto loaded = RigSerializer::loadFromString(rawJson);
            if (threadShouldExit() || cancelFlag.load()) { isBuilding = false; continue; }
            if (!loaded.ok) {
                isPreloadFailed = true;
                isBuilding = false;
                triggerChangeCallback();
                continue;
            }

            bool isFresh = (bool)loaded.rig.getProperty("freshBuild", false);
            if (isFresh) {
                // Setups marked freshBuild require clean-slate isolation (unloading prior plugins
                // before build), so do not preload in the background while the active song plays.
                isBuilding = false;
                triggerChangeCallback();
                continue;
            }

            // Build into a private per-request PreloadBatch so an aborted or
            // superseded build can never mutate or poison the engine cache.
            FanfareEngine::PreloadBatch batch;
            batch.generation = myGen;
            batch.sourceFile = target;
            batch.contentHash = contentHash;
            auto buildResult = RigBuilder::build(*engine, loaded.rig, nullptr, true,
                [this]() { return threadShouldExit() || cancelFlag.load(); }, &batch);

            if (onBeforeCommitBatch)
                onBeforeCommitBatch();

            if (threadShouldExit() || cancelFlag.load()) {
                isBuilding = false;
                continue;
            }

            const bool committed = engine->commitPreloadedBatch(std::move(batch));
            if (committed) {
                if (!buildResult.ok)
                    isPreloadFailed = true;
                else
                    isPreloaded = true;
            }
            isBuilding = false;
            triggerChangeCallback();
        }
    }

    bool isPreloading() const { return isBuilding.load(); }
    bool getIsPreloaded() const { return isPreloaded; }
    bool getIsPreloadFailed() const { return isPreloadFailed; }
    juce::File getSetupFile() const {
        const juce::ScopedLock sl(targetLock);
        return setupFile;
    }

    juce::File getRequestedFile() const {
        const juce::ScopedLock sl(targetLock);
        return hasPendingTarget ? pendingTarget : setupFile;
    }

    std::function<void()> onStateChanged;
    std::function<void()> onBeforeCommitBatch; // Optional test barrier before atomic batch commit

private:
    void requestSignal() { targetChanged.signal(); }
    void triggerChangeCallback() {
        if (onStateChanged) {
            juce::WeakReference<SetlistPreloaderThread> safe(this);
            juce::MessageManager::getInstance()->callAsync([safe]() {
                if (safe.get() != nullptr && safe->onStateChanged)
                    safe->onStateChanged();
            });
        }
    }

    FanfareEngine* engine;
    mutable juce::CriticalSection targetLock;
    std::uint64_t highestGeneration = 0;
    std::uint64_t pendingGeneration = 0;
    std::uint64_t activeGeneration = 0;
    juce::File pendingTarget;
    bool hasPendingTarget = false;
    juce::File setupFile;
    juce::WaitableEvent targetChanged;
    std::atomic<bool> cancelFlag{false};
    std::atomic<bool> isBuilding{false};
    std::atomic<bool> isPreloaded{false};
    std::atomic<bool> isPreloadFailed{false};

    JUCE_DECLARE_WEAK_REFERENCEABLE(SetlistPreloaderThread)
};

class SetlistManager : public juce::ChangeBroadcaster {
public:
    static SetlistManager& getInstance() {
        static SetlistManager instance;
        return instance;
    }

    void setEngine(FanfareEngine* newEngine) {
        if (preloaderThread)
            preloaderThread->stopPreloading(); // cancel any in-flight build first
        engine = newEngine;
        preloaderThread = std::make_unique<SetlistPreloaderThread>(engine);
        preloaderThread->onStateChanged = [this]() {
            sendChangeMessage();
        };
    }

    bool isPreloading() const {
        return preloaderThread && preloaderThread->getRequestedFile() == getNextPreloadTarget()
            && preloaderThread->isPreloading();
    }
    bool isPreloaded() const {
        return preloaderThread && preloaderThread->getSetupFile() == getNextPreloadTarget()
            && preloaderThread->getIsPreloaded();
    }
    bool isPreloadFailed() const {
        return preloaderThread && preloaderThread->getSetupFile() == getNextPreloadTarget()
            && preloaderThread->getIsPreloadFailed();
    }
    juce::String getPreloadSetupName() const {
        return preloaderThread ? preloaderThread->getSetupFile().getFileNameWithoutExtension() : "";
    }

    // Ensure background preloading never races an active rig load, and discard
    // any cached preload if the user is loading a different file than what was
    // preloaded.
    void prepareForRigLoad(const juce::File& targetFile) {
        songLoadInProgress = true;
        if (!preloaderThread)
            return;
        const bool exactMatchReady =
            !preloaderThread->isPreloading() &&
            preloaderThread->getIsPreloaded() &&
            targetFile != juce::File{} &&
            preloaderThread->getSetupFile() == targetFile;
        if (!exactMatchReady) {
            preloaderThread->stopPreloading();
            if (engine != nullptr)
                engine->clearPreloadedCache();
        }
    }

    void finishRigLoad() {
        // Even a matching warm build is now consumed. A repeated song may
        // be the very next entry, so invalidate the old readiness indication.
        if (preloaderThread)
            preloaderThread->stopPreloading();
        songLoadInProgress = false;
        listChanged();
    }

    struct Entry {
        juce::File file;
        juce::Uuid id;
    };

    std::vector<Entry> getEntries() const {
        const juce::ScopedLock sl(setupsLock);
        return entries;
    }

    juce::Array<juce::File> getSetupsSnapshot() const {
        const juce::ScopedLock sl(setupsLock);
        juce::Array<juce::File> files;
        for (const auto& entry : entries)
            files.add(entry.file);
        return files;
    }

    int getActiveIndex() const {
        const juce::ScopedLock sl(setupsLock);
        return indexOfActive();
    }

    std::optional<Entry> getEntry(int index) const {
        const juce::ScopedLock sl(setupsLock);
        if (juce::isPositiveAndBelow(index, (int)entries.size()))
            return entries[(size_t)index];
        return std::nullopt;
    }

    int getEntryIndex(const juce::Uuid& id) const {
        const juce::ScopedLock sl(setupsLock);
        return findEntry(id);
    }

    void addSetup(const juce::File& file) {
        if (!file.existsAsFile())
            return;
        {
            const juce::ScopedLock sl(setupsLock);
            entries.push_back({file, {}});
        }
        listChanged();
    }

    void replaceEntry(const juce::Uuid& id, const juce::File& file) {
        if (!file.existsAsFile())
            return;
        {
            const juce::ScopedLock sl(setupsLock);
            const int index = findEntry(id);
            if (index < 0)
                return;
            if (index == indexOfActive()) {
                activeEntry.reset();
                resumeIndex = index - 1;
            }
            entries[(size_t)index] = {file, {}};
        }
        listChanged();
    }

    void removeSetup(int index) {
        {
            const juce::ScopedLock sl(setupsLock);
            if (!juce::isPositiveAndBelow(index, (int)entries.size()))
                return;
            // When the playing entry is removed, keep the cursor immediately
            // before its old position so Next still reaches the following song.
            if (index == indexOfActive()) {
                activeEntry.reset();
                resumeIndex = index - 1;
            } else if (!activeEntry && index <= resumeIndex) {
                --resumeIndex;
            }
            entries.erase(entries.begin() + index);
        }
        listChanged();
    }

    void clearSetlist() { replaceList({}, {}); }

    void moveSetupUp(int index) { moveSetup(index, index - 1); }
    void moveSetupDown(int index) { moveSetup(index, index + 1); }

    void setActiveEntry(const juce::Uuid& id) {
        {
            const juce::ScopedLock sl(setupsLock);
            if (findEntry(id) < 0)
                return;
            activeEntry = id;
            resumeIndex = -1;
        }
        listChanged();
    }

    juce::File getPlayingFile() const {
        const juce::ScopedLock sl(setupsLock);
        return playingFile;
    }

    void setPlayingFile(const juce::File& file) {
        {
            const juce::ScopedLock sl(setupsLock);
            playingFile = file;
        }
        sendChangeMessage();
    }

    void songMoved(const juce::File& oldFile, const juce::File& newFile) {
        auto& settings = AppSettings::getInstance();
        auto moves = juce::JSON::parse(settings.getString("setlistSongMoves"));
        if (!moves.isObject())
            moves = juce::var(new juce::DynamicObject());
        moves.getDynamicObject()->setProperty(oldFile.getFullPathName(), newFile.getFullPathName());
        settings.setString("setlistSongMoves", juce::JSON::toString(moves, true));
        bool changed = false;
        {
            const juce::ScopedLock sl(setupsLock);
            if (playingFile == oldFile)
                playingFile = newFile;
            for (auto& entry : entries) {
                if (entry.file == oldFile) {
                    entry.file = newFile;
                    changed = true;
                }
            }
        }
        if (changed)
            listChanged();
    }

    int getStepIndex(int delta) const {
        const juce::ScopedLock sl(setupsLock);
        const int active = indexOfActive();
        const int anchor = active >= 0 ? active : resumeIndex;
        if (delta == 1 && anchor + 1 < (int)entries.size())
            return anchor + 1;
        if (delta == -1 && active > 0)
            return active - 1;
        return -1;
    }

    juce::File getNextPreloadTarget() const {
        const juce::ScopedLock sl(setupsLock);
        const int index = getStepIndex(1);
        return index >= 0 ? entries[(size_t)index].file : juce::File{};
    }

    // Early versions kept top-bar assignments in settings and used empty
    // positions for layout. Import only assigned positions as list entries.
    void importAssignments(const juce::StringArray& paths) {
        std::vector<Entry> loaded;
        for (const auto& path : paths)
            if (path.isNotEmpty())
                loaded.push_back({resolveSongPath(path), {}});
        replaceList(std::move(loaded), {});
    }

    bool saveSetlist(const juce::File& file) {
        juce::DynamicObject::Ptr obj = new juce::DynamicObject();
        juce::Array<juce::var> paths;
        const auto songsDir = RigLibrary::getSongsDirectory();
        for (const auto& entry : getEntries())
            paths.add(entry.file.getRelativePathFrom(songsDir));
        obj->setProperty("setups", paths);

        // This file stores the show order. The current position belongs to
        // the running session and is deliberately omitted when saving.
        if (!RigSerializer::save(file, juce::JSON::toString(juce::var(obj.get()))))
            return false;

        {
            const juce::ScopedLock sl(setupsLock);
            currentSetlistFile = file;
        }
        sendChangeMessage();
        return true;
    }

    bool loadSetlist(const juce::File& file) {
        if (!file.existsAsFile())
            return false;

        auto parsed = juce::JSON::parse(file);
        auto* object = parsed.getDynamicObject();
        if (object == nullptr)
            return false;

        std::vector<Entry> loaded;
        const auto addPath = [&](const juce::var& value) {
            if (value.isString() && value.toString().isNotEmpty())
                loaded.push_back({resolveSongPath(value.toString()), {}});
        };
        const auto paths = object->getProperty("setups");
        if (const auto* array = paths.getArray()) {
            for (const auto& path : *array)
                addPath(path);
            replaceList(std::move(loaded), file);
            return true;
        }
        if (file.hasFileExtension("orset")) {
            for (int i = 0; i < FanfareConstants::kNumSetupButtons; ++i)
                addPath(object->getProperty("setup_" + juce::String(i)));
            replaceList(std::move(loaded), {});
            return true;
        }
        return false;
    }

    juce::File getCurrentSetlistFile() const {
        const juce::ScopedLock sl(setupsLock);
        return currentSetlistFile;
    }

    juce::String sessionState() const {
        const juce::ScopedLock sl(setupsLock);
        juce::DynamicObject::Ptr obj = new juce::DynamicObject();
        juce::Array<juce::var> paths;
        for (const auto& entry : entries)
            paths.add(entry.file.getFullPathName());
        obj->setProperty("entries", paths);
        obj->setProperty("file", currentSetlistFile.getFullPathName());
        obj->setProperty("active", indexOfActive());
        obj->setProperty("resume", resumeIndex);
        return juce::JSON::toString(juce::var(obj.get()), true);
    }

    bool restoreSession(const juce::String& state) {
        const auto parsed = juce::JSON::parse(state);
        const auto paths = parsed.getProperty("entries", {});
        const auto* array = paths.getArray();
        if (array == nullptr)
            return false;

        {
            const juce::ScopedLock sl(setupsLock);
            entries.clear();
            for (const auto& path : *array)
                if (path.isString() && path.toString().isNotEmpty())
                    entries.push_back({resolveSongPath(path.toString()), {}});
            currentSetlistFile = juce::File(parsed.getProperty("file", "").toString());
            activeEntry.reset();
            const int active = parsed.getProperty("active", -1);
            if (juce::isPositiveAndBelow(active, (int)entries.size()))
                activeEntry = entries[(size_t)active].id;
            resumeIndex = juce::jlimit(-1, (int)entries.size() - 1,
                                       (int)parsed.getProperty("resume", -1));
        }
        listChanged();
        return true;
    }

    void triggerPreloadOfNext() {
        if (songLoadInProgress || engine == nullptr || preloaderThread == nullptr)
            return;

        const auto nextFile = getNextPreloadTarget();
        if (nextFile.existsAsFile()) {
            if (nextFile != preloaderThread->getRequestedFile())
                preloaderThread->preloadSetup(nextFile);
        } else {
            preloaderThread->stopPreloading();
            engine->clearPreloadedCache();
        }
    }

private:
    int findEntry(const juce::Uuid& id) const {
        const auto it = std::find_if(entries.begin(), entries.end(),
                                    [&](const auto& entry) { return entry.id == id; });
        return it == entries.end() ? -1 : (int)std::distance(entries.begin(), it);
    }

    int indexOfActive() const { return activeEntry ? findEntry(*activeEntry) : -1; }

    void moveSetup(int source, int destination) {
        {
            const juce::ScopedLock sl(setupsLock);
            if (!juce::isPositiveAndBelow(source, (int)entries.size())
                || !juce::isPositiveAndBelow(destination, (int)entries.size()))
                return;
            std::swap(entries[(size_t)source], entries[(size_t)destination]);
        }
        listChanged();
    }

    void replaceList(std::vector<Entry> replacement, const juce::File& file) {
        {
            const juce::ScopedLock sl(setupsLock);
            entries = std::move(replacement);
            activeEntry.reset();
            resumeIndex = -1;
            currentSetlistFile = file;
        }
        listChanged();
    }

    void listChanged() {
        triggerPreloadOfNext();
        sendChangeMessage();
    }

    static juce::File resolveSongPath(const juce::String& path) {
        const auto original = juce::File::isAbsolutePath(path) ? juce::File(path)
                                    : RigLibrary::getSongsDirectory().getChildFile(path);
        if (original.existsAsFile())
            return original;
        const auto moves = juce::JSON::parse(AppSettings::getInstance().getString("setlistSongMoves"));
        juce::StringArray visited;
        auto candidate = original;
        while (!visited.contains(candidate.getFullPathName())) {
            visited.add(candidate.getFullPathName());
            const auto moved = moves.getProperty(candidate.getFullPathName(), "").toString();
            if (!juce::File::isAbsolutePath(moved))
                break;
            candidate = juce::File(moved);
            if (candidate.existsAsFile())
                return candidate;
        }
        return original;
    }


    SetlistManager() {
        preloaderThread = std::make_unique<SetlistPreloaderThread>(nullptr);
        preloaderThread->onStateChanged = [this]() {
            sendChangeMessage();
        };
    }
    ~SetlistManager() override {
        if (preloaderThread)
            preloaderThread->stopPreloading();
    }

    FanfareEngine* engine = nullptr;
    std::unique_ptr<SetlistPreloaderThread> preloaderThread;
    mutable juce::CriticalSection setupsLock;
    std::vector<Entry> entries;
    std::optional<juce::Uuid> activeEntry;
    int resumeIndex = -1;
    juce::File currentSetlistFile, playingFile;
    bool songLoadInProgress = false; // message thread

    JUCE_DECLARE_NON_COPYABLE(SetlistManager)
};

} // namespace Fanfare
