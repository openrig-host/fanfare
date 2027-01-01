#include "Grand73Component.h"

#include "../../../BoutiqueLookAndFeel.h"
#include "../../../I18n.h"
#include "Grand73AssetsData.h"
#include "Grand73PkBannersData.h"
#include "Grand73SpritesData.h"

#include <cmath>

namespace Fanfare {

namespace {

constexpr int kFirstKeyMidi = 28; // E1
constexpr int kNumKeys = 73;      // E1 .. E7
constexpr int kWalnutEdgeW = 14;
constexpr int kWalnutDivW = 10;

inline float peakToMeterNorm(float peak) noexcept {
  if (peak <= 0.0001f)
    return 0.0f;
  const float db = 20.0f * std::log10(peak);
  return juce::jlimit(0.0f, 1.0f, (db + 48.0f) / 50.0f);
}

juce::Font grandFont(float height, bool bold = true, float kerning = 0.06f) {
  if (Fanfare::I18n::getInstance().isCjkActive())
    return BoutiqueLookAndFeel::uiFont(height, bold);
#if JUCE_MAC
  auto f = juce::Font(juce::FontOptions("Helvetica Neue", height,
                                        bold ? juce::Font::bold : juce::Font::plain));
#else
  auto f = juce::Font(juce::FontOptions("Bahnschrift", height,
                                        bold ? juce::Font::bold : juce::Font::plain));
#endif
  f.setExtraKerningFactor(kerning);
  return f;
}

bool isBlackKey(int midi) noexcept {
  const int n = midi % 12;
  return n == 1 || n == 3 || n == 6 || n == 8 || n == 10;
}

float evalGrandEqDb(float x, float low, float lm, float hm, float hi, float air) {
  const float w0 = std::exp(-std::pow((x - 0.12f) / 0.15f, 2.0f));
  const float w1 = std::exp(-std::pow((x - 0.30f) / 0.15f, 2.0f));
  const float w2 = std::exp(-std::pow((x - 0.54f) / 0.15f, 2.0f));
  const float w3 = std::exp(-std::pow((x - 0.76f) / 0.14f, 2.0f));
  const float w4 = std::exp(-std::pow((x - 0.92f) / 0.12f, 2.0f));
  return juce::jlimit(-12.0f, 12.0f, low * w0 + lm * w1 + hm * w2 + hi * w3 + air * w4);
}

void drawWalnutStrip(juce::Graphics &g, juce::Rectangle<int> r) {
  if (r.isEmpty()) return;
  const auto rf = r.toFloat();
  juce::ColourGradient wood(juce::Colour(0xff5b361e), rf.getX(), rf.getY(),
                            juce::Colour(0xff271409), rf.getRight(), rf.getY(),
                            false);
  g.setGradientFill(wood);
  g.fillRect(rf);
  g.setColour(juce::Colour(0x28000000));
  for (int x = r.getX() + 2; x < r.getRight() - 1; x += 2)
    g.drawVerticalLine(x, rf.getY(), rf.getBottom());
  g.setColour(juce::Colour(0x38e2b483));
  g.drawVerticalLine(r.getX(), rf.getY(), rf.getBottom());
  g.setColour(juce::Colour(0x70000000));
  g.drawVerticalLine(r.getRight() - 1, rf.getY(), rf.getBottom());
}

void drawBrassScrew(juce::Graphics &g, float cx, float cy) {
  g.setColour(juce::Colour(0xbb000000));
  g.fillEllipse(cx - 4.4f, cy - 3.6f, 8.8f, 8.8f);
  juce::ColourGradient cap(juce::Colour(0xffceb37c), cx - 2.2f, cy - 2.2f,
                           juce::Colour(0xff56462b), cx + 2.6f, cy + 2.6f, true);
  g.setGradientFill(cap);
  g.fillEllipse(cx - 3.6f, cy - 3.6f, 7.2f, 7.2f);
  g.setColour(juce::Colour(0xff231b0e));
  g.drawLine(cx - 2.3f, cy - 1.3f, cx + 2.3f, cy + 1.3f, 1.3f);
  g.setColour(juce::Colour(0x55fff3d1));
  g.drawEllipse(cx - 3.5f, cy - 3.5f, 7.0f, 7.0f, 0.7f);
}

void drawBrushedBay(juce::Graphics &g, juce::Rectangle<int> r,
                    juce::Colour top, juce::Colour bot, juce::Colour edge) {
  const auto rf = r.toFloat();
  juce::ColourGradient grad(top, rf.getX(), rf.getY(), bot, rf.getX(),
                            rf.getBottom(), false);
  g.setGradientFill(grad);
  g.fillRect(rf);
  g.setColour(juce::Colour(0x08ffffff));
  for (int y = r.getY() + 3; y < r.getBottom() - 2; y += 3)
    g.drawHorizontalLine(y, rf.getX() + 1.0f, rf.getRight() - 1.0f);
  g.setColour(edge);
  g.drawRect(rf.reduced(0.5f), 1.0f);
  drawBrassScrew(g, rf.getX() + 11.0f, rf.getY() + 11.0f);
  drawBrassScrew(g, rf.getRight() - 11.0f, rf.getY() + 11.0f);
  drawBrassScrew(g, rf.getX() + 11.0f, rf.getBottom() - 11.0f);
  drawBrassScrew(g, rf.getRight() - 11.0f, rf.getBottom() - 11.0f);
}

void drawFlankedTitle(juce::Graphics &g, juce::Rectangle<int> r,
                      const juce::String &title, juce::Colour textCol,
                      juce::Colour lineCol, float fontSize = 15.0f) {
  g.setFont(grandFont(fontSize, true, 0.10f));
  const float tw = g.getCurrentFont().getStringWidthFloat(title) + 20.0f;
  const float cy = static_cast<float>(r.getCentreY());
  const float lx0 = static_cast<float>(r.getX()) + 18.0f;
  const float lx1 = static_cast<float>(r.getCentreX()) - tw * 0.5f;
  const float rx0 = static_cast<float>(r.getCentreX()) + tw * 0.5f;
  const float rx1 = static_cast<float>(r.getRight()) - 18.0f;
  g.setColour(lineCol);
  if (lx1 > lx0 + 4.0f) {
    g.drawHorizontalLine(static_cast<int>(cy), lx0, lx1);
    g.setColour(juce::Colour(0x28ffffff));
    g.drawHorizontalLine(static_cast<int>(cy + 1.0f), lx0, lx1);
  }
  g.setColour(lineCol);
  if (rx1 > rx0 + 4.0f) {
    g.drawHorizontalLine(static_cast<int>(cy), rx0, rx1);
    g.setColour(juce::Colour(0x28ffffff));
    g.drawHorizontalLine(static_cast<int>(cy + 1.0f), rx0, rx1);
  }
  g.setColour(textCol);
  g.drawText(title, r, juce::Justification::centred);
}

void drawRecessedGlassFrame(juce::Graphics &g, juce::Rectangle<int> r) {
  const auto rf = r.toFloat();
  // Outer bevel shadow
  g.setColour(juce::Colour(0x90000000));
  g.fillRoundedRectangle(rf.expanded(1.5f), 6.0f);
  // Dark recessed bezel
  g.setColour(juce::Colour(0xff1b1f25));
  g.fillRoundedRectangle(rf, 5.0f);
  // Deep glass screen interior
  const auto inner = rf.reduced(3.5f);
  juce::ColourGradient screenBg(juce::Colour(0xff10161d), inner.getX(), inner.getY(),
                                juce::Colour(0xff080b0f), inner.getX(),
                                inner.getBottom(), false);
  g.setGradientFill(screenBg);
  g.fillRoundedRectangle(inner, 3.0f);
  // Crisp inner highlight & dark top recess
  g.setColour(juce::Colour(0x38ffffff));
  g.drawRoundedRectangle(rf.reduced(0.5f), 5.0f, 0.9f);
  g.setColour(juce::Colour(0xaa000000));
  g.drawRoundedRectangle(inner, 3.0f, 1.2f);
}

void drawDiagonalGlassSheen(juce::Graphics &g, juce::Rectangle<float> inner) {
  g.saveState();
  juce::Path clip;
  clip.addRoundedRectangle(inner, 3.0f);
  g.reduceClipRegion(clip);
  juce::Path sheen;
  sheen.startNewSubPath(inner.getX(), inner.getY());
  sheen.lineTo(inner.getX() + inner.getWidth() * 0.52f, inner.getY());
  sheen.lineTo(inner.getX() + inner.getWidth() * 0.18f, inner.getBottom());
  sheen.lineTo(inner.getX(), inner.getBottom());
  sheen.closeSubPath();
  juce::ColourGradient sg(juce::Colour(0x16ffffff), inner.getX(), inner.getY(),
                          juce::Colour(0x00ffffff),
                          inner.getX() + inner.getWidth() * 0.45f,
                          inner.getBottom(), false);
  g.setGradientFill(sg);
  g.fillPath(sheen);
  g.restoreState();
}

void drawReadoutPill(juce::Graphics &g, juce::Rectangle<int> r,
                     const juce::String &text) {
  const auto rf = r.toFloat();
  g.setColour(juce::Colour(0xff0c0e12));
  g.fillRoundedRectangle(rf, 3.5f);
  g.setColour(juce::Colour(0x50000000));
  g.drawRoundedRectangle(rf.reduced(0.5f), 3.5f, 1.0f);
  g.setColour(juce::Colour(0x28ffffff));
  g.drawHorizontalLine(r.getBottom() - 1, rf.getX() + 2.0f, rf.getRight() - 2.0f);
  g.setColour(juce::Colour(0xfff4e8d2));
  g.setFont(grandFont(11.5f, true, 0.03f));
  g.drawText(text, r, juce::Justification::centred);
}

void drawVintageRoundVu(juce::Graphics &g, juce::Rectangle<float> box,
                        float peakNorm, const juce::String &label) {
  // Recessed dark machined VU housing with 4 tiny corner screws.
  g.setColour(juce::Colour(0xff0b0c0f));
  g.fillRoundedRectangle(box, 5.0f);
  g.setColour(juce::Colour(0xff2b2e34));
  g.drawRoundedRectangle(box.reduced(0.5f), 5.0f, 1.0f);
  for (auto pt : {juce::Point<float>(box.getX() + 4.5f, box.getY() + 4.5f),
                  juce::Point<float>(box.getRight() - 4.5f, box.getY() + 4.5f),
                  juce::Point<float>(box.getX() + 4.5f, box.getBottom() - 4.5f),
                  juce::Point<float>(box.getRight() - 4.5f, box.getBottom() - 4.5f)}) {
    g.setColour(juce::Colour(0xff4c5058));
    g.fillEllipse(pt.x - 1.3f, pt.y - 1.3f, 2.6f, 2.6f);
  }

  // Circular chrome-rimmed meter face centered in the housing.
  const float diam = juce::jmin(box.getWidth(), box.getHeight()) - 8.0f;
  const juce::Rectangle<float> dial =
      box.withSizeKeepingCentre(diam, diam);

  g.saveState();
  juce::Path clip;
  clip.addEllipse(dial);
  g.reduceClipRegion(clip);

  // Warm incandescent backlit cream dial.
  juce::ColourGradient faceG(juce::Colour(0xfffff2cf), dial.getCentreX(),
                             dial.getY() + diam * 0.18f,
                             juce::Colour(0xffc9ab72), dial.getCentreX(),
                             dial.getBottom(), true);
  g.setGradientFill(faceG);
  g.fillEllipse(dial);

  // Scale arc centered across the upper half of the circular dial.
  const float cx = dial.getCentreX();
  const float cy = dial.getCentreY() + diam * 0.24f;
  const float rad = diam * 0.56f;
  juce::Path arc;
  arc.addCentredArc(cx, cy, rad - 2.0f, rad - 2.0f, 0.0f,
                    -0.76f * juce::MathConstants<float>::pi + juce::MathConstants<float>::halfPi,
                    -0.24f * juce::MathConstants<float>::pi + juce::MathConstants<float>::halfPi,
                    true);
  g.setColour(juce::Colour(0xff2c2214));
  g.strokePath(arc, juce::PathStrokeType(1.1f));

  for (int i = 0; i <= 6; ++i) {
    const float f = static_cast<float>(i) / 6.0f;
    const float ang = juce::MathConstants<float>::pi * (-0.76f + 0.52f * f);
    const bool red = (i >= 5);
    g.setColour(red ? juce::Colour(0xffb82a20) : juce::Colour(0xff2c2214));
    g.drawLine(cx + std::cos(ang) * (rad - 5.5f),
               cy + std::sin(ang) * (rad - 5.5f),
               cx + std::cos(ang) * rad,
               cy + std::sin(ang) * rad, red ? 1.8f : 1.1f);
  }

  // Crisp label centered below the scale arc.
  g.setColour(juce::Colour(0xff332615));
  g.setFont(grandFont(8.5f, true, 0.04f));
  g.drawText(label, dial.reduced(3.0f).withTrimmedTop(diam * 0.42f).toNearestInt(),
             juce::Justification::centredTop);

  // Live swinging needle + dark bottom pivot cap.
  const float clamped = juce::jlimit(0.0f, 1.0f, peakNorm);
  const float nAng = juce::MathConstants<float>::pi * (-0.76f + 0.52f * clamped);
  g.setColour(juce::Colour(0xff19120b));
  g.drawLine(cx, cy, cx + std::cos(nAng) * (rad - 1.0f),
             cy + std::sin(nAng) * (rad - 1.0f), 1.6f);
  g.setColour(juce::Colour(0xff1a1612));
  g.fillEllipse(cx - 5.0f, cy - 5.0f, 10.0f, 10.0f);

  // Subtle curved top glass reflection.
  juce::ColourGradient sheen(juce::Colour(0x3affffff), dial.getX(), dial.getY(),
                             juce::Colour(0x00ffffff), dial.getX(),
                             dial.getY() + diam * 0.45f, false);
  g.setGradientFill(sheen);
  g.fillEllipse(dial);

  g.restoreState();
  // Dark metallic outer bezel ring.
  g.setColour(juce::Colour(0xff1b1d20));
  g.drawEllipse(dial, 1.8f);
  g.setColour(juce::Colour(0x44ffffff));
  g.drawEllipse(dial.expanded(0.6f), 0.7f);
}

void drawBrassNameplate(juce::Graphics &g, juce::Rectangle<int> r,
                        const juce::String &text) {
  const auto rf = r.toFloat();
  g.setColour(juce::Colour(0x99000000));
  g.fillRoundedRectangle(rf.translated(0.0f, 1.5f), 3.5f);
  juce::ColourGradient brass(juce::Colour(0xffd5b677), rf.getX(), rf.getY(),
                             juce::Colour(0xff8e6e37), rf.getX(), rf.getBottom(),
                             false);
  g.setGradientFill(brass);
  g.fillRoundedRectangle(rf, 3.5f);
  g.setColour(juce::Colour(0xaa3b2b10));
  g.drawRoundedRectangle(rf.reduced(0.5f), 3.5f, 1.0f);
  for (float rx : {rf.getX() + 6.5f, rf.getRight() - 6.5f}) {
    g.setColour(juce::Colour(0xff3c2b10));
    g.fillEllipse(rx - 1.8f, rf.getCentreY() - 1.8f, 3.6f, 3.6f);
    g.setColour(juce::Colour(0xfff4e2b8));
    g.fillEllipse(rx - 1.0f, rf.getCentreY() - 1.2f, 1.4f, 1.4f);
  }
  g.setColour(juce::Colour(0xff231809));
  g.setFont(grandFont(16.5f, true, 0.14f));
  g.drawText(text, r.reduced(12, 0), juce::Justification::centred);
}

} // namespace

// ---------------------------------------------------------------------------
// Dedicated LookAndFeel for Grand 73:
// - Chunky 4x-supersampled knurled knobs with CONTINUOUS glowing amber LED arc
// - Recessed hardware keycaps with dark outer bezel & warm amber inner glow
// ---------------------------------------------------------------------------
class Grand73Component::Grand73LookAndFeel : public juce::LookAndFeel_V4 {
public:
  Grand73LookAndFeel() {
    knobSprite = juce::ImageFileFormat::loadFrom(
        quadra::assets::kHwKnobSpritePng,
        quadra::assets::kHwKnobSpritePngSize);
  }

  void drawRotarySlider(juce::Graphics &g, int x, int y, int width, int height,
                        float sliderPos, float rotaryStartAngle,
                        float rotaryEndAngle, juce::Slider &) override {
    const float cx = static_cast<float>(x) + static_cast<float>(width) * 0.5f;
    const float cy = static_cast<float>(y) + static_cast<float>(height) * 0.5f;
    const float outerR = juce::jmin(width, height) * 0.5f - 2.0f;
    if (outerR < 8.0f)
      return;

    // 1. Recessed dark collar track around 270-degree sweep.
    const float arcR = outerR - 1.5f;
    const float strokeW = juce::jlimit(2.4f, 3.6f, outerR * 0.13f);
    juce::Path bgArc;
    bgArc.addCentredArc(cx, cy, arcR, arcR, 0.0f, rotaryStartAngle,
                        rotaryEndAngle, true);
    g.setColour(juce::Colour(0xb0101216));
    g.strokePath(bgArc, juce::PathStrokeType(strokeW + 1.2f,
                                             juce::PathStrokeType::curved,
                                             juce::PathStrokeType::rounded));

    // 2. Continuous glowing warm-amber LED arc collar.
    const float activeEnd =
        rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);
    if (sliderPos > 0.005f) {
      juce::Path litArc;
      litArc.addCentredArc(cx, cy, arcR, arcR, 0.0f, rotaryStartAngle,
                           activeEnd, true);
      // Soft outer amber bloom
      g.setColour(juce::Colour(0x42ffb03b));
      g.strokePath(litArc, juce::PathStrokeType(strokeW + 4.0f,
                                                juce::PathStrokeType::curved,
                                                juce::PathStrokeType::rounded));
      // Core warm amber LED
      g.setColour(juce::Colour(0xfff4b042));
      g.strokePath(litArc, juce::PathStrokeType(strokeW,
                                                juce::PathStrokeType::curved,
                                                juce::PathStrokeType::rounded));
      // Specular hot center thread
      g.setColour(juce::Colour(0x88fff1cc));
      g.strokePath(litArc, juce::PathStrokeType(strokeW * 0.42f,
                                                juce::PathStrokeType::curved,
                                                juce::PathStrokeType::rounded));
    }

    // 3. Chunky 4x-supersampled radial-brushed knurled knob sprite.
    if (knobSprite.isValid()) {
      const float targetDiam = outerR * 1.72f;
      const float scale = targetDiam / static_cast<float>(knobSprite.getWidth());
      const float halfW = static_cast<float>(knobSprite.getWidth()) * 0.5f;
      const float halfH = static_cast<float>(knobSprite.getHeight()) * 0.5f;
      auto xform = juce::AffineTransform::translation(-halfW, -halfH)
                       .scaled(scale)
                       .rotated(activeEnd)
                       .translated(cx, cy);
      g.setOpacity(1.0f);
      g.drawImageTransformed(knobSprite, xform, false);
    }
  }

  void drawButtonBackground(juce::Graphics &g, juce::Button &b,
                            const juce::Colour & /*bg*/, bool highlighted,
                            bool down) override {
    const auto outer = b.getLocalBounds().toFloat();
    // Recessed dark hardware bezel socket
    g.setColour(juce::Colour(0xff0b0c0f));
    g.fillRoundedRectangle(outer, 4.5f);

    const auto key = outer.reduced(2.0f);
    const bool on = b.getToggleState();

    if (on) {
      // Warm amber backlit hardware keycap with inner glow
      g.setColour(juce::Colour(0x45ffaa30));
      g.fillRoundedRectangle(outer.reduced(0.5f), 4.5f);
      juce::ColourGradient glow(juce::Colour(0xffffdf9e), key.getCentreX(),
                                key.getY() + key.getHeight() * 0.25f,
                                juce::Colour(0xffd98a2b), key.getCentreX(),
                                key.getBottom(), true);
      g.setGradientFill(glow);
      g.fillRoundedRectangle(key, 3.0f);
      g.setColour(juce::Colour(0x99fff4d6));
      g.drawRoundedRectangle(key.reduced(0.5f), 3.0f, 1.0f);
    } else {
      const juce::Colour base = b.findColour(juce::TextButton::buttonColourId);
      juce::Colour c = highlighted ? base.brighter(0.10f) : base;
      if (down) c = c.darker(0.10f);
      juce::ColourGradient bev(c.brighter(0.14f), key.getX(), key.getY(),
                               c.darker(0.20f), key.getX(), key.getBottom(),
                               false);
      g.setGradientFill(bev);
      g.fillRoundedRectangle(key, 3.0f);
      g.setColour(juce::Colour(0x44ffffff));
      g.drawHorizontalLine(static_cast<int>(key.getY() + 1.0f),
                           key.getX() + 2.0f, key.getRight() - 2.0f);
      g.setColour(juce::Colour(0x66000000));
      g.drawRoundedRectangle(key.reduced(0.4f), 3.0f, 0.9f);
    }
  }

  juce::Font getTextButtonFont(juce::TextButton &, int buttonHeight) override {
    return grandFont(juce::jlimit(11.0f, 13.0f, buttonHeight * 0.50f), true, 0.06f);
  }

private:
  juce::Image knobSprite;
};

// ---------------------------------------------------------------------------
// Realistic 3D metallic bat-handle toggle switch (Vertical or Horizontal)
// ---------------------------------------------------------------------------
class Grand73Component::BatToggleSwitch : public juce::Component {
public:
  BatToggleSwitch(bool isHorizontalIn, std::function<void(bool)> onChangeIn)
      : horizontal(isHorizontalIn), onChange(std::move(onChangeIn)) {
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
  }

  void setState(bool newState, bool notify = false) {
    if (state != newState) {
      state = newState;
      repaint();
      if (notify && onChange)
        onChange(state);
    }
  }
  bool getState() const noexcept { return state; }

  void mouseUp(const juce::MouseEvent &) override {
    setState(!state, true);
  }

  void paint(juce::Graphics &g) override {
    const float cx = static_cast<float>(getWidth()) * 0.5f;
    const float cy = static_cast<float>(getHeight()) * 0.5f;
    const float r = juce::jmin(getWidth(), getHeight()) * 0.34f;

    // 1. Recessed mounting well & chrome washer.
    g.setColour(juce::Colour(0xaa000000));
    g.fillEllipse(cx - r * 1.18f, cy - r * 1.12f, r * 2.36f, r * 2.36f);
    juce::ColourGradient washer(juce::Colour(0xffc9c6be), cx - r, cy - r,
                                juce::Colour(0xff4a4741), cx + r, cy + r, false);
    g.setGradientFill(washer);
    g.fillEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f);

    // Hex nut silhouette
    juce::Path hex;
    for (int i = 0; i < 6; ++i) {
      const float a = i * (juce::MathConstants<float>::pi / 3.0f);
      const float px = cx + std::cos(a) * (r * 0.78f);
      const float py = cy + std::sin(a) * (r * 0.78f);
      if (i == 0) hex.startNewSubPath(px, py);
      else hex.lineTo(px, py);
    }
    hex.closeSubPath();
    g.setColour(juce::Colour(0xff78736a));
    g.fillPath(hex);
    g.setColour(juce::Colour(0xff23201c));
    g.strokePath(hex, juce::PathStrokeType(0.9f));

    // Inner dark socket
    g.setColour(juce::Colour(0xff0b0c0e));
    g.fillEllipse(cx - r * 0.44f, cy - r * 0.44f, r * 0.88f, r * 0.88f);

    // 2. 3D specular chrome bat handle tilting up/down or left/right.
    const float batLen = r * 1.55f;
    float tx = cx, ty = cy;
    if (horizontal) {
      tx = cx + (state ? batLen : -batLen);
      ty = cy - 1.0f;
    } else {
      ty = cy + (state ? -batLen : batLen);
    }

    // Cast shadow
    g.setColour(juce::Colour(0x88000000));
    g.drawLine(cx + 1.5f, cy + 2.5f, tx + 2.0f, ty + 3.0f, r * 0.56f);

    // Tapered metallic bat shaft
    juce::Path shaft;
    const float nx = horizontal ? 0.0f : 1.0f;
    const float ny = horizontal ? 1.0f : 0.0f;
    const float wBase = r * 0.24f;
    const float wTip = r * 0.42f;
    shaft.startNewSubPath(cx - nx * wBase, cy - ny * wBase);
    shaft.lineTo(cx + nx * wBase, cy + ny * wBase);
    shaft.lineTo(tx + nx * wTip, ty + ny * wTip);
    shaft.lineTo(tx - nx * wTip, ty - ny * wTip);
    shaft.closeSubPath();
    juce::ColourGradient chrome(juce::Colour(0xfff0ece4), cx - 3.0f, cy - 3.0f,
                                juce::Colour(0xff5e5a53), tx + 4.0f, ty + 4.0f,
                                false);
    g.setGradientFill(chrome);
    g.fillPath(shaft);

    // Rounded chrome tip ball
    juce::ColourGradient ball(juce::Colour(0xfffffaf0), tx - wTip * 0.4f,
                              ty - wTip * 0.4f, juce::Colour(0xff5a564f),
                              tx + wTip, ty + wTip, true);
    g.setGradientFill(ball);
    g.fillEllipse(tx - wTip, ty - wTip, wTip * 2.0f, wTip * 2.0f);
    g.setColour(juce::Colour(0x66000000));
    g.drawEllipse(tx - wTip, ty - wTip, wTip * 2.0f, wTip * 2.0f, 0.7f);
  }

private:
  bool horizontal = false;
  bool state = false;
  std::function<void(bool)> onChange;
};

// ---------------------------------------------------------------------------
// Grand73Component
// ---------------------------------------------------------------------------
Grand73Component::Grand73Component(RackSlot &slot,
                                   std::function<void()> onClose,
                                   int chainIdx)
    : slotRef(slot),
      chainIndex(juce::jlimit(0, RackSlot::kMaxChainSlots - 1, chainIdx)),
      engine(slot.getGrand73(chainIndex)),
      closeCallback(std::move(onClose)),
      laf(std::make_unique<Grand73LookAndFeel>()) {
  studioBanner = juce::ImageFileFormat::loadFrom(
      quadra::assets::kGrand73StudioBannerJpg,
      quadra::assets::kGrand73StudioBannerJpgSize);
  churchBanner = juce::ImageFileFormat::loadFrom(
      quadra::assets::kGrand73ChurchGrandBannerJpg,
      quadra::assets::kGrand73ChurchGrandBannerJpgSize);
  uprightBanner = juce::ImageFileFormat::loadFrom(
      quadra::assets::kGrand73UprightBannerJpg,
      quadra::assets::kGrand73UprightBannerJpgSize);

  const auto libRoot = engine.getSoundLibraryRoot();
  const bool hasYamaha = Grand73Processor::isPkCubedBankAvailable(
      libRoot, Grand73Processor::PianoBody::YamahaGrand);
  const bool hasUpright = Grand73Processor::isPkCubedBankAvailable(
      libRoot, Grand73Processor::PianoBody::FamilyUpright);

  pianoBodyBox.addItem("Chateau Grand", 1);
  pianoBodyBox.addItem(hasYamaha ? "Yamaha Church Grand"
                                 : "Yamaha Church Grand (not installed)",
                       2);
  pianoBodyBox.setItemEnabled(2, hasYamaha);
  pianoBodyBox.addItem(
      hasUpright ? "Family Upright" : "Family Upright (not installed)", 3);
  pianoBodyBox.setItemEnabled(3, hasUpright);
  pianoBodyBox.addItem(hasUpright ? "Family Upright (Felt)"
                                  : "Family Upright (Felt) (not installed)",
                       4);
  pianoBodyBox.setItemEnabled(4, hasUpright);
  pianoBodyBox.setSelectedId(engine.pianoBody.load() + 1,
                             juce::dontSendNotification);
  pianoBodyBox.onChange = [this] {
    const int idx = pianoBodyBox.getSelectedId() - 1;
    if (idx >= 0 && idx < static_cast<int>(Grand73Processor::PianoBody::Count)) {
      engine.selectPianoBody(static_cast<Grand73Processor::PianoBody>(idx));
      refreshFromEngine();
    }
  };
  addAndMakeVisible(pianoBodyBox);

  const auto &presets = Grand73Processor::factoryPresets();
  for (int i = 0; i < Grand73Processor::kNumFactoryPresets; ++i)
    presetBox.addItem(presets[static_cast<size_t>(i)].name, i + 1);
  presetBox.setSelectedId(1, juce::dontSendNotification);
  presetBox.onChange = [this] {
    const int idx = presetBox.getSelectedId() - 1;
    if (idx >= 0) {
      engine.applyFactoryPreset(idx);
      refreshFromEngine();
    }
  };
  addAndMakeVisible(presetBox);

  auto cfgKeycap = [this](juce::TextButton &b, const juce::String &txt,
                          juce::uint32 offHex, bool toggle,
                          bool darkOffText = false) {
    b.setLookAndFeel(laf.get());
    b.setClickingTogglesState(toggle);
    b.setButtonText(txt);
    b.setColour(juce::TextButton::buttonColourId, juce::Colour(offHex));
    b.setColour(juce::TextButton::textColourOffId,
                juce::Colour(darkOffText ? 0xff2a2014 : 0xffdfd4be));
    b.setColour(juce::TextButton::textColourOnId, juce::Colour(0xff231607));
    addAndMakeVisible(b);
  };

  cfgKeycap(initButton, TR("INIT"), 0xff2c2a27, false);
  initButton.onClick = [this] {
    engine.applyFactoryPreset(0);
    presetBox.setSelectedId(1, juce::dontSendNotification);
    refreshFromEngine();
  };

  cfgKeycap(popOutBtn, TR("POPOUT"), 0xff2c2a27, false);
  popOutBtn.onClick = [this] {
    if (onTogglePopOut)
      onTogglePopOut();
  };

  cfgKeycap(closeBtn, "X", 0xff3b2220, false);
  closeBtn.onClick = [this] {
    if (closeCallback)
      closeCallback();
  };

  auto cfgKnob = [this](juce::Slider &s, double lo, double hi, double step,
                        double dbl) {
    s.setLookAndFeel(laf.get());
    s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    s.setRange(lo, hi, step);
    s.setDoubleClickReturnValue(true, dbl);
    addAndMakeVisible(s);
  };

  cfgKnob(masterKnob, 0.0, 1.4, 0.01, 0.82);
  masterKnob.onValueChange = [this] {
    engine.masterOutput.store(static_cast<float>(masterKnob.getValue()),
                              std::memory_order_release);
  };

  // Bay 1: Tone EQ
  cfgKeycap(eqEnableBtn, "ENABLE", 0xffc6baa4, true, true);
  eqEnableBtn.onClick = [this] {
    engine.eqEnabled.store(eqEnableBtn.getToggleState(), std::memory_order_release);
    repaint();
  };
  cfgKeycap(eqAnalogBtn, "ANALOG", 0xffc6baa4, true, true);
  eqAnalogBtn.onClick = [this] {
    engine.eqAnalog.store(eqAnalogBtn.getToggleState(), std::memory_order_release);
    repaint();
  };

  std::atomic<float> *eqTargets[5] = {&engine.eqLowDb, &engine.eqLowMidDb,
                                      &engine.eqHighMidDb, &engine.eqHighDb,
                                      &engine.eqAirDb};
  for (int i = 0; i < 5; ++i) {
    cfgKnob(eqKnobs[static_cast<size_t>(i)], -12.0, 12.0, 0.1, 0.0);
    auto *target = eqTargets[i];
    eqKnobs[static_cast<size_t>(i)].onValueChange = [this, i, target] {
      target->store(static_cast<float>(eqKnobs[static_cast<size_t>(i)].getValue()),
                    std::memory_order_release);
      repaint();
    };
  }

  // Bay 2: Room Spaces
  const char *rNames[4] = {"HALL", "STAGE", "STUDIO", "CHAMBER"};
  for (int i = 0; i < 4; ++i) {
    auto &b = roomBtns[static_cast<size_t>(i)];
    cfgKeycap(b, rNames[i], 0xff9f9788, true, true);
    b.setRadioGroupId(8401);
    b.onClick = [this, i] {
      engine.roomMode.store(i, std::memory_order_release);
      repaint();
    };
  }

  const double rMin[5] = {0.0, 0.0, 0.0, 0.0, 0.0};
  const double rMax[5] = {1.0, 1.0, 120.0, 1.0, 1.0};
  const double rStep[5] = {0.01, 0.01, 1.0, 0.01, 0.01};
  const double rDef[5] = {0.62, 0.58, 18.0, 0.42, 0.28};
  std::atomic<float> *rTargets[5] = {&engine.roomSize, &engine.roomDecay,
                                     &engine.roomPreDelayMs, &engine.roomDamping,
                                     &engine.roomMix};
  for (int i = 0; i < 5; ++i) {
    cfgKnob(roomKnobs[static_cast<size_t>(i)], rMin[i], rMax[i], rStep[i], rDef[i]);
    auto *target = rTargets[i];
    roomKnobs[static_cast<size_t>(i)].onValueChange = [this, i, target] {
      target->store(static_cast<float>(roomKnobs[static_cast<size_t>(i)].getValue()),
                    std::memory_order_release);
      repaint();
    };
  }

  micBatSwitch = std::make_unique<BatToggleSwitch>(true, [this](bool isRoom) {
    engine.micRoomPerspective.store(isRoom, std::memory_order_release);
    repaint();
  });
  addAndMakeVisible(*micBatSwitch);

  // Bay 3: MIDI & Expression
  const char *vNames[3] = {"SOFT", "LINEAR", "HARD"};
  for (int i = 0; i < 3; ++i) {
    auto &b = velModeBtns[static_cast<size_t>(i)];
    cfgKeycap(b, vNames[i], 0xff9c9486, true, true);
    b.setRadioGroupId(8402);
    b.onClick = [this, i] {
      engine.velCurveMode.store(i, std::memory_order_release);
      engine.resetVelPointsFromCurve();
      repaint();
    };
  }

  cfgKnob(velKnobs[0], -1.0, 1.0, 0.01, 0.0);
  velKnobs[0].onValueChange = [this] {
    engine.velCurve.store(static_cast<float>(velKnobs[0].getValue()),
                          std::memory_order_release);
    engine.resetVelPointsFromCurve();
    repaint();
  };
  cfgKnob(velKnobs[1], 1.0, 64.0, 1.0, 1.0);
  velKnobs[1].onValueChange = [this] {
    engine.velMin.store(static_cast<int>(velKnobs[1].getValue()),
                        std::memory_order_release);
    if (engine.velCustomPoints.load(std::memory_order_relaxed))
      engine.rebuildVelLut();
    else
      engine.resetVelPointsFromCurve();
    repaint();
  };
  cfgKnob(velKnobs[2], 64.0, 127.0, 1.0, 127.0);
  velKnobs[2].onValueChange = [this] {
    engine.velMax.store(static_cast<int>(velKnobs[2].getValue()),
                        std::memory_order_release);
    if (engine.velCustomPoints.load(std::memory_order_relaxed))
      engine.rebuildVelLut();
    else
      engine.resetVelPointsFromCurve();
    repaint();
  };

  halfPedalBatSwitch = std::make_unique<BatToggleSwitch>(false, [this](bool on) {
    engine.halfPedal.store(on, std::memory_order_release);
    repaint();
  });
  addAndMakeVisible(*halfPedalBatSwitch);

  std::atomic<int> *ccTargets[4] = {&engine.cc64Sustain, &engine.cc11Expr,
                                    &engine.cc67Soft, &engine.cc1Mod};
  const double ccDef[4] = {64.0, 100.0, 0.0, 12.0};
  for (int i = 0; i < 4; ++i) {
    cfgKnob(ccKnobs[static_cast<size_t>(i)], 0.0, 127.0, 1.0, ccDef[i]);
    auto *target = ccTargets[i];
    ccKnobs[static_cast<size_t>(i)].onValueChange = [this, i, target] {
      target->store(static_cast<int>(ccKnobs[static_cast<size_t>(i)].getValue()),
                    std::memory_order_release);
      repaint();
    };
  }

  refreshFromEngine();
  startTimerHz(30);
}

Grand73Component::~Grand73Component() {
  stopTimer();
  initButton.setLookAndFeel(nullptr);
  popOutBtn.setLookAndFeel(nullptr);
  closeBtn.setLookAndFeel(nullptr);
  masterKnob.setLookAndFeel(nullptr);
  eqEnableBtn.setLookAndFeel(nullptr);
  eqAnalogBtn.setLookAndFeel(nullptr);
  for (auto &k : eqKnobs) k.setLookAndFeel(nullptr);
  for (auto &b : roomBtns) b.setLookAndFeel(nullptr);
  for (auto &k : roomKnobs) k.setLookAndFeel(nullptr);
  for (auto &b : velModeBtns) b.setLookAndFeel(nullptr);
  for (auto &k : velKnobs) k.setLookAndFeel(nullptr);
  for (auto &k : ccKnobs) k.setLookAndFeel(nullptr);
}

void Grand73Component::paint(juce::Graphics &g) {
  const auto full = getLocalBounds();
  g.fillAll(juce::Colour(0xff141210));

  // Outer walnut wood side cheeks framing the entire instrument.
  drawWalnutStrip(g, full.withWidth(kWalnutEdgeW));
  drawWalnutStrip(g, full.withLeft(full.getRight() - kWalnutEdgeW));

  // 1. Top brushed-black anodized header bar.
  {
    const auto hf = headerBounds.toFloat();
    juce::ColourGradient hdr(juce::Colour(0xff2c2925), hf.getX(), hf.getY(),
                             juce::Colour(0xff141311), hf.getX(), hf.getBottom(),
                             false);
    g.setGradientFill(hdr);
    g.fillRect(hf);
    g.setColour(juce::Colour(0x09ffffff));
    for (int y = headerBounds.getY() + 2; y < headerBounds.getBottom(); y += 3)
      g.drawHorizontalLine(y, hf.getX(), hf.getRight());
    g.setColour(juce::Colour(0xff090909));
    g.drawHorizontalLine(headerBounds.getBottom() - 1, hf.getX(), hf.getRight());

    // Riveted brass GRAND 73 nameplate
    drawBrassNameplate(g, plaqueBounds, "GRAND 73");

    // Recessed machined VU pod with twin circular backlit analog VU meters
    drawVintageRoundVu(g, vuLBounds.toFloat(), peakToMeterNorm(vuLSmooth), "OUTPUT L");
    drawVintageRoundVu(g, vuRBounds.toFloat(), peakToMeterNorm(vuRSmooth), "OUTPUT R");

    g.setColour(juce::Colour(0xffe5d8be));
    g.setFont(grandFont(10.5f, true, 0.06f));
    g.drawText("MASTER OUTPUT", masterLblBounds, juce::Justification::centred);
  }

  // 2. Dynamic panoramic banner for the active piano body (Studio C for
  //    Chateau Grand, wooden church sanctuary for Yamaha Church Grand, cozy
  //    living room for Family Upright) with recessed shadow frame & attribution.
  {
    const auto activeBody = static_cast<Grand73Processor::PianoBody>(
        engine.pianoBody.load(std::memory_order_relaxed));
    const juce::Image *activeImg = &studioBanner;
    juce::String creditText =
        "Chateau Grand (Salamander C5)  |  Samples: Alexander Holm; voicing: John Nebauer & GD Craft (CC BY 3.0)";
    if (activeBody == Grand73Processor::PianoBody::YamahaGrand) {
      if (churchBanner.isValid())
        activeImg = &churchBanner;
      creditText = "Yamaha Church Grand  |  Samples & engine by PKCubed (CC BY 4.0)";
    } else if (activeBody == Grand73Processor::PianoBody::FamilyUpright) {
      if (uprightBanner.isValid())
        activeImg = &uprightBanner;
      creditText = "Family Upright  |  Samples & engine by PKCubed (CC BY 4.0)";
    } else if (activeBody == Grand73Processor::PianoBody::FamilyUprightFelt) {
      if (uprightBanner.isValid())
        activeImg = &uprightBanner;
      creditText = "Family Upright (Felt)  |  Samples & engine by PKCubed (CC BY 4.0)";
    }

    if (activeImg->isValid()) {
      const auto bf = bannerBounds.toFloat();
      g.setOpacity(1.0f);
      g.drawImage(*activeImg, bf, juce::RectanglePlacement::fillDestination);
      // Subtle recessed inner shadow frame
      juce::ColourGradient topSh(juce::Colour(0x88000000), bf.getX(), bf.getY(),
                                 juce::Colour(0x00000000), bf.getX(),
                                 bf.getY() + 10.0f, false);
      g.setGradientFill(topSh);
      g.fillRect(bf.withHeight(10.0f));
      juce::ColourGradient botSh(juce::Colour(0x00000000), bf.getX(),
                                 bf.getBottom() - 24.0f, juce::Colour(0xaa000000),
                                 bf.getX(), bf.getBottom(), false);
      g.setGradientFill(botSh);
      g.fillRect(bf.withTop(bf.getBottom() - 24.0f));

      // Attribution credit in bottom-right corner
      const juce::Font creditFont(juce::FontOptions(11.0f));
      g.setFont(creditFont);
      const float textW =
          juce::GlyphArrangement::getStringWidth(creditFont, creditText) + 14.0f;
      const auto pill = juce::Rectangle<float>(
          bf.getRight() - textW - 8.0f, bf.getBottom() - 20.0f, textW, 16.0f);
      g.setColour(juce::Colour(0x88100d0a));
      g.fillRoundedRectangle(pill, 3.0f);
      g.setColour(juce::Colour(0xdde6dac4));
      g.drawText(creditText, pill, juce::Justification::centred, false);

      if (engine.isBankLoading()) {
        g.setColour(juce::Colour(0xb80b0907));
        g.fillRect(bf);

        const int bodyId = engine.pianoBody.load(std::memory_order_acquire);
        juce::String bodyLabel = "Piano";
        if (bodyId == static_cast<int>(Fanfare::Grand73Processor::PianoBody::YamahaGrand))
          bodyLabel = "Yamaha Church Grand";
        else if (bodyId == static_cast<int>(Fanfare::Grand73Processor::PianoBody::FamilyUpright))
          bodyLabel = "Family Upright";
        else if (bodyId == static_cast<int>(Fanfare::Grand73Processor::PianoBody::FamilyUprightFelt))
          bodyLabel = "Family Upright (Felt)";
        else if (bodyId == static_cast<int>(Fanfare::Grand73Processor::PianoBody::ChateauGrand))
          bodyLabel = "Chateau Grand";

        const float cardW = juce::jmin(300.0f, bf.getWidth() - 28.0f);
        const float cardH = 66.0f;
        const auto card = juce::Rectangle<float>(
            bf.getCentreX() - cardW * 0.5f, bf.getCentreY() - cardH * 0.5f,
            cardW, cardH);

        g.setColour(juce::Colour(0xf017120d));
        g.fillRoundedRectangle(card, 6.0f);
        g.setColour(juce::Colour(0xffd48f2a));
        g.drawRoundedRectangle(card, 6.0f, 1.4f);

        const juce::Font titleFont(juce::FontOptions(13.5f).withStyle("Bold"));
        g.setFont(titleFont);
        g.setColour(juce::Colour(0xfff5b242));
        g.drawText("Loading " + bodyLabel + "...",
                   card.getX() + 14.0f, card.getY() + 9.0f,
                   card.getWidth() - 28.0f, 18.0f,
                   juce::Justification::centred, true);

        const juce::Font subFont(juce::FontOptions(11.0f));
        g.setFont(subFont);
        g.setColour(juce::Colour(0xccd9ccb8));
        g.drawText("Loading sample bank into memory",
                   card.getX() + 14.0f, card.getY() + 27.0f,
                   card.getWidth() - 28.0f, 15.0f,
                   juce::Justification::centred, true);

        const auto track = juce::Rectangle<float>(
            card.getX() + 18.0f, card.getBottom() - 16.0f,
            card.getWidth() - 36.0f, 6.0f);
        g.setColour(juce::Colour(0x44f5b242));
        g.fillRoundedRectangle(track, 3.0f);

        const float segW = track.getWidth() * 0.32f;
        const float travel = track.getWidth() - segW;
        const float phase = 0.5f - 0.5f * std::cos(animPhase * 1.4f);
        const auto bar = juce::Rectangle<float>(
            track.getX() + travel * phase, track.getY(), segW, track.getHeight());
        g.setColour(juce::Colour(0xfff5b242));
        g.fillRoundedRectangle(bar, 3.0f);
      }

      g.setColour(juce::Colour(0xaa000000));
      g.drawRect(bf, 1.5f);
    }
  }

  // 3. Three walnut-divided hardware bays.
  drawBrushedBay(g, bay1Bounds, juce::Colour(0xffd2c7b1), juce::Colour(0xffa79c87),
                 juce::Colour(0xff544b3b));
  drawBrushedBay(g, bay2Bounds, juce::Colour(0xff38332d), juce::Colour(0xff1e1b18),
                 juce::Colour(0xff110f0d));
  drawBrushedBay(g, bay3Bounds, juce::Colour(0xff4a3a2d), juce::Colour(0xff292018),
                 juce::Colour(0xff17110d));

  // Vertical walnut dividers between the three bays.
  drawWalnutStrip(g, {bay1Bounds.getRight(), baysBounds.getY(), kWalnutDivW,
                      baysBounds.getHeight()});
  drawWalnutStrip(g, {bay2Bounds.getRight(), baysBounds.getY(), kWalnutDivW,
                      baysBounds.getHeight()});

  // Flanking horizontal divider lines around bay titles.
  drawFlankedTitle(g, eqHeaderBounds, "TONE EQ", juce::Colour(0xff251c10),
                   juce::Colour(0x66403422), 15.0f);
  drawFlankedTitle(g, roomHeaderBounds, "ROOM SPACES", juce::Colour(0xfff4e8d2),
                   juce::Colour(0x55d8c8a8), 15.0f);
  drawFlankedTitle(g, midiHeaderBounds, "MIDI & EXPRESSION",
                   juce::Colour(0xfff4e8d2), juce::Colour(0x55d8c8a8), 15.0f);
  drawFlankedTitle(g, velSubHdrBounds, "VELOCITY CURVE",
                   juce::Colour(0xffe0d3ba), juce::Colour(0x44cbbda3), 11.5f);
  drawFlankedTitle(g, ccSubHdrBounds, "CC ADJUSTMENTS",
                   juce::Colour(0xffe0d3ba), juce::Colour(0x44cbbda3), 11.5f);

  // --- BAY 1 SCREEN: TONE EQ (Axes + Cyan RTA fill + Golden Curve + Nodes) ---
  {
    drawRecessedGlassFrame(g, eqOledBounds);
    const auto inner = eqOledBounds.toFloat().reduced(4.0f);
    const auto plot = inner.withTrimmedLeft(38.0f).withTrimmedRight(8.0f)
                           .withTrimmedTop(10.0f).withTrimmedBottom(20.0f);

    // Fine grid lines
    g.setColour(juce::Colour(0x16ffffff));
    for (int i = 0; i <= 4; ++i)
      g.drawHorizontalLine(static_cast<int>(plot.getY() + plot.getHeight() * i / 4.0f),
                           plot.getX(), plot.getRight());
    for (int i = 0; i < 10; ++i)
      g.drawVerticalLine(static_cast<int>(plot.getX() + plot.getWidth() * i / 9.0f),
                         plot.getY(), plot.getBottom());

    // dB & Frequency axis labels
    g.setColour(juce::Colour(0xddbbd0e3));
    g.setFont(grandFont(10.0f, false, 0.02f));
    g.drawText("+12 dB", static_cast<int>(inner.getX() + 2), static_cast<int>(plot.getY() - 5), 34, 13, juce::Justification::centredRight);
    g.drawText("0 dB", static_cast<int>(inner.getX() + 2), static_cast<int>(plot.getCentreY() - 6), 34, 13, juce::Justification::centredRight);
    g.drawText("-12 dB", static_cast<int>(inner.getX() + 2), static_cast<int>(plot.getBottom() - 7), 34, 13, juce::Justification::centredRight);

    const char *freqs[10] = {"31","63","125","250","500","1k","2k","4k","8k","16k"};
    for (int i = 0; i < 10; ++i) {
      const float fx = plot.getX() + plot.getWidth() * i / 9.0f;
      g.drawText(freqs[i], static_cast<int>(fx - 15), static_cast<int>(plot.getBottom() + 3), 30, 14, juce::Justification::centred);
    }

    // Translucent glowing cyan-blue RTA spectrum fill behind curve
    const float liveEnergy = juce::jlimit(0.28f, 1.0f, 0.34f + (vuLSmooth + vuRSmooth) * 0.9f);
    juce::Path rtaFill, rtaLine;
    rtaFill.startNewSubPath(plot.getX(), plot.getBottom());
    constexpr int rtaPts = 64;
    for (int i = 0; i <= rtaPts; ++i) {
      const float t = static_cast<float>(i) / static_cast<float>(rtaPts);
      const float shape = std::sin(t * 3.14159f) * (0.62f - 0.32f * t) +
                          0.12f * std::sin(t * 27.0f + animPhase * 0.6f) * (1.0f - t * 0.5f) +
                          0.07f * std::cos(t * 51.0f - animPhase * 0.9f);
      const float hNorm = juce::jlimit(0.04f, 0.78f, shape * liveEnergy);
      const float x = plot.getX() + t * plot.getWidth();
      const float y = plot.getBottom() - hNorm * plot.getHeight();
      rtaFill.lineTo(x, y);
      if (i == 0) rtaLine.startNewSubPath(x, y);
      else rtaLine.lineTo(x, y);
    }
    rtaFill.lineTo(plot.getRight(), plot.getBottom());
    rtaFill.closeSubPath();
    juce::ColourGradient cyanGrad(juce::Colour(0x5536b8e0), plot.getX(), plot.getY() + plot.getHeight() * 0.35f,
                                  juce::Colour(0x0d1b5c78), plot.getX(), plot.getBottom(), false);
    g.setGradientFill(cyanGrad);
    g.fillPath(rtaFill);
    g.setColour(juce::Colour(0x995fd8ff));
    g.strokePath(rtaLine, juce::PathStrokeType(1.1f));

    // Glowing amber EQ curve + 5 glowing amber circular node handles
    const bool eqOn = engine.eqEnabled.load();
    const juce::Colour eqCol = eqOn ? juce::Colour(0xfff4b042) : juce::Colour(0xff6b727d);
    const float l = engine.eqLowDb.load(), lm = engine.eqLowMidDb.load(),
                hm = engine.eqHighMidDb.load(), hi = engine.eqHighDb.load(),
                air = engine.eqAirDb.load();
    juce::Path curve;
    for (int i = 0; i <= 56; ++i) {
      const float t = static_cast<float>(i) / 56.0f;
      const float db = evalGrandEqDb(t, l, lm, hm, hi, air);
      const float x = plot.getX() + t * plot.getWidth();
      const float y = plot.getCentreY() - (db / 12.0f) * (plot.getHeight() * 0.45f);
      if (i == 0) curve.startNewSubPath(x, y);
      else curve.lineTo(x, y);
    }
    g.setColour(eqCol.withAlpha(0.28f));
    g.strokePath(curve, juce::PathStrokeType(4.5f));
    g.setColour(eqCol);
    g.strokePath(curve, juce::PathStrokeType(1.8f));

    const float lmHz = juce::jlimit(120.0f, 1200.0f, engine.eqLowMidHz.load());
    const float hmHz = juce::jlimit(1000.0f, 6000.0f, engine.eqHighMidHz.load());
    auto hzToX = [](float hz) {
      return juce::jlimit(0.05f, 0.95f, std::log2(hz / 31.25f) / 9.0f);
    };
    const float nodeX[5] = {0.12f, hzToX(lmHz), hzToX(hmHz), 0.78f, 0.92f};
    const float nodeDb[5] = {l, lm, hm, hi, air};
    for (int b = 0; b < 5; ++b) {
      const float nx = plot.getX() + nodeX[b] * plot.getWidth();
      const float ny = plot.getCentreY() - (nodeDb[b] / 12.0f) * (plot.getHeight() * 0.45f);
      const bool active = (draggingEqBand == b);
      g.setColour(eqCol.withAlpha(active ? 0.55f : 0.32f));
      const float haloR = active ? 8.5f : 6.5f;
      g.fillEllipse(nx - haloR, ny - haloR, haloR * 2.0f, haloR * 2.0f);
      g.setColour(juce::Colour(0xff14110c));
      g.fillEllipse(nx - 3.6f, ny - 3.6f, 7.2f, 7.2f);
      g.setColour(eqCol.brighter(active ? 0.45f : 0.2f));
      g.drawEllipse(nx - 3.6f, ny - 3.6f, 7.2f, 7.2f, active ? 2.0f : 1.5f);
    }
    if (draggingEqBand >= 0 && draggingEqBand < 5) {
      const float db = nodeDb[draggingEqBand];
      juce::String lbl;
      if (draggingEqBand == 1)
        lbl = juce::String(static_cast<int>(std::round(lmHz))) + " Hz  " +
              (db >= 0.0f ? "+" : "") + juce::String(db, 1) + " dB";
      else if (draggingEqBand == 2)
        lbl = juce::String(hmHz / 1000.0f, 2) + " kHz  " +
              (db >= 0.0f ? "+" : "") + juce::String(db, 1) + " dB";
      else
        lbl = (db >= 0.0f ? "+" : "") + juce::String(db, 1) + " dB";
      g.setFont(grandFont(10.0f, true));
      g.setColour(juce::Colour(0xbb100d0a));
      const auto tip = juce::Rectangle<float>(plot.getRight() - 104.0f, plot.getY() + 2.0f, 102.0f, 16.0f);
      g.fillRoundedRectangle(tip, 3.0f);
      g.setColour(juce::Colour(0xfff6d28e));
      g.drawText(lbl, tip.toNearestInt(), juce::Justification::centred);
    }
    drawDiagonalGlassSheen(g, inner);
  }

  // --- BAY 2 SCREEN: ROOM SPACES (Recessed Header + Dense Golden Impulse) ---
  {
    drawRecessedGlassFrame(g, roomOledBounds);
    const auto inner = roomOledBounds.toFloat().reduced(4.0f);
    auto hdrBar = inner.withHeight(22.0f);
    g.setColour(juce::Colour(0x45000000));
    g.fillRect(hdrBar);
    g.setColour(juce::Colour(0x28ffffff));
    g.drawHorizontalLine(static_cast<int>(hdrBar.getBottom()), inner.getX(), inner.getRight());

    const int rm = engine.roomMode.load();
    const char *rTitles[4] = {"CONCERT HALL", "STAGE", "STUDIO", "CHAMBER"};
    g.setColour(juce::Colour(0xfff4e8d2));
    g.setFont(grandFont(12.5f, true, 0.10f));
    g.drawText(rTitles[juce::jlimit(0, 3, rm)], hdrBar.toNearestInt(),
               juce::Justification::centred);

    const auto plot = inner.withTrimmedTop(24.0f).reduced(6.0f, 6.0f);
    g.setColour(juce::Colour(0x16ffffff));
    for (int i = 1; i < 6; ++i)
      g.drawVerticalLine(static_cast<int>(plot.getX() + plot.getWidth() * i / 6.0f),
                         plot.getY(), plot.getBottom());
    g.drawHorizontalLine(static_cast<int>(plot.getCentreY()), plot.getX(), plot.getRight());

    // Dense glowing amber impulse-decay waveform (continuous filled envelope + dense spikes).
    const float decay = 1.5f + (1.0f - engine.roomDecay.load()) * 3.8f;
    const float damp = engine.roomDamping.load();
    const float preNorm = juce::jlimit(0.0f, 0.22f, engine.roomPreDelayMs.load() / 260.0f);
    const int nCols = juce::jlimit(80, 220, static_cast<int>(plot.getWidth()));

    juce::Path envFill;
    envFill.startNewSubPath(plot.getX() + preNorm * plot.getWidth(), plot.getCentreY());
    for (int i = 0; i < nCols; ++i) {
      const float t = static_cast<float>(i) / static_cast<float>(nCols - 1);
      if (t < preNorm) continue;
      const float dt = (t - preNorm) / juce::jmax(0.01f, 1.0f - preNorm);
      const float env = std::exp(-dt * decay) * (1.0f - 0.18f * damp * dt);
      const float mod = 0.35f + 0.65f * std::abs(std::sin(i * 1.37f) * std::cos(i * 0.53f));
      const float bh = env * mod * (plot.getHeight() * 0.46f);
      const float x = plot.getX() + t * plot.getWidth();
      g.setColour(juce::Colour(0xfff0aa3c).withAlpha(juce::jlimit(0.18f, 0.92f, env + 0.15f)));
      g.drawVerticalLine(static_cast<int>(x), plot.getCentreY() - bh, plot.getCentreY() + bh);
      envFill.lineTo(x, plot.getCentreY() - env * plot.getHeight() * 0.30f);
    }
    for (int i = nCols - 1; i >= 0; --i) {
      const float t = static_cast<float>(i) / static_cast<float>(nCols - 1);
      if (t < preNorm) continue;
      const float dt = (t - preNorm) / juce::jmax(0.01f, 1.0f - preNorm);
      const float env = std::exp(-dt * decay) * (1.0f - 0.18f * damp * dt);
      const float x = plot.getX() + t * plot.getWidth();
      envFill.lineTo(x, plot.getCentreY() + env * plot.getHeight() * 0.30f);
    }
    envFill.closeSubPath();
    g.setColour(juce::Colour(0x28ffb338));
    g.fillPath(envFill);
    drawDiagonalGlassSheen(g, inner);
  }

  // --- BAY 3 SCREEN: VELOCITY CURVE (Smooth Bezier + Draggable Glowing Node) ---
  {
    drawRecessedGlassFrame(g, velOledBounds);
    const auto inner = velOledBounds.toFloat().reduced(4.0f);
    const auto plot = inner.reduced(6.0f, 6.0f);
    g.setColour(juce::Colour(0x18ffffff));
    for (int i = 1; i < 5; ++i) {
      g.drawHorizontalLine(static_cast<int>(plot.getY() + plot.getHeight() * i / 5.0f),
                           plot.getX(), plot.getRight());
      g.drawVerticalLine(static_cast<int>(plot.getX() + plot.getWidth() * i / 5.0f),
                         plot.getY(), plot.getBottom());
    }

    juce::Path curve;
    for (int i = 0; i <= 40; ++i) {
      const float xn = static_cast<float>(i) / 40.0f;
      const float yn = engine.shapeVelocityNorm(xn);
      const float px = plot.getX() + xn * plot.getWidth();
      const float py = plot.getBottom() - yn * plot.getHeight();
      if (i == 0) curve.startNewSubPath(px, py);
      else curve.lineTo(px, py);
    }
    g.setColour(juce::Colour(0x40ffb038));
    g.strokePath(curve, juce::PathStrokeType(5.0f));
    g.setColour(juce::Colour(0xfff5b242));
    g.strokePath(curve, juce::PathStrokeType(2.0f));

    // 5 draggable glowing control points on the Velocity Curve spline
    for (int i = 0; i < Grand73Processor::kNumVelPoints; ++i) {
      const float pxNorm = engine.velPtsX[static_cast<size_t>(i)].load(std::memory_order_relaxed);
      const float pyNorm = engine.velPtsY[static_cast<size_t>(i)].load(std::memory_order_relaxed);
      const float nx = plot.getX() + pxNorm * plot.getWidth();
      const float ny = plot.getBottom() - pyNorm * plot.getHeight();
      const bool active = (draggingVelPoint == i);
      const float haloR = active ? 9.0f : 6.5f;
      g.setColour(juce::Colour(active ? 0x65ffbe48 : 0x38ffbe48));
      g.fillEllipse(nx - haloR, ny - haloR, haloR * 2.0f, haloR * 2.0f);
      g.setColour(juce::Colour(0xff14110c));
      g.fillEllipse(nx - 3.5f, ny - 3.5f, 7.0f, 7.0f);
      g.setColour(juce::Colour(active ? 0xfffff0c4 : 0xffffd88a));
      g.drawEllipse(nx - 3.5f, ny - 3.5f, 7.0f, 7.0f, active ? 2.0f : 1.4f);
    }
    if (draggingVelPoint >= 0 && draggingVelPoint < Grand73Processor::kNumVelPoints) {
      const int inV = juce::jlimit(1, 127, static_cast<int>(std::round(
          engine.velPtsX[static_cast<size_t>(draggingVelPoint)].load() * 127.0f)));
      const int outV = juce::jlimit(1, 127, static_cast<int>(std::round(
          engine.velPtsY[static_cast<size_t>(draggingVelPoint)].load() * 127.0f)));
      g.setFont(grandFont(9.5f, true));
      g.setColour(juce::Colour(0xbb100d0a));
      const auto tip = juce::Rectangle<float>(plot.getX() + 2.0f, plot.getY() + 2.0f, 84.0f, 15.0f);
      g.fillRoundedRectangle(tip, 3.0f);
      g.setColour(juce::Colour(0xfff6d28e));
      g.drawText("IN " + juce::String(inV) + " > " + juce::String(outV),
                 tip.toNearestInt(), juce::Justification::centred);
    }
    drawDiagonalGlassSheen(g, inner);
  }

  // --- KNOB LABELS & RECESSED DIGITAL READOUT PILLS ---
  const char *eqNames[5] = {"LOW", "LOW-MID", "HIGH-MID", "HIGH", "AIR"};
  for (int i = 0; i < 5; ++i) {
    g.setColour(juce::Colour(0xff23190d));
    g.setFont(grandFont(11.0f, true, 0.05f));
    g.drawText(eqNames[i], eqLblBounds[static_cast<size_t>(i)],
               juce::Justification::centred);
    const double v = eqKnobs[static_cast<size_t>(i)].getValue();
    drawReadoutPill(g, eqPillBounds[static_cast<size_t>(i)],
                    (v >= 0 ? "+" : "") + juce::String(v, 1) + " dB");
  }

  const char *rmNames[5] = {"SIZE", "DECAY", "PRE-DELAY", "DAMPING", "MIX"};
  for (int i = 0; i < 5; ++i) {
    g.setColour(juce::Colour(0xfff2e8d5));
    g.setFont(grandFont(10.5f, true, 0.05f));
    g.drawText(rmNames[i], roomLblBounds[static_cast<size_t>(i)],
               juce::Justification::centred);
  }

  g.setColour(juce::Colour(engine.micRoomPerspective.load() ? 0xffa89e8c : 0xfff4b042));
  g.setFont(grandFont(11.5f, true, 0.07f));
  g.drawText("CLOSE", micCloseLblBounds, juce::Justification::centredRight);
  g.setColour(juce::Colour(engine.micRoomPerspective.load() ? 0xfff4b042 : 0xffa89e8c));
  g.drawText("ROOM", micRoomLblBounds, juce::Justification::centredLeft);

  const char *velNames[3] = {"CURVE", "MIN", "MAX"};
  for (int i = 0; i < 3; ++i) {
    g.setColour(juce::Colour(0xfff2e8d5));
    g.setFont(grandFont(11.0f, true, 0.05f));
    g.drawText(velNames[i], velLblBounds[static_cast<size_t>(i)],
               juce::Justification::centred);
  }

  // HALF-PEDAL bat toggle labels
  g.setColour(juce::Colour(0xfff2e8d5));
  g.setFont(grandFont(10.0f, true, 0.04f));
  g.drawText("HALF-PEDAL", halfPedTitleBounds, juce::Justification::centred);
  g.setFont(grandFont(10.5f, true, 0.04f));
  g.setColour(juce::Colour(engine.halfPedal.load() ? 0xfff4b042 : 0xffa89e8c));
  g.drawText("On", halfPedOnBounds, juce::Justification::centred);
  g.setColour(juce::Colour(engine.halfPedal.load() ? 0xffa89e8c : 0xfff4b042));
  g.drawText("Off", halfPedOffBounds, juce::Justification::centred);

  const char *ccTop[4] = {"CC64", "CC11", "CC67", "CC1"};
  const char *ccBot[4] = {"SUSTAIN", "EXPR", "SOFT", "MOD"};
  for (int i = 0; i < 4; ++i) {
    g.setColour(juce::Colour(0xfff2e8d5));
    g.setFont(grandFont(11.0f, true, 0.05f));
    g.drawText(ccTop[i], ccTopLblBounds[static_cast<size_t>(i)],
               juce::Justification::centred);
    g.setFont(grandFont(10.0f, true, 0.05f));
    g.drawText(ccBot[i], ccBotLblBounds[static_cast<size_t>(i)],
               juce::Justification::centred);
    drawReadoutPill(g, ccPillBounds[static_cast<size_t>(i)],
                    juce::String(static_cast<int>(ccKnobs[static_cast<size_t>(i)].getValue())));
  }

  // 4. 3D-shaded 73-key weighted piano keyboard with crimson felt rail.
  paintKeyboard(g, keyboardBounds);
}

void Grand73Component::paintKeyboard(juce::Graphics &g,
                                           juce::Rectangle<int> area) const {
  if (area.isEmpty())
    return;

  // Recessed dark ebony keybed surround.
  g.setColour(juce::Colour(0xff0a0908));
  g.fillRect(area.expanded(2, 2));

  int numWhite = 0;
  for (int k = 0; k < kNumKeys; ++k)
    if (!isBlackKey(kFirstKeyMidi + k))
      ++numWhite;
  const float wkW = static_cast<float>(area.getWidth()) / static_cast<float>(numWhite);
  const float wkH = static_cast<float>(area.getHeight());
  const float bkW = wkW * 0.62f;
  const float bkH = wkH * 0.62f;

  // Thin crimson felt strip along the top edge with soft shadow underneath.
  g.setColour(juce::Colour(0xff7c1714));
  g.fillRect(area.getX(), area.getY(), area.getWidth(), 4);
  g.setColour(juce::Colour(0xff420b09));
  g.drawHorizontalLine(area.getY() + 4, static_cast<float>(area.getX()),
                       static_cast<float>(area.getRight()));

  // 3D-shaded ivory white keys with key-gap shadows & front lip bevel.
  int wi = 0;
  for (int k = 0; k < kNumKeys; ++k) {
    const int midi = kFirstKeyMidi + k;
    if (isBlackKey(midi)) continue;
    const bool down = engine.isNoteActiveForUi(midi) || (midi == mouseHeldNote);
    const float x = static_cast<float>(area.getX()) + wi * wkW;
    juce::Rectangle<float> kr(x + 0.6f, static_cast<float>(area.getY() + 5),
                              wkW - 1.2f, wkH - 5.0f);

    juce::ColourGradient ivory(
        down ? juce::Colour(0xffe0ae57) : juce::Colour(0xffded7c8), kr.getX(), kr.getY(),
        down ? juce::Colour(0xffc9933c) : juce::Colour(0xfff7f3ea), kr.getX(),
        kr.getY() + kr.getHeight() * 0.22f, false);
    ivory.addColour(0.88, down ? juce::Colour(0xffba832e) : juce::Colour(0xffe8e1d2));
    ivory.addColour(1.0, down ? juce::Colour(0xff8c601f) : juce::Colour(0xffb5ab98));
    g.setGradientFill(ivory);
    g.fillRoundedRectangle(kr, 1.5f);

    // Subtle key-gap right/left bevel highlights
    g.setColour(juce::Colour(0x38ffffff));
    g.drawVerticalLine(static_cast<int>(kr.getX() + 1.0f), kr.getY() + 2.0f, kr.getBottom() - 4.0f);
    g.setColour(juce::Colour(0x44000000));
    g.drawHorizontalLine(static_cast<int>(kr.getBottom() - 4.0f), kr.getX() + 1.0f, kr.getRight() - 1.0f);
    ++wi;
  }

  // 3D-shaded ebony black keys with cast shadow onto adjacent white keys.
  wi = 0;
  for (int k = 0; k < kNumKeys; ++k) {
    const int midi = kFirstKeyMidi + k;
    if (!isBlackKey(midi)) { ++wi; continue; }
    const bool down = engine.isNoteActiveForUi(midi) || (midi == mouseHeldNote);
    const float x = static_cast<float>(area.getX()) + wi * wkW - bkW * 0.5f;
    juce::Rectangle<float> kr(x, static_cast<float>(area.getY() + 4), bkW, bkH);

    // Cast shadow on white keybed
    g.setColour(juce::Colour(0x66000000));
    g.fillRoundedRectangle(kr.translated(2.2f, 2.8f), 2.0f);

    // Ebony outer body
    juce::ColourGradient ebony(down ? juce::Colour(0xffcf8d2e) : juce::Colour(0xff141312),
                               kr.getX(), kr.getY(),
                               down ? juce::Colour(0xff875615) : juce::Colour(0xff2c2926),
                               kr.getX(), kr.getBottom(), false);
    g.setGradientFill(ebony);
    g.fillRoundedRectangle(kr, 1.8f);

    // Raised beveled top face
    auto topFace = kr.reduced(1.5f, 2.0f).withTrimmedBottom(6.0f);
    juce::ColourGradient faceG(down ? juce::Colour(0xffe5a84b) : juce::Colour(0xff383430),
                               topFace.getX(), topFace.getY(),
                               down ? juce::Colour(0xffa66b1c) : juce::Colour(0xff1a1816),
                               topFace.getX(), topFace.getBottom(), false);
    g.setGradientFill(faceG);
    g.fillRoundedRectangle(topFace, 1.0f);
    g.setColour(juce::Colour(0x36ffffff));
    g.drawHorizontalLine(static_cast<int>(topFace.getBottom()), topFace.getX(), topFace.getRight());
  }
}

int Grand73Component::keyAtPoint(juce::Point<int> p) const {
  if (!keyboardBounds.contains(p))
    return -1;
  int numWhite = 0;
  for (int k = 0; k < kNumKeys; ++k)
    if (!isBlackKey(kFirstKeyMidi + k))
      ++numWhite;
  const float wkW = static_cast<float>(keyboardBounds.getWidth()) / static_cast<float>(numWhite);
  const float bkW = wkW * 0.62f;
  const float bkH = static_cast<float>(keyboardBounds.getHeight()) * 0.62f;

  if (p.y < keyboardBounds.getY() + static_cast<int>(bkH) + 4) {
    int wi = 0;
    for (int k = 0; k < kNumKeys; ++k) {
      const int midi = kFirstKeyMidi + k;
      if (!isBlackKey(midi)) { ++wi; continue; }
      const float x = static_cast<float>(keyboardBounds.getX()) + wi * wkW - bkW * 0.5f;
      if (p.x >= x && p.x <= x + bkW)
        return midi;
    }
  }
  int wi = 0;
  for (int k = 0; k < kNumKeys; ++k) {
    const int midi = kFirstKeyMidi + k;
    if (isBlackKey(midi)) continue;
    const float x = static_cast<float>(keyboardBounds.getX()) + wi * wkW;
    if (p.x >= x && p.x <= x + wkW)
      return midi;
    ++wi;
  }
  return -1;
}

int Grand73Component::velPointAtPoint(juce::Point<float> p) const {
  if (!velOledBounds.toFloat().contains(p))
    return -1;
  const auto plot = velOledBounds.toFloat().reduced(10.0f, 10.0f);
  int best = 0;
  float bestDistSq = 1.0e9f;
  for (int i = 0; i < Grand73Processor::kNumVelPoints; ++i) {
    const float nx = plot.getX() + engine.velPtsX[static_cast<size_t>(i)].load() * plot.getWidth();
    const float ny = plot.getBottom() - engine.velPtsY[static_cast<size_t>(i)].load() * plot.getHeight();
    const float dx = p.x - nx;
    const float dy = p.y - ny;
    const float d2 = dx * dx + dy * dy;
    if (d2 < bestDistSq) {
      bestDistSq = d2;
      best = i;
    }
  }
  return best;
}

void Grand73Component::applyVelocityDrag(juce::Point<float> localPt) {
  if (draggingVelPoint < 0 || draggingVelPoint >= Grand73Processor::kNumVelPoints)
    return;
  const auto plot = velOledBounds.toFloat().reduced(10.0f, 10.0f);
  const float xn = juce::jlimit(0.06f, 0.94f,
                                (localPt.x - plot.getX()) /
                                    juce::jmax(1.0f, plot.getWidth()));
  const float yn = 1.0f - juce::jlimit(0.01f, 0.99f,
                                       (localPt.y - plot.getY()) /
                                           juce::jmax(1.0f, plot.getHeight()));
  engine.setVelPoint(draggingVelPoint, xn, yn);
  repaint();
}

int Grand73Component::eqBandAtPoint(juce::Point<float> p) const {
  if (!eqOledBounds.toFloat().contains(p))
    return -1;
  const auto inner = eqOledBounds.toFloat().reduced(3.0f);
  const auto plot = inner.withTrimmedLeft(38.0f).withTrimmedRight(8.0f)
                         .withTrimmedTop(10.0f).withTrimmedBottom(20.0f);
  auto hzToX = [](float hz) {
    return juce::jlimit(0.05f, 0.95f, std::log2(hz / 31.25f) / 9.0f);
  };
  const float nodeX[5] = {
      0.12f,
      hzToX(juce::jlimit(120.0f, 1200.0f, engine.eqLowMidHz.load())),
      hzToX(juce::jlimit(1000.0f, 6000.0f, engine.eqHighMidHz.load())),
      0.78f, 0.92f};
  int best = 0;
  float bestDist = 1.0e9f;
  for (int b = 0; b < 5; ++b) {
    const float nx = plot.getX() + nodeX[b] * plot.getWidth();
    const float d = std::fabs(p.x - nx);
    if (d < bestDist) {
      bestDist = d;
      best = b;
    }
  }
  return best;
}

void Grand73Component::applyEqDrag(int band, juce::Point<float> localPt) {
  if (band < 0 || band >= 5)
    return;
  const auto inner = eqOledBounds.toFloat().reduced(3.0f);
  const auto plot = inner.withTrimmedLeft(38.0f).withTrimmedRight(8.0f)
                         .withTrimmedTop(10.0f).withTrimmedBottom(20.0f);
  const float halfSpan = juce::jmax(1.0f, plot.getHeight() * 0.45f);
  const float db =
      juce::jlimit(-12.0f, 12.0f, ((plot.getCentreY() - localPt.y) / halfSpan) * 12.0f);
  const float snapped = std::round(db * 10.0f) * 0.1f;
  std::atomic<float> *targets[5] = {&engine.eqLowDb, &engine.eqLowMidDb,
                                    &engine.eqHighMidDb, &engine.eqHighDb,
                                    &engine.eqAirDb};
  targets[band]->store(snapped, std::memory_order_release);
  eqKnobs[static_cast<size_t>(band)].setValue(snapped,
                                              juce::dontSendNotification);
  // 2-axis sweepable frequencies for LO-MID (120-1200 Hz) and HI-MID (1k-6k Hz).
  if (band == 1 || band == 2) {
    const float xn = juce::jlimit(0.05f, 0.95f,
                                  (localPt.x - plot.getX()) /
                                      juce::jmax(1.0f, plot.getWidth()));
    const float hz = 31.25f * std::pow(2.0f, xn * 9.0f);
    if (band == 1)
      engine.eqLowMidHz.store(juce::jlimit(120.0f, 1200.0f, hz),
                              std::memory_order_release);
    else
      engine.eqHighMidHz.store(juce::jlimit(1000.0f, 6000.0f, hz),
                               std::memory_order_release);
  }
  repaint();
}

void Grand73Component::mouseDown(const juce::MouseEvent &e) {
  const int eqBand = eqBandAtPoint(e.position);
  if (eqBand >= 0) {
    draggingEqBand = eqBand;
    applyEqDrag(eqBand, e.position);
    return;
  }
  const int vp = velPointAtPoint(e.position);
  if (vp >= 0) {
    draggingVelPoint = vp;
    applyVelocityDrag(e.position);
    return;
  }
  const int note = keyAtPoint(e.getPosition());
  if (note >= 0) {
    mouseHeldNote = note;
    engine.pushUiNote(note, true, 100);
    repaint();
  }
}

void Grand73Component::mouseDrag(const juce::MouseEvent &e) {
  if (draggingEqBand >= 0) {
    applyEqDrag(draggingEqBand, e.position);
    return;
  }
  if (draggingVelPoint >= 0) {
    applyVelocityDrag(e.position);
    return;
  }
  const int note = keyAtPoint(e.getPosition());
  if (note != mouseHeldNote) {
    if (mouseHeldNote >= 0) engine.pushUiNote(mouseHeldNote, false);
    mouseHeldNote = note;
    if (mouseHeldNote >= 0) engine.pushUiNote(mouseHeldNote, true, 100);
    repaint();
  }
}

void Grand73Component::mouseUp(const juce::MouseEvent &) {
  if (draggingEqBand >= 0) {
    draggingEqBand = -1;
    repaint();
  }
  if (draggingVelPoint >= 0) {
    draggingVelPoint = -1;
    repaint();
  }
  if (mouseHeldNote >= 0) {
    engine.pushUiNote(mouseHeldNote, false);
    mouseHeldNote = -1;
    repaint();
  }
}

void Grand73Component::mouseDoubleClick(const juce::MouseEvent &e) {
  if (velOledBounds.contains(e.getPosition())) {
    engine.velMidX.store(0.5f, std::memory_order_release);
    engine.velCurve.store(0.0f, std::memory_order_release);
    engine.resetVelPointsFromCurve();
    velKnobs[0].setValue(0.0, juce::dontSendNotification);
    repaint();
    return;
  }
  const int eqBand = eqBandAtPoint(e.position);
  if (eqBand >= 0) {
    std::atomic<float> *targets[5] = {&engine.eqLowDb, &engine.eqLowMidDb,
                                      &engine.eqHighMidDb, &engine.eqHighDb,
                                      &engine.eqAirDb};
    targets[eqBand]->store(0.0f, std::memory_order_release);
    if (eqBand == 1)
      engine.eqLowMidHz.store(320.0f, std::memory_order_release);
    else if (eqBand == 2)
      engine.eqHighMidHz.store(2400.0f, std::memory_order_release);
    eqKnobs[static_cast<size_t>(eqBand)].setValue(0.0,
                                                  juce::dontSendNotification);
    repaint();
  }
}

void Grand73Component::resized() {
  auto area = getLocalBounds();
  area.removeFromLeft(kWalnutEdgeW);
  area.removeFromRight(kWalnutEdgeW);

  const int totalH = area.getHeight();
  headerBounds = area.removeFromTop(juce::jlimit(62, 74, static_cast<int>(totalH * 0.102f)));
  bannerBounds = area.removeFromTop(juce::jlimit(134, 214, static_cast<int>(totalH * 0.275f)));
  keyboardBounds = area.removeFromBottom(juce::jlimit(76, 118, static_cast<int>(totalH * 0.145f))).reduced(4, 3);
  baysBounds = area;

  // Compact single-row brushed header: [GRAND 73] [Preset v] [Save] [Init] ... [VU L] [VU R] [MASTER]
  {
    auto hIn = headerBounds.reduced(14, 6);
    auto rightCluster = hIn.removeFromRight(258);
    auto mCol = rightCluster.removeFromRight(92);
    masterLblBounds = mCol.removeFromBottom(14);
    const int mks = juce::jmin(46, juce::jmin(mCol.getWidth(), mCol.getHeight()));
    masterKnob.setBounds(mCol.withSizeKeepingCentre(mks, mks));
    rightCluster.removeFromRight(10);
    const int vuSize = juce::jmin(62, hIn.getHeight());
    vuRBounds = rightCluster.removeFromRight(vuSize + 8).withSizeKeepingCentre(vuSize + 8, vuSize);
    rightCluster.removeFromRight(8);
    vuLBounds = rightCluster.removeFromRight(vuSize + 8).withSizeKeepingCentre(vuSize + 8, vuSize);

    plaqueBounds = hIn.removeFromLeft(132).withSizeKeepingCentre(132, 30);
    hIn.removeFromLeft(10);
    const int availCombos = juce::jmax(220, hIn.getWidth() - 166);
    const int bodyW = juce::jlimit(120, 175, availCombos / 2);
    const int comboW = juce::jlimit(100, 185, availCombos - bodyW - 6);
    pianoBodyBox.setBounds(hIn.removeFromLeft(bodyW).withSizeKeepingCentre(bodyW, 28));
    hIn.removeFromLeft(6);
    presetBox.setBounds(hIn.removeFromLeft(comboW).withSizeKeepingCentre(comboW, 28));
    hIn.removeFromLeft(6);
    initButton.setBounds(hIn.removeFromLeft(46).withSizeKeepingCentre(46, 28));
    hIn.removeFromLeft(6);
    popOutBtn.setBounds(hIn.removeFromLeft(62).withSizeKeepingCentre(62, 28));
    hIn.removeFromLeft(6);
    closeBtn.setBounds(hIn.removeFromLeft(30).withSizeKeepingCentre(30, 28));
  }

  // Split baysBounds into 3 equal bays separated by walnut dividers.
  const int bayW = (baysBounds.getWidth() - 2 * kWalnutDivW) / 3;
  auto bArea = baysBounds;
  bay1Bounds = bArea.removeFromLeft(bayW);
  bArea.removeFromLeft(kWalnutDivW);
  bay2Bounds = bArea.removeFromLeft(bayW);
  bArea.removeFromLeft(kWalnutDivW);
  bay3Bounds = bArea;

  // --- BAY 1: TONE EQ ---
  {
    auto in = bay1Bounds.reduced(12, 8);
    eqHeaderBounds = in.removeFromTop(20);
    in.removeFromTop(4);

    // ENABLE / ANALOG keycaps cleanly ABOVE the glass screen.
    auto btnRow = in.removeFromTop(26);
    const int bw = 78;
    eqEnableBtn.setBounds(btnRow.withSizeKeepingCentre(btnRow.getWidth() - 24, 26)
                              .removeFromLeft(bw));
    eqAnalogBtn.setBounds(btnRow.withSizeKeepingCentre(btnRow.getWidth() - 24, 26)
                              .removeFromRight(bw));
    in.removeFromTop(6);

    const int knobBlockH = juce::jlimit(94, 114, static_cast<int>(in.getHeight() * 0.46f));
    auto knobRow = in.removeFromBottom(knobBlockH);
    in.removeFromBottom(6);
    eqOledBounds = in;

    const int kw = knobRow.getWidth() / 5;
    for (int i = 0; i < 5; ++i) {
      auto cell = knobRow.removeFromLeft(kw).reduced(2, 0);
      auto packed = cell.withSizeKeepingCentre(cell.getWidth(), juce::jmin(94, cell.getHeight()));
      eqLblBounds[static_cast<size_t>(i)] = packed.removeFromTop(15);
      eqPillBounds[static_cast<size_t>(i)] = packed.removeFromBottom(19).reduced(1, 0);
      packed.removeFromBottom(3);
      const int ks = juce::jmin(54, juce::jmin(packed.getWidth(), packed.getHeight()));
      eqKnobs[static_cast<size_t>(i)].setBounds(packed.withSizeKeepingCentre(ks, ks));
    }
  }

  // --- BAY 2: ROOM SPACES ---
  {
    auto in = bay2Bounds.reduced(12, 8);
    roomHeaderBounds = in.removeFromTop(20);
    in.removeFromTop(6);

    auto micRow = in.removeFromBottom(26);
    const int swW = 46;
    auto swRect = micRow.withSizeKeepingCentre(swW, 24);
    micBatSwitch->setBounds(swRect);
    micCloseLblBounds = {swRect.getX() - 60, micRow.getY(), 54, micRow.getHeight()};
    micRoomLblBounds = {swRect.getRight() + 6, micRow.getY(), 54, micRow.getHeight()};
    in.removeFromBottom(4);

    auto knobRow = in.removeFromBottom(juce::jlimit(72, 84, static_cast<int>(in.getHeight() * 0.35f)));
    in.removeFromBottom(6);

    auto btnRow = in.removeFromBottom(26);
    const int bw = (btnRow.getWidth() - 12) / 4;
    for (int i = 0; i < 4; ++i) {
      roomBtns[static_cast<size_t>(i)].setBounds(btnRow.removeFromLeft(bw));
      btnRow.removeFromLeft(4);
    }
    in.removeFromBottom(8);
    roomOledBounds = in;

    const int kw = knobRow.getWidth() / 5;
    for (int i = 0; i < 5; ++i) {
      auto cell = knobRow.removeFromLeft(kw).reduced(2, 0);
      auto packed = cell.withSizeKeepingCentre(cell.getWidth(), juce::jmin(72, cell.getHeight()));
      roomLblBounds[static_cast<size_t>(i)] = packed.removeFromBottom(15);
      packed.removeFromBottom(2);
      const int ks = juce::jmin(52, juce::jmin(packed.getWidth(), packed.getHeight()));
      roomKnobs[static_cast<size_t>(i)].setBounds(packed.withSizeKeepingCentre(ks, ks));
    }
  }

  // --- BAY 3: MIDI & EXPRESSION ---
  {
    auto in = bay3Bounds.reduced(12, 8);
    midiHeaderBounds = in.removeFromTop(20);
    in.removeFromTop(2);
    velSubHdrBounds = in.removeFromTop(15);
    in.removeFromTop(4);

    // Top half: Velocity Curve OLED (left) + SOFT/LINEAR/HARD + CURVE/MIN/MAX (right).
    auto topHalf = in.removeFromTop(juce::jlimit(96, 128, static_cast<int>(in.getHeight() * 0.45f)));
    velOledBounds = topHalf.removeFromLeft(static_cast<int>(topHalf.getWidth() * 0.42f));
    topHalf.removeFromLeft(8);
    auto vBtnRow = topHalf.removeFromTop(26);
    const int vbW = (vBtnRow.getWidth() - 8) / 3;
    for (int i = 0; i < 3; ++i) {
      velModeBtns[static_cast<size_t>(i)].setBounds(vBtnRow.removeFromLeft(vbW));
      vBtnRow.removeFromLeft(4);
    }
    topHalf.removeFromTop(6);
    const int vkW = topHalf.getWidth() / 3;
    for (int i = 0; i < 3; ++i) {
      auto cell = topHalf.removeFromLeft(vkW).reduced(1, 0);
      auto packed = cell.withSizeKeepingCentre(cell.getWidth(), juce::jmin(68, cell.getHeight()));
      velLblBounds[static_cast<size_t>(i)] = packed.removeFromBottom(15);
      packed.removeFromBottom(2);
      const int ks = juce::jmin(48, juce::jmin(packed.getWidth(), packed.getHeight()));
      velKnobs[static_cast<size_t>(i)].setBounds(packed.withSizeKeepingCentre(ks, ks));
    }

    in.removeFromTop(6);
    ccSubHdrBounds = in.removeFromTop(16);
    in.removeFromTop(4);

    // Bottom half: tightly packed CC64 | HALF-PEDAL | CC11 | CC67 | CC1.
    const int ccW = in.getWidth() / 5;
    auto placeCc = [&](int idx, juce::Rectangle<int> cell) {
      auto packed = cell.withSizeKeepingCentre(cell.getWidth(), juce::jmin(98, cell.getHeight()));
      ccTopLblBounds[static_cast<size_t>(idx)] = packed.removeFromTop(15);
      ccPillBounds[static_cast<size_t>(idx)] = packed.removeFromBottom(18).reduced(2, 0);
      ccBotLblBounds[static_cast<size_t>(idx)] = packed.removeFromBottom(14);
      const int ks = juce::jmin(48, juce::jmin(packed.getWidth(), packed.getHeight()));
      ccKnobs[static_cast<size_t>(idx)].setBounds(packed.withSizeKeepingCentre(ks, ks));
    };
    placeCc(0, in.removeFromLeft(ccW).reduced(1, 0));

    auto hpCell = in.removeFromLeft(ccW);
    auto hpPack = hpCell.withSizeKeepingCentre(hpCell.getWidth(), juce::jmin(96, hpCell.getHeight()));
    halfPedTitleBounds = hpPack.removeFromTop(15);
    halfPedOnBounds = hpPack.removeFromTop(14);
    halfPedOffBounds = hpPack.removeFromBottom(15);
    halfPedalBatSwitch->setBounds(hpPack.withSizeKeepingCentre(34, juce::jmin(44, hpPack.getHeight())));

    placeCc(1, in.removeFromLeft(ccW).reduced(1, 0));
    placeCc(2, in.removeFromLeft(ccW).reduced(1, 0));
    placeCc(3, in.reduced(1, 0));
  }
}

void Grand73Component::refreshFromEngine() {
  pianoBodyBox.setSelectedId(engine.pianoBody.load() + 1,
                             juce::dontSendNotification);
  pianoBodyBox.setAlpha(engine.isBankLoading() ? 0.65f : 1.0f);
  if (!masterKnob.isMouseButtonDown())
    masterKnob.setValue(engine.masterOutput.load(), juce::dontSendNotification);
  eqEnableBtn.setToggleState(engine.eqEnabled.load(), juce::dontSendNotification);
  eqAnalogBtn.setToggleState(engine.eqAnalog.load(), juce::dontSendNotification);
  const float eqVals[5] = {engine.eqLowDb.load(), engine.eqLowMidDb.load(),
                           engine.eqHighMidDb.load(), engine.eqHighDb.load(),
                           engine.eqAirDb.load()};
  for (int i = 0; i < 5; ++i)
    if (!eqKnobs[static_cast<size_t>(i)].isMouseButtonDown())
      eqKnobs[static_cast<size_t>(i)].setValue(eqVals[i], juce::dontSendNotification);

  const int rm = engine.roomMode.load();
  for (int i = 0; i < 4; ++i)
    roomBtns[static_cast<size_t>(i)].setToggleState(i == rm, juce::dontSendNotification);
  const float rVals[5] = {engine.roomSize.load(), engine.roomDecay.load(),
                          engine.roomPreDelayMs.load(), engine.roomDamping.load(),
                          engine.roomMix.load()};
  for (int i = 0; i < 5; ++i)
    if (!roomKnobs[static_cast<size_t>(i)].isMouseButtonDown())
      roomKnobs[static_cast<size_t>(i)].setValue(rVals[i], juce::dontSendNotification);
  micBatSwitch->setState(engine.micRoomPerspective.load(), false);

  const int vm = engine.velCurveMode.load();
  for (int i = 0; i < 3; ++i)
    velModeBtns[static_cast<size_t>(i)].setToggleState(i == vm, juce::dontSendNotification);
  if (!velKnobs[0].isMouseButtonDown()) velKnobs[0].setValue(engine.velCurve.load(), juce::dontSendNotification);
  if (!velKnobs[1].isMouseButtonDown()) velKnobs[1].setValue(engine.velMin.load(), juce::dontSendNotification);
  if (!velKnobs[2].isMouseButtonDown()) velKnobs[2].setValue(engine.velMax.load(), juce::dontSendNotification);
  halfPedalBatSwitch->setState(engine.halfPedal.load(), false);
  const int ccVals[4] = {engine.cc64Sustain.load(), engine.cc11Expr.load(),
                         engine.cc67Soft.load(), engine.cc1Mod.load()};
  for (int i = 0; i < 4; ++i)
    if (!ccKnobs[static_cast<size_t>(i)].isMouseButtonDown())
      ccKnobs[static_cast<size_t>(i)].setValue(ccVals[i], juce::dontSendNotification);
  repaint();
}

void Grand73Component::timerCallback() {
  pianoBodyBox.setAlpha(engine.isBankLoading() ? 0.65f : 1.0f);
  vuLSmooth = juce::jmax(engine.peakL.load(std::memory_order_relaxed), vuLSmooth * 0.86f);
  vuRSmooth = juce::jmax(engine.peakR.load(std::memory_order_relaxed), vuRSmooth * 0.86f);
  if (vuLSmooth < 0.0005f) vuLSmooth = 0.0f;
  if (vuRSmooth < 0.0005f) vuRSmooth = 0.0f;
  animPhase += 0.06f;
  if (animPhase > 1000.0f) animPhase = 0.0f;
  repaint();
}


void Grand73Component::updateForHostBounds(juce::Rectangle<int> host) {
  const int w = juce::jmin(1120, juce::jmax(860, host.getWidth() - 40));
  const int h = juce::jmin(700, juce::jmax(560, host.getHeight() - 48));
  setBounds(host.getCentreX() - w / 2, host.getCentreY() - h / 2, w, h);
}

void Grand73Component::setPoppedOut(bool popped) {
  popOutBtn.setButtonText(popped ? TR("DOCK") : TR("POPOUT"));
}

} // namespace Fanfare
