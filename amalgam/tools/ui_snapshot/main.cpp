// am_ui_snapshot: renders the Amalgam editor offscreen.
//
//   am_ui_snapshot OUT.png [--width W] [--tab sound|liquid|pattern|space]
//                          [--scenario idle|chord|split|busy|glitch] [--frames N] [--pixel-scale S]
//                          [--browser] [--open PARAM_ID] [--glitch-list STEP] [--category NAME]
//                          [--crop x,y,w,h]
//   am_ui_snapshot --bench [--width W] [--scenario ...] [--frames N] [--pixel-scale S]
//   am_ui_snapshot --coverage          every parameter must have a control
//   am_ui_snapshot --lifecycle         open / close the editor repeatedly, switch presets while open
//
// No audio runs here: the tool plays the audio thread's part and writes fake data into AmViz.
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "ui/AmalgamEditor.h"
#include "ui/Theme.h"

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

namespace
{
struct Options
{
    juce::String out, tab = "sound", scenario = "idle", openSelector, category;
    int width = am::ui::kBaseWidth, frames = 90, glitchList = -1;
    float pixelScale = 1.0f;
    bool bench = false, coverage = false, lifecycle = false, browser = false;
    juce::Rectangle<int> crop;
};

void setParam (AmalgamProcessor& p, const char* id, float plain)
{
    if (auto* prm = p.apvts.getParameter (id))
        prm->setValueNotifyingHost (prm->convertTo0to1 (plain));
}

/// Parameter side of a scenario (applied once).
void applyScenarioParams (AmalgamProcessor& p, const juce::String& sc)
{
    if (sc == "idle") return;
    setParam (p, "rev_on", 1.0f); setParam (p, "dly_on", 1.0f);
    setParam (p, "macro_chrome", 0.62f);
    setParam (p, "mod1_src", 3.0f); setParam (p, "mod1_dst", 6.0f); setParam (p, "mod1_amt", 0.35f);
    setParam (p, "mod2_src", 5.0f); setParam (p, "mod2_dst", 4.0f); setParam (p, "mod2_amt", -0.2f);
    if (sc == "split" || sc == "busy" || sc == "glitch")
    {
        setParam (p, "droplets", 4.0f); setParam (p, "split_amount", 0.7f);
        setParam (p, "macro_droplets", 0.66f); setParam (p, "wob_pitch", 0.4f); setParam (p, "wob_amp", 0.3f);
        setParam (p, "oscb_level", 0.5f); setParam (p, "oscb_shape", 3.3f); setParam (p, "metal", 0.35f);
    }
    if (sc == "busy" || sc == "glitch")
    {
        setParam (p, "pat_mode", 6.0f); setParam (p, "pat_length", 12.0f);
        static const int pitches[16] = { 0, 0, 2, 0, 4, 0, -3, 0, 7, 5, 0, 2, 0, 0, 0, 0 };
        static const int types[16] = { 2, 1, 1, 0, 2, 3, 1, 0, 2, 1, 3, 1, 2, 1, 1, 1 };
        for (int i = 0; i < 16; ++i)
        {
            setParam (p, ("step" + juce::String (i + 1) + "_pitch").toRawUTF8(), (float) pitches[i]);
            setParam (p, ("step" + juce::String (i + 1) + "_type").toRawUTF8(), (float) types[i]);
        }
        setParam (p, "glitch_on", 1.0f);
        setParam (p, "pulse_on", 1.0f); setParam (p, "pulse_depth", 0.7f);
        setParam (p, "tilt_x", -0.3f); setParam (p, "tilt_y", 0.35f);
        setParam (p, "macro_pulse", 0.6f); setParam (p, "macro_space", 0.66f); setParam (p, "macro_viscosity", 0.3f);
        setParam (p, "lfo1_sync", 1.0f); setParam (p, "bounce_on", 1.0f);
    }
}

/// Audio-thread side of a scenario: called before every UI frame.
void driveViz (am::AmViz& v, const juce::String& sc, int frame, int totalFrames)
{
    const float t = (float) frame / 60.0f;
    const float tEnd = (float) (totalFrames - 1) / 60.0f;
    auto voice = [&v] (int slot, int note, float level, float split, float wobble, int droplets)
    {
        auto& z = v.voice[slot];
        z.note = note; z.level = level; z.split = split; z.wobble = wobble; z.pitch = (float) note; z.droplets = droplets;
    };

    v.bpm = 120.0f;
    v.beatPhase = std::fmod (t * 2.0f, 1.0f);
    if (sc == "idle") return;

    const float fade = juce::jmin (1.0f, t * 3.0f);
    v.outLevelL = 0.42f + 0.1f * std::sin (t * 9.0f);
    v.outLevelR = 0.38f + 0.1f * std::cos (t * 7.0f);

    if (sc == "chord")
    {
        voice (0, 48, 0.75f * fade, 0.0f, 0.0f, 1);
        voice (1, 60, 0.55f * fade, 0.0f, 0.0f, 1);
        voice (2, 64, 0.50f * fade, 0.0f, 0.0f, 1);
        voice (3, 67, 0.45f * fade, 0.0f, 0.0f, 1);
        voice (4, 74, 0.35f * fade, 0.0f, 0.0f, 1);
        v.activeVoices = 5;
        return;
    }

    // split / busy / glitch: droplets fan out over the run and one voice has just been struck
    const float cyc = juce::jmin (1.0f, t / juce::jmax (0.1f, tEnd * 0.7f));
    const float ph = tEnd - t;
    voice (0, 45, 0.80f * fade, 0.25f * cyc, 0.0f, 4);
    voice (1, 57, 0.60f * fade, cyc, 0.0f, 4);
    voice (2, 64, 0.55f * fade, 0.85f * cyc, 0.8f * std::cos (ph * 40.0f) * std::exp (-ph * 2.0f), 4);
    voice (3, 72, 0.45f * fade, 0.6f * cyc, 0.0f, 3);
    v.activeVoices = 4;

    if (sc == "busy" || sc == "glitch")
    {
        voice (4, 79, 0.40f * fade, 0.0f, 0.0f, 1);
        v.activeVoices = 5;
        v.tiltX = -0.3f + 0.04f * std::sin (t * 2.0f); v.tiltY = 0.35f;
        const float beat = std::fmod (t * 2.0f, 1.0f);
        v.pulseGain = 0.35f + 0.65f * std::pow (beat, 0.6f);
        v.limiterGR = 0.72f;
        v.patternStep = (int) (t * 8.0f) % 12;
        v.glitchStep = (int) (t * 8.0f) % 16;
        v.glitchType = 0;
        if (sc == "glitch")
        {
            v.glitchStep = 6;
            v.glitchType = 4;
        }
    }
}

int tabIndex (const juce::String& name)
{
    const juce::StringArray names { "sound", "liquid", "pattern", "space" };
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
        else if (a == "--scenario") o.scenario = value();
        else if (a == "--frames") o.frames = juce::jmax (1, value().getIntValue());
        else if (a == "--pixel-scale") o.pixelScale = value().getFloatValue();
        else if (a == "--bench") o.bench = true;
        else if (a == "--coverage") o.coverage = true;
        else if (a == "--lifecycle") o.lifecycle = true;
        else if (a == "--browser") o.browser = true;
        else if (a == "--open") o.openSelector = value();
        else if (a == "--glitch-list") o.glitchList = value().getIntValue();
        else if (a == "--category") o.category = value();
        else if (a == "--crop")
        {
            const auto parts = juce::StringArray::fromTokens (value(), ",", "");
            if (parts.size() == 4) o.crop = { parts[0].getIntValue(), parts[1].getIntValue(), parts[2].getIntValue(), parts[3].getIntValue() };
        }
        else if (! a.startsWith ("--")) o.out = a;
        else { std::cerr << "unknown option " << a << "\n"; return false; }
    }
    return o.bench || o.coverage || o.lifecycle || o.out.isNotEmpty();
}

/// Opens and closes the editor repeatedly, switching presets, tabs and sizes while it is open.
/// Runs inside the message loop so asynchronous callbacks (preset change broadcasts, parameter
/// attachments) are delivered just as they are in a host.
struct LifecycleRunner final : private juce::Timer
{
    explicit LifecycleRunner (AmalgamProcessor& proc) : p (proc) { startTimer (1); }
    ~LifecycleRunner() override { close(); }

    int result = 0;

private:
    static constexpr int kRounds = 12, kFrames = 40;

    void close()
    {
        if (base == nullptr) return;
        p.editorBeingDeleted (base);
        delete base;
        base = nullptr;
    }

    void finish (int code)
    {
        result = code;
        stopTimer();
        close();
        juce::MessageManager::getInstance()->stopDispatchLoop();
    }

    void timerCallback() override
    {
        if (base == nullptr)
        {
            if (round >= kRounds)
            {
                std::cout << "lifecycle: " << kRounds << " open/close rounds with preset, tab and size changes completed\n";
                finish (0);
                return;
            }
            base = p.createEditorAndMakeActive();
            if (dynamic_cast<am::ui::AmalgamEditor*> (base) == nullptr) { finish (1); return; }
            const double ratio = (double) am::ui::kBaseWidth / (double) am::ui::kBaseHeight;
            const int w = round % 3 == 0 ? 825 : (round % 3 == 1 ? 1100 : 1650);
            base->setSize (w, juce::roundToInt ((double) w / ratio));
            frame = 0;
            return;
        }
        auto* editor = static_cast<am::ui::AmalgamEditor*> (base);
        const int f = frame;
        driveViz (p.getViz(), (f / 10) % 2 == 0 ? "busy" : "glitch", f + round * 7, kFrames);
        if (f % 8 == 0) p.presets.step (1);
        if (f % 5 == 0) editor->setTab ((f / 5 + round) % 4);
        if (f == 12) editor->showPresetBrowser();
        if (f == 20) editor->showSelectorList ("pat_mode");
        if (f == 28) editor->showGlitchList (round % 16);
        if (f == 33) p.presets.loadFactory (0);
        if (f == 35) setParam (p, "glitch3_type", (float) (round % 7));
        editor->advanceFrame (1.0 / 60.0);
        if (! editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f).isValid()) { finish (1); return; }
        if (++frame >= kFrames)
        {
            close();
            ++round;
        }
    }

    AmalgamProcessor& p;
    juce::AudioProcessorEditor* base = nullptr;
    int round = 0, frame = 0;
};

int runLifecycle (AmalgamProcessor& p)
{
    LifecycleRunner runner (p);
    juce::MessageManager::getInstance()->runDispatchLoop();
    return runner.result;
}
} // namespace

int main (int argc, char* argv[])
{
    Options opt;
    if (! parse (juce::StringArray (argv + 1, argc - 1), opt))
    {
        std::cerr << "usage: am_ui_snapshot OUT.png [--width W] [--tab sound|liquid|pattern|space]\n"
                     "                      [--scenario idle|chord|split|busy|glitch] [--frames N] [--pixel-scale S]\n"
                     "                      [--browser] [--open PARAM_ID] [--glitch-list STEP] [--category NAME] [--crop x,y,w,h]\n"
                     "       am_ui_snapshot --bench [--width W] [--scenario S] [--frames N] [--pixel-scale S]\n"
                     "       am_ui_snapshot --coverage | --lifecycle\n";
        return 2;
    }

    juce::ScopedJuceInitialiser_GUI gui;
    int result = 0;
    {
        std::unique_ptr<juce::AudioProcessor> processor (createPluginFilter());
        auto* ap = dynamic_cast<AmalgamProcessor*> (processor.get());
        if (ap == nullptr) return 1;
        ap->setPlayConfigDetails (0, 2, 48000.0, 512);
        ap->prepareToPlay (48000.0, 512);

        if (opt.lifecycle)
            return runLifecycle (*ap);

        ap->editorWidth = opt.width;
        applyScenarioParams (*ap, opt.scenario);

        auto* base = ap->createEditorAndMakeActive();
        auto* editor = dynamic_cast<am::ui::AmalgamEditor*> (base);
        if (editor == nullptr) return 1;
        const double ratio = (double) am::ui::kBaseWidth / (double) am::ui::kBaseHeight;
        editor->setSize (opt.width, juce::roundToInt ((double) opt.width / ratio));
        editor->setTab (tabIndex (opt.tab));
        if (opt.category.isNotEmpty()) editor->previewCategoryAccent (opt.category);

        if (opt.coverage)
        {
            const auto seen = editor->getReachableParameterIds();
            int missing = 0;
            for (auto& p : am::allParams())
                if (! seen.contains (p.id)) { std::cout << "MISSING " << p.id << "\n"; ++missing; }
            std::cout << "parameters: " << am::allParams().size() << ", reachable in the UI: "
                      << (int) am::allParams().size() - missing << ", missing: " << missing << "\n";
            result = missing == 0 ? 0 : 1;
        }
        else
        {
            auto& viz = ap->getViz();
            const int warm = opt.bench ? 60 : opt.frames;
            for (int f = 0; f < warm; ++f)
            {
                driveViz (viz, opt.scenario, f, warm);
                editor->advanceFrame (1.0 / 60.0);
            }

            if (opt.bench)
            {
                const float scale = (float) opt.width / (float) am::ui::kBaseWidth * opt.pixelScale;
                double stage = 0.0, whole = 0.0;
                for (int f = 0; f < opt.frames; ++f)
                {
                    driveViz (viz, opt.scenario, warm - 1 - (f % 20), warm);
                    editor->advanceFrame (1.0 / 60.0);
                    stage += editor->benchmarkStage (1, scale);
                    const auto t0 = juce::Time::getHighResolutionTicks();
                    auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, opt.pixelScale);
                    whole += juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0);
                }
                const double n = (double) juce::jmax (1, opt.frames);
                std::cout << "scenario " << opt.scenario << ", " << editor->getWidth() << "x" << editor->getHeight() << " @" << opt.pixelScale
                          << "x: stage paint " << juce::String (stage / n, 2) << " ms/frame, full editor repaint (every component) "
                          << juce::String (whole * 1000.0 / n, 2) << " ms (mean of " << opt.frames << " frames)\n";
            }
            else
            {
                if (opt.browser) editor->showPresetBrowser();
                if (opt.openSelector.isNotEmpty()) editor->showSelectorList (opt.openSelector);
                if (opt.glitchList >= 0) editor->showGlitchList (opt.glitchList);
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

        ap->editorBeingDeleted (base);
        delete base;
    }
    return result;
}
