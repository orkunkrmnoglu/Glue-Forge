#include "PluginEditor.h"

GlueForgeAudioProcessorEditor::GlueForgeAudioProcessorEditor (GlueForgeAudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p), strip (p), panel (p.apvts),
      service (p.apvts, [&p] { return p.getMonitorMode(); }, [&p] (int m) { p.setMonitorMode (m); })
{
    content.setSize (kContentW, kContentH);
    strip.setBounds (0, 0, kContentW, gfui::kStripH);
    panel.setTopLeftPosition (0, gfui::kStripH);
    content.addAndMakeVisible (strip);
    content.addAndMakeVisible (panel);
    service.setTopLeftPosition (0, gfui::kStripH);
    content.addChildComponent (service);
    strip.onSetup = [this] (bool show) { service.setVisible (show); panel.setVisible (! show); };
    addAndMakeVisible (content);

    strip.showOverlay = [this] (std::unique_ptr<gfui::Overlay> o) {
        overlay = std::move (o);
        overlay->onClosed = [sp = juce::Component::SafePointer<GlueForgeAudioProcessorEditor> (this)] {
            if (sp != nullptr) sp->overlay.reset();
        };
        content.addAndMakeVisible (*overlay);
    };

    panel.addMouseListener (this, true);
    service.addMouseListener (this, true);

    const double aspect = (double) kContentW / (double) kContentH;
    setResizable (true, true);
    setResizeLimits (juce::roundToInt (kContentW * 0.7), juce::roundToInt (kContentH * 0.7),
                     juce::roundToInt (kContentW * 1.5), juce::roundToInt (kContentH * 1.5));
    if (auto* c = getConstrainer()) c->setFixedAspectRatio (aspect);
    setSize (kContentW, kContentH);

    startTimerHz (60);
}

GlueForgeAudioProcessorEditor::~GlueForgeAudioProcessorEditor()
{
    stopTimer();
    panel.removeMouseListener (this);
    service.removeMouseListener (this);
    overlay.reset();
}

void GlueForgeAudioProcessorEditor::mouseDown (const juce::MouseEvent&)
{
    proc.undoManager.beginNewTransaction();
}

void GlueForgeAudioProcessorEditor::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&)
{
    // tekerlek hareketleri birleşsin diye: yalnız son işlemden bu yana 600 ms geçtiyse yeni adım
    static juce::uint32 last = 0;
    const auto now = juce::Time::getMillisecondCounter();
    if (now - last > 600) proc.undoManager.beginNewTransaction();
    last = now;
}

void GlueForgeAudioProcessorEditor::timerCallback()
{
    updateMeters();
}

void GlueForgeAudioProcessorEditor::updateMeters()
{
    // her karede üç ölçüm de okunur (seçili olmayanlar birikmesin)
    const float gr = proc.popGainReductionDb(), in = proc.popInputDb(), out = proc.popOutputDb();
    const int mode = juce::roundToInt (proc.apvts.getRawParameterValue (ParamIDs::meterMode)->load());
    static const float cals[] = { -18.0f, -14.0f, -12.0f, -10.0f };
    const float cal = cals[juce::jlimit (0, 3, juce::roundToInt (proc.apvts.getRawParameterValue (ParamIDs::meterCal)->load()))];
    if (mode == 0) panel.meter.setGainReduction (gr);
    else           panel.meter.setLevel (mode, mode == 1 ? in : out, cal);
}

void GlueForgeAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff141413));
}

void GlueForgeAudioProcessorEditor::resized()
{
    const float s = (float) getWidth() / (float) kContentW;
    content.setBounds (0, 0, kContentW, kContentH);
    content.setTransform (juce::AffineTransform::scale (s));
}
