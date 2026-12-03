# Offscreen renderer for the Spool editor: writes PNG snapshots, benchmarks the stage and
# checks that every parameter has a control.
juce_add_console_app(sp_ui_snapshot PRODUCT_NAME "sp_ui_snapshot")
target_sources(sp_ui_snapshot PRIVATE main.cpp)
target_link_libraries(sp_ui_snapshot PRIVATE Spool juce::juce_audio_utils)
