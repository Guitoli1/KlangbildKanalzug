#pragma once

// Welcher zweite Amp ergänzt den ersten? Beide werden gleich laut zusammengerechnet – samt Phase – und mit einem
// Zielklang verglichen. Dazu zählt, dass sie sich nicht zu ähnlich sind und sich nicht gegenseitig auslöschen.

#include "NamData.h"
#include "BoxFit.h"

namespace partner
{
using kompass::Measurement;
enum Goal { balanced = 0, clearer, thicker, numGoals };

struct Result { float score = 99; bool flip = false; irtools::Curve curve {}; };

// cab: beide Profile bringen ihre Box schon mit
inline const irtools::Curve& target (int goal, bool cab = false)
{
    static const std::array<irtools::Curve, 2 * numGoals> all = []
    {
        // mittlerer Frequenzgang von 249 Amp-Profilen ohne Box, geglättet
        const irtools::Curve typical { {
            -23.5f, -23.2f, -22.8f, -22.4f, -21.9f, -21.4f, -20.9f, -20.3f, -19.8f, -19.2f, -18.6f, -18.1f, -17.5f, -16.9f, -16.4f, -15.8f,
            -15.2f, -14.7f, -14.1f, -13.6f, -13.1f, -12.6f, -12.0f, -11.5f, -11.0f, -10.5f, -10.0f, -9.5f, -9.1f, -8.6f, -8.2f, -7.7f,
            -7.2f, -6.8f, -6.5f, -6.1f, -5.8f, -5.5f, -5.3f, -5.2f, -5.1f, -5.0f, -4.9f, -4.9f, -4.8f, -4.7f, -4.7f, -4.7f,
            -4.7f, -4.7f, -4.7f, -4.7f, -4.7f, -4.8f, -4.9f, -4.9f, -4.8f, -4.7f, -4.6f, -4.5f, -4.5f, -4.4f, -4.3f, -4.1f,
            -4.0f, -3.8f, -3.7f, -3.5f, -3.3f, -3.2f, -3.0f, -2.8f, -2.6f, -2.5f, -2.3f, -2.1f, -1.9f, -1.6f, -1.4f, -1.1f,
            -0.8f, -0.5f, -0.3f, 0.0f, 0.3f, 0.6f, 0.9f, 1.2f, 1.4f, 1.7f, 2.0f, 2.3f, 2.6f, 2.9f, 3.1f, 3.4f,
            3.6f, 3.9f, 4.1f, 4.3f, 4.4f, 4.6f, 4.7f, 4.8f, 4.9f, 5.0f, 5.1f, 5.1f, 5.1f, 5.2f, 5.2f, 5.1f,
            5.1f, 5.0f, 5.0f, 5.0f, 4.9f, 4.8f, 4.7f, 4.6f, 4.5f, 4.4f, 4.3f, 4.1f, 3.9f, 3.6f, 3.2f, 2.9f,
            2.6f, 2.2f, 1.8f, 1.3f, 0.8f, 0.2f, -0.3f, -0.8f, -1.4f, -2.0f, -2.6f, -3.3f, -3.9f, -4.5f, -5.1f, -5.6f,
            -6.2f, -6.8f, -7.4f, -8.0f, -8.6f, -9.1f, -9.6f, -10.0f, -10.3f, -10.5f, -10.6f, -10.4f, -10.1f, -9.7f, -9.3f, -8.9f
        } };
        std::array<irtools::Curve, 2 * numGoals> r;
        for (size_t i = 0; i < r.size(); ++i) r[i] = i < numGoals ? typical : boxfit::target (boxfit::balanced);
        for (int i = 0; i < irtools::numPoints; ++i)
        {
            const double f = irtools::pointFreq (i);
            auto bell = [f] (double f0, double w, double g) { const double x = std::log2 (f / f0) / w; return (float) (g * std::exp (-x * x)); };
            for (size_t k : { (size_t) 0, (size_t) numGoals })
            {
                r[k + clearer][(size_t) i] += bell (3200, 1.0, 2.5) - bell (250, 1.0, 1.5);
                r[k + thicker][(size_t) i] += bell (180, 1.0, 3.0) + bell (700, 0.8, 1.0);
            }
        }
        return r;
    }();
    return all[(size_t) (juce::jlimit (0, numGoals - 1, goal) + (cab ? numGoals : 0))];
}

inline float deviation (const irtools::Curve& c, const irtools::Curve& z)
{
    double m = 0, e = 0; int n = 0;
    auto in = [] (int i) { const double f = irtools::pointFreq (i); return f >= 80 && f <= 8000; };
    for (int i = 0; i < irtools::numPoints; ++i) if (in (i)) { m += c[(size_t) i] - z[(size_t) i]; ++n; }
    m /= n;
    for (int i = 0; i < irtools::numPoints; ++i) if (in (i)) { const double d = c[(size_t) i] - z[(size_t) i] - m; e += d * d; }
    return (float) std::sqrt (e / n);
}

// aligned: gleicht der Player die Laufzeit aus (Kompass), oder bleibt sie, wie sie ist (Duo)?
inline Result rate (const Measurement& a, const Measurement& b, int goal, bool aligned)
{
    Result r;
    const float ga = juce::Decibels::decibelsToGain (-kompass::loudnessAt (a, -24.0f)), gb = juce::Decibels::decibelsToGain (-kompass::loudnessAt (b, -24.0f));
    irtools::Buf ia (a.impulse.begin(), a.impulse.end()), ib (b.impulse.begin(), b.impulse.end());
    for (float& v : ia) v *= ga;
    for (float& v : ib) v *= gb;
    int lag = 0;
    if (aligned)
    {
        const auto al = irtools::findAlignment (ia, ib, 48);
        lag = al.lag; r.flip = al.inverted;
    }
    else
    {
        double c = 0;
        for (size_t i = 0; i < ia.size(); ++i) c += (double) ia[i] * ib[i];
        r.flip = c < 0;
    }
    irtools::Buf sum (ia.size(), 0.0f);
    double ea = 0, eb = 0, es = 0;
    for (int i = 0; i < (int) sum.size(); ++i)
    {
        const int j = i + lag;
        const float y = j >= 0 && j < (int) ib.size() ? (r.flip ? -ib[(size_t) j] : ib[(size_t) j]) : 0.0f;
        sum[(size_t) i] = ia[(size_t) i] + y;
        ea += (double) ia[(size_t) i] * ia[(size_t) i]; eb += (double) y * y; es += (double) sum[(size_t) i] * sum[(size_t) i];
    }
    r.curve = boxfit::smooth (irtools::analyse (sum, 48000.0));
    const float gainDiff = b.gain - a.gain, unlike = kompass::distance (a, b);
    float s = deviation (r.curve, target (goal, a.cab > 0.5f));
    s += 0.7f * juce::jmax (0.0f, 3.0f - unlike) + 0.25f * juce::jmax (0.0f, unlike - 12.0f);          // weder Zwilling noch Fremdkörper
    s += 1.2f * juce::jmax (0.0f, 1.0f - (float) (10.0 * std::log10 ((es + 1.0e-20) / (ea + eb + 1.0e-20))));   // +3 dB wäre perfekt gleichphasig
    if (goal == clearer) s += 0.12f * juce::jmax (0.0f, std::abs (gainDiff + juce::jmin (28.0f, a.gain)) - 14.0f);          // klarer heißt vor allem: weniger Zerre
    if (goal == thicker) s += 0.08f * juce::jmax (0.0f, -gainDiff - 5.0f);
    if ((a.cab > 0.5f) != (b.cab > 0.5f)) s += 4.0f;                                                    // mit und ohne Box passt nicht zusammen
    r.score = s;
    return r;
}

// Rang in der eigenen Sammlung: beste 5 %, beste 20 %, obere Hälfte (scores aufsteigend sortiert)
inline int rank (const std::vector<float>& scores, float s)
{
    auto limit = [&scores] (double part) { return scores[(size_t) juce::jmin ((double) scores.size() - 1.0, part * (double) scores.size())]; };
    return s <= limit (0.05) ? 0 : s <= limit (0.2) ? 1 : s <= limit (0.5) ? 2 : 3;
}
inline const char* rankName (int r) { static const char* const n[] = { "ergänzt sehr gut", "ergänzt gut", "geht", "passt weniger" }; return n[juce::jlimit (0, 3, r)]; }
inline juce::Colour rankColour (int r) { const juce::uint32 c[] = { 0xff9ddc62, 0xffd8d060, 0xffb8935a, 0xff7a6656 }; return juce::Colour (c[juce::jlimit (0, 3, r)]); }
} // namespace partner
