#include "KanalzugProcessor.h"

namespace live
{
void PhraseRecorder::prepare (double sampleRate)
{
    const juce::SpinLock::ScopedLockType sl (lock);
    if (juce::approximatelyEqual (sr, sampleRate) && ! ring.empty()) return;      // Gespieltes über einen Neustart behalten
    sr = sampleRate; ring.assign ((size_t) (keepSeconds * sr), 0.0f); pos = filled = 0; hang = 0;
}

void PhraseRecorder::feed (const float* l, const float* r, int n)
{
    const juce::SpinLock::ScopedTryLockType sl (lock);
    if (! sl.isLocked() || ring.empty()) return;
    const auto a = juce::FloatVectorOperations::findMinAndMax (l, n);
    if (juce::jmax (-a.getStart(), a.getEnd()) > 0.002f) hang = (int) (0.4 * sr);
    if (hang <= 0) return;
    hang -= n;
    for (int i = 0; i < n; ++i)
    {
        ring[pos] = 0.5f * (l[i] + r[i]);
        if (++pos >= ring.size()) pos = 0;
    }
    filled = juce::jmin (ring.size(), filled + (size_t) n);
}

juce::AudioBuffer<float> PhraseRecorder::latest() const
{
    const juce::SpinLock::ScopedLockType sl (lock);
    if ((double) filled < needSeconds * sr) return {};
    juce::AudioBuffer<float> b (1, (int) filled);
    for (size_t i = 0; i < filled; ++i) b.setSample (0, (int) i, ring[(pos + ring.size() - filled + i) % ring.size()]);
    return b;
}

// Gezupfte Saiten (Karplus-Strong): zwei Akkorde und eine Melodie, Spitze −12 dBFS
juce::AudioBuffer<float> testGuitar (double sr)
{
    juce::AudioBuffer<float> b (1, (int) (6.0 * sr)); b.clear();
    juce::Random rnd (7);
    auto pluck = [&] (double at, double f, double len, float amp)
    {
        std::vector<float> d ((size_t) juce::jmax (2, (int) std::round (sr / f)));
        for (auto& v : d) v = rnd.nextFloat() * 2.0f - 1.0f;
        float prev = 0; size_t j = 0;
        const int start = (int) (at * sr), n = juce::jmin ((int) (len * sr), b.getNumSamples() - start);
        for (int i = 0; i < n; ++i)
        {
            const float c = d[j]; d[j] = 0.4985f * (c + prev); prev = c;
            if (++j >= d.size()) j = 0;
            b.addSample (0, start + i, amp * c * juce::jmin (1.0f, (float) (n - i) / 400.0f));
        }
    };
    const double chordA[] = { 110.0, 164.8, 220.0, 261.6, 329.6 }, chordD[] = { 146.8, 220.0, 293.7, 349.2 };
    int k = 0;
    for (double f : chordA) { pluck (0.02 + 0.012 * k, f, 1.4, 0.5f); pluck (0.76 + 0.010 * k++, f, 0.7, 0.45f); }
    k = 0;
    for (double f : chordD) { pluck (1.50 + 0.012 * k, f, 1.4, 0.5f); pluck (2.24 + 0.010 * k++, f, 0.7, 0.45f); }
    const double tune[] = { 440.0, 523.3, 587.3, 659.3, 587.3, 523.3, 440.0, 392.0, 440.0 };
    for (k = 0; k < 9; ++k) pluck (3.0 + 0.33 * k, tune[k], k == 8 ? 0.36 : 0.45, 0.8f);
    b.applyGain (0.25f / juce::jmax (1.0e-6f, b.getMagnitude (0, b.getNumSamples())));
    return b;
}

LevelPlan planLevels (const std::vector<Measured>& m, const std::vector<float>& boost, int reference, double minOut, double maxOut)
{
    const size_t count = m.size();
    LevelPlan p;
    p.out.resize (count); p.missing.resize (count);
    std::vector<double> base;                                       // Lautheit ohne den gewünschten Zuschlag
    for (size_t i = 0; i < count; ++i) { p.out[i] = (float) m[i].out; if (m[i].ok) base.push_back (m[i].lufs - boost[i]); }
    if (base.empty()) return p;
    std::sort (base.begin(), base.end());
    double target = base[base.size() / 2];
    if (juce::isPositiveAndBelow (reference, (int) count) && m[(size_t) reference].ok) target = m[(size_t) reference].lufs - boost[(size_t) reference];

    // So viel müsste jede Szene herunter, damit der Regler reicht und nichts übersteuert (höchstens −1 dBFS)
    std::vector<double> excess (count);
    double least = 1.0e9, most = 0;
    for (size_t i = 0; i < count; ++i)
        if (m[i].ok)
        {
            const double change = target + boost[i] - m[i].lufs;
            excess[i] = juce::jmax (0.0, m[i].out + change - maxOut, m[i].peakDb + change + 1.0);
            least = juce::jmin (least, excess[i]); most = juce::jmax (most, excess[i]);
        }
    // Ein einzelner Ausreißer zieht die anderen höchstens 6 dB mit; er selbst bleibt dann leiser
    p.lowered = least + juce::jmin (6.0, most - least);
    for (size_t i = 0; i < count; ++i)
        if (m[i].ok)
        {
            const double down = juce::jmax (p.lowered, excess[i]);
            p.missing[i] = down - p.lowered;
            p.out[i] = (float) juce::jlimit (minOut, maxOut, m[i].out + target + boost[i] - m[i].lufs - down);
        }
    return p;
}

//==============================================================================
Leveler::Leveler (KanalzugAudioProcessor& p) : juce::Thread ("Klangbild Szenenpegel"), owner (p) {}
Leveler::~Leveler() { stopThread (10000); cancelPendingUpdate(); }

void Leveler::start (bool whole)
{
    if (running) return;
    result.clear(); done = 0;
    auto add = [this] (int songIndex, const std::array<Scene, numScenes>& scenes)
    {
        for (int i = 0; i < numScenes; ++i) if (scenes[(size_t) i].used) { Measured m; m.song = songIndex; m.scene = i; result.push_back (m); }
    };
    if (whole) for (int i = 0; i < owner.numSongs(); ++i) add (i, owner.getSong (i).scenes);
    else { std::array<Scene, numScenes> now; for (int i = 0; i < numScenes; ++i) now[(size_t) i] = owner.getScene (i); add (owner.currentSong(), now); }
    total = (int) result.size();
    if (total == 0) return;
    sr = owner.getSampleRate() > 0 ? owner.getSampleRate() : 48000.0;
    phrase = owner.recorder.latest();
    ownPlaying = phrase.getNumSamples() > 0;
    if (! ownPlaying) phrase = testGuitar (sr);
    // Viele Szenen: Fünf Sekunden genügen, sonst dauert es zu lange
    if (total > 12 && phrase.getNumSamples() > (int) (5.0 * sr)) phrase.setSize (1, (int) (5.0 * sr), true);

    juce::MemoryBlock state;
    owner.getStateInformation (state);
    copy = std::make_unique<KanalzugAudioProcessor>();
    copy->freeze();
    copy->setStateInformation (state.getData(), (int) state.getSize());
    copy->tunerTap.open = false;
    copy->setPlayConfigDetails (2, 2, sr, 512);
    copy->setNonRealtime (true);                                    // Szenen sofort umschalten
    scene.store (-1); song.store (-1); running = true;
    startThread (juce::Thread::Priority::low);
}

void Leveler::run()
{
    constexpr int bs = 512;
    juce::AudioBuffer<float> b (2, bs);
    juce::MidiBuffer midi;
    loudness::Meter meter;
    for (auto& r : result)
    {
        if (threadShouldExit()) break;
        const int s = r.scene;
        song.store (r.song); scene.store (s);
        if (r.song >= 0 && r.song != copy->currentSong()) copy->selectSong (r.song);
        // Szene übernehmen, dann alles leeren, damit nichts von der vorigen nachklingt
        copy->prepareToPlay (sr, bs);
        copy->selectScene (s);
        b.clear(); midi.clear(); copy->processBlock (b, midi);
        copy->prepareToPlay (sr, bs);

        meter.prepare (sr, 2);
        float peak = 0;
        for (int pos = 0; pos + bs <= phrase.getNumSamples() && ! threadShouldExit(); pos += bs)
        {
            for (int ch = 0; ch < 2; ++ch) b.copyFrom (ch, 0, phrase, 0, pos, bs);
            midi.clear(); copy->processBlock (b, midi);
            if (pos < (int) (0.1 * sr)) continue;                   // Einschwingen
            peak = juce::jmax (peak, b.getMagnitude (0, bs));
            for (int i = 0; i < bs; ++i) meter.process (b.getSample (0, i), b.getSample (1, i), true);
        }
        r.lufs = meter.integrated;
        r.peakDb = juce::Decibels::gainToDecibels ((double) peak, -200.0);
        r.out = copy->apvts.getRawParameterValue ("out")->load();
        r.ok = r.lufs > -65.0 && std::isfinite (r.lufs);
        ++done;
    }
    if (! threadShouldExit()) triggerAsyncUpdate();
}

void Leveler::handleAsyncUpdate()
{
    stopThread (2000);
    copy = nullptr; running = false; scene.store (-1); song.store (-1);
    if (onDone) onDone (result);
}
} // namespace live
