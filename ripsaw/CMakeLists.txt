# RIPSAW — breakcore synth and drum machine. Shares the clock, effects and glitch DSP with the other plug-ins.
set(RS_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND RS_FORMATS AU)
endif()

juce_add_plugin(Ripsaw
    COMPANY_NAME "Meniscus Audio"
    BUNDLE_ID "audio.meniscus.ripsaw"
    PLUGIN_MANUFACTURER_CODE Mnsc
    PLUGIN_CODE Rpsw
    FORMATS ${RS_FORMATS}
    PRODUCT_NAME "Ripsaw"
    DESCRIPTION "RIPSAW - breakcore synth and drum machine"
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

file(GLOB_RECURSE RS_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/*.h)
target_sources(Ripsaw PRIVATE ${RS_SOURCES})
# Own sources first; ../Source only for the shared "dsp/..." headers.
target_include_directories(Ripsaw PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/Source ${CMAKE_SOURCE_DIR}/Source)

target_compile_definitions(Ripsaw PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_REPORT_APP_USAGE=0
    JUCE_MODAL_LOOPS_PERMITTED=0)

target_link_libraries(Ripsaw
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(Ripsaw PUBLIC -fno-math-errno -fno-trapping-math -Wall -Wextra)
endif()

if(QS_BUILD_TOOLS)
    set(RS_DRS_SRC ${CMAKE_CURRENT_SOURCE_DIR}/Source/dsp/Engine.cpp)
    add_executable(rs_tests tests/unit_tests.cpp ${RS_DRS_SRC})
    target_include_directories(rs_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Source ${CMAKE_SOURCE_DIR}/Source)
    add_executable(rs_bench tests/bench.cpp ${RS_DRS_SRC})
    target_include_directories(rs_bench PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Source ${CMAKE_SOURCE_DIR}/Source)
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(rs_tests PRIVATE -fno-math-errno -Wall -Wextra)
        target_compile_options(rs_bench PRIVATE -fno-math-errno -fno-trapping-math -Wall -Wextra)
    endif()
    add_test(NAME rs_unit_tests COMMAND rs_tests)

    juce_add_console_app(rs_render PRODUCT_NAME "rs_render")
    target_sources(rs_render PRIVATE tools/render.cpp)
    target_link_libraries(rs_render PRIVATE Ripsaw juce::juce_audio_utils juce::juce_audio_formats)

    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tools/ui_snapshot/CMakeLists.txt)
        add_subdirectory(tools/ui_snapshot)
    endif()
endif()
