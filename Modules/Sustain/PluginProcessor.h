#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

class SustainAudioProcessor : public juce::AudioProcessor
{
public:
    SustainAudioProcessor();
    ~SustainAudioProcessor() override = default;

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
    std::atomic<float> grDb { 0 };   // aktuelle Pegelreduktion (dB, positiv)
    // Kennlinie je Charakter: Verhältnis, Knie (dB) und Grundschwelle
    struct Character { float ratio, knee, makeupFactor; };
    static constexpr std::array<Character, 3> characters { { { 12.0f, 12.0f, 0.62f }, { 3.5f, 14.0f, 0.60f }, { 4.0f, 6.0f, 0.60f } } };
    std::atomic<float> vuOut { 0 }, peakOut { 0 };

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    struct OnePole { float a = 0, z = 0; void set (double sr, double f) { a = (float) (1.0 - std::exp (-juce::MathConstants<double>::twoPi * f / sr)); } float lp (float x) { z += a * (x - z); return z; } };
    std::array<OnePole, 2> colorLp, toneLp;
    double env = 0;   // Hüllkurve in dB-Pegel (linear)
    double attCoef = 0, relCoef = 0;
    int lastMode = -1; float lastTone = -100;
    juce::SmoothedValue<float> smBlend, smLevel, smTone, smOn;
    float vuState = 0, vuCoef = 0.001f;
    int currentProgram = 0;
    double sr = 48000.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SustainAudioProcessor)
};
