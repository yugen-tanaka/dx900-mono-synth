// JUCE APVTS parameter IDs, layout, and lock-free cached readers for DX900 Mono Synth.
#pragma once

#include "dsp/DX900MonoSynthTypes.hpp"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <memory>
#include <vector>

namespace dx900::synth::plugin
{

namespace param_ids
{
inline constexpr const char* kVoice = "voice";
inline constexpr const char* kHold = "hold";
inline constexpr const char* kRepeat = "repeat";
inline constexpr const char* kSustain = "sustain";

inline constexpr const char* kTouchUp = "touch_up";
inline constexpr const char* kTouchDown = "touch_down";
inline constexpr const char* kTouchVibrato = "touch_vibrato";
inline constexpr const char* kTouchWow = "touch_wow";
inline constexpr const char* kTouchGrowl = "touch_growl";

inline constexpr const char* kTranspose = "transpose";
inline constexpr const char* kPortamento = "portamento";
inline constexpr const char* kBrilliance = "brilliance";
inline constexpr const char* kVolume = "volume";
inline constexpr const char* kTouchSensitivity = "touch_sensitivity";
inline constexpr const char* kSyntheTune = "synthe_tune";

inline constexpr const char* kMidiChannel = "midi_channel";
inline constexpr const char* kTouchSource = "touch_source";
inline constexpr const char* kPitchBendMode = "pitch_bend_mode";

inline constexpr const char* kSeWind = "se_wind";
inline constexpr const char* kSeWave = "se_wave";
inline constexpr const char* kSeAstro = "se_astro";
inline constexpr const char* kSeThunder = "se_thunder";
inline constexpr const char* kSeVolume = "se_volume";
inline constexpr const char* kSeCutoff = "se_cutoff";
inline constexpr const char* kSeLfoSpeed = "se_lfo_speed";
} // namespace param_ids

inline juce::StringArray makeVoiceChoices()
{
    juce::StringArray choices;
    for (std::size_t i = 0; i < dsp::kNumVoices; ++i)
    {
        choices.add(dsp::voiceName(static_cast<dsp::VoiceId>(i)));
    }
    return choices;
}

inline juce::StringArray makeMidiChannelChoices()
{
    juce::StringArray choices;
    choices.add("Omni");
    for (int ch = 1; ch <= 16; ++ch)
    {
        choices.add("Ch " + juce::String(ch));
    }
    return choices;
}

inline juce::AudioProcessorValueTreeState::ParameterLayout createDX900MonoSynthParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{param_ids::kVoice, 1}, "Voice", makeVoiceChoices(), 0));
    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{param_ids::kHold, 1}, "Hold", false));
    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{param_ids::kRepeat, 1}, "Repeat", false));
    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{param_ids::kSustain, 1}, "Sustain", false));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{param_ids::kTouchUp, 1}, "Touch Up", false));
    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{param_ids::kTouchDown, 1}, "Touch Down", false));
    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{param_ids::kTouchVibrato, 1}, "Touch Vibrato", false));
    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{param_ids::kTouchWow, 1}, "Touch Wow", false));
    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{param_ids::kTouchGrowl, 1}, "Touch Growl", false));

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{param_ids::kTranspose, 1},
        "Transpose",
        juce::StringArray{"Down (-1 Oct)", "Neutral", "Up (+1 Oct)"},
        1));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{param_ids::kPortamento, 1},
        "Portamento",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f),
        0.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{param_ids::kBrilliance, 1},
        "Brilliance",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f),
        0.5f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{param_ids::kVolume, 1},
        "Volume",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f),
        0.8f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{param_ids::kTouchSensitivity, 1},
        "Touch Sensitivity",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f),
        0.75f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{param_ids::kSyntheTune, 1},
        "Synthe Tune",
        juce::NormalisableRange<float>(-50.0f, 50.0f, 0.1f),
        0.0f));

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{param_ids::kMidiChannel, 1},
        "MIDI Channel",
        makeMidiChannelChoices(),
        0)); // 0 = Omni, 1..16 = Ch 1..16
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{param_ids::kTouchSource, 1},
        "Touch Input Source",
        juce::StringArray{"Aftertouch", "Mod Wheel (CC1)", "Aftertouch + Mod Wheel"},
        2));
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{param_ids::kPitchBendMode, 1},
        "Pitch Bend Mode",
        juce::StringArray{
            juce::String("Touch Up/Down"),
            juce::String(juce::CharPointer_UTF8("Pitch Bend (\xc2\xb1" "2 st)")),
            juce::String("Off")},
        0));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{param_ids::kSeWind, 1}, "Sound Effect Wind", false));
    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{param_ids::kSeWave, 1}, "Sound Effect Wave", false));
    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{param_ids::kSeAstro, 1}, "Sound Effect Astro", false));
    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{param_ids::kSeThunder, 1}, "Sound Effect Thunder", false));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{param_ids::kSeVolume, 1},
        "Sound Effect Volume",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f),
        0.70f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{param_ids::kSeCutoff, 1},
        "Sound Effect Cut Off",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f),
        0.50f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{param_ids::kSeLfoSpeed, 1},
        "Sound Effect L.F.O. Speed",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f),
        0.35f));

    return {params.begin(), params.end()};
}

struct CachedDX900MonoSynthParams
{
    std::atomic<float>* voice = nullptr;
    std::atomic<float>* hold = nullptr;
    std::atomic<float>* repeat = nullptr;
    std::atomic<float>* sustain = nullptr;

    std::atomic<float>* touchUp = nullptr;
    std::atomic<float>* touchDown = nullptr;
    std::atomic<float>* touchVibrato = nullptr;
    std::atomic<float>* touchWow = nullptr;
    std::atomic<float>* touchGrowl = nullptr;

    std::atomic<float>* transpose = nullptr;
    std::atomic<float>* portamento = nullptr;
    std::atomic<float>* brilliance = nullptr;
    std::atomic<float>* volume = nullptr;
    std::atomic<float>* touchSensitivity = nullptr;
    std::atomic<float>* syntheTune = nullptr;

    std::atomic<float>* midiChannel = nullptr;
    std::atomic<float>* touchSource = nullptr;
    std::atomic<float>* pitchBendMode = nullptr;

    std::atomic<float>* seWind = nullptr;
    std::atomic<float>* seWave = nullptr;
    std::atomic<float>* seAstro = nullptr;
    std::atomic<float>* seThunder = nullptr;
    std::atomic<float>* seVolume = nullptr;
    std::atomic<float>* seCutoff = nullptr;
    std::atomic<float>* seLfoSpeed = nullptr;

    void bind(juce::AudioProcessorValueTreeState& apvts) noexcept
    {
        voice = apvts.getRawParameterValue(param_ids::kVoice);
        hold = apvts.getRawParameterValue(param_ids::kHold);
        repeat = apvts.getRawParameterValue(param_ids::kRepeat);
        sustain = apvts.getRawParameterValue(param_ids::kSustain);

        touchUp = apvts.getRawParameterValue(param_ids::kTouchUp);
        touchDown = apvts.getRawParameterValue(param_ids::kTouchDown);
        touchVibrato = apvts.getRawParameterValue(param_ids::kTouchVibrato);
        touchWow = apvts.getRawParameterValue(param_ids::kTouchWow);
        touchGrowl = apvts.getRawParameterValue(param_ids::kTouchGrowl);

        transpose = apvts.getRawParameterValue(param_ids::kTranspose);
        portamento = apvts.getRawParameterValue(param_ids::kPortamento);
        brilliance = apvts.getRawParameterValue(param_ids::kBrilliance);
        volume = apvts.getRawParameterValue(param_ids::kVolume);
        touchSensitivity = apvts.getRawParameterValue(param_ids::kTouchSensitivity);
        syntheTune = apvts.getRawParameterValue(param_ids::kSyntheTune);

        midiChannel = apvts.getRawParameterValue(param_ids::kMidiChannel);
        touchSource = apvts.getRawParameterValue(param_ids::kTouchSource);
        pitchBendMode = apvts.getRawParameterValue(param_ids::kPitchBendMode);

        seWind = apvts.getRawParameterValue(param_ids::kSeWind);
        seWave = apvts.getRawParameterValue(param_ids::kSeWave);
        seAstro = apvts.getRawParameterValue(param_ids::kSeAstro);
        seThunder = apvts.getRawParameterValue(param_ids::kSeThunder);
        seVolume = apvts.getRawParameterValue(param_ids::kSeVolume);
        seCutoff = apvts.getRawParameterValue(param_ids::kSeCutoff);
        seLfoSpeed = apvts.getRawParameterValue(param_ids::kSeLfoSpeed);
    }

    dsp::SynthPanelState readPanelState() const noexcept
    {
        dsp::SynthPanelState s{};
        const int vIdx = voice ? static_cast<int>(voice->load(std::memory_order_relaxed) + 0.5f) : 0;
        s.voice = static_cast<dsp::VoiceId>(
            std::clamp(vIdx, 0, static_cast<int>(dsp::kNumVoices) - 1));
        s.hold = hold && hold->load(std::memory_order_relaxed) >= 0.5f;
        s.repeat = repeat && repeat->load(std::memory_order_relaxed) >= 0.5f;
        s.sustain = sustain && sustain->load(std::memory_order_relaxed) >= 0.5f;

        s.touchUp = touchUp && touchUp->load(std::memory_order_relaxed) >= 0.5f;
        s.touchDown = touchDown && touchDown->load(std::memory_order_relaxed) >= 0.5f;
        s.touchVibrato = touchVibrato && touchVibrato->load(std::memory_order_relaxed) >= 0.5f;
        s.touchWow = touchWow && touchWow->load(std::memory_order_relaxed) >= 0.5f;
        s.touchGrowl = touchGrowl && touchGrowl->load(std::memory_order_relaxed) >= 0.5f;

        const int trIdx = transpose ? static_cast<int>(transpose->load(std::memory_order_relaxed) + 0.5f) : 1;
        s.transpose = static_cast<dsp::TransposeMode>(std::clamp(trIdx, 0, 2) - 1);

        s.portamento = portamento ? static_cast<double>(portamento->load(std::memory_order_relaxed)) : 0.0;
        s.brilliance = brilliance ? static_cast<double>(brilliance->load(std::memory_order_relaxed)) : 0.5;
        s.volume = volume ? static_cast<double>(volume->load(std::memory_order_relaxed)) : 0.8;
        s.touchSensitivity = touchSensitivity ? static_cast<double>(touchSensitivity->load(std::memory_order_relaxed)) : 0.75;
        s.syntheTuneCents = syntheTune ? static_cast<double>(syntheTune->load(std::memory_order_relaxed)) : 0.0;

        s.soundEffect.wind = seWind && seWind->load(std::memory_order_relaxed) >= 0.5f;
        s.soundEffect.wave = seWave && seWave->load(std::memory_order_relaxed) >= 0.5f;
        s.soundEffect.astro = seAstro && seAstro->load(std::memory_order_relaxed) >= 0.5f;
        s.soundEffect.thunder = seThunder && seThunder->load(std::memory_order_relaxed) >= 0.5f;
        s.soundEffect.volume = seVolume ? static_cast<double>(seVolume->load(std::memory_order_relaxed)) : 0.70;
        s.soundEffect.cutoff = seCutoff ? static_cast<double>(seCutoff->load(std::memory_order_relaxed)) : 0.50;
        s.soundEffect.lfoSpeed = seLfoSpeed ? static_cast<double>(seLfoSpeed->load(std::memory_order_relaxed)) : 0.35;
        return s;
    }

    int readMidiChannelFilter() const noexcept
    {
        const int raw = midiChannel ? static_cast<int>(midiChannel->load(std::memory_order_relaxed) + 0.5f) : 0;
        return std::clamp(raw, 0, 16); // 0 = Omni, 1..16 = specific MIDI channel
    }

    dsp::TouchSourceMode readTouchSourceMode() const noexcept
    {
        const int raw = touchSource ? static_cast<int>(touchSource->load(std::memory_order_relaxed) + 0.5f) : 2;
        return static_cast<dsp::TouchSourceMode>(std::clamp(raw, 0, 2));
    }

    dsp::PitchBendMode readPitchBendMode() const noexcept
    {
        const int raw = pitchBendMode ? static_cast<int>(pitchBendMode->load(std::memory_order_relaxed) + 0.5f) : 0;
        return static_cast<dsp::PitchBendMode>(std::clamp(raw, 0, 2));
    }
};

} // namespace dx900::synth::plugin
