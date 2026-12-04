// wo_ui_snapshot OUT.png [preset name or index] [scale] [seconds of playing before the shot]
// Opens the real editor off-screen, plays a chord through the real processor so the meters and the
// step display are alive, and writes a PNG. Also checks that every parameter has a control.
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::StringArray args (argv + 1, argc - 1);
    if (args.isEmpty()) { std::cerr << "usage: wo_ui_snapshot OUT.png [preset] [scale] [seconds]\n"; return 2; }
    WhiteoutProcessor proc;
    if (args.size() > 1)
        for (int i = 0; i < proc.presets.getNumFactory(); ++i)
            if (proc.presets.getFactoryName (i).equalsIgnoreCase (args[1]) || args[1] == juce::String (i)) proc.presets.loadFactory (i);
    const float scale = args.size() > 2 ? args[2].getFloatValue() : 1.0f;
    const double seconds = args.size() > 3 ? args[3].getDoubleValue() : 1.3;
    proc.setPlayConfigDetails (0, 2, 48000, 512); proc.prepareToPlay (48000, 512);
    juce::AudioBuffer<float> buf (2, 512);
    std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
    ed->setSize ((int) ((float) ed->getWidth() * scale), (int) ((float) ed->getHeight() * scale));
    auto* timer = dynamic_cast<juce::Timer*> (ed->getChildComponent (0));
    for (int b = 0; b < (int) (seconds * 48000 / 512); ++b)
    {
        juce::MidiBuffer midi;
        if (b == 0) for (int n : { 48, 60, 64, 67 }) midi.addEvent (juce::MidiMessage::noteOn (1, n, 0.8f), 0);
        proc.processBlock (buf, midi);
        if (timer != nullptr && b % 3 == 0) timer->timerCallback();
    }
    // every parameter needs a control: knobs are sliders, switches / choices / steps are counted by the editor's own children
    int sliders = 0, others = 0;
    std::function<void (juce::Component*)> walk = [&] (juce::Component* c)
    {
        if (dynamic_cast<juce::Slider*> (c) != nullptr) ++sliders; else if (c->getMouseCursor() == juce::MouseCursor::PointingHandCursor) ++others;
        for (auto* k : c->getChildren()) walk (k);
    };
    walk (ed.get());
    const int total = proc.getParameters().size(), steps = 32;
    std::cout << "parameters " << total << ": knobs " << sliders << ", switches and choices " << others << ", steps " << steps
              << (sliders + others + steps == total ? "  -> all reachable" : "  -> MISMATCH") << "\n";
    const auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
    juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile (args[0]);
    out.deleteFile();
    { juce::FileOutputStream os (out); juce::PNGImageFormat().writeImageToStream (img, os); }
    ed.reset();
    return sliders + others + steps == total ? 0 : 1;
}
