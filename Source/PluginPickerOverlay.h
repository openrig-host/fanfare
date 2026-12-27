#pragma once

#include <JuceHeader.h>
#include "I18n.h"
#include "BoutiqueLookAndFeel.h"
#include "ButtonRoles.h"
#include "FanfareConstants.h"
#include "FanfareEngine.h"
#include "PluginPickerModel.h"
#include "ThemeManager.h"
#include <algorithm>
#include <set>
#include <vector>

namespace Fanfare {

//==============================================================================
// Smart Plugin Picker Overlay for a Channel Strip Layer Slot:
// - Pinned Fanfare Built-ins quick-bar (always 1 click away when allowed)
// - Recently used quick-chips strip (up to 6 most recently loaded items)
// - Collapses VST3/VST2/CLAP/AU/LV2 duplicates into 1 row with clickable format pills
// - Filter tabs: All / Instruments / Effects / Favorites + real Manufacturer & Format filters
// - Layer-aware smart default (defaults to Effects on Layers 2-4 when Layer 1 has an instrument)
// - Vector star favorites persisted across sessions
// - Fuzzy & initials search ("k8" -> Kontakt 8, "p5" -> Prophet-5 V, "g73" -> Grand 73)
// - Full keyboard driving (Up/Down/Left/Right while searching, Enter loads, Esc closes)
//==============================================================================
class PluginPickerOverlay : public juce::Component, private juce::ListBoxModel {
public:
    struct Callbacks {
        std::function<void(int)> onSelectBuiltin;     // -4 Hairspray, -5 Poloshirt FM, -6 Doo-B, -7 HotelBar, -8 Pedalboard, -9 Quadra, -10 Sounds, -11 Grand 73
        std::function<void(int)> onSelectPluginIndex; // index into engine.availablePlugins
        std::function<void()> onClearSlot;
        std::function<void()> onMidiOut;
        std::function<void()> onOpenManager;
        std::function<void()> onClose;
    };

    PluginPickerOverlay(FanfareEngine& eng,
                        int chainIdx,
                        bool allowBuiltins,
                        bool slotHasContent,
                        const juce::String& currentName,
                        Callbacks cbs,
                        bool stripHasInstrument = false)
        : engine(eng),
          chainIndex(chainIdx),
          showBuiltins(allowBuiltins),
          hasExisting(slotHasContent),
          stripAlreadyHasInstrument(stripHasInstrument),
          currentLabel(currentName),
          callbacks(std::move(cbs)) {
        setWantsKeyboardFocus(true);

        closeBtn.setButtonText(TR_ID("chrome:close", "Close"));
        setButtonRole(closeBtn, ButtonRole::Subtle);
        closeBtn.onClick = [this] { dismiss(); };
        addAndMakeVisible(closeBtn);

        clearSlotBtn.setButtonText(TR_ID("button:691a5c3f", "Remove / Clear Slot"));
        setButtonRole(clearSlotBtn, ButtonRole::Danger);
        clearSlotBtn.setVisible(hasExisting);
        clearSlotBtn.onClick = [this] { dismiss(callbacks.onClearSlot); };
        addChildComponent(clearSlotBtn);

        searchBox.setTextToShowWhenEmpty(
            TR_ID("picker:search_placeholder",
                  "Search plugins, initials (k8, p5, g73), or manufacturer..."),
            ThemeManager::getInstance().active().textFaint);
        searchBox.onTextChange = [this] {
            rebuildRows();
            resized();
        };
        searchBox.onReturnKey = [this] { activateRow(selectedItemIndex); };
        searchBox.onEscapeKey = [this] { dismiss(); };
        searchBox.onNavigateVertical = [this](int rowDelta) { moveSelection(rowDelta * getColumnCount()); };
        searchBox.onNavigateHorizontal = [this](int colDelta) { moveSelection(colDelta); };
        searchBox.onToggleFavorite = [this] { toggleFavoriteForRow(selectedItemIndex); };
        addAndMakeVisible(searchBox);

        tabAllBtn.setButtonText(TR_ID("picker:tab_all", "All"));
        tabInstBtn.setButtonText(TR_ID("picker:tab_instruments", "Instruments"));
        tabFxBtn.setButtonText(TR_ID("picker:tab_effects", "Effects"));
        tabFavBtn.setButtonText(TR_ID("picker:tab_favorites", "Favorites"));
        for (auto* b : {&tabAllBtn, &tabInstBtn, &tabFxBtn, &tabFavBtn}) {
            setButtonRole(*b, ButtonRole::Subtle);
            addAndMakeVisible(b);
        }
        tabAllBtn.onClick  = [this] { setTab(Tab::All); };
        tabInstBtn.onClick = [this] { setTab(Tab::Instruments); };
        tabFxBtn.onClick   = [this] { setTab(Tab::Effects); };
        tabFavBtn.onClick  = [this] { setTab(Tab::Favorites); };

        // Build deduplicated external groups & filter dropdowns
        refreshExternalGroups();
        populateManufacturers();
        populateFormats();

        mfgCombo.onChange = [this] { rebuildRows(); };
        addAndMakeVisible(mfgCombo);

        formatCombo.onChange = [this] { rebuildRows(); };
        addAndMakeVisible(formatCombo);

        // Pinned Fanfare Built-ins quick-bar
        if (showBuiltins) {
            for (const auto& b : PluginPickerModel::getBuiltinCatalog()) {
                auto chip = std::make_unique<BuiltinChipButton>(
                    b.id, b.shortName, juce::Colour(b.accentArgb),
                    engine.isBuiltinFavorite(b.id));
                chip->onActivate = [this](int bid) { selectBuiltin(bid); };
                chip->onToggleStar = [this](int bid) {
                    engine.toggleBuiltinFavorite(bid);
                    refreshBuiltinChips();
                    updateFavTabLabel();
                    rebuildRows();
                };
                addAndMakeVisible(chip.get());
                builtinChips.push_back(std::move(chip));
            }
        }

        rebuildRecentChips();

        listBox.setModel(this);
        listBox.setRowHeight(kRowHeight);
        listBox.setMouseCursor(juce::MouseCursor::PointingHandCursor);
        listBox.setColour(juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
        listBox.setColour(juce::ListBox::outlineColourId, juce::Colours::transparentBlack);
        addAndMakeVisible(listBox);

        browseBtn.setButtonText(TR_ID("button:367f8913", "Browse..."));
        midiOutBtn.setButtonText(TR_ID("button:557d21c3", "Send MIDI OUT..."));
        managerBtn.setButtonText(TR_ID("button:976b46fc", "Plugin Manager..."));
        setButtonRole(browseBtn, ButtonRole::Standard);
        setButtonRole(midiOutBtn, ButtonRole::Subtle);
        setButtonRole(managerBtn, ButtonRole::Subtle);
        browseBtn.onClick = [this] { browseDirectVst3(); };
        midiOutBtn.onClick = [this] { dismiss(callbacks.onMidiOut); };
        managerBtn.onClick = [this] { dismiss(callbacks.onOpenManager); };
        addAndMakeVisible(browseBtn);
        addAndMakeVisible(midiOutBtn);
        addAndMakeVisible(managerBtn);

        // Smart layer-aware default: on Layers 2-4 when Layer 1 already has an
        // instrument, open directly to Effects if we have known FX plugins.
        if (chainIndex > 0 && stripAlreadyHasInstrument && countKnownEffects() > 0)
            activeTab = Tab::Effects;

        updateFavTabLabel();
        updateTabStyles();
        rebuildRows();

        juce::Component::SafePointer<PluginPickerOverlay> safe(this);
        juce::MessageManager::callAsync([safe] {
            if (safe != nullptr)
                safe->searchBox.grabKeyboardFocus();
        });
    }

    void paint(juce::Graphics& g) override {
        const auto& t = ThemeManager::getInstance().active();
        g.fillAll(juce::Colours::black.withAlpha(0.56f));

        const auto card = cardBounds().toFloat();
        juce::DropShadow(juce::Colours::black.withAlpha(0.65f), 28, {0, 10})
            .drawForRectangle(g, card.toNearestInt());

        g.setColour(t.panel);
        g.fillRoundedRectangle(card, 7.0f);
        g.setColour(t.borderStrong);
        g.drawRoundedRectangle(card.reduced(0.5f), 7.0f, 1.0f);

        const int padX = (int)card.getX() + 18;
        const int topY = (int)card.getY() + 14;

        g.setColour(t.text);
        g.setFont(BoutiqueLookAndFeel::condensedFont(15.5f, 0.08f));
        g.drawText(TR_ID("drawtext:dc3d9bec", "SELECT INSTRUMENT / FX  -  LAYER ") + juce::String(chainIndex + 1),
                   padX, topY, 360, 22, juce::Justification::centredLeft, false);

        if (hasExisting && currentLabel.isNotEmpty()) {
            g.setColour(t.textDim);
            g.setFont(BoutiqueLookAndFeel::monoFont(10.5f, false));
            g.drawFittedText(TR_ID("picker:current_prefix", "Current: ") + currentLabel,
                             padX, topY + 20, 380, 15, juce::Justification::centredLeft, 1, 0.85f);
        }

        // Section labels for pinned Built-in bar & Recent bar
        if (showBuiltins && !builtinBarBounds.isEmpty()) {
            g.setColour(t.textFaint);
            g.setFont(BoutiqueLookAndFeel::monoFont(9.5f, true));
            g.drawText(TR_ID("picker:label_builtins", "BUILT-IN"),
                       builtinLabelBounds, juce::Justification::centredLeft, false);
        }

        if (!recentChips.empty() && !recentBarBounds.isEmpty() && searchBox.getText().trim().isEmpty()) {
            g.setColour(t.textFaint);
            g.setFont(BoutiqueLookAndFeel::monoFont(9.5f, true));
            g.drawText(TR_ID("picker:label_recent", "RECENT"),
                       recentLabelBounds, juce::Justification::centredLeft, false);
        }

        // Subtle result count + keyboard hint on the filter status line
        if (!statusLineBounds.isEmpty()) {
            g.setColour(t.textFaint);
            g.setFont(BoutiqueLookAndFeel::monoFont(9.5f, false));
            const juce::String countStr = juce::String((int)rows.size()) +
                                          (rows.size() == 1
                                               ? TR_ID("picker:count_one", " item")
                                               : TR_ID("picker:count_many", " items"));
            g.drawText(countStr, statusLineBounds, juce::Justification::centredLeft, false);
            g.drawText(TR_ID("picker:kbd_hint", "Arrows: move   Enter: load   Esc: close"),
                       statusLineBounds, juce::Justification::centredRight, false);
        }

        g.setColour(t.sunken);
        g.fillRoundedRectangle(listWellBounds.toFloat(), 5.0f);
        g.setColour(t.border);
        g.drawRoundedRectangle(listWellBounds.toFloat().reduced(0.5f), 5.0f, 1.0f);

        if (rows.empty()) {
            g.setColour(t.textFaint);
            g.setFont(BoutiqueLookAndFeel::uiFont(12.5f, false));
            juce::String emptyMsg;
            if (activeTab == Tab::Favorites && searchBox.getText().trim().isEmpty()) {
                emptyMsg = TR_ID("picker:empty_favorites",
                                 "No favorites yet. Click the star on any plugin to pin it here for fast gig access.");
            } else if ((activeTab == Tab::Instruments || activeTab == Tab::Effects) &&
                       searchBox.getText().trim().isEmpty()) {
                emptyMsg = TR_ID("picker:empty_category",
                                 "No categorized plugins match this filter. Switch to All or scan folders in Plugin Manager.");
            } else {
                emptyMsg = TR_ID("picker:empty_search",
                                 "No matching plugins. Try clearing filters or open Plugin Manager to scan folders.");
            }
            g.drawFittedText(emptyMsg, listWellBounds.reduced(28), juce::Justification::centred, 3);
        }
    }

    void resized() override {
        const auto card = cardBounds();
        auto area = card.reduced(18, 14);

        auto hdr = area.removeFromTop(hasExisting ? 38 : 28);
        auto hdrTop = hdr.removeFromTop(26);
        closeBtn.setBounds(hdrTop.removeFromRight(64));
        if (hasExisting) {
            hdrTop.removeFromRight(8);
            clearSlotBtn.setBounds(hdrTop.removeFromRight(152));
        }

        area.removeFromTop(8);
        searchBox.setBounds(area.removeFromTop(30));
        area.removeFromTop(8);

        // Pinned Built-in quick-bar
        builtinBarBounds = {};
        builtinLabelBounds = {};
        if (showBuiltins && !builtinChips.empty()) {
            builtinBarBounds = area.removeFromTop(26);
            auto row = builtinBarBounds;
            builtinLabelBounds = row.removeFromLeft(56);
            row.removeFromLeft(6);
            const int n = (int)builtinChips.size();
            const int gap = 5;
            const int chipW = juce::jmax(52, (row.getWidth() - gap * (n - 1)) / n);
            for (int i = 0; i < n; ++i) {
                const int w = (i == n - 1) ? row.getWidth() : chipW;
                builtinChips[(size_t)i]->setBounds(row.removeFromLeft(w));
                if (i < n - 1)
                    row.removeFromLeft(gap);
            }
            area.removeFromTop(6);
        }

        // Recently used quick-chips strip (visible when search is empty and recents exist)
        recentBarBounds = {};
        recentLabelBounds = {};
        const bool showRecent = !recentChips.empty() && searchBox.getText().trim().isEmpty();
        for (auto& rc : recentChips)
            rc->setVisible(showRecent);
        if (showRecent) {
            recentBarBounds = area.removeFromTop(24);
            auto row = recentBarBounds;
            recentLabelBounds = row.removeFromLeft(56);
            row.removeFromLeft(6);
            const int gap = 5;
            for (auto& rc : recentChips) {
                const int desiredW = juce::jlimit(68, 138, rc->preferredWidth());
                if (row.getWidth() < 56) {
                    rc->setVisible(false);
                    continue;
                }
                rc->setBounds(row.removeFromLeft(juce::jmin(desiredW, row.getWidth())));
                row.removeFromLeft(gap);
            }
            area.removeFromTop(6);
        }

        // Filter row: All | Instruments | Effects | Favorites + Manufacturer + Format
        auto filterRow = area.removeFromTop(25);
        tabAllBtn.setBounds(filterRow.removeFromLeft(44));
        filterRow.removeFromLeft(4);
        tabInstBtn.setBounds(filterRow.removeFromLeft(90));
        filterRow.removeFromLeft(4);
        tabFxBtn.setBounds(filterRow.removeFromLeft(64));
        filterRow.removeFromLeft(4);
        tabFavBtn.setBounds(filterRow.removeFromLeft(96));
        filterRow.removeFromLeft(10);

        const bool hasMultipleFormats = formatCombo.getNumItems() > 2;
        formatCombo.setVisible(hasMultipleFormats);
        if (hasMultipleFormats) {
            formatCombo.setBounds(filterRow.removeFromRight(106));
            filterRow.removeFromRight(6);
        }
        mfgCombo.setBounds(filterRow);

        area.removeFromTop(4);
        statusLineBounds = area.removeFromTop(14);
        area.removeFromTop(4);

        auto footer = area.removeFromBottom(28);
        browseBtn.setBounds(footer.removeFromLeft(116));
        footer.removeFromLeft(6);
        midiOutBtn.setBounds(footer.removeFromLeft(126));
        managerBtn.setBounds(footer.removeFromRight(132));

        area.removeFromBottom(8);
        listWellBounds = area;
        const int prevCols = cachedColumnCount;
        listBox.setBounds(listWellBounds.reduced(3));
        cachedColumnCount = computeColumnCount();
        if (cachedColumnCount != prevCols) {
            listBox.updateContent();
            if (selectedItemIndex >= 0)
                listBox.selectRow(selectedItemIndex / cachedColumnCount);
        }
    }

    void mouseDown(const juce::MouseEvent& e) override {
        if (e.eventComponent == this && !cardBounds().contains(e.getPosition()))
            dismiss();
    }

    bool keyPressed(const juce::KeyPress& key) override {
        if (key == juce::KeyPress::escapeKey) {
            dismiss();
            return true;
        }
        if (key == juce::KeyPress::upKey) {
            moveSelection(-getColumnCount());
            return true;
        }
        if (key == juce::KeyPress::downKey) {
            moveSelection(getColumnCount());
            return true;
        }
        if (key == juce::KeyPress::leftKey) {
            moveSelection(-1);
            return true;
        }
        if (key == juce::KeyPress::rightKey) {
            moveSelection(1);
            return true;
        }
        if (key == juce::KeyPress::returnKey) {
            activateRow(selectedItemIndex);
            return true;
        }
        return false;
    }

private:
    // Custom search editor that forwards grid-navigation keys to the overlay
    // while preserving normal cursor editing when typing text.
    class PickerSearchBox : public juce::TextEditor {
    public:
        std::function<void(int)> onNavigateVertical;
        std::function<void(int)> onNavigateHorizontal;
        std::function<void()> onToggleFavorite;

        bool keyPressed(const juce::KeyPress& key) override {
            if (key == juce::KeyPress::upKey) {
                if (onNavigateVertical) onNavigateVertical(-1);
                return true;
            }
            if (key == juce::KeyPress::downKey) {
                if (onNavigateVertical) onNavigateVertical(1);
                return true;
            }
            if (key == juce::KeyPress::pageUpKey) {
                if (onNavigateVertical) onNavigateVertical(-6);
                return true;
            }
            if (key == juce::KeyPress::pageDownKey) {
                if (onNavigateVertical) onNavigateVertical(6);
                return true;
            }
            if ((key == juce::KeyPress::leftKey || key == juce::KeyPress::rightKey) &&
                (isEmpty() || key.getModifiers().isAltDown())) {
                if (onNavigateHorizontal) onNavigateHorizontal(key == juce::KeyPress::leftKey ? -1 : 1);
                return true;
            }
            if (key.getKeyCode() == 'D' && key.getModifiers().isCommandDown()) {
                if (onToggleFavorite) onToggleFavorite();
                return true;
            }
            return juce::TextEditor::keyPressed(key);
        }
    };

    // Compact hardware-style quick pill for pinned Fanfare Built-ins.
    class BuiltinChipButton : public juce::Component, public juce::SettableTooltipClient {
    public:
        BuiltinChipButton(int id, const juce::String& label, juce::Colour accentCol, bool fav)
            : builtinId(id), text(label), accent(accentCol), isFav(fav) {
            setMouseCursor(juce::MouseCursor::PointingHandCursor);
            setTooltip(label + " (right-click to star)");
        }

        std::function<void(int)> onActivate;
        std::function<void(int)> onToggleStar;

        void setFavorite(bool fav) {
            isFav = fav;
            repaint();
        }

        void paint(juce::Graphics& g) override {
            const auto& t = ThemeManager::getInstance().active();
            const auto b = getLocalBounds().toFloat();
            g.setColour(hovered ? t.panelAlt.brighter(0.12f) : t.panelAlt);
            g.fillRoundedRectangle(b, 4.0f);
            g.setColour(hovered ? accent.withAlpha(0.85f) : t.border);
            g.drawRoundedRectangle(b.reduced(0.5f), 4.0f, 1.0f);

            // Crisp color-accent left rail
            g.setColour(accent);
            g.fillRoundedRectangle(b.getX() + 1.5f, b.getY() + 4.0f, 3.0f, b.getHeight() - 8.0f, 1.5f);

            const int rightPad = isFav ? 16 : 6;
            g.setColour(t.text);
            g.setFont(BoutiqueLookAndFeel::uiFont(11.0f, true));
            g.drawFittedText(text, (int)b.getX() + 8, 0, (int)b.getWidth() - 8 - rightPad,
                             (int)b.getHeight(), juce::Justification::centredLeft, 1, 0.85f);

            if (isFav) {
                drawVectorStar(g, b.getRight() - 9.0f, b.getCentreY(), 4.2f, true,
                               juce::Colour(0xfff0b243u), t.textFaint);
            }
        }

        void mouseEnter(const juce::MouseEvent&) override { hovered = true; repaint(); }
        void mouseExit(const juce::MouseEvent&) override { hovered = false; repaint(); }
        void mouseUp(const juce::MouseEvent& e) override {
            if (!getLocalBounds().contains(e.getPosition()))
                return;
            if (e.mods.isRightButtonDown()) {
                if (onToggleStar) onToggleStar(builtinId);
            } else {
                if (onActivate) onActivate(builtinId);
            }
        }

    private:
        int builtinId = 0;
        juce::String text;
        juce::Colour accent;
        bool isFav = false;
        bool hovered = false;
    };

    // Compact chip for Recently Used items (built-in or external plugin).
    class RecentChipButton : public juce::Component {
    public:
        RecentChipButton(const juce::String& label, bool builtIn, int idOrIdx, juce::Colour accentCol)
            : text(label), isBuiltIn(builtIn), targetId(idOrIdx), accent(accentCol) {
            setMouseCursor(juce::MouseCursor::PointingHandCursor);
        }

        std::function<void(bool, int)> onActivate;

        int preferredWidth() const {
            return juce::roundToInt(BoutiqueLookAndFeel::uiFont(10.5f, false).getStringWidthFloat(text)) + 20;
        }

        void paint(juce::Graphics& g) override {
            const auto& t = ThemeManager::getInstance().active();
            const auto b = getLocalBounds().toFloat();
            g.setColour(hovered ? t.accent.withAlpha(0.18f) : t.sunken);
            g.fillRoundedRectangle(b, 11.0f);
            g.setColour(hovered ? t.accent.withAlpha(0.75f) : t.border);
            g.drawRoundedRectangle(b.reduced(0.5f), 11.0f, 1.0f);

            g.setColour(accent);
            g.fillEllipse(b.getX() + 6.0f, b.getCentreY() - 2.5f, 5.0f, 5.0f);

            g.setColour(t.text);
            g.setFont(BoutiqueLookAndFeel::uiFont(10.5f, false));
            g.drawFittedText(text, (int)b.getX() + 14, 0, (int)b.getWidth() - 18,
                             (int)b.getHeight(), juce::Justification::centredLeft, 1, 0.85f);
        }

        void mouseEnter(const juce::MouseEvent&) override { hovered = true; repaint(); }
        void mouseExit(const juce::MouseEvent&) override { hovered = false; repaint(); }
        void mouseUp(const juce::MouseEvent& e) override {
            if (getLocalBounds().contains(e.getPosition()) && onActivate)
                onActivate(isBuiltIn, targetId);
        }

    private:
        juce::String text;
        bool isBuiltIn = false;
        int targetId = -1;
        juce::Colour accent;
        bool hovered = false;
    };

    enum class Tab { All, Instruments, Effects, Favorites };

    struct RowItem {
        juce::String title;
        juce::String subtitle;
        bool isBuiltIn = false;
        bool isInstrument = false;
        bool hasTypeMetadata = false;
        bool favorite = false;
        juce::int64 lastUsedMs = 0;
        int matchScore = 0;
        int builtinId = 0;
        juce::Colour builtinAccent;
        std::vector<PluginPickerModel::FormatVariant> variants; // external plugins only

        int primaryPluginIndex() const noexcept {
            return variants.empty() ? -1 : variants[0].pluginIndex;
        }
    };

    static constexpr int kColGap = 8;
    static constexpr int kRowHeight = 36;
    static constexpr int kStarZoneW = 22;
    static constexpr int kPillW = 34;
    static constexpr int kPillH = 15;
    static constexpr int kPillGap = 3;

    int computeColumnCount() const {
        const int w = listBox.getVisibleContentWidth() > 0
                          ? listBox.getVisibleContentWidth()
                          : (listWellBounds.getWidth() > 0 ? listWellBounds.getWidth() - 16
                                                           : cardBounds().getWidth() - 56);
        if (w >= 720) return 3;
        if (w >= 440) return 2;
        return 1;
    }

    int getColumnCount() const {
        return juce::jmax(1, cachedColumnCount);
    }

    static void drawVectorStar(juce::Graphics& g, float cx, float cy, float outerR,
                               bool filled, juce::Colour fillCol, juce::Colour outlineCol) {
        juce::Path star;
        const float innerR = outerR * 0.44f;
        for (int i = 0; i < 10; ++i) {
            const float angle = -juce::MathConstants<float>::halfPi +
                                (float)i * juce::MathConstants<float>::pi / 5.0f;
            const float r = (i % 2 == 0) ? outerR : innerR;
            const float px = cx + std::cos(angle) * r;
            const float py = cy + std::sin(angle) * r;
            if (i == 0)
                star.startNewSubPath(px, py);
            else
                star.lineTo(px, py);
        }
        star.closeSubPath();
        if (filled) {
            g.setColour(fillCol);
            g.fillPath(star);
        } else {
            g.setColour(outlineCol);
            g.strokePath(star, juce::PathStrokeType(1.1f));
        }
    }

    int getNumRows() override {
        const int cols = getColumnCount();
        return ((int)rows.size() + cols - 1) / cols;
    }

    void paintListBoxItem(int row, juce::Graphics& g, int w, int h, bool) override {
        const int total = (int)rows.size();
        const int cols = getColumnCount();
        const int firstPos = row * cols;
        if (firstPos < 0 || firstPos >= total) return;

        const int colW = (w - kColGap * (cols - 1)) / cols;
        const auto& t = ThemeManager::getInstance().active();

        for (int c = 0; c < cols; ++c) {
            const int pos = firstPos + c;
            if (pos >= total)
                break;
            const int cellX = c * (colW + kColGap);
            const int cellW = (c == cols - 1) ? (w - cellX) : colW;
            if (c > 0) {
                g.setColour(t.hairline.withAlpha(0.32f));
                g.drawVerticalLine(cellX - kColGap / 2, 4.0f, (float)(h - 4));
            }
            paintPickerCell(g, cellX, cellW, h, pos);
        }
    }

    void paintPickerCell(juce::Graphics& g, int cellX, int cellW, int h, int pos) {
        const auto& t = ThemeManager::getInstance().active();
        const auto& r = rows[(size_t)pos];
        const bool isSel = (pos == selectedItemIndex);

        if (isSel) {
            g.setColour(t.accent.withAlpha(0.15f));
            g.fillRoundedRectangle((float)(cellX + 1), 1.0f, (float)(cellW - 2), (float)(h - 2), 4.0f);
            g.setColour(t.accent);
            g.fillRect(cellX + 1, 4, 2, h - 8);
        }

        // Left: compact vector favorite star
        const float starCx = (float)(cellX + 12);
        const float starCy = (float)h * 0.5f;
        drawVectorStar(g, starCx, starCy, 4.7f, r.favorite,
                       juce::Colour(0xfff0b243u), t.textFaint.withAlpha(0.55f));

        // Right: compact format pills (primary aligned flush-right, alternates to its left)
        int rightEdge = cellX + cellW - 4;
        if (r.isBuiltIn) {
            const int tagW = 46;
            const juce::Rectangle<int> tagRect(rightEdge - tagW, (h - kPillH) / 2, tagW, kPillH);
            g.setColour(r.builtinAccent.withAlpha(0.20f));
            g.fillRoundedRectangle(tagRect.toFloat(), 3.0f);
            g.setColour(r.builtinAccent);
            g.setFont(BoutiqueLookAndFeel::monoFont(7.8f, true));
            g.drawText("BUILT-IN", tagRect, juce::Justification::centred, false);
            rightEdge = tagRect.getX() - 4;
        } else {
            const int maxPills = juce::jmin(3, (int)r.variants.size());
            for (int vi = 0; vi < maxPills; ++vi) {
                const auto& var = r.variants[(size_t)vi];
                const bool isPrimary = (vi == 0);
                const juce::Rectangle<int> pillRect(rightEdge - kPillW, (h - kPillH) / 2, kPillW, kPillH);
                g.setColour(isPrimary ? t.panelAlt.brighter(0.08f) : t.sunken);
                g.fillRoundedRectangle(pillRect.toFloat(), 2.5f);
                g.setColour(isPrimary ? t.borderStrong : t.border);
                g.drawRoundedRectangle(pillRect.toFloat().reduced(0.5f), 2.5f, 1.0f);
                g.setColour(isPrimary ? t.text : t.textFaint);
                g.setFont(BoutiqueLookAndFeel::monoFont(7.8f, isPrimary));
                g.drawText(var.formatTag, pillRect, juce::Justification::centred, false);
                rightEdge = pillRect.getX() - kPillGap;
            }
            rightEdge -= 1;
        }

        // Compact INST / FX micro-badge next to format pills when known
        if (r.hasTypeMetadata) {
            const int badgeW = 25;
            const int badgeH = 14;
            const juce::Rectangle<int> badgeRect(rightEdge - badgeW, (h - badgeH) / 2, badgeW, badgeH);
            const juce::Colour badgeCol = r.isInstrument ? juce::Colour(0xff4eb8a0u)
                                                         : juce::Colour(0xffd9954au);
            g.setColour(badgeCol.withAlpha(0.14f));
            g.fillRoundedRectangle(badgeRect.toFloat(), 2.5f);
            g.setColour(badgeCol);
            g.setFont(BoutiqueLookAndFeel::monoFont(7.4f, true));
            g.drawText(r.isInstrument ? "INST" : "FX", badgeRect, juce::Justification::centred, false);
            rightEdge = badgeRect.getX() - 4;
        }

        // Two-line text block: crisp title on top, clean manufacturer/subtitle beneath
        const int textX = cellX + kStarZoneW + 2;
        const int textW = juce::jmax(36, rightEdge - textX);
        g.setColour(t.text);
        g.setFont(BoutiqueLookAndFeel::uiFont(11.8f, isSel || r.isBuiltIn));
        g.drawFittedText(r.title, textX, 3, textW, 16, juce::Justification::centredLeft, 1, 0.82f);

        g.setColour(t.textDim);
        g.setFont(BoutiqueLookAndFeel::uiFont(9.8f, false));
        g.drawFittedText(r.subtitle, textX, 19, textW, 13, juce::Justification::centredLeft, 1, 0.82f);

        g.setColour(t.hairline.withAlpha(0.40f));
        g.drawHorizontalLine(h - 1, (float)(cellX + 4), (float)(cellX + cellW - 4));
    }

    void listBoxItemClicked(int row, const juce::MouseEvent& e) override {
        const int total = (int)rows.size();
        const int cols = getColumnCount();
        const int contentW = juce::jmax(1, listBox.getVisibleContentWidth());
        const int colW = (contentW - kColGap * (cols - 1)) / cols;
        const int stride = juce::jmax(1, colW + kColGap);
        const int col = juce::jlimit(0, cols - 1, e.x / stride);
        const int cellX = col * stride;
        const int cellW = (col == cols - 1) ? (contentW - cellX) : colW;
        const int localX = e.x - cellX;
        const int pos = row * cols + col;
        if (pos < 0 || pos >= total) return;

        selectedItemIndex = pos;

        // 1. Click on the star toggle zone -> toggle favorite without closing picker
        if (localX <= kStarZoneW) {
            toggleFavoriteForRow(pos);
            return;
        }

        // 2. Click on a specific format pill -> load that exact format variant!
        const auto& r = rows[(size_t)pos];
        if (!r.isBuiltIn && r.variants.size() > 1) {
            int rightEdge = cellW - 4;
            const int maxPills = juce::jmin(3, (int)r.variants.size());
            for (int vi = 0; vi < maxPills; ++vi) {
                const int pillLeft = rightEdge - kPillW;
                if (localX >= pillLeft && localX <= rightEdge) {
                    selectExternalPlugin(r.variants[(size_t)vi].pluginIndex);
                    return;
                }
                rightEdge = pillLeft - kPillGap;
            }
        }

        // 3. Click anywhere else on the row -> activate primary variant
        activateRow(pos);
    }

    void moveSelection(int delta) {
        if (rows.empty())
            return;
        const int total = (int)rows.size();
        int next = selectedItemIndex < 0 ? 0 : selectedItemIndex + delta;
        next = juce::jlimit(0, total - 1, next);
        selectedItemIndex = next;
        const int listRow = selectedItemIndex / getColumnCount();
        listBox.selectRow(listRow);
        listBox.scrollToEnsureRowIsOnscreen(listRow);
        listBox.repaint();
    }

    void toggleFavoriteForRow(int pos) {
        if (pos < 0 || pos >= (int)rows.size())
            return;
        const auto r = rows[(size_t)pos];
        if (r.isBuiltIn) {
            engine.toggleBuiltinFavorite(r.builtinId);
            refreshBuiltinChips();
        } else {
            std::vector<int> indices;
            indices.reserve(r.variants.size());
            for (const auto& v : r.variants)
                indices.push_back(v.pluginIndex);
            engine.setPluginsFavorite(indices, !r.favorite);
            refreshExternalGroups();
        }
        updateFavTabLabel();
        rebuildRows(true);
    }

    void activateRow(int pos) {
        if (pos < 0 || pos >= (int)rows.size())
            return;
        const auto r = rows[(size_t)pos];
        if (r.isBuiltIn) {
            selectBuiltin(r.builtinId);
        } else if (r.primaryPluginIndex() >= 0) {
            selectExternalPlugin(r.primaryPluginIndex());
        }
    }

    void selectBuiltin(int builtinId) {
        engine.markBuiltinUsed(builtinId);
        auto cb = callbacks.onSelectBuiltin;
        dismiss(cb ? [cb, builtinId] { cb(builtinId); } : std::function<void()>{});
    }

    void selectExternalPlugin(int pluginIndex) {
        if (pluginIndex < 0)
            return;
        engine.markPluginUsed(pluginIndex);
        auto cb = callbacks.onSelectPluginIndex;
        dismiss(cb ? [cb, pluginIndex] { cb(pluginIndex); } : std::function<void()>{});
    }

    void refreshExternalGroups() {
        std::vector<PluginPickerModel::ExternalPluginInput> inputs;
        const int n = engine.getNumAvailablePlugins();
        inputs.reserve((size_t)n);
        for (int i = 0; i < n; ++i) {
            if (!engine.isPluginEnabled(i))
                continue;
            PluginPickerModel::ExternalPluginInput in;
            in.pluginIndex = i;
            in.name = engine.getAvailablePluginName(i);
            in.path = engine.getAvailablePluginPath(i);
            in.manufacturer = engine.getAvailablePluginManufacturer(i);
            in.enabled = true;
            in.isInstrument = engine.getAvailablePluginIsInstrument(i);
            in.hasTypeMetadata = engine.getAvailablePluginHasType(i);
            in.favorite = engine.isPluginFavorite(i);
            in.lastUsedMs = engine.getPluginLastUsedMs(i);
            inputs.push_back(std::move(in));
        }
        externalGroups = PluginPickerModel::buildDeduplicatedExternalGroups(inputs);
    }

    int countKnownEffects() const {
        int count = 0;
        for (const auto& g : externalGroups) {
            if (g.hasTypeMetadata && !g.isInstrument)
                ++count;
        }
        return count;
    }

    int countFavorites() const {
        int count = 0;
        if (showBuiltins) {
            for (const auto& b : PluginPickerModel::getBuiltinCatalog()) {
                if (engine.isBuiltinFavorite(b.id))
                    ++count;
            }
        }
        for (const auto& g : externalGroups) {
            if (g.favorite)
                ++count;
        }
        return count;
    }

    void updateFavTabLabel() {
        const int favs = countFavorites();
        const juce::String base = TR_ID("picker:tab_favorites", "Favorites");
        tabFavBtn.setButtonText(favs > 0 ? (base + " (" + juce::String(favs) + ")") : base);
    }

    void refreshBuiltinChips() {
        const auto& catalog = PluginPickerModel::getBuiltinCatalog();
        for (size_t i = 0; i < builtinChips.size() && i < catalog.size(); ++i)
            builtinChips[i]->setFavorite(engine.isBuiltinFavorite(catalog[i].id));
    }

    void rebuildRecentChips() {
        for (auto& c : recentChips)
            removeChildComponent(c.get());
        recentChips.clear();

        struct RecentEntry {
            juce::int64 ts = 0;
            juce::String label;
            bool isBuiltIn = false;
            int idOrIdx = -1;
            juce::Colour accent;
        };
        std::vector<RecentEntry> candidates;

        if (showBuiltins) {
            for (const auto& b : PluginPickerModel::getBuiltinCatalog()) {
                const juce::int64 ts = engine.getBuiltinLastUsedMs(b.id);
                if (ts > 0)
                    candidates.push_back({ts, b.shortName, true, b.id, juce::Colour(b.accentArgb)});
            }
        }
        const auto& t = ThemeManager::getInstance().active();
        for (const auto& g : externalGroups) {
            if (g.lastUsedMs > 0 && g.primaryPluginIndex() >= 0) {
                const juce::Colour col = g.hasTypeMetadata
                                             ? (g.isInstrument ? juce::Colour(0xff4eb8a0u)
                                                               : juce::Colour(0xffd9954au))
                                             : t.accent;
                candidates.push_back({g.lastUsedMs, g.displayName, false, g.primaryPluginIndex(), col});
            }
        }

        std::sort(candidates.begin(), candidates.end(),
                  [](const RecentEntry& a, const RecentEntry& b) { return a.ts > b.ts; });

        const int limit = juce::jmin(6, (int)candidates.size());
        for (int i = 0; i < limit; ++i) {
            const auto& c = candidates[(size_t)i];
            auto chip = std::make_unique<RecentChipButton>(c.label, c.isBuiltIn, c.idOrIdx, c.accent);
            chip->onActivate = [this](bool builtIn, int target) {
                if (builtIn) selectBuiltin(target);
                else selectExternalPlugin(target);
            };
            addAndMakeVisible(chip.get());
            recentChips.push_back(std::move(chip));
        }
    }

    void populateManufacturers() {
        mfgCombo.clear(juce::dontSendNotification);
        mfgCombo.addItem(TR_ID("menu:883ec8fa", "All Manufacturers"), 1);

        std::set<juce::String> mfgs;
        bool hasOther = false;
        for (const auto& g : externalGroups) {
            const juce::String m = g.manufacturer.trim();
            if (m.isEmpty() || m.equalsIgnoreCase("Other"))
                hasOther = true;
            else
                mfgs.insert(m);
        }

        int id = 2;
        for (const auto& m : mfgs)
            mfgCombo.addItem(m, id++);
        if (hasOther)
            mfgCombo.addItem("Other", id++);
        mfgCombo.setSelectedId(1, juce::dontSendNotification);
    }

    void populateFormats() {
        formatCombo.clear(juce::dontSendNotification);
        formatCombo.addItem(TR_ID("picker:all_formats", "All Formats"), 1);
        std::set<juce::String> formats;
        for (const auto& g : externalGroups) {
            for (const auto& v : g.variants)
                formats.insert(v.formatTag);
        }
        // Order by preference: CLAP, VST3, AU, LV2, VST2
        std::vector<juce::String> ordered(formats.begin(), formats.end());
        std::sort(ordered.begin(), ordered.end(), [](const juce::String& a, const juce::String& b) {
            return PluginPickerModel::pluginFormatPriority(a) > PluginPickerModel::pluginFormatPriority(b);
        });
        int id = 2;
        for (const auto& fmt : ordered)
            formatCombo.addItem(fmt, id++);
        formatCombo.setSelectedId(1, juce::dontSendNotification);
    }

    void setTab(Tab t) {
        activeTab = t;
        updateTabStyles();
        rebuildRows();
    }

    void updateTabStyles() {
        setButtonRole(tabAllBtn,  activeTab == Tab::All         ? ButtonRole::Primary : ButtonRole::Subtle);
        setButtonRole(tabInstBtn, activeTab == Tab::Instruments ? ButtonRole::Primary : ButtonRole::Subtle);
        setButtonRole(tabFxBtn,   activeTab == Tab::Effects     ? ButtonRole::Primary : ButtonRole::Subtle);
        setButtonRole(tabFavBtn,  activeTab == Tab::Favorites   ? ButtonRole::Primary : ButtonRole::Subtle);
        repaint();
    }

    void rebuildRows(bool preserveSelection = false) {
        const int prevSelection = selectedItemIndex;
        rows.clear();

        const juce::String q = searchBox.getText().trim();
        const bool hasQuery = q.isNotEmpty();
        const bool filterMfg = mfgCombo.getSelectedId() > 1;
        const juce::String selectedMfg = filterMfg ? mfgCombo.getText() : juce::String();
        const bool filterFormat = formatCombo.getSelectedId() > 1;
        const juce::String selectedFmt = filterFormat ? formatCombo.getText() : juce::String();

        // Include Fanfare built-ins inside the main list when searching or on
        // Favorites / Instruments / Effects (the pinned top bar already gives
        // 1-click access to all 8 built-ins on the default All view).
        if (showBuiltins && !filterMfg && !filterFormat &&
            (hasQuery || activeTab == Tab::Favorites || activeTab == Tab::Effects)) {
            for (const auto& b : PluginPickerModel::getBuiltinCatalog()) {
                const bool fav = engine.isBuiltinFavorite(b.id);
                if (activeTab == Tab::Favorites && !fav)
                    continue;
                if (activeTab == Tab::Instruments && !b.isInstrument)
                    continue;
                if (activeTab == Tab::Effects && b.isInstrument)
                    continue;

                const int score = hasQuery
                                      ? PluginPickerModel::fuzzyMatchScore(q, b.title, b.subtitle)
                                      : 100;
                if (score <= 0)
                    continue;

                RowItem item;
                item.title = b.title;
                item.subtitle = b.subtitle;
                item.isBuiltIn = true;
                item.isInstrument = b.isInstrument;
                item.hasTypeMetadata = true;
                item.favorite = fav;
                item.lastUsedMs = engine.getBuiltinLastUsedMs(b.id);
                item.matchScore = score + (fav ? 40 : 0);
                item.builtinId = b.id;
                item.builtinAccent = juce::Colour(b.accentArgb);
                rows.push_back(std::move(item));
            }
        }

        // Deduplicated external plugins
        for (const auto& g : externalGroups) {
            if (activeTab == Tab::Favorites && !g.favorite)
                continue;
            if (activeTab == Tab::Instruments && !(g.hasTypeMetadata && g.isInstrument))
                continue;
            if (activeTab == Tab::Effects && !(g.hasTypeMetadata && !g.isInstrument))
                continue;
            if (filterMfg && !g.manufacturer.equalsIgnoreCase(selectedMfg))
                continue;

            std::vector<PluginPickerModel::FormatVariant> matchingVariants = g.variants;
            if (filterFormat) {
                matchingVariants.erase(
                    std::remove_if(matchingVariants.begin(), matchingVariants.end(),
                                   [&](const PluginPickerModel::FormatVariant& v) {
                                       return !v.formatTag.equalsIgnoreCase(selectedFmt);
                                   }),
                    matchingVariants.end());
                if (matchingVariants.empty())
                    continue;
            }

            const int score = hasQuery
                                  ? PluginPickerModel::fuzzyMatchScore(q, g.displayName, g.manufacturer)
                                  : 100;
            if (score <= 0)
                continue;

            RowItem item;
            item.title = g.displayName;
            item.subtitle = g.manufacturer;
            item.isBuiltIn = false;
            item.isInstrument = g.isInstrument;
            item.hasTypeMetadata = g.hasTypeMetadata;
            item.favorite = g.favorite;
            item.lastUsedMs = g.lastUsedMs;
            item.matchScore = score + (g.favorite ? 40 : 0) + (g.lastUsedMs > 0 ? 15 : 0);
            item.variants = std::move(matchingVariants);
            rows.push_back(std::move(item));
        }

        if (hasQuery) {
            std::stable_sort(rows.begin(), rows.end(), [](const RowItem& a, const RowItem& b) {
                if (a.matchScore != b.matchScore)
                    return a.matchScore > b.matchScore;
                return a.title.compareIgnoreCase(b.title) < 0;
            });
        } else {
            // Pin favorites cleanly to the top, then built-ins, then alphabetical
            std::stable_sort(rows.begin(), rows.end(), [](const RowItem& a, const RowItem& b) {
                if (a.favorite != b.favorite)
                    return a.favorite > b.favorite;
                if (a.isBuiltIn != b.isBuiltIn)
                    return a.isBuiltIn > b.isBuiltIn;
                return a.title.compareIgnoreCase(b.title) < 0;
            });
        }

        if (rows.empty()) {
            selectedItemIndex = -1;
        } else if (preserveSelection && prevSelection >= 0) {
            selectedItemIndex = juce::jlimit(0, (int)rows.size() - 1, prevSelection);
        } else {
            selectedItemIndex = 0;
        }

        listBox.updateContent();
        if (selectedItemIndex >= 0)
            listBox.selectRow(selectedItemIndex / getColumnCount());
        repaint();
    }

    void browseDirectVst3() {
        fileChooser = std::make_unique<juce::FileChooser>(
            "Select Plugin",
            FanfareConstants::getVst3Directory(),
            "*.vst3;*.clap;*.vst;*.dll");
        juce::Component::SafePointer<PluginPickerOverlay> safe(this);
        fileChooser->launchAsync(
            juce::FileBrowserComponent::openMode |
                juce::FileBrowserComponent::canSelectFiles |
                juce::FileBrowserComponent::canSelectDirectories,
            [safe](const juce::FileChooser& fc) {
                if (safe == nullptr) return;
                const auto chosen = fc.getResult();
                if (!chosen.exists() || FanfareConstants::pluginFormatTag(
                                            chosen.getFullPathName()).isEmpty())
                    return;
                const int idx = safe->engine.addOrFindPluginByFile(chosen);
                if (idx >= 0)
                    safe->selectExternalPlugin(idx);
            });
    }

    juce::Rectangle<int> cardBounds() const {
        const int w = juce::jmin(1080, juce::jmax(520, getWidth() - 36));
        const int h = juce::jmin(650, juce::jmax(380, getHeight() - 36));
        return getLocalBounds().withSizeKeepingCentre(w, h);
    }

    void dismiss(std::function<void()> after = {}) {
        if (isDismissing) return;
        isDismissing = true;
        auto closeCb = callbacks.onClose;
        juce::MessageManager::callAsync([closeCb = std::move(closeCb), afterCb = std::move(after)]() {
            if (closeCb) closeCb();
            if (afterCb) afterCb();
        });
    }

    FanfareEngine& engine;
    int chainIndex = 0;
    bool showBuiltins = true;
    bool hasExisting = false;
    bool stripAlreadyHasInstrument = false;
    bool isDismissing = false;
    juce::String currentLabel;
    Callbacks callbacks;

    Tab activeTab = Tab::All;
    std::vector<PluginPickerModel::DeduplicatedPluginGroup> externalGroups;
    std::vector<RowItem> rows;
    int selectedItemIndex = 0;
    int cachedColumnCount = 3;

    juce::TextButton closeBtn, clearSlotBtn;
    PickerSearchBox searchBox;
    std::vector<std::unique_ptr<BuiltinChipButton>> builtinChips;
    std::vector<std::unique_ptr<RecentChipButton>> recentChips;
    juce::TextButton tabAllBtn, tabInstBtn, tabFxBtn, tabFavBtn;
    juce::ComboBox mfgCombo, formatCombo;
    juce::ListBox listBox;
    juce::TextButton browseBtn, midiOutBtn, managerBtn;
    juce::Rectangle<int> builtinBarBounds, builtinLabelBounds;
    juce::Rectangle<int> recentBarBounds, recentLabelBounds;
    juce::Rectangle<int> statusLineBounds, listWellBounds;
    std::unique_ptr<juce::FileChooser> fileChooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginPickerOverlay)
};

} // namespace Fanfare
