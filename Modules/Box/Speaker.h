#pragma once

// Lebendige Box: Eine Impulsantwort klingt bei jedem Anschlag gleich. Ein echter Lautsprecher nicht:
// Schwingt die Membran weit aus, verliert der Antrieb Kraft, der Bass drückt dabei auf alles andere,
// die Pappe verzerrt in den Mitten leicht, und laute Töne kommen etwas gepresster und dunkler heraus.
// Das passiert hier vor der Faltung, ohne Latenz. Bezug sind 0 VU (-18 dBFS)

#include <juce_audio_basics/juce_audio_basics.h>
#include "EQDsp.h"

namespace speaker
{
class Driver
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        lp = eq::makeLowPass (sr, 95.0, 0.9);                        // Auslenkung: unterhalb der Eigenresonanz folgt die Membran dem Signal
        bandHp = eq::makeHighPass (sr, 700.0, 0.6); bandLp = eq::makeLowPass (sr, juce::jmin (3600.0, sr * 0.4), 0.6);
        attack = coef (0.006); release = coef (0.130); meterFall = coef (0.25); dcCoef = coef (0.02); shelf = coef (1.0 / (juce::MathConstants<double>::twoPi * 2600.0));
        amount.reset (sr, 0.05); amount.setCurrentAndTargetValue (0);
        reset();
    }
    void reset() { for (auto* s : { &zLow, &zHp, &zLp }) s->reset(); env = 0; dark = 0; dc = 0; work = 0; cone = 0; }
    bool idle (float life) const { return life <= 0 && ! amount.isSmoothing() && amount.getCurrentValue() <= 0; }
    // life: 0 … 1. Bis zur Mitte wächst die Wirkung, danach wird der Lautsprecher zusätzlich härter gefordert
    void process (float* x, int n, float life)
    {
        amount.setTargetValue (life);
        for (int i = 0; i < n; ++i)
        {
            const float a = amount.getNextValue();
            const float mix = juce::jmin (1.0f, a * 1.6f), push = 1.0f + 1.5f * a * a;
            const float u = x[i] * toUnit * push;

            // Antrieb: Kraftfaktor sinkt mit der Auslenkung, durch die Ruhelage leicht unsymmetrisch
            // Die Einspannung wird nach außen steifer, ganz ohne Kraft ist der Antrieb nie
            const float raw = zLow.process (lp, u), e = raw / std::sqrt (1.0f + 0.10f * raw * raw), ex = e + 0.22f;
            const float drive = (0.55f + 0.45f / (1.0f + 0.35f * ex * ex)) * 1.0075f;
            // Pappe: Mitten verzerren leicht, je weiter die Membran ausschwingt, desto eher
            const float m = zLp.process (bandLp, zHp.process (bandHp, u)), tilt = m * (0.55f + 0.18f * juce::jmin (3.0f, std::abs (e)));
            const float bent = std::tanh (tilt + 0.18f) - 0.17808f, paper = (bent - tilt) * 0.85f;
            // Wärme und Gegenspannung: laute Töne geben nach
            const float sq = u * u;
            env += (sq - env) * (sq > env ? attack : release);
            const float give = 1.0f / std::sqrt (1.0f + 0.22f * juce::jmin (env, 12.0f));

            float y = (u * drive + paper) * give;
            dark += (y - dark) * shelf;                              // ab 2,6 kHz etwas dunkler, je lauter desto mehr
            y -= (y - dark) * (1.0f - give) * 0.7f;
            dc += (y - dc) * dcCoef; y -= dc;

            x[i] += mix * (y * makeUp (a) / (toUnit * push) - x[i]);
            const float now = mix * -20.0f * std::log10 (juce::jmax (0.05f, drive * give));
            work = now > work ? now : work + (now - work) * meterFall;
            cone = e;
        }
    }
    float getWork() const { return work; }                           // wie weit der Lautsprecher gerade nachgibt (dB)
    float getCone() const { return cone; }                           // Auslenkung, ±1 bei 0 VU
private:
    static float makeUp (float a) { return 1.0f + a * (0.44f + 0.32f * a); }
    float coef (double seconds) const { return (float) (1.0 - std::exp (-1.0 / (seconds * sr))); }
    static constexpr float toUnit = 5.62f;                           // Spitze eines Sinus mit 0 VU = 1
    double sr = 48000;
    eq::Coeffs lp, bandHp, bandLp; eq::BiquadState zLow, zHp, zLp;
    juce::SmoothedValue<float> amount;
    float attack = 0, release = 0, meterFall = 0, dcCoef = 0, shelf = 0, env = 0, dark = 0, dc = 0, work = 0, cone = 0;
};
} // namespace speaker
