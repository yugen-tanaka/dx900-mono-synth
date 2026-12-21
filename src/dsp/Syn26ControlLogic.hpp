// Pure C++20 circuit-level model of SYN-26 control logic:
//   - Solo/Upper resistor ladders (47 ohm 1%), Transpose (+-564 ohm 0.5% = +-1 oct)
//   - Solo-over-Upper priority, Upper -12 st offset, SOF, and UCV (VCV) S&H
//   - 4075B Triggering Logic (HOLD, REPEAT, SUSTAIN/PS, TGM)
//   - IC12a REPEAT OSC (Vr.3 100kB) with key-sync
//   - AUTO BEND (AB -> BO negative pitch scoop, tau = 18.0 ms)
//   - 500kA Portamento (bypassed when TGM is active)
// Zero JUCE dependencies, zero heap allocations.
#pragma once

#include "dsp/DX900MonoSynthTypes.hpp"
#include "dsp/Syn28PresetMatrix.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace dx900::synth::dsp
{

// -1.875 V/oct = -0.15625 V/semitone = exact 4 LSBs/semitone on AD7523LN (+10 V VREF).
// Leaves V_EC = +0.682 V unsaturated headroom on Q29 across all 5 octaves (2820 ohm max).
inline constexpr double kKcvVoltsPerOctave = -1.875;
inline constexpr double kKcvVoltsPerSemitone = kKcvVoltsPerOctave / 12.0; // -0.15625 V/st
inline constexpr int kKcvZeroRefMidiNote = 36; // C2 = 0.0 V; C3 (48) = -1.875 V; C7 (96) = -9.375 V

inline constexpr double kAutoBendPeakVolts = -14.904; // BO peak voltage
inline constexpr double kAutoBendTauSeconds = 0.018;  // 0.1 uF * 180 kOhm

struct Syn26ControlOutputs
{
    double kcvVolts = 0.0;
    double vcvVolts = 0.0;
    double autoBendVolts = 0.0;
    bool gateHigh = false;
    bool retriggerPulse = false;
    bool sustainActive = false;
    bool sensorOff = false; // SOF: true when Upper keyboard drives synth
    bool synthOn = true;    // SON
    bool repeatPulse = false;
    int activeMidiNote = 60;
    bool anyKeyHeld = false;

    double autoBendNormalized() const noexcept
    {
        return autoBendVolts / kAutoBendPeakVolts; // 0.0..1.0
    }
};

class Syn26ControlLogic
{
public:
    void prepare(double sampleRate) noexcept
    {
        sampleRate_ = (sampleRate > 0.0) ? sampleRate : 48000.0;
        updateSampleDependentCoeffs();
    }

    void reset() noexcept
    {
        lastHeldNote_ = 60;
        lastPlayedKcv_ = midiNoteToKcv(60);
        currentKcv_ = lastPlayedKcv_;
        vcvVolts_ = midiNoteToKcv(36);
        autoBendVolts_ = 0.0;
        repeatPhase_ = 0.0;
        wasAnyKeyHeld_ = false;
        holdLatched_ = false;
        prevHoldSwitch_ = false;
        lastActiveNoteOnGate_ = 60;
    }

    void setRepeatRateTrim(double trim01) noexcept
    {
        repeatRateTrim01_ = std::clamp(trim01, 0.0, 1.0);
    }

    // Analytical period of IC12a relaxation oscillator.
    double repeatOscPeriodSeconds() const noexcept
    {
        constexpr double rPos = 100000.0;
        constexpr double rFb = 100000.0;
        constexpr double rGnd = 47000.0;
        constexpr double vSat = 13.5;
        constexpr double cTim = 2.2e-6;
        constexpr double rMin = 10000.0;
        constexpr double rMaxTrim = 100000.0;

        const double rTh = 1.0 / (1.0 / rPos + 1.0 / rFb + 1.0 / rGnd);
        const double vH = (15.0 / rPos + vSat / rFb) * rTh;
        const double vL = (15.0 / rPos - vSat / rFb) * rTh;

        const double rCharge = rMin + repeatRateTrim01_ * rMaxTrim;
        const double tau = rCharge * cTim;
        const double tHigh = tau * std::log((vSat - vL) / (vSat - vH));
        const double tLow = tau * std::log((vSat + vH) / (vSat + vL));
        return tHigh + tLow;
    }

    double repeatOscFrequencyHz() const noexcept
    {
        const double period = repeatOscPeriodSeconds();
        return (period > 0.0) ? (1.0 / period) : 0.0;
    }

    static constexpr double midiNoteToKcv(double midiNote) noexcept
    {
        return (midiNote - static_cast<double>(kKcvZeroRefMidiNote)) * kKcvVoltsPerSemitone;
    }

    Syn26ControlOutputs processSample(
        const SingleKeyboardInput& in,
        const SynthPanelState& panel,
        const Syn28LogicFlags& flags) noexcept
    {
        int topNote = -1;
        for (int n = static_cast<int>(kNumSingleKeys) - 1; n >= 0; --n)
        {
            if (in.heldKeys[static_cast<std::size_t>(n)] != 0u)
            {
                topNote = n;
                break;
            }
        }

        const bool anyHeld = (topNote >= 0);
        const double transposeOffset = static_cast<double>(static_cast<int>(panel.transpose)) * 12.0;
        const int effectiveMidi = anyHeld ? topNote : lastHeldNote_;
        const double targetKcv = midiNoteToKcv(static_cast<double>(effectiveMidi) + transposeOffset);

        return stepCommon(
            anyHeld,
            effectiveMidi,
            targetKcv,
            /*sensorOff*/ false,
            /*synthOn*/ true,
            /*upperHeld*/ false,
            /*upperKcv*/ vcvVolts_,
            panel,
            flags);
    }

    Syn26ControlOutputs processSample(
        const DualKeyboardInput& in,
        const SynthPanelState& panel,
        const Syn28LogicFlags& flags) noexcept
    {
        int soloTop = -1;
        if (in.soloSynthEnabled)
        {
            for (int i = static_cast<int>(kSoloKeys) - 1; i >= 0; --i)
            {
                if (in.soloHeld[static_cast<std::size_t>(i)] != 0u)
                {
                    soloTop = kSoloMinMidi + i;
                    break;
                }
            }
        }

        int upperTop = -1;
        if (in.upperSynthEnabled)
        {
            for (int i = static_cast<int>(kUpperKeys) - 1; i >= 0; --i)
            {
                if (in.upperHeld[static_cast<std::size_t>(i)] != 0u)
                {
                    upperTop = kUpperMinMidi + i;
                    break;
                }
            }
        }

        const bool soloHeld = (soloTop >= 0);
        const bool upperHeld = (upperTop >= 0);
        const double upperKcv = upperHeld ? midiNoteToKcv(static_cast<double>(upperTop - 12)) : vcvVolts_;

        const bool synthOn = in.soloSynthEnabled || in.upperSynthEnabled;
        const bool anyHeld = synthOn && (soloHeld || upperHeld);
        const bool upperActive = (!soloHeld && upperHeld);

        int effectiveMidi = lastHeldNote_;
        double targetKcv = lastPlayedKcv_;

        if (soloHeld)
        {
            const double transposeOffset = static_cast<double>(static_cast<int>(panel.transpose)) * 12.0;
            effectiveMidi = soloTop;
            targetKcv = midiNoteToKcv(static_cast<double>(soloTop) + transposeOffset);
        }
        else if (upperHeld)
        {
            effectiveMidi = upperTop - 12;
            targetKcv = upperKcv;
        }

        return stepCommon(
            anyHeld,
            effectiveMidi,
            targetKcv,
            /*sensorOff*/ upperActive,
            synthOn,
            upperHeld,
            upperKcv,
            panel,
            flags);
    }

private:
    Syn26ControlOutputs stepCommon(
        bool anyHeld,
        int effectiveMidi,
        double targetKcv,
        bool sensorOff,
        bool synthOn,
        bool upperHeld,
        double upperKcv,
        const SynthPanelState& panel,
        const Syn28LogicFlags& flags) noexcept
    {
        if (upperHeld)
            vcvVolts_ = upperKcv;

        // HOLD latch logic: sustains after key release until HOLD off or a new key is pressed.
        if (!panel.hold)
        {
            holdLatched_ = false;
        }
        else if (anyHeld)
        {
            holdLatched_ = true;
        }
        else if (prevHoldSwitch_ && !holdLatched_ && wasAnyKeyHeld_)
        {
            holdLatched_ = true;
        }
        prevHoldSwitch_ = panel.hold;

        const bool newKeyAttack = anyHeld && !wasAnyKeyHeld_;
        const bool pitchChangedWhileHeld = anyHeld && wasAnyKeyHeld_ && (effectiveMidi != lastActiveNoteOnGate_);
        const bool gateHigh = synthOn && (anyHeld || (panel.hold && holdLatched_));

        // 4075B TGM logic: false = single-trigger legato; true = multi-trigger + portamento off.
        const bool keyRetrigger = newKeyAttack || (flags.tgm && pitchChangedWhileHeld);

        // IC12a REPEAT OSC: Q15 resets phase on key retrigger, then pulses periodically.
        bool repeatPulse = false;
        if (!gateHigh || !panel.repeat)
        {
            repeatPhase_ = 0.0;
        }
        else if (keyRetrigger)
        {
            repeatPhase_ = 0.0;
        }
        else
        {
            const double period = repeatOscPeriodSeconds();
            if (period > 0.0)
            {
                repeatPhase_ += 1.0 / (sampleRate_ * period);
                if (repeatPhase_ >= 1.0)
                {
                    repeatPhase_ -= std::floor(repeatPhase_);
                    repeatPulse = true;
                }
            }
        }

        const bool retriggerPulse = synthOn && (keyRetrigger || repeatPulse);

        if (anyHeld)
        {
            lastHeldNote_ = effectiveMidi;
            lastPlayedKcv_ = targetKcv;
            lastActiveNoteOnGate_ = effectiveMidi;
        }
        wasAnyKeyHeld_ = anyHeld;

        // 500kA Portamento (forced off when TGM is active)
        if (flags.tgm || panel.portamento <= 1.0e-4)
        {
            currentKcv_ = targetKcv;
        }
        else
        {
            // 500kA audio-taper time constant (~5 ms to ~1.2 s)
            const double taper = std::pow(std::clamp(panel.portamento, 0.0, 1.0), 2.2);
            const double tauPorta = 0.005 + taper * 1.195;
            const double alphaPorta = 1.0 - std::exp(-1.0 / (sampleRate_ * tauPorta));
            currentKcv_ += alphaPorta * (targetKcv - currentKcv_);
        }

        // AUTO BEND (AB -> BO): negative pitch scoop decaying with tau = 18.0 ms
        if (!flags.ab)
        {
            autoBendVolts_ = 0.0;
        }
        else if (retriggerPulse)
        {
            autoBendVolts_ = kAutoBendPeakVolts;
        }
        else
        {
            autoBendVolts_ *= autoBendDecayCoeff_;
        }

        Syn26ControlOutputs out;
        out.kcvVolts = currentKcv_;
        out.vcvVolts = vcvVolts_;
        out.autoBendVolts = autoBendVolts_;
        out.gateHigh = gateHigh;
        out.retriggerPulse = retriggerPulse;
        out.sustainActive = panel.sustain || flags.ps;
        out.sensorOff = sensorOff;
        out.synthOn = synthOn;
        out.repeatPulse = repeatPulse;
        out.activeMidiNote = lastHeldNote_;
        out.anyKeyHeld = anyHeld;
        return out;
    }

    void updateSampleDependentCoeffs() noexcept
    {
        autoBendDecayCoeff_ = std::exp(-1.0 / (sampleRate_ * kAutoBendTauSeconds));
    }

    double sampleRate_ = 48000.0;
    double autoBendDecayCoeff_ = 0.998843;
    double repeatRateTrim01_ = 0.5;
    double repeatPhase_ = 0.0;

    int lastHeldNote_ = 60;
    int lastActiveNoteOnGate_ = 60;
    double lastPlayedKcv_ = midiNoteToKcv(60);
    double currentKcv_ = midiNoteToKcv(60);
    double vcvVolts_ = midiNoteToKcv(36);
    double autoBendVolts_ = 0.0;

    bool wasAnyKeyHeld_ = false;
    bool holdLatched_ = false;
    bool prevHoldSwitch_ = false;
};

} // namespace dx900::synth::dsp
