// Single-row mechanical push-latch switch bank for TOUCH EFFECT (5) and EFFECT (3)
// matching the DX900/DX1900 front panel (non-illuminated, height-coded ON/OFF).
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>
#include <vector>

namespace dx900::synth::ui
{

class EffectSwitchBank final : public juce::Component
{
public:
    static constexpr double kSkirtOffRatio = 0.240;
    static constexpr double kLatchTravelRatio = 0.125;
    static constexpr double kPressExtraRatio = 0.035;

    enum class SwitchColor
    {
        White,
        Black,
        Green
    };

    struct SwitchSpec
    {
        const char* paramId;
        const char* label;
        SwitchColor color;
    };

    EffectSwitchBank(juce::AudioProcessorValueTreeState& apvts,
                     std::vector<SwitchSpec> specs);
    ~EffectSwitchBank() override = default;

    void paint(juce::Graphics& g) override;
    void resized() override;

    void mouseMove(const juce::MouseEvent& e) override;
    void mouseExit(const juce::MouseEvent& e) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;

    int switchCount() const noexcept { return static_cast<int>(items_.size()); }
    bool isSwitchOn(int index) const noexcept;
    juce::Rectangle<int> getRowBounds() const noexcept { return rowBounds_; }
    int getCellSize() const noexcept { return cellSize_; }
    int getBezelPad() const noexcept { return bezelPad_; }

    static int bezelPadForCell(int cellSize) noexcept;
    static int skirtHeightForCell(int cellSize) noexcept;

private:
    struct SwitchItem
    {
        SwitchSpec spec{};
        bool isOn = false;
        std::unique_ptr<juce::ParameterAttachment> attachment;
    };

    int hitTestSlot(juce::Point<int> pos) const noexcept;
    juce::Rectangle<int> slotBounds(int index) const noexcept;
    void paintSwitchCap(juce::Graphics& g,
                        int index,
                        const SwitchItem& item,
                        juce::Rectangle<int> bounds,
                        bool isHovered,
                        bool isPressed) const;

    juce::AudioProcessorValueTreeState& apvts_;
    std::vector<SwitchItem> items_;

    int hoveredSlot_ = -1;
    int pressedSlot_ = -1;

    juce::Rectangle<int> rowBounds_;
    int cellSize_ = 0;
    int skirtOffH_ = 0;
    int bezelPad_ = 2;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(EffectSwitchBank)
};

} // namespace dx900::synth::ui
