#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "dsp/GlueCore.h"
#include "PresetManager.h"

namespace ParamIDs
{
    inline constexpr const char* threshold   = "threshold";
    inline constexpr const char* ratio       = "ratio";
    inline constexpr const char* attack      = "attack";
    inline constexpr const char* release     = "release";
    inline constexpr const char* makeup      = "makeup";
    inline constexpr const char* mix         = "mix";
    inline constexpr const char* transformer = "transformer";
    inline constexpr const char* scHpf       = "schpf";
    inline constexpr const char* opto        = "opto";
    inline constexpr const char* compIn      = "compin";
    // Faz 4
    inline constexpr const char* input       = "input";
    inline constexpr const char* output      = "output";
    inline constexpr const char* stereoMode  = "stereomode";
    inline constexpr const char* character   = "character";
    inline constexpr const char* link        = "link";
    inline constexpr const char* scTilt      = "sctilt";
    inline constexpr const char* autoMakeup  = "automakeup";
    inline constexpr const char* variance    = "variance";
    // ses dışı ayarlar (presetlere girmez, A/B'de korunur, otomasyona kapalı)
    inline constexpr const char* meterMode   = "metermode";
    inline constexpr const char* meterCal    = "metercal";
    inline constexpr const char* liveOS      = "liveos";
    inline constexpr const char* renderOS    = "renderos";

    inline bool isSetupParam (const juce::String& id)
    {
        return id == meterMode || id == meterCal || id == liveOS || id == renderOS;
    }
}

class GlueForgeAudioProcessor : public juce::AudioProcessor,
                                private juce::AudioProcessorValueTreeState::Listener,
                                private juce::AsyncUpdater
{
public:
    GlueForgeAudioProcessor();
    ~GlueForgeAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // UI için: son okumadan beri en yüksek kazanç azaltımı, dB
    float popGainReductionDb() noexcept { return core.popGainReductionDb(); }
    float matchGainDb() const noexcept  { return core.matchGainDb(); }
    float autoMakeupDb() const noexcept { return core.autoMakeupDb(); }
    // VU IN/OUT için: son okumadan beri en yüksek RMS (dBFS)
    float popInputDb() noexcept  { return juce::Decibels::gainToDecibels (std::sqrt (inMs.exchange (0.0f)), -100.0f); }
    float popOutputDb() noexcept { return juce::Decibels::gainToDecibels (std::sqrt (outMs.exchange (0.0f)), -100.0f); }

    // ── izleme: 0 normal · 1 level-matched bypass · 2 delta · 3 sidechain dinleme
    void setMonitorMode (int m) noexcept { monitorMode.store (juce::jlimit (0, 3, m)); }
    int  getMonitorMode() const noexcept { return monitorMode.load(); }

    // ── A/B karşılaştırma (mesaj thread'i)
    int  getActiveSlot() const noexcept { return activeSlot; }
    void selectSlot (int slot);          // 0 = A, 1 = B
    void copyActiveToOther();

    // ── oversampling: canlı (Off/2x/4x/8x) ve render (Aynı/4x/8x); gecikme iki modda aynı tutulur
    int  getCurrentOversampling() const noexcept { return currentFactor.load(); }   // 1, 2, 4, 8
    bool isRenderMode() const noexcept { return currentOffline.load(); }
    bool isUsing4x() const noexcept { return currentFactor.load() == 4; }

    juce::UndoManager undoManager;       // apvts'den ÖNCE tanımlı olmalı
    juce::AudioProcessorValueTreeState apvts;
    PresetManager presets { apvts, undoManager };
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

private:
    gf::Params readParams() const;

    void parameterChanged (const juce::String& id, float) override;
    void handleAsyncUpdate() override;
    int  factorFor (bool offline) const noexcept;
    int  latencyFor (int factor) const noexcept;
    int  targetLatency() const noexcept;
    void configureOversampling (int factor, int latency, bool offline);

    // 2x / 4x / 8x süzgeçler prepare'de hazırlanır → mod değişiminde bellek ayırma yok
    std::unique_ptr<juce::dsp::Oversampling<float>> os[4];   // [1]=2x, [2]=4x, [3]=8x ([0] kullanılmaz = Off)
    juce::dsp::Oversampling<float>* oversampler = nullptr;
    int latencyTable[4] = { 0, 0, 0, 0 };
    int configuredLatency = -1;
    std::atomic<int>  currentFactor { 2 };
    std::atomic<bool> currentOffline { false };
    std::atomic<float> inMs { 0.0f }, outMs { 0.0f };
    gf::GlueCore core;
    int maxBlock = 512;
    double baseRate = 44100.0;
    int reportedLatency = 0;

    // 2x modunda gecikmeyi 4x ile eşitlemek için ek (tamsayı) gecikme hattı
    juce::AudioBuffer<float> padBuffer;
    int padLength = 0, padPos = 0;

    std::atomic<int>  monitorMode { 0 };

    int activeSlot = 0;
    juce::ValueTree slots[2];

    std::atomic<float>* pThreshold = nullptr; std::atomic<float>* pRatio = nullptr;
    std::atomic<float>* pAttack = nullptr;    std::atomic<float>* pRelease = nullptr;
    std::atomic<float>* pMakeup = nullptr;    std::atomic<float>* pMix = nullptr;
    std::atomic<float>* pXformer = nullptr;   std::atomic<float>* pHpf = nullptr;
    std::atomic<float>* pOpto = nullptr;      std::atomic<float>* pCompIn = nullptr;
    std::atomic<float>* pInput = nullptr;     std::atomic<float>* pOutput = nullptr;
    std::atomic<float>* pStereo = nullptr;    std::atomic<float>* pChar = nullptr;
    std::atomic<float>* pLink = nullptr;      std::atomic<float>* pTilt = nullptr;
    std::atomic<float>* pAuto = nullptr;      std::atomic<float>* pVar = nullptr;
    std::atomic<float>* pLiveOS = nullptr;    std::atomic<float>* pRenderOS = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GlueForgeAudioProcessor)
};
