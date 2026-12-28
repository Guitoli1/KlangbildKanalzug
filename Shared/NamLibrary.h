#pragma once

// NAM-Bibliothek: listet einen Ordner samt Unterordnern sofort auf und misst jedes Profil einmal im Hintergrund.
// Die Messungen liegen in einer gemeinsamen Datei und gelten für alle Klangbild-Plugins und Instanzen.

#include <juce_data_structures/juce_data_structures.h>
#include <map>
#include <set>
#include "NamAnalysis.h"
#include "GainSeries.h"

namespace kompass
{
struct Entry
{
    juce::File file;
    juce::String name, folder, gear;                 // gear = Angaben aus der Datei (Hersteller, Modell, Art)
    bool measured = false, broken = false;
    Measurement m;
    juce::String kind() const { return juce::String (gainName (m.gain)) + (m.cab > 0.5f ? juce::String::fromUTF8 (" · mit Box") : juce::String()); }
};
using EntryPtr = std::shared_ptr<const Entry>;

// Ein Profil messen – oder das gemerkte Ergebnis nehmen
inline Cache::Item measureFile (const juce::File& f, const std::function<bool()>& stop = {})
{
    Cache::Item it;
    if (Cache::get().find (f, it)) return it;
    it.broken = true;
    if (gainrun::isSeriesFile (f))                   // Gain-Reihe: bringt ihre Messwerte mit, gezeigt wird die mittlere Stufe
    {
        gainrun::Series s;
        if (gainrun::Series::load (f, s))
        {
            it.broken = false; it.m = s.steps[(size_t) s.middle()].m;
            it.gear = "Gain-Reihe, " + juce::String ((int) s.steps.size()) + " Stufen";
        }
        Cache::get().add (f, it);
        return it;
    }
    try
    {
        const auto json = nam::validate_nam_file (std::filesystem::path (f.getFullPathName().toStdString()));
        if (const auto md = json.find ("metadata"); md != json.end() && md->is_object())
        {
            juce::StringArray a;
            for (auto* k : { "gear_make", "gear_model", "tone_type" })
                if (const auto v = md->find (k); v != md->end() && v->is_string())
                    a.addIfNotAlreadyThere (juce::String (juce::CharPointer_UTF8 (v->template get<std::string>().c_str())).trim());
            a.removeEmptyStrings();
            it.gear = a.joinIntoString (" ").substring (0, 80);
        }
        nam::DspLoadOptions o; o.prewarm = false;
        auto dsp = nam::get_dsp (json, o);
        const double r = dsp != nullptr ? dsp->GetExpectedSampleRate() : 0.0;
        it.broken = dsp == nullptr || ! measure (*dsp, r > 0 ? r : 48000.0, it.m, stop);
    }
    catch (...) { it.broken = true; }
    if (it.broken) it.m = {};
    if (! (stop && stop())) Cache::get().add (f, it);
    return it;
}

// Eine Stufe für eine Gain-Reihe holen: „Pfad.nam“ oder „Pfad.kbgain|Nummer“
inline bool readStep (const juce::String& origin, gainrun::Step& out)
{
    const juce::File f (origin.upToFirstOccurrenceOf ("|", false, false));
    if (! f.existsAsFile()) return false;
    if (gainrun::isSeriesFile (f))
    {
        gainrun::Series s;
        const int i = origin.fromFirstOccurrenceOf ("|", false, false).getIntValue();
        if (! gainrun::Series::load (f, s) || ! juce::isPositiveAndBelow (i, (int) s.steps.size())) return false;
        out = std::move (s.steps[(size_t) i]);
        return true;
    }
    const auto it = measureFile (f);
    if (it.broken) return false;
    juce::MemoryBlock mb;
    if (! f.loadFileAsData (mb)) return false;
    out.name = f.getFileNameWithoutExtension(); out.origin = origin; out.m = it.m;
    out.json.assign (static_cast<const char*> (mb.getData()), mb.getSize());
    return true;
}

//==============================================================================
class Library : private juce::Thread
{
public:
    static constexpr int maxFiles = 10000;
    Library() : juce::Thread ("Klangbild Kompass Bibliothek") {}
    ~Library() override { stopThread (10000); }

    static bool isNamFile (const juce::File& f) { return f.hasFileExtension ("nam") || gainrun::isSeriesFile (f); }

    void scan (const juce::File& dir)
    {
        stopThread (10000);
        root = dir;
        { const juce::ScopedLock sl (lock); entries.clear(); }
        done = 0; total = 0; broken = 0;
        version++;
        if (dir.isDirectory()) startThread (juce::Thread::Priority::low);
    }

    juce::File getRoot() const { return root; }
    bool isScanning() const { return isThreadRunning(); }
    std::vector<EntryPtr> snapshot() const { const juce::ScopedLock sl (lock); return entries; }
    std::atomic<int> version { 0 }, done { 0 }, total { 0 }, broken { 0 };

    static juce::PropertiesFile& settings() { return kompass::settings(); }
    static bool isFavourite (const juce::File& f) { return favourites().count (f.getFullPathName()) > 0; }
    static void toggleFavourite (const juce::File& f)
    {
        auto& s = favourites();
        if (! s.erase (f.getFullPathName())) s.insert (f.getFullPathName());
        juce::StringArray a;
        for (auto& p : s) a.add (p);
        settings().setValue ("favoriten", a.joinIntoString ("\n"));
        settings().saveIfNeeded();
    }

private:
    static std::set<juce::String>& favourites()
    {
        static std::set<juce::String> s = []
        {
            std::set<juce::String> r;
            for (auto& p : juce::StringArray::fromLines (settings().getValue ("favoriten")))
                if (p.isNotEmpty()) r.insert (p);
            return r;
        }();
        return s;
    }

    EntryPtr make (const juce::File& f, const Cache::Item* it) const
    {
        auto e = std::make_shared<Entry>();
        e->file = f;
        e->name = f.getFileNameWithoutExtension();
        const auto parent = f.getParentDirectory();
        e->folder = parent == root ? juce::String() : parent.getRelativePathFrom (root);
        if (it != nullptr) { e->measured = ! it->broken; e->broken = it->broken; e->m = it->m; e->gear = it->gear; }
        return e;
    }

    void run() override
    {
        std::vector<EntryPtr> list;
        for (const auto& it : juce::RangedDirectoryIterator (root, true, "*", juce::File::findFiles | juce::File::ignoreHiddenFiles))
        {
            if (threadShouldExit()) return;
            if (isNamFile (it.getFile()))
            {
                Cache::Item c;
                const bool known = Cache::get().find (it.getFile(), c);
                list.push_back (make (it.getFile(), known ? &c : nullptr));
                if (known) { ++done; if (c.broken) ++broken; }
            }
            if ((int) list.size() >= maxFiles) break;
        }
        total = (int) list.size();
        { const juce::ScopedLock sl (lock); entries = list; }
        version++;

        int fresh = 0;
        for (size_t i = 0; i < list.size(); ++i)
        {
            if (list[i]->measured || list[i]->broken) continue;
            const auto it = measureFile (list[i]->file, [this] { return threadShouldExit(); });
            if (threadShouldExit()) break;
            {
                const juce::ScopedLock sl (lock);
                entries[i] = make (list[i]->file, &it);
            }
            if (it.broken) ++broken;
            ++done; ++fresh;
            if (fresh % 5 == 0) version++;
            if (fresh % 40 == 0) Cache::get().save();
        }
        Cache::get().save();
        version++;
    }

    juce::File root;
    mutable juce::CriticalSection lock;
    std::vector<EntryPtr> entries;
};

//==============================================================================
// Vermisst einzelne Profile im Hintergrund, z. B. einen Amp, der nicht über die Karte geladen wurde
class Probe : private juce::Thread
{
public:
    Probe() : juce::Thread ("Klangbild Amp-Messung") {}
    ~Probe() override { stopThread (10000); }
    void start (const juce::File& f)
    {
        { const juce::ScopedLock sl (lock); waiting.addIfNotAlreadyThere (f); }
        startThread (juce::Thread::Priority::low);
    }
private:
    void run() override
    {
        while (! threadShouldExit())
        {
            juce::File f;
            { const juce::ScopedLock sl (lock); if (waiting.isEmpty()) break; f = waiting.removeAndReturn (0); }
            measureFile (f, [this] { return threadShouldExit(); });
            Cache::get().save();
        }
    }
    juce::CriticalSection lock;
    juce::Array<juce::File> waiting;
};
} // namespace kompass
