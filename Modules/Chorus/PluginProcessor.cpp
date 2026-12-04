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
constexpr double maxDelayMs = 40.0;
}

juce::AudioProcessorValueTreeState::ParameterLayout ChorusAudioProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "mode", 1 }, "Modus",
        juce::StringArray { "Chorus", "Ensemble", "Vibrato", "Flanger" }, 0));
    l.add (std::make_unique<APF> (juce::ParameterID { "speed", 1 }, "Geschwindigkeit", juce::NormalisableRange<float> (0.05f, 10.0f, 0.01f, 0.4f), 0.8f,
        withText ([] (float v) { return juce::String (v, 2) + " Hz"; })));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "sync", 1 }, "Sync", false));
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "division", 1 }, "Notenwert",
        juce::StringArray { "2 Takte", "1 Takt", "1/2", "1/4", "1/8", "1/16" }, 2));
    l.add (std::make_unique<APF> (juce::ParameterID { "depth", 1 }, "Tiefe", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f, pc()));
    l.add (std::make_unique<APF> (juce::ParameterID { "manual", 1 }, "Mitte", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 40.0f, pc()));
    l.add (std::make_unique<APF> (juce::ParameterID { "feedback", 1 }, u8 ("R\xc3\xbc" "ckkopplung"), juce::NormalisableRange<float> (-95.0f, 95.0f, 0.1f), 0.0f, pc()));
    l.add (std::make_unique<APF> (juce::ParameterID { "mix", 1 }, "Mix", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f, pc()));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "stereo", 1 }, "Stereo", true));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "bbd", 1 }, "Eimerkette (BBD)", true));
    l.add (std::make_unique<APF> (juce::ParameterID { "out", 1 }, "Ausgang", juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f,
        withText ([] (float v) { return (v > 0 ? "+" : "") + juce::String (v, 1) + " dB"; })));
    return l;
}

const std::vector<ChorusAudioProcessor::Preset>& ChorusAudioProcessor::presets()
{
    //                        mode  speed sync div depth manual fb mix stereo bbd out
    auto P = [] (const char* n, int m, float sp, bool sy, int dv, float de, float ma, float fb, float mi, bool st, bool bb, float out)
    {
        return Preset { n, { { "mode", (float) m }, { "speed", sp }, { "sync", sy ? 1.0f : 0.0f }, { "division", (float) dv }, { "depth", de },
                             { "manual", ma }, { "feedback", fb }, { "mix", mi }, { "stereo", st ? 1.0f : 0.0f }, { "bbd", bb ? 1.0f : 0.0f }, { "out", out } } };
    };
    static const std::vector<Preset> p = {
        P ("Standard",                                0, 0.8f,  false, 2, 50, 40, 0,   50,  true,  true,  0),
        P ("Chorus \xe2\x80\x93 80er breit",          0, 0.7f,  false, 2, 75, 50, 10,  55,  true,  true,  -0.5f),
        P ("Chorus \xe2\x80\x93 dezent & warm",       0, 0.45f, false, 2, 35, 35, 0,   35,  true,  true,  0),
        P ("Chorus \xe2\x80\x93 Clean-Funk",          0, 1.6f,  false, 2, 45, 30, 0,   45,  false, true,  0),
        P ("Ensemble \xe2\x80\x93 Streicher-Breite",  1, 0.6f,  false, 2, 55, 50, 0,   55,  true,  true,  -0.5f),
        P ("Vibrato \xe2\x80\x93 leiernd",            2, 5.0f,  false, 2, 30, 30, 0,   100, false, true,  0),
        P ("Flanger \xe2\x80\x93 Jet langsam",        3, 0.12f, false, 2, 80, 35, 70,  50,  true,  true,  -1.5f),
        P ("Flanger \xe2\x80\x93 metallisch",         3, 0.3f,  false, 2, 60, 20, -80, 50,  true,  false, -2),
        P ("Flanger \xe2\x80\x93 Funk-Sweep",         3, 0.6f,  false, 2, 55, 45, 40,  50,  false, true,  -1),
        P ("Bass-Chorus",                             0, 0.6f,  false, 2, 30, 45, 0,   35,  false, true,  0),
        P ("Im Takt \xe2\x80\x93 Flanger \xc3\xbc" "ber 1 Takt", 3, 0.5f, true, 1, 70, 35, 55, 50, true, true, -1.5f),
    };
    return p;
}

void ChorusAudioProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) presets().size()))
        return;
    currentProgram = index;
    for (auto& [id, value] : presets()[(size_t) index].values)
        if (auto* param = apvts.getParameter (id))
            param->setValueNotifyingHost (param->convertTo0to1 (value));
}

const juce::String ChorusAudioProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, (int) presets().size()) ? u8 (presets()[(size_t) index].name) : juce::String();
}

ChorusAudioProcessor::ChorusAudioProcessor()
    : AudioProcessor (BusesProperties().withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "KlangbildChorus", createLayout())
{
}

bool ChorusAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return in == out || (in == juce::AudioChannelSet::mono() && out == juce::AudioChannelSet::stereo());
}

void ChorusAudioProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    for (auto& l : lines) l.prepare ((int) (maxDelayMs * 0.001 * sr) + 16);
    for (auto& f : bbdLp) f.reset();
    for (auto& f : bbdLp2) f.reset();
    fbState = { 0, 0 };
    lastMode = -1;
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

void ChorusAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int inCh = getTotalNumInputChannels(), outCh = juce::jmin (2, getTotalNumOutputChannels());
    if (n == 0 || outCh == 0) return;
    if (inCh == 1 && outCh == 2) buffer.copyFrom (1, 0, buffer, 0, 0, n);

    const int mode = juce::jlimit (0, 3, (int) apvts.getRawParameterValue ("mode")->load());
    const bool bbd = apvts.getRawParameterValue ("bbd")->load() > 0.5f;
    if (mode != lastMode || bbd != lastBbd)
    {
        // Bandbreite der Eimerkette: Chorus-Chips dunkler als Flanger-Chips
        const double f = bbd ? (mode == chorus::flanger ? 9000.0 : 6500.0) : 20000.0;
        for (auto& lp : bbdLp) lp.set (sr, f);
        for (auto& lp : bbdLp2) lp.set (sr, bbd ? f * 1.3 : 20000.0);
        lastMode = mode; lastBbd = bbd;
    }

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
    smMix.setTargetValue (mode == chorus::vibrato ? 1.0f : apvts.getRawParameterValue ("mix")->load() * 0.01f);
    smOut.setTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("out")->load()));
    smStereo.setTargetValue (apvts.getRawParameterValue ("stereo")->load() > 0.5f ? 1.0f : 0.0f);

    float* ch[2] = { buffer.getWritePointer (0), outCh > 1 ? buffer.getWritePointer (1) : nullptr };
    const double msToS = 0.001 * sr;
    float pk = 0;
    double shownD = 0, shownDepth = 0, shownLfo = 0;
    for (int i = 0; i < n; ++i)
    {
        const float depth = smDepth.getNextValue(), man = smManual.getNextValue(), fbRaw = smFb.getNextValue();
        const float mix = smMix.getNextValue(), og = smOut.getNextValue(), st = smStereo.getNextValue();
        phase += inc;
        if (phase >= 1.0) phase -= 1.0;
        const float dryG = std::cos (mix * juce::MathConstants<float>::halfPi), wetG = std::sin (mix * juce::MathConstants<float>::halfPi);

        for (int c = 0; c < outCh; ++c)
        {
            if (ch[c] == nullptr) continue;
            auto& line = lines[(size_t) c];
            const float x = ch[c][i];
            // rechter Kanal: LFO um eine Viertelperiode versetzt (Stereo)
            const double ph = phase + (c == 1 ? 0.25 * st : 0.0);
            float wet = 0;
            double d = 0, dep = 0, lfo = 0;
            switch (mode)
            {
                case chorus::ensemble:
                {
                    // drei Abgriffe, 120° versetzt; jeder Kanal hört zwei davon
                    const double base = (6.0 + 10.0 * man) * msToS;
                    dep = (0.3 + 3.2 * depth) * msToS;
                    for (int k = 0; k < 2; ++k)
                    {
                        const int tap = (c == 0 ? k : k + 1) % 3;
                        const double l = chorus::sine (phase + tap / 3.0 + (c == 1 ? 0.0 : 0.0));
                        wet += 0.6f * line.read (base + dep * l);
                        if (k == 0) lfo = l;
                    }
                    d = base;
                    break;
                }
                case chorus::vibrato:
                {
                    const double base = (2.0 + 4.0 * man) * msToS;
                    dep = (0.1 + 2.4 * depth) * msToS;
                    lfo = chorus::sine (ph);
                    d = base + dep * lfo;
                    wet = line.read (d);
                    break;
                }
                case chorus::flanger:
                {
                    // Flanger: exponentieller Weg (gleichmäßiger „Düsen“-Sweep), sehr kurze Zeiten
                    const double base = (0.25 + 6.0 * man * man) * msToS;
                    lfo = chorus::triangle (ph);
                    d = juce::jlimit (0.03 * msToS, 15.0 * msToS, base * std::pow (2.0, 2.4 * depth * lfo));
                    dep = d - base;
                    wet = line.read (juce::jmax (1.0, d));
                    break;
                }
                default:
                {
                    const double base = (4.0 + 16.0 * man) * msToS;
                    dep = (0.2 + 5.5 * depth) * msToS;
                    lfo = chorus::triangle (ph);
                    d = base + dep * lfo;
                    wet = line.read (d);
                    break;
                }
            }
            wet = bbdLp2[(size_t) c].process (bbdLp[(size_t) c].process (wet));
            // Rückkopplung: Flanger voll, Chorus/Ensemble halb, Vibrato keine
            const float fb = mode == chorus::flanger ? fbRaw : (mode == chorus::vibrato ? 0.0f : 0.5f * fbRaw);
            float in = x + fb * fbState[(size_t) c];
            if (bbd) in = chorus::bbdSat (in);
            line.push (in);
            fbState[(size_t) c] = wet;

            const float y = (x * dryG + wet * wetG) * og;
            ch[c][i] = y;
            pk = juce::jmax (pk, std::abs (y));
            if (c == 0)
            {
                vuState += (std::abs (y) - vuState) * vuCoef;
                shownD = d / msToS; shownDepth = std::abs (dep) / msToS; shownLfo = lfo;
            }
        }
    }
    lfoView.store ((float) shownLfo);
    delayMsView.store ((float) shownD);
    depthMsView.store ((float) shownDepth);
    vuOut.store (vuState);
    peakOut.store (juce::jmax (pk, peakOut.load()));
}

void ChorusAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("program", currentProgram, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void ChorusAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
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

juce::AudioProcessorEditor* ChorusAudioProcessor::createEditor()
{
#ifdef KB_EMBEDDED
    return new ChorusAudioProcessorEditor (*this);
#else
    return new kb::ScaledEditor (*this, new ChorusAudioProcessorEditor (*this));
#endif
}

#ifndef KB_EMBEDDED
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ChorusAudioProcessor(); }
#endif
