#pragma once

#include "dsp/DX900MonoSynthEngine.hpp"
#include "plugin/DX900MonoSynthParams.hpp"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>

namespace dx900::synth::plugin
{

class DX900MonoSynthProcessor final : public juce::AudioProcessor
{
public:
    DX900MonoSynthProcessor();
    ~DX900MonoSynthProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "DX900 Mono Synth"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 7.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int index, const juce::String& newName) override;

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& apvts() noexcept { return apvts_; }

    // Lock-free on-screen audition keyboard bridge (UI thread -> audio thread)
    void setUiAuditionKey(int midiNote, float touchPressure01) noexcept;
    void clearUiAuditionKey() noexcept;

    // Inspection helpers for tests and UI telemetry
    int activeHeldNoteCount() const noexcept { return heldNoteCount_.load(std::memory_order_relaxed); }
    float lastAftertouch() const noexcept { return telAftertouch_.load(std::memory_order_relaxed); }
    float lastModWheel() const noexcept { return telModWheel_.load(std::memory_order_relaxed); }
    float lastPitchBend() const noexcept { return telPitchBend_.load(std::memory_order_relaxed); }
    bool isGateHigh() const noexcept { return telGateHigh_.load(std::memory_order_relaxed); }
    int activeMidiNote() const noexcept { return telActiveMidiNote_.load(std::memory_order_relaxed); }
    float lastOutputPeak() const noexcept { return telOutputPeak_.load(std::memory_order_relaxed); }
    float lastTouchLevel() const noexcept { return telTouchLevel_.load(std::memory_order_relaxed); }

private:
    void clearInputAndTelemetry() noexcept;
    void handleMidiMessage(const juce::MidiMessage& msg, int channelFilter) noexcept;
    void renderSlice(int startSample,
                     int numSamples,
                     juce::AudioBuffer<float>& buffer,
                     float& blockPeak) noexcept;

    juce::AudioProcessorValueTreeState apvts_;
    CachedDX900MonoSynthParams rawParams_{};
    double sampleRate_ = 48000.0;

    dsp::DX900MonoSynthEngine engine_{};
    dsp::SingleKeyboardInput inputState_{};

    std::atomic<int> heldNoteCount_{0};
    std::atomic<int> uiAuditionNote_{-1};
    std::atomic<float> uiAuditionTouch_{0.0f};
    std::atomic<float> telAftertouch_{0.0f};
    std::atomic<float> telModWheel_{0.0f};
    std::atomic<float> telPitchBend_{0.0f};
    std::atomic<bool> telGateHigh_{false};
    std::atomic<int> telActiveMidiNote_{60};
    std::atomic<float> telOutputPeak_{0.0f};
    std::atomic<float> telTouchLevel_{0.0f};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DX900MonoSynthProcessor)
};

} // namespace dx900::synth::plugin
