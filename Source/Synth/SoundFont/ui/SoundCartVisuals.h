#pragma once

#include <JuceHeader.h>
#include "../../../I18n.h"
#include <cmath>
#include "RealisticLogoData.h"

namespace Fanfare {

class SoundCartLookAndFeel : public juce::LookAndFeel_V4 {
public:
    void drawLinearSlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPos, float /*minSliderPos*/, float /*maxSliderPos*/,
                          const juce::Slider::SliderStyle style, juce::Slider& slider) override {
        const auto accent = slider.findColour(juce::Slider::trackColourId);
        if (style == juce::Slider::LinearHorizontal) {
            const float cy = static_cast<float>(y) + static_cast<float>(height) * 0.5f;
            const float left = static_cast<float>(x) + 7.0f;
            const float right = static_cast<float>(x + width) - 7.0f;
            const float trackW = juce::jmax(12.0f, right - left);
            const float pos = juce::jlimit(left, right, sliderPos);

            const juce::Rectangle<float> slot(left, cy - 2.5f, trackW, 5.0f);
            g.setColour(juce::Colour(0xFF0A0D12));
            g.fillRoundedRectangle(slot, 2.5f);
            g.setColour(juce::Colours::white.withAlpha(0.08f));
            g.drawRoundedRectangle(slot, 2.5f, 0.8f);

            const bool centered = slider.getProperties().getWithDefault("centeredFill", false);
            if (centered) {
                const float mid = left + trackW * 0.5f;
                const float fStart = juce::jmin(mid, pos);
                const float fEnd = juce::jmax(mid, pos);
                if (fEnd - fStart > 1.0f) {
                    g.setColour(accent.withAlpha(0.85f));
                    g.fillRoundedRectangle(fStart, cy - 1.5f, fEnd - fStart, 3.0f, 1.5f);
                }
            } else if (pos - left > 1.0f) {
                g.setColour(accent.withAlpha(0.85f));
                g.fillRoundedRectangle(left, cy - 1.5f, pos - left, 3.0f, 1.5f);
            }

            const juce::Rectangle<float> cap(pos - 5.0f, cy - 7.0f, 10.0f, 14.0f);
            g.setColour(juce::Colour(0xFF28303B));
            g.fillRoundedRectangle(cap, 2.5f);
            g.setColour(juce::Colours::white.withAlpha(0.24f));
            g.drawRoundedRectangle(cap, 2.5f, 0.8f);
            g.setColour(accent.brighter(0.35f));
            g.fillRect(pos - 1.0f, cy - 4.5f, 2.0f, 9.0f);
            return;
        }
        if (style != juce::Slider::LinearVertical) {
            LookAndFeel_V4::drawLinearSlider(g, x, y, width, height, sliderPos, 0, 0, style, slider);
            return;
        }

        const float cx = static_cast<float>(x) + static_cast<float>(width) * 0.5f;
        const float top = static_cast<float>(y) + 6.0f;
        const float bottom = static_cast<float>(y + height) - 6.0f;
        const float trackH = juce::jmax(10.0f, bottom - top);
        const float pos = juce::jlimit(top, bottom, sliderPos);

        // Tick marks along both sides of the slot
        g.setColour(juce::Colours::white.withAlpha(0.14f));
        for (int t = 0; t <= 4; ++t) {
            const float ty = top + (trackH * static_cast<float>(t)) / 4.0f;
            const float len = (t == 0 || t == 2 || t == 4) ? 5.0f : 3.0f;
            g.drawLine(cx - 8.0f, ty, cx - 8.0f + len, ty, 1.0f);
            g.drawLine(cx + 8.0f - len, ty, cx + 8.0f, ty, 1.0f);
        }

        // Recessed fader slot
        const juce::Rectangle<float> slot(cx - 2.5f, top, 5.0f, trackH);
        g.setColour(juce::Colour(0xFF0A0D12));
        g.fillRoundedRectangle(slot, 2.5f);
        g.setColour(juce::Colours::white.withAlpha(0.08f));
        g.drawRoundedRectangle(slot, 2.5f, 0.8f);

        // Illuminated value fill from bottom up to cap
        if (bottom - pos > 1.0f) {
            const juce::Rectangle<float> fill(cx - 1.5f, pos, 3.0f, bottom - pos);
            g.setColour(accent.withAlpha(0.85f));
            g.fillRoundedRectangle(fill, 1.5f);
        }

        // Machined fader cap with center LED line
        const juce::Rectangle<float> cap(cx - 9.0f, pos - 5.5f, 18.0f, 11.0f);
        g.setColour(juce::Colours::black.withAlpha(0.55f));
        g.fillRoundedRectangle(cap.translated(0.0f, 1.5f), 2.5f);
        g.setColour(juce::Colour(0xFF28303B));
        g.fillRoundedRectangle(cap, 2.5f);
        g.setColour(juce::Colours::white.withAlpha(0.22f));
        g.drawRoundedRectangle(cap, 2.5f, 0.8f);
        g.setColour(accent.brighter(0.35f));
        g.fillRect(cx - 6.0f, pos - 1.0f, 12.0f, 2.0f);
    }

    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPosProportional, float rotaryStartAngle,
                          float rotaryEndAngle, juce::Slider& slider) override {
        const auto accent = slider.findColour(juce::Slider::rotarySliderFillColourId);
        const auto bounds = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                                   static_cast<float>(width), static_cast<float>(height))
                                .reduced(2.0f);
        const float outerR = juce::jmin(bounds.getWidth(), bounds.getHeight()) * 0.5f;
        const auto centre = bounds.getCentre();
        const float angle = rotaryStartAngle +
                            sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);

        // 11 calibrated outer dial ticks around the perimeter
        if (outerR >= 14.0f) {
            const float tickInner = outerR * 0.85f;
            const float tickOuterMaj = outerR * 0.99f;
            const float tickOuterMin = outerR * 0.94f;
            for (int t = 0; t <= 10; ++t) {
                const float frac = static_cast<float>(t) / 10.0f;
                const float ta = rotaryStartAngle + frac * (rotaryEndAngle - rotaryStartAngle);
                const float sa = std::sin(ta);
                const float ca = -std::cos(ta);
                const bool isMajor = (t == 0 || t == 5 || t == 10);
                const float tOut = isMajor ? tickOuterMaj : tickOuterMin;
                g.setColour(isMajor ? juce::Colours::white.withAlpha(0.42f)
                                    : juce::Colours::white.withAlpha(0.20f));
                g.drawLine(centre.x + sa * tickInner, centre.y + ca * tickInner,
                           centre.x + sa * tOut, centre.y + ca * tOut,
                           isMajor ? 1.35f : 0.95f);
            }
        }

        // Outer track arc
        const float arcR = outerR * 0.77f;
        juce::Path bgArc;
        bgArc.addCentredArc(centre.x, centre.y, arcR, arcR, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
        g.setColour(juce::Colour(0xFF0E131A));
        g.strokePath(bgArc, juce::PathStrokeType(2.8f, juce::PathStrokeType::curved,
                                                 juce::PathStrokeType::rounded));

        // Active value arc (with subtle outer glow)
        if (sliderPosProportional > 0.002f) {
            juce::Path valArc;
            valArc.addCentredArc(centre.x, centre.y, arcR, arcR, 0.0f, rotaryStartAngle, angle, true);
            g.setColour(accent.withAlpha(0.22f));
            g.strokePath(valArc, juce::PathStrokeType(5.2f, juce::PathStrokeType::curved,
                                                      juce::PathStrokeType::rounded));
            g.setColour(accent);
            g.strokePath(valArc, juce::PathStrokeType(2.8f, juce::PathStrokeType::curved,
                                                      juce::PathStrokeType::rounded));
        }

        // Machined brushed hardware cap with drop shadow
        const float capR = juce::jmax(5.5f, arcR - 3.6f);
        g.setColour(juce::Colours::black.withAlpha(0.55f));
        g.fillEllipse(centre.x - capR, centre.y - capR + 1.4f, capR * 2.0f, capR * 2.0f);
        juce::ColourGradient capGrad(juce::Colour(0xFF333D4C), centre.x, centre.y - capR,
                                     juce::Colour(0xFF161B23), centre.x, centre.y + capR, false);
        g.setFillType(capGrad);
        g.fillEllipse(centre.x - capR, centre.y - capR, capR * 2.0f, capR * 2.0f);

        // 24-tick subtle inner knurled collar
        if (capR >= 10.0f) {
            const float kIn = capR * 0.80f;
            const float kOut = capR * 0.94f;
            g.setColour(juce::Colours::white.withAlpha(0.08f));
            for (int k = 0; k < 24; ++k) {
                const float ka = (juce::MathConstants<float>::twoPi * static_cast<float>(k)) / 24.0f;
                g.drawLine(centre.x + std::sin(ka) * kIn, centre.y - std::cos(ka) * kIn,
                           centre.x + std::sin(ka) * kOut, centre.y - std::cos(ka) * kOut, 0.8f);
            }
        }

        // Crisp bevel ring
        g.setColour(juce::Colours::white.withAlpha(0.18f));
        g.drawEllipse(centre.x - capR, centre.y - capR, capR * 2.0f, capR * 2.0f, 0.9f);

        // Pointer needle + center pivot dot
        const float pInner = capR * 0.22f;
        const float pOuter = capR * 0.86f;
        const float sinA = std::sin(angle);
        const float cosA = -std::cos(angle);
        g.setColour(juce::Colours::white.withAlpha(0.92f));
        g.drawLine(centre.x + sinA * pInner, centre.y + cosA * pInner,
                   centre.x + sinA * pOuter, centre.y + cosA * pOuter, 2.0f);

        const float dotR = juce::jlimit(1.6f, 2.8f, capR * 0.14f);
        g.setColour(accent.brighter(0.25f));
        g.fillEllipse(centre.x - dotR, centre.y - dotR, dotR * 2.0f, dotR * 2.0f);
    }
};

inline void paintAdsrCurve(juce::Graphics& g, juce::Rectangle<float> box,
                           float attack, float decay, float sustain, float release,
                           juce::Colour accent) {
    if (box.getWidth() < 24.0f || box.getHeight() < 16.0f)
        return;

    g.setColour(juce::Colour(0xFF0B0E14));
    g.fillRoundedRectangle(box, 4.0f);
    g.setColour(juce::Colours::white.withAlpha(0.08f));
    g.drawRoundedRectangle(box.reduced(0.5f), 4.0f, 1.0f);

    const auto inner = box.reduced(6.0f, 5.0f);
    const float w = inner.getWidth();
    const float h = inner.getHeight();
    const float x0 = inner.getX();
    const float yBot = inner.getBottom();
    const float yTop = inner.getY();

    const float aW = (0.04f + 0.28f * juce::jlimit(0.0f, 1.0f, attack)) * w;
    const float dW = (0.05f + 0.28f * juce::jlimit(0.0f, 1.0f, decay)) * w;
    const float rW = (0.06f + 0.28f * juce::jlimit(0.0f, 1.0f, release)) * w;
    const float susW = juce::jmax(8.0f, w - aW - dW - rW);
    const float ySus = yBot - juce::jlimit(0.0f, 1.0f, sustain) * h;

    juce::Path curve;
    curve.startNewSubPath(x0, yBot);
    curve.lineTo(x0 + aW, yTop);
    curve.lineTo(x0 + aW + dW, ySus);
    curve.lineTo(x0 + aW + dW + susW, ySus);
    curve.lineTo(x0 + w, yBot);

    juce::Path fill = curve;
    fill.closeSubPath();
    g.setColour(accent.withAlpha(0.14f));
    g.fillPath(fill);

    g.setColour(accent.withAlpha(0.92f));
    g.strokePath(curve, juce::PathStrokeType(1.75f, juce::PathStrokeType::curved,
                                               juce::PathStrokeType::rounded));

    // Draggable envelope points: 0 = Attack peak, 1 = Decay/Sustain knee, 2 = Release knee
    const std::array<juce::Point<float>, 3> handles = {{
        {x0 + aW, yTop},
        {x0 + aW + dW, ySus},
        {x0 + aW + dW + susW, ySus}
    }};
    for (const auto& pt : handles) {
        g.setColour(accent.withAlpha(0.28f));
        g.fillEllipse(pt.x - 5.0f, pt.y - 5.0f, 10.0f, 10.0f);
        g.setColour(accent.brighter(0.4f));
        g.fillEllipse(pt.x - 2.8f, pt.y - 2.8f, 5.6f, 5.6f);
    }
}

inline int hitTestAdsrPoint(juce::Rectangle<float> box, juce::Point<float> pt,
                            float attack, float decay, float sustain, float release) {
    if (!box.contains(pt))
        return -1;
    const auto inner = box.reduced(6.0f, 5.0f);
    const float w = inner.getWidth();
    const float h = inner.getHeight();
    const float x0 = inner.getX();
    const float yBot = inner.getBottom();
    const float yTop = inner.getY();
    const float aW = (0.04f + 0.28f * juce::jlimit(0.0f, 1.0f, attack)) * w;
    const float dW = (0.05f + 0.28f * juce::jlimit(0.0f, 1.0f, decay)) * w;
    const float rW = (0.06f + 0.28f * juce::jlimit(0.0f, 1.0f, release)) * w;
    const float susW = juce::jmax(8.0f, w - aW - dW - rW);
    const float ySus = yBot - juce::jlimit(0.0f, 1.0f, sustain) * h;
    const std::array<juce::Point<float>, 3> handles = {{
        {x0 + aW, yTop},
        {x0 + aW + dW, ySus},
        {x0 + aW + dW + susW, ySus}
    }};
    int best = -1;
    float bestDist = 14.0f;
    for (int i = 0; i < 3; ++i) {
        const float d = pt.getDistanceFrom(handles[(size_t)i]);
        if (d < bestDist) {
            bestDist = d;
            best = i;
        }
    }
    return best;
}

inline void paintEqResponseCurve(juce::Graphics& g, juce::Rectangle<float> box,
                                 float lowHz, float lowDb,
                                 float midHz, float midDb,
                                 float highHz, float highDb,
                                 juce::Colour accent) {
    if (box.getWidth() < 40.0f || box.getHeight() < 20.0f)
        return;

    g.setColour(juce::Colour(0xFF0B0E14));
    g.fillRoundedRectangle(box, 4.0f);
    g.setColour(juce::Colours::white.withAlpha(0.08f));
    g.drawRoundedRectangle(box.reduced(0.5f), 4.0f, 1.0f);

    const auto inner = box.reduced(6.0f, 5.0f);
    const float x0 = inner.getX();
    const float w = inner.getWidth();
    const float yMid = inner.getCentreY();
    const float halfH = inner.getHeight() * 0.45f;

    // 0 dB center line
    g.setColour(juce::Colours::white.withAlpha(0.12f));
    g.drawHorizontalLine(juce::roundToInt(yMid), x0, inner.getRight());

    auto dbAt = [&](float freq) {
        const float lf = std::log2(juce::jmax(20.0f, freq));
        const float lowContrib = lowDb / (1.0f + std::exp((lf - std::log2(lowHz)) * 2.2f));
        const float midDist = (lf - std::log2(midHz)) * 1.4f;
        const float midContrib = midDb * std::exp(-midDist * midDist);
        const float highContrib = highDb / (1.0f + std::exp((std::log2(highHz) - lf) * 2.2f));
        return juce::jlimit(-13.5f, 13.5f, lowContrib + midContrib + highContrib);
    };

    auto freqToX = [&](float f) {
        const float u = (std::log10(juce::jlimit(25.0f, 18000.0f, f)) - std::log10(25.0f)) /
                        (std::log10(18000.0f) - std::log10(25.0f));
        return x0 + u * w;
    };

    juce::Path resp;
    constexpr int kSteps = 56;
    for (int s = 0; s <= kSteps; ++s) {
        const float u = static_cast<float>(s) / static_cast<float>(kSteps);
        const float f = 25.0f * std::pow(18000.0f / 25.0f, u);
        const float px = x0 + u * w;
        const float py = yMid - (dbAt(f) / 12.0f) * halfH;
        if (s == 0)
            resp.startNewSubPath(px, py);
        else
            resp.lineTo(px, py);
    }

    juce::Path fill = resp;
    fill.lineTo(inner.getRight(), yMid);
    fill.lineTo(x0, yMid);
    fill.closeSubPath();
    g.setColour(accent.withAlpha(0.16f));
    g.fillPath(fill);

    g.setColour(accent.withAlpha(0.95f));
    g.strokePath(resp, juce::PathStrokeType(1.8f, juce::PathStrokeType::curved,
                                              juce::PathStrokeType::rounded));

    // Band dots
    const std::array<std::pair<float, float>, 3> pts = {
        std::pair<float, float>{lowHz, lowDb},
        std::pair<float, float>{midHz, midDb},
        std::pair<float, float>{highHz, highDb}};
    for (int i = 0; i < 3; ++i) {
        const float dx = freqToX(pts[(size_t)i].first);
        const float dy = yMid - (juce::jlimit(-12.0f, 12.0f, pts[(size_t)i].second) / 12.0f) * halfH;
        g.setColour(accent.withAlpha(0.28f));
        g.fillEllipse(dx - 5.5f, dy - 5.5f, 11.0f, 11.0f);
        g.setColour(accent.brighter(0.4f));
        g.fillEllipse(dx - 3.2f, dy - 3.2f, 6.4f, 6.4f);
    }
}

inline int hitTestEqBand(juce::Rectangle<float> box, juce::Point<float> pt,
                         float lowHz, float lowDb,
                         float midHz, float midDb,
                         float highHz, float highDb) {
    if (!box.contains(pt))
        return -1;
    const auto inner = box.reduced(6.0f, 5.0f);
    const float x0 = inner.getX();
    const float w = inner.getWidth();
    const float yMid = inner.getCentreY();
    const float halfH = inner.getHeight() * 0.45f;
    auto freqToX = [&](float f) {
        const float u = (std::log10(juce::jlimit(25.0f, 18000.0f, f)) - std::log10(25.0f)) /
                        (std::log10(18000.0f) - std::log10(25.0f));
        return x0 + u * w;
    };
    const std::array<std::pair<float, float>, 3> pts = {
        std::pair<float, float>{lowHz, lowDb},
        std::pair<float, float>{midHz, midDb},
        std::pair<float, float>{highHz, highDb}};
    int best = -1;
    float bestDist = 14.0f;
    for (int i = 0; i < 3; ++i) {
        const float dx = freqToX(pts[(size_t)i].first);
        const float dy = yMid - (juce::jlimit(-12.0f, 12.0f, pts[(size_t)i].second) / 12.0f) * halfH;
        const float d = pt.getDistanceFrom({dx, dy});
        if (d < bestDist) {
            bestDist = d;
            best = i;
        }
    }
    return best;
}

inline std::pair<float, float> eqPointToFreqGain(juce::Rectangle<float> box, juce::Point<float> pt,
                                                  float minHz, float maxHz) {
    const auto inner = box.reduced(6.0f, 5.0f);
    const float u = juce::jlimit(0.0f, 1.0f, (pt.x - inner.getX()) / juce::jmax(1.0f, inner.getWidth()));
    const float f = juce::jlimit(minHz, maxHz, 25.0f * std::pow(18000.0f / 25.0f, u));
    const float halfH = juce::jmax(1.0f, inner.getHeight() * 0.45f);
    const float db = juce::jlimit(-12.0f, 12.0f, ((inner.getCentreY() - pt.y) / halfH) * 12.0f);
    return {f, db};
}

inline void paintRackEars(juce::Graphics& g, juce::Rectangle<float> rackBounds, float earWidth = 22.0f) {
    auto drawEar = [&](juce::Rectangle<float> ear, bool isLeft) {
        juce::ColourGradient metal(juce::Colour(0xFF282E36), ear.getX(), ear.getY(),
                                   juce::Colour(0xFF14181E), ear.getRight(), ear.getY(), false);
        g.setGradientFill(metal);
        g.fillRoundedRectangle(ear, 4.0f);
        g.setColour(juce::Colours::black.withAlpha(0.55f));
        g.drawRoundedRectangle(ear.reduced(0.5f), 4.0f, 1.0f);

        // Two mounting slots + machined pull handle highlight
        const float slotW = 10.0f;
        const float slotH = 5.5f;
        for (float yFrac : {0.14f, 0.86f}) {
            auto slot = juce::Rectangle<float>(slotW, slotH)
                            .withCentre({ear.getCentreX(), ear.getY() + ear.getHeight() * yFrac});
            g.setColour(juce::Colour(0xFF07090C));
            g.fillRoundedRectangle(slot, 2.5f);
            g.setColour(juce::Colours::white.withAlpha(0.14f));
            g.drawRoundedRectangle(slot, 2.5f, 0.8f);
        }

        // Subtle chrome rack handle bar
        auto handle = ear.reduced(6.5f, ear.getHeight() * 0.24f);
        juce::ColourGradient chrome(juce::Colour(0xFF5D6672), handle.getX(), handle.getY(),
                                    juce::Colour(0xFF22272F), handle.getRight(), handle.getY(), false);
        g.setGradientFill(chrome);
        g.fillRoundedRectangle(handle, 3.5f);
        g.setColour(juce::Colours::white.withAlpha(isLeft ? 0.25f : 0.16f));
        g.drawRoundedRectangle(handle.reduced(0.5f), 3.5f, 0.8f);
    };

    drawEar(rackBounds.withWidth(earWidth), true);
    drawEar(rackBounds.withLeft(rackBounds.getRight() - earWidth), false);
}

inline void paintLcdScope(juce::Graphics& g, juce::Rectangle<float> box,
                          const float* samples, int count,
                          juce::Colour accent, bool active) {
    // Deep dark recessed LCD glass
    juce::ColourGradient bg(juce::Colour(0xFF060B11), box.getX(), box.getY(),
                            juce::Colour(0xFF0C1520), box.getX(), box.getBottom(), false);
    g.setGradientFill(bg);
    g.fillRoundedRectangle(box, 4.0f);

    // Subtle oscilloscope grid
    g.setColour(accent.withAlpha(active ? 0.11f : 0.05f));
    const float midY = box.getCentreY();
    g.drawHorizontalLine(juce::roundToInt(midY), box.getX() + 2.0f, box.getRight() - 2.0f);
    for (int i = 1; i < 4; ++i) {
        const float gx = box.getX() + (box.getWidth() * (float)i) / 4.0f;
        g.drawVerticalLine(juce::roundToInt(gx), box.getY() + 2.0f, box.getBottom() - 2.0f);
    }

    // Live audio waveform (symmetric filled + bright trace)
    if (samples != nullptr && count > 2) {
        const auto inner = box.reduced(3.0f, 4.0f);
        const float halfH = inner.getHeight() * 0.46f;
        juce::Path wave;
        juce::Path envFill;
        float energy = 0.0f;
        for (int i = 0; i < count; ++i) {
            const float x = inner.getX() + (inner.getWidth() * (float)i) / (float)(count - 1);
            const float v = juce::jlimit(-1.0f, 1.0f, samples[i] * 1.65f);
            energy = juce::jmax(energy, std::abs(v));
            const float y = midY - v * halfH;
            if (i == 0) {
                wave.startNewSubPath(x, y);
                envFill.startNewSubPath(x, midY);
            } else {
                wave.lineTo(x, y);
            }
            envFill.lineTo(x, y);
        }
        envFill.lineTo(inner.getRight(), midY);
        envFill.closeSubPath();

        const auto traceCol = active ? accent : accent.withAlpha(0.28f);
        if (energy > 0.004f) {
            g.setColour(traceCol.withAlpha(0.22f));
            g.fillPath(envFill);
            g.setColour(traceCol.withAlpha(0.32f));
            g.strokePath(wave, juce::PathStrokeType(3.0f, juce::PathStrokeType::curved,
                                                    juce::PathStrokeType::rounded));
            g.setColour(traceCol.brighter(0.35f));
            g.strokePath(wave, juce::PathStrokeType(1.35f, juce::PathStrokeType::curved,
                                                    juce::PathStrokeType::rounded));
        } else {
            g.setColour(traceCol.withAlpha(active ? 0.55f : 0.22f));
            g.drawHorizontalLine(juce::roundToInt(midY), inner.getX(), inner.getRight());
        }
    }

    // Top diagonal glass reflection
    juce::Path gloss;
    gloss.addRoundedRectangle(box.getX() + 1.0f, box.getY() + 1.0f,
                              box.getWidth() - 2.0f, box.getHeight() * 0.34f, 3.0f);
    g.setColour(juce::Colours::white.withAlpha(0.055f));
    g.fillPath(gloss);

    g.setColour(juce::Colours::black.withAlpha(0.85f));
    g.drawRoundedRectangle(box.reduced(0.5f), 4.0f, 1.2f);
}

inline void paintMiniAnalogVu(juce::Graphics& g, juce::Rectangle<float> box,
                              float peakLinear, bool active) {
    // Warm backlit cream/amber analog VU face
    juce::ColourGradient face(active ? juce::Colour(0xFFF6DFAB) : juce::Colour(0xFF4A4234),
                              box.getCentreX(), box.getY(),
                              active ? juce::Colour(0xFFD5A65A) : juce::Colour(0xFF2E281F),
                              box.getCentreX(), box.getBottom(), true);
    g.setGradientFill(face);
    g.fillRoundedRectangle(box, 4.0f);

    const float cx = box.getCentreX();
    const float pivotY = box.getBottom() + box.getHeight() * 0.14f;
    const float radius = box.getHeight() * 0.86f;
    const float startAng = -0.82f;
    const float endAng = 0.82f;
    const float redAng = 0.34f;

    // Scale arc (dark brown + red overload zone)
    juce::Path scaleArc;
    scaleArc.addCentredArc(cx, pivotY, radius, radius, 0.0f, startAng, redAng, true);
    g.setColour(juce::Colour(0xFF2B2114).withAlpha(active ? 0.85f : 0.45f));
    g.strokePath(scaleArc, juce::PathStrokeType(1.1f));

    juce::Path redArc;
    redArc.addCentredArc(cx, pivotY, radius, radius, 0.0f, redAng, endAng, true);
    g.setColour(juce::Colour(0xFFC62828).withAlpha(active ? 0.92f : 0.40f));
    g.strokePath(redArc, juce::PathStrokeType(1.6f));

    // Calibrated tick marks
    for (int t = 0; t <= 8; ++t) {
        const float u = (float)t / 8.0f;
        const float a = startAng + u * (endAng - startAng);
        const float rIn = radius - ((t % 2 == 0) ? 4.5f : 2.8f);
        const float rOut = radius + 1.0f;
        g.setColour(a >= redAng ? juce::Colour(0xFFC62828).withAlpha(active ? 0.9f : 0.35f)
                                : juce::Colour(0xFF2B2114).withAlpha(active ? 0.78f : 0.35f));
        g.drawLine(cx + std::sin(a) * rIn, pivotY - std::cos(a) * rIn,
                   cx + std::sin(a) * rOut, pivotY - std::cos(a) * rOut, 0.9f);
    }

    // "VU" tiny stamp
    g.setColour(juce::Colour(0xFF3A2C1A).withAlpha(active ? 0.75f : 0.35f));
    g.setFont(juce::Font(juce::FontOptions(8.5f, juce::Font::bold)));
    g.drawText(TR_ID("drawtext:5cb95083", "VU"), box.withTrimmedTop(box.getHeight() * 0.46f), juce::Justification::centred, false);

    // Needle angle from dB (-38 dB .. 0 dB) so 50% headroom still drives lively VU deflection
    const float db = peakLinear > 1e-4f ? juce::Decibels::gainToDecibels(peakLinear) : -48.0f;
    const float norm = active ? juce::jlimit(0.0f, 1.0f, (db + 38.0f) / 38.0f) : 0.0f;
    const float needleAng = startAng + norm * (endAng - startAng);
    const float needleLen = radius + 2.0f;

    juce::Graphics::ScopedSaveState clipState(g);
    juce::Path clip;
    clip.addRoundedRectangle(box.reduced(1.0f), 3.0f);
    g.reduceClipRegion(clip);

    g.setColour(juce::Colour(0xFF1A140D));
    g.drawLine(cx, pivotY, cx + std::sin(needleAng) * needleLen,
               pivotY - std::cos(needleAng) * needleLen, 1.4f);

    // Dark bezel frame
    g.setColour(juce::Colours::black.withAlpha(0.88f));
    g.drawRoundedRectangle(box.reduced(0.5f), 4.0f, 1.3f);
}

inline void paintMasterLedMeter(juce::Graphics& g, juce::Rectangle<float> box,
                                float peakL, float peakR) {
    g.setColour(juce::Colour(0xFF070A0E));
    g.fillRoundedRectangle(box, 3.0f);

    const auto inner = box.reduced(3.0f, 2.5f);
    const float rowH = (inner.getHeight() - 2.0f) * 0.5f;
    constexpr int kSegs = 14;
    const float segGap = 1.5f;
    const float segW = (inner.getWidth() - segGap * (kSegs - 1)) / (float)kSegs;

    auto drawRow = [&](float y, float pk) {
        const float db = pk > 1e-4f ? juce::Decibels::gainToDecibels(pk) : -48.0f;
        const float norm = juce::jlimit(0.0f, 1.0f, (db + 36.0f) / 36.0f);
        const int litCount = juce::roundToInt(norm * (float)kSegs);
        for (int s = 0; s < kSegs; ++s) {
            const float x = inner.getX() + (float)s * (segW + segGap);
            juce::Colour c = s >= 12 ? juce::Colour(0xFFEF5350)
                             : (s >= 9 ? juce::Colour(0xFFFFB74D) : juce::Colour(0xFF4CAF50));
            g.setColour(s < litCount ? c : c.withAlpha(0.14f));
            g.fillRoundedRectangle(x, y, segW, rowH, 1.0f);
        }
    };
    drawRow(inner.getY(), peakL);
    drawRow(inner.getY() + rowH + 2.0f, peakR);

    g.setColour(juce::Colours::white.withAlpha(0.10f));
    g.drawRoundedRectangle(box.reduced(0.5f), 3.0f, 0.8f);
}

/** Retro 1980s Radio Shack "REALISTIC" silver faceplate wordmark (embedded PNG). */
inline void paintRealisticBadge(juce::Graphics& g, juce::Rectangle<float> box) {
    if (box.isEmpty())
        return;
    static const juce::Image logo = juce::ImageCache::getFromMemory(
        kRealisticLogoPng, static_cast<int>(kRealisticLogoPngSize));
    if (logo.isValid()) {
        g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
        g.drawImageWithin(logo,
                          juce::roundToInt(box.getX()), juce::roundToInt(box.getY()),
                          juce::roundToInt(box.getWidth()), juce::roundToInt(box.getHeight()),
                          juce::RectanglePlacement::xLeft | juce::RectanglePlacement::yMid |
                              juce::RectanglePlacement::onlyReduceInSize,
                          false);
        return;
    }
    g.setColour(juce::Colour(0xFFE6ECF2));
    g.setFont(juce::Font(juce::FontOptions(12.5f, juce::Font::bold)).withExtraKerningFactor(0.22f));
    g.drawText(TR_ID("drawtext:a40c3e40", "REALISTIC"), box, juce::Justification::centredLeft, false);
}

/** Smoked-glass vintage cassette deck tape well with spinning toothed reels + live center oscilloscope. */
inline void paintCassetteDeckWell(juce::Graphics& g, juce::Rectangle<float> box,
                                  juce::Colour accent, bool active, bool loaded,
                                  float reelAngleRad, const juce::String& labelText,
                                  const float* scopePts = nullptr, int numScopePts = 0) {
    if (box.isEmpty())
        return;
    juce::Graphics::ScopedSaveState ss(g);
    g.reduceClipRegion(box.toNearestInt());

    // Deep smoked-acrylic recessed tape door cavity
    juce::ColourGradient wellBg(juce::Colour(0xFF0A0D12), box.getX(), box.getY(),
                                juce::Colour(0xFF141922), box.getX(), box.getBottom(), false);
    g.setGradientFill(wellBg);
    g.fillRoundedRectangle(box, 4.0f);

    if (!loaded) {
        // Empty tape well: two subtle metal spindle posts + invite text
        const float cy = box.getCentreY() - 3.0f;
        const float dx = box.getWidth() * 0.22f;
        for (float sx : {box.getCentreX() - dx, box.getCentreX() + dx}) {
            g.setColour(juce::Colour(0xFF2B323D));
            g.fillEllipse(sx - 6.0f, cy - 6.0f, 12.0f, 12.0f);
            g.setColour(juce::Colour(0xFF11151B));
            g.fillEllipse(sx - 2.5f, cy - 2.5f, 5.0f, 5.0f);
        }
        g.setColour(juce::Colours::white.withAlpha(0.28f));
        g.setFont(juce::Font(juce::FontOptions(8.5f, juce::Font::bold)).withExtraKerningFactor(0.10f));
        g.drawText(TR_ID("drawtext:6129b16e", "EMPTY DECK  -  CLICK TO LOAD"), box.withTrimmedTop(box.getHeight() * 0.56f),
                   juce::Justification::centred, false);
    } else {
        // Miniature cassette cartridge inside the well
        const auto shell = box.reduced(5.0f, 4.0f);
        const float dimAlpha = active ? 1.0f : 0.48f;
        g.setColour(juce::Colour(0xFF222730).withAlpha(dimAlpha));
        g.fillRoundedRectangle(shell, 3.0f);
        g.setColour(juce::Colours::white.withAlpha(active ? 0.14f : 0.07f));
        g.drawRoundedRectangle(shell.reduced(0.5f), 3.0f, 0.9f);

        // Top colored cassette paper label stripe
        const float stripH = juce::jlimit(9.0f, 13.0f, shell.getHeight() * 0.26f);
        auto labelBar = shell.withHeight(stripH).reduced(4.0f, 2.0f);
        g.setColour(accent.withAlpha(active ? 0.85f : 0.35f));
        g.fillRoundedRectangle(labelBar, 1.5f);
        g.setColour(juce::Colour(0xFF0C1016).withAlpha(active ? 0.92f : 0.65f));
        g.setFont(juce::Font(juce::FontOptions(7.5f, juce::Font::bold)));
        g.drawText(labelText.toUpperCase(), labelBar.reduced(3.0f, 0.0f),
                   juce::Justification::centredLeft, true);

        // Dark central viewing window between the reels
        const float winTop = labelBar.getBottom() + 3.0f;
        const float winH = juce::jmax(16.0f, shell.getBottom() - winTop - 5.0f);
        auto tapeWin = juce::Rectangle<float>(shell.getX() + 10.0f, winTop,
                                              shell.getWidth() - 20.0f, winH);
        g.setColour(juce::Colour(0xFF0A0D11));
        g.fillRoundedRectangle(tapeWin, 2.5f);

        // Two spinning toothed reels (supply & take-up)
        const float rOuter = juce::jmin(tapeWin.getHeight() * 0.44f, 12.5f);
        const float rHub = rOuter * 0.56f;
        const float cy = tapeWin.getCentreY();
        const float lx = tapeWin.getX() + tapeWin.getWidth() * 0.24f;
        const float rx = tapeWin.getX() + tapeWin.getWidth() * 0.76f;

        // Magnetic brown-black tape pack around the reels
        g.setColour(juce::Colour(0xFF2A1D16).withAlpha(active ? 0.95f : 0.55f));
        g.fillEllipse(lx - rOuter * 1.28f, cy - rOuter * 1.28f, rOuter * 2.56f, rOuter * 2.56f);
        g.fillEllipse(rx - rOuter * 1.08f, cy - rOuter * 1.08f, rOuter * 2.16f, rOuter * 2.16f);

        // Live mini-oscilloscope glowing right across the center tape window between the reels
        const float scopeL = lx + rOuter * 1.15f;
        const float scopeR = rx - rOuter * 1.15f;
        if (scopeR > scopeL + 14.0f) {
            const auto scopeBox = juce::Rectangle<float>(scopeL, tapeWin.getY() + 2.0f,
                                                         scopeR - scopeL, tapeWin.getHeight() - 4.0f);
            g.setColour(juce::Colours::white.withAlpha(0.10f));
            g.drawLine(scopeBox.getX(), cy, scopeBox.getRight(), cy, 0.7f);
            if (active && scopePts != nullptr && numScopePts > 1) {
                juce::Path wave;
                const float halfH = scopeBox.getHeight() * 0.46f;
                const float stepX = scopeBox.getWidth() / (float)(numScopePts - 1);
                for (int i = 0; i < numScopePts; ++i) {
                    const float x = scopeBox.getX() + i * stepX;
                    const float y = cy - juce::jlimit(-1.0f, 1.0f, scopePts[i] * 2.6f) * halfH;
                    if (i == 0) wave.startNewSubPath(x, y);
                    else wave.lineTo(x, y);
                }
                const auto waveCol = juce::Colour(0xFF64D8FF);
                g.setColour(waveCol.withAlpha(0.28f));
                g.strokePath(wave, juce::PathStrokeType(2.4f));
                g.setColour(waveCol.withAlpha(0.92f));
                g.strokePath(wave, juce::PathStrokeType(1.1f));
            }
        }

        auto drawReel = [&](float cx) {
            g.setColour(juce::Colour(0xFFE4EAF2).withAlpha(active ? 0.95f : 0.42f));
            g.fillEllipse(cx - rHub, cy - rHub, rHub * 2.0f, rHub * 2.0f);
            g.setColour(juce::Colour(0xFF0E1218));
            g.fillEllipse(cx - rHub * 0.42f, cy - rHub * 0.42f, rHub * 0.84f, rHub * 0.84f);
            // 3 bold high-contrast rotating spokes (unmistakable spin!)
            g.setColour(juce::Colour(0xFF10151C));
            for (int k = 0; k < 3; ++k) {
                const float a = reelAngleRad + k * (juce::MathConstants<float>::twoPi / 3.0f);
                const float x1 = cx + std::cos(a) * (rHub * 0.36f);
                const float y1 = cy + std::sin(a) * (rHub * 0.36f);
                const float x2 = cx + std::cos(a) * (rHub * 1.02f);
                const float y2 = cy + std::sin(a) * (rHub * 1.02f);
                g.drawLine(x1, y1, x2, y2, 2.2f);
            }
        };
        drawReel(lx);
        drawReel(rx);

        // Tiny corner shell screws
        g.setColour(juce::Colours::white.withAlpha(0.22f));
        for (auto pt : {juce::Point<float>(shell.getX() + 3.5f, shell.getBottom() - 3.5f),
                        juce::Point<float>(shell.getRight() - 3.5f, shell.getBottom() - 3.5f)})
            g.fillEllipse(pt.x - 1.2f, pt.y - 1.2f, 2.4f, 2.4f);
    }

    // Subtle diagonal acrylic glass sheen + inner bezel
    juce::ColourGradient glass(juce::Colours::white.withAlpha(0.07f), box.getX(), box.getY(),
                               juce::Colours::transparentWhite, box.getX() + box.getWidth() * 0.55f,
                               box.getBottom(), false);
    g.setGradientFill(glass);
    g.fillRoundedRectangle(box.reduced(1.0f), 3.5f);
    g.setColour(juce::Colours::white.withAlpha(0.14f));
    g.drawRoundedRectangle(box.reduced(0.5f), 4.0f, 0.9f);
}

} // namespace Fanfare
