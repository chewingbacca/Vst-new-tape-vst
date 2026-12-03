// Factory presets. Values are plain parameter values; anything not listed is at its default.
#include "Presets.h"
#include "Params.h"

namespace sp
{
namespace
{
std::vector<FactoryPreset> build()
{
    std::vector<FactoryPreset> v;
    v.push_back ({ "Init", "Utility", {} });
    return v;
}
}

const std::vector<FactoryPreset>& factoryPresets()
{
    static const std::vector<FactoryPreset> presets = build();
    return presets;
}
} // namespace sp
