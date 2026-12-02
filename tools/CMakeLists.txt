# Offline "host": renders test signals through the real AudioProcessor.
juce_add_console_app(qs_render PRODUCT_NAME "qs_render")
target_sources(qs_render PRIVATE render.cpp)
target_link_libraries(qs_render PRIVATE Quicksilver juce::juce_audio_utils juce::juce_audio_formats)
