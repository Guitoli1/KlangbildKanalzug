#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "VintageUI.h"

class OktaveAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit OktaveAudioProcessorEditor (OktaveAudioProcessor&);
    ~OktaveAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    // Sichtfenster: fünf Stimmen als leuchtende Säulen – von zwei Oktaven tief bis Oktave hoch
    struct VoiceWindow : public juce::Component
    {
        std::array<float, 5> level {}, on {};
        bool analog = false, fourth = false;
        void paint (juce::Graphics&) override;
    };

    struct Knob { juce::Slider slider; juce::String name; bool big = false; std::unique_ptr<SliderAttachment> attachment; };
    Knob& addKnob (const juce::String& paramID, const juce::String& name, bool big);
    void setupSwitch (juce::ToggleButton&, const juce::String& paramID, const juce::String& onText,
                      const juce::String& offText, juce::Colour lampColour);
    void timerCallback() override;
    void renderTextures();
    void drawEngraved (juce::Graphics&, const juce::String&, juce::Rectangle<float>, juce::Font, juce::Justification);

    OktaveAudioProcessor& proc;
    VintageLookAndFeel lnf;
    std::vector<std::unique_ptr<Knob>> knobs;
    Knob* d1Knob = nullptr; Knob* u1Knob = nullptr;
    Knob* d2Knob = nullptr; Knob* fiKnob = nullptr; Knob* dryKnob = nullptr; Knob* toneKnob = nullptr; Knob* outKnob = nullptr;
    juce::ToggleButton modeSwitch, fourthSwitch;
    std::vector<std::unique_ptr<ButtonAttachment>> buttonAttachments;
    juce::ComboBox presetBox;
    VoiceWindow lamp;
    juce::Label rateLabel;

    juce::Rectangle<int> faceplate, presetArea, lampBezel, pilotArea, divider;
    std::array<juce::Rectangle<int>, 2> switchLabels;
    juce::Image tolexImage, faceplateImage;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OktaveAudioProcessorEditor)
};
