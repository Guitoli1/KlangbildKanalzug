#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "ScaledEditor.h"

namespace
{
using APF = juce::AudioParameterFloat;
juce::AudioParameterFloatAttributes fmt (std::function<juce::String (float)> f)
{
    return juce::AudioParameterFloatAttributes().withStringFromValueFunction ([f] (float v, int) { return f (v); })
                                                .withValueFromStringFunction ([] (const juce::String& s) { return s.getFloatValue(); });
}
juce::AudioParameterFloatAttributes dB() { return fmt ([] (float v) { return juce::String (v, 1) + " dB"; }); }
juce::AudioParameterFloatAttributes ms() { return fmt ([] (float v) { return juce::String (juce::roundToInt (v)) + " ms"; }); }
juce::String u8 (const char* s) { return juce::String (juce::CharPointer_UTF8 (s)); }
}

juce::AudioProcessorValueTreeState::ParameterLayout GateAudioProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<APF> (juce::ParameterID { "thr", 1 }, "Schwelle", juce::NormalisableRange<float> (-90.0f, -10.0f, 0.1f), -56.0f, dB()));
    l.add (std::make_unique<APF> (juce::ParameterID { "range", 1 }, "Tiefe", juce::NormalisableRange<float> (-80.0f, 0.0f, 0.1f), -60.0f, dB()));
    l.add (std::make_unique<APF> (juce::ParameterID { "hold", 1 }, "Halten", juce::NormalisableRange<float> (0.0f, 300.0f, 1.0f), 40.0f, ms()));
    juce::NormalisableRange<float> rel (10.0f, 1000.0f, 1.0f);
    rel.setSkewForCentre (150.0f);
    l.add (std::make_unique<APF> (juce::ParameterID { "release", 1 }, "Release", rel, 120.0f, ms()));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "on", 1 }, "Gate an", true));
    return l;
}

const std::vector<GateAudioProcessor::Preset>& GateAudioProcessor::presets()
{
    static const std::vector<Preset> p = {
        { "Standard",                              { { "thr", -56 }, { "range", -60 }, { "hold", 40 },  { "release", 120 } } },
        { "High-Gain \xe2\x80\x93 straff",         { { "thr", -50 }, { "range", -80 }, { "hold", 15 },  { "release", 50 } } },
        { "High-Gain \xe2\x80\x93 Ausklang lassen",{ { "thr", -54 }, { "range", -70 }, { "hold", 80 },  { "release", 400 } } },
        { "Crunch \xe2\x80\x93 sanft",             { { "thr", -60 }, { "range", -24 }, { "hold", 60 },  { "release", 250 } } },
        { "Clean \xe2\x80\x93 nur Brummen weg",    { { "thr", -66 }, { "range", -18 }, { "hold", 100 }, { "release", 500 } } },
        { "Funk \xe2\x80\x93 knackige Pausen",     { { "thr", -48 }, { "range", -80 }, { "hold", 5 },   { "release", 30 } } },
        { "Fuzz \xe2\x80\x93 Rauschen z\xc3\xa4hmen", { { "thr", -54 }, { "range", -40 }, { "hold", 50 },  { "release", 200 } } },
    };
    return p;
}

void GateAudioProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) presets().size()))
        return;
    currentProgram = index;
    for (auto& [id, v] : presets()[(size_t) index].values)
        if (auto* rp = apvts.getParameter (id))
            rp->setValueNotifyingHost (rp->convertTo0to1 (v));
}

const juce::String GateAudioProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, (int) presets().size()) ? u8 (presets()[(size_t) index].name) : juce::String();
}

GateAudioProcessor::GateAudioProcessor()
    : AudioProcessor (BusesProperties().withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "KlangbildGate", createLayout())
{
}

bool GateAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return in == out || (in == juce::AudioChannelSet::mono() && out == juce::AudioChannelSet::stereo());
}

void GateAudioProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    env = 0; gainDb = apvts.getRawParameterValue ("range")->load(); holdLeft = 0; open = false;
    vuState = 0;
    vuCoef = (float) (1.0 - std::exp (-1.0 / (0.01 * sr)));
    hpCoef = (float) std::exp (-2.0 * juce::MathConstants<double>::pi * 60.0 / sr);   // Brummen nicht als Signal werten
    hpState[0] = hpState[1] = 0;
    smOn.reset (sr, 0.02);
    smOn.setCurrentAndTargetValue (apvts.getRawParameterValue ("on")->load() > 0.5f ? 1.0f : 0.0f);
}

void GateAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int inCh = getTotalNumInputChannels(), outCh = juce::jmin (2, getTotalNumOutputChannels());
    if (n == 0 || outCh == 0) return;
    if (inCh == 1 && outCh == 2) buffer.copyFrom (1, 0, buffer, 0, 0, n);

    const float thr = apvts.getRawParameterValue ("thr")->load();
    const float range = apvts.getRawParameterValue ("range")->load();
    const int holdSamples = (int) (apvts.getRawParameterValue ("hold")->load() * 0.001 * sr);
    const float relMs = apvts.getRawParameterValue ("release")->load();
    // dB pro Sample: Öffnen in ca. 0,5 ms, Schließen über die Release-Zeit
    const float openStep = (float) (-range / (0.0005 * sr) + 1e-3);
    const float closeStep = (float) (-range / (relMs * 0.001 * sr) + 1e-4);
    const float envRel = (float) std::exp (-1.0 / (0.012 * sr));
    const float thrLin = juce::Decibels::decibelsToGain (thr), closeLin = juce::Decibels::decibelsToGain (thr - 6.0f);
    smOn.setTargetValue (apvts.getRawParameterValue ("on")->load() > 0.5f ? 1.0f : 0.0f);

    float* c[2] = { buffer.getWritePointer (0), outCh > 1 ? buffer.getWritePointer (1) : nullptr };
    float pk = 0;
    for (int i = 0; i < n; ++i)
    {
        float det = 0;
        for (int k = 0; k < outCh; ++k)
        {
            const float x = c[k][i];
            const float hp = x - hpState[k];
            hpState[k] = hpCoef * hpState[k] + (1.0f - hpCoef) * x;
            det = juce::jmax (det, std::abs (hp));
            pk = juce::jmax (pk, std::abs (x));
            if (k == 0) vuState += (std::abs (x) - vuState) * vuCoef;
        }
        env = det > env ? det : env * envRel;

        if (env > thrLin)              { open = true; holdLeft = holdSamples; }
        else if (env < closeLin)       { if (holdLeft > 0) --holdLeft; else open = false; }
        else if (open && holdLeft > 0) --holdLeft;

        const float target = open ? 0.0f : range;
        if (gainDb < target)      gainDb = juce::jmin (target, gainDb + openStep);
        else if (gainDb > target) gainDb = juce::jmax (target, gainDb - closeStep);

        const float on = smOn.getNextValue();
        const float g = 1.0f + (juce::Decibels::decibelsToGain (gainDb, -100.0f) - 1.0f) * on;
        for (int k = 0; k < outCh; ++k)
            c[k][i] *= g;
    }
    vuIn.store (vuState);
    peakIn.store (juce::jmax (pk, peakIn.load()));
    reductionDb.store (gainDb);
    isOpen.store (open);
}

void GateAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("program", currentProgram, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void GateAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;
    auto tree = juce::ValueTree::fromXml (*xml);
    currentProgram = juce::jlimit (0, getNumPrograms() - 1, (int) tree.getProperty ("program", 0));
    apvts.replaceState (tree);
}

juce::AudioProcessorEditor* GateAudioProcessor::createEditor()
{
#ifdef KB_EMBEDDED
    return new GateAudioProcessorEditor (*this);
#else
    return new kb::ScaledEditor (*this, new GateAudioProcessorEditor (*this));
#endif
}

#ifndef KB_EMBEDDED
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new GateAudioProcessor(); }
#endif
