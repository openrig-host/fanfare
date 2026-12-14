#pragma once

#include <JuceHeader.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace Fanfare {
namespace SfzSf2 {

namespace WavConst {
constexpr int WaveFormatPcm = 1;
constexpr int WaveFormatFloat = 3;
constexpr int WaveFormatExtensible = 0xFFFE;
constexpr int FmtMinBytes = 16;
constexpr int FmtReadBytes = 40;
constexpr int ExtensibleSubFormatOffset = 24;
constexpr int ExtensibleMinFmtBytes = 26;
constexpr int SmplChunkReadBytes = 60;
constexpr int SmplNumLoopsOffset = 28;
constexpr int SmplFirstLoopOffset = 36;
constexpr int SmplLoopStartOffset = 8;
constexpr int SmplLoopEndOffset = 12;
constexpr int SmplLoopRecordBytes = 24;
constexpr int MaxChannels = 64;
constexpr int BlockFrames = 8192;
constexpr double Pcm16Scale = 32768.0;
constexpr double Pcm24Divisor = 256.0;
constexpr double Pcm32Divisor = 65536.0;
constexpr double Pcm8Scale = 256.0;
constexpr int Pcm8Bias = 128;
} // namespace WavConst

struct WavInfo {
    int sampleRate = 0;
    int channels = 0;
    int bits = 0;
    int formatTag = 0;
    int bytesPerFrame = 0;
    juce::int64 dataPos = 0;
    juce::int64 frames = 0;
    bool hasLoop = false;
    juce::int64 loopStart = 0;
    juce::int64 loopEnd = 0; // inclusive last frame of the loop
};

namespace WavDetail {

inline juce::uint16 le16(const juce::uint8 *p) {
    return (juce::uint16)(p[0] | (p[1] << 8));
}
inline juce::uint32 le32(const juce::uint8 *p) {
    return (juce::uint32)p[0] | ((juce::uint32)p[1] << 8) | ((juce::uint32)p[2] << 16) |
           ((juce::uint32)p[3] << 24);
}

inline bool parseFmt(const juce::uint8 *fmt, int available, WavInfo &info) {
    if (available < WavConst::FmtMinBytes)
        return false;
    info.formatTag = le16(fmt);
    info.channels = le16(fmt + 2);
    info.sampleRate = (int)le32(fmt + 4);
    const int blockAlign = le16(fmt + 12);
    info.bits = le16(fmt + 14);
    if (info.formatTag == WavConst::WaveFormatExtensible &&
        available >= WavConst::ExtensibleMinFmtBytes)
        info.formatTag = le16(fmt + WavConst::ExtensibleSubFormatOffset);
    const int minFrameBytes = info.channels * ((info.bits + 7) / 8);
    if (info.channels <= 0 || info.channels > 16 || info.bits <= 0 || info.bits > 64 || minFrameBytes <= 0)
        return false;
    info.bytesPerFrame = blockAlign >= minFrameBytes ? blockAlign : minFrameBytes;
    if (info.bytesPerFrame > 256)
        return false;
    return true;
}

inline void parseSmpl(const juce::uint8 *smpl, int available, WavInfo &info) {
    if (available < WavConst::SmplFirstLoopOffset + WavConst::SmplLoopRecordBytes)
        return;
    if (le32(smpl + WavConst::SmplNumLoopsOffset) < 1)
        return;
    const auto *loop = smpl + WavConst::SmplFirstLoopOffset;
    info.loopStart = (juce::int64)le32(loop + WavConst::SmplLoopStartOffset);
    info.loopEnd = (juce::int64)le32(loop + WavConst::SmplLoopEndOffset);
    info.hasLoop = info.loopEnd > info.loopStart;
}

inline bool isSupportedEncoding(const WavInfo &info) {
    if (info.formatTag == WavConst::WaveFormatPcm)
        return info.bits == 8 || info.bits == 16 || info.bits == 24 || info.bits == 32;
    if (info.formatTag == WavConst::WaveFormatFloat)
        return info.bits == 32 || info.bits == 64;
    return false;
}

inline double decodeSample(const juce::uint8 *p, const WavInfo &info) {
    if (info.formatTag == WavConst::WaveFormatFloat) {
        double value = 0.0;
        if (info.bits == 32) {
            const juce::uint32 raw = le32(p);
            float f;
            std::memcpy(&f, &raw, sizeof(f));
            value = (double)f;
        } else {
            const juce::uint64 raw = (juce::uint64)le32(p) | ((juce::uint64)le32(p + 4) << 32);
            std::memcpy(&value, &raw, sizeof(value));
        }
        return std::isfinite(value) ? value * WavConst::Pcm16Scale : 0.0;
    }
    switch (info.bits) {
    case 8:
        return (double)((int)p[0] - WavConst::Pcm8Bias) * WavConst::Pcm8Scale;
    case 16:
        return (double)(juce::int16)le16(p);
    case 24: {
        juce::int32 v = p[0] | (p[1] << 8) | (p[2] << 16);
        if (v & 0x800000)
            v |= ~0xFFFFFF;
        return (double)v / WavConst::Pcm24Divisor;
    }
    default:
        return (double)(juce::int32)le32(p) / WavConst::Pcm32Divisor;
    }
}

} // namespace WavDetail

inline bool readWavInfo(const juce::File &wav, WavInfo &info, juce::String &error) {
    info = WavInfo();
    juce::FileInputStream in(wav);
    if (!in.openedOk()) {
        error = "cannot open sample " + wav.getFileName();
        return false;
    }

    juce::uint8 header[12] = {};
    if (in.read(header, 12) != 12 || std::memcmp(header, "RIFF", 4) != 0 ||
        std::memcmp(header + 8, "WAVE", 4) != 0) {
        error = "not a WAV file: " + wav.getFileName();
        return false;
    }

    const juce::int64 fileLength = in.getTotalLength();
    bool haveFmt = false;
    juce::int64 dataSize = -1;

    while (in.getPosition() + 8 <= fileLength) {
        juce::uint8 chunkHeader[8] = {};
        if (in.read(chunkHeader, 8) != 8)
            break;
        const juce::int64 size = (juce::int64)WavDetail::le32(chunkHeader + 4);
        const juce::int64 bodyStart = in.getPosition();
        const juce::int64 available = juce::jmin(size, fileLength - bodyStart);

        if (std::memcmp(chunkHeader, "fmt ", 4) == 0) {
            juce::uint8 fmt[WavConst::FmtReadBytes] = {};
            const int toRead = (int)juce::jmin<juce::int64>(available, WavConst::FmtReadBytes);
            const int got = in.read(fmt, toRead);
            haveFmt = WavDetail::parseFmt(fmt, got, info);
        } else if (std::memcmp(chunkHeader, "data", 4) == 0) {
            info.dataPos = bodyStart;
            dataSize = available;
        } else if (std::memcmp(chunkHeader, "smpl", 4) == 0) {
            juce::uint8 smpl[WavConst::SmplChunkReadBytes] = {};
            const int toRead =
                (int)juce::jmin<juce::int64>(available, WavConst::SmplChunkReadBytes);
            const int got = in.read(smpl, toRead);
            WavDetail::parseSmpl(smpl, got, info);
        }
        in.setPosition(bodyStart + size + (size & 1));
    }

    if (!haveFmt || dataSize <= 0 || info.channels <= 0 ||
        info.channels > WavConst::MaxChannels || info.sampleRate <= 0 ||
        info.bytesPerFrame <= 0) {
        error = "unusable WAV: " + wav.getFileName();
        return false;
    }
    if (!WavDetail::isSupportedEncoding(info)) {
        error = "unsupported WAV encoding: " + wav.getFileName();
        return false;
    }
    info.frames = dataSize / info.bytesPerFrame;
    if (info.frames <= 0) {
        error = "empty WAV: " + wav.getFileName();
        return false;
    }
    if (info.hasLoop && info.loopEnd >= info.frames)
        info.hasLoop = false;
    return true;
}

// Streams the WAV as little-endian 16-bit mono (channels averaged), writing
// exactly info.frames frames; a truncated file is zero-filled.
inline bool streamWavAsPcm16(const juce::File &wav, const WavInfo &info, juce::OutputStream &out,
                             juce::String &error) {
    juce::FileInputStream in(wav);
    if (!in.openedOk() || !in.setPosition(info.dataPos)) {
        error = "cannot open sample " + wav.getFileName();
        return false;
    }

    const int bytesPerSample = (info.bits + 7) / 8;
    std::vector<juce::uint8> raw((std::size_t)WavConst::BlockFrames * (std::size_t)info.bytesPerFrame);
    std::vector<juce::uint8> pcm((std::size_t)WavConst::BlockFrames * 2);

    juce::int64 remaining = info.frames;
    while (remaining > 0) {
        const int blockFrames = (int)juce::jmin<juce::int64>(remaining, WavConst::BlockFrames);
        const int wantBytes = blockFrames * info.bytesPerFrame;
        const int gotBytes = in.read(raw.data(), wantBytes);
        if (gotBytes < wantBytes)
            std::memset(raw.data() + std::max(gotBytes, 0), 0,
                        (std::size_t)(wantBytes - std::max(gotBytes, 0)));

        for (int f = 0; f < blockFrames; ++f) {
            const juce::uint8 *frame = raw.data() + (std::size_t)f * (std::size_t)info.bytesPerFrame;
            double sum = 0.0;
            for (int ch = 0; ch < info.channels; ++ch)
                sum += WavDetail::decodeSample(frame + ch * bytesPerSample, info);
            const auto v = (juce::uint16)(juce::int16)juce::jlimit(
                -32768.0, 32767.0, std::nearbyint(sum / (double)info.channels));
            pcm[(std::size_t)f * 2] = (juce::uint8)(v & 0xFF);
            pcm[(std::size_t)f * 2 + 1] = (juce::uint8)(v >> 8);
        }
        if (!out.write(pcm.data(), (std::size_t)blockFrames * 2)) {
            error = "write failed while copying " + wav.getFileName();
            return false;
        }
        remaining -= blockFrames;
    }
    return true;
}

} // namespace SfzSf2
} // namespace Fanfare
