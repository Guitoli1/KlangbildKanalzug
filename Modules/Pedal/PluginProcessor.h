#pragma once

#include "PluginBase.h"
#include "NamSlot.h"
#include "SwapFade.h"
#include "EQDsp.h"

// NAM-Pedal: ein Profil von Verzerrer, Booster oder Preamp als Bodenpedal vor dem Amp
class PedalAudioProcessor : public kb::PluginBase
{
public:
    PedalAudioProcessor();
    ~PedalAudioProcessor() override;
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    juce::AudioProcessorEditor* createEditor() override;
    void setStateInformation (const void* data, int sizeInBytes) override;
    void getStateInformation (juce::MemoryBlock& destData) override;

    static const std::vector<kb::Preset>& presetList();

    // Message-Thread
    bool loadModel (const juce::File&, juce::String& error);
    void clearModel();
    struct Info { bool loaded = false; juce::String name, error; juce::File file; float matchDb = 0; };
    Info getInfo() const;
    std::atomic<int> modelVersion { 0 };
    std::atomic<float> peakIn { 0 }, peakOut { 0 };

private:
    void setPath (const juce::String& p) { apvts.state.setProperty ("path", p, nullptr); }
    void swapIn (std::unique_ptr<NamSlot>, float gain);

    mutable juce::SpinLock slotLock;
    std::unique_ptr<NamSlot> slot;
    float matchGain = 1.0f;                                          // macht das Pedal so laut wie das Signal davor (slotLock)
    juce::String error;                                              // Message-Thread
    kb::SwapFade swapFade;
    std::vector<double> inD, outD;
    std::vector<float> dryLine;
    int dryPos = 0;
    eq::Coeffs lowC, highC;
    eq::BiquadState lowS, highS;
    float lastBass = 1000, lastTone = 1000;
    juce::SmoothedValue<float> smIn, smOut, smMix, smMatch;
    double sr = 48000;
    int maxBlock = 512;
};
