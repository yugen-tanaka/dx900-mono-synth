// 2x8 16-voice illuminated pushbutton matrix matching the DX900/DX1900 hardware.
#pragma once

#include "dsp/DX900MonoSynthTypes.hpp"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <memory>

namespace dx900::synth::ui
{

class VoiceMatrixBank final : public juce::Component
{
public:
    static constexpr int kColumns = 8;
    static constexpr int kRows = 2;
    static constexpr std::size_t kButtonCount = dsp::kNumVoices;

    enum class CapColor
    {
        Red,
        White,
        Yellow
    };

    struct ButtonSpec
    {
        dsp::VoiceId voiceId;
        const char* label;
        CapColor color;
    };

    explicit VoiceMatrixBank(juce::AudioProcessorValueTreeState& apvts);
    ~VoiceMatrixBank() override = default;

    void paint(juce::Graphics& g) override;
    void resized() override;

    void mouseMove(const juce::MouseEvent& e) override;
    void mouseExit(const juce::MouseEvent& e) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;

    dsp::VoiceId activeVoice() const noexcept { return activeVoice_; }
    juce::Rectangle<int> getMatrixBounds() const noexcept { return matrixBounds_; }
    int getBezelPad() const noexcept { return bezelPad_; }

    static const std::array<ButtonSpec, kButtonCount>& buttonSpecs() noexcept;

private:
    int hitTestSlot(juce::Point<int> pos) const noexcept;
    juce::Rectangle<int> slotBounds(int slotIndex) const noexcept;
    void handleVoiceParamChanged(float newDenormalisedValue) noexcept;
    void paintButtonCap(juce::Graphics& g,
                        int slotIndex,
                        const ButtonSpec& spec,
                        juce::Rectangle<int> bounds,
                        bool isOn,
                        bool isHovered,
                        bool isPressed) const;

    juce::AudioProcessorValueTreeState& apvts_;
    std::unique_ptr<juce::ParameterAttachment> voiceAttachment_;

    dsp::VoiceId activeVoice_ = dsp::VoiceId::Trombone;
    int hoveredSlot_ = -1;
    int pressedSlot_ = -1;

    juce::Rectangle<int> matrixBounds_;
    int cellSize_ = 0;
    int bezelPad_ = 2;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(VoiceMatrixBank)
};

} // namespace dx900::synth::ui
