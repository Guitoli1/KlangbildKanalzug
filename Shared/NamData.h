#pragma once

// Was Klangbild über ein NAM-Profil weiß: Messwerte und ihre gemeinsame Ablage für alle Plugins.
// Kommt ohne den NAM-Code aus, damit auch Box und Atlas die Messungen lesen können.

#include <juce_core/juce_core.h>
#include <juce_data_structures/juce_data_structures.h>
#include <juce_graphics/juce_graphics.h>
#include <map>
#include "IrTools.h"
#include "HiddenFiles.h"

namespace kompass
{
constexpr int numLevels = 17;                                       // −48 … 0 dBFS in 3-dB-Schritten
inline float levelDb (int i) { return -48.0f + 3.0f * (float) i; }
constexpr int impulseLength = 1024;
constexpr double softDb = -36.0, loudDb = -18.0;                     // Effektivwert des Testrauschens

struct Measurement
{
    irtools::Curve loud {}, soft {};                                // Frequenzgang, Mittel 100 Hz – 5 kHz = 0 dB
    std::array<float, numLevels> thd {};                            // Verzerrung in % (Oberwellen und Rauschen gegen Gesamtsignal)
    std::array<float, numLevels> out {};                            // Ausgangspegel in dB
    std::array<float, impulseLength> impulse {};                    // linearer Anteil bei lautem Spiel, auf 48 kHz
    float lufs = -18.0f;                                            // Lautheit bei lautem Spiel
    float gain = 0;                                                 // 0 (clean) … 100 (High-Gain)
    float dynamics = 100;                                           // 100 % = leise bleibt so leise, wie gespielt; 0 % = immer gleich laut
    float bright = 0, body = 0;
    float cab = 0;                                                  // 1 = Lautsprecher und Mikrofon stecken schon im Profil
};

inline const char* gainName (float g) { return g < 22.0f ? "Clean" : g < 45.0f ? "Angezerrt" : g < 76.0f ? "Crunch" : g < 88.0f ? "Lead" : "High-Gain"; }   // Grenzen an 259 echten Profilen geeicht

// Lautheit bei einem bestimmten Spielpegel (Effektivwert in dBFS): Clean-Amps folgen dem Anschlag, High-Gain kaum
inline float loudnessAt (const Measurement& m, float rmsDb)
{
    auto at = [&m] (float peakDb)
    {
        const float x = juce::jlimit (0.0f, (float) (numLevels - 1), (peakDb + 48.0f) / 3.0f);
        const int i = juce::jmin (numLevels - 2, (int) x);
        return m.out[(size_t) i] + (x - (float) i) * (m.out[(size_t) i + 1] - m.out[(size_t) i]);
    };
    return m.lufs + at (rmsDb + 3.0f) - at ((float) loudDb + 3.0f);
}

// Wie verschieden zwei Profile klingen (für „Ähnlich wie A“)
inline float distance (const Measurement& a, const Measurement& b)
{
    const float g = (a.gain - b.gain) * 0.12f, d = (a.dynamics - b.dynamics) * 0.05f, t = irtools::distance (a.loud, b.loud);
    return std::sqrt (g * g + d * d + t * t);
}
inline juce::Colour gainColour (float gain)
{
    static const std::pair<float, juce::Colour> stops[] = { { 0.0f, juce::Colour (0xff8cc4ec) }, { 30.0f, juce::Colour (0xff9bd67a) }, { 60.0f, juce::Colour (0xffe9c25a) },
                                                            { 82.0f, juce::Colour (0xffe9904a) }, { 100.0f, juce::Colour (0xffe8483a) } };
    for (int i = 1; i < 5; ++i)
        if (gain <= stops[i].first || i == 4)
            return stops[i - 1].second.interpolatedWith (stops[i].second, juce::jlimit (0.0f, 1.0f, (gain - stops[i - 1].first) / (stops[i].first - stops[i - 1].first)));
    return stops[4].second;
}

// Höhe auf der Karte: fünf gleich hohe Zonen
inline float gainPosition (float gain)
{
    const float edge[] = { 0.0f, 22.0f, 45.0f, 76.0f, 88.0f, 100.0f };
    for (int i = 0; i < 5; ++i)
        if (gain <= edge[i + 1] || i == 4)
            return ((float) i + juce::jlimit (0.0f, 1.0f, (gain - edge[i]) / (edge[i + 1] - edge[i]))) / 5.0f;
    return 1.0f;
}

//==============================================================================
// Gemerkte Messungen. Schlüssel: Pfad, Größe und Änderungszeit
class Cache
{
public:
    struct Item { Measurement m; juce::String gear; bool broken = false; };
    static Cache& get() { static Cache c; return c; }

    static juce::String key (const juce::File& f) { return f.getFullPathName() + "|" + juce::String (f.getSize()) + "|" + juce::String (f.getLastModificationTime().toMilliseconds()); }
    // Hat ein anderes Klangbild-Plugin inzwischen gemessen, dessen Ergebnisse dazunehmen
    void refresh()
    {
        const juce::ScopedLock sl (lock);
        if (file().getLastModificationTime() == loadedTime) return;
        auto mine = items;
        load();
        for (auto& [k, v] : mine) items[k] = v;
    }
    bool find (const juce::File& f, Item& out)
    {
        const juce::ScopedLock sl (lock);
        const auto it = items.find (key (f));
        if (it == items.end()) return false;
        out = it->second; return true;
    }
    void add (const juce::File& f, const Item& i) { const juce::ScopedLock sl (lock); items[key (f)] = i; dirty = true; }

    void save()
    {
        const juce::ScopedLock sl (lock);
        if (! dirty) return;
        juce::InterProcessLock ipl ("KlangbildKompassMessungen");
        const juce::InterProcessLock::ScopedLockType guard (ipl);
        auto mine = items;
        load();                                      // was andere Programme inzwischen gemessen haben, behalten
        for (auto& [k, v] : mine) items[k] = v;
        file().getParentDirectory().createDirectory();
        const juce::TemporaryFile tmp (file());
        {
            juce::FileOutputStream os (tmp.getFile());
            if (! os.openedOk()) return;
            os.writeInt (magic); os.writeInt ((int) sizeof (Measurement)); os.writeInt ((int) items.size());
            for (auto& [k, v] : items) { os.writeString (k); os.writeString (v.gear); os.writeBool (v.broken); os.write (&v.m, sizeof (Measurement)); }
            os.flush();
            if (os.getStatus().failed()) return;
        }
        if (tmp.overwriteTargetFileWithTemporary()) { dirty = false; loadedTime = file().getLastModificationTime(); }
    }

    static juce::File file() { return folder().getChildFile ("Kompass-Messungen.bin"); }
    static juce::File folder()
    {
       #if JUCE_MAC
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Application Support/Klangbild");
       #else
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Klangbild");
       #endif
    }

private:
    static constexpr int magic = 0x4b4b0001;         // letzte Stellen: Fassung der Messung
    static_assert (std::is_trivially_copyable_v<Measurement>);
    Cache() { load(); }
    void load()
    {
        loadedTime = file().getLastModificationTime();
        juce::FileInputStream is (file());
        if (! is.openedOk() || is.readInt() != magic || is.readInt() != (int) sizeof (Measurement)) return;
        const int n = is.readInt();
        for (int i = 0; i < n && ! is.isExhausted(); ++i)
        {
            const auto k = is.readString();
            Item it;
            it.gear = is.readString(); it.broken = is.readBool();
            if (is.read (&it.m, sizeof (Measurement)) != (int) sizeof (Measurement)) break;
            items[k] = it;
        }
    }
    juce::CriticalSection lock;
    std::map<juce::String, Item> items;
    juce::Time loadedTime;
    bool dirty = false;
};

//==============================================================================
// Einstellungen, die Kompass, Duo, Box, Atlas und der Kanalzug teilen: Ordner, Favoriten, zuletzt benutzter Amp
inline juce::PropertiesFile& settings()
{
    static juce::PropertiesFile file ([]
    {
        juce::PropertiesFile::Options o;
        o.applicationName = "KlangbildKompass";
        o.filenameSuffix = ".settings";
        o.folderName = "Klangbild";
        o.osxLibrarySubFolder = "Application Support";
        o.millisecondsBeforeSaving = 300;
        return o;
    }());
    return file;
}

// In Kompass aussortierte Profile
inline kb::HiddenFiles& hidden() { static kb::HiddenFiles h (settings()); return h; }

inline void rememberAmp (const juce::File& f)
{
    settings().setValue ("letzterAmp", f.getFullPathName());
    settings().saveIfNeeded();
}
inline juce::File lastAmp()
{
    settings().reload();                               // vielleicht hat ihn gerade ein anderes Plugin geladen
    const auto p = settings().getValue ("letzterAmp");
    return p.isNotEmpty() ? juce::File (p) : juce::File();
}
} // namespace kompass
