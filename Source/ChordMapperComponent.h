#pragma once

#include <JuceHeader.h>
#include "I18n.h"
#include <algorithm>
#include <vector>

#include "BoutiqueLookAndFeel.h"
#include "ButtonRoles.h"
#include "OctaveHarmonizer.h"
#include "ThemeManager.h"
#include "FanfareThumbsBinaryData.h"

namespace Fanfare {

// Interactive 4-octave visual piano used inside ChordMapperComponent.
// - In "Pick Trigger" mode (default), clicking a key selects that trigger key.
// - In "Edit Output Notes" mode (or Shift+Click), clicking toggles notes in the
//   selected trigger key's output chord.
// - Highlights:
//     * Mapped trigger keys: subtle indicator dot on bottom of key
//     * Selected trigger key: amber/accent outline + fill
//     * Output chord notes for selected trigger: teal/FOH highlight
//     * Live physical keys currently held: bright highlight
class ChordMapperKeyboard : public juce::Component {
public:
    static constexpr int kStartNote = 36; // C2
    static constexpr int kEndNote   = 84; // C6 (4 octaves + top C)

    std::function<void(int midiNote, bool isShiftHeld)> onKeyClicked;

    void setSelectedTrigger(int note) { selectedTrigger = note; repaint(); }
    void setMappedTriggers(const std::vector<int>& notes) { mappedTriggers = notes; repaint(); }
    void setChordNotes(const std::vector<int>& notes) { chordNotes = notes; repaint(); }
    void setLiveHeldNotes(const std::vector<int>& notes) {
        if (liveHeldNotes != notes) {
            liveHeldNotes = notes;
            repaint();
        }
    }
    void setClickEditsChord(bool editsChord) { clickEditsChord = editsChord; repaint(); }

    static bool isBlackKey(int note) noexcept {
        const int pc = note % 12;
        return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
    }

    void paint(juce::Graphics& g) override {
        const auto bounds = getLocalBounds().toFloat();
        g.setColour(ThemeManager::get(Theme::Role::sunken));
        g.fillRoundedRectangle(bounds, 5.0f);

        auto contains = [](const std::vector<int>& v, int n) {
            return std::find(v.begin(), v.end(), n) != v.end();
        };

        const auto keyRects = computeKeyRects();

        // 1. Draw white keys first
        for (const auto& kr : keyRects) {
            if (kr.black) continue;
            const bool isTrigger = (kr.note == selectedTrigger);
            const bool isChord   = contains(chordNotes, kr.note);
            const bool isHeld    = contains(liveHeldNotes, kr.note);
            const bool isMapped  = contains(mappedTriggers, kr.note);

            juce::Colour fill = juce::Colour(0xFFE7E4DC);
            if (isHeld)         fill = ThemeManager::get(Theme::Role::accent).brighter(0.2f);
            else if (isChord)   fill = ThemeManager::get(Theme::Role::foh).interpolatedWith(juce::Colours::white, 0.35f);
            else if (isTrigger) fill = ThemeManager::get(Theme::Role::accent).interpolatedWith(juce::Colours::white, 0.55f);

            g.setColour(fill);
            g.fillRoundedRectangle(kr.rect.reduced(0.6f, 0.5f), 2.5f);

            g.setColour(isTrigger ? ThemeManager::get(Theme::Role::accent)
                                  : juce::Colour(0xFF2B2E34));
            g.drawRoundedRectangle(kr.rect.reduced(0.6f, 0.5f), 2.5f, isTrigger ? 2.0f : 0.8f);

            // Octave C labels
            if (kr.note % 12 == 0) {
                g.setColour(juce::Colour(0xFF2B2E34));
                g.setFont(juce::FontOptions(10.0f, juce::Font::bold));
                g.drawText(OctaveHarmonizer::noteName(kr.note),
                           kr.rect.withTrimmedTop(kr.rect.getHeight() - 18.0f),
                           juce::Justification::centred);
            }

            // Mapped indicator dot
            if (isMapped) {
                g.setColour(isTrigger ? ThemeManager::get(Theme::Role::accent)
                                      : ThemeManager::get(Theme::Role::iem));
                const float cx = kr.rect.getCentreX();
                const float cy = kr.rect.getBottom() - (kr.note % 12 == 0 ? 22.0f : 10.0f);
                g.fillEllipse(cx - 3.5f, cy - 3.5f, 7.0f, 7.0f);
            }
        }

        // 2. Draw black keys on top
        for (const auto& kr : keyRects) {
            if (!kr.black) continue;
            const bool isTrigger = (kr.note == selectedTrigger);
            const bool isChord   = contains(chordNotes, kr.note);
            const bool isHeld    = contains(liveHeldNotes, kr.note);
            const bool isMapped  = contains(mappedTriggers, kr.note);

            juce::Colour fill = juce::Colour(0xFF21242A);
            if (isHeld)         fill = ThemeManager::get(Theme::Role::accent);
            else if (isChord)   fill = ThemeManager::get(Theme::Role::foh);
            else if (isTrigger) fill = ThemeManager::get(Theme::Role::accent).darker(0.15f);

            g.setColour(fill);
            g.fillRoundedRectangle(kr.rect, 2.5f);

            g.setColour(isTrigger ? ThemeManager::get(Theme::Role::accent).brighter(0.3f)
                                  : juce::Colour(0xFF0E1014));
            g.drawRoundedRectangle(kr.rect, 2.5f, isTrigger ? 1.8f : 0.9f);

            if (isMapped) {
                g.setColour(ThemeManager::get(Theme::Role::iem).brighter(0.25f));
                g.fillEllipse(kr.rect.getCentreX() - 3.0f, kr.rect.getBottom() - 10.0f, 6.0f, 6.0f);
            }
        }
    }

    void mouseDown(const juce::MouseEvent& e) override {
        const auto pos = e.position;
        const auto keyRects = computeKeyRects();
        // Check black keys first since they overlap white keys
        for (const auto& kr : keyRects) {
            if (kr.black && kr.rect.contains(pos)) {
                if (onKeyClicked) onKeyClicked(kr.note, e.mods.isShiftDown() || clickEditsChord);
                return;
            }
        }
        for (const auto& kr : keyRects) {
            if (!kr.black && kr.rect.contains(pos)) {
                if (onKeyClicked) onKeyClicked(kr.note, e.mods.isShiftDown() || clickEditsChord);
                return;
            }
        }
    }

private:
    struct KeyRect {
        int note = 0;
        bool black = false;
        juce::Rectangle<float> rect;
    };

    std::vector<KeyRect> computeKeyRects() const {
        std::vector<KeyRect> out;
        int whiteCount = 0;
        for (int n = kStartNote; n <= kEndNote; ++n)
            if (!isBlackKey(n)) ++whiteCount;
        if (whiteCount == 0) return out;

        const auto area = getLocalBounds().toFloat().reduced(3.0f);
        const float whiteW = area.getWidth() / (float)whiteCount;
        const float blackW = whiteW * 0.62f;
        const float blackH = area.getHeight() * 0.60f;

        int wIdx = 0;
        for (int n = kStartNote; n <= kEndNote; ++n) {
            if (!isBlackKey(n)) {
                const float x = area.getX() + (float)wIdx * whiteW;
                out.push_back({ n, false, { x, area.getY(), whiteW, area.getHeight() } });
                ++wIdx;
            } else {
                const float x = area.getX() + (float)wIdx * whiteW - blackW * 0.5f;
                out.push_back({ n, true, { x, area.getY(), blackW, blackH } });
            }
        }
        return out;
    }

    int selectedTrigger = 48; // C3
    bool clickEditsChord = false;
    std::vector<int> mappedTriggers;
    std::vector<int> chordNotes;
    std::vector<int> liveHeldNotes;
};

// Dedicated guided Chord Trigger editor window.
// Built to be zero-jargon: Step 1 (pick trigger key) -> Step 2 (Record Chord
// by playing your keyboard, or toggle notes on screen).
class ChordMapperComponent : public juce::Component,
                             private juce::Timer {
public:
    ChordMapperComponent(OctaveHarmonizer& harm, const juce::String& stripName,
                         std::function<void()> onChanged = {})
        : harmonizer(harm), stripTitle(stripName), changedCallback(std::move(onChanged)) {
        // Do not silently force-enable the harmonizer just by opening the window.

        // Step-by-step instruction banner
        guideBanner.setFont(juce::FontOptions(13.0f, juce::Font::bold));
        guideBanner.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::text));
        guideBanner.setJustificationType(juce::Justification::centredLeft);
        addAndMakeVisible(guideBanner);

        chordReadout.setFont(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), 12.5f, juce::Font::bold));
        chordReadout.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::foh));
        chordReadout.setJustificationType(juce::Justification::centredLeft);
        addAndMakeVisible(chordReadout);

        legendLabel.setText(TR_ID("label:1f5d4ff5", "Amber = Trigger Key    Teal = Chord Notes Played    Blue Dot = Key Has a Chord"),
                            juce::dontSendNotification);
        legendLabel.setFont(juce::FontOptions(11.0f));
        legendLabel.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::textDim));
        addAndMakeVisible(legendLabel);

        // Interactive keyboard
        keyboard.setSelectedTrigger(selectedTrigger);
        keyboard.onKeyClicked = [this](int note, bool editChordMode) {
            if (editChordMode) {
                toggleNoteInSelectedChord(note);
            } else {
                selectedTrigger = note;
                stopRecording(false);
                refreshView();
            }
        };
        addAndMakeVisible(keyboard);

        // Primary Step 2 action: Record chord from physical keyboard
        recordChordBtn.setButtonText(TR_ID("button:e8cacf87", "RECORD CHORD FROM KEYBOARD"));
        recordChordBtn.setClickingTogglesState(true);
        recordChordBtn.setTooltip(TR_ID("tooltip:2d9a9c21", "Press this, then play the chord you want on your MIDI keyboard and lift your hands."));
        Fanfare::setButtonRole(recordChordBtn, Fanfare::ButtonRole::Primary);
        recordChordBtn.onClick = [this] {
            if (recordChordBtn.getToggleState()) {
                startRecording();
            } else {
                stopRecording(true);
            }
        };
        addAndMakeVisible(recordChordBtn);

        // Toggle between clicking keys to pick Trigger vs clicking keys to toggle Chord notes
        clickModeBtn.setButtonText(TR_ID("button:c3f1a016", "CLICK KEYS: PICK TRIGGER"));
        clickModeBtn.setClickingTogglesState(true);
        clickModeBtn.setTooltip(TR_ID("tooltip:5a891e10", "Switch between clicking keys to pick which key triggers a chord, or clicking keys to add/remove notes in the chord."));
        Fanfare::setButtonRole(clickModeBtn, Fanfare::ButtonRole::Standard);
        clickModeBtn.onClick = [this] {
            const bool editNotes = clickModeBtn.getToggleState();
            keyboard.setClickEditsChord(editNotes);
            clickModeBtn.setButtonText(editNotes ? "CLICK KEYS: EDIT CHORD NOTES"
                                                 : "CLICK KEYS: PICK TRIGGER");
            Fanfare::setButtonRole(clickModeBtn, editNotes ? Fanfare::ButtonRole::Primary
                                                           : Fanfare::ButtonRole::Standard);
            clickModeBtn.repaint();
            updateGuideText();
        };
        addAndMakeVisible(clickModeBtn);

        clearKeyBtn.setButtonText(TR_ID("button:bb048ad7", "CLEAR THIS KEY"));
        Fanfare::setButtonRole(clearKeyBtn, Fanfare::ButtonRole::Standard);
        clearKeyBtn.onClick = [this] {
            harmonizer.clearChordForTrigger(selectedTrigger);
            harmonizer.needsFlush.store(true);
            notifyChanged();
            refreshView();
        };
        addAndMakeVisible(clearKeyBtn);

        clearAllBtn.setButtonText(TR_ID("button:9313118d", "CLEAR ALL"));
        Fanfare::setButtonRole(clearAllBtn, Fanfare::ButtonRole::Danger);
        clearAllBtn.onClick = [this] {
            harmonizer.clearAllChords();
            notifyChanged();
            refreshView();
        };
        addAndMakeVisible(clearAllBtn);

        // Quick-Fill from Scale helper
        quickFillLabel.setText(TR_ID("label:996367e1", "QUICK-FILL 1 OCTAVE:"), juce::dontSendNotification);
        quickFillLabel.setFont(juce::FontOptions("Barlow Condensed", 12.0f, juce::Font::bold));
        quickFillLabel.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::engrave));
        addAndMakeVisible(quickFillLabel);

        for (int r = 0; r < 12; ++r)
            quickRootCombo.addItem(OctaveHarmonizer::rootName(r), r + 1);
        quickRootCombo.setSelectedId(1, juce::dontSendNotification); // C
        addAndMakeVisible(quickRootCombo);

        quickScaleCombo.addItem(TR_ID("menu:905dffc6", "Major Triads (C3-C4)"), 1);
        quickScaleCombo.addItem(TR_ID("menu:e8359f36", "Minor Triads (C3-C4)"), 2);
        quickScaleCombo.addItem(TR_ID("menu:b7fb03c8", "Major 7ths (C3-C4)"), 3);
        quickScaleCombo.addItem(TR_ID("menu:fd76ed5b", "Minor 7ths (C3-C4)"), 4);
        quickScaleCombo.setSelectedId(1, juce::dontSendNotification);
        addAndMakeVisible(quickScaleCombo);

        quickFillBtn.setButtonText(TR_ID("button:9afe9c23", "FILL KEYS"));
        quickFillBtn.setTooltip(TR_ID("tooltip:39aa363b", "Automatically maps diatonic chords across one octave so you only have to tweak exceptions."));
        Fanfare::setButtonRole(quickFillBtn, Fanfare::ButtonRole::Standard);
        quickFillBtn.onClick = [this] {
            const int root = quickRootCombo.getSelectedId() - 1;
            const int choice = quickScaleCombo.getSelectedId();
            const int sType = (choice == 2 || choice == 4) ? OctaveHarmonizer::ScaleNaturalMinor
                                                           : OctaveHarmonizer::ScaleMajor;
            const bool add7th = (choice == 3 || choice == 4);
            harmonizer.populateScaleChords(root, sType, 48, 60, add7th);
            harmonizer.needsFlush.store(true);
            selectedTrigger = 48 + root;
            statusNote = "Filled " + OctaveHarmonizer::rootName(root) + " "
                       + (sType == OctaveHarmonizer::ScaleMajor ? "Major" : "Minor")
                       + (add7th ? " 7th" : " Triad") + " chords across C3-C4.";
            notifyChanged();
            refreshView();
        };
        addAndMakeVisible(quickFillBtn);

        // Import Ripchord (.rpc)
        importRpcBtn.setButtonText(TR_ID("button:c6296af1", "IMPORT RIPCHORD (.rpc)"));
        importRpcBtn.setTooltip(TR_ID("tooltip:931d13d4", "Load any standard Ripchord (.rpc) chord pack file."));
        Fanfare::setButtonRole(importRpcBtn, Fanfare::ButtonRole::Standard);
        importRpcBtn.onClick = [this] { launchRpcImport(); };
        addAndMakeVisible(importRpcBtn);

        // Unmapped keys behavior
        unmappedBtn.setClickingTogglesState(true);
        const bool pass = harmonizer.unmappedPassThrough.load();
        unmappedBtn.setToggleState(pass, juce::dontSendNotification);
        unmappedBtn.setButtonText(pass ? "UNMAPPED KEYS: PLAY NORMALLY" : "UNMAPPED KEYS: SILENT");
        unmappedBtn.setTooltip(TR_ID("tooltip:259aa7a6", "Choose whether keys without a mapped chord play normally or stay silent."));
        Fanfare::setButtonRole(unmappedBtn, pass ? Fanfare::ButtonRole::Primary : Fanfare::ButtonRole::Standard);
        unmappedBtn.onClick = [this] {
            const bool p = unmappedBtn.getToggleState();
            harmonizer.unmappedPassThrough.store(p);
            harmonizer.needsFlush.store(true);
            unmappedBtn.setButtonText(p ? "UNMAPPED KEYS: PLAY NORMALLY" : "UNMAPPED KEYS: SILENT");
            Fanfare::setButtonRole(unmappedBtn, p ? Fanfare::ButtonRole::Primary : Fanfare::ButtonRole::Standard);
            unmappedBtn.repaint();
            notifyChanged();
        };
        addAndMakeVisible(unmappedBtn);

        refreshView();
        setSize(760, 390);
        startTimerHz(30);
    }

    ~ChordMapperComponent() override {
        stopTimer();
    }

    void paint(juce::Graphics& g) override {
        g.fillAll(ThemeManager::get(Theme::Role::panel));

        // Top step-guide card
        const auto bannerBox = juce::Rectangle<float>(12.0f, 10.0f, (float)getWidth() - 24.0f, 54.0f);
        g.setColour(isRecording ? ThemeManager::get(Theme::Role::accent).withAlpha(0.18f)
                                : ThemeManager::get(Theme::Role::sunken));
        g.fillRoundedRectangle(bannerBox, 6.0f);
        if (!isRecording) {
            const juce::Image kHeaderBanner = juce::ImageCache::getFromMemory(
                FanfareThumbsData::header_midi_fx_jpg, FanfareThumbsData::header_midi_fx_jpgSize);
            Fanfare::ModalFrame::paintHeaderBanner(
                g, bannerBox.reduced(1.0f), kHeaderBanner,
                ThemeManager::get(Theme::Role::sunken), 5.0f);
        }
        g.setColour(isRecording ? ThemeManager::get(Theme::Role::accent)
                                : ThemeManager::get(Theme::Role::border));
        g.drawRoundedRectangle(bannerBox, 6.0f, isRecording ? 1.5f : 1.0f);
    }

    void resized() override {
        auto r = getLocalBounds().reduced(12, 10);

        // Banner (54px)
        auto banner = r.removeFromTop(54).reduced(10, 4);
        guideBanner.setBounds(banner.removeFromTop(24));
        chordReadout.setBounds(banner.removeFromTop(22));
        r.removeFromTop(8);

        // Action row 1: Record, Click Mode, Clear Key, Clear All
        auto row1 = r.removeFromTop(30);
        recordChordBtn.setBounds(row1.removeFromLeft(230));
        row1.removeFromLeft(8);
        clickModeBtn.setBounds(row1.removeFromLeft(210));
        row1.removeFromLeft(8);
        clearKeyBtn.setBounds(row1.removeFromLeft(130));
        row1.removeFromLeft(8);
        clearAllBtn.setBounds(row1);
        r.removeFromTop(8);

        // Piano keyboard
        keyboard.setBounds(r.removeFromTop(148));
        r.removeFromTop(4);
        legendLabel.setBounds(r.removeFromTop(18));
        r.removeFromTop(10);

        // Quick-fill row
        auto row2 = r.removeFromTop(28);
        quickFillLabel.setBounds(row2.removeFromLeft(132));
        quickRootCombo.setBounds(row2.removeFromLeft(66));
        row2.removeFromLeft(6);
        quickScaleCombo.setBounds(row2.removeFromLeft(175));
        row2.removeFromLeft(6);
        quickFillBtn.setBounds(row2.removeFromLeft(90));
        row2.removeFromLeft(12);
        importRpcBtn.setBounds(row2);
        r.removeFromTop(10);

        // Bottom row: Unmapped keys behavior
        auto row3 = r.removeFromTop(28);
        unmappedBtn.setBounds(row3.removeFromLeft(250));
    }

private:
    void startRecording() {
        isRecording = true;
        recordedNotes.clear();
        hadNotesDuringRecord = false;
        recordChordBtn.setButtonText(TR_ID("button:f01e06a9", "LISTENING... PLAY CHORD & RELEASE"));
        Fanfare::setButtonRole(recordChordBtn, Fanfare::ButtonRole::Danger);
        recordChordBtn.repaint();
        updateGuideText();
        repaint();
    }

    void stopRecording(bool commitIfAny) {
        if (!isRecording) return;
        isRecording = false;
        recordChordBtn.setToggleState(false, juce::dontSendNotification);
        recordChordBtn.setButtonText("RECORD CHORD FROM KEYBOARD");
        Fanfare::setButtonRole(recordChordBtn, Fanfare::ButtonRole::Primary);
        recordChordBtn.repaint();

        if (commitIfAny && !recordedNotes.empty()) {
            std::sort(recordedNotes.begin(), recordedNotes.end());
            recordedNotes.erase(std::unique(recordedNotes.begin(), recordedNotes.end()), recordedNotes.end());
            harmonizer.setChordForTrigger(selectedTrigger, recordedNotes);
            harmonizer.needsFlush.store(true);
            statusNote = "Saved " + juce::String((int)recordedNotes.size())
                       + " notes to " + OctaveHarmonizer::noteName(selectedTrigger) + ".";
            notifyChanged();
        }
        recordedNotes.clear();
        hadNotesDuringRecord = false;
        refreshView();
        repaint();
    }

    void toggleNoteInSelectedChord(int note) {
        auto notes = harmonizer.getChordForTrigger(selectedTrigger);
        auto it = std::find(notes.begin(), notes.end(), note);
        if (it != notes.end()) {
            notes.erase(it);
        } else if ((int)notes.size() < OctaveHarmonizer::kMaxVoicesPerTrigger) {
            notes.push_back(note);
            std::sort(notes.begin(), notes.end());
        }
        if (notes.empty())
            harmonizer.clearChordForTrigger(selectedTrigger);
        else
            harmonizer.setChordForTrigger(selectedTrigger, notes);
        harmonizer.needsFlush.store(true);
        statusNote.clear();
        notifyChanged();
        refreshView();
    }

    void launchRpcImport() {
        fileChooser = std::make_unique<juce::FileChooser>(
            "Import Ripchord Preset (.rpc)",
            juce::File::getSpecialLocation(juce::File::userDocumentsDirectory),
            "*.rpc;*.xml");
        fileChooser->launchAsync(
            juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [this](const juce::FileChooser& fc) {
                const auto f = fc.getResult();
                if (!f.existsAsFile()) return;
                juce::String presetName;
                int count = 0;
                if (harmonizer.importRipchordXml(f.loadFileAsString(), presetName, count)) {
                    harmonizer.needsFlush.store(true);
                    statusNote = "Imported \"" + presetName + "\" (" + juce::String(count) + " trigger keys).";
                    // Select first mapped trigger key so user immediately sees it
                    for (int n = ChordMapperKeyboard::kStartNote; n <= ChordMapperKeyboard::kEndNote; ++n) {
                        if (harmonizer.hasChordForTrigger(n)) {
                            selectedTrigger = n;
                            break;
                        }
                    }
                    notifyChanged();
                    refreshView();
                } else {
                    statusNote = "Could not read Ripchord chords from " + f.getFileName();
                    updateGuideText();
                }
            });
    }

    void timerCallback() override {
        std::vector<int> held;
        harmonizer.getHeldInputNotes(held);
        keyboard.setLiveHeldNotes(held);

        if (isRecording) {
            if (!held.empty()) {
                hadNotesDuringRecord = true;
                for (int n : held) {
                    if (std::find(recordedNotes.begin(), recordedNotes.end(), n) == recordedNotes.end())
                        recordedNotes.push_back(n);
                }
                std::sort(recordedNotes.begin(), recordedNotes.end());
                keyboard.setChordNotes(recordedNotes);
                updateGuideText();
            } else if (hadNotesDuringRecord) {
                // Player lifted their hands -> auto-save the chord!
                stopRecording(true);
            }
        }
    }

    void refreshView() {
        std::vector<int> mapped;
        for (int n = 0; n < 128; ++n)
            if (harmonizer.hasChordForTrigger(n)) mapped.push_back(n);

        keyboard.setSelectedTrigger(selectedTrigger);
        keyboard.setMappedTriggers(mapped);
        keyboard.setChordNotes(isRecording ? recordedNotes : harmonizer.getChordForTrigger(selectedTrigger));
        updateGuideText();
    }

    void updateGuideText() {
        const auto trigName = OctaveHarmonizer::noteName(selectedTrigger);
        if (isRecording) {
            guideBanner.setText(TR_ID("label:50158ed0", "RECORDING FOR ") + trigName
                                + ": Play the chord on your MIDI keyboard now, then lift your hands to save.",
                                juce::dontSendNotification);
            if (recordedNotes.empty()) {
                chordReadout.setText(TR_ID("label:388e4781", "Waiting for notes..."), juce::dontSendNotification);
            } else {
                juce::StringArray ns;
                for (int n : recordedNotes) ns.add(OctaveHarmonizer::noteName(n));
                chordReadout.setText(TR_ID("label:415e731d", "Captured: ") + ns.joinIntoString(" + "), juce::dontSendNotification);
            }
            return;
        }

        const auto notes = harmonizer.getChordForTrigger(selectedTrigger);
        if (clickModeBtn.getToggleState()) {
            guideBanner.setText(TR_ID("label:3d34d3be", "EDITING CHORD FOR ") + trigName
                                + ": Click piano keys below to add or remove notes in this chord.",
                                juce::dontSendNotification);
        } else if (notes.empty()) {
            guideBanner.setText(TR_ID("label:e5f59e82", "STEP 1: Trigger key ") + trigName
                                + " selected.  STEP 2: Click 'Record Chord' and play a chord on your keyboard.",
                                juce::dontSendNotification);
        } else {
            guideBanner.setText(TR_ID("label:8abb545b", "Trigger key ") + trigName
                                + " is mapped. Click another key to map more, or press " + trigName + " to hear it.",
                                juce::dontSendNotification);
        }

        if (notes.empty()) {
            chordReadout.setText(statusNote.isNotEmpty() ? statusNote
                                                         : (trigName + " has no chord assigned yet."),
                                 juce::dontSendNotification);
        } else {
            juce::StringArray ns;
            for (int n : notes) ns.add(OctaveHarmonizer::noteName(n));
            juce::String line = trigName + " plays: " + ns.joinIntoString(" + ");
            if (statusNote.isNotEmpty())
                line += "   |   " + statusNote;
            chordReadout.setText(line, juce::dontSendNotification);
        }
    }

    void notifyChanged() {
        if (changedCallback) changedCallback();
    }

    OctaveHarmonizer& harmonizer;
    juce::String stripTitle;
    std::function<void()> changedCallback;

    int selectedTrigger = 48; // C3
    bool isRecording = false;
    bool hadNotesDuringRecord = false;
    std::vector<int> recordedNotes;
    juce::String statusNote;

    juce::Label guideBanner;
    juce::Label chordReadout;
    juce::Label legendLabel;
    ChordMapperKeyboard keyboard;

    juce::TextButton recordChordBtn;
    juce::TextButton clickModeBtn;
    juce::TextButton clearKeyBtn;
    juce::TextButton clearAllBtn;

    juce::Label quickFillLabel;
    juce::ComboBox quickRootCombo;
    juce::ComboBox quickScaleCombo;
    juce::TextButton quickFillBtn;
    juce::TextButton importRpcBtn;
    juce::TextButton unmappedBtn;

    std::unique_ptr<juce::FileChooser> fileChooser;
};

class ChordMapperDialogWindow final : public juce::DialogWindow {
public:
    ChordMapperDialogWindow(ChordMapperComponent* content, const juce::String& title)
        : juce::DialogWindow(title, ThemeManager::get(Theme::Role::panel), true, true) {
        setContentOwned(content, true);
        setUsingNativeTitleBar(true);
        setResizable(false, false);
        centreWithSize(getWidth(), getHeight());
        setVisible(true);
    }

    void closeButtonPressed() override {
        setVisible(false);
        delete this;
    }
};

inline void showChordMapperWindow(OctaveHarmonizer& harm, const juce::String& stripName,
                                  std::function<void()> onChanged = {}) {
    auto* comp = new ChordMapperComponent(harm, stripName, std::move(onChanged));
    new ChordMapperDialogWindow(comp, "Chord Trigger Mapper — " + stripName);
}

} // namespace Fanfare
