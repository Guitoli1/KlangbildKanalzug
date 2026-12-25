#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <vector>

// Klangbild Akustik: Korpus-Klang aus nachgebildeten Eigenschwingungen (Luft im Schallloch, Decke, Boden),
// dynamische Entschärfung des Piezo-„Quakens“, Kerbfilter gegen Rückkopplung und ein kleiner Raum
namespace akustik
{
constexpr double pi = 3.14159265358979323846;

struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1[2] {}, z2[2] {};
    enum Type { lowpass, highpass, bell, lowShelf, highShelf, bandpass };
    void set (Type type, double sr, double f, double q, double db = 0)
    {
        const double w = 2.0 * pi * std::clamp (f, 5.0, sr * 0.45) / sr, c = std::cos (w), al = std::sin (w) / (2.0 * q);
        const double A = std::pow (10.0, db / 40.0), sq = 2.0 * std::sqrt (A) * al;
        double a0 = 1;
        switch (type)
        {
            case lowpass:   b0 = (1 - c) / 2; b1 = 1 - c; b2 = b0; a0 = 1 + al; a1 = -2 * c; a2 = 1 - al; break;
            case highpass:  b0 = (1 + c) / 2; b1 = -(1 + c); b2 = b0; a0 = 1 + al; a1 = -2 * c; a2 = 1 - al; break;
            case bandpass:  b0 = al; b1 = 0; b2 = -al; a0 = 1 + al; a1 = -2 * c; a2 = 1 - al; break;
            case bell:      b0 = 1 + al * A; b1 = -2 * c; b2 = 1 - al * A; a0 = 1 + al / A; a1 = -2 * c; a2 = 1 - al / A; break;
            case lowShelf:  b0 = A * ((A + 1) - (A - 1) * c + sq); b1 = 2 * A * ((A - 1) - (A + 1) * c); b2 = A * ((A + 1) - (A - 1) * c - sq);
                            a0 = (A + 1) + (A - 1) * c + sq; a1 = -2 * ((A - 1) + (A + 1) * c); a2 = (A + 1) + (A - 1) * c - sq; break;
            case highShelf: b0 = A * ((A + 1) + (A - 1) * c + sq); b1 = -2 * A * ((A - 1) + (A + 1) * c); b2 = A * ((A + 1) + (A - 1) * c - sq);
                            a0 = (A + 1) - (A - 1) * c + sq; a1 = 2 * ((A - 1) - (A + 1) * c); a2 = (A + 1) - (A - 1) * c - sq; break;
        }
        b0 /= a0; b1 /= a0; b2 /= a0; a1 /= a0; a2 /= a0;
    }
    void reset() { z1[0] = z1[1] = z2[0] = z2[1] = 0; }
    float process (float x, int ch = 0)
    {
        const double y = b0 * x + z1[ch];
        z1[ch] = b1 * x - a1 * y + z2[ch];
        z2[ch] = b2 * x - a2 * y;
        return (float) y;
    }
    std::complex<double> response (double sr, double f) const
    {
        const std::complex<double> z = std::polar (1.0, -2.0 * pi * f / sr);
        return (b0 + z * (b1 + z * b2)) / (1.0 + z * (a1 + z * a2));
    }
};

//==============================================================================
// Fünf Korpusformen. Die tiefen Moden (Schallloch-Luft, Decke, Boden) sind typische Werte aus der
// Gitarrenakustik, darüber wird die Dichte der Eigenschwingungen statistisch aufgefüllt.
struct BodyShape { double air, top, back, airGain, topGain, midGain, highGain, decay; unsigned seed; };
inline const BodyShape& shape (int i)
{
    static const BodyShape s[5] = {
        //  Luft   Decke  Boden  Luft  Decke Mitten Höhen Ausklang
        { 118.0, 221.0, 262.0, 0.75, 1.05, 1.15, 0.80, 0.85, 11 },   // Parlor
        { 107.0, 204.0, 243.0, 0.95, 1.05, 1.00, 1.00, 1.00, 23 },   // Konzert (OM)
        {  98.0, 186.0, 226.0, 1.25, 1.15, 0.90, 0.95, 1.05, 37 },   // Dreadnought
        {  90.0, 172.0, 208.0, 1.45, 1.15, 0.80, 1.05, 1.15, 53 },   // Jumbo
        { 101.0, 208.0, 251.0, 1.05, 1.25, 1.05, 0.55, 0.80, 71 },   // Nylon (Konzertgitarre)
    };
    return s[std::clamp (i, 0, 4)];
}

class Body
{
public:
    static constexpr int numModes = 96;       // durch 8 teilbar, läuft vektorisiert

    void prepare (double sampleRate) { sr = sampleRate; reset(); }
    void reset() { y1.fill (0); y2.fill (0); x1 = x2 = 0; }
    void setShape (int index)
    {
        const auto& s = shape (index);
        unsigned rnd = s.seed * 2654435761u;
        auto next = [&rnd] { rnd = rnd * 1664525u + 1013904223u; return (rnd >> 8) / 16777216.0; };
        for (int k = 0; k < numModes; ++k)
        {
            double f, q, g, sign;
            if (k == 0)      { f = s.air;         q = 14 * s.decay; g = 1.00 * s.airGain; sign = 1; }
            else if (k == 1) { f = s.top;         q = 17 * s.decay; g = 1.00 * s.topGain; sign = 1; }
            else if (k == 2) { f = s.back;        q = 21 * s.decay; g = 0.55 * s.topGain; sign = -1; }
            else if (k == 3) { f = s.top * 1.93;  q = 24 * s.decay; g = 0.50 * s.midGain; sign = 1; }
            else
            {
                // gleichmäßig auf der Tonhöhenskala von ca. 400 Hz bis 9 kHz, leicht verstreut
                const double u = (k - 4 + 0.75 * (next() - 0.5)) / (double) (numModes - 5);
                f = s.top * 2.2 * std::pow (9000.0 / (s.top * 2.2), std::clamp (u, 0.0, 1.0));
                q = (18.0 + 16.0 * next()) * s.decay;
                // Mitten zurückgenommen (dort quakt der Piezo), Präsenz und Luft kommen wieder
                const double oct = std::log2 (f / 1600.0);
                const double tilt = 0.36 + 0.10 * oct * oct * (oct < 0 ? 0.55 : 1.0);
                g = (0.55 + 0.9 * next()) * std::min (tilt, 0.62) * (f < 1500.0 ? s.midGain : s.highGain);
                sign = (k & 1) != 0 ? -1 : 1;           // wechselnde Vorzeichen: keine tiefen Löcher zwischen Nachbarn
                if (next() < 0.12) sign = -sign;
            }
            const double w = 2.0 * pi * f / sr, r = std::exp (-w / (2.0 * q));
            if (f > sr * 0.42) g = 0;
            a1[(size_t) k] = (float) (2.0 * r * std::cos (w)); a2[(size_t) k] = (float) (-r * r);
            b[(size_t) k] = (float) (0.5 * (1.0 - r * r));     // Bandpass mit Verstärkung 1 auf der Resonanz
            const double spread = k < 4 ? 0.12 : 0.75;
            const double p = (2.0 * next() - 1.0) * spread;
            gM[(size_t) k] = (float) (g * sign); gS[(size_t) k] = (float) (g * sign * p);
            fr[(size_t) k] = f;
        }
    }
    // mono hinein, Mitte und Seite heraus (zwei gedachte Mikrofone vor dem Instrument)
    void process (float x, float& mid, float& side)
    {
        const float v = x - x2; x2 = x1; x1 = x;
        float m = 0, s = 0;
        for (int k = 0; k < numModes; ++k)
        {
            const float y = b[(size_t) k] * v + a1[(size_t) k] * y1[(size_t) k] + a2[(size_t) k] * y2[(size_t) k];
            y2[(size_t) k] = y1[(size_t) k]; y1[(size_t) k] = y;
            m += gM[(size_t) k] * y; s += gS[(size_t) k] * y;
        }
        mid = m; side = s;
    }
    std::complex<double> response (double f) const
    {
        const std::complex<double> z = std::polar (1.0, -2.0 * pi * f / sr);
        std::complex<double> h = 0;
        for (int k = 0; k < numModes; ++k)
            h += (double) gM[(size_t) k] * (double) b[(size_t) k] * (1.0 - z * z) / (1.0 - z * ((double) a1[(size_t) k] + z * (double) a2[(size_t) k]));
        return h;
    }
private:
    double sr = 48000;
    alignas (32) std::array<float, numModes> a1 {}, a2 {}, b {}, gM {}, gS {}, y1 {}, y2 {};
    std::array<double, numModes> fr {};
    float x1 = 0, x2 = 0;
};

//==============================================================================
// Entschärfen: drei Bänder (1,3 / 2,4 / 4,2 kHz). Liegt ein Band beim Anschlag über dem übrigen Signal,
// wird es sofort und nur so lange abgesenkt.
class Tamer
{
public:
    static constexpr int bands = 3;
    static double freq (int k) { static const double f[bands] = { 1300.0, 2400.0, 4200.0 }; return f[k]; }
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        for (int k = 0; k < bands; ++k) det[k].set (Biquad::bandpass, sr, freq (k), 1.1);
        body.set (Biquad::lowpass, sr, 900.0, 0.707);
        atk = coef (0.0012); rel = coef (0.070); slow = coef (0.140);
        reset();
    }
    void reset() { for (auto& d : det) d.reset(); for (auto& c : cut) c.reset(); body.reset(); env.fill (0); red.fill (0); ref = 0; tick = 0; peak = 0; }
    void process (float& l, float& r, float amount)
    {
        const float m = 0.5f * (l + r);
        const float lo = std::abs (body.process (m));
        ref += (lo - ref) * (lo > ref ? coefRefUp : slow);
        for (int k = 0; k < bands; ++k)
        {
            const float a = std::abs (det[k].process (m));
            env[(size_t) k] += (a - env[(size_t) k]) * (a > env[(size_t) k] ? atk : rel);
        }
        if (--tick <= 0)
        {
            tick = 16;
            static const float bias[bands] = { 0.42f, 0.30f, 0.20f };   // „gesunder“ Anteil gegenüber den Tiefmitten
            peak = 0;
            for (int k = 0; k < bands; ++k)
            {
                const float over = 20.0f * std::log10 ((env[(size_t) k] + 1.0e-6f) / (bias[k] * ref * (1.35f - amount) + 3.0e-4f));
                const float want = amount <= 0.001f ? 0.0f : std::clamp (over * 0.75f, 0.0f, 15.0f) * std::min (1.0f, amount * 1.4f)
                                                             + amount * 2.0f;          // kleiner fester Anteil
                red[(size_t) k] += (want - red[(size_t) k]) * 0.35f;
                cut[k].set (Biquad::bell, sr, freq (k), 1.2, -red[(size_t) k]);
                peak = std::max (peak, red[(size_t) k]);
            }
        }
        for (auto& c : cut) { l = c.process (l, 0); r = c.process (r, 1); }
    }
    float reduction (int k) const { return red[(size_t) k]; }
    float peak = 0;
private:
    float coef (double s) const { return (float) (1.0 - std::exp (-1.0 / (s * sr))); }
    double sr = 48000;
    Biquad det[bands], cut[bands], body;
    std::array<float, bands> env {}, red {};
    float ref = 0, atk = 0.02f, rel = 0.001f, slow = 0.001f, coefRefUp = 0.01f; int tick = 0;
};

//==============================================================================
// Kleiner Raum: frühe Reflexionen und kurzer, dunkler Nachhall (vier Leitungen, 0,5 s)
class Room
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        static const double ms[4] = { 23.1, 29.7, 34.3, 41.9 };
        for (int k = 0; k < 4; ++k)
        {
            len[k] = (int) (ms[k] * 0.001 * sr); line[k].assign ((size_t) len[k], 0.0f); pos[k] = 0; lp[k] = 0;
            fb[k] = (float) std::pow (10.0, -3.0 * ms[k] * 0.001 / 0.55);
        }
        early.assign ((size_t) (0.05 * sr), 0.0f); ep = 0;
        damp = (float) (1.0 - std::exp (-2.0 * pi * 4200.0 / sr)); hp.set (Biquad::highpass, sr, 160.0, 0.707); hp.reset();
    }
    void process (float x, float& l, float& r)
    {
        x = hp.process (x);
        early[(size_t) ep] = x;
        auto e = [this] (double ms) { int i = ep - (int) (ms * 0.001 * sr); if (i < 0) i += (int) early.size(); return early[(size_t) i]; };
        const float el = 0.62f * e (4.3) - 0.45f * e (11.9) + 0.36f * e (19.7) + 0.25f * e (31.3);
        const float er = 0.58f * e (6.1) + 0.47f * e (13.7) - 0.34f * e (22.9) + 0.27f * e (36.7);
        if (++ep >= (int) early.size()) ep = 0;
        float o[4], sum = 0;
        for (int k = 0; k < 4; ++k) { const float v = line[k][(size_t) pos[k]]; lp[k] += (v - lp[k]) * damp; o[k] = lp[k] * fb[k]; sum += o[k]; }
        for (int k = 0; k < 4; ++k) { line[k][(size_t) pos[k]] = 0.35f * x + o[k] - 0.5f * sum; if (++pos[k] >= len[k]) pos[k] = 0; }
        l = el + 0.9f * (o[0] - o[2]) + 0.4f * o[1]; r = er + 0.9f * (o[1] - o[3]) + 0.4f * o[0];
    }
private:
    double sr = 48000; std::vector<float> line[4], early; int len[4] {}, pos[4] {}, ep = 0; float lp[4] {}, fb[4] {}, damp = 0.4f; Biquad hp;
};
} // namespace akustik
