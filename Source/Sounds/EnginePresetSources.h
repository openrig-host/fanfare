#pragma once

#include <JuceHeader.h>
#include <algorithm>
#include <vector>
#include "../SoundLibrary/SoundLibraryUserPatches.h"
#include "../Synth/B3/B3OrganProcessor.h"
#include "../Synth/EP/EpPianoProcessor.h"
#include "../Synth/Grand73/Grand73Processor.h"
#include "../Synth/Fm/FmPresets.h"
#include "../Synth/Fm/FmSynthProcessor.h"
#include "../Synth/SynthConstants.h"
#include "../Synth/SynthPresets.h"
#include "CuratedSounds.h"
#include "SoundEntry.h"

namespace Fanfare::Sounds {

inline void applyCurationTag(SoundEntry &e) {
  const int rank = findCuratedIndex(e);
  if (rank >= 0) {
    const auto &pick = curatedPicks()[static_cast<size_t>(rank)];
    e.isCurated = true;
    e.curatedRank = rank;
    e.category = pick.category;
    if (pick.note[0] != '\0')
      e.subtitle = pick.note;
  }
}

inline std::vector<SoundEntry> collectAllSounds(const juce::File &soundLibraryRoot) {
  std::vector<SoundEntry> out;
  out.reserve(760);

  // 1. Quadra bundled & user patches
  auto &userStore = Fanfare::UserSoundPatchStore::getInstance();
  userStore.refresh(soundLibraryRoot);
  for (const auto &up : userStore.patches()) {
    SoundEntry e;
    e.engine = EngineKind::Quadra;
    e.displayName = up.name;
    e.presetName = up.name;
    e.quadraPatchId = up.id;
    e.subtitle = up.description.isNotEmpty()
                     ? up.description
                     : ("Quadra patch (" + up.bankName + ")");
    e.badge = "QUADRA";
    e.isUser = false;
    e.category = mapQuadraPatchCategory(up.name, up.categoryToken);
    const juce::File sf2(up.sf2Path);
    e.needsDownload = !sf2.existsAsFile();
    applyCurationTag(e);
    out.push_back(std::move(e));
  }

  // 1b. Grand 73 Concert Piano (5 Studio C voicings of Chateau Grand)
  {
    const bool hasGrand =
        Fanfare::Grand73Processor::locateConcertGrandSf2(soundLibraryRoot)
            .existsAsFile();
    for (const auto &name : Fanfare::Grand73Processor::factoryPresetNames()) {
      SoundEntry e;
      e.engine = EngineKind::Grand73;
      e.category = SoundCategory::Piano;
      e.displayName = name;
      e.presetName = name;
      e.subtitle = "Concert Grand Piano in Fanfare Studio C";
      e.badge = "GRAND 73";
      e.needsDownload = !hasGrand;
      applyCurationTag(e);
      out.push_back(std::move(e));
    }
  }

  // 2. HotelBar Electric Piano (factory + user)
  for (const auto &[name, isWurli] : EpPianoProcessor::factoryPresetList()) {
    SoundEntry e;
    e.engine = EngineKind::HotelBar;
    e.category = SoundCategory::ElectricPiano;
    e.displayName = name;
    e.presetName = name;
    e.subtitle = isWurli
                     ? "HotelBar Room 200A Wurlitzer physical model"
                     : "HotelBar Room 73 Rhodes physical model";
    e.badge = "HOTELBAR";
    applyCurationTag(e);
    out.push_back(std::move(e));
  }
  {
    const auto epDir = EpPianoProcessor::userPresetDir();
    if (epDir.isDirectory()) {
      for (const auto &f : epDir.findChildFiles(juce::File::findFiles, false, "*.json")) {
        SoundEntry e;
        e.engine = EngineKind::HotelBar;
        e.category = SoundCategory::MySounds;
        e.displayName = f.getFileNameWithoutExtension();
        e.presetName = e.displayName;
        e.subtitle = "User HotelBar EP preset";
        e.badge = "HOTELBAR";
        e.isUser = true;
        e.userFile = f;
        out.push_back(std::move(e));
      }
    }
  }

  // 3. Doo-B B3 Organ (factory + user)
  for (const auto &name : B3OrganProcessor::factoryPresetNames()) {
    SoundEntry e;
    e.engine = EngineKind::DooB;
    e.category = SoundCategory::Organ;
    e.displayName = name;
    e.presetName = name;
    e.subtitle = "91-tonewheel B3 organ + Dual Leslie";
    e.badge = "DOO-B";
    applyCurationTag(e);
    out.push_back(std::move(e));
  }
  {
    const auto b3Dir = B3OrganProcessor::userPresetDir();
    if (b3Dir.isDirectory()) {
      for (const auto &f : b3Dir.findChildFiles(juce::File::findFiles, false, "*.json")) {
        SoundEntry e;
        e.engine = EngineKind::DooB;
        e.category = SoundCategory::MySounds;
        e.displayName = f.getFileNameWithoutExtension();
        e.presetName = e.displayName;
        e.subtitle = "User Doo-B Organ preset";
        e.badge = "DOO-B";
        e.isUser = true;
        e.userFile = f;
        out.push_back(std::move(e));
      }
    }
  }

  // 4. Hairspray Polysynth (factory + user)
  const auto &hsPresets = FanfareSynth::SynthPresetBank::factoryPresets();
  for (const auto &v : hsPresets) {
    if (!v.isObject())
      continue;
    const juce::String name = v.getProperty("name", "").toString();
    const juce::String cat = v.getProperty("cat", "").toString();
    if (name.isEmpty() || name == "Init Patch")
      continue;
    SoundEntry e;
    e.engine = EngineKind::Hairspray;
    e.category = mapHairsprayCategory(cat);
    e.displayName = name;
    e.presetName = name;
    e.subtitle = "Hairspray analog + wavetable synth (" + cat + ")";
    e.badge = "HAIRSPRAY";
    applyCurationTag(e);
    out.push_back(std::move(e));
  }
  {
    const auto hsDir = FanfareConstants::getAppDirectory()
                           .getChildFile(FanfareSynth::StateSchema::kUserPresetsSubdir);
    if (hsDir.isDirectory()) {
      for (const auto &f : hsDir.findChildFiles(juce::File::findFiles, false, "*.json")) {
        SoundEntry e;
        e.engine = EngineKind::Hairspray;
        e.category = SoundCategory::MySounds;
        e.displayName = f.getFileNameWithoutExtension();
        e.presetName = e.displayName;
        e.subtitle = "User Hairspray preset";
        e.badge = "HAIRSPRAY";
        e.isUser = true;
        e.userFile = f;
        out.push_back(std::move(e));
      }
    }
  }

  // 5. Poloshirt FM (factory + user)
  int fmCount = 0;
  const auto *fmList = FanfareFm::factoryFmPresets(fmCount);
  for (int i = 0; i < fmCount; ++i) {
    SoundEntry e;
    e.engine = EngineKind::Poloshirt;
    const juce::String name = juce::String::fromUTF8(fmList[i].name);
    const juce::String cat = juce::String::fromUTF8(fmList[i].category);
    const juce::String prov = juce::String::fromUTF8(fmList[i].provenance);
    e.category = mapFmCategory(cat);
    e.displayName = name;
    e.presetName = name;
    e.fmProvenance = prov;
    e.subtitle = "Poloshirt FM " + prov + " voice (" + cat + ")";
    e.badge = prov.isNotEmpty() ? prov : "POLOSHIRT";
    applyCurationTag(e);
    out.push_back(std::move(e));
  }
  {
    const auto fmDir = FmSynthProcessor::userPresetDir();
    if (fmDir.isDirectory()) {
      for (const auto &f : fmDir.findChildFiles(juce::File::findFiles, false, "*.json")) {
        SoundEntry e;
        e.engine = EngineKind::Poloshirt;
        e.category = SoundCategory::MySounds;
        e.displayName = f.getFileNameWithoutExtension();
        e.presetName = e.displayName;
        e.fmProvenance = "USER";
        e.subtitle = "User Poloshirt FM preset";
        e.badge = "POLOSHIRT";
        e.isUser = true;
        e.userFile = f;
        out.push_back(std::move(e));
      }
    }
  }

  std::stable_sort(out.begin(), out.end(), [](const SoundEntry &a, const SoundEntry &b) {
    if (a.isCurated != b.isCurated)
      return a.isCurated;
    if (a.isCurated && a.curatedRank != b.curatedRank)
      return a.curatedRank < b.curatedRank;
    return a.displayName.compareIgnoreCase(b.displayName) < 0;
  });

  return out;
}

} // namespace Fanfare::Sounds
