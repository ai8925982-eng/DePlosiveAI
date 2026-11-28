cmake_minimum_required(VERSION 3.22)
project(DePlosiveAI VERSION 1.0.0)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.4
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(DePlosiveAI
    COMPANY_NAME "DePlosive"
    PLUGIN_MANUFACTURER_CODE Dplo
    PLUGIN_CODE Dpai
    FORMATS VST3 Standalone
    PRODUCT_NAME "DePlosive AI"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    VST3_CATEGORIES Fx
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(DePlosiveAI PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(DePlosiveAI PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

if(MSVC)
    target_compile_options(DePlosiveAI PRIVATE /utf-8)
endif()

target_link_libraries(DePlosiveAI PRIVATE
    juce::juce_audio_utils
    juce::juce_dsp
    PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags)

# DSP unit test (no JUCE needed):  ctest --output-on-failure
enable_testing()
add_executable(engine_test tests/engine_test.cpp)
target_compile_definitions(engine_test PRIVATE _USE_MATH_DEFINES NOMINMAX)
if(MSVC)
    target_compile_options(engine_test PRIVATE /utf-8)
endif()
add_test(NAME engine_test COMMAND engine_test)
