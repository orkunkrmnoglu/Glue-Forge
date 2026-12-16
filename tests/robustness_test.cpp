// Dayanıklılık testleri: örnek hızları, blok boyları, mono, NaN/Inf girişi, otomasyon fırtınası,
// eşzamanlı UI + ses thread'i, editör aç/kapa ve boyutlandırma, durum gidiş-dönüşü.
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cstdio>
#include <thread>

static int fails = 0;
#define CHECK(c, ...) do { const bool ok_ = (c); std::printf (ok_ ? "  OK   " : "  FAIL "); std::printf (__VA_ARGS__); std::printf ("\n"); if (! ok_) ++fails; } while (0)

static void setN (GlueForgeAudioProcessor& p, const char* id, float v01) { p.apvts.getParameter (id)->setValueNotifyingHost (v01); }

static bool allFinite (const juce::AudioBuffer<float>& b, float& peak)
{
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const float v = b.getSample (c, i);
            if (! std::isfinite (v)) return false;
            peak = std::max (peak, std::abs (v));
        }
    return true;
}

static void fill (juce::AudioBuffer<float>& b, int offset, double sr, juce::Random& r)
{
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < b.getNumSamples(); ++i)
            b.setSample (c, i, 0.6f * (float) std::sin (2 * juce::MathConstants<double>::pi * (110.0 + 40 * c) * (offset + i) / sr) + 0.2f * (r.nextFloat() - 0.5f));
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    juce::Random rnd (42);
    juce::MidiBuffer midi;
    const juce::StringArray ids { ParamIDs::threshold, ParamIDs::ratio, ParamIDs::attack, ParamIDs::release, ParamIDs::makeup,
        ParamIDs::mix, ParamIDs::transformer, ParamIDs::scHpf, ParamIDs::opto, ParamIDs::compIn, ParamIDs::input, ParamIDs::output,
        ParamIDs::stereoMode, ParamIDs::character, ParamIDs::link, ParamIDs::scTilt, ParamIDs::autoMakeup, ParamIDs::variance,
        ParamIDs::meterMode, ParamIDs::meterCal, ParamIDs::liveOS, ParamIDs::renderOS };

    std::printf ("\n[1] Örnek hızları × oversampling × blok boyları\n");
    {
        bool ok = true; int runs = 0; float peak = 0;
        for (double sr : { 22050.0, 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
            for (int os = 0; os < 4; ++os)
                for (int bs : { 1, 17, 64, 512, 2048 })
                {
                    GlueForgeAudioProcessor p; setN (p, ParamIDs::liveOS, os / 3.0f);
                    p.setPlayConfigDetails (2, 2, sr, bs); p.prepareToPlay (sr, bs);
                    juce::AudioBuffer<float> b (2, bs);
                    const int blocks = std::max (1, (int) (0.05 * sr / bs));
                    for (int k = 0; k < blocks; ++k) { fill (b, k * bs, sr, rnd); p.processBlock (b, midi); ok &= allFinite (b, peak); }
                    ++runs;
                }
        CHECK (ok && peak < 8.0f, "%d kombinasyon, çıkış sonlu, en yüksek tepe %.2f", runs, peak);
    }

    std::printf ("\n[2] Host prepare'de bildirdiğinden büyük blok (parça parça işleme)\n");
    {
        GlueForgeAudioProcessor p; p.setPlayConfigDetails (2, 2, 48000, 128); p.prepareToPlay (48000, 128);
        juce::AudioBuffer<float> b (2, 3000); fill (b, 0, 48000, rnd);
        p.processBlock (b, midi); float pk = 0;
        CHECK (allFinite (b, pk), "128 için hazırlandı, 3000 örnek işlendi (tepe %.2f)", pk);
    }

    std::printf ("\n[3] Mono (1 giriş / 1 çıkış)\n");
    {
        GlueForgeAudioProcessor p;
        juce::AudioProcessor::BusesLayout mono; mono.inputBuses.add (juce::AudioChannelSet::mono()); mono.outputBuses.add (juce::AudioChannelSet::mono());
        const bool supported = p.setBusesLayout (mono);
        p.setPlayConfigDetails (1, 1, 48000, 256); p.prepareToPlay (48000, 256);
        juce::AudioBuffer<float> b (1, 256); float pk = 0; bool ok = true;
        for (int k = 0; k < 100; ++k) { fill (b, k * 256, 48000, rnd); p.processBlock (b, midi); ok &= allFinite (b, pk); }
        CHECK (supported && ok, "mono düzen destekleniyor ve çalışıyor (tepe %.2f)", pk);
        juce::AudioProcessor::BusesLayout bad; bad.inputBuses.add (juce::AudioChannelSet::stereo()); bad.outputBuses.add (juce::AudioChannelSet::create5point1());
        CHECK (! p.checkBusesLayoutSupported (bad), "desteklenmeyen düzen (stereo → 5.1) reddediliyor");
    }

    std::printf ("\n[4] NaN / Inf girişi: plugin kilitlenmeden toparlanır\n");
    {
        GlueForgeAudioProcessor p; p.setPlayConfigDetails (2, 2, 48000, 256); p.prepareToPlay (48000, 256);
        juce::AudioBuffer<float> b (2, 256);
        fill (b, 0, 48000, rnd); b.setSample (0, 10, std::numeric_limits<float>::quiet_NaN()); b.setSample (1, 20, std::numeric_limits<float>::infinity());
        p.processBlock (b, midi);
        float pk = 0; bool okBad = allFinite (b, pk);
        bool recovered = true;
        for (int k = 0; k < 50; ++k) { fill (b, k * 256, 48000, rnd); p.processBlock (b, midi); recovered &= allFinite (b, pk); }
        CHECK (okBad, "bozuk blok susturuldu (NaN/Inf dışarı çıkmadı)");
        CHECK (recovered, "sonraki bloklarda normal çalışmaya döndü");
    }

    std::printf ("\n[5] Otomasyon fırtınası: her blokta tüm parametreler rastgele (10 s)\n");
    {
        GlueForgeAudioProcessor p; p.setPlayConfigDetails (2, 2, 48000, 128); p.prepareToPlay (48000, 128);
        juce::AudioBuffer<float> b (2, 128); float pk = 0; bool ok = true;
        for (int k = 0; k < (int) (10 * 48000 / 128); ++k)
        {
            for (const auto& id : ids) if (! ParamIDs::isSetupParam (id)) setN (p, id.toRawUTF8(), rnd.nextFloat());
            if (k % 50 == 0) p.setMonitorMode (rnd.nextInt (4));
            fill (b, k * 128, 48000, rnd); p.processBlock (b, midi); ok &= allFinite (b, pk);
        }
        CHECK (ok && pk < 12.0f, "çıkış sonlu, en yüksek tepe %.2f (input +12, make-up +15, output +12 dahil)", pk);
    }

    std::printf ("\n[6] Durum gidiş-dönüşü: tüm parametreler rastgele → kaydet → yeni örneğe yükle\n");
    {
        bool ok = true;
        for (int t = 0; t < 20; ++t)
        {
            GlueForgeAudioProcessor a;
            for (const auto& id : ids) setN (a, id.toRawUTF8(), rnd.nextFloat());
            a.setMonitorMode (rnd.nextInt (4));
            juce::MemoryBlock mb; a.getStateInformation (mb);
            GlueForgeAudioProcessor b; b.setStateInformation (mb.getData(), (int) mb.getSize());
            for (const auto& id : ids)
            {
                // anlamsal karşılaştırma (bool parametre ham 0–1 değeri tutar; anlamı açık/kapalı)
                auto* pa = a.apvts.getParameter (id); auto* pb = b.apvts.getParameter (id);
                const auto ta = pa->getText (pa->getValue(), 32), tb = pb->getText (pb->getValue(), 32);
                if (ta != tb) { ok = false; std::printf ("       fark: %s %s / %s\n", id.toRawUTF8(), ta.toRawUTF8(), tb.toRawUTF8()); }
            }
            ok &= a.getMonitorMode() == b.getMonitorMode();
        }
        CHECK (ok, "20 rastgele durumda %d parametre + izleme modu birebir geri geldi", ids.size());
        GlueForgeAudioProcessor c; const char junk[] = "bozuk veri";
        c.setStateInformation (junk, (int) sizeof (junk));
        CHECK (std::abs (c.apvts.getParameter (ParamIDs::threshold)->getValue() - c.apvts.getParameter (ParamIDs::threshold)->getDefaultValue()) < 1e-6f,
               "bozuk durum verisi yok sayıldı (çökme yok, varsayılanlar korundu)");
    }

    std::printf ("\n[7] Yeniden hazırlama: farklı hız/blokla art arda prepare + release\n");
    {
        GlueForgeAudioProcessor p; bool ok = true; float pk = 0;
        for (int k = 0; k < 12; ++k)
        {
            const double sr = (k % 3 == 0) ? 44100.0 : (k % 3 == 1 ? 96000.0 : 48000.0);
            const int bs = 32 << (k % 5);
            p.setPlayConfigDetails (2, 2, sr, bs); p.prepareToPlay (sr, bs);
            juce::AudioBuffer<float> b (2, bs);
            for (int j = 0; j < 20; ++j) { fill (b, j * bs, sr, rnd); p.processBlock (b, midi); ok &= allFinite (b, pk); }
            p.releaseResources();
        }
        CHECK (ok, "12 kez yeniden hazırlandı");
    }

    std::printf ("\n[8] Eşzamanlılık: ses thread'i çalışırken UI thread'i preset/A-B/undo/ayar değiştiriyor\n");
    {
        GlueForgeAudioProcessor p; p.setPlayConfigDetails (2, 2, 48000, 256); p.prepareToPlay (48000, 256);
        std::atomic<bool> run { true }, bad { false };
        std::thread audio ([&] {
            juce::AudioBuffer<float> b (2, 256); juce::Random r (7); juce::MidiBuffer m; int k = 0; float pk = 0;
            while (run) { fill (b, (k++) * 256, 48000, r); p.processBlock (b, m); if (! allFinite (b, pk)) bad = true; }
        });
        const auto t0 = juce::Time::getMillisecondCounter();
        int ops = 0;
        while (juce::Time::getMillisecondCounter() - t0 < 3000)
        {
            switch (ops % 6)
            {
                case 0: p.presets.loadFactory (ops % 8); break;
                case 1: p.selectSlot ((ops / 6) % 2); break;
                case 2: p.copyActiveToOther(); break;
                case 3: p.undoManager.undo(); break;
                case 4: setN (p, ParamIDs::liveOS, rnd.nextFloat()); setN (p, ParamIDs::stereoMode, rnd.nextFloat()); break;
                case 5: { juce::MemoryBlock mb; p.getStateInformation (mb); p.setStateInformation (mb.getData(), (int) mb.getSize()); } break;
            }
            ++ops;
            juce::MessageManager::getInstance()->runDispatchLoopUntil (2);
        }
        run = false; audio.join();
        CHECK (! bad, "%d UI işlemi sırasında ses kesintisiz ve sonlu", ops);
    }

    std::printf ("\n[9] Editör: 30 kez aç/kapa, en küçük ve en büyük ölçek\n");
    {
        GlueForgeAudioProcessor p; p.setPlayConfigDetails (2, 2, 48000, 256); p.prepareToPlay (48000, 256);
        bool ok = true;
        for (int k = 0; k < 30; ++k)
        {
            std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
            const float sc = (k % 3 == 0) ? 0.7f : (k % 3 == 1 ? 1.5f : 1.0f);
            ed->setSize (juce::roundToInt (GlueForgeAudioProcessorEditor::kContentW * sc), juce::roundToInt (GlueForgeAudioProcessorEditor::kContentH * sc));
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            ok &= img.isValid() && img.getWidth() == ed->getWidth();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
        }
        CHECK (ok, "editör sorunsuz açıldı/kapandı, ölçekler doğru");
    }

    std::printf ("\n%s – %d hata\n", fails ? "HATALAR VAR" : "DAYANIKLILIK TESTLERİ GEÇTİ", fails);
    return fails ? 1 : 0;
}
