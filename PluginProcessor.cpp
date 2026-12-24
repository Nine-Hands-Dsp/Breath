#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

//==============================================================================
AudioProcessorValueTreeState::ParameterLayout BreathProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout l;
    const auto dB = AudioParameterFloatAttributes().withLabel ("dB");
    const auto pc = AudioParameterFloatAttributes().withLabel ("%");
    l.add (std::make_unique<AudioParameterBool>   (ParameterID { "power", 1 }, "Power", true));
    l.add (std::make_unique<AudioParameterFloat>  (ParameterID { "midAir", 1 }, "Mid Air", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f, pc));
    l.add (std::make_unique<AudioParameterFloat>  (ParameterID { "highAir", 1 }, "High Air", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f, pc));
    l.add (std::make_unique<AudioParameterBool>   (ParameterID { "link", 1 }, "Link", false));
    l.add (std::make_unique<AudioParameterFloat>  (ParameterID { "trim", 1 }, "Trim", NormalisableRange<float> (-12.0f, 12.0f, 0.01f), 0.0f, dB));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "quality", 1 }, "Oversampling", StringArray { "Off", "2x", "4x" }, 0));
    l.add (std::make_unique<AudioParameterBool>   (ParameterID { "stereoLink", 1 }, "Stereo Link", true));
    return l;
}

//==============================================================================
BreathProcessor::BreathProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "BREATH", createLayout())
{
    auto g = [this] (const char* id) { return apvts.getRawParameterValue (id); };
    prm = { g ("power"), g ("midAir"), g ("highAir"), g ("link"), g ("trim"), g ("quality"), g ("stereoLink") };
    for (int i = 0; i < 3; ++i)
        osObj[i] = std::make_unique<dsp::Oversampling<float>> (2, (size_t) i, dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true);
    for (int c = 0; c < 2; ++c) { outPeak[c] = 0.0f; outMs[c] = 0.0f; outMsCount[c] = 0; }
    for (int i = 0; i < 128; ++i) { ccMap[i] = -1; ccMin[i] = 127; ccMax[i] = 0; }
    for (int i = 0; i < kMaxParams; ++i) { pendingValue[i] = 0.0f; pendingSet[i] = false; }
    jassert (getParameters().size() <= kMaxParams);
    startTimerHz (60);
}

BreathProcessor::~BreathProcessor() { stopTimer(); }

bool BreathProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    if (in != out) return false;
    return out == AudioChannelSet::mono() || out == AudioChannelSet::stereo();
}

int BreathProcessor::latencyFor (int osIdx) const
{
    return (int) std::lround (osObj[jlimit (0, 2, osIdx)]->getLatencyInSamples());
}

void BreathProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    currentRate = sampleRate;
    maxBlock = jmax (64, samplesPerBlock);
    for (auto& o : osObj) { o->initProcessing ((size_t) maxBlock); o->reset(); }
    int maxLat = 0;
    for (int i = 0; i < 3; ++i) maxLat = jmax (maxLat, latencyFor (i));
    for (auto& d : dryDl) d.prepare (maxLat + 8);
    dry.setSize (2, maxBlock);
    trimSm = Decibels::decibelsToGain ((double) prm.trim->load());
    powerSm = prm.power->load() > 0.5f ? 1.0 : 0.0;
    engine.setAmounts (prm.midAir->load() * 0.01, prm.highAir->load() * 0.01);
    activeOs = -1;
    configure ((int) prm.quality->load());
    setLatencySamples (latencyNow.load());
}

void BreathProcessor::configure (int osIdx)
{
    activeOs = jlimit (0, 2, osIdx);
    osObj[activeOs]->reset();
    engine.prepare (sr * osFactor (activeOs));
    const int lat = latencyFor (activeOs);
    for (auto& d : dryDl) { d.clear(); d.setDelay (lat); }
    latencyNow = lat;
}

void BreathProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    ScopedNoDenormals noDenormals;
    const int numCh = jmin (2, buffer.getNumChannels());
    const int n = buffer.getNumSamples();
    for (int c = numCh; c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, n);
    if (n == 0 || numCh == 0) return;
    if (n > maxBlock)                                           // bloc plus grand qu'annoncé : découpé, jamais d'allocation
    {
        for (int s0 = 0; s0 < n; s0 += maxBlock)
        {
            AudioBuffer<float> part (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), s0, jmin (maxBlock, n - s0));
            processBlock (part, midi);
        }
        return;
    }

    //-------------------------------------------------------------- MIDI : Learn + CC appris (file vers le thread de messages)
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (! m.isController()) continue;
        const int cc = m.getControllerNumber(), v = m.getControllerValue();
        const int lp = learnParam.load();
        if (lp >= 0)
        {
            for (auto& x : ccMap) if (x.load() == lp) x = -1;
            ccMap[cc] = lp; learnParam = -1; lastLearnedCc = cc;
            ccMin[cc] = v; ccMax[cc] = v;
        }
        const int pi = ccMap[cc].load();
        if (pi < 0 || pi >= kMaxParams) continue;
        if (v < ccMin[cc].load()) ccMin[cc] = v;
        if (v > ccMax[cc].load()) ccMax[cc] = v;
        const int lo = ccMin[cc].load(), hi = ccMax[cc].load();
        float x = (float) v / 127.0f;                                     // course apprise : 0 et 100 % exacts
        if (hi - lo >= 64) x = jlimit (0.0f, 1.0f, ((float) (v - lo) - 1.0f) / jmax (1.0f, (float) (hi - lo) - 2.0f));
        pendingValue[pi] = x;
        pendingSet[pi] = true;
    }
    midi.clear();

    //-------------------------------------------------------------- réglages du bloc
    const int osIdx = jlimit (0, 2, (int) prm.quality->load());
    if (osIdx != activeOs) { configure (osIdx); fadeIn = (int) (0.03 * sr); }
    engine.setAmounts (prm.midAir->load() * 0.01, prm.highAir->load() * 0.01);
    engine.link = prm.stereoLink->load() > 0.5f ? 1.0 : 0.0;

    for (int c = 0; c < numCh; ++c) dry.copyFrom (c, 0, buffer, c, 0, n);

    //-------------------------------------------------------------- moteur suréchantillonné
    {
        dsp::AudioBlock<float> blk (buffer.getArrayOfWritePointers(), (size_t) numCh, (size_t) n);
        auto up = osObj[activeOs]->processSamplesUp (blk);
        float* uL = up.getChannelPointer (0);
        float* uR = numCh > 1 ? up.getChannelPointer (1) : uL;
        const int nu = (int) up.getNumSamples();
        engine.shownMid = engine.shownHigh = engine.shownLevel = 0.0;
        for (int j = 0; j < nu; ++j)
        {
            double a = uL[j], b = numCh > 1 ? uR[j] : 0.0;
            engine.process (a, b, numCh);
            uL[j] = (float) a; if (numCh > 1) uR[j] = (float) b;
        }
        osObj[activeOs]->processSamplesDown (blk);
    }

    //-------------------------------------------------------------- TRIM, bypass, mesures
    const double trimT = Decibels::decibelsToGain ((double) prm.trim->load());
    const double powerT = prm.power->load() > 0.5f ? 1.0 : 0.0;
    const double aSm = 1.0 - std::exp (-1.0 / (0.02 * sr));
    const double aTrim = 1.0 - std::exp (-1.0 / (0.001 * sr));            // TRIM suit en ~3 ms
    const int fadeLen = jmax (1, (int) (0.03 * sr));
    float pk[2] = { 0, 0 }; double ms[2] = { 0, 0 };
    bool clip = false;
    for (int i = 0; i < n; ++i)
    {
        trimSm += (trimT - trimSm) * aTrim;
        powerSm += (powerT - powerSm) * aSm;
        double fade = 1.0;
        if (fadeIn > 0) { fade = 1.0 - (double) fadeIn / fadeLen; --fadeIn; }
        for (int c = 0; c < numCh; ++c)
        {
            float* o = buffer.getWritePointer (c);
            const double d = dryDl[c].push (dry.getSample (c, i));
            const double wet = (double) o[i] * trimSm;
            const double on = d + fade * (wet - d);                      // après un changement de suréchantillonnage : fondu depuis le direct
            const double y = d + powerSm * (on - d);
            o[i] = (float) y;
            pk[c] = jmax (pk[c], (float) std::abs (y));
            ms[c] += y * y;
            if (std::abs (y) > 1.0) clip = true;
        }
    }

    //-------------------------------------------------------------- vers l'interface
    auto maxAtomic = [] (std::atomic<float>& a, float v) { float o = a.load(); while (v > o && ! a.compare_exchange_weak (o, v)) {} };
    for (int c = 0; c < 2; ++c)
    {
        const int sc = numCh > 1 ? c : 0;
        maxAtomic (outPeak[c], pk[sc]);
        // somme ajoutée sans perte si l'interface lit en même temps (compare-exchange) ;
        // interface fermée : on ne garde qu'environ la dernière seconde (la première lecture reste juste)
        float o = outMs[c].load();
        const bool tooLong = outMsCount[c].load() > (int) sr;
        while (! outMs[c].compare_exchange_weak (o, (tooLong ? o * 0.5f : o) + (float) ms[sc])) {}
        if (tooLong) outMsCount[c] = outMsCount[c].load() / 2;
        outMsCount[c] += n;
    }
    if (clip) clipped = true;
    const float on = (float) powerSm;
    hfLevel   = (float) breath::gainToDb (engine.shownLevel);
    midBoost  = (float) engine.shownMid  * on;
    highBoost = (float) engine.shownHigh * on;
}

//==============================================================================
void BreathProcessor::timerCallback()
{
    auto& params = getParameters();
    for (int i = 0; i < params.size() && i < kMaxParams; ++i)
        if (pendingSet[i].exchange (false))
        {
            auto* p = params[i];
            p->beginChangeGesture();
            p->setValueNotifyingHost (pendingValue[i].load());
            p->endChangeGesture();
        }

    // LINK : comme , les deux réglages bougent ensemble (même écart), d'où que vienne le changement
    auto* pm = apvts.getParameter ("midAir");
    auto* ph = apvts.getParameter ("highAir");
    const float m = pm->getValue(), h = ph->getValue();
    if (lastMid >= 0.0f && prm.link->load() > 0.5f)
    {
        const float dm = m - lastMid, dh = h - lastHigh;
        if (std::abs (dm) > 1.0e-6f && std::abs (dh) < 1.0e-6f)      { const float v = jlimit (0.0f, 1.0f, h + dm); ph->setValueNotifyingHost (v); }
        else if (std::abs (dh) > 1.0e-6f && std::abs (dm) < 1.0e-6f) { const float v = jlimit (0.0f, 1.0f, m + dh); pm->setValueNotifyingHost (v); }
    }
    lastMid = pm->getValue(); lastHigh = ph->getValue();

    if (latencyNow.load() != getLatencySamples()) setLatencySamples (latencyNow.load());
}

void BreathProcessor::setParam (const char* id, float realValue)
{
    if (auto* p = apvts.getParameter (id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (realValue));
        p->endChangeGesture();
    }
}

int BreathProcessor::paramIndexOf (const String& id) const
{
    auto& params = getParameters();
    for (int i = 0; i < params.size(); ++i)
        if (auto* wp = dynamic_cast<AudioProcessorParameterWithID*> (params[i]))
            if (wp->paramID == id) return i;
    return -1;
}

int BreathProcessor::ccForParam (int pi) const
{
    for (int c = 0; c < 128; ++c) if (ccMap[c].load() == pi) return c;
    return -1;
}

void BreathProcessor::clearMidiFor (int pi)
{
    for (auto& x : ccMap) if (x.load() == pi) x = -1;
    if (learnParam.load() == pi) learnParam = -1;
}

//==============================================================================
const std::vector<BreathProcessor::FactoryPreset>& BreathProcessor::factoryPresets()
{
    static const std::vector<FactoryPreset> p = {
        { "Default", {} },
        { "Lead Vocal Presence", { { "midAir", 45.0f }, { "highAir", 30.0f }, { "trim", -1.0f } } },
        { "Lead Vocal Air", { { "midAir", 25.0f }, { "highAir", 60.0f }, { "trim", -1.0f } } },
        { "Backing Vocals Shine", { { "midAir", 20.0f }, { "highAir", 70.0f }, { "trim", -1.5f } } },
        { "Rap Vocal Upfront", { { "midAir", 60.0f }, { "highAir", 35.0f }, { "trim", -1.5f } } },
        { "Acoustic Guitar Sparkle", { { "midAir", 30.0f }, { "highAir", 50.0f }, { "trim", -1.0f } } },
        { "Distorted Guitars Bite", { { "midAir", 35.0f }, { "highAir", 15.0f }, { "trim", -0.5f } } },
        { "Drum Overheads", { { "midAir", 15.0f }, { "highAir", 55.0f }, { "trim", -1.0f } } },
        { "Snare Snap", { { "midAir", 50.0f }, { "highAir", 25.0f }, { "trim", -1.0f } } },
        { "Piano & Keys Clarity", { { "midAir", 35.0f }, { "highAir", 30.0f }, { "trim", -1.0f } } },
        { "Mix Bus Air", { { "midAir", 15.0f }, { "highAir", 30.0f }, { "link", 1.0f }, { "trim", -0.5f } } },
        { "Master Sheen", { { "midAir", 10.0f }, { "highAir", 20.0f }, { "link", 1.0f }, { "trim", -0.3f } } },
        { "Dull Recording Rescue", { { "midAir", 55.0f }, { "highAir", 65.0f }, { "trim", -2.0f } } },
        { "Full Air", { { "midAir", 100.0f }, { "highAir", 100.0f }, { "link", 1.0f }, { "trim", -3.0f } } },
    };
    return p;
}

int BreathProcessor::getNumPrograms() { return (int) factoryPresets().size(); }
const String BreathProcessor::getProgramName (int i) { return isPositiveAndBelow (i, (int) factoryPresets().size()) ? String (factoryPresets()[(size_t) i].name) : String(); }
void BreathProcessor::setCurrentProgram (int i) { if (isPositiveAndBelow (i, getNumPrograms())) loadFactoryPreset (i); }

// les presets ne touchent ni à Power, ni au suréchantillonnage, ni à la liaison stéréo
static bool isPresetParam (const String& id) { return id != "power" && id != "quality" && id != "stereoLink"; }

void BreathProcessor::loadFactoryPreset (int index)
{
    const auto& fp = factoryPresets()[(size_t) jlimit (0, (int) factoryPresets().size() - 1, index)];
    // chaque réglage passe DIRECTEMENT à sa valeur finale (valeur du preset, sinon défaut) : jamais d'état intermédiaire
    for (auto* p : getParameters())
        if (auto* wp = dynamic_cast<RangedAudioParameter*> (p))
            if (isPresetParam (wp->paramID))
            {
                float v = wp->getDefaultValue();
                for (const auto& kv : fp.values)
                    if (wp->paramID == kv.first) v = wp->convertTo0to1 (kv.second);
                if (std::abs (wp->getValue() - v) > 1.0e-7f) wp->setValueNotifyingHost (v);
            }
    ++presetSerial;
    lastMid = apvts.getParameter ("midAir")->getValue();     // le chargement ne déclenche pas LINK
    lastHigh = apvts.getParameter ("highAir")->getValue();
    currentPreset = index;
    presetName = fp.name;
    presetDirty = false;
}

ValueTree BreathProcessor::savePresetTree() const
{
    ValueTree t ("BREATHPRESET");
    for (auto* p : getParameters())
        if (auto* wp = dynamic_cast<AudioProcessorParameterWithID*> (p))
            if (isPresetParam (wp->paramID))
                t.setProperty (wp->paramID, p->getValue(), nullptr);
    return t;
}

void BreathProcessor::loadPresetTree (const ValueTree& t, const String& name)
{
    for (auto* p : getParameters())
        if (auto* wp = dynamic_cast<AudioProcessorParameterWithID*> (p))
            if (isPresetParam (wp->paramID) && t.hasProperty (wp->paramID))
                p->setValueNotifyingHost ((float) t[wp->paramID]);
    lastMid = apvts.getParameter ("midAir")->getValue();
    lastHigh = apvts.getParameter ("highAir")->getValue();
    presetName = name;
    currentPreset = -1;
    presetDirty = false;
    ++presetSerial;
}

//==============================================================================
void BreathProcessor::getStateInformation (MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("uiSize", uiSizeIdx.load(), nullptr);
    state.setProperty ("glow", glowIdx.load(), nullptr);
    state.setProperty ("preset", currentPreset.load(), nullptr);
    state.setProperty ("presetName", presetName, nullptr);
    state.setProperty ("presetDirty", presetDirty.load(), nullptr);
    String map;
    for (int c = 0; c < 128; ++c)
        if (ccMap[c].load() >= 0)
            if (auto* wp = dynamic_cast<AudioProcessorParameterWithID*> (getParameters()[ccMap[c].load()]))
                map << c << "=" << wp->paramID << ";";
    state.setProperty ("midiMap", map, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void BreathProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
    {
        auto t = ValueTree::fromXml (*xml);
        if (! t.isValid()) return;
        apvts.replaceState (t);
        uiSizeIdx    = (int) t.getProperty ("uiSize", -1);
        uiSizeIdx = -1;   // NINEHANDS_SIZE_SESSION : la fenetre rouvre a la taille par defaut du plugin (taille de l'instance gardee pendant la session seulement)
        glowIdx      = (int) t.getProperty ("glow", 2);
        currentPreset = (int) t.getProperty ("preset", 0);
        presetName   = t.getProperty ("presetName", "Default").toString();
        presetDirty  = (bool) t.getProperty ("presetDirty", false);
        ++presetSerial;
        lastMid = lastHigh = -1.0f;
        for (auto& x : ccMap) x = -1;
        for (auto& e : StringArray::fromTokens (t.getProperty ("midiMap").toString(), ";", ""))
        {
            const int c = e.upToFirstOccurrenceOf ("=", false, false).getIntValue();
            const int pi = paramIndexOf (e.fromFirstOccurrenceOf ("=", false, false));
            if (isPositiveAndBelow (c, 128) && pi >= 0) ccMap[c] = pi;
        }
    }
}

AudioProcessorEditor* BreathProcessor::createEditor() { return new BreathEditor (*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new BreathProcessor(); }
