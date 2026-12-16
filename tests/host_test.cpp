// Derlenmiş GlueForge.vst3'ü gerçek bir host gibi yükleyip uçtan uca test eder.
#include <juce_audio_processors/juce_audio_processors.h>
#include <cstdio>
#include <cmath>

static int fails = 0;
#define CHECK(c, ...) do { const bool ok_ = (c); std::printf (ok_ ? "  OK   " : "  FAIL "); std::printf (__VA_ARGS__); std::printf ("\n"); if (! ok_) ++fails; } while (0)

static void setParam (juce::AudioPluginInstance& p, const juce::String& id, float normalised)
{
    for (auto* prm : p.getParameters())
        if (auto* h = dynamic_cast<juce::HostedAudioProcessorParameter*> (prm))
            if (h->getName (64).equalsIgnoreCase (id)) { h->setValueNotifyingHost (normalised); return; }
    std::printf ("  ?? parametre yok: %s\n", id.toRawUTF8());
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::String path = argc > 1 ? argv[1] : "/root/.vst3/Glue-Forge.vst3";

    juce::VST3PluginFormat fmt;
    juce::OwnedArray<juce::PluginDescription> descs;
    fmt.findAllTypesForFile (descs, path);
    CHECK (descs.size() == 1, "VST3 bulundu: %s", descs.size() ? descs[0]->name.toRawUTF8() : "-");
    if (descs.isEmpty()) return 1;

    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        std::printf ("\n── %.0f Hz ──\n", sr);
        juce::String err;
        auto inst = fmt.createInstanceFromDescription (*descs[0], sr, 4096, err);
        CHECK (inst != nullptr, "örnek oluştu %s", err.toRawUTF8());
        if (! inst) return 1;

        CHECK (inst->getParameters().size() >= 10, "%d parametre", inst->getParameters().size());
        inst->setPlayConfigDetails (2, 2, sr, 4096);
        inst->prepareToPlay (sr, 4096);
        const int lat = inst->getLatencySamples();
        CHECK (lat > 0 && lat < 200, "gecikme %d örnek (%.2f ms) hosta bildirildi", lat, lat * 1000.0 / sr);

        // 1) Frekans cevabı (COMP IN kapalı, Nickel, Mix %100): 20 Hz – 18 kHz düz olmalı
        setParam (*inst, "Comp In", 0.0f);
        setParam (*inst, "Transformer", 0.0f);
        setParam (*inst, "Mix", 1.0f);
        setParam (*inst, "Make-Up", 0.0f);
        juce::MidiBuffer midi;
        auto measure = [&] (double f) {
            const int N = (int) (sr * 0.5);
            juce::AudioBuffer<float> b (2, N);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < N; ++i)
                b.setSample (c, i, 0.1f * (float) std::sin (2 * juce::MathConstants<double>::pi * f * i / sr));
            const int sizes[] = { 512, 64, 1, 333, 4096, 2047 };   // VST3: prepare'deki en büyük boyutu aşmadan
            int pos = 0, si = 0;
            while (pos < N) { const int bs = std::min (sizes[si++ % 6], N - pos);
                juce::AudioBuffer<float> sub (b.getArrayOfWritePointers(), 2, pos, bs); inst->processBlock (sub, midi); pos += bs; }
            return 20 * std::log10 (b.getRMSLevel (0, N / 2, N / 2) / (0.1 / std::sqrt (2.0)));
        };
        double mn = 99, mx = -99;
        for (double f : { 20.0, 100.0, 1000.0, 5000.0, 10000.0, 16000.0, 18000.0 }) { const double g = measure (f); mn = std::min (mn, g); mx = std::max (mx, g); }
        CHECK (mn > -0.15 && mx < 0.15, "frekans cevabı 20 Hz–18 kHz: %.3f … %+.3f dB", mn, mx);

        // 2) Dürtü tepesi bildirilen gecikmede olmalı (DAW gecikme telafisi doğru)
        {
            inst->reset();
            juce::AudioBuffer<float> imp (2, 1024); imp.clear(); imp.setSample (0, 0, 1.0f); imp.setSample (1, 0, 1.0f);
            inst->processBlock (imp, midi);
            int peak = 0; for (int i = 1; i < 1024; ++i) if (std::abs (imp.getSample (0, i)) > std::abs (imp.getSample (0, peak))) peak = i;
            CHECK (std::abs (peak - lat) <= 1, "dürtü tepesi %d. örnekte (bildirilen %d)", peak, lat);
        }
        setParam (*inst, "Comp In", 1.0f);

        // 2) Yüksek sinyal + compresyon → kazanç azalır, NaN yok
        setParam (*inst, "Threshold", 0.0f);   // -15 panel → en düşük eşik
        setParam (*inst, "Ratio", 1.0f);       // 10:1
        bool finite = true; double inRms = 0, outRms = 0; int cnt = 0;
        for (int b = 0; b < 200; ++b)
        {
            juce::AudioBuffer<float> blk (2, 512);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i)
                blk.setSample (c, i, 0.9f * (float) std::sin (2 * juce::MathConstants<double>::pi * 220.0 * (b * 512 + i) / sr));
            const double r0 = blk.getRMSLevel (0, 0, 512);
            inst->processBlock (blk, midi);
            for (int i = 0; i < 512; ++i) if (! std::isfinite (blk.getSample (0, i))) finite = false;
            if (b > 100) { inRms += r0; outRms += blk.getRMSLevel (0, 0, 512); ++cnt; }
        }
        const double grDb = 20 * std::log10 (outRms / inRms);
        CHECK (finite && grDb < -10.0, "yüksek sinyalde çıkış %.1f dB (sıkıştırıyor), NaN yok", grDb);

        // 3) Durum kaydet/yükle
        juce::MemoryBlock state;
        inst->getStateInformation (state);
        setParam (*inst, "Ratio", 0.0f);
        inst->setStateInformation (state.getData(), (int) state.getSize());
        float ratioNorm = -1;
        for (auto* prm : inst->getParameters())
            if (auto* h = dynamic_cast<juce::HostedAudioProcessorParameter*> (prm))
                if (h->getName (64) == "Ratio") ratioNorm = h->getValue();
        CHECK (std::abs (ratioNorm - 1.0f) < 1e-3f, "durum geri yüklendi (ratio = %.2f)", ratioNorm);

        // 4) Editör açılıp kapanıyor
        std::unique_ptr<juce::AudioProcessorEditor> ed (inst->createEditorIfNeeded());
        CHECK (ed != nullptr, "editör oluştu (%dx%d)", ed ? ed->getWidth() : 0, ed ? ed->getHeight() : 0);
        ed.reset();

        inst->releaseResources();
    }

    std::printf ("\n%s – %d hata\n", fails ? "HATALAR VAR" : "HOST TESTİ GEÇTİ", fails);
    return fails ? 1 : 0;
}
