#pragma once

#include "PluginBase.h"
#include "HarmonieDsp.h"

// Klangbild Harmonie: spielt zu Einzeltönen eine oder zwei Stimmen in der gewählten Tonart mit
class HarmonieAudioProcessor : public kb::PluginBase
{
public:
    HarmonieAudioProcessor();
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    juce::AudioProcessorEditor* createEditor() override;

    static const std::vector<kb::Preset>& presetList();
    static int stepsForChoice (int index);          // Auswahl „Terz hoch“ … → Tonleiter-Stufen

    // fürs Sichtfenster
    std::atomic<float> shownMidi { -1.0f }, shownShift1 { 0 }, shownShift2 { 0 }, shownGate { 0 };

private:
    harmonie::Detector detector;
    harmonie::Shifter shift1, shift2;
    harmonie::Human human1, human2;
    harmonie::Biquad toneA[2], toneB[2], lowCut[2];
    juce::SmoothedValue<float> g1, g2, gDry, gOut, gWidth, gNat;
    double sr = 48000, midi = 57, semi1 = 0, semi2 = 0, lastTone = -1;
    float gate = 1;
    int unvoiced = 0, silent = 0;
    bool haveNote = false;
};
