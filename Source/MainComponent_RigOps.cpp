// MainComponent_RigOps.cpp - part of MainComponent (mechanical split, see
// nov8mistral.md) Windows MMCSS for real-time audio thread priority
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <dbt.h>
#include <mmsystem.h>
#pragma comment(lib, "winmm.lib")
#endif
#include <limits>

#include "CCMappingComponent.h"
#include "OnLoadMidiModal.h"
#include "FanfareLogoData.h"
#include "HelpLauncher.h"
#include "MainComponent.h"
#include "AppSettings.h"
#include "NoteRangeComponent.h"
#include "RackSlotComponent.h"
#include "SaveHistory.h"
#include "ThemeManager.h"
// Optional personal gig art. The file is deliberately gitignored - public
// checkouts build without it and fall back to the committed OpenRig logo.
#if defined(FANFARE_INCLUDE_LW_LOGO) && FANFARE_INCLUDE_LW_LOGO && __has_include("LastWaltzLogoData.h")
#include "LastWaltzLogoData.h"
#define OPENRIG_HAS_LW_LOGO 1
#else
#define OPENRIG_HAS_LW_LOGO 0
#endif

#include "MainComponentInternal.h"

void MainComponent::assignSongToSetlist(std::optional<juce::Uuid> replaceEntry) {
  auto chooser = std::make_shared<juce::FileChooser>(
      replaceEntry ? "Replace Setlist Song" : "Add Song to Setlist",
      Fanfare::RigLibrary::getSongsDirectory(), "*.json");
  juce::Component::SafePointer<MainComponent> safeThis(this);
  chooser->launchAsync(juce::FileBrowserComponent::openMode |
                           juce::FileBrowserComponent::canSelectFiles,
      [safeThis, chooser, replaceEntry](const juce::FileChooser& fc) {
        if (safeThis == nullptr || !fc.getResult().existsAsFile())
          return;
        auto& list = Fanfare::SetlistManager::getInstance();
        if (replaceEntry)
          list.replaceEntry(*replaceEntry, fc.getResult());
        else
          list.addSetup(fc.getResult());
      });
}

void MainComponent::refreshSceneButtons() {
  const auto entries = Fanfare::SetlistManager::getInstance().getEntries();
  std::vector<juce::Uuid> ids;
  for (const auto& entry : entries)
    ids.push_back(entry.id);
  if (ids == displayedSetlistIds)
    return;
  displayedSetlistIds = std::move(ids);
  sceneButtons.clear();

  for (int index = 0; index < (int)entries.size(); ++index) {
    const auto& entry = entries[(size_t)index];
    auto* button = new Fanfare::SceneButtonComponent(index, "Song " + juce::String(index + 1));
    button->setAssignedFile(entry.file);
    button->onFileDropped = [id = entry.id](int, const juce::File& file) {
      Fanfare::SetlistManager::getInstance().replaceEntry(id, file);
    };
    button->onClicked = [this, id = entry.id](int) { jumpToSetlistEntry(id); };
    button->onRightClicked = [this, id = entry.id, button](int, const juce::MouseEvent&) {
      juce::PopupMenu menu;
      menu.addItem(1, "Replace Song...");
      menu.addItem(2, "Remove from Setlist");
      juce::Component::SafePointer<MainComponent> safeThis(this);
      menu.showMenuAsync(juce::PopupMenu::Options{}.withTargetComponent(button),
          [safeThis, id](int result) {
            if (safeThis == nullptr)
              return;
            if (result == 1)
              safeThis->assignSongToSetlist(id);
            else if (result == 2) {
              auto& list = Fanfare::SetlistManager::getInstance();
              list.removeSetup(list.getEntryIndex(id));
            }
          });
    };
    addAndMakeVisible(button);
    sceneButtons.add(button);
  }
  resized();
}

void MainComponent::jumpToSetlistEntry(const juce::Uuid& id) {
  auto& list = Fanfare::SetlistManager::getInstance();
  const auto index = list.getEntryIndex(id);
  if (const auto entry = list.getEntry(index))
    loadRigFromFile(entry->file, index);
}

void MainComponent::stepSetlist(int direction) {
  auto& list = Fanfare::SetlistManager::getInstance();
  const int index = list.getStepIndex(direction);
  if (auto entry = list.getEntry(index))
    loadRigFromFile(entry->file, index);
}

void MainComponent::recallScene(int sceneIdx) {
  recallSnapshot(sceneIdx);
}

void MainComponent::recallSnapshot(int sceneIdx) {
  if (sceneIdx < 0 || sceneIdx >= engine.getNumScenes())
    return;
  engine.loadScene(sceneIdx);
  snapshotRail.setActiveIndex(sceneIdx);
  for (auto *comp : rackSlotComponents)
    comp->repaint();
  if (webServer)
    webServer->notifySceneChanged(sceneIdx, engine.getSceneName(sceneIdx));
  updateStripCollapseStates();
}

void MainComponent::refreshSnapshotRail() {
  refreshSlotMidiDeviceRouting();
  std::vector<Fanfare::SnapshotTileData> items;
  const int n = engine.getNumScenes();
  const int cur = engine.getCurrentSceneIndex();
  items.reserve((size_t)n);
  for (int i = 0; i < n; ++i) {
    Fanfare::SnapshotTileData d;
    d.name = engine.getSceneName(i);
    d.colorArgb = engine.getSceneColor(i);
    d.midiPC = engine.getSceneMidiPC(i);
    d.midiChannel = engine.getSceneMidiChannel(i);
    d.active = (i == cur);
    items.push_back(std::move(d));
  }
  snapshotRail.setSnapshots(items);
}

void MainComponent::promptRenameSnapshot(int idx) {
  if (idx < 0 || idx >= engine.getNumScenes())
    return;
  auto *alert = new juce::AlertWindow(
      "Rename Snapshot", "Enter short stage name (e.g. ORGAN, SOLO):",
      juce::AlertWindow::QuestionIcon);
  alert->addTextEditor("name", engine.getSceneName(idx));
  alert->addButton("Rename", 1, juce::KeyPress(juce::KeyPress::returnKey));
  alert->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
  juce::Component::SafePointer<MainComponent> safeThis(this);
  juce::Component::SafePointer<juce::AlertWindow> safeAlert(alert);
  alert->enterModalState(
      true,
      juce::ModalCallbackFunction::create(
          [safeThis, idx, safeAlert](int result) {
            if (safeThis != nullptr && safeAlert != nullptr && result == 1) {
              juce::String newName = safeAlert->getTextEditorContents("name").trim();
              if (newName.isNotEmpty()) {
                safeThis->engine.renameScene(idx, newName);
                safeThis->refreshSnapshotRail();
              }
            }
          }),
      true);
}

void MainComponent::promptLearnSnapshotMidi(int idx) {
  if (idx < 0 || idx >= engine.getNumScenes())
    return;
  if (sceneLearnAlert != nullptr) {
    sceneLearnAlert->exitModalState(0);
    sceneLearnAlert = nullptr;
  }
  auto *alert = new juce::AlertWindow(
      "Snapshot MIDI Learn",
      "Send a Program Change from your controller for \"" + engine.getSceneName(idx) + "\"...",
      juce::AlertWindow::InfoIcon);
  alert->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));

  sceneMidiLearnArmed.store(idx, std::memory_order_release);
  juce::Component::SafePointer<MainComponent> safeThis(this);
  alert->enterModalState(
      true, juce::ModalCallbackFunction::create([safeThis](int) {
        if (safeThis != nullptr)
          safeThis->sceneMidiLearnArmed.store(-1, std::memory_order_release);
      }),
      true);
  sceneLearnAlert = alert;
}

void MainComponent::showSnapshotContextMenu(int idx, juce::Component* target) {
  if (idx < 0 || idx >= engine.getNumScenes())
    return;
  juce::PopupMenu menu;
  menu.addSectionHeader("SNAPSHOT " + juce::String(idx + 1) + ": " + engine.getSceneName(idx));
  menu.addItem(1, "Update from Current");
  menu.addItem(2, "Rename...");

  juce::PopupMenu colorMenu;
  int palCount = 0;
  const auto *pal = Fanfare::getSnapshotPalette(palCount);
  const juce::uint32 curCol = engine.getSceneColor(idx);
  for (int c = 0; c < palCount; ++c) {
    colorMenu.addItem(100 + c, pal[c].label, true, curCol == pal[c].argb);
  }
  menu.addSubMenu("Color", colorMenu);
  menu.addSeparator();

  int currentPC = engine.getSceneMidiPC(idx);
  if (currentPC >= 0) {
    int currentCh = engine.getSceneMidiChannel(idx);
    juce::String info = "MIDI Trigger: PC " + juce::String(currentPC);
    if (currentCh > 0)
      info += " / Ch " + juce::String(currentCh);
    menu.addItem(-1, info, false, false);
  }
  menu.addItem(3, "Assign MIDI Trigger (Learn)...");
  if (currentPC >= 0)
    menu.addItem(4, "Clear MIDI Trigger");
  const auto onLoadActions = engine.getSceneOnLoadMidi(idx);
  menu.addItem(6, onLoadActions.empty()
                      ? juce::String("On-Load MIDI Out...")
                      : ("On-Load MIDI Out (" + juce::String((int)onLoadActions.size()) + ")..."));

  if (engine.getNumScenes() > 1) {
    menu.addSeparator();
    menu.addItem(5, "Delete Snapshot");
  }

  juce::Component::SafePointer<MainComponent> safeThis(this);
  menu.showMenuAsync(
      juce::PopupMenu::Options{}.withTargetComponent(target),
      [safeThis, idx](int result) {
        if (safeThis == nullptr || result == 0)
          return;
        if (result == 1) {
          safeThis->engine.saveCurrentStateToScene(idx);
          safeThis->showSongStatus("SNAP UPDATED: " + safeThis->engine.getSceneName(idx));
        } else if (result == 2) {
          safeThis->promptRenameSnapshot(idx);
        } else if (result == 3) {
          safeThis->promptLearnSnapshotMidi(idx);
        } else if (result == 4) {
          safeThis->engine.clearSceneMidiTrigger(idx);
          safeThis->refreshSnapshotRail();
        } else if (result == 5) {
          safeThis->engine.deleteScene(idx);
          safeThis->refreshSnapshotRail();
        } else if (result == 6) {
          Fanfare::showOnLoadMidiDialog(safeThis.getComponent(), safeThis->engine, idx);
        } else if (result >= 100 && result < 120) {
          int palCount2 = 0;
          const auto *pal2 = Fanfare::getSnapshotPalette(palCount2);
          int ci = result - 100;
          if (ci >= 0 && ci < palCount2) {
            safeThis->engine.setSceneColor(idx, pal2[ci].argb);
            safeThis->refreshSnapshotRail();
          }
        }
      });
}

void MainComponent::updatePreloadStatus() {
  auto &sm = Fanfare::SetlistManager::getInstance();
  const auto preloadTarget = sm.getNextPreloadTarget();
  const int activeIdx = sm.getActiveIndex();
  const int nextIdx = sm.getStepIndex(1);
  prevSetlistBtn.setEnabled(sm.getStepIndex(-1) >= 0);
  nextSetlistBtn.setEnabled(nextIdx >= 0);

  for (int i = 0; i < queueButtons.size(); ++i) {
    const juce::File file(setupFilePaths[i]);
    queueButtons[i]->setAssignedFile(file);
    queueButtons[i]->setSlotStates(file != juce::File{} && file == currentRigFile,
                                     preloadTarget != juce::File{} && preloadTarget == file && sm.isPreloaded(),
                                     preloadTarget != juce::File{} && preloadTarget == file && sm.isPreloading());
  }

  const auto entries = sm.getEntries();
  for (int i = 0; i < sceneButtons.size() && i < (int)entries.size(); ++i) {
    const auto& file = entries[(size_t)i].file;
    sceneButtons[i]->setAssignedFile(file);
    sceneButtons[i]->setActive(i == activeIdx && file == currentRigFile);
    sceneButtons[i]->setPreloadState(i == nextIdx && sm.isPreloaded(),
                                     i == nextIdx && sm.isPreloading());
  }

  const bool missing = preloadTarget != juce::File{} && !preloadTarget.existsAsFile();
  const bool atEnd = preloadTarget == juce::File{} && activeIdx >= 0;
  juce::String capsule;
  auto colour = ThemeManager::get(Theme::Role::textDim);
  const auto name = preloadTarget.getFileNameWithoutExtension();
  if (missing) {
    capsule = "Missing: " + name;
    colour = ThemeManager::get(Theme::Role::danger);
  } else if (atEnd) {
    capsule = "End of setlist";
  } else if (nextIdx >= 0) {
    if (sm.isPreloading()) {
      capsule = "Next: " + name + " (loading...)";
      colour = ThemeManager::get(Theme::Role::warn);
    } else if (sm.isPreloaded()) {
      capsule = "Next ready: " + name;
      colour = ThemeManager::get(Theme::Role::ok);
    } else if (sm.isPreloadFailed()) {
      capsule = "Next: " + name + " (preload failed)";
      colour = ThemeManager::get(Theme::Role::danger);
    } else {
      capsule = "Next: " + name;
    }
  }

  const bool wasVisible = nextUpLabel.isVisible();
  nextUpLabel.setText(capsule, juce::dontSendNotification);
  nextUpLabel.setColour(juce::Label::textColourId, colour);
  nextUpLabel.setVisible(capsule.isNotEmpty());
  if (wasVisible != nextUpLabel.isVisible())
    resized();

  if (songStatusHoldUntil > juce::Time::getCurrentTime()) {
    preloadStatusLabel.setText(heldSongStatus, juce::dontSendNotification);
    preloadStatusLabel.setVisible(true);
  } else {
    heldSongStatus.clear();
    preloadStatusLabel.setText(capsule, juce::dontSendNotification);
    preloadStatusLabel.setColour(juce::Label::textColourId, colour);
    preloadStatusLabel.setVisible(capsule.isNotEmpty());
  }
}


void MainComponent::loadRigAsync(const juce::File &file,
                                 int buttonIndexForHighlight,
                                 std::optional<juce::Uuid> targetEntry) {
  if (missingPluginsToast)
    missingPluginsToast.reset();
  if (!transitioner || transitioner->isBusy() || songLoadScheduled) {
    juce::AlertWindow::showMessageBoxAsync(
        juce::MessageBoxIconType::InfoIcon, "Transition Busy",
        "A song transition is currently in progress. Please wait.");
    return;
  }

  songLoadScheduled = true;
  const auto cancelledBeforeStart = std::make_shared<bool>(false);
  closeAllPluginWindows();
  closeNoteRangeOverlay();
  Fanfare::SetlistManager::getInstance().prepareForRigLoad(file);
  SaveHistory::snapshotBeforeLoadAsync(file);
  showLoadingOverlay("SWITCHING SONG",
                     "Loading " + file.getFileNameWithoutExtension() + "...");
  if (loadingOverlay) {
    juce::Component::SafePointer<MainComponent> cancelSafeThis(this);
    loadingOverlay->setOnCancel([cancelSafeThis, cancelledBeforeStart]() {
      if (cancelSafeThis == nullptr || !cancelSafeThis->transitioner)
        return;
      if (cancelSafeThis->songLoadScheduled)
        *cancelledBeforeStart = true;
      else
        cancelSafeThis->transitioner->requestCancel();
    });
  }

  int highlight = buttonIndexForHighlight;

  // Defer the transition slightly to guarantee that the message thread paints
  // the LoadingOverlay before heavy VST builds block the event loop.
  juce::Component::SafePointer<MainComponent> safeThis(this);
  juce::Timer::callAfterDelay(50, [safeThis, file, highlight, targetEntry,
                                   cancelledBeforeStart]() {
    if (safeThis == nullptr || !safeThis->transitioner)
      return;
    safeThis->songLoadScheduled = false;
    if (*cancelledBeforeStart) {
      safeThis->hideLoadingOverlay();
      Fanfare::SetlistManager::getInstance().finishRigLoad();
      safeThis->showSongStatus("SONG: Switch cancelled");
      return;
    }

    safeThis->transitioner->transitionToFile(
        file,
        Fanfare::RigTransitioner::Callbacks{
            [safeThis](juce::String progress) {
              if (safeThis != nullptr)
                safeThis->setLoadingMessage(progress);
            },
            [safeThis, highlight, file, targetEntry,
             fileName = file.getFileNameWithoutExtension()](
                const Fanfare::RigTransitioner::Result &result) {
              using Outcome = Fanfare::RigTransitioner::Outcome;
              using PreviousRack = Fanfare::RigTransitioner::PreviousRack;
              juce::ignoreUnused(highlight);
              if (safeThis == nullptr)
                return;
              safeThis->hideLoadingOverlay();
              safeThis->closeOrphanedPluginWindows();
              if (result.outcome == Outcome::applied) {
                safeThis->suppressGlitchDetectionForMs(500);
                safeThis->glitchTelemetry.resetUnderrunCounts();
                safeThis->currentRigFile = file;
                safeThis->rememberLastSong(file);
                Fanfare::RecentSongs::record(file);
                safeThis->setupNameLabel.setText(fileName,
                                                 juce::dontSendNotification);
                safeThis->freshBuildToggle.setToggleState(
                    safeThis->engine.isCurrentRigFreshBuild(),
                    juce::dontSendNotification);
                for (auto *comp : safeThis->rackSlotComponents) {
                  comp->updateOutputSelector();
                  comp->repaint();
                }
                safeThis->repaint();
                safeThis->refreshSceneButtons();
                safeThis->refreshSnapshotRail();
                safeThis->engine.fireSongOnLoadMidi();
                if (safeThis->autoCollapseToggle.getToggleState()) {
                  safeThis->syncVisibleStripsToRig(true);
                  safeThis->updateStripCollapseStates();
                } else {
                  safeThis->syncVisibleStripsToRig(true);
                  for (auto *comp : safeThis->rackSlotComponents)
                    comp->setCollapsed(false);
                  safeThis->resized();
                }
                safeThis->showSongStatus("SONG: " + result.message);

                if (!result.failedPlugins.empty()) {
                  safeThis->showMissingPluginsWarning(result.failedPlugins);
                }

                auto &sm = Fanfare::SetlistManager::getInstance();
                sm.setPlayingFile(file);
                if (targetEntry)
                  sm.setActiveEntry(*targetEntry);
                sm.finishRigLoad();
                safeThis->updatePreloadStatus();
                safeThis->persistSetlistSession();
              } else {
                auto &sm = Fanfare::SetlistManager::getInstance();
                juce::String recovery = "The current song is unchanged.";
                if (result.previousRack != PreviousRack::retained) {
                  // Keep the cursor and startup path as recovery references.
                  // The old song can no longer be presented as the playing song.
                  sm.setPlayingFile({});
                  safeThis->currentRigFile = juce::File{};
                  safeThis->setupNameLabel.setText("No song loaded",
                                                   juce::dontSendNotification);
                  safeThis->syncVisibleStripsToRig(true);
                  safeThis->refreshSceneButtons();
                  safeThis->repaint();
                  recovery = result.previousRack == PreviousRack::cleared
                      ? "Clean Slate cleared the previous instrument and effect rack. Reopen a song to restore its rack."
                      : "The state of the rack could not be confirmed. Reopen a song to restore its rack.";
                }
                sm.finishRigLoad();
                if (result.outcome == Outcome::cancelled &&
                    result.previousRack == PreviousRack::retained) {
                  safeThis->showSongStatus("SONG: Switch cancelled (current song unchanged)");
                } else {
                  const bool cancelled = result.outcome == Outcome::cancelled;
                  auto options = juce::MessageBoxOptions()
                      .withIconType(juce::MessageBoxIconType::WarningIcon)
                      .withTitle(cancelled ? "Song Load Cancelled" : "Song Load Failed");
                  if (cancelled) {
                    options = options.withMessage(recovery);
                  } else {
                    options = options.withMessage(result.message + "\n\n" + recovery +
                        " Open Rig Doctor to diagnose and repair this setup?")
                        .withButton("Open Rig Doctor");
                  }
                  juce::AlertWindow::showAsync(options.withButton("Close"),
                      [safeThis, file, cancelled](int choice) {
                        if (!cancelled && choice == 1 && safeThis != nullptr)
                          safeThis->showRigDoctorModal(file);
                      });
                }
                LOG_INFO("Rig transition did not apply: " + fileName + " - " + result.message);
              }
            }});
  });
}

void MainComponent::assignJsonToButton(int buttonIndex) {
  if (buttonIndex < 0 || buttonIndex >= numSetupButtons)
    return;
  auto setupsDir = Fanfare::RigLibrary::getSongsDirectory();
  setupsDir.createDirectory();

  auto chooser = std::make_shared<juce::FileChooser>("Select JSON Song File",
                                                     setupsDir, "*.json");

  juce::Component::SafePointer<MainComponent> safeThis(this);
  chooser->launchAsync(
      juce::FileBrowserComponent::openMode |
          juce::FileBrowserComponent::canSelectFiles,
      [safeThis, buttonIndex, chooser](const juce::FileChooser &fc) {
        if (safeThis == nullptr || buttonIndex < 0 ||
            buttonIndex >= numSetupButtons)
          return;
        auto file = fc.getResult();
        if (file.existsAsFile()) {
          safeThis->setupFilePaths[buttonIndex] = file.getFullPathName();
          safeThis->saveButtonMappings();
          safeThis->updatePreloadStatus();
        }
      });
}

void MainComponent::saveButtonMappings() {
  auto mappingsFile = Fanfare::RigLibrary::buttonMappingsFile();
  mappingsFile.getParentDirectory().createDirectory();

  auto *root = new juce::DynamicObject();
  juce::Array<juce::var> paths;
  for (int i = 0; i < numSetupButtons; ++i) {
    paths.add(setupFilePaths[i]);
  }
  root->setProperty("buttons", paths);

  mappingsFile.replaceWithText(juce::JSON::toString(juce::var(root)));
}

void MainComponent::loadButtonMappings() {
  auto mappingsFile = Fanfare::RigLibrary::buttonMappingsFile();

  auto json = juce::JSON::parse(mappingsFile.loadFileAsString());
  juce::StringArray legacyShortcuts, legacySetlist;
  if (const auto* arr = json.getProperty("buttons", {}).getArray()) {
    for (int i = 0; i < juce::jmin(arr->size(), numSetupButtons); ++i) {
      setupFilePaths[i] = arr->getReference(i).toString();
      if (setupFilePaths[i].isNotEmpty())
        legacyShortcuts.add(setupFilePaths[i]);
    }
  }
  if (const auto* arr = json.getProperty("sceneButtons", {}).getArray()) {
    for (const auto& value : *arr)
      if (value.toString().isNotEmpty())
        legacySetlist.add(value.toString());
  }

  auto& list = Fanfare::SetlistManager::getInstance();
  if (!restoreSetlistSession())
    list.importAssignments(legacySetlist.isEmpty() ? legacyShortcuts : legacySetlist);
  refreshSceneButtons();
  updatePreloadStatus();
}


void MainComponent::loadRigFile(int index) {
  if (index < 0 || index >= numSetupButtons)
    return;
  currentSetupIndex = index;
  if (setupFilePaths[index].isEmpty()) {
    assignJsonToButton(index);
    return;
  }

  juce::File file(setupFilePaths[index]);
  loadRigAsync(file, index);
}

void MainComponent::loadRigFromFile(const juce::File &file,
                                    int targetSetlistIndex) {
  if (!file.existsAsFile()) {
    if (targetSetlistIndex >= 0)
      showSongStatus("Missing setlist song: " + file.getFileNameWithoutExtension());
    return;
  }
  auto entry = Fanfare::SetlistManager::getInstance().getEntry(targetSetlistIndex);
  loadRigAsync(file, -1, entry && entry->file == file ? std::optional(entry->id)
                                                    : std::nullopt);
}


void MainComponent::rememberLastSong(const juce::File &file) {
  if (file == juce::File{} || !file.existsAsFile())
    return;
  Fanfare::AppSettings::getInstance().setString("lastSongPath",
                                                file.getFullPathName());
}

bool MainComponent::reopenLastSongOnStartup() {
  auto &settings = Fanfare::AppSettings::getInstance();
  if (!settings.getBool("reopenLastSong", true))
    return false;
  const auto path = settings.getString("lastSongPath", {});
  if (path.isEmpty())
    return false;
  const juce::File file(path);
  if (!file.existsAsFile())
    return false;
  LOG_INFO("Reopening last song: " + file.getFullPathName());
  auto& list = Fanfare::SetlistManager::getInstance();
  const int row = list.getActiveIndex();
  const auto entry = list.getEntry(row);
  loadRigFromFile(file, entry && entry->file == file ? row : -1);
  return true;
}

void MainComponent::persistSetlistSession() {
  const auto state = Fanfare::SetlistManager::getInstance().sessionState();
  if (state != storedSetlistSession
      && Fanfare::AppSettings::getInstance().setString("setlistSession", state))
    storedSetlistSession = state;
}

bool MainComponent::restoreSetlistSession() {
  storedSetlistSession = Fanfare::AppSettings::getInstance().getString("setlistSession");
  return Fanfare::SetlistManager::getInstance().restoreSession(storedSetlistSession);
}

void MainComponent::saveSetToFile() {
  fileChooser = std::make_unique<juce::FileChooser>(
      "Save Set...", Fanfare::RigLibrary::getSetsDirectory(), "*.orset");
  juce::Component::SafePointer<MainComponent> safeThis(this);
  fileChooser->launchAsync(
      juce::FileBrowserComponent::saveMode |
          juce::FileBrowserComponent::canSelectFiles,
      [safeThis](const juce::FileChooser &fc) {
        if (safeThis == nullptr)
          return;
        auto file = fc.getResult();
        if (file == juce::File{})
          return;
        if (file.getFileExtension() != ".orset")
          file = file.withFileExtension(".orset");

        juce::DynamicObject::Ptr obj = new juce::DynamicObject();
        for (int i = 0; i < numSetupButtons; ++i) {
          if (!safeThis->setupFilePaths[i].isEmpty())
            obj->setProperty("setup_" + juce::String(i),
                             safeThis->setupFilePaths[i]);
        }

        SaveHistory::recordSave(file);
        const juce::String json = juce::JSON::toString(juce::var(obj.get()));
        if (Fanfare::RigSerializer::save(file, json)) {
          SaveHistory::recordSave(file);
        } else {
          juce::AlertWindow::showMessageBoxAsync(
              juce::MessageBoxIconType::WarningIcon, "Save Failed",
              "Could not save queue map to:\n" + file.getFullPathName());
        }
      });
}

void MainComponent::loadSetFromFile() {
  fileChooser = std::make_unique<juce::FileChooser>(
      "Load Set...", Fanfare::RigLibrary::getSetsDirectory(), "*.orset");
  juce::Component::SafePointer<MainComponent> safeThis(this);
  fileChooser->launchAsync(juce::FileBrowserComponent::openMode |
                               juce::FileBrowserComponent::canSelectFiles,
                           [safeThis](const juce::FileChooser &fc) {
                             if (safeThis != nullptr)
                               safeThis->applySetlistFromFile(fc.getResult());
                           });
}

// Apply a .orset setlist to the setup buttons (assigns song paths, colors
// them green/grey, persists the button mappings). Shared between the file-
// chooser path and the library sidebar.
void MainComponent::applySetlistFromFile(const juce::File &file) {
  if (!file.existsAsFile())
    return;
  SaveHistory::snapshotBeforeLoadAsync(file);
  auto json = juce::JSON::parse(file);
  auto *obj = json.getDynamicObject();
  if (!obj)
    return;
  for (int i = 0; i < numSetupButtons; ++i)
    setupFilePaths[i] = obj->getProperty("setup_" + juce::String(i)).toString();
  saveButtonMappings();
  refreshSceneButtons();
  updatePreloadStatus();
}

void MainComponent::loadSetFile(const juce::File &file) {
  applySetlistFromFile(file);
}

void MainComponent::updateSetupButtonLabels() {
  // Empty
}

// Loading overlay helpers (recovered after MainComponent.cpp truncation)
void MainComponent::resetToNewSong() {
  bool anyLoaded = false;
  for (int i = 0; i < engine.getNumSlots() && !anyLoaded; ++i)
    if (auto *s = engine.getSlot(i))
      for (int c = 0; c < RackSlot::kMaxChainSlots; ++c)
        if (s->getPluginInstance(c) != nullptr || s->isChainSlotMidiOut(c) ||
            s->isChainSlotSynth(c) || s->isChainSlotFm(c) ||
            s->isChainSlotB3(c) || s->isChainSlotEp(c) ||
            s->isChainSlotPedalboard(c))
          anyLoaded = true;
  for (int i = 0; i < 3 && !anyLoaded; ++i)
    if (!engine.getMasterPluginName(true, i).isEmpty() ||
        !engine.getMasterPluginName(false, i).isEmpty())
      anyLoaded = true;

  auto performReset = [this] {
    closeAllPluginWindows();
  closeNoteRangeOverlay();
    engine.clearAllRacks();
    engine.resetScenesToDefault();
    currentRigFile = juce::File{};
    Fanfare::SetlistManager::getInstance().setPlayingFile({});
    currentSetupIndex = -1;
    setupNameLabel.setText("Untitled song", juce::dontSendNotification);
    for (int i = 0; i < engine.getNumSlots(); ++i) {
      if (auto *s = engine.getSlot(i)) {
        if (i == 0)
          s->setName("Monitor In");
        else if (i == 1)
          s->setName("Keyboard");
        else
          s->setName("Slot " + juce::String(i + 1));
      }
    }
    for (auto *c : rackSlotComponents) {
      c->updateOutputSelector();
      c->repaint();
    }
    refreshSceneButtons();
    refreshSnapshotRail();
    updatePreloadStatus();
    syncVisibleStripsToRig(true);
    resized();
    repaint();
  };

  if (!anyLoaded) {
    performReset();
    return;
  }

  juce::Component::SafePointer<MainComponent> safeThis(this);
  juce::AlertWindow::showAsync(
      juce::MessageBoxOptions()
          .withIconType(juce::MessageBoxIconType::QuestionIcon)
          .withTitle("New song")
          .withMessage("Start a new empty song? Currently loaded plugins will "
                       "be unloaded.")
          .withButton("New song")
          .withButton("Cancel"),
      [safeThis, performReset](int result) {
        if (result == 1 && safeThis != nullptr)
          performReset();
      });
}

bool MainComponent::saveRigToFile(const juce::File &targetFile) {
  if (targetFile == juce::File())
    return false;
  juce::File file = (targetFile.getFileExtension() == ".json")
                        ? targetFile
                        : targetFile.withFileExtension(".json");

  juce::String json = engine.exportRigToJson();
  SaveHistory::recordSave(file);
  if (Fanfare::RigSerializer::save(file, json)) {
    currentRigFile = file;
    Fanfare::SetlistManager::getInstance().setPlayingFile(file);
    rememberLastSong(file);
    setupNameLabel.setText(file.getFileNameWithoutExtension(),
                           juce::dontSendNotification);
    Fanfare::RecentSongs::record(file);
    LOG_INFO("Rig saved to: " + file.getFullPathName());
    return true;
  }
  LOG_ERROR("Failed to save rig to: " + file.getFullPathName());
  return false;
}

void MainComponent::saveCurrentSong() {
  if (currentRigFile != juce::File() &&
      currentRigFile.getFullPathName().isNotEmpty()) {
    if (confirmOverwriteOnSave && currentRigFile.existsAsFile()) {
      const juce::File target = currentRigFile;
      juce::Component::SafePointer<MainComponent> safeThis(this);
      juce::AlertWindow::showAsync(
          juce::MessageBoxOptions()
              .withIconType(juce::MessageBoxIconType::QuestionIcon)
              .withTitle("Overwrite Song?")
              .withMessage("Overwrite \"" + target.getFileNameWithoutExtension() +
                           "\" with the current rig?")
              .withButton("Overwrite")
              .withButton("Save As...")
              .withButton("Cancel"),
          [safeThis, target](int result) {
            if (safeThis == nullptr)
              return;
            if (result == 1)
              safeThis->saveRigToFile(target);
            else if (result == 2)
              safeThis->saveSongAs();
          });
      return;
    }
    saveRigToFile(currentRigFile);
    return;
  }
  saveSongAs();
}

void MainComponent::saveSongAs() {
  juce::File initialTarget =
      (currentRigFile != juce::File() &&
       currentRigFile.getFullPathName().isNotEmpty())
          ? currentRigFile
          : Fanfare::RigLibrary::getSongsDirectory();
  auto chooser = std::make_shared<juce::FileChooser>(
      "Save Song Configuration", initialTarget, "*.json");

  juce::Component::SafePointer<MainComponent> safeThis(this);
  chooser->launchAsync(
      juce::FileBrowserComponent::saveMode |
          juce::FileBrowserComponent::canSelectFiles,
      [safeThis, chooser](const juce::FileChooser &fc) {
        if (safeThis == nullptr)
          return;
        auto file = fc.getResult();
        if (file != juce::File())
          safeThis->saveRigToFile(file);
      });
}
