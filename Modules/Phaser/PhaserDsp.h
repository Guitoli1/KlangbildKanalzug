#pragma once
#include <cmath>
#include <array>
#include <juce_core/juce_core.h>

// Klangbild Phaser – klassischer Pedal-Phaser mit 4, 6, 8 oder 12 Allpass-Stufen.
// Jede Stufe verschiebt die Phase; zusammen mit dem trockenen Signal entstehen Kerben im
// Frequenzgang, die das LFO auf- und abwandern lässt. Rückkopplung macht die Kerben schärfer.
namespace phaser
{
constexpr int maxStages = 12;
constexpr std::array<int, 4> stageCounts { 4, 6, 8, 12 };

// Allpass erster Ordnung (bilinear), Koeffizient aus der Knickfrequenz
inline float apCoef (double fc, double sr)
{
    const double t = std::tan (juce::MathConstants<double>::pi * juce::jlimit (10.0, sr * 0.45, fc) / sr);
    return (float) ((t - 1.0) / (t + 1.0));
}

struct Chain
{
    std::array<float, maxStages> s {};
    float last = 0;
    void reset() { s.fill (0.0f); last = 0; }
    inline float process (float x, float a, int stages) noexcept
    {
        for (int k = 0; k < stages; ++k)
        {
            const float y = a * x + s[(size_t) k];
            s[(size_t) k] = x - a * y;
            x = y;
        }
        last = x;
        return x;
    }
};

struct LowPass
{
    float a = 1, z = 0;
    void set (double sr, double f) { a = (float) (1.0 - std::exp (-juce::MathConstants<double>::twoPi * f / sr)); }
    void reset() { z = 0; }
    inline float process (float x) noexcept { z += a * (x - z); return z; }
};

inline double sine (double ph) { return std::sin (juce::MathConstants<double>::twoPi * ph); }
// OTA-/Transistor-Färbung der Vintage-Pedale
inline float vintageSat (float x) { return std::tanh (1.4f * x + 0.03f) / 1.4f - 0.0214f; }

// Knickfrequenz der Allpässe: exponentiell zwischen 60 Hz und 6 kHz
inline double centreHz (double pos) { return 60.0 * std::pow (100.0, juce::jlimit (0.0, 1.0, pos)); }
}
