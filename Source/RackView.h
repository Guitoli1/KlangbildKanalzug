#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "KanalzugProcessor.h"
#include "VintageUI.h"

// Pegel je Kachel für die Anzeigen (von der Oberfläche einmal pro Bild geglättet)
struct ItemLevels
{
    std::array<float, KanalzugAudioProcessor::numItems> outDb {};      // Spitze hinter dem Modul
    std::array<float, KanalzugAudioProcessor::numItems> reduction {};  // Pegelreduktion in dB (positiv), -1 = gibt es hier nicht
    float inputDb = -100.0f;                                           // Eingang vor dem ersten Modul
    ItemLevels() { outDb.fill (-100.0f); reduction.fill (-1.0f); }
};

// Schmale Leuchtleiste in der Kachel: Pegel hinter dem Modul, darüber blau die Pegelreduktion
class TileMeter : public juce::Component
{
public:
    TileMeter() { setInterceptsMouseClicks (false, false); }
    void set (float db, float reductionDb, bool active);
    void paint (juce::Graphics&) override;

private:
    int lit = -1, red = -1;
    bool on = false;
};

// Rack-Ansicht: alle eingeschalteten Module als flache Streifen in Signal-Reihenfolge,
// jeder mit seinen wichtigsten Reglern und einer Pegelanzeige.
class RackView : public juce::Component
{
public:
    RackView (KanalzugAudioProcessor&, VintageLookAndFeel&);
    ~RackView() override;

    std::function<void (int)> onOpen;      // Klick auf den Namen: Modul groß öffnen

    void sync();                           // Streifen an Reihenfolge, An/Aus und Pedaltypen anpassen
    void update (const ItemLevels&);       // Anzeigen auffrischen
    void reveal (int item);                // Streifen hervorheben und ins Bild holen (auch wenn das Modul aus ist)
    void clearReveal() { revealed = -1; }

    void resized() override;
    void paint (juce::Graphics&) override;

private:
    class Strip;
    void layoutStrips();

    KanalzugAudioProcessor& proc;
    VintageLookAndFeel& lnf;
    juce::Viewport viewport;
    juce::Component content;
    std::array<std::unique_ptr<Strip>, KanalzugAudioProcessor::numItems> strips;
    std::vector<int> shown;                // Module von oben nach unten
    int revealed = -1;

    static constexpr int gap = 6, minStrip = 74, maxStrip = 112;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RackView)
};
