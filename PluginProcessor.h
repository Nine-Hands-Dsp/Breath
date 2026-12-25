#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include "BreathDsp.h"
#include "NineHandsSize.h"

//==============================================================================
// Breath (NINE HANDS | DSP) : processeur d'aigus dynamique
//==============================================================================
class BreathProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    BreathProcessor();
    ~BreathProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return juce::jmax (0, currentPreset.load()); }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //------------------------------------------------------------------ paramètres
    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    struct P { std::atomic<float> *power, *midAir, *highAir, *link, *trim, *quality, *stereoLink; } prm {};
    static int osFactor (int idx) { return 1 << juce::jlimit (0, 2, idx); }   // 1x, 2x, 4x
    void setParam (const char* id, float realValue);         // thread de messages uniquement

    //------------------------------------------------------------------ mesures (thread audio -> interface, sans verrou)
    std::atomic<float> outPeak[2], outMs[2];                 // crête et moyenne quadratique depuis la dernière lecture
    std::atomic<int>   outMsCount[2];
    std::atomic<float> midBoost { 0.0f }, highBoost { 0.0f }; // gain apporté en ce moment (dB)
    std::atomic<float> hfLevel { -120.0f };                 // niveau des aigus (> 3 kHz, dBFS) vu par les détecteurs
    std::atomic<bool>  clipped { false };
    std::atomic<double> currentRate { 48000.0 };
    std::atomic<int> latencyNow { 0 };

    //------------------------------------------------------------------ réglages de l'interface (enregistrés avec le projet)
    NineHandsSize::OwnSize ownSize;          // taille choisie pour cette fenêtre, enregistrée avec le projet
    std::atomic<int> glowIdx { 2 };          // 25 / 50 / 75 / 100 %
    std::atomic<int> currentPreset { 0 };
    std::atomic<bool> presetDirty { false };
    std::atomic<int>  presetSerial { 0 };    // +1 à chaque chargement de preset ou d'état (l'éditeur n'affiche alors ni réglage ni étoile)
    juce::String presetName { "Default" };

    //------------------------------------------------------------------ presets
    struct FactoryPreset { const char* name; std::vector<std::pair<const char*, float>> values; };
    static const std::vector<FactoryPreset>& factoryPresets();
    void loadFactoryPreset (int index);
    juce::ValueTree savePresetTree() const;
    void loadPresetTree (const juce::ValueTree& t, const juce::String& name);

    //------------------------------------------------------------------ MIDI Learn (aucun CC par défaut)
    static constexpr int kMaxParams = 16;
    std::atomic<int> learnParam { -1 };
    std::atomic<int> ccMap[128];
    std::atomic<int> lastLearnedCc { -1 };
    int  paramIndexOf (const juce::String& id) const;
    int  ccForParam (int paramIndex) const;
    void clearMidiFor (int paramIndex);

    int latencyFor (int osIdx) const;

private:
    friend int main (int, char**);          // outil de vérification (tools/render)
    void timerCallback() override;          // file MIDI -> setValueNotifyingHost ; LINK ; latence (thread de messages)
    std::atomic<float> pendingValue[kMaxParams];
    std::atomic<bool>  pendingSet[kMaxParams];
    std::atomic<int>   ccMin[128], ccMax[128];
    float lastMid = -1.0f, lastHigh = -1.0f;   // LINK : dernières valeurs vues (normalisées)

    void configure (int osIdx);
    std::unique_ptr<juce::dsp::Oversampling<float>> osObj[3];
    int activeOs = -1;
    double sr = 48000.0;
    int maxBlock = 512, fadeIn = 0;

    breath::Engine engine;
    struct Delay
    {
        std::vector<float> buf; int pos = 0, d = 0;
        void prepare (int maxD) { buf.assign ((size_t) maxD + 1, 0.0f); pos = 0; }
        void setDelay (int n) { d = juce::jlimit (0, (int) buf.size() - 1, n); }
        void clear() { std::fill (buf.begin(), buf.end(), 0.0f); }
        float push (float x) { buf[(size_t) pos] = x; int r = pos - d; if (r < 0) r += (int) buf.size(); pos = (pos + 1) % (int) buf.size(); return buf[(size_t) r]; }
    } dryDl[2];
    juce::AudioBuffer<float> dry;
    double trimSm = 1.0, powerSm = 1.0;
    breath::Ramp trimRamp;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BreathProcessor)
};
