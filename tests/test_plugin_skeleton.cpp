#include "plugin/DX900MonoSynthEditor.hpp"
#include "plugin/DX900MonoSynthParams.hpp"
#include "plugin/DX900MonoSynthProcessor.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <juce_gui_basics/juce_gui_basics.h>

#include <cmath>
#include <memory>
#include <vector>

using namespace dx900::synth::plugin;
using namespace dx900::synth::dsp;

namespace
{

void setParamUnnorm(juce::AudioProcessorValueTreeState& apvts, const char* id, float unnormalizedValue)
{
    auto* p = apvts.getParameter(id);
    REQUIRE(p != nullptr);
    p->setValueNotifyingHost(p->convertTo0to1(unnormalizedValue));
}

} // namespace

TEST_CASE("Plugin supports Mono and Stereo output buses only", "[plugin][bus]")
{
    DX900MonoSynthProcessor proc;

    juce::AudioProcessor::BusesLayout monoLayout;
    monoLayout.outputBuses.add(juce::AudioChannelSet::mono());
    REQUIRE(proc.isBusesLayoutSupported(monoLayout));

    juce::AudioProcessor::BusesLayout stereoLayout;
    stereoLayout.outputBuses.add(juce::AudioChannelSet::stereo());
    REQUIRE(proc.isBusesLayoutSupported(stereoLayout));

    juce::AudioProcessor::BusesLayout quadLayout;
    quadLayout.outputBuses.add(juce::AudioChannelSet::quadraphonic());
    REQUIRE_FALSE(proc.isBusesLayoutSupported(quadLayout));

    juce::AudioProcessor::BusesLayout withInputLayout;
    withInputLayout.inputBuses.add(juce::AudioChannelSet::stereo());
    withInputLayout.outputBuses.add(juce::AudioChannelSet::stereo());
    REQUIRE_FALSE(proc.isBusesLayoutSupported(withInputLayout));
}

TEST_CASE("Plugin MIDI channel filter supports Omni and single channel 1..16", "[plugin][midi]")
{
    DX900MonoSynthProcessor proc;
    proc.prepareToPlay(48000.0, 256);

    juce::AudioBuffer<float> buffer(2, 256);
    juce::MidiBuffer midi;

    // Default is Omni (0): Ch 4 Note On should register
    midi.addEvent(juce::MidiMessage::noteOn(4, 60, static_cast<juce::uint8>(100)), 0);
    midi.addEvent(juce::MidiMessage::channelPressureChange(4, 64), 4);
    midi.addEvent(juce::MidiMessage::controllerEvent(4, 1, 96), 8);
    midi.addEvent(juce::MidiMessage::pitchWheel(4, 12288), 12);
    proc.processBlock(buffer, midi);

    REQUIRE(proc.activeHeldNoteCount() == 1);
    REQUIRE(proc.lastAftertouch() == Catch::Approx(64.0f / 127.0f).margin(1e-4f));
    REQUIRE(proc.lastModWheel() == Catch::Approx(96.0f / 127.0f).margin(1e-4f));
    REQUIRE(proc.lastPitchBend() == Catch::Approx(0.5f).margin(1e-3f));

    // Switch to Ch 4 only (choice index 4)
    setParamUnnorm(proc.apvts(), param_ids::kMidiChannel, 4.0f);

    // Ch 1 Note On & Note Off for note 60 must be ignored
    midi.clear();
    midi.addEvent(juce::MidiMessage::noteOn(1, 62, static_cast<juce::uint8>(100)), 0);
    midi.addEvent(juce::MidiMessage::noteOff(1, 60), 4);
    proc.processBlock(buffer, midi);
    REQUIRE(proc.activeHeldNoteCount() == 1);

    // Ch 4 Note Off for note 60 must be honored
    midi.clear();
    midi.addEvent(juce::MidiMessage::noteOff(4, 60), 0);
    proc.processBlock(buffer, midi);
    REQUIRE(proc.activeHeldNoteCount() == 0);
}

TEST_CASE("Plugin processes Mono and Stereo buffers and preserves APVTS state", "[plugin][state]")
{
    DX900MonoSynthProcessor proc;
    REQUIRE(proc.setChannelLayoutOfBus(false, 0, juce::AudioChannelSet::mono()));
    proc.prepareToPlay(44100.0, 128);

    juce::AudioBuffer<float> monoBuf(1, 128);
    juce::MidiBuffer midi;
    proc.processBlock(monoBuf, midi);

    REQUIRE(proc.getNumPrograms() == static_cast<int>(kNumVoices));
    proc.setCurrentProgram(5); // Oboe
    REQUIRE(proc.getCurrentProgram() == 5);
    REQUIRE(proc.getProgramName(5) == "Oboe");

    setParamUnnorm(proc.apvts(), param_ids::kHold, 1.0f);
    setParamUnnorm(proc.apvts(), param_ids::kMidiChannel, 4.0f);
    setParamUnnorm(proc.apvts(), param_ids::kBrilliance, 0.72f);

    juce::MemoryBlock state;
    proc.getStateInformation(state);

    DX900MonoSynthProcessor restored;
    restored.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    REQUIRE(restored.getCurrentProgram() == 5);
    REQUIRE(restored.apvts().getRawParameterValue(param_ids::kHold)->load() > 0.5f);
    REQUIRE(restored.apvts().getRawParameterValue(param_ids::kMidiChannel)->load() == Catch::Approx(4.0f));
    REQUIRE(restored.apvts().getRawParameterValue(param_ids::kBrilliance)->load() == Catch::Approx(0.72f).margin(1e-3f));
}

TEST_CASE("Plugin editor instantiates, resizes, and tears down cleanly", "[plugin][ui]")
{
    const juce::ScopedJuceInitialiser_GUI guiInit;

    DX900MonoSynthProcessor proc;
    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditorAndMakeActive());
    REQUIRE(editor != nullptr);
    REQUIRE(editor->getWidth() >= 480);
    REQUIRE(editor->getHeight() >= 300);

    editor->setSize(600, 380);
    REQUIRE(editor->getWidth() == 600);
    REQUIRE(editor->getHeight() == 380);

    // Cycle kVoice across all 16 presets and verify editor renders cleanly without leaks or crashes
    for (int idx = 0; idx < static_cast<int>(kNumVoices); ++idx)
    {
        setParamUnnorm(proc.apvts(), param_ids::kVoice, static_cast<float>(idx));
        juce::Image frame(juce::Image::RGB, 600, 380, true);
        juce::Graphics g(frame);
        editor->paintEntireComponent(g, true);
    }

    // Toggle all 8 TOUCH EFFECT & EFFECT switches and verify clean rendering
    const std::array<const char*, 8> kEffectIds = {
        param_ids::kTouchUp,
        param_ids::kTouchDown,
        param_ids::kTouchVibrato,
        param_ids::kTouchWow,
        param_ids::kTouchGrowl,
        param_ids::kHold,
        param_ids::kRepeat,
        param_ids::kSustain,
    };
    for (const char* pid : kEffectIds)
    {
        setParamUnnorm(proc.apvts(), pid, 1.0f);
    }
    {
        juce::Image frame(juce::Image::RGB, 600, 380, true);
        juce::Graphics g(frame);
        editor->paintEntireComponent(g, true);
    }
    for (const char* pid : kEffectIds)
    {
        setParamUnnorm(proc.apvts(), pid, 0.0f);
    }

    // Cycle TRANSPOSE (0, 1, 2) and sweep VOLUME, BRILLIANCE, PORTAMENTO
    for (int tr = 0; tr <= 2; ++tr)
    {
        setParamUnnorm(proc.apvts(), param_ids::kTranspose, static_cast<float>(tr));
        setParamUnnorm(proc.apvts(), param_ids::kVolume, 0.25f * static_cast<float>(tr + 1));
        setParamUnnorm(proc.apvts(), param_ids::kBrilliance, 0.35f * static_cast<float>(tr));
        setParamUnnorm(proc.apvts(), param_ids::kPortamento, 0.45f * static_cast<float>(tr));
        juce::Image frame(juce::Image::RGB, 600, 380, true);
        juce::Graphics g(frame);
        editor->paintEntireComponent(g, true);
    }
}

TEST_CASE("Plugin renders Dual-Mono Stereo, Mono parity, all 16 programs, expression telemetry, and reset()", "[plugin][audio]")
{
    // 1. Stereo Dual-Mono vs Mono bit-for-bit parity on MIDI C4 Note On
    std::vector<float> stereoCh0;
    {
        DX900MonoSynthProcessor proc;
        proc.prepareToPlay(48000.0, 512);

        juce::AudioBuffer<float> buf(2, 512);
        juce::MidiBuffer midi;
        midi.addEvent(juce::MidiMessage::noteOn(1, 60, static_cast<juce::uint8>(100)), 0);
        proc.processBlock(buf, midi);

        REQUIRE(proc.isGateHigh());
        REQUIRE(proc.activeMidiNote() == 60);
        REQUIRE(proc.lastOutputPeak() > 0.01f);

        const float* ch0 = buf.getReadPointer(0);
        const float* ch1 = buf.getReadPointer(1);
        stereoCh0.assign(ch0, ch0 + 512);
        for (int i = 0; i < 512; ++i)
        {
            REQUIRE(std::isfinite(ch0[i]));
            REQUIRE(ch0[i] == ch1[i]);
        }
    }

    {
        DX900MonoSynthProcessor proc;
        REQUIRE(proc.setChannelLayoutOfBus(false, 0, juce::AudioChannelSet::mono()));
        proc.prepareToPlay(48000.0, 512);

        juce::AudioBuffer<float> buf(1, 512);
        juce::MidiBuffer midi;
        midi.addEvent(juce::MidiMessage::noteOn(1, 60, static_cast<juce::uint8>(100)), 0);
        proc.processBlock(buf, midi);

        const float* ch0 = buf.getReadPointer(0);
        for (int i = 0; i < 512; ++i)
        {
            REQUIRE(ch0[i] == stereoCh0[static_cast<std::size_t>(i)]);
        }
    }

    // 2. Every program (0..15) produces finite non-zero audio
    {
        DX900MonoSynthProcessor proc;
        proc.prepareToPlay(48000.0, 512);
        juce::AudioBuffer<float> buf(2, 512);

        for (int prog = 0; prog < proc.getNumPrograms(); ++prog)
        {
            proc.reset();
            proc.setCurrentProgram(prog);
            juce::MidiBuffer midi;
            juce::MidiBuffer emptyMidi;
            midi.addEvent(juce::MidiMessage::noteOn(1, 60, static_cast<juce::uint8>(100)), 0);

            double sq = 0.0;
            for (int blk = 0; blk < 16; ++blk)
            {
                buf.clear();
                proc.processBlock(buf, blk == 0 ? midi : emptyMidi);
                const float* ch0 = buf.getReadPointer(0);
                for (int i = 0; i < 512; ++i)
                {
                    REQUIRE(std::isfinite(ch0[i]));
                    sq += static_cast<double>(ch0[i]) * static_cast<double>(ch0[i]);
                }
            }
            REQUIRE(std::sqrt(sq / (16.0 * 512.0)) > 1.0e-3);
        }
    }

    // 3. Expression (Channel Pressure, Mod Wheel, Pitch Wheel) & reset() behavior
    {
        DX900MonoSynthProcessor proc;
        proc.prepareToPlay(48000.0, 512);
        setParamUnnorm(proc.apvts(), param_ids::kTouchWow, 1.0f);

        juce::AudioBuffer<float> buf(2, 512);
        juce::MidiBuffer midi;
        midi.addEvent(juce::MidiMessage::noteOn(1, 60, static_cast<juce::uint8>(100)), 0);
        midi.addEvent(juce::MidiMessage::channelPressureChange(1, 120), 0);
        midi.addEvent(juce::MidiMessage::controllerEvent(1, 1, 90), 0);
        midi.addEvent(juce::MidiMessage::pitchWheel(1, 14000), 0);
        proc.processBlock(buf, midi);

        REQUIRE(proc.lastTouchLevel() > 0.8f);
        REQUIRE(proc.lastOutputPeak() > 0.01f);

        proc.reset();
        REQUIRE(proc.activeHeldNoteCount() == 0);
        REQUIRE_FALSE(proc.isGateHigh());
        REQUIRE(proc.lastOutputPeak() == 0.0f);
        REQUIRE(proc.lastTouchLevel() == 0.0f);

        buf.clear();
        juce::MidiBuffer emptyMidi;
        proc.processBlock(buf, emptyMidi);
        REQUIRE(proc.lastOutputPeak() == 0.0f);
    }
}

TEST_CASE("Step 3 audition keyboard sizing, show/hide toggle, and settings overlay", "[plugin][ui]")
{
    const juce::ScopedJuceInitialiser_GUI guiInit;

    DX900MonoSynthProcessor proc;
    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditorAndMakeActive());
    REQUIRE(editor != nullptr);

    auto* dxEditor = dynamic_cast<DX900MonoSynthEditor*>(editor.get());
    REQUIRE(dxEditor != nullptr);

    auto& panel = dxEditor->panel();
    REQUIRE(panel.isKeyboardVisible());
    REQUIRE_FALSE(panel.isSettingsVisible());

    editor->setSize(820, 700);
    REQUIRE(panel.auditionKeyboard().currentOctaveCount() == 3);
    REQUIRE(panel.auditionKeyboard().startMidiNote() == 48);
    REQUIRE(panel.auditionKeyboard().endMidiNote() == 84);

    editor->setSize(540, 460);
    REQUIRE(panel.auditionKeyboard().currentOctaveCount() == 2);
    REQUIRE(panel.auditionKeyboard().startMidiNote() == 48);
    REQUIRE(panel.auditionKeyboard().endMidiNote() == 72);

    panel.setKeyboardVisible(false);
    REQUIRE_FALSE(panel.isKeyboardVisible());
    panel.setSettingsVisible(true);
    REQUIRE(panel.isSettingsVisible());

    setParamUnnorm(proc.apvts(), param_ids::kMidiChannel, 4.0f);
    setParamUnnorm(proc.apvts(), param_ids::kTouchSource, 1.0f);
    setParamUnnorm(proc.apvts(), param_ids::kPitchBendMode, 1.0f);
    setParamUnnorm(proc.apvts(), param_ids::kTouchSensitivity, 0.85f);
    setParamUnnorm(proc.apvts(), param_ids::kSyntheTune, -12.5f);

    for (const auto& [w, h] : {std::pair{480, 380}, std::pair{820, 700}})
    {
        editor->setSize(w, h);
        juce::Image frame(juce::Image::RGB, w, h, true);
        juce::Graphics g(frame);
        editor->paintEntireComponent(g, true);
    }
}

TEST_CASE("Audition keyboard ~2.2x sizing, Safe Area margins, header buttons, and keyboard toggle stability", "[plugin][ui]")
{
    const juce::ScopedJuceInitialiser_GUI guiInit;

    DX900MonoSynthProcessor proc;
    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditorAndMakeActive());
    REQUIRE(editor != nullptr);

    auto* dxEditor = dynamic_cast<DX900MonoSynthEditor*>(editor.get());
    REQUIRE(dxEditor != nullptr);
    auto& panel = dxEditor->panel();

    // 1. Keyboard height (~2.2x prior 104px at 980x700 and 68px at 540x460) and default bottom safe area
    editor->setSize(980, 700);
    REQUIRE(panel.auditionKeyboard().getHeight() >= 210);
    REQUIRE(panel.getBottom() - panel.auditionKeyboard().getBottom() >= 20);

    editor->setSize(540, 460);
    REQUIRE(panel.auditionKeyboard().getHeight() >= 140);
    REQUIRE(panel.getBottom() - panel.auditionKeyboard().getBottom() >= 18);

    // 2. Top-right button ergonomics & inset from corner
    editor->setSize(980, 760);
    const auto kbdBtnOn = panel.upperControls().keyboardButtonBounds().translated(
        panel.upperControls().getX(), panel.upperControls().getY());
    const auto setBtnOn = panel.upperControls().settingsButtonBounds().translated(
        panel.upperControls().getX(), panel.upperControls().getY());

    REQUIRE(kbdBtnOn.getHeight() >= 22);
    REQUIRE(setBtnOn.getHeight() >= 22);
    REQUIRE(setBtnOn.getWidth() >= 28);
    REQUIRE(kbdBtnOn.getWidth() >= 36);
    REQUIRE(setBtnOn.getRight() <= panel.getWidth() - 16);
    REQUIRE(setBtnOn.getX() - kbdBtnOn.getRight() >= 8);

    // 3. Keyboard ON -> OFF -> ON preserves stationary header button bounds
    panel.setKeyboardVisible(false);
    REQUIRE_FALSE(panel.isKeyboardVisible());
    const auto kbdBtnOff = panel.upperControls().keyboardButtonBounds().translated(
        panel.upperControls().getX(), panel.upperControls().getY());
    const auto setBtnOff = panel.upperControls().settingsButtonBounds().translated(
        panel.upperControls().getX(), panel.upperControls().getY());
    REQUIRE(kbdBtnOff == kbdBtnOn);
    REQUIRE(setBtnOff == setBtnOn);

    panel.setKeyboardVisible(true);
    REQUIRE(panel.isKeyboardVisible());
    const auto kbdBtnBack = panel.upperControls().keyboardButtonBounds().translated(
        panel.upperControls().getX(), panel.upperControls().getY());
    const auto setBtnBack = panel.upperControls().settingsButtonBounds().translated(
        panel.upperControls().getX(), panel.upperControls().getY());
    REQUIRE(kbdBtnBack == kbdBtnOn);
    REQUIRE(setBtnBack == setBtnOn);

    // 4. Simulated iPad Safe Area insets (top=24, left=0, bottom=20, right=0)
    panel.setSafeAreaInsets(juce::BorderSize<int>(24, 0, 20, 0));
    editor->setSize(1194, 834);
    REQUIRE(panel.upperControls().getY() >= 24);
    REQUIRE(panel.getBottom() - panel.auditionKeyboard().getBottom() >= 30);

    // 5. Render cleanly across all target sizes & keyboard states
    for (const bool kbdVis : {true, false})
    {
        panel.setKeyboardVisible(kbdVis);
        for (const auto& [w, h] : {std::pair{480, 380},
                                   std::pair{540, 460},
                                   std::pair{980, 760},
                                   std::pair{1194, 834},
                                   std::pair{820, 1180}})
        {
            editor->setSize(w, h);
            juce::Image frame(juce::Image::RGB, w, h, true);
            juce::Graphics g(frame);
            editor->paintEntireComponent(g, true);
        }
    }
}

TEST_CASE("UI audition keyboard bridge plays regardless of MIDI channel filter and drives Touch Sensor", "[plugin][audio]")
{
    DX900MonoSynthProcessor proc;
    proc.prepareToPlay(48000.0, 512);

    // Filter external MIDI to Ch 4 while enabling WOW touch effect
    setParamUnnorm(proc.apvts(), param_ids::kMidiChannel, 4.0f);
    setParamUnnorm(proc.apvts(), param_ids::kTouchSource, 1.0f); // Mod Wheel (CC1)
    setParamUnnorm(proc.apvts(), param_ids::kTouchSensitivity, 1.0f);
    setParamUnnorm(proc.apvts(), param_ids::kTouchWow, 1.0f);

    juce::AudioBuffer<float> buf(2, 512);
    juce::MidiBuffer ch1Midi;
    ch1Midi.addEvent(juce::MidiMessage::noteOn(1, 60, static_cast<juce::uint8>(100)), 0);
    proc.processBlock(buf, ch1Midi);
    REQUIRE_FALSE(proc.isGateHigh());
    REQUIRE(proc.lastOutputPeak() == 0.0f);

    // UI audition key should still sound cleanly and engage touch sensor pressure
    proc.setUiAuditionKey(64, 0.90f);
    juce::MidiBuffer emptyMidi;
    buf.clear();
    proc.processBlock(buf, emptyMidi);
    REQUIRE(proc.isGateHigh());
    REQUIRE(proc.activeMidiNote() == 64);
    REQUIRE(proc.lastTouchLevel() > 0.7f);
    REQUIRE(proc.lastOutputPeak() > 0.01f);

    proc.clearUiAuditionKey();
    buf.clear();
    proc.processBlock(buf, emptyMidi);
    REQUIRE_FALSE(proc.isGateHigh());
}

TEST_CASE("Plugin survives pluginval-class host stress: variable block sizes, sample rates, parameter sweeps, and state round-trip", "[plugin][stress]")
{
    DX900MonoSynthProcessor proc;

    // 1. Unique non-empty program names (0..15)
    const int numPrograms = proc.getNumPrograms();
    REQUIRE(numPrograms == 16);
    std::vector<juce::String> progNames;
    for (int p = 0; p < numPrograms; ++p)
    {
        const juce::String name = proc.getProgramName(p);
        REQUIRE(name.isNotEmpty());
        for (const auto& prev : progNames)
        {
            REQUIRE(name != prev);
        }
        progNames.push_back(name);
    }

    // 2. Variable sample rates and odd/power-of-two block sizes
    for (const double sr : {44100.0, 48000.0, 88200.0, 96000.0})
    {
        for (const int bs : {1, 3, 17, 64, 128, 512, 1024})
        {
            proc.prepareToPlay(sr, bs);
            proc.reset();

            juce::AudioBuffer<float> buf(2, bs);
            juce::MidiBuffer midi;
            midi.addEvent(juce::MidiMessage::noteOn(1, 60, static_cast<juce::uint8>(100)), 0);
            midi.addEvent(juce::MidiMessage::channelPressureChange(1, 80), std::max(0, bs - 1));
            buf.clear();
            proc.processBlock(buf, midi);

            for (int c = 0; c < 2; ++c)
            {
                const float* ch = buf.getReadPointer(c);
                for (int i = 0; i < bs; ++i)
                {
                    REQUIRE(std::isfinite(ch[i]));
                    REQUIRE(std::abs(ch[i]) <= 4.0f);
                }
            }

            midi.clear();
            midi.addEvent(juce::MidiMessage::noteOff(1, 60), 0);
            buf.clear();
            proc.processBlock(buf, midi);
            for (int c = 0; c < 2; ++c)
            {
                const float* ch = buf.getReadPointer(c);
                for (int i = 0; i < bs; ++i)
                {
                    REQUIRE(std::isfinite(ch[i]));
                    REQUIRE(std::abs(ch[i]) <= 4.0f);
                }
            }
        }
    }

    // 3. Exhaustive parameter boundary sweep + state round-trip
    proc.prepareToPlay(48000.0, 256);
    const auto& params = proc.getParameters();
    REQUIRE_FALSE(params.isEmpty());

    juce::AudioBuffer<float> sweepBuf(2, 256);
    juce::MidiBuffer holdMidi;
    holdMidi.addEvent(juce::MidiMessage::noteOn(1, 67, static_cast<juce::uint8>(110)), 0);
    proc.processBlock(sweepBuf, holdMidi);

    juce::MidiBuffer emptyMidi;
    for (const float normVal : {0.0f, 0.5f, 1.0f})
    {
        for (auto* p : params)
        {
            p->setValueNotifyingHost(normVal);
        }
        sweepBuf.clear();
        proc.processBlock(sweepBuf, emptyMidi);
        for (int c = 0; c < 2; ++c)
        {
            const float* ch = sweepBuf.getReadPointer(c);
            for (int i = 0; i < 256; ++i)
            {
                REQUIRE(std::isfinite(ch[i]));
                REQUIRE(std::abs(ch[i]) <= 4.0f);
            }
        }
    }

    // Save distinct legal preset state -> overwrite -> restore -> compare
    std::vector<float> expectedNorm;
    expectedNorm.reserve(static_cast<std::size_t>(params.size()));
    for (int idx = 0; idx < params.size(); ++idx)
    {
        auto* p = params[idx];
        const float rawTarget = std::clamp(0.15f + 0.045f * static_cast<float>(idx), 0.0f, 1.0f);
        float snappedNorm = rawTarget;
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*>(p))
        {
            const float denorm = ranged->getNormalisableRange().snapToLegalValue(ranged->convertFrom0to1(rawTarget));
            snappedNorm = ranged->convertTo0to1(denorm);
        }
        p->setValueNotifyingHost(snappedNorm);
        expectedNorm.push_back(p->getValue());
    }

    juce::MemoryBlock stateBlob;
    proc.getStateInformation(stateBlob);
    REQUIRE(stateBlob.getSize() > 0);

    for (auto* p : params)
    {
        p->setValueNotifyingHost(0.0f);
    }
    proc.setStateInformation(stateBlob.getData(), static_cast<int>(stateBlob.getSize()));

    for (int idx = 0; idx < params.size(); ++idx)
    {
        REQUIRE(params[idx]->getValue() == Catch::Approx(expectedNorm[static_cast<std::size_t>(idx)]).margin(1.0e-5f));
    }
}

TEST_CASE("Plugin exposes 7 Sound Effect APVTS parameters, generates audio with no keys held, and renders cleanly", "[plugin][sound_effect]")
{
    DX900MonoSynthProcessor proc;
    proc.prepareToPlay(48000.0, 512);

    // 1. Verify APVTS round-trip for all 7 Sound Effect parameters
    setParamUnnorm(proc.apvts(), param_ids::kSeWind, 1.0f);
    setParamUnnorm(proc.apvts(), param_ids::kSeWave, 0.0f);
    setParamUnnorm(proc.apvts(), param_ids::kSeAstro, 1.0f);
    setParamUnnorm(proc.apvts(), param_ids::kSeThunder, 1.0f);
    setParamUnnorm(proc.apvts(), param_ids::kSeVolume, 0.85f);
    setParamUnnorm(proc.apvts(), param_ids::kSeCutoff, 0.62f);
    setParamUnnorm(proc.apvts(), param_ids::kSeLfoSpeed, 0.28f);

    juce::MemoryBlock state;
    proc.getStateInformation(state);

    DX900MonoSynthProcessor restored;
    restored.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    REQUIRE(restored.apvts().getRawParameterValue(param_ids::kSeWind)->load() > 0.5f);
    REQUIRE(restored.apvts().getRawParameterValue(param_ids::kSeWave)->load() < 0.5f);
    REQUIRE(restored.apvts().getRawParameterValue(param_ids::kSeAstro)->load() > 0.5f);
    REQUIRE(restored.apvts().getRawParameterValue(param_ids::kSeThunder)->load() > 0.5f);
    REQUIRE(restored.apvts().getRawParameterValue(param_ids::kSeVolume)->load() == Catch::Approx(0.85f).margin(1e-3f));
    REQUIRE(restored.apvts().getRawParameterValue(param_ids::kSeCutoff)->load() == Catch::Approx(0.62f).margin(1e-3f));
    REQUIRE(restored.apvts().getRawParameterValue(param_ids::kSeLfoSpeed)->load() == Catch::Approx(0.28f).margin(1e-3f));

    // 2. Enabling kSeWind with zero held MIDI keys renders bounded Sound Effect audio
    setParamUnnorm(proc.apvts(), param_ids::kSeWave, 0.0f);
    setParamUnnorm(proc.apvts(), param_ids::kSeAstro, 0.0f);
    setParamUnnorm(proc.apvts(), param_ids::kSeThunder, 0.0f);
    setParamUnnorm(proc.apvts(), param_ids::kSeWind, 1.0f);

    juce::AudioBuffer<float> buf(2, 512);
    juce::MidiBuffer emptyMidi;
    float onPeak = 0.0f;
    for (int blk = 0; blk < 20; ++blk)
    {
        buf.clear();
        proc.processBlock(buf, emptyMidi);
        const float* ch0 = buf.getReadPointer(0);
        for (int i = 0; i < 512; ++i)
        {
            REQUIRE(std::isfinite(ch0[i]));
            REQUIRE(std::abs(ch0[i]) < 0.95f);
            onPeak = std::max(onPeak, std::abs(ch0[i]));
        }
    }
    REQUIRE(onPeak > 0.01f);

    // Switching OFF decays cleanly to silence within ~2.5s
    setParamUnnorm(proc.apvts(), param_ids::kSeWind, 0.0f);
    float tailPeak = 0.0f;
    for (int blk = 0; blk < 240; ++blk)
    {
        buf.clear();
        proc.processBlock(buf, emptyMidi);
        if (blk >= 230)
        {
            const float* ch0 = buf.getReadPointer(0);
            for (int i = 0; i < 512; ++i)
            {
                tailPeak = std::max(tailPeak, std::abs(ch0[i]));
            }
        }
    }
    REQUIRE(tailPeak < 1.0e-3f);

    // 3. Editor paints cleanly with SE controls toggled at desktop (980x700) and compact (600x380) sizes
    const juce::ScopedJuceInitialiser_GUI guiInit;
    std::unique_ptr<juce::AudioProcessorEditor> editor(proc.createEditorAndMakeActive());
    REQUIRE(editor != nullptr);
    setParamUnnorm(proc.apvts(), param_ids::kSeWind, 1.0f);
    setParamUnnorm(proc.apvts(), param_ids::kSeAstro, 1.0f);
    for (const auto& sz : {std::pair<int, int>{980, 700}, std::pair<int, int>{600, 380}})
    {
        editor->setSize(sz.first, sz.second);
        juce::Image frame(juce::Image::RGB, sz.first, sz.second, true);
        juce::Graphics g(frame);
        editor->paintEntireComponent(g, true);
    }
}
