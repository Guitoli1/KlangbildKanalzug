#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "GainSeries.h"
#include "SwapFade.h"
#include "Touch.h"

class DuoAudioProcessor : public juce::AudioProcessor
{
public:
    DuoAudioProcessor();
    ~DuoAudioProcessor() override;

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

    //==========================================================================
    // Modelle (Aufruf vom Message-Thread)
    bool loadModel (int slot, const juce::File& file, juce::String& error);
    void clearModel (int slot);

    struct SlotInfo { bool loaded = false; juce::String name, details, error; juce::File file; int steps = 0; bool a2 = false; };   // steps > 0: Gain-Reihe
    SlotInfo getSlotInfo (int slot) const;
    // Sparen: A2-Profile rechnen mit ihrer kleinen Fassung. Gilt für beide Kanäle, andere Profile bleiben, wie sie sind
    void setSaving (bool);
    bool isSaving() const { return saving; }
    std::function<void (bool)> onSaving;                             // der Kanalzug stellt damit alle seine Amps um
    bool hasGain (int slot) const { return gainSteps[(size_t) slot].load() > 1; }
    std::atomic<int> modelVersion { 0 };   // ändert sich, wenn ein Modell geladen/entfernt wurde

    juce::AudioProcessorValueTreeState apvts;
    std::atomic<float> vuL { 0 }, vuR { 0 }, meterL { 0 }, meterR { 0 };
    std::atomic<bool> gateOpen { false };
    // Ein Modell, das der Mischregler ganz ausblendet, schläft nach 2 s und spart seine Rechenleistung.
    // keepAwake verhindert das (der Kanalzug setzt es, wenn eine Szene dieses Modell braucht).
    std::array<std::atomic<bool>, 2> keepAwake {};

    // Anschlag steuert A/B
    bool isTouchOn() const { return pTouch->load() > 0.5f; }
    std::atomic<float> touchLevel { -100.0f }, touchAt { 0.0f };     // Stärke des letzten Anschlags in dBFS, Stellung 0 (A) … 1 (B)
    touch::Learner learner;
    // Im Kanalzug stecken oft Pedale und Kompressor davor: Er gibt hier die unbearbeitete Gitarre für den nächsten Block mit (Audio-Thread)
    void setTouchInput (const float* x, int n) { touchIn = x; touchLen = n; }
    void startLearning();                                            // Message-Thread
    // Wenn fertig gelernt: Regler stellen. Gibt die Meldung zurück, sonst leer
    juce::String finishLearning();

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void updateLatency();

    juce::SpinLock slotLock;                       // schützt slots[] gegenüber dem Audio-Thread
    std::array<std::unique_ptr<NamSlot>, 2> slots;
    mutable juce::CriticalSection infoLock;
    std::array<juce::String, 2> slotErrors;

    std::atomic<float>* pIn = nullptr;   std::atomic<float>* pGate = nullptr;
    std::atomic<float>* pLevelA = nullptr; std::atomic<float>* pLevelB = nullptr;
    std::atomic<float>* pBlend = nullptr; std::atomic<float>* pMode = nullptr;
    std::atomic<float>* pPhaseB = nullptr; std::atomic<float>* pNorm = nullptr;
    std::atomic<float>* pOut = nullptr;
    std::array<std::atomic<float>*, 2> pGain {};
    std::atomic<float>* pTouch = nullptr; std::atomic<float>* pTouchThr = nullptr;
    std::atomic<float>* pTouchWidth = nullptr; std::atomic<float>* pTouchRel = nullptr;
    void setParam (const char* id, float value);
    std::array<std::atomic<int>, 2> gainSteps {};

    struct Sleep { bool asleep = false; int idle = 0, warm = 0; };
    std::array<Sleep, 2> rest;                     // Audio-Thread
    std::array<kb::SwapFade, 2> swapFade;          // Modellwechsel ohne Knacken
    juce::SmoothedValue<float> smIn, smA, smB, smBlend, smOut, smTouch;
    touch::Follower follower;
    const float* touchIn = nullptr; int touchLen = 0;
    std::vector<float> rawIn, heardA, heardB;      // für den Anschlag und zum Lernen

    // Arbeitspuffer (double, weil NAM mit double rechnet)
    std::vector<double> inD, outA, outB;
    // Laufzeitausgleich, falls nur ein Modell umgerechnet werden muss
    struct Delay
    {
        std::vector<double> buf; int pos = 0;
        void prepare (int maxDelay) { buf.assign ((size_t) juce::jmax (1, maxDelay + 1), 0.0); pos = 0; }
        double process (double x, int d)
        {
            if (d <= 0) return x;
            const int size = (int) buf.size();
            buf[(size_t) pos] = x;
            const int rp = (pos - d + size) % size;
            pos = (pos + 1) % size;
            return buf[(size_t) rp];
        }
    };
    std::array<Delay, 2> align;

    // Noise-Gate (erkennt am Eingang, wirkt am Ausgang)
    float gateEnv = 0, gateGain = 0;
    int gateHold = 0;
    bool gateIsOpen = false;

    float vuStateL = 0, vuStateR = 0, vuCoef = 0.001f;
    bool saving = false;
    double sr = 48000.0;
    int maxBlock = 512;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DuoAudioProcessor)
};
