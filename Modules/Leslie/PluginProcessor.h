#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "LeslieDsp.h"

class LeslieAudioProcessor : public juce::AudioProcessor
{
public:
    LeslieAudioProcessor();
    ~LeslieAudioProcessor() override = default;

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

    struct Preset { const char* name; std::vector<std::pair<const char*, float>> values; };
    static const std::vector<Preset>& presets();
    int getNumPrograms() override { return (int) presets().size(); }
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;
    // für die Anzeige
    std::atomic<float> hornPhase { 0 }, drumPhase { 0 }, hornHz { 0 }, drumHz { 0 };

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    leslie::Rotor horn, drum;
    std::array<leslie::ModDelay, 2> hornDelay, drumDelay;   // je Mikrofon
    std::array<eq::BiquadState, 2> lp1, lp2, hp1, hp2;
    eq::Coeffs xLp, xHp, hornBody;
    std::array<eq::BiquadState, 2> hornBodySt;
    std::array<eq::BiquadState, 2> shadowSt;               // abgewandtes Horn klingt dumpfer
    eq::Coeffs cabLp;
    std::array<eq::BiquadState, 2> cabSt;
    juce::SmoothedValue<float> smDrive, smBalance, smWidth, smMix, smOut;
    int currentProgram = 0;
    double sr = 48000.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LeslieAudioProcessor)
};
