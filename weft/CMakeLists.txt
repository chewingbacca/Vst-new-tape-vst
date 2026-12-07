# WEFT — multi-location weaving granular synth. Shares the clock and effects DSP with the other plug-ins.
set(WF_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND WF_FORMATS AU)
endif()

juce_add_plugin(Weft
    COMPANY_NAME "Meniscus Audio"
    BUNDLE_ID "audio.meniscus.weft"
    PLUGIN_MANUFACTURER_CODE Mnsc
    PLUGIN_CODE Weft
    FORMATS ${WF_FORMATS}
    PRODUCT_NAME "Weft"
    DESCRIPTION "WEFT - multi-location weaving granular synth"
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

file(GLOB_RECURSE WF_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/*.h)
target_sources(Weft PRIVATE ${WF_SOURCES})
# Own sources first; ../Source only for the shared "dsp/..." headers.
target_include_directories(Weft PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/Source ${CMAKE_SOURCE_DIR}/Source)

target_compile_definitions(Weft PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_REPORT_APP_USAGE=0
    JUCE_MODAL_LOOPS_PERMITTED=0)

target_link_libraries(Weft
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(Weft PUBLIC -fno-math-errno -fno-trapping-math -Wall -Wextra)
endif()

if(QS_BUILD_TOOLS)
    set(WF_DWF_SRC ${CMAKE_CURRENT_SOURCE_DIR}/Source/dsp/Engine.cpp)
    add_executable(wf_tests tests/unit_tests.cpp ${WF_DWF_SRC})
    target_include_directories(wf_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Source ${CMAKE_SOURCE_DIR}/Source)
    add_executable(wf_bench tests/bench.cpp ${WF_DWF_SRC})
    target_include_directories(wf_bench PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Source ${CMAKE_SOURCE_DIR}/Source)
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(wf_tests PRIVATE -fno-math-errno -Wall -Wextra)
        target_compile_options(wf_bench PRIVATE -fno-math-errno -fno-trapping-math -Wall -Wextra)
    endif()
    add_test(NAME wf_unit_tests COMMAND wf_tests)

    juce_add_console_app(wf_render PRODUCT_NAME "wf_render")
    target_sources(wf_render PRIVATE tools/render.cpp)
    target_link_libraries(wf_render PRIVATE Weft juce::juce_audio_utils juce::juce_audio_formats)

    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tools/ui_snapshot/CMakeLists.txt)
        add_subdirectory(tools/ui_snapshot)
    endif()
endif()
