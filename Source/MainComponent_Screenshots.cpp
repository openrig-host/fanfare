#include "MainComponent.h"
#include "CCMappingComponent.h"
#include "ManualScreenshotTour.h"
#include "SoundLibrary/SoundLibraryStore.h"
#include <cstdio>
#include <functional>
#include <vector>

namespace {

bool saveImageToFile(const juce::Image &img, const juce::File &target) {
  if (!img.isValid())
    return false;
  target.getParentDirectory().createDirectory();
  target.deleteFile();
  juce::FileOutputStream out(target);
  if (!out.openedOk())
    return false;

  if (target.hasFileExtension(".jpg;.jpeg")) {
    juce::JPEGImageFormat jpg;
    jpg.setQuality(0.90f);
    return jpg.writeImageToStream(img, out);
  }
  juce::PNGImageFormat png;
  return png.writeImageToStream(img, out);
}

bool shouldCapture(const juce::StringArray &filter, const juce::String &id) {
  return filter.isEmpty() || filter.contains(id, true);
}

class ScreenshotTourRunner : private juce::Timer {
public:
  ScreenshotTourRunner(MainComponent &ownerRef, std::vector<std::function<void()>> stepsIn)
      : owner(&ownerRef), steps(std::move(stepsIn)) {
    startTimer(140);
  }

private:
  void timerCallback() override {
    if (owner == nullptr || nextIndex >= steps.size()) {
      stopTimer();
      delete this;
      if (auto *app = juce::JUCEApplication::getInstance())
        app->quit();
      return;
    }

    auto fn = std::move(steps[nextIndex++]);
    if (fn)
      fn();
  }

  juce::Component::SafePointer<MainComponent> owner;
  std::vector<std::function<void()>> steps;
  size_t nextIndex = 0;
};

} // namespace

void MainComponent::runManualScreenshotTour(
    const Fanfare::ManualScreenshotTour::Options &opts) {
  if (!opts.enabled)
    return;

  // Deterministic scale & window geometry regardless of host monitor DPI.
  juce::Desktop::getInstance().setGlobalScaleFactor(1.0f);
  if (auto *tlw = getTopLevelComponent()) {
    tlw->setBounds(40, 40, opts.width, opts.height);
    tlw->setVisible(true);
  }
  setSize(opts.width, opts.height);
  resized();

  // Seed a clean, realistic in-memory demo rig so every screen looks alive.
  if (engine.getNumSlots() >= 7) {
    auto configureSlot = [&](int idx, const juce::String &name, float foh, float iem) {
      if (auto *s = engine.getSlot(idx)) {
        s->setName(name);
        s->setBypass(false);
        s->setFohEnabled(true);
        s->setIemEnabled(true);
        s->setFohLevel(foh);
        s->setIemLevel(iem);
      }
    };

    configureSlot(1, "HotelBar EP", 0.82f, 0.78f);
    if (auto *s = engine.getSlot(1)) {
      s->setChainSlotEp(0, true);
      s->getChainSlotSettings(0).lowNote.store(28);
      s->getChainSlotSettings(0).highNote.store(108);
      s->syncStripNoteRangeFromLayers();
      s->getStrip().eqEnabled.store(true);
      s->getStrip().compEnabled.store(true);
      s->getStrip().reverbEnabled.store(true);
    }

    configureSlot(2, "Doo-B B3", 0.78f, 0.80f);
    if (auto *s = engine.getSlot(2))
      s->setChainSlotB3(0, true);

    configureSlot(3, "Hairspray Brass", 0.76f, 0.72f);
    if (auto *s = engine.getSlot(3))
      s->setChainSlotSynth(0, true);

    configureSlot(4, "Poloshirt FM", 0.74f, 0.75f);
    if (auto *s = engine.getSlot(4))
      s->setChainSlotFm(0, true);

    configureSlot(5, "Quadra Keys", 0.80f, 0.80f);
    if (auto *s = engine.getSlot(5))
      s->setChainSlotSoundFont(0, true);

    configureSlot(6, "FX + Sampler", 0.72f, 0.70f);
    if (auto *s = engine.getSlot(6)) {
      s->setChainSlotPedalboard(0, true);
      s->getSampler().enabled.store(true);
    }
  }

  // Ensure snapshots rail has realistic song section labels.
  const juce::StringArray demoScenes{"Intro", "Verse 1", "Chorus", "Organ Solo", "Bridge", "Outro"};
  for (int i = 0; i < demoScenes.size(); ++i) {
    if (i < engine.getNumScenes())
      engine.renameScene(i, demoScenes[i]);
    else
      engine.createNewScene(demoScenes[i]);
  }

  updateStripCollapseStates();
  refreshSnapshotRail();
  resized();

  auto state = std::make_shared<int>(0); // totalCaptured
  auto ccHolder = std::make_shared<std::unique_ptr<CCMappingComponent>>();

  auto closeAllOverlays = [this, ccHolder] {
    if (*ccHolder != nullptr) {
      removeChildComponent(ccHolder->get());
      ccHolder->reset();
    }
    pluginManagerOverlay.reset();
    channelStripOverlay.reset();
    closeNoteRangeOverlay();
    midiEffectsOverlay.reset();
    samplerOverlayOpen.store(false, std::memory_order_release);
    samplerOverlay.reset();
    mp3Overlay.reset();
    closeFloatingWindowFor(synthOverlay.get());
    synthOverlay.reset();
    closeFloatingWindowFor(fmOverlay.get());
    fmOverlay.reset();
    closeFloatingWindowFor(b3Overlay.get());
    b3Overlay.reset();
    closeFloatingWindowFor(epOverlay.get());
    epOverlay.reset();
    closeFloatingWindowFor(soundFontOverlay.get());
    soundFontOverlay.reset();
    soundsOverlay.reset();
    pedalboardOverlay.reset();
    resourceInspectorOverlay.reset();
    configOverlay.reset();
    engineTuningModal.reset();
    wavRecorderOverlay.reset();
    rigDoctorOverlay.reset();
    soundLibraryOverlay.reset();
    stageRemoteOverlay.reset();
    welcomeOverlay.reset();
    if (stageKeyboardDock != nullptr)
      stageKeyboardDock->setSelectedSamplerPad(-1);
    resized();
  };

  std::vector<std::function<void()>> steps;

  for (const auto &lang : opts.languages) {
    const auto langDir = opts.outputRoot.getChildFile(lang);
    auto langSkipped = std::make_shared<bool>(false);
    auto langCount = std::make_shared<int>(0);

    // Step A: switch language and let JUCE dispatch loop settle fonts/labels.
    steps.push_back([this, lang, langDir, langSkipped, closeAllOverlays] {
      closeAllOverlays();
      const bool loaded = Fanfare::I18n::getInstance().setLanguage(lang, false);
      if (lang != "en" && !loaded) {
        *langSkipped = true;
        std::printf("[screenshots] SKIP %s (catalog not bundled)\n", lang.toRawUTF8());
        std::fflush(stdout);
        return;
      }
      langDir.createDirectory();
      refreshLocalizedUi();
      resized();
      repaint();
    });

    auto addShot = [&](const juce::String &id,
                       const juce::String &filename,
                       std::function<void()> openFn,
                       std::function<juce::Component *()> targetFn,
                       std::function<juce::Rectangle<int>()> cropFn = nullptr) {
      if (!shouldCapture(opts.screens, id))
        return;

      if (openFn) {
        steps.push_back([langSkipped, openFn = std::move(openFn)] {
          if (*langSkipped)
            return;
          openFn();
        });
      }

      steps.push_back([langSkipped, langDir, filename, targetFn = std::move(targetFn),
                       cropFn = std::move(cropFn), closeAllOverlays,
                       hasOpen = (bool)openFn, state, langCount] {
        if (*langSkipped)
          return;
        if (auto *comp = targetFn()) {
          comp->repaint();
          auto area = (cropFn != nullptr)
                          ? cropFn().getIntersection(comp->getLocalBounds())
                          : comp->getLocalBounds();
          if (!area.isEmpty()) {
            auto img = comp->createComponentSnapshot(area, true, 1.0f);
            if (saveImageToFile(img, langDir.getChildFile(filename))) {
              ++(*state);
              ++(*langCount);
            }
          }
        }
        if (hasOpen)
          closeAllOverlays();
      });
    };

    // 1. Main Console
    addShot("console", "fanfare_v1_82_console.jpg", nullptr, [this] { return this; });

    // 2. Dual FOH/IEM VU Meters Detail (keep top analog VU dials + FOH/IEM faders)
    addShot(
        "vu_meters", "vu_meters_detail.png", nullptr, [this] { return this; },
        [this] {
          return masterColumnBounds.expanded(180, 0).withTrimmedBottom(60);
        });

    // 3. Snapshots Rail + Master FOH/IEM Meters
    addShot(
        "snapshots_rail", "snapshots_rail.png", nullptr, [this] { return this; },
        [this] {
          return masterColumnBounds.getUnion(snapshotRail.getBounds()).expanded(12, 8);
        });

    // 4. Plugin Manager
    addShot(
        "plugin_manager", "plugin_manager_v1_82.png",
        [this] { showPluginManagerOverlay(); },
        [this]() -> juce::Component * { return pluginManagerOverlay.get(); });

    // 5. Channel Strip DSP
    addShot(
        "channel_strip", "channel_strip_dsp.png",
        [this] {
          if (rackSlotComponents.size() > 1 && rackSlotComponents[1]->onShowChannelStrip)
            rackSlotComponents[1]->onShowChannelStrip();
        },
        [this]() -> juce::Component * { return channelStripOverlay.get(); });

    // 6. Note Range & Splits
    addShot(
        "note_range", "note_range_learn.png",
        [this] {
          if (auto *s = engine.getSlot(1))
            openNoteRangeOverlay(s, 1, 0);
        },
        [this]() -> juce::Component * { return noteRangeOverlay.get(); });

    // 7. CC Assignment Manager
    addShot(
        "cc_manager", "cc_assignment_manager.png",
        [this, ccHolder] {
          if (auto *s = engine.getSlot(1)) {
            ccHolder->reset(new CCMappingComponent(*s, 0, buildCCMappingContext(1)));
            addAndMakeVisible(ccHolder->get());
            (*ccHolder)->centreWithSize(700, 510);
          }
        },
        [ccHolder]() -> juce::Component * { return ccHolder->get(); });

    // 8. MIDI Effects (Arpeggiator & Harmonizer)
    addShot(
        "midi_effects", "midi_effects_panel.png",
        [this] {
          if (rackSlotComponents.size() > 1 && rackSlotComponents[1]->onShowArpeggiator)
            rackSlotComponents[1]->onShowArpeggiator();
        },
        [this]() -> juce::Component * { return midiEffectsOverlay.get(); });

    // 9. 8-Pad Sampler & Waveform Splice Editor
    addShot(
        "sampler", "sampler_splice_editor.png",
        [this] {
          if (rackSlotComponents.size() > 6 && rackSlotComponents[6]->onShowSampler)
            rackSlotComponents[6]->onShowSampler();
        },
        [this]() -> juce::Component * { return samplerOverlay.get(); });

    // 10. Hairspray (BLEEP-216) Synth
    addShot(
        "bleep_synth", "bleep_216_synth.jpg",
        [this] {
          if (rackSlotComponents.size() > 3 && rackSlotComponents[3]->onShowSynth)
            rackSlotComponents[3]->onShowSynth();
        },
        [this]() -> juce::Component * { return synthOverlay.get(); });

    // 11. Poloshirt FM (CoplanDX) Synth
    addShot(
        "fm_synth", "coplandx_fm_synth.jpg",
        [this] {
          if (rackSlotComponents.size() > 4 && rackSlotComponents[4]->onShowFm)
            rackSlotComponents[4]->onShowFm();
        },
        [this]() -> juce::Component * { return fmOverlay.get(); });

    // 12. HotelBar Electric Piano
    addShot(
        "hotelbar_ep", "hotelbar_ep.jpg",
        [this] {
          if (rackSlotComponents.size() > 1 && rackSlotComponents[1]->onShowEp)
            rackSlotComponents[1]->onShowEp();
        },
        [this]() -> juce::Component * { return epOverlay.get(); });

    // 13. Doo-B B3 Organ
    addShot(
        "b3_organ", "fanfare_b3_organ.jpg",
        [this] {
          if (rackSlotComponents.size() > 2 && rackSlotComponents[2]->onShowB3)
            rackSlotComponents[2]->onShowB3();
        },
        [this]() -> juce::Component * { return b3Overlay.get(); });

    // 14. 12-Pedal FX Pedalboard
    addShot(
        "pedalboard", "pedalboard_snake.png",
        [this] { openPedalboardOverlay(6, 0); },
        [this]() -> juce::Component * { return pedalboardOverlay.get(); });

    // 15. Break Music Dual-Deck DJ Player
    addShot(
        "break_music", "break_music_player.png",
        [this] {
          if (rackSlotComponents.size() > 6 && rackSlotComponents[6]->onShowMp3Player)
            rackSlotComponents[6]->onShowMp3Player();
        },
        [this]() -> juce::Component * { return mp3Overlay.get(); });

    // 16. Resource & DSP Inspector
    addShot(
        "resource_inspector", "active_vst_windows.png",
        [this] { showResourceInspectorModal(); },
        [this]() -> juce::Component * { return resourceInspectorOverlay.get(); });

    // 17. Quadra Perform (SoundFont / SFZ)
    addShot(
        "quadra", "quadra_perform_v2.jpg",
        [this] {
          if (rackSlotComponents.size() > 5 && rackSlotComponents[5]->onShowSoundFont)
            rackSlotComponents[5]->onShowSoundFont();
        },
        [this]() -> juce::Component * { return soundFontOverlay.get(); });

    // 18. Fanfare Sounds Browser
    addShot(
        "sounds_browser", "fanfare_sounds_v2.jpg",
        [this] {
          if (auto *s = engine.getSlot(5)) {
            Fanfare::Sounds::Ui::SoundsBrowser::Callbacks scbs;
            scbs.onClose = [this] {
              soundsOverlay.reset();
              resized();
            };
            soundsOverlay = std::make_unique<Fanfare::Sounds::Ui::SoundsBrowser>(
                *s, 0, Fanfare::SoundLibraryStore::getInstance().libraryRoot(),
                std::move(scbs));
            addAndMakeVisible(soundsOverlay.get());
            soundsOverlay->updateForHostBounds(getLocalBounds());
          }
        },
        [this]() -> juce::Component * { return soundsOverlay.get(); });

    // 19. Configuration / Settings Overlay
    addShot(
        "config_settings", "config_settings.png",
        [this] { showConfigOverlay(); },
        [this]() -> juce::Component * { return configOverlay.get(); });

    // 20. Engine & CPU Tuning Modal
    addShot(
        "engine_tuning", "engine_tuning.png",
        [this] { showEngineTuningModal(); },
        [this]() -> juce::Component * { return engineTuningModal.get(); });

    // 21. FOH WAV Recorder & Audition Player
    addShot(
        "wav_recorder", "wav_recorder.png",
        [this] { openMasterWavRecorderModal(); },
        [this]() -> juce::Component * { return wavRecorderOverlay.get(); });

    // 22. Rig Doctor
    addShot(
        "rig_doctor", "rig_doctor.png",
        [this] { showRigDoctorModal(); },
        [this]() -> juce::Component * { return rigDoctorOverlay.get(); });

    // 23. Sound Library Browser
    addShot(
        "sound_library", "sound_library.png",
        [this] { showSoundLibraryOverlay(); },
        [this]() -> juce::Component * { return soundLibraryOverlay.get(); });

    // 24. Stage Remote / Tablet HUD Setup Modal
    addShot(
        "stage_remote", "stage_remote.png",
        [this] { showWebRemoteDialog(); },
        [this]() -> juce::Component * { return stageRemoteOverlay.get(); });

    // 25. Startup Welcome / What's New Modal
    addShot(
        "welcome_modal", "welcome_modal.png",
        [this] { showWelcomeModal(); },
        [this]() -> juce::Component * { return welcomeOverlay.get(); });

    // 26. Stage Setups Modal (standalone component snapshot)
    if (shouldCapture(opts.screens, "stage_setups")) {
      steps.push_back([this, langSkipped, langDir, state, langCount] {
        if (*langSkipped)
          return;
        Fanfare::StageSetupModalComponent modal({});
        modal.setLookAndFeel(&getLookAndFeel());
        modal.setSize(980, 680);
        modal.resized();
        modal.repaint();
        auto img = modal.createComponentSnapshot(modal.getLocalBounds(), true, 1.0f);
        if (saveImageToFile(img, langDir.getChildFile("stage_setups_v2.jpg"))) {
          ++(*state);
          ++(*langCount);
        }
        modal.setLookAndFeel(nullptr);
      });
    }

    steps.push_back([lang, langDir, langSkipped, langCount] {
      if (*langSkipped)
        return;
      std::printf("[screenshots] OK %s: %d files -> %s\n",
                  lang.toRawUTF8(), *langCount, langDir.getFullPathName().toRawUTF8());
      std::fflush(stdout);
    });
  }

  steps.push_back([state, closeAllOverlays] {
    closeAllOverlays();
    std::printf("[screenshots] DONE total=%d\n", *state);
    std::fflush(stdout);
  });

  new ScreenshotTourRunner(*this, std::move(steps));
}
