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
}

juce::AudioProcessorValueTreeState::ParameterLayout AnalogAudioProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    juce::NormalisableRange<float> time (20.0f, (float) maxDelayMs, 0.1f);
    time.setSkewForCentre (250.0f);
    l.add (std::make_unique<APF> (juce::ParameterID { "time", 1 }, "Zeit", time, 330.0f, fmt ([] (float v) { return juce::String (juce::roundToInt (v)) + " ms"; })));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "sync", 1 }, "Im Takt", false));
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "division", 1 }, "Notenwert",
        juce::StringArray { "1/2", "1/4 punktiert", "1/4", "1/8 punktiert", "1/4 Triole", "1/8", "1/16" }, 2));
    l.add (std::make_unique<APF> (juce::ParameterID { "feedback", 1 }, "Wiederholungen", juce::NormalisableRange<float> (0.0f, 110.0f, 0.1f), 35.0f, pc()));
    l.add (std::make_unique<APF> (juce::ParameterID { "mix", 1 }, "Mix", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 35.0f, pc()));
    l.add (std::make_unique<APF> (juce::ParameterID { "tone", 1 }, "Ton", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 45.0f, pc()));
    l.add (std::make_unique<APF> (juce::ParameterID { "mod", 1 }, "Modulation", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 20.0f, pc()));
    l.add (std::make_unique<APF> (juce::ParameterID { "rate", 1 }, "Modulationstempo", juce::NormalisableRange<float> (0.1f, 6.0f, 0.01f, 0.5f), 0.7f,
                                  fmt ([] (float v) { return juce::String (v, 2).replaceCharacter ('.', ',') + " Hz"; })));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "pingpong", 1 }, "Ping-Pong", false));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "bbd", 1 }, "Eimerkette (warm)", true));
    l.add (std::make_unique<APF> (juce::ParameterID { "out", 1 }, "Ausgang", juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f,
                                  fmt ([] (float v) { return (v > 0 ? "+" : "") + juce::String (v, 1) + " dB"; })));
    return l;
}

const std::vector<AnalogAudioProcessor::Preset>& AnalogAudioProcessor::presets()
{
    //                         zeit  sync div   fb   mix  ton  mod rate ping bbd  out
    auto P = [] (const char* n, float t, bool sy, int dv, float fb, float mi, float to, float mo, float ra, bool pp, bool bb, float out)
    {
        return Preset { n, { { "time", t }, { "sync", sy ? 1.0f : 0.0f }, { "division", (float) dv }, { "feedback", fb }, { "mix", mi },
                             { "tone", to }, { "mod", mo }, { "rate", ra }, { "pingpong", pp ? 1.0f : 0.0f }, { "bbd", bb ? 1.0f : 0.0f }, { "out", out } } };
    };
    static const std::vector<Preset> p = {
        P ("Standard",                                     330, false, 2, 35, 35, 45, 20, 0.7f, false, true,  0),
        P ("Slapback \xe2\x80\x93 Rockabilly & Blues",      95, false, 2, 8,  40, 55, 5,  0.5f, false, true,  0),
        P ("Blues-Solo \xe2\x80\x93 warmes Echo",          380, false, 2, 38, 30, 40, 20, 0.6f, false, true,  0),
        P ("Soul-Ballade \xe2\x80\x93 1/4 im Takt",        500, true,  2, 42, 28, 40, 15, 0.5f, false, true,  0),
        P ("Rhythmus \xe2\x80\x93 1/8 punktiert",          375, true,  3, 40, 32, 50, 10, 0.5f, false, true,  0),
        P ("Ping-Pong \xe2\x80\x93 breit",                 420, true,  2, 45, 30, 50, 15, 0.6f, true,  true,  0),
        P ("Gesang \xe2\x80\x93 dezentes Echo",            300, true,  5, 25, 18, 30, 10, 0.5f, true,  true,  0),
        P ("Ambient \xe2\x80\x93 lang & moduliert",        700, false, 2, 65, 40, 35, 55, 0.35f, true, true, -1),
        P ("Dub \xe2\x80\x93 kippt in die Oszillation",    450, false, 2, 104, 40, 38, 25, 0.5f, false, true, -3),
        P ("Wobble \xe2\x80\x93 schwankende Kassette",     280, false, 2, 30, 35, 40, 85, 2.2f, false, true,  0),
        P ("Klar \xe2\x80\x93 ohne Eimerkette",            350, false, 2, 35, 30, 80, 0,  0.5f, false, false, 0),
    };
    return p;
}

void AnalogAudioProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) presets().size()))
        return;
    currentProgram = index;
    for (auto& [id, v] : presets()[(size_t) index].values)
        if (auto* rp = apvts.getParameter (id))
            rp->setValueNotifyingHost (rp->convertTo0to1 (v));
}

const juce::String AnalogAudioProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, (int) presets().size()) ? u8 (presets()[(size_t) index].name) : juce::String();
}

AnalogAudioProcessor::AnalogAudioProcessor()
    : AudioProcessor (BusesProperties().withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "KlangbildAnalog", createLayout())
{
}

bool AnalogAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return in == out || (in == juce::AudioChannelSet::mono() && out == juce::AudioChannelSet::stereo());
}

void AnalogAudioProcessor::updateFilters (double toneHz)
{
    if (std::abs (toneHz - lastTone) < 1.0) return;
    lastTone = toneHz;
    for (int c = 0; c < 2; ++c)
    {
        lp1[(size_t) c].lowPass (sr, toneHz);
        lp2[(size_t) c].lowPass (sr, toneHz * 1.35);
    }
}

void AnalogAudioProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    for (auto& l : lines) l.prepare ((int) (sr * (maxDelayMs + 40.0) * 0.001) + 16);
    for (int c = 0; c < 2; ++c)
    {
        hp[(size_t) c].highPass (sr, 90.0);
        lp1[(size_t) c].reset(); lp2[(size_t) c].reset(); hp[(size_t) c].reset();
    }
    lastTone = -1.0;
    loopOut = { 0, 0 };
    phase = 0;
    smDelay.reset (sr, 0.25);   // Zeit ändert sich gleitend – zieht die Tonhöhe wie ein echtes Pedal
    smDelay.setCurrentAndTargetValue (apvts.getRawParameterValue ("time")->load() * 0.001 * sr);
    for (auto* s : { &smFb, &smMix, &smOut, &smPing, &smMod })
        s->reset (sr, 0.05);
    smFb.setCurrentAndTargetValue (apvts.getRawParameterValue ("feedback")->load() * 0.01f);
    smMix.setCurrentAndTargetValue (apvts.getRawParameterValue ("mix")->load() * 0.01f);
    smOut.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("out")->load()));
    smPing.setCurrentAndTargetValue (apvts.getRawParameterValue ("pingpong")->load() > 0.5f ? 1.0f : 0.0f);
    smMod.setCurrentAndTargetValue (apvts.getRawParameterValue ("mod")->load() * 0.01f);
    vuCoef = (float) (1.0 - std::exp (-1.0 / (0.01 * sr)));
    vuState = echoState = 0;
}

void AnalogAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int inCh = getTotalNumInputChannels(), outCh = juce::jmin (2, getTotalNumOutputChannels());
    if (n == 0 || outCh == 0) return;
    if (inCh == 1 && outCh == 2) buffer.copyFrom (1, 0, buffer, 0, 0, n);

    // Zeit: frei oder im Songtempo
    double ms = apvts.getRawParameterValue ("time")->load();
    bool tooLongNow = false;
    if (apvts.getRawParameterValue ("sync")->load() > 0.5f)
    {
        double bpm = 120.0;
        if (auto* ph = getPlayHead())
            if (auto pos = ph->getPosition())
                if (auto b = pos->getBpm()) bpm = *b;
        const double beats = divisionBeats[(size_t) juce::jlimit (0, 6, (int) apvts.getRawParameterValue ("division")->load())];
        ms = 60000.0 / juce::jmax (20.0, bpm) * beats;
        // längere Zeiten kann die Eimerkette nicht – dann halbieren (wie ein echtes Pedal mit Tap-Teiler)
        while (ms > maxDelayMs) { ms *= 0.5; tooLongNow = true; }
    }
    tooLong.store (tooLongNow);
    ms = juce::jlimit (20.0, maxDelayMs, ms);
    smDelay.setTargetValue (ms * 0.001 * sr);

    // Bandbreite: Eimerkette wird bei langen Zeiten dunkler (langsamere Taktfrequenz)
    const bool bbd = apvts.getRawParameterValue ("bbd")->load() > 0.5f;
    const double tone = apvts.getRawParameterValue ("tone")->load() * 0.01;
    double toneHz = 1200.0 * std::pow (8.0, tone);                       // 1,2 … 9,6 kHz
    if (bbd) toneHz *= juce::jlimit (0.45, 1.0, std::sqrt (300.0 / ms));
    else     toneHz = juce::jmax (toneHz * 1.8, 4000.0);
    updateFilters (toneHz);
    delayMsView.store ((float) ms);
    toneHzView.store ((float) toneHz);

    smFb.setTargetValue (apvts.getRawParameterValue ("feedback")->load() * 0.01f);
    smMix.setTargetValue (apvts.getRawParameterValue ("mix")->load() * 0.01f);
    smOut.setTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("out")->load()));
    smPing.setTargetValue (apvts.getRawParameterValue ("pingpong")->load() > 0.5f && outCh > 1 ? 1.0f : 0.0f);
    smMod.setTargetValue (apvts.getRawParameterValue ("mod")->load() * 0.01f);
    feedbackView.store (smFb.getTargetValue());
    const double inc = apvts.getRawParameterValue ("rate")->load() / sr;

    float* ch[2] = { buffer.getWritePointer (0), outCh > 1 ? buffer.getWritePointer (1) : nullptr };
    float pk = 0;
    for (int i = 0; i < n; ++i)
    {
        const double d0 = smDelay.getNextValue();
        const float fb = smFb.getNextValue(), mix = smMix.getNextValue(), og = smOut.getNextValue();
        const float ping = smPing.getNextValue(), mod = smMod.getNextValue();
        phase += inc;
        if (phase >= 1.0) phase -= 1.0;
        // Modulation: bis ±3 ms, dazu etwas langsames „Driften“
        const double wob = (3.0 * mod * analog::sine (phase) + 0.6 * mod * analog::sine (phase * 0.37 + 0.2)) * 0.001 * sr;
        // Delay-Pedal-Mischung: trocken bleibt voll, bis Mix über 50 % geht
        const float dryG = juce::jmin (1.0f, 2.0f * (1.0f - mix)), wetG = juce::jmin (1.0f, 2.0f * mix) * 1.15f;

        const float xl = ch[0][i], xr = ch[1] != nullptr ? ch[1][i] : xl;
        const float xm = 0.5f * (xl + xr);
        float wet[2];
        for (int c = 0; c < 2; ++c)
        {
            const double d = juce::jlimit (2.0, (double) lines[(size_t) c].mask - 4.0, d0 + (c == 1 ? -wob : wob));
            float y = lines[(size_t) c].read (d);
            y = lp2[(size_t) c].process (lp1[(size_t) c].process (y));
            wet[c] = y;
        }
        for (int c = 0; c < 2; ++c)
        {
            const float own = wet[c], other = wet[1 - c];
            // Ping-Pong: links bekommt den Eingang, die Wiederholungen springen hin und her
            const float in = c == 0 ? (xl + (xm - xl) * ping) : (xr + (0.0f - xr) * ping);
            const float loop = own + (other - own) * ping;
            float s = in + fb * hp[(size_t) c].process (loop);
            s = bbd ? analog::bbdSat (s) : juce::jlimit (-1.5f, 1.5f, s);
            lines[(size_t) c].push (s);
        }
        for (int c = 0; c < outCh; ++c)
        {
            if (ch[c] == nullptr) continue;
            const float x = c == 0 ? xl : xr;
            const float y = (x * dryG + wet[c] * wetG) * og;
            ch[c][i] = y;
            pk = juce::jmax (pk, std::abs (y));
            if (c == 0)
            {
                vuState += (std::abs (y) - vuState) * vuCoef;
                echoState += (std::abs (wet[0]) - echoState) * vuCoef;
            }
        }
    }
    vuOut.store (vuState);
    echoLevel.store (echoState);
    peakOut.store (juce::jmax (pk, peakOut.load()));
}

void AnalogAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("program", currentProgram, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void AnalogAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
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

juce::AudioProcessorEditor* AnalogAudioProcessor::createEditor()
{
#ifdef KB_EMBEDDED
    return new AnalogAudioProcessorEditor (*this);
#else
    return new kb::ScaledEditor (*this, new AnalogAudioProcessorEditor (*this));
#endif
}

#ifndef KB_EMBEDDED
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new AnalogAudioProcessor(); }
#endif
