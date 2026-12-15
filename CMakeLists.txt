cmake_minimum_required(VERSION 3.22)

project(MyReverb VERSION 0.0.1)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_subdirectory(JUCE)

juce_add_plugin(MyReverb
    COMPANY_NAME "tidA"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD TRUE
    PLUGIN_MANUFACTURER_CODE Adit
    PLUGIN_CODE Mrvb
    FORMATS AU VST3 Standalone
    PRODUCT_NAME "Goonj")

target_sources(MyReverb
    PRIVATE
        PluginEditor.cpp
        PluginProcessor.cpp
        VelvetDiffuser.cpp)

target_compile_definitions(MyReverb
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(MyReverb
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Offline test for the velvet diffuser: a plain console program, not part of the plugin.
add_executable(VelvetTest tests/VelvetTest.cpp VelvetDiffuser.cpp)
target_include_directories(VelvetTest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(VelvetTest PRIVATE juce::juce_recommended_warning_flags)