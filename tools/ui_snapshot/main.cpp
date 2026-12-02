// ui_snapshot: renders the Quicksilver editor offscreen.
//
//   ui_snapshot OUT.png [--width W] [--tab grains|mercury|chrome|space] [--stream N]
//                       [--scenario idle|split|wobble|tilt|busy|frozen] [--frames N]
//                       [--pixel-scale S] [--browser] [--open PARAM_ID] [--crop x,y,w,h]
//   ui_snapshot --bench [--width W] [--scenario ...] [--frames N]
//   ui_snapshot --coverage
//
// No audio runs here: the tool plays the audio thread's part and writes fake data into VizState.
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "ui/QuicksilverEditor.h"
#include "ui/Theme.h"

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

namespace
{
struct Options
{
    juce::String out, tab = "grains", scenario = "idle", openSelector;
    int width = qs::ui::kBaseWidth, stream = 1, frames = 90;
    float pixelScale = 1.0f;
    bool bench = false, coverage = false, browser = false;
    juce::Rectangle<int> crop;
};

struct Rng
{
    uint32_t s = 0x1234567u;
    float next() { s = s * 1664525u + 1013904223u; return (float) (s >> 8) * (1.0f / 16777216.0f); }
    float bi() { return next() * 2.0f - 1.0f; }
};

void setParam (QuicksilverProcessor& p, const char* id, float plain)
{
    if (auto* prm = p.apvts.getParameter (id))
        prm->setValueNotifyingHost (prm->convertTo0to1 (plain));
}

/// Parameter side of a scenario (applied once).
void applyScenarioParams (QuicksilverProcessor& p, const juce::String& sc)
{
    if (sc == "split" || sc == "busy")
    {
        setParam (p, "s2_on", 1.0f); setParam (p, "s3_on", 1.0f);
        setParam (p, "s1_split_amount", 0.8f); setParam (p, "s2_split_amount", 0.6f);
        setParam (p, "macro_droplets", 0.72f); setParam (p, "macro_chrome", 0.64f);
    }
    if (sc == "busy")
    {
        setParam (p, "s4_on", 1.0f);
        setParam (p, "pulse_on", 1.0f); setParam (p, "pulse_depth", 0.7f);
        setParam (p, "rev_on", 1.0f); setParam (p, "dly_on", 1.0f); setParam (p, "res_on", 1.0f);
        setParam (p, "tilt_x", -0.35f); setParam (p, "tilt_y", 0.3f);
        setParam (p, "macro_flow", 0.8f); setParam (p, "macro_space", 0.66f); setParam (p, "macro_viscosity", 0.3f);
    }
    if (sc == "tilt") { setParam (p, "tilt_x", 0.72f); setParam (p, "tilt_y", -0.5f); setParam (p, "macro_flow", 0.7f); }
    if (sc == "wobble") { setParam (p, "wob_pitch", 0.6f); setParam (p, "wob_amp", 0.4f); }
    if (sc == "frozen") setParam (p, "freeze", 1.0f);
}

/// Audio-thread side of a scenario: called before every UI frame.
void driveViz (qs::VizState& v, const juce::String& sc, int frame, int totalFrames, Rng& rng)
{
    const float t = (float) frame / 60.0f;
    const float tEnd = (float) (totalFrames - 1) / 60.0f;
    auto event = [&] (int stream, int flags, float pitch, float pan, float gain, float len)
    {
        qs::GrainEvent e;
        e.stream = (uint8_t) stream; e.flags = (uint8_t) flags;
        e.pitch = pitch; e.pan = pan; e.gain = gain; e.lengthSec = len; e.position = rng.next();
        v.events.push (e);
    };

    v.bpm = 120.0f;
    v.beatPhase = std::fmod (t * 2.0f, 1.0f);
    v.bufferFill = 0.42f;
    v.splitVoices[0] = 3;
    v.inLevel = 0.0f; v.outLevelL = 0.0f; v.outLevelR = 0.0f;

    if (sc == "idle") return;

    v.inLevel = 0.35f + 0.2f * rng.next();
    v.outLevelL = 0.45f + 0.2f * rng.next();
    v.outLevelR = 0.40f + 0.2f * rng.next();
    v.streamLevel[0] = 0.5f + 0.3f * rng.next();
    v.activeGrains = 12 + (int) (rng.next() * 6.0f);
    v.bufferFill = 0.78f;

    if (sc == "frozen")
    {
        v.frozen = true;
        v.bufferFill = 1.0f;
        if (frame % 5 == 0) event (0, 0, rng.bi() * 7.0f, rng.bi() * 0.6f, 0.4f, 0.25f);
        return;
    }
    if (sc == "wobble")
    {
        // a transient has just hit: a jelly oscillation, sampled near a large displacement on the last frame
        const float ph = tEnd - t;
        v.wobbleX = 1.25f * std::cos (ph * 38.0f) * std::exp (-ph * 1.5f);
        v.wobbleY = 1.0f * std::cos (ph * 50.0f + 0.4f) * std::exp (-ph * 1.5f);
        if (frame % 4 == 0) event (0, 0, rng.bi() * 5.0f, rng.bi() * 0.7f, 0.5f, 0.2f);
        return;
    }
    if (sc == "tilt")
    {
        // the blob is still catching up with the handle, rolling down-right
        const float k = 1.0f - std::exp (-(t + 0.2f) * 1.6f);
        v.blobX = 0.72f * k; v.blobY = -0.5f * k;
        v.blobVX = 0.72f * 1.6f * (1.0f - k) * 2.2f; v.blobVY = -0.5f * 1.6f * (1.0f - k) * 2.2f;
        if (frame % 3 == 0) event (0, 0, rng.bi() * 9.0f, rng.bi() * 0.8f, 0.45f, 0.3f);
        return;
    }

    // split / busy
    v.splitVoices[1] = 4; v.splitVoices[2] = 2;
    v.streamLevel[1] = 0.4f + 0.3f * rng.next();
    v.streamLevel[2] = 0.3f + 0.3f * rng.next();
    const float cyc = juce::jmin (1.0f, t / juce::jmax (0.1f, tEnd * 0.7f));
    v.split[0] = cyc;
    v.split[1] = 0.62f * cyc;
    v.split[2] = 0.0f;
    v.activeGrains = 31;
    if (frame % 3 == 0) event (2, 0, rng.bi() * 12.0f, rng.bi(), 0.3f + 0.4f * rng.next(), 0.2f + 0.3f * rng.next());
    if (frame % 7 == 0) event (0, 2, rng.bi() * 7.0f, rng.bi(), 0.4f, 0.3f);

    if (sc == "busy")
    {
        v.splitVoices[3] = 3;
        v.streamLevel[3] = 0.5f;
        v.activeGrains = 58;
        v.blobX = -0.30f + 0.05f * std::sin (t * 2.0f); v.blobY = 0.26f;
        v.blobVX = 0.1f * std::cos (t * 2.0f);
        v.wobbleX = 0.35f * std::sin (t * 31.0f); v.wobbleY = 0.25f * std::cos (t * 23.0f);
        v.pulseGain = 0.45f + 0.5f * std::fmod (t * 2.0f, 1.0f);
        v.limiterGR = 0.7f;
        v.split[2] = 0.35f;
        event (1, 0, rng.bi() * 14.0f, rng.bi(), 0.2f + 0.6f * rng.next(), 0.15f + 0.4f * rng.next());
        if (frame % 2 == 0) event (3, 4, rng.bi() * 10.0f, rng.bi(), 0.5f, 0.35f);
        // a bounce chain on stream 4: hops come faster and quieter, timed so one is mid-air at the end
        static const int hops[] = { 46, 28, 14, 5 };
        int k = 0;
        for (int back : hops)
        {
            if (frame == totalFrames - 1 - back) event (3, 1, 0.0f, 0.3f, 0.8f * std::pow (0.8f, (float) k), 0.1f);
            ++k;
        }
    }
}

int tabIndex (const juce::String& name)
{
    const juce::StringArray names { "grains", "mercury", "chrome", "space" };
    return juce::jmax (0, names.indexOf (name.toLowerCase()));
}

bool parse (const juce::StringArray& args, Options& o)
{
    for (int i = 0; i < args.size(); ++i)
    {
        const auto& a = args[i];
        auto value = [&] { return i + 1 < args.size() ? args[++i] : juce::String(); };
        if (a == "--width") o.width = value().getIntValue();
        else if (a == "--tab") o.tab = value();
        else if (a == "--stream") o.stream = value().getIntValue();
        else if (a == "--scenario") o.scenario = value();
        else if (a == "--frames") o.frames = juce::jmax (1, value().getIntValue());
        else if (a == "--pixel-scale") o.pixelScale = value().getFloatValue();
        else if (a == "--bench") o.bench = true;
        else if (a == "--coverage") o.coverage = true;
        else if (a == "--browser") o.browser = true;
        else if (a == "--open") o.openSelector = value();
        else if (a == "--crop")
        {
            const auto parts = juce::StringArray::fromTokens (value(), ",", "");
            if (parts.size() == 4) o.crop = { parts[0].getIntValue(), parts[1].getIntValue(), parts[2].getIntValue(), parts[3].getIntValue() };
        }
        else if (! a.startsWith ("--")) o.out = a;
        else { std::cerr << "unknown option " << a << "\n"; return false; }
    }
    return o.bench || o.coverage || o.out.isNotEmpty();
}
} // namespace

int main (int argc, char* argv[])
{
    Options opt;
    if (! parse (juce::StringArray (argv + 1, argc - 1), opt))
    {
        std::cerr << "usage: ui_snapshot OUT.png [--width W] [--tab grains|mercury|chrome|space] [--stream N]\n"
                     "                   [--scenario idle|split|wobble|tilt|busy|frozen] [--frames N] [--pixel-scale S]\n"
                     "                   [--browser] [--open PARAM_ID] [--crop x,y,w,h]\n"
                     "       ui_snapshot --bench [--width W] [--scenario S] [--frames N]\n"
                     "       ui_snapshot --coverage\n";
        return 2;
    }

    juce::ScopedJuceInitialiser_GUI gui;
    int result = 0;
    {
        std::unique_ptr<juce::AudioProcessor> processor (createPluginFilter());
        auto* qp = dynamic_cast<QuicksilverProcessor*> (processor.get());
        if (qp == nullptr) return 1;
        qp->setPlayConfigDetails (2, 2, 48000.0, 512);
        qp->prepareToPlay (48000.0, 512);
        qp->editorWidth = opt.width;
        applyScenarioParams (*qp, opt.scenario);

        auto* base = qp->createEditorAndMakeActive();
        auto* editor = dynamic_cast<qs::ui::QuicksilverEditor*> (base);
        if (editor == nullptr) return 1;
        const double ratio = (double) qs::ui::kBaseWidth / (double) qs::ui::kBaseHeight;
        editor->setSize (opt.width, juce::roundToInt ((double) opt.width / ratio));
        editor->setTab (tabIndex (opt.tab));
        editor->setStream (opt.stream - 1);

        if (opt.coverage)
        {
            juce::StringArray seen;
            for (int tab = 0; tab < 4; ++tab)
                for (int s = 0; s < (tab == 0 ? 4 : 1); ++s)
                {
                    editor->setTab (tab);
                    editor->setStream (s);
                    seen.mergeArray (editor->getVisibleParameterIds());
                }
            int missing = 0;
            for (auto& p : qs::allParams())
                if (! seen.contains (p.id)) { std::cout << "MISSING " << p.id << "\n"; ++missing; }
            std::cout << "parameters: " << qs::allParams().size() << ", reachable in the UI: "
                      << (int) qs::allParams().size() - missing << ", missing: " << missing << "\n";
            result = missing == 0 ? 0 : 1;
        }
        else
        {
            Rng rng;
            auto& viz = qp->getViz();
            const int warm = opt.bench ? 60 : opt.frames;
            for (int f = 0; f < warm; ++f)
            {
                driveViz (viz, opt.scenario, f, warm, rng);
                editor->advanceFrame (1.0 / 60.0);
            }

            if (opt.bench)
            {
                const float scale = (float) opt.width / (float) qs::ui::kBaseWidth * opt.pixelScale;
                double total = 0.0;
                int n = 0;
                for (int f = 0; f < opt.frames; ++f)
                {
                    driveViz (viz, opt.scenario, warm - 1, warm, rng);
                    editor->advanceFrame (1.0 / 60.0);
                    total += editor->benchmarkBlob (1, scale);
                    ++n;
                }
                std::cout << "scenario " << opt.scenario << ", width " << opt.width << ": blob render "
                          << juce::String (total / juce::jmax (1, n), 3) << " ms/frame (mean of " << n << " frames)\n";
            }
            else
            {
                if (opt.browser) editor->showPresetBrowser();
                if (opt.openSelector.isNotEmpty()) editor->showSelectorList (opt.openSelector);
                auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, opt.pixelScale);
                if (! opt.crop.isEmpty())
                    image = image.getClippedImage (opt.crop.getIntersection (image.getBounds()));
                juce::File outFile = juce::File::getCurrentWorkingDirectory().getChildFile (opt.out);
                outFile.deleteFile();
                outFile.getParentDirectory().createDirectory();
                juce::FileOutputStream stream (outFile);
                juce::PNGImageFormat png;
                if (! stream.openedOk() || ! png.writeImageToStream (image, stream))
                {
                    std::cerr << "could not write " << outFile.getFullPathName() << "\n";
                    result = 1;
                }
                else
                    std::cout << "wrote " << outFile.getFullPathName() << " (" << image.getWidth() << "x" << image.getHeight() << ")\n";
            }
        }

        qp->editorBeingDeleted (base);
        delete base;
    }
    return result;
}
