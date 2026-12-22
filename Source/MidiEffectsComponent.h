#pragma once

#include <JuceHeader.h>
#include "I18n.h"
#include "SimpleArpeggiator.h"
#include "OctaveHarmonizer.h"
#include "ChordMapperComponent.h"
#include "ButtonRoles.h"
#include "HelpLauncher.h"
#include "ThemeManager.h"
#include "RackSlot.h"
#include "FanfareThumbsBinaryData.h"

class VelocityCurveGraph : public juce::Component,
                           public juce::SettableTooltipClient {
public:
    explicit VelocityCurveGraph(RackSlot& s) : slot(s) {
        setRepaintsOnMouseActivity(true);
        setMouseCursor(juce::MouseCursor::DraggingHandCursor);
        setTooltip(TR_ID("tooltip:de13e3a5", "Drag the center dot in X and Y to shape velocity response. Drag left/right edges for Min/Max velocity. Double-click to reset."));
    }

    void paint(juce::Graphics& g) override {
        auto r = getLocalBounds().toFloat().reduced(2.0f);
        g.setColour(ThemeManager::get(Theme::Role::sunken));
        g.fillRoundedRectangle(r, 4.0f);
        g.setColour(ThemeManager::get(Theme::Role::border));
        g.drawRoundedRectangle(r, 4.0f, 1.0f);

        auto plot = r.reduced(6.0f, 6.0f);
        // Subtle 4x4 grid
        g.setColour(juce::Colours::white.withAlpha(0.06f));
        for (int i = 1; i < 4; ++i) {
            float gx = plot.getX() + plot.getWidth() * (i / 4.0f);
            float gy = plot.getY() + plot.getHeight() * (i / 4.0f);
            g.drawVerticalLine((int)gx, plot.getY(), plot.getBottom());
            g.drawHorizontalLine((int)gy, plot.getX(), plot.getRight());
        }

        // Linear reference diagonal
        g.setColour(juce::Colours::white.withAlpha(0.14f));
        g.drawLine(plot.getX(), plot.getBottom(), plot.getRight(), plot.getY(), 1.0f);

        const float curve = slot.getVelocityCurve();
        const float midX = slot.getVelocityCurveMidX();
        const int vMin = slot.getVelocityMin();
        const int vMax = juce::jmax(vMin, slot.getVelocityMax());

        juce::Path p;
        juce::Path fillP;
        const int steps = 48;
        for (int i = 0; i <= steps; ++i) {
            float x = (float)i / (float)steps;
            float yNorm = RackSlot::evalVelocityCurve(x, curve, midX);
            float outNorm = ((float)vMin + yNorm * (float)(vMax - vMin)) / 127.0f;
            float px = plot.getX() + x * plot.getWidth();
            float py = plot.getBottom() - outNorm * plot.getHeight();
            if (i == 0) {
                p.startNewSubPath(px, py);
                fillP.startNewSubPath(px, plot.getBottom());
                fillP.lineTo(px, py);
            } else {
                p.lineTo(px, py);
                fillP.lineTo(px, py);
            }
        }
        fillP.lineTo(plot.getRight(), plot.getBottom());
        fillP.closeSubPath();

        auto accent = ThemeManager::get(Theme::Role::accent);
        g.setColour(accent.withAlpha(0.15f));
        g.fillPath(fillP);
        g.setColour(accent);
        g.strokePath(p, juce::PathStrokeType(2.2f));

        // 2D movable knee handle dot + Min/Max dots
        const float midYNorm = RackSlot::evalVelocityCurve(midX, curve, midX);
        const float midOut = ((float)vMin + midYNorm * (float)(vMax - vMin)) / 127.0f;
        const float mx = plot.getX() + midX * plot.getWidth();
        const float my = plot.getBottom() - midOut * plot.getHeight();
        g.setColour(juce::Colours::white);
        g.fillEllipse(mx - 4.5f, my - 4.5f, 9.0f, 9.0f);
        g.setColour(accent);
        g.drawEllipse(mx - 4.5f, my - 4.5f, 9.0f, 9.0f, 1.6f);

        float minY = plot.getBottom() - ((float)vMin / 127.0f) * plot.getHeight();
        float maxY = plot.getBottom() - ((float)vMax / 127.0f) * plot.getHeight();
        g.setColour(ThemeManager::get(Theme::Role::iem));
        g.fillEllipse(plot.getX() - 3.0f, minY - 3.0f, 6.0f, 6.0f);
        g.fillEllipse(plot.getRight() - 3.0f, maxY - 3.0f, 6.0f, 6.0f);

        g.setColour(ThemeManager::get(Theme::Role::textDim));
        g.setFont(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), 10.0f, juce::Font::plain));
        const bool isLin = std::abs(curve) < 0.02f && std::abs(midX - 0.5f) < 0.02f;
        const int inKnee = juce::roundToInt(midX * 127.0f);
        const int outKnee = juce::roundToInt(midOut * 127.0f);
        juce::String label = (isLin ? juce::String("LIN")
                                    : (juce::String(inKnee) + "->" + juce::String(outKnee)))
                           + "  [" + juce::String(vMin) + ".." + juce::String(vMax) + "]";
        g.drawText(label, plot.reduced(2.0f), juce::Justification::topLeft, false);
    }

    void mouseMove(const juce::MouseEvent& e) override {
        const float w = (float)getWidth();
        if (e.x < w * 0.12f || e.x > w * 0.88f)
            setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
        else
            setMouseCursor(juce::MouseCursor::DraggingHandCursor);
    }

    void mouseDown(const juce::MouseEvent& e) override {
        float w = (float)getWidth();
        if (e.x < w * 0.12f) dragMode = 1;
        else if (e.x > w * 0.88f) dragMode = 2;
        else dragMode = 0;
        dragStartY = (float)e.y;
        dragStartMin = slot.getVelocityMin();
        dragStartMax = slot.getVelocityMax();
        if (dragMode == 0)
            updateMidPointFromMouse(e.position);
    }

    void mouseDrag(const juce::MouseEvent& e) override {
        float h = juce::jmax(20.0f, (float)getHeight() - 16.0f);
        if (dragMode == 1) {
            int delta = juce::roundToInt(((dragStartY - (float)e.y) / h) * 126.0f);
            int nv = juce::jlimit(1, slot.getVelocityMax(), dragStartMin + delta);
            slot.setVelocityMin(nv);
        } else if (dragMode == 2) {
            int delta = juce::roundToInt(((dragStartY - (float)e.y) / h) * 126.0f);
            int nv = juce::jlimit(slot.getVelocityMin(), 127, dragStartMax + delta);
            slot.setVelocityMax(nv);
        } else {
            updateMidPointFromMouse(e.position);
        }
        repaint();
    }

    void mouseDoubleClick(const juce::MouseEvent&) override {
        slot.setVelocityCurve(0.0f);
        slot.setVelocityCurveMidX(0.5f);
        slot.setVelocityMin(1);
        slot.setVelocityMax(127);
        repaint();
    }

private:
    void updateMidPointFromMouse(juce::Point<float> pos) {
        auto plot = getLocalBounds().toFloat().reduced(8.0f);
        if (plot.getWidth() < 10.0f || plot.getHeight() < 10.0f)
            return;
        const float nx = juce::jlimit(0.06f, 0.94f, (pos.x - plot.getX()) / plot.getWidth());
        const float outNorm = juce::jlimit(0.0f, 1.0f, (plot.getBottom() - pos.y) / plot.getHeight());
        const int vMin = slot.getVelocityMin();
        const int vMax = juce::jmax(vMin + 1, slot.getVelocityMax());
        const float yNorm = juce::jlimit(0.06f, 0.94f,
            (outNorm * 127.0f - (float)vMin) / (float)(vMax - vMin));
        const float nc = juce::jlimit(-1.0f, 1.0f, (yNorm - 0.5f) / 0.44f);
        slot.setVelocityCurveMidX(nx);
        slot.setVelocityCurve(nc);
    }

    RackSlot& slot;
    int dragMode = 0;
    float dragStartY = 0.0f;
    int dragStartMin = 1;
    int dragStartMax = 127;
};

class MidiEffectsComponent : public juce::Component,
                              public juce::Label::Listener,
                              private juce::Timer {
public:
    MidiEffectsComponent(SimpleArpeggiator& arp, OctaveHarmonizer& harm,
                         const juce::StringArray& slotNames, int ownSlotIndex,
                         RackSlot& slot,
                         std::function<void()> onClose)
        : arpeggiator(arp), harmonizer(harm), slotRef(slot),
          closeCallback(std::move(onClose)),
          transposeDownBtn(juce::translate("Transpose Down"), 0.25f, ThemeManager::get(Theme::Role::accent)),
          transposeUpBtn(juce::translate("Transpose Up"), 0.75f, ThemeManager::get(Theme::Role::accent)),
          arpBpmDownBtn(juce::translate("BPM Down"), 0.25f, ThemeManager::get(Theme::Role::foh)),
          arpBpmUpBtn(juce::translate("BPM Up"), 0.75f, ThemeManager::get(Theme::Role::foh)),
          velCurveGraph(slot)
    {
        auto styleEngraved = [](juce::Label& lbl, const juce::String& text, float pt = 12.5f) {
            lbl.setText(text, juce::dontSendNotification);
            lbl.setFont(juce::FontOptions("Barlow Condensed", pt, juce::Font::bold));
            lbl.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::engrave));
        };

        // TRANSPOSE strip (full width, above ARP/OCTAVER columns)
        styleEngraved(transposeHeader, TR("TRANSPOSE"), 13.5f);
        transposeHeader.setJustificationType(juce::Justification::centredLeft);
        addAndMakeVisible(transposeHeader);

        transposeSlider.setSliderStyle(juce::Slider::LinearHorizontal);
        transposeSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        transposeSlider.setRange(-48, 48, 1);
        transposeSlider.setValue(slotRef.getTransposeSemis(), juce::dontSendNotification);
        transposeSlider.onValueChange = [this] {
            int v = (int)transposeSlider.getValue();
            slotRef.setTransposeSemis(v);
            transposeValue.setText((v > 0 ? "+" : "") + juce::String(v) + " st",
                                   juce::dontSendNotification);
        };
        transposeValue.setText(
            [&] {
                int v = slotRef.getTransposeSemis();
                return (v > 0 ? "+" : "") + juce::String(v) + " st";
            }(),
            juce::dontSendNotification);
        transposeValue.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::accent));
        transposeValue.setFont(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), 13.5f, juce::Font::bold));
        transposeValue.setJustificationType(juce::Justification::centredRight);

        transposeDownBtn.onClick = [this] {
            int v = juce::jlimit(-48, 48, slotRef.getTransposeSemis() - 1);
            slotRef.setTransposeSemis(v);
            transposeSlider.setValue(v, juce::dontSendNotification);
            transposeValue.setText((v > 0 ? "+" : "") + juce::String(v) + " st",
                                   juce::dontSendNotification);
        };
        transposeUpBtn.onClick = [this] {
            int v = juce::jlimit(-48, 48, slotRef.getTransposeSemis() + 1);
            slotRef.setTransposeSemis(v);
            transposeSlider.setValue(v, juce::dontSendNotification);
            transposeValue.setText((v > 0 ? "+" : "") + juce::String(v) + " st",
                                   juce::dontSendNotification);
        };
        addAndMakeVisible(transposeSlider);
        addAndMakeVisible(transposeValue);
        addAndMakeVisible(transposeDownBtn);
        addAndMakeVisible(transposeUpBtn);

        arpHeader.setText(TR_ID("mfx:arp", "ARPEGGIATOR"), juce::dontSendNotification);
        arpHeader.setFont(juce::FontOptions("Barlow Condensed", 14.0f, juce::Font::bold));
        arpHeader.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::foh));
        addAndMakeVisible(arpHeader);

        arpEnableBtn.setClickingTogglesState(true);
        arpEnableBtn.setToggleState(arpeggiator.enabled.load(), juce::dontSendNotification);
        arpEnableBtn.setButtonText(arpEnableBtn.getToggleState() ? TR("ON") : TR("OFF"));
        Fanfare::setButtonRole(arpEnableBtn, arpEnableBtn.getToggleState() ? Fanfare::ButtonRole::Primary : Fanfare::ButtonRole::Standard);
        arpEnableBtn.onClick = [this] {
            bool on = arpEnableBtn.getToggleState();
            arpeggiator.enabled.store(on);
            arpEnableBtn.setButtonText(on ? TR("ON") : TR("OFF"));
            Fanfare::setButtonRole(arpEnableBtn, on ? Fanfare::ButtonRole::Primary : Fanfare::ButtonRole::Standard);
            arpEnableBtn.repaint();
        };
        addAndMakeVisible(arpEnableBtn);
        setupArpControls();
        setupOctControls();

        // Harmony routing target (links generated voices to another strip)
        styleEngraved(harmonyTargetLabel, TR("ROUTE HARMONY TO"), 12.5f);
        harmonyTargetLabel.setJustificationType(juce::Justification::centredLeft);
        addAndMakeVisible(harmonyTargetLabel);

        harmonyTargetCombo.addItem(TR_ID("menu:da059b07", "None (Local)"), 1); // id 1 == target -1
        for (int s = 0; s < slotNames.size(); ++s) {
            if (s == ownSlotIndex)
                continue; // never route a slot to itself
            harmonyTargetCombo.addItem(
                slotNames[s] + "  (Strip " + juce::String(s + 1) + ")", s + 2);
        }
        int desiredId = harmonizer.harmonyTargetSlot.load() + 2;
        harmonyTargetCombo.setSelectedId(
            (harmonyTargetCombo.indexOfItemId(desiredId) >= 0) ? desiredId : 1,
            juce::dontSendNotification);
        harmonyTargetCombo.onChange = [this] {
            harmonizer.harmonyTargetSlot.store(harmonyTargetCombo.getSelectedId() - 2);
            harmonizer.needsFlush.store(true);
        };
        addAndMakeVisible(harmonyTargetCombo);

        closeBtn.setButtonText(TR("Close"));
        Fanfare::setButtonRole(closeBtn, Fanfare::ButtonRole::Danger);
        closeBtn.onClick = [this] { if (closeCallback) closeCallback(); };
        addAndMakeVisible(closeBtn);
        Fanfare::styleHelpButton(helpBtn, "#midi-effects", "Open the MIDI Effects & Harmonizer section of the User's Manual");
        addAndMakeVisible(helpBtn);
        setSize(680, 480);
        startTimerHz(15);
    }

    ~MidiEffectsComponent() override {
        stopTimer();
    }

    void labelTextChanged(juce::Label* l) override {
        if (l == &arpBpmEditor) {
            float val = arpBpmEditor.getText().getFloatValue();
            if (val >= 1.0f && val <= 999.0f) arpeggiator.bpm.store(val);
            arpBpmEditor.setText(juce::String(arpeggiator.bpm.load(), 1), juce::dontSendNotification);
        }
    }

private:
    void setupArpControls() {
        auto styleLabel = [](juce::Label& lbl, const juce::String& t) {
            lbl.setText(t, juce::dontSendNotification);
            lbl.setFont(juce::FontOptions("Barlow Condensed", 12.0f, juce::Font::bold));
            lbl.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::engrave));
        };

        styleLabel(arpBpmLabel, "BPM");
        addAndMakeVisible(arpBpmLabel);

        arpBpmEditor.setText(juce::String(arpeggiator.bpm.load(), 1), juce::dontSendNotification);
        arpBpmEditor.setEditable(true); arpBpmEditor.addListener(this);
        arpBpmEditor.setJustificationType(juce::Justification::centred);
        arpBpmEditor.setFont(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), 18.0f, juce::Font::bold));
        arpBpmEditor.setColour(juce::Label::backgroundColourId, ThemeManager::get(Theme::Role::sunken));
        arpBpmEditor.setColour(juce::Label::outlineColourId, ThemeManager::get(Theme::Role::border));
        arpBpmEditor.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::foh));

        arpBpmDownBtn.onClick = [this] {
            float v = juce::jlimit(1.0f, 999.0f, arpeggiator.bpm.load() - 1.0f);
            arpeggiator.bpm.store(v);
            arpBpmEditor.setText(juce::String(v, 1), juce::dontSendNotification);
        };
        arpBpmUpBtn.onClick = [this] {
            float v = juce::jlimit(1.0f, 999.0f, arpeggiator.bpm.load() + 1.0f);
            arpeggiator.bpm.store(v);
            arpBpmEditor.setText(juce::String(v, 1), juce::dontSendNotification);
        };
        addAndMakeVisible(arpBpmEditor);
        addAndMakeVisible(arpBpmDownBtn);
        addAndMakeVisible(arpBpmUpBtn);

        styleLabel(arpOctUpLabel, TR_ID("label:7249a042", "OCT UP")); addAndMakeVisible(arpOctUpLabel);
        arpOctUpSlider.setRange(0, 4, 1);
        arpOctUpSlider.setValue(arpeggiator.octavesUp.load(), juce::dontSendNotification);
        arpOctUpSlider.onValueChange = [this] { arpeggiator.octavesUp.store((int)arpOctUpSlider.getValue()); };
        addAndMakeVisible(arpOctUpSlider);

        styleLabel(arpOctDownLabel, TR("OCT DN")); addAndMakeVisible(arpOctDownLabel);
        arpOctDownSlider.setRange(0, 4, 1);
        arpOctDownSlider.setValue(arpeggiator.octavesDown.load(), juce::dontSendNotification);
        arpOctDownSlider.onValueChange = [this] { arpeggiator.octavesDown.store((int)arpOctDownSlider.getValue()); };
        addAndMakeVisible(arpOctDownSlider);

        styleLabel(arpGateLabel, TR_ID("label:341497bf", "GATE")); addAndMakeVisible(arpGateLabel);
        arpGateSlider.setRange(0.01, 1.0, 0.01);
        arpGateSlider.setValue(arpeggiator.gate.load(), juce::dontSendNotification);
        arpGateSlider.onValueChange = [this] { arpeggiator.gate.store((float)arpGateSlider.getValue()); };
        addAndMakeVisible(arpGateSlider);

        styleLabel(arpPatternLabel, TR_ID("label:3c22500a", "PATTERN")); addAndMakeVisible(arpPatternLabel);
        const char* names[] = {"UP", "DOWN", "U/D", "RND"};
        for (int i = 0; i < 4; ++i) {
            auto* btn = new juce::TextButton(TR(names[i]));
            btn->setClickingTogglesState(true); btn->setRadioGroupId(1);
            bool active = (i == arpeggiator.patternIdx.load());
            btn->setToggleState(active, juce::dontSendNotification);
            Fanfare::setButtonRole(*btn, active ? Fanfare::ButtonRole::Primary : Fanfare::ButtonRole::Standard);
            int idx = i;
            btn->onClick = [this, idx] {
                arpeggiator.patternIdx.store(idx);
                for (int b = 0; b < arpPatternBtns.size(); ++b) {
                    Fanfare::setButtonRole(*arpPatternBtns[b], (b == idx) ? Fanfare::ButtonRole::Primary : Fanfare::ButtonRole::Standard);
                    arpPatternBtns[b]->repaint();
                }
            };
            arpPatternBtns.add(btn); addAndMakeVisible(btn);
        }
    }

    void setupOctControls() {
        auto styleLabel = [](juce::Label& lbl, const juce::String& t) {
            lbl.setText(t, juce::dontSendNotification);
            lbl.setFont(juce::FontOptions("Barlow Condensed", 12.0f, juce::Font::bold));
            lbl.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::engrave));
        };

        octHeader.setText(TR_ID("label:bb1e0d90", "HARMONIZER & CHORD MAPPER"), juce::dontSendNotification);
        octHeader.setFont(juce::FontOptions("Barlow Condensed", 14.0f, juce::Font::bold));
        octHeader.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::iem));
        addAndMakeVisible(octHeader);

        octEnableBtn.setClickingTogglesState(true);
        octEnableBtn.setToggleState(harmonizer.enabled.load(), juce::dontSendNotification);
        octEnableBtn.setButtonText(octEnableBtn.getToggleState() ? TR("ON") : TR("OFF"));
        Fanfare::setButtonRole(octEnableBtn, octEnableBtn.getToggleState() ? Fanfare::ButtonRole::Primary : Fanfare::ButtonRole::Standard);
        octEnableBtn.onClick = [this] {
            bool on = octEnableBtn.getToggleState();
            harmonizer.enabled.store(on);
            harmonizer.needsFlush.store(true);
            octEnableBtn.setButtonText(on ? TR("ON") : TR("OFF"));
            Fanfare::setButtonRole(octEnableBtn, on ? Fanfare::ButtonRole::Primary : Fanfare::ButtonRole::Standard);
            octEnableBtn.repaint();
        };
        addAndMakeVisible(octEnableBtn);

        // 3 clear mode tabs
        juce::String modeLabels[3] = { TR("Octaver"), TR("Scale harmony"), TR("Chord trigger") };
        const char* modeTips[3] = {
            "Layer octave notes above or below what you play.",
            "Automatically add 1 or 2 harmony notes in your song's key.",
            "Press one key to play a custom chord (Ripchord-style)."
        };
        for (int i = 0; i < 3; ++i) {
            auto* b = new juce::TextButton(modeLabels[i]);
            b->setClickingTogglesState(true);
            b->setRadioGroupId(42);
            b->setTooltip(modeTips[i]);
            int modeIdx = i;
            b->onClick = [this, modeIdx] {
                harmonizer.mode.store(modeIdx);
                if (modeIdx != OctaveHarmonizer::ModeOctaver)
                    harmonizer.africaMode.store(0);
                harmonizer.needsFlush.store(true);
                syncHarmModeUI();
            };
            harmModeBtns.add(b);
            addAndMakeVisible(b);
        }

        // Quick Presets dropdown
        harmPresetCombo.addItem(TR_ID("menu:bdf9e3bd", "Quick Presets..."), 1);
        harmPresetCombo.addItem(TR_ID("menu:db3efa8a", "Africa Part 1 (Parallel 4ths)"), 2);
        harmPresetCombo.addItem(TR_ID("menu:39464517", "Africa Part 2 (Exact Legacy Map)"), 3);
        harmPresetCombo.addItem(TR_ID("menu:91c00a03", "Africa: Play in C Split"), 7);
        harmPresetCombo.addItem(TR_ID("menu:d0561788", "Octave + 5th Power Stack"), 4);
        harmPresetCombo.addItem(TR_ID("menu:e845136c", "C Major Triads (1-Finger C3-C4)"), 5);
        harmPresetCombo.addItem(TR_ID("menu:b2b1cf3c", "A Minor 7ths (1-Finger C3-C4)"), 6);
        harmPresetCombo.setSelectedId(1, juce::dontSendNotification);
        harmPresetCombo.onChange = [this] {
            const int id = harmPresetCombo.getSelectedId();
            if (id <= 1) return;
            harmonizer.enabled.store(true);
            harmonizer.africaMode.store(0);
            if (id == 2) {
                harmonizer.mode.store(OctaveHarmonizer::ModeScaleHarmony);
                harmonizer.scaleRoot.store(9); // A
                harmonizer.scaleType.store(OctaveHarmonizer::ScaleMajor);
                harmonizer.voice1Spec.store(OctaveHarmonizer::fixedSemisSpec(-5));
                harmonizer.voice2Spec.store(0);
                harmonizer.muteOriginal.store(false);
            } else if (id == 3) {
                harmonizer.mode.store(OctaveHarmonizer::ModeChordTrigger);
                harmonizer.populateLegacyAfricaPart2(36, 96);
            } else if (id == 7) {
                harmonizer.mode.store(OctaveHarmonizer::ModeChordTrigger);
                harmonizer.populateLegacyPlayInCSplit(24, 96);
            } else if (id == 4) {
                harmonizer.mode.store(OctaveHarmonizer::ModeScaleHarmony);
                harmonizer.voice1Spec.store(OctaveHarmonizer::fixedSemisSpec(7));
                harmonizer.voice2Spec.store(OctaveHarmonizer::fixedSemisSpec(12));
                harmonizer.muteOriginal.store(false);
            } else if (id == 5) {
                harmonizer.mode.store(OctaveHarmonizer::ModeChordTrigger);
                harmonizer.populateScaleChords(0, OctaveHarmonizer::ScaleMajor, 48, 60, false);
            } else if (id == 6) {
                harmonizer.mode.store(OctaveHarmonizer::ModeChordTrigger);
                harmonizer.populateScaleChords(9, OctaveHarmonizer::ScaleNaturalMinor, 48, 60, true);
            }
            harmonizer.needsFlush.store(true);
            harmPresetCombo.setSelectedId(1, juce::dontSendNotification);
            syncHarmModeUI();
        };
        addAndMakeVisible(harmPresetCombo);

        // --- Mode 0: Octaver controls ---
        styleLabel(octUpLabel, TR("OCTAVES UP")); addAndMakeVisible(octUpLabel);
        octUpSlider.setRange(0, 3, 1);
        octUpSlider.setValue(harmonizer.octavesUp.load(), juce::dontSendNotification);
        octUpSlider.onValueChange = [this] { harmonizer.octavesUp.store((int)octUpSlider.getValue()); harmonizer.needsFlush.store(true); };
        addAndMakeVisible(octUpSlider);

        styleLabel(octDownLabel, TR("OCTAVES DOWN")); addAndMakeVisible(octDownLabel);
        octDownSlider.setRange(0, 3, 1);
        octDownSlider.setValue(harmonizer.octavesDown.load(), juce::dontSendNotification);
        octDownSlider.onValueChange = [this] { harmonizer.octavesDown.store((int)octDownSlider.getValue()); harmonizer.needsFlush.store(true); };
        addAndMakeVisible(octDownSlider);

        // --- Mode 1: Scale Harmony controls ---
        styleLabel(scaleKeyLabel, "SONG KEY & SCALE"); addAndMakeVisible(scaleKeyLabel);
        for (int r = 0; r < 12; ++r)
            scaleRootCombo.addItem(OctaveHarmonizer::rootName(r), r + 1);
        scaleRootCombo.onChange = [this] {
            harmonizer.scaleRoot.store(scaleRootCombo.getSelectedId() - 1);
            harmonizer.needsFlush.store(true);
            updateHarmPreview();
        };
        addAndMakeVisible(scaleRootCombo);

        for (int s = 0; s < OctaveHarmonizer::ScaleCount; ++s)
            scaleTypeCombo.addItem(OctaveHarmonizer::scaleName(s), s + 1);
        scaleTypeCombo.onChange = [this] {
            harmonizer.scaleType.store(scaleTypeCombo.getSelectedId() - 1);
            harmonizer.needsFlush.store(true);
            updateHarmPreview();
        };
        addAndMakeVisible(scaleTypeCombo);

        auto populateVoiceCombo = [](juce::ComboBox& cb) {
            cb.addItem("Off", 1);
            cb.addItem(TR_ID("menu:f353dbf5", "3rd below (in key)"), 2);
            cb.addItem(TR_ID("menu:1d2fae60", "4th below (in key)"), 3);
            cb.addItem(TR_ID("menu:b64f22b8", "5th below (in key)"), 4);
            cb.addItem(TR_ID("menu:523a72f9", "6th below (in key)"), 5);
            cb.addItem(TR_ID("menu:ec798b16", "3rd above (in key)"), 6);
            cb.addItem(TR_ID("menu:81b24a4d", "4th above (in key)"), 7);
            cb.addItem(TR_ID("menu:a3ee923d", "5th above (in key)"), 8);
            cb.addItem(TR_ID("menu:07b4afcb", "6th above (in key)"), 9);
            cb.addItem(TR_ID("menu:374fcfc0", "Fixed -5 st (4th below)"), 10);
            cb.addItem(TR_ID("menu:3794202a", "Fixed -7 st (5th below)"), 11);
            cb.addItem(TR_ID("menu:6542d825", "Fixed -12 st (Octave down)"), 12);
            cb.addItem(TR_ID("menu:07d362ba", "Fixed +5 st (4th above)"), 13);
            cb.addItem(TR_ID("menu:dcb9a86c", "Fixed +7 st (5th above)"), 14);
            cb.addItem(TR_ID("menu:374b371e", "Fixed +12 st (Octave up)"), 15);
        };
        styleLabel(voice1Label, "VOICE 1"); addAndMakeVisible(voice1Label);
        populateVoiceCombo(voice1Combo);
        voice1Combo.onChange = [this] {
            harmonizer.voice1Spec.store(voiceComboIdToSpec(voice1Combo.getSelectedId()));
            harmonizer.needsFlush.store(true);
            updateHarmPreview();
        };
        addAndMakeVisible(voice1Combo);

        styleLabel(voice2Label, "VOICE 2"); addAndMakeVisible(voice2Label);
        populateVoiceCombo(voice2Combo);
        voice2Combo.onChange = [this] {
            harmonizer.voice2Spec.store(voiceComboIdToSpec(voice2Combo.getSelectedId()));
            harmonizer.needsFlush.store(true);
            updateHarmPreview();
        };
        addAndMakeVisible(voice2Combo);

        muteOrigBtn.setButtonText(TR_ID("button:928c9a23", "MUTE ORIGINAL"));
        muteOrigBtn.setClickingTogglesState(true);
        muteOrigBtn.setTooltip(TR_ID("tooltip:c9fe3fc1", "Play only the generated harmony note(s), muting the note you press."));
        muteOrigBtn.onClick = [this] {
            bool m = muteOrigBtn.getToggleState();
            harmonizer.muteOriginal.store(m);
            harmonizer.needsFlush.store(true);
            Fanfare::setButtonRole(muteOrigBtn, m ? Fanfare::ButtonRole::Primary : Fanfare::ButtonRole::Standard);
            muteOrigBtn.repaint();
            updateHarmPreview();
        };
        addAndMakeVisible(muteOrigBtn);

        copyToChordBtn.setButtonText(TR_ID("button:8e1ddf1b", "CUSTOMIZE PER KEY..."));
        copyToChordBtn.setTooltip(TR_ID("tooltip:aa4d44c6", "Copies this scale harmony into the Chord Trigger map so you can tweak individual keys."));
        Fanfare::setButtonRole(copyToChordBtn, Fanfare::ButtonRole::Standard);
        copyToChordBtn.onClick = [this] {
            harmonizer.copyScaleHarmonyToChordMap(36, 84);
            harmonizer.mode.store(OctaveHarmonizer::ModeChordTrigger);
            harmonizer.needsFlush.store(true);
            syncHarmModeUI();
            Fanfare::showChordMapperWindow(harmonizer, slotRef.getName(), [this] { syncHarmModeUI(); });
        };
        addAndMakeVisible(copyToChordBtn);

        // --- Mode 2: Chord Trigger controls ---
        openChordMapperBtn.setButtonText(TR_ID("button:99b03e26", "OPEN CHORD MAPPER..."));
        openChordMapperBtn.setTooltip(TR_ID("tooltip:40e57348", "Open the visual keyboard to record chords by playing them on your MIDI keyboard."));
        Fanfare::setButtonRole(openChordMapperBtn, Fanfare::ButtonRole::Primary);
        openChordMapperBtn.onClick = [this] {
            Fanfare::showChordMapperWindow(harmonizer, slotRef.getName(), [this] { syncHarmModeUI(); });
        };
        addAndMakeVisible(openChordMapperBtn);

        quickImportRpcBtn.setButtonText("IMPORT RIPCHORD (.rpc)");
        quickImportRpcBtn.setTooltip(TR_ID("tooltip:5f318013", "Import a standard Ripchord (.rpc) chord pack file."));
        Fanfare::setButtonRole(quickImportRpcBtn, Fanfare::ButtonRole::Standard);
        quickImportRpcBtn.onClick = [this] {
            rpcChooser = std::make_unique<juce::FileChooser>(
                "Import Ripchord Preset (.rpc)",
                juce::File::getSpecialLocation(juce::File::userDocumentsDirectory),
                "*.rpc;*.xml");
            rpcChooser->launchAsync(
                juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                [this](const juce::FileChooser& fc) {
                    const auto f = fc.getResult();
                    if (!f.existsAsFile()) return;
                    juce::String name;
                    int count = 0;
                    if (harmonizer.importRipchordXml(f.loadFileAsString(), name, count)) {
                        harmonizer.enabled.store(true);
                        harmonizer.mode.store(OctaveHarmonizer::ModeChordTrigger);
                        harmonizer.needsFlush.store(true);
                        syncHarmModeUI();
                    }
                });
        };
        addAndMakeVisible(quickImportRpcBtn);

        octInfo.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::textDim));
        octInfo.setFont(juce::FontOptions(11.5f));
        addAndMakeVisible(octInfo);

        syncHarmModeUI();

        velHeader.setText(TR_ID("label:a1fe423f", "VELOCITY CURVE & MIDI FILTERS"), juce::dontSendNotification);
        velHeader.setFont(juce::FontOptions("Barlow Condensed", 12.5f, juce::Font::bold));
        velHeader.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::engrave));
        addAndMakeVisible(velHeader);
        addAndMakeVisible(velCurveGraph);

        auto setupFilterBtn = [this](juce::TextButton& b, const juce::String& txt,
                                     bool initial, std::function<void(bool)> setter) {
            b.setButtonText(txt);
            b.setClickingTogglesState(true);
            b.setToggleState(initial, juce::dontSendNotification);
            Fanfare::setButtonRole(b, initial ? Fanfare::ButtonRole::Primary : Fanfare::ButtonRole::Standard);
            b.onClick = [&b, setter] {
                bool on = b.getToggleState();
                setter(on);
                Fanfare::setButtonRole(b, on ? Fanfare::ButtonRole::Primary : Fanfare::ButtonRole::Standard);
                b.repaint();
            };
            addAndMakeVisible(b);
        };
        setupFilterBtn(fltSustainBtn, TR("Sustain"), slotRef.getAllowSustain(),
                       [this](bool v) { slotRef.setAllowSustain(v); });
        setupFilterBtn(fltModBtn, TR("Mod wheel"), slotRef.getAllowModWheel(),
                       [this](bool v) { slotRef.setAllowModWheel(v); });
        setupFilterBtn(fltBendBtn, TR("Pitch bend"), slotRef.getAllowPitchBend(),
                       [this](bool v) { slotRef.setAllowPitchBend(v); });
        setupFilterBtn(fltAtBtn, TR("Aftertouch"), slotRef.getAllowAftertouch(),
                       [this](bool v) { slotRef.setAllowAftertouch(v); });
        setupFilterBtn(fltPcBtn, TR("Pgm chg"), slotRef.getAllowProgramChange(),
                       [this](bool v) { slotRef.setAllowProgramChange(v); });
    }

    static int voiceComboIdToSpec(int id) noexcept {
        switch (id) {
            case 2:  return -2;
            case 3:  return -3;
            case 4:  return -4;
            case 5:  return -5;
            case 6:  return +2;
            case 7:  return +3;
            case 8:  return +4;
            case 9:  return +5;
            case 10: return OctaveHarmonizer::fixedSemisSpec(-5);
            case 11: return OctaveHarmonizer::fixedSemisSpec(-7);
            case 12: return OctaveHarmonizer::fixedSemisSpec(-12);
            case 13: return OctaveHarmonizer::fixedSemisSpec(+5);
            case 14: return OctaveHarmonizer::fixedSemisSpec(+7);
            case 15: return OctaveHarmonizer::fixedSemisSpec(+12);
            default: return 0;
        }
    }

    static int voiceSpecToComboId(int spec) noexcept {
        if (spec == -2) return 2;
        if (spec == -3) return 3;
        if (spec == -4) return 4;
        if (spec == -5) return 5;
        if (spec == +2) return 6;
        if (spec == +3) return 7;
        if (spec == +4) return 8;
        if (spec == +5) return 9;
        if (spec == OctaveHarmonizer::fixedSemisSpec(-5))  return 10;
        if (spec == OctaveHarmonizer::fixedSemisSpec(-7))  return 11;
        if (spec == OctaveHarmonizer::fixedSemisSpec(-12)) return 12;
        if (spec == OctaveHarmonizer::fixedSemisSpec(+5))  return 13;
        if (spec == OctaveHarmonizer::fixedSemisSpec(+7))  return 14;
        if (spec == OctaveHarmonizer::fixedSemisSpec(+12)) return 15;
        return 1;
    }

    void syncHarmModeUI() {
        const bool on = harmonizer.enabled.load();
        octEnableBtn.setToggleState(on, juce::dontSendNotification);
        octEnableBtn.setButtonText(on ? TR("ON") : TR("OFF"));
        Fanfare::setButtonRole(octEnableBtn, on ? Fanfare::ButtonRole::Primary : Fanfare::ButtonRole::Standard);
        octEnableBtn.repaint();

        const int m = harmonizer.mode.load();
        for (int i = 0; i < harmModeBtns.size(); ++i) {
            const bool active = (i == m);
            harmModeBtns[i]->setToggleState(active, juce::dontSendNotification);
            Fanfare::setButtonRole(*harmModeBtns[i], active ? Fanfare::ButtonRole::Primary : Fanfare::ButtonRole::Standard);
            harmModeBtns[i]->repaint();
        }

        const bool isOct   = (m == OctaveHarmonizer::ModeOctaver);
        const bool isScale = (m == OctaveHarmonizer::ModeScaleHarmony);
        const bool isChord = (m == OctaveHarmonizer::ModeChordTrigger);

        octUpLabel.setVisible(isOct);
        octUpSlider.setVisible(isOct);
        octDownLabel.setVisible(isOct);
        octDownSlider.setVisible(isOct);

        scaleKeyLabel.setVisible(isScale);
        scaleRootCombo.setVisible(isScale);
        scaleTypeCombo.setVisible(isScale);
        voice1Label.setVisible(isScale);
        voice1Combo.setVisible(isScale);
        voice2Label.setVisible(isScale);
        voice2Combo.setVisible(isScale);
        muteOrigBtn.setVisible(isScale);
        copyToChordBtn.setVisible(isScale);

        openChordMapperBtn.setVisible(isChord);
        quickImportRpcBtn.setVisible(isChord);

        scaleRootCombo.setSelectedId(juce::jlimit(0, 11, harmonizer.scaleRoot.load()) + 1, juce::dontSendNotification);
        scaleTypeCombo.setSelectedId(juce::jlimit(0, (int)OctaveHarmonizer::ScaleCount - 1, harmonizer.scaleType.load()) + 1, juce::dontSendNotification);
        voice1Combo.setSelectedId(voiceSpecToComboId(harmonizer.voice1Spec.load()), juce::dontSendNotification);
        voice2Combo.setSelectedId(voiceSpecToComboId(harmonizer.voice2Spec.load()), juce::dontSendNotification);
        const bool muted = harmonizer.muteOriginal.load();
        muteOrigBtn.setToggleState(muted, juce::dontSendNotification);
        Fanfare::setButtonRole(muteOrigBtn, muted ? Fanfare::ButtonRole::Primary : Fanfare::ButtonRole::Standard);

        updateHarmPreview();
        resized();
    }

    void updateHarmPreview() {
        const int m = harmonizer.mode.load();
        if (m == OctaveHarmonizer::ModeOctaver) {
            const int legacyAfrica = harmonizer.africaMode.load();
            if (legacyAfrica > 0) {
                octInfo.setText(TR_ID("label:6a94cdf9", "Legacy Africa Mode ") + juce::String(legacyAfrica)
                                + " active from saved song. Switch to Scale Harmony for editable keys & intervals.",
                                juce::dontSendNotification);
            } else {
                octInfo.setText(TR_ID("label:befa0a75", "Layers octave notes above or below what you play.\nReference-counted so notes never stick."),
                                juce::dontSendNotification);
            }
        } else if (m == OctaveHarmonizer::ModeScaleHarmony) {
            const int lastN = harmonizer.getLastInputNote();
            const int sampleNote = (lastN >= 0) ? lastN : (60 + harmonizer.scaleRoot.load());
            const int h1 = OctaveHarmonizer::computeHarmonyNote(
                sampleNote, harmonizer.scaleRoot.load(), harmonizer.scaleType.load(),
                harmonizer.voice1Spec.load(), slotRef.getTransposeSemis());
            const int h2 = OctaveHarmonizer::computeHarmonyNote(
                sampleNote, harmonizer.scaleRoot.load(), harmonizer.scaleType.load(),
                harmonizer.voice2Spec.load(), slotRef.getTransposeSemis());
            juce::StringArray added;
            if (h1 >= 0) added.add(OctaveHarmonizer::noteName(h1));
            if (h2 >= 0 && h2 != h1) added.add(OctaveHarmonizer::noteName(h2));
            if (added.isEmpty()) {
                octInfo.setText(TR_ID("label:6213084b", "Pick Voice 1 or Voice 2 above to add automatic in-key harmony."),
                                juce::dontSendNotification);
            } else {
                octInfo.setText(juce::String(lastN >= 0 ? "Live: " : "Example: ")
                                + "Play " + OctaveHarmonizer::noteName(sampleNote)
                                + (harmonizer.muteOriginal.load() ? " -> plays " : " -> adds ")
                                + added.joinIntoString(" + "),
                                juce::dontSendNotification);
            }
        } else {
            const int cnt = harmonizer.getMappedTriggerCount();
            if (cnt == 0) {
                octInfo.setText(TR_ID("label:104bdce8", "Press 1 key to play a full chord.\nClick 'Open Chord Mapper' to record chords by playing your keyboard."),
                                juce::dontSendNotification);
            } else {
                octInfo.setText(juce::String(cnt) + " trigger key" + (cnt == 1 ? "" : "s")
                                + " mapped. Open Chord Mapper to record, edit, or test keys.",
                                juce::dontSendNotification);
            }
        }
    }

    void timerCallback() override {
        if (harmonizer.mode.load() == OctaveHarmonizer::ModeScaleHarmony) {
            const int n = harmonizer.getLastInputNote();
            if (n != lastPreviewNote) {
                lastPreviewNote = n;
                updateHarmPreview();
            }
        }
    }

public:
    void paint(juce::Graphics& g) override {
        const juce::Image kHeaderBanner = juce::ImageCache::getFromMemory(
            FanfareThumbsData::header_midi_fx_jpg, FanfareThumbsData::header_midi_fx_jpgSize);
        Fanfare::ModalFrame::paintOverlayScrimAndPanel(
            g, getLocalBounds(), getLocalBounds(),
            TR("MIDI EFFECTS") + " // " + slotRef.getName().toUpperCase(), 44, true, kHeaderBanner);

        // Divider between Transpose row and Arp/Octaver columns
        g.setColour(ThemeManager::get(Theme::Role::hairline));
        g.drawHorizontalLine(92, 12.0f, (float)getWidth() - 12.0f);
        g.drawVerticalLine(getWidth() / 2, 98.0f, (float)getHeight() - 134.0f);
        g.drawHorizontalLine((int)((float)getHeight() - 130.0f), 12.0f, (float)getWidth() - 12.0f);
    }

    void resized() override {
        auto area = getLocalBounds().reduced(12);
        auto top = area.removeFromTop(30);
        closeBtn.setBounds(top.removeFromRight(56).reduced(0, 2));
        top.removeFromRight(6);
        helpBtn.setBounds(top.removeFromRight(74).reduced(0, 2));

        area.removeFromTop(8);
        auto transRow = area.removeFromTop(40);
        transposeHeader.setBounds(transRow.removeFromLeft(95));
        transRow.removeFromLeft(6);
        transposeUpBtn.setBounds(transRow.removeFromRight(24).reduced(0, 6));
        transRow.removeFromRight(2);
        transposeDownBtn.setBounds(transRow.removeFromRight(24).reduced(0, 6));
        transRow.removeFromRight(6);
        transposeValue.setBounds(transRow.removeFromRight(60));
        transposeSlider.setBounds(transRow.reduced(6, 8));
        area.removeFromTop(8);

        auto velSection = area.removeFromBottom(118);
        area.removeFromBottom(8);

        auto left = area.removeFromLeft(area.getWidth() / 2).reduced(6);
        auto right = area.reduced(6);

        auto arpRow = left.removeFromTop(28);
        arpHeader.setBounds(arpRow.removeFromLeft(arpRow.getWidth() - 60));
        arpEnableBtn.setBounds(arpRow.removeFromRight(50));
        left.removeFromTop(6);

        auto bpmRow = left.removeFromTop(46);
        arpBpmLabel.setBounds(bpmRow.removeFromLeft(35));
        arpBpmEditor.setBounds(bpmRow.removeFromLeft(100).reduced(2, 6));
        bpmRow.removeFromLeft(4);
        arpBpmDownBtn.setBounds(bpmRow.removeFromLeft(28).reduced(2, 10));
        arpBpmUpBtn.setBounds(bpmRow.removeFromLeft(28).reduced(2, 10));
        left.removeFromTop(6);

        auto knobRow = left.removeFromTop(70);
        int kw = knobRow.getWidth() / 3;
        auto k1 = knobRow.removeFromLeft(kw).reduced(3);
        arpOctUpLabel.setBounds(k1.removeFromTop(16)); arpOctUpSlider.setBounds(k1);
        auto k2 = knobRow.removeFromLeft(kw).reduced(3);
        arpOctDownLabel.setBounds(k2.removeFromTop(16)); arpOctDownSlider.setBounds(k2);
        auto k3 = knobRow.reduced(3);
        arpGateLabel.setBounds(k3.removeFromTop(16)); arpGateSlider.setBounds(k3);
        left.removeFromTop(6);
        arpPatternLabel.setBounds(left.removeFromTop(16));
        auto patRow = left.removeFromTop(28);
        int pw = patRow.getWidth() / 4;
        for (int i = 0; i < arpPatternBtns.size(); ++i)
            arpPatternBtns[i]->setBounds(patRow.removeFromLeft(pw).reduced(2));

        auto octRow = right.removeFromTop(26);
        octHeader.setBounds(octRow.removeFromLeft(octRow.getWidth() - 56));
        octEnableBtn.setBounds(octRow.removeFromRight(50));
        right.removeFromTop(5);

        auto modeRow = right.removeFromTop(24);
        int mw = modeRow.getWidth() / 3;
        for (int i = 0; i < harmModeBtns.size(); ++i)
            harmModeBtns[i]->setBounds((i < 2 ? modeRow.removeFromLeft(mw) : modeRow).reduced(1, 0));
        right.removeFromTop(5);

        harmPresetCombo.setBounds(right.removeFromTop(24).reduced(1, 0));
        right.removeFromTop(6);

        // Reserve bottom of right column for Route Target + live info
        auto targetArea = right.removeFromBottom(42);
        harmonyTargetLabel.setBounds(targetArea.removeFromTop(16));
        harmonyTargetCombo.setBounds(targetArea.removeFromTop(24).reduced(1, 0));
        right.removeFromTop(2);

        const int curMode = harmonizer.mode.load();
        if (curMode == OctaveHarmonizer::ModeOctaver) {
            auto octKnobRow = right.removeFromTop(76);
            int okw = octKnobRow.getWidth() / 2;
            auto ok1 = octKnobRow.removeFromLeft(okw).reduced(4);
            octUpLabel.setBounds(ok1.removeFromTop(16)); octUpSlider.setBounds(ok1);
            auto ok2 = octKnobRow.reduced(4);
            octDownLabel.setBounds(ok2.removeFromTop(16)); octDownSlider.setBounds(ok2);
            octInfo.setBounds(right.reduced(2, 4));
        } else if (curMode == OctaveHarmonizer::ModeScaleHarmony) {
            scaleKeyLabel.setBounds(right.removeFromTop(15));
            auto keyRow = right.removeFromTop(24);
            scaleRootCombo.setBounds(keyRow.removeFromLeft(66));
            keyRow.removeFromLeft(6);
            scaleTypeCombo.setBounds(keyRow);
            right.removeFromTop(5);

            auto v1Row = right.removeFromTop(24);
            voice1Label.setBounds(v1Row.removeFromLeft(56));
            voice1Combo.setBounds(v1Row);
            right.removeFromTop(4);

            auto v2Row = right.removeFromTop(24);
            voice2Label.setBounds(v2Row.removeFromLeft(56));
            voice2Combo.setBounds(v2Row);
            right.removeFromTop(6);

            auto btnRow = right.removeFromTop(24);
            muteOrigBtn.setBounds(btnRow.removeFromLeft(btnRow.getWidth() / 2 - 3));
            btnRow.removeFromLeft(6);
            copyToChordBtn.setBounds(btnRow);
            right.removeFromTop(4);

            octInfo.setBounds(right.reduced(2, 0));
        } else {
            openChordMapperBtn.setBounds(right.removeFromTop(30).reduced(2, 0));
            right.removeFromTop(6);
            quickImportRpcBtn.setBounds(right.removeFromTop(26).reduced(2, 0));
            right.removeFromTop(8);
            octInfo.setBounds(right.reduced(2, 0));
        }

        velHeader.setBounds(velSection.removeFromTop(20));
        velSection.removeFromTop(4);
        auto filterCol = velSection.removeFromRight(220).reduced(4, 0);
        velCurveGraph.setBounds(velSection);

        int fh = filterCol.getHeight() / 3;
        auto fr1 = filterCol.removeFromTop(fh);
        fltSustainBtn.setBounds(fr1.removeFromLeft(fr1.getWidth() / 2).reduced(2));
        fltModBtn.setBounds(fr1.reduced(2));
        auto fr2 = filterCol.removeFromTop(fh);
        fltBendBtn.setBounds(fr2.removeFromLeft(fr2.getWidth() / 2).reduced(2));
        fltAtBtn.setBounds(fr2.reduced(2));
        fltPcBtn.setBounds(filterCol.reduced(2));
    }

private:
    SimpleArpeggiator& arpeggiator;
    OctaveHarmonizer& harmonizer;
    RackSlot& slotRef;
    std::function<void()> closeCallback;

    juce::TextButton closeBtn{TR("Close")};
    juce::TextButton helpBtn{"Help"};

    juce::Label transposeHeader, transposeValue;
    juce::Slider transposeSlider;
    juce::ArrowButton transposeDownBtn;
    juce::ArrowButton transposeUpBtn;

    juce::Label arpHeader, arpBpmLabel, arpOctUpLabel, arpOctDownLabel, arpGateLabel, arpPatternLabel;
    juce::Label arpBpmEditor;
    juce::ArrowButton arpBpmDownBtn;
    juce::ArrowButton arpBpmUpBtn;
    juce::TextButton arpEnableBtn{TR("ON")};
    juce::Slider arpOctUpSlider, arpOctDownSlider, arpGateSlider;
    juce::OwnedArray<juce::TextButton> arpPatternBtns;

    juce::Label octHeader, octUpLabel, octDownLabel, octInfo;
    juce::TextButton octEnableBtn{TR("ON")};
    juce::OwnedArray<juce::TextButton> harmModeBtns;
    juce::ComboBox harmPresetCombo;
    juce::Slider octUpSlider, octDownSlider;

    juce::Label scaleKeyLabel, voice1Label, voice2Label;
    juce::ComboBox scaleRootCombo, scaleTypeCombo, voice1Combo, voice2Combo;
    juce::TextButton muteOrigBtn, copyToChordBtn;

    juce::TextButton openChordMapperBtn, quickImportRpcBtn;
    std::unique_ptr<juce::FileChooser> rpcChooser;
    int lastPreviewNote = -1;

    juce::Label harmonyTargetLabel;
    juce::ComboBox harmonyTargetCombo;

    juce::Label velHeader;
    VelocityCurveGraph velCurveGraph;
    juce::TextButton fltSustainBtn, fltModBtn, fltBendBtn, fltAtBtn, fltPcBtn;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MidiEffectsComponent)
};
