#pragma once

#include <JuceHeader.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <optional>

namespace Fanfare {

// Rolling tap-tempo tracker with automatic phrase timeout and outlier reset.
// Safe for UI or MIDI threads (no heap allocations).
class TapTempoTracker {
public:
    static constexpr double kMinIntervalMs = 220.0;  // ~272 BPM ceiling
    static constexpr double kMaxIntervalMs = 2000.0; // 30 BPM floor / phrase reset
    static constexpr int kMaxIntervals = 4;

    void reset() noexcept {
        lastTapMs = 0.0;
        intervalCount = 0;
        writeIdx = 0;
    }

    // Feed a tap timestamp in milliseconds (e.g. Time::getMillisecondCounterHiRes()).
    // Returns a new BPM (clamped to 30..260) once at least 2 taps have arrived.
    std::optional<double> registerTap(double nowMs) noexcept {
        if (lastTapMs <= 0.0) {
            lastTapMs = nowMs;
            intervalCount = 0;
            writeIdx = 0;
            return std::nullopt;
        }

        const double dt = nowMs - lastTapMs;
        if (dt < kMinIntervalMs)
            return std::nullopt; // bounce / double-trigger guard

        lastTapMs = nowMs;

        if (dt > kMaxIntervalMs) {
            intervalCount = 0;
            writeIdx = 0;
            return std::nullopt; // fresh phrase
        }

        // If the player deliberately jumps tempo (> 35% off current average),
        // restart the window immediately instead of lagging behind.
        if (intervalCount >= 2) {
            double avg = 0.0;
            for (int i = 0; i < intervalCount; ++i)
                avg += intervals[(size_t)i];
            avg /= (double)intervalCount;
            if (std::abs(dt - avg) / avg > 0.35) {
                intervalCount = 0;
                writeIdx = 0;
            }
        }

        intervals[(size_t)writeIdx] = dt;
        writeIdx = (writeIdx + 1) % kMaxIntervals;
        if (intervalCount < kMaxIntervals)
            ++intervalCount;

        double sum = 0.0;
        for (int i = 0; i < intervalCount; ++i)
            sum += intervals[(size_t)i];
        const double meanMs = sum / (double)intervalCount;
        return juce::jlimit(30.0, 260.0, 60000.0 / meanMs);
    }

private:
    double lastTapMs = 0.0;
    std::array<double, kMaxIntervals> intervals{};
    int intervalCount = 0;
    int writeIdx = 0;
};

// External MIDI Clock In (24 PPQN) tracker with per-port filtering and
// smoothed BPM estimation that recovers cleanly after pauses or jitter spikes.
class MidiClockInTracker {
public:
    void setSourceDeviceName(const juce::String& name) {
        const juce::SpinLock::ScopedLockType sl(lock);
        sourceDeviceName = name.trim();
        resetLocked();
    }

    juce::String getSourceDeviceName() const {
        const juce::SpinLock::ScopedLockType sl(lock);
        return sourceDeviceName;
    }

    bool acceptsDevice(const juce::String& incomingDeviceName) const {
        const juce::SpinLock::ScopedLockType sl(lock);
        if (sourceDeviceName.isEmpty())
            return true;
        return incomingDeviceName.equalsIgnoreCase(sourceDeviceName);
    }

    void reset() noexcept {
        const juce::SpinLock::ScopedLockType sl(lock);
        resetLocked();
    }

    // Feed a 0xF8 MIDI clock pulse timestamp in ms. Returns smoothed BPM when valid.
    std::optional<double> processPulse(const juce::String& incomingDeviceName,
                                       double nowMs) noexcept {
        const juce::SpinLock::ScopedLockType sl(lock);
        if (sourceDeviceName.isNotEmpty() &&
            !incomingDeviceName.equalsIgnoreCase(sourceDeviceName))
            return std::nullopt;

        if (lastPulseMs <= 0.0) {
            lastPulseMs = nowMs;
            lastValidPulseMs.store(nowMs, std::memory_order_relaxed);
            return std::nullopt;
        }

        const double dt = nowMs - lastPulseMs;
        lastPulseMs = nowMs;

        // Pause / stopped clock gap -> re-lock cleanly on next pulse
        if (dt > 500.0) {
            smoothedPulseMs = 0.0;
            lastValidPulseMs.store(nowMs, std::memory_order_relaxed);
            return std::nullopt;
        }

        // Valid 24 PPQN range: ~9.6ms (260 BPM) to ~83.3ms (30 BPM); allow headroom
        if (dt < 5.0 || dt > 120.0)
            return std::nullopt;

        if (smoothedPulseMs <= 0.0 || std::abs(dt - smoothedPulseMs) / smoothedPulseMs > 0.30)
            smoothedPulseMs = dt;
        else
            smoothedPulseMs = smoothedPulseMs * 0.82 + dt * 0.18;

        lastValidPulseMs.store(nowMs, std::memory_order_relaxed);
        return juce::jlimit(30.0, 260.0, 60000.0 / (smoothedPulseMs * 24.0));
    }

    // 0 = never received a pulse since enable/reset, 1 = actively locked (<500ms), 2 = lost (>500ms, holding BPM)
    int getLockState(double nowMs) const noexcept {
        const double last = lastValidPulseMs.load(std::memory_order_relaxed);
        if (last <= 0.0)
            return 0;
        return (nowMs - last <= 500.0) ? 1 : 2;
    }

private:
    void resetLocked() noexcept {
        lastPulseMs = 0.0;
        smoothedPulseMs = 0.0;
        lastValidPulseMs.store(0.0, std::memory_order_relaxed);
    }

    mutable juce::SpinLock lock;
    juce::String sourceDeviceName; // empty = Any MIDI Input
    double lastPulseMs = 0.0;
    double smoothedPulseMs = 0.0;
    std::atomic<double> lastValidPulseMs{0.0};
};

// Audio-thread, allocation-free MIDI Clock Out (24 PPQN) + Start/Stop/Continue
// generator. Writes sample-accurate events into a caller-owned MidiBuffer.
class MidiClockOutGenerator {
public:
    void setSendTransport(bool on) noexcept {
        sendTransport.store(on, std::memory_order_relaxed);
    }
    bool isSendTransportEnabled() const noexcept {
        return sendTransport.load(std::memory_order_relaxed);
    }

    void requestStart() noexcept {
        pendingStop.store(false, std::memory_order_relaxed);
        pendingStart.store(true, std::memory_order_release);
    }

    void requestContinue() noexcept {
        pendingStop.store(false, std::memory_order_relaxed);
        pendingContinue.store(true, std::memory_order_release);
    }

    void requestStop() noexcept {
        pendingStart.store(false, std::memory_order_relaxed);
        pendingContinue.store(false, std::memory_order_relaxed);
        pendingStop.store(true, std::memory_order_release);
    }

    void resetPhase() noexcept {
        pendingPhaseReset.store(true, std::memory_order_release);
    }

    // Populates outBuf with sample-accurate 0xFA/0xFB/0xFC and 0xF8 events.
    // Always returns quickly with zero heap allocations.
    void generateBlock(double bpm, double sampleRate, int numSamples,
                       bool clockEnabled, bool transportPlaying,
                       juce::MidiBuffer& outBuf) noexcept {
        outBuf.clear();
        if (numSamples <= 0)
            return;

        const bool txTransport = sendTransport.load(std::memory_order_relaxed);
        const bool doStop = pendingStop.exchange(false, std::memory_order_acq_rel);
        const bool doStart = pendingStart.exchange(false, std::memory_order_acq_rel);
        const bool doContinue = pendingContinue.exchange(false, std::memory_order_acq_rel);
        const bool doReset = pendingPhaseReset.exchange(false, std::memory_order_acq_rel);

        if (!clockEnabled) {
            if (doStop && txTransport)
                outBuf.addEvent(juce::MidiMessage::midiStop(), 0);
            phase = 0.0;
            return;
        }

        if (doStop) {
            if (txTransport)
                outBuf.addEvent(juce::MidiMessage::midiStop(), 0);
            phase = 0.0;
            return;
        }

        bool emitImmediateTick = false;
        if (doStart) {
            if (txTransport)
                outBuf.addEvent(juce::MidiMessage::midiStart(), 0);
            phase = 0.0;
            emitImmediateTick = true;
        } else if (doContinue) {
            if (txTransport)
                outBuf.addEvent(juce::MidiMessage::midiContinue(), 0);
        } else if (doReset) {
            phase = 0.0;
            emitImmediateTick = true;
        }

        if (!transportPlaying && !doStart && !doContinue)
            return;

        const double clampedBpm = juce::jlimit(30.0, 260.0, bpm);
        const double sr = sampleRate > 8000.0 ? sampleRate : 44100.0;
        const double ticksPerSample = (clampedBpm / 60.0) * 24.0 / sr;

        if (emitImmediateTick)
            outBuf.addEvent(juce::MidiMessage::midiClock(), 0);

        double acc = phase;
        for (int sIdx = 0; sIdx < numSamples; ++sIdx) {
            acc += ticksPerSample;
            if (acc >= 1.0) {
                acc -= 1.0;
                if (!(emitImmediateTick && sIdx == 0))
                    outBuf.addEvent(juce::MidiMessage::midiClock(), sIdx);
            }
        }
        phase = acc;
    }

private:
    double phase = 0.0;
    std::atomic<bool> sendTransport{true};
    std::atomic<bool> pendingStart{false};
    std::atomic<bool> pendingContinue{false};
    std::atomic<bool> pendingStop{false};
    std::atomic<bool> pendingPhaseReset{false};
};

} // namespace Fanfare
