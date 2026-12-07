// wf_ui_snapshot OUT.png [preset name or index] [scale] [seconds of playing before the shot]
// Opens the real editor off-screen, switches Hold on and runs the real processor so the loom and the
// meters are alive, and writes a PNG. Also checks that every parameter has a control.
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::StringArray args (argv + 1, argc - 1);
    if (args.isEmpty()) { std::cerr << "usage: wf_ui_snapshot OUT.png [preset] [scale] [seconds]\n"; return 2; }
    WeftProcessor proc;
    if (args.size() > 1)
        for (int i = 0; i < proc.presets.getNumFactory(); ++i)
            if (proc.presets.getFactoryName (i).equalsIgnoreCase (args[1]) || args[1] == juce::String (i)) proc.presets.loadFactory (i);
    const float scale = args.size() > 2 ? args[2].getFloatValue() : 1.0f;
    const double seconds = args.size() > 3 ? args[3].getDoubleValue() : 6.0;
    proc.setPlayConfigDetails (0, 2, 48000, 512); proc.prepareToPlay (48000, 512);
    if (auto* h = proc.apvts.getParameter ("hold")) h->setValueNotifyingHost (1.0f);
    juce::AudioBuffer<float> buf (2, 512);
    std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
    ed->setSize ((int) ((float) ed->getWidth() * scale), (int) ((float) ed->getHeight() * scale));
    auto* timer = dynamic_cast<juce::Timer*> (ed->getChildComponent (0));
    for (int b = 0; b < (int) (seconds * 48000 / 512); ++b)
    {
        juce::MidiBuffer midi;
        proc.processBlock (buf, midi);
        if (timer != nullptr && b % 3 == 0) timer->timerCallback();
    }
    {   // scenes: store, wander off, recall, and survive a save / restore; Hold is not part of a scene
        WeftProcessor sp;
        auto val = [&sp] (const char* id) { return sp.apvts.getParameter (id)->getValue(); };
        sp.presets.loadFactory (2); const float pos = val ("position"), size = val ("size");
        sp.storeScene (1);
        sp.presets.loadFactory (20); sp.apvts.getParameter ("hold")->setValueNotifyingHost (1.0f);
        const bool moved = std::abs (val ("size") - size) > 1.0e-4f;
        juce::MemoryBlock mb; sp.getStateInformation (mb);
        WeftProcessor other; other.setStateInformation (mb.getData(), (int) mb.getSize());
        const bool kept = other.hasScene (1) && ! other.hasScene (0) && other.recallScene (1)
                          && std::abs (other.apvts.getParameter ("size")->getValue() - size) < 1.0e-6f && other.apvts.getParameter ("hold")->getValue() > 0.5f;
        const bool back = sp.recallScene (1) && std::abs (val ("position") - pos) < 1.0e-6f && std::abs (val ("size") - size) < 1.0e-6f && val ("hold") > 0.5f && ! sp.recallScene (3);
        std::cout << "scenes: " << (moved && back && kept ? "store / recall / restore ok" : "FAILED") << "\n";
        if (! (moved && back && kept)) return 1;
    }
    // every parameter needs a control: knobs are sliders, switches and choices are counted by the editor's own children
    int sliders = 0, others = 0;
    std::function<void (juce::Component*)> walk = [&] (juce::Component* c)
    {
        if (dynamic_cast<juce::Slider*> (c) != nullptr) ++sliders; else if (c->getMouseCursor() == juce::MouseCursor::PointingHandCursor) ++others;
        for (auto* k : c->getChildren()) walk (k);
    };
    walk (ed.get());
    const int total = proc.getParameters().size(), steps = 0;
    std::cout << "parameters " << total << ": knobs " << sliders << ", switches and choices " << others 
              << (sliders + others + steps == total ? "  -> all reachable" : "  -> MISMATCH") << "\n";
    const auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
    juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile (args[0]);
    out.deleteFile();
    { juce::FileOutputStream os (out); juce::PNGImageFormat().writeImageToStream (img, os); }
    ed.reset();
    return sliders + others + steps == total ? 0 : 1;
}
