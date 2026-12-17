#pragma once
#include <cmath>
#include <vector>
#include <juce_core/juce_core.h>

// Klangbild Analog – Eimerketten-Delay (BBD) wie die klassischen Analog-Delay-Pedale:
// dunkle, weiche Wiederholungen, die in der Schleife immer wärmer werden, leichte Modulation,
// Zeitänderungen „ziehen“ die Tonhöhe wie bei einem echten Pedal.
namespace analog
{
struct DelayLine
{
    std::vector<float> buf;
    int w = 0, mask = 0;
    void prepare (int maxSamples)
    {
        int n = 1; while (n < maxSamples + 8) n <<= 1;
        buf.assign ((size_t) n, 0.0f); mask = n - 1; w = 0;
    }
    void clear() { std::fill (buf.begin(), buf.end(), 0.0f); }
    inline void push (float x) { buf[(size_t) w] = x; w = (w + 1) & mask; }
    inline float read (double d) const   // d ≥ 1 Sample, kubisch interpoliert
    {
        double rp = (double) w - d;
        while (rp < 0) rp += (double) (mask + 1);
        const int i1 = (int) rp;
        const float f = (float) (rp - i1);
        const float y0 = buf[(size_t) ((i1 - 1) & mask)], y1 = buf[(size_t) (i1 & mask)];
        const float y2 = buf[(size_t) ((i1 + 1) & mask)], y3 = buf[(size_t) ((i1 + 2) & mask)];
        const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + y1;
    }
};

// Tiefpass/Hochpass 2. Ordnung (Butterworth)
struct Filter
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void lowPass (double sr, double f)
    {
        const double w = juce::MathConstants<double>::twoPi * juce::jlimit (20.0, sr * 0.45, f) / sr, c = std::cos (w), al = std::sin (w) / (2.0 * 0.7071), a0 = 1 + al;
        b0 = (1 - c) * 0.5 / a0; b1 = (1 - c) / a0; b2 = b0; a1 = -2 * c / a0; a2 = (1 - al) / a0;
    }
    void highPass (double sr, double f)
    {
        const double w = juce::MathConstants<double>::twoPi * juce::jlimit (10.0, sr * 0.45, f) / sr, c = std::cos (w), al = std::sin (w) / (2.0 * 0.7071), a0 = 1 + al;
        b0 = (1 + c) * 0.5 / a0; b1 = -(1 + c) / a0; b2 = b0; a1 = -2 * c / a0; a2 = (1 - al) / a0;
    }
    inline float process (float x)
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return (float) y;
    }
    void reset() { z1 = z2 = 0; }
};

// Sättigung der Eimerkette: weich, leicht unsymmetrisch – begrenzt auch die Selbstoszillation
inline float bbdSat (float x) { return std::tanh (1.1f * x + 0.03f) / 1.1f - 0.0273f; }
inline double sine (double ph) { return std::sin (juce::MathConstants<double>::twoPi * ph); }
} // namespace analog
