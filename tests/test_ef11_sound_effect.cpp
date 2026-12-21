#include "dsp/DX900MonoSynthEngine.hpp"
#include "dsp/DX900MonoSynthTypes.hpp"
#include "dsp/Ef11SoundEffect.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

using namespace dx900::synth::dsp;

TEST_CASE("SW-51 priority chain, IC3/IC4 2-bit latch, and EFG OR bus", "[dsp][ef11]")
{
    REQUIRE(Ef11SoundEffect::resolveSw51Priority(false, false, false, false) == SoundEffectVoice::None);
    REQUIRE(Ef11SoundEffect::resolveSw51Priority(false, false, false, true) == SoundEffectVoice::Thunder);
    REQUIRE(Ef11SoundEffect::resolveSw51Priority(false, false, true, true) == SoundEffectVoice::Astro);
    REQUIRE(Ef11SoundEffect::resolveSw51Priority(false, true, true, true) == SoundEffectVoice::Wave);
    REQUIRE(Ef11SoundEffect::resolveSw51Priority(true, true, true, true) == SoundEffectVoice::Wind);

    Ef11SoundEffect se;
    se.prepare(48000.0);

    SoundEffectPanelState panel{};
    panel.astro = true;
    auto out = se.processSample(panel);
    REQUIRE(out.efgHigh);
    REQUIRE(out.activeVoice == SoundEffectVoice::Astro);
    REQUIRE(out.latchedVoice == SoundEffectVoice::Astro);

    // Release switch: EFG drops, but IC3/IC4 latch holds ASTRO during tail
    panel.astro = false;
    out = se.processSample(panel);
    REQUIRE_FALSE(out.efgHigh);
    REQUIRE(out.activeVoice == SoundEffectVoice::None);
    REQUIRE(out.latchedVoice == SoundEffectVoice::Astro);
}

TEST_CASE("EF-11 LFO frequency range, Q8 inverter, and Q7 trigger reset across sample rates", "[dsp][ef11]")
{
    for (double sr : {44100.0, 48000.0, 96000.0})
    {
        Ef11SoundEffect se;
        se.prepare(sr);

        SoundEffectPanelState panel{};
        panel.wave = true;
        panel.lfoSpeed = 0.5;
        panel.cutoff = 0.5;
        panel.volume = 0.7;

        double minTri = 10.0;
        double maxTri = -10.0;
        int zeroCrossings = 0;
        double prevTri = -3.0;
        const std::size_t n = static_cast<std::size_t>(std::llround(2.5 * sr));
        for (std::size_t i = 0; i < n; ++i)
        {
            const auto out = se.processSample(panel);
            if (i > static_cast<std::size_t>(0.5 * sr))
            {
                minTri = std::min(minTri, out.lfoTriVolts);
                maxTri = std::max(maxTri, out.lfoTriVolts);
                if (prevTri < -3.4 && out.lfoTriVolts >= -3.4)
                {
                    ++zeroCrossings;
                }
                prevTri = out.lfoTriVolts;
            }
        }
        // Matches SPICE: LFO_TRI in [-6.6, -0.2], frequency ~2.6 Hz at LFO_SPEED=0.5
        REQUIRE(minTri < -6.2);
        REQUIRE(minTri > -6.8);
        REQUIRE(maxTri > -0.4);
        REQUIRE(maxTri < 0.0);
        REQUIRE(zeroCrossings >= 4);
        REQUIRE(zeroCrossings <= 7);
    }
}

TEST_CASE("EF-11 EF_HOLD charge/discharge, Q9 ASTRO auto-shutoff, and VCA Q5/Q20 parity", "[dsp][ef11]")
{
    // Verify SPICE Block 3 parity: I_vca ~84.3 uA -> VCA gain ~2.69x at Vr.2=0.5, EF_HOLD=9.03V
    const double gainNorm = Ef11SoundEffect::solveQ5Q20VcaGain(
        9.03, 0.5, Ef11SoundEffect::kVPlusV, Ef11SoundEffect::kVPlusV, false);
    const double gainAstro = Ef11SoundEffect::solveQ5Q20VcaGain(
        9.01, 0.5, 0.08, Ef11SoundEffect::kVPlusV, true);
    REQUIRE(gainNorm > 2.4);
    REQUIRE(gainNorm < 2.9);
    REQUIRE(gainAstro < gainNorm * 0.1);

    // ASTRO Q9 shutoff after EFG goes LOW (~1.7 s after switch release)
    Ef11SoundEffect se;
    se.prepare(48000.0);
    SoundEffectPanelState panel{};
    panel.astro = true;
    for (int i = 0; i < 24000; ++i)
    {
        se.processSample(panel);
    }
    auto outOn = se.processSample(panel);
    REQUIRE(outOn.vcfFeedbackK > 7.0);
    REQUIRE(outOn.efHoldVolts > 8.0);

    panel.astro = false;
    for (int i = 0; i < 48000 * 3; ++i)
    {
        se.processSample(panel);
    }
    auto outOff = se.processSample(panel);
    REQUIRE(outOff.efHoldVolts < 0.2);
    REQUIRE(outOff.vcaGain == 0.0);
    // Q9 turned OFF -> OSC dropped -> K dropped from ASTRO (9.02) back to WIND (3.49)
    REQUIRE(outOff.vcfFeedbackK < 4.0);
}

TEST_CASE("EF-11 VCA gain is strictly monotonic in EF_HOLD and release tails are spike-free", "[dsp][ef11]")
{
    for (bool q6On : {false, true})
    {
        const double q6Col = q6On ? 0.08 : Ef11SoundEffect::kVPlusV;
        double prevGain = 0.0;
        for (int step = 0; step <= 1200; ++step)
        {
            const double h = static_cast<double>(step) * 0.01;
            const double g = Ef11SoundEffect::solveQ5Q20VcaGain(
                h, 1.0, q6Col, Ef11SoundEffect::kVPlusV, q6On);
            REQUIRE(g >= prevGain - 1.0e-12);
            prevGain = g;
        }
        REQUIRE(Ef11SoundEffect::solveQ5Q20VcaGain(
                    0.53, 1.0, q6Col, Ef11SoundEffect::kVPlusV, q6On) < 1.0e-4);
    }

    // Release tail smoothness for WIND and ASTRO (no sudden late pop/click)
    for (bool isAstro : {false, true})
    {
        Ef11SoundEffect se;
        se.prepare(48000.0);
        SoundEffectPanelState panel{};
        panel.wind = !isAstro;
        panel.astro = isAstro;
        panel.lfoSpeed = isAstro ? 0.05 : 0.03;
        panel.cutoff = isAstro ? 0.40 : 0.45;
        panel.volume = 0.80;

        for (int i = 0; i < 48000 * 2; ++i)
        {
            se.processSample(panel);
        }

        panel.wind = false;
        panel.astro = false;
        double earlyPeak = 0.0;
        double latePeak = 0.0;
        for (int i = 0; i < 48000 * 2; ++i)
        {
            const double y = std::abs(se.processSample(panel).audioOut);
            if (i >= 24000 && i < 36000) // 0.50..0.75 s after release
            {
                earlyPeak = std::max(earlyPeak, y);
            }
            else if (i >= 43200) // >= 0.90 s after release (previously popped around ~1.3s)
            {
                latePeak = std::max(latePeak, y);
            }
        }
        REQUIRE(latePeak < earlyPeak);
    }
}

TEST_CASE("EF-11 all 4 voices produce clean bounded audio & ASTRO self-oscillates across 44.1/48/96 kHz", "[dsp][ef11]")
{
    for (double sr : {44100.0, 48000.0, 96000.0})
    {
        for (int mode = 1; mode <= 4; ++mode)
        {
            Ef11SoundEffect se;
            se.prepare(sr);

            SoundEffectPanelState panel{};
            panel.wind = (mode == 1);
            panel.wave = (mode == 2);
            panel.astro = (mode == 3);
            panel.thunder = (mode == 4);
            panel.lfoSpeed = 0.35;
            panel.cutoff = 0.50;
            panel.volume = 0.70;

            double peak = 0.0;
            double sumSq = 0.0;
            const std::size_t n = static_cast<std::size_t>(std::llround(1.0 * sr));
            for (std::size_t i = 0; i < n; ++i)
            {
                const auto out = se.processSample(panel);
                REQUIRE(std::isfinite(out.audioOut));
                peak = std::max(peak, std::abs(out.audioOut));
                sumSq += out.audioOut * out.audioOut;
            }
            const double rms = std::sqrt(sumSq / static_cast<double>(n));
            REQUIRE(peak > 0.01);
            REQUIRE(peak < 0.95);
            REQUIRE(rms > 0.005);

            // Release tail decays cleanly to silence
            panel.wind = panel.wave = panel.astro = panel.thunder = false;
            double tailSumSq = 0.0;
            const std::size_t nRel = static_cast<std::size_t>(std::llround(2.5 * sr));
            const std::size_t tailWin = static_cast<std::size_t>(std::llround(0.1 * sr));
            for (std::size_t i = 0; i < nRel; ++i)
            {
                const auto out = se.processSample(panel);
                REQUIRE(std::isfinite(out.audioOut));
                if (i >= nRel - tailWin)
                {
                    tailSumSq += out.audioOut * out.audioOut;
                }
            }
            const double tailRms = std::sqrt(tailSumSq / static_cast<double>(tailWin));
            REQUIRE(tailRms < 1.0e-4);
        }
    }
}

TEST_CASE("DX900MonoSynthEngine remains bit-accurate with Sound Effect OFF and sums SEV2 when ON", "[dsp][ef11][engine]")
{
    DX900MonoSynthEngine eng;
    eng.prepare(48000.0);

    SingleKeyboardInput in{};
    SynthPanelState panel{};
    // All keys up, all SE switches OFF -> exact zero audio
    for (int i = 0; i < 4800; ++i)
    {
        const auto out = eng.processSample(in, panel);
        REQUIRE(out.soundEffectOut == 0.0);
        REQUIRE_FALSE(out.soundEffectGate);
    }

    // Turn WIND ON with no keyboard note held -> produces Sound Effect audio
    panel.soundEffect.wind = true;
    double sePeak = 0.0;
    for (int i = 0; i < 24000; ++i)
    {
        const auto out = eng.processSample(in, panel);
        sePeak = std::max(sePeak, std::abs(out.audioMono));
        REQUIRE(std::abs(out.audioMono - out.soundEffectOut) < 1.0e-12);
    }
    REQUIRE(sePeak > 0.02);
}

TEST_CASE("Q5/Q20 VCA gain is strictly monotonic across EF_HOLD release sweep", "[dsp][ef11][vca]")
{
    struct BiasCase
    {
        double vr2;
        double q6Col;
        double d1Mod;
        bool q6On;
    };

    const std::array<BiasCase, 3> cases = {{
        {1.0, 13.5, 13.5, false},  // WIND/WAVE
        {1.0, 0.08, 13.5, true},   // ASTRO (D1 idle)
        {1.0, 0.08, -6.0, true},   // ASTRO (D1 pulling down)
    }};

    for (const auto& c : cases)
    {
        double prevGain = -1.0;
        for (int i = 0; i <= 1200; ++i)
        {
            const double efHold = static_cast<double>(i) * 0.01;
            const double gain = Ef11SoundEffect::solveQ5Q20VcaGain(
                efHold, c.vr2, c.q6Col, c.d1Mod, c.q6On);
            REQUIRE(gain >= 0.0);
            if (i > 0)
            {
                REQUIRE(gain >= prevGain - 1.0e-12);
            }
            prevGain = gain;
        }
    }

    REQUIRE(Ef11SoundEffect::solveQ5Q20VcaGain(0.53, 1.0, 13.5, 13.5, false) < 1.0e-4);
    REQUIRE(Ef11SoundEffect::solveQ5Q20VcaGain(0.53, 1.0, 0.08, 13.5, true) < 1.0e-4);
}

TEST_CASE("WIND and ASTRO release tails decay smoothly without late click or pop", "[dsp][ef11][release]")
{
    constexpr double kSampleRate = 48000.0;
    constexpr int kOnSamples = 144000;      // 3.0 s
    constexpr int kRelSamples = 120000;     // 2.5 s

    for (const bool isAstro : {false, true})
    {
        Ef11SoundEffect se;
        se.prepare(kSampleRate);

        SoundEffectPanelState panel{};
        panel.wind = !isAstro;
        panel.astro = isAstro;
        panel.lfoSpeed = 0.15;
        panel.cutoff = 0.55;
        panel.volume = 0.85;

        double prevY = 0.0;
        double onMaxDx = 0.0;
        for (int i = 0; i < kOnSamples; ++i)
        {
            const double y = se.processSample(panel).audioOut;
            onMaxDx = std::max(onMaxDx, std::abs(y - prevY));
            prevY = y;
        }

        panel.wind = false;
        panel.astro = false;

        double midPeak = 0.0;
        double latePeak = 0.0;
        double veryLatePeak = 0.0;
        double lateMaxDx = 0.0;
        double veryLateMaxDx = 0.0;
        double tailSumSq = 0.0;
        int tailCount = 0;

        for (int i = 0; i < kRelSamples; ++i)
        {
            const double y = se.processSample(panel).audioOut;
            const double absY = std::abs(y);
            const double dx = std::abs(y - prevY);
            prevY = y;

            const double tRel = static_cast<double>(i) / kSampleRate;
            if (tRel >= 0.3 && tRel <= 0.7)
            {
                midPeak = std::max(midPeak, absY);
            }
            if (tRel >= 1.0)
            {
                latePeak = std::max(latePeak, absY);
                lateMaxDx = std::max(lateMaxDx, dx);
            }
            if (tRel >= 1.35)
            {
                veryLatePeak = std::max(veryLatePeak, absY);
                veryLateMaxDx = std::max(veryLateMaxDx, dx);
            }
            if (tRel >= 2.0)
            {
                tailSumSq += y * y;
                ++tailCount;
            }
        }

        const double tailRms = std::sqrt(tailSumSq / static_cast<double>(tailCount));
        REQUIRE(latePeak < midPeak);
        REQUIRE(veryLatePeak < 0.01);
        REQUIRE(lateMaxDx < onMaxDx * 0.50);
        REQUIRE(veryLateMaxDx < 0.005);
        REQUIRE(tailRms < 1.0e-4);
    }
}

TEST_CASE("ASTRO high-pitch apex is alias-free and matches SPICE frequency ceiling across sample rates", "[dsp][ef11][astro]")
{
    for (const double sr : {44100.0, 48000.0, 96000.0})
    {
        for (const double cutoff : {0.40, 0.70})
        {
            Ef11SoundEffect se;
            se.prepare(sr);

            SoundEffectPanelState panel{};
            panel.astro = true;
            panel.lfoSpeed = 0.05;
            panel.cutoff = cutoff;
            panel.volume = 0.80;

            const std::size_t n = static_cast<std::size_t>(std::llround(2.5 * sr));
            std::vector<double> audio(n, 0.0);
            double peak = 0.0;
            for (std::size_t i = 0; i < n; ++i)
            {
                const double y = se.processSample(panel).audioOut;
                REQUIRE(std::isfinite(y));
                peak = std::max(peak, std::abs(y));
                audio[i] = y;
            }
            REQUIRE(peak > 0.02);
            REQUIRE(peak < 0.95);

            if (cutoff == 0.40)
            {
                const std::size_t winLen = (sr > 60000.0) ? 2048u : 1024u;
                const std::size_t hop = winLen / 2u;
                double maxZcHz = 0.0;
                std::size_t apexStart = 0;
                for (std::size_t s = static_cast<std::size_t>(0.5 * sr); s + winLen <= n; s += hop)
                {
                    int zc = 0;
                    for (std::size_t k = 1; k < winLen; ++k)
                    {
                        if (audio[s + k - 1] <= 0.0 && audio[s + k] > 0.0)
                        {
                            ++zc;
                        }
                    }
                    const double fEst = static_cast<double>(zc) * sr / static_cast<double>(winLen);
                    if (fEst > maxZcHz)
                    {
                        maxZcHz = fEst;
                        apexStart = s;
                    }
                }

                // Compute Hann-windowed real DFT on the single apex block
                const std::size_t numBins = winLen / 2u;
                std::vector<double> mag(numBins + 1u, 0.0);
                double mainPeak = 0.0;
                std::size_t mainBin = 0;
                for (std::size_t b = 1; b <= numBins; ++b)
                {
                    double re = 0.0;
                    double im = 0.0;
                    const double w = 2.0 * std::numbers::pi * static_cast<double>(b) / static_cast<double>(winLen);
                    for (std::size_t k = 0; k < winLen; ++k)
                    {
                        const double hann = 0.5 * (1.0 - std::cos(2.0 * std::numbers::pi * static_cast<double>(k) / static_cast<double>(winLen - 1u)));
                        const double v = audio[apexStart + k] * hann;
                        re += v * std::cos(w * static_cast<double>(k));
                        im -= v * std::sin(w * static_cast<double>(k));
                    }
                    mag[b] = std::hypot(re, im);
                    if (mag[b] > mainPeak)
                    {
                        mainPeak = mag[b];
                        mainBin = b;
                    }
                }

                const double fOscHz = static_cast<double>(mainBin) * sr / static_cast<double>(winLen);
                REQUIRE(fOscHz >= 8500.0);
                REQUIRE(fOscHz <= 14500.0);

                const double aliasCeilingHz = std::min(7000.0, 0.65 * fOscHz);
                std::vector<double> lowBandMags;
                double maxAliasMag = 0.0;
                for (std::size_t b = 1; b <= numBins; ++b)
                {
                    const double fBin = static_cast<double>(b) * sr / static_cast<double>(winLen);
                    if (fBin >= 200.0 && fBin <= aliasCeilingHz)
                    {
                        lowBandMags.push_back(mag[b]);
                        maxAliasMag = std::max(maxAliasMag, mag[b]);
                    }
                }
                REQUIRE_FALSE(lowBandMags.empty());
                const std::size_t midIdx = lowBandMags.size() / 2u;
                std::nth_element(lowBandMags.begin(), lowBandMags.begin() + static_cast<std::ptrdiff_t>(midIdx), lowBandMags.end());
                const double medianMag = lowBandMags[midIdx];
                const double maxAliasDb = 20.0 * std::log10(maxAliasMag / std::max(1.0e-12, mainPeak) + 1.0e-12);
                const double medianNoiseDb = 20.0 * std::log10(medianMag / std::max(1.0e-12, mainPeak) + 1.0e-12);
                REQUIRE(maxAliasDb < -45.0);
                REQUIRE((maxAliasDb - medianNoiseDb) < 15.0);
            }
        }
    }
}
