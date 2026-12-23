#pragma once

#include <JuceHeader.h>
#include "I18n.h"
#include "SetlistManager.h"
#include "BoutiqueLookAndFeel.h"
#include "ButtonRoles.h"
#include "ProgramChangePickerPopover.h"
#include "SetupMidiTriggers.h"
#include "ThemeManager.h"

namespace Fanfare {

class SetlistPanel : public juce::Component,
                     public juce::ListBoxModel,
                     public juce::DragAndDropTarget,
                     public juce::ChangeListener {
public:
    SetlistPanel() {
        listName.setJustificationType(juce::Justification::centredLeft);
        listName.setFont(BoutiqueLookAndFeel::uiFont(13.0f, true));
        addAndMakeVisible(listName);
        updateListName();
        listBox.setModel(this);
        listBox.setRowHeight(24);
        listBox.setColour(juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
        addAndMakeVisible(listBox);

        addBtn.setButtonText(TR_ID("button:0883a294", "+ SONG"));
        setButtonRole(addBtn, ButtonRole::Primary);
        addBtn.onClick = [this] {
            if (onAddCurrentRequested)
                onAddCurrentRequested();
        };
        addAndMakeVisible(addBtn);

        removeBtn.setButtonText("REMOVE");
        setButtonRole(removeBtn, ButtonRole::Danger);
        removeBtn.onClick = [this] {
            int sel = listBox.getSelectedRow();
            if (sel >= 0) {
                SetlistManager::getInstance().removeSetup(sel);
            }
        };
        addAndMakeVisible(removeBtn);

        moveUpBtn.setButtonText(TR_ID("button:fb0b98a6", "UP"));
        setButtonRole(moveUpBtn, ButtonRole::Standard);
        moveUpBtn.onClick = [this] {
            int sel = listBox.getSelectedRow();
            if (sel > 0) {
                SetlistManager::getInstance().moveSetupUp(sel);
                listBox.selectRow(sel - 1);
            }
        };
        addAndMakeVisible(moveUpBtn);

        moveDownBtn.setButtonText(TR_ID("button:1d3aa9cc", "DN"));
        setButtonRole(moveDownBtn, ButtonRole::Standard);
        moveDownBtn.onClick = [this] {
            int sel = listBox.getSelectedRow();
            if (sel >= 0 && sel < SetlistManager::getInstance().getSetupsSnapshot().size() - 1) {
                SetlistManager::getInstance().moveSetupDown(sel);
                listBox.selectRow(sel + 1);
            }
        };
        addAndMakeVisible(moveDownBtn);

        saveBtn.setButtonText("SAVE");
        setButtonRole(saveBtn, ButtonRole::Standard);
        saveBtn.onClick = [this] { chooseSave(); };
        addAndMakeVisible(saveBtn);

        loadBtn.setButtonText(TR_ID("button:0e1135eb", "OPEN"));
        setButtonRole(loadBtn, ButtonRole::Standard);
        loadBtn.onClick = [this] { chooseLoad(); };
        addAndMakeVisible(loadBtn);

        clearBtn.setButtonText("CLEAR");
        setButtonRole(clearBtn, ButtonRole::Danger);
        clearBtn.onClick = [this] {
            SetlistManager::getInstance().clearSetlist();
        };
        addAndMakeVisible(clearBtn);

        SetlistManager::getInstance().addChangeListener(this);
    }

    ~SetlistPanel() override {
        SetlistManager::getInstance().removeChangeListener(this);
    }

    std::function<void()> onAddCurrentRequested;
    std::function<void(const juce::File&, int)> onLoadSetupRequested;
    std::function<bool()> isPcSwitchModeEnabled;
    std::function<void()> onEnablePcSwitchMode;

    void chooseSave() {
        const auto current = SetlistManager::getInstance().getCurrentSetlistFile();
        fileChooser = std::make_unique<juce::FileChooser>(
            "Save Setlist", current != juce::File{} ? current : RigLibrary::getSetsDirectory(),
            "*.orsetlist");
        juce::Component::SafePointer<SetlistPanel> safeThis(this);
        fileChooser->launchAsync(juce::FileBrowserComponent::saveMode |
                                     juce::FileBrowserComponent::canSelectFiles |
                                     juce::FileBrowserComponent::warnAboutOverwriting,
            [safeThis](const juce::FileChooser& fc) {
                if (safeThis == nullptr || fc.getResult() == juce::File{})
                    return;
                auto file = fc.getResult();
                if (!file.hasFileExtension("orsetlist"))
                    file = file.withFileExtension(".orsetlist");
                if (!SetlistManager::getInstance().saveSetlist(file))
                    safeThis->showFileError("Could not save the setlist.");
            });
    }

    void chooseLoad() {
        fileChooser = std::make_unique<juce::FileChooser>(
            "Open Setlist or Import Queue Map", RigLibrary::getSetsDirectory(),
            "*.orsetlist;*.orset;*.json");
        juce::Component::SafePointer<SetlistPanel> safeThis(this);
        fileChooser->launchAsync(juce::FileBrowserComponent::openMode |
                                     juce::FileBrowserComponent::canSelectFiles,
            [safeThis](const juce::FileChooser& fc) {
                if (safeThis != nullptr && fc.getResult() != juce::File{}
                    && !SetlistManager::getInstance().loadSetlist(fc.getResult()))
                    safeThis->showFileError("This file does not contain a setlist or queue map.");
            });
    }

    void paintOverChildren(juce::Graphics& g) override {
        if (SetlistManager::getInstance().getSetupsSnapshot().isEmpty()) {
            const auto& t = ThemeManager::getInstance().active();
            auto area = listBox.getBounds().reduced(12);
            if (!area.isEmpty()) {
                g.setFont(BoutiqueLookAndFeel::uiFont(12.0f, false));
                g.setColour(t.textFaint);
                g.drawFittedText("Setlist is empty.\nUse + Song to add the current song, or drag songs here.",
                                 area, juce::Justification::centred, 3);
            }
        }
    }

    void changeListenerCallback(juce::ChangeBroadcaster*) override {
        updateListName();
        listBox.updateContent();
        listBox.repaint();
        repaint();
    }

    int getNumRows() override {
        return SetlistManager::getInstance().getSetupsSnapshot().size();
    }

    void paintListBoxItem(int row, juce::Graphics& g, int width, int height, bool isSelected) override {
        auto setups = SetlistManager::getInstance().getSetupsSnapshot();
        if (row < 0 || row >= setups.size())
            return;

        const auto& t = ThemeManager::getInstance().active();
        int activeIdx = SetlistManager::getInstance().getActiveIndex();
        const bool isLive = row == activeIdx && setups[row] == SetlistManager::getInstance().getPlayingFile();

        if (isLive) {
            g.fillAll(t.foh.withAlpha(t.dark ? 0.18f : 0.14f));
            g.setColour(t.foh);
            g.fillRect(0.0f, 0.0f, 3.0f, (float)height);
        } else if (isSelected) {
            g.fillAll(t.accent.withAlpha(t.dark ? 0.22f : 0.15f));
            g.setColour(t.accent);
            g.fillRect(0.0f, 0.0f, 2.5f, (float)height);
        } else if (row % 2 == 1) {
            g.fillAll(t.text.withAlpha(0.02f));
        }

        // Row number
        g.setFont(BoutiqueLookAndFeel::monoFont(10.5f, true));
        g.setColour(isLive ? t.foh : t.engrave);
        g.drawText(juce::String(row + 1).paddedLeft('0', 2),
                   6, 0, 20, height, juce::Justification::centredLeft, false);

        // Song title (+ optional MIDI Program Change badge)
        const bool missing = !setups[row].existsAsFile();
        juce::String name = setups[row].getFileNameWithoutExtension() + (missing ? " (Missing)" : "");
        const auto trigger = SetupMidiTriggers::getInstance().getTrigger(setups[row].getFileName());
        if (trigger.number >= 0)
            name += "  [" + trigger.toString() + "]";
        g.setFont(BoutiqueLookAndFeel::uiFont(13.0f, isLive || isSelected));
        g.setColour(missing ? t.danger : isLive ? t.foh : (trigger.number >= 0 ? t.iem : t.text));
        g.drawText(name, 28, 0, width - (isLive ? 68 : 34), height,
                   juce::Justification::centredLeft, true);

        if (isLive) {
            g.setFont(BoutiqueLookAndFeel::condensedFont(10.0f, 0.08f));
            g.setColour(t.foh);
            g.drawText("LIVE", width - 38, 0, 32, height, juce::Justification::centredRight, false);
        }
    }

    void listBoxItemClicked(int row, const juce::MouseEvent& e) override {
        if (!e.mods.isPopupMenu())
            return;
        auto setups = SetlistManager::getInstance().getSetupsSnapshot();
        if (row < 0 || row >= setups.size())
            return;
        const juce::File file = setups[row];
        const auto existing = SetupMidiTriggers::getInstance().getTrigger(file.getFileName());
        const auto rowBounds = listBox.localAreaToGlobal(listBox.getRowPosition(row, true));

        juce::PopupMenu menu;
        menu.addItem(1, TR_ID("v21:set_pc_menu", "Set MIDI Program Change..."));
        menu.addItem(2, TR_ID("menu:3801ac9a", "Clear MIDI Trigger"), existing.number >= 0);

        juce::Component::SafePointer<SetlistPanel> safeThis(this);
        menu.showMenuAsync(juce::PopupMenu::Options(), [safeThis, file, existing, rowBounds](int result) {
            if (safeThis == nullptr || result == 0)
                return;
            if (result == 1) {
                ProgramChangePickerPopover::Options opts;
                opts.targetName = file.getFileNameWithoutExtension();
                opts.initialRawPc = (existing.isProgramChange && !existing.isNoteOn && existing.number >= 0)
                                        ? existing.number
                                        : -1;
                opts.initialChannel = existing.channel;
                opts.showEnableSwitchToggle =
                    safeThis->isPcSwitchModeEnabled && !safeThis->isPcSwitchModeEnabled();
                opts.onApply = [safeThis, file](int rawPc, int channel, bool enableSwitch) {
                    if (rawPc < 0) {
                        SetupMidiTriggers::getInstance().clearTrigger(file.getFileName());
                    } else {
                        SetupMidiTrigger t;
                        t.isProgramChange = true;
                        t.isNoteOn = false;
                        t.number = rawPc;
                        t.channel = channel;
                        SetupMidiTriggers::getInstance().setTrigger(file.getFileName(), t);
                        if (enableSwitch && safeThis != nullptr && safeThis->onEnablePcSwitchMode)
                            safeThis->onEnablePcSwitchMode();
                    }
                    if (safeThis != nullptr)
                        safeThis->listBox.repaint();
                };
                auto content = std::make_unique<ProgramChangePickerPopover>(std::move(opts));
                juce::CallOutBox::launchAsynchronously(std::move(content), rowBounds, nullptr);
            } else if (result == 2) {
                SetupMidiTriggers::getInstance().clearTrigger(file.getFileName());
                safeThis->listBox.repaint();
            }
        });
    }

    void listBoxItemDoubleClicked(int row, const juce::MouseEvent&) override {
        auto setups = SetlistManager::getInstance().getSetupsSnapshot();
        if (row >= 0 && row < setups.size()) {
            if (onLoadSetupRequested)
                onLoadSetupRequested(setups[row], row);
        }
    }

    bool isInterestedInDragSource(const SourceDetails& details) override {
        juce::String desc = details.description.toString();
        return desc.endsWithIgnoreCase(".json");
    }

    void itemDropped(const SourceDetails& details) override {
        juce::File file(details.description.toString());
        if (file.existsAsFile()) {
            SetlistManager::getInstance().addSetup(file);
        }
    }

    void resized() override {
        auto b = getLocalBounds().reduced(4);
        listName.setBounds(b.removeFromTop(23).reduced(4, 0));

        auto controlRow = b.removeFromBottom(26);
        int w1 = controlRow.getWidth();
        addBtn.setBounds(controlRow.removeFromLeft((w1 * 32) / 100).reduced(1));
        removeBtn.setBounds(controlRow.removeFromLeft((w1 * 30) / 100).reduced(1));
        moveUpBtn.setBounds(controlRow.removeFromLeft((w1 * 19) / 100).reduced(1));
        moveDownBtn.setBounds(controlRow.reduced(1));

        b.removeFromBottom(2);
        auto fileRow = b.removeFromBottom(26);
        int w2 = fileRow.getWidth() / 3;
        loadBtn.setBounds(fileRow.removeFromLeft(w2).reduced(1));
        saveBtn.setBounds(fileRow.removeFromLeft(w2).reduced(1));
        clearBtn.setBounds(fileRow.reduced(1));

        b.removeFromBottom(4);
        listBox.setBounds(b);
    }

private:
    void showFileError(const juce::String& message) {
        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                                              "Setlist", message);
    }

    void updateListName() {
        const auto file = SetlistManager::getInstance().getCurrentSetlistFile();
        listName.setText(file == juce::File{} ? "Untitled setlist" : file.getFileNameWithoutExtension(),
                         juce::dontSendNotification);
    }

    juce::Label listName;
    juce::ListBox listBox;
    juce::TextButton addBtn, removeBtn, moveUpBtn, moveDownBtn;
    juce::TextButton loadBtn, saveBtn, clearBtn;
    std::unique_ptr<juce::FileChooser> fileChooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SetlistPanel)
};

} // namespace Fanfare
