// Faz 3 işlemci testleri: presetler, A/B, undo/redo, durum, 2x/4x gecikme eşitliği, izleme modları.
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include <cstdio>
#include <array>

static int fails = 0;
#define CHECK(c, ...) do { const bool ok_ = (c); std::printf (ok_ ? "  OK   " : "  FAIL "); std::printf (__VA_ARGS__); std::printf ("\n"); if (! ok_) ++fails; } while (0)

static float get (GlueForgeAudioProcessor& p, const char* id)
{
    auto* rp = p.apvts.getParameter (id); return rp->convertFrom0to1 (rp->getValue());
}
static void set (GlueForgeAudioProcessor& p, const char* id, float v)
{
    auto* rp = p.apvts.getParameter (id);
    rp->beginChangeGesture(); rp->setValueNotifyingHost (rp->convertTo0to1 (v)); rp->endChangeGesture();
}
static void pump (int ms = 120) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

static double rmsOf (const juce::AudioBuffer<float>& b, int from) { return b.getRMSLevel (0, from, b.getNumSamples() - from); }

// sinüs işle (blok blok), çıkışı döndür
static juce::AudioBuffer<float> run (GlueForgeAudioProcessor& p, double sr, double f, float amp, double sec, int bs = 512)
{
    const int N = (int) (sec * sr);
    juce::AudioBuffer<float> b (2, N);
    for (int c = 0; c < 2; ++c) for (int i = 0; i < N; ++i)
        b.setSample (c, i, amp * (float) std::sin (2 * juce::MathConstants<double>::pi * f * i / sr));
    juce::MidiBuffer m;
    for (int pos = 0; pos < N; pos += bs)
    {
        juce::AudioBuffer<float> sub (b.getArrayOfWritePointers(), 2, pos, std::min (bs, N - pos));
        p.processBlock (sub, m);
    }
    return b;
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    const auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("gf_presets_test");
    tmp.deleteRecursively();

    std::printf ("\n[1] Fabrika presetleri\n");
    {
        GlueForgeAudioProcessor p;
        const auto names = p.presets.getFactoryNames();
        bool allOk = true;
        for (int i = 0; i < names.size(); ++i)
        {
            p.presets.loadFactory (i);
            allOk &= p.presets.getCurrentName() == names[i];
        }
        p.presets.loadFactory (7); // Parallel Punch
        CHECK (allOk && std::abs (get (p, ParamIDs::mix) - 35.0f) < 0.6f && (int) get (p, ParamIDs::ratio) == 3
               && std::abs (get (p, ParamIDs::threshold) + 13.0f) < 0.06f,
               "%d preset yüklendi; 'Parallel Punch' mix %.0f, ratio idx %d, eşik %.1f", names.size(),
               get (p, ParamIDs::mix), (int) get (p, ParamIDs::ratio), get (p, ParamIDs::threshold));
    }

    std::printf ("\n[2] Kullanıcı presetleri: kaydet / listele / yükle / sil\n");
    {
        GlueForgeAudioProcessor p; p.presets.setDirectory (tmp);
        set (p, ParamIDs::threshold, 7.5f); set (p, ParamIDs::transformer, 2); set (p, ParamIDs::opto, 0);
        CHECK (p.presets.saveUser ("Benim Master/1"), "kaydedildi (geçersiz karakterli ad güvenli dosya adına çevrildi)");
        CHECK (p.presets.getUserNames().size() == 1, "listede %d kullanıcı preseti: %s", p.presets.getUserNames().size(),
               p.presets.getUserNames().joinIntoString (",").toRawUTF8());
        p.presets.loadFactory (0);
        const auto nm = p.presets.getUserNames()[0];
        CHECK (p.presets.loadUser (nm) && std::abs (get (p, ParamIDs::threshold) - 7.5f) < 0.06f
               && (int) get (p, ParamIDs::transformer) == 2 && get (p, ParamIDs::opto) < 0.5f,
               "geri yüklendi: eşik %.1f, trafo %d, opto %d", get (p, ParamIDs::threshold), (int) get (p, ParamIDs::transformer), (int) get (p, ParamIDs::opto));
        const int n = p.presets.getNumPresets();
        p.presets.loadFactory (0); p.presets.step (-1);
        CHECK (p.presets.getCurrentIndex() == n - 1 && p.presets.isCurrentUser(), "◀ başa sararak son (kullanıcı) presete geçti");
        p.presets.step (1);
        CHECK (p.presets.getCurrentIndex() == 0, "▶ tekrar ilk presete döndü");
        CHECK (p.presets.deleteUser (nm) && p.presets.getUserNames().isEmpty(), "silindi");
    }

    std::printf ("\n[3] Undo / Redo\n");
    {
        GlueForgeAudioProcessor p;
        p.undoManager.beginNewTransaction();
        set (p, ParamIDs::threshold, -12.0f); pump();
        p.undoManager.beginNewTransaction();
        set (p, ParamIDs::threshold, 4.0f); pump();
        p.undoManager.undo(); pump();
        const float a = get (p, ParamIDs::threshold);
        p.undoManager.redo(); pump();
        const float b = get (p, ParamIDs::threshold);
        CHECK (std::abs (a + 12.0f) < 0.06f && std::abs (b - 4.0f) < 0.06f, "undo → %.1f, redo → %.1f", a, b);
        p.undoManager.beginNewTransaction();
        p.presets.loadFactory (5); pump();
        p.undoManager.undo(); pump();
        CHECK (std::abs (get (p, ParamIDs::threshold) - 4.0f) < 0.06f, "preset yükleme tek adımda geri alındı (eşik %.1f)", get (p, ParamIDs::threshold));
    }

    std::printf ("\n[4] A/B karşılaştırma\n");
    {
        GlueForgeAudioProcessor p;
        set (p, ParamIDs::threshold, -10.0f);
        p.selectSlot (1);                           // B = A'nın kopyası
        const float bStart = get (p, ParamIDs::threshold);
        set (p, ParamIDs::threshold, 5.0f);
        p.selectSlot (0); const float aVal = get (p, ParamIDs::threshold);
        p.selectSlot (1); const float bVal = get (p, ParamIDs::threshold);
        CHECK (std::abs (bStart + 10.0f) < 0.06f && std::abs (aVal + 10.0f) < 0.06f && std::abs (bVal - 5.0f) < 0.06f,
               "B başlangıç %.1f · A %.1f · B %.1f", bStart, aVal, bVal);
        p.copyActiveToOther();                      // B → A
        p.selectSlot (0);
        CHECK (std::abs (get (p, ParamIDs::threshold) - 5.0f) < 0.06f, "B → A kopyalandı (A eşik %.1f)", get (p, ParamIDs::threshold));
    }

    std::printf ("\n[5] Oturum durumu: parametreler + A/B + izleme + preset adı\n");
    {
        GlueForgeAudioProcessor p;
        p.presets.loadFactory (3);
        set (p, ParamIDs::makeup, 4.0f);
        p.selectSlot (1); set (p, ParamIDs::makeup, 9.0f);
        p.setMonitorMode (2);
        juce::MemoryBlock mb; p.getStateInformation (mb);

        GlueForgeAudioProcessor q;
        q.setStateInformation (mb.getData(), (int) mb.getSize());
        const bool ok1 = q.getActiveSlot() == 1 && std::abs (get (q, ParamIDs::makeup) - 9.0f) < 0.06f && q.getMonitorMode() == 2
                         && q.presets.getCurrentName() == "Shadow Warmth";
        q.selectSlot (0);
        CHECK (ok1 && std::abs (get (q, ParamIDs::makeup) - 4.0f) < 0.06f,
               "geri yüklendi: etkin B (make-up 9), A make-up %.1f, izleme %d, preset '%s'",
               get (q, ParamIDs::makeup), q.getMonitorMode(), q.presets.getCurrentName().toRawUTF8());

        // Faz 1-2 formatındaki eski oturum da açılmalı
        GlueForgeAudioProcessor old; set (old, ParamIDs::ratio, 3);
        juce::MemoryBlock ob;
        if (auto x = old.apvts.copyState().createXml()) juce::AudioProcessor::copyXmlToBinary (*x, ob);
        GlueForgeAudioProcessor r; r.setStateInformation (ob.getData(), (int) ob.getSize());
        CHECK ((int) get (r, ParamIDs::ratio) == 3, "eski sürüm oturumu açıldı");
    }

    std::printf ("\n[6] 2x (canlı) / 4x (render): aynı gecikme, düz cevap, doğru hizalama\n");
    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        int lat[2] = { 0, 0 }, peak[2] = { 0, 0 }; double mn = 99, mx = -99;
        for (int off = 0; off < 2; ++off)
        {
            GlueForgeAudioProcessor p;
            set (p, ParamIDs::compIn, 0); set (p, ParamIDs::transformer, 0);
            p.setNonRealtime (off == 1);
            p.setPlayConfigDetails (2, 2, sr, 512);
            p.prepareToPlay (sr, 512);
            lat[off] = p.getLatencySamples();
            CHECK (p.isUsing4x() == (off == 1), "%.0f Hz %s modu", sr, off ? "render 4x" : "canlı 2x");
            juce::AudioBuffer<float> imp (2, 512); imp.clear(); imp.setSample (0, 0, 1); imp.setSample (1, 0, 1);
            juce::MidiBuffer m; p.processBlock (imp, m);
            for (int i = 1; i < 512; ++i) if (std::abs (imp.getSample (0, i)) > std::abs (imp.getSample (0, peak[off]))) peak[off] = i;
            for (double f : { 30.0, 1000.0, 10000.0, 18000.0 })
            {
                auto b = run (p, sr, f, 0.1f, 0.3);
                const double g = 20 * std::log10 (rmsOf (b, b.getNumSamples() / 2) / (0.1 / std::sqrt (2.0)));
                mn = std::min (mn, g); mx = std::max (mx, g);
            }
        }
        CHECK (lat[0] == lat[1] && std::abs (peak[0] - lat[0]) <= 1 && std::abs (peak[1] - lat[1]) <= 1 && mn > -0.15 && mx < 0.15,
               "%.0f Hz: gecikme 2x %d / 4x %d, dürtü tepesi %d / %d, cevap %.3f … %+.3f dB", sr, lat[0], lat[1], peak[0], peak[1], mn, mx);
    }

    std::printf ("\n[7] prepare çağrılmadan render moduna geçiş\n");
    {
        GlueForgeAudioProcessor p;
        p.setPlayConfigDetails (2, 2, 48000, 512); p.prepareToPlay (48000, 512);
        run (p, 48000, 440, 0.5f, 0.2);
        p.setNonRealtime (true);
        auto b = run (p, 48000, 440, 0.5f, 0.3);
        bool finite = true; for (int i = 0; i < b.getNumSamples(); ++i) finite &= std::isfinite (b.getSample (0, i));
        CHECK (p.isUsing4x() && finite, "4x'e geçti, çıkış sonlu");
        p.setNonRealtime (false);
        run (p, 48000, 440, 0.5f, 0.1);
        CHECK (! p.isUsing4x(), "canlıya geri döndü (2x)");
    }

    std::printf ("\n[8] Level-matched bypass ve delta (tam plugin yolu)\n");
    {
        GlueForgeAudioProcessor p;
        set (p, ParamIDs::makeup, 6.0f); set (p, ParamIDs::threshold, -12.0f);
        p.setPlayConfigDetails (2, 2, 48000, 512); p.prepareToPlay (48000, 512);
        auto a = run (p, 48000, 1000, 0.5f, 6.0);
        const double procR = rmsOf (a, a.getNumSamples() - 48000);
        p.setMonitorMode (1);
        auto b = run (p, 48000, 1000, 0.5f, 2.0);
        const double bypR = rmsOf (b, b.getNumSamples() - 48000);
        CHECK (std::abs (20 * std::log10 (bypR / procR)) < 0.3, "bypass − işlenmiş: %+.2f dB (eşleştirme %+.2f dB)",
               20 * std::log10 (bypR / procR), p.matchGainDb());
        p.setMonitorMode (2);
        auto d = run (p, 48000, 1000, 0.5f, 1.0);
        const double dR = rmsOf (d, d.getNumSamples() / 2);
        CHECK (dR > 0.01, "sıkıştırırken delta duyulur: %.1f dB (girişe göre)", 20 * std::log10 (dR / (0.5 / std::sqrt (2.0))));
        set (p, ParamIDs::compIn, 0); set (p, ParamIDs::transformer, 0);
        auto z = run (p, 48000, 1000, 0.1f, 1.0);
        const double zR = rmsOf (z, z.getNumSamples() / 2);
        CHECK (20 * std::log10 (zR / (0.1 / std::sqrt (2.0)) + 1e-12) < -60.0,
               "COMP IN kapalı + Nickel: delta neredeyse sessiz (%.1f dB) – make-up deltaya karışmıyor", 20 * std::log10 (zR / (0.1 / std::sqrt (2.0)) + 1e-12));
    }


    std::printf ("\n[9] Oversampling seçimi: canlı Off/2x/4x/8x, render Aynı/4x/8x\n");
    {
        struct Case { int live, render; bool offline; int expectF; };
        const Case cases[] = { { 0, 2, false, 1 }, { 0, 2, true, 8 }, { 3, 0, false, 8 }, { 3, 0, true, 8 }, { 2, 1, true, 4 }, { 1, 0, true, 2 } };
        for (const auto& cs : cases)
        {
            GlueForgeAudioProcessor p;
            set (p, ParamIDs::compIn, 0); set (p, ParamIDs::transformer, 0);
            set (p, ParamIDs::liveOS, (float) cs.live); set (p, ParamIDs::renderOS, (float) cs.render);
            p.setNonRealtime (cs.offline);
            p.setPlayConfigDetails (2, 2, 48000, 512); p.prepareToPlay (48000, 512);
            const int lat = p.getLatencySamples();
            juce::AudioBuffer<float> imp (2, 1024); imp.clear(); imp.setSample (0, 0, 1); imp.setSample (1, 0, 1);
            juce::MidiBuffer m; p.processBlock (imp, m);
            int peak = 0; for (int i = 1; i < 1024; ++i) if (std::abs (imp.getSample (0, i)) > std::abs (imp.getSample (0, peak))) peak = i;
            double mn = 99, mx = -99;
            for (double f : { 50.0, 1000.0, 12000.0 })
            {
                auto b = run (p, 48000, f, 0.1f, 0.3);
                const double g = 20 * std::log10 (rmsOf (b, b.getNumSamples() / 2) / (0.1 / std::sqrt (2.0)));
                mn = std::min (mn, g); mx = std::max (mx, g);
            }
            CHECK (p.getCurrentOversampling() == cs.expectF && std::abs (peak - lat) <= 1 && mn > -0.2 && mx < 0.2,
                   "canlı %s / render %s, %s → %dx, gecikme %d, tepe %d, cevap %.2f…%+.2f dB",
                   std::array<const char*, 4> { "Off", "2x", "4x", "8x" }[(size_t) cs.live],
                   std::array<const char*, 3> { "Aynı", "4x", "8x" }[(size_t) cs.render],
                   cs.offline ? "render" : "canlı", p.getCurrentOversampling(), lat, peak, mn, mx);
        }
        // ayar değişince bildirilen gecikme güncellenir
        GlueForgeAudioProcessor p; p.setPlayConfigDetails (2, 2, 48000, 512); p.prepareToPlay (48000, 512);
        const int l0 = p.getLatencySamples();
        set (p, ParamIDs::liveOS, 3); set (p, ParamIDs::renderOS, 2); pump (60);
        const int l1 = p.getLatencySamples();
        set (p, ParamIDs::liveOS, 0); set (p, ParamIDs::renderOS, 0); pump (60);
        CHECK (l1 > l0 && p.getLatencySamples() == 0, "gecikme hosta bildiriliyor: 2x/4x %d → 8x %d → Off %d örnek", l0, l1, p.getLatencySamples());
    }

    std::printf ("\n[10] VU IN / OUT ölçümü\n");
    {
        GlueForgeAudioProcessor p; set (p, ParamIDs::output, -6.0f); set (p, ParamIDs::compIn, 0); set (p, ParamIDs::transformer, 0);
        p.setPlayConfigDetails (2, 2, 48000, 512); p.prepareToPlay (48000, 512);
        run (p, 48000, 1000, 0.5f, 0.5);
        const float in = p.popInputDb(), out = p.popOutputDb();
        CHECK (std::abs (in - (-9.03f)) < 0.2f && std::abs (out - (-15.03f)) < 0.3f, "giriş %.2f dBFS RMS (beklenen -9.03), çıkış %.2f (beklenen -15.03)", in, out);
    }

    std::printf ("\n[11] Ayar parametreleri presetlerden ve A/B'den etkilenmez\n");
    {
        GlueForgeAudioProcessor p; p.presets.setDirectory (tmp);
        set (p, ParamIDs::liveOS, 3); set (p, ParamIDs::meterMode, 2); set (p, ParamIDs::input, 5.0f);
        p.presets.loadFactory (2);
        CHECK ((int) get (p, ParamIDs::liveOS) == 3 && (int) get (p, ParamIDs::meterMode) == 2 && std::abs (get (p, ParamIDs::input)) < 0.06f,
               "fabrika preseti: oversampling 8x ve metre OUT korundu, Input nötrlendi (%.1f)", get (p, ParamIDs::input));
        p.presets.saveUser ("kontrol");
        const auto txt = tmp.getChildFile ("kontrol.gfpreset").loadFileAsString();
        CHECK (! txt.contains ("liveos") && txt.contains ("stereomode"), "kullanıcı preset dosyasında ayar parametresi yok, ses parametreleri var");
        p.selectSlot (1); set (p, ParamIDs::liveOS, 1);
        p.selectSlot (0);
        CHECK ((int) get (p, ParamIDs::liveOS) == 1, "A/B geçişinde oversampling ayarı korunur (%d)", (int) get (p, ParamIDs::liveOS));
        tmp.deleteRecursively();
    }

    std::printf ("\n[12] SC Listen ve M/S tam plugin yolunda\n");
    {
        GlueForgeAudioProcessor p; set (p, ParamIDs::stereoMode, 1);
        p.setPlayConfigDetails (2, 2, 48000, 512); p.prepareToPlay (48000, 512);
        p.setMonitorMode (3);
        auto b = run (p, 48000, 2000, 0.5f, 0.5);
        const double lvl = 20 * std::log10 (rmsOf (b, b.getNumSamples() / 2) / (0.5 / std::sqrt (2.0)));
        CHECK (std::abs (lvl) < 0.5, "Mid modunda SC Listen: Mid sinyali %.2f dB ile duyuluyor", lvl);
    }

    tmp.deleteRecursively();
    std::printf ("\n%s – %d hata\n", fails ? "HATALAR VAR" : "İŞLEMCİ TESTLERİ GEÇTİ", fails);
    return fails ? 1 : 0;
}
