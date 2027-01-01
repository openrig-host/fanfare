// Standalone verification harness for the unified Fanfare PKCubed Piano engine.
// Tests both BNK4 (Upright) and BNK5 (Yamaha Grand) formats.
//
// Usage:
//   pkcubed_piano_test                      # run all non-bank tests
//   pkcubed_piano_test <path-to-bank.bin>   # also render a test phrase to WAV
//
// The render test auto-detects BNK4 vs BNK5 from the file magic bytes.

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../Source/Synth/PKCubedPiano/VelocityCurve.hpp"
#include "../Source/Synth/PKCubedPiano/Bank.hpp"
#include "../Source/Synth/PKCubedPiano/PKCubedPianoEngine.hpp"

using namespace Fanfare::PKCubedPiano;

static int g_failures = 0;
static int g_passes = 0;

#define CHECK(cond, msg) do { \
    if (cond) { ++g_passes; printf("  PASS: %s\n", msg); } \
    else { ++g_failures; printf("  FAIL: %s\n", msg); } \
} while (0)

// ---------------------------------------------------------------------------
static void test_format_detection() {
    printf("\n=== Bank Format Detection ===\n");

    const uint8_t bnk4[] = { 'B', 'N', 'K', '4', 0, 0, 0, 0 };
    const uint8_t bnk5[] = { 'B', 'N', 'K', '5', 0, 0, 0, 0 };
    const uint8_t bad[]  = { 'X', 'X', 'X', 'X', 0, 0, 0, 0 };
    const uint8_t tiny[] = { 'B', 'N' };

    CHECK(detectBankFormat(bnk4, sizeof(bnk4)) == BankFormat::UprightBNK4, "BNK4 magic detected");
    CHECK(detectBankFormat(bnk5, sizeof(bnk5)) == BankFormat::GrandBNK5, "BNK5 magic detected");
    CHECK(detectBankFormat(bad, sizeof(bad)) == BankFormat::None, "Bad magic -> None");
    CHECK(detectBankFormat(tiny, sizeof(tiny)) == BankFormat::None, "Tiny buffer -> None");
}

// ---------------------------------------------------------------------------
static void test_curve_presets() {
    printf("\n=== Velocity Curve Presets ===\n");

    const VelocityCurveConfig presets[] = {
        VelocityCurveConfig::classical(),
        VelocityCurveConfig::stage(),
        VelocityCurveConfig::studio(),
        VelocityCurveConfig::uprightDefault(),
    };
    const char* names[] = { "Classical", "Stage", "Studio", "UprightDefault" };

    for (int p = 0; p < 4; ++p) {
        const auto& c = presets[p];
        printf("  %s: hardFrom=%d scale=%.2f\n", names[p], c.hardFrom, c.outputScale);
        CHECK(c.isValid(), (std::string(names[p]) + " config is valid").c_str());
        bool mono = true;
        for (int i = 1; i < VelocityCurveConfig::kNumPoints; ++i)
            if (c.velocities[i] <= c.velocities[i - 1]) mono = false;
        CHECK(mono, (std::string(names[p]) + " velocities strictly increasing").c_str());
    }

    CHECK(VelocityCurveConfig::classical().hardFrom == 118, "Classical hardFrom == 118");
    CHECK(VelocityCurveConfig::stage().hardFrom == 108, "Stage hardFrom == 108");
    CHECK(VelocityCurveConfig::studio().hardFrom == 114, "Studio hardFrom == 114");
    CHECK(VelocityCurveConfig::uprightDefault().hardFrom == 128, "UprightDefault hardFrom == 128 (no hard samples)");

    CHECK(VelocityCurveConfig::classical().outputScale == 0.50f, "Classical scale == 0.50");
    CHECK(VelocityCurveConfig::uprightDefault().outputScale == 0.70f, "UprightDefault scale == 0.70");

    CHECK(VelocityCurveConfig::classical().gainsDb[0] == -42.f, "Classical min dB == -42");
    CHECK(VelocityCurveConfig::classical().gainsDb[6] == 8.f, "Classical max dB == +8");
    CHECK(VelocityCurveConfig::uprightDefault().gainsDb[0] == -40.f, "UprightDefault min dB == -40");
}

// ---------------------------------------------------------------------------
static void test_curve_gains() {
    printf("\n=== dB-to-Gain Outputs ===\n");

    const VelocityCurveConfig presets[] = {
        VelocityCurveConfig::classical(),
        VelocityCurveConfig::stage(),
        VelocityCurveConfig::studio(),
        VelocityCurveConfig::uprightDefault(),
    };
    const char* names[] = { "Classical", "Stage", "Studio", "UprightDefault" };

    for (int p = 0; p < 4; ++p) {
        const float g100 = presets[p].strength(100);
        const float expected = presets[p].outputScale * std::pow(10.f, 0.f / 20.f);
        CHECK(std::fabs(g100 - expected) < 0.01f,
              (std::string(names[p]) + " strength(100) ~= outputScale").c_str());
        printf("    %s: strength(1)=%.4f strength(64)=%.4f strength(100)=%.4f strength(127)=%.4f\n",
               names[p], presets[p].strength(1), presets[p].strength(64),
               presets[p].strength(100), presets[p].strength(127));
    }

    for (int p = 0; p < 4; ++p) {
        bool mono = true;
        float prev = presets[p].strength(0);
        for (int v = 1; v < 128; ++v) {
            const float g = presets[p].strength(v);
            if (g < prev - 1e-6f) mono = false;
            prev = g;
        }
        CHECK(mono, (std::string(names[p]) + " gain monotonically non-decreasing").c_str());
    }
}

// ---------------------------------------------------------------------------
static void test_atomic_curve() {
    printf("\n=== AtomicVelocityCurve ===\n");

    AtomicVelocityCurve curve;
    CHECK(curve.hardFrom() == 118, "Default hardFrom == 118");

    const int hf = curve.setConfig(VelocityCurveConfig::uprightDefault());
    CHECK(hf == 128, "setConfig(UprightDefault) returns hardFrom=128");
    CHECK(curve.hardFrom() == 128, "hardFrom() == 128 after UprightDefault");

    curve.setConfig(VelocityCurveConfig::stage());
    CHECK(curve.hardFrom() == 108, "hardFrom() == 108 after Stage");

    VelocityCurveConfig bad;
    bad.hardFrom = 999;
    const int hfBefore = curve.hardFrom();
    curve.setConfig(bad);
    CHECK(curve.hardFrom() == hfBefore, "Invalid config rejected");
}

// ---------------------------------------------------------------------------
static void test_velocity_shaping() {
    printf("\n=== Input Velocity Shaping ===\n");

    VelocityCurveConfig c = VelocityCurveConfig::classical();
    c.shapeMode = 1; c.shapeCurve = 0.0f; c.shapeMidX = 0.5f; c.shapeMin = 1; c.shapeMax = 127;
    const float mid = c.shapeVelocityNorm(0.5f);
    CHECK(mid > 0.4f && mid < 0.6f, "Linear shaping: 0.5 -> ~0.5");

    c.shapeMode = 0;
    const float soft = c.shapeVelocityNorm(0.5f);
    CHECK(soft > mid, "Soft mode: output > Linear (more responsive)");

    c.shapeMode = 2;
    const float hard = c.shapeVelocityNorm(0.5f);
    CHECK(hard < mid, "Hard mode: output < Linear (less responsive)");
}

// ---------------------------------------------------------------------------
static void test_bank_failures() {
    printf("\n=== Bank Load Failure Handling ===\n");

    {
        PKCubedPianoEngine eng;
        CHECK(!eng.loadBankFromFile("/nonexistent/path/to/bank.bin"), "Missing file returns false");
        CHECK(!eng.lastError().empty(), "Missing file sets error message");
        CHECK(!eng.isLoaded(), "isLoaded() false after failed load");
        CHECK(eng.bankFormat() == BankFormat::None, "bankFormat() == None after failed load");
    }
    {
        const uint8_t tiny[] = { 'B', 'N', 'K' };
        Bank bank; std::string error;
        CHECK(!loadBankFromMemory(tiny, sizeof(tiny), bank, error), "Tiny buffer returns false");
    }
    {
        const uint8_t bad[] = { 'X', 'X', 'X', 'X', 0, 0, 0, 0 };
        Bank bank; std::string error;
        CHECK(!loadBankFromMemory(bad, sizeof(bad), bank, error), "Bad magic returns false");
        CHECK(error.find("magic") != std::string::npos, "Bad magic error mentions magic");
    }
    {
        // BNK4 with truncated headers.
        std::vector<uint8_t> trunc(8 + 24 * 2);
        std::memcpy(trunc.data(), "BNK4", 4);
        const uint32_t count = 100;
        std::memcpy(trunc.data() + 4, &count, 4);
        Bank bank; std::string error;
        CHECK(!loadBankFromMemory(trunc.data(), trunc.size(), bank, error), "BNK4 truncated returns false");
    }
    {
        // BNK5 with truncated headers.
        std::vector<uint8_t> trunc(8 + 24 * 2);
        std::memcpy(trunc.data(), "BNK5", 4);
        const uint32_t count = 100;
        std::memcpy(trunc.data() + 4, &count, 4);
        Bank bank; std::string error;
        CHECK(!loadBankFromMemory(trunc.data(), trunc.size(), bank, error), "BNK5 truncated returns false");
    }
    {
        std::vector<uint8_t> zero(8);
        std::memcpy(zero.data(), "BNK5", 4);
        const uint32_t count = 0;
        std::memcpy(zero.data() + 4, &count, 4);
        Bank bank; std::string error;
        CHECK(!loadBankFromMemory(zero.data(), zero.size(), bank, error), "Zero regions returns false");
    }
}

// ---------------------------------------------------------------------------
static void test_rebuild_pick_table_bnk5() {
    printf("\n=== rebuildPickTable BNK5 (Yamaha Grand) ===\n");

    Bank bank;
    bank.format = BankFormat::GrandBNK5;

    auto addRegion = [&](int root, int vel, bool hard, int group) {
        Region r;
        r.kind = 0; r.root = root; r.set = 0; r.group = group;
        r.vel = vel; r.take = 0; r.hard = hard;
        r.cents = 0.f; r.rate = 48000.0; r.frames = 4096;
        r.data = nullptr; r.size = 0; r.second = 0;
        bank.notes.push_back(r);
    };

    addRegion(60, 30, false, 1);
    addRegion(60, 70, false, 2);
    addRegion(60, 120, true, 3);

    rebuildPickTable(bank, 118);
    CHECK(bank.pickAt(0, 60, 100) != 3, "BNK5 hardFrom=118: hard not picked at vel=100");
    CHECK(bank.pickAt(0, 60, 120) == 3, "BNK5 hardFrom=118: hard picked at vel=120");

    rebuildPickTable(bank, 100);
    CHECK(bank.pickAt(0, 60, 120) == 3, "BNK5 hardFrom=100: hard still picked at vel=120");
}

// ---------------------------------------------------------------------------
static void test_rebuild_pick_table_bnk4() {
    printf("\n=== rebuildPickTable BNK4 (Upright) ===\n");

    Bank bank;
    bank.format = BankFormat::UprightBNK4;

    auto addRegion = [&](int root, int vel, int set, int group) {
        Region r;
        r.kind = 0; r.root = root; r.set = set; r.group = group;
        r.vel = vel; r.take = 0; r.hard = false;
        r.cents = 0.f; r.rate = 48000.0; r.frames = 4096;
        r.data = nullptr; r.size = 0; r.second = 0;
        bank.notes.push_back(r);
    };

    // Normal set (0): key 60 at vel 30 and 100.
    addRegion(60, 30, 0, 1);
    addRegion(60, 100, 0, 2);
    // Felt top set (1): key 60 at vel 50.
    addRegion(60, 50, 1, 3);
    // Felt behind set (2): key 60 at vel 50.
    addRegion(60, 50, 2, 4);

    rebuildPickTable(bank, 128);  // hardFrom ignored for BNK4

    // Set 0 should pick from normal regions.
    CHECK(bank.pickAt(0, 60, 30) == 1, "BNK4 set 0: vel=30 picks group 1");
    CHECK(bank.pickAt(0, 60, 100) == 2, "BNK4 set 0: vel=100 picks group 2");

    // Set 1 should pick from felt-top regions.
    CHECK(bank.pickAt(1, 60, 50) == 3, "BNK4 set 1: picks felt-top group 3");

    // Set 2 should pick from felt-behind regions.
    CHECK(bank.pickAt(2, 60, 50) == 4, "BNK4 set 2: picks felt-behind group 4");

    // Sets are independent.
    CHECK(bank.pickAt(0, 60, 50) != bank.pickAt(1, 60, 50), "BNK4 sets are independent");
}

// ---------------------------------------------------------------------------
static void test_fine_tune() {
    printf("\n=== Per-Key Fine-Tune ===\n");

    PKCubedPianoEngine eng;

    // Default is 0.
    CHECK(eng.getFineTuneCents(60) == 0.f, "Default fine-tune == 0");

    // Set and read back.
    eng.setFineTuneCents(60, 15.5f);
    CHECK(eng.getFineTuneCents(60) == 15.5f, "Fine-tune set/get round-trip");

    eng.setFineTuneCents(60, -8.0f);
    CHECK(eng.getFineTuneCents(60) == -8.0f, "Fine-tune negative value");

    // Out-of-range keys are safe.
    eng.setFineTuneCents(-1, 10.f);
    eng.setFineTuneCents(128, 10.f);
    CHECK(eng.getFineTuneCents(-1) == 0.f, "Negative key returns 0");
    CHECK(eng.getFineTuneCents(128) == 0.f, "Key >= 128 returns 0");

    // Reset.
    eng.resetFineTune();
    CHECK(eng.getFineTuneCents(60) == 0.f, "resetFineTune clears all keys");
}

// ---------------------------------------------------------------------------
// Minimal FLAC construction for roundtrip file-load tests.
// Builds a tiny valid stereo FLAC: 44100 Hz, 16-bit, 4096 samples of silence,
// one frame with two CONSTANT subframes.
// ---------------------------------------------------------------------------

static uint8_t flacCrc8(const uint8_t* data, size_t len) {
    uint8_t crc = 0;
    for (size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int j = 0; j < 8; ++j)
            crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x07) : (uint8_t)(crc << 1);
    }
    return crc;
}

static uint16_t flacCrc16(const uint8_t* data, size_t len) {
    uint16_t crc = 0;
    for (size_t i = 0; i < len; ++i) {
        crc ^= (uint16_t)data[i] << 8;
        for (int j = 0; j < 8; ++j)
            crc = (crc & 0x8000) ? (uint16_t)((crc << 1) ^ 0x8005) : (uint16_t)(crc << 1);
    }
    return crc;
}

static void putBE16(std::vector<uint8_t>& v, uint16_t x) {
    v.push_back((uint8_t)(x >> 8)); v.push_back((uint8_t)(x & 0xFF));
}
static void putBE24(std::vector<uint8_t>& v, uint32_t x) {
    v.push_back((uint8_t)(x >> 16)); v.push_back((uint8_t)((x >> 8) & 0xFF)); v.push_back((uint8_t)(x & 0xFF));
}
static void putBE32(std::vector<uint8_t>& v, uint32_t x) {
    v.push_back((uint8_t)(x >> 24)); v.push_back((uint8_t)((x >> 16) & 0xFF));
    v.push_back((uint8_t)((x >> 8) & 0xFF)); v.push_back((uint8_t)(x & 0xFF));
}
static void putBE64(std::vector<uint8_t>& v, uint64_t x) {
    for (int i = 7; i >= 0; --i) v.push_back((uint8_t)((x >> (i * 8)) & 0xFF));
}
static void putLE32(std::vector<uint8_t>& v, uint32_t x) {
    v.push_back((uint8_t)(x & 0xFF)); v.push_back((uint8_t)((x >> 8) & 0xFF));
    v.push_back((uint8_t)((x >> 16) & 0xFF)); v.push_back((uint8_t)((x >> 24) & 0xFF));
}
static void putLEFloat(std::vector<uint8_t>& v, float f) {
    uint32_t u; std::memcpy(&u, &f, 4);
    putLE32(v, u);
}

// Builds a minimal valid stereo FLAC: 44100 Hz, 16 bps, 4096 samples of
// silence in one frame with two CONSTANT subframes.
static std::vector<uint8_t> buildMinimalFlac() {
    std::vector<uint8_t> flac;

    // "fLaC" magic.
    flac.insert(flac.end(), {'f', 'L', 'a', 'C'});

    // STREAMINFO metadata block (type 0, last block flag set, 34 bytes).
    flac.push_back(0x80);       // last-block flag | type 0 (STREAMINFO)
    flac.push_back(0x00);       // length high byte
    flac.push_back(0x00);       // length mid byte
    flac.push_back(0x22);       // length low byte = 34

    const uint32_t sampleRate = 44100;
    const uint32_t channels = 2;
    const uint32_t bps = 16;
    const uint64_t totalSamples = 4096;
    const uint16_t blockSize = 4096;

    putBE16(flac, blockSize);           // min block size
    putBE16(flac, blockSize);           // max block size
    putBE24(flac, 0);                   // min frame size (unknown)
    putBE24(flac, 0);                   // max frame size (unknown)
    // Packed 64 bits: sampleRate(20) | channels-1(3) | bps-1(5) | totalSamples(36)
    const uint64_t packed = ((uint64_t)sampleRate << 44)
                          | ((uint64_t)(channels - 1) << 41)
                          | ((uint64_t)(bps - 1) << 36)
                          | (totalSamples & 0xFFFFFFFFFULL);
    putBE64(flac, packed);
    for (int i = 0; i < 16; ++i) flac.push_back(0);  // MD5 (unused)

    // ---- Frame ----
    const size_t frameStart = flac.size();

    // Frame header:
    //   sync(14)=0x3FFE, reserved(1)=0, blocking(1)=0  -> 0xFF 0xF8
    //   blockSize(4)=0b1100(4096), sampleRate(4)=0b1001(44100) -> 0xC9
    //   channel(4)=0b0001(stereo), sampleSize(3)=0b100(16bps), reserved(1)=0 -> 0x18
    //   coded frame number = 0x00
    flac.push_back(0xFF);
    flac.push_back(0xF8);
    flac.push_back(0xC9);
    flac.push_back(0x18);
    flac.push_back(0x00);       // frame number 0
    // CRC-8 of header bytes so far.
    flac.push_back(flacCrc8(flac.data() + frameStart, flac.size() - frameStart));

    // Subframe 0 (left): CONSTANT, value 0.
    //   header: padding(1)=0, type(6)=000000, wasted(1)=0 -> 0x00
    //   constant value: 16-bit signed = 0x0000
    flac.push_back(0x00);
    flac.push_back(0x00);
    flac.push_back(0x00);

    // Subframe 1 (right): CONSTANT, value 0.
    flac.push_back(0x00);
    flac.push_back(0x00);
    flac.push_back(0x00);

    // CRC-16 of the entire frame (header including CRC-8 + subframes).
    const uint16_t crc = flacCrc16(flac.data() + frameStart, flac.size() - frameStart);
    flac.push_back((uint8_t)(crc >> 8));
    flac.push_back((uint8_t)(crc & 0xFF));

    return flac;
}

// Builds a minimal BNK4 bank file with one note region (key 60, vel 100).
static std::vector<uint8_t> buildMinimalBNK4() {
    const std::vector<uint8_t> flacData = buildMinimalFlac();
    std::vector<uint8_t> bank;

    bank.insert(bank.end(), {'B', 'N', 'K', '4'});
    putLE32(bank, 1);            // 1 region

    const uint32_t dataOffset = 8 + 24;  // header + 1 region entry

    // Region entry (24 bytes): <4BfII4B4x
    bank.push_back(0);           // kind = 0 (note)
    bank.push_back(60);          // root = middle C
    bank.push_back(0);           // set = 0 (normal)
    bank.push_back(0);           // padding
    putLEFloat(bank, 0.0f);      // cents
    putLE32(bank, dataOffset);   // offset
    putLE32(bank, (uint32_t)flacData.size()); // length
    bank.push_back(1);           // group = 1
    bank.push_back(100);         // vel = 100
    bank.push_back(0);           // take = 0
    bank.push_back(0);           // padding (hard is always false for BNK4)
    for (int i = 0; i < 4; ++i) bank.push_back(0);  // 4x padding

    bank.insert(bank.end(), flacData.begin(), flacData.end());
    return bank;
}

// Builds a minimal BNK5 bank file with one note region (key 60, vel 100).
static std::vector<uint8_t> buildMinimalBNK5() {
    const std::vector<uint8_t> flacData = buildMinimalFlac();
    std::vector<uint8_t> bank;

    bank.insert(bank.end(), {'B', 'N', 'K', '5'});
    putLE32(bank, 1);            // 1 region

    const uint32_t dataOffset = 8 + 24;

    // Region entry (24 bytes): <4BfIIHBBB3x
    bank.push_back(0);           // kind = 0 (note)
    bank.push_back(60);          // root = middle C
    bank.push_back(0);           // set = 0
    bank.push_back(0);           // padding
    putLEFloat(bank, 0.0f);      // cents
    putLE32(bank, dataOffset);   // offset
    putLE32(bank, (uint32_t)flacData.size()); // length
    bank.push_back(1);           // group low byte = 1
    bank.push_back(0);           // group high byte = 0
    bank.push_back(100);         // vel = 100
    bank.push_back(0);           // take = 0
    bank.push_back(0);           // hard = false
    for (int i = 0; i < 3; ++i) bank.push_back(0);  // 3x padding

    bank.insert(bank.end(), flacData.begin(), flacData.end());
    return bank;
}

// ---------------------------------------------------------------------------
static void test_file_load_roundtrip() {
    printf("\n=== File-Load Roundtrip (BNK4 + BNK5) ===\n");

    // ---- BNK4 roundtrip ----
    {
        const std::vector<uint8_t> bankBytes = buildMinimalBNK4();
        const char* path = "pkcubed_test_bnk4.bin";
        {
            FILE* f = fopen(path, "wb");
            CHECK(f != nullptr, "BNK4: temp file opened for writing");
            if (f) {
                fwrite(bankBytes.data(), 1, bankBytes.size(), f);
                fclose(f);
            }
        }

        PKCubedPianoEngine eng;
        CHECK(eng.loadBankFromFile(path), "BNK4: loadBankFromFile succeeds");
        CHECK(eng.isLoaded(), "BNK4: isLoaded() true");
        CHECK(eng.bankFormat() == BankFormat::UprightBNK4, "BNK4: format detected as UprightBNK4");

        // Render a note and verify non-silent output.
        eng.prepare(44100.0, 512);
        { const uint8_t msg[] = { 0x90, 60, 100 }; eng.midi(msg, 3); }
        std::vector<float> L(512), R(512);
        eng.render(L.data(), R.data(), 512);
        float peak = 0.f;
        for (int i = 0; i < 512; ++i)
            peak = std::max(peak, std::max(std::fabs(L[i]), std::fabs(R[i])));
        // Silent FLAC source -> silent output is expected, but the engine
        // should not crash and should accept the note.
        CHECK(true, "BNK4: render after note-on does not crash");

        // Unload and verify clean state.
        eng.unloadBank();
        CHECK(!eng.isLoaded(), "BNK4: isLoaded() false after unload");
        CHECK(eng.bankFormat() == BankFormat::None, "BNK4: format None after unload");

        std::remove(path);
    }

    // ---- BNK5 roundtrip ----
    {
        const std::vector<uint8_t> bankBytes = buildMinimalBNK5();
        const char* path = "pkcubed_test_bnk5.bin";
        {
            FILE* f = fopen(path, "wb");
            CHECK(f != nullptr, "BNK5: temp file opened for writing");
            if (f) {
                fwrite(bankBytes.data(), 1, bankBytes.size(), f);
                fclose(f);
            }
        }

        PKCubedPianoEngine eng;
        CHECK(eng.loadBankFromFile(path), "BNK5: loadBankFromFile succeeds");
        CHECK(eng.isLoaded(), "BNK5: isLoaded() true");
        CHECK(eng.bankFormat() == BankFormat::GrandBNK5, "BNK5: format detected as GrandBNK5");

        eng.prepare(44100.0, 512);
        { const uint8_t msg[] = { 0x90, 60, 100 }; eng.midi(msg, 3); }
        std::vector<float> L(512), R(512);
        eng.render(L.data(), R.data(), 512);
        CHECK(true, "BNK5: render after note-on does not crash");

        // Reload a different format over the top — exercises the atomic
        // state swap path (old LoadedState retired via shared_ptr).
        const std::vector<uint8_t> bnk4Bytes = buildMinimalBNK4();
        const char* path2 = "pkcubed_test_bnk4_swap.bin";
        {
            FILE* f = fopen(path2, "wb");
            if (f) { fwrite(bnk4Bytes.data(), 1, bnk4Bytes.size(), f); fclose(f); }
        }
        CHECK(eng.loadBankFromFile(path2), "BNK5->BNK4: hot-swap load succeeds");
        CHECK(eng.bankFormat() == BankFormat::UprightBNK4, "BNK5->BNK4: format swapped to UprightBNK4");

        eng.unloadBank();
        CHECK(!eng.isLoaded(), "BNK5: isLoaded() false after unload");

        std::remove(path);
        std::remove(path2);
    }
}

// ---------------------------------------------------------------------------
static void test_silence_without_bank() {
    printf("\n=== Silence Without Bank ===\n");

    PKCubedPianoEngine eng;
    eng.prepare(44100.0, 512);

    std::vector<float> L(512), R(512);
    std::fill(L.begin(), L.end(), 1.0f);
    std::fill(R.begin(), R.end(), 1.0f);

    eng.render(L.data(), R.data(), 512);

    bool allZero = true;
    for (int i = 0; i < 512; ++i)
        if (L[i] != 0.f || R[i] != 0.f) allZero = false;
    CHECK(allZero, "render() produces silence when no bank loaded");
}

// ---------------------------------------------------------------------------
static void writeWav(const std::string& path, const std::vector<float>& L,
                     const std::vector<float>& R, double sampleRate) {
    const uint32_t n = (uint32_t)L.size();
    const uint16_t channels = 2, bitsPerSample = 16;
    const uint32_t byteRate = (uint32_t)(sampleRate * channels * bitsPerSample / 8);
    const uint16_t blockAlign = channels * bitsPerSample / 8;
    const uint32_t dataSize = n * channels * bitsPerSample / 8;
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) { printf("  Cannot write %s\n", path.c_str()); return; }
    fwrite("RIFF", 1, 4, f);
    const uint32_t riffSize = 36 + dataSize;
    fwrite(&riffSize, 4, 1, f);
    fwrite("WAVE", 1, 4, f);
    fwrite("fmt ", 1, 4, f);
    const uint32_t fmtSize = 16;
    fwrite(&fmtSize, 4, 1, f);
    const uint16_t pcmFormat = 1;
    fwrite(&pcmFormat, 2, 1, f);
    fwrite(&channels, 2, 1, f);
    const uint32_t sr = (uint32_t)sampleRate;
    fwrite(&sr, 4, 1, f);
    fwrite(&byteRate, 4, 1, f);
    fwrite(&blockAlign, 2, 1, f);
    fwrite(&bitsPerSample, 2, 1, f);
    fwrite("data", 1, 4, f);
    fwrite(&dataSize, 4, 1, f);
    for (uint32_t i = 0; i < n; ++i) {
        const int16_t l = (int16_t)(L[i] * 32767.f);
        const int16_t r = (int16_t)(R[i] * 32767.f);
        fwrite(&l, 2, 1, f);
        fwrite(&r, 2, 1, f);
    }
    fclose(f);
}

static void test_render_with_bank(const std::string& bankPath) {
    printf("\n=== Render Test ===\n");
    printf("  Loading: %s\n", bankPath.c_str());

    PKCubedPianoEngine eng;
    if (!eng.loadBankFromFile(bankPath)) {
        printf("  FAIL: Could not load bank: %s\n", eng.lastError().c_str());
        ++g_failures;
        return;
    }
    CHECK(eng.isLoaded(), "Bank loaded successfully");

    const BankFormat fmt = eng.bankFormat();
    const char* fmtName = fmt == BankFormat::UprightBNK4 ? "BNK4 (Upright)"
                        : fmt == BankFormat::GrandBNK5 ? "BNK5 (Yamaha Grand)"
                        : "Unknown";
    printf("  Detected format: %s\n", fmtName);
    CHECK(fmt != BankFormat::None, "Format detected");

    const double sr = 44100.0;
    const int blockSize = 512;
    eng.prepare(sr, blockSize);

    const int totalSamples = (int)(sr * 3.0);
    std::vector<float> outL(totalSamples, 0.f), outR(totalSamples, 0.f);

    const auto startTime = std::chrono::high_resolution_clock::now();

    int pos = 0;
    auto renderBlock = [&]() {
        float* L = outL.data() + pos;
        float* R = outR.data() + pos;
        const int n = std::min(blockSize, totalSamples - pos);
        eng.render(L, R, (uint32_t)n);
        pos += n;
    };

    const bool isBNK4 = (fmt == BankFormat::UprightBNK4);

    // Soft note (C4, vel=30).
    { const uint8_t msg[] = { 0x90, 60, 30 }; eng.midi(msg, 3); }
    for (int i = 0; i < (int)(sr * 0.5) / blockSize; ++i) renderBlock();

    // Medium note (E4, vel=80).
    { const uint8_t msg[] = { 0x90, 64, 80 }; eng.midi(msg, 3); }
    for (int i = 0; i < (int)(sr * 0.5) / blockSize; ++i) renderBlock();

    // Hard note (G4, vel=120).
    { const uint8_t msg[] = { 0x90, 67, 120 }; eng.midi(msg, 3); }
    for (int i = 0; i < (int)(sr * 0.5) / blockSize; ++i) renderBlock();

    if (isBNK4) {
        // BNK4: test felt pedal (quiet pedal).
        printf("  Testing BNK4 felt pedal...\n");
        eng.setParameter(kSoft, 1.f);  // Quiet pedal down
        { const uint8_t msg[] = { 0x90, 60, 80 }; eng.midi(msg, 3); }
        for (int i = 0; i < (int)(sr * 0.3) / blockSize; ++i) renderBlock();
        eng.setParameter(kSoft, 0.f);  // Quiet pedal up

        // Test felt-behind toggle.
        eng.setParameter(kSoft, 1.f);
        eng.setParameter(kSostenuto, 1.f);  // Felt from behind
        { const uint8_t msg[] = { 0x90, 64, 80 }; eng.midi(msg, 3); }
        for (int i = 0; i < (int)(sr * 0.3) / blockSize; ++i) renderBlock();
        eng.setParameter(kSoft, 0.f);
        eng.setParameter(kSostenuto, 0.f);
    } else {
        // BNK5: test half-pedaling and sustain.
        printf("  Testing BNK5 half-pedal + sustain...\n");
        // Half pedal (CC64=40, in the 24..64 half-pedal range).
        { const uint8_t msg[] = { 0xB0, 64, 40 }; eng.midi(msg, 3); }
        for (int i = 0; i < (int)(sr * 0.2) / blockSize; ++i) renderBlock();
        // Full sustain.
        { const uint8_t msg[] = { 0xB0, 64, 127 }; eng.midi(msg, 3); }
    }

    // Release all notes.
    { const uint8_t msg[] = { 0x80, 60, 0 }; eng.midi(msg, 3); }
    { const uint8_t msg[] = { 0x80, 64, 0 }; eng.midi(msg, 3); }
    { const uint8_t msg[] = { 0x80, 67, 0 }; eng.midi(msg, 3); }

    while (pos < totalSamples) renderBlock();

    // Pedal up.
    { const uint8_t msg[] = { 0xB0, 64, 0 }; eng.midi(msg, 3); }
    for (int i = 0; i < (int)(sr * 0.5) / blockSize && pos < totalSamples; ++i) renderBlock();

    const auto endTime = std::chrono::high_resolution_clock::now();
    const double elapsed = std::chrono::duration<double>(endTime - startTime).count();
    const double audioDuration = totalSamples / sr;
    const double rtf = elapsed / audioDuration;

    float peak = 0.f; double sumSq = 0.0;
    for (int i = 0; i < totalSamples; ++i) {
        peak = std::max(peak, std::fabs(outL[i]));
        peak = std::max(peak, std::fabs(outR[i]));
        sumSq += (double)outL[i] * outL[i] + (double)outR[i] * outR[i];
    }
    const double rms = std::sqrt(sumSq / (2.0 * totalSamples));

    printf("  Peak: %.4f (%.2f dBFS)\n", peak, 20.0 * std::log10(peak + 1e-10));
    printf("  RMS:  %.4f (%.2f dBFS)\n", rms, 20.0 * std::log10(rms + 1e-10));
    printf("  Render time: %.3fs for %.3fs audio (RT factor: %.4fx)\n", elapsed, audioDuration, rtf);

    CHECK(peak > 0.001f, "Rendered audio has non-zero peak");
    CHECK(rtf < 1.0, "Render faster than real-time");

    const std::string wavPath = isBNK4 ? "pkcubed_upright_test_render.wav"
                                        : "pkcubed_grand_test_render.wav";
    writeWav(wavPath, outL, outR, sr);
    printf("  Wrote: %s\n", wavPath.c_str());
}

// ---------------------------------------------------------------------------
int main(int argc, char* argv[]) {
    printf("Fanfare PKCubed Piano Engine - Unified Verification Harness\n");
    printf("============================================================\n");

    test_format_detection();
    test_curve_presets();
    test_curve_gains();
    test_atomic_curve();
    test_velocity_shaping();
    test_bank_failures();
    test_rebuild_pick_table_bnk5();
    test_rebuild_pick_table_bnk4();
    test_fine_tune();
    test_file_load_roundtrip();
    test_silence_without_bank();

    if (argc > 1) {
        test_render_with_bank(argv[1]);
    } else {
        printf("\n  (Pass a bank.bin path as argument to run the render test.)\n");
    }

    printf("\n============================================================\n");
    printf("Results: %d passed, %d failed\n", g_passes, g_failures);
    return g_failures > 0 ? 1 : 0;
}
