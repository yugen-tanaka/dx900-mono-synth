#include "dsp/DX900MonoSynthEngine.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

using namespace dx900::synth::dsp;

namespace
{

double centsBetween(double freqHz, double refHz) noexcept
{
    return 1200.0 * std::log2(freqHz / refHz);
}

struct RenderStats
{
    double rms = 0.0;
    double peak = 0.0;
    std::vector<double> prefix;
};

RenderStats renderPresetBlock(VoiceId voice,
                              double sampleRate,
                              double volume,
                              double noteSec,
                              double releaseSec,
                              std::size_t prefixCount = 0u)
{
    DX900MonoSynthEngine engine;
    engine.prepare(sampleRate);
    engine.reset();

    SynthPanelState panel{};
    panel.voice = voice;
    panel.volume = volume;

    SingleKeyboardInput input{};
    const auto noteSamples = static_cast<std::size_t>(std::llround(noteSec * sampleRate));
    const auto totalSamples = static_cast<std::size_t>(std::llround((noteSec + releaseSec) * sampleRate));

    RenderStats stats;
    if (prefixCount > 0u)
    {
        stats.prefix.reserve(std::min(prefixCount, totalSamples));
    }

    double sqSum = 0.0;
    for (std::size_t i = 0; i < totalSamples; ++i)
    {
        input.heldKeys[60] = (i < noteSamples) ? 1u : 0u;
        const auto out = engine.processSample(input, panel);
        REQUIRE(std::isfinite(out.audioMono));
        sqSum += out.audioMono * out.audioMono;
        stats.peak = std::max(stats.peak, std::abs(out.audioMono));
        if (i < prefixCount)
        {
            stats.prefix.push_back(out.audioMono);
        }
    }
    stats.rms = std::sqrt(sqSum / static_cast<double>(totalSamples));
    return stats;
}

} // namespace

TEST_CASE("DX900MonoSynthEngine all 16 presets across 44.1/48/96 kHz, headroom, reset determinism, and silence at rest", "[dsp][engine]")
{
    // Silence at rest (AEO = 0 V)
    {
        DX900MonoSynthEngine engine;
        engine.prepare(48000.0);
        SingleKeyboardInput idle{};
        SynthPanelState panel{};
        for (int i = 0; i < 128; ++i)
        {
            const auto out = engine.processSample(idle, panel);
            REQUIRE(out.audioMono == 0.0);
            REQUIRE_FALSE(out.gateHigh);
        }
    }

    for (std::size_t idx = 0; idx < kNumVoices; ++idx)
    {
        const auto vid = static_cast<VoiceId>(idx);
        const auto r441 = renderPresetBlock(vid, 44100.0, 0.8, 0.30, 0.10);
        const auto r480A = renderPresetBlock(vid, 48000.0, 0.8, 0.30, 0.10, 256u);
        const auto r480B = renderPresetBlock(vid, 48000.0, 0.8, 0.30, 0.10, 256u);
        const auto r960 = renderPresetBlock(vid, 96000.0, 0.8, 0.30, 0.10);
        const auto rFull = renderPresetBlock(vid, 48000.0, 1.0, 0.30, 0.10);

        REQUIRE(r480A.rms > 5.0e-3);
        REQUIRE(r480A.peak < 1.20);
        REQUIRE(rFull.peak < 1.50);
        REQUIRE(r480A.prefix == r480B.prefix);
        REQUIRE(std::abs(20.0 * std::log10(r441.rms / r480A.rms)) < 1.0);
        REQUIRE(std::abs(20.0 * std::log10(r960.rms / r480A.rms)) < 1.0);
    }
}

TEST_CASE("DX900MonoSynthEngine has 0-latency initial attack (no spurious 15ms retrigger gap)", "[dsp][engine]")
{
    DX900MonoSynthEngine engine;
    engine.prepare(48000.0);

    SynthPanelState panel{};
    panel.voice = VoiceId::Trombone;

    SingleKeyboardInput input{};
    input.heldKeys[60] = 1u;

    for (int i = 0; i < 96; ++i) // 2.0 ms at 48 kHz
    {
        (void)engine.processSample(input, panel);
    }

    REQUIRE(engine.lastOutputs().gateHigh);
    REQUIRE(engine.lastTelemetry().aeoVolts > 5.0);
    REQUIRE(std::abs(engine.lastOutputs().audioMono) > 0.0);
}

TEST_CASE("DX900MonoSynthEngine key priority, Transpose, Portamento/TGM, HOLD, REPEAT, SUSTAIN/PS", "[dsp][engine]")
{
    constexpr double kSr = 48000.0;

    // 1. Highest-note priority & Transpose Down/Neutral/Up (+-12 st)
    {
        DX900MonoSynthEngine engine;
        engine.prepare(kSr);

        SynthPanelState panel{};
        panel.voice = VoiceId::Trombone;
        SingleKeyboardInput input{};
        input.heldKeys[60] = 1u;
        input.heldKeys[67] = 1u;

        (void)engine.processSample(input, panel);
        REQUIRE(engine.lastTelemetry().activeMidiNote == 67);
        const double f67 = engine.lastTelemetry().vcoFreqHz;

        input.heldKeys[67] = 0u;
        (void)engine.processSample(input, panel);
        REQUIRE(engine.lastTelemetry().activeMidiNote == 60);
        const double f60Neutral = engine.lastTelemetry().vcoFreqHz;
        REQUIRE(f67 > f60Neutral * 1.4);

        panel.transpose = TransposeMode::Down;
        (void)engine.processSample(input, panel);
        const double f60Down = engine.lastTelemetry().vcoFreqHz;

        panel.transpose = TransposeMode::Up;
        (void)engine.processSample(input, panel);
        const double f60Up = engine.lastTelemetry().vcoFreqHz;

        REQUIRE(std::abs(f60Down / f60Neutral - 0.5) < 0.005);
        REQUIRE(std::abs(f60Up / f60Neutral - 2.0) < 0.005);
    }

    // 2. Portamento glides on TGM=false (Trombone) and is bypassed on TGM=true (Horn)
    {
        auto checkGlide = [&](VoiceId vid) {
            DX900MonoSynthEngine engine;
            engine.prepare(kSr);
            SynthPanelState panel{};
            panel.voice = vid;
            panel.portamento = 0.75;

            SingleKeyboardInput input{};
            input.heldKeys[48] = 1u;
            for (int i = 0; i < 480; ++i)
            {
                (void)engine.processSample(input, panel);
            }
            const double fStart = engine.lastTelemetry().vcoFreqHz;

            input.heldKeys[48] = 0u;
            input.heldKeys[72] = 1u;
            for (int i = 0; i < 240; ++i) // 5 ms
            {
                (void)engine.processSample(input, panel);
            }
            const double fAfter5ms = engine.lastTelemetry().vcoFreqHz;
            return fAfter5ms / fStart;
        };

        const double ratioTrb = checkGlide(VoiceId::Trombone);
        const double ratioHrn = checkGlide(VoiceId::Horn);
        REQUIRE(ratioTrb < 1.3);  // Still gliding upward from 48 -> 72
        REQUIRE(ratioHrn > 3.8);  // Instant 2-octave jump (4.0x) with TGM=true
    }

    // 3. HOLD latches after release and retriggers cleanly on a new note
    {
        DX900MonoSynthEngine engine;
        engine.prepare(kSr);
        SynthPanelState panel{};
        panel.voice = VoiceId::Trombone;
        panel.hold = true;

        SingleKeyboardInput input{};
        input.heldKeys[60] = 1u;
        for (int i = 0; i < 2400; ++i)
        {
            (void)engine.processSample(input, panel);
        }
        REQUIRE(engine.lastTelemetry().aeoVolts > 7.0);

        // Release key while HOLD is ON
        input.heldKeys[60] = 0u;
        for (int i = 0; i < 2400; ++i)
        {
            (void)engine.processSample(input, panel);
        }
        REQUIRE(engine.lastOutputs().gateHigh);
        REQUIRE(engine.lastTelemetry().aeoVolts > 6.5);

        // Press a new note (64) while HOLD is latched -> triggers 15 ms retrigger gap then re-attacks
        input.heldKeys[64] = 1u;
        double minAeoDuringGap = 15.0;
        for (int i = 0; i < 720; ++i) // 15 ms
        {
            (void)engine.processSample(input, panel);
            minAeoDuringGap = std::min(minAeoDuringGap, engine.lastTelemetry().aeoVolts);
        }
        REQUIRE(minAeoDuringGap < 3.0);

        for (int i = 0; i < 1200; ++i)
        {
            (void)engine.processSample(input, panel);
        }
        REQUIRE(engine.lastTelemetry().aeoVolts > 7.0);

        // Turn HOLD off with no keys held -> gate drops
        input.heldKeys[64] = 0u;
        panel.hold = false;
        (void)engine.processSample(input, panel);
        REQUIRE_FALSE(engine.lastOutputs().gateHigh);
    }

    // 4. REPEAT emits pulses AND grounds preset VBD vibrato when Touch Vibrato is OFF
    {
        auto measureFreqRangeAfterDelay = [&](bool repeatOn, bool touchVibOn) {
            DX900MonoSynthEngine engine;
            engine.prepare(kSr);
            SynthPanelState panel{};
            panel.voice = VoiceId::Trombone; // Strong preset VBD (-10 V)
            panel.repeat = repeatOn;
            panel.touchVibrato = touchVibOn;

            SingleKeyboardInput input{};
            input.heldKeys[60] = 1u;
            input.channelAftertouch = touchVibOn ? 0.9 : 0.0;

            int repeatPulses = 0;
            double fMin = 1.0e9;
            double fMax = 0.0;
            const int total = static_cast<int>(0.80 * kSr);
            const int startObs = static_cast<int>(0.55 * kSr);
            for (int i = 0; i < total; ++i)
            {
                (void)engine.processSample(input, panel);
                if (engine.lastTelemetry().repeatPulse)
                {
                    ++repeatPulses;
                }
                if (i >= startObs)
                {
                    fMin = std::min(fMin, engine.lastTelemetry().vcoFreqHz);
                    fMax = std::max(fMax, engine.lastTelemetry().vcoFreqHz);
                }
            }
            return std::pair<int, double>{repeatPulses, centsBetween(fMax, fMin)};
        };

        const auto [pulsesOff, vibCentsOff] = measureFreqRangeAfterDelay(false, false);
        const auto [pulsesOn, vibCentsOn] = measureFreqRangeAfterDelay(true, false);
        const auto [pulsesTouchVib, vibCentsTouchVib] = measureFreqRangeAfterDelay(true, true);

        REQUIRE(pulsesOff == 0);
        REQUIRE(vibCentsOff > 20.0); // Preset Trombone vibrato ~ 27.8 cents p-p (+-13.9 cents)
        REQUIRE(vibCentsOff < 40.0);
        REQUIRE(pulsesOn >= 4);
        REQUIRE(vibCentsOn < 1.0);    // SW-32 REPEAT grounds VBD!
        REQUIRE(pulsesTouchVib >= 4);
        REQUIRE(vibCentsTouchVib > 15.0); // Touch Vibrato overrides grounded VBD
        REQUIRE(vibCentsTouchVib < 45.0);
    }

    // 5. SUSTAIN switch extends release on Trombone; PS sustains Sitar even when panel.sustain=false
    {
        auto releaseRms = [&](VoiceId vid, bool susSwitch) {
            DX900MonoSynthEngine engine;
            engine.prepare(kSr);
            SynthPanelState panel{};
            panel.voice = vid;
            panel.sustain = susSwitch;

            SingleKeyboardInput input{};
            input.heldKeys[60] = 1u;
            for (int i = 0; i < 4800; ++i) // 100 ms attack
            {
                (void)engine.processSample(input, panel);
            }
            input.heldKeys[60] = 0u;
            for (int i = 0; i < 2400; ++i) // skip 50 ms fast release
            {
                (void)engine.processSample(input, panel);
            }
            double sq = 0.0;
            for (int i = 0; i < 4800; ++i) // observe 50..150 ms tail
            {
                const auto out = engine.processSample(input, panel);
                sq += out.audioMono * out.audioMono;
            }
            return std::sqrt(sq / 4800.0);
        };

        const double trbDry = releaseRms(VoiceId::Trombone, false);
        const double trbSus = releaseRms(VoiceId::Trombone, true);
        const double strPs = releaseRms(VoiceId::Sitar, false);
        REQUIRE(trbSus > trbDry * 10.0);
        REQUIRE(strPs > 0.02);
    }
}

TEST_CASE("DX900MonoSynthEngine Brilliance, Volume, Synthe Tune, Touch Effects, and MIDI Expression modes", "[dsp][engine]")
{
    constexpr double kSr = 48000.0;

    // 1. Brilliance, Volume, and Synthe Tune
    {
        DX900MonoSynthEngine engine;
        engine.prepare(kSr);
        SynthPanelState panel{};
        panel.voice = VoiceId::Trombone;
        SingleKeyboardInput input{};
        input.heldKeys[60] = 1u;

        panel.brilliance = 0.0;
        (void)engine.processSample(input, panel);
        const double fcLow = engine.lastTelemetry().vcfCutoffHz;

        panel.brilliance = 0.5;
        (void)engine.processSample(input, panel);
        const double fcMid = engine.lastTelemetry().vcfCutoffHz;

        panel.brilliance = 1.0;
        (void)engine.processSample(input, panel);
        const double fcHigh = engine.lastTelemetry().vcfCutoffHz;

        REQUIRE(fcLow < fcMid);
        REQUIRE(fcMid < fcHigh);

        // Synthe Tune (-50 / 0 / +50 cents) measured before vibrato delay engages
        engine.reset();
        panel.brilliance = 0.5;
        panel.syntheTuneCents = 0.0;
        (void)engine.processSample(input, panel);
        const double fZero = engine.lastTelemetry().vcoFreqHz;

        panel.syntheTuneCents = 50.0;
        (void)engine.processSample(input, panel);
        const double fPlus50 = engine.lastTelemetry().vcoFreqHz;

        panel.syntheTuneCents = -50.0;
        (void)engine.processSample(input, panel);
        const double fMinus50 = engine.lastTelemetry().vcoFreqHz;

        REQUIRE(std::abs(centsBetween(fPlus50, fZero) - 50.0) < 0.5);
        REQUIRE(std::abs(centsBetween(fMinus50, fZero) - (-50.0)) < 0.5);

        // Volume 0.0 -> silence after 2ms smoother settles; Volume 1.0 > 0.5
        engine.reset();
        panel.syntheTuneCents = 0.0;
        panel.volume = 0.0;
        for (int i = 0; i < 2400; ++i)
        {
            (void)engine.processSample(input, panel);
        }
        REQUIRE(std::abs(engine.lastOutputs().audioMono) < 1.0e-4);

        auto measureRmsAtVol = [&](double vol) {
            engine.reset();
            panel.volume = vol;
            double sq = 0.0;
            for (int i = 0; i < 4800; ++i)
            {
                const auto out = engine.processSample(input, panel);
                sq += out.audioMono * out.audioMono;
            }
            return std::sqrt(sq / 4800.0);
        };
        REQUIRE(measureRmsAtVol(1.0) > measureRmsAtVol(0.5) * 1.5);
    }

    // 2. All 5 Touch Effects (UP, DOWN, UP>DOWN priority, VIBRATO, WOW, GROWL)
    {
        DX900MonoSynthEngine engine;
        engine.prepare(kSr);

        auto runSteady = [&](SynthPanelState panel, double aft) {
            engine.reset();
            SingleKeyboardInput input{};
            input.heldKeys[60] = 1u;
            input.channelAftertouch = aft;
            for (int i = 0; i < 1200; ++i)
            {
                (void)engine.processSample(input, panel);
            }
            return engine.lastTelemetry();
        };

        SynthPanelState base{};
        base.voice = VoiceId::Trombone;
        base.touchSensitivity = 0.75;
        const auto telBase = runSteady(base, 0.9);

        SynthPanelState upPanel = base;
        upPanel.touchUp = true;
        const auto telUp = runSteady(upPanel, 0.9);
        REQUIRE(telUp.vcoFreqHz > telBase.vcoFreqHz * 1.04);

        SynthPanelState downPanel = base;
        downPanel.touchDown = true;
        const auto telDown = runSteady(downPanel, 0.9);
        REQUIRE(telDown.vcoFreqHz < telBase.vcoFreqHz * 0.96);

        SynthPanelState bothPanel = base;
        bothPanel.touchUp = true;
        bothPanel.touchDown = true;
        const auto telBoth = runSteady(bothPanel, 0.9);
        REQUIRE(std::abs(telBoth.vcoFreqHz - telUp.vcoFreqHz) < 1.0e-6);

        // Touch WOW raises feedback k to high resonance and opens cutoff with pressure
        SynthPanelState wowPanel = base;
        wowPanel.touchWow = true;
        const auto telWowZero = runSteady(wowPanel, 0.0);
        const auto telWowPress = runSteady(wowPanel, 0.9);
        REQUIRE(telBase.vcfFeedbackK == 0.0);
        REQUIRE(telWowPress.vcfFeedbackK > 3.0);
        REQUIRE(telWowPress.vcfCutoffHz > telWowZero.vcfCutoffHz * 2.0);

        // Touch GROWL modulates VCF cutoff at ~13.83 Hz
        engine.reset();
        SynthPanelState growlPanel = base;
        growlPanel.touchGrowl = true;
        SingleKeyboardInput gIn{};
        gIn.heldKeys[60] = 1u;
        gIn.channelAftertouch = 0.9;
        double fcMin = 1.0e9;
        double fcMax = 0.0;
        for (int i = 0; i < 9600; ++i) // 200 ms (~2.7 cycles of 13.83 Hz)
        {
            (void)engine.processSample(gIn, growlPanel);
            if (i >= 4800)
            {
                fcMin = std::min(fcMin, engine.lastTelemetry().vcfCutoffHz);
                fcMax = std::max(fcMax, engine.lastTelemetry().vcfCutoffHz);
            }
        }
        REQUIRE(fcMax > fcMin * 1.3);
    }

    // 3. TouchSourceMode & PitchBendMode
    {
        DX900MonoSynthEngine engine;
        engine.prepare(kSr);
        SynthPanelState panel{};
        panel.voice = VoiceId::Trombone;
        panel.touchUp = true;
        panel.touchSensitivity = 0.75;

        auto sampleAfterSettle = [&](TouchSourceMode tsMode, PitchBendMode pbMode, double aft, double mod, double bend) {
            engine.reset();
            SingleKeyboardInput in{};
            in.heldKeys[60] = 1u;
            in.touchSource = tsMode;
            in.pitchBendMode = pbMode;
            in.channelAftertouch = aft;
            in.modWheel = mod;
            in.pitchBend = bend;
            for (int i = 0; i < 480; ++i)
            {
                (void)engine.processSample(in, panel);
            }
            return engine.lastTelemetry();
        };

        const auto tAftOnlyIgnoredMod = sampleAfterSettle(TouchSourceMode::AftertouchOnly, PitchBendMode::Off, 0.0, 0.9, 0.0);
        const auto tModOnlyHonoredMod = sampleAfterSettle(TouchSourceMode::ModWheelOnly, PitchBendMode::Off, 0.0, 0.9, 0.0);
        const auto tOrModeMax = sampleAfterSettle(TouchSourceMode::AftertouchOrModWheel, PitchBendMode::Off, 0.3, 0.9, 0.0);
        REQUIRE(tAftOnlyIgnoredMod.touchSPlusVolts == 0.0);
        REQUIRE(tModOnlyHonoredMod.touchSPlusVolts > 8.0);
        REQUIRE(std::abs(tOrModeMax.touchSPlusVolts - tModOnlyHonoredMod.touchSPlusVolts) < 1.0e-6);

        panel.touchUp = false;
        const auto pbRef = sampleAfterSettle(TouchSourceMode::AftertouchOnly, PitchBendMode::Off, 0.0, 0.0, 1.0);
        const auto pbTouchUp = sampleAfterSettle(TouchSourceMode::AftertouchOnly, PitchBendMode::TouchUpDown, 0.0, 0.0, 1.0);
        const auto pbTouchDn = sampleAfterSettle(TouchSourceMode::AftertouchOnly, PitchBendMode::TouchUpDown, 0.0, 0.0, -1.0);
        const auto pbDirectUp = sampleAfterSettle(TouchSourceMode::AftertouchOnly, PitchBendMode::DirectPitchBend, 0.0, 0.0, 1.0);
        const auto pbDirectDn = sampleAfterSettle(TouchSourceMode::AftertouchOnly, PitchBendMode::DirectPitchBend, 0.0, 0.0, -1.0);

        REQUIRE(pbTouchUp.vcoFreqHz > pbRef.vcoFreqHz * 1.05);
        REQUIRE(pbTouchDn.vcoFreqHz < pbRef.vcoFreqHz * 0.95);
        REQUIRE(std::abs(centsBetween(pbDirectUp.vcoFreqHz, pbRef.vcoFreqHz) - 200.0) < 0.5);
        REQUIRE(std::abs(centsBetween(pbDirectDn.vcoFreqHz, pbRef.vcoFreqHz) - (-200.0)) < 0.5);
    }
}

TEST_CASE("DX900MonoSynthEngine DualKeyboardInput enforces Solo priority, Upper -12st, VCV S&H, and SOF", "[dsp][engine]")
{
    DX900MonoSynthEngine engine;
    engine.prepare(48000.0);

    SynthPanelState panel{};
    panel.voice = VoiceId::Trombone;
    panel.touchUp = true;

    DualKeyboardInput dual{};
    dual.soloSynthEnabled = true;
    dual.upperSynthEnabled = true;
    dual.soloAftertouch = 0.9;
    dual.upperHeld[24] = 1u; // Upper MIDI 60 (C4) -> -12 st = MIDI 48 (C3)

    for (int i = 0; i < 480; ++i)
    {
        (void)engine.processSample(dual, panel);
    }
    const auto upperOnly = engine.lastTelemetry();
    REQUIRE(upperOnly.gateHigh);
    REQUIRE(upperOnly.sensorOff);
    REQUIRE(upperOnly.activeMidiNote == 48);
    REQUIRE(upperOnly.touchSPlusVolts == 0.0); // SOF mutes Solo Touch Sensor on Upper
    REQUIRE(std::abs(upperOnly.vcvVolts - Syn26ControlLogic::midiNoteToKcv(48)) < 1.0e-9);

    // Press Solo MIDI 72 (C5) while Upper MIDI 60 stays held -> Solo overrides, SOF clears, Touch works
    dual.soloHeld[72 - kSoloMinMidi] = 1u;
    for (int i = 0; i < 480; ++i)
    {
        (void)engine.processSample(dual, panel);
    }
    const auto soloOverride = engine.lastTelemetry();
    REQUIRE_FALSE(soloOverride.sensorOff);
    REQUIRE(soloOverride.activeMidiNote == 72);
    REQUIRE(soloOverride.touchSPlusVolts > 8.0);
    REQUIRE(std::abs(soloOverride.vcvVolts - Syn26ControlLogic::midiNoteToKcv(48)) < 1.0e-9);

    // Release Upper while Solo stays held -> VCV still holds MIDI 48 CV
    dual.upperHeld[24] = 0u;
    (void)engine.processSample(dual, panel);
    REQUIRE(std::abs(engine.lastOutputs().vcvVolts - Syn26ControlLogic::midiNoteToKcv(48)) < 1.0e-9);

    // Disable both Solo and Upper -> gateHigh drops and audio decays to 0.0
    dual.soloSynthEnabled = false;
    dual.upperSynthEnabled = false;
    for (int i = 0; i < 4800; ++i)
    {
        (void)engine.processSample(dual, panel);
    }
    REQUIRE_FALSE(engine.lastOutputs().gateHigh);
    REQUIRE(std::abs(engine.lastOutputs().audioMono) < 1.0e-4);
}
