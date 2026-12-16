// Glue-Forge – Instagram story tanıtım videosu üreticisi (1080×1920, 30 fps, 9 sahne × 5 s).
// Görüntülerdeki plugin gerçek: işlemci müziği işler, editör her karede yeniden çizilir.
//
//   promo audio <music.wav> <out.wav>          müziği Glue-Forge'dan geçir
//   promo scene <k> <music.wav>  > raw.bgra    k. sahneyi ham kare akışı olarak yaz (ffmpeg'e)
//   promo frame <k> <saniye> <music.wav> <out.png>   tek kare önizleme
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "ui/GlueUI.h"
#include <cstdio>

using namespace juce;

static constexpr int W = 1080, H = 1920, FPS = 30, SR = 48000;
static constexpr float SCENE_LEN = 5.0f;
static constexpr float S = 2.0f;                         // editör çizim ölçeği (yakın planlar keskin olsun)
static constexpr int CW = GlueForgeAudioProcessorEditor::kContentW, CH = GlueForgeAudioProcessorEditor::kContentH;

static const Colour bgDark  { 0xff0d0d0c };
static const Colour cream   { 0xffece6d6 };
static const Colour dimTx   { 0xffa8a296 };
static const Colour amber   { 0xffffb12e };

// ─────────────────────────── yardımcılar ───────────────────────────
static float clamp01 (float x) { return jlimit (0.0f, 1.0f, x); }
static float easeOut (float x) { x = clamp01 (x); return 1.0f - std::pow (1.0f - x, 3.0f); }
static float easeInOut (float x) { x = clamp01 (x); return x < 0.5f ? 4 * x * x * x : 1 - std::pow (-2 * x + 2, 3.0f) / 2; }
static float ramp (float t, float t0, float d) { return easeOut ((t - t0) / d); }
static Rectangle<float> lerpR (Rectangle<float> a, Rectangle<float> b, float k)
{
    return { a.getX() + (b.getX() - a.getX()) * k, a.getY() + (b.getY() - a.getY()) * k,
             a.getWidth() + (b.getWidth() - a.getWidth()) * k, a.getHeight() + (b.getHeight() - a.getHeight()) * k };
}

static Font fBold (float pt, float k = 0.04f) { return gfui::Fonts::labelBold (pt, k); }
static Font fSemi (float pt, float k = 0.02f) { return gfui::Fonts::label (pt, k); }
static Font fBrand (float pt, float k = 0.03f) { return gfui::Fonts::brand (pt, k); }

// Harf aralığının sondaki boşluğunu yok sayarak gerçek mürekkep sınırına göre ortalanmış yazı
static void textC (Graphics& g, const String& s, const Font& f, Colour c, float cx, float baseline, float alpha = 1.0f)
{
    if (alpha <= 0.001f) return;
    GlyphArrangement ga; ga.addLineOfText (f, s, 0, 0);
    const auto ink = ga.getBoundingBox (0, -1, true);
    ga.moveRangeOfGlyphs (0, -1, cx - ink.getCentreX(), baseline);
    g.setColour (Colours::black.withAlpha (0.45f * alpha));
    { Graphics::ScopedSaveState ss (g); g.addTransform (AffineTransform::translation (0, 3)); ga.draw (g); }
    g.setColour (c.withMultipliedAlpha (alpha));
    ga.draw (g);
}
static float textW (const String& s, const Font& f)
{
    GlyphArrangement ga; ga.addLineOfText (f, s, 0, 0); return ga.getBoundingBox (0, -1, true).getWidth();
}

// Satırlara bölünmüş, ortalanmış gövde yazısı
static void paragraphC (Graphics& g, const String& s, const Font& f, Colour c, float cx, float y, float maxW, float lineH, float alpha)
{
    StringArray words; words.addTokens (s, " ", ""); String line; float yy = y;
    for (int i = 0; i < words.size(); ++i)
    {
        const String trial = line.isEmpty() ? words[i] : line + " " + words[i];
        if (textW (trial, f) > maxW && line.isNotEmpty()) { textC (g, line, f, c, cx, yy, alpha); yy += lineH; line = words[i]; }
        else line = trial;
    }
    if (line.isNotEmpty()) textC (g, line, f, c, cx, yy, alpha);
}

// Başlık bloğu: üstte amber küçük etiket, büyük başlık, alt çizgi, açıklama
static void titleBlock (Graphics& g, float t, const String& kicker, const String& heading, const String& sub, float y = 330.0f)
{
    const float a1 = ramp (t, 0.10f, 0.5f), a2 = ramp (t, 0.22f, 0.55f), a3 = ramp (t, 0.45f, 0.6f);
    textC (g, kicker, fSemi (25, 0.38f), amber, W * 0.5f, y + (1 - a1) * 18, a1);
    textC (g, heading, fBold (66, 0.05f), cream, W * 0.5f, y + 78 + (1 - a2) * 24, a2);
    const float lw = 140.0f * easeOut ((t - 0.4f) / 0.6f);
    g.setColour (amber.withAlpha (0.9f * a2)); g.fillRoundedRectangle (W * 0.5f - lw * 0.5f, y + 104, lw, 4, 2);
    paragraphC (g, sub, fSemi (35, 0.01f), dimTx, W * 0.5f, y + 160 + (1 - a3) * 16, 900, 46, a3);
}

// Etiket kapsülü
static void chip (Graphics& g, Rectangle<float> r, const String& top, const String& bottom, float alpha, bool active = false)
{
    if (alpha <= 0.001f) return;
    Path p; p.addRoundedRectangle (r, 18);
    g.setColour (Colour (0xff1d1c1a).withAlpha (0.92f * alpha)); g.fillPath (p);
    g.setColour ((active ? amber : Colour (0xff4a4740)).withAlpha (alpha)); g.strokePath (p, PathStrokeType (active ? 2.5f : 1.5f));
    textC (g, top, fBold (30, 0.12f), active ? amber : cream, r.getCentreX(), r.getY() + 46, alpha);
    if (bottom.isNotEmpty()) textC (g, bottom, fSemi (26, 0.02f), dimTx, r.getCentreX(), r.getY() + 84, alpha);
}

// ─────────────────────────── arka plan ───────────────────────────
static Image makeBackground()
{
    Image img (Image::ARGB, W, H, true);
    Graphics g (img);
    ColourGradient bg (Colour (0xff1b1a18), W * 0.5f, H * 0.42f, bgDark, W * 0.5f, H * 1.05f, true);
    g.setGradientFill (bg); g.fillAll();
    // ince yatay fırça dokusu
    Random r (3);
    for (int y = 0; y < H; y += 2)
    { g.setColour (Colours::white.withAlpha (r.nextFloat() * 0.018f)); g.drawHorizontalLine (y, 0, (float) W); }
    // kenar karartma
    ColourGradient vig (Colours::transparentBlack, W * 0.5f, H * 0.5f, Colours::black.withAlpha (0.65f), W * 0.5f, H * 1.15f, true);
    g.setGradientFill (vig); g.fillAll();
    return img;
}

static Image makeGrain (int seed)
{
    Image img (Image::ARGB, W / 2, H / 2, true);
    Image::BitmapData bd (img, Image::BitmapData::writeOnly);
    Random r (seed);
    for (int y = 0; y < img.getHeight(); ++y)
        for (int x = 0; x < img.getWidth(); ++x)
        {
            const uint8 v = (uint8) r.nextInt (256);
            bd.setPixelColour (x, y, Colour (v, v, v).withAlpha ((uint8) 9));
        }
    return img;
}

// ─────────────────────────── sahne ortamı ───────────────────────────
struct Stage
{
    AudioBuffer<float>& music;
    std::unique_ptr<GlueForgeAudioProcessor> proc;
    std::unique_ptr<GlueForgeAudioProcessorEditor> ed;
    Image snap, bg; Image grain[4];
    int pos = 0;   // müzik örnek konumu

    explicit Stage (AudioBuffer<float>& m) : music (m) { bg = makeBackground(); for (int i = 0; i < 4; ++i) grain[i] = makeGrain (i + 1); }

    void fresh()
    {
        ed.reset(); proc = std::make_unique<GlueForgeAudioProcessor>();
        proc->setPlayConfigDetails (2, 2, SR, 800); proc->prepareToPlay (SR, 800);
        ed.reset (dynamic_cast<GlueForgeAudioProcessorEditor*> (proc->createEditor()));
        ed->setSize (roundToInt (CW * S), roundToInt (CH * S));
        ed->setVisible (true);
    }
    void set (const char* id, float plain)
    {
        auto* p = proc->apvts.getParameter (id);
        p->setValueNotifyingHost (p->convertTo0to1 (plain));
    }
    void click (const String& text)
    {
        std::function<bool (Component&)> rec = [&] (Component& c) {
            for (auto* ch : c.getChildren())
            {
                if (auto* b = dynamic_cast<Button*> (ch); b != nullptr && b->getButtonText() == text && b->isVisible() && b->getParentComponent()->isVisible()) { b->triggerClick(); return true; }
                if (rec (*ch)) return true;
            }
            return false;
        };
        rec (*ed);
        MessageManager::getInstance()->runDispatchLoopUntil (2);
    }
    // 1/30 s müzik işle, ibreleri 60 Hz'de güncelle
    void advance (int frames = 1)
    {
        MidiBuffer m;
        for (int f = 0; f < frames * 2; ++f)
        {
            AudioBuffer<float> b (2, 800);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < 800; ++i)
                    b.setSample (c, i, music.getSample (c, (pos + i) % music.getNumSamples()));
            pos += 800;
            proc->processBlock (b, m);
            ed->updateMeters();
        }
    }
    void preroll (float sceneStart, float seconds = 1.2f)
    {
        pos = std::max (0, (int) ((sceneStart - seconds) * SR));
        const int frames = (int) ((sceneStart * SR - pos) / 1600);
        advance (frames);
        pos = (int) (sceneStart * SR);
    }
    void capture() { snap = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f); }

    // içerik koordinatlarında (1360×524) bir bölgeyi tuvalde bir dikdörtgene çiz
    void drawPlugin (Graphics& g, Rectangle<float> src, Rectangle<float> dst, float alpha, float radius = 22.0f)
    {
        if (alpha <= 0.001f) return;
        Path clip; clip.addRoundedRectangle (dst, radius);
        DropShadow (Colours::black.withAlpha (0.75f * alpha), 60, { 0, 24 }).drawForPath (g, clip);
        Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (clip);
        g.setOpacity (alpha);
        g.setImageResamplingQuality (Graphics::highResamplingQuality);
        const auto sp = src * S;
        g.drawImage (snap, dst.getX(), dst.getY(), dst.getWidth(), dst.getHeight(),
                     roundToInt (sp.getX()), roundToInt (sp.getY()), roundToInt (sp.getWidth()), roundToInt (sp.getHeight()));
        g.setOpacity (1.0f);
        g.setColour (Colours::white.withAlpha (0.10f * alpha)); g.strokePath (clip, PathStrokeType (1.5f));
    }
    static Point<float> mapPt (Rectangle<float> src, Rectangle<float> dst, Point<float> p)
    {
        return { dst.getX() + (p.x - src.getX()) * dst.getWidth() / src.getWidth(),
                 dst.getY() + (p.y - src.getY()) * dst.getHeight() / src.getHeight() };
    }
    // bir kontrolün etrafında nabız gibi atan amber halka
    static void ring (Graphics& g, Rectangle<float> src, Rectangle<float> dst, Point<float> c, float rLogical, float t, float alpha)
    {
        if (alpha <= 0.001f) return;
        const auto p = mapPt (src, dst, c);
        const float R = rLogical * dst.getWidth() / src.getWidth();
        const float pulse = 0.5f + 0.5f * std::sin (t * 6.0f);
        for (int k = 0; k < 3; ++k)
        {
            const float rr = R + 6 + k * 7 + pulse * 4;
            g.setColour (amber.withAlpha ((0.55f - k * 0.17f) * alpha));
            g.drawEllipse (p.x - rr, p.y - rr, rr * 2, rr * 2, 3.0f - k * 0.8f);
        }
    }
    void finishFrame (Graphics& g, int frameIndex, float sceneT, bool fadeIn = true)
    {
        g.setOpacity (1.0f);
        g.drawImage (grain[frameIndex % 4], Rectangle<float> (0, -100, (float) W, (float) H + 200));
        if (fadeIn && sceneT < 0.3f)
        { g.setColour (Colours::black.withAlpha (1.0f - easeOut (sceneT / 0.3f))); g.fillAll(); }
    }
};

// içerik koordinatlarında önemli yerler (şerit 44 px yüksek; panel 44'ten başlar)
namespace L
{
    const Rectangle<float> full { 0, 0, (float) CW, (float) CH };
    const Rectangle<float> panel { 0, 44, (float) CW, 480 };
    const Rectangle<float> nameplate { 92, 78, 251, 96 };
    const Point<float> optoC { 186, 232 }, compC { 266, 243 }, modeC { 360, 232 }, meterC { 905, 176 }, xfC { 1074, 134 }, hpfC { 1202, 134 };
    inline Point<float> bigC (int i) { return { 290.0f + i * 156.0f, 402 }; }
}

// ─────────────────────────── sahneler ───────────────────────────
static void sceneDraw (Stage& st, int k, int f, Graphics& g)
{
    const float t = f / (float) FPS;
    g.drawImage (st.bg, Rectangle<float> (0, 0, (float) W, (float) H));
    const float cx = W * 0.5f;
    g.addTransform (AffineTransform::translation (0, 70));   // içerik dikeyde ortalı (story güvenli alanı)

    switch (k)
    {
        case 0:   // açılış: isim plakası → tüm panel
        {
            textC (g, "BEATOLOG AUDIO", fSemi (30, 0.5f), amber, cx, 470, ramp (t, 0.3f, 0.8f));
            const float zoomOut = easeInOut ((t - 3.6f) / 1.3f);
            const auto plateSrc = L::nameplate.expanded (26, 18);
            const auto plateDst = Rectangle<float> (60, 640, 960, 960 * plateSrc.getHeight() / plateSrc.getWidth());
            const auto fullDst = Rectangle<float> (30, 700, 1020, 1020.0f * CH / CW);
            const float a = ramp (t, 0.6f, 0.9f);
            const float s0 = 1.0f + 0.06f * (1 - easeOut ((t - 0.6f) / 2.5f));
            auto dst = plateDst.withSizeKeepingCentre (plateDst.getWidth() * s0, plateDst.getHeight() * s0);
            st.drawPlugin (g, lerpR (plateSrc, L::full, zoomOut), lerpR (dst, fullDst, zoomOut), a, 22);
            const float b = ramp (t, 1.9f, 0.7f) * (1 - easeOut ((t - 3.5f) / 0.5f));
            textC (g, "MASTERING BUS COMPRESSOR", fSemi (34, 0.3f), cream, cx, 1150, b);
            textC (g, String::fromUTF8 ("Mix'i tek bir bütün gibi yapıştırır."), fSemi (40, 0.01f), dimTx, cx, 1230, ramp (t, 2.5f, 0.7f) * (1 - easeOut ((t - 3.5f) / 0.5f)));
            st.finishFrame (g, f, t, false);
            if (t < 0.5f) { g.setColour (Colours::black.withAlpha (1 - easeOut (t / 0.5f))); g.fillAll(); }
            break;
        }
        case 1:   // iki efsaneden ilham
        {
            titleBlock (g, t, String::fromUTF8 ("İKİ EFSANEDEN İLHAM"), "SSL G-BUS + SHADOW HILLS",
                        String::fromUTF8 ("VCA'nın sıkı yapıştırıcılığı, optik kademenin yumuşaklığı ve trafo rengi tek cihazda."));
            const float push = 1.0f + 0.05f * easeInOut (t / 5.0f);
            const auto dst = Rectangle<float> (30, 720, 1020, 1020.0f * CH / CW).withSizeKeepingCentre (1020 * push, 1020.0f * CH / CW * push);
            st.drawPlugin (g, L::full, dst, 1.0f);
            const float c1 = ramp (t, 1.4f, 0.6f), c2 = ramp (t, 1.8f, 0.6f);
            chip (g, { 60, 1210 + (1 - c1) * 30, 465, 112 }, "SSL G-BUS", String::fromUTF8 ("sıkı VCA · yapıştırıcı"), c1);
            chip (g, { 555, 1210 + (1 - c2) * 30, 465, 112 }, "SHADOW HILLS", String::fromUTF8 ("opto · trafo rengi"), c2);
            st.finishFrame (g, f, t);
            break;
        }
        case 2:   // opto → VCA → trafo
        {
            titleBlock (g, t, "SES MOTORU", String::fromUTF8 ("ÖNCE OPTO, SONRA VCA"),
                        String::fromUTF8 ("Programa göre nefes alan iki kademeli sıkıştırma."));
            const auto src = Rectangle<float> (80, 66, 800, 252);
            const auto dst = Rectangle<float> (40, 690, 1000, 1000 * 252 / 800.0f);
            st.drawPlugin (g, src, dst, 1.0f);
            const bool optoOn = st.proc->apvts.getRawParameterValue (ParamIDs::opto)->load() > 0.5f;
            Stage::ring (g, src, dst, L::optoC, 40, t, (t > 1.0f && t < 3.6f) ? 1.0f : 0.0f);
            // akış şeması
            const char* names[] = { "OPTO", "VCA", "TRAFO" };
            const char* subs[]  = { "optik kademe", "SSL tarzı", "Ni · Fe · St" };
            const float y = 1240, bw = 250, gap = 75, x0 = cx - (3 * bw + 2 * gap) * 0.5f;
            const float appear = ramp (t, 0.8f, 0.6f);
            const float pulse = std::fmod (t * 0.9f, 1.0f);
            for (int i = 0; i < 3; ++i)
            {
                const float x = x0 + i * (bw + gap);
                const bool active = (i == 0 && optoOn) || (i == 1) || (i == 2);
                const bool dim = (i == 0 && ! optoOn);
                chip (g, { x, y, bw, 112 }, names[i], dim ? String::fromUTF8 ("devre dışı") : String::fromUTF8 (subs[i]), appear * (dim ? 0.45f : 1.0f),
                      active && std::abs (pulse * 3 - (i + 0.5f)) < 0.6f);
                if (i < 2)
                {
                    const float ax = x + bw + 12, ay = y + 56;
                    g.setColour (amber.withAlpha (0.8f * appear));
                    g.drawArrow ({ ax, ay, ax + gap - 24, ay }, 3.0f, 16, 14);
                }
            }
            const float dotX = x0 + pulse * (3 * bw + 2 * gap);
            g.setColour (amber.withAlpha (appear)); g.fillEllipse (dotX - 7, y + 128, 14, 14);
            textC (g, optoOn ? String::fromUTF8 ("OPTO AÇIK · yumuşak ön sıkıştırma") : String::fromUTF8 ("OPTO KAPALI · yalnız VCA"),
                   fSemi (30, 0.12f), optoOn ? amber : dimTx, cx, 1440, appear);
            st.finishFrame (g, f, t);
            break;
        }
        case 3:   // trafo karakterleri
        {
            titleBlock (g, t, String::fromUTF8 ("TRAFO KATI"), String::fromUTF8 ("ÜÇ TRAFO, ÜÇ KARAKTER"),
                        String::fromUTF8 ("Alt frekansta daha çok doyan, gerçekçi harmonik yapı."));
            const auto src = Rectangle<float> (975, 66, 320, 150);
            const auto dst = Rectangle<float> (90, 690, 900, 900 * 150 / 320.0f);
            st.drawPlugin (g, src, dst, 1.0f);
            const int xf = roundToInt (st.proc->apvts.getRawParameterValue (ParamIDs::transformer)->load());
            Stage::ring (g, src, dst, L::xfC, 30, t, ramp (t, 0.4f, 0.4f));
            const char* nm[] = { "NICKEL", "IRON", "STEEL" };
            const char* ds[] = { "temiz, sıkı", "kalın alt", "doygun, yoğun" };
            const char* thd[] = { "%0,04", "%0,69", "%2,4" };
            const float h[] = { 0.18f, 0.55f, 1.0f };
            const float base = 1530, maxH = 260, bw = 220, gap = 70, x0 = cx - (3 * bw + 2 * gap) * 0.5f;
            const float a = ramp (t, 0.7f, 0.6f);
            for (int i = 0; i < 3; ++i)
            {
                const float x = x0 + i * (bw + gap);
                const float grow = easeOut ((t - 0.9f - i * 0.15f) / 0.8f);
                const float bh = maxH * h[i] * grow;
                const bool act = (i == xf);
                ColourGradient bar ((act ? amber : Colour (0xff6b665c)).withAlpha (a), x, base - bh, (act ? Colour (0xffb86800) : Colour (0xff3a3833)).withAlpha (a), x, base, false);
                g.setGradientFill (bar); g.fillRoundedRectangle (x + 40, base - bh, bw - 80, bh, 8);
                textC (g, thd[i], fBold (34, 0.04f), act ? amber : cream, x + bw * 0.5f, base - bh - 16, a * grow);
                textC (g, nm[i], fBold (34, 0.16f), act ? amber : cream, x + bw * 0.5f, base + 52, a);
                textC (g, String::fromUTF8 (ds[i]), fSemi (28), dimTx, x + bw * 0.5f, base + 90, a);
            }
            textC (g, "THD, 50 Hz, -6 dBFS", fSemi (22, 0.2f), dimTx.withAlpha (0.7f), cx, 1690, a);
            st.finishFrame (g, f, t);
            break;
        }
        case 4:   // kontroller
        {
            titleBlock (g, t, "KONTROLLER", String::fromUTF8 ("SADE VE HIZLI"),
                        String::fromUTF8 ("SSL mantığında az düğme, mastering için ince ayar."));
            const float pan = easeInOut ((t - 0.2f) / 4.6f);
            const auto src = lerpR ({ 80, 318, 640, 176 }, { 640, 318, 640, 176 }, pan);
            const auto dst = Rectangle<float> (40, 700, 1000, 1000 * 176 / 640.0f);
            st.drawPlugin (g, src, dst, 1.0f);
            const int focus = jlimit (0, 5, (int) (pan * 6.0f));
            Stage::ring (g, src, dst, L::bigC (focus), 44, t, 0.9f);
            const char* items[] = { "THRESHOLD", "RATIO  1.5 · 2 · 4 · 10", "ATTACK  0.1 – 30 ms", "RELEASE  AUTO · DUAL", "MAKE-UP", "MIX  paralel sıkıştırma" };
            for (int i = 0; i < 6; ++i)
            {
                const float a = ramp (t, 0.6f + i * 0.12f, 0.5f);
                const bool act = i == focus;
                textC (g, String::fromUTF8 (items[i]), fBold (36, 0.1f), act ? amber : cream.withAlpha (0.75f), cx, 1180 + i * 62 + (1 - a) * 12, a);
            }
            st.finishFrame (g, f, t);
            break;
        }
        case 5:   // M/S
        {
            titleBlock (g, t, "STEREO", "M/S VE STEREO LINK",
                        String::fromUTF8 ("İstersen yalnız Mid'i, istersen yalnız Side'ı sıkıştır."));
            const auto src = Rectangle<float> (292, 66, 680, 252);
            const auto dst = Rectangle<float> (40, 690, 1000, 1000 * 252 / 680.0f);
            st.drawPlugin (g, src, dst, 1.0f);
            const int mode = roundToInt (st.proc->apvts.getRawParameterValue (ParamIDs::stereoMode)->load());
            const int meter = roundToInt (st.proc->apvts.getRawParameterValue (ParamIDs::meterMode)->load());
            Stage::ring (g, src, dst, L::modeC, 24, t, t < 3.4f ? ramp (t, 0.5f, 0.4f) : 0.0f);
            Stage::ring (g, src, dst, L::meterC, 24, t, t >= 3.4f ? 1.0f : 0.0f);
            const char* modes[] = { "ST · tüm stereo", "MID · vokal, bas, kick", "SIDE · yalnız yanlar" };
            const float a = ramp (t, 0.8f, 0.5f);
            for (int i = 0; i < 3; ++i)
                chip (g, { 90.0f, 1170.0f + i * 132, 900, 112 }, String::fromUTF8 (modes[i]).upToFirstOccurrenceOf (" ", false, false),
                      String::fromUTF8 (modes[i]).fromFirstOccurrenceOf (String::fromUTF8 ("· "), false, false), a * (i == mode ? 1.0f : 0.5f), i == mode);
            const char* meters[] = { "GR", "IN", "OUT" };
            textC (g, String::fromUTF8 ("VU: ") + meters[meter] + String::fromUTF8 (meter == 0 ? " · kazanç azaltımı" : (meter == 1 ? " · giriş seviyesi" : " · çıkış seviyesi")),
                   fSemi (30, 0.12f), meter == 0 ? dimTx : amber, cx, 1610, ramp (t, 1.0f, 0.5f));
            st.finishFrame (g, f, t);
            break;
        }
        case 6:   // karşılaştırma araçları
        {
            titleBlock (g, t, String::fromUTF8 ("İŞ AKIŞI"), String::fromUTF8 ("DÜRÜST KARŞILAŞTIRMA"),
                        String::fromUTF8 ("Aynı ses yüksekliğinde bypass, yalnız farkı dinleme, A/B ve presetler."));
            const auto s1 = Rectangle<float> (62, 0, 620, 44), s2 = Rectangle<float> (812, 0, 548, 44);
            const auto d1 = Rectangle<float> (40, 700, 1000, 1000 * 44 / 620.0f);
            const auto d2 = Rectangle<float> (40, 840, 1000, 1000 * 44 / 548.0f);
            st.drawPlugin (g, s1, d1, ramp (t, 0.2f, 0.4f), 14);
            st.drawPlugin (g, s2, d2, ramp (t, 0.35f, 0.4f), 14);
            st.drawPlugin (g, L::panel, { 90, 1060, 900, 900 * 480 / 1360.0f }, ramp (t, 0.5f, 0.5f), 16);
            const int mode = st.proc->getMonitorMode();
            String line = t < 2.6f ? String::fromUTF8 ("Fabrika ve kullanıcı presetleri") : (t < 3.3f ? String::fromUTF8 ("A/B: iki ayar arasında anında geçiş")
                          : (mode == 1 ? String::fromUTF8 ("Matched Bypass: aynı yükseklikte, adil karşılaştırma") : String::fromUTF8 ("Delta: yalnız kompresörün değiştirdiğini dinle")));
            textC (g, line, fSemi (34, 0.02f), amber, cx, 1470, ramp (t, 0.6f, 0.4f));
            st.finishFrame (g, f, t);
            break;
        }
        case 7:   // servis sayfası
        {
            titleBlock (g, t, String::fromUTF8 ("SERVİS SAYFASI"), String::fromUTF8 ("DETAYLAR ELİNİN ALTINDA"),
                        String::fromUTF8 ("Character, Stereo Link, SC Tilt, Auto Make-Up ve 8x'e kadar oversampling."));
            const float z = easeInOut ((t - 1.0f) / 1.2f);
            const float pan = easeInOut ((t - 2.2f) / 2.6f);
            const auto zoomSrc = lerpR (Rectangle<float> (130, 170, 620, 180), Rectangle<float> (620, 170, 620, 180), pan);
            const auto src = lerpR (L::full, zoomSrc, z);
            const auto dstFull = Rectangle<float> (30, 720, 1020, 1020.0f * CH / CW);
            const auto dstZoom = Rectangle<float> (40, 720, 1000, 1000 * 180 / 620.0f);
            const auto dst = lerpR (dstFull, dstZoom, z);
            st.drawPlugin (g, src, dst, 1.0f);
            const char* items[] = { "CHARACTER  ·  SSL sert ↔ Shadow yumuşak", "SC TILT  ·  dedektör eğimi", "OVERSAMPLING  ·  OFF / 2x / 4x / 8x" };
            for (int i = 0; i < 3; ++i)
            {
                const float a = ramp (t, 2.4f + i * 0.4f, 0.5f);
                textC (g, String::fromUTF8 (items[i]).replace (String::fromUTF8 ("↔"), "/"), fBold (34, 0.06f), i == jlimit (0, 2, (int) ((t - 2.4f) / 0.9f)) ? amber : cream, cx, 1150 + i * 70, a);
            }
            st.finishFrame (g, f, t);
            break;
        }
        case 8:   // kapanış
        {
            const float a = ramp (t, 0.2f, 0.9f);
            textC (g, "Glue-Forge", fBrand (120, 0.02f), cream, cx, 560 + (1 - a) * 30, a);
            textC (g, "MASTERING BUS COMPRESSOR", fSemi (32, 0.32f), amber, cx, 640, ramp (t, 0.6f, 0.8f));
            const float pa = ramp (t, 0.5f, 1.0f);
            const float s = 1.0f + 0.03f * easeInOut (t / 5.0f);
            st.drawPlugin (g, L::full, Rectangle<float> (30, 780, 1020, 1020.0f * CH / CW).withSizeKeepingCentre (1020 * s, 1020.0f * CH / CW * s), pa);
            textC (g, "BEATOLOG AUDIO", fBold (38, 0.42f), cream, cx, 1330, ramp (t, 1.4f, 0.8f));
            textC (g, String::fromUTF8 ("AU  ·  VST3  ·  CLAP  ·  macOS"), fSemi (28, 0.25f), dimTx, cx, 1395, ramp (t, 1.8f, 0.8f));
            st.finishFrame (g, f, t);
            if (t > 4.2f) { g.setColour (Colours::black.withAlpha (easeInOut ((t - 4.2f) / 0.8f))); g.fillAll(); }
            break;
        }
        default: break;
    }
}

// sahne başlangıç ayarları + kareye göre otomasyon
static void sceneSetup (Stage& st, int k)
{
    st.fresh();
    st.set (ParamIDs::threshold, -9.0f); st.set (ParamIDs::makeup, 2.0f);
    if (k == 3) st.set (ParamIDs::transformer, 0);
    if (k == 4) { st.set (ParamIDs::threshold, -4.0f); st.set (ParamIDs::ratio, 0); st.set (ParamIDs::attack, 2); st.set (ParamIDs::release, 3); }
    if (k == 7) st.click ("SETUP");
}

static void sceneAutomate (Stage& st, int k, int f)
{
    const float t = f / (float) FPS;
    auto at = [&] (float when) { return f == roundToInt (when * FPS); };
    switch (k)
    {
        case 1: st.set (ParamIDs::threshold, -9.0f - 3.0f * easeInOut (t / 5.0f)); break;
        case 2: if (at (1.3f)) st.set (ParamIDs::opto, 0); if (at (3.0f)) st.set (ParamIDs::opto, 1); break;
        case 3: if (at (1.7f)) st.set (ParamIDs::transformer, 1); if (at (3.3f)) st.set (ParamIDs::transformer, 2); break;
        case 4:
            st.set (ParamIDs::threshold, -4.0f - 8.0f * easeInOut ((t - 0.3f) / 1.2f));
            if (at (1.4f)) st.set (ParamIDs::ratio, 1); if (at (1.8f)) st.set (ParamIDs::ratio, 2);
            if (at (2.2f)) st.set (ParamIDs::attack, 3); if (at (2.5f)) st.set (ParamIDs::attack, 4);
            if (at (2.9f)) st.set (ParamIDs::release, 4); if (at (3.3f)) st.set (ParamIDs::release, 5);
            st.set (ParamIDs::makeup, 2.0f + 4.0f * easeInOut ((t - 3.4f) / 0.8f));
            st.set (ParamIDs::mix, 100.0f - 35.0f * easeInOut ((t - 4.1f) / 0.7f));
            break;
        case 5:
            if (at (1.2f)) st.set (ParamIDs::stereoMode, 1); if (at (2.4f)) st.set (ParamIDs::stereoMode, 2);
            if (at (3.4f)) st.set (ParamIDs::meterMode, 1); if (at (4.3f)) st.set (ParamIDs::meterMode, 2);
            break;
        case 6:
            if (at (0.8f) || at (1.4f) || at (2.0f)) st.click (">");
            if (at (2.7f)) st.click ("B");
            if (at (3.3f)) st.click ("MATCHED BYPASS");
            if (at (4.2f)) st.click ("DELTA");
            break;
        case 7:
            st.set (ParamIDs::character, 18.0f + 62.0f * easeInOut ((t - 2.4f) / 0.8f));
            st.set (ParamIDs::scTilt, 4.0f * std::sin (jlimit (0.0f, 1.0f, (t - 3.2f) / 1.0f) * 3.14159f));
            if (at (3.9f)) st.set (ParamIDs::liveOS, 2); if (at (4.3f)) st.set (ParamIDs::liveOS, 3);
            break;
        default: break;
    }
}

static AudioBuffer<float> loadWav (const File& f)
{
    AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> r (fm.createReaderFor (f));
    AudioBuffer<float> b (2, (int) r->lengthInSamples);
    r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
    return b;
}

static Image renderFrame (Stage& st, int k, int f)
{
    st.capture();
    Image frame (Image::ARGB, W, H, true);
    Graphics g (frame);
    sceneDraw (st, k, f, g);
    return frame;
}

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI init;
    const String mode = argc > 1 ? argv[1] : "";

    if (mode == "audio")
    {
        auto music = loadWav (File (argv[2]));
        GlueForgeAudioProcessor p;
        p.presets.loadFactory (2);   // Classic G-Bus Glue
        auto* mk = p.apvts.getParameter (ParamIDs::makeup); mk->setValueNotifyingHost (mk->convertTo0to1 (2.0f));
        p.setPlayConfigDetails (2, 2, SR, 512); p.prepareToPlay (SR, 512);
        const int lat = p.getLatencySamples();
        AudioBuffer<float> out (2, music.getNumSamples());
        MidiBuffer m;
        for (int pos = 0; pos < music.getNumSamples() + lat; pos += 512)
        {
            AudioBuffer<float> b (2, 512); b.clear();
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < 512 && pos + i < music.getNumSamples(); ++i) b.setSample (c, i, music.getSample (c, pos + i));
            p.processBlock (b, m);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < 512; ++i)
                {
                    const int o = pos + i - lat;
                    if (o >= 0 && o < out.getNumSamples()) out.setSample (c, o, b.getSample (c, i));
                }
        }
        File dst (argv[3]); dst.deleteFile();
        WavAudioFormat wav;
        std::unique_ptr<AudioFormatWriter> w (wav.createWriterFor (new FileOutputStream (dst), SR, 2, 24, {}, 0));
        w->writeFromAudioSampleBuffer (out, 0, out.getNumSamples());
        std::fprintf (stderr, "işlendi: %s\n", dst.getFullPathName().toRawUTF8());
        return 0;
    }

    if (mode == "scene" || mode == "frame")
    {
        const int k = String (argv[2]).getIntValue();
        const float tPreview = mode == "frame" ? (float) String (argv[3]).getDoubleValue() : 0.0f;
        auto music = loadWav (File (argv[mode == "frame" ? 4 : 3]));
        Stage st (music);
        sceneSetup (st, k);
        st.preroll (k * SCENE_LEN);
        const int frames = (int) (SCENE_LEN * FPS);
        const int last = mode == "frame" ? jlimit (0, frames - 1, roundToInt (tPreview * FPS)) : frames - 1;
        for (int f = 0; f <= last; ++f)
        {
            sceneAutomate (st, k, f);
            st.advance (1);
            MessageManager::getInstance()->runDispatchLoopUntil (1);
            if (mode == "frame" && f < last) continue;
            auto img = renderFrame (st, k, f);
            if (mode == "frame")
            {
                File out (argv[5]); out.deleteFile();
                FileOutputStream os (out); PNGImageFormat().writeImageToStream (img, os);
                std::fprintf (stderr, "kare yazıldı: %s\n", out.getFullPathName().toRawUTF8());
            }
            else
            {
                Image::BitmapData bd (img, Image::BitmapData::readOnly);
                for (int y = 0; y < H; ++y) std::fwrite (bd.getLinePointer (y), 4, (size_t) W, stdout);
            }
        }
        std::fflush (stdout);
        st.ed.reset();
        return 0;
    }
    std::fprintf (stderr, "kullanım: promo audio|scene|frame ...\n");
    return 1;
}
