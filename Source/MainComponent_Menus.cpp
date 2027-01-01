#include "StageMidiControlsEditor.h"
// MainComponent_Menus.cpp - part of MainComponent (mechanical split, see
// nov8mistral.md) Windows MMCSS for real-time audio thread priority
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
// clang-format off
#include <windows.h>
#include <dbt.h>
#include <mmsystem.h>
// clang-format on

#pragma comment(lib, "winmm.lib")
#endif
#include <limits>

#include "I18n.h"

#include "AppSettings.h"
#include "CCMappingComponent.h"
#include "FanfareLogoData.h"
#include "HelpLauncher.h"
#include "MainComponent.h"
#include "OnLoadMidiModal.h"

#ifdef FANFARE_WITH_SPARKLE
#include "SparkleUpdater.h"
#endif
#include "NoteRangeComponent.h"
#include "RackSlotComponent.h"
#include "SaveHistory.h"
#include "SoundLibrary/SoundCategoryFxRecipe.h"
#include "SoundLibrary/SoundLibraryUserPatches.h"
#include "ThemeManager.h"

namespace {
constexpr const char *kAboutPhilosophyPrefix =
    "Design decisions for this app are strictly guided by ";
constexpr const char *kAboutPhilosophyLink =
    "these UDL-adjacent design principles.";
constexpr int kAboutWidth = 560;
constexpr int kAboutHeight = 272;
constexpr int kAboutInfoHeight = 136;
} // namespace
// Optional personal gig art. The file is deliberately gitignored - public
// checkouts build without it and fall back to the committed OpenRig logo.
#if defined(FANFARE_INCLUDE_LW_LOGO) && FANFARE_INCLUDE_LW_LOGO &&             \
    __has_include("LastWaltzLogoData.h")
#include "LastWaltzLogoData.h"
#define OPENRIG_HAS_LW_LOGO 1
#else
#define OPENRIG_HAS_LW_LOGO 0
#endif

#include "MainComponentInternal.h"

void MainComponent::showEngineTuningModal() {
  if (configOverlay) {
    configOverlay.reset();
  }
  engineTuningModal = std::make_unique<EngineTuningModal>(
      engineTuningSettings,
      [this](const EngineTuningModal::Settings &s) {
        engineTuningSettings = s;
        hasExplicitPCoresSetting = true;
        saveEngineTuningSettings();
        applyEngineTuningSettings();
      },
      [this] {
        engineTuningModal.reset();
        resized();
      });
  addAndMakeVisible(engineTuningModal.get());
  engineTuningModal->centreWithSize(juce::jmin(getWidth() - 32, 640),
                                    juce::jmin(getHeight() - 32, 560));
}

void MainComponent::showAboutDialog() {
  auto *w = new juce::AlertWindow(TR("About Fanfare"), "",
                                  juce::MessageBoxIconType::InfoIcon);

  class AboutCustomComponent : public juce::Component {
  public:
    AboutCustomComponent() {
      infoLabel.setText(TR("Fanfare Live Performance Host") +
                            "  |  v" OPENRIG_VERSION_STRING "\n" +
                            TR("A live keyboard rig for Windows. Free, and "
                               "worth every penny.") +
                            "\n\n" +
                            TR("A stage-ready live synth host and mixer for "
                               "keyboardists: high-quality "
                               "built-in instruments, VST2/VST3/LV2/CLAP "
                               "hosting, setlists, and fast "
                               "switching without the bloat.") +
                            "\n\n" +
                            TR("Found a bug or have an idea for 2.0? Use the "
                               "Help menu feedback box or "
                               "drop it in GitHub Discussions."),
                        juce::dontSendNotification);
      infoLabel.setFont(juce::FontOptions(13.5f));
      infoLabel.setJustificationType(juce::Justification::topLeft);
      addAndMakeVisible(infoLabel);

      statementLabel.setText(kAboutPhilosophyPrefix,
                             juce::dontSendNotification);
      statementLabel.setFont(juce::FontOptions(13.5f));
      statementLabel.setJustificationType(juce::Justification::topLeft);
      addAndMakeVisible(statementLabel);

      linkButton.setButtonText(kAboutPhilosophyLink);
      linkButton.setURL(
          juce::URL("https://youtu.be/WPc-VEqBPHI?si=H_G9lJGNPGONcPLP&t=108"));
      linkButton.setColour(juce::HyperlinkButton::textColourId,
                           ThemeManager::get(Theme::Role::accent));
      linkButton.setFont(juce::FontOptions(13.5f, juce::Font::underlined),
                         false, juce::Justification::topLeft);
      addAndMakeVisible(linkButton);

      footerLabel.setText("Poloshirt engine: msfa (Apache 2.0, (c) 2012 Google "
                          "Inc.) as used in Dexed (GPL v3). See NOTICE.md.",
                          juce::dontSendNotification);
      footerLabel.setFont(juce::FontOptions(12.0f, juce::Font::italic));
      footerLabel.setColour(juce::Label::textColourId,
                            ThemeManager::get(Theme::Role::textDim));
      footerLabel.setJustificationType(juce::Justification::topLeft);
      addAndMakeVisible(footerLabel);

      feedbackBtn.setButtonText(
          TR_ID("button:d34592af", "Send a feature request..."));
      feedbackBtn.setColour(juce::TextButton::buttonColourId,
                            juce::Colours::transparentBlack);
      feedbackBtn.setColour(juce::TextButton::textColourOffId,
                            ThemeManager::get(Theme::Role::accent));
      feedbackBtn.onClick = [] { Fanfare::showFeatureRequestDialog(); };
      addAndMakeVisible(feedbackBtn);

      crashLogBtn.setButtonText(TR_ID("button:1479ff0d", "Send Crash Log..."));
      crashLogBtn.setColour(juce::TextButton::buttonColourId,
                            juce::Colours::transparentBlack);
      crashLogBtn.setColour(juce::TextButton::textColourOffId,
                            ThemeManager::get(Theme::Role::accent));
      crashLogBtn.onClick = [] { Fanfare::showCrashReportDialog(); };
      addAndMakeVisible(crashLogBtn);

      contactLabel.setText(
          TR_ID("label:fb25a2a6", "Bugs, suggestions, whatever: "),
          juce::dontSendNotification);
      contactLabel.setFont(juce::FontOptions(12.5f));
      contactLabel.setColour(juce::Label::textColourId,
                             ThemeManager::get(Theme::Role::textDim));
      contactLabel.setJustificationType(juce::Justification::centredLeft);
      addAndMakeVisible(contactLabel);

      emailButton.setButtonText(
          TR_ID("button:f0c9fa86", "fanfare.vst@gmail.com"));
      emailButton.setURL(juce::URL("mailto:fanfare.vst@gmail.com"));
      emailButton.setColour(juce::HyperlinkButton::textColourId,
                            ThemeManager::get(Theme::Role::accent));
      emailButton.setFont(juce::FontOptions(12.5f, juce::Font::underlined),
                          false, juce::Justification::centredLeft);
      addAndMakeVisible(emailButton);

      setSize(kAboutWidth, kAboutHeight);
    }

    void resized() override {
      auto bounds = getLocalBounds();
      infoLabel.setBounds(bounds.removeFromTop(kAboutInfoHeight));

      auto lineBounds = bounds.removeFromTop(22);
      juce::Font font(juce::FontOptions(13.5f));
      const juce::String text = kAboutPhilosophyPrefix;

      juce::GlyphArrangement ga1;
      ga1.addLineOfText(font, text, 0.0f, 0.0f);
      int prefixW =
          juce::roundToInt(ga1.getBoundingBox(0, -1, true).getWidth()) + 2;
      statementLabel.setBounds(lineBounds.getX(), lineBounds.getY(), prefixW,
                               lineBounds.getHeight());

      juce::GlyphArrangement ga2;
      ga2.addLineOfText(font, kAboutPhilosophyLink, 0.0f, 0.0f);
      int linkW =
          juce::roundToInt(ga2.getBoundingBox(0, -1, true).getWidth()) + 10;
      linkButton.setBounds(lineBounds.getX() + prefixW, lineBounds.getY() - 1,
                           linkW, lineBounds.getHeight());

      bounds.removeFromTop(10);
      footerLabel.setBounds(bounds.removeFromTop(34));

      bounds.removeFromTop(8);
      auto contactRow = bounds.removeFromTop(22);
      contactLabel.setBounds(contactRow.removeFromLeft(182));
      emailButton.setBounds(contactRow);
      bounds.removeFromTop(4);
      auto actionRow = bounds.removeFromTop(26);
      feedbackBtn.setBounds(
          actionRow.removeFromLeft(actionRow.getWidth() / 2 - 4));
      actionRow.removeFromLeft(8);
      crashLogBtn.setBounds(actionRow);
    }

  private:
    juce::Label infoLabel;
    juce::Label statementLabel;
    juce::HyperlinkButton linkButton;
    juce::Label footerLabel;
    juce::Label contactLabel;
    juce::HyperlinkButton emailButton;
    juce::TextButton feedbackBtn;
    juce::TextButton crashLogBtn;
  };

  w->addCustomComponent(new AboutCustomComponent());
  w->addButton("OK", 1, juce::KeyPress(juce::KeyPress::returnKey),
               juce::KeyPress(juce::KeyPress::escapeKey));

  juce::Component::SafePointer<juce::AlertWindow> safeW(w);
  w->enterModalState(true, juce::ModalCallbackFunction::create([safeW](int) {
                       if (safeW != nullptr)
                         delete safeW.getComponent();
                     }));
}

void MainComponent::showQuickStartDialog(bool isFirstRunPrompt) {
  juce::String title = isFirstRunPrompt
                           ? "Welcome to Fanfare! (First-Run Setup)"
                           : "First Steps: Quick-Start Guide";

  juce::String body;
  if (isFirstRunPrompt) {
    body << "It looks like this is your first time running Fanfare on this "
            "computer.\n\n"
         << "Would you like Fanfare to scan your plug-in folders now?\n"
         << "(" << FanfareConstants::getVst3Directory().getFullPathName()
         << ")\n\n";
  }

  body << "GETTING SOUND IN TWO STEPS:\n\n"
       << "1. Scan for plug-ins\n"
       << "   Open Rig -> Scan for plugins (or click 'Scan Plug-ins Now' "
          "below) so Fanfare registers your installed instruments & effects. "
          "Choose your ASIO audio driver & MIDI keyboard in Rig -> Audio & "
          "MIDI settings.\n\n"
       << "2. Add a plugin to a Strip Slot\n"
       << "   On any channel strip (start with Strip 2: Keyboard), click one "
          "of the 3 plugin slots (Slot 1, 2, or 3) to load an instrument, and "
          "click [E] to open its editor window.\n\n"
       << "Tip: Need help on any screen? Click the Help button (or press F1) "
          "to jump straight to that chapter of the User Manual.";

  auto *w =
      new juce::AlertWindow(title, body, juce::MessageBoxIconType::InfoIcon);
  w->addButton("Scan Plug-ins Now", 1,
               juce::KeyPress(juce::KeyPress::returnKey));
  w->addButton("Audio & MIDI Settings", 2);
  w->addButton("Close", 0, juce::KeyPress(juce::KeyPress::escapeKey));

  juce::Component::SafePointer<juce::AlertWindow> safeW(w);
  juce::Component::SafePointer<MainComponent> safeThis(this);
  w->enterModalState(
      true, juce::ModalCallbackFunction::create([safeW, safeThis](int result) {
        if (safeW != nullptr)
          delete safeW.getComponent();
        if (safeThis == nullptr)
          return;
        if (result == 1) {
          if (safeThis->scanButton.onClick)
            safeThis->scanButton.onClick();
        } else if (result == 2) {
          if (safeThis->audioSettingsBtn.onClick)
            safeThis->audioSettingsBtn.onClick();
        }
      }));
}

void MainComponent::showConfigOverlay() {
  // Safe invoker: only call a button's onClick if it has been wired.
  auto invoke = [](juce::Button &b) {
    if (b.onClick)
      b.onClick();
  };

  ConfigModalOverlay::Actions a;
  a.onAudioSettings = [this, invoke] { invoke(audioSettingsBtn); };
  a.onEngineTuning = [this] { showEngineTuningModal(); };
  a.onScanPlugins = [this, invoke] { invoke(scanButton); };
  a.onBusRouting = [this, invoke] { invoke(busRoutingBtn); };
  a.onResetAudio = [this, invoke] { invoke(resetAudioBtn); };
  a.onAbout = [this] { showAboutDialog(); };
  a.onClose = [this] {
    configOverlay.reset();
    resized();
  };
  a.onStressTestToggle = [this] {
    engine.stressTestActive.store(!engine.stressTestActive.load());
  };
  a.isStressTestActive = [this] { return engine.stressTestActive.load(); };
  a.isConfirmOverwriteOnSave = [this] { return confirmOverwriteOnSave; };
  a.onSetConfirmOverwriteOnSave = [this](bool enabled) {
    confirmOverwriteOnSave = enabled;
    saveConfirmOverwritePreference();
  };
  a.isReopenLastSongOnStartup = [] {
    return Fanfare::AppSettings::getInstance().getBool("reopenLastSong", true);
  };
  a.onSetReopenLastSongOnStartup = [](bool enabled) {
    Fanfare::AppSettings::getInstance().setBool("reopenLastSong", enabled);
  };
  a.getInfo = [this] {
    juce::String s;
    s << "Fanfare v" << OPENRIG_VERSION_STRING << "   |   " << TR("Plugins:")
      << " " << engine.getNumAvailablePlugins() << "\n";
    int ch = engine.getDefaultMidiChannel();
    s << TR("Global MIDI:") << " " << (ch == 0 ? TR("Omni") : juce::String(ch))
      << "\n";
    int foh = engine.getFohOutputOffset();
    int iem = engine.getIemOutputOffset();
    s << TR("FOH out:") << " " << (foh + 1) << "+" << (foh + 2) << "   "
      << TR("IEM out:") << " " << (iem + 1) << "+" << (iem + 2);
    return s;
  };

  configOverlay = std::make_unique<ConfigModalOverlay>(std::move(a));
  addAndMakeVisible(configOverlay.get());
  configOverlay->centreWithSize(
      juce::jmin(getWidth() - 28, configOverlay->getWidth()),
      juce::jmin(getHeight() - 28, configOverlay->getHeight()));
}

void MainComponent::showSetupBuilderOverlay() {
  if (!setupBuilderOverlay) {
    SetupBuilderOverlay::Actions a;
    a.onBuildComplete = [this](const juce::File &file) {
      setupBuilderOverlay.reset();
      resized();
      loadRigFromFile(file);
    };
    a.onClose = [this] {
      setupBuilderOverlay.reset();
      resized();
    };
    setupBuilderOverlay = std::make_unique<SetupBuilderOverlay>(a);
    addAndMakeVisible(setupBuilderOverlay.get());
  }
  setupBuilderOverlay->centreWithSize(
      juce::jmin(getWidth() - 28, setupBuilderOverlay->getWidth()),
      juce::jmin(getHeight() - 28, setupBuilderOverlay->getHeight()));
  setupBuilderOverlay->toFront(true);
}

void MainComponent::showResourceInspectorModal() {
  if (!resourceInspectorOverlay) {
    resourceInspectorOverlay =
        std::make_unique<ResourceInspectorModal>(engine, [this] {
          resourceInspectorOverlay.reset();
          resized();
        });
    addAndMakeVisible(resourceInspectorOverlay.get());
  }
  resourceInspectorOverlay->centreWithSize(juce::jmin(getWidth() - 28, 740),
                                           juce::jmin(getHeight() - 28, 520));
  resourceInspectorOverlay->toFront(true);
}

void MainComponent::showRigDoctorModal(const juce::File &file) {
  juce::File target = file.existsAsFile() ? file : currentRigFile;
  if (!target.existsAsFile() && libraryPanel != nullptr) {
    auto sel = libraryPanel->getSelectedPresetFile();
    if (sel.existsAsFile() && sel.hasFileExtension(".json"))
      target = sel;
  }

  Fanfare::RigDoctorModal::Actions a;
  a.onClose = [this] {
    rigDoctorOverlay.reset();
    if (libraryPanel != nullptr)
      libraryPanel->refreshAll();
    resized();
  };
  a.onLoadSong = [this](const juce::File &repairedFile) {
    if (libraryPanel != nullptr)
      libraryPanel->refreshAll();
    loadRigFromFile(repairedFile);
  };

  rigDoctorOverlay =
      std::make_unique<Fanfare::RigDoctorModal>(engine, target, std::move(a));
  addAndMakeVisible(rigDoctorOverlay.get());
  rigDoctorOverlay->centreWithSize(juce::jmin(getWidth() - 28, 920),
                                   juce::jmin(getHeight() - 28, 620));
  rigDoctorOverlay->toFront(true);
}

void MainComponent::showGigNotepadWindow() {
  if (gigNotepadWindow == nullptr)
    gigNotepadWindow =
        std::make_unique<GigNotepadWindow>(engine, *this, [this](int index) {
          if (auto *strip = rackSlotComponents[index];
              strip != nullptr && strip->onShowMp3Player) {
            strip->onShowMp3Player();
            getTopLevelComponent()->toFront(true);
          }
        });
  gigNotepadWindow->showWindow();
}

void MainComponent::hideLoadingOverlay() { loadingOverlay.reset(); }

void MainComponent::showScanResultsDialog(
    const FanfareEngine::ScanResults &results) {
  // Display plugin scanner results
#if JUCE_MAC
  juce::String msg = "Plugin Scan Complete!\n\n";
  msg += "Total Available Plugins (VST3 / AU): " +
         juce::String(engine.getNumAvailablePlugins()) + "\n";
  msg += "Newly Added: " + juce::String(results.newPlugins.size()) + "\n";
  if (!results.missingPlugins.empty()) {
    msg += "Removed (no longer on disk): " +
           juce::String(results.missingPlugins.size()) + "\n";
  }
  msg += "\nNext step: Click any Strip Slot (1, 2, or 3) to load a VST3 or AU "
         "instrument!";
#else
  juce::String msg = "VST3 Scan Complete!\n\n";
  msg += "Total Available VST3s: " +
         juce::String(engine.getNumAvailablePlugins()) + "\n";
  msg += "Newly Added: " + juce::String(results.newPlugins.size()) + "\n";
  if (!results.missingPlugins.empty()) {
    msg += "Removed (no longer on disk): " +
           juce::String(results.missingPlugins.size()) + "\n";
  }
  msg += "\nNext step: Click any Strip Slot (1, 2, or 3) to load a VST3 "
         "instrument!";
#endif

  juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::InfoIcon,
                                         "Plugin Scan Results", msg);
}

void MainComponent::showLoadingOverlay(const juce::String &title,
                                       const juce::String &message) {
  if (!loadingOverlay)
    loadingOverlay = std::make_unique<LoadingOverlay>();
  loadingOverlay->resetProgress();
  loadingOverlay->setTitle(title);
  loadingOverlay->setMessage(message);
  loadingOverlay->setBounds(getLocalBounds());
  addAndMakeVisible(loadingOverlay.get());
  loadingOverlay->toFront(true);
  loadingOverlay->repaint();
  repaint();
  if (auto *peer = getPeer())
    peer->performAnyPendingRepaintsNow();
}

void MainComponent::setLoadingMessage(const juce::String &message) {
  if (loadingOverlay) {
    loadingOverlay->setMessage(message);
    loadingOverlay->repaint();
    if (auto *peer = getPeer())
      peer->performAnyPendingRepaintsNow();
  }
}

void MainComponent::showMissingPluginsWarning(
    const std::vector<Fanfare::RigBuilder::FailedEntry> &failed) {
  std::vector<MissingPluginInfo> missing;
  for (const auto &fe : failed) {
    MissingPluginInfo info;
    info.name = fe.pluginVar.getProperty("name", "").toString();
    info.path = fe.pluginVar.getProperty("path", "").toString();
    info.reason = fe.reason;
    if (info.name.isEmpty() && info.path.isNotEmpty()) {
      info.name = juce::File(info.path).getFileNameWithoutExtension();
    }
    if (info.name.isEmpty())
      info.name = "Unknown Plugin";

    if (fe.key.startsWith("S:")) {
      int slotIdx = fe.key.fromFirstOccurrenceOf("S:", false, false)
                        .upToFirstOccurrenceOf(":", false, false)
                        .getIntValue();
      const auto* slot = slotIdx >= 0 && slotIdx < engine.getNumSlots()
          ? engine.getSlot(slotIdx) : nullptr;
      info.location = slot == nullptr ? Fanfare::mixerStripPositionLabel(slotIdx)
          : Fanfare::mixerStripTargetLabel(slotIdx, slot->getName(), slot->isNameAuto());
    } else if (fe.key.startsWith("A:")) {
      int auxIdx = fe.key.fromFirstOccurrenceOf("A:", false, false)
                       .upToFirstOccurrenceOf(":", false, false)
                       .getIntValue();
      info.location = "Aux " + juce::String(auxIdx + 1) + " Return";
    } else if (fe.key.startsWith("F:")) {
      info.location = "Master FOH";
    } else if (fe.key.startsWith("I:")) {
      info.location = "Master IEM";
    } else {
      info.location = fe.key;
    }
    missing.push_back(info);
  }

  if (!missing.empty()) {
    juce::File diagFile = currentRigFile;
    missingPluginsToast = std::make_unique<MissingPluginsToast>(
        missing, [this]() { missingPluginsToast.reset(); },
        [this, diagFile]() { showRigDoctorModal(diagFile); });
    addAndMakeVisible(missingPluginsToast.get());
    updateMissingPluginsToastBounds();
    missingPluginsToast->toFront(true);

    juce::String logMsg = "Setup loaded with " +
                          juce::String((int)missing.size()) +
                          " plugin issue(s): ";
    for (size_t i = 0; i < missing.size(); ++i) {
      if (i > 0)
        logMsg += ", ";
      logMsg += missing[i].name + " [" + missing[i].location + "]";
      if (missing[i].reason.isNotEmpty())
        logMsg += " (" + missing[i].reason + ")";
    }
    LOG_WARN(logMsg);
  }
}

void MainComponent::updateMissingPluginsToastBounds() {
  if (missingPluginsToast) {
    int w = juce::jmin(520, getWidth() - 40);
    int h = missingPluginsToast->getDesiredHeight();
    int x = (getWidth() - w) / 2;
    int y = 76;
    missingPluginsToast->setBounds(x, y, w, h);
  }
}

bool MainComponent::keyPressed(const juce::KeyPress &key,
                               juce::Component *originatingComponent) {
  if (key == juce::KeyPress::escapeKey) {
    auto closeTopOverlay = [this]() -> bool {
      if (pluginPickerOverlay) {
        pluginPickerOverlay.reset();
        return true;
      }
      if (pluginManagerOverlay) {
        pluginManagerOverlay.reset();
        return true;
      }
      if (welcomeOverlay) {
        welcomeOverlay.reset();
        return true;
      }
      if (stageRemoteOverlay) {
        stageRemoteOverlay.reset();
        return true;
      }
      if (rigDoctorOverlay) {
        rigDoctorOverlay.reset();
        return true;
      }
      if (engineTuningModal) {
        engineTuningModal.reset();
        return true;
      }
      if (resourceInspectorOverlay) {
        resourceInspectorOverlay.reset();
        return true;
      }
      if (setupBuilderOverlay) {
        setupBuilderOverlay.reset();
        return true;
      }
      if (configOverlay) {
        configOverlay.reset();
        return true;
      }
      if (mp3Overlay) {
        mp3Overlay.reset();
        return true;
      }
      if (samplerOverlay) {
        samplerOverlayOpen.store(false, std::memory_order_release);
        samplerOverlay.reset();
        return true;
      }
      if (midiEffectsOverlay) {
        midiEffectsOverlay.reset();
        return true;
      }
      if (channelStripOverlay) {
        channelStripOverlay.reset();
        return true;
      }
      if (fmOverlay) {
        closeFloatingWindowFor(fmOverlay.get());
        fmOverlay.reset();
        return true;
      }
      if (b3Overlay) {
        closeFloatingWindowFor(b3Overlay.get());
        b3Overlay.reset();
        return true;
      }
      if (synthOverlay) {
        closeFloatingWindowFor(synthOverlay.get());
        synthOverlay.reset();
        return true;
      }
      return false;
    };
    if (closeTopOverlay()) {
      resized();
      return true;
    }
    if (focusedStripIndex >= 0) {
      setFocusedStrip(-1);
      return true;
    }
  }

  if (dynamic_cast<juce::TextEditor *>(originatingComponent) != nullptr)
    return false;

  if (key == juce::KeyPress::spaceKey) {
    stepSetlist(1);
    return true;
  } else if (key.getModifiers().isCommandDown() &&
             (key.getKeyCode() == 'N' || key.getKeyCode() == 'n')) {
    showGigNotepadWindow();
    return true;
  } else if (key.getModifiers().isCommandDown() &&
             key.getModifiers().isShiftDown() &&
             (key.getKeyCode() == 'S' || key.getKeyCode() == 's')) {
    saveSongAs();
    return true;
  } else if (key.getModifiers().isCommandDown() &&
             (key.getKeyCode() == 'S' || key.getKeyCode() == 's')) {
    saveCurrentSong();
    return true;
  } else if (key.getModifiers().isCommandDown() &&
             (key.getKeyCode() == 'O' || key.getKeyCode() == 'o')) {
    if (loadBtn.onClick)
      loadBtn.onClick();
    return true;
  } else if (key.getModifiers().isCommandDown() &&
             (key.getKeyCode() == 'L' || key.getKeyCode() == 'l')) {
    setLiveMode(!liveMode);
    return true;
  } else if (key.getKeyCode() == juce::KeyPress::F1Key) {
    Fanfare::openHelpManual("#main-mixer");
    return true;
  } else if (!key.getModifiers().isCommandDown() &&
             !key.getModifiers().isAltDown() &&
             (key.isKeyCode('P') || key.isKeyCode('p'))) {
    engine.triggerPanic();
    return true;
  } else if (!key.getModifiers().isCommandDown() &&
             !key.getModifiers().isAltDown()) {
    // Keys 1-9 recall snapshots in the current setup. The TextEditor guard at
    // the top of this handler keeps digits typed into search/rename fields
    // safe.
    const int digit = key.getKeyCode() - '0';
    if (digit >= 1 && digit <= 9 && digit <= engine.getNumScenes()) {
      recallSnapshot(digit - 1);
      return true;
    }
    if (ThemeManager::isStudio() && rackSlotComponents.size() > 0) {
      if (key == juce::KeyPress::leftKey || key == juce::KeyPress::rightKey) {
        const int dir = (key == juce::KeyPress::rightKey) ? 1 : -1;
        // Display order: 1..N-1, then 0
        juce::Array<int> order;
        for (int i = 1; i < rackSlotComponents.size(); ++i)
          if (rackSlotComponents[i]->isVisible() &&
              !rackSlotComponents[i]->isUnusedEmptyStrip())
            order.add(i);
        order.add(0);
        const int pos = order.indexOf(focusedStripIndex);
        const int next = pos < 0 ? (dir > 0 ? 0 : order.size() - 1)
                                 : (pos + dir + order.size()) % order.size();
        setFocusedStrip(order[next]);
        return true;
      }
      if (focusedStripIndex >= 0 &&
          focusedStripIndex < rackSlotComponents.size()) {
        auto *fc = rackSlotComponents[focusedStripIndex];
        if (key == juce::KeyPress::upKey || key == juce::KeyPress::downKey) {
          int lyr = fc->getSelectedLayer() +
                    ((key == juce::KeyPress::downKey) ? 1 : -1);
          fc->setSelectedLayer((lyr + 3) % 3);
          return true;
        }
        if (key.isKeyCode('E') || key.isKeyCode('e')) {
          if (fc->onOpenEditor)
            fc->onOpenEditor(fc->getSelectedLayer());
          return true;
        }
        if (key.isKeyCode('M') || key.isKeyCode('m')) {
          if (auto *sl = engine.getSlot(focusedStripIndex)) {
            sl->setBypass(!sl->isBypassed());
            fc->repaint();
          }
          return true;
        }
        // Solo mirrors mute: S on the focused strip, press again to release.
        if (key.isKeyCode('S') || key.isKeyCode('s')) {
          if (auto *sl = engine.getSlot(focusedStripIndex)) {
            sl->setSoloed(!sl->isSoloed());
            fc->repaint();
          }
          return true;
        }
      }
    }
  }
  return false;
}

void MainComponent::showWebRemoteDialog() {
  if (stageRemoteOverlay != nullptr) {
    stageRemoteOverlay.reset();
    return;
  }
  if (hotspotController == nullptr) {
    hotspotController = std::make_unique<OpenRig::StageHotspotController>();
  }
  const int port = webServer
                       ? webServer->getPort()
                       : Fanfare::AppSettings::getInstance().getWebRemotePort();
  const juce::String token =
      webServer ? webServer->getSessionToken() : juce::String();
  const auto scope =
      webServer
          ? webServer->getBindScope()
          : OpenRig::WebServer::bindScopeFromString(
                Fanfare::AppSettings::getInstance().getWebRemoteBindScope());
  const bool running = webServer && webServer->isRunning();
  const juce::String bindErr =
      webServer ? webServer->getLastBindError() : juce::String();
  stageRemoteOverlay = std::make_unique<OpenRig::StageRemoteModalOverlay>(
      *hotspotController, port, token, scope, running, bindErr,
      [this, port](OpenRig::WebServer::BindScope newScope,
                   juce::String &outErr) -> bool {
        Fanfare::AppSettings::getInstance().setWebRemoteBindScope(
            OpenRig::WebServer::bindScopeToString(newScope));
        if (!webServer)
          return false;
        const bool ok = webServer->startServer(port, newScope);
        outErr = webServer->getLastBindError();
        return ok;
      });
  stageRemoteOverlay->onClose = [this]() {
    stageRemoteOverlay.reset();
    repaint();
  };
  addAndMakeVisible(*stageRemoteOverlay);
  stageRemoteOverlay->setBounds(getLocalBounds());
  stageRemoteOverlay->toFront(true);
}

//==============================================================================
// Studio shell (Nov 2026): menu bar, tool rail + context sidebar, scene menu.
// Header controls that moved into menus / the rail stay alive (their onClick
// handlers are reused below), they are just no longer laid out.
//==============================================================================
namespace {
enum MenuIds {
  miNewSong = 1,
  miLoadSong,
  miSaveSong,
  miSaveSongAs,
  miBuildSong,
  miLoadMap,
  miSaveMap,
  miQuit,
  miViewContextBase = 100, // + ToolRail context index
  miCompact = 120,
  miCleanSlate,
  miLiveMode,
  miShowToolRail,
  miShowSceneBar,
  miTopBarSetlist,
  miTopBarSnapshots,
  miTopBarHidden,
  miShowStatusBar,
  miShowStageKeyboard,
  miWidthBase = 130, // + preset index
  miThemeBase = 150, // + theme index
  miAudio = 200,
  miBus,
  miEngine,
  miControllerProfile,
  miMidiFeedback,
  miOnLoadMidiOut,
  miChecklist,
  miPluginManager,
  miScan,
  miResetAudio,
  miSettings,
  miNotepad = 300,
  miInspector,
  miSoundLibrary,
  miRigDoctor,
  miRemote,
  miIemClick,
  miBackupKeyboard,
  miStageSetups,
  miStageSetupSwitchBase = 600,
  miPcIgnore = 700,
  miPcSwitch,
  miPcForward,
  miManual = 400,
  miStageAssistant,
  miWelcome,
  miOnboarding,
  miClearStarterSet,
  miQuickStart,
  miUpdate,
  miUpdateNightlies,
  miAbout
};
constexpr int kStripWidthPresets[] = {96, 124, 160, 220};
const char *const kStripWidthNames[] = {"Narrow", "Normal", "Wide",
                                        "Extra wide"};

juce::PopupMenu::Item menuItem(int id, const juce::String &text,
                               const juce::String &shortcut = {},
                               bool ticked = false, bool enabled = true) {
  juce::PopupMenu::Item it(TR(text));
  it.setID(id);
  it.setTicked(ticked);
  it.setEnabled(enabled);
  it.shortcutKeyDescription = shortcut;
  return it;
}
} // namespace

void MainComponent::showSceneMenu() {
  juce::PopupMenu menu;
  menu.addSectionHeader("Setlist");
  menu.addItem(1, TR_ID("menu:30586687", "Add Song..."));
  menu.addItem(2, TR_ID("menu:78d4bae3", "Save Setlist..."));
  menu.addItem(3, TR_ID("menu:474e9b6d", "Open Setlist..."));
  juce::Component::SafePointer<MainComponent> safeThis(this);
  menu.showMenuAsync(
      juce::PopupMenu::Options().withTargetComponent(&sceneMenuBtn),
      [safeThis](int result) {
        if (safeThis == nullptr)
          return;
        if (result == 1)
          safeThis->assignSongToSetlist();
        if (auto *panel = safeThis->libraryPanel->getSetlistPanel()) {
          if (result == 2)
            panel->chooseSave();
          else if (result == 3)
            panel->chooseLoad();
        }
      });
}

void MainComponent::confirmAndQuit() {
  juce::AlertWindow::showAsync(
      juce::MessageBoxOptions()
          .withIconType(juce::MessageBoxIconType::QuestionIcon)
          .withTitle("Quit Fanfare")
          .withMessage("Quit Fanfare? All plugins will be unloaded.")
          .withButton("Quit")
          .withButton("Cancel"),
      [](int result) {
        if (result == 1)
          juce::JUCEApplication::quit();
      });
}

juce::StringArray MainComponent::getMenuBarNames() {
  return {TR("File"), TR("View"), TR("Rig"), TR("Tools"), TR("Help")};
}

juce::PopupMenu MainComponent::getMenuForIndex(int topLevelMenuIndex,
                                               const juce::String &) {
  juce::PopupMenu m;
  switch (topLevelMenuIndex) {
  case 0: // File
    m.addItem(menuItem(miNewSong, "New song"));
    m.addItem(menuItem(miLoadSong, TR_ID("menu:file_load_song", "Load song..."),
                       "Ctrl+O"));
    m.addItem(menuItem(miSaveSong, TR_ID("menu:file_save_song", "Save song"),
                       "Ctrl+S"));
    m.addItem(menuItem(miSaveSongAs,
                       TR_ID("menu:file_save_song_as", "Save song as..."),
                       "Ctrl+Shift+S"));
    m.addItem(menuItem(miBuildSong, TR_ID("menu:file_build_song",
                                          "Build song from strips...")));
    m.addItem(
        menuItem(miRigDoctor, TR_ID("menu:file_rig_doctor",
                                    "Diagnose & repair song (Rig Doctor)...")));
    m.addSeparator();
    m.addItem(
        menuItem(miLoadMap, TR_ID("menu:file_load_qmap", "Load queue map...")));
    m.addItem(
        menuItem(miSaveMap, TR_ID("menu:file_save_qmap", "Save queue map...")));
    m.addSeparator();
    m.addItem(menuItem(miQuit, TR_ID("menu:file_quit", "Quit Fanfare...")));
    break;
  case 1: { // View
    for (int i = 0; i < Fanfare::ToolRail::kNumContexts; ++i)
      m.addItem(menuItem(miViewContextBase + i,
                         LibraryPanel::contextTitle((LibraryPanel::Context)i),
                         {}, sidebarContext == i));
    m.addSeparator();
    m.addItem(menuItem(
        miCompact,
        TR_ID("menu:view_compact", "Stage compact (collapse muted strips)"), {},
        autoCollapseToggle.getToggleState()));
    m.addItem(menuItem(miLiveMode, "Live mode (hide tool rail + sidebar)",
                       "Ctrl+L", liveMode));
    m.addItem(menuItem(miShowToolRail,
                       TR_ID("menu:view_tool_rail", "Show tool rail"), {},
                       showToolRail && !liveMode));
    {
      juce::PopupMenu topBarMenu;
      topBarMenu.addItem(menuItem(miTopBarSetlist, TR("Setlist"), {},
                                  topBarMode == TopBarMode::Setlist));
      topBarMenu.addItem(menuItem(miTopBarSnapshots, TR("Snapshots"), {},
                                  topBarMode == TopBarMode::Snapshots));
      topBarMenu.addItem(menuItem(miTopBarHidden, TR("Hidden"), {},
                                  topBarMode == TopBarMode::Hidden));
      m.addSubMenu(TR("Top bar"), topBarMenu);
    }
    m.addItem(menuItem(miShowStatusBar,
                       TR_ID("menu:view_status_bar", "Show status bar"), {},
                       showStatusBar));
    m.addItem(menuItem(miShowStageKeyboard,
                       TR_ID("menu:view_stage_kb", "Show stage keyboard"), {},
                       showStageKeyboard));
    m.addItem(
        menuItem(miCleanSlate,
                 TR_ID("menu:view_clean_slate", "Clean slate for this song"),
                 {}, freshBuildToggle.getToggleState()));
    juce::PopupMenu widths;
    for (int i = 0; i < 4; ++i)
      widths.addItem(menuItem(
          miWidthBase + i, kStripWidthNames[i], {},
          std::abs(preferredExpandedWidth - kStripWidthPresets[i]) < 8));
    m.addSubMenu(TR_ID("menu:view_strip_width", "Strip width"), widths);
    juce::PopupMenu themes;
    auto names = ThemeManager::getInstance().getThemeNames();
    for (int i = 0; i < names.size(); ++i)
      themes.addItem(
          menuItem(miThemeBase + i, names[i], {},
                   ThemeManager::getInstance().getCurrentIndex() == i));
    m.addSubMenu(TR_ID("menu:view_theme", "Theme"), themes);
    break;
  }
  case 2: // Rig
    m.addItem(menuItem(miStageSetups,
                       TR_ID("menu:rig_stage_setups", "Stage setups...")));
    {
      juce::PopupMenu setupsMenu;
      const auto allSetups =
          Fanfare::StageSetupManager::getInstance().getAllSetups();
      const auto activeId =
          Fanfare::StageSetupManager::getInstance().getActiveSetupId();
      for (int i = 0; i < (int)allSetups.size() && i < 64; ++i) {
        setupsMenu.addItem(menuItem(miStageSetupSwitchBase + i,
                                    allSetups[(size_t)i].name, {},
                                    allSetups[(size_t)i].id == activeId));
      }
      m.addSubMenu(TR_ID("menu:rig_switch_setup", "Switch stage setup"),
                   setupsMenu);
    }
    m.addSeparator();
    m.addItem(menuItem(
        miAudio, TR_ID("menu:rig_audio_midi", "Audio & MIDI settings...")));
    m.addItem(menuItem(miBus, TR_ID("menu:rig_bus_routing", "Bus routing...")));
    m.addItem(menuItem(miControllerProfile, TR_ID("menu:rig_ctrl_profile",
                                                  "Controller profile...")));
    m.addItem(menuItem(miMidiFeedback,
                       TR_ID("menu:rig_midi_fb", "MIDI controller feedback..."),
                       {}, engine.isMidiFeedbackEnabled()));
    m.addItem(menuItem(miOnLoadMidiOut, TR_ID("menu:rig_onload_midi",
                                              "On-Load MIDI out (song)...")));
    m.addItem(menuItem(miEngine,
                       TR_ID("menu:rig_engine_cpu", "Engine & CPU tuning...")));
    m.addSeparator();
    m.addItem(menuItem(miPluginManager, "Plugin manager..."));
    m.addItem(menuItem(miScan, TR_ID("cfg:scan", "Scan for plugins")));
    m.addItem(menuItem(miResetAudio,
                       TR_ID("menu:rig_reset_audio", "Reset audio driver")));
    m.addSeparator();
    m.addItem(menuItem(miSettings,
                       TR_ID("menu:rig_all_settings", "All settings...")));
    break;
  case 3: // Tools
#ifdef FANFARE_SPARKLE_DEMO
    m.addItem(menuItem(miUpdate, "Check for Test Updates..."));
    m.addSeparator();
#elif defined(FANFARE_SPARKLE_RELEASE)
    m.addItem(menuItem(miUpdate, "Check for Updates..."));
    m.addItem(miUpdateNightlies, "Receive nightly builds", true,
              Fanfare::sparkleNightliesEnabled());
    m.addSeparator();
#endif
    m.addItem(menuItem(miNotepad, TR_ID("menu:gig_notepad", "Gig notepad"),
                       "Ctrl+N"));
    m.addItem(menuItem(miInspector,
                       TR_ID("menu:resource_insp", "Resource inspector")));
    m.addItem(
        menuItem(miSoundLibrary, TR_ID("menu:sound_lib", "Sound library...")));
    m.addItem(
        menuItem(miRigDoctor, TR_ID("menu:rig_doctor",
                                    "Rig doctor (diagnose & repair)...")));
    m.addItem(
        menuItem(miRemote, TR_ID("menu:tablet_remote", "Tablet remote...")));
    m.addItem(menuItem(miIemClick,
                       TR_ID("menu:iem_click", "IEM click / count-in..."), {},
                       engine.getClickTrack().isEnabled()));
    m.addItem(menuItem(miBackupKeyboard,
                       TR_ID("menu:backup_kb", "Backup keyboard remap..."), {},
                       Fanfare::BackupKeyboardMap::getInstance().isEnabled()));
    m.addItem(menuItem(miChecklist, TR_ID("menu:preperf_check",
                                          "Pre-performance checklist...")));
    {
      juce::PopupMenu pcMenu;
      const int pcMode = engine.getProgramChangeMode();
      pcMenu.addItem(menuItem(miPcIgnore, "Ignore All Program Changes (Safe)",
                              {}, pcMode == FanfareEngine::PcIgnoreAll));
      pcMenu.addItem(menuItem(miPcSwitch, "Switch Songs & Scenes (Triggers)",
                              {}, pcMode == FanfareEngine::PcSwitchRig));
      pcMenu.addItem(menuItem(miPcForward, "Forward to Plugins (Patch Change)",
                              {}, pcMode == FanfareEngine::PcForwardToPlugins));
      m.addSubMenu(TR_ID("menu:pc_filter", "Program change filter"), pcMenu);
    }
    m.addItem(menuItem(miViewContextBase + Fanfare::ToolRail::Midi,
                       "MIDI monitor", {},
                       sidebarContext == Fanfare::ToolRail::Midi));
    m.addSeparator();
    m.addItem(menuItem(miSettings, TR_ID("menu:settings", "Settings...")));
    break;
  case 4: // Help
    m.addItem(
        menuItem(miManual, TR_ID("menu:help_manual", "User manual"), "F1"));
    m.addItem(
        menuItem(miStageAssistant, TR_ID("menu:help_genie", "Stage Genie...")));
    m.addItem(
        menuItem(miWelcome, TR_ID("menu:help_welcome", "Welcome screen...")));
    m.addItem(menuItem(miOnboarding,
                       TR_ID("menu:help_wizard", "First-run setup wizard...")));
    if (Fanfare::StarterSetSeeder::hasStarterSet())
      m.addItem(menuItem(miClearStarterSet, TR_ID("menu:help_clear_starter",
                                                  "Clear starter set...")));
    m.addItem(menuItem(miQuickStart,
                       TR_ID("menu:help_quick_start", "Quick start...")));
#ifndef FANFARE_WITH_SPARKLE
    if (latestReleaseUrl.isNotEmpty())
      m.addItem(menuItem(miUpdate, "Get the new release..."));
#endif
    m.addSeparator();
    m.addItem(menuItem(miAbout, TR_ID("menu:help_about", "About Fanfare")));
    break;
  default:
    break;
  }
  return m;
}

void MainComponent::setLiveMode(bool on) {
  if (liveMode == on)
    return;
  liveMode = on;
  if (on) {
    setSidebarContext(-1);
    autoCollapseToggle.setToggleState(true, juce::dontSendNotification);
    updateStripCollapseStates();
    if (Fanfare::AppSettings::getInstance().getBool("showChecklistOnLiveMode",
                                                    true))
      showPrePerformanceChecklist(true);
  }
  resized();
  repaint();
  menuItemsChanged();
}

void MainComponent::loadPanelVisibility() {
  auto &s = Fanfare::AppSettings::getInstance();
  showToolRail = s.getBool("uiShowToolRail", true);
  const auto modeStr = s.getString("uiTopBarMode", "");
  if (modeStr == "snapshots")
    topBarMode = TopBarMode::Snapshots;
  else if (modeStr == "hidden")
    topBarMode = TopBarMode::Hidden;
  else if (modeStr == "setlist")
    topBarMode = TopBarMode::Setlist;
  else
    topBarMode = s.getBool("uiShowSceneBar", true) ? TopBarMode::Setlist
                                                   : TopBarMode::Hidden;
  showSceneBar = (topBarMode != TopBarMode::Hidden);
  showStatusBar = s.getBool("uiShowStatusBar", true);
  showStageKeyboard = s.getBool("uiShowStageKeyboard", true);
}

void MainComponent::savePanelVisibility() {
  auto &s = Fanfare::AppSettings::getInstance();
  s.setBool("uiShowToolRail", showToolRail);
  showSceneBar = (topBarMode != TopBarMode::Hidden);
  s.setBool("uiShowSceneBar", showSceneBar);
  s.setString("uiTopBarMode",
              topBarMode == TopBarMode::Snapshots
                  ? "snapshots"
                  : (topBarMode == TopBarMode::Hidden ? "hidden" : "setlist"));
  s.setBool("uiShowStatusBar", showStatusBar);
  s.setBool("uiShowStageKeyboard", showStageKeyboard);
}

void MainComponent::applyPanelVisibility() {
  savePanelVisibility();
  resized();
  repaint();
  menuItemsChanged();
}

void MainComponent::menuItemSelected(int id, int) {
  auto click = [](juce::Button &b) {
    if (b.onClick)
      b.onClick();
  };
  if (id >= miViewContextBase &&
      id < miViewContextBase + Fanfare::ToolRail::kNumContexts) {
    const int targetCtx = id - miViewContextBase;
    setSidebarContext(sidebarContext == targetCtx ? -1 : targetCtx);
    return;
  }
  if (id >= miWidthBase && id < miWidthBase + 4) {
    stripWidthSlider.setValue(kStripWidthPresets[id - miWidthBase],
                              juce::sendNotificationSync);
    return;
  }
  if (id >= miThemeBase && id < miThemeBase + 32) {
    ThemeManager::getInstance().setCurrentByIndex(id - miThemeBase);
    return;
  }
  switch (id) {
  case miNewSong:
    resetToNewSong();
    break;
  case miLoadSong:
    click(loadBtn);
    break;
  case miSaveSong:
    saveCurrentSong();
    break;
  case miSaveSongAs:
    saveSongAs();
    break;
  case miBuildSong:
    click(setupBuilderBtn);
    break;
  case miLoadMap:
    click(loadSetBtn);
    break;
  case miSaveMap:
    click(saveSetBtn);
    break;
  case miQuit:
    confirmAndQuit();
    break;
  case miCompact:
    autoCollapseToggle.setToggleState(!autoCollapseToggle.getToggleState(),
                                      juce::dontSendNotification);
    click(autoCollapseToggle);
    break;
  case miCleanSlate:
    freshBuildToggle.setToggleState(!freshBuildToggle.getToggleState(),
                                    juce::dontSendNotification);
    click(freshBuildToggle);
    break;
  case miLiveMode:
    setLiveMode(!liveMode);
    break;
  case miShowToolRail:
    showToolRail = !showToolRail;
    applyPanelVisibility();
    break;
  case miShowSceneBar:
    topBarMode = (topBarMode == TopBarMode::Hidden) ? TopBarMode::Setlist
                                                    : TopBarMode::Hidden;
    applyPanelVisibility();
    break;
  case miTopBarSetlist:
    topBarMode = TopBarMode::Setlist;
    applyPanelVisibility();
    break;
  case miTopBarSnapshots:
    topBarMode = TopBarMode::Snapshots;
    refreshTopSnapshotButtons();
    applyPanelVisibility();
    break;
  case miTopBarHidden:
    topBarMode = TopBarMode::Hidden;
    applyPanelVisibility();
    break;
  case miShowStatusBar:
    showStatusBar = !showStatusBar;
    applyPanelVisibility();
    break;
  case miShowStageKeyboard:
    setStageKeyboardVisible(!showStageKeyboard);
    break;
  case miAudio:
    click(audioSettingsBtn);
    break;
  case miBus:
    click(busRoutingBtn);
    break;
  case miControllerProfile:
    Fanfare::showControllerProfileEditor();
    break;
  case miMidiFeedback:
    showMidiFeedbackDialog();
    break;
  case miOnLoadMidiOut:
    Fanfare::showOnLoadMidiDialog(this, engine, -1);
    break;
  case miEngine:
    showEngineTuningModal();
    break;
  case miPluginManager:
    showPluginManagerOverlay();
    break;
  case miScan:
    click(scanButton);
    break;
  case miResetAudio:
    click(resetAudioBtn);
    break;
  case miSettings:
    showConfigOverlay();
    break;
  case miNotepad:
    showGigNotepadWindow();
    break;
  case miInspector:
    showResourceInspectorModal();
    break;
  case miSoundLibrary:
    showSoundLibraryOverlay();
    break;
  case miRigDoctor:
    showRigDoctorModal();
    break;
  case miRemote:
    showWebRemoteDialog();
    break;
  case miIemClick:
    showClickPopover();
    break;
  case miBackupKeyboard:
    showBackupKeyboardDialog();
    break;
  case miStageSetups:
    showStageSetupsDialog();
    break;
  case miChecklist:
    showPrePerformanceChecklist(false);
    break;
  case miPcIgnore:
    engine.setProgramChangeMode(FanfareEngine::PcIgnoreAll);
    saveProgramChangeModePreference();
    break;
  case miPcSwitch:
    engine.setProgramChangeMode(FanfareEngine::PcSwitchRig);
    saveProgramChangeModePreference();
    break;
  case miPcForward:
    engine.setProgramChangeMode(FanfareEngine::PcForwardToPlugins);
    saveProgramChangeModePreference();
    break;
  case miManual:
    Fanfare::openHelpManual("#main-mixer");
    break;
  case miStageAssistant:
    juce::URL("https://openrig-host.github.io/fanfare/help.html")
        .launchInDefaultBrowser();
    break;
  case miWelcome:
    showWelcomeModal();
    break;
  case miOnboarding:
    showOnboardingModal();
    break;
  case miClearStarterSet: {
    juce::Component::SafePointer<MainComponent> safeThis(this);
    juce::AlertWindow::showOkCancelBox(
        juce::MessageBoxIconType::QuestionIcon, "Clear Starter Set",
        "Remove the 3 factory starter songs (Grapevine, Whiter Shade of Pale, "
        "Jump) and Starter Set.set?\n\nYour own saved songs and setlists will "
        "not be touched.",
        "Clear Starter Set", "Cancel", this,
        juce::ModalCallbackFunction::create([safeThis](int res) {
          if (res != 1 || safeThis == nullptr)
            return;
          Fanfare::StarterSetSeeder::clearStarterSet();
          if (safeThis->libraryPanel)
            safeThis->libraryPanel->refreshAll();
        }));
    break;
  }
  case miQuickStart:
    showQuickStartDialog(false);
    break;
  case miUpdate:
#ifdef FANFARE_WITH_SPARKLE
    Fanfare::checkForSparkleUpdate();
#else
    click(updateBadgeBtn);
#endif
    break;
#ifdef FANFARE_SPARKLE_RELEASE
  case miUpdateNightlies:
    Fanfare::setSparkleNightliesEnabled(!Fanfare::sparkleNightliesEnabled());
    break;
#endif
  case miAbout:
    showAboutDialog();
    break;
  default:
    if (id >= miStageSetupSwitchBase && id < miStageSetupSwitchBase + 64) {
      const int idx = id - miStageSetupSwitchBase;
      const auto allSetups =
          Fanfare::StageSetupManager::getInstance().getAllSetups();
      if (idx >= 0 && idx < (int)allSetups.size()) {
        Fanfare::StageSetupManager::getInstance().setActiveSetupById(
            allSetups[(size_t)idx].id);
        applyStageSetup(allSetups[(size_t)idx]);
      }
    }
    break;
  }
}

void MainComponent::showWelcomeModal() {
  Fanfare::StartupWelcomeModal::Actions a;
  a.onNewSong = [this] { resetToNewSong(); };
  a.onOpenSong = [this] {
    if (loadBtn.onClick)
      loadBtn.onClick();
  };
  a.onBuildSong = [this] {
    if (setupBuilderBtn.onClick)
      setupBuilderBtn.onClick();
  };
  a.onScanPlugins = [this] {
    if (scanButton.onClick)
      scanButton.onClick();
  };
  a.onLoadRecentSong = [this](const juce::File &file) {
    loadRigFromFile(file);
  };
  a.onOpenSettings = [this] { showConfigOverlay(); };
  a.onClose = [this] {
    welcomeOverlay.reset();
    resized();
    repaint();
  };

  welcomeOverlay = std::make_unique<Fanfare::StartupWelcomeModal>(
      std::move(a), engine.getNumAvailablePlugins());
  addAndMakeVisible(welcomeOverlay.get());
  welcomeOverlay->setBounds(getLocalBounds());
  welcomeOverlay->toFront(true);
}

void MainComponent::showOnboardingModal() {
  welcomeOverlay.reset();
  Fanfare::OnboardingModal::Actions a;
  a.onScanPlugins = [this] {
    onboardingOverlay.reset();
    if (libraryPanel)
      libraryPanel->refreshAll();
    if (scanButton.onClick)
      scanButton.onClick();
    resized();
    repaint();
  };
  a.onFinish = [this](const juce::File &starterSong, bool showTour) {
    onboardingOverlay.reset();
    if (libraryPanel)
      libraryPanel->refreshAll();
    if (starterSong.existsAsFile())
      loadRigFromFile(starterSong);
    if (showTour)
      showOnboardingTour();
    resized();
    repaint();
  };
  a.onSkip = [this] {
    onboardingOverlay.reset();
    resized();
    repaint();
  };

  onboardingOverlay =
      std::make_unique<Fanfare::OnboardingModal>(deviceManager, std::move(a));
  addAndMakeVisible(onboardingOverlay.get());
  onboardingOverlay->setBounds(getLocalBounds());
  onboardingOverlay->toFront(true);
}

void MainComponent::showOnboardingTour() {
  std::vector<Fanfare::CoachMarkOverlay::Tip> tips;

  // Find the first visible non-Monitor instrument strip (skip index 0 = Monitor
  // In and skip collapsed strips) so spotlights land on a real Strip 1.
  RackSlotComponent *visibleStrip = nullptr;
  const auto viewScreen = rackViewport.getScreenBounds();
  for (int idx = 1; idx < rackSlotComponents.size(); ++idx) {
    auto *r = rackSlotComponents[idx];
    if (r != nullptr && r->isVisible() && !r->getIsCollapsed() &&
        r->getScreenBounds().intersects(viewScreen)) {
      visibleStrip = r;
      break;
    }
  }
  if (visibleStrip == nullptr && rackSlotComponents.size() > 1)
    visibleStrip = rackSlotComponents[1];

  if (visibleStrip != nullptr) {
    auto ioRect = visibleStrip->getAudioIoBounds();
    if (!ioRect.isEmpty()) {
      tips.push_back(
          {getLocalArea(visibleStrip, ioRect), TR("Audio in/out routing"),
           TR("Click IN / OUT at the top of any strip to pick hardware audio "
              "inputs (vocal mic, guitar) and route outputs to FOH, IEM, or "
              "direct hardware outs.")});
    }

    auto layersRect = visibleStrip->getLayersStackBounds();
    if (layersRect.isEmpty())
      layersRect = visibleStrip->getLocalBounds().withHeight(140);
    tips.push_back(
        {getLocalArea(visibleStrip, layersRect),
         TR("Choose or stack sounds here"),
         TR("Click any + Add layer slot on a strip to load Fanfare's built-in "
            "instruments (Quadra, Doo-B Organ, HotelBar EP, Poloshirt FM, "
            "Hairspray) "
            "or your own VST3, VST2, CLAP, LV2 & AU plug-ins.")});

    auto quadraRect = visibleStrip->getQuadraButtonBounds();
    if (!quadraRect.isEmpty()) {
      tips.push_back({getLocalArea(visibleStrip, quadraRect),
                      TR("Quadra 4-Part Workstation"),
                      TR("Click QUADRA to open Fanfare's built-in 4-part "
                         "SoundFont/SFZ workstation "
                         "(pianos, horns, strings, splits & Studio FX). "
                         "Right-click QUADRA anytime "
                         "to bypass or remove it from the strip.")});
    }

    auto dynRect = visibleStrip->getDynButtonBounds();
    if (dynRect.isEmpty())
      dynRect = visibleStrip->getLocalBounds().withTrimmedTop(
          juce::jmax(0, visibleStrip->getHeight() - 140));
    tips.push_back(
        {getLocalArea(visibleStrip, dynRect),
         TR("Strip DSP & effects live here"),
         TR("Click DYN (or the strip ... menu) for the 10-band EQ, compressor, "
            "delay, chorus, reverb, pedalboard, and per-strip CC "
            "assignments.")});

    auto midiRect = visibleStrip->getMidiModifierBounds();
    if (!midiRect.isEmpty()) {
      tips.push_back(
          {getLocalArea(visibleStrip, midiRect),
           TR("MIDI modifiers & transpose"),
           TR("Click MIDI on any strip for transpose, velocity curves, "
              "arpeggiator, and octave harmonizer.")});
    }

    auto smpRect = visibleStrip->getSamplerButtonBounds();
    if (!smpRect.isEmpty()) {
      tips.push_back(
          {getLocalArea(visibleStrip, smpRect), TR("One-shot sample player"),
           TR("Click SMP on any strip to trigger 8-pad WAV one-shots, backing "
              "stems, or sound effects with sample-accurate trim.")});
    }

    auto mp3Rect = visibleStrip->getMp3ButtonBounds();
    if (!mp3Rect.isEmpty()) {
      tips.push_back(
          {getLocalArea(visibleStrip, mp3Rect),
           TR("Dual-deck MP3 break music player"),
           TR("Click MP3 on a strip to load playlists, cue trim, BPM-sync "
              "crossfades, and control break music right from the console.")});
    }
  }

  if (libraryPanel != nullptr && libraryPanel->isVisible()) {
    tips.push_back(
        {getLocalArea(libraryPanel.get(), libraryPanel->getLocalBounds()),
         TR("Here's where your song setups live"),
         TR("Double-click any song in your library to load it, organize "
            "folders, "
            "or drag songs into a setlist.")});
  }

  const auto remoteRect = toolRail.getItemBounds(Fanfare::ToolRail::Remote);
  if (!remoteRect.isEmpty()) {
    tips.push_back(
        {getLocalArea(&toolRail, remoteRect),
         TR("Tablet Stage HUD & Remote Control"),
         TR("Click the Wi-Fi icon to start Fanfare's web remote so any phone "
            "or "
            "tablet can switch songs, ride faders, and control break music.")});
  }

  const auto topChainBounds = !sceneRowBounds.isEmpty()
                                  ? sceneRowBounds
                                  : prevSetlistBtn.getBounds()
                                        .getUnion(setupNameLabel.getBounds())
                                        .getUnion(nextSetlistBtn.getBounds())
                                        .getUnion(nextUpLabel.getBounds());
  if (!topChainBounds.isEmpty()) {
    tips.push_back(
        {topChainBounds, TR("Your live setlist & scene chain"),
         TR("Step through your show in order here. Fanfare automatically "
            "preloads the next setup in the background while you're playing "
            "the "
            "current one.")});
  }

  if (tips.empty())
    return;
  tips.push_back(
      {{},
       TR("Go do awesome stuff with Fanfare!"),
       TR("Always free, and worth every penny :)\n\nGot a suggestion? Hit "
          "\"About\" in the Help menu and drop a line."),
       logoComponent.getImage()});
  coachMarkOverlay =
      std::make_unique<Fanfare::CoachMarkOverlay>(std::move(tips), [this] {
        coachMarkOverlay.reset();
        resized();
        repaint();
      });
  addAndMakeVisible(coachMarkOverlay.get());
  coachMarkOverlay->setBounds(getLocalBounds());
  coachMarkOverlay->toFront(true);
}

void MainComponent::showPluginManagerOverlay() {
  pluginPickerOverlay.reset();
  pluginManagerOverlay = std::make_unique<Fanfare::PluginManagerOverlay>(
      engine,
      [this](bool quickScan) {
        scanButton.setButtonText(TR_ID("button:858d30cc", "SCANNING..."));
        scanButton.setEnabled(false);
        engine.scanForPlugins(quickScan);
      },
      [this] {
        pluginManagerOverlay.reset();
        resized();
        repaint();
      });
  addAndMakeVisible(pluginManagerOverlay.get());
  pluginManagerOverlay->setBounds(getLocalBounds());
  pluginManagerOverlay->toFront(true);
}

// Sound Library: the browser owns catalog, transfer and extraction; loading a
// cached patch is the one thing it cannot do itself, so it hands the patch back
// here and Fanfare parks it on the first free sampler pad of the rack.
std::function<juce::String(const Fanfare::SoundInstrument &,
                           const Fanfare::SoundLibraryPatch &)>
MainComponent::makeSoundLibraryLoadHandler() {
  return [this](const Fanfare::SoundInstrument &inst,
                const Fanfare::SoundLibraryPatch &patch) -> juce::String {
    // SoundFont banks (including compiled Roland S-Series SF2 patches) play
    // through the built-in SoundFont chain slot (SoundFontEngine / tsf.h);
    // the sampler pads remain as fallback for legacy WAV patches.
    if (inst.isSoundFont() || patch.file.hasFileExtension(".sf2") ||
        patch.file.hasFileExtension(".sfz")) {
      int targetSlot = -1;
      int targetChain = -1;
      for (int s = 0; s < engine.getNumSlots() && targetChain < 0; ++s) {
        auto *slot = engine.getSlot(s);
        if (slot == nullptr)
          continue;
        // A strip already playing this exact bank AND preset is reused; a
        // different preset of the same bank layers into a free chain slot.
        for (int c = 0; c < RackSlot::kMaxChainSlots; ++c)
          if (slot->isChainSlotSoundFont(c) &&
              slot->getSoundFont(c).loadedFile() == patch.file &&
              slot->getSoundFont(c).bank.load() == inst.bankIndex &&
              slot->getSoundFont(c).preset.load() == inst.presetIndex) {
            targetSlot = s;
            targetChain = c;
            break;
          }
      }
      for (int s = 0; s < engine.getNumSlots() && targetChain < 0; ++s) {
        auto *slot = engine.getSlot(s);
        if (slot == nullptr)
          continue;
        for (int c = 0; c < RackSlot::kMaxChainSlots; ++c) {
          if (!slot->getPluginInstance(c) && !slot->isChainSlotMidiOut(c) &&
              !slot->isChainSlotSynth(c) && !slot->isChainSlotFm(c) &&
              !slot->isChainSlotB3(c) && !slot->isChainSlotEp(c) &&
              !slot->isChainSlotSoundFont(c) &&
              !slot->isChainSlotPedalboard(c)) {
            targetSlot = s;
            targetChain = c;
            break;
          }
        }
      }
      if (targetChain < 0) {
        // No free chain slot: replace a chain already holding this bank (a
        // different preset) before stomping unrelated content.
        for (int s = 0; s < engine.getNumSlots() && targetChain < 0; ++s) {
          auto *slot = engine.getSlot(s);
          if (slot == nullptr)
            continue;
          for (int c = 0; c < RackSlot::kMaxChainSlots; ++c)
            if (slot->isChainSlotSoundFont(c) &&
                slot->getSoundFont(c).loadedFile() == patch.file) {
              targetSlot = s;
              targetChain = c;
              break;
            }
        }
      }
      if (targetChain < 0) {
        targetSlot = 0;
        targetChain = 0;
      }
      auto *slot = engine.getSlot(targetSlot);
      if (slot == nullptr)
        return {};

      // Heap-allocated: juce::var takes ownership of DynamicObject pointers.
      auto *sfState = new juce::DynamicObject();
      sfState->setProperty("path", patch.file.getFullPathName());
      sfState->setProperty("bank", inst.bankIndex);
      sfState->setProperty("preset", inst.presetIndex);
      slot->setChainSlotSoundFont(targetChain, true, juce::var(sfState));
      slot->getSoundFont(targetChain).resetMacrosToDefault();
      auto &strip = slot->getStrip();
      strip.irEnabled.store(false, std::memory_order_relaxed);
      strip.reverbEnabled.store(false, std::memory_order_relaxed);
      strip.chorusEnabled.store(false, std::memory_order_relaxed);
      slot->refreshAutoNameIfSoleInstrument();
      return "Loaded " + patch.displayName + " into " +
             Fanfare::mixerStripPositionLabel(targetSlot) + " / CHAIN " +
             juce::String(targetChain + 1);
    }

    int targetSlot = -1;
    int targetPad = -1;
    for (int s = 0; s < engine.getNumSlots() && targetPad < 0; ++s) {
      auto *slot = engine.getSlot(s);
      if (slot == nullptr)
        continue;
      for (int pad = 0; pad < 8; ++pad) {
        if (slot->getSampler().getSlotConfig(pad).wavPath.isEmpty()) {
          targetSlot = s;
          targetPad = pad;
          break;
        }
      }
    }
    if (targetPad < 0) {
      // Every pad is taken: reuse the first one rather than failing.
      targetSlot = 0;
      targetPad = 0;
    }

    auto *slot = engine.getSlot(targetSlot);
    if (slot == nullptr)
      return {};

    auto cfg = slot->getSampler().getSlotConfig(targetPad);
    cfg.wavPath = patch.file.getFullPathName();
    cfg.rootNote = juce::jlimit(0, 127, patch.rootNote);
    cfg.keyLow = 0;
    cfg.keyHigh = 127;
    cfg.isLooping = patch.hasLoop;
    cfg.startRatio = 0.0f;
    cfg.endRatio = 1.0f;
    cfg.volume = 1.0f;
    slot->getSampler().setSlotConfig(targetPad, cfg);
    slot->getSampler().enabled.store(true);
    Fanfare::applyCategoryFxRecipe(*slot, inst.category);

    return "Loaded " + patch.displayName + " into " +
           Fanfare::mixerStripPositionLabel(targetSlot) + " / Pad " +
           juce::String(targetPad + 1);
  };
}

void MainComponent::showSoundLibraryCloudWindow() {
  if (soundLibraryCloudWindow != nullptr) {
    soundLibraryCloudWindow->refreshCatalog();
    soundLibraryCloudWindow->toFront(true);
    return;
  }

  Fanfare::SoundLibraryBrowser::Actions cloudActions;
  cloudActions.onLoadPatch = makeSoundLibraryLoadHandler();
  soundLibraryCloudWindow = std::make_unique<Fanfare::SoundLibraryCloudWindow>(
      std::move(cloudActions), [this] {
        soundLibraryCloudWindow.reset();
        if (soundLibraryOverlay != nullptr)
          soundLibraryOverlay->refreshLibrary();
        if (soundFontOverlay != nullptr)
          soundFontOverlay->refreshEmbeddedLibrary();
      });
}

void MainComponent::showSoundLibraryOverlay() {
  if (soundFontOverlay != nullptr) {
    soundFontOverlay->refreshEmbeddedLibrary();
    soundFontOverlay->toFront(true);
    return;
  }

  // Prefer opening the unified Player + Full Library inside an existing
  // SoundFont slot (or the first free chain slot) so library browsing and
  // synth shaping live in one unified workspace.
  RackSlot *targetSlotPtr = nullptr;
  int targetChain = -1;
  for (int s = 0; s < engine.getNumSlots() && targetChain < 0; ++s) {
    if (auto *slot = engine.getSlot(s)) {
      for (int c = 0; c < RackSlot::kMaxChainSlots; ++c) {
        if (slot->isChainSlotSoundFont(c)) {
          targetSlotPtr = slot;
          targetChain = c;
          break;
        }
      }
    }
  }
  if (targetChain < 0) {
    for (int s = 0; s < engine.getNumSlots() && targetChain < 0; ++s) {
      if (auto *slot = engine.getSlot(s)) {
        for (int c = 0; c < RackSlot::kMaxChainSlots; ++c) {
          if (!slot->getPluginInstance(c) && !slot->isChainSlotMidiOut(c) &&
              !slot->isChainSlotSynth(c) && !slot->isChainSlotFm(c) &&
              !slot->isChainSlotB3(c) && !slot->isChainSlotEp(c) &&
              !slot->isChainSlotSoundFont(c) &&
              !slot->isChainSlotPedalboard(c)) {
            slot->setChainSlotSoundFont(c, true);
            slot->refreshAutoNameIfSoleInstrument();
            targetSlotPtr = slot;
            targetChain = c;
            break;
          }
        }
      }
    }
  }

  if (targetSlotPtr != nullptr && targetChain >= 0) {
    closeFloatingWindowFor(soundFontOverlay.get());
    soundFontOverlay.reset(new SoundFontComponent(
        *targetSlotPtr,
        [this] {
          closeFloatingWindowFor(soundFontOverlay.get());
          soundFontOverlay.reset();
          resized();
        },
        targetChain));
    addAndMakeVisible(soundFontOverlay.get());
    wirePopOutButton("Quadra - " + targetSlotPtr->getName(), soundFontOverlay);
    soundFontOverlay->setLibraryCallbacks(
        [this] {
          if (soundFontOverlay != nullptr)
            soundFontOverlay->refreshEmbeddedLibrary();
        },
        [this] { showSoundLibraryCloudWindow(); });
    soundFontOverlay->updateForHostBounds(getLocalBounds());
    soundFontOverlay->toFront(true);
    return;
  }

  if (!soundLibraryOverlay) {
    Fanfare::SoundLibraryBrowser::Actions a;

    a.onClose = [this] {
      soundLibraryOverlay.reset();
      resized();
      repaint();
    };

    a.onOpenCloudCatalog = [this] { showSoundLibraryCloudWindow(); };
    a.onLoadPatch = makeSoundLibraryLoadHandler();
    a.onLoadUserPatch =
        [this](const Fanfare::UserSoundPatch &up) -> juce::String {
      const juce::File sf2File(up.sf2Path);
      if (!sf2File.existsAsFile())
        return {};
      int targetSlot = 0;
      int targetChain = 0;
      bool found = false;
      for (int s = 0; s < engine.getNumSlots() && !found; ++s) {
        if (auto *slot = engine.getSlot(s)) {
          for (int c = 0; c < RackSlot::kMaxChainSlots; ++c) {
            if (slot->isChainSlotSoundFont(c)) {
              targetSlot = s;
              targetChain = c;
              found = true;
              break;
            }
          }
        }
      }
      auto *slot = engine.getSlot(targetSlot);
      if (slot == nullptr)
        return {};
      auto *sfState = new juce::DynamicObject();
      sfState->setProperty("path", sf2File.getFullPathName());
      sfState->setProperty("bank", up.bank);
      sfState->setProperty("preset", up.preset);
      sfState->setProperty("attack", up.attack);
      sfState->setProperty("decay", up.decay);
      sfState->setProperty("sustain", up.sustain);
      sfState->setProperty("release", up.release);
      sfState->setProperty("cutoff", up.cutoff);
      sfState->setProperty("resonance", up.resonance);
      sfState->setProperty("chorusMix", up.chorusMix);
      sfState->setProperty("reverbMix", up.reverbMix);
      sfState->setProperty("reverbSize", up.reverbSize);
      sfState->setProperty("tuning", up.tuning);
      sfState->setProperty("gain", up.gain);
      slot->setChainSlotSoundFont(targetChain, true, juce::var(sfState));
      auto &strip = slot->getStrip();
      strip.irEnabled.store(false, std::memory_order_relaxed);
      strip.reverbEnabled.store(false, std::memory_order_relaxed);
      strip.chorusEnabled.store(false, std::memory_order_relaxed);
      slot->refreshAutoNameIfSoleInstrument();
      return "Loaded " + up.name + " into " +
             Fanfare::mixerStripPositionLabel(targetSlot) + " / CHAIN " +
             juce::String(targetChain + 1);
    };

    soundLibraryOverlay = std::make_unique<Fanfare::SoundLibraryBrowser>(
        std::move(a), Fanfare::SoundLibraryBrowser::Mode::LocalLibrary);
    addAndMakeVisible(soundLibraryOverlay.get());
  } else {
    soundLibraryOverlay->refreshLibrary();
  }

  soundLibraryOverlay->setBounds(getLocalBounds());
  soundLibraryOverlay->toFront(true);
  soundLibraryOverlay->grabKeyboardFocus();
}

void MainComponent::showClickPopover() {
  struct ClickPopoverComp : public juce::Component, private juce::Timer {
    Fanfare::IemClickTrack &clk;
    juce::Label titleLbl{"",
                         TR_ID("v21:click_title", "IEM-ONLY CLICK / COUNT-IN")};
    juce::Label clockStatusLbl{"", TR_ID("v21:clk_int", "INT MASTER")};
    juce::Label bpmLbl{"", "BPM"};
    juce::Slider bpmSlider;
    juce::TextButton tapBtn{"TAP"};
    juce::TextButton syncBeat1Btn{TR_ID("v21:sync_1", "SYNC 1")};
    juce::Label sigLbl{"", "TIME SIG"};
    juce::ComboBox sigCombo;
    juce::Label modeLbl{"", "MODE"};
    juce::ComboBox modeCombo;
    juce::Label lvlLbl{"", "IEM LEVEL"};
    juce::Slider lvlSlider;
    juce::Label clickOutLbl{"", TR_ID("v21:click_out", "CLICK OUT")};
    juce::TextButton clickOutBtn{
        TR_ID("v21:click_out_iem", "IEM Bus (Default)")};
    juce::Label toneLbl{"", TR_ID("v21:click_tone", "TONE")};
    juce::ComboBox toneCombo;
    juce::Label midiLbl{"", "MIDI"};
    juce::Label midiBindingLbl{"", "Not set"};
    juce::TextButton midiLearnBtn{"Learn"};
    juce::TextButton midiClearBtn{"Clear"};
    juce::Label midiModeLbl{"", "MIDI ACTION"};
    juce::ComboBox midiModeCombo;
    juce::TextButton startStopBtn{TR_ID("v21:start_click", "START CLICK")};
    juce::TextButton transportBtn{TR_ID("v21:run_clock", "RUN CLOCK")};
    juce::ToggleButton clockInToggle{TR_ID("v21:ext_clock_in", "Ext Clock In")};
    juce::ComboBox clockInDevCombo;
    juce::ToggleButton clockOutToggle{
        TR_ID("v21:midi_clock_out", "MIDI Clock Out")};
    juce::TextButton clockOutDevBtn{TR_ID("v21:outputs_none", "Outputs: None")};
    juce::ToggleButton sendTransportToggle{
        TR_ID("v21:send_transport", "Send Start/Stop (0xFA/0xFC)")};
    juce::Label clockOffsetLbl{"", TR_ID("v21:clock_offset", "CLOCK OFFSET")};
    juce::Slider clockOffsetSlider;
    FanfareEngine &eng;
    std::function<void()> onClockPrefsChanged;
    bool learningMidi = false;
    unsigned midiLearnAttempt = 0;

    void showQuickMidiTriggerMenu(juce::Component *anchor, const char *key,
                                  const juce::String &label) {
      auto &trigs = SetupMidiTriggers::getInstance();
      const auto existing = trigs.getTrigger(key);
      juce::PopupMenu menu;
      if (existing.number >= 0)
        menu.addItem(-1, "Assigned: " + existing.toString(), false, false);
      menu.addItem(1, "Learn MIDI CC for " + label + "...");
      menu.addItem(2, "Clear MIDI Binding", existing.number >= 0);
      juce::Component::SafePointer<ClickPopoverComp> safeThis(this);
      menu.showMenuAsync(
          juce::PopupMenu::Options{}.withTargetComponent(anchor),
          [safeThis, key, label](int choice) {
            if (safeThis == nullptr || choice <= 0)
              return;
            if (choice == 2) {
              SetupMidiTriggers::getInstance().clearTrigger(key);
              return;
            }
            if (choice == 1) {
              Fanfare::MidiLearnBus::Target target;
              target.label = label;
              target.targetId = key;
              target.minimumValue = SetupMidiTriggers::kCcPressValue;
              Fanfare::MidiLearnBus::getInstance().arm(
                  std::move(target), safeThis.getComponent(),
                  [key](int cc, int channel) {
                    SetupMidiTrigger t;
                    t.isProgramChange = false;
                    t.number = cc;
                    t.channel = channel;
                    SetupMidiTriggers::getInstance().setTrigger(key, t);
                  });
            }
          });
    }

    struct RightClickButton : public juce::TextButton {
      using juce::TextButton::TextButton;
      std::function<void()> onRightClick;
      void mouseUp(const juce::MouseEvent &e) override {
        if (e.mods.isPopupMenu() && onRightClick) {
          onRightClick();
          return;
        }
        juce::TextButton::mouseUp(e);
      }
    };
    RightClickButton tapBtnRc{"TAP"};
    RightClickButton syncBeat1BtnRc{TR_ID("v21:sync_1", "SYNC 1")};

    ClickPopoverComp(Fanfare::IemClickTrack &c, FanfareEngine &e,
                     std::function<void()> onSaveClockPrefs)
        : clk(c), eng(e), onClockPrefsChanged(std::move(onSaveClockPrefs)) {
      titleLbl.setFont(BoutiqueLookAndFeel::condensedFont(13.0f, 0.06f));
      titleLbl.setColour(juce::Label::textColourId,
                         ThemeManager::get(Theme::Role::iem));
      addAndMakeVisible(titleLbl);

      clockStatusLbl.setFont(BoutiqueLookAndFeel::monoFont(10.5f, true));
      clockStatusLbl.setJustificationType(juce::Justification::centredRight);
      addAndMakeVisible(clockStatusLbl);

      bpmLbl.setFont(BoutiqueLookAndFeel::condensedFont(11.0f, 0.04f));
      addAndMakeVisible(bpmLbl);
      bpmSlider.setRange(30.0, 260.0, 1.0);
      bpmSlider.setValue(eng.getSongClickBpm(), juce::dontSendNotification);
      bpmSlider.setTooltip(TR_ID(
          "tooltip:5ed59814",
          "Song tempo. External MIDI clock can override the live tempo."));
      bpmSlider.setSliderStyle(juce::Slider::LinearHorizontal);
      bpmSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 48, 22);
      bpmSlider.onValueChange = [this] {
        eng.setSongClickBpm(bpmSlider.getValue());
      };
      addAndMakeVisible(bpmSlider);

      Fanfare::setButtonRole(tapBtnRc, Fanfare::ButtonRole::Standard);
      tapBtnRc.setTooltip("Tap tempo (4-tap rolling average). Right-click to "
                          "MIDI-learn a tap pedal.");
      tapBtnRc.onClick = [this] {
        const double nowMs = juce::Time::getMillisecondCounterHiRes();
        if (auto tapped = eng.registerTapTempo(nowMs))
          bpmSlider.setValue(std::round(*tapped), juce::dontSendNotification);
      };
      tapBtnRc.onRightClick = [this] {
        showQuickMidiTriggerMenu(&tapBtnRc, SetupMidiTriggers::kTapTempoKey,
                                 "Tap Tempo");
      };
      addAndMakeVisible(tapBtnRc);

      Fanfare::setButtonRole(syncBeat1BtnRc, Fanfare::ButtonRole::Subtle);
      syncBeat1BtnRc.setTooltip("Resync PlayHead, IEM Click, and Clock Out to "
                                "Beat 1. Right-click to MIDI-learn.");
      syncBeat1BtnRc.onClick = [this] { eng.resyncBeat1(); };
      syncBeat1BtnRc.onRightClick = [this] {
        showQuickMidiTriggerMenu(
            &syncBeat1BtnRc, SetupMidiTriggers::kSyncBeat1Key, "Sync Beat 1");
      };
      addAndMakeVisible(syncBeat1BtnRc);

      sigLbl.setFont(BoutiqueLookAndFeel::condensedFont(11.0f, 0.04f));
      addAndMakeVisible(sigLbl);
      sigCombo.addItem(TR_ID("menu:b0d389cd", "4/4"), 4);
      sigCombo.addItem(TR_ID("menu:26b0925e", "3/4"), 3);
      sigCombo.addItem(TR_ID("menu:8886291b", "6/8"), 6);
      sigCombo.addItem(TR_ID("menu:9c16e686", "2/4"), 2);
      sigCombo.addItem(TR_ID("menu:28ef90fc", "1/1 (no accent)"), 1);
      sigCombo.setSelectedId(clk.getBeatsPerBar(), juce::dontSendNotification);
      sigCombo.onChange = [this] {
        const int beats = sigCombo.getSelectedId();
        eng.setSongTimeSignature(beats, beats == 6 ? 8 : 4);
      };
      addAndMakeVisible(sigCombo);

      modeLbl.setFont(BoutiqueLookAndFeel::condensedFont(11.0f, 0.04f));
      addAndMakeVisible(modeLbl);
      modeCombo.addItem(TR_ID("menu:234d8124", "Continuous"), 1);
      modeCombo.addItem(TR_ID("menu:22180141", "1-Bar Count-In"), 2);
      modeCombo.addItem(TR_ID("menu:1993cf53", "2-Bar Count-In"), 3);
      modeCombo.setSelectedId(clk.getMode() + 1, juce::dontSendNotification);
      modeCombo.onChange = [this] {
        clk.setMode(modeCombo.getSelectedId() - 1);
      };
      addAndMakeVisible(modeCombo);

      lvlLbl.setFont(BoutiqueLookAndFeel::condensedFont(11.0f, 0.04f));
      addAndMakeVisible(lvlLbl);
      lvlSlider.setRange(0.0, 1.0, 0.01);
      lvlSlider.setValue(clk.getLevel(), juce::dontSendNotification);
      lvlSlider.setSliderStyle(juce::Slider::LinearHorizontal);
      lvlSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 48, 22);
      lvlSlider.onValueChange = [this] {
        clk.setLevel((float)lvlSlider.getValue());
      };
      addAndMakeVisible(lvlSlider);

      clickOutLbl.setFont(BoutiqueLookAndFeel::condensedFont(11.0f, 0.04f));
      addAndMakeVisible(clickOutLbl);
      Fanfare::setButtonRole(clickOutBtn, Fanfare::ButtonRole::Standard);
      clickOutBtn.setTooltip(
          "Check any combination of hardware outputs (e.g. Out 3, 4, 8) to "
          "receive the click, or use IEM Bus.");
      clickOutBtn.onClick = [this] {
        const uint64_t mask = eng.getClickOutputMask();
        const int maxCh = juce::jlimit(
            16, 32, juce::jmax(16, eng.getActiveHardwareOutputChannels()));
        juce::PopupMenu menu;
        menu.addItem(1, TR_ID("v21:click_out_iem", "IEM Bus (Default)"), true,
                     mask == 0);
        menu.addSeparator();
        for (int ch = 0; ch < maxCh; ++ch) {
          const bool ticked = (mask & (uint64_t(1) << ch)) != 0;
          menu.addItem(100 + ch, "Out " + juce::String(ch + 1), true, ticked);
        }
        menu.addSeparator();
        menu.addItem(999,
                     TR_ID("v21:click_out_clear", "Clear All (Use IEM Bus)"),
                     mask != 0, false);

        juce::Component::SafePointer<ClickPopoverComp> safeThis(this);
        menu.showMenuAsync(
            juce::PopupMenu::Options{}.withTargetComponent(&clickOutBtn),
            [safeThis](int choice) {
              if (safeThis == nullptr || choice <= 0)
                return;
              if (choice == 1 || choice == 999)
                safeThis->eng.setClickOutputMask(0);
              else if (choice >= 100 && choice < 164)
                safeThis->eng.toggleClickOutputChannel(choice - 100);
              safeThis->syncClickOutLabel();
              if (safeThis->onClockPrefsChanged)
                safeThis->onClockPrefsChanged();
            });
      };
      addAndMakeVisible(clickOutBtn);
      syncClickOutLabel();

      toneLbl.setFont(BoutiqueLookAndFeel::condensedFont(11.0f, 0.04f));
      addAndMakeVisible(toneLbl);
      toneCombo.addItem(TR_ID("v21:tone_woodblock", "Woodblock"), 1);
      toneCombo.addItem(TR_ID("v21:tone_rimshot", "Rimshot / Stick"), 2);
      toneCombo.addItem(TR_ID("v21:tone_cowbell", "Cowbell"), 3);
      toneCombo.addItem(TR_ID("v21:tone_beep", "Beep (Digital)"), 4);
      toneCombo.addItem(TR_ID("v21:tone_soft", "Soft Pulse"), 5);
      toneCombo.setSelectedId(clk.getSound() + 1, juce::dontSendNotification);
      toneCombo.onChange = [this] {
        clk.setSound(toneCombo.getSelectedId() - 1);
        if (onClockPrefsChanged)
          onClockPrefsChanged();
      };
      addAndMakeVisible(toneCombo);

      midiLbl.setFont(BoutiqueLookAndFeel::condensedFont(11.0f, 0.04f));
      addAndMakeVisible(midiLbl);
      midiBindingLbl.setFont(BoutiqueLookAndFeel::monoFont(11.0f));
      midiBindingLbl.setColour(juce::Label::textColourId,
                               ThemeManager::get(Theme::Role::textDim));
      addAndMakeVisible(midiBindingLbl);

      auto &triggers = SetupMidiTriggers::getInstance();
      midiModeLbl.setFont(BoutiqueLookAndFeel::condensedFont(11.0f, 0.04f));
      addAndMakeVisible(midiModeLbl);
      midiModeCombo.addItem(TR_ID("menu:47b811db", "Toggle on press"), 1);
      midiModeCombo.addItem(TR_ID("menu:21cc635f", "Follow CC (on/off)"), 2);
      midiModeCombo.setSelectedId(
          triggers.getTrigger(SetupMidiTriggers::kClickToggleKey).followCcValue
              ? 2
              : 1,
          juce::dontSendNotification);
      midiModeCombo.setTooltip(
          "Follow CC turns on at 64 and off at 48 or below. Toggle on press "
          "flips the click on each new press.");
      midiModeCombo.onChange = [this] {
        auto &bindings = SetupMidiTriggers::getInstance();
        auto binding = bindings.getTrigger(SetupMidiTriggers::kClickToggleKey);
        if (binding.number >= 0) {
          binding.followCcValue = midiModeCombo.getSelectedId() == 2;
          bindings.setTrigger(SetupMidiTriggers::kClickToggleKey, binding);
        }
      };
      addAndMakeVisible(midiModeCombo);

      Fanfare::setButtonRole(midiLearnBtn, Fanfare::ButtonRole::Standard);
      midiLearnBtn.setTooltip("Press a button or raise a slider past halfway "
                              "to learn its MIDI CC.");
      midiLearnBtn.onClick = [this] {
        if (learningMidi) {
          Fanfare::MidiLearnBus::getInstance().disarmIfOwner(this);
          learningMidi = false;
          syncMidiBinding();
          return;
        }
        learningMidi = true;
        const auto attempt = ++midiLearnAttempt;
        midiLearnBtn.setButtonText(TR_ID("button:9a92ece6", "Press/raise"));
        Fanfare::setButtonRole(midiLearnBtn, Fanfare::ButtonRole::Primary);
        juce::Component::SafePointer<ClickPopoverComp> safeThis(this);
        Fanfare::MidiLearnBus::Target target;
        target.label = "IEM Click Start/Stop";
        target.targetId = SetupMidiTriggers::kClickToggleKey;
        target.minimumValue = SetupMidiTriggers::kCcPressValue;
        Fanfare::MidiLearnBus::getInstance().arm(
            std::move(target), this, [safeThis, attempt](int cc, int channel) {
              if (safeThis == nullptr || !safeThis->learningMidi ||
                  safeThis->midiLearnAttempt != attempt)
                return;
              SetupMidiTrigger t;
              t.isProgramChange = false;
              t.number = cc;
              t.channel = channel;
              t.followCcValue = safeThis->midiModeCombo.getSelectedId() == 2;
              SetupMidiTriggers::getInstance().setTrigger(
                  SetupMidiTriggers::kClickToggleKey, t);
              safeThis->learningMidi = false;
              safeThis->syncMidiBinding();
            });
      };
      addAndMakeVisible(midiLearnBtn);

      Fanfare::setButtonRole(midiClearBtn, Fanfare::ButtonRole::Subtle);
      midiClearBtn.onClick = [this] {
        Fanfare::MidiLearnBus::getInstance().disarmIfOwner(this);
        learningMidi = false;
        SetupMidiTriggers::getInstance().clearTrigger(
            SetupMidiTriggers::kClickToggleKey);
        syncMidiBinding();
      };
      addAndMakeVisible(midiClearBtn);
      syncMidiBinding();

      syncButton();
      startStopBtn.onClick = [this] {
        clk.setEnabled(!clk.isEnabled());
        syncButton();
      };
      addAndMakeVisible(startStopBtn);

      transportBtn.setTooltip("Start or stop Host PlayHead and MIDI Clock "
                              "transport (0xFA / 0xFC).");
      transportBtn.onClick = [this] {
        eng.setPlayHeadPlaying(!eng.isPlayHeadPlaying());
        syncButton();
      };
      addAndMakeVisible(transportBtn);

      clockInToggle.setToggleState(eng.isMidiClockInEnabled(),
                                   juce::dontSendNotification);
      clockInToggle.onClick = [this] {
        eng.setMidiClockInEnabled(clockInToggle.getToggleState());
        if (onClockPrefsChanged)
          onClockPrefsChanged();
      };
      addAndMakeVisible(clockInToggle);

      clockInDevCombo.addItem(TR_ID("v21:any_midi_in", "Any MIDI Input"), 1);
      const auto midiIns = juce::MidiInput::getAvailableDevices();
      int selInId = 1;
      const auto curInDev = eng.getMidiClockInDeviceName();
      for (int i = 0; i < midiIns.size(); ++i) {
        clockInDevCombo.addItem(midiIns[i].name, i + 2);
        if (curInDev.isNotEmpty() && midiIns[i].name.equalsIgnoreCase(curInDev))
          selInId = i + 2;
      }
      clockInDevCombo.setSelectedId(selInId, juce::dontSendNotification);
      clockInDevCombo.onChange = [this, midiIns] {
        const int idx = clockInDevCombo.getSelectedId() - 2;
        if (idx >= 0 && idx < midiIns.size())
          eng.setMidiClockInDeviceName(midiIns[idx].name);
        else
          eng.setMidiClockInDeviceName("");
        if (onClockPrefsChanged)
          onClockPrefsChanged();
      };
      addAndMakeVisible(clockInDevCombo);

      clockOutToggle.setToggleState(eng.isMidiClockOutEnabled(),
                                    juce::dontSendNotification);
      clockOutToggle.onClick = [this] {
        eng.setMidiClockOutEnabled(clockOutToggle.getToggleState());
        if (onClockPrefsChanged)
          onClockPrefsChanged();
      };
      addAndMakeVisible(clockOutToggle);

      Fanfare::setButtonRole(clockOutDevBtn, Fanfare::ButtonRole::Standard);
      clockOutDevBtn.setTooltip(
          "Select one or more MIDI outputs to receive 24 PPQN MIDI Clock.");
      clockOutDevBtn.onClick = [this] {
        const auto outs = eng.getAvailableMidiOutputs();
        const auto selected = eng.getMidiClockOutDeviceIds();
        juce::PopupMenu menu;
        if (outs.isEmpty()) {
          menu.addItem(-1, "(No MIDI outputs found)", false, false);
        } else {
          for (int i = 0; i < outs.size(); ++i) {
            const bool isTicked = selected.contains(outs[i].second);
            menu.addItem(i + 1, outs[i].first, true, isTicked);
          }
          menu.addSeparator();
          menu.addItem(999, TR_ID("v21:clear_all_outputs", "Clear All Outputs"),
                       !selected.isEmpty(), false);
        }
        juce::Component::SafePointer<ClickPopoverComp> safeThis(this);
        menu.showMenuAsync(
            juce::PopupMenu::Options{}.withTargetComponent(&clockOutDevBtn),
            [safeThis, outs](int choice) {
              if (safeThis == nullptr || choice <= 0)
                return;
              if (choice == 999) {
                safeThis->eng.setMidiClockOutDevices({});
              } else if (choice - 1 < outs.size()) {
                safeThis->eng.toggleMidiClockOutDevice(outs[choice - 1].second);
              }
              safeThis->syncClockOutLabel();
              if (safeThis->onClockPrefsChanged)
                safeThis->onClockPrefsChanged();
            });
      };
      addAndMakeVisible(clockOutDevBtn);
      syncClockOutLabel();

      sendTransportToggle.setToggleState(eng.isMidiClockSendTransportEnabled(),
                                         juce::dontSendNotification);
      sendTransportToggle.setTooltip("Send MIDI Start (0xFA) / Stop (0xFC) on "
                                     "transport toggle and Stop on Panic.");
      sendTransportToggle.onClick = [this] {
        eng.setMidiClockSendTransport(sendTransportToggle.getToggleState());
        if (onClockPrefsChanged)
          onClockPrefsChanged();
      };
      addAndMakeVisible(sendTransportToggle);

      clockOffsetLbl.setFont(BoutiqueLookAndFeel::condensedFont(11.0f, 0.04f));
      addAndMakeVisible(clockOffsetLbl);
      clockOffsetSlider.setRange(-30.0, 30.0, 0.5);
      clockOffsetSlider.setTextValueSuffix(" ms");
      clockOffsetSlider.setSliderStyle(juce::Slider::LinearHorizontal);
      clockOffsetSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 58,
                                        22);
      clockOffsetSlider.setTooltip(
          "Negative values fire MIDI Clock slightly early to compensate for "
          "audio interface output latency.");
      clockOffsetSlider.setValue(eng.getMidiClockOutOffsetMs(),
                                 juce::dontSendNotification);
      clockOffsetSlider.onValueChange = [this] {
        eng.setMidiClockOutOffsetMs(clockOffsetSlider.getValue());
        if (onClockPrefsChanged)
          onClockPrefsChanged();
      };
      addAndMakeVisible(clockOffsetSlider);

      startTimerHz(10);
      setSize(372, 492);
    }

    ~ClickPopoverComp() override {
      stopTimer();
      Fanfare::MidiLearnBus::getInstance().disarmIfOwner(this);
    }

    void timerCallback() override {
      syncButton();
      if (!bpmSlider.isMouseButtonDown())
        bpmSlider.setValue(std::round(eng.getMasterBpm()),
                           juce::dontSendNotification);
      sigCombo.setSelectedId(clk.getBeatsPerBar(), juce::dontSendNotification);
      if (!eng.isMidiClockInEnabled()) {
        clockStatusLbl.setText(TR_ID("v21:clk_int", "INT MASTER"),
                               juce::dontSendNotification);
        clockStatusLbl.setColour(juce::Label::textColourId,
                                 ThemeManager::get(Theme::Role::textDim));
      } else {
        const int st = eng.getMidiClockInTracker().getLockState(
            juce::Time::getMillisecondCounterHiRes());
        if (st == 1) {
          clockStatusLbl.setText(TR_ID("v21:clk_locked", "EXT LOCKED"),
                                 juce::dontSendNotification);
          clockStatusLbl.setColour(juce::Label::textColourId,
                                   ThemeManager::get(Theme::Role::foh));
        } else if (st == 2) {
          clockStatusLbl.setText(TR_ID("v21:clk_lost", "EXT LOST (HOLD)"),
                                 juce::dontSendNotification);
          clockStatusLbl.setColour(juce::Label::textColourId,
                                   ThemeManager::get(Theme::Role::warn));
        } else {
          clockStatusLbl.setText(TR_ID("v21:clk_waiting", "EXT WAITING"),
                                 juce::dontSendNotification);
          clockStatusLbl.setColour(juce::Label::textColourId,
                                   ThemeManager::get(Theme::Role::textDim));
        }
      }
    }

    void syncMidiBinding() {
      const auto t = SetupMidiTriggers::getInstance().getTrigger(
          SetupMidiTriggers::kClickToggleKey);
      const bool bound = (t.number >= 0);
      auto bindingText = t.toString();
      if (bound && t.channel > 0)
        bindingText += " / Ch " + juce::String(t.channel);
      midiBindingLbl.setText(bound ? bindingText : "Not set",
                             juce::dontSendNotification);
      midiClearBtn.setEnabled(bound);
      if (!learningMidi) {
        midiLearnBtn.setButtonText(TR_ID("button:adff62e2", "Learn"));
        Fanfare::setButtonRole(midiLearnBtn, Fanfare::ButtonRole::Standard);
      }
    }

    void syncClickOutLabel() {
      const uint64_t mask = eng.getClickOutputMask();
      if (mask == 0) {
        clickOutBtn.setButtonText(
            TR_ID("v21:click_out_iem", "IEM Bus (Default)"));
        return;
      }
      juce::StringArray names;
      for (int ch = 0; ch < 64; ++ch) {
        if ((mask & (uint64_t(1) << ch)) != 0)
          names.add(juce::String(ch + 1));
      }
      if (names.size() <= 4)
        clickOutBtn.setButtonText("Out " + names.joinIntoString(", "));
      else
        clickOutBtn.setButtonText(juce::String(names.size()) + " outputs");
    }

    void syncClockOutLabel() {
      const auto ids = eng.getMidiClockOutDeviceIds();
      if (ids.isEmpty()) {
        clockOutDevBtn.setButtonText(
            TR_ID("v21:outputs_none", "Outputs: None"));
      } else if (ids.size() == 1) {
        const auto nm = eng.midiOutputNameForIdentifier(ids[0]);
        clockOutDevBtn.setButtonText(nm.isNotEmpty() ? nm : "1 Output");
      } else {
        clockOutDevBtn.setButtonText("Outputs: " + juce::String(ids.size()) +
                                     " ports");
      }
    }

    void syncButton() {
      const bool on = clk.isEnabled();
      startStopBtn.setButtonText(on ? TR_ID("v21:stop_click", "STOP CLICK")
                                    : TR_ID("v21:start_click", "START CLICK"));
      Fanfare::setButtonRole(startStopBtn, on ? Fanfare::ButtonRole::Danger
                                              : Fanfare::ButtonRole::Iem);
      const bool running = eng.isPlayHeadPlaying();
      transportBtn.setButtonText(running ? TR_ID("v21:stop_clock", "STOP CLOCK")
                                         : TR_ID("v21:run_clock", "RUN CLOCK"));
      Fanfare::setButtonRole(transportBtn, running
                                               ? Fanfare::ButtonRole::Primary
                                               : Fanfare::ButtonRole::Standard);
    }

    void resized() override {
      auto r = getLocalBounds().reduced(12);
      auto rTitle = r.removeFromTop(22);
      clockStatusLbl.setBounds(rTitle.removeFromRight(124));
      titleLbl.setBounds(rTitle);
      r.removeFromTop(6);
      auto r1 = r.removeFromTop(26);
      bpmLbl.setBounds(r1.removeFromLeft(56));
      syncBeat1BtnRc.setBounds(r1.removeFromRight(56).reduced(0, 1));
      r1.removeFromRight(4);
      tapBtnRc.setBounds(r1.removeFromRight(44).reduced(0, 1));
      r1.removeFromRight(4);
      bpmSlider.setBounds(r1);
      r.removeFromTop(6);
      auto r2 = r.removeFromTop(26);
      sigLbl.setBounds(r2.removeFromLeft(56));
      sigCombo.setBounds(r2.removeFromLeft(72));
      r2.removeFromLeft(8);
      modeLbl.setBounds(r2.removeFromLeft(40));
      modeCombo.setBounds(r2);
      r.removeFromTop(6);
      auto r3 = r.removeFromTop(26);
      lvlLbl.setBounds(r3.removeFromLeft(56));
      lvlSlider.setBounds(r3);
      r.removeFromTop(6);
      auto r3b = r.removeFromTop(26);
      clickOutLbl.setBounds(r3b.removeFromLeft(66));
      clickOutBtn.setBounds(r3b);
      r.removeFromTop(6);
      auto r3c = r.removeFromTop(26);
      toneLbl.setBounds(r3c.removeFromLeft(66));
      toneCombo.setBounds(r3c);
      r.removeFromTop(6);
      auto r4 = r.removeFromTop(26);
      midiLbl.setBounds(r4.removeFromLeft(56));
      midiClearBtn.setBounds(r4.removeFromRight(48).reduced(0, 1));
      r4.removeFromRight(4);
      midiLearnBtn.setBounds(r4.removeFromRight(76).reduced(0, 1));
      r4.removeFromRight(4);
      midiBindingLbl.setBounds(r4);
      r.removeFromTop(6);
      auto r5 = r.removeFromTop(26);
      midiModeLbl.setBounds(r5.removeFromLeft(102));
      midiModeCombo.setBounds(r5);
      r.removeFromTop(10);
      auto rTrans = r.removeFromTop(30);
      const int halfW = (rTrans.getWidth() - 6) / 2;
      startStopBtn.setBounds(rTrans.removeFromLeft(halfW));
      rTrans.removeFromLeft(6);
      transportBtn.setBounds(rTrans);
      r.removeFromTop(8);
      auto rClkIn = r.removeFromTop(24);
      clockInToggle.setBounds(rClkIn.removeFromLeft(126));
      clockInDevCombo.setBounds(rClkIn);
      r.removeFromTop(6);
      auto rClkOut = r.removeFromTop(24);
      clockOutToggle.setBounds(rClkOut.removeFromLeft(126));
      clockOutDevBtn.setBounds(rClkOut);
      r.removeFromTop(6);
      sendTransportToggle.setBounds(r.removeFromTop(22));
      r.removeFromTop(6);
      auto rOff = r.removeFromTop(24);
      clockOffsetLbl.setBounds(rOff.removeFromLeft(88));
      clockOffsetSlider.setBounds(rOff);
    }
  };

  auto *comp = new ClickPopoverComp(engine.getClickTrack(), engine,
                                    [this] { saveMidiClockPreferences(); });
  juce::CallOutBox::launchAsynchronously(
      std::unique_ptr<juce::Component>(comp),
      clickBtn.isVisible() ? clickBtn.getScreenBounds()
                           : getScreenBounds().removeFromTop(36),
      this);
}

void MainComponent::showPrePerformanceChecklist(bool fromLiveMode) {
  struct ChecklistComp : public juce::Component {
    juce::Label titleLbl{"", "PRE-PERFORMANCE CHECKLIST"};
    juce::Label subLbl{"", "Quick stage sanity check before the downbeat:"};
    juce::OwnedArray<juce::ToggleButton> checks;
    juce::TextEditor editBox;
    juce::TextButton editBtn{"Edit List"};
    juce::ToggleButton dontShowToggle{"Don't show on Live Mode"};
    juce::TextButton readyBtn{"Ready to Play"};
    bool editing = false;

    static juce::File checklistFile() {
      return FanfareConstants::getAppDirectory()
          .getChildFile("settings")
          .getChildFile("pre_gig_checklist.txt");
    }

    static juce::StringArray loadItems() {
      auto f = checklistFile();
      if (f.existsAsFile()) {
        juce::StringArray lines;
        lines.addLines(f.loadFileAsString());
        lines.removeEmptyStrings(true);
        if (!lines.isEmpty())
          return lines;
      }
      return {"Audio interface & ASIO buffer verified (no dropouts)",
              "Sustain pedal polarity & expression pedal range checked",
              "IEM click / monitor levels & limiter checked",
              "Laptop power supply & USB hubs secured"};
    }

    ChecklistComp() {
      titleLbl.setFont(BoutiqueLookAndFeel::condensedFont(14.0f, 0.05f));
      titleLbl.setColour(juce::Label::textColourId,
                         ThemeManager::get(Theme::Role::accent));
      addAndMakeVisible(titleLbl);

      subLbl.setFont(juce::FontOptions(11.5f));
      subLbl.setColour(juce::Label::textColourId,
                       ThemeManager::get(Theme::Role::textDim));
      addAndMakeVisible(subLbl);

      rebuildChecks(loadItems());

      editBox.setMultiLine(true);
      editBox.setReturnKeyStartsNewLine(true);
      editBox.setText(loadItems().joinIntoString("\n"),
                      juce::dontSendNotification);
      addChildComponent(editBox);

      Fanfare::setButtonRole(editBtn, Fanfare::ButtonRole::Standard);
      editBtn.onClick = [this] {
        editing = !editing;
        if (!editing) {
          juce::StringArray lines;
          lines.addLines(editBox.getText());
          lines.removeEmptyStrings(true);
          if (!lines.isEmpty()) {
            checklistFile().getParentDirectory().createDirectory();
            checklistFile().replaceWithText(lines.joinIntoString("\n"));
            rebuildChecks(lines);
          }
          editBtn.setButtonText(TR_ID("button:731378ea", "Edit List"));
        } else {
          editBox.setText(loadItems().joinIntoString("\n"),
                          juce::dontSendNotification);
          editBtn.setButtonText(TR_ID("button:a18224ac", "Save List"));
        }
        editBox.setVisible(editing);
        for (auto *c : checks)
          c->setVisible(!editing);
        resized();
      };
      addAndMakeVisible(editBtn);

      dontShowToggle.setToggleState(
          !Fanfare::AppSettings::getInstance().getBool(
              "showChecklistOnLiveMode", true),
          juce::dontSendNotification);
      dontShowToggle.onClick = [this] {
        Fanfare::AppSettings::getInstance().setBool(
            "showChecklistOnLiveMode", !dontShowToggle.getToggleState());
      };
      addAndMakeVisible(dontShowToggle);

      Fanfare::setButtonRole(readyBtn, Fanfare::ButtonRole::Primary);
      readyBtn.onClick = [this] {
        if (auto *cb = findParentComponentOfClass<juce::CallOutBox>())
          cb->dismiss();
      };
      addAndMakeVisible(readyBtn);

      setSize(400, 290);
    }

    void rebuildChecks(const juce::StringArray &items) {
      checks.clear();
      for (const auto &s : items) {
        auto *tb = new juce::ToggleButton(s);
        tb->setVisible(!editing);
        addAndMakeVisible(tb);
        checks.add(tb);
      }
      setSize(400, juce::jlimit(250, 440, 145 + items.size() * 26));
    }

    void resized() override {
      auto r = getLocalBounds().reduced(14);
      titleLbl.setBounds(r.removeFromTop(22));
      subLbl.setBounds(r.removeFromTop(18));
      r.removeFromTop(8);
      auto bot = r.removeFromBottom(30);
      editBtn.setBounds(bot.removeFromLeft(84).reduced(0, 1));
      readyBtn.setBounds(bot.removeFromRight(116).reduced(0, 1));
      r.removeFromBottom(6);
      dontShowToggle.setBounds(r.removeFromBottom(22));
      r.removeFromBottom(6);
      if (editing) {
        editBox.setBounds(r);
      } else {
        for (auto *c : checks)
          c->setBounds(r.removeFromTop(24));
      }
    }
  };

  auto *comp = new ChecklistComp();
  auto anchor = fromLiveMode ? getScreenBounds().withHeight(36)
                             : getScreenBounds().removeFromTop(36);
  juce::CallOutBox::launchAsynchronously(std::unique_ptr<juce::Component>(comp),
                                         anchor, this);
}

void MainComponent::showMidiFeedbackDialog() {
  struct MidiFeedbackComp : public juce::Component {
    FanfareEngine &eng;
    juce::Label titleLbl{"", "BIDIRECTIONAL MIDI CONTROLLER FEEDBACK"};
    juce::Label descLbl{"",
                        "Sends FOH/IEM fader, Mute, Solo, and mapped "
                        "plugin/synth parameter CCs back to hardware LEDs & "
                        "motorized faders on song/scene change and UI moves."};
    juce::ToggleButton enableToggle{"Enable MIDI Controller Feedback"};
    juce::Label devLbl{"", "MIDI Out Device"};
    juce::ComboBox devCombo;
    juce::Label chLbl{"", "MIDI Channel"};
    juce::ComboBox chCombo;
    juce::TextButton syncNowBtn{"Push Snapshot Now"};

    explicit MidiFeedbackComp(FanfareEngine &e) : eng(e) {
      titleLbl.setFont(BoutiqueLookAndFeel::condensedFont(13.5f, 0.05f));
      titleLbl.setColour(juce::Label::textColourId,
                         ThemeManager::get(Theme::Role::accent));
      addAndMakeVisible(titleLbl);

      descLbl.setFont(juce::FontOptions(11.5f));
      descLbl.setColour(juce::Label::textColourId,
                        ThemeManager::get(Theme::Role::textDim));
      addAndMakeVisible(descLbl);

      enableToggle.setToggleState(eng.isMidiFeedbackEnabled(),
                                  juce::dontSendNotification);
      enableToggle.onClick = [this] {
        eng.setMidiFeedbackEnabled(enableToggle.getToggleState());
      };
      addAndMakeVisible(enableToggle);

      devLbl.setFont(BoutiqueLookAndFeel::condensedFont(11.0f, 0.04f));
      addAndMakeVisible(devLbl);
      devCombo.addItem(TR_ID("menu:c2ddd8ad", "(None)"), 1);
      auto outs = eng.getAvailableMidiOutputs();
      int selId = 1;
      for (int i = 0; i < outs.size(); ++i) {
        devCombo.addItem(outs[i].second, i + 2);
        if (outs[i].first == eng.getMidiFeedbackDeviceId())
          selId = i + 2;
      }
      devCombo.setSelectedId(selId, juce::dontSendNotification);
      devCombo.onChange = [this, outs] {
        int idx = devCombo.getSelectedId() - 2;
        eng.setMidiFeedbackDevice(
            idx >= 0 && idx < outs.size() ? outs[idx].first : juce::String());
      };
      addAndMakeVisible(devCombo);

      chLbl.setFont(BoutiqueLookAndFeel::condensedFont(11.0f, 0.04f));
      addAndMakeVisible(chLbl);
      for (int c = 1; c <= 16; ++c)
        chCombo.addItem(TR_ID("menu:9ce7cf73", "Channel ") + juce::String(c),
                        c);
      chCombo.setSelectedId(eng.getMidiFeedbackChannel(),
                            juce::dontSendNotification);
      chCombo.onChange = [this] {
        eng.setMidiFeedbackChannel(chCombo.getSelectedId());
        eng.syncMidiFeedback(true);
      };
      addAndMakeVisible(chCombo);

      Fanfare::setButtonRole(syncNowBtn, Fanfare::ButtonRole::Primary);
      syncNowBtn.onClick = [this] { eng.syncMidiFeedback(true); };
      addAndMakeVisible(syncNowBtn);

      setSize(380, 210);
    }

    void resized() override {
      auto r = getLocalBounds().reduced(14);
      titleLbl.setBounds(r.removeFromTop(22));
      r.removeFromTop(4);
      descLbl.setBounds(r.removeFromTop(32));
      r.removeFromTop(6);
      enableToggle.setBounds(r.removeFromTop(24));
      r.removeFromTop(8);
      auto rDev = r.removeFromTop(24);
      devLbl.setBounds(rDev.removeFromLeft(110));
      devCombo.setBounds(rDev);
      r.removeFromTop(6);
      auto rCh = r.removeFromTop(24);
      chLbl.setBounds(rCh.removeFromLeft(110));
      chCombo.setBounds(rCh);
      r.removeFromTop(12);
      syncNowBtn.setBounds(r.removeFromTop(28));
    }
  };

  auto *comp = new MidiFeedbackComp(engine);
  juce::CallOutBox::launchAsynchronously(std::unique_ptr<juce::Component>(comp),
                                         getScreenBounds().removeFromTop(36),
                                         this);
}

void MainComponent::showBackupKeyboardDialog() {
  struct BackupKbComp : public juce::Component {
    Fanfare::BackupKeyboardMap &bkm = Fanfare::BackupKeyboardMap::getInstance();
    juce::Label titleLbl{"", "BACKUP KEYBOARD QUICK REMAP"};
    juce::Label subLbl{"",
                       "Global MIDI input transform (no song edits needed)"};
    juce::ToggleButton enableToggle{"ENABLE BACKUP KEYBOARD REMAP"};
    juce::Label chLbl{"", "CHANNEL"};
    juce::ComboBox chCombo;
    juce::Label trLbl{"", "TRANSPOSE"};
    juce::Slider trSlider;
    juce::TextButton octDownBtn{"-12"};
    juce::TextButton octZeroBtn{"0"};
    juce::TextButton octUpBtn{"+12"};
    juce::ToggleButton invSustToggle{
        "INVERT SUSTAIN PEDAL (CC 64: Yamaha <-> Roland)"};
    juce::Label ccLbl{"", "REMAP CC"};
    juce::ComboBox srcCcCombo;
    juce::Label arrowLbl{"", "->"};
    juce::ComboBox dstCcCombo;

    BackupKbComp() {
      titleLbl.setFont(BoutiqueLookAndFeel::condensedFont(13.0f, 0.06f));
      titleLbl.setColour(juce::Label::textColourId,
                         ThemeManager::get(Theme::Role::accent));
      addAndMakeVisible(titleLbl);

      subLbl.setFont(juce::FontOptions(11.5f));
      subLbl.setColour(juce::Label::textColourId,
                       ThemeManager::get(Theme::Role::textDim));
      addAndMakeVisible(subLbl);

      enableToggle.setToggleState(bkm.isEnabled(), juce::dontSendNotification);
      enableToggle.onClick = [this] {
        bkm.setEnabled(enableToggle.getToggleState());
      };
      addAndMakeVisible(enableToggle);

      chLbl.setFont(BoutiqueLookAndFeel::condensedFont(11.0f, 0.04f));
      addAndMakeVisible(chLbl);
      chCombo.addItem(TR_ID("menu:efeb4269", "Pass-through (keep incoming)"),
                      1);
      for (int c = 1; c <= 16; ++c)
        chCombo.addItem(TR_ID("menu:24280656", "Force All -> Ch ") +
                            juce::String(c),
                        c + 1);
      chCombo.setSelectedId(bkm.getForceChannel() + 1,
                            juce::dontSendNotification);
      chCombo.onChange = [this] {
        bkm.setForceChannel(chCombo.getSelectedId() - 1);
      };
      addAndMakeVisible(chCombo);

      trLbl.setFont(BoutiqueLookAndFeel::condensedFont(11.0f, 0.04f));
      addAndMakeVisible(trLbl);
      trSlider.setRange(-24.0, 24.0, 1.0);
      trSlider.setValue(bkm.getTransposeSemis(), juce::dontSendNotification);
      trSlider.setSliderStyle(juce::Slider::LinearHorizontal);
      trSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 40, 22);
      trSlider.onValueChange = [this] {
        bkm.setTransposeSemis(juce::roundToInt(trSlider.getValue()));
      };
      addAndMakeVisible(trSlider);

      for (auto *b : {&octDownBtn, &octZeroBtn, &octUpBtn}) {
        Fanfare::setButtonRole(*b, Fanfare::ButtonRole::Standard);
        addAndMakeVisible(*b);
      }
      octDownBtn.onClick = [this] {
        trSlider.setValue(-12, juce::sendNotificationSync);
      };
      octZeroBtn.onClick = [this] {
        trSlider.setValue(0, juce::sendNotificationSync);
      };
      octUpBtn.onClick = [this] {
        trSlider.setValue(12, juce::sendNotificationSync);
      };

      invSustToggle.setToggleState(bkm.isInvertSustain(),
                                   juce::dontSendNotification);
      invSustToggle.onClick = [this] {
        bkm.setInvertSustain(invSustToggle.getToggleState());
      };
      addAndMakeVisible(invSustToggle);

      ccLbl.setFont(BoutiqueLookAndFeel::condensedFont(11.0f, 0.04f));
      addAndMakeVisible(ccLbl);
      srcCcCombo.addItem(TR_ID("menu:86a9c67f", "Off"), 1);
      for (int cc = 0; cc < 128; ++cc)
        srcCcCombo.addItem(TR_ID("menu:6b077075", "CC ") + juce::String(cc),
                           cc + 2);
      srcCcCombo.setSelectedId(
          bkm.getRemapSrcCC() < 0 ? 1 : (bkm.getRemapSrcCC() + 2),
          juce::dontSendNotification);
      srcCcCombo.onChange = [this] {
        const int id = srcCcCombo.getSelectedId();
        bkm.setRemapSrcCC(id <= 1 ? -1 : (id - 2));
      };
      addAndMakeVisible(srcCcCombo);

      arrowLbl.setJustificationType(juce::Justification::centred);
      addAndMakeVisible(arrowLbl);

      for (int cc = 0; cc < 128; ++cc)
        dstCcCombo.addItem("CC " + juce::String(cc), cc + 1);
      dstCcCombo.setSelectedId(bkm.getRemapDstCC() + 1,
                               juce::dontSendNotification);
      dstCcCombo.onChange = [this] {
        bkm.setRemapDstCC(dstCcCombo.getSelectedId() - 1);
      };
      addAndMakeVisible(dstCcCombo);

      setSize(390, 246);
    }

    void resized() override {
      auto r = getLocalBounds().reduced(14);
      titleLbl.setBounds(r.removeFromTop(20));
      subLbl.setBounds(r.removeFromTop(18));
      r.removeFromTop(6);
      enableToggle.setBounds(r.removeFromTop(26));
      r.removeFromTop(6);
      auto rCh = r.removeFromTop(26);
      chLbl.setBounds(rCh.removeFromLeft(74));
      chCombo.setBounds(rCh);
      r.removeFromTop(6);
      auto rTr = r.removeFromTop(26);
      trLbl.setBounds(rTr.removeFromLeft(74));
      octUpBtn.setBounds(rTr.removeFromRight(34).reduced(1));
      octZeroBtn.setBounds(rTr.removeFromRight(28).reduced(1));
      octDownBtn.setBounds(rTr.removeFromRight(34).reduced(1));
      rTr.removeFromRight(4);
      trSlider.setBounds(rTr);
      r.removeFromTop(6);
      invSustToggle.setBounds(r.removeFromTop(26));
      r.removeFromTop(6);
      auto rCc = r.removeFromTop(26);
      ccLbl.setBounds(rCc.removeFromLeft(74));
      srcCcCombo.setBounds(rCc.removeFromLeft(110));
      arrowLbl.setBounds(rCc.removeFromLeft(26));
      dstCcCombo.setBounds(rCc);
    }
  };

  auto *comp = new BackupKbComp();
  juce::CallOutBox::launchAsynchronously(
      std::unique_ptr<juce::Component>(comp),
      getScreenBounds().removeFromTop(36).withWidth(260), this);
}

void MainComponent::applyStageSetup(const Fanfare::StageSetupProfile &setup) {
  refreshSlotMidiDeviceRouting();

  juce::String toast = "Stage Setup: " + setup.name;

  if (setup.audio.includeAudio && setup.audio.outputDeviceName.isNotEmpty()) {
    juce::AudioIODeviceType *matchedType = nullptr;
    for (auto *type : deviceManager.getAvailableDeviceTypes()) {
      if (setup.audio.deviceTypeName.isEmpty()
              ? (type == deviceManager.getCurrentDeviceTypeObject())
              : (type->getTypeName() == setup.audio.deviceTypeName)) {
        matchedType = type;
        break;
      }
    }

    bool found = false;
    bool inputMissing = false;
    juce::String targetInput = setup.audio.inputDeviceName;

    if (matchedType != nullptr) {
      matchedType->scanForDevices();
      const auto outs = matchedType->getDeviceNames(false);
      if (outs.contains(setup.audio.outputDeviceName)) {
        found = true;
        if (targetInput.isNotEmpty()) {
          const auto ins = matchedType->getDeviceNames(true);
          if (!ins.contains(targetInput)) {
            inputMissing = true;
            targetInput.clear();
          }
        }
      }
    }

    if (found) {
      if (setup.audio.deviceTypeName.isNotEmpty())
        deviceManager.setCurrentAudioDeviceType(setup.audio.deviceTypeName,
                                                true);

      auto as = deviceManager.getAudioDeviceSetup();
      as.outputDeviceName = setup.audio.outputDeviceName;
      as.inputDeviceName = targetInput;
      if (setup.audio.sampleRate > 0.0)
        as.sampleRate = setup.audio.sampleRate;
      if (setup.audio.bufferSize > 0)
        as.bufferSize = setup.audio.bufferSize;

      if (setup.audio.outputChannelsBitString.isNotEmpty()) {
        juce::BigInteger outCh;
        outCh.parseString(setup.audio.outputChannelsBitString, 2);
        if (!outCh.isZero()) {
          as.outputChannels = outCh;
          as.useDefaultOutputChannels = false;
        } else {
          as.useDefaultOutputChannels = true;
        }
      } else {
        as.useDefaultOutputChannels = true;
      }

      if (targetInput.isEmpty()) {
        as.inputChannels.clear();
        as.useDefaultInputChannels = true;
      } else if (setup.audio.inputChannelsBitString.isNotEmpty()) {
        juce::BigInteger inCh;
        inCh.parseString(setup.audio.inputChannelsBitString, 2);
        if (!inCh.isZero()) {
          as.inputChannels = inCh;
          as.useDefaultInputChannels = false;
        } else {
          as.useDefaultInputChannels = true;
        }
      } else {
        as.useDefaultInputChannels = true;
      }

      auto err = deviceManager.setAudioDeviceSetup(as, true);
      bool usedFallbackRate = false;
      bool droppedInputOnRetry = false;

      // CoreAudio fallback 1: if exact sample rate / buffer size is rejected
      // (e.g. device rate changed or combined input+output rate mismatch),
      // let the driver negotiate a supported rate and buffer size.
      if (err.isNotEmpty()) {
        auto retry = as;
        retry.sampleRate = 0.0;
        retry.bufferSize = 0;
        err = deviceManager.setAudioDeviceSetup(retry, true);
        if (err.isEmpty())
          usedFallbackRate = true;
      }

      // CoreAudio fallback 2: if a separate input device still blocks opening
      // (e.g. incompatible sample rates or macOS Mic permission), open
      // output-only.
      if (err.isNotEmpty() && as.inputDeviceName.isNotEmpty()) {
        auto outOnly = as;
        outOnly.inputDeviceName.clear();
        outOnly.inputChannels.clear();
        outOnly.useDefaultInputChannels = true;
        outOnly.sampleRate = 0.0;
        outOnly.bufferSize = 0;
        err = deviceManager.setAudioDeviceSetup(outOnly, true);
        if (err.isEmpty())
          droppedInputOnRetry = true;
      }

      if (err.isEmpty()) {
        engine.setFohOutputOffset(setup.audio.fohOutputOffset);
        engine.setIemOutputOffset(setup.audio.iemOutputOffset);
        captureDesiredAudioSetup();
        saveAudioSettings();
        juce::String note = "Audio: " + setup.audio.outputDeviceName;
        if (inputMissing)
          note += "; input '" + setup.audio.inputDeviceName + "' unplugged";
        else if (droppedInputOnRetry)
          note += "; output-only (input failed)";
        else if (usedFallbackRate)
          note += "; auto rate/buf";
        toast += " (" + note + ")";
      } else {
        toast += " (Audio switch error: " + err + ")";
      }
    } else {
      toast += " (MIDI switched; audio '" + setup.audio.outputDeviceName +
               "' unplugged)";
    }
  }

  showSongStatus(toast);
}

void MainComponent::showStageSetupsDialog() {
  Fanfare::StageSetupModalComponent::Callbacks cbs;

  cbs.captureCurrentAudio = [this]() -> Fanfare::AudioSetupSnapshot {
    Fanfare::AudioSetupSnapshot snap;
    snap.includeAudio = true;
    snap.deviceTypeName = deviceManager.getCurrentAudioDeviceType();
    const auto as = deviceManager.getAudioDeviceSetup();
    auto *dev = deviceManager.getCurrentAudioDevice();
    snap.outputDeviceName = as.outputDeviceName;
    snap.inputDeviceName = as.inputDeviceName;

    const double sr =
        as.sampleRate > 0.0
            ? as.sampleRate
            : (dev != nullptr ? dev->getCurrentSampleRate() : 0.0);
    const int bs =
        as.bufferSize > 0
            ? as.bufferSize
            : (dev != nullptr ? dev->getCurrentBufferSizeSamples() : 0);
    snap.sampleRate = sr > 0.0 ? sr : 48000.0;
    snap.bufferSize = bs > 0 ? bs : 128;

    const auto outCh =
        (dev != nullptr && !dev->getActiveOutputChannels().isZero())
            ? dev->getActiveOutputChannels()
            : as.outputChannels;
    const auto inCh =
        (dev != nullptr && !dev->getActiveInputChannels().isZero())
            ? dev->getActiveInputChannels()
            : as.inputChannels;
    snap.outputChannelsBitString =
        outCh.isZero() ? juce::String() : outCh.toString(2);
    snap.inputChannelsBitString =
        (snap.inputDeviceName.isNotEmpty() && !inCh.isZero()) ? inCh.toString(2)
                                                              : juce::String();

    snap.fohOutputOffset = engine.getFohOutputOffset();
    snap.iemOutputOffset = engine.getIemOutputOffset();
    return snap;
  };

  cbs.isAudioDeviceAvailable = [this](const juce::String &devType,
                                      const juce::String &outName) -> bool {
    if (outName.isEmpty())
      return false;
    for (auto *type : deviceManager.getAvailableDeviceTypes()) {
      if (devType.isEmpty() || type->getTypeName() == devType) {
        type->scanForDevices();
        if (type->getDeviceNames(false).contains(outName))
          return true;
      }
    }
    return false;
  };

  cbs.activateSetup = [this](const Fanfare::StageSetupProfile &setup) {
    applyStageSetup(setup);
  };

  cbs.showMidiControls = [this](juce::Component& anchor) {
    showStageMidiControlsDialog(&anchor);
  };

  Fanfare::showStageSetupsWindow(std::move(cbs));
}

void MainComponent::showStageMidiControlsDialog(juce::Component *anchor) {
  juce::Component::SafePointer<MainComponent> safe(this);
  using Fanfare::StageControl;
  Fanfare::StageMidiControlsEditor::Callbacks editor;
  editor.stripLimit = [safe] { return safe == nullptr ? 1 : safe->engine.getActiveSlotLimit(); };
  editor.stripLabel = [safe](int strip) {
    if (safe == nullptr || strip < 0 || strip >= safe->engine.getNumSlots())
      return Fanfare::mixerStripPositionLabel(strip);
    const auto& slot = *safe->engine.getSlot(strip);
    return Fanfare::mixerStripTargetLabel(strip, slot.getName(), slot.isNameAuto());
  };
  editor.songName = [safe] { return safe == nullptr ? juce::String{} : safe->currentRigFile.getFileNameWithoutExtension(); };
  editor.songSessionGen = [safe]() -> std::uint64_t {
    return safe == nullptr ? 0 : safe->songSessionGeneration;
  };
  editor.legacy = [safe](StageControl action, int strip) {
    if (safe == nullptr || strip < 0 || strip >= safe->engine.getActiveSlotLimit())
      return -1;
    const auto& slot = *safe->engine.getSlot(strip);
    if (action == StageControl::foh) return slot.getFohCC();
    if (action == StageControl::iem) return slot.getIemCC();
    if (action == StageControl::mute) return slot.getMuteCC();
    return -1;
  };
  editor.clearLegacy = [safe](StageControl action, int strip, int expectedCC) {
    if (safe == nullptr || expectedCC < 0 || strip < 0 || strip >= safe->engine.getNumSlots())
      return;
    if (action == StageControl::foh)
      safe->engine.clearLegacyMixerCCAcrossSnapshots(strip, 0, expectedCC);
    else if (action == StageControl::iem)
      safe->engine.clearLegacyMixerCCAcrossSnapshots(strip, 1, expectedCC);
    else if (action == StageControl::mute)
      safe->engine.clearLegacyMixerCCAcrossSnapshots(strip, 2, expectedCC);
  };
  editor.onSaveSong = [safe](std::function<void(bool)> done) {
    if (safe == nullptr) {
      if (done) done(false);
      return;
    }
    safe->saveCurrentSong(std::move(done));
  };
  editor.showMonitor = [safe] {
    if (safe != nullptr)
      safe->setSidebarContext(Fanfare::ToolRail::Midi);
  };

  auto *editorComp = new Fanfare::StageMidiControlsEditor(std::move(editor));
  auto *dlg = new Fanfare::StageMidiControlsDialogWindow(
      editorComp, TR_ID("stage-midi:dialog-title", "Stage Setup MIDI Mappings"));
  dlg->setCentrePosition(
      (anchor != nullptr ? anchor : static_cast<juce::Component *>(this))
          ->getScreenBounds().getCentre());
  dlg->setVisible(true);
  dlg->toFront(true);
  openCCMappingWindows.emplace_back(dlg);
}

CCMappingContext MainComponent::buildCCMappingContext(int stripIndex) {
  juce::Component::SafePointer<MainComponent> safe(this);
  CCMappingContext ctx;
  ctx.stripIndex = stripIndex;
  ctx.songName = currentRigFile.getFileNameWithoutExtension();
  ctx.songGeneration = songSessionGeneration;
  ctx.onSaveSong = [safe](std::function<void(bool)> done) {
    if (safe == nullptr) {
      if (done) done(false);
      return;
    }
    safe->saveCurrentSong(std::move(done));
  };
  ctx.onOpenStageOverview = [safe] {
    if (safe != nullptr)
      safe->showStageMidiControlsDialog(safe);
  };
  ctx.onOpenStageSetups = [safe] {
    if (safe != nullptr)
      safe->showStageSetupsDialog();
  };
  ctx.onClearLegacyControl = [safe, stripIndex](Fanfare::StageControl ctrl, int legacyCC) {
    if (safe == nullptr || stripIndex < 0 || legacyCC < 0)
      return;
    const int kind = (ctrl == Fanfare::StageControl::foh) ? 0
                   : (ctrl == Fanfare::StageControl::iem ? 1 : 2);
    safe->engine.clearLegacyMixerCCAcrossSnapshots(stripIndex, kind, legacyCC);
  };
  return ctx;
}

void MainComponent::openCCMappingDialog(int stripIndex, int autoArmLearn) {
  if (stripIndex < 0 || stripIndex >= engine.getNumSlots())
    return;
  openCCMappingDialogForSlot(engine.getSlot(stripIndex), autoArmLearn);
}

void MainComponent::openCCMappingDialogForSlot(RackSlot *slot, int autoArmLearn) {
  if (slot == nullptr)
    return;
  int stripIndex = -1;
  for (int i = 0; i < engine.getNumSlots(); ++i) {
    if (engine.getSlot(i) == slot) {
      stripIndex = i;
      break;
    }
  }
  openCCMappingWindows.erase(
      std::remove_if(openCCMappingWindows.begin(), openCCMappingWindows.end(),
                     [](const auto &w) { return w == nullptr; }),
      openCCMappingWindows.end());
  // Aux-return slots are not numbered mixer strips; keep Plugin CC editing working
  // without wiring strip-position Stage Setup controls to stripIndex == -1.
  CCMappingContext ctx = (stripIndex >= 0) ? buildCCMappingContext(stripIndex)
                                           : CCMappingContext{};
  if (auto *win = showCCMappingWindow(this, *slot, autoArmLearn, slot->getName(),
                                      std::move(ctx))) {
    openCCMappingWindows.emplace_back(win);
  }
}

void MainComponent::notifyCCMappingWindowsSongChanged() {
  const juce::String newSong = currentRigFile.getFileNameWithoutExtension();
  openCCMappingWindows.erase(
      std::remove_if(openCCMappingWindows.begin(), openCCMappingWindows.end(),
                     [](const auto &w) { return w == nullptr; }),
      openCCMappingWindows.end());
  for (auto &w : openCCMappingWindows) {
    if (auto *ccWin = dynamic_cast<CCMappingDialogWindow *>(w.getComponent()))
      ccWin->syncToSongChange(newSong, songSessionGeneration);
    else if (auto *stageWin = dynamic_cast<Fanfare::StageMidiControlsDialogWindow *>(w.getComponent()))
      stageWin->syncToSongChange(newSong, songSessionGeneration);
  }
}

void MainComponent::updateCCMappingWindowsSongName() {
  const juce::String newSong = currentRigFile.getFileNameWithoutExtension();
  openCCMappingWindows.erase(
      std::remove_if(openCCMappingWindows.begin(), openCCMappingWindows.end(),
                     [](const auto &w) { return w == nullptr; }),
      openCCMappingWindows.end());
  for (auto &w : openCCMappingWindows) {
    if (auto *ccWin = dynamic_cast<CCMappingDialogWindow *>(w.getComponent()))
      ccWin->updateSongName(newSong);
    else if (auto *stageWin = dynamic_cast<Fanfare::StageMidiControlsDialogWindow *>(w.getComponent()))
      stageWin->updateSongName();
  }
}
