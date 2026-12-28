#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "VintageUI.h"
#include "IrTools.h"
#include "HiddenFiles.h"

// Sammlung aufräumen: findet doppelte und fast gleiche Profile oder IRs, zeigt sie in Gruppen und blendet
// auf Wunsch alle bis auf einen Vertreter aus. Gelöscht wird nur einzeln, nach Rückfrage und in den Papierkorb.
namespace kb
{
struct TidyItem
{
    juce::File file;
    juce::String name, info;
    juce::Colour colour;
    irtools::Curve curve {};
    float bright = 0;                       // zum Vorsortieren: |Unterschied| ≤ 4 × Abstand
    bool favourite = false;
};

// Gruppen ähnlicher Einträge. Der Erste jeder Gruppe bleibt; alle anderen liegen höchstens limit von ihm entfernt.
std::vector<std::vector<int>> findGroups (const std::vector<TidyItem>&, float limit, const std::function<float (int, int)>& distance);

class Tidy : public juce::Component, private juce::ListBoxModel
{
public:
    explicit Tidy (VintageLookAndFeel&);
    ~Tidy() override;

    std::function<std::vector<TidyItem>()> getItems;                 // alle vermessenen Einträge, auch ausgeblendete
    std::function<std::function<float (int, int)>()> getDistance;    // Abstand zweier Einträge der letzten getItems-Liste
    std::function<void (const juce::File&)> onAudition;
    std::function<void()> onChanged;                                 // Liste und Karte neu aufbauen
    HiddenFiles* hidden = nullptr;
    juce::String word = "Profile";

    void open();
    void close();
    void hideExtras();
    void showAll();
    void setStrictness (int s);                                      // 0 streng, 1 mittel, 2 großzügig
    int numGroups() const { return (int) groups.size(); }
    int numExtras() const;
    static float limitFor (int strictness) { return strictness == 0 ? 0.25f : strictness == 1 ? 0.5f : 1.0f; }

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Row { int group, item; bool keep; };
    int getNumRows() override { return (int) rows.size(); }
    void paintListBoxItem (int, juce::Graphics&, int, int, bool) override;
    void listBoxItemClicked (int, const juce::MouseEvent&) override;
    void setupButton (juce::TextButton&, const juce::String&, std::function<void()>);
    void rebuild();
    void trash (juce::File);

    class Curves : public juce::Component
    {
    public:
        explicit Curves (Tidy& t) : owner (t) {}
        void paint (juce::Graphics&) override;
        Tidy& owner;
    };

    VintageLookAndFeel& lnf;
    std::vector<TidyItem> items;
    std::vector<std::vector<int>> groups;
    std::vector<float> dists;                                        // Abstand zum Vertreter, je Zeile
    std::vector<Row> rows;
    int current = -1;
    bool showingHidden = false;
    juce::String message;
    juce::ComboBox strictBox;
    juce::TextButton hiddenBtn, hideBtn, closeBtn;
    juce::ListBox list { {}, this };
    Curves curves { *this };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Tidy)
};
} // namespace kb
