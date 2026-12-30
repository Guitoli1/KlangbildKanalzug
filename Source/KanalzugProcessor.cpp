#include "KanalzugProcessor.h"
#include "KanalzugEditor.h"
#include <set>
#include "ScaledEditor.h"

#include "../Modules/Kal/PluginProcessor.h"
#include "../Modules/Drive/PluginProcessor.h"
#include "../Modules/Duo/PluginProcessor.h"
#include "../Modules/Box/PluginProcessor.h"
#include "../Modules/Opto/PluginProcessor.h"
#include "../Modules/EQ/PluginProcessor.h"
#include "../Modules/Raum/PluginProcessor.h"
#include "../Modules/Gate/PluginProcessor.h"
#include "../Modules/Wah/PluginProcessor.h"
#include "../Modules/Fuzz/PluginProcessor.h"
#include "../Modules/Sustain/PluginProcessor.h"
#include "../Modules/Chorus/PluginProcessor.h"
#include "../Modules/Vibe/PluginProcessor.h"
#include "../Modules/Leslie/PluginProcessor.h"
#include "../Modules/Phaser/PluginProcessor.h"
#include "../Modules/Analog/PluginProcessor.h"
#include "../Modules/Oktave/PluginProcessor.h"
#include "../Modules/Harmonie/PluginProcessor.h"
#include "../Modules/Akustik/PluginProcessor.h"
#include "../Modules/Schwell/PluginProcessor.h"
#include "../Modules/Pedal/PluginProcessor.h"
#include "NamLibrary.h"

const std::array<KanalzugAudioProcessor::ItemInfo, KanalzugAudioProcessor::numItems>& KanalzugAudioProcessor::itemInfos()
{
    static const std::array<ItemInfo, numItems> m = { {
        { "kal",   "KALIBRATOR", true  },
        { "drive", "DRIVE",      false },
        { "duo",   "DUO",        true  },
        { "box",   "BOX",        true  },
        { "opto",  "OPTO",       false },
        { "eq",    "EQ",         false },
        { "raum",  "RAUM",       true  },
        { "gate",  "GATE",       false },
        { "s1",    "PEDAL 1",    false },
        { "s2",    "PEDAL 2",    false },
        { "s3",    "PEDAL 3",    false },
        { "s4",    "PEDAL 4",    false },
    } };
    return m;
}

const std::array<const char*, KanalzugAudioProcessor::numSlotTypes>& KanalzugAudioProcessor::slotTypeTitles()
{
    static const std::array<const char*, numSlotTypes> t = { "WAH", "FUZZ", "SUSTAIN", "CHORUS", "VIBE", "LESLIE", "PHASER", "ANALOG", "OKTAVE",
                                                                 "HARMONIE", "AKUSTIK", "SCHWELL", "NAM PEDAL" };
    return t;
}

KanalzugAudioProcessor::Order KanalzugAudioProcessor::defaultOrder()
{
    // Kalibrator → Gate → Pedal 1 (Wah) → Pedal 2 (Sustain) → Drive → Duo → Box → Opto → EQ → Pedal 3 (Chorus) → Pedal 4 (Vibe) → Raum
    return { kal, gate, 8, 9, drive, duo, box, opto, eq, 10, 11, raum };
}

std::unique_ptr<juce::AudioProcessor> KanalzugAudioProcessor::makeSlotProcessor (int type)
{
    switch (type)
    {
        case 0:  return std::make_unique<WahAudioProcessor>();
        case 1:  return std::make_unique<FuzzAudioProcessor>();
        case 2:  return std::make_unique<SustainAudioProcessor>();
        case 3:  return std::make_unique<ChorusAudioProcessor>();
        case 4:  return std::make_unique<VibeAudioProcessor>();
        case 5:  return std::make_unique<LeslieAudioProcessor>();
        case 6:  return std::make_unique<PhaserAudioProcessor>();
        case 7:  return std::make_unique<AnalogAudioProcessor>();
        case 8:  return std::make_unique<OktaveAudioProcessor>();
        case 9:  return std::make_unique<HarmonieAudioProcessor>();
        case 10: return std::make_unique<AkustikAudioProcessor>();
        case 11: return std::make_unique<SchwellAudioProcessor>();
        default: return std::make_unique<PedalAudioProcessor>();
    }
}

juce::uint64 KanalzugAudioProcessor::pack (const Order& o)
{
    juce::uint64 v = 0;
    for (int i = 0; i < numItems; ++i)
        v |= (juce::uint64) (o[(size_t) i] & 15) << (4 * i);
    return v;
}

KanalzugAudioProcessor::Order KanalzugAudioProcessor::unpack (juce::uint64 v)
{
    Order o {};
    for (int i = 0; i < numItems; ++i)
        o[(size_t) i] = (int) ((v >> (4 * i)) & 15);
    return o;
}

bool KanalzugAudioProcessor::isValid (const Order& o)
{
    std::array<bool, numItems> seen {};
    for (int v : o)
    {
        if (! juce::isPositiveAndBelow (v, numItems) || seen[(size_t) v]) return false;
        seen[(size_t) v] = true;
    }
    return o[0] == kal;
}

juce::AudioProcessorValueTreeState::ParameterLayout KanalzugAudioProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    for (int i = 0; i < numItems; ++i)
    {
        const auto& mi = itemInfos()[(size_t) i];
        const juce::String title = juce::String (mi.title).substring (0, 1) + juce::String (mi.title).substring (1).toLowerCase();
        l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { onParamID (i), 1 }, title + " an", mi.defaultOn));
    }
    juce::StringArray types;
    for (auto* t : slotTypeTitles())
        types.add ((juce::String (t).substring (0, 1) + juce::String (t).substring (1).toLowerCase()).replace ("Nam p", "NAM-P"));
    const int defTypes[numSlots] = { 0, 2, 3, 4 };
    for (int s = 0; s < numSlots; ++s)
        l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { typeParamID (numFixed + s), 1 },
                                                             "Pedal " + juce::String (s + 1) + " Typ", types, defTypes[s]));
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "wahpedal", 1 }, "Wah-Pedal",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + " %"; })));
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "out", 1 }, "Ausgang",
        juce::NormalisableRange<float> (-24.0f, 12.0f, 0.01f), 0.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return (v > 0.0f ? "+" : "") + juce::String (v, 1) + " dB"; })));
    juce::StringArray sceneNames { juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x93")) };
    for (int i = 1; i <= live::numScenes; ++i) sceneNames.add ("Szene " + juce::String (i));
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "scene", 1 }, "Szene", sceneNames, 0));
    l.add (std::make_unique<juce::AudioParameterInt> (juce::ParameterID { "song", 1 }, "Song", 0, maxSongs, 0,
        juce::AudioParameterIntAttributes().withStringFromValueFunction ([] (int v, int) { return v == 0 ? juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x93")) : "Song " + juce::String (v); })));
    return l;
}

KanalzugAudioProcessor::KanalzugAudioProcessor()
    : AudioProcessor (BusesProperties().withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "KlangbildKanalzug", createLayout())
{
    fixedFx[kal].processor   = std::make_unique<KalibratorAudioProcessor>();
    fixedFx[drive].processor = std::make_unique<DriveAudioProcessor>();
    probe = std::make_unique<kompass::Probe>();
    rigs[0].inst[0] = makeRig (0);
    rigs[1].inst[0] = makeRig (1);
    fixedFx[opto].processor  = std::make_unique<OptoAudioProcessor>();
    fixedFx[eq].processor    = std::make_unique<KlangbildAudioProcessor>();
    fixedFx[raum].processor  = std::make_unique<RaumAudioProcessor>();
    fixedFx[gate].processor  = std::make_unique<GateAudioProcessor>();
    for (int i = 0; i < numFixed; ++i)
        fixedProcessor (i)->setPlayConfigDetails (2, 2, sr, maxBlock);

    for (int i = 0; i < numItems; ++i)
        onParams[(size_t) i] = apvts.getRawParameterValue (onParamID (i));
    for (int s = 0; s < numSlots; ++s)
    {
        typeParams[(size_t) s] = apvts.getRawParameterValue (typeParamID (numFixed + s));
        ensureSlotInstance (s, slotType (numFixed + s));
    }
    pOut = apvts.getRawParameterValue ("out");
    pWah = apvts.getRawParameterValue ("wahpedal");
    pScene = apvts.getParameter ("scene");
    pWahParam = apvts.getParameter ("wahpedal");
    pSong = apvts.getParameter ("song");
    for (int i = 0; i < live::numScenes; ++i) bindings[(size_t) i].store (live::Binding::pack (live::Binding::program, i));
    bindings[live::wahPedal].store (live::Binding::pack (live::Binding::controller, 11));
    lastCc.fill (0);
    setOrder (defaultOrder());
    activeOrder = orderPacked.load();
    leveler.onDone = [this] (const std::vector<live::Measured>& m)
    {
        syncSong();
        std::vector<float> boost;
        int reference = -1;
        auto sceneOf = [this] (const live::Measured& x) -> live::Scene*
        {
            if (x.song >= 0 && x.song != song) return x.song < (int) songs.size() ? &songs[(size_t) x.song].scenes[(size_t) x.scene] : nullptr;
            return &scenes[(size_t) x.scene];
        };
        for (auto& x : m)
        {
            const auto* s = sceneOf (x);
            boost.push_back (s != nullptr ? s->boost : 0.0f);
            if (x.scene == activeScene.load() && (x.song < 0 || x.song == song)) reference = (int) boost.size() - 1;
        }
        const auto plan = live::planLevels (m, boost, reference, -24.0, 12.0);
        levelUndo.clear();
        levelReport = { levelReport.version + 1, 0, 0, 0, plan.lowered, -1, -1 };
        std::set<int> done;
        double worst = 1.0;
        for (size_t i = 0; i < m.size(); ++i)
        {
            auto* s = sceneOf (m[i]);
            if (! m[i].ok || s == nullptr || ! s->used) continue;
            const auto it = s->values.find ("main/out");
            if (it == s->values.end()) continue;
            levelUndo[{ m[i].song, m[i].scene }] = it->second;
            ++levelReport.scenes; done.insert (m[i].song);
            if (const double d = plan.out[i] - it->second; std::abs (d) > std::abs (levelReport.biggest)) levelReport.biggest = d;
            if (plan.missing[i] > worst) { worst = plan.missing[i]; levelReport.tooQuiet = m[i].scene; levelReport.tooQuietSong = m[i].song; }
            setSceneOut (m[i].song, m[i].scene, plan.out[i]);
        }
        levelReport.songs = (int) done.size();
        compileScenes();
    };
    startTimerHz (20);
}

KanalzugAudioProcessor::~KanalzugAudioProcessor()
{
    stopTimer();
}

juce::String KanalzugAudioProcessor::itemTitle (int item) const
{
    if (isSlot (item))
        return slotTypeTitles()[(size_t) juce::jlimit (0, numSlotTypes - 1, slotType (item))];
    return itemInfos()[(size_t) item].title;
}

juce::AudioProcessor* KanalzugAudioProcessor::ensureSlotInstance (int slot, int type)
{
    type = juce::jlimit (0, numSlotTypes - 1, type);
    auto& s = slots[(size_t) slot];
    if (s.inst[(size_t) type] == nullptr)
    {
        const juce::ScopedLock sl (prepareLock);
        auto p = makeSlotProcessor (type);
        p->setPlayConfigDetails (2, 2, sr, maxBlock);
        if (prepared)
            p->prepareToPlay (sr, maxBlock);
        s.run[(size_t) type].prepare (sr, false);
        s.inst[(size_t) type] = std::move (p);
        s.ready[(size_t) type].store (true, std::memory_order_release);
    }
    return s.inst[(size_t) type].get();
}

juce::AudioProcessor* KanalzugAudioProcessor::getItemProcessor (int item)
{
    if (isSlot (item))
        return ensureSlotInstance (item - numFixed, slotType (item));
    return fixedProcessor (item);
}

// Hinter Duo und Box steckt das Gerät der laufenden Szene
juce::AudioProcessor* KanalzugAudioProcessor::fixedProcessor (int item) const
{
    if (const int k = rigIndex (item); k >= 0)
        return rigs[(size_t) k].inst[(size_t) rigs[(size_t) k].live.load()].get();
    return fixedFx[(size_t) item].processor.get();
}

float KanalzugAudioProcessor::itemReduction (int item)
{
    auto* p = getItemProcessor (item);
    if (auto* o = dynamic_cast<OptoAudioProcessor*> (p))    return std::abs (o->grDb.load());
    if (auto* g = dynamic_cast<GateAudioProcessor*> (p))    return std::abs (g->reductionDb.load());
    if (auto* s = dynamic_cast<SustainAudioProcessor*> (p)) return std::abs (s->grDb.load());
    return -1.0f;
}

void KanalzugAudioProcessor::setOrder (const Order& o)
{
    if (! isValid (o))
        return;
    orderPacked.store (pack (o));
    apvts.state.setProperty ("order", orderText (o), nullptr);
}

bool KanalzugAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo()
        && (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo());
}

void KanalzugAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const juce::ScopedLock sl (prepareLock);
    sr = sampleRate;
    maxBlock = juce::jmax (32, samplesPerBlock);
    dry.setSize (2, maxBlock);
    tailBuf.setSize (2, maxBlock);
    for (int k = 0; k < 2; ++k)
    {
        auto& r = rigs[(size_t) k];
        for (int i = 0; i < maxRigs; ++i)
        {
            r.run[(size_t) i].prepare (sr, i == r.live.load() && isItemOn (k == 0 ? duo : box));
            if (r.inst[(size_t) i] == nullptr) continue;
            r.inst[(size_t) i]->setPlayConfigDetails (2, 2, sr, maxBlock);
            r.inst[(size_t) i]->prepareToPlay (sr, maxBlock);
        }
        r.history.setSize (3, juce::nextPowerOfTwo (2 * maxBlock + (int) (0.2 * sr)));
        r.history.clear();
        r.written = r.readPos = 0; r.target = -1; r.busy.store (0);
    }
    for (int i = 0; i < numFixed; ++i)
    {
        auto& f = fixedFx[(size_t) i];
        if (f.processor == nullptr) continue;
        f.processor->setPlayConfigDetails (2, 2, sr, maxBlock);
        f.processor->prepareToPlay (sr, maxBlock);
        f.run.prepare (sr, isItemOn (i));
    }
    for (int s = 0; s < numSlots; ++s)
    {
        auto& sl2 = slots[(size_t) s];
        for (auto& p : sl2.inst)
            if (p != nullptr)
            {
                p->setPlayConfigDetails (2, 2, sr, maxBlock);
                p->prepareToPlay (sr, maxBlock);
            }
        sl2.activeType = slotType (numFixed + s);
        for (int t = 0; t < numSlotTypes; ++t)
            sl2.run[(size_t) t].prepare (sr, t == sl2.activeType && isItemOn (numFixed + s));
    }
    prepared = true;
    activeOrder = orderPacked.load();
    smSwap.reset (sr, 0.008);
    smSwap.setCurrentAndTargetValue (1.0f);
    smOut.reset (sr, 0.03);
    smOut.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (pOut->load()));
    vuCoef = (float) (1.0 - std::exp (-1.0 / (0.01 * sr)));
    vuStateL = vuStateR = 0;
    guitar.assign ((size_t) juce::nextPowerOfTwo (maxBlock + (int) (0.5 * sr)), 0.0f); guitarNow.assign ((size_t) maxBlock, 0.0f); guitarAt = 0;
    tunerTap.prepare (sr);
    recorder.prepare (sr);
    lastWah = pWah->load();
    sceneParamReset.store (true); songParamReset.store (true);
    for (auto& l : lines) { l.buf.setSize (2, juce::nextPowerOfTwo (maxBlock + (int) (0.1 * sr))); l.buf.clear(); l.pos = 0; }
    housekeeping();
    for (int i = 0; i < numItems; ++i) reserve[(size_t) i] = reserveWanted[(size_t) i].load();
}

void KanalzugAudioProcessor::releaseResources()
{
    for (auto& f : fixedFx)
        if (f.processor != nullptr) f.processor->releaseResources();
    for (auto& r : rigs)
        for (auto& p : r.inst)
            if (p != nullptr) p->releaseResources();
    for (auto& s : slots)
        for (auto& p : s.inst)
            if (p != nullptr)
                p->releaseResources();
}

void KanalzugAudioProcessor::timerCallback()
{
    if (const int d = songSteps.exchange (0); d != 0) stepSong (d);
    if (const int w = songWanted.exchange (-1); w >= 0 && w != song) selectSong (w);
    if (++ticks % 5 != 0) return;                                    // der Rest viermal je Sekunde
    housekeeping();
    preloadSongs();
}

void KanalzugAudioProcessor::housekeeping()
{
    for (int s = 0; s < numSlots; ++s)
        ensureSlotInstance (s, slotType (numFixed + s));
    // Hat eine Szene im Audio-Thread die Reihenfolge geändert, den gespeicherten Zustand nachziehen
    if (const auto now = orderText (getOrder()); apvts.state.getProperty ("order").toString() != now)
        apvts.state.setProperty ("order", now, nullptr);

    const juce::ScopedLock sl (prepareLock);
    // Ausgeklungene Module leeren, damit beim nächsten Einschalten kein alter Rest zu hören ist
    {
        cleanIfNeeded (fixedFx[raum].processor.get(), fixedFx[raum].run);
        for (int i = 0; i < maxRigs; ++i)
            cleanIfNeeded (rigs[1].inst[(size_t) i].get(), rigs[1].run[(size_t) i]);
        for (auto& s : slots)
            for (int t = 0; t < numSlotTypes; ++t)
                cleanIfNeeded (s.inst[(size_t) t].get(), s.run[(size_t) t]);
    }
    noteLoadedFiles();
    tidyRigs();
    updateLatency();
}

void KanalzugAudioProcessor::noteLoadedFiles()
{
    // Anderer Amp im laufenden Gerät geladen: Szenen, die ihn mitbenutzt haben, behalten ihren bisherigen
    const auto fd = filesOf (*fixedProcessor (duo)), fb = filesOf (*fixedProcessor (box));
    if (const std::array<juce::String, 4> now { fd[0], fd[1], fb[0], fb[1] }; now != knownFiles)
    {
        knownFiles = now;
        compileScenes();
    }
}

int KanalzugAudioProcessor::latencyOf (int item, int type) const
{
    const auto* p = isSlot (item) ? slots[(size_t) (item - numFixed)].inst[(size_t) juce::jlimit (0, numSlotTypes - 1, type)].get()
                                  : fixedProcessor (item);
    return p != nullptr ? p->getLatencySamples() : 0;
}

void KanalzugAudioProcessor::updateLatency()
{
    // Auf der Bühne (eigenes Programm) zählt die kürzeste Verzögerung – ausgleichen muss sie dort niemand
    const bool constant = wrapperType != wrapperType_Standalone;
    int total = 0;
    for (int item = 0; item < numItems; ++item)
    {
        const int now = latencyOf (item, slotType (item));
        // sehr kleine Werte (Drive, Fuzz: 0,1 ms) immer freihalten, dann ändert ein Schalter nie die Gesamtzeit
        int need = isItemOn (item) || (constant && now <= 16) ? now : 0;
        if (constant)
            for (int i = 0; i < live::numScenes; ++i)
            {
                const auto& s = scenes[(size_t) i];
                if (! s.used) continue;
                const auto on = s.values.find ("main/" + onParamID (item));
                if (on == s.values.end() || on->second < 0.5f) continue;
                const auto ty = isSlot (item) ? s.values.find ("main/" + typeParamID (item)) : s.values.end();
                if (const int k = rigIndex (item); k >= 0)
                {
                    if (const auto* p = rigs[(size_t) k].inst[(size_t) compiled[(size_t) i].rig[(size_t) k]].get()) need = juce::jmax (need, p->getLatencySamples());
                }
                else
                    need = juce::jmax (need, latencyOf (item, ty != s.values.end() ? juce::roundToInt (ty->second) : 0));
            }
        // Pedale der anderen Songs mitzählen, dann ändert ein Songwechsel in Logic nicht die Gesamtzeit
        if (constant && isSlot (item))
            for (int q = 0; q < (int) songs.size(); ++q)
                for (auto& c : songs[(size_t) q].scenes)
                {
                    if (q == song || ! c.used) continue;
                    const auto on = c.values.find ("main/" + onParamID (item)), ty = c.values.find ("main/" + typeParamID (item));
                    if (on != c.values.end() && on->second > 0.5f && ty != c.values.end()) need = juce::jmax (need, latencyOf (item, juce::roundToInt (ty->second)));
                }
        total += need;
        reserveWanted[(size_t) item].store (constant ? juce::jmin (need, (int) (0.09 * sr)) : 0);
    }
    if (total != getLatencySamples())
        setLatencySamples (total);

    // Beide Amps eines Duos wach halten, wenn eine seiner Szenen sie braucht – sonst darf der unhörbare schlafen
    for (int r = 0; r < maxRigs; ++r)
    {
        auto* d = dynamic_cast<DuoAudioProcessor*> (rigs[0].inst[(size_t) r].get());
        if (d == nullptr) continue;
        bool a = false, b = false;
        for (int i = 0; i < live::numScenes; ++i)
        {
            const auto& s = scenes[(size_t) i];
            if (! s.used || compiled[(size_t) i].rig[0] != r) continue;
            const auto on = s.values.find ("main/on_duo"), bl = s.values.find ("duo/blend");
            if (on == s.values.end() || on->second < 0.5f || bl == s.values.end()) continue;
            const bool both = usesTouch (s);
            a = a || both || bl->second < 99.95f; b = b || both || bl->second > 0.05f;
        }
        d->keepAwake[0].store (a); d->keepAwake[1].store (b);
    }
}

//==============================================================================
// Amps und Boxen je Szene
std::array<juce::String, 2> KanalzugAudioProcessor::filesOf (const juce::AudioProcessor& p)
{
    const auto* t = dynamic_cast<const DuoAudioProcessor*> (&p) != nullptr ? &dynamic_cast<const DuoAudioProcessor&> (p).apvts.state
                                                                          : &dynamic_cast<const BoxAudioProcessor&> (p).apvts.state;
    return { t->getProperty ("pathA").toString(), t->getProperty ("pathB").toString() };
}

void KanalzugAudioProcessor::setFiles (juce::AudioProcessor& p, const std::array<juce::String, 2>& files)
{
    // über den gespeicherten Zustand: So werden auch fehlende Dateien gemeldet und ihr Pfad gemerkt
    auto load = [&files] (auto& q)
    {
        auto tree = q.apvts.copyState();
        tree.setProperty ("pathA", files[0], nullptr); tree.setProperty ("pathB", files[1], nullptr);
        juce::MemoryBlock mb;
        if (auto xml = tree.createXml()) juce::AudioProcessor::copyXmlToBinary (*xml, mb);
        q.setStateInformation (mb.getData(), (int) mb.getSize());
    };
    if (auto* d = dynamic_cast<DuoAudioProcessor*> (&p)) load (*d);
    if (auto* b = dynamic_cast<BoxAudioProcessor*> (&p)) load (*b);
}

// Ein Gerät mit genau diesen Dateien – vorhanden oder frisch geladen (Message-Thread)
int KanalzugAudioProcessor::rigFor (int k, const std::array<juce::String, 2>& files, const std::array<int, live::numScenes>& taken)
{
    auto& r = rigs[(size_t) k];
    const int now = r.live.load();
    if (filesOf (*r.inst[(size_t) now]) == files) return now;
    for (int i = 0; i < maxRigs; ++i)
        if (r.inst[(size_t) i] != nullptr && filesOf (*r.inst[(size_t) i]) == files) return i;

    // Frei ist, was weder läuft noch von einer Szene (alte wie neue Zuordnung) gebraucht wird
    juce::uint32 inUse = 1u << now;
    for (int t : taken) if (t >= 0) inUse |= 1u << t;
    {
        const juce::SpinLock::ScopedLockType sl (compiledLock);
        for (auto& c : compiled) if (c.used) inUse |= 1u << c.rig[(size_t) k];
        inUse |= r.busy.load();
    }
    int free = -1;
    const auto soon = neighbourRigs[(size_t) k];                     // für den nächsten Song vorgeladen: nur im Notfall hergeben
    for (int i = 0; i < maxRigs && free < 0; ++i) if (r.inst[(size_t) i] != nullptr && ((inUse | soon) & (1u << i)) == 0) free = i;
    for (int i = 0; i < maxRigs && free < 0; ++i) if (r.inst[(size_t) i] == nullptr) free = i;
    for (int i = 0; i < maxRigs && free < 0; ++i) if ((inUse & (1u << i)) == 0) free = i;
    if (free < 0) return now;

    const juce::ScopedLock sl (prepareLock);
    auto& p = r.inst[(size_t) free];
    if (p == nullptr)
    {
        p = makeRig (k);
        p->setPlayConfigDetails (2, 2, sr, maxBlock);
    }
    setFiles (*p, files);
    p->prepareToPlay (sr, maxBlock);
    r.run[(size_t) free].prepare (sr, false);
    r.unused[(size_t) free] = 0;

    // Rechenbedarf messen: Danach richtet sich, wie schnell sich das Gerät vor dem Umschalten einspielen darf
    juce::AudioBuffer<float> b (2, maxBlock);
    juce::MidiBuffer none;
    juce::Random rnd (1);
    const int blocks = juce::jmax (4, (int) (0.05 * sr) / maxBlock);
    const auto t0 = juce::Time::getHighResolutionTicks();
    for (int q = 0; q < blocks; ++q)
    {
        for (int i = 0; i < maxBlock; ++i) { const float v = 0.05f * (rnd.nextFloat() - 0.5f); b.setSample (0, i, v); b.setSample (1, i, v); }
        p->processBlock (b, none);
    }
    r.cost[(size_t) free].store ((float) (juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0) * sr / (blocks * maxBlock)));
    p->prepareToPlay (sr, maxBlock);
    return free;
}

std::unique_ptr<juce::AudioProcessor> KanalzugAudioProcessor::makeRig (int k)
{
    if (k == 0)
    {
        auto d = std::make_unique<DuoAudioProcessor>();
        d->setSaving (saving);
        d->onSaving = [this] (bool on) { setSaving (on); };
        return d;
    }
    auto b = std::make_unique<BoxAudioProcessor>();
    b->ampFile = [this] { return ampInUse(); };
    b->measureAmp = [this] (const juce::File& f) { probe->start (f); };
    return b;
}

int KanalzugAudioProcessor::audibleSlot (int item)
{
    const auto files = filesOf (*fixedProcessor (item));
    if (files[0].isEmpty() != files[1].isEmpty()) return files[0].isEmpty() ? 1 : 0;
    float blend = 0;
    if (auto* d = dynamic_cast<DuoAudioProcessor*> (fixedProcessor (item)); d != nullptr && d->isTouchOn()) return 1;      // der Amp für feste Anschläge
    if (auto* d = dynamic_cast<DuoAudioProcessor*> (fixedProcessor (item))) blend = d->apvts.getRawParameterValue ("blend")->load();
    if (auto* b = dynamic_cast<BoxAudioProcessor*> (fixedProcessor (item))) blend = b->apvts.getRawParameterValue ("blend")->load();
    return blend > 50.05f ? 1 : 0;
}

// Sparen gilt für alle Amps, auch die der anderen Szenen
void KanalzugAudioProcessor::setSaving (bool on)
{
    saving = on;
    for (auto& p : rigs[0].inst)
        if (auto* d = dynamic_cast<DuoAudioProcessor*> (p.get())) d->setSaving (on);
}

juce::File KanalzugAudioProcessor::loadedFile (int item, int slot)
{
    const auto f = filesOf (*fixedProcessor (item))[(size_t) slot];
    return f.isNotEmpty() ? juce::File (f) : juce::File();
}

void KanalzugAudioProcessor::measureAmp (const juce::File& f) { probe->start (f); }

juce::File KanalzugAudioProcessor::ampInUse()
{
    if (! isItemOn (duo)) return {};
    return loadedFile (duo, audibleSlot (duo));
}

void KanalzugAudioProcessor::tidyRigs()
{
    for (int k = 0; k < 2; ++k)
    {
        auto& r = rigs[(size_t) k];
        juce::uint32 inUse = 0;
        {
            const juce::SpinLock::ScopedLockType sl (compiledLock);
            for (auto& c : compiled) if (c.used) inUse |= 1u << c.rig[(size_t) k];
            inUse |= r.busy.load() | (1u << r.live.load()) | neighbourRigs[(size_t) k];
        }
        for (int i = 0; i < maxRigs; ++i)
        {
            if (r.inst[(size_t) i] == nullptr || (inUse & (1u << i)) != 0) { r.unused[(size_t) i] = 0; continue; }
            // Nur die Modelle freigeben; das Gerät selbst bleibt, vielleicht zeigt es noch ein Fenster
            if (++r.unused[(size_t) i] == 12) setFiles (*r.inst[(size_t) i], {});
        }
    }
}

void KanalzugAudioProcessor::rigToAllScenes (int index)
{
    const auto src = scenes[(size_t) index];
    if (! src.used) return;
    for (auto& s : scenes)
        if (s.used) { s.files = src.files; s.hasFiles = true; }
    compileScenes();
}

// Anschlag steuert A/B: Beide Amps gehören zur Szene, egal wo der Mischregler steht
bool KanalzugAudioProcessor::usesTouch (const live::Scene& s)
{
    const auto t = s.values.find ("duo/touch");
    return t != s.values.end() && t->second > 0.5f;
}

juce::String KanalzugAudioProcessor::sceneAmps (int index) const
{
    const auto& s = scenes[(size_t) index];
    const auto on = s.values.find ("main/on_duo"), bl = s.values.find ("duo/blend");
    if (! s.used || on == s.values.end() || on->second < 0.5f || bl == s.values.end()) return {};
    juce::StringArray a;
    auto name = [] (const juce::String& path) { return path.replaceCharacter ('\\', '/').fromLastOccurrenceOf ("/", false, false).upToLastOccurrenceOf (".", false, false); };
    const bool both = usesTouch (s);                                 // leise / fest
    if (s.files[0].isNotEmpty() && (both || bl->second < 99.95f)) a.add (name (s.files[0]));
    if (s.files[1].isNotEmpty() && (both || bl->second > 0.05f))  a.addIfNotAlreadyThere (name (s.files[1]));
    return a.joinIntoString (both ? " / " : " + ");
}

// Ein Gerät rechnen und dabei seinen Bedarf mitmessen
void KanalzugAudioProcessor::readGuitar (int n)
{
    int late = 0;                                                    // Laufzeit der Module vor dem Duo
    for (int item : unpack (activeOrder))
    {
        if (item == duo) break;
        if (const int hold = reserve[(size_t) item]; hold > 0) late += hold;
        else if (isItemOn (item) && ! isSlot (item)) late += fixedProcessor (item)->getLatencySamples();
        else if (isItemOn (item))
        {
            const auto& s = slots[(size_t) (item - numFixed)];
            const auto t = (size_t) slotType (item);
            if (s.ready[t].load (std::memory_order_acquire)) late += s.inst[t]->getLatencySamples();
        }
    }
    const auto size = (juce::int64) guitar.size();
    late = juce::jmin (late, (int) size - n);
    if ((int) guitarNow.size() < n) guitarNow.resize ((size_t) n);
    for (int i = 0; i < n; ++i) guitarNow[(size_t) i] = guitar[(size_t) ((guitarAt - n - late + i + 2 * size) % size)];
}

void KanalzugAudioProcessor::runRig (int k, int index, juce::AudioBuffer<float>& b, int n, const float* played)
{
    auto& r = rigs[(size_t) k];
    auto& p = *r.inst[(size_t) index];
    p.setPlayHead (getPlayHead());
    midi.clear();
    if (k == 0) static_cast<DuoAudioProcessor&> (p).setTouchInput (played, n);
    const auto t0 = juce::Time::getHighResolutionTicks();
    p.processBlock (b, midi);
    const auto c = (float) (juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0) * sr / juce::jmax (1, n));
    auto& avg = r.cost[(size_t) index];
    const float old = avg.load (std::memory_order_relaxed);
    avg.store (old <= 0.0f ? c : old + 0.05f * (juce::jmin (c, old * 4.0f) - old), std::memory_order_relaxed);
}

// Das wartende Gerät mit dem zuletzt gespielten Signal füttern, bis es auf dem Laufenden ist
void KanalzugAudioProcessor::playIn (int k, int maxSamples)
{
    auto& r = rigs[(size_t) k];
    const int size = r.history.getNumSamples(), chunk = juce::jmin (maxBlock, tailBuf.getNumSamples());
    const auto end = r.written - juce::jmax (0, reserve[(size_t) (k == 0 ? duo : box)] - r.inst[(size_t) r.target]->getLatencySamples());
    while (maxSamples > 0 && r.readPos < end)
    {
        const int from = (int) (((r.readPos % size) + size) % size);
        const int m = (int) juce::jmin ((juce::int64) juce::jmin (chunk, maxSamples, size - from), end - r.readPos);
        juce::AudioBuffer<float> t (tailBuf.getArrayOfWritePointers(), 2, m);
        for (int ch = 0; ch < 2; ++ch) t.copyFrom (ch, 0, r.history, ch, from, m);
        runRig (k, r.target, t, m, r.history.getReadPointer (2, from));
        r.readPos += m; r.played += m; maxSamples -= m;
    }
}

// true = das Gerät dieser Szene ist bereit (Audio-Thread, compiledLock gehalten)
bool KanalzugAudioProcessor::warmUp (int k, const live::Compiled& c, int n, bool allAtOnce)
{
    auto& r = rigs[(size_t) k];
    const int t = c.rig[(size_t) k];
    auto& run = r.run[(size_t) t];
    r.busy.fetch_or (1u << t);
    if (! c.rigOn[(size_t) k] || run.mix.isSmoothing() || run.mix.getCurrentValue() > 0.0f) { r.target = -1; return true; }
    if (run.cleaning.load() != 0)
    {
        int expected = 1;
        if (! run.cleaning.compare_exchange_strong (expected, 0) && expected == 2) return false;    // wird gerade geleert
    }

    const int need = (int) (0.09 * sr);
    const auto end = r.written - juce::jmax (0, reserve[(size_t) (k == 0 ? duo : box)] - r.inst[(size_t) t]->getLatencySamples());
    if (r.target != t)
    {
        for (auto& [p, v] : c.rigValues[(size_t) k])
            if (std::abs (p->getValue() - v) > 1.0e-6f) p->setValueNotifyingHost (v);
        r.target = t; r.played = 0;
        // Höchstens gut ein Drittel des Kerns fürs Einspielen: schnelle Rechner sind in rund 15 ms fertig, langsame in 90 ms
        r.speed = allAtOnce ? 1000 : juce::jlimit (1, 8, (int) (0.35f / juce::jmax (0.01f, r.cost[(size_t) t].load())));
        r.readPos = end - (juce::int64) need * (r.speed - 1) / r.speed;
    }
    if (allAtOnce) { r.readPos = juce::jmin (r.readPos, end - need); playIn (k, 2 * need); r.played = need; }
    juce::ignoreUnused (n);
    return r.played >= need && r.readPos >= end;
}

void KanalzugAudioProcessor::processRigs (int item, juce::AudioBuffer<float>& stereo, int n)
{
    const int k = rigIndex (item), hold = reserve[(size_t) item];
    auto& r = rigs[(size_t) k];
    auto& line = lines[(size_t) item];
    if (hold > 0) line.push (stereo, n);

    // Mitschreiben, womit sich das nächste Gerät einspielt
    if (k == 0) readGuitar (n);
    const int size = r.history.getNumSamples();
    for (int done = 0; done < n;)
    {
        const int at = (int) (r.written % size), m = juce::jmin (n - done, size - at);
        for (int ch = 0; ch < 2; ++ch) r.history.copyFrom (ch, at, stereo, ch, done, m);
        if (k == 0) r.history.copyFrom (2, at, guitarNow.data() + done, m);
        r.written += m; done += m;
    }

    const int now = r.live.load();
    bool on = isItemOn (item);
    if (auto& c = r.run[(size_t) now].cleaning; on && c.load() != 0)
    {
        int expected = 1;
        if (! c.compare_exchange_strong (expected, 0) && expected == 2) on = false;
    }
    int active = 0, only = -1;
    bool moving = false;
    for (int i = 0; i < maxRigs; ++i)
    {
        auto& m = r.run[(size_t) i].mix;
        m.setTargetValue (i == now && on ? 1.0f : 0.0f);
        if (m.isSmoothing() || m.getCurrentValue() > 0.0f) { ++active; only = i; moving = moving || m.isSmoothing(); }
    }

    auto extra = [&] (int i) { return juce::jmax (0, hold - r.inst[(size_t) i]->getLatencySamples()); };
    if (active == 0)
    {
        if (hold > 0) line.read (stereo, n, hold);
    }
    else if (active == 1 && ! moving)
    {
        if (extra (only) > 0) line.read (stereo, n, extra (only));
        runRig (k, only, stereo, n, guitarNow.data());
    }
    else
    {
        // Überblenden: unbearbeitet + Summe der Geräte, deren Anteile zusammen höchstens 1 ergeben
        if (hold > 0) line.read (dry, n, hold);
        else for (int ch = 0; ch < 2; ++ch) dry.copyFrom (ch, 0, stereo, ch, 0, n);
        for (int ch = 0; ch < 2; ++ch) stereo.copyFrom (ch, 0, dry, ch, 0, n);
        for (int i = 0; i < maxRigs; ++i)
        {
            auto& run = r.run[(size_t) i];
            if (! run.mix.isSmoothing() && run.mix.getCurrentValue() <= 0.0f) continue;
            juce::AudioBuffer<float> t (tailBuf.getArrayOfWritePointers(), 2, n);
            if (hold > 0) line.read (t, n, extra (i));
            else for (int ch = 0; ch < 2; ++ch) t.copyFrom (ch, 0, dry, ch, 0, n);
            runRig (k, i, t, n, guitarNow.data());
            for (int j = 0; j < n; ++j)
            {
                const float g = run.mix.getNextValue();
                for (int ch = 0; ch < 2; ++ch) stereo.getWritePointer (ch)[j] += g * (t.getSample (ch, j) - dry.getSample (ch, j));
            }
            if (k == 1 && ! run.mix.isSmoothing() && run.mix.getCurrentValue() <= 0.0f) run.cleaning.store (1);
        }
    }

    juce::uint32 busy = r.target >= 0 ? 1u << r.target : 0u;
    for (int i = 0; i < maxRigs; ++i)
        if (auto& m = r.run[(size_t) i].mix; m.isSmoothing() || m.getCurrentValue() > 0.0f) busy |= 1u << i;
    r.busy.store (busy);
}

//==============================================================================
void KanalzugAudioProcessor::Runner::prepare (double rate, bool on)
{
    mix.reset (rate, 0.02);
    mix.setCurrentAndTargetValue (on ? 1.0f : 0.0f);
    tailing = false; quiet = tailAge = 0; tailGain = 1.0f;
    cleaning.store (0);
}

KanalzugAudioProcessor::TailInfo KanalzugAudioProcessor::tailInfo (int item, int type)
{
    if (item == raum || (isSlot (item) && type == 7)) return { true, 10.0 };    // Raum, Analog-Delay (auch wenn es sich aufschaukelt)
    if (isSlot (item) && type == 11)                  return { true, 0.0 };     // Schwell: gehaltene Fläche gleich ausblenden
    return {};
}

void KanalzugAudioProcessor::Line::push (const juce::AudioBuffer<float>& src, int n)
{
    const int size = buf.getNumSamples(), first = juce::jmin (n, size - pos);
    for (int ch = 0; ch < 2; ++ch)
    {
        buf.copyFrom (ch, pos, src, ch, 0, first);
        if (first < n) buf.copyFrom (ch, 0, src, ch, first, n - first);
    }
    pos = (pos + n) % size;
}

void KanalzugAudioProcessor::Line::read (juce::AudioBuffer<float>& dst, int n, int delay) const
{
    const int size = buf.getNumSamples(), from = (pos - n - delay + 2 * size) % size, first = juce::jmin (n, size - from);
    for (int ch = 0; ch < 2; ++ch)
    {
        dst.copyFrom (ch, 0, buf, ch, from, first);
        if (first < n) dst.copyFrom (ch, first, buf, ch, 0, n - first);
    }
}

// Lautstärke des Nachklangs: über der Höchstdauer in 2 s ausblenden, beim Wiedereinschalten rasch zurück
void KanalzugAudioProcessor::rampTailGain (Runner& r, juce::AudioBuffer<float>& b, int n, bool down)
{
    if (! down && r.tailGain >= 1.0f) return;
    const float step = (float) (down ? -1.0 / (2.0 * sr) : 1.0 / (0.02 * sr));
    for (int i = 0; i < n; ++i)
    {
        r.tailGain = juce::jlimit (0.0f, 1.0f, r.tailGain + step);
        for (int ch = 0; ch < 2; ++ch) b.getWritePointer (ch)[i] *= r.tailGain;
    }
}

// Das Modul bekommt Stille, sein Nachklang kommt zum Signal dazu
void KanalzugAudioProcessor::renderTail (juce::AudioProcessor& p, Runner& r, TailInfo info, juce::AudioBuffer<float>& target, int n)
{
    juce::AudioBuffer<float> t (tailBuf.getArrayOfWritePointers(), 2, n);
    t.clear(); midi.clear();
    p.setPlayHead (getPlayHead());
    p.processBlock (t, midi);
    r.tailAge += n;
    rampTailGain (r, t, n, r.tailAge > (int) (info.maxSeconds * sr));
    for (int ch = 0; ch < 2; ++ch) target.addFrom (ch, 0, t, ch, 0, n);

    // fertig, wenn länger als der größte Echo-Abstand nichts mehr kam
    r.quiet = t.getMagnitude (0, n) > 6.0e-5f ? 0 : r.quiet + n;
    if (r.quiet > (int) (2.2 * sr) || r.tailGain <= 0.0f)
    {
        r.tailing = false;
        r.cleaning.store (1);
    }
}

void KanalzugAudioProcessor::cleanIfNeeded (juce::AudioProcessor* p, Runner& r)
{
    int expected = 1;
    if (p == nullptr || ! prepared || ! r.cleaning.compare_exchange_strong (expected, 2)) return;
    p->prepareToPlay (sr, maxBlock);
    r.cleaning.store (0);
}

void KanalzugAudioProcessor::processItem (int item, juce::AudioBuffer<float>& stereo, int n)
{
    if (rigIndex (item) >= 0) { processRigs (item, stereo, n); return; }

    // Der Platz verzögert immer um dieselbe Zeit (hold): mit Modul um den Rest, ohne Modul ganz
    const int hold = reserve[(size_t) item];
    auto& line = lines[(size_t) item];
    if (hold > 0) line.push (stereo, n);

    juce::AudioProcessor* p = nullptr;
    Runner* r = nullptr;
    bool wantOn = isItemOn (item);
    int type = -1;

    if (isSlot (item))
    {
        auto& s = slots[(size_t) (item - numFixed)];
        const int want = slotType (item);
        const bool known = juce::isPositiveAndBelow (s.activeType, numSlotTypes);
        if (want != s.activeType)
        {
            // Pedaltyp gewechselt: altes Pedal ausblenden, dann das neue einblenden
            const bool silent = ! known || (s.run[(size_t) s.activeType].mix.getCurrentValue() <= 0.0f && ! s.run[(size_t) s.activeType].mix.isSmoothing());
            if (silent && s.ready[(size_t) want].load (std::memory_order_acquire))
                s.activeType = want;
            else
                wantOn = false;
        }
        type = s.activeType;
        if (juce::isPositiveAndBelow (type, numSlotTypes) && s.ready[(size_t) type].load (std::memory_order_acquire))
        {
            p = s.inst[(size_t) type].get();
            r = &s.run[(size_t) type];
        }
    }
    else
    {
        p = fixedFx[(size_t) item].processor.get();
        r = &fixedFx[(size_t) item].run;
    }

    const auto info = tailInfo (item, type);
    if (p == nullptr)
    {
        if (hold > 0) line.read (stereo, n, hold);
    }
    else
    {
        // Soll ein Modul wieder an, das gerade geleert wird, wartet es die paar Millisekunden ab
        if (wantOn && r->cleaning.load() != 0)
        {
            int expected = 1;
            if (! r->cleaning.compare_exchange_strong (expected, 0) && expected == 2) wantOn = false;
        }
        p->setPlayHead (getPlayHead());
        r->mix.setTargetValue (wantOn ? 1.0f : 0.0f);
        const int extra = juce::jmax (0, hold - p->getLatencySamples());
        midi.clear();

        if (! r->mix.isSmoothing())
        {
            if (r->mix.getCurrentValue() < 0.5f)
            {
                if (hold > 0) line.read (stereo, n, hold);
                if (r->tailing) renderTail (*p, *r, info, stereo, n);      // sonst: Modul aus, wird gar nicht gerechnet
            }
            else
            {
                if (extra > 0) line.read (stereo, n, extra); else if (hold > 0) line.read (stereo, n, 0);
                p->processBlock (stereo, midi);
                rampTailGain (*r, stereo, n, false);
            }
        }
        else
        {
            // Beim Ein-/Ausschalten kurz überblenden, damit nichts knackt
            if (hold > 0) { line.read (dry, n, hold); line.read (stereo, n, extra); }
            else for (int ch = 0; ch < 2; ++ch) dry.copyFrom (ch, 0, stereo, ch, 0, n);

            if (info.rings)
            {
                // Module mit Nachklang: nur ihren Eingang blenden
                r->tailing = false;
                auto g = r->mix;
                for (int i = 0; i < n; ++i)
                {
                    const float k = g.getNextValue();
                    for (int ch = 0; ch < 2; ++ch) stereo.getWritePointer (ch)[i] *= k;
                }
                p->processBlock (stereo, midi);
                rampTailGain (*r, stereo, n, false);
                for (int i = 0; i < n; ++i)
                {
                    const float k = 1.0f - r->mix.getNextValue();
                    for (int ch = 0; ch < 2; ++ch) stereo.getWritePointer (ch)[i] += k * dry.getSample (ch, i);
                }
                if (! r->mix.isSmoothing() && r->mix.getCurrentValue() < 0.5f) { r->tailing = true; r->quiet = r->tailAge = 0; }
            }
            else
            {
                p->processBlock (stereo, midi);
                for (int i = 0; i < n; ++i)
                {
                    const float g = r->mix.getNextValue();
                    for (int ch = 0; ch < 2; ++ch)
                    {
                        float* d = stereo.getWritePointer (ch);
                        const float x = dry.getSample (ch, i);
                        d[i] = x + g * (d[i] - x);
                    }
                }
                if (isSlot (item) && ! r->mix.isSmoothing() && r->mix.getCurrentValue() < 0.5f) r->cleaning.store (1);
            }
        }
    }

    // Im Steckplatz klingt vielleicht noch das Pedal der vorigen Szene aus
    if (isSlot (item))
    {
        auto& s = slots[(size_t) (item - numFixed)];
        for (int t = 0; t < numSlotTypes; ++t)
            if (t != s.activeType && s.run[(size_t) t].tailing && s.ready[(size_t) t].load (std::memory_order_acquire))
                renderTail (*s.inst[(size_t) t], s.run[(size_t) t], tailInfo (item, t), stereo, n);
    }
}

void KanalzugAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiIn)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();

    // Szene: per MIDI, Knopf oder Automation des Parameters „Szene“
    handleMidi (midiIn);
    const int sceneParam = juce::roundToInt (pScene->convertFrom0to1 (pScene->getValue()));
    if (sceneParamReset.exchange (false)) lastSceneParam = sceneParam;
    if (sceneParam != lastSceneParam)
    {
        lastSceneParam = sceneParam;
        if (sceneParam > 0) wantedScene.store (sceneParam - 1);
    }
    // Song: der Fußschalter läuft über songSteps; hier Automation oder ein Controller von Logic
    const int songParam = juce::roundToInt (pSong->convertFrom0to1 (pSong->getValue()));
    if (songParamReset.exchange (false)) lastSongParam = songParam;
    if (songParam != lastSongParam)
    {
        lastSongParam = songParam;
        if (songParam > 0) songWanted.store (songParam - 1);
    }
    if (const int w = wantedScene.load(); w >= 0) applyScene (w, n);
    else for (auto& r : rigs) r.target = -1;

    if (buffer.getNumChannels() < 2 || getTotalNumInputChannels() == 0)
        return;

    // Mono-Eingang auf beide Kanäle verteilen; die Module arbeiten immer in Stereo
    if (getTotalNumInputChannels() == 1)
        buffer.copyFrom (1, 0, buffer, 0, 0, n);

    juce::AudioBuffer<float> stereo (buffer.getArrayOfWritePointers(), 2, n);
    tunerTap.feed (stereo.getReadPointer (0), stereo.getReadPointer (1), n);
    recorder.feed (stereo.getReadPointer (0), stereo.getReadPointer (1), n);
    for (int i = 0; i < n; ++i, ++guitarAt) guitar[(size_t) (guitarAt % (juce::int64) guitar.size())] = 0.5f * (stereo.getSample (0, i) + stereo.getSample (1, i));
    if (dry.getNumSamples() < n)
        dry.setSize (2, n, false, false, true);
    if (tailBuf.getNumSamples() < n)
        tailBuf.setSize (2, n, false, false, true);

    // Reihenfolge umstecken: kurz ausblenden, im stillen Moment umschalten, wieder einblenden
    const auto wantOrder = orderPacked.load();
    bool newReserve = false;
    for (int i = 0; i < numItems; ++i) newReserve = newReserve || reserve[(size_t) i] != reserveWanted[(size_t) i].load (std::memory_order_relaxed);
    if (wantOrder != activeOrder || newReserve)
    {
        if (! smSwap.isSmoothing() && smSwap.getCurrentValue() <= 0.0f)
        {
            activeOrder = wantOrder;
            for (int i = 0; i < numItems; ++i) reserve[(size_t) i] = reserveWanted[(size_t) i].load();
            smSwap.setTargetValue (1.0f);
        }
        else
            smSwap.setTargetValue (0.0f);
    }
    else
        smSwap.setTargetValue (1.0f);

    // Wah-Pedal des Kanalzugs an alle Wah-Pedale in den Steckplätzen weitergeben (für Automation)
    const float wah = pWah->load();
    if (std::abs (wah - lastWah) > 0.01f)
    {
        lastWah = wah;
        for (auto& s : slots)
            if (s.ready[0].load (std::memory_order_acquire))
                if (auto* wp = dynamic_cast<WahAudioProcessor*> (s.inst[0].get()))
                    if (auto* rp = wp->apvts.getParameter ("pedal"))
                        rp->setValueNotifyingHost (rp->convertTo0to1 (wah));
    }

    auto notePeak = [&stereo, n] (std::atomic<float>& target)
    {
        target.store (juce::jmax (target.load (std::memory_order_relaxed), stereo.getMagnitude (0, n)), std::memory_order_relaxed);
    };
    notePeak (inputPeak);
    for (int item : unpack (activeOrder))
    {
        processItem (item, stereo, n);
        if (isItemOn (item))
            notePeak (itemPeak[(size_t) item]);
    }

    // Ein Amp für die nächste Szene spielt sich ein
    for (int k = 0; k < 2; ++k)
        if (rigs[(size_t) k].target >= 0) playIn (k, rigs[(size_t) k].speed * n);

    smOut.setTargetValue (juce::Decibels::decibelsToGain (pOut->load()));
    float pkL = 0, pkR = 0;
    float* L = stereo.getWritePointer (0);
    float* R = stereo.getWritePointer (1);
    tunerTap.applyMute (L, R, n);
    for (int i = 0; i < n; ++i)
    {
        const float g = smOut.getNextValue() * smSwap.getNextValue();
        L[i] *= g;
        R[i] *= g;
        vuStateL += (std::abs (L[i]) - vuStateL) * vuCoef;
        vuStateR += (std::abs (R[i]) - vuStateR) * vuCoef;
        pkL = juce::jmax (pkL, std::abs (L[i]));
        pkR = juce::jmax (pkR, std::abs (R[i]));
    }
    vuL.store (vuStateL); vuR.store (vuStateR);
    meterL.store (juce::jmax (pkL, meterL.load())); meterR.store (juce::jmax (pkR, meterR.load()));
}

//==============================================================================
void KanalzugAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement root ("KlangbildKanalzugState");
    root.setAttribute ("version", 2);
    tunerTap.save (root);
    if (auto params = apvts.copyState().createXml())
        root.addChildElement (params.release());

    auto addModule = [&root] (juce::AudioProcessor& p, const juce::String& id)
    {
        juce::MemoryBlock mb;
        p.getStateInformation (mb);
        auto* e = root.createNewChildElement ("Module");
        e->setAttribute ("id", id);
        e->addTextElement (mb.toBase64Encoding());
    };
    for (int i = 0; i < numFixed; ++i)
        addModule (*fixedProcessor (i), itemInfos()[(size_t) i].id);
    // Alle schon benutzten Pedaltypen je Steckplatz sichern – beim Zurückschalten bleibt die Einstellung erhalten
    for (int s = 0; s < numSlots; ++s)
        for (int t = 0; t < numSlotTypes; ++t)
            if (auto* p = slots[(size_t) s].inst[(size_t) t].get())
                addModule (*p, juce::String (itemInfos()[(size_t) (numFixed + s)].id) + "." + juce::String (slotTypeTitles()[(size_t) t]).toLowerCase());
    saveScenes (root);
    copyXmlToBinary (root, destData);
}

void KanalzugAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto root = getXmlFromBinary (data, sizeInBytes);
    if (root == nullptr || ! root->hasTagName ("KlangbildKanalzugState"))
        return;
    tunerTap.load (*root);

    Order order = defaultOrder();
    if (auto* params = root->getChildByName (apvts.state.getType()))
    {
        auto tree = juce::ValueTree::fromXml (*params);
        bool optoPre = false;   // ältere Fassung: Schalter „Opto vor Drive“
        for (const auto& child : tree)
            if (child.getProperty ("id").toString() == "optopre")
                optoPre = (float) child.getProperty ("value") > 0.5f;
        if (optoPre)
            order = { kal, gate, 8, 9, opto, drive, duo, box, eq, 10, 11, raum };

        if (Order o {}; parseOrder (tree.getProperty ("order").toString(), o))
            order = o;
        apvts.replaceState (tree);
        for (auto* p : getParameters())
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
                rp->setValueNotifyingHost (rp->convertTo0to1 (rp->convertFrom0to1 (rp->getValue())));
    }
    setOrder (order);

    for (auto* e : root->getChildWithTagNameIterator ("Module"))
    {
        const auto id = e->getStringAttribute ("id");
        juce::AudioProcessor* target = nullptr;
        for (int i = 0; i < numFixed; ++i)
            if (id == itemInfos()[(size_t) i].id)
                target = fixedProcessor (i);
        for (int s = 0; s < numSlots && target == nullptr; ++s)
            for (int t = 0; t < numSlotTypes; ++t)
                if (id == juce::String (itemInfos()[(size_t) (numFixed + s)].id) + "." + juce::String (slotTypeTitles()[(size_t) t]).toLowerCase())
                    target = ensureSlotInstance (s, t);
        juce::MemoryBlock mb;
        if (target != nullptr && mb.fromBase64Encoding (e->getAllSubText()) && mb.getSize() > 0)
            target->setStateInformation (mb.getData(), (int) mb.getSize());
    }
    for (int s = 0; s < numSlots; ++s)
        ensureSlotInstance (s, slotType (numFixed + s));
    lastWah = pWah->load();
    loadScenes (*root);
}

//==============================================================================
// Szenen
juce::String KanalzugAudioProcessor::orderText (const Order& o)
{
    juce::String s;
    for (int v : o) s << itemInfos()[(size_t) v].id << ",";
    return s.dropLastCharacters (1);
}

bool KanalzugAudioProcessor::parseOrder (const juce::String& text, Order& o)
{
    const auto ids = juce::StringArray::fromTokens (text, ",", "");
    if (ids.size() != numItems) return false;
    for (int i = 0; i < numItems; ++i)
    {
        o[(size_t) i] = -1;
        for (int k = 0; k < numItems; ++k)
            if (ids[i] == itemInfos()[(size_t) k].id) o[(size_t) i] = k;
    }
    return isValid (o);
}

juce::String KanalzugAudioProcessor::slotKey (int slot, int type) const
{
    return juce::String (itemInfos()[(size_t) (numFixed + slot)].id) + "." + juce::String (slotTypeTitles()[(size_t) type]).toLowerCase();
}

// Alle Parameter, die zu einer Szene gehören. wanted = nullptr: der jetzige Zustand;
// sonst die Pedaltypen, die in der gespeicherten Szene stecken (fehlende Pedale werden angelegt)
std::map<juce::String, juce::RangedAudioParameter*> KanalzugAudioProcessor::sceneParameters (const std::map<juce::String, float>* wanted, std::array<int, 2> rig)
{
    std::map<juce::String, juce::RangedAudioParameter*> m;
    auto add = [&m] (juce::AudioProcessor& p, const juce::String& prefix)
    {
        for (auto* q : p.getParameters())
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (q))
                if (! rp->paramID.containsIgnoreCase ("analyzer"))
                    m[prefix + "/" + rp->paramID] = rp;
    };
    add (*this, "main");
    m.erase ("main/scene"); m.erase ("main/wahpedal"); m.erase ("main/song");
    for (int i = 0; i < numFixed; ++i)
        add (rigIndex (i) >= 0 ? *rigs[(size_t) rigIndex (i)].inst[(size_t) rig[(size_t) rigIndex (i)]] : *fixedFx[(size_t) i].processor, itemInfos()[(size_t) i].id);
    for (int s = 0; s < numSlots; ++s)
    {
        int type = slotType (numFixed + s);
        if (wanted != nullptr)
            if (const auto it = wanted->find ("main/" + typeParamID (numFixed + s)); it != wanted->end())
                type = juce::jlimit (0, numSlotTypes - 1, juce::roundToInt (it->second));
        add (*ensureSlotInstance (s, type), slotKey (s, type));
        // Die Pedalstellung des Wah kommt vom Fuß, nicht aus der Szene
        if (type == 0) m.erase (slotKey (s, type) + "/pedal");
    }
    return m;
}

void KanalzugAudioProcessor::storeScene (int index, const juce::String& name)
{
    auto& s = scenes[(size_t) index];
    levelUndo.clear();
    s.values.clear();
    for (auto& [key, p] : sceneParameters (nullptr, { rigs[0].live.load(), rigs[1].live.load() }))
        s.values[key] = p->convertFrom0to1 (p->getValue());
    s.order = orderText (getOrder());
    const auto fd = filesOf (*fixedProcessor (duo)), fb = filesOf (*fixedProcessor (box));
    s.files = { fd[0], fd[1], fb[0], fb[1] }; s.hasFiles = true;
    if (name.isNotEmpty()) s.name = name;
    if (s.name.isEmpty()) s.name = "Szene " + juce::String (index + 1);
    s.used = true;
    compileScenes();
    activeScene.store (index);
    lastWah = pWah->load();
    // Parameter mitziehen, ohne die Szene noch einmal aufzurufen
    pScene->setValueNotifyingHost (pScene->convertTo0to1 ((float) (index + 1)));
    sceneParamReset.store (true);
}

// Ausgangspegel einer gespeicherten Szene ändern; ist sie gerade aktiv, hört man es sofort
void KanalzugAudioProcessor::setSceneOut (int songIndex, int index, float db)
{
    if (juce::isPositiveAndBelow (songIndex, (int) songs.size())) songs[(size_t) songIndex].scenes[(size_t) index].values["main/out"] = db;
    if (songIndex >= 0 && songIndex != song) return;
    scenes[(size_t) index].values["main/out"] = db;
    if (activeScene.load() == index)
        if (auto* p = apvts.getParameter ("out")) p->setValueNotifyingHost (p->convertTo0to1 (db));
}

void KanalzugAudioProcessor::setSceneBoost (int index, float db)
{
    auto& s = scenes[(size_t) index];
    db = juce::jlimit (-6.0f, 6.0f, db);
    const auto it = s.values.find ("main/out");
    if (! s.used || it == s.values.end()) return;
    setSceneOut (song, index, juce::jlimit (-24.0f, 12.0f, it->second + db - s.boost));
    s.boost = db;
    levelUndo.clear();
    compileScenes();
}

void KanalzugAudioProcessor::levelScenes (bool wholeSetlist)
{
    syncSong();
    bool any = false;
    for (auto& s : scenes) any = any || s.used;
    if (wholeSetlist) for (auto& x : songs) any = any || x.firstScene() >= 0;
    if (any) leveler.start (wholeSetlist && ! songs.empty());
}

void KanalzugAudioProcessor::undoLeveling()
{
    for (auto& [at, db] : levelUndo) setSceneOut (at.first, at.second, db);
    levelUndo.clear();
    compileScenes();
}

void KanalzugAudioProcessor::clearScene (int index)
{
    levelUndo.clear();
    scenes[(size_t) index] = {};
    compileScenes();
    if (activeScene.load() == index) activeScene.store (-1);
}

void KanalzugAudioProcessor::renameScene (int index, const juce::String& name)
{
    if (name.trim().isNotEmpty()) scenes[(size_t) index].name = name.trim();
}

void KanalzugAudioProcessor::selectScene (int index)
{
    if (juce::isPositiveAndBelow (index, live::numScenes) && scenes[(size_t) index].used) wantedScene.store (index);
}

void KanalzugAudioProcessor::compileScenes()
{
    const juce::ScopedLock guard (prepareLock);
    // Jeder Szene ihr Duo und ihre Box zuordnen (gleiche Dateien teilen sich ein Gerät)
    std::array<std::array<int, live::numScenes>, 2> rig;
    for (int k = 0; k < 2; ++k)
    {
        auto& idx = rig[(size_t) k];
        idx.fill (-1);
        for (int i = 0; i < live::numScenes; ++i)
            if (const auto& s = scenes[(size_t) i]; s.used)
                idx[(size_t) i] = rigFor (k, { s.files[(size_t) (2 * k)], s.files[(size_t) (2 * k + 1)] }, idx);
    }

    std::array<live::Compiled, live::numScenes> c;
    for (int i = 0; i < live::numScenes; ++i)
    {
        const auto& s = scenes[(size_t) i];
        if (! s.used) continue;
        auto& t = c[(size_t) i];
        t.used = true;
        Order o = defaultOrder(); parseOrder (s.order, o); t.order = pack (o);

        for (int k = 0; k < 2; ++k)
        {
            const auto on = s.values.find (k == 0 ? "main/on_duo" : "main/on_box");
            t.rig[(size_t) k] = rig[(size_t) k][(size_t) i];
            t.rigOn[(size_t) k] = on != s.values.end() && on->second > 0.5f;
        }
        const auto params = sceneParameters (&s.values, t.rig);
        // Nur Module, die in der Szene laufen, bekommen neue Werte: ausgeschaltete blenden ungestört aus
        auto runs = [&s] (const juce::String& id) { const auto it = s.values.find ("main/on_" + id); return it != s.values.end() && it->second > 0.5f; };
        std::vector<std::pair<juce::AudioProcessorParameter*, float>> mains;
        for (auto& [key, p] : params)
        {
            const auto it = s.values.find (key);
            // Szenen aus der Zeit davor: „Anschlag“ und „Leben“ sind dort aus
            static const std::map<juce::String, float> later { { "duo/touch", 0.0f }, { "box/life", 0.0f } };
            if (it == s.values.end())
            {
                const auto l = later.find (key);
                if (l == later.end() || ! runs (key.upToFirstOccurrenceOf ("/", false, false))) continue;
                t.values.push_back ({ p, l->second });
                t.rigValues[key.startsWith ("duo") ? 0 : 1].push_back (t.values.back());
                continue;
            }
            const auto id = key.upToFirstOccurrenceOf ("/", false, false).upToFirstOccurrenceOf (".", false, false);
            if (id == "main") mains.push_back ({ p, p->convertTo0to1 (it->second) });
            else if (runs (id))
            {
                t.values.push_back ({ p, p->convertTo0to1 (it->second) });
                if (id == "duo" || id == "box") t.rigValues[id == "duo" ? 0 : 1].push_back (t.values.back());
            }
        }
        // erst die Einstellungen, dann ein- und ausschalten
        t.values.insert (t.values.end(), mains.begin(), mains.end());
    }
    const juce::SpinLock::ScopedLockType sl (compiledLock);
    compiled.swap (c);
}

void KanalzugAudioProcessor::applyScene (int index, int n)
{
    const juce::SpinLock::ScopedTryLockType sl (compiledLock);
    if (! sl.isLocked()) return;                       // wird gerade gespeichert: im nächsten Block noch einmal
    const auto& c = compiled[(size_t) index];
    // Andere Amps: erst einspielen lassen, dann alles gemeinsam umschalten. Beim Bouncen geschieht das sofort
    if (c.used)
    {
        const bool a = warmUp (0, c, n, isNonRealtime()), b = warmUp (1, c, n, isNonRealtime());
        if (! (a && b)) return;
    }
    int expected = index;
    wantedScene.compare_exchange_strong (expected, -1);
    for (auto& r : rigs) r.target = -1;
    if (! c.used) return;
    for (int k = 0; k < 2; ++k)
        if (c.rigOn[(size_t) k]) rigs[(size_t) k].live.store (c.rig[(size_t) k]);
    for (auto& [p, v] : c.values)
        if (std::abs (p->getValue() - v) > 1.0e-6f)
            p->setValueNotifyingHost (v);
    orderPacked.store (c.order);
    activeScene.store (index);
    lastSceneParam = index + 1;
    if (juce::roundToInt (pScene->convertFrom0to1 (pScene->getValue())) != lastSceneParam)
        pScene->setValueNotifyingHost (pScene->convertTo0to1 ((float) lastSceneParam));
}

bool KanalzugAudioProcessor::isSceneModified()
{
    const int a = activeScene.load();
    if (a < 0) return false;
    const auto& c = compiled[(size_t) a];              // nur der Message-Thread schreibt hier
    if (! c.used) return false;
    for (int k = 0; k < 2; ++k)
        if (c.rigOn[(size_t) k] && c.rig[(size_t) k] != rigs[(size_t) k].live.load()) return true;
    if (orderPacked.load() != c.order) return true;
    for (auto& [p, v] : c.values)
        if (std::abs (p->getValue() - v) > 2.0e-4f) return true;
    return false;
}

juce::StringArray KanalzugAudioProcessor::sceneModules (int index) const
{
    juce::StringArray a;
    const auto& s = scenes[(size_t) index];
    Order o = defaultOrder(); parseOrder (s.order, o);
    for (int item : o)
    {
        const auto on = s.values.find ("main/" + onParamID (item));
        if (on == s.values.end() || on->second < 0.5f || item == kal) continue;
        juce::String t (itemInfos()[(size_t) item].title);
        if (isSlot (item))
            if (const auto ty = s.values.find ("main/" + typeParamID (item)); ty != s.values.end())
                t = slotTypeTitles()[(size_t) juce::jlimit (0, numSlotTypes - 1, juce::roundToInt (ty->second))];
        a.add (t);
    }
    return a;
}

void KanalzugAudioProcessor::makeStarterScenes()
{
    juce::MemoryBlock before;                          // jetzigen Klang danach wiederherstellen
    getStateInformation (before);
    auto setM = [] (juce::AudioProcessor& p, const char* id, float v)
    {
        for (auto* q : p.getParameters())
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (q)) if (rp->paramID == id) rp->setValueNotifyingHost (rp->convertTo0to1 (v));
    };
    auto on = [this] (int item, bool b) { if (auto* p = apvts.getParameter (onParamID (item))) p->setValueNotifyingHost (b ? 1.0f : 0.0f); };
    auto pedal = [&] (int slot, int type, bool b) { auto* p = apvts.getParameter (typeParamID (numFixed + slot)); p->setValueNotifyingHost (p->convertTo0to1 ((float) type)); ensureSlotInstance (slot, type); on (numFixed + slot, b); };
    auto out = [this] (float db) { auto* p = apvts.getParameter ("out"); p->setValueNotifyingHost (p->convertTo0to1 (db)); };
    auto& dr = *fixedFx[drive].processor; auto& ra = *fixedFx[raum].processor;
    const float baseOut = pOut->load();

    // Pedal 4 (Schwell) nur in „Fläche“; die übrigen Module bleiben, wie sie sind
    on (raum, true); setM (ra, "d_on", 0); setM (ra, "s_on", 1); setM (ra, "s_mix", 18); setM (ra, "e_on", 0);
    on (drive, false); on (opto, true); pedal (3, 4, false);
    storeScene (0, "Clean");
    on (opto, false); on (drive, true); setM (dr, "drive", 35); setM (dr, "level", 0); setM (ra, "s_mix", 12);
    storeScene (1, "Crunch");
    setM (dr, "drive", 65); setM (dr, "level", 0); setM (ra, "e_on", 1); setM (ra, "e_mix", 22); out (juce::jmin (12.0f, baseOut + 3.0f));
    scenes[2].boost = 3.0f;
    storeScene (2, "Solo");
    on (drive, false); on (opto, true); out (baseOut); pedal (3, 11, true); slots[3].inst[11]->setCurrentProgram (3); setM (ra, "s_mix", 40); setM (ra, "e_mix", 30);
    storeScene (3, juce::String (juce::CharPointer_UTF8 ("Fl\xc3\xa4" "che")));
    const auto keep = scenes;
    setStateInformation (before.getData(), (int) before.getSize());
    scenes = keep;
    compileScenes();
    activeScene.store (-1);
}

//==============================================================================
void KanalzugAudioProcessor::trigger (int action, int value)
{
    const int a = activeScene.load();
    auto step = [this, a] (int dir)
    {
        const juce::SpinLock::ScopedTryLockType sl (compiledLock);
        if (! sl.isLocked()) return;
        for (int k = 1; k <= live::numScenes; ++k)
        {
            const int i = ((a < 0 ? (dir > 0 ? -1 : 0) : a) + dir * k + 2 * live::numScenes) % live::numScenes;
            if (compiled[(size_t) i].used) { wantedScene.store (i); return; }
        }
    };
    if (action < live::numScenes)            wantedScene.store (action);
    else if (action == live::next)           step (+1);
    else if (action == live::previous)       step (-1);
    else if (action == live::tunerToggle)    tunerRequests.fetch_add (1);
    else if (action == live::nextSong)       songSteps.fetch_add (1);
    else if (action == live::previousSong)   songSteps.fetch_sub (1);
    else if (action == live::wahPedal)       pWahParam->setValueNotifyingHost ((float) value / 127.0f);
}

void KanalzugAudioProcessor::handleMidi (const juce::MidiBuffer& midiIn)
{
    using B = live::Binding;
    for (const auto meta : midiIn)
    {
        const auto m = meta.getMessage();
        int code = 0, value = 127; bool pressed = true;
        if (m.isProgramChange())   code = B::pack (B::program, m.getProgramChangeNumber());
        else if (m.isController())
        {
            const int cc = m.getControllerNumber();
            value = m.getControllerValue();
            code = B::pack (B::controller, cc);
            pressed = value >= 64 && lastCc[(size_t) cc] < 64;
            lastCc[(size_t) cc] = value;
        }
        else if (m.isNoteOn())     code = B::pack (B::note, m.getNoteNumber());
        else continue;
        lastMidi.store (code); midiCount.fetch_add (1);

        if (const int learn = learnAction.load(); learn >= 0)
        {
            const bool fits = learn == live::wahPedal ? m.isController() : pressed;
            if (! fits) continue;
            for (auto& b : bindings) if (b.load() == code) b.store (0);      // jeder Schalter hat nur eine Aufgabe
            bindings[(size_t) learn].store (code);
            learnAction.store (-1);
            continue;
        }
        for (int a = 0; a < live::numActions; ++a)
            if (bindings[(size_t) a].load() == code && (a == live::wahPedal || pressed))
                trigger (a, value);
    }
}

//==============================================================================
void KanalzugAudioProcessor::saveScenes (juce::XmlElement& root) const
{
    auto* e = root.createNewChildElement ("Scenes");
    e->setAttribute ("active", activeScene.load());
    juce::StringArray b;
    for (auto& v : bindings) b.add (juce::String (v.load()));
    e->setAttribute ("midi", b.joinIntoString (","));
    for (int i = 0; i < live::numScenes; ++i) sceneToXml (*e, scenes[(size_t) i], i);
    saveSetlist (root);
}

void KanalzugAudioProcessor::loadScenes (const juce::XmlElement& root)
{
    scenes = {};
    levelUndo.clear();
    int active = -1;
    if (auto* e = root.getChildByName ("Scenes"))
    {
        active = e->getIntAttribute ("active", -1);
        const auto b = juce::StringArray::fromTokens (e->getStringAttribute ("midi"), ",", "");
        // Ältere Fassungen kannten die Fußschalter für Songs noch nicht
        if (b.size() >= live::nextSong)
            for (int i = 0; i < juce::jmin (b.size(), (int) live::numActions); ++i) bindings[(size_t) i].store (b[i].getIntValue());
        for (auto* c : e->getChildWithTagNameIterator ("Scene")) sceneFromXml (*c, scenes);
    }
    loadSetlist (root);
    compileScenes();
    activeScene.store (juce::isPositiveAndBelow (active, live::numScenes) && scenes[(size_t) active].used ? active : -1);
    wantedScene.store (-1);
    sceneParamReset.store (true);
}

juce::AudioProcessorEditor* KanalzugAudioProcessor::createEditor() { return new kb::ScaledEditor (*this, new KanalzugAudioProcessorEditor (*this)); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new KanalzugAudioProcessor(); }
