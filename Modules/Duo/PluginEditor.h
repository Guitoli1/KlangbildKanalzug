#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "VintageUI.h"
#include "NamSource.h"
#include "TouchPanel.h"

class DuoAudioProcessorEditor : public juce::AudioProcessorEditor,
                                public juce::FileDragAndDropTarget,
                                private juce::Timer
{
public:
    explicit DuoAudioProcessorEditor (DuoAudioProcessor&);
    ~DuoAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void chooseModel (int slot);                  // Sammlungs-Fenster für Kanal A (0) oder B (1) öffnen
    kb::Collection& getCollection() { return collection; }

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray&, int x, int y) override;
    void fileDragMove (const juce::StringArray&, int x, int y) override;
    void fileDragExit (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    struct Knob { juce::Slider slider; juce::String name; std::unique_ptr<SliderAttachment> attachment; };
    struct Section { juce::String title; juce::Rectangle<int> bounds; };

    Knob& addKnob (const juce::String& paramID, const juce::String& name);
    void setupSwitch (juce::ToggleButton& b, const juce::String& paramID, const juce::String& onText, const juce::String& offText);
    void timerCallback() override;
    void refreshInfo();
    void renderTextures();
    void drawEngraved (juce::Graphics&, const juce::String&, juce::Rectangle<float>, juce::Font, juce::Justification);
    void drawPlate (juce::Graphics&, juce::Rectangle<float>, const DuoAudioProcessor::SlotInfo&, bool highlight);
    int slotForPosition (int x) const;

    DuoAudioProcessor& proc;
    VintageLookAndFeel lnf;

    std::vector<std::unique_ptr<Knob>> knobs;
    Knob *inKnob = nullptr, *gateKnob = nullptr, *levelA = nullptr, *levelB = nullptr, *gainA = nullptr, *gainB = nullptr, *blendKnob = nullptr, *outKnob = nullptr;
    juce::ToggleButton modeSwitch, phaseSwitch, normSwitch, saveSwitch;
    juce::Rectangle<int> saveLabel;
    std::vector<std::unique_ptr<ButtonAttachment>> buttonAttachments;
    std::array<juce::TextButton, 2> loadButtons, clearButtons;
    // Karte aller Profile; die Sammlung teilen sich alle Fenster dieses Plugins
    juce::SharedResourcePointer<kb::AmpLibrary> library;
    kb::NamSource source { *library, "ordner" };
    kb::Collection collection { lnf };
    int browsing = 0;
    float phaseBefore = 0;                         // Phase B beim Öffnen der Sammlung, fürs Abbrechen

    VuMeter vuLeft { lnf, "L" }, vuRight { lnf, "R" };

    std::array<Section, 5> sections;
    std::array<juce::Rectangle<int>, 2> plates, infoAreas;
    std::array<juce::Rectangle<int>, 3> switchLabels;
    juce::Rectangle<int> faceplate, pilotArea, gateLampArea;
    juce::Image tolexImage, faceplateImage;

    std::array<DuoAudioProcessor::SlotInfo, 2> info;
    int lastVersion = -1, dragSlot = -1;
    bool lastGate = true, lastTouch = false;
    TouchPanel touchPanel { proc, lnf };
    juce::TooltipWindow tooltips { this, 700 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DuoAudioProcessorEditor)
};
