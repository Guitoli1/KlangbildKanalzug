#pragma once

#include "PanelEditor.h"
#include "PluginProcessor.h"

class AkustikAudioProcessorEditor : public kb::PanelEditor
{
public:
    explicit AkustikAudioProcessorEditor (AkustikAudioProcessor&);

private:
    // Sichtfenster: Klangkurve des Instruments, dazu live die Absenkung des Piezo-Quakens
    struct CurveWindow : public juce::Component
    {
        CurveWindow (AkustikAudioProcessor& p, VintageLookAndFeel& l) : proc (p), lnf (l) {}
        AkustikAudioProcessor& proc; VintageLookAndFeel& lnf;
        akustik::Body body; int shape = -1;
        AkustikAudioProcessor::Tone tone;
        std::array<float, 3> cut {};
        std::vector<float> curve;
        void update();
        void paint (juce::Graphics&) override;
        float xFor (double hz) const { return (float) (std::log (hz / 50.0) / std::log (14000.0 / 50.0)); }
    };
    void layout (juce::Rectangle<int>, int) override;
    void tick() override;

    AkustikAudioProcessor& proc;
    CurveWindow view { proc, lnf };
    juce::ComboBox shapeBox;
    juce::ToggleButton source, notch;
    Knob *bass, *air, *room, *width, *notchHz, *out;
};
