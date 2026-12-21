// Native C++ JUCE 8 front-panel component for DX900 Mono Synth.
#pragma once

#include "ui/EffectSwitchBank.hpp"
#include "ui/SettingsOverlay.hpp"
#include "ui/SoloAuditionKeyboard.hpp"
#include "ui/UpperSynthControls.hpp"
#include "ui/VoiceMatrixBank.hpp"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

namespace dx900::synth::ui
{

class DX900MonoSynthPanel final : public juce::Component
{
public:
    using AuditionKeyCallback = SoloAuditionKeyboard::KeyStateCallback;

    explicit DX900MonoSynthPanel(juce::AudioProcessorValueTreeState& apvts,
                                 AuditionKeyCallback auditionCallback = {});
    ~DX900MonoSynthPanel() override = default;

    void paint(juce::Graphics& g) override;
    void resized() override;

    void setKeyboardVisible(bool visible);
    bool isKeyboardVisible() const noexcept { return keyboardVisible_; }

    void setSettingsVisible(bool visible);
    bool isSettingsVisible() const noexcept { return settingsVisible_; }

    void setSafeAreaInsets(juce::BorderSize<int> insets);
    juce::BorderSize<int> safeAreaInsets() const noexcept { return osSafeInsets_; }
    juce::BorderSize<int> effectiveSafeAreaInsets() const noexcept { return effectiveSafeInsets_; }

    VoiceMatrixBank& voiceMatrixBank() noexcept { return voiceBank_; }
    const VoiceMatrixBank& voiceMatrixBank() const noexcept { return voiceBank_; }

    EffectSwitchBank& touchEffectBank() noexcept { return touchEffectBank_; }
    const EffectSwitchBank& touchEffectBank() const noexcept { return touchEffectBank_; }

    EffectSwitchBank& effectBank() noexcept { return effectBank_; }
    const EffectSwitchBank& effectBank() const noexcept { return effectBank_; }

    UpperSynthControls& upperControls() noexcept { return upperControls_; }
    const UpperSynthControls& upperControls() const noexcept { return upperControls_; }

    SoloAuditionKeyboard& auditionKeyboard() noexcept { return auditionKeyboard_; }
    const SoloAuditionKeyboard& auditionKeyboard() const noexcept { return auditionKeyboard_; }

    SettingsOverlay& settingsOverlay() noexcept { return settingsOverlay_; }
    const SettingsOverlay& settingsOverlay() const noexcept { return settingsOverlay_; }

private:
    static void drawSectionRule(juce::Graphics& g,
                                juce::Rectangle<int> rowInPanel,
                                int bezelPad,
                                float cellSize,
                                const juce::String& title);

    juce::AudioProcessorValueTreeState& apvts_;
    AuditionKeyCallback auditionCallback_{};
    UpperSynthControls upperControls_;
    VoiceMatrixBank voiceBank_;
    EffectSwitchBank touchEffectBank_;
    EffectSwitchBank effectBank_;
    SoloAuditionKeyboard auditionKeyboard_;
    SettingsOverlay settingsOverlay_;

    bool keyboardVisible_ = true;
    bool settingsVisible_ = false;
    juce::BorderSize<int> osSafeInsets_{};
    juce::BorderSize<int> effectiveSafeInsets_{};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DX900MonoSynthPanel)
};

} // namespace dx900::synth::ui
