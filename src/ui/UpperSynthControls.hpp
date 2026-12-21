// Upper black control strip for DX900/DX1900 Sound Effect & Synthesizer sections:
//   Left (SOUND EFFECT):
//     - VOLUME (Orange groove), 2x2 illuminated cobalt-blue SW-51 buttons (WIND/WAVE/ASTRO/THUNDER),
//       CUT OFF (White groove, sub-label HIGH), L.F.O. SPEED (White groove, sub-label FAST)
//   Right (SYNTHESIZER):
//     - 3-position metal bat-handle TRANSPOSE lever (UP / N / DOWN)
//     - 3 inverted vertical faders: VOLUME (Orange), BRILLIANCE / BRIGHT (Yellow), PORTAMENTO / LONG (White)
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <functional>
#include <memory>

namespace dx900::synth::ui
{

class TransposeLeverSwitch final : public juce::Component
{
public:
    explicit TransposeLeverSwitch(juce::AudioProcessorValueTreeState& apvts);
    ~TransposeLeverSwitch() override = default;

    void paint(juce::Graphics& g) override;
    void resized() override;

    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;

    int positionIndex() const noexcept { return positionIndex_; } // 0=Down, 1=Neutral, 2=Up

private:
    void setPositionFromY(int y) noexcept;
    void commitPosition(int newPos) noexcept;

    juce::AudioProcessorValueTreeState& apvts_;
    std::unique_ptr<juce::ParameterAttachment> attachment_;
    int positionIndex_ = 1; // Neutral

    juce::Rectangle<float> slotBounds_;
    juce::Rectangle<float> labelBounds_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TransposeLeverSwitch)
};

class VerticalFaderControl final : public juce::Component
{
public:
    VerticalFaderControl(juce::AudioProcessorValueTreeState& apvts,
                         const char* paramId,
                         juce::String mainLabel,
                         juce::String bottomRightSubLabel,
                         juce::Colour grooveColour,
                         float defaultValue);
    ~VerticalFaderControl() override = default;

    void paint(juce::Graphics& g) override;
    void resized() override;

    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent& e) override;
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;

    float value01() const noexcept { return value01_; }

private:
    float yToValue01(float y) const noexcept;

    juce::AudioProcessorValueTreeState& apvts_;
    std::unique_ptr<juce::ParameterAttachment> attachment_;

    juce::String mainLabel_;
    juce::String subLabel_;
    juce::Colour grooveColour_;
    float defaultValue_ = 0.5f;
    float value01_ = 0.5f;
    bool isDragging_ = false;

    juce::Rectangle<float> trackBounds_;
    juce::Rectangle<float> mainLabelBounds_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(VerticalFaderControl)
};

class HeaderIconButton final : public juce::Button
{
public:
    enum class IconKind
    {
        Keyboard,
        Gear
    };

    explicit HeaderIconButton(IconKind kind, const juce::String& name);
    ~HeaderIconButton() override = default;

    void setActive(bool active) noexcept;
    bool isActive() const noexcept { return active_; }

    void paintButton(juce::Graphics& g,
                     bool shouldDrawButtonAsHighlighted,
                     bool shouldDrawButtonAsDown) override;

private:
    IconKind kind_;
    bool active_ = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(HeaderIconButton)
};

class SoundEffectVoiceBank final : public juce::Component
{
public:
    explicit SoundEffectVoiceBank(juce::AudioProcessorValueTreeState& apvts);
    ~SoundEffectVoiceBank() override = default;

    void paint(juce::Graphics& g) override;
    void resized() override;

    void mouseMove(const juce::MouseEvent& e) override;
    void mouseExit(const juce::MouseEvent& e) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;

    juce::Rectangle<int> getMatrixBounds() const noexcept { return matrixBounds_; }
    bool isSlotOn(int slotIndex) const noexcept;

private:
    struct SlotState
    {
        const char* paramId = "";
        const char* label = "";
        bool isOn = false;
        std::unique_ptr<juce::ParameterAttachment> attachment;
    };

    int hitTestSlot(juce::Point<int> pos) const noexcept;
    juce::Rectangle<int> slotBounds(int slotIndex) const noexcept;
    void paintButtonCap(juce::Graphics& g,
                        const SlotState& slot,
                        juce::Rectangle<int> bounds,
                        bool isHovered,
                        bool isPressed) const;

    std::array<SlotState, 4> slots_{};
    juce::Rectangle<int> matrixBounds_;
    int cellW_ = 0;
    int cellH_ = 0;
    int bezelPad_ = 2;
    int hoveredSlot_ = -1;
    int pressedSlot_ = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SoundEffectVoiceBank)
};

class UpperSynthControls final : public juce::Component
{
public:
    explicit UpperSynthControls(juce::AudioProcessorValueTreeState& apvts);
    ~UpperSynthControls() override = default;

    void paint(juce::Graphics& g) override;
    void resized() override;

    void setContentHorizontalRange(int leftX, int rightX) noexcept;
    void setHorizontalSafeInsets(int leftInset, int rightInset) noexcept;

    void setOnToggleKeyboard(std::function<void()> callback);
    void setOnToggleSettings(std::function<void()> callback);
    void setKeyboardShown(bool shown) noexcept;
    void setSettingsOpen(bool open) noexcept;

    float headerHeight() const noexcept { return headerHeight_; }
    juce::Rectangle<int> keyboardButtonBounds() const noexcept { return keyboardButton_.getBounds(); }
    juce::Rectangle<int> settingsButtonBounds() const noexcept { return settingsButton_.getBounds(); }

private:
    VerticalFaderControl seVolumeFader_;
    SoundEffectVoiceBank seVoiceBank_;
    VerticalFaderControl seCutoffFader_;
    VerticalFaderControl seLfoSpeedFader_;

    TransposeLeverSwitch transposeSwitch_;
    VerticalFaderControl volumeFader_;
    VerticalFaderControl brillianceFader_;
    VerticalFaderControl portamentoFader_;
    HeaderIconButton keyboardButton_;
    HeaderIconButton settingsButton_;

    std::function<void()> onToggleKeyboard_{};
    std::function<void()> onToggleSettings_{};

    int contentLeftX_ = -1;
    int contentRightX_ = -1;
    int leftSafeInset_ = 0;
    int rightSafeInset_ = 0;
    int seLeftX_ = 20;
    int seRightX_ = 480;
    int synLeftX_ = 496;
    int synRightX_ = 960;
    int sectionDividerX_ = 488;
    float headerHeight_ = 32.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(UpperSynthControls)
};

} // namespace dx900::synth::ui
