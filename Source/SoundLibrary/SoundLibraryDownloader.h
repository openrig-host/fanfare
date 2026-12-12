#pragma once

#include <JuceHeader.h>
#include "SoundLibrary/SoundLibraryCatalog.h"
#include <atomic>
#include <map>
#include <memory>
#include <vector>

// SoundLibraryDownloader.h - background transfer, integrity check and install.
//
// One juce::ThreadPoolJob per instrument runs entirely off the message thread
// and off the audio thread:
//
//   QUEUED -> TRANSFERRING -> VERIFYING (SHA-256) -> EXTRACTING -> COMPLETE
//                                    \-> FAILED / CANCELLED
//
// Progress is published through atomics on a shared state object, so the card
// grid polls at 30 Hz instead of one message per TCP frame. Cancellation sets a
// flag the job checks on every chunk; the socket is closed and the `.part` file
// is deleted before the job exits.
//
// Payloads land in a permanent archive cache under
// FanfareConstants::getAppDirectory()/sound_library/, keyed by source URL (not
// by patch), so auditioning several presets that ship in one archive downloads
// that archive exactly once. Entries stay there until the user deletes them
// (purgeArchiveCache(), or the folder itself). Transfers are capped at one per
// remote host.

namespace Fanfare {

enum class SoundDownloadStage {
    Idle = 0,
    Queued,
    Transferring,
    Verifying,
    Extracting,
    Complete,
    Failed,
    Cancelled,
    Unavailable
};

struct SoundDownloadSnapshot {
    SoundDownloadStage stage = SoundDownloadStage::Idle;
    float fraction = 0.0f;
    juce::int64 bytesDone = 0;
    juce::int64 bytesTotal = 0;
    juce::String detail;
    juce::String error;

    bool isActive() const {
        return stage == SoundDownloadStage::Queued || stage == SoundDownloadStage::Transferring ||
               stage == SoundDownloadStage::Verifying || stage == SoundDownloadStage::Extracting;
    }
    bool isFinished() const {
        return stage == SoundDownloadStage::Complete || stage == SoundDownloadStage::Failed ||
               stage == SoundDownloadStage::Cancelled || stage == SoundDownloadStage::Unavailable;
    }
};

struct QueuedJobSummary {
    juce::String id;
    juce::String name;
    SoundDownloadSnapshot snapshot;
    juce::int64 enqueuedSeq = 0;
};

class SoundLibraryDownloadManager : private juce::ThreadPool {
public:
    static SoundLibraryDownloadManager& getInstance();

    // Starts (or restarts) a transfer for `inst`. No-op when the same id is
    // already running.
    void enqueue(const SoundInstrument& inst);
    void pause(const juce::String& id);
    void cancel(const juce::String& id);
    void cancelAll();

    // Thread-safe snapshot for a 30 Hz UI poll.
    SoundDownloadSnapshot snapshot(const juce::String& id) const;
    juce::int64 pausedPartBytes(const juce::String& id) const;
    std::vector<QueuedJobSummary> allJobs() const;

    bool isBusy(const juce::String& id) const;
    int activeCount() const;
    bool hasActiveWork() const;

    // Drops terminal states so the grid stops polling them.
    void clearFinished();

    // Called on the message thread whenever a job changes stage.
    std::function<void(const juce::String& id)> onJobStateChanged;

    // Diagnostics used by the browser footer and the self-test.
    juce::File lastTempFile() const;

    // ---- Permanent archive cache (exposed for the self-test and the store) --
    // <app>/sound_library - survives restarts, never pruned automatically.
    static juce::File archiveCacheDirectory();
    // Stable sha256-derived key for a source URL (the cache is keyed by URL,
    // not by instrument id).
    static juce::String archiveCacheKey(const juce::String& url);
    // File the payload for `url` is cached as, plus a JSON sidecar with the
    // source metadata. Empty/invalid when nothing has been fetched yet.
    static juce::File cachedArchivePath(const juce::String& url);
    // Deletes every cached archive + sidecar; returns how many files went.
    // Only ever called from an explicit user action.
    static int purgeArchiveCache();

    ~SoundLibraryDownloadManager();

private:
    SoundLibraryDownloadManager();

    struct SharedState {
        std::atomic<int> stage{(int)SoundDownloadStage::Idle};
        std::atomic<float> fraction{0.0f};
        std::atomic<juce::int64> bytesDone{0};
        std::atomic<juce::int64> bytesTotal{0};
        juce::String instrumentName;
        juce::int64 seq = 0;
        juce::CriticalSection textLock;
        juce::String detail;
        juce::String error;
        std::atomic<bool> cancelRequested{false};
        std::atomic<bool> pauseRequested{false};
        juce::File tempFile;
        std::function<void()> onStageChanged;

        void setStage(SoundDownloadStage s, const juce::String& text = {});
        void setTempFile(const juce::File& f);
        juce::File getTempFile() const;
        juce::String getDetail() const;
        juce::String getError() const;
    };

    class Job;

    void notifyStateChanged(const juce::String& id);
    std::shared_ptr<SharedState> stateFor(const juce::String& id) const;

    // Jobs the pool may still reference are parked here until it lets go.
    void purgeRetiredLocked();

    std::atomic<juce::int64> nextSeq{1};
    mutable juce::CriticalSection jobsLock;
    std::map<juce::String, std::shared_ptr<SharedState>> states;
    std::map<juce::String, std::unique_ptr<Job>> jobs;
    std::vector<std::unique_ptr<Job>> retired;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SoundLibraryDownloadManager)
};

} // namespace Fanfare
