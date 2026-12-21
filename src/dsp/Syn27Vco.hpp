// Pure C++20 circuit-level model of SYN-27 VCO Core, RANGE & Waveform Shaper:
//   - IC5b CV Summer: KCV (Vr.6 + 27k + 2.2k), SB (1.3M R87), BD (1.2M R86),
//     TUNE (5.6M R98), Vibrato (470k), Vr.7 TUNE ADJ (220k R146),
//     Feedback (16.2k R105 + Vr.5), and RANGE (Q6/Q7/Q8 +10V / 40k/80k/160k).
//   - Tempco Divider: 47k 1% -> 1k 1% + 39 ohm (+3600ppm/C) = 22.84 mV/OCT.
//   - IC7 uA726HC Exponential Converter & 182J (1.8 nF) Sawtooth Oscillator
//     rendered band-limited via PolyBLEP at sampleRate.
//   - Waveform Shaper: Q5/Q19 WTH PWM comparator, Q15/Q16 SQR selector, Q17/Q24 O-F FM.
// Zero JUCE dependencies, zero heap allocations.
#pragma once

#include <algorithm>
#include <cmath>

namespace dx900::synth::dsp
{

struct Syn27VcoOutputs
{
    double audioOut = 0.0;    // Normalized audio signal [-1, +1] to VCF VCO input
    double ofModOut = 0.0;    // AC-coupled O-F VCO->VCF FM signal (zero if O-F inactive)
    double sawOut = 0.0;      // Band-limited bipolar sawtooth [-1, +1]
    double pulseOut = 0.0;    // Band-limited DC-compensated variable-width pulse
    double frequencyHz = 0.0; // Instantaneous VCO frequency (Hz)
    double dutyCycle = 0.5;   // Instantaneous WTH pulse width (0.05..0.95)
};

class Syn27Vco
{
public:
    static constexpr double kKcvR27kOhms = 27000.0;
    static constexpr double kKcvR2k2Ohms = 2200.0;
    static constexpr double kVr6MaxOhms = 2000.0;
    static constexpr double kVr5MaxOhms = 2000.0;
    static constexpr double kR105FbOhms = 16200.0;
    static constexpr double kVr7MaxOhms = 10000.0;
    static constexpr double kR146TuneAdjOhms = 220000.0;

    static constexpr double kDefaultVr5Pos = 0.348; // R_fb = 16,896 ohm
    static constexpr double kDefaultVr6Pos = 0.400; // R_kcv = 30,000 ohm
    static constexpr double kDefaultVr7Pos = 0.500;

    static constexpr double kR98TuneOhms = 5600000.0;
    static constexpr double kR87SbOhms = 1300000.0;
    static constexpr double kR86BdOhms = 1200000.0;
    static constexpr double kRVibSumOhms = 470000.0;

    static constexpr double kRange4fOhms = 40000.0;
    static constexpr double kRange16fOhms = 80000.0;
    static constexpr double kRange32fOhms = 160000.0;

    static constexpr double kTempcoTopOhms = 47000.0;
    static constexpr double kTempcoBotOhms = 1039.0; // 1k 1% + 39 ohm
    static constexpr double kTempcoDivRatio = kTempcoBotOhms / (kTempcoTopOhms + kTempcoBotOhms);
    static constexpr double kUa726VoltsPerOct = 0.02284;
    static constexpr double kOpAmpVSatVolts = 13.5;

    static constexpr double kWthSquareCvVolts = 4.691;
    static constexpr double kWthSpanVolts = 8.70;
    static constexpr double kOfAcTauSeconds = 10.0e-9 * 1000.0; // 10 us AC high-pass

    void prepare(double sampleRate) noexcept
    {
        sampleRate_ = (sampleRate > 100.0) ? sampleRate : 48000.0;
    }

    void reset() noexcept
    {
        phase_ = 0.0;
        ofPrevX_ = 0.0;
        ofPrevY_ = 0.0;
    }

    void setTrimmers(double vr5Pos, double vr6Pos, double vr7Pos) noexcept
    {
        vr5Pos_ = std::clamp(vr5Pos, 0.0, 1.0);
        vr6Pos_ = std::clamp(vr6Pos, 0.0, 1.0);
        vr7Pos_ = std::clamp(vr7Pos, 0.0, 1.0);
    }

    [[nodiscard]] static double computeBaseVoltage(
        double kcvVolts,
        bool range32f,
        bool range16f,
        bool range4f,
        double tuneVolts = 0.0,
        double autoBendVolts = 0.0,
        double bendSenseVolts = 0.0,
        double vibratoVolts = 0.0,
        double vr5 = kDefaultVr5Pos,
        double vr6 = kDefaultVr6Pos,
        double vr7 = kDefaultVr7Pos) noexcept
    {
        const double rFb = kR105FbOhms + vr5 * kVr5MaxOhms;
        const double rKcv = kKcvR27kOhms + kKcvR2k2Ohms + vr6 * kVr6MaxOhms;
        const double rTadjEff = kR146TuneAdjOhms + vr7 * (1.0 - vr7) * kVr7MaxOhms;
        const double vVr7 = 10.0 * vr7;

        double iSum = kcvVolts / rKcv
            + tuneVolts / kR98TuneOhms
            + autoBendVolts / kR86BdOhms
            + bendSenseVolts / kR87SbOhms
            + vibratoVolts / kRVibSumOhms
            + vVr7 / rTadjEff;

        if (!range32f)
            iSum += 10.0 / kRange32fOhms;
        if (!range16f)
            iSum += 10.0 / kRange16fOhms;
        if (!range4f)
            iSum += 10.0 / kRange4fOhms;

        const double vIc5b = std::clamp(-iSum * rFb, -kOpAmpVSatVolts, kOpAmpVSatVolts);
        return vIc5b * kTempcoDivRatio;
    }

    [[nodiscard]] static double computeFrequencyHz(
        double kcvVolts,
        bool range32f,
        bool range16f,
        bool range4f,
        double tuneVolts = 0.0,
        double autoBendVolts = 0.0,
        double bendSenseVolts = 0.0,
        double vibratoVolts = 0.0,
        double vr5 = kDefaultVr5Pos,
        double vr6 = kDefaultVr6Pos,
        double vr7 = kDefaultVr7Pos) noexcept
    {
        // Compile-time exact reference at A4 (MIDI 69, KCV = -5.15625 V, 8' 16F=true)
        const double vBaseRef = computeBaseVoltage(
            -5.15625, false, true, false, 0.0, 0.0, 0.0, 0.0,
            kDefaultVr5Pos, kDefaultVr6Pos, kDefaultVr7Pos);
        const double vBase = computeBaseVoltage(
            kcvVolts, range32f, range16f, range4f,
            tuneVolts, autoBendVolts, bendSenseVolts, vibratoVolts,
            vr5, vr6, vr7);
        return 440.0 * std::exp2((vBase - vBaseRef) / kUa726VoltsPerOct);
    }

    [[nodiscard]] static double computePulseDuty(double wthCv) noexcept
    {
        const double duty = 0.50 - (wthCv - kWthSquareCvVolts) / kWthSpanVolts;
        return std::clamp(duty, 0.05, 0.95);
    }

    Syn27VcoOutputs processSample(
        double kcvVolts,
        bool range32f,
        bool range16f,
        bool range4f,
        bool sqrActive,
        bool ofActive,
        double wthCv,
        double tuneVolts = 0.0,
        double autoBendVolts = 0.0,
        double bendSenseVolts = 0.0,
        double vibratoVolts = 0.0) noexcept
    {
        const double freqRaw = computeFrequencyHz(
            kcvVolts, range32f, range16f, range4f,
            tuneVolts, autoBendVolts, bendSenseVolts, vibratoVolts,
            vr5Pos_, vr6Pos_, vr7Pos_);
        const double nyquistSafe = 0.45 * sampleRate_;
        const double freq = std::clamp(freqRaw, 1.0, nyquistSafe);
        const double dt = freq / sampleRate_;
        const double duty = computePulseDuty(wthCv);

        // Naive sawtooth [0, 1) -> [-1, +1] + PolyBLEP anti-aliasing at phase wrap 0
        double saw = 2.0 * phase_ - 1.0;
        saw -= polyBlep(phase_, dt);

        // Naive pulse (1 for t < duty else -1) + DC-compensation & dual-edge PolyBLEP
        double pulse = (phase_ < duty) ? 1.0 : -1.0;
        pulse += polyBlep(phase_, dt);
        double shiftedPhase = phase_ - duty;
        if (shiftedPhase < 0.0)
            shiftedPhase += 1.0;
        pulse -= polyBlep(shiftedPhase, dt);

        // Select SQR/Pulse (SQR=true) vs Sawtooth (SQR=false)
        const double audioOut = sqrActive ? pulse : saw;

        // O-F (VCO -> VCF modulation): AC-coupled via 10 nF + 1 kOhm (10 us HPF) when Q17/Q24 ON
        const double sampleDt = 1.0 / sampleRate_;
        const double alphaHp = kOfAcTauSeconds / (kOfAcTauSeconds + sampleDt);
        const double hp = alphaHp * (ofPrevY_ + saw - ofPrevX_);
        ofPrevX_ = saw;
        ofPrevY_ = hp;
        const double ofModOut = ofActive ? hp : 0.0;

        phase_ += dt;
        if (phase_ >= 1.0)
            phase_ -= 1.0;

        return Syn27VcoOutputs{
            audioOut,
            ofModOut,
            saw,
            pulse,
            freq,
            duty};
    }

private:
    [[nodiscard]] static double polyBlep(double t, double dt) noexcept
    {
        if (dt <= 0.0)
            return 0.0;
        if (t < dt)
        {
            const double u = t / dt;
            return u + u - u * u - 1.0;
        }
        if (t > 1.0 - dt)
        {
            const double u = (t - 1.0) / dt;
            return u * u + u + u + 1.0;
        }
        return 0.0;
    }

    double sampleRate_ = 48000.0;
    double vr5Pos_ = kDefaultVr5Pos;
    double vr6Pos_ = kDefaultVr6Pos;
    double vr7Pos_ = kDefaultVr7Pos;

    double phase_ = 0.0;
    double ofPrevX_ = 0.0;
    double ofPrevY_ = 0.0;
};

} // namespace dx900::synth::dsp
