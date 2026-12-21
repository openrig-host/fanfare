#pragma once

#include <JuceHeader.h>
#include "../../I18n.h"
#include <functional>
#include "../../BoutiqueLookAndFeel.h"
#include "../../ButtonRoles.h"
#include "../../ThemeManager.h"
#include "../SoundEntry.h"

namespace Fanfare::Sounds::Ui {

class SoundInfoPanel : public juce::Component {
public:
  SoundInfoPanel() {
    editBtn.setButtonText(TR_ID("button:4a5d75c1", "EDIT SOUND"));
    setButtonRole(editBtn, ButtonRole::Primary);
    editBtn.setEnabled(false);
    editBtn.onClick = [this] {
      if (onEditClicked)
        onEditClicked();
    };
    addAndMakeVisible(editBtn);

    downloadBtn.setButtonText(TR_ID("button:6d7f64ce", "Open Sound Library..."));
    setButtonRole(downloadBtn, ButtonRole::Foh);
    downloadBtn.setVisible(false);
    downloadBtn.onClick = [this] {
      if (onDownloadClicked)
        onDownloadClicked();
    };
    addChildComponent(downloadBtn);
  }

  std::function<void()> onEditClicked;
  std::function<void()> onDownloadClicked;

  void setHeroArtwork(const juce::Image &img) {
    heroImage = img;
    repaint();
  }

  void setSelection(const SoundEntry *entry, bool loadedInSlot,
                    const juce::String &statusMsg, bool isError) {
    hasEntry = (entry != nullptr);
    if (entry != nullptr) {
      selectedEntry = *entry;
      editBtn.setButtonText(TR_ID("button:6a910614", "EDIT IN ") + juce::String(engineShortBadge(entry->engine)));
      downloadBtn.setVisible(entry->needsDownload);
    } else {
      editBtn.setButtonText("EDIT SOUND");
      downloadBtn.setVisible(false);
    }
    canEdit = loadedInSlot && hasEntry && !selectedEntry.needsDownload;
    editBtn.setEnabled(canEdit);
    statusText = statusMsg;
    statusIsError = isError;
    resized();
    repaint();
  }

  void resized() override {
    auto area = getLocalBounds().reduced(12, 12);
    auto bottom = area.removeFromBottom(downloadBtn.isVisible() ? 76 : 40);
    editBtn.setBounds(bottom.removeFromBottom(34));
    if (downloadBtn.isVisible()) {
      bottom.removeFromBottom(8);
      downloadBtn.setBounds(bottom.removeFromBottom(32));
    }
  }

  void paint(juce::Graphics &g) override {
    const auto &t = ThemeManager::getInstance().active();
    const auto b = getLocalBounds().toFloat();
    g.setColour(t.panel);
    g.fillRoundedRectangle(b, 4.0f);
    g.setColour(t.border);
    g.drawRoundedRectangle(b.reduced(0.5f), 4.0f, 1.0f);

    auto area = getLocalBounds().reduced(12, 12);

    // Widescreen Category / Sound Hero Banner
    auto heroBox = area.removeFromTop(126).toFloat();
    {
      juce::Graphics::ScopedSaveState ss(g);
      juce::Path clip;
      clip.addRoundedRectangle(heroBox, 4.0f);
      g.reduceClipRegion(clip);
      if (heroImage.isValid()) {
        g.drawImage(heroImage, heroBox, juce::RectanglePlacement::fillDestination);
        juce::ColourGradient scrim(juce::Colours::transparentBlack, heroBox.getX(),
                                   heroBox.getY() + heroBox.getHeight() * 0.35f,
                                   t.panel.withAlpha(0.92f), heroBox.getX(),
                                   heroBox.getBottom(), false);
        g.setGradientFill(scrim);
        g.fillRect(heroBox);
      } else {
        g.setColour(t.sunken);
        g.fillRect(heroBox);
      }
    }
    g.setColour(t.borderStrong);
    g.drawRoundedRectangle(heroBox.reduced(0.5f), 4.0f, 1.0f);

    g.setColour(t.accent);
    g.setFont(BoutiqueLookAndFeel::condensedFont(10.5f, 0.08f));
    g.drawText(hasEntry ? juce::String(categoryLabel(selectedEntry.category)).toUpperCase()
                        : juce::String("FANFARE SOUNDS"),
               heroBox.toNearestInt().reduced(10, 8),
               juce::Justification::bottomLeft, true);

    area.removeFromTop(10);

    if (!hasEntry) {
      g.setColour(t.textDim);
      g.setFont(BoutiqueLookAndFeel::uiFont(12.5f, false));
      g.drawFittedText(TR_ID("snd:pick_hint", "Pick any sound on the left to load and audition it immediately."),
                       area.removeFromTop(64), juce::Justification::topLeft, 3);
    } else {
      g.setColour(t.text);
      g.setFont(BoutiqueLookAndFeel::uiFont(16.0f, true));
      g.drawFittedText(selectedEntry.displayName, area.removeFromTop(42),
                       juce::Justification::topLeft, 2);
      area.removeFromTop(6);

      auto badgeRow = area.removeFromTop(20);
      auto engPill = badgeRow.removeFromLeft(94).toFloat();
      g.setColour(t.accent.withAlpha(0.18f));
      g.fillRoundedRectangle(engPill, 3.0f);
      g.setColour(t.accent.withAlpha(0.75f));
      g.drawRoundedRectangle(engPill, 3.0f, 1.0f);
      g.setColour(t.accent);
      g.setFont(BoutiqueLookAndFeel::condensedFont(10.0f, 0.05f));
      g.drawText(engineShortBadge(selectedEntry.engine), engPill.toNearestInt(),
                 juce::Justification::centred, false);

      badgeRow.removeFromLeft(6);
      g.setColour(t.textDim);
      g.setFont(BoutiqueLookAndFeel::uiFont(11.5f, false));
      g.drawText(categoryLabel(selectedEntry.category), badgeRow,
                 juce::Justification::centredLeft, true);

      area.removeFromTop(12);
      g.setColour(t.textDim);
      g.setFont(BoutiqueLookAndFeel::uiFont(12.5f, false));
      g.drawFittedText(selectedEntry.subtitle, area.removeFromTop(72),
                       juce::Justification::topLeft, 4);

      area.removeFromTop(8);
      g.setColour(t.textFaint);
      g.setFont(BoutiqueLookAndFeel::uiFont(11.0f, false));
      g.drawText(TR_ID("drawtext:c2820e6c", "Engine: ") + juce::String(engineLabel(selectedEntry.engine)),
                 area.removeFromTop(18), juce::Justification::centredLeft, true);
    }

    if (statusText.isNotEmpty()) {
      area.removeFromTop(10);
      auto box = area.removeFromTop(64).toFloat();
      const auto col = statusIsError ? t.danger : t.ok;
      g.setColour(col.withAlpha(0.12f));
      g.fillRoundedRectangle(box, 3.0f);
      g.setColour(col.withAlpha(0.65f));
      g.drawRoundedRectangle(box, 3.0f, 1.0f);
      g.setColour(t.text);
      g.setFont(BoutiqueLookAndFeel::uiFont(11.5f, false));
      g.drawFittedText(statusText, box.toNearestInt().reduced(8, 6),
                       juce::Justification::topLeft, 4);
    }
  }

private:
  bool hasEntry = false;
  bool canEdit = false;
  bool statusIsError = false;
  SoundEntry selectedEntry;
  juce::Image heroImage;
  juce::String statusText;

  juce::TextButton editBtn;
  juce::TextButton downloadBtn;
};

} // namespace Fanfare::Sounds::Ui
