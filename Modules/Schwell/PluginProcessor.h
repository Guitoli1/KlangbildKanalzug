#pragma once

#include "PluginBase.h"
#include "SchwellDsp.h"

// Klangbild Schwell: automatisches Einschwellen jedes Anschlags und Freeze-Fläche
class SchwellAudioProcessor : public kb::PluginBase
{
public:
    SchwellAudioProcessor();
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    juce::AudioProcessorEditor* createEditor() override;

    static const std::vector<kb::Preset>& presetList();

    // Verlauf fürs Sichtfenster: Eingang, Verstärkung, Fläche – ein Wert je 10 ms
    struct Point { float in, gain, pad; };
    static constexpr int historySize = 512;
    std::array<Point, historySize> history {};
    std::atomic<int> historyPos { 0 };
    std::atomic<bool> holding { false };

private:
    schwell::Swell swell;
    schwell::Freezer freezer;
    juce::SmoothedValue<float> gDepth, gPad, gDry, gOut;
    std::vector<float> look[2];
    int lookPos = 0, lookLen = 1, captureIn = -1, quiet = 0, hCount = 0;
    float toneState[2][2] {}, hIn = 0, hPad = 0, hGain = 1;
    bool lastFreeze = false, lastAuto = false;
    double sr = 48000;
};
