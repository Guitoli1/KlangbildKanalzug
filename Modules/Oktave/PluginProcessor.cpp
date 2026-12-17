#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "ScaledEditor.h"

namespace
{
using APF = juce::AudioParameterFloat;
juce::String u8 (const char* s) { return juce::String (juce::CharPointer_UTF8 (s)); }
juce::AudioParameterFloatAttributes fmt (std::function<juce::String (float)> f)
{
    return juce::AudioParameterFloatAttributes().withStringFromValueFunction ([f] (float v, int) { return f (v); })
                                                .withValueFromStringFunction ([] (const juce::String& s) { return s.getFloatValue(); });
}
juce::AudioParameterFloatAttributes pc() { return fmt ([] (float v) { return juce::String (juce::roundToInt (v)) + " %"; }); }
float lvlGain (float pct) { return pct <= 0.0f ? 0.0f : std::pow (pct * 0.01f, 1.6f) * 1.4f; }   // Regelweg wie ein Audio-Poti
}

juce::AudioProcessorValueTreeState::ParameterLayout OktaveAudioProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    auto pct = [&l] (const char* id, const char* name, float def)
    { l.add (std::make_unique<APF> (juce::ParameterID { id, 1 }, u8 (name), juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), def, pc())); };
    pct ("down1", "Oktave tief", 60.0f);
    pct ("down2", "Zwei Oktaven tief", 0.0f);
    pct ("up1", "Oktave hoch", 0.0f);
    pct ("fifth", "Quinte", 0.0f);
    pct ("dry", "Direkt", 75.0f);
    pct ("tone", "Ton", 55.0f);
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "analog", 1 }, "Analog (Einzeltöne)", false));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "fourth", 1 }, "Quarte statt Quinte", false));
    l.add (std::make_unique<APF> (juce::ParameterID { "out", 1 }, "Ausgang", juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f,
                                  fmt ([] (float v) { return (v > 0 ? "+" : "") + juce::String (v, 1) + " dB"; })));
    return l;
}

const std::vector<OktaveAudioProcessor::Preset>& OktaveAudioProcessor::presets()
{
    auto P = [] (const char* n, float d1, float d2, float u1, float fi, float dry, float tone, bool an, bool fo, float out)
    {
        return Preset { n, { { "down1", d1 }, { "down2", d2 }, { "up1", u1 }, { "fifth", fi }, { "dry", dry }, { "tone", tone },
                             { "analog", an ? 1.0f : 0.0f }, { "fourth", fo ? 1.0f : 0.0f }, { "out", out } } };
    };
    //                                                    tief  2tief hoch quint direkt ton analog quarte out
    static const std::vector<Preset> p = {
        P ("Standard \xe2\x80\x93 Oktave tief",                 60, 0,  0,  0,  75, 55, false, false, 0),
        P ("Fundament \xe2\x80\x93 Bass-Linie mitspielen",      75, 20, 0,  0,  70, 40, true,  false, 0),
        P ("Synth-Bass \xe2\x80\x93 zwei Oktaven",              55, 70, 0,  0,  25, 35, true,  false, 0),
        P ("Octavia \xe2\x80\x93 Oktave hoch (Hendrix)",        0,  0,  75, 0,  65, 70, true,  false, 0),
        P ("12-saitig \xe2\x80\x93 Akkorde mit Oktave hoch",    0,  0,  45, 0,  90, 65, false, false, -1),
        P ("Orgel \xe2\x80\x93 tief und hoch",                  55, 0,  45, 0,  70, 50, false, false, -1),
        P ("Power-Akkord \xe2\x80\x93 Quinte und Oktave tief",  50, 0,  0,  55, 75, 50, false, false, -1),
        P ("Harmonie \xe2\x80\x93 Quarte dazu",                 0,  0,  0,  60, 85, 60, false, true,  -1),
        P ("Glocken \xe2\x80\x93 Oktave hoch und Quinte",       0,  0,  55, 45, 70, 80, false, false, -1),
        P ("Nur Effekt \xe2\x80\x93 Oktave tief solo",          80, 0,  0,  0,  0,  45, false, false, 2),
    };
    return p;
}

void OktaveAudioProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) presets().size()))
        return;
    currentProgram = index;
    for (auto& [id, v] : presets()[(size_t) index].values)
        if (auto* rp = apvts.getParameter (id))
            rp->setValueNotifyingHost (rp->convertTo0to1 (v));
}

const juce::String OktaveAudioProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, (int) presets().size()) ? u8 (presets()[(size_t) index].name) : juce::String();
}

OktaveAudioProcessor::OktaveAudioProcessor()
    : AudioProcessor (BusesProperties().withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "KlangbildOktave", createLayout())
{
}

bool OktaveAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return in == out || (in == juce::AudioChannelSet::mono() && out == juce::AudioChannelSet::stereo());
}

void OktaveAudioProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    analogOct.prepare (sr);
    shDown1.prepare (sr, 60.0);
    shDown2.prepare (sr, 80.0);
    shUp1.prepare (sr, 36.0);
    shFifth.prepare (sr, 40.0);
    subHp.set (sr, 28.0, 0.707, true);
    toneA.reset(); toneB.reset(); subHp.reset();
    lastTone = -1;
    auto pv = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    for (auto* s : { &smD1, &smD2, &smU1, &smFi, &smDry, &smOut, &smAnalog })
        s->reset (sr, 0.04);
    smD1.setCurrentAndTargetValue (lvlGain (pv ("down1")));
    smD2.setCurrentAndTargetValue (lvlGain (pv ("down2")));
    smU1.setCurrentAndTargetValue (lvlGain (pv ("up1")));
    smFi.setCurrentAndTargetValue (lvlGain (pv ("fifth")));
    smDry.setCurrentAndTargetValue (lvlGain (pv ("dry")) / 1.4f);
    smOut.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (pv ("out")));
    smAnalog.setCurrentAndTargetValue (pv ("analog") > 0.5f ? 1.0f : 0.0f);
    lvlCoef = (float) (1.0 - std::exp (-1.0 / (0.03 * sr)));
    lvl = {};
}

void OktaveAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int inCh = getTotalNumInputChannels(), outCh = juce::jmin (2, getTotalNumOutputChannels());
    if (n == 0 || outCh == 0) return;
    if (inCh == 1 && outCh == 2) buffer.copyFrom (1, 0, buffer, 0, 0, n);

    auto pv = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    const double toneHz = 900.0 * std::pow (14.0, pv ("tone") * 0.01);     // 0,9 … 12,6 kHz
    if (std::abs (toneHz - lastTone) > 1.0)
    {
        lastTone = toneHz;
        toneA.set (sr, toneHz, 0.6, false);
        toneB.set (sr, toneHz * 1.4, 0.6, false);
    }
    smD1.setTargetValue (lvlGain (pv ("down1")));
    smD2.setTargetValue (lvlGain (pv ("down2")));
    smU1.setTargetValue (lvlGain (pv ("up1")));
    smFi.setTargetValue (lvlGain (pv ("fifth")));
    smDry.setTargetValue (lvlGain (pv ("dry")) / 1.4f);
    smOut.setTargetValue (juce::Decibels::decibelsToGain (pv ("out")));
    smAnalog.setTargetValue (pv ("analog") > 0.5f ? 1.0f : 0.0f);
    const double fifthRatio = pv ("fourth") > 0.5f ? std::pow (2.0, 5.0 / 12.0) : std::pow (2.0, 7.0 / 12.0);

    float* ch[2] = { buffer.getWritePointer (0), outCh > 1 ? buffer.getWritePointer (1) : nullptr };
    for (int i = 0; i < n; ++i)
    {
        const float xl = ch[0][i], xr = ch[1] != nullptr ? ch[1][i] : xl;
        const float xm = 0.5f * (xl + xr);
        const float g1 = smD1.getNextValue(), g2 = smD2.getNextValue(), gu = smU1.getNextValue(), gf = smFi.getNextValue();
        const float dry = smDry.getNextValue(), og = smOut.getNextValue(), an = smAnalog.getNextValue();

        // beide Welten laufen mit, damit das Umschalten weich blendet
        float aD1 = 0, aD2 = 0, aU1 = 0;
        analogOct.process (xm, aD1, aD2, aU1);
        const float pD1 = shDown1.process (xm, 0.5), pD2 = shDown2.process (xm, 0.25), pU1 = shUp1.process (xm, 2.0);
        const float d1 = pD1 + (aD1 - pD1) * an, d2 = pD2 + (aD2 - pD2) * an, u1 = pU1 + (aU1 - pU1) * an;
        const float fi = shFifth.process (xm, fifthRatio);

        float wet = subHp.process (g1 * d1 + g2 * d2) + gu * u1 + gf * fi;
        wet = toneB.process (toneA.process (wet));

        const float v[5] = { g2 * d2, g1 * d1, dry * xm, gf * fi, gu * u1 };
        for (int k = 0; k < 5; ++k) lvl[(size_t) k] += (std::abs (v[k]) - lvl[(size_t) k]) * lvlCoef;

        ch[0][i] = (xl * dry + wet) * og;
        if (ch[1] != nullptr) ch[1][i] = (xr * dry + wet) * og;
    }
    for (int k = 0; k < 5; ++k) voiceLevel[(size_t) k].store (lvl[(size_t) k]);
}

void OktaveAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("program", currentProgram, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void OktaveAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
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

juce::AudioProcessorEditor* OktaveAudioProcessor::createEditor()
{
#ifdef KB_EMBEDDED
    return new OktaveAudioProcessorEditor (*this);
#else
    return new kb::ScaledEditor (*this, new OktaveAudioProcessorEditor (*this));
#endif
}

#ifndef KB_EMBEDDED
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new OktaveAudioProcessor(); }
#endif
