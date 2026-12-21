#include "plugin/DX900MonoSynthProcessor.hpp"
#include "plugin/DX900MonoSynthEditor.hpp"

#include <algorithm>
#include <cmath>

namespace dx900::synth::plugin
{

DX900MonoSynthProcessor::DX900MonoSynthProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts_(*this, nullptr, "DX900MonoSynthParameters", createDX900MonoSynthParameterLayout())
{
    rawParams_.bind(apvts_);
    engine_.prepare(48000.0);
}

void DX900MonoSynthProcessor::setUiAuditionKey(int midiNote, float touchPressure01) noexcept
{
    if (midiNote < 0 || midiNote >= static_cast<int>(dsp::kNumSingleKeys))
    {
        clearUiAuditionKey();
        return;
    }
    uiAuditionTouch_.store(std::clamp(touchPressure01, 0.0f, 1.0f), std::memory_order_relaxed);
    uiAuditionNote_.store(midiNote, std::memory_order_release);
}

void DX900MonoSynthProcessor::clearUiAuditionKey() noexcept
{
    uiAuditionNote_.store(-1, std::memory_order_release);
    uiAuditionTouch_.store(0.0f, std::memory_order_relaxed);
}

void DX900MonoSynthProcessor::clearInputAndTelemetry() noexcept
{
    inputState_.heldKeys.fill(0u);
    inputState_.channelAftertouch = 0.0;
    inputState_.modWheel = 0.0;
    inputState_.pitchBend = 0.0;
    uiAuditionNote_.store(-1, std::memory_order_relaxed);
    uiAuditionTouch_.store(0.0f, std::memory_order_relaxed);
    heldNoteCount_.store(0, std::memory_order_relaxed);
    telAftertouch_.store(0.0f, std::memory_order_relaxed);
    telModWheel_.store(0.0f, std::memory_order_relaxed);
    telPitchBend_.store(0.0f, std::memory_order_relaxed);
    telGateHigh_.store(false, std::memory_order_relaxed);
    telActiveMidiNote_.store(60, std::memory_order_relaxed);
    telOutputPeak_.store(0.0f, std::memory_order_relaxed);
    telTouchLevel_.store(0.0f, std::memory_order_relaxed);
}

void DX900MonoSynthProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    (void)samplesPerBlock;
    sampleRate_ = (sampleRate > 1000.0) ? sampleRate : 48000.0;
    engine_.prepare(sampleRate_);
    clearInputAndTelemetry();
}

void DX900MonoSynthProcessor::releaseResources()
{
}

void DX900MonoSynthProcessor::reset()
{
    engine_.reset();
    clearInputAndTelemetry();
}

bool DX900MonoSynthProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    if (!layouts.inputBuses.isEmpty() || layouts.outputBuses.size() != 1)
    {
        return false;
    }
    const auto& mainOut = layouts.getMainOutputChannelSet();
    return mainOut == juce::AudioChannelSet::mono() || mainOut == juce::AudioChannelSet::stereo();
}

void DX900MonoSynthProcessor::handleMidiMessage(const juce::MidiMessage& msg, int channelFilter) noexcept
{
    // channelFilter == 0 -> Omni; 1..16 -> accept only matching channel.
    if (channelFilter > 0 && msg.getChannel() != channelFilter)
    {
        return;
    }

    if (msg.isNoteOn())
    {
        const int note = std::clamp(msg.getNoteNumber(), 0, static_cast<int>(dsp::kNumSingleKeys) - 1);
        inputState_.heldKeys[static_cast<std::size_t>(note)] = 1u;
    }
    else if (msg.isNoteOff())
    {
        const int note = std::clamp(msg.getNoteNumber(), 0, static_cast<int>(dsp::kNumSingleKeys) - 1);
        inputState_.heldKeys[static_cast<std::size_t>(note)] = 0u;
    }
    else if (msg.isAllNotesOff() || msg.isAllSoundOff())
    {
        inputState_.heldKeys.fill(0u);
    }
    else if (msg.isChannelPressure())
    {
        inputState_.channelAftertouch =
            std::clamp(static_cast<double>(msg.getChannelPressureValue()) / 127.0, 0.0, 1.0);
    }
    else if (msg.isController() && msg.getControllerNumber() == 1)
    {
        inputState_.modWheel =
            std::clamp(static_cast<double>(msg.getControllerValue()) / 127.0, 0.0, 1.0);
    }
    else if (msg.isPitchWheel())
    {
        const int raw = msg.getPitchWheelValue(); // 0..16383, center 8192
        inputState_.pitchBend = std::clamp((static_cast<double>(raw) - 8192.0) / 8192.0, -1.0, 1.0);
    }
}

void DX900MonoSynthProcessor::renderSlice(int startSample,
                                          int numSamples,
                                          juce::AudioBuffer<float>& buffer,
                                          float& blockPeak) noexcept
{
    if (numSamples <= 0)
    {
        return;
    }

    const dsp::SynthPanelState panel = rawParams_.readPanelState();
    inputState_.touchSource = rawParams_.readTouchSourceMode();
    inputState_.pitchBendMode = rawParams_.readPitchBendMode();

    dsp::SingleKeyboardInput effectiveInput = inputState_;
    const int uiNote = uiAuditionNote_.load(std::memory_order_acquire);
    if (uiNote >= 0 && uiNote < static_cast<int>(dsp::kNumSingleKeys))
    {
        effectiveInput.heldKeys[static_cast<std::size_t>(uiNote)] = 1u;
        const double uiTouch = static_cast<double>(std::clamp(uiAuditionTouch_.load(std::memory_order_relaxed), 0.0f, 1.0f));
        effectiveInput.channelAftertouch = std::max(effectiveInput.channelAftertouch, uiTouch);
        effectiveInput.modWheel = std::max(effectiveInput.modWheel, uiTouch);
    }

    const int numChannels = buffer.getNumChannels();
    float* ch0 = (numChannels >= 1) ? buffer.getWritePointer(0, startSample) : nullptr;
    float* ch1 = (numChannels >= 2) ? buffer.getWritePointer(1, startSample) : nullptr;

    for (int i = 0; i < numSamples; ++i)
    {
        const dsp::EngineOutputs out = engine_.processSample(effectiveInput, panel);
        const float sample = static_cast<float>(out.audioMono);
        blockPeak = std::max(blockPeak, std::abs(sample));
        if (ch0 != nullptr)
        {
            ch0[i] = sample;
        }
        if (ch1 != nullptr)
        {
            ch1[i] = sample;
        }
        for (int c = 2; c < numChannels; ++c)
        {
            buffer.getWritePointer(c, startSample)[i] = 0.0f;
        }
    }
}

void DX900MonoSynthProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    if (numSamples <= 0)
    {
        return;
    }

    const int channelFilter = rawParams_.readMidiChannelFilter();
    float blockPeak = 0.0f;

    int cursor = 0;
    for (const auto metadata : midiMessages)
    {
        const int eventSample = std::clamp(metadata.samplePosition, 0, numSamples);
        if (eventSample > cursor)
        {
            renderSlice(cursor, eventSample - cursor, buffer, blockPeak);
            cursor = eventSample;
        }
        handleMidiMessage(metadata.getMessage(), channelFilter);
    }

    if (cursor < numSamples)
    {
        renderSlice(cursor, numSamples - cursor, buffer, blockPeak);
    }

    int held = 0;
    for (const auto v : inputState_.heldKeys)
    {
        if (v != 0u)
        {
            ++held;
        }
    }
    const auto& tel = engine_.lastTelemetry();
    heldNoteCount_.store(held, std::memory_order_relaxed);
    telAftertouch_.store(static_cast<float>(inputState_.channelAftertouch), std::memory_order_relaxed);
    telModWheel_.store(static_cast<float>(inputState_.modWheel), std::memory_order_relaxed);
    telPitchBend_.store(static_cast<float>(inputState_.pitchBend), std::memory_order_relaxed);
    telGateHigh_.store(tel.gateHigh, std::memory_order_relaxed);
    telActiveMidiNote_.store(tel.activeMidiNote, std::memory_order_relaxed);
    telOutputPeak_.store(blockPeak, std::memory_order_relaxed);
    telTouchLevel_.store(static_cast<float>(tel.touchSPlusVolts / 10.0), std::memory_order_relaxed);
}

juce::AudioProcessorEditor* DX900MonoSynthProcessor::createEditor()
{
    return new DX900MonoSynthEditor(*this);
}

int DX900MonoSynthProcessor::getNumPrograms()
{
    return static_cast<int>(dsp::kNumVoices);
}

int DX900MonoSynthProcessor::getCurrentProgram()
{
    if (rawParams_.voice == nullptr)
    {
        return 0;
    }
    return std::clamp(
        static_cast<int>(rawParams_.voice->load(std::memory_order_relaxed) + 0.5f),
        0,
        static_cast<int>(dsp::kNumVoices) - 1);
}

void DX900MonoSynthProcessor::setCurrentProgram(int index)
{
    const int clamped = std::clamp(index, 0, static_cast<int>(dsp::kNumVoices) - 1);
    if (auto* param = apvts_.getParameter(param_ids::kVoice))
    {
        param->setValueNotifyingHost(param->convertTo0to1(static_cast<float>(clamped)));
    }
}

const juce::String DX900MonoSynthProcessor::getProgramName(int index)
{
    const int clamped = std::clamp(index, 0, static_cast<int>(dsp::kNumVoices) - 1);
    return dsp::voiceName(static_cast<dsp::VoiceId>(clamped));
}

void DX900MonoSynthProcessor::changeProgramName(int index, const juce::String& newName)
{
    (void)index;
    (void)newName;
}

void DX900MonoSynthProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    const auto state = apvts_.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destData);
}

void DX900MonoSynthProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
    if (xml != nullptr && xml->hasTagName(apvts_.state.getType()))
    {
        apvts_.replaceState(juce::ValueTree::fromXml(*xml));
    }
}

} // namespace dx900::synth::plugin

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new dx900::synth::plugin::DX900MonoSynthProcessor();
}
