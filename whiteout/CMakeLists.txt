# WHITEOUT — blown-out lead and arp synth. Shares the clock and effects DSP with the other plug-ins.
set(WO_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND WO_FORMATS AU)
endif()

juce_add_plugin(Whiteout
    COMPANY_NAME "Meniscus Audio"
    BUNDLE_ID "audio.meniscus.whiteout"
    PLUGIN_MANUFACTURER_CODE Mnsc
    PLUGIN_CODE Whto
    FORMATS ${WO_FORMATS}
    PRODUCT_NAME "Whiteout"
    DESCRIPTION "WHITEOUT - blown-out lead and arp synth"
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

file(GLOB_RECURSE WO_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/*.h)
target_sources(Whiteout PRIVATE ${WO_SOURCES})
# Own sources first; ../Source only for the shared "dsp/..." headers.
target_include_directories(Whiteout PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/Source ${CMAKE_SOURCE_DIR}/Source)

target_compile_definitions(Whiteout PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_REPORT_APP_USAGE=0
    JUCE_MODAL_LOOPS_PERMITTED=0)

target_link_libraries(Whiteout
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(Whiteout PUBLIC -fno-math-errno -fno-trapping-math -Wall -Wextra)
endif()

if(QS_BUILD_TOOLS)
    set(WO_DWO_SRC ${CMAKE_CURRENT_SOURCE_DIR}/Source/dsp/Engine.cpp)
    add_executable(wo_tests tests/unit_tests.cpp ${WO_DWO_SRC})
    target_include_directories(wo_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Source ${CMAKE_SOURCE_DIR}/Source)
    add_executable(wo_bench tests/bench.cpp ${WO_DWO_SRC})
    target_include_directories(wo_bench PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Source ${CMAKE_SOURCE_DIR}/Source)
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(wo_tests PRIVATE -fno-math-errno -Wall -Wextra)
        target_compile_options(wo_bench PRIVATE -fno-math-errno -fno-trapping-math -Wall -Wextra)
    endif()
    add_test(NAME wo_unit_tests COMMAND wo_tests)

    juce_add_console_app(wo_render PRODUCT_NAME "wo_render")
    target_sources(wo_render PRIVATE tools/render.cpp)
    target_link_libraries(wo_render PRIVATE Whiteout juce::juce_audio_utils juce::juce_audio_formats)

    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tools/ui_snapshot/CMakeLists.txt)
        add_subdirectory(tools/ui_snapshot)
    endif()
endif()
