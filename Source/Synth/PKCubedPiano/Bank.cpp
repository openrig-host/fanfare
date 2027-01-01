// Unified bank loading and FLAC streaming for BNK4 (Upright) and BNK5 (Yamaha Grand).
// Vendored from PKCubed VST-Yamaha-Grand-Piano and VST-Upright-Piano (MIT / CC BY 4.0).
//
// Changes from upstream:
//   - All .incbin / EMBED / tf_bank inline-assembly embedding removed.
//   - macOS dladdr bundle hack removed.
//   - sharedBank() replaced with loadBankFromMemory() + rebuildPickTable().
//   - Unified parser handles both BNK4 and BNK5 region entry layouts.
//   - DR_FLAC_IMPLEMENTATION is defined only in this translation unit.

#include "Bank.hpp"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <thread>

// dr_flac implementation — isolated to this single translation unit with
// static linkage so it never collides with sfizz/st_audiofile_formats's dr_flac.
#define DRFLAC_API static
#define DR_FLAC_IMPLEMENTATION
#define DR_FLAC_NO_STDIO
#define DR_FLAC_NO_OGG
#define DR_FLAC_NO_CRC
#include "dr_flac.h"

namespace Fanfare {
namespace PKCubedPiano {

// ---------------------------------------------------------------------------
// Format detection
// ---------------------------------------------------------------------------
BankFormat detectBankFormat(const uint8_t* data, size_t size) {
    if (size < 4) return BankFormat::None;
    if (std::memcmp(data, "BNK4", 4) == 0) return BankFormat::UprightBNK4;
    if (std::memcmp(data, "BNK5", 4) == 0) return BankFormat::GrandBNK5;
    return BankFormat::None;
}

// ---------------------------------------------------------------------------
// Pick table construction — format-specific algorithms.
// ---------------------------------------------------------------------------

struct PickCand {
    int root;
    int vel;
    uint16_t group;
    bool hard;
};

static std::vector<PickCand> uniqueCandidatesForSet(const Bank& bank, int set, bool skipDullRoots, bool skipUprightOutliers = false) {
    std::vector<PickCand> out;
    out.reserve(bank.notes.size());
    for (const auto& r : bank.notes) {
        if (r.set != set) continue;
        if (skipDullRoots && (r.root == 40 || r.root == 46 || r.root == 56)) continue;
        // Skip the two gnarly unison-beating upright roots (G4=67, A4=69) in
        // Set 0 so G4/A4/A#4/B4 borrow cleanly from G#4 (68) and C5 (72) (1-2 st).
        if (skipUprightOutliers && set == 0 && (r.root == 67 || r.root == 69)) continue;
        bool seen = false;
        for (const auto& c : out) {
            if (c.group == (uint16_t)r.group) { seen = true; break; }
        }
        if (!seen)
            out.push_back({ r.root, r.vel, (uint16_t)r.group, r.hard });
    }
    return out;
}

// BNK4 (Upright): simple nearest-in-pitch-and-velocity matching.
// No hard samples, no middle/fill logic. Three sets (normal/felt-top/felt-behind).
// Writes into `table` (the inactive pick buffer).
static void rebuildPickTableBNK4(Bank& bank, uint16_t (*table)[128][128]) {
    const bool skipOutliers = bank.notes.size() > 30;
    for (int set = 0; set < kUprightSets; ++set) {
        const auto cands = uniqueCandidatesForSet(bank, set, false, skipOutliers);
        if (cands.empty()) continue;
        for (int key = 0; key < 128; ++key)
            for (int vel = 0; vel < 128; ++vel) {
                float best = 1e9f;
                for (const auto& r : cands) {
                    const float d = (float)(vel - r.vel);
                    const float c = std::abs(key - r.root) + (d > 0 ? .25f * d : -.09f * d);
                    if (c < best) { best = c; table[set][key][vel] = r.group; }
                }
            }
    }
}

// BNK5 (Yamaha Grand): complex matching with hard/middle/fill logic.
// For every key and strength: the recording closest in pitch and in how hard
// it was hit. Pitch comes first. Soft notes: turning a firmer press down is
// better than turning a softer one up. The really hard presses wait until
// hardFrom. Where a key has nothing in between (from 50 up), the gentlest
// of its hard presses fills in.
// Writes into `table` (the inactive pick buffer).
static void rebuildPickTableBNK5(Bank& bank, int hardFrom, uint16_t (*table)[128][128]) {
    bool middle[128] = {};
    int fill[128];
    std::fill_n(fill, 128, 999);
    for (auto& r : bank.notes) {
        if (r.hard) fill[r.root] = std::min(fill[r.root], r.vel);
        else if (r.vel >= 50) middle[r.root] = true;
    }

    // Skip the 3 soft-felt outlier roots in the full Yamaha Grand bank
    // (E2=40, A#2=46, G#3=56) so their keys borrow bright takes from
    // immediate neighbors (1-2 semitones away). Guarded by notes.size() > 30
    // so small synthetic test banks are unaffected.
    const bool skipDullRoots = bank.notes.size() > 30;

    std::vector<PickCand> nearCands;
    nearCands.reserve(32);

    for (int set = 0; set < kGrandSets; ++set) {
        const auto cands = uniqueCandidatesForSet(bank, set, skipDullRoots);
        if (cands.empty()) continue;
        for (int key = 0; key < 128; ++key) {
            int minDist = 128;
            for (const auto& r : cands)
                minDist = std::min(minDist, std::abs(key - r.root));
            nearCands.clear();
            for (const auto& r : cands)
                if (std::abs(key - r.root) <= minDist + 6)
                    nearCands.push_back(r);

            for (int vel = 0; vel < 128; ++vel) {
                float best = 1e9f;
                const float firm = std::min(1.f, std::max(0.f, (vel - 60) / 25.f));
                for (const auto& r : nearCands)
                    if (vel >= hardFrom || (!r.hard && (r.vel < 95 || vel >= r.vel - 10)) || (!middle[r.root] && r.vel == fill[r.root])) {
                        const float d = (float)(vel - r.vel),
                                    far = std::max(0.f, -d - 25);
                        const float c = 6.f * std::abs(key - r.root) + (r.root < key ? 4.f : 0.f)
                            + (d > 0 ? (.25f - .12f * firm) * d : -(.09f + .08f * firm) * d + .008f * far * far);
                        if (c < best) { best = c; table[set][key][vel] = r.group; }
                    }
            }
        }
    }
}

void rebuildPickTable(Bank& bank, int hardFrom) {
    // Write to the inactive buffer, then atomically swap. The audio thread
    // reads via pickAt() which loads activePick atomically — zero data race.
    auto table = bank.inactivePickTable();
    std::memset(table, 0, sizeof(bank.pick[0]));
    if (!bank.notes.empty()) {
        if (bank.format == BankFormat::UprightBNK4)
            rebuildPickTableBNK4(bank, table);
        else
            rebuildPickTableBNK5(bank, hardFrom, table);
    }
    bank.swapPickTable();
}

// ---------------------------------------------------------------------------
// loadBankFromMemory — unified parser for BNK4 and BNK5.
// ---------------------------------------------------------------------------
bool loadBankFromMemory(const uint8_t* data, size_t size, Bank& outBank, std::string& errorMessage) {
    // Reset fields individually (Bank is non-assignable due to std::atomic member).
    outBank.format = BankFormat::None;
    outBank.notes.clear();
    outBank.knocks.clear();
    for (int s = 0; s < kMaxSets; ++s)
        for (int n = 0; n < kMaxNoises; ++n)
            outBank.noises[s][n].clear();
    std::memset(outBank.pick, 0, sizeof(outBank.pick));
    outBank.activePick.store(0, std::memory_order_relaxed);
    errorMessage.clear();

    // Detect format from magic bytes.
    const BankFormat format = detectBankFormat(data, size);
    if (format == BankFormat::None) {
        if (size < 8) {
            errorMessage = "bank.bin too small: missing header";
        } else {
            errorMessage = "bank.bin bad magic: expected 'BNK4' or 'BNK5'";
        }
        return false;
    }
    outBank.format = format;
    const bool isBNK4 = (format == BankFormat::UprightBNK4);

    if (size < 8) {
        errorMessage = "bank.bin too small: missing header";
        return false;
    }

    uint32_t n;
    std::memcpy(&n, data + 4, 4);
    if (n == 0) {
        errorMessage = "bank.bin contains zero regions";
        return false;
    }
    const size_t headerEnd = 8 + 24 * (size_t)n;
    if (headerEnd > size) {
        errorMessage = "bank.bin truncated: region headers extend past end of file";
        return false;
    }

    std::vector<Region> all(n);
    std::atomic<uint32_t> next{0};
    std::atomic<bool> failed{false};

    auto work = [&] {
        for (uint32_t i; (i = next.fetch_add(1)) < n;) {
            const uint8_t* e = data + 8 + 24 * i;
            Region& r = all[i];
            uint32_t off, len;
            r.kind = e[0]; r.root = e[1]; r.set = e[2];
            std::memcpy(&r.cents, e + 4, 4);
            std::memcpy(&off, e + 8, 4);
            std::memcpy(&len, e + 12, 4);
            r.frames = 0;

            // Parse format-specific fields.
            if (isBNK4) {
                // BNK4: <4BfII4B4x — group=e[16], vel=e[17], take=e[18], no hard
                r.group = e[16];
                r.vel = e[17];
                r.take = e[18];
                r.hard = false;
            } else {
                // BNK5: <4BfIIHBBB3x — group=e[16]|e[17]<<8, vel=e[18], take=e[19], hard=e[20]
                r.group = e[16] | (e[17] << 8);
                r.vel = e[18];
                r.take = e[19];
                r.hard = e[20] != 0;
            }

            // Validate region data bounds.
            if ((size_t)off + len > size) {
                failed.store(true, std::memory_order_relaxed);
                continue;
            }
            r.data = data + off;
            r.size = len;

            drflac* f = drflac_open_memory(r.data, len, nullptr);
            if (!f) continue;
            if (f->channels == 2 && f->totalPCMFrameCount > 0) {
                r.rate = f->sampleRate;
                r.frames = (uint32_t)f->totalPCMFrameCount;
                const uint32_t h = std::min(r.frames, Stream::kBlock);
                r.head.assign((size_t)(h + 4) * 2, 0);
                if (drflac_read_pcm_frames_s16(f, h, r.head.data()) != h)
                    r.frames = 0;
                r.second = (uint32_t)(f->memoryStream.currentReadPos - f->bs.unalignedByteCount
                    - DRFLAC_CACHE_L2_LINES_REMAINING(&f->bs) * sizeof(drflac_cache_t)
                    - DRFLAC_CACHE_L1_BITS_REMAINING(&f->bs) / 8);
                if (r.frames > h && (r.second + 2 > len || r.data[r.second] != 0xFF || (r.data[r.second + 1] & 0xFE) != 0xF8))
                    r.frames = 0;   // every block starts with this mark
            }
            drflac_close(f);

            // Touch every page so the data is read from disk now, not mid-note.
            uint8_t sum = 0;
            for (uint32_t k = 0; k < len; k += 1024)
                sum ^= *(const volatile uint8_t*)(r.data + k);
            (void)sum;
        }
    };

    std::vector<std::thread> crew;
    const unsigned hw = std::thread::hardware_concurrency();
    const unsigned extra = std::min(7u, std::max(1u, hw > 0 ? hw - 1 : 1u));
    for (unsigned i = 0; i < extra; ++i) {
        try { crew.emplace_back(work); } catch (...) { break; }
    }
    work();
    for (auto& t : crew) t.join();

    if (failed.load(std::memory_order_relaxed)) {
        errorMessage = "bank.bin corrupted: region data extends past end of file";
        return false;
    }

    // Sort regions into their categories.
    const int maxSets = isBNK4 ? kUprightSets : kGrandSets;
    const int maxNoises = isBNK4 ? kUprightNoises : kGrandNoises;
    for (auto& r : all) {
        if (!r.frames) continue;
        if (r.kind == 0) outBank.notes.push_back(std::move(r));
        else if (r.kind == 1) outBank.knocks.push_back(std::move(r));
        else {
            const int setIdx = std::min(r.set, maxSets - 1);
            const int noiseIdx = std::min(r.kind - 2, maxNoises - 1);
            outBank.noises[setIdx][noiseIdx].push_back(std::move(r));
        }
    }

    if (outBank.notes.empty()) {
        errorMessage = "bank.bin contains no playable note regions";
        return false;
    }

    // Build the pick table with the default hardFrom for this format.
    const int defaultHardFrom = isBNK4 ? 128 : 118;
    rebuildPickTable(outBank, defaultHardFrom);
    return true;
}

// ---------------------------------------------------------------------------
// Stream implementation — identical for both formats.
// ---------------------------------------------------------------------------
struct Room {
    static void* take(size_t n, void* u) {
        Stream* s = (Stream*)u;
        n = (n + 63) & ~(size_t)63;
        if (s->used + n > sizeof(s->room)) return nullptr;
        void* p = s->room + s->used;
        s->used += n;
        return p;
    }
    static void* more(void*, size_t, void*) { return nullptr; }
    static void drop(void*, void*) {}
};

void Stream::start(const Region* q) {
    r = q; f = nullptr; used = 0; base = 0;
    from = std::min(r->frames, kBlock);
    done = from == r->frames;
    have = from + (done ? 4 : 0);
    std::memcpy(pcm, r->head.data(), (size_t)have * 4);
}

void Stream::step(uint32_t k) {
    if (done) return;
    if (!f) {
        const drflac_allocation_callbacks c = { this, Room::take, Room::more, Room::drop };
        f = drflac_open_memory(r->data, r->size, &c);
        if (drflac* d = (drflac*)f) {
            drflac__seek_to_byte(&d->bs, r->second);
            DRFLAC_ZERO_MEMORY(&d->currentFLACFrame, sizeof(d->currentFLACFrame));
            d->currentPCMFrame = from;
        }
    }
    const uint32_t cut = std::min(have, (k ? k - 1 : 0) - base);
    if (cut) { have -= cut; base += cut; std::memmove(pcm, pcm + (size_t)cut * 2, (size_t)have * 4); }
    const uint32_t want = std::min(kBlock, r->frames - from);
    const uint32_t got = f ? (uint32_t)drflac_read_pcm_frames_s16((drflac*)f, want, pcm + (size_t)have * 2) : 0;
    if (got < want) std::memset(pcm + (size_t)(have + got) * 2, 0, (size_t)(want - got) * 4);
    have += want; from += want;
    if (from == r->frames) { std::memset(pcm + (size_t)have * 2, 0, 16); have += 4; done = true; }
}

} // namespace PKCubedPiano
} // namespace Fanfare
