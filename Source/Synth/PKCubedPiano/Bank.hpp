// Unified sample bank for both BNK4 (Upright Piano) and BNK5 (Yamaha Grand Piano).
// Every recording lives inside a bank.bin file on disk, packed (FLAC).
// Only the first moment of each is kept unpacked, so a note can start at once;
// the rest is unpacked while it plays (Stream).
//
// Vendored from PKCubed VST-Yamaha-Grand-Piano and VST-Upright-Piano (MIT / CC BY 4.0).
//
// Format detection: bytes 0..3 of bank.bin are the magic ("BNK4" or "BNK5").
//
// BNK4 region entry (24 bytes): <4BfII4B4x
//   e[0]=kind, e[1]=root, e[2]=set, e[3]=0
//   e[4..7]=cents(float), e[8..11]=offset(u32), e[12..15]=length(u32)
//   e[16]=group(u8), e[17]=vel(u8), e[18]=take(u8), e[19..23]=padding
//   No hard flag. Sets: 0=normal, 1=felt top, 2=felt behind.
//
// BNK5 region entry (24 bytes): <4BfIIHBBB3x
//   e[0]=kind, e[1]=root, e[2]=set, e[3]=0
//   e[4..7]=cents(float), e[8..11]=offset(u32), e[12..15]=length(u32)
//   e[16..17]=group(u16 LE), e[18]=vel(u8), e[19]=take(u8), e[20]=hard(bool), e[21..23]=padding
#pragma once

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "InstrumentConfig.hpp"

namespace Fanfare {
namespace PKCubedPiano {

// Unified Region — superset of BNK4 and BNK5 fields.
struct Region {
    int kind, root, set, group, vel, take;
    bool hard;           // BNK5 only; always false for BNK4
    float cents;
    double rate;
    uint32_t frames;
    const uint8_t* data;
    uint32_t size, second;
    std::vector<int16_t> head; /* its first block; second: where the next one begins in data */
};

// Unified Bank — superset dimensions for both formats.
struct Bank {
    BankFormat format = BankFormat::None;
    std::vector<Region> notes, knocks;
    // noises[set][kind] — BNK4 uses sets 0..2 and kinds 0..5;
    // BNK5 uses set 0 and kinds 0..7.
    std::vector<Region> noises[kMaxSets][kMaxNoises];

    // Double-buffered pick table for lock-free rebuilds.
    // rebuildPickTable() writes to the inactive buffer off the audio thread,
    // then atomically swaps activePick. The audio thread reads via pickAt()
    // which does a single atomic acquire load — zero data race.
    // pick[buffer][set][key][velocity] -> group
    uint16_t pick[2][kMaxSets][128][128];
    std::atomic<int> activePick{0};

    Bank() {
        std::memset(pick, 0, sizeof(pick));
    }

    // Audio-thread-safe read of the active pick table. Single atomic load.
    uint16_t pickAt(int set, int key, int vel) const {
        return pick[activePick.load(std::memory_order_acquire)][set][key][vel];
    }

    // Returns a reference to the inactive pick buffer for rebuildPickTable
    // to write into. Call only from the non-audio thread.
    uint16_t (*inactivePickTable())[128][128] {
        return pick[1 - activePick.load(std::memory_order_relaxed)];
    }

    // Atomically swap the active pick buffer after a rebuild completes.
    // Call only from the non-audio thread.
    void swapPickTable() {
        const int cur = activePick.load(std::memory_order_relaxed);
        activePick.store(1 - cur, std::memory_order_release);
    }

    bool empty() const { return notes.empty() && knocks.empty(); }

    int numSets() const {
        return format == BankFormat::UprightBNK4 ? kUprightSets : kGrandSets;
    }
    int numNoises() const {
        return format == BankFormat::UprightBNK4 ? kUprightNoises : kGrandNoises;
    }
    bool hasDampers() const { return format == BankFormat::GrandBNK5; }
    bool hasResonator() const { return format == BankFormat::GrandBNK5; }
    bool hasHalfPedal() const { return format == BankFormat::GrandBNK5; }
    bool hasSostenuto() const { return format == BankFormat::GrandBNK5; }
    int undampedFrom() const {
        return format == BankFormat::UprightBNK4 ? kUprightUndampedFrom : kGrandUndampedFrom;
    }
};

// Detects the bank format from the first 4 bytes.
BankFormat detectBankFormat(const uint8_t* data, size_t size);

// Loads a bank from an in-memory buffer containing the contents of a bank.bin file.
// Auto-detects BNK4 vs BNK5 from magic bytes. On success, returns true and outBank
// is populated. On failure, returns false and errorMessage describes the problem.
// The caller must keep the backing `data` buffer alive for as long as the Bank is in use.
bool loadBankFromMemory(const uint8_t* data, size_t size, Bank& outBank, std::string& errorMessage);

// Rebuilds the pick[set][key][vel] table for a given hardFrom threshold.
// Uses format-appropriate algorithm (BNK4: simple; BNK5: hard/middle/fill logic).
// Call this off the audio thread when hardFrom changes.
void rebuildPickTable(Bank& bank, int hardFrom);

// One sounding note's window onto its recording. Identical for both formats.
struct Stream {
    static constexpr uint32_t kBlock = 4096, kCap = 2 * kBlock + 16;
    void start(const Region* r);
    bool ends() const { return done; }
    uint32_t left(uint32_t k) const { return base + have - std::min(base + have, k); }
    bool ready(uint32_t k) const { return k + 2 < base + have; }
    const int16_t* at(uint32_t k) const { return pcm + (size_t)(k - base) * 2; }
    void step(uint32_t k);
    bool space(uint32_t k) const { return !done && left(k) + 1 <= kBlock; }
private:
    friend struct Room; const Region* r; void* f; uint32_t base, have, from; bool done; size_t used; alignas(64) uint8_t room[48 * 1024]; int16_t pcm[kCap * 2];
};

} // namespace PKCubedPiano
} // namespace Fanfare
