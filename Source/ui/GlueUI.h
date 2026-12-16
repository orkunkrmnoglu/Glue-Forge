/*
  GlueForge – Faz 2 arayüzü
  Tasarımdaki gerçekçi vintage panelin JUCE karşılığı.

  Performans: tüm statik "baskı" (gümüş gövde, fırça izi, kararma, çizikler, vidalar,
  isim plakası, yazılar, VU kadranı, düğme gövdeleri) editör açılırken BİR kez 2x
  çözünürlükte görüntüye çizilir. Sonrasında her karede yalnız düğme göstergeleri,
  anahtar kolu, COMP IN ışığı ve VU ibresi çizilir.
*/
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <map>

namespace gfui
{
constexpr int   kPanelW = 1360;
constexpr int   kPanelH = 480;
constexpr float kArt    = 2.0f;   // önbellek görüntülerinin çözünürlük çarpanı

// Önbellek: yazı tipleri ve çizilmiş görüntüler. Açık editör kalmayınca serbest bırakılır
// (statik değişkende tutmak plugin kapanırken JUCE sızıntı uyarısına / çökmesine yol açar).
struct ArtCache
{
    juce::Typeface::Ptr semi, bold, cinzel;
    juce::Image metalBase, background, serviceBackground, vuFace, vuGlass;
    std::map<int, juce::Image> knobs;
};

// ─────────────────────────── yazı tipleri / renkler ───────────────────────────
namespace Fonts
{
    juce::Font label (float pointHeight, float kerning = 0.14f);   // Barlow Condensed SemiBold
    juce::Font labelBold (float pointHeight, float kerning = 0.1f); // Barlow Condensed Bold
    juce::Font brand (float pointHeight, float kerning = 0.04f);    // Cinzel
}

namespace Ink
{
    const juce::Colour print   { 0xff22211e };  // gümüş üstüne siyah serigrafi
    const juce::Colour active  { 0xff9a1c12 };  // seçili kademe
    const juce::Colour faded   { 0xff55534d };
}

// ─────────────────────────── önbellek çizimleri ───────────────────────────
juce::Image renderPanelBackground();
juce::Image renderServiceBackground();
juce::Image renderKnobBody (float diameter, float margin);
juce::Image renderVUFace();
juce::Image renderVUGlass();

void drawScrew (juce::Graphics&, juce::Rectangle<float> r, float slotAngleRad);
void drawSpacedText (juce::Graphics&, const juce::String&, juce::Rectangle<float>, const juce::Font&,
                     juce::Colour, juce::Justification, bool embossed = true);

// ─────────────────────────── düğme ───────────────────────────
enum class KnobSize { Big, Small, Tiny };   // 70 / 48 / 38 px gövde

struct KnobSpec
{
    juce::String name;
    juce::StringArray marks;   // boş dize = yalnız nokta
    float spanDeg   = 270.0f;
    KnobSize size   = KnobSize::Big;
    juce::Colour line { 0xff151513 };
    bool  stepped   = false;   // seçili kademe kırmızı yazılsın
};

class VintageKnob : public juce::Slider
{
public:
    explicit VintageKnob (KnobSpec);
    void paint (juce::Graphics&) override;
    bool hitTest (int x, int y) override;
    float boxSize() const noexcept { return spec.size == KnobSize::Big ? 140.0f : spec.size == KnobSize::Small ? 112.0f : 96.0f; }

private:
    KnobSpec spec;
    float diameter, margin = 18.0f;
    juce::Image body;
};

// ─────────────────────────── OPTO metal toggle ───────────────────────────
class MetalToggle : public juce::Button
{
public:
    explicit MetalToggle (const juce::String& name = "OPTO");
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
};

// ─────────────────────────── COMP IN ışıklı buton ───────────────────────────
class LampButton : public juce::Button
{
public:
    LampButton();
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
};

// ─────────────────────────── VU (kazanç azaltımı) ───────────────────────────
class GRMeter : public juce::Component
{
public:
    GRMeter();
    void setGainReduction (float db);   // timer'dan; balistik içeride
    // mod 0: GR (dış ölçek) · 1/2: giriş/çıkış seviyesi (iç VU ölçeği); dbfs = RMS, cal = 0 VU'nun dBFS karşılığı
    void setLevel (int mode, float dbfs, float cal);
    void paint (juce::Graphics&) override;

private:
    float shown = 0.0f;     // gösterilen değer (GR dB ya da VU)
    int   mode = 0;
    juce::Image face, glass;
};

float vuAngleDeg (float grDb);
float vuScaleAngleDeg (float vu);   // -20 … +3 VU

// ─────────────────────────── panel ───────────────────────────
// ─────────────────────────── servis sayfası ───────────────────────────
class ServicePanel : public juce::Component, private juce::Timer
{
public:
    ServicePanel (juce::AudioProcessorValueTreeState&, std::function<int()> getMonitor, std::function<void (int)> setMonitor);
    ~ServicePanel() override;
    void paint (juce::Graphics&) override;
    void visibilityChanged() override;
private:
    void timerCallback() override;
    juce::SharedResourcePointer<ArtCache> art;
    juce::Image background;
    VintageKnob character, link, tilt, liveOS, renderOS, meterCal;
    MetalToggle scListen { "SC LISTEN" }, autoMakeup { "AUTO MAKE-UP" }, variance { "ANALOG VARIANCE" };
    std::function<int()> getMonitor;
    std::function<void (int)> setMonitor;
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;
    std::vector<std::unique_ptr<SA>> sliderAttachments;
    std::vector<std::unique_ptr<BA>> buttonAttachments;
    juce::LookAndFeel_V4 lnf;
};

class Panel : public juce::Component
{
public:
    explicit Panel (juce::AudioProcessorValueTreeState&);
    ~Panel() override;
    void paint (juce::Graphics&) override;
    GRMeter meter;

private:
    juce::SharedResourcePointer<ArtCache> art;   // önce oluşur, en son yok olur
    juce::Image background;

    VintageKnob threshold, ratio, attack, release, makeup, mix, transformer, hpf, input, output, msMode, meterSel;
    MetalToggle opto;
    LampButton compIn;

    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;
    std::vector<std::unique_ptr<SA>> sliderAttachments;
    std::vector<std::unique_ptr<BA>> buttonAttachments;

    juce::LookAndFeel_V4 lnf;
};

} // namespace gfui
