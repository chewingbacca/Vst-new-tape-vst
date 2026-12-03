# Amalgam — liquid-metal synthesizer. Shares the effect DSP in ../Source/dsp with Quicksilver.
set(AM_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND AM_FORMATS AU)
endif()

juce_add_plugin(Amalgam
    COMPANY_NAME "Meniscus Audio"
    BUNDLE_ID "audio.meniscus.amalgam"
    PLUGIN_MANUFACTURER_CODE Mnsc
    PLUGIN_CODE Amlg
    FORMATS ${AM_FORMATS}
    PRODUCT_NAME "Amalgam"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    VST3_CATEGORIES Instrument Synth
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    COPY_PLUGIN_AFTER_BUILD ${QS_COPY_AFTER_BUILD}
    NEEDS_WEB_BROWSER FALSE
    NEEDS_CURL FALSE)

file(GLOB_RECURSE AM_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/*.h)
target_sources(Amalgam PRIVATE ${AM_SOURCES})
# Own sources first; ../Source only for the shared "dsp/..." headers.
target_include_directories(Amalgam PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/Source ${CMAKE_SOURCE_DIR}/Source)

target_compile_definitions(Amalgam PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_REPORT_APP_USAGE=0
    JUCE_MODAL_LOOPS_PERMITTED=0)

target_link_libraries(Amalgam
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(Amalgam PUBLIC -fno-math-errno -fno-trapping-math -Wall -Wextra)
endif()

if(QS_BUILD_TOOLS)
    set(AM_DSP_SRC ${CMAKE_CURRENT_SOURCE_DIR}/Source/dsp/Synth.cpp)
    add_executable(am_tests tests/unit_tests.cpp ${AM_DSP_SRC})
    target_include_directories(am_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Source ${CMAKE_SOURCE_DIR}/Source)
    add_executable(am_bench tests/bench.cpp ${AM_DSP_SRC})
    target_include_directories(am_bench PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Source ${CMAKE_SOURCE_DIR}/Source)
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(am_tests PRIVATE -fno-math-errno -Wall -Wextra)
        target_compile_options(am_bench PRIVATE -fno-math-errno -fno-trapping-math -Wall -Wextra)
    endif()
    add_test(NAME amalgam_unit_tests COMMAND am_tests)

    juce_add_console_app(am_render PRODUCT_NAME "am_render")
    target_sources(am_render PRIVATE tools/render.cpp)
    target_link_libraries(am_render PRIVATE Amalgam juce::juce_audio_utils juce::juce_audio_formats)

    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tools/ui_snapshot/CMakeLists.txt)
        add_subdirectory(tools/ui_snapshot)
    endif()
endif()
