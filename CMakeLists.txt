cmake_minimum_required(VERSION 3.22)
project(BassFoundry VERSION 1.4.1 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(JUCE_PATH "$ENV{JUCE_PATH}" CACHE PATH "JUCE source directory")
if(NOT EXISTS "${JUCE_PATH}/CMakeLists.txt")
    message(FATAL_ERROR "Set JUCE_PATH to the root of your JUCE 9.0.3 checkout.")
endif()
add_subdirectory("${JUCE_PATH}" juce EXCLUDE_FROM_ALL)
juce_add_binary_data(FoundryViews HEADER_NAME FoundryViews.h NAMESPACE FoundryViews
    SOURCES docs/clean.png docs/dirty.png docs/simple.png)
set_target_properties(FoundryViews PROPERTIES POSITION_INDEPENDENT_CODE TRUE)
juce_add_plugin(BassFoundry
    COMPANY_NAME "Majkey Lab" BUNDLE_ID "com.majkeylab.bassfoundry"
    PLUGIN_MANUFACTURER_CODE Mjkl PLUGIN_CODE Bfry
    PRODUCT_NAME "Bass Foundry" FORMATS VST3
    VST3_CATEGORIES Fx Distortion Dynamics
    IS_SYNTH FALSE NEEDS_MIDI_INPUT FALSE NEEDS_MIDI_OUTPUT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE COPY_PLUGIN_AFTER_BUILD FALSE)
target_sources(BassFoundry PRIVATE Source/Plugin.cpp Source/Editor.cpp)
target_compile_definitions(BassFoundry PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_USE_WINDOWS_MIDI_SERVICES=0)
target_link_libraries(BassFoundry PRIVATE juce::juce_audio_processors juce::juce_dsp FoundryViews)
juce_add_console_app(Bench PRODUCT_NAME "Bass Foundry Check")
target_sources(Bench PRIVATE Source/Bench.cpp Source/Plugin.cpp Source/Editor.cpp)
target_compile_definitions(Bench PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_USE_WINDOWS_MIDI_SERVICES=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(Bench PRIVATE juce::juce_audio_processors juce::juce_dsp FoundryViews)
