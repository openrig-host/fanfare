#pragma once

#include <JuceHeader.h>
#include "../../../I18n.h"
#include <array>
#include <cmath>
#include <functional>
#include <memory>
#include <vector>
#include "../FmMacros.h"
#include "../FmSynthProcessor.h"
#include "FmAlgorithmView.h"
#include "FmControls.h"
#include "FmPresetCategories.h"
#include "FmUiMetrics.h"

namespace FanfareFm::Ui {

class FmPlayPage : public juce::Component {
public:
  FmPlayPage(FmSynthProcessor &processor, FmTelemetrySink &telemetry,
             std::function<void(int)> onLoadPreset,
             std::function<void()> onPatchEdited)
      : proc(processor), sink(telemetry), loadPreset(std::move(onLoadPreset)),
        patchEdited(std::move(onPatchEdited)), categoryModel(*this),
        patchGridModel(*this),
        sourceFilter(juce::StringArray{"ALL", "DX7", "DX100", "TX81Z", "USER", "SYX"},
                     "Filter patches by synth origin"),
        choModeSwitch(juce::StringArray{"OFF", "I", "II", "I+II"},
                      "Juno BBD Chorus Mode"),
        revTypeSwitch(juce::StringArray{"ROOM", "HALL", "PLATE"},
                      "Lush Reverb Algorithm"),
        trspKnob("TRSP", "Patch Transpose", 0.5f, true, 48),
        dlyMixKnob("DELAY", "Delay Wet Mix", 0.0f) {
    searchBox.setTextToShowWhenEmpty(TR_ID("fm:search", "Search patches..."),
                                     ThemeManager::get(Theme::Role::textDim));
    searchBox.setColour(juce::TextEditor::backgroundColourId,
                        ThemeManager::get(Theme::Role::sunken));
    searchBox.setColour(juce::TextEditor::textColourId,
                        ThemeManager::get(Theme::Role::text));
    searchBox.setColour(juce::TextEditor::outlineColourId,
                        ThemeManager::get(Theme::Role::border));
    searchBox.setColour(juce::TextEditor::focusedOutlineColourId,
                        ThemeManager::get(Theme::Role::accent));
    searchBox.onTextChange = [this] { rebuildPatchList(); };
    addAndMakeVisible(searchBox);

    addAndMakeVisible(sourceFilter);
    sourceFilter.onSelectionChanged = [this](int) { rebuildPatchList(); };

    for (auto *list : {&categoryList, &patchGrid}) {
      list->setColour(juce::ListBox::backgroundColourId,
                      ThemeManager::get(Theme::Role::sunken));
      list->setColour(juce::ListBox::outlineColourId,
                      ThemeManager::get(Theme::Role::border));
      list->setOutlineThickness(1);
      addAndMakeVisible(*list);
    }
    categoryList.setRowHeight(Metrics::kPlayRowHeight);
    categoryList.setModel(&categoryModel);

    patchGrid.setRowHeight(Metrics::kPlayTileHeight + 4);
    patchGrid.setModel(&patchGridModel);

    buildMacros();
    buildStageExtras();
    rebuildCategories();
  }

  void syncFromProcessor() {
    syncAbsoluteMacros();
    if (proc.getPresetCatalog().size() != lastCatalogSize)
      rebuildCategories();
    highlightCurrentPreset();
    patchGrid.repaint();
  }

  void resetRelativeMacros() {
    baselineValid = false;
    relative = {};
    for (const int id : {Bright, Attack, Release})
      macroKnobs[static_cast<size_t>(id)]->setNormSilent(Macros::kCentre);
  }

  void resized() override {
    using namespace Metrics;
    auto area = getLocalBounds();
    macroCard = area.removeFromRight(kPlayMacroWidth);
    area.removeFromRight(kSectionGap);
    categoryCard = area.removeFromLeft(kPlayCategoryWidth);
    area.removeFromLeft(kSectionGap);
    patchCard = area;

    categoryList.setBounds(
        categoryCard.withTrimmedTop(kSectionHeaderHeight).reduced(1));

    auto patchBody = patchCard.withTrimmedTop(kSectionHeaderHeight).reduced(5);
    auto topBar = patchBody.removeFromTop(kPlaySearchHeight);
    sourceFilter.setBounds(topBar.removeFromRight(248));
    topBar.removeFromRight(6);
    searchBox.setBounds(topBar);
    patchBody.removeFromTop(5);

    const int nextCols = patchBody.getWidth() >= 560 ? 3 : 2;
    if (nextCols != gridColumns) {
      gridColumns = nextCols;
      patchGrid.updateContent();
    }
    patchGrid.setBounds(patchBody);

    // Right column: top = PLAY MACROS (2x4 generous knobs), bottom = STAGE FX & ROUTING
    const int stageH = juce::jlimit(165, 220, static_cast<int>(macroCard.getHeight() * 0.36f));
    stageCard = macroCard.removeFromBottom(stageH);
    macroCard.removeFromBottom(kSectionGap);

    auto macroBody = macroCard.withTrimmedTop(kSectionHeaderHeight).reduced(8, 8);
    const int cellW = macroBody.getWidth() / kPlayMacroColumns;
    const int cellH = juce::jmax(78, macroBody.getHeight() / 2);
    for (int i = 0; i < kMacroCount; ++i) {
      const int col = i % kPlayMacroColumns;
      const int row = i / kPlayMacroColumns;
      macroKnobs[static_cast<size_t>(i)]->setBounds(
          macroBody.getX() + col * cellW, macroBody.getY() + row * cellH,
          cellW, cellH);
    }

    auto stageBody = stageCard.withTrimmedTop(kSectionHeaderHeight).reduced(8, 6);
    auto algCol = stageBody.removeFromLeft(juce::jlimit(112, 136, stageBody.getWidth() / 3));
    algView.setBounds(algCol);
    stageBody.removeFromLeft(8);

    auto switchCol = stageBody;
    auto choRow = switchCol.removeFromTop(20);
    choLabelRect = choRow.removeFromLeft(38);
    choModeSwitch.setBounds(choRow);
    switchCol.removeFromTop(5);

    auto revRow = switchCol.removeFromTop(20);
    revLabelRect = revRow.removeFromLeft(38);
    revTypeSwitch.setBounds(revRow);
    switchCol.removeFromTop(6);

    const int knobW = (switchCol.getWidth() - 6) / 2;
    trspKnob.setBounds(switchCol.removeFromLeft(knobW));
    switchCol.removeFromLeft(6);
    dlyMixKnob.setBounds(switchCol);
  }

  void paint(juce::Graphics &g) override {
    paintHardwareCardFrame(g, categoryCard, TR("CATEGORIES"));
    paintHardwareCardFrame(g, patchCard, TR("PATCHES"),
                           juce::String(visibleIndices.size()) + " " + TR("shown"));
    paintHardwareCardFrame(g, macroCard, TR("PLAY MACROS"), TR("STAGE TWEAKS"));
    paintHardwareCardFrame(g, stageCard, TR("STAGE FX & ROUTING"),
                           "ALG " + juce::String(proc.uiEffectiveAlg() + 1).paddedLeft('0', 2));

    g.setColour(ThemeManager::get(Theme::Role::engrave));
    g.setFont(BoutiqueLookAndFeel::condensedFont(10.0f, 0.05f));
    if (!choLabelRect.isEmpty())
      g.drawText(TR_ID("drawtext:15bb557e", "CHO"), choLabelRect, juce::Justification::centredLeft, false);
    if (!revLabelRect.isEmpty())
      g.drawText(TR_ID("drawtext:02356f5a", "REV"), revLabelRect, juce::Justification::centredLeft, false);
  }

private:
  enum Macro : int {
    Bright = 0,
    Attack,
    Release,
    Feedback,
    Vibrato,
    Chorus,
    Reverb,
    Volume,
    kMacroCount
  };

  struct MacroSpec {
    const char *label;
    const char *title;
    float defaultNorm;
    bool bipolar;
    int steps;
  };

  static constexpr std::array<MacroSpec, kMacroCount> kMacroSpecs = {{
      {"BRIGHT", "Brightness: opens or closes every modulator", 0.5f, true, 0},
      {"ATTACK", "Attack speed on every operator", 0.5f, true, 0},
      {"RELEASE", "Release speed on every operator", 0.5f, true, 0},
      {"FEEDBACK", "Operator feedback: adds edge and grit", 0.0f, false, 7},
      {"VIBRATO", "LFO pitch modulation depth", 0.0f, false, 0},
      {"CHORUS", "Chorus mix", 0.0f, false, 0},
      {"REVERB", "Reverb mix", 0.0f, false, 0},
      {"VOLUME", "Synth output volume", 0.8f, false, 0},
  }};

  static constexpr int kMaxVibratoDepth = 99;
  static constexpr int kDefaultPitchSensitivity = 3;
  static constexpr float kMixAudibleThreshold = 0.02f;
  static constexpr int kFeedbackByte = 135;
  static constexpr int kLfoPitchDepthByte = 139;
  static constexpr int kPitchSensitivityByte = 143;
  static constexpr int kTransposeByte = 144;
  static constexpr int kMaxFeedback = 7;

  class CategoryModel : public juce::ListBoxModel {
  public:
    explicit CategoryModel(FmPlayPage &p) : page(p) {}
    int getNumRows() override { return static_cast<int>(page.categories.size()); }
    void paintListBoxItem(int row, juce::Graphics &g, int w, int h, bool selected) override {
      if (!juce::isPositiveAndBelow(row, getNumRows()))
        return;
      const auto &entry = page.categories[static_cast<size_t>(row)];
      if (selected) {
        g.setColour(ThemeManager::get(Theme::Role::raised));
        g.fillRect(0, 0, w, h);
        g.setColour(ThemeManager::get(Theme::Role::accent));
        g.fillRect(0, 0, 3, h);
      }
      g.setColour(ThemeManager::get(selected ? Theme::Role::text : Theme::Role::textDim));
      g.setFont(BoutiqueLookAndFeel::uiFont(12.5f, selected));
      g.drawText(TR(entry.name), 10, 0, w - 50, h, juce::Justification::centredLeft, true);
      g.setColour(ThemeManager::get(Theme::Role::textFaint));
      g.setFont(BoutiqueLookAndFeel::monoFont(10.0f, false));
      g.drawText(juce::String(entry.count), w - 42, 0, 34, h,
                 juce::Justification::centredRight, false);
    }
    void listBoxItemClicked(int row, const juce::MouseEvent &) override {
      page.selectCategory(row);
    }

  private:
    FmPlayPage &page;
  };

  class PatchGridModel : public juce::ListBoxModel {
  public:
    explicit PatchGridModel(FmPlayPage &p) : page(p) {}

    int getNumRows() override {
      const int cols = juce::jmax(1, page.gridColumns);
      return (static_cast<int>(page.visibleIndices.size()) + cols - 1) / cols;
    }

    void paintListBoxItem(int row, juce::Graphics &g, int w, int h, bool) override {
      const int cols = juce::jmax(1, page.gridColumns);
      const int gap = 5;
      const int cellW = juce::jmax(40, (w - (cols - 1) * gap - 4) / cols);
      const auto &catalog = page.proc.getPresetCatalog();
      const int activeIdx = page.proc.getCurrentPresetIndex();

      for (int c = 0; c < cols; ++c) {
        const size_t listIdx = static_cast<size_t>(row * cols + c);
        if (listIdx >= page.visibleIndices.size())
          break;
        const int catalogIndex = page.visibleIndices[listIdx];
        if (catalogIndex < 0 || catalogIndex >= static_cast<int>(catalog.size()))
          continue;

        const auto &entry = catalog[static_cast<size_t>(catalogIndex)];
        const bool current = (catalogIndex == activeIdx);
        const auto tile = juce::Rectangle<int>(2 + c * (cellW + gap), 2, cellW, h - 4);
        const auto tf = tile.toFloat();

        g.setColour(ThemeManager::get(current ? Theme::Role::raised : Theme::Role::panel));
        g.fillRoundedRectangle(tf, 3.0f);
        g.setColour(current ? ThemeManager::get(Theme::Role::accent)
                            : ThemeManager::get(Theme::Role::border));
        g.drawRoundedRectangle(tf.reduced(0.5f), 3.0f, current ? 1.4f : 0.8f);

        if (current) {
          g.setColour(ThemeManager::get(Theme::Role::accent));
          g.fillRoundedRectangle(tf.getX() + 1.0f, tf.getY() + 4.0f, 3.0f,
                                 tf.getHeight() - 8.0f, 1.5f);
        }

        auto inner = tile.reduced(8, 2);
        if (entry.provenance.isNotEmpty()) {
          auto badge = inner.removeFromRight(42).reduced(0, 4);
          g.setColour(ThemeManager::get(Theme::Role::panelAlt));
          g.fillRoundedRectangle(badge.toFloat(), 2.0f);
          g.setColour(ThemeManager::get(current ? Theme::Role::accent : Theme::Role::textFaint));
          g.setFont(BoutiqueLookAndFeel::condensedFont(9.5f, 0.04f));
          g.drawText(entry.provenance, badge, juce::Justification::centred, false);
          inner.removeFromRight(4);
        }

        g.setColour(ThemeManager::get(current ? Theme::Role::text : Theme::Role::textDim));
        g.setFont(BoutiqueLookAndFeel::uiFont(12.5f, current));
        g.drawText(entry.name, inner, juce::Justification::centredLeft, true);
      }
    }

    void listBoxItemClicked(int row, const juce::MouseEvent &e) override {
      const int cols = juce::jmax(1, page.gridColumns);
      const int w = page.patchGrid.getVisibleContentWidth();
      const int gap = 5;
      const int cellW = juce::jmax(40, (w - (cols - 1) * gap - 4) / cols);
      const int col = juce::jlimit(0, cols - 1, (e.x - 2) / (cellW + gap));
      const size_t listIdx = static_cast<size_t>(row * cols + col);
      if (listIdx < page.visibleIndices.size() && page.loadPreset)
        page.loadPreset(page.visibleIndices[listIdx]);
    }

  private:
    FmPlayPage &page;
  };

  struct CategoryEntry {
    juce::String name;
    juce::String filter;
    int count = 0;
  };

  void buildMacros() {
    for (int i = 0; i < kMacroCount; ++i) {
      const auto &spec = kMacroSpecs[static_cast<size_t>(i)];
      auto knob = std::make_unique<FmKnob>(spec.label, spec.title, spec.defaultNorm,
                                           spec.bipolar, spec.steps);
      knob->setTelemetrySink(&sink);
      knob->onNormChanged = [this, i](float n) { handleMacro(i, n); };
      if (spec.bipolar)
        knob->formatReadout = [](float n) {
          const int pct = static_cast<int>(std::lround((n - Macros::kCentre) * 200.0f));
          return (pct > 0 ? "+" : "") + juce::String(pct) + "%";
        };
      if (i == Vibrato)
        knob->formatReadout = [](float n) {
          return juce::String(static_cast<int>(std::lround(n * kMaxVibratoDepth)));
        };
      addAndMakeVisible(*knob);
      macroKnobs[static_cast<size_t>(i)] = std::move(knob);
    }
  }

  void buildStageExtras() {
    addAndMakeVisible(algView);
    algView.onAlgorithmSelected = [this](int alg) {
      proc.uiPatch().d[134] = static_cast<uint8_t>(alg);
      if (patchEdited)
        patchEdited();
    };
    algView.onStepAlgorithm = [this](int delta) {
      const int mx = fmModeMaxAlg(proc.uiMode());
      int a = (proc.uiEffectiveAlg() + delta + mx) % mx;
      proc.uiPatch().d[134] = static_cast<uint8_t>(a);
      if (patchEdited)
        patchEdited();
    };

    addAndMakeVisible(choModeSwitch);
    choModeSwitch.onSelectionChanged = [this](int m) {
      proc.setFx(FmSynthProcessor::fxChoMode, static_cast<float>(m));
      if (m > 0 && proc.getFx(FmSynthProcessor::fxChoMix) < kMixAudibleThreshold)
        proc.setFx(FmSynthProcessor::fxChoMix, 0.45f);
      proc.markDirty();
      if (patchEdited)
        patchEdited();
    };

    addAndMakeVisible(revTypeSwitch);
    revTypeSwitch.onSelectionChanged = [this](int rt) {
      proc.setFx(FmSynthProcessor::fxRevType, static_cast<float>(rt));
      proc.markDirty();
      if (patchEdited)
        patchEdited();
    };

    trspKnob.setTelemetrySink(&sink);
    trspKnob.formatReadout = [](float n) {
      const int st = static_cast<int>(std::lround(n * 48.0f)) - 24;
      return (st > 0 ? "+" : "") + juce::String(st) + " st";
    };
    trspKnob.onNormChanged = [this](float n) {
      proc.uiPatch().d[kTransposeByte] = static_cast<uint8_t>(
          juce::jlimit(0, 48, static_cast<int>(std::lround(n * 48.0f))));
      if (patchEdited)
        patchEdited();
    };
    addAndMakeVisible(trspKnob);

    dlyMixKnob.setTelemetrySink(&sink);
    dlyMixKnob.onNormChanged = [this](float n) {
      proc.setFx(FmSynthProcessor::fxDlyMix, n);
      proc.markDirty();
      if (patchEdited)
        patchEdited();
    };
    addAndMakeVisible(dlyMixKnob);
  }

  void handleMacro(int id, float n) {
    switch (id) {
    case Bright:
    case Attack:
    case Release:
      applyRelativeMacros();
      break;
    case Feedback:
      proc.uiPatch().d[kFeedbackByte] = static_cast<uint8_t>(
          juce::jlimit(0, kMaxFeedback, static_cast<int>(std::lround(n * kMaxFeedback))));
      break;
    case Vibrato: {
      auto &p = proc.uiPatch();
      p.d[kLfoPitchDepthByte] = static_cast<uint8_t>(std::lround(n * kMaxVibratoDepth));
      if (p.d[kLfoPitchDepthByte] > 0 && p.d[kPitchSensitivityByte] == 0)
        p.d[kPitchSensitivityByte] = kDefaultPitchSensitivity;
      break;
    }
    case Chorus:
      proc.setFx(FmSynthProcessor::fxChoMix, n);
      if (n > kMixAudibleThreshold &&
          proc.getFx(FmSynthProcessor::fxChoMode) < 1.0f)
        proc.setFx(FmSynthProcessor::fxChoMode, 1.0f);
      proc.markDirty();
      break;
    case Reverb:
      proc.setFx(FmSynthProcessor::fxRevMix, n);
      proc.markDirty();
      break;
    case Volume:
      proc.setVolume(n);
      proc.markDirty();
      break;
    default:
      return;
    }
    if (patchEdited)
      patchEdited();
  }

  void applyRelativeMacros() {
    if (!baselineValid) {
      macroBase = proc.uiPatch();
      baselineValid = true;
    }
    relative.brightness = macroKnobs[Bright]->getNorm();
    relative.attack = macroKnobs[Attack]->getNorm();
    relative.release = macroKnobs[Release]->getNorm();
    Macros::applyRelative(macroBase, proc.uiPatch(), proc.uiNumOps(),
                          proc.uiEffectiveAlg(), relative);
  }

  void syncAbsoluteMacros() {
    const auto &p = proc.uiPatch();
    macroKnobs[Feedback]->setNormSilent(static_cast<float>(p.d[kFeedbackByte]) / kMaxFeedback);
    macroKnobs[Vibrato]->setNormSilent(static_cast<float>(p.d[kLfoPitchDepthByte]) / kMaxVibratoDepth);
    macroKnobs[Chorus]->setNormSilent(proc.getFx(FmSynthProcessor::fxChoMix));
    macroKnobs[Reverb]->setNormSilent(proc.getFx(FmSynthProcessor::fxRevMix));
    macroKnobs[Volume]->setNormSilent(proc.getVolume());

    algView.setState(proc.uiEffectiveAlg(), fmModeMaxAlg(proc.uiMode()),
                     proc.uiNumOps(), p.d[155]);
    choModeSwitch.setSelectedIndexSilent(
        juce::jlimit(0, 3, static_cast<int>(std::lround(proc.getFx(FmSynthProcessor::fxChoMode)))));
    revTypeSwitch.setSelectedIndexSilent(
        juce::jlimit(0, 2, static_cast<int>(std::lround(proc.getFx(FmSynthProcessor::fxRevType)))));
    trspKnob.setNormSilent(static_cast<float>(p.d[kTransposeByte]) / 48.0f);
    dlyMixKnob.setNormSilent(proc.getFx(FmSynthProcessor::fxDlyMix));
  }

  void rebuildCategories() {
    const auto &catalog = proc.getPresetCatalog();
    lastCatalogSize = catalog.size();

    const juce::String previous =
        juce::isPositiveAndBelow(selectedCategory, static_cast<int>(categories.size()))
            ? categories[static_cast<size_t>(selectedCategory)].filter
            : juce::String();

    categories.clear();
    categories.push_back({"All patches", {}, static_cast<int>(catalog.size())});
    for (const auto &name : orderedPresetCategories(catalog)) {
      int count = 0;
      for (const auto &e : catalog)
        if (e.category == name)
          ++count;
      if (count > 0)
        categories.push_back({name, name, count});
    }

    selectedCategory = 0;
    for (size_t i = 0; i < categories.size(); ++i)
      if (categories[i].filter == previous)
        selectedCategory = static_cast<int>(i);

    categoryList.updateContent();
    categoryList.selectRow(selectedCategory, false, true);
    rebuildPatchList();
  }

  void selectCategory(int row) {
    if (!juce::isPositiveAndBelow(row, static_cast<int>(categories.size())))
      return;
    selectedCategory = row;
    rebuildPatchList();
  }

  void rebuildPatchList() {
    const auto &catalog = proc.getPresetCatalog();
    const juce::String filter =
        juce::isPositiveAndBelow(selectedCategory, static_cast<int>(categories.size()))
            ? categories[static_cast<size_t>(selectedCategory)].filter
            : juce::String();
    const juce::String query = searchBox.getText().trim();
    static constexpr const char *kOriginTags[6] = {"", "DX7", "DX100", "TX81Z", "USER", "SYX"};
    const juce::String originFilter = kOriginTags[juce::jlimit(0, 5, sourceFilter.getSelectedIndex())];

    visibleIndices.clear();
    for (size_t i = 0; i < catalog.size(); ++i) {
      const auto &e = catalog[i];
      if (filter.isNotEmpty() && e.category != filter)
        continue;
      if (originFilter.isNotEmpty() && !e.provenance.equalsIgnoreCase(originFilter))
        continue;
      if (query.isNotEmpty() && !e.name.containsIgnoreCase(query) &&
          !e.category.containsIgnoreCase(query))
        continue;
      visibleIndices.push_back(static_cast<int>(i));
    }
    patchGrid.updateContent();
    highlightCurrentPreset();
    repaint();
  }

  void highlightCurrentPreset() {
    const int current = proc.getCurrentPresetIndex();
    const int cols = juce::jmax(1, gridColumns);
    for (size_t idx = 0; idx < visibleIndices.size(); ++idx) {
      if (visibleIndices[idx] == current) {
        patchGrid.selectRow(static_cast<int>(idx) / cols, true, true);
        return;
      }
    }
    patchGrid.deselectAllRows();
  }

  FmSynthProcessor &proc;
  FmTelemetrySink &sink;
  std::function<void(int)> loadPreset;
  std::function<void()> patchEdited;

  CategoryModel categoryModel;
  PatchGridModel patchGridModel;
  juce::ListBox categoryList{"categories"};
  juce::ListBox patchGrid{"patches"};
  juce::TextEditor searchBox;
  FmSegmentedSwitch sourceFilter;
  std::array<std::unique_ptr<FmKnob>, kMacroCount> macroKnobs;

  FmAlgorithmView algView;
  FmSegmentedSwitch choModeSwitch, revTypeSwitch;
  FmKnob trspKnob, dlyMixKnob;

  std::vector<CategoryEntry> categories;
  std::vector<int> visibleIndices;
  size_t lastCatalogSize = 0;
  int selectedCategory = 0;
  int gridColumns = 3;

  FmPatch macroBase{};
  Macros::RelativeMacros relative;
  bool baselineValid = false;

  juce::Rectangle<int> categoryCard, patchCard, macroCard, stageCard;
  juce::Rectangle<int> choLabelRect, revLabelRect;
};

} // namespace FanfareFm::Ui
