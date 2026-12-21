// Pure C++20 circuit-level model of the DX900 / DX1900 Sound Effect section:
//   - SW-51 (4x DPDT priority chain WIND > WAVE > ASTRO > THUNDER + EFG OR bus)
//   - EF-11 (IC3/IC4 2-bit RS latch & PEAK/OSC/FENV decoder, EF_HOLD/Q9 timer,
//            IC1a/IC1b LFO + Q7 reset + Q8 inverter + IC2a/IC2b/D6 VCF CV router,
//            Q2/Q1 Thunder envelope generator, Q21/IC6a white noise + Vr.1,
//            Q10/Q22/Q11..Q19 4-pole ladder VCF + IC5 + IC2c/IC2d 3-step resonance,
//            Q4/Q14 expo cutoff converter, Q23/IC6b VCA + Q5/Q20 + Vr.2 + Q6/Q3 ASTRO,
//            C_EFO 0.1 uF HPF + 50kB/5.6k SOUND EFFECT VOLUME -> SEV2)
// Zero JUCE dependencies, zero heap allocations.
#pragma once

#include "dsp/DX900MonoSynthTypes.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <utility>

namespace dx900::synth::dsp
{

struct Ef11Outputs
{
    double audioOut = 0.0;
    double wowModVolts = 0.0;
    bool efgHigh = false;
    SoundEffectVoice activeVoice = SoundEffectVoice::None;
    SoundEffectVoice latchedVoice = SoundEffectVoice::Wind;
    double lfoTriVolts = 0.0;
    double vcfCutoffHz = 0.0;
    double vcfFeedbackK = 0.0;
    double efHoldVolts = 0.0;
    double vcaGain = 0.0;
};

class Ef11SoundEffect
{
public:
    // Supplies and thermal constants
    static constexpr double kVPlus15s = 15.0;
    static constexpr double kVMinus15s = -15.0;
    static constexpr double kVPlusV = 13.5;   // +15S via 47 ohm (R86)
    static constexpr double kVMinusV = -14.0; // -15S via 47 ohm (R87)
    static constexpr double kThermalVolts = 0.025864;
    static constexpr double kOpAmpSatPosVolts = 12.1;
    static constexpr double kOpAmpSatNegVolts = -12.6;

    // BJT parameters (2SC536 NPN, 2SA564 PNP, 2SC1583 dual NPN)
    static constexpr double kNpnIs = 1.5e-14;
    static constexpr double kNpnBf = 220.0;
    static constexpr double kPnpIs = 2.0e-14;
    static constexpr double kPnpBf = 250.0;
    static constexpr double kVafVolts = 80.0;
    static constexpr double kIkfAmps = 0.15;

    // Control Logic & Hold Timer
    static constexpr double kR55TndChgOhms = 3300.0;
    static constexpr double kR44EfgChgOhms = 10000.0;
    static constexpr double kCHoldFarads = 22.0e-6;
    static constexpr double kRQ9BaseOhms = 100000.0;

    // LFO (IC1a + IC1b + Q7 + Q8)
    static constexpr double kLfoPotMaxOhms = 50000.0; // 50kA
    static constexpr double kLfoR39Ohms = 2.2e6;
    static constexpr double kLfoR40Ohms = 10000.0;
    static constexpr double kLfoC6Farads = 3.3e-6;
    static constexpr double kLfoR8Ohms = 100000.0;
    static constexpr double kLfoR27Ohms = 390000.0;
    static constexpr double kLfoR28Ohms = 390000.0;
    static constexpr double kLfoQ8RBaseOhms = 100000.0;
    static constexpr double kLfoQ8RcOhms = 10000.0;
    static constexpr double kLfoQ8ReOhms = 10000.0;
    static constexpr double kIc2bRonOhms = 300.0;
    static constexpr double kLfoR54AstroOhms = 120000.0;
    static constexpr double kLfoR57NormOhms = 150000.0;
    static constexpr double kDiodeIs = 2.5e-9;
    static constexpr double kDiodeN = 1.75;

    // Thunder Generator (Q2 + Q1)
    static constexpr double kTndRGateOhms = 100000.0;
    static constexpr double kTndR29LfoOhms = 220000.0;
    static constexpr double kTndR4Ohms = 22000.0;
    static constexpr double kTndR1Ohms = 2200.0;
    static constexpr double kTndC1Farads = 3.3e-6;
    static constexpr double kTndR37Ohms = 330000.0;

    // Noise + 4-Pole Ladder VCF + Cutoff Expo Sink
    static constexpr double kNoiseR82Ohms = 100.0;
    static constexpr double kNoiseVr1MaxOhms = 5000.0;
    static constexpr double kNoiseRFbOhms = 470.0;
    static constexpr double kNoiseR69Ohms = 10000.0;
    static constexpr double kLadderR66Ohms = 470.0;
    static constexpr double kLadderR67Ohms = 470.0;
    static constexpr double kLadderR68Ohms = 470.0;
    static constexpr double kLadderCDiffFarads = 0.22e-6;
    static constexpr double kLadderVBias10Volts = 10.0;
    static constexpr double kLadderIc5Gain = 1.0 + 560000.0 / 10000.0; // 57.0
    static constexpr double kLadderIc5PoleHz = 52630.0;                 // 3 MHz NJM4558 GBW / 57x
    static constexpr double kLadderFcScale = 1.049;
    static constexpr double kLadderReSeriesOhms = 0.55;

    static constexpr double kResR60Ohms = 1000.0;
    static constexpr double kResR23Ohms = 100000.0;
    static constexpr double kResR59Ohms = 4700.0;
    static constexpr double kResRFbInOhms = 1500.0;

    static constexpr double kCutoffPotMaxOhms = 50000.0;
    static constexpr double kCutoffR64Ohms = 560000.0;
    static constexpr double kCutoffR88Ohms = 390000.0;
    static constexpr double kCutoffR78Ohms = 1800.0;
    static constexpr double kVr3MaxOhms = 500000.0;
    static constexpr double kR77Ohms = 15000.0;

    // VCA + Expo Sink + ASTRO Modulators + Output
    static constexpr double kVcaR24Ohms = 100000.0;
    static constexpr double kVcaR95Ohms = 1500.0;
    static constexpr double kVcaR47ColOhms = 10000.0;
    static constexpr double kVcaR49DiffOhms = 10000.0;
    static constexpr double kVcaR35FbOhms = 220000.0;
    static constexpr double kVcaTransOhms =
        (kVcaR35FbOhms / (kVcaR47ColOhms + kVcaR49DiffOhms)) * kVcaR47ColOhms; // 110 kOhm
    static constexpr double kVcaInDiv = kVcaR95Ohms / (kVcaR24Ohms + kVcaR95Ohms);

    static constexpr double kVcaR5TailOhms = 22000.0;
    static constexpr double kVcaR6HoldOhms = 22000.0;
    static constexpr double kVcaR80M14Ohms = 1.0e6;
    static constexpr double kVcaR79GndOhms = 1800.0;
    static constexpr double kVcaR58M14Ohms = 150000.0;
    static constexpr double kVcaVr2MaxOhms = 50000.0;
    static constexpr double kVcaR38SerOhms = 330000.0;
    static constexpr double kVcaQ6R26Ohms = 33000.0;
    static constexpr double kVcaQ6C4Farads = 1.0e-6;
    static constexpr double kVcaQ6R52VcfOhms = 680000.0;
    static constexpr double kVcaQ6R31VcaOhms = 220000.0;
    static constexpr double kVcaQ3RmidOhms = 220000.0;
    static constexpr double kVcaQ3C3Farads = 1.0e-6;

    static constexpr double kVrVolMaxOhms = 50000.0;
    static constexpr double kRVolGndOhms = 5600.0;
    static constexpr double kOutputLineScale = 0.38;

    static constexpr double kDefaultVr1NoisePos = 0.40;
    static constexpr double kDefaultVr2LevelPos = 1.00;
    static constexpr double kDefaultVr3CutoffAdjPos = 0.50;

    void prepare(double sampleRate) noexcept
    {
        sampleRate_ = (sampleRate > 100.0) ? sampleRate : 48000.0;
        dt_ = 1.0 / sampleRate_;
        ladderOsFactor_ = (sampleRate_ <= 50000.0) ? 8 : ((sampleRate_ <= 100000.0) ? 4 : 2);

        fsOs_ = sampleRate_ * static_cast<double>(ladderOsFactor_);
        dtOs_ = dt_ / static_cast<double>(ladderOsFactor_);
        aNhpf_ = std::exp(-2.0 * std::numbers::pi * 159.15 * dt_);
        a4558_ = std::exp(-2.0 * std::numbers::pi * kLadderIc5PoleHz * dtOs_);
        b4558_ = 1.0 - a4558_;
        aVhpf_ = std::exp(-2.0 * std::numbers::pi * 1.59 * dt_);
        aEhpf_ = std::exp(-2.0 * std::numbers::pi * 28.63 * dt_);
        aTndDec_ = std::exp(-dt_ / (kTndR37Ohms * kTndC1Farads));
        ctrlDiv_ = std::max(1, static_cast<int>(std::lround(sampleRate_ / 6000.0)));

        const double fAa = std::min(0.42 * sampleRate_, 20000.0);
        const double K = std::tan(std::numbers::pi * fAa / fsOs_);
        constexpr std::array<double, 2> kButter4D = {1.8477590650225735, 0.7653668647301795};
        for (std::size_t idx = 0; idx < 2; ++idx)
        {
            const double d = kButter4D[idx];
            const double norm = 1.0 / (1.0 + d * K + K * K);
            aaDecim_[idx].b0 = K * K * norm;
            aaDecim_[idx].b1 = 2.0 * aaDecim_[idx].b0;
            aaDecim_[idx].b2 = aaDecim_[idx].b0;
            aaDecim_[idx].a1 = 2.0 * (K * K - 1.0) * norm;
            aaDecim_[idx].a2 = (1.0 - d * K + K * K) * norm;
        }

        reset();
    }

    void reset(std::uint64_t seed = 0x5E900D11ULL) noexcept
    {
        rngState_ = (seed != 0ULL) ? seed : 0x5E900D11ULL;
        latchedVoice_ = SoundEffectVoice::Wind;
        ic1bSq_ = kOpAmpSatPosVolts;
        lfoTri_ = -0.26;
        prevEfg_ = false;
        prevEft_ = false;
        q7Pulse_ = 0.0;
        efHold_ = 0.0;
        prevQ2On_ = true;
        tndTrig_ = 0.0;
        tndEnv_ = 0.0;
        q6Col_ = kVPlusV;
        c3Mid_ = kVPlusV;
        noiseHpfX1_ = 0.0;
        noiseHpfY1_ = 0.0;
        s_.fill(0.0);
        ladderIc5Y_ = 0.0;
        aaDecim_[0].reset();
        aaDecim_[1].reset();
        vcaHpfX1_ = 0.0;
        vcaHpfY1_ = 0.0;
        efoHpfX1_ = 0.0;
        efoHpfY1_ = 0.0;

        ctrlCounter_ = 0;
        ctrlInit_ = false;
        cachedFcHz_ = 100.0;
        cachedVcaGain_ = 0.0;
        prevOscHigh_ = false;
        prevFenvHigh_ = false;
        prevCtrlEfg_ = false;
        prevCutoff_ = 0.5;
        warmVcaVb_ = 0.55;
        warmQ4Ve_ = -1.0;
        warmQ4Itail_ = 50.0e-6;
        hasLfoSpeedCache_ = false;
        lastLfoSpeed_ = 0.0;
        cachedRLfoEff_ = kLfoR39Ohms;
    }

    void setTrimmers(double vr1NoisePos, double vr2LevelPos, double vr3CutoffAdjPos) noexcept
    {
        vr1NoisePos_ = std::clamp(vr1NoisePos, 0.0, 1.0);
        vr2LevelPos_ = std::clamp(vr2LevelPos, 0.0, 1.0);
        vr3CutoffAdjPos_ = std::clamp(vr3CutoffAdjPos, 0.0, 1.0);
    }

    // SW-51 priority chain: WIND > WAVE > ASTRO > THUNDER, plus EFG wired-OR
    [[nodiscard]] static constexpr SoundEffectVoice resolveSw51Priority(
        bool wind, bool wave, bool astro, bool thunder) noexcept
    {
        if (wind) return SoundEffectVoice::Wind;
        if (wave) return SoundEffectVoice::Wave;
        if (astro) return SoundEffectVoice::Astro;
        if (thunder) return SoundEffectVoice::Thunder;
        return SoundEffectVoice::None;
    }

    [[nodiscard]] static double audioTaper50kA(double pos01) noexcept
    {
        const double p = std::clamp(pos01, 0.0, 1.0);
        if (p <= 0.0) return 0.0;
        // 50kA audio taper: 0.0 -> 0.0, 0.5 -> ~0.15, 1.0 -> 1.0
        constexpr double kAlpha = 0.025;
        static const double kLogFactor = std::log(1.0 + 1.0 / kAlpha);
        return (std::exp(kLogFactor * p) - 1.0) * kAlpha;
    }

    [[nodiscard]] static double lfoEffectiveResistanceOhms(double lfoSpeed01) noexcept
    {
        const double a = audioTaper50kA(lfoSpeed01);
        const double rBot = a * kLfoPotMaxOhms;
        const double rTop = (1.0 - a) * kLfoPotMaxOhms;
        const double rTh = (rTop * rBot) / kLfoPotMaxOhms;
        const double gEff = (1.0 / kLfoR39Ohms) + (a / (rTh + kLfoR40Ohms));
        return 1.0 / gEff;
    }

    [[nodiscard]] static double ladderFc1PoleHz(double iTailAmps) noexcept
    {
        const double iSide = std::max(1.0e-9, 0.5 * iTailAmps);
        const double rLoop = 2.0 * (kThermalVolts / iSide + kLadderReSeriesOhms);
        return kLadderFcScale / (2.0 * std::numbers::pi * rLoop * kLadderCDiffFarads);
    }

    [[nodiscard]] static double solveQ4Q14CutoffHz(
        double cutoff01,
        double vcfCvDriveVolts,
        double vr3Pos = kDefaultVr3CutoffAdjPos,
        double q6ColVolts = kVPlusV,
        bool includeQ6 = true) noexcept
    {
        const double c = std::clamp(cutoff01, 0.0, 1.0);
        const double vCo2 = kVPlus15s * c;
        const double rCo2Eff = kCutoffR64Ohms + c * (1.0 - c) * kCutoffPotMaxOhms;

        double gCv = (1.0 / rCo2Eff) + (1.0 / kCutoffR88Ohms) + (1.0 / kCutoffR78Ohms);
        double iCv = (vCo2 / rCo2Eff) + (kVMinusV / kCutoffR88Ohms);
        if (includeQ6)
        {
            gCv += 1.0 / kVcaQ6R52VcfOhms;
            iCv += q6ColVolts / kVcaQ6R52VcfOhms;
        }
        const double vCv = (iCv / gCv) + vcfCvDriveVolts;

        const double vr3 = std::clamp(vr3Pos, 0.0, 1.0);
        const double rVr3 = (1.0 - vr3) * kVr3MaxOhms + kR77Ohms;

        double vE = std::max(0.45, vCv + 0.62);
        double iTail = 50.0e-6;
        for (int iter = 0; iter < 25; ++iter)
        {
            const double iVr3 = std::max(1.0e-9, (kVPlusV - vE) / rVr3);
            const double iB14 = iTail / kNpnBf;
            const double iE4 = std::max(1.0e-9, iVr3 - iB14);
            const double vEb4 =
                kThermalVolts * std::log(iE4 / kPnpIs) + iE4 * 0.5 + (iE4 / kPnpBf) * 15.0;
            vE = 0.5 * vE + 0.5 * (vCv + vEb4);

            const double vBe14 = vE - iTail * 0.5 - (iTail / kNpnBf) * 20.0;
            const double i0_14 = kNpnIs * std::exp(std::min(38.0, vBe14 / kThermalVolts));
            const double vC14 = std::max(0.1, 4.84 - iTail * kLadderR68Ohms);
            iTail = i0_14 * (1.0 + vC14 / kVafVolts);
        }

        iTail = std::clamp(iTail, 1.0e-8, 8.0e-3);
        return ladderFc1PoleHz(iTail);
    }

    [[nodiscard]] static double solveQ4Q14CutoffHzWithLfo(
        double cutoff01,
        double lfoTriVolts,
        bool oscHigh,
        bool fenvHigh,
        double tndCvDriveVolts,
        double vr3Pos = kDefaultVr3CutoffAdjPos,
        double q6ColVolts = kVPlusV) noexcept
    {
        double vEWarm = -1.0;
        double iTailWarm = 50.0e-6;
        return solveQ4Q14CutoffHzWithLfoImpl(
            cutoff01, lfoTriVolts, oscHigh, fenvHigh, tndCvDriveVolts, vr3Pos, q6ColVolts,
            vEWarm, iTailWarm);
    }

    [[nodiscard]] static double solveQ5Q20VcaGain(
        double efHoldVolts,
        double vr2Pos,
        double q6ColVolts,
        double d1ModVolts,
        bool q6On) noexcept
    {
        double vbWarm = 0.55;
        return solveQ5Q20VcaGainImpl(
            efHoldVolts, vr2Pos, q6ColVolts, d1ModVolts, q6On, vbWarm);
    }

    Ef11Outputs processSample(const SoundEffectPanelState& panel, bool eftTrigger = false) noexcept
    {
        const double dt = dt_;
        const SoundEffectVoice activeVoice =
            resolveSw51Priority(panel.wind, panel.wave, panel.astro, panel.thunder);
        const bool efg = (activeVoice != SoundEffectVoice::None);
        if (efg)
        {
            latchedVoice_ = activeVoice;
        }

        const bool peakHigh =
            (latchedVoice_ == SoundEffectVoice::Wind) || (latchedVoice_ == SoundEffectVoice::Astro);
        const bool ic3cLow =
            (latchedVoice_ == SoundEffectVoice::Astro) || (latchedVoice_ == SoundEffectVoice::Thunder);
        const bool fenvHigh = (latchedVoice_ == SoundEffectVoice::Thunder);

        // EF_HOLD charging via D4 (3.3k from TND) & D5 (10k from EFG)
        const double vTnd = (activeVoice == SoundEffectVoice::Thunder) ? kVPlus15s : 0.0;
        const double vEfg = efg ? kVPlus15s : 0.0;
        double iChg = 0.0;
        if (vEfg - 0.60 > efHold_)
        {
            iChg += (vEfg - 0.60 - efHold_) / kR44EfgChgOhms;
        }
        if (vTnd - 0.60 > efHold_)
        {
            iChg += (vTnd - 0.60 - efHold_) / kR55TndChgOhms;
        }

        // Discharge through Q9 (100k series to ~0.53V) and R6 (22k) into Q5 clamp / R80 (1M to -14V)
        double iDis = 0.0;
        if (efHold_ > 0.53)
        {
            iDis += (efHold_ - 0.53) / kRQ9BaseOhms;
        }
        iDis += std::max(
            (efHold_ - 0.55) / kVcaR6HoldOhms,
            (efHold_ - kVMinusV) / (kVcaR6HoldOhms + kVcaR80M14Ohms));
        efHold_ = std::clamp(efHold_ + (dt / kCHoldFarads) * (iChg - iDis), -0.30, 14.4);

        const bool q9On = (efHold_ > 0.53);
        const bool oscHigh = peakHigh && ic3cLow && q9On;

        // LFO Reset on EFG or EFT rising edge (Q7 resets C6 to ~0V)
        if ((efg && !prevEfg_) || (eftTrigger && !prevEft_))
        {
            q7Pulse_ = 0.008;
        }
        prevEfg_ = efg;
        prevEft_ = eftTrigger;

        if (!hasLfoSpeedCache_ || std::abs(panel.lfoSpeed - lastLfoSpeed_) >= 1.0e-7)
        {
            lastLfoSpeed_ = panel.lfoSpeed;
            cachedRLfoEff_ = lfoEffectiveResistanceOhms(panel.lfoSpeed);
            hasLfoSpeedCache_ = true;
        }
        const double rLfoEff = cachedRLfoEff_;
        if (q7Pulse_ > 0.0)
        {
            q7Pulse_ = std::max(0.0, q7Pulse_ - dt);
            lfoTri_ += (dt / 0.001) * (-0.26 - lfoTri_);
            ic1bSq_ = kOpAmpSatPosVolts;
        }
        else
        {
            lfoTri_ -= (dt / (rLfoEff * kLfoC6Farads)) * ic1bSq_;
            lfoTri_ = std::clamp(lfoTri_, -12.5, 0.5);
            const double v5 =
                (lfoTri_ / kLfoR8Ohms + kVPlusV / kLfoR27Ohms + ic1bSq_ / kLfoR28Ohms)
                / (1.0 / kLfoR8Ohms + 1.0 / kLfoR27Ohms + 1.0 / kLfoR28Ohms);
            ic1bSq_ = (v5 >= 0.0) ? kOpAmpSatPosVolts : kOpAmpSatNegVolts;
        }

        // Thunder Q2/Q1 envelope generator (LFO->VCF routing via Q8/D6 is solved inside solveQ4Q14CutoffHzWithLfo)
        const double vQ2Th =
            (kVPlusV / kTndR4Ohms + vTnd / kTndRGateOhms + ic1bSq_ / kTndR29LfoOhms)
            / (1.0 / kTndR4Ohms + 1.0 / kTndRGateOhms + 1.0 / kTndR29LfoOhms);
        const bool q2On = (vQ2Th < (kVPlusV - 0.60));
        if (prevQ2On_ && !q2On)
        {
            tndTrig_ = 0.008;
        }
        prevQ2On_ = q2On;
        if (tndTrig_ > 0.0)
        {
            tndTrig_ = std::max(0.0, tndTrig_ - dt);
            tndEnv_ += (dt / (kTndR1Ohms * kTndC1Farads)) * (kVPlusV - 0.2 - tndEnv_);
        }
        else
        {
            tndEnv_ *= aTndDec_;
        }
        const double tndCvDrive = tndEnv_ * (kCutoffR78Ohms / (kTndR37Ohms + kCutoffR78Ohms));

        // Q6 ASTRO modulation (C4=1uF, R26=33k)
        if (oscHigh)
        {
            q6Col_ += (dt / (1000.0 * kVcaQ6C4Farads)) * (0.08 - q6Col_);
        }
        else
        {
            q6Col_ += (dt / (kVcaQ6R26Ohms * kVcaQ6C4Farads)) * (kVPlusV - q6Col_);
        }

        // Q3 ASTRO LFO->VCA modulator (R30=220k, C3=1uF to +V, R_mid=220k to D1)
        if (oscHigh)
        {
            if (c3Mid_ < -0.55)
            {
                constexpr double kTauC3On = 110000.0 * kVcaQ3C3Farads;
                c3Mid_ += (dt / kTauC3On) * (0.5 * (ic1bSq_ - 0.55) - c3Mid_);
            }
            else
            {
                constexpr double kTauC3Off = 220000.0 * kVcaQ3C3Farads;
                c3Mid_ += (dt / kTauC3Off) * (ic1bSq_ - c3Mid_);
            }
        }
        else
        {
            constexpr double kTauC3Rest = 110000.0 * kVcaQ3C3Farads;
            c3Mid_ += (dt / kTauC3Rest) * (0.5 * (ic1bSq_ + kVPlusV) - c3Mid_);
        }
        const double d1ModV = oscHigh ? c3Mid_ : kVPlusV;

        // 3-step Resonance Loop Gain K (IC2c = PEAK, IC2d = OSC)
        double rFbSer = kResR60Ohms + kResR23Ohms + kResR59Ohms + kResRFbInOhms;
        if (oscHigh && peakHigh)
        {
            rFbSer = kResR60Ohms + kResRFbInOhms;
        }
        else if (peakHigh)
        {
            rFbSer = kResR60Ohms + kResR59Ohms + kResRFbInOhms;
        }
        const double kFb = kLadderIc5Gain * (kLadderR67Ohms / (kLadderR67Ohms + rFbSer));

        const bool needCtrlUpdate =
            !ctrlInit_
            || (ctrlCounter_ == 0)
            || (oscHigh != prevOscHigh_)
            || (fenvHigh != prevFenvHigh_)
            || (efg != prevCtrlEfg_)
            || (std::abs(panel.cutoff - prevCutoff_) > 1.0e-5)
            || (efHold_ <= 0.12 && cachedVcaGain_ != 0.0);

        if (needCtrlUpdate)
        {
            cachedFcHz_ = solveQ4Q14CutoffHzWithLfoImpl(
                panel.cutoff, lfoTri_, oscHigh, fenvHigh, tndCvDrive,
                vr3CutoffAdjPos_, q6Col_, warmQ4Ve_, warmQ4Itail_);
            cachedVcaGain_ = solveQ5Q20VcaGainImpl(
                efHold_, vr2LevelPos_, q6Col_, d1ModV, oscHigh, warmVcaVb_);
            ctrlInit_ = true;
            prevOscHigh_ = oscHigh;
            prevFenvHigh_ = fenvHigh;
            prevCtrlEfg_ = efg;
            prevCutoff_ = panel.cutoff;
        }
        ctrlCounter_ = (ctrlCounter_ + 1 >= ctrlDiv_) ? 0 : (ctrlCounter_ + 1);

        const double fcHz = cachedFcHz_;
        const double vcaGain = cachedVcaGain_;

        if (!efg && efHold_ <= 0.12 && vcaGain == 0.0
            && std::abs(efoHpfY1_) < 1.0e-12 && std::abs(vcaHpfY1_) < 1.0e-12)
        {
            s_.fill(0.0);
            ladderIc5Y_ = 0.0;
            aaDecim_[0].reset();
            aaDecim_[1].reset();
            noiseHpfX1_ = 0.0;
            noiseHpfY1_ = 0.0;
            vcaHpfX1_ = 0.0;
            vcaHpfY1_ = 0.0;
            efoHpfX1_ = 0.0;
            efoHpfY1_ = 0.0;
            return Ef11Outputs{
                0.0,
                lfoTri_,
                efg,
                activeVoice,
                latchedVoice_,
                lfoTri_,
                fcHz,
                kFb,
                efHold_,
                0.0};
        }

        // White noise preamp (Q21 + IC6a + Vr.1 + C19/R69): ~1.2 mVrms physical B-E avalanche noise
        const double xRaw = nextGaussianNoise() * 0.0012;
        const double gNoiseAc =
            1.0 + (kNoiseRFbOhms + vr1NoisePos_ * kNoiseVr1MaxOhms) / kNoiseR82Ohms;
        const double nhpf = aNhpf_ * (noiseHpfY1_ + xRaw - noiseHpfX1_);
        noiseHpfX1_ = xRaw;
        noiseHpfY1_ = nhpf;
        const double vNoise = xRaw + (gNoiseAc - 1.0) * nhpf;
        const double vInLadder = vNoise * (kLadderR66Ohms / (kNoiseR69Ohms + kLadderR66Ohms));
        const double uIn = vInLadder / (2.0 * kThermalVolts);

        // Oversampled physical BJT 4-pole transistor ladder ODE + NJM4558 52.6 kHz pole + 4th-order Butterworth decimation LPF
        const double fcClamped = std::clamp(fcHz, 15.0, std::min(30000.0, fsOs_ * 0.095));
        const double wc = 2.0 * std::numbers::pi * fcClamped;
        const double halfH = 0.5 * dtOs_ * wc;
        const double h = dtOs_ * wc;

        double y1 = s_[0];
        double y2 = s_[1];
        double y3 = s_[2];
        double y4 = s_[3];
        double yIc5 = ladderIc5Y_;
        double yLad = 0.0;
        for (int os = 0; os < ladderOsFactor_; ++os)
        {
            const double t0 = std::tanh(uIn - kFb * yIc5);
            const double t1 = std::tanh(y1);
            const double t2 = std::tanh(y2);
            const double t3 = std::tanh(y3);
            const double t4 = std::tanh(y4);

            const double m1 = y1 + halfH * (t0 - t1);
            const double m2 = y2 + halfH * (t1 - t2);
            const double m3 = y3 + halfH * (t2 - t3);
            const double m4 = y4 + halfH * (t3 - t4);
            const double yIc5m = yIc5 + 0.5 * b4558_ * (y4 - yIc5);

            const double tm0 = std::tanh(uIn - kFb * yIc5m);
            const double tm1 = std::tanh(m1);
            const double tm2 = std::tanh(m2);
            const double tm3 = std::tanh(m3);
            const double tm4 = std::tanh(m4);

            y1 += h * (tm0 - tm1);
            y2 += h * (tm1 - tm2);
            y3 += h * (tm2 - tm3);
            y4 += h * (tm3 - tm4);
            yIc5 = b4558_ * y4 + a4558_ * yIc5;

            double dec = aaDecim_[0].process(yIc5);
            dec = aaDecim_[1].process(dec);
            yLad = dec;
        }
        s_[0] = y1;
        s_[1] = y2;
        s_[2] = y3;
        s_[3] = y4;
        ladderIc5Y_ = yIc5;

        const double vVcfOut =
            std::clamp(yLad * (2.0 * kThermalVolts) * kLadderIc5Gain, -12.5, 12.5);

        // VCA input HPF (C5=1uF into R24=100k -> 1.59 Hz)
        const double vhpf = aVhpf_ * (vcaHpfY1_ + vVcfOut - vcaHpfX1_);
        vcaHpfX1_ = vVcfOut;
        vcaHpfY1_ = vhpf;

        // Soft-saturate Q23 VCA + IC6b (+-12.5V rails)
        const double vVcaOut = 12.5 * std::tanh((vhpf * vcaGain) / 12.5);

        // Output coupling C_EFO=0.1uF into 50kB + 5.6k = 55.6k (28.63 Hz HPF)
        const double ehpf = aEhpf_ * (efoHpfY1_ + vVcaOut - efoHpfX1_);
        efoHpfX1_ = vVcaOut;
        efoHpfY1_ = ehpf;

        // 50kB SOUND EFFECT VOLUME + 5.6k bottom resistor
        const double vol = std::clamp(panel.volume, 0.0, 1.0);
        const double volRatio = (kRVolGndOhms + vol * kVrVolMaxOhms) / (kRVolGndOhms + kVrVolMaxOhms);
        const double audioOut = (ehpf * volRatio) * kOutputLineScale;

        return Ef11Outputs{
            audioOut,
            lfoTri_,
            efg,
            activeVoice,
            latchedVoice_,
            lfoTri_,
            fcHz,
            kFb,
            efHold_,
            vcaGain};
    }

private:
    [[nodiscard]] static double solveQ4Q14CutoffHzWithLfoImpl(
        double cutoff01,
        double lfoTriVolts,
        bool oscHigh,
        bool fenvHigh,
        double tndCvDriveVolts,
        double vr3Pos,
        double q6ColVolts,
        double& vEWarm,
        double& iTailWarm) noexcept
    {
        const double rE8Eff = kLfoQ8ReOhms + kLfoQ8RBaseOhms / (kNpnBf + 1.0);
        const double iE8 = std::max(0.0, (lfoTriVolts - 0.62 - kVMinusV) / rE8Eff);
        const double iC8 = iE8 * (kNpnBf / (kNpnBf + 1.0));
        double vQ8Oc = kVPlusV - iC8 * kLfoQ8RcOhms;
        const double vQ8Min = std::max(0.05, kVMinusV + iE8 * kLfoQ8ReOhms + 0.12);
        const double rQ8Out = (vQ8Oc <= vQ8Min) ? 0.0 : kLfoQ8RcOhms;
        vQ8Oc = std::max(vQ8Min, vQ8Oc);

        const double c = std::clamp(cutoff01, 0.0, 1.0);
        const double vCo2 = kVPlus15s * c;
        const double rCo2Eff = kCutoffR64Ohms + c * (1.0 - c) * kCutoffPotMaxOhms;

        double gCv = (1.0 / rCo2Eff) + (1.0 / kCutoffR88Ohms) + (1.0 / kCutoffR78Ohms)
            + (1.0 / kVcaQ6R52VcfOhms);
        double iCv = (vCo2 / rCo2Eff) + (kVMinusV / kCutoffR88Ohms)
            + (q6ColVolts / kVcaQ6R52VcfOhms);

        if (!fenvHigh)
        {
            const double rLfo = oscHigh
                ? (kLfoR57NormOhms * (kLfoR54AstroOhms + kIc2bRonOhms))
                    / (kLfoR57NormOhms + kLfoR54AstroOhms + kIc2bRonOhms)
                : kLfoR57NormOhms;
            const double rSrc = rLfo + rQ8Out;
            const double vCvOc = iCv / gCv;
            if (vQ8Oc > vCvOc + 0.25)
            {
                double vd = 0.50;
                for (int k = 0; k < 4; ++k)
                {
                    const double vCvTmp = (iCv + (vQ8Oc - vd) / rSrc) / (gCv + 1.0 / rSrc);
                    const double iD = std::max(1.0e-10, (vQ8Oc - vd - vCvTmp) / rSrc);
                    vd = kDiodeN * kThermalVolts * std::log(iD / kDiodeIs + 1.0);
                }
                gCv += 1.0 / rSrc;
                iCv += (vQ8Oc - vd) / rSrc;
            }
        }

        const double vCv = (iCv / gCv) + tndCvDriveVolts;
        const double vr3 = std::clamp(vr3Pos, 0.0, 1.0);
        const double rVr3 = (1.0 - vr3) * kVr3MaxOhms + kR77Ohms;

        double vE = (vEWarm > 0.0) ? vEWarm : std::max(0.45, vCv + 0.62);
        double iTail = (vEWarm > 0.0) ? iTailWarm : 50.0e-6;
        for (int iter = 0; iter < 25; ++iter)
        {
            const double iVr3 = std::max(1.0e-9, (kVPlusV - vE) / rVr3);
            const double iB14 = iTail / kNpnBf;
            const double iE4 = std::max(1.0e-9, iVr3 - iB14);
            const double vEb4 =
                kThermalVolts * std::log(iE4 / kPnpIs) + iE4 * 0.5 + (iE4 / kPnpBf) * 15.0;
            const double vENew = 0.5 * vE + 0.5 * (vCv + vEb4);

            const double vBe14 = vENew - iTail * 0.5 - (iTail / kNpnBf) * 20.0;
            const double i0_14 = kNpnIs * std::exp(std::min(38.0, vBe14 / kThermalVolts));
            const double vC14 = std::max(0.1, 4.84 - iTail * kLadderR68Ohms);
            const double iTailNew = i0_14 * (1.0 + vC14 / kVafVolts);

            const bool converged =
                (std::abs(vENew - vE) < 1.0e-10)
                && (std::abs(iTailNew - iTail) <= 1.0e-9 * std::max(1.0e-9, iTailNew));
            vE = vENew;
            iTail = iTailNew;
            if (converged)
            {
                break;
            }
        }
        vEWarm = vE;
        iTailWarm = iTail;

        iTail = std::clamp(iTail, 1.0e-8, 8.0e-3);
        return ladderFc1PoleHz(iTail);
    }

    [[nodiscard]] static double solveQ5Q20VcaGainImpl(
        double efHoldVolts,
        double vr2Pos,
        double q6ColVolts,
        double d1ModVolts,
        bool q6On,
        double& vbWarm) noexcept
    {
        const double vr2 = std::clamp(vr2Pos, 0.0, 1.0);
        const double vVr2 = kVPlusV * vr2;
        const double rVr2Ser = kVcaR38SerOhms + vr2 * (1.0 - vr2) * kVcaVr2MaxOhms;
        const double rQ6Eff = q6On ? kVcaQ6R31VcaOhms : (kVcaQ6R31VcaOhms + kVcaQ6R26Ohms);

        double gB =
            (1.0 / rVr2Ser) + (1.0 / kVcaR79GndOhms) + (1.0 / kVcaR58M14Ohms) + (1.0 / rQ6Eff);
        const double iB =
            (vVr2 / rVr2Ser) + (kVMinusV / kVcaR58M14Ohms) + (q6ColVolts / rQ6Eff);
        double vQ5bOc = iB / gB;
        if (d1ModVolts < vQ5bOc - 0.55)
        {
            const double gD1 = 1.0 / kVcaQ3RmidOhms;
            vQ5bOc = (iB + (d1ModVolts + 0.55) * gD1) / (gB + gD1);
            gB += gD1;
        }
        const double rQ5bTh = 1.0 / gB;

        if (efHoldVolts <= 0.12)
        {
            return 0.0;
        }

        const double vQ23e = kLadderVBias10Volts - 0.65;
        const double iTailMax = (vQ23e - 0.08) / kVcaR5TailOhms;
        const double rEffQ5 = 0.5 + (rQ5bTh + 15.0) / (kPnpBf + 1.0);
        const double earlyQ20 = 1.0 + vQ23e / kVafVolts;
        constexpr double kGRes = (1.0 / kVcaR6HoldOhms) + (1.0 / kVcaR80M14Ohms);

        struct EvalOut
        {
            double f;
            double iC20;
            double df;
        };

        auto eval = [&](double vb) noexcept -> EvalOut {
            const double iRes =
                (efHoldVolts - vb) / kVcaR6HoldOhms + (kVMinusV - vb) / kVcaR80M14Ohms;
            const double iC20Raw =
                kNpnIs * (std::exp(std::min(38.0, vb / kThermalVolts)) - 1.0) * earlyQ20;
            const double iC20 = std::max(0.0, std::min(iTailMax, iC20Raw));
            const double iB20 = iC20 / kNpnBf;
            const double dIb20 =
                (iC20Raw > 0.0 && iC20Raw < iTailMax) ? (iC20 / (kThermalVolts * kNpnBf)) : 0.0;

            const double veb5 = vb - vQ5bOc;
            double iE5 = 0.0;
            double dIe5 = 0.0;
            if (veb5 > -0.2)
            {
                iE5 = kPnpIs * (std::exp(std::min(38.0, veb5 / kThermalVolts)) - 1.0)
                    * (1.0 + std::max(0.0, vb) / kVafVolts);
                if (iE5 > 1.0e-6)
                {
                    double ie = std::min(iE5, std::max(1.0e-6, veb5 / rEffQ5));
                    for (int n = 0; n < 5; ++n)
                    {
                        const double fInner =
                            kThermalVolts * std::log(std::max(1.0e-18, ie) / kPnpIs)
                            + ie * rEffQ5 - veb5;
                        const double dfInner = kThermalVolts / std::max(1.0e-18, ie) + rEffQ5;
                        ie = std::max(1.0e-12, ie - fInner / dfInner);
                    }
                    iE5 = ie;
                    dIe5 = iE5 / (kThermalVolts + iE5 * rEffQ5);
                }
                else
                {
                    dIe5 = std::max(0.0, iE5) / kThermalVolts;
                }
            }
            return {iRes - iB20 - iE5, iC20, -kGRes - dIb20 - dIe5};
        };

        double lo = -1.0;
        double hi = 1.0;
        double vb = std::clamp(vbWarm, lo + 1.0e-6, hi - 1.0e-6);
        for (int iter = 0; iter < 24; ++iter)
        {
            const auto res = eval(vb);
            if (res.f > 0.0)
            {
                lo = vb;
            }
            else
            {
                hi = vb;
            }
            if (std::abs(res.f) < 1.0e-13 || (hi - lo) < 1.0e-11)
            {
                break;
            }
            double vbNext = (res.df < -1.0e-18) ? (vb - res.f / res.df) : (0.5 * (lo + hi));
            if (vbNext <= lo || vbNext >= hi)
            {
                vbNext = 0.5 * (lo + hi);
            }
            if (std::abs(vbNext - vb) < 1.0e-11)
            {
                vb = vbNext;
                break;
            }
            vb = vbNext;
        }
        vbWarm = vb;
        const double iC20 = eval(vb).iC20;
        return kVcaInDiv * (iC20 / (2.0 * kThermalVolts)) * kVcaTransOhms;
    }
    struct BiquadStage
    {
        double b0 = 1.0;
        double b1 = 0.0;
        double b2 = 0.0;
        double a1 = 0.0;
        double a2 = 0.0;
        double z1 = 0.0;
        double z2 = 0.0;

        void reset() noexcept
        {
            z1 = 0.0;
            z2 = 0.0;
        }

        [[nodiscard]] double process(double x) noexcept
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };

    double nextGaussianNoise() noexcept
    {
        double acc = 0.0;
        for (int i = 0; i < 4; ++i)
        {
            std::uint64_t x = rngState_;
            x ^= x >> 12;
            x ^= x << 25;
            x ^= x >> 27;
            rngState_ = x;
            const std::uint64_t r = x * 0x2545F4914F6CDD1DULL;
            const double u = static_cast<double>(r >> 11) * (1.0 / 9007199254740992.0);
            acc += (u - 0.5);
        }
        constexpr double kSqrt3 = 1.7320508075688772;
        return acc * kSqrt3;
    }

    double sampleRate_ = 48000.0;
    double dt_ = 1.0 / 48000.0;
    double fsOs_ = 48000.0 * 8.0;
    double dtOs_ = 1.0 / (48000.0 * 8.0);
    double aNhpf_ = std::exp(-2.0 * std::numbers::pi * 159.15 / 48000.0);
    double a4558_ = std::exp(-2.0 * std::numbers::pi * kLadderIc5PoleHz / (48000.0 * 8.0));
    double b4558_ = 1.0 - std::exp(-2.0 * std::numbers::pi * kLadderIc5PoleHz / (48000.0 * 8.0));
    double aVhpf_ = std::exp(-2.0 * std::numbers::pi * 1.59 / 48000.0);
    double aEhpf_ = std::exp(-2.0 * std::numbers::pi * 28.63 / 48000.0);
    double aTndDec_ = std::exp(-1.0 / (48000.0 * kTndR37Ohms * kTndC1Farads));
    int ctrlDiv_ = 8;

    double vr1NoisePos_ = kDefaultVr1NoisePos;
    double vr2LevelPos_ = kDefaultVr2LevelPos;
    double vr3CutoffAdjPos_ = kDefaultVr3CutoffAdjPos;

    std::uint64_t rngState_ = 0x5E900D11ULL;
    SoundEffectVoice latchedVoice_ = SoundEffectVoice::Wind;
    double ic1bSq_ = kOpAmpSatPosVolts;
    double lfoTri_ = -0.26;
    bool prevEfg_ = false;
    bool prevEft_ = false;
    double q7Pulse_ = 0.0;
    double efHold_ = 0.0;
    bool prevQ2On_ = true;
    double tndTrig_ = 0.0;
    double tndEnv_ = 0.0;
    double q6Col_ = kVPlusV;
    double c3Mid_ = kVPlusV;
    double noiseHpfX1_ = 0.0;
    double noiseHpfY1_ = 0.0;
    std::array<double, 4> s_{};
    int ladderOsFactor_ = 8;
    double ladderIc5Y_ = 0.0;
    std::array<BiquadStage, 2> aaDecim_{};
    double vcaHpfX1_ = 0.0;
    double vcaHpfY1_ = 0.0;
    double efoHpfX1_ = 0.0;
    double efoHpfY1_ = 0.0;

    int ctrlCounter_ = 0;
    bool ctrlInit_ = false;
    double cachedFcHz_ = 100.0;
    double cachedVcaGain_ = 0.0;
    bool prevOscHigh_ = false;
    bool prevFenvHigh_ = false;
    bool prevCtrlEfg_ = false;
    double prevCutoff_ = 0.5;
    double warmVcaVb_ = 0.55;
    double warmQ4Ve_ = -1.0;
    double warmQ4Itail_ = 50.0e-6;
    bool hasLfoSpeedCache_ = false;
    double lastLfoSpeed_ = 0.0;
    double cachedRLfoEff_ = kLfoR39Ohms;
};

} // namespace dx900::synth::dsp
