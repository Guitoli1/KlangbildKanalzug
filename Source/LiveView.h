#pragma once

#include "KanalzugProcessor.h"
#include "VintageUI.h"

// Bühnen-Ansicht: acht große Szenen-Felder, darunter Speichern, Umbenennen, Leeren und MIDI-Lernen
class LiveView : public juce::Component, private juce::Timer
{
public:
    LiveView (KanalzugAudioProcessor&, VintageLookAndFeel&);
    ~LiveView() override;

    std::function<void()> onTuner;
    std::function<void (int scene, int item)> onBrowse;              // Amp oder Box dieser Szene aus der Karte wählen
    void setActive (bool);

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    void timerCallback() override;
    void paintPad (juce::Graphics&, int index);
    void setLearning (bool);
    void beginRename (int index);
    void endRename (bool keep);
    void press (int index);
    void ampMenu();

    KanalzugAudioProcessor& proc;
    VintageLookAndFeel& lnf;
    std::array<juce::Rectangle<int>, live::numScenes> pads;
    std::array<juce::Rectangle<int>, live::numActions - live::numScenes> cells;    // weiter, zurück, Stimmgerät, Wah-Pedal
    juce::Rectangle<int> monitor, boostArea;
    juce::TextButton saveButton, renameButton, clearButton, ampButton, learnButton, starterButton, levelButton, lessButton, moreButton;
    std::unique_ptr<juce::TextEditor> nameEditor;
    int selected = 0, renaming = -1, shownActive = -2, shownMidi = 0, shownCount = 0, shownLearn = -2, flash = 0, blink = 0;
    int shownLevelScene = -2, shownReport = 0, reportTime = 0;
    juce::String report;
    bool learning = false, modified = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LiveView)
};
