#include "dsp/Syn26EnvelopeGenerator.hpp"
#include "dsp/Syn28PresetMatrix.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <vector>

using namespace dx900::synth::dsp;

namespace
{

double lerpAtTime(const std::vector<double>& y, double sampleRate, double tEndQuery)
{
    // Sample i stores state at end of interval (i + 1) / sampleRate
    const double exactIdx = tEndQuery * sampleRate - 1.0;
    if (exactIdx <= 0.0)
        return y.front();
    const auto idx0 = static_cast<std::size_t>(std::floor(exactIdx));
    if (idx0 + 1 >= y.size())
        return y.back();
    const double frac = exactIdx - static_cast<double>(idx0);
    return y[idx0] * (1.0 - frac) + y[idx0 + 1] * frac;
}

std::vector<double> runEnvelopeWaveform(
    EnvelopeChannel channel,
    double atkCv,
    double susCv,
    double decCv,
    double sampleRate,
    double keyOnMs,
    double keyOffMs,
    std::optional<double> repeatRetrigMs,
    bool sustainOn,
    double durationMs)
{
    Syn26EnvelopeGenerator eg(channel);
    eg.prepare(sampleRate);
    eg.reset();

    const auto nSamples = static_cast<std::size_t>(std::llround(durationMs * 1.0e-3 * sampleRate));
    std::vector<double> out(nSamples, 0.0);

    const double tOn = keyOnMs * 1.0e-3;
    const double tOff = keyOffMs * 1.0e-3;
    const long long retrigSample = repeatRetrigMs.has_value()
        ? std::llround((*repeatRetrigMs) * 1.0e-3 * sampleRate)
        : -1;

    for (std::size_t i = 0; i < nSamples; ++i)
    {
        const double ti = static_cast<double>(i) / sampleRate;
        const bool gate = (ti >= tOn) && (ti < tOff);
        const bool retrig = gate && (static_cast<long long>(i) == retrigSample);
        out[i] = eg.processSample(atkCv, susCv, decCv, gate, retrig, sustainOn);
        REQUIRE(std::isfinite(out[i]));
        REQUIRE(out[i] >= 0.0);
        REQUIRE(out[i] <= Syn26EnvelopeGenerator::kOpAmpSatVolts);
        REQUIRE(eg.valueNormalized() >= 0.0);
        REQUIRE(eg.valueNormalized() <= 1.0);
    }
    return out;
}

} // namespace

TEST_CASE("SYN-26 EG static mirror currents match SPICE and Python", "[dsp][syn26]")
{
    // Verified libngspice .op mirror currents (v_cap=2V for ATK, v_cap=6V / v_target=0V for DEC)
    const double iStr = Syn26EnvelopeGenerator::attackCurrentAmps(2.0, 10.18, 9.0903, 0.5);
    const double iTrb = Syn26EnvelopeGenerator::attackCurrentAmps(2.0, 10.18, 2.1173, 0.5);
    const double iHrn = Syn26EnvelopeGenerator::attackCurrentAmps(2.0, 10.18, -0.9661, 0.5);
    const double iSy1 = Syn26EnvelopeGenerator::attackCurrentAmps(2.0, 10.18, -2.0183, 0.5);
    const double iBsn = Syn26EnvelopeGenerator::attackCurrentAmps(2.0, 10.18, -2.6999, 0.5);

    REQUIRE(std::abs(iStr - 1.88435e-3) / 1.88435e-3 < 0.025);
    REQUIRE(std::abs(iTrb - 0.07565e-3) / 0.07565e-3 < 0.01);
    REQUIRE(std::abs(iHrn - 0.00574e-3) / 0.00574e-3 < 0.015);
    REQUIRE(std::abs(iSy1 - 0.00236e-3) / 0.00236e-3 < 0.015);
    REQUIRE(std::abs(iBsn - 0.00132e-3) / 0.00132e-3 < 0.015);

    const double iDecPic = Syn26EnvelopeGenerator::decayCurrentAmps(6.0, 0.0, 1.5968, 0.5);
    const double iDecWhs = Syn26EnvelopeGenerator::decayCurrentAmps(6.0, 0.0, -0.1896, 0.5);
    const double iDecTrb = Syn26EnvelopeGenerator::decayCurrentAmps(6.0, 0.0, -1.5744, 0.5);
    const double iDecStr = Syn26EnvelopeGenerator::decayCurrentAmps(6.0, 0.0, -3.2999, 0.5);

    REQUIRE(std::abs(iDecPic - 0.01295e-3) / 0.01295e-3 < 0.01);
    REQUIRE(std::abs(iDecWhs - 0.00383e-3) / 0.00383e-3 < 0.01);
    REQUIRE(std::abs(iDecTrb - 0.00149e-3) / 0.00149e-3 < 0.01);
    REQUIRE(std::abs(iDecStr - 0.00046e-3) / 0.00046e-3 < 0.02); // 5-decimal mA rounding in report table (true err 0.59%)

    // Fast-release asymmetry: VCA 33k (~3.03x faster) vs VCF 100k
    const double fVcf = Syn26EnvelopeGenerator::fastReleaseCurrentAmps(
        5.0, Syn26EnvelopeGenerator::kFastReleaseVcfOhms);
    const double fVca = Syn26EnvelopeGenerator::fastReleaseCurrentAmps(
        5.0, Syn26EnvelopeGenerator::kFastReleaseVcaOhms);
    REQUIRE(std::abs((fVca / fVcf) - (100.0 / 33.0)) / (100.0 / 33.0) < 0.03);
}

TEST_CASE("SYN-26 EG C++20 closed-loop parity against Python/SPICE at 48 kHz", "[dsp][syn26]")
{
    struct Checkpoint
    {
        double ms;
        double volts;
    };
    struct Case
    {
        EnvelopeChannel ch;
        VoiceId voice;
        bool sus;
        std::optional<double> retrigMs;
        double durMs;
        std::vector<Checkpoint> cps;
    };

    const std::vector<Case> cases = {
        {EnvelopeChannel::Vcf, VoiceId::Trombone, false, std::nullopt, 400.0,
         {{20.0, 3.4947256484166416}, {50.0, 7.938543345417371}, {150.0, 7.698944027094996}, {280.0, 3.1804176187808477}, {399.0, 0.2912323886950435}}},
        {EnvelopeChannel::Vca, VoiceId::Trombone, false, std::nullopt, 400.0,
         {{11.0, 6.559502742928074}, {20.0, 7.960237774884043}, {150.0, 7.617523392534051}, {275.0, 1.305460153479472}, {399.0, 0.18082689573521712}}},
        {EnvelopeChannel::Vca, VoiceId::Trombone, true, std::nullopt, 500.0,
         {{20.0, 7.960237774884043}, {150.0, 7.617523392534051}, {280.0, 7.152355273194594}, {499.0, 5.134003843759504}}},
        {EnvelopeChannel::Vcf, VoiceId::Horn, true, std::nullopt, 600.0,
         {{50.0, 1.2409610413238124}, {150.0, 3.638820840466914}, {260.0, 5.449563926272461}, {450.0, 4.917053561637811}, {599.0, 4.540781259542179}}},
        {EnvelopeChannel::Vca, VoiceId::Sitar, true, std::nullopt, 500.0,
         {{11.0, 6.473270782717594}, {15.0, 7.974221779247429}, {150.0, 7.553156669011028}, {350.0, 6.974791787305971}, {499.0, 6.576396405518279}}},
        {EnvelopeChannel::Vcf, VoiceId::Piccolo, false, std::nullopt, 400.0,
         {{20.0, 3.498284788012928}, {50.0, 7.9373432497574266}, {150.0, 6.22977770392875}, {280.0, 2.1110018255712024}, {399.0, 0.2661578551047048}}},
        {EnvelopeChannel::Vcf, VoiceId::SyntheSound1, false, std::nullopt, 700.0,
         {{50.0, 0.5306701604814487}, {150.0, 1.7184976097750757}, {260.0, 2.8262116883969948}, {310.0, 0.5847659712753744}, {699.0, 0.12569737304131395}}},
        {EnvelopeChannel::Vca, VoiceId::SyntheSound2, true, std::nullopt, 500.0,
         {{15.0, 7.969984899466001}, {100.0, 6.978928544473878}, {260.0, 5.473163624673298}, {499.0, 3.8687618722773656}}},
        {EnvelopeChannel::Vca, VoiceId::Piccolo, false, 140.0, 400.0,
         {{40.0, 7.9737836101910515}, {139.0, 7.096005563898274}, {150.0, 2.0913977803453654}, {175.0, 7.1789127355989395}, {280.0, 0.836021909939835}}},
    };

    for (const auto& c : cases)
    {
        const auto& cv = syn28Preset(c.voice).cv;
        const double atk = (c.ch == EnvelopeChannel::Vcf) ? cv.fa : cv.aa;
        const double sus = (c.ch == EnvelopeChannel::Vcf) ? cv.fs : cv.as;
        const double dec = (c.ch == EnvelopeChannel::Vcf) ? cv.fd : cv.ad;
        const auto y = runEnvelopeWaveform(
            c.ch, atk, sus, dec, 48000.0, 10.0, 260.0, c.retrigMs, c.sus, c.durMs);

        for (const auto& cp : c.cps)
        {
            const auto idx = static_cast<std::size_t>(std::llround(cp.ms * 48.0));
            REQUIRE(std::abs(y[idx] - cp.volts) < 1.0e-9);
        }
    }
}

TEST_CASE("SYN-26 EG sample-rate invariance across 44.1, 48, and 96 kHz", "[dsp][syn26]")
{
    // 1. Extreme fast 1.2 ms attack cliff: Sitar (STR) VCA
    const auto& strCv = syn28Preset(VoiceId::Sitar).cv;
    const auto str44 = runEnvelopeWaveform(
        EnvelopeChannel::Vca, strCv.aa, strCv.as, strCv.ad, 44100.0, 10.0, 260.0, std::nullopt, true, 320.0);
    const auto str48 = runEnvelopeWaveform(
        EnvelopeChannel::Vca, strCv.aa, strCv.as, strCv.ad, 48000.0, 10.0, 260.0, std::nullopt, true, 320.0);
    const auto str96 = runEnvelopeWaveform(
        EnvelopeChannel::Vca, strCv.aa, strCv.as, strCv.ad, 96000.0, 10.0, 260.0, std::nullopt, true, 320.0);

    double sqErr44 = 0.0;
    double sqErr96 = 0.0;
    for (std::size_t i = 0; i < str48.size(); ++i)
    {
        const double tEnd = static_cast<double>(i + 1) / 48000.0;
        const double e44 = lerpAtTime(str44, 44100.0, tEnd) - str48[i];
        const double e96 = lerpAtTime(str96, 96000.0, tEnd) - str48[i];
        sqErr44 += e44 * e44;
        sqErr96 += e96 * e96;
    }
    const double nrmse44 = std::sqrt(sqErr44 / static_cast<double>(str48.size())) / Syn26EnvelopeGenerator::kLatchTripVolts;
    const double nrmse96 = std::sqrt(sqErr96 / static_cast<double>(str48.size())) / Syn26EnvelopeGenerator::kLatchTripVolts;
    REQUIRE(nrmse44 < 1.0e-3);
    REQUIRE(nrmse96 < 1.0e-3);

    // 2. Full Attack + Decay + Fast-Release cycle: Trombone (TRB) VCF pointwise max error < 1e-3
    const auto& trbCv = syn28Preset(VoiceId::Trombone).cv;
    const auto trb44 = runEnvelopeWaveform(
        EnvelopeChannel::Vcf, trbCv.fa, trbCv.fs, trbCv.fd, 44100.0, 10.0, 260.0, std::nullopt, false, 320.0);
    const auto trb48 = runEnvelopeWaveform(
        EnvelopeChannel::Vcf, trbCv.fa, trbCv.fs, trbCv.fd, 48000.0, 10.0, 260.0, std::nullopt, false, 320.0);
    const auto trb96 = runEnvelopeWaveform(
        EnvelopeChannel::Vcf, trbCv.fa, trbCv.fs, trbCv.fd, 96000.0, 10.0, 260.0, std::nullopt, false, 320.0);

    double maxErr44 = 0.0;
    double maxErr96 = 0.0;
    for (std::size_t i = 0; i < trb48.size(); ++i)
    {
        const double tEnd = static_cast<double>(i + 1) / 48000.0;
        maxErr44 = std::max(maxErr44, std::abs(lerpAtTime(trb44, 44100.0, tEnd) - trb48[i]));
        maxErr96 = std::max(maxErr96, std::abs(lerpAtTime(trb96, 96000.0, tEnd) - trb48[i]));
    }
    REQUIRE(maxErr44 / Syn26EnvelopeGenerator::kLatchTripVolts < 1.0e-3);
    REQUIRE(maxErr96 / Syn26EnvelopeGenerator::kLatchTripVolts < 1.0e-3);
}

TEST_CASE("SYN-26 EG reset determinism and zero stuck note on Whistle high AS", "[dsp][syn26]")
{
    const auto& whsCv = syn28Preset(VoiceId::Whistle).cv; // AS = +8.16 V
    const auto pass1 = runEnvelopeWaveform(
        EnvelopeChannel::Vca, whsCv.aa, whsCv.as, whsCv.ad, 48000.0, 10.0, 200.0, std::nullopt, false, 450.0);
    const auto pass2 = runEnvelopeWaveform(
        EnvelopeChannel::Vca, whsCv.aa, whsCv.as, whsCv.ad, 48000.0, 10.0, 200.0, std::nullopt, false, 450.0);

    REQUIRE(pass1 == pass2);
    REQUIRE(pass1.back() < 0.25);
}
