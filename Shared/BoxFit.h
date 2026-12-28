#pragma once

// Welche Box passt zu welchem Amp? Amp-Kurve plus IR-Kurve ergeben den Gesamtklang; der wird mit einem Zielklang verglichen.
// Der Zielklang ist aus Daten gewonnen: mittlerer Frequenzgang von 249 Amp-Profilen plus der von 730 abgenommenen Boxen.

#include "IrTools.h"

namespace boxfit
{
using irtools::Curve;
enum Target { balanced = 0, cutting, soft, numTargets };

// gleitendes Mittel über gut eine halbe Oktave: das Ohr stört sich nicht an einzelnen Zacken
inline Curve smooth (const Curve& c)
{
    Curve o {};
    for (int i = 0; i < irtools::numPoints; ++i)
    {
        float s = 0;
        for (int k = -4; k <= 4; ++k) s += c[(size_t) juce::jlimit (0, irtools::numPoints - 1, i + k)];
        o[(size_t) i] = s / 9.0f;
    }
    return o;
}

inline const Curve& target (int t)
{
    static const std::array<Curve, numTargets> all = []
    {
        const Curve typical { {
    -56.8f, -56.4f, -55.8f, -55.1f, -54.2f, -53.3f, -52.4f, -51.4f, -50.4f, -49.3f, -48.2f, -47.0f, -45.8f, -44.5f, -43.2f, -41.7f,
    -40.2f, -38.5f, -36.9f, -35.1f, -33.4f, -31.6f, -29.7f, -27.9f, -26.0f, -24.1f, -22.3f, -20.4f, -18.5f, -16.6f, -14.7f, -12.8f,
    -10.9f, -9.2f, -7.5f, -6.0f, -4.6f, -3.5f, -2.5f, -1.8f, -1.4f, -1.0f, -0.8f, -0.6f, -0.6f, -0.6f, -0.8f, -0.9f,
    -1.2f, -1.5f, -1.9f, -2.2f, -2.6f, -3.1f, -3.5f, -3.9f, -4.2f, -4.4f, -4.6f, -4.8f, -5.0f, -5.1f, -5.3f, -5.4f,
    -5.6f, -5.7f, -6.0f, -6.2f, -6.4f, -6.6f, -6.8f, -7.1f, -7.3f, -7.4f, -7.3f, -7.0f, -6.5f, -6.0f, -5.4f, -4.7f,
    -4.0f, -3.3f, -2.6f, -2.1f, -1.7f, -1.5f, -1.2f, -0.9f, -0.6f, -0.0f, 0.5f, 1.0f, 1.4f, 1.7f, 1.9f, 2.1f,
    2.4f, 2.7f, 2.9f, 3.1f, 3.3f, 3.6f, 4.1f, 4.7f, 5.4f, 6.0f, 6.5f, 6.8f, 7.1f, 7.3f, 7.4f, 7.4f,
    7.3f, 7.2f, 7.1f, 7.0f, 6.9f, 6.8f, 6.7f, 6.7f, 6.5f, 6.3f, 5.9f, 5.4f, 4.7f, 3.8f, 2.8f, 1.6f,
    0.2f, -1.4f, -3.3f, -5.4f, -7.8f, -10.2f, -12.6f, -15.0f, -17.2f, -19.2f, -21.1f, -22.9f, -24.6f, -26.1f, -27.6f, -29.1f,
    -30.5f, -32.0f, -33.5f, -35.2f, -37.0f, -38.9f, -40.8f, -42.8f, -44.8f, -47.0f, -49.3f, -51.3f, -53.1f, -54.5f, -55.7f, -56.6f
        } };
        std::array<Curve, numTargets> r;
        r.fill (typical);
        for (int i = 0; i < irtools::numPoints; ++i)
        {
            const double f = irtools::pointFreq (i);
            auto bell = [f] (double f0, double w, double g) { const double x = std::log2 (f / f0) / w; return g * std::exp (-x * x); };
            r[cutting][(size_t) i] += (float) (bell (2300, 0.8, 4.0) - bell (220, 0.9, 3.0));                                   // mehr Mitten, schlanker Bass
            r[soft][(size_t) i]    += (float) (bell (250, 0.9, 1.5) - 5.0 / (1.0 + std::exp (-std::log2 (f / 2600.0) / 0.35)));   // runder, weniger Höhen
        }
        return r;
    }();
    return all[(size_t) juce::jlimit (0, numTargets - 1, t)];
}

inline Curve combine (const Curve& amp, const Curve& ir)
{
    Curve c {};
    for (size_t i = 0; i < c.size(); ++i) c[i] = amp[i] + ir[i];
    c = smooth (c);
    const float m = irtools::bandMean (c, 100.0, 5000.0);
    for (float& v : c) v -= m;
    return c;
}

// Abweichung vom Zielklang in dB (Effektivwert, 80 Hz – 8 kHz, an den Rändern halb gewichtet); klein = passt gut
inline float deviation (const Curve& amp, const Curve& ir, int t)
{
    const auto c = combine (amp, ir);
    const auto& z = target (t);
    double w = 0, m = 0, e = 0;
    auto weight = [] (double f) { return f < 80.0 || f > 8000.0 ? 0.0 : f < 110.0 || f > 6000.0 ? 0.5 : 1.0; };
    for (int i = 0; i < irtools::numPoints; ++i) { const double g = weight (irtools::pointFreq (i)); w += g; m += g * (c[(size_t) i] - z[(size_t) i]); }
    m /= w;
    for (int i = 0; i < irtools::numPoints; ++i) { const double g = weight (irtools::pointFreq (i)), d = c[(size_t) i] - z[(size_t) i] - m; e += g * d * d; }
    return (float) std::sqrt (e / w);
}
} // namespace boxfit
