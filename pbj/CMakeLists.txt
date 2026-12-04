# PB&J — pads, bass and jams. Shares the clock and effect DSP in ../Source/dsp.
set(PBJ_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND PBJ_FORMATS AU)
endif()

juce_add_plugin(PBJ
    COMPANY_NAME "Meniscus Audio"
    BUNDLE_ID "audio.meniscus.pbj"
    PLUGIN_MANUFACTURER_CODE Mnsc
    PLUGIN_CODE Pbjs
    FORMATS ${PBJ_FORMATS}
    PRODUCT_NAME "PBJ"
    DESCRIPTION "PB&J - pads, bass and jams"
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

file(GLOB_RECURSE PBJ_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/*.h)
target_sources(PBJ PRIVATE ${PBJ_SOURCES})
# Own sources first; ../Source only for the shared "dsp/..." headers.
target_include_directories(PBJ PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/Source ${CMAKE_SOURCE_DIR}/Source)

target_compile_definitions(PBJ PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_REPORT_APP_USAGE=0
    JUCE_MODAL_LOOPS_PERMITTED=0)

target_link_libraries(PBJ
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(PBJ PUBLIC -fno-math-errno -fno-trapping-math -Wall -Wextra)
endif()

if(QS_BUILD_TOOLS)
    set(PBJ_DPBJ_SRC ${CMAKE_CURRENT_SOURCE_DIR}/Source/dsp/Engine.cpp)
    add_executable(pbj_tests tests/unit_tests.cpp ${PBJ_DPBJ_SRC})
    target_include_directories(pbj_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Source ${CMAKE_SOURCE_DIR}/Source)
    add_executable(pbj_bench tests/bench.cpp ${PBJ_DPBJ_SRC})
    target_include_directories(pbj_bench PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Source ${CMAKE_SOURCE_DIR}/Source)
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(pbj_tests PRIVATE -fno-math-errno -Wall -Wextra)
        target_compile_options(pbj_bench PRIVATE -fno-math-errno -fno-trapping-math -Wall -Wextra)
    endif()
    add_test(NAME pbj_unit_tests COMMAND pbj_tests)

    juce_add_console_app(pbj_render PRODUCT_NAME "pbj_render")
    target_sources(pbj_render PRIVATE tools/render.cpp)
    target_link_libraries(pbj_render PRIVATE PBJ juce::juce_audio_utils juce::juce_audio_formats)

    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tools/ui_snapshot/CMakeLists.txt)
        add_subdirectory(tools/ui_snapshot)
    endif()
endif()
