#pragma once

#include <JuceHeader.h>
#include "../../../ThemeManager.h"
#include "QuadraUiConstants.h"

namespace Fanfare {

/** Full-body overlay for the narrow-width library drawer: paints the drawer panel on the
    left, a dimmed scrim over the editor, and dismisses when the scrim is clicked. */
class QuadraLibraryDrawerBackdrop : public juce::Component {
public:
    std::function<void()> onDismiss;

    QuadraLibraryDrawerBackdrop() { setWantsKeyboardFocus(true); }

    void setDrawerWidth(int width) {
        drawerWidth = width;
        repaint();
    }

    int getDrawerWidth() const noexcept { return drawerWidth; }

    void paint(juce::Graphics& g) override {
        using namespace QuadraUi;
        const auto r = getLocalBounds().toFloat();
        const float dw = static_cast<float>(juce::jmin(drawerWidth, getWidth()));
        g.setColour(juce::Colours::black.withAlpha(Layout::kScrimAlpha));
        g.fillRect(r.withTrimmedLeft(dw));
        juce::ColourGradient shadow(juce::Colours::black.withAlpha(0.55f), dw, 0.0f,
                                    juce::Colours::transparentBlack, dw + Layout::kDrawerShadowWidth, 0.0f, false);
        g.setGradientFill(shadow);
        g.fillRect(dw, 0.0f, Layout::kDrawerShadowWidth, r.getHeight());
        const auto panel = r.withWidth(dw);
        g.setColour(Colours::kCardBackground);
        g.fillRoundedRectangle(panel, Layout::kThumbCornerRadius);
        g.setColour(Colours::kAccentAmber.withAlpha(0.75f));
        g.fillRoundedRectangle(panel.withWidth(2.5f).reduced(0.0f, 3.0f), 1.2f);
        g.setColour(ThemeManager::get(Theme::Role::border).withAlpha(0.85f));
        g.drawRoundedRectangle(panel.reduced(0.5f), Layout::kThumbCornerRadius, 1.0f);
    }

    void mouseDown(const juce::MouseEvent& e) override {
        if (e.x > drawerWidth && onDismiss)
            onDismiss();
    }

    bool keyPressed(const juce::KeyPress& key) override {
        if (key == juce::KeyPress::escapeKey && onDismiss) {
            onDismiss();
            return true;
        }
        return false;
    }

private:
    int drawerWidth = 300;
};

/** Slim vertical "LIBRARY" rail shown when the library sidebar is collapsed. */
void paintCollapsedLibraryRail(juce::Graphics& g, juce::Rectangle<float> rail);

} // namespace Fanfare
