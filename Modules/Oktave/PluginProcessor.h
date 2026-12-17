#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "OktaveDsp.h"

// Klangbild Oktave: Oktaver und Harmonizer – Oktave tief, zwei Oktaven tief, Oktave hoch, Quinte (oder Quarte)
class OktaveAudioProcessor : public juce::AudioProcessor
{
public:
    OktaveAudioProcessor();
    ~OktaveAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Klangbild Oktave"; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.1; }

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
    // Pegel der fünf Stimmen fürs Fenster: 2 Okt. tief, Okt. tief, direkt, Quinte, Okt. hoch
    std::array<std::atomic<float>, 5> voiceLevel {};

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    oktave::AnalogOctaver analogOct;
    oktave::PitchShifter shDown1, shDown2, shUp1, shFifth;
    oktave::Biquad toneA, toneB, subHp;
    juce::SmoothedValue<float> smD1, smD2, smU1, smFi, smDry, smOut, smAnalog;
    std::array<float, 5> lvl {};
    float lvlCoef = 0.001f;
    double lastTone = -1, sr = 48000;
    int currentProgram = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OktaveAudioProcessor)
};
