# =====================================================================
# keiso plugin template - CMakeLists.txt
#
# Copy this whole folder to start a new plugin, then replace every
# PLACEHOLDER (see TEMPLATE-NOTES.md for the full list):
#   ReviTape    display name, e.g. "ReviComp 2A"
#   ReviTape   CMake project/target, no spaces, e.g. ReviComp2A
#   REVITAPE  upper-case form, e.g. REVICOMP2A
#   RTAP    4-char plugin code, e.g. RC2A (identifier: once
#                      shipped, never change it)
#   52544150  the same code as 8 hex digits, e.g. 52433241
#   com.keiso.revitape      e.g. com.keiso.revicomp2a
#   Analog tape saturator in the style of classic studio tape machines, combining recorder, tape formulation and tape speed models.    one line, no trademark product names
#   1.2.0        e.g. 1.0.0
#   Fx  e.g. "Fx Dynamics" (instrument: "Instrument")
#   kAudioUnitType_Effect   kAudioUnitType_Effect (instrument:
#                      kAudioUnitType_MusicDevice)
# =====================================================================
cmake_minimum_required(VERSION 3.22)
# Deployment target MUST be set before project() (standing rule).
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS version")
project(ReviTape VERSION 1.2.0)
include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.10 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)
juce_add_plugin(ReviTape
    COMPANY_NAME "keiso"
    COMPANY_COPYRIGHT "Copyright (c) 2026 keiso"
    BUNDLE_ID "com.keiso.revitape"
    PLUGIN_MANUFACTURER_CODE Keis
    PLUGIN_CODE RTAP
    FORMATS VST3 AU Standalone
    PRODUCT_NAME "ReviTape"
    DESCRIPTION "Analog tape saturator in the style of classic studio tape machines, combining recorder, tape formulation and tape speed models."
    # Effect default. For an instrument set IS_SYNTH TRUE and
    # NEEDS_MIDI_INPUT TRUE instead.
    IS_SYNTH FALSE NEEDS_MIDI_INPUT FALSE NEEDS_MIDI_OUTPUT FALSE IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx
    AU_MAIN_TYPE kAudioUnitType_Effect)
juce_generate_juce_header(ReviTape)
target_sources(ReviTape PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/ParameterSnapshot.h Source/PluginDSP.h)
target_compile_definitions(ReviTape PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(ReviTape PRIVATE juce::juce_audio_utils juce::juce_audio_processors juce::juce_dsp juce::juce_gui_basics PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# Headless DSP test harness (Linux local check). Build with
# -DREVITAPE_BUILD_TESTS=ON and run the produced console app.
option(REVITAPE_BUILD_TESTS "Build the DSP test harness" OFF)
if(REVITAPE_BUILD_TESTS)
    juce_add_console_app(ReviTapeTest PRODUCT_NAME "ReviTapeTest" VERSION 1.2.0)
    juce_generate_juce_header(ReviTapeTest)
    target_sources(ReviTapeTest PRIVATE Test/TestMain.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/ParameterSnapshot.h Source/PluginDSP.h)
    target_compile_definitions(ReviTapeTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JucePlugin_Name="ReviTape" JucePlugin_Desc="Analog tape saturator in the style of classic studio tape machines, combining recorder, tape formulation and tape speed models." JucePlugin_Manufacturer="keiso" JucePlugin_ManufacturerCode=0x4b656973 JucePlugin_PluginCode=0x52544150 JucePlugin_VersionString="1.2.0")
    target_link_libraries(ReviTapeTest PRIVATE juce::juce_audio_utils juce::juce_audio_processors juce::juce_dsp juce::juce_gui_basics PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
endif()

# UI capture tool (Linux local check): renders the editor without a
# window frame to ui-capture.png in the project folder. Build with
# -DREVITAPE_BUILD_CAPTURE=ON, run the console app from the
# project folder, then LOOK at the PNG for overflow / overlap /
# clipped labels (standing rule, 2026-12-07).
option(REVITAPE_BUILD_CAPTURE "Build the UI capture tool" OFF)
if(REVITAPE_BUILD_CAPTURE)
    juce_add_console_app(ReviTapeCapture PRODUCT_NAME "ReviTapeCapture" VERSION 1.2.0)
    juce_generate_juce_header(ReviTapeCapture)
    target_sources(ReviTapeCapture PRIVATE Tools/CaptureMain.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/ParameterSnapshot.h Source/PluginDSP.h)
    target_compile_definitions(ReviTapeCapture PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JucePlugin_Name="ReviTape" JucePlugin_Desc="Analog tape saturator in the style of classic studio tape machines, combining recorder, tape formulation and tape speed models." JucePlugin_Manufacturer="keiso" JucePlugin_ManufacturerCode=0x4b656973 JucePlugin_PluginCode=0x52544150 JucePlugin_VersionString="1.2.0")
    target_link_libraries(ReviTapeCapture PRIVATE juce::juce_audio_utils juce::juce_audio_processors juce::juce_dsp juce::juce_gui_basics PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
endif()
