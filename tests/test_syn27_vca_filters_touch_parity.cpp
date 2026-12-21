#include "dsp/Syn26ControlLogic.hpp"
#include "dsp/Syn26EnvelopeGenerator.hpp"
#include "dsp/Syn27Modulators.hpp"
#include "dsp/Syn27VcaFiltersTouch.hpp"
#include "dsp/Syn27Vcf.hpp"
#include "dsp/Syn27Vco.hpp"
#include "dsp/Syn28PresetMatrix.hpp"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

using namespace dx900::synth::dsp;

namespace
{

double goertzelMag(const std::vector<double>& x, double fs, double freqHz, std::size_t startIdx)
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

} // namespace

TEST_CASE("SYN-27 VCA Q1/Q9/Q33 16-voice LEV parity, zero bleed at AEO=0, and soft clipping", "[dsp][syn27]")
{
    Syn27Vca vca;
    vca.prepare(48000.0);
    vca.reset();

    // 1. AEO = 0 V and 1 V must yield exact zero tail current and zero bleed (via 5.6M -> -15V)
    for (double aeoOff : {0.0, 1.0})
    {
        const auto sol = Syn27Vca::solveControl(aeoOff, -0.440);
        REQUIRE(sol.iTailAmps == 0.0);
        REQUIRE(sol.linearGain == 0.0);
        for (int i = 0; i < 64; ++i)
            REQUIRE(vca.processSample(1.0, aeoOff, -0.440) == 0.0);
    }

    // 2. AEO sweep parity against libngspice (LEV = -0.440 V)
    struct VcaAeoCheck
    {
        double aeo;
        double spiceTailUa;
        double spiceGain;
    };
    constexpr std::array<VcaAeoCheck, 4> kAeoChecks = {{
        {2.500, 3.39, 0.2263},
        {4.000, 10.42, 0.6959},
        {5.500, 17.52, 1.1684},
        {7.985, 29.30, 1.9504},
    }};
    for (const auto& c : kAeoChecks)
    {
        const auto sol = Syn27Vca::solveControl(c.aeo, -0.440);
        REQUIRE(std::abs(sol.iTailAmps * 1.0e6 - c.spiceTailUa) / c.spiceTailUa < 0.015);
        REQUIRE(std::abs(sol.linearGain - c.spiceGain) / c.spiceGain < 0.015);
    }

    // 3. All 16 voices LEV scaling parity (AEO = 7.985 V) & sample linearity
    for (std::size_t idx = 0; idx < kNumVoices; ++idx)
    {
        const auto& p = syn28Preset(static_cast<VoiceId>(idx));
        const auto sol = Syn27Vca::solveControl(7.985, p.cv.lev);
        REQUIRE(sol.iTailAmps > 10.0e-6);
        REQUIRE(sol.linearGain > 0.8);
        REQUIRE(sol.linearGain < 6.0);
    }
    REQUIRE(std::abs(Syn27Vca::solveControl(7.985, syn28Preset(VoiceId::Trombone).cv.lev).linearGain - 1.4541) < 0.02);
    REQUIRE(std::abs(Syn27Vca::solveControl(7.985, syn28Preset(VoiceId::SyntheSound1).cv.lev).linearGain - 3.4798) < 0.03);
    REQUIRE(std::abs(Syn27Vca::solveControl(7.985, syn28Preset(VoiceId::ElectricGuitar).cv.lev).linearGain - 1.0845) < 0.02);

    // 4. Process sample small-signal parity & tanh soft-saturation on strong drive
    vca.reset();
    constexpr double kLevHrn = -0.440;
    const std::size_t n = 4096;
    std::vector<double> out(n, 0.0);
    for (std::size_t i = 0; i < n; ++i)
    {
        const double x = 0.05 * std::sin(2.0 * std::numbers::pi * 1000.0 * static_cast<double>(i) / 48000.0);
        out[i] = vca.processSample(x, 7.985, kLevHrn);
        REQUIRE(std::isfinite(out[i]));
    }
    const double gMeas = goertzelMag(out, 48000.0, 1000.0, 2048) / 0.05;
    REQUIRE(std::abs(gMeas - 1.9504) < 0.03);

    // High drive soft-clips cleanly instead of blowing up
    const double yClip = vca.processSample(10.0, 7.985, kLevHrn);
    REQUIRE(std::isfinite(yClip));
    REQUIRE(yClip < 13.0);
}

TEST_CASE("SYN-27 HPF 4-mode -3 dB cutoffs and 3-band Voice Filter formants + VCE bridge AC parity", "[dsp][syn27]")
{
    // 1. HPF 4 modes against libngspice .ac cutoffs
    struct HpfMode
    {
        bool hp1;
        bool hp2;
        double spiceF3DbHz;
    };
    constexpr std::array<HpfMode, 4> kHpfModes = {{
        {false, false, 22.10},
        {false, true, 1802.99},
        {true, false, 4800.99},
        {true, true, 6552.97},
    }};
    for (double sr : {48000.0, 96000.0})
    {
        Syn27Hpf hpf;
        hpf.prepare(sr);
        for (const auto& m : kHpfModes)
        {
            const double fc = Syn27Hpf::cutoffHz(m.hp1, m.hp2);
            REQUIRE(std::abs(fc - m.spiceF3DbHz) / m.spiceF3DbHz < 0.015);

            hpf.reset();
            const std::size_t nTot = static_cast<std::size_t>(std::llround(0.35 * sr));
            const std::size_t nSkip = nTot / 2u;
            std::vector<double> buf(nTot, 0.0);
            for (std::size_t i = 0; i < nTot; ++i)
            {
                const double x = std::sin(2.0 * std::numbers::pi * fc * static_cast<double>(i) / sr);
                buf[i] = hpf.processSample(x, m.hp1, m.hp2);
            }
            const double gDb = 20.0 * std::log10(std::max(1.0e-12, goertzelMag(buf, sr, fc, nSkip)));
            REQUIRE(std::abs(gDb - (-3.0103)) < 0.25);
        }
    }

    // 2. Direct & 3-Band Voice Filter formants across 44.1 / 48 / 96 kHz vs libngspice .ac
    for (double sr : {44100.0, 48000.0, 96000.0})
    {
        Syn27VoiceFilterAndOutput outBlock;
        outBlock.prepare(sr);

        auto measureGainDb = [&](bool vceActive, double freqHz) {
            outBlock.reset();
            const std::size_t nTot = static_cast<std::size_t>(std::llround(0.15 * sr));
            const std::size_t nSkip = nTot / 2u;
            std::vector<double> buf(nTot, 0.0);
            for (std::size_t i = 0; i < nTot; ++i)
            {
                const double x = std::sin(2.0 * std::numbers::pi * freqHz * static_cast<double>(i) / sr);
                buf[i] = outBlock.processSample(x, vceActive, 1.0);
                REQUIRE(std::isfinite(buf[i]));
            }
            return 20.0 * std::log10(std::max(1.0e-12, goertzelMag(buf, sr, freqHz, nSkip)));
        };

        // Direct mode (Q25): -13.63 dB passband at 500 Hz, -3 dB LPF at ~16.5 kHz
        const double gDir500 = measureGainDb(false, 500.0);
        const double gDir165k = measureGainDb(false, 16518.0);
        REQUIRE(std::abs(gDir500 - (-13.63)) < 0.15);
        REQUIRE(std::abs((gDir165k - gDir500) - (-3.01)) < 0.60);

        // Voice Filter (Q26): F1=707.2 (-0.88 dB), F2=1173.8 (-0.94 dB), F3=2842.6 (-5.99 dB)
        const double gF1 = measureGainDb(true, 707.2);
        const double gF2 = measureGainDb(true, 1173.8);
        const double gF3 = measureGainDb(true, 2842.6);
        const double gDip1 = measureGainDb(true, 930.0);
        const double gDip2 = measureGainDb(true, 1900.0);
        REQUIRE(std::abs(gF1 - (-0.88)) < 0.45);
        REQUIRE(std::abs(gF2 - (-0.94)) < 0.45);
        REQUIRE(std::abs(gF3 - (-5.99)) < 0.45);
        REQUIRE(gDip1 < gF1 - 8.0);
        REQUIRE(gDip2 < gF3 - 8.0);
    }
}

TEST_CASE("SYN-27 Touch Sensor symmetry, SW-32 controls, and full E2E chain parity across 44.1/48/96 kHz", "[dsp][syn27]")
{
    // 1. Touch Sensor S-/S+ complementary outputs & SW-32 BRILLIANCE / VOLUME
    for (double press : {0.0, 0.25, 0.5, 0.85, 1.0})
    {
        const auto ts = Syn27TouchSensor::computeOutputs(press, 0.6);
        REQUIRE(ts.sMinusVolts <= 0.0);
        REQUIRE(ts.sPlusVolts >= 0.0);
        REQUIRE(std::abs(ts.sMinusVolts + ts.sPlusVolts) < 1.0e-12);
        REQUIRE(ts.sPlusVolts <= 10.0);
    }
    REQUIRE(Syn27TouchSensor::sw32BrillianceVolts(0.0) == -15.0);
    REQUIRE(Syn27TouchSensor::sw32BrillianceVolts(0.5) == 0.0);
    REQUIRE(Syn27TouchSensor::sw32BrillianceVolts(1.0) == 15.0);
    REQUIRE(Syn27VoiceFilterAndOutput::volumePotGain(0.0) == 0.0);
    REQUIRE(Syn27VoiceFilterAndOutput::volumePotGain(0.5) > 0.50);
    REQUIRE(Syn27VoiceFilterAndOutput::volumePotGain(0.5) < 0.60);
    REQUIRE(std::abs(Syn27VoiceFilterAndOutput::volumePotGain(1.0) - 1.0) < 1.0e-12);

    // 2. Full end-to-end SYN-28 -> SYN-26 -> SYN-27 signal chain invariance & reset determinism
    auto renderFullVoiceRms = [](VoiceId vid, double sr, std::vector<double>* firstOut = nullptr) {
        Syn26ControlLogic ctrl;
        Syn26EnvelopeGenerator vcfEg(EnvelopeChannel::Vcf);
        Syn26EnvelopeGenerator vcaEg(EnvelopeChannel::Vca);
        Syn27Modulators mods;
        Syn27Vco vco;
        Syn27Vcf vcf;
        Syn27Vca vca;
        Syn27Hpf hpf;
        Syn27VoiceFilterAndOutput outBlock;

        ctrl.prepare(sr);
        vcfEg.prepare(sr);
        vcaEg.prepare(sr);
        mods.prepare(sr);
        vco.prepare(sr);
        vcf.prepare(sr);
        vca.prepare(sr);
        hpf.prepare(sr);
        outBlock.prepare(sr);

        ctrl.reset();
        vcfEg.reset();
        vcaEg.reset();
        mods.reset();
        vco.reset();
        vcf.reset();
        vca.reset();
        hpf.reset();
        outBlock.reset();

        const auto& p = syn28Preset(vid);
        SingleKeyboardInput in{};
        SynthPanelState panel{};
        panel.voice = vid;
        const std::size_t n = static_cast<std::size_t>(std::llround(0.30 * sr));
        if (firstOut)
            firstOut->clear();

        double sqSum = 0.0;
        for (std::size_t i = 0; i < n; ++i)
        {
            in.heldKeys[64] = (i < (n * 4u) / 5u) ? 1u : 0u;
            const auto ts = Syn27TouchSensor::computeOutputs(0.35, 0.5);
            const auto c = ctrl.processSample(in, panel, p.flags);
            const double feo = vcfEg.processSample(p.cv.fa, p.cv.fs, p.cv.fd, c.gateHigh, c.retriggerPulse, c.sustainActive);
            const double aeo = vcaEg.processSample(p.cv.aa, p.cv.as, p.cv.ad, c.gateHigh, c.retriggerPulse, c.sustainActive);
            const auto m = mods.processSample(p.cv.lf, p.cv.vbd, c.gateHigh, false, false, ts.sMinusVolts);
            const auto v = vco.processSample(
                c.kcvVolts, p.flags.foot32, p.flags.foot16, p.flags.foot4,
                p.flags.sqr, p.flags.oToF, p.cv.wth, 0.0, c.autoBendVolts, 0.0, m.vibratoVolts);
            const auto f = vcf.processSample(
                0.35 * v.audioOut, Syn27Vcf::kcvSyn26ToPhysicalVolts(c.kcvVolts),
                p.cv.cof, p.flags.kf1, p.flags.kf2, p.cv.fe, feo, p.cv.pea,
                m.growlVolts, p.flags.oToF, p.flags.oToF ? v.pulseOut : 0.0);
            const double yVca = vca.processSample(f.audioOut, aeo, p.cv.lev);
            const double yHpf = hpf.processSample(yVca, p.flags.hp1, p.flags.hp2);
            const double yOut = outBlock.processSample(yHpf, p.flags.vce, 1.0);
            REQUIRE(std::isfinite(yOut));
            sqSum += yOut * yOut;
            if (firstOut && i < 200u)
                firstOut->push_back(yOut);
        }
        return std::sqrt(sqSum / static_cast<double>(n));
    };

    std::vector<double> runA;
    std::vector<double> runB;
    const double rmsVce441 = renderFullVoiceRms(VoiceId::Voice, 44100.0);
    const double rmsVce480 = renderFullVoiceRms(VoiceId::Voice, 48000.0, &runA);
    (void)renderFullVoiceRms(VoiceId::Voice, 48000.0, &runB);
    const double rmsVce960 = renderFullVoiceRms(VoiceId::Voice, 96000.0);
    REQUIRE(runA == runB);
    REQUIRE(std::abs(20.0 * std::log10(rmsVce441 / rmsVce480)) < 1.0);
    REQUIRE(std::abs(20.0 * std::log10(rmsVce960 / rmsVce480)) < 1.0);

    const double rmsTrb441 = renderFullVoiceRms(VoiceId::Trombone, 44100.0);
    const double rmsTrb480 = renderFullVoiceRms(VoiceId::Trombone, 48000.0);
    const double rmsTrb960 = renderFullVoiceRms(VoiceId::Trombone, 96000.0);
    REQUIRE(std::abs(20.0 * std::log10(rmsTrb441 / rmsTrb480)) < 1.0);
    REQUIRE(std::abs(20.0 * std::log10(rmsTrb960 / rmsTrb480)) < 1.0);
}
