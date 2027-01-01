#pragma once

#include <JuceHeader.h>
#include "I18n.h"
#include "ButtonRoles.h"
#include "FanfareEngine.h"
#include "HelpLauncher.h"
#include "ThemeManager.h"
#include "MidiLearnBus.h"
#include "SetupMidiTriggers.h"
#include "GigBackingTransport.h"
#include "GigNotepadMidiLearn.h"

#if JUCE_MAC
#include "MacPdfChartViewer.h"
#elif JUCE_WINDOWS
#include "WindowsPdfChartViewer.h"
#else
// Phase 1 Linux fallback: no embedded PDF viewer yet (Phase 2: poppler-cpp).
// Honest behavior: hand the chart to the system PDF viewer via xdg-open
// (juce::File::startAsProcess) and say so, instead of pretending an embedded
// viewer exists.
class PdfChartViewer : public juce::Component {
public:
    std::function<void(int, int)> onPageChanged;
    void loadPdf(const juce::File& f, int) {
        currentPdf = f;
        openedExternally = f.existsAsFile() && f.startAsProcess();
        repaint();
    }
    void clear() { currentPdf = juce::File(); openedExternally = false; repaint(); }
    void nextPage() {}
    void prevPage() {}
    void setNightMode(bool) {}
    bool isNightMode() const { return false; }
    int getCurrentPage() const { return 0; }
    int getPageCount() const { return 0; }

    void paint(juce::Graphics& g) override {
        g.fillAll(ThemeManager::get(Theme::Role::sunken));
        g.setColour(ThemeManager::get(Theme::Role::textDim));
        const juce::String msg = openedExternally
            ? TR_ID("label:linux-pdf-opened-external",
                    "Opened in the system PDF viewer. Embedded chart viewing arrives in a future Linux update.")
            : TR_ID("label:linux-pdf-no-chart", "No chart loaded.");
        g.drawFittedText(msg, getLocalBounds(), juce::Justification::centred, 2);
    }

private:
    juce::File currentPdf;
    bool openedExternally = false;
};
#endif

class StageLiveNotesViewer : public juce::Component {
public:
    StageLiveNotesViewer(FanfareEngine& eng) : engine(eng) {
        setOpaque(true);
    }

    void setContent(const juce::String& text) {
        rawText = text;
        updateContentHeight();
        repaint();
    }

    void setMonospace(bool mono) {
        isMonospace = mono;
        updateContentHeight();
        repaint();
    }

    void setFontSize(float sz) {
        fontSize = sz;
        updateContentHeight();
        repaint();
    }

    struct Token {
        enum Type { NormalText, ColoredText, ChordBadge };
        Type type = NormalText;
        juce::String text;
        juce::Colour colour;
        bool isBold = false;
    };

    struct ParsedLine {
        std::vector<Token> tokens;
        bool isHeading = false;
        int headingLevel = 0;
        juce::String headingText;
    };

    std::vector<ParsedLine> parseLines() const {
        std::vector<ParsedLine> result;
        auto lines = juce::StringArray::fromLines(rawText);

        const auto textCol    = ThemeManager::get(Theme::Role::text);
        const auto brightCol  = ThemeManager::get(Theme::Role::text);
        const auto accentCol  = ThemeManager::get(Theme::Role::accent);
        const auto okCol      = ThemeManager::get(Theme::Role::ok);
        const auto fohCol     = ThemeManager::get(Theme::Role::foh);
        const auto dangerCol  = ThemeManager::get(Theme::Role::danger);
        const auto synthCol   = ThemeManager::get(Theme::Role::catKeyboard);

        for (auto line : lines) {
            ParsedLine pl;
            auto trimmed = line.trim();

            if (trimmed.startsWith("### ")) {
                pl.isHeading = true;
                pl.headingLevel = 3;
                pl.headingText = trimmed.substring(4);
                result.push_back(pl);
                continue;
            } else if (trimmed.startsWith("## ")) {
                pl.isHeading = true;
                pl.headingLevel = 2;
                pl.headingText = trimmed.substring(3);
                result.push_back(pl);
                continue;
            } else if (trimmed.startsWith("# ")) {
                pl.isHeading = true;
                pl.headingLevel = 1;
                pl.headingText = trimmed.substring(2);
                result.push_back(pl);
                continue;
            }

            int idx = 0;
            int len = line.length();
            juce::String curPlain;

            auto flushPlain = [&]() {
                if (curPlain.isNotEmpty()) {
                    Token t;
                    t.type = Token::NormalText;
                    t.text = curPlain;
                    t.colour = textCol;
                    pl.tokens.push_back(t);
                    curPlain.clear();
                }
            };

            while (idx < len) {
                if (idx + 1 < len && line[idx] == '*' && line[idx + 1] == '*') {
                    int endBold = line.indexOf(idx + 2, "**");
                    if (endBold > idx + 1) {
                        flushPlain();
                        Token t;
                        t.type = Token::ColoredText;
                        t.text = line.substring(idx + 2, endBold);
                        t.colour = brightCol;
                        t.isBold = true;
                        pl.tokens.push_back(t);
                        idx = endBold + 2;
                        continue;
                    }
                }

                if (line[idx] == '[') {
                    int closeBracket = line.indexOf(idx, "]");
                    if (closeBracket > idx) {
                        juce::String tagContent = line.substring(idx + 1, closeBracket).trim();
                        juce::String tagLower = tagContent.toLowerCase();

                        juce::Colour tagCol = juce::Colours::transparentBlack;
                        if (tagLower == "blue" || tagLower == "cyan") tagCol = accentCol;
                        else if (tagLower == "green") tagCol = okCol;
                        else if (tagLower == "yellow" || tagLower == "amber") tagCol = fohCol;
                        else if (tagLower == "white") tagCol = brightCol;
                        else if (tagLower == "red") tagCol = dangerCol;
                        else if (tagLower == "purple" || tagLower == "magenta") tagCol = synthCol;

                        if (!tagCol.isTransparent()) {
                            juce::String closeTagStr = "[/" + tagLower + "]";
                            int endTag = line.indexOfIgnoreCase(closeBracket + 1, closeTagStr);
                            if (endTag > closeBracket) {
                                flushPlain();
                                Token t;
                                t.type = Token::ColoredText;
                                t.text = line.substring(closeBracket + 1, endTag);
                                t.colour = tagCol;
                                t.isBold = true;
                                pl.tokens.push_back(t);
                                idx = endTag + closeTagStr.length();
                                continue;
                            }
                        }

                        if (tagLower == "chord") {
                            int endTag = line.indexOfIgnoreCase(closeBracket + 1, "[/chord]");
                            if (endTag > closeBracket) {
                                flushPlain();
                                Token t;
                                t.type = Token::ChordBadge;
                                t.text = line.substring(closeBracket + 1, endTag);
                                t.colour = accentCol;
                                pl.tokens.push_back(t);
                                idx = endTag + 8;
                                continue;
                            }
                        } else if (isLikelyChord(tagContent)) {
                            flushPlain();
                            Token t;
                            t.type = Token::ChordBadge;
                            t.text = tagContent;
                            t.colour = accentCol;
                            pl.tokens.push_back(t);
                            idx = closeBracket + 1;
                            continue;
                        }
                    }
                }

                curPlain += juce::String::charToString(line[idx]);
                idx++;
            }
            flushPlain();
            result.push_back(pl);
        }
        return result;
    }

    static bool isLikelyChord(const juce::String& s) {
        if (s.isEmpty() || s.length() > 14) return false;
        juce::juce_wchar root = s[0];
        if (root < 'A' || root > 'G') return false;
        return true;
    }

    void updateContentHeight() {
        const float endY = layoutOrPaint(nullptr);
        int parentH = getParentComponent() ? getParentComponent()->getHeight() : 400;
        setSize(juce::jmax(200, getWidth()), juce::jmax(parentH, (int)std::ceil(endY) + 40));
    }

    void paint(juce::Graphics& g) override {
        g.fillAll(ThemeManager::get(Theme::Role::sunken));

        if (rawText.trim().isEmpty()) {
            g.setColour(ThemeManager::get(Theme::Role::textDim));
            g.setFont(juce::FontOptions(fontSize > 0 ? fontSize : 20.0f));
            g.drawText(TR_ID("drawtext:6d1aeea8", "No notes or chord charts for this song. Switch to EDIT MODE to type or import notes."),
                       getLocalBounds().reduced(20), juce::Justification::centredTop, true);
            return;
        }

        layoutOrPaint(&g);
    }

    float layoutOrPaint(juce::Graphics* g) {
        const float sz = fontSize > 0 ? fontSize : 22.0f;
        const float lineH = sz * 1.45f;
        const float leftMargin = 20.0f;
        const float maxRight = (float)juce::jmax(140, getWidth() - 20);
        float curY = 16.0f;

        juce::Font baseFont = isMonospace
            ? juce::Font(juce::FontOptions().withName(juce::Font::getDefaultMonospacedFontName()).withHeight(sz))
            : juce::Font(juce::FontOptions(sz));

        const auto accentCol = ThemeManager::get(Theme::Role::accent);
        const auto fohCol    = ThemeManager::get(Theme::Role::foh);
        const auto okCol     = ThemeManager::get(Theme::Role::ok);

        auto parsed = parseLines();

        for (const auto& pl : parsed) {
            if (pl.isHeading) {
                float hSize = pl.headingLevel == 1 ? sz * 1.35f : (pl.headingLevel == 2 ? sz * 1.2f : sz * 1.1f);
                juce::Colour hCol = pl.headingLevel == 1 ? accentCol : (pl.headingLevel == 2 ? fohCol : okCol);

                if (g != nullptr) {
                    juce::Font hFont = baseFont.withHeight(hSize).boldened();
                    g->setFont(hFont);
                    g->setColour(hCol);
                    g->drawText(pl.headingText, 20, (int)curY, getWidth() - 40, (int)(hSize * 1.2f), juce::Justification::left);

                    if (pl.headingLevel == 1) {
                        g->setColour(hCol.withAlpha(0.35f));
                        g->drawLine(20.0f, curY + hSize * 1.2f + 2.0f, (float)getWidth() - 20.0f, curY + hSize * 1.2f + 2.0f, 1.0f);
                    }
                }

                curY += lineH * 1.5f;
                continue;
            }

            if (pl.tokens.empty()) {
                curY += lineH;
                continue;
            }

            float curX = leftMargin;
            for (const auto& tok : pl.tokens) {
                if (tok.type == Token::ChordBadge) {
                    juce::Font cFont = baseFont.withHeight(sz).boldened();
                    float strW = (float)cFont.getStringWidth(tok.text);
                    float badgeW = strW + 12.0f;
                    float badgeH = sz * 1.2f;

                    if (curX > leftMargin && curX + badgeW > maxRight) {
                        curX = leftMargin;
                        curY += lineH;
                    }

                    if (g != nullptr) {
                        g->setFont(cFont);
                        juce::Rectangle<float> badgeRect(curX, curY + (lineH - badgeH) * 0.5f, badgeW, badgeH);
                        g->setColour(accentCol.withAlpha(0.16f));
                        g->fillRoundedRectangle(badgeRect, 3.0f);
                        g->setColour(accentCol.withAlpha(0.60f));
                        g->drawRoundedRectangle(badgeRect, 3.0f, 1.0f);

                        g->setColour(accentCol);
                        g->drawText(tok.text, badgeRect, juce::Justification::centred, false);
                    }
                    curX += badgeW + 4.0f;
                } else {
                    juce::Font tFont = tok.isBold ? baseFont.boldened() : baseFont;
                    if (g != nullptr) {
                        g->setFont(tFont);
                        g->setColour(tok.colour);
                    }

                    // Word-wrap text tokens so long lines wrap cleanly in View Mode
                    int pos = 0;
                    const int len = tok.text.length();
                    while (pos < len) {
                        int next = pos;
                        while (next < len && tok.text[next] != ' ' && tok.text[next] != '\t')
                            ++next;
                        while (next < len && (tok.text[next] == ' ' || tok.text[next] == '\t'))
                            ++next;

                        const juce::String chunk = tok.text.substring(pos, next);
                        const juce::String trimmed = chunk.trimEnd();
                        const float trimmedW = (float)tFont.getStringWidth(trimmed);
                        const float chunkW = (float)tFont.getStringWidth(chunk);

                        if (curX > leftMargin && curX + trimmedW > maxRight) {
                            curX = leftMargin;
                            curY += lineH;
                            const juce::String leadTrimmed = chunk.trimStart();
                            if (leadTrimmed.isNotEmpty()) {
                                const float lw = (float)tFont.getStringWidth(leadTrimmed);
                                if (g != nullptr)
                                    g->drawText(leadTrimmed, (int)curX, (int)curY, (int)lw + 4, (int)lineH, juce::Justification::left, false);
                                curX += lw;
                            }
                        } else {
                            if (g != nullptr)
                                g->drawText(chunk, (int)curX, (int)curY, (int)chunkW + 4, (int)lineH, juce::Justification::left, false);
                            curX += chunkW;
                        }
                        pos = next;
                    }
                }
            }
            curY += lineH;
        }
        return curY;
    }

private:
    FanfareEngine& engine;
    juce::String rawText;
    bool isMonospace = true;
    float fontSize = 22.0f;
};

class GigNotepadComponent : public juce::Component,
                            public juce::TextEditor::Listener {
public:
    GigNotepadComponent(FanfareEngine& eng, std::function<void(int)> openBackingPlayer = {})
        : engine(eng), backingTransport(eng)
    {
        backingTransport.onOpenPlayer = std::move(openBackingPlayer);
        addAndMakeVisible(backingTransport);
        setOpaque(true);

        tabBar.setTitle(TR_ID("title:da81ffde", "Song tabs"));
        tabBar.setMinimumTabScaleFactor(0.65);
        tabBar.onSelect = [this](int index) { selectTab(index); };
        addAndMakeVisible(tabBar);

        chartViewBtn.onClick = [this] {
            if (!showingChart)
                saveCurrentTabContent();
            showingChart = !showingChart;
            updatePdfVisibility();
        };
        addChildComponent(chartViewBtn);

        // Live Mode Lock Toggle
        liveModeBtn.setButtonText(TR_ID("button:91d379a5", "Edit"));
        liveModeBtn.setTooltip(TR_ID("tooltip:65cb8c9c", "Switch between reading and editing notes"));
        liveModeBtn.setClickingTogglesState(true);
        liveModeBtn.setToggleState(true, juce::dontSendNotification);
        Fanfare::setButtonRole(liveModeBtn, Fanfare::ButtonRole::Primary);
        liveModeBtn.onClick = [this] {
            updateLiveEditModeState();
        };
        addAndMakeVisible(liveModeBtn);
        Fanfare::styleHelpButton(helpBtn, "#gig-notepad", "Open the Gig Notepad & Chord Charts section of the User's Manual");
        addAndMakeVisible(helpBtn);

        zoomOutBtn.setButtonText(TR_ID("button:12b690da", "A-"));
        Fanfare::setButtonRole(zoomOutBtn, Fanfare::ButtonRole::Standard);
        zoomOutBtn.onClick = [this] { zoomContent(false); };
        addAndMakeVisible(zoomOutBtn);

        zoomInBtn.setButtonText(TR_ID("button:52b2dc27", "A+"));
        Fanfare::setButtonRole(zoomInBtn, Fanfare::ButtonRole::Standard);
        zoomInBtn.onClick = [this] { zoomContent(true); };
        addAndMakeVisible(zoomInBtn);

        fontSizeLabel.setFont(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), 12.0f, juce::Font::bold));
        fontSizeLabel.setJustificationType(juce::Justification::centred);
        fontSizeLabel.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::textDim));
        addAndMakeVisible(fontSizeLabel);

        fontTypeBtn.setButtonText("MONO");
        Fanfare::setButtonRole(fontTypeBtn, Fanfare::ButtonRole::Standard);
        fontTypeBtn.onClick = [this] {
#if JUCE_MAC || JUCE_WINDOWS
            if (pdfViewer.isVisible()) {
                pdfViewer.fitPage();
                return;
            }
#endif
            bool isMono = !engine.getNoteIsMonospace();
            engine.setNoteIsMonospace(isMono);
            fontTypeBtn.setButtonText(isMono ? "MONO" : "SANS");
            applyEditorFont();
        };
        addAndMakeVisible(fontTypeBtn);

        // Format Toolbar Buttons
        auto styleFmtBtn = [this](juce::TextButton& b, const juce::String& label, const juce::String& tag) {
            b.setButtonText(label);
            Fanfare::setButtonRole(b, Fanfare::ButtonRole::Standard);
            b.onClick = [this, tag] { insertFormatTag(tag); };
            addAndMakeVisible(b);
        };
        styleFmtBtn(btnBold,   "B",       "bold");
        styleFmtBtn(btnBlue,   "BLUE",    "blue");
        styleFmtBtn(btnGreen,  "GREEN",   "green");
        styleFmtBtn(btnYellow, "AMBER",   "yellow");
        styleFmtBtn(btnWhite,  "HI-TEXT", "white");
        styleFmtBtn(btnRed,    "RED",     "red");
        styleFmtBtn(btnChord,  "[CHORD]", "chord");
        Fanfare::setButtonRole(btnChord, Fanfare::ButtonRole::Primary);

        importBtn.setButtonText(TR_ID("button:75b9b41e", "Import text..."));
        Fanfare::setButtonRole(importBtn, Fanfare::ButtonRole::Standard);
        importBtn.onClick = [this] { importFilePrompt(); };
        addAndMakeVisible(importBtn);

        attachPdfBtn.setButtonText(TR_ID("button:486e8b1c", "+ PDF"));
        attachPdfBtn.setTooltip(TR_ID("tooltip:2dbd5738", "Attach a PDF chart / lead sheet to this tab (per-song)"));
        Fanfare::setButtonRole(attachPdfBtn, Fanfare::ButtonRole::Standard);
        attachPdfBtn.onClick = [this] { attachPdfPrompt(); };
        addAndMakeVisible(attachPdfBtn);

        pdfViewer.onPageChanged = [this](int cur, int total) {
            if (activeTab >= 0 && activeTab < (int)tabs.size() && total > 0
                && tabs[activeTab].pdfPage != cur) {
                tabs[activeTab].pdfPage = cur;
                engine.setNotes(tabs);
            }
            pdfPageLabel.setText(total > 0 ? "Pg " + juce::String(cur + 1) + "/" + juce::String(total) : "PDF",
                                 juce::dontSendNotification);
            updatePdfZoomAvailability(showingChart);
        };
        addChildComponent(pdfViewer);

        pdfPrevBtn.setButtonText("<");
        pdfPrevBtn.setTooltip(TR_ID("tooltip:4def9677", "Previous PDF page"));
        pdfPrevBtn.onClick = [this] { prevPdfPage(); };
        addChildComponent(pdfPrevBtn);

        pdfPageLabel.setText(TR_ID("label:3d871bce", "Pg 1/1"), juce::dontSendNotification);
        pdfPageLabel.setJustificationType(juce::Justification::centred);
        pdfPageLabel.setFont(BoutiqueLookAndFeel::monoFont(11.5f));
        addChildComponent(pdfPageLabel);

        pdfNextBtn.setButtonText(">");
        pdfNextBtn.setTooltip(TR_ID("tooltip:2d1bc362", "Next PDF page"));
        pdfNextBtn.onClick = [this] { nextPdfPage(); };
        addChildComponent(pdfNextBtn);

        pdfMidiPrevBtn.setButtonText(TR_ID("button:f61edef4", "MIDI <"));
        configurePageMidiButton(pdfMidiPrevBtn, SetupMidiTriggers::kPdfPrevPageKey, "PDF Previous Page");
        addChildComponent(pdfMidiPrevBtn);

        pdfMidiNextBtn.setButtonText(TR_ID("button:fdf2aa2a", "MIDI >"));
        configurePageMidiButton(pdfMidiNextBtn, SetupMidiTriggers::kPdfNextPageKey, "PDF Next Page");
        addChildComponent(pdfMidiNextBtn);

        pdfNightBtn.setButtonText(TR_ID("button:76dfad7f", "Night"));
        pdfNightBtn.setTooltip(TR_ID("tooltip:3ef9b105", "Invert PDF chart colors for dark stages"));
        pdfNightBtn.setClickingTogglesState(true);
        Fanfare::setButtonRole(pdfNightBtn, Fanfare::ButtonRole::Standard);
        pdfNightBtn.onClick = [this] {
            const bool night = pdfNightBtn.getToggleState();
            pdfViewer.setNightMode(night);
            Fanfare::setButtonRole(pdfNightBtn, night ? Fanfare::ButtonRole::Primary : Fanfare::ButtonRole::Standard);
            pdfNightBtn.repaint();
        };
        addChildComponent(pdfNightBtn);

        pdfDetachBtn.setButtonText(TR_ID("button:db5eed04", "Detach PDF"));
        pdfDetachBtn.setTooltip(TR_ID("tooltip:32179d90", "Detach PDF and return to text notes for this tab"));
        pdfDetachBtn.onClick = [this] {
            if (activeTab >= 0 && activeTab < (int)tabs.size()) {
                tabs[activeTab].pdfPath.clear();
                tabs[activeTab].pdfPage = 0;
                engine.setNotes(tabs);
                loadActiveTabContent();
            }
        };
        addChildComponent(pdfDetachBtn);

        addTabBtn.setButtonText(TR_ID("button:e9878ee5", "+ Tab"));
        Fanfare::setButtonRole(addTabBtn, Fanfare::ButtonRole::Standard);
        addTabBtn.onClick = [this] { addNewTabPrompt(); };
        addAndMakeVisible(addTabBtn);

        manageTabsBtn.setButtonText(TR_ID("button:34fc607f", "Tab actions"));
        Fanfare::setButtonRole(manageTabsBtn, Fanfare::ButtonRole::Standard);
        manageTabsBtn.onClick = [this] { showTabManagementMenu(); };
        addAndMakeVisible(manageTabsBtn);

        // Configure Live Stage Viewer
        liveViewer = std::make_unique<StageLiveNotesViewer>(engine);
        liveViewport.setViewedComponent(liveViewer.get(), false);
        liveViewport.setScrollBarsShown(true, false);
        addAndMakeVisible(liveViewport);

        // Configure Main Text Editor
        textEditor.setMultiLine(true);
        textEditor.setReturnKeyStartsNewLine(true);
        textEditor.setTabKeyUsedAsCharacter(true);
        textEditor.setScrollbarsShown(true);
        textEditor.addListener(this);
        textEditor.setColour(juce::TextEditor::backgroundColourId, ThemeManager::get(Theme::Role::sunken));
        textEditor.setColour(juce::TextEditor::textColourId, ThemeManager::get(Theme::Role::text));
        textEditor.setColour(juce::TextEditor::outlineColourId, ThemeManager::get(Theme::Role::border));
        textEditor.setColour(juce::TextEditor::focusedOutlineColourId, ThemeManager::get(Theme::Role::accent));
        textEditor.setColour(juce::TextEditor::highlightColourId, ThemeManager::get(Theme::Role::accent).withAlpha(0.30f));
        addChildComponent(textEditor);

        loadFromEngine();
        updateLiveEditModeState();

        juce::Component::SafePointer<GigNotepadComponent> safeInit(this);
        engine.addNotesListener(this, [safeInit] {
            if (safeInit != nullptr)
                safeInit->loadFromEngine();
        });
        lookAndFeelChanged();
    }

    void lookAndFeelChanged() override {
        const auto& t = ThemeManager::getInstance().active();
        tabBar.setColour(juce::TabbedButtonBar::tabTextColourId, t.textDim);
        tabBar.setColour(juce::TabbedButtonBar::frontTextColourId, t.text);
        tabBar.setColour(juce::TabbedButtonBar::frontOutlineColourId, t.accent);
        for (int i = 0; i < tabBar.getNumTabs(); ++i)
            tabBar.setTabBackgroundColour(i, t.raised);
        fontSizeLabel.setColour(juce::Label::textColourId, t.textDim);
        textEditor.setColour(juce::TextEditor::backgroundColourId, t.dark ? t.sunken : t.raised);
        textEditor.setColour(juce::TextEditor::textColourId, t.text);
        textEditor.setColour(juce::TextEditor::outlineColourId, t.dark ? t.border : t.borderStrong);
        textEditor.setColour(juce::TextEditor::focusedOutlineColourId, t.accent);
        textEditor.setColour(juce::TextEditor::highlightColourId, t.accent.withAlpha(0.30f));
        textEditor.applyColourToAllText(t.text, true);
        if (liveViewer) liveViewer->repaint();
    }

    void insertFormatTag(const juce::String& tag) {
        auto sel = textEditor.getHighlightedText();
        juce::String openTag = "[" + tag + "]";
        juce::String closeTag = "[/" + tag + "]";
        juce::String def = sel.isNotEmpty() ? sel : "text";

        if (tag == "bold") {
            openTag = "**";
            closeTag = "**";
            if (sel.isEmpty()) def = "bold text";
        } else if (tag == "chord") {
            openTag = "[";
            closeTag = "]";
            if (sel.isEmpty()) def = "C#m7";
        }

        auto fullText = openTag + def + closeTag;
        textEditor.insertTextAtCaret(fullText);
        saveCurrentTabContent();
        if (liveViewer) liveViewer->setContent(textEditor.getText());
    }

    void updateLiveEditModeState() {
        bool isLive = liveModeBtn.getToggleState();
        liveModeBtn.setButtonText(isLive ? TR_ID("chrome:edit", "Edit") : "Done");
        Fanfare::setButtonRole(liveModeBtn, isLive ? Fanfare::ButtonRole::Primary : Fanfare::ButtonRole::Foh);
        liveModeBtn.repaint();

        if (isLive && liveViewer) {
            saveCurrentTabContent();
            liveViewer->setContent(textEditor.getText());
        }

        updatePdfVisibility();
    }

    ~GigNotepadComponent() override {
        cancelMidiLearn();
        engine.removeNotesListener(this);
    }

    void cancelPendingControls() {
        backingTransport.invalidateTrackPicker();
        cancelMidiLearn();
    }

    void cancelMidiLearn() {
        backingTransport.cancelMidiLearn();
        auto& learn = Fanfare::MidiLearnBus::getInstance();
        learn.disarmIfOwner(&pdfMidiPrevBtn);
        learn.disarmIfOwner(&pdfMidiNextBtn);
    }

    void loadFromEngine() {
        backingTransport.invalidateTrackPicker();
        tabs = engine.getNotes();
        if (tabs.empty()) {
            tabs.push_back({ "Chords", "" });
            tabs.push_back({ "Lyrics", "" });
            tabs.push_back({ "Notes", "" });
            engine.setNotes(tabs);
        }
        activeTab = juce::jlimit(0, (int)tabs.size() - 1, engine.getActiveNoteTabIndex());
        fontTypeBtn.setButtonText(engine.getNoteIsMonospace() ? "MONO" : "SANS");

        rebuildTabButtons();
        loadActiveTabContent();
    }

    void saveCurrentTabContent() {
        if (activeTab >= 0 && activeTab < (int)tabs.size()) {
            tabs[activeTab].content = textEditor.getText();
            engine.setNotes(tabs);
            engine.setActiveNoteTabIndex(activeTab);
        }
    }

    void textEditorTextChanged(juce::TextEditor&) override {
        if (activeTab >= 0 && activeTab < (int)tabs.size()) {
            tabs[activeTab].content = textEditor.getText();
            engine.setNotes(tabs);
        }
    }

    void zoomContent(bool zoomIn) {
#if JUCE_MAC || JUCE_WINDOWS
        if (pdfViewer.isVisible()) {
            pdfViewer.zoomBy(zoomIn ? 1.25f : 0.8f);
            return;
        }
#endif
        changeFontSize(zoomIn ? 2.0f : -2.0f);
    }

    void changeFontSize(float delta) {
        float sz = juce::jlimit(12.0f, 48.0f, engine.getNoteFontSize() + delta);
        engine.setNoteFontSize(sz);
        applyEditorFont();
    }

    void applyEditorFont() {
        float sz = engine.getNoteFontSize();
        if (sz < 12.0f) sz = 20.0f;
        fontSizeLabel.setText(pdfViewer.isVisible() ? "PDF" : juce::String((int)sz) + " pt",
                              juce::dontSendNotification);

        juce::Font f = engine.getNoteIsMonospace()
            ? juce::Font(juce::FontOptions().withName(juce::Font::getDefaultMonospacedFontName()).withHeight(sz))
            : juce::Font(juce::FontOptions(sz));

        textEditor.setFont(f);
        if (liveViewer) {
            liveViewer->setFontSize(sz);
            liveViewer->setMonospace(engine.getNoteIsMonospace());
        }
    }

    void selectTab(int index) {
        if (updatingTabs || index == activeTab || !juce::isPositiveAndBelow(index, (int)tabs.size()))
            return;

        saveCurrentTabContent();
        activeTab = index;
        engine.setActiveNoteTabIndex(activeTab);
        loadActiveTabContent();
    }

    void loadActiveTabContent() {
        ++attachmentContext;
        if (activeTab >= 0 && activeTab < (int)tabs.size()) {
            const bool hasPdf = tabs[activeTab].pdfPath.isNotEmpty();
            showingChart = hasPdf;
            textEditor.setText(tabs[activeTab].content, false);
            if (liveViewer) liveViewer->setContent(tabs[activeTab].content);
            if (hasPdf) {
                pdfViewer.loadPdf(juce::File(tabs[activeTab].pdfPath), tabs[activeTab].pdfPage);
                int cnt = pdfViewer.getPageCount();
                pdfPageLabel.setText(cnt > 0 ? ("Pg " + juce::String(pdfViewer.getCurrentPage() + 1) + "/" + juce::String(cnt)) : "PDF",
                                     juce::dontSendNotification);
            } else {
                pdfViewer.clear();
            }
            updatePdfVisibility();
        }
    }

    void nextPdfPage() { if (showingChart) pdfViewer.nextPage(); }
    void prevPdfPage() { if (showingChart) pdfViewer.prevPage(); }
    void seekBackingTrack(const juce::String& action) { backingTransport.seek(action); }

    void updatePdfVisibility() {
        const juce::String path = activeTab >= 0 && activeTab < (int)tabs.size()
            ? tabs[activeTab].pdfPath : juce::String();
        const bool attached = path.isNotEmpty();
        const bool missing = attached && !juce::File(path).existsAsFile();
        const bool showPdf = attached && showingChart;
        chartViewBtn.setVisible(attached);
        chartViewBtn.setButtonText(showPdf ? "Show notes" : "Show chart");
        attachPdfBtn.setButtonText(missing ? "Find PDF" : attached ? "Replace PDF" : "+ PDF");
        attachPdfBtn.setTooltip(missing ? "Locate the chart file that moved"
                                        : attached ? "Replace this tab's PDF chart"
                                                   : "Attach a PDF chart to this song tab");

        const bool editing = !showPdf && !liveModeBtn.getToggleState();
#if JUCE_MAC || JUCE_WINDOWS
        zoomOutBtn.setButtonText(showPdf ? "-" : "A-");
        zoomInBtn.setButtonText(showPdf ? "+" : "A+");
        zoomOutBtn.setTooltip(showPdf ? "Zoom out of the PDF chart" : "Decrease text size");
        zoomInBtn.setTooltip(showPdf ? "Zoom in on the PDF chart" : "Increase text size");
        fontTypeBtn.setButtonText(showPdf ? "Fit page" : engine.getNoteIsMonospace() ? TR_ID("note:mono", "Mono") : "Sans");
        fontTypeBtn.setTooltip(showPdf ? "Fit the PDF page to the window" : "Toggle monospace text");
#else
        zoomOutBtn.setVisible(!showPdf);
        zoomInBtn.setVisible(!showPdf);
        fontSizeLabel.setVisible(!showPdf);
        fontTypeBtn.setVisible(!showPdf);
#endif
        updatePdfZoomAvailability(showPdf);
        liveModeBtn.setVisible(!showPdf);
        importBtn.setVisible(editing);
        for (auto* button : { &btnBold, &btnBlue, &btnGreen, &btnYellow, &btnWhite, &btnRed, &btnChord })
            button->setVisible(editing);

        pdfViewer.setVisible(showPdf);
        for (auto* button : std::array<juce::Button*, 6>{ &pdfPrevBtn, &pdfNextBtn, &pdfMidiPrevBtn, &pdfMidiNextBtn, &pdfNightBtn, &pdfDetachBtn })
            button->setVisible(showPdf);
        pdfPageLabel.setVisible(showPdf);
        liveViewport.setVisible(!showPdf && !editing);
        textEditor.setVisible(editing);
        applyEditorFont();
        resized();
    }

    void updatePdfZoomAvailability(bool chartVisible) {
        const bool enabled = !chartVisible || pdfViewer.getPageCount() > 0;
        zoomOutBtn.setEnabled(enabled);
        zoomInBtn.setEnabled(enabled);
        fontTypeBtn.setEnabled(enabled);
    }

    void attachPdfPrompt() {
        if (activeTab < 0 || activeTab >= (int)tabs.size())
            return;

        const int targetTab = activeTab;
        const auto context = ++attachmentContext;
        const auto path = tabs[targetTab].pdfPath;
        const auto currentFile = path.isNotEmpty() ? juce::File(path) : juce::File{};
        const bool relocating = path.isNotEmpty() && !currentFile.existsAsFile();
        const auto initial = currentFile.existsAsFile()
            ? currentFile : juce::File::getSpecialLocation(juce::File::userDocumentsDirectory);
        fileChooser = std::make_unique<juce::FileChooser>(
            "Select PDF Chart / Lead Sheet", initial, "*.pdf", true, false, this);
        juce::Component::SafePointer<GigNotepadComponent> safeThis(this);
        auto* topLevelWindow = dynamic_cast<juce::TopLevelWindow*>(getTopLevelComponent());
        juce::Component::SafePointer<juce::TopLevelWindow> window(
            topLevelWindow != nullptr && topLevelWindow->isVisible() ? topLevelWindow : nullptr);
        fileChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [safeThis, window, targetTab, context, relocating](const juce::FileChooser& fc) {
                // The native panel can leave the floating Notepad behind the mixer.
                // Restore it after the panel has finished dismissing.
                if (window != nullptr)
                    juce::MessageManager::callAsync([window] {
                        if (window != nullptr) {
                            window->setVisible(true);
                            window->toFront(true);
                        }
                    });
                if (safeThis == nullptr || safeThis->attachmentContext != context
                    || safeThis->activeTab != targetTab || targetTab >= (int)safeThis->tabs.size())
                    return;
                auto f = fc.getResult();
                if (!f.existsAsFile())
                    return;
                auto accept = [safeThis, targetTab, context, relocating, f](bool readable) {
                    if (safeThis == nullptr || safeThis->attachmentContext != context
                        || safeThis->activeTab != targetTab || targetTab >= (int)safeThis->tabs.size())
                        return;
                    if (!readable) {
                        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                            "Could not open chart", "Choose a readable PDF with no password.");
                        return;
                    }
                    auto& tab = safeThis->tabs[targetTab];
                    tab.pdfPath = f.getFullPathName();
                    if (!relocating)
                        tab.pdfPage = 0;
                    safeThis->engine.setNotes(safeThis->tabs);
                    safeThis->loadActiveTabContent();
                };
#if JUCE_WINDOWS
                PdfChartViewer::validatePdf(f, std::move(accept));
#elif JUCE_MAC
                accept(PdfChartViewer::canOpen(f));
#else
                // Linux Phase 1: no embedded viewer to validate against - do a
                // real existence/extension check instead of fake-accepting.
                accept(f.existsAsFile() && f.hasFileExtension("pdf"));
#endif
            });
    }

    static void configurePageMidiButton(Mp3ContextButton& button, const char* key,
                                        const juce::String& label) {
        const auto tooltip = "Learn a CC button or MIDI note for " + label;
        button.setTooltip(Fanfare::notepadMidiTooltip(key, tooltip));
        button.onClick = [&button, key, label, tooltip] {
            Fanfare::learnNotepadMidi(button, key, label, tooltip);
        };
        button.onRightClick = [&button, key, label, tooltip] {
            Fanfare::showNotepadMidiMenu(button, key, label, tooltip);
        };
    }

    void rebuildTabButtons() {
        juce::ScopedValueSetter<bool> rebuilding(updatingTabs, true);
        tabBar.clearTabs();
        for (const auto& tab : tabs) {
            const auto title = tab.title.isEmpty() ? juce::String("Untitled") : tab.title;
            tabBar.addTab(title, ThemeManager::get(Theme::Role::raised), -1);
        }
        tabBar.setCurrentTabIndex(activeTab, false);
    }

    void addNewTabPrompt() {
        auto* alert = new juce::AlertWindow("New Tab", "Enter a title for this note tab:", juce::MessageBoxIconType::QuestionIcon);
        alert->addTextEditor("tabName", "Tab " + juce::String(tabs.size() + 1));
        alert->addButton("Add", 1, juce::KeyPress(juce::KeyPress::returnKey));
        alert->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));

        juce::Component::SafePointer<GigNotepadComponent> safeThis(this);
        alert->enterModalState(true, juce::ModalCallbackFunction::create([safeThis, alert](int result) {
            std::unique_ptr<juce::AlertWindow> windowDeleter(alert);
            if (safeThis == nullptr) return;
            if (result == 1) {
                juce::String name = alert->getTextEditorContents("tabName").trim();
                if (name.isNotEmpty()) {
                    safeThis->saveCurrentTabContent();
                    safeThis->tabs.push_back({ name, "" });
                    safeThis->activeTab = (int)safeThis->tabs.size() - 1;
                    safeThis->engine.setNotes(safeThis->tabs);
                    safeThis->engine.setActiveNoteTabIndex(safeThis->activeTab);
                    safeThis->rebuildTabButtons();
                    safeThis->loadActiveTabContent();
                }
            }
        }));
    }

    void showTabManagementMenu() {
        juce::PopupMenu menu;
        menu.addItem(1, TR_ID("menu:aef4dd76", "Rename Current Tab (") + (activeTab < (int)tabs.size() ? tabs[activeTab].title : "") + ")");
        if (tabs.size() > 1) {
            menu.addItem(2, TR_ID("menu:53fc7423", "Delete Current Tab"));
        }
        menu.addSeparator();
        menu.addItem(3, TR_ID("menu:0e99fb33", "Clear Text Note"), !showingChart);

        juce::Component::SafePointer<GigNotepadComponent> safeThis(this);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&manageTabsBtn), [safeThis](int result) {
            if (safeThis == nullptr) return;
            if (result == 1) {
                safeThis->renameCurrentTabPrompt();
            } else if (result == 2) {
                safeThis->deleteCurrentTab();
            } else if (result == 3) {
                safeThis->textEditor.clear();
                safeThis->saveCurrentTabContent();
                if (safeThis->liveViewer) safeThis->liveViewer->setContent("");
            }
        });
    }

    void renameCurrentTabPrompt() {
        if (activeTab < 0 || activeTab >= (int)tabs.size()) return;
        auto* alert = new juce::AlertWindow("Rename Tab", "Enter new tab title:", juce::MessageBoxIconType::QuestionIcon);
        alert->addTextEditor("tabName", tabs[activeTab].title);
        alert->addButton("Save", 1, juce::KeyPress(juce::KeyPress::returnKey));
        alert->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));

        juce::Component::SafePointer<GigNotepadComponent> safeThis(this);
        alert->enterModalState(true, juce::ModalCallbackFunction::create([safeThis, alert](int result) {
            std::unique_ptr<juce::AlertWindow> windowDeleter(alert);
            if (safeThis == nullptr) return;
            if (result == 1 && safeThis->activeTab >= 0 && safeThis->activeTab < (int)safeThis->tabs.size()) {
                juce::String name = alert->getTextEditorContents("tabName").trim();
                if (name.isNotEmpty()) {
                    safeThis->tabs[safeThis->activeTab].title = name;
                    safeThis->engine.setNotes(safeThis->tabs);
                    safeThis->rebuildTabButtons();
                }
            }
        }));
    }

    void deleteCurrentTab() {
        if (tabs.size() <= 1 || activeTab < 0 || activeTab >= (int)tabs.size()) return;
        tabs.erase(tabs.begin() + activeTab);
        activeTab = juce::jlimit(0, (int)tabs.size() - 1, activeTab);
        engine.setNotes(tabs);
        engine.setActiveNoteTabIndex(activeTab);
        rebuildTabButtons();
        loadActiveTabContent();
    }

    void importFilePrompt() {
        fileChooser = std::make_unique<juce::FileChooser>(
            "Import Song Notes / Chords (.md, .txt, .html)",
            juce::File::getSpecialLocation(juce::File::userDocumentsDirectory),
            "*.md;*.markdown;*.txt;*.html;*.htm"
        );

        auto folderChooserFlags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
        juce::Component::SafePointer<GigNotepadComponent> safeThis(this);
        const auto context = attachmentContext;
        fileChooser->launchAsync(folderChooserFlags, [safeThis, context](const juce::FileChooser& chooser) {
            if (safeThis == nullptr || safeThis->attachmentContext != context) return;
            auto file = chooser.getResult();
            if (file.existsAsFile()) {
                juce::String rawText = file.loadFileAsString();
                juce::String ext = file.getFileExtension().toLowerCase();

                juce::String parsedText = rawText;
                if (ext == ".html" || ext == ".htm") {
                    parsedText = safeThis->parseHtmlToStageFormat(rawText);
                }

                if (safeThis->textEditor.getText().trim().isEmpty()) {
                    safeThis->textEditor.setText(parsedText, false);
                    safeThis->saveCurrentTabContent();
                    if (safeThis->liveViewer) safeThis->liveViewer->setContent(parsedText);
                } else {
                    auto* alert = new juce::AlertWindow("Import Note", "How would you like to import '" + file.getFileName() + "'?", juce::MessageBoxIconType::QuestionIcon);
                    alert->addButton("Replace Tab", 1);
                    alert->addButton("New Tab", 2);
                    alert->addButton("Cancel", 0);

                    alert->enterModalState(true, juce::ModalCallbackFunction::create([safeThis, alert, parsedText, file, context](int res) {
                        std::unique_ptr<juce::AlertWindow> windowDeleter(alert);
                        if (safeThis == nullptr || safeThis->attachmentContext != context) return;
                        if (res == 1) {
                            safeThis->textEditor.setText(parsedText, false);
                            safeThis->saveCurrentTabContent();
                            if (safeThis->liveViewer) safeThis->liveViewer->setContent(parsedText);
                        } else if (res == 2) {
                            safeThis->saveCurrentTabContent();
                            juce::String tabName = file.getFileNameWithoutExtension();
                            safeThis->tabs.push_back({ tabName, parsedText });
                            safeThis->activeTab = (int)safeThis->tabs.size() - 1;
                            safeThis->engine.setNotes(safeThis->tabs);
                            safeThis->engine.setActiveNoteTabIndex(safeThis->activeTab);
                            safeThis->rebuildTabButtons();
                            safeThis->loadActiveTabContent();
                        }
                    }));
                }
            }
        });
    }

    static juce::String parseHtmlToStageFormat(const juce::String& html) {
        juce::String text = html;

        while (true) {
            int s = text.indexOfIgnoreCase(0, "<script");
            if (s < 0) break;
            int e = text.indexOfIgnoreCase(s, "</script>");
            if (e < 0) break;
            text = text.substring(0, s) + text.substring(e + 9);
        }
        while (true) {
            int s = text.indexOfIgnoreCase(0, "<style");
            if (s < 0) break;
            int e = text.indexOfIgnoreCase(s, "</style>");
            if (e < 0) break;
            text = text.substring(0, s) + text.substring(e + 8);
        }

        for (int h = 1; h <= 6; ++h) {
            juce::String openTag = "<h" + juce::String(h);
            juce::String closeTag = "</h" + juce::String(h) + ">";
            juce::String hash = juce::String::repeatedString("#", h) + " ";

            while (true) {
                int s = text.indexOfIgnoreCase(0, openTag);
                if (s < 0) break;
                int closeTagStart = text.indexOf(s, ">");
                if (closeTagStart < 0) break;
                int e = text.indexOfIgnoreCase(closeTagStart, closeTag);
                if (e < 0) break;

                juce::String headerContent = text.substring(closeTagStart + 1, e);
                text = text.substring(0, s) + "\n\n" + hash + headerContent + "\n" + text.substring(e + closeTag.length());
            }
        }

        text = text.replace("<br>", "\n", true);
        text = text.replace("<br/>", "\n", true);
        text = text.replace("<br />", "\n", true);
        text = text.replace("</p>", "\n\n", true);
        text = text.replace("</div>", "\n", true);
        text = text.replace("</tr>", "\n", true);
        text = text.replace("<li>", "\n- ", true);
        text = text.replace("</li>", "", true);

        text = text.replace("<b>", "**", true);
        text = text.replace("</b>", "**", true);
        text = text.replace("<strong>", "**", true);
        text = text.replace("</strong>", "**", true);
        text = text.replace("<i>", "*", true);
        text = text.replace("</i>", "*", true);
        text = text.replace("<em>", "*", true);
        text = text.replace("</em>", "*", true);
        text = text.replace("<code>", "`", true);
        text = text.replace("</code>", "`", true);

        while (true) {
            int open = text.indexOf(0, "<");
            if (open < 0) break;
            int close = text.indexOf(open, ">");
            if (close < 0) break;
            text = text.substring(0, open) + text.substring(close + 1);
        }

        text = text.replace("&nbsp;", " ");
        text = text.replace("&amp;", "&");
        text = text.replace("&lt;", "<");
        text = text.replace("&gt;", ">");
        text = text.replace("&quot;", "\"");
        text = text.replace("&#39;", "'");
        text = text.replace("&apos;", "'");

        while (text.contains("\n\n\n")) {
            text = text.replace("\n\n\n", "\n\n");
        }

        return text.trim();
    }

    void paint(juce::Graphics& g) override {
        g.fillAll(ThemeManager::get(Theme::Role::panel));
        g.setColour(ThemeManager::get(Theme::Role::sunken));
        g.fillRect(0, 0, getWidth(), 40);

        g.setColour(ThemeManager::get(Theme::Role::border));
        g.drawRect(getLocalBounds(), 1);

        g.setColour(ThemeManager::get(Theme::Role::hairline));
        g.drawLine(0.0f, 40.0f, (float)getWidth(), 40.0f, 1.0f);
    }

    void resized() override {
        auto area = getLocalBounds().reduced(10);

        auto tabsRow = area.removeFromTop(30);
        manageTabsBtn.setBounds(tabsRow.removeFromRight(94).reduced(2, 2));
        addTabBtn.setBounds(tabsRow.removeFromRight(58).reduced(2, 2));
        tabBar.setBounds(tabsRow);
        area.removeFromTop(8);

        auto toolbar = area.removeFromTop(28);
        helpBtn.setBounds(toolbar.removeFromRight(36).reduced(2, 1));
        attachPdfBtn.setBounds(toolbar.removeFromRight(86).reduced(2, 1));
        if (chartViewBtn.isVisible())
            chartViewBtn.setBounds(toolbar.removeFromRight(76).reduced(2, 1));
        if (liveModeBtn.isVisible())
            liveModeBtn.setBounds(toolbar.removeFromLeft(57).reduced(2, 1));
        if (zoomOutBtn.isVisible()) {
            zoomOutBtn.setBounds(toolbar.removeFromLeft(24).reduced(1, 1));
            fontSizeLabel.setBounds(toolbar.removeFromLeft(29));
            zoomInBtn.setBounds(toolbar.removeFromLeft(24).reduced(1, 1));
            fontTypeBtn.setBounds(toolbar.removeFromLeft(49).reduced(2, 1));
        }

        area.removeFromTop(6);
        if (importBtn.isVisible()) {
            auto formatRow = area.removeFromTop(25);
            importBtn.setBounds(formatRow.removeFromRight(86).reduced(2, 0));
            const std::array<juce::TextButton*, 7> buttons {
                &btnBold, &btnBlue, &btnGreen, &btnYellow, &btnWhite, &btnRed, &btnChord
            };
            const int buttonWidth = juce::jmin(56, formatRow.getWidth() / (int)buttons.size());
            for (auto* button : buttons)
                button->setBounds(formatRow.removeFromLeft(buttonWidth).reduced(1, 0));
            area.removeFromTop(4);
        }

        if (backingTransport.isVisible()) {
            backingTransport.setBounds(area.removeFromBottom(28));
            area.removeFromBottom(6);
        }
        liveViewport.setBounds(area);
        if (liveViewer) {
            liveViewer->setSize(juce::jmax(200, area.getWidth() - 16), liveViewer->getHeight());
            liveViewer->updateContentHeight();
        }
        textEditor.setBounds(area);

        if (pdfViewer.isVisible()) {
            auto pdfBar = area.removeFromTop(26);
            pdfPrevBtn.setBounds(pdfBar.removeFromLeft(34).reduced(1, 0));
            pdfPageLabel.setBounds(pdfBar.removeFromLeft(66));
            pdfNextBtn.setBounds(pdfBar.removeFromLeft(34).reduced(1, 0));
            pdfBar.removeFromLeft(10);
            pdfMidiPrevBtn.setBounds(pdfBar.removeFromLeft(66).reduced(1, 0));
            pdfMidiNextBtn.setBounds(pdfBar.removeFromLeft(66).reduced(1, 0));
            pdfDetachBtn.setBounds(pdfBar.removeFromRight(87).reduced(1, 0));
            pdfNightBtn.setBounds(pdfBar.removeFromRight(58).reduced(1, 0));
            area.removeFromTop(4);
            pdfViewer.setBounds(area);
        }
    }

private:
    FanfareEngine& engine;
    Fanfare::GigBackingTransport backingTransport;
    std::vector<Fanfare::NoteTab> tabs;
    int activeTab = 0;
    std::uint64_t attachmentContext = 0;

    class SongTabBar final : public juce::TabbedButtonBar {
    public:
        SongTabBar() : juce::TabbedButtonBar(juce::TabbedButtonBar::TabsAtTop) {}
        std::function<void(int)> onSelect;

        void currentTabChanged(int index, const juce::String&) override {
            if (onSelect)
                onSelect(index);
        }
    };

    SongTabBar tabBar;
    bool updatingTabs = false;
    bool showingChart = false;
    juce::TextButton chartViewBtn;
    juce::TextButton liveModeBtn;
    juce::TextButton zoomOutBtn;
    juce::TextButton zoomInBtn;
    juce::Label fontSizeLabel;
    juce::TextButton fontTypeBtn;
    juce::TextButton importBtn;
    juce::TextButton attachPdfBtn;
    juce::TextButton addTabBtn;
    juce::TextButton manageTabsBtn;
    juce::TextButton helpBtn{"Help"};

    juce::TextButton btnBold;
    juce::TextButton btnBlue;
    juce::TextButton btnGreen;
    juce::TextButton btnYellow;
    juce::TextButton btnWhite;
    juce::TextButton btnRed;
    juce::TextButton btnChord;

    juce::Viewport liveViewport;
    std::unique_ptr<StageLiveNotesViewer> liveViewer;
    juce::TextEditor textEditor;

    PdfChartViewer pdfViewer;
    juce::TextButton pdfPrevBtn, pdfNextBtn, pdfNightBtn, pdfDetachBtn;
    Mp3ContextButton pdfMidiPrevBtn, pdfMidiNextBtn;
    juce::Label pdfPageLabel;

    std::unique_ptr<juce::FileChooser> fileChooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(GigNotepadComponent)
};
