#pragma once

#include <JuceHeader.h>
#include "../RackSlot.h"
#include "../SoundLibrary/SoundLibraryUserPatches.h"
#include "../Synth/SoundFont/ui/QuadraUserPatchIO.h"
#include "../Synth/SynthPresets.h"
#include "SoundEntry.h"

namespace Fanfare::Sounds {

enum class LoadResult {
  Loaded,
  Staging,
  BlockedOccupied,
  MissingDownload,
  Failed
};

inline bool isChainSlotEmpty(const RackSlot &slot, int chainIndex) noexcept {
  return !slot.isChainSlotSynth(chainIndex) &&
         !slot.isChainSlotFm(chainIndex) &&
         !slot.isChainSlotB3(chainIndex) &&
         !slot.isChainSlotEp(chainIndex) &&
         !slot.isChainSlotSoundFont(chainIndex) &&
         !slot.isChainSlotGrand73(chainIndex) &&
         !slot.isChainSlotPedalboard(chainIndex) &&
         !slot.isChainSlotMidiOut(chainIndex) &&
         slot.getPluginName(chainIndex).isEmpty();
}

inline bool canLoadIntoSlot(const RackSlot &slot, int chainIndex) noexcept {
  return isChainSlotEmpty(slot, chainIndex) ||
         slot.isChainSlotFromSounds(chainIndex);
}

inline LoadResult loadSoundIntoSlot(RackSlot &slot, int chainIndex,
                                    const SoundEntry &entry,
                                    const juce::File &soundLibraryRoot,
                                    juce::String &outMessage) {
  if (!canLoadIntoSlot(slot, chainIndex)) {
    outMessage = "This slot already has an instrument. Pick an empty slot, "
                 "or clear this one first.";
    return LoadResult::BlockedOccupied;
  }

  switch (entry.engine) {
  case EngineKind::Quadra: {
    auto &store = Fanfare::UserSoundPatchStore::getInstance();
    store.refresh(soundLibraryRoot);
    const Fanfare::UserSoundPatch *found = nullptr;
    for (const auto &up : store.patches()) {
      if (up.id == entry.quadraPatchId ||
          (entry.quadraPatchId.isEmpty() && up.name.equalsIgnoreCase(entry.presetName))) {
        found = &up;
        break;
      }
    }
    if (found == nullptr) {
      outMessage = "Quadra patch '" + entry.displayName + "' was not found.";
      return LoadResult::Failed;
    }
    const juce::File sf2(found->sf2Path);
    if (!sf2.existsAsFile()) {
      outMessage = "Requires the free Fanfare Sound Library download (" +
                   found->bankName + ").";
      return LoadResult::MissingDownload;
    }
    const auto sfState = Fanfare::QuadraUserPatchIO::buildProcessorState(*found, sf2);
    slot.setChainSlotSoundFont(chainIndex, true, sfState);
    slot.setChainSlotFromSounds(chainIndex, true);
    slot.refreshAutoNameIfSoleInstrument();
    outMessage = "Loaded " + entry.displayName + " (Quadra)";
    return LoadResult::Loaded;
  }

  case EngineKind::DooB: {
    slot.setChainSlotB3(chainIndex, true);
    auto &b3 = slot.getB3Organ(chainIndex);
    b3.refreshPresetCatalog();
    b3.loadPresetByName(entry.presetName);
    slot.setChainSlotFromSounds(chainIndex, true);
    slot.refreshAutoNameIfSoleInstrument();
    outMessage = "Loaded " + entry.displayName + " (Doo-B Organ)";
    return LoadResult::Loaded;
  }

  case EngineKind::HotelBar: {
    slot.setChainSlotEp(chainIndex, true);
    auto &ep = slot.getEpPiano(chainIndex);
    ep.refreshPresetCatalog();
    ep.loadPresetByName(entry.presetName);
    slot.setChainSlotFromSounds(chainIndex, true);
    slot.refreshAutoNameIfSoleInstrument();
    outMessage = "Loaded " + entry.displayName + " (HotelBar EP)";
    return LoadResult::Loaded;
  }

  case EngineKind::Grand73: {
    if (!Fanfare::Grand73Processor::locateConcertGrandSf2(soundLibraryRoot)
             .existsAsFile()) {
      outMessage = "Requires the free Fanfare Sound Library download (Piano).";
      return LoadResult::MissingDownload;
    }
    slot.setChainSlotGrand73(chainIndex, true, juce::var(), soundLibraryRoot);
    slot.getGrand73(chainIndex).loadPresetByName(entry.presetName);
    slot.setChainSlotFromSounds(chainIndex, true);
    slot.refreshAutoNameIfSoleInstrument();
    outMessage = "Loaded " + entry.displayName + " (Grand 73)";
    return LoadResult::Loaded;
  }

  case EngineKind::Hairspray: {
    slot.setChainSlotSynth(chainIndex, true);
    auto &synth = slot.getSynth(chainIndex);
    bool applied = false;
    if (entry.isUser && entry.userFile.existsAsFile()) {
      auto parsed = juce::JSON::parse(entry.userFile);
      if (parsed.isObject()) {
        synth.applyState(parsed, true);
        synth.setPresetMetadata(entry.displayName, false);
        applied = true;
      }
    } else {
      for (const auto &v : FanfareSynth::SynthPresetBank::factoryPresets()) {
        if (v.isObject() &&
            v.getProperty("name", "").toString().equalsIgnoreCase(entry.presetName)) {
          synth.applyPreset(v);
          applied = true;
          break;
        }
      }
    }
    if (!applied) {
      outMessage = "Hairspray preset '" + entry.displayName + "' was not found.";
      return LoadResult::Failed;
    }
    slot.setChainSlotFromSounds(chainIndex, true);
    slot.refreshAutoNameIfSoleInstrument();
    outMessage = "Loaded " + entry.displayName + " (Hairspray)";
    return LoadResult::Loaded;
  }

  case EngineKind::Poloshirt: {
    slot.setChainSlotFm(chainIndex, true);
    auto &fm = slot.getFmSynth(chainIndex);
    fm.refreshPresetCatalog();
    const auto &cat = fm.getPresetCatalog();
    int matchIdx = -1;
    for (size_t i = 0; i < cat.size(); ++i) {
      if (!cat[i].name.equalsIgnoreCase(entry.presetName))
        continue;
      if (entry.fmProvenance.isNotEmpty() &&
          !cat[i].provenance.equalsIgnoreCase(entry.fmProvenance))
        continue;
      matchIdx = static_cast<int>(i);
      break;
    }
    if (matchIdx < 0) {
      for (size_t i = 0; i < cat.size(); ++i) {
        if (cat[i].name.equalsIgnoreCase(entry.presetName)) {
          matchIdx = static_cast<int>(i);
          break;
        }
      }
    }
    if (matchIdx < 0) {
      outMessage = "Poloshirt FM preset '" + entry.displayName + "' was not found.";
      return LoadResult::Failed;
    }
    fm.loadPresetAtIndex(matchIdx);
    slot.setChainSlotFromSounds(chainIndex, true);
    slot.refreshAutoNameIfSoleInstrument();
    outMessage = "Loaded " + entry.displayName + " (Poloshirt FM)";
    return LoadResult::Loaded;
  }

  default:
    outMessage = "Unknown instrument engine.";
    return LoadResult::Failed;
  }
}

inline LoadResult loadSoundIntoSlotSeamless(
    RackSlot &slot, int chainIndex, const SoundEntry &entry,
    const juce::File &soundLibraryRoot, juce::String &outMessage,
    std::function<void(LoadResult, const juce::String &)> onComplete = {}) {
  if (!canLoadIntoSlot(slot, chainIndex)) {
    outMessage = "This slot already has an instrument. Pick an empty slot, "
                 "or clear this one first.";
    return LoadResult::BlockedOccupied;
  }

  if (entry.engine != EngineKind::Quadra) {
    const auto r = loadSoundIntoSlot(slot, chainIndex, entry, soundLibraryRoot, outMessage);
    if (onComplete)
      onComplete(r, outMessage);
    return r;
  }

  auto &store = Fanfare::UserSoundPatchStore::getInstance();
  store.refresh(soundLibraryRoot);
  const Fanfare::UserSoundPatch *found = nullptr;
  for (const auto &up : store.patches()) {
    if (up.id == entry.quadraPatchId ||
        (entry.quadraPatchId.isEmpty() && up.name.equalsIgnoreCase(entry.presetName))) {
      found = &up;
      break;
    }
  }
  if (found == nullptr) {
    outMessage = "Quadra patch '" + entry.displayName + "' was not found.";
    return LoadResult::Failed;
  }
  const juce::File sf2(found->sf2Path);
  if (!sf2.existsAsFile()) {
    outMessage = "Requires the free Fanfare Sound Library download (" +
                 found->bankName + ").";
    return LoadResult::MissingDownload;
  }

  const auto sfState = Fanfare::QuadraUserPatchIO::buildProcessorState(*found, sf2);
  const auto displayName = entry.displayName;
  const bool asyncStaging = slot.getSoundFont(chainIndex).applyStateSeamless(
      sfState, [&slot, chainIndex, displayName, onComplete = std::move(onComplete)](bool ok) {
        if (!ok) {
          if (onComplete)
            onComplete(LoadResult::Failed, "Failed to load " + displayName + " (Quadra).");
          return;
        }
        if (!slot.isChainSlotSoundFont(chainIndex))
          slot.setChainSlotSoundFont(chainIndex, true, {}, true);
        slot.setChainSlotFromSounds(chainIndex, true);
        slot.refreshAutoNameIfSoleInstrument();
        if (onComplete)
          onComplete(LoadResult::Loaded, "Loaded " + displayName + " (Quadra)");
      });

  if (asyncStaging) {
    outMessage = "Staging " + entry.displayName + "... (keeping current sound playing)";
    return LoadResult::Staging;
  }

  if (!slot.isChainSlotSoundFont(chainIndex))
    slot.setChainSlotSoundFont(chainIndex, true);
  slot.setChainSlotFromSounds(chainIndex, true);
  slot.refreshAutoNameIfSoleInstrument();
  outMessage = "Loaded " + entry.displayName + " (Quadra)";
  return LoadResult::Loaded;
}

} // namespace Fanfare::Sounds
