#pragma once

#include <JuceHeader.h>
#include "AppSettings.h"
#include "BoutiqueLookAndFeel.h"
#include "I18n.h"
#include "ThemeManager.h"
#include <functional>

namespace Fanfare {

/**
    Clean first-run Language Picker overlay.
    Lists every supported language in its own native script with English pinned
    first and the OS-detected locale pre-selected. Saves `uiLanguage` to
    `ui_settings.json` so subsequent launches skip straight into Fanfare.
*/
class LanguagePickerDialog : public juce::Component {
public:
    explicit LanguagePickerDialog(std::function<void(const juce::String&)> onDone)
        : finishedCb(std::move(onDone)) {
        const auto& langs = I18n::supportedLanguages();
        selectedCode = I18n::getInstance().getLanguage();

        for (size_t i = 0; i < langs.size(); ++i) {
            const auto code = juce::String(langs[i].code);
            auto* b = new juce::TextButton(juce::String::fromUTF8(langs[i].nativeName) + "  (" + code.toUpperCase() + ")");
            b->setClickingTogglesState(false);
            b->onClick = [this, code] {
                selectedCode = code;
                I18n::getInstance().setLanguage(code, false);
                updateButtonStyles();
                repaint();
            };
            langButtons.add(b);
            addAndMakeVisible(b);
        }

        continueBtn.setButtonText("OK / Continue");
        continueBtn.onClick = [this] {
            I18n::getInstance().setLanguage(selectedCode, true);
            if (finishedCb)
                finishedCb(selectedCode);
        };
        addAndMakeVisible(continueBtn);

        updateButtonStyles();
    }

    void paint(juce::Graphics& g) override {
        g.fillAll(juce::Colours::black.withAlpha(0.72f));

        auto card = cardBounds().toFloat();
        g.setColour(ThemeManager::get(Theme::Role::panel));
        g.fillRoundedRectangle(card, 10.0f);
        g.setColour(ThemeManager::get(Theme::Role::borderStrong));
        g.drawRoundedRectangle(card, 10.0f, 1.2f);

        auto header = card.reduced(24.0f, 20.0f).removeFromTop(48.0f);
        g.setColour(ThemeManager::get(Theme::Role::text));
        g.setFont(BoutiqueLookAndFeel::uiFont(20.0f, true));
        g.drawText("Choose your language", header.removeFromTop(26.0f),
                   juce::Justification::centredLeft, false);

        g.setColour(ThemeManager::get(Theme::Role::textDim));
        g.setFont(BoutiqueLookAndFeel::uiFont(12.5f, false));
        g.drawText("You can change this anytime from the globe button in the top bar.",
                   header, juce::Justification::centredLeft, false);
    }

    void resized() override {
        auto card = cardBounds();
        auto inner = card.reduced(24, 20);
        inner.removeFromTop(58); // title + subtitle

        auto footer = inner.removeFromBottom(40);
        continueBtn.setBounds(footer.removeFromRight(160).reduced(0, 4));
        inner.removeFromBottom(14);

        const int n = langButtons.size();
        const int cols = 3;
        const int rows = (n + cols - 1) / cols;
        const int gap = 10;
        const int cellW = (inner.getWidth() - (cols - 1) * gap) / cols;
        const int cellH = juce::jmin(42, (inner.getHeight() - (rows - 1) * gap) / juce::jmax(1, rows));

        for (int i = 0; i < n; ++i) {
            const int c = i % cols;
            const int r = i / cols;
            langButtons[i]->setBounds(
                inner.getX() + c * (cellW + gap),
                inner.getY() + r * (cellH + gap),
                cellW,
                cellH);
        }
    }

private:
    juce::Rectangle<int> cardBounds() const {
        const int w = juce::jmin(640, getWidth() - 40);
        const int h = juce::jmin(490, getHeight() - 40);
        return getLocalBounds().withSizeKeepingCentre(w, h);
    }

    void updateButtonStyles() {
        const auto& langs = I18n::supportedLanguages();
        for (int i = 0; i < langButtons.size() && (size_t)i < langs.size(); ++i) {
            const bool active = (selectedCode == langs[(size_t)i].code);
            auto* b = langButtons[i];
            b->setColour(juce::TextButton::buttonColourId,
                         active ? ThemeManager::get(Theme::Role::accent).withAlpha(0.22f)
                                : ThemeManager::get(Theme::Role::raised));
            b->setColour(juce::TextButton::textColourOffId,
                         active ? ThemeManager::get(Theme::Role::accent)
                                : ThemeManager::get(Theme::Role::text));
        }
        continueBtn.setColour(juce::TextButton::buttonColourId, ThemeManager::get(Theme::Role::accent));
        continueBtn.setColour(juce::TextButton::textColourOffId, ThemeManager::get(Theme::Role::textOnAccent));
    }

    std::function<void(const juce::String&)> finishedCb;
    juce::String selectedCode { "en" };
    juce::OwnedArray<juce::TextButton> langButtons;
    juce::TextButton continueBtn;
};

} // namespace Fanfare
