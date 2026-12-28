#pragma once

// Werkzeuge für Impulsantworten: umrechnen, ausrichten, minimalphasig machen,
// kürzen, angleichen und als geglätteten Frequenzgang auswerten.

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include "EQDsp.h"

namespace irtools
{
using Buf = std::vector<float>;
constexpr double maxSeconds = 0.5;
constexpr int numPoints = 160;                 // Stützstellen der Kurven, logarithmisch 20 Hz … 20 kHz
using Curve = std::array<float, numPoints>;

inline double pointFreq (int i) { return 20.0 * std::pow (1000.0, (double) i / (numPoints - 1)); }

inline Buf toMono (const juce::AudioBuffer<float>& b)
{
    Buf m ((size_t) b.getNumSamples(), 0.0f);
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (size_t i = 0; i < m.size(); ++i)
            m[i] += b.getSample (c, (int) i) / (float) b.getNumChannels();
    return m;
}

// Bandbegrenzte Umrechnung (Sinc mit Hann-Fenster). step = Quellsamples pro Zielsample.
inline Buf resample (const Buf& in, double step)
{
    if (in.empty() || std::abs (step - 1.0) < 1.0e-9)
        return in;
    const int n = (int) in.size();
    const double fc = juce::jmin (1.0, 1.0 / step);
    const double half = 24.0 / fc;
    const double pi = juce::MathConstants<double>::pi;
    Buf out ((size_t) std::ceil (n / step));
    for (size_t k = 0; k < out.size(); ++k)
    {
        const double pos = (double) k * step;
        const int a = juce::jmax (0, (int) std::ceil (pos - half)), b = juce::jmin (n - 1, (int) std::floor (pos + half));
        double sum = 0;
        for (int i = a; i <= b; ++i)
        {
            if (juce::exactlyEqual (in[(size_t) i], 0.0f)) continue;
            const double x = (double) i - pos;
            const double s = std::abs (x) < 1.0e-9 ? fc : std::sin (pi * fc * x) / (pi * x);
            sum += in[(size_t) i] * s * (0.5 + 0.5 * std::cos (pi * x / half));
        }
        out[k] = (float) sum;
    }
    return out;
}

// Auf Länge bringen, die letzten 20 % weich ausblenden
inline void cut (Buf& ir, int len)
{
    len = juce::jmax (16, len);
    if ((int) ir.size() <= len)
        return;
    ir.resize ((size_t) len);
    const int fade = juce::jmax (8, len / 5);
    for (int i = 0; i < fade; ++i)
        ir[(size_t) (len - fade + i)] *= 0.5f + 0.5f * std::cos (juce::MathConstants<float>::pi * (float) (i + 1) / (float) fade);
}

// Alle IRs auf gleiche Energie: der Vergleich zeigt den Klang, nicht die Lautstärke
inline void normalise (Buf& ir)
{
    double e = 0;
    for (float v : ir) e += (double) v * v;
    if (e < 1.0e-14) return;
    const float g = (float) (0.5 / std::sqrt (e));
    for (float& v : ir) v *= g;
}

// Minimalphasige Fassung über das reelle Cepstrum: gleicher Frequenzgang, ohne Vorlauf
inline Buf minimumPhase (const Buf& ir)
{
    if (ir.empty()) return ir;
    int order = 12;
    while ((1 << order) < (int) ir.size() * 4) ++order;
    const int n = 1 << order;
    juce::dsp::FFT fft (order);
    using C = juce::dsp::Complex<float>;
    std::vector<C> a ((size_t) n), b ((size_t) n);
    for (size_t i = 0; i < ir.size(); ++i) a[i] = { ir[i], 0.0f };
    fft.perform (a.data(), b.data(), false);
    float peak = 0;
    for (auto& v : b) peak = juce::jmax (peak, std::abs (v));
    if (peak <= 0) return ir;
    for (int i = 0; i < n; ++i) a[(size_t) i] = { std::log (juce::jmax (std::abs (b[(size_t) i]), peak * 1.0e-5f)), 0.0f };
    fft.perform (a.data(), b.data(), true);
    for (int i = 0; i < n; ++i)
    {
        const float w = (i == 0 || i == n / 2) ? 1.0f : (i < n / 2 ? 2.0f : 0.0f);
        b[(size_t) i] = { b[(size_t) i].real() * w, 0.0f };
    }
    fft.perform (b.data(), a.data(), false);
    for (auto& v : a) v = std::exp (v);
    fft.perform (a.data(), b.data(), true);
    Buf out (ir.size());
    for (size_t i = 0; i < out.size(); ++i) out[i] = b[i].real();
    return out;
}

struct Alignment { int lag = 0; bool inverted = false; };

// Verschiebung von b gegenüber a mit der größten Übereinstimmung (lag > 0: b kommt später)
inline Alignment findAlignment (const Buf& a, const Buf& b, int maxLag)
{
    const int win = juce::jmin (2048, (int) a.size(), (int) b.size());
    Alignment best;
    double bestAbs = -1;
    for (int lag = -maxLag; lag <= maxLag; ++lag)
    {
        double c = 0;
        for (int i = juce::jmax (0, -lag); i < win && i + lag < (int) b.size(); ++i)
            c += (double) a[(size_t) i] * b[(size_t) (i + lag)];
        if (std::abs (c) > bestAbs) { bestAbs = std::abs (c); best = { lag, c < 0 }; }
    }
    return best;
}

inline void advance (Buf& ir, int n)
{
    if (n > 0 && n < (int) ir.size()) ir.erase (ir.begin(), ir.begin() + n);
}

inline void filter (Buf& ir, const eq::Coeffs& c)
{
    eq::BiquadState s;
    for (float& v : ir) v = (float) s.process (c, v);
}

// Mittelwert der Kurve (dB) zwischen zwei Frequenzen
inline float bandMean (const Curve& c, double lo, double hi)
{
    float s = 0; int n = 0;
    for (int i = 0; i < numPoints; ++i)
        if (const double f = pointFreq (i); f >= lo && f <= hi) { s += c[(size_t) i]; ++n; }
    return n > 0 ? s / (float) n : 0.0f;
}

// Frequenzgang in dB, auf 1/6 Oktave geglättet, Mittel 100 Hz – 5 kHz = 0 dB
inline Curve analyse (const Buf& ir, double sr)
{
    Curve c; c.fill (-90.0f);
    if (ir.empty()) return c;
    constexpr int order = 15, n = 1 << order;
    static thread_local juce::dsp::FFT fft (order);
    std::vector<float> d ((size_t) n * 2, 0.0f);
    std::copy_n (ir.begin(), juce::jmin ((int) ir.size(), n), d.begin());
    fft.performFrequencyOnlyForwardTransform (d.data(), true);
    std::vector<double> sum ((size_t) n / 2 + 2, 0.0);
    for (int i = 0; i <= n / 2; ++i) sum[(size_t) i + 1] = sum[(size_t) i] + (double) d[(size_t) i] * d[(size_t) i];
    const double half = std::pow (2.0, 1.0 / 12.0);
    for (int i = 0; i < numPoints; ++i)
    {
        const double f = pointFreq (i);
        if (f > sr * 0.49) break;
        const int a = juce::jlimit (0, n / 2, (int) std::floor (f / half * n / sr));
        const int b = juce::jlimit (a, n / 2, (int) std::ceil (f * half * n / sr));
        c[(size_t) i] = (float) (10.0 * std::log10 ((sum[(size_t) b + 1] - sum[(size_t) a]) / (b - a + 1) + 1.0e-15));
    }
    const float m = bandMean (c, 100.0, 5000.0);
    for (float& v : c) v = juce::jmax (-90.0f, v - m);
    return c;
}

// Klangmaße für Karte und Sortierung
inline float brightness (const Curve& c) { return bandMean (c, 2500, 8000) - bandMean (c, 200, 1000); }
inline float body (const Curve& c)       { return bandMean (c, 70, 200) - bandMean (c, 200, 1000); }
inline float distance (const Curve& a, const Curve& b)
{
    float s = 0; int n = 0;
    for (int i = 0; i < numPoints; ++i)
        if (const double f = pointFreq (i); f >= 70 && f <= 9000) { const float d = a[(size_t) i] - b[(size_t) i]; s += d * d; ++n; }
    return std::sqrt (s / (float) n);
}
} // namespace irtools
