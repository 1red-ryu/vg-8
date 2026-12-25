cmake_minimum_required(VERSION 3.22)
project(VG8Modules VERSION 1.0.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(JUCE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/../../VoidLinkFL/JUCE" CACHE PATH "Path to the JUCE source tree")
add_subdirectory("${JUCE_PATH}" "${CMAKE_BINARY_DIR}/JUCE" EXCLUDE_FROM_ALL)
add_subdirectory(.. "${CMAKE_BINARY_DIR}/vg8" EXCLUDE_FROM_ALL)
include(../gui/CMakeLists.txt)
set(DEFS JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0 NOMINMAX)
set(MODS juce::juce_audio_utils juce::juce_audio_processors juce::juce_gui_extra)

# JUCE is compiled once and shared by all plugins, the way its own documentation describes it
add_library(shared_juce STATIC)
target_compile_definitions(shared_juce PRIVATE ${DEFS} JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_SHARED_CODE=1 JUCE_STANDALONE_APPLICATION=0
    INTERFACE $<TARGET_PROPERTY:shared_juce,COMPILE_DEFINITIONS>)
target_include_directories(shared_juce INTERFACE $<TARGET_PROPERTY:shared_juce,INCLUDE_DIRECTORIES>)
target_link_libraries(shared_juce PRIVATE ${MODS} PUBLIC juce::juce_recommended_config_flags)

# One plugin per module, all from the same sources; the id picks its table in Source/Defs.h
add_custom_target(plugins)
add_custom_target(shots)
function(module id name code category)
    string(TOUPPER "${id}" up)
    juce_add_plugin(VG8_${id}
        PLUGIN_MANUFACTURER_CODE  Unfm
        PLUGIN_CODE               ${code}
        COMPANY_NAME              "auxdealer"
        PRODUCT_NAME              "${name}"
        BUNDLE_ID                 com.auxdealer.vg8.${id}
        FORMATS                   VST3
        IS_SYNTH                  FALSE
        NEEDS_MIDI_INPUT          FALSE
        NEEDS_MIDI_OUTPUT         FALSE
        IS_MIDI_EFFECT            FALSE
        COPY_PLUGIN_AFTER_BUILD   FALSE
        VST3_CATEGORIES           Fx ${category})
    target_sources(VG8_${id} PRIVATE Source/Processor.cpp Source/Editor.cpp)
    target_compile_definitions(VG8_${id} PRIVATE VG8M_ID="${id}")
    target_link_libraries(VG8_${id} PRIVATE vg8core vg8_art_module shared_juce)
    add_dependencies(plugins VG8_${id}_VST3)
    # Pictures of the editor without a window
    juce_add_console_app(Shot_${id} PRODUCT_NAME "Shot_${id}")
    target_sources(Shot_${id} PRIVATE Test/Shot.cpp Source/Processor.cpp Source/Editor.cpp)
    target_include_directories(Shot_${id} PRIVATE Source)
    target_compile_definitions(Shot_${id} PRIVATE VG8M_ID="${id}"
        JucePlugin_Name="${name}" JucePlugin_WantsMidiInput=0 JucePlugin_ProducesMidiOutput=0 JucePlugin_IsMidiEffect=0 JucePlugin_IsSynth=0)
    target_link_libraries(Shot_${id} PRIVATE vg8core vg8_art_module shared_juce)
    add_dependencies(shots Shot_${id})
endfunction()
module(cosm   "VG-8 COSM"             Vgcs Distortion)
module(pitch  "VG-8 Pitch"            Vgpt "Pitch Shift")
module(pedal  "VG-8 Pedal"            Vgpd Distortion)
module(amp    "VG-8 Amp"              Vgam Distortion)
module(pickup "VG-8 Pickup"           Vgpu Filter)
module(body   "VG-8 Body"             Vgbd Filter)
module(synth  "VG-8 Synth"            Vgsy Filter)
module(delay  "VG-8 Delay"            Vgdl Delay)
module(reverb "VG-8 Reverb"           Vgrv Reverb)
module(eq     "VG-8 EQ"               Vgeq EQ)
module(noise  "VG-8 Noise Suppressor" Vgns Dynamics)

# Loads a built VST3 like a DAW and checks it
juce_add_console_app(ModuleCheck PRODUCT_NAME "ModuleCheck")
target_sources(ModuleCheck PRIVATE Test/Check.cpp)
target_compile_definitions(ModuleCheck PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_PLUGINHOST_VST3=1 JUCE_PLUGINHOST_VST=0)
target_link_libraries(ModuleCheck PRIVATE juce::juce_audio_processors juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)
