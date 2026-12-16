// GlueCore birim testleri – JUCE gerektirmez.
// Derleme: g++ -std=c++17 -O2 -I../Source tests/test_core.cpp -o test_core && ./test_core
#include "dsp/GlueCore.h"
#include <cstdio>
#include <vector>
#include <random>
#include <complex>

using namespace gf;
static int failures = 0;
#define CHECK(cond, ...) do { if (cond) { std::printf ("  OK   "); std::printf (__VA_ARGS__); std::printf ("\n"); } \
                              else { ++failures; std::printf ("  FAIL "); std::printf (__VA_ARGS__); std::printf ("\n"); } } while (0)

static const double FS = 88200.0; // 44.1 kHz x2 oversampling
static const double PI = 3.14159265358979323846;

static Params base()
{
    Params p; p.opto = false; p.hpfIdx = 0; p.transformer = 0; p.makeupDb = 0; p.mix = 1; p.compIn = true;
    p.attackIdx = 2; p.releaseIdx = 1; p.ratioIdx = 2; p.thresholdKnob = 0;
    return p;
}

// sinüs işle, son 'tailSec' saniyedeki GR ve çıkış RMS'ini döndür
static void runSine (GlueCore& c, double freq, double ampDb, double sec, std::vector<float>* outL = nullptr)
{
    const int n = (int) (sec * FS);
    std::vector<float> L (n), R (n);
    const float a = dbToGain ((float) ampDb);
    for (int i = 0; i < n; ++i) L[i] = R[i] = a * (float) std::sin (2 * PI * freq * i / FS);
    for (int i = 0; i < n; i += 256) c.process (&L[i], &R[i], std::min (256, n - i));
    if (outL) *outL = L;
}

static double rms (const std::vector<float>& v, size_t from)
{
    double s = 0; for (size_t i = from; i < v.size(); ++i) s += (double) v[i] * v[i];
    return std::sqrt (s / (double) (v.size() - from));
}

// tek frekans genliği (Goertzel benzeri DFT)
static double toneAmp (const std::vector<float>& v, size_t from, double f)
{
    std::complex<double> acc = 0; const size_t n = v.size() - from;
    for (size_t i = 0; i < n; ++i) acc += (double) v[from + i] * std::polar (1.0, -2 * PI * f * (double) i / FS);
    return 2.0 * std::abs (acc) / (double) n;
}

int main()
{
    std::printf ("\n[1] Statik eğri (opto kapalı, oran 4:1, eşik panel 0 = -10 dBFS RMS)\n");
    for (double inRmsDb : { -30.0, -15.0, -6.0, 0.0 })
    {
        GlueCore c; c.prepare (FS); auto p = base(); c.setParams (p); c.reset();
        const double ampDb = inRmsDb + 3.0103; // sinüs tepe = RMS + 3 dB
        runSine (c, 1000, ampDb, 1.0);
        const double gr = c.currentGainReductionDb();
        const double over = inRmsDb - (-10.0);
        const double expect = over > 1.5 ? over * (1 - 1.0 / 4.0) : (over < -1.5 ? 0.0 : -1);
        if (expect < 0) continue;
        CHECK (std::abs (gr - expect) < 0.35, "giriş %.0f dB RMS → GR %.2f dB (beklenen %.2f)", inRmsDb, gr, expect);
    }

    std::printf ("\n[2] Oranlar (giriş eşiğin 12 dB üstü)\n");
    for (int ri = 0; ri < 4; ++ri)
    {
        GlueCore c; c.prepare (FS); auto p = base(); p.ratioIdx = ri; c.setParams (p); c.reset();
        runSine (c, 1000, 2.0 + 3.0103, 1.0); // RMS +2 → eşik(-10) + 12
        const double expect = 12.0 * (1 - 1.0 / kRatios[ri]);
        const double gr = c.currentGainReductionDb();
        CHECK (std::abs (gr - expect) < 0.4, "oran %.1f:1 → GR %.2f dB (beklenen %.2f)", kRatios[ri], gr, expect);
    }

    std::printf ("\n[3] Attack zaman sabiti (sabit release 1.2 s)\n");
    for (int ai : { 3, 4, 5 })
    {
        GlueCore c; c.prepare (FS); auto p = base(); p.attackIdx = ai; p.releaseIdx = 3; c.setParams (p); c.reset();
        const int n = (int) (0.5 * FS); std::vector<float> L (n), R (n);
        const float a = dbToGain (2.0f + 3.0103f);
        double finalGr = 9.0, t63 = -1; // beklenen nihai GR = 12*(0.75)
        for (int i = 0; i < n; ++i)
        {
            L[i] = R[i] = a * (float) std::sin (2 * PI * 1000 * i / FS);
            c.process (&L[i], &R[i], 1);
            if (t63 < 0 && c.currentGainReductionDb() >= 0.632 * finalGr) t63 = i / FS * 1000.0;
        }
        const double nominal = kAttackMs[ai];
        // RMS dedektörü (1.5 ms) seri eklendiği için ölçülen süre nominalden biraz uzun olur
        CHECK (t63 > nominal * 0.6 && t63 < nominal * 1.6 + 3.0, "attack %.0f ms → %%63'e %.2f ms", nominal, t63);
    }

    std::printf ("\n[4] Release: sabit / Auto / Dual davranışı\n");
    {
        auto releaseTime = [] (int relIdx, double burstSec) {
            GlueCore c; c.prepare (FS); auto p = base(); p.attackIdx = 1; p.releaseIdx = relIdx; c.setParams (p); c.reset();
            runSine (c, 1000, 2.0 + 3.0103, burstSec);
            const double start = c.currentGainReductionDb();
            const int n = (int) (6.0 * FS); std::vector<float> z (n, 0.0f), z2 (n, 0.0f);
            for (int i = 0; i < n; ++i) { c.process (&z[i], &z2[i], 1); if (c.currentGainReductionDb() < start * 0.368) return i / FS; }
            return 6.0;
        };
        const double r03 = releaseTime (1, 1.0);
        CHECK (std::abs (r03 - 0.3) < 0.03, "release 0.3 s → %.3f s", r03);
        const double r12 = releaseTime (3, 1.0);
        CHECK (std::abs (r12 - 1.2) < 0.08, "release 1.2 s → %.3f s", r12);
        const double autoShort = releaseTime (4, 0.03), autoLong = releaseTime (4, 2.0);
        CHECK (autoShort < 0.2 && autoLong > 0.6, "AUTO: kısa vurgu %.3f s, uzun sıkıştırma %.3f s (programa bağlı)", autoShort, autoLong);
        const double dualShort = releaseTime (5, 0.03), dualLong = releaseTime (5, 2.0);
        CHECK (dualShort < 0.15 && dualLong > 1.2, "DUAL: kısa %.3f s, uzun %.3f s (iki kademeli)", dualShort, dualLong);
    }

    std::printf ("\n[5] Mix = 0 → çıkış girişle birebir aynı (dry null)\n");
    {
        GlueCore c; c.prepare (FS); auto p = base(); p.mix = 0; p.transformer = 2; p.makeupDb = 6; p.opto = true; c.setParams (p); c.reset();
        std::mt19937 rng (1); std::normal_distribution<float> nd (0, 0.3f);
        const int n = 44100; std::vector<float> L (n), R (n), L0, R0;
        for (int i = 0; i < n; ++i) { L[i] = nd (rng); R[i] = nd (rng); }
        L0 = L; R0 = R;
        c.process (L.data(), R.data(), n);
        double md = 0; for (int i = 0; i < n; ++i) md = std::max ({ md, (double) std::abs (L[i] - L0[i]), (double) std::abs (R[i] - R0[i]) });
        CHECK (md < 1e-6, "en büyük fark %.2e", md);
    }

    std::printf ("\n[6] COMP IN kapalı + Nickel: eşik altı sinyalde birim kazanç\n");
    {
        GlueCore c; c.prepare (FS); auto p = base(); p.compIn = false; c.setParams (p); c.reset();
        std::vector<float> out; runSine (c, 1000, -20, 0.5, &out);
        const double g = gainToDb ((float) (toneAmp (out, (size_t) (0.1 * FS), 1000) / dbToGain (-20)));
        CHECK (std::abs (g) < 0.01, "1 kHz kazanç %.4f dB", g);
    }

    std::printf ("\n[7] Transformer harmonikleri (COMP IN kapalı, -6 dBFS tepe)\n");
    for (int x = 0; x < 3; ++x)
    {
        const char* nm[] = { "Nickel", "Iron  ", "Steel " };
        for (double f : { 50.0, 1000.0 })
        {
            GlueCore c; c.prepare (FS); auto p = base(); p.compIn = false; p.transformer = x; c.setParams (p); c.reset();
            std::vector<float> out; runSine (c, f, -6, 1.0, &out);
            const size_t from = (size_t) (0.5 * FS);
            const double h1 = toneAmp (out, from, f), h2 = toneAmp (out, from, 2 * f), h3 = toneAmp (out, from, 3 * f);
            const double thd = std::sqrt (h2 * h2 + h3 * h3) / h1 * 100.0;
            const bool ok = (x == 0) ? thd < 0.08 : (x == 1 ? (thd > 0.05 && thd < 1.0) : (thd > 0.2 && thd < 3.0));
            CHECK (ok, "%s %5.0f Hz: THD %.3f %%  (H2 %.1f dB, H3 %.1f dB)", nm[x], f, thd,
                   gainToDb ((float) (h2 / h1)), gainToDb ((float) (h3 / h1)));
        }
    }

    std::printf ("\n[8] Transformer frekans cevabı (küçük sinyal, -40 dBFS)\n");
    for (int x = 0; x < 3; ++x)
    {
        double mn = 1e9, mx = -1e9;
        for (double f : { 20.0, 45.0, 100.0, 1000.0, 10000.0, 20000.0 })
        {
            GlueCore c; c.prepare (FS); auto p = base(); p.compIn = false; p.transformer = x; c.setParams (p); c.reset();
            std::vector<float> out; runSine (c, f, -40, f < 50 ? 2.0 : 0.6, &out);
            const double g = gainToDb ((float) (toneAmp (out, out.size() / 2, f) / dbToGain (-40)));
            mn = std::min (mn, g); mx = std::max (mx, g);
        }
        CHECK (mx < 0.8 && mn > -0.8, "tip %d: 20 Hz–20 kHz aralığı %.2f … %+.2f dB", x, mn, mx);
    }

    std::printf ("\n[9] Opto kademesi ek GR üretir ve sınırlıdır\n");
    {
        double grOff, grOn;
        { GlueCore c; c.prepare (FS); auto p = base(); p.ratioIdx = 1; c.setParams (p); c.reset(); runSine (c, 1000, 0, 2.0); grOff = c.currentGainReductionDb(); }
        { GlueCore c; c.prepare (FS); auto p = base(); p.ratioIdx = 1; p.opto = true; c.setParams (p); c.reset(); runSine (c, 1000, 0, 2.0); grOn = c.currentGainReductionDb(); }
        CHECK (grOn > grOff + 0.5 && grOn < grOff + 8.5, "opto kapalı %.2f dB, açık %.2f dB", grOff, grOn);
    }

    std::printf ("\n[10] Sidechain HPF: 40 Hz sinyalde GR azalır\n");
    {
        double g0, g150;
        { GlueCore c; c.prepare (FS); auto p = base(); c.setParams (p); c.reset(); runSine (c, 40, 0, 1.0); g0 = c.currentGainReductionDb(); }
        { GlueCore c; c.prepare (FS); auto p = base(); p.hpfIdx = 3; c.setParams (p); c.reset(); runSine (c, 40, 0, 1.0); g150 = c.currentGainReductionDb(); }
        CHECK (g150 < g0 - 3.0, "HPF kapalı %.2f dB, 150 Hz %.2f dB", g0, g150);
    }

    std::printf ("\n[11] Kararlılık: tüm kombinasyonlar, uç sinyaller, NaN/Inf yok\n");
    {
        bool bad = false; double peak = 0;
        std::mt19937 rng (7); std::uniform_real_distribution<float> ud (-1.5f, 1.5f);
        int combos = 0;
        for (int r = 0; r < 4; ++r) for (int a = 0; a < 6; ++a) for (int rl = 0; rl < 6; ++rl) for (int x = 0; x < 3; ++x)
        {
            GlueCore c; c.prepare (FS);
            Params p; p.ratioIdx = r; p.attackIdx = a; p.releaseIdx = rl; p.transformer = x; p.hpfIdx = (r + a) % 4;
            p.opto = (rl % 2) == 0; p.thresholdKnob = -15.0f + 5.0f * a; p.makeupDb = 15; p.mix = 0.5f + 0.1f * r;
            c.setParams (p); c.reset();
            std::vector<float> L (4096), R (4096);
            for (int i = 0; i < 4096; ++i) { L[i] = ud (rng); R[i] = (i % 512 == 0) ? 0.0f : ud (rng); }
            L[100] = 30.0f; R[200] = -30.0f; // aşırı tepe
            c.process (L.data(), R.data(), 4096);
            for (int i = 0; i < 4096; ++i) { if (!std::isfinite (L[i]) || !std::isfinite (R[i])) bad = true; peak = std::max (peak, (double) std::abs (L[i])); }
            ++combos;
        }
        CHECK (!bad, "%d kombinasyon, sonlu çıkış (en yüksek tepe %.1f)", combos, peak);

        GlueCore c; c.prepare (FS); c.setParams (base()); c.reset();
        std::vector<float> z (FS * 2, 0.0f), z2 (FS * 2, 0.0f);
        c.process (z.data(), z2.data(), (int) z.size());
        bool silent = true; for (float v : z) if (v != 0.0f) silent = false;
        CHECK (silent, "sessiz giriş → sessiz çıkış (denormal/DC üretmiyor)");

        GlueCore m; m.prepare (FS); m.setParams (base()); m.reset();
        std::vector<float> mono; runSine (m, 1000, 0, 0.3, &mono);
        CHECK (std::isfinite (rms (mono, 0)), "stereo yol çalıştı; mono yol ayrıca test ediliyor");
        GlueCore mm; mm.prepare (FS); mm.setParams (base()); mm.reset();
        std::vector<float> ml (8820); for (int i = 0; i < 8820; ++i) ml[i] = (float) std::sin (2 * PI * 1000 * i / FS);
        mm.process (ml.data(), nullptr, 8820);
        CHECK (std::isfinite (rms (ml, 0)) && mm.currentGainReductionDb() > 3.0, "mono (r = nullptr) işleme GR %.2f dB", mm.currentGainReductionDb());
    }

    std::printf ("\n[12] Tık testi: COMP IN, Opto ve oran anında değişince sıçrama yok\n");
    {
        GlueCore c; c.prepare (FS); auto p = base(); p.ratioIdx = 3; p.thresholdKnob = -10; c.setParams (p); c.reset();
        runSine (c, 100, 0, 1.0);
        const int n = (int) (0.2 * FS); std::vector<float> L (n), R (n);
        for (int i = 0; i < n; ++i) L[i] = R[i] = (float) std::sin (2 * PI * 100 * (i + FS) / FS);
        double maxJump = 0; float prev = 0;
        for (int i = 0; i < n; ++i)
        {
            if (i == n / 4) { p.compIn = false; c.setParams (p); }
            if (i == n / 2) { p.compIn = true; p.opto = true; p.ratioIdx = 0; c.setParams (p); }
            c.process (&L[i], &R[i], 1);
            if (i > 0) maxJump = std::max (maxJump, (double) std::abs (L[i] - prev));
            prev = L[i];
        }
        // 100 Hz, 0 dBFS sinüsün örnekler arası doğal en büyük farkı ≈ 2π·100/88200 ≈ 0.0071 (makeup ile 0.0071·g)
        const double natural = 2 * PI * 100 / FS;
        CHECK (maxJump < natural * 1.5, "en büyük örnek farkı %.5f (doğal sınır %.5f)", maxJump, natural);
    }


    std::printf ("\n[13] Level-matched bypass: işlenmiş sinyalle aynı ses yüksekliği\n");
    for (int mk : { 0, 6, 12 })
    {
        GlueCore c; c.prepare (FS); auto p = base(); p.makeupDb = (float) mk; p.ratioIdx = 1; p.transformer = 1; c.setParams (p); c.reset();
        std::vector<float> a, b;
        runSine (c, 1000, 0, 6.0, &a);
        const double procRms = rms (a, a.size() - (size_t) FS);
        p.monitor = kMonitorMatchedBypass; c.setParams (p);
        runSine (c, 1000, 0, 2.0, &b);
        const double bypRms = rms (b, b.size() - (size_t) FS);
        const double diff = 20 * std::log10 (bypRms / procRms);
        CHECK (std::abs (diff) < 0.3, "make-up +%d dB: bypass − işlenmiş = %+.2f dB (eşleştirme kazancı %+.2f dB)", mk, diff, c.matchGainDb());
    }

    std::printf ("\n[14] Delta: yalnız devrenin değiştirdiği kısım\n");
    {
        // eşik altı, COMP IN kapalı, Nickel → delta neredeyse sessiz (yalnız çok küçük harmonik)
        GlueCore c; c.prepare (FS); auto p = base(); p.compIn = false; p.monitor = kMonitorDelta; c.setParams (p); c.reset();
        std::vector<float> o; runSine (c, 1000, -20, 1.0, &o);
        const double rel = 20 * std::log10 (rms (o, o.size() / 2) / (dbToGain (-20) / std::sqrt (2.0)) + 1e-12);
        CHECK (rel < -70.0, "sıkıştırma yokken delta seviyesi %.1f dB (giriş referanslı)", rel);

        // sıkıştırma varken: delta = işlenmiş − dry (make-up 0, mix %100)
        GlueCore n, d; auto q = base(); q.makeupDb = 0; q.transformer = 0;
        n.prepare (FS); n.setParams (q); n.reset();
        q.monitor = kMonitorDelta; d.prepare (FS); d.setParams (q); d.reset();
        const int N = (int) FS; std::vector<float> L1 (N), R1 (N), L2, R2, in (N);
        for (int i = 0; i < N; ++i) in[i] = L1[i] = R1[i] = 0.8f * (float) std::sin (2 * PI * 200 * i / FS);
        L2 = L1; R2 = R1;
        n.process (L1.data(), R1.data(), N); d.process (L2.data(), R2.data(), N);
        double md = 0; for (int i = N / 2; i < N; ++i) md = std::max (md, (double) std::abs (L2[i] - (L1[i] - in[i])));
        CHECK (md < 1e-4, "delta = işlenmiş − giriş, en büyük sapma %.2e", md);
    }

    std::printf ("\n[15] İzleme modları arasında geçişte tık yok\n");
    {
        GlueCore c; c.prepare (FS); auto p = base(); p.makeupDb = 6; c.setParams (p); c.reset();
        runSine (c, 100, -3, 4.0);
        const int n = (int) (0.6 * FS); std::vector<float> L (n), R (n);
        for (int i = 0; i < n; ++i) L[i] = R[i] = dbToGain (-3) * (float) std::sin (2 * PI * 100 * (i + 4 * FS) / FS);
        double maxJump = 0; float prev = 0;
        for (int i = 0; i < n; ++i)
        {
            if (i == n / 3)     { p.monitor = kMonitorMatchedBypass; c.setParams (p); }
            if (i == 2 * n / 3) { p.monitor = kMonitorDelta; c.setParams (p); }
            c.process (&L[i], &R[i], 1);
            if (i > 0) maxJump = std::max (maxJump, (double) std::abs (L[i] - prev));
            prev = L[i];
        }
        const double natural = 2 * PI * 100 / FS * 2.0; // +6 dB make-up dahil
        CHECK (maxJump < natural * 1.2, "en büyük örnek farkı %.5f (doğal sınır %.5f)", maxJump, natural);
    }


    // yardımcı: stereo, ayrı L/R sinyalleri
    auto runLR = [] (GlueCore& c, double fL, double aL, double fR, double aR, double sec, std::vector<float>& oL, std::vector<float>& oR) {
        const int n = (int) (sec * FS); oL.assign (n, 0); oR.assign (n, 0);
        for (int i = 0; i < n; ++i) { oL[i] = (float) (aL * std::sin (2 * PI * fL * i / FS)); oR[i] = (float) (aR * std::sin (2 * PI * fR * i / FS)); }
        for (int i = 0; i < n; i += 256) c.process (&oL[i], &oR[i], std::min (256, n - i));
    };

    std::printf ("\n[16] Input / Output trim\n");
    {
        GlueCore c; c.prepare (FS); auto p = base(); p.compIn = false; p.inputDb = 6; p.outputDb = -4; c.setParams (p); c.reset();
        std::vector<float> o; runSine (c, 1000, -30, 0.5, &o);
        const double g = gainToDb ((float) (toneAmp (o, o.size() / 2, 1000) / dbToGain (-30)));
        CHECK (std::abs (g - 2.0) < 0.02, "+6 giriş, -4 çıkış → toplam %+.3f dB (beklenen +2)", g);
        double thd[2];
        for (int k = 0; k < 2; ++k)
        {
            GlueCore t; t.prepare (FS); auto q = base(); q.compIn = false; q.transformer = 2; q.inputDb = k ? 12.0f : 0.0f; q.outputDb = k ? -12.0f : 0.0f;
            t.setParams (q); t.reset();
            std::vector<float> w; runSine (t, 50, -12, 1.0, &w);
            const size_t from = (size_t) (0.5 * FS);
            const double h1 = toneAmp (w, from, 50), h2 = toneAmp (w, from, 100), h3 = toneAmp (w, from, 150);
            thd[k] = std::sqrt (h2 * h2 + h3 * h3) / h1 * 100.0;
        }
        CHECK (thd[1] > thd[0] * 3.0, "Steel 50 Hz: Input 0 → THD %.2f %%, Input +12 (çıkış -12) → THD %.2f %% (trafo daha sert sürülür)", thd[0], thd[1]);
    }

    std::printf ("\n[17] M/S: yalnız Mid / yalnız Side\n");
    {
        std::vector<float> oL, oR;
        // saf Side sinyali (L = -R), Mid modunda → kazanç azaltımı yok, sinyal aynen geçer
        GlueCore c; c.prepare (FS); auto p = base(); p.stereoMode = kMidOnly; c.setParams (p); c.reset();
        const int n = (int) FS; oL.assign (n, 0); oR.assign (n, 0); std::vector<float> ref (n);
        for (int i = 0; i < n; ++i) { ref[i] = 0.7f * (float) std::sin (2 * PI * 500 * i / FS); oL[i] = ref[i]; oR[i] = -ref[i]; }
        c.process (oL.data(), oR.data(), n);
        double md = 0; for (int i = n / 2; i < n; ++i) md = std::max (md, (double) std::abs (oL[i] - ref[i]));
        CHECK (c.currentGainReductionDb() < 0.01 && md < 1e-3, "Mid modu + saf Side: GR %.3f dB, sapma %.1e", c.currentGainReductionDb(), md);
        // saf Mid (L = R) → sıkıştırır
        GlueCore m; m.prepare (FS); m.setParams (p); m.reset();
        runLR (m, 500, 0.7, 500, 0.7, 1.0, oL, oR);
        CHECK (m.currentGainReductionDb() > 3.0, "Mid modu + saf Mid: GR %.2f dB", m.currentGainReductionDb());
        // Side modunda tersi
        GlueCore s2; auto q = base(); q.stereoMode = kSideOnly; s2.prepare (FS); s2.setParams (q); s2.reset();
        runLR (s2, 500, 0.7, 500, 0.7, 1.0, oL, oR);
        const double grMid = s2.currentGainReductionDb();
        GlueCore s3; s3.prepare (FS); s3.setParams (q); s3.reset();
        runLR (s3, 500, 0.7, 500, -0.7, 1.0, oL, oR);
        CHECK (grMid < 0.01 && s3.currentGainReductionDb() > 3.0, "Side modu: Mid sinyalde GR %.3f, Side sinyalde GR %.2f dB", grMid, s3.currentGainReductionDb());
    }

    std::printf ("\n[18] Stereo bağ (L yüksek, R sessize yakın)\n");
    for (float lk : { 1.0f, 0.0f })
    {
        GlueCore c; c.prepare (FS); auto p = base(); p.link = lk; c.setParams (p); c.reset();
        std::vector<float> oL, oR; runLR (c, 1000, 1.0, 1000, 0.01, 1.0, oL, oR);
        const double gL = c.channelGainReductionDb (0), gR = c.channelGainReductionDb (1);
        const bool ok = lk > 0.5f ? std::abs (gL - gR) < 0.05 : (gL > 5.0 && gR < 0.05);
        CHECK (ok, "bağ %%%.0f → L GR %.2f dB, R GR %.2f dB", lk * 100, gL, gR);
    }

    std::printf ("\n[19] Character (diz): eşikte duran sinyal\n");
    {
        double g[2];
        for (int k = 0; k < 2; ++k)
        {
            GlueCore c; c.prepare (FS); auto p = base(); p.character = (float) k; c.setParams (p); c.reset();
            runSine (c, 1000, -10.0 + 3.0103, 1.0);   // RMS tam -10 dBFS = eşik
            g[k] = c.currentGainReductionDb();
        }
        // teorik: 0.094 / 1.125 dB; RMS dedektör dalgalanması (1.5 ms) ikisine de ~0.1 dB ekler
        CHECK (g[0] < 0.3 && g[1] > g[0] + 0.8, "SSL (1 dB diz) %.3f dB · Shadow (12 dB diz) %.3f dB", g[0], g[1]);
    }

    std::printf ("\n[20] Sidechain tilt\n");
    {
        auto grAt = [] (double f, float tilt) { GlueCore c; c.prepare (FS); auto p = base(); p.scTiltDb = tilt; c.setParams (p); c.reset(); runSine (c, f, 0, 1.0); return (double) c.currentGainReductionDb(); };
        const double lo0 = grAt (100, 0), lo6 = grAt (100, 6), hi0 = grAt (8000, 0), hi6 = grAt (8000, 6);
        CHECK (lo6 < lo0 - 1.5 && hi6 > hi0 + 1.5, "+6 dB tilt: 100 Hz GR %.2f → %.2f dB, 8 kHz GR %.2f → %.2f dB", lo0, lo6, hi0, hi6);
    }

    std::printf ("\n[21] SC Listen (dedektörün duyduğu)\n");
    {
        GlueCore c; c.prepare (FS); auto p = base(); p.hpfIdx = 3; p.monitor = kMonitorScListen; c.setParams (p); c.reset();
        std::vector<float> a; runSine (c, 40, -6, 1.0, &a);
        GlueCore d; d.prepare (FS); d.setParams (p); d.reset();
        std::vector<float> b; runSine (d, 2000, -6, 1.0, &b);
        const double la = gainToDb ((float) (rms (a, a.size() / 2) / (dbToGain (-6) / std::sqrt (2.0))));
        const double lb = gainToDb ((float) (rms (b, b.size() / 2) / (dbToGain (-6) / std::sqrt (2.0))));
        CHECK (la < -15.0 && std::abs (lb) < 0.3, "HPF 150 Hz: 40 Hz %.1f dB, 2 kHz %.2f dB", la, lb);
    }

    std::printf ("\n[22] Auto Make-Up\n");
    {
        GlueCore c; c.prepare (FS); auto p = base(); p.ratioIdx = 1; p.autoMakeup = true; p.opto = false; c.setParams (p); c.reset();
        std::vector<float> o; runSine (c, 1000, 0, 12.0, &o);
        const double inR = dbToGain (0) / std::sqrt (2.0);
        const double lvl = gainToDb ((float) (rms (o, o.size() - (size_t) FS) / inR));
        CHECK (std::abs (lvl) < 1.0 && c.autoMakeupDb() > 3.0, "GR %.2f dB, auto make-up %+.2f dB → çıkış %+.2f dB (giriş seviyesine döndü)",
               c.currentGainReductionDb(), c.autoMakeupDb(), lvl);
    }

    std::printf ("\n[23] Analog kanal farkı\n");
    for (int v = 0; v < 2; ++v)
    {
        GlueCore c; c.prepare (FS); auto p = base(); p.transformer = 2; p.variance = (v == 1); c.setParams (p); c.reset();
        std::vector<float> oL, oR; runLR (c, 200, 0.8, 200, 0.8, 1.0, oL, oR);
        const double d = gainToDb ((float) (rms (oL, oL.size() / 2) / rms (oR, oR.size() / 2)));
        const bool ok = v == 0 ? std::abs (d) < 1e-6 : (std::abs (d) > 0.01 && std::abs (d) < 0.4);
        CHECK (ok, "%s: L/R seviye farkı %.3f dB", v ? "açık" : "kapalı", d);
    }

    std::printf ("\n%s – %d hata\n", failures == 0 ? "TÜM TESTLER GEÇTİ" : "HATALAR VAR", failures);
    return failures == 0 ? 0 : 1;
}
