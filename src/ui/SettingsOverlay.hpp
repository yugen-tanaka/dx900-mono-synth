#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>

namespace dx900::synth::ui
{

class SettingsOverlay final : public juce::Component
{
public:
    explicit SettingsOverlay(juce::AudioProcessorValueTreeState& apvts,
                             std::function<void()> onDismiss);
    ~SettingsOverlay() override;

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& e) override;

    void setSafeAreaInsets(juce::BorderSize<int> insets);

private:
    class CloseIconButton final : public juce::Button
    {
    public:
        CloseIconButton() : juce::Button("Close Settings") {}
        ~CloseIconButton() override = default;

        void paintButton(juce::Graphics& g,
                         bool shouldDrawButtonAsHighlighted,
                         bool shouldDrawButtonAsDown) override;

    private:
        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CloseIconButton)
    };

    class SettingsLookAndFeel final : public juce::LookAndFeel_V4
    {
    public:
        SettingsLookAndFeel();

        void drawComboBox(juce::Graphics& g,
                          int width,
                          int height,
                          bool isButtonDown,
                          int buttonX,
                          int buttonY,
                          int buttonW,
                          int buttonH,
                          juce::ComboBox& box) override;

        void drawLinearSlider(juce::Graphics& g,
                              int x,
                              int y,
                              int width,
                              int height,
                              float sliderPos,
                              float minSliderPos,
                              float maxSliderPos,
                              juce::Slider::SliderStyle style,
                              juce::Slider& slider) override;
    };

    void populateChoiceBox(juce::ComboBox& box, const juce::String& paramId);
    void configureSlider(juce::Slider& slider,
                         juce::Label& readout,
                         bool isPercent);

    juce::AudioProcessorValueTreeState& apvts_;
    std::function<void()> onDismiss_;

    // Declared before child widgets so LookAndFeel outlives them safely
    SettingsLookAndFeel lnf_;

    juce::Rectangle<int> cardBounds_;
    juce::Rectangle<int> headerBounds_;
    juce::BorderSize<int> safeInsets_{};

    CloseIconButton closeButton_;

    juce::Label midiChannelLabel_{{}, "MIDI INPUT CHANNEL"};
    juce::ComboBox midiChannelBox_;

    juce::Label touchSourceLabel_{{}, "TOUCH INPUT SOURCE"};
    juce::ComboBox touchSourceBox_;

    juce::Label pitchBendLabel_{{}, "PITCH BEND WHEEL"};
    juce::ComboBox pitchBendBox_;

    juce::Label touchSensLabel_{{}, "TOUCH SENSITIVITY"};
    juce::Slider touchSensSlider_;
    juce::Label touchSensValue_;

    juce::Label syntheTuneLabel_{{}, "SYNTHE TUNE"};
    juce::Slider syntheTuneSlider_;
    juce::Label syntheTuneValue_;

    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> midiChannelAtt_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> touchSourceAtt_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> pitchBendAtt_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> touchSensAtt_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> syntheTuneAtt_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SettingsOverlay)
};

} // namespace dx900::synth::ui
