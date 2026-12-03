// The tabbed detail area: SIGNAL, TAPE, MOTION, SPLICE, SPACE, with the hint line in the tab strip.
#pragma once
#include "Controls.h"
#include "SpliceLane.h"

namespace sp::ui
{
class DetailArea final : public juce::Component,
                         public AccentClient
{
public:
    enum Tab { signal = 0, tape, motion, splice, space, numTabs };

    explicit DetailArea (SpoolProcessor&);
    ~DetailArea() override;

    void setTab (int);
    int getTab() const noexcept { return tab; }
    void setAccent (juce::Colour) override;
    void setHint (const juce::String& name, const juce::String& value);
    /// Feeds the step lanes and the small live drawings. Call once per animation frame.
    void update (const FrameData&, float dt);
    /// Opens the type list of one splice cell (for screenshots).
    void openSpliceList (int step);
    /// Ids of the parameters edited by the step lanes (they are not ParamControls).
    juce::StringArray getLaneParameterIds() const;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class Section;
    class TabButton;
    class VizCell;
    class DualRate;
    class SplicePanel;
    class Page;
    struct CellDef;
    struct SectionDef;

    void buildPages();
    static std::vector<SectionDef> definitions (int tab);

    SpoolProcessor& proc;
    int tab = signal;
    juce::Colour accent { col::copper };
    juce::OwnedArray<TabButton> tabButtons;
    juce::OwnedArray<Page> pages;
    std::vector<VizCell*> vizCells;
    SplicePanel* splicePanel = nullptr;
    juce::Rectangle<int> content, hintArea;
    juce::String hintName, hintValue;
};

} // namespace sp::ui
