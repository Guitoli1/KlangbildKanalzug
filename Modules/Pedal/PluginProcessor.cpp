#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
kb::Layout createLayout()
{
    kb::Layout l;
    kb::addDb (l, "in", "Eingang", 20.0f, 0.0f);
    kb::addDb (l, "bass", "Tiefen", 12.0f, 0.0f);
    kb::addDb (l, "tone", "H\xc3\xb6hen", 12.0f, 0.0f);
    kb::addPercent (l, "mix", "Mix", 100.0f);
    kb::addDb (l, "out", "Ausgang", 20.0f, 0.0f);
    kb::addBool (l, "match", "Lautheit angleichen", true);
    return l;
}
}

const std::vector<kb::Preset>& PedalAudioProcessor::presetList()
{
    auto P = [] (const char* n, float in, float bass, float tone, float mix, float out)
    { return kb::Preset { n, { { "in", in }, { "bass", bass }, { "tone", tone }, { "mix", mix }, { "out", out }, { "match", 1.0f } } }; };
    static const std::vector<kb::Preset> p = {
        //                                                 Ein Tief Höhe Mix Aus
        P ("Pur \xe2\x80\x93 genau wie abgenommen",          0,  0,  0, 100, 0),
        P ("Mehr Zerre",                                     8,  0,  0, 100, 0),
        P ("Sanfter",                                       -8,  0,  0, 100, 0),
        P ("Amp anfeuern \xe2\x80\x93 straff und laut",       0, -4,  1, 100, 8),
        P ("Direktklang dazu \xe2\x80\x93 mehr Anschlag",     0,  0,  0,  65, 0),
        P ("Warm \xe2\x80\x93 weniger H\xc3\xb6hen",         0,  1, -5, 100, 0),
    };
    return p;
}

PedalAudioProcessor::PedalAudioProcessor() : PluginBase ("Klangbild NAM Pedal", "KlangbildPedal", createLayout(), presetList()) {}
PedalAudioProcessor::~PedalAudioProcessor()
{
    const juce::SpinLock::ScopedLockType sl (slotLock);
    slot.reset();
}

//==============================================================================
void PedalAudioProcessor::swapIn (std::unique_ptr<NamSlot> fresh, float gain)
{
    const int latency = fresh != nullptr ? fresh->getLatency() : 0;
    const bool changed = fresh != nullptr || slot != nullptr;
    {
        const juce::SpinLock::ScopedLockType sl (slotLock);
        std::swap (slot, fresh);
        matchGain = gain;
    }
    if (changed) swapFade.changed();
    fresh.reset();                                                   // altes Modell außerhalb der Sperre freigeben
    if (latency != getLatencySamples()) setLatencySamples (latency);
    modelVersion++;
}

bool PedalAudioProcessor::loadModel (const juce::File& file, juce::String& err)
{
    auto fresh = NamSlot::load (file, sr, maxBlock, err);
    error = fresh != nullptr ? juce::String() : err;
    if (fresh == nullptr) { modelVersion++; return false; }

    // Wie viel lauter oder leiser macht das Pedal? Ein Ton von 220 Hz bei üblichem Spielpegel verrät es
    const int settle = (int) (0.05 * sr), take = (int) (0.045 * sr);
    std::vector<double> in ((size_t) maxBlock), out ((size_t) maxBlock);
    double e = 0; int blocks = 0;
    for (int p = 0; p < settle + take; p += maxBlock)
    {
        for (int i = 0; i < maxBlock; ++i) in[(size_t) i] = 0.089 * std::sin (juce::MathConstants<double>::twoPi * 220.0 * (p + i) / sr);
        fresh->process (in.data(), out.data(), maxBlock);
        if (p + maxBlock < settle) continue;
        ++blocks;
        for (double v : out) e += v * v / maxBlock;
    }
    const double rms = std::sqrt (e / juce::jmax (1, blocks));
    const auto gain = (float) juce::jlimit (0.03, 30.0, rms > 1.0e-6 ? 0.089 / std::sqrt (2.0) / rms : 1.0);
    fresh->prepare (sr, maxBlock);

    swapIn (std::move (fresh), gain);
    setPath (file.getFullPathName());
    return true;
}

void PedalAudioProcessor::clearModel()
{
    error = {};
    swapIn (nullptr, 1.0f);
    setPath ({});
}

PedalAudioProcessor::Info PedalAudioProcessor::getInfo() const
{
    Info i;
    const juce::SpinLock::ScopedLockType sl (slotLock);
    if (slot != nullptr) { i.loaded = true; i.name = slot->name; i.file = slot->file; i.matchDb = juce::Decibels::gainToDecibels (matchGain); }
    i.error = error;
    return i;
}

//==============================================================================
void PedalAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate; maxBlock = juce::jmax (32, samplesPerBlock);
    inD.assign ((size_t) maxBlock, 0.0); outD.assign ((size_t) maxBlock, 0.0);
    int latency = 0;
    {
        const juce::SpinLock::ScopedLockType sl (slotLock);
        if (slot != nullptr) { slot->prepare (sr, maxBlock); latency = slot->getLatency(); }
        smMatch.reset (sr, 0.03); smMatch.setCurrentAndTargetValue (value ("match") > 0.5f ? matchGain : 1.0f);
    }
    if (latency != getLatencySamples()) setLatencySamples (latency);
    dryLine.assign (2048, 0.0f); dryPos = 0;
    lowS = {}; highS = {}; lastBass = lastTone = 1000;
    swapFade.prepare (sr);
    for (auto* s : { &smIn, &smOut, &smMix }) s->reset (sr, 0.03);
    smIn.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (value ("in")));
    smOut.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (value ("out")));
    smMix.setCurrentAndTargetValue (value ("mix") * 0.01f);
}

void PedalAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int inCh = getTotalNumInputChannels(), outCh = juce::jmin (2, getTotalNumOutputChannels()), total = buffer.getNumSamples();
    if (total == 0 || inCh == 0 || outCh == 0) return;

    smIn.setTargetValue (juce::Decibels::decibelsToGain (value ("in")));
    smOut.setTargetValue (juce::Decibels::decibelsToGain (value ("out")));
    smMix.setTargetValue (value ("mix") * 0.01f);
    if (const float b = value ("bass"); ! juce::exactlyEqual (b, lastBass)) { lastBass = b; lowC = eq::makeLowShelf (sr, 160.0, 0.7071, b); }
    if (const float t = value ("tone"); ! juce::exactlyEqual (t, lastTone)) { lastTone = t; highC = eq::makeHighShelf (sr, 2500.0, 0.7071, t); }
    const bool eqOn = std::abs (lastBass) > 0.01f || std::abs (lastTone) > 0.01f;

    bool locked = slotLock.tryEnter();
    for (int i = 0; i < 2000 && ! locked; ++i) locked = slotLock.tryEnter();
    const juce::ScopeGuard unlock { [&] { if (locked) slotLock.exit(); } };
    auto* s = locked ? slot.get() : nullptr;
    const bool swapped = swapFade.begin();
    smMatch.setTargetValue (s != nullptr && value ("match") > 0.5f ? matchGain : 1.0f);
    if (swapped) smMatch.setCurrentAndTargetValue (smMatch.getTargetValue());
    const int latency = s != nullptr ? juce::jmin (2000, s->getLatency()) : 0, ring = (int) dryLine.size();

    float* L = buffer.getWritePointer (0);
    float* R = outCh > 1 ? buffer.getWritePointer (1) : nullptr;
    const float* inR = inCh > 1 ? buffer.getReadPointer (1) : nullptr;
    float pi = 0, po = 0;
    for (int pos = 0; pos < total; pos += maxBlock)
    {
        const int n = juce::jmin (maxBlock, total - pos);
        for (int i = 0; i < n; ++i)
        {
            const float x = inR != nullptr ? 0.5f * (L[pos + i] + inR[pos + i]) : L[pos + i];
            pi = juce::jmax (pi, std::abs (x));
            inD[(size_t) i] = (double) (x * smIn.getNextValue());
            L[pos + i] = x;
        }
        if (s != nullptr) s->process (inD.data(), outD.data(), n); else std::copy_n (inD.begin(), n, outD.begin());
        for (int i = 0; i < n; ++i)
        {
            dryLine[(size_t) dryPos] = L[pos + i];
            const float dry = dryLine[(size_t) ((dryPos - latency + ring) % ring)];
            if (++dryPos >= ring) dryPos = 0;

            double w = outD[(size_t) i] * smMatch.getNextValue();
            if (eqOn) w = highS.process (highC, lowS.process (lowC, w));
            const float mix = smMix.getNextValue();
            float y = (float) w * mix + dry * (1.0f - mix);
            y = swapFade.process (y * smOut.getNextValue());
            po = juce::jmax (po, std::abs (y));
            L[pos + i] = y;
            if (R != nullptr) R[pos + i] = y;
        }
    }
    peakIn.store (juce::jmax (pi, peakIn.load())); peakOut.store (juce::jmax (po, peakOut.load()));
}

//==============================================================================
void PedalAudioProcessor::getStateInformation (juce::MemoryBlock& destData) { PluginBase::getStateInformation (destData); }

void PedalAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    PluginBase::setStateInformation (data, sizeInBytes);
    const auto path = apvts.state.getProperty ("path").toString();
    if (path.isEmpty()) { clearModel(); return; }
    const juce::File f (path);
    juce::String err;
    if (! f.existsAsFile()) { clearModel(); error = "Nicht gefunden: " + f.getFileName(); modelVersion++; }
    else loadModel (f, err);
    setPath (path);                                                  // auch merken, wenn die Datei gerade fehlt
}

juce::AudioProcessorEditor* PedalAudioProcessor::createEditor() { return new PedalAudioProcessorEditor (*this); }
