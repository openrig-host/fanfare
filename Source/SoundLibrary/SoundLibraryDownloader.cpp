#include "SoundLibrary/SoundLibraryDownloader.h"
#include "FanfareConstants.h"
#include "SoundLibrary/PkwareExplode.h"
#include "SoundLibrary/RolandDiskExtractor.h"
#include "SoundLibrary/SoundLibraryIso.h"
#include "SoundLibrary/SoundLibraryPaths.h"
#include "SoundLibrary/SoundLibraryMd5.h"
#include "SoundLibrary/SoundLibrarySfzSf2Compiler.h"
#include "SoundLibrary/SoundLibrarySha256.h"
#include "SoundLibrary/SoundLibraryStore.h"

#include <cstring>
#include <map>
#include <memory>

namespace Fanfare {

namespace {

constexpr int kChunkSize = 64 * 1024;

namespace DownloadTuning {
constexpr int maxTransferAttempts = 3;
constexpr int backoffBaseMs = 2000;
constexpr int backoffPollMs = 100;
constexpr int connectionTimeoutMs = 15000;
constexpr int maxRedirects = 5;
constexpr int httpClientErrorFloor = 400;
constexpr int httpServerErrorFloor = 500;
constexpr int httpRequestTimeout = 408;
constexpr int httpTooManyRequests = 429;
constexpr int shutdownJoinMs = 10000;
} // namespace DownloadTuning

enum class TransferOutcome { Done, Retryable, Fatal, Cancelled };

bool httpStatusIsRetryable(int status) {
    return status >= DownloadTuning::httpServerErrorFloor ||
           status == DownloadTuning::httpRequestTimeout ||
           status == DownloadTuning::httpTooManyRequests;
}

bool isFinishedStage(SoundDownloadStage s) {
    return s == SoundDownloadStage::Complete || s == SoundDownloadStage::Failed ||
           s == SoundDownloadStage::Cancelled || s == SoundDownloadStage::Unavailable;
}

bool fileLooksLikeZip(const juce::File& file) {
    juce::FileInputStream in(file);
    if (!in.openedOk())
        return false;
    juce::uint8 magic[4] = {0, 0, 0, 0};
    if (in.read(magic, 4) < 4)
        return false;
    return magic[0] == 'P' && magic[1] == 'K';
}

bool fileLooksLikeSoundFont(const juce::File& file) {
    juce::FileInputStream in(file);
    if (!in.openedOk())
        return false;
    char magic[4] = {0, 0, 0, 0};
    if (in.read(magic, 4) < 4)
        return false;
    return std::memcmp(magic, "RIFF", 4) == 0;
}

bool fileLooksLikePkCubedBank(const juce::File& file) {
    juce::FileInputStream in(file);
    if (!in.openedOk())
        return false;
    char magic[4] = {0, 0, 0, 0};
    if (in.read(magic, 4) < 4)
        return false;
    return std::memcmp(magic, "BNK4", 4) == 0 || std::memcmp(magic, "BNK5", 4) == 0;
}

juce::String hashFileSha256(const juce::File& file, std::atomic<bool>& cancelFlag) {
    return SoundLibrarySha256::hashFile(file, cancelFlag);
}

// HTTP concurrency cap: one in-flight transfer per remote host. The pool may
// run two jobs at once, but two workers hammering the same mirror is exactly
// what the spec forbids. Gates live forever (bounded by distinct hosts).
juce::CriticalSection& hostGateFor(const juce::String& url) {
    static juce::CriticalSection mapLock;
    static std::map<juce::String, std::unique_ptr<juce::CriticalSection>> gates;
    const auto host = juce::URL(url).getDomain();
    const juce::ScopedLock sl(mapLock);
    auto& slot = gates[host];
    if (slot == nullptr)
        slot = std::make_unique<juce::CriticalSection>();
    return *slot;
}

bool ensureArchiveCacheDir(const juce::File& dir) {
    return dir.isDirectory() || dir.createDirectory();
}

// A cached payload is reused only when it still verifies: pinned sources must
// match their catalog SHA-256, unpinned ones must carry the right magic bytes.
bool cachedArchiveIsUsable(const juce::File& archive, const juce::String& expectedSha,
                           const juce::String& expectedMd5, bool expectSoundFont,
                           std::atomic<bool>& cancelFlag) {
    if (!archive.existsAsFile() || archive.getSize() <= 0)
        return false;
    if (expectedSha.isNotEmpty())
        return SoundLibrarySha256::hashFile(archive, cancelFlag).equalsIgnoreCase(expectedSha);
    if (expectedMd5.isNotEmpty())
        return SoundLibraryMd5::hashFile(archive, cancelFlag).equalsIgnoreCase(expectedMd5);
    return expectSoundFont ? (fileLooksLikeSoundFont(archive) || fileLooksLikeZip(archive) ||
                              fileLooksLikeIso(archive))
                           : fileLooksLikeZip(archive);
}

void writeArchiveCacheMeta(const juce::File& cacheDir, const SoundInstrument& inst,
                           const juce::File& archive) {
    auto* meta = new juce::DynamicObject();
    meta->setProperty("url", inst.url);
    meta->setProperty("sha256", inst.sha256);
    meta->setProperty("bytes", archive.getSize());
    meta->setProperty("instrument", inst.id);
    meta->setProperty("cached_at", juce::Time::getCurrentTime().toISO8601(false));
    auto metaFile = cacheDir.getChildFile(
        SoundLibraryDownloadManager::archiveCacheKey(inst.url) + ".json");
    metaFile.replaceWithText(juce::JSON::toString(juce::var(meta)));
}

// Extracts the largest plausible disk-image member of a downloaded archive.
bool extractDiskImageFromArchive(const juce::File& archive, const juce::File& targetDir,
                                 juce::File& outImage, juce::String& error) {
    juce::ZipFile zip(archive);
    if (zip.getNumEntries() <= 0) {
        if (PkwareExplode::extractLargestDiskImage(archive, targetDir, outImage, error))
            return true;
        if (error.isEmpty())
            error = "archive contains no entries";
        return false;
    }

    int bestIndex = -1;
    juce::int64 bestSize = -1;
    for (int i = 0; i < zip.getNumEntries(); ++i) {
        auto* entry = zip.getEntry(i);
        if (entry == nullptr || entry->filename.endsWithChar('/'))
            continue;
        const auto ext = entry->filename.fromLastOccurrenceOf(".", false, false).toLowerCase();
        const bool plausible = ext == "img" || ext == "out" || ext == "s50" || ext == "s55" ||
                               ext == "s33" || ext == "w30" || ext == "iso" || ext == "ima" ||
                               ext.isEmpty();
        if (!plausible)
            continue;
        if (entry->uncompressedSize > bestSize) {
            bestSize = entry->uncompressedSize;
            bestIndex = i;
        }
    }

    if (bestIndex < 0) {
        error = "archive has no disk image member";
        return false;
    }

    std::unique_ptr<juce::InputStream> stream(zip.createStreamForEntry(bestIndex));
    if (stream == nullptr) {
        // JUCE only supports Stored/Deflate; fall back to PKWARE Implode (Method 6).
        juce::String explodeError;
        if (PkwareExplode::extractLargestDiskImage(archive, targetDir, outImage, explodeError))
            return true;
        error = explodeError.isNotEmpty() ? explodeError : "cannot stream archive member";
        return false;
    }

    if (!targetDir.isDirectory() && !targetDir.createDirectory()) {
        error = "cannot create " + targetDir.getFullPathName();
        return false;
    }

    auto name = juce::File(zip.getEntry(bestIndex)->filename).getFileName();
    if (name.isEmpty())
        name = "disk.img";
    auto target = targetDir.getChildFile(name);
    target.deleteFile();

    juce::FileOutputStream out(target);
    if (!out.openedOk()) {
        error = "cannot write " + target.getFullPathName();
        return false;
    }
    out.writeFromInputStream(*stream, -1);
    out.flush();
    if (!target.existsAsFile() || target.getSize() == 0) {
        target.deleteFile();
        juce::String explodeError;
        if (PkwareExplode::extractLargestDiskImage(archive, targetDir, outImage, explodeError))
            return true;
        error = explodeError.isNotEmpty() ? explodeError : "archive member extracted empty";
        return false;
    }

    outImage = target;
    return true;
}

// Extracts the largest .sf2 member of a downloaded bank archive (some sound
// fonts ship as zip wrappers, e.g. ColomboGMGS2).
bool extractSoundFontFromArchive(const juce::File& archive, const juce::File& targetDir,
                                 juce::File& outSoundFont, juce::String& error) {
    juce::ZipFile zip(archive);
    if (zip.getNumEntries() <= 0) {
        error = "archive contains no entries";
        return false;
    }

    int bestIndex = -1;
    juce::int64 bestSize = -1;
    for (int i = 0; i < zip.getNumEntries(); ++i) {
        auto* entry = zip.getEntry(i);
        if (entry == nullptr || entry->filename.endsWithChar('/'))
            continue;
        if (!entry->filename.toLowerCase().endsWith(".sf2"))
            continue;
        if (entry->uncompressedSize > bestSize) {
            bestSize = entry->uncompressedSize;
            bestIndex = i;
        }
    }

    if (bestIndex < 0) {
        error = "archive contains no SoundFont bank";
        return false;
    }

    std::unique_ptr<juce::InputStream> stream(zip.createStreamForEntry(bestIndex));
    if (stream == nullptr) {
        error = "cannot stream archive member";
        return false;
    }

    if (!targetDir.isDirectory() && !targetDir.createDirectory()) {
        error = "cannot create " + targetDir.getFullPathName();
        return false;
    }

    auto name = juce::File(zip.getEntry(bestIndex)->filename).getFileName();
    if (name.isEmpty())
        name = "bank.sf2";
    auto target = targetDir.getChildFile(name);
    target.deleteFile();

    juce::FileOutputStream out(target);
    if (!out.openedOk()) {
        error = "cannot write " + target.getFullPathName();
        return false;
    }
    out.writeFromInputStream(*stream, -1);
    out.flush();
    if (!target.existsAsFile() || target.getSize() == 0) {
        error = "archive member extracted empty";
        return false;
    }

    outSoundFont = target;
    return true;
}

int extractPkCubedBanksFromArchive(const juce::File& archive,
                                   const juce::File& pkCubedDir,
                                   juce::String& error) {
    juce::ZipFile zip(archive);
    if (zip.getNumEntries() <= 0)
        return 0;

    int extracted = 0;
    for (int i = 0; i < zip.getNumEntries(); ++i) {
        auto* entry = zip.getEntry(i);
        if (entry == nullptr || entry->filename.endsWithChar('/'))
            continue;
        if (entry->filename.containsIgnoreCase("__MACOSX"))
            continue;
        const auto name = juce::File(entry->filename).getFileName();
        if (name.isEmpty() || name.startsWith("._") ||
            !name.toLowerCase().endsWith(".bin"))
            continue;

        std::unique_ptr<juce::InputStream> stream(zip.createStreamForEntry(i));
        if (stream == nullptr) {
            error = "cannot stream piano bank member " + name;
            return -1;
        }
        if (!pkCubedDir.isDirectory() && !pkCubedDir.createDirectory()) {
            error = "cannot create " + pkCubedDir.getFullPathName();
            return -1;
        }

        const auto part = pkCubedDir.getChildFile(name + ".part");
        const auto target = pkCubedDir.getChildFile(name);
        part.deleteFile();
        {
            juce::FileOutputStream out(part);
            if (!out.openedOk()) {
                error = "cannot write " + part.getFullPathName();
                return -1;
            }
            out.writeFromInputStream(*stream, -1);
            out.flush();
        }
        if (!fileLooksLikePkCubedBank(part)) {
            part.deleteFile();
            continue;
        }
        target.deleteFile();
        if (!part.moveFileTo(target)) {
            part.deleteFile();
            error = "cannot finalise piano bank " + name;
            return -1;
        }
        ++extracted;
    }
    return extracted;
}

} // namespace

//==============================================================================
void SoundLibraryDownloadManager::SharedState::setStage(SoundDownloadStage s, const juce::String& text) {
    if (text.isNotEmpty()) {
        const juce::ScopedLock sl(textLock);
        detail = text;
    }
    const int previous = stage.exchange((int)s);
    if (previous != (int)s && onStageChanged)
        onStageChanged();
}

void SoundLibraryDownloadManager::SharedState::setTempFile(const juce::File& f) {
    const juce::ScopedLock sl(textLock);
    tempFile = f;
}

juce::File SoundLibraryDownloadManager::SharedState::getTempFile() const {
    const juce::ScopedLock sl(textLock);
    return tempFile;
}

juce::String SoundLibraryDownloadManager::SharedState::getDetail() const {
    const juce::ScopedLock sl(textLock);
    return detail;
}

juce::String SoundLibraryDownloadManager::SharedState::getError() const {
    const juce::ScopedLock sl(textLock);
    return error;
}

//==============================================================================
class SoundLibraryDownloadManager::Job : public juce::ThreadPoolJob {
public:
    Job(const SoundInstrument& instrument, std::shared_ptr<SharedState> shared)
        : juce::ThreadPoolJob("fanfare-soundlib-" + instrument.id),
          inst(instrument),
          state(std::move(shared)) {}

    JobStatus runJob() override {
        auto& store = SoundLibraryStore::getInstance();

        if (inst.isUnavailable()) {
            state->setStage(SoundDownloadStage::Unavailable,
                            "No public mirror curated for this source yet");
            return jobHasFinished;
        }

        auto tmpDir = store.cacheTmpDir();
        if (!tmpDir.isDirectory() && !tmpDir.createDirectory()) {
            fail("cannot create cache folder: " + tmpDir.getFullPathName());
            return jobHasFinished;
        }

        auto partFile = tmpDir.getChildFile(inst.id + ".part");
        state->setTempFile(partFile);

        // ---- permanent archive cache ---------------------------------------
        // Payloads are cached by source URL (not per patch), so every preset
        // that ships inside one archive shares a single download. Entries live
        // under <app>/sound_library until the user deletes them.
        const auto cacheDir = archiveCacheDirectory();
        const auto cachedArchive = cachedArchivePath(inst.url);
        juce::File sourceFile;

        {
            // HTTP concurrency cap: one transfer at a time per remote host.
            juce::CriticalSection& gate = hostGateFor(inst.url);
            const juce::ScopedLock sl(gate);

            if (cachedArchive.existsAsFile() &&
                cachedArchiveIsUsable(cachedArchive, inst.sha256, inst.md5,
                                      inst.isSoundFont(), state->cancelRequested)) {
                sourceFile = cachedArchive;
                state->bytesTotal.store(sourceFile.getSize());
                state->bytesDone.store(sourceFile.getSize());
                state->fraction.store(1.0f);
                state->setStage(SoundDownloadStage::Verifying, "Using cached archive");
            } else {
                juce::int64 written = 0;
                juce::String problem;
                bool transferred = false;
                for (int attempt = 1; attempt <= DownloadTuning::maxTransferAttempts; ++attempt) {
                    const auto outcome = transferOnce(partFile, written, problem);
                    if (outcome == TransferOutcome::Cancelled) {
                        finishCancelled(partFile);
                        return jobHasFinished;
                    }
                    if (outcome == TransferOutcome::Done) {
                        transferred = true;
                        break;
                    }
                    partFile.deleteFile();
                    if (outcome == TransferOutcome::Fatal ||
                        attempt == DownloadTuning::maxTransferAttempts) {
                        fail(outcome == TransferOutcome::Fatal
                                 ? problem
                                 : problem + " (gave up after " + juce::String(attempt) + " attempts)");
                        return jobHasFinished;
                    }
                    if (!backOff(attempt, problem)) {
                        finishCancelled(partFile);
                        return jobHasFinished;
                    }
                }
                if (!transferred || written <= 0) {
                    partFile.deleteFile();
                    fail("mirror returned an empty payload");
                    return jobHasFinished;
                }

                // ---- integrity ---------------------------------------------------
                if (inst.sha256.isNotEmpty()) {
                    state->setStage(SoundDownloadStage::Verifying, "Checking integrity");
                    const auto digest = SoundLibrarySha256::hashFile(partFile, state->cancelRequested);
                    if (state->cancelRequested.load()) {
                        finishCancelled(partFile);
                        return jobHasFinished;
                    }
                    if (!digest.equalsIgnoreCase(inst.sha256)) {
                        partFile.deleteFile();
                        fail("integrity check failed - the payload was discarded");
                        return jobHasFinished;
                    }
                }
                if (inst.sha256.isEmpty() && inst.md5.isNotEmpty()) {
                    state->setStage(SoundDownloadStage::Verifying, "Checking integrity (MD5)");
                    const auto digest = SoundLibraryMd5::hashFile(partFile, state->cancelRequested);
                    if (state->cancelRequested.load()) {
                        finishCancelled(partFile);
                        return jobHasFinished;
                    }
                    if (!digest.equalsIgnoreCase(inst.md5)) {
                        partFile.deleteFile();
                        fail("integrity check failed - the payload was discarded");
                        return jobHasFinished;
                    }
                }
                if (inst.isSoundFont() && !fileLooksLikeSoundFont(partFile) &&
                    !fileLooksLikeZip(partFile) && !fileLooksLikeIso(partFile)) {
                    partFile.deleteFile();
                    fail("payload is not a SoundFont bank");
                    return jobHasFinished;
                }

                // Verified: promote into the permanent cache. A failed promote
                // still installs from the temp file, so cache trouble never
                // turns a good download into a failure.
                if (ensureArchiveCacheDir(cacheDir)) {
                    cachedArchive.deleteFile();
                    if (partFile.moveFileTo(cachedArchive) || partFile.copyFileTo(cachedArchive)) {
                        writeArchiveCacheMeta(cacheDir, inst, cachedArchive);
                        sourceFile = cachedArchive;
                    }
                }
                if (sourceFile == juce::File())
                    sourceFile = partFile;
            }
        }

        if (state->cancelRequested.load()) {
            finishCancelled(partFile);
            return jobHasFinished;
        }

        // ---- install -------------------------------------------------------
        state->setStage(SoundDownloadStage::Extracting, "Extracting patches");
        const bool sharedBank = store.usesSharedBank(inst);
        auto patchFile = store.patchFileFor(inst);
        if (!sharedBank) {
            auto targetDir = store.directoryFor(inst);
            if (!targetDir.isDirectory() && !targetDir.createDirectory()) {
                partFile.deleteFile();
                fail("cannot create the library folder (permissions?)");
                return jobHasFinished;
            }
            patchFile.deleteFile();
        }

        InstalledInstrument details;
        juce::File rolandDiskSource;
        juce::File rolandCleanupDir;

        const bool archive = fileLooksLikeZip(sourceFile) && !inst.isSoundFont();
        if (archive) {
            state->setStage(SoundDownloadStage::Extracting, "Decoding Roland S-Series disk");
            juce::File image;
            juce::String error;
            if (!extractDiskImageFromArchive(sourceFile, tmpDir.getChildFile(inst.id), image, error)) {
                partFile.deleteFile();
                fail(error);
                return jobHasFinished;
            }

            RolandDiskExtractor::Sf2CompileResult compiled;
            const auto compileProgress = [this](double frac, const juce::String& stage) {
                state->fraction.store((float)juce::jlimit(0.0, 1.0, frac));
                if (stage.isNotEmpty())
                    state->setStage(SoundDownloadStage::Extracting, stage);
            };
            if (!RolandDiskExtractor::compilePatchToSf2(image, inst.toneIndex, patchFile, compiled,
                                                        error, inst.subToneName, compileProgress)) {
                patchFile.deleteFile();
                partFile.deleteFile();
                image.getParentDirectory().deleteRecursively();
                fail(error);
                return jobHasFinished;
            }
            details.rootNote = compiled.rootNote;
            details.hasLoop = compiled.hasLoop;
            details.sampleRate = compiled.sampleRate;
            details.bytes = patchFile.getSize();
            rolandDiskSource = image;
            rolandCleanupDir = image.getParentDirectory();
        } else if (inst.isRolandDisk()) {
            state->setStage(SoundDownloadStage::Extracting, "Decoding Roland S-Series disk");
            RolandDiskExtractor::Sf2CompileResult compiled;
            juce::String error;
            const auto compileProgress = [this](double frac, const juce::String& stage) {
                state->fraction.store((float)juce::jlimit(0.0, 1.0, frac));
                if (stage.isNotEmpty())
                    state->setStage(SoundDownloadStage::Extracting, stage);
            };
            if (!RolandDiskExtractor::compilePatchToSf2(sourceFile, inst.toneIndex, patchFile,
                                                        compiled, error, inst.subToneName,
                                                        compileProgress)) {
                patchFile.deleteFile();
                partFile.deleteFile();
                fail(error);
                return jobHasFinished;
            }
            details.rootNote = compiled.rootNote;
            details.hasLoop = compiled.hasLoop;
            details.sampleRate = compiled.sampleRate;
            details.bytes = patchFile.getSize();
            rolandDiskSource = sourceFile;
        } else if (inst.isPkCubedBank()) {
            if (!fileLooksLikePkCubedBank(sourceFile)) {
                partFile.deleteFile();
                fail("payload is not a valid PKCubed piano bank (expected BNK4/BNK5)");
                return jobHasFinished;
            }
            state->setStage(SoundDownloadStage::Extracting, "Installing piano bank");
            const auto destDir = patchFile.getParentDirectory();
            if (!destDir.isDirectory() && !destDir.createDirectory()) {
                partFile.deleteFile();
                fail("cannot create pkcubed library folder");
                return jobHasFinished;
            }
            const auto partial = patchFile.getSiblingFile(patchFile.getFileName() + ".part");
            partial.deleteFile();
            if (!sourceFile.copyFileTo(partial) || partial.getSize() != sourceFile.getSize()) {
                partial.deleteFile();
                partFile.deleteFile();
                fail("cannot copy piano bank into library");
                return jobHasFinished;
            }
            patchFile.deleteFile();
            if (!partial.moveFileTo(patchFile)) {
                partial.deleteFile();
                partFile.deleteFile();
                fail("cannot finalise piano bank in library");
                return jobHasFinished;
            }
            details.bytes = patchFile.getSize();
        } else {
            // SoundFont payload: a bare .sf2, or a bank shipped as a zip /
            // ISO wrapper (unwrap the wanted member; the cached payload keeps
            // the original archive so its pinned hash stays valid).
            juce::File bankFile = sourceFile;
            juce::File unwrapDir;
            if (fileLooksLikeSoundFont(bankFile)) {
                // Already a raw .sf2 bank; no unwrapping needed.
            } else if (fileLooksLikeZip(bankFile)) {
                state->setStage(SoundDownloadStage::Extracting, "Unwrapping bank archive");
                unwrapDir = tmpDir.getChildFile(inst.id + "-bank");
                juce::String error;
                if (!extractSoundFontFromArchive(bankFile, unwrapDir, bankFile, error)) {
                    unwrapDir.deleteRecursively();
                    // Last resort for sample-tree archives (SFZ + WAV, e.g. the
                    // Salamander family): extract the tree and compile an SF2.
                    state->setStage(SoundDownloadStage::Extracting, "Listing archive");
                    juce::ZipFile listing(sourceFile);
                    bool hasSfz = false;
                    for (int i = 0; i < listing.getNumEntries(); ++i)
                        if (auto *e = listing.getEntry(i))
                            if (e->filename.toLowerCase().endsWith(".sfz"))
                                hasSfz = true;
                    if (!hasSfz) {
                        partFile.deleteFile();
                        fail(error);
                        return jobHasFinished;
                    }
                    state->setStage(SoundDownloadStage::Extracting,
                                    "Extracting SFZ sample tree");
                    unwrapDir = tmpDir.getChildFile(inst.id + "-tree");
                    unwrapDir.deleteRecursively();
                    juce::ZipFile treeZip(sourceFile);
                    if (!treeZip.uncompressTo(unwrapDir, true)) {
                        unwrapDir.deleteRecursively();
                        partFile.deleteFile();
                        fail("cannot extract the sample tree");
                        return jobHasFinished;
                    }

                    // Pick the primary .sfz file (preferring flat.Recommended / sfz_live, then largest)
                    auto sfzFiles = unwrapDir.findChildFiles(juce::File::findFiles, true, "*.sfz");
                    juce::File chosenSfz;
                    juce::int64 bestScore = -1;
                    for (const auto& f : sfzFiles) {
                        if (f.getFileName().startsWith("._") ||
                            f.getFullPathName().containsIgnoreCase("__MACOSX"))
                            continue;
                        const bool preferred = f.getFileName().containsIgnoreCase("flat.Recommended") ||
                                               f.getFileName().containsIgnoreCase("sfz_live");
                        const juce::int64 score = f.getSize() + (preferred ? 1000000000LL : 0LL);
                        if (score > bestScore) {
                            bestScore = score;
                            chosenSfz = f;
                        }
                    }
                    if (!chosenSfz.existsAsFile()) {
                        unwrapDir.deleteRecursively();
                        partFile.deleteFile();
                        fail("no usable .sfz instrument found in archive");
                        return jobHasFinished;
                    }

                    const auto relSfz = chosenSfz.getRelativePathFrom(unwrapDir);
                    const auto destDir = patchFile.getParentDirectory();
                    destDir.deleteRecursively();
                    if (!unwrapDir.moveFileTo(destDir)) {
                        unwrapDir.deleteRecursively();
                        partFile.deleteFile();
                        fail("cannot move SFZ sample tree into library");
                        return jobHasFinished;
                    }
                    patchFile = destDir.getChildFile(relSfz);
                    juce::int64 treeBytes = 0;
                    for (const auto& f : destDir.findChildFiles(juce::File::findFiles, true))
                        treeBytes += f.getSize();
                    details.bytes = treeBytes;
                }
                if (!patchFile.hasFileExtension(".sfz")) {
                    const auto pkDir = SoundLibraryStore::getInstance().libraryRoot().getChildFile("pkcubed");
                    juce::String pkErr;
                    if (extractPkCubedBanksFromArchive(sourceFile, pkDir, pkErr) < 0) {
                        unwrapDir.deleteRecursively();
                        partFile.deleteFile();
                        fail(pkErr);
                        return jobHasFinished;
                    }
                }
            } else if (fileLooksLikeIso(bankFile)) {
                state->setStage(SoundDownloadStage::Extracting, "Mounting CD image");
                unwrapDir = tmpDir.getChildFile(inst.id + "-bank");
                juce::File isoFile = bankFile;
                juce::String error;
                if (!extractIsoSoundFont(isoFile, inst.archiveMember, unwrapDir, bankFile,
                                         error)) {
                    unwrapDir.deleteRecursively();
                    partFile.deleteFile();
                    fail(error);
                    return jobHasFinished;
                }
            }

            if (!patchFile.hasFileExtension(".sfz")) {
                if (!fileLooksLikeSoundFont(bankFile)) {
                    if (unwrapDir.isDirectory())
                        unwrapDir.deleteRecursively();
                    partFile.deleteFile();
                    fail("payload is not a SoundFont bank");
                    return jobHasFinished;
                }
                // Copy (never move) so the permanent archive cache keeps its copy.
                state->setStage(SoundDownloadStage::Extracting, sharedBank ? "Adding to shared bank"
                                                                           : "Copying into library");
                juce::String installError;
                const bool placed = sharedBank
                                        ? store.installSharedBank(inst, bankFile, patchFile, installError)
                                        : bankFile.copyFileTo(patchFile);
                if (!placed) {
                    if (unwrapDir.isDirectory())
                        unwrapDir.deleteRecursively();
                    partFile.deleteFile();
                    fail(installError.isNotEmpty() ? installError
                                                   : "cannot copy the patch into the library");
                    return jobHasFinished;
                }
                if (unwrapDir.isDirectory())
                    unwrapDir.deleteRecursively();
                details.bytes = patchFile.getSize();
            }
        }

        if (!store.recordInstalled(inst, patchFile, details)) {
            if (rolandCleanupDir != juce::File() && rolandCleanupDir.isDirectory())
                rolandCleanupDir.deleteRecursively();
            fail("patch stored, but the library registry could not be updated");
            return jobHasFinished;
        }

        // Unpack / register sibling catalog entries that live in the same
        // downloaded archive or shared bank so the entire downloaded library
        // immediately appears as available locally.
        if (inst.isSoundFont() && inst.url.isNotEmpty()) {
            const auto& allCatalog = SoundLibraryCatalog::getInstance().instruments();
            if (sharedBank) {
                for (const auto& sibling : allCatalog) {
                    if (state->cancelRequested.load())
                        break;
                    if (sibling.id == inst.id || sibling.url != inst.url ||
                        sibling.archiveMember != inst.archiveMember ||
                        store.isInstalled(sibling.id))
                        continue;
                    InstalledInstrument sibDetails;
                    sibDetails.bytes = details.bytes;
                    store.recordInstalled(sibling, patchFile, sibDetails);
                }
            } else if (fileLooksLikeIso(sourceFile)) {
                std::vector<const SoundInstrument*> isoSiblings;
                for (const auto& sibling : allCatalog) {
                    if (sibling.id != inst.id && sibling.url == inst.url &&
                        sibling.archiveMember.isNotEmpty() && !store.isInstalled(sibling.id))
                        isoSiblings.push_back(&sibling);
                }
                const int totalSibs = (int)isoSiblings.size();
                for (int idx = 0; idx < totalSibs; ++idx) {
                    if (state->cancelRequested.load() || shouldExit())
                        break;
                    const auto* sibling = isoSiblings[(size_t)idx];
                    state->setStage(SoundDownloadStage::Extracting,
                                    "Unpacking CD (" + juce::String(idx + 1) + "/" +
                                        juce::String(totalSibs) + "): " + sibling->name);
                    auto sibUnwrap = tmpDir.getChildFile(sibling->id + "-bank");
                    juce::File sibExtracted;
                    juce::String sibErr;
                    if (extractIsoSoundFont(sourceFile, sibling->archiveMember, sibUnwrap,
                                            sibExtracted, sibErr) &&
                        fileLooksLikeSoundFont(sibExtracted)) {
                        auto sibDir = store.directoryFor(*sibling);
                        if (sibDir.isDirectory() || sibDir.createDirectory()) {
                            auto sibPatch = store.patchFileFor(*sibling);
                            if (sibExtracted.copyFileTo(sibPatch)) {
                                InstalledInstrument sibDetails;
                                sibDetails.bytes = sibPatch.getSize();
                                store.recordInstalled(*sibling, sibPatch, sibDetails);
                            }
                        }
                    }
                    if (sibUnwrap.isDirectory())
                        sibUnwrap.deleteRecursively();
                }
            }
        } else if (inst.isRolandDisk() && inst.url.isNotEmpty() && rolandDiskSource.existsAsFile()) {
            const auto& allCatalog = SoundLibraryCatalog::getInstance().instruments();
            std::vector<const SoundInstrument*> rolandSiblings;
            for (const auto& sibling : allCatalog) {
                if (sibling.isRolandDisk() && sibling.url == inst.url &&
                    sibling.id != inst.id && !store.isInstalled(sibling.id))
                    rolandSiblings.push_back(&sibling);
            }
            const int totalSibs = (int)rolandSiblings.size();
            for (int idx = 0; idx < totalSibs; ++idx) {
                if (state->cancelRequested.load() || shouldExit())
                    break;
                const auto* sibling = rolandSiblings[(size_t)idx];
                state->setStage(SoundDownloadStage::Extracting,
                                "Extracting disk (" + juce::String(idx + 1) + "/" +
                                    juce::String(totalSibs) + "): " + sibling->name);
                auto sibDir = store.directoryFor(*sibling);
                if (sibDir.isDirectory() || sibDir.createDirectory()) {
                    auto sibPatch = store.patchFileFor(*sibling);
                    RolandDiskExtractor::Sf2CompileResult sibCompiled;
                    juce::String sibErr;
                    if (RolandDiskExtractor::compilePatchToSf2(
                            rolandDiskSource, sibling->toneIndex, sibPatch, sibCompiled, sibErr,
                            sibling->subToneName)) {
                        InstalledInstrument sibDetails;
                        sibDetails.rootNote = sibCompiled.rootNote;
                        sibDetails.hasLoop = sibCompiled.hasLoop;
                        sibDetails.sampleRate = sibCompiled.sampleRate;
                        sibDetails.bytes = sibPatch.getSize();
                        store.recordInstalled(*sibling, sibPatch, sibDetails);
                    } else {
                        sibPatch.deleteFile();
                    }
                }
            }
        }

        if (rolandCleanupDir != juce::File() && rolandCleanupDir.isDirectory())
            rolandCleanupDir.deleteRecursively();

        partFile.deleteFile();
        state->fraction.store(1.0f);
        state->setStage(SoundDownloadStage::Complete, "Ready");
        return jobHasFinished;
    }

    void requestCancel() { state->cancelRequested.store(true); }

private:
    void fail(const juce::String& message) {
        {
            const juce::ScopedLock sl(state->textLock);
            state->error = message;
        }
        state->setStage(SoundDownloadStage::Failed, message);
    }

    bool cancelled() { return shouldExit() || state->cancelRequested.load(); }

    void finishCancelled(const juce::File& partFile) {
        if (state->pauseRequested.load()) {
            const auto total = state->bytesTotal.load();
            const auto done = partFile.existsAsFile() ? partFile.getSize() : state->bytesDone.load();
            const int pct = total > 0 ? juce::roundToInt((float)((double)done / (double)total) * 100.0f) : 0;
            state->bytesDone.store(done);
            if (total > 0)
                state->fraction.store(juce::jlimit(0.0f, 1.0f, (float)((double)done / (double)total)));
            state->setStage(SoundDownloadStage::Cancelled,
                            pct > 0 ? ("Paused at " + juce::String(pct) + "%") : juce::String("Paused"));
            return;
        }
        partFile.deleteFile();
        state->setStage(SoundDownloadStage::Cancelled, "Cancelled");
    }

    // Waits out an exponential backoff, publishing the countdown so the card
    // shows why nothing is moving. Returns false if cancelled meanwhile.
    bool backOff(int attempt, const juce::String& problem) {
        const int waitMs = DownloadTuning::backoffBaseMs << (attempt - 1);
        for (int waited = 0; waited < waitMs; waited += DownloadTuning::backoffPollMs) {
            if (cancelled())
                return false;
            const int remainingSeconds = (waitMs - waited + 999) / 1000;
            state->setStage(SoundDownloadStage::Transferring,
                            "Retrying in " + juce::String(remainingSeconds) + "s (attempt " +
                                juce::String(attempt + 1) + " of " +
                                juce::String(DownloadTuning::maxTransferAttempts) + "): " + problem);
            juce::Thread::sleep(DownloadTuning::backoffPollMs);
        }
        return !cancelled();
    }

    TransferOutcome transferOnce(const juce::File& partFile, juce::int64& written,
                                 juce::String& problem) {
        const juce::int64 existingBytes = partFile.existsAsFile() ? partFile.getSize() : 0;
        written = 0;
        state->setStage(SoundDownloadStage::Transferring,
                        existingBytes > 0 ? "Resuming" : "Connecting");

        juce::String headers = "User-Agent: Fanfare/1.0\r\n";
        if (existingBytes > 0)
            headers << "Range: bytes=" << juce::String(existingBytes) << "-\r\n";

        int httpStatus = 0;
        juce::URL url(inst.url);
        auto options = juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
                           .withConnectionTimeoutMs(DownloadTuning::connectionTimeoutMs)
                           .withNumRedirectsToFollow(DownloadTuning::maxRedirects)
                           .withStatusCode(&httpStatus)
                           .withExtraHeaders(headers);

        std::unique_ptr<juce::InputStream> stream(url.createInputStream(options));
        if (httpStatus == 416 && existingBytes > 0) {
            partFile.deleteFile();
            problem = "range reset";
            return TransferOutcome::Retryable;
        }
        if (httpStatus >= DownloadTuning::httpClientErrorFloor) {
            problem = "the mirror answered HTTP " + juce::String(httpStatus);
            return httpStatusIsRetryable(httpStatus) ? TransferOutcome::Retryable
                                                     : TransferOutcome::Fatal;
        }
        if (stream == nullptr) {
            problem = "cannot reach the mirror for this source";
            return TransferOutcome::Retryable;
        }

        const bool resuming = (httpStatus == 206 && existingBytes > 0);
        const juce::int64 reportedStreamLen = stream->getTotalLength();
        const juce::int64 reportedLength =
            resuming ? (reportedStreamLen > 0 ? existingBytes + reportedStreamLen : 0)
                     : reportedStreamLen;
        const juce::int64 expected = reportedLength > 0 ? reportedLength : inst.expectedBytes;
        state->bytesTotal.store(expected);

        if (!resuming) {
            partFile.deleteFile();
            state->fraction.store(0.0f);
            state->bytesDone.store(0);
        } else {
            written = existingBytes;
            state->bytesDone.store(written);
            if (expected > 0)
                state->fraction.store(juce::jlimit(0.0f, 1.0f, (float)((double)written / (double)expected)));
        }

        juce::FileOutputStream out(partFile);
        if (!out.openedOk()) {
            problem = "cannot write to the cache folder (permissions?)";
            return TransferOutcome::Fatal;
        }
        if (resuming)
            out.setPosition(existingBytes);

        std::vector<char> buffer((size_t)kChunkSize);
        while (!stream->isExhausted()) {
            if (cancelled())
                return TransferOutcome::Cancelled;

            const int read = stream->read(buffer.data(), kChunkSize);
            if (read <= 0)
                break;
            if (!out.write(buffer.data(), (size_t)read)) {
                problem = "cannot write to the cache folder (disk full?)";
                return TransferOutcome::Fatal;
            }
            written += read;
            state->bytesDone.store(written);
            if (expected > 0) {
                const auto fraction =
                    juce::jlimit(0.0f, 1.0f, (float)((double)written / (double)expected));
                state->fraction.store(fraction);
                state->setStage(SoundDownloadStage::Transferring,
                                juce::String(juce::roundToInt(fraction * 100.0f)) + "%");
            }
        }
        out.flush();

        if (reportedLength > 0 && written != reportedLength) {
            problem = "the download was cut short (" + juce::String(written) + " of " +
                      juce::String(reportedLength) + " bytes)";
            return TransferOutcome::Retryable;
        }
        return TransferOutcome::Done;
    }

    SoundInstrument inst;
    std::shared_ptr<SharedState> state;
};

//==============================================================================
SoundLibraryDownloadManager& SoundLibraryDownloadManager::getInstance() {
    static SoundLibraryDownloadManager instance;
    return instance;
}

juce::File SoundLibraryDownloadManager::archiveCacheDirectory() {
    return Fanfare::soundLibraryArchiveCacheDir();
}

juce::String SoundLibraryDownloadManager::archiveCacheKey(const juce::String& url) {
    return SoundLibrarySha256::hashHex(url.toRawUTF8(), (std::size_t)url.getNumBytesAsUTF8())
        .substring(0, 20);
}

juce::File SoundLibraryDownloadManager::cachedArchivePath(const juce::String& url) {
    auto name = url.upToFirstOccurrenceOf("?", false, false)
                    .fromLastOccurrenceOf("/", false, false);
    name = name.retainCharacters(
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-");
    if (name.isEmpty() || name.length() > 80)
        name = "archive";
    return archiveCacheDirectory().getChildFile(name + "-" + archiveCacheKey(url));
}

int SoundLibraryDownloadManager::purgeArchiveCache() {
    const auto dir = archiveCacheDirectory();
    if (!dir.isDirectory())
        return 0;
    juce::Array<juce::File> entries;
    dir.findChildFiles(entries, juce::File::findFiles | juce::File::findDirectories, false);
    int removed = 0;
    for (const auto& e : entries)
        if (e.deleteRecursively())
            ++removed;
    return removed;
}

SoundLibraryDownloadManager::SoundLibraryDownloadManager() : juce::ThreadPool(4) {}

SoundLibraryDownloadManager::~SoundLibraryDownloadManager() {
    {
        const juce::ScopedLock sl(jobsLock);
        for (auto& kv : states)
            if (kv.second != nullptr)
                kv.second->cancelRequested.store(true);
    }
    removeAllJobs(true, DownloadTuning::shutdownJoinMs);

    // A worker that outlived the join must never be destroyed under the pool.
    const juce::ScopedLock sl(jobsLock);
    for (auto& kv : jobs)
        if (kv.second != nullptr && contains(kv.second.get()))
            kv.second.release();
    for (auto& job : retired)
        if (job != nullptr && contains(job.get()))
            job.release();
}
std::shared_ptr<SoundLibraryDownloadManager::SharedState>
SoundLibraryDownloadManager::stateFor(const juce::String& id) const {
    const juce::ScopedLock sl(jobsLock);
    auto it = states.find(id);
    return it != states.end() ? it->second : nullptr;
}

void SoundLibraryDownloadManager::purgeRetiredLocked() {
    for (auto it = retired.begin(); it != retired.end();) {
        if (*it == nullptr || !contains(it->get()))
            it = retired.erase(it);
        else
            ++it;
    }
}

void SoundLibraryDownloadManager::enqueue(const SoundInstrument& inst) {
    {
        const juce::ScopedLock sl(jobsLock);
        purgeRetiredLocked();
        auto existing = jobs.find(inst.id);
        auto existingState = states.find(inst.id);
        if (existing != jobs.end() && existingState != states.end() &&
            existingState->second != nullptr &&
            !isFinishedStage((SoundDownloadStage)existingState->second->stage.load()))
            return; // already running

        if (existing != jobs.end() && existing->second != nullptr)
            retired.push_back(std::move(existing->second));

        auto state = std::make_shared<SharedState>();
        state->instrumentName = inst.name;
        state->seq = nextSeq.fetch_add(1);
        state->onStageChanged = [this, id = inst.id] { notifyStateChanged(id); };
        states[inst.id] = state;
        auto job = std::make_unique<Job>(inst, state);
        addJob(job.get(), false);
        jobs[inst.id] = std::move(job);
        state->setStage(SoundDownloadStage::Queued, "Queued");
    }
    notifyStateChanged(inst.id);
}

void SoundLibraryDownloadManager::pause(const juce::String& id) {
    std::unique_ptr<Job> removedQueued;
    std::shared_ptr<SharedState> state;
    bool jobStillRunning = false;
    {
        const juce::ScopedLock sl(jobsLock);
        purgeRetiredLocked();
        auto st = states.find(id);
        if (st != states.end())
            state = st->second;
        if (state != nullptr) {
            state->pauseRequested.store(true);
            state->cancelRequested.store(true);
        }

        auto jt = jobs.find(id);
        if (jt != jobs.end() && jt->second != nullptr) {
            if (removeJob(jt->second.get(), false, 0)) {
                removedQueued = std::move(jt->second);
                jobs.erase(jt);
            } else {
                jobStillRunning = true;
            }
        }
    }
    removedQueued.reset();

    if (state != nullptr && !isFinishedStage((SoundDownloadStage)state->stage.load())) {
        if (jobStillRunning) {
            state->setStage((SoundDownloadStage)state->stage.load(), "Pausing");
        } else {
            state->setStage(SoundDownloadStage::Cancelled, "Paused");
        }
    }
    notifyStateChanged(id);
}

juce::int64 SoundLibraryDownloadManager::pausedPartBytes(const juce::String& id) const {
    const auto partFile = SoundLibraryStore::getInstance().cacheTmpDir().getChildFile(id + ".part");
    return partFile.existsAsFile() ? partFile.getSize() : 0;
}

void SoundLibraryDownloadManager::cancel(const juce::String& id) {
    std::unique_ptr<Job> removedQueued;
    std::shared_ptr<SharedState> state;
    bool jobStillRunning = false;
    {
        const juce::ScopedLock sl(jobsLock);
        purgeRetiredLocked();
        auto st = states.find(id);
        if (st != states.end())
            state = st->second;
        if (state != nullptr) {
            state->pauseRequested.store(false);
            state->cancelRequested.store(true);
        }

        auto jt = jobs.find(id);
        if (jt != jobs.end() && jt->second != nullptr) {
            // A queued job leaves the pool at once; a running one is told to exit
            // and stays alive until it has, so the pool never sees a dead pointer.
            if (removeJob(jt->second.get(), false, 0)) {
                removedQueued = std::move(jt->second);
                jobs.erase(jt);
            } else {
                jobStillRunning = true;
            }
        }
    }
    removedQueued.reset();

    if (state != nullptr && !isFinishedStage((SoundDownloadStage)state->stage.load())) {
        if (jobStillRunning) {
            state->setStage((SoundDownloadStage)state->stage.load(), "Cancelling");
        } else {
            const auto pf = state->getTempFile().existsAsFile()
                                ? state->getTempFile()
                                : SoundLibraryStore::getInstance().cacheTmpDir().getChildFile(id + ".part");
            pf.deleteFile();
            state->setStage(SoundDownloadStage::Cancelled, "Cancelled");
        }
    } else {
        // Also discard any paused .part file when explicitly aborted.
        SoundLibraryStore::getInstance().cacheTmpDir().getChildFile(id + ".part").deleteFile();
    }
    notifyStateChanged(id);
}
void SoundLibraryDownloadManager::cancelAll() {
    juce::StringArray ids;
    {
        const juce::ScopedLock sl(jobsLock);
        for (const auto& kv : jobs) {
            const auto st = states.find(kv.first);
            if (st != states.end() && st->second != nullptr &&
                !isFinishedStage((SoundDownloadStage)st->second->stage.load()))
                ids.add(kv.first);
        }
    }
    for (const auto& id : ids)
        cancel(id);
}

std::vector<QueuedJobSummary> SoundLibraryDownloadManager::allJobs() const {
    std::vector<QueuedJobSummary> out;
    {
        const juce::ScopedLock sl(jobsLock);
        out.reserve(states.size());
        for (const auto& kv : states) {
            if (kv.second == nullptr)
                continue;
            const auto& st = kv.second;
            QueuedJobSummary item;
            item.id = kv.first;
            item.name = st->instrumentName.isNotEmpty() ? st->instrumentName : kv.first;
            item.enqueuedSeq = st->seq;
            item.snapshot.stage = (SoundDownloadStage)st->stage.load();
            item.snapshot.fraction = st->fraction.load();
            item.snapshot.bytesDone = st->bytesDone.load();
            item.snapshot.bytesTotal = st->bytesTotal.load();
            item.snapshot.detail = st->getDetail();
            item.snapshot.error = st->getError();
            out.push_back(std::move(item));
        }
    }
    std::sort(out.begin(), out.end(),
              [](const QueuedJobSummary& a, const QueuedJobSummary& b) {
                  const bool aAct = a.snapshot.isActive();
                  const bool bAct = b.snapshot.isActive();
                  if (aAct != bAct)
                      return aAct;
                  return a.enqueuedSeq > b.enqueuedSeq;
              });
    return out;
}

SoundDownloadSnapshot SoundLibraryDownloadManager::snapshot(const juce::String& id) const {
    SoundDownloadSnapshot snap;
    auto state = stateFor(id);
    if (state == nullptr)
        return snap;

    snap.stage = (SoundDownloadStage)state->stage.load();
    snap.fraction = state->fraction.load();
    snap.bytesDone = state->bytesDone.load();
    snap.bytesTotal = state->bytesTotal.load();
    snap.detail = state->getDetail();
    snap.error = state->getError();
    return snap;
}

bool SoundLibraryDownloadManager::isBusy(const juce::String& id) const {
    auto state = stateFor(id);
    if (state == nullptr)
        return false;
    const auto stage = (SoundDownloadStage)state->stage.load();
    return stage != SoundDownloadStage::Idle && !isFinishedStage(stage);
}

int SoundLibraryDownloadManager::activeCount() const {
    const juce::ScopedLock sl(jobsLock);
    int count = 0;
    for (const auto& kv : jobs) {
        const auto state = states.find(kv.first);
        if (state == states.end() || state->second == nullptr)
            continue;
        if (!isFinishedStage((SoundDownloadStage)state->second->stage.load()))
            ++count;
    }
    return count;
}

bool SoundLibraryDownloadManager::hasActiveWork() const { return activeCount() > 0; }

void SoundLibraryDownloadManager::clearFinished() {
    const juce::ScopedLock sl(jobsLock);
    for (auto it = jobs.begin(); it != jobs.end();) {
        const auto state = states.find(it->first);
        const auto stage = state != states.end() && state->second != nullptr
                               ? (SoundDownloadStage)state->second->stage.load()
                               : SoundDownloadStage::Idle;
        if (isFinishedStage(stage) && it->second != nullptr) {
            retired.push_back(std::move(it->second));
            it = jobs.erase(it);
        } else {
            ++it;
        }
    }
    for (auto it = states.begin(); it != states.end();) {
        if (it->second == nullptr ||
            isFinishedStage((SoundDownloadStage)it->second->stage.load())) {
            if (jobs.count(it->first) == 0) {
                it = states.erase(it);
                continue;
            }
        }
        ++it;
    }
    purgeRetiredLocked();
}

juce::File SoundLibraryDownloadManager::lastTempFile() const {
    juce::File result;
    const juce::ScopedLock sl(jobsLock);
    for (const auto& kv : states)
        if (kv.second != nullptr && kv.second->getTempFile() != juce::File())
            result = kv.second->getTempFile();
    return result;
}
void SoundLibraryDownloadManager::notifyStateChanged(const juce::String& id) {
    juce::MessageManager::callAsync([this, id] {
        if (onJobStateChanged)
            onJobStateChanged(id);
    });
}

} // namespace Fanfare
