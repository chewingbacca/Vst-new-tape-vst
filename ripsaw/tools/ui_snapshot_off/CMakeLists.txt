# Offscreen renderer for the Ripsaw editor: writes PNG snapshots, benchmarks the stage and
# checks that every parameter has a control.
juce_add_console_app(rs_ui_snapshot PRODUCT_NAME "rs_ui_snapshot")
target_sources(rs_ui_snapshot PRIVATE main.cpp)
target_link_libraries(rs_ui_snapshot PRIVATE Ripsaw juce::juce_audio_utils)
