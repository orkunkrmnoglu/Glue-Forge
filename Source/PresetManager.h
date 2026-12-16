#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

// Fabrika + kullanıcı presetleri.
// Kullanıcı presetleri: macOS'ta ~/Library/Audio/Presets/Beatolog/Glue-Forge/*.gfpreset
// (diğer sistemlerde uygulama verisi klasörü). Dosyalar düz XML'dir, elle de paylaşılabilir.
class PresetManager
{
public:
    struct Factory
    {
        const char* name;
        float threshold; int ratio, attack, release; float makeup, mix; int transformer, hpf; bool opto, compIn;
    };

    PresetManager (juce::AudioProcessorValueTreeState&, juce::UndoManager&);

    static juce::File defaultDirectory();
    void setDirectory (const juce::File& d) { dir = d; }
    juce::File getDirectory() const { return dir; }

    juce::StringArray getFactoryNames() const;
    juce::StringArray getUserNames() const;          // klasörü her çağrıda tarar, alfabetik

    bool loadFactory (int index);
    bool loadUser (const juce::String& name);
    bool saveUser (const juce::String& name);        // aynı adda varsa üzerine yazar
    bool deleteUser (const juce::String& name);

    // Fabrika + kullanıcı tek liste: ◀ ▶ gezinme
    int  getNumPresets() const;
    bool loadByIndex (int globalIndex);
    int  getCurrentIndex() const;                    // bulunamazsa -1
    void step (int delta);

    juce::String getCurrentName() const { return currentName; }
    void setCurrentName (const juce::String& n) { currentName = n; }
    bool isCurrentUser() const { return currentIsUser; }
    void setCurrentIsUser (bool u) { currentIsUser = u; }

    static const juce::String extension;

private:
    void applyValues (const std::function<float (const juce::String& id, float current)>& getValue, const juce::String& name);
    juce::File fileFor (const juce::String& name) const;

    juce::AudioProcessorValueTreeState& apvts;
    juce::UndoManager& undo;
    juce::File dir;
    juce::String currentName { "Default" };
    bool currentIsUser = false;
};
