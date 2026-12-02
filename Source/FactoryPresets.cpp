#include "Presets.h"

namespace qs
{
const std::vector<FactoryPreset>& factoryPresets()
{
    static const std::vector<FactoryPreset> presets = {
        { "Init", "Utility", {} },
    };
    return presets;
}
} // namespace qs
