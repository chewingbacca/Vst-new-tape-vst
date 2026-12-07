cmake_minimum_required(VERSION 3.22)
cmake_policy(SET CMP0091 NEW)
project(Quicksilver VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()
if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "")
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
endif()

# Windows: link the C++ runtime statically so the plug-in needs no Visual C++ redistributable.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>" CACHE STRING "")

option(QS_BUILD_TOOLS "Build the offline render harness and unit tests" ON)
option(QS_COPY_AFTER_BUILD "Install the plugin into the user plugin folder after building" OFF)

# ---- JUCE -------------------------------------------------------------------
# Fetched at configure time. To use an existing checkout instead, pass
#   -DFETCHCONTENT_SOURCE_DIR_JUCE=/path/to/JUCE
include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 9.0.6
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

set(QS_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND QS_FORMATS AU)
endif()

juce_add_plugin(Quicksilver
    COMPANY_NAME "Meniscus Audio"
    BUNDLE_ID "audio.meniscus.quicksilver"
    PLUGIN_MANUFACTURER_CODE Mnsc
    PLUGIN_CODE Qslv
    FORMATS ${QS_FORMATS}
    PRODUCT_NAME "Quicksilver"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx Delay Modulation
    AU_MAIN_TYPE kAudioUnitType_Effect
    COPY_PLUGIN_AFTER_BUILD ${QS_COPY_AFTER_BUILD}
    NEEDS_WEB_BROWSER FALSE
    NEEDS_CURL FALSE)

file(GLOB_RECURSE QS_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/*.h)
target_sources(Quicksilver PRIVATE ${QS_SOURCES})
target_include_directories(Quicksilver PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/Source)

target_compile_definitions(Quicksilver PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_REPORT_APP_USAGE=0
    JUCE_MODAL_LOOPS_PERMITTED=0)

target_link_libraries(Quicksilver
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(Quicksilver PUBLIC -fno-math-errno -fno-trapping-math -Wall -Wextra)
endif()

if(QS_BUILD_TOOLS)
    enable_testing()
    add_subdirectory(tests)
    add_subdirectory(tools)
endif()

if(QS_BUILD_TOOLS AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tools/ui_snapshot/CMakeLists.txt)
    add_subdirectory(tools/ui_snapshot)
endif()

# ---- Amalgam (synthesizer) ---------------------------------------------------
add_subdirectory(amalgam)
add_subdirectory(spool)
add_subdirectory(pbj)
add_subdirectory(ripsaw)
add_subdirectory(whiteout)
add_subdirectory(weft)
