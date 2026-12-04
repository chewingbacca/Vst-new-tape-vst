# Offscreen renderer for the Whiteout editor: writes PNG snapshots, benchmarks the stage and
# checks that every parameter has a control.
juce_add_console_app(wo_ui_snapshot PRODUCT_NAME "wo_ui_snapshot")
target_sources(wo_ui_snapshot PRIVATE main.cpp)
target_link_libraries(wo_ui_snapshot PRIVATE Whiteout juce::juce_audio_utils)
