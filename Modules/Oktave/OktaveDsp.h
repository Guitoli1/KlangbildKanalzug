#pragma once

#include <cmath>
#include <vector>
#include <juce_core/juce_core.h>

namespace oktave
{
// einfacher Biquad (RBJ), Direktform II transponiert
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void set (double sr, double f, double q, bool high)
    {
        const double w = 2.0 * juce::MathConstants<double>::pi * juce::jlimit (5.0, sr * 0.45, f) / sr;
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

// Analoger Oktaver (wie die klassischen Bodentreter): Flip-Flops halbieren die Frequenz,
// Gleichrichter verdoppeln sie. Spielt nur Einzeltöne sauber – genau wie das Original.
struct AnalogOctaver
{
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        pre1.set (sr, 900.0, 0.707, false); pre2.set (sr, 900.0, 0.707, false); preHp.set (sr, 60.0, 0.707, true);
        sub1a.set (sr, 520.0, 0.707, false); sub1b.set (sr, 520.0, 0.707, false);
        sub2a.set (sr, 300.0, 0.707, false); sub2b.set (sr, 300.0, 0.707, false);
        upHp.set (sr, 70.0, 0.707, true);   upLp.set (sr, 7000.0, 0.707, false);
        atk = (float) (1.0 - std::exp (-1.0 / (0.002 * sr)));
        rel = (float) (1.0 - std::exp (-1.0 / (0.08 * sr)));
        reset();
    }
    void reset()
    {
        for (auto* b : { &pre1, &pre2, &preHp, &sub1a, &sub1b, &sub2a, &sub2b, &upHp, &upLp }) b->reset();
        env = 0; state = false; ff1 = ff2 = 1.0f; gate = 0;
    }
    // liefert eine Oktave tief, zwei Oktaven tief, eine Oktave hoch
    void process (float x, float& down1, float& down2, float& up1)
    {
        const float hp = preHp.process (x);
        const float f = pre2.process (pre1.process (hp));
        const float a = std::abs (f);
        env += (a - env) * (a > env ? atk : rel);
        // Schmitt-Trigger mit Hysterese relativ zur Hüllkurve: zählt nur echte Grundton-Durchgänge
        const float th = env * 0.25f;
        if (! state && f > th)       { state = true;  ff1 = -ff1; if (ff1 > 0) ff2 = -ff2; }
        else if (state && f < -th)   { state = false; }
        gate += ((env > 0.0015f ? 1.0f : 0.0f) - gate) * 0.002f;
        const float e = env * gate * 0.6f;
        down1 = sub1b.process (sub1a.process (ff1 * e));
        down2 = sub2b.process (sub2a.process (ff2 * e));
        // Oktave hoch: Vollweggleichrichtung (Octavia-Prinzip), Gleichanteil weg, etwas Biss
        const float r = upHp.process (std::abs (hp) * 1.9f);
        up1 = upLp.process (std::tanh (r * 1.6f) / 1.6f);
    }

    double sr = 48000;
    Biquad pre1, pre2, preHp, sub1a, sub1b, sub2a, sub2b, upHp, upLp;
    float env = 0, atk = 0.01f, rel = 0.001f, ff1 = 1, ff2 = 1, gate = 0;
    bool state = false;
};

// Polyphoner Tonhöhenverschieber: zwei überblendete Leseköpfe auf einer Verzögerungsleitung.
// Jeder neue Lesekopf sucht sich per Korrelation die Stelle, an der er nahtlos zum anderen passt
// (WSOLA-Prinzip) – dadurch kein „Flattern“ bei Einzeltönen, und Akkorde gehen trotzdem.
struct PitchShifter
{
    void prepare (double sampleRate, double windowMs)
    {
        win = juce::jmax (64.0, windowMs * 0.001 * sampleRate);
        search = juce::jmin (win * 0.6, 0.022 * sampleRate);   // eine Periode des tiefsten Basstons
        size = 1;
        while (size < (int) (win + search) + compareLen * compareStep + 64) size <<= 1;
        buf.assign ((size_t) size, 0.0f);
        mask = size - 1;
        reset();
    }
    void reset()
    {
        std::fill (buf.begin(), buf.end(), 0.0f);
        w = 0; lastRatio = 0.5;
        taps[0] = { minD, 0.0 };
        taps[1] = { minD, 0.5 };
    }
    float process (float x, double ratio)
    {
        buf[(size_t) w] = x;
        const double rate = 1.0 - ratio, adv = std::abs (rate) / win;
        if ((rate > 0) != (lastRatio < 1.0)) { taps[0].d = startFor (ratio); taps[1].d = taps[0].d + rate * win * 0.5; }
        lastRatio = ratio;
        float y = 0;
        for (int k = 0; k < 2; ++k)
        {
            auto& t = taps[k];
            t.p += adv;
            if (t.p >= 1.0)
            {
                t.p -= 1.0;
                t.d = bestStart (ratio, taps[1 - k].d);
            }
            t.d = juce::jlimit (minD, (double) size - 8.0, t.d + rate);
            const float g = (float) std::sin (juce::MathConstants<double>::pi * t.p);
            y += g * g * read (t.d);
        }
        w = (w + 1) & mask;
        return y;
    }

private:
    struct Tap { double d = 2, p = 0; };
    static constexpr double minD = 3.0;
    static constexpr int compareLen = 96, compareStep = 3;

    double startFor (double ratio) const { return ratio < 1.0 ? minD : minD + win; }

    // passende Startstelle: Signal unter dem neuen Kopf soll dem unter dem gerade lauten Kopf gleichen
    double bestStart (double ratio, double otherD) const
    {
        const double base = startFor (ratio);
        double best = base, bestScore = -1.0e30;
        for (double c = base; c <= base + search; c += 2.0)
        {
            double xy = 0, xx = 1.0e-9;
            for (int k = 0; k < compareLen; ++k)
            {
                const float a = tapAt (c + k * compareStep), o = tapAt (otherD + k * compareStep);
                xy += a * o; xx += a * a;
            }
            const double score = xy / std::sqrt (xx);
            if (score > bestScore) { bestScore = score; best = c; }
        }
        return best;
    }
    float tapAt (double d) const { return buf[(size_t) (((int) w - (int) d) & mask)]; }

    float read (double d) const
    {
        const double pos = (double) w - d;
        const int i = (int) std::floor (pos);
        const float t = (float) (pos - i);
        auto at = [this] (int k) { return buf[(size_t) (k & mask)]; };
        const float y0 = at (i - 1), y1 = at (i), y2 = at (i + 1), y3 = at (i + 2);
        const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * t + c2) * t + c1) * t + y1;
    }

    std::vector<float> buf;
    int size = 1, mask = 0, w = 0;
    double win = 2048, search = 512, lastRatio = 0.5;
    Tap taps[2];
};
} // namespace oktave
