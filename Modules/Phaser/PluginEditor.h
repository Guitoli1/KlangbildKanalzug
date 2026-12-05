#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "VintageUI.h"

class PhaserAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit PhaserAudioProcessorEditor (PhaserAudioProcessor&);
    ~PhaserAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    // Sichtfenster: Frequenzgang mit den wandernden Kerben
    struct PhaseWindow : public juce::Component
    {
        float fc = 500, fb = 0, mix = 0.5f, lfo = 0; int stages = 4; double sr = 48000;
        void paint (juce::Graphics&) override;
    };

    struct Knob { juce::Slider slider; juce::String name; bool big = false; std::unique_ptr<SliderAttachment> attachment; };
    Knob& addKnob (const juce::String& paramID, const juce::String& name, bool big);
    void setupSwitch (juce::ToggleButton&, const juce::String& paramID, const juce::String& onText,
                      const juce::String& offText, juce::Colour lampColour);
    void timerCallback() override;
    void renderTextures();
    void drawEngraved (juce::Graphics&, const juce::String&, juce::Rectangle<float>, juce::Font, juce::Justification);

    PhaserAudioProcessor& proc;
    VintageLookAndFeel lnf;
    std::vector<std::unique_ptr<Knob>> knobs;
    Knob* speedKnob = nullptr; Knob* depthKnob = nullptr;
    Knob* stagesKnob = nullptr;  Knob* manKnob = nullptr; Knob* fbKnob = nullptr; Knob* mixKnob = nullptr; Knob* divKnob = nullptr; Knob* outKnob = nullptr;
    juce::ToggleButton syncSwitch, stereoSwitch, vintageSwitch;
    std::vector<std::unique_ptr<ButtonAttachment>> buttonAttachments;
    juce::ComboBox presetBox;
    PhaseWindow lamp;
    juce::Label rateLabel;

    juce::Rectangle<int> faceplate, presetArea, lampBezel, pilotArea, divider;
    std::array<juce::Rectangle<int>, 3> switchLabels;
    juce::Image tolexImage, faceplateImage;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PhaserAudioProcessorEditor)
};
