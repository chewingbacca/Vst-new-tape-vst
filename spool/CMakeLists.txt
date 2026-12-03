# Spool — tape-loop synthesizer. Shares the effect DSP in ../Source/dsp and the oscillators and splice lane in ../amalgam.
set(SP_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND SP_FORMATS AU)
endif()

juce_add_plugin(Spool
    COMPANY_NAME "Meniscus Audio"
    BUNDLE_ID "audio.meniscus.spool"
    PLUGIN_MANUFACTURER_CODE Mnsc
    PLUGIN_CODE Spol
    FORMATS ${SP_FORMATS}
    PRODUCT_NAME "Spool"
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

file(GLOB_RECURSE SP_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/*.h)
target_sources(Spool PRIVATE ${SP_SOURCES})
# Own sources first; ../Source only for the shared "dsp/..." headers.
target_include_directories(Spool PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/Source ${CMAKE_SOURCE_DIR}/Source)

target_compile_definitions(Spool PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_REPORT_APP_USAGE=0
    JUCE_MODAL_LOOPS_PERMITTED=0)

target_link_libraries(Spool
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(Spool PUBLIC -fno-math-errno -fno-trapping-math -Wall -Wextra)
endif()

if(QS_BUILD_TOOLS)
    set(SP_DSP_SRC ${CMAKE_CURRENT_SOURCE_DIR}/Source/dsp/Engine.cpp)
    add_executable(sp_tests tests/unit_tests.cpp ${SP_DSP_SRC})
    target_include_directories(sp_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Source ${CMAKE_SOURCE_DIR}/Source)
    add_executable(sp_bench tests/bench.cpp ${SP_DSP_SRC})
    target_include_directories(sp_bench PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Source ${CMAKE_SOURCE_DIR}/Source)
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(sp_tests PRIVATE -fno-math-errno -Wall -Wextra)
        target_compile_options(sp_bench PRIVATE -fno-math-errno -fno-trapping-math -Wall -Wextra)
    endif()
    add_test(NAME spool_unit_tests COMMAND sp_tests)

    juce_add_console_app(sp_render PRODUCT_NAME "sp_render")
    target_sources(sp_render PRIVATE tools/render.cpp)
    target_link_libraries(sp_render PRIVATE Spool juce::juce_audio_utils juce::juce_audio_formats)

    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tools/ui_snapshot/CMakeLists.txt)
        add_subdirectory(tools/ui_snapshot)
    endif()
endif()
