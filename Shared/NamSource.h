#pragma once

#include "Collection.h"
#include "NamLibrary.h"

namespace kb
{
// Von allen Fenstern eines Plugins gemeinsam benutzt; die Messungen selbst teilen sich alle Klangbild-Plugins
struct AmpLibrary : kompass::Library {};
struct PedalLibrary : kompass::Library {};

// NAM-Profile für das Sammlungs-Fenster (Amps oder Pedale, je mit eigenem Ordner)
class NamSource : public CollectionSource
{
public:
    NamSource (kompass::Library& l, const char* key, bool isPedal = false) : lib (l), folderKey (key), pedal (isPedal) {}

    juce::File getRoot() const override { return lib.getRoot(); }
    void setRoot (const juce::File& f) override
    {
        kompass::settings().setValue (folderKey, f.getFullPathName());
        kompass::settings().saveIfNeeded();
        lib.scan (f);
    }
    void open() override
    {
        kompass::hidden().reload();
        if (lib.getRoot() != juce::File()) return;
        kompass::settings().reload();
        auto p = kompass::settings().getValue (folderKey);
        if (p.isEmpty()) p = kompass::settings().getValue ("ordner");             // Pedale: solange kein eigener Ordner gewählt ist
        if (const juce::File f (p); p.isNotEmpty() && f.isDirectory()) lib.scan (f);
    }
    int version() override { return lib.version.load() * 2 + (lib.isScanning() ? 1 : 0); }
    juce::String state (int shown) const override
    {
        if (lib.getRoot() == juce::File()) return juce::String::fromUTF8 ("Noch kein Ordner gewählt");
        if (lib.isScanning()) return "Messe " + juce::String (lib.done.load()) + " von " + juce::String (lib.total.load()) + juce::String::fromUTF8 (" …");
        const int n = lib.total.load() - hiddenCount;
        auto s = (shown < n ? juce::String (shown) + " von " : juce::String()) + juce::String (n) + " Profile";
        if (hiddenCount > 0) s << juce::String::fromUTF8 (" · ") << hiddenCount << " ausgeblendet";
        if (lib.broken > 0) s << juce::String::fromUTF8 (" · ") << lib.broken.load() << " nicht lesbar";
        return s;
    }
    std::vector<CollectionItem> items() override
    {
        std::vector<CollectionItem> r;
        measured.clear();
        hiddenCount = 0;
        for (auto& e : lib.snapshot())
        {
            if (kompass::hidden().has (e->file)) { ++hiddenCount; continue; }
            CollectionItem i;
            i.file = e->file; i.name = e->name; i.measured = e->measured; i.broken = e->broken;
            juce::StringArray a { e->gear, e->folder }; a.removeEmptyStrings();
            i.info = a.joinIntoString (juce::String::fromUTF8 (" · "));
            if (e->measured)
            {
                i.kind = e->kind(); i.colour = kompass::gainColour (e->m.gain); i.curve = e->m.loud; i.square = e->m.cab > 0.5f;
                i.x = e->m.bright; i.y = kompass::gainPosition (e->m.gain);
                measured[e->file.getFullPathName()] = e;
            }
            r.push_back (std::move (i));
        }
        return r;
    }
    juce::StringArray sortNames() const override
    {
        return { "Name", "Clean zuerst", "High-Gain zuerst", "Dunkel zuerst", "Hell zuerst", "Dynamisch zuerst", juce::String::fromUTF8 ("Ähnlich wie jetzt") };
    }
    void prepareSort (std::vector<CollectionItem>& v, int mode, const juce::File& current) override
    {
        const auto now = measured.find (current.getFullPathName());
        for (auto& i : v)
        {
            const auto it = measured.find (i.file.getFullPathName());
            if (it == measured.end()) continue;
            const auto& m = it->second->m;
            i.key = mode == 1 ? m.gain : mode == 2 ? -m.gain : mode == 3 ? m.bright : mode == 4 ? -m.bright : mode == 5 ? -m.dynamics
                  : now != measured.end() ? kompass::distance (m, now->second->m) : 0.0f;
        }
    }
    bool accepts (const juce::File& f) const override { return kompass::Library::isNamFile (f); }
    juce::String filePattern() const override { return "*.nam"; }
    bool isFavourite (const juce::File& f) const override { return kompass::Library::isFavourite (f); }
    void toggleFavourite (const juce::File& f) override { kompass::Library::toggleFavourite (f); }
    juce::String emptyText() const override
    {
        return juce::String::fromUTF8 (pedal ? "Hier erscheint jedes Pedal-Profil als Punkt. Wähle oben einen Ordner." : "Hier erscheint jedes Profil deiner Sammlung als Punkt. Wähle oben einen Ordner.");
    }
    void paintZones (juce::Graphics& g, juce::Rectangle<float> r, VintageLookAndFeel& lnf) const override
    {
        static const char* const amps[] = { "Clean", "Angezerrt", "Crunch", "Lead", "High-Gain" };
        static const char* const pedals[] = { "Sauber", "Leicht", "Mittel", "Stark", "Extrem" };
        const float mid[] = { 0.0f, 32.0f, 60.0f, 82.0f, 100.0f };
        for (int i = 0; i < 5; ++i)
        {
            const auto z = juce::Rectangle<float> (r.getX(), r.getBottom() - r.getHeight() * (float) (i + 1) / 5.0f, r.getWidth(), r.getHeight() / 5.0f);
            g.setColour (kompass::gainColour (mid[i]).withAlpha (i % 2 == 0 ? 0.075f : 0.04f)); g.fillRect (z);
            g.setColour (kompass::gainColour (mid[i]).withAlpha (0.7f)); g.setFont (lnf.labelFont (12.5f, 0.08f));
            g.drawText (pedal ? pedals[i] : amps[i], z.reduced (8.0f, 3.0f), juce::Justification::topLeft);
        }
    }
    juce::String mapHint() const override { return pedal ? juce::String() : juce::String::fromUTF8 ("Kreis: ohne Box · Quadrat: mit Box"); }
    juce::String curveTitle() const override { return "KLANG BEI LAUTEM SPIEL"; }

private:
    kompass::Library& lib;
    const char* folderKey;
    const bool pedal;
    int hiddenCount = 0;
    std::map<juce::String, kompass::EntryPtr> measured;
};
} // namespace kb
