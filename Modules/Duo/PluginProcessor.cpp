#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
using APF = juce::AudioParameterFloat;
using Attr = juce::AudioParameterFloatAttributes;

Attr dbAttr()
{
    return Attr().withStringFromValueFunction ([] (float v, int) { return (v > 0.0f ? "+" : "") + juce::String (v, 1) + " dB"; })
                 .withValueFromStringFunction ([] (const juce::String& s) { return s.getFloatValue(); });
}

constexpr float gateOffDb = -90.0f;
constexpr double normTargetDb = -18.0;   // Ziel-Lautheit beim Angleichen
}

juce::AudioProcessorValueTreeState::ParameterLayout DuoAudioProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<APF> (juce::ParameterID { "in", 1 }, "Eingang", juce::NormalisableRange<float> (-20.0f, 20.0f, 0.01f), 0.0f, dbAttr()));
    l.add (std::make_unique<APF> (juce::ParameterID { "gate", 1 }, "Noise Gate", juce::NormalisableRange<float> (gateOffDb, -30.0f, 0.1f), gateOffDb,
        Attr().withStringFromValueFunction ([] (float v, int) { return v <= gateOffDb + 0.05f ? juce::String ("Aus") : juce::String (v, 0) + " dB"; })
              .withValueFromStringFunction ([] (const juce::String& s) { return s.trim().startsWithIgnoreCase ("aus") ? gateOffDb : s.getFloatValue(); })));
    l.add (std::make_unique<APF> (juce::ParameterID { "level_a", 1 }, "Pegel A", juce::NormalisableRange<float> (-24.0f, 12.0f, 0.01f), 0.0f, dbAttr()));
    l.add (std::make_unique<APF> (juce::ParameterID { "level_b", 1 }, "Pegel B", juce::NormalisableRange<float> (-24.0f, 12.0f, 0.01f), 0.0f, dbAttr()));
    l.add (std::make_unique<APF> (juce::ParameterID { "blend", 1 }, "Mischung A/B", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f,
        Attr().withStringFromValueFunction ([] (float v, int) { return "A " + juce::String (juce::roundToInt (100.0f - v)) + " / B " + juce::String (juce::roundToInt (v)); })
              .withValueFromStringFunction ([] (const juce::String& s) { return s.fromLastOccurrenceOf ("B", false, true).getFloatValue(); })));
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "mode", 1 }, "Modus", juce::StringArray { "Mischen", "Stereo (A links, B rechts)" }, 0));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "phase_b", 1 }, "Phase B umkehren", false));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "normalize", 1 }, "Lautheit angleichen", true));
    l.add (std::make_unique<APF> (juce::ParameterID { "out", 1 }, "Ausgang", juce::NormalisableRange<float> (-24.0f, 12.0f, 0.01f), 0.0f, dbAttr()));
    // wirken nur bei Gain-Reihen aus Klangbild Kompass
    for (auto [id, name] : { std::pair { "gain_a", "Gain A" }, { "gain_b", "Gain B" } })
        l.add (std::make_unique<APF> (juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f,
            Attr().withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)) + " %"; })
                  .withValueFromStringFunction ([] (const juce::String& s) { return s.getFloatValue(); })));
    // Anschlag steuert A/B: leise = A, fest = B
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "touch", 1 }, "Anschlag steuert A/B", false));
    l.add (std::make_unique<APF> (juce::ParameterID { "touch_thr", 1 }, "Umschlagpunkt", juce::NormalisableRange<float> (-60.0f, 0.0f, 0.1f), -18.0f, dbAttr()));
    l.add (std::make_unique<APF> (juce::ParameterID { "touch_width", 1 }, juce::String (juce::CharPointer_UTF8 ("\xc3\x9c" "bergang")), juce::NormalisableRange<float> (2.0f, 30.0f, 0.1f), 10.0f,
        Attr().withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1) + " dB"; }).withValueFromStringFunction ([] (const juce::String& s) { return s.getFloatValue(); })));
    l.add (std::make_unique<APF> (juce::ParameterID { "touch_rel", 1 }, juce::String (juce::CharPointer_UTF8 ("R\xc3\xbc" "ckweg")), juce::NormalisableRange<float> (30.0f, 3000.0f, 1.0f, 0.4f), 250.0f,
        Attr().withStringFromValueFunction ([] (float v, int) { return v < 1000.0f ? juce::String (juce::roundToInt (v)) + " ms" : juce::String (v * 0.001f, 1) + " s"; })
              .withValueFromStringFunction ([] (const juce::String& s) { return s.containsIgnoreCase ("ms") ? s.getFloatValue() : s.containsIgnoreCase ("s") ? s.getFloatValue() * 1000.0f : s.getFloatValue(); })));
    return l;
}

DuoAudioProcessor::DuoAudioProcessor()
    : AudioProcessor (BusesProperties().withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "KlangbildDuo", createLayout())
{
    pIn = apvts.getRawParameterValue ("in");           pGate = apvts.getRawParameterValue ("gate");
    pLevelA = apvts.getRawParameterValue ("level_a");  pLevelB = apvts.getRawParameterValue ("level_b");
    pBlend = apvts.getRawParameterValue ("blend");     pMode = apvts.getRawParameterValue ("mode");
    pPhaseB = apvts.getRawParameterValue ("phase_b");  pNorm = apvts.getRawParameterValue ("normalize");
    pOut = apvts.getRawParameterValue ("out");
    pGain = { apvts.getRawParameterValue ("gain_a"), apvts.getRawParameterValue ("gain_b") };
    pTouch = apvts.getRawParameterValue ("touch");            pTouchThr = apvts.getRawParameterValue ("touch_thr");
    pTouchWidth = apvts.getRawParameterValue ("touch_width"); pTouchRel = apvts.getRawParameterValue ("touch_rel");
}

DuoAudioProcessor::~DuoAudioProcessor()
{
    const juce::SpinLock::ScopedLockType lock (slotLock);
    slots[0].reset();
    slots[1].reset();
}

bool DuoAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    const bool inOk  = in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
    const bool outOk = out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
    return inOk && outOk && in.size() <= out.size();
}

//==============================================================================
bool DuoAudioProcessor::loadModel (int s, const juce::File& file, juce::String& error)
{
    auto fresh = gainrun::loadAmp (file, sr, maxBlock, error, saving);
    {
        const juce::ScopedLock il (infoLock);
        slotErrors[(size_t) s] = fresh ? juce::String() : error;
    }
    if (fresh == nullptr)
    {
        modelVersion++;
        return false;
    }

    {
        const juce::SpinLock::ScopedLockType lock (slotLock);
        gainSteps[(size_t) s] = fresh->numSteps();
        std::swap (slots[(size_t) s], fresh);
    }
    swapFade[(size_t) s].changed();
    fresh.reset();   // altes Modell außerhalb der Sperre freigeben

    apvts.state.setProperty (s == 0 ? "pathA" : "pathB", file.getFullPathName(), nullptr);
    updateLatency();
    modelVersion++;
    return true;
}

void DuoAudioProcessor::setSaving (bool on)
{
    if (saving == on) return;
    saving = on;
    apvts.state.setProperty ("sparen", on, nullptr);
    for (int s = 0; s < 2; ++s)
    {
        juce::String error;
        if (const auto i = getSlotInfo (s); i.loaded && i.a2) loadModel (s, i.file, error);
    }
    if (onSaving) onSaving (on);
}

void DuoAudioProcessor::clearModel (int s)
{
    std::unique_ptr<NamSlot> old;
    {
        const juce::SpinLock::ScopedLockType lock (slotLock);
        std::swap (slots[(size_t) s], old);
        gainSteps[(size_t) s] = 0;
    }
    if (old != nullptr) swapFade[(size_t) s].changed();
    old.reset();
    {
        const juce::ScopedLock il (infoLock);
        slotErrors[(size_t) s] = {};
    }
    apvts.state.setProperty (s == 0 ? "pathA" : "pathB", juce::String(), nullptr);
    updateLatency();
    modelVersion++;
}

DuoAudioProcessor::SlotInfo DuoAudioProcessor::getSlotInfo (int s) const
{
    SlotInfo info;
    const juce::SpinLock::ScopedLockType lock (slotLock);
    if (auto* slot = slots[(size_t) s].get())
    {
        info.loaded = true;
        info.name = slot->name;
        info.file = slot->file;
        info.steps = slot->numSteps();
        info.a2 = slot->a2;
        info.details = (info.steps > 0 ? "Gain-Reihe, " + juce::String (info.steps) + juce::String (juce::CharPointer_UTF8 (" Stufen \xc2\xb7 ")) : juce::String()) + juce::String (slot->modelRate / 1000.0, 1) + " kHz";
        if (slot->a2) info.details = (saving ? "A2 sparsam" : "A2") + juce::String (juce::CharPointer_UTF8 (" \xc2\xb7 ")) + info.details;
        if (slot->isResampling())
            info.details << juce::String (juce::CharPointer_UTF8 (" (umgerechnet)"));
        if (slot->hasLoudness && info.steps == 0)
            info.details << juce::String (juce::CharPointer_UTF8 (" \xc2\xb7 Lautheit ")) << juce::String (slot->loudnessDb, 1) << " dB";
    }
    const juce::ScopedLock il (infoLock);
    info.error = slotErrors[(size_t) s];
    return info;
}

void DuoAudioProcessor::updateLatency()
{
    int lat = 0;
    {
        const juce::SpinLock::ScopedLockType lock (slotLock);
        for (auto& s : slots)
            if (s) lat = juce::jmax (lat, s->getLatency());
    }
    if (lat != getLatencySamples())
        setLatencySamples (lat);
}

//==============================================================================
void DuoAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    maxBlock = juce::jmax (32, samplesPerBlock);
    inD.assign ((size_t) maxBlock, 0.0);
    outA.assign ((size_t) maxBlock, 0.0);
    outB.assign ((size_t) maxBlock, 0.0);
    for (auto* v : { &rawIn, &heardA, &heardB }) v->assign ((size_t) maxBlock, 0.0f);

    {
        const juce::SpinLock::ScopedLockType lock (slotLock);
        for (auto& s : slots)
            if (s) s->prepare (sr, maxBlock);
    }
    for (auto& d : align)
        d.prepare ((int) (sr * 0.02));
    updateLatency();

    auto init = [this] (juce::SmoothedValue<float>& s, float v) { s.reset (sr, 0.03); s.setCurrentAndTargetValue (v); };
    init (smIn, juce::Decibels::decibelsToGain (pIn->load()));
    init (smA, juce::Decibels::decibelsToGain (pLevelA->load()));
    init (smB, juce::Decibels::decibelsToGain (pLevelB->load()));
    init (smBlend, pBlend->load() * 0.01f);
    init (smOut, juce::Decibels::decibelsToGain (pOut->load()));
    init (smTouch, isTouchOn() ? 1.0f : 0.0f);
    follower.prepare (sr);

    rest = {};
    for (auto& f : swapFade) f.prepare (sr);
    gateEnv = 0; gateGain = 1; gateHold = 0; gateIsOpen = true;
    vuCoef = (float) (1.0 - std::exp (-1.0 / (0.01 * sr)));
    vuStateL = vuStateR = 0;
}

void DuoAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int inCh = getTotalNumInputChannels(), outCh = getTotalNumOutputChannels();
    const int total = buffer.getNumSamples();
    if (inCh == 0 || outCh == 0)
        return;

    smIn.setTargetValue (juce::Decibels::decibelsToGain (pIn->load()));
    smOut.setTargetValue (juce::Decibels::decibelsToGain (pOut->load()));
    const bool stereoMode = pMode->load() > 0.5f && outCh > 1;
    const bool normalize = pNorm->load() > 0.5f;
    const float phaseB = pPhaseB->load() > 0.5f ? -1.0f : 1.0f;
    const float gateDb = pGate->load();
    const bool gateOn = gateDb > gateOffDb + 0.05f;
    const float gateThr = juce::Decibels::decibelsToGain (gateDb);
    const float gateRel = std::exp (-1.0f / (0.05f * (float) sr));
    const float gainAtt = 1.0f - std::exp (-1.0f / (0.001f * (float) sr));
    const float gainRel = 1.0f - std::exp (-1.0f / (0.08f * (float) sr));
    const int holdSamples = (int) (0.05 * sr);

    float* L = buffer.getWritePointer (0);
    float* R = outCh > 1 ? buffer.getWritePointer (1) : nullptr;
    const float* inR = inCh > 1 ? buffer.getReadPointer (1) : nullptr;

    // Die Sperre wird immer nur für wenige Mikrosekunden gehalten (Zeiger tauschen) – kurz darauf warten
    bool locked = slotLock.tryEnter();
    for (int i = 0; i < 2000 && ! locked; ++i) locked = slotLock.tryEnter();
    const juce::ScopeGuard unlock { [&] { if (locked) slotLock.exit(); } };
    NamSlot* sa = locked ? slots[0].get() : nullptr;
    NamSlot* sb = locked ? slots[1].get() : nullptr;
    if (sa) sa->setGain (pGain[0]->load() * 0.01f);
    if (sb) sb->setGain (pGain[1]->load() * 0.01f);
    const bool swappedA = swapFade[0].begin(), swappedB = swapFade[1].begin();
    const int latA = sa ? sa->getLatency() : 0, latB = sb ? sb->getLatency() : 0;
    const int target = juce::jmax (latA, latB);

    // Unhörbares Modell schlafen legen. Wird es wieder gebraucht, läuft es 0,2 s still mit
    // (bis es seine Vorgeschichte kennt) und wird erst dann eingeblendet.
    // Steuert der Anschlag die Mischung, werden immer beide gebraucht.
    const float wantBlend = pBlend->load() * 0.01f;
    const bool touchOn = isTouchOn();
    follower.set ({ pTouchThr->load(), pTouchWidth->load(), pTouchRel->load() });
    const bool learning = learner.wants();
    bool warming = false;
    for (int s = 0; s < 2; ++s)
    {
        auto& z = rest[(size_t) s];
        const bool wanted = touchOn || learning || (s == 0 ? wantBlend < 0.9995f : wantBlend > 0.0005f);
        if (wanted || smBlend.isSmoothing() || smTouch.isSmoothing() || keepAwake[(size_t) s].load (std::memory_order_relaxed))
        {
            if (z.asleep) { z.asleep = false; z.warm = (s == 0 ? sa : sb) != nullptr ? (int) (0.2 * sr) : 0; }
            z.idle = 0;
        }
        else if ((z.idle = juce::jmin (z.idle + total, (int) (2.0 * sr))) >= (int) (2.0 * sr)) z.asleep = true;
        if (wanted && z.warm > 0) warming = true;
        z.warm = juce::jmax (0, z.warm - total);
    }
    if (! warming) { smBlend.setTargetValue (wantBlend); smTouch.setTargetValue (touchOn ? 1.0f : 0.0f); }

    auto normGain = [&] (NamSlot* s) { return (normalize && s && s->hasLoudness) ? (float) juce::Decibels::decibelsToGain (normTargetDb - s->loudnessDb) : 1.0f; };
    smA.setTargetValue (juce::Decibels::decibelsToGain (pLevelA->load()) * normGain (sa));
    smB.setTargetValue (juce::Decibels::decibelsToGain (pLevelB->load()) * normGain (sb) * phaseB);
    if (swappedA) smA.setCurrentAndTargetValue (smA.getTargetValue());      // der neue Amp startet gleich mit seinem eigenen Pegel
    if (swappedB) smB.setCurrentAndTargetValue (smB.getTargetValue());

    float peakL = 0, peakR = 0;

    for (int pos = 0; pos < total; pos += maxBlock)
    {
        const int n = juce::jmin (maxBlock, total - pos);

        for (int i = 0; i < n; ++i)
        {
            const float x = inR ? 0.5f * (L[pos + i] + inR[pos + i]) : L[pos + i];
            rawIn[(size_t) i] = touchIn != nullptr && pos + i < touchLen ? touchIn[pos + i] : x;
            inD[(size_t) i] = (double) (x * smIn.getNextValue());
        }

        if (rest[0].asleep) std::fill (outA.begin(), outA.begin() + n, 0.0);
        else if (sa) sa->process (inD.data(), outA.data(), n); else std::copy (inD.begin(), inD.begin() + n, outA.begin());
        if (rest[1].asleep) std::fill (outB.begin(), outB.begin() + n, 0.0);
        else if (sb) sb->process (inD.data(), outB.data(), n); else std::copy (inD.begin(), inD.begin() + n, outB.begin());

        for (int i = 0; i < n; ++i)
        {
            // Gate-Erkennung am (unbearbeiteten) Eingang
            float g = 1.0f;
            if (gateOn)
            {
                const float level = (float) std::abs (inD[(size_t) i]);
                gateEnv = juce::jmax (level, gateEnv * gateRel);
                if (gateEnv > gateThr) { gateIsOpen = true; gateHold = holdSamples; }
                else if (gateEnv < gateThr * 0.5f && --gateHold <= 0) gateIsOpen = false;
                const float tgt = gateIsOpen ? 1.0f : 0.0f;
                gateGain += (tgt - gateGain) * (tgt > gateGain ? gainAtt : gainRel);
                g = gateGain;
            }

            const float a = swapFade[0].process ((float) align[0].process (outA[(size_t) i], target - latA) * smA.getNextValue());
            const float b = swapFade[1].process ((float) align[1].process (outB[(size_t) i], target - latB) * smB.getNextValue());
            const float bl = smBlend.getNextValue(), byTouch = smTouch.getNextValue(), at = follower.process (rawIn[(size_t) i]);
            if (learning) { heardA[(size_t) i] = a; heardB[(size_t) i] = b; }
            const float og = smOut.getNextValue() * g;

            float l, r;
            if (stereoMode)
            {
                // Stereo: A links, B rechts – der Mischregler wirkt als Balance
                const float s = byTouch > 0.0f ? bl + (at - bl) * byTouch : bl;
                l = a * juce::jmin (1.0f, 2.0f * (1.0f - s)) * og;
                r = b * juce::jmin (1.0f, 2.0f * s) * og;
            }
            else
            {
                float wA = std::cos (bl * juce::MathConstants<float>::halfPi);
                float wB = std::sin (bl * juce::MathConstants<float>::halfPi);
                if (byTouch > 0.0f)
                {
                    float tA, tB;
                    touch::weights (at, tA, tB);
                    wA += (tA - wA) * byTouch; wB += (tB - wB) * byTouch;
                }
                l = r = (a * wA + b * wB) * og;
            }

            L[pos + i] = l;
            if (R) R[pos + i] = r;
            vuStateL += (std::abs (l) - vuStateL) * vuCoef;
            vuStateR += (std::abs (r) - vuStateR) * vuCoef;
            peakL = juce::jmax (peakL, std::abs (l));
            peakR = juce::jmax (peakR, std::abs (r));
        }
        if (learning) learner.feed (rawIn.data(), heardA.data(), heardB.data(), n);
    }
    touchIn = nullptr;
    touchLevel.store (follower.level());
    touchAt.store (follower.position());

    if (R == nullptr)
        vuStateR = vuStateL;
    vuL.store (vuStateL);
    vuR.store (vuStateR);
    meterL.store (juce::jmax (peakL, meterL.load()));
    meterR.store (juce::jmax (R ? peakR : peakL, meterR.load()));
    gateOpen.store (! gateOn || gateIsOpen);
}

//==============================================================================
void DuoAudioProcessor::setParam (const char* id, float v)
{
    auto* p = apvts.getParameter (id);
    p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 (v)); p->endChangeGesture();
}

void DuoAudioProcessor::startLearning() { learner.arm (sr); }

juce::String DuoAudioProcessor::finishLearning()
{
    if (learner.get() != touch::Learner::finished) return {};
    const bool both = getSlotInfo (0).loaded && getSlotInfo (1).loaded;
    const auto r = learner.evaluate (both);
    if (! r.ok) return r.problem;
    setParam ("touch_thr", r.threshold); setParam ("touch_width", r.width); setParam ("touch", 1.0f);
    if (r.flip) setParam ("phase_b", pPhaseB->load() > 0.5f ? 0.0f : 1.0f);
    // Am Umschlagpunkt gleich laut: den lauteren Kanal leiser stellen, damit nichts übersteuert. Bei großem Unterschied kommt der leisere entgegen
    if (r.hasLevels && std::abs (r.levelB) > 0.3f)
    {
        const bool lowerB = r.levelB < 0;
        const float apart = std::abs (r.levelB), loud = (lowerB ? pLevelB : pLevelA)->load(), quiet = (lowerB ? pLevelA : pLevelB)->load();
        const float down = juce::jlimit (0.0f, loud + 24.0f, juce::jmax (juce::jmin (apart, 12.0f), apart - (12.0f - quiet)));
        setParam (lowerB ? "level_b" : "level_a", loud - down);
        if (apart - down > 0.05f) setParam (lowerB ? "level_a" : "level_b", juce::jmin (12.0f, quiet + apart - down));
    }
    const auto db = [] (float v) { return juce::String (juce::roundToInt (v)); };
    return juce::String (juce::CharPointer_UTF8 ("Gelernt: leise ")) + db (r.soft) + ", fest " + db (r.hard) + " dB" + (r.hasLevels ? juce::String (juce::CharPointer_UTF8 (". Beide sind dazwischen gleich laut")) : juce::String());
}

//==============================================================================
void DuoAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void DuoAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;

    auto tree = juce::ValueTree::fromXml (*xml);
    // Aus der Zeit vor „Anschlag“ gespeichert: aus, statt die jetzige Stellung zu behalten
    if (! tree.getChildWithProperty ("id", "touch").isValid()) tree.appendChild ({ "PARAM", { { "id", "touch" }, { "value", 0.0f } } }, nullptr);
    apvts.replaceState (tree);
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            rp->setValueNotifyingHost (rp->convertTo0to1 (rp->convertFrom0to1 (rp->getValue())));

    if (tree.hasProperty ("sparen")) saving = tree["sparen"];        // Presets von früher lassen den Schalter, wie er ist
    else if (saving) apvts.state.setProperty ("sparen", true, nullptr);
    if (onSaving) onSaving (saving);
    for (int s = 0; s < 2; ++s)
    {
        const juce::String path = tree.getProperty (s == 0 ? "pathA" : "pathB").toString();
        if (path.isEmpty())
        {
            clearModel (s);
            continue;
        }
        juce::String err;
        const juce::File f (path);
        if (! f.existsAsFile())
        {
            clearModel (s);
            const juce::ScopedLock il (infoLock);
            slotErrors[(size_t) s] = "Nicht gefunden: " + f.getFileName();
            apvts.state.setProperty (s == 0 ? "pathA" : "pathB", path, nullptr);   // Pfad merken
            modelVersion++;
            continue;
        }
        loadModel (s, f, err);
    }
}

juce::AudioProcessorEditor* DuoAudioProcessor::createEditor() { return new DuoAudioProcessorEditor (*this); }

#ifndef KB_EMBEDDED
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DuoAudioProcessor(); }
#endif

