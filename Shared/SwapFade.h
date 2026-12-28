#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

namespace kb
{
// Knackfreier Wechsel eines NAM-Modells im laufenden Betrieb: Der letzte Ausgangswert des alten klingt ab,
// das neue Modell blendet in 25 ms ein. Ohne Wechsel bleibt das Signal unangetastet.
class SwapFade
{
public:
    void changed() { ++swaps; }                                      // Message-Thread, nach dem Tauschen
    void prepare (double sr) { len = juce::jmax (8, (int) (0.025 * sr)); decay = std::exp (-1.0f / (0.004f * (float) sr)); left = 0; held = last = 0; seen = swaps.load(); }
    // Audio-Thread, am Anfang jedes Blocks; true = gerade wurde gewechselt
    bool begin()
    {
        const int s = swaps.load();
        if (s == seen) return false;
        seen = s; left = len; held = last;
        return true;
    }
    float process (float x)
    {
        if (left > 0)
        {
            const float g = 0.5f + 0.5f * std::cos (juce::MathConstants<float>::pi * (float) left / (float) len);
            x = x * g + held;
            held *= decay;
            --left;
        }
        return last = x;
    }
private:
    std::atomic<int> swaps { 0 };
    int seen = 0, left = 0, len = 1200;
    float held = 0, last = 0, decay = 0.99f;
};
} // namespace kb
