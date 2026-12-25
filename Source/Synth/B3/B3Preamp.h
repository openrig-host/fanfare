#pragma once
#include <algorithm>
#include <cmath>

namespace B3 {

// Selectable AO-28 / Leslie / Stack Tube Overdrive & Transformer Stage:
//   0 = 122 Tube   : Classic Leslie 122 12AU7 -> 6550 push-pull with negative
//                    feedback (setBfree-inspired) + 155 Hz inter-stage HPF
//   1 = 147 Grind  : Hotter Leslie 147 12AX7 triode with dynamic grid-current
//                    cathode bias shift (chowdsp_wdf-inspired) + mid-bark push
//   2 = Lord Stack : High-gain dual-12AX7 + EL34 Plexi stack with tight 225 Hz
//                    inter-stage HPF, 1.8 kHz vocal focus & 4.4 kHz cab rolloff
//   3 = Warm Iron  : Silky AO-28 + output transformer core hysteresis warmth
//
// All 4 circuits run inside a 4x-oversampled loop with 1st-order ADAA
// (Antiderivative Anti-Aliasing) on both nonlinear stages and a 2-pole
// Butterworth anti-aliasing filter so max drive screams musically with zero
// digital aliasing fizz.
class Preamp {
public:
  enum DriveType : int {
    Tube122 = 0,
    Grind147 = 1,
    LordStack = 2,
    WarmIron = 3,
    NumDriveTypes = 4
  };

  void prepare(double sampleRate) {
    sr = sampleRate > 8000.0 ? sampleRate : 44100.0;
    constexpr float kTwoPi = 6.28318530717958647692f;
    const float srF = (float)sr;
    const float osSr = 4.0f * srF;

    swellCoef = 1.0f - std::exp(-1.0f / (0.006f * srF));
    swellBassCoef = 1.0f - std::exp(-kTwoPi * 185.0f / srF);
    subSplitCoef = 1.0f - std::exp(-kTwoPi * 135.0f / srF);
    beefLpCoef = 1.0f - std::exp(-kTwoPi * 520.0f / srF);
    warmBodyCoef = 1.0f - std::exp(-kTwoPi * 230.0f / srF);
    dcR = std::exp(-kTwoPi * 15.0f / srF);

    biasAtkCoef = 1.0f - std::exp(-1.0f / (0.006f * srF));
    biasRelCoef = 1.0f - std::exp(-1.0f / (0.080f * srF));

    // 2-pole Butterworth anti-aliasing filter at 4x oversampled rate (~0.41 * sr)
    const float aaFc = std::min(srF * 0.41f, 16500.0f);
    const float k = std::tan(3.14159265358979323846f * aaFc / osSr);
    const float norm = 1.0f / (1.0f + 1.41421356f * k + k * k);
    aaB0 = k * k * norm;
    aaB1 = 2.0f * aaB0;
    aaB2 = aaB0;
    aaA1 = 2.0f * (k * k - 1.0f) * norm;
    aaA2 = (1.0f - 1.41421356f * k + k * k) * norm;

    // Gentle sub-tightening inter-stage HPFs (at 4x oversampled rate, blended
    // in ONLY as drive rises so clean & mid-drive keep full Hammond low-mids!)
    interHp122 = 1.0f - std::exp(-kTwoPi * 95.0f / osSr);
    interHp147 = 1.0f - std::exp(-kTwoPi * 110.0f / osSr);
    interHpLord = 1.0f - std::exp(-kTwoPi * 145.0f / osSr);
    interHpIron = 1.0f - std::exp(-kTwoPi * 55.0f / osSr);

    // Inter-stage mid-bark bandpass (1.75 kHz focus for 147 / Lord)
    midBarkLpCoef = 1.0f - std::exp(-kTwoPi * 2600.0f / osSr);
    midBarkHpCoef = 1.0f - std::exp(-kTwoPi * 950.0f / osSr);

    // Transformer magnetic core slew softness at 4x rate
    xformerSlewCoef = 1.0f - std::exp(-kTwoPi * std::min(7200.0f, srF * 0.35f) / osSr);
    xformerSlewIron = 1.0f - std::exp(-kTwoPi * std::min(2800.0f, srF * 0.20f) / osSr);

    // Presence / upper-mid shelf bandpass for Tone > 12 o'clock (2.1 .. 6.2 kHz)
    presHpCoef = 1.0f - std::exp(-kTwoPi * 2100.0f / srF);
    presLpCoef = 1.0f - std::exp(-kTwoPi * 6200.0f / srF);

    // 120 Hz full-wave tube rectifier B+ ripple
    const float rippleW = kTwoPi * 120.0f / srF;
    rippleCosInc = std::cos(rippleW);
    rippleSinInc = std::sin(rippleW);

    reset();
  }

  void reset() {
    dcX = dcY = 0.0f;
    toneZ1 = toneZ2 = 0.0f;
    presHpZ = presLpZ = 0.0f;
    swellBassZ = 0.0f;
    subSplitZ = 0.0f;
    beefLpZ = 0.0f;
    warmBodyZ = 0.0f;
    preLpZ1 = preLpZ2 = 0.0f;
    prevSample = 0.0f;
    aaZ1 = aaZ2 = 0.0f;
    interHpZ = 0.0f;
    midBarkLpZ = midBarkHpZ = 0.0f;
    xformerZ = 0.0f;
    fbZ = 0.0f;
    adaa1PrevX = adaa1PrevF1 = 0.0f;
    adaa2PrevX = adaa2PrevF1 = 0.0f;
    biasEnv = 0.0f;
    rippleCos = 1.0f;
    rippleSin = 0.0f;
    swellSmoothed = swellTarget;
  }

  void setDrive(float v) { drive = std::clamp(v, 0.0f, 1.75f); }
  void setDriveType(int t) { driveType = std::clamp(t, 0, NumDriveTypes - 1); }
  void setTone(float v) { tone = std::clamp(v, 0.0f, 1.0f); }
  void setSwell(float v) { swellTarget = std::clamp(v, 0.0f, 1.0f); }

  void process(float *data, int n) {
    if (n <= 0)
      return;

    constexpr float kTwoPi = 6.28318530717958647692f;
    const float srF = (float)sr;

    // Normalize drive (UI knob spans 0..1.72) to smooth 0..1 musical curve.
    const float dNorm = std::clamp(drive / 1.72f, 0.0f, 1.0f);
    const float dCurve = dNorm * (0.45f + 0.55f * dNorm);

    // Per-circuit gain staging, feedback, inter-stage coupling & output match
    float preGain = 0.95f;
    float powerDrive = 1.0f;
    float compGain = 0.50f;
    float fbAmt = 0.0f;
    float biasBase = 0.04f;
    float biasScale = 0.10f;
    float interHpCoef = interHp122;
    float midBarkAmt = 0.0f;
    float cabRollHz = 5200.0f;

    switch (driveType) {
    case Tube122: // Classic Leslie 122 12AU7 -> 6550 push-pull + negative feedback
      preGain = 1.05f + dCurve * 10.50f;
      powerDrive = 1.05f + dCurve * 1.55f;
      compGain = 0.50f / (1.0f + 1.05f * std::sqrt(dCurve) + 0.42f * dCurve);
      fbAmt = 0.18f * dCurve;
      biasBase = 0.04f;
      biasScale = 0.24f;
      interHpCoef = interHp122;
      midBarkAmt = 0.38f * dCurve;
      cabRollHz = 5600.0f;
      break;

    case Grind147: // Leslie 147 hot 12AX7 triode + dynamic grid-current bias
      preGain = 1.05f + dCurve * 8.80f;
      powerDrive = 1.05f + dCurve * 1.35f;
      compGain = 0.50f / (1.0f + 1.05f * std::sqrt(dCurve) + 0.40f * dCurve);
      fbAmt = 0.10f * dCurve;
      biasBase = 0.06f;
      biasScale = 0.32f;
      interHpCoef = interHp147;
      midBarkAmt = 0.48f * dCurve;
      cabRollHz = 5600.0f;
      break;

    case LordStack: // Deep Purple / Jon Lord dual-12AX7 + EL34 Plexi stack
      preGain = 1.15f + dCurve * 14.50f;
      powerDrive = 1.25f + dCurve * 1.85f;
      compGain = 0.48f / (1.0f + 1.30f * std::sqrt(dCurve) + 0.45f * dCurve);
      fbAmt = 0.06f * dCurve;
      biasBase = 0.08f;
      biasScale = 0.26f;
      interHpCoef = interHpLord;
      midBarkAmt = 0.78f * dCurve;
      cabRollHz = 4700.0f;
      break;

    case WarmIron: // Heavy vintage iron transformer core hysteresis + 2nd-harm bloom
    default:
      preGain = 1.05f + dCurve * 6.20f;
      powerDrive = 1.05f + dCurve * 1.20f;
      compGain = 0.50f / (1.0f + 0.85f * std::sqrt(dCurve) + 0.32f * dCurve);
      fbAmt = 0.12f * dCurve;
      biasBase = 0.08f;
      biasScale = 0.36f;
      interHpCoef = interHpIron;
      midBarkAmt = 0.15f * dCurve;
      cabRollHz = 5200.0f;
      break;
    }

    // Pre-drive HF smoothing keeps saturation vocal in 150-6200 Hz midrange
    const float preFc = std::clamp(6200.0f - 1000.0f * dCurve, 4000.0f, srF * 0.43f);
    const float preCoef = 1.0f - std::exp(-kTwoPi * preFc / srF);

    // Expressive full-sweep Tone:
    //   0.0 .. 0.5 : warm dark mahogany (900 Hz) -> open neutral (4.2 kHz)
    //   0.5 .. 1.0 : opens top ceiling to 8.5 kHz + adds 2.1..6.2 kHz presence bite (+0..+6.5 dB)
    const float toneBright = std::max(0.0f, (tone - 0.5f) * 2.0f);
    const float toneDarkT = std::min(1.0f, tone * 2.0f);
    const float rawToneHz = 900.0f * std::pow(4.65f, toneDarkT) + toneBright * 4300.0f;
    const float maxHz = cabRollHz + toneBright * 3000.0f;
    const float toneFc = std::clamp(std::min(rawToneHz, maxHz), 850.0f, srF * 0.44f);
    const float toneCoef = 1.0f - std::exp(-kTwoPi * toneFc / srF);
    const float twoPoleBlend = std::clamp(0.55f + 0.25f * dCurve - 0.35f * toneBright, 0.15f, 0.85f);
    const float presenceBoost = toneBright * 1.15f; // up to ~+6.5 dB upper-mid/presence bite

    const float subTighten = 0.25f + 0.38f * dCurve;
    const float beefAmt = (driveType == WarmIron) ? (0.72f + 0.22f * dCurve) : (0.58f + 0.10f * dCurve);

    for (int s = 0; s < n; ++s) {
      swellSmoothed += swellCoef * (swellTarget - swellSmoothed);

      // 1. AO-28 Swell pedal + low-level bass loudness contour
      const float in = data[s];
      swellBassZ += swellBassCoef * (in - swellBassZ);
      const float swellGain =
          swellSmoothed * swellSmoothed * (1.35f - 0.35f * swellSmoothed);
      const float bassLift = (1.0f - swellSmoothed) * 0.58f * swellSmoothed;
      const float swelled = in * swellGain + swellBassZ * (bassLift * 0.72f);

      // 2. Woody low-mid beef & coupling-cap sub-rumble control BEFORE clipping
      subSplitZ += subSplitCoef * (swelled - subSplitZ);
      const float tightLow = swelled - subTighten * subSplitZ;

      beefLpZ += beefLpCoef * (tightLow - beefLpZ);
      const float woodyMid = beefLpZ - subSplitZ;
      const float beefed = tightLow + beefAmt * woodyMid;

      preLpZ1 += preCoef * (beefed - preLpZ1);
      preLpZ2 += preCoef * (preLpZ1 - preLpZ2);
      const float curIn = preLpZ1 + (preLpZ2 - preLpZ1) * (0.20f + 0.55f * dCurve);

      // 3. Dynamic grid-current cathode bias, power-supply sag & 120 Hz B+ ripple
      const float absIn = std::abs(curIn);
      biasEnv += (absIn > biasEnv ? biasAtkCoef : biasRelCoef) * (absIn - biasEnv);
      const float nextRippleCos = rippleCos * rippleCosInc - rippleSin * rippleSinInc;
      rippleSin = rippleSin * rippleCosInc + rippleCos * rippleSinInc;
      rippleCos = nextRippleCos;
      const float bPlusRipple = rippleSin * (0.004f * dCurve * std::min(1.0f, biasEnv * 2.0f));
      const float dynBias = (biasBase + dCurve * biasScale) * (0.45f + 0.55f * std::min(1.0f, biasEnv * 2.2f));
      const float biasOffset = std::tanh(dynBias * 0.85f);
      const float sagGain = preGain * (1.0f + bPlusRipple) *
                            (1.0f / (1.0f + (0.22f + 0.32f * dCurve) * biasEnv));

      // 4. 4x oversampled dual-stage ADAA tube + inter-stage coupling + feedback
      const float delta = 0.25f * (curIn - prevSample);
      float u = prevSample;
      float aaOut = 0.0f;
      for (int os = 0; os < 4; ++os) {
        u += delta;
        const float y = processTubeStage4x(u * sagGain, dynBias, biasOffset,
                                           powerDrive, fbAmt, interHpCoef,
                                           0.55f * dCurve, midBarkAmt);
        // 2-pole Butterworth DF-II transposed anti-aliasing filter
        aaOut = aaB0 * y + aaZ1;
        aaZ1 = aaB1 * y - aaA1 * aaOut + aaZ2;
        aaZ2 = aaB2 * y - aaA2 * aaOut;
      }
      prevSample = curIn;

      // 5. 15 Hz DC blocker
      const float dcOut = aaOut - dcX + dcR * dcY;
      dcX = aaOut;
      dcY = dcOut;

      // 6. Level-matched output + warm 230 Hz mahogany body
      const float leveled = dcOut * compGain;
      warmBodyZ += warmBodyCoef * (leveled - warmBodyZ);
      const float bodyWeight = (driveType == WarmIron) ? (0.34f + 0.22f * dCurve) : (0.24f + 0.06f * dCurve);
      const float withBody = leveled + bodyWeight * warmBodyZ;

      // 7. Full-sweep Tone (LPF below 12 o'clock, presence shelf bite above 12 o'clock)
      toneZ1 += toneCoef * (withBody - toneZ1);
      toneZ2 += toneCoef * (toneZ1 - toneZ2);
      float toned = toneZ1 + twoPoleBlend * (toneZ2 - toneZ1);
      if (presenceBoost > 0.001f) {
        presLpZ += presLpCoef * (toned - presLpZ);
        presHpZ += presHpCoef * (presLpZ - presHpZ);
        toned += presenceBoost * (presLpZ - presHpZ);
      }
      data[s] = toned;
    }

    const float rippleMagSq = rippleCos * rippleCos + rippleSin * rippleSin;
    if (rippleMagSq > 1.0e-6f) {
      const float invMag = 1.0f / std::sqrt(rippleMagSq);
      rippleCos *= invMag;
      rippleSin *= invMag;
    } else {
      rippleCos = 1.0f;
      rippleSin = 0.0f;
    }
  }

private:
  // Overflow-free antiderivative of tanh(x): F1(x) = ln(cosh(x))
  static inline float tanhF1(float x) noexcept {
    const float ax = std::abs(x);
    return ax + std::log1p(std::exp(-2.0f * ax)) - 0.69314718056f;
  }

  // 1st-order ADAA tanh waveshaper (kills foldback harmonics at high drive)
  static inline float adaaTanh(float x, float &prevX, float &prevF1) noexcept {
    const float f1 = tanhF1(x);
    const float dx = x - prevX;
    float y;
    if (std::abs(dx) > 1.0e-4f)
      y = (f1 - prevF1) / dx;
    else
      y = std::tanh(0.5f * (x + prevX));
    prevX = x;
    prevF1 = f1;
    return y;
  }

  inline float processTubeStage4x(float x, float bias, float biasOffset,
                                  float powerDrive, float fbAmt,
                                  float interHpCoef, float interHpMix,
                                  float midBarkAmt) noexcept {
    // Negative feedback from power stage (tightens knee like real Leslie 122)
    const float stage1In = x - fbAmt * fbZ;

    // Stage 1: Asymmetric 12AU7/12AX7 triode with 1st-order ADAA
    const float s1 = adaaTanh((stage1In + bias) * 0.85f, adaa1PrevX, adaa1PrevF1) - biasOffset;

    // Drive-proportional sub-tightening: zero low-mid loss when clean,
    // gently keeps sub-bass articulate only as drive gets pushed hard.
    interHpZ += interHpCoef * (s1 - interHpZ);
    float coupled = s1 - interHpMix * interHpZ;

    // Optional vocal mid-bark emphasis (1.0 - 2.6 kHz) between stages
    if (midBarkAmt > 0.001f) {
      midBarkLpZ += midBarkLpCoef * (coupled - midBarkLpZ);
      midBarkHpZ += midBarkHpCoef * (midBarkLpZ - midBarkHpZ);
      coupled += midBarkAmt * (midBarkLpZ - midBarkHpZ);
    }

    // Output/inter-stage transformer magnetic slew softness
    const float slewC = (driveType == WarmIron) ? xformerSlewIron : xformerSlewCoef;
    xformerZ += slewC * (coupled - xformerZ);
    const float xfBlend = (driveType == WarmIron) ? 0.78f : 0.35f;
    const float xf = xfBlend * xformerZ + (1.0f - xfBlend) * coupled;

    // Stage 2: 6550 / EL34 push-pull power stage with 1st-order ADAA
    const float s2 = adaaTanh(xf * powerDrive, adaa2PrevX, adaa2PrevF1);
    fbZ = s2;
    return s2;
  }

  double sr = 44100.0;
  float drive = 0.22f, tone = 0.60f;
  int driveType = Tube122;
  float swellTarget = 0.85f, swellSmoothed = 0.85f;

  float swellCoef = 0.004f;
  float swellBassCoef = 0.025f;
  float subSplitCoef = 0.015f;
  float beefLpCoef = 0.08f;
  float warmBodyCoef = 0.03f;
  float dcR = 0.9978f;
  float biasAtkCoef = 0.004f;
  float biasRelCoef = 0.0003f;
  float aaB0 = 0.25f, aaB1 = 0.5f, aaB2 = 0.25f, aaA1 = 0.0f, aaA2 = 0.0f;
  float interHp122 = 0.005f, interHp147 = 0.006f, interHpLord = 0.008f, interHpIron = 0.003f;
  float midBarkLpCoef = 0.09f, midBarkHpCoef = 0.03f;
  float xformerSlewCoef = 0.22f;
  float xformerSlewIron = 0.09f;
  float presHpCoef = 0.26f, presLpCoef = 0.58f;
  float rippleCosInc = 0.99985f;
  float rippleSinInc = 0.01709f;
  float rippleCos = 1.0f;
  float rippleSin = 0.0f;

  float swellBassZ = 0.0f;
  float subSplitZ = 0.0f;
  float beefLpZ = 0.0f;
  float warmBodyZ = 0.0f;
  float preLpZ1 = 0.0f, preLpZ2 = 0.0f;
  float prevSample = 0.0f;
  float aaZ1 = 0.0f, aaZ2 = 0.0f;
  float interHpZ = 0.0f;
  float midBarkLpZ = 0.0f, midBarkHpZ = 0.0f;
  float xformerZ = 0.0f;
  float fbZ = 0.0f;
  float adaa1PrevX = 0.0f, adaa1PrevF1 = 0.0f;
  float adaa2PrevX = 0.0f, adaa2PrevF1 = 0.0f;
  float biasEnv = 0.0f;
  float dcX = 0.0f, dcY = 0.0f;
  float toneZ1 = 0.0f, toneZ2 = 0.0f;
  float presHpZ = 0.0f, presLpZ = 0.0f;
};

} // namespace B3
