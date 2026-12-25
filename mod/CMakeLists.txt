cmake_minimum_required(VERSION 3.22)
project(VG8Mod VERSION 1.0.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
if(MSVC)
    add_compile_options(/MP /utf-8)
endif()
set(JUCE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/../../VoidLinkFL/JUCE" CACHE PATH "Path to the JUCE source tree")
add_subdirectory("${JUCE_PATH}" "${CMAKE_BINARY_DIR}/JUCE" EXCLUDE_FROM_ALL)
include(../gui/CMakeLists.txt)
set(DEFS JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0 NOMINMAX)
set(MODS juce::juce_audio_utils juce::juce_audio_processors juce::juce_gui_extra)

juce_add_plugin(VG8Mod
    PLUGIN_MANUFACTURER_CODE  Unfm
    PLUGIN_CODE               Vg8m
    COMPANY_NAME              "auxdealer"
    PRODUCT_NAME              "VG-8 Mod"
    BUNDLE_ID                 com.auxdealer.vg8mod
    FORMATS                   VST3
    IS_SYNTH                  FALSE
    NEEDS_MIDI_INPUT          FALSE
    NEEDS_MIDI_OUTPUT         FALSE
    IS_MIDI_EFFECT            FALSE
    COPY_PLUGIN_AFTER_BUILD   FALSE
    VST3_CATEGORIES           Fx Modulation)
target_sources(VG8Mod PRIVATE Source/Processor.cpp Source/Editor.cpp)
target_compile_definitions(VG8Mod PUBLIC ${DEFS})
target_link_libraries(VG8Mod PRIVATE vg8_art_module ${MODS} PUBLIC juce::juce_recommended_config_flags)

# Loads the built VST3 like a DAW and checks it
juce_add_console_app(ModCheck PRODUCT_NAME "ModCheck")
target_sources(ModCheck PRIVATE Test/ModCheck.cpp)
target_compile_definitions(ModCheck PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_PLUGINHOST_VST3=1 JUCE_PLUGINHOST_VST=0)
target_link_libraries(ModCheck PRIVATE juce::juce_audio_processors juce::juce_audio_utils juce::juce_dsp PUBLIC juce::juce_recommended_config_flags)

# Renders the editor to PNGs and works its controls, without a window
juce_add_console_app(ModShot PRODUCT_NAME "ModShot")
target_sources(ModShot PRIVATE Test/ModShot.cpp Source/Processor.cpp Source/Editor.cpp)
target_include_directories(ModShot PRIVATE Source)
target_compile_definitions(ModShot PRIVATE ${DEFS} JUCE_MODAL_LOOPS_PERMITTED=1
    JucePlugin_Name="VG-8 Mod" JucePlugin_WantsMidiInput=0 JucePlugin_ProducesMidiOutput=0 JucePlugin_IsMidiEffect=0 JucePlugin_IsSynth=0)
target_link_libraries(ModShot PRIVATE vg8_art_module ${MODS} PUBLIC juce::juce_recommended_config_flags)
