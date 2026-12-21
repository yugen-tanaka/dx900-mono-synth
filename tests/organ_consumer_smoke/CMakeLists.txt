cmake_minimum_required(VERSION 3.22)

project(dx900_organ_consumer_smoke LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(DX900_MONO_SYNTH_CMAKE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../cmake" CACHE PATH
    "Directory containing FindOrFetchDX900MonoSynth.cmake")
include("${DX900_MONO_SYNTH_CMAKE_DIR}/FindOrFetchDX900MonoSynth.cmake")

add_executable(organ_consumer_smoke main.cpp)
target_link_libraries(organ_consumer_smoke PRIVATE dx900_mono_synth_dsp)
target_compile_features(organ_consumer_smoke PRIVATE cxx_std_20)

if(MSVC)
    target_compile_options(organ_consumer_smoke PRIVATE /W4)
else()
    target_compile_options(organ_consumer_smoke PRIVATE -Wall -Wextra -Wpedantic -Wshadow)
endif()
