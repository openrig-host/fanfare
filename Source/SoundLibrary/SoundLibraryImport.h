#pragma once

#include <JuceHeader.h>

#include "SoundLibrary/RolandDiskExtractor.h"
#include "SoundLibrary/SoundLibraryBackgroundTask.h"
#include "SoundLibrary/SoundLibraryCatalog.h"
#include "SoundLibrary/SoundLibraryStore.h"

// SoundLibraryImport.h - turns a user-chosen .sf2 or Roland disk image into a
// library record. Runs on a SoundLibraryBackgroundTask so a 1 GB bank copy never
// freezes the UI, and reports a stage line plus a byte-accurate fraction.

namespace Fanfare {
namespace LibraryImport {

constexpr int copyChunkBytes = 1024 * 1024;

inline SoundInstrument makeImportedInstrument(const juce::File& source, SoundCategory category,
                                              const juce::String& artworkId) {
    SoundInstrument inst;
    inst.id = "import-" +
              source.getFileNameWithoutExtension().toLowerCase().retainCharacters(
                  "abcdefghijklmnopqrstuvwxyz0123456789-") +
              "-" + juce::String(source.getSize());
    inst.name = juce::URL::removeEscapeChars(source.getFileNameWithoutExtension())
                    .replaceCharacter('_', ' ')
                    .trim();
    if (inst.name.isEmpty())
        inst.name = "Imported Disk";

    const bool isSf2 = source.getFileExtension().equalsIgnoreCase(".sf2");
    inst.category = category;
    inst.format = isSf2 ? "sf2" : "roland_s50";
    inst.artworkId = artworkId;
    inst.hardware = "LOCAL";
    inst.tags.add("imported");
    inst.attribution.source = isSf2 ? "Local SoundFont" : "Local disk image";
    inst.attribution.author = "Imported by user";
    inst.attribution.license = "User-supplied";
    inst.attribution.licenseTerms =
        "Imported from this machine. Verify you have the rights to use and perform these samples.";
    inst.attribution.mediaTitle = source.getFileName();
    return inst;
}

inline juce::String copyWithProgress(const juce::File& source, const juce::File& target,
                                     SoundLibraryTaskProgress& progress,
                                     const std::atomic<bool>& cancel) {
    juce::FileInputStream in(source);
    if (!in.openedOk())
        return "Import failed: cannot read " + source.getFileName();

    const auto partial = target.getSiblingFile(target.getFileName() + ".part");
    partial.deleteFile();
    const auto total = juce::jmax<juce::int64>(1, source.getSize());
    {
        juce::FileOutputStream out(partial);
        if (!out.openedOk())
            return "Import failed: cannot write into the library folder";

        std::vector<char> buffer((size_t)copyChunkBytes);
        juce::int64 done = 0;
        while (!in.isExhausted()) {
            if (cancel.load()) {
                out.flush();
                partial.deleteFile();
                return {};
            }
            const int read = in.read(buffer.data(), copyChunkBytes);
            if (read <= 0)
                break;
            if (!out.write(buffer.data(), (size_t)read)) {
                partial.deleteFile();
                return "Import failed: disk full or write error";
            }
            done += read;
            progress.setFraction((float)((double)done / (double)total));
        }
        out.flush();
        if (done != source.getSize()) {
            partial.deleteFile();
            return "Import failed: the copy came out short";
        }
    }

    target.deleteFile();
    if (!partial.moveFileTo(target)) {
        partial.deleteFile();
        return "Import failed: could not finalise the copy";
    }
    return {};
}

inline SoundLibraryBackgroundTask::Work makeImportWork(const juce::File& source,
                                                       const SoundInstrument& inst) {
    return [source, inst](SoundLibraryTaskProgress& progress, const std::atomic<bool>& cancel) -> juce::String {
        auto& store = SoundLibraryStore::getInstance();
        const auto patchFile = store.patchFileFor(inst);
        const auto folder = patchFile.getParentDirectory();
        if (!folder.isDirectory() && !folder.createDirectory())
            return "Cannot create the library folder (permissions?)";

        InstalledInstrument details;
        if (inst.isSoundFont()) {
            progress.set("Copying SoundFont into the library", 0.0f);
            const auto error = copyWithProgress(source, patchFile, progress, cancel);
            if (error.isNotEmpty() || cancel.load())
                return error;
            details.bytes = patchFile.getSize();
        } else {
            progress.set("Decoding Roland S-Series disk", 0.05f);
            RolandDiskExtractor::Sf2CompileResult compiled;
            juce::String error;
            const auto compileProgress = [&progress](double frac, const juce::String& stage) {
                progress.set(stage.isNotEmpty() ? stage : "Compiling multi-zone SF2 bank",
                             (float)juce::jlimit(0.0, 1.0, frac));
            };
            if (!RolandDiskExtractor::compilePatchToSf2(source, 0, patchFile, compiled, error,
                                                        {}, compileProgress)) {
                patchFile.deleteFile();
                return "Import failed: " + error;
            }
            details.rootNote = compiled.rootNote;
            details.hasLoop = compiled.hasLoop;
            details.sampleRate = compiled.sampleRate;
            details.bytes = patchFile.getSize();
        }

        progress.set("Registering in the library");
        if (!store.recordInstalled(inst, patchFile, details))
            return "Imported, but the library registry could not be updated";
        return {};
    };
}

} // namespace LibraryImport
} // namespace Fanfare
