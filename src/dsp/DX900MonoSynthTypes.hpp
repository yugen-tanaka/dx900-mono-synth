// Pure C++20 data types for the DX900 / DX1900 monophonic analog synthesizer.
// Zero external dependencies; designed for reuse by both dx-900-mono-synth and the full DX900 organ.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace dx900::synth::dsp
{

inline constexpr std::size_t kNumVoices = 16u;
inline constexpr std::size_t kNumSingleKeys = 128u;
inline constexpr int kSoloMinMidi = 48; // C3 (37 keys: 48..84)
inline constexpr std::size_t kSoloKeys = 37u;
inline constexpr int kUpperMinMidi = 36; // C2 (61 keys: 36..96)
inline constexpr std::size_t kUpperKeys = 61u;

enum class VoiceId : std::size_t
{
    Trombone = 0,
    Bassoon,
    Trumpet,
    Horn,
    Clarinet,
    Oboe,
    Flute,
    Piccolo,
    Violin,
    Sitar,
    HawaiianGuitar,
    ElectricGuitar,
    Whistle,
    Voice,
    SyntheSound1,
    SyntheSound2
};

constexpr const char* voiceName(VoiceId voice) noexcept
{
    switch (voice)
    {
        case VoiceId::Trombone: return "Trombone";
        case VoiceId::Bassoon: return "Bassoon";
        case VoiceId::Trumpet: return "Trumpet";
        case VoiceId::Horn: return "Horn";
        case VoiceId::Clarinet: return "Clarinet";
        case VoiceId::Oboe: return "Oboe";
        case VoiceId::Flute: return "Flute";
        case VoiceId::Piccolo: return "Piccolo";
        case VoiceId::Violin: return "Violin";
        case VoiceId::Sitar: return "Sitar";
        case VoiceId::HawaiianGuitar: return "Hawaiian Guitar";
        case VoiceId::ElectricGuitar: return "Electric Guitar";
        case VoiceId::Whistle: return "Whistle";
        case VoiceId::Voice: return "Voice";
        case VoiceId::SyntheSound1: return "Synthe Sound I";
        case VoiceId::SyntheSound2: return "Synthe Sound II";
    }
    return "Trombone";
}

constexpr const char* voiceCode(VoiceId voice) noexcept
{
    switch (voice)
    {
        case VoiceId::Trombone: return "TRB";
        case VoiceId::Bassoon: return "BSN";
        case VoiceId::Trumpet: return "TRP";
        case VoiceId::Horn: return "HRN";
        case VoiceId::Clarinet: return "CLA";
        case VoiceId::Oboe: return "OBO";
        case VoiceId::Flute: return "FLT";
        case VoiceId::Piccolo: return "PIC";
        case VoiceId::Violin: return "VLN";
        case VoiceId::Sitar: return "STR";
        case VoiceId::HawaiianGuitar: return "HWG";
        case VoiceId::ElectricGuitar: return "ELG";
        case VoiceId::Whistle: return "WHS";
        case VoiceId::Voice: return "VCE";
        case VoiceId::SyntheSound1: return "SY1";
        case VoiceId::SyntheSound2: return "SY2";
    }
    return "TRB";
}

enum class TransposeMode : int
{
    Down = -1,
    Neutral = 0,
    Up = 1
};

enum class TouchSourceMode : int
{
    AftertouchOnly = 0,
    ModWheelOnly = 1,
    AftertouchOrModWheel = 2
};

enum class PitchBendMode : int
{
    TouchUpDown = 0,
    DirectPitchBend = 1,
    Off = 2
};

struct SynthPanelState
{
    VoiceId voice = VoiceId::Trombone;

    // SYN-26 / SW-32 Effect switches
    bool hold = false;
    bool repeat = false;
    bool sustain = false;

    // SW-32 Solo Touch Sensor switches
    bool touchUp = false;
    bool touchDown = false;
    bool touchVibrato = false;
    bool touchWow = false;
    bool touchGrowl = false;

    // Panel sliders & trimmers
    TransposeMode transpose = TransposeMode::Neutral;
    double portamento = 0.0;        // 0..1 (500kA slider)
    double brilliance = 0.5;        // 0..1 (50kB slider)
    double volume = 0.8;            // 0..1 (50kB slider)
    double touchSensitivity = 0.75; // 0..1
    double syntheTuneCents = 0.0;   // -50..+50 cents

    // SW-51 + EF-11 Sound Effect panel state (all switches default OFF)
    struct SoundEffectState
    {
        bool wind = false;
        bool wave = false;
        bool astro = false;
        bool thunder = false;
        double lfoSpeed = 0.35; // 0..1 (50kA audio taper)
        double cutoff = 0.50;   // 0..1 (50kB linear)
        double volume = 0.70;   // 0..1 (50kB linear + 5.6k)
    };
    SoundEffectState soundEffect{};
};

enum class SoundEffectVoice : int
{
    None = 0,
    Wind = 1,
    Wave = 2,
    Astro = 3,
    Thunder = 4
};
using SoundEffectPanelState = SynthPanelState::SoundEffectState;

// Input structure for standalone single-keyboard synthesizer plugin use.
struct SingleKeyboardInput
{
    std::array<std::uint8_t, kNumSingleKeys> heldKeys{}; // 0 = up, >0 = held
    double channelAftertouch = 0.0;                      // 0..1
    double modWheel = 0.0;                               // 0..1 (CC#1)
    double pitchBend = 0.0;                              // -1..+1
    TouchSourceMode touchSource = TouchSourceMode::AftertouchOrModWheel;
    PitchBendMode pitchBendMode = PitchBendMode::TouchUpDown;
};

// Input structure for full DX900 organ integration (Solo priority + Upper -1 octave).
struct DualKeyboardInput
{
    std::array<std::uint8_t, kSoloKeys> soloHeld{};   // MIDI 48..84
    std::array<std::uint8_t, kUpperKeys> upperHeld{}; // MIDI 36..96
    bool soloSynthEnabled = true;
    bool upperSynthEnabled = false;
    double soloAftertouch = 0.0; // 0..1 (Solo keyboard Touch Sensor only)
    bool eftTrigger = false;     // Optional external FS-25 EFT trigger
};

struct EngineOutputs
{
    double audioMono = 0.0;       // Summed monophonic output (SYV2 + SEV2)
    double kcvVolts = 0.0;        // KCV Sample & Hold voltage
    double vcvVolts = 0.0;        // VCV Sample & Hold voltage (for Upper Orchestra routing)
    bool gateHigh = false;
    double soundEffectOut = 0.0;  // Isolated SEV2 output (before MIX-17 sum)
    double wowModVolts = 0.0;     // EF-11 WM (LFO triangle) output
    bool soundEffectGate = false; // SW-51 EFG gate
};

} // namespace dx900::synth::dsp
