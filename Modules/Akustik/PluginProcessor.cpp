#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "ScaledEditor.h"

namespace
{
kb::Layout createLayout()
{
    kb::Layout l;
    kb::addPercent (l, "body", "Korpus", 65.0f);
    kb::addPercent (l, "tame", "Entsch\xc3\xa4rfen", 50.0f);
    kb::addChoice (l, "shape", "Korpusform", { "Parlor", "Konzert (OM)", "Dreadnought", "Jumbo", "Nylon" }, 2);
    kb::addBool (l, "electric", "E-Gitarre als Quelle", false);
    kb::addDb (l, "bass", "Bass", 12.0f, 0.0f);
    kb::addDb (l, "air", "Luft", 12.0f, 0.0f);
    kb::addPercent (l, "room", "Raum", 15.0f);
    kb::addPercent (l, "width", "Breite", 50.0f);
    kb::addBool (l, "notch", "Kerbe gegen R\xc3\xbc" "ckkopplung", false);
    juce::NormalisableRange<float> hz (60.0f, 600.0f, 1.0f); hz.setSkewForCentre (180.0f);
    kb::addFloat (l, "notchHz", "Kerbe Frequenz", hz, 180.0f, [] (float v) { return juce::String (juce::roundToInt (v)) + " Hz"; });
    kb::addDb (l, "out", "Ausgang", 12.0f, 0.0f);
    return l;
}
}

const std::vector<kb::Preset>& AkustikAudioProcessor::presetList()
{
    auto P = [] (const char* n, float body, float tame, int shape, bool el, float bass, float air, float room, float width, float out)
    {
        return kb::Preset { n, { { "body", body }, { "tame", tame }, { "shape", (float) shape }, { "electric", el ? 1.0f : 0.0f }, { "bass", bass },
                                 { "air", air }, { "room", room }, { "width", width }, { "out", out } } };
    };
    static const std::vector<kb::Preset> p = {
        //                                                         Korpus Entsch. Form E-Git Bass Luft Raum Breite Aus
        P ("Standard \xe2\x80\x93 Dreadnought",                      65,  50, 2, false,  0,    0,  15,  50, 0),
        P ("Strumming \xe2\x80\x93 Platz im Band-Mix",               50,  60, 2, false, -4,    2,   5,  40, 0),
        P ("Fingerpicking \xe2\x80\x93 warm und nah",                75,  45, 1, false,  1,    1,  20,  60, 0),
        P ("Solo-Gitarre \xe2\x80\x93 voll und breit",               80,  50, 3, false,  1,    2,  30,  90, 0),
        P ("Parlor-Blues \xe2\x80\x93 mittig und trocken",           80,  40, 0, false, -1,   -1,   8,  30, 0),
        P ("Nylon \xe2\x80\x93 rund",                                80,  65, 4, false,  1,   -2,  20,  45, 0),
        P ("Live \xe2\x80\x93 schlank und durchsetzungsf\xc3\xa4hig", 40, 65, 1, false, -5,    1,   0,   0, 0),
        P ("Nur Quaken weg \xe2\x80\x93 Piezo pur",                   0,  75, 2, false,  0,    0,   0,   0, 0),
        P ("E-Gitarre wird Akustik \xe2\x80\x93 Hals-Tonabnehmer",   85,  25, 2, true,  -2,    2,  18,  60, 0),
        P ("E-Gitarre wird Akustik \xe2\x80\x93 hell, Strat",        75,  35, 1, true,  -3,    3,  12,  50, 0),
    };
    return p;
}

AkustikAudioProcessor::AkustikAudioProcessor() : PluginBase ("Klangbild Akustik", "KlangbildAkustik", createLayout(), presetList()) { tail = 0.6; }

void AkustikAudioProcessor::Tone::set (double sr, bool electric, float bassDb, float airDb, bool notchOn, float notchHz)
{
    using B = akustik::Biquad;
    // E-Gitarre: Mittenbauch und Tonabnehmer-Resonanz herausnehmen, fehlende Höhen zurückgeben
    pre[0].set (B::bell, sr, 420.0, 0.6, electric ? -5.0 : 0.0);
    pre[1].set (B::bell, sr, 2700.0, 0.9, electric ? -4.0 : 0.0);
    pre[2].set (B::highShelf, sr, 5200.0, 0.7, electric ? 11.0 : 0.0);
    pre[3].set (B::bell, sr, 1500.0, 0.8, electric ? 0.0 : -3.0);       // Piezo: feste, sanfte Nasal-Senke
    low.set (B::lowShelf, sr, 170.0, 0.7, bassDb);
    high.set (B::highShelf, sr, 7000.0, 0.7, airDb);
    notch.set (B::bell, sr, notchHz, 7.0, notchOn ? -18.0 : 0.0);
    dryHp.set (B::highpass, sr, 45.0, 0.707);
}

void AkustikAudioProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    lastShape = (int) value ("shape");
    body.prepare (sr); body.setShape (lastShape); shapeFade = 1;
    tamer.prepare (sr); room.prepare (sr);
    tone = {};
    last = { -1000, -1000, -1000, -1000, -1000 };
    for (auto* s : { &gBody, &gTame, &gRoom, &gWidth, &gOut }) s->reset (sr, 0.05);
    gBody.setCurrentAndTargetValue (value ("body") * 0.01f);
    gTame.setCurrentAndTargetValue (value ("tame") * 0.01f);
    gRoom.setCurrentAndTargetValue (value ("room") * 0.01f);
    gWidth.setCurrentAndTargetValue (value ("width") * 0.01f);
    gOut.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (value ("out")));
}

void AkustikAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int inCh = getTotalNumInputChannels(), outCh = juce::jmin (2, getTotalNumOutputChannels());
    if (n == 0 || outCh == 0) return;
    if (inCh == 1 && outCh == 2) buffer.copyFrom (1, 0, buffer, 0, 0, n);

    const std::array<float, 5> now { value ("electric"), value ("bass"), value ("air"), value ("notch"), value ("notchHz") };
    if (now != last) { last = now; tone.set (sr, now[0] > 0.5f, now[1], now[2], now[3] > 0.5f, now[4]); }
    gBody.setTargetValue (value ("body") * 0.01f);
    gTame.setTargetValue (value ("tame") * 0.01f);
    gRoom.setTargetValue (value ("room") * 0.01f);
    gWidth.setTargetValue (value ("width") * 0.01f);
    gOut.setTargetValue (juce::Decibels::decibelsToGain (value ("out")));
    const int shape = (int) value ("shape");
    const float fadeStep = (float) (1.0 / (0.02 * sr));

    float* ch[2] = { buffer.getWritePointer (0), outCh > 1 ? buffer.getWritePointer (1) : nullptr };
    for (int i = 0; i < n; ++i)
    {
        float l = ch[0][i], r = ch[1] != nullptr ? ch[1][i] : l;
        for (auto& f : tone.pre) { l = f.process (l, 0); r = f.process (r, 1); }
        l = tone.dryHp.process (l, 0); r = tone.dryHp.process (r, 1);
        const float ta = gTame.getNextValue();
        tamer.process (l, r, ta);

        // Formwechsel: Korpus kurz aus- und mit den neuen Moden wieder einblenden
        if (shape != lastShape)
        {
            shapeFade -= fadeStep;
            if (shapeFade <= 0) { shapeFade = 0; lastShape = shape; body.setShape (shape); body.reset(); }
        }
        else shapeFade = juce::jmin (1.0f, shapeFade + fadeStep);

        const float k = gBody.getNextValue(), w = gWidth.getNextValue(), rm = gRoom.getNextValue();
        float m = 0, s = 0;
        body.process (0.5f * (l + r), m, s);
        const float bg = k * bodyGain * shapeFade, dg = 1.0f - 0.62f * k;
        l = l * dg + bg * (m + 2.2f * w * s);
        r = r * dg + bg * (m - 2.2f * w * s);
        l = tone.high.process (tone.low.process (l, 0), 0);
        r = tone.high.process (tone.low.process (r, 1), 1);

        float el = 0, er = 0;
        room.process (0.5f * (l + r), el, er);
        const float rg = 0.75f * rm * rm + 0.15f * rm;
        const float em = 0.5f * (el + er), es = 0.5f * (el - er) * (0.3f + 0.7f * w);
        l += rg * (em + es); r += rg * (em - es);
        l = tone.notch.process (l, 0); r = tone.notch.process (r, 1);

        // Ausgleich: Entschärfen und Korpus nehmen Pegel weg, das Umschalten soll gleich laut bleiben
        const float og = gOut.getNextValue() * (1.0f + 0.30f * ta + 0.38f * k) * (now[0] > 0.5f ? 1.25f : 1.0f);
        if (ch[1] != nullptr) { ch[0][i] = l * og; ch[1][i] = r * og; }
        else ch[0][i] = 0.5f * (l + r) * og;
    }
    for (int k = 0; k < akustik::Tamer::bands; ++k) shownCut[(size_t) k].store (tamer.reduction (k));
}

juce::AudioProcessorEditor* AkustikAudioProcessor::createEditor()
{
#ifdef KB_EMBEDDED
    return new AkustikAudioProcessorEditor (*this);
#else
    return new kb::ScaledEditor (*this, new AkustikAudioProcessorEditor (*this));
#endif
}

#ifndef KB_EMBEDDED
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new AkustikAudioProcessor(); }
#endif
