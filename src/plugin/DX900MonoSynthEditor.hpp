#pragma once

#include "plugin/DX900MonoSynthProcessor.hpp"
#include "ui/DX900MonoSynthPanel.hpp"

#include <juce_audio_processors/juce_audio_processors.h>

namespace dx900::synth::plugin
{

class DX900MonoSynthEditor final : public juce::AudioProcessorEditor
{
public:
    explicit DX900MonoSynthEditor(DX900MonoSynthProcessor& procRef);
    ~DX900MonoSynthEditor() override = default;

    void paint(juce::Graphics& g) override;
    void resized() override;
    void parentHierarchyChanged() override;
    void moved() override;

    ui::DX900MonoSynthPanel& panel() noexcept { return panel_; }
    const ui::DX900MonoSynthPanel& panel() const noexcept { return panel_; }

private:
    void updateSafeAreaInsets();

    DX900MonoSynthProcessor& processor_;
    ui::DX900MonoSynthPanel panel_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DX900MonoSynthEditor)
};

} // namespace dx900::synth::plugin
