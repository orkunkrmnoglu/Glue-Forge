#include "PresetManager.h"
#include "PluginProcessor.h"
#include <map>

using namespace juce;

const String PresetManager::extension { ".gfpreset" };

// Eşik değerleri panel ölçeğinde (0 = -10 dBFS RMS). Kayıt seviyesine göre eşik ince ayar gerektirir.
static const PresetManager::Factory kFactory[] = {
    //  ad                         eşik  oran atk  rel   mkup  mix   trafo hpf  opto   compIn
    { "Default",                   -5.0f, 1,  4,   4,   0.0f, 100, 1,    1,   true,  true },
    { "Gentle Mastering Glue",     -6.0f, 0,  5,   4,   1.0f, 100, 0,    2,   true,  true },
    { "Classic G-Bus Glue",        -7.0f, 1,  4,   4,   1.5f, 100, 1,    1,   false, true },
    { "Shadow Warmth",             -6.0f, 1,  5,   5,   1.5f, 100, 1,    2,   true,  true },
    { "Transparent Control",       -6.0f, 0,  4,   4,   0.5f, 100, 0,    3,   false, true },
    { "Loud Master Glue",         -10.0f, 2,  5,   4,   3.5f, 100, 2,    2,   true,  true },
    { "Steel Density (Parallel)",  -9.0f, 2,  4,   1,   3.0f,  60, 2,    2,   true,  true },
    { "Parallel Punch",           -13.0f, 3,  3,   0,   6.0f,  35, 1,    3,   false, true },
};
static constexpr int kNumFactory = (int) (sizeof (kFactory) / sizeof (kFactory[0]));

PresetManager::PresetManager (AudioProcessorValueTreeState& s, UndoManager& u)
    : apvts (s), undo (u), dir (defaultDirectory())
{
    if (auto env = SystemStats::getEnvironmentVariable ("GLUEFORGE_PRESET_DIR", {}); env.isNotEmpty())
        dir = File (env);
}

File PresetManager::defaultDirectory()
{
   #if JUCE_MAC
    return File::getSpecialLocation (File::userHomeDirectory).getChildFile ("Library/Audio/Presets/Beatolog/Glue-Forge");
   #else
    return File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("Beatolog/Glue-Forge/Presets");
   #endif
}

StringArray PresetManager::getFactoryNames() const
{
    StringArray s;
    for (const auto& f : kFactory) s.add (f.name);
    return s;
}

StringArray PresetManager::getUserNames() const
{
    StringArray s;
    for (const auto& f : dir.findChildFiles (File::findFiles, false, "*" + extension))
        s.add (f.getFileNameWithoutExtension());
    s.sortNatural();
    return s;
}

File PresetManager::fileFor (const String& name) const
{
    return dir.getChildFile (File::createLegalFileName (name.trim()) + extension);
}

void PresetManager::applyValues (const std::function<float (const String&, float)>& getValue, const String& name)
{
    undo.beginNewTransaction ("Preset: " + name);
    for (auto* p : apvts.processor.getParameters())
        if (auto* rp = dynamic_cast<RangedAudioParameter*> (p); rp != nullptr && ! ParamIDs::isSetupParam (rp->getParameterID()))
        {
            const float current = rp->convertFrom0to1 (rp->getValue());
            const float v = getValue (rp->getParameterID(), current);
            rp->beginChangeGesture();
            rp->setValueNotifyingHost (rp->convertTo0to1 (v));
            rp->endChangeGesture();
        }
    undo.beginNewTransaction();
}

bool PresetManager::loadFactory (int index)
{
    if (! isPositiveAndBelow (index, kNumFactory)) return false;
    const auto& f = kFactory[index];
    applyValues ([&f] (const String& id, float cur) -> float {
        if (id == ParamIDs::threshold)   return f.threshold;
        if (id == ParamIDs::ratio)       return (float) f.ratio;
        if (id == ParamIDs::attack)      return (float) f.attack;
        if (id == ParamIDs::release)     return (float) f.release;
        if (id == ParamIDs::makeup)      return f.makeup;
        if (id == ParamIDs::mix)         return f.mix;
        if (id == ParamIDs::transformer) return (float) f.transformer;
        if (id == ParamIDs::scHpf)       return (float) f.hpf;
        if (id == ParamIDs::opto)        return f.opto ? 1.0f : 0.0f;
        if (id == ParamIDs::compIn)      return f.compIn ? 1.0f : 0.0f;
        // Faz 4 parametreleri: fabrika presetlerinde nötr başlangıç
        if (id == ParamIDs::input || id == ParamIDs::output || id == ParamIDs::scTilt) return 0.0f;
        if (id == ParamIDs::stereoMode)  return 0.0f;
        if (id == ParamIDs::character)   return 18.0f;
        if (id == ParamIDs::link)        return 100.0f;
        if (id == ParamIDs::autoMakeup)  return 0.0f;
        return cur;   // analog kanal farkı kullanıcının tercihi olarak kalır
    }, f.name);
    currentName = f.name;
    currentIsUser = false;
    return true;
}

bool PresetManager::loadUser (const String& name)
{
    auto xml = parseXML (fileFor (name));
    if (xml == nullptr || ! xml->hasTagName ("GlueForgePreset")) return false;

    std::map<String, float> values;
    for (auto* e : xml->getChildWithTagNameIterator ("PARAM"))
        values[e->getStringAttribute ("id")] = (float) e->getDoubleAttribute ("value");

    applyValues ([&values] (const String& id, float cur) {
        auto it = values.find (id);
        return it != values.end() ? it->second : cur;   // eski sürüm presetinde olmayan parametre korunur
    }, name);
    currentName = name;
    currentIsUser = true;
    return true;
}

bool PresetManager::saveUser (const String& rawName)
{
    const auto name = rawName.trim();
    if (name.isEmpty()) return false;
    if (! dir.createDirectory()) return false;

    XmlElement root ("GlueForgePreset");
    root.setAttribute ("name", name);
    root.setAttribute ("version", 1);
    for (auto* p : apvts.processor.getParameters())
        if (auto* rp = dynamic_cast<RangedAudioParameter*> (p); rp != nullptr && ! ParamIDs::isSetupParam (rp->getParameterID()))
        {
            auto* e = root.createNewChildElement ("PARAM");
            e->setAttribute ("id", rp->getParameterID());
            e->setAttribute ("value", rp->convertFrom0to1 (rp->getValue()));
        }
    if (! root.writeTo (fileFor (name))) return false;
    currentName = name;
    currentIsUser = true;
    return true;
}

bool PresetManager::deleteUser (const String& name)
{
    auto f = fileFor (name);
    if (! f.existsAsFile()) return false;
    const bool ok = f.moveToTrash() || f.deleteFile();
    if (ok && currentIsUser && currentName == name) { currentName = "Default"; currentIsUser = false; }
    return ok;
}

int PresetManager::getNumPresets() const { return kNumFactory + getUserNames().size(); }

bool PresetManager::loadByIndex (int i)
{
    if (i < kNumFactory) return loadFactory (i);
    const auto users = getUserNames();
    return isPositiveAndBelow (i - kNumFactory, users.size()) && loadUser (users[i - kNumFactory]);
}

int PresetManager::getCurrentIndex() const
{
    if (! currentIsUser)
    {
        const auto f = getFactoryNames();
        return f.indexOf (currentName);
    }
    const int u = getUserNames().indexOf (currentName);
    return u < 0 ? -1 : kNumFactory + u;
}

void PresetManager::step (int delta)
{
    const int n = getNumPresets();
    if (n == 0) return;
    int i = getCurrentIndex();
    i = (i < 0) ? 0 : ((i + delta) % n + n) % n;
    loadByIndex (i);
}
