#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <map>

using APVTS = juce::AudioProcessorValueTreeState;

APVTS::ParameterLayout GlueForgeAudioProcessor::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    const int v = 1; // parametre sürümü (AU/VST3/AAX otomasyon uyumluluğu)

    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::threshold, v }, "Threshold",
        NormalisableRange<float> (-15.0f, 15.0f, 0.1f), -5.0f,
        AudioParameterFloatAttributes().withLabel ("dB")));

    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ParamIDs::ratio, v }, "Ratio",
        StringArray { "1.5:1", "2:1", "4:1", "10:1" }, 1));

    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ParamIDs::attack, v }, "Attack",
        StringArray { "0.1 ms", "0.3 ms", "1 ms", "3 ms", "10 ms", "30 ms" }, 4));

    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ParamIDs::release, v }, "Release",
        StringArray { "0.1 s", "0.3 s", "0.6 s", "1.2 s", "Auto", "Dual" }, 4));

    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::makeup, v }, "Make-Up",
        NormalisableRange<float> (0.0f, 15.0f, 0.1f), 0.0f,
        AudioParameterFloatAttributes().withLabel ("dB")));

    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::mix, v }, "Mix",
        NormalisableRange<float> (0.0f, 100.0f, 1.0f), 100.0f,
        AudioParameterFloatAttributes().withLabel ("%")));

    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ParamIDs::transformer, v }, "Transformer",
        StringArray { "Nickel", "Iron", "Steel" }, 1));

    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ParamIDs::scHpf, v }, "SC HPF",
        StringArray { "Off", "60 Hz", "90 Hz", "150 Hz" }, 1));

    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { ParamIDs::opto, v }, "Opto", true));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { ParamIDs::compIn, v }, "Comp In", true));

    // ── Faz 4: ses parametreleri
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::input, v }, "Input",
        NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f, AudioParameterFloatAttributes().withLabel ("dB")));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::output, v }, "Output",
        NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f, AudioParameterFloatAttributes().withLabel ("dB")));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ParamIDs::stereoMode, v }, "Stereo Mode",
        StringArray { "Stereo", "Mid", "Side" }, 0));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::character, v }, "Character",
        NormalisableRange<float> (0.0f, 100.0f, 1.0f), 18.0f, AudioParameterFloatAttributes().withLabel ("%")));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::link, v }, "Stereo Link",
        NormalisableRange<float> (0.0f, 100.0f, 1.0f), 100.0f, AudioParameterFloatAttributes().withLabel ("%")));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::scTilt, v }, "SC Tilt",
        NormalisableRange<float> (-6.0f, 6.0f, 0.1f), 0.0f, AudioParameterFloatAttributes().withLabel ("dB")));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { ParamIDs::autoMakeup, v }, "Auto Make-Up", false));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { ParamIDs::variance, v }, "Analog Variance", false));

    // ── Faz 4: ayar (ses dışı, otomasyona kapalı)
    const auto setup = AudioParameterChoiceAttributes().withAutomatable (false);
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ParamIDs::meterMode, v }, "Meter",
        StringArray { "GR", "Input", "Output" }, 0, setup));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ParamIDs::meterCal, v }, "Meter Cal (0 VU)",
        StringArray { "-18 dBFS", "-14 dBFS", "-12 dBFS", "-10 dBFS" }, 0, setup));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ParamIDs::liveOS, v }, "Live Oversampling",
        StringArray { "Off", "2x", "4x", "8x" }, 1, setup));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ParamIDs::renderOS, v }, "Render Oversampling",
        StringArray { "Same as live", "4x", "8x" }, 1, setup));

    return { p.begin(), p.end() };
}

GlueForgeAudioProcessor::GlueForgeAudioProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, &undoManager, "GlueForge", createLayout())
{
    pThreshold = apvts.getRawParameterValue (ParamIDs::threshold);
    pRatio     = apvts.getRawParameterValue (ParamIDs::ratio);
    pAttack    = apvts.getRawParameterValue (ParamIDs::attack);
    pRelease   = apvts.getRawParameterValue (ParamIDs::release);
    pMakeup    = apvts.getRawParameterValue (ParamIDs::makeup);
    pMix       = apvts.getRawParameterValue (ParamIDs::mix);
    pXformer   = apvts.getRawParameterValue (ParamIDs::transformer);
    pHpf       = apvts.getRawParameterValue (ParamIDs::scHpf);
    pOpto      = apvts.getRawParameterValue (ParamIDs::opto);
    pCompIn    = apvts.getRawParameterValue (ParamIDs::compIn);
    pInput     = apvts.getRawParameterValue (ParamIDs::input);
    pOutput    = apvts.getRawParameterValue (ParamIDs::output);
    pStereo    = apvts.getRawParameterValue (ParamIDs::stereoMode);
    pChar      = apvts.getRawParameterValue (ParamIDs::character);
    pLink      = apvts.getRawParameterValue (ParamIDs::link);
    pTilt      = apvts.getRawParameterValue (ParamIDs::scTilt);
    pAuto      = apvts.getRawParameterValue (ParamIDs::autoMakeup);
    pVar       = apvts.getRawParameterValue (ParamIDs::variance);
    pLiveOS    = apvts.getRawParameterValue (ParamIDs::liveOS);
    pRenderOS  = apvts.getRawParameterValue (ParamIDs::renderOS);

    apvts.addParameterListener (ParamIDs::liveOS, this);
    apvts.addParameterListener (ParamIDs::renderOS, this);
}

GlueForgeAudioProcessor::~GlueForgeAudioProcessor()
{
    cancelPendingUpdate();
    apvts.removeParameterListener (ParamIDs::liveOS, this);
    apvts.removeParameterListener (ParamIDs::renderOS, this);
}

bool GlueForgeAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

gf::Params GlueForgeAudioProcessor::readParams() const
{
    gf::Params p;
    p.thresholdKnob = pThreshold->load();
    p.ratioIdx      = juce::roundToInt (pRatio->load());
    p.attackIdx     = juce::roundToInt (pAttack->load());
    p.releaseIdx    = juce::roundToInt (pRelease->load());
    p.makeupDb      = pMakeup->load();
    p.mix           = pMix->load() * 0.01f;
    p.transformer   = juce::roundToInt (pXformer->load());
    p.hpfIdx        = juce::roundToInt (pHpf->load());
    p.opto          = pOpto->load() > 0.5f;
    p.compIn        = pCompIn->load() > 0.5f;
    p.monitor       = monitorMode.load();
    p.inputDb       = pInput->load();
    p.outputDb      = pOutput->load();
    p.stereoMode    = juce::roundToInt (pStereo->load());
    p.character     = pChar->load() * 0.01f;
    p.link          = pLink->load() * 0.01f;
    p.scTiltDb      = pTilt->load();
    p.autoMakeup    = pAuto->load() > 0.5f;
    p.variance      = pVar->load() > 0.5f;
    return p;
}

void GlueForgeAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const int numCh = juce::jmax (1, getTotalNumOutputChannels());
    baseRate = sampleRate;
    maxBlock = juce::jmax (1, samplesPerBlock);

    // FIR yarım bant (doğrusal faz): dry ve wet aynı süzgeçten geçer → Mix'te faz sorunu yok.
    // useIntegerLatency = false: JUCE'nin tamsayı gecikme için eklediği doğrusal enterpolasyonlu
    // kesirli gecikme tizleri kısıyor. Kesirli gecikmeyi yuvarlayıp bildiriyoruz (≤ yarım örnek).
    using OS = juce::dsp::Oversampling<float>;
    latencyTable[0] = 0;
    for (int k = 1; k <= 3; ++k)
    {
        os[k] = std::make_unique<OS> ((size_t) numCh, (size_t) k, OS::filterHalfBandFIREquiripple, true, false);
        os[k]->initProcessing ((size_t) maxBlock);
        latencyTable[k] = juce::roundToInt (os[k]->getLatencyInSamples());
    }
    padBuffer.setSize (numCh, juce::jmax (1, latencyTable[3] + 1));

    const int L = targetLatency();
    setLatencySamples (L);
    configureOversampling (factorFor (isNonRealtime()), L, isNonRealtime());
}

static int factorIndex (int factor) { return factor >= 8 ? 3 : factor >= 4 ? 2 : factor >= 2 ? 1 : 0; }

int GlueForgeAudioProcessor::factorFor (bool offline) const noexcept
{
    static const int live[4] = { 1, 2, 4, 8 };
    const int lf = live[juce::jlimit (0, 3, juce::roundToInt (pLiveOS->load()))];
    if (! offline) return lf;
    const int r = juce::jlimit (0, 2, juce::roundToInt (pRenderOS->load()));
    return r == 0 ? lf : (r == 1 ? 4 : 8);
}

int GlueForgeAudioProcessor::latencyFor (int factor) const noexcept { return latencyTable[factorIndex (factor)]; }

// Bildirilen gecikme = canlı ve render modlarının büyük olanı → render'a geçince telafi bozulmaz
int GlueForgeAudioProcessor::targetLatency() const noexcept
{
    return juce::jmax (latencyFor (factorFor (false)), latencyFor (factorFor (true)));
}

void GlueForgeAudioProcessor::configureOversampling (int factor, int latency, bool offline)
{
    const int k = factorIndex (factor);
    oversampler = (k == 0) ? nullptr : os[k].get();
    if (oversampler != nullptr) oversampler->reset();
    padLength = juce::jlimit (0, padBuffer.getNumSamples(), latency - latencyTable[k]);
    padBuffer.clear();
    padPos = 0;
    configuredLatency = latency;

    core.prepare (baseRate * factor);
    core.setParams (readParams());
    core.reset();
    currentFactor.store (factor);
    currentOffline.store (offline);
}

void GlueForgeAudioProcessor::parameterChanged (const juce::String&, float)
{
    triggerAsyncUpdate();   // gecikme bildirimi mesaj thread'inden
}

void GlueForgeAudioProcessor::handleAsyncUpdate()
{
    if (baseRate > 0 && os[1] != nullptr)
        setLatencySamples (targetLatency());
}

void GlueForgeAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numIn  = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();
    const int n = buffer.getNumSamples();
    for (int c = numIn; c < numOut; ++c)
        buffer.clear (c, 0, n);

    if (os[1] == nullptr || n == 0)
        return;

    // Render moduna geçiş ya da oversampling ayarı değişimi: önceden hazır süzgeçler, bellek ayırmaz
    {
        const bool offline = isNonRealtime();
        const int f = factorFor (offline), L = targetLatency();
        if (f != currentFactor.load() || L != configuredLatency || offline != currentOffline.load())
            configureOversampling (f, L, offline);
    }

    auto meanSquare = [&buffer, n] {
        float m = 0.0f;
        for (int c = 0; c < buffer.getNumChannels(); ++c)
        {
            const float r = buffer.getRMSLevel (c, 0, n);
            m = juce::jmax (m, r * r);
        }
        return m;
    };
    auto storeMax = [] (std::atomic<float>& a, float v) { if (v > a.load (std::memory_order_relaxed)) a.store (v, std::memory_order_relaxed); };
    // Güvenlik: host bozuk örnek (NaN / Inf) gönderirse sıfırla; aksi halde süzgeç durumları
    // kalıcı olarak bozulur ve plugin sonsuza dek sessiz/gürültülü kalır.
    for (int c = 0; c < buffer.getNumChannels(); ++c)
    {
        float* x = buffer.getWritePointer (c);
        for (int i = 0; i < n; ++i)
            if (! std::isfinite (x[i])) x[i] = 0.0f;
    }

    storeMax (inMs, meanSquare());

    core.setParams (readParams());

    if (oversampler == nullptr)   // Off: doğal örnek hızında
    {
        core.process (buffer.getWritePointer (0), buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr, n);
    }
    else
    {
        juce::dsp::AudioBlock<float> full (buffer);
        const auto total = full.getNumSamples();
        // Host prepareToPlay'de bildirdiğinden büyük blok gönderirse parça parça işle
        for (size_t start = 0; start < total; start += (size_t) maxBlock)
        {
            auto block = full.getSubBlock (start, juce::jmin ((size_t) maxBlock, total - start));
            auto osBlock = oversampler->processSamplesUp (block);
            float* l = osBlock.getChannelPointer (0);
            float* r = osBlock.getNumChannels() > 1 ? osBlock.getChannelPointer (1) : nullptr;
            core.process (l, r, (int) osBlock.getNumSamples());
            oversampler->processSamplesDown (block);
        }
    }

    // gecikme eşitleme hattı
    if (padLength > 0)
    {
        int p = padPos;
        for (int c = 0; c < juce::jmin (buffer.getNumChannels(), padBuffer.getNumChannels()); ++c)
        {
            float* x = buffer.getWritePointer (c);
            float* d = padBuffer.getWritePointer (c);
            p = padPos;
            for (int i = 0; i < n; ++i)
            {
                const float t = d[p]; d[p] = x[i]; x[i] = t;
                if (++p == padLength) p = 0;
            }
        }
        padPos = p;
    }

    // Son savunma: herhangi bir nedenle sonlu olmayan çıkış → bloğu sustur, iç durumu sıfırla
    bool finite = true;
    for (int c = 0; c < buffer.getNumChannels() && finite; ++c)
    {
        const float* x = buffer.getReadPointer (c);
        for (int i = 0; i < n; ++i) if (! std::isfinite (x[i])) { finite = false; break; }
    }
    if (! finite)
    {
        buffer.clear();
        configureOversampling (currentFactor.load(), configuredLatency, currentOffline.load());
    }

    storeMax (outMs, meanSquare());
}

// ─────────────────────────── A/B ───────────────────────────
void GlueForgeAudioProcessor::selectSlot (int slot)
{
    slot = juce::jlimit (0, 1, slot);
    if (slot == activeSlot) return;
    slots[activeSlot] = apvts.copyState();
    if (! slots[slot].isValid())
        slots[slot] = apvts.copyState();          // ilk kez: B, A'nın kopyasıyla başlar

    // metre / oversampling ayarları A/B'den etkilenmez
    std::map<juce::String, float> keep;
    for (auto* prm : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (prm); rp != nullptr && ParamIDs::isSetupParam (rp->getParameterID()))
            keep[rp->getParameterID()] = rp->getValue();

    apvts.replaceState (slots[slot].createCopy());
    for (auto& [id, v] : keep)
        if (auto* rp = apvts.getParameter (id)) rp->setValueNotifyingHost (v);
    activeSlot = slot;
    undoManager.clearUndoHistory();
}

void GlueForgeAudioProcessor::copyActiveToOther()
{
    slots[1 - activeSlot] = apvts.copyState();
}

// ─────────────────────────── durum ───────────────────────────
void GlueForgeAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::ValueTree root ("GlueForgeState");
    root.setProperty ("version", 3, nullptr);
    root.setProperty ("monitor", monitorMode.load(), nullptr);
    root.setProperty ("activeSlot", activeSlot, nullptr);
    root.setProperty ("presetName", presets.getCurrentName(), nullptr);
    root.setProperty ("presetIsUser", presets.isCurrentUser(), nullptr);
    root.appendChild (apvts.copyState(), nullptr);

    const int other = 1 - activeSlot;
    if (slots[other].isValid())
    {
        juce::ValueTree s ("OtherSlot");
        s.appendChild (slots[other].createCopy(), nullptr);
        root.appendChild (s, nullptr);
    }

    if (auto xml = root.createXml())
        copyXmlToBinary (*xml, destData);
}

void GlueForgeAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr) return;

    if (xml->hasTagName (apvts.state.getType()))        // Faz 1-2 oturumları
    {
        apvts.replaceState (juce::ValueTree::fromXml (*xml));
        return;
    }
    if (! xml->hasTagName ("GlueForgeState")) return;

    const auto root = juce::ValueTree::fromXml (*xml);
    const auto params = root.getChildWithName (apvts.state.getType());
    if (params.isValid())
        apvts.replaceState (params.createCopy());

    activeSlot = juce::jlimit (0, 1, (int) root.getProperty ("activeSlot", 0));
    slots[activeSlot] = {};
    slots[1 - activeSlot] = {};
    const auto other = root.getChildWithName ("OtherSlot");
    if (other.isValid() && other.getNumChildren() > 0)
        slots[1 - activeSlot] = other.getChild (0).createCopy();

    setMonitorMode ((int) root.getProperty ("monitor", 0));
    presets.setCurrentName (root.getProperty ("presetName", "Default").toString());
    presets.setCurrentIsUser ((bool) root.getProperty ("presetIsUser", false));
    undoManager.clearUndoHistory();
}

juce::AudioProcessorEditor* GlueForgeAudioProcessor::createEditor()
{
    return new GlueForgeAudioProcessorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new GlueForgeAudioProcessor();
}
