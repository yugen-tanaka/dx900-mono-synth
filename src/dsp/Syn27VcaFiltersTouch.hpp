// Pure C++20 circuit-level models of SYN-27 output & control blocks:
//   - VCA: Q33 (2SC1583 diff pair) + Q1 (2SA564 shunt) + Q9 (2SC536 sink) + Vr.1 + IC13b (TL082CP)
//   - HPF: 3.3 nF + 2.2M // Q46 27k (HP2) // Q45 10k (HP1) -> IC13a (TL082CP)
//   - Voice Filter (3-band MFB: IC10b 707 Hz, IC10a 1174 Hz, IC11b 2843 Hz) & VCE Bridge (Q25/Q26/IC11a)
//   - Touch Sensor (Q22/D3/IC4a/IC4b) & SW-32 Panel Pots (BRILLIANCE, SYNTHESIZER VOLUME, TOUCH SENS)
// Zero JUCE dependencies, zero heap allocations.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace dx900::synth::dsp
{

struct Syn27VcaControlSolution
{
    double vQ1Base = 0.0;
    double vQ9Base = 0.0;
    double iTailAmps = 0.0;
    double linearGain = 0.0;
};

struct Syn27TouchOutputs
{
    double sMinusVolts = 0.0; // [0, -10] V (scales Growl & Vibrato VCA)
    double sPlusVolts = 0.0;  // [0, +10] V (drives WOW brilliance, Pitch Bend / Up-Down if engaged)
};

class Syn27Vca
{
public:
    static constexpr double kVPlus15s = 15.0;
    static constexpr double kVMinus15s = -15.0;
    static constexpr double kVPlus10 = 10.0;
    static constexpr double kThermalVolts = 0.025864;

    static constexpr double kNpnIs = 1.5e-14;
    static constexpr double kNpnBf = 220.0;
    static constexpr double kPnpIs = 2.0e-14;
    static constexpr double kPnpBf = 250.0;
    static constexpr double kQ33Bf = 250.0;
    static constexpr double kVafVolts = 80.0;
    static constexpr double kIkfAmps = 0.15;

    static constexpr double kRInSerOhms = 100000.0;
    static constexpr double kCInFarads = 1.0e-6;
    static constexpr double kRBaseBiasOhms = 1500.0;
    static constexpr double kInDivider = kRBaseBiasOhms / (kRInSerOhms + kRBaseBiasOhms);
    static constexpr double kRColLoadOhms = 10000.0;
    static constexpr double kRDiffInOhms = 10000.0;
    static constexpr double kRDiffFbOhms = 470000.0;
    static constexpr double kTransOhms =
        (kRDiffFbOhms / (kRColLoadOhms + kRDiffInOhms)) * kRColLoadOhms; // 235 kOhm

    static constexpr double kRTailOhms = 22000.0;
    static constexpr double kRAeoOhms = 470000.0;
    static constexpr double kRBleedM15Ohms = 5600000.0;
    static constexpr double kRLevOhms = 39000.0;
    static constexpr double kRVr1SerOhms = 270000.0;
    static constexpr double kVr1MaxOhms = 50000.0;
    static constexpr double kRTempcoOhms = 1800.0;
    static constexpr double kDefaultVr1Pos = 0.500;

    void prepare(double sampleRate) noexcept
    {
        sampleRate_ = (sampleRate > 100.0) ? sampleRate : 48000.0;
        constexpr double kFcAcHz = 1.0 / (2.0 * std::numbers::pi * kRInSerOhms * kCInFarads);
        const double gAc = std::tan(std::numbers::pi * kFcAcHz / sampleRate_);
        gAc_ = gAc / (1.0 + gAc);
    }

    void reset() noexcept
    {
        inHpfState_ = 0.0;
        hasCache_ = false;
        lastAeo_ = 0.0;
        lastLev_ = 0.0;
        lastVr1_ = kDefaultVr1Pos;
        warmVb9_ = 0.50;
        warmIc9_ = 0.0;
        warmIe1_ = 0.0;
        cachedSol_ = {};
    }

    void setTrimmer(double vr1Pos) noexcept
    {
        vr1Pos_ = std::clamp(vr1Pos, 0.0, 1.0);
    }

    [[nodiscard]] static Syn27VcaControlSolution solveControl(
        double aeoVolts,
        double levVolts,
        double vr1Pos = kDefaultVr1Pos) noexcept
    {
        const double vr1 = std::clamp(vr1Pos, 0.0, 1.0);
        const double vVr1 = kVPlus15s * vr1;
        const double rVr1Th = vr1 * (1.0 - vr1) * kVr1MaxOhms;
        const double rVr1Ser = kRVr1SerOhms + rVr1Th;

        const double gQ1b = 1.0 / rVr1Ser + 1.0 / kRLevOhms + 1.0 / kRTempcoOhms;
        const double rQ1bTh = 1.0 / gQ1b;
        const double vQ1bOc = (vVr1 / rVr1Ser + levVolts / kRLevOhms) * rQ1bTh;

        if (aeoVolts <= 0.15)
        {
            return Syn27VcaControlSolution{vQ1bOc, -1.0, 0.0, 0.0};
        }

        const double vQ33e = kVPlus10 - 0.65;
        const double iTailMax = std::max(1.0e-6, (vQ33e - 0.10) / kRTailOhms);

        double vB9 = 0.50;
        double iC9 = 0.0;
        double iE1 = 0.0;
        double vQ1b = vQ1bOc;

        for (int iter = 0; iter < 40; ++iter)
        {
            const double iIn =
                (aeoVolts - vB9) / kRAeoOhms + (kVMinus15s - vB9) / kRBleedM15Ohms;
            if (iIn <= 1.0e-12 && vB9 < 0.1)
            {
                return Syn27VcaControlSolution{vQ1bOc, vB9, 0.0, 0.0};
            }

            const double vCe9 = std::max(0.08, vQ33e - kRTailOhms * std::min(iC9, iTailMax));
            const double iB9Est = iC9 / kNpnBf;
            const double vBe9 = vB9 - (iC9 + iB9Est) * 0.5 - iB9Est * 20.0;
            const double i0_9 = kNpnIs * (std::exp(std::min(38.0, vBe9 / kThermalVolts)) - 1.0);
            const double qB9 =
                (0.5 + std::sqrt(0.25 + std::max(0.0, i0_9) / kIkfAmps))
                / (1.0 + vCe9 / kVafVolts);
            const double iC9New = std::max(0.0, i0_9 / qB9);
            const double iB9 = i0_9 / kNpnBf;

            const double iB1Est = iE1 / (kPnpBf + 1.0);
            vQ1b = vQ1bOc + iB1Est * rQ1bTh;
            const double vEb1 = vB9 - iE1 * 0.5 - vQ1b - iB1Est * 15.0;
            const double i0_1 = kPnpIs * (std::exp(std::min(38.0, vEb1 / kThermalVolts)) - 1.0);
            const double qB1 =
                (0.5 + std::sqrt(0.25 + std::max(0.0, i0_1) / kIkfAmps))
                / (1.0 + std::max(0.0, vB9) / kVafVolts);
            const double iE1New = std::max(0.0, i0_1 / qB1 + i0_1 / kPnpBf);

            iC9 = 0.5 * iC9 + 0.5 * iC9New;
            iE1 = 0.5 * iE1 + 0.5 * iE1New;
            const double fErr = iB9 + iE1New - iIn;
            const double dfDv =
                (iB9 + iE1New) / kThermalVolts + 1.0 / kRAeoOhms + 1.0 / kRBleedM15Ohms;
            const double step = std::clamp(fErr / std::max(1.0e-12, dfDv), -0.02, 0.02);
            vB9 -= step;
            if (std::abs(step) < 1.0e-8 && std::abs(fErr) < 1.0e-12)
            {
                iC9 = iC9New;
                break;
            }
        }

        const double iTail = std::min(iC9, iTailMax);
        const double alpha33 = kQ33Bf / (kQ33Bf + 1.0);
        const double rE33 =
            kThermalVolts / std::max(1.0e-9, 0.5 * iTail)
            + 0.5
            + (kRBaseBiasOhms * 0.5 + 15.0) / kQ33Bf;
        const double gmDiff = alpha33 / rE33;
        const double gainLin = kInDivider * gmDiff * kTransOhms;

        return Syn27VcaControlSolution{vQ1b, vB9, iTail, gainLin};
    }

    double processSample(double cp1Volts, double aeoVolts, double levVolts) noexcept
    {
        // AC-couple input through 100k + 1uF (fc = 1.59 Hz) using 1-pole TPT HPF
        const double v = (cp1Volts - inHpfState_) * gAc_;
        const double lp = v + inHpfState_;
        inHpfState_ = lp + v;
        const double vAc = cp1Volts - lp;

        const auto ctrl = solveControlWarm(aeoVolts, levVolts, vr1Pos_);
        if (ctrl.iTailAmps <= 1.0e-10)
            return 0.0;

        // Differential pair tanh saturation at 2 * V_T after 1.5k / 101.5k attenuation
        const double vDiff = vAc * kInDivider;
        constexpr double kTwoVt = 2.0 * kThermalVolts;
        const double vEff = kTwoVt * std::tanh(vDiff / kTwoVt);
        return ctrl.linearGain * (vEff / kInDivider);
    }

private:
    Syn27VcaControlSolution solveControlWarm(
        double aeoVolts,
        double levVolts,
        double vr1Pos) noexcept
    {
        const double vr1 = std::clamp(vr1Pos, 0.0, 1.0);
        if (hasCache_
            && std::abs(aeoVolts - lastAeo_) < 1.0e-6
            && std::abs(levVolts - lastLev_) < 1.0e-6
            && vr1 == lastVr1_)
        {
            return cachedSol_;
        }

        const double vVr1 = kVPlus15s * vr1;
        const double rVr1Th = vr1 * (1.0 - vr1) * kVr1MaxOhms;
        const double rVr1Ser = kRVr1SerOhms + rVr1Th;

        const double gQ1b = 1.0 / rVr1Ser + 1.0 / kRLevOhms + 1.0 / kRTempcoOhms;
        const double rQ1bTh = 1.0 / gQ1b;
        const double vQ1bOc = (vVr1 / rVr1Ser + levVolts / kRLevOhms) * rQ1bTh;

        if (aeoVolts <= 0.15)
        {
            cachedSol_ = Syn27VcaControlSolution{vQ1bOc, -1.0, 0.0, 0.0};
            lastAeo_ = aeoVolts;
            lastLev_ = levVolts;
            lastVr1_ = vr1;
            hasCache_ = true;
            return cachedSol_;
        }

        const double vQ33e = kVPlus10 - 0.65;
        const double iTailMax = std::max(1.0e-6, (vQ33e - 0.10) / kRTailOhms);

        const bool canWarm = (aeoVolts > warmVb9_ + 0.05);
        double vB9 = canWarm ? warmVb9_ : 0.50;
        double iC9 = canWarm ? warmIc9_ : 0.0;
        double iE1 = canWarm ? warmIe1_ : 0.0;
        double vQ1b = vQ1bOc;

        for (int iter = 0; iter < 40; ++iter)
        {
            const double iIn =
                (aeoVolts - vB9) / kRAeoOhms + (kVMinus15s - vB9) / kRBleedM15Ohms;
            if (iIn <= 1.0e-12 && vB9 < 0.1)
            {
                cachedSol_ = Syn27VcaControlSolution{vQ1bOc, vB9, 0.0, 0.0};
                warmVb9_ = 0.50;
                warmIc9_ = 0.0;
                warmIe1_ = 0.0;
                lastAeo_ = aeoVolts;
                lastLev_ = levVolts;
                lastVr1_ = vr1;
                hasCache_ = true;
                return cachedSol_;
            }

            const double vCe9 = std::max(0.08, vQ33e - kRTailOhms * std::min(iC9, iTailMax));
            const double iB9Est = iC9 / kNpnBf;
            const double vBe9 = vB9 - (iC9 + iB9Est) * 0.5 - iB9Est * 20.0;
            const double i0_9 = kNpnIs * (std::exp(std::min(38.0, vBe9 / kThermalVolts)) - 1.0);
            const double qB9 =
                (0.5 + std::sqrt(0.25 + std::max(0.0, i0_9) / kIkfAmps))
                / (1.0 + vCe9 / kVafVolts);
            const double iC9New = std::max(0.0, i0_9 / qB9);
            const double iB9 = i0_9 / kNpnBf;

            const double iB1Est = iE1 / (kPnpBf + 1.0);
            vQ1b = vQ1bOc + iB1Est * rQ1bTh;
            const double vEb1 = vB9 - iE1 * 0.5 - vQ1b - iB1Est * 15.0;
            const double i0_1 = kPnpIs * (std::exp(std::min(38.0, vEb1 / kThermalVolts)) - 1.0);
            const double qB1 =
                (0.5 + std::sqrt(0.25 + std::max(0.0, i0_1) / kIkfAmps))
                / (1.0 + std::max(0.0, vB9) / kVafVolts);
            const double iE1New = std::max(0.0, i0_1 / qB1 + i0_1 / kPnpBf);

            iC9 = 0.5 * iC9 + 0.5 * iC9New;
            iE1 = 0.5 * iE1 + 0.5 * iE1New;
            const double fErr = iB9 + iE1New - iIn;
            const double dfDv =
                (iB9 + iE1New) / kThermalVolts + 1.0 / kRAeoOhms + 1.0 / kRBleedM15Ohms;
            const double step = std::clamp(fErr / std::max(1.0e-12, dfDv), -0.02, 0.02);
            vB9 -= step;
            if (std::abs(step) < 1.0e-8 && std::abs(fErr) < 1.0e-12)
            {
                iC9 = iC9New;
                break;
            }
        }

        const double iTail = std::min(iC9, iTailMax);
        const double alpha33 = kQ33Bf / (kQ33Bf + 1.0);
        const double rE33 =
            kThermalVolts / std::max(1.0e-9, 0.5 * iTail)
            + 0.5
            + (kRBaseBiasOhms * 0.5 + 15.0) / kQ33Bf;
        const double gmDiff = alpha33 / rE33;
        const double gainLin = kInDivider * gmDiff * kTransOhms;

        warmVb9_ = vB9;
        warmIc9_ = iC9;
        warmIe1_ = iE1;
        cachedSol_ = Syn27VcaControlSolution{vQ1b, vB9, iTail, gainLin};
        lastAeo_ = aeoVolts;
        lastLev_ = levVolts;
        lastVr1_ = vr1;
        hasCache_ = true;
        return cachedSol_;
    }

    static double computeDefaultGAc() noexcept
    {
        constexpr double kFcAcHz = 1.0 / (2.0 * std::numbers::pi * kRInSerOhms * kCInFarads);
        const double gAc = std::tan(std::numbers::pi * kFcAcHz / 48000.0);
        return gAc / (1.0 + gAc);
    }

    double sampleRate_ = 48000.0;
    double gAc_ = computeDefaultGAc();
    double vr1Pos_ = kDefaultVr1Pos;
    double inHpfState_ = 0.0;

    bool hasCache_ = false;
    double lastAeo_ = 0.0;
    double lastLev_ = 0.0;
    double lastVr1_ = kDefaultVr1Pos;
    double warmVb9_ = 0.50;
    double warmIc9_ = 0.0;
    double warmIe1_ = 0.0;
    Syn27VcaControlSolution cachedSol_{};
};

class Syn27Hpf
{
public:
    static constexpr double kCSereFarads = 3.3e-9;
    static constexpr double kRBaseOhms = 2200000.0;
    static constexpr double kRHp2Ohms = 27000.0;
    static constexpr double kRHp1Ohms = 10000.0;
    static constexpr double kRJfetOnOhms = 100.0;

    void prepare(double sampleRate) noexcept
    {
        sampleRate_ = (sampleRate > 100.0) ? sampleRate : 48000.0;
        for (int idx = 0; idx < 4; ++idx)
        {
            const bool hp1 = (idx & 1) != 0;
            const bool hp2 = (idx & 2) != 0;
            const double fc = std::min(sampleRate_ * 0.45, cutoffHz(hp1, hp2));
            const double g = std::tan(std::numbers::pi * fc / sampleRate_);
            gMode_[static_cast<std::size_t>(idx)] = g / (1.0 + g);
        }
    }

    void reset() noexcept
    {
        state_ = 0.0;
    }

    [[nodiscard]] static double effectiveResistanceOhms(bool hp1Active, bool hp2Active) noexcept
    {
        double g = 1.0 / kRBaseOhms;
        if (hp2Active)
            g += 1.0 / (kRHp2Ohms + kRJfetOnOhms);
        if (hp1Active)
            g += 1.0 / (kRHp1Ohms + kRJfetOnOhms);
        return 1.0 / g;
    }

    [[nodiscard]] static double cutoffHz(bool hp1Active, bool hp2Active) noexcept
    {
        return 1.0 / (2.0 * std::numbers::pi * effectiveResistanceOhms(hp1Active, hp2Active) * kCSereFarads);
    }

    double processSample(double xIn, bool hp1Active, bool hp2Active) noexcept
    {
        const std::size_t idx = static_cast<std::size_t>((hp1Active ? 1 : 0) | (hp2Active ? 2 : 0));
        const double G = gMode_[idx];
        const double v = (xIn - state_) * G;
        const double lp = v + state_;
        state_ = lp + v;
        return xIn - lp;
    }

private:
    static std::array<double, 4> computeDefaultGModes() noexcept
    {
        std::array<double, 4> out{};
        for (int idx = 0; idx < 4; ++idx)
        {
            const double fc = std::min(48000.0 * 0.45, cutoffHz((idx & 1) != 0, (idx & 2) != 0));
            const double g = std::tan(std::numbers::pi * fc / 48000.0);
            out[static_cast<std::size_t>(idx)] = g / (1.0 + g);
        }
        return out;
    }

    double sampleRate_ = 48000.0;
    std::array<double, 4> gMode_ = computeDefaultGModes();
    double state_ = 0.0;
};

class Syn27VoiceFilterAndOutput
{
public:
    static constexpr double kBridgeRDirSerOhms = 82000.0;
    static constexpr double kBridgeRDirShuntOhms = 10000.0;
    static constexpr double kBridgeRVceSerOhms = 68000.0;
    static constexpr double kBridgeRVceShuntOhms = 47000.0;
    static constexpr double kBridgeRGndOhms = 27000.0;
    static constexpr double kBridgeCLpfFarads = 560.0e-12;
    static constexpr double kJfetOnOhms = 100.0;
    static constexpr double kVfRSumOhms = 12000.0;
    static constexpr double kVfCOutFarads = 10.0e-6;
    static constexpr double kSw32VolMaxOhms = 50000.0;
    static constexpr double kSw32VolGndLoadOhms = 5600.0;

    static constexpr double kRGndDirect =
        1.0 / (1.0 / kBridgeRGndOhms + 1.0 / (kBridgeRVceSerOhms + kBridgeRVceShuntOhms));
    static constexpr double kRGndVoice =
        1.0 / (1.0 / kBridgeRGndOhms + 1.0 / (kBridgeRDirSerOhms + kBridgeRDirShuntOhms));
    static constexpr double kRThevDirect =
        1.0 / (1.0 / kRGndDirect + 1.0 / kBridgeRDirSerOhms);
    static constexpr double kRThevVoice =
        1.0 / (1.0 / kRGndVoice + 1.0 / kBridgeRVceSerOhms);

    void prepare(double sampleRate) noexcept
    {
        sampleRate_ = (sampleRate > 100.0) ? sampleRate : 48000.0;
        constexpr double kFcVfAcHz = 1.0 / (2.0 * std::numbers::pi * 36900.0 * kVfCOutFarads);
        const double gAc = std::tan(std::numbers::pi * kFcVfAcHz / sampleRate_);
        gVfAc_ = gAc / (1.0 + gAc);

        const double fcDir = std::min(
            sampleRate_ * 0.45,
            1.0 / (2.0 * std::numbers::pi * kRThevDirect * kBridgeCLpfFarads));
        const double gDir = std::tan(std::numbers::pi * fcDir / sampleRate_);
        gLpfDirect_ = gDir / (1.0 + gDir);

        const double fcVce = std::min(
            sampleRate_ * 0.45,
            1.0 / (2.0 * std::numbers::pi * kRThevVoice * kBridgeCLpfFarads));
        const double gVce = std::tan(std::numbers::pi * fcVce / sampleRate_);
        gLpfVoice_ = gVce / (1.0 + gVce);

        alphaMix_ = (1.0 / sampleRate_) / (0.0015 + (1.0 / sampleRate_));
        updateMfbCoefficients();
    }

    void reset() noexcept
    {
        for (auto& st : biquadZ1_)
            st = 0.0;
        for (auto& st : biquadZ2_)
            st = 0.0;
        vfAcHpfState_ = 0.0;
        lpfPostState_ = 0.0;
        vceMix_ = 0.0;
        vceMixInitialized_ = false;
    }

    [[nodiscard]] static double volumePotGain(double volumePos01) noexcept
    {
        const double v = std::clamp(volumePos01, 0.0, 1.0);
        if (v <= 1.0e-4)
            return 0.0;
        const double rBot = v * kSw32VolMaxOhms + kSw32VolGndLoadOhms;
        const double hwRatio = rBot / (kSw32VolMaxOhms + kSw32VolGndLoadOhms);
        const double muteFade = std::min(1.0, v / 0.03);
        return muteFade * hwRatio;
    }

    double processSample(double hpfOut, bool vceActive, double volumePos01 = 1.0) noexcept
    {
        // 1. Always compute all 3 parallel MFB bandpass bands (IC10b, IC10a, IC11b)
        double vfSum = 0.0;
        for (std::size_t k = 0; k < 3u; ++k)
        {
            const auto& c = coeffs_[k];
            const double y = c.b0 * hpfOut + biquadZ1_[k];
            const double nextZ1 = biquadZ2_[k] - c.a1 * y; // b1 == 0 for pure bandpass
            biquadZ2_[k] = c.b2 * hpfOut - c.a2 * y;
            biquadZ1_[k] = nextZ1;
            vfSum += y;
        }
        const double vVfOc = vfSum / 3.0; // Norton-Thevenin across 3 x 12k (Z_out = 4 kOhm)

        // AC-couple through C_vf_out = 10 uF loaded by Q26 + VCE bridge (~36.9 kOhm -> fc ~ 0.43 Hz)
        const double vAc = (vVfOc - vfAcHpfState_) * gVfAc_;
        const double lpAc = vAc + vfAcHpfState_;
        vfAcHpfState_ = lpAc + vAc;
        const double vfAcOut = vVfOc - lpAc;

        // 2. Compute Direct (Q25) and Voice Filter (Q26) contributions with exact inactive-branch loading
        // Direct: inactive Q26 loads ic11a(+) with (68k + 47k) = 115k -> r_gnd = 27k || 115k = 21.866k
        constexpr double kZLoadDirect =
            1.0 / (1.0 / kBridgeRDirShuntOhms + 1.0 / (kBridgeRDirSerOhms + kRGndDirect));
        constexpr double kGainDirect =
            (kZLoadDirect / (kJfetOnOhms + kZLoadDirect))
            * (kRGndDirect / (kBridgeRDirSerOhms + kRGndDirect));

        // Voice: inactive Q25 loads ic11a(+) with (82k + 10k) = 92k -> r_gnd = 27k || 92k = 20.874k
        constexpr double kZLoadVoice =
            1.0 / (1.0 / kBridgeRVceShuntOhms + 1.0 / (kBridgeRVceSerOhms + kRGndVoice));
        constexpr double kZVfThev = kVfRSumOhms / 3.0 + kJfetOnOhms;
        constexpr double kGainVoice =
            (kZLoadVoice / (kZVfThev + kZLoadVoice))
            * (kRGndVoice / (kBridgeRVceSerOhms + kRGndVoice));

        const double targetMix = vceActive ? 1.0 : 0.0;
        if (!vceMixInitialized_)
        {
            vceMix_ = targetMix;
            vceMixInitialized_ = true;
        }
        else
        {
            vceMix_ += alphaMix_ * (targetMix - vceMix_);
        }

        const double vBridgePreLpf =
            (1.0 - vceMix_) * (kGainDirect * hpfOut) + vceMix_ * (kGainVoice * vfAcOut);

        // 3. Post-bridge 560 pF LPF at IC11a(+) (~16.5 kHz)
        double GLpf = gLpfDirect_;
        if (vceMix_ >= 1.0 - 1.0e-9)
        {
            GLpf = gLpfVoice_;
        }
        else if (vceMix_ > 1.0e-9)
        {
            const double rThevEff = (1.0 - vceMix_) * kRThevDirect + vceMix_ * kRThevVoice;
            const double fcLpf = std::min(
                sampleRate_ * 0.45,
                1.0 / (2.0 * std::numbers::pi * rThevEff * kBridgeCLpfFarads));
            const double gLpf = std::tan(std::numbers::pi * fcLpf / sampleRate_);
            GLpf = gLpf / (1.0 + gLpf);
        }
        const double vLpf = (vBridgePreLpf - lpfPostState_) * GLpf;
        const double syoOut = vLpf + lpfPostState_;
        lpfPostState_ = syoOut + vLpf;

        return syoOut * volumePotGain(volumePos01);
    }

private:
    struct BiquadCoeffs
    {
        double b0 = 0.0;
        double b2 = 0.0;
        double a1 = 0.0;
        double a2 = 0.0;
    };

    void updateMfbCoefficients() noexcept
    {
        struct BandSpec
        {
            double r1;
            double r2;
            double r3;
            double c;
        };
        constexpr std::array<BandSpec, 3> kBands = {{
            {39000.0, 3600.0, 1000000.0, 3.9e-9}, // F1 ~ 707 Hz
            {39000.0, 2700.0, 1000000.0, 2.7e-9}, // F2 ~ 1174 Hz
            {39000.0, 2700.0, 560000.0, 1.5e-9},  // F3 ~ 2843 Hz
        }};

        for (std::size_t k = 0; k < 3u; ++k)
        {
            const auto& b = kBands[k];
            const double rPar = (b.r1 * b.r2) / (b.r1 + b.r2);
            const double b1s = -1.0 / (b.r1 * b.c);
            const double a1s = 2.0 / (b.r3 * b.c);
            const double a0s = 1.0 / (rPar * b.r3 * b.c * b.c);
            const double w0 = std::sqrt(a0s);
            // Center-frequency prewarping ensures exact formant peaks across 44.1 / 48 / 96 kHz
            const double wDig = std::min(std::numbers::pi * 0.90, w0 / sampleRate_);
            const double K = w0 / std::tan(0.5 * wDig);
            const double K2 = K * K;
            const double d0 = K2 + a1s * K + a0s;

            coeffs_[k].b0 = (b1s * K) / d0;
            coeffs_[k].b2 = -coeffs_[k].b0;
            coeffs_[k].a1 = (2.0 * (a0s - K2)) / d0;
            coeffs_[k].a2 = (K2 - a1s * K + a0s) / d0;
        }
    }

    static double computeDefaultTptG(double fcHz) noexcept
    {
        const double fc = std::min(48000.0 * 0.45, fcHz);
        const double g = std::tan(std::numbers::pi * fc / 48000.0);
        return g / (1.0 + g);
    }

    double sampleRate_ = 48000.0;
    double gVfAc_ = computeDefaultTptG(1.0 / (2.0 * std::numbers::pi * 36900.0 * kVfCOutFarads));
    double gLpfDirect_ = computeDefaultTptG(1.0 / (2.0 * std::numbers::pi * kRThevDirect * kBridgeCLpfFarads));
    double gLpfVoice_ = computeDefaultTptG(1.0 / (2.0 * std::numbers::pi * kRThevVoice * kBridgeCLpfFarads));
    double alphaMix_ = (1.0 / 48000.0) / (0.0015 + (1.0 / 48000.0));
    std::array<BiquadCoeffs, 3> coeffs_{};
    std::array<double, 3> biquadZ1_{0.0, 0.0, 0.0};
    std::array<double, 3> biquadZ2_{0.0, 0.0, 0.0};
    double vfAcHpfState_ = 0.0;
    double lpfPostState_ = 0.0;
    double vceMix_ = 0.0;
    bool vceMixInitialized_ = false;
};

class Syn27TouchSensor
{
public:
    static constexpr double kMaxRailVolts = 10.0;
    static constexpr double kVPlus15s = 15.0;
    static constexpr double kVMinus15s = -15.0;

    [[nodiscard]] static Syn27TouchOutputs computeOutputs(
        double touchPressure01,
        double sensitivityPot01 = 0.5) noexcept
    {
        const double p = std::clamp(touchPressure01, 0.0, 1.0);
        const double sens = std::clamp(sensitivityPot01, 0.0, 1.0);
        const double vMag = std::min(kMaxRailVolts, kMaxRailVolts * p * (0.25 + 1.25 * sens));
        return Syn27TouchOutputs{-vMag, +vMag};
    }

    // SW-32 BRILLIANCE 50kB pot spans -15S (0.0) .. +15S (1.0)
    [[nodiscard]] static double sw32BrillianceVolts(double brilliancePot01) noexcept
    {
        const double b = std::clamp(brilliancePot01, 0.0, 1.0);
        return kVMinus15s + (kVPlus15s - kVMinus15s) * b;
    }
};

} // namespace dx900::synth::dsp
