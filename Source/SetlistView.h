#pragma once

#include "KanalzugProcessor.h"
#include "VintageUI.h"

// Die Setliste neben den Szenen-Feldern: Songs antippen, ziehen, benennen
namespace live
{
inline juce::Colour sceneColour (int i)
{
    static const juce::Colour c[numScenes] = {
        juce::Colour (0xff8cc4ec), juce::Colour (0xffe9a04a), juce::Colour (0xffe8553a), juce::Colour (0xff9bd67a),
        juce::Colour (0xffe58fb0), juce::Colour (0xffd9c75a), juce::Colour (0xffb49ae6), juce::Colour (0xff6fd0c0) };
    return c[juce::jlimit (0, numScenes - 1, i)];
}

// Name und Notiz eines Songs. Liegt über der ganzen Ansicht, sichtbar ist nur die Karte
class SongCard : public juce::Component
{
public:
    explicit SongCard (VintageLookAndFeel&);
    void open (juce::Rectangle<int> where, const juce::String& title, const juce::String& name, const juce::String& note, std::function<void (juce::String, juce::String)> done);
    void close (bool keep);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void parentSizeChanged() override { if (isVisible()) close (true); }
private:
    VintageLookAndFeel& lnf;
    juce::TextEditor name, note;
    juce::Rectangle<int> card;
    juce::String title;
    std::function<void (juce::String, juce::String)> done;
};

class SetlistView : public juce::Component
{
public:
    SetlistView (KanalzugAudioProcessor&, VintageLookAndFeel&, SongCard&);
    void refresh();                                                  // regelmäßig vom Elternfenster
    void showCurrent();                                              // laufenden Song ins Bild holen
    void editSong (int index);
    void addPreset (const juce::File&);
    void paint (juce::Graphics&) override;
    void resized() override;
    std::function<void()> onChange;
    static constexpr int rowHeight = 50;

private:
    class Rows : public juce::Component
    {
    public:
        explicit Rows (SetlistView& v) : owner (v) {}
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        int dragged = -1, target = -1;                               // Song, der gezogen wird, und sein neuer Platz
    private:
        int rowAt (int y) const { return y / rowHeight; }
        int grab = 0, dragY = 0;
        SetlistView& owner;
    };
    void addMenu();
    void songMenu (int index);
    void changed();

    KanalzugAudioProcessor& proc;
    VintageLookAndFeel& lnf;
    SongCard& card;
    Rows rows { *this };
    juce::Viewport viewport;
    juce::TextButton addButton, levelButton, moreButton;
    int seenVersion = -1, seenReady = -1;
};
} // namespace live
