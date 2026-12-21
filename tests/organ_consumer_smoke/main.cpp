#include "dsp/DX900MonoSynthEngine.hpp"

#include <atomic>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <new>

namespace
{

std::atomic<bool> gTrackAllocations{false};
std::atomic<std::size_t> gAudioThreadAllocs{0};

} // namespace

void* operator new(std::size_t size)
{
    if (gTrackAllocations.load(std::memory_order_relaxed))
    {
        gAudioThreadAllocs.fetch_add(1, std::memory_order_relaxed);
    }
    if (void* ptr = std::malloc(size == 0 ? 1 : size))
    {
        return ptr;
    }
    throw std::bad_alloc();
}

void operator delete(void* ptr) noexcept
{
    std::free(ptr);
}

void operator delete(void* ptr, std::size_t) noexcept
{
    std::free(ptr);
}

namespace
{

bool check(bool cond, const char* msg)
{
    if (!cond)
    {
        std::cerr << "FAILED: " << msg << "\n";
        return false;
    }
    return true;
}

} // namespace

int main()
{
    using namespace dx900::synth::dsp;

    DX900MonoSynthEngine engine;
    engine.prepare(48000.0);

    SynthPanelState panel;
    panel.voice = VoiceId::Trumpet;
    panel.volume = 0.85;
    panel.brilliance = 0.65;
    panel.touchWow = true;

    DualKeyboardInput input;
    input.soloSynthEnabled = true;
    input.upperSynthEnabled = true;

    // Case 1: Both Solo (MIDI 64 = idx 16) and Upper (MIDI 60 = idx 24) held -> Solo priority + touch active
    input.soloHeld[64 - 48] = 1;
    input.upperHeld[60 - 36] = 1;
    input.soloAftertouch = 0.80;

    gAudioThreadAllocs.store(0, std::memory_order_relaxed);
    gTrackAllocations.store(true, std::memory_order_release);

    double peakSolo = 0.0;
    double sumSqSolo = 0.0;
    EngineOutputs lastOut{};
    for (int i = 0; i < 4800; ++i)
    {
        lastOut = engine.processSample(input, panel);
        if (!std::isfinite(lastOut.audioMono) || !std::isfinite(lastOut.kcvVolts) || !std::isfinite(lastOut.vcvVolts))
        {
            gTrackAllocations.store(false, std::memory_order_release);
            std::cerr << "FAILED: Non-finite DSP output in DualKeyboardInput case 1\n";
            return 1;
        }
        peakSolo = std::max(peakSolo, std::abs(lastOut.audioMono));
        sumSqSolo += lastOut.audioMono * lastOut.audioMono;
    }

    const int soloNote = engine.lastTelemetry().activeMidiNote;
    const double soloVcv = lastOut.vcvVolts;

    // Case 2: Release Solo key while keeping Upper C4 (MIDI 60) held -> drops -12 st to MIDI 48
    input.soloHeld[64 - 48] = 0;
    input.soloAftertouch = 0.90; // Must be ignored when Upper is sounding

    for (int i = 0; i < 2400; ++i)
    {
        lastOut = engine.processSample(input, panel);
        if (!std::isfinite(lastOut.audioMono) || !std::isfinite(lastOut.vcvVolts))
        {
            gTrackAllocations.store(false, std::memory_order_release);
            std::cerr << "FAILED: Non-finite DSP output in DualKeyboardInput case 2\n";
            return 1;
        }
    }

    const int upperNote = engine.lastTelemetry().activeMidiNote;
    const bool upperGate = lastOut.gateHigh;
    const bool sensorOffUpper = engine.lastTelemetry().sensorOff;

    // Case 3: Disable upperSynthEnabled -> releases gate even with Upper key held
    input.upperSynthEnabled = false;
    for (int i = 0; i < 4800; ++i)
    {
        lastOut = engine.processSample(input, panel);
    }
    const bool gateAfterDisable = lastOut.gateHigh;

    gTrackAllocations.store(false, std::memory_order_release);
    const std::size_t allocCount = gAudioThreadAllocs.load(std::memory_order_acquire);

    bool ok = true;
    ok &= check(allocCount == 0, "DSP audio thread performed zero heap allocations");
    ok &= check(soloNote == 64, "Solo key MIDI 64 took priority over Upper key MIDI 60");
    ok &= check(std::sqrt(sumSqSolo / 4800.0) > 1.0e-3 && peakSolo > 0.01, "Solo output RMS/peak active");
    ok &= check(std::isfinite(soloVcv), "VCV output voltage remained finite");
    ok &= check(upperGate && upperNote == 48, "Upper key MIDI 60 sounded -12 st (MIDI 48) on Solo release");
    ok &= check(sensorOffUpper, "Solo Touch Sensor disengaged when Upper keyboard was driving synth");
    ok &= check(!gateAfterDisable, "Disabling upperSynthEnabled cleared gate");

    if (!ok)
    {
        return 1;
    }

    std::cout << "organ_consumer_smoke PASSED (zero allocations=" << allocCount
              << ", soloNote=" << soloNote
              << ", upperNote=" << upperNote
              << ", peakSolo=" << peakSolo << ")\n";
    return 0;
}
