# Offscreen renderer for the Amalgam editor: writes PNG snapshots, benchmarks the stage and
# checks that every parameter has a control.
juce_add_console_app(am_ui_snapshot PRODUCT_NAME "am_ui_snapshot")
target_sources(am_ui_snapshot PRIVATE main.cpp)
target_link_libraries(am_ui_snapshot PRIVATE Amalgam juce::juce_audio_utils)
