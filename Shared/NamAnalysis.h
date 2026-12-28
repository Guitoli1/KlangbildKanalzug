#pragma once

// Misst, wie ein NAM-Profil klingt und reagiert: Frequenzgang bei leisem und lautem Spiel, Verzerrung und
// Ausgangspegel über dem Eingangspegel. Die Messwerte selbst beschreibt NamData.h.

#include <juce_core/juce_core.h>
#include <juce_dsp/juce_dsp.h>
#include "NAM/dsp.h"
#include "NAM/get_dsp.h"
#include "NamData.h"
#include "LoudnessDsp.h"

namespace kompass
{
// Wie zerklüftet die Kurve zwischen 400 Hz und 5 kHz ist (Abweichung in dB von ihrem gleitenden Mittel über gut eine Oktave).
// Ein Lautsprecher vor dem Mikrofon macht viele kleine Berge und Täler, ein Amp allein nicht.
inline float ripple (const irtools::Curve& c)
{
    constexpr int half = 9;
    float e = 0; int n = 0;
    for (int i = half; i < irtools::numPoints - half; ++i)
    {
        const double f = irtools::pointFreq (i);
        if (f < 400 || f > 5000) continue;
        float mean = 0;
        for (int k = -half; k <= half; ++k) mean += c[(size_t) (i + k)];
        const float d = c[(size_t) i] - mean / (float) (2 * half + 1);
        e += d * d; ++n;
    }
    return std::sqrt (e / (float) n);
}

// Rosa Rauschen, bandbegrenzt auf 25 Hz – 18 kHz, gleichbleibend (fester Startwert), Effektivwert 1
inline std::vector<double> testNoise (int n, double sr)
{
    juce::Random rnd (20);
    std::vector<double> v ((size_t) n);
    double b0 = 0, b1 = 0, b2 = 0;
    eq::BiquadState hs, ls;
    const auto hp = eq::makeHighPass (sr, 25.0, 0.7071), lp = eq::makeLowPass (sr, juce::jmin (18000.0, sr * 0.42), 0.7071);
    double e = 0;
    for (auto& x : v)
    {
        const double w = rnd.nextDouble() * 2.0 - 1.0;
        b0 = 0.99765 * b0 + w * 0.0990460; b1 = 0.96300 * b1 + w * 0.2965164; b2 = 0.57000 * b2 + w * 1.0526913;
        x = ls.process (lp, hs.process (hp, b0 + b1 + b2 + w * 0.1848));
        e += x * x;
    }
    const double g = std::sqrt ((double) n / e);
    for (auto& x : v) x *= g;
    return v;
}

// stop wird zwischendurch gefragt, damit das Einlesen sofort abgebrochen werden kann
inline bool measure (nam::DSP& model, double sr, Measurement& m, const std::function<bool()>& stop = {})
{
    constexpr int block = 512, order = 13, N = 1 << order;           // 8192 Punkte: 5,9 Hz Auflösung bei 48 kHz
    if (model.NumInputChannels() != 1 || model.NumOutputChannels() != 1) return false;
    model.Reset (sr, block);
    auto run = [&] (std::vector<double>& in, std::vector<double>& out)
    {
        out.resize (in.size());
        for (size_t p = 0; p < in.size(); p += (size_t) block)
        {
            if (stop && stop()) return false;
            double* i[] = { in.data() + p }; double* o[] = { out.data() + p };
            model.process (i, o, (int) juce::jmin ((size_t) block, in.size() - p));
        }
        for (double v : out) if (! std::isfinite (v)) return false;
        return true;
    };

    // 1. Frequenzgang aus Kreuz- und Eigenleistung: zeigt den Amp selbst, die Oberwellen mitteln sich heraus
    juce::dsp::FFT fft (order);
    using C = juce::dsp::Complex<float>;
    const int len = N * 4, lead = 4096;
    const auto noise = testNoise (lead + len, sr);
    std::vector<double> in, out;
    std::vector<float> win ((size_t) N);
    for (int i = 0; i < N; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) N);
    for (int pass = 0; pass < 2; ++pass)
    {
        const double g = std::pow (10.0, (pass == 0 ? softDb : loudDb) / 20.0);
        in = noise;
        for (auto& v : in) v *= g;
        if (! run (in, out)) return false;

        std::vector<C> a ((size_t) N), A ((size_t) N), B ((size_t) N), cross ((size_t) N);
        std::vector<float> self ((size_t) N, 0.0f);
        double mean = 0;
        for (size_t i = (size_t) lead; i < out.size(); ++i) mean += out[i];
        mean /= (double) len;
        for (int p = lead; p + N <= lead + len; p += N / 4)
        {
            for (int i = 0; i < N; ++i) a[(size_t) i] = { (float) in[(size_t) (p + i)] * win[(size_t) i], 0.0f };
            fft.perform (a.data(), A.data(), false);
            for (int i = 0; i < N; ++i) a[(size_t) i] = { (float) (out[(size_t) (p + i)] - mean) * win[(size_t) i], 0.0f };
            fft.perform (a.data(), B.data(), false);
            for (int i = 0; i < N; ++i) { cross[(size_t) i] += B[(size_t) i] * std::conj (A[(size_t) i]); self[(size_t) i] += std::norm (A[(size_t) i]); }
        }
        float top = 0;
        for (float v : self) top = juce::jmax (top, v);
        for (int i = 0; i < N; ++i) cross[(size_t) i] /= self[(size_t) i] + top * 1.0e-7f;
        fft.perform (cross.data(), a.data(), true);                  // Impulsantwort des linearen Anteils
        irtools::Buf ir ((size_t) N / 4, 0.0f);                      // die ersten 43 ms, weich ausgeblendet
        for (size_t i = 0; i < ir.size(); ++i) ir[i] = a[i].real();
        irtools::cut (ir, (int) ir.size() - 1);
        (pass == 0 ? m.soft : m.loud) = irtools::analyse (ir, sr);
        if (pass == 1)
        {
            auto r = irtools::resample (ir, sr / 48000.0);
            irtools::cut (r, impulseLength);
            m.impulse.fill (0.0f);
            std::copy_n (r.begin(), juce::jmin (r.size(), m.impulse.size()), m.impulse.begin());
            loudness::Meter meter;
            meter.prepare (sr, 2);
            for (size_t i = (size_t) lead; i < out.size(); ++i) { const auto v = (float) (out[i] - mean); meter.process (v, v, true); }
            m.lufs = (float) juce::jlimit (-70.0, 20.0, meter.integrated);
        }
    }
    m.bright = irtools::brightness (m.loud);
    m.body = irtools::body (m.loud);
    m.cab = irtools::bandMean (m.loud, 7500, 11000) - irtools::bandMean (m.loud, 1500, 4000) < -10.0f && ripple (m.loud) > 1.5f ? 1.0f : 0.0f;

    // 2. Ton von 220 Hz, Stufe für Stufe lauter: Wie viel kommt an Oberwellen dazu, wie laut wird es?
    const int period = juce::roundToInt (sr / 220.0), settle = period * 9, take = period * 9;
    in.assign ((size_t) ((settle + take) * numLevels), 0.0);
    const double w = juce::MathConstants<double>::twoPi / period;
    for (size_t i = 0; i < in.size(); ++i)
        in[i] = std::sin (w * (double) i) * std::pow (10.0, levelDb ((int) i / (settle + take)) / 20.0);
    if (! run (in, out)) return false;
    for (int l = 0; l < numLevels; ++l)
    {
        const size_t from = (size_t) (l * (settle + take) + settle);
        double dc = 0, s = 0, c = 0, e = 0;
        for (int i = 0; i < take; ++i) dc += out[from + (size_t) i];
        dc /= take;
        for (int i = 0; i < take; ++i)
        {
            const double v = out[from + (size_t) i] - dc, ph = w * (double) (from + (size_t) i);
            s += v * std::sin (ph); c += v * std::cos (ph); e += v * v;
        }
        e /= take;
        const double fund = 2.0 * (s * s + c * c) / ((double) take * take);
        m.thd[(size_t) l] = (float) (100.0 * std::sqrt (juce::jlimit (0.0, 1.0, e > 1.0e-16 ? 1.0 - fund / e : 0.0)));
        m.out[(size_t) l] = (float) (10.0 * std::log10 (e + 1.0e-16));
    }

    // Klangmaße: Zerre über dem üblichen Spielbereich (−36 … −9 dBFS), 1 % = 0, 45 % = 100
    double g = 0; int n = 0;
    for (int l = 0; l < numLevels; ++l)
        if (levelDb (l) >= -36.0f && levelDb (l) <= -9.0f)
        {
            g += juce::jlimit (0.0, 1.0, std::log (juce::jmax (0.01, (double) m.thd[(size_t) l])) / std::log (45.0));
            ++n;
        }
    m.gain = (float) (100.0 * g / n);
    const auto at = [&m] (float db) { return m.out[(size_t) juce::roundToInt ((db + 48.0f) / 3.0f)]; };
    m.dynamics = juce::jlimit (0.0f, 130.0f, 100.0f * (at (-12.0f) - at (-36.0f)) / 24.0f);
    return true;
}

} // namespace kompass
