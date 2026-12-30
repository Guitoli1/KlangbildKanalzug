#pragma once

// Gain-Reihe: mehrere NAM-Profile desselben Amps mit verschiedenen Gain-Stellungen werden zu einem echten Gain-Regler.
// Zwischen zwei Stufen wird nicht bloß übergeblendet: Das sanftere Profil bekommt zunehmend mehr Pegel, das schärfere
// entsprechend weniger, sodass beide unterwegs gleich stark zerren und sich sauber mischen.
// Gespeichert als eine Datei (.kbgain), die Profile und Messwerte enthält.

#include "NamSlot.h"
#include "NamData.h"

namespace gainrun
{
constexpr int maxSteps = 6;
constexpr float playLevel = -24.0f;                                  // üblicher Spielpegel (Effektivwert, dBFS)

struct Step
{
    juce::String name;
    std::string json;                                                // das NAM-Profil selbst
    kompass::Measurement m;
    juce::String origin;                                             // woher (Pfad, bei einer .kbgain mit „|Nummer“); nur zur Laufzeit
};

inline float thdAt (const kompass::Measurement& m, float peakDb)
{
    const float x = juce::jlimit (0.0f, (float) (kompass::numLevels - 1), (peakDb + 48.0f) / 3.0f);
    const int i = juce::jmin (kompass::numLevels - 2, (int) x);
    return m.thd[(size_t) i] + (x - (float) i) * (m.thd[(size_t) i + 1] - m.thd[(size_t) i]);
}

// Wie viel dB mehr Eingangspegel lassen a so stark zerren wie b?
inline float inputOffset (const kompass::Measurement& a, const kompass::Measurement& b)
{
    float best = 0, bestErr = 1.0e9f;
    for (float d = 0; d <= 18.0f; d += 0.25f)
    {
        float e = 0; int n = 0;
        for (float l = -42.0f; l <= -6.0f; l += 1.5f)
        {
            const float x = std::sqrt (juce::jmax (0.0f, thdAt (a, l + d)) * 0.01f) - std::sqrt (juce::jmax (0.0f, thdAt (b, l)) * 0.01f);
            e += x * x; ++n;
        }
        e = e / (float) n + 1.0e-5f * d * d;
        if (e < bestErr) { bestErr = e; best = d; }
    }
    return best;
}

struct Series
{
    juce::String name;
    std::vector<Step> steps;
    bool isEmpty() const { return steps.empty(); }
    int middle() const { return (int) steps.size() / 2; }
    void sort() { std::stable_sort (steps.begin(), steps.end(), [] (const Step& a, const Step& b) { return a.m.gain < b.m.gain; }); }

    // Zerre in % bei einem Anschlag, Stellung 0 … 1 (für die Anzeige)
    float thd (float position, float peakDb) const
    {
        if (steps.empty()) return 0;
        const float x = juce::jlimit (0.0f, 1.0f, position) * (float) (steps.size() - 1);
        const size_t i = juce::jmin (steps.size() - 1, (size_t) x), k = juce::jmin (steps.size() - 1, i + 1);
        if (i == k) return thdAt (steps[i].m, peakDb);
        const float t = x - (float) i, d = inputOffset (steps[i].m, steps[k].m);
        return (1.0f - t) * thdAt (steps[i].m, peakDb + d * t) + t * thdAt (steps[k].m, peakDb - d * (1.0f - t));
    }

    bool save (const juce::File& f) const
    {
        f.getParentDirectory().createDirectory();
        const juce::TemporaryFile tmp (f);
        {
            juce::FileOutputStream file (tmp.getFile());
            if (! file.openedOk()) return false;
            file.writeInt (magic);
            juce::GZIPCompressorOutputStream os (file, 6);
            os.writeString (name); os.writeInt ((int) steps.size()); os.writeInt ((int) sizeof (kompass::Measurement));
            for (auto& s : steps)
            {
                os.writeString (s.name);
                os.writeInt ((int) s.json.size()); os.write (s.json.data(), s.json.size());
                os.write (&s.m, sizeof (kompass::Measurement));
            }
            os.flush(); file.flush();
            if (file.getStatus().failed()) return false;
        }
        return tmp.overwriteTargetFileWithTemporary();
    }

    static bool load (const juce::File& f, Series& out)
    {
        juce::FileInputStream file (f);
        if (! file.openedOk() || file.readInt() != magic) return false;
        juce::GZIPDecompressorInputStream is (&file, false);
        Series r;
        r.name = is.readString();
        const int n = is.readInt(), size = is.readInt();
        if (n < 1 || n > maxSteps || size != (int) sizeof (kompass::Measurement)) return false;
        for (int i = 0; i < n; ++i)
        {
            Step s; s.name = is.readString();
            const int len = is.readInt();
            if (len < 1 || len > 200 * 1024 * 1024) return false;
            s.json.resize ((size_t) len);
            if (is.read (s.json.data(), len) != len || is.read (&s.m, size) != size) return false;
            r.steps.push_back (std::move (s));
        }
        for (int i = 0; i < n; ++i) r.steps[(size_t) i].origin = f.getFullPathName() + "|" + juce::String (i);
        out = std::move (r);
        return true;
    }
    static constexpr int magic = 0x6b626731;                         // „kbg1“
};

inline bool isSeriesFile (const juce::File& f) { return f.hasFileExtension ("kbgain"); }

//==============================================================================
// Verhält sich nach außen wie ein einzelnes NAM-Profil. Es rechnen nur die Profile, die gerade zu hören sind:
// auf einer Stufe eines, dazwischen zwei. Wird ein weiteres gebraucht, spielt es sich mit den letzten 90 ms ein.
class GainSlot : public NamSlot
{
public:
    static std::unique_ptr<NamSlot> load (const juce::File& file, double hostRate, int maxBlock, juce::String& error, bool slim = false)
    {
        Series s;
        if (! Series::load (file, s)) { error = "Gain-Reihe konnte nicht gelesen werden"; return nullptr; }
        return create (s, file, hostRate, maxBlock, error, slim);
    }

    static std::unique_ptr<NamSlot> create (const Series& s, const juce::File& file, double hostRate, int maxBlock, juce::String& error, bool slim = false)
    {
        if (s.isEmpty()) return nullptr;
        auto r = std::make_unique<GainSlot>();
        for (auto& st : s.steps)
        {
            Unit u;
            u.nam = NamSlot::load ([&st] { const auto json = nlohmann::json::parse (st.json); return nam::get_dsp (json); }, file, hostRate, maxBlock, error, slim);
            if (u.nam == nullptr) return nullptr;
            r->a2 = r->a2 || u.nam->a2;
            u.m = st.m;
            r->units.push_back (std::move (u));
        }
        r->file = file; r->name = file.getFileNameWithoutExtension();
        const auto& mid = r->units[(size_t) s.middle()];
        r->midM = mid.m;
        r->hasLoudness = true;
        r->loudnessDb = mid.nam->hasLoudness ? mid.nam->loudnessDb : (double) mid.m.lufs;
        r->modelRate = mid.nam->modelRate;
        for (size_t i = 0; i + 1 < r->units.size(); ++i) r->offset.push_back (inputOffset (r->units[i].m, r->units[i + 1].m));
        // Zeitlich und in der Polarität auf die erste Stufe legen
        int lag = 0; float sign = 1;
        std::vector<int> lags { 0 };
        for (size_t i = 1; i < r->units.size(); ++i)
        {
            auto buf = [] (const kompass::Measurement& m) { return irtools::Buf (m.impulse.begin(), m.impulse.end()); };
            const auto al = irtools::findAlignment (buf (r->units[i - 1].m), buf (r->units[i].m), 48);
            lag += al.lag; if (al.inverted) sign = -sign;
            lags.push_back (lag); r->units[i].sign = sign;
        }
        const int latest = *std::max_element (lags.begin(), lags.end());
        for (size_t i = 0; i < lags.size(); ++i) r->units[i].late48 = latest - lags[i];
        r->prepare (hostRate, maxBlock);
        return r;
    }

    void prepare (double hostRate, int maxBlock) override
    {
        sr = hostRate;
        lat = 0;
        for (auto& u : units) { u.nam->prepare (hostRate, maxBlock); lat = juce::jmax (lat, u.nam->getLatency()); }
        for (auto& u : units)
        {
            u.late = juce::roundToInt (u.late48 * hostRate / 48000.0) + lat - u.nam->getLatency();
            u.line.assign ((size_t) u.late + 1, 0.0); u.pos = 0;
            u.live = false; u.warming = false; u.idle = 0;
        }
        history.assign (ringSize, 0.0); written = 0;
        need = (int) (0.09 * sr);
        fresh = true; jumping = false; state = {};
    }

    int getLatency() const override { return lat; }
    bool isResampling() const override { return ! units.empty() && units[0].nam->isResampling(); }
    void setGain (float g) override { target = juce::jlimit (0.0f, 1.0f, g); }
    int numSteps() const override { return (int) units.size(); }
    int numRunning() const { int n = 0; for (auto& u : units) n += u.live || u.warming ? 1 : 0; return n; }      // für Tests

    void process (double* in, double* out, int n) override
    {
        const int last = (int) units.size() - 1;
        for (int done = 0; done < n;)
        {
            const int m = juce::jmin (chunk, n - done);
            const double* x = in + done;
            for (int i = 0; i < m; ++i) history[(size_t) ((written + i) & (ringSize - 1))] = x[i];

            // Die Stellung folgt dem Regler in rund 40 ms. Neue Profile zählen erst, wenn sie sich eingespielt haben.
            // Weite Sprünge (Szenenwechsel) fahren nicht über alle Stufen, sondern blenden direkt um.
            const float wish = snap (target * (float) last);
            State before = state, after = state;
            if (fresh)
            {
                before = after = { wish, wish, 0 };
                aim = wish;
                for (int k = 0; k <= last; ++k) units[(size_t) k].live = weight (k, wish) > 0.0f;
                fresh = false; jumping = false;
            }
            else if (! jumping && std::abs (wish - state.at) > 1.0f) { jumping = true; before.to = after.to = wish; }
            if (jumping)
            {
                if (ready (after.to)) after.fade = juce::jmin (1.0f, after.fade + (float) m / (0.025f * (float) sr));
            }
            else
            {
                aim += (wish - aim) * (1.0f - std::exp (-(float) m / (0.02f * (float) sr)));
                if (std::abs (aim - wish) < 1.0e-3f) aim = wish;
                float next = aim;
                if (next > state.at) next = juce::jmin (next, std::floor (state.at) + 1.0f);
                if (next < state.at) next = juce::jmax (next, std::ceil (state.at) - 1.0f);
                if (ready (next)) after.at = next;
            }

            // Von den nicht mehr gebrauchten Profilen läuft höchstens eines noch kurz weiter
            std::fill (out + done, out + done + m, 0.0);
            int keep = -1, best = std::numeric_limits<int>::max();
            for (int k = 0; k <= last; ++k)
                if (auto& u = units[(size_t) k]; u.live)
                {
                    if (amount (k, before) > 0.0f || amount (k, after) > 0.0f || (jumping && weight (k, after.to) > 0.0f)) u.idle = 0;
                    else if ((u.idle += m) < best) { best = u.idle; keep = k; }
                }
            for (int k = 0; k <= last; ++k)
            {
                auto& u = units[(size_t) k];
                if (u.live && u.idle > 0 && (k != keep || u.idle > (int) (0.5 * sr))) u.live = false;
                if (u.live) render (k, x, out + done, m, before, after);
                else if (u.warming)
                {
                    // doppelt so schnell wie in Echtzeit aufholen
                    const auto end = written + m;
                    int todo = 2 * m;
                    while (todo > 0 && u.readPos < end)
                    {
                        const int c = (int) juce::jmin ((juce::int64) juce::jmin (chunk, todo), end - u.readPos);
                        for (int i = 0; i < c; ++i) past[(size_t) i] = history[(size_t) ((u.readPos + i) & (ringSize - 1))];
                        render (k, past.data(), nullptr, c, after, after);
                        u.readPos += c; todo -= c;
                    }
                    if (u.readPos >= end) { u.live = true; u.warming = false; u.idle = 0; }
                }
            }
            if (jumping && after.fade >= 1.0f) { after = { after.to, after.to, 0 }; aim = after.at; jumping = false; }
            state = after;
            written += m; done += m;
        }
    }

private:
    static constexpr int chunk = 64, ringSize = 65536;
    struct Unit
    {
        std::unique_ptr<NamSlot> nam;
        kompass::Measurement m;
        float sign = 1;
        int late48 = 0, late = 0, pos = 0, idle = 0;
        std::vector<double> line;
        bool live = false, warming = false;
        juce::int64 readPos = 0;
    };
    struct State { float at = 0, to = 0, fade = 0; };                // Stellung, Sprungziel und wie weit der Sprung ist

    // Auf einer Stufe (samt kleinem Umkreis) rechnet nur ein Profil
    static float snap (float x)
    {
        const float i = std::floor (x);
        return i + juce::jlimit (0.0f, 1.0f, (x - i - 0.06f) / 0.88f);
    }
    static float weight (int k, float at) { return juce::jmax (0.0f, 1.0f - std::abs (at - (float) k)); }
    static float amount (int k, const State& s) { return (1.0f - s.fade) * weight (k, s.at) + s.fade * weight (k, s.to); }

    // Eingangsversatz dieses Profils, wenn der Regler bei at steht
    float shift (int k, float at) const
    {
        const float d = juce::jlimit (-1.0f, 1.0f, at - (float) k);
        if (d > 0 && k < (int) offset.size()) return offset[(size_t) k] * d;
        if (d < 0 && k > 0) return offset[(size_t) k - 1] * d;
        return 0;
    }
    float shift (int k, const State& s) const
    {
        const float a = shift (k, s.at), b = shift (k, s.to);
        return ! jumping ? a : weight (k, s.at) <= 0.0f ? b : weight (k, s.to) <= 0.0f ? a : a + (b - a) * s.fade;
    }
    float level (int k, float in) const
    {
        const float c = kompass::loudnessAt (midM, playLevel) - kompass::loudnessAt (units[(size_t) k].m, playLevel + in);
        return juce::Decibels::decibelsToGain (juce::jlimit (-40.0f, 40.0f, c)) * units[(size_t) k].sign;
    }

    // Sind alle Profile für diese Stellung eingespielt? Wenn nicht, das nächste damit anfangen lassen
    bool ready (float at)
    {
        bool ok = true;
        for (auto& u : units) if (u.warming) ok = false;             // immer nur eines auf einmal, das hält die Rechenlast klein
        const bool busy = ! ok;
        for (int k = 0; k < (int) units.size(); ++k)
            if (auto& u = units[(size_t) k]; weight (k, at) > 0.0f && ! u.live && ! u.warming)
            {
                if (ok && ! busy) { u.warming = true; u.readPos = juce::jmax ((juce::int64) 0, written - need / 2); }
                ok = false;
            }
        for (int k = 0; k < (int) units.size(); ++k) if (weight (k, at) > 0.0f && ! units[(size_t) k].live) return false;
        return true;
    }

    void render (int k, const double* x, double* out, int n, const State& from, const State& to)
    {
        auto& u = units[(size_t) k];
        const float s0 = shift (k, from), s1 = shift (k, to);
        const double g0 = juce::Decibels::decibelsToGain (s0), g1 = juce::Decibels::decibelsToGain (s1);
        for (int i = 0; i < n; ++i) feed[(size_t) i] = x[i] * (g0 + (g1 - g0) * (double) (i + 1) / n);
        u.nam->process (feed.data(), result.data(), n);
        const double a0 = amount (k, from) * level (k, s0), a1 = amount (k, to) * level (k, s1);
        const int size = (int) u.line.size();
        for (int i = 0; i < n; ++i)
        {
            u.line[(size_t) u.pos] = result[(size_t) i];
            u.pos = (u.pos + 1) % size;                              // zeigt jetzt auf den ältesten Wert: genau u.late Samples alt
            if (out != nullptr) out[i] += u.line[(size_t) u.pos] * (a0 + (a1 - a0) * (double) (i + 1) / n);
        }
    }

    std::vector<Unit> units;
    std::vector<float> offset;                                       // zwischen Stufe i und i + 1, in dB
    kompass::Measurement midM;
    std::vector<double> history;
    std::array<double, chunk> feed {}, result {}, past {};
    juce::int64 written = 0;
    int need = 4320, lat = 0;
    float target = 0.5f, aim = 0;
    State state;
    bool fresh = true, jumping = false;
    double sr = 48000;
};

// Lädt ein einzelnes Profil oder eine Gain-Reihe
inline std::unique_ptr<NamSlot> loadAmp (const juce::File& f, double hostRate, int maxBlock, juce::String& error, bool slim = false)
{
    return isSeriesFile (f) ? GainSlot::load (f, hostRate, maxBlock, error, slim) : NamSlot::load (f, hostRate, maxBlock, error, slim);
}
inline bool isAmpFile (const juce::String& path) { return path.endsWithIgnoreCase (".nam") || path.endsWithIgnoreCase (".kbgain"); }
} // namespace gainrun
