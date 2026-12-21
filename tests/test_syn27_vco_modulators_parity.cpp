#include "dsp/Syn27Modulators.hpp"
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

double centsDiff(double fHz, double fRefHz)
{
    return 1200.0 * std::log2(fHz / fRefHz);
}

} // namespace

TEST_CASE("SYN-27 VCO 5-octave pitch tracking and RANGE binary octave weights", "[dsp][syn27]")
{
    Syn27Vco vco;
    vco.prepare(48000.0);
    vco.reset();

    // 8' concert pitch (16F=true, 32F=false, 4F=false) over MIDI 36..96 (KCV = -1.875 V/oct)
    constexpr std::array<int, 7> kSemis = {0, 12, 24, 33, 36, 48, 60};
    for (int semi : kSemis)
    {
        const double kcv = -1.875 * (static_cast<double>(semi) / 12.0);
        const double f = Syn27Vco::computeFrequencyHz(kcv, false, true, false);
        const double fIdeal = 440.0 * std::exp2(static_cast<double>(semi - 33) / 12.0);
        REQUIRE(std::abs(centsDiff(f, fIdeal)) < 0.5);
    }

    // Check binary octave ratios across 32F(+1), 16F(+2), 4F(+4) at A4 (KCV=-5.15625V)
    constexpr double kKcvA4 = -5.15625;
    const double f0 = Syn27Vco::computeFrequencyHz(kKcvA4, false, false, false); // BSN (+0 oct)
    const double f1 = Syn27Vco::computeFrequencyHz(kKcvA4, true, false, false);  // TRB (+1 oct)
    const double f2 = Syn27Vco::computeFrequencyHz(kKcvA4, false, true, false);  // TRP (+2 oct, 8')
    const double f3 = Syn27Vco::computeFrequencyHz(kKcvA4, true, true, false);   // OBO (+3 oct)
    const double f4 = Syn27Vco::computeFrequencyHz(kKcvA4, false, false, true);  // PIC (+4 oct)

    REQUIRE(std::abs(f0 - 110.0) < 0.05);
    REQUIRE(std::abs(f1 - 220.0) < 0.08);
    REQUIRE(std::abs(f2 - 440.0) < 1.0e-6);
    REQUIRE(std::abs(f3 - 880.0) < 0.25);
    REQUIRE(std::abs(f4 - 1760.0) < 0.50);

    // Check TUNE +-15V (+-51.43 cents) and Auto Bend -14.904V (+2.385 semitones)
    const double fTuneLo = Syn27Vco::computeFrequencyHz(kKcvA4, false, true, false, +15.0);
    const double fTuneHi = Syn27Vco::computeFrequencyHz(kKcvA4, false, true, false, -15.0);
    REQUIRE(std::abs(centsDiff(fTuneLo, 440.0) - (-51.43)) < 0.5);
    REQUIRE(std::abs(centsDiff(fTuneHi, 440.0) - (+51.43)) < 0.5);

    const double fBd = Syn27Vco::computeFrequencyHz(kKcvA4, false, true, false, 0.0, -14.904);
    REQUIRE(std::abs((centsDiff(fBd, 440.0) / 100.0) - 2.385) < 0.05);
}

TEST_CASE("SYN-27 VCO WTH pulse duty, PolyBLEP waveform, and O-F AC coupling across sample rates", "[dsp][syn27]")
{
    REQUIRE(std::abs(Syn27Vco::computePulseDuty(syn28Preset(VoiceId::Clarinet).cv.wth) - 0.50) < 0.01);
    REQUIRE(std::abs(Syn27Vco::computePulseDuty(syn28Preset(VoiceId::ElectricGuitar).cv.wth) - 0.39) < 0.03);
    REQUIRE(std::abs(Syn27Vco::computePulseDuty(syn28Preset(VoiceId::Oboe).cv.wth) - 0.21) < 0.03);
    REQUIRE(std::abs(Syn27Vco::computePulseDuty(syn28Preset(VoiceId::Voice).cv.wth) - 0.12) < 0.03);

    // Verify zero-crossing count / exact fundamental across 44.1 / 48 / 96 kHz
    const auto& oboCv = syn28Preset(VoiceId::Oboe).cv;
    const auto& oboFlags = syn28Preset(VoiceId::Oboe).flags;
    for (double sr : {44100.0, 48000.0, 96000.0})
    {
        Syn27Vco vco;
        vco.prepare(sr);
        vco.reset();
        const auto n = static_cast<std::size_t>(std::llround(0.25 * sr));
        int risingEdges = 0;
        double prev = -1.0;
        double sum = 0.0;
        for (std::size_t i = 0; i < n; ++i)
        {
            const auto out = vco.processSample(
                -5.15625, oboFlags.foot32, oboFlags.foot16, oboFlags.foot4,
                oboFlags.sqr, oboFlags.oToF, oboCv.wth);
            REQUIRE(std::isfinite(out.audioOut));
            REQUIRE(std::abs(out.audioOut) <= 1.25);
            REQUIRE(out.ofModOut == 0.0); // O-F is false for Oboe
            if (prev < 0.0 && out.audioOut >= 0.0)
                ++risingEdges;
            prev = out.audioOut;
            sum += out.audioOut;
        }
        const double estHz = static_cast<double>(risingEdges) / 0.25;
        REQUIRE(std::abs(estHz - 880.0) < 5.0);
        // Narrow 21% bipolar pulse (+1/-1) should have negative DC mean ~(2*0.21 - 1) = -0.58
        REQUIRE(std::abs((sum / static_cast<double>(n)) - (-0.58)) < 0.03);
    }

    // O-F output active for Sitar (STR) has ~zero DC mean after 10us AC HPF
    const auto& strFlags = syn28Preset(VoiceId::Sitar).flags;
    const auto& strCv = syn28Preset(VoiceId::Sitar).cv;
    Syn27Vco vcoStr;
    vcoStr.prepare(48000.0);
    double ofMean = 0.0;
    double ofPeak = 0.0;
    for (int i = 0; i < 4800; ++i)
    {
        const auto out = vcoStr.processSample(
            -5.15625, strFlags.foot32, strFlags.foot16, strFlags.foot4,
            strFlags.sqr, strFlags.oToF, strCv.wth);
        ofMean += out.ofModOut;
        ofPeak = std::max(ofPeak, std::abs(out.ofModOut));
    }
    REQUIRE(ofPeak > 0.05);
    REQUIRE(std::abs(ofMean / 4800.0) < 0.01);
}

TEST_CASE("SYN-27 Modulators Vibrato OSC/Delay/VCA and Growl OSC/VCA parity", "[dsp][syn27]")
{
    REQUIRE(std::abs(Syn27Modulators::growlFreqHz() - 13.83) < 0.1);
    REQUIRE(std::abs(Syn27Modulators::vibratoFreqHz(0.656) - 3.50) < 0.15); // STR LF
    REQUIRE(std::abs(Syn27Modulators::vibratoFreqHz(1.009) - 5.43) < 0.15); // TRB LF
    REQUIRE(std::abs(Syn27Modulators::vibratoFreqHz(1.246) - 6.72) < 0.15); // WHS LF

    // Verify 350 ms delay ramp vs instant Touch Vibrato bypass across 44.1 / 48 / 96 kHz
    double peakAt48k = 0.0;
    for (double sr : {48000.0, 44100.0, 96000.0})
    {
        Syn27Modulators mods;
        mods.prepare(sr);
        mods.reset();
        const auto n = static_cast<std::size_t>(std::llround(1.20 * sr));
        double delayAt50ms = 0.0;
        double delayAt350ms = 0.0;
        double maxVibVolts = 0.0;
        for (std::size_t i = 0; i < n; ++i)
        {
            const auto out = mods.processSample(1.009, -6.99, true, false, false, 0.0); // Violin VBD=-6.99V
            REQUIRE(std::isfinite(out.vibratoVolts));
            REQUIRE(out.growlVolts == 0.0); // Touch Growl off
            if (i == static_cast<std::size_t>(std::llround(0.05 * sr)))
                delayAt50ms = out.delayGain;
            if (i == static_cast<std::size_t>(std::llround(0.35 * sr)))
                delayAt350ms = out.delayGain;
            if (i > static_cast<std::size_t>(std::llround(0.90 * sr)))
                maxVibVolts = std::max(maxVibVolts, std::abs(out.vibratoVolts));
        }
        REQUIRE(delayAt50ms < 0.25);
        REQUIRE(delayAt350ms > 0.75);
        REQUIRE(std::abs(maxVibVolts - 0.267) < 0.015);
        if (sr == 48000.0)
            peakAt48k = maxVibVolts;
        REQUIRE(std::abs(maxVibVolts - peakAt48k) < 0.005);
    }

    // Touch Growl active with S- = -8.0 V produces ~13.83 Hz nonzero growl output
    Syn27Modulators modsGwl;
    modsGwl.prepare(48000.0);
    double gwlPeak = 0.0;
    for (int i = 0; i < 4800; ++i)
    {
        const auto out = modsGwl.processSample(1.009, -6.99, true, true, true, -8.0);
        gwlPeak = std::max(gwlPeak, std::abs(out.growlVolts));
    }
    REQUIRE(gwlPeak > 0.5);
}
