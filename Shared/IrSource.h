#pragma once

#include "Collection.h"
#include "IrLibrary.h"
#include "NamData.h"
#include "BoxFit.h"

namespace kb
{
// Boxen-IRs für das Sammlungs-Fenster. Ist der Amp davor vermessen, lässt sich nach „Passt zum Amp“ sortieren.
class IrSource : public CollectionSource
{
public:
    explicit IrSource (IrLibrary& l) : lib (l) {}
    std::function<juce::File()> ampFile;                             // Amp vor dieser Box; fehlt sie, zählt der zuletzt in Duo/Kompass geladene
    std::function<void (const juce::File&)> measureAmp;              // unbekannten Amp im Hintergrund vermessen (nur Plugins mit NAM)

    juce::File getRoot() const override { return lib.getRoot(); }
    void setRoot (const juce::File& f) override
    {
        IrLibrary::settings().setValue ("ordner", f.getFullPathName());
        IrLibrary::settings().saveIfNeeded();
        lib.scan (f);
    }
    void open() override
    {
        asked = juce::File();
        updateAmp();
        IrLibrary::hidden().reload();
        if (lib.getRoot() != juce::File()) return;
        IrLibrary::settings().reload();
        if (const auto p = IrLibrary::settings().getValue ("ordner"); p.isNotEmpty() && juce::File (p).isDirectory()) lib.scan (juce::File (p));
    }
    int version() override
    {
        if (++calls % 8 == 0 && ! ampKnown) updateAmp();             // wird vielleicht gerade noch vermessen
        return lib.version.load() * 4096 + ampVersion * 2 + (lib.isScanning() ? 1 : 0);
    }
    juce::String state (int shown) const override
    {
        const auto u = [] (const char* s) { return juce::String::fromUTF8 (s); };
        if (lib.getRoot() == juce::File()) return u ("Noch kein Ordner gewählt");
        juce::String s;
        if (lib.isScanning()) s = "Lese " + juce::String (lib.done.load()) + " von " + juce::String (lib.total.load()) + u (" …");
        else
        {
            const int n = lib.total.load() - lib.skipped.load() - hiddenCount;
            s = (shown < n ? juce::String (shown) + " von " : juce::String()) + juce::String (n) + " IRs";
            if (hiddenCount > 0) s << u (" · ") << hiddenCount << " ausgeblendet";
        }
        if (ampKnown && ampHasCab)   s << u ("  ·  Achtung: In „") << amp.getFileNameWithoutExtension() << u ("“ steckt schon eine Box");
        else if (ampKnown)           s << "  " << u ("·  Amp: ") << amp.getFileNameWithoutExtension();
        else if (amp != juce::File() && measureAmp) s << u ("  ·  Amp wird vermessen …");
        else                         s << u ("  ·  Amp unbekannt: in Duo oder Kompass einmal aus der Karte laden");
        return s;
    }
    std::vector<CollectionItem> items() override
    {
        const auto list = lib.snapshot();
        std::vector<CollectionItem> r;
        r.reserve (list.size());
        std::vector<float> devs;
        hiddenCount = 0;
        for (auto& e : list)
        {
            if (IrLibrary::hidden().has (e->file)) { ++hiddenCount; continue; }
            CollectionItem i;
            i.file = e->file; i.name = e->name; i.info = (e->stations > 0 ? "Mikrofonfahrt, " + juce::String (e->stations) + " Stationen" + (e->folder.isNotEmpty() ? juce::String::fromUTF8 (" · ") : juce::String()) : juce::String()) + e->folder; i.measured = true; i.curve = e->curve; i.square = e->stations == 0;
            i.x = e->bright;
            i.y = e->body;                                                             // schlank … bauchig, wird unten eingepasst
            i.colour = juce::Colour (0xffe9c25a);
            if (ampKnown) { i.key = boxfit::deviation (ampCurve, e->curve, wanted); devs.push_back (i.key); }
            r.push_back (std::move (i));
        }
        if (! r.empty())
        {
            std::vector<float> b;
            for (auto& i : r) b.push_back (i.y);
            std::sort (b.begin(), b.end());
            const float lo = b[(size_t) ((double) (b.size() - 1) * 0.03)], hi = juce::jmax (lo + 1.0f, b[(size_t) ((double) (b.size() - 1) * 0.97)]);
            for (auto& i : r) i.y = 0.04f + 0.92f * (i.y - lo) / (hi - lo);
        }
        fits.clear();
        if (! devs.empty())
        {
            // Rang in der eigenen Sammlung: beste 5 %, beste 25 %, obere Hälfte
            std::sort (devs.begin(), devs.end());
            auto limit = [&devs] (double part) { return devs[(size_t) juce::jmin ((double) devs.size() - 1.0, part * (double) devs.size())]; };
            const float a = limit (0.05), b = limit (0.25), c = limit (0.5);
            for (auto& i : r)
            {
                fits[i.file.getFullPathName()] = i.key;
                const int rank = i.key <= a ? 0 : i.key <= b ? 1 : i.key <= c ? 2 : 3;
                static const char* const words[] = { "passt sehr gut", "passt gut", "geht", "passt weniger" };
                const juce::uint32 colours[] = { 0xff9ddc62, 0xffd8d060, 0xffb8935a, 0xff7a6656 };
                i.kind = words[rank]; i.colour = juce::Colour (colours[rank]); i.strong = rank == 0;
            }
        }
        else
            for (auto& i : r) i.kind = i.x < -4.0f ? "dunkel" : i.x > 3.5f ? "hell" : "mittel";
        return r;
    }
    juce::StringArray sortNames() const override
    {
        return { "Name", "Passt zum Amp", "Dunkel zuerst", "Hell zuerst", "Bauchig zuerst", juce::String::fromUTF8 ("Ähnlich wie jetzt") };
    }
    int defaultSort() const override { return ampKnown ? 1 : 0; }
    void prepareSort (std::vector<CollectionItem>& v, int mode, const juce::File& current) override
    {
        const CollectionItem* now = nullptr;
        for (auto& i : v) if (i.file == current) now = &i;
        const auto like = now != nullptr ? now->curve : irtools::Curve {};
        for (auto& i : v)
        {
            const auto f = fits.find (i.file.getFullPathName());
            i.key = mode == 1 ? (f != fits.end() ? f->second : 0.0f) : mode == 2 ? i.x : mode == 3 ? -i.x : mode == 4 ? -i.y
                  : now != nullptr ? irtools::distance (i.curve, like) : 0.0f;
        }
    }
    bool accepts (const juce::File& f) const override { return IrLibrary::isIrFile (f); }
    juce::String filePattern() const override { return "*.wav;*.aif;*.aiff;*.flac;*.kbmic"; }
    bool isFavourite (const juce::File& f) const override { return IrLibrary::isFavourite (f); }
    void toggleFavourite (const juce::File& f) override { IrLibrary::toggleFavourite (f); }
    juce::String emptyText() const override { return juce::String::fromUTF8 ("Hier erscheint jede Box deiner Sammlung als Punkt. Wähle oben den Ordner mit deinen IRs."); }
    void paintZones (juce::Graphics& g, juce::Rectangle<float> r, VintageLookAndFeel& lnf) const override
    {
        g.setColour (vintage::cream.withAlpha (0.07f));
        for (int i = 1; i < 4; ++i)
        {
            g.drawVerticalLine ((int) (r.getX() + r.getWidth() * (float) i / 4.0f), r.getY(), r.getBottom());
            g.drawHorizontalLine ((int) (r.getY() + r.getHeight() * (float) i / 4.0f), r.getX(), r.getRight());
        }
        g.setColour (vintage::cream.withAlpha (0.5f)); g.setFont (lnf.labelFont (12.5f, 0.08f));
        g.drawText ("bauchig", r.reduced (8.0f, 3.0f), juce::Justification::topLeft);
        g.drawText ("schlank", r.reduced (8.0f, 3.0f), juce::Justification::bottomLeft);
    }
    juce::String mapHint() const override { return ampKnown ? juce::String::fromUTF8 ("Grün: passt am besten zu deinem Amp") : juce::String(); }
    juce::StringArray targetNames() const override { return { "Ausgewogen", "Setzt sich durch", "Rund und weich" }; }
    int getTarget() const override { return wanted; }
    void setTarget (int t) override
    {
        wanted = juce::jlimit (0, (int) boxfit::numTargets - 1, t);
        ++ampVersion;
    }
    const irtools::Curve* targetCurve() const override { return ampKnown ? &boxfit::target (wanted) : nullptr; }
    irtools::Curve shownCurve (const CollectionItem& i) const override { return ampKnown ? boxfit::combine (ampCurve, i.curve) : i.curve; }
    juce::String curveTitle() const override { return ampKnown ? "AMP + BOX  /  GESTRICHELT: ZIELKLANG" : "KLANG DER BOX"; }

    bool knowsAmp() const { return ampKnown; }

private:
    void updateAmp()
    {
        const auto f = ampFile ? ampFile() : kompass::lastAmp();
        kompass::Cache::Item it;
        bool known = false;
        if (f.existsAsFile())
        {
            auto& c = kompass::Cache::get();
            known = c.find (f, it);
            if (! known) { c.refresh(); known = c.find (f, it); }
            if (! known && measureAmp && asked != f) { asked = f; measureAmp (f); }
            known = known && ! it.broken;
        }
        if (f == amp && known == ampKnown) return;
        amp = f; ampKnown = known; ampCurve = it.m.loud; ampHasCab = it.m.cab > 0.5f;
        ++ampVersion;
    }

    IrLibrary& lib;
    juce::File amp, asked;
    irtools::Curve ampCurve {};
    bool ampKnown = false, ampHasCab = false;
    int ampVersion = 0, calls = 0, wanted = 0, hiddenCount = 0;
    std::map<juce::String, float> fits;
};
} // namespace kb
