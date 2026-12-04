#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "VintageUI.h"

class SustainAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit SustainAudioProcessorEditor (SustainAudioProcessor&);
    ~SustainAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    struct Knob { juce::Slider slider; juce::String name; bool big = false; std::unique_ptr<SliderAttachment> attachment; };
    Knob& addKnob (const juce::String& paramID, const juce::String& name, bool big);
    void setupSwitch (juce::ToggleButton&, const juce::String& paramID, const juce::String& onText,
                      const juce::String& offText, juce::Colour lampColour);
    void timerCallback() override;
    void renderTextures();
    void drawEngraved (juce::Graphics&, const juce::String&, juce::Rectangle<float>, juce::Font, juce::Justification);

    SustainAudioProcessor& proc;
    VintageLookAndFeel lnf;
    std::vector<std::unique_ptr<Knob>> knobs;
    Knob* speedKnob = nullptr; Knob* depthKnob = nullptr;
    Knob* modeKnob = nullptr;  Knob* attKnob = nullptr; Knob* relKnob = nullptr; Knob* toneKnob = nullptr; Knob* blendKnob = nullptr;
    juce::ToggleButton meterSwitch, onSwitch;
    std::vector<std::unique_ptr<ButtonAttachment>> buttonAttachments;
    juce::ComboBox presetBox;
    VuMeter vu { lnf, "GR" };
    juce::Label rateLabel;

    juce::Rectangle<int> faceplate, presetArea, lampBezel, pilotArea, divider;
    std::array<juce::Rectangle<int>, 2> switchLabels;
    juce::Image tolexImage, faceplateImage;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SustainAudioProcessorEditor)
};
