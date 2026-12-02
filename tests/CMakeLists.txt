# Engine-only unit tests and benchmark (no JUCE).
set(QS_DSP_SRC ${CMAKE_SOURCE_DIR}/Source/dsp/Engine.cpp)

add_executable(qs_tests unit_tests.cpp ${QS_DSP_SRC})
target_include_directories(qs_tests PRIVATE ${CMAKE_SOURCE_DIR}/Source)
add_executable(qs_bench bench.cpp ${QS_DSP_SRC})
target_include_directories(qs_bench PRIVATE ${CMAKE_SOURCE_DIR}/Source)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(qs_tests PRIVATE -fno-math-errno -Wall -Wextra)
    target_compile_options(qs_bench PRIVATE -fno-math-errno -Wall -Wextra)
endif()
add_test(NAME unit_tests COMMAND qs_tests)
