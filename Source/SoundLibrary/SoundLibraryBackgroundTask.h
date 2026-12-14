#pragma once

#include <JuceHeader.h>

#include <atomic>
#include <functional>

// SoundLibraryBackgroundTask.h - one off-message-thread unit of library work
// (import copy, cache purge, removal) that publishes a stage line and a progress
// fraction for the busy overlay to render. The owner polls isFinished() from its
// UI timer, so there is no cross-thread callback to outlive the owner.

namespace Fanfare {

class SoundLibraryTaskProgress {
public:
    static constexpr float indeterminate = -1.0f;

    void set(const juce::String& stageText, float fractionValue = indeterminate) {
        {
            const juce::ScopedLock sl(lock);
            stage = stageText;
        }
        fraction.store(fractionValue);
    }

    void setFraction(float fractionValue) { fraction.store(fractionValue); }
    float getFraction() const { return fraction.load(); }

    juce::String getStage() const {
        const juce::ScopedLock sl(lock);
        return stage;
    }

private:
    mutable juce::CriticalSection lock;
    juce::String stage;
    std::atomic<float> fraction{indeterminate};
};

class SoundLibraryBackgroundTask : private juce::Thread {
public:
    // Returns an empty string on success, otherwise a user-facing error.
    using Work = std::function<juce::String(SoundLibraryTaskProgress&, const std::atomic<bool>& cancel)>;
    using Finished = std::function<void(const juce::String& error, bool cancelled)>;

    SoundLibraryBackgroundTask(const juce::String& titleText, bool allowCancel, Work workToRun,
                               Finished onFinishedToCall)
        : juce::Thread("fanfare-soundlib-task"),
          title(titleText),
          cancellable(allowCancel),
          work(std::move(workToRun)),
          onFinished(std::move(onFinishedToCall)) {}

    ~SoundLibraryBackgroundTask() override {
        cancelRequested.store(true);
        stopThread(joinTimeoutMs);
    }

    void start() { startThread(); }

    bool isFinished() const { return finished.load(); }
    bool isCancellable() const { return cancellable; }
    void requestCancel() { cancelRequested.store(true); }
    const juce::String& getTitle() const { return title; }
    const SoundLibraryTaskProgress& getProgress() const { return progress; }

    // Message thread only: runs the completion callback exactly once.
    void deliverResult() {
        if (delivered)
            return;
        delivered = true;
        if (onFinished)
            onFinished(resultError, cancelRequested.load() && resultError.isEmpty());
    }

private:
    static constexpr int joinTimeoutMs = 15000;

    void run() override {
        resultError = work(progress, cancelRequested);
        finished.store(true);
    }

    juce::String title;
    bool cancellable;
    Work work;
    Finished onFinished;
    SoundLibraryTaskProgress progress;
    std::atomic<bool> cancelRequested{false};
    std::atomic<bool> finished{false};
    juce::String resultError;
    bool delivered = false;
};

} // namespace Fanfare
