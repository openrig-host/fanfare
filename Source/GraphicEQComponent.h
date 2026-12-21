#pragma once

#include <JuceHeader.h>
#include "BoutiqueLookAndFeel.h"
#include "ChannelStripProcessor.h"
#include "ThemeManager.h"
#include <array>
#include <cmath>
#include <functional>

namespace Fanfare {

/**
    FabFilter-style 10-band interactive curve EQ for Strip DSP.
    - Computes the exact summed RBJ peaking-biquad frequency response matching
      SimpleEQ (Q = 1.414, 31.25 Hz .. 16 kHz, +/-12 dB).
    - Drag any band node up/down; respects CURVE LINK proportional coupling
      (hold Alt for single-band tweak); double-click resets a band to 0 dB;
      mouse wheel fine-tunes by +/-0.5 dB.
    - 100% compatible with legacy SimpleEQ eqBands[10] and .orstrip files.
*/
class GraphicEQComponent : public juce::Component,
                           public juce::SettableTooltipClient {
public:
    static constexpr int kNumBands = 10;
    static constexpr float kMinDb = -12.0f;
    static constexpr float kMaxDb = 12.0f;
    static constexpr float kPi = 3.14159265358979323846f;

    std::function<void(int bandIdx, float newDb)> onBandChanged;
    std::function<bool()> isCurveLinkEnabled;
    std::function<bool()> isEqEnabled;

    GraphicEQComponent() {
        bands.fill(0.0f);
        setMouseCursor(juce::MouseCursor::CrosshairCursor);
        setTooltip("Drag any EQ point up/down (-12 to +12 dB). Double-click to reset a band. Hold Alt to bypass Curve Link.");
    }

    void setBandGain(int index, float db) {
        if (index >= 0 && index < kNumBands) {
            bands[(size_t)index] = juce::jlimit(kMinDb, kMaxDb, db);
            repaint();
        }
    }

    void setAllBands(const std::array<float, kNumBands>& values) {
        bands = values;
        repaint();
    }

    void paint(juce::Graphics& g) override {
        const auto& t = ThemeManager::getInstance().active();
        const bool enabled = !isEqEnabled || isEqEnabled();
        const auto bounds = getLocalBounds().toFloat();

        // 1. Sunken LCD well
        g.setColour(t.sunken);
        g.fillRoundedRectangle(bounds, 6.0f);
        g.setColour(t.border);
        g.drawRoundedRectangle(bounds.reduced(0.5f), 6.0f, 1.0f);

        const auto plot = plotArea();
        if (plot.getWidth() < 20.0f || plot.getHeight() < 20.0f)
            return;

        // 2. Subtle horizontal dB grid (+12, +6, 0, -6, -12)
        const float gridDbs[5] = { 12.0f, 6.0f, 0.0f, -6.0f, -12.0f };
        for (float db : gridDbs) {
            const float y = dbToY(db, plot);
            const bool isZero = std::abs(db) < 0.01f;
            g.setColour(isZero ? t.hairlineStrong.withAlpha(0.55f)
                               : t.hairline.withAlpha(0.32f));
            g.drawHorizontalLine((int)std::round(y), plot.getX(), plot.getRight());
        }

        // 3. Vertical octave frequency grid + engraved labels
        static const char* kFreqLabels[kNumBands] = {
            "31", "63", "125", "250", "500", "1k", "2k", "4k", "8k", "16k"
        };
        g.setFont(BoutiqueLookAndFeel::monoFont(9.5f, false));
        for (int i = 0; i < kNumBands; ++i) {
            const float x = bandToX(i, plot);
            g.setColour(t.hairline.withAlpha(0.24f));
            g.drawVerticalLine((int)std::round(x), plot.getY(), plot.getBottom());

            g.setColour(i == hoveredBand || i == activeBand ? t.text : t.textFaint);
            g.drawText(kFreqLabels[i],
                       juce::Rectangle<float>(x - 16.0f, plot.getBottom() + 2.0f, 32.0f, 12.0f),
                       juce::Justification::centred, false);
        }

        // 4. Summed RBJ biquad transfer curve
        const int numSamples = juce::jlimit(64, 240, (int)plot.getWidth());
        const float zeroY = dbToY(0.0f, plot);
        const auto curveCol = enabled ? t.accent : t.textDim.withAlpha(0.55f);

        juce::Path curvePath;
        juce::Path fillPath;
        for (int s = 0; s <= numSamples; ++s) {
            const float norm = (float)s / (float)numSamples;
            const float x = plot.getX() + norm * plot.getWidth();
            const float freq = xToFreq(norm);
            const float db = juce::jlimit(kMinDb - 3.0f, kMaxDb + 3.0f, evalTotalDb(freq));
            const float y = juce::jlimit(plot.getY(), plot.getBottom(), dbToY(db, plot));
            if (s == 0) {
                curvePath.startNewSubPath(x, y);
                fillPath.startNewSubPath(x, zeroY);
                fillPath.lineTo(x, y);
            } else {
                curvePath.lineTo(x, y);
                fillPath.lineTo(x, y);
            }
        }
        fillPath.lineTo(plot.getRight(), zeroY);
        fillPath.closeSubPath();

        // Translucent area fill under curve
        juce::ColourGradient grad(curveCol.withAlpha(enabled ? 0.28f : 0.10f),
                                  0.0f, plot.getY(),
                                  curveCol.withAlpha(0.03f),
                                  0.0f, plot.getBottom(), false);
        g.setGradientFill(grad);
        g.fillPath(fillPath);

        // Soft outer glow + crisp 2px curve stroke
        if (enabled) {
            g.setColour(curveCol.withAlpha(0.24f));
            g.strokePath(curvePath, juce::PathStrokeType(5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        g.setColour(curveCol);
        g.strokePath(curvePath, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // 5. Draggable band handles
        for (int i = 0; i < kNumBands; ++i) {
            const float x = bandToX(i, plot);
            const float y = dbToY(bands[(size_t)i], plot);
            const bool isHot = (i == activeBand || i == hoveredBand);
            const bool nonZero = std::abs(bands[(size_t)i]) >= 0.05f;
            const float r = isHot ? 5.5f : (nonZero ? 4.2f : 3.2f);

            if (isHot && enabled) {
                g.setColour(curveCol.withAlpha(0.28f));
                g.fillEllipse(x - r * 1.85f, y - r * 1.85f, r * 3.7f, r * 3.7f);
            }

            g.setColour(isHot ? t.text : (nonZero ? curveCol : t.textDim.withAlpha(0.65f)));
            g.fillEllipse(x - r, y - r, r * 2.0f, r * 2.0f);
            g.setColour(t.sunken);
            g.drawEllipse(x - r, y - r, r * 2.0f, r * 2.0f, 1.0f);
        }

        // 6. Floating dB readout pill for active/hovered band
        const int showBand = (activeBand >= 0) ? activeBand : hoveredBand;
        if (showBand >= 0 && showBand < kNumBands) {
            const float db = bands[(size_t)showBand];
            const juce::String txt = juce::String(kFreqLabels[showBand]) + " Hz  "
                                   + (db >= 0.0f ? "+" : "") + juce::String(db, 1) + " dB";
            auto pill = juce::Rectangle<float>(plot.getRight() - 108.0f, plot.getY() + 3.0f, 104.0f, 17.0f);
            g.setColour(t.panel.withAlpha(0.90f));
            g.fillRoundedRectangle(pill, 4.0f);
            g.setColour(curveCol.withAlpha(0.65f));
            g.drawRoundedRectangle(pill, 4.0f, 0.9f);
            g.setColour(t.text);
            g.setFont(BoutiqueLookAndFeel::monoFont(10.0f, true));
            g.drawText(txt, pill, juce::Justification::centred, false);
        }
    }

    void mouseMove(const juce::MouseEvent& e) override {
        const int hit = findNearestBand(e.position, 22.0f);
        if (hit != hoveredBand) {
            hoveredBand = hit;
            repaint();
        }
    }

    void mouseExit(const juce::MouseEvent&) override {
        if (hoveredBand != -1) {
            hoveredBand = -1;
            repaint();
        }
    }

    void mouseDown(const juce::MouseEvent& e) override {
        activeBand = findNearestBand(e.position, 32.0f);
        if (activeBand < 0)
            return;
        dragStartBands = bands;
        updateBandFromY(activeBand, e.position.y, e.mods.isAltDown());
    }

    void mouseDrag(const juce::MouseEvent& e) override {
        if (activeBand < 0)
            return;
        updateBandFromY(activeBand, e.position.y, e.mods.isAltDown());
    }

    void mouseUp(const juce::MouseEvent&) override {
        activeBand = -1;
        repaint();
    }

    void mouseDoubleClick(const juce::MouseEvent& e) override {
        const int hit = findNearestBand(e.position, 28.0f);
        if (hit >= 0) {
            bands[(size_t)hit] = 0.0f;
            if (onBandChanged)
                onBandChanged(hit, 0.0f);
            repaint();
        }
    }

    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override {
        const int hit = findNearestBand(e.position, 28.0f);
        if (hit < 0 || std::abs(wheel.deltaY) < 0.001f)
            return;
        const float step = (wheel.deltaY > 0.0f ? 0.5f : -0.5f);
        const float next = juce::jlimit(kMinDb, kMaxDb, bands[(size_t)hit] + step);
        bands[(size_t)hit] = std::round(next * 10.0f) / 10.0f;
        if (onBandChanged)
            onBandChanged(hit, bands[(size_t)hit]);
        repaint();
    }

private:
    juce::Rectangle<float> plotArea() const {
        return getLocalBounds().toFloat().reduced(10.0f, 8.0f).withTrimmedBottom(12.0f);
    }

    static float bandToX(int idx, juce::Rectangle<float> plot) {
        const float frac = ((float)idx + 0.5f) / (float)kNumBands;
        return plot.getX() + frac * plot.getWidth();
    }

    static float xToFreq(float norm) {
        // Maps [0..1] logarithmically across ~22 Hz .. 22 kHz so band centers align with kBandFreqs
        constexpr float fMin = 22.0970869f; // 31.25 / sqrt(2)
        constexpr float fMax = 22627.417f;  // 16000 * sqrt(2)
        return fMin * std::pow(fMax / fMin, juce::jlimit(0.0f, 1.0f, norm));
    }

    static float dbToY(float db, juce::Rectangle<float> plot) {
        const float norm = (kMaxDb - db) / (kMaxDb - kMinDb);
        return plot.getY() + norm * plot.getHeight();
    }

    static float yToDb(float y, juce::Rectangle<float> plot) {
        const float norm = juce::jlimit(0.0f, 1.0f, (y - plot.getY()) / plot.getHeight());
        return kMaxDb - norm * (kMaxDb - kMinDb);
    }

    int findNearestBand(juce::Point<float> p, float maxDistPx) const {
        const auto plot = plotArea();
        int best = -1;
        float bestDist = maxDistPx;
        for (int i = 0; i < kNumBands; ++i) {
            const float dx = p.x - bandToX(i, plot);
            const float dy = p.y - dbToY(bands[(size_t)i], plot);
            const float d = std::sqrt(dx * dx + dy * dy);
            if (d < bestDist) {
                bestDist = d;
                best = i;
            }
        }
        // Fallback: allow clicking anywhere vertically in a band's column
        if (best < 0 && plot.contains(p)) {
            const int col = juce::jlimit(0, kNumBands - 1,
                (int)std::floor(((p.x - plot.getX()) / plot.getWidth()) * (float)kNumBands));
            return col;
        }
        return best;
    }

    void updateBandFromY(int bandIdx, float y, bool altDown) {
        const auto plot = plotArea();
        const float newVal = std::round(yToDb(y, plot) * 10.0f) / 10.0f;
        const float delta = newVal - dragStartBands[(size_t)bandIdx];
        bands[(size_t)bandIdx] = newVal;
        if (onBandChanged)
            onBandChanged(bandIdx, newVal);

        const bool curveLink = isCurveLinkEnabled && isCurveLinkEnabled() && !altDown;
        if (curveLink) {
            static constexpr float kWeights[4] = { 1.0f, 0.55f, 0.25f, 0.08f };
            for (int b = 0; b < kNumBands; ++b) {
                if (b == bandIdx)
                    continue;
                const int dist = std::abs(b - bandIdx);
                if (dist <= 3) {
                    const float coupled = juce::jlimit(kMinDb, kMaxDb,
                        std::round((dragStartBands[(size_t)b] + delta * kWeights[dist]) * 10.0f) / 10.0f);
                    bands[(size_t)b] = coupled;
                    if (onBandChanged)
                        onBandChanged(b, coupled);
                }
            }
        }
        repaint();
    }

    // Exact RBJ peaking biquad magnitude response (dB) matching SimpleEQ (Q = 1.414)
    float evalTotalDb(float freq) const {
        constexpr float sr = 48000.0f;
        const float w = 2.0f * kPi * freq / sr;
        const float cosW = std::cos(w);
        const float cos2W = std::cos(2.0f * w);
        const float sinW = std::sin(w);
        const float sin2W = std::sin(2.0f * w);

        float totalDb = 0.0f;
        for (int i = 0; i < kNumBands; ++i) {
            const float gainDb = bands[(size_t)i];
            if (std::abs(gainDb) < 0.05f)
                continue;
            const float w0 = 2.0f * kPi * FanfareDSP::SimpleEQ::kBandFreqs[i] / sr;
            const float cs = std::cos(w0);
            const float sn = std::sin(w0);
            const float A = std::pow(10.0f, gainDb / 40.0f);
            const float alpha = sn / (2.0f * 1.414f);

            const float b0 = 1.0f + alpha * A;
            const float b1 = -2.0f * cs;
            const float b2 = 1.0f - alpha * A;
            const float a0 = 1.0f + alpha / A;
            const float a1 = -2.0f * cs;
            const float a2 = 1.0f - alpha / A;

            const float numR = b0 + b1 * cosW + b2 * cos2W;
            const float numI = -(b1 * sinW + b2 * sin2W);
            const float denR = a0 + a1 * cosW + a2 * cos2W;
            const float denI = -(a1 * sinW + a2 * sin2W);
            const float mag2 = (numR * numR + numI * numI) / juce::jmax(1e-12f, denR * denR + denI * denI);
            totalDb += 10.0f * std::log10(juce::jmax(1e-12f, mag2));
        }
        return totalDb;
    }

    std::array<float, kNumBands> bands{};
    std::array<float, kNumBands> dragStartBands{};
    int activeBand = -1;
    int hoveredBand = -1;
};

} // namespace Fanfare
