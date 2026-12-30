#pragma once

// Der Anschlag steuert die Mischung: Leise Töne kommen aus Kanal A, feste aus Kanal B, dazwischen wird übergeblendet.
// Gemessen wird am unbearbeiteten Eingang, dem Regler „Eingang“ ist das also egal.

#include <juce_audio_basics/juce_audio_basics.h>
#include "EQDsp.h"

namespace touch
{
struct Settings { float threshold = -18.0f, width = 10.0f, release = 250.0f; };      // dBFS, dB, ms bis 10 dB tiefer

class Follower
{
public:
    void prepare (double sampleRate) { sr = sampleRate; up = coef (0.0018); down = coef (0.015); holdFor = (int) (0.012 * sr); reset(); }
    void reset() { env = 0; hold = 0; at = 0; levelDb = -100.0f; }
    void set (const Settings& s)
    {
        low = s.threshold - 0.5f * juce::jmax (1.0f, s.width); span = 1.0f / juce::jmax (1.0f, s.width);
        fall = (float) std::pow (10.0, -10.0 / (20.0 * juce::jmax (0.01, s.release * 0.001) * sr));
    }
    float process (float x)                                          // 0 = ganz A, 1 = ganz B
    {
        const float a = std::abs (x);
        if (a >= env) { env = a; hold = holdFor; }                   // kurz halten: Tiefe Saiten haben nur alle 12 ms eine Spitze
        else if (hold > 0) --hold;
        else env = juce::jmax (a, env * fall);
        levelDb = env > 1.0e-5f ? 20.0f * std::log10 (env) : -100.0f;
        const float p = juce::jlimit (0.0f, 1.0f, (levelDb - low) * span), want = p * p * (3.0f - 2.0f * p);
        at += (want - at) * (want > at ? up : down);
        return at;
    }
    float level() const { return levelDb; }
    float position() const { return at; }
private:
    float coef (double seconds) const { return (float) (1.0 - std::exp (-1.0 / (seconds * sr))); }
    double sr = 48000;
    float env = 0, at = 0, up = 0.01f, down = 0.002f, fall = 0.9999f, low = -23, span = 0.1f, levelDb = -100;
    int hold = 0, holdFor = 576;
};

// Gewichte beim Überblenden. Zwei Amps am selben Signal klingen ähnlich, aber nicht gleich:
// Der Verlauf liegt deshalb zwischen „gleiche Leistung“ und „gleiche Spannung“, dann gibt es in der Mitte weder Buckel noch Loch
inline void weights (float at, float& a, float& b)
{
    const float c = std::cos (at * juce::MathConstants<float>::halfPi), s = std::sin (at * juce::MathConstants<float>::halfPi);
    a = c * std::sqrt (juce::jmax (0.0f, c)); b = s * std::sqrt (juce::jmax (0.0f, s));
}

//==============================================================================
// Lernen: erst leise, dann fest spielen. Mitgeschnitten werden Eingang und beide Amps, ausgewertet wird danach in Ruhe
class Learner
{
public:
    enum State { idle = 0, waiting, listening, finished };
    static constexpr double maxSeconds = 14.0, minSeconds = 2.0, pause = 2.0;
    void arm (double sampleRate)                                     // Message-Thread
    {
        std::array<std::vector<float>, 3> fresh;
        for (auto& f : fresh) f.assign ((size_t) (maxSeconds * sampleRate), 0.0f);
        const juce::SpinLock::ScopedLockType sl (lock);
        tape.swap (fresh); sr = sampleRate; filled = 0; quiet = 0; state = waiting;
    }
    void stop()                                                      // zu wenig gehört: verwerfen
    {
        std::array<std::vector<float>, 3> old;
        const juce::SpinLock::ScopedLockType sl (lock);
        state = state == listening && filled > minSeconds * sr ? finished : idle;
        if (state == idle) tape.swap (old);
    }
    State get() const { return (State) state.load(); }
    double seconds() const { return filled.load() / sr; }
    // Audio-Thread: Eingang vor dem Regler, A und B mit ihren jetzigen Pegeln
    bool wants() const { const int s = state.load(); return s == waiting || s == listening; }
    void feed (const float* x, const float* a, const float* b, int n)
    {
        const juce::SpinLock::ScopedTryLockType sl (lock);
        if (! sl.isLocked() || ! wants()) return;
        const auto r = juce::FloatVectorOperations::findMinAndMax (x, n);
        const float top = juce::jmax (-r.getStart(), r.getEnd());
        if (state == waiting) { if (top < 0.004f) return; state = listening; }
        size_t f = (size_t) filled.load();
        for (int i = 0; i < n && f < tape[0].size(); ++i, ++f) { tape[0][f] = x[i]; tape[1][f] = a[i]; tape[2][f] = b[i]; }
        filled = (int) f;
        quiet = top < 0.003f ? quiet + n : 0;
        if (f >= tape[0].size()) state = finished;
        else if (quiet > pause * sr) { if ((double) f > (minSeconds + pause) * sr) state = finished; else { state = waiting; filled = 0; quiet = 0; } }
    }

    struct Result
    {
        bool ok = false; juce::String problem;
        float threshold = -18, width = 10, soft = -30, hard = -10;   // dBFS
        int attacks = 0;
        bool flip = false;                                           // B gegenüber A verpolt
        float levelB = 0; bool hasLevels = false;                    // so viel lauter müsste B am Umschlagpunkt sein (dB)
    };
    Result evaluate (bool bothLoaded)                                // Message-Thread, wenn finished
    {
        std::array<std::vector<float>, 3> t; int n = 0;
        {
            const juce::SpinLock::ScopedLockType sl (lock);
            t.swap (tape); n = filled; state = idle; filled = 0;
        }
        return evaluate (t[0].data(), t[1].data(), t[2].data(), n, sr, bothLoaded);
    }
    static Result evaluate (const float* x, const float* a, const float* b, int n, double sr, bool bothLoaded)
    {
        const auto u = [] (const char* s) { return juce::String::fromUTF8 (s); };
        Result r;
        // Anschläge: Stellen, an denen die Hüllkurve deutlich über das steigt, was gerade noch klang
        std::vector<float> peaks;
        const int hop = (int) (0.005 * sr);
        float before = -100;
        std::vector<float> level;
        for (int p = 0; p + hop <= n; p += hop) { const auto m = juce::FloatVectorOperations::findMinAndMax (x + p, hop); level.push_back (20.0f * std::log10 (juce::jmax (1.0e-5f, -m.getStart(), m.getEnd()))); }
        const int count = (int) level.size();
        for (int i = 0; i < count; ++i)
        {
            before = -100; for (int k = juce::jmax (0, i - 6); k < i - 1; ++k) before = juce::jmax (before, level[(size_t) k]);
            if (level[(size_t) i] < -58.0f || level[(size_t) i] < before + 4.0f) continue;
            float top = level[(size_t) i]; int at = i;
            for (int k = i; k < juce::jmin (count, i + 10); ++k) if (level[(size_t) k] > top) { top = level[(size_t) k]; at = k; }
            peaks.push_back (top); i = juce::jmax (at, i + 10);
        }
        r.attacks = (int) peaks.size();
        if (peaks.size() < 4) { r.problem = u ("Das waren zu wenige Anschläge. Spiel ein paar Töne leise und ein paar fest"); return r; }
        // In zwei Gruppen teilen: die Grenze, bei der beide in sich am einheitlichsten sind
        std::sort (peaks.begin(), peaks.end());
        double best = 1.0e18; size_t cut = 1;
        for (size_t c = 1; c < peaks.size(); ++c)
        {
            double m0 = 0, m1 = 0, e = 0;
            for (size_t i = 0; i < peaks.size(); ++i) (i < c ? m0 : m1) += peaks[i];
            m0 /= (double) c; m1 /= (double) (peaks.size() - c);
            for (size_t i = 0; i < peaks.size(); ++i) { const double d = peaks[i] - (i < c ? m0 : m1); e += d * d; }
            if (e < best) { best = e; cut = c; r.soft = (float) m0; r.hard = (float) m1; }
        }
        juce::ignoreUnused (cut);
        const float apart = r.hard - r.soft;
        if (apart < 5.0f) { r.problem = u ("Leise und fest lagen zu dicht beieinander. Noch einmal mit mehr Unterschied"); return r; }
        r.threshold = juce::jlimit (-55.0f, -3.0f, 0.5f * (r.soft + r.hard));
        r.width = juce::jlimit (4.0f, 20.0f, 0.7f * apart);
        r.ok = true;
        if (! bothLoaded) return r;

        // Wie laut sind beide Amps rund um den Umschlagpunkt, und ziehen sie am selben Strang?
        Follower f; f.prepare (sr); f.set ({ r.threshold, r.width, 250.0f });
        std::array<eq::BiquadState, 4> z;
        const auto hs = eq::makeHighShelf (sr, 1500.0, 0.7071, 4.0), hp = eq::makeHighPass (sr, 60.0, 0.5);
        double pa = 0, pb = 0, ab = 0, qa = 0, qb = 0; int used = 0;
        for (int i = 0; i < n; ++i)
        {
            f.process (x[i]);
            const float va = z[1].process (hp, z[0].process (hs, a[i])), vb = z[3].process (hp, z[2].process (hs, b[i]));
            if (f.level() > -58.0f) { ab += (double) a[i] * b[i]; qa += (double) a[i] * a[i]; qb += (double) b[i] * b[i]; }
            if (std::abs (f.level() - r.threshold) > 6.0f) continue;
            pa += (double) va * va; pb += (double) vb * vb; ++used;
        }
        r.flip = ab < -0.15 * std::sqrt (qa * qb);                   // nur wenn es eindeutig ist
        if (used > (int) (0.15 * sr) && pa > 1.0e-9 && pb > 1.0e-9) { r.levelB = (float) (10.0 * std::log10 (pa / pb)); r.hasLevels = true; }
        return r;
    }
private:
    juce::SpinLock lock;
    std::array<std::vector<float>, 3> tape;
    std::atomic<int> state { idle }, filled { 0 };
    int quiet = 0;
    double sr = 48000;
};
} // namespace touch
