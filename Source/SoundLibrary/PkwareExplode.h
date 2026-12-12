#pragma once

#include <JuceHeader.h>
#include <algorithm>
#include <cstring>
#include <vector>

namespace Fanfare {
namespace PkwareExplode {

namespace Const {
constexpr juce::uint32 kSigLocalFileHeader = 0x04034B50u;
constexpr juce::uint32 kSigCentralDirHeader = 0x02014B50u;
constexpr juce::uint32 kSigEndOfCentralDir = 0x06054B50u;

constexpr juce::uint16 kMethodStored = 0;
constexpr juce::uint16 kMethodImplode = 6;

constexpr juce::uint16 kFlag8kDictionary = 0x0002u;
constexpr juce::uint16 kFlag3Trees = 0x0004u;

constexpr int kLiteralSymbols = 256;
constexpr int kLengthSymbols = 64;
constexpr int kDistanceSymbols = 64;
constexpr int kMaxCodeBits = 16;
constexpr int kMaxLenSymbol = 63;

constexpr size_t kMaxExtractBytes = 64u * 1024u * 1024u;
constexpr size_t kEocdMinBytes = 22;
constexpr size_t kEocdMaxSearchBytes = 65536 + kEocdMinBytes;
constexpr size_t kCdfhMinBytes = 46;
constexpr size_t kLfhMinBytes = 30;
} // namespace Const

namespace Detail {

inline juce::uint16 readU16LE(const juce::uint8* p) {
    return (juce::uint16)((juce::uint16)p[0] | ((juce::uint16)p[1] << 8));
}

inline juce::uint32 readU32LE(const juce::uint8* p) {
    return (juce::uint32)p[0] | ((juce::uint32)p[1] << 8) |
           ((juce::uint32)p[2] << 16) | ((juce::uint32)p[3] << 24);
}

class BitReader {
public:
    BitReader(const juce::uint8* src, size_t size, size_t startOffset)
        : data(src), totalSize(size), bytePos(startOffset) {}

    bool readBits(int count, juce::uint32& out) {
        if (count <= 0 || count > 24)
            return false;
        while (bitsLeft < count) {
            if (bytePos >= totalSize)
                return false;
            bitBuf |= ((juce::uint32)data[bytePos++] << bitsLeft);
            bitsLeft += 8;
        }
        out = bitBuf & ((1u << count) - 1u);
        bitBuf >>= count;
        bitsLeft -= count;
        return true;
    }

private:
    const juce::uint8* data = nullptr;
    size_t totalSize = 0;
    size_t bytePos = 0;
    juce::uint32 bitBuf = 0;
    int bitsLeft = 0;
};

class ShannonFanoTree {
public:
    bool build(const juce::uint8* src, size_t srcSize, size_t& pos, int expectedSymbols,
               juce::String& error) {
        if (pos >= srcSize) {
            error = "truncated Shannon-Fano tree header";
            return false;
        }
        const int pairCount = (int)src[pos++] + 1;
        if (pos + (size_t)pairCount > srcSize) {
            error = "truncated Shannon-Fano tree definition";
            return false;
        }

        std::vector<int> lengths;
        lengths.reserve((size_t)expectedSymbols);
        for (int i = 0; i < pairCount; ++i) {
            const juce::uint8 b = src[pos++];
            const int runCount = ((b >> 4) & 0x0F) + 1;
            const int bitLen = (b & 0x0F) + 1;
            if (bitLen > Const::kMaxCodeBits) {
                error = "Shannon-Fano code length exceeds 16 bits";
                return false;
            }
            for (int r = 0; r < runCount; ++r)
                lengths.push_back(bitLen);
        }

        if ((int)lengths.size() != expectedSymbols) {
            error = "Shannon-Fano symbol count mismatch";
            return false;
        }

        struct Entry {
            int len;
            int sym;
        };
        std::vector<Entry> sorted;
        sorted.reserve((size_t)expectedSymbols);
        for (int s = 0; s < expectedSymbols; ++s)
            sorted.push_back({lengths[(size_t)s], s});

        std::sort(sorted.begin(), sorted.end(), [](const Entry& a, const Entry& b) {
            return a.len < b.len || (a.len == b.len && a.sym < b.sym);
        });

        nodes.clear();
        nodes.reserve((size_t)expectedSymbols * 2 + 2);
        nodes.push_back(Node{});

        juce::uint32 code = 0;
        juce::uint32 codeInc = 0;
        int lastLen = 0;

        for (int i = expectedSymbols - 1; i >= 0; --i) {
            code += codeInc;
            const int len = sorted[(size_t)i].len;
            const int sym = sorted[(size_t)i].sym;
            if (len != lastLen) {
                lastLen = len;
                codeInc = 1u << (Const::kMaxCodeBits - lastLen);
            }

            int cur = 0;
            for (int bitIdx = 0; bitIdx < len; ++bitIdx) {
                const int bit = (int)((code >> (Const::kMaxCodeBits - 1 - bitIdx)) & 1u);
                if (nodes[(size_t)cur].symbol >= 0) {
                    error = "invalid Shannon-Fano tree (prefix collision)";
                    return false;
                }
                if (nodes[(size_t)cur].child[bit] < 0) {
                    nodes[(size_t)cur].child[bit] = (int)nodes.size();
                    nodes.push_back(Node{});
                }
                cur = nodes[(size_t)cur].child[bit];
            }
            if (nodes[(size_t)cur].symbol >= 0 || nodes[(size_t)cur].child[0] >= 0 ||
                nodes[(size_t)cur].child[1] >= 0) {
                error = "invalid Shannon-Fano tree (duplicate code)";
                return false;
            }
            nodes[(size_t)cur].symbol = sym;
        }
        return true;
    }

    bool decode(BitReader& br, int& symOut) const {
        if (nodes.empty())
            return false;
        int cur = 0;
        while (nodes[(size_t)cur].symbol < 0) {
            juce::uint32 bit = 0;
            if (!br.readBits(1, bit))
                return false;
            const int next = nodes[(size_t)cur].child[bit];
            if (next < 0 || next >= (int)nodes.size())
                return false;
            cur = next;
        }
        symOut = nodes[(size_t)cur].symbol;
        return true;
    }

private:
    struct Node {
        int child[2] = {-1, -1};
        int symbol = -1;
    };
    std::vector<Node> nodes;
};

inline bool isPlausibleDiskImageName(const juce::String& filename) {
    if (filename.isEmpty() || filename.endsWithChar('/'))
        return false;
    const auto ext = filename.fromLastOccurrenceOf(".", false, false).toLowerCase();
    return ext == "img" || ext == "out" || ext == "s50" || ext == "s55" ||
           ext == "s33" || ext == "w30" || ext == "iso" || ext == "ima" || ext.isEmpty();
}

} // namespace Detail

inline juce::uint32 crc32(const juce::uint8* data, size_t size) {
    juce::uint32 crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < size; ++i) {
        crc ^= (juce::uint32)data[i];
        for (int b = 0; b < 8; ++b)
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

inline bool explode(const juce::uint8* src, size_t srcSize, juce::uint16 generalPurposeFlags,
                    size_t expectedUncompressedSize, std::vector<juce::uint8>& out,
                    juce::String& error) {
    out.clear();
    error.clear();

    if (src == nullptr || srcSize == 0) {
        error = "empty Implode stream";
        return false;
    }
    if (expectedUncompressedSize > Const::kMaxExtractBytes) {
        error = "uncompressed size exceeds safety limit";
        return false;
    }

    const bool hasLiteralTree = (generalPurposeFlags & Const::kFlag3Trees) != 0;
    const bool use8kWindow = (generalPurposeFlags & Const::kFlag8kDictionary) != 0;
    const int lowDistBits = use8kWindow ? 7 : 6;
    const int minMatchLen = hasLiteralTree ? 3 : 2;

    size_t pos = 0;
    Detail::ShannonFanoTree litTree;
    Detail::ShannonFanoTree lenTree;
    Detail::ShannonFanoTree distTree;

    if (hasLiteralTree && !litTree.build(src, srcSize, pos, Const::kLiteralSymbols, error))
        return false;
    if (!lenTree.build(src, srcSize, pos, Const::kLengthSymbols, error))
        return false;
    if (!distTree.build(src, srcSize, pos, Const::kDistanceSymbols, error))
        return false;

    out.reserve(expectedUncompressedSize);
    Detail::BitReader br(src, srcSize, pos);

    while (out.size() < expectedUncompressedSize) {
        juce::uint32 isLiteral = 0;
        if (!br.readBits(1, isLiteral)) {
            error = "unexpected end of Implode bitstream";
            return false;
        }

        if (isLiteral != 0) {
            if (hasLiteralTree) {
                int sym = 0;
                if (!litTree.decode(br, sym)) {
                    error = "invalid literal symbol in Implode stream";
                    return false;
                }
                out.push_back((juce::uint8)sym);
            } else {
                juce::uint32 rawByte = 0;
                if (!br.readBits(8, rawByte)) {
                    error = "unexpected end of Implode literal byte";
                    return false;
                }
                out.push_back((juce::uint8)rawByte);
            }
        } else {
            juce::uint32 distLow = 0;
            if (!br.readBits(lowDistBits, distLow)) {
                error = "unexpected end of Implode distance bits";
                return false;
            }
            int distHigh = 0;
            if (!distTree.decode(br, distHigh)) {
                error = "invalid distance symbol in Implode stream";
                return false;
            }
            const size_t distance = (((size_t)distHigh << lowDistBits) | (size_t)distLow) + 1u;

            int lenSym = 0;
            if (!lenTree.decode(br, lenSym)) {
                error = "invalid length symbol in Implode stream";
                return false;
            }
            size_t matchLen = (size_t)lenSym + (size_t)minMatchLen;
            if (lenSym == Const::kMaxLenSymbol) {
                juce::uint32 extraLen = 0;
                if (!br.readBits(8, extraLen)) {
                    error = "unexpected end of Implode extended length";
                    return false;
                }
                matchLen += (size_t)extraLen;
            }

            const size_t remaining = expectedUncompressedSize - out.size();
            const size_t copyCount = juce::jmin(matchLen, remaining);
            for (size_t i = 0; i < copyCount; ++i) {
                if (distance > out.size())
                    out.push_back(0);
                else
                    out.push_back(out[out.size() - distance]);
            }
        }
    }

    return true;
}

inline bool extractLargestDiskImage(const juce::File& archive, const juce::File& targetDir,
                                    juce::File& outImage, juce::String& error) {
    error.clear();
    if (!archive.existsAsFile()) {
        error = "archive not found: " + archive.getFullPathName();
        return false;
    }

    juce::MemoryBlock zipData;
    if (!archive.loadFileAsData(zipData) || zipData.getSize() < Const::kEocdMinBytes) {
        error = "archive is unreadable or too small";
        return false;
    }

    const auto* bytes = static_cast<const juce::uint8*>(zipData.getData());
    const size_t totalSize = zipData.getSize();

    // Locate End of Central Directory (EOCD).
    const size_t searchFloor =
        totalSize > Const::kEocdMaxSearchBytes ? totalSize - Const::kEocdMaxSearchBytes : 0;
    size_t eocdPos = totalSize;
    for (size_t p = totalSize - Const::kEocdMinBytes;; --p) {
        if (Detail::readU32LE(bytes + p) == Const::kSigEndOfCentralDir) {
            const size_t commentLen = Detail::readU16LE(bytes + p + 20);
            if (p + Const::kEocdMinBytes + commentLen == totalSize) {
                eocdPos = p;
                break;
            }
        }
        if (p == searchFloor)
            break;
    }
    if (eocdPos >= totalSize) {
        error = "invalid ZIP archive (missing EOCD)";
        return false;
    }

    const juce::uint16 totalEntries = Detail::readU16LE(bytes + eocdPos + 10);
    const size_t cdSize = Detail::readU32LE(bytes + eocdPos + 12);
    const size_t cdOffset = Detail::readU32LE(bytes + eocdPos + 16);
    if (cdOffset + cdSize > totalSize) {
        error = "invalid ZIP central directory bounds";
        return false;
    }

    struct ZipEntryInfo {
        juce::String filename;
        juce::uint16 flags = 0;
        juce::uint16 method = 0;
        juce::uint32 expectedCrc = 0;
        size_t compSize = 0;
        size_t uncompSize = 0;
        size_t localHeaderOffset = 0;
    };

    bool foundBest = false;
    ZipEntryInfo best;

    size_t cursor = cdOffset;
    for (juce::uint16 i = 0; i < totalEntries && cursor + Const::kCdfhMinBytes <= totalSize; ++i) {
        if (Detail::readU32LE(bytes + cursor) != Const::kSigCentralDirHeader)
            break;

        const juce::uint16 flags = Detail::readU16LE(bytes + cursor + 8);
        const juce::uint16 method = Detail::readU16LE(bytes + cursor + 10);
        const juce::uint32 expectedCrc = Detail::readU32LE(bytes + cursor + 16);
        const size_t compSize = Detail::readU32LE(bytes + cursor + 20);
        const size_t uncompSize = Detail::readU32LE(bytes + cursor + 24);
        const size_t nameLen = Detail::readU16LE(bytes + cursor + 28);
        const size_t extraLen = Detail::readU16LE(bytes + cursor + 30);
        const size_t commentLen = Detail::readU16LE(bytes + cursor + 32);
        const size_t localOff = Detail::readU32LE(bytes + cursor + 42);

        const size_t nextCursor = cursor + Const::kCdfhMinBytes + nameLen + extraLen + commentLen;
        if (nextCursor > totalSize)
            break;

        const juce::String filename =
            juce::String::fromUTF8(reinterpret_cast<const char*>(bytes + cursor + Const::kCdfhMinBytes),
                                   (int)nameLen);
        cursor = nextCursor;

        if (!Detail::isPlausibleDiskImageName(filename))
            continue;
        if (method != Const::kMethodImplode && method != Const::kMethodStored)
            continue;

        if (!foundBest || uncompSize > best.uncompSize) {
            best = {filename, flags, method, expectedCrc, compSize, uncompSize, localOff};
            foundBest = true;
        }
    }

    if (!foundBest) {
        error = "archive has no supported disk image member";
        return false;
    }

    if (best.localHeaderOffset + Const::kLfhMinBytes > totalSize ||
        Detail::readU32LE(bytes + best.localHeaderOffset) != Const::kSigLocalFileHeader) {
        error = "corrupt ZIP local file header";
        return false;
    }

    const size_t lfhNameLen = Detail::readU16LE(bytes + best.localHeaderOffset + 26);
    const size_t lfhExtraLen = Detail::readU16LE(bytes + best.localHeaderOffset + 28);
    const size_t payloadOffset = best.localHeaderOffset + Const::kLfhMinBytes + lfhNameLen + lfhExtraLen;
    if (payloadOffset + best.compSize > totalSize) {
        error = "ZIP member payload exceeds archive bounds";
        return false;
    }

    std::vector<juce::uint8> extracted;
    if (best.method == Const::kMethodStored) {
        if (best.compSize > Const::kMaxExtractBytes) {
            error = "stored member exceeds safety limit";
            return false;
        }
        extracted.assign(bytes + payloadOffset, bytes + payloadOffset + best.compSize);
    } else {
        if (!explode(bytes + payloadOffset, best.compSize, best.flags, best.uncompSize,
                     extracted, error)) {
            return false;
        }
    }

    if (best.expectedCrc != 0 && crc32(extracted.data(), extracted.size()) != best.expectedCrc) {
        error = "CRC-32 mismatch after Implode decompression";
        return false;
    }

    if (!targetDir.isDirectory() && !targetDir.createDirectory()) {
        error = "cannot create " + targetDir.getFullPathName();
        return false;
    }

    auto name = juce::File(best.filename).getFileName();
    if (name.isEmpty())
        name = "disk.img";
    auto target = targetDir.getChildFile(name);
    target.deleteFile();
    if (!target.replaceWithData(extracted.data(), extracted.size()) || target.getSize() == 0) {
        error = "cannot write extracted disk image " + target.getFullPathName();
        return false;
    }

    outImage = target;
    return true;
}

} // namespace PkwareExplode
} // namespace Fanfare
