#include "KanalzugProcessor.h"
#include "KanalzugEditor.h"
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
                                                                 "HARMONIE", "AKUSTIK", "SCHWELL" };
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
        default: return std::make_unique<SchwellAudioProcessor>();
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
        types.add (juce::String (t).substring (0, 1) + juce::String (t).substring (1).toLowerCase());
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
    return l;
}

KanalzugAudioProcessor::KanalzugAudioProcessor()
    : AudioProcessor (BusesProperties().withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "KlangbildKanalzug", createLayout())
{
    fixedFx[kal].processor   = std::make_unique<KalibratorAudioProcessor>();
    fixedFx[drive].processor = std::make_unique<DriveAudioProcessor>();
    fixedFx[duo].processor   = std::make_unique<DuoAudioProcessor>();
    fixedFx[box].processor   = std::make_unique<BoxAudioProcessor>();
    fixedFx[opto].processor  = std::make_unique<OptoAudioProcessor>();
    fixedFx[eq].processor    = std::make_unique<KlangbildAudioProcessor>();
    fixedFx[raum].processor  = std::make_unique<RaumAudioProcessor>();
    fixedFx[gate].processor  = std::make_unique<GateAudioProcessor>();
    for (auto& f : fixedFx)
        f.processor->setPlayConfigDetails (2, 2, sr, maxBlock);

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
    for (int i = 0; i < live::numScenes; ++i) bindings[(size_t) i].store (live::Binding::pack (live::Binding::program, i));
    bindings[live::wahPedal].store (live::Binding::pack (live::Binding::controller, 11));
    lastCc.fill (0);
    setOrder (defaultOrder());
    activeOrder = orderPacked.load();
    startTimerHz (4);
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
        s.inst[(size_t) type] = std::move (p);
        s.ready[(size_t) type].store (true, std::memory_order_release);
    }
    return s.inst[(size_t) type].get();
}

juce::AudioProcessor* KanalzugAudioProcessor::getItemProcessor (int item)
{
    if (isSlot (item))
        return ensureSlotInstance (item - numFixed, slotType (item));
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
    for (int i = 0; i < numFixed; ++i)
    {
        auto& f = fixedFx[(size_t) i];
        f.processor->setPlayConfigDetails (2, 2, sr, maxBlock);
        f.processor->prepareToPlay (sr, maxBlock);
        f.mix.reset (sr, 0.02);
        f.mix.setCurrentAndTargetValue (isItemOn (i) ? 1.0f : 0.0f);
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
        sl2.mix.reset (sr, 0.02);
        sl2.mix.setCurrentAndTargetValue (isItemOn (numFixed + s) ? 1.0f : 0.0f);
    }
    prepared = true;
    activeOrder = orderPacked.load();
    smSwap.reset (sr, 0.008);
    smSwap.setCurrentAndTargetValue (1.0f);
    smOut.reset (sr, 0.03);
    smOut.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (pOut->load()));
    vuCoef = (float) (1.0 - std::exp (-1.0 / (0.01 * sr)));
    vuStateL = vuStateR = 0;
    tunerTap.prepare (sr);
    lastWah = pWah->load();
    sceneParamReset.store (true);
    timerCallback();
}

void KanalzugAudioProcessor::releaseResources()
{
    for (auto& f : fixedFx)
        f.processor->releaseResources();
    for (auto& s : slots)
        for (auto& p : s.inst)
            if (p != nullptr)
                p->releaseResources();
}

void KanalzugAudioProcessor::timerCallback()
{
    for (int s = 0; s < numSlots; ++s)
        ensureSlotInstance (s, slotType (numFixed + s));
    // Hat eine Szene im Audio-Thread die Reihenfolge geändert, den gespeicherten Zustand nachziehen
    if (const auto now = orderText (getOrder()); apvts.state.getProperty ("order").toString() != now)
        apvts.state.setProperty ("order", now, nullptr);

    int latency = 0;
    for (int i = 0; i < numFixed; ++i)
        if (isItemOn (i))
            latency += fixedFx[(size_t) i].processor->getLatencySamples();
    for (int s = 0; s < numSlots; ++s)
        if (isItemOn (numFixed + s))
            if (auto* p = slots[(size_t) s].inst[(size_t) slotType (numFixed + s)].get())
                latency += p->getLatencySamples();
    if (latency != getLatencySamples())
        setLatencySamples (latency);
}

void KanalzugAudioProcessor::processItem (int item, juce::AudioBuffer<float>& stereo, int n)
{
    juce::AudioProcessor* p = nullptr;
    juce::SmoothedValue<float>* mix = nullptr;
    bool wantOn = isItemOn (item);

    if (isSlot (item))
    {
        auto& s = slots[(size_t) (item - numFixed)];
        const int want = slotType (item);
        if (want != s.activeType)
        {
            // Pedaltyp gewechselt: altes Pedal ausblenden, dann das neue einblenden
            if (s.mix.getCurrentValue() <= 0.0f && ! s.mix.isSmoothing()
                && s.ready[(size_t) want].load (std::memory_order_acquire))
                s.activeType = want;
            else
                wantOn = false;
        }
        if (! juce::isPositiveAndBelow (s.activeType, numSlotTypes) || ! s.ready[(size_t) s.activeType].load (std::memory_order_acquire))
            return;
        p = s.inst[(size_t) s.activeType].get();
        mix = &s.mix;
    }
    else
    {
        p = fixedFx[(size_t) item].processor.get();
        mix = &fixedFx[(size_t) item].mix;
    }

    p->setPlayHead (getPlayHead());
    mix->setTargetValue (wantOn ? 1.0f : 0.0f);

    if (! mix->isSmoothing())
    {
        if (mix->getCurrentValue() < 0.5f)
            return;                             // Modul aus: wird gar nicht gerechnet
        midi.clear();
        p->processBlock (stereo, midi);
        return;
    }

    // Beim Ein-/Ausschalten kurz überblenden, damit nichts knackt
    for (int ch = 0; ch < 2; ++ch)
        dry.copyFrom (ch, 0, stereo, ch, 0, n);
    midi.clear();
    p->processBlock (stereo, midi);
    for (int i = 0; i < n; ++i)
    {
        const float g = mix->getNextValue();
        for (int ch = 0; ch < 2; ++ch)
        {
            float* d = stereo.getWritePointer (ch);
            const float x = dry.getSample (ch, i);
            d[i] = x + g * (d[i] - x);
        }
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
    if (const int w = wantedScene.load(); w >= 0) applyScene (w);

    if (buffer.getNumChannels() < 2 || getTotalNumInputChannels() == 0)
        return;

    // Mono-Eingang auf beide Kanäle verteilen; die Module arbeiten immer in Stereo
    if (getTotalNumInputChannels() == 1)
        buffer.copyFrom (1, 0, buffer, 0, 0, n);

    juce::AudioBuffer<float> stereo (buffer.getArrayOfWritePointers(), 2, n);
    tunerTap.feed (stereo.getReadPointer (0), stereo.getReadPointer (1), n);
    if (dry.getNumSamples() < n)
        dry.setSize (2, n, false, false, true);

    // Reihenfolge umstecken: kurz ausblenden, im stillen Moment umschalten, wieder einblenden
    const auto wantOrder = orderPacked.load();
    if (wantOrder != activeOrder)
    {
        if (! smSwap.isSmoothing() && smSwap.getCurrentValue() <= 0.0f)
        {
            activeOrder = wantOrder;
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
        addModule (*fixedFx[(size_t) i].processor, itemInfos()[(size_t) i].id);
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
                target = fixedFx[(size_t) i].processor.get();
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
std::map<juce::String, juce::RangedAudioParameter*> KanalzugAudioProcessor::sceneParameters (const std::map<juce::String, float>* wanted)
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
    m.erase ("main/scene"); m.erase ("main/wahpedal");
    for (int i = 0; i < numFixed; ++i)
        add (*fixedFx[(size_t) i].processor, itemInfos()[(size_t) i].id);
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
    s.values.clear();
    for (auto& [key, p] : sceneParameters (nullptr))
        s.values[key] = p->convertFrom0to1 (p->getValue());
    s.order = orderText (getOrder());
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

void KanalzugAudioProcessor::clearScene (int index)
{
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
    std::array<live::Compiled, live::numScenes> c;
    for (int i = 0; i < live::numScenes; ++i)
    {
        const auto& s = scenes[(size_t) i];
        if (! s.used) continue;
        auto& t = c[(size_t) i];
        t.used = true;
        Order o = defaultOrder(); parseOrder (s.order, o); t.order = pack (o);

        const auto params = sceneParameters (&s.values);
        // Nur Module, die in der Szene laufen, bekommen neue Werte: ausgeschaltete blenden ungestört aus
        auto runs = [&s] (const juce::String& id) { const auto it = s.values.find ("main/on_" + id); return it != s.values.end() && it->second > 0.5f; };
        std::vector<std::pair<juce::AudioProcessorParameter*, float>> mains;
        for (auto& [key, p] : params)
        {
            const auto it = s.values.find (key);
            if (it == s.values.end()) continue;
            const auto id = key.upToFirstOccurrenceOf ("/", false, false).upToFirstOccurrenceOf (".", false, false);
            if (id == "main") mains.push_back ({ p, p->convertTo0to1 (it->second) });
            else if (runs (id)) t.values.push_back ({ p, p->convertTo0to1 (it->second) });
        }
        // erst die Einstellungen, dann ein- und ausschalten
        t.values.insert (t.values.end(), mains.begin(), mains.end());
    }
    const juce::SpinLock::ScopedLockType sl (compiledLock);
    compiled.swap (c);
}

void KanalzugAudioProcessor::applyScene (int index)
{
    const juce::SpinLock::ScopedTryLockType sl (compiledLock);
    if (! sl.isLocked()) return;                       // wird gerade gespeichert: im nächsten Block noch einmal
    wantedScene.store (-1);
    const auto& c = compiled[(size_t) index];
    if (! c.used) return;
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
    for (int i = 0; i < live::numScenes; ++i)
    {
        const auto& s = scenes[(size_t) i];
        if (! s.used) continue;
        auto* c = e->createNewChildElement ("Scene");
        c->setAttribute ("index", i); c->setAttribute ("name", s.name); c->setAttribute ("order", s.order);
        juce::String t;
        for (auto& [key, v] : s.values) t << key << "=" << juce::String (v, 5) << ";";
        c->addTextElement (t);
    }
}

void KanalzugAudioProcessor::loadScenes (const juce::XmlElement& root)
{
    scenes = {};
    int active = -1;
    if (auto* e = root.getChildByName ("Scenes"))
    {
        active = e->getIntAttribute ("active", -1);
        const auto b = juce::StringArray::fromTokens (e->getStringAttribute ("midi"), ",", "");
        if (b.size() == live::numActions)
            for (int i = 0; i < live::numActions; ++i) bindings[(size_t) i].store (b[i].getIntValue());
        for (auto* c : e->getChildWithTagNameIterator ("Scene"))
        {
            const int i = c->getIntAttribute ("index", -1);
            if (! juce::isPositiveAndBelow (i, live::numScenes)) continue;
            auto& s = scenes[(size_t) i];
            s.used = true; s.name = c->getStringAttribute ("name"); s.order = c->getStringAttribute ("order");
            for (const auto& pair : juce::StringArray::fromTokens (c->getAllSubText(), ";", ""))
                if (pair.contains ("="))
                    s.values[pair.upToFirstOccurrenceOf ("=", false, false).trim()] = pair.fromFirstOccurrenceOf ("=", false, false).getFloatValue();
        }
    }
    compileScenes();
    activeScene.store (juce::isPositiveAndBelow (active, live::numScenes) && scenes[(size_t) active].used ? active : -1);
    wantedScene.store (-1);
    sceneParamReset.store (true);
}

juce::AudioProcessorEditor* KanalzugAudioProcessor::createEditor() { return new kb::ScaledEditor (*this, new KanalzugAudioProcessorEditor (*this)); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new KanalzugAudioProcessor(); }
