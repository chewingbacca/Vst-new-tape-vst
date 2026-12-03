#include "TopBar.h"

namespace sp::ui
{
namespace
{
constexpr int kUserIdBase = 100000;
constexpr int kSaveId = 200000, kDeleteId = 200001;
}

TopBar::TopBar (SpoolProcessor& p) : proc (p)
{
    for (auto* c : std::initializer_list<juce::Component*> { &prevButton, &nextButton, &nameButton, &saveButton, &deleteButton,
                                                             &outBarL, &outBarR, &grBar })
        addAndMakeVisible (*c);

    nameButton.setJustification (juce::Justification::centredLeft);
    nameButton.setBold (true);
    nameButton.setTextSize (13.0f);
    nameButton.setHint ("Preset browser");
    prevButton.setHint ("Previous preset");
    nextButton.setHint ("Next preset");
    saveButton.setHint ("Save the current sound as a user preset");
    deleteButton.setHint ("Delete this user preset");
    outBarL.setColour (col::ink);
    outBarR.setColour (col::ink);
    grBar.setColour (col::danger);
    grBar.setInverted (true);

    prevButton.onClick = [this] { proc.presets.step (-1); };
    nextButton.onClick = [this] { proc.presets.step (1); };
    nameButton.onClick = [this] { openBrowser(); };
    saveButton.onClick = [this] { openSavePrompt(); };
    deleteButton.onClick = [this] { deleteCurrent(); };

    proc.presets.addChangeListener (this);
    refreshPreset();
}

TopBar::~TopBar()
{
    proc.presets.removeChangeListener (this);
}

void TopBar::changeListenerCallback (juce::ChangeBroadcaster*)
{
    refreshPreset();
    if (onPresetChanged) onPresetChanged();
}

void TopBar::refreshPreset()
{
    auto& pm = proc.presets;
    nameButton.setText (pm.getCurrentName());
    const int f = pm.getCurrentFactoryIndex();
    const bool isUser = f < 0 && pm.getUserPresetNames().contains (pm.getCurrentName());
    category = f >= 0 && f < pm.getNumFactory() ? pm.getFactoryCategory (f) : juce::String (isUser ? "User" : "Unsaved");
    deleteButton.setEnabled (isUser);
    repaint();
}

void TopBar::openBrowser()
{
    auto* host = PopupHost::find (*this);
    if (host == nullptr) return;
    auto& pm = proc.presets;
    std::vector<ListItem> items;

    juce::StringArray categories;
    for (int i = 0; i < pm.getNumFactory(); ++i)
        categories.addIfNotAlreadyThere (pm.getFactoryCategory (i));
    for (auto& cat : categories)
    {
        items.push_back ({ cat.isEmpty() ? juce::String ("Factory") : cat, -1, true, false, false });
        for (int i = 0; i < pm.getNumFactory(); ++i)
            if (pm.getFactoryCategory (i) == cat)
                items.push_back ({ pm.getFactoryName (i), i, false, i == pm.getCurrentFactoryIndex(), false });
    }
    const auto user = pm.getUserPresetNames();
    const bool currentIsUser = pm.getCurrentFactoryIndex() < 0 && user.contains (pm.getCurrentName());
    items.push_back ({ "User", -1, true, false, false });
    if (user.isEmpty())
        items.push_back ({ "Saved presets appear here", -1, false, false, true });
    for (int i = 0; i < user.size(); ++i)
        items.push_back ({ user[i], kUserIdBase + i, false, currentIsUser && user[i] == pm.getCurrentName(), false });
    items.push_back ({ "Manage", -1, true, false, false });
    items.push_back ({ "Save current sound as...", kSaveId, false, false, false });
    if (currentIsUser)
        items.push_back ({ "Delete \"" + pm.getCurrentName() + "\"", kDeleteId, false, false, false });

    juce::Component::SafePointer<TopBar> safe (this);
    host->showList (nameButton, nameButton.getLocalBounds(), std::move (items), [safe, user] (int id)
    {
        if (safe == nullptr) return;
        if (id == kSaveId) safe->openSavePrompt();
        else if (id == kDeleteId) safe->deleteCurrent();
        else if (id >= kUserIdBase) safe->proc.presets.loadUser (user[id - kUserIdBase]);
        else if (id >= 0) safe->proc.presets.loadFactory (id);
    });
}

void TopBar::openSavePrompt()
{
    auto* host = PopupHost::find (*this);
    if (host == nullptr) return;
    juce::Component::SafePointer<TopBar> safe (this);
    host->showPrompt (saveButton, "Save preset as", proc.presets.getCurrentName(), [safe] (const juce::String& name)
    {
        if (safe != nullptr && safe->proc.presets.saveUser (name))
            safe->refreshPreset();
    });
}

void TopBar::deleteCurrent()
{
    auto& pm = proc.presets;
    if (pm.getCurrentFactoryIndex() >= 0) return;
    if (pm.deleteUser (pm.getCurrentName()))
        pm.setCurrentName ("Untitled", -1);   // the sound stays, only the file is gone
    refreshPreset();
}

void TopBar::resized()
{
    auto r = getLocalBounds().reduced (16, 0);
    const int h = 28, y = (getHeight() - h) / 2;
    wordmarkArea = r.removeFromLeft (190);
    r.removeFromLeft (10);

    auto place = [&] (juce::Component& c, int w, int gapAfter)
    {
        c.setBounds (r.removeFromLeft (w).withY (y).withHeight (h));
        r.removeFromLeft (gapAfter);
    };
    place (prevButton, 28, 3);
    place (nameButton, 216, 3);
    place (nextButton, 28, 8);
    place (saveButton, 52, 4);
    place (deleteButton, 30, 14);
    categoryArea = r.removeFromLeft (130).withY (y).withHeight (h);

    meterArea = r.removeFromRight (124).withY (y - 2).withHeight (h + 4);
    r.removeFromRight (18);
    voiceArea = r.removeFromRight (112).withY (y).withHeight (h);
    r.removeFromRight (14);
    bpmArea = r.removeFromRight (56).withY (y).withHeight (h);

    const int labelW = 28;
    const int bx = meterArea.getX() + labelW, bw = meterArea.getWidth() - labelW;
    const int top = meterArea.getY() + 5;
    outBarL.setBounds (bx, top, bw, 4);
    outBarR.setBounds (bx, top + 6, bw, 4);
    grBar.setBounds (bx, top + 17, bw, 4);
}

void TopBar::update (const FrameData& f, float dt)
{
    outBarL.setLevel (LevelBar::toDisplay (f.outLevelL), dt);
    outBarR.setLevel (LevelBar::toDisplay (f.outLevelR), dt);
    // gain reduction: 0..12 dB across the bar
    const float grDb = -20.0f * std::log10 (juce::jlimit (0.05f, 1.0f, f.limiterGR));
    grBar.setLevel (grDb < 0.05f ? 0.0f : juce::jlimit (0.0f, 1.0f, grDb / 12.0f), dt);

    if (std::abs (f.bpm - shownBpm) > 0.049f)
    {
        shownBpm = f.bpm;
        repaint (bpmArea);
    }
    if (f.activeVoices != shownVoices)
    {
        shownVoices = f.activeVoices;
        repaint (voiceArea);
    }
}

void TopBar::paint (juce::Graphics& g)
{
    // ---- wordmark: a loop of chrome ribbon round two small reels, and widely tracked capitals
    {
        auto r = wordmarkArea.toFloat();
        const float cy = r.getCentreY() - 2.0f;
        const juce::Point<float> a (r.getX() + 9.0f, cy), b (r.getX() + 24.0f, cy + 1.5f);
        const float ra = 7.5f, rb = 5.0f;

        // the ribbon: outer tangents of the two reels
        juce::Path loop;
        loop.addCentredArc (a.x, a.y, ra + 1.6f, ra + 1.6f, 0.0f, juce::MathConstants<float>::pi + 0.17f, juce::MathConstants<float>::twoPi - 0.17f + juce::MathConstants<float>::pi, true);
        loop.addCentredArc (b.x, b.y, rb + 1.6f, rb + 1.6f, 0.0f, 0.17f, juce::MathConstants<float>::pi - 0.17f, false);
        loop.closeSubPath();
        g.setColour (col::ink);
        g.strokePath (loop, juce::PathStrokeType (2.6f, juce::PathStrokeType::curved));
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff6f8fb), 0.0f, cy - ra - 2.0f, juce::Colour (0xff7d8796), 0.0f, cy + ra + 3.0f, false));
        g.strokePath (loop, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved));

        auto reel = [&g] (juce::Point<float> c, float rad)
        {
            const auto e = juce::Rectangle<float> (rad * 2.0f, rad * 2.0f).withCentre (c);
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff6f8fb), e.getX() + rad * 0.5f, e.getY() + rad * 0.3f,
                                                     juce::Colour (0xff343c4a), e.getRight() - rad * 0.2f, e.getBottom(), true));
            g.fillEllipse (e.reduced (1.2f));
            g.setColour (col::ink);
            g.drawEllipse (e.reduced (1.2f), 0.8f);
            g.setColour (col::background);
            g.fillEllipse (juce::Rectangle<float> (rad * 0.62f, rad * 0.62f).withCentre (c));
            g.setColour (col::ink);
            g.drawEllipse (juce::Rectangle<float> (rad * 0.62f, rad * 0.62f).withCentre (c), 0.7f);
        };
        reel (a, ra);
        reel (b, rb);
        g.setColour (accent);
        g.fillRoundedRectangle (r.getX() + 1.0f, cy + 13.0f, 29.0f, 2.2f, 1.1f);

        r.removeFromLeft (40.0f);
        g.setColour (col::ink);
        g.setFont (font (16.0f, true, 0.30f));
        g.drawText ("SPOOL", r.withTrimmedBottom (10.0f), juce::Justification::centredLeft, false);
        g.setColour (col::inkFaint);
        g.setFont (font (8.5f, false, 0.28f));
        g.drawText ("TAPE LOOP SYNTH", r.withTrimmedTop (r.getHeight() * 0.5f + 6.0f).withHeight (11.0f), juce::Justification::centredLeft, false);
    }

    // ---- category chip
    if (category.isNotEmpty())
    {
        g.setFont (font (9.5f, true, 0.12f));
        const auto text = category.toUpperCase();
        const float w = juce::jmin ((float) categoryArea.getWidth(), textWidth (g.getCurrentFont(), text) + 26.0f);
        const auto chip = categoryArea.toFloat().withWidth (w).withSizeKeepingCentre (w, 20.0f);
        g.setColour (accent.withAlpha (0.10f));
        g.fillRoundedRectangle (chip, 10.0f);
        g.setColour (accent);
        g.fillEllipse (chip.getX() + 7.0f, chip.getCentreY() - 3.0f, 6.0f, 6.0f);
        g.setColour (col::inkSoft);
        drawFitted (g, text, chip.withTrimmedLeft (17.0f).withTrimmedRight (6.0f), juce::Justification::centredLeft, 0.7f);
    }

    // ---- tempo
    {
        auto r = bpmArea.toFloat();
        g.setColour (col::ink);
        g.setFont (font (13.5f, true));
        g.drawText (juce::String (juce::jmax (0.0f, shownBpm), 1), r.withTrimmedBottom (9.0f), juce::Justification::centred, false);
        g.setColour (col::inkFaint);
        g.setFont (font (8.5f, false, 0.18f));
        g.drawText ("BPM", r.withTrimmedTop (r.getHeight() - 11.0f), juce::Justification::centred, false);
    }

    // ---- voices: one pip per voice slot
    {
        auto r = voiceArea.toFloat();
        const int n = juce::jlimit (0, kMaxVoices, shownVoices);
        auto top = r.removeFromTop (15.0f);
        g.setColour (col::inkFaint);
        g.setFont (font (8.5f, true, 0.14f));
        g.drawText ("VOICES", top, juce::Justification::centredLeft, false);
        g.setColour (col::ink);
        g.setFont (font (11.5f, true));
        g.drawText (juce::String (n) + " / " + juce::String (kMaxVoices), top, juce::Justification::centredRight, false);
        const float pw = (r.getWidth() - 15.0f * 2.0f) / 16.0f;
        for (int i = 0; i < kMaxVoices; ++i)
        {
            g.setColour (i < n ? accent : col::line);
            g.fillRoundedRectangle (r.getX() + (float) i * (pw + 2.0f), r.getY() + 3.0f, pw, 6.0f, 1.5f);
        }
    }

    // ---- meter captions
    {
        g.setColour (col::inkFaint);
        g.setFont (font (8.5f, true, 0.10f));
        const float x = (float) meterArea.getX();
        g.drawText ("OUT", juce::Rectangle<float> (x, (float) outBarL.getY(), 26.0f, 10.0f), juce::Justification::centredLeft, false);
        g.drawText ("GR", juce::Rectangle<float> (x, (float) grBar.getY() - 3.0f, 26.0f, 10.0f), juce::Justification::centredLeft, false);
    }

    g.setColour (col::line);
    g.fillRect (0.0f, (float) getHeight() - 1.0f, (float) getWidth(), 1.0f);
}

} // namespace sp::ui
