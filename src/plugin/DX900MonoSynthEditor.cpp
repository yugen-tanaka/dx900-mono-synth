#include "plugin/DX900MonoSynthEditor.hpp"
#include "ui/DX900Theme.hpp"

#include <algorithm>

namespace dx900::synth::plugin
{

DX900MonoSynthEditor::DX900MonoSynthEditor(DX900MonoSynthProcessor& procRef)
    : AudioProcessorEditor(&procRef),
      processor_(procRef),
      panel_(procRef.apvts(),
             [&procRef](int midiNote, float touchPressure01)
             {
                 procRef.setUiAuditionKey(midiNote, touchPressure01);
             })
{
    (void)processor_;
    addAndMakeVisible(panel_);
#if JUCE_IOS
    setResizable(true, false);
#else
    setResizable(true, true);
#endif
    setResizeLimits(480, 380, 1920, 1400);
    setSize(980, 760);
}

void DX900MonoSynthEditor::paint(juce::Graphics& g)
{
    g.fillAll(ui::theme::panelBackground());
}

void DX900MonoSynthEditor::updateSafeAreaInsets()
{
    if (!isShowing())
    {
        return;
    }

    const auto screenBounds = getScreenBounds();
    if (screenBounds.isEmpty())
    {
        return;
    }

    const auto* display = juce::Desktop::getInstance().getDisplays().getDisplayForRect(screenBounds);
    if (display == nullptr)
    {
        return;
    }

    const auto safeRect = display->safeAreaInsets.subtractedFrom(display->userBounds.toNearestInt());
    if (safeRect.isEmpty())
    {
        return;
    }

    const int top = std::max(0, safeRect.getY() - screenBounds.getY());
    const int left = std::max(0, safeRect.getX() - screenBounds.getX());
    const int bottom = std::max(0, screenBounds.getBottom() - safeRect.getBottom());
    const int right = std::max(0, screenBounds.getRight() - safeRect.getRight());
    panel_.setSafeAreaInsets(juce::BorderSize<int>(top, left, bottom, right));
}

void DX900MonoSynthEditor::resized()
{
    updateSafeAreaInsets();
    panel_.setBounds(getLocalBounds());
}

void DX900MonoSynthEditor::parentHierarchyChanged()
{
    updateSafeAreaInsets();
}

void DX900MonoSynthEditor::moved()
{
    updateSafeAreaInsets();
}

} // namespace dx900::synth::plugin
