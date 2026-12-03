// sp_ui_snapshot: renders the Spool editor offscreen.
//
//   sp_ui_snapshot OUT.png [--width W] [--tab signal|tape|motion|splice|space]
//                          [--scenario idle|print|chord|split|busy|splice|full] [--frames N] [--pixel-scale S]
//                          [--browser] [--open PARAM_ID] [--splice-list STEP] [--category NAME]
//                          [--crop x,y,w,h]
//   sp_ui_snapshot --bench [--width W] [--scenario ...] [--frames N] [--pixel-scale S]
//   sp_ui_snapshot --coverage          every parameter must have a control
//   sp_ui_snapshot --lifecycle         open / close the editor repeatedly, switch presets while open
//
// No audio runs here: the tool plays the audio thread's part and writes fake data into SpViz.
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "ui/SpoolEditor.h"
#include "ui/Theme.h"

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

namespace
{
struct Options
{
    juce::String out, tab = "signal", scenario = "idle", openSelector, category;
    int width = sp::ui::kBaseWidth, frames = 90, spliceList = -1;
    float pixelScale = 1.0f;
    bool bench = false, coverage = false, lifecycle = false, browser = false;
    juce::Rectangle<int> crop;
};

void setParam (SpoolProcessor& p, const char* id, float plain)
{
    if (auto* prm = p.apvts.getParameter (id))
        prm->setValueNotifyingHost (prm->convertTo0to1 (plain));
}

/// Parameter side of a scenario (applied once).
void applyScenarioParams (SpoolProcessor& p, const juce::String& sc)
{
    if (sc == "idle") return;
    setParam (p, "rev_on", 1.0f); setParam (p, "echo_on", 1.0f);
    setParam (p, "oscb_level", 0.5f); setParam (p, "oscb_shape", 3.3f); setParam (p, "metal", 0.35f);
    setParam (p, "wear", 0.45f); setParam (p, "fade", 0.3f);
    if (sc == "split" || sc == "busy" || sc == "splice")
    {
        setParam (p, "heads", 3.0f); setParam (p, "split_amount", 0.7f); setParam (p, "head_offset", 0.18f);
        setParam (p, "wow", 0.5f); setParam (p, "flutter", 0.3f); setParam (p, "dropouts", 0.4f); setParam (p, "hiss", 0.3f);
        setParam (p, "lfo_cutoff", 0.4f); setParam (p, "lfo_shape", 1.0f);
    }
    if (sc == "busy" || sc == "splice")
    {
        setParam (p, "splice_on", 1.0f);
        static const int types[16] = { 0, 0, 1, 0, 0, 2, 0, 4, 0, 0, 3, 0, 5, 0, 6, 4 };
        for (int i = 0; i < 16; ++i)
            setParam (p, ("splice" + juce::String (i + 1) + "_type").toRawUTF8(), (float) types[i]);
        setParam (p, "pulse_on", 1.0f); setParam (p, "pulse_depth", 0.7f);
        setParam (p, "tilt_x", -0.3f); setParam (p, "tilt_y", 0.35f);
        setParam (p, "macro_pulse", 0.6f); setParam (p, "macro_space", 0.66f); setParam (p, "macro_age", 0.62f);
        setParam (p, "lfo_sync", 1.0f); setParam (p, "rev_shimmer", 0.4f);
    }
}

/// Audio-thread side of a scenario: called before every UI frame.
void driveViz (sp::SpViz& v, const juce::String& sc, int frame, int totalFrames)
{
    const float t = (float) frame / 60.0f;
    const float tEnd = (float) (totalFrames - 1) / 60.0f;
    auto voice = [&v] (int slot, int note, float level, float phase, int passes, int heads, float split, bool printing, float speed = 0.0f)
    {
        auto& z = v.voice[slot];
        z.note = note; z.level = level; z.loopPhase = phase - std::floor (phase); z.passes = passes; z.heads = heads;
        z.split = split; z.printing = printing; z.speed = speed;
    };

    v.bpm = 120.0f;
    v.beatPhase = std::fmod (t * 2.0f, 1.0f);
    v.lfo = std::sin (t * 3.0f);
    if (sc == "idle") return;

    const float fade = juce::jmin (1.0f, t * 3.0f);
    v.outLevelL = 0.42f + 0.1f * std::sin (t * 9.0f);
    v.outLevelR = 0.38f + 0.1f * std::cos (t * 7.0f);
    v.wow = 0.12f * std::sin (t * 4.4f);

    if (sc == "print")
    {
        // one note, two thirds of the way through its first pass
        voice (0, 57, 0.8f * fade, 0.66f - (tEnd - t) * 0.5f, 0, 2, 0.0f, true);
        v.activeVoices = 1;
        return;
    }
    if (sc == "chord")
    {
        voice (0, 48, 0.80f * fade, 0.10f + t * 0.50f, 3, 1, 0.0f, false);
        voice (1, 60, 0.60f * fade, 0.45f + t * 0.50f, 9, 1, 0.0f, false);
        voice (2, 67, 0.50f * fade, 0.62f - (tEnd - t) * 0.5f, 0, 1, 0.0f, true);
        v.activeVoices = 3;
        return;
    }

    // split / busy / splice: heads fan out over the run, one note has just been struck, one is old
    const float cyc = juce::jmin (1.0f, t / juce::jmax (0.1f, tEnd * 0.7f));
    voice (0, 45, 0.85f * fade, 0.08f + t * 0.5f, 2, 3, 0.3f * cyc, false);
    voice (1, 57, 0.60f * fade, 0.30f + t * 0.5f, 14, 3, cyc, false);
    voice (2, 64, 0.55f * fade, 0.58f - (tEnd - t) * 0.5f, 0, 3, 0.0f, true);
    voice (3, 72, 0.45f * fade, 0.70f + t * 0.5f, 31, 2, 0.6f * cyc, false, 7.0f);
    v.activeVoices = 4;

    if (sc == "busy" || sc == "splice")
    {
        voice (4, 52, 0.50f * fade, 0.85f + t * 0.5f, 6, 3, 0.5f * cyc, false);
        voice (5, 60, 0.70f * fade, 0.20f + t * 0.5f, 1, 4, 0.8f * cyc, false);
        voice (6, 76, 0.35f * fade, 0.40f - (tEnd - t) * 0.5f, 0, 1, 0.0f, true);
        voice (7, 79, 0.40f * fade, 0.55f + t * 0.5f, 22, 2, 0.2f * cyc, false);
        v.activeVoices = 8;
        v.tiltX = -0.3f + 0.04f * std::sin (t * 2.0f); v.tiltY = 0.35f;
        const float beat = std::fmod (t * 2.0f, 1.0f);
        v.pulseGain = 0.35f + 0.65f * std::pow (beat, 0.6f);
        v.limiterGR = 0.72f;
        v.spliceStep = (int) (t * 8.0f) % 16;
        v.spliceType = 0;
        if (sc == "splice")
        {
            v.spliceStep = 7;
            v.spliceType = 4;
        }
    }
    if (sc == "full")
    {
        for (int i = 0; i < 16; ++i)
            voice (i, 36 + i * 3, 0.3f + 0.04f * (float) i, 0.06f * (float) i + t * 0.5f, i % 5 == 0 ? 0 : i * 2, 1 + i % 4, 0.5f * cyc, i % 5 == 0);
        v.activeVoices = 16;
    }
}

int tabIndex (const juce::String& name)
{
    const juce::StringArray names { "signal", "tape", "motion", "splice", "space" };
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
        else if (a == "--splice-list") o.spliceList = value().getIntValue();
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
    explicit LifecycleRunner (SpoolProcessor& proc) : p (proc) { startTimer (1); }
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
            if (dynamic_cast<sp::ui::SpoolEditor*> (base) == nullptr) { finish (1); return; }
            const double ratio = (double) sp::ui::kBaseWidth / (double) sp::ui::kBaseHeight;
            const int w = round % 3 == 0 ? 825 : (round % 3 == 1 ? 1100 : 1650);
            base->setSize (w, juce::roundToInt ((double) w / ratio));
            frame = 0;
            return;
        }
        auto* editor = static_cast<sp::ui::SpoolEditor*> (base);
        const int f = frame;
        driveViz (p.getViz(), (f / 10) % 3 == 0 ? "busy" : ((f / 10) % 3 == 1 ? "splice" : "full"), f + round * 7, kFrames);
        if (f % 8 == 0) p.presets.step (1);
        if (f % 5 == 0) editor->setTab ((f / 5 + round) % 5);
        if (f == 12) editor->showPresetBrowser();
        if (f == 20) editor->showSelectorList ("loop_div");
        if (f == 28) editor->showSpliceList (round % 16);
        if (f == 33) p.presets.loadFactory (0);
        if (f == 35) setParam (p, "splice3_type", (float) (round % 7));
        if (f == 37) setParam (p, "loop_sync", (float) (round % 2));
        editor->advanceFrame (1.0 / 60.0);
        if (! editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f).isValid()) { finish (1); return; }
        if (++frame >= kFrames)
        {
            close();
            ++round;
        }
    }

    SpoolProcessor& p;
    juce::AudioProcessorEditor* base = nullptr;
    int round = 0, frame = 0;
};

int runLifecycle (SpoolProcessor& p)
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
        std::cerr << "usage: sp_ui_snapshot OUT.png [--width W] [--tab signal|tape|motion|splice|space]\n"
                     "                      [--scenario idle|print|chord|split|busy|splice|full] [--frames N] [--pixel-scale S]\n"
                     "                      [--browser] [--open PARAM_ID] [--splice-list STEP] [--category NAME] [--crop x,y,w,h]\n"
                     "       sp_ui_snapshot --bench [--width W] [--scenario S] [--frames N] [--pixel-scale S]\n"
                     "       sp_ui_snapshot --coverage | --lifecycle\n";
        return 2;
    }

    juce::ScopedJuceInitialiser_GUI gui;
    int result = 0;
    {
        std::unique_ptr<juce::AudioProcessor> processor (createPluginFilter());
        auto* ap = dynamic_cast<SpoolProcessor*> (processor.get());
        if (ap == nullptr) return 1;
        ap->setPlayConfigDetails (0, 2, 48000.0, 512);
        ap->prepareToPlay (48000.0, 512);

        if (opt.lifecycle)
            return runLifecycle (*ap);

        ap->editorWidth = opt.width;
        applyScenarioParams (*ap, opt.scenario);

        auto* base = ap->createEditorAndMakeActive();
        auto* editor = dynamic_cast<sp::ui::SpoolEditor*> (base);
        if (editor == nullptr) return 1;
        const double ratio = (double) sp::ui::kBaseWidth / (double) sp::ui::kBaseHeight;
        editor->setSize (opt.width, juce::roundToInt ((double) opt.width / ratio));
        editor->setTab (tabIndex (opt.tab));
        if (opt.category.isNotEmpty()) editor->previewCategoryAccent (opt.category);

        if (opt.coverage)
        {
            const auto seen = editor->getReachableParameterIds();
            int missing = 0;
            for (auto& p : sp::allParams())
                if (! seen.contains (p.id)) { std::cout << "MISSING " << p.id << "\n"; ++missing; }
            std::cout << "parameters: " << sp::allParams().size() << ", reachable in the UI: "
                      << (int) sp::allParams().size() - missing << ", missing: " << missing << "\n";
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
                const float scale = (float) opt.width / (float) sp::ui::kBaseWidth * opt.pixelScale;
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
                if (opt.spliceList >= 0) editor->showSpliceList (opt.spliceList);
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
