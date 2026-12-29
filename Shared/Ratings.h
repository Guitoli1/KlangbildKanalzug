#pragma once

#include <juce_data_structures/juce_data_structures.h>
#include <map>
#include <set>

namespace kb
{
// Sterne (0 … 5) und eine kurze Notiz zu Profilen und IRs. Sie liegen in den gemeinsamen Einstellungen der Sammlung,
// deshalb sieht man sie in jedem Klangbild-Plugin. Die Dateien selbst bleiben unverändert.
class Ratings
{
public:
    struct Item
    {
        int stars = 0;
        juce::String note;
        juce::int64 size = 0;
        bool isEmpty() const { return stars <= 0 && note.isEmpty(); }
    };
    explicit Ratings (juce::PropertiesFile& p) : settings (p) { read(); }

    const Item& get (const juce::File& f) const
    {
        static const Item none;
        if (items.empty()) return none;
        const auto key = keyOf (f);
        const auto it = key.isEmpty() ? items.end() : items.find (key);
        return it == items.end() ? none : it->second;
    }
    int stars (const juce::File& f) const { return get (f).stars; }
    juce::String note (const juce::File& f) const { return get (f).note; }

    void set (const juce::File& f, int newStars, const juce::String& newNote)
    {
        reload();                                                    // ein anderes Plugin kann inzwischen bewertet haben
        if (const auto old = keyOf (f); old.isNotEmpty()) items.erase (old);
        Item i;
        i.stars = juce::jlimit (0, 5, newStars);
        i.note = newNote.replaceCharacters ("\t\r\n", "   ").trim().substring (0, 200);
        i.size = f.getSize();
        if (! i.isEmpty()) items[f.getFullPathName()] = i;

        juce::StringArray lines, liked;
        for (auto& [path, v] : items)
        {
            lines.add (juce::String (v.stars) + "\t" + juce::String (v.size) + "\t" + path + "\t" + v.note);
            if (v.stars > 0) liked.add (path);
        }
        settings.setValue ("bewertungen", lines.joinIntoString ("\n"));
        settings.setValue ("favoriten", liked.joinIntoString ("\n"));      // für ältere Fassungen der Plugins
        settings.saveIfNeeded();
        index();
    }
    void reload() { settings.saveIfNeeded(); settings.reload(); read(); }
    int version = 0;                                                 // steigt mit jedem Einlesen und jeder Änderung

private:
    // Umbenannte Ordner: Eine Datei mit gleichem Namen und gleicher Größe ist dieselbe
    juce::String keyOf (const juce::File& f) const
    {
        const auto path = f.getFullPathName();
        if (items.count (path) > 0) return path;
        const auto n = names.find (f.getFileName());
        if (n == names.end()) return {};
        if (const auto r = moved.find (path); r != moved.end()) return r->second;
        juce::String found;
        const auto size = f.getSize();
        for (auto& p : n->second)
            if (const auto it = items.find (p); it != items.end() && it->second.size == size && size > 0 && ! juce::File (p).existsAsFile()) found = p;
        moved[path] = found;
        return found;
    }
    void read()
    {
        items.clear();
        for (auto& l : juce::StringArray::fromLines (settings.getValue ("bewertungen")))
        {
            const auto t = juce::StringArray::fromTokens (l, "\t", "");
            if (t.size() < 3 || ! juce::File::isAbsolutePath (t[2])) continue;
            Item i;
            i.stars = juce::jlimit (0, 5, t[0].getIntValue()); i.size = t[1].getLargeIntValue(); i.note = t[3];
            if (! i.isEmpty()) items[t[2]] = i;
        }
        // Favoriten von früher zählen fünf Sterne
        for (auto& p : juce::StringArray::fromLines (settings.getValue ("favoriten")))
            if (p.isNotEmpty() && items.count (p) == 0) { Item i; i.stars = 5; if (juce::File::isAbsolutePath (p)) i.size = juce::File (p).getSize(); items[p] = i; }
        index();
    }
    void index()
    {
        names.clear(); moved.clear();
        for (auto& [path, v] : items) names[path.fromLastOccurrenceOf (juce::File::getSeparatorString(), false, false)].push_back (path);
        ++version;
    }

    juce::PropertiesFile& settings;
    std::map<juce::String, Item> items;
    std::map<juce::String, std::vector<juce::String>> names;
    mutable std::map<juce::String, juce::String> moved;
};
} // namespace kb
