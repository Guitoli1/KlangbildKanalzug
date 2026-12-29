#pragma once

#include "Ratings.h"
#include "VintageUI.h"

// Sterne und Notizen: Zeichen in der Liste, Filter und das kleine Fenster zum Bewerten
namespace kb
{
// Welche Einträge zeigt die Liste?
struct RatingFilter
{
    int minStars = 0;                                                // 0 = alle
    bool notesOnly = false;
    bool isOn() const { return minStars > 0 || notesOnly; }
    bool passes (const Ratings::Item& i) const { return i.stars >= minStars && (! notesOnly || i.note.isNotEmpty()); }
    juce::String text() const
    {
        return notesOnly ? "MIT NOTIZ" : minStars == 0 ? "STERNE" : minStars == 5 ? "5 STERNE" : "AB " + juce::String (minStars) + (minStars == 1 ? " STERN" : " STERNEN");
    }
    static void choose (VintageLookAndFeel& lnf, juce::Component& button, RatingFilter now, std::function<void (RatingFilter)> done)
    {
        juce::PopupMenu m; m.setLookAndFeel (&lnf);
        m.addItem (100, "Alle zeigen", true, ! now.isOn());
        m.addSeparator();
        for (int s = 5; s >= 1; --s) m.addItem (s, s == 5 ? "Nur 5 Sterne" : "Ab " + juce::String (s) + (s == 1 ? " Stern" : " Sternen"), true, ! now.notesOnly && now.minStars == s);
        m.addSeparator();
        m.addItem (101, "Mit Notiz", true, now.notesOnly);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (button), [done = std::move (done), safe = juce::Component::SafePointer<juce::Component> (&button)] (int r)
        {
            if (r == 0 || safe == nullptr) return;
            RatingFilter f;
            if (r == 101) f.notesOnly = true; else if (r < 100) f.minStars = r;
            done (f);
        });
    }
};

inline juce::Path starPath (juce::Point<float> centre, float radius) { juce::Path p; p.addStar (centre, 5, radius * 0.45f, radius); return p; }

// Links in jeder Zeile: ein Stern, darin die Anzahl. Der kleine Punkt heißt: Es gibt eine Notiz
inline void paintRating (juce::Graphics& g, VintageLookAndFeel& lnf, juce::Point<float> centre, const Ratings::Item& i)
{
    if (i.stars > 0)
    {
        g.setColour (vintage::gold.interpolatedWith (juce::Colour (0xff6d5a3a), (float) (5 - i.stars) * 0.17f));
        juce::Path p; p.addStar (centre.translated (0.0f, 0.5f), 5, 6.4f, 11.5f);
        g.fillPath (p);
        g.setColour (juce::Colour (0xff1a1410)); g.setFont (lnf.labelFont (12.0f, 0.0f));
        g.drawText (juce::String (i.stars), juce::Rectangle<float> (16.0f, 16.0f).withCentre (centre.translated (0.0f, 0.5f)), juce::Justification::centred);
    }
    else
    {
        g.setColour (vintage::cream.withAlpha (0.35f));
        g.strokePath (starPath (centre, 8.0f), juce::PathStrokeType (1.0f));
        if (i.note.isNotEmpty()) { g.setColour (vintage::gold); g.fillEllipse (juce::Rectangle<float> (5.0f, 5.0f).withCentre (centre.translated (8.0f, -7.0f))); }
    }
}

// Liegt über dem ganzen Fenster, sichtbar ist nur die Karte. Klick daneben, Eingabe oder Escape schließt und behält
class RatingPopup : public juce::Component
{
public:
    explicit RatingPopup (VintageLookAndFeel& l) : lnf (l)
    {
        note.setTextToShowWhenEmpty (juce::String::fromUTF8 ("Notiz, zum Beispiel: gut für den Refrain"), vintage::cream.withAlpha (0.4f));
        note.setFont (lnf.labelFontRegular (16.0f));
        note.setInputRestrictions (200);
        note.setIndents (8, 7);
        note.setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff120e0b));
        note.setColour (juce::TextEditor::textColourId, vintage::cream);
        note.setColour (juce::TextEditor::outlineColourId, juce::Colours::black);
        note.setColour (juce::TextEditor::focusedOutlineColourId, vintage::gold);
        note.setColour (juce::CaretComponent::caretColourId, vintage::gold);
        note.onReturnKey = [this] { close(); };
        note.onEscapeKey = [this] { close(); };
        note.onTextChange = [this] { store(); };
        addAndMakeVisible (note);
        setAlwaysOnTop (true);
        setVisible (false);
    }
    ~RatingPopup() override { if (isVisible()) store(); }

    // where: Stelle im Elternfenster, neben der die Karte aufgeht
    void open (Ratings& r, const juce::File& f, const juce::String& title, juce::Point<int> where, std::function<void()> changed)
    {
        if (isVisible()) close();
        r.reload();
        ratings = nullptr;                                           // beim Füllen nichts sichern
        file = f; name = title; onChange = std::move (changed); hover = 0;
        const auto i = r.get (f);
        stars = i.stars; note.setText (i.note, juce::dontSendNotification); saved = i;
        ratings = &r;
        if (auto* p = getParentComponent()) setBounds (p->getLocalBounds());
        card = juce::Rectangle<int> (330, 142).withPosition (where.x, where.y).constrainedWithin (getLocalBounds().reduced (6));
        note.setBounds (card.getX() + 14, card.getBottom() - 46, card.getWidth() - 28, 32);
        setVisible (true); toFront (false);
        note.grabKeyboardFocus();
        repaint();
    }
    void close()
    {
        if (! isVisible()) return;
        store();
        setVisible (false);
        ratings = nullptr;
    }
    void setStars (int s) { stars = s; store(); repaint(); }         // auch für Tests
    void setNote (const juce::String& s) { note.setText (s, juce::dontSendNotification); store(); }

    void paint (juce::Graphics& g) override
    {
        const auto r = card.toFloat();
        g.setColour (juce::Colours::black.withAlpha (0.45f)); g.fillRoundedRectangle (r.translated (0.0f, 4.0f).expanded (3.0f), 9.0f);
        g.setColour (juce::Colour (0xff2a221c)); g.fillRoundedRectangle (r, 7.0f);
        g.setColour (vintage::gold); g.drawRoundedRectangle (r.reduced (0.75f), 7.0f, 1.5f);
        g.setColour (vintage::cream); g.setFont (lnf.labelFontRegular (15.0f));
        g.drawText (name, card.reduced (14, 8).withHeight (20), juce::Justification::centredLeft, true);
        const int shown = hover > 0 ? hover : stars;
        for (int i = 1; i <= 5; ++i)
        {
            const auto p = starPath (star (i).getCentre().toFloat().translated (0.0f, 1.0f), 15.0f);
            if (i <= shown) { g.setColour (hover > 0 ? vintage::gold.brighter (0.25f) : vintage::gold); g.fillPath (p); }
            else { g.setColour (vintage::cream.withAlpha (0.4f)); g.strokePath (p, juce::PathStrokeType (1.2f)); }
        }
        static const char* const words[] = { "", "taugt nicht", "geht so", "gut", "sehr gut", "Liebling" };
        g.setColour (vintage::cream.withAlpha (0.65f)); g.setFont (lnf.labelFontRegular (14.0f));
        g.drawText (words[shown], star (5).getRight() + 10, star (5).getY(), card.getRight() - star (5).getRight() - 22, star (5).getHeight(), juce::Justification::centredLeft);
    }
    void mouseMove (const juce::MouseEvent& e) override { if (const int h = at (e.getPosition()); h != hover) { hover = h; repaint(); } }
    void mouseExit (const juce::MouseEvent&) override { hover = 0; repaint(); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (const int s = at (e.getPosition()); s > 0) { hover = 0; setStars (s == stars ? 0 : s); }      // noch einmal auf denselben Stern: keine Wertung
        else if (! card.contains (e.getPosition())) close();
    }
    void parentSizeChanged() override { if (isVisible()) close(); }

private:
    juce::Rectangle<int> star (int i) const { return { card.getX() + 12 + (i - 1) * 38, card.getY() + 36, 38, 48 }; }
    int at (juce::Point<int> p) const { for (int i = 1; i <= 5; ++i) if (star (i).contains (p)) return i; return 0; }
    void store()
    {
        if (ratings == nullptr || (stars == saved.stars && note.getText().trim() == saved.note)) return;
        ratings->set (file, stars, note.getText());
        saved.stars = stars; saved.note = note.getText().trim();
        if (onChange) onChange();
    }

    VintageLookAndFeel& lnf;
    Ratings* ratings = nullptr;
    juce::File file;
    juce::String name;
    Ratings::Item saved;
    std::function<void()> onChange;
    juce::TextEditor note;
    juce::Rectangle<int> card;
    int stars = 0, hover = 0;
};
} // namespace kb
