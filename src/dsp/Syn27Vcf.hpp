// Pure C++20 circuit-level model of SYN-27 4-Pole Transistor Ladder VCF,
// VCF CV Summer (IC9a + IC9b), ENV VCA (Q3 + Q18), Expo Sink (Q2 + Q10),
// PEAK VCA (Q38 + IC12b), O-F FM LPF (R32/C25/R29), and +10V VREF reference.
// Zero JUCE dependencies, zero heap allocations.
#pragma once

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>

namespace dx900::synth::dsp
{

struct Syn27VcfCvSolution
{
    double vIc9a = 0.0;
    double vCp2 = 0.0;
    double vQ2Base = 0.0;
    double vQ2Emitter = 0.0;
    double iTailAmps = 0.0;
    double fc1PoleHz = 0.0;
};

struct Syn27VcfOutputs
{
    double audioOut = 0.0;
    double fc1PoleHz = 0.0;
    double iTailAmps = 0.0;
    double feedbackK = 0.0;
    double cp2Volts = 0.0;
    double ofLpfVolts = 0.0;
};

class Syn27Vcf
{
public:
    // Supplies and thermal voltage
    static constexpr double kVPlus15s = 15.0;
    static constexpr double kVMinus15s = -15.0;
    static constexpr double kVPlus10 = 10.0;
    static constexpr double kThermalVolts = 0.025864;
    static constexpr double kOpAmpSatVolts = 13.5;

    // BJT parameters (2SC536 NPN, 2SA564 PNP, Gummel-Poon Vaf/Ikf)
    static constexpr double kNpnIs = 1.5e-14;
    static constexpr double kNpnBf = 220.0;
    static constexpr double kPnpIs = 2.0e-14;
    static constexpr double kPnpBf = 250.0;
    static constexpr double kVafVolts = 80.0;
    static constexpr double kIkfAmps = 0.15;

    // IC9a VCF CV Summer (all 2% precision)
    static constexpr double kR117CofOhms = 11000.0;
    static constexpr double kR120Kf2Ohms = 15000.0;
    static constexpr double kR162Kf1Ohms = 30000.0;
    static constexpr double kRJfetOnOhms = 100.0;
    static constexpr double kRJfetOffOhms = 1.0e8;
    static constexpr double kR112Ic9aFbOhms = 10000.0;
    static constexpr double kR203Ic9aFbOhms = 100000.0;
    static constexpr double kRIc9aFbEffOhms =
        (kR112Ic9aFbOhms * kR203Ic9aFbOhms) / (kR112Ic9aFbOhms + kR203Ic9aFbOhms);

    // IC9b Summing & Offset Stage
    static constexpr double kR142Ic9bPosHiOhms = 180000.0;
    static constexpr double kR146Ic9bPosLoOhms = 15000.0;
    static constexpr double kVIc9bPlusVolts =
        kVPlus15s * (kR146Ic9bPosLoOhms / (kR142Ic9bPosHiOhms + kR146Ic9bPosLoOhms));
    static constexpr double kR136Ic9bBiasOhms = 120000.0;
    static constexpr double kR119Ic9aToIc9bOhms = 10000.0;
    static constexpr double kR29OfToIc9bOhms = 10000.0;
    static constexpr double kR107Ic9bFbOhms = 6200.0;

    // O-F FM LPF (CP3 Q19 + 10k pullup -> R32 = 12k -> Q29 -> C25 = 10 nF -> R29 = 10k -> IC9b pin 6)
    static constexpr double kRCp3PullupOhms = 10000.0;
    static constexpr double kVQ19SatVolts = 0.05;
    static constexpr double kR32OfLpfOhms = 12000.0;
    static constexpr double kC25OfLpfFarads = 10.0e-9;
    static constexpr double kOfTauOnSeconds =
        ((kR32OfLpfOhms * kR29OfToIc9bOhms) / (kR32OfLpfOhms + kR29OfToIc9bOhms)) * kC25OfLpfFarads; // 54.545 us
    static constexpr double kOfTauOffSeconds =
        (((kRCp3PullupOhms + kR32OfLpfOhms) * kR29OfToIc9bOhms)
         / (kRCp3PullupOhms + kR32OfLpfOhms + kR29OfToIc9bOhms)) * kC25OfLpfFarads; // 68.750 us
    static constexpr double kOfTauOpenSeconds = kR29OfToIc9bOhms * kC25OfLpfFarads; // 100.0 us
    static constexpr double kOfTargetOnVolts =
        (kVQ19SatVolts / kR32OfLpfOhms + kVIc9bPlusVolts / kR29OfToIc9bOhms)
        / (1.0 / kR32OfLpfOhms + 1.0 / kR29OfToIc9bOhms); // 0.6521 V
    static constexpr double kOfTargetOffVolts =
        (kVPlus15s / (kRCp3PullupOhms + kR32OfLpfOhms) + kVIc9bPlusVolts / kR29OfToIc9bOhms)
        / (1.0 / (kRCp3PullupOhms + kR32OfLpfOhms) + 1.0 / kR29OfToIc9bOhms); // 5.4808 V
    static constexpr double kOfDcAvg50Volts = 0.5 * (kOfTargetOnVolts + kOfTargetOffVolts); // 3.0664 V

    // ENV VCA (Q3 PNP shunt + Q18 NPN + R148 220k 2% + Vr.4 50kB VCF ENV ADJ)
    static constexpr double kR147FeOhms = 130000.0;
    static constexpr double kR155Vr4Ohms = 330000.0;
    static constexpr double kVr4MaxOhms = 50000.0;
    static constexpr double kR153Q3bGndOhms = 1800.0;
    static constexpr double kR148FeoOhms = 220000.0;
    static constexpr double kDefaultVr4Pos = 0.531; // Exact CP2 = 4.303 Vp-p @ HORN

    // WOW / BLI divider
    static constexpr double kR115WowTopOhms = 10000.0;
    static constexpr double kR145WowBliOhms = 5100.0;
    static constexpr double kR118BliBotOhms = 15000.0;

    // Exponential Converter (Q2 2SA564 + Q10 2SC536 + R149 + R12)
    static constexpr double kR74GrowlOhms = 820000.0;
    static constexpr double kR141Cp2Ohms = 160000.0;
    static constexpr double kR156M15sOhms = 680000.0;
    static constexpr double kR159Vr3Ohms = 330000.0;
    static constexpr double kVr3MaxOhms = 50000.0;
    static constexpr double kR70BliOhms = 680000.0;
    static constexpr double kR161TempcoOhms = 1800.0;
    static constexpr double kR149Q2eP10Ohms = 150000.0;
    static constexpr double kR12Q10cOhms = 470.0;
    // Aligns Whistle high-resonance VCF cutoff (~1048 Hz) 1:1 with fVCO (1046.5 Hz) at Solo C4 (MIDI 60)
    static constexpr double kDefaultVr3Pos = 0.790;

    // 4-Pole Transistor Ladder Core + PEAK VCA
    static constexpr double kLadderCDiffFarads = 0.22e-6;
    static constexpr double kLadderVeQ34Volts = 4.85;
    static constexpr double kLadderFcScale = 1.049;
    static constexpr double kLadderReSeriesOhms = 0.55;
    static constexpr double kPeakVsJfetVolts = 8.182;
    static constexpr double kPeakR163TailOhms = 180000.0;
    static constexpr double kPeakLoopScale = 0.190;
    static constexpr double kMaxFeedbackK = 3.98;

    void prepare(double sampleRate) noexcept
    {
        sampleRate_ = (sampleRate > 100.0) ? sampleRate : 48000.0;
        lastLadderFc_ = -1.0;
        cachedLadderG_ = 0.0;
    }

    void reset() noexcept
    {
        s_[0] = 0.0;
        s_[1] = 0.0;
        s_[2] = 0.0;
        s_[3] = 0.0;
        ofLpfState_ = kVIc9bPlusVolts;

        hasEnvCache_ = false;
        lastFe_ = 0.0;
        lastFeo_ = 0.0;
        lastVr4_ = kDefaultVr4Pos;
        warmVb18_ = 0.58;
        warmIc18_ = 0.0;
        warmIe3_ = 0.0;
        cachedIc18_ = 0.0;

        hasExpoCache_ = false;
        lastVq2bOc_ = 0.0;
        lastRq2bTh_ = 0.0;
        warmVq2e_ = 0.65;
        warmItail_ = 50.0e-6;
        cachedVq2b_ = 0.0;
        cachedItail_ = 50.0e-6;
        cachedFcHz_ = 1000.0;

        hasPeakCache_ = false;
        lastPea_ = 0.0;
        cachedFeedbackK_ = 0.0;

        lastLadderFc_ = -1.0;
        cachedLadderG_ = 0.0;
    }

    void setTrimmers(double vr3Pos, double vr4Pos) noexcept
    {
        vr3Pos_ = std::clamp(vr3Pos, 0.0, 1.0);
        vr4Pos_ = std::clamp(vr4Pos, 0.0, 1.0);
    }

    // Physical positive-slope KCV seen at SYN-27 VCF IC9a: -9.375 V (C2=36) .. 0.0 V (C7=96)
    [[nodiscard]] static constexpr double kcvPhysicalFromMidi(double midiNote) noexcept
    {
        return -9.375 + 1.875 * (midiNote - 36.0) / 12.0;
    }

    // Convert Syn26ControlLogic::kcvVolts ([0, -9.375] V, -1.875 V/oct) to physical VCF KCV
    [[nodiscard]] static constexpr double kcvSyn26ToPhysicalVolts(double kcvSyn26Volts) noexcept
    {
        return -9.375 - kcvSyn26Volts;
    }

    // Convert Q34/Q10 tail current (A) into 4-pole single-stage corner (Hz)
    [[nodiscard]] static double ladderFc1PoleHz(double iTailAmps) noexcept
    {
        const double iSide = std::max(1.0e-9, 0.5 * iTailAmps);
        const double rLoop = 2.0 * (kThermalVolts / iSide + kLadderReSeriesOhms);
        return kLadderFcScale / (2.0 * std::numbers::pi * rLoop * kLadderCDiffFarads);
    }

    // Compute 4-pole ladder feedback gain k in [0, 3.98] from SYN-28 PEA voltage (Q38 + IC12b)
    [[nodiscard]] static double peakFeedbackK(double peaVolts) noexcept
    {
        double vE = kPeakVsJfetVolts - 0.52;
        double iTailUa = 0.0;
        for (int iter = 0; iter < 10; ++iter)
        {
            const double iA = (vE - peaVolts) / kPeakR163TailOhms;
            if (iA <= 1.0e-11)
                return 0.0;
            const double vBe = kThermalVolts * std::log(std::max(1.0e-18, 0.5 * iA) / kNpnIs);
            vE = kPeakVsJfetVolts - vBe;
            iTailUa = std::max(0.0, (vE - peaVolts) / kPeakR163TailOhms) * 1.0e6;
        }
        return std::min(kMaxFeedbackK, kPeakLoopScale * iTailUa);
    }

    static void bliDividerThevenin(
        bool wowOn,
        double wowSPlusVolts,
        double bliPot,
        double& vBliOut,
        double& rThOut) noexcept
    {
        double vBliPassive = 0.0;
        if (wowOn)
        {
            const double vWow = std::clamp(wowSPlusVolts, 0.0, 10.0);
            const double gTot = 1.0 / kR145WowBliOhms + 1.0 / kR118BliBotOhms;
            vBliPassive = (vWow / kR145WowBliOhms + kVMinus15s / kR118BliBotOhms) / gTot;
            rThOut = 1.0 / gTot;
        }
        else
        {
            const double rTop = kR115WowTopOhms + kR145WowBliOhms;
            const double gTot = 1.0 / rTop + 1.0 / kR118BliBotOhms;
            vBliPassive = (kVPlus15s / rTop + kVMinus15s / kR118BliBotOhms) / gTot;
            rThOut = 1.0 / gTot;
        }
        vBliOut = vBliPassive + (std::clamp(bliPot, 0.0, 1.0) - 0.5) * 4.0;
    }

    // Solve IC9a + ENV VCA + IC9b + WOW/BLI + Vr.3 + Q2/Q10 Expo converter
    [[nodiscard]] static Syn27VcfCvSolution solveCutoffCv(
        double kcvPhysicalVolts,
        double cofVolts,
        bool kf1Diode,
        bool kf2Diode,
        double feVolts,
        double feoVolts,
        double vr4Pos = kDefaultVr4Pos,
        double vr3Pos = kDefaultVr3Pos,
        double growlVolts = 0.0,
        double ofFmVolts = kVIc9bPlusVolts,
        bool wowOn = false,
        double wowSPlusVolts = 0.0,
        double bliPot = 0.5) noexcept
    {
        const double vr4 = std::clamp(vr4Pos, 0.0, 1.0);
        const double vr3 = std::clamp(vr3Pos, 0.0, 1.0);

        // 1. IC9a (inverting) with active-low KF1/KF2 JFET switches
        const double rKf1Eff = kR162Kf1Ohms + (kf1Diode ? kRJfetOffOhms : kRJfetOnOhms);
        const double rKf2Eff = kR120Kf2Ohms + (kf2Diode ? kRJfetOffOhms : kRJfetOnOhms);
        const double iIc9a =
            cofVolts / kR117CofOhms + kcvPhysicalVolts / rKf2Eff + kcvPhysicalVolts / rKf1Eff;
        const double vIc9a =
            std::clamp(-iIc9a * kRIc9aFbEffOhms, -kOpAmpSatVolts, kOpAmpSatVolts);

        // 2. ENV VCA (Q3 PNP shunt + Q18 NPN) driving IC9b pin 6 (+) current
        const double vVr4 = kVPlus15s * vr4;
        const double rVr4Th = vr4 * (1.0 - vr4) * kVr4MaxOhms;
        const double rVr4Series = kR155Vr4Ohms + rVr4Th;
        const double gQ3b = 1.0 / kR147FeOhms + 1.0 / rVr4Series + 1.0 / kR153Q3bGndOhms;
        const double vQ3b0 = (feVolts / kR147FeOhms + vVr4 / rVr4Series) / gQ3b;
        const double rQ3bTh = 1.0 / gQ3b;

        double iC18 = 0.0;
        if (feoVolts > 0.05)
        {
            double vB18 = 0.58;
            double iE3 = 0.0;
            for (int iter = 0; iter < 30; ++iter)
            {
                const double iIn = (feoVolts - vB18) / kR148FeoOhms;
                if (iIn <= 1.0e-12)
                {
                    iC18 = 0.0;
                    break;
                }
                const double iB18Est = iC18 / kNpnBf;
                const double vBe18 = vB18 - (iC18 + iB18Est) * 0.5 - iB18Est * 20.0;
                const double i0_18 =
                    kNpnIs * (std::exp(std::min(38.0, vBe18 / kThermalVolts)) - 1.0);
                const double qB18 =
                    (0.5 + std::sqrt(0.25 + std::max(0.0, i0_18) / kIkfAmps))
                    / (1.0 + kVIc9bPlusVolts / kVafVolts);
                const double iC18New = i0_18 / qB18;
                const double iB18 = i0_18 / kNpnBf;

                const double iB3Est = iE3 / (kPnpBf + 1.0);
                const double vQ3b = vQ3b0 + iB3Est * rQ3bTh;
                const double vEb3 = vB18 - iE3 * 0.5 - vQ3b - iB3Est * 15.0;
                const double i0_3 =
                    kPnpIs * (std::exp(std::min(38.0, vEb3 / kThermalVolts)) - 1.0);
                const double qB3 =
                    (0.5 + std::sqrt(0.25 + std::max(0.0, i0_3) / kIkfAmps))
                    / (1.0 + std::max(0.0, vB18) / kVafVolts);
                const double iE3New = i0_3 / qB3 + i0_3 / kPnpBf;

                iC18 = 0.5 * iC18 + 0.5 * iC18New;
                iE3 = 0.5 * iE3 + 0.5 * iE3New;
                const double fErr = iB18 + iE3New - iIn;
                const double dfDv = (iB18 + iE3New) / kThermalVolts + 1.0 / kR148FeoOhms;
                const double step = std::clamp(fErr / dfDv, -0.02, 0.02);
                vB18 -= step;
                if (std::abs(step) < 1.0e-8 && std::abs(fErr) < 1.0e-11)
                {
                    iC18 = iC18New;
                    break;
                }
            }
        }

        // 3. IC9b Summing & Offset Stage (CP2)
        const double vP = kVIc9bPlusVolts;
        const double iNegSum =
            (kVPlus15s - vP) / kR136Ic9bBiasOhms
            + (vIc9a - vP) / kR119Ic9aToIc9bOhms
            + (ofFmVolts - vP) / kR29OfToIc9bOhms
            - iC18;
        const double vCp2 =
            std::clamp(vP - iNegSum * kR107Ic9bFbOhms, -kOpAmpSatVolts, kOpAmpSatVolts);

        // 4. Q2 base summing node (Thevenin + 1.8k tempco to GND)
        const double vVr3 = kVPlus10 * vr3;
        const double rVr3Eff = kR159Vr3Ohms + vr3 * (1.0 - vr3) * kVr3MaxOhms;
        double vBliEq = 0.0;
        double rBliEq = 0.0;
        bliDividerThevenin(wowOn, wowSPlusVolts, bliPot, vBliEq, rBliEq);
        const double r70Eff = kR70BliOhms + rBliEq;

        const double gQ2b =
            1.0 / kR74GrowlOhms
            + 1.0 / kR141Cp2Ohms
            + 1.0 / kR156M15sOhms
            + 1.0 / rVr3Eff
            + 1.0 / r70Eff
            + 1.0 / kR161TempcoOhms;
        const double iQ2bSrc =
            growlVolts / kR74GrowlOhms
            + vCp2 / kR141Cp2Ohms
            + kVMinus15s / kR156M15sOhms
            + vVr3 / rVr3Eff
            + vBliEq / r70Eff;
        const double rQ2bTh = 1.0 / gQ2b;
        const double vQ2bOc = iQ2bSrc * rQ2bTh;

        // 5. Q2 (2SA564 PNP emitter follower) -> Q10 (2SC536 NPN tail current sink)
        double vQ2e = 0.65;
        double vQ2b = vQ2bOc;
        const double iTailMax = (kLadderVeQ34Volts - 0.12) / kR12Q10cOhms;
        double iTail = 50.0e-6;

        for (int iter = 0; iter < 25; ++iter)
        {
            const double iP10 = std::max(1.0e-9, (kVPlus10 - vQ2e) / kR149Q2eP10Ohms);
            const double vCe10 = std::max(0.1, kLadderVeQ34Volts - kR12Q10cOhms * std::min(iTail, iTailMax));
            const double iB10Est = iTail / kNpnBf;
            const double vBe10 = vQ2e - (iTail + iB10Est) * 0.5 - iB10Est * 20.0;
            const double i0_10 = kNpnIs * std::exp(std::min(38.0, vBe10 / kThermalVolts));
            const double qB10 =
                (0.5 + std::sqrt(0.25 + i0_10 / kIkfAmps)) / (1.0 + vCe10 / kVafVolts);
            iTail = i0_10 / qB10;
            const double iB10 = i0_10 / kNpnBf;

            const double iE2 = std::max(1.0e-9, iP10 - iB10);
            const double iB2 = iE2 / (kPnpBf + 1.0);
            vQ2b = vQ2bOc + iB2 * rQ2bTh;
            const double vEb2 =
                kThermalVolts * std::log(iE2 / (kPnpIs * (1.0 + std::max(0.0, vQ2e) / kVafVolts)))
                + iE2 * 0.5
                + iB2 * 15.0;
            const double vQ2eNew = vQ2b + vEb2;
            vQ2e = 0.5 * vQ2e + 0.5 * vQ2eNew;
        }

        iTail = std::min(iTail, iTailMax);
        const double fcHz = ladderFc1PoleHz(iTail);

        return Syn27VcfCvSolution{
            vIc9a,
            vCp2,
            vQ2b,
            vQ2e,
            iTail,
            fcHz};
    }

    // 2x-oversampled nonlinear zero-delay-feedback (TPT) 4-pole transistor ladder VCF
    double processLadderSample(
        double audioIn,
        double fc1PoleHz,
        double feedbackK,
        double drive = 0.35) noexcept
    {
        const double fcClamped = std::clamp(fc1PoleHz, 15.0, sampleRate_ * 0.45);
        if (std::abs(fcClamped - lastLadderFc_) >= 1.0e-5)
        {
            lastLadderFc_ = fcClamped;
            const double dtOs = 0.5 / sampleRate_;
            const double g = std::tan(std::numbers::pi * fcClamped * dtOs);
            cachedLadderG_ = g / (1.0 + g);
        }
        const double G = cachedLadderG_;
        const double G2 = G * G;
        const double G3 = G2 * G;
        const double G4 = G2 * G2;
        const double oneMinusG = 1.0 - G;

        const double drvSafe = std::max(1.0e-6, drive);
        const double xDrv = std::tanh(drive * audioIn) / drvSafe;
        const double kFb = std::clamp(feedbackK, 0.0, kMaxFeedbackK);

        double s1 = s_[0];
        double s2 = s_[1];
        double s3 = s_[2];
        double s4 = s_[3];
        double out = 0.0;

        for (int os = 0; os < 2; ++os)
        {
            const double S = oneMinusG * (G3 * s1 + G2 * s2 + G * s3 + s4);
            const double u = (xDrv - kFb * std::tanh(S)) / (1.0 + kFb * G4);

            const double v1 = (std::tanh(u) - s1) * G;
            const double y1 = v1 + s1;
            s1 = y1 + v1;

            const double v2 = (y1 - s2) * G;
            const double y2 = v2 + s2;
            s2 = y2 + v2;

            const double v3 = (y2 - s3) * G;
            const double y3 = v3 + s3;
            s3 = y3 + v3;

            const double v4 = (y3 - s4) * G;
            const double y4 = v4 + s4;
            s4 = y4 + v4;
            out = y4;
        }

        s_[0] = s1;
        s_[1] = s2;
        s_[2] = s3;
        s_[3] = s4;
        return out;
    }

    // Complete SYN-27 VCF audio-rate step (O-F LPF + CV Summer/Expo + PEAK VCA + 4-pole Ladder)
    Syn27VcfOutputs processSample(
        double audioIn,
        double kcvPhysicalVolts,
        double cofVolts,
        bool kf1Diode,
        bool kf2Diode,
        double feVolts,
        double feoVolts,
        double peaVolts,
        double growlVolts = 0.0,
        bool ofActive = false,
        double ofPulseSignal = 0.0,
        bool wowOn = false,
        double wowSPlusVolts = 0.0,
        double bliPot = 0.5,
        double drive = 0.35) noexcept
    {
        // O-F FM LPF: Q29 open relaxes C25 -> kVIc9bPlusVolts (I_R29 = 0);
        // Q29 ON selects CP3 (Q19 OFF = +15S/10k, Q19 ON = 0.05 V) through R32=12k into C25=10nF || R29=10k
        const double dt = 1.0 / sampleRate_;
        double ofTarget = kVIc9bPlusVolts;
        double ofTau = kOfTauOpenSeconds;
        if (ofActive)
        {
            const bool cp3High = (ofPulseSignal > 0.0);
            ofTarget = cp3High ? kOfTargetOffVolts : kOfTargetOnVolts;
            ofTau = cp3High ? kOfTauOffSeconds : kOfTauOnSeconds;
        }
        const double alphaOf = dt / (ofTau + dt);
        ofLpfState_ += alphaOf * (ofTarget - ofLpfState_);

        const auto cv = solveCutoffCvWarm(
            kcvPhysicalVolts,
            cofVolts,
            kf1Diode,
            kf2Diode,
            feVolts,
            feoVolts,
            vr4Pos_,
            vr3Pos_,
            growlVolts,
            ofLpfState_,
            wowOn,
            wowSPlusVolts,
            bliPot);

        if (!hasPeakCache_ || std::abs(peaVolts - lastPea_) >= 1.0e-7)
        {
            lastPea_ = peaVolts;
            cachedFeedbackK_ = peakFeedbackK(peaVolts);
            hasPeakCache_ = true;
        }
        const double kFb = cachedFeedbackK_;
        const double y = processLadderSample(audioIn, cv.fc1PoleHz, kFb, drive);

        return Syn27VcfOutputs{
            y,
            cv.fc1PoleHz,
            cv.iTailAmps,
            kFb,
            cv.vCp2,
            ofLpfState_};
    }

    // Exact small-signal ZDF 4-pole transfer magnitude at 2x oversampling
    [[nodiscard]] double frequencyResponseLinear(
        double fc1PoleHz,
        double feedbackK,
        double freqHz) const noexcept
    {
        const double fsOs = 2.0 * sampleRate_;
        const double fcClamped = std::clamp(fc1PoleHz, 15.0, sampleRate_ * 0.45);
        const double g = std::tan(std::numbers::pi * fcClamped / fsOs);
        const double G = g / (1.0 + g);
        const double omega = 2.0 * std::numbers::pi * freqHz / fsOs;
        const std::complex<double> zInv = std::polar(1.0, -omega);
        const std::complex<double> h1 = G * (1.0 + zInv) / (1.0 - (1.0 - 2.0 * G) * zInv);
        const std::complex<double> h1Pow4 = h1 * h1 * h1 * h1;
        const std::complex<double> h4 = h1Pow4 / (1.0 + feedbackK * h1Pow4);
        return std::abs(h4);
    }

private:
    Syn27VcfCvSolution solveCutoffCvWarm(
        double kcvPhysicalVolts,
        double cofVolts,
        bool kf1Diode,
        bool kf2Diode,
        double feVolts,
        double feoVolts,
        double vr4Pos,
        double vr3Pos,
        double growlVolts,
        double ofFmVolts,
        bool wowOn,
        double wowSPlusVolts,
        double bliPot) noexcept
    {
        const double vr4 = std::clamp(vr4Pos, 0.0, 1.0);
        const double vr3 = std::clamp(vr3Pos, 0.0, 1.0);

        // 1. IC9a (inverting) with active-low KF1/KF2 JFET switches
        const double rKf1Eff = kR162Kf1Ohms + (kf1Diode ? kRJfetOffOhms : kRJfetOnOhms);
        const double rKf2Eff = kR120Kf2Ohms + (kf2Diode ? kRJfetOffOhms : kRJfetOnOhms);
        const double iIc9a =
            cofVolts / kR117CofOhms + kcvPhysicalVolts / rKf2Eff + kcvPhysicalVolts / rKf1Eff;
        const double vIc9a =
            std::clamp(-iIc9a * kRIc9aFbEffOhms, -kOpAmpSatVolts, kOpAmpSatVolts);

        // 2. ENV VCA (Q3 PNP shunt + Q18 NPN) driving IC9b pin 6 (+) current
        double iC18 = 0.0;
        if (hasEnvCache_
            && std::abs(feVolts - lastFe_) < 1.0e-6
            && std::abs(feoVolts - lastFeo_) < 1.0e-6
            && vr4 == lastVr4_)
        {
            iC18 = cachedIc18_;
        }
        else
        {
            const double vVr4 = kVPlus15s * vr4;
            const double rVr4Th = vr4 * (1.0 - vr4) * kVr4MaxOhms;
            const double rVr4Series = kR155Vr4Ohms + rVr4Th;
            const double gQ3b = 1.0 / kR147FeOhms + 1.0 / rVr4Series + 1.0 / kR153Q3bGndOhms;
            const double vQ3b0 = (feVolts / kR147FeOhms + vVr4 / rVr4Series) / gQ3b;
            const double rQ3bTh = 1.0 / gQ3b;

            double vB18 = 0.58;
            double iE3 = 0.0;
            if (feoVolts > 0.05)
            {
                const bool canWarm = (feoVolts > warmVb18_ + 0.01);
                vB18 = canWarm ? warmVb18_ : 0.58;
                iC18 = canWarm ? warmIc18_ : 0.0;
                iE3 = canWarm ? warmIe3_ : 0.0;
                for (int iter = 0; iter < 30; ++iter)
                {
                    const double iIn = (feoVolts - vB18) / kR148FeoOhms;
                    if (iIn <= 1.0e-12)
                    {
                        iC18 = 0.0;
                        break;
                    }
                    const double iB18Est = iC18 / kNpnBf;
                    const double vBe18 = vB18 - (iC18 + iB18Est) * 0.5 - iB18Est * 20.0;
                    const double i0_18 =
                        kNpnIs * (std::exp(std::min(38.0, vBe18 / kThermalVolts)) - 1.0);
                    const double qB18 =
                        (0.5 + std::sqrt(0.25 + std::max(0.0, i0_18) / kIkfAmps))
                        / (1.0 + kVIc9bPlusVolts / kVafVolts);
                    const double iC18New = i0_18 / qB18;
                    const double iB18 = i0_18 / kNpnBf;

                    const double iB3Est = iE3 / (kPnpBf + 1.0);
                    const double vQ3b = vQ3b0 + iB3Est * rQ3bTh;
                    const double vEb3 = vB18 - iE3 * 0.5 - vQ3b - iB3Est * 15.0;
                    const double i0_3 =
                        kPnpIs * (std::exp(std::min(38.0, vEb3 / kThermalVolts)) - 1.0);
                    const double qB3 =
                        (0.5 + std::sqrt(0.25 + std::max(0.0, i0_3) / kIkfAmps))
                        / (1.0 + std::max(0.0, vB18) / kVafVolts);
                    const double iE3New = i0_3 / qB3 + i0_3 / kPnpBf;

                    iC18 = 0.5 * iC18 + 0.5 * iC18New;
                    iE3 = 0.5 * iE3 + 0.5 * iE3New;
                    const double fErr = iB18 + iE3New - iIn;
                    const double dfDv = (iB18 + iE3New) / kThermalVolts + 1.0 / kR148FeoOhms;
                    const double step = std::clamp(fErr / dfDv, -0.02, 0.02);
                    vB18 -= step;
                    if (std::abs(step) < 1.0e-8 && std::abs(fErr) < 1.0e-11)
                    {
                        iC18 = iC18New;
                        break;
                    }
                }
            }
            warmVb18_ = vB18;
            warmIc18_ = iC18;
            warmIe3_ = iE3;
            cachedIc18_ = iC18;
            lastFe_ = feVolts;
            lastFeo_ = feoVolts;
            lastVr4_ = vr4;
            hasEnvCache_ = true;
        }

        // 3. IC9b Summing & Offset Stage (CP2)
        const double vP = kVIc9bPlusVolts;
        const double iNegSum =
            (kVPlus15s - vP) / kR136Ic9bBiasOhms
            + (vIc9a - vP) / kR119Ic9aToIc9bOhms
            + (ofFmVolts - vP) / kR29OfToIc9bOhms
            - iC18;
        const double vCp2 =
            std::clamp(vP - iNegSum * kR107Ic9bFbOhms, -kOpAmpSatVolts, kOpAmpSatVolts);

        // 4. Q2 base summing node (Thevenin + 1.8k tempco to GND)
        const double vVr3 = kVPlus10 * vr3;
        const double rVr3Eff = kR159Vr3Ohms + vr3 * (1.0 - vr3) * kVr3MaxOhms;
        double vBliEq = 0.0;
        double rBliEq = 0.0;
        bliDividerThevenin(wowOn, wowSPlusVolts, bliPot, vBliEq, rBliEq);
        const double r70Eff = kR70BliOhms + rBliEq;

        const double gQ2b =
            1.0 / kR74GrowlOhms
            + 1.0 / kR141Cp2Ohms
            + 1.0 / kR156M15sOhms
            + 1.0 / rVr3Eff
            + 1.0 / r70Eff
            + 1.0 / kR161TempcoOhms;
        const double iQ2bSrc =
            growlVolts / kR74GrowlOhms
            + vCp2 / kR141Cp2Ohms
            + kVMinus15s / kR156M15sOhms
            + vVr3 / rVr3Eff
            + vBliEq / r70Eff;
        const double rQ2bTh = 1.0 / gQ2b;
        const double vQ2bOc = iQ2bSrc * rQ2bTh;

        // 5. Q2 (2SA564 PNP emitter follower) -> Q10 (2SC536 NPN tail current sink)
        if (hasExpoCache_
            && std::abs(vQ2bOc - lastVq2bOc_) < 1.0e-6
            && std::abs(rQ2bTh - lastRq2bTh_) < 1.0e-4)
        {
            return Syn27VcfCvSolution{
                vIc9a,
                vCp2,
                cachedVq2b_,
                warmVq2e_,
                cachedItail_,
                cachedFcHz_};
        }

        double vQ2e = warmVq2e_;
        double vQ2b = vQ2bOc;
        const double iTailMax = (kLadderVeQ34Volts - 0.12) / kR12Q10cOhms;
        double iTail = warmItail_;

        for (int iter = 0; iter < 25; ++iter)
        {
            const double prevItail = iTail;
            const double iP10 = std::max(1.0e-9, (kVPlus10 - vQ2e) / kR149Q2eP10Ohms);
            const double vCe10 = std::max(0.1, kLadderVeQ34Volts - kR12Q10cOhms * std::min(iTail, iTailMax));
            const double iB10Est = iTail / kNpnBf;
            const double vBe10 = vQ2e - (iTail + iB10Est) * 0.5 - iB10Est * 20.0;
            const double i0_10 = kNpnIs * std::exp(std::min(38.0, vBe10 / kThermalVolts));
            const double qB10 =
                (0.5 + std::sqrt(0.25 + i0_10 / kIkfAmps)) / (1.0 + vCe10 / kVafVolts);
            iTail = i0_10 / qB10;
            const double iB10 = i0_10 / kNpnBf;

            const double iE2 = std::max(1.0e-9, iP10 - iB10);
            const double iB2 = iE2 / (kPnpBf + 1.0);
            vQ2b = vQ2bOc + iB2 * rQ2bTh;
            const double vEb2 =
                kThermalVolts * std::log(iE2 / (kPnpIs * (1.0 + std::max(0.0, vQ2e) / kVafVolts)))
                + iE2 * 0.5
                + iB2 * 15.0;
            const double vQ2eNew = vQ2b + vEb2;
            const double nextVq2e = 0.5 * vQ2e + 0.5 * vQ2eNew;
            const bool converged =
                (std::abs(nextVq2e - vQ2e) < 1.0e-9)
                && (std::abs(iTail - prevItail) <= 1.0e-8 * std::max(1.0e-9, iTail));
            vQ2e = nextVq2e;
            if (converged)
            {
                break;
            }
        }

        const double iTailClamped = std::min(iTail, iTailMax);
        const double fcHz = ladderFc1PoleHz(iTailClamped);

        warmVq2e_ = vQ2e;
        warmItail_ = iTail;
        cachedVq2b_ = vQ2b;
        cachedItail_ = iTailClamped;
        cachedFcHz_ = fcHz;
        lastVq2bOc_ = vQ2bOc;
        lastRq2bTh_ = rQ2bTh;
        hasExpoCache_ = true;

        return Syn27VcfCvSolution{
            vIc9a,
            vCp2,
            vQ2b,
            vQ2e,
            iTailClamped,
            fcHz};
    }

    double sampleRate_ = 48000.0;
    double vr3Pos_ = kDefaultVr3Pos;
    double vr4Pos_ = kDefaultVr4Pos;
    double s_[4] = {0.0, 0.0, 0.0, 0.0};
    double ofLpfState_ = kVIc9bPlusVolts;

    bool hasEnvCache_ = false;
    double lastFe_ = 0.0;
    double lastFeo_ = 0.0;
    double lastVr4_ = kDefaultVr4Pos;
    double warmVb18_ = 0.58;
    double warmIc18_ = 0.0;
    double warmIe3_ = 0.0;
    double cachedIc18_ = 0.0;

    bool hasExpoCache_ = false;
    double lastVq2bOc_ = 0.0;
    double lastRq2bTh_ = 0.0;
    double warmVq2e_ = 0.65;
    double warmItail_ = 50.0e-6;
    double cachedVq2b_ = 0.0;
    double cachedItail_ = 50.0e-6;
    double cachedFcHz_ = 1000.0;

    bool hasPeakCache_ = false;
    double lastPea_ = 0.0;
    double cachedFeedbackK_ = 0.0;

    double lastLadderFc_ = -1.0;
    double cachedLadderG_ = 0.0;
};

} // namespace dx900::synth::dsp
