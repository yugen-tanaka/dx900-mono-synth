#include "dsp/Syn28PresetMatrix.hpp"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cmath>
#include <cstddef>

using namespace dx900::synth::dsp;

TEST_CASE("SYN-28 diode logic flags match verified 16-preset matrix", "[dsp][syn28]")
{
    int hp2Count = 0;
    int hp1Count = 0;
    int psCount = 0;
    int abCount = 0;
    int oToFCount = 0;
    int vceCount = 0;

    for (std::size_t i = 0; i < kNumVoices; ++i)
    {
        const auto v = static_cast<VoiceId>(i);
        const auto& preset = syn28Preset(v);
        REQUIRE(preset.id == v);

        if (preset.flags.hp2) ++hp2Count;
        if (preset.flags.hp1) ++hp1Count;
        if (preset.flags.ps)  ++psCount;
        if (preset.flags.ab)  ++abCount;
        if (preset.flags.oToF) ++oToFCount;
        if (preset.flags.vce) ++vceCount;
    }

    REQUIRE(hp2Count == 1);
    REQUIRE(syn28Preset(VoiceId::Trumpet).flags.hp2);

    REQUIRE(hp1Count == 1);
    REQUIRE(syn28Preset(VoiceId::Oboe).flags.hp1);

    REQUIRE(psCount == 2);
    REQUIRE(syn28Preset(VoiceId::Sitar).flags.ps);
    REQUIRE(syn28Preset(VoiceId::SyntheSound2).flags.ps);

    REQUIRE(abCount == 2);
    REQUIRE(syn28Preset(VoiceId::Whistle).flags.ab);
    REQUIRE(syn28Preset(VoiceId::Voice).flags.ab);

    REQUIRE(oToFCount == 2);
    REQUIRE(syn28Preset(VoiceId::Bassoon).flags.oToF);
    REQUIRE(syn28Preset(VoiceId::Sitar).flags.oToF);

    REQUIRE(vceCount == 1);
    REQUIRE(syn28Preset(VoiceId::Voice).flags.vce);

    // Verify Piccolo has 4F and Flute has 16F + 32F
    REQUIRE(syn28Preset(VoiceId::Piccolo).flags.foot4);
    REQUIRE_FALSE(syn28Preset(VoiceId::Piccolo).flags.ps);
    REQUIRE(syn28Preset(VoiceId::Flute).flags.foot32);
    REQUIRE(syn28Preset(VoiceId::Flute).flags.foot16);
}

TEST_CASE("SYN-28 C++20 KCL/Shockley solver matches libngspice across all 16 voices x 13 stages", "[dsp][syn28]")
{
    double maxErrVolts = 0.0;

    for (std::size_t i = 0; i < kNumVoices; ++i)
    {
        const auto v = static_cast<VoiceId>(i);
        const auto& p = syn28Preset(v);
        const double vc = p.colActiveVolts;

        const std::array<double, kSyn28NumStages> rMat = {
            p.resistorsOhm.lf, p.resistorsOhm.wth, p.resistorsOhm.vbd, p.resistorsOhm.cof,
            p.resistorsOhm.pea, p.resistorsOhm.fe, p.resistorsOhm.fa, p.resistorsOhm.fs,
            p.resistorsOhm.fd, p.resistorsOhm.aa, p.resistorsOhm.as, p.resistorsOhm.ad,
            p.resistorsOhm.lev
        };

        const std::array<double, kSyn28NumStages> spiceCv = {
            p.cv.lf, p.cv.wth, p.cv.vbd, p.cv.cof,
            p.cv.pea, p.cv.fe, p.cv.fa, p.cv.fs,
            p.cv.fd, p.cv.aa, p.cv.as, p.cv.ad,
            p.cv.lev
        };

        for (std::size_t s = 0; s < kSyn28NumStages; ++s)
        {
            const auto stage = static_cast<Syn28StageId>(s);
            const double cppCv = computeSyn28StageVoltage(stage, rMat[s], vc, 5000.0, false);
            REQUIRE(spiceCv[s] > -13.0);
            REQUIRE(spiceCv[s] < 13.0);
            const double err = std::abs(cppCv - spiceCv[s]);
            maxErrVolts = std::max(maxErrVolts, err);
            REQUIRE(err < 0.005);
        }

        const double cppWow = computeSyn28StageVoltage(
            Syn28StageId::PEA, p.resistorsOhm.pea, vc, 5000.0, true);
        const double wowErr = std::abs(cppWow - p.cv.peaWowOn);
        maxErrVolts = std::max(maxErrVolts, wowErr);
        REQUIRE(wowErr < 0.005);
    }

    REQUIRE(maxErrVolts < 0.001);
}

TEST_CASE("SYN-28 RC smoother matches analytical exponential across 44.1 / 48 / 96 kHz", "[dsp][syn28]")
{
    const std::array<double, 3> sampleRates = {44100.0, 48000.0, 96000.0};

    for (double sr : sampleRates)
    {
        Syn28ConverterSmoother smoother;
        smoother.prepare(sr);
        smoother.reset(VoiceId::Trombone, false);

        const auto& trb = syn28Preset(VoiceId::Trombone).cv;
        const auto& vln = syn28Preset(VoiceId::Violin).cv;
        const double tauVbd = syn28StageTimeConstantSeconds(Syn28StageId::VBD, vln.vbd);
        const double tauPea = syn28StageTimeConstantSeconds(Syn28StageId::PEA, vln.pea);
        REQUIRE(std::abs(tauVbd - 10000.0 * 56.0e-9) < 1e-12);
        REQUIRE(std::abs(tauPea - 10000.0 * 56.0e-9) < 1e-12);

        const std::size_t numSamples = static_cast<std::size_t>(std::llround(0.005 * sr));
        for (std::size_t n = 1; n <= numSamples; ++n)
        {
            const auto out = smoother.processSample(VoiceId::Violin, false);

            // LF and WTH have no feedback capacitors -> instantaneous transition
            REQUIRE(std::abs(out.lf - vln.lf) < 1e-12);
            REQUIRE(std::abs(out.wth - vln.wth) < 1e-12);

            const double t = static_cast<double>(n) / sr;
            const double expectedVbd = trb.vbd + (vln.vbd - trb.vbd) * (1.0 - std::exp(-t / tauVbd));
            const double normErrVbd = std::abs(out.vbd - expectedVbd) / std::abs(vln.vbd - trb.vbd);
            REQUIRE(normErrVbd < 1.0e-3);

            const double expectedPea = trb.pea + (vln.pea - trb.pea) * (1.0 - std::exp(-t / tauPea));
            const double normErrPea = std::abs(out.pea - expectedPea) / std::abs(vln.pea - trb.pea);
            REQUIRE(normErrPea < 1.0e-3);
        }

        // Verify WOW toggle transitions PEA smoothly toward peaWowOn (~+4.545 V)
        smoother.reset(VoiceId::Trombone, false);
        for (std::size_t n = 1; n <= numSamples; ++n)
        {
            const auto out = smoother.processSample(VoiceId::Trombone, true);
            const double t = static_cast<double>(n) / sr;
            const double expectedWow = trb.pea + (trb.peaWowOn - trb.pea) * (1.0 - std::exp(-t / tauPea));
            const double normErr = std::abs(out.pea - expectedWow) / std::abs(trb.peaWowOn - trb.pea);
            REQUIRE(normErr < 1.0e-3);
        }
    }
}
