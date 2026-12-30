#pragma once

#include "Collection.h"
#include "NamLibrary.h"
#include "AmpPartner.h"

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

    // Partnersuche für zwei Amps nebeneinander: der Amp im anderen Kanal und ob der eigene Kanal noch leer ist
    std::function<juce::File()> partnerFile;
    std::function<bool()> ownIsEmpty;
    juce::String partnerName { "A" };                                // Name des anderen Kanals
    bool searchesPartner() const { return partnerKnown && mode == partnerMode; }
    bool flipFor (const juce::File& f)                               // muss Kanal B dafür gedreht werden?
    {
        kompass::Cache::Item it;
        return partnerKnown && kompass::Cache::get().find (f, it) && ! it.broken && partner::rate (partnerData, it.m, goal, false).flip;
    }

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
        updatePartner();
        if (lib.getRoot() != juce::File()) return;
        kompass::settings().reload();
        auto p = kompass::settings().getValue (folderKey);
        if (p.isEmpty()) p = kompass::settings().getValue ("ordner");             // Pedale: solange kein eigener Ordner gewählt ist
        if (const juce::File f (p); p.isNotEmpty() && f.isDirectory()) lib.scan (f);
    }
    int version() override { return (lib.version.load() * 64 + goalVersion) * 2 + (lib.isScanning() ? 1 : 0); }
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
            if (pedal && gainrun::isSeriesFile (e->file)) continue;
            if (kompass::hidden().has (e->file)) { ++hiddenCount; continue; }
            CollectionItem i;
            i.file = e->file; i.name = e->name; i.measured = e->measured; i.broken = e->broken;
            juce::StringArray a { e->a2 ? "A2" : "", e->gear, e->folder }; a.removeEmptyStrings();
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
        juce::StringArray a { "Name", "Clean zuerst", "High-Gain zuerst", "Dunkel zuerst", "Hell zuerst", "Dynamisch zuerst", juce::String::fromUTF8 ("Ähnlich wie jetzt"), "A2 zuerst" };
        if (partnerKnown) a.add (juce::String::fromUTF8 ("Partner für ") + partnerName);
        return a;
    }
    int defaultSort() const override { return partnerKnown && ownIsEmpty && ownIsEmpty() ? partnerMode : 0; }
    void sortChosen (int m) override { mode = m; }
    juce::StringArray targetNames() const override { return partnerKnown ? juce::StringArray { "Ausgewogen", "Mehr Klarheit", "Mehr Druck" } : juce::StringArray(); }
    bool targetVisible() const override { return searchesPartner(); }
    int getTarget() const override { return goal; }
    void setTarget (int t) override { goal = juce::jlimit (0, (int) partner::numGoals - 1, t); goalVersion = (goalVersion + 1) & 63; }
    const irtools::Curve* targetCurve() const override { return searchesPartner() ? &partner::target (goal, partnerData.cab > 0.5f) : nullptr; }
    irtools::Curve shownCurve (const CollectionItem& i) const override
    {
        const auto it = searchesPartner() ? measured.find (i.file.getFullPathName()) : measured.end();
        return it != measured.end() ? partner::rate (partnerData, it->second->m, goal, false).curve : i.curve;
    }
    void prepareSort (std::vector<CollectionItem>& v, int m0, const juce::File& current) override
    {
        if (searchesPartner()) { rankPartners (v); return; }
        const auto now = measured.find (current.getFullPathName());
        for (auto& i : v)
        {
            const auto it = measured.find (i.file.getFullPathName());
            if (m0 == 7) { i.key = it != measured.end() && it->second->a2 ? 0.0f : 1.0f; continue; }
            if (it == measured.end()) continue;
            const auto& m = it->second->m;
            i.key = m0 == 1 ? m.gain : m0 == 2 ? -m.gain : m0 == 3 ? m.bright : m0 == 4 ? -m.bright : m0 == 5 ? -m.dynamics
                  : now != measured.end() ? kompass::distance (m, now->second->m) : 0.0f;
        }
    }
    bool accepts (const juce::File& f) const override { return kompass::Library::isNamFile (f) && ! (pedal && gainrun::isSeriesFile (f)); }
    juce::String filePattern() const override { return pedal ? "*.nam" : "*.nam;*.kbgain"; }
    Ratings& ratings() const override { return kompass::Library::ratings(); }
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
    juce::String mapHint() const override { return searchesPartner() ? juce::String::fromUTF8 ("Grün: ergänzt ") + partnerName + " am besten" : pedal ? juce::String() : juce::String::fromUTF8 ("Kreis: ohne Box · Quadrat: mit Box"); }
    juce::String curveTitle() const override { return searchesPartner() ? "A + B GEMISCHT  /  GESTRICHELT: ZIELKLANG" : "KLANG BEI LAUTEM SPIEL"; }

private:
    static constexpr int partnerMode = 8;
    void updatePartner()
    {
        partnerKnown = false;
        const auto f = partnerFile ? partnerFile() : juce::File();
        if (! f.existsAsFile()) return;
        const auto it = kompass::measureFile (f);                    // meist schon gemerkt, sonst dauert es hier einen Moment
        partnerKnown = ! it.broken; partnerData = it.m;
    }
    void rankPartners (std::vector<CollectionItem>& v)
    {
        std::vector<float> s;
        for (auto& i : v)
        {
            const auto it = measured.find (i.file.getFullPathName());
            if (it == measured.end()) continue;
            i.key = partner::rate (partnerData, it->second->m, goal, false).score;
            s.push_back (i.key);
        }
        if (s.empty()) return;
        std::sort (s.begin(), s.end());
        for (auto& i : v)
            if (i.measured)
            {
                const int r = partner::rank (s, i.key);
                i.kind = juce::String::fromUTF8 (partner::rankName (r)) + juce::String::fromUTF8 (" · ") + i.kind;
                i.colour = partner::rankColour (r); i.strong = r == 0;
            }
    }

    kompass::Library& lib;
    const char* folderKey;
    const bool pedal;
    int hiddenCount = 0, mode = 0, goal = 0, goalVersion = 0;
    bool partnerKnown = false;
    kompass::Measurement partnerData;
    std::map<juce::String, kompass::EntryPtr> measured;
};
} // namespace kb
