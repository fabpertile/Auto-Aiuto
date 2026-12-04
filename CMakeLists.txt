cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "")
project(AUTOAIUTO VERSION 0.1.0)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 17)
include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.6 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

# Established WebRTC voice activity detector, kept isolated from the gain logic.
FetchContent_Declare(libfvad
    GIT_REPOSITORY https://github.com/dpirch/libfvad.git
    GIT_TAG 532ab666c20d3cfda38bca63abbb0f152706c369
    GIT_SHALLOW FALSE)
FetchContent_MakeAvailable(libfvad)
juce_add_plugin(AUTOAIUTO
    COMPANY_NAME "Fabio Pertile"
    BUNDLE_ID com.fabiopertile.autoaiuto
    PLUGIN_MANUFACTURER_CODE Fbio
    PLUGIN_CODE Auit
    FORMATS VST3
    PRODUCT_NAME "AUTO AIUTO"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    VST3_CATEGORIES Fx)
juce_generate_juce_header(AUTOAIUTO)
target_sources(AUTOAIUTO PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/DspV2/SpeechActivityDetector.cpp)
target_compile_definitions(AUTOAIUTO PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(AUTOAIUTO PRIVATE fvad juce::juce_audio_processors juce::juce_gui_basics PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

# Companion process: forwards localhost fader data to the macOS CoreMIDI IAC Bus.
if(APPLE)
    add_executable(AUTOAIUTO_MIDI_Bridge Source/MidiBridge.cpp)
    find_library(COREMIDI_FRAMEWORK CoreMIDI REQUIRED)
    find_library(COREFOUNDATION_FRAMEWORK CoreFoundation REQUIRED)
    target_link_libraries(AUTOAIUTO_MIDI_Bridge PRIVATE
        ${COREMIDI_FRAMEWORK}
        ${COREFOUNDATION_FRAMEWORK})
    set_target_properties(AUTOAIUTO_MIDI_Bridge PROPERTIES
        MACOSX_BUNDLE FALSE
        OUTPUT_NAME "AUTOAIUTO_MIDI_Bridge")
endif()
