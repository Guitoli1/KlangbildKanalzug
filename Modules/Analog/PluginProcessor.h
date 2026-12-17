#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "AnalogDsp.h"

class AnalogAudioProcessor : public juce::AudioProcessor
{
public:
    AnalogAudioProcessor();
    ~AnalogAudioProcessor() override = default;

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
    double getTailLengthSeconds() const override { return 8.0; }

    struct Preset { const char* name; std::vector<std::pair<const char*, float>> values; };
    static const std::vector<Preset>& presets();
    // Notenwerte (in Vierteln): 1/2, 1/4 punktiert, 1/4, 1/8 punktiert, 1/4 Triole, 1/8, 1/16
    static constexpr std::array<double, 7> divisionBeats { 2.0, 1.5, 1.0, 0.75, 2.0 / 3.0, 0.5, 0.25 };
    static constexpr double maxDelayMs = 900.0;
    int getNumPrograms() override { return (int) presets().size(); }
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;
    std::atomic<float> delayMsView { 330 }, feedbackView { 0.35f }, toneHzView { 3000 };   // für das Fenster
    std::atomic<float> vuOut { 0 }, peakOut { 0 }, echoLevel { 0 };
    std::atomic<bool> tooLong { false };     // Takt-Zeit länger als die Eimerkette kann

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void updateFilters (double toneHz);

    std::array<analog::DelayLine, 2> lines;
    std::array<analog::Filter, 2> lp1, lp2, hp;
    std::array<float, 2> loopOut { 0, 0 };
    double phase = 0.0, lastTone = -1.0;
    juce::SmoothedValue<double> smDelay;
    juce::SmoothedValue<float> smFb, smMix, smOut, smPing, smMod;
    float vuState = 0, vuCoef = 0.001f, echoState = 0;
    int currentProgram = 0;
    double sr = 48000.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AnalogAudioProcessor)
};
