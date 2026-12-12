#pragma once

#include <JuceHeader.h>
#include <functional>

namespace Fanfare {

/** Reusable native OS floating window that hosts a built-in instrument component
    (Quadra, B3 Organ, HotelBar EP, etc.) outside Fanfare's main window so it can
    move freely to a second display. Non-owning: the parent MainComponent retains
    unique_ptr ownership of the content component. */
class FloatingInstrumentWindow : public juce::DocumentWindow {
public:
  FloatingInstrumentWindow(const juce::String &title, juce::Component *content,
                           juce::Rectangle<int> initialBounds,
                           std::function<void()> onUserClose)
      : juce::DocumentWindow(title, juce::Colour(0xFF141820),
                             juce::DocumentWindow::allButtons),
        hosted(content),
        closeCb(std::move(onUserClose)) {
    setUsingNativeTitleBar(true);
    setResizable(true, true);
    setResizeLimits(760, 480, 3840, 2160);

    if (hosted != nullptr) {
      if (auto *parent = hosted->getParentComponent())
        parent->removeChildComponent(hosted);
      setContentNonOwned(hosted, false);
    }

    auto clamped = clampToDisplays(initialBounds);
    setBounds(clamped);
    setVisible(true);
    toFront(true);
  }

  ~FloatingInstrumentWindow() override {
    detachContent();
  }

  juce::Component *getHostedComponent() const noexcept { return hosted; }

  void detachContent() {
    if (hosted != nullptr) {
      clearContentComponent();
      hosted = nullptr;
    }
  }

  void closeButtonPressed() override {
    if (closeCb)
      closeCb();
  }

private:
  static juce::Rectangle<int> clampToDisplays(juce::Rectangle<int> r) {
    const auto &displays = juce::Desktop::getInstance().getDisplays();
    auto total = displays.getTotalBounds(true);
    if (r.getWidth() < 760) r.setWidth(1200);
    if (r.getHeight() < 480) r.setHeight(720);
    if (!total.intersects(r.reduced(40))) {
      if (const auto *prim = displays.getPrimaryDisplay()) {
        auto ua = prim->userArea;
        r = r.withSize(juce::jmin(r.getWidth(), ua.getWidth() - 40),
                       juce::jmin(r.getHeight(), ua.getHeight() - 40))
             .withCentre(ua.getCentre());
      }
    }
    return r;
  }

  juce::Component *hosted = nullptr;
  std::function<void()> closeCb;

  JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(FloatingInstrumentWindow)
};

} // namespace Fanfare
