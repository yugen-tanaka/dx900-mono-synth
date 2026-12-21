// Pure C++20 circuit-level model of SYN-27 Vibrato & Growl modulators:
//   - VIBRATO OSC (IC2 TL082CP, C28 = 22 nF / 223, Q20 polarity switch, LF 150k/150k/200k)
//   - VIBRATO DELAY (~350 ms Q32 2SK44D gate ramp, bypassed when Touch Vibrato is active)
//   - VIBRATO VCA (Q39 2SC1583 matched diff pair + IC6a NJM4558DD diff amp, VBD / S- control)
//   - GROWL OSC (IC3 NJM4558DD, C16 = 0.47 uF BP, 180k, 47k/220k -> ~13.83 Hz)
//   - GROWL VCA (Q36 2SC1583 + IC6b, GWL = S- when Touch Growl is active)
// Zero JUCE dependencies, zero heap allocations.
#pragma once

#include <algorithm>
#include <cmath>

namespace dx900::synth::dsp
{

struct Syn27ModulatorOutputs
{
    double vibratoVolts = 0.0;  // VCA output (AC-coupled, feeds IC5b pin 6 via 470k)
    double growlVolts = 0.0;    // VCA output (AC-coupled, feeds VCF GWL input)
    double delayGain = 0.0;     // 0..1 Q32 Vibrato Delay soft-start gain
    double vibratoLfo = 0.0;    // Raw bipolar triangle [-1, +1]
    double growlLfo = 0.0;      // Raw bipolar triangle [-1, +1]
};

class Syn27Modulators
{
public:
    // VIBRATO OSC (IC2 TL082CP) constants
    static constexpr double kVibCapFarads = 22.0e-9; // C28 = 223 (22 nF)
    static constexpr double kVibRIntAOhms = 150000.0;
    static constexpr double kVibRIntBOhms = 150000.0;
    static constexpr double kVibRPos1Ohms = 200000.0;
    static constexpr double kVibRPos2Ohms = 100000.0;
    static constexpr double kVibVSatVolts = 13.5;
    static constexpr double kVibTriHalfPeakVolts = 4.64; // Half of ~9.28 Vpp
    static constexpr double kVibDelayTauSeconds = 0.145; // Q32 gate RC -> ~350 ms onset

    // GROWL OSC (IC3 NJM4558DD) constants
    static constexpr double kGrowlCapFarads = 0.47e-6; // C16 = 474 BP (0.47 uF)
    static constexpr double kGrowlRIntOhms = 180000.0;
    static constexpr double kGrowlRHyst1Ohms = 47000.0;
    static constexpr double kGrowlRHyst2Ohms = 220000.0;
    static constexpr double kOpAmpVSatVolts = 13.5;

    // Differential OTA VCAs (Q39 / Q36 2SC1583 + IC6a/b) and Q32 Vibrato Delay divider
    static constexpr double kOtaRInOhms = 100000.0;
    static constexpr double kOtaRGndOhms = 1500.0;
    static constexpr double kOtaRColOhms = 10000.0;
    static constexpr double kOtaRTailOhms = 10000.0;
    static constexpr double kVibDelayRSer1Ohms = 100000.0; // R217 (104)
    static constexpr double kVibDelayRGndOhms = 10000.0;   // R35 (103 to GND || Q32)
    static constexpr double kVibDelayRSer2Ohms = 100000.0; // Post-Q32 series resistor
    static constexpr double kVibDelayDivRatio = kVibDelayRGndOhms / (kVibDelayRSer1Ohms + kVibDelayRGndOhms);
    static constexpr double kVibDelayRThOhms = (kVibDelayRSer1Ohms * kVibDelayRGndOhms)
        / (kVibDelayRSer1Ohms + kVibDelayRGndOhms);
    static constexpr double kVibVcaRInTotalOhms = kOtaRInOhms + kVibDelayRSer2Ohms + kVibDelayRThOhms;
    static constexpr double kOtaDiffLoadOhms = 7868.0; // Exact 10k // 27k IC6a/b differential load
    static constexpr double kOtaAcCouplingFactor = 0.991;
    static constexpr double kThermalVolts = 0.025864;

    void prepare(double sampleRate) noexcept
    {
        sampleRate_ = (sampleRate > 100.0) ? sampleRate : 48000.0;
    }

    void reset() noexcept
    {
        vibPhase_ = 0.0;
        growlPhase_ = 0.0;
        delayEnv_ = 0.0;
        prevGateHigh_ = false;
    }

    [[nodiscard]] static double vibratoFreqHz(double lfCv) noexcept
    {
        constexpr double rTh = 1.0 / (1.0 / 100000.0 + 1.0 / 100000.0 + 1.0 / 110000.0);
        constexpr double vThHi = (-15.0 / 110000.0 + kVibVSatVolts / 100000.0) * rTh;
        constexpr double vThLo = (-15.0 / 110000.0 - kVibVSatVolts / 100000.0) * rTh;
        constexpr double deltaV = vThHi - vThLo;

        const double vPlus = lfCv * (kVibRPos2Ohms / (kVibRPos1Ohms + kVibRPos2Ohms));
        const double iUp = std::max(1.0e-12, (vPlus - 0.020) / kVibRIntBOhms);
        const double iDn = std::max(1.0e-12, (lfCv - vPlus) / (kVibRIntAOhms + kVibRIntBOhms));
        const double tHalfUp = (kVibCapFarads * deltaV) / iUp;
        const double tHalfDn = (kVibCapFarads * deltaV) / iDn;
        return 1.0 / (tHalfUp + tHalfDn);
    }

    [[nodiscard]] static double growlFreqHz() noexcept
    {
        constexpr double period = 4.0 * kGrowlRIntOhms * kGrowlCapFarads
            * (kGrowlRHyst1Ohms / kGrowlRHyst2Ohms);
        return 1.0 / period;
    }

    [[nodiscard]] static double growlTriPeakVolts() noexcept
    {
        return kOpAmpVSatVolts * (kGrowlRHyst1Ohms / kGrowlRHyst2Ohms);
    }

    [[nodiscard]] static double evaluateOtaVca(double vinVolts,
                                               double ctrlVolts,
                                               double rInOhms = kOtaRInOhms) noexcept
    {
        if (ctrlVolts >= -0.35)
            return 0.0;

        double vBe = 0.45;
        double iTail = std::max(0.0, (-vBe - ctrlVolts) / kOtaRTailOhms);
        for (int it = 0; it < 4; ++it)
        {
            if (iTail <= 1.0e-11)
                return 0.0;
            vBe = kThermalVolts * std::log(std::max(1.0e-18, 0.5 * iTail) / 1.5e-14);
            iTail = std::max(0.0, (-vBe - ctrlVolts) / kOtaRTailOhms);
        }
        if (iTail <= 0.0)
            return 0.0;

        const double rB1Th = (rInOhms * kOtaRGndOhms) / (rInOhms + kOtaRGndOhms);
        constexpr double rB2Th = kOtaRGndOhms;
        const double rPi = 250.0 * kThermalVolts / std::max(1.0e-12, 0.5 * iTail);
        const double baseAtten = (2.0 * rPi) / (2.0 * rPi + rB1Th + rB2Th + 30.0);
        const double vDiff = vinVolts * (kOtaRGndOhms / (rInOhms + kOtaRGndOhms)) * baseAtten;

        constexpr double alphaT = 250.0 / 251.0;
        const double diC = alphaT * iTail * std::tanh(vDiff / (2.0 * kThermalVolts));
        return diC * kOtaDiffLoadOhms * kOtaAcCouplingFactor;
    }

    Syn27ModulatorOutputs processSample(
        double lfCv,
        double vbdCv,
        bool gateHigh,
        bool touchVibratoOn = false,
        bool touchGrowlOn = false,
        double touchSMinusVolts = 0.0) noexcept
    {
        const double dt = 1.0 / sampleRate_;
        const double fVib = vibratoFreqHz(lfCv);
        const double fGrowl = growlFreqHz();

        if (gateHigh && !prevGateHigh_)
            delayEnv_ = 0.0;
        prevGateHigh_ = gateHigh;

        double delayGain = 0.0;
        if (touchVibratoOn)
        {
            delayGain = 1.0;
        }
        else if (gateHigh)
        {
            const double alpha = 1.0 - std::exp(-dt / kVibDelayTauSeconds);
            delayEnv_ += alpha * (1.0 - delayEnv_);
            delayGain = std::max(0.0, delayEnv_ * delayEnv_);
        }
        else
        {
            const double alpha = 1.0 - std::exp(-dt / 0.040);
            delayEnv_ += alpha * (0.0 - delayEnv_);
            delayGain = delayEnv_;
        }

        vibPhase_ += fVib * dt;
        vibPhase_ -= std::floor(vibPhase_);
        growlPhase_ += fGrowl * dt;
        growlPhase_ -= std::floor(growlPhase_);

        const double vibTriNorm = 1.0 - 4.0 * std::abs(vibPhase_ - 0.5);
        const double growlTriNorm = 1.0 - 4.0 * std::abs(growlPhase_ - 0.5);

        const double vibVIn = vibTriNorm * (kVibTriHalfPeakVolts * kVibDelayDivRatio * delayGain);
        const double vVibCtrl = touchVibratoOn ? touchSMinusVolts : vbdCv;
        const double vibOut = evaluateOtaVca(vibVIn, vVibCtrl, kVibVcaRInTotalOhms);

        const double growlVIn = growlTriNorm * growlTriPeakVolts();
        const double vGwlCtrl = touchGrowlOn ? touchSMinusVolts : 0.0;
        const double growlOut = evaluateOtaVca(growlVIn, vGwlCtrl);

        return Syn27ModulatorOutputs{
            vibOut,
            growlOut,
            delayGain,
            vibTriNorm,
            growlTriNorm};
    }

private:
    double sampleRate_ = 48000.0;
    double vibPhase_ = 0.0;
    double growlPhase_ = 0.0;
    double delayEnv_ = 0.0;
    bool prevGateHigh_ = false;
};

} // namespace dx900::synth::dsp
