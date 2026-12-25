#pragma once

#include "PanelEditor.h"
#include "PluginProcessor.h"

class SchwellAudioProcessorEditor : public kb::PanelEditor
{
public:
    explicit SchwellAudioProcessorEditor (SchwellAudioProcessor&);

private:
    // Sichtfenster: laufender Papierstreifen mit Anschlägen, Schwellkurve und Fläche
    struct StripWindow : public juce::Component
    {
        StripWindow (SchwellAudioProcessor& p, VintageLookAndFeel& l) : proc (p), lnf (l) {}
        SchwellAudioProcessor& proc; VintageLookAndFeel& lnf;
        void paint (juce::Graphics&) override;
    };
    void layout (juce::Rectangle<int>, int) override;
    void tick() override;

    SchwellAudioProcessor& proc;
    StripWindow view { proc, lnf };
    juce::ToggleButton freeze, automatic;
    Knob *sens, *depth, *fade, *shimmer, *tone, *out;
};
