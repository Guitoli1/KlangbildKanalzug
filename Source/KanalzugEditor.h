#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "KanalzugProcessor.h"
#include "VintageUI.h"
#include "PresetBar.h"

class KanalzugAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit KanalzugAudioProcessorEditor (KanalzugAudioProcessor&);
    ~KanalzugAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;

    struct Tile
    {
        juce::TextButton key;
        juce::ToggleButton power;
        std::unique_ptr<ButtonAttachment> attachment;
    };

    void selectModule (int index);
    void layoutModuleEditor();
    void timerCallback() override;
    void renderTolex();

    KanalzugAudioProcessor& proc;
    VintageLookAndFeel lnf;

    using Order = KanalzugAudioProcessor::Order;
    static constexpr int numItems = KanalzugAudioProcessor::numItems;
    std::array<Tile, numItems> tiles;
    std::array<int, numItems> shownTypes {};
    Order shownOrder {};
    void layoutTiles (const Order& order, int skipItem = -1);
    juce::Rectangle<int> tileBounds (int position) const;

    // Kacheln per Ziehen umstecken
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    int itemForComponent (juce::Component*) const;
    int dragItem = -1, dragGrabX = 0;
    bool dragging = false, suppressClick = false;
    Order dragOrder {};

    juce::ComboBox typeBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> typeAttachment;

    juce::TextButton tunerButton;
    std::unique_ptr<tuner::Panel> tunerPanel;
    void showTuner (bool);

    juce::Slider outSlider;
    std::unique_ptr<SliderAttachment> outAttachment;
    VuMeter vuLeft { lnf, "L" }, vuRight { lnf, "R" };

    juce::Component moduleHolder;
    kb::PresetBar modulePresets;
    std::unique_ptr<juce::AudioProcessorEditor> moduleEditor;
    int selected = -1;

    juce::Rectangle<int> header, moduleArea, typeLabel;
    juce::Image tolexImage;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KanalzugAudioProcessorEditor)
};
