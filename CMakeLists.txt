cmake_minimum_required(VERSION 3.22)
project(Flimmer VERSION 0.3.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")

# --- JUCE: use -DJUCE_PATH=/path/to/JUCE, or an installed JUCE, or fetch it ---
set(JUCE_PATH "" CACHE PATH "Path to a JUCE checkout (folder that contains modules/)")
if(JUCE_PATH)
    add_subdirectory(${JUCE_PATH} JUCE EXCLUDE_FROM_ALL)
else()
    find_package(JUCE CONFIG QUIET)
    if(NOT JUCE_FOUND)
        include(FetchContent)
        FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
                                  GIT_TAG 9.0.5 GIT_SHALLOW ON)
        FetchContent_MakeAvailable(JUCE)
    endif()
endif()

option(FLIMMER_COPY_AFTER_BUILD "Install plugins to the user plugin folders after build" ON)

# --- the portable synth core (plain C++17, no JUCE). Core/ext holds the DSP shared with STUTTER, TAILCRAFT and TONEFALL ---
add_library(flimmer_core STATIC
    Core/src/flimmer.cpp Core/src/fl_presets.cpp Core/src/fl_mangle.cpp
    Core/src/fl_loops.cpp
    Core/ext/stutter.cpp Core/ext/tailcraft.cpp Core/ext/tonefall.cpp)
target_include_directories(flimmer_core PUBLIC Core/include Core/ext)
set_target_properties(flimmer_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(NOT MSVC)
    target_compile_options(flimmer_core PRIVATE -ffp-contract=off)
endif()

# AU type aumu (an instrument: a new Software Instrument track in Logic).
# PLUGIN_CODE FlMr is FLIMMER's own. STUTTER is StUt, STRING TUNER StTr, TAILCRAFT TlCr, NORDLYS NrLy, TONEFALL TnFl: never reuse one
# of those (two plugins with one code make Logic load the wrong one). Never change PLUGIN_CODE / type: saved sessions find the plugin by them.
juce_add_plugin(Flimmer
    COMPANY_NAME "ARTINOD"
    PLUGIN_MANUFACTURER_CODE Artn
    PLUGIN_CODE FlMr
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD ${FLIMMER_COPY_AFTER_BUILD}
    FORMATS AU VST3 Standalone
    PRODUCT_NAME "FLIMMER"
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    VST3_CATEGORIES Instrument Synth
    BUNDLE_ID no.artinod.flimmer)

target_sources(Flimmer PRIVATE
    Source/Parameters.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(Flimmer PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(Flimmer
    PRIVATE
        flimmer_core
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# --- optional tests (no audio device, no display needed) ---
option(FLIMMER_BUILD_TESTS "Build core tests and offline plugin test" OFF)
if(FLIMMER_BUILD_TESTS)
    add_executable(fl_tests Core/tests/fl_tests.cpp)
    target_link_libraries(fl_tests PRIVATE flimmer_core)
    add_executable(fl_render Core/tools/fl_render.cpp)
    target_link_libraries(fl_render PRIVATE flimmer_core)

    juce_add_console_app(FlimmerOfflineTest PRODUCT_NAME "FlimmerOfflineTest")
    target_sources(FlimmerOfflineTest PRIVATE
        Tests/OfflineTest.cpp Source/Parameters.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
    target_compile_definitions(FlimmerOfflineTest PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1
        JucePlugin_Name="FLIMMER")
    target_link_libraries(FlimmerOfflineTest PRIVATE flimmer_core juce::juce_audio_utils
        PUBLIC juce::juce_recommended_config_flags)
endif()
