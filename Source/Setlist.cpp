#include "KanalzugProcessor.h"
#include "../Modules/Pedal/PluginProcessor.h"
#include "../Modules/Duo/PluginProcessor.h"
#include "../Modules/Box/PluginProcessor.h"

// Setliste: Songs mit eigenen Szenen, in der Reihenfolge des Abends.
// Beim Weiterschalten klingt der alte Song, bis die erste Szene des neuen fertig geladen und eingespielt ist.

namespace
{
constexpr int namPedal = 12;
juce::String u8 (const char* s) { return juce::String (juce::CharPointer_UTF8 (s)); }
juce::String cleanText (const juce::String& s, int length) { return s.replaceCharacters ("\r\n\t", "   ").trim().substring (0, length); }
}

const live::Song& KanalzugAudioProcessor::getSong (int index)
{
    if (index == song) syncSong();
    return songs[(size_t) index];
}

// Den Parameter „Song“ nachziehen, ohne den Song noch einmal aufzurufen
void KanalzugAudioProcessor::showSongParameter()
{
    const float v = pSong->convertTo0to1 ((float) (song + 1));
    if (! juce::approximatelyEqual (v, pSong->getValue())) pSong->setValueNotifyingHost (v);
    songParamReset.store (true);
}

void KanalzugAudioProcessor::syncSong()
{
    if (! juce::isPositiveAndBelow (song, (int) songs.size())) return;
    songs[(size_t) song].scenes = scenes;
    songs[(size_t) song].pedals = pedalFiles();
}

void KanalzugAudioProcessor::startSetlist()
{
    if (! songs.empty()) return;
    live::Song s;
    s.name = "Song 1"; s.scenes = scenes; s.pedals = pedalFiles();
    songs.push_back (std::move (s));
    song = 0; ++setlistVersion;
    showSongParameter();
}

void KanalzugAudioProcessor::endSetlist()
{
    if (leveler.isRunning()) return;
    songs.clear(); song = -1; levelUndo.clear(); neighbourRigs = {};
    ++setlistVersion;
    showSongParameter();
}

int KanalzugAudioProcessor::addSong (live::Song s, int at)
{
    if (leveler.isRunning() || (int) songs.size() >= maxSongs) return -1;
    syncSong();
    if (s.name.trim().isEmpty()) s.name = "Song " + juce::String (songs.size() + 1);
    if (! juce::isPositiveAndNotGreaterThan (at, (int) songs.size())) at = (int) songs.size();
    songs.insert (songs.begin() + at, std::move (s));
    if (song >= at) ++song;
    levelUndo.clear(); ++setlistVersion;
    if (song < 0) { song = at; applySong(); }
    else showSongParameter();
    return at;
}

void KanalzugAudioProcessor::copySong (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) songs.size())) return;
    auto s = getSong (index);
    s.name << " (Kopie)";
    addSong (std::move (s), index + 1);
}

void KanalzugAudioProcessor::removeSong (int index)
{
    if (leveler.isRunning() || ! juce::isPositiveAndBelow (index, (int) songs.size())) return;
    if (songs.size() == 1) { endSetlist(); return; }
    syncSong();
    songs.erase (songs.begin() + index);
    levelUndo.clear(); ++setlistVersion;
    if (index < song) { --song; showSongParameter(); }
    else if (index == song) { song = juce::jmin (song, (int) songs.size() - 1); applySong(); }
}

void KanalzugAudioProcessor::moveSong (int from, int to)
{
    const int n = (int) songs.size();
    if (leveler.isRunning() || from == to || ! juce::isPositiveAndBelow (from, n) || ! juce::isPositiveAndBelow (to, n)) return;
    syncSong();
    auto s = std::move (songs[(size_t) from]);
    songs.erase (songs.begin() + from);
    songs.insert (songs.begin() + to, std::move (s));
    if (song == from) song = to;
    else if (from < song && to >= song) --song;
    else if (from > song && to <= song) ++song;
    levelUndo.clear(); ++setlistVersion;
    showSongParameter();
}

void KanalzugAudioProcessor::setSongText (int index, const juce::String& name, const juce::String& note)
{
    if (! juce::isPositiveAndBelow (index, (int) songs.size())) return;
    if (const auto t = cleanText (name, 60); t.isNotEmpty()) songs[(size_t) index].name = t;
    songs[(size_t) index].note = cleanText (note, 120);
    ++setlistVersion;
}

void KanalzugAudioProcessor::setSongStart (int scene)
{
    if (! juce::isPositiveAndBelow (song, (int) songs.size())) return;
    songs[(size_t) song].start = scene;
    ++setlistVersion;
}

void KanalzugAudioProcessor::selectSong (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) songs.size())) return;
    syncSong();
    if (index == song)                                               // noch einmal angetippt: zurück zum Anfang des Songs
    {
        if (const int first = songs[(size_t) song].firstScene(); first >= 0) selectScene (first);
        return;
    }
    song = index;
    applySong();
}

void KanalzugAudioProcessor::stepSong (int direction)
{
    if (songs.empty()) return;
    const int to = juce::jlimit (0, (int) songs.size() - 1, song + direction);
    if (to != song) selectSong (to);                                 // am Ende der Liste bleibt es beim letzten Song
}

void KanalzugAudioProcessor::applySong()
{
    const auto& s = songs[(size_t) song];
    ++setlistVersion;
    showSongParameter();
    const int first = s.firstScene();
    if (first < 0)                                                   // noch leer: der jetzige Klang bleibt stehen
    {
        wantedScene.store (-1); activeScene.store (-1);
        scenes = s.scenes;
        compileScenes();
        return;
    }
    wantedScene.store (-1);
    scenes = s.scenes;
    setPedalFiles (s);
    compileScenes();
    activeScene.store (-1);
    wantedScene.store (first);
}

//==============================================================================
std::array<juce::String, 4> KanalzugAudioProcessor::pedalFiles() const
{
    std::array<juce::String, 4> f;
    for (size_t s = 0; s < 4; ++s)
        if (const auto* p = dynamic_cast<const PedalAudioProcessor*> (slots[s].inst[namPedal].get())) f[s] = p->apvts.state.getProperty ("path").toString();
    return f;
}

void KanalzugAudioProcessor::setPedalFiles (const live::Song& s)
{
    for (int i = 0; i < numSlots; ++i)
    {
        const auto& want = s.pedals[(size_t) i];
        bool used = false;                                           // nur anfassen, was der Song wirklich benutzt
        for (auto& c : s.scenes)
            if (const auto t = c.values.find ("main/" + typeParamID (numFixed + i)); c.used && t != c.values.end()) used = used || juce::roundToInt (t->second) == namPedal;
        if (! used || want.isEmpty()) continue;
        if (auto* p = dynamic_cast<PedalAudioProcessor*> (ensureSlotInstance (i, namPedal)))
            if (p->apvts.state.getProperty ("path").toString() != want)
            {
                juce::String error;
                p->loadModel (juce::File (want), error);
            }
    }
}

//==============================================================================
// Damit der nächste Song sofort da ist: Seine Amps, Boxen und Pedale werden geladen, während der jetzige noch läuft.
// Je Aufruf nur eine Datei, der nächste Song vor dem vorigen
void KanalzugAudioProcessor::preloadSongs()
{
    if (! prepared || songs.empty() || isSceneSwitching()) return;
    std::array<juce::uint32, 2> keep {};
    bool loaded = false;
    for (int dir : { 1, -1 })
    {
        const int at = song + dir;
        if (! juce::isPositiveAndBelow (at, (int) songs.size())) continue;
        for (auto& c : songs[(size_t) at].scenes)
        {
            if (! c.used) continue;
            for (int k = 0; k < 2; ++k)
            {
                const std::array<juce::String, 2> files { c.files[(size_t) (2 * k)], c.files[(size_t) (2 * k + 1)] };
                auto& r = rigs[(size_t) k];
                int have = -1;
                for (int i = 0; i < maxRigs && have < 0; ++i) if (r.inst[(size_t) i] != nullptr && filesOf (*r.inst[(size_t) i]) == files) have = i;
                if (have < 0 && ! loaded)
                {
                    neighbourRigs[(size_t) k] |= keep[(size_t) k];
                    std::array<int, live::numScenes> none; none.fill (-1);
                    // Nur, wenn dafür kein anderes vorgeladenes Gerät weichen muss
                    juce::uint32 busy = neighbourRigs[(size_t) k] | (1u << r.live.load()) | r.busy.load();
                    for (auto& x : compiled) if (x.used) busy |= 1u << x.rig[(size_t) k];
                    if (juce::countNumberOfBits (busy) < maxRigs) { have = rigFor (k, files, none); loaded = true; }
                }
                if (have >= 0) keep[(size_t) k] |= 1u << have;
            }
            for (int i = 0; i < numSlots; ++i)
                if (const auto t = c.values.find ("main/" + typeParamID (numFixed + i)); t != c.values.end() && ! loaded)
                    if (const int type = juce::jlimit (0, numSlotTypes - 1, juce::roundToInt (t->second)); slots[(size_t) i].inst[(size_t) type] == nullptr) { ensureSlotInstance (i, type); loaded = true; }
        }
    }
    neighbourRigs = keep;
}

bool KanalzugAudioProcessor::isSongReady (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) songs.size())) return false;
    for (auto& c : (index == song ? scenes : songs[(size_t) index].scenes))
        for (int k = 0; k < 2 && c.used; ++k)
        {
            const std::array<juce::String, 2> files { c.files[(size_t) (2 * k)], c.files[(size_t) (2 * k + 1)] };
            bool have = false;
            for (auto& p : rigs[(size_t) k].inst) have = have || (p != nullptr && filesOf (*p) == files);
            if (! have) return false;
        }
    return true;
}

//==============================================================================
// Ein gewöhnliches Kanalzug-Preset als Song: seine Szenen, oder sein Klang als erste Szene.
// Steckt eine ganze Setliste darin, kommen alle ihre Songs
std::vector<live::Song> KanalzugAudioProcessor::songsFromPreset (const juce::File& f)
{
    juce::MemoryBlock mb;
    if (! f.loadFileAsData (mb) || mb.getSize() == 0) return {};
    if (const auto xml = getXmlFromBinary (mb.getData(), (int) mb.getSize()); xml == nullptr || ! xml->hasTagName ("KlangbildKanalzugState")) return {};
    auto p = std::make_unique<KanalzugAudioProcessor>();
    p->freeze();
    p->setStateInformation (mb.getData(), (int) mb.getSize());
    if (p->numSongs() > 0) { p->syncSong(); return p->songs; }
    bool any = false;
    for (auto& s : p->scenes) any = any || s.used;
    if (! any) p->storeScene (0, "Klang");
    live::Song s;
    s.name = cleanText (f.getFileNameWithoutExtension(), 60); s.scenes = p->scenes; s.pedals = p->pedalFiles();
    return { s };
}

// Preset gewählt, während eine Setliste läuft: Es soll sie nicht aus Versehen wegwischen
bool KanalzugAudioProcessor::offerPreset (const juce::File& f, juce::Component& at, std::function<void()> load)
{
    if (songs.empty()) return false;
    juce::MemoryBlock mb;
    if (! f.loadFileAsData (mb)) return false;
    const auto xml = getXmlFromBinary (mb.getData(), (int) mb.getSize());
    if (xml == nullptr || xml->getChildByName ("Setlist") != nullptr) return false;       // eine andere Setliste: ganz normal laden
    juce::PopupMenu m;
    m.addSectionHeader (u8 ("Setliste mit ") + juce::String (songs.size()) + (songs.size() == 1 ? " Song" : " Songs"));
    m.addItem (1, u8 ("„") + f.getFileNameWithoutExtension() + u8 ("“ als neuen Song anhängen"));
    m.addItem (2, "Alles durch das Preset ersetzen");
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (at), [this, f, load = std::move (load), safe = juce::Component::SafePointer<juce::Component> (&at)] (int r)
    {
        if (safe == nullptr || r == 0) return;
        if (r == 2) { load(); return; }
        int last = -1;
        for (auto& s : songsFromPreset (f)) last = addSong (std::move (s));
        if (last >= 0) selectSong (last);
        if (onSongAdded) onSongAdded();
    });
    return true;
}

//==============================================================================
void KanalzugAudioProcessor::sceneToXml (juce::XmlElement& parent, const live::Scene& s, int index)
{
    if (! s.used) return;
    auto* c = parent.createNewChildElement ("Scene");
    c->setAttribute ("ampA", s.files[0]); c->setAttribute ("ampB", s.files[1]);
    c->setAttribute ("boxA", s.files[2]); c->setAttribute ("boxB", s.files[3]);
    if (s.boost != 0) c->setAttribute ("boost", s.boost);
    c->setAttribute ("index", index); c->setAttribute ("name", s.name); c->setAttribute ("order", s.order);
    juce::String t;
    for (auto& [key, v] : s.values) t << key << "=" << juce::String (v, 5) << ";";
    c->addTextElement (t);
}

bool KanalzugAudioProcessor::sceneFromXml (const juce::XmlElement& c, std::array<live::Scene, live::numScenes>& to) const
{
    const int i = c.getIntAttribute ("index", -1);
    if (! juce::isPositiveAndBelow (i, live::numScenes)) return false;
    auto& s = to[(size_t) i];
    s.used = true; s.name = c.getStringAttribute ("name"); s.order = c.getStringAttribute ("order");
    s.boost = juce::jlimit (-6.0f, 6.0f, (float) c.getDoubleAttribute ("boost", 0.0));
    s.hasFiles = c.hasAttribute ("ampA");
    s.files = { c.getStringAttribute ("ampA"), c.getStringAttribute ("ampB"), c.getStringAttribute ("boxA"), c.getStringAttribute ("boxB") };
    if (! s.hasFiles)                                                // ältere Fassung: ein Amp und eine Box für alle Szenen
    {
        const auto fd = filesOf (*fixedProcessor (duo)), fb = filesOf (*fixedProcessor (box));
        s.files = { fd[0], fd[1], fb[0], fb[1] }; s.hasFiles = true;
    }
    for (const auto& pair : juce::StringArray::fromTokens (c.getAllSubText(), ";", ""))
        if (pair.contains ("="))
            s.values[pair.upToFirstOccurrenceOf ("=", false, false).trim()] = pair.fromFirstOccurrenceOf ("=", false, false).getFloatValue();
    return true;
}

void KanalzugAudioProcessor::saveSetlist (juce::XmlElement& root) const
{
    if (songs.empty()) return;
    auto* e = root.createNewChildElement ("Setlist");
    e->setAttribute ("current", song);
    for (int i = 0; i < (int) songs.size(); ++i)
    {
        const auto& s = songs[(size_t) i];
        auto* x = e->createNewChildElement ("Song");
        x->setAttribute ("name", s.name);
        if (s.note.isNotEmpty()) x->setAttribute ("note", s.note);
        if (s.start >= 0) x->setAttribute ("start", s.start);
        const auto pedals = i == song ? pedalFiles() : s.pedals;
        for (size_t p = 0; p < pedals.size(); ++p) if (pedals[p].isNotEmpty()) x->setAttribute ("pedal" + juce::String (p + 1), pedals[p]);
        if (i != song)                                               // die Szenen des laufenden Songs stehen schon in „Scenes“
            for (int k = 0; k < live::numScenes; ++k) sceneToXml (*x, s.scenes[(size_t) k], k);
    }
}

void KanalzugAudioProcessor::loadSetlist (const juce::XmlElement& root)
{
    songs.clear(); song = -1; neighbourRigs = {}; songSteps.store (0);
    ++setlistVersion;
    const auto* e = root.getChildByName ("Setlist");
    if (e == nullptr) { showSongParameter(); return; }
    for (auto* x : e->getChildWithTagNameIterator ("Song"))
    {
        if ((int) songs.size() >= maxSongs) break;
        live::Song s;
        s.name = cleanText (x->getStringAttribute ("name"), 60); s.note = cleanText (x->getStringAttribute ("note"), 120);
        s.start = juce::jlimit (-1, live::numScenes - 1, x->getIntAttribute ("start", -1));
        for (size_t p = 0; p < s.pedals.size(); ++p) s.pedals[p] = x->getStringAttribute ("pedal" + juce::String (p + 1));
        for (auto* c : x->getChildWithTagNameIterator ("Scene")) sceneFromXml (*c, s.scenes);
        if (s.name.isEmpty()) s.name = "Song " + juce::String (songs.size() + 1);
        songs.push_back (std::move (s));
    }
    if (songs.empty()) return;
    song = juce::jlimit (0, (int) songs.size() - 1, e->getIntAttribute ("current", 0));
    songs[(size_t) song].scenes = scenes;
    showSongParameter();
}
