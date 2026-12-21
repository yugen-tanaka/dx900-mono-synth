# Resolves the header-only `dx900_mono_synth_dsp` target cleanly in both:
#   1. A multi-repo R&D workspace (local `../dx900-mono-synth`, `../dx-900-mono-synth`, or `../rd-dx-900-mono-synth`), and
#   2. A standalone public plugin repository (FetchContent fallback from GitHub).

include_guard(GLOBAL)

if(TARGET dx900_mono_synth_dsp)
    return()
endif()

set(_dx900_default_synth_dir "")
foreach(_cand_name IN ITEMS "dx900-mono-synth" "dx-900-mono-synth" "rd-dx-900-mono-synth")
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../${_cand_name}/CMakeLists.txt")
        get_filename_component(_dx900_default_synth_dir
            "${CMAKE_CURRENT_SOURCE_DIR}/../${_cand_name}" REALPATH)
        break()
    endif()
endforeach()

set(DX900_MONO_SYNTH_DIR "${_dx900_default_synth_dir}" CACHE PATH
    "Optional path to a local dx900-mono-synth checkout; if empty or missing, FetchContent downloads it.")

# Import only the pure C++20 `dx900_mono_synth_dsp` INTERFACE target without pulling
# in its own JUCE plugin or Catch2 test targets.
set(DX900_MONO_SYNTH_BUILD_TESTS OFF CACHE BOOL "Build dx900-mono-synth tests" FORCE)
set(DX900_MONO_SYNTH_BUILD_PLUGIN OFF CACHE BOOL "Build dx900-mono-synth plugin" FORCE)

if(DX900_MONO_SYNTH_DIR AND EXISTS "${DX900_MONO_SYNTH_DIR}/CMakeLists.txt")
    message(STATUS "DX900: Using local dx900-mono-synth at ${DX900_MONO_SYNTH_DIR}")
    add_subdirectory("${DX900_MONO_SYNTH_DIR}"
        "${CMAKE_BINARY_DIR}/_deps/dx900_mono_synth_build"
        EXCLUDE_FROM_ALL)
else()
    message(STATUS "DX900: Fetching dx900-mono-synth from GitHub via FetchContent")
    include(FetchContent)
    FetchContent_Declare(
        dx900_mono_synth
        GIT_REPOSITORY https://github.com/yugen-tanaka/dx900-mono-synth.git
        GIT_TAG main
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(dx900_mono_synth)
endif()

if(NOT TARGET dx900_mono_synth_dsp)
    message(FATAL_ERROR "Failed to resolve target dx900_mono_synth_dsp")
endif()
