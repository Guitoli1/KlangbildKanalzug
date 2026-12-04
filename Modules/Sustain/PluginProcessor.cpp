#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "ScaledEditor.h"

namespace
{
using APF = juce::AudioParameterFloat;
using Attr = juce::AudioParameterFloatAttributes;
juce::String u8 (const char* s) { return juce::String (juce::CharPointer_UTF8 (s)); }
Attr withText (std::function<juce::String (float)> f)
{
    return Attr().withStringFromValueFunction ([f] (float v, int) { return f (v); })
                 .withValueFromStringFunction ([] (const juce::String& s) { return s.getFloatValue(); });
}
Attr pc() { return withText ([] (float v) { return juce::String (juce::roundToInt (v)) + " %"; }); }
Attr db() { return withText ([] (float v) { return (v > 0 ? "+" : "") + juce::String (v, 1) + " dB"; }); }
Attr ms() { return withText ([] (float v) { return juce::String (v, v < 10 ? 1 : 0) + " ms"; }); }
}

juce::AudioProcessorValueTreeState::ParameterLayout SustainAudioProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<APF> (juce::ParameterID { "sustain", 1 }, "Sustain", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f, pc()));
    l.add (std::make_unique<APF> (juce::ParameterID { "level", 1 }, "Pegel", juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f, db()));
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "mode", 1 }, "Charakter",
        juce::StringArray { "Klassisch", "Weich", "Klar" }, 0));
    l.add (std::make_unique<APF> (juce::ParameterID { "attack", 1 }, "Attack", juce::NormalisableRange<float> (0.5f, 50.0f, 0.1f, 0.4f), 4.0f, ms()));
    l.add (std::make_unique<APF> (juce::ParameterID { "release", 1 }, "Release", juce::NormalisableRange<float> (40.0f, 1200.0f, 1.0f, 0.4f), 250.0f, ms()));
    l.add (std::make_unique<APF> (juce::ParameterID { "tone", 1 }, u8 ("H\xc3\xb6hen"), juce::NormalisableRange<float> (-6.0f, 6.0f, 0.1f), 0.0f, db()));
    l.add (std::make_unique<APF> (juce::ParameterID { "blend", 1 }, "Blend", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f, pc()));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "on", 1 }, "Sustain an", true));
    return l;
}

const std::vector<SustainAudioProcessor::Preset>& SustainAudioProcessor::presets()
{
    auto P = [] (const char* n, float s, float lv, int m, float a, float r, float t, float b)
    {
        return Preset { n, { { "sustain", s }, { "level", lv }, { "mode", (float) m }, { "attack", a }, { "release", r }, { "tone", t }, { "blend", b } } };
    };
    static const std::vector<Preset> p = {
        P ("Standard",                                     50, 0, 0, 4,   250, 0,    100),
        P ("Funk \xe2\x80\x93 Chicken-Picking",            70, 0, 0, 1.5f, 180, 1.5f, 100),
        P ("Country \xe2\x80\x93 Twang",                   60, 0, 0, 6,   200, 2,    100),
        P ("Clean \xe2\x80\x93 Akkorde glatt",             45, 0, 1, 8,   350, 0,    100),
        P ("Solo \xe2\x80\x93 langes Sustain",             85, 0, 0, 10,  500, -1,   100),
        P ("Parallel \xe2\x80\x93 Anschlag bleibt",        80, 0, 0, 2,   250, 0,    50),
        P ("Bass \xe2\x80\x93 gleichm\xc3\xa4\xc3\x9fig",  55, 0, 2, 15,  300, 0,    100),
        P ("Akustik \xe2\x80\x93 dezent",                  35, 0, 2, 10,  300, 0.5f, 100),
        P ("Vor dem Amp \xe2\x80\x93 mehr Zerre",          65, 4, 0, 4,   250, 1,    100),
    };
    return p;
}

void SustainAudioProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) presets().size()))
        return;
    currentProgram = index;
    for (auto& [id, value] : presets()[(size_t) index].values)
        if (auto* param = apvts.getParameter (id))
            param->setValueNotifyingHost (param->convertTo0to1 (value));
}

const juce::String SustainAudioProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, (int) presets().size()) ? u8 (presets()[(size_t) index].name) : juce::String();
}

SustainAudioProcessor::SustainAudioProcessor()
    : AudioProcessor (BusesProperties().withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "KlangbildSustain", createLayout())
{
}

bool SustainAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return in == out || (in == juce::AudioChannelSet::mono() && out == juce::AudioChannelSet::stereo());
}

void SustainAudioProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    env = 0;
    lastMode = -1; lastTone = -100;
    for (auto* s : { &smBlend, &smLevel, &smTone, &smOn }) s->reset (sr, 0.03);
    smBlend.setCurrentAndTargetValue (apvts.getRawParameterValue ("blend")->load() * 0.01f);
    smLevel.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("level")->load()));
    smTone.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("tone")->load()) - 1.0f);
    smOn.setCurrentAndTargetValue (apvts.getRawParameterValue ("on")->load() > 0.5f ? 1.0f : 0.0f);
    vuCoef = (float) (1.0 - std::exp (-1.0 / (0.01 * sr)));
    vuState = 0;
}

void SustainAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int inCh = getTotalNumInputChannels(), outCh = juce::jmin (2, getTotalNumOutputChannels());
    if (n == 0 || outCh == 0) return;
    if (inCh == 1 && outCh == 2) buffer.copyFrom (1, 0, buffer, 0, 0, n);

    const int mode = juce::jlimit (0, 2, (int) apvts.getRawParameterValue ("mode")->load());
    if (mode != lastMode)
    {
        // Klassisch: OTA-Pedal mit weichen Höhen; Weich: etwas offener; Klar: volle Bandbreite
        for (auto& f : colorLp) f.set (sr, mode == 0 ? 7500.0 : (mode == 1 ? 12000.0 : 22000.0));
        for (auto& f : toneLp) f.set (sr, 2500.0);
        lastMode = mode;
    }
    const auto ch = characters[(size_t) mode];
    const float s = apvts.getRawParameterValue ("sustain")->load() * 0.01f;
    const float thr = -10.0f - 34.0f * s;                     // Schwelle in dBFS (DI-Pegel)
    // Pegelausgleich: so viel, wie ein typisches Gitarrensignal (Spitzen −16 dBFS) reduziert wird
    auto grAt = [&] (float lev)
    {
        const float over = lev - thr;
        if (over > ch.knee * 0.5f) return over * (1.0f - 1.0f / ch.ratio);
        if (over > -ch.knee * 0.5f) { const float k = over + ch.knee * 0.5f; return (1.0f - 1.0f / ch.ratio) * k * k / (2.0f * ch.knee); }
        return 0.0f;
    };
    const float makeup = grAt (-16.0f) * ch.makeupFactor * (1.0f + 0.6f * juce::jmax (0.0f, s - 0.5f));
    const double att = apvts.getRawParameterValue ("attack")->load() * 0.001;
    const double rel = apvts.getRawParameterValue ("release")->load() * 0.001;
    attCoef = 1.0 - std::exp (-1.0 / (att * sr));
    relCoef = 1.0 - std::exp (-1.0 / (rel * sr));
    smBlend.setTargetValue (apvts.getRawParameterValue ("blend")->load() * 0.01f);
    smLevel.setTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("level")->load() + makeup));
    smTone.setTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("tone")->load()) - 1.0f);
    smOn.setTargetValue (apvts.getRawParameterValue ("on")->load() > 0.5f ? 1.0f : 0.0f);

    float* c[2] = { buffer.getWritePointer (0), outCh > 1 ? buffer.getWritePointer (1) : nullptr };
    float pk = 0, grShown = 0;
    for (int i = 0; i < n; ++i)
    {
        const float xl = c[0][i], xr = c[1] != nullptr ? c[1][i] : xl;
        const double det = juce::jmax (std::abs (xl), std::abs (xr));
        env += (det - env) * (det > env ? attCoef : relCoef);
        // weiches Knie
        const float lev = juce::Decibels::gainToDecibels ((float) env, -120.0f);
        const float over = lev - thr;
        float gr = 0;
        if (over > ch.knee * 0.5f) gr = over * (1.0f - 1.0f / ch.ratio);
        else if (over > -ch.knee * 0.5f) { const float k = over + ch.knee * 0.5f; gr = (1.0f - 1.0f / ch.ratio) * k * k / (2.0f * ch.knee); }
        grShown = juce::jmax (grShown, gr);
        const float g = juce::Decibels::decibelsToGain (-gr) * smLevel.getNextValue();
        const float bl = smBlend.getNextValue(), tn = smTone.getNextValue(), on = smOn.getNextValue();
        for (int k = 0; k < outCh; ++k)
        {
            if (c[k] == nullptr) continue;
            const float x = c[k][i];
            float y = x * g;
            if (mode == 0) y = std::tanh (1.3f * y) / 1.3f;                         // OTA-Sättigung
            y = colorLp[(size_t) k].lp (y);
            y += tn * (y - toneLp[(size_t) k].lp (y));                               // Höhen ab 2,5 kHz
            const float wet = x + (y - x) * bl;
            const float out = x + (wet - x) * on;
            c[k][i] = out;
            pk = juce::jmax (pk, std::abs (out));
            if (k == 0) vuState += (std::abs (out) - vuState) * vuCoef;
        }
    }
    grDb.store (apvts.getRawParameterValue ("on")->load() > 0.5f ? grShown : 0.0f);
    vuOut.store (vuState);
    peakOut.store (juce::jmax (pk, peakOut.load()));
}

void SustainAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("program", currentProgram, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void SustainAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;
    auto tree = juce::ValueTree::fromXml (*xml);
    currentProgram = juce::jlimit (0, getNumPrograms() - 1, (int) tree.getProperty ("program", 0));
    apvts.replaceState (tree);
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            rp->setValueNotifyingHost (rp->convertTo0to1 (rp->convertFrom0to1 (rp->getValue())));
}

juce::AudioProcessorEditor* SustainAudioProcessor::createEditor()
{
#ifdef KB_EMBEDDED
    return new SustainAudioProcessorEditor (*this);
#else
    return new kb::ScaledEditor (*this, new SustainAudioProcessorEditor (*this));
#endif
}

#ifndef KB_EMBEDDED
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SustainAudioProcessor(); }
#endif
