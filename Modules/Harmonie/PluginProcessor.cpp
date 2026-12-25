#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "ScaledEditor.h"

namespace
{
float level (float pct) { return pct <= 0.0f ? 0.0f : std::pow (pct * 0.01f, 1.6f) * 1.3f; }   // Regelweg wie ein Audio-Poti

kb::Layout createLayout()
{
    kb::Layout l;
    const auto intervals = { "Oktave tiefer", "Sexte tiefer", "Quinte tiefer", "Quarte tiefer", "Terz tiefer", "Einklang (Doppler)",
                             "Terz h\xc3\xb6her", "Quarte h\xc3\xb6her", "Quinte h\xc3\xb6her", "Sexte h\xc3\xb6her", "Oktave h\xc3\xb6her" };
    kb::addPercent (l, "level1", "Stimme 1", 75.0f);
    kb::addPercent (l, "level2", "Stimme 2", 0.0f);
    kb::addChoice (l, "int1", "Intervall 1", intervals, 6);
    kb::addChoice (l, "int2", "Intervall 2", intervals, 4);
    kb::addChoice (l, "key", "Tonart", { "C", "Cis / Des", "D", "Dis / Es", "E", "F", "Fis / Ges", "G", "Gis / As", "A", "B (Ais)", "H" }, 9);
    kb::addChoice (l, "scale", "Tonleiter", { "Dur", "Moll", "Harmonisch Moll", "Dorisch", "Mixolydisch", "Fester Abstand" }, 1);
    kb::addPercent (l, "dry", "Direkt", 85.0f);
    kb::addPercent (l, "tone", "Ton", 60.0f);
    kb::addPercent (l, "natural", "Nat\xc3\xbcrlich", 35.0f);
    kb::addPercent (l, "width", "Breite", 40.0f);
    kb::addDb (l, "out", "Ausgang", 12.0f, 0.0f);
    kb::addBool (l, "solo", "Nur Einzelt\xc3\xb6ne", true);
    return l;
}
}

int HarmonieAudioProcessor::stepsForChoice (int index)
{
    static const int s[11] = { -7, -5, -4, -3, -2, 0, 2, 3, 4, 5, 7 };
    return s[juce::jlimit (0, 10, index)];
}

const std::vector<kb::Preset>& HarmonieAudioProcessor::presetList()
{
    // Tonart und Tonleiter bleiben beim Programmwechsel, wie sie sind – sie gehören zum Song
    auto P = [] (const char* n, float l1, int i1, float l2, int i2, float dry, float tone, float nat, float width, float out)
    {
        return kb::Preset { n, { { "level1", l1 }, { "int1", (float) i1 }, { "level2", l2 }, { "int2", (float) i2 }, { "dry", dry }, { "tone", tone },
                                 { "natural", nat }, { "width", width }, { "out", out } } };
    };
    static const std::vector<kb::Preset> p = {
        //                                                              St.1 Int  St.2 Int Direkt Ton Nat. Breite Aus
        P ("Zwei Gitarren \xe2\x80\x93 Terz h\xc3\xb6her",               75,  6,   0,  4,  85,  60, 35, 40,  0),
        P ("Weiche Terz \xe2\x80\x93 unter der Melodie",                 65,  4,   0,  6,  90,  50, 40, 40,  0),
        P ("Sexten \xe2\x80\x93 Soul und Country",                       70,  1,   0,  9,  88,  55, 30, 35,  0),
        P ("Dreistimmig \xe2\x80\x93 Terz und Quinte",                   65,  6,  58,  8,  80,  55, 40, 70, -1),
        P ("Gitarren-Satz \xe2\x80\x93 Terz hoch, Sexte tief",           62,  6,  55,  1,  80,  55, 50, 80, -1),
        P ("Twin Lead \xe2\x80\x93 breit links und rechts",              80,  6,   0,  4,  80,  65, 55, 100, 0),
        P ("Quarten \xe2\x80\x93 offen und modern",                      68,  7,   0,  3,  85,  60, 30, 40,  0),
        P ("Oktaven \xe2\x80\x93 Wes-Stil",                              70,  0,   0, 10,  80,  45, 25, 20,  0),
        P ("Doppler \xe2\x80\x93 zweite Gitarre im Einklang",            75,  5,   0,  5,  85,  60, 100, 100, 0),
        P ("Kleiner Chor \xe2\x80\x93 Terz, Oktave tief",                60,  6,  62,  0,  75,  40, 60, 70, -1),
    };
    return p;
}

HarmonieAudioProcessor::HarmonieAudioProcessor() : PluginBase ("Klangbild Harmonie", "KlangbildHarmonie", createLayout(), presetList()) {}

void HarmonieAudioProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    detector.prepare (sr);
    shift1.prepare (sr); shift2.prepare (sr);
    human1.prepare (sr, 3); human2.prepare (sr, 8);
    for (int c = 0; c < 2; ++c) { lowCut[c].set (sr, 60.0, 0.707, true); lowCut[c].reset(); toneA[c].reset(); toneB[c].reset(); }
    lastTone = -1;
    for (auto* s : { &g1, &g2, &gDry, &gOut, &gWidth, &gNat }) s->reset (sr, 0.04);
    g1.setCurrentAndTargetValue (level (value ("level1")));
    g2.setCurrentAndTargetValue (level (value ("level2")));
    gDry.setCurrentAndTargetValue (level (value ("dry")) / 1.3f);
    gOut.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (value ("out")));
    gWidth.setCurrentAndTargetValue (value ("width") * 0.01f);
    gNat.setCurrentAndTargetValue (value ("natural") * 0.01f);
    haveNote = false; gate = 1; unvoiced = silent = 0;
    const int scale = (int) value ("scale");
    semi1 = harmonie::Harmonizer::shiftFor (57, (int) value ("key"), scale, stepsForChoice ((int) value ("int1")));
    semi2 = harmonie::Harmonizer::shiftFor (57, (int) value ("key"), scale, stepsForChoice ((int) value ("int2")));
}

void HarmonieAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int inCh = getTotalNumInputChannels(), outCh = juce::jmin (2, getTotalNumOutputChannels());
    if (n == 0 || outCh == 0) return;
    if (inCh == 1 && outCh == 2) buffer.copyFrom (1, 0, buffer, 0, 0, n);

    const double toneHz = 1200.0 * std::pow (10.0, value ("tone") * 0.01);        // 1,2 … 12 kHz
    if (std::abs (toneHz - lastTone) > 1.0)
    {
        lastTone = toneHz;
        for (int c = 0; c < 2; ++c) { toneA[c].set (sr, toneHz, 0.6, false); toneB[c].set (sr, toneHz * 1.4, 0.6, false); }
    }
    g1.setTargetValue (level (value ("level1")));
    g2.setTargetValue (level (value ("level2")));
    gDry.setTargetValue (level (value ("dry")) / 1.3f);
    gOut.setTargetValue (juce::Decibels::decibelsToGain (value ("out")));
    gWidth.setTargetValue (value ("width") * 0.01f);
    gNat.setTargetValue (value ("natural") * 0.01f);
    const int key = (int) value ("key"), scale = (int) value ("scale");
    const int st1 = stepsForChoice ((int) value ("int1")), st2 = stepsForChoice ((int) value ("int2"));
    const bool soloOnly = value ("solo") > 0.5f;

    using H = harmonie::Harmonizer;
    double want1 = H::shiftAt (midi, key, scale, st1), want2 = H::shiftAt (midi, key, scale, st2);
    const double slide = 1.0 - std::exp (-1.0 / (0.006 * sr));
    const float gateUp = (float) (1.0 / (0.012 * sr)), gateDn = (float) (1.0 / (0.070 * sr));
    const int holdOff = (int) (0.055 * sr);

    float* ch[2] = { buffer.getWritePointer (0), outCh > 1 ? buffer.getWritePointer (1) : nullptr };
    double r1 = std::pow (2.0, semi1 / 12.0), r2 = std::pow (2.0, semi2 / 12.0);
    for (int i = 0; i < n; ++i)
    {
        const float xl = ch[0][i], xr = ch[1] != nullptr ? ch[1][i] : xl, xm = 0.5f * (xl + xr);
        if (detector.push (xm))
        {
            if (detector.voiced)
            {
                midi = 69.0 + 12.0 * std::log2 ((double) detector.freq / 440.0);
                want1 = H::shiftAt (midi, key, scale, st1);
                want2 = H::shiftAt (midi, key, scale, st2);
                haveNote = true; unvoiced = 0;
            }
        }
        // Akkorde: deutlich hörbar, aber über längere Zeit keine einzelne Tonhöhe → Zusatzstimmen ausblenden
        if (! detector.voiced && detector.levelDb > -46.0f) ++unvoiced;
        else if (detector.levelDb < -60.0f) unvoiced = 0;
        const bool open = ! soloOnly || unvoiced < holdOff;
        gate = open ? juce::jmin (1.0f, gate + gateUp) : juce::jmax (0.0f, gate - gateDn);

        const float nat = gNat.getNextValue();
        semi1 += (want1 - semi1) * slide; semi2 += (want2 - semi2) * slide;
        if ((i & 7) == 0)
        {
            r1 = std::pow (2.0, (semi1 + nat * (human1.cents() + 4.0) * 0.01) / 12.0);
            r2 = std::pow (2.0, (semi2 + nat * (human2.cents() - 5.0) * 0.01) / 12.0);
        }
        const float v1 = human1.process (shift1.process (xm, r1), nat) * g1.getNextValue() * gate;
        const float v2 = human2.process (shift2.process (xm, r2), nat) * g2.getNextValue() * gate;

        // Stimme 1 wandert nach links, Stimme 2 nach rechts
        const float w = gWidth.getNextValue(), near = 1.0f, far = 1.0f - w;
        const float comp = 1.0f + 0.25f * w;      // gleicht den Lautstärkeverlust einseitiger Stimmen etwas aus
        float wl = comp * (near * v1 + far * v2), wr = comp * (far * v1 + near * v2);
        if (ch[1] == nullptr) wl = v1 + v2;
        wl = toneB[0].process (toneA[0].process (lowCut[0].process (wl)));
        wr = toneB[1].process (toneA[1].process (lowCut[1].process (wr)));

        const float dry = gDry.getNextValue(), og = gOut.getNextValue();
        ch[0][i] = (xl * dry + wl) * og;
        if (ch[1] != nullptr) ch[1][i] = (xr * dry + wr) * og;
    }
    shownMidi.store (haveNote && detector.levelDb > -58.0f && unvoiced < holdOff ? (float) midi : -1.0f);
    shownShift1.store ((float) semi1); shownShift2.store ((float) semi2); shownGate.store (gate);
}

juce::AudioProcessorEditor* HarmonieAudioProcessor::createEditor()
{
#ifdef KB_EMBEDDED
    return new HarmonieAudioProcessorEditor (*this);
#else
    return new kb::ScaledEditor (*this, new HarmonieAudioProcessorEditor (*this));
#endif
}

#ifndef KB_EMBEDDED
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new HarmonieAudioProcessor(); }
#endif
