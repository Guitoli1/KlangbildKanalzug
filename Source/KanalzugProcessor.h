#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "TunerPanel.h"
#include "Scenes.h"
#include "SceneLevel.h"
#include "PresetBar.h"

namespace kompass { class Probe; }

// Der Kanalzug verkettet die Klangbild-Plugins als Module. Der Kalibrator steht immer vorn,
// alle anderen Kacheln – feste Module und vier frei belegbare Pedal-Steckplätze – lassen sich
// in der Oberfläche per Ziehen in jede Reihenfolge bringen.
class KanalzugAudioProcessor : public juce::AudioProcessor, public kb::PresetGuest, private juce::Timer
{
public:
    KanalzugAudioProcessor();
    ~KanalzugAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 8.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==========================================================================
    // Kacheln: 0–7 feste Module, 8–11 Pedal-Steckplätze
    static constexpr int numFixed = 8, numSlots = 4, numItems = numFixed + numSlots, numSlotTypes = 13;
    enum Fixed { kal = 0, drive, duo, box, opto, eq, raum, gate };
    struct ItemInfo { const char* id; const char* title; bool defaultOn; };
    static const std::array<ItemInfo, numItems>& itemInfos();
    static const std::array<const char*, numSlotTypes>& slotTypeTitles();
    using Order = std::array<int, numItems>;
    static Order defaultOrder();
    static bool isSlot (int item) { return item >= numFixed; }

    static juce::String onParamID (int item)   { return juce::String ("on_") + itemInfos()[(size_t) item].id; }
    static juce::String typeParamID (int item) { return juce::String ("type_") + itemInfos()[(size_t) item].id; }

    juce::String itemTitle (int item) const;          // bei Steckplätzen der gewählte Pedaltyp
    bool isItemOn (int item) const { return onParams[(size_t) item]->load() > 0.5f; }
    int slotType (int item) const { return isSlot (item) ? juce::roundToInt (typeParams[(size_t) (item - numFixed)]->load()) : -1; }
    juce::AudioProcessor* getItemProcessor (int item);   // nur Message-Thread
    // Ändert sich, wenn hinter einer Kachel ein anderes Gerät steckt (Pedaltyp oder Amp der Szene)
    int itemVariant (int item) const { return isSlot (item) ? slotType (item) : item == duo ? rigs[0].live.load() : item == box ? rigs[1].live.load() : -1; }

    Order getOrder() const { return unpack (orderPacked.load()); }
    void setOrder (const Order&);                       // nur Message-Thread

    juce::AudioProcessorValueTreeState apvts;
    std::atomic<float> vuL { 0 }, vuR { 0 }, meterL { 0 }, meterR { 0 };
    // Für die Anzeigen in Kacheln und Rack: Spitzenpegel hinter jedem Modul (Oberfläche holt sie mit exchange ab)
    std::array<std::atomic<float>, numItems> itemPeak {};
    std::atomic<float> inputPeak { 0 };
    float itemReduction (int item);          // aktuelle Pegelreduktion in dB (positiv), -1 = Modul hat keine; nur Message-Thread
    tuner::Tap tunerTap;                     // eingebautes Stimmgerät (misst den Eingang)

    //==========================================================================
    // Szenen (alles hier vom Message-Thread aus)
    void storeScene (int index, const juce::String& name = {});     // jetzigen Klang ablegen
    void clearScene (int index);
    void renameScene (int index, const juce::String& name);
    void selectScene (int index);                                    // wirkt am nächsten Blockanfang
    void rigToAllScenes (int index);                                 // Amp und Box einer Szene in alle übernehmen
    juce::String sceneAmps (int index) const;                        // Namen der hörbaren Amps
    int audibleSlot (int item);                                      // Kanal (0/1), den man in Duo oder Box gerade vor allem hört
    void measureAmp (const juce::File&);
    void noteLoadedFiles();                                          // nach dem Laden in Duo oder Box: Szenen, die das Gerät mitbenutzen, abkoppeln
    juce::File loadedFile (int item, int slot);
    bool isSceneSwitching() const { return wantedScene.load() >= 0; }
    juce::File ampInUse();                                           // der hörbare Amp, für „Passt zum Amp“
    void makeStarterScenes();                                        // vier Vorschläge aus dem jetzigen Klang
    void setSceneBoost (int index, float db);                        // Zuschlag einer Szene (z. B. Solo +3 dB); ändert ihren Ausgangspegel mit
    void levelScenes (bool wholeSetlist = false);                    // alle Szenen gleich laut machen (läuft im Hintergrund)
    void undoLeveling();
    bool canUndoLeveling() const { return ! levelUndo.empty(); }
    struct LevelReport { int version = 0, scenes = 0, songs = 0; double biggest = 0, lowered = 0; int tooQuiet = -1, tooQuietSong = -1; } levelReport;
    live::PhraseRecorder recorder;                                   // die zuletzt gespielten Takte
    live::Leveler leveler { *this };
    const live::Scene& getScene (int index) const { return scenes[(size_t) index]; }
    int getActiveScene() const { return activeScene.load(); }        // -1 = keine
    bool isSceneModified();                                          // seit dem Aufrufen etwas verstellt?
    juce::StringArray sceneModules (int index) const;                // eingeschaltete Module in Signalreihenfolge
    std::array<std::atomic<int>, live::numActions> bindings {};      // MIDI-Zuordnung (live::Binding)
    std::atomic<int> learnAction { -1 };                             // diese Aktion wartet auf einen Fußschalter
    std::atomic<int> lastMidi { 0 };                                 // zuletzt empfangen, zur Anzeige
    std::atomic<int> midiCount { 0 }, tunerRequests { 0 };

    //==========================================================================
    // Setliste (alles vom Message-Thread aus). Ein Song hat eigene acht Szenen; die Szenen des laufenden Songs liegen in „scenes“,
    // die Amps des nächsten und des vorigen Songs werden im Hintergrund schon geladen
    static constexpr int maxSongs = 80;
    int numSongs() const { return (int) songs.size(); }
    int currentSong() const { return song; }                         // -1 = keine Setliste
    const live::Song& getSong (int index);                           // mit den aktuellen Szenen
    const live::Song& songInfo (int index) const { return songs[(size_t) index]; }     // nur Name, Notiz, Startszene
    void startSetlist();                                             // die jetzigen Szenen werden Song 1
    void endSetlist();                                               // die Szenen des laufenden Songs bleiben
    int addSong (live::Song, int at = -1);                           // -1 = ans Ende; gibt den Platz zurück
    void copySong (int index);
    void removeSong (int index);
    void moveSong (int from, int to);
    void setSongText (int index, const juce::String& name, const juce::String& note);
    void setSongStart (int scene);                                   // Startszene des laufenden Songs
    void selectSong (int index);                                     // ruft gleich seine Startszene auf
    void stepSong (int direction);
    bool isSongReady (int index);                                    // Amps schon geladen?
    static std::vector<live::Song> songsFromPreset (const juce::File&);
    bool offerPreset (const juce::File&, juce::Component&, std::function<void()> load) override;
    std::function<void()> onSongAdded;
    int setlistVersion = 0;
    void freeze() { stopTimer(); }                                   // für unsichtbare Kopien: kein Eigenleben

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void timerCallback() override;
    void housekeeping();             // Latenz melden, gewählte Pedaltypen bereitstellen
    int ticks = 0;

    std::vector<live::Song> songs;
    int song = -1;
    std::atomic<int> songSteps { 0 };                                // vom Fußschalter
    std::atomic<int> songWanted { -1 };                              // vom Parameter „Song“
    std::atomic<bool> songParamReset { true };
    int lastSongParam = 0;                                           // Audio-Thread
    juce::RangedAudioParameter* pSong = nullptr;
    void showSongParameter();
    void syncSong();                                                 // Szenen des laufenden Songs in die Liste zurückschreiben
    void applySong();
    void preloadSongs();                                             // je Aufruf höchstens eine Datei
    std::array<juce::uint32, 2> neighbourRigs {};                    // Geräte, die ein Nachbar-Song brauchen wird
    std::array<juce::String, 4> pedalFiles() const;
    void setPedalFiles (const live::Song&);
    static void sceneToXml (juce::XmlElement& parent, const live::Scene&, int index);
    bool sceneFromXml (const juce::XmlElement&, std::array<live::Scene, live::numScenes>&) const;
    void saveSetlist (juce::XmlElement&) const;
    void loadSetlist (const juce::XmlElement&);
    juce::AudioProcessor* ensureSlotInstance (int slot, int type);
    static std::unique_ptr<juce::AudioProcessor> makeSlotProcessor (int type);
    static juce::uint64 pack (const Order&);
    static Order unpack (juce::uint64);
    static bool isValid (const Order&);
    void processItem (int item, juce::AudioBuffer<float>&, int n);

    // Ein Modul in der Kette. Echo, Hall und Freeze klingen nach dem Ausschalten aus: Dann bekommt das Modul
    // Stille, läuft aber weiter, bis nichts mehr zu hören ist – und wird danach geleert.
    struct Runner
    {
        juce::SmoothedValue<float> mix;
        bool tailing = false;                                        // Audio-Thread
        int quiet = 0, tailAge = 0;
        float tailGain = 1.0f;
        std::atomic<int> cleaning { 0 };                             // 0 = bereit, 1 = bitte leeren, 2 = wird geleert (Message-Thread)
        void prepare (double rate, bool on);
    };
    struct TailInfo { bool rings = false; double maxSeconds = 0; };  // danach wird der Rest ausgeblendet
    static TailInfo tailInfo (int item, int type);
    void renderTail (juce::AudioProcessor&, Runner&, TailInfo, juce::AudioBuffer<float>& target, int n);
    void rampTailGain (Runner&, juce::AudioBuffer<float>&, int n, bool down);
    void cleanIfNeeded (juce::AudioProcessor*, Runner&);             // Message-Thread

    // Amps und Boxen: Jede Szene darf eigene haben. Gleiche Dateien teilen sich ein Duo bzw. eine Box, alles liegt
    // fertig geladen bereit. Vor dem Umschalten spielt sich das neue Gerät unhörbar mit den letzten 90 ms ein
    // (ein NAM-Modell braucht seine Vorgeschichte), erst dann wechselt die ganze Szene auf einmal.
    static constexpr int maxRigs = 28;                               // 8 alte + 8 neue + das laufende, dazu die Nachbar-Songs
    struct Rigs
    {
        std::array<std::unique_ptr<juce::AudioProcessor>, maxRigs> inst;
        std::array<Runner, maxRigs> run;
        std::array<std::atomic<float>, maxRigs> cost {};             // gemessener Rechenanteil (1 = ganzer Kern)
        std::array<int, maxRigs> unused {};                          // Message-Thread: so lange schon nicht gebraucht
        std::atomic<int> live { 0 };
        std::atomic<juce::uint32> busy { 0 };                        // Audio-Thread: blendet gerade oder spielt sich ein
        // Audio-Thread
        juce::AudioBuffer<float> history { 2, 32768 };
        juce::int64 written = 0, readPos = 0;
        int target = -1, played = 0, speed = 1;
    };
    std::array<Rigs, 2> rigs;                                        // 0 = Duo, 1 = Box
    std::unique_ptr<kompass::Probe> probe;                           // vermisst unbekannte Amps im Hintergrund
    std::unique_ptr<juce::AudioProcessor> makeRig (int k);
    static int rigIndex (int item) { return item == duo ? 0 : item == box ? 1 : -1; }
    juce::AudioProcessor* fixedProcessor (int item) const;
    static std::array<juce::String, 2> filesOf (const juce::AudioProcessor&);
    void setFiles (juce::AudioProcessor&, const std::array<juce::String, 2>&);
    int rigFor (int k, const std::array<juce::String, 2>& files, const std::array<int, live::numScenes>& taken);
    void tidyRigs();                                                 // nicht mehr gebrauchte Modelle freigeben
    static bool usesTouch (const live::Scene&);
    void setSaving (bool);
    bool saving = false;                                             // A2-Profile mit weniger Rechenleistung
    void processRigs (int item, juce::AudioBuffer<float>&, int n);   // Audio-Thread
    bool warmUp (int k, const live::Compiled&, int n, bool allAtOnce);
    void playIn (int k, int maxSamples);
    void runRig (int k, int index, juce::AudioBuffer<float>&, int n, const float* played);
    // Die unbearbeitete Gitarre, zeitgleich mit dem, was beim Duo ankommt (für „Anschlag steuert A/B“)
    std::vector<float> guitar, guitarNow;
    juce::int64 guitarAt = 0;
    void readGuitar (int n);
    std::array<juce::String, 4> knownFiles;                          // Dateien des laufenden Geräts beim letzten Blick

    // Gleichbleibende Verzögerung: Jeder Platz hält so viel frei, wie das langsamste Modul braucht, das eine Szene dort nutzt
    struct Line
    {
        juce::AudioBuffer<float> buf { 2, 8192 };
        int pos = 0;
        void push (const juce::AudioBuffer<float>&, int n);
        void read (juce::AudioBuffer<float>& dst, int n, int delay) const;   // delay 0 = der gerade geschriebene Block
    };
    std::array<Line, numItems> lines;
    std::array<std::atomic<int>, numItems> reserveWanted {};
    std::array<int, numItems> reserve {};                            // Audio-Thread
    void updateLatency();
    int latencyOf (int item, int type) const;

    // Szenen
    std::array<live::Scene, live::numScenes> scenes;
    std::array<live::Compiled, live::numScenes> compiled;
    juce::SpinLock compiledLock;
    std::atomic<int> activeScene { -1 }, wantedScene { -1 };
    int lastSceneParam = 0;                                          // Audio-Thread
    std::atomic<bool> sceneParamReset { true };                      // nach dem Laden: Parameterwert übernehmen, ohne umzuschalten
    juce::RangedAudioParameter* pScene = nullptr;
    juce::RangedAudioParameter* pWahParam = nullptr;
    std::array<int, 128> lastCc {};
    void compileScenes();
    void setSceneOut (int songIndex, int index, float db);
    std::map<std::pair<int, int>, float> levelUndo;                                  // Ausgangspegel vor dem Angleichen
    void applyScene (int index, int n);                              // Audio-Thread
    void handleMidi (const juce::MidiBuffer&);                       // Audio-Thread
    void trigger (int action, int value);                            // Audio-Thread
    std::map<juce::String, juce::RangedAudioParameter*> sceneParameters (const std::map<juce::String, float>* wanted, std::array<int, 2> rig);
    juce::String slotKey (int slot, int type) const;
    void saveScenes (juce::XmlElement&) const;
    void loadScenes (const juce::XmlElement&);
    static juce::String orderText (const Order&);
    static bool parseOrder (const juce::String&, Order&);

    struct Fx
    {
        std::unique_ptr<juce::AudioProcessor> processor;
        Runner run;
    };
    std::array<Fx, numFixed> fixedFx;

    struct Slot
    {
        std::array<std::unique_ptr<juce::AudioProcessor>, numSlotTypes> inst;
        std::array<std::atomic<bool>, numSlotTypes> ready {};
        std::array<Runner, numSlotTypes> run;
        int activeType = -1;                 // Audio-Thread
    };
    std::array<Slot, numSlots> slots;

    std::array<std::atomic<float>*, numItems> onParams {};
    std::array<std::atomic<float>*, numSlots> typeParams {};
    std::atomic<juce::uint64> orderPacked { 0 };
    juce::uint64 activeOrder = 0;            // Audio-Thread
    juce::CriticalSection prepareLock;
    bool prepared = false;

    juce::AudioBuffer<float> dry, tailBuf;
    juce::MidiBuffer midi;
    std::atomic<float>* pOut = nullptr;
    std::atomic<float>* pWah = nullptr;
    float lastWah = -1.0f;
    juce::SmoothedValue<float> smSwap;       // kurzes Ab-/Aufblenden beim Umstecken
    juce::SmoothedValue<float> smOut;
    float vuStateL = 0, vuStateR = 0, vuCoef = 0.001f;
    double sr = 48000.0;
    int maxBlock = 512;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KanalzugAudioProcessor)
};
