#pragma once

// IR-Bibliothek: liest einen Ordner samt Unterordnern im Hintergrund ein und wertet jede IR aus.
// Ordner und Favoriten gelten für Atlas, Box und den Kanalzug gemeinsam.

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_data_structures/juce_data_structures.h>
#include <set>
#include "IrTools.h"
#include "HiddenFiles.h"
#include "MicSeries.h"

struct IrEntry
{
    juce::File file;
    juce::String name, folder;
    irtools::Curve curve {};
    float bright = 0, body = 0, ms = 0;
    int stations = 0;                               // > 0: Mikrofonfahrt mit so vielen Stationen
};

class IrLibrary : private juce::Thread
{
public:
    static constexpr double maxFileSeconds = 5.0;   // längere Dateien sind keine Boxen-IRs
    static constexpr int maxFiles = 10000;

    IrLibrary() : juce::Thread ("Klangbild Atlas Bibliothek") {}
    ~IrLibrary() override { stopThread (5000); }

    static bool isIrFile (const juce::File& f) { return f.hasFileExtension ("wav;aif;aiff;flac;kbmic"); }

    static bool read (const juce::File& f, irtools::Buf& mono, double& rate, double maxSec = 1.5)
    {
        if (mic::isSeriesFile (f))                    // Mikrofonfahrt: ihre mittlere Station steht für das Ganze
        {
            mic::Series s;
            if (! mic::Series::load (f, s)) return false;
            mono = s.stations[s.stations.size() / 2].ir; rate = mic::rate;
            return true;
        }
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
        if (r == nullptr || r->lengthInSamples <= 0 || r->sampleRate < 8000 || r->numChannels == 0
            || (double) r->lengthInSamples > r->sampleRate * maxFileSeconds)
            return false;
        const int len = (int) juce::jmin (r->lengthInSamples, (juce::int64) (r->sampleRate * maxSec));
        juce::AudioBuffer<float> b ((int) juce::jmin (2u, r->numChannels), len);
        if (! r->read (&b, 0, len, 0, true, b.getNumChannels() > 1))
            return false;
        mono = irtools::toMono (b);
        rate = r->sampleRate;
        for (float v : mono)
            if (! std::isfinite (v)) return false;
        return b.getMagnitude (0, len) > 1.0e-6f;
    }

    void scan (const juce::File& dir)
    {
        stopThread (5000);
        root = dir;
        {
            const juce::ScopedLock sl (lock);
            entries.clear();
        }
        skipped = 0; done = 0; total = 0;
        version++;
        if (dir.isDirectory())
            startThread (juce::Thread::Priority::low);
    }

    juce::File getRoot() const { return root; }
    bool isScanning() const { return isThreadRunning(); }
    std::vector<std::shared_ptr<const IrEntry>> snapshot() const { const juce::ScopedLock sl (lock); return entries; }

    std::atomic<int> version { 0 }, skipped { 0 }, done { 0 }, total { 0 };

    //==========================================================================
    static juce::PropertiesFile& settings()
    {
        static juce::PropertiesFile file ([]
        {
            juce::PropertiesFile::Options o;
            o.applicationName = "KlangbildAtlas";
            o.filenameSuffix = ".settings";
            o.folderName = "Klangbild";
            o.osxLibrarySubFolder = "Application Support";
            o.millisecondsBeforeSaving = 300;
            return o;
        }());
        return file;
    }
    static kb::HiddenFiles& hidden() { static kb::HiddenFiles h (settings()); return h; }      // in Atlas aussortierte IRs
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

    void run() override
    {
        std::vector<juce::File> files;
        for (const auto& it : juce::RangedDirectoryIterator (root, true, "*", juce::File::findFiles | juce::File::ignoreHiddenFiles))
        {
            if (threadShouldExit()) return;
            if (isIrFile (it.getFile())) files.push_back (it.getFile());
            if ((int) files.size() >= maxFiles) break;
        }
        total = (int) files.size();
        for (auto& f : files)
        {
            if (threadShouldExit()) return;
            irtools::Buf m; double rate = 48000;
            if (read (f, m, rate))
            {
                auto e = std::make_shared<IrEntry>();
                e->file = f;
                e->name = f.getFileNameWithoutExtension();
                const auto parent = f.getParentDirectory();
                e->folder = parent == root ? juce::String() : parent.getRelativePathFrom (root);
                e->ms = (float) ((double) m.size() * 1000.0 / rate);
                if (mic::isSeriesFile (f)) { mic::Series s; if (mic::Series::load (f, s)) e->stations = (int) s.stations.size(); }
                e->curve = irtools::analyse (m, rate);
                e->bright = irtools::brightness (e->curve);
                e->body = irtools::body (e->curve);
                const juce::ScopedLock sl (lock);
                entries.push_back (std::move (e));
            }
            else
                skipped++;
            if (++done % 25 == 0) version++;
        }
        version++;
    }

    juce::File root;
    mutable juce::CriticalSection lock;
    std::vector<std::shared_ptr<const IrEntry>> entries;
};
