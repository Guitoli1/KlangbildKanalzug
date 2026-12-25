#pragma once

#include "PluginBase.h"
#include "AkustikDsp.h"

// Klangbild Akustik: gibt Piezo-Signalen (oder einer E-Gitarre) den Klang eines Holzkorpus vor dem Mikrofon
class AkustikAudioProcessor : public kb::PluginBase
{
public:
    AkustikAudioProcessor();
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    juce::AudioProcessorEditor* createEditor() override;

    static const std::vector<kb::Preset>& presetList();
    std::array<std::atomic<float>, akustik::Tamer::bands> shownCut {};

    // Einstellungen → Filter; auch vom Sichtfenster genutzt, damit Kurve und Klang übereinstimmen
    struct Tone
    {
        akustik::Biquad pre[4], low, high, notch, dryHp;
        void set (double sr, bool electric, float bassDb, float airDb, bool notchOn, float notchHz);
    };
    static constexpr float bodyGain = 1.75f;

private:
    akustik::Body body;
    akustik::Tamer tamer;
    akustik::Room room;
    Tone tone;
    juce::SmoothedValue<float> gBody, gTame, gRoom, gWidth, gOut;
    std::array<float, 5> last {};
    int lastShape = -1;
    float shapeFade = 1;
    double sr = 48000;
};
