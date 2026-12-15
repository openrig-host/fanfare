#pragma once

#include <JuceHeader.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

extern "C" {
#include <shine.h>
}

namespace Fanfare {

// Streaming stereo/mono MP3 writer backed by libshine (pure C, LGPL-2.0).
// Plugs directly into juce::AudioFormatWriter::ThreadedWriter so all encoding
// runs off the audio thread with zero temporary files and zero Stop-time lag.
class ShineMp3AudioFormatWriter : public juce::AudioFormatWriter {
public:
  ShineMp3AudioFormatWriter(juce::OutputStream *destStream,
                            double inputSampleRate,
                            unsigned int numChannels,
                            int bitrateKbps)
      : juce::AudioFormatWriter(destStream, "MP3", inputSampleRate,
                                numChannels, 16),
        channels(juce::jlimit(1, 2, (int)numChannels)) {
    // Handle high host sample rates (88.2k / 96k) by 2:1 box-averaging into 44.1k / 48k
    int targetRate = (int)std::llround(inputSampleRate);
    if (targetRate > 48000) {
      decimateBy2 = true;
      targetRate /= 2;
    }
    // Snap to closest MPEG-I valid rate if a non-standard rate is ever passed
    if (shine_find_samplerate_index(targetRate) < 0)
      targetRate = (std::abs(targetRate - 48000) <= std::abs(targetRate - 44100)) ? 48000 : 44100;

    shine_config_t cfg{};
    shine_set_config_mpeg_defaults(&cfg.mpeg);
    cfg.wave.channels = channels;
    cfg.wave.samplerate = targetRate;
    cfg.mpeg.mode = (channels == 1) ? SHINE_MONO : SHINE_JOINT_STEREO;
    cfg.mpeg.bitrate = bitrateKbps;
    cfg.mpeg.quality = SHINE_QUALITY_MAX;

    if (shine_check_config(cfg.wave.samplerate, cfg.mpeg.bitrate) < 0)
      return;

    encoder = shine_initialise(&cfg);
    if (encoder == nullptr)
      return;

    samplesPerPass = shine_samples_per_pass(encoder);
    if (samplesPerPass <= 0 || samplesPerPass > SHINE_MAX_SAMPLES) {
      shine_close(encoder);
      encoder = nullptr;
      return;
    }

    pcmL.assign((size_t)samplesPerPass, 0);
    pcmR.assign((size_t)samplesPerPass, 0);

    // Reserve Xing/LAME Info frame at stream start for accurate duration & seeking
    if (output != nullptr) {
      infoFramePos = output->getPosition();
      int infoBytes = 0;
      unsigned char *info = shine_info_frame(encoder, SHINE_INFO_FORMAT, 0, &infoBytes);
      if (info != nullptr && infoBytes > 0) {
        output->write(info, (size_t)infoBytes);
        wroteInfoFrame = true;
      }
    }
  }

  ~ShineMp3AudioFormatWriter() override {
    flushAndClose();
  }

  bool isReady() const noexcept { return encoder != nullptr && output != nullptr; }

  bool write(const int **samplesToWrite, int numSamples) override {
    if (encoder == nullptr || output == nullptr || samplesToWrite == nullptr || numSamples <= 0)
      return false;

    const int *srcL = samplesToWrite[0];
    const int *srcR = (channels > 1 && samplesToWrite[1] != nullptr) ? samplesToWrite[1] : srcL;
    if (srcL == nullptr)
      return false;

    auto toInt16 = [](int s32) -> int16_t {
      // JUCE AudioFormatWriter passes full-scale 32-bit signed integers
      const int64_t rounded = ((int64_t)s32 + 32768) >> 16;
      return (int16_t)juce::jlimit<int64_t>(-32768, 32767, rounded);
    };

    for (int i = 0; i < numSamples; ++i) {
      int16_t sL = toInt16(srcL[i]);
      int16_t sR = toInt16(srcR[i]);

      if (decimateBy2) {
        if (!hasDecimHalf) {
          decimL = sL;
          decimR = sR;
          hasDecimHalf = true;
          continue;
        }
        sL = (int16_t)(((int)decimL + (int)sL) / 2);
        sR = (int16_t)(((int)decimR + (int)sR) / 2);
        hasDecimHalf = false;
      }

      pcmL[(size_t)buffered] = sL;
      pcmR[(size_t)buffered] = sR;
      ++buffered;
      ++totalEncodedInputSamples;

      if (buffered == samplesPerPass) {
        if (!encodeCurrentFrame())
          return false;
        buffered = 0;
      }
    }
    return true;
  }

  bool flush() override {
    if (output != nullptr)
      output->flush();
    return true;
  }

private:
  bool encodeCurrentFrame() {
    int16_t *planes[2] = {pcmL.data(), pcmR.data()};
    int written = 0;
    unsigned char *mp3 = shine_encode_buffer(encoder, planes, &written);
    if (written < 0)
      return false;
    if (mp3 != nullptr && written > 0)
      return output->write(mp3, (size_t)written);
    return true;
  }

  void flushAndClose() {
    if (encoder == nullptr)
      return;

    if (output != nullptr) {
      if (buffered > 0) {
        for (int i = buffered; i < samplesPerPass; ++i) {
          pcmL[(size_t)i] = 0;
          pcmR[(size_t)i] = 0;
        }
        encodeCurrentFrame();
        buffered = 0;
      }

      int written = 0;
      unsigned char *tail = shine_flush(encoder, &written);
      if (tail != nullptr && written > 0)
        output->write(tail, (size_t)written);

      if (wroteInfoFrame && infoFramePos >= 0) {
        int infoBytes = 0;
        unsigned char *info = shine_info_frame(
            encoder, SHINE_INFO_FORMAT, (long)totalEncodedInputSamples, &infoBytes);
        if (info != nullptr && infoBytes > 0) {
          if (output->setPosition(infoFramePos))
            output->write(info, (size_t)infoBytes);
        }
      }
      output->flush();
    }

    shine_close(encoder);
    encoder = nullptr;
  }

  shine_t encoder = nullptr;
  int channels = 2;
  int samplesPerPass = 0;
  bool decimateBy2 = false;
  bool hasDecimHalf = false;
  int16_t decimL = 0;
  int16_t decimR = 0;
  int buffered = 0;
  int64_t totalEncodedInputSamples = 0;
  int64_t infoFramePos = -1;
  bool wroteInfoFrame = false;
  std::vector<int16_t> pcmL;
  std::vector<int16_t> pcmR;
};

} // namespace Fanfare
