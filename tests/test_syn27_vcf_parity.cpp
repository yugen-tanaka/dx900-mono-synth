#include "dsp/Syn26EnvelopeGenerator.hpp"
#include "dsp/Syn27Modulators.hpp"
#include "dsp/Syn27Vcf.hpp"
#include "dsp/Syn27Vco.hpp"
#include "dsp/Syn28PresetMatrix.hpp"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

using namespace dx900::synth::dsp;

namespace
{

double goertzelMagnitude(const std::vector<double>& x, double fs, double freqHz, std::size_t startIdx)
{
    const std::size_t n = x.size() - startIdx;
    const double omega = 2.0 * std::numbers::pi * freqHz / fs;
    const double coeff = 2.0 * std::cos(omega);
    double q1 = 0.0;
    double q2 = 0.0;
    for (std::size_t i = startIdx; i < x.size(); ++i)
    {
        const double q0 = coeff * q1 - q2 + x[i];
        q2 = q1;
        q1 = q0;
    }
    const double real = q1 - q2 * std::cos(omega);
    const double imag = q2 * std::sin(omega);
    return (2.0 / static_cast<double>(n)) * std::sqrt(real * real + imag * imag);
}

double findMinus3dBFreq(const Syn27Vcf& vcf, double fc1PoleHz, double feedbackK)
{
    const double dcRef = vcf.frequencyResponseLinear(fc1PoleHz, feedbackK, 10.0);
    double lo = 15.0;
    double hi = 22000.0;
    for (int i = 0; i < 60; ++i)
    {
        const double mid = 0.5 * (lo + hi);
        const double db = 20.0 * std::log10(std::max(1.0e-12, vcf.frequencyResponseLinear(fc1PoleHz, feedbackK, mid) / dcRef));
        if (db > -3.0103)
            lo = mid;
        else
            hi = mid;
    }
    return 0.5 * (lo + hi);
}

} // namespace

TEST_CASE("SYN-27 VCF 16-voice CV summer, HORN 4.30 Vp-p CP2, active-low KF1/KF2, and WOW/BLI/GROWL", "[dsp][syn27]")
{
    constexpr double kKcvA4 = Syn27Vcf::kcvPhysicalFromMidi(69.0);
    REQUIRE(std::abs(Syn27Vcf::kcvSyn26ToPhysicalVolts(-1.875 * (69.0 - 36.0) / 12.0) - kKcvA4) < 1.0e-12);

    // 1. HORN CP2 = 4.30 Vp-p at Vr.4 = 0.531 with PCB-confirmed R148 = 220k
    {
        const auto& hrn = syn28Preset(VoiceId::Horn);
        const auto r0 = Syn27Vcf::solveCutoffCv(
            kKcvA4, hrn.cv.cof, hrn.flags.kf1, hrn.flags.kf2, hrn.cv.fe, 0.0);
        const auto r1 = Syn27Vcf::solveCutoffCv(
            kKcvA4, hrn.cv.cof, hrn.flags.kf1, hrn.flags.kf2, hrn.cv.fe, 7.985);
        REQUIRE(std::abs((r1.vCp2 - r0.vCp2) - 4.303) < 0.05);
    }

    // 2. All 16 voices rest & peak sanity and key report targets
    for (std::size_t idx = 0; idx < kNumVoices; ++idx)
    {
        const auto vid = static_cast<VoiceId>(idx);
        const auto& p = syn28Preset(vid);
        const double ofDc = p.flags.oToF ? Syn27Vcf::kOfDcAvg50Volts : Syn27Vcf::kVIc9bPlusVolts;
        const auto rest = Syn27Vcf::solveCutoffCv(
            kKcvA4, p.cv.cof, p.flags.kf1, p.flags.kf2, p.cv.fe, 0.0,
            Syn27Vcf::kDefaultVr4Pos, Syn27Vcf::kDefaultVr3Pos, 0.0, ofDc);
        const auto peak = Syn27Vcf::solveCutoffCv(
            kKcvA4, p.cv.cof, p.flags.kf1, p.flags.kf2, p.cv.fe, 7.985,
            Syn27Vcf::kDefaultVr4Pos, Syn27Vcf::kDefaultVr3Pos, 0.0, ofDc);
        REQUIRE(rest.iTailAmps > 1.0e-6);
        REQUIRE(peak.iTailAmps >= rest.iTailAmps);
        REQUIRE(std::abs(rest.vIc9a) < 12.0);
        REQUIRE(std::abs(rest.vCp2) < 12.5);
        REQUIRE(std::abs(peak.vCp2) < 12.5);
    }

    // Spot-check exact report numbers against verified Python & SPICE (.op) targets (captured at Vr.3 = 0.650)
    {
        constexpr double kSpiceRefVr3Pos = 0.650;

        const auto& trb = syn28Preset(VoiceId::Trombone);
        const auto trb0 = Syn27Vcf::solveCutoffCv(
            kKcvA4, trb.cv.cof, trb.flags.kf1, trb.flags.kf2, trb.cv.fe, 0.0,
            Syn27Vcf::kDefaultVr4Pos, kSpiceRefVr3Pos);
        const auto trb1 = Syn27Vcf::solveCutoffCv(
            kKcvA4, trb.cv.cof, trb.flags.kf1, trb.flags.kf2, trb.cv.fe, 7.985,
            Syn27Vcf::kDefaultVr4Pos, kSpiceRefVr3Pos);
        REQUIRE(std::abs(trb0.fc1PoleHz - 189.3) / 189.3 < 0.02);
        REQUIRE(std::abs(trb1.fc1PoleHz - 5808.4) / 5808.4 < 0.02);

        const auto& obo = syn28Preset(VoiceId::Oboe);
        const auto obo0 = Syn27Vcf::solveCutoffCv(
            kKcvA4, obo.cv.cof, obo.flags.kf1, obo.flags.kf2, obo.cv.fe, 0.0,
            Syn27Vcf::kDefaultVr4Pos, kSpiceRefVr3Pos);
        REQUIRE(std::abs(obo0.fc1PoleHz - 1401.0) / 1401.0 < 0.02);

        const auto& sy2 = syn28Preset(VoiceId::SyntheSound2);
        const auto sy20 = Syn27Vcf::solveCutoffCv(
            kKcvA4, sy2.cv.cof, sy2.flags.kf1, sy2.flags.kf2, sy2.cv.fe, 0.0,
            Syn27Vcf::kDefaultVr4Pos, kSpiceRefVr3Pos);
        REQUIRE(std::abs(sy20.fc1PoleHz - 139.5) / 139.5 < 0.02);

        // O-F active (Q29 ON, 50% duty CP3): check STR & BSN against report
        const auto& str = syn28Preset(VoiceId::Sitar);
        const auto str0 = Syn27Vcf::solveCutoffCv(
            kKcvA4, str.cv.cof, str.flags.kf1, str.flags.kf2, str.cv.fe, 0.0,
            Syn27Vcf::kDefaultVr4Pos, kSpiceRefVr3Pos, 0.0, Syn27Vcf::kOfDcAvg50Volts);
        const auto str1 = Syn27Vcf::solveCutoffCv(
            kKcvA4, str.cv.cof, str.flags.kf1, str.flags.kf2, str.cv.fe, 7.985,
            Syn27Vcf::kDefaultVr4Pos, kSpiceRefVr3Pos, 0.0, Syn27Vcf::kOfDcAvg50Volts);
        REQUIRE(std::abs(str0.fc1PoleHz - 177.8) / 177.8 < 0.02);
        REQUIRE(std::abs(str1.fc1PoleHz - 10847.5) / 10847.5 < 0.02);

        const auto& bsn = syn28Preset(VoiceId::Bassoon);
        const auto bsn0 = Syn27Vcf::solveCutoffCv(
            kKcvA4, bsn.cv.cof, bsn.flags.kf1, bsn.flags.kf2, bsn.cv.fe, 0.0,
            Syn27Vcf::kDefaultVr4Pos, kSpiceRefVr3Pos, 0.0, Syn27Vcf::kOfDcAvg50Volts);
        REQUIRE(std::abs(bsn0.fc1PoleHz - 381.1) / 381.1 < 0.02);

        // Calibrated factory Vr.3 default (0.790) aligns Whistle VCF cutoff 1:1 with fVCO at Solo C4 (MIDI 60)
        const auto& whs = syn28Preset(VoiceId::Whistle);
        const double kKcvC4 = Syn27Vcf::kcvPhysicalFromMidi(60.0);
        const auto whsC4 = Syn27Vcf::solveCutoffCv(
            kKcvC4, whs.cv.cof, whs.flags.kf1, whs.flags.kf2, whs.cv.fe, 0.0,
            Syn27Vcf::kDefaultVr4Pos, Syn27Vcf::kDefaultVr3Pos);
        REQUIRE(std::abs(whsC4.fc1PoleHz - 1046.5) / 1046.5 < 0.02);
    }

    // 3. Active-low KF1/KF2 octave tracking rates (0%, 33%, 67%, 100%)
    struct KfExpectation
    {
        VoiceId id;
        double ratio;
    };
    constexpr std::array<KfExpectation, 4> kKfChecks = {{
        {VoiceId::Voice, 1.000},
        {VoiceId::Clarinet, 1.160},
        {VoiceId::Horn, 1.344},
        {VoiceId::Flute, 1.561},
    }};
    for (const auto& chk : kKfChecks)
    {
        const auto& p = syn28Preset(chk.id);
        const auto r48 = Syn27Vcf::solveCutoffCv(
            Syn27Vcf::kcvPhysicalFromMidi(48.0), p.cv.cof, p.flags.kf1, p.flags.kf2, p.cv.fe, 0.0);
        const auto r60 = Syn27Vcf::solveCutoffCv(
            Syn27Vcf::kcvPhysicalFromMidi(60.0), p.cv.cof, p.flags.kf1, p.flags.kf2, p.cv.fe, 0.0);
        const double ratio = r60.fc1PoleHz / r48.fc1PoleHz;
        REQUIRE(std::abs(ratio - chk.ratio) < 0.01);
    }

    // 4. WOW (+S+), BLI, and GROWL (+/-2.5 V) cutoff sweeps
    const auto& trb = syn28Preset(VoiceId::Trombone);
    const auto base = Syn27Vcf::solveCutoffCv(kKcvA4, trb.cv.cof, trb.flags.kf1, trb.flags.kf2, trb.cv.fe, 0.0,
        Syn27Vcf::kDefaultVr4Pos, Syn27Vcf::kDefaultVr3Pos, 0.0, Syn27Vcf::kVIc9bPlusVolts, false, 0.0, 0.5);
    const auto bliHi = Syn27Vcf::solveCutoffCv(kKcvA4, trb.cv.cof, trb.flags.kf1, trb.flags.kf2, trb.cv.fe, 0.0,
        Syn27Vcf::kDefaultVr4Pos, Syn27Vcf::kDefaultVr3Pos, 0.0, Syn27Vcf::kVIc9bPlusVolts, false, 0.0, 1.0);
    const auto wowLo = Syn27Vcf::solveCutoffCv(kKcvA4, trb.cv.cof, trb.flags.kf1, trb.flags.kf2, trb.cv.fe, 0.0,
        Syn27Vcf::kDefaultVr4Pos, Syn27Vcf::kDefaultVr3Pos, 0.0, Syn27Vcf::kVIc9bPlusVolts, true, 0.0, 0.5);
    const auto wowHi = Syn27Vcf::solveCutoffCv(kKcvA4, trb.cv.cof, trb.flags.kf1, trb.flags.kf2, trb.cv.fe, 0.0,
        Syn27Vcf::kDefaultVr4Pos, Syn27Vcf::kDefaultVr3Pos, 0.0, Syn27Vcf::kVIc9bPlusVolts, true, 9.0, 0.5);
    REQUIRE(bliHi.fc1PoleHz > base.fc1PoleHz * 1.15);
    REQUIRE(wowHi.fc1PoleHz > base.fc1PoleHz * 1.30);
    REQUIRE(wowHi.fc1PoleHz > wowLo.fc1PoleHz * 1.60);

    const auto gwlLo = Syn27Vcf::solveCutoffCv(kKcvA4, trb.cv.cof, trb.flags.kf1, trb.flags.kf2, trb.cv.fe, 0.0,
        Syn27Vcf::kDefaultVr4Pos, Syn27Vcf::kDefaultVr3Pos, -2.5);
    const auto gwlHi = Syn27Vcf::solveCutoffCv(kKcvA4, trb.cv.cof, trb.flags.kf1, trb.flags.kf2, trb.cv.fe, 0.0,
        Syn27Vcf::kDefaultVr4Pos, Syn27Vcf::kDefaultVr3Pos, +2.5);
    REQUIRE(std::abs((gwlHi.fc1PoleHz / gwlLo.fc1PoleHz) - 1.51) < 0.03);
}

TEST_CASE("SYN-27 VCF PEAK VCA resonance curve and -24 dB/oct ladder AC sweep parity", "[dsp][syn27]")
{
    Syn27Vcf vcf;
    vcf.prepare(96000.0);

    // 1. -3 dB corner vs verified libngspice .ac table at 100/200/600/1500 uA
    struct AcCheck
    {
        double iTailUa;
        double spiceF3DbHz;
    };
    constexpr std::array<AcCheck, 4> kAcChecks = {{
        {100.0, 319.45},
        {200.0, 637.49},
        {600.0, 1903.65},
        {1500.0, 4673.92},
    }};
    for (const auto& c : kAcChecks)
    {
        const double fc1p = Syn27Vcf::ladderFc1PoleHz(c.iTailUa * 1.0e-6);
        const double f3 = findMinus3dBFreq(vcf, fc1p, 0.0);
        const double errPct = 100.0 * std::abs(f3 - c.spiceF3DbHz) / c.spiceF3DbHz;
        REQUIRE(errPct < 2.0);
    }

    // 2. PEAK VCA resonance curve at 48 kHz (200 uA -> fc_1p = 1463.94 Hz) matching SPICE
    vcf.prepare(48000.0);
    const double fc200 = Syn27Vcf::ladderFc1PoleHz(200.0e-6);
    struct PeakCheck
    {
        double peaVolts;
        double spicePeakDb;
    };
    constexpr std::array<PeakCheck, 5> kPeakChecks = {{
        {8.810, 0.19},
        {7.540, 0.16},
        {6.270, 4.84},
        {5.500, 9.60},
        {4.545, 18.40},
    }};
    for (const auto& pk : kPeakChecks)
    {
        const double k = Syn27Vcf::peakFeedbackK(pk.peaVolts);
        const double dcRef = vcf.frequencyResponseLinear(fc200, k, 5.0);
        double maxDb = -120.0;
        for (int b = 0; b <= 200; ++b)
        {
            const double f = 50.0 * std::pow(10000.0 / 50.0, static_cast<double>(b) / 200.0);
            const double db = 20.0 * std::log10(std::max(1.0e-12, vcf.frequencyResponseLinear(fc200, k, f) / dcRef));
            maxDb = std::max(maxDb, db);
        }
        REQUIRE(std::abs(maxDb - pk.spicePeakDb) < 0.7);
    }

    // 3. Time-domain TPT ladder sine check: -24 dB/oct rolloff & high-Q stability
    vcf.prepare(48000.0);
    vcf.reset();
    auto measureGainDb = [&](double freqHz, double kFb) {
        vcf.reset();
        const std::size_t nTot = 12000;
        const std::size_t nSkip = 4000;
        std::vector<double> buf(nTot, 0.0);
        for (std::size_t i = 0; i < nTot; ++i)
        {
            const double x = 0.02 * std::sin(2.0 * std::numbers::pi * freqHz * static_cast<double>(i) / 48000.0);
            buf[i] = vcf.processLadderSample(x, fc200, kFb, 0.35);
            REQUIRE(std::isfinite(buf[i]));
        }
        const double magOut = goertzelMagnitude(buf, 48000.0, freqHz, nSkip);
        return 20.0 * std::log10(std::max(1.0e-12, magOut / 0.02));
    };

    const double gPass = measureGainDb(80.0, 0.0);
    // Asymptotic -24 dB/oct check well above corner at 4*fc .. 8*fc with fc = 500 Hz
    vcf.reset();
    auto measureAtFc = [&](double fcHz, double freqHz, double kFb) {
        vcf.reset();
        const std::size_t nTot = 12000;
        const std::size_t nSkip = 4000;
        std::vector<double> buf(nTot, 0.0);
        for (std::size_t i = 0; i < nTot; ++i)
        {
            const double x = 0.02 * std::sin(2.0 * std::numbers::pi * freqHz * static_cast<double>(i) / 48000.0);
            buf[i] = vcf.processLadderSample(x, fcHz, kFb, 0.35);
            REQUIRE(std::isfinite(buf[i]));
        }
        const double magOut = goertzelMagnitude(buf, 48000.0, freqHz, nSkip);
        return 20.0 * std::log10(std::max(1.0e-12, magOut / 0.02));
    };
    const double gOct1 = measureAtFc(500.0, 2000.0, 0.0);
    const double gOct2 = measureAtFc(500.0, 4000.0, 0.0);
    REQUIRE(std::abs(gPass) < 0.2);
    REQUIRE(std::abs((gOct2 - gOct1) - (-23.2)) < 1.5);
    const double kHiQ = Syn27Vcf::peakFeedbackK(4.545);
    const double gHiQ = measureGainDb(1394.0, kHiQ) - measureGainDb(40.0, kHiQ);
    REQUIRE(gHiQ > 15.0);

    // 4. High-cutoff stability guard (10 / 14.68 / 20 kHz @ k = 3.288 must decay cleanly with zero self-oscillation)
    for (double fcHi : {10000.0, 14680.0, 20000.0})
    {
        vcf.reset();
        double maxTail = 0.0;
        for (int i = 0; i < 4800; ++i)
        {
            const double y = vcf.processLadderSample(i == 0 ? 0.35 : 0.0, fcHi, 3.288, 0.35);
            REQUIRE(std::isfinite(y));
            if (i >= 4000)
                maxTail = std::max(maxTail, std::abs(y));
        }
        REQUIRE(maxTail < 1.0e-4);
    }
}

TEST_CASE("SYN-27 VCF O-F FM LPF, reset determinism, and 44.1/48/96 kHz parity", "[dsp][syn27]")
{
    // 1. O-F FM LPF time constants: Q19 OFF (tau = 68.75 us) and Q19 ON (tau = 54.55 us)
    {
        Syn27Vcf vcf;
        vcf.prepare(96000.0);
        vcf.reset();
        const auto& str = syn28Preset(VoiceId::Sitar);
        double t63Hi = 0.0;
        const double targetHi = Syn27Vcf::kVIc9bPlusVolts
            + 0.63212 * (Syn27Vcf::kOfTargetOffVolts - Syn27Vcf::kVIc9bPlusVolts);
        double endHi = 0.0;
        for (int i = 0; i < 200; ++i)
        {
            const auto out = vcf.processSample(
                0.0,
                Syn27Vcf::kcvPhysicalFromMidi(69.0),
                str.cv.cof, str.flags.kf1, str.flags.kf2, str.cv.fe, 0.0, str.cv.pea,
                0.0, true, +1.0);
            if (t63Hi == 0.0 && out.ofLpfVolts >= targetHi)
                t63Hi = (static_cast<double>(i) + 1.0) / 96000.0;
            endHi = out.ofLpfVolts;
        }
        REQUIRE(t63Hi >= 55.0e-6);
        REQUIRE(t63Hi <= 85.0e-6);

        double t63Lo = 0.0;
        const double targetLo = endHi
            + 0.63212 * (Syn27Vcf::kOfTargetOnVolts - endHi);
        for (int i = 0; i < 200; ++i)
        {
            const auto out = vcf.processSample(
                0.0,
                Syn27Vcf::kcvPhysicalFromMidi(69.0),
                str.cv.cof, str.flags.kf1, str.flags.kf2, str.cv.fe, 0.0, str.cv.pea,
                0.0, true, -1.0);
            if (t63Lo == 0.0 && out.ofLpfVolts <= targetLo)
                t63Lo = (static_cast<double>(i) + 1.0) / 96000.0;
        }
        REQUIRE(t63Lo >= 45.0e-6);
        REQUIRE(t63Lo <= 68.0e-6);
    }

    // 2. Multi-sample-rate parity (44.1 / 48 / 96 kHz) & reset determinism
    auto renderHornRms = [](double sr, std::vector<double>* firstOut = nullptr) {
        Syn27Vco vco;
        Syn26EnvelopeGenerator vcfEg(EnvelopeChannel::Vcf);
        Syn27Vcf vcf;
        vco.prepare(sr);
        vcfEg.prepare(sr);
        vcf.prepare(sr);
        vco.reset();
        vcfEg.reset();
        vcf.reset();

        const auto& hrn = syn28Preset(VoiceId::Horn);
        const double kcvSyn26 = -1.875 * (69.0 - 36.0) / 12.0;
        const double kcvPhys = Syn27Vcf::kcvSyn26ToPhysicalVolts(kcvSyn26);
        const std::size_t n = static_cast<std::size_t>(std::llround(0.25 * sr));
        double sqSum = 0.0;
        if (firstOut)
            firstOut->clear();
        for (std::size_t i = 0; i < n; ++i)
        {
            const bool gate = i < (n * 4u) / 5u;
            const double feo = vcfEg.processSample(hrn.cv.fa, hrn.cv.fs, hrn.cv.fd, gate, false, hrn.flags.ps);
            const auto v = vco.processSample(
                kcvSyn26, hrn.flags.foot32, hrn.flags.foot16, hrn.flags.foot4,
                hrn.flags.sqr, hrn.flags.oToF, hrn.cv.wth);
            const auto f = vcf.processSample(
                v.audioOut, kcvPhys, hrn.cv.cof, hrn.flags.kf1, hrn.flags.kf2,
                hrn.cv.fe, feo, hrn.cv.pea);
            REQUIRE(std::isfinite(f.audioOut));
            sqSum += f.audioOut * f.audioOut;
            if (firstOut && i < 200u)
                firstOut->push_back(f.audioOut);
        }
        return std::sqrt(sqSum / static_cast<double>(n));
    };

    std::vector<double> runA;
    std::vector<double> runB;
    const double rms441 = renderHornRms(44100.0);
    const double rms480a = renderHornRms(48000.0, &runA);
    const double rms480b = renderHornRms(48000.0, &runB);
    const double rms960 = renderHornRms(96000.0);

    REQUIRE(runA == runB);
    REQUIRE(std::abs(rms480b - rms480a) < 1.0e-12);
    REQUIRE(std::abs(20.0 * std::log10(rms441 / rms480a)) < 1.0);
    REQUIRE(std::abs(20.0 * std::log10(rms960 / rms480a)) < 1.0);
}
