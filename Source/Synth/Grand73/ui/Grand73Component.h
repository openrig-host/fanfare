#pragma once

#include <JuceHeader.h>
#include <array>
#include <functional>
#include <memory>

#include "../../../RackSlot.h"
#include "../Grand73Processor.h"

namespace Fanfare {

// Boutique hardware overlay for Fanfare's built-in Grand 73 Concert Piano
// ("Fanfare Studio C"):
// - Single-sound Concert Grand locked to Chateau Grand SF2
// - 5-band Tone EQ + Analog warmth, Room Spaces (Hall/Stage/Studio/Chamber +
//   Close/Room mic), MIDI & Expression (Velocity Curve + Half-Pedal + CC64/11/67/1)
// - Full Fanfare overlay contract: updateForHostBounds, onTogglePopOut, close.
class Grand73Component : public juce::Component, private juce::Timer {
public:
  Grand73Component(RackSlot &slot, std::function<void()> onClose,
                   int chainIdx = 0);
  ~Grand73Component() override;

  void paint(juce::Graphics &g) override;
  void resized() override;
  void mouseDown(const juce::MouseEvent &e) override;
  void mouseDrag(const juce::MouseEvent &e) override;
  void mouseUp(const juce::MouseEvent &e) override;
  void mouseDoubleClick(const juce::MouseEvent &e) override;

  void updateForHostBounds(juce::Rectangle<int> host);
  void setPoppedOut(bool popped);

  std::function<void()> onTogglePopOut;

private:
  class Grand73LookAndFeel;
  class BatToggleSwitch;

  void timerCallback() override;
  void refreshFromEngine();
  int keyAtPoint(juce::Point<int> p) const;
  void paintKeyboard(juce::Graphics &g, juce::Rectangle<int> area) const;
  int velPointAtPoint(juce::Point<float> p) const;
  void applyVelocityDrag(juce::Point<float> localPt);
  int eqBandAtPoint(juce::Point<float> p) const;
  void applyEqDrag(int band, juce::Point<float> localPt);

  RackSlot &slotRef;
  const int chainIndex;
  Grand73Processor &engine;
  std::function<void()> closeCallback;
  std::unique_ptr<Grand73LookAndFeel> laf;
  juce::Image studioBanner;
  juce::Image churchBanner;
  juce::Image uprightBanner;

  // Header controls
  juce::ComboBox pianoBodyBox;
  juce::ComboBox presetBox;
  juce::TextButton initButton;
  juce::TextButton popOutBtn;
  juce::TextButton closeBtn;
  juce::Slider masterKnob;

  // Bay 1: Tone EQ
  juce::TextButton eqEnableBtn;
  juce::TextButton eqAnalogBtn;
  std::array<juce::Slider, 5> eqKnobs;

  // Bay 2: Room Spaces
  std::array<juce::TextButton, 4> roomBtns;
  std::array<juce::Slider, 5> roomKnobs;
  std::unique_ptr<BatToggleSwitch> micBatSwitch;

  // Bay 3: MIDI & Expression
  std::array<juce::TextButton, 3> velModeBtns;
  std::array<juce::Slider, 3> velKnobs;
  std::unique_ptr<BatToggleSwitch> halfPedalBatSwitch;
  std::array<juce::Slider, 4> ccKnobs;

  float vuLSmooth = 0.0f;
  float vuRSmooth = 0.0f;
  float animPhase = 0.0f;
  int mouseHeldNote = -1;
  int draggingVelPoint = -1;
  int draggingEqBand = -1;

  // Layout bounds
  juce::Rectangle<int> headerBounds, bannerBounds, baysBounds, keyboardBounds;
  juce::Rectangle<int> bay1Bounds, bay2Bounds, bay3Bounds;
  juce::Rectangle<int> plaqueBounds, vuLBounds, vuRBounds, masterLblBounds;
  juce::Rectangle<int> eqOledBounds, roomOledBounds, velOledBounds;
  juce::Rectangle<int> eqHeaderBounds, roomHeaderBounds, midiHeaderBounds;
  juce::Rectangle<int> velSubHdrBounds, ccSubHdrBounds;
  juce::Rectangle<int> micCloseLblBounds, micRoomLblBounds;
  juce::Rectangle<int> halfPedTitleBounds, halfPedOnBounds, halfPedOffBounds;
  std::array<juce::Rectangle<int>, 5> eqLblBounds, eqPillBounds;
  std::array<juce::Rectangle<int>, 5> roomLblBounds;
  std::array<juce::Rectangle<int>, 3> velLblBounds;
  std::array<juce::Rectangle<int>, 4> ccTopLblBounds, ccBotLblBounds, ccPillBounds;

  JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Grand73Component)
};

} // namespace Fanfare
