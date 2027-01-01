#pragma once

#include <JuceHeader.h>
#include <atomic>
#include <cmath>
#include <memory>

#include "AppSettings.h"
#include "FanfareConstants.h"
#include "Mp3AudioFormatWriter.h"

// ============================================================================
// MasterWavRecorder — Lock-free stereo 24-bit Main-output WAV recorder &
// audition player for Fanfare.
//
// Audio thread:
//   - recordBlock() pushes stereo samples into juce::AudioFormatWriter::ThreadedWriter
//     via a try-lock (never blocks, zero heap allocations).
//   - mixPlaybackBlock() reads from a pre-decoded, pre-resampled stereo buffer
//     via a try-lock (never blocks, zero disk I/O on the audio thread).
// ============================================================================
class MasterWavRecorder {
public:
  enum class RecordFormat : int {
    Mp3_192 = 1,
    Mp3_320 = 2,
    Flac_16 = 3,
    Wav_16  = 4,
    Wav_24  = 5
  };

  static juce::String formatExtension(RecordFormat fmt) {
    switch (fmt) {
      case RecordFormat::Mp3_192:
      case RecordFormat::Mp3_320: return ".mp3";
      case RecordFormat::Flac_16: return ".flac";
      case RecordFormat::Wav_16:
      case RecordFormat::Wav_24:
      default:                    return ".wav";
    }
  }

  static juce::String formatShortLabel(RecordFormat fmt) {
    switch (fmt) {
      case RecordFormat::Mp3_192: return "MP3 192K STEREO";
      case RecordFormat::Mp3_320: return "MP3 320K STEREO";
      case RecordFormat::Flac_16: return "FLAC 16-BIT STEREO";
      case RecordFormat::Wav_16:  return "WAV 16-BIT STEREO";
      case RecordFormat::Wav_24:
      default:                    return "WAV 24-BIT STEREO";
    }
  }

  static juce::String formatToKey(RecordFormat fmt) {
    switch (fmt) {
      case RecordFormat::Mp3_192: return "mp3_192";
      case RecordFormat::Mp3_320: return "mp3_320";
      case RecordFormat::Flac_16: return "flac_16";
      case RecordFormat::Wav_16:  return "wav_16";
      case RecordFormat::Wav_24:
      default:                    return "wav_24";
    }
  }

  static RecordFormat formatFromKey(const juce::String &key) {
    if (key.equalsIgnoreCase("mp3_192")) return RecordFormat::Mp3_192;
    if (key.equalsIgnoreCase("mp3_320")) return RecordFormat::Mp3_320;
    if (key.equalsIgnoreCase("flac_16")) return RecordFormat::Flac_16;
    if (key.equalsIgnoreCase("wav_16"))  return RecordFormat::Wav_16;
    if (key.equalsIgnoreCase("wav_24"))  return RecordFormat::Wav_24;
    return RecordFormat::Mp3_320;
  }

  MasterWavRecorder() : writerThread("Fanfare Audio Writer") {
    formatManager.registerBasicFormats();
    recordingsDir = FanfareConstants::getAppDirectory().getChildFile("recordings");
    const auto savedFmt = Fanfare::AppSettings::getInstance().getString("masterRecorderFormat", "mp3_320");
    recordFormat.store((int)formatFromKey(savedFmt), std::memory_order_relaxed);
    writerThread.startThread(juce::Thread::Priority::normal);
  }

  RecordFormat getRecordFormat() const noexcept {
    return static_cast<RecordFormat>(recordFormat.load(std::memory_order_relaxed));
  }

  void setRecordFormat(RecordFormat fmt) {
    recordFormat.store((int)fmt, std::memory_order_relaxed);
    Fanfare::AppSettings::getInstance().setString("masterRecorderFormat", formatToKey(fmt));
  }

  ~MasterWavRecorder() {
    stopRecording();
    stopPlayback();
    writerThread.stopThread(2000);
  }

  void prepare(double sampleRate) {
    if (sampleRate > 8000.0)
      currentSampleRate.store(sampleRate, std::memory_order_relaxed);
  }

  double getSampleRate() const {
    return currentSampleRate.load(std::memory_order_relaxed);
  }

  juce::File getRecordingsDirectory() const {
    juce::SpinLock::ScopedLockType sl(metaLock);
    return recordingsDir;
  }

  void setRecordingsDirectory(const juce::File &dir) {
    if (dir == juce::File())
      return;
    juce::SpinLock::ScopedLockType sl(metaLock);
    recordingsDir = dir;
  }

  bool isRecording() const {
    return recordingActive.load(std::memory_order_acquire);
  }

  double getRecordedSeconds() const {
    const double sr = currentSampleRate.load(std::memory_order_relaxed);
    const int64_t n = recordedSamples.load(std::memory_order_relaxed);
    return sr > 0.0 ? (double)n / sr : 0.0;
  }

  juce::File getActiveRecordingFile() const {
    juce::SpinLock::ScopedLockType sl(metaLock);
    return activeFile;
  }

  juce::File getLastSavedFile() const {
    juce::SpinLock::ScopedLockType sl(metaLock);
    return lastSavedFile;
  }

  juce::String getLastError() const {
    juce::SpinLock::ScopedLockType sl(metaLock);
    return lastError;
  }

  bool startRecording(const juce::String &desiredBaseName = {}) {
    stopRecording();

    juce::File dir = getRecordingsDirectory();
    if (!dir.isDirectory() && !dir.createDirectory()) {
      juce::SpinLock::ScopedLockType sl(metaLock);
      lastError = "Could not create recordings folder: " + dir.getFullPathName();
      return false;
    }

    const RecordFormat fmt = getRecordFormat();
    const juce::String ext = formatExtension(fmt);

    juce::String base = juce::File::createLegalFileName(desiredBaseName.trim());
    for (const char *knownExt : {".wav", ".mp3", ".flac", ".aiff"}) {
      if (base.endsWithIgnoreCase(knownExt)) {
        base = base.dropLastCharacters((int)std::strlen(knownExt));
        break;
      }
    }
    if (base.isEmpty()) {
      auto now = juce::Time::getCurrentTime();
      base = "Fanfare_" + now.formatted("%Y-%m-%d_%H-%M-%S");
    }

    juce::File target = dir.getChildFile(base + ext);
    int suffix = 2;
    while (target.existsAsFile() && suffix < 1000) {
      target = dir.getChildFile(base + "_" + juce::String(suffix++) + ext);
    }

    auto stream = std::unique_ptr<juce::FileOutputStream>(target.createOutputStream());
    if (!stream || !stream->openedOk()) {
      juce::SpinLock::ScopedLockType sl(metaLock);
      lastError = "Could not open file for writing: " + target.getFullPathName();
      return false;
    }

    const double sr = currentSampleRate.load(std::memory_order_relaxed);
    std::unique_ptr<juce::AudioFormatWriter> rawWriter;
    if (fmt == RecordFormat::Mp3_192 || fmt == RecordFormat::Mp3_320) {
      const int kbps = (fmt == RecordFormat::Mp3_192) ? 192 : 320;
      auto mp3Writer = std::make_unique<Fanfare::ShineMp3AudioFormatWriter>(
          stream.get(), sr, 2, kbps);
      if (mp3Writer->isReady()) {
        stream.release(); // owned by mp3Writer
        rawWriter = std::move(mp3Writer);
      }
    } else if (fmt == RecordFormat::Flac_16) {
      juce::FlacAudioFormat flac;
      rawWriter.reset(flac.createWriterFor(stream.get(), sr, 2, 16, {}, 5));
      if (rawWriter)
        stream.release();
    } else {
      const int bits = (fmt == RecordFormat::Wav_16) ? 16 : 24;
      juce::WavAudioFormat wav;
      rawWriter.reset(wav.createWriterFor(stream.get(), sr, 2, bits, {}, 0));
      if (rawWriter)
        stream.release();
    }

    if (!rawWriter) {
      juce::SpinLock::ScopedLockType sl(metaLock);
      lastError = "Could not initialize " + formatShortLabel(fmt) + " writer.";
      return false;
    }

    auto tw = std::make_unique<juce::AudioFormatWriter::ThreadedWriter>(
        rawWriter.release(), writerThread, 65536);

    {
      juce::SpinLock::ScopedLockType sl(writerLock);
      threadedWriter = std::move(tw);
      activeWriter.store(threadedWriter.get(), std::memory_order_release);
    }
    {
      juce::SpinLock::ScopedLockType sl(metaLock);
      activeFile = target;
      lastError.clear();
    }
    recordedSamples.store(0, std::memory_order_relaxed);
    recordingActive.store(true, std::memory_order_release);
    return true;
  }

  juce::File stopRecording() {
    recordingActive.store(false, std::memory_order_release);
    std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> oldWriter;
    {
      juce::SpinLock::ScopedLockType sl(writerLock);
      activeWriter.store(nullptr, std::memory_order_release);
      oldWriter = std::move(threadedWriter);
    }
    // Destroy outside writerLock so the audio thread never stalls waiting for disk flush.
    oldWriter.reset();

    juce::File saved;
    {
      juce::SpinLock::ScopedLockType sl(metaLock);
      if (activeFile.existsAsFile()) {
        lastSavedFile = activeFile;
        saved = activeFile;
      }
      activeFile = juce::File();
    }
    return saved;
  }

  // ---- Audio Thread: Record Main L/R ----
  void recordBlock(const float *left, const float *right, int numSamples) noexcept {
    if (!recordingActive.load(std::memory_order_acquire) || numSamples <= 0 || left == nullptr)
      return;
    juce::SpinLock::ScopedTryLockType sl(writerLock);
    if (!sl.isLocked())
      return;
    auto *w = activeWriter.load(std::memory_order_acquire);
    if (w == nullptr)
      return;
    const float *channels[2] = {left, right != nullptr ? right : left};
    w->write(channels, numSamples);
    recordedSamples.fetch_add(numSamples, std::memory_order_relaxed);
  }

  // ---- Audition Playback (Message thread load -> Lock-free audio thread read) ----
  bool loadFileForPlayback(const juce::File &file) {
    if (!file.existsAsFile())
      return false;
    std::unique_ptr<juce::AudioFormatReader> reader(formatManager.createReaderFor(file));
    if (!reader || reader->lengthInSamples <= 0)
      return false;

    // Cap in-memory audition buffer to 15 minutes to keep RAM bounded.
    const double targetSr = currentSampleRate.load(std::memory_order_relaxed);
    const juce::int64 maxSrcSamples = (juce::int64)(reader->sampleRate * 900.0);
    const int srcLen = (int)juce::jmin(reader->lengthInSamples, maxSrcSamples);

    juce::AudioBuffer<float> raw(2, srcLen);
    raw.clear();
    reader->read(&raw, 0, srcLen, 0, true, reader->numChannels > 1);
    if (reader->numChannels == 1)
      raw.copyFrom(1, 0, raw, 0, 0, srcLen);

    juce::AudioBuffer<float> resampled;
    if (std::abs(reader->sampleRate - targetSr) > 1.0 && targetSr > 8000.0) {
      const double ratio = reader->sampleRate / targetSr;
      const int dstLen = juce::jmax(1, (int)std::ceil((double)srcLen / ratio));
      resampled.setSize(2, dstLen);
      for (int ch = 0; ch < 2; ++ch) {
        juce::LagrangeInterpolator interp;
        interp.process(ratio, raw.getReadPointer(ch), resampled.getWritePointer(ch), dstLen);
      }
    } else {
      resampled = std::move(raw);
    }

    {
      juce::SpinLock::ScopedLockType sl(playLock);
      playing.store(false, std::memory_order_release);
      playBuffer = std::move(resampled);
      playPos.store(0, std::memory_order_relaxed);
      playLength.store(playBuffer.getNumSamples(), std::memory_order_relaxed);
    }
    {
      juce::SpinLock::ScopedLockType sl(metaLock);
      loadedFile = file;
    }
    return true;
  }

  void setPlaying(bool shouldPlay) {
    if (shouldPlay && playLength.load(std::memory_order_relaxed) <= 0)
      return;
    if (shouldPlay && playPos.load(std::memory_order_relaxed) >= playLength.load(std::memory_order_relaxed))
      playPos.store(0, std::memory_order_relaxed);
    playing.store(shouldPlay, std::memory_order_release);
  }

  void stopPlayback() {
    playing.store(false, std::memory_order_release);
    playPos.store(0, std::memory_order_relaxed);
  }

  bool isPlaying() const {
    return playing.load(std::memory_order_acquire);
  }

  void seekNorm(float norm) {
    const int len = playLength.load(std::memory_order_relaxed);
    if (len <= 0)
      return;
    const int pos = juce::jlimit(0, len - 1, (int)(juce::jlimit(0.0f, 1.0f, norm) * (float)len));
    playPos.store(pos, std::memory_order_relaxed);
  }

  float getPlaybackProgress() const {
    const int len = playLength.load(std::memory_order_relaxed);
    if (len <= 0)
      return 0.0f;
    return juce::jlimit(0.0f, 1.0f, (float)playPos.load(std::memory_order_relaxed) / (float)len);
  }

  double getPlaybackPositionSeconds() const {
    const double sr = currentSampleRate.load(std::memory_order_relaxed);
    return sr > 0.0 ? (double)playPos.load(std::memory_order_relaxed) / sr : 0.0;
  }

  double getPlaybackDurationSeconds() const {
    const double sr = currentSampleRate.load(std::memory_order_relaxed);
    return sr > 0.0 ? (double)playLength.load(std::memory_order_relaxed) / sr : 0.0;
  }

  juce::File getLoadedPlaybackFile() const {
    juce::SpinLock::ScopedLockType sl(metaLock);
    return loadedFile;
  }

  void setPlaybackGain(float g) {
    playbackGain.store(juce::jlimit(0.0f, 1.5f, g), std::memory_order_relaxed);
  }

  float getPlaybackGain() const {
    return playbackGain.load(std::memory_order_relaxed);
  }

  // ---- Audio Thread: Mix audition playback into FOH (and optional IEM) stereo bus ----
  void mixPlaybackBlock(float *left, float *right, int numSamples,
                        float *left2 = nullptr, float *right2 = nullptr) noexcept {
    if (!playing.load(std::memory_order_acquire) || numSamples <= 0 || left == nullptr)
      return;
    juce::SpinLock::ScopedTryLockType sl(playLock);
    if (!sl.isLocked())
      return;
    const int total = playBuffer.getNumSamples();
    int pos = playPos.load(std::memory_order_relaxed);
    if (total <= 0 || pos >= total) {
      playing.store(false, std::memory_order_release);
      return;
    }
    const int toCopy = juce::jmin(numSamples, total - pos);
    const float g = playbackGain.load(std::memory_order_relaxed);
    const float *srcL = playBuffer.getReadPointer(0) + pos;
    const float *srcR = playBuffer.getReadPointer(playBuffer.getNumChannels() > 1 ? 1 : 0) + pos;
    juce::FloatVectorOperations::addWithMultiply(left, srcL, g, toCopy);
    if (right != nullptr)
      juce::FloatVectorOperations::addWithMultiply(right, srcR, g, toCopy);
    if (left2 != nullptr)
      juce::FloatVectorOperations::addWithMultiply(left2, srcL, g, toCopy);
    if (right2 != nullptr)
      juce::FloatVectorOperations::addWithMultiply(right2, srcR, g, toCopy);
    pos += toCopy;
    playPos.store(pos, std::memory_order_relaxed);
    if (pos >= total)
      playing.store(false, std::memory_order_release);
  }

private:
  juce::TimeSliceThread writerThread;
  juce::AudioFormatManager formatManager;

  juce::SpinLock writerLock;
  std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> threadedWriter;
  std::atomic<juce::AudioFormatWriter::ThreadedWriter *> activeWriter{nullptr};
  std::atomic<bool> recordingActive{false};
  std::atomic<int64_t> recordedSamples{0};
  std::atomic<double> currentSampleRate{44100.0};
  std::atomic<int> recordFormat{(int)RecordFormat::Mp3_320};

  juce::SpinLock playLock;
  juce::AudioBuffer<float> playBuffer;
  std::atomic<bool> playing{false};
  std::atomic<int> playPos{0};
  std::atomic<int> playLength{0};
  std::atomic<float> playbackGain{0.90f};

  mutable juce::SpinLock metaLock;
  juce::File recordingsDir;
  juce::File activeFile;
  juce::File lastSavedFile;
  juce::File loadedFile;
  juce::String lastError;
};
