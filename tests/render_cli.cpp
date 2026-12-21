#include "dsp/DX900MonoSynthEngine.hpp"
#include "dsp/DX900MonoSynthTypes.hpp"
#include "dsp/Syn26ControlLogic.hpp"
#include "dsp/Syn26EnvelopeGenerator.hpp"
#include "dsp/Syn27Modulators.hpp"
#include "dsp/Syn27VcaFiltersTouch.hpp"
#include "dsp/Syn27Vcf.hpp"
#include "dsp/Syn27Vco.hpp"
#include "dsp/Syn28PresetMatrix.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace
{

void writeWavMono16(const std::string& path, double sampleRate, const std::vector<double>& samples)
{
    std::ofstream out(path, std::ios::binary);
    if (!out)
    {
        throw std::runtime_error("Failed to open output WAV: " + path);
    }

    const std::uint32_t fs = static_cast<std::uint32_t>(std::lround(sampleRate));
    const std::uint32_t dataBytes = static_cast<std::uint32_t>(samples.size() * sizeof(std::int16_t));
    const std::uint32_t riffSize = 36u + dataBytes;
    const std::uint16_t audioFmt = 1u;
    const std::uint16_t channels = 1u;
    const std::uint32_t byteRate = fs * 2u;
    const std::uint16_t blockAlign = 2u;
    const std::uint16_t bitsPerSample = 16u;

    auto writeU16 = [&](std::uint16_t v) { out.write(reinterpret_cast<const char*>(&v), 2); };
    auto writeU32 = [&](std::uint32_t v) { out.write(reinterpret_cast<const char*>(&v), 4); };

    out.write("RIFF", 4);
    writeU32(riffSize);
    out.write("WAVE", 4);
    out.write("fmt ", 4);
    writeU32(16u);
    writeU16(audioFmt);
    writeU16(channels);
    writeU32(fs);
    writeU32(byteRate);
    writeU16(blockAlign);
    writeU16(bitsPerSample);
    out.write("data", 4);
    writeU32(dataBytes);

    for (double s : samples)
    {
        const double clamped = std::clamp(s, -1.0, 1.0);
        const auto pcm = static_cast<std::int16_t>(std::lrint(clamped * 32767.0));
        out.write(reinterpret_cast<const char*>(&pcm), 2);
    }
}

void renderPhase4Audition(const std::string& outDir, double sr)
{
    using namespace dx900::synth::dsp;

    // 1. 5-octave ascending C2..C7 scale at 8' (16F) verifying VCO pitch tracking
    {
        Syn27Vco vco;
        vco.prepare(sr);
        vco.reset();
        const std::array<int, 6> notes = {36, 48, 60, 72, 84, 96};
        const auto noteSamples = static_cast<std::size_t>(std::llround(0.35 * sr));
        std::vector<double> audio;
        audio.reserve(notes.size() * noteSamples);
        for (int midi : notes)
        {
            const double kcv = -1.875 * (static_cast<double>(midi - 36) / 12.0);
            for (std::size_t i = 0; i < noteSamples; ++i)
            {
                const double env = (i < 240) ? static_cast<double>(i) / 240.0
                    : ((i > noteSamples - 480) ? static_cast<double>(noteSamples - i) / 480.0 : 1.0);
                const auto out = vco.processSample(kcv, false, true, false, false, false, 4.691);
                audio.push_back(0.25 * env * out.audioOut);
            }
        }
        writeWavMono16(outDir + "/phase4_vco_scale_5oct.wav", sr, audio);
    }

    // 2. Preset waveforms (WTH/SQR/RANGE) + 350ms delayed Vibrato showcase (CLA, OBO, VLN, VCE)
    {
        const std::array<VoiceId, 4> voices = {
            VoiceId::Clarinet, VoiceId::Oboe, VoiceId::Violin, VoiceId::Voice};
        const auto segSamples = static_cast<std::size_t>(std::llround(1.10 * sr));
        std::vector<double> audio;
        audio.reserve(voices.size() * segSamples);

        for (VoiceId vid : voices)
        {
            Syn27Vco vco;
            Syn27Modulators mods;
            vco.prepare(sr);
            mods.prepare(sr);
            const auto& preset = syn28Preset(vid);
            const double kcv = -1.875 * (static_cast<double>(69 - 36) / 12.0); // A4
            for (std::size_t i = 0; i < segSamples; ++i)
            {
                const bool gate = i < static_cast<std::size_t>(0.95 * static_cast<double>(segSamples));
                const auto m = mods.processSample(preset.cv.lf, preset.cv.vbd, gate, false, false, 0.0);
                const auto v = vco.processSample(
                    kcv, preset.flags.foot32, preset.flags.foot16, preset.flags.foot4,
                    preset.flags.sqr, preset.flags.oToF, preset.cv.wth, 0.0, 0.0, 0.0, m.vibratoVolts);
                const double env = gate ? std::min(1.0, static_cast<double>(i) / 480.0)
                    : std::max(0.0, 1.0 - static_cast<double>(i - static_cast<std::size_t>(0.95 * static_cast<double>(segSamples))) / 2400.0);
                audio.push_back(0.25 * env * v.audioOut);
            }
        }
        writeWavMono16(outDir + "/phase4_vco_voices_pwm_vibrato.wav", sr, audio);
    }

    // 3. Auto Bend (AB -> BO) A/B comparison (WHS/VCE) + Touch Growl (13.83 Hz) monitor (TRB)
    {
        const auto total = static_cast<std::size_t>(std::llround(4.20 * sr));
        std::vector<double> audio(total, 0.0);
        const double rampSamples = std::max(1.0, 0.002 * sr); // 2 ms de-click attack/release

        auto renderSegment = [&](double segStartSec,
                                 double segEndSec,
                                 double keyOnSec,
                                 double keyOffSec,
                                 VoiceId voiceId,
                                 bool forceAbOff,
                                 bool useRealVcaEg,
                                 bool touchGrowl) {
            Syn26ControlLogic ctrl;
            Syn27Modulators mods;
            Syn27Vco vco;
            Syn26EnvelopeGenerator vcaEg(EnvelopeChannel::Vca);
            ctrl.prepare(sr);
            mods.prepare(sr);
            vco.prepare(sr);
            vcaEg.prepare(sr);

            const auto startIdx = static_cast<std::size_t>(std::llround(segStartSec * sr));
            const auto endIdx = std::min(total, static_cast<std::size_t>(std::llround(segEndSec * sr)));
            const auto& basePreset = syn28Preset(voiceId);
            auto flags = basePreset.flags;
            if (forceAbOff)
                flags.ab = false;

            double fastEnv = 0.0;
            for (std::size_t i = startIdx; i < endIdx; ++i)
            {
                const double t = static_cast<double>(i) / sr;
                const bool keyDown = (t >= keyOnSec) && (t < keyOffSec);
                SingleKeyboardInput in{};
                if (keyDown)
                    in.heldKeys[60] = 1u;

                if (touchGrowl && t >= 3.25 && t <= 4.12)
                    in.channelAftertouch = 0.85 * std::clamp((t - 3.25) / (3.65 - 3.25), 0.0, 1.0);

                SynthPanelState panel{};
                panel.voice = voiceId;
                panel.touchGrowl = touchGrowl;

                const auto c = ctrl.processSample(in, panel, flags);
                const double touchSMinus = -10.0 * in.channelAftertouch;
                const auto m = mods.processSample(
                    basePreset.cv.lf, basePreset.cv.vbd, c.gateHigh, false, panel.touchGrowl, touchSMinus);
                const auto v = vco.processSample(
                    c.kcvVolts, flags.foot32, flags.foot16, flags.foot4,
                    flags.sqr, flags.oToF, basePreset.cv.wth, 0.0, c.autoBendVolts, 0.0, 0.0);

                double amp = 0.0;
                if (useRealVcaEg)
                {
                    const double eg = vcaEg.processSample(
                        basePreset.cv.aa, basePreset.cv.as, basePreset.cv.ad,
                        c.gateHigh, c.retriggerPulse, c.sustainActive);
                    amp = 0.25 * (eg / Syn26EnvelopeGenerator::kLatchTripVolts);
                }
                else
                {
                    fastEnv = keyDown
                        ? std::min(1.0, fastEnv + 1.0 / rampSamples)
                        : std::max(0.0, fastEnv - 1.0 / rampSamples);
                    if (touchGrowl)
                    {
                        const double growlAm = std::clamp(1.0 + 0.22 * m.growlVolts, 0.15, 1.85);
                        amp = 0.20 * fastEnv * growlAm;
                    }
                    else
                    {
                        amp = 0.25 * fastEnv;
                    }
                }
                audio[i] = amp * v.audioOut;
            }
        };

        // Segment 1 (0.00-0.85 s): WHS reference with AB forced OFF
        renderSegment(0.00, 0.85, 0.02, 0.80, VoiceId::Whistle, true, false, false);
        // Segment 2 (0.95-1.80 s): WHS with AB=True (+2.385 st attack chirp, tau=18 ms)
        renderSegment(0.95, 1.80, 0.97, 1.75, VoiceId::Whistle, false, false, false);
        // Segment 3 (1.90-2.75 s): VCE with AB=True and real 106.6 ms VCA attack EG
        renderSegment(1.90, 2.75, 1.92, 2.70, VoiceId::Voice, false, true, false);
        // Segment 4 (2.90-4.20 s): TRB with Touch Growl AM monitor ramping up over 3.25..3.65 s
        renderSegment(2.90, 4.20, 2.92, 4.12, VoiceId::Trombone, false, false, true);

        writeWavMono16(outDir + "/phase4_vco_autobend_growl.wav", sr, audio);
    }
}

void renderPhase5Audition(const std::string& outDir, double sr)
{
    using namespace dx900::synth::dsp;

    // 1. 6-voice VCF + VCF EG + PEAK showcase (6.0 s): TRB, HRN, CLA, OBO, FLT, SY2
    {
        const std::array<VoiceId, 6> voices = {
            VoiceId::Trombone,
            VoiceId::Horn,
            VoiceId::Clarinet,
            VoiceId::Oboe,
            VoiceId::Flute,
            VoiceId::SyntheSound2};
        const auto segSamples = static_cast<std::size_t>(std::llround(1.00 * sr));
        std::vector<double> audio;
        audio.reserve(voices.size() * segSamples);

        for (VoiceId vid : voices)
        {
            Syn27Vco vco;
            Syn26EnvelopeGenerator vcfEg(EnvelopeChannel::Vcf);
            Syn26EnvelopeGenerator vcaEg(EnvelopeChannel::Vca);
            Syn27Vcf vcf;
            vco.prepare(sr);
            vcfEg.prepare(sr);
            vcaEg.prepare(sr);
            vcf.prepare(sr);

            const auto& preset = syn28Preset(vid);
            const double kcvSyn26 = -1.875 * (69.0 - 36.0) / 12.0; // A4
            const double kcvPhys = Syn27Vcf::kcvSyn26ToPhysicalVolts(kcvSyn26);
            const auto gateOffSample = static_cast<std::size_t>(std::llround(0.82 * sr));

            for (std::size_t i = 0; i < segSamples; ++i)
            {
                const bool gate = i < gateOffSample;
                const double feo = vcfEg.processSample(
                    preset.cv.fa, preset.cv.fs, preset.cv.fd, gate, false, preset.flags.ps);
                const double aeo = vcaEg.processSample(
                    preset.cv.aa, preset.cv.as, preset.cv.ad, gate, false, preset.flags.ps);
                const auto v = vco.processSample(
                    kcvSyn26,
                    preset.flags.foot32,
                    preset.flags.foot16,
                    preset.flags.foot4,
                    preset.flags.sqr,
                    preset.flags.oToF,
                    preset.cv.wth);
                const auto f = vcf.processSample(
                    0.35 * v.audioOut,
                    kcvPhys,
                    preset.cv.cof,
                    preset.flags.kf1,
                    preset.flags.kf2,
                    preset.cv.fe,
                    feo,
                    preset.cv.pea,
                    0.0,
                    preset.flags.oToF,
                    preset.flags.oToF ? v.pulseOut : 0.0);
                const double vcaGain = std::clamp(aeo / 7.985, 0.0, 1.0);
                audio.push_back(1.20 * f.audioOut * vcaGain);
            }
        }
        writeWavMono16(outDir + "/phase5_vcf_presets_showcase.wav", sr, audio);
    }

    // 2. PEAK VCA (resonance sweep), WOW (+S+ brilliance sweep), and GROWL (4.8 s)
    {
        const auto segSamples = static_cast<std::size_t>(std::llround(1.60 * sr));
        std::vector<double> audio(3u * segSamples, 0.0);

        // Segment 1 (0.00-1.60 s): PEA swept from +8.81 V (k=0) to +4.545 V (k=3.29) on A2 sawtooth
        {
            Syn27Vco vco;
            Syn27Vcf vcf;
            vco.prepare(sr);
            vcf.prepare(sr);
            const auto& vln = syn28Preset(VoiceId::Violin);
            const double kcvSyn26 = -1.875 * (45.0 - 36.0) / 12.0; // A2 -> 110 Hz @ 8'
            const double kcvPhys = Syn27Vcf::kcvPhysicalFromMidi(63.0);
            for (std::size_t i = 0; i < segSamples; ++i)
            {
                const double t = static_cast<double>(i) / static_cast<double>(segSamples);
                const double pea = 8.810 + (4.545 - 8.810) * std::min(1.0, t / 0.85);
                const double env = (i < 480) ? static_cast<double>(i) / 480.0
                    : ((i > segSamples - 960) ? static_cast<double>(segSamples - i) / 960.0 : 1.0);
                const auto v = vco.processSample(kcvSyn26, false, true, false, false, false, 4.691);
                const auto f = vcf.processSample(
                    0.32 * v.audioOut,
                    kcvPhys,
                    vln.cv.cof,
                    true,
                    false,
                    vln.cv.fe,
                    0.0,
                    pea);
                audio[i] = 1.60 * env * f.audioOut;
            }
        }

        // Segment 2 (1.60-3.20 s): HORN with WOW (+S+) ramping 0 -> +9 V
        {
            Syn27Vco vco;
            Syn26EnvelopeGenerator vcfEg(EnvelopeChannel::Vcf);
            Syn27Vcf vcf;
            vco.prepare(sr);
            vcfEg.prepare(sr);
            vcf.prepare(sr);
            const auto& hrn = syn28Preset(VoiceId::Horn);
            const double kcvSyn26 = -1.875 * (57.0 - 36.0) / 12.0; // A3
            const double kcvPhys = Syn27Vcf::kcvSyn26ToPhysicalVolts(kcvSyn26);
            for (std::size_t i = 0; i < segSamples; ++i)
            {
                const double t = static_cast<double>(i) / sr;
                const bool gate = t < 1.42;
                const double wowSPlus = std::clamp((t - 0.15) / 0.90, 0.0, 1.0) * 9.5;
                const double feo = vcfEg.processSample(hrn.cv.fa, hrn.cv.fs, hrn.cv.fd, gate, false, hrn.flags.ps);
                const auto v = vco.processSample(
                    kcvSyn26, hrn.flags.foot32, hrn.flags.foot16, hrn.flags.foot4,
                    hrn.flags.sqr, hrn.flags.oToF, hrn.cv.wth);
                const auto f = vcf.processSample(
                    0.35 * v.audioOut,
                    kcvPhys,
                    hrn.cv.cof,
                    hrn.flags.kf1,
                    hrn.flags.kf2,
                    hrn.cv.fe,
                    feo,
                    hrn.cv.peaWowOn,
                    0.0,
                    false,
                    0.0,
                    true,
                    wowSPlus);
                const double env = gate ? std::min(1.0, static_cast<double>(i) / 480.0)
                    : std::max(0.0, 1.0 - (t - 1.42) / 0.15);
                audio[segSamples + i] = 1.60 * env * f.audioOut;
            }
        }

        // Segment 3 (3.20-4.80 s): TRB with Touch Growl sweeping cutoff via R74 = 820k
        {
            Syn27Vco vco;
            Syn27Modulators mods;
            Syn26EnvelopeGenerator vcfEg(EnvelopeChannel::Vcf);
            Syn27Vcf vcf;
            vco.prepare(sr);
            mods.prepare(sr);
            vcfEg.prepare(sr);
            vcf.prepare(sr);
            const auto& trb = syn28Preset(VoiceId::Trombone);
            const double kcvSyn26 = -1.875 * (57.0 - 36.0) / 12.0; // A3
            const double kcvPhys = Syn27Vcf::kcvSyn26ToPhysicalVolts(kcvSyn26);
            for (std::size_t i = 0; i < segSamples; ++i)
            {
                const double t = static_cast<double>(i) / sr;
                const bool gate = t < 1.42;
                const double sMinus = -10.0 * std::clamp((t - 0.15) / 0.35, 0.0, 1.0);
                const auto m = mods.processSample(trb.cv.lf, trb.cv.vbd, gate, false, true, sMinus);
                const double feo = vcfEg.processSample(trb.cv.fa, trb.cv.fs, trb.cv.fd, gate, false, trb.flags.ps);
                const auto v = vco.processSample(
                    kcvSyn26, trb.flags.foot32, trb.flags.foot16, trb.flags.foot4,
                    trb.flags.sqr, trb.flags.oToF, trb.cv.wth);
                const auto f = vcf.processSample(
                    0.35 * v.audioOut,
                    kcvPhys,
                    trb.cv.cof,
                    trb.flags.kf1,
                    trb.flags.kf2,
                    trb.cv.fe,
                    feo,
                    trb.cv.pea,
                    m.growlVolts);
                const double env = gate ? std::min(1.0, static_cast<double>(i) / 480.0)
                    : std::max(0.0, 1.0 - (t - 1.42) / 0.15);
                audio[2u * segSamples + i] = 1.60 * env * f.audioOut;
            }
        }

        writeWavMono16(outDir + "/phase5_vcf_peak_wow_growl.wav", sr, audio);
    }

    // 3. O-F FM comparison (3.2 s): Sitar (O-F OFF vs ON), Bassoon (O-F OFF vs ON)
    {
        struct OfSeg
        {
            VoiceId voice;
            bool ofEnable;
            double midi;
        };
        constexpr std::array<OfSeg, 4> kSegs = {{
            {VoiceId::Sitar, false, 57.0},
            {VoiceId::Sitar, true, 57.0},
            {VoiceId::Bassoon, false, 60.0},
            {VoiceId::Bassoon, true, 60.0},
        }};
        const auto segSamples = static_cast<std::size_t>(std::llround(0.80 * sr));
        std::vector<double> audio;
        audio.reserve(kSegs.size() * segSamples);

        for (const auto& seg : kSegs)
        {
            Syn27Vco vco;
            Syn26EnvelopeGenerator vcfEg(EnvelopeChannel::Vcf);
            Syn26EnvelopeGenerator vcaEg(EnvelopeChannel::Vca);
            Syn27Vcf vcf;
            vco.prepare(sr);
            vcfEg.prepare(sr);
            vcaEg.prepare(sr);
            vcf.prepare(sr);

            const auto& preset = syn28Preset(seg.voice);
            const double kcvSyn26 = -1.875 * (seg.midi - 36.0) / 12.0;
            const double kcvPhys = Syn27Vcf::kcvSyn26ToPhysicalVolts(kcvSyn26);
            const auto gateOff = static_cast<std::size_t>(std::llround(0.68 * sr));
            for (std::size_t i = 0; i < segSamples; ++i)
            {
                const bool gate = i < gateOff;
                const double feo = vcfEg.processSample(
                    preset.cv.fa, preset.cv.fs, preset.cv.fd, gate, false, preset.flags.ps);
                const double aeo = vcaEg.processSample(
                    preset.cv.aa, preset.cv.as, preset.cv.ad, gate, false, preset.flags.ps);
                const auto v = vco.processSample(
                    kcvSyn26,
                    preset.flags.foot32,
                    preset.flags.foot16,
                    preset.flags.foot4,
                    preset.flags.sqr,
                    seg.ofEnable,
                    preset.cv.wth);
                const auto f = vcf.processSample(
                    0.32 * v.audioOut,
                    kcvPhys,
                    preset.cv.cof,
                    preset.flags.kf1,
                    preset.flags.kf2,
                    preset.cv.fe,
                    feo,
                    preset.cv.pea,
                    0.0,
                    seg.ofEnable,
                    seg.ofEnable ? v.pulseOut : 0.0);
                const double vcaGain = std::clamp(aeo / 7.985, 0.0, 1.0);
                audio.push_back(1.40 * f.audioOut * vcaGain);
            }
        }
        writeWavMono16(outDir + "/phase5_vcf_of_fm_sitar_bassoon.wav", sr, audio);
    }
}

void renderPhase6Audition(const std::string& outDir, double sr)
{
    using namespace dx900::synth::dsp;

    auto renderVoiceNotes = [&](
        VoiceId vid,
        const std::vector<int>& midis,
        double noteSec,
        double gateFrac,
        bool overrideHpf = false,
        bool hp1 = false,
        bool hp2 = false,
        bool overrideVce = false,
        bool vce = false,
        double outScale = 1.6) {
        Syn26ControlLogic ctrl;
        Syn26EnvelopeGenerator vcfEg(EnvelopeChannel::Vcf);
        Syn26EnvelopeGenerator vcaEg(EnvelopeChannel::Vca);
        Syn27Modulators mods;
        Syn27Vco vco;
        Syn27Vcf vcf;
        Syn27Vca vca;
        Syn27Hpf hpf;
        Syn27VoiceFilterAndOutput outBlock;

        ctrl.prepare(sr);
        vcfEg.prepare(sr);
        vcaEg.prepare(sr);
        mods.prepare(sr);
        vco.prepare(sr);
        vcf.prepare(sr);
        vca.prepare(sr);
        hpf.prepare(sr);
        outBlock.prepare(sr);

        const auto& preset = syn28Preset(vid);
        const bool effHp1 = overrideHpf ? hp1 : preset.flags.hp1;
        const bool effHp2 = overrideHpf ? hp2 : preset.flags.hp2;
        const bool effVce = overrideVce ? vce : preset.flags.vce;

        const auto noteSamples = static_cast<std::size_t>(std::llround(noteSec * sr));
        const auto gateSamples = static_cast<std::size_t>(std::llround(gateFrac * noteSec * sr));
        std::vector<double> out;
        out.reserve(midis.size() * noteSamples);

        for (int midi : midis)
        {
            SingleKeyboardInput in{};
            SynthPanelState panel{};
            panel.voice = vid;
            for (std::size_t i = 0; i < noteSamples; ++i)
            {
                in.heldKeys[static_cast<std::size_t>(midi)] = (i < gateSamples) ? 1u : 0u;
                const auto c = ctrl.processSample(in, panel, preset.flags);
                const double feo = vcfEg.processSample(
                    preset.cv.fa, preset.cv.fs, preset.cv.fd, c.gateHigh, c.retriggerPulse, c.sustainActive);
                const double aeo = vcaEg.processSample(
                    preset.cv.aa, preset.cv.as, preset.cv.ad, c.gateHigh, c.retriggerPulse, c.sustainActive);
                const auto m = mods.processSample(preset.cv.lf, preset.cv.vbd, c.gateHigh, false, false, 0.0);
                const auto v = vco.processSample(
                    c.kcvVolts, preset.flags.foot32, preset.flags.foot16, preset.flags.foot4,
                    preset.flags.sqr, preset.flags.oToF, preset.cv.wth, 0.0, c.autoBendVolts, 0.0, m.vibratoVolts);
                const auto f = vcf.processSample(
                    0.35 * v.audioOut,
                    Syn27Vcf::kcvSyn26ToPhysicalVolts(c.kcvVolts),
                    preset.cv.cof, preset.flags.kf1, preset.flags.kf2,
                    preset.cv.fe, feo, preset.cv.pea, m.growlVolts,
                    preset.flags.oToF, preset.flags.oToF ? v.pulseOut : 0.0);
                const double yVca = vca.processSample(f.audioOut, aeo, preset.cv.lev);
                const double yHpf = hpf.processSample(yVca, effHp1, effHp2);
                const double ySyo = outBlock.processSample(yHpf, effVce, 1.0);
                out.push_back(outScale * ySyo);
            }
        }
        return out;
    };

    // 1. Voice Filter VCE OFF (Direct) vs ON (3-band 707/1174/2843 Hz formants) (6.4 s)
    {
        const std::vector<int> phrase = {48, 52, 55, 60}; // C3-E3-G3-C4
        auto dir = renderVoiceNotes(VoiceId::Voice, phrase, 0.80, 0.85, false, false, false, true, false, 2.2);
        auto vf = renderVoiceNotes(VoiceId::Voice, phrase, 0.80, 0.85, false, false, false, true, true, 1.8);
        dir.insert(dir.end(), vf.begin(), vf.end());
        writeWavMono16(outDir + "/phase6_voice_filter_vce_vs_direct.wav", sr, dir);
    }

    // 2. HPF modes (TRP HP2 OFF vs ON, OBO HP1 OFF vs ON) & Trombone VCA(AEO+LEV) (4.8 s)
    {
        std::vector<double> audio;
        auto append = [&](const std::vector<double>& seg) { audio.insert(audio.end(), seg.begin(), seg.end()); };
        append(renderVoiceNotes(VoiceId::Trumpet, {60}, 0.80, 0.85, true, false, false, false, false, 1.3));
        append(renderVoiceNotes(VoiceId::Trumpet, {60}, 0.80, 0.85, true, false, true, false, false, 1.3));
        append(renderVoiceNotes(VoiceId::Oboe, {64}, 0.80, 0.85, true, false, false, false, false, 1.8));
        append(renderVoiceNotes(VoiceId::Oboe, {64}, 0.80, 0.85, true, true, false, false, false, 2.2));
        append(renderVoiceNotes(VoiceId::Trombone, {57, 64}, 0.80, 0.85, false, false, false, false, false, 2.0));
        writeWavMono16(outDir + "/phase6_hpf_trp_obo_vca_lev.wav", sr, audio);
    }

    // 3. Full E2E Showcase of 8 Presets (TRB, TRP, HRN, OBO, FLT, STR, VCE, SY2) (8.0 s)
    {
        const std::array<VoiceId, 8> voices = {
            VoiceId::Trombone,
            VoiceId::Trumpet,
            VoiceId::Horn,
            VoiceId::Oboe,
            VoiceId::Flute,
            VoiceId::Sitar,
            VoiceId::Voice,
            VoiceId::SyntheSound2};
        std::vector<double> audio;
        for (VoiceId vid : voices)
        {
            const int midi = (vid == VoiceId::Sitar || vid == VoiceId::Trombone) ? 57 : 64;
            const double scale = (vid == VoiceId::Trumpet || vid == VoiceId::SyntheSound1) ? 1.2 : 2.0;
            auto seg = renderVoiceNotes(vid, {midi}, 1.00, 0.80, false, false, false, false, false, scale);
            audio.insert(audio.end(), seg.begin(), seg.end());
        }
        writeWavMono16(outDir + "/phase6_full_synth_presets_showcase.wav", sr, audio);
    }
}

void renderAll16Presets(const std::string& outWavPath, double sr)
{
    using namespace dx900::synth::dsp;

    const auto noteSamples = static_cast<std::size_t>(std::llround(1.50 * sr));
    const auto gapSamples = static_cast<std::size_t>(std::llround(0.50 * sr));
    const auto slotSamples = noteSamples + gapSamples;
    const auto fadeSamples = static_cast<std::size_t>(std::llround(0.015 * sr));
    constexpr double kUniformScale = 1.40;
    constexpr int kMidiC4 = 60;

    std::vector<double> audio;
    audio.reserve(kNumVoices * slotSamples);

    for (std::size_t idx = 0; idx < kNumVoices; ++idx)
    {
        const auto vid = static_cast<VoiceId>(idx);
        const auto& preset = syn28Preset(vid);

        Syn26ControlLogic ctrl;
        Syn26EnvelopeGenerator vcfEg(EnvelopeChannel::Vcf);
        Syn26EnvelopeGenerator vcaEg(EnvelopeChannel::Vca);
        Syn27Modulators mods;
        Syn27Vco vco;
        Syn27Vcf vcf;
        Syn27Vca vca;
        Syn27Hpf hpf;
        Syn27VoiceFilterAndOutput outBlock;

        ctrl.prepare(sr);
        vcfEg.prepare(sr);
        vcaEg.prepare(sr);
        mods.prepare(sr);
        vco.prepare(sr);
        vcf.prepare(sr);
        vca.prepare(sr);
        hpf.prepare(sr);
        outBlock.prepare(sr);

        SingleKeyboardInput in{};
        SynthPanelState panel{};
        panel.voice = vid;

        for (std::size_t i = 0; i < slotSamples; ++i)
        {
            in.heldKeys[static_cast<std::size_t>(kMidiC4)] = (i < noteSamples) ? 1u : 0u;
            const auto c = ctrl.processSample(in, panel, preset.flags);
            const double feo = vcfEg.processSample(
                preset.cv.fa, preset.cv.fs, preset.cv.fd, c.gateHigh, c.retriggerPulse, c.sustainActive);
            const double aeo = vcaEg.processSample(
                preset.cv.aa, preset.cv.as, preset.cv.ad, c.gateHigh, c.retriggerPulse, c.sustainActive);
            const auto m = mods.processSample(preset.cv.lf, preset.cv.vbd, c.gateHigh, false, false, 0.0);
            const auto v = vco.processSample(
                c.kcvVolts, preset.flags.foot32, preset.flags.foot16, preset.flags.foot4,
                preset.flags.sqr, preset.flags.oToF, preset.cv.wth, 0.0, c.autoBendVolts, 0.0, m.vibratoVolts);
            const auto f = vcf.processSample(
                0.35 * v.audioOut,
                Syn27Vcf::kcvSyn26ToPhysicalVolts(c.kcvVolts),
                preset.cv.cof, preset.flags.kf1, preset.flags.kf2,
                preset.cv.fe, feo, preset.cv.pea, m.growlVolts,
                preset.flags.oToF, preset.flags.oToF ? v.pulseOut : 0.0);
            const double yVca = vca.processSample(f.audioOut, aeo, preset.cv.lev);
            const double yHpf = hpf.processSample(yVca, preset.flags.hp1, preset.flags.hp2);
            const double ySyo = outBlock.processSample(yHpf, preset.flags.vce, 1.0);

            double slotFade = 1.0;
            if (i + fadeSamples >= slotSamples)
            {
                slotFade = static_cast<double>(slotSamples - 1u - i) / static_cast<double>(fadeSamples);
            }
            audio.push_back(kUniformScale * ySyo * slotFade);
        }
    }

    writeWavMono16(outWavPath, sr, audio);
}

void renderPhase7Audition(const std::string& outDir, double sr)
{
    using namespace dx900::synth::dsp;

    // 1. All 16 presets (TRB..SY2) at C4 (1.5 s gate + 0.5 s release, volume = 0.85)
    {
        const auto noteSamples = static_cast<std::size_t>(std::llround(1.50 * sr));
        const auto releaseSamples = static_cast<std::size_t>(std::llround(0.50 * sr));
        const auto slotSamples = noteSamples + releaseSamples;
        const auto fadeSamples = static_cast<std::size_t>(std::llround(0.015 * sr));

        std::vector<double> audio;
        audio.reserve(kNumVoices * slotSamples);

        DX900MonoSynthEngine engine;
        engine.prepare(sr);

        for (std::size_t idx = 0; idx < kNumVoices; ++idx)
        {
            engine.reset();
            SingleKeyboardInput in{};
            SynthPanelState panel{};
            panel.voice = static_cast<VoiceId>(idx);
            panel.volume = 0.85;

            for (std::size_t i = 0; i < slotSamples; ++i)
            {
                in.heldKeys[60] = (i < noteSamples) ? 1u : 0u;
                double y = engine.processSample(in, panel).audioMono;
                if (i + fadeSamples >= slotSamples)
                {
                    y *= static_cast<double>(slotSamples - 1u - i) / static_cast<double>(fadeSamples);
                }
                audio.push_back(y);
            }
        }
        writeWavMono16(outDir + "/phase7_engine_all_16_presets.wav", sr, audio);
    }

    // 2. Effects & Touch Effects showcase via integrated DX900MonoSynthEngine
    {
        std::vector<double> audio;
        DX900MonoSynthEngine engine;
        engine.prepare(sr);

        auto appendSegment = [&](double durSec, auto&& setupStep) {
            engine.reset();
            const auto n = static_cast<std::size_t>(std::llround(durSec * sr));
            const auto fade = static_cast<std::size_t>(std::llround(0.015 * sr));
            for (std::size_t i = 0; i < n; ++i)
            {
                const double t = static_cast<double>(i) / sr;
                SingleKeyboardInput in{};
                SynthPanelState panel{};
                panel.volume = 0.80;
                setupStep(t, in, panel);
                double y = engine.processSample(in, panel).audioMono;
                if (i + fade >= n)
                {
                    y *= static_cast<double>(n - 1u - i) / static_cast<double>(fade);
                }
                audio.push_back(y);
            }
        };

        // Seg 1: Portamento glide (Trombone C3 -> C5 -> C3)
        appendSegment(1.80, [](double t, SingleKeyboardInput& in, SynthPanelState& panel) {
            panel.voice = VoiceId::Trombone;
            panel.portamento = 0.65;
            if (t < 0.45)
                in.heldKeys[48] = 1u;
            else if (t < 1.15)
                in.heldKeys[72] = 1u;
            else if (t < 1.65)
                in.heldKeys[48] = 1u;
        });

        // Seg 2: HOLD + REPEAT (Piccolo C4 held briefly, released under HOLD+REPEAT)
        appendSegment(1.80, [](double t, SingleKeyboardInput& in, SynthPanelState& panel) {
            panel.voice = VoiceId::Piccolo;
            panel.hold = (t < 1.55);
            panel.repeat = true;
            if (t >= 0.02 && t < 0.30)
                in.heldKeys[60] = 1u;
        });

        // Seg 3: SUSTAIN + BRILLIANCE sweep (Trombone C4)
        appendSegment(1.80, [](double t, SingleKeyboardInput& in, SynthPanelState& panel) {
            panel.voice = VoiceId::Trombone;
            panel.sustain = true;
            panel.brilliance = std::clamp(t / 1.40, 0.0, 1.0);
            if (t < 0.90)
                in.heldKeys[60] = 1u;
        });

        // Seg 4: Transpose Down -> Neutral -> Up (Flute C4)
        appendSegment(1.50, [](double t, SingleKeyboardInput& in, SynthPanelState& panel) {
            panel.voice = VoiceId::Flute;
            if (t < 0.45)
                panel.transpose = TransposeMode::Down;
            else if (t < 0.95)
                panel.transpose = TransposeMode::Neutral;
            else
                panel.transpose = TransposeMode::Up;
            if (t < 1.35)
                in.heldKeys[60] = 1u;
        });

        // Seg 5: Touch UP then Touch DOWN (Trombone C4)
        appendSegment(1.60, [](double t, SingleKeyboardInput& in, SynthPanelState& panel) {
            panel.voice = VoiceId::Trombone;
            panel.touchSensitivity = 0.80;
            if (t < 0.80)
            {
                panel.touchUp = true;
                in.channelAftertouch = std::clamp((t - 0.15) / 0.35, 0.0, 0.90);
            }
            else
            {
                panel.touchDown = true;
                in.channelAftertouch = std::clamp((t - 0.95) / 0.35, 0.0, 0.90);
            }
            if (t < 1.50)
                in.heldKeys[60] = 1u;
        });

        // Seg 6: Touch VIBRATO (Clarinet C4)
        appendSegment(1.40, [](double t, SingleKeyboardInput& in, SynthPanelState& panel) {
            panel.voice = VoiceId::Clarinet;
            panel.touchVibrato = true;
            panel.touchSensitivity = 0.80;
            in.channelAftertouch = std::clamp((t - 0.15) / 0.35, 0.0, 0.90);
            if (t < 1.25)
                in.heldKeys[60] = 1u;
        });

        // Seg 7: Touch WOW (Horn A3)
        appendSegment(1.40, [](double t, SingleKeyboardInput& in, SynthPanelState& panel) {
            panel.voice = VoiceId::Horn;
            panel.touchWow = true;
            panel.touchSensitivity = 0.80;
            in.channelAftertouch = std::clamp((t - 0.15) / 0.65, 0.0, 0.95);
            if (t < 1.25)
                in.heldKeys[57] = 1u;
        });

        // Seg 8: Touch GROWL (Trombone A3)
        appendSegment(1.40, [](double t, SingleKeyboardInput& in, SynthPanelState& panel) {
            panel.voice = VoiceId::Trombone;
            panel.touchGrowl = true;
            panel.touchSensitivity = 0.85;
            in.channelAftertouch = std::clamp((t - 0.15) / 0.45, 0.0, 0.95);
            if (t < 1.25)
                in.heldKeys[57] = 1u;
        });

        writeWavMono16(outDir + "/phase7_engine_effects_touch_showcase.wav", sr, audio);
    }
}

void renderSoundEffectAudition(const std::string& outDir, double sr)
{
    using namespace dx900::synth::dsp;

    auto renderSingleMode = [&](const std::string& filename,
                                double totalSec,
                                double onEndSec,
                                auto configureFn) {
        Ef11SoundEffect se;
        se.prepare(sr);
        const auto total = static_cast<std::size_t>(std::llround(totalSec * sr));
        std::vector<double> audio(total, 0.0);
        for (std::size_t i = 0; i < total; ++i)
        {
            const double t = static_cast<double>(i) / sr;
            SoundEffectPanelState panel{};
            configureFn(t, t < onEndSec, panel);
            audio[i] = se.processSample(panel).audioOut;
        }
        writeWavMono16(outDir + "/" + filename, sr, audio);
    };

    // 1. se_01_wind.wav (6 s: WIND ON 0..4.5 s with LFO speed & CUTOFF sweeps, OFF 4.5..6.0 s)
    renderSingleMode("se_01_wind.wav", 6.0, 4.5, [](double t, bool active, SoundEffectPanelState& p) {
        p.wind = active;
        p.lfoSpeed = 0.20 + 0.35 * (0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * t / 4.5));
        p.cutoff = 0.25 + 0.50 * std::clamp(t / 4.0, 0.0, 1.0);
        p.volume = 0.75;
    });

    // 2. se_02_wave.wav (7 s: WAVE ON 0..5.5 s with slow surf LFO & CUTOFF motion, OFF 5.5..7.0 s)
    renderSingleMode("se_02_wave.wav", 7.0, 5.5, [](double t, bool active, SoundEffectPanelState& p) {
        p.wave = active;
        p.lfoSpeed = 0.14 + 0.10 * std::sin(2.0 * std::numbers::pi * t / 5.5);
        p.cutoff = 0.35 + 0.25 * (t / 5.5);
        p.volume = 0.78;
    });

    // 3. se_03_astro.wav (6 s: ASTRO ON 0..4.5 s with LFO speed & CUTOFF sci-fi sweeps, OFF 4.5..6.0 s)
    renderSingleMode("se_03_astro.wav", 6.0, 4.5, [](double t, bool active, SoundEffectPanelState& p) {
        p.astro = active;
        p.lfoSpeed = 0.30 + 0.40 * std::clamp(t / 4.0, 0.0, 1.0);
        p.cutoff = 0.25 + 0.55 * (0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * t / 3.0));
        p.volume = 0.80;
    });

    // 4. se_04_thunder.wav (7 s: THUNDER ON 0..5.5 s with multiple thunderclaps & LFO speed variation, OFF 5.5..7.0 s)
    renderSingleMode("se_04_thunder.wav", 7.0, 5.5, [](double t, bool active, SoundEffectPanelState& p) {
        p.thunder = active;
        p.lfoSpeed = (t < 2.5) ? 0.40 : 0.58;
        p.cutoff = 0.30 + 0.25 * std::clamp(t / 5.0, 0.0, 1.0);
        p.volume = 0.80;
    });

    // 5. se_05_all_4_and_synth_mix.wav (12 s: WIND -> WAVE -> ASTRO -> THUNDER + Synth & WIND layer)
    {
        DX900MonoSynthEngine engine;
        engine.prepare(sr);
        const auto total = static_cast<std::size_t>(std::llround(12.0 * sr));
        std::vector<double> audio(total, 0.0);

        for (std::size_t i = 0; i < total; ++i)
        {
            const double t = static_cast<double>(i) / sr;
            SingleKeyboardInput in{};
            SynthPanelState panel{};
            panel.voice = VoiceId::SyntheSound1;
            panel.volume = 0.70;
            panel.soundEffect.volume = 0.75;

            if (t < 2.2)
            {
                panel.soundEffect.wind = (t < 1.8);
                panel.soundEffect.lfoSpeed = 0.35;
                panel.soundEffect.cutoff = 0.55;
            }
            else if (t < 4.6)
            {
                const double tl = t - 2.2;
                panel.soundEffect.wave = (tl < 2.0);
                panel.soundEffect.lfoSpeed = 0.22;
                panel.soundEffect.cutoff = 0.45;
            }
            else if (t < 7.0)
            {
                const double tl = t - 4.6;
                panel.soundEffect.astro = (tl < 1.8);
                panel.soundEffect.lfoSpeed = 0.45;
                panel.soundEffect.cutoff = 0.50;
            }
            else if (t < 9.5)
            {
                const double tl = t - 7.0;
                panel.soundEffect.thunder = (tl < 2.0);
                panel.soundEffect.lfoSpeed = 0.48;
                panel.soundEffect.cutoff = 0.38;
            }
            else
            {
                // Synth (Synthe Sound I) + WIND layered together
                const double tl = t - 9.5;
                panel.soundEffect.wind = (tl < 2.0);
                panel.soundEffect.lfoSpeed = 0.38;
                panel.soundEffect.cutoff = 0.52;
                if (tl >= 0.2 && tl < 1.8)
                {
                    in.heldKeys[60] = 1u;
                }
            }
            audio[i] = engine.processSample(in, panel).audioMono;
        }
        writeWavMono16(outDir + "/se_05_all_4_and_synth_mix.wav", sr, audio);
    }
}

void renderSoundEffectSlowAudition(const std::string& outDir, double sr)
{
    using namespace dx900::synth::dsp;

    auto renderSlow = [&](const std::string& filename,
                          double totalSec,
                          double onEndSec,
                          bool wind,
                          bool wave,
                          bool astro,
                          bool thunder,
                          double lfoSpeed,
                          double cutoff,
                          double volume) {
        Ef11SoundEffect se;
        se.prepare(sr);
        const auto total = static_cast<std::size_t>(std::llround(totalSec * sr));
        std::vector<double> audio(total, 0.0);
        for (std::size_t i = 0; i < total; ++i)
        {
            const double t = static_cast<double>(i) / sr;
            const bool active = (t < onEndSec);
            SoundEffectPanelState panel{};
            panel.wind = active && wind;
            panel.wave = active && wave;
            panel.astro = active && astro;
            panel.thunder = active && thunder;
            panel.lfoSpeed = lfoSpeed;
            panel.cutoff = cutoff;
            panel.volume = volume;
            audio[i] = se.processSample(panel).audioOut;
        }
        writeWavMono16(outDir + "/" + filename, sr, audio);
    };

    renderSlow("se_slow_01_wind.wav", 12.0, 10.2, true, false, false, false, 0.03, 0.45, 0.75);
    renderSlow("se_slow_02_wave.wav", 14.0, 12.2, false, true, false, false, 0.00, 0.45, 0.80);
    renderSlow("se_slow_03_astro.wav", 12.0, 10.2, false, false, true, false, 0.05, 0.40, 0.80);
    renderSlow("se_slow_04_thunder.wav", 14.0, 12.0, false, false, false, true, 0.08, 0.40, 0.80);
}

} // namespace

int main(int argc, char* argv[])
{
    std::string outPath = "out.wav";
    std::string phase4Dir;
    std::string phase5Dir;
    std::string phase6Dir;
    std::string phase7Dir;
    std::string soundEffectDir;
    std::string soundEffectSlowDir;
    std::string all16WavPath;
    double seconds = 0.5;
    double sampleRate = 48000.0;

    for (int i = 1; i < argc; ++i)
    {
        const std::string arg = argv[i];
        if (arg == "--out" && i + 1 < argc)
        {
            outPath = argv[++i];
        }
        else if (arg == "--phase4-audition" && i + 1 < argc)
        {
            phase4Dir = argv[++i];
        }
        else if (arg == "--phase5-audition" && i + 1 < argc)
        {
            phase5Dir = argv[++i];
        }
        else if (arg == "--phase6-audition" && i + 1 < argc)
        {
            phase6Dir = argv[++i];
        }
        else if (arg == "--phase7-audition" && i + 1 < argc)
        {
            phase7Dir = argv[++i];
        }
        else if (arg == "--sound-effect" && i + 1 < argc)
        {
            soundEffectDir = argv[++i];
        }
        else if (arg == "--sound-effect-slow" && i + 1 < argc)
        {
            soundEffectSlowDir = argv[++i];
        }
        else if (arg == "--all-16-presets" && i + 1 < argc)
        {
            all16WavPath = argv[++i];
        }
        else if (arg == "--seconds" && i + 1 < argc)
        {
            seconds = std::max(0.01, std::stod(argv[++i]));
        }
        else if (arg == "--sr" && i + 1 < argc)
        {
            sampleRate = std::max(8000.0, std::stod(argv[++i]));
        }
    }

    if (!phase4Dir.empty())
    {
        try
        {
            renderPhase4Audition(phase4Dir, sampleRate);
            return 0;
        }
        catch (const std::exception& e)
        {
            std::cerr << e.what() << "\n";
            return 1;
        }
    }

    if (!phase5Dir.empty())
    {
        try
        {
            renderPhase5Audition(phase5Dir, sampleRate);
            return 0;
        }
        catch (const std::exception& e)
        {
            std::cerr << e.what() << "\n";
            return 1;
        }
    }

    if (!phase6Dir.empty())
    {
        try
        {
            renderPhase6Audition(phase6Dir, sampleRate);
            return 0;
        }
        catch (const std::exception& e)
        {
            std::cerr << e.what() << "\n";
            return 1;
        }
    }

    if (!phase7Dir.empty())
    {
        try
        {
            renderPhase7Audition(phase7Dir, sampleRate);
            return 0;
        }
        catch (const std::exception& e)
        {
            std::cerr << e.what() << "\n";
            return 1;
        }
    }

    if (!soundEffectDir.empty())
    {
        try
        {
            renderSoundEffectAudition(soundEffectDir, sampleRate);
            return 0;
        }
        catch (const std::exception& e)
        {
            std::cerr << e.what() << "\n";
            return 1;
        }
    }

    if (!soundEffectSlowDir.empty())
    {
        try
        {
            renderSoundEffectSlowAudition(soundEffectSlowDir, sampleRate);
            return 0;
        }
        catch (const std::exception& e)
        {
            std::cerr << e.what() << "\n";
            return 1;
        }
    }

    if (!all16WavPath.empty())
    {
        try
        {
            renderAll16Presets(all16WavPath, sampleRate);
            return 0;
        }
        catch (const std::exception& e)
        {
            std::cerr << e.what() << "\n";
            return 1;
        }
    }

    dx900::synth::dsp::DX900MonoSynthEngine engine;
    engine.prepare(sampleRate);

    dx900::synth::dsp::SingleKeyboardInput input{};
    input.heldKeys[60] = 1u;
    dx900::synth::dsp::SynthPanelState panel{};

    const auto totalSamples = static_cast<std::size_t>(std::llround(seconds * sampleRate));
    std::vector<double> audio(totalSamples, 0.0);
    for (std::size_t i = 0; i < totalSamples; ++i)
    {
        audio[i] = engine.processSample(input, panel).audioMono;
    }

    try
    {
        writeWavMono16(outPath, sampleRate, audio);
    }
    catch (const std::exception& e)
    {
        std::cerr << e.what() << '\n';
        return 1;
    }
    std::cout << "Rendered " << totalSamples << " samples to " << outPath << '\n';
    return 0;
}
