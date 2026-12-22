#pragma once

#include <JuceHeader.h>
#include <functional>
#include <vector>
#include "../../BoutiqueLookAndFeel.h"
#include "../../I18n.h"
#include "HairsprayUiPrimitives.h"

namespace FanfareSynth::Ui {

struct HairsprayPresetRowItem {
  int catalogIndex = -1;
  bool isUser = false;
  juce::String category;
  juce::String name;
};

// Collapsible left preset browser sidebar (auto-opens in Perform Mode, toggleable in Edit Mode)
class HairsprayPresetSidebar : public juce::Component,
                               private juce::ListBoxModel {
public:
  std::function<void(int catalogIndex)> onLoadPreset;
  std::function<void(int catalogIndex)> onDeleteUserPreset;

  HairsprayPresetSidebar() {
    sourceSeg.setOptions(
        {{0, TR("All")}, {1, "FACTORY"}, {2, TR_ID("drawtext:a006ef6f", "USER")}});
    sourceSeg.onChange = [this](int v) {
      sourceFilter = v;
      rebuildFiltered();
    };
    addAndMakeVisible(sourceSeg);

    searchBox.setTextToShowWhenEmpty(TR("Search") + "...",
                                     juce::Colour(0xFF686660));
    searchBox.setColour(juce::TextEditor::backgroundColourId,
                        HairsprayStyle::kInsetBg);
    searchBox.setColour(juce::TextEditor::outlineColourId,
                        juce::Colour(0xFF2C2C34));
    searchBox.setColour(juce::TextEditor::focusedOutlineColourId,
                        HairsprayStyle::kAmber);
    searchBox.setColour(juce::TextEditor::textColourId,
                        HairsprayStyle::kTextBright);
    searchBox.setFont(BoutiqueLookAndFeel::uiFont(11.5f, false));
    searchBox.onTextChange = [this] { rebuildFiltered(); };
    addAndMakeVisible(searchBox);

    listBox.setModel(this);
    listBox.setRowHeight(24);
    listBox.setColour(juce::ListBox::backgroundColourId,
                      juce::Colours::transparentBlack);
    addAndMakeVisible(listBox);
  }

  void setCatalog(const std::vector<HairsprayPresetRowItem> &items,
                  const juce::String &activePresetName) {
    allItems = items;
    activeName = activePresetName;
    rebuildFiltered();
  }

  void setActivePresetName(const juce::String &name) {
    activeName = name;
    listBox.repaint();
  }

  void paint(juce::Graphics &g) override {
    const auto b = getLocalBounds().toFloat();
    g.setColour(juce::Colour(0xF0111115));
    g.fillRect(b);
    g.setColour(HairsprayStyle::kZoneBorder);
    g.drawVerticalLine(getWidth() - 1, 0.0f, (float)getHeight());

    auto foot = getLocalBounds().removeFromBottom(20).reduced(8, 0);
    g.setColour(HairsprayStyle::kDivider);
    g.drawHorizontalLine(foot.getY(), 0.0f, (float)getWidth());
    g.setColour(HairsprayStyle::kTextMuted);
    g.setFont(BoutiqueLookAndFeel::monoFont(9.5f, false));
    g.drawText(juce::String((int)filtered.size()) + " / " +
                   juce::String((int)allItems.size()),
               foot, juce::Justification::centredLeft, false);
    g.drawText(TR("PRESETS"), foot, juce::Justification::centredRight, false);
  }

  void resized() override {
    auto area = getLocalBounds().reduced(7, 7);
    area.removeFromBottom(18);
    sourceSeg.setBounds(area.removeFromTop(22));
    area.removeFromTop(6);
    searchBox.setBounds(area.removeFromTop(24));
    area.removeFromTop(6);
    listBox.setBounds(area);
  }

private:
  void rebuildFiltered() {
    filtered.clear();
    const juce::String q = searchBox.getText().trim().toLowerCase();
    for (const auto &it : allItems) {
      if (sourceFilter == 1 && it.isUser)
        continue;
      if (sourceFilter == 2 && !it.isUser)
        continue;
      if (q.isNotEmpty() &&
          !it.name.toLowerCase().contains(q) &&
          !it.category.toLowerCase().contains(q))
        continue;
      filtered.push_back(it);
    }
    listBox.updateContent();
    repaint();
  }

  int getNumRows() override { return (int)filtered.size(); }

  void paintListBoxItem(int row, juce::Graphics &g, int w, int h,
                        bool rowIsSelected) override {
    if (row < 0 || row >= (int)filtered.size())
      return;
    const auto &it = filtered[(size_t)row];
    const bool isCurrent = it.name.equalsIgnoreCase(activeName);
    auto r = juce::Rectangle<float>(1.0f, 1.0f, (float)w - 2.0f, (float)h - 2.0f);

    if (isCurrent) {
      g.setColour(HairsprayStyle::kAmber.withAlpha(0.16f));
      g.fillRoundedRectangle(r, 4.0f);
      g.setColour(HairsprayStyle::kAmber.withAlpha(0.55f));
      g.drawRoundedRectangle(r, 4.0f, 0.9f);
    } else if (rowIsSelected) {
      g.setColour(juce::Colours::white.withAlpha(0.06f));
      g.fillRoundedRectangle(r, 4.0f);
    }

    auto inner = r.toNearestInt().reduced(6, 0);
    auto numR = inner.removeFromLeft(28);
    g.setColour(HairsprayStyle::kAmber);
    g.setFont(BoutiqueLookAndFeel::monoFont(10.0f, false));
    g.drawText(juce::String(it.catalogIndex + 1).paddedLeft('0', 3), numR,
               juce::Justification::centredLeft, false);

    if (it.isUser) {
      auto delR = inner.removeFromRight(28).reduced(1, 3);
      g.setColour(juce::Colour(0xFF28181B));
      g.fillRoundedRectangle(delR.toFloat(), 3.0f);
      g.setColour(juce::Colour(0xFFE06068));
      g.setFont(BoutiqueLookAndFeel::condensedFont(8.5f, 0.04f));
      g.drawText(TR_ID("button:b58f347a", "DEL"), delR, juce::Justification::centred, false);
    } else {
      auto catR = inner.removeFromRight(50);
      g.setColour(HairsprayStyle::kTextMuted);
      g.setFont(BoutiqueLookAndFeel::condensedFont(9.0f, 0.04f));
      g.drawText(it.category, catR, juce::Justification::centredRight, true);
    }

    g.setColour(isCurrent ? HairsprayStyle::kAmberSoft : HairsprayStyle::kTextBright);
    g.setFont(BoutiqueLookAndFeel::uiFont(11.0f, isCurrent));
    g.drawText(it.name, inner, juce::Justification::centredLeft, true);
  }

  void listBoxItemClicked(int row, const juce::MouseEvent &e) override {
    if (row < 0 || row >= (int)filtered.size())
      return;
    const auto &it = filtered[(size_t)row];
    if (it.isUser && e.x > listBox.getWidth() - 36) {
      if (onDeleteUserPreset)
        onDeleteUserPreset(it.catalogIndex);
      return;
    }
    if (onLoadPreset)
      onLoadPreset(it.catalogIndex);
  }

  HairspraySegmentedControl sourceSeg;
  juce::TextEditor searchBox;
  juce::ListBox listBox;
  std::vector<HairsprayPresetRowItem> allItems;
  std::vector<HairsprayPresetRowItem> filtered;
  juce::String activeName;
  int sourceFilter = 0;
};

} // namespace FanfareSynth::Ui
