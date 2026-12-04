#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "VintageUI.h"

class LeslieAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit LeslieAudioProcessorEditor (LeslieAudioProcessor&);
    ~LeslieAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    // Blick ins Kabinett von oben: Horn und Trommel drehen sich wie im Klang
    struct RotorWindow : public juce::Component
    {
        float hornPhase = 0.0f, drumPhase = 0.0f;
        VintageLookAndFeel* lnf = nullptr;
        void paint (juce::Graphics&) override;
    };

    struct Knob { juce::Slider slider; juce::String name; bool big = false; std::unique_ptr<SliderAttachment> attachment; };
    Knob& addKnob (const juce::String& paramID, const juce::String& name, bool big);
    void setupSwitch (juce::ToggleButton&, const juce::String& paramID, const juce::String& onText,
                      const juce::String& offText, juce::Colour lampColour);
    void timerCallback() override;
    void renderTextures();
    void drawEngraved (juce::Graphics&, const juce::String&, juce::Rectangle<float>, juce::Font, juce::Justification);

    LeslieAudioProcessor& proc;
    VintageLookAndFeel lnf;
    std::vector<std::unique_ptr<Knob>> knobs;
    Knob* speedKnob = nullptr; Knob* driveKnob = nullptr;
    std::array<Knob*, 6> rowKnobs {};
    std::vector<std::unique_ptr<ButtonAttachment>> buttonAttachments;
    juce::ComboBox presetBox;
    RotorWindow rotorWin;
    juce::Label rateLabel;

    juce::Rectangle<int> faceplate, presetArea, winBezel, divider, tagArea;
    juce::Rectangle<int> pilotArea;
    juce::Image tolexImage, faceplateImage;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LeslieAudioProcessorEditor)
};
