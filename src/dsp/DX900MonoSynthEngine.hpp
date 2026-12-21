// Pure C++20 zero-allocation full integrated DSP engine for the DX900 / DX1900 monophonic synthesizer.
// Integrates SYN-28 (16-voice matrix & 13 converter stages), SYN-26 (keyboard priority, S&H,
// portamento, 4075B trigger logic, Repeat OSC, Auto Bend, VCF/VCA EGs), and SYN-27 / SW-32
// (uA726HC VCO, Vibrato/Growl modulators, 4-pole ladder VCF, VCA, HPF, 3-band Voice Filter, Touch Sensor).
#pragma once

#include "dsp/DX900MonoSynthTypes.hpp"
#include "dsp/Ef11SoundEffect.hpp"
#include "dsp/Syn26ControlLogic.hpp"
#include "dsp/Syn26EnvelopeGenerator.hpp"
#include "dsp/Syn27Modulators.hpp"
#include "dsp/Syn27VcaFiltersTouch.hpp"
#include "dsp/Syn27Vcf.hpp"
#include "dsp/Syn27Vco.hpp"
#include "dsp/Syn28PresetMatrix.hpp"

#include <algorithm>
#include <cmath>

namespace dx900::synth::dsp
{

struct EngineTelemetry
{
    double audioMono = 0.0;
    double kcvVolts = 0.0;
    double vcvVolts = 0.0;
    double feoVolts = 0.0;
    double aeoVolts = 0.0;
    double vcoFreqHz = 0.0;
    double vcfCutoffHz = 0.0;
    double vcfFeedbackK = 0.0;
    double touchSMinusVolts = 0.0;
    double touchSPlusVolts = 0.0;
    int activeMidiNote = 60;
    bool gateHigh = false;
    bool repeatPulse = false;
    bool sensorOff = false;
    double soundEffectOut = 0.0;
    double seVcfCutoffHz = 0.0;
    double seVcfFeedbackK = 0.0;
    double seEfHoldVolts = 0.0;
    double seVcaGain = 0.0;
    bool seGateHigh = false;
};

class DX900MonoSynthEngine
{
public:
    static constexpr double kVcoToVcfDrive = 0.35;
    static constexpr double kOutputNominalScale = 1.40;
    static constexpr double kNominalKcvOhms = 30000.0;
    static constexpr double kTuneVoltsPerCent =
        -(1.875 / 1200.0) * (Syn27Vco::kR98TuneOhms / kNominalKcvOhms); // -0.291667 V/cent
    static constexpr double kDirectPitchBendSemitones = 2.0;
    static constexpr double kParamSmoothTauSeconds = 0.002;

    void prepare(double sampleRate) noexcept
    {
        sampleRate_ = std::max(8000.0, sampleRate);
        syn28Smoother_.prepare(sampleRate_);
        control_.prepare(sampleRate_);
        vcfEg_.prepare(sampleRate_);
        vcaEg_.prepare(sampleRate_);
        modulators_.prepare(sampleRate_);
        vco_.prepare(sampleRate_);
        vcf_.prepare(sampleRate_);
        vca_.prepare(sampleRate_);
        hpf_.prepare(sampleRate_);
        postStage_.prepare(sampleRate_);
        soundEffect_.prepare(sampleRate_);

        paramSmoothAlpha_ = 1.0 - std::exp(-1.0 / (sampleRate_ * kParamSmoothTauSeconds));
        reset();
    }

    void reset() noexcept
    {
        syn28Smoother_.reset(VoiceId::Trombone, false);
        control_.reset();
        vcfEg_.reset();
        vcaEg_.reset();
        modulators_.reset();
        vco_.reset();
        vcf_.reset();
        vca_.reset();
        hpf_.reset();
        postStage_.reset();
        soundEffect_.reset();

        prevGateHigh_ = false;
        initialized_ = false;
        smoothVolume_ = 0.8;
        smoothTouchPressure_ = 0.0;
        lastOutputs_ = {};
        lastTelemetry_ = {};
    }

    double sampleRate() const noexcept { return sampleRate_; }

    // Optional factory-trimmer setters (leave factory defaults intact unless called)
    void setRepeatRateTrim(double trim01) noexcept { control_.setRepeatRateTrim(trim01); }
    void setVcfEnvelopeTrimmers(double vrAtkPos, double vrDecPos) noexcept
    {
        vcfEg_.setTrimmers(vrAtkPos, vrDecPos);
    }
    void setVcaEnvelopeTrimmers(double vrAtkPos, double vrDecPos) noexcept
    {
        vcaEg_.setTrimmers(vrAtkPos, vrDecPos);
    }
    void setVcoTrimmers(double vr5Pos, double vr6Pos, double vr7Pos) noexcept
    {
        vco_.setTrimmers(vr5Pos, vr6Pos, vr7Pos);
    }
    void setVcfTrimmers(double vr3Pos, double vr4Pos) noexcept
    {
        vcf_.setTrimmers(vr3Pos, vr4Pos);
    }
    void setVcaTrimmer(double vr1Pos) noexcept { vca_.setTrimmer(vr1Pos); }
    void setSoundEffectTrimmers(double vr1NoisePos, double vr2LevelPos, double vr3CutoffAdjPos) noexcept
    {
        soundEffect_.setTrimmers(vr1NoisePos, vr2LevelPos, vr3CutoffAdjPos);
    }

    EngineOutputs processSample(const SingleKeyboardInput& input,
                                const SynthPanelState& panel) noexcept
    {
        const auto& preset = syn28Preset(panel.voice);
        const auto ctrl = control_.processSample(input, panel, preset.flags);

        const double aft = std::clamp(input.channelAftertouch, 0.0, 1.0);
        const double mod = std::clamp(input.modWheel, 0.0, 1.0);
        double rawTouch = 0.0;
        switch (input.touchSource)
        {
            case TouchSourceMode::AftertouchOnly:
                rawTouch = aft;
                break;
            case TouchSourceMode::ModWheelOnly:
                rawTouch = mod;
                break;
            case TouchSourceMode::AftertouchOrModWheel:
                rawTouch = std::max(aft, mod);
                break;
        }

        const double bend = std::clamp(input.pitchBend, -1.0, 1.0);
        return processCommon(ctrl, preset, panel, rawTouch, bend, input.pitchBendMode, false);
    }

    EngineOutputs processSample(const DualKeyboardInput& input,
                                const SynthPanelState& panel) noexcept
    {
        const auto& preset = syn28Preset(panel.voice);
        const auto ctrl = control_.processSample(input, panel, preset.flags);

        // Hardware SOF (Sensor Off) mutes Solo Touch Sensor whenever Upper drives the synth.
        const double rawTouch = ctrl.sensorOff ? 0.0 : std::clamp(input.soloAftertouch, 0.0, 1.0);
        return processCommon(ctrl, preset, panel, rawTouch, 0.0, PitchBendMode::Off, input.eftTrigger);
    }

    const EngineOutputs& lastOutputs() const noexcept { return lastOutputs_; }
    const EngineTelemetry& lastTelemetry() const noexcept { return lastTelemetry_; }

private:
    EngineOutputs processCommon(const Syn26ControlOutputs& ctrl,
                                const Syn28VoicePreset& preset,
                                const SynthPanelState& panel,
                                double rawTouch,
                                double pitchBend,
                                PitchBendMode pitchBendMode,
                                bool eftTrigger) noexcept
    {
        const double targetVolume = std::clamp(panel.volume, 0.0, 1.0);

        // 1. SYN-28 56 nF converter smoothing & 2 ms anti-zipper smoothing
        Syn28ControlVoltages cv{};
        if (!initialized_)
        {
            syn28Smoother_.reset(panel.voice, panel.touchWow);
            cv = syn28Smoother_.current();
            smoothVolume_ = targetVolume;
            smoothTouchPressure_ = rawTouch;
            initialized_ = true;
        }
        else
        {
            cv = syn28Smoother_.processSample(panel.voice, panel.touchWow);
            smoothVolume_ += paramSmoothAlpha_ * (targetVolume - smoothVolume_);
            smoothTouchPressure_ += paramSmoothAlpha_ * (rawTouch - smoothTouchPressure_);
        }

        // 2. 0-latency initial attack vs 15 ms Q24/Q26 retrigger gap during an already-high gate
        const bool egRetrigger = ctrl.retriggerPulse && prevGateHigh_;
        prevGateHigh_ = ctrl.gateHigh;

        // 3. Analog VCF & VCA Envelope Generators
        const double feoVolts = vcfEg_.processSample(
            cv.fa, cv.fs, cv.fd, ctrl.gateHigh, egRetrigger, ctrl.sustainActive);
        const double aeoVolts = vcaEg_.processSample(
            cv.aa, cv.as, cv.ad, ctrl.gateHigh, egRetrigger, ctrl.sustainActive);

        // 4. Touch Sensor (IC4a / IC4b complementary S- / S+ outputs)
        const auto touch = Syn27TouchSensor::computeOutputs(
            smoothTouchPressure_, panel.touchSensitivity);

        // 5. SB Pitch Bend (SW-32 UP > DOWN SPDT priority) & SYNTHE. TUNE
        double sbVolts = 0.0;
        if (panel.touchUp)
        {
            sbVolts = touch.sMinusVolts;
        }
        else if (panel.touchDown)
        {
            sbVolts = touch.sPlusVolts;
        }

        double vcoKcvVolts = ctrl.kcvVolts;
        if (pitchBendMode == PitchBendMode::TouchUpDown)
        {
            if (pitchBend > 0.0)
            {
                sbVolts += Syn27TouchSensor::computeOutputs(
                    pitchBend, panel.touchSensitivity).sMinusVolts;
            }
            else if (pitchBend < 0.0)
            {
                sbVolts += Syn27TouchSensor::computeOutputs(
                    -pitchBend, panel.touchSensitivity).sPlusVolts;
            }
            sbVolts = std::clamp(sbVolts, -13.5, 13.5);
        }
        else if (pitchBendMode == PitchBendMode::DirectPitchBend)
        {
            vcoKcvVolts += pitchBend * (kDirectPitchBendSemitones * kKcvVoltsPerSemitone);
        }

        const double tuneVolts = std::clamp(panel.syntheTuneCents * kTuneVoltsPerCent, -15.0, 15.0);

        // 6. Vibrato & Growl Modulators (SW-32 REPEAT lower deck grounds VBD when REPEAT is ON)
        const double effectiveVbdCv = panel.repeat ? 0.0 : cv.vbd;
        const auto modOut = modulators_.processSample(
            cv.lf, effectiveVbdCv, ctrl.gateHigh,
            panel.touchVibrato, panel.touchGrowl, touch.sMinusVolts);

        // 7. VCO Core, RANGE & Waveform Shaper
        const auto& flags = preset.flags;
        const auto vcoOut = vco_.processSample(
            vcoKcvVolts,
            flags.foot32,
            flags.foot16,
            flags.foot4,
            flags.sqr,
            flags.oToF,
            cv.wth,
            tuneVolts,
            ctrl.autoBendVolts,
            sbVolts,
            modOut.vibratoVolts);

        // 8. 4-Pole Ladder VCF (with O-F FM, PEAK VCA, ENV VCA, WOW/BLI, GROWL)
        const double kcvPhysical = Syn27Vcf::kcvSyn26ToPhysicalVolts(ctrl.kcvVolts);
        const auto vcfOut = vcf_.processSample(
            kVcoToVcfDrive * vcoOut.audioOut,
            kcvPhysical,
            cv.cof,
            flags.kf1,
            flags.kf2,
            cv.fe,
            feoVolts,
            cv.pea,
            modOut.growlVolts,
            flags.oToF,
            flags.oToF ? vcoOut.pulseOut : 0.0,
            panel.touchWow,
            touch.sPlusVolts,
            panel.brilliance);

        // 9. VCA -> Post-VCA HPF (HP1/HP2) -> Voice Filter / VCE Bridge -> SW-32 Volume -> SYV2
        const double yVca = vca_.processSample(vcfOut.audioOut, aeoVolts, cv.lev);
        const double yHpf = hpf_.processSample(yVca, flags.hp1, flags.hp2);
        const double ySyo = postStage_.processSample(yHpf, flags.vce, smoothVolume_);
        const double ySynth = kOutputNominalScale * ySyo;

        // 10. SW-51 + EF-11 Sound Effect -> SEV2 (summed with SYV2 at MIX-17)
        const auto seOut = soundEffect_.processSample(panel.soundEffect, eftTrigger);
        const double yOut = ySynth + seOut.audioOut;

        // 11. Publish outputs and telemetry
        lastOutputs_.audioMono = yOut;
        lastOutputs_.kcvVolts = ctrl.kcvVolts;
        lastOutputs_.vcvVolts = ctrl.vcvVolts;
        lastOutputs_.gateHigh = ctrl.gateHigh;
        lastOutputs_.soundEffectOut = seOut.audioOut;
        lastOutputs_.wowModVolts = seOut.wowModVolts;
        lastOutputs_.soundEffectGate = seOut.efgHigh;

        lastTelemetry_.audioMono = yOut;
        lastTelemetry_.kcvVolts = ctrl.kcvVolts;
        lastTelemetry_.vcvVolts = ctrl.vcvVolts;
        lastTelemetry_.feoVolts = feoVolts;
        lastTelemetry_.aeoVolts = aeoVolts;
        lastTelemetry_.vcoFreqHz = vcoOut.frequencyHz;
        lastTelemetry_.vcfCutoffHz = vcfOut.fc1PoleHz;
        lastTelemetry_.vcfFeedbackK = vcfOut.feedbackK;
        lastTelemetry_.touchSMinusVolts = touch.sMinusVolts;
        lastTelemetry_.touchSPlusVolts = touch.sPlusVolts;
        lastTelemetry_.activeMidiNote = ctrl.activeMidiNote;
        lastTelemetry_.gateHigh = ctrl.gateHigh;
        lastTelemetry_.repeatPulse = ctrl.repeatPulse;
        lastTelemetry_.sensorOff = ctrl.sensorOff;
        lastTelemetry_.soundEffectOut = seOut.audioOut;
        lastTelemetry_.seVcfCutoffHz = seOut.vcfCutoffHz;
        lastTelemetry_.seVcfFeedbackK = seOut.vcfFeedbackK;
        lastTelemetry_.seEfHoldVolts = seOut.efHoldVolts;
        lastTelemetry_.seVcaGain = seOut.vcaGain;
        lastTelemetry_.seGateHigh = seOut.efgHigh;

        return lastOutputs_;
    }

    double sampleRate_ = 48000.0;
    double paramSmoothAlpha_ = 1.0 - std::exp(-1.0 / (48000.0 * kParamSmoothTauSeconds));

    Syn28ConverterSmoother syn28Smoother_{};
    Syn26ControlLogic control_{};
    Syn26EnvelopeGenerator vcfEg_{EnvelopeChannel::Vcf};
    Syn26EnvelopeGenerator vcaEg_{EnvelopeChannel::Vca};
    Syn27Modulators modulators_{};
    Syn27Vco vco_{};
    Syn27Vcf vcf_{};
    Syn27Vca vca_{};
    Syn27Hpf hpf_{};
    Syn27VoiceFilterAndOutput postStage_{};
    Ef11SoundEffect soundEffect_{};

    bool prevGateHigh_ = false;
    bool initialized_ = false;
    double smoothVolume_ = 0.8;
    double smoothTouchPressure_ = 0.0;

    EngineOutputs lastOutputs_{};
    EngineTelemetry lastTelemetry_{};
};

} // namespace dx900::synth::dsp
