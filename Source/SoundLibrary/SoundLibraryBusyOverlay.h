#pragma once

#include <JuceHeader.h>
#include "../I18n.h"

#include "BoutiqueLookAndFeel.h"
#include "SoundLibrary/SoundLibraryBackgroundTask.h"
#include "ThemeManager.h"

#include <functional>

// SoundLibraryBusyOverlay.h - modal "this is what I am doing" card with an
// animated spinner, stage text and a progress bar, plus the spinner primitive the
// browser cards reuse while a transfer has no byte count yet.

namespace Fanfare {

namespace BusyUi {
constexpr int cardWidth = 460;
constexpr int cardHeight = 150;
constexpr int cardPadding = 22;
constexpr int spinnerSize = 34;
constexpr int barHeight = 6;
constexpr int cancelWidth = 88;
constexpr int cancelHeight = 26;
constexpr int spinnerPeriodMs = 900;
constexpr int sweepPeriodMs = 1400;
constexpr float spinnerSweepRadians = 4.2f;
constexpr float scrimAlpha = 0.58f;
constexpr float indeterminateSegment = 0.28f;
} // namespace BusyUi

inline void paintSpinner(juce::Graphics& g, juce::Rectangle<float> area, juce::Colour colour,
                         float thickness = 2.4f) {
    const auto phase = (float)(juce::Time::getMillisecondCounter() % (juce::uint32)BusyUi::spinnerPeriodMs) /
                       (float)BusyUi::spinnerPeriodMs;
    const float start = phase * juce::MathConstants<float>::twoPi;
    const auto reduced = area.reduced(thickness);

    juce::Path groove;
    groove.addEllipse(reduced);
    g.setColour(colour.withAlpha(0.18f));
    g.strokePath(groove, juce::PathStrokeType(thickness));

    juce::Path arc;
    arc.addCentredArc(reduced.getCentreX(), reduced.getCentreY(), reduced.getWidth() * 0.5f,
                      reduced.getHeight() * 0.5f, 0.0f, start, start + BusyUi::spinnerSweepRadians, true);
    g.setColour(colour);
    g.strokePath(arc, juce::PathStrokeType(thickness, juce::PathStrokeType::curved,
                                           juce::PathStrokeType::rounded));
}

inline void paintProgressBar(juce::Graphics& g, juce::Rectangle<float> bar, float fraction,
                             juce::Colour fill) {
    g.setColour(ThemeManager::get(Theme::Role::trackGroove));
    g.fillRoundedRectangle(bar, bar.getHeight() * 0.5f);

    juce::Rectangle<float> filled = bar;
    if (fraction >= 0.0f) {
        filled.setWidth(bar.getWidth() * juce::jlimit(0.0f, 1.0f, fraction));
    } else {
        const float phase = (float)(juce::Time::getMillisecondCounter() % (juce::uint32)BusyUi::sweepPeriodMs) /
                            (float)BusyUi::sweepPeriodMs;
        const float segment = bar.getWidth() * BusyUi::indeterminateSegment;
        const float x = bar.getX() - segment + phase * (bar.getWidth() + segment);
        filled = juce::Rectangle<float>(x, bar.getY(), segment, bar.getHeight()).getIntersection(bar);
    }
    g.setColour(fill);
    g.fillRoundedRectangle(filled, bar.getHeight() * 0.5f);
}

class SoundLibraryBusyOverlay : public juce::Component {
public:
    std::function<void()> onCancel;

    SoundLibraryBusyOverlay() { setVisible(false); }

    void present(const juce::String& titleText, const juce::String& stageText, float fractionValue,
                 bool allowCancel) {
        title = titleText;
        stage = stageText;
        fraction = fractionValue;
        cancellable = allowCancel;
        if (!isVisible())
            setVisible(true);
        repaint();
    }

    void dismiss() {
        if (isVisible())
            setVisible(false);
    }

    void paint(juce::Graphics& g) override {
        g.fillAll(juce::Colours::black.withAlpha(BusyUi::scrimAlpha));

        const auto card = cardBounds();
        const auto cardF = card.toFloat();
        g.setColour(ThemeManager::get(Theme::Role::panel));
        g.fillRoundedRectangle(cardF, 8.0f);
        g.setColour(ThemeManager::get(Theme::Role::borderStrong));
        g.drawRoundedRectangle(cardF.reduced(0.5f), 8.0f, 1.0f);

        const auto accent = ThemeManager::get(Theme::Role::accent);
        auto area = card.reduced(BusyUi::cardPadding);

        auto spinnerArea = area.removeFromLeft(BusyUi::spinnerSize).withHeight(BusyUi::spinnerSize);
        paintSpinner(g, spinnerArea.toFloat(), accent);
        area.removeFromLeft(16);

        g.setColour(ThemeManager::get(Theme::Role::text));
        g.setFont(BoutiqueLookAndFeel::condensedFont(16.0f, 0.12f));
        g.drawText(title.toUpperCase(), area.removeFromTop(22), juce::Justification::centredLeft, true);

        g.setColour(ThemeManager::get(Theme::Role::textDim));
        g.setFont(BoutiqueLookAndFeel::uiFont(12.0f));
        g.drawText(stage.isNotEmpty() ? stage : "Working", area.removeFromTop(20),
                   juce::Justification::centredLeft, true);

        area.removeFromTop(12);
        paintProgressBar(g, area.removeFromTop(BusyUi::barHeight).toFloat(), fraction, accent);

        if (cancellable) {
            const auto cancel = cancelBounds();
            g.setColour(cancelHovered ? accent : ThemeManager::get(Theme::Role::border));
            g.drawRoundedRectangle(cancel.toFloat().reduced(0.5f), 4.0f, 1.0f);
            g.setColour(cancelHovered ? accent : ThemeManager::get(Theme::Role::textDim));
            g.setFont(BoutiqueLookAndFeel::condensedFont(10.5f, 0.10f));
            g.drawText(TR_ID("drawtext:30ecf416", "CANCEL"), cancel, juce::Justification::centred, false);
        }
    }

    void mouseMove(const juce::MouseEvent& e) override {
        const bool hovered = cancellable && cancelBounds().contains(e.getPosition());
        if (hovered != cancelHovered) {
            cancelHovered = hovered;
            repaint();
        }
    }

    void mouseDown(const juce::MouseEvent& e) override {
        if (cancellable && cancelBounds().contains(e.getPosition()) && onCancel)
            onCancel();
    }

    bool keyPressed(const juce::KeyPress&) override { return true; }

private:
    juce::Rectangle<int> cardBounds() const {
        return getLocalBounds().withSizeKeepingCentre(BusyUi::cardWidth, BusyUi::cardHeight);
    }

    juce::Rectangle<int> cancelBounds() const {
        return cardBounds()
            .reduced(BusyUi::cardPadding)
            .removeFromBottom(BusyUi::cancelHeight)
            .removeFromRight(BusyUi::cancelWidth);
    }

    juce::String title;
    juce::String stage;
    float fraction = SoundLibraryTaskProgress::indeterminate;
    bool cancellable = false;
    bool cancelHovered = false;
};

} // namespace Fanfare
