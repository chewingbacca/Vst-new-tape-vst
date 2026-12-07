#include "Presets.h"
#include "Params.h"

namespace wf
{
PresetManager::PresetManager (juce::AudioProcessorValueTreeState& s) : state (s) {}

int PresetManager::getNumFactory() const { return (int) factoryPresets().size(); }
juce::String PresetManager::getFactoryName (int i) const { return factoryPresets()[(size_t) juce::jlimit (0, getNumFactory() - 1, i)].name; }
juce::String PresetManager::getFactoryCategory (int i) const { return factoryPresets()[(size_t) juce::jlimit (0, getNumFactory() - 1, i)].category; }

void PresetManager::applyValues (const std::vector<std::pair<juce::String, float>>& values)
{
    for (auto& info : allParams())
    {
        auto* p = state.getParameter (info.id);
        if (p == nullptr || info.id == juce::String ("hold")) continue;   // a preset is a sound, not a transport: Hold stays as it is
        float target = info.def;
        for (auto& kv : values)
            if (kv.first == info.id) { target = kv.second; break; }
        const float norm = p->convertTo0to1 (target);
        if (std::abs (p->getValue() - norm) > 1.0e-7f)
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (norm);
            p->endChangeGesture();
        }
    }
}

void PresetManager::loadFactory (int index)
{
    if (index < 0 || index >= getNumFactory()) return;
    const auto& pr = factoryPresets()[(size_t) index];
#if JUCE_DEBUG
    for (auto& kv : pr.values) jassert (findParam (kv.first) != nullptr);
#endif
    applyValues (pr.values);
    setCurrentName (pr.name, index);
}

void PresetManager::setCurrentName (const juce::String& n, int factoryIndex)
{
    currentName = n;
    currentFactory = factoryIndex;
    sendChangeMessage();
}

juce::File PresetManager::getUserDirectory()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
        .getChildFile ("Meniscus Audio").getChildFile ("Weft").getChildFile ("Presets");
}

juce::StringArray PresetManager::getUserPresetNames() const
{
    juce::StringArray names;
    for (auto& f : getUserDirectory().findChildFiles (juce::File::findFiles, false, "*.weft"))
        names.add (f.getFileNameWithoutExtension());
    names.sortNatural();
    return names;
}

bool PresetManager::saveUser (const juce::String& name)
{
    const auto safe = juce::File::createLegalFileName (name.trim());
    if (safe.isEmpty()) return false;
    const auto dir = getUserDirectory();
    if (! dir.isDirectory() && ! dir.createDirectory().wasOk()) return false;
    juce::XmlElement xml ("WeftPreset");
    xml.setAttribute ("name", safe);
    xml.setAttribute ("version", 1);
    for (auto& info : allParams())
        if (auto* p = state.getParameter (info.id))
        {
            auto* e = xml.createNewChildElement ("p");
            e->setAttribute ("id", info.id);
            e->setAttribute ("v", (double) p->convertFrom0to1 (p->getValue()));
        }
    if (! xml.writeTo (dir.getChildFile (safe + ".weft"))) return false;
    setCurrentName (safe, -1);
    return true;
}

bool PresetManager::loadUser (const juce::String& name)
{
    const auto file = getUserDirectory().getChildFile (name + ".weft");
    const auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr || ! xml->hasTagName ("WeftPreset")) return false;
    std::vector<std::pair<juce::String, float>> values;
    for (auto* e : xml->getChildWithTagNameIterator ("p"))
        values.emplace_back (e->getStringAttribute ("id"), (float) e->getDoubleAttribute ("v"));
    applyValues (values);
    setCurrentName (name, -1);
    return true;
}

bool PresetManager::deleteUser (const juce::String& name)
{
    return getUserDirectory().getChildFile (name + ".weft").deleteFile();
}

void PresetManager::step (int delta)
{
    const auto user = getUserPresetNames();
    const int total = getNumFactory() + user.size();
    if (total == 0) return;
    int cur = currentFactory;
    if (cur < 0)
    {
        const int u = user.indexOf (currentName);
        cur = u >= 0 ? getNumFactory() + u : (delta > 0 ? -1 : 0);
    }
    cur = ((cur + delta) % total + total) % total;
    if (cur < getNumFactory()) loadFactory (cur);
    else loadUser (user[cur - getNumFactory()]);
}

} // namespace wf
