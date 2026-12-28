#pragma once

// Mikrofonfahrt: mehrere IRs derselben Box als Stationen auf einer Strecke (z. B. Mitte → Rand).
// Zwischen zwei Stationen wird nicht einfach übergeblendet – das gäbe Kammfilter –, sondern der Frequenzgang
// selbst wandert (in dB) und wird minimalphasig neu berechnet. Gespeichert als eine Datei (.kbmic), die alles enthält.

#include <juce_data_structures/juce_data_structures.h>
#include "IrTools.h"

namespace mic
{
using irtools::Buf;
constexpr int maxStations = 8, taps = 2048, steps = 8;               // steps = Zwischenschritte je Abschnitt
constexpr double rate = 48000.0;
constexpr int order = 13, fftSize = 1 << order;

struct Station { juce::String name; Buf ir; };                       // minimalphasig, 48 kHz, gleiche Energie

inline Station makeStation (const juce::String& name, const Buf& raw, double sourceRate)
{
    auto ir = raw;
    irtools::cut (ir, (int) (sourceRate * 0.5));
    ir = irtools::minimumPhase (irtools::resample (ir, sourceRate / rate));
    irtools::cut (ir, taps);
    ir.resize ((size_t) taps, 0.0f);
    irtools::normalise (ir);
    return { name, ir };
}

using C = juce::dsp::Complex<float>;
inline std::vector<float> logSpectrum (const Buf& ir, const juce::dsp::FFT& fft)
{
    std::vector<C> a ((size_t) fftSize), b ((size_t) fftSize);
    for (size_t i = 0; i < ir.size(); ++i) a[i] = { ir[i], 0.0f };
    fft.perform (a.data(), b.data(), false);
    std::vector<float> m ((size_t) fftSize);
    float peak = 1.0e-9f;
    for (auto& v : b) peak = juce::jmax (peak, std::abs (v));
    for (size_t i = 0; i < m.size(); ++i) m[i] = std::log (juce::jmax (std::abs (b[i]), peak * 1.0e-4f));
    return m;
}
inline Buf fromLogSpectrum (const std::vector<float>& m, const juce::dsp::FFT& fft)
{
    std::vector<C> a ((size_t) fftSize), b ((size_t) fftSize);
    for (size_t i = 0; i < m.size(); ++i) a[i] = { m[i], 0.0f };
    fft.perform (a.data(), b.data(), true);                          // Cepstrum; die hintere Hälfte nach vorn falten
    for (int i = 0; i < fftSize; ++i)
        b[(size_t) i] = { b[(size_t) i].real() * (i == 0 || i == fftSize / 2 ? 1.0f : i < fftSize / 2 ? 2.0f : 0.0f), 0.0f };
    fft.perform (b.data(), a.data(), false);
    for (auto& v : a) v = std::exp (v);
    fft.perform (a.data(), b.data(), true);
    Buf ir ((size_t) taps);
    for (size_t i = 0; i < ir.size(); ++i) ir[i] = b[i].real();
    for (int i = 0; i < taps / 8; ++i) ir[(size_t) (taps - taps / 8 + i)] *= 0.5f + 0.5f * std::cos (juce::MathConstants<float>::pi * (float) (i + 1) / (float) (taps / 8));
    irtools::normalise (ir);
    return ir;
}

struct Series
{
    juce::String name;
    std::vector<Station> stations;
    bool isEmpty() const { return stations.empty(); }

    // Feines Raster über die ganze Strecke: Stationen und je 7 Zwischenstufen
    std::vector<Buf> grid() const
    {
        std::vector<Buf> g;
        if (stations.empty()) return g;
        const juce::dsp::FFT fft (order);
        auto a = logSpectrum (stations[0].ir, fft);
        g.push_back (stations[0].ir);
        for (size_t s = 1; s < stations.size(); ++s)
        {
            const auto b = logSpectrum (stations[s].ir, fft);
            for (int k = 1; k < steps; ++k)
            {
                const float t = (float) k / (float) steps;
                auto m = a;
                for (size_t i = 0; i < m.size(); ++i) m[i] += t * (b[i] - m[i]);
                g.push_back (fromLogSpectrum (m, fft));
            }
            g.push_back (stations[s].ir);
            a = b;
        }
        return g;
    }

    void write (juce::OutputStream& os) const
    {
        os.writeInt (magic); os.writeString (name); os.writeInt ((int) stations.size()); os.writeInt (taps);
        for (auto& s : stations) { os.writeString (s.name); os.write (s.ir.data(), s.ir.size() * sizeof (float)); }
    }
    static bool read (juce::InputStream& is, Series& out)
    {
        Series r;
        if (is.readInt() != magic) return false;
        r.name = is.readString();
        const int n = is.readInt(), len = is.readInt();
        if (n < 1 || n > maxStations || len != taps) return false;
        for (int i = 0; i < n; ++i)
        {
            Station s; s.name = is.readString(); s.ir.resize ((size_t) taps);
            const int bytes = taps * (int) sizeof (float);
            if (is.read (s.ir.data(), bytes) != bytes) return false;
            for (float v : s.ir) if (! std::isfinite (v)) return false;
            r.stations.push_back (std::move (s));
        }
        out = std::move (r);
        return true;
    }
    bool save (const juce::File& f) const
    {
        const juce::TemporaryFile tmp (f);
        {
            juce::FileOutputStream os (tmp.getFile());
            if (! os.openedOk()) return false;
            write (os); os.flush();
            if (os.getStatus().failed()) return false;
        }
        return tmp.overwriteTargetFileWithTemporary();
    }
    static bool load (const juce::File& f, Series& out)
    {
        juce::FileInputStream is (f);
        return is.openedOk() && read (is, out);
    }
    static constexpr int magic = 0x6b626d31;                         // „kbm1“
};

inline bool isSeriesFile (const juce::File& f) { return f.hasFileExtension ("kbmic"); }

//==============================================================================
// Klang an einer Stelle der Strecke im laufenden Betrieb: FIR ohne Latenz, dessen Koeffizienten mitwandern
class Fir
{
public:
    // Message-Thread. rasterIr: Raster bei 48 kHz, lag = so viele Samples später einsetzen
    void set (const std::vector<Buf>& raster, double sr, int advance = 0, float gain = 1.0f)
    {
        auto fresh = std::make_unique<Set>();
        for (auto& ir48 : raster)
        {
            auto ir = irtools::resample (ir48, rate / sr);
            irtools::advance (ir, advance);
            irtools::normalise (ir);
            fresh->grid.push_back (std::move (ir));
        }
        size_t len = 0;
        for (auto& ir : fresh->grid) len = juce::jmax (len, ir.size());
        fresh->len = (int) ((len + 7) & ~(size_t) 7);
        for (auto& ir : fresh->grid) { ir.resize ((size_t) fresh->len, 0.0f); for (float& v : ir) v *= gain; std::reverse (ir.begin(), ir.end()); }
        {
            const juce::SpinLock::ScopedLockType sl (lock);
            std::swap (current, fresh);
            changed = true;
        }
    }
    void clear() { std::unique_ptr<Set> old; const juce::SpinLock::ScopedLockType sl (lock); std::swap (current, old); }

    void prepare (double sr)
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        history.assign ((size_t) (maxLen + chunk), 0.0f);
        now.assign ((size_t) maxLen, 0.0f); next.assign ((size_t) maxLen, 0.0f);
        pos.reset (sr, 0.04); fresh = true; changed = true;
    }

    // position 0 … 1, auf der Stelle
    void process (float* x, int n, float position)
    {
        bool locked = lock.tryEnter();                               // wird nur zum Zeigertausch gehalten
        for (int i = 0; ! locked && i < 2000; ++i) locked = lock.tryEnter();
        if (! locked) return;
        const juce::ScopeGuard unlock { [this] { lock.exit(); } };
        if (current == nullptr || history.empty()) return;
        const auto& s = *current;
        if (fresh) pos.setCurrentAndTargetValue (position); else pos.setTargetValue (position);
        const int len = juce::jmin (s.len, maxLen);
        for (int done = 0; done < n;)
        {
            const int m = juce::jmin (chunk, n - done);
            const float p = pos.skip (m) * (float) (s.grid.size() - 1);
            const bool moving = changed || std::abs (p - at) > 1.0e-5f;
            if (moving)
            {
                const int i = juce::jlimit (0, juce::jmax (0, (int) s.grid.size() - 2), (int) p);
                const auto& a = s.grid[(size_t) i]; const auto& b = s.grid[juce::jmin (s.grid.size() - 1, (size_t) i + 1)];
                const float f = juce::jlimit (0.0f, 1.0f, p - (float) i);
                for (int k = 0; k < len; ++k) next[(size_t) k] = a[(size_t) k] + f * (b[(size_t) k] - a[(size_t) k]);
                if (fresh) std::copy_n (next.begin(), len, now.begin());
                at = p; changed = false; fresh = false;
            }
            // Verlauf: die letzten maxLen Samples liegen vorn, der neue Abschnitt kommt dahinter
            std::copy_n (x + done, m, history.begin() + maxLen);
            for (int k = 0; k < m; ++k)
            {
                const float* h = history.data() + maxLen - len + 1 + k;
                float y = dot (now.data(), h, len);
                if (moving) y += (float) (k + 1) / (float) m * (dot (next.data(), h, len) - y);
                x[done + k] = y;
            }
            std::memmove (history.data(), history.data() + m, (size_t) maxLen * sizeof (float));
            if (moving) std::swap (now, next);
            done += m;
        }
    }

private:
    static constexpr int maxLen = 8192, chunk = 64;                  // reicht für 192 kHz
    struct Set { std::vector<Buf> grid; int len = 0; };
    static float dot (const float* a, const float* b, int n)
    {
        float s[8] {};
        for (int i = 0; i + 8 <= n; i += 8)
            for (int k = 0; k < 8; ++k) s[k] += a[i + k] * b[i + k];
        return s[0] + s[1] + s[2] + s[3] + s[4] + s[5] + s[6] + s[7];
    }
    juce::SpinLock lock;
    std::unique_ptr<Set> current;
    std::vector<float> history, now, next;
    juce::SmoothedValue<float> pos;
    float at = -1;
    bool fresh = true, changed = false;
};
} // namespace mic
