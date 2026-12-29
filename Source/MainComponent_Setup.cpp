// MainComponent_Setup.cpp - part of MainComponent (mechanical split, see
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

#include "I18n.h"
#include "MixerStripLabels.h"

#include "CCMappingComponent.h"
#include "FanfareLogoData.h"
#include "HelpLauncher.h"
#include "MainComponent.h"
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

#ifdef FANFARE_WITH_SPARKLE
#include "SparkleUpdater.h"
#endif

void MainComponent::setupSlotComponents() {
  // Build input selector data: No Input (-1 -> id 1), Stereo pairs (1002 + hw), Mono (2 + hw)
  std::vector<std::pair<juce::String, int>> inputItems;
  inputItems.push_back({"No Input", 1});
  auto *device = deviceManager.getCurrentAudioDevice();
  if (device != nullptr) {
    auto inputs = device->getInputChannelNames();
    for (int hw = 0; hw + 1 < inputs.size(); hw += 2) {
      inputItems.push_back(
          {"In " + juce::String(hw + 1) + "+" + juce::String(hw + 2) + " (Stereo)",
           1002 + hw});
    }
    for (int hw = 0; hw < inputs.size(); ++hw) {
      inputItems.push_back(
          {"In " + juce::String(hw + 1) + ": " + inputs[hw] + " (Mono)",
           2 + hw});
    }
  }

  rackStripContainer.setOpaque(false);
  rackViewport.setViewedComponent(&rackStripContainer, false);
  addStripColumn.owner = this;
  addStripColumn.setMouseCursor(juce::MouseCursor::PointingHandCursor);
  addStripColumn.setTooltip(TR_ID("tooltip:strip_visibility", "Right-click for strip visibility options."));
  rackStripContainer.addAndMakeVisible(addStripColumn);
  engine.setActiveSlotLimit(visibleChannelStrips + 1);
  rackViewport.setScrollBarsShown(false, false);
  rackViewport.onVisibleAreaChanged = [this](const juce::Rectangle<int> &vis) {
    rackHScrollBar.setCurrentRange((double)vis.getX(), (double)vis.getWidth(),
                                   juce::dontSendNotification);
    if (stripRulerBar.isVisible())
      stripRulerBar.repaint();
  };
  addAndMakeVisible(rackViewport);

  stripRulerBar.owner = this;
  addChildComponent(stripRulerBar);

  rackScrollListener.owner = this;
  rackHScrollBar.setAutoHide(false);
  rackHScrollBar.addListener(&rackScrollListener);
  addChildComponent(rackHScrollBar);

  Fanfare::setButtonRole(rackScrollLeftBtn, Fanfare::ButtonRole::Standard);
  rackScrollLeftBtn.setTooltip("Scroll channel strips left (Tip: mousewheel "
                               "over strip headers also pans horizontally)");
  rackScrollLeftBtn.setRepeatSpeed(280, 75);
  rackScrollLeftBtn.onClick = [this] {
    scrollRackBy(-juce::jmax(160, preferredExpandedWidth * 2));
  };
  addChildComponent(rackScrollLeftBtn);

  Fanfare::setButtonRole(rackScrollRightBtn, Fanfare::ButtonRole::Standard);
  rackScrollRightBtn.setTooltip("Scroll channel strips right (Tip: mousewheel "
                                "over strip headers also pans horizontally)");
  rackScrollRightBtn.setRepeatSpeed(280, 75);
  rackScrollRightBtn.onClick = [this] {
    scrollRackBy(juce::jmax(160, preferredExpandedWidth * 2));
  };
  addChildComponent(rackScrollRightBtn);

  for (int i = 0; i < engine.getNumSlots(); ++i) {
    auto *slot = engine.getSlot(i);
    auto *comp = new RackSlotComponent(*slot, i, boutiqueLookAndFeel);

    comp->getStripTargetLabel = [this](int idx) {
      if (auto *s = engine.getSlot(idx))
        return Fanfare::mixerStripTargetLabel(idx, s->getName(), s->isNameAuto());
      return Fanfare::mixerStripPositionLabel(idx);
    };

    comp->onRename = [this]() {
      saveButtonMappings();
      for (auto *c : rackSlotComponents) {
        c->updateOutputSelector();
      }
      resized();
    };

    // Populate Input Selector
    auto &selector = comp->getInputSelector();
    selector.clear(juce::dontSendNotification);
    for (const auto &item : inputItems) {
      selector.addItem(item.first, item.second);
    }
    comp->updateInputSelector();

    // Specialized modes
    bool isMonitorIn = (i == 0); // First slot is Monitor In
    bool isAccordion = (slot->getName() == "Accordion");
    comp->setSpecialModes(isMonitorIn, isAccordion, false);
    if (isMonitorIn)
      comp->setCollapsed(true);

    auto wireB3Ext = [this, i, slot](int chIdx) {
      if (b3Overlay == nullptr || slot == nullptr)
        return;
      juce::Component::SafePointer<MainComponent> safeThis(this);
      b3Overlay->onPickExtPlugin = [safeThis, i, chIdx, slot](
                                       int extSlot,
                                       const juce::Rectangle<int> &anchor) {
        if (safeThis == nullptr)
          return;
        juce::PopupMenu menu;
        menu.addSectionHeader(extSlot == 0
                                  ? "External Sat / Comp VST3 (Pre-Leslie)"
                                  : "External Leslie / Rotary VST3");
        if (safeThis->engine.getNumAvailablePlugins() == 0) {
          menu.addItem(-3, "Scan for VST3 Plugins...");
        } else {
          const juce::String curPath =
              slot->getB3Organ(chIdx).getExtPluginPath(extSlot);
          for (int p = 0; p < safeThis->engine.getNumAvailablePlugins(); ++p) {
            const bool isCur =
                curPath.isNotEmpty() &&
                curPath == safeThis->engine.getAvailablePluginPath(p);
            menu.addItem(p + 1, safeThis->engine.getAvailablePluginName(p),
                         true, isCur);
          }
        }
        menu.addSeparator();
        menu.addItem(-1, "(None - Use Built-In)");
        menu.showMenuAsync(
            juce::PopupMenu::Options().withTargetScreenArea(anchor),
            [safeThis, i, chIdx, extSlot, slot](int result) {
              if (safeThis == nullptr || result == 0)
                return;
              if (result == -3) {
                if (safeThis->scanButton.onClick)
                  safeThis->scanButton.onClick();
                return;
              }
              if (auto *oldInst =
                      slot->getB3Organ(chIdx).getExtPluginInstance(extSlot)) {
                safeThis->closePluginWindowForInstance(oldInst);
              }
              if (result > 0) {
                safeThis->loadingOverlay.reset(new LoadingOverlay());
                safeThis->addAndMakeVisible(safeThis->loadingOverlay.get());
                safeThis->loadingOverlay->setBounds(safeThis->getLocalBounds());
              }
              safeThis->engine.loadPluginIntoB3ExtSlot(
                  i, chIdx, extSlot, result > 0 ? (result - 1) : -1,
                  [safeThis](bool ok, const juce::String &err) {
                    if (safeThis == nullptr)
                      return;
                    safeThis->loadingOverlay.reset();
                    if (!ok) {
                      juce::AlertWindow::showMessageBoxAsync(
                          juce::MessageBoxIconType::WarningIcon,
                          "Doo-B External VST3 Load Failed", err);
                    } else if (safeThis->b3Overlay != nullptr) {
                      safeThis->b3Overlay->refreshExtPluginLabels();
                    }
                  });
            });
      };

      b3Overlay->onOpenExtEditor = [safeThis, chIdx, slot](int extSlot) {
        if (safeThis == nullptr)
          return;
        if (auto *pi = slot->getB3Organ(chIdx).getExtPluginInstance(extSlot)) {
          safeThis->openExternalPluginEditor(
              pi, (extSlot == 0 ? "Doo-B Sat: " : "Doo-B Leslie: ") + pi->getName());
        }
      };
    };

    // Safe clear-layer helper (shared by right-click "Remove / Clear layer" and Plugin Picker)
    comp->onClearLayer = [this, i, slot, comp](int chainIndex) {
      closeFloatingWindowFor(synthOverlay.get());
      synthOverlay.reset();
      closeFloatingWindowFor(fmOverlay.get());
      fmOverlay.reset();
      b3Overlay.reset();
      epOverlay.reset();
      pedalboardOverlay.reset();
      if (slot == nullptr)
        return;
      if (auto *oldInstance = slot->getPluginInstance(chainIndex))
        closePluginWindowForInstance(oldInstance);
      engine.clearSlotChainMidiOut(i, chainIndex);
      slot->clearChainSlotSynth(chainIndex);
      slot->clearChainSlotFm(chainIndex);
      slot->clearChainSlotB3(chainIndex);
      slot->clearChainSlotEp(chainIndex);
      slot->clearChainSlotPedalboard(chainIndex);
      std::vector<std::unique_ptr<juce::AudioPluginInstance>> displaced;
      {
        juce::ScopedLock sl(engine.getCallbackLock());
        slot->setPluginInChain(chainIndex, nullptr, &displaced);
      }
      for (auto &oldPlug : displaced) {
        if (oldPlug) {
          if (engine.onBeforePluginDestroyed)
            engine.onBeforePluginDestroyed(oldPlug.get());
          FanfareLog::safeExecutePluginCall([&]() {
            oldPlug->releaseResources();
            oldPlug.reset();
          }, "unloaded plugin releaseResources/reset");
        }
      }
      slot->refreshAutoNameIfSoleInstrument("Slot " + juce::String(i + 1));
      comp->repaint();
    };

    // Plugin selection overlay callback (searchable, filterable by manufacturer / type)
    comp->onShowPluginMenu = [this, i, slot, comp,
                              isMonitorIn, wireB3Ext](int chainIndex) {
      juce::Component::SafePointer<MainComponent> safeThis(this);
      juce::Component::SafePointer<RackSlotComponent> safeComp(comp);

      juce::String currentName;
      if (slot != nullptr) {
        if (slot->isChainSlotSynth(chainIndex)) currentName = "Hairspray Polysynth";
        else if (slot->isChainSlotFm(chainIndex)) currentName = "Poloshirt FM";
        else if (slot->isChainSlotB3(chainIndex)) currentName = "Doo-B Organ";
        else if (slot->isChainSlotEp(chainIndex)) currentName = "HotelBar Electric Piano";
        else if (slot->isChainSlotGrand73(chainIndex)) currentName = "Grand 73";
        else if (slot->isChainSlotSoundFont(chainIndex)) currentName = "Quadra";
        else if (slot->isChainSlotPedalboard(chainIndex)) currentName = "Pedalboard FX Chain";
        else if (slot->isChainSlotMidiOut(chainIndex)) currentName = "MIDI OUT";
        else currentName = slot->getPluginName(chainIndex);
      }
      const bool hasExisting = currentName.isNotEmpty();

      Fanfare::PluginPickerOverlay::Callbacks cbs;
      cbs.onSelectBuiltin = [safeThis, i, slot, safeComp, chainIndex, wireB3Ext](int result) {
        if (safeThis == nullptr || slot == nullptr)
          return;
        auto dismissBuiltinOverlays = [&]() {
          safeThis->closeFloatingWindowFor(safeThis->synthOverlay.get());
          safeThis->synthOverlay.reset();
          safeThis->closeFloatingWindowFor(safeThis->fmOverlay.get());
          safeThis->fmOverlay.reset();
          safeThis->b3Overlay.reset();
          safeThis->epOverlay.reset();
          safeThis->soundFontOverlay.reset();
          safeThis->soundsOverlay.reset();
          safeThis->pedalboardOverlay.reset();
        };
        dismissBuiltinOverlays();

        auto ensureExpanded = [&]() {
          if (safeComp != nullptr) {
            if (safeComp->getIsCollapsed()) {
              safeComp->setCollapsed(false);
              safeThis->resized();
            }
            safeComp->repaint();
          }
        };

        if (result == -10) {
          Fanfare::Sounds::Ui::SoundsBrowser::Callbacks scbs;
          scbs.onSoundLoaded = [ensureExpanded] { ensureExpanded(); };
          scbs.onEditActiveEngine = [safeComp, chainIndex] {
            if (safeComp != nullptr && safeComp->onOpenEditor)
              safeComp->onOpenEditor(chainIndex);
          };
          scbs.onOpenSoundLibrary = [safeThis] {
            if (safeThis != nullptr)
              safeThis->showSoundLibraryOverlay();
          };
          scbs.onClose = [safeThis] {
            if (safeThis != nullptr) {
              safeThis->soundsOverlay.reset();
              safeThis->resized();
            }
          };
          safeThis->soundsOverlay = std::make_unique<Fanfare::Sounds::Ui::SoundsBrowser>(
              *slot, chainIndex, Fanfare::SoundLibraryStore::getInstance().libraryRoot(),
              std::move(scbs));
          safeThis->addAndMakeVisible(safeThis->soundsOverlay.get());
          safeThis->soundsOverlay->updateForHostBounds(safeThis->getLocalBounds());
          return;
        }

        if (auto *oldInstance = slot->getPluginInstance(chainIndex))
          safeThis->closePluginWindowForInstance(oldInstance);
        safeThis->engine.clearSlotChainMidiOut(i, chainIndex);

        if (result == -4) {
          slot->setChainSlotSynth(chainIndex, true);
          slot->refreshAutoNameIfSoleInstrument();
          ensureExpanded();
          safeThis->closeFloatingWindowFor(safeThis->synthOverlay.get());
          safeThis->synthOverlay.reset(new FanfareSynthComponent(
              *slot,
              [safeThis] {
                if (safeThis != nullptr) {
                  safeThis->closeFloatingWindowFor(safeThis->synthOverlay.get());
                  safeThis->synthOverlay.reset();
                  safeThis->resized();
                }
              },
              chainIndex));
          safeThis->wirePopOutButton("Hairspray - " + slot->getName(), safeThis->synthOverlay);
          safeThis->addAndMakeVisible(safeThis->synthOverlay.get());
          safeThis->synthOverlay->updateForHostBounds(safeThis->getLocalBounds());
        } else if (result == -5) {
          slot->setChainSlotFm(chainIndex, true);
          slot->refreshAutoNameIfSoleInstrument();
          ensureExpanded();
          safeThis->closeFloatingWindowFor(safeThis->fmOverlay.get());
          safeThis->fmOverlay.reset(new FmSynthComponent(
              *slot,
              [safeThis] {
                if (safeThis != nullptr) {
                  safeThis->closeFloatingWindowFor(safeThis->fmOverlay.get());
                  safeThis->fmOverlay.reset();
                  safeThis->resized();
                }
              },
              chainIndex));
          safeThis->wirePopOutButton("Poloshirt FM - " + slot->getName(), safeThis->fmOverlay);
          safeThis->addAndMakeVisible(safeThis->fmOverlay.get());
          safeThis->fmOverlay->updateForHostBounds(safeThis->getLocalBounds());
        } else if (result == -6) {
          slot->setChainSlotB3(chainIndex, true);
          slot->refreshAutoNameIfSoleInstrument();
          ensureExpanded();
          safeThis->closeFloatingWindowFor(safeThis->b3Overlay.get());
          safeThis->b3Overlay.reset(new B3OrganComponent(
              *slot,
              [safeThis] {
                if (safeThis != nullptr) {
                  safeThis->closeFloatingWindowFor(safeThis->b3Overlay.get());
                  safeThis->b3Overlay.reset();
                  safeThis->resized();
                }
              },
              chainIndex));
          safeThis->wirePopOutButton("Fanfare B3 - " + slot->getName(), safeThis->b3Overlay);
          safeThis->b3Overlay->onOpenNoteRange = [safeThis, slot, i, chainIndex] {
            if (safeThis != nullptr)
              safeThis->openNoteRangeOverlay(slot, i, chainIndex);
          };
          safeThis->b3Overlay->onOpenCCDialog = [safeThis, slot, safeComp] {
            if (safeThis == nullptr)
              return;
            showCCMappingWindow(safeThis.getComponent(), *slot, 0,
                                slot->getName());
          };
          if (safeComp != nullptr)
            safeThis->b3Overlay->onOpenMidiEffects = safeComp->onShowArpeggiator;
          wireB3Ext(chainIndex);
          safeThis->addAndMakeVisible(safeThis->b3Overlay.get());
          safeThis->b3Overlay->updateForHostBounds(safeThis->getLocalBounds());
        } else if (result == -7) {
          slot->setChainSlotEp(chainIndex, true);
          slot->refreshAutoNameIfSoleInstrument();
          ensureExpanded();
          safeThis->closeFloatingWindowFor(safeThis->epOverlay.get());
          safeThis->epOverlay.reset(new EpPianoComponent(
              *slot,
              [safeThis] {
                if (safeThis != nullptr) {
                  safeThis->closeFloatingWindowFor(safeThis->epOverlay.get());
                  safeThis->epOverlay.reset();
                  safeThis->resized();
                }
              },
              chainIndex));
          safeThis->wirePopOutButton("HotelBar EP - " + slot->getName(), safeThis->epOverlay);
          safeThis->addAndMakeVisible(safeThis->epOverlay.get());
          safeThis->epOverlay->updateForHostBounds(safeThis->getLocalBounds());
        } else if (result == -11) {
          slot->setChainSlotGrand73(chainIndex, true, juce::var(),
                                    Fanfare::SoundLibraryStore::getInstance().libraryRoot());
          slot->refreshAutoNameIfSoleInstrument();
          ensureExpanded();
          safeThis->closeFloatingWindowFor(safeThis->grand73Overlay.get());
          safeThis->grand73Overlay.reset(new Fanfare::Grand73Component(
              *slot,
              [safeThis] {
                if (safeThis != nullptr) {
                  safeThis->closeFloatingWindowFor(safeThis->grand73Overlay.get());
                  safeThis->grand73Overlay.reset();
                  safeThis->resized();
                }
              },
              chainIndex));
          safeThis->wirePopOutButton("Grand 73 - " + slot->getName(), safeThis->grand73Overlay);
          safeThis->addAndMakeVisible(safeThis->grand73Overlay.get());
          safeThis->grand73Overlay->updateForHostBounds(safeThis->getLocalBounds());
        } else if (result == -9) {
          slot->setChainSlotSoundFont(chainIndex, true);
          slot->refreshAutoNameIfSoleInstrument();
          ensureExpanded();
          safeThis->closeFloatingWindowFor(safeThis->soundFontOverlay.get());
          safeThis->soundFontOverlay.reset(new SoundFontComponent(
              *slot,
              [safeThis] {
                if (safeThis != nullptr) {
                  safeThis->closeFloatingWindowFor(safeThis->soundFontOverlay.get());
                  safeThis->soundFontOverlay.reset();
                  safeThis->resized();
                }
              },
              chainIndex));
          safeThis->wirePopOutButton("Quadra - " + slot->getName(), safeThis->soundFontOverlay);
          safeThis->addAndMakeVisible(safeThis->soundFontOverlay.get());
          safeThis->soundFontOverlay->setLibraryCallbacks(
              [safeThis] {
                if (safeThis != nullptr)
                  safeThis->showSoundLibraryOverlay();
              },
              [safeThis] {
                if (safeThis != nullptr)
                  safeThis->showSoundLibraryCloudWindow();
              });
          safeThis->soundFontOverlay->updateForHostBounds(safeThis->getLocalBounds());
        } else if (result == -8) {
          slot->setChainSlotPedalboard(chainIndex, true);
          slot->refreshAutoNameIfSoleInstrument();
          ensureExpanded();
          safeThis->openPedalboardOverlay(i, chainIndex);
        }
      };

      cbs.onSelectPluginIndex = [safeThis, i, slot, safeComp, chainIndex](int pluginIdx) {
        if (safeThis == nullptr)
          return;
        safeThis->closeFloatingWindowFor(safeThis->synthOverlay.get());
        safeThis->synthOverlay.reset();
        safeThis->closeFloatingWindowFor(safeThis->fmOverlay.get());
        safeThis->fmOverlay.reset();
        safeThis->b3Overlay.reset();
        safeThis->epOverlay.reset();
        safeThis->pedalboardOverlay.reset();
        if (slot != nullptr) {
          if (auto *oldInstance = slot->getPluginInstance(chainIndex))
            safeThis->closePluginWindowForInstance(oldInstance);
        }
        const juce::String pName = safeThis->engine.getAvailablePluginName(pluginIdx);
        safeThis->showLoadingOverlay(
            "LOADING PLUGIN",
            "Initializing " + (pName.isNotEmpty() ? pName : juce::String("plugin")) +
                "... (heavy VSTs may take a few seconds)");

        safeThis->engine.loadPluginIntoSlot(
            i, chainIndex, pluginIdx,
            [safeThis, safeComp](bool success, const juce::String &err) {
              if (safeThis == nullptr)
                return;
              safeThis->loadingOverlay.reset();
              if (!success)
                juce::AlertWindow::showMessageBoxAsync(
                    juce::MessageBoxIconType::WarningIcon,
                    "Plugin Load Failed", err);
              else if (safeComp != nullptr) {
                if (safeComp->getIsCollapsed()) {
                  safeComp->setCollapsed(false);
                  safeThis->resized();
                }
                safeComp->repaint();
              }
            });
      };

      cbs.onClearSlot = [safeComp, chainIndex]() {
        if (safeComp != nullptr && safeComp->onClearLayer)
          safeComp->onClearLayer(chainIndex);
      };

      cbs.onMidiOut = [safeThis, i, chainIndex]() {
        if (safeThis == nullptr) return;
        safeThis->closeFloatingWindowFor(safeThis->synthOverlay.get());
        safeThis->synthOverlay.reset();
        safeThis->closeFloatingWindowFor(safeThis->fmOverlay.get());
        safeThis->fmOverlay.reset();
        safeThis->b3Overlay.reset();
        safeThis->epOverlay.reset();
        safeThis->pedalboardOverlay.reset();
        safeThis->showSlotMidiOutDialog(i, chainIndex);
      };

      cbs.onOpenManager = [safeThis]() {
        if (safeThis != nullptr)
          safeThis->showPluginManagerOverlay();
      };

      cbs.onClose = [safeThis]() {
        if (safeThis != nullptr) {
          safeThis->pluginPickerOverlay.reset();
          safeThis->resized();
          safeThis->repaint();
        }
      };

      bool stripHasInstrument = false;
      if (slot != nullptr) {
        for (int layer = 0; layer < chainIndex; ++layer) {
          if (slot->isChainSlotSynth(layer) || slot->isChainSlotFm(layer) ||
              slot->isChainSlotB3(layer) || slot->isChainSlotEp(layer) ||
              slot->isChainSlotGrand73(layer) || slot->isChainSlotSoundFont(layer) ||
              slot->getPluginInstance(layer) != nullptr) {
            stripHasInstrument = true;
            break;
          }
        }
      }

      pluginPickerOverlay = std::make_unique<Fanfare::PluginPickerOverlay>(
          engine, chainIndex, !isMonitorIn, hasExisting, currentName,
          std::move(cbs), stripHasInstrument);
      addAndMakeVisible(pluginPickerOverlay.get());
      pluginPickerOverlay->setBounds(getLocalBounds());
      pluginPickerOverlay->toFront(true);
    };

    // MIDI OUT destination editor (reuses the slot's chain config + dialog)
    comp->onEditMidiOut = [this, i](int chainIndex) {
      showSlotMidiOutDialog(i, chainIndex);
    };

    // Editor open callback
    comp->onOpenEditor = [this, i, slot, comp, wireB3Ext](int chainIndex) {
      if (slot != nullptr && slot->isChainSlotSynth(chainIndex)) {
        closeFloatingWindowFor(synthOverlay.get());
        synthOverlay.reset(new FanfareSynthComponent(
            *slot,
            [this] {
              closeFloatingWindowFor(synthOverlay.get());
              synthOverlay.reset();
              resized();
            },
            chainIndex));
        wirePopOutButton("Hairspray - " + slot->getName(), synthOverlay);
        addAndMakeVisible(synthOverlay.get());
        synthOverlay->updateForHostBounds(getLocalBounds());
        return;
      }
      if (slot != nullptr && slot->isChainSlotFm(chainIndex)) {
        closeFloatingWindowFor(fmOverlay.get());
        fmOverlay.reset(new FmSynthComponent(
            *slot,
            [this] {
              closeFloatingWindowFor(fmOverlay.get());
              fmOverlay.reset();
              resized();
            },
            chainIndex));
        wirePopOutButton("Poloshirt FM - " + slot->getName(), fmOverlay);
        addAndMakeVisible(fmOverlay.get());
        fmOverlay->updateForHostBounds(getLocalBounds());
        return;
      }
      if (slot != nullptr && slot->isChainSlotB3(chainIndex)) {
        closeFloatingWindowFor(b3Overlay.get());
        b3Overlay.reset(new B3OrganComponent(
            *slot,
            [this] {
              closeFloatingWindowFor(b3Overlay.get());
              b3Overlay.reset();
              resized();
            },
            chainIndex));
        wirePopOutButton("Fanfare B3 - " + slot->getName(), b3Overlay);
        b3Overlay->onOpenNoteRange = [this, slot, i, chainIndex] {
          openNoteRangeOverlay(slot, i, chainIndex);
        };
        b3Overlay->onOpenCCDialog = [this, slot, comp] {
          showCCMappingWindow(this, *slot, 0, slot->getName());
        };
        b3Overlay->onOpenMidiEffects = comp->onShowArpeggiator;
        wireB3Ext(chainIndex);
        addAndMakeVisible(b3Overlay.get());
        b3Overlay->updateForHostBounds(getLocalBounds());
        return;
      }
      if (slot != nullptr && slot->isChainSlotEp(chainIndex)) {
        closeFloatingWindowFor(epOverlay.get());
        epOverlay.reset(new EpPianoComponent(
            *slot,
            [this] {
              closeFloatingWindowFor(epOverlay.get());
              epOverlay.reset();
              resized();
            },
            chainIndex));
        wirePopOutButton("HotelBar EP - " + slot->getName(), epOverlay);
        addAndMakeVisible(epOverlay.get());
        epOverlay->updateForHostBounds(getLocalBounds());
        return;
      }
      if (slot != nullptr && slot->isChainSlotGrand73(chainIndex)) {
        closeFloatingWindowFor(grand73Overlay.get());
        grand73Overlay.reset(new Fanfare::Grand73Component(
            *slot,
            [this] {
              closeFloatingWindowFor(grand73Overlay.get());
              grand73Overlay.reset();
              resized();
            },
            chainIndex));
        wirePopOutButton("Grand 73 - " + slot->getName(), grand73Overlay);
        addAndMakeVisible(grand73Overlay.get());
        grand73Overlay->updateForHostBounds(getLocalBounds());
        return;
      }
      if (slot != nullptr && slot->isChainSlotSoundFont(chainIndex)) {
        closeFloatingWindowFor(soundFontOverlay.get());
        soundFontOverlay.reset(new SoundFontComponent(
            *slot,
            [this] {
              closeFloatingWindowFor(soundFontOverlay.get());
              soundFontOverlay.reset();
              resized();
            },
            chainIndex));
        wirePopOutButton("Quadra - " + slot->getName(), soundFontOverlay);
        addAndMakeVisible(soundFontOverlay.get());
        soundFontOverlay->setLibraryCallbacks(
            [this] { showSoundLibraryOverlay(); },
            [this] { showSoundLibraryCloudWindow(); });
        soundFontOverlay->updateForHostBounds(getLocalBounds());
        return;
      }
      if (slot != nullptr && slot->isChainSlotPedalboard(chainIndex)) {
        openPedalboardOverlay(i, chainIndex);
        return;
      }
      auto *plugin = slot->getPluginInstance(chainIndex);
      if (!plugin || !plugin->hasEditor())
        return;
      for (auto *w : activePluginWindows) {
        if (auto *pw = dynamic_cast<PluginWindow *>(w)) {
          if (pw->pluginInstance == plugin) {
            pw->showEditor();
            return;
          }
        }
      }
      showLoadingOverlay("OPENING EDITOR",
                         "Opening " + plugin->getName() +
                             " editor... (heavy plugins may take a moment)");
      juce::Component::SafePointer<MainComponent> safeThis(this);
      juce::MessageManager::callAsync([safeThis, slot, chainIndex]() {
        if (safeThis == nullptr)
          return;
        auto *plugin = slot->getPluginInstance(chainIndex);
        if (!plugin) {
          safeThis->hideLoadingOverlay();
          return;
        }
        for (auto *existing : safeThis->activePluginWindows) {
          if (auto *pw = dynamic_cast<PluginWindow *>(existing)) {
            if (pw->pluginInstance == plugin) {
              safeThis->hideLoadingOverlay();
              pw->showEditor();
              return;
            }
          }
        }
        juce::AudioProcessorEditor *editor = nullptr;
        bool ok = FanfareLog::safeExecutePluginCall(
            [&]() { editor = plugin->createEditor(); },
            "createEditor (" + plugin->getName() + ")");
        if (safeThis == nullptr)
          return;
        safeThis->hideLoadingOverlay();
        if (ok && editor != nullptr) {
          auto *w =
              new PluginWindow(slot->getPluginName(chainIndex), editor, plugin,
                               safeThis.getComponent(), slot, chainIndex,
                               slot->getPluginName(chainIndex));
          juce::Component::SafePointer<PluginWindow> safeW(w);
          w->onWindowClosed = [safeThis, safeW] {
            if (safeThis != nullptr && safeW != nullptr &&
                safeThis->activePluginWindows.contains(safeW.getComponent())) {
              auto *rawW = safeW.getComponent();
              safeThis->activePluginWindows.removeObject(rawW, false);
              safeThis->openPluginWindowCount.store(
                  safeThis->activePluginWindows.size(),
                  std::memory_order_release);
              rawW->destroyEditorNow();
              juce::MessageManager::callAsync([safeW]() {
                if (safeW != nullptr)
                  delete safeW.getComponent();
              });
            } else if (safeW != nullptr) {
              safeW->destroyEditorNow();
              juce::MessageManager::callAsync([safeW]() {
                if (safeW != nullptr)
                  delete safeW.getComponent();
              });
            }
          };
          safeThis->activePluginWindows.add(w);
          safeThis->openPluginWindowCount.store(
              safeThis->activePluginWindows.size(), std::memory_order_release);
          void *nativeHandle =
              w->getPeer() ? w->getPeer()->getNativeHandle() : nullptr;
          w->onBeforeDestroyEditor = [safeThis, nativeHandle](
                                         juce::Component *editorComp,
                                         void *closingHandle) {
            if (safeThis != nullptr && safeThis->webServer != nullptr) {
              safeThis->webServer->unregisterPluginMirrorSource(
                  editorComp, closingHandle != nullptr ? closingHandle : nativeHandle);
            }
          };
          if (safeThis->webServer != nullptr)
            safeThis->webServer->registerPluginMirrorSource(
                editor, nativeHandle, slot->getPluginName(chainIndex));
        } else if (!ok) {
          juce::AlertWindow::showMessageBoxAsync(
              juce::MessageBoxIconType::WarningIcon, "Editor Error",
              "Plugin editor could not be created safely.");
        }
      });
    };

    comp->onMidiInputDevicesChanged = [this] {
      refreshSlotMidiDeviceRouting();
    };

    // Customize Channel / Channel Strip Callback
    comp->onShowChannelStrip = [this, i, slot] {
      // Create overlay
      channelStripOverlay.reset(new ChannelStripComponent(*slot, [this] {
        // Close callback
        channelStripOverlay.reset();
        resized(); // Re-layout to remove gap
      }));
      addAndMakeVisible(channelStripOverlay.get());
      channelStripOverlay->centreWithSize(juce::jmin(getWidth() - 28, 980),
                                          juce::jmin(getHeight() - 28, 520));
    };

    // Arpeggiator Dialog
    comp->onShowArpeggiator = [this, i, slot] {
      juce::StringArray slotNames;
      for (int s = 0; s < engine.getNumSlots(); ++s)
        slotNames.add(engine.getSlot(s)->getName());
      midiEffectsOverlay.reset(new MidiEffectsComponent(
          slot->getArpeggiator(), slot->getHarmonizer(), slotNames, i, *slot,
          [this] {
            midiEffectsOverlay.reset();
            resized();
          }));
      addAndMakeVisible(midiEffectsOverlay.get());
      midiEffectsOverlay->centreWithSize(juce::jmin(getWidth() - 28, 620),
                                         juce::jmin(getHeight() - 28, 545));
    };

    // Sampler Dialog
    comp->onShowSampler = [this, i, slot] {
      if (stageKeyboardDock != nullptr) {
        stageKeyboardDock->setTargetSlotIndex(i);
        stageKeyboardDock->setSelectedSamplerPad(0);
      }
      samplerOverlay.reset(new SamplerComponent(*slot, [this] {
        samplerOverlayOpen.store(false, std::memory_order_release);
        if (stageKeyboardDock != nullptr)
          stageKeyboardDock->setSelectedSamplerPad(-1);
        samplerOverlay.reset();
        resized();
      }, i));
      samplerOverlay->onPadSelected = [this](int padIdx) {
        if (stageKeyboardDock != nullptr)
          stageKeyboardDock->setSelectedSamplerPad(padIdx);
      };
      samplerOverlayOpen.store(true, std::memory_order_release);
      addAndMakeVisible(samplerOverlay.get());
      const int dockReserve =
          (showStatusBar ? 22 : 0) +
          (showStageKeyboard ? Fanfare::StageKeyboardDock::kExpandedHeight : 0);
      samplerOverlay->updateForHostBounds(
          getLocalBounds().withTrimmedBottom(dockReserve));
      samplerOverlay->toFront(false);
    };

    // MP3 Player Dialog
    comp->onShowMp3Player = [this, slot, i] {
      mp3Overlay.reset(new Mp3PlayerComponent(slot->getMp3Player(), i, [this] {
        mp3Overlay.reset();
        resized();
      }));
      addAndMakeVisible(mp3Overlay.get());
      mp3Overlay->centreWithSize(juce::jmin(getWidth() - 28, 780),
                                 juce::jmin(getHeight() - 28, 580));
    };

    // Fanfare Synth Dialog (native instrument — opens active synth slot or
    // binds the first free chain slot so SYN-106 shows up in SLOT 1..3)
    comp->onShowSynth = [this, slot, comp, i] {
      int targetChain = slot->getFirstSynthChainSlot();
      if (targetChain < 0) {
        for (int c = 0; c < RackSlot::kMaxChainSlots; ++c) {
          if (slot->isChainSlotFm(c) && comp->onShowFm) {
            comp->onShowFm();
            return;
          }
          if (slot->isChainSlotB3(c) && comp->onShowB3) {
            comp->onShowB3();
            return;
          }
          if (slot->isChainSlotEp(c) && comp->onShowEp) {
            comp->onShowEp();
            return;
          }
          if (slot->isChainSlotSoundFont(c) && comp->onShowSoundFont) {
            comp->onShowSoundFont();
            return;
          }
        }
        targetChain = 0;
        for (int c = 0; c < RackSlot::kMaxChainSlots; ++c) {
          if (!slot->getPluginInstance(c) && !slot->isChainSlotMidiOut(c) &&
              !slot->isChainSlotSynth(c) && !slot->isChainSlotFm(c) &&
              !slot->isChainSlotB3(c) && !slot->isChainSlotEp(c) &&
              !slot->isChainSlotSoundFont(c) &&
              !slot->isChainSlotPedalboard(c)) {
            targetChain = c;
            break;
          }
        }
        if (auto *oldInstance = slot->getPluginInstance(targetChain))
          closePluginWindowForInstance(oldInstance);
        slot->setChainSlotSynth(targetChain, true);
        if (comp->getIsCollapsed()) {
          comp->setCollapsed(false);
          resized();
        }
        comp->repaint();
      } else if (!slot->isChainSlotSynth(targetChain) &&
                 !slot->getPluginInstance(targetChain) &&
                 !slot->isChainSlotMidiOut(targetChain)) {
        slot->setChainSlotSynth(targetChain, true);
        comp->repaint();
      }
      closeFloatingWindowFor(synthOverlay.get());
      synthOverlay.reset(new FanfareSynthComponent(
          *slot,
          [this] {
            closeFloatingWindowFor(synthOverlay.get());
            synthOverlay.reset();
            resized();
          },
          targetChain));
      wirePopOutButton("Hairspray - " + slot->getName(), synthOverlay);

      synthOverlay->onOpenNoteRange = [this, slot, i, targetChain] {
        openNoteRangeOverlay(slot, i, targetChain);
      };

      synthOverlay->onOpenCCDialog = [this, slot, comp] {
        showCCMappingWindow(this, *slot, 0, slot->getName());
      };

      synthOverlay->onOpenMidiEffects = comp->onShowArpeggiator;

      addAndMakeVisible(synthOverlay.get());
      synthOverlay->updateForHostBounds(getLocalBounds());
    };

    // CoplanDX Dialog (native instrument — opens active FM slot or binds the
    // first free chain slot so CoplanDX shows up in SLOT 1..3)
    comp->onShowFm = [this, slot, comp, i] {
      int targetChain = -1;
      for (int c = 0; c < RackSlot::kMaxChainSlots; ++c)
        if (slot->isChainSlotFm(c)) {
          targetChain = c;
          break;
        }
      if (targetChain < 0) {
        targetChain = 0;
        for (int c = 0; c < RackSlot::kMaxChainSlots; ++c) {
          if (!slot->getPluginInstance(c) && !slot->isChainSlotMidiOut(c) &&
              !slot->isChainSlotSynth(c) && !slot->isChainSlotFm(c) &&
              !slot->isChainSlotB3(c) && !slot->isChainSlotEp(c) &&
              !slot->isChainSlotSoundFont(c) &&
              !slot->isChainSlotPedalboard(c)) {
            targetChain = c;
            break;
          }
        }
        if (auto *oldInstance = slot->getPluginInstance(targetChain))
          closePluginWindowForInstance(oldInstance);
        slot->setChainSlotFm(targetChain, true);
        if (comp->getIsCollapsed()) {
          comp->setCollapsed(false);
          resized();
        }
        comp->repaint();
      }
      closeFloatingWindowFor(fmOverlay.get());
      fmOverlay.reset(new FmSynthComponent(
          *slot,
          [this] {
            closeFloatingWindowFor(fmOverlay.get());
            fmOverlay.reset();
            resized();
          },
          targetChain));
      wirePopOutButton("Poloshirt FM - " + slot->getName(), fmOverlay);

      fmOverlay->onOpenNoteRange = [this, slot, i, targetChain] {
        openNoteRangeOverlay(slot, i, targetChain);
      };

      fmOverlay->onOpenCCDialog = [this, slot, comp] {
        showCCMappingWindow(this, *slot, 0, slot->getName());
      };

      fmOverlay->onOpenMidiEffects = comp->onShowArpeggiator;

      addAndMakeVisible(fmOverlay.get());
      fmOverlay->updateForHostBounds(getLocalBounds());
    };

    // Fanfare B3 Organ Dialog (native instrument — opens active B3 slot or binds
    // the first free chain slot so B3 shows up in SLOT 1..3)
    comp->onShowB3 = [this, slot, comp, i, wireB3Ext] {
      int targetChain = -1;
      for (int c = 0; c < RackSlot::kMaxChainSlots; ++c)
        if (slot->isChainSlotB3(c)) {
          targetChain = c;
          break;
        }
      if (targetChain < 0) {
        targetChain = 0;
        for (int c = 0; c < RackSlot::kMaxChainSlots; ++c) {
          if (!slot->getPluginInstance(c) && !slot->isChainSlotMidiOut(c) &&
              !slot->isChainSlotSynth(c) && !slot->isChainSlotFm(c) &&
              !slot->isChainSlotB3(c) && !slot->isChainSlotEp(c) &&
              !slot->isChainSlotSoundFont(c) &&
              !slot->isChainSlotPedalboard(c)) {
            targetChain = c;
            break;
          }
        }
        if (auto *oldInstance = slot->getPluginInstance(targetChain))
          closePluginWindowForInstance(oldInstance);
        slot->setChainSlotB3(targetChain, true);
        if (comp->getIsCollapsed()) {
          comp->setCollapsed(false);
          resized();
        }
        comp->repaint();
      }
      closeFloatingWindowFor(b3Overlay.get());
      b3Overlay.reset(new B3OrganComponent(
          *slot,
          [this] {
            closeFloatingWindowFor(b3Overlay.get());
            b3Overlay.reset();
            resized();
          },
          targetChain));
      wirePopOutButton("Fanfare B3 - " + slot->getName(), b3Overlay);

      b3Overlay->onOpenNoteRange = [this, slot, i, targetChain] {
        openNoteRangeOverlay(slot, i, targetChain);
      };

      b3Overlay->onOpenCCDialog = [this, slot, comp] {
        showCCMappingWindow(this, *slot, 0, slot->getName());
      };

      b3Overlay->onOpenMidiEffects = comp->onShowArpeggiator;

      wireB3Ext(targetChain);
      addAndMakeVisible(b3Overlay.get());
      b3Overlay->updateForHostBounds(getLocalBounds());
    };

    // HotelBar E-Piano Dialog (native instrument — opens active EP slot or binds
    // the first free chain slot so HotelBar shows up in SLOT 1..3)
    comp->onShowEp = [this, slot, comp] {
      int targetChain = -1;
      for (int c = 0; c < RackSlot::kMaxChainSlots; ++c)
        if (slot->isChainSlotEp(c)) {
          targetChain = c;
          break;
        }
      if (targetChain < 0) {
        targetChain = 0;
        for (int c = 0; c < RackSlot::kMaxChainSlots; ++c) {
          if (!slot->getPluginInstance(c) && !slot->isChainSlotMidiOut(c) &&
              !slot->isChainSlotSynth(c) && !slot->isChainSlotFm(c) &&
              !slot->isChainSlotB3(c) && !slot->isChainSlotEp(c) &&
              !slot->isChainSlotSoundFont(c) &&
              !slot->isChainSlotPedalboard(c)) {
            targetChain = c;
            break;
          }
        }
        if (auto *oldInstance = slot->getPluginInstance(targetChain))
          closePluginWindowForInstance(oldInstance);
        slot->setChainSlotEp(targetChain, true);
        if (comp->getIsCollapsed()) {
          comp->setCollapsed(false);
          resized();
        }
        comp->repaint();
      }
      closeFloatingWindowFor(epOverlay.get());
      epOverlay.reset(new EpPianoComponent(
          *slot,
          [this] {
            closeFloatingWindowFor(epOverlay.get());
            epOverlay.reset();
            resized();
          },
          targetChain));
      wirePopOutButton("HotelBar EP - " + slot->getName(), epOverlay);
      addAndMakeVisible(epOverlay.get());
      epOverlay->updateForHostBounds(getLocalBounds());
    };

    comp->onShowSoundFont = [this, slot, comp] {
      int targetChain = -1;
      for (int c = 0; c < RackSlot::kMaxChainSlots; ++c)
        if (slot->isChainSlotSoundFont(c)) {
          targetChain = c;
          break;
        }
      if (targetChain < 0) {
        targetChain = 0;
        for (int c = 0; c < RackSlot::kMaxChainSlots; ++c) {
          if (!slot->getPluginInstance(c) && !slot->isChainSlotMidiOut(c) &&
              !slot->isChainSlotSynth(c) && !slot->isChainSlotFm(c) &&
              !slot->isChainSlotB3(c) && !slot->isChainSlotEp(c) &&
              !slot->isChainSlotSoundFont(c) &&
              !slot->isChainSlotPedalboard(c)) {
            targetChain = c;
            break;
          }
        }
        if (auto *oldInstance = slot->getPluginInstance(targetChain))
          closePluginWindowForInstance(oldInstance);
        slot->setChainSlotSoundFont(targetChain, true);
        if (comp->getIsCollapsed()) {
          comp->setCollapsed(false);
          resized();
        }
        comp->repaint();
      }
      closeFloatingWindowFor(soundFontOverlay.get());
      soundFontOverlay.reset(new SoundFontComponent(
          *slot,
          [this] {
            closeFloatingWindowFor(soundFontOverlay.get());
            soundFontOverlay.reset();
            resized();
          },
          targetChain));
      wirePopOutButton("Quadra - " + slot->getName(), soundFontOverlay);
      addAndMakeVisible(soundFontOverlay.get());
      soundFontOverlay->setLibraryCallbacks(
          [this] { showSoundLibraryOverlay(); },
          [this] { showSoundLibraryCloudWindow(); });
      soundFontOverlay->updateForHostBounds(getLocalBounds());
    };

    // Note Range Dialog (draggable non-modal overlay synced with Stage Keyboard)
    comp->onShowNoteRangeDialog = [this, slot, i] {
      openNoteRangeOverlay(slot, i);
    };

    // MIDI CC Dialog Callback (Unified Stage Setup + Song CC Manager).
    // autoArmLearn: 0 = none, 1 = FOH fader, 2 = IEM fader, 3 = mute toggle.
    comp->onShowCCDialog = [this, slot, i](int autoArmLearn) {
      juce::Component::SafePointer<MainComponent> safeThis(this);
      CCMappingComponent::Context ctx;
      ctx.stripIndex = i;
      ctx.songName = currentRigFile.getFileNameWithoutExtension();
      ctx.onSaveSong = [safeThis] {
        if (safeThis != nullptr)
          safeThis->saveCurrentSong();
      };
      ctx.onOpenStageOverview = [safeThis] {
        if (safeThis != nullptr)
          safeThis->showStageMidiControlsDialog(safeThis);
      };
      showCCMappingWindow(this, *slot, autoArmLearn, slot->getName(), std::move(ctx));
    };

    // Save Strip to File
    comp->onSaveStrip = [this, i] {
      fileChooser = std::make_unique<juce::FileChooser>(
          "Save Strip As...",
          FanfareConstants::getAppDirectory().getChildFile("strips"),
          "*.orstrip");
      juce::Component::SafePointer<MainComponent> safeThis(this);
      fileChooser->launchAsync(juce::FileBrowserComponent::saveMode |
                                   juce::FileBrowserComponent::canSelectFiles,
                               [safeThis, i](const juce::FileChooser &fc) {
                                 if (safeThis == nullptr)
                                   return;
                                 auto file = fc.getResult();
                                 if (file == juce::File{})
                                   return;
                                 file.getParentDirectory().createDirectory();
                                 safeThis->engine.saveStripToFile(i, file);
                               });
    };

    // Save Multi-Strip Preset (.orstrip with multiple linked strips)
    comp->onSaveMultiStrip = [this, i, comp] {
      struct MultiStripPickerComp : public juce::Component {
        struct Row { int idx; std::unique_ptr<juce::ToggleButton> btn; };
        std::vector<Row> rows;
        juce::Label titleLbl;
        juce::TextButton saveBtn{"SAVE MULTI..."};
        juce::TextButton cancelBtn{"CANCEL"};
        std::function<void(std::vector<int>)> onConfirm;

        MultiStripPickerComp(FanfareEngine &eng, int defaultIdx,
                             std::function<void(std::vector<int>)> cb)
            : onConfirm(std::move(cb)) {
          titleLbl.setText(TR_ID("label:6425c3c7", "Select strips to bundle into a Multi-Strip preset:"),
                           juce::dontSendNotification);
          titleLbl.setFont(BoutiqueLookAndFeel::uiFont(12.5f, true));
          titleLbl.setColour(juce::Label::textColourId,
                             ThemeManager::get(Theme::Role::text));
          addAndMakeVisible(titleLbl);

          for (int sIdx = 0; sIdx < eng.getNumSlots(); ++sIdx) {
            auto *s = eng.getSlot(sIdx);
            if (!s) continue;
            bool hasAnything = (sIdx == defaultIdx);
            for (int c = 0; c < RackSlot::kMaxChainSlots && !hasAnything; ++c) {
              if (s->getPluginInstance(c) != nullptr ||
                  s->isChainSlotMidiOut(c) || s->isChainSlotSynth(c) ||
                  s->isChainSlotFm(c) || s->isChainSlotB3(c) ||
                  s->isChainSlotEp(c) || s->isChainSlotPedalboard(c))
                hasAnything = true;
            }
            if (!hasAnything) continue;
            auto tb = std::make_unique<juce::ToggleButton>(
                Fanfare::mixerStripTargetLabel(sIdx, s->getName(), s->isNameAuto()));
            tb->setToggleState(sIdx == defaultIdx, juce::dontSendNotification);
            addAndMakeVisible(*tb);
            rows.push_back({sIdx, std::move(tb)});
          }

          Fanfare::setButtonRole(saveBtn, Fanfare::ButtonRole::Primary);
          saveBtn.onClick = [this] {
            std::vector<int> chosen;
            for (const auto &r : rows)
              if (r.btn->getToggleState())
                chosen.push_back(r.idx);
            if (auto *co = findParentComponentOfClass<juce::CallOutBox>())
              co->dismiss();
            if (!chosen.empty() && onConfirm)
              onConfirm(std::move(chosen));
          };
          addAndMakeVisible(saveBtn);

          cancelBtn.onClick = [this] {
            if (auto *co = findParentComponentOfClass<juce::CallOutBox>())
              co->dismiss();
          };
          addAndMakeVisible(cancelBtn);

          const int h = juce::jlimit(160, 460, 80 + (int)rows.size() * 26);
          setSize(310, h);
        }

        void paint(juce::Graphics &g) override {
          g.fillAll(ThemeManager::get(Theme::Role::panel));
        }

        void resized() override {
          auto b = getLocalBounds().reduced(10);
          titleLbl.setBounds(b.removeFromTop(22));
          b.removeFromTop(4);
          auto footer = b.removeFromBottom(28);
          cancelBtn.setBounds(footer.removeFromRight(80).reduced(2));
          saveBtn.setBounds(footer.reduced(2));
          b.removeFromBottom(6);
          for (auto &r : rows)
            r.btn->setBounds(b.removeFromTop(24));
        }
      };

      juce::Component::SafePointer<MainComponent> safeThis(this);
      auto *picker = new MultiStripPickerComp(
          engine, i, [safeThis](std::vector<int> chosen) {
            if (safeThis == nullptr || chosen.empty())
              return;
            safeThis->fileChooser = std::make_unique<juce::FileChooser>(
                "Save Multi-Strip Preset As...",
                FanfareConstants::getAppDirectory().getChildFile("strips"),
                "*.orstrip");
            safeThis->fileChooser->launchAsync(
                juce::FileBrowserComponent::saveMode |
                    juce::FileBrowserComponent::canSelectFiles,
                [safeThis, chosen](const juce::FileChooser &fc) {
                  if (safeThis == nullptr)
                    return;
                  auto file = fc.getResult();
                  if (file == juce::File{})
                    return;
                  if (!file.hasFileExtension(".orstrip"))
                    file = file.withFileExtension(".orstrip");
                  file.getParentDirectory().createDirectory();
                  safeThis->engine.saveMultiStripToFile(chosen, file);
                  if (safeThis->libraryPanel)
                    safeThis->libraryPanel->refreshAll();
                });
          });
      auto &box = juce::CallOutBox::launchAsynchronously(
          std::unique_ptr<juce::Component>(picker),
          getLocalArea(comp, comp->getLocalBounds().removeFromBottom(30)), this);
      box.setDismissalMouseClicksAreAlwaysConsumed(true);
    };

    // Helper: load single or multi-strip .orstrip starting at strip i
    auto loadStripOrMultiAt = [this](int startIdx, const juce::File &file) {
      std::vector<Fanfare::SongSlot> preview;
      if (!Fanfare::RigSerializer::readStripsFromFile(file, preview) || preview.empty())
        return;
      const int n = (int)preview.size();
      for (int k = 0; k < n; ++k) {
        const int dst = startIdx + k;
        if (dst >= 0 && dst < engine.getNumSlots())
          closePluginWindowsForSlot(engine.getSlot(dst));
      }
      int loadedCount = 0;
      if (engine.loadStripFromFile(startIdx, file, &loadedCount)) {
        for (int k = 0; k < loadedCount; ++k) {
          const int dst = startIdx + k;
          if (dst >= 0 && dst < rackSlotComponents.size()) {
            if (rackSlotComponents[dst]->getIsCollapsed())
              rackSlotComponents[dst]->setCollapsed(false);
            rackSlotComponents[dst]->repaint();
          }
        }
        resized();
      }
    };

    // Load Strip from File
    comp->onLoadStrip = [this, i, slot, loadStripOrMultiAt] {
      juce::File selectedFile =
          libraryPanel ? libraryPanel->getSelectedPresetFile() : juce::File{};
      juce::Component::SafePointer<MainComponent> safeThis(this);
      if (selectedFile.existsAsFile()) {
        bool isSlotEmpty = true;
        for (int chainIdx = 0; chainIdx < RackSlot::kMaxChainSlots; ++chainIdx) {
          if (slot->getPluginInstance(chainIdx) != nullptr ||
              slot->isChainSlotMidiOut(chainIdx) ||
              slot->isChainSlotSynth(chainIdx) ||
              slot->isChainSlotFm(chainIdx) ||
              slot->isChainSlotB3(chainIdx) ||
              slot->isChainSlotEp(chainIdx) ||
              slot->isChainSlotGrand73(chainIdx) ||
              slot->isChainSlotPedalboard(chainIdx)) {
            isSlotEmpty = false;
            break;
          }
        }
        auto loadPreset = [safeThis, i, selectedFile, loadStripOrMultiAt] {
          if (safeThis == nullptr)
            return;
          loadStripOrMultiAt(i, selectedFile);
        };
        if (isSlotEmpty) {
          loadPreset();
        } else {
          juce::AlertWindow::showOkCancelBox(
              juce::MessageBoxIconType::QuestionIcon, "Overwrite Strip?",
              "This strip already has plugins loaded. Do you want to overwrite "
              "it with the selected strip?",
              "Overwrite", "Cancel", nullptr,
              juce::ModalCallbackFunction::create([loadPreset](int result) {
                if (result == 1) {
                  loadPreset();
                }
              }));
        }
      } else {
        fileChooser = std::make_unique<juce::FileChooser>(
            "Load Strip...",
            FanfareConstants::getAppDirectory().getChildFile("strips"),
            "*.orstrip");
        fileChooser->launchAsync(
            juce::FileBrowserComponent::openMode |
                juce::FileBrowserComponent::canSelectFiles,
            [safeThis, i, loadStripOrMultiAt](const juce::FileChooser &fc) {
              if (safeThis == nullptr)
                return;
              auto file = fc.getResult();
              if (file == juce::File{})
                return;
              loadStripOrMultiAt(i, file);
            });
      }
    };

    // Quick-load a specific strip file (from right-click submenu)
    comp->onLoadStripFile = [loadStripOrMultiAt, i](const juce::File &file) {
      loadStripOrMultiAt(i, file);
    };

    // Drag-and-drop strip preset from the library sidebar
    comp->onLoadPresetFile = [loadStripOrMultiAt, i](const juce::File &file) {
      loadStripOrMultiAt(i, file);
    };

    comp->onClearStrip = [this, i](bool removeStrip) {
      const auto title = removeStrip ? TR_ID("menu:clear_rack_strip", "Clear Strip")
                                     : TR_ID("menu:clear_strip_plugins", "Clear Plug-ins");
      juce::Component::SafePointer<MainComponent> safeThis(this);
      juce::AlertWindow::showAsync(
          juce::MessageBoxOptions()
              .withIconType(juce::MessageBoxIconType::WarningIcon)
              .withTitle(title + "?")
              .withMessage(removeStrip
                  ? TR_ID("dialog:clear_rack_strip", "Remove this strip and its sounds, media, routing and song MIDI mappings?")
                  : TR_ID("dialog:clear_strip_plugins", "Unload the plug-in chain and clear its parameter mappings? The strip stays available."))
              .withButton(title)
              .withButton("Cancel"),
          [safeThis, i, removeStrip](int result) {
            if (safeThis == nullptr || result != 1)
              return;
            const auto clear = removeStrip ? FanfareEngine::StripClear::wholeStrip
                                           : FanfareEngine::StripClear::plugins;
            if (!safeThis->engine.clearStrip(i, clear)) {
              safeThis->showSongStatus(TR_ID("status:rack_busy", "Audio is busy. Try again."));
              return;
            }
            auto *strip = safeThis->rackSlotComponents[i];
            if (removeStrip) {
              Fanfare::StageSetupManager::getInstance().clearSongControlsForStrip(i);
              strip->setVacant(!safeThis->hasStripFeed(i));
              strip->updateInputSelector();
              for (auto *comp : safeThis->rackSlotComponents)
                comp->updateOutputSelector();
              safeThis->refreshSlotMidiDeviceRouting();
            }
            if (strip->isVacant() && safeThis->focusedStripIndex == i)
              safeThis->setFocusedStrip(-1);
            else
              safeThis->resized();
            strip->repaint();
          });
    };

    // Scene-aware collapse, horizontal scroll & resize callbacks
    comp->onCollapseChanged = [this, comp](bool collapsed) {
      resized();
      if (!collapsed)
        ensureStripVisibleInRack(comp);
    };
    comp->onHorizontalScroll = [this](int deltaPx) { scrollRackBy(deltaPx); };
    comp->onRightClickUnusedEmpty = [this, comp] {
      juce::PopupMenu m;
      m.addSectionHeader("Expand Empty Strip");
      for (int sIdx = 1; sIdx < rackSlotComponents.size(); ++sIdx) {
        auto *sc = rackSlotComponents[sIdx];
        if (sc != nullptr && !sc->isVacant() &&
            sc->getIsCollapsed() && sc->isUnusedEmptyStrip()) {
          m.addItem(sIdx, "Expand Strip " + juce::String(sIdx + 1) +
                              (sc == comp ? " (Next)" : ""));
        }
      }
      m.addSeparator();
      m.addItem(1000, TR_ID("menu:56c11bb1", "Expand All Unused Strips (Disable Stage Compact)"));
      juce::Component::SafePointer<MainComponent> safeThis(this);
      juce::Component::SafePointer<RackSlotComponent> safeComp(comp);
      m.showMenuAsync(juce::PopupMenu::Options(), [safeThis, safeComp](int res) {
        if (safeThis == nullptr)
          return;
        if (res >= 1 && res < safeThis->rackSlotComponents.size()) {
          auto *sc = safeThis->rackSlotComponents[res];
          if (sc != nullptr) {
            sc->setCollapsed(false);
            safeThis->resized();
            safeThis->ensureStripVisibleInRack(sc);
          }
        } else if (res == 1000) {
          safeThis->autoCollapseToggle.setToggleState(false, juce::dontSendNotification);
          for (auto *sc : safeThis->rackSlotComponents)
            sc->setCollapsed(false);
          safeThis->resized();
        }
        juce::ignoreUnused(safeComp);
      });
    };
    comp->onBypassChanged = [this](bool) {
      if (autoCollapseToggle.getToggleState())
        updateStripCollapseStates();
    };
    comp->onStartDragWidth = [this]() {
      dragBaseExpandedWidth = preferredExpandedWidth;
    };
    comp->onDragWidth = [this](int deltaX) {
      preferredExpandedWidth = juce::jlimit(
          kMinExpandedWidth, kMaxExpandedWidth, dragBaseExpandedWidth + deltaX);
      stripWidthSlider.setValue(preferredExpandedWidth,
                                juce::dontSendNotification);
      resized();
      stripWidthSavePending = true;
      stripWidthSaveTicks = 0;
    };

    comp->onFocusRequested = [this, i]() {
      setFocusedStrip((focusedStripIndex == i) ? -1 : i);
    };

    rackSlotComponents.add(comp);
    rackStripContainer.addAndMakeVisible(comp);
  }

  // Setup Aux Returns
  for (int i = 0; i < engine.getNumAuxReturns(); ++i) {
    auto *slot = engine.getAuxReturn(i);
    auto *comp = new RackSlotComponent(*slot, 100 + i, boutiqueLookAndFeel);

    comp->setSpecialModes(false, false, true);

    comp->onShowPluginMenu = [this, i, slot, comp](int chainIndex) {
      juce::PopupMenu menu;
      for (int p = 0; p < engine.getNumAvailablePlugins(); ++p) {
        if (engine.isPluginEnabled(p))
          menu.addItem(p + 1, engine.getAvailablePluginName(p));
      }
      menu.addSeparator();
      menu.addItem(-1, "Remove / Clear Plugin");

      juce::Component::SafePointer<MainComponent> safeThis(this);
      juce::Component::SafePointer<RackSlotComponent> safeComp(comp);
      menu.showMenuAsync(juce::PopupMenu::Options(), [safeThis, safeComp, i, slot,
                                                      chainIndex](int result) {
        if (safeThis == nullptr || safeComp == nullptr)
          return;
        if (result > 0 || result == -1) {
          if (auto *oldInstance = slot->getPluginInstance(chainIndex))
            safeThis->closePluginWindowForInstance(oldInstance);
        }
        if (result > 0) {
          const juce::String pName = safeThis->engine.getAvailablePluginName(result - 1);
          safeThis->showLoadingOverlay(
              "LOADING PLUGIN",
              "Initializing " + (pName.isNotEmpty() ? pName : juce::String("plugin")) +
                  "... (heavy VSTs may take a few seconds)");
          safeThis->engine.loadPluginIntoSlot(
              (100 + i), chainIndex, result - 1,
              [safeThis, safeComp](bool s, const juce::String &e) {
                juce::ignoreUnused(s, e);
                if (safeThis == nullptr)
                  return;
                safeThis->loadingOverlay.reset();
                if (safeComp != nullptr)
                  safeComp->repaint();
              });
        } else if (result == -1) {
          if (slot != nullptr) {
            std::vector<std::unique_ptr<juce::AudioPluginInstance>> displaced;
            {
              juce::ScopedLock sl(safeThis->engine.getCallbackLock());
              slot->setPluginInChain(chainIndex, nullptr, &displaced);
            }
            for (auto &oldPlug : displaced) {
              if (oldPlug) {
                if (safeThis->engine.onBeforePluginDestroyed)
                  safeThis->engine.onBeforePluginDestroyed(oldPlug.get());
                FanfareLog::safeExecutePluginCall([&]() {
                  oldPlug->releaseResources();
                  oldPlug.reset();
                }, "unloaded aux plugin releaseResources/reset");
              }
            }
          }
          if (safeComp != nullptr)
            safeComp->repaint();
        }
      });
    };

    // Editor open callback
    comp->onOpenEditor = [this, slot](int chainIndex) {
      auto *plugin = slot->getPluginInstance(chainIndex);
      if (!plugin || !plugin->hasEditor())
        return;
      for (auto *w : activePluginWindows) {
        if (auto *pw = dynamic_cast<PluginWindow *>(w)) {
          if (pw->pluginInstance == plugin) {
            pw->showEditor();
            return;
          }
        }
      }
      showLoadingOverlay("OPENING EDITOR",
                         "Opening " + plugin->getName() +
                             " editor... (heavy plugins may take a moment)");
      juce::Component::SafePointer<MainComponent> safeThis(this);
      juce::MessageManager::callAsync([safeThis, slot, chainIndex]() {
        if (safeThis == nullptr)
          return;
        auto *plugin = slot->getPluginInstance(chainIndex);
        if (!plugin) {
          safeThis->hideLoadingOverlay();
          return;
        }
        for (auto *existing : safeThis->activePluginWindows) {
          if (auto *pw = dynamic_cast<PluginWindow *>(existing)) {
            if (pw->pluginInstance == plugin) {
              safeThis->hideLoadingOverlay();
              pw->showEditor();
              return;
            }
          }
        }
        juce::AudioProcessorEditor *editor = nullptr;
        bool ok = FanfareLog::safeExecutePluginCall(
            [&]() { editor = plugin->createEditor(); },
            "createEditor (" + plugin->getName() + ")");
        if (safeThis == nullptr)
          return;
        safeThis->hideLoadingOverlay();
        if (ok && editor != nullptr) {
          auto *w =
              new PluginWindow(slot->getPluginName(chainIndex), editor, plugin,
                               safeThis.getComponent(), slot, chainIndex,
                               slot->getPluginName(chainIndex));
          juce::Component::SafePointer<PluginWindow> safeW(w);
          w->onWindowClosed = [safeThis, safeW] {
            if (safeThis != nullptr && safeW != nullptr &&
                safeThis->activePluginWindows.contains(safeW.getComponent())) {
              auto *rawW = safeW.getComponent();
              safeThis->activePluginWindows.removeObject(rawW, false);
              safeThis->openPluginWindowCount.store(
                  safeThis->activePluginWindows.size(),
                  std::memory_order_release);
              rawW->destroyEditorNow();
              juce::MessageManager::callAsync([safeW]() {
                if (safeW != nullptr)
                  delete safeW.getComponent();
              });
            } else if (safeW != nullptr) {
              safeW->destroyEditorNow();
              juce::MessageManager::callAsync([safeW]() {
                if (safeW != nullptr)
                  delete safeW.getComponent();
              });
            }
          };
          safeThis->activePluginWindows.add(w);
          safeThis->openPluginWindowCount.store(
              safeThis->activePluginWindows.size(), std::memory_order_release);
          void *nativeHandle =
              w->getPeer() ? w->getPeer()->getNativeHandle() : nullptr;
          w->onBeforeDestroyEditor = [safeThis, nativeHandle](
                                         juce::Component *editorComp,
                                         void *closingHandle) {
            if (safeThis != nullptr && safeThis->webServer != nullptr) {
              safeThis->webServer->unregisterPluginMirrorSource(
                  editorComp, closingHandle != nullptr ? closingHandle : nativeHandle);
            }
          };
          if (safeThis->webServer != nullptr)
            safeThis->webServer->registerPluginMirrorSource(
                editor, nativeHandle, slot->getPluginName(chainIndex));
        } else if (!ok) {
          juce::AlertWindow::showMessageBoxAsync(
              juce::MessageBoxIconType::WarningIcon, "Editor Error",
              "Plugin editor could not be created safely.");
        }
      });
    };

    // Note Range Dialog (draggable non-modal overlay synced with Stage Keyboard)
    comp->onShowNoteRangeDialog = [this, slot] {
      openNoteRangeOverlay(slot, -1);
    };

    comp->onCollapseChanged = [this, comp](bool collapsed) {
      int idx = auxReturnComponents.indexOf(comp);
      if (idx >= 0) {
        int partnerIdx = (idx < 2) ? (idx + 2) : (idx - 2);
        if (partnerIdx >= 0 && partnerIdx < auxReturnComponents.size()) {
          if (auxReturnComponents[partnerIdx]->getIsCollapsed() != collapsed)
            auxReturnComponents[partnerIdx]->setCollapsed(collapsed);
        }
      }
      resized();
    };
    comp->onHorizontalScroll = [this](int deltaPx) { scrollRackBy(deltaPx); };

    comp->setCollapsed(true);
    auxReturnComponents.add(comp);
    addAndMakeVisible(comp);
  }
}

void MainComponent::showLanguageMenu() {
  juce::PopupMenu menu;
  const auto current = Fanfare::I18n::getInstance().getLanguage();
  const auto& langs = Fanfare::I18n::supportedLanguages();
  for (size_t i = 0; i < langs.size(); ++i) {
    const auto code = juce::String(langs[i].code);
    const auto label = juce::String::fromUTF8(langs[i].nativeName) + "  (" + code.toUpperCase() + ")";
    menu.addItem((int)(i + 1), label, true, code == current);
    if (i == 0)
      menu.addSeparator(); // Pin English at top
  }
  menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&langSwitchBtn),
                     [this](int result) {
                       if (result <= 0)
                         return;
                       const auto& ls = Fanfare::I18n::supportedLanguages();
                       const size_t idx = (size_t)(result - 1);
                       if (idx < ls.size()) {
                         Fanfare::I18n::getInstance().setLanguage(ls[idx].code, true);
                         refreshLocalizedUi();
                       }
                     });
}

namespace {
void refreshComponentTreeI18n(juce::Component& comp) {
  static const juce::Identifier kOrigTextProp("_i18nOrigText");
  static const juce::Identifier kOrigTipProp("_i18nOrigTip");
  static const juce::Identifier kOrigEmptyProp("_i18nOrigEmpty");
  auto& i18n = Fanfare::I18n::getInstance();

  if (auto* btn = dynamic_cast<juce::Button*>(&comp)) {
    const auto cur = btn->getButtonText();
    if (cur.isNotEmpty()) {
      if (!btn->getProperties().contains(kOrigTextProp))
        btn->getProperties().set(kOrigTextProp, i18n.resolveToEnglish(cur));
      const auto orig = btn->getProperties()[kOrigTextProp].toString();
      if (orig.isNotEmpty())
        btn->setButtonText(TR(orig));
    }
  } else if (auto* lbl = dynamic_cast<juce::Label*>(&comp)) {
    if (!lbl->isEditable()) {
      const auto cur = lbl->getText();
      if (cur.isNotEmpty()) {
        if (!lbl->getProperties().contains(kOrigTextProp))
          lbl->getProperties().set(kOrigTextProp, i18n.resolveToEnglish(cur));
        const auto orig = lbl->getProperties()[kOrigTextProp].toString();
        if (orig.isNotEmpty())
          lbl->setText(TR(orig), juce::dontSendNotification);
      }
    }
  } else if (auto* grp = dynamic_cast<juce::GroupComponent*>(&comp)) {
    const auto cur = grp->getText();
    if (cur.isNotEmpty()) {
      if (!grp->getProperties().contains(kOrigTextProp))
        grp->getProperties().set(kOrigTextProp, i18n.resolveToEnglish(cur));
      const auto orig = grp->getProperties()[kOrigTextProp].toString();
      if (orig.isNotEmpty())
        grp->setText(TR(orig));
    }
  } else if (auto* ed = dynamic_cast<juce::TextEditor*>(&comp)) {
    const auto cur = ed->getTextToShowWhenEmpty();
    if (cur.isNotEmpty()) {
      if (!ed->getProperties().contains(kOrigEmptyProp))
        ed->getProperties().set(kOrigEmptyProp, i18n.resolveToEnglish(cur));
      const auto orig = ed->getProperties()[kOrigEmptyProp].toString();
      if (orig.isNotEmpty())
        ed->setTextToShowWhenEmpty(TR(orig), ThemeManager::get(Theme::Role::textFaint));
    }
  }

  if (auto* ttc = dynamic_cast<juce::SettableTooltipClient*>(&comp)) {
    const auto cur = ttc->getTooltip();
    if (cur.isNotEmpty() && !comp.getProperties().contains(kOrigTipProp))
      comp.getProperties().set(kOrigTipProp, i18n.resolveToEnglish(cur));
    if (comp.getProperties().contains(kOrigTipProp)) {
      const auto origTip = comp.getProperties()[kOrigTipProp].toString();
      if (origTip.isNotEmpty())
        ttc->setTooltip(TR(origTip));
    }
  }
  for (int i = 0; i < comp.getNumChildComponents(); ++i) {
    if (auto* child = comp.getChildComponent(i))
      refreshComponentTreeI18n(*child);
  }
}
} // namespace

void MainComponent::showFirstRunLanguagePicker() {
  langPickerOverlay = std::make_unique<Fanfare::LanguagePickerDialog>(
      [this](const juce::String&) {
        langPickerOverlay.reset();
        refreshLocalizedUi();
        if (!Fanfare::AppSettings::getInstance().getBool("onboardingCompleted", false) &&
            Fanfare::RigLibrary::getSongsDirectory()
                .findChildFiles(juce::File::findFiles, true, "*.json")
                .isEmpty()) {
          showOnboardingModal();
        }
      });
  addAndMakeVisible(*langPickerOverlay);
  langPickerOverlay->setBounds(getLocalBounds());
  langPickerOverlay->toFront(true);
}

void MainComponent::refreshLocalizedUi() {
  nextUpLabel.getProperties().remove("_i18nOrigText");
  preloadStatusLabel.getProperties().remove("_i18nOrigText");
  refreshComponentTreeI18n(*this);
  for (int i = 0; i < juce::TopLevelWindow::getNumTopLevelWindows(); ++i) {
    if (auto* w = juce::TopLevelWindow::getTopLevelWindow(i))
      if (w != getTopLevelComponent())
        refreshComponentTreeI18n(*w);
  }
  toolRail.refreshTooltips();
  if (libraryPanel != nullptr) {
    libraryPanel->setContext(libraryPanel->getContext());
    libraryPanel->refreshAll();
  }
  if (setupNameLabel.getText().isEmpty() ||
      setupNameLabel.getProperties().contains("_i18nOrigText")) {
    setupNameLabel.setText(TR("No song loaded"), juce::dontSendNotification);
  }
  updatePreloadStatus();
  nextUpLabel.getProperties().remove("_i18nOrigText");
  preloadStatusLabel.getProperties().remove("_i18nOrigText");
  for (auto* r : rackSlotComponents) {
    if (r != nullptr)
      r->repaint();
  }
  menuItemsChanged();
  langSwitchBtn.repaint();
  if (configOverlay != nullptr)
    configOverlay->refreshDynamicText();
  resized();
  repaint();
}

void MainComponent::setupHeaderButtons() {
  addAndMakeVisible(langSwitchBtn);
  langSwitchBtn.setTooltip("Language");
  langSwitchBtn.onClick = [this] { showLanguageMenu(); };

  // Scan button
  addAndMakeVisible(scanButton);
  Fanfare::setButtonRole(scanButton, Fanfare::ButtonRole::Primary);
  scanButton.onClick = [this] {
    scanButton.setButtonText("SCANNING...");
    scanButton.setEnabled(false);
    engine.scanForPlugins();
  };
  engine.onScanFinished = [this](FanfareEngine::ScanResults results) {
    scanButton.setButtonText("SCAN FOR PLUGINS");
    scanButton.setEnabled(true);
    engine.applyScanResults(results.newPlugins, results.missingPlugins);
    if (pluginManagerOverlay != nullptr)
      pluginManagerOverlay->refreshData();
    showScanResultsDialog(results);
  };

  // Panic button
  addAndMakeVisible(panicBtn);
  Fanfare::setButtonRole(panicBtn, Fanfare::ButtonRole::Panic);
  panicBtn.setTooltip("PANIC: Stage emergency button. Instantly silences all "
                      "stuck MIDI notes & flushes audio buffers.");
  panicBtn.onClick = [this] {
    engine.triggerPanic();
    liveMidiMonitor.clearNotes();
    if (stageKeyboardDock != nullptr)
      stageKeyboardDock->releaseAuditionNotes();
    LOG_INFO("PANIC: All notes silenced and audio buffers flushed.");
  };

  // Reset Audio button
  addAndMakeVisible(resetAudioBtn);
  Fanfare::setButtonRole(resetAudioBtn, Fanfare::ButtonRole::Danger);
  resetAudioBtn.setTooltip("Reset Audio: Re-initializes audio driver threads & "
                           "clears sample-rate locks mid-gig.");
  resetAudioBtn.onClick = [this] { resetAudioDevice(); };

  // Exit button
  addAndMakeVisible(exitBtn);
  Fanfare::setButtonRole(exitBtn, Fanfare::ButtonRole::Subtle);
  exitBtn.setTooltip("Quit Fanfare");
  exitBtn.onClick = [] { juce::JUCEApplication::quit(); };

  // Audio Settings button
  addAndMakeVisible(audioSettingsBtn);
  Fanfare::setButtonRole(audioSettingsBtn, Fanfare::ButtonRole::Primary);
  audioSettingsBtn.setTooltip("Audio & MIDI Setup: Low-latency driver "
                              "configuration, sample rates & MIDI routing.");
  audioSettingsBtn.onClick = [this] {
    auto *selector = new juce::AudioDeviceSelectorComponent(
        deviceManager, 0, FanfareConstants::kDefaultInputChannels, 0,
        FanfareConstants::kDefaultOutputChannels, true, true, true, false);
    selector->setSize(500, 400);
    activeAudioSelector = selector;
    juce::DialogWindow::LaunchOptions options;
    options.content.setOwned(selector);
    options.dialogTitle = "Audio & MIDI Settings";
    options.dialogBackgroundColour = ThemeManager::get(Theme::Role::panel);
    options.escapeKeyTriggersCloseButton = true;
    options.useNativeTitleBar = true;
    options.resizable = false;
    options.launchAsync();
  };

  // MIDI Monitor
  addAndMakeVisible(midiMonitorLabel);
  midiMonitorLabel.setFont(BoutiqueLookAndFeel::monoFont(11.5f, true));
  midiMonitorLabel.setJustificationType(juce::Justification::centredLeft);

  // Legacy midiMonitorToggle hidden by Studio shell; route via
  // setSidebarContext
  midiMonitorToggle.setVisible(false);
  midiMonitorToggle.onClick = [this] {
    setSidebarContext(sidebarContext == Fanfare::ToolRail::Midi
                          ? -1
                          : Fanfare::ToolRail::Midi);
  };

  // Legacy aboutBtn replaced by clickable Fanfare logo
  aboutBtn.setVisible(false);
  aboutBtn.onClick = [this] { showAboutDialog(); };

  // Settings gear button — centralizes the settings buttons into one overlay
  addAndMakeVisible(settingsGearBtn);
  auto gearImg = createGearImage(28, ThemeManager::get(Theme::Role::accent));
  settingsGearBtn.setImages(false, true, true, gearImg, 1.0f,
                            juce::Colours::transparentBlack, gearImg, 1.0f,
                            juce::Colours::white.withAlpha(0.25f), gearImg,
                            1.0f, juce::Colours::white.withAlpha(0.5f));
  settingsGearBtn.onClick = [this] { showConfigOverlay(); };
  settingsGearBtn.setTooltip("Settings");

  // The individual settings buttons are now surfaced through the gear overlay.
  // Their handlers are retained so the overlay can invoke them.
  scanButton.setVisible(false);
  audioSettingsBtn.setVisible(false);
  busRoutingBtn.setVisible(false);
  resetAudioBtn.setVisible(false);

  // Bus Routing button
  addAndMakeVisible(busRoutingBtn);
  Fanfare::setButtonRole(busRoutingBtn, Fanfare::ButtonRole::Standard);
  busRoutingBtn.onClick = [this] {
    juce::PopupMenu menu;
    menu.addSectionHeader(TR_ID("bus:foh_out", "FOH Output Channels"));
    menu.addItem(1, "Outputs 1+2", true, engine.getFohOutputOffset() == 0);
    menu.addItem(2, "Outputs 3+4", true, engine.getFohOutputOffset() == 2);
    menu.addItem(3, "Outputs 5+6", true, engine.getFohOutputOffset() == 4);
    menu.addItem(4, "Outputs 7+8", true, engine.getFohOutputOffset() == 6);
    menu.addSeparator();
    menu.addSectionHeader(TR_ID("bus:iem_out", "IEM Output Channels"));
    menu.addItem(11, "Outputs 1+2", true, engine.getIemOutputOffset() == 0);
    menu.addItem(12, "Outputs 3+4", true, engine.getIemOutputOffset() == 2);
    menu.addItem(13, "Outputs 5+6", true, engine.getIemOutputOffset() == 4);
    menu.addItem(14, "Outputs 7+8", true, engine.getIemOutputOffset() == 6);

    menu.addSeparator();
    menu.addSectionHeader(TR_ID("bus:midi_global", "MIDI Channel (Global Default)"));
    int curCh = engine.getDefaultMidiChannel();
    menu.addItem(100, TR_ID("bus:omni", "Omni (all channels)"), true, curCh == 0);
    for (int ch = 1; ch <= 16; ++ch)
      menu.addItem(100 + ch, "Channel " + juce::String(ch), true, curCh == ch);

    juce::Component::SafePointer<MainComponent> safeThis(this);
    menu.showMenuAsync(juce::PopupMenu::Options(), [safeThis](int result) {
      if (safeThis == nullptr)
        return;
      if (result >= 1 && result <= 4) {
        safeThis->engine.setFohOutputOffset((result - 1) * 2);
      } else if (result >= 11 && result <= 14) {
        safeThis->engine.setIemOutputOffset((result - 11) * 2);
      } else if (result == 100) {
        safeThis->engine.setDefaultMidiChannel(0);
      } else if (result >= 101 && result <= 116) {
        safeThis->engine.setDefaultMidiChannel(result - 100);
      }
    });
  };

  // IEM-only Click / Count-In button in header
  Fanfare::BackupKeyboardMap::getInstance().load();
  addAndMakeVisible(clickBtn);
  syncClickButton();
  clickBtn.setTooltip(
      "IEM-Only Click / Count-In (never sent to FOH). Left-click: Start/Stop | Right-click or Shift-click: Settings & MIDI Learn");
  clickBtn.onClick = [this] { toggleIemClickTrack(); };
  clickBtn.onOpenSettings = [this] { showClickPopover(); };

  // Save/Load buttons
  addAndMakeVisible(saveBtn);
  Fanfare::setButtonRole(saveBtn, Fanfare::ButtonRole::Standard);
  saveBtn.onClick = [this] { saveCurrentSong(); };

  addAndMakeVisible(loadBtn);
  Fanfare::setButtonRole(loadBtn, Fanfare::ButtonRole::Standard);
  loadBtn.onClick = [this] {
    auto chooser = std::make_shared<juce::FileChooser>(
        "Load Song Configuration", Fanfare::RigLibrary::getSongsDirectory(),
        "*.json");

    juce::Component::SafePointer<MainComponent> safeThis(this);
    chooser->launchAsync(juce::FileBrowserComponent::openMode |
                             juce::FileBrowserComponent::canSelectFiles,
                         [safeThis, chooser](const juce::FileChooser &fc) {
                           if (safeThis == nullptr)
                             return;
                           auto file = fc.getResult();
                           if (file.existsAsFile())
                             safeThis->loadRigAsync(file);
                         });
  };

  // Gig Notepad & Stage Notes button
  addAndMakeVisible(gigNotepadBtn);
  Fanfare::setButtonRole(gigNotepadBtn, Fanfare::ButtonRole::Standard);
  gigNotepadBtn.setTooltip(
      "Open Gig Notepad & Stage Notes for Current Song (Ctrl+N)");
  gigNotepadBtn.onClick = [this] { showGigNotepadWindow(); };

  // Web Remote HUD button
  addAndMakeVisible(webRemoteBtn);
  Fanfare::setButtonRole(webRemoteBtn, Fanfare::ButtonRole::Standard);
  webRemoteBtn.setTooltip(
      "Open Web Remote HUD Settings & Tablet Connection URL");
  webRemoteBtn.onClick = [this] { showWebRemoteDialog(); };

  // Quick-Start [?] First Steps button
  addAndMakeVisible(quickStartBtn);
  quickStartBtn.setButtonText("?");
  Fanfare::setButtonRole(quickStartBtn, Fanfare::ButtonRole::Primary);
  quickStartBtn.setTooltip(
      "First Steps: Quick-Start Checklist & VST3 Plugin Scan");
  quickStartBtn.onClick = [this] { showQuickStartDialog(false); };

  Fanfare::styleHelpButton(mainHelpBtn, "#main-mixer",
                           "Open the Fanfare User's Manual");
  addAndMakeVisible(mainHelpBtn);

  Fanfare::setButtonRole(updateBadgeBtn, Fanfare::ButtonRole::Primary);
#ifdef FANFARE_SPARKLE_DEMO
  updateBadgeBtn.setButtonText("TEST UPDATE");
  updateBadgeBtn.setTooltip("Check the local Sparkle demo feed");
  updateBadgeBtn.onClick = [] { Fanfare::checkForSparkleUpdate(); };
  addAndMakeVisible(updateBadgeBtn);
#else
  addChildComponent(updateBadgeBtn);
  updateBadgeBtn.onClick = [this] {
    if (latestReleaseUrl.isNotEmpty())
      juce::URL(latestReleaseUrl).launchInDefaultBrowser();
  };
#endif

  // Prev / Next Setlist buttons
  addAndMakeVisible(prevSetlistBtn);
  Fanfare::setButtonRole(prevSetlistBtn, Fanfare::ButtonRole::Standard);
  prevSetlistBtn.setTooltip("Previous Song in Setlist");
  prevSetlistBtn.onClick = [this] { stepSetlist(-1); };

  addAndMakeVisible(nextSetlistBtn);
  Fanfare::setButtonRole(nextSetlistBtn, Fanfare::ButtonRole::Standard);
  nextSetlistBtn.setTooltip("Next song in the setlist");
  nextSetlistBtn.onClick = [this] { stepSetlist(1); };

  // CPU/RAM/Latency/XRUNS monitors (monospace hardware LCD telemetry)
  addAndMakeVisible(cpuLabel);
  cpuLabel.setFont(BoutiqueLookAndFeel::monoFont(11.0f, true));
  cpuLabel.setJustificationType(juce::Justification::centred);
  cpuLabel.setTooltip("Click to view Per-VST Memory & Resource Inspector");
  cpuLabel.addMouseListener(this, false);

  addAndMakeVisible(ramLabel);
  ramLabel.setFont(BoutiqueLookAndFeel::monoFont(11.0f, true));
  ramLabel.setJustificationType(juce::Justification::centred);
  ramLabel.setTooltip("Click to view Per-VST Memory & Resource Inspector");
  ramLabel.addMouseListener(this, false);

  addAndMakeVisible(latencyLabel);
  latencyLabel.setFont(BoutiqueLookAndFeel::monoFont(11.0f, true));
  latencyLabel.setJustificationType(juce::Justification::centred);
  latencyLabel.setTooltip(
      "Round-trip audio interface latency (Input + Output)");

  addAndMakeVisible(xrunsLabel);
  xrunsLabel.setFont(BoutiqueLookAndFeel::monoFont(11.0f, true));
  xrunsLabel.setJustificationType(juce::Justification::centred);
  xrunsLabel.setTooltip("Audio Glitch / Underrun Counter (Click to view log)");
  xrunsLabel.addMouseListener(this, false);

  addChildComponent(thermalLabel);
  thermalLabel.setFont(BoutiqueLookAndFeel::monoFont(10.5f, true));
  thermalLabel.setJustificationType(juce::Justification::centred);
  thermalLabel.setColour(juce::Label::textColourId, juce::Colours::white);
  thermalLabel.setMouseCursor(juce::MouseCursor::PointingHandCursor);
  thermalLabel.setTooltip(
      "CPU Thermal / Firmware Throttle Alert (Click for details)");
  thermalLabel.addMouseListener(this, false);

  addAndMakeVisible(setupNameLabel);
  setupNameLabel.setFont(BoutiqueLookAndFeel::condensedFont(20.0f, 0.04f));
  setupNameLabel.setJustificationType(juce::Justification::centredLeft);

  addAndMakeVisible(freshBuildToggle);
  freshBuildToggle.setColour(juce::ToggleButton::textColourId,
                             ThemeManager::get(Theme::Role::accent));
  freshBuildToggle.setTooltip(
      "Clean Slate: When enabled, loading this song unloads all prior plugins "
      "first and builds from the ground up.");
  freshBuildToggle.onClick = [this] {
    bool isFresh = freshBuildToggle.getToggleState();
    engine.setCurrentRigFreshBuild(isFresh);

    juce::File targetFile = currentRigFile;
    if (!targetFile.existsAsFile()) {
      targetFile = Fanfare::RigLibrary::getSongsDirectory().getChildFile(
          setupNameLabel.getText() + ".json");
    }

    if (targetFile.existsAsFile()) {
      SaveHistory::recordSave(targetFile);
      auto parsed = juce::JSON::parse(targetFile);
      if (auto *obj = parsed.getDynamicObject()) {
        obj->setProperty("freshBuild", isFresh);
        if (Fanfare::RigSerializer::save(targetFile,
                                         juce::JSON::toString(parsed)))
          SaveHistory::recordSave(targetFile);
        LOG_INFO("Setup flagged on disk: " + targetFile.getFileName() +
                 " -> freshBuild=" + juce::String((int)isFresh));
      }
    }
  };

  addAndMakeVisible(autoCollapseToggle);
  autoCollapseToggle.setToggleState(false, juce::dontSendNotification);
  autoCollapseToggle.setColour(juce::ToggleButton::textColourId,
                               ThemeManager::get(Theme::Role::accent));
  autoCollapseToggle.setTooltip(
      "Stage Compact: Automatically collapses muted/inactive strips to save "
      "screen space, expanding active channels.");
  autoCollapseToggle.onClick = [this] {
    if (autoCollapseToggle.getToggleState()) {
      updateStripCollapseStates();
    } else {
      for (auto *c : rackSlotComponents)
        c->setCollapsed(false);
      resized();
    }
  };

  addAndMakeVisible(stripWidthLabel);
  stripWidthLabel.setFont(BoutiqueLookAndFeel::condensedFont(10.5f, 0.06f));
  stripWidthLabel.setJustificationType(juce::Justification::centredRight);

  addAndMakeVisible(stripWidthSlider);
  stripWidthSlider.setRange(kMinExpandedWidth, kMaxExpandedWidth, 2);
  stripWidthSlider.setValue(preferredExpandedWidth, juce::dontSendNotification);
  stripWidthSlider.setSliderStyle(juce::Slider::LinearHorizontal);
  stripWidthSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
  stripWidthSlider.setTooltip(
      "Adjust expanded channel strip width (85px - 260px). You can also drag "
      "the right edge of any strip directly!");
  stripWidthSlider.onValueChange = [this] {
    preferredExpandedWidth = (int)stripWidthSlider.getValue();
    resized();
    stripWidthSavePending = true;
    stripWidthSaveTicks = 0;
  };

  // Load embedded Fanfare white logo (for dark stage UI)
  logoImage =
      juce::ImageFileFormat::loadFrom(fanfare_logo_png, fanfare_logo_png_size);
  if (logoImage.isValid()) {
    logoComponent.setImage(logoImage,
                           juce::RectanglePlacement::onlyReduceInSize |
                               juce::RectanglePlacement::xLeft |
                               juce::RectanglePlacement::yMid);
    logoComponent.setMouseCursor(juce::MouseCursor::PointingHandCursor);
    logoComponent.setTooltip("About Fanfare (v" OPENRIG_VERSION_STRING ")");
    logoComponent.addMouseListener(this, false);
    addAndMakeVisible(logoComponent);
  }

  // Load The Last Waltz gig logo (shown beneath the aux return strips).
  // Click the area to fly in a custom image; right-click restores this one.
  lastWaltzLogoComponent.setMouseCursor(juce::MouseCursor::PointingHandCursor);
  lastWaltzLogoComponent.setTooltip(
      "Click: fly in your own logo image (PNG/JPG). Right-click: restore the "
      "Last Waltz logo.");
  lastWaltzLogoComponent.addMouseListener(this, false);
  lastWaltzLogoComponent.setInterceptsMouseClicks(true, false);
  addAndMakeVisible(lastWaltzLogoComponent);
  lastWaltzLogoComponent.setVisible(false);
  {
    juce::Image embedded;
#if OPENRIG_HAS_LW_LOGO
    embedded = juce::ImageFileFormat::loadFrom(last_waltz_logo_png,
                                               last_waltz_logo_png_size);
#endif
    if (!embedded.isValid())
      embedded = juce::ImageFileFormat::loadFrom(fanfare_logo_png,
                                                 fanfare_logo_png_size);
    if (embedded.isValid())
      setAuxLogoImage(embedded, false);
  }
  loadAuxLogoPreference();

  addAndMakeVisible(clockLabel);
  clockLabel.setFont(BoutiqueLookAndFeel::monoFont(11.5f, true));
  clockLabel.setJustificationType(juce::Justification::centred);

  addAndMakeVisible(preloadStatusLabel);
  preloadStatusLabel.setFont(BoutiqueLookAndFeel::condensedFont(12.5f, 0.04f));
  preloadStatusLabel.setJustificationType(juce::Justification::centredRight);
  preloadStatusLabel.setMouseCursor(juce::MouseCursor::PointingHandCursor);
  preloadStatusLabel.setTooltip(
      "Next song in setlist/queue - click to load it now");
  preloadStatusLabel.addMouseListener(this, false);

  // Next-up capsule for the empty center of the top bar (nov8mistral.md 1.1)
  addAndMakeVisible(nextUpLabel);
  nextUpLabel.setFont(BoutiqueLookAndFeel::condensedFont(13.0f, 0.04f));
  nextUpLabel.setJustificationType(juce::Justification::centred);
  nextUpLabel.setTooltip("Next song in setlist/queue - click to load it now");
  nextUpLabel.setMouseCursor(juce::MouseCursor::PointingHandCursor);
  nextUpLabel.addMouseListener(this, false);

  // Audio device / sample rate / buffer readout in the status bar
  // (nov8mistral.md 1.6)
  addAndMakeVisible(audioDeviceLabel);
  audioDeviceLabel.setFont(BoutiqueLookAndFeel::monoFont(11.0f, true));
  audioDeviceLabel.setJustificationType(juce::Justification::centredLeft);
  audioDeviceLabel.setTooltip("Audio device, sample rate and buffer size - "
                              "click for Audio & MIDI settings");
  audioDeviceLabel.setMouseCursor(juce::MouseCursor::PointingHandCursor);
  audioDeviceLabel.addMouseListener(this, false);

  midiMonitorLabel.setMouseCursor(juce::MouseCursor::PointingHandCursor);
  midiMonitorLabel.setTooltip("Click to open the MIDI monitor in the sidebar");
  midiMonitorLabel.addMouseListener(this, false);

  updatePreloadStatus();
}

void MainComponent::setupSetupButtons() {
  addAndMakeVisible(saveSetBtn);
  addAndMakeVisible(loadSetBtn);
  addAndMakeVisible(setupBuilderBtn);

  Fanfare::setButtonRole(saveSetBtn, Fanfare::ButtonRole::Standard);
  Fanfare::setButtonRole(loadSetBtn, Fanfare::ButtonRole::Standard);
  Fanfare::setButtonRole(setupBuilderBtn, Fanfare::ButtonRole::Primary);

  saveSetBtn.onClick = [this] { saveSetToFile(); };
  loadSetBtn.onClick = [this] { loadSetFromFile(); };
  setupBuilderBtn.onClick = [this] { showSetupBuilderOverlay(); };

  queueButtons.clear();
  for (int i = 0; i < numSetupButtons; ++i) {
    auto *btn = new Fanfare::QueueButtonComponent(i);
    btn->onClick = [this, i] { loadRigFile(i); };
    btn->onFileDropped = [this](int slotIdx, const juce::File &file) {
      if (slotIdx >= 0 && slotIdx < numSetupButtons) {
        setupFilePaths[slotIdx] = file.getFullPathName();
        saveButtonMappings();
        updatePreloadStatus();
      }
    };
    btn->onAssignRequested = [this](int slotIdx) {
      assignJsonToButton(slotIdx);
    };
    btn->onClearRequested = [this](int slotIdx) {
      if (slotIdx >= 0 && slotIdx < numSetupButtons) {
        setupFilePaths[slotIdx] = "";
        saveButtonMappings();
        updatePreloadStatus();
      }
    };
    addAndMakeVisible(btn);
    queueButtons.add(btn);
  }

  // Top bar "+ Slot" adds a permanent song slot to the top Setlist bar
  addAndMakeVisible(addSceneBtn);
  addAndMakeVisible(saveSceneBtn);
  addAndMakeVisible(renameSceneBtn);
  addAndMakeVisible(deleteSceneBtn);

  Fanfare::setButtonRole(addSceneBtn, Fanfare::ButtonRole::Standard);
  Fanfare::setButtonRole(saveSceneBtn, Fanfare::ButtonRole::Standard);
  Fanfare::setButtonRole(renameSceneBtn, Fanfare::ButtonRole::Standard);
  Fanfare::setButtonRole(deleteSceneBtn, Fanfare::ButtonRole::Danger);

  addSceneBtn.onClick = [this] { assignSongToSetlist(); };

  saveSceneBtn.onClick = [this] {
    engine.saveCurrentStateToScene(engine.getCurrentSceneIndex());
  };

  renameSceneBtn.onClick = [this] {
    int idx = engine.getCurrentSceneIndex();
    if (idx < 0 || idx >= engine.getNumScenes())
      return;
    auto *alert = new juce::AlertWindow(
        "Rename Scene", "Enter new name:", juce::AlertWindow::QuestionIcon);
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
                juce::String newName = safeAlert->getTextEditorContents("name");
                if (newName.isNotEmpty()) {
                  safeThis->engine.renameScene(idx, newName);
                  safeThis->refreshSnapshotRail();
                }
              }
            }),
        true);
  };

  deleteSceneBtn.onClick = [this] {
    int idx = engine.getCurrentSceneIndex();
    if (idx >= 0 && idx < engine.getNumScenes()) {
      if (engine.getNumScenes() <= 1) {
        juce::AlertWindow::showMessageBoxAsync(
            juce::MessageBoxIconType::InfoIcon, "Delete Snapshot",
            "Cannot delete the last remaining snapshot.");
        return;
      }
      engine.deleteScene(idx);
      refreshSnapshotRail();
    }
  };

  loadButtonMappings();
}

void MainComponent::setupMasterSection() {
  // Master FOH slider
  addAndMakeVisible(masterFohSlider);
  masterFohSlider.setComponentID("master_foh");
  masterFohSlider.setSliderStyle(juce::Slider::LinearVertical);
  masterFohSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
  masterFohSlider.setRange(0.0, 1.0);
  masterFohSlider.setValue(1.0);
  masterFohSlider.onValueChange = [this] {
    engine.setFohMasterLevel((float)masterFohSlider.getValue());
  };

  // Master IEM slider
  addAndMakeVisible(masterIemSlider);
  masterIemSlider.setComponentID("master_iem");
  masterIemSlider.setSliderStyle(juce::Slider::LinearVertical);
  masterIemSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
  masterIemSlider.setRange(0.0, 1.0);
  masterIemSlider.setValue(1.0);
  masterIemSlider.onValueChange = [this] {
    engine.setIemMasterLevel((float)masterIemSlider.getValue());
  };

  // Labels & VU Meters
  addAndMakeVisible(fohLabel);
  fohLabel.setFont(BoutiqueLookAndFeel::condensedFont(13.0f, 0.08f));
  fohLabel.setJustificationType(juce::Justification::centred);

  addAndMakeVisible(iemLabel);
  iemLabel.setFont(BoutiqueLookAndFeel::condensedFont(13.0f, 0.08f));
  iemLabel.setJustificationType(juce::Justification::centred);

  addAndMakeVisible(masterVuMeterL);
  addAndMakeVisible(masterVuMeterR);

  // FX Slots for FOH / IEM masters
  for (int i = 0; i < 3; ++i) {
    addAndMakeVisible(fohFxBtns[i]);
    bool fohHas = !engine.getMasterPluginName(true, i).isEmpty();
    Fanfare::setButtonRole(fohFxBtns[i], Fanfare::ButtonRole::PluginSlot);
    fohFxBtns[i].getProperties().set("isPluginSlot", true);
    fohFxBtns[i].getProperties().set("hasPlugin", fohHas);
    fohFxBtns[i].getProperties().set(
        "slotAccent", (int)ThemeManager::get(Theme::Role::foh).getARGB());
    fohFxBtns[i].setButtonText(fohHas ? engine.getMasterPluginName(true, i)
                                      : ("FOH " + juce::String(i + 1)));
    fohFxBtns[i].onClick = [this, i] { showMasterPluginMenu(true, i); };

    addAndMakeVisible(fohEditGuiBtns[i]);
    fohEditGuiBtns[i].setButtonText("E");
    Fanfare::setButtonRole(fohEditGuiBtns[i], Fanfare::ButtonRole::Subtle);
    fohEditGuiBtns[i].onClick = [this, i] { openMasterPluginEditor(true, i); };

    addAndMakeVisible(iemFxBtns[i]);
    bool iemHas = !engine.getMasterPluginName(false, i).isEmpty();
    Fanfare::setButtonRole(iemFxBtns[i], Fanfare::ButtonRole::PluginSlot);
    iemFxBtns[i].getProperties().set("isPluginSlot", true);
    iemFxBtns[i].getProperties().set("hasPlugin", iemHas);
    iemFxBtns[i].getProperties().set(
        "slotAccent", (int)ThemeManager::get(Theme::Role::iem).getARGB());
    iemFxBtns[i].setButtonText(iemHas ? engine.getMasterPluginName(false, i)
                                      : ("IEM " + juce::String(i + 1)));
    iemFxBtns[i].onClick = [this, i] { showMasterPluginMenu(false, i); };

    addAndMakeVisible(iemEditGuiBtns[i]);
    iemEditGuiBtns[i].setButtonText("E");
    Fanfare::setButtonRole(iemEditGuiBtns[i], Fanfare::ButtonRole::Subtle);
    iemEditGuiBtns[i].onClick = [this, i] { openMasterPluginEditor(false, i); };
  }

  // Main Output WAV Recorder buttons (quick REC + WAV manager/player modal)
  addAndMakeVisible(masterRecBtn);
  masterRecBtn.setButtonText(TR_ID("button:fb9b4305", "REC"));
  masterRecBtn.setTooltip("Record Main L/R output to 24-bit WAV (click again to stop)");
  masterRecBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF6E2020));
  masterRecBtn.onClick = [this] {
    auto &rec = engine.getMasterWavRecorder();
    if (rec.isRecording()) {
      auto saved = rec.stopRecording();
      if (saved.existsAsFile())
        rec.loadFileForPlayback(saved);
    } else {
      rec.stopPlayback();
      rec.startRecording();
    }
  };

  addAndMakeVisible(masterWavBtn);
  masterWavBtn.setButtonText("WAV");
  masterWavBtn.setTooltip("Open Main WAV Recorder (name, save, load & play recordings)");
  Fanfare::setButtonRole(masterWavBtn, Fanfare::ButtonRole::Subtle);
  masterWavBtn.onClick = [this] { openMasterWavRecorderModal(); };
}

void MainComponent::openMasterWavRecorderModal() {
  if (wavRecorderOverlay != nullptr) {
    wavRecorderOverlay.reset();
    return;
  }
  wavRecorderOverlay = std::make_unique<MasterWavRecorderModal>(
      engine.getMasterWavRecorder(), [this] { wavRecorderOverlay.reset(); });
  addAndMakeVisible(wavRecorderOverlay.get());
  wavRecorderOverlay->updateForHostBounds(getLocalBounds());
  wavRecorderOverlay->toFront(true);
}

void MainComponent::setupStudioShell() {
  for (juce::Component *c : std::initializer_list<juce::Component *>{
           &saveBtn, &loadBtn, &exitBtn, &gigNotepadBtn, &webRemoteBtn,
           &quickStartBtn, &mainHelpBtn, &midiMonitorToggle, &settingsGearBtn,
           &toggleLibraryBtn, &setupBuilderBtn, &saveSceneBtn, &renameSceneBtn,
           &deleteSceneBtn, &freshBuildToggle, &autoCollapseToggle,
           &stripWidthLabel, &stripWidthSlider})
    c->setVisible(false);

  menuBar = std::make_unique<juce::MenuBarComponent>(this);
  addAndMakeVisible(menuBar.get());

  addAndMakeVisible(toolRail);
  toolRail.onTool = [this](int t) { onToolRail(t); };

  // The queue row moves into the Queue sidebar context.
  juce::Array<Fanfare::QueueButtonComponent *> tiles;
  for (auto *q : queueButtons)
    tiles.add(q);
  saveSetBtn.setButtonText("Save map");
  loadSetBtn.setButtonText("Load map");
  saveSetBtn.setTooltip(
      "Save the song shortcuts as a queue map (.orset)");
  loadSetBtn.setTooltip("Load song shortcuts from a queue map");
  Fanfare::setButtonRole(saveSetBtn, Fanfare::ButtonRole::Subtle);
  Fanfare::setButtonRole(loadSetBtn, Fanfare::ButtonRole::Subtle);
  queueTilesPanel.setContent(tiles, {&loadSetBtn, &saveSetBtn});
  libraryPanel->setQueueContent(&queueTilesPanel);

  addSceneBtn.setButtonText("+ Song");
  addSceneBtn.setTooltip(
      "Add a song to the active setlist");
  Fanfare::setButtonRole(addSceneBtn, Fanfare::ButtonRole::Subtle);
  addAndMakeVisible(sceneMenuBtn);
  Fanfare::setButtonRole(sceneMenuBtn, Fanfare::ButtonRole::Subtle);
  sceneMenuBtn.setTooltip(
      "Top-bar Setlist actions (or right-click any song tile)");
  sceneMenuBtn.onClick = [this] { showSceneMenu(); };

  // Overflow button: lists song slots that no longer fit in the top Setlist bar
  addAndMakeVisible(sceneOverflowBtn);
  Fanfare::setButtonRole(sceneOverflowBtn, Fanfare::ButtonRole::Subtle);
  sceneOverflowBtn.setTooltip(
      "Setlist songs hidden by a narrow window - click to load one");
  sceneOverflowBtn.onClick = [this] {
    juce::PopupMenu m;
    juce::Component::SafePointer<MainComponent> safeThis(this);
    if (topBarMode == TopBarMode::Snapshots) {
      m.addSectionHeader(TR("More Snapshots"));
      const int cur = engine.getCurrentSceneIndex();
      for (int idx : hiddenSceneIndices) {
        if (!juce::isPositiveAndBelow(idx, engine.getNumScenes()))
          continue;
        m.addItem(idx + 1, juce::String(idx + 1) + "  " + engine.getSceneName(idx),
                  true, idx == cur);
      }
      m.showMenuAsync(
          juce::PopupMenu::Options().withTargetComponent(&sceneOverflowBtn),
          [safeThis](int result) {
            if (safeThis != nullptr && result > 0)
              safeThis->recallSnapshot(result - 1);
          });
      return;
    }
    m.addSectionHeader("More Setlist Songs");
    const auto entries = Fanfare::SetlistManager::getInstance().getEntries();
    for (int idx : hiddenSceneIndices) {
      if (!juce::isPositiveAndBelow(idx, (int)entries.size()))
        continue;
      const auto& file = entries[(size_t)idx].file;
      auto label = file.getFileNameWithoutExtension();
      if (!file.existsAsFile())
        label += " (Missing)";
      m.addItem(idx + 1, juce::String(idx + 1) + "  " + label);
    }
    m.showMenuAsync(
        juce::PopupMenu::Options().withTargetComponent(&sceneOverflowBtn),
        [safeThis, entries](int result) {
          if (safeThis != nullptr && juce::isPositiveAndBelow(result - 1, (int)entries.size()))
            safeThis->jumpToSetlistEntry(entries[(size_t)(result - 1)].id);
        });
  };

  addChildComponent(topSnapshotAddBtn);
  topSnapshotAddBtn.setButtonText(TR("+ Snap"));
  Fanfare::setButtonRole(topSnapshotAddBtn, Fanfare::ButtonRole::Subtle);
  topSnapshotAddBtn.setTooltip(TR("Capture current strip state as a new Snapshot"));
  topSnapshotAddBtn.onClick = [this] {
    if (snapshotRail.onAdd)
      snapshotRail.onAdd();
  };

  addChildComponent(topSnapshotUpdateBtn);
  topSnapshotUpdateBtn.setButtonText(TR("Update"));
  Fanfare::setButtonRole(topSnapshotUpdateBtn, Fanfare::ButtonRole::Subtle);
  topSnapshotUpdateBtn.setTooltip(TR("Overwrite active Snapshot with current strip state"));
  topSnapshotUpdateBtn.onClick = [this] {
    if (snapshotRail.onUpdateActive)
      snapshotRail.onUpdateActive();
  };

  // Far-right vertical Snapshots rail (instant strip mutes/levels/ranges/DSP, zero VST reload)
  addAndMakeVisible(snapshotRail);
  snapshotRail.onRecall = [this](int idx) { recallSnapshot(idx); };
  snapshotRail.onRightClick = [this](int idx, juce::Component* src) {
    showSnapshotContextMenu(idx, src);
  };
  snapshotRail.onAdd = [this]() {
    const int nextNum = engine.getNumScenes() + 1;
    auto *alert = new juce::AlertWindow(
        "New Snapshot",
        "Capture current strip mutes, levels, key ranges & DSP.\nShort name (~8 chars fits best):",
        juce::AlertWindow::QuestionIcon);
    alert->addTextEditor("name", "SNAP " + juce::String(nextNum));
    alert->addButton("Capture", 1, juce::KeyPress(juce::KeyPress::returnKey));
    alert->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    juce::Component::SafePointer<MainComponent> safeThis(this);
    juce::Component::SafePointer<juce::AlertWindow> safeAlert(alert);
    alert->enterModalState(
        true,
        juce::ModalCallbackFunction::create([safeThis, safeAlert](int result) {
          if (safeThis != nullptr && safeAlert != nullptr && result == 1) {
            juce::String snapName = safeAlert->getTextEditorContents("name").trim();
            if (snapName.isEmpty())
              snapName = "SNAP " + juce::String(safeThis->engine.getNumScenes() + 1);
            safeThis->engine.createNewScene(snapName);
            const int newIdx = safeThis->engine.getNumScenes() - 1;
            safeThis->engine.setCurrentSceneIndex(newIdx);
            safeThis->refreshSnapshotRail();
            safeThis->showSongStatus("SNAP CAPTURED: " + snapName);
          }
        }),
        true);
  };
  snapshotRail.onUpdateActive = [this]() {
    const int idx = engine.getCurrentSceneIndex();
    if (idx >= 0 && idx < engine.getNumScenes()) {
      engine.saveCurrentStateToScene(idx);
      showSongStatus("SNAP UPDATED: " + engine.getSceneName(idx));
    }
  };
  snapshotRail.onCollapsedChanged = [this]() {
    resized();
    repaint();
  };
  refreshSnapshotRail();

  addAndMakeVisible(stageKeysBtn);
  stageKeysBtn.setButtonText(TR("KEYS"));
  stageKeysBtn.setClickingTogglesState(true);
  stageKeysBtn.setToggleState(showStageKeyboard, juce::dontSendNotification);
  Fanfare::setButtonRole(stageKeysBtn, showStageKeyboard
                                           ? Fanfare::ButtonRole::Primary
                                           : Fanfare::ButtonRole::Standard);
  stageKeysBtn.setTooltip("Show/hide 88-key Stage Keyboard monitor & split range editor");
  stageKeysBtn.onClick = [this] {
    setStageKeyboardVisible(stageKeysBtn.getToggleState());
  };

  Fanfare::StageKeyboardDock::Callbacks kbCbs;
  kbCbs.onAuditionMidi = [this](const juce::MidiMessage &m) {
    queuePlayableMidi(nullptr, m);
    if (m.isNoteOn() && m.getVelocity() > 0 && samplerOverlay != nullptr) {
      samplerOverlay->handleMidiNote(m.getNoteNumber());
    }
    if (m.isNoteOn() && m.getVelocity() > 0 &&
        hasMidiNoteLearner.load(std::memory_order_acquire) &&
        activeMidiNoteLearner != nullptr) {
      if (auto *l = dynamic_cast<IMidiNoteLearner *>(
              activeMidiNoteLearner.getComponent())) {
        l->handleMidiNote(m.getNoteNumber());
        for (auto *sc : rackSlotComponents) {
          if (sc != nullptr)
            sc->repaint();
        }
      }
    }
  };
  kbCbs.onArmNoteLearner = [this](juce::Component *learner) {
    if (learner != nullptr && noteRangeOverlay != nullptr)
      noteRangeOverlay->disarmLearn();
    setActiveMidiNoteLearner(learner);
  };
  kbCbs.onCollapseRequested = [this] {
    setStageKeyboardVisible(false);
  };
  kbCbs.onRangeEdited = [this] {
    for (auto *sc : rackSlotComponents) {
      if (sc != nullptr)
        sc->repaint();
    }
  };
  kbCbs.onLayerSelected = [this](int layerIdx) {
    if (noteRangeOverlay != nullptr)
      noteRangeOverlay->setActiveSocket(layerIdx);
  };
  kbCbs.onSamplerEdited = [this](int, int padIdx) {
    if (samplerOverlay != nullptr)
      samplerOverlay->refreshFromModel(padIdx);
    for (auto *sc : rackSlotComponents) {
      if (sc != nullptr)
        sc->repaint();
    }
  };
  stageKeyboardDock = std::make_unique<Fanfare::StageKeyboardDock>(
      engine, liveMidiMonitor, std::move(kbCbs));
  addAndMakeVisible(stageKeyboardDock.get());

  panicBtn.setButtonText("Panic");
  panicBtn.setTooltip(
      "Panic (P): silences all stuck notes and flushes audio buffers.");
  resetAudioBtn.setVisible(true);
  resetAudioBtn.setButtonText("Reset Audio");
  Fanfare::setButtonRole(resetAudioBtn, Fanfare::ButtonRole::Subtle);
  resetAudioBtn.setTooltip(
      "Reset Audio: closes and re-opens the ASIO driver (~1s) if output drops out mid-gig.");
  prevSetlistBtn.setButtonText("<");
  nextSetlistBtn.setButtonText(">");
  prevSetlistBtn.setTooltip("Previous song in the setlist");
  nextSetlistBtn.setTooltip("Next song in the setlist (Space)");
  Fanfare::setButtonRole(prevSetlistBtn, Fanfare::ButtonRole::Subtle);
  Fanfare::setButtonRole(nextSetlistBtn, Fanfare::ButtonRole::Subtle);
  setupNameLabel.setFont(BoutiqueLookAndFeel::uiFont(17.0f, true));
  setupNameLabel.setJustificationType(juce::Justification::centred);
  midiMonitorLabel.setFont(BoutiqueLookAndFeel::monoFont(11.0f));
  for (auto *l :
       {&cpuLabel, &ramLabel, &latencyLabel, &xrunsLabel, &clockLabel})
    l->setFont(BoutiqueLookAndFeel::monoFont(11.0f));
  preloadStatusLabel.setFont(BoutiqueLookAndFeel::uiFont(12.0f));

  setSidebarContext(Fanfare::ToolRail::Songs);
}

void MainComponent::openPedalboardOverlay(int slotIndex, int chainIndex) {
  auto *slot = engine.getSlot(slotIndex);
  if (!slot)
    return;
  juce::Component::SafePointer<MainComponent> safeThis(this);
  Fanfare::PedalboardComponent::Callbacks cbs;
  cbs.onPickPlugin = [safeThis, slotIndex, chainIndex](int pedalIdx, juce::Component *anchor,
                                                       std::function<void()> onUpdated) {
    if (safeThis == nullptr)
      return;
    juce::PopupMenu m;
    m.addSectionHeader("Built-In Native FX");
    for (int nt = 1; nt < (int)Fanfare::PedalboardProcessor::NativeFxType::kNumTypes; ++nt) {
      auto type = (Fanfare::PedalboardProcessor::NativeFxType)nt;
      m.addItem(1000 + nt, Fanfare::PedalboardProcessor::nativeFxDisplayName(type));
    }
    m.addSeparator();
    m.addSectionHeader("VST3 / AU Effects");
    const int nPlug = safeThis->engine.getNumAvailablePlugins();
    for (int p = 0; p < nPlug; ++p)
      m.addItem(p + 1, safeThis->engine.getAvailablePluginName(p));
    m.addSeparator();
    m.addItem(-1, "(Clear Pedal)");

    m.showMenuAsync(
        juce::PopupMenu::Options().withTargetComponent(anchor),
        [safeThis, slotIndex, chainIndex, pedalIdx, onUpdated](int res) {
          if (safeThis == nullptr || res == 0)
            return;
          auto *s = safeThis->engine.getSlot(slotIndex);
          if (!s) return;
          auto &pb = s->getPedalboard(chainIndex);
          if (res >= 1001 && res < 1000 + (int)Fanfare::PedalboardProcessor::NativeFxType::kNumTypes) {
            if (auto *oldP = pb.getPedalPlugin(pedalIdx))
              safeThis->closePluginWindowForInstance(oldP);
            auto old = pb.setPedalNativeFx(pedalIdx, (Fanfare::PedalboardProcessor::NativeFxType)(res - 1000));
            if (old) {
              FanfareLog::safeExecutePluginCall([&]() {
                old->releaseResources();
                old.reset();
              }, "Pedalboard replace with native FX");
            }
            if (onUpdated) onUpdated();
            return;
          }
          if (res == -1) {
            if (auto *oldP = pb.getPedalPlugin(pedalIdx))
              safeThis->closePluginWindowForInstance(oldP);
            safeThis->engine.loadPluginIntoPedalboardSlot(
                slotIndex, chainIndex, pedalIdx, -1,
                [onUpdated](bool, const juce::String &) {
                  if (onUpdated) onUpdated();
                });
            return;
          }
          if (res > 0) {
            if (auto *oldP = pb.getPedalPlugin(pedalIdx))
              safeThis->closePluginWindowForInstance(oldP);
            safeThis->engine.loadPluginIntoPedalboardSlot(
                slotIndex, chainIndex, pedalIdx, res - 1,
                [onUpdated](bool ok, const juce::String &err) {
                  if (!ok && err.isNotEmpty())
                    juce::AlertWindow::showMessageBoxAsync(
                        juce::MessageBoxIconType::WarningIcon,
                        "Pedal Load Failed", err);
                  if (onUpdated) onUpdated();
                });
          }
        });
  };
  cbs.onOpenPedalGui = [safeThis, slotIndex, chainIndex](int pedalIdx) {
    if (safeThis == nullptr) return;
    auto *s = safeThis->engine.getSlot(slotIndex);
    if (!s) return;
    auto *plugin = s->getPedalboard(chainIndex).getPedalPlugin(pedalIdx);
    if (!plugin || !plugin->hasEditor()) return;
    for (auto *w : safeThis->activePluginWindows) {
      if (auto *pw = dynamic_cast<PluginWindow *>(w)) {
        if (pw->pluginInstance == plugin) {
          pw->showEditor();
          return;
        }
      }
    }
    if (auto *ed = plugin->createEditorIfNeeded()) {
      auto *win = new PluginWindow(plugin->getName(), ed, plugin,
                                   safeThis.getComponent());
      if (!win->usesAudioUnitWindowPlacement()) {
        win->centreWithSize(ed->getWidth(), ed->getHeight());
        win->setVisible(true);
      }
      safeThis->activePluginWindows.add(win);
    }
  };
  cbs.onBeforeDestroyPlugin = [safeThis](juce::AudioPluginInstance *p) {
    if (safeThis != nullptr && p != nullptr)
      safeThis->closePluginWindowForInstance(p);
  };
  cbs.onApplyBoardState = [safeThis, slotIndex, chainIndex](const juce::var &st,
                                                            std::function<void()> onDone) {
    if (safeThis == nullptr) return;
    auto *s = safeThis->engine.getSlot(slotIndex);
    if (s) {
      auto &pb = s->getPedalboard(chainIndex);
      for (int k = 0; k < Fanfare::PedalboardProcessor::kMaxPedals; ++k) {
        if (auto *p = pb.getPedalPlugin(k))
          safeThis->closePluginWindowForInstance(p);
      }
    }
    safeThis->engine.applyPedalboardState(slotIndex, chainIndex, st, std::move(onDone));
  };
  cbs.onClose = [safeThis] {
    if (safeThis != nullptr) {
      safeThis->pedalboardOverlay.reset();
      safeThis->resized();
    }
  };
  pedalboardOverlay.reset(new Fanfare::PedalboardComponent(*slot, chainIndex, std::move(cbs)));
  addAndMakeVisible(pedalboardOverlay.get());
  pedalboardOverlay->updateForHostBounds(getLocalBounds());
}
