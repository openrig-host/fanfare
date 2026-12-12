#pragma once

#include <JuceHeader.h>

#include "RackSlot.h"
#include "SoundLibrary/SoundLibraryCatalog.h"
#include "ChannelStripProcessor.h"

// SoundCategoryFxRecipe.h - the tasteful per-category reverb/chorus wash the
// Sound Library applies to a strip when a patch lands in a SoundFont slot
// (plan: s50-s550-sf2-playback, D5). The recipe is pure data so the self-test
// can pin it; applyCategoryFxRecipe pushes it into the strip's existing FX
// atomics, so everything stays user-tweakable after load.
//
// Values are starting points from the plan's draft table, to be tuned by ear
// against real decoded disks.

namespace Fanfare {

struct SoundCategoryFx {
    bool irReverb = false;
    const char* irPresetId = nullptr; // ConvolutionReverb builtin id
    float irMix = 0.0f;
    float lushReverbMix = 0.0f;       // LushReverb fallback when no IR is wanted
    float lushReverbSize = 0.5f;
    bool chorus = false;
    float chorusMix = 0.0f;
    float chorusRate = 0.45f;         // Hz-ish scale used by SimpleChorus controls
};

inline SoundCategoryFx soundCategoryFxRecipe(SoundCategory category) {
    SoundCategoryFx fx;
    switch (category) {
        case SoundCategory::PianoKeys:
            fx.irReverb = true;
            fx.irPresetId = "builtin://wood_room";
            fx.irMix = 0.18f;
            break;
        case SoundCategory::Bass:
            fx.lushReverbMix = 0.0f; // keep mono/dry
            break;
        case SoundCategory::StringsOrchestral:
            fx.irReverb = true;
            fx.irPresetId = "builtin://concert_hall";
            fx.irMix = 0.30f;
            fx.chorus = true;
            fx.chorusMix = 0.18f;
            break;
        case SoundCategory::BrassWinds:
            fx.irReverb = true;
            fx.irPresetId = "builtin://warm_chamber";
            fx.irMix = 0.25f;
            fx.chorus = true;
            fx.chorusMix = 0.08f;
            break;
        case SoundCategory::SynthPads:
            fx.irReverb = true;
            fx.irPresetId = "builtin://concert_hall";
            fx.irMix = 0.32f;
            fx.chorus = true;
            fx.chorusMix = 0.20f;
            break;
        case SoundCategory::DrumsPercussion:
            fx.irReverb = true;
            fx.irPresetId = "builtin://vintage_plate";
            fx.irMix = 0.20f;
            break;
        case SoundCategory::ChoirVox:
            fx.irReverb = true;
            fx.irPresetId = "builtin://cathedral";
            fx.irMix = 0.35f;
            fx.chorus = true;
            fx.chorusMix = 0.22f;
            break;
        case SoundCategory::FX:
            fx.irReverb = true;
            fx.irPresetId = "builtin://concert_hall";
            fx.irMix = 0.30f;
            break;
        case SoundCategory::Count:
            break;
    }
    return fx;
}

inline void resetStripEffects(RackSlot& slot) {
    auto& strip = slot.getStrip();
    strip.chorusEnabled.store(false, std::memory_order_relaxed);
    strip.chorusMix.store(0.0f, std::memory_order_relaxed);
    strip.irEnabled.store(false, std::memory_order_relaxed);
    strip.irMix.store(0.0f, std::memory_order_relaxed);
    strip.reverbEnabled.store(false, std::memory_order_relaxed);
    strip.reverbMix.store(0.0f, std::memory_order_relaxed);
}

// Pushes the recipe into the strip's FX atomics. Message-thread only.
inline void applyCategoryFxRecipe(RackSlot& slot, SoundCategory category) {
    for (int i = 0; i < RackSlot::kMaxChainSlots; ++i) {
        if (slot.isChainSlotSoundFont(i)) {
            resetStripEffects(slot);
            return;
        }
    }

    const auto fx = soundCategoryFxRecipe(category);
    auto& strip = slot.getStrip();

    strip.chorusEnabled.store(fx.chorus, std::memory_order_relaxed);
    strip.chorusMix.store(fx.chorus ? fx.chorusMix : 0.0f, std::memory_order_relaxed);
    strip.chorusRate.store(fx.chorusRate, std::memory_order_relaxed);

    if (fx.irReverb && fx.irPresetId != nullptr) {
        const int presetIndex =
            FanfareDSP::ConvolutionReverb::findBuiltinPresetIndex(fx.irPresetId);
        if (presetIndex >= 0) {
            strip.getIRReverb().loadPresetByIndex(presetIndex);
            strip.irEnabled.store(true, std::memory_order_relaxed);
            strip.irMix.store(fx.irMix, std::memory_order_relaxed);
            strip.reverbEnabled.store(false, std::memory_order_relaxed);
            strip.reverbMix.store(0.0f, std::memory_order_relaxed);
            return;
        }
    }

    strip.irEnabled.store(false, std::memory_order_relaxed);
    strip.irMix.store(0.0f, std::memory_order_relaxed);
    strip.reverbEnabled.store(fx.lushReverbMix > 0.0f, std::memory_order_relaxed);
    strip.reverbSize.store(fx.lushReverbSize, std::memory_order_relaxed);
    strip.reverbMix.store(fx.lushReverbMix, std::memory_order_relaxed);
}

} // namespace Fanfare
