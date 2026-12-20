cmake_minimum_required(VERSION 3.22)

project(RIDDIMIZER VERSION 1.3.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")

option(RIDDIMIZER_BUILD_TESTS "Build the offline render test" OFF)
option(RIDDIMIZER_STANDALONE "Also build a Standalone app" OFF)

# ---- JUCE ------------------------------------------------------------------
# Use a local checkout if JUCE_DIR is given, otherwise fetch a pinned release.
set(JUCE_DIR "" CACHE PATH "Path to a local JUCE checkout (optional)")
if(JUCE_DIR)
    add_subdirectory(${JUCE_DIR} juce EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(juce
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 9.0.7
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(juce)
endif()

set(RIDDIMIZER_FORMATS VST3)
if(RIDDIMIZER_STANDALONE)
    list(APPEND RIDDIMIZER_FORMATS Standalone)
endif()

juce_add_plugin(Riddimizer
    VERSION ${PROJECT_VERSION}
    COMPANY_NAME "Silent One"
    BUNDLE_ID "com.silentone.riddimizer"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE Slnt
    PLUGIN_CODE Rddz
    VST3_CATEGORIES Instrument Synth
    FORMATS ${RIDDIMIZER_FORMATS}
    PRODUCT_NAME "RIDDIMIZER")

set(RIDDIMIZER_SOURCES
    src/SampleData.cpp
    src/Engine.cpp
    src/Fx.cpp
    src/Riddimize.cpp
    src/Updater.cpp
    src/PluginProcessor.cpp
    src/PluginEditor.cpp
    src/gui/RiddimLookAndFeel.cpp
    src/gui/Widgets.cpp)

target_sources(Riddimizer PRIVATE ${RIDDIMIZER_SOURCES})
target_include_directories(Riddimizer PRIVATE src)

target_compile_definitions(Riddimizer PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(Riddimizer
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# ---- RIDDIMIZER SQ4: re-creation of the Serum 2 patch "SQUARE 4 (12)" -------------
juce_add_plugin(RiddimizerSQ4
    VERSION ${PROJECT_VERSION}
    COMPANY_NAME "Silent One"
    BUNDLE_ID "com.silentone.riddimizersq4"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE Slnt
    PLUGIN_CODE Rsq4
    VST3_CATEGORIES Instrument Synth
    FORMATS ${RIDDIMIZER_FORMATS}
    PRODUCT_NAME "RIDDIMIZER SQ4")

set(SQ4_SOURCES
    src/SampleData.cpp
    src/gui/RiddimLookAndFeel.cpp
    sq4/Sq4Processor.cpp
    sq4/Sq4Editor.cpp)
target_sources(RiddimizerSQ4 PRIVATE ${SQ4_SOURCES})
target_include_directories(RiddimizerSQ4 PRIVATE src sq4)
target_compile_definitions(RiddimizerSQ4 PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(RiddimizerSQ4
    PRIVATE juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# ---- Offline render test -----------------------------------------------------
if(RIDDIMIZER_BUILD_TESTS)
    juce_add_console_app(RiddimizerRenderTest PRODUCT_NAME "RiddimizerRenderTest")
    target_sources(RiddimizerRenderTest PRIVATE tests/RenderTest.cpp ${RIDDIMIZER_SOURCES})
    target_include_directories(RiddimizerRenderTest PRIVATE src)
    target_compile_definitions(RiddimizerRenderTest PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_DISPLAY_SPLASH_SCREEN=0
        RIDDIMIZER_TEST_BUILD=1)
    target_link_libraries(RiddimizerRenderTest PRIVATE
        juce::juce_audio_utils juce::juce_dsp
        juce::juce_recommended_config_flags)

    juce_add_console_app(Sq4RenderTest PRODUCT_NAME "Sq4RenderTest")
    target_sources(Sq4RenderTest PRIVATE sq4/Sq4Test.cpp ${SQ4_SOURCES})
    target_include_directories(Sq4RenderTest PRIVATE src sq4)
    target_compile_definitions(Sq4RenderTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_DISPLAY_SPLASH_SCREEN=0 RIDDIMIZER_TEST_BUILD=1)
    target_link_libraries(Sq4RenderTest PRIVATE juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags)
endif()
