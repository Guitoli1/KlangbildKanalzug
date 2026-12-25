#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "ScaledEditor.h"

namespace
{
juce::String timeText (float ms) { return ms < 1000.0f ? juce::String (juce::roundToInt (ms)) + " ms" : juce::String (ms * 0.001f, 2) + " s"; }
float padLevel (float pct) { return pct <= 0.0f ? 0.0f : std::pow (pct * 0.01f, 1.6f) * 1.6f; }

kb::Layout createLayout()
{
    kb::Layout l;
    juce::NormalisableRange<float> t (10.0f, 3000.0f, 1.0f); t.setSkewForCentre (350.0f);
    kb::addFloat (l, "time", "Schwellzeit", t, 350.0f, timeText);
    kb::addPercent (l, "pad", "Fl\xc3\xa4" "che", 60.0f);
    kb::addPercent (l, "sens", "Empfindlich", 50.0f);
    kb::addPercent (l, "depth", "Tiefe", 100.0f);
    juce::NormalisableRange<float> f (30.0f, 5000.0f, 1.0f); f.setSkewForCentre (500.0f);
    kb::addFloat (l, "fade", "\xc3\x9c" "bergang", f, 400.0f, timeText);
    kb::addPercent (l, "shimmer", "Schimmer", 0.0f);
    kb::addPercent (l, "tone", "Ton Fl\xc3\xa4" "che", 60.0f);
    kb::addDb (l, "out", "Ausgang", 12.0f, 0.0f);
    kb::addBool (l, "freeze", "Freeze halten", false);
    kb::addBool (l, "auto", "Freeze automatisch", false);
    return l;
}
}

const std::vector<kb::Preset>& SchwellAudioProcessor::presetList()
{
    auto P = [] (const char* n, float time, float depth, float sens, float pad, float fade, float shimmer, float tone, bool autoF, float out)
    {
        return kb::Preset { n, { { "time", time }, { "depth", depth }, { "sens", sens }, { "pad", pad }, { "fade", fade }, { "shimmer", shimmer },
                                 { "tone", tone }, { "auto", autoF ? 1.0f : 0.0f }, { "freeze", 0.0f }, { "out", out } } };
    };
    static const std::vector<kb::Preset> p = {
        //                                                            Zeit Tiefe Empf Fläche Überg Schim Ton Auto Aus
        P ("Geige \xe2\x80\x93 jeder Ton schwillt an",                 350, 100, 50, 60,  400,  0, 60, false, 1),
        P ("Kurz \xe2\x80\x93 nimmt nur das Zupfen weg",                60, 100, 60, 60,  300,  0, 60, false, 0),
        P ("Pedal-Steel \xe2\x80\x93 singend",                         180, 100, 55, 60,  400,  0, 65, false, 1),
        P ("Streicher \xe2\x80\x93 langsam und weit",                 1200, 100, 45, 60,  900,  0, 45, false, 2),
        P ("Halbe Tiefe \xe2\x80\x93 weicher Anschlag",                200,  60, 50, 60,  400,  0, 60, false, 0),
        P ("Freeze \xe2\x80\x93 Akkord halten, dar\xc3\xbc" "ber solieren", 10, 0, 50, 60, 600,  0, 45, false, 0),
        P ("Fl\xc3\xa4" "che unter dem Spiel \xe2\x80\x93 automatisch", 10,   0, 50, 50,  700,  0, 40, true,  0),
        P ("Orgel-Fl\xc3\xa4" "che \xe2\x80\x93 geschwellt und gehalten", 500, 100, 50, 70, 250, 25, 60, true, 0),
        P ("Schimmer \xe2\x80\x93 Fl\xc3\xa4" "che mit hoher Oktave",   600, 100, 50, 70, 1200, 80, 75, true, 0),
        P ("Nur Fl\xc3\xa4" "che \xe2\x80\x93 Klangteppich",          3000, 100, 50, 85, 1800, 35, 50, true, 0),
    };
    return p;
}

SchwellAudioProcessor::SchwellAudioProcessor() : PluginBase ("Klangbild Schwell", "KlangbildSchwell", createLayout(), presetList()) { tail = 5.0; }

void SchwellAudioProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    swell.prepare (sr); freezer.prepare (sr);
    lookLen = juce::jmax (1, (int) std::round (schwell::Swell::lookSeconds() * sr));
    for (auto& l : look) l.assign ((size_t) lookLen, 0.0f);
    lookPos = 0; captureIn = -1; quiet = 0; hCount = 0; hIn = hPad = 0; hGain = 1;
    setLatencySamples (lookLen);
    for (auto& a : toneState) for (auto& v : a) v = 0;
    lastFreeze = lastAuto = false;
    for (auto* s : { &gDepth, &gPad, &gOut }) s->reset (sr, 0.05);
    gDepth.setCurrentAndTargetValue (value ("depth") * 0.01f);
    gPad.setCurrentAndTargetValue (padLevel (value ("pad")));
    gOut.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (value ("out")));
}

void SchwellAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int inCh = getTotalNumInputChannels(), outCh = juce::jmin (2, getTotalNumOutputChannels());
    if (n == 0 || outCh == 0) return;
    if (inCh == 1 && outCh == 2) buffer.copyFrom (1, 0, buffer, 0, 0, n);

    const double time = value ("time") * 0.001, sens = value ("sens") * 0.01, fade = value ("fade") * 0.001;
    const float shimmer = value ("shimmer") * 0.01f;
    const float lp = (float) (1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * juce::jmin (sr * 0.4, 500.0 * std::pow (24.0, value ("tone") * 0.01)) / sr));
    gDepth.setTargetValue (value ("depth") * 0.01f);
    gPad.setTargetValue (padLevel (value ("pad")));
    gOut.setTargetValue (juce::Decibels::decibelsToGain (value ("out")));
    const bool freeze = value ("freeze") > 0.5f, automatic = value ("auto") > 0.5f;

    // HALTEN: beim Einschalten sofort einfrieren, beim Ausschalten ausklingen lassen.
    // AUTO: jeder neue Anschlag wird kurz nach dem Zupfen eingefroren. HALTEN hält dabei die jetzige Fläche fest.
    if (freeze && ! lastFreeze && ! (automatic && freezer.isHolding())) freezer.capture();
    if (! freeze && lastFreeze && ! automatic) freezer.release();
    if (! automatic && lastAuto && ! freeze) freezer.release();
    if (freeze || ! automatic) captureIn = -1;
    lastFreeze = freeze; lastAuto = automatic;

    const int captureDelay = (int) (0.200 * sr), quietMax = (int) (1.5 * sr), hStep = juce::jmax (1, (int) (sr * 0.01));
    float* ch[2] = { buffer.getWritePointer (0), outCh > 1 ? buffer.getWritePointer (1) : nullptr };
    for (int i = 0; i < n; ++i)
    {
        const float xl = ch[0][i], xr = ch[1] != nullptr ? ch[1][i] : xl, xm = 0.5f * (xl + xr);
        const float g = swell.process (xm, time, sens);
        freezer.push (xm);
        if (automatic && ! freeze)
        {
            if (swell.onset) captureIn = captureDelay;
            if (captureIn >= 0 && captureIn-- == 0) freezer.capture();
            quiet = std::abs (xm) > 0.0012f ? 0 : quiet + 1;
            if (quiet == quietMax) freezer.release();          // Spielpause: Fläche ausklingen lassen
        }
        float pl = 0, pr = 0;
        freezer.process (pl, pr, fade, shimmer);
        toneState[0][0] += (pl - toneState[0][0]) * lp; toneState[0][1] += (toneState[0][0] - toneState[0][1]) * lp;
        toneState[1][0] += (pr - toneState[1][0]) * lp; toneState[1][1] += (toneState[1][0] - toneState[1][1]) * lp;
        const float pg = gPad.getNextValue();
        pl = toneState[0][1] * pg; pr = toneState[1][1] * pg;

        const float dl = look[0][(size_t) lookPos], dr = look[1][(size_t) lookPos];
        look[0][(size_t) lookPos] = xl; look[1][(size_t) lookPos] = xr;
        if (++lookPos >= lookLen) lookPos = 0;

        const float dp = gDepth.getNextValue(), k = 1.0f - dp + dp * g, og = gOut.getNextValue();
        if (ch[1] != nullptr) { ch[0][i] = (dl * k + pl) * og; ch[1][i] = (dr * k + pr) * og; }
        else ch[0][i] = (dl * k + 0.5f * (pl + pr)) * og;

        hIn = juce::jmax (hIn, std::abs (xm)); hPad = juce::jmax (hPad, std::abs (pl)); hGain = juce::jmin (hGain, k);
        if (++hCount >= hStep)
        {
            const int w = historyPos.load (std::memory_order_relaxed);
            history[(size_t) w] = { hIn, hGain, hPad };
            historyPos.store ((w + 1) % historySize, std::memory_order_release);
            hCount = 0; hIn = hPad = 0; hGain = 1;
        }
    }
    holding.store (freezer.isHolding());
}

juce::AudioProcessorEditor* SchwellAudioProcessor::createEditor()
{
#ifdef KB_EMBEDDED
    return new SchwellAudioProcessorEditor (*this);
#else
    return new kb::ScaledEditor (*this, new SchwellAudioProcessorEditor (*this));
#endif
}

#ifndef KB_EMBEDDED
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SchwellAudioProcessor(); }
#endif
