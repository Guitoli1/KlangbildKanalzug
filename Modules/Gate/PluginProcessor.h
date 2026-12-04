#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

// Klangbild Gate: Noise Gate für High-Gain-Profile (Schwelle mit Hysterese, Halten, Release, Tiefe)
class GateAudioProcessor : public juce::AudioProcessor
{
public:
    GateAudioProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Klangbild Gate"; }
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
    std::atomic<float> vuIn { 0 }, peakIn { 0 }, reductionDb { 0 };
    std::atomic<bool> isOpen { false };

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    double sr = 48000.0;
    float env = 0, gainDb = 0, vuState = 0, vuCoef = 0.001f, hpState[2] {}, hpCoef = 0;
    int holdLeft = 0;
    bool open = false;
    juce::SmoothedValue<float> smOn;
    int currentProgram = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GateAudioProcessor)
};
