#pragma once

#include <JuceHeader.h>
#include "../../../SoundLibrary/SoundLibraryUserPatches.h"
#include "../SoundFontProcessor.h"

#include <array>

namespace Fanfare::QuadraUserPatchIO {

inline juce::var buildProcessorState(const UserSoundPatch& up, const juce::File& resolvedPartAFile) {
    auto* sfState = new juce::DynamicObject();
    sfState->setProperty("partAEnabled", up.partAEnabled);
    sfState->setProperty("path", resolvedPartAFile.getFullPathName());
    sfState->setProperty("bank", up.bank);
    sfState->setProperty("preset", up.preset);
    sfState->setProperty("attack", up.attack);
    sfState->setProperty("decay", up.decay);
    sfState->setProperty("sustain", up.sustain);
    sfState->setProperty("release", up.release);
    sfState->setProperty("cutoff", up.cutoff);
    sfState->setProperty("resonance", up.resonance);
    sfState->setProperty("coarseTune", up.coarseTune);
    sfState->setProperty("fineTune", up.fineTune);
    sfState->setProperty("partALevel", up.partALevel);
    sfState->setProperty("partAPan", up.partAPan);
    sfState->setProperty("partALowNote", up.partALowNote);
    sfState->setProperty("partAHighNote", up.partAHighNote);
    sfState->setProperty("partAVelocityCurve", up.partAVelocityCurve);
    sfState->setProperty("partAVelocitySense", up.partAVelocitySense);
    sfState->setProperty("partBalance", up.partBalance);
    sfState->setProperty("ampType", up.ampType);
    sfState->setProperty("ampDrive", up.ampDrive);
    sfState->setProperty("ampTone", up.ampTone);
    sfState->setProperty("ampMix", up.ampMix);
    sfState->setProperty("ampLevel", up.ampLevel);
    sfState->setProperty("modFxType", up.modFxType);
    sfState->setProperty("modFxRate", up.modFxRate);
    sfState->setProperty("modFxDepth", up.modFxDepth);
    sfState->setProperty("leslieFast", up.leslieFast);
    sfState->setProperty("leslieMix", up.leslieMix);
    sfState->setProperty("chorusType", up.chorusType);
    sfState->setProperty("chorusMix", up.chorusMix);
    sfState->setProperty("chorusRate", up.chorusRate);
    sfState->setProperty("chorusDepth", up.chorusDepth);
    sfState->setProperty("chorusFeedback", up.chorusFeedback);
    sfState->setProperty("delayType", up.delayType);
    sfState->setProperty("delayMix", up.delayMix);
    sfState->setProperty("delayTimeMs", up.delayTimeMs);
    sfState->setProperty("delayFeedback", up.delayFeedback);
    sfState->setProperty("delayTone", up.delayTone);
    sfState->setProperty("reverbType", up.reverbType);
    sfState->setProperty("reverbMix", up.reverbMix);
    sfState->setProperty("reverbSize", up.reverbSize);
    sfState->setProperty("reverbDamping", up.reverbDamping);
    sfState->setProperty("eqLowFreq", up.eqLowFreq);
    sfState->setProperty("eqLowGainDb", up.eqLowGainDb);
    sfState->setProperty("eqMidFreq", up.eqMidFreq);
    sfState->setProperty("eqMidGainDb", up.eqMidGainDb);
    sfState->setProperty("eqHighFreq", up.eqHighFreq);
    sfState->setProperty("eqHighGainDb", up.eqHighGainDb);
    sfState->setProperty("tuning", up.tuning);
    sfState->setProperty("gain", up.gain);

    sfState->setProperty("partBEnabled", up.partBEnabled);
    sfState->setProperty("partBPath", up.partBSf2Path);
    sfState->setProperty("partBBank", up.partBBank);
    sfState->setProperty("partBPreset", up.partBPreset);
    sfState->setProperty("partBAttack", up.partBAttack);
    sfState->setProperty("partBDecay", up.partBDecay);
    sfState->setProperty("partBSustain", up.partBSustain);
    sfState->setProperty("partBRelease", up.partBRelease);
    sfState->setProperty("partBCutoff", up.partBCutoff);
    sfState->setProperty("partBResonance", up.partBResonance);
    sfState->setProperty("partBCoarseTune", up.partBCoarseTune);
    sfState->setProperty("partBFineTune", up.partBFineTune);
    sfState->setProperty("partBLevel", up.partBLevel);
    sfState->setProperty("partBPan", up.partBPan);
    sfState->setProperty("partBLowNote", up.partBLowNote);
    sfState->setProperty("partBHighNote", up.partBHighNote);
    sfState->setProperty("partBVelocityCurve", up.partBVelocityCurve);
    sfState->setProperty("partBVelocitySense", up.partBVelocitySense);

    auto writeAux = [sfState](const juce::String& prefix, const UserSoundPatch::AuxPart& ap) {
        sfState->setProperty(prefix + "Enabled", ap.enabled);
        sfState->setProperty(prefix + "Path", ap.sf2Path);
        sfState->setProperty(prefix + "Bank", ap.bank);
        sfState->setProperty(prefix + "Preset", ap.preset);
        sfState->setProperty(prefix + "Attack", ap.attack);
        sfState->setProperty(prefix + "Decay", ap.decay);
        sfState->setProperty(prefix + "Sustain", ap.sustain);
        sfState->setProperty(prefix + "Release", ap.release);
        sfState->setProperty(prefix + "Cutoff", ap.cutoff);
        sfState->setProperty(prefix + "Resonance", ap.resonance);
        sfState->setProperty(prefix + "CoarseTune", ap.coarseTune);
        sfState->setProperty(prefix + "FineTune", ap.fineTune);
        sfState->setProperty(prefix + "Level", ap.level);
        sfState->setProperty(prefix + "Pan", ap.pan);
        sfState->setProperty(prefix + "LowNote", ap.lowNote);
        sfState->setProperty(prefix + "HighNote", ap.highNote);
        sfState->setProperty(prefix + "VelocityCurve", ap.velocityCurve);
        sfState->setProperty(prefix + "VelocitySense", ap.velocitySense);
    };
    writeAux("partC", up.partC);
    writeAux("partD", up.partD);

    sfState->setProperty("partAReverbSend", up.partAReverbSend);
    static constexpr const char* kAuxFxPrefixes[3] = {"partB", "partC", "partD"};
    for (int idx = 0; idx < 3; ++idx) {
        const auto& fx = up.auxPartFx[(size_t)idx];
        const juce::String pf(kAuxFxPrefixes[idx]);
        sfState->setProperty(pf + "_ampType", fx.ampType);
        sfState->setProperty(pf + "_ampDrive", fx.ampDrive);
        sfState->setProperty(pf + "_ampTone", fx.ampTone);
        sfState->setProperty(pf + "_ampMix", fx.ampMix);
        sfState->setProperty(pf + "_ampLevel", fx.ampLevel);
        sfState->setProperty(pf + "_chorusType", fx.chorusType);
        sfState->setProperty(pf + "_chorusMix", fx.chorusMix);
        sfState->setProperty(pf + "_chorusRate", fx.chorusRate);
        sfState->setProperty(pf + "_chorusDepth", fx.chorusDepth);
        sfState->setProperty(pf + "_chorusFeedback", fx.chorusFeedback);
        sfState->setProperty(pf + "_delayType", fx.delayType);
        sfState->setProperty(pf + "_delayMix", fx.delayMix);
        sfState->setProperty(pf + "_delayTimeMs", fx.delayTimeMs);
        sfState->setProperty(pf + "_delayFeedback", fx.delayFeedback);
        sfState->setProperty(pf + "_delayTone", fx.delayTone);
        sfState->setProperty(pf + "_eqLowFreq", fx.eqLowFreq);
        sfState->setProperty(pf + "_eqLowGainDb", fx.eqLowGainDb);
        sfState->setProperty(pf + "_eqMidFreq", fx.eqMidFreq);
        sfState->setProperty(pf + "_eqMidGainDb", fx.eqMidGainDb);
        sfState->setProperty(pf + "_eqHighFreq", fx.eqHighFreq);
        sfState->setProperty(pf + "_eqHighGainDb", fx.eqHighGainDb);
        sfState->setProperty(pf + "_reverbSend", fx.reverbSend);
    }

    if (!up.ccMap.empty()) {
        auto* ccObj = new juce::DynamicObject();
        for (const auto& [paramId, cc] : up.ccMap)
            ccObj->setProperty(paramId, cc);
        sfState->setProperty("ccMap", juce::var(ccObj));
    }
    return juce::var(sfState);
}

inline UserSoundPatch captureFromProcessor(
    SoundFontProcessor& proc,
    const std::array<juce::File, 4>& partFiles,
    const std::array<juce::String, 4>& friendlyBankNames) {
    UserSoundPatch up;
    up.sf2Path = partFiles[0].getFullPathName();
    up.catalogId = UserSoundPatchStore::catalogIdForInstalledFile(partFiles[0]);
    up.bankName = friendlyBankNames[0];
    up.bank = proc.bank.load();
    up.preset = proc.preset.load();
    up.attack = proc.attack.load();
    up.decay = proc.decay.load();
    up.sustain = proc.sustainLvl.load();
    up.release = proc.release.load();
    up.cutoff = proc.cutoff.load();
    up.resonance = proc.resonance.load();
    up.coarseTune = proc.coarseTune.load();
    up.fineTune = proc.fineTune.load();
    up.partAEnabled = proc.partA.active.load();
    up.partALevel = proc.partALevel.load();
    up.partAPan = proc.partAPan.load();
    up.partALowNote = proc.partALowNote.load();
    up.partAHighNote = proc.partAHighNote.load();
    up.partAVelocityCurve = proc.partAVelocityCurve.load();
    up.partAVelocitySense = proc.partAVelocitySense.load();
    up.partBalance = proc.partBalance.load();
    up.ampType = proc.ampType.load();
    up.ampDrive = proc.ampDrive.load();
    up.ampTone = proc.ampTone.load();
    up.ampMix = proc.ampMix.load();
    up.ampLevel = proc.ampLevel.load();
    up.modFxType = proc.modFxType.load();
    up.modFxRate = proc.modFxRate.load();
    up.modFxDepth = proc.modFxDepth.load();
    up.leslieFast = proc.leslieFast.load();
    up.leslieMix = proc.leslieMix.load();
    up.chorusType = proc.chorusType.load();
    up.chorusMix = proc.chorusMix.load();
    up.chorusRate = proc.chorusRate.load();
    up.chorusDepth = proc.chorusDepth.load();
    up.chorusFeedback = proc.chorusFeedback.load();
    up.delayType = proc.delayType.load();
    up.delayMix = proc.delayMix.load();
    up.delayTimeMs = proc.delayTimeMs.load();
    up.delayFeedback = proc.delayFeedback.load();
    up.delayTone = proc.delayTone.load();
    up.reverbType = proc.reverbType.load();
    up.reverbMix = proc.reverbMix.load();
    up.reverbSize = proc.reverbSize.load();
    up.reverbDamping = proc.reverbDamping.load();
    up.eqLowFreq = proc.eqLowFreq.load();
    up.eqLowGainDb = proc.eqLowGainDb.load();
    up.eqMidFreq = proc.eqMidFreq.load();
    up.eqMidGainDb = proc.eqMidGainDb.load();
    up.eqHighFreq = proc.eqHighFreq.load();
    up.eqHighGainDb = proc.eqHighGainDb.load();
    up.tuning = proc.tuning.load();
    up.gain = proc.gain.load();

    up.partBEnabled = proc.partB.active.load() && partFiles[1].existsAsFile();
    if (up.partBEnabled) {
        up.partBSf2Path = partFiles[1].getFullPathName();
        up.partBCatalogId = UserSoundPatchStore::catalogIdForInstalledFile(partFiles[1]);
        up.partBBankName = friendlyBankNames[1];
        up.partBBank = proc.partB.bank.load();
        up.partBPreset = proc.partB.preset.load();
        up.partBAttack = proc.partB.attack.load();
        up.partBDecay = proc.partB.decay.load();
        up.partBSustain = proc.partB.sustainLvl.load();
        up.partBRelease = proc.partB.release.load();
        up.partBCutoff = proc.partB.cutoff.load();
        up.partBResonance = proc.partB.resonance.load();
        up.partBCoarseTune = proc.partB.coarseTune.load();
        up.partBFineTune = proc.partB.fineTune.load();
        up.partBLevel = proc.partB.level.load();
        up.partBPan = proc.partB.pan.load();
        up.partBLowNote = proc.partB.lowNote.load();
        up.partBHighNote = proc.partB.highNote.load();
        up.partBVelocityCurve = proc.partB.velocityCurve.load();
        up.partBVelocitySense = proc.partB.velocitySense.load();
    }

    auto captureAux = [](const SoundFontLayer& layer, const juce::File& f,
                         const juce::String& bName, UserSoundPatch::AuxPart& dst) {
        dst.enabled = layer.active.load() && f.existsAsFile();
        if (!dst.enabled)
            return;
        dst.sf2Path = f.getFullPathName();
        dst.catalogId = UserSoundPatchStore::catalogIdForInstalledFile(f);
        dst.bankName = bName;
        dst.bank = layer.bank.load();
        dst.preset = layer.preset.load();
        dst.attack = layer.attack.load();
        dst.decay = layer.decay.load();
        dst.sustain = layer.sustainLvl.load();
        dst.release = layer.release.load();
        dst.cutoff = layer.cutoff.load();
        dst.resonance = layer.resonance.load();
        dst.coarseTune = layer.coarseTune.load();
        dst.fineTune = layer.fineTune.load();
        dst.level = layer.level.load();
        dst.pan = layer.pan.load();
        dst.lowNote = layer.lowNote.load();
        dst.highNote = layer.highNote.load();
        dst.velocityCurve = layer.velocityCurve.load();
        dst.velocitySense = layer.velocitySense.load();
    };
    captureAux(proc.partC, partFiles[2], friendlyBankNames[2], up.partC);
    captureAux(proc.partD, partFiles[3], friendlyBankNames[3], up.partD);

    up.partAReverbSend = proc.partReverbSend[0].load();
    for (int idx = 0; idx < 3; ++idx) {
        auto src = proc.partFx(idx + 1);
        auto& dst = up.auxPartFx[(size_t)idx];
        dst.ampType = src.ampType.load();
        dst.ampDrive = src.ampDrive.load();
        dst.ampTone = src.ampTone.load();
        dst.ampMix = src.ampMix.load();
        dst.ampLevel = src.ampLevel.load();
        dst.chorusType = src.chorusType.load();
        dst.chorusMix = src.chorusMix.load();
        dst.chorusRate = src.chorusRate.load();
        dst.chorusDepth = src.chorusDepth.load();
        dst.chorusFeedback = src.chorusFeedback.load();
        dst.delayType = src.delayType.load();
        dst.delayMix = src.delayMix.load();
        dst.delayTimeMs = src.delayTimeMs.load();
        dst.delayFeedback = src.delayFeedback.load();
        dst.delayTone = src.delayTone.load();
        dst.eqLowFreq = src.eqLowFreq.load();
        dst.eqLowGainDb = src.eqLowGainDb.load();
        dst.eqMidFreq = src.eqMidFreq.load();
        dst.eqMidGainDb = src.eqMidGainDb.load();
        dst.eqHighFreq = src.eqHighFreq.load();
        dst.eqHighGainDb = src.eqHighGainDb.load();
        dst.reverbSend = src.reverbSend.load();
    }

    for (const auto& def : SoundFontProcessor::ccParamTable()) {
        const int cc = proc.getCCForParam(def.id);
        if (cc != def.defaultCC)
            up.ccMap[def.id] = cc;
    }
    return up;
}

} // namespace Fanfare::QuadraUserPatchIO
