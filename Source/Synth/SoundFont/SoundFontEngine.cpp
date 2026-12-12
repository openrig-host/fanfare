#include "SoundFontEngine.h"

// TinySoundFont implementation lives in exactly one translation unit.
#define TSF_IMPLEMENTATION
#include "tsf.h"

namespace Fanfare {

SoundFontEngine::~SoundFontEngine() { unload(); }

bool SoundFontEngine::load(const juce::File& file) {
    unload();
    if (!file.existsAsFile())
        return false;

    handle = tsf_load_filename(file.getFullPathName().toRawUTF8());
    if (handle == nullptr)
        return false;

    sourceFile = file;
    applyOutputConfig();
    tsf_set_max_voices((tsf*)handle, maxVoices);
    if (tsf_get_presetcount((tsf*)handle) > 0)
        tsf_channel_set_presetindex((tsf*)handle, 0, 0); // first preset in the file
    return true;
}

void SoundFontEngine::unload() {
    if (handle != nullptr) {
        tsf_close((tsf*)handle);
        handle = nullptr;
    }
    sourceFile = juce::File();
}

void SoundFontEngine::setSampleRate(double newSampleRate) {
    rate = juce::jmax(8000.0, newSampleRate);
    applyOutputConfig();
}

void SoundFontEngine::prepare(int maxBlockSize) {
    scratch.assign((size_t)juce::jmax(1, maxBlockSize) * kStereoChannels, 0.0f);
}

void SoundFontEngine::setGainDb(float db) {
    gainDb_ = db;
    applyOutputConfig();
}

void SoundFontEngine::applyOutputConfig() {
    if (handle != nullptr)
        tsf_set_output((tsf*)handle, TSF_STEREO_INTERLEAVED, (int)rate, gainDb_);
}

void SoundFontEngine::setEnvelopeMacros(float attackScale, float decayScale,
                                        float sustainOverride, float releaseScale) {
    tsf_set_envelope_macros((tsf*)handle, attackScale, decayScale, sustainOverride, releaseScale);
}

void SoundFontEngine::setFilterMacros(float cutoffScale, float qScale) {
    tsf_set_filter_macros((tsf*)handle, cutoffScale, qScale);
}

void SoundFontEngine::setEnvelopeAdds(float attackAddSec, float decayAddSec, float releaseAddSec) {
    tsf_set_envelope_adds((tsf*)handle, attackAddSec, decayAddSec, releaseAddSec);
}

void SoundFontEngine::setFilterCutoffMaxHz(float maxHz) {
    tsf_set_filter_cutoff_max((tsf*)handle, maxHz);
}

void SoundFontEngine::setTuningSemitones(float semitones) {
    tsf_set_tuning_semitones((tsf*)handle, semitones);
}

int SoundFontEngine::presetCount() const {
    return handle != nullptr ? tsf_get_presetcount((tsf*)handle) : 0;
}

juce::String SoundFontEngine::presetName(int presetIndex) const {
    if (handle == nullptr)
        return {};
    const char* name = tsf_get_presetname((tsf*)handle, presetIndex);
    return name != nullptr ? juce::String::fromUTF8(name) : juce::String();
}

int SoundFontEngine::presetBankNumber(int presetIndex) const {
    if (handle == nullptr || presetIndex < 0 || presetIndex >= tsf_get_presetcount((tsf*)handle))
        return 0;
    const auto* f = (const tsf*)handle;
    return f->presets[presetIndex].bank;
}

int SoundFontEngine::presetProgramNumber(int presetIndex) const {
    if (handle == nullptr || presetIndex < 0 || presetIndex >= tsf_get_presetcount((tsf*)handle))
        return 0;
    const auto* f = (const tsf*)handle;
    return f->presets[presetIndex].preset;
}

int SoundFontEngine::presetIndexFor(int bank, int presetNumber) const {
    return handle != nullptr ? tsf_get_presetindex((tsf*)handle, bank, presetNumber) : -1;
}

juce::String SoundFontEngine::bankPresetName(int bank, int presetNumber) const {
    if (handle == nullptr)
        return {};
    const char* name = tsf_bank_get_presetname((tsf*)handle, bank, presetNumber);
    return name != nullptr ? juce::String::fromUTF8(name) : juce::String();
}

bool SoundFontEngine::selectPreset(int bank, int presetNumber) {
    if (handle == nullptr)
        return false;
    return tsf_channel_set_bank_preset((tsf*)handle, 0, bank, presetNumber) != 0;

}

int SoundFontEngine::channelPresetBank() const {
    return handle != nullptr ? tsf_channel_get_preset_bank((tsf*)handle, 0) : -1;
}

int SoundFontEngine::channelPresetIndex() const {
    return handle != nullptr ? tsf_channel_get_preset_index((tsf*)handle, 0) : -1;
}

void SoundFontEngine::noteOn(int channel, int key, float velocity) {
    if (handle != nullptr)
        tsf_channel_note_on((tsf*)handle, juce::jlimit(0, 15, channel), juce::jlimit(0, 127, key),
                            juce::jlimit(0.0f, 1.0f, velocity));
}

void SoundFontEngine::noteOff(int channel, int key) {
    if (handle != nullptr)
        tsf_channel_note_off((tsf*)handle, juce::jlimit(0, 15, channel), juce::jlimit(0, 127, key));
}

void SoundFontEngine::allSoundOff() {
    if (handle != nullptr)
        for (int ch = 0; ch < 16; ++ch)
            tsf_channel_sounds_off_all((tsf*)handle, ch);
}

int SoundFontEngine::activeVoiceCount() const {
    return handle != nullptr ? tsf_active_voice_count((tsf*)handle) : 0;
}

void SoundFontEngine::render(juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midi) {
    if (handle == nullptr) {
        buffer.clear();
        return;
    }

    for (const auto metadata : midi) {
        const auto msg = metadata.getMessage();
        const int channel = remapToChannel0
                                ? 0
                                : juce::jlimit(1, 16, msg.getChannel()) - 1;
        if (msg.isNoteOn()) {
            noteOn(channel, msg.getNoteNumber(), msg.getFloatVelocity());
        } else if (msg.isNoteOff()) {
            noteOff(channel, msg.getNoteNumber());
        } else if (msg.isController()) {
            tsf_channel_midi_control((tsf*)handle, channel, msg.getControllerNumber(),
                                     msg.getControllerValue());
        } else if (msg.isPitchWheel()) {
            tsf_channel_set_pitchwheel((tsf*)handle, channel, msg.getPitchWheelValue());
        } else if (msg.isAllNotesOff() || msg.isAllSoundOff()) {
            allSoundOff();
        }
    }

    render(buffer);
}

void SoundFontEngine::render(juce::AudioBuffer<float>& buffer) {
    const int numSamples = buffer.getNumSamples();
    buffer.clear();
    if (handle == nullptr || numSamples <= 0)
        return;

    if (scratch.empty())
        prepare(kDefaultMaxBlock);

    const int channels = buffer.getNumChannels();
    const int chunkCapacity = (int)(scratch.size() / kStereoChannels);
    for (int start = 0; start < numSamples; start += chunkCapacity) {
        const int n = juce::jmin(chunkCapacity, numSamples - start);
        tsf_render_float((tsf*)handle, scratch.data(), n, 0);
        if (channels >= 2) {
            float* left = buffer.getWritePointer(0, start);
            float* right = buffer.getWritePointer(1, start);
            for (int i = 0; i < n; ++i) {
                left[i] = scratch[(size_t)i * 2];
                right[i] = scratch[(size_t)i * 2 + 1];
            }
        } else {
            float* mono = buffer.getWritePointer(0, start);
            for (int i = 0; i < n; ++i)
                mono[i] = 0.5f * (scratch[(size_t)i * 2] + scratch[(size_t)i * 2 + 1]);
        }
    }
}

} // namespace Fanfare