// The tabbed detail area: GRAINS (per stream), MERCURY, CHROME, SPACE.
#pragma once
#include "Controls.h"
#include "Dish.h"

namespace qs::ui
{
class DetailArea final : public juce::Component
{
public:
    enum Tab { grains = 0, mercury, chrome, space, numTabs };

    explicit DetailArea (QuicksilverProcessor&);
    ~DetailArea() override;

    void setTab (int);
    int getTab() const noexcept { return tab; }
    void setStream (int);
    int getStream() const noexcept { return stream; }

    /// Feeds meters and the small live drawings. Call once per animation frame.
    void update (const FrameData&, float dt);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class Section;
    class StreamTab;
    class TabButton;
    class VizCell;
    struct CellDef;
    struct SectionDef;

    void rebuild();
    void layoutSections();
    static std::vector<SectionDef> definitions (int tab);

    QuicksilverProcessor& proc;
    int tab = grains, stream = 0;
    juce::OwnedArray<TabButton> tabButtons;
    juce::OwnedArray<StreamTab> streamTabs;
    juce::OwnedArray<Section> sections;
    std::vector<VizCell*> vizCells;
    juce::Rectangle<int> content;
};

} // namespace qs::ui
