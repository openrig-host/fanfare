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
    FabFilter-style 10-band interactive curve EQ + live FFT RTA spectrum analyzer.
    - Computes the exact summed RBJ peaking-biquad frequency response matching
      FanfareDSP::SimpleEQ (31.25 Hz .. 16 kHz, +/-12 dB, per-band Q 0.4..8.0).
    - Live 1024-pt FFT spectrum analyzer + smooth peak hold (runs at 30 Hz on
      the UI thread only while visible; zero audio-thread allocations).
    - Drag any band node up/down for gain; Shift+Wheel adjusts per-band Q
      (with -3 dB bandwidth shading); normal Wheel nudges gain +/-0.5 dB;
      Double-click resets band gain to 0 dB and Q to 1.414; Hold Alt to bypass
      Curve Link.
*/
class GraphicEQComponent : public juce::Component,
                           public juce::SettableTooltipClient,
                           private juce::Timer {
public:
    static constexpr int kNumBands = 10;
    static constexpr int kRtaBins = 64;
    static constexpr float kMinDb = -12.0f;
    static constexpr float kMaxDb = 12.0f;
    static constexpr float kPi = 3.14159265358979323846f;

    std::function<void(int bandIdx, float newDb)> onBandChanged;
    std::function<void(int bandIdx, float newQ)> onBandQChanged;
    std::function<void(int bandIdx, float currentQ)> onBandSelected;
    std::function<bool()> isCurveLinkEnabled;
    std::function<bool()> isEqEnabled;

    GraphicEQComponent()
        : fft(FanfareDSP::ChannelStripProcessor::kRtaFftOrder),
          window(FanfareDSP::ChannelStripProcessor::kRtaSize, juce::dsp::WindowingFunction<float>::hann) {
        bands.fill(0.0f);
        bandQs.fill(1.414f);
        rtaSmoothed.fill(0.0f);
        rtaPeaks.fill(0.0f);
        setMouseCursor(juce::MouseCursor::CrosshairCursor);
        setTooltip("Drag EQ points up/down (-12..+12 dB). Shift+Wheel adjusts Q. Double-click resets band. Hold Alt to bypass Curve Link.");
    }

    ~GraphicEQComponent() override {
        stopTimer();
        if (stripRef != nullptr)
            stripRef->rtaActive.store(false, std::memory_order_relaxed);
    }

    void attachProcessor(FanfareDSP::ChannelStripProcessor* proc) {
        if (stripRef != nullptr && stripRef != proc)
            stripRef->rtaActive.store(false, std::memory_order_relaxed);
        stripRef = proc;
        if (stripRef != nullptr) {
            for (int i = 0; i < kNumBands; ++i) {
                bands[(size_t)i] = stripRef->eqBands[i].load(std::memory_order_relaxed);
                const float q = stripRef->eqBandQs[i].load(std::memory_order_relaxed);
                bandQs[(size_t)i] = (q > 0.1f) ? q : 1.414f;
            }
            if (isVisible()) {
                stripRef->rtaActive.store(true, std::memory_order_relaxed);
                startTimerHz(30);
            }
        }
    }

    void visibilityChanged() override {
        const bool vis = isVisible();
        if (stripRef != nullptr)
            stripRef->rtaActive.store(vis, std::memory_order_relaxed);
        if (vis && stripRef != nullptr)
            startTimerHz(30);
        else
            stopTimer();
    }

    void setBandGain(int index, float db) {
        if (index >= 0 && index < kNumBands) {
            bands[(size_t)index] = juce::jlimit(kMinDb, kMaxDb, db);
            repaint();
        }
    }

    void setBandQ(int index, float q) {
        if (index >= 0 && index < kNumBands) {
            bandQs[(size_t)index] = juce::jlimit(0.4f, 8.0f, q);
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

        // 2. Live RTA FFT spectrum backdrop + peak-hold line
        paintRta(g, plot, t);

        // 3. Subtle horizontal dB grid (+12, +6, 0, -6, -12)
        const float gridDbs[5] = { 12.0f, 6.0f, 0.0f, -6.0f, -12.0f };
        for (float db : gridDbs) {
            const float y = dbToY(db, plot);
            const bool isZero = std::abs(db) < 0.01f;
            g.setColour(isZero ? t.hairlineStrong.withAlpha(0.55f)
                               : t.hairline.withAlpha(0.28f));
            g.drawHorizontalLine((int)std::round(y), plot.getX(), plot.getRight());
        }

        // 4. Vertical octave frequency grid + engraved labels
        static const char* kFreqLabels[kNumBands] = {
            "31", "63", "125", "250", "500", "1k", "2k", "4k", "8k", "16k"
        };
        g.setFont(BoutiqueLookAndFeel::monoFont(9.5f, false));
        for (int i = 0; i < kNumBands; ++i) {
            const float x = bandToX(i, plot);
            g.setColour(t.hairline.withAlpha(0.22f));
            g.drawVerticalLine((int)std::round(x), plot.getY(), plot.getBottom());

            g.setColour(i == hoveredBand || i == activeBand ? t.text : t.textFaint);
            g.drawText(kFreqLabels[i],
                       juce::Rectangle<float>(x - 16.0f, plot.getBottom() + 2.0f, 32.0f, 12.0f),
                       juce::Justification::centred, false);
        }

        const auto curveCol = enabled ? t.foh : t.textDim.withAlpha(0.55f);
        const auto nodeCol  = enabled ? t.iem : t.textDim.withAlpha(0.65f);

        // 5. -3 dB bandwidth shading for active/hovered band (Cubase/FabFilter style)
        const int showBand = (activeBand >= 0) ? activeBand : hoveredBand;
        if (showBand >= 0 && showBand < kNumBands) {
            const float fc = FanfareDSP::SimpleEQ::kBandFreqs[showBand];
            const float q = bandQs[(size_t)showBand];
            const float bwOct = 2.0f * std::asinh(1.0f / (2.0f * q)) / std::log(2.0f);
            const float fLo = fc * std::pow(2.0f, -0.5f * bwOct);
            const float fHi = fc * std::pow(2.0f, 0.5f * bwOct);
            const float xLo = juce::jlimit(plot.getX(), plot.getRight(), freqToX(fLo, plot));
            const float xHi = juce::jlimit(plot.getX(), plot.getRight(), freqToX(fHi, plot));
            g.setColour(curveCol.withAlpha(0.09f));
            g.fillRect(juce::Rectangle<float>(xLo, plot.getY(), juce::jmax(2.0f, xHi - xLo), plot.getHeight()));
        }

        // 6. Summed RBJ biquad transfer curve
        const int numSamples = juce::jlimit(64, 240, (int)plot.getWidth());
        const float zeroY = dbToY(0.0f, plot);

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

        juce::ColourGradient grad(curveCol.withAlpha(enabled ? 0.28f : 0.10f),
                                  0.0f, plot.getY(),
                                  curveCol.withAlpha(0.03f),
                                  0.0f, plot.getBottom(), false);
        g.setGradientFill(grad);
        g.fillPath(fillPath);

        if (enabled) {
            g.setColour(curveCol.withAlpha(0.24f));
            g.strokePath(curvePath, juce::PathStrokeType(5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        g.setColour(curveCol);
        g.strokePath(curvePath, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // 7. Draggable band handles
        for (int i = 0; i < kNumBands; ++i) {
            const float x = bandToX(i, plot);
            const float y = dbToY(bands[(size_t)i], plot);
            const bool isHot = (i == activeBand || i == hoveredBand);
            const bool nonZero = std::abs(bands[(size_t)i]) >= 0.05f;
            const float r = isHot ? 5.5f : (nonZero ? 4.2f : 3.2f);

            if (isHot && enabled) {
                g.setColour(nodeCol.withAlpha(0.32f));
                g.fillEllipse(x - r * 1.85f, y - r * 1.85f, r * 3.7f, r * 3.7f);
            }

            g.setColour(isHot ? t.text : (nonZero ? nodeCol : nodeCol.withAlpha(0.80f)));
            g.fillEllipse(x - r, y - r, r * 2.0f, r * 2.0f);
            g.setColour(t.sunken);
            g.drawEllipse(x - r, y - r, r * 2.0f, r * 2.0f, 1.0f);
        }

        // 8. Top-left clickable PRE / POST RTA pill
        const auto rtaPill = rtaModePillBounds(plot);
        const bool isPre = stripRef != nullptr && stripRef->rtaPreEq.load(std::memory_order_relaxed);
        g.setColour(t.panel.withAlpha(0.82f));
        g.fillRoundedRectangle(rtaPill, 3.5f);
        g.setColour(t.border);
        g.drawRoundedRectangle(rtaPill, 3.5f, 0.8f);
        g.setColour(t.textDim);
        g.setFont(BoutiqueLookAndFeel::monoFont(9.0f, true));
        g.drawText(isPre ? "RTA PRE" : "RTA POST", rtaPill, juce::Justification::centred, false);

        // 9. Top-right floating readout pill (Freq + dB + Q)
        if (showBand >= 0 && showBand < kNumBands) {
            const float db = bands[(size_t)showBand];
            const float q = bandQs[(size_t)showBand];
            const juce::String txt = juce::String(kFreqLabels[showBand]) + "Hz "
                                   + (db >= 0.0f ? "+" : "") + juce::String(db, 1) + "dB  Q"
                                   + juce::String(q, 1);
            auto pill = juce::Rectangle<float>(plot.getRight() - 144.0f, plot.getY() + 2.0f, 142.0f, 17.0f);
            g.setColour(t.panel.withAlpha(0.92f));
            g.fillRoundedRectangle(pill, 4.0f);
            g.setColour(curveCol.withAlpha(0.65f));
            g.drawRoundedRectangle(pill, 4.0f, 0.9f);
            g.setColour(t.text);
            g.setFont(BoutiqueLookAndFeel::monoFont(9.5f, true));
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
        const auto plot = plotArea();
        if (rtaModePillBounds(plot).contains(e.position)) {
            if (stripRef != nullptr) {
                const bool next = !stripRef->rtaPreEq.load(std::memory_order_relaxed);
                stripRef->rtaPreEq.store(next, std::memory_order_relaxed);
                repaint();
            }
            return;
        }
        activeBand = findNearestBand(e.position, 32.0f);
        if (activeBand < 0)
            return;
        if (onBandSelected)
            onBandSelected(activeBand, bandQs[(size_t)activeBand]);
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
            bandQs[(size_t)hit] = 1.414f;
            if (onBandChanged)
                onBandChanged(hit, 0.0f);
            if (onBandQChanged)
                onBandQChanged(hit, 1.414f);
            if (onBandSelected)
                onBandSelected(hit, 1.414f);
            repaint();
        }
    }

    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override {
        const int hit = findNearestBand(e.position, 28.0f);
        if (hit < 0 || std::abs(wheel.deltaY) < 0.001f)
            return;
        if (e.mods.isShiftDown()) {
            // Shift+Wheel adjusts per-band Q (0.4 .. 8.0)
            const float factor = (wheel.deltaY > 0.0f) ? 1.15f : (1.0f / 1.15f);
            const float nextQ = juce::jlimit(0.4f, 8.0f, bandQs[(size_t)hit] * factor);
            bandQs[(size_t)hit] = std::round(nextQ * 100.0f) / 100.0f;
            if (onBandQChanged)
                onBandQChanged(hit, bandQs[(size_t)hit]);
            if (onBandSelected)
                onBandSelected(hit, bandQs[(size_t)hit]);
            repaint();
            return;
        }
        const float step = (wheel.deltaY > 0.0f ? 0.5f : -0.5f);
        const float next = juce::jlimit(kMinDb, kMaxDb, bands[(size_t)hit] + step);
        bands[(size_t)hit] = std::round(next * 10.0f) / 10.0f;
        if (onBandChanged)
            onBandChanged(hit, bands[(size_t)hit]);
        repaint();
    }

private:
    void timerCallback() override {
        if (stripRef == nullptr || !isVisible())
            return;

        constexpr int kSize = FanfareDSP::ChannelStripProcessor::kRtaSize;
        stripRef->copyRtaSamples(fftData.data());
        std::fill(fftData.begin() + kSize, fftData.end(), 0.0f);

        window.multiplyWithWindowingTable(fftData.data(), (size_t)kSize);
        fft.performFrequencyOnlyForwardTransform(fftData.data());

        const float sr = (float)stripRef->rtaSampleRate.load(std::memory_order_relaxed);
        const float nyquist = juce::jmax(1000.0f, sr * 0.5f);
        const int halfBins = kSize / 2;
        bool anyEnergy = false;

        for (int i = 0; i < kRtaBins; ++i) {
            const float norm0 = (float)i / (float)kRtaBins;
            const float norm1 = (float)(i + 1) / (float)kRtaBins;
            const float f0 = xToFreq(norm0);
            const float f1 = xToFreq(norm1);
            const int b0 = juce::jlimit(1, halfBins - 1, (int)std::floor(f0 / nyquist * (float)halfBins));
            const int b1 = juce::jlimit(b0, halfBins - 1, (int)std::ceil(f1 / nyquist * (float)halfBins));

            float peakMag = 0.0f;
            for (int b = b0; b <= b1; ++b)
                peakMag = juce::jmax(peakMag, fftData[(size_t)b]);

            const float db = 20.0f * std::log10(juce::jmax(1e-6f, peakMag / (float)(kSize * 0.25f)));
            const float normLevel = juce::jlimit(0.0f, 1.0f, (db + 66.0f) / 60.0f);

            const float prev = rtaSmoothed[(size_t)i];
            const float next = (normLevel > prev) ? (prev * 0.45f + normLevel * 0.55f)
                                                  : (prev * 0.84f + normLevel * 0.16f);
            rtaSmoothed[(size_t)i] = next;
            rtaPeaks[(size_t)i] = juce::jmax(next, rtaPeaks[(size_t)i] - 0.008f);
            if (next > 0.004f || rtaPeaks[(size_t)i] > 0.004f)
                anyEnergy = true;
        }

        if (anyEnergy || lastRtaHadEnergy) {
            lastRtaHadEnergy = anyEnergy;
            repaint();
        }
    }

    void paintRta(juce::Graphics& g, juce::Rectangle<float> plot, const Theme& t) const {
        if (!lastRtaHadEnergy)
            return;
        juce::Path specFill;
        juce::Path peakLine;
        const float bottom = plot.getBottom();
        const float h = plot.getHeight();
        for (int i = 0; i < kRtaBins; ++i) {
            const float x = plot.getX() + ((float)i + 0.5f) / (float)kRtaBins * plot.getWidth();
            const float y = bottom - rtaSmoothed[(size_t)i] * h * 0.92f;
            const float py = bottom - rtaPeaks[(size_t)i] * h * 0.92f;
            if (i == 0) {
                specFill.startNewSubPath(plot.getX(), bottom);
                specFill.lineTo(x, y);
                peakLine.startNewSubPath(x, py);
            } else {
                specFill.lineTo(x, y);
                peakLine.lineTo(x, py);
            }
        }
        specFill.lineTo(plot.getRight(), bottom);
        specFill.closeSubPath();

        const auto rtaCol = t.iem;
        juce::ColourGradient grad(rtaCol.withAlpha(0.32f), 0.0f, plot.getY(),
                                  rtaCol.withAlpha(0.05f), 0.0f, bottom, false);
        g.setGradientFill(grad);
        g.fillPath(specFill);

        g.setColour(rtaCol.withAlpha(0.45f));
        g.strokePath(peakLine, juce::PathStrokeType(1.0f));
    }

    juce::Rectangle<float> plotArea() const {
        return getLocalBounds().toFloat().reduced(10.0f, 8.0f).withTrimmedBottom(12.0f);
    }

    static juce::Rectangle<float> rtaModePillBounds(juce::Rectangle<float> plot) {
        return { plot.getX() + 2.0f, plot.getY() + 2.0f, 58.0f, 16.0f };
    }

    static float bandToX(int idx, juce::Rectangle<float> plot) {
        const float frac = ((float)idx + 0.5f) / (float)kNumBands;
        return plot.getX() + frac * plot.getWidth();
    }

    static float xToFreq(float norm) {
        constexpr float fMin = 22.0970869f;
        constexpr float fMax = 22627.417f;
        return fMin * std::pow(fMax / fMin, juce::jlimit(0.0f, 1.0f, norm));
    }

    static float freqToX(float freq, juce::Rectangle<float> plot) {
        constexpr float fMin = 22.0970869f;
        constexpr float fMax = 22627.417f;
        const float norm = std::log(juce::jlimit(fMin, fMax, freq) / fMin) / std::log(fMax / fMin);
        return plot.getX() + norm * plot.getWidth();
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
        if (best < 0 && plot.contains(p)) {
            return juce::jlimit(0, kNumBands - 1,
                (int)std::floor(((p.x - plot.getX()) / plot.getWidth()) * (float)kNumBands));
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
            const float q = juce::jlimit(0.4f, 8.0f, bandQs[(size_t)i]);
            const float alpha = sn / (2.0f * q);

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

    FanfareDSP::ChannelStripProcessor* stripRef = nullptr;
    juce::dsp::FFT fft;
    juce::dsp::WindowingFunction<float> window;
    std::array<float, FanfareDSP::ChannelStripProcessor::kRtaSize * 2> fftData{};
    std::array<float, kRtaBins> rtaSmoothed{};
    std::array<float, kRtaBins> rtaPeaks{};
    bool lastRtaHadEnergy = false;

    std::array<float, kNumBands> bands{};
    std::array<float, kNumBands> bandQs{};
    std::array<float, kNumBands> dragStartBands{};
    int activeBand = -1;
    int hoveredBand = -1;
};

} // namespace Fanfare
