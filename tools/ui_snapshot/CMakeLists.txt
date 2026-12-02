# Offscreen renderer for the editor: writes PNG snapshots and benchmarks the blob renderer.
juce_add_console_app(ui_snapshot PRODUCT_NAME "ui_snapshot")
target_sources(ui_snapshot PRIVATE main.cpp)
target_link_libraries(ui_snapshot PRIVATE Quicksilver juce::juce_audio_utils)
