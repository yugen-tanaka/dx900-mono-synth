#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <vector>

namespace dx900::synth::ui
{

class SoloAuditionKeyboard final : public juce::Component
{
public:
    using KeyStateCallback = std::function<void(int midiNote, float touchPressure01)>;

    SoloAuditionKeyboard() = default;
    ~SoloAuditionKeyboard() override = default;

    void paint(juce::Graphics& g) override;
    void resized() override;

    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;

    void setKeyStateCallback(KeyStateCallback callback);
    void setHorizontalSafeInsets(int leftInset, int rightInset);

    int currentOctaveCount() const noexcept { return octaveCount_; }
    int startMidiNote() const noexcept { return startMidiNote_; }
    int endMidiNote() const noexcept { return endMidiNote_; }
    int pressedMidiNote() const noexcept { return pressedMidiNote_; }
    float touchPressure01() const noexcept { return touchPressure_; }
    bool isKeyPressed(int midiNote) const noexcept { return pressedMidiNote_ == midiNote; }

    juce::Rectangle<float> keybedBounds() const noexcept { return keybedBounds_; }
    float leftCheekWidth() const noexcept { return leftCheekW_; }
    float rightCheekWidth() const noexcept { return rightCheekW_; }

private:
    struct KeyRect
    {
        int midiNote = 48;
        bool isBlack = false;
        juce::Rectangle<float> bounds;
    };

    void rebuildLayout();
    int hitTestMidiNote(juce::Point<float> pos) const noexcept;
    void updateInteraction(juce::Point<float> pos, bool isInitialPress);

    KeyStateCallback onKeyStateChanged_{};

    int startMidiNote_ = 48; // C3
    int endMidiNote_ = 84;   // C6 (37 keys max, switches to C3-C5 = 25 keys on narrow panes)
    int octaveCount_ = 3;

    int pressedMidiNote_ = -1;
    float pressStartY_ = 0.0f;
    float touchPressure_ = 0.0f;

    int leftSafeInset_ = 0;
    int rightSafeInset_ = 0;
    float leftCheekW_ = 0.0f;
    float rightCheekW_ = 0.0f;

    juce::Rectangle<float> keybedBounds_;
    std::vector<KeyRect> whiteKeys_;
    std::vector<KeyRect> blackKeys_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SoloAuditionKeyboard)
};

} // namespace dx900::synth::ui
