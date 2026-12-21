<p align="center">
  <img src="assets/icon_256.png" width="128" height="128" alt="DX900 Mono Synth Icon">
</p>

<h1 align="center">DX900 Mono Synth</h1>
<p align="center">
  by <strong>Yuguen Organ (ゆうげんオルガン)</strong><br>
  1981 Vintage Analog Monophonic Preset Synthesizer &amp; Sound Effect Unit Physical Model<br>
  VST3 / macOS AudioUnit (AU) / AUv3 / Standalone
</p>
<p align="center">
  <img src="https://img.shields.io/badge/Windows-x64-0078D6?style=flat-square&logo=data%3Aimage%2Fsvg%2Bxml%3Bbase64%2CPHN2ZyB4bWxucz0iaHR0cDovL3d3dy53My5vcmcvMjAwMC9zdmciIHZpZXdCb3g9IjAgMCAyNCAyNCIgZmlsbD0id2hpdGUiPjxwYXRoIGQ9Ik0wIDMuNDQ5TDkuNzUgMi4xdjkuNDUxSDBtMTAuOTQ5LTkuNjAyTDI0IDB2MTEuNEgxMC45NDlNMCAxMi42aDkuNzV2OS40NTFMMCAyMC42OTlNMTAuOTQ5IDEyLjZIMjRWMjRsLTEyLjktMS44MDEiLz48L3N2Zz4%3D" alt="Windows x64">
  <img src="https://img.shields.io/badge/macOS-Universal-000000?style=flat-square&logo=apple&logoColor=white" alt="macOS Universal">
  <img src="https://img.shields.io/badge/Linux-x64-FCC624?style=flat-square&logo=linux&logoColor=black" alt="Linux x64">
  <a href="docs/IPAD_AUV3_NOTES.md"><img src="https://img.shields.io/badge/iPadOS-AUv3%20(Xcode)-333333?style=flat-square&logo=apple&logoColor=white" alt="iPadOS AUv3 (Xcode)"></a>
</p>
<p align="center">
  <img src="https://img.shields.io/badge/Formats-VST3%20%7C%20AU%20%7C%20AUv3%20%7C%20Standalone-B31D16?style=flat-square" alt="Formats: VST3 | AU | AUv3 | Standalone">
  <img src="https://img.shields.io/badge/Version-v0.1.0-D6980C?style=flat-square" alt="Version v0.1.0">
  <a href="LICENSE"><img src="https://img.shields.io/badge/License-GNU%20AGPLv3-562412?style=flat-square" alt="License: GNU AGPLv3"></a>
</p>

<p align="center">
  <img src="assets/gui_screenshot.png" alt="DX900 Mono Synth Plugin GUI">
</p>

<details>
<summary>Compact Panel &amp; Settings View Screenshots / コンパクト表示・設定画面スクリーンショット</summary>

<p align="center">
  <strong>Panel Only (Audition Keyboard Hidden)</strong><br>
  <img src="assets/gui_compact_screenshot.png" alt="DX900 Mono Synth Compact Panel">
</p>

<p align="center">
  <strong>Settings Overlay (MIDI Channel, Touch Input, Pitch Bend &amp; Fine Tune)</strong><br>
  <img src="assets/gui_settings_screenshot.png" alt="DX900 Mono Synth Settings Overlay">
</p>

</details>

---

## Overview / 概要

**DX900 Mono Synth** (`v0.1.0`) is a real-time C++20 physical modeling instrument (`JUCE 8`) inspired by the built-in monophonic preset synthesizer and analog sound effect unit of a 1981 Japanese electronic home organ (**DX900**). Every oscillator, filter, envelope generator, sample-and-hold/portamento stage, diode-resistor preset matrix, touch-expression circuit, and noise-based sound effect circuit is modeled in real time with **zero audio samples**.

**DX900 Mono Synth**（`v0.1.0`）は、1981年の日本製電子オルガン（DX900）に搭載されていたアナログ・モノフォニック・プリセット・シンセサイザーおよびサウンドエフェクト部に着想を得た、**Yuguen Organ（ゆうげんオルガン）** によるリアルタイム物理モデル音源プラグイン（C++20 / JUCE 8 / VST3・AU・AUv3・Standalone）です。オシレータ、フィルタ、エンベロープ、ポルタメント／サンプル&ホールド、プリセットマトリクス、タッチエクスプレッション回路、ノイズ系サウンドエフェクトに至るまで、オーディオサンプルを一切使用せず完全リアルタイム演算で再現しています。

Its pure C++20, JUCE-free, zero-allocation DSP core (`dx900_mono_synth_dsp`) is also designed for direct reuse in external CMake projects via `cmake/FindOrFetchDX900MonoSynth.cmake`.

---

## Key Features / 主な機能

- **16 Real-Time Modeled Analog Preset Voices (Zero Samples)**
  - Tactile 2&times;8 illuminated pushbutton matrix:
    - Top row: `TROMBONE`, `TRUMPET`, `CLARINET`, `FLUTE`, `VIOLIN`, `HAWAIIAN GUITAR`, `WHISTLE`, `SYNTHE SOUND I`
    - Bottom row: `BASSOON`, `HORN`, `OBOE`, `PICCOLO`, `SITAR`, `ELECTRIC GUITAR`, `VOICE`, `SYNTHE SOUND II`
  - All 16 voices are exposed as host programs for instant DAW recall.

- **Expressive `TOUCH EFFECT`, `EFFECT` &amp; Upper Strip Controls**
  - **`TOUCH EFFECT`**: `UP`, `DOWN`, `VIBRATO`, `WOW`, `GROWL`
  - **`EFFECT`**: `HOLD`, `REPEAT`, `SUSTAIN`
  - **`TRANSPOSE`** (`UP` +1 Oct / `N` Neutral / `DOWN` -1 Oct), **`VOLUME`**, **`BRILLIANCE`**, and **`PORTAMENTO`**

- **Built-in 4-Mode Analog `SOUND EFFECT` Generator**
  - Independent switches for **`WIND`**, **`WAVE`**, **`ASTRO`**, and **`THUNDER`** (playable with or without holding MIDI notes)
  - Dedicated **`VOLUME`**, **`CUT OFF`**, and **`L.F.O. SPEED`** sliders

- **37-Key Audition Keyboard (`C3`–`C6`)**
  - Mirrors the solo manual range with vertical drag-to-aftertouch expression
  - Toggleable show/hide button in the upper-right header for compact DAW and tablet layouts

- **Settings Overlay (Gear Icon) &amp; Audio Routing**
  - **`MIDI Input Channel`**: `Omni` or single channel (`Ch 1`–`Ch 16`)
  - **`Touch Input Source`**: `Aftertouch`, `Mod Wheel (CC#1)`, or `Aftertouch + Mod Wheel`
  - **`Pitch Bend Wheel`**: `Touch Up/Down`, `Pitch Bend (±2 st)`, or `Off`
  - **`Touch Sensitivity`** (`0`–`100%`) and **`Synthe Tune`** (`-50.0` to `+50.0 ct`)
  - Supports **MONO (1ch)** and **STEREO (2ch Dual-Mono)** outputs

---

## Download &amp; Installation / ダウンロードと導入方法

Pre-built binaries are published on the [GitHub Releases](../../releases) page (`.zip` archives for **Windows x64**, **macOS Universal `arm64+x86_64`**, and **Linux x64**).

### Windows (x64)
- **VST3**: Copy `DX900 Mono Synth.vst3` into `C:\Program Files\Common Files\VST3\`
- **Standalone**: Run `DX900 Mono Synth.exe` directly from any folder
- **Audio Driver Note**: The Standalone app uses **Windows Audio (WASAPI Shared / Exclusive / Low Latency)** and **DirectSound** (proprietary ASIO drivers are not bundled; `JUCE_ASIO=0`). To use an ASIO audio interface directly, load `DX900 Mono Synth.vst3` inside an ASIO-compatible DAW or VST3 host.

### macOS (Apple Silicon + Intel Universal)
- **VST3**: Copy `DX900 Mono Synth.vst3` to `/Library/Audio/Plug-Ins/VST3/`
- **AudioUnit (AU)**: Copy `DX900 Mono Synth.component` to `/Library/Audio/Plug-Ins/Components/`
- **Standalone / macOS AUv3**: Copy `DX900 Mono Synth.app` to `/Applications/` (the app bundle also contains the macOS AUv3 extension; launch the app once to register it with AUv3 hosts)

> [!IMPORTANT]
> **macOS Gatekeeper Notice (Unsigned Builds)**
> Because release builds are not Apple-notarized, macOS may show a *"cannot be opened / damaged"* warning on first launch. After copying the files, clear the quarantine attribute in Terminal:
> ```bash
> xattr -cr "/Library/Audio/Plug-Ins/VST3/DX900 Mono Synth.vst3"
> xattr -cr "/Library/Audio/Plug-Ins/Components/DX900 Mono Synth.component"
> xattr -cr "/Applications/DX900 Mono Synth.app"
> ```

### Linux (x64)
- **VST3**: Copy `DX900 Mono Synth.vst3` to `~/.vst3/`
- **Standalone**: Make `DX900 Mono Synth` executable (`chmod +x "DX900 Mono Synth"`) and run it

### iPadOS (AUv3 / Standalone)
- This app is **not** distributed on the App Store. See [docs/IPAD_AUV3_NOTES.md](docs/IPAD_AUV3_NOTES.md) for instructions on building and sideloading the AUv3 and Standalone targets from source using Xcode and a personal Apple ID.

---

## Build from Source / ソースからのビルド

Requirements: CMake &ge; 3.22, a C++20 compiler, Git, and internet access (to fetch `JUCE 8.0.18-security` and `Catch2 v3.7.1` via `FetchContent`).

```bash
# Configure & Build (Release VST3 / AU / AUv3 / Standalone / Catch2 Tests)
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel

# Run all 46 Catch2 DSP & Plugin unit tests
ctest --test-dir build --output-on-failure -V
```

*(On Linux, pass `-G Ninja` if using Ninja and prefix `ctest` with `xvfb-run -a` in headless environments; on macOS Universal builds, add `-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"`.)*

### Reusing the Pure C++20 DSP Core

To import only the JUCE-free, zero-allocation `dx900_mono_synth_dsp` INTERFACE target into another CMake project:

```cmake
include(path/to/cmake/FindOrFetchDX900MonoSynth.cmake)
target_link_libraries(your_target PRIVATE dx900_mono_synth_dsp)
```

---

## License &amp; Disclaimer / ライセンス・免責事項

- **License**: Released under the **GNU Affero General Public License v3.0 (AGPLv3)** (see [LICENSE](LICENSE)). Pre-built binaries combine AGPLv3 code (this project and [JUCE 8.0.18-security](https://github.com/juce-framework/JUCE/tree/8.0.18-security)) with permissive third-party components, including the bundled Steinberg VST 3 SDK 3.8.0 (MIT License).
- **Third-Party Licenses &amp; Notices**: See [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md) and [LICENSES/Apache-2.0.txt](LICENSES/Apache-2.0.txt) for full license texts and attributions of JUCE 8.0.18-security and its bundled dependencies. Optional GPLv3 SDKs (**Avid AAX SDK** and **Steinberg ASIO SDK**) are **not** built or linked (`JUCE_ASIO=0`, no `AAX` target).
- **Corresponding Source**: Full source code for this repository is available at <https://github.com/yugen-tanaka/dx900-mono-synth> (matching release tags), and the exact JUCE 8.0.18-security source is available at <https://github.com/juce-framework/JUCE/tree/8.0.18-security>.
- **Trademarks**: VST is a trademark of Steinberg Media Technologies GmbH, registered in Europe and other countries. Audio Units, macOS, and iPadOS are trademarks of Apple Inc., registered in the U.S. and other countries and regions.
- **Disclaimer**: *DX900 Mono Synth* is an independent software modeling project created by **Yuguen Organ (ゆうげんオルガン)**. It is not affiliated with, endorsed by, or sponsored by any hardware musical instrument manufacturer. Voice and effect names reflect classic electronic organ and analog synthesizer terminology.
