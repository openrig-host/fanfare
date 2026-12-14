#pragma once

#include <JuceHeader.h>
#include "BoutiqueLookAndFeel.h"
#include "ThemeManager.h"
#include <cmath>

/**
 * AnalogVuMeter
 *
 * A classic vintage analog needle VU meter in a Front Panel chassis bezel.
 * Features a warm cream faceplate, curved dB arc (-20 to +3 dB), red overload zone,
 * dynamic needle ballistics, and a red PEAK clip LED.
 */
class AnalogVuMeter : public juce::Component, private juce::Timer {
public:
    AnalogVuMeter(const juce::String& labelText = "VU")
        : label(labelText)
    {
        startTimerHz(60);
    }

    ~AnalogVuMeter() override {
        stopTimer();
    }

    void setLevel(float linearLevel) {
        targetLevelLinear.store(linearLevel);
    }

    void resized() override {
        cachedFaceplate = juce::Image();
    }

    void lookAndFeelChanged() override {
        cachedFaceplate = juce::Image();
    }

    void paint(juce::Graphics& g) override {
        const auto& t = ThemeManager::getInstance().active();
        const int w = getWidth();
        const int h = getHeight();
        if (w <= 4 || h <= 4)
            return;

        auto bounds = getLocalBounds().toFloat().reduced(1.0f);
        auto face = bounds.reduced(3.5f);

        const auto vuArgb = t.vuFace.getARGB();
        const auto sunkenArgb = t.sunken.getARGB();
        const auto borderArgb = t.borderStrong.getARGB();
        const float scale = g.getInternalContext().getPhysicalPixelScaleFactor();
        const int imgW = juce::jmax(1, juce::roundToInt((float)w * scale));
        const int imgH = juce::jmax(1, juce::roundToInt((float)h * scale));

        if (!cachedFaceplate.isValid()
            || cachedFaceplate.getWidth() != imgW
            || cachedFaceplate.getHeight() != imgH
            || cachedVuArgb != vuArgb
            || cachedSunkenArgb != sunkenArgb
            || cachedBorderArgb != borderArgb) {
            cachedVuArgb = vuArgb;
            cachedSunkenArgb = sunkenArgb;
            cachedBorderArgb = borderArgb;
            cachedFaceplate = juce::Image(juce::Image::ARGB, imgW, imgH, true);
            juce::Graphics fg(cachedFaceplate);
            fg.addTransform(juce::AffineTransform::scale(scale));
            paintStaticFaceplate(fg, t, bounds, face);
        }

        g.drawImage(cachedFaceplate, 0, 0, w, h, 0, 0, imgW, imgH);

        juce::Graphics::ScopedSaveState faceClip(g);
        g.reduceClipRegion(face.toNearestInt());

        float pivotX = face.getCentreX();
        float pivotY = face.getBottom() + (face.getHeight() * 0.16f);
        float radius = face.getHeight() * 0.86f;

        // 4. Subtle Peak Clip Indicator LED (top-right corner)
        float ledX = face.getRight() - 8.5f;
        float ledY = face.getY() + 8.5f;
        float ledR = 2.8f;

        bool isPeaking = (currentLevelLinear > 0.99f || peakHoldCounter > 0);
        g.setColour(isPeaking ? juce::Colour(0xFFFF2A00) : juce::Colour(0xFF4B2818).withAlpha(0.45f));
        g.fillEllipse(ledX - ledR, ledY - ledR, ledR * 2.0f, ledR * 2.0f);
        if (isPeaking) {
            g.setColour(juce::Colour(0xFFFF6644).withAlpha(0.35f));
            g.fillEllipse(ledX - ledR * 1.9f, ledY - ledR * 1.9f, ledR * 3.8f, ledR * 3.8f);
        }

        // 5. Dynamic Needle Pointer (Quadra-style crisp dark needle + soft shadow)
        float currentAngle = dbToAngle(currentDb);
        float needleLen = radius * 1.03f;
        float nx = pivotX + needleLen * std::sin(currentAngle);
        float ny = pivotY - needleLen * std::cos(currentAngle);

        g.setColour(juce::Colours::black.withAlpha(0.18f));
        g.drawLine(pivotX + 1.2f, pivotY + 1.0f, nx + 1.2f, ny + 1.0f, 2.0f);

        g.setColour(juce::Colour(0xFF1A140E));
        g.drawLine(pivotX, pivotY, nx, ny, 1.8f);

        // Top glass sheen & crisp inner frame
        g.setColour(juce::Colours::white.withAlpha(0.10f));
        g.fillRoundedRectangle(face.withHeight(face.getHeight() * 0.28f), 2.5f);
    }

private:
    void paintStaticFaceplate(juce::Graphics& g, const Theme& t,
                              juce::Rectangle<float> bounds, juce::Rectangle<float> face) const {
        // 1. Recessed Front Panel Metal Bezel
        g.setColour(t.sunken);
        g.fillRoundedRectangle(bounds, 4.5f);

        g.setColour(t.borderStrong.withAlpha(0.85f));
        g.drawRoundedRectangle(bounds.reduced(0.5f), 4.5f, 1.0f);

        // 2. Quadra-style Warm Backlit Cream/Amber Hardware VU Faceplate
        juce::ColourGradient faceGrad(juce::Colour(0xFFF6DFAB), face.getCentreX(), face.getY(),
                                      juce::Colour(0xFFD5A65A), face.getCentreX(), face.getBottom(), true);
        g.setGradientFill(faceGrad);
        g.fillRoundedRectangle(face, 3.5f);

        g.setColour(juce::Colours::black.withAlpha(0.45f));
        g.drawRoundedRectangle(face.reduced(0.4f), 3.5f, 1.0f);

        juce::Graphics::ScopedSaveState faceClip(g);
        g.reduceClipRegion(face.toNearestInt());

        float pivotX = face.getCentreX();
        float pivotY = face.getBottom() + (face.getHeight() * 0.16f);
        float radius = face.getHeight() * 0.86f;

        // 3. Clean Scale Arc & Overload Zone (-24 dB to +3 dB)
        float startAngle = juce::degreesToRadians(-47.0f);
        float endAngle   = juce::degreesToRadians(47.0f);
        float zeroAngle  = dbToAngle(0.0f);

        juce::Path scaleArc;
        scaleArc.addCentredArc(pivotX, pivotY, radius, radius, 0.0f, startAngle, zeroAngle, true);
        g.setColour(juce::Colour(0xFF2B2114).withAlpha(0.85f));
        g.strokePath(scaleArc, juce::PathStrokeType(1.3f));

        juce::Path redArc;
        redArc.addCentredArc(pivotX, pivotY, radius, radius, 0.0f, zeroAngle, endAngle, true);
        g.setColour(juce::Colour(0xFFC62828).withAlpha(0.92f));
        g.strokePath(redArc, juce::PathStrokeType(1.8f));

        // Calibrated Tick Marks (clean & uncluttered like Quadra)
        for (int i = 0; i <= 8; ++i) {
            float u = (float)i / 8.0f;
            float angle = startAngle + u * (endAngle - startAngle);
            float rIn = radius - ((i % 2 == 0) ? 5.5f : 3.2f);
            float rOut = radius + 1.2f;
            bool isRed = (angle >= zeroAngle - 0.01f);
            g.setColour(isRed ? juce::Colour(0xFFC62828).withAlpha(0.92f)
                              : juce::Colour(0xFF2B2114).withAlpha(0.80f));
            g.drawLine(pivotX + std::sin(angle) * rIn, pivotY - std::cos(angle) * rIn,
                       pivotX + std::sin(angle) * rOut, pivotY - std::cos(angle) * rOut,
                       (i % 2 == 0) ? 1.25f : 0.95f);
        }

        // Clean centered Bus Stamp ("FOH" / "IEM")
        g.setColour(juce::Colour(0xFF3A2C1A).withAlpha(0.78f));
        g.setFont(juce::Font(juce::FontOptions(juce::jlimit(9.0f, 13.0f, face.getHeight() * 0.21f),
                                               juce::Font::bold)));
        g.drawText(label, face.withTrimmedTop(face.getHeight() * 0.44f),
                   juce::Justification::centred, false);
    }

    void timerCallback() override {
        float targetLin = targetLevelLinear.load();
        const float prevDb = currentDb;
        const bool wasPeaking = (currentLevelLinear > 0.99f || peakHoldCounter > 0);

        if (targetLin > currentLevelLinear) {
            currentLevelLinear += (targetLin - currentLevelLinear) * 0.25f;
        } else {
            currentLevelLinear += (targetLin - currentLevelLinear) * 0.12f;
        }

        float db = (currentLevelLinear > 0.0001f) ? (20.0f * std::log10(currentLevelLinear)) : -40.0f;
        currentDb += (db - currentDb) * 0.3f;

        if (targetLin >= 0.99f) {
            peakHoldCounter = 15;
        } else if (peakHoldCounter > 0) {
            peakHoldCounter--;
        }

        const bool isPeaking = (currentLevelLinear > 0.99f || peakHoldCounter > 0);
        if (std::abs(currentDb - prevDb) > 0.03f || isPeaking != wasPeaking)
            repaint();
    }

    float dbToAngle(float db) const {
        float clamped = juce::jlimit(-24.0f, 3.0f, db);
        float norm = (clamped + 24.0f) / 27.0f;
        float startAngle = juce::degreesToRadians(-47.0f);
        float endAngle   = juce::degreesToRadians(47.0f);
        return startAngle + norm * (endAngle - startAngle);
    }

    juce::String label;
    std::atomic<float> targetLevelLinear{0.0f};
    float currentLevelLinear = 0.0f;
    float currentDb = -40.0f;
    int peakHoldCounter = 0;

    juce::Image cachedFaceplate;
    juce::uint32 cachedVuArgb = 0;
    juce::uint32 cachedSunkenArgb = 0;
    juce::uint32 cachedBorderArgb = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AnalogVuMeter)
};
