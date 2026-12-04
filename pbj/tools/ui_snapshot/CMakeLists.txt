# Offscreen renderer for the PBJ editor: writes PNG snapshots, benchmarks the stage and
# checks that every parameter has a control.
juce_add_console_app(pbj_ui_snapshot PRODUCT_NAME "pbj_ui_snapshot")
target_sources(pbj_ui_snapshot PRIVATE main.cpp)
target_link_libraries(pbj_ui_snapshot PRIVATE PBJ juce::juce_audio_utils)
