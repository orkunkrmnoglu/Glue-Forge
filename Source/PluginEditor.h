#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "ui/GlueUI.h"
#include "ui/TopStrip.h"

// Üstte kontrol şeridi (preset, A/B, undo, matched bypass, delta), altında vintage panel.
// İçerik 1140×524 doğal boyutta çizilir, en-boy oranı korunarak %60 – %150 ölçeklenir.
class GlueForgeAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit GlueForgeAudioProcessorEditor (GlueForgeAudioProcessor&);
    ~GlueForgeAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;   // her yeni dokunuş = yeni undo adımı
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    // Ölçü/ibre güncellemesi (timer'dan; test ve tanıtım videosu aracı da doğrudan çağırır)
    void updateMeters();

    static constexpr int kContentW = gfui::kPanelW;
    static constexpr int kContentH = gfui::kPanelH + gfui::kStripH;

private:
    void timerCallback() override;

    GlueForgeAudioProcessor& proc;
    juce::Component content;
    gfui::TopStrip strip;
    gfui::Panel panel;
    gfui::ServicePanel service;
    std::unique_ptr<gfui::Overlay> overlay;
    juce::TooltipWindow tooltips { this, 600 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GlueForgeAudioProcessorEditor)
};
