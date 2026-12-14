#pragma once

#include <JuceHeader.h>
#include <vector>

// SoundFontEngine.h - Fanfare's SoundFont 2 playback engine.
//
// A thin, audio-thread-safe wrapper around TinySoundFont (`tsf.h`, MIT, see
// NOTICE.md). This is the single synthesis path for every SoundFont-sourced
// instrument in Fanfare:
//
//   * public SF2 banks from the Sound Library (Florestan, MuseScore General, ...)
//   * Roland S-50/S-550/S-330/W-30 disks, once the extractor has compiled the
//     disk's multi-tone patches into an .sf2 in the local cache
//
// The engine is not a juce::AudioProcessor: like the other built-in instruments
// (B3, HotelBar, SYN-106) it is owned by a chain slot and driven sample-block by
// sample-block from that slot's audio callback. All allocation happens in
// load()/setSampleRate(), never in render().

namespace Fanfare {

class SoundFontEngine {
public:
    SoundFontEngine() = default;
    ~SoundFontEngine();

    SoundFontEngine(const SoundFontEngine&) = delete;
    SoundFontEngine& operator=(const SoundFontEngine&) = delete;

    // Loads a SoundFont from disk. Returns false when the file is missing or is
    // not a readable SF2. Any previously loaded bank is released first.
    bool load(const juce::File& file);
    void unload();
    bool isLoaded() const noexcept { return handle != nullptr; }

    juce::File loadedFile() const { return sourceFile; }

    // Must be called when the audio callback's sample rate changes.
    void setSampleRate(double newSampleRate);

    // Preallocates the render scratch so render() never allocates.
    void prepare(int maxBlockSize);
    double sampleRate() const noexcept { return rate; }

    // Extra master gain in dB on top of the file's own levels (kept across
    // load()/setSampleRate()).
    void setGainDb(float db);
    float gainDb() const noexcept { return gainDb_; }

    // Global macro hooks over the loaded bank (see tsf_set_envelope_macros /
    // tsf_set_filter_macros / tsf_set_tuning_semitones in tsf.h). Safe to call
    // with no bank loaded; the values stick until cleared.
    void setEnvelopeMacros(float attackScale, float decayScale,
                           float sustainOverride, float releaseScale);
    void setEnvelopeAdds(float attackAddSec, float decayAddSec, float releaseAddSec);
    void setFilterMacros(float cutoffScale, float qScale);
    void setFilterCutoffMaxHz(float maxHz);
    void setTuningSemitones(float semitones);

    int presetCount() const;
    juce::String presetName(int presetIndex) const;
    // SF2 bank/program numbers stored on the preset at `presetIndex`.
    int presetBankNumber(int presetIndex) const;
    int presetProgramNumber(int presetIndex) const;
    // Resolves a bank/preset pair to an index, or -1 when absent.
    int presetIndexFor(int bank, int presetNumber) const;
    juce::String bankPresetName(int bank, int presetNumber) const;

    // Points MIDI channel 0 (the slot's channel) at a bank/preset.
    bool selectPreset(int bank, int presetNumber);
    int channelPresetBank() const;
    int channelPresetIndex() const;

    void noteOn(int channel, int key, float velocity);
    void noteOff(int channel, int key);
    void allSoundOff();

    // When set (the default), every incoming MIDI event is remapped to the
    // slot's channel 0 so the selected preset answers on any input channel.
    void setRemapToChannel0(bool shouldRemap) noexcept { remapToChannel0 = shouldRemap; }

    int activeVoiceCount() const;

    // Renders one block. MIDI events in `midi` are consumed first, then the
    // synth output is written into `buffer` (deinterleaved; a mono buffer gets
    // the stereo mix folded down).
    void render(juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midi);

    // Convenience for tests and headless rendering: no MIDI, just synth output.
    void render(juce::AudioBuffer<float>& buffer);

    static constexpr int kDefaultMaxBlock = 8192;

private:
    void* handle = nullptr; // tsf* - kept opaque so tsf.h stays out of headers
    juce::File sourceFile;
    double rate = 44100.0;
    float gainDb_ = 0.0f;
    static constexpr int kMaxVoices = 192;
    static constexpr int kStereoChannels = 2;
    int maxVoices = kMaxVoices;
    bool remapToChannel0 = true;
    std::vector<float> scratch; // interleaved stereo

    void applyOutputConfig(); // re-issues tsf_set_output with rate + gain
};

} // namespace Fanfare
