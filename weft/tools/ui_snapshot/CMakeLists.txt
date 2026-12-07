# Offscreen renderer for the Weft editor: writes PNG snapshots, benchmarks the stage and
# checks that every parameter has a control.
juce_add_console_app(wf_ui_snapshot PRODUCT_NAME "wf_ui_snapshot")
target_sources(wf_ui_snapshot PRIVATE main.cpp)
target_link_libraries(wf_ui_snapshot PRIVATE Weft juce::juce_audio_utils)
