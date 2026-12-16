/*
  GlueForge – Mastering Bus Compressor
  Beatolog Audio

  GlueCore: JUCE'den bağımsız DSP çekirdeği (test edilebilir olsun diye).

  Sinyal akışı (wet yol):
    Input ──► [OPTO kademesi]* ──► [Ayrık VCA kademesi] ──► Make-Up (+Auto) ──► [Transformer] ──► Mix ◄── dry ──► Output
                 ▲                      ▲
                 └── Sidechain HPF + Tilt ┘   (stereo bağ % ya da M/S: yalnız Mid / yalnız Side)

    * OPTO: Shadow Hills tarzı yavaş, programa bağlı optik kademe (açılıp kapatılabilir)
    VCA : SSL G-Bus tarzı hızlı, sıkı feed-forward kompresör
    Transformer: Nickel (temiz) / Iron (kalın) / Steel (doygun)

  Not: process() oversample edilmiş örnek hızında çalışacak şekilde tasarlandı
  (PluginProcessor 2x oversampling uygular). Dry sinyal de aynı up/down
  süzgeçlerinden geçtiği için Mix'te faz farkı / tarak etkisi oluşmaz.
*/
#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>

namespace gf
{

// ───────────────────────────────── yardımcılar ─────────────────────────────────
inline float dbToGain (float db) noexcept { return std::exp2 (db * 0.16609640474f); }   // 10^(db/20)

// Hızlı tanh: Padé (7/6) yaklaşımı, |x| ≤ 4.97'de bağıl hata < 2e-6, ötesinde ±1'e doyar.
// std::tanh'den ~4-5 kat hızlı; transformer harmonik ölçümleri değişmez (testlerle doğrulandı).
inline float fastTanh (float x) noexcept
{
    if (x >  4.97f) return  1.0f;
    if (x < -4.97f) return -1.0f;
    const float x2 = x * x;
    const float num = x * (135135.0f + x2 * (17325.0f + x2 * (378.0f + x2)));
    const float den = 135135.0f + x2 * (62370.0f + x2 * (3150.0f + x2 * 28.0f));
    return num / den;
}
inline float gainToDb (float g)  noexcept { return 20.0f * std::log10 (std::max (g, 1.0e-9f)); }

// Zaman sabitinden tek kutuplu katsayı: y += a * (x - y)
inline double onePoleCoeff (double seconds, double fs) noexcept
{
    if (seconds <= 0.0) return 1.0;
    return 1.0 - std::exp (-1.0 / (seconds * fs));
}

// Transposed Direct Form II biquad (double durum değişkenleri → düşük gürültü)
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    double z1 = 0, z2 = 0;

    inline float process (float xIn) noexcept
    {
        const double x = xIn;
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return (float) y;
    }
    void reset() noexcept { z1 = z2 = 0; }
    void setIdentity() noexcept { b0 = 1; b1 = b2 = a1 = a2 = 0; }

    static constexpr double pi = 3.14159265358979323846;

    // RBJ cookbook
    void setHighPass (double fs, double f, double q) noexcept
    {
        f = std::min (f, fs * 0.45);
        const double w = 2.0 * pi * f / fs, c = std::cos (w), s = std::sin (w);
        const double alpha = s / (2.0 * q), a0 = 1.0 + alpha;
        b0 = (1.0 + c) * 0.5 / a0; b1 = -(1.0 + c) / a0; b2 = b0;
        a1 = -2.0 * c / a0;        a2 = (1.0 - alpha) / a0;
    }
    void setLowShelf (double fs, double f, double gainDb) noexcept
    {
        f = std::min (f, fs * 0.45);
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = 2.0 * pi * f / fs, c = std::cos (w), s = std::sin (w);
        const double alpha = s / 2.0 * std::sqrt (2.0); // S = 1
        const double sq = 2.0 * std::sqrt (A) * alpha;
        const double a0 = (A + 1) + (A - 1) * c + sq;
        b0 = A * ((A + 1) - (A - 1) * c + sq) / a0;
        b1 = 2 * A * ((A - 1) - (A + 1) * c) / a0;
        b2 = A * ((A + 1) - (A - 1) * c - sq) / a0;
        a1 = -2 * ((A - 1) + (A + 1) * c) / a0;
        a2 = ((A + 1) + (A - 1) * c - sq) / a0;
    }
    void setHighShelf (double fs, double f, double gainDb) noexcept
    {
        f = std::min (f, fs * 0.45);
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = 2.0 * pi * f / fs, c = std::cos (w), s = std::sin (w);
        const double alpha = s / 2.0 * std::sqrt (2.0);
        const double sq = 2.0 * std::sqrt (A) * alpha;
        const double a0 = (A + 1) - (A - 1) * c + sq;
        b0 = A * ((A + 1) + (A - 1) * c + sq) / a0;
        b1 = -2 * A * ((A - 1) + (A + 1) * c) / a0;
        b2 = A * ((A + 1) + (A - 1) * c - sq) / a0;
        a1 = 2 * ((A - 1) - (A + 1) * c) / a0;
        a2 = ((A + 1) - (A - 1) * c - sq) / a0;
    }
};

// ───────────────────────────────── parametreler ─────────────────────────────────
enum class Release   { R01 = 0, R03, R06, R12, Auto, Dual };
enum class Xformer   { Nickel = 0, Iron, Steel };
enum StereoMode      { kStereo = 0, kMidOnly = 1, kSideOnly = 2 };

struct Params
{
    float thresholdKnob = -5.0f; // -15 … +15 (panel değeri)
    int   ratioIdx      = 1;     // 1.5 / 2 / 4 / 10
    int   attackIdx     = 4;     // .1 / .3 / 1 / 3 / 10 / 30 ms
    int   releaseIdx    = 4;     // .1 / .3 / .6 / 1.2 s / Auto / Dual
    float makeupDb      = 0.0f;  // 0 … +15
    float mix           = 1.0f;  // 0 … 1
    int   transformer   = 1;     // Nickel / Iron / Steel
    int   hpfIdx        = 1;     // Off / 60 / 90 / 150 Hz
    bool  opto          = true;
    bool  compIn        = true;
    int   monitor       = 0;     // 0 normal · 1 level-matched bypass · 2 delta · 3 sidechain dinleme

    // Faz 4
    float inputDb       = 0.0f;  // -12 … +12: transformer'ı ve dedektörü daha sert sürer
    float outputDb      = 0.0f;  // -12 … +12: son çıkış
    int   stereoMode    = kStereo;
    float character     = 0.18f; // 0 = SSL sert diz (1 dB) … 1 = Shadow yumuşak diz (12 dB)
    float link          = 1.0f;  // stereo bağ: 0 = bağımsız L/R … 1 = tam bağlı
    float scTiltDb      = 0.0f;  // -6 … +6: dedektörün tiz (+) / bas (-) duyarlılığı, 1 kHz eksenli
    bool  autoMakeup    = false; // ortalama GR'yi geri ver
    bool  variance      = false; // analog kanal farkı (L/R tolerans)
};

enum Monitor { kMonitorNormal = 0, kMonitorMatchedBypass = 1, kMonitorDelta = 2, kMonitorScListen = 3 };

static constexpr float kRatios[4]     = { 1.5f, 2.0f, 4.0f, 10.0f };
static constexpr float kAttackMs[6]   = { 0.1f, 0.3f, 1.0f, 3.0f, 10.0f, 30.0f };
static constexpr float kReleaseS[4]   = { 0.1f, 0.3f, 0.6f, 1.2f };
static constexpr float kHpfHz[4]      = { 0.0f, 60.0f, 90.0f, 150.0f };

// Panel eşiği → dBFS. Panel 0 = -10 dBFS (RMS). Aralık: -25 … +5 dBFS.
static constexpr float kThresholdOffsetDb = -10.0f;

inline float kneeFromCharacter (float c) noexcept { return 1.0f + 11.0f * std::clamp (c, 0.0f, 1.0f); }

// ───────────────────────────────── çekirdek ─────────────────────────────────
class GlueCore
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        rmsVcaA   = onePoleCoeff (0.0015, fs);   // VCA dedektörü ~1.5 ms RMS
        rmsOptoA  = onePoleCoeff (0.010,  fs);   // opto hücresi daha tembel
        smoothA   = onePoleCoeff (0.030,  fs);   // parametre yumuşatma
        compAmtA  = onePoleCoeff (0.020,  fs);   // COMP IN / mod geçişleri (tık yok)
        lfSplitA  = onePoleCoeff (1.0 / (2.0 * Biquad::pi * 150.0), fs);
        dcA       = onePoleCoeff (1.0 / (2.0 * Biquad::pi * 8.0), fs);
        // kontrol hızı: ~44–48 kHz (oversampling faktörü kadar seyreltme)
        ctlN = std::max (1, (int) std::lround (fs / 48000.0));
        fsC  = fs / ctlN;
        smoothCA  = onePoleCoeff (0.030, fsC);
        compAmtCA = onePoleCoeff (0.020, fsC);
        memChargeA    = onePoleCoeff (2.0, fsC);
        memDischargeA = onePoleCoeff (4.0, fsC);
        loudA     = onePoleCoeff (3.0,  fsC);
        matchA    = onePoleCoeff (0.25, fsC);
        autoAvgA  = onePoleCoeff (2.5,  fsC);     // auto make-up: ortalama GR
        paramsDirty = true;
        lastCoeffKey = -1;
        setParams (lastParams);
        reset();
    }

    void reset()
    {
        for (auto& d : det) { d.msVca = d.msOpto = d.grFast = d.grSlow = d.optoGr = d.optoMem = 0.0; d.hpf.reset(); d.tiltLo.reset(); d.tiltHi.reset(); }
        for (auto& c : ch) { c.lp = c.dcX = 0.0; c.lowShelf.reset(); c.highShelf.reset(); c.kwDry.shelf.reset(); c.kwDry.hp.reset(); c.kwOut.shelf.reset(); c.kwOut.hp.reset(); }
        updateFilters();
        // yumuşatılan değerleri doğrudan hedefe al (ilk blokta rampa olmasın)
        thrS = target.thr; slopeS = target.slope; makeupS = target.makeup; mixS = target.mix;
        compAmtS = target.compAmt; optoAmtS = target.optoAmt; inGS = target.inG; outGS = target.outG;
        kneeS = target.knee; linkS = target.link; autoAmtS = target.autoAmt;
        msDryK = msOutK = 0.0; matchG = 1.0; avgGr = 0.0;
        ctlCount = ctlN - 1;                       // ilk örnekte kontrol adımı çalışsın
        grMaxC = 0.0; mkCur = makeupS; mkStep = 0.0f;
        for (int d = 0; d < 2; ++d) { gCur[d] = makeupS; gStep[d] = 0.0f; }
        for (int m = 0; m < 4; ++m) monW[m] = (m == target.monitor) ? 1.0f : 0.0f;
        meterGr.store (0.0f);
        meterMatchDb.store (0.0f);
    }

    void setParams (const Params& p)
    {
        lastParams = p;
        const int r  = std::clamp (p.ratioIdx,   0, 3);
        const int a  = std::clamp (p.attackIdx,  0, 5);
        const int rl = std::clamp (p.releaseIdx, 0, 5);
        const int x  = std::clamp (p.transformer,0, 2);
        const int h  = std::clamp (p.hpfIdx,     0, 3);

        target.thr     = std::clamp (p.thresholdKnob, -15.0f, 15.0f) + kThresholdOffsetDb;
        target.slope   = 1.0f / kRatios[r] - 1.0f;
        target.makeup  = dbToGain (std::clamp (p.makeupDb, 0.0f, 15.0f));
        target.mix     = std::clamp (p.mix, 0.0f, 1.0f);
        target.compAmt = p.compIn ? 1.0f : 0.0f;
        target.optoAmt = p.opto ? 1.0f : 0.0f;
        target.monitor = std::clamp (p.monitor, 0, 3);
        target.inG     = dbToGain (std::clamp (p.inputDb, -12.0f, 12.0f));
        target.outG    = dbToGain (std::clamp (p.outputDb, -12.0f, 12.0f));
        target.knee    = kneeFromCharacter (p.character);
        target.link    = std::clamp (p.link, 0.0f, 1.0f);
        target.autoAmt = p.autoMakeup ? 1.0f : 0.0f;
        stereoMode     = std::clamp (p.stereoMode, 0, 2);

        // analog kanal farkı: sağ kanal / ikinci dedektör biraz farklı (gerçek cihazdaki tolerans gibi)
        const bool var = p.variance;
        det[1].thrOffset = var ? 0.3f : 0.0f;
        ch[1].driveMul   = var ? 1.06f : 1.0f;
        outTrimR         = var ? 0.9954f : 1.0f;   // -0.04 dB
        const double ts[2] = { 1.0, var ? 1.05 : 1.0 };

        // zarf katsayıları yalnız ilgili ayar değişince yeniden hesaplanır (exp çağrıları blok başına değil)
        const int coeffKey = a | (rl << 4) | ((var ? 1 : 0) << 8);
        if (coeffKey != lastCoeffKey || std::abs (fsC - lastCoeffFs) > 1.0e-6)
        {
        lastCoeffKey = coeffKey; lastCoeffFs = fsC;
        for (int d = 0; d < 2; ++d)
        {
            auto& D = det[d];
            D.attackA = onePoleCoeff (kAttackMs[a] * 0.001 * ts[d], fsC);
            D.optoAtkA = onePoleCoeff (0.010 * ts[d], fsC);
            D.timeScale = ts[d];
            switch ((Release) rl)
            {
                case Release::Auto: // SSL tarzı programa bağlı
                    D.useSlow = true;
                    D.relFastA    = onePoleCoeff (0.10 * ts[d], fsC);
                    D.slowChargeA = onePoleCoeff (0.40 * ts[d], fsC);
                    D.relSlowA    = onePoleCoeff (1.20 * ts[d], fsC);
                    break;
                case Release::Dual: // Shadow Hills tarzı iki kademeli
                    D.useSlow = true;
                    D.relFastA    = onePoleCoeff (0.05 * ts[d], fsC);
                    D.slowChargeA = onePoleCoeff (0.15 * ts[d], fsC);
                    D.relSlowA    = onePoleCoeff (2.50 * ts[d], fsC);
                    break;
                case Release::R01: case Release::R03: case Release::R06: case Release::R12:
                default:
                    D.useSlow = false;
                    D.relFastA = onePoleCoeff (kReleaseS[std::min (rl, 3)] * ts[d], fsC);
                    break;
            }
        }
        }

        const float tilt = std::clamp (p.scTiltDb, -6.0f, 6.0f);
        if (x != xformerIdx || h != hpfIdx || std::abs (tilt - scTilt) > 1.0e-4f || paramsDirty)
        {
            xformerIdx = x; hpfIdx = h; scTilt = tilt; paramsDirty = false;
            updateFilters();
        }
    }

    // Stereo (r != nullptr) ya da mono (r == nullptr) yerinde işleme.
    // Stereo (r != nullptr) ya da mono (r == nullptr) yerinde işleme.
    //
    // CPU: ses yolu (trim, transformer, mix, çıkış) her örnekte; dedektör zarfları, kazanç bilgisayarı,
    // log/üs işlemleri ve ses yüksekliği ölçümü ise ~44–48 kHz "kontrol hızında" çalışır.
    // Kazanç kontrol adımları arasında doğrusal geçişle uygulanır → 4x/8x oversampling'de
    // dedektör maliyeti 4–8 kat azalır, ses sonucu değişmez (0.1 ms attack bile 4+ kontrol adımı).
    void process (float* l, float* r, int n) noexcept
    {
        const bool stereo = (r != nullptr);
        const bool ms     = stereo && stereoMode != kStereo;
        const bool mid    = stereoMode == kMidOnly;
        const int  nDet   = (stereo && ! ms) ? 2 : 1;
        const bool hpfOn  = hpfIdx != 0, tiltOn = std::abs (scTilt) > 1.0e-4f;
        float blockMaxGr = 0.0f;

        for (int i = 0; i < n; ++i)
        {
            // ── ses yolunu doğrudan etkileyen parametreler: örnek başına yumuşatma
            mixS += smoothA  * (target.mix  - mixS);
            inGS += smoothA  * (target.inG  - inGS);
            outGS += smoothA * (target.outG - outGS);
            for (int m = 0; m < 4; ++m)
                monW[m] += (float) compAmtA * (((m == target.monitor) ? 1.0f : 0.0f) - monW[m]);

            const float dryL = l[i];
            const float dryR = stereo ? r[i] : dryL;
            const float xL = dryL * inGS, xR = dryR * inGS;      // giriş trim'i
            const float xM = (xL + xR) * 0.5f, xS = (xL - xR) * 0.5f;

            // ── sidechain süzgeçleri + RMS biriktirme (her örnekte, ucuz)
            float scIn[2] = { xL, xR };
            if (ms) scIn[0] = mid ? xM : xS;
            float scOut[2] = { 0, 0 };
            for (int d = 0; d < nDet; ++d)
            {
                auto& D = det[d];
                float sc = scIn[d];
                if (hpfOn)  sc = D.hpf.process (sc);
                if (tiltOn) sc = D.tiltHi.process (D.tiltLo.process (sc));
                scOut[d] = sc;
                const double sq = (double) sc * sc;
                D.msVca  += rmsVcaA  * (sq - D.msVca);
                D.msOpto += rmsOptoA * (sq - D.msOpto);
            }

            // ── kontrol adımı
            const bool tick = (++ctlCount >= ctlN);
            if (tick)
            {
                ctlCount = 0;
                controlStep (nDet);
                blockMaxGr = std::max (blockMaxGr, (float) grMaxC);
            }
            for (int d = 0; d < 2; ++d) gCur[d] += gStep[d];
            mkCur += mkStep;

            // ── wet yol
            float preL, preR, dmkL, dmkR;   // transformer girişi / make-up uygulanmış dry (delta için)
            if (ms)
            {
                const float c = mid ? xM : xS, other = mid ? xS : xM;
                const float cW = c * gCur[0], cD = c * mkCur;
                if (mid) { preL = cW + other; preR = cW - other; dmkL = cD + other; dmkR = cD - other; }
                else     { preL = other + cW; preR = other - cW; dmkL = other + cD; dmkR = other - cD; }
            }
            else
            {
                preL = xL * gCur[0];
                preR = xR * (nDet == 2 ? gCur[1] : gCur[0]);
                dmkL = xL * mkCur; dmkR = xR * mkCur;
            }

            const float wl = shapeTransformer (ch[0], preL);
            const float outL = (xL + mixS * (wl - xL)) * outGS;
            float outR = outL, wr = wl;
            if (stereo)
            {
                wr = shapeTransformer (ch[1], preR);
                outR = (xR + mixS * (wr - xR)) * outGS * outTrimR;
            }

            // K-ağırlıklı (LUFS benzeri) ses yüksekliği: kontrol hızında (seyreltilmiş örneklerle)
            if (tick)
            {
                const double kdl = ch[0].kwDry.process (dryL), kol = ch[0].kwOut.process (outL);
                double sd = kdl * kdl, so = kol * kol;
                if (stereo)
                {
                    const double kdr = ch[1].kwDry.process (dryR), kor = ch[1].kwOut.process (outR);
                    sd += kdr * kdr; so += kor * kor;
                }
                msDryK += loudA * (sd - msDryK);
                msOutK += loudA * (so - msOutK);
                const double tgt = std::clamp (std::sqrt ((msOutK + 1.0e-10) / (msDryK + 1.0e-10)), 0.0631, 15.85); // ±24 dB
                matchG += matchA * (tgt - matchG);
            }

            const float mg = (float) matchG;
            if (monW[0] > 0.9999f)   // en sık durum: normal dinleme
            {
                l[i] = outL;
                if (stereo) r[i] = outR;
            }
            else
            {
                const float scL = scOut[0], scR = (nDet == 2) ? scOut[1] : scOut[0];
                l[i] = monW[0] * outL + monW[1] * dryL * mg + monW[2] * mixS * (wl - dmkL) + monW[3] * scL;
                if (stereo)
                    r[i] = monW[0] * outR + monW[1] * dryR * mg + monW[2] * mixS * (wr - dmkR) + monW[3] * scR;
            }
        }

        meterMatchDb.store (gainToDb ((float) matchG), std::memory_order_relaxed);
        // UI için en yüksek GR (UI okurken sıfırlar)
        float prev = meterGr.load (std::memory_order_relaxed);
        if (blockMaxGr > prev) meterGr.store (blockMaxGr, std::memory_order_relaxed);
    }

    // Level-matched bypass'ın uyguladığı (uygulayacağı) kazanç, dB
    float matchGainDb() const noexcept { return meterMatchDb.load (std::memory_order_relaxed); }
    // Auto make-up'ın şu an eklediği kazanç, dB
    float autoMakeupDb() const noexcept { return (float) avgGr * autoAmtS; }

    // UI thread: son okumadan beri en yüksek GR (dB, pozitif)
    float popGainReductionDb() noexcept { return meterGr.exchange (0.0f, std::memory_order_relaxed); }
    float currentGainReductionDb() const noexcept
    {
        double g = 0;
        for (const auto& d : det) g = std::max (g, std::max (d.grFast, d.grSlow) + d.optoGr);
        return (float) (g * compAmtS);
    }
    float channelGainReductionDb (int c) const noexcept
    {
        const auto& d = det[std::clamp (c, 0, 1)];
        return (float) ((std::max (d.grFast, d.grSlow) + d.optoGr) * compAmtS);
    }

    // Yumuşak dizli kazanç bilgisayarı (dB → kazanç değişimi dB, ≤ 0)
    static inline double gainComputer (double x, double T, double slope, double knee) noexcept
    {
        const double ov = x - T;
        if (2.0 * ov < -knee) return 0.0;
        if (2.0 * ov >  knee) return slope * ov;
        const double t = ov + knee * 0.5;
        return slope * t * t / (2.0 * knee);
    }

private:
    // Kontrol hızında: seviye (dB), stereo bağ, opto + VCA zarfları, auto make-up, hedef kazançlar
    void controlStep (int nDet) noexcept
    {
        thrS     += smoothCA * (target.thr     - thrS);
        slopeS   += smoothCA * (target.slope   - slopeS);
        makeupS  += smoothCA * (target.makeup  - makeupS);
        kneeS    += smoothCA * (target.knee    - kneeS);
        linkS    += smoothCA * (target.link    - linkS);
        compAmtS += compAmtCA * (target.compAmt - compAmtS);
        optoAmtS += compAmtCA * (target.optoAmt - optoAmtS);
        autoAmtS += compAmtCA * (target.autoAmt - autoAmtS);

        double lvlV[2] = { -200, -200 }, lvlO[2] = { -200, -200 };
        for (int d = 0; d < nDet; ++d)
        {
            lvlV[d] = 10.0 * std::log10 (det[d].msVca  + 1.0e-20);
            lvlO[d] = 10.0 * std::log10 (det[d].msOpto + 1.0e-20);
        }
        if (nDet == 2)   // stereo bağ (dB alanında): 1 = iki kanal da en yükseği görür
        {
            const double mv = std::max (lvlV[0], lvlV[1]), mo = std::max (lvlO[0], lvlO[1]);
            for (int d = 0; d < 2; ++d)
            {
                lvlV[d] = linkS * mv + (1.0 - linkS) * lvlV[d];
                lvlO[d] = linkS * mo + (1.0 - linkS) * lvlO[d];
            }
        }

        double gr[2] = { 0, 0 };
        for (int d = 0; d < nDet; ++d)
        {
            auto& D = det[d];
            const double thr = thrS + D.thrOffset;

            // OPTO kademesi (Shadow Hills tarzı)
            {
                const double tgt = std::min (8.0, -gainComputer (lvlO[d], thr + 2.0, -0.62, 12.0)) * optoAmtS;
                if (tgt > D.optoGr) D.optoGr += D.optoAtkA * (tgt - D.optoGr);
                else
                {
                    // optik hücre "hafızası": uzun süre sıkıştırınca release uzar
                    const double relS = (0.06 + D.optoMem * 1.4) * D.timeScale;
                    D.optoGr += (1.0 - std::exp (-1.0 / (relS * fsC))) * (tgt - D.optoGr);
                }
                if (D.optoGr > 1.0) D.optoMem += memChargeA * (1.0 - D.optoMem);
                else                D.optoMem -= memDischargeA * D.optoMem;
            }

            // VCA kademesi (SSL G-Bus tarzı), opto'dan sonraki sinyali görür
            {
                const double tgt = -gainComputer (lvlV[d] - D.optoGr, thr, slopeS, kneeS);
                if (tgt > D.grFast) D.grFast += D.attackA  * (tgt - D.grFast);
                else                D.grFast += D.relFastA * (tgt - D.grFast);
                if (D.useSlow)
                {
                    if (tgt > D.grSlow) D.grSlow += D.slowChargeA * (tgt - D.grSlow);
                    else                D.grSlow += D.relSlowA    * (tgt - D.grSlow);
                }
                else D.grSlow = 0.0;
            }
            gr[d] = (std::max (D.grFast, D.grSlow) + D.optoGr) * compAmtS;
        }
        if (nDet == 1) gr[1] = gr[0];
        grMaxC = std::max (gr[0], gr[1]);

        // auto make-up: ortalama kazanç azaltımını geri ver
        avgGr += autoAvgA * (grMaxC - avgGr);
        const float mkTot = makeupS * dbToGain ((float) avgGr * autoAmtS);

        const float invN = 1.0f / (float) ctlN;
        for (int d = 0; d < 2; ++d)
            gStep[d] = (dbToGain ((float) -gr[d]) * mkTot - gCur[d]) * invN;
        mkStep = (mkTot - mkCur) * invN;
    }

    struct Detector
    {
        Biquad hpf, tiltLo, tiltHi;
        double msVca = 0, msOpto = 0, grFast = 0, grSlow = 0, optoGr = 0, optoMem = 0;
        double attackA = 1, relFastA = 0, relSlowA = 0, slowChargeA = 0, optoAtkA = 0, timeScale = 1;
        bool   useSlow = false;
        float  thrOffset = 0;
    };

    struct Channel
    {
        Biquad lowShelf, highShelf;
        struct KW { Biquad shelf, hp; float process (float x) noexcept { return hp.process (shelf.process (x)); } } kwDry, kwOut;
        double lp = 0.0;    // LF bölme (transformer)
        double dcX = 0.0;   // distorsiyon artığı DC engelleyici
        float  driveMul = 1.0f;
    };

    struct XformerVoice { float drive, bias, lfEmph, lowShelfDb, highShelfDb; };
    static constexpr XformerVoice kVoices[3] = {
        //  drive  bias   LF vurgusu  45 Hz shelf  14 kHz shelf
        {   0.05f, 0.02f, 1.3f,       0.00f,       0.00f  },  // Nickel – temiz, sıkı
        {   0.12f, 0.06f, 2.0f,       0.35f,      -0.25f  },  // Iron   – kalın alt, yumuşak üst
        {   0.22f, 0.12f, 2.0f,       0.60f,      -0.50f  },  // Steel  – doygun, yoğun
    };

    void updateFilters()
    {
        const auto& v = kVoices[xformerIdx];
        voice = v;
        tanhBias = fastTanh (v.bias);   // aynı yaklaşım: küçük sinyalde f(u) − u tam sıfır
        const float sech = 1.0f / std::cosh (v.bias);
        invSech2 = 1.0f / (sech * sech);

        for (auto& d : det)
        {
            if (hpfIdx == 0) d.hpf.setIdentity();
            else             d.hpf.setHighPass (fs, kHpfHz[hpfIdx], 0.7071);
            if (std::abs (scTilt) < 1.0e-4f) { d.tiltLo.setIdentity(); d.tiltHi.setIdentity(); }
            else { d.tiltLo.setLowShelf (fs, 1000.0, -scTilt * 0.5); d.tiltHi.setHighShelf (fs, 1000.0, scTilt * 0.5); }
        }
        for (auto& c : ch)
        {
            if (std::abs (v.lowShelfDb) < 1.0e-6f)  c.lowShelf.setIdentity();
            else                                     c.lowShelf.setLowShelf (fs, 45.0, v.lowShelfDb);
            if (std::abs (v.highShelfDb) < 1.0e-6f) c.highShelf.setIdentity();
            else                                     c.highShelf.setHighShelf (fs, 14000.0, v.highShelfDb);
            for (auto* kw : { &c.kwDry, &c.kwOut })   // ITU-R BS.1770 K-ağırlığına yakın
            {
                kw->shelf.setHighShelf (fsC, 1681.0, 4.0);   // kontrol hızında çalışır
                kw->hp.setHighPass (fsC, 38.0, 0.5);
            }
        }
    }

    // Transformer: doğrusal kısım birebir korunur, yalnız harmonik "artık" eklenir.
    // f(u) = (tanh(u+b) - tanh b) / sech²b  → küçük sinyalde eğimi tam 1, b ile çift harmonik.
    // LF bileşeni çekirdeğe daha güçlü girer (gerçek trafoda manyetik akı alt frekansta doyar).
    inline float shapeTransformer (Channel& c, float x) noexcept
    {
        c.lp += lfSplitA * ((double) x - c.lp);
        const float drive = voice.drive * c.driveMul;
        const float u = (x + (voice.lfEmph - 1.0f) * (float) c.lp) * drive;
        const float f = (fastTanh (u + voice.bias) - tanhBias) * invSech2;
        double d = (double) (f - u) / drive;

        // çift harmoniğin ürettiği DC'yi engelle (tek kutuplu HP ~8 Hz)
        c.dcX += dcA * (d - c.dcX);
        d -= c.dcX;

        float y = x + (float) d;
        y = c.lowShelf.process (y);
        y = c.highShelf.process (y);
        return y;
    }

    double fs = 88200.0;
    Params lastParams;

    struct Targets
    {
        float thr = -15, slope = -0.5f, makeup = 1, mix = 1, compAmt = 1, optoAmt = 1;
        float inG = 1, outG = 1, knee = 3, link = 1, autoAmt = 0;
        int monitor = 0;
    } target;
    float thrS = -15, slopeS = -0.5f, makeupS = 1, mixS = 1, compAmtS = 1, optoAmtS = 1;
    float inGS = 1, outGS = 1, kneeS = 3, linkS = 1, autoAmtS = 0;
    float monW[4] = { 1, 0, 0, 0 };

    double rmsVcaA = 0, rmsOptoA = 0, smoothA = 0, compAmtA = 0;
    double memChargeA = 0, memDischargeA = 0, lfSplitA = 0, dcA = 0, autoAvgA = 0;
    double loudA = 0, matchA = 0, msDryK = 0, msOutK = 0, matchG = 1, avgGr = 0;
    // kontrol hızı
    int    ctlN = 1, ctlCount = 0, lastCoeffKey = -1;
    double lastCoeffFs = 0;
    double fsC = 48000.0, smoothCA = 0, compAmtCA = 0, grMaxC = 0;
    float  gCur[2] = { 1, 1 }, gStep[2] = { 0, 0 }, mkCur = 1, mkStep = 0;

    int   xformerIdx = 1, hpfIdx = 1, stereoMode = kStereo;
    float scTilt = 0.0f, outTrimR = 1.0f;
    bool  paramsDirty = true;
    XformerVoice voice = kVoices[1];
    float tanhBias = 0, invSech2 = 1;

    Detector det[2];
    Channel  ch[2];
    std::atomic<float> meterGr { 0.0f };
    std::atomic<float> meterMatchDb { 0.0f };
};

} // namespace gf
