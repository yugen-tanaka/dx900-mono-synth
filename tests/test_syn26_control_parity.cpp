#include "dsp/Syn26ControlLogic.hpp"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

using namespace dx900::synth::dsp;

TEST_CASE("SYN-26 KCV scales at -1.875 V/oct and Transpose shifts +-1.875 V", "[dsp][syn26]")
{
    Syn26ControlLogic ctrl;
    ctrl.prepare(48000.0);
    ctrl.reset();

    SynthPanelState panel{};
    const auto& flags = syn28Preset(VoiceId::Trombone).flags; // TGM = false

    SingleKeyboardInput in{};
    in.heldKeys[48] = 1u; // C3
    const auto outC3 = ctrl.processSample(in, panel, flags);

    in.heldKeys[48] = 0u;
    in.heldKeys[60] = 1u; // C4
    const auto outC4 = ctrl.processSample(in, panel, flags);

    in.heldKeys[60] = 0u;
    in.heldKeys[84] = 1u; // C6
    const auto outC6 = ctrl.processSample(in, panel, flags);

    REQUIRE(std::abs((outC4.kcvVolts - outC3.kcvVolts) - (-1.875)) < 1.0e-9);
    REQUIRE(std::abs((outC6.kcvVolts - outC4.kcvVolts) - (-3.750)) < 1.0e-9);

    panel.transpose = TransposeMode::Down;
    const auto outC6Down = ctrl.processSample(in, panel, flags);
    REQUIRE(std::abs((outC6Down.kcvVolts - outC6.kcvVolts) - (+1.875)) < 1.0e-9);

    panel.transpose = TransposeMode::Up;
    const auto outC6Up = ctrl.processSample(in, panel, flags);
    REQUIRE(std::abs((outC6Up.kcvVolts - outC6.kcvVolts) - (-1.875)) < 1.0e-9);
}

TEST_CASE("SYN-26 DualKeyboardInput enforces Solo priority, Upper -12st, SOF, and VCV S&H", "[dsp][syn26]")
{
    Syn26ControlLogic ctrl;
    ctrl.prepare(48000.0);
    ctrl.reset();

    SynthPanelState panel{};
    const auto& flags = syn28Preset(VoiceId::Trombone).flags;

    DualKeyboardInput dual{};
    dual.soloSynthEnabled = true;
    dual.upperSynthEnabled = true;
    dual.upperHeld[24] = 1u; // MIDI 60 (C4) -> -12 st = MIDI 48 (C3)

    const auto upperOnly = ctrl.processSample(dual, panel, flags);
    REQUIRE(upperOnly.gateHigh);
    REQUIRE(upperOnly.sensorOff);
    REQUIRE(std::abs(upperOnly.kcvVolts - Syn26ControlLogic::midiNoteToKcv(48)) < 1.0e-9);
    REQUIRE(std::abs(upperOnly.vcvVolts - Syn26ControlLogic::midiNoteToKcv(48)) < 1.0e-9);

    // Press Solo MIDI 72 (C5) while Upper MIDI 60 stays held -> Solo overrides & VCV holds C3
    dual.soloHeld[72 - kSoloMinMidi] = 1u;
    const auto bothHeld = ctrl.processSample(dual, panel, flags);
    REQUIRE_FALSE(bothHeld.sensorOff);
    REQUIRE(std::abs(bothHeld.kcvVolts - Syn26ControlLogic::midiNoteToKcv(72)) < 1.0e-9);
    REQUIRE(std::abs(bothHeld.vcvVolts - Syn26ControlLogic::midiNoteToKcv(48)) < 1.0e-9);

    // Release Upper while Solo held -> VCV still holds last Upper CV
    dual.upperHeld[24] = 0u;
    const auto soloOnly = ctrl.processSample(dual, panel, flags);
    REQUIRE(std::abs(soloOnly.vcvVolts - Syn26ControlLogic::midiNoteToKcv(48)) < 1.0e-9);
}

TEST_CASE("SYN-26 4075B logic handles HOLD, TGM single/multi trigger, and PS sustain", "[dsp][syn26]")
{
    Syn26ControlLogic ctrl;
    ctrl.prepare(48000.0);
    ctrl.reset();

    // Trombone: TGM=false, PS=false
    const auto& trbFlags = syn28Preset(VoiceId::Trombone).flags;
    REQUIRE_FALSE(trbFlags.tgm);
    REQUIRE_FALSE(trbFlags.ps);

    SynthPanelState panel{};
    panel.hold = true;

    SingleKeyboardInput in{};
    in.heldKeys[60] = 1u;
    const auto atk = ctrl.processSample(in, panel, trbFlags);
    REQUIRE(atk.gateHigh);
    REQUIRE(atk.retriggerPulse);
    REQUIRE_FALSE(atk.sustainActive);

    // Legato change to 64 with TGM=false -> NO retrigger
    in.heldKeys[64] = 1u;
    const auto legato = ctrl.processSample(in, panel, trbFlags);
    REQUIRE_FALSE(legato.retriggerPulse);

    // Release all keys with HOLD=true -> gate remains HIGH
    in.heldKeys[60] = 0u;
    in.heldKeys[64] = 0u;
    const auto heldOut = ctrl.processSample(in, panel, trbFlags);
    REQUIRE(heldOut.gateHigh);

    // Turn HOLD off -> gate drops LOW
    panel.hold = false;
    const auto released = ctrl.processSample(in, panel, trbFlags);
    REQUIRE_FALSE(released.gateHigh);

    // Sitar: PS=true forces sustainActive even when panel.sustain=false
    // Horn: TGM=true triggers on legato note change
    const auto& hrnFlags = syn28Preset(VoiceId::Horn).flags;
    const auto& strFlags = syn28Preset(VoiceId::Sitar).flags;
    REQUIRE(hrnFlags.tgm);
    REQUIRE(strFlags.ps);

    ctrl.reset();
    in.heldKeys[60] = 1u;
    (void)ctrl.processSample(in, panel, hrnFlags);
    in.heldKeys[64] = 1u;
    const auto multiTrig = ctrl.processSample(in, panel, hrnFlags);
    REQUIRE(multiTrig.retriggerPulse);

    const auto sitarOut = ctrl.processSample(in, panel, strFlags);
    REQUIRE(sitarOut.sustainActive);
}

TEST_CASE("SYN-26 REPEAT OSC, AUTO BEND, and PORTAMENTO match across 44.1 / 48 / 96 kHz", "[dsp][syn26]")
{
    const std::array<double, 3> sampleRates = {44100.0, 48000.0, 96000.0};
    const auto& whsFlags = syn28Preset(VoiceId::Whistle).flags; // AB=true, TGM=false
    const auto& trbFlags = syn28Preset(VoiceId::Trombone).flags; // AB=false
    REQUIRE(whsFlags.ab);
    REQUIRE_FALSE(trbFlags.ab);

    for (double sr : sampleRates)
    {
        Syn26ControlLogic ctrl;
        ctrl.prepare(sr);
        ctrl.reset();
        ctrl.setRepeatRateTrim(0.5); // Vr.3 = 50 kOhm (R_gnd = 47k) -> period ~142.0 ms (~7.04 Hz)

        const double expectedPeriod = ctrl.repeatOscPeriodSeconds();
        REQUIRE(std::abs(expectedPeriod - 0.1420) < 0.001);

        SynthPanelState panel{};
        panel.repeat = true;

        SingleKeyboardInput in{};
        in.heldKeys[60] = 1u;

        std::vector<std::size_t> pulseSamples;
        const std::size_t totalSamples = static_cast<std::size_t>(std::llround(0.85 * sr));
        for (std::size_t n = 0; n < totalSamples; ++n)
        {
            const auto out = ctrl.processSample(in, panel, whsFlags);
            if (out.retriggerPulse)
                pulseSamples.push_back(n);

            // Check AUTO BEND exponential recovery after first trigger (before second repeat)
            if (pulseSamples.size() == 1 && n > 0)
            {
                const double t = static_cast<double>(n) / sr;
                const double expectedAb = kAutoBendPeakVolts * std::exp(-t / kAutoBendTauSeconds);
                const double normErr = std::abs(out.autoBendVolts - expectedAb) / std::abs(kAutoBendPeakVolts);
                REQUIRE(normErr < 1.0e-3);
            }
        }

        REQUIRE(pulseSamples.size() >= 5u);
        REQUIRE(pulseSamples[0] == 0u);
        for (std::size_t i = 1; i < pulseSamples.size(); ++i)
        {
            const double measuredDt = static_cast<double>(pulseSamples[i] - pulseSamples[i - 1]) / sr;
            const double relErr = std::abs(measuredDt - expectedPeriod) / expectedPeriod;
            REQUIRE(relErr < 0.01);
        }

        // AUTO BEND is zero when flags.ab == false
        ctrl.reset();
        panel.repeat = false;
        const auto noAb = ctrl.processSample(in, panel, trbFlags);
        REQUIRE(noAb.autoBendVolts == 0.0);

        // PORTAMENTO glides when TGM=false and bypasses when TGM=true
        ctrl.reset();
        panel.portamento = 0.5;
        in.heldKeys[60] = 1u;
        (void)ctrl.processSample(in, panel, trbFlags);
        in.heldKeys[60] = 0u;
        in.heldKeys[72] = 1u;
        const auto glideStep1 = ctrl.processSample(in, panel, trbFlags);
        REQUIRE(glideStep1.kcvVolts > Syn26ControlLogic::midiNoteToKcv(72));
        REQUIRE(glideStep1.kcvVolts < Syn26ControlLogic::midiNoteToKcv(60));

        const auto& hrnFlags = syn28Preset(VoiceId::Horn).flags; // TGM=true
        const auto tgmBypass = ctrl.processSample(in, panel, hrnFlags);
        REQUIRE(std::abs(tgmBypass.kcvVolts - Syn26ControlLogic::midiNoteToKcv(72)) < 1.0e-9);
    }
}
