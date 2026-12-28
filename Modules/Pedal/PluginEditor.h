#pragma once

#include "PanelEditor.h"
#include "PluginProcessor.h"
#include "NamSource.h"

class PedalAudioProcessorEditor : public kb::PanelEditor, public juce::FileDragAndDropTarget
{
public:
    explicit PedalAudioProcessorEditor (PedalAudioProcessor&);
    void resized() override;
    void browse();                                                   // Karte der Pedal-Profile öffnen
    kb::Collection& getCollection() { return collection; }

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;

private:
    // Sichtfenster: Name des Profils, darunter seine Klangkurve
    struct Window : public juce::Component
    {
        explicit Window (PedalAudioProcessorEditor& o) : owner (o) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
        void paint (juce::Graphics&) override;
        void mouseUp (const juce::MouseEvent&) override { owner.browse(); }
        PedalAudioProcessorEditor& owner;
    };
    void layout (juce::Rectangle<int>, int) override;
    void tick() override;
    void refresh();

    PedalAudioProcessor& proc;
    Window view { *this };
    juce::ToggleButton match;
    juce::TextButton loadBtn, clearBtn;
    Knob *bass, *tone, *mix;
    PedalAudioProcessor::Info info;
    kompass::Measurement m;
    bool measured = false;
    int seen = -1, wait = 0;

    juce::SharedResourcePointer<kb::PedalLibrary> library;
    kb::NamSource source { *library, "pedalOrdner", true };
    kb::Collection collection { lnf };
    kompass::Probe probe;
};
