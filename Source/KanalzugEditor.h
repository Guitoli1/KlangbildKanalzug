#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "KanalzugProcessor.h"
#include "VintageUI.h"
#include "PresetBar.h"
#include "KanalzugRack.h"
#include "LiveView.h"
#include "NamSource.h"
#include "IrSource.h"

class KanalzugAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit KanalzugAudioProcessorEditor (KanalzugAudioProcessor&);
    ~KanalzugAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    kb::Collection& getCollection() { return collection; }           // für Tests
    juce::AudioProcessorEditor* getModuleEditor() { return moduleEditor.get(); }

private:
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;

    struct Tile
    {
        juce::TextButton key;
        juce::ToggleButton power;
        kb::TileMeter meter;                 // Leuchtleiste am unteren Rand der Kachel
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

    // Ansicht: RACK (alle aktiven Module als Streifen), EINZELN (ein Modul groß) oder LIVE (Szenen für die Bühne)
    juce::TextButton rackButton, singleButton, liveButton;
    LiveView liveView { proc, lnf };
    bool liveMode = false;
    int seenTunerRequests = 0;

    // Amp oder Box einer Szene aus der Karte wählen: erst die Szene aufrufen, dann laden, zum Schluss in die Szene speichern
    juce::SharedResourcePointer<kb::AmpLibrary> ampLibrary;
    juce::SharedResourcePointer<IrLibrary> irLibrary;
    kb::NamSource ampSource { *ampLibrary, "ordner" };
    kb::IrSource boxSource { *irLibrary };
    kb::Collection collection { lnf };
    int browseScene = -1, browseItem = 0, browseSlot = 0, browseWait = 0;
    float phaseBefore = 0;
    void browseForScene (int scene, int item);
    void openCollection();
    void setLiveMode (bool);
    KanalzugRackModel rackModel { proc };
    kb::RackView rackView { rackModel, lnf, kb::RackTheme::cream() };
    kb::RackLevels levels { KanalzugAudioProcessor::numItems };
    bool rackMode = false;
    void setRackMode (bool);
    juce::Rectangle<int> contentArea() const { return rackMode || liveMode ? rackArea : moduleArea; }
    void updateLevels (float dt);

    juce::Slider outSlider;
    std::unique_ptr<SliderAttachment> outAttachment;
    VuMeter vuLeft { lnf, "L" }, vuRight { lnf, "R" };

    juce::Component moduleHolder;
    kb::PresetBar modulePresets;
    std::unique_ptr<juce::AudioProcessorEditor> moduleEditor;
    int selected = -1;

    juce::Rectangle<int> header, moduleArea, rackArea, typeLabel;
    juce::Image tolexImage;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KanalzugAudioProcessorEditor)
};
