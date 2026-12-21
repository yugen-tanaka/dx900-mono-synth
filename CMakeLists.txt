cmake_minimum_required(VERSION 3.22)

project(dx900-mono-synth VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    add_compile_options($<$<COMPILE_LANGUAGE:C,CXX>:/utf-8>)
endif()

option(DX900_MONO_SYNTH_BUILD_TESTS "Build Catch2 DSP/Plugin unit tests and render CLI" ON)
option(DX900_MONO_SYNTH_BUILD_PLUGIN "Build JUCE 8 VST3/AU/AUv3/Standalone plugin" ON)
option(DX900_MONO_SYNTH_ENABLE_AUV3 "Enable AUv3 target on Apple platforms (macOS / iOS)" ON)

# Pure C++20, JUCE-free, zero-allocation DSP target reusable by the full DX900 organ plugin.
add_library(dx900_mono_synth_dsp INTERFACE)
target_include_directories(dx900_mono_synth_dsp INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
)
target_compile_features(dx900_mono_synth_dsp INTERFACE cxx_std_20)

function(dx900_mono_synth_apply_warnings target_name)
    if(MSVC)
        target_compile_options(${target_name} PRIVATE /W4)
    else()
        target_compile_options(${target_name} PRIVATE -Wall -Wextra -Wpedantic -Wshadow)
    endif()
endfunction()

include(FetchContent)

if(DX900_MONO_SYNTH_BUILD_PLUGIN)
    FetchContent_Declare(
        JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.18-security
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(JUCE)

    set(DX900_MONO_SYNTH_BUNDLE_ID "com.yuguenorgan.dx900monosynth" CACHE STRING "Apple bundle identifier for DX900 Mono Synth")

    if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
        set(DX900_MONO_SYNTH_FORMATS Standalone)
        if(DX900_MONO_SYNTH_ENABLE_AUV3)
            list(APPEND DX900_MONO_SYNTH_FORMATS AUv3)
        endif()
    elseif(APPLE)
        set(DX900_MONO_SYNTH_FORMATS VST3 AU Standalone)
        if(DX900_MONO_SYNTH_ENABLE_AUV3)
            list(APPEND DX900_MONO_SYNTH_FORMATS AUv3)
        endif()
    else()
        set(DX900_MONO_SYNTH_FORMATS VST3 Standalone)
    endif()

    juce_add_plugin(DX900MonoSynth
        COMPANY_NAME "Yuguen Organ"
        IS_SYNTH TRUE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE
        BUNDLE_ID "${DX900_MONO_SYNTH_BUNDLE_ID}"
        PLUGIN_MANUFACTURER_CODE YgOr
        PLUGIN_CODE DX9M
        FORMATS ${DX900_MONO_SYNTH_FORMATS}
        PRODUCT_NAME "DX900 Mono Synth"
        ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/icon_1024.png"
        ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/assets/icon_256.png"
        VST3_AUTO_MANIFEST FALSE
        VST3_CATEGORIES "Instrument" "Synth"
        AU_MAIN_TYPE kAudioUnitType_MusicDevice
        HARDENED_RUNTIME_ENABLED FALSE
        IPHONE_SCREEN_ORIENTATIONS UIInterfaceOrientationLandscapeLeft UIInterfaceOrientationLandscapeRight
        IPAD_SCREEN_ORIENTATIONS UIInterfaceOrientationLandscapeLeft UIInterfaceOrientationLandscapeRight UIInterfaceOrientationPortrait
    )

    target_sources(DX900MonoSynth PRIVATE
        src/plugin/DX900MonoSynthProcessor.cpp
        src/plugin/DX900MonoSynthEditor.cpp
        src/ui/DX900MonoSynthPanel.cpp
        src/ui/VoiceMatrixBank.cpp
        src/ui/EffectSwitchBank.cpp
        src/ui/UpperSynthControls.cpp
        src/ui/SoloAuditionKeyboard.cpp
        src/ui/SettingsOverlay.cpp
    )

    target_compile_features(DX900MonoSynth PUBLIC cxx_std_20)

    target_compile_definitions(DX900MonoSynth PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_ASIO=0
    )

    target_link_libraries(DX900MonoSynth PRIVATE
        dx900_mono_synth_dsp
        juce::juce_audio_utils
        juce::juce_gui_extra
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
    )

    if(APPLE)
        target_compile_options(DX900MonoSynth PUBLIC
            -Wno-unknown-warning-option
            -Wno-nontrivial-memcall
            -Wno-deprecated-declarations
        )
    endif()

    if(MSVC)
        set_source_files_properties(
            src/plugin/DX900MonoSynthProcessor.cpp
            src/plugin/DX900MonoSynthEditor.cpp
            src/ui/DX900MonoSynthPanel.cpp
            src/ui/VoiceMatrixBank.cpp
            src/ui/EffectSwitchBank.cpp
            src/ui/UpperSynthControls.cpp
            src/ui/SoloAuditionKeyboard.cpp
            src/ui/SettingsOverlay.cpp
            PROPERTIES COMPILE_OPTIONS /W4)
    else()
        set_source_files_properties(
            src/plugin/DX900MonoSynthProcessor.cpp
            src/plugin/DX900MonoSynthEditor.cpp
            src/ui/DX900MonoSynthPanel.cpp
            src/ui/VoiceMatrixBank.cpp
            src/ui/EffectSwitchBank.cpp
            src/ui/UpperSynthControls.cpp
            src/ui/SoloAuditionKeyboard.cpp
            src/ui/SettingsOverlay.cpp
            PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Wpedantic;-Wshadow")
    endif()
endif()

if(DX900_MONO_SYNTH_BUILD_TESTS)
    include(CTest)

    FetchContent_Declare(
        Catch2
        GIT_REPOSITORY https://github.com/catchorg/Catch2.git
        GIT_TAG v3.7.1
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(Catch2)
    list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
    include(Catch)

    add_executable(dx900_mono_synth_dsp_tests
        tests/test_dsp_skeleton.cpp
        tests/test_syn28_parity.cpp
        tests/test_syn26_control_parity.cpp
        tests/test_syn26_envelope_parity.cpp
        tests/test_syn27_vco_modulators_parity.cpp
        tests/test_syn27_vcf_parity.cpp
        tests/test_syn27_vca_filters_touch_parity.cpp
        tests/test_ef11_sound_effect.cpp
        tests/test_engine_integration.cpp
    )
    target_link_libraries(dx900_mono_synth_dsp_tests PRIVATE dx900_mono_synth_dsp Catch2::Catch2WithMain)
    dx900_mono_synth_apply_warnings(dx900_mono_synth_dsp_tests)
    catch_discover_tests(dx900_mono_synth_dsp_tests)

    add_executable(dx900_mono_synth_render_cli tests/render_cli.cpp)
    target_link_libraries(dx900_mono_synth_render_cli PRIVATE dx900_mono_synth_dsp)
    dx900_mono_synth_apply_warnings(dx900_mono_synth_render_cli)

    if(DX900_MONO_SYNTH_BUILD_PLUGIN AND NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
        add_executable(dx900_mono_synth_plugin_tests tests/test_plugin_skeleton.cpp)
        target_link_libraries(dx900_mono_synth_plugin_tests PRIVATE
            DX900MonoSynth
            dx900_mono_synth_dsp
            juce::juce_audio_utils
            juce::juce_gui_extra
            Catch2::Catch2WithMain
        )
        dx900_mono_synth_apply_warnings(dx900_mono_synth_plugin_tests)
        catch_discover_tests(dx900_mono_synth_plugin_tests)

        add_executable(dx900_mono_synth_ui_preview tests/render_ui_preview.cpp)
        target_link_libraries(dx900_mono_synth_ui_preview PRIVATE
            DX900MonoSynth
            dx900_mono_synth_dsp
            juce::juce_audio_utils
            juce::juce_gui_extra
        )
        dx900_mono_synth_apply_warnings(dx900_mono_synth_ui_preview)
    endif()
endif()
