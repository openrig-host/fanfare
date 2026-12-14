#pragma once

#include <JuceHeader.h>
#include <sfizz.hpp>
#include <cmath>
#include <memory>

namespace Fanfare {

/** Native SFZ streaming engine backed by sfizz (direct .sfz + WAV/FLAC/OGG playback). */
class SfzEngine {
public:
    static constexpr int kDefaultMaxBlock = 2048;

    SfzEngine() = default;
    ~SfzEngine() = default;

    bool load(const juce::File& file) {
        unload();
        if (!file.existsAsFile())
            return false;

        auto next = std::make_unique<sfz::Sfizz>();
        next->setSampleRate(static_cast<float>(rate));
        next->setSamplesPerBlock(blockSize);
        if (!next->loadSfzFile(file.getFullPathName().toStdString()))
            return false;

        synth = std::move(next);
        sourceFile = file;
        synth->setVolume(gainDb_);
        return true;
    }

    void unload() {
        synth.reset();
        sourceFile = juce::File();
    }

    bool isLoaded() const { return synth != nullptr; }
    juce::File loadedFile() const { return sourceFile; }

    void setSampleRate(double newSampleRate) {
        rate = juce::jmax(8000.0, newSampleRate);
        if (synth != nullptr)
            synth->setSampleRate(static_cast<float>(rate));
        prepareFilter();
    }

    void prepare(int maxBlockSize) {
        blockSize = juce::jmax(1, maxBlockSize);
        if (synth != nullptr)
            synth->setSamplesPerBlock(blockSize);
        scratch.setSize(2, blockSize, false, false, true);
        prepareFilter();
    }

    void setGainDb(float db) {
        gainDb_ = db;
        if (synth != nullptr)
            synth->setVolume(gainDb_);
    }

    void setTuningSemitones(float semitones) { fineTuningSemitones = semitones; }
    void setFilterCutoffMaxHz(float maxHz) { filterMaxHz = maxHz; }
    void setFilterMacros(float cutoffScale, float qScale) {
        filterCutoffScale = cutoffScale;
        filterQScale = qScale;
    }

    void allSoundOff() {
        if (synth != nullptr)
            synth->allSoundOff();
        postFilter.reset();
    }

    int activeVoiceCount() const {
        return synth != nullptr ? synth->getNumActiveVoices() : 0;
    }

    void render(juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midi) {
        const int numSamples = buffer.getNumSamples();
        if (synth == nullptr || numSamples <= 0) {
            buffer.clear();
            return;
        }

        if (numSamples > blockSize)
            prepare(numSamples);

        bool hadPitchWheel = false;
        for (const auto meta : midi) {
            const auto msg = meta.getMessage();
            const int delay = juce::jlimit(0, numSamples - 1, meta.samplePosition);
            if (msg.isNoteOn()) {
                synth->hdNoteOn(delay, juce::jlimit(0, 127, msg.getNoteNumber()),
                                juce::jlimit(0.0f, 1.0f, msg.getFloatVelocity()));
            } else if (msg.isNoteOff()) {
                synth->hdNoteOff(delay, juce::jlimit(0, 127, msg.getNoteNumber()),
                                 juce::jlimit(0.0f, 1.0f, msg.getFloatVelocity()));
            } else if (msg.isController()) {
                synth->cc(delay, msg.getControllerNumber(), msg.getControllerValue());
            } else if (msg.isPitchWheel()) {
                hadPitchWheel = true;
                const float norm = (static_cast<float>(msg.getPitchWheelValue()) - 8192.0f) / 8192.0f;
                const float totalNorm = juce::jlimit(-1.0f, 1.0f, norm + fineTuningSemitones * 0.5f);
                synth->hdPitchWheel(delay, totalNorm);
            } else if (msg.isAllNotesOff() || msg.isAllSoundOff()) {
                synth->allSoundOff();
            }
        }
        if (!hadPitchWheel && std::abs(fineTuningSemitones) > 0.0005f) {
            synth->hdPitchWheel(0, juce::jlimit(-1.0f, 1.0f, fineTuningSemitones * 0.5f));
        }

        if (buffer.getNumChannels() >= 2) {
            float* ptrs[2] = {buffer.getWritePointer(0), buffer.getWritePointer(1)};
            synth->renderBlock(ptrs, static_cast<size_t>(numSamples), 1);
            for (int ch = 2; ch < buffer.getNumChannels(); ++ch)
                buffer.clear(ch, 0, numSamples);
        } else {
            scratch.setSize(2, numSamples, false, false, true);
            float* ptrs[2] = {scratch.getWritePointer(0), scratch.getWritePointer(1)};
            synth->renderBlock(ptrs, static_cast<size_t>(numSamples), 1);
            auto* mono = buffer.getWritePointer(0);
            for (int i = 0; i < numSamples; ++i)
                mono[i] = 0.5f * (ptrs[0][i] + ptrs[1][i]);
        }

        applyPostFilterIfActive(buffer);
    }

private:
    void prepareFilter() {
        juce::dsp::ProcessSpec spec{rate, static_cast<juce::uint32>(blockSize), 2};
        postFilter.prepare(spec);
        postFilter.setType(juce::dsp::StateVariableTPTFilterType::lowpass);
        postFilter.reset();
    }

    void applyPostFilterIfActive(juce::AudioBuffer<float>& buffer) {
        const bool cutoffActive = (filterMaxHz > 0.0f && filterMaxHz < 19500.0f) ||
                                  std::abs(filterQScale - 1.0f) > 0.02f;
        if (!cutoffActive)
            return;

        const float fc = filterMaxHz > 0.0f
                             ? juce::jlimit(60.0f, static_cast<float>(rate * 0.45), filterMaxHz)
                             : static_cast<float>(rate * 0.45);
        const float q = juce::jlimit(0.35f, 8.0f, 0.7071f * filterQScale);
        postFilter.setCutoffFrequency(fc);
        postFilter.setResonance(q);

        juce::dsp::AudioBlock<float> block(buffer);
        juce::dsp::ProcessContextReplacing<float> ctx(block);
        postFilter.process(ctx);
    }

    std::unique_ptr<sfz::Sfizz> synth;
    juce::File sourceFile;
    juce::AudioBuffer<float> scratch;
    juce::dsp::StateVariableTPTFilter<float> postFilter;
    double rate = 44100.0;
    int blockSize = kDefaultMaxBlock;
    float gainDb_ = 0.0f;
    float fineTuningSemitones = 0.0f;
    float filterMaxHz = 0.0f;
    float filterCutoffScale = 1.0f;
    float filterQScale = 1.0f;
};

} // namespace Fanfare
