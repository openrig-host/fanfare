#pragma once

#include <JuceHeader.h>
#include "I18n.h"
#include <functional>
#include <memory>
#include <vector>

#include "BoutiqueLookAndFeel.h"
#include "ButtonRoles.h"
#include "FanfareThumbsBinaryData.h"
#include "StageSetupManager.h"
#include "ThemeManager.h"

namespace Fanfare {

inline juce::Image loadStageSetupArtwork(const juce::String& key) {
    if (key == "dual_rig")
        return juce::ImageCache::getFromMemory(FanfareThumbsData::setup_dual_rig_jpg,
                                               FanfareThumbsData::setup_dual_rig_jpgSize);
    if (key == "rack_interface")
        return juce::ImageCache::getFromMemory(FanfareThumbsData::setup_rack_interface_jpg,
                                               FanfareThumbsData::setup_rack_interface_jpgSize);
    if (key == "home_studio")
        return juce::ImageCache::getFromMemory(FanfareThumbsData::setup_home_studio_jpg,
                                               FanfareThumbsData::setup_home_studio_jpgSize);
    if (key == "synth_fortress")
        return juce::ImageCache::getFromMemory(FanfareThumbsData::setup_synth_fortress_jpg,
                                               FanfareThumbsData::setup_synth_fortress_jpgSize);
    return juce::ImageCache::getFromMemory(FanfareThumbsData::setup_single_board_jpg,
                                           FanfareThumbsData::setup_single_board_jpgSize);
}

// Compact popover to edit per-device MIDI conditioning (force channel,
// transpose, velocity curve, sustain polarity invert, and CC remap).
class DeviceConditioningPopover : public juce::Component {
public:
    DeviceConditioningPopover(DeviceAliasBinding initial,
                              std::function<void(const DeviceAliasBinding&)> onApply)
        : binding(std::move(initial)), applyCb(std::move(onApply)) {
        titleLbl.setText(TR_ID("label:8402d505", "CONDITIONING: ") + binding.aliasName.toUpperCase(), juce::dontSendNotification);
        titleLbl.setFont(juce::FontOptions("Barlow Condensed", 13.5f, juce::Font::bold));
        titleLbl.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::accent));
        addAndMakeVisible(titleLbl);

        hintLbl.setText(TR_ID("label:77711276", "Adjusts incoming MIDI from this device before your songs see it."),
                        juce::dontSendNotification);
        hintLbl.setFont(juce::FontOptions(11.0f));
        hintLbl.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::textDim));
        addAndMakeVisible(hintLbl);

        auto styleLbl = [](juce::Label& l, const juce::String& t) {
            l.setText(t, juce::dontSendNotification);
            l.setFont(juce::FontOptions("Barlow Condensed", 12.0f, juce::Font::bold));
            l.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::engrave));
        };

        styleLbl(chLbl, "FORCE CHANNEL"); addAndMakeVisible(chLbl);
        chCombo.addItem(TR_ID("menu:130f711a", "Keep Original"), 1);
        for (int c = 1; c <= 16; ++c)
            chCombo.addItem("Channel " + juce::String(c), c + 1);
        chCombo.setSelectedId(juce::jlimit(0, 16, binding.forceChannel) + 1, juce::dontSendNotification);
        addAndMakeVisible(chCombo);

        styleLbl(transLbl, "TRANSPOSE (ST)"); addAndMakeVisible(transLbl);
        transSlider.setSliderStyle(juce::Slider::IncDecButtons);
        transSlider.setRange(-24, 24, 1);
        transSlider.setValue(binding.transposeSemis, juce::dontSendNotification);
        addAndMakeVisible(transSlider);

        styleLbl(velCurveLbl, TR_ID("v21:vel_curve", "VELOCITY CURVE")); addAndMakeVisible(velCurveLbl);
        velCurveCombo.addItem(TR_ID("v21:vel_linear", "Linear (Default)"), 1);
        velCurveCombo.addItem(TR_ID("v21:vel_soft", "Soft (Boost Light)"), 2);
        velCurveCombo.addItem(TR_ID("v21:vel_hard", "Hard (Tame Heavy)"), 3);
        velCurveCombo.addItem(TR_ID("v21:vel_max", "Max (Fixed 127)"), 4);
        velCurveCombo.setSelectedId(juce::jlimit(0, 3, (int)binding.velocityCurve) + 1,
                                    juce::dontSendNotification);
        addAndMakeVisible(velCurveCombo);

        invertSusToggle.setButtonText(TR_ID("button:e9587efb", "Invert Sustain Pedal Polarity (CC 64)"));
        invertSusToggle.setToggleState(binding.invertSustain, juce::dontSendNotification);
        addAndMakeVisible(invertSusToggle);

        styleLbl(missingLbl, "MISSING INPUT");
        addAndMakeVisible(missingLbl);
        missingCombo.addItem("All MIDI inputs (legacy)", 1);
        missingCombo.addItem("Use Main Keys", 2);
        missingCombo.addItem("Leave unassigned", 3);
        missingCombo.setSelectedId(static_cast<int>(binding.missing) + 1, juce::dontSendNotification);
        addAndMakeVisible(missingCombo);

        styleLbl(ccLbl, "CC REMAP (e.g. 7->11, 20->1)"); addAndMakeVisible(ccLbl);
        ccEditor.setTextToShowWhenEmpty("Leave blank for none (format: 7->11, 20->1)",
                                        ThemeManager::get(Theme::Role::textDim));
        juce::StringArray parts;
        for (const auto& rm : binding.ccRemaps)
            parts.add(juce::String(rm.srcCC) + "->" + juce::String(rm.dstCC));
        ccEditor.setText(parts.joinIntoString(", "), false);
        addAndMakeVisible(ccEditor);

        applyBtn.setButtonText(TR_ID("button:9c7c71a2", "APPLY"));
        Fanfare::setButtonRole(applyBtn, Fanfare::ButtonRole::Primary);
        applyBtn.onClick = [this] {
            binding.forceChannel = chCombo.getSelectedId() - 1;
            binding.transposeSemis = (int)transSlider.getValue();
            binding.velocityCurve = velocityCurveFromInt(velCurveCombo.getSelectedId() - 1);
            binding.missing = static_cast<MissingMidiRole>(missingCombo.getSelectedId() - 1);
            binding.invertSustain = invertSusToggle.getToggleState();
            binding.ccRemaps.clear();
            juce::StringArray toks;
            toks.addTokens(ccEditor.getText(), ",;", "");
            for (const auto& tok : toks) {
                const int arrow = tok.indexOf("->");
                const int colon = tok.indexOfChar(':');
                const int sep = (arrow >= 0) ? arrow : colon;
                const int sepLen = (arrow >= 0) ? 2 : 1;
                if (sep > 0) {
                    const int s = tok.substring(0, sep).trim().getIntValue();
                    const int d = tok.substring(sep + sepLen).trim().getIntValue();
                    if (s >= 0 && s <= 127 && d >= 0 && d <= 127)
                        binding.ccRemaps.push_back({ s, d });
                }
            }
            if (applyCb) applyCb(binding);
            if (auto* cb = findParentComponentOfClass<juce::CallOutBox>())
                cb->dismiss();
        };
        addAndMakeVisible(applyBtn);

        setSize(330, 304);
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
        chLbl.setBounds(r1.removeFromLeft(115));
        chCombo.setBounds(r1);
        r.removeFromTop(8);

        auto r2 = r.removeFromTop(26);
        transLbl.setBounds(r2.removeFromLeft(115));
        transSlider.setBounds(r2);
        r.removeFromTop(8);

        auto r3 = r.removeFromTop(26);
        velCurveLbl.setBounds(r3.removeFromLeft(115));
        velCurveCombo.setBounds(r3);
        r.removeFromTop(8);

        invertSusToggle.setBounds(r.removeFromTop(24));
        r.removeFromTop(8);

        auto missingRow = r.removeFromTop(26);
        missingLbl.setBounds(missingRow.removeFromLeft(115));
        missingCombo.setBounds(missingRow);
        r.removeFromTop(8);
        ccLbl.setBounds(r.removeFromTop(16));
        ccEditor.setBounds(r.removeFromTop(26));
        r.removeFromTop(10);

        applyBtn.setBounds(r.removeFromRight(90).removeFromTop(28));
    }

private:
    DeviceAliasBinding binding;
    std::function<void(const DeviceAliasBinding&)> applyCb;
    juce::Label titleLbl, hintLbl, chLbl, transLbl, velCurveLbl, ccLbl, missingLbl;
    juce::ComboBox missingCombo;
    juce::ComboBox chCombo, velCurveCombo;
    juce::Slider transSlider;
    juce::ToggleButton invertSusToggle;
    juce::TextEditor ccEditor;
    juce::TextButton applyBtn;
};

// Visual card item in the left Stage Setup list.
class StageSetupCardButton : public juce::Component {
public:
    StageSetupCardButton(const StageSetupProfile& profile, bool isSelected, bool isActive,
                         std::function<void()> onClick)
        : setup(profile), selected(isSelected), active(isActive), clickCb(std::move(onClick)) {
        thumb = loadStageSetupArtwork(profile.artworkKey);
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }

    void paint(juce::Graphics& g) override {
        auto b = getLocalBounds().toFloat().reduced(2.0f);
        g.setColour(selected ? ThemeManager::get(Theme::Role::sunken).brighter(0.14f)
                             : ThemeManager::get(Theme::Role::sunken));
        g.fillRoundedRectangle(b, 6.0f);

        // Thumbnail on left
        auto imgArea = b.removeFromLeft(88.0f).reduced(5.0f);
        if (thumb.isValid()) {
            juce::Graphics::ScopedSaveState ss(g);
            juce::Path clip;
            clip.addRoundedRectangle(imgArea, 4.0f);
            g.reduceClipRegion(clip);
            g.drawImage(thumb, imgArea, juce::RectanglePlacement::fillDestination);
        }

        auto textArea = b.reduced(6.0f, 5.0f);
        auto topRow = textArea.removeFromTop(18.0f);
        if (active) {
            auto badge = topRow.removeFromRight(48.0f).reduced(0.0f, 1.0f);
            g.setColour(ThemeManager::get(Theme::Role::foh).withAlpha(0.25f));
            g.fillRoundedRectangle(badge, 3.0f);
            g.setColour(ThemeManager::get(Theme::Role::foh));
            g.setFont(juce::FontOptions(9.5f, juce::Font::bold));
            g.drawText(TR_ID("drawtext:48c24739", "ACTIVE"), badge, juce::Justification::centred);
        }

        g.setColour(ThemeManager::get(Theme::Role::text));
        g.setFont(juce::FontOptions(12.5f, juce::Font::bold));
        g.drawText(setup.name, topRow, juce::Justification::centredLeft, true);

        g.setColour(ThemeManager::get(Theme::Role::textDim));
        g.setFont(juce::FontOptions(10.5f));
        const juce::String snippet = setup.description.trim().isNotEmpty()
            ? setup.description.trim().replaceCharacters("\r\n", "  ")
            : (setup.audio.includeAudio && setup.audio.outputDeviceName.isNotEmpty()
                   ? ("Audio: " + setup.audio.outputDeviceName)
                   : "No stage notes yet");
        g.drawFittedText(snippet, textArea.toNearestInt(), juce::Justification::topLeft, 2);

        g.setColour(selected ? ThemeManager::get(Theme::Role::accent)
                             : ThemeManager::get(Theme::Role::border));
        g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(2.0f), 6.0f, selected ? 1.8f : 1.0f);
    }

    void mouseDown(const juce::MouseEvent&) override {
        if (clickCb) clickCb();
    }

private:
    StageSetupProfile setup;
    juce::Image thumb;
    bool selected = false;
    bool active = false;
    std::function<void()> clickCb;
};

// Full Stage Setups manager window.
class StageSetupModalComponent : public juce::Component,
                                 private juce::ChangeListener,
                                 private juce::Timer {
public:
    struct Callbacks {
        std::function<AudioSetupSnapshot()> captureCurrentAudio;
        std::function<void(const StageSetupProfile&)> activateSetup;
        std::function<void(juce::Component&)> showMidiControls;
        std::function<bool(const juce::String& deviceType, const juce::String& outputDeviceName)> isAudioDeviceAvailable;
    };

    explicit StageSetupModalComponent(Callbacks cbs)
        : callbacks(std::move(cbs)) {
        auto& mgr = StageSetupManager::getInstance();
        mgr.addChangeListener(this);
        mgr.setLiveMonitorActive(true);
        editingSetup = mgr.getActiveSetup();

        // Top live MIDI monitor bar
        monitorLbl.setText(TR_ID("label:3290aa1d", "Live MIDI Monitor: Play any key, pedal, or fader (CK88, nanoKONTROL2, Bluetooth...) to verify connections."),
                           juce::dontSendNotification);
        monitorLbl.setFont(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), 12.0f, juce::Font::bold));
        monitorLbl.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::foh));
        addAndMakeVisible(monitorLbl);

        // Left sidebar header & buttons
        listHeader.setText(TR_ID("label:abaff50d", "STAGE SETUPS"), juce::dontSendNotification);
        listHeader.setFont(juce::FontOptions("Barlow Condensed", 14.0f, juce::Font::bold));
        listHeader.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::accent));
        addAndMakeVisible(listHeader);

        setupListViewport.setViewedComponent(&setupListContent, false);
        setupListViewport.setScrollBarsShown(true, false);
        addAndMakeVisible(setupListViewport);

        newSetupBtn.setButtonText(TR_ID("button:d2b1f3d3", "+ NEW"));
        Fanfare::setButtonRole(newSetupBtn, Fanfare::ButtonRole::Primary);
        newSetupBtn.onClick = [this] {
            commitEditsToManager(false);
            const auto id = StageSetupManager::getInstance().createSetup("New Stage Setup");
            selectSetupById(id);
        };
        addAndMakeVisible(newSetupBtn);

        dupSetupBtn.setButtonText(TR_ID("button:a1502873", "DUPLICATE"));
        Fanfare::setButtonRole(dupSetupBtn, Fanfare::ButtonRole::Standard);
        dupSetupBtn.onClick = [this] {
            commitEditsToManager(false);
            const auto id = StageSetupManager::getInstance().createSetup(editingSetup.name + " (Copy)", editingSetup.id);
            selectSetupById(id);
        };
        addAndMakeVisible(dupSetupBtn);

        delSetupBtn.setButtonText("DELETE");
        Fanfare::setButtonRole(delSetupBtn, Fanfare::ButtonRole::Danger);
        delSetupBtn.onClick = [this] {
            if (StageSetupManager::getInstance().deleteSetup(editingSetup.id))
                selectSetupById(StageSetupManager::getInstance().getActiveSetupId());
        };
        addAndMakeVisible(delSetupBtn);

        exportBtn.setButtonText(TR_ID("button:397f0b45", "EXPORT..."));
        Fanfare::setButtonRole(exportBtn, Fanfare::ButtonRole::Standard);
        exportBtn.onClick = [this] { showSetupTransferMenu(false); };
        addAndMakeVisible(exportBtn);

        importBtn.setButtonText(TR_ID("button:0784a638", "IMPORT..."));
        Fanfare::setButtonRole(importBtn, Fanfare::ButtonRole::Standard);
        importBtn.onClick = [this] { showSetupTransferMenu(true); };
        addAndMakeVisible(importBtn);

        // Right detail panel
        auto styleEngraved = [](juce::Label& l, const juce::String& t) {
            l.setText(t, juce::dontSendNotification);
            l.setFont(juce::FontOptions("Barlow Condensed", 12.5f, juce::Font::bold));
            l.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::engrave));
        };

        styleEngraved(nameLbl, TR("SETUP NAME")); addAndMakeVisible(nameLbl);
        nameEditor.setFont(juce::FontOptions(14.0f, juce::Font::bold));
        nameEditor.onTextChange = [this] { editingSetup.name = nameEditor.getText(); };
        addAndMakeVisible(nameEditor);

        styleEngraved(artLbl, TR("CARD ART")); addAndMakeVisible(artLbl);
        artCombo.addItem(TR_ID("menu:4ca80165", "1-Board Stage"), 1);
        artCombo.addItem(TR_ID("menu:a4a84b9a", "2-Board Rig"), 2);
        artCombo.addItem(TR_ID("menu:a1970be8", "Rack & Interface"), 3);
        artCombo.addItem(TR_ID("menu:e37a45e4", "Home Studio"), 4);
        artCombo.addItem(TR_ID("menu:1c09f9b2", "1984 Synth Fortress"), 5);
        artCombo.onChange = [this] {
            static constexpr const char* kKeys[5] = { "single_board", "dual_rig", "rack_interface", "home_studio", "synth_fortress" };
            const int idx = juce::jlimit(0, 4, artCombo.getSelectedId() - 1);
            editingSetup.artworkKey = kKeys[idx];
            heroArt = loadStageSetupArtwork(editingSetup.artworkKey);
            repaint();
        };
        addAndMakeVisible(artCombo);

        styleEngraved(descLbl, TR("DESCRIPTION & STAGE NOTES (cabling, MIDI channels, IEM/FOH reminders)"));
        addAndMakeVisible(descLbl);
        descEditor.setMultiLine(true, true);
        descEditor.setReturnKeyStartsNewLine(true);
        descEditor.setFont(juce::FontOptions(12.5f));
        descEditor.setTextToShowWhenEmpty("Example: CK88 bottom (USB Ch 1), KeyLab 61 top (Ch 2), nanoKONTROL2 on USB hub, UMC1820 Out 1-2 FOH / Out 3-4 IEM.",
                                          ThemeManager::get(Theme::Role::textDim));
        descEditor.onTextChange = [this] { editingSetup.description = descEditor.getText(); };
        addAndMakeVisible(descEditor);

        // MIDI Device Aliases section
        styleEngraved(midiHeader, TR("MIDI KEYBOARDS & CONTROLLERS (UP TO 31 SIMULTANEOUS DEVICES)"));
        midiHeader.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::iem));
        addAndMakeVisible(midiHeader);

        midiHint.setText(TR_ID("label:b2cd801a", "Bind strips to a Role (e.g. @Main Keys or @Control Surface). Switch setups here and every song automatically follows your physical gear."),
                         juce::dontSendNotification);
        midiHint.setFont(juce::FontOptions(11.0f));
        midiHint.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::textDim));
        addAndMakeVisible(midiHint);

        addAliasBtn.setButtonText(TR_ID("button:7106870a", "+ ADD ROLE"));
        addAliasBtn.setTooltip(TR_ID("tooltip:1ccd8b81", "Add a new keyboard or MIDI controller role (e.g. Synth 3, nanoKONTROL2, Bluetooth Faders, Keytar)."));
        Fanfare::setButtonRole(addAliasBtn, Fanfare::ButtonRole::Standard);
        addAliasBtn.onClick = [this] { promptAddAlias(); };
        addAndMakeVisible(addAliasBtn);

        aliasViewport.setViewedComponent(&aliasListContent, false);
        aliasViewport.setScrollBarsShown(true, false);
        addAndMakeVisible(aliasViewport);

        // Audio routing section (platform-aware copy for CoreAudio vs ASIO)
#if JUCE_MAC
        styleEngraved(audioHeader, TR("AUDIO INTERFACE & COREAUDIO ROUTING"));
#else
        styleEngraved(audioHeader, TR("AUDIO INTERFACE & ASIO ROUTING"));
#endif
        audioHeader.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::foh));
        addAndMakeVisible(audioHeader);

#if JUCE_MAC
        includeAudioToggle.setButtonText(TR_ID("button:ce12bf05", "Switch CoreAudio Interface & FOH/IEM outputs when activating this setup"));
#else
        includeAudioToggle.setButtonText(TR_ID("button:471c49b9", "Switch Audio / ASIO Interface & FOH/IEM outputs when activating this setup"));
#endif
        includeAudioToggle.onClick = [this] {
            editingSetup.audio.includeAudio = includeAudioToggle.getToggleState();
            updateAudioSummary();
        };
        addAndMakeVisible(includeAudioToggle);

#if JUCE_MAC
        captureAudioBtn.setButtonText(TR_ID("button:8e5e10a3", "CAPTURE CURRENT COREAUDIO"));
        captureAudioBtn.setTooltip(TR_ID("tooltip:4cb62328", "Saves your currently active CoreAudio output/input devices (including Aggregate Devices), sample rate, buffer size, and FOH/IEM output channels into this setup."));
#else
        captureAudioBtn.setButtonText(TR_ID("button:2dc44499", "CAPTURE CURRENT AUDIO / ASIO"));
        captureAudioBtn.setTooltip(TR_ID("tooltip:ee14cd21", "Saves your currently active ASIO/WASAPI interface, sample rate, buffer size, and FOH/IEM output channels into this setup."));
#endif
        Fanfare::setButtonRole(captureAudioBtn, Fanfare::ButtonRole::Standard);
        captureAudioBtn.onClick = [this] {
            if (callbacks.captureCurrentAudio) {
                editingSetup.audio = callbacks.captureCurrentAudio();
                editingSetup.audio.includeAudio = true;
                includeAudioToggle.setToggleState(true, juce::dontSendNotification);
                audioAvailCache.clear();
                updateAudioSummary();
            }
        };
        addAndMakeVisible(captureAudioBtn);

        audioSummaryLbl.setFont(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), 11.5f, juce::Font::bold));
        audioSummaryLbl.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::text));
        addAndMakeVisible(audioSummaryLbl);

        midiControlsBtn.setButtonText(TR_ID("stage-midi:button", "MIDI Mappings"));
        midiControlsBtn.onClick = [this] {
            if (editingSetup.id != StageSetupManager::getInstance().getActiveSetupId())
                return;
            commitEditsToManager(false);
            callbacks.showMidiControls(midiControlsBtn);
        };
        addAndMakeVisible(midiControlsBtn);

        // Bottom actions
        helpGuideBtn.setButtonText(TR_ID("stage-setup:how-it-works", "How it works"));
        Fanfare::setButtonRole(helpGuideBtn, Fanfare::ButtonRole::Standard);
        helpGuideBtn.onClick = [this] { showHowItWorksDialog(); };
        addAndMakeVisible(helpGuideBtn);

        saveBtn.setButtonText(TR_ID("button:d6a7d73b", "SAVE CHANGES"));
        Fanfare::setButtonRole(saveBtn, Fanfare::ButtonRole::Standard);
        saveBtn.onClick = [this] {
            commitEditsToManager(false);
            rebuildSetupList();
        };
        addAndMakeVisible(saveBtn);

        activateBtn.setButtonText(TR_ID("button:23e8bc79", "ACTIVATE THIS SETUP"));
        Fanfare::setButtonRole(activateBtn, Fanfare::ButtonRole::Primary);
        activateBtn.onClick = [this] {
            commitEditsToManager(true);
            rebuildSetupList();
        };
        addAndMakeVisible(activateBtn);

        loadEditingSetupIntoUI();
        rebuildSetupList();
        setSize(940, 620);
        startTimerHz(10);
    }

    ~StageSetupModalComponent() override {
        stopTimer();
        auto& mgr = StageSetupManager::getInstance();
        mgr.setLiveMonitorActive(false);
        mgr.cancelLearn();
        mgr.removeChangeListener(this);
    }

    void paint(juce::Graphics& g) override {
        g.fillAll(ThemeManager::get(Theme::Role::panel));

        // Top live MIDI monitor bar
        const auto monBox = juce::Rectangle<float>(12.0f, 10.0f, (float)getWidth() - 24.0f, 30.0f);
        g.setColour(ThemeManager::get(Theme::Role::sunken));
        g.fillRoundedRectangle(monBox, 5.0f);
        g.setColour(midiFlashAlpha > 0.05f ? ThemeManager::get(Theme::Role::foh).withAlpha(midiFlashAlpha)
                                           : ThemeManager::get(Theme::Role::border));
        g.drawRoundedRectangle(monBox, 5.0f, midiFlashAlpha > 0.05f ? 1.6f : 1.0f);

        // Vertical divider between left sidebar and right details
        g.setColour(ThemeManager::get(Theme::Role::hairline));
        g.drawVerticalLine(274, 48.0f, (float)getHeight() - 12.0f);

        // Hero artwork preview in top-right of detail pane
        if (heroArt.isValid() && !heroRect.isEmpty()) {
            juce::Graphics::ScopedSaveState ss(g);
            juce::Path clip;
            clip.addRoundedRectangle(heroRect.toFloat(), 6.0f);
            g.reduceClipRegion(clip);
            g.drawImage(heroArt, heroRect.toFloat(), juce::RectanglePlacement::fillDestination);
            g.setColour(ThemeManager::get(Theme::Role::border));
            g.drawRoundedRectangle(heroRect.toFloat(), 6.0f, 1.0f);
        }

        // Audio card frame
        if (!audioCardRect.isEmpty()) {
            g.setColour(ThemeManager::get(Theme::Role::sunken));
            g.fillRoundedRectangle(audioCardRect.toFloat(), 6.0f);
            g.setColour(ThemeManager::get(Theme::Role::border));
            g.drawRoundedRectangle(audioCardRect.toFloat(), 6.0f, 1.0f);
        }
    }

    void resized() override {
        auto r = getLocalBounds().reduced(12, 10);

        // Top live MIDI monitor bar
        monitorLbl.setBounds(r.removeFromTop(30).reduced(10, 2));
        r.removeFromTop(10);

        // Left sidebar (254px)
        auto left = r.removeFromLeft(254);
        r.removeFromLeft(16);

        listHeader.setBounds(left.removeFromTop(22));
        left.removeFromTop(4);

        auto leftBtns2 = left.removeFromBottom(26);
        left.removeFromBottom(6);
        auto leftBtns1 = left.removeFromBottom(28);
        left.removeFromBottom(8);

        int bw1 = leftBtns1.getWidth() / 3;
        newSetupBtn.setBounds(leftBtns1.removeFromLeft(bw1).reduced(2, 0));
        dupSetupBtn.setBounds(leftBtns1.removeFromLeft(bw1).reduced(2, 0));
        delSetupBtn.setBounds(leftBtns1.reduced(2, 0));

        int bw2 = leftBtns2.getWidth() / 2;
        exportBtn.setBounds(leftBtns2.removeFromLeft(bw2).reduced(2, 0));
        importBtn.setBounds(leftBtns2.reduced(2, 0));

        setupListViewport.setBounds(left);
        layoutSetupCards();

        // Right detail pane
        auto bottomBar = r.removeFromBottom(32);
        r.removeFromBottom(10);
        helpGuideBtn.setBounds(bottomBar.removeFromLeft(130));
        midiControlsBtn.setBounds(bottomBar.removeFromLeft(120).reduced(4, 0));
        activateBtn.setBounds(bottomBar.removeFromRight(180));
        bottomBar.removeFromRight(8);
        saveBtn.setBounds(bottomBar.removeFromRight(120));

        // Top metadata row + hero thumbnail on the right
        auto metaArea = r.removeFromTop(122);
        heroRect = metaArea.removeFromRight(196).reduced(0, 2);
        metaArea.removeFromRight(12);

        auto nameRow = metaArea.removeFromTop(44);
        auto artCol = nameRow.removeFromRight(140);
        nameRow.removeFromRight(8);
        nameLbl.setBounds(nameRow.removeFromTop(16));
        nameEditor.setBounds(nameRow);
        artLbl.setBounds(artCol.removeFromTop(16));
        artCombo.setBounds(artCol);

        metaArea.removeFromTop(6);
        descLbl.setBounds(metaArea.removeFromTop(16));
        descEditor.setBounds(metaArea);
        r.removeFromTop(10);

        // Audio / ASIO card at bottom of right pane
        audioCardRect = r.removeFromBottom(96);
        auto audioInner = audioCardRect.reduced(10, 8);
        auto audioTop = audioInner.removeFromTop(24);
        audioHeader.setBounds(audioTop.removeFromLeft(audioTop.getWidth() - 210));
        captureAudioBtn.setBounds(audioTop);
        audioInner.removeFromTop(4);
        includeAudioToggle.setBounds(audioInner.removeFromTop(22));
        audioInner.removeFromTop(4);
        audioSummaryLbl.setBounds(audioInner);
        r.removeFromBottom(10);

        // MIDI Device Aliases section (fills remaining middle space)
        auto midiTop = r.removeFromTop(24);
        midiHeader.setBounds(midiTop.removeFromLeft(midiTop.getWidth() - 104));
        addAliasBtn.setBounds(midiTop);
        midiHint.setBounds(r.removeFromTop(18));
        r.removeFromTop(4);
        aliasViewport.setBounds(r);
        layoutAliasRows();
    }

private:
    void showSetupTransferMenu(bool importing) {
        juce::PopupMenu menu;
        menu.addItem(1, importing ? TR_ID("stage-transfer:import-one", "Import one setup...")
                                 : TR_ID("stage-transfer:export-one", "Export selected setup..."));
        menu.addItem(2, importing ? TR_ID("stage-transfer:restore-all", "Restore all setups...")
                                 : TR_ID("stage-transfer:export-all", "Export all setups..."));
        juce::Component::SafePointer<StageSetupModalComponent> safe(this);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(importing ? &importBtn : &exportBtn),
            [safe, importing](int choice) {
                if (safe != nullptr && choice > 0)
                    safe->chooseSetupTransferFile(importing, choice == 1);
            });
    }

    void chooseSetupTransferFile(bool importing, bool single) {
        auto& manager = StageSetupManager::getInstance();
        manager.cancelLearn();
        auto start = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory);
        juce::String title;
        if (importing) {
            title = single ? TR_ID("stage-transfer:import-one-title", "Import One Stage Setup")
                           : TR_ID("stage-transfer:restore-all-title", "Restore All Stage Setups");
        } else {
            commitEditsToManager(false);
            title = single ? TR_ID("stage-transfer:export-one-title", "Export Selected Stage Setup")
                           : TR_ID("stage-transfer:export-all-title", "Export All Stage Setups");
            const auto name = juce::File::createLegalFileName(editingSetup.name);
            start = start.getChildFile(single && name.isNotEmpty() ? name + ".json"
                                                                  : "Fanfare-Stage-Setups.json");
        }
        const auto setupId = editingSetup.id;
        juce::Component::SafePointer<StageSetupModalComponent> safe(this);
        fileChooser = std::make_unique<juce::FileChooser>(title, start, "*.json");
        const auto mode = importing ? juce::FileBrowserComponent::openMode
            : juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting;
        fileChooser->launchAsync(mode | juce::FileBrowserComponent::canSelectFiles,
            [safe, importing, single, setupId](const juce::FileChooser& chooser) {
                const auto file = chooser.getResult();
                if (safe == nullptr || file == juce::File{})
                    return;
                auto& manager = StageSetupManager::getInstance();
                if (!importing) {
                    const bool ok = single ? manager.exportSetupToFile(setupId, file)
                                           : manager.exportToFile(file);
                    if (!ok)
                        safe->showTransferError(TR_ID("stage-transfer:export-error",
                            "Fanfare could not write the export file."));
                } else if (single) {
                    safe->commitEditsToManager(false);
                    const auto importedId = manager.importSetupFromFile(file);
                    if (importedId.isNotEmpty())
                        safe->selectSetupById(importedId);
                    else
                        safe->showTransferError(TR_ID("stage-transfer:import-error",
                            "Fanfare could not import this setup. Check the export and settings folder."));
                } else {
                    juce::AlertWindow::showAsync(juce::MessageBoxOptions()
                        .withIconType(juce::MessageBoxIconType::WarningIcon)
                        .withTitle(TR_ID("stage-transfer:restore-all-title", "Restore All Stage Setups"))
                        .withMessage(TR_ID("stage-transfer:restore-confirm",
                            "Restoring this backup replaces every Stage Setup on this computer."))
                        .withButton(TR_ID("stage-transfer:replace-setups", "Replace setups"))
                        .withButton(TR_ID("stage-transfer:cancel", "Cancel"))
                        .withAssociatedComponent(safe.getComponent()),
                        [safe, file](int result) {
                            if (safe == nullptr || result != 1)
                                return;
                            auto& manager = StageSetupManager::getInstance();
                            if (manager.importFromFile(file))
                                safe->selectSetupById(manager.getActiveSetupId());
                            else
                                safe->showTransferError(TR_ID("stage-transfer:restore-error",
                                    "Fanfare could not restore this backup. Choose a full Stage Setups export."));
                        });
                }
            });
    }

    void showTransferError(const juce::String& message) {
        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
            TR_ID("stage-transfer:title", "Stage Setup Transfer"), message,
            TR_ID("stage-transfer:ok", "OK"), this);
    }

    void changeListenerCallback(juce::ChangeBroadcaster*) override {
        auto& mgr = StageSetupManager::getInstance();
        // Refresh if Click-to-Learn completed on MIDI thread, preserving only
        // aliases manually modified in this editor session.
        for (const auto& s : mgr.getAllSetups()) {
            if (s.id == editingSetup.id) {
                for (const auto& incoming : s.bindings) {
                    if (locallyEditedAliases.contains(incoming.aliasName, true))
                        continue;
                    auto it = std::find_if(editingSetup.bindings.begin(), editingSetup.bindings.end(),
                        [&](const auto& cur) { return cur.aliasName.equalsIgnoreCase(incoming.aliasName); });
                    if (it != editingSetup.bindings.end())
                        *it = incoming;
                    else
                        editingSetup.bindings.push_back(incoming);
                }
                break;
            }
        }
        if (mgr.didLastSaveFail())
            showWriteFailedStatus();
        updateMidiControlsButtonState();
        rebuildAliasRows();
        rebuildSetupList();
    }

    void showWriteFailedStatus() {
        monitorLbl.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::danger));
        monitorLbl.setText(
            TR_ID("cc-stage:write-failed",
                  "Could not write Stage Setup file to disk. Check folder permissions."),
            juce::dontSendNotification);
        repaint();
    }

    void timerCallback() override {
        const auto snap = StageSetupManager::getInstance().getLastLiveMidi();
        if (snap.timestampMs != lastSeenMidiTs && snap.summary.isNotEmpty()) {
            lastSeenMidiTs = snap.timestampMs;
            midiFlashAlpha = 1.0f;
            monitorLbl.setText(TR_ID("label:f643f5c9", "Live MIDI:  ") + snap.deviceName + "   |   " + snap.summary,
                               juce::dontSendNotification);
            repaint();
        } else if (midiFlashAlpha > 0.0f) {
            midiFlashAlpha = juce::jmax(0.0f, midiFlashAlpha - 0.12f);
            repaint();
        }
    }

    void selectSetupById(const juce::String& id) {
        locallyEditedAliases.clear();
        for (const auto& s : StageSetupManager::getInstance().getAllSetups()) {
            if (s.id == id) {
                editingSetup = s;
                break;
            }
        }
        loadEditingSetupIntoUI();
        rebuildSetupList();
    }

    void commitEditsToManager(bool alsoActivate) {
        locallyEditedAliases.clear();
        editingSetup.name = nameEditor.getText().trim().isNotEmpty()
            ? nameEditor.getText().trim() : "Unnamed Stage Setup";
        editingSetup.description = descEditor.getText();
        auto& mgr = StageSetupManager::getInstance();
        mgr.updateSetup(editingSetup);
        if (alsoActivate) {
            mgr.setActiveSetupById(editingSetup.id);
            if (callbacks.activateSetup)
                callbacks.activateSetup(editingSetup);
        }
        if (mgr.didLastSaveFail())
            showWriteFailedStatus();
    }

    void loadEditingSetupIntoUI() {
        nameEditor.setText(editingSetup.name, false);
        descEditor.setText(editingSetup.description, false);
        int artId = 1;
        if (editingSetup.artworkKey == "dual_rig") artId = 2;
        else if (editingSetup.artworkKey == "rack_interface") artId = 3;
        else if (editingSetup.artworkKey == "home_studio") artId = 4;
        else if (editingSetup.artworkKey == "synth_fortress") artId = 5;
        artCombo.setSelectedId(artId, juce::dontSendNotification);
        heroArt = loadStageSetupArtwork(editingSetup.artworkKey);
        includeAudioToggle.setToggleState(editingSetup.audio.includeAudio, juce::dontSendNotification);
        updateMidiControlsButtonState();
        updateAudioSummary();
        rebuildAliasRows();
        repaint();
    }

    void updateMidiControlsButtonState() {
        const bool isActive = editingSetup.id == StageSetupManager::getInstance().getActiveSetupId();
        midiControlsBtn.setEnabled(isActive);
        midiControlsBtn.setTooltip(isActive
            ? TR_ID("stage-midi:open-active-tip", "Review and learn shared MIDI controls for this active Stage Setup.")
            : TR_ID("stage-midi:activate-first-tip", "Activate this Stage Setup first to edit its MIDI Mappings."));
    }

    void updateAudioSummary() {
        const auto& a = editingSetup.audio;
        if (a.outputDeviceName.isEmpty()) {
            audioSummaryLbl.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::textDim));
#if JUCE_MAC
            audioSummaryLbl.setText(TR_ID("label:c7c1ce42", "No audio interface captured yet. Click 'Capture Current CoreAudio' while your interface is connected."),
                                    juce::dontSendNotification);
#else
            audioSummaryLbl.setText(TR_ID("label:f4472e92", "No audio interface captured yet. Click 'Capture Current Audio / ASIO' while your interface is connected."),
                                    juce::dontSendNotification);
#endif
            return;
        }
        bool avail = true;
        if (callbacks.isAudioDeviceAvailable) {
            const juce::String cacheKey = a.deviceTypeName + "|" + a.outputDeviceName;
            auto it = audioAvailCache.find(cacheKey);
            if (it == audioAvailCache.end()) {
                avail = callbacks.isAudioDeviceAvailable(a.deviceTypeName, a.outputDeviceName);
                audioAvailCache[cacheKey] = avail;
            } else {
                avail = it->second;
            }
        }

        juce::String status = avail ? "[CONNECTED] " : "[UNPLUGGED] ";
        audioSummaryLbl.setColour(juce::Label::textColourId,
                                  avail ? ThemeManager::get(Theme::Role::foh)
                                        : ThemeManager::get(Theme::Role::textDim));
        juce::String devDesc = a.outputDeviceName;
        if (a.inputDeviceName.isNotEmpty() && a.inputDeviceName != a.outputDeviceName)
            devDesc = "Out: " + a.outputDeviceName + " / In: " + a.inputDeviceName;
        juce::String txt = status + a.deviceTypeName + ": " + devDesc
            + " @ " + juce::String((int)a.sampleRate) + " Hz / " + juce::String(a.bufferSize) + " buf"
            + "  |  FOH Out " + juce::String(a.fohOutputOffset + 1) + "-" + juce::String(a.fohOutputOffset + 2)
            + "  |  IEM Out " + juce::String(a.iemOutputOffset + 1) + "-" + juce::String(a.iemOutputOffset + 2);
        audioSummaryLbl.setText(txt, juce::dontSendNotification);
    }

    void scheduleRebuildSetupList() {
        juce::Component::SafePointer<StageSetupModalComponent> safe(this);
        juce::MessageManager::callAsync([safe] {
            if (safe != nullptr) safe->rebuildSetupList();
        });
    }

    void scheduleRebuildAliasRows() {
        juce::Component::SafePointer<StageSetupModalComponent> safe(this);
        juce::MessageManager::callAsync([safe] {
            if (safe != nullptr) safe->rebuildAliasRows();
        });
    }

    void rebuildSetupList() {
        setupCards.clear();
        setupListContent.removeAllChildren();
        const auto all = StageSetupManager::getInstance().getAllSetups();
        const auto activeId = StageSetupManager::getInstance().getActiveSetupId();
        for (const auto& s : all) {
            auto* card = new StageSetupCardButton(
                s, s.id == editingSetup.id, s.id == activeId,
                [this, id = s.id] {
                    commitEditsToManager(false);
                    juce::Component::SafePointer<StageSetupModalComponent> safe(this);
                    juce::MessageManager::callAsync([safe, id] {
                        if (safe != nullptr) safe->selectSetupById(id);
                    });
                });
            setupCards.add(card);
            setupListContent.addAndMakeVisible(card);
        }
        delSetupBtn.setEnabled(all.size() > 1);
        layoutSetupCards();
    }

    void layoutSetupCards() {
        const int w = juce::jmax(180, setupListViewport.getWidth() - 12);
        const int cardH = 66;
        int y = 0;
        for (auto* c : setupCards) {
            c->setBounds(0, y, w, cardH);
            y += cardH + 6;
        }
        setupListContent.setSize(w, juce::jmax(y, setupListViewport.getHeight()));
    }

    struct AliasRowComp : public juce::Component {
        juce::Label statusPill;
        juce::Label aliasLbl;
        juce::ComboBox deviceCombo;
        juce::TextButton learnBtn;
        juce::TextButton tweakBtn;
        juce::TextButton removeBtn;

        void resized() override {
            auto r = getLocalBounds().reduced(2, 2);
            statusPill.setBounds(r.removeFromLeft(84));
            r.removeFromLeft(6);
            aliasLbl.setBounds(r.removeFromLeft(128));
            r.removeFromLeft(6);
            removeBtn.setBounds(r.removeFromRight(26));
            r.removeFromRight(4);
            tweakBtn.setBounds(r.removeFromRight(76));
            r.removeFromRight(4);
            learnBtn.setBounds(r.removeFromRight(86));
            r.removeFromRight(6);
            deviceCombo.setBounds(r);
        }
    };

    void rebuildAliasRows() {
        aliasRows.clear();
        aliasListContent.removeAllChildren();

        const auto available = juce::MidiInput::getAvailableDevices();
        juce::StringArray availNames;
        for (const auto& d : available)
            availNames.add(d.name);

        const auto& mgr = StageSetupManager::getInstance();
        const bool learnArmed = mgr.isLearnArmed();
        const juce::String learnAlias = mgr.getLearnAliasName();

        for (size_t i = 0; i < editingSetup.bindings.size(); ++i) {
            const auto& b = editingSetup.bindings[i];
            auto* row = new AliasRowComp();

            const bool isAssigned = b.physicalDeviceName.isNotEmpty();
            const int matchCount = isAssigned
                ? static_cast<int>(std::count_if(availNames.begin(), availNames.end(),
                      [&](const juce::String& nm) { return nm.equalsIgnoreCase(b.physicalDeviceName); }))
                : 0;
            const bool isConnected = matchCount == 1;
            const bool isAmbiguous = matchCount > 1;

            row->statusPill.setJustificationType(juce::Justification::centred);
            row->statusPill.setFont(juce::FontOptions(10.0f, juce::Font::bold));
            if (isConnected) {
                row->statusPill.setText(TR_ID("label:7dd59ac7", "CONNECTED"), juce::dontSendNotification);
                row->statusPill.setColour(juce::Label::backgroundColourId, ThemeManager::get(Theme::Role::foh).withAlpha(0.22f));
                row->statusPill.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::foh));
            } else if (isAmbiguous) {
                row->statusPill.setText(TR_ID("stage-midi:status-ambiguous", "AMBIGUOUS"), juce::dontSendNotification);
                row->statusPill.setColour(juce::Label::backgroundColourId, ThemeManager::get(Theme::Role::warn).withAlpha(0.22f));
                row->statusPill.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::warn));
            } else if (isAssigned) {
                row->statusPill.setText(TR_ID("label:67f6536d", "UNPLUGGED"), juce::dontSendNotification);
                row->statusPill.setColour(juce::Label::backgroundColourId, ThemeManager::get(Theme::Role::sunken));
                row->statusPill.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::textDim));
            } else {
                row->statusPill.setText(TR_ID("label:2dcb79b9", "UNASSIGNED"), juce::dontSendNotification);
                row->statusPill.setColour(juce::Label::backgroundColourId, ThemeManager::get(Theme::Role::accent).withAlpha(0.18f));
                row->statusPill.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::accent));
            }
            row->addAndMakeVisible(row->statusPill);

            row->aliasLbl.setText("@" + b.aliasName, juce::dontSendNotification);
            row->aliasLbl.setFont(juce::FontOptions(12.5f, juce::Font::bold));
            row->aliasLbl.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::text));
            row->addAndMakeVisible(row->aliasLbl);

            row->deviceCombo.addItem(TR_ID("menu:6141d134", "(Not Assigned)"), 1);
            int selectedId = 1;
            int nextId = 2;
            for (const auto& nm : availNames) {
                row->deviceCombo.addItem(nm, nextId);
                if (nm.equalsIgnoreCase(b.physicalDeviceName))
                    selectedId = nextId;
                ++nextId;
            }
            if (isAssigned && !isConnected) {
                row->deviceCombo.addItem(b.physicalDeviceName + " (UNPLUGGED)", nextId);
                selectedId = nextId;
            }
            row->deviceCombo.setSelectedId(selectedId, juce::dontSendNotification);
            row->deviceCombo.onChange = [this, i, combo = &row->deviceCombo, availNames] {
                const int id = combo->getSelectedId();
                if (id <= 1) {
                    editingSetup.bindings[i].physicalDeviceName.clear();
                } else if (id - 2 < availNames.size()) {
                    editingSetup.bindings[i].physicalDeviceName = availNames[id - 2];
                }
                locallyEditedAliases.addIfNotAlreadyThere(editingSetup.bindings[i].aliasName);
                scheduleRebuildAliasRows();
            };
            row->addAndMakeVisible(row->deviceCombo);

            const bool thisLearning = learnArmed && learnAlias.equalsIgnoreCase(b.aliasName);
            row->learnBtn.setButtonText(thisLearning ? "TAP KEY..." : "LEARN");
            row->learnBtn.setTooltip(TR_ID("tooltip:bd933ae5", "Click then press any key or move any fader on the physical device to assign it."));
            Fanfare::setButtonRole(row->learnBtn, thisLearning ? Fanfare::ButtonRole::Danger
                                                               : Fanfare::ButtonRole::Standard);
            row->learnBtn.onClick = [this, alias = b.aliasName, thisLearning] {
                auto& m = StageSetupManager::getInstance();
                if (thisLearning) {
                    m.cancelLearn();
                } else {
                    commitEditsToManager(false);
                    m.armLearnForAlias(editingSetup.id, alias);
                }
                scheduleRebuildAliasRows();
            };
            row->addAndMakeVisible(row->learnBtn);

            const bool hasCond = (b.forceChannel > 0 || b.transposeSemis != 0 ||
                                  b.velocityCurve != VelocityCurve::Linear ||
                                  b.invertSustain || !b.ccRemaps.empty());
            row->tweakBtn.setButtonText(hasCond ? "TWEAK *" : "TWEAK");
            row->tweakBtn.setTooltip(TR_ID("tooltip:505767de", "Set per-device Force Channel, Transpose, Velocity Curve, Invert Sustain, or CC Remaps."));
            Fanfare::setButtonRole(row->tweakBtn, hasCond ? Fanfare::ButtonRole::Primary
                                                          : Fanfare::ButtonRole::Standard);
            row->tweakBtn.onClick = [this, i, btn = &row->tweakBtn] {
                auto content = std::make_unique<DeviceConditioningPopover>(
                    editingSetup.bindings[i],
                    [this, i](const DeviceAliasBinding& updated) {
                        if (i < editingSetup.bindings.size()) {
                            editingSetup.bindings[i] = updated;
                            rebuildAliasRows();
                        }
                    });
                juce::CallOutBox::launchAsynchronously(
                    std::move(content), btn->getScreenBounds(), nullptr);
            };
            row->addAndMakeVisible(row->tweakBtn);

            row->removeBtn.setButtonText("X");
            row->removeBtn.setTooltip(TR_ID("tooltip:7e2fdfaf", "Remove this global device role from all setups."));
            Fanfare::setButtonRole(row->removeBtn, Fanfare::ButtonRole::Standard);
            row->removeBtn.onClick = [this, alias = b.aliasName] {
                commitEditsToManager(false);
                StageSetupManager::getInstance().removeGlobalAlias(alias);
                juce::Component::SafePointer<StageSetupModalComponent> safe(this);
                const auto curId = editingSetup.id;
                juce::MessageManager::callAsync([safe, curId] {
                    if (safe != nullptr) safe->selectSetupById(curId);
                });
            };
            row->addAndMakeVisible(row->removeBtn);

            aliasRows.add(row);
            aliasListContent.addAndMakeVisible(row);
        }
        layoutAliasRows();
    }

    void layoutAliasRows() {
        const int w = juce::jmax(400, aliasViewport.getWidth() - 14);
        const int rowH = 32;
        int y = 0;
        for (auto* r : aliasRows) {
            r->setBounds(0, y, w, rowH);
            y += rowH + 4;
        }
        aliasListContent.setSize(w, juce::jmax(y, aliasViewport.getHeight()));
    }

    void showHowItWorksDialog() {
#if JUCE_MAC
        const juce::String guide =
            "WHAT STAGE SETUPS DOES\n"
            "Stage Setups separates your physical hardware (keyboards, fader controllers, pedals, and CoreAudio interface) from your saved songs.\n"
            "Instead of tying a song to a raw MIDI port name, your strips target logical Roles like @Main Keys, @Upper Keys, or @Control Surface.\n\n"
            "HOW TO USE IT (3 STEPS)\n"
            "1. Assign Devices: On each Role row, pick your physical keyboard/controller from the dropdown - or click LEARN and tap any key or fader.\n"
            "2. Bind Your Strips: In a strip's MIDI Input menu, choose a Stage Setup Role (e.g. @Main Keys) instead of a physical port.\n"
            "3. Switch Setups Anytime: Create setups for each band or studio rig (with your own Name, Notes, Card Art, and optional CoreAudio routing). Switch from Rig > Switch Stage Setup with zero song edits.\n\n"
            "REAL-WORLD USE CASES\n"
            "- 1-Board vs. 2-Board Bands: In your 2-board setup, map @Main Keys = CK88 and @Upper Keys = KeyLab 61. For a 1-board gig, point BOTH @Main Keys and @Upper Keys to your CK88.\n"
            "- Swapping CoreAudio Interfaces: Click 'Capture Current CoreAudio' to save your CK88 USB audio (FOH Out 1-2) in one setup and your multi-channel rack interface or macOS Aggregate Device (FOH Out 1-2, IEM Out 3-4) in another.\n"
            "- Swapping Fader Controllers: Swap a nanoKONTROL2 for an M-VAVE SMC-Mixer or Bluetooth box on @Control Surface, and click TWEAK to remap CCs or invert sustain polarity if needed.\n"
            "- Separate Input & Output Devices: If a setup's input device is unplugged at a gig, Fanfare still switches your output device cleanly instead of aborting the switch.";
#else
        const juce::String guide =
            "WHAT STAGE SETUPS DOES\n"
            "Stage Setups separates your physical hardware (keyboards, fader controllers, pedals, and ASIO audio interface) from your saved songs.\n"
            "Instead of tying a song to a raw USB port like '2- Yamaha CK88', your strips target logical Roles like @Main Keys, @Upper Keys, or @Control Surface.\n\n"
            "HOW TO USE IT (3 STEPS)\n"
            "1. Assign Devices: On each Role row, pick your physical keyboard/controller from the dropdown - or click LEARN and tap any key or fader.\n"
            "2. Bind Your Strips: In a strip's MIDI Input menu, choose a Stage Setup Role (e.g. @Main Keys) instead of a physical port.\n"
            "3. Switch Setups Anytime: Create setups for each band or studio rig (with your own Name, Notes, Card Art, and optional Audio/ASIO routing). Switch from Rig > Switch Stage Setup with zero song edits.\n\n"
            "REAL-WORLD USE CASES\n"
            "- 1-Board vs. 2-Board Bands: In your 2-board setup, map @Main Keys = CK88 and @Upper Keys = KeyLab 61. For a 1-board gig, point BOTH @Main Keys and @Upper Keys to your CK88.\n"
            "- Swapping Audio Interfaces: Click 'Capture Current Audio / ASIO' to save your CK88 onboard audio (FOH Out 1-2) in one setup and your rack interface (e.g. Behringer UMC1820 ASIO, FOH Out 1-2, IEM Out 3-4) in another.\n"
            "- Swapping Fader Controllers: Swap a nanoKONTROL2 for an M-VAVE SMC-Mixer or Bluetooth box on @Control Surface, and click TWEAK to remap CCs or invert sustain polarity if needed.\n"
            "- Windows USB Port Renaming: If Windows renames a port to '2- MIDI Device' on another USB hub, click LEARN once here instead of editing every song in your setlist.";
#endif
        juce::AlertWindow::showMessageBoxAsync(
            juce::MessageBoxIconType::InfoIcon,
            "Stage Setups - Quick Guide",
            guide,
            "Got It");
    }

    void promptAddAlias() {
        auto* aw = new juce::AlertWindow("Add MIDI Device Role",
                                         "Enter a role name (e.g. Synth 3, nanoKONTROL2, Bluetooth Faders, Keytar):",
                                         juce::MessageBoxIconType::NoIcon);
        aw->addTextEditor("alias", "", "Role Name:");
        aw->addButton("Add", 1, juce::KeyPress(juce::KeyPress::returnKey));
        aw->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
        aw->enterModalState(true, juce::ModalCallbackFunction::create([this, aw](int res) {
            if (res == 1) {
                const auto name = aw->getTextEditorContents("alias").trim();
                if (name.isNotEmpty()) {
                    commitEditsToManager(false);
                    StageSetupManager::getInstance().addGlobalAlias(name);
                    selectSetupById(editingSetup.id);
                }
            }
            delete aw;
        }));
    }

    Callbacks callbacks;
    StageSetupProfile editingSetup;
    juce::StringArray locallyEditedAliases;
    juce::Image heroArt;
    juce::Rectangle<int> heroRect;
    juce::Rectangle<int> audioCardRect;

    juce::Label monitorLbl;
    juce::int64 lastSeenMidiTs = 0;
    float midiFlashAlpha = 0.0f;

    juce::Label listHeader;
    juce::Viewport setupListViewport;
    juce::Component setupListContent;
    juce::OwnedArray<StageSetupCardButton> setupCards;
    juce::TextButton newSetupBtn, dupSetupBtn, delSetupBtn, exportBtn, importBtn;

    juce::Label nameLbl, artLbl, descLbl;
    juce::TextEditor nameEditor, descEditor;
    juce::ComboBox artCombo;

    juce::Label midiHeader, midiHint;
    juce::TextButton addAliasBtn;
    juce::Viewport aliasViewport;
    juce::Component aliasListContent;
    juce::OwnedArray<AliasRowComp> aliasRows;

    juce::Label audioHeader, audioSummaryLbl;
    juce::ToggleButton includeAudioToggle;
    juce::TextButton captureAudioBtn;

    juce::TextButton helpGuideBtn, saveBtn, activateBtn, midiControlsBtn;
    std::unique_ptr<juce::FileChooser> fileChooser;
    std::map<juce::String, bool> audioAvailCache;
};

class StageSetupDialogWindow final : public juce::DialogWindow {
public:
    StageSetupDialogWindow(StageSetupModalComponent* content)
        : juce::DialogWindow("Stage Setups - Keyboards, Controllers & Audio Routing",
                             ThemeManager::get(Theme::Role::panel), true, true) {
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

inline void showStageSetupsWindow(StageSetupModalComponent::Callbacks callbacks) {
    auto* comp = new StageSetupModalComponent(std::move(callbacks));
    new StageSetupDialogWindow(comp);
}

} // namespace Fanfare
