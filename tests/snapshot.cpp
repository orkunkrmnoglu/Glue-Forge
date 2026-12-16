// Editörü ekransız oluşturup PNG görüntüsünü alır (arayüz kontrolü için).
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File out (argc > 1 ? argv[1] : "/tmp/glueforge.png");
    const float scale = argc > 2 ? (float) juce::String (argv[2]).getDoubleValue() : 1.0f;

    auto proc = std::make_unique<GlueForgeAudioProcessor>();
    proc->setPlayConfigDetails (2, 2, 44100.0, 512);
    proc->prepareToPlay (44100.0, 512);

    // ayarlar: biraz farklı konumlar (görsel kontrol)
    auto set = [&] (const char* id, float v01) { if (auto* p = proc->apvts.getParameter (id)) p->setValueNotifyingHost (v01); };
    set (ParamIDs::threshold, 0.25f);
    set (ParamIDs::makeup, 0.2f);
    const juce::String mode = argc > 3 ? argv[3] : "";
    if (mode == "off") { set (ParamIDs::opto, 0.0f); set (ParamIDs::compIn, 0.0f); set (ParamIDs::release, 1.0f); }
    if (mode == "ab")  { proc->presets.loadFactory (3); proc->selectSlot (1); proc->setMonitorMode (1); }
    if (mode == "vu")  { set (ParamIDs::meterMode, 1.0f); set (ParamIDs::stereoMode, 0.5f); set (ParamIDs::input, 0.75f); set (ParamIDs::output, 0.4f); }

    std::unique_ptr<juce::AudioProcessorEditor> ed (proc->createEditor());
    ed->setSize (juce::roundToInt (GlueForgeAudioProcessorEditor::kContentW * scale), juce::roundToInt (GlueForgeAudioProcessorEditor::kContentH * scale));
    ed->setVisible (true);

    juce::MidiBuffer midi;
    juce::AudioBuffer<float> buf (2, 512);
    for (int b = 0; b < 40; ++b)
    {
        for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i)
            buf.setSample (c, i, 0.7f * (float) std::sin (2 * juce::MathConstants<double>::pi * 120.0 * (b * 512 + i) / 44100.0));
        proc->processBlock (buf, midi);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (16);
    }

    // "save" / "setup": ilgili şerit butonuna tıkla
    if (mode == "save" || mode == "setup")
    {
        const juce::String target = mode == "save" ? "SAVE" : "SETUP";
        std::function<void (juce::Component&)> click = [&] (juce::Component& c) {
            for (auto* ch : c.getChildren())
            {
                if (auto* b = dynamic_cast<juce::Button*> (ch); b != nullptr && b->getButtonText() == target) { b->triggerClick(); return; }
                click (*ch);
            }
        };
        click (*ed);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
    }

    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
    out.deleteFile();
    juce::FileOutputStream os (out);
    juce::PNGImageFormat().writeImageToStream (img, os);
    std::printf ("yazıldı: %s (%dx%d)\n", out.getFullPathName().toRawUTF8(), img.getWidth(), img.getHeight());
    ed.reset();
    return 0;
}
