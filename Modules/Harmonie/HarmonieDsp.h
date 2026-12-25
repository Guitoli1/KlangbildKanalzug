#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

// Klangbild Harmonie: Tonhöhenerkennung in Echtzeit, Tonleiter-Logik und Tonhöhenverschieber für zwei Zusatzstimmen
namespace harmonie
{
constexpr double pi = 3.14159265358979323846;

struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void set (double sr, double f, double q, bool high)
    {
        const double w = 2.0 * pi * std::clamp (f, 5.0, sr * 0.45) / sr;
        const double c = std::cos (w), al = std::sin (w) / (2.0 * q), a0 = 1.0 + al;
        if (high) { b0 = (1 + c) / 2 / a0; b1 = -(1 + c) / a0; }
        else      { b0 = (1 - c) / 2 / a0; b1 =  (1 - c) / a0; }
        b2 = b0; a1 = -2.0 * c / a0; a2 = (1.0 - al) / a0;
    }
    void reset() { z1 = z2 = 0; }
    float process (float x)
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return (float) y;
    }
};

//==============================================================================
// YIN-Tonhöhenerkennung im Audio-Thread, alle 4 ms. Erst mit kurzem Fenster (schnell, ab etwa 170 Hz),
// nur wenn das nichts Klares liefert mit langem Fenster (tiefe Saiten bis etwa 65 Hz).
class Detector
{
public:
    void prepare (double sampleRate)
    {
        factor = std::max (1, (int) std::round (sampleRate / 16000.0));
        rate = sampleRate / factor;
        lp1.set (sampleRate, 2600.0, 0.54, false); lp2.set (sampleRate, 2600.0, 1.31, false); hp.set (sampleRate, 55.0, 0.707, true);
        hop = std::max (16, (int) (rate * 0.004));
        tauLong = std::min (maxTau, (int) (rate / 64.0)); tauShort = (int) (rate / 170.0);
        reset();
    }
    void reset()
    {
        lp1.reset(); lp2.reset(); hp.reset();
        ring.fill (0.0f); w = count = hopCount = 0;
        freq = 0; voiced = false; levelDb = -120; lastMidi = 0;
    }
    // true, wenn gerade neu ausgewertet wurde
    bool push (float in)
    {
        const float y = lp2.process (lp1.process (hp.process (in)));
        if (++count < factor) return false;
        count = 0;
        ring[(size_t) w] = y; w = (w + 1) & (ringSize - 1);
        if (++hopCount < hop) return false;
        hopCount = 0;
        analyse();
        return true;
    }

    float freq = 0, levelDb = -120;
    bool voiced = false;

private:
    static constexpr int ringSize = 2048, maxTau = 512;
    void analyse()
    {
        const int wl = tauLong + 16, total = tauLong + 1 + wl;
        for (int i = 0; i < total; ++i) x[(size_t) i] = ring[(size_t) ((w - total + i) & (ringSize - 1))];
        const int ws = tauShort + 12, ts = tauShort + 1 + ws;
        float e = 1.0e-12f;
        for (int i = total - ts; i < total; ++i) e += x[(size_t) i] * x[(size_t) i];
        levelDb = 10.0f * std::log10 (e / (float) ts);
        voiced = false;
        if (levelDb < -62.0f) return;
        float f = yin (x.data() + total - ts, ws, tauShort, 0.08f);
        if (f <= 0) f = yin (x.data(), wl, tauLong, 0.14f);
        if (f > 0) { freq = f; voiced = true; }
    }
    float yin (const float* s, int W, int tMax, float threshold)
    {
        const int tMin = std::max (3, (int) (rate / 1500.0));
        double run = 0; cm[0] = 1;
        for (int t = 1; t <= tMax; ++t)
        {
            float d = 0;
            for (int j = 0; j < W; ++j) { const float v = s[j] - s[j + t]; d += v * v; }
            run += d;
            cm[(size_t) t] = run > 0 ? (float) (d * t / run) : 1.0f;
        }
        for (int t = tMin; t < tMax - 1; ++t)
            if (cm[(size_t) t] < threshold)
            {
                while (t + 1 < tMax && cm[(size_t) t + 1] < cm[(size_t) t]) ++t;
                if (t >= tMax - 1) return 0;
                const double y0 = cm[(size_t) t - 1], y1 = cm[(size_t) t], y2 = cm[(size_t) t + 1], den = y0 - 2 * y1 + y2;
                return (float) (rate / (t + (std::abs (den) > 1.0e-12 ? 0.5 * (y0 - y2) / den : 0.0)));
            }
        return 0;
    }

    double rate = 16000;
    int factor = 3, hop = 64, tauLong = 250, tauShort = 94, w = 0, count = 0, hopCount = 0, lastMidi = 0;
    Biquad lp1, lp2, hp;
    std::array<float, ringSize> ring {};
    std::array<float, 2 * maxTau + 64> x {};
    std::array<float, maxTau + 2> cm {};
};

//==============================================================================
// Tonleiter-Logik: welcher Halbtonabstand gehört zu welchem gespielten Ton?
enum Scale { dur, moll, harmMoll, dorisch, mixolydisch, fest, numScales };

struct Harmonizer
{
    // Intervall in Tonleiter-Stufen (2 = Terz, −2 = Terz tiefer, 7 = Oktave …)
    static int fixedSemis (int steps)
    {
        static const int st[8] = { 0, 2, 4, 5, 7, 9, 11, 12 };
        return steps >= 0 ? st[steps] : -st[-steps];
    }
    static const int* degrees (int scale)
    {
        static const int s[5][7] = { { 0, 2, 4, 5, 7, 9, 11 }, { 0, 2, 3, 5, 7, 8, 10 }, { 0, 2, 3, 5, 7, 8, 11 },
                                     { 0, 2, 3, 5, 7, 9, 10 }, { 0, 2, 4, 5, 7, 9, 10 } };
        return s[std::clamp (scale, 0, 4)];
    }
    static int degreeOf (int scale, int pc)      // −1 = leiterfremd
    {
        const int* d = degrees (scale);
        for (int i = 0; i < 7; ++i) if (d[i] == pc) return i;
        return -1;
    }
    static int diatonic (int scale, int degree, int steps)
    {
        const int* d = degrees (scale);
        const int t = degree + steps, oct = (int) std::floor (t / 7.0);
        return d[t - 7 * oct] + 12 * oct - d[degree];
    }
    // Abstand für einen ganzen Halbton (midi) in Tonart key (0 = C)
    static int shiftFor (int midi, int key, int scale, int steps)
    {
        if (scale >= fest || steps == 0) return fixedSemis (steps);
        const int pc = (((midi - key) % 12) + 12) % 12;
        const int deg = degreeOf (scale, pc);
        if (deg >= 0) return diatonic (scale, deg, steps);
        // Durchgangston: Abstand der Nachbarstufe nehmen, deren Zielton in der Leiter liegt
        for (int off : { -1, 1, -2, 2 })
        {
            const int nd = degreeOf (scale, ((pc + off) % 12 + 12) % 12);
            if (nd < 0) continue;
            const int sh = diatonic (scale, nd, steps);
            if (degreeOf (scale, (((pc + sh) % 12) + 12) % 12) >= 0) return sh;
        }
        return fixedSemis (steps);
    }
    // stufenlos: in der Mitte jedes Halbtons fester Abstand, dazwischen weich überblendet –
    // so laufen Bendings und Vibrato ohne Sprung mit
    static double shiftAt (double midi, int key, int scale, int steps)
    {
        const int lo = (int) std::floor (midi);
        const double f = midi - lo, t = std::clamp ((f - 0.38) / 0.24, 0.0, 1.0), k = t * t * (3 - 2 * t);
        const int a = shiftFor (lo, key, scale, steps), b = shiftFor (lo + 1, key, scale, steps);
        return a + (b - a) * k;
    }
};

//==============================================================================
// Tonhöhenverschieber für Einzeltöne: ein Lesekopf läuft schneller oder langsamer als das Signal.
// Ist er am Ende, springt er per Korrelation an eine Stelle mit gleicher Wellenform – mit kurzer Überblendung.
class Shifter
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        lagMin = 0.007 * sr; lagMax = 0.0225 * sr;        // muss eine Periode der tiefen E-Saite überstreichen
        fade = 0.006 * sr; dMin = 4.0;
        size = 1; while (size < (int) (0.08 * sr)) size <<= 1;
        mask = size - 1; buf.assign ((size_t) size, 0.0f);
        cmpStep = std::max (1, (int) std::round (sr / 16000.0)); cmpLen = (int) (0.010 * sr) / cmpStep;
        reset();
    }
    void reset() { std::fill (buf.begin(), buf.end(), 0.0f); w = 0; d = dMin + 0.008 * sr; dOld = d; xf = 1.0; }

    float process (float x, double ratio)
    {
        buf[(size_t) w] = x;
        const double rate = 1.0 - ratio;
        if (xf >= 1.0)
        {
            if (rate < -1.0e-6 && d < dMin - rate * fade + 2.0)            jump (+1);
            else if (rate > 1.0e-6 && d > dMin + lagMax + 1.0)             jump (-1);
        }
        d = std::clamp (d + rate, dMin, (double) size - 8.0);
        float y = read (d);
        if (xf < 1.0)
        {
            dOld = std::clamp (dOld + rate, dMin, (double) size - 8.0);
            const float g = (float) (0.5 - 0.5 * std::cos (pi * xf));
            y = y * g + read (dOld) * (1.0f - g);
            xf += 1.0 / fade;
        }
        w = (w + 1) & mask;
        return y;
    }

private:
    void jump (int dir)
    {
        double best = lagMin, bestScore = -1.0e30;
        auto score = [&] (double lag)
        {
            const int a = (int) d, b = (int) (d + dir * lag);
            if (b < (int) dMin) return -1.0e30;
            float xy = 0, xx = 1.0e-9f;
            for (int k = 0; k < cmpLen; ++k)
            {
                const float p = buf[(size_t) ((w - a - k * cmpStep) & mask)], q = buf[(size_t) ((w - b - k * cmpStep) & mask)];
                xy += p * q; xx += q * q;
            }
            return (double) (xy / std::sqrt (xx));
        };
        const double hi = dir > 0 ? lagMax : std::min (lagMax, d - dMin);
        for (double l = lagMin; l <= hi; l += 2.0) { const double s = score (l); if (s > bestScore) { bestScore = s; best = l; } }
        const double c = best;
        double sm = bestScore, sl = score (c - 1), sr1 = score (c + 1);
        if (sl > sm) { best = c - 1; sr1 = sm; sm = sl; sl = score (best - 1); }
        else if (sr1 > sm) { best = c + 1; sl = sm; sm = sr1; sr1 = score (best + 1); }
        const double den = sl - 2 * sm + sr1;
        if (sl > -1.0e29 && sr1 > -1.0e29 && den < -1.0e-12) best += std::clamp (0.5 * (sl - sr1) / den, -0.5, 0.5);
        // Der Vergleich lief auf ganzen Stellen (int) – den Bruchteil des alten Kopfes behalten
        dOld = d; d = std::max (dMin, d + dir * best); xf = 0.0;
    }
    float read (double dd) const
    {
        const double pos = (double) w - dd;
        const int i = (int) std::floor (pos);
        const float t = (float) (pos - i);
        auto at = [this] (int k) { return buf[(size_t) (k & mask)]; };
        const float y0 = at (i - 1), y1 = at (i), y2 = at (i + 1), y3 = at (i + 2);
        const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * t + c2) * t + c1) * t + y1;
    }

    std::vector<float> buf;
    int size = 1, mask = 0, w = 0, cmpLen = 160, cmpStep = 3;
    double sr = 48000, lagMin = 300, lagMax = 1000, fade = 300, dMin = 4, d = 400, dOld = 400, xf = 1;
};

//==============================================================================
// „Natürlich“: kleine, langsam schwankende Verspätung und Verstimmung – wie ein zweiter Mensch
class Human
{
public:
    void prepare (double sampleRate, unsigned seed)
    {
        sr = sampleRate; rnd = seed * 7919u + 13u;
        size = 1; while (size < (int) (0.05 * sr)) size <<= 1;
        mask = size - 1; buf.assign ((size_t) size, 0.0f); w = 0;
        cur = target = 0; count = 0; delay = 1;
    }
    float process (float x, float amount)
    {
        buf[(size_t) w] = x;
        if (--count <= 0) { count = (int) (sr * (0.35 + 0.5 * next())); target = 2.0 * next() - 1.0; }
        cur += (target - cur) * (1.4 / sr);
        const double want = 1.0 + amount * (0.010 + 0.005 * cur) * sr;
        delay += (want - delay) * (12.0 / sr);
        const double pos = w - delay; const int i = (int) std::floor (pos); const float t = (float) (pos - i);
        const float y = buf[(size_t) (i & mask)] * (1 - t) + buf[(size_t) ((i + 1) & mask)] * t;
        w = (w + 1) & mask;
        return y;
    }
    double cents() const { return 5.0 * cur; }
private:
    double next() { rnd = rnd * 1664525u + 1013904223u; return (rnd >> 8) / 16777216.0; }
    double sr = 48000, cur = 0, target = 0, delay = 1;
    unsigned rnd = 1; int size = 1, mask = 0, w = 0, count = 0;
    std::vector<float> buf;
};
} // namespace harmonie
