#pragma once

#include <JuceHeader.h>
#include <functional>

#include "ButtonRoles.h"
#include "I18n.h"
#include "ThemeManager.h"

namespace Fanfare {

// Compact CallOutBox popover to assign an explicit MIDI Program Change (1-128,
// 0 = Off) and MIDI Channel (Omni or 1-16) to a Song, Setlist item, or Snapshot.
// Externally passes raw MIDI PC (-1 = Off, 0..127) so persistence stays 0-based.
class ProgramChangePickerPopover : public juce::Component {
public:
    struct Options {
        juce::String targetName;
        int initialRawPc = -1;          // -1 = off, 0..127 = MIDI PC
        int initialChannel = 0;         // 0 = Omni, 1..16 = specific channel
        bool showEnableSwitchToggle = false;
        std::function<void(int rawPc, int channel, bool enablePcSwitchMode)> onApply;
    };

    explicit ProgramChangePickerPopover(Options opts) : options(std::move(opts)) {
        titleLbl.setText("PROGRAM CHANGE: " + options.targetName.toUpperCase(),
                         juce::dontSendNotification);
        titleLbl.setFont(juce::FontOptions("Barlow Condensed", 13.5f, juce::Font::bold));
        titleLbl.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::accent));
        addAndMakeVisible(titleLbl);

        hintLbl.setText(TR_ID("v21:pc_hint", "Pick hardware Program 1-128 (0 = Off) and MIDI channel."),
                        juce::dontSendNotification);
        hintLbl.setFont(juce::FontOptions(11.0f));
        hintLbl.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::textDim));
        addAndMakeVisible(hintLbl);

        auto styleLbl = [](juce::Label& l, const juce::String& t) {
            l.setText(t, juce::dontSendNotification);
            l.setFont(juce::FontOptions("Barlow Condensed", 12.0f, juce::Font::bold));
            l.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::engrave));
        };

        styleLbl(pcLbl, TR_ID("v21:pc_program", "PROGRAM (0=OFF)"));
        addAndMakeVisible(pcLbl);

        pcSlider.setSliderStyle(juce::Slider::IncDecButtons);
        pcSlider.setRange(0, 128, 1);
        const int initialDisplayPc =
            (options.initialRawPc >= 0 && options.initialRawPc <= 127)
                ? (options.initialRawPc + 1)
                : 0;
        pcSlider.setValue(initialDisplayPc, juce::dontSendNotification);
        pcSlider.onValueChange = [this] { updateRawReadout(); };
        addAndMakeVisible(pcSlider);

        rawReadoutLbl.setFont(juce::FontOptions(10.5f));
        rawReadoutLbl.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::textDim));
        addAndMakeVisible(rawReadoutLbl);
        updateRawReadout();

        styleLbl(chLbl, TR_ID("v21:pc_channel", "MIDI CHANNEL"));
        addAndMakeVisible(chLbl);
        chCombo.addItem(TR_ID("v21:pc_omni", "Any Channel (Omni)"), 1);
        for (int c = 1; c <= 16; ++c)
            chCombo.addItem("Channel " + juce::String(c), c + 1);
        chCombo.setSelectedId(juce::jlimit(0, 16, options.initialChannel) + 1,
                              juce::dontSendNotification);
        addAndMakeVisible(chCombo);

        if (options.showEnableSwitchToggle) {
            enableSwitchToggle.setButtonText(TR_ID("v21:pc_enable_switch", "Enable Program Change Switching"));
            enableSwitchToggle.setToggleState(true, juce::dontSendNotification);
            addAndMakeVisible(enableSwitchToggle);
        }

        clearBtn.setButtonText("OFF");
        Fanfare::setButtonRole(clearBtn, Fanfare::ButtonRole::Standard);
        clearBtn.onClick = [this] {
            if (options.onApply)
                options.onApply(-1, 0, false);
            if (auto* cb = findParentComponentOfClass<juce::CallOutBox>())
                cb->dismiss();
        };
        addAndMakeVisible(clearBtn);

        applyBtn.setButtonText(TR_ID("button:9c7c71a2", "APPLY"));
        Fanfare::setButtonRole(applyBtn, Fanfare::ButtonRole::Primary);
        applyBtn.onClick = [this] {
            const int displayPc = juce::jlimit(0, 128, (int)std::lround(pcSlider.getValue()));
            const int rawPc = (displayPc == 0) ? -1 : (displayPc - 1);
            const int ch = juce::jlimit(0, 16, chCombo.getSelectedId() - 1);
            const bool enableSwitch = options.showEnableSwitchToggle &&
                                      rawPc >= 0 &&
                                      enableSwitchToggle.getToggleState();
            if (options.onApply)
                options.onApply(rawPc, ch, enableSwitch);
            if (auto* cb = findParentComponentOfClass<juce::CallOutBox>())
                cb->dismiss();
        };
        addAndMakeVisible(applyBtn);

        setSize(324, options.showEnableSwitchToggle ? 212 : 182);
    }

    void paint(juce::Graphics& g) override {
        g.fillAll(ThemeManager::get(Theme::Role::panel));
    }

    void resized() override {
        auto r = getLocalBounds().reduced(12);
        titleLbl.setBounds(r.removeFromTop(20));
        hintLbl.setBounds(r.removeFromTop(18));
        r.removeFromTop(8);

        auto r1 = r.removeFromTop(26);
        pcLbl.setBounds(r1.removeFromLeft(116));
        pcSlider.setBounds(r1);
        rawReadoutLbl.setBounds(r.removeFromTop(16).withTrimmedLeft(116));
        r.removeFromTop(6);

        auto r2 = r.removeFromTop(26);
        chLbl.setBounds(r2.removeFromLeft(116));
        chCombo.setBounds(r2);
        r.removeFromTop(8);

        if (options.showEnableSwitchToggle) {
            enableSwitchToggle.setBounds(r.removeFromTop(24));
            r.removeFromTop(6);
        }

        auto btnRow = r.removeFromTop(28);
        applyBtn.setBounds(btnRow.removeFromRight(88));
        btnRow.removeFromRight(8);
        clearBtn.setBounds(btnRow.removeFromRight(64));
    }

private:
    void updateRawReadout() {
        const int displayPc = juce::jlimit(0, 128, (int)std::lround(pcSlider.getValue()));
        if (displayPc == 0) {
            rawReadoutLbl.setText("Disabled (no Program Change assigned)",
                                  juce::dontSendNotification);
        } else {
            rawReadoutLbl.setText("Hardware #" + juce::String(displayPc)
                                  + "  (MIDI wire PC " + juce::String(displayPc - 1) + ")",
                                  juce::dontSendNotification);
        }
    }

    Options options;
    juce::Label titleLbl, hintLbl, pcLbl, rawReadoutLbl, chLbl;
    juce::Slider pcSlider;
    juce::ComboBox chCombo;
    juce::ToggleButton enableSwitchToggle;
    juce::TextButton clearBtn, applyBtn;
};

} // namespace Fanfare
