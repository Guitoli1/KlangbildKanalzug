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
}

juce::AudioProcessorValueTreeState::ParameterLayout PhaserAudioProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "stages", 1 }, "Stufen",
        juce::StringArray { "4 Stufen", "6 Stufen", "8 Stufen", "12 Stufen" }, 0));
    l.add (std::make_unique<APF> (juce::ParameterID { "speed", 1 }, "Geschwindigkeit", juce::NormalisableRange<float> (0.05f, 10.0f, 0.01f, 0.4f), 0.5f,
        withText ([] (float v) { return juce::String (v, 2) + " Hz"; })));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "sync", 1 }, "Sync", false));
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "division", 1 }, "Notenwert",
        juce::StringArray { "2 Takte", "1 Takt", "1/2", "1/4", "1/8", "1/16" }, 2));
    l.add (std::make_unique<APF> (juce::ParameterID { "depth", 1 }, "Tiefe", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f, pc()));
    l.add (std::make_unique<APF> (juce::ParameterID { "manual", 1 }, "Mitte", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f, pc()));
    l.add (std::make_unique<APF> (juce::ParameterID { "feedback", 1 }, "Resonanz", juce::NormalisableRange<float> (-90.0f, 90.0f, 0.1f), 0.0f, pc()));
    l.add (std::make_unique<APF> (juce::ParameterID { "mix", 1 }, "Mix", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f, pc()));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "stereo", 1 }, "Stereo", true));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "vintage", 1 }, "Vintage", true));
    l.add (std::make_unique<APF> (juce::ParameterID { "out", 1 }, "Ausgang", juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f,
        withText ([] (float v) { return (v > 0 ? "+" : "") + juce::String (v, 1) + " dB"; })));
    return l;
}

const std::vector<PhaserAudioProcessor::Preset>& PhaserAudioProcessor::presets()
{
    //                       stufen speed sync div depth mitte reso mix stereo vintage out
    auto P = [] (const char* n, int m, float sp, bool sy, int dv, float de, float ma, float fb, float mi, bool st, bool vi, float out)
    {
        return Preset { n, { { "stages", (float) m }, { "speed", sp }, { "sync", sy ? 1.0f : 0.0f }, { "division", (float) dv }, { "depth", de },
                             { "manual", ma }, { "feedback", fb }, { "mix", mi }, { "stereo", st ? 1.0f : 0.0f }, { "vintage", vi ? 1.0f : 0.0f }, { "out", out } } };
    };
    static const std::vector<Preset> p = {
        P ("Standard",                                     0, 0.5f,  false, 3, 60, 50, 0,   50, false, true,  0),
        P ("Script \xe2\x80\x93 70er Funk",                0, 0.45f, false, 3, 65, 45, 0,   50, false, true,  0),
        P ("Block \xe2\x80\x93 mit Resonanz",              0, 0.7f,  false, 3, 70, 50, 45,  50, false, true,  -1),
        P ("Rhythmus \xe2\x80\x93 im Takt (1/4)",          0, 1.0f,  true,  3, 60, 50, 25,  50, false, true,  -0.5f),
        P ("Clean \xe2\x80\x93 langsam & breit",           1, 0.2f,  false, 3, 70, 50, 20,  50, true,  true,  0),
        P ("Rhodes \xe2\x80\x93 Stereo-Phaser",            1, 0.35f, false, 3, 55, 55, 15,  45, true,  false, 0),
        P ("Tief \xe2\x80\x93 8 Stufen singend",           2, 0.3f,  false, 3, 75, 45, 60,  50, true,  true,  -1),
        P ("Jet \xe2\x80\x93 12 Stufen",                   3, 0.15f, false, 3, 85, 50, 70,  50, true,  false, -1.5f),
        P ("Wobble \xe2\x80\x93 schnell",                  0, 5.5f,  false, 3, 45, 55, 30,  50, false, true,  0),
        P ("Bass-Phaser",                                  1, 0.4f,  false, 3, 55, 35, 20,  40, false, true,  0),
    };
    return p;
}

void PhaserAudioProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) presets().size()))
        return;
    currentProgram = index;
    for (auto& [id, value] : presets()[(size_t) index].values)
        if (auto* param = apvts.getParameter (id))
            param->setValueNotifyingHost (param->convertTo0to1 (value));
}

const juce::String PhaserAudioProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, (int) presets().size()) ? u8 (presets()[(size_t) index].name) : juce::String();
}

PhaserAudioProcessor::PhaserAudioProcessor()
    : AudioProcessor (BusesProperties().withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "KlangbildPhaser", createLayout())
{
}

bool PhaserAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return in == out || (in == juce::AudioChannelSet::mono() && out == juce::AudioChannelSet::stereo());
}

void PhaserAudioProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    for (auto& c : chains) c.reset();
    for (auto& f : vintageLp) { f.set (sr, 11000.0); f.reset(); }
    for (auto* s : { &smDepth, &smManual, &smFb, &smMix, &smOut, &smStereo })
        s->reset (sr, 0.05);
    smDepth.setCurrentAndTargetValue (apvts.getRawParameterValue ("depth")->load() * 0.01f);
    smManual.setCurrentAndTargetValue (apvts.getRawParameterValue ("manual")->load() * 0.01f);
    smFb.setCurrentAndTargetValue (apvts.getRawParameterValue ("feedback")->load() * 0.01f);
    smMix.setCurrentAndTargetValue (apvts.getRawParameterValue ("mix")->load() * 0.01f);
    smOut.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("out")->load()));
    smStereo.setCurrentAndTargetValue (apvts.getRawParameterValue ("stereo")->load() > 0.5f ? 1.0f : 0.0f);
    vuCoef = (float) (1.0 - std::exp (-1.0 / (0.01 * sr)));
    vuState = 0;
    phase = 0;
}

void PhaserAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int inCh = getTotalNumInputChannels(), outCh = juce::jmin (2, getTotalNumOutputChannels());
    if (n == 0 || outCh == 0) return;
    if (inCh == 1 && outCh == 2) buffer.copyFrom (1, 0, buffer, 0, 0, n);

    const int stages = phaser::stageCounts[(size_t) juce::jlimit (0, 3, (int) apvts.getRawParameterValue ("stages")->load())];
    const bool vintage = apvts.getRawParameterValue ("vintage")->load() > 0.5f;

    // Geschwindigkeit: frei oder im Songtempo
    const bool sync = apvts.getRawParameterValue ("sync")->load() > 0.5f;
    const double bpc = beatsPerCycle[(size_t) juce::jlimit (0, 5, (int) apvts.getRawParameterValue ("division")->load())];
    double rate = apvts.getRawParameterValue ("speed")->load();
    if (sync)
    {
        double bpm = 120.0;
        if (auto* ph = getPlayHead())
            if (auto pos = ph->getPosition())
            {
                if (auto b = pos->getBpm()) bpm = *b;
                if (pos->getIsPlaying())
                    if (auto ppq = pos->getPpqPosition())
                    {
                        const double target = std::fmod (*ppq / bpc, 1.0);
                        double diff = target - phase;
                        diff -= std::round (diff);
                        if (std::abs (diff) > 0.02) phase = target; else phase += diff * 0.1;
                    }
            }
        rate = bpm / 60.0 / bpc;
    }
    currentRateHz.store ((float) rate);
    const double inc = rate / sr;

    smDepth.setTargetValue (apvts.getRawParameterValue ("depth")->load() * 0.01f);
    smManual.setTargetValue (apvts.getRawParameterValue ("manual")->load() * 0.01f);
    smFb.setTargetValue (apvts.getRawParameterValue ("feedback")->load() * 0.01f);
    smMix.setTargetValue (apvts.getRawParameterValue ("mix")->load() * 0.01f);
    smOut.setTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("out")->load()));
    smStereo.setTargetValue (apvts.getRawParameterValue ("stereo")->load() > 0.5f ? 1.0f : 0.0f);

    float* ch[2] = { buffer.getWritePointer (0), outCh > 1 ? buffer.getWritePointer (1) : nullptr };
    float pk = 0;
    double shownFc = 500, shownLfo = 0;
    // Pegelausgleich: mehr Stufen und Resonanz machen die Kerben tiefer und den Klang etwas leiser
    for (int i = 0; i < n; ++i)
    {
        const float depth = smDepth.getNextValue(), man = smManual.getNextValue(), fb = smFb.getNextValue();
        const float mix = smMix.getNextValue(), og = smOut.getNextValue(), st = smStereo.getNextValue();
        phase += inc;
        if (phase >= 1.0) phase -= 1.0;

        for (int c = 0; c < outCh; ++c)
        {
            if (ch[c] == nullptr) continue;
            auto& chain = chains[(size_t) c];
            const float x = ch[c][i];
            // rechter Kanal: LFO um eine Viertelperiode versetzt (Stereo)
            const double lfo = phaser::sine (phase + (c == 1 ? 0.25 * st : 0.0));
            const double fc = phaser::centreHz (man + 0.5 * depth * lfo);
            const float a = phaser::apCoef (fc, sr);
            float in = x + 0.9f * fb * chain.last;
            if (vintage) in = phaser::vintageSat (in);
            float wet = chain.process (in, a, stages);
            if (vintage) wet = vintageLp[(size_t) c].process (wet);
            const float y = (x * (1.0f - mix) + wet * mix) * og * (1.0f + 0.6f * mix + 0.1f * mix * std::abs (fb));
            ch[c][i] = y;
            pk = juce::jmax (pk, std::abs (y));
            if (c == 0)
            {
                vuState += (std::abs (y) - vuState) * vuCoef;
                shownFc = fc; shownLfo = lfo;
            }
        }
    }
    lfoView.store ((float) shownLfo);
    centreHzView.store ((float) shownFc);
    vuOut.store (vuState);
    peakOut.store (juce::jmax (pk, peakOut.load()));
}

void PhaserAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("program", currentProgram, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void PhaserAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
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

juce::AudioProcessorEditor* PhaserAudioProcessor::createEditor()
{
#ifdef KB_EMBEDDED
    return new PhaserAudioProcessorEditor (*this);
#else
    return new kb::ScaledEditor (*this, new PhaserAudioProcessorEditor (*this));
#endif
}

#ifndef KB_EMBEDDED
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PhaserAudioProcessor(); }
#endif
