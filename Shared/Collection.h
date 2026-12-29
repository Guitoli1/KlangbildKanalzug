#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "VintageUI.h"
#include "IrTools.h"
#include "RatingUI.h"

// Aufklappbares Sammlungs-Fenster: Liste, Klangkarte und Kurve aller Profile oder IRs eines Ordners.
// Ein Klick lädt sofort zum Probehören, ÜBERNEHMEN behält die Wahl, ABBRECHEN stellt die vorige wieder her.
// Woher die Einträge kommen, regelt eine CollectionSource (NAM-Profile, Boxen-IRs).
namespace kb
{
struct CollectionItem
{
    juce::File file;
    juce::String name, kind, info;          // kind = farbiger Zusatz (z. B. „Crunch · mit Box“), info = Ordner, Gerät
    juce::Colour colour;
    irtools::Curve curve {};
    float x = 0, y = 0;                     // x: dunkel → hell (freie Einheit), y: 0 … 1
    float key = 0;                          // Sortierwert der Quelle
    bool square = false, measured = false, broken = false, strong = false;   // strong = besonders passend
};

class CollectionSource
{
public:
    virtual ~CollectionSource() = default;
    virtual juce::File getRoot() const = 0;
    virtual void setRoot (const juce::File&) = 0;                    // merken und einlesen
    virtual void open() = 0;                                         // Fenster geht auf: bei Bedarf einlesen
    virtual int version() = 0;                                       // ändert sich, wenn items() Neues liefert
    virtual juce::String state (int shown) const = 0;                // „260 Profile · 1 nicht lesbar“
    virtual std::vector<CollectionItem> items() = 0;
    virtual juce::StringArray sortNames() const = 0;                 // erster Eintrag = nach Name
    virtual int defaultSort() const { return 0; }
    virtual void prepareSort (std::vector<CollectionItem>&, int mode, const juce::File& current) = 0;   // key setzen
    virtual void sortChosen (int) {}                                 // vor jedem Sortieren, auch bei „Name“
    virtual bool accepts (const juce::File&) const = 0;
    virtual juce::String filePattern() const = 0;
    virtual Ratings& ratings() const = 0;                            // Sterne und Notizen
    virtual void paintZones (juce::Graphics&, juce::Rectangle<float> plot, VintageLookAndFeel&) const = 0;
    virtual juce::String emptyText() const = 0;
    virtual juce::String mapHint() const { return {}; }              // steht unter der Karte in der Mitte

    // Zielklang: Auswahl, Kurve und Verrechnung mit dem Amp davor oder daneben
    virtual juce::StringArray targetNames() const { return {}; }
    virtual bool targetVisible() const { return true; }              // Auswahl nur zeigen, wenn sie gerade etwas bewirkt
    virtual int getTarget() const { return 0; }
    virtual void setTarget (int) {}
    virtual const irtools::Curve* targetCurve() const { return nullptr; }
    virtual irtools::Curve shownCurve (const CollectionItem& i) const { return i.curve; }
    virtual juce::String curveTitle() const { return "KLANG"; }
};

class Collection : public juce::Component, private juce::ListBoxModel, private juce::Timer
{
public:
    explicit Collection (VintageLookAndFeel&);
    ~Collection() override;

    std::function<bool (const juce::File&)> onLoad;                  // zum Probehören laden (leere Datei = Kanal leeren)
    std::function<void (bool accepted)> onClose;

    void show (CollectionSource&, const juce::String& title, const juce::File& current);
    void close (bool accept, bool restore = true);                   // restore = beim Abbrechen das vorher Geladene zurückholen
    bool isOpen() const { return source != nullptr; }
    void refresh();                                                  // auch für Tests
    void pick (const juce::File&);
    const std::vector<CollectionItem>& getRows() const { return rows; }
    void setSort (int mode);
    int sortByStars() const { return sortBox.getNumItems() - 1; }    // letzter Eintrag
    void setFilter (RatingFilter);
    RatingPopup& getPopup() { return popup; }

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class Map : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit Map (Collection& c) : owner (c) {}
        void paint (juce::Graphics&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override { owner.setHover (-1); }
        void mouseDown (const juce::MouseEvent&) override;
        void fit();                                                  // Breite an die Sammlung anpassen
    private:
        juce::Rectangle<float> plot() const { return getLocalBounds().toFloat().reduced (12.0f, 10.0f).withTrimmedBottom (14.0f); }
        juce::Point<float> position (const CollectionItem&) const;
        int dotAt (juce::Point<float>) const;
        Collection& owner;
        float minX = -10, maxX = 10;
    };
    class CurveView : public juce::Component
    {
    public:
        explicit CurveView (Collection& c) : owner (c) { setInterceptsMouseClicks (false, false); }
        void paint (juce::Graphics&) override;
    private:
        Collection& owner;
    };

    int getNumRows() override { return (int) rows.size(); }
    void paintListBoxItem (int, juce::Graphics&, int, int, bool) override;
    void listBoxItemClicked (int, const juce::MouseEvent&) override;
    void returnKeyPressed (int row) override { pickRow (row); }
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void timerCallback() override { refresh(); }

    void setupButton (juce::TextButton&, const juce::String&, std::function<void()>);
    void updateRows();
    void pickRow (int);
    void step (int);
    void setHover (int row);
    int rowOf (const juce::File&) const;
    void chooseFolder();
    void chooseFile();
    void rowMenu (int);
    void rate (int row);

    VintageLookAndFeel& lnf;
    CollectionSource* source = nullptr;
    juce::String title, stateText, message;
    std::vector<CollectionItem> all, rows;
    juce::File original, current;
    int seenVersion = -1, hover = -1;

    juce::TextEditor search;
    juce::ComboBox sortBox, targetBox;
    juce::TextButton favBtn, folderBtn, fileBtn, prevBtn, nextBtn, cancelBtn, okBtn;
    juce::ListBox list { {}, this };
    Map map { *this };
    CurveView curveView { *this };
    std::unique_ptr<juce::FileChooser> chooser;
    RatingFilter filter;
    RatingPopup popup { lnf };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Collection)
};
} // namespace kb
