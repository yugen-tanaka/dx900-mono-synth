// Pure C++20 circuit-level model of SYN-26 VCF & VCA Envelope Generators:
//   - VCF EG (IC16, IC17, Q35/Q13 Decay mirror, Q12/Q34 Attack mirror,
//     Q33/Q11 Attack latch, Q14 gate/reset clamp, Vr.6/Vr.7, 100k fast release).
//   - VCA EG (IC14, IC15, Q32/Q8 Decay mirror, Q7/Q31 Attack mirror,
//     Q30/Q6 Attack latch, Q9 gate/reset clamp, Vr.4/Vr.5, 33k fast release).
//   - 15 ms retrigger gap (Q24/Q26 monostable) & IC18b fast-release gating.
// Zero JUCE dependencies, zero heap allocations.
#pragma once

#include <algorithm>
#include <cmath>

namespace dx900::synth::dsp
{

enum class EnvelopeChannel
{
    Vcf = 0, // 100 kOhm fast-release resistor (tau = 22.0 ms)
    Vca = 1  // 33 kOhm fast-release resistor (tau = 7.26 ms)
};

class Syn26EnvelopeGenerator
{
public:
    static constexpr double kTimingCapFarads = 0.22e-6;
    static constexpr double kFastReleaseVcfOhms = 100000.0;
    static constexpr double kFastReleaseVcaOhms = 33000.0;
    static constexpr double kLeakageOhms = 100000000.0;
    static constexpr double kVrTotalOhms = 50000.0;
    static constexpr double kOpAmpSatVolts = 13.5;
    static constexpr double kRetriggerGapSeconds = 0.015;
    static constexpr double kLatchRailHighVolts = 14.92;
    static constexpr double kLatchTripVolts = 7.985;

    // Semiconductor parameters (2SC536 / 2SA564 / 1S2473)
    static constexpr double kThermalVolts = 0.025864;
    static constexpr double kIsN = 1.5e-14;
    static constexpr double kBfN = 220.0;
    static constexpr double kVafN = 80.0;
    static constexpr double kRbN = 20.0;
    static constexpr double kReN = 0.5;

    static constexpr double kIsP = 2.0e-14;
    static constexpr double kBfP = 250.0;
    static constexpr double kVafP = 80.0;
    static constexpr double kRbP = 15.0;
    static constexpr double kReP = 0.5;

    static constexpr double kIsD = 2.52e-9;
    static constexpr double kND = 1.752;
    static constexpr double kRsD = 0.568;

    explicit Syn26EnvelopeGenerator(EnvelopeChannel channel = EnvelopeChannel::Vcf) noexcept
        : channel_(channel)
        , rFrelOhms_(channel == EnvelopeChannel::Vcf ? kFastReleaseVcfOhms : kFastReleaseVcaOhms)
    {
    }

    void prepare(double sampleRate) noexcept
    {
        sampleRate_ = (sampleRate > 100.0) ? sampleRate : 48000.0;
    }

    void reset() noexcept
    {
        vCap_ = 0.0;
        latchOn_ = false;
        prevGateHigh_ = false;
        retrigTimerSeconds_ = 0.0;
        hasCachedSusCv_ = false;
        cachedSusCv_ = 0.0;
        cachedAttackTarget_ = 0.0;
    }

    void setTrimmers(double vrAtkPos, double vrDecPos) noexcept
    {
        vrAtkPos_ = std::clamp(vrAtkPos, 0.0, 1.0);
        vrDecPos_ = std::clamp(vrDecPos, 0.0, 1.0);
    }

    [[nodiscard]] EnvelopeChannel channel() const noexcept { return channel_; }
    [[nodiscard]] double valueVolts() const noexcept { return vCap_; }
    [[nodiscard]] double valueNormalized() const noexcept
    {
        return std::clamp(vCap_ / kLatchTripVolts, 0.0, 1.0);
    }
    [[nodiscard]] bool isAttackLatchOn() const noexcept { return latchOn_; }

    [[nodiscard]] static double attackOpVoltage(double atkCv, double vTarget, double vrAtk = 0.5) noexcept
    {
        const double rVr = 1.2e6 + vrAtk * (1.0 - vrAtk) * kVrTotalOhms;
        const double vVr = 15.0 * vrAtk;
        const double vp = vTarget * (270000.0 / (270000.0 + 39000.0));
        const double vo =
            vp * (1.0 + 39000.0 / 270000.0 + 39000.0 / rVr + 39000.0 / 3.3e6)
            - (39000.0 / 270000.0) * atkCv
            - (39000.0 / rVr) * vVr
            - (39000.0 / 3.3e6) * 15.0;
        return std::clamp(vo, -kOpAmpSatVolts, kOpAmpSatVolts);
    }

    [[nodiscard]] static double decayOpVoltage(double decCv, double vTarget, double vrDec = 0.5) noexcept
    {
        const double rVr = 390000.0 + vrDec * (1.0 - vrDec) * kVrTotalOhms;
        const double vVr = -15.0 + 30.0 * vrDec;
        const double vp = 0.5 * (decCv + vTarget);
        const double vo = vp * (1.0 + 100000.0 / rVr + 100000.0 / 130000.0) - (100000.0 / rVr) * vVr;
        return std::clamp(vo, -kOpAmpSatVolts, kOpAmpSatVolts);
    }

    [[nodiscard]] static double computeAttackTargetVolts(double susCv) noexcept
    {
        constexpr double rTh = (2200.0 * 5600.0) / (2200.0 + 5600.0);
        constexpr double vThDiv = kLatchRailHighVolts * (5600.0 / (2200.0 + 5600.0));
        constexpr double rSus = 100000.0;
        constexpr double vDTh = kND * kThermalVolts;
        double vt = vThDiv - 0.52;
        for (int it = 0; it < 4; ++it)
        {
            const double iD = std::max(1.0e-9, (vt - susCv) / rSus);
            const double vd = vDTh * std::log(iD / kIsD + 1.0) + iD * kRsD;
            vt = vThDiv - iD * rTh - vd;
        }
        return std::max(susCv, vt);
    }

    [[nodiscard]] static double attackCurrentAmps(
        double vCap, double vTarget, double atkCv, double vrAtk = 0.5) noexcept
    {
        if (vCap >= vTarget - 0.30)
            return 0.0;

        const double vop = attackOpVoltage(atkCv, vTarget, vrAtk);
        constexpr double rBPar = (10000.0 * 1800.0) / (10000.0 + 1800.0);
        const double vb0 = (vop / 10000.0 + vTarget / 1800.0) * rBPar;
        double ve = vTarget - 0.62;
        double ic34 = 0.0;
        double ic12Prev = 0.0;
        const double vec34 = std::max(0.0, vTarget - (vCap + 0.6));
        const double early34 = 1.0 + vec34 / kVafP;
        constexpr double early12 = 1.0 + 0.62 / kVafN;

        for (int it = 0; it < 3; ++it)
        {
            const double i1m = (ve - vCap) / 1.0e6;
            if (i1m <= 0.0)
                return 0.0;
            const double prevIc34 = ic34;
            const double dvB = vTarget - vb0 + (it > 0 ? (ic12Prev / kBfN) * rBPar : 0.0);
            const double gRaw = (kIsP / kIsN) / early12 * std::exp(std::min(30.0, dvB / kThermalVolts));
            double ic12 = i1m / (1.0 + 1.0 / kBfN + gRaw / kBfP);
            const double ic34Est = ic12 * gRaw * early34;
            const double vDropDiff = ic34Est * (kRbP / kBfP + kReP) - ic12 * (kRbN / kBfN + kReN);
            const double gCorr =
                (kIsP / kIsN) / early12 * std::exp(std::min(30.0, (dvB - vDropDiff) / kThermalVolts));
            ic12 = i1m / (1.0 + 1.0 / kBfN + gCorr / kBfP);
            ic12Prev = ic12;
            ic34 = ic12 * gCorr * early34;
            if (it >= 1 && std::abs(ic34 - prevIc34) <= 1.0e-12 * std::abs(ic34))
                break;
            const double vb = vb0 - (ic12 / kBfN) * rBPar;
            ve = vb - kThermalVolts * std::log(std::max(ic12, 1.0e-18) / (kIsN * early12))
                - ic12 * (kRbN / kBfN + kReN);
        }
        if (vCap + 0.35 > vTarget)
            return 0.0;
        return std::max(0.0, ic34);
    }

    [[nodiscard]] static double decayCurrentAmps(
        double vCap, double vTarget, double decCv, double vrDec = 0.5) noexcept
    {
        if (vCap <= vTarget + 0.25)
            return 0.0;

        const double vop = decayOpVoltage(decCv, vTarget, vrDec);
        constexpr double rBPar = (100000.0 * 1800.0) / (100000.0 + 1800.0);
        const double vb0 = (vop / 100000.0 + vTarget / 1800.0) * rBPar;
        double ve = vTarget + 0.48;
        double ic13 = 0.0;
        double ic35Prev = 0.0;
        const double vce13 = std::max(0.0, (vCap - 0.6) - vTarget);
        const double early13 = 1.0 + vce13 / kVafN;
        constexpr double early35 = 1.0 + 0.48 / kVafP;

        for (int it = 0; it < 3; ++it)
        {
            const double i1m = (vCap - ve) / 1.0e6;
            if (i1m <= 0.0)
                return 0.0;
            const double prevIc13 = ic13;
            const double vb = vb0 + (it > 0 ? (ic35Prev / kBfP) * rBPar : 0.0);
            const double dvB = vb - vTarget;
            const double gRaw = (kIsN / kIsP) / early35 * std::exp(std::min(30.0, dvB / kThermalVolts));
            double ic35 = i1m / (1.0 + 1.0 / kBfP + gRaw / kBfN);
            const double ic13Est = ic35 * gRaw * early13;
            const double vDropDiff = ic13Est * (kRbN / kBfN + kReN) - ic35 * (kRbP / kBfP + kReP);
            const double gCorr =
                (kIsN / kIsP) / early35 * std::exp(std::min(30.0, (dvB - vDropDiff) / kThermalVolts));
            ic35 = i1m / (1.0 + 1.0 / kBfP + gCorr / kBfN);
            ic35Prev = ic35;
            ic13 = ic35 * gCorr * early13;
            if (it >= 1 && std::abs(ic13 - prevIc13) <= 1.0e-12 * std::abs(ic13))
                break;
            const double vbRef = vb0 + (ic35 / kBfP) * rBPar;
            ve = vbRef + kThermalVolts * std::log(std::max(ic35, 1.0e-18) / (kIsP * early35))
                + ic35 * (kRbP / kBfP + kReP);
        }
        return std::max(0.0, ic13);
    }

    [[nodiscard]] static double fastReleaseCurrentAmps(double vCap, double rFrelOhms) noexcept
    {
        if (vCap <= 0.0)
            return 0.0;
        const double rTot = rFrelOhms + kRsD;
        constexpr double vTh = kND * kThermalVolts;
        if (vCap <= 0.35)
        {
            const double expTerm = std::exp(vCap / vTh);
            const double i = kIsD * (expTerm - 1.0) / (1.0 + (rTot * kIsD / vTh) * expTerm);
            return std::max(0.0, i);
        }
        double i = (vCap > 0.60) ? std::max(1.0e-14, (vCap - 0.55) / rTot)
                                 : kIsD * std::expm1(std::min(25.0, vCap / vTh));
        for (int it = 0; it < 5; ++it)
        {
            const double fVal = vTh * std::log(i / kIsD + 1.0) + i * rTot - vCap;
            const double dfVal = vTh / (i + kIsD) + rTot;
            i = std::max(1.0e-15, i - fVal / dfVal);
        }
        return std::max(0.0, i);
    }

    double processSample(
        double atkCv,
        double susCv,
        double decCv,
        bool gateHigh,
        bool retriggerPulse = false,
        bool sustainActive = false) noexcept
    {
        const double dt = 1.0 / sampleRate_;

        if (!gateHigh)
        {
            latchOn_ = false;
            retrigTimerSeconds_ = 0.0;
        }
        else
        {
            if (!prevGateHigh_)
            {
                retrigTimerSeconds_ = 0.0;
                latchOn_ = true;
            }
            if (retriggerPulse)
            {
                retrigTimerSeconds_ = kRetriggerGapSeconds;
                latchOn_ = false;
            }
        }
        prevGateHigh_ = gateHigh;

        const int nSub = std::max(1, static_cast<int>(std::ceil(dt / 6.0e-6)));

        auto clampAndLatch = [&](double v0, double v1, double kDeriv, double vTarget,
                                 bool q14On, bool fastReleaseOn) noexcept -> double {
            if (kDeriv > 0.0 && v1 > vTarget)
                v1 = vTarget;
            else if (kDeriv < 0.0 && !fastReleaseOn && v0 >= vTarget && v1 < vTarget)
                v1 = vTarget;
            v1 = std::clamp(v1, 0.0, kOpAmpSatVolts);
            if (latchOn_ && !q14On && v1 >= kLatchTripVolts)
            {
                v1 = kLatchTripVolts;
                latchOn_ = false;
            }
            return v1;
        };

        if (retrigTimerSeconds_ <= 0.0)
        {
            const bool q14On = !gateHigh;
            const bool fastReleaseOn = !(gateHigh || sustainActive);
            if (q14On && vCap_ <= 0.0)
            {
                vCap_ = 0.0;
                return 0.0;
            }

            double vTarget = 0.0;
            if (!q14On)
            {
                if (latchOn_)
                {
                    if (!hasCachedSusCv_ || std::abs(susCv - cachedSusCv_) > 1.0e-9)
                    {
                        cachedSusCv_ = susCv;
                        cachedAttackTarget_ = computeAttackTargetVolts(susCv);
                        hasCachedSusCv_ = true;
                    }
                    vTarget = cachedAttackTarget_;
                }
                else
                {
                    vTarget = std::max(0.0, susCv);
                }
            }

            if (!latchOn_ && !fastReleaseOn && vCap_ <= vTarget + 0.25 && vCap_ >= vTarget - 0.30)
            {
                vCap_ = std::max(0.0, vCap_ - dt * (vCap_ / (kLeakageOhms * kTimingCapFarads)));
                return vCap_;
            }

            const double k1 = computeDvDt(vCap_, vTarget, atkCv, decCv, fastReleaseOn);
            const double dvEst = std::abs(k1) * dt;
            if (!latchOn_ && !fastReleaseOn && dvEst < 1.0e-4 && std::abs(vCap_ - vTarget) > 0.30)
            {
                const double vMid = std::clamp(vCap_ + 0.5 * dt * k1, 0.0, kOpAmpSatVolts);
                const double k2 = computeDvDt(vMid, vTarget, atkCv, decCv, fastReleaseOn);
                vCap_ = clampAndLatch(vCap_, vCap_ + dt * k2, k2, vTarget, q14On, fastReleaseOn);
                return vCap_;
            }

            const double h = dt / static_cast<double>(nSub);
            for (int s = 0; s < nSub; ++s)
            {
                double vTgtSub = 0.0;
                if (!q14On)
                {
                    if (latchOn_)
                    {
                        if (!hasCachedSusCv_ || std::abs(susCv - cachedSusCv_) > 1.0e-9)
                        {
                            cachedSusCv_ = susCv;
                            cachedAttackTarget_ = computeAttackTargetVolts(susCv);
                            hasCachedSusCv_ = true;
                        }
                        vTgtSub = cachedAttackTarget_;
                    }
                    else
                    {
                        vTgtSub = std::max(0.0, susCv);
                    }
                }
                const double v0 = vCap_;
                const double k1Sub = (s == 0) ? k1 : computeDvDt(v0, vTgtSub, atkCv, decCv, fastReleaseOn);
                const double vMid = std::clamp(v0 + 0.5 * h * k1Sub, 0.0, kOpAmpSatVolts);
                const double k2Sub = computeDvDt(vMid, vTgtSub, atkCv, decCv, fastReleaseOn);
                vCap_ = clampAndLatch(v0, v0 + h * k2Sub, k2Sub, vTgtSub, q14On, fastReleaseOn);
            }
            return vCap_;
        }

        const double h = dt / static_cast<double>(nSub);

        for (int s = 0; s < nSub; ++s)
        {
            bool inRetrigGap = false;
            if (gateHigh && retrigTimerSeconds_ > 0.0)
            {
                inRetrigGap = true;
                retrigTimerSeconds_ -= h;
                if (retrigTimerSeconds_ <= 0.0)
                {
                    retrigTimerSeconds_ = 0.0;
                    latchOn_ = true;
                    inRetrigGap = false;
                }
            }

            const bool q14On = (!gateHigh) || inRetrigGap;
            const bool ic18bHigh = (gateHigh && !inRetrigGap) || sustainActive;
            const bool fastReleaseOn = !ic18bHigh;

            double vTarget = 0.0;
            if (!q14On)
            {
                if (latchOn_)
                {
                    if (!hasCachedSusCv_ || std::abs(susCv - cachedSusCv_) > 1.0e-9)
                    {
                        cachedSusCv_ = susCv;
                        cachedAttackTarget_ = computeAttackTargetVolts(susCv);
                        hasCachedSusCv_ = true;
                    }
                    vTarget = cachedAttackTarget_;
                }
                else
                {
                    vTarget = std::max(0.0, susCv);
                }
            }

            const double v0 = vCap_;
            const double k1 = computeDvDt(v0, vTarget, atkCv, decCv, fastReleaseOn);
            const double vMid = std::clamp(v0 + 0.5 * h * k1, 0.0, kOpAmpSatVolts);
            const double k2 = computeDvDt(vMid, vTarget, atkCv, decCv, fastReleaseOn);
            vCap_ = clampAndLatch(v0, v0 + h * k2, k2, vTarget, q14On, fastReleaseOn);
        }

        return vCap_;
    }

private:
    [[nodiscard]] double computeDvDt(
        double vCap,
        double vTarget,
        double atkCv,
        double decCv,
        bool fastReleaseOn) const noexcept
    {
        const double iAtk = attackCurrentAmps(vCap, vTarget, atkCv, vrAtkPos_);
        const double iDec = decayCurrentAmps(vCap, vTarget, decCv, vrDecPos_);
        const double iFrel = fastReleaseOn ? fastReleaseCurrentAmps(vCap, rFrelOhms_) : 0.0;
        const double iLeak = vCap / kLeakageOhms;
        return (iAtk - iDec - iFrel - iLeak) / kTimingCapFarads;
    }

    EnvelopeChannel channel_ = EnvelopeChannel::Vcf;
    double rFrelOhms_ = kFastReleaseVcfOhms;
    double sampleRate_ = 48000.0;
    double vrAtkPos_ = 0.5;
    double vrDecPos_ = 0.5;

    double vCap_ = 0.0;
    bool latchOn_ = false;
    bool prevGateHigh_ = false;
    double retrigTimerSeconds_ = 0.0;
    bool hasCachedSusCv_ = false;
    double cachedSusCv_ = 0.0;
    double cachedAttackTarget_ = 0.0;
};

} // namespace dx900::synth::dsp
