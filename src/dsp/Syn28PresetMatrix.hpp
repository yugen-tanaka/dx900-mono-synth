// SYN-28 16-voice diode/resistor preset matrix and 13-stage op-amp converter model.
// Pure C++20, JUCE-free, zero-allocation.
#pragma once

#include "dsp/DX900MonoSynthTypes.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace dx900::synth::dsp
{

enum class Syn28StageId : std::size_t
{
    LF = 0,
    WTH,
    VBD,
    COF,
    PEA,
    FE,
    FA,
    FS,
    FD,
    AA,
    AS,
    AD,
    LEV
};

inline constexpr std::size_t kSyn28NumStages = 13u;

struct Syn28ResistorRow
{
    double lf = 0.0;
    double wth = 0.0;
    double vbd = 0.0;
    double cof = 0.0;
    double pea = 0.0;
    double fe = 0.0;
    double fa = 0.0;
    double fs = 0.0;
    double fd = 0.0;
    double aa = 0.0;
    double as = 0.0;
    double ad = 0.0;
    double lev = 0.0;
};

struct Syn28ControlVoltages
{
    double lf = 0.0;
    double wth = 0.0;
    double vbd = 0.0;
    double cof = 0.0;
    double pea = 0.0;
    double fe = 0.0;
    double fa = 0.0;
    double fs = 0.0;
    double fd = 0.0;
    double aa = 0.0;
    double as = 0.0;
    double ad = 0.0;
    double lev = 0.0;
    double peaWowOn = 0.0;
};

struct Syn28LogicFlags
{
    bool hp2 = false;
    bool hp1 = false;
    bool kf2 = false;
    bool kf1 = false;
    bool sqr = false;
    bool oToF = false;
    bool ps = false;
    bool ab = false;
    bool foot32 = false;
    bool foot16 = false;
    bool foot4 = false;
    bool tgm = false;
    bool vce = false;
};

struct Syn28VoicePreset
{
    VoiceId id = VoiceId::Trombone;
    double colActiveVolts = -14.12;
    Syn28ResistorRow resistorsOhm{};
    Syn28ControlVoltages cv{};
    Syn28LogicFlags flags{};
};

inline constexpr std::array<Syn28VoicePreset, kNumVoices> kSyn28Presets = {
    Syn28VoicePreset{
        VoiceId::Trombone,
        -14.117864,
        Syn28ResistorRow{
            150000.000000, 0.0, 0.0, 270000.000000,
            33000.000000, 6200.000000, 16000.000000, 20000.000000,
            270000.000000, 3300.000000, 18000.000000, 220000.000000,
            240000.000000
        },
        Syn28ControlVoltages{
            1.009362, 4.687435, -9.999784, -1.288129,
            8.810500, 4.998714, 2.117320, 5.294122,
            -1.574379, 9.097747, 5.882353, -1.182221,
            -0.617588, 4.546804
        },
        Syn28LogicFlags{
            false, false, false, true,
            false, false, false, false,
            true, false, false, false,
            false
        }
    },
    Syn28VoicePreset{
        VoiceId::Bassoon,
        -14.146266,
        Syn28ResistorRow{
            160000.000000, 0.0, 22000.000000, 12000.000000,
            0.0, 0.0, 0.0, 0.0,
            0.0, 20000.000000, 16000.000000, 260000.000000,
            160000.000000
        },
        Syn28ControlVoltages{
            0.952313, 4.687435, -3.569801, 2.734346,
            4.545393, -2.699900, -2.699900, 0.000000,
            -3.299876, 1.750222, 6.630955, -1.504409,
            -0.173749, 4.545393
        },
        Syn28LogicFlags{
            false, false, true, false,
            false, true, false, false,
            false, false, false, false,
            false
        }
    },
    Syn28VoicePreset{
        VoiceId::Trumpet,
        -14.128139,
        Syn28ResistorRow{
            130000.000000, 0.0, 33000.000000, 220000.000000,
            47000.000000, 6200.000000, 13000.000000, 24000.000000,
            270000.000000, 8200.000000, 20000.000000, 240000.000000,
            130000.000000
        },
        Syn28ControlVoltages{
            1.154949, 4.687435, -5.718625, -0.966011,
            7.544929, 5.002118, 2.543189, 4.414983,
            -1.573123, 3.858780, 5.297975, -1.357279,
            0.129548, 4.546805
        },
        Syn28LogicFlags{
            true, false, true, false,
            false, false, false, false,
            false, true, false, false,
            false
        }
    },
    Syn28VoicePreset{
        VoiceId::Horn,
        -14.127303,
        Syn28ResistorRow{
            160000.000000, 0.0, 15000.000000, 18000.000000,
            33000.000000, 9100.000000, 220000.000000, 22000.000000,
            820000.000000, 5600.000000, 27000.000000, 300000.000000,
            200000.000000
        },
        Syn28ControlVoltages{
            0.951128, 4.687435, -0.581784, 1.913175,
            8.813352, 3.507165, -0.966114, 4.816058,
            -2.731344, 5.503073, 3.924199, -1.745890,
            -0.440409, 4.546805
        },
        Syn28LogicFlags{
            false, false, false, true,
            false, false, false, false,
            true, false, false, true,
            false
        }
    },
    Syn28VoicePreset{
        VoiceId::Clarinet,
        -14.142293,
        Syn28ResistorRow{
            150000.000000, 0.0, 33000.000000, 5600.000000,
            51000.000000, 0.0, 0.0, 0.0,
            0.0, 18000.000000, 47000.000000, 620000.000000,
            240000.000000
        },
        Syn28ControlVoltages{
            1.010990, 4.687435, -5.714336, 5.508566,
            7.312903, -2.699900, -2.699900, 0.000000,
            -3.299876, 1.914922, 2.256722, -2.547149,
            -0.616062, 4.546806
        },
        Syn28LogicFlags{
            false, false, true, false,
            true, false, false, false,
            false, true, false, false,
            false
        }
    },
    Syn28VoicePreset{
        VoiceId::Oboe,
        -14.133965,
        Syn28ResistorRow{
            150000.000000, 56000.000000, 27000.000000, 4700.000000,
            0.0, 0.0, 0.0, 0.0,
            0.0, 10000.000000, 16000.000000, 620000.000000,
            200000.000000
        },
        Syn28ControlVoltages{
            1.010435, 7.211302, -4.765096, 6.496566,
            4.545393, -2.699900, -2.699900, 0.000000,
            -3.299876, 3.219951, 6.625189, -2.547592,
            -0.439910, 4.545393
        },
        Syn28LogicFlags{
            false, true, true, false,
            true, false, false, false,
            true, true, false, true,
            false
        }
    },
    Syn28VoicePreset{
        VoiceId::Flute,
        -14.127154,
        Syn28ResistorRow{
            150000.000000, 0.0, 27000.000000, 10000.000000,
            33000.000000, 9100.000000, 16000.000000, 16000.000000,
            200000.000000, 16000.000000, 16000.000000, 620000.000000,
            180000.000000
        },
        Syn28ControlVoltages{
            1.009981, 4.687435, -4.767619, 3.218544,
            8.813307, 3.507131, 2.118534, 6.621996,
            -0.968923, 2.118534, 6.621996, -2.547955,
            -0.322696, 4.546805
        },
        Syn28LogicFlags{
            false, false, false, false,
            false, false, false, false,
            true, true, false, false,
            false
        }
    },
    Syn28VoicePreset{
        VoiceId::Piccolo,
        -14.122067,
        Syn28ResistorRow{
            130000.000000, 0.0, 33000.000000, 4700.000000,
            47000.000000, 12000.000000, 16000.000000, 22000.000000,
            30000.000000, 13000.000000, 27000.000000, 160000.000000,
            180000.000000
        },
        Syn28ControlVoltages{
            1.154482, 4.687435, -5.720465, 6.491379,
            7.543640, 2.730163, 2.117869, 4.814273,
            1.596781, 2.542218, 3.922744, -0.387235,
            -0.323120, 4.546804
        },
        Syn28LogicFlags{
            false, false, false, false,
            false, false, false, false,
            false, false, true, true,
            false
        }
    },
    Syn28VoicePreset{
        VoiceId::Violin,
        -14.133081,
        Syn28ResistorRow{
            130000.000000, 0.0, 47000.000000, 3000.000000,
            82000.000000, 0.0, 0.0, 0.0,
            0.0, 82000.000000, 16000.000000, 330000.000000,
            220000.000000
        },
        Syn28ControlVoltages{
            1.155329, 4.687435, -6.992815, 9.982668,
            6.266804, -2.699900, -2.699900, 0.000000,
            -3.299876, 0.563082, 6.624775, -1.886584,
            -0.536337, 4.546805
        },
        Syn28LogicFlags{
            false, false, true, false,
            false, false, false, false,
            false, true, false, false,
            false
        }
    },
    Syn28VoicePreset{
        VoiceId::Sitar,
        -14.105802,
        Syn28ResistorRow{
            240000.000000, 0.0, 15000.000000, 200000.000000,
            0.0, 5600.000000, 3300.000000, 0.0,
            0.0, 3300.000000, 0.0, 0.0,
            200000.000000
        },
        Syn28ControlVoltages{
            0.655917, 4.687435, -0.596118, -0.795638,
            4.545393, 5.495194, 9.090273, 0.000000,
            -3.299876, 9.090273, 0.000000, -3.299876,
            -0.442022, 4.545393
        },
        Syn28LogicFlags{
            false, false, true, false,
            false, true, true, false,
            true, false, false, false,
            false
        }
    },
    Syn28VoicePreset{
        VoiceId::HawaiianGuitar,
        -14.101601,
        Syn28ResistorRow{
            180000.000000, 56000.000000, 0.0, 6800.000000,
            51000.000000, 8200.000000, 3300.000000, 0.0,
            430000.000000, 3900.000000, 20000.000000, 0.0,
            240000.000000
        },
        Syn28ControlVoltages{
            0.851595, 7.205522, -9.999784, 4.580890,
            7.304940, 3.852110, 9.087670, 0.000000,
            -2.217672, 7.742824, 5.288023, -3.299876,
            -0.618605, 4.546802
        },
        Syn28LogicFlags{
            false, false, true, false,
            false, false, false, false,
            false, true, false, false,
            false
        }
    },
    Syn28VoicePreset{
        VoiceId::ElectricGuitar,
        -14.108078,
        Syn28ResistorRow{
            200000.000000, 150000.000000, 15000.000000, 6200.000000,
            47000.000000, 12000.000000, 3300.000000, 0.0,
            820000.000000, 5600.000000, 0.0, 820000.000000,
            300000.000000
        },
        Syn28ControlVoltages{
            0.773578, 5.627955, -0.594601, 4.995472,
            7.540670, 2.727745, 9.091684, 0.000000,
            -2.732118, 5.496028, 0.000000, -2.732118,
            -0.794549, 4.546803
        },
        Syn28LogicFlags{
            false, false, true, false,
            true, false, false, false,
            true, false, false, true,
            false
        }
    },
    Syn28VoicePreset{
        VoiceId::Whistle,
        -14.137945,
        Syn28ResistorRow{
            120000.000000, 0.0, 0.0, 3600.000000,
            0.0, 0.0, 0.0, 0.0,
            0.0, 100000.000000, 13000.000000, 150000.000000,
            270000.000000
        },
        Syn28ControlVoltages{
            1.246330, 4.687435, -9.999784, 8.380021,
            4.545393, -2.699900, -2.699900, 0.000000,
            -3.299876, 0.468139, 8.156356, -0.189568,
            -0.714513, 4.545393
        },
        Syn28LogicFlags{
            false, false, false, false,
            false, false, false, true,
            false, false, true, false,
            false
        }
    },
    Syn28VoicePreset{
        VoiceId::Voice,
        -14.146853,
        Syn28ResistorRow{
            150000.000000, 43000.000000, 0.0, 7500.000000,
            0.0, 0.0, 0.0, 0.0,
            0.0, 82000.000000, 16000.000000, 160000.000000,
            220000.000000
        },
        Syn28ControlVoltages{
            1.011294, 7.977323, -9.999784, 4.195119,
            4.545393, -2.699900, -2.699900, 0.000000,
            -3.299876, 0.563546, 6.631230, -0.382123,
            -0.535398, 4.545393
        },
        Syn28LogicFlags{
            false, false, true, true,
            true, false, false, true,
            true, false, false, false,
            true
        }
    },
    Syn28VoicePreset{
        VoiceId::SyntheSound1,
        -14.137841,
        Syn28ResistorRow{
            150000.000000, 0.0, 0.0, 12000.000000,
            0.0, 6800.000000, 560000.000000, 20000.000000,
            220000.000000, 16000.000000, 56000.000000, 220000.000000,
            150000.000000
        },
        Syn28ControlVoltages{
            1.010694, 4.687435, -9.999784, 2.732890,
            4.545393, 4.591849, -2.018261, 5.301613,
            -1.179224, 2.119929, 1.893439, -1.179224,
            -0.086183, 4.545393
        },
        Syn28LogicFlags{
            false, false, false, false,
            false, false, false, false,
            true, false, false, false,
            false
        }
    },
    Syn28VoicePreset{
        VoiceId::SyntheSound2,
        -14.120835,
        Syn28ResistorRow{
            130000.000000, 0.0, 27000.000000, 0.0,
            0.0, 6800.000000, 3900.000000, 0.0,
            220000.000000, 5600.000000, 0.0, 220000.000000,
            200000.000000
        },
        Syn28ControlVoltages{
            1.154387, 4.687435, -4.769959, -2.699900,
            4.545393, 4.586706, 7.752918, 0.000000,
            -1.181775, 5.500703, 0.000000, -1.181775,
            -0.440894, 4.545393
        },
        Syn28LogicFlags{
            false, false, false, true,
            true, false, true, false,
            false, true, false, true,
            false
        }
    }
};

constexpr const Syn28VoicePreset& syn28Preset(VoiceId voice) noexcept
{
    const auto idx = static_cast<std::size_t>(voice);
    return kSyn28Presets[idx < kNumVoices ? idx : 0u];
}

namespace detail
{

struct Syn28StageCircuitParams
{
    double rFbOhm = 10000.0;
    double cFbFarads = 0.0;
    double rBiasOhm = 0.0;    // 0.0 = no bias resistor
    double vBiasRail = 0.0;
    double rClampOhm = 0.0;   // 0.0 = no clamp diode
    bool hasDutyTrim = false;
    bool hasWpJfet = false;
};

inline constexpr std::array<Syn28StageCircuitParams, kSyn28NumStages> kSyn28StageParams = {
    Syn28StageCircuitParams{10000.0, 0.0,     2200000.0, -15.0, 0.0,    false, false}, // LF  (IC7a)
    Syn28StageCircuitParams{10000.0, 0.0,     27000.0,   -15.0, 0.0,    true,  false}, // WTH (IC7b)
    Syn28StageCircuitParams{10000.0, 56.0e-9, 15000.0,    15.0, 0.0,    false, false}, // VBD (IC6a)
    Syn28StageCircuitParams{27000.0, 56.0e-9, 150000.0,   15.0, 2200.0, false, false}, // COF (IC6b)
    Syn28StageCircuitParams{10000.0, 56.0e-9, 33000.0,   -15.0, 0.0,    false, true},  // PEA (IC5a)
    Syn28StageCircuitParams{27000.0, 56.0e-9, 150000.0,   15.0, 2200.0, false, false}, // FE  (IC5b)
    Syn28StageCircuitParams{27000.0, 56.0e-9, 150000.0,   15.0, 2200.0, false, false}, // FA  (IC4a)
    Syn28StageCircuitParams{ 7500.0, 56.0e-9, 0.0,         0.0, 0.0,    false, false}, // FS  (IC4b)
    Syn28StageCircuitParams{33000.0, 56.0e-9, 150000.0,   15.0, 3300.0, false, false}, // FD  (IC3a)
    Syn28StageCircuitParams{27000.0, 56.0e-9, 150000.0,   15.0, 2200.0, false, false}, // AA  (IC3b)
    Syn28StageCircuitParams{ 7500.0, 56.0e-9, 0.0,         0.0, 0.0,    false, false}, // AS  (IC2a)
    Syn28StageCircuitParams{33000.0, 56.0e-9, 150000.0,   15.0, 3300.0, false, false}, // AD  (IC2b)
    Syn28StageCircuitParams{15000.0, 56.0e-9, 150000.0,   15.0, 2200.0, false, false}  // LEV (IC1a)
};

inline constexpr double kDiodeIs = 2.52e-9;
inline constexpr double kDiodeRs = 0.568;
inline constexpr double kDiodeN = 1.752;
inline constexpr double kSpiceVt = 0.02586492;
inline constexpr double kQ1JfetRonOhm = 100.0;
inline constexpr double kQ1JfetRoffOhm = 1.0e8;

inline double diodeCurrent(double vj) noexcept
{
    const double nvT = kDiodeN * kSpiceVt;
    const double arg = std::clamp(vj / nvT, -60.0, 60.0);
    return kDiodeIs * (std::exp(arg) - 1.0);
}

} // namespace detail

// KCL + 1S2473 Shockley diode solver.
inline double computeSyn28StageVoltage(
    Syn28StageId stage,
    double rMatOhm,
    double vColActive,
    double dutyTrimOhm = 5000.0,
    bool wpWowActive = false) noexcept
{
    const auto idx = static_cast<std::size_t>(stage);
    if (idx >= kSyn28NumStages)
        return 0.0;

    const auto& spec = detail::kSyn28StageParams[idx];

    double iIn = 0.0;
    if (rMatOhm > 0.0)
    {
        const double rEff = spec.hasWpJfet
            ? (rMatOhm + (wpWowActive ? detail::kQ1JfetRoffOhm : detail::kQ1JfetRonOhm))
            : rMatOhm;
        iIn += vColActive / rEff;
    }

    if (spec.rBiasOhm > 0.0)
    {
        const double biasR = spec.rBiasOhm + (spec.hasDutyTrim ? dutyTrimOhm : 0.0);
        iIn += spec.vBiasRail / biasR;
    }

    if (spec.rClampOhm <= 0.0)
    {
        const double vOut = -iIn * spec.rFbOhm;
        return std::clamp(vOut, -13.5, 13.5);
    }

    const double rSeries = detail::kDiodeRs + spec.rClampOhm;
    auto kclResidual = [&](double vj) noexcept -> double
    {
        const double id = detail::diodeCurrent(vj);
        const double vOut = vj + id * rSeries;
        return (vOut / spec.rFbOhm) + id + iIn;
    };

    double lo = -15.0;
    double hi = 1.5;
    for (int iter = 0; iter < 64; ++iter)
    {
        const double mid = 0.5 * (lo + hi);
        if (kclResidual(mid) < 0.0)
            lo = mid;
        else
            hi = mid;
    }
    const double vjSol = 0.5 * (lo + hi);
    const double vOut = vjSol + detail::diodeCurrent(vjSol) * rSeries;
    return std::clamp(vOut, -13.5, 13.5);
}

// Small-signal RC time constant (seconds) for the stage's 56 nF feedback capacitor.
inline double syn28StageTimeConstantSeconds(Syn28StageId stage, double vOutTarget = 0.0) noexcept
{
    const auto idx = static_cast<std::size_t>(stage);
    if (idx >= kSyn28NumStages)
        return 0.0;

    const auto& spec = detail::kSyn28StageParams[idx];
    if (spec.cFbFarads <= 0.0)
        return 0.0;

    double rEff = spec.rFbOhm;
    if (spec.rClampOhm > 0.0 && vOutTarget > 0.45)
    {
        const double iD = std::max(1.0e-9, (vOutTarget - 0.55) / (spec.rClampOhm + detail::kDiodeRs));
        const double rD = (detail::kDiodeN * detail::kSpiceVt) / iD;
        const double rBranch = spec.rClampOhm + detail::kDiodeRs + rD;
        rEff = 1.0 / (1.0 / spec.rFbOhm + 1.0 / rBranch);
    }
    return rEff * spec.cFbFarads;
}

// Zero-allocation per-sample RC smoother modeling SYN-28's 56 nF feedback capacitors.
class Syn28ConverterSmoother
{
public:
    void prepare(double sampleRate) noexcept
    {
        sampleRate_ = (sampleRate > 0.0) ? sampleRate : 48000.0;
    }

    void reset(VoiceId voice, bool wpWowActive = false) noexcept
    {
        const auto& preset = syn28Preset(voice);
        state_ = preset.cv;
        if (wpWowActive)
            state_.pea = preset.cv.peaWowOn;
    }

    Syn28ControlVoltages processSample(VoiceId voice, bool wpWowActive = false) noexcept
    {
        const auto& preset = syn28Preset(voice);
        const auto& target = preset.cv;

        // LF and WTH have no feedback capacitors (instantaneous).
        state_.lf = target.lf;
        state_.wth = target.wth;

        const double peaTarget = wpWowActive ? target.peaWowOn : target.pea;

        state_.vbd = stepOnePole(Syn28StageId::VBD, state_.vbd, target.vbd);
        state_.cof = stepOnePole(Syn28StageId::COF, state_.cof, target.cof);
        state_.pea = stepOnePole(Syn28StageId::PEA, state_.pea, peaTarget);
        state_.fe  = stepOnePole(Syn28StageId::FE,  state_.fe,  target.fe);
        state_.fa  = stepOnePole(Syn28StageId::FA,  state_.fa,  target.fa);
        state_.fs  = stepOnePole(Syn28StageId::FS,  state_.fs,  target.fs);
        state_.fd  = stepOnePole(Syn28StageId::FD,  state_.fd,  target.fd);
        state_.aa  = stepOnePole(Syn28StageId::AA,  state_.aa,  target.aa);
        state_.as  = stepOnePole(Syn28StageId::AS,  state_.as,  target.as);
        state_.ad  = stepOnePole(Syn28StageId::AD,  state_.ad,  target.ad);
        state_.lev = stepOnePole(Syn28StageId::LEV, state_.lev, target.lev);
        state_.peaWowOn = target.peaWowOn;
        return state_;
    }

    const Syn28ControlVoltages& current() const noexcept { return state_; }

private:
    double stepOnePole(Syn28StageId stage, double currentVal, double targetVal) const noexcept
    {
        const double tau = syn28StageTimeConstantSeconds(stage, targetVal);
        if (tau <= 0.0)
            return targetVal;
        const double alpha = 1.0 - std::exp(-1.0 / (sampleRate_ * tau));
        return currentVal + alpha * (targetVal - currentVal);
    }

    double sampleRate_ = 48000.0;
    Syn28ControlVoltages state_{};
};

} // namespace dx900::synth::dsp
