#pragma once

// Passt die Gitarre in den Mix? Verglichen wird das mittlere Spektrum: der Song ohne Gitarre gegen Amp plus Box.
// Eine Box passt gut, wenn sie dort kräftig ist, wo im Song Platz ist, und dort zurückhaltend, wo er schon voll ist,
// und wenn die Gitarre dabei noch nach Gitarre klingt (boxfit). Gemessen wird in Atlas, benutzt in allen Listen.

#include "BoxFit.h"
#include "NamData.h"

namespace mixfit
{
using irtools::Curve;

// Was das Spielen zum Frequenzgang des Amps dazutut: Saiten, Tonabnehmer, Obertöne (Mittel aus 1559 Aufnahmen)
inline const Curve& playing()
{
    static const Curve c { {
    -19.3f, -19.3f, -19.4f, -19.4f, -19.3f, -19.1f, -18.9f, -18.7f, -18.4f, -18.2f, -18.0f, -17.6f, -17.3f, -16.9f, -16.5f, -16.1f,
    -15.8f, -15.3f, -14.6f, -13.7f, -12.7f, -11.8f, -11.0f, -9.9f, -8.7f, -7.4f, -6.0f, -4.8f, -3.5f, -2.3f, -0.8f, 0.4f,
    1.5f, 2.7f, 3.9f, 4.9f, 5.8f, 6.6f, 7.4f, 8.0f, 8.5f, 8.9f, 9.1f, 9.3f, 9.3f, 9.2f, 9.1f, 9.0f,
    8.9f, 8.9f, 8.8f, 8.8f, 8.7f, 8.9f, 9.0f, 9.0f, 8.8f, 8.4f, 8.1f, 7.7f, 7.5f, 7.0f, 6.5f, 5.8f,
    5.3f, 4.8f, 4.3f, 3.7f, 3.1f, 2.6f, 1.9f, 1.3f, 0.7f, 0.2f, -0.2f, -0.4f, -0.4f, -0.5f, -0.5f, -0.6f,
    -0.6f, -0.5f, -0.5f, -0.8f, -1.1f, -1.5f, -1.9f, -2.3f, -2.6f, -2.8f, -2.9f, -3.0f, -3.2f, -3.5f, -3.8f, -4.2f,
    -4.4f, -4.7f, -4.8f, -5.1f, -5.3f, -5.5f, -5.4f, -5.3f, -5.0f, -4.7f, -4.6f, -4.5f, -4.4f, -4.6f, -4.8f, -4.9f,
    -5.1f, -5.3f, -5.7f, -6.1f, -6.5f, -6.9f, -7.2f, -7.5f, -7.8f, -8.3f, -8.9f, -9.5f, -10.2f, -10.9f, -11.7f, -12.7f,
    -14.0f, -15.3f, -16.9f, -18.5f, -20.3f, -22.1f, -23.8f, -25.5f, -27.0f, -28.3f, -29.4f, -30.3f, -31.1f, -31.9f, -32.6f, -33.5f,
    -34.1f, -34.9f, -35.6f, -36.5f, -37.4f, -38.4f, -39.5f, -40.0f, -40.0f, -40.0f, -40.0f, -40.0f, -40.0f, -40.0f, -40.0f, -40.0f
    } };
    return c;
}

// Durchschnittlicher Bandmix, Leistung je Oktave
inline Curve typicalMix()
{
    Curve c {};
    for (int i = 0; i < irtools::numPoints; ++i)
    {
        const double f = irtools::pointFreq (i);
        c[(size_t) i] = (float) (-10.0 * std::log10 (1.0 + std::pow (35.0 / f, 4.0)) - 2.2 * std::log2 (juce::jmax (90.0, f) / 90.0) - 8.0 / (1.0 + std::pow (7000.0 / f, 3.0)));
    }
    return c;
}

// Lautheit eines Spektrums (Leistung je Oktave), grob nach der K-Kurve
inline float loudness (const Curve& c)
{
    double s = 0;
    for (int i = 0; i < irtools::numPoints; ++i)
    {
        const double f = irtools::pointFreq (i);
        s += std::pow (10.0, 0.1 * (c[(size_t) i] + 4.0 / (1.0 + std::pow (1500.0 / f, 2.0)))) / (1.0 + std::pow (38.0 / f, 4.0));
    }
    return (float) (10.0 * std::log10 (s + 1.0e-20));
}

struct Mix
{
    juce::String name;
    Curve level {};                                                  // Leistung je Oktave in dB
    bool ok = false;

    static juce::File file() { return kompass::Cache::folder().getChildFile ("Mix.json"); }
    void save() const
    {
        juce::Array<juce::var> a;
        for (float v : level) a.add (juce::roundToInt (v * 100.0f) * 0.01);
        auto* o = new juce::DynamicObject();
        const juce::var root (o);
        o->setProperty ("name", name); o->setProperty ("spektrum", a);
        file().getParentDirectory().createDirectory();
        file().replaceWithText (juce::JSON::toString (root));
    }
    static void forget() { file().deleteFile(); }
    static Mix load()
    {
        Mix m;
        const auto v = juce::JSON::parse (file());
        const auto* a = v["spektrum"].getArray();
        if (a == nullptr || a->size() != irtools::numPoints) return m;
        for (int i = 0; i < irtools::numPoints; ++i) m.level[(size_t) i] = (float) (double) (*a)[i];
        m.name = v["name"].toString(); m.ok = true;
        return m;
    }
};

// Bewertet viele Boxen gegen denselben Mix. source: was vor der Box anliegt (Amp samt Spiel)
class Judge
{
public:
    Judge (const Mix& mix, const Curve& before, const std::vector<const Curve*>& boxes) : source (before)
    {
        static const Curve ref = boxfit::smooth (typicalMix());
        song = boxfit::smooth (mix.level);
        double sum = 0;
        for (int i = 0; i < irtools::numPoints; ++i)
        {
            const double f = irtools::pointFreq (i), x = std::log2 (f / 1800.0) / 1.6;
            weight[(size_t) i] = f < 120.0 || f > 7000.0 ? 0.0f : (float) (0.35 + 0.65 * std::exp (-x * x));
            sum += weight[(size_t) i];
        }
        for (float& w : weight) w /= (float) sum;
        for (size_t i = 0; i < space.size(); ++i) space[i] = song[i] - ref[i];
        centre (space);
        double e = 0;
        for (size_t i = 0; i < space.size(); ++i) e += weight[i] * space[i] * space[i];
        spread = (float) std::sqrt (e + 1.0);
        songLoud = loudness (song);
        // Mittelwert der eigenen Sammlung: Worin unterscheidet sich jede Box von den anderen?
        const size_t step = juce::jmax ((size_t) 1, boxes.size() / 400);
        std::vector<Curve> some;
        for (size_t k = 0; k < boxes.size(); k += step) some.push_back (guitar (*boxes[k]));
        for (size_t i = 0; i < usual.size(); ++i)
        {
            std::vector<float> v;
            for (auto& c : some) v.push_back (c[i]);
            if (v.empty()) break;
            std::nth_element (v.begin(), v.begin() + (std::ptrdiff_t) (v.size() / 2), v.end());
            usual[i] = v[v.size() / 2];
        }
    }
    // Spektrum der Gitarre mit dieser Box, 6 dB leiser als der Song
    Curve guitar (const Curve& box) const
    {
        Curve c {};
        for (size_t i = 0; i < c.size(); ++i) c[i] = source[i] + juce::jmax (-60.0f, box[i]);
        c = boxfit::smooth (c);
        const float g = songLoud - 6.0f - loudness (c);
        for (float& v : c) v += g;
        return c;
    }
    // klein = passt gut. tone: Abweichung vom Zielklang (boxfit::deviation)
    float rate (const Curve& box, float tone) const
    {
        const auto g = guitar (box);
        Curve d {};
        for (size_t i = 0; i < d.size(); ++i) d[i] = g[i] - usual[i];
        centre (d);
        double fill = 0, heard = 0;
        for (size_t i = 0; i < d.size(); ++i)
        {
            fill -= weight[i] * juce::jlimit (-8.0f, 8.0f, d[i]) * space[i];
            heard += weight[i] / (1.0 + std::exp (-(g[i] - song[i] + 2.0) / 4.0));
        }
        return (float) (1.1 * tone - 1.3 * fill / spread - 25.0 * heard);
    }
    const Curve& songCurve() const { return song; }
private:
    void centre (Curve& c) const
    {
        double m = 0;
        for (size_t i = 0; i < c.size(); ++i) m += weight[i] * c[i];
        for (float& v : c) v -= (float) m;
    }
    Curve source, song {}, space {}, usual {}, weight {};
    float spread = 1, songLoud = 0;
};

// Spektrum einer durchschnittlichen E-Gitarre am Ausgang des Amps, also noch ohne Box
inline const Curve& averageGuitar()
{
    static const Curve c { {
        -42.8f, -42.5f, -42.2f, -41.8f, -41.2f, -40.5f, -39.8f, -39.0f, -38.2f, -37.4f, -36.6f, -35.7f, -34.8f, -33.8f, -32.9f, -31.9f,
        -31.0f, -30.0f, -28.7f, -27.3f, -25.8f, -24.4f, -23.0f, -21.4f, -19.7f, -17.9f, -16.0f, -14.3f, -12.6f, -10.8f, -9.0f, -7.3f,
        -5.7f, -4.1f, -2.6f, -1.2f, 0.0f, 1.1f, 2.1f, 2.8f, 3.4f, 3.9f, 4.2f, 4.4f, 4.5f, 4.5f, 4.4f, 4.3f,
        4.3f, 4.2f, 4.1f, 4.1f, 4.0f, 4.1f, 4.2f, 4.1f, 4.0f, 3.7f, 3.5f, 3.2f, 3.0f, 2.6f, 2.2f, 1.7f,
        1.3f, 1.0f, 0.6f, 0.2f, -0.2f, -0.6f, -1.1f, -1.5f, -1.9f, -2.3f, -2.5f, -2.5f, -2.3f, -2.1f, -1.9f, -1.7f,
        -1.4f, -1.0f, -0.8f, -0.8f, -0.8f, -0.9f, -1.0f, -1.1f, -1.2f, -1.1f, -0.9f, -0.7f, -0.6f, -0.6f, -0.7f, -0.8f,
        -0.8f, -0.8f, -0.7f, -0.8f, -0.9f, -0.9f, -0.7f, -0.4f, -0.1f, 0.3f, 0.5f, 0.6f, 0.7f, 0.6f, 0.4f, 0.2f,
        -0.0f, -0.3f, -0.7f, -1.1f, -1.6f, -2.1f, -2.5f, -2.9f, -3.3f, -3.9f, -4.6f, -5.4f, -6.3f, -7.3f, -8.5f, -9.8f,
        -11.4f, -13.1f, -15.1f, -17.2f, -19.5f, -21.9f, -24.1f, -26.3f, -28.4f, -30.3f, -32.0f, -33.6f, -35.0f, -36.4f, -37.7f, -39.1f,
        -40.3f, -41.7f, -43.0f, -44.5f, -46.0f, -47.5f, -49.1f, -50.8f, -52.4f, -54.0f, -55.6f, -57.2f, -58.7f, -59.9f, -60.0f, -60.0f
    } };
    return c;
}
// Was vor der Box anliegt: Amp plus Spiel. Ist der Amp unbekannt, zählt der Durchschnitt
inline Curve beforeBox (const Curve* amp)
{
    if (amp == nullptr) return averageGuitar();
    Curve c = playing();
    for (size_t i = 0; i < c.size(); ++i) c[i] += (*amp)[i];
    return c;
}
inline Curve averageAmp()
{
    Curve c = averageGuitar();
    for (size_t i = 0; i < c.size(); ++i) c[i] -= playing()[i];
    return c;
}
} // namespace mixfit
