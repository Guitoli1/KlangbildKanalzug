#pragma once

#include <juce_data_structures/juce_data_structures.h>
#include <set>

namespace kb
{
// Ausgeblendete Dateien einer Sammlung: Sie bleiben auf der Festplatte (alte Projekte finden sie weiterhin),
// tauchen aber in keiner Klangbild-Liste und auf keiner Karte mehr auf.
class HiddenFiles
{
public:
    explicit HiddenFiles (juce::PropertiesFile& p) : settings (p) { read(); }
    bool has (const juce::File& f) const { return ! files.empty() && files.count (f.getFullPathName()) > 0; }
    int count() const { return (int) files.size(); }
    std::vector<juce::File> all() const { std::vector<juce::File> r; for (auto& f : files) r.push_back (juce::File (f)); return r; }
    void set (const std::vector<juce::File>& list, bool hide)
    {
        reload();
        for (auto& f : list) { if (hide) files.insert (f.getFullPathName()); else files.erase (f.getFullPathName()); }
        juce::StringArray a; for (auto& f : files) a.add (f);
        settings.setValue ("ausgeblendet", a.joinIntoString ("\n"));
        settings.saveIfNeeded();
    }
    void reload() { settings.reload(); read(); }
private:
    void read()
    {
        files.clear();
        for (auto& p : juce::StringArray::fromLines (settings.getValue ("ausgeblendet"))) if (p.isNotEmpty()) files.insert (p);
    }
    juce::PropertiesFile& settings;
    std::set<juce::String> files;
};
} // namespace kb
