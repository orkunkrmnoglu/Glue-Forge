// CPU ölçümü: tam plugin yolu (oversampling dahil), 48 kHz stereo, 512 örneklik bloklar.
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include <chrono>
#include <cstdio>

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    const double sr = 48000.0; const int bs = 512; const double seconds = 20.0;
    const char* names[] = { "Off", "2x", "4x", "8x" };
    for (int os = 0; os < 4; ++os)
    {
        GlueForgeAudioProcessor p;
        auto set = [&] (const char* id, float v) { auto* rp = p.apvts.getParameter (id); rp->setValueNotifyingHost (rp->convertTo0to1 (v)); };
        set (ParamIDs::liveOS, (float) os); set (ParamIDs::renderOS, 0); set (ParamIDs::transformer, 2);
        set (ParamIDs::threshold, -10.0f);
        p.setPlayConfigDetails (2, 2, sr, bs); p.prepareToPlay (sr, bs);
        juce::AudioBuffer<float> b (2, bs); juce::MidiBuffer m; juce::Random rnd (1);
        const int blocks = (int) (seconds * sr / bs);
        double busy = 0;
        for (int k = 0; k < blocks; ++k)
        {
            for (int c = 0; c < 2; ++c) for (int i = 0; i < bs; ++i)
                b.setSample (c, i, 0.5f * (float) std::sin (0.031 * (k * bs + i)) + 0.1f * (rnd.nextFloat() - 0.5f));
            const auto t0 = std::chrono::steady_clock::now();
            p.processBlock (b, m);
            busy += std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        }
        std::printf ("canlı %-3s : %6.2f %% (tek çekirdek, gerçek zamana oranla)\n", names[os], busy / seconds * 100.0);
    }
    return 0;
}
