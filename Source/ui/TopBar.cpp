#include "TopBar.h"

namespace qs::ui
{
namespace
{
constexpr int kUserIdBase = 100000;
}

TopBar::TopBar (QuicksilverProcessor& p)
    : proc (p),
      keySel (*p.apvts.getParameter ("key"), "Key", Selector::Style::inlineLabel),
      scaleSel (*p.apvts.getParameter ("scale"), "Scale", Selector::Style::inlineLabel),
      chordSel (*p.apvts.getParameter ("chord"), "Chord", Selector::Style::inlineLabel),
      freezeToggle (*p.apvts.getParameter ("freeze"), "Freeze", Toggle::Style::pill)
{
    for (auto* c : std::initializer_list<juce::Component*> { &prevButton, &nextButton, &nameButton, &saveButton, &deleteButton,
                                                             &keySel, &scaleSel, &chordSel, &freezeToggle,
                                                             &inBar, &outBarL, &outBarR, &grBar })
        addAndMakeVisible (*c);

    nameButton.setJustification (juce::Justification::centredLeft);
    nameButton.setBold (true);
    nameButton.setTextSize (13.0f);
    freezeToggle.setAccent (col::ice);
    inBar.setColour (col::inkSoft);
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

void TopBar::refreshPreset()
{
    auto& pm = proc.presets;
    nameButton.setText (pm.getCurrentName());
    deleteButton.setEnabled (pm.getCurrentFactoryIndex() < 0 && pm.getUserPresetNames().contains (pm.getCurrentName()));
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
        items.push_back ({ cat, -1, true, false, false });
        for (int i = 0; i < pm.getNumFactory(); ++i)
            if (pm.getFactoryCategory (i) == cat)
                items.push_back ({ pm.getFactoryName (i), i, false, i == pm.getCurrentFactoryIndex(), false });
    }
    const auto user = pm.getUserPresetNames();
    items.push_back ({ "User", -1, true, false, false });
    if (user.isEmpty())
        items.push_back ({ "Saved presets appear here", -1, false, false, true });
    for (int i = 0; i < user.size(); ++i)
        items.push_back ({ user[i], kUserIdBase + i, false, pm.getCurrentFactoryIndex() < 0 && user[i] == pm.getCurrentName(), false });

    juce::Component::SafePointer<TopBar> safe (this);
    host->showList (nameButton, std::move (items), [safe, user] (int id)
    {
        if (safe == nullptr) return;
        if (id >= kUserIdBase) safe->proc.presets.loadUser (user[id - kUserIdBase]);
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
    auto r = getLocalBounds().reduced (18, 0);
    const int h = 30, y = (getHeight() - h) / 2;
    wordmarkArea = r.removeFromLeft (168);
    r.removeFromLeft (14);

    auto place = [&] (juce::Component& c, int w, int gapAfter)
    {
        c.setBounds (r.removeFromLeft (w).withY (y).withHeight (h));
        r.removeFromLeft (gapAfter);
    };
    place (prevButton, 28, 3);
    place (nameButton, 176, 3);
    place (nextButton, 28, 8);
    place (saveButton, 52, 4);
    place (deleteButton, 30, 16);
    place (keySel, 70, 5);
    place (scaleSel, 140, 5);
    place (chordSel, 108, 14);
    place (freezeToggle, 84, 12);

    meterArea = r.removeFromRight (100).withY (y - 3).withHeight (h + 6);
    bpmArea = r.withY (y).withHeight (h);

    const int labelW = 26, rowH = 9;
    const int bx = meterArea.getX() + labelW, bw = meterArea.getWidth() - labelW;
    const int top = meterArea.getY() + 3;
    inBar.setBounds (bx, top + 2, bw, 4);
    outBarL.setBounds (bx, top + rowH + 3, bw, 4);
    outBarR.setBounds (bx, top + rowH + 8, bw, 4);
    grBar.setBounds (bx, top + 2 * rowH + 9, bw, 4);
}

void TopBar::update (const FrameData& f, float dt)
{
    inBar.setLevel (LevelBar::toDisplay (f.inLevel), dt);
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
}

void TopBar::paint (juce::Graphics& g)
{
    // ---- wordmark: a bead of mercury and widely tracked capitals
    {
        auto r = wordmarkArea.toFloat();
        const auto bead = juce::Rectangle<float> (22.0f, 22.0f).withCentre ({ r.getX() + 12.0f, r.getCentreY() });
        softShadowEllipse (g, bead.reduced (1.0f), 3.0f, 0.18f, 2.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff4f6fa), bead.getX() + 5.0f, bead.getY() + 3.0f,
                                                 juce::Colour (0xff39414f), bead.getRight() - 2.0f, bead.getBottom(), true));
        g.fillEllipse (bead);
        g.setColour (juce::Colour (0xff1d222b));
        g.drawEllipse (bead.reduced (0.4f), 0.8f);
        juce::Path glint;
        glint.addCentredArc (bead.getCentreX(), bead.getCentreY(), 7.2f, 7.2f, 0.0f, -1.25f, -0.2f, true);
        g.setColour (juce::Colours::white);
        g.strokePath (glint, juce::PathStrokeType (1.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        // a satellite droplet
        const auto drop = juce::Rectangle<float> (6.0f, 6.0f).withCentre ({ bead.getRight() + 1.5f, bead.getY() + 3.0f });
        g.setGradientFill (juce::ColourGradient (juce::Colours::white, drop.getX(), drop.getY(), juce::Colour (0xff4b5563), drop.getRight(), drop.getBottom(), true));
        g.fillEllipse (drop);

        r.removeFromLeft (34.0f);
        g.setColour (col::ink);
        g.setFont (font (16.0f, true, 0.20f));
        g.drawText ("QUICKSILVER", r.withTrimmedBottom (11.0f), juce::Justification::centredLeft, false);
        g.setColour (col::inkFaint);
        g.setFont (font (8.5f, false, 0.30f));
        g.drawText ("LIQUID GRANULAR", r.withTrimmedTop (r.getHeight() * 0.5f + 7.0f).withHeight (11.0f), juce::Justification::centredLeft, false);
    }

    // ---- tempo
    {
        auto r = bpmArea.toFloat();
        g.setColour (col::ink);
        g.setFont (font (14.0f, true));
        g.drawText (juce::String (juce::jmax (0.0f, shownBpm), 1), r.withTrimmedBottom (9.0f), juce::Justification::centred, false);
        g.setColour (col::inkFaint);
        g.setFont (font (8.5f, false, 0.18f));
        g.drawText ("BPM", r.withTrimmedTop (r.getHeight() - 11.0f), juce::Justification::centred, false);
    }

    // ---- meter captions
    {
        g.setColour (col::inkFaint);
        g.setFont (font (8.5f, true, 0.10f));
        const float x = (float) meterArea.getX();
        g.drawText ("IN", juce::Rectangle<float> (x, (float) inBar.getY() - 3.0f, 24.0f, 10.0f), juce::Justification::centredLeft, false);
        g.drawText ("OUT", juce::Rectangle<float> (x, (float) outBarL.getY() - 0.5f, 24.0f, 10.0f), juce::Justification::centredLeft, false);
        g.drawText ("GR", juce::Rectangle<float> (x, (float) grBar.getY() - 3.0f, 24.0f, 10.0f), juce::Justification::centredLeft, false);
    }

    g.setColour (col::line);
    g.fillRect (0.0f, (float) getHeight() - 1.0f, (float) getWidth(), 1.0f);
}

} // namespace qs::ui
