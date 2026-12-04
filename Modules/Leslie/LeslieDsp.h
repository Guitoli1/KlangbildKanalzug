#pragma once

// Klangbild Leslie – rotierender Lautsprecher
//  Frequenzweiche (800 Hz, LR4) teilt in Horn (Höhen) und Trommel (Tiefen).
//  Jeder Rotor: eigene Drehzahl mit Trägheit (Horn schnell, Trommel träge), Doppler über modulierte
//  Verzögerung, Lautstärke und Klangfarbe je nach Ausrichtung zum Mikrofon. Zwei Mikrofone (links/rechts).

#include <cmath>
#include <vector>
#include <array>
#include "EQDsp.h"

namespace leslie
{
constexpr double twoPi = 6.283185307179586;

class ModDelay
{
public:
    void prepare (int maxSamples) { int n = 1; while (n < maxSamples + 8) n <<= 1; buf.assign ((size_t) n, 0.0f); mask = n - 1; w = 0; }
    inline void push (float x) noexcept { w = (w + 1) & mask; buf[(size_t) w] = x; }
    inline float read (float d) const noexcept
    {
        const float pos = (float) w - d, fl = std::floor (pos), t = pos - fl;
        const int i = (int) fl;
        const float a = buf[(size_t) (i & mask)], b = buf[(size_t) ((i + 1) & mask)];
        return a + t * (b - a);
    }
private:
    std::vector<float> buf;
    int mask = 0, w = 0;
};

// Rotor mit Trägheit: Drehzahl folgt dem Ziel exponentiell (Hochlaufen/Auslaufen)
struct Rotor
{
    double hz = 0.8, phase = 0.0;
    double upCoef = 0.0, downCoef = 0.0;
    void setInertia (double sr, double upSeconds, double downSeconds)
    {
        upCoef = 1.0 - std::exp (-1.0 / (upSeconds * sr));
        downCoef = 1.0 - std::exp (-1.0 / (downSeconds * sr));
    }
    inline void step (double targetHz, double sr) noexcept
    {
        hz += (targetHz - hz) * (targetHz > hz ? upCoef : downCoef);
        phase += hz / sr;
        if (phase >= 1.0) phase -= 1.0;
    }
};
} // namespace leslie
