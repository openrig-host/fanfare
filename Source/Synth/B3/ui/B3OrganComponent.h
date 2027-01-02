#pragma once

#include <JuceHeader.h>
#include "../../../I18n.h"
#include <array>
#include <cctype>
#include <cmath>
#include <functional>
#include <map>
#include <memory>
#include <utility>
#include <vector>

#include "../../../BoutiqueLookAndFeel.h"
#include "../../../ButtonRoles.h"
#include "../../../RackSlot.h"
#include "../../../SynthMidiSetupDialog.h"
#include "../../../ThemeManager.h"
#include "../B3OrganProcessor.h"
#include "../../SynthMidiLearn.h"
#include "B3WalnutTextureData.h"
#include "B3ConsoleAssetsData.h"
#include "../../SynthFaceplatesData.h"

namespace FanfareB3::Ui {

// ---- Shared Vintage Hardware Drawing Helpers ----
inline const juce::Image &getChassisCleanImage() {
  static const juce::Image img = juce::ImageFileFormat::loadFrom(
      b3_chassis_clean_jpg, (size_t)b3_chassis_clean_jpg_size);
  return img;
}
inline const juce::Image &getKnobFlutedImage() {
  static const juce::Image img = juce::ImageFileFormat::loadFrom(
      b3_knob_fluted_png, (size_t)b3_knob_fluted_png_size);
  return img;
}
inline const juce::Image &getVcDialImage() {
  static const juce::Image img = juce::ImageFileFormat::loadFrom(
      b3_vc_dial_png, (size_t)b3_vc_dial_png_size);
  return img;
}
inline const juce::Image &getSliderCapImage() {
  static const juce::Image img = juce::ImageFileFormat::loadFrom(
      b3_slider_cap_png, (size_t)b3_slider_cap_png_size);
  return img;
}
inline const juce::Image &getWalnutTexture() {
  static const juce::Image tex = juce::ImageFileFormat::loadFrom(
      b3_walnut_jpg, (size_t)b3_walnut_jpg_size);
  return tex;
}
inline void drawBrassScrew(juce::Graphics &g, float cx, float cy, float r = 2.6f,
                           float angle = 0.68f) {
  g.setColour(juce::Colour(0xCC0D0703));
  g.fillEllipse(cx - r - 0.5f, cy - r - 0.2f, r * 2.0f + 1.0f, r * 2.0f + 1.0f);
  juce::ColourGradient grad(juce::Colour(0xFFE5C481), cx - r * 0.5f, cy - r * 0.5f,
                            juce::Colour(0xFF694B20), cx + r * 0.7f, cy + r * 0.7f, true);
  g.setGradientFill(grad);
  g.fillEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f);
  g.setColour(juce::Colour(0x55FFF3D1));
  g.drawEllipse(cx - r + 0.3f, cy - r + 0.3f, r * 2.0f - 0.6f, r * 2.0f - 0.6f, 0.5f);
  const float dx = std::cos(angle) * (r * 0.68f);
  const float dy = std::sin(angle) * (r * 0.68f);
  g.setColour(juce::Colour(0xFF2B1B0A));
  g.drawLine(cx - dx, cy - dy, cx + dx, cy + dy, 0.95f);
}

inline void drawWalnutWood(juce::Graphics &g, juce::Rectangle<float> area,
                           float cornerRadius, bool horizontalGrain) {
  if (area.isEmpty())
    return;

  const auto &tex = getWalnutTexture();
  if (tex.isValid()) {
    g.saveState();
    juce::Path clip;
    clip.addRoundedRectangle(area, cornerRadius);
    g.reduceClipRegion(clip);

    g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
    g.drawImage(tex, area, juce::RectanglePlacement::fillDestination);

    if (!horizontalGrain) {
      juce::ColourGradient lacquer(juce::Colour(0x32120602), area.getX(), area.getY(),
                                   juce::Colour(0x68100501), area.getX(), area.getBottom(), false);
      g.setGradientFill(lacquer);
      g.fillRect(area);
    } else {
      juce::ColourGradient satin(juce::Colour(0x16FFE0B5), area.getX(), area.getY(),
                                 juce::Colour(0x46100501), area.getX(), area.getBottom(), false);
      g.setGradientFill(satin);
      g.fillRect(area);
    }

    g.restoreState();
    return;
  }

  juce::ColourGradient baseGrad(
      juce::Colour(0xFF563119), area.getX(), area.getY(),
      juce::Colour(0xFF2B1408),
      horizontalGrain ? area.getX() : area.getRight(),
      horizontalGrain ? area.getBottom() : area.getY(), false);
  baseGrad.addColour(0.45, juce::Colour(0xFF422310));
  g.setGradientFill(baseGrad);
  g.fillRoundedRectangle(area, cornerRadius);

  g.saveState();
  juce::Path clip;
  clip.addRoundedRectangle(area, cornerRadius);
  g.reduceClipRegion(clip);

  if (horizontalGrain) {
    const int y0 = (int)area.getY();
    const int y1 = (int)std::ceil(area.getBottom());
    for (int y = y0; y < y1; y += 2) {
      const float fy = (float)y;
      const float w = std::sin(fy * 0.14f) * 0.6f + std::cos(fy * 0.33f) * 0.4f;
      if (std::abs(w) > 0.22f) {
        g.setColour(w > 0.0f ? juce::Colour(0x1C8B5028) : juce::Colour(0x26120602));
        g.drawLine(area.getX(), fy, area.getRight(), fy + w * 4.5f,
                   w > 0.0f ? 1.1f : 1.5f);
      }
    }
  } else {
    const int x0 = (int)area.getX();
    const int x1 = (int)std::ceil(area.getRight());
    for (int x = x0; x < x1; x += 3) {
      const float fx = (float)x;
      const float w = std::sin(fx * 0.17f) + 0.45f * std::cos(fx * 0.41f);
      const bool light = w > 0.20f;
      g.setColour(light ? juce::Colour(0x1792562D) : juce::Colour(0x1E120703));
      g.drawLine(fx, area.getY(), fx + w * 2.5f, area.getBottom(), light ? 1.1f : 1.5f);
    }
  }
  g.restoreState();
}

inline void drawBrushedBronzePanel(juce::Graphics &g, juce::Rectangle<float> area,
                                   const juce::String &heading, bool withScrews = true) {
  if (area.isEmpty())
    return;
  g.setColour(juce::Colour(0x88080402));
  g.fillRoundedRectangle(area.translated(0.0f, 1.5f), 4.0f);

  juce::ColourGradient face(juce::Colour(0xB828221D), area.getX(), area.getY(),
                            juce::Colour(0xC8181410), area.getX(), area.getBottom(), false);
  g.setGradientFill(face);
  g.fillRoundedRectangle(area, 4.0f);

  g.saveState();
  juce::Path p;
  p.addRoundedRectangle(area, 4.0f);
  g.reduceClipRegion(p);
  for (int y = (int)area.getY() + 2; y < (int)area.getBottom(); y += 3) {
    g.setColour((y % 6 == 0) ? juce::Colour(0x0BFFFFFF) : juce::Colour(0x10000000));
    g.drawHorizontalLine(y, area.getX(), area.getRight());
  }
  g.restoreState();

  g.setColour(juce::Colour(0x666E5A44));
  g.drawRoundedRectangle(area.reduced(0.5f), 4.0f, 1.0f);
  g.setColour(juce::Colour(0x30FFF2D6));
  g.drawLine(area.getX() + 4.0f, area.getY() + 1.0f,
             area.getRight() - 4.0f, area.getY() + 1.0f, 0.8f);

  if (withScrews) {
    const float inset = 6.5f;
    drawBrassScrew(g, area.getX() + inset, area.getY() + inset, 2.2f, 0.5f);
    drawBrassScrew(g, area.getRight() - inset, area.getY() + inset, 2.2f, 1.1f);
    drawBrassScrew(g, area.getX() + inset, area.getBottom() - inset, 2.2f, -0.7f);
    drawBrassScrew(g, area.getRight() - inset, area.getBottom() - inset, 2.2f, 0.2f);
  }

  if (heading.isNotEmpty()) {
    g.setColour(juce::Colour(0xFFE5D1AA));
    g.setFont(BoutiqueLookAndFeel::condensedFont(10.5f, 0.08f));
    g.drawText(TR(heading), (int)area.getX() + 14, (int)area.getY() + 4,
               (int)area.getWidth() - 28, 15, juce::Justification::centredLeft, false);
  }
}

// ---- Custom Hardware LookAndFeel matching Vintage Walnut B3 Mockup ----
class B3VintageLookAndFeel : public BoutiqueLookAndFeel {
public:
  B3VintageLookAndFeel() {
    setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xFF221B16));
    setColour(juce::ComboBox::textColourId, juce::Colour(0xFFEBDDC5));
    setColour(juce::ComboBox::outlineColourId, juce::Colour(0xFF6B5842));
    setColour(juce::ComboBox::arrowColourId, juce::Colour(0xFFD0A96A));
    setColour(juce::PopupMenu::backgroundColourId, juce::Colour(0xFF1D1713));
    setColour(juce::PopupMenu::textColourId, juce::Colour(0xFFE8DAC2));
    setColour(juce::PopupMenu::highlightedBackgroundColourId, juce::Colour(0xFF8B4D20));
    setColour(juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
    setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF28201A));
    setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xFF7D431A));
    setColour(juce::TextButton::textColourOffId, juce::Colour(0xFFE6D7BE));
    setColour(juce::TextButton::textColourOnId, juce::Colour(0xFFFFF4E0));
    setColour(juce::ToggleButton::textColourId, juce::Colour(0xFFE2D4BC));
    setColour(juce::ToggleButton::tickColourId, juce::Colour(0xFFE07C34));
  }

  void drawButtonBackground(juce::Graphics &g, juce::Button &b,
                            const juce::Colour &bg, bool highlighted, bool down) override {
    juce::ignoreUnused(bg);
    const auto r = b.getLocalBounds().toFloat().reduced(0.5f);
    const bool on = b.getToggleState();
    auto topC = on ? juce::Colour(0xFF73421D) : juce::Colour(0xFF2C241E);
    auto botC = on ? juce::Colour(0xFF472710) : juce::Colour(0xFF191410);
    if (highlighted && b.isEnabled())
      topC = topC.brighter(0.14f);
    if (down)
      std::swap(topC, botC);

    juce::ColourGradient grad(topC, r.getX(), r.getY(), botC, r.getX(), r.getBottom(), false);
    g.setGradientFill(grad);
    g.fillRoundedRectangle(r, 3.0f);
    g.setColour(on ? juce::Colour(0xFFD59B56) : juce::Colour(0x886E5942));
    g.drawRoundedRectangle(r, 3.0f, 0.9f);
  }

  void drawComboBox(juce::Graphics &g, int width, int height, bool down,
                    int buttonX, int buttonY, int buttonW, int buttonH,
                    juce::ComboBox &box) override {
    juce::ignoreUnused(down);
    const auto r = juce::Rectangle<float>(0.5f, 0.5f, (float)width - 1.0f, (float)height - 1.0f);
    juce::ColourGradient grad(juce::Colour(0xFF28201B), 0.0f, 0.0f,
                              juce::Colour(0xFF17120E), 0.0f, (float)height, false);
    g.setGradientFill(grad);
    g.fillRoundedRectangle(r, 3.0f);
    g.setColour(box.hasKeyboardFocus(false) ? juce::Colour(0xFFD69F58)
                                            : juce::Colour(0x886E5942));
    g.drawRoundedRectangle(r, 3.0f, 1.0f);

    const float ax = (float)buttonX + (float)buttonW * 0.5f;
    const float ay = (float)buttonY + (float)buttonH * 0.5f;
    juce::Path arrow;
    arrow.addTriangle(ax - 3.5f, ay - 2.0f, ax + 3.5f, ay - 2.0f, ax, ay + 2.8f);
    g.setColour(juce::Colour(0xFFD2AD6F));
    g.fillPath(arrow);
  }

  void drawRotarySlider(juce::Graphics &g, int x, int y, int width, int height,
                        float sliderPos, float rotaryStartAngle,
                        float rotaryEndAngle, juce::Slider &s) override {
    juce::ignoreUnused(s);
    const auto b = juce::Rectangle<float>((float)x, (float)y, (float)width, (float)height).reduced(2.0f);
    const float fullDia = juce::jmax(16.0f, juce::jmin(b.getWidth(), b.getHeight()));
    const float dia = fullDia * 0.88f;
    const float rad = dia * 0.5f;
    const float cx = b.getCentreX();
    const float cy = b.getCentreY();
    const float angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);

    // Stationary radial vintage dial tick marks around the knob
    const int numTicks = 11;
    for (int i = 0; i < numTicks; ++i) {
      const float t = (float)i / (float)(numTicks - 1);
      const float ta = rotaryStartAngle + t * (rotaryEndAngle - rotaryStartAngle);
      const float r0 = rad + 1.5f;
      const float r1 = rad + (i == 0 || i == 5 || i == 10 ? 4.8f : 3.4f);
      const bool lit = (t <= sliderPos + 0.01f);
      g.setColour(lit ? juce::Colour(0xFFE5B976) : juce::Colour(0x668C7D66));
      g.drawLine(cx + std::sin(ta) * r0, cy - std::cos(ta) * r0,
                 cx + std::sin(ta) * r1, cy - std::cos(ta) * r1, 1.0f);
    }

    // Stationary cast drop shadow
    g.setColour(juce::Colour(0xAA050201));
    g.fillEllipse(cx - rad + 0.5f, cy - rad + 2.8f, dia, dia);

    const auto &sprite = getKnobFlutedImage();
    if (sprite.isValid()) {
      const float scale = dia / (float)sprite.getWidth();
      const float sw = (float)sprite.getWidth() * 0.5f;
      const float sh = (float)sprite.getHeight() * 0.5f;
      auto tf = juce::AffineTransform::translation(-sw, -sh)
                    .scaled(scale)
                    .rotated(angle)
                    .translated(cx, cy);
      g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
      g.drawImageTransformed(sprite, tf, false);

      // Stationary overhead studio key-light gradient so lighting never spins
      juce::ColourGradient topLight(juce::Colour(0x28FFF6E0), cx - rad * 0.35f, cy - rad * 0.75f,
                                    juce::Colour(0x30050201), cx + rad * 0.35f, cy + rad * 0.85f, false);
      g.setGradientFill(topLight);
      g.fillEllipse(cx - rad, cy - rad, dia, dia);
      return;
    }

    // Fallback vector knob
    const auto skirt = juce::Rectangle<float>(cx - rad, cy - rad, dia, dia);
    g.setColour(juce::Colour(0xFF28190E));
    g.fillEllipse(skirt);
    g.setColour(juce::Colour(0xFFF6EBD4));
    g.drawLine(cx, cy, cx + std::sin(angle) * rad * 0.85f,
               cy - std::cos(angle) * rad * 0.85f, 2.0f);
  }

  void drawLinearSlider(juce::Graphics &g, int x, int y, int width, int height,
                        float sliderPos, float minSliderPos, float maxSliderPos,
                        juce::Slider::SliderStyle style, juce::Slider &s) override {
    juce::ignoreUnused(minSliderPos, maxSliderPos, s);
    if (style != juce::Slider::LinearHorizontal) {
      BoutiqueLookAndFeel::drawLinearSlider(g, x, y, width, height, sliderPos,
                                            minSliderPos, maxSliderPos, style, s);
      return;
    }

    const float cy = (float)y + (float)height * 0.5f;
    const auto &cap = getSliderCapImage();
    const float th = juce::jlimit(12.0f, 20.0f, (float)height - 2.0f);
    const float tw = cap.isValid()
                         ? juce::jlimit(14.0f, 34.0f, th * ((float)cap.getWidth() / (float)juce::jmax(1, cap.getHeight())))
                         : 14.0f;
    const float tx = juce::jlimit((float)x, (float)(x + width) - tw, sliderPos - tw * 0.5f);
    const auto thumb = juce::Rectangle<float>(tx, cy - th * 0.5f, tw, th);

    g.setColour(juce::Colour(0xAA040201));
    g.fillRoundedRectangle(thumb.translated(1.0f, 2.0f), 2.5f);

    if (cap.isValid()) {
      g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
      g.drawImage(cap, thumb, juce::RectanglePlacement::stretchToFit);
    } else {
      juce::ColourGradient capG(juce::Colour(0xFFC2BDB3), thumb.getX(), thumb.getY(),
                                juce::Colour(0xFF565148), thumb.getX(), thumb.getBottom(), false);
      g.setGradientFill(capG);
      g.fillRoundedRectangle(thumb, 2.0f);
      g.setColour(juce::Colour(0x88FFF6E4));
      g.drawRoundedRectangle(thumb, 2.0f, 0.7f);
    }
  }

  void drawToggleButton(juce::Graphics &g, juce::ToggleButton &b,
                        bool highlighted, bool down) override {
    juce::ignoreUnused(down);
    const auto id = b.getComponentID();
    const auto bounds = b.getLocalBounds().toFloat();
    const bool on = b.getToggleState();

    if (id == "black_rocker") {
      // Cream-ivory backlit SLOW | FAST rocker pair matching the v2 console
      const auto r = bounds.reduced(0.5f);
      const float gap = 4.0f;
      const float halfW = (r.getWidth() - gap) * 0.5f;
      const auto leftHalf = r.withWidth(halfW);
      const auto rightHalf = r.withLeft(leftHalf.getRight() + gap);

      auto paintIvoryTab = [&](juce::Rectangle<float> tab, const juce::String &txt, bool active) {
        g.setColour(juce::Colour(0xAA050302));
        g.fillRoundedRectangle(tab.translated(0.0f, 1.5f), 3.0f);
        auto topC = active ? juce::Colour(0xFFFFF4DC) : juce::Colour(0xFFC9BEA8);
        auto botC = active ? juce::Colour(0xFFE5CFA0) : juce::Colour(0xFF9A8E7A);
        if (highlighted) topC = topC.brighter(0.06f);
        g.setGradientFill(juce::ColourGradient(topC, tab.getX(), tab.getY(),
                                               botC, tab.getX(), tab.getBottom(), false));
        g.fillRoundedRectangle(tab, 3.0f);
        g.setColour(active ? juce::Colour(0xFFDF9238) : juce::Colour(0xFF2B231B));
        g.drawRoundedRectangle(tab.reduced(0.5f), 3.0f, active ? 1.4f : 0.9f);
        g.setColour(active ? juce::Colour(0xFF1D1308) : juce::Colour(0xFF3E352B));
        g.setFont(condensedFont(11.0f, 0.05f));
        g.drawText(txt, tab, juce::Justification::centred, false);
      };
      paintIvoryTab(leftHalf, TR_ID("drawtext:d30e0dec", "SLOW"), !on);
      paintIvoryTab(rightHalf, TR_ID("drawtext:4c2bf52c", "FAST"), on);
      return;
    }

    if (id == "rocker") {
      // Tall vertical 3D cream-ivory Hammond tilting percussion tablet
      const auto r = bounds.reduced(1.5f, 1.0f);
      g.setColour(juce::Colour(0xFF0A0705));
      g.fillRoundedRectangle(r, 3.5f);
      const auto face = r.reduced(1.5f);

      // ON = tilted DOWN (bright top slope, deep recessed bottom lip shadow)
      // OFF = tilted UP (shaded top slope, protruding bright bottom bevel)
      auto topC = on ? juce::Colour(0xFFF6EED9) : juce::Colour(0xFFCEC2AA);
      auto midC = on ? juce::Colour(0xFFE6D9BC) : juce::Colour(0xFFE2D7BE);
      auto botC = on ? juce::Colour(0xFFBCA987) : juce::Colour(0xFFF5ECD6);
      if (highlighted) midC = midC.brighter(0.05f);

      juce::ColourGradient gTab(topC, face.getX(), face.getY(),
                                botC, face.getX(), face.getBottom(), false);
      gTab.addColour(0.52, midC);
      g.setGradientFill(gTab);
      g.fillRoundedRectangle(face, 2.5f);

      if (on) {
        // Tilted down: soft dark recess at bottom + bright top highlight
        g.setColour(juce::Colour(0x88FFFFFF));
        g.drawHorizontalLine((int)std::round(face.getY() + 1.0f), face.getX() + 2.0f, face.getRight() - 2.0f);
        g.setColour(juce::Colour(0x662B1D0E));
        g.fillRoundedRectangle(face.withTop(face.getBottom() - 7.0f), 2.0f);
      } else {
        // Tilted up: shadow at top + bright bottom front bevel lip
        g.setColour(juce::Colour(0x5520160B));
        g.fillRoundedRectangle(face.withHeight(8.0f), 2.0f);
        g.setColour(juce::Colour(0xAAFFFFFF));
        g.drawHorizontalLine((int)std::round(face.getBottom() - 6.0f), face.getX() + 2.0f, face.getRight() - 2.0f);
      }

      g.setColour(juce::Colour(0xFF2B2014));
      g.drawRoundedRectangle(face, 2.5f, 0.9f);

      g.setColour(on ? juce::Colour(0xFF1F150B) : juce::Colour(0xFF3A2E20));
      g.setFont(condensedFont(11.5f, 0.04f));
      g.drawText(b.getButtonText(), face.translated(0.0f, on ? 2.0f : -2.0f).reduced(2.0f),
                 juce::Justification::centred, false);
      return;
    }

    if (id == "bat") {
      // Vintage chrome bat-handle toggle switch + etched text
      const float cy = bounds.getCentreY();
      const float sx = bounds.getX() + 11.0f;
      // Hex mounting bushing
      g.setColour(juce::Colour(0xFF140F0B));
      g.fillEllipse(sx - 6.0f, cy - 6.0f, 12.0f, 12.0f);
      g.setColour(juce::Colour(0xFFA8A399));
      g.fillEllipse(sx - 4.5f, cy - 4.5f, 9.0f, 9.0f);
      g.setColour(juce::Colour(0xFF3E3A34));
      g.fillEllipse(sx - 2.2f, cy - 2.2f, 4.4f, 4.4f);

      // Chrome bat handle leaning up (ON) or down (OFF)
      const float tipY = on ? (cy - 7.5f) : (cy + 7.5f);
      const float tipX = sx + 1.5f;
      g.setColour(juce::Colour(0x99050301));
      g.drawLine(sx + 1.0f, cy + 1.0f, tipX + 1.0f, tipY + 1.0f, 3.2f);
      g.setColour(juce::Colour(0xFFD6D8DA));
      g.drawLine(sx, cy, tipX, tipY, 2.6f);
      g.fillEllipse(tipX - 2.6f, tipY - 2.6f, 5.2f, 5.2f);
      g.setColour(juce::Colours::white.withAlpha(0.75f));
      g.fillEllipse(tipX - 1.3f, tipY - 1.6f, 2.0f, 2.0f);

      g.setColour(on ? juce::Colour(0xFFF3E4C8) : juce::Colour(0xFFCBBBA2));
      g.setFont(condensedFont(11.0f, 0.03f));
      g.drawText(b.getButtonText(),
                 bounds.withTrimmedLeft(21.0f), juce::Justification::centredLeft, false);
      return;
    }

    // Default vintage dark-bronze square checkbox with warm amber check
    const float boxSz = juce::jlimit(10.0f, 13.0f, bounds.getHeight() - 4.0f);
    const auto boxR = juce::Rectangle<float>(bounds.getX() + 2.0f,
                                             bounds.getCentreY() - boxSz * 0.5f,
                                             boxSz, boxSz);
    g.setColour(on ? juce::Colour(0xFF8A3E15) : juce::Colour(0xFF17120E));
    g.fillRoundedRectangle(boxR, 2.0f);
    g.setColour(on ? juce::Colour(0xFFE07D36)
                   : (highlighted ? juce::Colour(0xFF9C8466) : juce::Colour(0xFF635240)));
    g.drawRoundedRectangle(boxR, 2.0f, 1.0f);

    if (on) {
      juce::Path tick;
      tick.startNewSubPath(boxR.getX() + boxSz * 0.22f, boxR.getCentreY() + boxSz * 0.02f);
      tick.lineTo(boxR.getX() + boxSz * 0.44f, boxR.getBottom() - boxSz * 0.22f);
      tick.lineTo(boxR.getRight() - boxSz * 0.20f, boxR.getY() + boxSz * 0.24f);
      g.setColour(juce::Colour(0xFFFFEAD0));
      g.strokePath(tick, juce::PathStrokeType(1.7f, juce::PathStrokeType::curved,
                                              juce::PathStrokeType::rounded));
    }

    g.setColour(on ? juce::Colour(0xFFF4E7CE) : juce::Colour(0xFFC4B59E));
    g.setFont(condensedFont(11.0f, 0.02f));
    g.drawText(b.getButtonText(), bounds.withTrimmedLeft(boxSz + 6.0f),
               juce::Justification::centredLeft, false);
  }
};

// Tactile 7-position rotary Scanner Vibrato/Chorus selector (OFF, V1..C3)
class B3ScannerDial : public juce::Component {
public:
  explicit B3ScannerDial(B3OrganProcessor &processor) : proc(processor) {}
  std::function<void()> onModeChanged;

  void paint(juce::Graphics &g) override {
    const auto b = getLocalBounds().toFloat();
    if (b.isEmpty())
      return;
    const float dia = juce::jmax(20.0f, juce::jmin(b.getWidth(), b.getHeight()) - 2.0f);
    const float cx = b.getCentreX();
    const float cy = b.getCentreY();
    const int mode = juce::jlimit(0, 6, proc.scannerMode.load(std::memory_order_relaxed));

    // Exact angles matching the chassis radial legend:
    // 0=OFF (6 o'clock), 1=V-1 (4 o'clock), 2=V-2 (8 o'clock), 3=V-3 (12 o'clock),
    // 4=C-1 (6 o'clock), 5=C-2 (10 o'clock), 6=C-3 (2 o'clock).
    // Note: b3_vc_dial_png's baked pointer points to ~10:30 (-0.95 rad).
    static constexpr float kModeAngles[7] = {
        3.1416f,  // 0: OFF (bottom)
        2.0944f,  // 1: V-1 (4 o'clock)
       -2.0944f,  // 2: V-2 (8 o'clock)
        0.0f,     // 3: V-3 (12 o'clock)
        3.1416f,  // 4: C-1 (6 o'clock)
       -1.0472f,  // 5: C-2 (10 o'clock)
        1.0472f,  // 6: C-3 (2 o'clock)
    };
    const float targetA = kModeAngles[mode];
    const float spriteBaseA = 0.0f;

    g.setColour(juce::Colour(0xAA050201));
    g.fillEllipse(cx - dia * 0.5f + 1.0f, cy - dia * 0.5f + 3.0f, dia, dia);

    const auto &sprite = getVcDialImage();
    if (sprite.isValid()) {
      const float scale = dia / (float)sprite.getWidth();
      const float sw = (float)sprite.getWidth() * 0.5f;
      const float sh = (float)sprite.getHeight() * 0.5f;
      auto tf = juce::AffineTransform::translation(-sw, -sh)
                    .scaled(scale)
                    .rotated(targetA - spriteBaseA)
                    .translated(cx, cy);
      g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
      g.drawImageTransformed(sprite, tf, false);
    } else {
      g.setColour(juce::Colour(0xFF14110E));
      g.fillEllipse(cx - dia * 0.5f, cy - dia * 0.5f, dia, dia);
      g.setColour(juce::Colour(0xFFF3E4C9));
      g.drawLine(cx, cy, cx + std::sin(targetA) * dia * 0.44f,
                 cy - std::cos(targetA) * dia * 0.44f, 2.2f);
    }

    // Subtle amber active dot around the rim at the selected detent
    const float rimR = dia * 0.46f;
    const float dx = cx + std::sin(targetA) * rimR;
    const float dy = cy - std::cos(targetA) * rimR;
    g.setColour(mode == 0 ? juce::Colour(0xAA9A8F7E) : juce::Colour(0xFFFFB247));
    g.fillEllipse(dx - 2.5f, dy - 2.5f, 5.0f, 5.0f);
  }

  void mouseDown(const juce::MouseEvent &e) override {
    dragStartX = e.position.x;
    dragStartMode = proc.scannerMode.load(std::memory_order_relaxed);
  }

  void mouseDrag(const juce::MouseEvent &e) override {
    const int delta = (int)std::lround((e.position.x - dragStartX) / 14.0f);
    const int next = juce::jlimit(0, 6, dragStartMode + delta);
    if (next != proc.scannerMode.load(std::memory_order_relaxed)) {
      proc.setScannerMode(next);
      repaint();
      if (onModeChanged)
        onModeChanged();
    }
  }

  void mouseUp(const juce::MouseEvent &e) override {
    if (e.getDistanceFromDragStart() < 4) {
      const int cur = proc.scannerMode.load(std::memory_order_relaxed);
      const int next = (cur + 1) % 7;
      proc.setScannerMode(next);
      repaint();
      if (onModeChanged)
        onModeChanged();
    }
  }

  void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &w) override {
    const int step = w.deltaY > 0.0f ? 1 : -1;
    const int next = juce::jlimit(0, 6, proc.scannerMode.load(std::memory_order_relaxed) + step);
    proc.setScannerMode(next);
    repaint();
    if (onModeChanged)
      onModeChanged();
  }

private:
  B3OrganProcessor &proc;
  float dragStartX = 0.0f;
  int dragStartMode = 4;
};

// Custom-drawn tactile pull-down Hammond B3 drawbars:
// 0 = pushed in at top, 8 = pulled down toward player.
// Supports vertical detent drag (Shift = fine continuous), horizontal smear
// across all 9 drawbars, mouse wheel stepping, and double-click reset to 0.
class HammondDrawbarStrip : public juce::Component {
public:
  explicit HammondDrawbarStrip(B3OrganProcessor &processor) : proc(processor) {
    setRepaintsOnMouseActivity(true);
  }

  std::function<void()> onAnyChanged;
  std::function<void(int)> onRightClickDrawbar;
  bool isUserDragging() const noexcept { return activeCol >= 0; }

  void paint(juce::Graphics &g) override {
    const auto bounds = getLocalBounds().toFloat();
    if (bounds.isEmpty())
      return;

    static const juce::Colour kBarColors[9] = {
        juce::Colour(0xFF834420), // 0: 16' Brown
        juce::Colour(0xFF834420), // 1: 5 1/3' Brown
        juce::Colour(0xFFF0E6D2), // 2: 8' Ivory White
        juce::Colour(0xFFF0E6D2), // 3: 4' Ivory White
        juce::Colour(0xFF211F1E), // 4: 2 2/3' Ebony Black
        juce::Colour(0xFFF0E6D2), // 5: 2' Ivory White
        juce::Colour(0xFF211F1E), // 6: 1 3/5' Ebony Black
        juce::Colour(0xFF211F1E), // 7: 1 1/3' Ebony Black
        juce::Colour(0xFFF0E6D2)  // 8: 1' Ivory White
    };

    const bool percCancelActive = proc.percOn.load(std::memory_order_relaxed);
    const float colW = bounds.getWidth() / 9.0f;

    for (int i = 0; i < 9; ++i) {
      const auto col = juce::Rectangle<float>(
          bounds.getX() + (float)i * colW, bounds.getY(), colW, bounds.getHeight());
      const auto well = trackRectForCol(col);
      const float cx = well.getCentreX();
      const float capH = 24.0f;
      const float travel = juce::jmax(10.0f, well.getHeight() - capH);

      // Drawbar pull value (0 = pushed in at top, 8 = pulled out at bottom)
      const float val = proc.getDrawbar(i);
      const int q = juce::jlimit(0, 8, (int)std::lround(val * 8.0f));
      const bool dimmedPerc = (i == 8 && percCancelActive);

      const float capW = juce::jlimit(26.0f, 44.0f, colW * 0.56f);
      const float shankW = juce::jlimit(12.0f, 20.0f, capW * 0.48f);
      const float capY = well.getY() + val * travel;
      const float slotTop = well.getY() - 2.0f;

      // Authentic sliding brushed-steel Hammond drawbar shank emerging from
      // the top slot with engraved 1..8 numbers moving WITH the drawbar.
      if (capY > slotTop + 1.0f) {
        const auto shankR = juce::Rectangle<float>(
            cx - shankW * 0.5f, slotTop, shankW, capY - slotTop + 2.0f);

        // Cast shadow onto the dark recessed bakelite bed.
        g.setColour(juce::Colours::black.withAlpha(0.62f));
        g.fillRect(shankR.translated(2.0f, 1.5f));

        // Brushed steel metallic gradient across the shank width.
        juce::ColourGradient steelG(juce::Colour(0xFF7B7872), shankR.getX(), shankR.getY(),
                                    juce::Colour(0xFF4F4C47), shankR.getRight(), shankR.getY(), false);
        steelG.addColour(0.28, juce::Colour(0xFFC8C3B8));
        steelG.addColour(0.55, juce::Colour(0xFFA7A298));
        g.setGradientFill(steelG);
        g.fillRect(shankR);

        g.setColour(juce::Colour(0x66FFFFFF));
        g.drawVerticalLine((int)std::round(shankR.getX() + 1.0f), shankR.getY(), shankR.getBottom());
        g.setColour(juce::Colour(0x8814100C));
        g.drawRect(shankR, 0.8f);

        // Engraved 1..8 step ticks & numbers moving with the pulled bar
        // (step 8 sits closest to the cap, step 1 emerges last near the top).
        const float stepPx = travel / 8.0f;
        g.setFont(BoutiqueLookAndFeel::monoFont(8.2f, true));
        for (int step = 1; step <= 8; ++step) {
          const float numY = capY - ((float)(9 - step) - 0.5f) * stepPx;
          if (numY < slotTop + 4.0f || numY > capY - 4.0f)
            continue;
          g.setColour(juce::Colour(0x55221B14));
          g.drawHorizontalLine((int)std::round(numY - stepPx * 0.45f),
                               shankR.getX() + 2.0f, shankR.getRight() - 2.0f);
          g.setColour(juce::Colour(0xDD1A1510));
          g.drawText(juce::String(step),
                     juce::Rectangle<float>(shankR.getX(), numY - 5.0f, shankR.getWidth(), 10.0f),
                     juce::Justification::centred, false);
        }
      }

      // Sculpted 3D Contoured Hammond Drawbar Cap (Brown / Ivory / Ebony)
      const auto capR = juce::Rectangle<float>(cx - capW * 0.5f, capY, capW, capH);
      juce::Colour baseCol = kBarColors[i];
      if (dimmedPerc)
        baseCol = baseCol.withMultipliedSaturation(0.55f).withAlpha(0.65f);
      if (i == activeCol || i == hoverCol)
        baseCol = baseCol.brighter(i == 4 || i == 6 || i == 7 ? 0.16f : 0.06f);

      g.setColour(juce::Colours::black.withAlpha(0.70f));
      g.fillRoundedRectangle(capR.translated(0.0f, 3.2f), 3.0f);

      juce::ColourGradient capGrad(baseCol.brighter(0.18f), capR.getX(), capR.getY(),
                                   baseCol.darker(0.36f), capR.getX(), capR.getBottom(), false);
      capGrad.addColour(0.35, baseCol.brighter(0.04f));
      capGrad.addColour(0.78, baseCol.darker(0.18f));
      g.setGradientFill(capGrad);
      g.fillRoundedRectangle(capR, 3.0f);

      const bool isLightCap = (i == 2 || i == 3 || i == 5 || i == 8);
      // Top bevel highlight + contoured thumb-lip ridge
      g.setColour(isLightCap ? juce::Colour(0x99FFFFFF) : juce::Colour(0x3CFFF1D8));
      g.drawLine(capR.getX() + 3.0f, capR.getY() + 1.2f,
                 capR.getRight() - 3.0f, capR.getY() + 1.2f, 1.0f);
      g.setColour(isLightCap ? juce::Colour(0x32000000) : juce::Colour(0x28FFFFFF));
      g.drawLine(capR.getX() + 3.5f, capR.getBottom() - 5.0f,
                 capR.getRight() - 3.5f, capR.getBottom() - 5.0f, 1.1f);
      g.setColour(isLightCap ? juce::Colour(0x553A2A18) : juce::Colour(0x40FFF1D8));
      g.drawRoundedRectangle(capR, 3.0f, 0.9f);

      // Step number stamped cleanly on cap
      g.setColour(isLightCap ? juce::Colour(0xFF1F170F) : juce::Colour(0xFFF3ECDC));
      g.setFont(BoutiqueLookAndFeel::monoFont(10.5f, true));
      g.drawText(juce::String(q), capR.withTrimmedBottom(2.0f), juce::Justification::centred, false);

      // Subtle PERC cancel indicator at bottom of tray
      if (dimmedPerc) {
        auto botArea = juce::Rectangle<float>(col.getX() + 6.0f,
                                              bounds.getBottom() - 18.0f,
                                              col.getWidth() - 12.0f, 14.0f);
        g.setColour(juce::Colour(0x99352110));
        g.fillRoundedRectangle(botArea, 2.5f);
        g.setColour(juce::Colour(0xFFE0974A));
        g.setFont(BoutiqueLookAndFeel::monoFont(8.2f, true));
        g.drawText(TR_ID("drawtext:7cdc15f5", "PERC"), botArea, juce::Justification::centred, false);
      }
    }
  }

  void drawBackdrop(juce::Graphics &g, juce::Rectangle<float> bounds) const {
    static constexpr const char *kFootages[9] = {
        "16'", "5 1/3'", "8'", "4'", "2 2/3'", "2'", "1 3/5'", "1 1/3'", "1'"};
    static constexpr const char *kHarmonicNames[9] = {
        "SUB", "5TH", "FUND", "OCT", "12TH", "15TH", "17TH", "19TH", "22ND"};

    // Recessed matte-black Hammond drawbar bed (authentic B3 console tray)
    juce::ColourGradient trayG(juce::Colour(0xFF100E0D), bounds.getX(), bounds.getY(),
                               juce::Colour(0xFF1B1714), bounds.getX(), bounds.getBottom(), false);
    g.setGradientFill(trayG);
    g.fillRoundedRectangle(bounds, 4.0f);

    // Top brushed dark-bronze header bezel strip for footages
    const auto topRail = bounds.withHeight(28.0f);
    juce::ColourGradient railG(juce::Colour(0xFF2B231C), topRail.getX(), topRail.getY(),
                               juce::Colour(0xFF17120E), topRail.getX(), topRail.getBottom(), false);
    g.setGradientFill(railG);
    g.fillRoundedRectangle(topRail, 4.0f);
    g.setColour(juce::Colour(0x887C6449));
    g.drawLine(topRail.getX(), topRail.getBottom(), topRail.getRight(), topRail.getBottom(), 1.2f);
    g.setColour(juce::Colour(0xCC040201));
    g.drawLine(topRail.getX(), topRail.getBottom() + 1.5f, topRail.getRight(), topRail.getBottom() + 1.5f, 3.0f);

    const float colW = bounds.getWidth() / 9.0f;
    for (int i = 0; i < 9; ++i) {
      const auto col = juce::Rectangle<float>(
          bounds.getX() + (float)i * colW, bounds.getY(), colW, bounds.getHeight());
      const auto well = trackRectForCol(col);
      const float cx = well.getCentreX();

      // Top footage & harmonic subtitle
      auto topArea = juce::Rectangle<float>(col.getX(), col.getY() + 2.0f, col.getWidth(), 24.0f);
      g.setColour(juce::Colour(0xFFF0DFBF));
      g.setFont(BoutiqueLookAndFeel::condensedFont(12.5f, 0.03f));
      g.drawText(kFootages[i], topArea.removeFromTop(13.5f), juce::Justification::centred, false);

      g.setColour(juce::Colour(0xFFB39C7B));
      g.setFont(BoutiqueLookAndFeel::monoFont(8.0f, false));
      g.drawText(kHarmonicNames[i], topArea, juce::Justification::centred, false);

      // Subtle vertical separator groove between drawbar bays
      if (i > 0) {
        g.setColour(juce::Colour(0x28FFFFFF));
        g.drawVerticalLine((int)std::round(col.getX()), topRail.getBottom() + 2.0f, bounds.getBottom() - 4.0f);
      }

      // Dark recessed emergence slot at the top of the drawbar bed
      const float slotW = juce::jlimit(16.0f, 24.0f, colW * 0.30f);
      const auto emergenceSlot = juce::Rectangle<float>(
          cx - slotW * 0.5f, well.getY() - 3.0f, slotW, 6.0f);
      g.setColour(juce::Colour(0xFF040302));
      g.fillRoundedRectangle(emergenceSlot, 1.5f);
      g.setColour(juce::Colour(0x448E7A62));
      g.drawRoundedRectangle(emergenceSlot, 1.5f, 0.7f);

      // Faint guide channel down the dark bed
      const auto channelR = juce::Rectangle<float>(
          cx - slotW * 0.38f, well.getY() + 3.0f, slotW * 0.76f, well.getHeight() - 4.0f);
      g.setColour(juce::Colour(0xFF090807));
      g.fillRoundedRectangle(channelR, 1.5f);
    }

    g.setColour(juce::Colour(0x777E613E));
    g.drawRoundedRectangle(bounds.reduced(0.5f), 4.0f, 1.1f);
  }

  void mouseMove(const juce::MouseEvent &e) override {
    const int c = colFromX(e.position.x);
    if (c != hoverCol) {
      hoverCol = c;
      repaint();
    }
  }

  void mouseExit(const juce::MouseEvent &) override {
    if (hoverCol >= 0) {
      hoverCol = -1;
      repaint();
    }
  }

  void mouseDown(const juce::MouseEvent &e) override {
    const int col = colFromX(e.position.x);
    if (e.mods.isPopupMenu()) {
      if (col >= 0 && col < 9 && onRightClickDrawbar)
        onRightClickDrawbar(col);
      return;
    }
    activeCol = col;
    applyDragAt(e.position, e.mods.isShiftDown());
  }

  void mouseDrag(const juce::MouseEvent &e) override {
    const int col = colFromX(e.position.x);
    if (col >= 0)
      activeCol = col;
    applyDragAt(e.position, e.mods.isShiftDown());
  }

  void mouseUp(const juce::MouseEvent &) override {
    activeCol = -1;
    repaint();
  }

  void mouseDoubleClick(const juce::MouseEvent &e) override {
    const int col = colFromX(e.position.x);
    if (col < 0 || col >= 9)
      return;
    proc.setDrawbar(col, 0.0f);
    if (onAnyChanged)
      onAnyChanged();
    repaint();
  }

  void mouseWheelMove(const juce::MouseEvent &e,
                      const juce::MouseWheelDetails &wheel) override {
    const int col = colFromX(e.position.x);
    if (col < 0 || col >= 9)
      return;
    const int deltaSteps = wheel.deltaY > 0.0f ? -1 : (wheel.deltaY < 0.0f ? 1 : 0);
    if (deltaSteps == 0)
      return;
    const int cur = juce::jlimit(0, 8, (int)std::lround(proc.getDrawbar(col) * 8.0f));
    const int next = juce::jlimit(0, 8, cur + deltaSteps);
    proc.setDrawbar(col, (float)next / 8.0f);
    if (onAnyChanged)
      onAnyChanged();
    repaint();
  }

private:
  B3OrganProcessor &proc;
  int activeCol = -1;
  int hoverCol = -1;
  juce::Image cachedBackdrop;

  juce::Rectangle<float> trackRectForCol(juce::Rectangle<float> col) const {
    return juce::Rectangle<float>(col.getX(), col.getY() + 2.0f,
                                  col.getWidth(),
                                  juce::jmax(30.0f, col.getHeight() - 6.0f));
  }

  int colFromX(float x) const {
    const float w = (float)getWidth();
    if (w <= 0.0f)
      return -1;
    return juce::jlimit(0, 8, (int)(x / (w / 9.0f)));
  }

  void applyDragAt(juce::Point<float> p, bool fineContinuous) {
    if (activeCol < 0 || activeCol >= 9)
      return;
    const auto well = trackRectForCol(getLocalBounds().toFloat());
    constexpr float kCapH = 26.0f;
    const float travel = juce::jmax(10.0f, well.getHeight() - kCapH);
    const float rel = (p.y - (well.getY() + kCapH * 0.5f)) / travel;
    float norm = juce::jlimit(0.0f, 1.0f, rel);
    if (!fineContinuous)
      norm = std::round(norm * 8.0f) / 8.0f;
    proc.setDrawbar(activeCol, norm);
    if (onAnyChanged)
      onAnyChanged();
    repaint();
  }

  JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(HammondDrawbarStrip)
};

// Animated Leslie Half-Moon Switch (SLOW / STOP / FAST) mounted on the left
// walnut cheek block, with a smoothly swinging chrome bat lever.
class LeslieHalfMoonSwitch : public juce::Component {
public:
  explicit LeslieHalfMoonSwitch(B3OrganProcessor &processor) : proc(processor) {
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
    const int m = proc.leslieMode.load(std::memory_order_relaxed);
    animPos = modeToPos(m);
  }

  std::function<void(int)> onModeChanged;

  void tick() {
    const int m = proc.leslieMode.load(std::memory_order_relaxed);
    const float target = modeToPos(m);
    if (std::abs(animPos - target) > 0.004f) {
      animPos += (target - animPos) * 0.28f;
      if (std::abs(animPos - target) <= 0.004f)
        animPos = target;
      repaint();
    } else if (m != lastPaintedMode) {
      lastPaintedMode = m;
      repaint();
    }
  }

  void paint(juce::Graphics &g) override {
    const auto b = getLocalBounds().toFloat();
    if (b.isEmpty())
      return;

    const int mode = proc.leslieMode.load(std::memory_order_relaxed);
    lastPaintedMode = mode;

    // Chassis plate already paints the curved bakelite half-moon housing +
    // engraved "LESLIE / SLOW · STOP · FAST"; we animate the 3D chrome bat
    // lever + subtle active status glow cleanly on top.
    const float cx = b.getCentreX();
    const float pivotY = b.getY() + b.getHeight() * 0.48f;

    // Smoothly animated chrome bat lever: animPos in [-1 (SLOW), 0 (STOP), +1 (FAST)]
    const float angle = animPos * 0.56f;
    const float len = juce::jmin(b.getHeight() * 0.30f, 34.0f);
    const float tipX = cx + std::sin(angle) * len;
    const float tipY = pivotY + std::cos(angle) * len;

    // Lever drop shadow
    g.setColour(juce::Colours::black.withAlpha(0.72f));
    g.drawLine(cx + 1.5f, pivotY + 2.0f, tipX + 2.5f, tipY + 3.0f, 7.5f);

    // Chrome lever shaft
    juce::ColourGradient chrome(juce::Colour(0xFFF6F2EA), cx - 4.0f, pivotY,
                                juce::Colour(0xFF6B665E), tipX + 4.0f, tipY, false);
    g.setGradientFill(chrome);
    g.drawLine(cx, pivotY, tipX, tipY, 6.8f);

    // Glossy chrome bat tip
    juce::ColourGradient tipG(juce::Colour(0xFFFFFEF8), tipX - 2.5f, tipY - 2.5f,
                              juce::Colour(0xFF777066), tipX + 4.5f, tipY + 4.5f, true);
    g.setGradientFill(tipG);
    g.fillEllipse(tipX - 6.5f, tipY - 6.5f, 13.0f, 13.0f);
    g.setColour(juce::Colour(0xCCFFFFFF));
    g.fillEllipse(tipX - 3.2f, tipY - 3.4f, 3.5f, 2.5f);

    // Center pivot collar
    g.setColour(juce::Colour(0xFF282420));
    g.fillEllipse(cx - 5.5f, pivotY - 5.5f, 11.0f, 11.0f);
    g.setColour(juce::Colour(0x99D8D0C0));
    g.drawEllipse(cx - 5.5f, pivotY - 5.5f, 11.0f, 11.0f, 1.0f);

    // Subtle glowing indicator dot above the active position (SLOW / STOP / FAST)
    const float dotY = b.getBottom() - 22.0f;
    const float dotX = (mode == 2) ? (b.getX() + b.getWidth() * 0.78f)
                     : (mode == 1) ? cx
                                   : (b.getX() + b.getWidth() * 0.22f);
    const juce::Colour dotC = (mode == 2) ? juce::Colour(0xFFFFAA3B)
                            : (mode == 1) ? juce::Colour(0xFFB8B0A0)
                                          : juce::Colour(0xFF7FC87A);
    g.setColour(dotC.withAlpha(0.35f));
    g.fillEllipse(dotX - 6.0f, dotY - 6.0f, 12.0f, 12.0f);
    g.setColour(dotC);
    g.fillEllipse(dotX - 2.2f, dotY - 2.2f, 4.4f, 4.4f);
  }

  void mouseDown(const juce::MouseEvent &e) override {
    const float relX = e.position.x / juce::jmax(1.0f, (float)getWidth());
    int nextMode = 0;
    if (relX < 0.34f)
      nextMode = 0; // SLOW
    else if (relX < 0.66f)
      nextMode = 1; // STOP
    else
      nextMode = 2; // FAST

    proc.setLeslieMode(nextMode);
    if (onModeChanged)
      onModeChanged(nextMode);
    repaint();
  }

private:
  static float modeToPos(int mode) noexcept {
    if (mode == 2) return 1.0f;
    if (mode == 1) return 0.0f;
    return -1.0f;
  }

  B3OrganProcessor &proc;
  float animPos = -1.0f;
  int lastPaintedMode = -1;

  JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(LeslieHalfMoonSwitch)
};

// Realistic 61-key Hammond B3 Waterfall Manual (C2..C7, MIDI 36..96) with
// authentic long ivory waterfall keys, crimson felt strip, beveled ebony
// sharps, live MIDI key depression, and clickable/glissando mouse playability.
class HammondWaterfallManual : public juce::Component {
public:
  static constexpr int kFirstNote = 36; // C2
  static constexpr int kLastNote = 84;  // C6 (49 chunky realistic waterfall keys)
  static constexpr int kNumWhiteKeys = 29;

  explicit HammondWaterfallManual(B3OrganProcessor &processor) : proc(processor) {
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
  }

  ~HammondWaterfallManual() override { releaseMouseNote(); }

  void tick() {
    uint64_t sig = 0;
    const int octShift = proc.octaveUp.load(std::memory_order_relaxed) ? 12 : 0;
    for (int n = kFirstNote; n <= kLastNote; ++n) {
      if (proc.isNoteActiveForUi(n + octShift) || proc.isNoteActiveForUi(n))
        sig ^= (uint64_t(1) << ((n - kFirstNote) & 63));
    }
    if (sig != lastNoteSig) {
      lastNoteSig = sig;
      repaint();
    }
  }

  void paint(juce::Graphics &g) override {
    const auto bounds = getLocalBounds().toFloat();
    if (bounds.isEmpty())
      return;

    const auto keybed = bounds;

    // Dark recess behind keys
    g.setColour(juce::Colour(0xFF0A0807));
    g.fillRoundedRectangle(keybed, 2.0f);

    // Classic Hammond crimson felt keybed strip across top edge of keys
    const float feltH = 5.5f;
    const auto feltR = keybed.withHeight(feltH).reduced(2.0f, 1.0f);
    juce::ColourGradient feltG(juce::Colour(0xFF7B1A1E), feltR.getX(), feltR.getY(),
                               juce::Colour(0xFF3E0A0C), feltR.getX(), feltR.getBottom(), false);
    g.setGradientFill(feltG);
    g.fillRect(feltR);

    const auto keysArea = keybed.withTrimmedTop(feltH).reduced(2.0f, 2.0f);
    const float whiteW = keysArea.getWidth() / (float)kNumWhiteKeys;
    const float whiteH = keysArea.getHeight();
    const float skirtH = juce::jlimit(6.0f, 10.0f, whiteH * 0.085f);

    const int octShift = proc.octaveUp.load(std::memory_order_relaxed) ? 12 : 0;
    auto isHeld = [&](int midiNote) {
      return midiNote == mouseHeldNote ||
             proc.isNoteActiveForUi(midiNote + octShift) ||
             proc.isNoteActiveForUi(midiNote);
    };

    // 1. Paint all 36 ivory waterfall white keys
    int whiteIdx = 0;
    for (int n = kFirstNote; n <= kLastNote; ++n) {
      if (isBlackKey(n))
        continue;
      const bool down = isHeld(n);
      const float kx = keysArea.getX() + (float)whiteIdx * whiteW;
      const auto kr = juce::Rectangle<float>(kx + 0.5f, keysArea.getY(),
                                             whiteW - 1.0f, whiteH);

      const float curSkirt = down ? skirtH * 0.55f : skirtH;
      const auto topFace = kr.withTrimmedBottom(curSkirt);
      const auto frontSkirt = kr.withTop(topFace.getBottom());

      // Aged warm Hammond ivory gradient
      juce::ColourGradient ivory(
          down ? juce::Colour(0xFFD5C8A8) : juce::Colour(0xFFE7DEC6),
          topFace.getX(), topFace.getY(),
          down ? juce::Colour(0xFFE4D6B6) : juce::Colour(0xFFF6EFE0),
          topFace.getX(), topFace.getBottom(), false);
      if (down)
        ivory.addColour(0.18, juce::Colour(0xFFC9BA97));
      else
        ivory.addColour(0.12, juce::Colour(0xFFF3ECDA));
      g.setGradientFill(ivory);
      g.fillRect(topFace);

      // Subtle amber highlight tint when actively played
      if (down) {
        g.setColour(juce::Colour(0x28E09A3E));
        g.fillRect(topFace);
      }

      // Waterfall vertical front apron (characteristic Hammond squared front)
      juce::ColourGradient skirtG(
          down ? juce::Colour(0xFFA99B7F) : juce::Colour(0xFFD5C8AE),
          frontSkirt.getX(), frontSkirt.getY(),
          down ? juce::Colour(0xFF7D715B) : juce::Colour(0xFFB1A38A),
          frontSkirt.getX(), frontSkirt.getBottom(), false);
      g.setGradientFill(skirtG);
      g.fillRect(frontSkirt);

      // Subtle bevel ridge between key top and waterfall front
      g.setColour(down ? juce::Colour(0x44000000) : juce::Colour(0x88FFFFFF));
      g.drawHorizontalLine((int)std::round(topFace.getBottom()), kr.getX(), kr.getRight());

      // Top felt-strip cast shadow
      juce::ColourGradient topSh(juce::Colour(0x66000000), kr.getX(), kr.getY(),
                                 juce::Colours::transparentBlack, kr.getX(), kr.getY() + 7.0f, false);
      g.setGradientFill(topSh);
      g.fillRect(kr.withHeight(7.0f));

      // Inter-key shadow line
      g.setColour(juce::Colour(0xCC16120E));
      g.drawVerticalLine((int)std::round(kr.getRight()), kr.getY(), kr.getBottom());

      ++whiteIdx;
    }

    // 2. Paint ebony black keys with authentic Hammond proportions & offsets
    const float blackW = whiteW * 0.60f;
    const float blackH = whiteH * 0.61f;
    for (int n = kFirstNote; n <= kLastNote; ++n) {
      if (!isBlackKey(n))
        continue;
      const bool down = isHeld(n);
      const auto br = blackKeyRect(n, keysArea, whiteW, blackW, blackH);

      // Cast shadow onto adjacent white key
      g.setColour(juce::Colours::black.withAlpha(down ? 0.30f : 0.48f));
      g.fillRoundedRectangle(br.translated(down ? 1.5f : 2.8f, down ? 1.5f : 3.0f), 2.0f);

      // Ebony key body
      const auto body = down ? br.translated(0.0f, 1.5f) : br;
      juce::ColourGradient ebG(
          down ? juce::Colour(0xFF282522) : juce::Colour(0xFF332F2B),
          body.getX(), body.getY(),
          juce::Colour(0xFF0E0C0B), body.getX(), body.getBottom(), false);
      g.setGradientFill(ebG);
      g.fillRoundedRectangle(body, 2.0f);

      // Chamfered top playing surface of black key
      const auto topFacet = body.reduced(2.0f, 0.0f).withTrimmedBottom(down ? 6.0f : 9.0f);
      juce::ColourGradient facetG(
          down ? juce::Colour(0xFF3B352E) : juce::Colour(0xFF23201D),
          topFacet.getX(), topFacet.getY(),
          down ? juce::Colour(0xFF4D4234) : juce::Colour(0xFF3A3530),
          topFacet.getX(), topFacet.getBottom(), false);
      g.setGradientFill(facetG);
      g.fillRect(topFacet);

      // Specular lip highlight at front edge of black key
      g.setColour(down ? juce::Colour(0x66E5A44D) : juce::Colour(0x40FFFFFF));
      g.drawHorizontalLine((int)std::round(topFacet.getBottom()),
                           topFacet.getX() + 1.0f, topFacet.getRight() - 1.0f);
      g.setColour(juce::Colour(0xFF060504));
      g.drawRoundedRectangle(body, 2.0f, 0.9f);
    }

    // Subtle outer border around keybed
    g.setColour(juce::Colour(0x557A5C3B));
    g.drawRoundedRectangle(keybed.reduced(0.5f), 3.0f, 1.0f);
  }

  void mouseDown(const juce::MouseEvent &e) override { playNoteAt(e.position); }
  void mouseDrag(const juce::MouseEvent &e) override { playNoteAt(e.position); }
  void mouseUp(const juce::MouseEvent &) override { releaseMouseNote(); }

private:
  static bool isBlackKey(int midiNote) noexcept {
    const int pc = midiNote % 12;
    return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
  }

  static juce::Rectangle<float> blackKeyRect(int midiNote, juce::Rectangle<float> keysArea,
                                             float whiteW, float blackW, float blackH) {
    // Count white keys strictly below midiNote starting from kFirstNote (C2)
    int wIdx = 0;
    for (int n = kFirstNote; n < midiNote; ++n)
      if (!isBlackKey(n))
        ++wIdx;
    // Slight authentic piano/Hammond asymmetry per pitch class
    const int pc = midiNote % 12;
    float nudge = 0.0f;
    if (pc == 1 || pc == 6) nudge = -0.07f * whiteW;
    else if (pc == 3 || pc == 10) nudge = 0.07f * whiteW;
    const float cx = keysArea.getX() + (float)wIdx * whiteW + nudge;
    return {cx - blackW * 0.5f, keysArea.getY(), blackW, blackH};
  }

  int noteAt(juce::Point<float> pos) const {
    const auto bounds = getLocalBounds().toFloat();
    const auto keysArea = bounds.withTrimmedTop(5.5f).reduced(2.0f, 2.0f);
    if (!keysArea.contains(pos))
      return -1;
    const float whiteW = keysArea.getWidth() / (float)kNumWhiteKeys;
    const float blackW = whiteW * 0.60f;
    const float blackH = keysArea.getHeight() * 0.61f;

    // Hit-test black keys first (they sit on top of white keys)
    for (int n = kFirstNote; n <= kLastNote; ++n) {
      if (isBlackKey(n) && blackKeyRect(n, keysArea, whiteW, blackW, blackH).contains(pos))
        return n;
    }

    const int targetW = juce::jlimit(0, kNumWhiteKeys - 1,
                                     (int)((pos.x - keysArea.getX()) / whiteW));
    int wIdx = 0;
    for (int n = kFirstNote; n <= kLastNote; ++n) {
      if (isBlackKey(n))
        continue;
      if (wIdx == targetW)
        return n;
      ++wIdx;
    }
    return -1;
  }

  void playNoteAt(juce::Point<float> pos) {
    const int n = noteAt(pos);
    if (n == mouseHeldNote)
      return;
    releaseMouseNote();
    if (n >= kFirstNote && n <= kLastNote) {
      mouseHeldNote = n;
      const int octShift = proc.octaveUp.load(std::memory_order_relaxed) ? 12 : 0;
      proc.injectNote(juce::jlimit(0, 127, n - octShift), true, 0.85f);
      repaint();
    }
  }

  void releaseMouseNote() {
    if (mouseHeldNote >= 0) {
      const int octShift = proc.octaveUp.load(std::memory_order_relaxed) ? 12 : 0;
      proc.injectNote(juce::jlimit(0, 127, mouseHeldNote - octShift), false, 0.0f);
      mouseHeldNote = -1;
      repaint();
    }
  }

  B3OrganProcessor &proc;
  int mouseHeldNote = -1;
  uint64_t lastNoteSig = 0;

  JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(HammondWaterfallManual)
};

// Animated dual-rotor Leslie 122 display (Treble Horn + Bass Scoop Drum)
class LeslieRotorDisplay : public juce::Component {
public:
  explicit LeslieRotorDisplay(B3OrganProcessor &processor) : proc(processor) {}
  std::function<void()> onToggleSpeed;

  void paint(juce::Graphics &g) override {
    const auto b = getLocalBounds().toFloat();
    if (b.isEmpty())
      return;

    const bool bypassed = proc.leslieBypass.load(std::memory_order_relaxed);
    const int mode = proc.leslieMode.load(std::memory_order_relaxed);

    // Transparent background: rotors sit inside the chassis's two circular
    // dark portholes (upper horn rotor, lower bass drum rotor).
    const float radius = juce::jmax(13.0f, juce::jmin(b.getWidth() * 0.42f,
                                                      b.getHeight() * 0.22f));
    const float hornCy = b.getY() + b.getHeight() * 0.24f;
    const float drumCy = b.getY() + b.getHeight() * 0.77f;
    const float cx = b.getCentreX();

    drawRotor(g, cx, hornCy, radius, proc.getHornAngle(),
              proc.getHornAngleB(), true, true, bypassed, mode);
    drawRotor(g, cx, drumCy, radius, -proc.getDrumAngle(),
              -proc.getDrumAngleB(), true, false, bypassed, mode);
  }

  void mouseDown(const juce::MouseEvent &) override {
    if (onToggleSpeed)
      onToggleSpeed();
  }

private:
  B3OrganProcessor &proc;

  static void drawRotor(juce::Graphics &g, float cx, float cy, float r,
                        float angle, float angleB, bool dual, bool isHorn,
                        bool bypassed, int mode) {
    const auto ring = juce::Rectangle<float>(cx - r, cy - r, r * 2.0f, r * 2.0f);
    // Deep recessed cylindrical chamber
    g.setColour(juce::Colour(0xFF100C09));
    g.fillEllipse(ring.expanded(1.5f));

    if (isHorn) {
      // Metallic brushed silver-aluminum conical treble horn chamber
      juce::ColourGradient coneG(juce::Colour(0xFFD5D7DA), cx - r * 0.45f, cy - r * 0.55f,
                                 juce::Colour(0xFF42464B), cx + r * 0.65f, cy + r * 0.65f, true);
      coneG.addColour(0.55, juce::Colour(0xFF8C9096));
      g.setGradientFill(coneG);
      g.fillEllipse(ring);
      g.setColour(juce::Colour(0x8835393E));
      g.drawEllipse(ring.reduced(r * 0.16f), 0.9f);
      g.setColour(juce::Colour(0x66FFFFFF));
      g.drawEllipse(ring, 0.9f);
    } else {
      // Warm varnished cherry/walnut wooden lower rotor drum
      juce::ColourGradient woodG(juce::Colour(0xFFA05B2B), cx - r * 0.45f, cy - r * 0.55f,
                                 juce::Colour(0xFF3E1D0A), cx + r * 0.7f, cy + r * 0.7f, true);
      woodG.addColour(0.55, juce::Colour(0xFF753F1B));
      g.setGradientFill(woodG);
      g.fillEllipse(ring);
      g.setColour(juce::Colour(0x66D69D63));
      g.drawEllipse(ring, 1.0f);
    }

    const float cosA = std::cos(angle);
    const float sinA = std::sin(angle);
    const juce::Colour accentCol = bypassed
                                        ? juce::Colour(0xFF6B5D4D)
                                        : (mode == 2 ? juce::Colour(0xFFF07B3A)
                                                     : juce::Colour(0xFFE6A962));

    if (dual && !bypassed) {
      const float cosB = std::cos(angleB);
      const float sinB = std::sin(angleB);
      const float bx = cx + cosB * (r * 0.66f);
      const float by = cy + sinB * (r * 0.66f);
      g.setColour(accentCol.withAlpha(0.32f));
      g.drawLine(cx, cy, bx, by, 1.8f);
      g.fillEllipse(bx - 2.6f, by - 2.6f, 5.2f, 5.2f);
    }

    if (isHorn) {
      // Dual chrome horn bells spinning across metallic dish
      const float hx = cx + cosA * (r * 0.72f);
      const float hy = cy + sinA * (r * 0.72f);
      const float tx = cx - cosA * (r * 0.62f);
      const float ty = cy - sinA * (r * 0.62f);
      g.setColour(juce::Colour(0xCC1E1F22));
      g.drawLine(tx + 0.8f, ty + 1.0f, hx + 0.8f, hy + 1.0f, 3.0f);
      g.setColour(juce::Colour(0xFFE0E2E5));
      g.drawLine(tx, ty, hx, hy, 2.2f);
      g.setColour(accentCol);
      g.fillEllipse(hx - 3.8f, hy - 3.8f, 7.6f, 7.6f);
      g.setColour(juce::Colour(0xFF24272A));
      g.fillEllipse(tx - 2.6f, ty - 2.6f, 5.2f, 5.2f);
    } else {
      // Rotating drum scoop pocket & brass indicator arm
      const float sx = cx + cosA * (r * 0.66f);
      const float sy = cy + sinA * (r * 0.66f);
      g.setColour(juce::Colour(0x55120601));
      g.fillEllipse(ring.reduced(r * 0.24f));
      g.setColour(accentCol);
      g.drawLine(cx, cy, sx, sy, 3.2f);
      g.fillEllipse(sx - 3.2f, sy - 3.2f, 6.4f, 6.4f);
    }

    g.setColour(juce::Colour(0xFFD5B06B));
    g.fillEllipse(cx - 2.4f, cy - 2.4f, 4.8f, 4.8f);
  }

  JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(LeslieRotorDisplay)
};

class B3DrawbarMapDialog : public juce::Component, private juce::Timer {
public:
  B3DrawbarMapDialog(B3OrganProcessor &p, std::function<void()> onChanged)
      : proc(p), onMapsChanged(std::move(onChanged)) {
    static constexpr const char *kNames[9] = {
        "16'", "5 1/3'", "8'", "4'", "2 2/3'", "2'", "1 3/5'", "1 1/3'", "1'"};

    titleLbl.setText(TR_ID("label:caa3bbf4", "HARDWARE DRAWBAR CC MAP"), juce::dontSendNotification);
    titleLbl.setFont(BoutiqueLookAndFeel::condensedFont(14.0f, 0.06f));
    titleLbl.setColour(juce::Label::textColourId, juce::Colour(0xFFE9C37A));
    addAndMakeVisible(titleLbl);

    nameLbl.setText(TR_ID("label:cbca136b", "Map Name:"), juce::dontSendNotification);
    nameLbl.setFont(BoutiqueLookAndFeel::condensedFont(11.5f, 0.03f));
    addAndMakeVisible(nameLbl);

    nameEditor.setTextToShowWhenEmpty("e.g. Keylab 88", juce::Colours::grey);
    addAndMakeVisible(nameEditor);

    learnAllBtn.setButtonText(TR_ID("button:2bcf8408", "LEARN ALL (16' -> 1')"));
    learnAllBtn.setClickingTogglesState(true);
    learnAllBtn.setTooltip(TR_ID("tooltip:31ae21c6", "Move your 9 hardware faders in order from 16' to 1'"));
    learnAllBtn.onClick = [this] {
      if (learnAllBtn.getToggleState()) {
        autoAdvance = true;
        startListening(0);
      } else {
        stopListening();
      }
    };
    addAndMakeVisible(learnAllBtn);

    invertToggle.setButtonText(TR_ID("button:b35ea419", "INV (Pull = 8)"));
    invertToggle.setTooltip(TR_ID("tooltip:99b644ef", "Invert faders for this controller (saved inside map)"));
    addAndMakeVisible(invertToggle);

    for (int i = 0; i < 9; ++i) {
      rowLabels[(size_t)i].setText(kNames[i], juce::dontSendNotification);
      rowLabels[(size_t)i].setFont(BoutiqueLookAndFeel::monoFont(12.0f, true));
      addAndMakeVisible(rowLabels[(size_t)i]);

      ccReadouts[(size_t)i].setJustificationType(juce::Justification::centred);
      ccReadouts[(size_t)i].setFont(BoutiqueLookAndFeel::monoFont(11.5f, false));
      ccReadouts[(size_t)i].setColour(juce::Label::backgroundColourId,
                                      ThemeManager::get(Theme::Role::sunken));
      addAndMakeVisible(ccReadouts[(size_t)i]);

      learnBtns[(size_t)i].setButtonText(TR("LEARN"));
      learnBtns[(size_t)i].onClick = [this, i] {
        autoAdvance = false;
        learnAllBtn.setToggleState(false, juce::dontSendNotification);
        if (listeningIdx == i)
          stopListening();
        else
          startListening(i);
      };
      addAndMakeVisible(learnBtns[(size_t)i]);

      clrBtns[(size_t)i].setButtonText("X");
      clrBtns[(size_t)i].onClick = [this, i] {
        working.ccs[(size_t)i] = -1;
        refreshRows();
      };
      addAndMakeVisible(clrBtns[(size_t)i]);
    }

    saveBtn.setButtonText(TR_ID("button:8761b533", "SAVE & USE"));
    Fanfare::setButtonRole(saveBtn, Fanfare::ButtonRole::Primary);
    saveBtn.onClick = [this] {
      working.name = nameEditor.getText().trim();
      if (working.name.isEmpty())
        working.name = "Custom Map";
      working.invert = invertToggle.getToggleState();
      if (proc.saveOrUpdateCustomCcMap(working)) {
        if (onMapsChanged)
          onMapsChanged();
        if (auto *box = findParentComponentOfClass<juce::CallOutBox>())
          box->dismiss();
      }
    };
    addAndMakeVisible(saveBtn);

    delBtn.setButtonText("DELETE");
    delBtn.onClick = [this] {
      const auto n = nameEditor.getText().trim();
      if (n.isNotEmpty() && proc.deleteCustomCcMap(n)) {
        if (onMapsChanged)
          onMapsChanged();
        if (auto *box = findParentComponentOfClass<juce::CallOutBox>())
          box->dismiss();
      }
    };
    addAndMakeVisible(delBtn);

    // Preload active custom map if selected
    if (proc.ccProfile.load() == B3OrganProcessor::CcCustom &&
        proc.getCustomCcMapName().isNotEmpty()) {
      for (const auto &m : proc.getCustomCcMaps()) {
        if (m.name.equalsIgnoreCase(proc.getCustomCcMapName())) {
          working = m;
          break;
        }
      }
    } else {
      working.invert = proc.invertDrawbars.load();
    }
    nameEditor.setText(working.name, juce::dontSendNotification);
    invertToggle.setToggleState(working.invert, juce::dontSendNotification);
    delBtn.setEnabled(working.name.isNotEmpty());
    refreshRows();

    lastSeq = proc.getLastCcSeq();
    startTimerHz(25);
    setSize(340, 386);
  }

  ~B3DrawbarMapDialog() override { stopTimer(); }

  void paint(juce::Graphics &g) override {
    g.fillAll(juce::Colour(0xFF1E140E));
  }

  void resized() override {
    auto r = getLocalBounds().reduced(10);
    titleLbl.setBounds(r.removeFromTop(22));
    r.removeFromTop(6);

    auto nameRow = r.removeFromTop(24);
    nameLbl.setBounds(nameRow.removeFromLeft(72));
    nameEditor.setBounds(nameRow);
    r.removeFromTop(6);

    auto topCtrl = r.removeFromTop(24);
    learnAllBtn.setBounds(topCtrl.removeFromLeft(175));
    topCtrl.removeFromLeft(8);
    invertToggle.setBounds(topCtrl);
    r.removeFromTop(8);

    for (int i = 0; i < 9; ++i) {
      auto row = r.removeFromTop(24);
      rowLabels[(size_t)i].setBounds(row.removeFromLeft(56));
      ccReadouts[(size_t)i].setBounds(row.removeFromLeft(88).reduced(2, 1));
      row.removeFromLeft(6);
      clrBtns[(size_t)i].setBounds(row.removeFromRight(28).reduced(1, 1));
      learnBtns[(size_t)i].setBounds(row.reduced(2, 1));
      r.removeFromTop(3);
    }

    r.removeFromTop(6);
    auto bot = r.removeFromTop(26);
    delBtn.setBounds(bot.removeFromLeft(80));
    saveBtn.setBounds(bot.removeFromRight(110));
  }

private:
  void startListening(int idx) {
    listeningIdx = idx;
    lastSeq = proc.getLastCcSeq();
    lastAutoCc = -1;
    lastAutoCaptureMs = 0;
    refreshRows();
  }

  void stopListening() {
    listeningIdx = -1;
    autoAdvance = false;
    learnAllBtn.setToggleState(false, juce::dontSendNotification);
    refreshRows();
  }

  void refreshRows() {
    for (int i = 0; i < 9; ++i) {
      const int cc = working.ccs[(size_t)i];
      ccReadouts[(size_t)i].setText(
          cc >= 0 ? ("CC " + juce::String(cc)) : "--",
          juce::dontSendNotification);
      const bool active = (listeningIdx == i);
      learnBtns[(size_t)i].setButtonText(active ? TR("MOVE FADER...") : TR("LEARN"));
      learnBtns[(size_t)i].setColour(
          juce::TextButton::buttonColourId,
          active ? ThemeManager::get(Theme::Role::warn)
                 : ThemeManager::get(Theme::Role::panel));
    }
  }

  void timerCallback() override {
    if (listeningIdx < 0 || listeningIdx >= 9)
      return;
    const uint32_t seq = proc.getLastCcSeq();
    if (seq == lastSeq)
      return;
    lastSeq = seq;
    const int cc = proc.getLastCcNum();
    if (cc < 0 || cc > 127)
      return;

    const juce::uint32 now = juce::Time::getMillisecondCounter();
    if (autoAdvance && cc == lastAutoCc && (now - lastAutoCaptureMs) < 900)
      return; // Ignore continuous stream from the fader we just captured

    working.ccs[(size_t)listeningIdx] = cc;
    lastAutoCc = cc;
    lastAutoCaptureMs = now;

    if (autoAdvance) {
      if (listeningIdx < 8)
        ++listeningIdx;
      else
        stopListening();
    } else {
      stopListening();
    }
    refreshRows();
  }

  B3OrganProcessor &proc;
  std::function<void()> onMapsChanged;
  B3OrganProcessor::DrawbarCcMap working;
  int listeningIdx = -1;
  bool autoAdvance = false;
  uint32_t lastSeq = 0;
  int lastAutoCc = -1;
  juce::uint32 lastAutoCaptureMs = 0;

  juce::Label titleLbl, nameLbl;
  juce::TextEditor nameEditor;
  juce::TextButton learnAllBtn, saveBtn, delBtn;
  juce::ToggleButton invertToggle;
  std::array<juce::Label, 9> rowLabels, ccReadouts;
  std::array<juce::TextButton, 9> learnBtns, clrBtns;
};

} // namespace FanfareB3::Ui

class B3OrganComponent : public juce::Component,
                         private juce::Timer,
                         private juce::ChangeListener {
public:
  // ---- Centered controls: the 12 o'clock / midpoint position equals the voiced
  // default value; the upper half extends beyond it for extra range. ----
  static constexpr double kDriveC = 0.86, kDriveMax = 1.72;
  static constexpr double kToneC = 0.88, kClickC = 0.90;
  static constexpr double kLeakC = 0.033, kLeakMax = 0.066;
  static constexpr double kVolC = 0.60;
  static constexpr double kRoomC = 0.84, kSpreadC = 0.85;
  static constexpr double kChorusC = 0.40, kWarmC = 0.80;
  static constexpr double kDelayC = 0.22, kDelayMax = 0.80;

  static double centeredToValue(double p, double c, double mx) {
    p = juce::jlimit(0.0, 1.0, p);
    return p <= 0.5 ? p * 2.0 * c : c + (p - 0.5) * 2.0 * (mx - c);
  }
  static double valueToCentered(double v, double c, double mx) {
    if (v <= c)
      return c > 1.0e-9 ? 0.5 * juce::jmax(0.0, v) / c : 0.0;
    return juce::jmin(1.0, 0.5 + 0.5 * (v - c) / juce::jmax(1.0e-9, mx - c));
  }
  static void setCenteredControl(juce::Slider &s, double c, double mx) {
    s.setRange(0.0, 1.0, 0.005);
    s.setDoubleClickReturnValue(true, 0.5);
    s.textFromValueFunction = [c, mx](double p) {
      return juce::String(centeredToValue(p, c, mx), 2);
    };
  }

  static juce::Rectangle<int>
  computeOverlayBoundsForHost(juce::Rectangle<int> host) noexcept {
    const int availW = juce::jmax(360, host.getWidth() - 20);
    const int availH = juce::jmax(340, host.getHeight() - 20);
    const int w = juce::jmin(availW, juce::jlimit(840, 1220, host.getWidth() * 94 / 100));
    const int h = juce::jmin(availH, juce::jlimit(540, 760, host.getHeight() * 90 / 100));
    return host.withSizeKeepingCentre(w, h);
  }

  void updateForHostBounds(juce::Rectangle<int> host) {
    if (minimized) {
      const int w = juce::jmin(920, juce::jmax(560, host.getWidth() - 24));
      const int h = 44;
      applyingHostBounds = true;
      setBounds(host.getCentreX() - w / 2, host.getBottom() - h - 28, w, h);
      applyingHostBounds = false;
      return;
    }
    if (userDraggedCorner && getWidth() > 0 && getHeight() > 0) {
      const int maxW = juce::jmax(360, host.getWidth() - 16);
      const int maxH = juce::jmax(340, host.getHeight() - 16);
      applyingHostBounds = true;
      setBounds(host.withSizeKeepingCentre(juce::jmin(getWidth(), maxW),
                                           juce::jmin(getHeight(), maxH)));
      applyingHostBounds = false;
      return;
    }
    applyingHostBounds = true;
    if (overlayDragger.userMoved && getWidth() > 0 && getHeight() > 0) {
      auto target = computeOverlayBoundsForHost(host);
      setBounds(getX(), getY(), target.getWidth(), target.getHeight());
      Fanfare::OverlayDragger::clampToParent(*this);
    } else {
      setBounds(computeOverlayBoundsForHost(host));
    }
    applyingHostBounds = false;
  }

  void mouseDown(const juce::MouseEvent &e) override { overlayDragger.beginDrag(*this, e, 48); }
  void mouseDrag(const juce::MouseEvent &e) override { overlayDragger.continueDrag(*this, e); }
  void mouseUp(const juce::MouseEvent &) override { overlayDragger.endDrag(); }

  std::function<void()> onOpenNoteRange;
  std::function<void()> onOpenCCDialog;
  std::function<void()> onOpenMidiEffects;
  std::function<void(int extSlot, const juce::Rectangle<int>& anchor)> onPickExtPlugin;
  std::function<void(int extSlot)> onOpenExtEditor;

  void refreshExtPluginLabels() {
    for (int e = 0; e < B3OrganProcessor::kNumExtSlots; ++e) {
      const juce::String name = proc.getExtPluginName(e);
      const bool hasPlug = name.isNotEmpty();
      extPickBtn[e].setButtonText(hasPlug ? name : "+ Load VST3...");
      extEditBtn[e].setEnabled(hasPlug);
      extBypBtn[e].setEnabled(hasPlug);
      extBypBtn[e].setToggleState(proc.isExtPluginBypassed(e),
                                  juce::dontSendNotification);
    }
  }

  juce::Rectangle<int> getMidiButtonScreenBounds() const {
    return midiBtn.getScreenBounds();
  }

  B3OrganComponent(RackSlot &slot, std::function<void()> onClose,
                   int chainIdx = 0)
      : slotRef(slot), chainIndex(juce::jlimit(0, 2, chainIdx)),
        proc(slot.getB3Organ(chainIndex)), closeCallback(std::move(onClose)),
        drawbarStrip(proc), scannerDial(proc), leslieDisplay(proc),
        halfMoonSwitch(proc), waterfallManual(proc),
        learnHelper(
            *this, slotRef, "Doo-B",
            [this](const juce::String &id) { return proc.getCCForParam(id); },
            [this](const juce::String &id, int cc) { proc.setCCForParam(id, cc); }) {
    setLookAndFeel(&vintageLaf);
    setWantsKeyboardFocus(true);

    // ---- Header row ----
    title.setText(TR_ID("label:b963d341", "DOO-B ORGAN"), juce::dontSendNotification);
    title.setFont(BoutiqueLookAndFeel::condensedFont(16.0f, 0.08f));
    title.setColour(juce::Label::textColourId, juce::Colour(0xFFE9C37A));
    addAndMakeVisible(title);

    regBadge.setJustificationType(juce::Justification::centred);
    regBadge.setFont(BoutiqueLookAndFeel::monoFont(12.0f, true));
    regBadge.setColour(juce::Label::backgroundColourId,
                       ThemeManager::get(Theme::Role::sunken));
    regBadge.setColour(juce::Label::textColourId,
                       ThemeManager::get(Theme::Role::warn));
    addAndMakeVisible(regBadge);

    prevPresetBtn.setButtonText("<");
    prevPresetBtn.onClick = [this] { stepPreset(-1); };
    addAndMakeVisible(prevPresetBtn);

    presetBox.setTextWhenNothingSelected("Select Registration...");
    presetBox.onChange = [this] {
      const int idx = presetBox.getSelectedId() - 1;
      proc.loadPresetAtIndex(idx);
      syncFromProcessor();
    };
    addAndMakeVisible(presetBox);

    nextPresetBtn.setButtonText(">");
    nextPresetBtn.onClick = [this] { stepPreset(1); };
    addAndMakeVisible(nextPresetBtn);

    saveBtn.setButtonText(TR("SAVE"));
    Fanfare::setButtonRole(saveBtn, Fanfare::ButtonRole::Standard);
    saveBtn.onClick = [this] { promptSavePreset(); };
    addAndMakeVisible(saveBtn);

    initBtn.setButtonText(TR_ID("button:2df76999", "Init"));
    Fanfare::setButtonRole(initBtn, Fanfare::ButtonRole::Standard);
    initBtn.onClick = [this] {
      proc.loadPresetByName("vibe coda");
      syncFromProcessor();
    };
    addAndMakeVisible(initBtn);

    ccProfileBox.setTooltip(TR_ID("tooltip:07449cf1", "Hardware drawbar MIDI CC bank mapping (select or learn custom controller map)"));
    ccProfileBox.onChange = [this] {
      const int id = ccProfileBox.getSelectedId();
      if (id == 999) {
        syncCcProfileBoxSelection();
        showDrawbarMapDialog();
      } else if (id >= 100) {
        const auto &maps = proc.getCustomCcMaps();
        const int idx = id - 100;
        if (idx >= 0 && idx < (int)maps.size()) {
          proc.selectCustomCcMap(maps[(size_t)idx].name);
          invertToggle.setToggleState(proc.invertDrawbars.load(),
                                      juce::dontSendNotification);
        }
      } else if (id >= 1 && id <= 5) {
        proc.setCcProfile(id - 1);
      }
    };
    rebuildCcProfileBox();
    addAndMakeVisible(ccProfileBox);

    invertToggle.setButtonText(TR_ID("button:f79e61bb", "INV CC"));
    invertToggle.setTooltip(TR_ID("tooltip:3342aefb", "Invert incoming hardware drawbar CCs (pull down = 8)"));
    invertToggle.onClick = [this] {
      proc.setInvertDrawbars(invertToggle.getToggleState());
    };
    addAndMakeVisible(invertToggle);

    octaveUpToggle.setButtonText(TR_ID("button:291a8593", "+12"));
    octaveUpToggle.setTooltip(TR_ID("tooltip:53d3f992", "Transpose incoming MIDI & keyboard +1 octave (+12 semitones)"));
    octaveUpToggle.onClick = [this] {
      proc.setOctaveUp(octaveUpToggle.getToggleState());
    };
    addAndMakeVisible(octaveUpToggle);

    presetKeysToggle.setButtonText(TR_ID("button:bcc3387a", "P-KEYS"));
    presetKeysToggle.setTooltip(TR_ID("tooltip:9d125c93", "Enable classic B3 inverted-color registration keys on C1-B1 (MIDI 24-35) on your MIDI controller or the bottom Stage Keyboard. Off by default."));
    presetKeysToggle.onClick = [this] {
      const bool on = presetKeysToggle.getToggleState();
      proc.setPresetKeysEnabled(on);
      storePresetKeyBtn.setEnabled(on);
      storePresetKeyBtn.setToggleState(false, juce::dontSendNotification);
      repaint();
    };
    addAndMakeVisible(presetKeysToggle);

    storePresetKeyBtn.setButtonText(TR_ID("button:02913178", "SET"));
    storePresetKeyBtn.setClickingTogglesState(true);
    storePresetKeyBtn.setEnabled(false);
    storePresetKeyBtn.setTooltip(TR_ID("tooltip:46558c14", "Arm store mode: press any registration key (C#1-A#1) on your MIDI controller or the bottom Stage Keyboard to save the current drawbars to it (saved with the preset)"));
    storePresetKeyBtn.onClick = [this] {
      proc.setPresetKeyStoreArmed(storePresetKeyBtn.getToggleState());
    };
    addAndMakeVisible(storePresetKeyBtn);

    midiBtn.setButtonText("MIDI");
    Fanfare::setButtonRole(midiBtn, Fanfare::ButtonRole::Standard);
    midiBtn.setTooltip(TR_ID("tooltip:69331e14", "Note ranges, MIDI CC learn & MIDI Transformer"));
    midiBtn.onClick = [this] { showMidiRoutingDialog(); };
    addAndMakeVisible(midiBtn);

    opacityBtn.setButtonText("100%");
    opacityBtn.setTooltip(TR_ID("tooltip:7928f31e", "Cycle window opacity (100% / 82% / 65%)"));
    Fanfare::setButtonRole(opacityBtn, Fanfare::ButtonRole::Subtle);
    opacityBtn.onClick = [this] {
      opacityStep = (opacityStep + 1) % 3;
      static constexpr float kAlphas[3] = {1.0f, 0.82f, 0.65f};
      static constexpr const char *kLabels[3] = {"100%", "82%", "65%"};
      setAlpha(kAlphas[opacityStep]);
      opacityBtn.setButtonText(kLabels[opacityStep]);
    };
    addAndMakeVisible(opacityBtn);

    minBtn.setButtonText("_");
    minBtn.setTooltip(TR_ID("tooltip:9c504222", "Minimize / restore Doo-B editor"));
    Fanfare::setButtonRole(minBtn, Fanfare::ButtonRole::Subtle);
    minBtn.onClick = [this] {
      minimized = !minimized;
      minBtn.setButtonText(minimized ? "+" : "_");
      if (resizer) resizer->setVisible(!minimized);
      if (auto *p = getParentComponent())
        updateForHostBounds(p->getLocalBounds());
      else
        resized();
      repaint();
    };
    addAndMakeVisible(minBtn);

    popOutBtn.setButtonText(TR_ID("button:cfc4b48b", "POPOUT"));
    popOutBtn.setTooltip(TR_ID("tooltip:8e722c9a", "Pop B3 Organ out to a separate window (for a second screen) or dock back"));
    Fanfare::setButtonRole(popOutBtn, Fanfare::ButtonRole::Standard);
    popOutBtn.onClick = [this] {
      if (onTogglePopOut)
        onTogglePopOut();
    };
    addAndMakeVisible(popOutBtn);

    closeBtn.setButtonText("X");
    Fanfare::setButtonRole(closeBtn, Fanfare::ButtonRole::Standard);
    closeBtn.onClick = [safe = juce::Component::SafePointer<B3OrganComponent>(this)] {
      if (safe != nullptr && safe->closeCallback) {
        auto cb = safe->closeCallback;
        juce::MessageManager::callAsync([cb = std::move(cb)] { cb(); });
      }
    };
    addAndMakeVisible(closeBtn);

    // ---- Drawbars ----
    drawbarStrip.onAnyChanged = [this] { refreshRegistrationBadge(); };
    drawbarStrip.onRightClickDrawbar = [this](int col) {
      static constexpr const char *kFootages[9] = {
          "16'", "5 1/3'", "8'", "4'", "2 2/3'", "2'", "1 3/5'", "1 1/3'", "1'"};
      if (col < 0 || col >= 9)
        return;
      const juce::String pid = "drawbar" + juce::String(col);
      const juce::String lbl = juce::String("Drawbar ") + kFootages[col];
      const int curCc = proc.getCCForParam(pid);
      const bool armedHere =
          Fanfare::MidiLearnBus::getInstance().isArmed() &&
          learnHelper.getArmedParamId() == pid;

      juce::PopupMenu menu;
      menu.addItem(1, armedHere
                          ? "Cancel MIDI Learn"
                          : (curCc >= 0 ? ("Re-learn MIDI CC (CC " + juce::String(curCc) + ")...")
                                        : ("MIDI Learn: " + lbl + "...")));
      menu.addItem(2, TR_ID("menu:5044018b", "Clear MIDI CC") + (curCc >= 0 ? (" (CC " + juce::String(curCc) + ")") : ""),
                   curCc >= 0);
      menu.addSeparator();
      menu.addItem(99, TR_ID("menu:bb346485", "Saved with synth preset, strip & song"), false);

      juce::Component::SafePointer<B3OrganComponent> safeThis(this);
      menu.showMenuAsync(
          juce::PopupMenu::Options().withTargetComponent(&drawbarStrip),
          [safeThis, pid, lbl, armedHere](int res) {
            if (safeThis == nullptr)
              return;
            if (res == 1) {
              if (armedHere)
                Fanfare::MidiLearnBus::getInstance().disarmIfOwner(safeThis.getComponent());
              else
                safeThis->learnHelper.armControl(pid, lbl);
            } else if (res == 2) {
              safeThis->proc.setCCForParam(pid, -1);
            }
          });
    };
    addAndMakeVisible(drawbarStrip);

    // ---- Percussion & Scanner ----
    percOnToggle.setButtonText(TR_ID("button:0aa94f98", "Perc  ON"));
    percOnToggle.setComponentID("rocker");
    percOnToggle.onClick = [this] { proc.setPercOn(percOnToggle.getToggleState()); drawbarStrip.repaint(); };
    addAndMakeVisible(percOnToggle);

    percSoftToggle.setButtonText(TR_ID("button:aa7217a7", "Soft"));
    percSoftToggle.setComponentID("rocker");
    percSoftToggle.setTooltip(TR_ID("tooltip:9bdd2c88", "Soft vs Normal percussion volume level"));
    percSoftToggle.onClick = [this] { proc.setPercSoft(percSoftToggle.getToggleState()); };
    addAndMakeVisible(percSoftToggle);

    percFastToggle.setButtonText(TR_ID("button:aa121a2a", "Fast decay"));
    percFastToggle.setComponentID("rocker");
    percFastToggle.setTooltip(TR_ID("tooltip:13089b15", "Fast (~200 ms) vs Slow (~550 ms) percussion decay"));
    percFastToggle.onClick = [this] { proc.setPercFast(percFastToggle.getToggleState()); };
    addAndMakeVisible(percFastToggle);

    percThirdToggle.setButtonText(TR_ID("button:f58e71ae", "3RD harm"));
    percThirdToggle.setComponentID("bat");
    percThirdToggle.setTooltip(TR_ID("tooltip:4a6563bc", "3rd harmonic (2-2/3') vs 2nd harmonic (4')"));
    percThirdToggle.onClick = [this] { proc.setPercThird(percThirdToggle.getToggleState()); };
    addAndMakeVisible(percThirdToggle);

    for (int i = 0; i < 7; ++i) {
      scannerButtons[(size_t)i] = std::make_unique<juce::ToggleButton>(
          i == 0 ? "OFF"
                 : (i <= 3 ? juce::String("V") + juce::String(i)
                           : juce::String("C") + juce::String(i - 3)));
      scannerButtons[(size_t)i]->setRadioGroupId(1001);
      scannerButtons[(size_t)i]->onClick = [this, i] {
        proc.setScannerMode(i);
        scannerDial.repaint();
      };
      addAndMakeVisible(*scannerButtons[(size_t)i]);
    }

    scannerDial.onModeChanged = [this] {
      const int sm = proc.scannerMode.load(std::memory_order_relaxed);
      for (int i = 0; i < 7; ++i)
        scannerButtons[(size_t)i]->setToggleState(sm == i, juce::dontSendNotification);
    };
    addAndMakeVisible(scannerDial);

    scannerDepthLabel.setText(TR_ID("label:f4dcfa21", "V/C WARBLE"), juce::dontSendNotification);
    scannerDepthLabel.setFont(BoutiqueLookAndFeel::condensedFont(11.0f, 0.04f));
    scannerDepthLabel.setColour(juce::Label::textColourId, juce::Colour(0xFFD5C4A8));
    addAndMakeVisible(scannerDepthLabel);

    scannerDepthSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    scannerDepthSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    scannerDepthSlider.setRange(0.0, 1.0, 0.01);
    scannerDepthSlider.setDoubleClickReturnValue(true, 0.28);
    scannerDepthSlider.setPopupDisplayEnabled(true, true, this);
    scannerDepthSlider.setTooltip(TR_ID("tooltip:4ff40538", "Scanner Vibrato/Chorus modulation depth (0 = static phase richness, 1 = full sweep)"));
    scannerDepthSlider.onValueChange = [this] {
      proc.setScannerDepth((float)scannerDepthSlider.getValue());
    };
    addAndMakeVisible(scannerDepthSlider);

    // ---- Preamp knobs ----
    auto setupKnob = [this](juce::Slider &k, juce::Label &lbl, const juce::String &name,
                            double mn, double mx, double step) {
      k.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
      k.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
      k.setRange(mn, mx, step);
      k.setPopupDisplayEnabled(true, true, this);
      addAndMakeVisible(k);

      lbl.setText(name, juce::dontSendNotification);
      lbl.setJustificationType(juce::Justification::centred);
      lbl.setFont(BoutiqueLookAndFeel::condensedFont(11.0f, 0.04f));
      lbl.setColour(juce::Label::textColourId, juce::Colour(0xFFD8C9AE));
      addAndMakeVisible(lbl);
    };

    setupKnob(driveKnob, driveLabel, "DRIVE", 0.0, 1.0, 0.005);
    setCenteredControl(driveKnob, kDriveC, kDriveMax);
    driveKnob.onValueChange = [this] {
      proc.setDrive((float)centeredToValue(driveKnob.getValue(), kDriveC, kDriveMax));
    };

    driveTypeBox.addItem("122 Tube", 1);
    driveTypeBox.addItem("147 Grind", 2);
    driveTypeBox.addItem("Lord Stack", 3);
    driveTypeBox.addItem("Warm Iron", 4);
    driveTypeBox.setSelectedId(proc.driveType.load() + 1, juce::dontSendNotification);
    driveTypeBox.setTooltip("Select tube overdrive circuit (122 Tube, 147 Grind, Lord Stack, Warm Iron)");
    driveTypeBox.onChange = [this] {
      proc.setDriveType(juce::jlimit(0, B3::Preamp::NumDriveTypes - 1, driveTypeBox.getSelectedId() - 1));
    };
    addAndMakeVisible(driveTypeBox);

    setupKnob(toneKnob, toneLabel, "TONE", 0.0, 1.0, 0.005);
    setCenteredControl(toneKnob, kToneC, 1.0);
    toneKnob.onValueChange = [this] {
      proc.setTone((float)centeredToValue(toneKnob.getValue(), kToneC, 1.0));
    };

    setupKnob(clickKnob, clickLabel, "CLICK", 0.0, 1.0, 0.005);
    setCenteredControl(clickKnob, kClickC, 1.0);
    clickKnob.onValueChange = [this] {
      proc.setClickDepth((float)centeredToValue(clickKnob.getValue(), kClickC, 1.0));
    };

    setupKnob(leakKnob, leakLabel, "LEAK", 0.0, 1.0, 0.005);
    setCenteredControl(leakKnob, kLeakC, kLeakMax);
    leakKnob.onValueChange = [this] {
      proc.setLeakage((float)centeredToValue(leakKnob.getValue(), kLeakC, kLeakMax));
    };

    setupKnob(volKnob, volLabel, "VOLUME", 0.0, 1.0, 0.005);
    setCenteredControl(volKnob, kVolC, 1.0);
    volKnob.onValueChange = [this] {
      proc.setVolume((float)centeredToValue(volKnob.getValue(), kVolC, 1.0));
    };

    swellLabel.setText(TR_ID("label:87548e0b", "SWELL"), juce::dontSendNotification);
    swellLabel.setFont(BoutiqueLookAndFeel::condensedFont(11.0f, 0.04f));
    swellLabel.setColour(juce::Label::textColourId, juce::Colour(0xFFD8C9AE));
    addAndMakeVisible(swellLabel);

    swellSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    swellSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    swellSlider.setRange(0.0, 1.0, 0.01);
    swellSlider.setPopupDisplayEnabled(true, true, this);
    swellSlider.onValueChange = [this] { proc.setSwell((float)swellSlider.getValue()); };
    addAndMakeVisible(swellSlider);

    // ---- Leslie 122 ----
    leslieDisplay.onToggleSpeed = [this] {
      const int nextMode = (proc.leslieMode.load() == 2) ? 0 : 2;
      proc.setLeslieMode(nextMode);
      syncLeslieButtons();
    const bool armed = proc.presetKeyStoreArmed.load(std::memory_order_relaxed);
    if (storePresetKeyBtn.getToggleState() != armed)
      storePresetKeyBtn.setToggleState(armed, juce::dontSendNotification);
    };
    addAndMakeVisible(leslieDisplay);

    halfMoonSwitch.onModeChanged = [this](int) { syncLeslieButtons(); };
    addAndMakeVisible(halfMoonSwitch);
    addAndMakeVisible(waterfallManual);

    leslieSpeedRocker.setButtonText(TR_ID("button:facda626", "FAST"));
    leslieSpeedRocker.setComponentID("black_rocker");
    leslieSpeedRocker.setTooltip(TR_ID("tooltip:69ad0498", "Leslie rotary speed rocker: SLOW / FAST"));
    leslieSpeedRocker.onClick = [this] {
      proc.setLeslieMode(leslieSpeedRocker.getToggleState() ? 2 : 0);
      syncLeslieButtons();
    const bool armed = proc.presetKeyStoreArmed.load(std::memory_order_relaxed);
    if (storePresetKeyBtn.getToggleState() != armed)
      storePresetKeyBtn.setToggleState(armed, juce::dontSendNotification);
    };
    addAndMakeVisible(leslieSpeedRocker);

    leslieBrakeBtn.setButtonText(TR_ID("button:2c32b540", "Brake"));
    leslieBrakeBtn.setComponentID("bat");
    leslieBrakeBtn.setTooltip(TR_ID("tooltip:b98e3be7", "Stop Leslie rotors (Brake)"));
    leslieBrakeBtn.onClick = [this] {
      if (leslieBrakeBtn.getToggleState())
        proc.setLeslieMode(1);
      else
        proc.setLeslieMode(leslieSpeedRocker.getToggleState() ? 2 : 0);
      syncLeslieButtons();
    const bool armed = proc.presetKeyStoreArmed.load(std::memory_order_relaxed);
    if (storePresetKeyBtn.getToggleState() != armed)
      storePresetKeyBtn.setToggleState(armed, juce::dontSendNotification);
    };
    addAndMakeVisible(leslieBrakeBtn);

    leslieModelBox.addItem(TR_ID("menu:29bf080a", "122"), 1);
    leslieModelBox.addItem(TR_ID("menu:24ed8682", "147"), 2);
    leslieModelBox.addItem(TR_ID("menu:204946ff", "760"), 3);
    leslieModelBox.setTooltip(TR_ID("tooltip:d58f76dc", "Leslie cabinet model: 122 (warm tube), 147 (punchy rock/gospel), 760 (solid-state stage)"));
    leslieModelBox.onChange = [this] {
      const int id = leslieModelBox.getSelectedId();
      if (id >= 1 && id <= 3) {
        proc.setLeslieModel(id - 1);
        repaint();
      }
    };
    addAndMakeVisible(leslieModelBox);

    leslieOpenToggle.setButtonText(TR_ID("button:376c2e6f", "CLOSED"));
    leslieOpenToggle.setComponentID("rocker");
    leslieOpenToggle.setTooltip(TR_ID("tooltip:d6147fce", "Cabinet back panel: CLOSED (internal wood standing-wave resonance) vs OPEN (vented back-wave & room air)"));
    leslieOpenToggle.onClick = [this] {
      const bool open = leslieOpenToggle.getToggleState();
      leslieOpenToggle.setButtonText(open ? "OPEN" : "CLOSED");
      proc.setLeslieOpen(open);
      repaint();
    };
    addAndMakeVisible(leslieOpenToggle);

    leslieBypassToggle.setButtonText(TR_ID("button:8ad8fb52", "Byp"));
    leslieBypassToggle.setTooltip(TR_ID("tooltip:c97fcd06", "Bypass Dual Leslie rotary cabinets"));
    leslieBypassToggle.onClick = [this] {
      proc.setLeslieBypass(leslieBypassToggle.getToggleState());
    };
    addAndMakeVisible(leslieBypassToggle);

    cc64LeslieToggle.setButtonText(TR_ID("button:5ebdec58", "CC64"));
    cc64LeslieToggle.setTooltip(TR_ID("tooltip:ac1feb28", "When ON, Sustain Pedal (CC64) switches Leslie Slow/Fast instead of sustaining notes"));
    cc64LeslieToggle.onClick = [this] {
      proc.setSustainControlsLeslie(cc64LeslieToggle.getToggleState());
    };
    addAndMakeVisible(cc64LeslieToggle);

    roomMixLabel.setText(TR_ID("label:7d3ff2bf", "ROOM"), juce::dontSendNotification);
    roomMixLabel.setFont(BoutiqueLookAndFeel::condensedFont(11.0f, 0.04f));
    roomMixLabel.setColour(juce::Label::textColourId, juce::Colour(0xFFD8C9AE));
    addAndMakeVisible(roomMixLabel);

    roomMixSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    roomMixSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    roomMixSlider.setRange(0.0, 1.0, 0.01);
    roomMixSlider.setDoubleClickReturnValue(true, 0.32);
    roomMixSlider.setPopupDisplayEnabled(true, true, this);
    roomMixSlider.setTooltip(TR_ID("tooltip:b9c34fec", "Tight wood room reflections vs close Leslie cabinet mics"));
    roomMixSlider.onValueChange = [this] {
      proc.setRoomMix((float)roomMixSlider.getValue());
    };
    addAndMakeVisible(roomMixSlider);

    micSpreadLabel.setText(TR_ID("label:519302af", "SPREAD"), juce::dontSendNotification);
    micSpreadLabel.setFont(BoutiqueLookAndFeel::condensedFont(11.0f, 0.04f));
    micSpreadLabel.setColour(juce::Label::textColourId, juce::Colour(0xFFD8C9AE));
    addAndMakeVisible(micSpreadLabel);

    micSpreadSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    micSpreadSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    micSpreadSlider.setRange(0.0, 1.0, 0.01);
    micSpreadSlider.setPopupDisplayEnabled(true, true, this);
    micSpreadSlider.onValueChange = [this] {
      proc.setMicSpread((float)micSpreadSlider.getValue());
    };
    addAndMakeVisible(micSpreadSlider);

    auto initLeslieSlider = [this](juce::Slider &s, juce::Label &l, const char *txt,
                                   double def, const char *tip,
                                   std::function<void(float)> fn) {
      l.setText(txt, juce::dontSendNotification);
      l.setFont(BoutiqueLookAndFeel::condensedFont(11.0f, 0.04f));
      l.setColour(juce::Label::textColourId, juce::Colour(0xFFD8C9AE));
      addAndMakeVisible(l);
      s.setSliderStyle(juce::Slider::LinearHorizontal);
      s.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
      s.setRange(0.0, 1.0, 0.01);
      s.setDoubleClickReturnValue(true, def);
      s.setPopupDisplayEnabled(true, true, this);
      s.setTooltip(tip);
      s.onValueChange = [&s, fn] { fn((float)s.getValue()); };
      addAndMakeVisible(s);
    };
    initLeslieSlider(leslieChorusSlider, leslieChorusLabel, "CHORUS", 0.35,
                     "Gentle Dimension-style stereo chorus for thickness and width",
                     [this](float v) { proc.setLeslieChorus(v); });
    initLeslieSlider(leslieWarmthSlider, leslieWarmthLabel, "WARMTH", 0.55,
                     "Low-mid body & woody warmth",
                     [this](float v) { proc.setLeslieWarmth(v); });

    // Midpoint = voiced default; upper half adds extra range
    setCenteredControl(roomMixSlider, kRoomC, 1.0);
    roomMixSlider.onValueChange = [this] {
      proc.setRoomMix((float)centeredToValue(roomMixSlider.getValue(), kRoomC, 1.0));
    };
    setCenteredControl(micSpreadSlider, kSpreadC, 1.0);
    micSpreadSlider.onValueChange = [this] {
      proc.setMicSpread((float)centeredToValue(micSpreadSlider.getValue(), kSpreadC, 1.0));
    };
    setCenteredControl(leslieChorusSlider, kChorusC, 1.0);
    leslieChorusSlider.onValueChange = [this] {
      proc.setLeslieChorus((float)centeredToValue(leslieChorusSlider.getValue(), kChorusC, 1.0));
    };
    setCenteredControl(leslieWarmthSlider, kWarmC, 1.0);
    leslieWarmthSlider.onValueChange = [this] {
      proc.setLeslieWarmth((float)centeredToValue(leslieWarmthSlider.getValue(), kWarmC, 1.0));
    };

    // ---- Studio FX (3-Band EQ, Opto Comp, Reverb) ----
    auto initFxKnob = [&](juce::Slider &s, juce::Label &l, const char *txt,
                          double minV, double maxV, double defV, double stepV,
                          std::function<void(float)> onChange) {
      s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
      s.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
      s.setRange(minV, maxV, stepV);
      s.setDoubleClickReturnValue(true, defV);
      s.setPopupDisplayEnabled(true, true, this);
      s.onValueChange = [this, &s, onChange] { onChange((float)s.getValue()); };
      addAndMakeVisible(s);

      l.setText(txt, juce::dontSendNotification);
      l.setJustificationType(juce::Justification::centred);
      l.setFont(BoutiqueLookAndFeel::condensedFont(10.0f, 0.04f));
      l.setColour(juce::Label::textColourId, juce::Colour(0xFFD8C9AE));
      addAndMakeVisible(l);
    };
    initFxKnob(eqLowKnob,  eqLowLabel,  "EQ LOW",  -9.0, 9.0,  1.5, 0.1,
               [this](float v) { proc.setEqLowDb(v); });
    initFxKnob(eqMidKnob,  eqMidLabel,  "EQ MID",  -9.0, 9.0,  0.0, 0.1,
               [this](float v) { proc.setEqMidDb(v); });
    initFxKnob(eqHighKnob, eqHighLabel, "EQ HIGH", -9.0, 9.0, -0.5, 0.1,
               [this](float v) { proc.setEqHighDb(v); });
    initFxKnob(compKnob,   compLabel,   "COMP",     0.0, 1.0,  0.28, 0.01,
               [this](float v) { proc.setCompAmount(v); });
    initFxKnob(revKnob,    revLabel,    "REVERB",   0.0, 1.0,  0.20, 0.01,
               [this](float v) { proc.setReverbMix(v); });
    initFxKnob(delayKnob,  delayLabel,  "DELAY",    0.0, 1.0,  0.50, 0.005,
               [this](float v) { proc.setDelayMix((float)centeredToValue(v, kDelayC, kDelayMax)); });
    setCenteredControl(delayKnob, kDelayC, kDelayMax);
    delayKnob.setTooltip(TR_ID("tooltip:8a2df038", "Ping-Pong Delay (301 ms, 26% feedback, 600 Hz LPF) — 12 o'clock = 22%"));

    // ---- Right-click MIDI Learn on all B3 knobs & performance switches ----
    learnHelper.bind(driveKnob,          "drive",        "Preamp Drive");
    learnHelper.bind(toneKnob,           "tone",         "Tone");
    learnHelper.bind(clickKnob,          "click",        "Key Click");
    learnHelper.bind(leakKnob,           "leakage",      "Leakage");
    learnHelper.bind(volKnob,            "volume",       "Master Volume");
    learnHelper.bind(swellSlider,        "swell",        "Swell Pedal");
    learnHelper.bind(scannerDepthSlider, "scannerDepth", "Scanner Depth");
    learnHelper.bind(roomMixSlider,      "roomMix",      "Room Mic Mix");
    learnHelper.bind(micSpreadSlider,    "micSpread",    "Mic Spread");
    learnHelper.bind(leslieChorusSlider, "leslieChorus", "Leslie Chorus");
    learnHelper.bind(leslieWarmthSlider, "leslieWarmth", "Leslie Warmth");
    learnHelper.bind(eqLowKnob,          "eqLowDb",      "EQ Low");
    learnHelper.bind(eqMidKnob,          "eqMidDb",      "EQ Mid");
    learnHelper.bind(eqHighKnob,         "eqHighDb",     "EQ High");
    learnHelper.bind(compKnob,           "compAmount",   "Compressor");
    learnHelper.bind(revKnob,            "reverbMix",    "Reverb Mix");
    learnHelper.bind(delayKnob,          "delayMix",     "Delay Mix");
    learnHelper.bind(leslieSpeedRocker,  "leslieMode",   "Leslie Fast/Slow");
    learnHelper.bind(leslieBypassToggle, "leslieBypass", "Leslie Bypass");
    learnHelper.bind(percOnToggle,       "percOn",       "Percussion On/Off");

    // ---- External VST3 Insert Slots (Saturation/Comp + External Leslie) ----
    for (int e = 0; e < B3OrganProcessor::kNumExtSlots; ++e) {
      extSlotLabel[e].setText(e == 0 ? "SAT VST" : "LESLIE VST",
                              juce::dontSendNotification);
      extSlotLabel[e].setFont(BoutiqueLookAndFeel::condensedFont(10.5f, 0.04f));
      extSlotLabel[e].setColour(juce::Label::textColourId,
                                juce::Colour(0xFFD8C9AE));
      addAndMakeVisible(extSlotLabel[e]);

      extPickBtn[e].setTooltip(e == 0
          ? "Load external Saturation / Compressor VST3 (pre-Leslie)"
          : "Load external Rotary Speaker VST3 (replaces native Leslie when active)");
      extPickBtn[e].onClick = [this, e] {
        if (onPickExtPlugin)
          onPickExtPlugin(e, extPickBtn[e].getScreenBounds());
      };
      addAndMakeVisible(extPickBtn[e]);

      extEditBtn[e].setButtonText(TR_ID("button:c663ff22", "EDIT"));
      extEditBtn[e].onClick = [this, e] {
        if (onOpenExtEditor)
          onOpenExtEditor(e);
      };
      addAndMakeVisible(extEditBtn[e]);

      extBypBtn[e].setButtonText(TR_ID("button:3b73ac64", "BYP"));
      extBypBtn[e].onClick = [this, e] {
        proc.setExtPluginBypassed(e, extBypBtn[e].getToggleState());
      };
      addAndMakeVisible(extBypBtn[e]);
    }

    resizeLimits.setSizeLimits(760, 480, 1400, 900);
    resizer = std::make_unique<juce::ResizableCornerComponent>(this, &resizeLimits);
    addAndMakeVisible(*resizer);

    proc.refreshPresetCatalog();
    rebuildPresetList();
    syncFromProcessor();
    Fanfare::ControllerProfile::get().addChangeListener(this);
    startTimerHz(30);
  }

  ~B3OrganComponent() override {
    Fanfare::ControllerProfile::get().removeChangeListener(this);
    stopTimer();
    setLookAndFeel(nullptr);
  }

  void paint(juce::Graphics &g) override {
    const auto bounds = getLocalBounds().toFloat();
    const int w = getWidth();
    const int h = getHeight();
    if (w <= 0 || h <= 0)
      return;

    if (!cachedBgImage.isValid() || cachedBgImage.getWidth() != w ||
        cachedBgImage.getHeight() != h || cachedPreampRect != consoleRect) {
      cachedBgImage = juce::Image(juce::Image::ARGB, w, h, true);
      cachedPreampRect = consoleRect;
      juce::Graphics bg(cachedBgImage);

      // Dark walnut surround behind the top header rail
      FanfareB3::Ui::drawWalnutWood(bg, bounds, 6.0f, true);

      // Top dark-bronze preset/MIDI header rail
      const auto hdr = juce::Rectangle<float>(6.0f, 3.0f, (float)w - 12.0f, 30.0f);
      juce::ColourGradient hdrG(juce::Colour(0xE8261E18), hdr.getX(), hdr.getY(),
                                juce::Colour(0xF015100C), hdr.getX(), hdr.getBottom(), false);
      bg.setGradientFill(hdrG);
      bg.fillRoundedRectangle(hdr, 3.0f);
      bg.setColour(juce::Colour(0x66C89B54));
      bg.drawRoundedRectangle(hdr, 3.0f, 0.9f);

      // Photorealistic Doo-B Walnut, Bakelite & Brushed-Bronze Console Chassis
      const auto &chassis = FanfareB3::Ui::getChassisCleanImage();
      if (chassis.isValid() && !consoleRect.isEmpty()) {
        bg.setOpacity(1.0f);
        bg.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
        bg.drawImage(chassis, consoleRect.toFloat(),
                     juce::RectanglePlacement::stretchToFit);
      }

      if (!extCardRect.isEmpty()) {
        FanfareB3::Ui::drawBrushedBronzePanel(
            bg, extCardRect.toFloat(),
            "EXTERNAL VST3 INSERTS (PRE-LESLIE SAT  /  EXT LESLIE)");
      }
    }

    g.drawImageAt(cachedBgImage, 0, 0);

    // Coordinate mapper from native 1248x832 chassis pixels to consoleRect
    const auto cr = consoleRect.toFloat();
    auto cx = [&](float px) { return cr.getX() + (px / 1248.0f) * cr.getWidth(); };
    auto cy = [&](float py) { return cr.getY() + (py / 832.0f) * cr.getHeight(); };
    const float sx = cr.getWidth() / 1248.0f;
    const float sy = cr.getHeight() / 832.0f;

    // 1. Dynamic AO-28 Vacuum Tube Warmth behind louvers (brightens with DRIVE)
    {
      const float drv = juce::jlimit(0.0f, 1.0f, proc.drive.load(std::memory_order_relaxed) / 1.5f);
      const float alpha = 0.08f + 0.34f * drv;
      const auto louverR = juce::Rectangle<float>(cx(492.0f), cy(340.0f),
                                                  (760.0f - 492.0f) * sx, 44.0f * sy);
      juce::ColourGradient glow(juce::Colour(0xFFFF7A18).withAlpha(alpha),
                                louverR.getCentreX(), louverR.getCentreY(),
                                juce::Colours::transparentBlack,
                                louverR.getX(), louverR.getY(), true);
      g.setGradientFill(glow);
      g.fillRoundedRectangle(louverR, 6.0f);
    }

    // 2. Live Swinging Backlit Analog VU Meter Needles
    auto drawVuNeedle = [&](float pivotPxX, float pivotPxY, float lenPx, float normVal) {
      const float px = cx(pivotPxX);
      const float py = cy(pivotPxY);
      const float len = lenPx * juce::jmin(sx, sy);
      const float angle = juce::jmap(juce::jlimit(0.0f, 1.0f, normVal), -0.82f, 0.82f);
      const float tx = px + std::sin(angle) * len;
      const float ty = py - std::cos(angle) * len;
      g.setColour(juce::Colour(0x44000000));
      g.drawLine(px + 1.0f, py + 1.0f, tx + 1.0f, ty + 1.0f, 1.8f);
      g.setColour(juce::Colour(0xFF1A120C));
      g.drawLine(px, py, tx, ty, 1.5f);
      g.setColour(juce::Colour(0xFF3A2C1E));
      g.fillEllipse(px - 3.0f, py - 3.0f, 6.0f, 6.0f);
    };
    drawVuNeedle(325.0f, 188.0f, 42.0f, vuSmoothMain);
    drawVuNeedle(904.0f, 173.0f, 26.0f, vuSmoothL);
    drawVuNeedle(985.0f, 173.0f, 26.0f, vuSmoothR);

    // 3. Live PERC Jewel Lamp on right walnut wing
    if (proc.percOn.load(std::memory_order_relaxed)) {
      const float jx = cx(1163.0f);
      const float jy = cy(264.0f);
      const float jr = 12.0f * juce::jmin(sx, sy);
      juce::ColourGradient jGlow(juce::Colour(0x99FFAA33), jx, jy,
                                 juce::Colours::transparentBlack, jx + jr, jy + jr, true);
      g.setGradientFill(jGlow);
      g.fillEllipse(jx - jr, jy - jr, jr * 2.0f, jr * 2.0f);
    }

    // Live stereo peak meter in header
    if (!meterRect.isEmpty()) {
      BoutiqueLookAndFeel::drawStereoSegmentedMeter(
          g, meterRect.toFloat(),
          juce::jlimit(0.0f, 1.0f, proc.getOutputPeakL()),
          juce::jlimit(0.0f, 1.0f, proc.getOutputPeakR()),
          12,
          ThemeManager::get(Theme::Role::meterLow),
          ThemeManager::get(Theme::Role::meterMid),
          ThemeManager::get(Theme::Role::meterPeak));
    }
  }

  void resized() override {
    if (!applyingHostBounds && resizer != nullptr && resizer->isMouseButtonDown())
      userDraggedCorner = true;

    auto area = getLocalBounds();

    // Top Header Rail (34 px)
    auto header = area.removeFromTop(34).reduced(10, 4);
    title.setBounds(header.removeFromLeft(138));
    regBadge.setBounds(header.removeFromLeft(90).reduced(2, 2));
    header.removeFromLeft(4);
    prevPresetBtn.setBounds(header.removeFromLeft(24).reduced(1, 2));
    presetBox.setBounds(header.removeFromLeft(182).reduced(2, 1));
    nextPresetBtn.setBounds(header.removeFromLeft(24).reduced(1, 2));
    saveBtn.setBounds(header.removeFromLeft(48).reduced(2, 1));
    initBtn.setBounds(header.removeFromLeft(44).reduced(2, 1));

    closeBtn.setBounds(header.removeFromRight(26).reduced(2, 2));
    popOutBtn.setBounds(header.removeFromRight(54).reduced(2, 2));
    minBtn.setBounds(header.removeFromRight(26).reduced(2, 2));
    opacityBtn.setBounds(header.removeFromRight(42).reduced(2, 2));
    meterRect = header.removeFromRight(34).reduced(3, 3);
    storePresetKeyBtn.setBounds(header.removeFromRight(32).reduced(1, 2));
    presetKeysToggle.setBounds(header.removeFromRight(66).reduced(2, 2));
    midiBtn.setBounds(header.removeFromRight(46).reduced(2, 1));
    invertToggle.setBounds(header.removeFromRight(62).reduced(2, 2));
    octaveUpToggle.setBounds(header.removeFromRight(50).reduced(2, 2));
    ccProfileBox.setBounds(header.removeFromRight(juce::jmin(136, juce::jmax(88, header.getWidth() - 4))).reduced(2, 1));

    // Optional External VST3 Inserts bar (Fanfare host only; hidden in Quadra)
    const bool showExtInserts = static_cast<bool>(onPickExtPlugin);
    if (showExtInserts) {
      extCardRect = area.removeFromBottom(66).reduced(10, 4);
      auto c = extCardRect.reduced(8, 4);
      c.removeFromTop(16);
      const int rowH = juce::jlimit(18, 24, c.getHeight() / 2);
      auto rows = c.withSizeKeepingCentre(c.getWidth(), rowH * 2);
      for (int e = 0; e < B3OrganProcessor::kNumExtSlots; ++e) {
        auto row = rows.removeFromTop(rowH).reduced(0, 1);
        extSlotLabel[e].setBounds(row.removeFromLeft(66));
        extBypBtn[e].setBounds(row.removeFromRight(42).reduced(1, 0));
        extEditBtn[e].setBounds(row.removeFromRight(46).reduced(1, 0));
        extPickBtn[e].setBounds(row.reduced(2, 0));
      }
    } else {
      extCardRect = {};
    }
    for (int e = 0; e < B3OrganProcessor::kNumExtSlots; ++e) {
      extSlotLabel[e].setVisible(showExtInserts);
      extPickBtn[e].setVisible(showExtInserts);
      extEditBtn[e].setVisible(showExtInserts);
      extBypBtn[e].setVisible(showExtInserts);
    }

    // Main photorealistic console plate occupies the full remaining canvas
    consoleRect = area.reduced(4, 2);

    // Exact normalized socket mapper against the 1248x832 chassis image
    auto sock = [&](float x0, float y0, float x1, float y1) {
      const float x = (float)consoleRect.getX() + (x0 / 1248.0f) * (float)consoleRect.getWidth();
      const float y = (float)consoleRect.getY() + (y0 / 832.0f) * (float)consoleRect.getHeight();
      const float rw = ((x1 - x0) / 1248.0f) * (float)consoleRect.getWidth();
      const float rh = ((y1 - y0) / 832.0f) * (float)consoleRect.getHeight();
      return juce::Rectangle<int>((int)std::round(x), (int)std::round(y),
                                  juce::jmax(8, (int)std::round(rw)),
                                  juce::jmax(8, (int)std::round(rh)));
    };
    auto sockCenter = [&](float cxPx, float cyPx, float diaPx) {
      const float cx = (float)consoleRect.getX() + (cxPx / 1248.0f) * (float)consoleRect.getWidth();
      const float cy = (float)consoleRect.getY() + (cyPx / 832.0f) * (float)consoleRect.getHeight();
      const float scale = juce::jmin((float)consoleRect.getWidth() / 1248.0f,
                                     (float)consoleRect.getHeight() / 832.0f);
      const int d = juce::jmax(22, (int)std::round(diaPx * scale));
      return juce::Rectangle<int>((int)std::round(cx - d * 0.5f),
                                  (int)std::round(cy - d * 0.5f), d, d);
    };

    // Hide duplicate JUCE text labels (baked cleanly onto the chassis plate)
    for (auto *lbl : {&scannerDepthLabel, &driveLabel, &toneLabel, &clickLabel,
                      &leakLabel, &volLabel, &swellLabel, &roomMixLabel,
                      &micSpreadLabel, &leslieChorusLabel, &leslieWarmthLabel,
                      &eqLowLabel, &eqMidLabel, &eqHighLabel, &compLabel,
                      &revLabel, &delayLabel}) {
      lbl->setVisible(false);
    }
    for (int i = 0; i < 7; ++i)
      scannerButtons[(size_t)i]->setVisible(false);

    // 1. Center 9-Drawbar Bay (exact channels under 16' SUB .. 1' 22ND)
    drawbarStrip.setBounds(sock(440.0f, 84.0f, 808.0f, 294.0f));

    // 2. Middle Left Panel: Big V/C Dial + 4 Vertical Percussion Rockers + Warble
    scannerDial.setBounds(sockCenter(114.0f, 438.0f, 80.0f));
    {
      auto tray = sock(210.0f, 375.0f, 400.0f, 492.0f).reduced(2, 2);
      const int tw = tray.getWidth() / 4;
      percOnToggle.setComponentID("rocker");
      percSoftToggle.setComponentID("rocker");
      percFastToggle.setComponentID("rocker");
      percThirdToggle.setComponentID("rocker");
      percOnToggle.setButtonText("PERC");
      percSoftToggle.setButtonText("SOFT");
      percFastToggle.setButtonText("FAST");
      percThirdToggle.setButtonText("3RD");
      percOnToggle.setBounds(tray.removeFromLeft(tw));
      percSoftToggle.setBounds(tray.removeFromLeft(tw));
      percFastToggle.setBounds(tray.removeFromLeft(tw));
      percThirdToggle.setBounds(tray);
    }
    scannerDepthSlider.setBounds(sock(115.0f, 530.0f, 402.0f, 558.0f));

    // 3. Middle Center Panel: AO-28 Tube Preamp & Swell
    driveTypeBox.setBounds(sock(716.0f, 310.0f, 818.0f, 336.0f));
    driveKnob.setBounds(sockCenter(480.0f, 460.0f, 70.0f));
    toneKnob.setBounds(sockCenter(558.0f, 460.0f, 70.0f));
    clickKnob.setBounds(sockCenter(636.0f, 460.0f, 70.0f));
    leakKnob.setBounds(sockCenter(714.0f, 460.0f, 70.0f));
    volKnob.setBounds(sockCenter(788.0f, 460.0f, 70.0f));
    swellSlider.setBounds(sock(496.0f, 530.0f, 814.0f, 558.0f));

    // 4. Middle Right Panel: Leslie Rotary Speaker
    leslieDisplay.setBounds(sock(858.0f, 352.0f, 952.0f, 540.0f));
    leslieSpeedRocker.setBounds(sock(966.0f, 374.0f, 1130.0f, 404.0f));
    leslieBrakeBtn.setBounds(sock(1136.0f, 376.0f, 1208.0f, 402.0f));
    leslieModelBox.setBounds(sock(966.0f, 420.0f, 1024.0f, 446.0f));
    leslieOpenToggle.setBounds(sock(1030.0f, 420.0f, 1094.0f, 446.0f));
    leslieBypassToggle.setBounds(sock(1100.0f, 420.0f, 1152.0f, 446.0f));
    cc64LeslieToggle.setBounds(sock(1154.0f, 420.0f, 1214.0f, 446.0f));
    roomMixSlider.setBounds(sock(1022.0f, 466.0f, 1084.0f, 492.0f));
    micSpreadSlider.setBounds(sock(1152.0f, 466.0f, 1214.0f, 492.0f));
    leslieChorusSlider.setBounds(sock(1022.0f, 505.0f, 1084.0f, 531.0f));
    leslieWarmthSlider.setBounds(sock(1152.0f, 505.0f, 1214.0f, 531.0f));

    // 5. Aged Brushed-Bronze ONBOARD STUDIO FX Strip (6 fluted brass-cap knobs)
    eqLowKnob.setBounds(sockCenter(130.0f, 640.0f, 46.0f));
    eqMidKnob.setBounds(sockCenter(327.0f, 640.0f, 46.0f));
    eqHighKnob.setBounds(sockCenter(525.0f, 640.0f, 46.0f));
    compKnob.setBounds(sockCenter(723.0f, 640.0f, 46.0f));
    revKnob.setBounds(sockCenter(920.0f, 640.0f, 46.0f));
    delayKnob.setBounds(sockCenter(1118.0f, 640.0f, 46.0f));

    // 6. Bottom Walnut Console: Animated Half-Moon Switch + 49-Key Waterfall Manual
    halfMoonSwitch.setBounds(sock(24.0f, 682.0f, 134.0f, 814.0f));
    waterfallManual.setBounds(sock(145.0f, 670.0f, 1208.0f, 824.0f));

    if (resizer != nullptr)
      resizer->setBounds(getWidth() - 16, getHeight() - 16, 16, 16);
  }

private:
  RackSlot &slotRef;
  int chainIndex;
  B3OrganProcessor &proc;
  std::function<void()> closeCallback;

  juce::Label title, regBadge;
public:
  std::function<void()> onTogglePopOut;
  void setPoppedOut(bool popped) {
    popOutBtn.setButtonText(popped ? TR("DOCK") : TR("POPOUT"));
  }
private:
  juce::TextButton prevPresetBtn, nextPresetBtn, saveBtn, initBtn, midiBtn, opacityBtn, minBtn, popOutBtn, closeBtn;
  bool minimized = false;
  int opacityStep = 0;
  juce::ComboBox presetBox, ccProfileBox;
  juce::ToggleButton invertToggle, octaveUpToggle, presetKeysToggle;
  juce::TextButton storePresetKeyBtn;

  FanfareB3::Ui::B3VintageLookAndFeel vintageLaf;
  FanfareB3::Ui::HammondDrawbarStrip drawbarStrip;
  FanfareB3::Ui::B3ScannerDial scannerDial;
  FanfareB3::Ui::LeslieRotorDisplay leslieDisplay;
  FanfareB3::Ui::LeslieHalfMoonSwitch halfMoonSwitch;
  FanfareB3::Ui::HammondWaterfallManual waterfallManual;
  juce::Image cachedBgImage;
  juce::Rectangle<int> cachedPreampRect;

  juce::ToggleButton percOnToggle, percSoftToggle, percFastToggle, percThirdToggle;
  std::array<std::unique_ptr<juce::ToggleButton>, 7> scannerButtons;
  juce::Slider scannerDepthSlider;
  juce::Label scannerDepthLabel;

  juce::Slider driveKnob, toneKnob, clickKnob, leakKnob, volKnob, swellSlider;
  juce::Label driveLabel, toneLabel, clickLabel, leakLabel, volLabel, swellLabel;
  juce::ComboBox driveTypeBox;

  juce::ToggleButton leslieSpeedRocker, leslieBrakeBtn, leslieOpenToggle;
  juce::ComboBox leslieModelBox;
  juce::ComboBox leslieCabBox;
  juce::ToggleButton leslieBypassToggle, cc64LeslieToggle;
  juce::Slider roomMixSlider, micSpreadSlider, leslieChorusSlider, leslieWarmthSlider;
  juce::Label roomMixLabel, micSpreadLabel, leslieChorusLabel, leslieWarmthLabel;

  juce::Slider eqLowKnob, eqMidKnob, eqHighKnob, compKnob, revKnob, delayKnob;
  juce::Label eqLowLabel, eqMidLabel, eqHighLabel, compLabel, revLabel, delayLabel;
  std::array<juce::Label, B3OrganProcessor::kNumExtSlots> extSlotLabel;
  std::array<juce::TextButton, B3OrganProcessor::kNumExtSlots> extPickBtn, extEditBtn;
  std::array<juce::ToggleButton, B3OrganProcessor::kNumExtSlots> extBypBtn;

  juce::Rectangle<int> percScanCardRect, preampCardRect, leslieCardRect,
      studioCardRect, extCardRect, meterRect, consoleRect;
  float vuSmoothL = 0.0f, vuSmoothR = 0.0f, vuSmoothMain = 0.0f;
  juce::ComponentBoundsConstrainer resizeLimits;
  std::unique_ptr<juce::ResizableCornerComponent> resizer;
  Fanfare::SynthMidiLearnHelper learnHelper;
  bool userDraggedCorner = false;
  bool applyingHostBounds = false;

  void showMidiRoutingDialog() {
    juce::Component::SafePointer<B3OrganComponent> safeThis(this);
    auto *dlg = new SynthMidiSetupDialog(
        slotRef, chainIndex, false,
        [safeThis] { if (safeThis && safeThis->onOpenNoteRange) safeThis->onOpenNoteRange(); },
        [safeThis] { if (safeThis && safeThis->onOpenCCDialog) safeThis->onOpenCCDialog(); },
        [safeThis] { if (safeThis && safeThis->onOpenMidiEffects) safeThis->onOpenMidiEffects(); },
        {}, "Doo-B");
    dlg->setSize(520, 440);
    auto &box = juce::CallOutBox::launchAsynchronously(
        std::unique_ptr<juce::Component>(dlg),
        midiBtn.getScreenBounds(),
        this);
    box.setDismissalMouseClicksAreAlwaysConsumed(true);
  }

  void stepPreset(int delta) {
    const auto &cat = proc.getPresetCatalog();
    if (cat.empty())
      return;
    int idx = proc.getCurrentPresetIndex();
    if (idx < 0)
      idx = 0;
    else
      idx = (idx + delta + (int)cat.size()) % (int)cat.size();
    proc.loadPresetAtIndex(idx);
    syncFromProcessor();
  }

  void promptSavePreset() {
    juce::Component::SafePointer<B3OrganComponent> safeThis(this);
    auto *w = new juce::AlertWindow("Save Doo-B Preset", "Preset name:",
                                    juce::MessageBoxIconType::NoIcon, this);
    w->addTextEditor("name", proc.getCurrentPresetName());
    w->addButton("Save", 1, juce::KeyPress(juce::KeyPress::returnKey));
    w->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    w->enterModalState(
        true, juce::ModalCallbackFunction::create([safeThis, w](int r) {
          const juce::String name = w->getTextEditorContents("name").trim();
          delete w;
          if (safeThis == nullptr || r != 1 || name.isEmpty())
            return;
          if (safeThis->proc.saveUserPreset(name)) {
            safeThis->proc.refreshPresetCatalog();
            safeThis->rebuildPresetList();
            safeThis->syncFromProcessor();
          }
        }));
  }

  void rebuildPresetList() {
    presetBox.clear(juce::dontSendNotification);
    int id = 1;
    for (const auto &e : proc.getPresetCatalog())
      presetBox.addItem(e.isUser ? ("[U] " + e.name) : e.name, id++);
    if (proc.getCurrentPresetIndex() >= 0)
      presetBox.setSelectedId(proc.getCurrentPresetIndex() + 1,
                              juce::dontSendNotification);
  }

  void refreshRegistrationBadge() {
    juce::String txt = proc.getRegistrationString();
    if (proc.isPresetDirty())
      txt << " *";
    if (regBadge.getText() != txt)
      regBadge.setText(txt, juce::dontSendNotification);
  }

  void syncLeslieButtons() {
    const int lm = proc.leslieMode.load(std::memory_order_relaxed);
    leslieBrakeBtn.setToggleState(lm == 1, juce::dontSendNotification);
    if (lm == 0)
      leslieSpeedRocker.setToggleState(false, juce::dontSendNotification);
    else if (lm == 2)
      leslieSpeedRocker.setToggleState(true, juce::dontSendNotification);
    leslieModelBox.setSelectedId(proc.getLeslieModel() + 1, juce::dontSendNotification);
    const bool open = proc.isLeslieOpen();
    leslieOpenToggle.setToggleState(open, juce::dontSendNotification);
    leslieOpenToggle.setButtonText(open ? "OPEN" : "CLOSED");
  }

  void changeListenerCallback(juce::ChangeBroadcaster *source) override {
    if (source == &Fanfare::ControllerProfile::get())
      rebuildCcProfileBox();
  }

  void rebuildCcProfileBox() {
    proc.refreshCustomCcMaps();
    ccProfileBox.clear(juce::dontSendNotification);
    // Auto consults the player's own controller profile first (set by
    // loading a keyboard template); show whose row is in the driver's seat.
    juce::String autoLabel = "CC: Auto (CK88+All)";
    const auto &cp = Fanfare::ControllerProfile::get();
    if (cp.drawbarRowValid()) {
      const juce::String nm = cp.getName();
      autoLabel = "CC: Auto -> " +
                  (nm.isNotEmpty() ? nm : juce::String("your controller")) +
                  " drawbar row";
    }
    ccProfileBox.addItem(autoLabel, B3OrganProcessor::CcAuto + 1);
    ccProfileBox.addItem(TR_ID("menu:5a43a6c0", "CC: CK88 (77-86)"), B3OrganProcessor::CcCk88 + 1);
    ccProfileBox.addItem(TR_ID("menu:759dff8c", "CC: Faders (21-29)"), B3OrganProcessor::CcFaders + 1);
    ccProfileBox.addItem(TR_ID("menu:087dcf50", "CC: Sound (70-78)"), B3OrganProcessor::CcSound + 1);
    ccProfileBox.addItem(TR_ID("menu:e8384810", "CC: Classic (12-20)"), B3OrganProcessor::CcClassic + 1);
    const auto &maps = proc.getCustomCcMaps();
    if (!maps.empty()) {
      ccProfileBox.addSeparator();
      for (int i = 0; i < (int)maps.size(); ++i)
        ccProfileBox.addItem(TR_ID("menu:89cce850", "CC: ") + maps[(size_t)i].name, 100 + i);
    }
    ccProfileBox.addSeparator();
    ccProfileBox.addItem(TR_ID("menu:850462e3", "+ Learn / Edit Drawbar Map..."), 999);
    syncCcProfileBoxSelection();
  }

  void syncCcProfileBoxSelection() {
    const int prof = proc.ccProfile.load(std::memory_order_relaxed);
    if (prof == B3OrganProcessor::CcCustom) {
      const auto &maps = proc.getCustomCcMaps();
      for (int i = 0; i < (int)maps.size(); ++i) {
        if (maps[(size_t)i].name.equalsIgnoreCase(proc.getCustomCcMapName())) {
          ccProfileBox.setSelectedId(100 + i, juce::dontSendNotification);
          return;
        }
      }
    }
    ccProfileBox.setSelectedId(juce::jlimit(0, 4, prof) + 1,
                               juce::dontSendNotification);
  }

  void showDrawbarMapDialog() {
    juce::Component::SafePointer<B3OrganComponent> safeThis(this);
    auto *dlg = new FanfareB3::Ui::B3DrawbarMapDialog(proc, [safeThis] {
      if (safeThis) {
        const auto &curName = safeThis->proc.getCustomCcMapName();
        for (const auto &m : safeThis->proc.getCustomCcMaps()) {
          if (m.name.equalsIgnoreCase(curName)) {
            for (int i = 0; i < 9; ++i)
              if (m.ccs[(size_t)i] >= 0 && m.ccs[(size_t)i] <= 127)
                safeThis->slotRef.allowCC(m.ccs[(size_t)i]);
            break;
          }
        }
        safeThis->rebuildCcProfileBox();
        safeThis->syncFromProcessor();
      }
    });
    auto &box = juce::CallOutBox::launchAsynchronously(
        std::unique_ptr<juce::Component>(dlg),
        ccProfileBox.getScreenBounds(),
        this);
    box.setDismissalMouseClicksAreAlwaysConsumed(true);
  }

  void syncFromProcessor() {
    if (proc.getCurrentPresetIndex() >= 0)
      presetBox.setSelectedId(proc.getCurrentPresetIndex() + 1,
                              juce::dontSendNotification);
    syncCcProfileBoxSelection();
    invertToggle.setToggleState(proc.invertDrawbars.load(std::memory_order_relaxed),
                                juce::dontSendNotification);
    octaveUpToggle.setToggleState(proc.octaveUp.load(std::memory_order_relaxed),
                                  juce::dontSendNotification);
    const bool pkOn = proc.presetKeysEnabled.load(std::memory_order_relaxed);
    presetKeysToggle.setToggleState(pkOn, juce::dontSendNotification);
    storePresetKeyBtn.setEnabled(pkOn);
    storePresetKeyBtn.setToggleState(proc.presetKeyStoreArmed.load(std::memory_order_relaxed),
                                     juce::dontSendNotification);
    cc64LeslieToggle.setToggleState(
        proc.sustainControlsLeslie.load(std::memory_order_relaxed),
        juce::dontSendNotification);

    percOnToggle.setToggleState(proc.percOn.load(), juce::dontSendNotification);
    percSoftToggle.setToggleState(proc.percSoft.load(), juce::dontSendNotification);
    percFastToggle.setToggleState(proc.percFast.load(), juce::dontSendNotification);
    percThirdToggle.setToggleState(proc.percThird.load(), juce::dontSendNotification);

    const int sm = proc.scannerMode.load();
    for (int i = 0; i < 7; ++i)
      scannerButtons[(size_t)i]->setToggleState(sm == i, juce::dontSendNotification);
    scannerDial.repaint();
    scannerDepthSlider.setValue(proc.scannerDepth.load(), juce::dontSendNotification);

    driveKnob.setValue(valueToCentered(proc.drive.load(), kDriveC, kDriveMax), juce::dontSendNotification);
    if (!driveTypeBox.isPopupActive())
      driveTypeBox.setSelectedId(proc.driveType.load() + 1, juce::dontSendNotification);
    toneKnob.setValue(valueToCentered(proc.tone.load(), kToneC, 1.0), juce::dontSendNotification);
    clickKnob.setValue(valueToCentered(proc.clickDepth.load(), kClickC, 1.0), juce::dontSendNotification);
    leakKnob.setValue(valueToCentered(proc.leakage.load(), kLeakC, kLeakMax), juce::dontSendNotification);
    volKnob.setValue(valueToCentered(proc.volume.load(), kVolC, 1.0), juce::dontSendNotification);
    swellSlider.setValue(proc.swell.load(), juce::dontSendNotification);

    syncLeslieButtons();
    const bool armed = proc.presetKeyStoreArmed.load(std::memory_order_relaxed);
    if (storePresetKeyBtn.getToggleState() != armed)
      storePresetKeyBtn.setToggleState(armed, juce::dontSendNotification);
    leslieBypassToggle.setToggleState(proc.leslieBypass.load(), juce::dontSendNotification);
    roomMixSlider.setValue(valueToCentered(proc.roomMix.load(), kRoomC, 1.0), juce::dontSendNotification);
    leslieChorusSlider.setValue(valueToCentered(proc.leslieChorus.load(), kChorusC, 1.0), juce::dontSendNotification);
    leslieWarmthSlider.setValue(valueToCentered(proc.leslieWarmth.load(), kWarmC, 1.0), juce::dontSendNotification);
    micSpreadSlider.setValue(valueToCentered(proc.micSpread.load(), kSpreadC, 1.0), juce::dontSendNotification);

    eqLowKnob.setValue(proc.eqLowDb.load(), juce::dontSendNotification);
    eqMidKnob.setValue(proc.eqMidDb.load(), juce::dontSendNotification);
    eqHighKnob.setValue(proc.eqHighDb.load(), juce::dontSendNotification);
    compKnob.setValue(proc.compAmount.load(), juce::dontSendNotification);
    revKnob.setValue(proc.reverbMix.load(), juce::dontSendNotification);
    delayKnob.setValue(valueToCentered(proc.delayMix.load(), kDelayC, kDelayMax), juce::dontSendNotification);
    refreshExtPluginLabels();

    refreshRegistrationBadge();
    drawbarStrip.repaint();
    leslieDisplay.repaint();
  }

  void timerCallback() override {
    refreshRegistrationBadge();

    // Sync hardware MIDI CCs (drawbars, swell, volume, mod wheel -> Leslie,
    // and all MIDI-learned knobs/sliders/toggles) to the UI without fighting
    // whichever control the user is actively dragging.
    auto syncSlider = [](juce::Slider &s, double target) {
      if (!s.isMouseButtonDown() && std::abs(s.getValue() - target) > 0.004)
        s.setValue(target, juce::dontSendNotification);
    };
    syncSlider(swellSlider, proc.swell.load(std::memory_order_relaxed));
    syncSlider(volKnob, valueToCentered(proc.volume.load(std::memory_order_relaxed), kVolC, 1.0));
    syncSlider(driveKnob, valueToCentered(proc.drive.load(std::memory_order_relaxed), kDriveC, kDriveMax));
    syncSlider(toneKnob, valueToCentered(proc.tone.load(std::memory_order_relaxed), kToneC, 1.0));
    syncSlider(clickKnob, valueToCentered(proc.clickDepth.load(std::memory_order_relaxed), kClickC, 1.0));
    syncSlider(leakKnob, valueToCentered(proc.leakage.load(std::memory_order_relaxed), kLeakC, kLeakMax));
    syncSlider(scannerDepthSlider, proc.scannerDepth.load(std::memory_order_relaxed));
    syncSlider(roomMixSlider, valueToCentered(proc.roomMix.load(std::memory_order_relaxed), kRoomC, 1.0));
    syncSlider(micSpreadSlider, valueToCentered(proc.micSpread.load(std::memory_order_relaxed), kSpreadC, 1.0));
    syncSlider(leslieChorusSlider, valueToCentered(proc.leslieChorus.load(std::memory_order_relaxed), kChorusC, 1.0));
    syncSlider(leslieWarmthSlider, valueToCentered(proc.leslieWarmth.load(std::memory_order_relaxed), kWarmC, 1.0));
    syncSlider(eqLowKnob, proc.eqLowDb.load(std::memory_order_relaxed));
    syncSlider(eqMidKnob, proc.eqMidDb.load(std::memory_order_relaxed));
    syncSlider(eqHighKnob, proc.eqHighDb.load(std::memory_order_relaxed));
    syncSlider(compKnob, proc.compAmount.load(std::memory_order_relaxed));
    syncSlider(revKnob, proc.reverbMix.load(std::memory_order_relaxed));
    syncSlider(delayKnob, valueToCentered(proc.delayMix.load(std::memory_order_relaxed), kDelayC, kDelayMax));

    const bool byp = proc.leslieBypass.load(std::memory_order_relaxed);
    if (leslieBypassToggle.getToggleState() != byp)
      leslieBypassToggle.setToggleState(byp, juce::dontSendNotification);
    const bool pOn = proc.percOn.load(std::memory_order_relaxed);
    if (percOnToggle.getToggleState() != pOn)
      percOnToggle.setToggleState(pOn, juce::dontSendNotification);

    syncLeslieButtons();
    const bool armed = proc.presetKeyStoreArmed.load(std::memory_order_relaxed);
    if (storePresetKeyBtn.getToggleState() != armed)
      storePresetKeyBtn.setToggleState(armed, juce::dontSendNotification);
    if (!drawbarStrip.isUserDragging())
      drawbarStrip.repaint();
    leslieDisplay.repaint();
    halfMoonSwitch.tick();
    waterfallManual.tick();

    // Smooth analog VU needle ballistics (fast attack, warm mechanical decay)
    const float pkL = juce::jlimit(0.0f, 1.0f, std::sqrt(proc.getOutputPeakL()));
    const float pkR = juce::jlimit(0.0f, 1.0f, std::sqrt(proc.getOutputPeakR()));
    const float pkM = juce::jmax(pkL, pkR);
    auto stepVu = [](float &cur, float tgt) {
      cur = (tgt > cur) ? (cur + (tgt - cur) * 0.45f) : (cur * 0.84f);
      if (cur < 0.002f) cur = 0.0f;
    };
    const float prevL = vuSmoothL, prevR = vuSmoothR, prevM = vuSmoothMain;
    stepVu(vuSmoothL, pkL);
    stepVu(vuSmoothR, pkR);
    stepVu(vuSmoothMain, pkM);
    if (std::abs(vuSmoothL - prevL) > 0.002f ||
        std::abs(vuSmoothR - prevR) > 0.002f ||
        std::abs(vuSmoothMain - prevM) > 0.002f) {
      repaint(consoleRect.withHeight(consoleRect.getHeight() * 38 / 100));
    }
    if (!meterRect.isEmpty())
      repaint(meterRect);
  }

  Fanfare::OverlayDragger overlayDragger;

  JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(B3OrganComponent)
};
