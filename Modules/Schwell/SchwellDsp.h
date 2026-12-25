#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <vector>

// Klangbild Schwell: blendet jeden Anschlag weich ein (Geigen-Effekt) und friert Akkorde als Fläche ein
namespace schwell
{
constexpr double pi = 3.14159265358979323846;

// Anschlagserkennung und Einblendung. Das Signal läuft 3 ms verzögert, damit auch das Zupfgeräusch verschwindet.
class Swell
{
public:
    static double lookSeconds() { return 0.003; }
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        fastUp = coef (0.0006); fastDn = coef (0.012); slowUp = coef (0.025); slowDn = coef (0.045);
        duck = 1.0 / (0.0025 * sr); reset();
    }
    void reset() { fast = slow = 0; phase = 1.0; lvl = 1.0; dropping = false; hold = 0; lastX = 0; onset = false; }
    // liefert die Verstärkung (0…1); sens 0…1, time in Sekunden
    float process (float x, double time, double sens)
    {
        // etwas höhenbetont: das Zupfen sticht dann deutlicher heraus
        const float h = x - 0.85f * lastX; lastX = x;
        const float a = std::abs (h);
        fast += (a - fast) * (a > fast ? fastUp : fastDn);
        slow += (a - slow) * (a > slow ? slowUp : slowDn);
        onset = false;
        if (hold > 0) --hold;
        const double ratio = 3.4 - 2.0 * sens, floorLv = std::pow (10.0, (-44.0 - 22.0 * sens) / 20.0);
        if (hold == 0 && fast > floorLv && fast > slow * ratio) { onset = true; hold = (int) (0.07 * sr); dropping = true; }
        if (dropping)
        {
            lvl -= duck;
            if (lvl <= 0) { lvl = 0; dropping = false; phase = 0; }
        }
        else
        {
            phase = std::min (1.0, phase + 1.0 / std::max (1.0, time * sr));
            lvl = phase * phase * (3.0 - 2.0 * phase);
        }
        return (float) lvl;
    }
    bool onset = false;
private:
    float coef (double s) const { return (float) (1.0 - std::exp (-1.0 / (s * sr))); }
    double sr = 48000, phase = 1, lvl = 1, duck = 0.01;
    float fast = 0, slow = 0, fastUp = 0, fastDn = 0, slowUp = 0, slowDn = 0, lastX = 0;
    int hold = 0; bool dropping = false;
};

//==============================================================================
// kleine komplexe FFT (Radix 2, in place)
class Fft
{
public:
    void prepare (int order)
    {
        n = 1 << order; tw.resize ((size_t) n / 2); rev.resize ((size_t) n);
        for (int i = 0; i < n / 2; ++i) tw[(size_t) i] = std::polar (1.0f, (float) (-2.0 * pi * i / n));
        for (int i = 0; i < n; ++i) { int r = 0; for (int b = 0; b < order; ++b) if (i & (1 << b)) r |= 1 << (order - 1 - b); rev[(size_t) i] = r; }
    }
    void run (std::complex<float>* x) const
    {
        for (int i = 0; i < n; ++i) if (rev[(size_t) i] > i) std::swap (x[i], x[rev[(size_t) i]]);
        for (int len = 2; len <= n; len <<= 1)
        {
            const int half = len / 2, step = n / len;
            for (int i = 0; i < n; i += len)
                for (int k = 0; k < half; ++k)
                {
                    const auto w = tw[(size_t) (k * step)]; const auto a = x[i + k], q = x[i + k + half];
                    const std::complex<float> b (q.real() * w.real() - q.imag() * w.imag(), q.real() * w.imag() + q.imag() * w.real());
                    x[i + k] = a + b; x[i + k + half] = a - b;
                }
        }
    }
    int n = 0;
private:
    std::vector<std::complex<float>> tw; std::vector<int> rev;
};

//==============================================================================
// Freeze: das Spektrum eines Augenblicks wird festgehalten und endlos weitergespielt.
// Jeder Teilton läuft mit seiner echten Frequenz weiter; kleine Schwankungen halten die Fläche lebendig.
class Freezer
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        const int order = sr > 130000 ? 15 : (sr > 65000 ? 14 : 13);
        fft.prepare (order); n = fft.n; hop = n / 4; half = n / 2;
        win.resize ((size_t) n); for (int i = 0; i < n; ++i) win[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2.0 * pi * i / n));
        hist.assign ((size_t) (n + hop) * 2, 0.0f); hw = 0;
        work.assign ((size_t) n, {}); work2.assign ((size_t) n, {});
        for (auto& p : pads) p.prepare (n, half);
        reset();
    }
    void reset() { std::fill (hist.begin(), hist.end(), 0.0f); for (auto& p : pads) p.clear(); active = -1; rnd = 12345; for (auto& p : pads) p.gain = p.target = 0; }

    void push (float x) { hist[(size_t) hw] = x; if (++hw >= (int) hist.size()) hw = 0; }

    // jetzigen Klang einfrieren und zur neuen Fläche überblenden
    void capture()
    {
        const int next = active == 0 ? 1 : 0;
        auto& p = pads[next];
        load (0, work); load (hop, work2);
        fft.run (work.data()); fft.run (work2.data());
        const double expect = 2.0 * pi * hop / n;
        for (int k = 0; k <= half; ++k)
        {
            p.mag[(size_t) k] = std::abs (work[(size_t) k]);
            const double ph = std::arg (work[(size_t) k]), pl = std::arg (work2[(size_t) k]);
            double dev = ph - pl - expect * k; dev -= 2.0 * pi * std::round (dev / (2.0 * pi));
            p.inc[(size_t) k] = (float) std::remainder (expect * k + dev, 2.0 * pi);
            p.phase[0][(size_t) k] = p.phase[1][(size_t) k] = (float) ph;
            p.phaseUp[0][(size_t) k] = p.phaseUp[1][(size_t) k] = (float) (2.0 * ph);
        }
        // jede Spektrallinie dem nächsten Gipfel zuordnen, damit die Teiltöne in sich ruhig bleiben
        std::vector<int>& near = p.near;
        int last = -1000;
        for (int k = 0; k <= half; ++k) { if (isPeak (p, k)) last = k; near[(size_t) k] = last; }
        last = 1 << 20;
        for (int k = half; k >= 0; --k) { if (isPeak (p, k)) last = k; if (std::abs (last - k) < std::abs (near[(size_t) k] - k)) near[(size_t) k] = last; }
        for (int k = 0; k <= half; ++k) { p.wob[0][(size_t) k] = p.wob[1][(size_t) k] = 0; }
        std::fill (p.ola[0].begin(), p.ola[0].end(), 0.0f); std::fill (p.ola[1].begin(), p.ola[1].end(), 0.0f);
        p.op = 0; p.count = 0; p.gain = 0; p.target = 1; p.live = true;
        // drei Rahmen vorab rechnen, damit die Überlappung von Anfang an vollständig ist
        for (int i = 0; i < 3; ++i) { frame (p); p.op = (p.op + hop) % n; clearTail (p); }
        if (active >= 0) pads[active].target = 0;
        active = next;
    }
    void release() { if (active >= 0) { pads[active].target = 0; active = -1; } }
    bool isHolding() const { return active >= 0; }

    void process (float& l, float& r, double fadeSeconds, float shimmer)
    {
        l = r = 0; shim = shimmer;
        const double st = 1.0 / std::max (1.0, fadeSeconds * sr);
        for (auto& p : pads)
        {
            if (! p.live) continue;
            if (p.target > p.gain) p.gain = std::min (p.target, p.gain + st); else p.gain = std::max (p.target, p.gain - st);
            if (p.gain <= 0 && p.target <= 0) { p.live = false; continue; }
            if (p.count == 0) { frame (p); p.count = hop; }
            --p.count;
            const float g = (float) std::sin (0.5 * pi * p.gain);
            l += g * p.ola[0][(size_t) p.op]; r += g * p.ola[1][(size_t) p.op];
            p.ola[0][(size_t) p.op] = p.ola[1][(size_t) p.op] = 0;
            if (++p.op >= n) p.op = 0;
        }
    }

private:
    struct Pad
    {
        std::vector<float> mag, inc, phase[2], phaseUp[2], wob[2], ola[2]; std::vector<int> near;
        double gain = 0, target = 0; int op = 0, count = 0; bool live = false;
        void prepare (int n, int half)
        {
            for (auto* v : { &mag, &inc, &phase[0], &phase[1], &phaseUp[0], &phaseUp[1], &wob[0], &wob[1] }) v->assign ((size_t) half + 1, 0.0f);
            near.assign ((size_t) half + 1, 0); ola[0].assign ((size_t) n, 0.0f); ola[1].assign ((size_t) n, 0.0f);
        }
        void clear() { live = false; gain = target = 0; std::fill (ola[0].begin(), ola[0].end(), 0.0f); std::fill (ola[1].begin(), ola[1].end(), 0.0f); }
    };
    bool isPeak (const Pad& p, int k) const
    {
        if (k < 2 || k > half - 2) return false;
        const float m = p.mag[(size_t) k];
        return m > p.mag[(size_t) k - 1] && m >= p.mag[(size_t) k + 1] && m > p.mag[(size_t) k - 2] && m >= p.mag[(size_t) k + 2];
    }
    void load (int back, std::vector<std::complex<float>>& dst) const
    {
        const int H = (int) hist.size(); int i = hw - n - back; while (i < 0) i += H;
        for (int k = 0; k < n; ++k) { dst[(size_t) k] = { hist[(size_t) i] * win[(size_t) k], 0.0f }; if (++i >= H) i = 0; }
    }
    void clearTail (Pad& p) { for (int i = 0; i < hop; ++i) { const int j = (p.op - hop + i + n) % n; p.ola[0][(size_t) j] = p.ola[1][(size_t) j] = 0; } }
    float next() { rnd = rnd * 1664525u + 1013904223u; return (float) ((rnd >> 8) / 8388608.0 - 1.0); }

    // ein Rahmen für beide Kanäle auf einmal: links im Realteil, rechts im Imaginärteil
    void frame (Pad& p)
    {
        std::fill (work.begin(), work.end(), std::complex<float>());
        const float up = shim * 0.9f;
        for (int k = 1; k < half; ++k)
        {
            const int pk = p.near[(size_t) k];
            const bool tonal = std::abs (pk - k) <= 4;
            const float inc = tonal ? p.inc[(size_t) pk] : p.inc[(size_t) k];
            std::complex<float> s[2], u[2];
            for (int c = 0; c < 2; ++c)
            {
                // langsame, je Kanal eigene Schwankung in Lautstärke und Phase
                if (pk == k || ! tonal) p.wob[c][(size_t) k] = 0.86f * p.wob[c][(size_t) k] + 0.30f * next();
            }
            for (int c = 0; c < 2; ++c)
            {
                const float wb = tonal ? p.wob[c][(size_t) pk] : p.wob[c][(size_t) k];
                auto& ph = p.phase[c][(size_t) k];
                ph = (float) std::remainder (ph + inc + (tonal ? 0.0f : 1.6f * next()), 2.0 * pi);
                const float m = p.mag[(size_t) k] * (1.0f + 0.28f * wb);
                s[c] = std::polar (m, tonal ? ph + 2.4f * wb : ph);      // begrenzt: bleibt monotauglich
                if (up > 0 && 2 * k < half)
                {
                    auto& pu = p.phaseUp[c][(size_t) k];
                    pu = (float) std::remainder (pu + 2.0f * inc + (tonal ? 0.0f : 2.0f * next()), 2.0 * pi);
                    u[c] = std::polar (m * up, tonal ? pu - 2.4f * wb : pu);
                }
            }
            add (k, s[0], s[1]);
            // Schimmer: jeder Teilton zusätzlich eine Oktave höher (Lage des Gipfels verdoppeln, Form behalten)
            if (up > 0 && 2 * k < half) add (tonal ? 2 * pk + (k - pk) : 2 * k, u[0], u[1]);
        }
        // Rücktransformation über die konjugierte Hintransformation
        for (auto& c : work) c = std::conj (c);
        fft.run (work.data());
        const float sc = 1.0f / (1.5f * (float) n);
        int j = p.op;
        for (int i = 0; i < n; ++i)
        {
            const float g = sc * win[(size_t) i];
            p.ola[0][(size_t) j] += g * work[(size_t) i].real();
            p.ola[1][(size_t) j] -= g * work[(size_t) i].imag();
            if (++j >= n) j = 0;
        }
    }
    void add (int k, std::complex<float> l, std::complex<float> r)
    {
        if (k <= 0 || k >= half) return;
        const std::complex<float> jr (-r.imag(), r.real());
        work[(size_t) k] += l + jr;
        const std::complex<float> cl = std::conj (l), cr = std::conj (r);
        work[(size_t) (n - k)] += cl + std::complex<float> (-cr.imag(), cr.real());
    }

    Fft fft; Pad pads[2];
    double sr = 48000; int n = 8192, hop = 2048, half = 4096, hw = 0, active = -1; unsigned rnd = 1; float shim = 0;
    std::vector<float> win, hist; std::vector<std::complex<float>> work, work2;
};
} // namespace schwell
