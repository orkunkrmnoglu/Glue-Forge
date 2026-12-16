#include "GlueUI.h"
#include "BinaryData.h"
#include "../PluginProcessor.h"
#include <map>

namespace gfui
{
using namespace juce;

static constexpr float pi = MathConstants<float>::pi;

// ═══════════════════════════ yazı tipleri ═══════════════════════════
static Typeface::Ptr tf (const char* data, int size)
{
    return Typeface::createSystemTypefaceFor (data, (size_t) size);
}
static Typeface::Ptr barlowSemi()
{
    SharedResourcePointer<ArtCache> c;
    if (c->semi == nullptr) c->semi = tf (BinaryData::BarlowCondensedSemiBold_ttf, BinaryData::BarlowCondensedSemiBold_ttfSize);
    return c->semi;
}
static Typeface::Ptr barlowBold()
{
    SharedResourcePointer<ArtCache> c;
    if (c->bold == nullptr) c->bold = tf (BinaryData::BarlowCondensedBold_ttf, BinaryData::BarlowCondensedBold_ttfSize);
    return c->bold;
}
static Typeface::Ptr cinzel()
{
    SharedResourcePointer<ArtCache> c;
    if (c->cinzel == nullptr) c->cinzel = tf (BinaryData::CinzelVariable_ttf, BinaryData::CinzelVariable_ttfSize);
    return c->cinzel;
}

Font Fonts::label (float h, float k)     { return Font (FontOptions (barlowSemi()).withPointHeight (h).withKerningFactor (k)); }
Font Fonts::labelBold (float h, float k) { return Font (FontOptions (barlowBold()).withPointHeight (h).withKerningFactor (k)); }
Font Fonts::brand (float h, float k)     { return Font (FontOptions (cinzel()).withPointHeight (h).withKerningFactor (k)); }

// Harf aralığının sondaki boşluğunu yok sayarak, yazının gerçek sınırına göre ortalar
static void drawInkCentred (Graphics& g, const String& t, const Font& f, float centreX, float baselineY, Colour c)
{
    GlyphArrangement ga;
    ga.addLineOfText (f, t, 0.0f, 0.0f);
    const auto ink = ga.getBoundingBox (0, -1, true);
    ga.moveRangeOfGlyphs (0, -1, centreX - ink.getCentreX(), baselineY);
    g.setColour (c);
    ga.draw (g);
}

void drawSpacedText (Graphics& g, const String& text, Rectangle<float> r, const Font& f,
                     Colour c, Justification j, bool embossed)
{
    g.setFont (f);
    if (embossed)   // serigrafi mürekkebinin altındaki metal ışığı yakalar
    {
        g.setColour (Colours::white.withAlpha (0.45f));
        g.drawText (text, r.translated (0.0f, 0.8f), j, false);
    }
    g.setColour (c);
    g.drawText (text, r, j, false);
}

// ═══════════════════════════ gürültü ═══════════════════════════
static inline float hash2 (int x, int y, int seed) noexcept
{
    uint32 h = (uint32) x * 374761393u + (uint32) y * 668265263u + (uint32) seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float) ((h ^ (h >> 16)) & 0xffffff) / (float) 0xffffff;
}
static inline float smooth (float t) noexcept { return t * t * (3.0f - 2.0f * t); }
static float valueNoise (float x, float y, int seed) noexcept
{
    const int xi = (int) std::floor (x), yi = (int) std::floor (y);
    const float fx = smooth (x - (float) xi), fy = smooth (y - (float) yi);
    const float a = hash2 (xi, yi, seed), b = hash2 (xi + 1, yi, seed);
    const float c = hash2 (xi, yi + 1, seed), d = hash2 (xi + 1, yi + 1, seed);
    return jmap (fy, jmap (fx, a, b), jmap (fx, c, d));
}
static float fbm (float x, float y, int oct, int seed) noexcept
{
    float s = 0, amp = 0.5f, norm = 0;
    for (int o = 0; o < oct; ++o) { s += amp * valueNoise (x, y, seed + o * 17); norm += amp; x *= 2.03f; y *= 2.03f; amp *= 0.5f; }
    return s / norm;
}

// ═══════════════════════════ ortak parçalar ═══════════════════════════
void drawScrew (Graphics& g, Rectangle<float> r, float ang)
{
    Path p; p.addEllipse (r);
    DropShadow (Colours::black.withAlpha (0.65f), 3, { 0, 1 }).drawForPath (g, p);
    ColourGradient cg (Colour (0xfffbfbf8), r.getX() + r.getWidth() * 0.35f, r.getY() + r.getHeight() * 0.3f,
                       Colour (0xff6d6c67), r.getRight(), r.getBottom(), true);
    cg.addColour (0.45, Colour (0xffb4b3ad));
    g.setGradientFill (cg); g.fillPath (p);
    g.setColour (Colour (0x593c372d)); g.drawEllipse (r, 0.8f);

    // yıldız (Phillips) yuvası
    const auto c = r.getCentre(); const float L = r.getWidth() * 0.32f, w = jmax (1.2f, r.getWidth() * 0.13f);
    for (float a : { ang, ang + pi * 0.5f })
    {
        Line<float> ln (c.translated (-L * std::cos (a), -L * std::sin (a)), c.translated (L * std::cos (a), L * std::sin (a)));
        g.setColour (Colours::white.withAlpha (0.5f)); g.drawLine (ln.withShortenedStart (0).withShortenedEnd (0), w); // alt kenar ışığı
        g.setColour (Colour (0xff3d3c37)); g.drawLine (Line<float> (ln.getStart().translated (0, -0.5f), ln.getEnd().translated (0, -0.5f)), w);
    }
}

static void slot (Graphics& g, Rectangle<float> r)
{
    g.setColour (Colours::white.withAlpha (0.6f));
    g.fillRoundedRectangle (r.translated (0, 1), r.getWidth() * 0.5f);
    g.setColour (Colour (0xff121211));
    g.fillRoundedRectangle (r, r.getWidth() * 0.5f);
    ColourGradient in (Colours::black, r.getX(), r.getY(), Colours::transparentBlack, r.getX(), r.getY() + 8, false);
    g.setGradientFill (in); g.fillRoundedRectangle (r, r.getWidth() * 0.5f);
}

static void engravedLine (Graphics& g, float x1, float y1, float x2, float y2, bool vertical)
{
    g.setColour (Colours::black.withAlpha (0.32f)); g.drawLine (x1, y1, x2, y2, 1.0f);
    g.setColour (Colours::white.withAlpha (0.55f));
    if (vertical) g.drawLine (x1 + 1, y1, x2 + 1, y2, 1.0f); else g.drawLine (x1, y1 + 1, x2, y2 + 1, 1.0f);
}

// ═══════════════════════════ yerleşim (panel koordinatları) ═══════════════════════════
namespace Layout
{
    // Alt sıra: INPUT · THRESHOLD … MIX · OUTPUT (sinyal akışı soldan sağa)
    static Rectangle<float> bigKnob (int i)   { return { 220.0f + (float) i * 156.0f, 288.0f, 140.0f, 140.0f }; }
    static Rectangle<float> trimKnob (int i)  { return { i == 0 ? 92.0f : 1156.0f, 302.0f, 112.0f, 112.0f }; }
    static Rectangle<float> smallKnob (int i) { return { 1018.0f + (float) i * 128.0f, 34.0f, 112.0f, 112.0f }; }
    static const Rectangle<float> modeKnob  { 312, 140, 96, 96 };
    static const Rectangle<float> meterKnob { 857, 84, 96, 96 };
    static const Rectangle<float> nameplate { 92, 34, 251, 96 };
    static const Rectangle<float> lamp      { 96, 192, 32, 32 };
    static const Rectangle<int>   optoToggle { 160, 148, 52, 98 };
    static const Rectangle<int>   compInBtn  { 240, 174, 52, 72 };
    static const Rectangle<float> vuHousing { 487, 34, 360, 212 };
    static const Rectangle<int>   vuFace    { 507, 54, 320, 172 };
    static constexpr float earR = (float) kPanelW - 51.0f;   // sağ kulak çizgisi
}

static const char* bigNames[]   = { "Threshold", "Ratio", "Attack ms", "Release s", "Make-Up dB", "Mix" };
static const char* smallNames[] = { "Transformer", "SC HPF Hz" };
static const char* trimNames[]  = { "Input dB", "Output dB" };

// ═══════════════════════════ gümüş gövde ═══════════════════════════
// Gümüş gövde (fırça izi, leke, çizik, kulaklar, vidalar) – ön panel ve servis sayfası ortak kullanır
static Image renderMetalBase()
{
    SharedResourcePointer<ArtCache> art;
    Image& cached = art->metalBase;
    if (cached.isValid()) return cached;

    const int W = (int) (kPanelW * kArt), H = (int) (kPanelH * kArt);
    Image img (Image::ARGB, W, H, true);

    // 1) fırçalanmış alüminyum + kararma + tanecik + kenar kiri (piksel piksel)
    {
        std::vector<float> rowR ((size_t) H);
        Random rr (19);
        for (auto& v : rowR) v = rr.nextFloat() * 2.0f - 1.0f;

        Image::BitmapData bd (img, Image::BitmapData::writeOnly);
        const Colour stops[] = { Colour (0xffe6e5e0), Colour (0xffcfcec8), Colour (0xffbdbcb5), Colour (0xffa9a8a0) };
        const float  pos[]   = { 0.0f, 0.35f, 0.70f, 1.0f };
        const float  stain[] = { 133.0f, 112.0f, 77.0f };
        const float  grime[] = { 70.0f, 56.0f, 36.0f };

        for (int py = 0; py < H; ++py)
        {
            const float y = (float) py / kArt, t = y / (float) kPanelH;
            int s = 0; while (s < 2 && t > pos[s + 1]) ++s;
            const Colour base = stops[s].interpolatedWith (stops[s + 1], (t - pos[s]) / (pos[s + 1] - pos[s]));
            auto* line = reinterpret_cast<PixelARGB*> (bd.getLinePointer (py));

            for (int px = 0; px < W; ++px)
            {
                const float x = (float) px / kArt;
                const float brush = 0.045f * rowR[(size_t) py] + 0.05f * (valueNoise (x * 0.006f, (float) py * 0.55f, 3) - 0.5f);
                const float grain = (hash2 (px, py, 5) - 0.5f) * 0.05f;
                float r = base.getFloatRed() * 255.0f, gg = base.getFloatGreen() * 255.0f, b = base.getFloatBlue() * 255.0f;
                const float k = 1.0f + brush + grain;
                r *= k; gg *= k; b *= k;

                // oksitlenme / leke
                const float tn = fbm (x * 0.011f, y * 0.016f, 4, 11);
                const float st = jlimit (0.0f, 1.0f, (tn - 0.52f) / 0.3f);
                const float sa = smooth (st) * 0.24f;
                r = jmap (sa, r, r * stain[0] / 255.0f * 1.25f);
                gg = jmap (sa, gg, gg * stain[1] / 255.0f * 1.25f);
                b = jmap (sa, b, b * stain[2] / 255.0f * 1.25f);

                // kenarlarda el kiri
                const float d = jmin (x, y, (float) kPanelW - x, (float) kPanelH - y);
                const float ga = 0.30f * std::exp (-d / 24.0f) + 0.22f * std::exp (-d / 3.0f);
                r = jmap (ga, r, grime[0]); gg = jmap (ga, gg, grime[1]); b = jmap (ga, b, grime[2]);

                line[px].setARGB (255, (uint8) jlimit (0.0f, 255.0f, r), (uint8) jlimit (0.0f, 255.0f, gg), (uint8) jlimit (0.0f, 255.0f, b));
            }
        }
    }

    Graphics g (img);
    g.addTransform (AffineTransform::scale (kArt));

    // 2) çizikler
    {
        Random rnd (7);
        for (int i = 0; i < 56; ++i)
        {
            const bool wild = rnd.nextFloat() < 0.25f;
            const float x = rnd.nextFloat() * ((float) kPanelW - 20.0f), y = rnd.nextFloat() * 470.0f, w = 15.0f + rnd.nextFloat() * 130.0f;
            const float a = (wild ? (rnd.nextFloat() - 0.5f) * 120.0f : (rnd.nextFloat() - 0.5f) * 6.0f) * pi / 180.0f;
            const float al = 0.25f + rnd.nextFloat() * 0.45f, dk = 0.05f + rnd.nextFloat() * 0.12f;
            const Point<float> p1 (x, y), p2 (x + w * std::cos (a), y + w * std::sin (a));
            g.setColour (Colour (40, 35, 25).withAlpha (dk)); g.drawLine ({ p1.translated (0, 0.7f), p2.translated (0, 0.7f) }, 0.6f);
            ColourGradient cg (Colours::white.withAlpha (0.0f), p1, Colours::white.withAlpha (0.0f), p2, false);
            cg.addColour (0.3, Colours::white.withAlpha (al)); cg.addColour (0.7, Colours::white.withAlpha (al));
            g.setGradientFill (cg); g.drawLine ({ p1, p2 }, 0.6f);
        }
    }

    // 3) rack kulakları
    const float PW = (float) kPanelW;
    for (auto r : { Rectangle<float> (14, 40, 22, 42), Rectangle<float> (14, 398, 22, 42),
                    Rectangle<float> (PW - 36, 40, 22, 42), Rectangle<float> (PW - 36, 398, 22, 42) })
        slot (g, r);
    engravedLine (g, 50, 0, 50, (float) kPanelH, true);
    engravedLine (g, Layout::earR, 0, Layout::earR, (float) kPanelH, true);
    drawScrew (g, { 66, 14, 15, 15 }, 0.38f);   drawScrew (g, { PW - 81, 14, 15, 15 }, 1.1f);
    drawScrew (g, { 66, 451, 15, 15 }, 0.9f);   drawScrew (g, { PW - 81, 451, 15, 15 }, 0.2f);

    cached = img;
    return cached;
}

Image renderPanelBackground()
{
    SharedResourcePointer<ArtCache> art;
    Image& cached = art->background;
    if (cached.isValid()) return cached;

    Image img = renderMetalBase().createCopy();
    Graphics g (img);
    g.addTransform (AffineTransform::scale (kArt));

    // 4) düğmelerin çevresindeki parmak kiri
    auto halo = [&g] (Rectangle<float> box, float inset) {
        auto r = box.reduced (inset); const auto c = r.getCentre(); const float R = r.getWidth() * 0.5f;
        ColourGradient cg (Colours::transparentBlack, c.x, c.y, Colours::transparentBlack, c.x + R, c.y, true);
        cg.addColour (0.48, Colour (70, 58, 38).withAlpha (0.16f));
        cg.addColour (0.36, Colours::transparentBlack);
        cg.addColour (0.64, Colours::transparentBlack);
        g.setGradientFill (cg); g.fillEllipse (r);
    };
    for (int i = 0; i < 6; ++i) halo (Layout::bigKnob (i), 10);
    for (int i = 0; i < 2; ++i) halo (Layout::smallKnob (i), 8);
    for (int i = 0; i < 2; ++i) halo (Layout::trimKnob (i), 8);
    halo (Layout::modeKnob, 12); halo (Layout::meterKnob, 12);

    // 5) isim plakası – siyah eloksal, kazınmış yazı
    {
        const auto r = Layout::nameplate;
        Path p; p.addRoundedRectangle (r, 3.0f);
        DropShadow (Colours::black.withAlpha (0.55f), 4, { 0, 2 }).drawForPath (g, p);
        ColourGradient cg (Colour (0xff2c2c2a), r.getX(), r.getY(), Colour (0xff222220), r.getX(), r.getBottom(), false);
        cg.addColour (0.6, Colour (0xff161615));
        g.setGradientFill (cg); g.fillPath (p);
        g.saveState(); g.reduceClipRegion (p);
        for (float y = r.getY(); y < r.getBottom(); y += 2.0f)
        { g.setColour (Colours::white.withAlpha (0.025f)); g.drawHorizontalLine ((int) y, r.getX(), r.getRight()); }
        g.restoreState();
        g.setColour (Colours::white.withAlpha (0.18f)); g.drawLine (r.getX() + 3, r.getY() + 0.5f, r.getRight() - 3, r.getY() + 0.5f, 1.0f);
        g.setColour (Colours::black.withAlpha (0.6f)); g.drawRoundedRectangle (r, 3.0f, 1.0f);
        for (auto s : { Rectangle<float> (r.getX() + 4, r.getY() + 4, 9, 9), Rectangle<float> (r.getRight() - 13, r.getY() + 4, 9, 9),
                        Rectangle<float> (r.getX() + 4, r.getBottom() - 13, 9, 9), Rectangle<float> (r.getRight() - 13, r.getBottom() - 13, 9, 9) })
            drawScrew (g, s, 0.6f);

        // Üç satır da plakanın tam ortasına hizalı. Ortalama, harf aralığının sondaki boşluğuna
        // göre değil, yazının gerçek mürekkep sınırına göre yapılır (optik olarak tam orta).
        const float cx = r.getCentreX();
        auto inkCentred = [&g, cx] (const String& t, const Font& f, float baselineY, Colour c, float dx = 0.0f, float dy = 0.0f) {
            GlyphArrangement ga;
            ga.addLineOfText (f, t, 0.0f, 0.0f);
            const auto ink = ga.getBoundingBox (0, -1, true);
            ga.moveRangeOfGlyphs (0, -1, cx - ink.getCentreX() + dx, baselineY + dy);
            g.setColour (c);
            ga.draw (g);
        };
        inkCentred ("BEATOLOG AUDIO", Fonts::label (10, 0.42f), r.getY() + 22.0f, Colour (0xffbdb9ae));
        // kazınmış başlık: altta koyu gölge, üstte ince ışık, iki geçişle kalınlık
        const auto brand = Fonts::brand (32, 0.04f);
        const float by = r.getY() + 56.0f;
        inkCentred ("Glue-Forge", brand, by, Colours::black, 0.0f, -1.0f);
        inkCentred ("Glue-Forge", brand, by, Colours::white.withAlpha (0.12f), 0.0f, 1.0f);
        inkCentred ("Glue-Forge", brand, by, Colour (0xffd9d6cc), -0.25f);
        inkCentred ("Glue-Forge", brand, by, Colour (0xffd9d6cc), 0.25f);
        inkCentred ("MASTERING BUS COMPRESSOR", Fonts::label (9, 0.22f), r.getY() + 79.0f, Colour (0xffa9a597));
    }

    // 6) POWER lambası (her zaman yanık)
    {
        const auto r = Layout::lamp;
        Path p; p.addEllipse (r);
        DropShadow (Colours::black.withAlpha (0.55f), 5, { 0, 3 }).drawForPath (g, p);
        ColourGradient bez (Colours::white, r.getX() + 11, r.getY() + 10, Colour (0xff5f5e59), r.getRight(), r.getBottom(), true);
        bez.addColour (0.45, Colour (0xffb9b8b2));
        g.setGradientFill (bez); g.fillPath (p);
        const auto lens = r.reduced (6);
        for (int k = 10; k > 0; --k)    // dış ışıma
        { g.setColour (Colour (255, 60, 25).withAlpha (0.035f)); g.fillEllipse (lens.expanded ((float) k * 1.3f)); }
        ColourGradient lg (Colour (0xffffe0d4), lens.getX() + 8, lens.getY() + 7, Colour (0xff7a0c00), lens.getRight(), lens.getBottom(), true);
        lg.addColour (0.42, Colour (0xffff3d1d));
        g.setGradientFill (lg); g.fillEllipse (lens);
        // kesme cam yüzeyleri
        const auto c = lens.getCentre();
        for (int i = 0; i < 24; ++i)
        {
            Path seg; seg.addPieSegment (lens, (float) i * pi / 12.0f, (float) (i + 1) * pi / 12.0f, 0.0f);
            g.setColour ((i % 2 == 0) ? Colours::white.withAlpha (0.22f) : Colours::black.withAlpha (0.14f));
            g.fillPath (seg);
        }
        ignoreUnused (c);
        drawSpacedText (g, "POWER", { r.getCentreX() - 30, 232, 60, 14 }, Fonts::label (11), Ink::print, Justification::centred);
    }

    // 7) VU muhafazası
    {
        const auto r = Layout::vuHousing;
        Path p; p.addRoundedRectangle (r, 9.0f);
        DropShadow (Colours::black.withAlpha (0.7f), 9, { 0, 4 }).drawForPath (g, p);
        ColourGradient cg (Colour (0xff3a3936), r.getCentreX(), r.getY(), Colour (0xff141413), r.getCentreX(), r.getBottom() + 40, true);
        g.setGradientFill (cg); g.fillPath (p);
        g.setColour (Colours::black.withAlpha (0.7f)); g.drawRoundedRectangle (r, 9.0f, 1.0f);
        g.setColour (Colours::white.withAlpha (0.2f)); g.drawLine (r.getX() + 9, r.getY() + 1, r.getRight() - 9, r.getY() + 1, 1.0f);
        drawScrew (g, { r.getX() + 6, r.getY() + 6, 10, 10 }, 0.3f);
        drawScrew (g, { r.getRight() - 16, r.getY() + 6, 10, 10 }, 1.2f);
        drawScrew (g, { r.getX() + 6, r.getBottom() - 16, 10, 10 }, 0.8f);
        drawScrew (g, { r.getRight() - 16, r.getBottom() - 16, 10, 10 }, 0.1f);
        // kadran penceresinin çevresindeki çukur kenar
        g.setColour (Colours::black.withAlpha (0.8f));
        g.drawRoundedRectangle (Layout::vuFace.toFloat().expanded (1.0f), 6.0f, 2.0f);
    }

    // 8) düğme adları, alt bölme çizgisi, açıklama
    for (int i = 0; i < 6; ++i)
    {
        const auto b = Layout::bigKnob (i);
        drawSpacedText (g, String (bigNames[i]).toUpperCase(), { b.getX() - 10, b.getBottom() - 8, b.getWidth() + 20, 18 },
                        Fonts::label (13), Ink::print, Justification::centred);
    }
    for (int i = 0; i < 2; ++i)
    {
        const auto b = Layout::smallKnob (i);
        drawSpacedText (g, String (smallNames[i]).toUpperCase(), { b.getX() - 10, b.getBottom() - 6, b.getWidth() + 20, 16 },
                        Fonts::label (12), Ink::print, Justification::centred);
    }
    for (int i = 0; i < 2; ++i)
    {
        const auto b = Layout::trimKnob (i);
        drawSpacedText (g, String (trimNames[i]).toUpperCase(), { b.getX() - 10, 420, b.getWidth() + 20, 18 },
                        Fonts::label (13), Ink::print, Justification::centred);
    }
    for (auto [b, nm] : { std::pair<Rectangle<float>, const char*> { Layout::modeKnob, "M/S MODE" }, { Layout::meterKnob, "METER" } })
        drawSpacedText (g, nm, { b.getX() - 10, b.getBottom() - 4, b.getWidth() + 20, 14 }, Fonts::label (11), Ink::print, Justification::centred);

    engravedLine (g, 92, 280, 1268, 280, false);
    {
        Graphics::ScopedSaveState ss (g);
        g.setOpacity (0.7f);
        drawSpacedText (g, String::fromUTF8 ("DISCRETE VCA  \xc2\xb7  OPTICAL  \xc2\xb7  TRANSFORMER"), { 988, 172, 300, 14 }, Fonts::label (9, 0.3f), Ink::print, Justification::centred);
    }

    cached = img;
    return cached;
}

// ═══════════════════════════ alüminyum düğme gövdesi ═══════════════════════════
Image renderKnobBody (float d, float margin)
{
    SharedResourcePointer<ArtCache> art;
    auto& cache = art->knobs;
    const int key = (int) (d * 10.0f);
    if (auto it = cache.find (key); it != cache.end()) return it->second;

    const float S = d + 2.0f * margin;
    Image img (Image::ARGB, (int) std::ceil (S * kArt), (int) std::ceil (S * kArt), true);
    Graphics g (img);
    g.addTransform (AffineTransform::scale (kArt));
    const Rectangle<float> k (margin, margin, d, d);

    Path circle; circle.addEllipse (k);
    // panele düşen gölge: yumuşak geniş + temas gölgesi
    DropShadow (Colours::black.withAlpha (0.45f), (int) (d * 0.2f), { 0, (int) (d * 0.11f) }).drawForPath (g, circle);
    DropShadow (Colours::black.withAlpha (0.5f), 4, { 0, 2 }).drawForPath (g, circle);

    // tırtıllı etek
    const int teeth = 120;
    for (int i = 0; i < teeth; ++i)
    {
        Path w; w.addPieSegment (k, (float) i * 2.0f * pi / teeth, (float) (i + 1) * 2.0f * pi / teeth, 0.0f);
        g.setColour ((i % 2) ? Colour (0xffe2e1db) : Colour (0xff4e4d49));
        g.fillPath (w);
    }
    {   // sabit ışık: sol üst parlak, sağ alt koyu
        ColourGradient cg (Colours::white.withAlpha (0.42f), k.getX() + d * 0.2f, k.getY(),
                           Colours::black.withAlpha (0.55f), k.getRight() - d * 0.15f, k.getBottom(), false);
        cg.addColour (0.4, Colours::white.withAlpha (0.0f));
        g.setGradientFill (cg); g.fillPath (circle);
        g.setColour (Colours::black.withAlpha (0.55f)); g.drawEllipse (k, 1.0f);
    }

    // tornalanmış üst yüz: konik yansıma (sabit ışık)
    const auto top = k.reduced (d * 0.13f);
    {
        Path tp; tp.addEllipse (top);
        DropShadow (Colours::black.withAlpha (0.35f), 3, { 0, 2 }).drawForPath (g, tp);
        struct Stop { float a; uint32 c; };
        const Stop st[] = { { 0, 0xfff6f6f3 }, { 45, 0xff9c9b96 }, { 95, 0xffecebe6 }, { 150, 0xff8b8a85 },
                            { 205, 0xfff7f6f2 }, { 255, 0xffa2a19b }, { 305, 0xffe4e3de }, { 360, 0xfff6f6f3 } };
        auto colourAt = [&st] (float a) {
            a = std::fmod (a - 15.0f + 720.0f, 360.0f);
            int i = 0; while (i < 6 && a > st[i + 1].a) ++i;
            return Colour (st[i].c).interpolatedWith (Colour (st[i + 1].c), (a - st[i].a) / (st[i + 1].a - st[i].a));
        };
        const int segs = 180;
        for (int i = 0; i < segs; ++i)
        {
            const float a0 = (float) i * 360.0f / segs, a1 = (float) (i + 1) * 360.0f / segs;
            Path w; w.addPieSegment (top, a0 * pi / 180.0f, (a1 + 0.6f) * pi / 180.0f, 0.0f);
            g.setColour (colourAt ((a0 + a1) * 0.5f)); g.fillPath (w);
        }
        // eş merkezli torna izleri
        const auto c = top.getCentre();
        for (float r = 1.0f; r < top.getWidth() * 0.5f; r += 0.5f)
        {
            g.setColour (((int) (r * 2.0f) % 2) ? Colours::white.withAlpha (0.07f) : Colours::black.withAlpha (0.05f));
            g.drawEllipse (c.x - r, c.y - r, r * 2, r * 2, 0.5f);
        }
        // kenar: üstte ışık, altta gölge
        ColourGradient rim (Colours::white.withAlpha (0.9f), c.x, top.getY(), Colours::black.withAlpha (0.4f), c.x, top.getBottom(), false);
        g.setGradientFill (rim); g.drawEllipse (top.reduced (0.6f), 1.2f);
        g.setColour (Colours::black.withAlpha (0.4f)); g.drawEllipse (top, 0.8f);
    }

    cache[key] = img;
    return img;
}

// ═══════════════════════════ VU ═══════════════════════════
float vuAngleDeg (float g)
{
    static const float p[][2] = { { 0, 45 }, { 1, 38 }, { 2, 30 }, { 3, 23 }, { 4, 16 }, { 6, 5 }, { 8, -6 }, { 10, -15 }, { 14, -29 }, { 20, -45 } };
    if (g <= 0) return 45.0f;
    for (int i = 1; i < 10; ++i)
        if (g <= p[i][0]) return jmap (g, p[i - 1][0], p[i][0], p[i - 1][1], p[i][1]);
    return -45.0f;
}

static const Point<float> vuPivot { 160.0f, 200.0f };

Image renderVUFace()
{
    SharedResourcePointer<ArtCache> art;
    Image& cached = art->vuFace;
    if (cached.isValid()) return cached;
    const int W = 320, H = 172;
    Image img (Image::ARGB, (int) (W * kArt), (int) (H * kArt), true);

    {   // sararmış kağıt + leke
        Image::BitmapData bd (img, Image::BitmapData::writeOnly);
        for (int py = 0; py < img.getHeight(); ++py)
        {
            auto* line = reinterpret_cast<PixelARGB*> (bd.getLinePointer (py));
            for (int px = 0; px < img.getWidth(); ++px)
            {
                const float x = (float) px / kArt, y = (float) py / kArt;
                const float dx = (x - 160.0f) / 210.0f, dy = (y - 155.0f) / 170.0f;
                const float t = jlimit (0.0f, 1.0f, std::sqrt (dx * dx + dy * dy));
                const Colour c = t < 0.5f ? Colour (0xfffff2cc).interpolatedWith (Colour (0xffefd9a0), t / 0.5f)
                                          : Colour (0xffefd9a0).interpolatedWith (Colour (0xffd6b978), (t - 0.5f) / 0.5f);
                const float n = fbm (x * 0.04f, y * 0.04f, 3, 2);
                const float stain = jlimit (0.0f, 0.35f, (n - 0.55f) * 1.2f);
                const float grain = (hash2 (px, py, 9) - 0.5f) * 0.03f;
                const float k = (1.0f - stain * 0.35f) * (1.0f + grain);
                line[px].setARGB (255, (uint8) jlimit (0.0f, 255.0f, c.getFloatRed() * 255 * k),
                                       (uint8) jlimit (0.0f, 255.0f, c.getFloatGreen() * 255 * k * (1.0f - stain * 0.08f)),
                                       (uint8) jlimit (0.0f, 255.0f, c.getFloatBlue() * 255 * k * (1.0f - stain * 0.2f)));
            }
        }
    }

    Graphics g (img);
    g.addTransform (AffineTransform::scale (kArt));
    const auto ink = Colour (0xff2a2116), red = Colour (0xffa3241a);

    // ölçek yayı
    {
        Path arc; arc.addCentredArc (vuPivot.x, vuPivot.y, 162, 162, 0, -pi / 4, pi / 4, true);
        g.setColour (ink); g.strokePath (arc, PathStrokeType (1.3f));
        Path red1; red1.addCentredArc (vuPivot.x, vuPivot.y, 160, 160, 0, -pi / 4, -15.0f * pi / 180.0f, true);
        g.setColour (red); g.strokePath (red1, PathStrokeType (4.0f));
    }
    // çentikler ve rakamlar
    for (int v : { 0, 1, 2, 3, 4, 6, 8, 10, 14, 20 })
    {
        const float a = vuAngleDeg ((float) v) * pi / 180.0f;
        const bool major = (v != 1 && v != 3);
        const float h = major ? 12.0f : 7.0f;
        const Colour col = v >= 10 ? red : ink;
        const Point<float> dir (std::sin (a), -std::cos (a));
        g.setColour (col);
        g.drawLine ({ vuPivot + dir * 162.0f, vuPivot + dir * (162.0f - h) }, 2.0f);
        if (major)
        {
            Graphics::ScopedSaveState ss (g);
            const auto p = vuPivot + dir * 179.0f;
            g.addTransform (AffineTransform::rotation (a, p.x, p.y));
            g.setFont (Fonts::label (12, 0.0f)); g.setColour (col);
            g.drawText (String (v), Rectangle<float> (p.x - 14, p.y - 7, 28, 14), Justification::centred);
        }
    }
    // iç ölçek: VU (IN / OUT modunda okunur)
    {
        Path arc; arc.addCentredArc (vuPivot.x, vuPivot.y, 132, 132, 0, -pi / 4, pi / 4, true);
        g.setColour (ink.withAlpha (0.85f)); g.strokePath (arc, PathStrokeType (0.9f));
        Path redArc; redArc.addCentredArc (vuPivot.x, vuPivot.y, 131, 131, 0, vuScaleAngleDeg (0) * pi / 180.0f, pi / 4, true);
        g.setColour (red); g.strokePath (redArc, PathStrokeType (2.6f));
        const int vals[] = { -20, -10, -7, -5, -3, -2, -1, 0, 1, 2, 3 };
        for (int v : vals)
        {
            const float a = vuScaleAngleDeg ((float) v) * pi / 180.0f;
            const Point<float> dir (std::sin (a), -std::cos (a));
            const Colour col = v > 0 ? red : ink;
            g.setColour (col);
            g.drawLine ({ vuPivot + dir * 132.0f, vuPivot + dir * 125.0f }, 1.3f);
            Graphics::ScopedSaveState ss (g);
            const auto p = vuPivot + dir * 117.0f;
            g.addTransform (AffineTransform::rotation (a, p.x, p.y));
            g.setFont (Fonts::label (9, 0.0f)); g.setColour (col);
            g.drawText (String (std::abs (v)), Rectangle<float> (p.x - 10, p.y - 5, 20, 10), Justification::centred);
        }
    }
    drawSpacedText (g, "GAIN REDUCTION", { 0, 116, 320, 14 }, Fonts::label (11, 0.3f), Colour (0xff3b2f1c), Justification::centred, false);
    drawSpacedText (g, String::fromUTF8 ("dB  \xc2\xb7  VU"), { 0, 131, 320, 13 }, Fonts::brand (10, 0.2f), Colour (0xff6b5634), Justification::centred, false);

    // iç gölge (cam çerçevesinin kadrana düşen gölgesi)
    ColourGradient top (Colours::black.withAlpha (0.5f), 0, 0, Colours::transparentBlack, 0, 14, false);
    g.setGradientFill (top); g.fillRect (0, 0, W, 14);
    ColourGradient lft (Colour (120, 80, 20).withAlpha (0.25f), 0, 0, Colours::transparentBlack, 26, 0, false);
    g.setGradientFill (lft); g.fillRect (0, 0, 26, H);
    ColourGradient rgt (Colours::transparentBlack, (float) W - 26, 0, Colour (120, 80, 20).withAlpha (0.25f), (float) W, 0, false);
    g.setGradientFill (rgt); g.fillRect (W - 26, 0, 26, H);

    cached = img;
    return cached;
}

Image renderVUGlass()
{
    SharedResourcePointer<ArtCache> art;
    Image& cached = art->vuGlass;
    if (cached.isValid()) return cached;
    Image img (Image::ARGB, (int) (320 * kArt), (int) (172 * kArt), true);
    Graphics g (img);
    g.addTransform (AffineTransform::scale (kArt));

    // ibre mili kapağı
    Path cover; cover.addRoundedRectangle (105, 148, 110, 60, 55, 30, true, true, false, false);
    ColourGradient cg (Colour (0xff2d2a25), 0, 148, Colour (0xff0e0c0a), 0, 190, false);
    g.setGradientFill (cg); g.fillPath (cover);
    g.setColour (Colours::white.withAlpha (0.25f)); g.strokePath (cover, PathStrokeType (0.8f));
    Path pin; pin.addEllipse (153, 158, 14, 14);
    ColourGradient pg (Colour (0xfff5f4ef), 157, 161, Colour (0xff3b3a36), 167, 172, true);
    pg.addColour (0.6, Colour (0xff8d8c86));
    g.setGradientFill (pg); g.fillPath (pin);

    // cam yansıması (sol üstte çapraz parlama, keskin kenarlı)
    Path refl; refl.startNewSubPath (0, 0); refl.lineTo (190, 0); refl.lineTo (0, 118); refl.closeSubPath();
    ColourGradient rg (Colours::white.withAlpha (0.42f), 0, 0, Colours::white.withAlpha (0.08f), 80, 60, false);
    g.setGradientFill (rg); g.fillPath (refl);

    cached = img;
    return cached;
}

GRMeter::GRMeter()
{
    setInterceptsMouseClicks (false, false);
    face = renderVUFace();
    glass = renderVUGlass();
}

float vuScaleAngleDeg (float v)
{
    static const float p[][2] = { { -20, -45 }, { -10, -29 }, { -7, -19 }, { -5, -11 }, { -3, -2 }, { -2, 4 }, { -1, 10 }, { 0, 17 }, { 1, 25 }, { 2, 34 }, { 3, 45 } };
    if (v <= -20) return -46.0f;
    for (int i = 1; i < 11; ++i)
        if (v <= p[i][0]) return jmap (v, p[i - 1][0], p[i][0], p[i - 1][1], p[i][1]);
    return 46.0f;
}

void GRMeter::setLevel (int m, float dbfs, float cal)
{
    if (m != mode) { mode = m; shown = (m == 0) ? 0.0f : -20.0f; }
    const float vu = jlimit (-22.0f, 4.0f, dbfs - cal);
    const float prev = shown;
    shown += (vu - shown) * (vu > shown ? 0.24f : 0.09f);   // VU: ~300 ms
    if (std::abs (shown - prev) > 0.002f) repaint();
}

void GRMeter::setGainReduction (float db)
{
    if (mode != 0) { mode = 0; shown = 0.0f; }
    // VU balistiği (60 Hz çağrı): ~60 ms yükselme, ~250 ms düşüş
    const float prev = shown;
    shown += (db - shown) * (db > shown ? 0.24f : 0.065f);
    if (std::abs (shown - prev) > 0.002f) repaint();
}

void GRMeter::paint (Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    {
        Path clip; clip.addRoundedRectangle (b, 5.0f);
        g.reduceClipRegion (clip);
    }
    g.setImageResamplingQuality (Graphics::highResamplingQuality);
    g.drawImage (face, b);

    const float a = (mode == 0 ? vuAngleDeg (shown) : vuScaleAngleDeg (shown)) * pi / 180.0f;
    const Point<float> dir (std::sin (a), -std::cos (a));
    // ibre gölgesi
    g.setColour (Colour (60, 40, 10).withAlpha (0.22f));
    g.drawLine ({ vuPivot.translated (3, 4), vuPivot.translated (3, 4) + dir * 168.0f }, 2.4f);
    // ibre: siyah, ucu kırmızı
    const auto tip = vuPivot + dir * 168.0f, mid = vuPivot + dir * (168.0f * 0.86f);
    g.setColour (Colour (0xff16130f)); g.drawLine ({ vuPivot, mid }, 1.6f);
    g.setColour (Colour (0xff8f1d12)); g.drawLine ({ mid, tip }, 1.6f);

    g.drawImage (glass, b);
}

// ═══════════════════════════ düğme ═══════════════════════════
VintageKnob::VintageKnob (KnobSpec s) : spec (std::move (s))
{
    diameter = spec.size == KnobSize::Big ? 70.0f : spec.size == KnobSize::Small ? 48.0f : 38.0f;
    setSliderStyle (RotaryVerticalDrag);
    setTextBoxStyle (NoTextBox, false, 0, 0);
    setMouseDragSensitivity (spec.stepped ? 140 : 220);
    setScrollWheelEnabled (true);
    setTitle (spec.name);
    body = renderKnobBody (diameter, margin);
}

bool VintageKnob::hitTest (int x, int y)
{
    const auto c = getLocalBounds().toFloat().getCentre();
    return c.getDistanceFrom ({ (float) x, (float) y }) <= diameter * 0.5f + 8.0f;
}

void VintageKnob::paint (Graphics& g)
{
    const float box = boxSize(), c = box * 0.5f;
    const int n = spec.marks.size();
    const bool big = spec.size == KnobSize::Big, tiny = spec.size == KnobSize::Tiny;
    const float rL = diameter * 0.5f + (big ? 22.0f : tiny ? 17.0f : 21.0f), rD = diameter * 0.5f + (tiny ? 6.0f : 8.0f);
    const double prop = valueToProportionOfLength (getValue());
    const int activeIdx = spec.stepped ? roundToInt (prop * (n - 1)) : -1;

    // ölçek: nokta + rakam
    const auto fnt = Fonts::label (big ? 11.0f : tiny ? 9.0f : 10.0f, big ? 0.02f : 0.04f);
    for (int i = 0; i < n; ++i)
    {
        const float a = (-spec.spanDeg * 0.5f + spec.spanDeg * (float) i / (float) (n - 1)) * pi / 180.0f;
        const Point<float> dir (std::sin (a), -std::cos (a));
        const auto dot = Point<float> (c, c) + dir * rD;
        g.setColour (Ink::print); g.fillEllipse (dot.x - 1.5f, dot.y - 1.5f, 3.0f, 3.0f);
        if (spec.marks[i].isNotEmpty())
        {
            const auto p = Point<float> (c, c) + dir * rL;
            drawSpacedText (g, spec.marks[i], { p.x - 24, p.y - 7, 48, 14 }, fnt,
                            i == activeIdx ? Ink::active : Ink::print, Justification::centred);
        }
    }

    // gövde (önbellek)
    g.setImageResamplingQuality (Graphics::highResamplingQuality);
    const float S = diameter + 2.0f * margin;
    g.drawImage (body, Rectangle<float> (c - S * 0.5f, c - S * 0.5f, S, S));

    // döndürülen parçalar: etekteki çentik + üstteki boyalı çizgi
    const float ang = (-spec.spanDeg * 0.5f + spec.spanDeg * (float) prop) * pi / 180.0f;
    Graphics::ScopedSaveState ss (g);
    g.addTransform (AffineTransform::rotation (ang, c, c));
    const float top = c - diameter * 0.5f;
    g.setColour (Colour (0xff1a1a18));
    g.fillRect (Rectangle<float> (c - 1.0f, top + 1.0f, 2.0f, diameter * 0.12f));
    const auto paintLine = Rectangle<float> (c - 1.5f, top + diameter * 0.17f, 3.0f, diameter * 0.30f);
    g.setColour (Colours::white.withAlpha (0.7f)); g.fillRoundedRectangle (paintLine.translated (0, 1), 1.5f);
    g.setColour (spec.line); g.fillRoundedRectangle (paintLine, 1.5f);
    g.setColour (Colours::black.withAlpha (0.35f)); g.fillRect (paintLine.withHeight (1.0f));
}

// ═══════════════════════════ metal toggle ═══════════════════════════
MetalToggle::MetalToggle (const String& name) : Button (name)
{
    setClickingTogglesState (true);
    setTitle (name);
}

void MetalToggle::paintButton (Graphics& g, bool, bool)
{
    const bool on = getToggleState();
    const float w = (float) getWidth();
    drawSpacedText (g, "ON",  { 0, 0, w, 13 },  Fonts::label (10), on ? Ink::active : Ink::faded, Justification::centred);
    drawSpacedText (g, "OFF", { 0, 69, w, 13 }, Fonts::label (10), on ? Ink::faded : Ink::active, Justification::centred);
    drawSpacedText (g, getName().toUpperCase(), { 0, 84, w, 14 }, Fonts::label (11), Ink::print, Justification::centred);

    g.addTransform (AffineTransform::translation ((w - 52.0f) * 0.5f, 15));
    // rondela
    Path washer; washer.addEllipse (6, 6, 40, 40);
    DropShadow (Colours::black.withAlpha (0.5f), 5, { 0, 3 }).drawForPath (g, washer);
    ColourGradient wg (Colour (0xfff4f3ef), 22, 20, Colour (0xff6a6964), 46, 46, true);
    wg.addColour (0.6, Colour (0xffa3a29c));
    g.setGradientFill (wg); g.fillPath (washer);
    // altıgen somun
    Path hex;
    hex.startNewSubPath (18.5f, 11.9f); hex.lineTo (33.5f, 11.9f); hex.lineTo (41, 26);
    hex.lineTo (33.5f, 40.1f); hex.lineTo (18.5f, 40.1f); hex.lineTo (11, 26); hex.closeSubPath();
    ColourGradient hg (Colours::white, 16, 11, Colour (0xffb5b4ae), 36, 41, false);
    hg.addColour (0.35, Colour (0xffc2c1bb)); hg.addColour (0.7, Colour (0xff7d7c77));
    g.setGradientFill (hg); g.fillPath (hex);
    g.setColour (Colours::black.withAlpha (0.3f)); g.strokePath (hex, PathStrokeType (0.6f));
    // dişli burç
    for (float r = 8.0f; r > 0.5f; r -= 1.0f)
    {
        g.setColour (((int) r % 2) ? Colour (0xff8a8984) : Colour (0xff3e3d39));
        g.fillEllipse (26 - r, 26 - r, r * 2, r * 2);
    }

    // kol: açıkken yukarı, kapalıyken aşağı (dikey ayna; ışık yönü değişmez)
    Graphics::ScopedSaveState ss (g);
    if (! on) g.addTransform (AffineTransform::verticalFlip (52.0f));
    Path lever;
    lever.startNewSubPath (22, 26); lever.lineTo (30, 26); lever.lineTo (27.8f, 3); lever.lineTo (24.2f, 3); lever.closeSubPath();
    DropShadow (Colours::black.withAlpha (0.5f), 4, { 3, on ? 4 : -4 }).drawForPath (g, lever);
    ColourGradient lg (Colour (0xff6c6b66), 22, 0, Colour (0xff5f5e59), 30, 0, false);
    lg.addColour (0.38, Colour (0xfffdfdfb)); lg.addColour (0.55, Colour (0xffc9c8c2));
    g.setGradientFill (lg); g.fillPath (lever);
    Path ball; ball.addEllipse (21, -3, 10, 10);
    DropShadow (Colours::black.withAlpha (0.45f), 3, { 2, on ? 3 : -3 }).drawForPath (g, ball);
    ColourGradient bg (Colours::white, 24.5f, on ? 0.0f : 4.0f, Colour (0xff5d5c57), 31, on ? 7.0f : -3.0f, true);
    bg.addColour (0.5, Colour (0xffbebdb7));
    g.setGradientFill (bg); g.fillPath (ball);
}

// ═══════════════════════════ COMP IN ═══════════════════════════
LampButton::LampButton() : Button ("Comp In")
{
    setClickingTogglesState (true);
    setTitle ("Comp In");
}

void LampButton::paintButton (Graphics& g, bool, bool down)
{
    const bool on = getToggleState();
    const Rectangle<float> bez (1, down ? 1.0f : 0.0f, 50, 50);
    Path bp; bp.addRoundedRectangle (bez, 7.0f);
    DropShadow (Colours::black.withAlpha (0.55f), down ? 3 : 6, { 0, down ? 2 : 4 }).drawForPath (g, bp);
    ColourGradient cg (Colour (0xfffbfbf8), bez.getX(), bez.getY(), Colour (0xffbdbcb6), bez.getRight(), bez.getBottom(), false);
    cg.addColour (0.45, Colour (0xffa8a7a1)); cg.addColour (0.8, Colour (0xff6b6a65));
    g.setGradientFill (cg); g.fillPath (bp);
    g.setColour (Colours::black.withAlpha (0.45f)); g.strokePath (bp, PathStrokeType (1.0f));

    const auto lens = bez.reduced (7.0f);
    if (on)
    {
        for (int k = 8; k > 0; --k)
        { g.setColour (Colour (255, 170, 40).withAlpha (0.05f)); g.fillRoundedRectangle (lens.expanded ((float) k), 4.0f + (float) k); }
        ColourGradient lg (Colour (0xfffff4cc), lens.getCentreX(), lens.getY() + lens.getHeight() * 0.4f,
                           Colour (0xffb86800), lens.getRight(), lens.getBottom(), true);
        lg.addColour (0.55, Colour (0xffffb12e));
        g.setGradientFill (lg);
    }
    else
    {
        ColourGradient lg (Colour (0xff6a5634), lens.getCentreX(), lens.getY() + lens.getHeight() * 0.4f,
                           Colour (0xff2e2414), lens.getRight(), lens.getBottom(), true);
        g.setGradientFill (lg);
    }
    g.fillRoundedRectangle (lens, 4.0f);
    // fresnel çizgileri
    for (float x = lens.getX(); x < lens.getRight(); x += 4.0f)
    {
        g.setColour (Colours::white.withAlpha (on ? 0.16f : 0.06f));
        g.fillRect (Rectangle<float> (x, lens.getY(), 2.0f, lens.getHeight()));
    }
    if (! on)
    {
        ColourGradient sh (Colours::black.withAlpha (0.7f), 0, lens.getY(), Colours::transparentBlack, 0, lens.getY() + 6, false);
        g.setGradientFill (sh); g.fillRoundedRectangle (lens, 4.0f);
    }
    g.setColour (Colours::black.withAlpha (0.5f)); g.drawRoundedRectangle (lens, 4.0f, 0.8f);
    drawSpacedText (g, "IN", lens, Fonts::labelBold (10), on ? Colour (110, 55, 0).withAlpha (0.75f) : Colour (255, 230, 180).withAlpha (0.25f),
                    Justification::centred, false);

    drawSpacedText (g, "COMP IN", { -6, 58, 64, 14 }, Fonts::label (11), Ink::print, Justification::centred);
}

// ═══════════════════════════ panel ═══════════════════════════
static KnobSpec spec (const char* name, StringArray marks, float span, KnobSize size, uint32 line, bool stepped)
{
    KnobSpec s; s.name = name; s.marks = std::move (marks); s.spanDeg = span; s.size = size; s.line = Colour (line); s.stepped = stepped;
    return s;
}

Panel::Panel (AudioProcessorValueTreeState& apvts)
    : threshold (spec ("Threshold", { "-15", "", "-10", "", "-5", "", "0", "", "+5", "", "+10", "", "+15" }, 270, KnobSize::Big, 0xff151513, false)),
      ratio     (spec ("Ratio", { "1.5", "2", "4", "10" }, 180, KnobSize::Big, 0xff25579a, true)),
      attack    (spec ("Attack", { ".1", ".3", "1", "3", "10", "30" }, 240, KnobSize::Big, 0xffb0241b, true)),
      release   (spec ("Release", { ".1", ".3", ".6", "1.2", "AUTO", "DUAL" }, 240, KnobSize::Big, 0xffb0241b, true)),
      makeup    (spec ("Make-Up", { "0", "", "3", "", "6", "", "9", "", "12", "", "15" }, 270, KnobSize::Big, 0xff151513, false)),
      mix       (spec ("Mix", { "DRY", "", "", "", "", "50", "", "", "", "", "WET" }, 270, KnobSize::Big, 0xff8a6420, false)),
      transformer (spec ("Transformer", { "NICKEL", "IRON", "STEEL" }, 100, KnobSize::Small, 0xff151513, true)),
      hpf       (spec ("SC HPF", { "OFF", "60", "90", "150" }, 120, KnobSize::Small, 0xff151513, true)),
      input     (spec ("Input", { "-12", "", "-6", "", "0", "", "+6", "", "+12" }, 270, KnobSize::Small, 0xff151513, false)),
      output    (spec ("Output", { "-12", "", "-6", "", "0", "", "+6", "", "+12" }, 270, KnobSize::Small, 0xff151513, false)),
      msMode    (spec ("M/S Mode", { "ST", "MID", "SIDE" }, 90, KnobSize::Tiny, 0xff151513, true)),
      meterSel  (spec ("Meter", { "GR", "IN", "OUT" }, 90, KnobSize::Tiny, 0xff151513, true))
{
    setSize (kPanelW, kPanelH);
    setOpaque (true);
    background = renderPanelBackground();

    // değer balonu (sürüklerken tam değer)
    lnf.setColour (BubbleComponent::backgroundColourId, Colour (0xf01c1b19));
    lnf.setColour (BubbleComponent::outlineColourId, Colour (0xff8d8a80));
    lnf.setColour (TooltipWindow::textColourId, Colour (0xffe6dcc3));

    VintageKnob* bigs[] = { &threshold, &ratio, &attack, &release, &makeup, &mix };
    const char* bigIds[] = { ParamIDs::threshold, ParamIDs::ratio, ParamIDs::attack, ParamIDs::release, ParamIDs::makeup, ParamIDs::mix };
    for (int i = 0; i < 6; ++i)
    {
        bigs[i]->setBounds (Layout::bigKnob (i).toNearestInt());
        bigs[i]->setLookAndFeel (&lnf);
        bigs[i]->setPopupDisplayEnabled (true, false, this);
        addAndMakeVisible (*bigs[i]);
        sliderAttachments.push_back (std::make_unique<SA> (apvts, bigIds[i], *bigs[i]));
        if (auto* p = apvts.getParameter (bigIds[i]))
            bigs[i]->setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
    }
    VintageKnob* smalls[] = { &transformer, &hpf, &input, &output, &msMode, &meterSel };
    const char* smallIds[] = { ParamIDs::transformer, ParamIDs::scHpf, ParamIDs::input, ParamIDs::output, ParamIDs::stereoMode, ParamIDs::meterMode };
    const Rectangle<float> smallBounds[] = { Layout::smallKnob (0), Layout::smallKnob (1), Layout::trimKnob (0), Layout::trimKnob (1),
                                             Layout::modeKnob, Layout::meterKnob };
    for (int i = 0; i < 6; ++i)
    {
        smalls[i]->setBounds (smallBounds[i].toNearestInt());
        smalls[i]->setLookAndFeel (&lnf);
        smalls[i]->setPopupDisplayEnabled (true, false, this);
        addAndMakeVisible (*smalls[i]);
        sliderAttachments.push_back (std::make_unique<SA> (apvts, smallIds[i], *smalls[i]));
        if (auto* p = apvts.getParameter (smallIds[i]))
            smalls[i]->setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
    }

    opto.setBounds (Layout::optoToggle);
    compIn.setBounds (Layout::compInBtn);
    addAndMakeVisible (opto);
    addAndMakeVisible (compIn);
    buttonAttachments.push_back (std::make_unique<BA> (apvts, ParamIDs::opto, opto));
    buttonAttachments.push_back (std::make_unique<BA> (apvts, ParamIDs::compIn, compIn));

    meter.setBounds (Layout::vuFace);
    addAndMakeVisible (meter);
}

Panel::~Panel()
{
    for (auto* k : { &threshold, &ratio, &attack, &release, &makeup, &mix, &transformer, &hpf, &input, &output, &msMode, &meterSel })
        k->setLookAndFeel (nullptr);
}

void Panel::paint (Graphics& g)
{
    g.setImageResamplingQuality (Graphics::highResamplingQuality);   // küçük ölçekte yazılar keskin kalsın
    g.drawImage (background, getLocalBounds().toFloat());
}

} // namespace gfui

namespace gfui
{
using namespace juce;

// ═══════════════════════════ servis sayfası ═══════════════════════════
namespace ServiceLayout
{
    static Rectangle<float> knob (int i)   { return { 164.0f + (float) i * 184.0f, 142.0f, 112.0f, 112.0f }; }
    static Rectangle<int>   toggle (int i) { return { 210 + i * 400, 306, 140, 98 }; }
    static const Rectangle<float> card { 92, 124, 1176, 322 };
    static const Rectangle<float> plate { 92, 34, 300, 72 };
}

static const char* serviceNames[] = { "Character", "Stereo Link %", "SC Tilt dB", "Live OS", "Render OS", "Meter Cal" };
static const char* serviceDesc[]  = { "KNEE: SSL HARD / SHADOW SOFT", "INDEPENDENT / LINKED L-R", "DETECTOR LOW / HIGH @ 1 KHZ",
                                      "WHILE PLAYING", "WHEN BOUNCING", "DBFS = 0 VU (IN / OUT)" };
static const char* toggleDesc[]   = { "HEAR WHAT THE DETECTOR HEARS", "GIVES BACK THE AVERAGE GR", "L/R COMPONENT TOLERANCE" };

Image renderServiceBackground()
{
    SharedResourcePointer<ArtCache> art;
    Image& cached = art->serviceBackground;
    if (cached.isValid()) return cached;

    Image img = renderMetalBase().createCopy();
    Graphics g (img);
    g.addTransform (AffineTransform::scale (kArt));

    // başlık plakası
    {
        const auto r = ServiceLayout::plate;
        Path p; p.addRoundedRectangle (r, 3.0f);
        DropShadow (Colours::black.withAlpha (0.55f), 4, { 0, 2 }).drawForPath (g, p);
        ColourGradient cg (Colour (0xff2c2c2a), r.getX(), r.getY(), Colour (0xff1a1a19), r.getX(), r.getBottom(), false);
        g.setGradientFill (cg); g.fillPath (p);
        g.setColour (Colours::black.withAlpha (0.6f)); g.drawRoundedRectangle (r, 3.0f, 1.0f);
        for (auto s : { Rectangle<float> (r.getX() + 4, r.getY() + 4, 9, 9), Rectangle<float> (r.getRight() - 13, r.getY() + 4, 9, 9),
                        Rectangle<float> (r.getX() + 4, r.getBottom() - 13, 9, 9), Rectangle<float> (r.getRight() - 13, r.getBottom() - 13, 9, 9) })
            drawScrew (g, s, 0.6f);
        drawInkCentred (g, String::fromUTF8 ("SERVICE  \xc2\xb7  ALIGNMENT"), Fonts::labelBold (15, 0.3f), r.getCentreX(), r.getY() + 30, Colour (0xffd9d6cc));
        drawInkCentred (g, "GLUE-FORGE MASTERING BUS COMPRESSOR", Fonts::label (9, 0.22f), r.getCentreX(), r.getY() + 51, Colour (0xffa9a597));
    }
    drawSpacedText (g, "SETTINGS ON THIS PAGE ARE SAVED WITH THE SESSION. OVERSAMPLING AND METER SETTINGS ARE NOT PART OF PRESETS.",
                    { 420, 58, 840, 16 }, Fonts::label (10, 0.12f), Ink::print.withAlpha (0.75f), Justification::centredLeft);

    // gömme servis kartı
    {
        const auto r = ServiceLayout::card;
        g.setColour (Colour (60, 52, 40).withAlpha (0.10f)); g.fillRoundedRectangle (r, 6.0f);
        ColourGradient in (Colours::black.withAlpha (0.25f), 0, r.getY(), Colours::transparentBlack, 0, r.getY() + 10, false);
        g.setGradientFill (in); g.fillRoundedRectangle (r, 6.0f);
        g.setColour (Colours::black.withAlpha (0.35f)); g.drawRoundedRectangle (r, 6.0f, 1.0f);
        g.setColour (Colours::white.withAlpha (0.5f)); g.drawRoundedRectangle (r.translated (0.0f, 1.0f).expanded (0.5f), 6.5f, 0.8f);
        for (auto p : { Point<float> (r.getX() + 8, r.getY() + 8), Point<float> (r.getRight() - 20, r.getY() + 8),
                        Point<float> (r.getX() + 8, r.getBottom() - 20), Point<float> (r.getRight() - 20, r.getBottom() - 20) })
            drawScrew (g, { p.x, p.y, 12, 12 }, p.x * 0.01f);
        engravedLine (g, r.getX() + 24, 292, r.getRight() - 24, 292, false);
    }

    for (int i = 0; i < 6; ++i)
    {
        const auto b = ServiceLayout::knob (i);
        auto rr = b.reduced (8); const auto c = rr.getCentre(); const float R = rr.getWidth() * 0.5f;
        ColourGradient halo (Colours::transparentBlack, c.x, c.y, Colours::transparentBlack, c.x + R, c.y, true);
        halo.addColour (0.48, Colour (70, 58, 38).withAlpha (0.16f));
        halo.addColour (0.36, Colours::transparentBlack); halo.addColour (0.64, Colours::transparentBlack);
        g.setGradientFill (halo); g.fillEllipse (rr);
        drawSpacedText (g, String (serviceNames[i]).toUpperCase(), { b.getX() - 30, b.getBottom() - 6, b.getWidth() + 60, 16 },
                        Fonts::label (12), Ink::print, Justification::centred);
        drawSpacedText (g, serviceDesc[i], { b.getX() - 40, b.getBottom() + 11, b.getWidth() + 80, 12 },
                        Fonts::label (8.5f, 0.12f), Ink::print.withAlpha (0.7f), Justification::centred);
    }
    for (int i = 0; i < 3; ++i)
    {
        const auto t = ServiceLayout::toggle (i).toFloat();
        drawSpacedText (g, toggleDesc[i], { t.getX() - 40, t.getBottom() + 6, t.getWidth() + 80, 12 },
                        Fonts::label (8.5f, 0.12f), Ink::print.withAlpha (0.7f), Justification::centred);
    }

    cached = img;
    return cached;
}

ServicePanel::ServicePanel (AudioProcessorValueTreeState& apvts, std::function<int()> gm, std::function<void (int)> sm)
    : character (spec ("Character", { "SSL", "", "", "", "SHADOW" }, 270, KnobSize::Small, 0xff151513, false)),
      link      (spec ("Stereo Link", { "0", "", "50", "", "100" }, 270, KnobSize::Small, 0xff151513, false)),
      tilt      (spec ("SC Tilt", { "-6", "", "-3", "", "0", "", "+3", "", "+6" }, 270, KnobSize::Small, 0xff151513, false)),
      liveOS    (spec ("Live OS", { "OFF", "2x", "4x", "8x" }, 135, KnobSize::Small, 0xffb0241b, true)),
      renderOS  (spec ("Render OS", { "SAME", "4x", "8x" }, 90, KnobSize::Small, 0xffb0241b, true)),
      meterCal  (spec ("Meter Cal", { "-18", "-14", "-12", "-10" }, 135, KnobSize::Small, 0xff151513, true)),
      getMonitor (std::move (gm)), setMonitor (std::move (sm))
{
    setSize (kPanelW, kPanelH);
    setOpaque (true);
    background = renderServiceBackground();

    lnf.setColour (BubbleComponent::backgroundColourId, Colour (0xf01c1b19));
    lnf.setColour (BubbleComponent::outlineColourId, Colour (0xff8d8a80));
    lnf.setColour (TooltipWindow::textColourId, Colour (0xffe6dcc3));

    VintageKnob* knobs[] = { &character, &link, &tilt, &liveOS, &renderOS, &meterCal };
    const char* ids[] = { ParamIDs::character, ParamIDs::link, ParamIDs::scTilt, ParamIDs::liveOS, ParamIDs::renderOS, ParamIDs::meterCal };
    for (int i = 0; i < 6; ++i)
    {
        knobs[i]->setBounds (ServiceLayout::knob (i).toNearestInt());
        knobs[i]->setLookAndFeel (&lnf);
        knobs[i]->setPopupDisplayEnabled (true, false, this);
        addAndMakeVisible (*knobs[i]);
        sliderAttachments.push_back (std::make_unique<SA> (apvts, ids[i], *knobs[i]));
        if (auto* p = apvts.getParameter (ids[i]))
            knobs[i]->setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
    }

    MetalToggle* toggles[] = { &scListen, &autoMakeup, &variance };
    for (int i = 0; i < 3; ++i) { toggles[i]->setBounds (ServiceLayout::toggle (i)); addAndMakeVisible (*toggles[i]); }
    buttonAttachments.push_back (std::make_unique<BA> (apvts, ParamIDs::autoMakeup, autoMakeup));
    buttonAttachments.push_back (std::make_unique<BA> (apvts, ParamIDs::variance, variance));
    scListen.onClick = [this] { if (setMonitor) setMonitor (scListen.getToggleState() ? 3 : 0); };
    timerCallback();
}

ServicePanel::~ServicePanel()
{
    stopTimer();
    for (auto* k : { &character, &link, &tilt, &liveOS, &renderOS, &meterCal })
        k->setLookAndFeel (nullptr);
}

void ServicePanel::visibilityChanged()
{
    if (isVisible()) startTimerHz (10); else stopTimer();
}

void ServicePanel::timerCallback()
{
    const bool listening = getMonitor && getMonitor() == 3;
    if (scListen.getToggleState() != listening) scListen.setToggleState (listening, dontSendNotification);
}

void ServicePanel::paint (Graphics& g)
{
    g.setImageResamplingQuality (Graphics::highResamplingQuality);
    g.drawImage (background, getLocalBounds().toFloat());
}

} // namespace gfui
