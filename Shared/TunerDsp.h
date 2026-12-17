#pragma once
#include <cmath>
#include <array>
#include <atomic>
#include <vector>
#include <juce_core/juce_core.h>

// Klangbild Stimmgerät: Tonhöhenerkennung (YIN) für Gitarre und Bass.
// Der Audio-Thread schreibt nur heruntergetaktete Abtastwerte in einen Ringpuffer;
// die Auswertung läuft in der Oberfläche (nur wenn sie offen ist – kostet sonst nichts).
namespace tuner
{
class Input
{
public:
    static constexpr int size = 8192;   // Zweierpotenz

    void prepare (double sampleRate)
    {
        factor = juce::jmax (1, (int) std::round (sampleRate / 24000.0));
        rate.store (sampleRate / factor);
        // Tiefpass gegen Aliasing (2 × 2. Ordnung bei 5 kHz)
        const double w = juce::MathConstants<double>::twoPi * 5000.0 / sampleRate, c = std::cos (w), al = std::sin (w) / (2.0 * 0.7071), a0 = 1 + al;
        b0 = (1 - c) * 0.5 / a0; b1 = (1 - c) / a0; b2 = b0; a1 = -2 * c / a0; a2 = (1 - al) / a0;
        for (auto& s : st) s = {};
        count = 0;
    }

    // Mono-Abtastwert aus dem Audio-Thread
    inline void push (float x) noexcept
    {
        double y = x;
        for (auto& s : st)
        {
            const double o = b0 * y + s[0];
            s[0] = b1 * y - a1 * o + s[1];
            s[1] = b2 * y - a2 * o;
            y = o;
        }
        if (++count >= factor)
        {
            count = 0;
            const int w = write.load (std::memory_order_relaxed);
            buf[(size_t) w] = (float) y;
            write.store ((w + 1) & (size - 1), std::memory_order_release);
        }
    }

    // die letzten n Werte (für die Oberfläche)
    void copyLatest (float* dest, int n) const
    {
        const int w = write.load (std::memory_order_acquire);
        for (int i = 0; i < n; ++i)
            dest[i] = buf[(size_t) ((w - n + i + size) & (size - 1))];
    }
    double getRate() const { return rate.load(); }

private:
    std::array<float, size> buf {};
    std::atomic<int> write { 0 };
    std::atomic<double> rate { 24000.0 };
    int factor = 2, count = 0;
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    std::array<std::array<double, 2>, 2> st {};
};

// YIN-Tonhöhenerkennung (de Cheveigné & Kawahara) – liefert 0, wenn kein klarer Ton da ist
class Detector
{
public:
    struct Result { float freq = 0, clarity = 0, levelDb = -100; };

    Result detect (const Input& in, float minHz = 28.0f, float maxHz = 1500.0f)
    {
        const double sr = in.getRate();
        const int tauMax = juce::jmin (window / 2, (int) (sr / minHz));
        const int tauMin = juce::jmax (2, (int) (sr / maxHz));
        in.copyLatest (x.data(), window);
        Result r;
        double e = 0;
        for (int i = 0; i < window; ++i) e += (double) x[(size_t) i] * x[(size_t) i];
        r.levelDb = (float) (10.0 * std::log10 (e / window + 1e-12));
        if (r.levelDb < -58.0f) return r;

        const int W = window - tauMax;
        d[0] = 0; double run = 0; cmnd[0] = 1;
        for (int tau = 1; tau <= tauMax; ++tau)
        {
            double s = 0;
            for (int j = 0; j < W; ++j) { const double v = x[(size_t) j] - x[(size_t) (j + tau)]; s += v * v; }
            d[(size_t) tau] = s;
            run += s;
            cmnd[(size_t) tau] = run > 0 ? s * tau / run : 1.0;
        }
        int best = -1;
        for (int tau = tauMin; tau < tauMax - 1; ++tau)
            if (cmnd[(size_t) tau] < 0.15)
            {
                while (tau + 1 < tauMax && cmnd[(size_t) tau + 1] < cmnd[(size_t) tau]) ++tau;
                best = tau;
                break;
            }
        if (best < 0) return r;
        // parabolische Verfeinerung
        const double y0 = cmnd[(size_t) best - 1], y1 = cmnd[(size_t) best], y2 = cmnd[(size_t) best + 1];
        const double den = y0 - 2 * y1 + y2;
        const double t = best + (std::abs (den) > 1e-12 ? 0.5 * (y0 - y2) / den : 0.0);
        r.freq = (float) (sr / t);
        r.clarity = (float) juce::jlimit (0.0, 1.0, 1.0 - y1);
        return r;
    }

private:
    static constexpr int window = 4096;   // 170 ms bei 24 kHz – reicht bis zum tiefen H am Fünfsaiter-Bass
    std::array<float, window> x {};
    std::array<double, window / 2 + 2> d {}, cmnd {};
};

// Ton und Abweichung zu einer Frequenz
struct Note { int midi = -1; float cents = 0; juce::String name; int octave = 0; };
inline Note noteFor (float freq, float refA = 440.0f)
{
    Note n;
    if (freq <= 0) return n;
    const double m = 69.0 + 12.0 * std::log2 (freq / refA);
    n.midi = (int) std::round (m);
    n.cents = (float) ((m - n.midi) * 100.0);
    static const char* names[] = { "C", "C\xe2\x99\xaf", "D", "D\xe2\x99\xaf", "E", "F", "F\xe2\x99\xaf", "G", "G\xe2\x99\xaf", "A", "A\xe2\x99\xaf", "H" };
    n.name = juce::String (juce::CharPointer_UTF8 (names[((n.midi % 12) + 12) % 12]));
    n.octave = n.midi / 12 - 1;
    return n;
}
}
