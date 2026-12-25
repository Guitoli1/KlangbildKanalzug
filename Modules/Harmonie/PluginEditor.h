#pragma once

#include "PanelEditor.h"
#include "PluginProcessor.h"

class HarmonieAudioProcessorEditor : public kb::PanelEditor
{
public:
    explicit HarmonieAudioProcessorEditor (HarmonieAudioProcessor&);

private:
    // Sichtfenster: Klaviatur mit gespieltem Ton, beiden Stimmen und den Tönen der Tonleiter
    struct NoteWindow : public juce::Component
    {
        explicit NoteWindow (VintageLookAndFeel& l) : lnf (l) {}
        VintageLookAndFeel& lnf;
        int note = -1, v1 = -1, v2 = -1, key = 0, scale = 0, held = -1, h1 = -1, h2 = -1;
        float glow = 0, on1 = 0, on2 = 0;
        void paint (juce::Graphics&) override;
        void readout (juce::Graphics&, juce::Rectangle<float>, const juce::String& title, int midi, juce::Colour, float brightness);
    };
    void layout (juce::Rectangle<int>, int) override;
    void tick() override;

    HarmonieAudioProcessor& proc;
    NoteWindow view { lnf };
    juce::ComboBox int1, int2, keyBox, scaleBox;
    juce::ToggleButton solo;
    Knob *dry, *tone, *natural, *width, *out;
};
