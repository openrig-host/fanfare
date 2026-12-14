#include "SoundLibrary/SoundLibrarySha256.h"

#include <cstring>

namespace Fanfare {
namespace SoundLibrarySha256 {

namespace {

constexpr juce::uint32 kInit[8] = {0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
                                   0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u};

constexpr juce::uint32 kRound[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u,
    0xab1c5ed5u, 0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu,
    0x9bdc06a7u, 0xc19bf174u, 0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu,
    0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau, 0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u,
    0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u, 0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu,
    0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u, 0xa2bfe8a1u, 0xa81a664bu,
    0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u, 0x19a4c116u,
    0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u,
    0xc67178f2u};

inline juce::uint32 rotr(juce::uint32 v, int n) { return (v >> n) | (v << (32 - n)); }

struct State {
    juce::uint32 h[8];
    juce::uint8 buffer[64];
    size_t bufferUsed = 0;
    juce::uint64 totalBytes = 0;

    State() { std::memcpy(h, kInit, sizeof(h)); }

    void compress(const juce::uint8* block) {
        juce::uint32 w[64];
        for (int i = 0; i < 16; ++i)
            w[i] = ((juce::uint32)block[i * 4] << 24) | ((juce::uint32)block[i * 4 + 1] << 16) |
                   ((juce::uint32)block[i * 4 + 2] << 8) | (juce::uint32)block[i * 4 + 3];

        for (int i = 16; i < 64; ++i) {
            const juce::uint32 s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const juce::uint32 s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }

        juce::uint32 a = h[0], b = h[1], c = h[2], d = h[3];
        juce::uint32 e = h[4], f = h[5], g = h[6], hh = h[7];

        for (int i = 0; i < 64; ++i) {
            const juce::uint32 s1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
            const juce::uint32 ch = (e & f) ^ ((~e) & g);
            const juce::uint32 temp1 = hh + s1 + ch + kRound[i] + w[i];
            const juce::uint32 s0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
            const juce::uint32 maj = (a & b) ^ (a & c) ^ (b & c);
            const juce::uint32 temp2 = s0 + maj;

            hh = g;
            g = f;
            f = e;
            e = d + temp1;
            d = c;
            c = b;
            b = a;
            a = temp1 + temp2;
        }

        h[0] += a;
        h[1] += b;
        h[2] += c;
        h[3] += d;
        h[4] += e;
        h[5] += f;
        h[6] += g;
        h[7] += hh;
    }

    void update(const juce::uint8* data, size_t numBytes) {
        totalBytes += numBytes;
        while (numBytes > 0) {
            const size_t take = juce::jmin(numBytes, (size_t)64 - bufferUsed);
            std::memcpy(buffer + bufferUsed, data, take);
            bufferUsed += take;
            data += take;
            numBytes -= take;
            if (bufferUsed == 64) {
                compress(buffer);
                bufferUsed = 0;
            }
        }
    }

    juce::String finish() {
        const juce::uint64 bitLength = totalBytes * 8;
        const juce::uint8 pad = 0x80;
        update(&pad, 1);

        const juce::uint8 zero = 0;
        while (bufferUsed != 56)
            update(&zero, 1);

        juce::uint8 lengthBytes[8];
        for (int i = 0; i < 8; ++i)
            lengthBytes[i] = (juce::uint8)((bitLength >> (56 - i * 8)) & 0xFF);
        update(lengthBytes, 8);

        static const char* hexDigits = "0123456789abcdef";
        juce::String hex;
        for (int i = 0; i < 8; ++i)
            for (int shift = 28; shift >= 0; shift -= 4) {
                hex << hexDigits[(h[i] >> shift) & 0x0F];
            }
        return hex;
    }
};

} // namespace

//==============================================================================
juce::String hashHex(const void* data, size_t numBytes) {
    State state;
    if (data != nullptr && numBytes > 0)
        state.update(static_cast<const juce::uint8*>(data), numBytes);
    return state.finish();
}

juce::String hashFile(const juce::File& file, std::atomic<bool>& cancelFlag) {
    juce::FileInputStream in(file);
    if (!in.openedOk())
        return {};

    State state;
    std::vector<juce::uint8> buffer((size_t)64 * 1024);
    while (!in.isExhausted()) {
        if (cancelFlag.load())
            return {};
        const int read = in.read(buffer.data(), (int)buffer.size());
        if (read <= 0)
            break;
        state.update(buffer.data(), (size_t)read);
    }
    return state.finish();
}

} // namespace SoundLibrarySha256
} // namespace Fanfare
