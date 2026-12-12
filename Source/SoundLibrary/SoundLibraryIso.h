#pragma once

#include <JuceHeader.h>
#include <cstring>
#include <set>
#include <utility>
#include <vector>

// SoundLibraryIso.h - minimal ISO9660 member extraction for Sound Library
// downloads that ship as CD images (e.g. the Creative SoundFont CD II).
//
// No Joliet / Rock Ridge: 1990s soundfont CDs are plain ISO9660 with
// uppercase 8.3-ish names ending in ";1". Names are matched
// case-insensitively after stripping the version suffix.

namespace Fanfare {

struct IsoMemberInfo {
    juce::String name; // normalized, ";1" stripped
    juce::int64 size = 0;
    juce::int64 startByte = 0;
};

namespace IsoLimits {
constexpr juce::int64 sectorSize = 2048;
constexpr int maxDirectoryDepth = 32;
constexpr int maxDirectories = 4096;
constexpr juce::int64 maxDirectoryBytes = 16 * 1024 * 1024;
constexpr int minRecordBytes = 34;
} // namespace IsoLimits

inline juce::uint32 readLe32(const juce::uint8 *base, size_t offset) {
    return (juce::uint32)base[offset] | ((juce::uint32)base[offset + 1] << 8) |
           ((juce::uint32)base[offset + 2] << 16) | ((juce::uint32)base[offset + 3] << 24);
}
inline bool fileLooksLikeIso(const juce::File &file) {
    juce::FileInputStream in(file);
    if (!in.openedOk())
        return false;
    if (!in.setPosition(0x8001))
        return false;
    char magic[5] = {0, 0, 0, 0, 0};
    if (in.read(magic, 5) < 5)
        return false;
    return std::memcmp(magic, "CD001", 5) == 0;
}

inline juce::String normaliseIsoName(const char *raw, int length) {
    juce::String name(juce::String::fromUTF8(raw, (std::size_t)length));
    name = name.upToFirstOccurrenceOf(";", false, false);
    while (name.endsWithChar('.'))
        name = name.dropLastCharacters(1);
    return name;
}

// Walks the ISO9660 directory tree, collecting every file member.
inline bool collectIsoMembers(const juce::File &iso, std::vector<IsoMemberInfo> &out,
                              juce::String &error) {
    juce::FileInputStream in(iso);
    if (!in.openedOk()) {
        error = "cannot open the ISO image";
        return false;
    }

    char pvd[2048] = {};
    if (!in.setPosition(0x8000) || in.read(pvd, 2048) != 2048 ||
        std::memcmp(pvd + 1, "CD001", 5) != 0) {
        error = "not an ISO9660 image";
        return false;
    }

    const auto rootLba = (juce::int64)readLe32(reinterpret_cast<const juce::uint8 *>(pvd), 156 + 2);
    const auto rootSize = (juce::int64)readLe32(reinterpret_cast<const juce::uint8 *>(pvd), 156 + 10);

    struct PendingDir {
        juce::int64 lba;
        juce::int64 size;
        int depth;
    };
    std::vector<PendingDir> pending = {{rootLba, rootSize, 0}};
    std::set<juce::int64> visited;
    while (!pending.empty()) {
        const auto dir = pending.back();
        pending.pop_back();

        if (dir.depth > IsoLimits::maxDirectoryDepth || (int)visited.size() >= IsoLimits::maxDirectories) {
            error = "ISO directory tree is too deep or too large";
            return false;
        }
        if (!visited.insert(dir.lba).second)
            continue;
        if (dir.size <= 0 || dir.size > IsoLimits::maxDirectoryBytes) {
            error = "invalid directory extent size";
            return false;
        }

        if (!in.setPosition(dir.lba * IsoLimits::sectorSize)) {
            error = "cannot seek directory extent";
            return false;
        }
        juce::MemoryBlock dirBlock;
        if ((juce::int64)in.readIntoMemoryBlock(dirBlock, (int)dir.size) < dir.size) {
            error = "truncated directory extent";
            return false;
        }
        const auto *bytes = static_cast<const juce::uint8 *>(dirBlock.getData());
        const auto dirSize = dir.size;

        juce::int64 pos = 0;
        while (pos + IsoLimits::minRecordBytes <= dirSize) {
            const int recordLength = bytes[pos];
            if (recordLength == 0) {
                pos = ((pos / IsoLimits::sectorSize) + 1) * IsoLimits::sectorSize;
                continue;
            }
            if (recordLength < IsoLimits::minRecordBytes || pos + recordLength > dirSize)
                break;
            const auto fileLba = (juce::int64)readLe32(bytes, (size_t)pos + 2);
            const auto fileSize = (juce::int64)readLe32(bytes, (size_t)pos + 10);
            const auto flags = bytes[pos + 25];
            const int nameLength = bytes[pos + 32];
            if (nameLength > 0 && 33 + nameLength <= recordLength) {
                const auto name = normaliseIsoName(
                    reinterpret_cast<const char *>(bytes + pos + 33), nameLength);
                const bool isDir = (flags & 2) != 0;
                const bool isSpecial =
                    nameLength == 1 && (bytes[pos + 33] == 0 || bytes[pos + 33] == 1);
                if (isDir && !isSpecial)
                    pending.push_back({fileLba, fileSize, dir.depth + 1});
                else if (!isDir && !isSpecial)
                    out.push_back({name, fileSize, fileLba * IsoLimits::sectorSize});
            }
            pos += recordLength;
        }
    }
    return true;
}
// Extracts a member by name (case-insensitive), or the largest .sf2 member
// when `memberName` is empty.
inline bool extractIsoSoundFont(const juce::File &iso, const juce::String &memberName,
                                const juce::File &targetDir, juce::File &outSoundFont,
                                juce::String &error) {
    std::vector<IsoMemberInfo> members;
    if (!collectIsoMembers(iso, members, error))
        return false;

    const IsoMemberInfo *chosen = nullptr;
    for (const auto &m : members) {
        if (memberName.isNotEmpty() ? m.name.equalsIgnoreCase(memberName)
                                    : m.name.toLowerCase().endsWith(".sf2")) {
            if (chosen == nullptr || m.size > chosen->size)
                chosen = &m;
            if (memberName.isNotEmpty())
                break;
        }
    }
    if (chosen == nullptr) {
        error = memberName.isNotEmpty()
                    ? "member '" + memberName + "' not found in the ISO image"
                    : "ISO image contains no SoundFont bank";
        return false;
    }
    if (chosen->size <= 0) {
        error = "ISO member is empty";
        return false;
    }

    if (!targetDir.isDirectory() && !targetDir.createDirectory()) {
        error = "cannot create " + targetDir.getFullPathName();
        return false;
    }
    auto rawName = chosen->name.fromLastOccurrenceOf("/", false, false)
                               .fromLastOccurrenceOf("\\", false, false)
                               .trim();
    auto safeName = juce::File::createLegalFileName(rawName);
    while (safeName.startsWithChar('.'))
        safeName = safeName.substring(1);
    if (safeName.isEmpty()) {
        error = "ISO member has an invalid filename";
        return false;
    }
    if (!safeName.toLowerCase().endsWith(".sf2"))
        safeName << ".sf2";
    auto target = targetDir.getChildFile(safeName);
    if (!target.isAChildOf(targetDir)) {
        error = "ISO member path escapes target directory";
        return false;
    }
    target.deleteFile();

    juce::FileInputStream in(iso);
    if (!in.setPosition(chosen->startByte)) {
        error = "cannot seek ISO member data";
        return false;
    }
    juce::FileOutputStream outF(target);
    if (!outF.openedOk()) {
        error = "cannot write " + target.getFullPathName();
        return false;
    }
    outF.writeFromInputStream(in, chosen->size);
    outF.flush();
    if (!target.existsAsFile() || target.getSize() != chosen->size) {
        error = "ISO member extracted short";
        return false;
    }

    outSoundFont = target;
    return true;
}

} // namespace Fanfare
