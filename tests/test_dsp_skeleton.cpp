#include "dsp/DX900MonoSynthEngine.hpp"
#include "dsp/DX900MonoSynthTypes.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <set>
#include <string>

using namespace dx900::synth::dsp;

TEST_CASE("DX900MonoSynthTypes voice metadata is complete and unique", "[dsp][skeleton]")
{
    REQUIRE(kNumVoices == 16u);
    std::set<std::string> names;
    std::set<std::string> codes;

    for (std::size_t i = 0; i < kNumVoices; ++i)
    {
        const auto v = static_cast<VoiceId>(i);
        names.insert(voiceName(v));
        codes.insert(voiceCode(v));
    }

    REQUIRE(names.size() == kNumVoices);
    REQUIRE(codes.size() == kNumVoices);
    REQUIRE(std::string(voiceName(VoiceId::Trombone)) == "Trombone");
    REQUIRE(std::string(voiceCode(VoiceId::SyntheSound2)) == "SY2");
}

TEST_CASE("DX900MonoSynthEngine supports both SingleKeyboardInput and DualKeyboardInput", "[dsp][skeleton]")
{
    DX900MonoSynthEngine engine;
    engine.prepare(48000.0);
    REQUIRE(engine.sampleRate() == 48000.0);

    SynthPanelState panel{};
    panel.voice = VoiceId::Trumpet;

    SingleKeyboardInput single{};
    single.heldKeys[60] = 1u;
    single.channelAftertouch = 0.5;
    single.modWheel = 0.25;
    single.pitchBend = 0.1;

    double singleSqSum = 0.0;
    EngineOutputs outSingle{};
    for (int i = 0; i < 480; ++i)
    {
        outSingle = engine.processSample(single, panel);
        REQUIRE(std::isfinite(outSingle.audioMono));
        singleSqSum += outSingle.audioMono * outSingle.audioMono;
    }
    REQUIRE(outSingle.gateHigh);
    REQUIRE(std::sqrt(singleSqSum / 480.0) > 1.0e-3);

    engine.reset();
    REQUIRE(engine.lastOutputs().audioMono == 0.0);

    DualKeyboardInput dual{};
    dual.soloHeld[12] = 1u;
    dual.upperHeld[24] = 1u;
    dual.soloSynthEnabled = true;
    dual.upperSynthEnabled = true;

    double dualSqSum = 0.0;
    EngineOutputs outDual{};
    for (int i = 0; i < 480; ++i)
    {
        outDual = engine.processSample(dual, panel);
        REQUIRE(std::isfinite(outDual.audioMono));
        dualSqSum += outDual.audioMono * outDual.audioMono;
    }
    REQUIRE(outDual.gateHigh);
    REQUIRE(std::sqrt(dualSqSum / 480.0) > 1.0e-3);

    engine.reset();
    REQUIRE(engine.lastOutputs().audioMono == 0.0);
    REQUIRE_FALSE(engine.lastOutputs().gateHigh);
}
