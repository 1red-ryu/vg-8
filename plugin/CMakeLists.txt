cmake_minimum_required(VERSION 3.22)
project(VG8Plugin VERSION 1.0.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# JUCE is shared with the other plugins in this folder. Override with -DJUCE_PATH=...
set(JUCE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/../../VoidLinkFL/JUCE" CACHE PATH "Path to the JUCE source tree")
add_subdirectory("${JUCE_PATH}" "${CMAKE_BINARY_DIR}/JUCE" EXCLUDE_FROM_ALL)
add_subdirectory(.. "${CMAKE_BINARY_DIR}/vg8" EXCLUDE_FROM_ALL)
include(../gui/CMakeLists.txt)

set(VG8_DEFINES JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0 NOMINMAX)
set(VG8_MODULES juce::juce_audio_utils juce::juce_audio_processors juce::juce_gui_extra)

juce_add_plugin(VG8
    PLUGIN_MANUFACTURER_CODE  Unfm
    PLUGIN_CODE               Vg8e
    COMPANY_NAME              "auxdealer"
    PRODUCT_NAME              "VG-8"
    BUNDLE_ID                 com.auxdealer.vg8
    FORMATS                   VST3
    IS_SYNTH                  FALSE
    NEEDS_MIDI_INPUT          TRUE
    NEEDS_MIDI_OUTPUT         TRUE
    IS_MIDI_EFFECT            FALSE
    COPY_PLUGIN_AFTER_BUILD   FALSE
    VST3_CATEGORIES           Fx Distortion)
target_sources(VG8 PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_compile_definitions(VG8 PUBLIC ${VG8_DEFINES})
target_link_libraries(VG8 PRIVATE vg8core vg8_art ${VG8_MODULES} PUBLIC juce::juce_recommended_config_flags)

# The same unit as an instrument, with another instrument plugin inside that plays the strings
set(ROMPLER_DEFINES ${VG8_DEFINES} VG8_ROMPLER=1 JUCE_PLUGINHOST_VST3=1 JUCE_PLUGINHOST_VST=0)
juce_add_plugin(VG8Rompler
    PLUGIN_MANUFACTURER_CODE  Unfm
    PLUGIN_CODE               Vg8i
    COMPANY_NAME              "auxdealer"
    PRODUCT_NAME              "VG-8 Rompler"
    BUNDLE_ID                 com.auxdealer.vg8rompler
    FORMATS                   VST3
    IS_SYNTH                  TRUE
    NEEDS_MIDI_INPUT          TRUE
    NEEDS_MIDI_OUTPUT         TRUE
    IS_MIDI_EFFECT            FALSE
    COPY_PLUGIN_AFTER_BUILD   FALSE
    VST3_CATEGORIES           Instrument Synth)
target_sources(VG8Rompler PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/RomplerHost.cpp)
target_compile_definitions(VG8Rompler PUBLIC ${ROMPLER_DEFINES})
target_link_libraries(VG8Rompler PRIVATE vg8core vg8_art ${VG8_MODULES} PUBLIC juce::juce_recommended_config_flags)

# Loads the built VST3 like a DAW and checks it
juce_add_console_app(HostCheck PRODUCT_NAME "HostCheck")
target_sources(HostCheck PRIVATE Test/HostCheck.cpp)
target_compile_definitions(HostCheck PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1
    JUCE_PLUGINHOST_VST3=1 JUCE_PLUGINHOST_VST=0)
target_link_libraries(HostCheck PRIVATE juce::juce_audio_processors juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)

# Renders the editor to a PNG and works its controls, without a host or a window
juce_add_console_app(EditorShot PRODUCT_NAME "EditorShot")
target_sources(EditorShot PRIVATE Test/EditorShot.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_include_directories(EditorShot PRIVATE Source)
target_compile_definitions(EditorShot PRIVATE ${VG8_DEFINES} JUCE_MODAL_LOOPS_PERMITTED=1
    JucePlugin_Name="VG-8" JucePlugin_WantsMidiInput=1 JucePlugin_ProducesMidiOutput=1 JucePlugin_IsMidiEffect=0 JucePlugin_IsSynth=0)
target_link_libraries(EditorShot PRIVATE vg8core vg8_art ${VG8_MODULES} PUBLIC juce::juce_recommended_config_flags)

# VG-8 Rompler with a real instrument in it: loading, strings, copies, state, pictures
juce_add_console_app(RomplerCheck PRODUCT_NAME "RomplerCheck")
target_sources(RomplerCheck PRIVATE Test/RomplerCheck.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/RomplerHost.cpp)
target_include_directories(RomplerCheck PRIVATE Source)
target_compile_definitions(RomplerCheck PRIVATE ${ROMPLER_DEFINES} JUCE_MODAL_LOOPS_PERMITTED=1
    JucePlugin_Name="VG-8 Rompler" JucePlugin_WantsMidiInput=1 JucePlugin_ProducesMidiOutput=1 JucePlugin_IsMidiEffect=0 JucePlugin_IsSynth=1)
target_link_libraries(RomplerCheck PRIVATE vg8core vg8_art ${VG8_MODULES} PUBLIC juce::juce_recommended_config_flags)

# How much processor time the window costs, look by look. Start it through hidden.py
juce_add_console_app(GuiCost PRODUCT_NAME "GuiCost")
target_sources(GuiCost PRIVATE Test/GuiCost.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_include_directories(GuiCost PRIVATE Source)
target_compile_definitions(GuiCost PRIVATE ${VG8_DEFINES} JUCE_MODAL_LOOPS_PERMITTED=1
    JucePlugin_Name="VG-8" JucePlugin_WantsMidiInput=1 JucePlugin_ProducesMidiOutput=1 JucePlugin_IsMidiEffect=0 JucePlugin_IsSynth=0)
target_link_libraries(GuiCost PRIVATE vg8core vg8_art ${VG8_MODULES} PUBLIC juce::juce_recommended_config_flags)

juce_add_console_app(SkinCheck PRODUCT_NAME "SkinCheck")
target_sources(SkinCheck PRIVATE Test/SkinCheck.cpp)
target_compile_definitions(SkinCheck PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
target_link_libraries(SkinCheck PRIVATE juce::juce_gui_basics PUBLIC juce::juce_recommended_config_flags)
