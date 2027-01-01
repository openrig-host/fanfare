#pragma once

#include <JuceHeader.h>
#include <atomic>
#include <cstdint>
#include "Logger.h"
#include "FanfareEngine.h"
#include "RigBuilder.h"
#include "RigSerializer.h"

namespace Fanfare {

/**
    RigTransitioner
    ---------------
    Loads and prepares a song off the audio thread. Mutations run on the
    message thread and report their actual outcome. Clean Slate clears the
    previous rack before preparation, so a later failure may leave it unavailable.
*/
class RigTransitioner : public juce::Thread {
public:
    enum class Outcome { applied, failed, cancelled };
    enum class PreviousRack { retained, cleared, unknown };

    struct Result {
        Outcome outcome;
        juce::String message;
        PreviousRack previousRack = PreviousRack::retained;
        std::vector<RigBuilder::FailedEntry> failedPlugins{};
        std::uint64_t requestId = 0;
        std::uint64_t committedRackId = 0;
    };

    struct Callbacks {
        // Both callbacks run on the message thread.
        std::function<void(juce::String)> onProgress;
        std::function<void(const Result&)> onComplete;
    };

    RigTransitioner(FanfareEngine &e)
        : juce::Thread("OpenRig Transitioner"), engine(e) {}

    ~RigTransitioner() override {
        aliveFlag->store(false, std::memory_order_release);
        stopTransition();
    }

    bool isBusy() const { return isThreadRunning(); }

    /** Request cancellation from the UI without waiting for the transition to finish. */
    void requestCancel() {
        const juce::ScopedLock sl(stateLock);
        if (currentRun)
            currentRun->cancelRequested.store(true, std::memory_order_release);
        signalThreadShouldExit();
    }

    /** Begin an async transition to a rig file. Call from the message thread. */
    void transitionToFile(const juce::File &file, Callbacks cbs) {
        jassert(juce::MessageManager::getInstance()->isThisTheMessageThread());
        if (isThreadRunning())
            return;
        auto st = std::make_shared<RunState>();
        st->requestId = nextRequestId.fetch_add(1, std::memory_order_acq_rel);
        st->engine = &engine;
        st->engineAlive = engine.getAliveToken();
        st->alive = aliveFlag;
        st->useFile = true;
        st->sourceFile = file;
        st->callbacks = std::move(cbs);
        {
            juce::ScopedLock sl(stateLock);
            currentRun = st;
        }
        startThread();
    }

    /** Begin an async transition from a JSON string. Call from the message thread. */
    void transitionToJson(const juce::String &json, Callbacks cbs) {
        jassert(juce::MessageManager::getInstance()->isThisTheMessageThread());
        if (isThreadRunning())
            return;
        auto st = std::make_shared<RunState>();
        st->requestId = nextRequestId.fetch_add(1, std::memory_order_acq_rel);
        st->engine = &engine;
        st->engineAlive = engine.getAliveToken();
        st->alive = aliveFlag;
        st->useFile = false;
        st->sourceJson = json;
        st->callbacks = std::move(cbs);
        {
            juce::ScopedLock sl(stateLock);
            currentRun = st;
        }
        startThread();
    }

    void stopTransition() {
        if (isThreadRunning()) {
            requestCancel();
            waitForThreadToExit(-1);
        }
        if (aliveFlag->load(std::memory_order_acquire))
            engine.clearStagingCache();
    }

    void run() override {
        std::shared_ptr<RunState> st;
        {
            juce::ScopedLock sl(stateLock);
            st = currentRun;
        }
        if (!st || !st->engine || (st->engineAlive && !st->engineAlive->load(std::memory_order_acquire)))
            return;

        FanfareEngine &eng = *st->engine;
        logToFile("TRACE: RigTransitioner run() started.");

        // 1. Load + migrate (read file text once so contentHash matches the
        //    exact document being applied, defeating in-place file edits).
        postProgress(st, "Loading rig...");
        logToFile("TRACE: RigTransitioner loading setup data.");
        RigSerializer::LoadResult loaded;
        juce::String contentHash;
        if (st->useFile) {
            if (!st->sourceFile.existsAsFile()) {
                loaded.ok = false;
                loaded.errorMessage = "File does not exist: " + st->sourceFile.getFullPathName();
            } else {
                const juce::String rawJson = st->sourceFile.loadFileAsString();
                if (rawJson.trim().isEmpty()) {
                    loaded.ok = false;
                    loaded.errorMessage = "File is empty: " + st->sourceFile.getFullPathName();
                } else {
                    contentHash = FanfareEngine::computeRigContentHash(rawJson);
                    loaded = RigSerializer::loadFromString(rawJson);
                }
            }
        } else {
            loaded = RigSerializer::loadFromString(st->sourceJson);
        }

        if (!loaded.ok) {
            logToFile("TRACE: RigTransitioner load failed: " + loaded.errorMessage);
            eng.clearStagingCache();
            postComplete(st, {Outcome::failed, loaded.errorMessage, PreviousRack::retained,
                              {}, st->requestId, eng.getCommittedRackId()});
            return;
        }

        if (st->useFile) {
            if (eng.promotePreloadedToStagedIfMatch(st->sourceFile, contentHash)) {
                logToFile("TRACE: Promoted matching preloaded batch to staging cache.");
            }
        } else {
            eng.clearStagingCache();
        }

        auto previousRack = PreviousRack::retained;

        // Clean Slate (freshBuild): unload existing plugins from the live rack
        // first so heavy setups build with full isolation.
        if ((bool)loaded.rig.getProperty("freshBuild", false)) {
            postProgress(st, "Unloading previous rig (Clean Slate)...");
            eng.clearStagingCache();
            eng.clearPreloadedCache();

            const auto clear = mutateOnMessageThread(st, 30000, [](FanfareEngine& e) {
                return e.clearAllRacks();
            });
            if (clear != MutationResult::completed) {
                postMutationFailure(st, clear, "clearing the rack for Clean Slate",
                                    previousRack, eng.getCommittedRackId());
                return;
            }
            previousRack = PreviousRack::cleared;
        }

        if (shouldCancel(*st)) {
            eng.clearStagingCache();
            postComplete(st, {Outcome::cancelled, "Cancelled", previousRack,
                              {}, st->requestId, eng.getCommittedRackId()});
            return;
        }

        // 2. Build on this worker thread (reuse-by-path keeps single-instance
        //    plugins safe; exception guards catch plugin build faults).
        postProgress(st, "Building plugins...");
        RigBuilder::Result build = RigBuilder::build(
            eng, loaded.rig,
            [st](const juce::String &msg) { postProgress(st, msg); },
            false,
            [this, st]() { return shouldCancel(*st); });
        logToFile("TRACE: RigBuilder finished. ok=" + juce::String((int)build.ok) +
                  ", built=" + juce::String(build.builtCount) +
                  ", reused=" + juce::String(build.reusedCount) +
                  ", failed=" + juce::String((int)build.failedEntries.size()));

        // 3. Log missing/failed plugins and continue; failed sockets stay empty.
        if (!build.ok) {
            logToFile("WARNING: " + juce::String((int)build.failedEntries.size()) +
                      " plugin(s) failed to build: " + build.error);
        }

        postProgress(st, "Applying...");
        const auto apply = mutateOnMessageThread(st, 120000,
            [rig = std::move(loaded.rig)](FanfareEngine& e) { return e.applyRig(rig); });
        eng.clearStagingCache();

        if (apply != MutationResult::completed) {
            postMutationFailure(st, apply, "switching songs",
                                previousRack, eng.getCommittedRackId());
            return;
        }

        juce::String msg = "Loaded (" + juce::String(build.builtCount) +
                           " built, " + juce::String(build.reusedCount) + " reused)";
        logToFile("TRACE: RigTransitioner completed successfully: " + msg);
        postComplete(st, {Outcome::applied, msg, previousRack, std::move(build.failedEntries),
                          st->requestId, eng.getCommittedRackId()});
    }

private:
    struct RunState {
        std::uint64_t requestId = 0;
        FanfareEngine *engine = nullptr;
        std::shared_ptr<std::atomic<bool>> engineAlive;
        std::shared_ptr<std::atomic<bool>> alive;
        std::atomic<bool> cancelRequested{false};
        bool useFile = true;
        juce::File sourceFile;
        juce::String sourceJson;
        Callbacks callbacks;
    };

    enum class MutationResult {
        waiting, running, completed, rejected, cancelled, timedOut, unavailable, interrupted
    };

    bool shouldCancel(const RunState& st) const {
        return threadShouldExit() || st.cancelRequested.load(std::memory_order_acquire) ||
               !st.alive->load(std::memory_order_acquire);
    }

    template <typename Mutation>
    MutationResult mutateOnMessageThread(const std::shared_ptr<RunState>& st, int timeoutMs,
                                         Mutation mutate) {
        if (shouldCancel(*st))
            return MutationResult::cancelled;

        struct PendingMutation {
            std::atomic<MutationResult> result{MutationResult::waiting};
            juce::WaitableEvent finished;
        };
        auto pending = std::make_shared<PendingMutation>();
        const auto deadline = juce::Time::getMillisecondCounterHiRes() + timeoutMs;
        const bool posted = juce::MessageManager::callAsync([st, pending, deadline, mutate = std::move(mutate)] {
            auto expected = MutationResult::waiting;
            if (!pending->result.compare_exchange_strong(expected, MutationResult::running))
                return;

            auto result = MutationResult::unavailable;
            if (st->alive->load(std::memory_order_acquire) &&
                (!st->engineAlive || st->engineAlive->load(std::memory_order_acquire))) {
                if (st->cancelRequested.load(std::memory_order_acquire)) {
                    result = MutationResult::cancelled;
                } else if (juce::Time::getMillisecondCounterHiRes() >= deadline) {
                    result = MutationResult::timedOut;
                } else {
                    try {
                        result = mutate(*st->engine) ? MutationResult::completed
                                                     : MutationResult::rejected;
                    } catch (...) {
                        result = MutationResult::interrupted;
                    }
                }
            }
            pending->result.store(result, std::memory_order_release);
            pending->finished.signal();
        });
        if (!posted)
            return MutationResult::unavailable;

        for (;;) {
            auto result = pending->result.load(std::memory_order_acquire);
            if (result == MutationResult::waiting) {
                auto stop = MutationResult::waiting;
                if (shouldCancel(*st))
                    stop = MutationResult::cancelled;
                else if (juce::Time::getMillisecondCounterHiRes() >= deadline)
                    stop = MutationResult::timedOut;
                if (stop != MutationResult::waiting &&
                    pending->result.compare_exchange_strong(result, stop))
                    return stop;
            } else if (result != MutationResult::running) {
                return result;
            }
            // Once the message thread claims the mutation, wait for its actual
            // result before clearing staging or reporting completion.
            pending->finished.wait(200);
        }
    }

    static void postMutationFailure(const std::shared_ptr<RunState>& st, MutationResult result,
                                    const juce::String& operation, PreviousRack previousRack,
                                    std::uint64_t committedRackId) {
        if (result == MutationResult::cancelled) {
            postComplete(st, {Outcome::cancelled, "Cancelled", previousRack, {},
                              st->requestId, committedRackId});
            return;
        }

        juce::String message;
        switch (result) {
            case MutationResult::rejected:
                message = "The audio engine was busy before " + operation + ". Try again.";
                break;
            case MutationResult::timedOut:
                message = "Timed out before " + operation + ". Try again.";
                break;
            case MutationResult::interrupted:
                message = "An error interrupted " + operation + ".";
                previousRack = PreviousRack::unknown;
                break;
            default:
                message = "Could not start " + operation + ". Try again.";
                break;
        }
        postComplete(st, {Outcome::failed, message, previousRack, {},
                          st->requestId, committedRackId});
    }

    static void postProgress(const std::shared_ptr<RunState> &st, const juce::String &msg) {
        if (st && st->callbacks.onProgress && st->alive->load(std::memory_order_acquire)) {
            auto cb = st->callbacks.onProgress;
            auto alive = st->alive;
            juce::MessageManager::callAsync([alive, cb, msg]() {
                if (alive->load(std::memory_order_acquire))
                    cb(msg);
            });
        }
    }

    static void postComplete(const std::shared_ptr<RunState>& st, Result result) {
        if (st->callbacks.onComplete && st->alive->load(std::memory_order_acquire)) {
            auto cb = st->callbacks.onComplete;
            auto alive = st->alive;
            juce::MessageManager::callAsync([alive, cb, result = std::move(result)]() {
                if (alive->load(std::memory_order_acquire))
                    cb(result);
            });
        }
    }

    std::shared_ptr<std::atomic<bool>> aliveFlag = std::make_shared<std::atomic<bool>>(true);
    std::atomic<std::uint64_t> nextRequestId{1};
    FanfareEngine &engine;
    juce::CriticalSection stateLock;
    std::shared_ptr<RunState> currentRun;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(RigTransitioner)
};

} // namespace Fanfare
