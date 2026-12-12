#pragma once

#include <JuceHeader.h>
#include <atomic>
#include <cstring>
#include <vector>

// SoundLibraryMd5.h - RFC 1321 MD5 for archive.org download pins.
//
// The big community soundfont libraries are pinned on archive.org, which
// publishes per-file MD5 (not SHA-256) in its item metadata. This is integrity
// hashing for downloads, not cryptography. Streaming API mirrors
// SoundLibrarySha256::hashFile.

namespace Fanfare {
namespace SoundLibraryMd5 {

inline juce::uint32 rotl(juce::uint32 v, int s) {
    return (v << s) | (v >> (32 - s));
}

struct Md5 {
    juce::uint32 h0 = 0x67452301, h1 = 0xefcdab89, h2 = 0x98badcfe, h3 = 0x10325476;
    juce::uint64 length = 0;
    juce::uint8 buffer[64] = {};
    std::size_t buffered = 0;

    static const juce::uint32 *constants() {
        static const juce::uint32 k[64] = {
            0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a,
            0xa8304613, 0xfd469501, 0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be,
            0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821, 0xf61e2562, 0xc040b340,
            0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8,
            0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8,
            0x676f02d9, 0x8d2a4c8a, 0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c,
            0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70, 0x289b7ec6, 0xeaa127fa,
            0xd4ef3085, 0x04881d05, 0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665,
            0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92,
            0xffeff47d, 0x85845dd1, 0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1,
            0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391};
        return k;
    }
    static const int *shifts() {
        static const int r[64] = {7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22,
                                  5, 9,  14, 20, 5, 9,  14, 20, 5, 9,  14, 20, 5, 9,  14, 20,
                                  4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23,
                                  6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21};
        return r;
    }

    void processBlock(const juce::uint8 *block) {
        const auto *k = constants();
        const auto *r = shifts();
        juce::uint32 m[16];
        for (int i = 0; i < 16; ++i)
            m[i] = (juce::uint32)block[i * 4] | ((juce::uint32)block[i * 4 + 1] << 8) |
                   ((juce::uint32)block[i * 4 + 2] << 16) |
                   ((juce::uint32)block[i * 4 + 3] << 24);

        juce::uint32 a = h0, b = h1, c = h2, d = h3;
        for (int i = 0; i < 64; ++i) {
            juce::uint32 f, g;
            if (i < 16) {
                f = (b & c) | ((~b) & d);
                g = i;
            } else if (i < 32) {
                f = (d & b) | ((~d) & c);
                g = (5 * i + 1) % 16;
            } else if (i < 48) {
                f = b ^ c ^ d;
                g = (3 * i + 5) % 16;
            } else {
                f = c ^ (b | (~d));
                g = (7 * i) % 16;
            }
            juce::uint32 tmp = d;
            d = c;
            c = b;
            b = b + rotl(a + f + k[i] + m[g], r[i]);
            a = tmp;
        }
        h0 += a;
        h1 += b;
        h2 += c;
        h3 += d;
    }

    void update(const void *data, std::size_t numBytes) {
        const auto *p = static_cast<const juce::uint8 *>(data);
        length += numBytes;
        while (numBytes > 0) {
            const std::size_t take = std::min(numBytes, (std::size_t)64 - buffered);
            std::memcpy(buffer + buffered, p, take);
            buffered += take;
            p += take;
            numBytes -= take;
            if (buffered == 64) {
                processBlock(buffer);
                buffered = 0;
            }
        }
    }

    juce::String finishHex() {
        const juce::uint64 bits = length * 8;
        juce::uint8 tail = 0x80;
        update(&tail, 1);
        juce::uint8 zero = 0;
        while (buffered != 56)
            update(&zero, 1);
        juce::uint8 lengthBytes[8];
        for (int i = 0; i < 8; ++i)
            lengthBytes[i] = (juce::uint8)((bits >> (8 * i)) & 0xFF);
        update(lengthBytes, 8);

        juce::String out;
        for (int word = 0; word < 4; ++word) {
            juce::uint32 w = word == 0 ? h0 : word == 1 ? h1 : word == 2 ? h2 : h3;
            for (int byte = 0; byte < 4; ++byte)
                out += juce::String::toHexString((int)((w >> (8 * byte)) & 0xFF))
                           .paddedLeft('0', 2);
        }
        return out;
    }
};

// Streams a file in 64 KB chunks; `cancelFlag` aborts mid-file (returns empty).
inline juce::String hashFile(const juce::File &file, std::atomic<bool> &cancelFlag) {
    juce::FileInputStream in(file);
    if (!in.openedOk())
        return {};
    Md5 md5;
    juce::uint8 chunk[64 * 1024];
    for (;;) {
        if (cancelFlag.load(std::memory_order_relaxed))
            return {};
        const int read = in.read(chunk, sizeof(chunk));
        if (read <= 0)
            break;
        md5.update(chunk, (std::size_t)read);
    }
    return md5.finishHex();
}

inline juce::String hashHex(const void *data, std::size_t numBytes) {
    Md5 md5;
    md5.update(data, numBytes);
    return md5.finishHex();
}

} // namespace SoundLibraryMd5
} // namespace Fanfare
