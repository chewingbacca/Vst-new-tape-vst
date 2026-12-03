// The tabbed detail area: SOUND, LIQUID, PATTERN, SPACE, with the hint line in the tab strip.
#pragma once
#include "Controls.h"
#include "StepEditors.h"

namespace am::ui
{
class DetailArea final : public juce::Component,
                         public AccentClient
{
public:
    enum Tab { sound = 0, liquid, pattern, space, numTabs };

    explicit DetailArea (AmalgamProcessor&);
    ~DetailArea() override;

    void setTab (int);
    int getTab() const noexcept { return tab; }
    void setAccent (juce::Colour) override;
    void setHint (const juce::String& name, const juce::String& value);
    /// Feeds the step lanes and the small live drawings. Call once per animation frame.
    void update (const FrameData&, float dt);
    /// Opens the type list of one glitch cell (for screenshots).
    void openGlitchList (int step);
    /// Ids of the parameters edited by the step lanes (they are not ParamControls).
    juce::StringArray getLaneParameterIds() const;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class Section;
    class TabButton;
    class VizCell;
    class DualRate;
    class ModMatrix;
    class PatternPanel;
    class Page;
    struct CellDef;
    struct SectionDef;

    void buildPages();
    static std::vector<SectionDef> definitions (int tab);

    AmalgamProcessor& proc;
    int tab = sound;
    juce::Colour accent { col::cobalt };
    juce::OwnedArray<TabButton> tabButtons;
    juce::OwnedArray<Page> pages;
    std::vector<VizCell*> vizCells;
    PatternPanel* patternPanel = nullptr;
    juce::Rectangle<int> content, hintArea;
    juce::String hintName, hintValue;
};

} // namespace am::ui
