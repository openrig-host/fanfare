#pragma once

#include <JuceHeader.h>

// SoundLibrarySha256.h - FIPS 180-4 SHA-256 for patch integrity checks.
//
// JUCE's SHA256 lives in the juce_cryptography module, which this build does not
// link (the host stays free of the crypto module for its own reasons). The
// algorithm is fixed and small, so the sound-library pipeline carries its own
// implementation and the self-test pins it against the NIST test vectors:
//
//   ""         -> e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855
//   "abc"      -> ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad

namespace Fanfare {
namespace SoundLibrarySha256 {

juce::String hashHex(const void* data, size_t numBytes);

// Streams a file in 64 KB chunks; `cancelFlag` aborts mid-file (returns empty).
juce::String hashFile(const juce::File& file, std::atomic<bool>& cancelFlag);

} // namespace SoundLibrarySha256
} // namespace Fanfare
