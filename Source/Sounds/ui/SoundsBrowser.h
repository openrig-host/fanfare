#pragma once

#include <JuceHeader.h>
#include "../../I18n.h"
#include <functional>
#include <vector>
#include "../../BoutiqueLookAndFeel.h"
#include "../../ButtonRoles.h"
#include "../../RackSlot.h"
#include "../../ThemeManager.h"
#include "../EnginePresetSources.h"
#include "../SoundLoader.h"
#include "SoundCategoryArtwork.h"
#include "SoundInfoPanel.h"

namespace Fanfare::Sounds::Ui {

class SoundsBrowser : public juce::Component {
public:
  struct Callbacks {
    std::function<void()> onSoundLoaded;
    std::function<void()> onEditActiveEngine;
    std::function<void()> onOpenSoundLibrary;
    std::function<void()> onClose;
  };

  SoundsBrowser(RackSlot &targetSlot, int targetChainIndex,
                const juce::File &soundLibRoot, Callbacks cbs)
      : slot(targetSlot), chainIndex(targetChainIndex),
        libraryRoot(soundLibRoot), callbacks(std::move(cbs)),
        categoryModel(*this), gridModel(*this) {
    setWantsKeyboardFocus(true);

    searchBox.setTextToShowWhenEmpty(TR_ID("snd:search", "Search sounds across all 5 built-in engines..."),
                                     ThemeManager::get(Theme::Role::textDim));
    searchBox.setColour(juce::TextEditor::backgroundColourId,
                        ThemeManager::get(Theme::Role::sunken));
    searchBox.setColour(juce::TextEditor::textColourId,
                        ThemeManager::get(Theme::Role::text));
    searchBox.setColour(juce::TextEditor::outlineColourId,
                        ThemeManager::get(Theme::Role::border));
    searchBox.setColour(juce::TextEditor::focusedOutlineColourId,
                        ThemeManager::get(Theme::Role::accent));
    searchBox.onTextChange = [this] { rebuildFiltered(); };
    searchBox.onEscapeKey = [this] { dismiss(); };
    addAndMakeVisible(searchBox);

    showAllBtn.setButtonText(TR_ID("button:baba0318", "CURATED"));
    showAllBtn.setTooltip(TR_ID("tooltip:324102f7", "Switch between hand-picked stage sounds and the full archive"));
    showAllBtn.setClickingTogglesState(true);
    setButtonRole(showAllBtn, ButtonRole::Standard);
    showAllBtn.onClick = [this] {
      showAllArchive = showAllBtn.getToggleState();
      showAllBtn.setButtonText(showAllArchive ? "SHOWING ALL" : "CURATED");
      setButtonRole(showAllBtn, showAllArchive ? ButtonRole::Primary : ButtonRole::Standard);
      rebuildCategories();
      rebuildFiltered();
    };
    addAndMakeVisible(showAllBtn);

    closeBtn.setButtonText(TR_ID("chrome:close", "Close"));
    setButtonRole(closeBtn, ButtonRole::Subtle);
    closeBtn.onClick = [this] { dismiss(); };
    addAndMakeVisible(closeBtn);

    categoryList.setColour(juce::ListBox::backgroundColourId,
                           ThemeManager::get(Theme::Role::sunken));
    categoryList.setColour(juce::ListBox::outlineColourId,
                           ThemeManager::get(Theme::Role::border));
    categoryList.setOutlineThickness(1);
    addAndMakeVisible(categoryList);

    soundGrid.setColour(juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
    soundGrid.setColour(juce::ListBox::outlineColourId,
                        ThemeManager::get(Theme::Role::border));
    soundGrid.setOutlineThickness(1);
    addAndMakeVisible(soundGrid);
    categoryList.setRowHeight(34);
    categoryList.setModel(&categoryModel);

    soundGrid.setRowHeight(40);
    soundGrid.setModel(&gridModel);

    infoPanel.onEditClicked = [this] {
      auto editCb = callbacks.onEditActiveEngine;
      auto closeCb = callbacks.onClose;
      juce::MessageManager::callAsync([closeCb = std::move(closeCb),
                                       editCb = std::move(editCb)] {
        if (closeCb)
          closeCb();
        if (editCb)
          editCb();
      });
    };
    infoPanel.onDownloadClicked = [this] {
      auto dlCb = callbacks.onOpenSoundLibrary;
      auto closeCb = callbacks.onClose;
      juce::MessageManager::callAsync([closeCb = std::move(closeCb),
                                       dlCb = std::move(dlCb)] {
        if (closeCb)
          closeCb();
        if (dlCb)
          dlCb();
      });
    };
    addAndMakeVisible(infoPanel);

    allSounds = collectAllSounds(libraryRoot);
    slotBlocked = !canLoadIntoSlot(slot, chainIndex);
    if (slotBlocked) {
      infoPanel.setSelection(
          nullptr, false,
          TR("This slot already has an instrument. Pick an empty slot, or clear this one first."),
          true);
    }
    rebuildCategories();
    rebuildFiltered();
    infoPanel.setHeroArtwork(artworkCache.getForCategoryId(selectedCategoryId));
  }

  void updateForHostBounds(juce::Rectangle<int> host) {
    const int w = juce::jlimit(760, 1180, static_cast<int>(host.getWidth() * 0.84f));
    const int h = juce::jlimit(500, 740, static_cast<int>(host.getHeight() * 0.80f));
    if (overlayDragger.userMoved && getWidth() > 0 && getHeight() > 0) {
      setBounds(getX(), getY(), w, h);
      Fanfare::OverlayDragger::clampToParent(*this);
    } else {
      setBounds(host.withSizeKeepingCentre(w, h));
    }
  }

  void mouseDown(const juce::MouseEvent &e) override { overlayDragger.beginDrag(*this, e, 48); }
  void mouseDrag(const juce::MouseEvent &e) override { overlayDragger.continueDrag(*this, e); }
  void mouseUp(const juce::MouseEvent &) override { overlayDragger.endDrag(); }

  bool keyPressed(const juce::KeyPress &key) override {
    if (key == juce::KeyPress::escapeKey) {
      dismiss();
      return true;
    }
    return false;
  }

  void resized() override {
    auto area = getLocalBounds().reduced(12);
    auto topBar = area.removeFromTop(34);
    titleRect = topBar.removeFromLeft(250);
    closeBtn.setBounds(topBar.removeFromRight(66).reduced(0, 3));
    topBar.removeFromRight(6);
    showAllBtn.setBounds(topBar.removeFromRight(108).reduced(0, 3));
    topBar.removeFromRight(8);
    searchBox.setBounds(topBar.reduced(0, 3));

    area.removeFromTop(8);
    auto rightArea = area.removeFromRight(268);
    area.removeFromRight(8);
    auto leftArea = area.removeFromLeft(224);
    area.removeFromLeft(8);

    categoryList.setBounds(leftArea);
    infoPanel.setBounds(rightArea);

    const int nextCols = area.getWidth() >= 480 ? 2 : 1;
    if (nextCols != gridColumns) {
      gridColumns = nextCols;
      soundGrid.updateContent();
    }
    gridBounds = area;
    soundGrid.setBounds(area);
  }

  void paint(juce::Graphics &g) override {
    const auto &t = ThemeManager::getInstance().active();
    const auto b = getLocalBounds().toFloat();
    g.setColour(t.background);
    g.fillRoundedRectangle(b, 6.0f);
    g.setColour(t.accent.withAlpha(0.75f));
    g.drawRoundedRectangle(b.reduced(0.5f), 6.0f, 1.2f);

    g.setColour(t.text);
    g.setFont(BoutiqueLookAndFeel::condensedFont(16.0f, 0.08f));
    g.drawText(TR_ID("drawtext:ac7303cc", "FANFARE SOUNDS"), titleRect.withHeight(19),
               juce::Justification::centredLeft, false);

    g.setColour(t.textDim);
    g.setFont(BoutiqueLookAndFeel::monoFont(10.0f, false));
    const juce::String sep = "  " + juce::String::charToString(0x00B7) + "  ";
    g.drawText(slot.getName() + sep + "SLOT " + juce::String(chainIndex + 1) +
                   "  (" + juce::String(filteredIndices.size()) + ")",
               titleRect.withTrimmedTop(18), juce::Justification::centredLeft, true);

    if (!gridBounds.isEmpty()) {
      const auto gb = gridBounds.toFloat();
      g.setColour(t.sunken);
      g.fillRect(gb);
      const auto backdrop = artworkCache.getStageBackdrop();
      if (backdrop.isValid()) {
        juce::Graphics::ScopedSaveState ss(g);
        g.reduceClipRegion(gridBounds);
        g.setOpacity(0.42f);
        g.drawImage(backdrop, gb, juce::RectanglePlacement::fillDestination);
        g.setOpacity(1.0f);
        juce::ColourGradient scrim(t.sunken.withAlpha(0.72f), gb.getX(), gb.getY(),
                                   t.sunken.withAlpha(0.18f), gb.getX(), gb.getBottom(), false);
        g.setGradientFill(scrim);
        g.fillRect(gb);
      }
    }

    if (filteredIndices.empty() && !gridBounds.isEmpty()) {
      g.setColour(t.textDim);
      g.setFont(BoutiqueLookAndFeel::uiFont(13.5f, false));
      g.drawFittedText(
          "No sounds match your filter. Clear the search or switch to SHOWING ALL.",
          gridBounds.reduced(24), juce::Justification::centred, 3);
    }
  }

private:
  struct CategoryRow {
    juce::String label;
    int catId = -1; // -1 = All
    int count = 0;
  };

  class CategoryModel : public juce::ListBoxModel {
  public:
    explicit CategoryModel(SoundsBrowser &b) : owner(b) {}
    int getNumRows() override { return static_cast<int>(owner.categoryRows.size()); }
    void paintListBoxItem(int row, juce::Graphics &g, int w, int h, bool selected) override {
      if (!juce::isPositiveAndBelow(row, getNumRows()))
        return;
      const auto &t = ThemeManager::getInstance().active();
      const auto &cr = owner.categoryRows[static_cast<size_t>(row)];
      if (selected) {
        g.setColour(t.raised);
        g.fillRect(0, 0, w, h);
        g.setColour(t.accent);
        g.fillRect(0, 0, 3, h);
      }
      const auto thumbBox = juce::Rectangle<float>(8.0f, (h - 24.0f) * 0.5f, 38.0f, 24.0f);
      const auto thumb = owner.artworkCache.getForCategoryId(cr.catId);
      if (thumb.isValid()) {
        juce::Graphics::ScopedSaveState ss(g);
        juce::Path clip;
        clip.addRoundedRectangle(thumbBox, 2.5f);
        g.reduceClipRegion(clip);
        g.drawImage(thumb, thumbBox, juce::RectanglePlacement::fillDestination);
      }
      g.setColour(selected ? t.accent : t.border);
      g.drawRoundedRectangle(thumbBox, 2.5f, 0.8f);

      g.setColour(selected ? t.text : t.textDim);
      g.setFont(BoutiqueLookAndFeel::uiFont(12.2f, selected));
      g.drawText(cr.label, 52, 0, w - 88, h, juce::Justification::centredLeft, true);
      g.setColour(t.textFaint);
      g.setFont(BoutiqueLookAndFeel::monoFont(10.0f, false));
      g.drawText(juce::String(cr.count), w - 36, 0, 28, h,
                 juce::Justification::centredRight, false);
    }
    void listBoxItemClicked(int row, const juce::MouseEvent &) override {
      if (!juce::isPositiveAndBelow(row, getNumRows()))
        return;
      owner.selectedCategoryId = owner.categoryRows[static_cast<size_t>(row)].catId;
      owner.infoPanel.setHeroArtwork(owner.artworkCache.getForCategoryId(owner.selectedCategoryId));
      owner.rebuildFiltered();
    }

  private:
    SoundsBrowser &owner;
  };

  class GridModel : public juce::ListBoxModel {
  public:
    explicit GridModel(SoundsBrowser &b) : owner(b) {}
    int getNumRows() override {
      const int cols = juce::jmax(1, owner.gridColumns);
      return (static_cast<int>(owner.filteredIndices.size()) + cols - 1) / cols;
    }
    void paintListBoxItem(int row, juce::Graphics &g, int w, int h, bool) override {
      const auto &t = ThemeManager::getInstance().active();
      const int cols = juce::jmax(1, owner.gridColumns);
      const int gap = 6;
      const int cellW = juce::jmax(40, (w - (cols - 1) * gap - 6) / cols);

      for (int c = 0; c < cols; ++c) {
        const size_t pos = static_cast<size_t>(row * cols + c);
        if (pos >= owner.filteredIndices.size())
          break;
        const int allIdx = owner.filteredIndices[pos];
        const auto &e = owner.allSounds[static_cast<size_t>(allIdx)];
        const bool active = (allIdx == owner.activeAllIndex);

        const auto tile = juce::Rectangle<int>(3 + c * (cellW + gap), 3, cellW, h - 6);
        const auto tf = tile.toFloat();
        g.setColour(active ? t.raised.withAlpha(0.94f) : t.panel.withAlpha(0.88f));
        g.fillRoundedRectangle(tf, 3.5f);
        g.setColour(active ? t.accent : t.border);
        g.drawRoundedRectangle(tf.reduced(0.5f), 3.5f, active ? 1.4f : 0.9f);

        auto inner = tile.reduced(9, 3);
        if (e.needsDownload) {
          auto dlBadge = inner.removeFromRight(62).reduced(0, 5);
          g.setColour(t.foh.withAlpha(0.18f));
          g.fillRoundedRectangle(dlBadge.toFloat(), 2.0f);
          g.setColour(t.foh);
          g.setFont(BoutiqueLookAndFeel::condensedFont(9.0f, 0.04f));
          g.drawText(TR_ID("drawtext:f87a7ee3", "DOWNLOAD"), dlBadge, juce::Justification::centred, false);
          inner.removeFromRight(4);
        } else {
          auto badge = inner.removeFromRight(58).reduced(0, 5);
          g.setColour(t.panelAlt);
          g.fillRoundedRectangle(badge.toFloat(), 2.0f);
          g.setColour(active ? t.accent : t.textFaint);
          g.setFont(BoutiqueLookAndFeel::condensedFont(9.2f, 0.04f));
          g.drawText(e.badge, badge, juce::Justification::centred, false);
          inner.removeFromRight(5);
        }

        g.setColour(active ? t.text : t.textDim);
        g.setFont(BoutiqueLookAndFeel::uiFont(12.5f, active));
        g.drawText(e.displayName, inner, juce::Justification::centredLeft, true);
      }
    }
    void listBoxItemClicked(int row, const juce::MouseEvent &e) override {
      const int cols = juce::jmax(1, owner.gridColumns);
      const int w = owner.soundGrid.getVisibleContentWidth();
      const int gap = 6;
      const int cellW = juce::jmax(40, (w - (cols - 1) * gap - 6) / cols);
      const int col = juce::jlimit(0, cols - 1, (e.x - 3) / (cellW + gap));
      const size_t pos = static_cast<size_t>(row * cols + col);
      if (pos < owner.filteredIndices.size())
        owner.activateSound(owner.filteredIndices[pos]);
    }

  private:
    SoundsBrowser &owner;
  };

  void rebuildCategories() {
    categoryRows.clear();
    int total = 0;
    std::array<int, kCategoryCount> counts{};
    for (const auto &e : allSounds) {
      if (!showAllArchive && !e.isCurated && !e.isUser)
        continue;
      ++total;
      counts[static_cast<size_t>(e.category)]++;
    }
    categoryRows.push_back({"All Sounds", -1, total});
    for (int i = 0; i < kCategoryCount; ++i) {
      if (counts[static_cast<size_t>(i)] > 0)
        categoryRows.push_back({categoryLabel(static_cast<SoundCategory>(i)), i,
                                counts[static_cast<size_t>(i)]});
    }
    categoryList.updateContent();
    int selRow = 0;
    for (size_t i = 0; i < categoryRows.size(); ++i)
      if (categoryRows[i].catId == selectedCategoryId)
        selRow = static_cast<int>(i);
    categoryList.selectRow(selRow, false, true);
  }

  void rebuildFiltered() {
    const juce::String q = searchBox.getText().trim();
    filteredIndices.clear();
    for (size_t i = 0; i < allSounds.size(); ++i) {
      const auto &e = allSounds[i];
      if (!showAllArchive && !e.isCurated && !e.isUser)
        continue;
      if (selectedCategoryId >= 0 &&
          static_cast<int>(e.category) != selectedCategoryId)
        continue;
      if (q.isNotEmpty() &&
          !e.displayName.containsIgnoreCase(q) &&
          !e.subtitle.containsIgnoreCase(q) &&
          !e.badge.containsIgnoreCase(q))
        continue;
      filteredIndices.push_back(static_cast<int>(i));
    }
    soundGrid.updateContent();
    repaint();
  }

  void activateSound(int allIdx) {
    if (!juce::isPositiveAndBelow(allIdx, static_cast<int>(allSounds.size())))
      return;
    activeAllIndex = allIdx;
    const auto entry = allSounds[static_cast<size_t>(allIdx)];

    juce::String msg;
    juce::Component::SafePointer<SoundsBrowser> safeThis(this);
    const auto res = loadSoundIntoSlotSeamless(
        slot, chainIndex, entry, libraryRoot, msg,
        [safeThis, allIdx, entry](LoadResult finalRes, const juce::String &finalMsg) {
          if (safeThis == nullptr || safeThis->activeAllIndex != allIdx)
            return;
          const bool ok = (finalRes == LoadResult::Loaded);
          safeThis->infoPanel.setSelection(&entry, ok, finalMsg, !ok);
          if (ok && safeThis->callbacks.onSoundLoaded)
            safeThis->callbacks.onSoundLoaded();
          safeThis->soundGrid.repaint();
        });

    infoPanel.setHeroArtwork(artworkCache.getForCategoryId(static_cast<int>(entry.category)));
    if (res == LoadResult::Staging) {
      infoPanel.setSelection(&entry, false, msg, false);
    } else {
      const bool loaded = (res == LoadResult::Loaded);
      infoPanel.setSelection(&entry, loaded, msg, !loaded);
      if (loaded && callbacks.onSoundLoaded)
        callbacks.onSoundLoaded();
    }
    soundGrid.repaint();
  }

  void dismiss() {
    auto cb = callbacks.onClose;
    juce::MessageManager::callAsync([cb = std::move(cb)] {
      if (cb)
        cb();
    });
  }

  RackSlot &slot;
  int chainIndex = 0;
  juce::File libraryRoot;
  Callbacks callbacks;

  CategoryModel categoryModel;
  GridModel gridModel;
  juce::TextEditor searchBox;
  juce::TextButton showAllBtn;
  juce::TextButton closeBtn;
  juce::ListBox categoryList{"soundCategories"};
  juce::ListBox soundGrid{"soundGrid"};
  SoundInfoPanel infoPanel;
  SoundCategoryArtworkCache artworkCache;

  std::vector<SoundEntry> allSounds;
  std::vector<CategoryRow> categoryRows;
  std::vector<int> filteredIndices;
  int selectedCategoryId = -1;
  int activeAllIndex = -1;
  int gridColumns = 2;
  bool showAllArchive = false;
  bool slotBlocked = false;

  juce::Rectangle<int> titleRect, gridBounds;
  Fanfare::OverlayDragger overlayDragger;

  JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SoundsBrowser)
};

} // namespace Fanfare::Sounds::Ui
