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
Attr s10() { return withText ([] (float v) { return juce::String (v, 1); }); }
}

juce::AudioProcessorValueTreeState::ParameterLayout LeslieAudioProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "speed", 1 }, "Geschwindigkeit",
        juce::StringArray { "Stopp", "Langsam", "Schnell" }, 1));
    l.add (std::make_unique<APF> (juce::ParameterID { "accel", 1 }, "Hochlaufen", juce::NormalisableRange<float> (0.0f, 10.0f, 0.01f), 5.0f, s10()));
    l.add (std::make_unique<APF> (juce::ParameterID { "drive", 1 }, u8 ("R\xc3\xb6hre"), juce::NormalisableRange<float> (0.0f, 10.0f, 0.01f), 3.0f, s10()));
    l.add (std::make_unique<APF> (juce::ParameterID { "balance", 1 }, "Horn / Trommel", juce::NormalisableRange<float> (-10.0f, 10.0f, 0.01f), 0.0f,
        withText ([] (float v) { return std::abs (v) < 0.05f ? juce::String ("Mitte") : (v > 0 ? "Horn +" : "Trommel +") + juce::String (std::abs (v), 1); })));
    l.add (std::make_unique<APF> (juce::ParameterID { "width", 1 }, "Mikrofon-Breite", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 70.0f,
        withText ([] (float v) { return juce::String (juce::roundToInt (v)) + " %"; })));
    l.add (std::make_unique<APF> (juce::ParameterID { "slowrate", 1 }, "Langsam-Tempo", juce::NormalisableRange<float> (0.3f, 1.5f, 0.01f), 0.8f,
        withText ([] (float v) { return juce::String (v, 2) + " Hz"; })));
    l.add (std::make_unique<APF> (juce::ParameterID { "fastrate", 1 }, "Schnell-Tempo", juce::NormalisableRange<float> (4.0f, 8.0f, 0.01f), 6.7f,
        withText ([] (float v) { return juce::String (v, 2) + " Hz"; })));
    l.add (std::make_unique<APF> (juce::ParameterID { "mix", 1 }, "Mischung", juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f,
        withText ([] (float v) { return juce::String (juce::roundToInt (v)) + " %"; })));
    l.add (std::make_unique<APF> (juce::ParameterID { "out", 1 }, "Ausgang", juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f,
        withText ([] (float v) { return (v > 0 ? "+" : "") + juce::String (v, 1) + " dB"; })));
    return l;
}

const std::vector<LeslieAudioProcessor::Preset>& LeslieAudioProcessor::presets()
{
    static const std::vector<Preset> p = {
        { "Standard",                          { { "speed", 1 }, { "accel", 5 }, { "drive", 3 }, { "balance", 0 },  { "width", 70 },  { "slowrate", 0.8f }, { "fastrate", 6.7f }, { "mix", 100 }, { "out", 0 } } },
        { "Orgel \xe2\x80\x93 Gospel",          { { "speed", 2 }, { "accel", 5 }, { "drive", 5 }, { "balance", 1 },  { "width", 80 },  { "slowrate", 0.8f }, { "fastrate", 6.9f }, { "mix", 100 }, { "out", 0 } } },
        { "Orgel \xe2\x80\x93 Ballade langsam", { { "speed", 1 }, { "accel", 6 }, { "drive", 2 }, { "balance", 0 },  { "width", 75 },  { "slowrate", 0.7f }, { "fastrate", 6.5f }, { "mix", 100 }, { "out", 0 } } },
        { "Orgel \xe2\x80\x93 Rock-Knurren",    { { "speed", 2 }, { "accel", 4 }, { "drive", 8 }, { "balance", 2 },  { "width", 70 },  { "slowrate", 0.8f }, { "fastrate", 7.0f }, { "mix", 100 }, { "out", 0.8f } } },
        { "Gitarre \xe2\x80\x93 Vibe-Kabinett", { { "speed", 1 }, { "accel", 5 }, { "drive", 3 }, { "balance", 3 },  { "width", 60 },  { "slowrate", 1.0f }, { "fastrate", 6.3f }, { "mix", 70 },  { "out", 5.6f } } },
        { "Gitarre \xe2\x80\x93 schnell wirbelnd", { { "speed", 2 }, { "accel", 5 }, { "drive", 4 }, { "balance", 4 }, { "width", 70 },  { "slowrate", 0.8f }, { "fastrate", 6.0f }, { "mix", 80 },  { "out", 5.7f } } },
        { "E-Piano \xe2\x80\x93 Soul",          { { "speed", 1 }, { "accel", 5 }, { "drive", 2 }, { "balance", -1 }, { "width", 80 },  { "slowrate", 0.9f }, { "fastrate", 6.5f }, { "mix", 85 },  { "out", 2.1f } } },
        { "Gesang \xe2\x80\x93 Effekt",         { { "speed", 1 }, { "accel", 5 }, { "drive", 2 }, { "balance", 4 },  { "width", 60 },  { "slowrate", 1.1f }, { "fastrate", 6.5f }, { "mix", 50 },  { "out", 5.5f } } },
        { "Stopp \xe2\x80\x93 stehender Rotor", { { "speed", 0 }, { "accel", 5 }, { "drive", 3 }, { "balance", 0 },  { "width", 70 },  { "slowrate", 0.8f }, { "fastrate", 6.7f }, { "mix", 100 }, { "out", 0 } } },
    };
    return p;
}

void LeslieAudioProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) presets().size()))
        return;
    currentProgram = index;
    for (auto& [id, value] : presets()[(size_t) index].values)
        if (auto* param = apvts.getParameter (id))
            param->setValueNotifyingHost (param->convertTo0to1 (value));
}

const juce::String LeslieAudioProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, (int) presets().size())
               ? juce::String (juce::CharPointer_UTF8 (presets()[(size_t) index].name)) : juce::String();
}

LeslieAudioProcessor::LeslieAudioProcessor()
    : AudioProcessor (BusesProperties().withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "KlangbildLeslie", createLayout())
{
}

bool LeslieAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return in == out || (in == juce::AudioChannelSet::mono() && out == juce::AudioChannelSet::stereo());
}

void LeslieAudioProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    for (auto& d : hornDelay) d.prepare ((int) (0.004 * sr) + 16);
    for (auto& d : drumDelay) d.prepare ((int) (0.006 * sr) + 16);
    xLp = eq::makeLowPass (sr, 800.0, 0.70710678);
    xHp = eq::makeHighPass (sr, 800.0, 0.70710678);
    hornBody = eq::makePeak (sr, 1800.0, 1.0, 3.0);          // Horn-Resonanz
    cabLp = eq::makeLowPass (sr, 6500.0, 0.70710678);         // Lautsprecher reicht nicht bis ganz oben
    for (auto* a : { &lp1, &lp2, &hp1, &hp2, &hornBodySt, &shadowSt, &cabSt }) for (auto& s : *a) s.reset();
    horn.hz = drum.hz = 0.0; horn.phase = 0.0; drum.phase = 0.37;
    for (auto* s : { &smDrive, &smBalance, &smWidth, &smMix, &smOut }) s->reset (sr, 0.04);
    smDrive.setCurrentAndTargetValue (apvts.getRawParameterValue ("drive")->load() * 0.1f);
    smBalance.setCurrentAndTargetValue (apvts.getRawParameterValue ("balance")->load() * 0.1f);
    smWidth.setCurrentAndTargetValue (apvts.getRawParameterValue ("width")->load() * 0.01f);
    smMix.setCurrentAndTargetValue (apvts.getRawParameterValue ("mix")->load() * 0.01f);
    smOut.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("out")->load()));
}

void LeslieAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int inCh = getTotalNumInputChannels(), outCh = juce::jmin (2, getTotalNumOutputChannels());
    if (n == 0 || outCh == 0)
        return;
    if (inCh == 1 && outCh == 2)
        buffer.copyFrom (1, 0, buffer, 0, 0, n);

    const int speed = (int) apvts.getRawParameterValue ("speed")->load();
    const double slow = apvts.getRawParameterValue ("slowrate")->load(), fast = apvts.getRawParameterValue ("fastrate")->load();
    // Horn läuft etwas schneller als die Trommel, wie beim Original
    const double hornTarget = speed == 0 ? 0.0 : (speed == 1 ? slow : fast);
    const double drumTarget = speed == 0 ? 0.0 : (speed == 1 ? slow * 0.85 : fast * 0.9);
    // Hochlaufen: Horn ~1 s, Trommel ~5 s (Regler skaliert 0,3x .. 2x)
    const double k = std::pow (2.0, (apvts.getRawParameterValue ("accel")->load() - 5.0) / 5.0 * 1.7);
    horn.setInertia (sr, 0.35 * k, 0.6 * k);
    drum.setInertia (sr, 1.8 * k, 2.6 * k);

    smDrive.setTargetValue (apvts.getRawParameterValue ("drive")->load() * 0.1f);
    smBalance.setTargetValue (apvts.getRawParameterValue ("balance")->load() * 0.1f);
    smWidth.setTargetValue (apvts.getRawParameterValue ("width")->load() * 0.01f);
    smMix.setTargetValue (apvts.getRawParameterValue ("mix")->load() * 0.01f);
    smOut.setTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("out")->load()));

    float* L = buffer.getWritePointer (0);
    float* R = outCh > 1 ? buffer.getWritePointer (1) : nullptr;
    const float hornDepth = (float) (0.00043 * sr), drumDepth = (float) (0.00035 * sr);   // ~±30 Cent beim Horn
    const float hornBase = (float) (0.0010 * sr), drumBase = (float) (0.0012 * sr);
    const auto shadowC = eq::makeLowPass (sr, 3500.0, 0.6);

    for (int i = 0; i < n; ++i)
    {
        const float dl = L[i], dr = R ? R[i] : dl;
        float x = 0.5f * (dl + dr);

        // Röhrenverstärker (Leslie 122): weiche, unsymmetrische Sättigung
        const float dv = smDrive.getNextValue();
        const float g = 1.0f + 6.0f * dv * dv;
        x = (std::tanh (g * x + 0.15f * dv) - std::tanh (0.15f * dv)) / std::pow (g, 0.75f);

        horn.step (hornTarget, sr);
        drum.step (drumTarget, sr);
        const float bal = smBalance.getNextValue(), wd = smWidth.getNextValue();
        const float hornGain = std::min (1.0f, 1.0f + bal) * 1.1f, drumGain = std::min (1.0f, 1.0f - bal);

        // Weiche (je Kanal derselbe Eingang, getrennte Zustände für die beiden Mikrofone)
        float out[2];
        for (int m = 0; m < 2; ++m)
        {
            const auto mi = (size_t) m;
            const float lo = lp2[mi].process (xLp, lp1[mi].process (xLp, x));
            const float hi = hp2[mi].process (xHp, hp1[mi].process (xHp, x));
            // Mikrofone stehen links und rechts vom Kabinett: Winkelversatz = Breite * 180°
            const double micOff = (m == 0 ? -0.25 : 0.25) * wd;
            const double hp = horn.phase + micOff, dp = drum.phase + micOff * 0.9;
            const float hc = (float) std::cos (leslie::twoPi * hp), dc = (float) std::cos (leslie::twoPi * dp);
            const float hs = (float) std::sin (leslie::twoPi * hp), ds = (float) std::sin (leslie::twoPi * dp);

            // Horn: Doppler (sin), Lautstärke + Klangfarbe je nach Ausrichtung (cos: 1 = zum Mikrofon)
            hornDelay[mi].push (hornBodySt[mi].process (hornBody, hi));
            float h = hornDelay[mi].read (hornBase + hornDepth * hs);
            const float facing = 0.5f + 0.5f * hc;
            const float dull = shadowSt[mi].process (shadowC, h);
            h = (dull + facing * (h - dull)) * (0.45f + 0.75f * facing);

            // Trommel: weniger Doppler, sanftere Lautstärke-Modulation
            drumDelay[mi].push (lo);
            float d = drumDelay[mi].read (drumBase + drumDepth * ds) * (0.78f + 0.22f * dc);

            float y = hornGain * h + drumGain * d;
            y = cabSt[mi].process (cabLp, y) * 1.2f;
            out[m] = y;
        }

        const float mix = smMix.getNextValue(), og = smOut.getNextValue();
        if (R)
        {
            L[i] = og * (dl + mix * (out[0] - dl));
            R[i] = og * (dr + mix * (out[1] - dr));
        }
        else
            L[i] = og * (dl + mix * (0.5f * (out[0] + out[1]) - dl));
    }
    hornPhase.store ((float) horn.phase);
    drumPhase.store ((float) drum.phase);
    hornHz.store ((float) horn.hz);
    drumHz.store ((float) drum.hz);
}

void LeslieAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("program", currentProgram, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void LeslieAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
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

juce::AudioProcessorEditor* LeslieAudioProcessor::createEditor()
{
#ifdef KB_EMBEDDED
    return new LeslieAudioProcessorEditor (*this);
#else
    return new kb::ScaledEditor (*this, new LeslieAudioProcessorEditor (*this));
#endif
}

#ifndef KB_EMBEDDED
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new LeslieAudioProcessor(); }
#endif
